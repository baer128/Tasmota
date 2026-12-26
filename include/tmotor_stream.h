// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMOTOR_STREAM_H
#define TMOTOR_STREAM_H
#include "tmotor_motion.h"
#include <atomic>
#include <new>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
namespace tmotor {
// Single producer task / single RMT encoder consumer. All ISR-visible data is
// allocated in internal RAM. Owner deletes the producer only on its pinned core,
// after disabling RMT. No producer locks, allocations or owned external resources.
struct StreamEncoder {
  rmt_encoder_t base{};
  rmt_encoder_handle_t copy=nullptr;
  static constexpr uint32_t Capacity=512;
  IntervalRun ring[Capacity];
  std::atomic<uint32_t> head{0},tail{0},fault{0}; // Codes in tmotor_stream_report.h
  std::atomic<bool> produced{false};
  StreamPlan plan;
  TaskHandle_t task=nullptr;
  int core=0;
  IntervalRun run;
  uint32_t low=0,steps=0;
  bool setup=true,pending=false;
  rmt_symbol_word_t symbol{};
  uint64_t encoded_ticks=0;
  int64_t epoch_us=0;
  uint32_t calls=0,yields=0,max_encode_us=0,max_fill_us=0,prefill_us=0,min_queue=Capacity,copy_state=0,copy_count=0;
  void fill(unsigned budget) {
    const int64_t started=esp_timer_get_time();
    fillRuns(budget);
    const uint64_t elapsed=esp_timer_get_time()-started;
    const uint32_t duration=elapsed>UINT32_MAX ? UINT32_MAX : uint32_t(elapsed);
    if(duration>max_fill_us)max_fill_us=duration;
  }
  void fillRuns(unsigned budget) {
    while(budget--) {
      const uint32_t h=head.load(std::memory_order_relaxed);
      if(h-tail.load(std::memory_order_acquire)==Capacity) return;
      IntervalRun next;
      if(!plan.next(next)) { produced.store(true,std::memory_order_release);return; }
      ring[h%Capacity]=next;head.store(h+1,std::memory_order_release);
    }
    if(plan.index==plan.n) produced.store(true,std::memory_order_release);
  }
  static void producer(void* arg) {
    auto* s=static_cast<StreamEncoder*>(arg);
    for(;;) {
      if(s->produced.load(std::memory_order_acquire)) vTaskSuspend(nullptr);
      s->fill(64);
      vTaskDelay(1); // Fairness to the Tasmota owner task, no owner-thread wait.
    }
  }
  bool stopProducer() {
    if(task) {
      if(xPortGetCoreID()!=core) return false;
      vTaskDelete(task);task=nullptr;
    }
    return true;
  }
  bool begin(uint32_t n,uint32_t speed,uint32_t accel) {
    if(task) return false;
    head=0;tail=0;fault=0;produced=false;run={};low=steps=0;
    setup=true;pending=false;encoded_ticks=0;epoch_us=0;
    calls=yields=max_encode_us=max_fill_us=prefill_us=copy_state=copy_count=0;min_queue=Capacity;
    plan.begin(n,speed,accel);
    fill(Capacity); // Constant bounded prefill, independent of job length.
    prefill_us=max_fill_us;max_fill_us=0;
    core=xPortGetCoreID();
    return xTaskCreatePinnedToCore(producer,"tmc-plan",4096,this,2,&task,core)==pdPASS;
  }
  static size_t IRAM_ATTR encode(rmt_encoder_t* encoder,rmt_channel_handle_t channel,const void*,size_t,rmt_encode_state_t* state);
  static esp_err_t IRAM_ATTR reset(rmt_encoder_t* encoder);
  static esp_err_t destroy(rmt_encoder_t* encoder) {
    auto* s=reinterpret_cast<StreamEncoder*>(encoder);
    if(s->task) return ESP_FAIL;
    const auto result=rmt_del_encoder(s->copy);
    if(result!=ESP_OK) return result;
    s->~StreamEncoder();heap_caps_free(s);return ESP_OK;
  }
};
size_t IRAM_ATTR StreamEncoder::encode(rmt_encoder_t* encoder,rmt_channel_handle_t channel,const void*,size_t,rmt_encode_state_t* state){
    auto* s=reinterpret_cast<StreamEncoder*>(encoder);
    size_t written=0;*state=RMT_ENCODING_RESET;
    const int64_t entered=esp_timer_get_time();
    if(s->calls<UINT32_MAX)++s->calls;
    const uint64_t previous_deadline=s->encoded_ticks;
    // The total encoded duration is the latest possible refill deadline. If
    // it has elapsed, RAM may already have replayed old symbols: never succeed.
    if(!s->fault.load(std::memory_order_relaxed) && s->epoch_us && uint64_t(entered-s->epoch_us)*8>=s->encoded_ticks)
      s->fault.store(2,std::memory_order_release);
    for(;;) {
      if(s->fault.load(std::memory_order_acquire)) { *state=RMT_ENCODING_COMPLETE;break; }
      if(!s->pending) {
        s->symbol.val=0;
        if(s->setup) { s->symbol.duration0=4000;s->symbol.duration1=4000;s->setup=false; }
        else {
          if(!s->low) {
            if(!s->run.count) {
              const uint32_t t=s->tail.load(std::memory_order_relaxed);
              const uint32_t available=s->head.load(std::memory_order_acquire)-t;
              if(available<s->min_queue)s->min_queue=available;
              if(!available) {
                // Recheck head AFTER observing produced: the last publication
                // must not be mistaken for an empty complete stream.
                if(s->produced.load(std::memory_order_acquire) && t!=s->head.load(std::memory_order_acquire)) continue;
                if(!s->produced.load(std::memory_order_acquire)) s->fault.store(1,std::memory_order_release);
                else if(s->steps!=s->plan.n) s->fault.store(4,std::memory_order_release);
                *state=RMT_ENCODING_COMPLETE;break;
              }
              s->run=s->ring[t%Capacity];s->tail.store(t+1,std::memory_order_release);
            }
            s->low=s->run.ticks-StepHighTicks;
          }
          if(s->low>4000) {
            uint32_t span=s->low-4000;
            if(span>8000) span=8000;
            if(span==1) span=2;
            s->symbol.duration0=span/2;s->symbol.duration1=span-span/2;s->low-=span;
          } else {
            s->symbol.duration0=s->low;s->symbol.level1=1;s->symbol.duration1=StepHighTicks;
            s->low=0;--s->run.count;++s->steps;
          }
        }
        s->pending=true;
      }
      rmt_encode_state_t part=RMT_ENCODING_RESET;
      const size_t n=s->copy->encode(s->copy,channel,&s->symbol,sizeof(s->symbol),&part);
      written+=n;s->copy_state=uint32_t(part);s->copy_count=n;
      if(n) { s->encoded_ticks+=s->symbol.duration0+s->symbol.duration1;s->pending=false; }
      if(part&RMT_ENCODING_MEM_FULL) { if(s->yields<UINT32_MAX)++s->yields;*state=RMT_ENCODING_MEM_FULL;break; }
      if(!n) { s->fault.store(3,std::memory_order_release);*state=RMT_ENCODING_COMPLETE;break; }
    }
    // Also cover an encoder that entered on time but took too long to refill.
    const int64_t ended=esp_timer_get_time();
    if(!s->fault.load(std::memory_order_relaxed) && s->epoch_us && uint64_t(ended-s->epoch_us)*8>=previous_deadline)
      s->fault.store(2,std::memory_order_release);
    const uint64_t elapsed=ended-entered;
    const uint32_t duration=elapsed>UINT32_MAX ? UINT32_MAX : uint32_t(elapsed);
    if(duration>s->max_encode_us)s->max_encode_us=duration;
    if(!s->epoch_us) s->epoch_us=ended;
    return written;
  }
esp_err_t IRAM_ATTR StreamEncoder::reset(rmt_encoder_t* encoder){
    auto* s=reinterpret_cast<StreamEncoder*>(encoder);
    // IDF may reset at completion; keep diagnostics until the owner starts a job.
    return s->copy->reset(s->copy);
  }
inline esp_err_t newStreamEncoder(rmt_encoder_handle_t* result) {
  auto* memory=heap_caps_calloc(1,sizeof(StreamEncoder),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
  if(!memory) return ESP_ERR_NO_MEM;
  auto* s=new(memory) StreamEncoder;
  rmt_copy_encoder_config_t config{};
  const auto error=rmt_new_copy_encoder(&config,&s->copy);
  if(error!=ESP_OK) { s->~StreamEncoder();heap_caps_free(s);return error; }
  s->base.encode=StreamEncoder::encode;s->base.reset=StreamEncoder::reset;s->base.del=StreamEncoder::destroy;
  *result=&s->base;return ESP_OK;
}
}
#endif
