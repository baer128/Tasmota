#define STEPPER_STREAM_SUITE
#include "test_universal.cpp"
#include <limits>
void configureStream(const char* speed="100000",const char* accel="1000000") {
  fresh();expect("Speed",speed,"None");expect("Accel",accel,"None");
}
void checkFreed() {
  assert(!fakeTask() && !fake::state.counter && !fake::state.counter_channel);
  assert(!fake::state.channel && !fake::state.encoder && !fake::state.installed[2]);
}
int main() {
  // User's exact failing configuration, including held completion and follow-up.
  configureStream("10000","50000");expect("Microsteps","16","None");
  expect("Interpolation","1","None");expect("HoldAfterMove","1","None");expect("Enable","1","None");
  // Two 64-run producer batches per 128-symbol callback, not an always-full ring.
  fake::state.producer_pumps=2;
  expect("Move","1600","true");drain();
  assert(TmotorRuntime.position()==1600 && TmotorRuntime.enabled() && TmotorRuntime.positionValid());
  uint64_t interval=0;unsigned pulse=0;
  for(size_t j=1;j<fake::state.symbols.size();++j) {
    const auto& symbol=fake::state.symbols[j];interval+=symbol.duration0+symbol.duration1;
    if(symbol.level1) {assert(interval==tmotor::motionTicks(pulse++,1600,10000,50000));interval=0;}
  }
  assert(pulse==1600 && interval==0);
  const auto report=TmotorHardware.streamReport();
  assert(report.valid && report.cause==0 && report.prepared==1600 && report.produced);
  assert(report.evaluations==1600 && report.yields>0);
  command("Status");assert(strstr(response,"\"StreamDiagnostic\":{") && strstr(response,"\"Cause\":\"None\""));
  assert(strlen(response)<sizeof(response)-1 && response[strlen(response)-1]=='}');
  expect("Move","-1600","true");drain();assert(TmotorRuntime.position()==0 && TmotorRuntime.enabled());
  expect("Enable","0","None");checkFreed();
  // Preserve every old planner interval while removing repeated whole-ramp searches.
  unsigned legacy_evaluations=0,legacy_index=0;
  while(legacy_index<1600) {
    const unsigned limit=legacy_index<800?800:1600;
    const auto ticks=tmotor::motionTicks(legacy_index,1600,10000,50000);++legacy_evaluations;
    unsigned lo=legacy_index+1,hi=limit;
    while(lo<hi) {const auto mid=lo+(hi-lo)/2;++legacy_evaluations;if(tmotor::motionTicks(mid,1600,10000,50000)==ticks)lo=mid+1;else hi=mid;}
    legacy_index=lo;
  }
  assert(legacy_evaluations==14352 && report.evaluations*8<legacy_evaluations);
  // Normal full-buffer transitions and a zero-output MEM_FULL retry are not faults.
  configureStream("10000","50000");expect("Enable","1","None");
  fake::state.auto_encode=false;fake::state.running=true;
  expect("Move","1600","true");assert(!fakeEncodeChunk(256));
  auto* normal=reinterpret_cast<tmotor::StreamEncoder*>(fake::state.active_encoder);
  assert(!fakeEncodeChunk(0) && normal->pending && normal->fault==0);
  fakeEncodeAll();fakeComplete();drain();assert(TmotorRuntime.positionValid());checkFreed();
  // Invalid copy encoder response is a distinct fault; it never becomes a fake EOF.
  configureStream();expect("Enable","1","None");fake::state.copy_no_progress=true;
  expect("Move","1600","true");drain();
  assert(!strcmp(TmotorRuntime.error(),"StreamUnderrun") && TmotorHardware.streamReport().cause==3);
  assert(!TmotorRuntime.positionValid());checkFreed();

  // Stable interval integration against an independent long-double time oracle.
  for(uint32_t n:{1U,2U,3U,17U,1000U,1000000U,tmotor::MaxJobPulses}) {
    for(uint32_t v:{1U,10000U,50000U,100000U,200000U}) {
      for(uint32_t a:{1U,64U,1000000U}) {
        const long double d=std::min(n/2.L,(long double)v*v/(2*a));
        const long double peak=sqrtl(2*a*d), ta=peak/a;
        auto time=[&](long double x) {
          if(x<=d)return sqrtl(2*x/a);
          if(x>=n-d)return 2*ta+(n-2*d)/peak-sqrtl(2*(n-x)/a);
          return ta+(x-d)/peak;
        };
        for(uint32_t i:{0U,n/2,n-1}) {
          const auto ticks=tmotor::motionTicks(i,n,v,a);
          const long double oracle=(time(i+1.L)-time(i))*tmotor::MotionClock;
          assert(ticks>=2*tmotor::StepHighTicks && fabsl(ticks-oracle)<2);
          assert(ticks==tmotor::motionTicks(n-1-i,n,v,a));
        }
      }
    }
  }
  // Each emitted run must match the per-interval oracle, including boundaries.
  for(unsigned n:{1U,2U,5U,100U,10001U}) for(unsigned v:{1U,400U,100000U,200000U}) {
    tmotor::StreamPlan plan;plan.begin(n,v,1000000);tmotor::IntervalRun run;unsigned i=0;
    while(plan.next(run)) {
      assert(run.count && run.ticks>=16);
      for(unsigned j=0;j<run.count;++j,++i) assert(run.ticks==tmotor::motionTicks(i,n,v,1000000));
    }
    assert(i==n);
  }
  assert(tmotor::motionTicks(100000,1000000,100000,1000000)==80);
  assert(tmotor::motionTicks(100000,1000000,200000,1000000)==40);
  for(const char* n:{"1","2","3","1000000","-1000000"}) {
    configureStream();expect("Enable","1","None");expect("Move",n,"true");
    const int count=abs(atoi(n));assert(fake::state.pulse_count==count);
    for(const auto& symbol:fake::state.symbols) {
      assert(symbol.duration0 && symbol.duration0<=4000 && symbol.duration1 && symbol.duration1<=4000);
      if(symbol.level1) assert(symbol.duration1==8);
    }
    assert(fake::state.tick_sum<=tmotor::jobTicks(count,100000,1000000));
    const long double seconds=tmotor::rampTime(count,count,100000,1000000)+.001L;
    assert(fabsl(fake::state.tick_sum-seconds*tmotor::MotionClock)<=count+2);
    drain();assert(TmotorRuntime.position()==atoi(n) && TmotorRuntime.positionValid());
    assert(events.back().find("Completed")!=std::string::npos);checkFreed();
  }
  for(const char* speed:{"10000","50000","100000","200000"}) {
    configureStream(speed);expect("Enable","1","None");expect("Move","1000000","true");
    assert(fake::state.pulse_count==1000000);
    const uint64_t bound=tmotor::jobTicks(1000000,atoi(speed),1000000);
    assert(fake::state.tick_sum<=bound && bound-fake::state.tick_sum<=1000002);
    drain();assert(TmotorRuntime.positionValid());checkFreed();
  }
  // Very long job, no proportional allocation and no 120-second deadline.
  configureStream("1","1");expect("Enable","1","None");fake::state.auto_encode=false;fake::state.running=true;
  expect("Move","2147450879","true");
  assert(sizeof(tmotor::StreamEncoder)<5000);
  fake::state.now+=121000;drain();assert(TmotorRuntime.busy());
  fake::state.now=UINT32_MAX-10;drain();assert(TmotorRuntime.busy());
  fake::state.now=20;drain();assert(TmotorRuntime.busy());
  expect("Stop","","Stopped");drain();checkFreed();
  configureStream();expect("Enable","1","None");
  for(const char* bad:{"2147450880","-2147450880","2147483648","9223372036854775807","9223372036854775808","-9223372036854775808","1e6"}) {
    command("Move",bad);assert(strstr(response,"\"Accepted\":false"));
  }
  // A counted edge discrepancy can never be reported Completed.
  for(int mismatch:{-1,1}) {
    configureStream();expect("Enable","1","None");fake::state.count_offset=mismatch;
    expect("Move","1000","true");drain();assert(!strcmp(TmotorRuntime.error(),"PositionMismatch"));
    assert(!TmotorRuntime.positionValid() && events.back().find("\"ExecutedKnown\":false")!=std::string::npos);checkFreed();
  }
  // Starve the real ring consumer; separately simulate an ISR arriving too late.
  for(unsigned fault=0;fault<2;++fault) {
    configureStream();expect("Enable","1","None");fake::state.auto_encode=false;fake::state.running=true;
    expect("Move","1000000","true");auto* stream=reinterpret_cast<tmotor::StreamEncoder*>(fake::state.active_encoder);
    if(!fault) {
      fake::state.skip_producer=true;
      while(!fakeEncodeChunk()) {}
      assert(stream->fault==1);
    } else {
      assert(!fakeEncodeChunk());fake::state.us+=stream->encoded_ticks/8+1;
      assert(fakeEncodeChunk());assert(stream->fault==2);
    }
    fakeComplete();drain();assert(!TmotorRuntime.positionValid() && !TmotorRuntime.enabled());
    assert(TmotorHardware.streamReport().valid && TmotorHardware.streamReport().cause==(fault?2U:1U));
    assert(events.back().find(fault?"TimingViolation":"StreamUnderrun")!=std::string::npos);checkFreed();
  }
  // An encoder that starts on time but consumes the remaining buffer time fails.
  configureStream();expect("Enable","1","None");fake::state.auto_encode=false;fake::state.running=true;
  expect("Move","1000000","true");assert(!fakeEncodeChunk());
  fake::state.copy_cost_us=100000;fakeEncodeChunk();fake::state.copy_cost_us=0;
  fakeComplete();drain();assert(!strcmp(TmotorRuntime.error(),"TimingViolation"));checkFreed();
  // Abort in acceleration, cruise and deceleration; no guessed partial position.
  for(int target:{128,20000,99700}) {
    configureStream("10000","100000");expect("Enable","1","None");fake::state.auto_encode=false;fake::state.running=true;
    expect("Move","100000","true");
    while(fake::state.pulse_count<target) assert(!fakeEncodeChunk());
    expect("Stop","","Stopped");drain();assert(!TmotorRuntime.positionValid());
    assert(events.back().find("Aborted")!=std::string::npos);checkFreed();
  }
  for(const char* api:{"heap_caps_calloc","pcnt_new_unit","pcnt_new_channel","pcnt_channel_set_edge_action","pcnt_channel_set_level_action","pcnt_unit_add_watch_point","pcnt_unit_enable"}) {
    configureStream();fake::state.fail=api;command("Enable","1");
    assert(!TmotorRuntime.enabled() && fake::state.en_low==0);checkFreed();
  }
  for(const char* api:{"xTaskCreatePinnedToCore","pcnt_unit_clear_count","pcnt_unit_start"}) {
    configureStream();expect("Enable","1","None");fake::state.fail=api;
    expect("Move","1000","StartFailed");drain();checkFreed();
  }
  for(const char* api:{"pcnt_unit_stop","pcnt_unit_get_count","pcnt_unit_disable","pcnt_del_channel","pcnt_del_unit","pcnt_unit_remove_watch_point"}) {
    configureStream();expect("Enable","1","None");expect("Move","1000","true");
    fake::state.fail=api;drain();assert(!TmotorRuntime.enabled() && !TmotorRuntime.positionValid());
    fake::state.fail.clear();expect("Reset","","None");checkFreed();
  }
  // Interpolation changes neither external pulse counts nor motion units.
  for(const char* mode:{"SpreadCycle","StealthChop"}) for(unsigned micro=1;micro<=256;micro*=2) for(const char* interpolate:{"0","1"}) {
    configureStream();expect("Current","260","None");expect("Mode",mode,"None");
    const auto text=std::to_string(micro);expect("Microsteps",text.c_str(),"None");expect("Interpolation",interpolate,"None");
    TmotorLoadSettings();assert(TmotorRuntime.settings().interpolate==bool(atoi(interpolate)));
    expect("Enable","1","None");assert(bool(fake::state.regs[0x6c]&(1U<<28))==bool(atoi(interpolate)));
    expect("Move","17","true");drain();assert(TmotorRuntime.position()==17);checkFreed();
  }
  configureStream();postDefaults();test_web.args["Interpolation"]="0";test_web.args["Speed"]="200000";HandleTmc2209();
  assert(!TmotorRuntime.settings().interpolate && TmotorRuntime.settings().speed==200000);
  command("Status");assert(strstr(response,"\"Interpolation\":false") && strstr(response,"\"MaxSpeed\":200000"));
  // Legacy schemas restore the formerly hardcoded interpolation=true.
  for(const char* version:{"1","2"}) {
    configureStream();expect("Interpolation","0","None");
    std::string json=files[TmotorConfigFile];
    json.replace(json.find("\"Version\":3"),11,std::string("\"Version\":")+version);
    json.erase(json.find("\"Interpolation\":0,"),18);
    if(*version=='1') json.erase(json.find("\"HoldAfterMove\":0,"),18);
    files[TmotorConfigFile]=json;TmotorLoadSettings();
    assert(!strcmp(TmotorStorageError,"None") && TmotorRuntime.settings().interpolate);
  }
  fresh();puts("PASS: streaming boundaries, million pulses, both signs, 64-bit time/position guards, independent PCNT mismatch, underrun/deadline faults, abort phases, resource failures, interpolation");
}
