// Host substitutes for IO only. Tests compile the real tmotor_backend.cpp.
#ifndef TMOTOR_FAKE_SDK_H
#define TMOTOR_FAKE_SDK_H
#include <stdint.h>
#include <stddef.h>
#include <array>
#include <cassert>
#include <deque>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include "tmotor_hardware.h"
#include "tmotor_policy.h"
#include <cstring>
#include <cctype>
#include <map>
#include "../../../lib/default/TasmotaSerial-3.7.0/src/TasmotaUartRegistry.h"
class __FlashStringHelper;
class String : public std::string {
 public:
  using std::string::string;
  String() = default;
  String(const std::string& s):std::string(s) {}
  String(const __FlashStringHelper* s):std::string(reinterpret_cast<const char*>(s)) {}
  void toLowerCase() { for(char& c:*this) c=std::tolower(static_cast<unsigned char>(c)); }
  bool startsWith(const String& s) const { return compare(0,s.size(),s)==0; }
};
#define pgm_read_byte(p) (*reinterpret_cast<const unsigned char*>(p))
#define strcmp_P strcmp
#define strcasecmp_P strcasecmp
#define SOC_GPIO_PIN_COUNT 40
#define GPIO_IS_VALID_GPIO(p) ((p)>=0 && (p)<40)
#define GPIO_IS_VALID_OUTPUT_GPIO(p) ((p)>=0 && (p)<34)
inline unsigned esp_random() { static unsigned n=100; return ++n; }
class Stream {
 public:
  virtual ~Stream() = default;
  virtual int available() = 0;
  virtual int read() = 0;
  virtual int peek() = 0;
  virtual void flush() = 0;
  virtual size_t write(uint8_t) = 0;
};
using esp_err_t = int;
using uart_port_t = int;
using gpio_num_t = int;
constexpr int ESP_OK=0, ESP_FAIL=-1, ESP_ERR_TIMEOUT=2, ESP_ERR_NO_MEM=3;
#define SOC_PCNT_SUPPORTED 1
constexpr int UART_DATA_8_BITS=8, UART_PARITY_DISABLE=0, UART_STOP_BITS_1=1;
constexpr int UART_HW_FLOWCTRL_DISABLE=0, UART_SCLK_DEFAULT=0, UART_PIN_NO_CHANGE=-1;
constexpr int GPIO_MODE_INPUT=1, GPIO_MODE_OUTPUT=2, GPIO_MODE_INPUT_OUTPUT=3, RMT_CLK_SRC_DEFAULT=0;
#define pdMS_TO_TICKS(x) (x)
#define IRAM_ATTR
struct uart_config_t { int baud_rate, data_bits, parity, stop_bits, flow_ctrl, source_clk; };
using rmt_channel_handle_t = void*;
enum rmt_encode_state_t {RMT_ENCODING_RESET=0,RMT_ENCODING_COMPLETE=1,RMT_ENCODING_MEM_FULL=2};
struct rmt_encoder_t {
 size_t (*encode)(rmt_encoder_t*,rmt_channel_handle_t,const void*,size_t,rmt_encode_state_t*);
 esp_err_t (*reset)(rmt_encoder_t*);esp_err_t (*del)(rmt_encoder_t*);
};
using rmt_encoder_handle_t = rmt_encoder_t*;
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
union rmt_symbol_word_t { struct { unsigned duration0:15, level0:1, duration1:15, level1:1; }; uint32_t val; };
#pragma GCC diagnostic pop
struct rmt_tx_channel_config_t { int gpio_num, clk_src, resolution_hz, mem_block_symbols, trans_queue_depth; };
struct rmt_copy_encoder_config_t {};
struct rmt_tx_done_event_data_t { size_t num_symbols; };
struct rmt_tx_event_callbacks_t { bool (*on_trans_done)(rmt_channel_handle_t,const rmt_tx_done_event_data_t*,void*); };
struct rmt_transmit_config_t { int loop_count; struct { int eot_level, queue_nonblocking; } flags; };
namespace fake {
struct State {
  std::string fail;
  std::vector<std::string> calls;
  TasmotaUartRegistry registry;
  bool installed[3] = {false,false,false};
  int8_t console_rx=3, console_tx=1;
  bool channel=false, encoder=false, bad_crc=false, wrong_master=false, bad_gconf=false;
  bool drop_write=false, force_en_low=false, foreign_install=false, no_echo=false, no_reply=false;
  bool wrong_register=false, truncated_reply=false;
  bool spread_changes=false, running=false, follow_en=false;
  std::vector<rmt_symbol_word_t> symbols;
  rmt_tx_event_callbacks_t callbacks{}; void* callback_context=nullptr;
  bool counter=false,counter_channel=false,counter_enabled=false,counter_running=false;
  int pulse_count=0,count_offset=0;
  unsigned encode_budget=0;
  uint64_t us=1, tick_sum=0;
  unsigned copy_cost_us=0,producer_pumps=8;
  bool copy_no_progress=false;
  bool skip_producer=false, auto_encode=true;
  rmt_encoder_handle_t active_encoder=nullptr;
  unsigned gpio[40] = {};
  unsigned gpio_mode[40] = {};
  unsigned now=0, enabled=0, transmissions=0, en_low=0, en_high=0, writes=0, gconf_writes=0;
  uint8_t address=0;
  int enable_pin=TMOTOR_ENABLE, uart_rx=-1, uart_tx=-1;
  std::array<uint32_t,128> regs{};
  std::vector<uint8_t> tx, read_regs;
  std::deque<uint8_t> rx;
  State() { regs[6]=0x21000001; regs[0x6c]=0x10000053; regs[2]=254; }
};
extern State state;
inline bool ok(const char* api) { state.calls.emplace_back(api); return state.fail != api; }
inline void receiveByte(uint8_t b) {
  auto& s=state; s.tx.push_back(b);
  if (s.tx.size()<4) return;
  bool write = s.tx[2] & 0x80;
  if (write && s.tx.size()<8) return;
  if(!s.no_echo) for(uint8_t echo:s.tx) s.rx.push_back(echo);
  uint8_t reg=s.tx[2]&0x7f;
  if(s.tx[1]==s.address) {
    if(write) {
      ++s.writes;
      if(!s.drop_write) {
        s.regs[reg]=(uint32_t(s.tx[3])<<24)|(uint32_t(s.tx[4])<<16)|(uint32_t(s.tx[5])<<8)|s.tx[6];
        s.regs[2]=(s.regs[2]+1)&255;
        if(reg==0) ++s.gconf_writes;
      }
    } else {
      s.read_regs.push_back(reg);
      uint32_t v=s.regs[reg];
      if(reg==6 && s.follow_en) v=(v & ~1U) | s.gpio[s.enable_pin];
      if(reg==6 && s.spread_changes && s.gconf_writes) v ^= 1U<<8;
      if(reg==0 && s.bad_gconf && s.gconf_writes) v ^= 16;
      uint8_t reply[]={5,uint8_t(s.wrong_master?0:255),uint8_t(s.wrong_register?reg+1:reg),uint8_t(v>>24),uint8_t(v>>16),uint8_t(v>>8),uint8_t(v),0};
      reply[7]=tmotor::crc(reply,7) ^ (s.bad_crc?1:0);
      if(!s.no_reply) for(unsigned i=0;i<(s.truncated_reply?3U:8U);++i) s.rx.push_back(reply[i]);
    }
  }
  s.tx.clear();
}
}
inline uint32_t millis() { return fake::state.now; }
inline int uart_driver_install(int port,int,int,int,void*,int) {
  if(!fake::ok("uart_driver_install") || fake::state.installed[port]) {
    if(fake::state.foreign_install) fake::state.installed[port]=true;
    return ESP_FAIL;
  }
  fake::state.installed[port]=true; return ESP_OK;
}
inline int uart_driver_delete(int port) {
  if(!fake::ok("uart_driver_delete")) return ESP_FAIL;
  fake::state.installed[port]=false; return ESP_OK;
}
inline int uart_param_config(int,const uart_config_t* c) {
  return fake::ok("uart_param_config") && c->baud_rate==115200 ? ESP_OK:ESP_FAIL;
}
inline int uart_set_pin(int,int tx,int rx,int,int) {
  fake::state.uart_tx=tx; fake::state.uart_rx=rx;
  return fake::ok("uart_set_pin") && GPIO_IS_VALID_OUTPUT_GPIO(tx) && GPIO_IS_VALID_GPIO(rx) ? ESP_OK:ESP_FAIL;
}
inline int uart_flush_input(int) { fake::state.rx.clear(); return fake::ok("uart_flush_input")?ESP_OK:ESP_FAIL; }
inline int uart_wait_tx_done(int,int) { return fake::ok("uart_wait_tx_done")?ESP_OK:ESP_FAIL; }
inline int uart_write_bytes(int,const void* bytes,size_t count) {
  if(!fake::ok("uart_write_bytes")) return -1;
  auto p=static_cast<const uint8_t*>(bytes);
  for(size_t i=0;i<count;++i) fake::receiveByte(p[i]);
  return int(count);
}
inline int uart_read_bytes(int,void* out,size_t,int) {
  ++fake::state.now;
  if(!fake::ok("uart_read_bytes")) return -1;
  if(fake::state.rx.empty()) return 0;
  *static_cast<uint8_t*>(out)=fake::state.rx.front(); fake::state.rx.pop_front(); return 1;
}
inline int uart_get_buffered_data_len(int,size_t* n) { *n=fake::state.rx.size(); return ESP_OK; }
inline int gpio_set_level(int pin,int level) {
  if(pin==fake::state.enable_pin && level) ++fake::state.en_high;
  if(pin==fake::state.enable_pin && !level) ++fake::state.en_low;
  if(!fake::ok("gpio_set_level")) return ESP_FAIL;
  fake::state.gpio[pin]=level; return ESP_OK;
}
inline int gpio_set_direction(int pin,int mode) {
  if(!fake::ok("gpio_set_direction")) return ESP_FAIL;
  fake::state.gpio_mode[pin]=mode; return ESP_OK;
}
// ESP-IDF returns zero when the input buffer is disabled, even for a HIGH output.
inline int gpio_get_level(int pin) {
  return fake::state.force_en_low || !(fake::state.gpio_mode[pin]&GPIO_MODE_INPUT)
      ? 0 : fake::state.gpio[pin];
}
inline int gpio_reset_pin(int) { return fake::ok("gpio_reset_pin")?ESP_OK:ESP_FAIL; }
inline int rmt_new_tx_channel(const rmt_tx_channel_config_t*,void** p) {
  if(!fake::ok("rmt_new_tx_channel")) return ESP_FAIL;
  *p=&fake::state.channel; fake::state.channel=true; return ESP_OK;
}
inline int rmt_tx_register_event_callbacks(void*, const rmt_tx_event_callbacks_t* cb, void* context) {
  if(!fake::ok("rmt_tx_register_event_callbacks")) return ESP_FAIL;
  fake::state.callbacks=*cb; fake::state.callback_context=context; return ESP_OK;
}
inline void fakeComplete() {
  fake::state.running=false;
  if(fake::state.callbacks.on_trans_done) fake::state.callbacks.on_trans_done(nullptr,nullptr,fake::state.callback_context);
}
inline size_t fakeCopyEncode(rmt_encoder_t*,void*,const void* data,size_t n,rmt_encode_state_t* state) {
  assert(n==sizeof(rmt_symbol_word_t));
  if(fake::state.copy_no_progress){*state=RMT_ENCODING_RESET;return 0;}
  if(!fake::state.encode_budget) { *state=RMT_ENCODING_MEM_FULL;return 0; }
  const auto symbol=*static_cast<const rmt_symbol_word_t*>(data);
  fake::state.us+=fake::state.copy_cost_us;
  fake::state.tick_sum+=symbol.duration0+symbol.duration1;
  if(fake::state.symbols.size()<200000) fake::state.symbols.push_back(symbol);
  if(fake::state.counter_running) fake::state.pulse_count+=symbol.level0+symbol.level1;
  *state=--fake::state.encode_budget ? RMT_ENCODING_COMPLETE : rmt_encode_state_t(RMT_ENCODING_COMPLETE|RMT_ENCODING_MEM_FULL);
  return 1;
}
inline int fakeCopyReset(rmt_encoder_t*) {return ESP_OK;}
inline int fakeCopyDelete(rmt_encoder_t*) {fake::state.encoder=false;return ESP_OK;}
inline int rmt_new_copy_encoder(const rmt_copy_encoder_config_t*,rmt_encoder_handle_t* p) {
  if(!fake::ok("rmt_new_copy_encoder")) return ESP_FAIL;
  static rmt_encoder_t copy{fakeCopyEncode,fakeCopyReset,fakeCopyDelete};
  *p=&copy;fake::state.encoder=true;return ESP_OK;
}
inline int rmt_del_encoder(rmt_encoder_handle_t p) {
  if(!fake::ok("rmt_del_encoder")) return ESP_FAIL;
  return p->del(p);
}
struct FakeTask {void (*fn)(void*);void* arg;};
using TaskHandle_t=FakeTask*;
inline TaskHandle_t& fakeTask() {static TaskHandle_t task=nullptr;return task;}
constexpr int pdPASS=1;
struct FakeYield {};
inline void vTaskDelay(unsigned) {throw FakeYield{};}
inline void vTaskSuspend(void*) {throw FakeYield{};}
inline int xPortGetCoreID() {return 1;}
inline int xTaskCreatePinnedToCore(void(*fn)(void*),const char*,unsigned,void* arg,unsigned,TaskHandle_t* task,int) {
 if(!fake::ok("xTaskCreatePinnedToCore")) return 0;
 *task=new FakeTask{fn,arg};fakeTask()=*task;return pdPASS;
}
inline void vTaskDelete(TaskHandle_t task) { if(fakeTask()==task) fakeTask()=nullptr;delete task; }
inline void fakePump() {
 if(fakeTask() && !fake::state.skip_producer) {try {fakeTask()->fn(fakeTask()->arg);} catch(const FakeYield&) {}}
}
inline int64_t esp_timer_get_time() {return fake::state.us;}
inline bool fakeEncodeChunk(unsigned budget=128) {
 auto e=fake::state.active_encoder;assert(e);
 for(unsigned i=0;i<fake::state.producer_pumps;++i) fakePump();
 fake::state.encode_budget=budget;rmt_encode_state_t state=RMT_ENCODING_RESET;
 e->encode(e,nullptr,nullptr,0,&state);
 return state&RMT_ENCODING_COMPLETE;
}
inline void fakeEncodeAll() {while(!fakeEncodeChunk()) {}}
inline int rmt_del_channel(void*) {
  if(!fake::ok("rmt_del_channel")) return ESP_FAIL;
  fake::state.channel=false; fake::state.callbacks={}; fake::state.callback_context=nullptr; return ESP_OK;
}
inline int rmt_enable(void*) { if(!fake::ok("rmt_enable")) return ESP_FAIL; ++fake::state.enabled; return ESP_OK; }
inline int rmt_disable(void*) { return fake::ok("rmt_disable")?ESP_OK:ESP_FAIL; }
inline int rmt_transmit(void*,rmt_encoder_handle_t encoder,const void*,size_t,const rmt_transmit_config_t*) {
  if(!fake::ok("rmt_transmit")) return ESP_FAIL;
  ++fake::state.transmissions;fake::state.symbols.clear();fake::state.tick_sum=0;fake::state.active_encoder=encoder;
  if(fake::state.auto_encode) fakeEncodeAll();
  if(!fake::state.running) fakeComplete();
  return ESP_OK;
}
inline int rmt_tx_wait_all_done(void*,int timeout) {
  if(timeout!=0 || !fake::ok("rmt_tx_wait_all_done")) return ESP_FAIL;
  return fake::state.running ? ESP_ERR_TIMEOUT : ESP_OK;
}
using pcnt_unit_handle_t=void*;
using pcnt_channel_handle_t=void*;
struct pcnt_unit_config_t {int high_limit,low_limit;struct {unsigned accum_count;} flags;};
struct pcnt_chan_config_t {int edge_gpio_num,level_gpio_num;};
constexpr int PCNT_CHANNEL_EDGE_ACTION_INCREASE=1,PCNT_CHANNEL_EDGE_ACTION_HOLD=0,PCNT_CHANNEL_LEVEL_ACTION_KEEP=0;
inline int pcnt_new_unit(const pcnt_unit_config_t*,void** p) {if(!fake::ok("pcnt_new_unit"))return ESP_FAIL;fake::state.counter=true;*p=&fake::state.counter;return ESP_OK;}
inline int pcnt_new_channel(void*,const pcnt_chan_config_t*,void** p) {if(!fake::ok("pcnt_new_channel"))return ESP_FAIL;fake::state.counter_channel=true;*p=&fake::state.counter_channel;return ESP_OK;}
inline int pcnt_channel_set_edge_action(void*,int,int) {return fake::ok("pcnt_channel_set_edge_action")?ESP_OK:ESP_FAIL;}
inline int pcnt_channel_set_level_action(void*,int,int) {return fake::ok("pcnt_channel_set_level_action")?ESP_OK:ESP_FAIL;}
inline int pcnt_unit_add_watch_point(void*,int) {return fake::ok("pcnt_unit_add_watch_point")?ESP_OK:ESP_FAIL;}
inline int pcnt_unit_remove_watch_point(void*,int) {return fake::ok("pcnt_unit_remove_watch_point")?ESP_OK:ESP_FAIL;}
inline int pcnt_unit_enable(void*) {if(!fake::ok("pcnt_unit_enable"))return ESP_FAIL;fake::state.counter_enabled=true;return ESP_OK;}
inline int pcnt_unit_disable(void*) {if(!fake::ok("pcnt_unit_disable"))return ESP_FAIL;fake::state.counter_enabled=false;return ESP_OK;}
inline int pcnt_unit_start(void*) {if(!fake::ok("pcnt_unit_start"))return ESP_FAIL;fake::state.counter_running=true;return ESP_OK;}
inline int pcnt_unit_stop(void*) {if(!fake::ok("pcnt_unit_stop"))return ESP_FAIL;fake::state.counter_running=false;return ESP_OK;}
inline int pcnt_unit_clear_count(void*) {if(!fake::ok("pcnt_unit_clear_count"))return ESP_FAIL;fake::state.pulse_count=0;return ESP_OK;}
inline int pcnt_unit_get_count(void*,int* count) {if(!fake::ok("pcnt_unit_get_count"))return ESP_FAIL;*count=fake::state.pulse_count+fake::state.count_offset;return ESP_OK;}
inline int pcnt_del_channel(void*) {if(!fake::ok("pcnt_del_channel"))return ESP_FAIL;fake::state.counter_channel=false;return ESP_OK;}
inline int pcnt_del_unit(void*) {if(!fake::ok("pcnt_del_unit"))return ESP_FAIL;fake::state.counter=false;return ESP_OK;}
constexpr int MALLOC_CAP_INTERNAL=1, MALLOC_CAP_8BIT=2;
inline void* heap_caps_calloc(size_t n,size_t size,int) { return fake::ok("heap_caps_calloc") ? calloc(n,size):nullptr; }
inline void heap_caps_free(void* p) { free(p); }
#endif
