#define USE_WEBSERVER
#define main diagnostic_suite_main
#include "test_backend.cpp"
#undef main
void command(const char* name,const char* payload="") {
  XdrvMailbox.data=const_cast<char*>(payload); XdrvMailbox.data_len=strlen(payload);
  requested_command=name;
  assert(Xdrv125(FUNC_COMMAND));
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
void drain() { Xdrv125(FUNC_LOOP); }
void postDefaults() {
  test_web.verb=HTTP_POST;
  test_web.args={{"token",TmotorBootId},{"confirm","1"},{"Address","3"},{"Rsense","0.12"},
    {"Microsteps","16"},{"Reverse","0"},{"Current","200"},{"HoldCurrent","85"},
    {"Interpolation","1"},{"HoldAfterMove","0"},{"CurrentLimit","200"},{"Mode","SpreadCycle"},{"Speed","100"},{"Accel","200"}};
}
#ifndef STEPPER_STREAM_SUITE
int main() {
  // Exercise the real dispatcher as well as setters/persistence. In the ESP32
  // ELF its frame must stay small even though FUNC_JSON_APPEND formats status.
  fresh();events.clear();
  const unsigned dispatch_before=command_dispatches;
  for(unsigned i=0;i<1000;++i) {
    const auto speed=std::to_string(i%2 ? 200000 : 10000);
    const auto accel=std::to_string(i%2 ? 1000000 : 50000);
    const auto microsteps=std::to_string(1U<<(i%9));
    expect("Speed",speed.c_str(),"None");
    expect("Accel",accel.c_str(),"None");
    expect("Microsteps",microsteps.c_str(),"None");
    expect("Interpolation",i%2 ? "1" : "0","None");
    TmotorLoadSettings();
    assert(TmotorRuntime.settings().speed==std::stoul(speed));
    assert(TmotorRuntime.settings().accel==std::stoul(accel));
    assert(TmotorRuntime.settings().microsteps==std::stoul(microsteps));
    assert(TmotorRuntime.settings().interpolate==bool(i%2));
    assert(!TmotorRuntime.enabled() && !TmotorRuntime.busy());
    assert(!strcmp(TmotorRuntime.state(),"Disabled") && TmotorRuntime.position()==0);
    assert(fake::state.calls.empty() && fake::state.tx.empty());
    assert(!fakeTask() && !fake::state.counter && !fake::state.channel && !fake::state.encoder);
    noMotion();
  }
  assert(command_dispatches-dispatch_before==4000 && events.empty());
  // Diagnostics require an explicit status request; telemetry stays quiet.
  response[0]=0;Xdrv125(FUNC_JSON_APPEND);
  assert(response[0]==0); // No unsolicited diagnostic telemetry.
  fresh(); events.clear();
  tmotor::MotionSettings defaults;
  assert(!strcmp(TmotorRuntime.configure(defaults),"None"));
  expect("Enable","1","None"); expect("Enable","0","None");
  expect("Current","260","RunExceedsCurrentLimit");
  for(const char* bad:{"0","-0.12","nan","inf","0.12x","0.12;1","1.000001","0.009999","1e-1","0.1234567",".12","0."})
    expect("Rsense",bad,"RsenseRange");
  expect("Reverse","2","Expected_0_1");
  expect("Rsense","0.12","None");
  assert(TmotorRuntime.settings().rsense_uohm==120000 && TmotorRuntime.settings().rsense_set);
  assert(files[TmotorConfigFile].find("\"Rsense\":0.120000")!=std::string::npos);
  expect("Reverse","1","None"); expect("Address","2","None");
  const auto saved=files[TmotorConfigFile];
  assert(!strcmp(TmotorRuntime.configure(defaults),"None"));
  TmotorLoadSettings();
  assert(TmotorRuntime.settings().reverse && TmotorRuntime.settings().address==2 && TmotorRuntime.settings().rsense_set);
  expect("Address","3","None");
  // Write, short-write and rename failures retain live settings and inhibit enable.
  for(unsigned failure=0;failure<3;++failure) {
    const auto old=files[TmotorConfigFile];
    save_fail=failure==0; short_write=failure==1; rename_fail=failure==2;
    expect("Speed","333","SettingsSaveFailed");
    assert(TmotorRuntime.settings().speed==100 && files[TmotorConfigFile]==old);
    expect("Enable","1","SettingsSaveFailed");
    save_fail=short_write=rename_fail=false; expect("Speed","100","None");
  }
  // Real upstream JSON parser + strict field parsing. No partial restoration.
  for(const char* broken:{"{","{}","null","{\"Version\":999}","{\"Rsense\":0}"}) {
    files[TmotorConfigFile]=broken; TmotorLoadSettings(); assert(!strcmp(TmotorStorageError,"SettingsInvalid"));
    assert(TmotorRuntime.settings().speed==100);
  }
  expect("Rsense","0.12","None");
  for(unsigned sense:{10000U,110000U,120000U,130000U,500000U,1000000U}) {
    auto s=defaults;s.rsense_uohm=sense;s.hold=200;s.current_limit=1000;s.reverse=true;s.rsense_set=true;
    char json[384]; assert(tmotor::encodeSettings(s,json,sizeof(json)));
    tmotor::MotionSettings loaded; assert(tmotor::decodeSettings(json,loaded));
    assert(loaded.rsense_uohm==sense && loaded.reverse && loaded.rsense_set);
    const auto p=tmotor::motionCurrent(loaded); assert(p.representable && p.run_ma<=200 && p.hold_ma<=p.run_ma);
  }
  auto s=defaults;s.rsense_uohm=10000;
  assert(tmotor::validateMotion(s)); // hold 85 mA below one register step at this shunt.
  s=defaults;s.rsense_uohm=1000000;s.run=1000;s.current_limit=1000;
  assert(tmotor::validateMotion(s)); // Above physical digital register range.
  fresh(); expect("Reverse","1","None");
  expect("Enable","1","None"); expect("Move","10","true");
  assert(fake::state.gpio[TMOTOR_DIR]==0); drain();
  assert(TmotorRuntime.position()==10 && events.back().find("Completed")!=std::string::npos);
  assert(events.back().find("\"Executed\":10")!=std::string::npos);
  const auto id=TmotorRuntime.moveId(); const size_t count=events.size();
  for(unsigned n=0;n<5;++n) drain();
  assert(events.size()==count);
  expect("Enable","1","None"); fake::state.running=true; expect("Move","-10","true");
  assert(fake::state.gpio[TMOTOR_DIR]==1 && TmotorRuntime.moveId()>id);
  expect("Reverse","0","Busy"); expect("Rsense","0.13","Busy"); expect("CurrentLimit","500","Busy");
  command("Status"); assert(strstr(response,"\"Busy\":true") && strstr(response,"\"Rsense\":0.120000"));
  expect("Stop","","Stopped"); assert(events.size()==count);
  drain(); assert(events.size()==count+1 && events.back().find("Aborted")!=std::string::npos);
  assert(events.back().find("\"Executed\":null")!=std::string::npos);
  expect("Stop","","None"); drain(); assert(events.size()==count+1);
  expect("Reset","","None"); expect("Enable","1","None"); expect("Move","1","true");
  fake::state.no_reply=true; fake::state.now+=101; drain();
  assert(events.back().find("Failed")!=std::string::npos && events.back().find("CommunicationLost")!=std::string::npos);
  fresh(); events.clear(); expect("Enable","1","None"); fake::state.fail="rmt_transmit";
  expect("Move","10","StartFailed"); drain(); assert(events.size()==1 && events.back().find("Failed")!=std::string::npos);
  fresh(); events.clear();
  // Incomplete/duplicate pin roles are rejected, without starting UART/motion.
  auto oldpins=pinmap; pinmap.erase(23); expect("Enable","1","PinsMissingOrInvalid");
  pinmap=oldpins; pinmap[25]=GPIO_TMC2209_STEP<<5; expect("Enable","1","PinsMissingOrInvalid");
  pinmap=oldpins;
  {
    reset(); fake::state.address=1;fake::state.regs[6]=0x21000005;fake::state.follow_en=true;fake::state.enable_pin=4;
    tmotor::HardwareBackend b;tmotor::Pins pins;pins.step=19;pins.dir=5;pins.enable=4;pins.rx=16;pins.tx=17;
    auto bad=pins;bad.step=bad.rx;assert(!b.setPins(bad));bad=pins;bad.step=35;assert(!b.setPins(bad));
    bad=pins;bad.tx=1;assert(!b.setPins(bad));
    bad=pins;bad.step=3;assert(!b.setPins(bad));
    fake::state.console_tx=17;assert(!b.setPins(pins));fake::state.console_tx=1;
    assert(b.setPins(pins));tmotor::Runtime rt(b);rt.bootDisable();
    auto config=defaults;config.address=1;config.rsense_set=true;
    assert(!strcmp(rt.configure(config),"None") && !strcmp(rt.enable(),"None"));
    assert(fake::state.uart_rx==16 && fake::state.uart_tx==17);
    assert(!strcmp(rt.move(16),"None"));rt.poll();assert(rt.position()==16 && fake::state.gpio[4]==1);
  }
  // Every persisted field round-trips through the actual upstream JSON parser.
  fresh(); auto all=defaults;all.address=1;all.rsense_uohm=130000;all.rsense_set=true;
  all.run=300;all.hold=100;all.current_limit=400;all.microsteps=32;all.reverse=true;
  all.speed=333;all.accel=777;all.spread=false;
  assert(!strcmp(TmotorApplySettings(all),"None"));
  assert(!strcmp(TmotorRuntime.configure(defaults),"None"));TmotorLoadSettings();
  char before[384],after[384];tmotor::encodeSettings(all,before,sizeof(before));
  tmotor::encodeSettings(TmotorRuntime.settings(),after,sizeof(after));assert(!strcmp(before,after));
  // Resolution changes invalidate a nonzero relative origin until explicit Reset.
  fresh();expect("Enable","1","None");expect("Move","10","true");drain();
  expect("Microsteps","32","None");expect("Enable","1","PositionUnknown");expect("Reset","","None");
  // Reentrant rule dispatch can start a subsequent job without duplicating its predecessor.
  fresh();events.clear();expect("Enable","1","None");expect("Move","1","true");
  event_callback=[](){event_callback=nullptr;expect("Enable","1","None");expect("Move","2","true");};
  drain();assert(TmotorRuntime.busy() && events.size()==1);drain();assert(events.size()==2);
  assert(events[0]!=events[1] && TmotorRuntime.position()==3);
  for(uint32_t hook:{FUNC_INTERRUPT_STOP,FUNC_ABOUT_TO_RESTART}) {
    fresh();events.clear();expect("Enable","1","None");fake::state.running=true;expect("Move","10","true");
    event_callback=[](){expect("Enable","1","SystemStopping");};
    Xdrv125(hook);event_callback=nullptr;
    assert(!TmotorRuntime.enabled() && fake::state.gpio[2]==1 && events.size()==1);
    if(hook==FUNC_INTERRUPT_STOP){expect("Enable","1","SystemStopping");Xdrv125(FUNC_INTERRUPT_START);}
    if(hook==FUNC_ABOUT_TO_RESTART) expect("Enable","1","SystemStopping");
  }
  // Successful Enable must survive periodic settings hooks while idle.
  fresh();expect("Enable","1","None");
  assert(strstr(response,"\"Enabled\":true") && !TmotorRuntime.busy());
  for(uint32_t hook:{FUNC_SAVE_SETTINGS,FUNC_SAVE_BEFORE_RESTART}) {
    for(unsigned n=0;n<3;++n) {Xdrv125(hook);fake::state.now+=101;drain();}
    assert(TmotorRuntime.enabled() && fake::state.gpio[2]==0 && fake::state.transmissions==0);
    command("Status");
    for(const char* field:{"\"State\":\"Enabled\"","\"Initialized\":true","\"Communication\":true","\"RegistersApplied\":true"})
      assert(strstr(response,field));
  }
  expect("Enable","1","None");assert(strstr(response,"\"Enabled\":true"));
  Xdrv125(FUNC_INTERRUPT_STOP);command("Status");
  assert(strstr(response,"InterruptStop") && !TmotorRuntime.enabled());
  Xdrv125(FUNC_INTERRUPT_START);assert(!TmotorRuntime.enabled());
  expect("Enable","1","None");Xdrv125(FUNC_ABOUT_TO_RESTART);
  assert(!strcmp(TmotorRuntime.disableReason(),"Restart") && !TmotorRuntime.enabled());
  // UART and resource initialization failures must never acknowledge Enable success.
  for(const char* fault:{"uart_driver_install","uart_read_bytes","rmt_new_tx_channel"}) {
    fresh();fake::state.fail=fault;command("Enable","1");
    assert(!strstr(response,"\"Error\":\"None\"") && strstr(response,"\"Enabled\":false"));
    assert(!TmotorRuntime.enabled() && fake::state.transmissions==0);
    assert(!strcmp(TmotorRuntime.disableReason(),"InitializationFailed"));
  }
  fresh();fake::state.no_reply=true;command("Enable","1");
  assert(!strstr(response,"\"Error\":\"None\"") && strstr(response,"\"Enabled\":false"));
  fresh();expect("Enable","1","None");fake::state.no_reply=true;fake::state.now+=101;drain();
  command("Status");assert(strstr(response,"CommunicationLost") && strstr(response,"\"Enabled\":false"));
  // SaveData 1: repeated one-second save attempts defer without stopping RMT.
  fresh();events.clear();expect("Enable","1","None");fake::state.running=true;expect("Move","160","true");
  const unsigned writes=settings_writes;
  for(unsigned second=0;second<5;++second) {
    fake::state.now+=1000;SettingsSave(0);Xdrv125(FUNC_SAVE_BEFORE_RESTART);drain();
    assert(TmotorRuntime.busy() && TmotorRuntime.enabled() && fake::state.gpio[2]==0);
    assert(settings_writes==writes && events.empty() && TmotorSavePending);
  }
  fakeComplete();drain();
  assert(settings_writes==writes+1 && !TmotorSavePending && TmotorRuntime.positionValid());
  assert(events.size()==1 && events[0].find("Completed")!=std::string::npos);
  // Forced saves and real shutdowns still abort, never silently keep position.
  fresh();expect("Enable","1","None");fake::state.running=true;expect("Move","10","true");
  SettingsSave(1);drain();assert(!TmotorRuntime.enabled() && !TmotorRuntime.positionValid());
  assert(!strcmp(TmotorRuntime.disableReason(),"ForcedSettingsSave"));
  fresh(); test_web.verb=HTTP_GET;test_web.args.clear();HandleTmc2209();
  assert(web_html.find("R_SENSE (ohm)")!=std::string::npos && web_html.find("method='post'")!=std::string::npos);
  assert(web_html.find("tcvalidate()")!=std::string::npos && web_html.find("min='0.01'")!=std::string::npos);
  web_authorized=false; const auto page=web_html;postDefaults();test_web.args["Reverse"]="1";HandleTmc2209();
  assert(web_html==page && !TmotorRuntime.settings().reverse);web_authorized=true;
  postDefaults();test_web.args["token"]="wrong";HandleTmc2209();assert(web_html.find("ConfirmationRequired")!=std::string::npos);
  postDefaults();test_web.args["Rsense"]="0.13";test_web.args["Reverse"]="1";HandleTmc2209();
  assert(TmotorRuntime.settings().rsense_uohm==130000 && TmotorRuntime.settings().reverse);
  command("Status");assert(strstr(response,"\"Rsense\":0.130000") && strstr(response,"\"Reverse\":1"));
  const auto file=files[TmotorConfigFile];
  for(const auto& bad:std::vector<std::pair<std::string,std::string>>{{"Rsense","nan"},{"Speed","0"},{"Accel","1000001"},{"Microsteps","3"},{"Reverse","2"},{"Address","4"},{"HoldCurrent","201"},{"CurrentLimit","199"},{"Mode","StealthChop"}}) {
    postDefaults();test_web.args[bad.first]=bad.second;HandleTmc2209();
    assert(files[TmotorConfigFile]==file && TmotorRuntime.settings().rsense_uohm==130000);
  }
  postDefaults();test_web.args.erase("Address");HandleTmc2209();assert(web_html.find("MissingParameter")!=std::string::npos);
  expect("Enable","1","None");fake::state.running=true;expect("Move","10","true");
  postDefaults();HandleTmc2209();assert(web_html.find("Busy")!=std::string::npos && files[TmotorConfigFile]==file);
  // Hold option: strict console query/validation, v1 compatibility, v2 persistence.
  fresh();command("HoldAfterMove");assert(!strcmp(response,"{\"StepperHoldAfterMove\":0}"));
  for(const char* bad:{"2","-1","true","1x","1.0","4294967296"}) {
    command("HoldAfterMove",bad);assert(!strstr(response,"\"Error\":\"None\""));
    assert(!TmotorRuntime.settings().hold_after_move);
  }
  expect("HoldAfterMove","1","None");const auto held_file=files[TmotorConfigFile];
  assert(held_file.find("\"Version\":3")!=std::string::npos);
  assert(!strcmp(TmotorRuntime.configure(defaults),"None"));
  Xdrv125(FUNC_PRE_INIT);command("HoldAfterMove");
  assert(!strcmp(response,"{\"StepperHoldAfterMove\":1}") && !TmotorRuntime.enabled());
  assert(fake::state.en_low==0 && fake::state.transmissions==0 && fake::state.gpio[2]==1);
  std::string legacy=held_file;
  // Build the old schema explicitly, independently of the new encoder.
  legacy="{\"Version\":1,\"Address\":3,\"Rsense\":0.12,\"RsenseSet\":1,\"Microsteps\":16,\"Reverse\":0,\"Current\":200,\"HoldCurrent\":85,\"CurrentLimit\":200,\"Mode\":\"SpreadCycle\",\"Speed\":100,\"Accel\":200}";
  files[TmotorConfigFile]=legacy;TmotorLoadSettings();
  assert(!strcmp(TmotorStorageError,"None") && !TmotorRuntime.settings().hold_after_move);
  assert(files[TmotorConfigFile]==legacy); // No boot migration write.
  for(const char* bad:{"2","-1","true","null","\"1\""}) {
    auto broken=held_file;const auto at=broken.find("\"HoldAfterMove\":1");
    broken.replace(at,17,std::string("\"HoldAfterMove\":")+bad);
    files[TmotorConfigFile]=broken;TmotorLoadSettings();assert(!strcmp(TmotorStorageError,"SettingsInvalid"));
  }
  fresh();expect("HoldAfterMove","1","None");expect("Enable","1","None");
  expect("HoldAfterMove","0","DisableBeforeConfig");
  const unsigned high=fake::state.en_high, register_writes=fake::state.writes;
  const size_t acquisitions=std::count(fake::state.calls.begin(),fake::state.calls.end(),"uart_driver_install");
  assert((fake::state.regs[0x10]&31)==2 && ((fake::state.regs[0x10]>>8)&31)==6);
  assert(fake::state.regs[0x11]==20 && ((fake::state.regs[0x10]>>16)&15)==1);
  events.clear();
  for(const char* move:{"160","-160","16"}) {
    fake::state.running=true;expect("Move",move,"true");expect("HoldAfterMove","0","Busy");
    SettingsSave(0);assert(TmotorSavePending);fakeComplete();drain();
    assert(TmotorRuntime.enabled() && !TmotorRuntime.busy() && TmotorRuntime.positionValid());
    assert(fake::state.gpio[2]==0 && fake::state.en_high==high);
    assert(fake::state.channel && fake::state.encoder && fake::state.installed[2]);
    assert(fake::state.writes==register_writes && !TmotorSavePending);
    command("Status");
    for(const char* field:{"\"State\":\"Enabled\"","\"HoldAfterMove\":true","\"Initialized\":true","\"RegistersApplied\":true"}) assert(strstr(response,field));
  }
  assert(TmotorRuntime.position()==16 && events.size()==3);
  assert(std::count(fake::state.calls.begin(),fake::state.calls.end(),"uart_driver_install")==int(acquisitions));
  expect("Enable","0","None");assert(fake::state.gpio[2]==1 && !TmotorRuntime.enabled());
  assert(TmotorRuntime.positionValid() && !fake::state.channel && !fake::state.installed[2]);
  expect("HoldAfterMove","0","None");expect("Enable","1","None");expect("Move","1","true");drain();
  assert(!TmotorRuntime.enabled() && fake::state.gpio[2]==1);
  // Hold never weakens abort, cleanup-failure, fault, timeout or restart safety.
  for(const char* action:{"Stop","Enable","uart_read_bytes","rmt_disable","Timeout","Restart","Interrupt"}) {
    fresh();events.clear();expect("HoldAfterMove","1","None");expect("Enable","1","None");
    fake::state.running=true;expect("Move","160","true");
    if(!strcmp(action,"Stop")) expect("Stop","","Stopped");
    else if(!strcmp(action,"Enable")) expect("Enable","0","Stopped");
    else if(!strcmp(action,"Restart")) Xdrv125(FUNC_ABOUT_TO_RESTART);
    else if(!strcmp(action,"Interrupt")) Xdrv125(FUNC_INTERRUPT_STOP);
    else if(!strcmp(action,"Timeout")) fake::state.now+=122001;
    else {fake::state.fail=action;fake::state.now+=101;if(!strcmp(action,"rmt_disable")) fakeComplete();}
    drain();assert(!TmotorRuntime.enabled() && !TmotorRuntime.positionValid() && fake::state.gpio[2]==1);
    assert(events.size()==1 && events[0].find("Completed")==std::string::npos);
    fake::state.fail.clear();
  }
  // Held completion may immediately schedule the next job from a Rules callback.
  fresh();events.clear();expect("HoldAfterMove","1","None");expect("Enable","1","None");
  expect("Move","1","true");
  event_callback=[](){event_callback=nullptr;expect("Move","2","true");};
  drain();assert(TmotorRuntime.busy());drain();
  assert(events.size()==2 && TmotorRuntime.position()==3 && TmotorRuntime.enabled());
  for(uint32_t hook:{FUNC_ABOUT_TO_RESTART,FUNC_INTERRUPT_STOP}) {
    fresh();expect("HoldAfterMove","1","None");expect("Enable","1","None");expect("Move","1","true");drain();
    Xdrv125(hook);assert(!TmotorRuntime.enabled() && fake::state.gpio[2]==1);
  }
  // Pending saves are also flushed after a manual abort, even without another tick.
  fresh();expect("HoldAfterMove","1","None");expect("Enable","1","None");fake::state.running=true;
  expect("Move","160","true");SettingsSave(0);const auto abort_writes=settings_writes;
  expect("Stop","","Stopped");drain();
  assert(!TmotorSavePending && settings_writes==abort_writes+1 && !TmotorRuntime.positionValid());
  // Continue UART supervision after a successful held move.
  fresh();expect("HoldAfterMove","1","None");expect("Enable","1","None");expect("Move","1","true");drain();
  fake::state.no_reply=true;fake::state.now+=101;drain();
  assert(!TmotorRuntime.enabled() && !TmotorRuntime.positionValid() && fake::state.gpio[2]==1);
  fresh();postDefaults();test_web.args["HoldAfterMove"]="1";HandleTmc2209();
  assert(TmotorRuntime.settings().hold_after_move && web_html.find("name='HoldAfterMove'")!=std::string::npos);
  const auto held_web=files[TmotorConfigFile];test_web.args["HoldAfterMove"]="2";HandleTmc2209();
  assert(files[TmotorConfigFile]==held_web && web_html.find("Expected_0_1")!=std::string::npos);
  fresh();
  puts("PASS: configurable pins, persistent decimal Rsense/current limit/reverse, native web handler validation/authentication, unique job results, deferred SaveData 1 saves, persistent HoldAfterMove, v1 migration, no EN glitch/reinit, hold faults/restart (host SDK/HTTP simulation)");
}

#endif
