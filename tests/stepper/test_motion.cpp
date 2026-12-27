// Exercise the real console table, runtime, controller and backend with simulated SDK IO.
#define main diagnostic_suite_main
#include "test_backend.cpp"
#undef main
#include "tmotor_motion.h"
void command(const char* name,const char* payload="") {
  XdrvMailbox.data=const_cast<char*>(payload); XdrvMailbox.data_len=strlen(payload);
  std::string table=kGenericStepperCommands;
  size_t from=table.find('|')+1; unsigned index=0;
  while(from<table.size()) {
    size_t end=table.find('|',from); if(end==std::string::npos) end=table.size();
    if(table.substr(from,end-from)==name) { GenericStepperCommands[index](); return; }
    ++index; from=end+1;
  }
  assert(false);
}
void expect(const char* name,const char* payload,const char* error) {
  command(name,payload);
  const bool setting=std::string("|Speed|Accel|Microsteps|Current|HoldCurrent|CurrentLimit|Mode|Address|Rsense|Reverse|HoldAfterMove|Interpolation|").find(std::string("|")+name+"|")!=std::string::npos;
  const bool ok=setting && !strcmp(error,"None") ? (!strstr(response,"Error") && strstr(response,(std::string("\"Stepper")+name+"\":").c_str())) : strstr(response,error)!=nullptr;
  if(!ok) fprintf(stderr,"%s %s => %s expected %s\n",name,payload,response,error);
  assert(ok);
}
void fresh() {
  TmotorInShutdownHook=TmotorInterruptsPaused=TmotorRestarting=false; event_callback=nullptr;
  fake::state.fail.clear();
  TmotorRuntime.stop(); TmotorPublishEvent(); TmotorRuntime.resetPosition();
  tmotor::MotionSettings defaults; defaults.rsense_set=true; defaults.current_limit=1000;
  assert(!strcmp(TmotorRuntime.configure(defaults),"None"));
  TmotorStorageError="None"; save_fail=rename_fail=short_write=false; files.clear();
  reset(); fake::state.address=3; fake::state.regs[6]=0x2100000d;
  fake::state.follow_en=true; pin_conflict=false;
}
void pulseCheck(unsigned count) {
  unsigned highs=0; uint64_t ticks=0;
  for(const auto& p:fake::state.symbols) {
    assert(p.duration0 && p.duration0<=32767 && p.duration1 && p.duration1<=32767);
    highs+=p.level0+p.level1; ticks+=p.duration0+p.duration1;
  }
  assert(highs==count);
  const auto& s=TmotorRuntime.settings();
  uint64_t expected=tmotor::MotionClock/1000;
  for(unsigned i=0;i<count;++i) expected+=tmotor::motionTicks(i,count,s.speed,s.accel);
  assert(ticks==expected && ticks<=tmotor::jobTicks(count,s.speed,s.accel));
}
int main() {
  assert(fake::state.calls.empty());
  command("Status"); assert(strstr(response,"\"Enabled\":false"));
  Xdrv125(FUNC_LOOP); assert(fake::state.calls.empty());
  expect("Move","10","EnableRequired"); assert(fake::state.transmissions==0);
  Xdrv125(FUNC_PRE_INIT); assert(fake::state.gpio[2]==1);
  assert(fake::state.en_low==0 && fake::state.transmissions==0 && fake::state.writes==0);
  auto defaults=tmotor::MotionSettings{};
  auto p=tmotor::motionCurrent(defaults);
  assert(p.irun==6 && p.ihold==2 && p.run_ma<200 && p.hold_ma>85 && p.hold_ma<85.5);
  for(const char* name:{"Speed","Accel","Microsteps","Current","HoldCurrent","Address","Enable"}) {
    for(const char* invalid:{"x","1.5","-1","2147483648","10000000000","1x"}) { command(name,invalid); assert(!strstr(response,"\"Error\":\"None\"")); }
    command(name); assert(strstr(response, (std::string("\"Stepper")+name+"\":").c_str()));
  }
  fresh();
  expect("Speed","0","SpeedRange"); expect("Speed","200001","SpeedRange");
  expect("Speed","1","None"); expect("Speed","10000","None");
  expect("Speed","100","None");
  expect("Accel","0","AccelRange"); expect("Accel","1000001","AccelRange");
  expect("Accel","1","None"); expect("Accel","1000000","None"); expect("Accel","200","None");
  for(const char* v:{"0","3","255","257","65536"}) expect("Microsteps",v,"MicrostepsPowerOfTwo");
  expect("Speed","1","None");
  for(const char* v:{"1","2","4","8","16","32","64","128","256"}) expect("Microsteps",v,"None");
  expect("Accel","1000000","None"); expect("Accel","1000001","AccelRange");
  expect("Speed","10000","None"); expect("Speed","200001","SpeedRange");
  expect("Microsteps","16","None"); expect("Accel","200","None"); expect("Speed","100","None");
  expect("Current","28","CurrentRange"); expect("Current","1001","CurrentRange");
  expect("HoldCurrent","28","HoldCurrentRange"); expect("HoldCurrent","201","HoldCurrentRange");
  expect("HoldCurrent","29","None"); expect("Current","29","None");
  expect("Current","1000","CurrentNotRepresentable"); // New VSENSE range: 29 mA is below one unit.
  expect("Current","200","None"); expect("HoldCurrent","85","None");
  expect("Current","1000","None"); expect("Current","200","None");
  expect("Mode","StealthChop","StealthChopRequires"); expect("Mode","typo","ExpectedSpread");
  expect("Current","260","None"); expect("Mode","StealthChop","None");
  expect("Current","200","StealthChopRequires"); expect("Mode","SpreadCycle","None"); expect("Current","200","None");
  expect("Address","4","AddressRange"); for(const char* a:{"0","1","2","3"}) expect("Address",a,"None");
  expect("Enable","2","Expected_0_1"); expect("Reset","1","UnexpectedArgument");
  pin_conflict=true; expect("Enable","1","PinsMissingOrInvalid"); assert(fake::state.en_low==0); pin_conflict=false;
  expect("Enable","1","None"); assert(TmotorRuntime.enabled() && fake::state.transmissions==0);
  assert((fake::state.regs[0x6c]&15)==3 && fake::state.regs[0x22]==0 && fake::state.regs[0x10]==0x10602);
  expect("Speed","100","None"); expect("Reset","","DisableBeforeReset");
  expect("HardwareTest","3 CONFIRM_POWER_WIRING_EN","DisableBeforeDiagnosis");
  expect("Move","2147450880","MovePulseLimit"); expect("Move","-2147450880","MovePulseLimit"); expect("Move","0","InvalidMove");
  fake::state.running=true;
  expect("Move","10","\"Accepted\":true"); pulseCheck(10);
  expect("Move","-10","Busy"); expect("Reset","","Busy"); expect("Speed","80","Busy");
  for(unsigned i=0;i<10;++i) { fake::state.now+=101; Xdrv125(FUNC_LOOP); assert(TmotorRuntime.busy()); }
  assert(!TmotorRuntime.positionValid());
  fakeComplete(); Xdrv125(FUNC_LOOP);
  assert(!TmotorRuntime.enabled() && TmotorRuntime.position()==10 && TmotorRuntime.positionValid());
  assert(fake::state.gpio[TMOTOR_ENABLE]==1 && !fake::state.channel && !fake::state.installed[2]);
  expect("Move","-10","EnableRequired"); expect("Enable","1","None");
  expect("Move","-10","\"Accepted\":true"); assert(fake::state.gpio[TMOTOR_DIR]==0);
  Xdrv125(FUNC_LOOP); assert(TmotorRuntime.position()==0);
  expect("Enable","1","None"); fake::state.running=true; expect("Move","4096","true"); pulseCheck(4096);
  expect("Stop","","Stopped"); TmotorPublishEvent(); assert(!TmotorRuntime.positionValid() && fake::state.gpio[TMOTOR_ENABLE]==1);
  expect("Enable","1","PositionUnknown"); expect("Reset","","None");
  expect("Enable","1","None"); expect("Move","1","true"); expect("Enable","0","Stopped"); TmotorPublishEvent();
  expect("Reset","","None");
  // Long low-rate intervals use LOW-only continuation symbols without extra STEP edges.
  fresh(); expect("Speed","1","None"); expect("Accel","1","None"); expect("Microsteps","1","None");
  expect("Enable","1","None"); assert(tmotor::jobTicks(120,1,1)>120ULL*tmotor::MotionClock);
  expect("Move","2","true"); pulseCheck(2); Xdrv125(FUNC_LOOP);
  // New motor/pin/transport faults stop immediately and invalidate position.
  for(const char* failure:{"uart_read_bytes","rmt_tx_wait_all_done"}) {
    fresh(); expect("Enable","1","None"); fake::state.running=true; expect("Move","10","true");
    fake::state.fail=failure; if(!strcmp(failure,"rmt_tx_wait_all_done")) fakeComplete(); fake::state.now+=101; Xdrv125(FUNC_LOOP);
    assert(!TmotorRuntime.enabled() && !TmotorRuntime.positionValid() && fake::state.gpio[2]==1);
  }
  for(uint32_t hook:{FUNC_ABOUT_TO_RESTART,FUNC_INTERRUPT_STOP}) {
    fresh(); expect("Enable","1","None"); fake::state.running=true; expect("Move","10","true");
    Xdrv125(hook); assert(!TmotorRuntime.enabled() && fake::state.gpio[2]==1);
  }
  for(const char* failure:{"uart_driver_install","uart_param_config","uart_set_pin","uart_read_bytes","rmt_new_tx_channel","rmt_new_copy_encoder","rmt_tx_register_event_callbacks"}) {
    fresh(); fake::state.fail=failure; command("Enable","1");
    assert(!TmotorRuntime.enabled() && fake::state.transmissions==0 && fake::state.en_low==0);
  }
  for(const char* failure:{"xTaskCreatePinnedToCore","rmt_enable","rmt_transmit"}) {
    fresh(); expect("Enable","1","None"); fake::state.fail=failure; expect("Move","10","StartFailed");
    assert(fake::state.gpio[2]==1 && !TmotorRuntime.positionValid());
  }
  fresh(); expect("Enable","1","None"); fake::state.running=true; expect("Move","10","true");
  fake::state.now+=122001; Xdrv125(FUNC_LOOP); assert(!strcmp(TmotorRuntime.error(),"Timeout"));
  fresh(); expect("Enable","1","None"); fake::state.regs[0x6f]=2; fake::state.now+=101; Xdrv125(FUNC_LOOP);
  assert(!strcmp(TmotorRuntime.error(),"DriverUnavailable"));
  fresh(); expect("Enable","1","None"); fake::state.running=true; expect("Move","1","true");
  fake::state.fail="rmt_disable"; command("Stop"); assert(!strcmp(TmotorRuntime.error(),"CleanupFailed"));
  assert(fake::state.channel && fake::state.encoder && fake::state.gpio[2]==1);
  expect("Enable","1","PositionUnknown"); fake::state.fail.clear(); expect("Reset","","None");
  fresh(); expect("Enable","1","None"); fake::state.running=true; expect("Move","10","true");
  pin_conflict=true; Xdrv125(FUNC_LOOP); assert(!strcmp(TmotorRuntime.error(),"PinConflict"));
  for(uint8_t reg:{uint8_t(6),uint8_t(0),uint8_t(0x6c)}) {
    fresh(); expect("Enable","1","None");
    fake::state.regs[reg]^=reg==6 ? 1U<<8 : 16U;
    for(unsigned i=0;i<4;++i) { fake::state.now+=101; Xdrv125(FUNC_LOOP); }
    assert(!TmotorRuntime.enabled() && !strcmp(TmotorRuntime.error(),"DriverUnavailable"));
  }
  fresh(); expect("Enable","1","None"); fake::state.running=true; expect("Move","10","true");
  fake::state.fail="gpio_set_level"; expect("Stop","","CleanupFailed");
  fake::state.fail.clear(); TmotorPublishEvent(); expect("Reset","","None");
  for(const char* micro:{"1","16","256"}) {
    fresh(); expect("Speed","30","None"); expect("Microsteps",micro,"None");
    expect("Enable","1","None"); expect("Move","10","true");
    pulseCheck(10); Xdrv125(FUNC_LOOP);
    assert(TmotorRuntime.position()==10);
    expect("Enable","1","None"); expect("Move","-10","true");
    pulseCheck(10); Xdrv125(FUNC_LOOP); assert(TmotorRuntime.position()==0);
    expect("Enable","1","None"); expect("Move","1","true");
    pulseCheck(1); Xdrv125(FUNC_LOOP); assert(TmotorRuntime.position()==1);
    command("Status");
    assert(strstr(response,"\"Unit\":\"Microsteps\""));
    assert(strstr(response,"\"MaxMoveMicrosteps\":2147450879"));
    assert(strstr(response,"\"SpeedUnit\":\"Microsteps/s\""));
    assert(strstr(response,"\"AccelUnit\":\"Microsteps/s^2\""));
  }
  // Independent oracle: 200 pulses at 100/s, 200/s^2 take 2.5 s + setup.
  // Resolution changes angular distance only, never pulse count or timing.
  std::vector<rmt_symbol_word_t> baseline;
  for(const char* micro:{"1","2","4","8","16","32","64","128","256"}) {
    fresh(); expect("Microsteps",micro,"None");
    expect("Enable","1","None"); expect("Move","200","true"); pulseCheck(200);
    uint64_t ticks=0;
    for(const auto& symbol:fake::state.symbols) ticks+=symbol.duration0+symbol.duration1;
    assert(ticks>=20008000 && ticks<=20008200);
    if(baseline.empty()) baseline=fake::state.symbols;
    assert(baseline.size()==fake::state.symbols.size());
    for(size_t i=0;i<baseline.size();++i) {
      const auto& a=baseline[i]; const auto& b=fake::state.symbols[i];
      assert(a.duration0==b.duration0 && a.duration1==b.duration1 && a.level0==b.level0 && a.level1==b.level1);
    }
    Xdrv125(FUNC_LOOP); assert(TmotorRuntime.position()==200);
    expect("Speed","1","None"); expect("Accel","1","None");
    expect("Enable","1","None"); assert(tmotor::jobTicks(120,1,1)>120ULL*tmotor::MotionClock);
    expect("Move","2","true"); pulseCheck(2); Xdrv125(FUNC_LOOP);
    expect("Speed","10000","None"); expect("Accel","1000000","None");
    expect("Enable","1","None"); expect("Move","4096","true"); pulseCheck(4096);
    Xdrv125(FUNC_LOOP);
  }
  fresh(); expect("Current","260","None"); expect("Mode","StealthChop","None");
  expect("Enable","1","None"); assert(!tmotor::spreadCycleSelected(fake::state.regs[0],fake::state.regs[6]));
  expect("Move","1","true"); Xdrv125(FUNC_LOOP); assert(TmotorRuntime.position()==1);
  fresh();
  for(unsigned n:{1U,16U,160U,4096U}) for(uint32_t speed:{1U,100U,10000U}) {
    for(unsigned i=0;i<n;++i) {
      auto a=tmotor::motionTicks(i,n,speed,200);
      auto b=tmotor::motionTicks(n-1-i,n,speed,200);
      assert(a>=2 && (a>b?a-b:b-a)<=1);
    }
  }
  puts("PASS: all motion commands/ranges, microstep move/speed/accel units and resolution-independent timing, current quantization, asynchronous RMT ramp, reversal, stop, reset, faults, cleanup, restart hooks (simulated IO)");
}
