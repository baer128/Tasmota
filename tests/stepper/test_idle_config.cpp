#define STEPPER_STREAM_SUITE
#include "test_universal.cpp"
void scalar(const char* key,const char* payload,const char* json) {
  command(key,payload);assert(!strcmp(response,json));
}
void reenterConfiguration() {
  assert(!strcmp(TmotorRuntime.move(16),"ConfigurationBusy"));
  assert(!strcmp(TmotorRuntime.enable(),"ConfigurationBusy"));
  assert(!strcmp(TmotorRuntime.configure(TmotorRuntime.settings()),"ConfigurationBusy"));
  assert(!strcmp(TmotorRuntime.resetPosition(),"ConfigurationBusy"));
}
int main() {
  fresh();events.clear();
  scalar("Speed","160","{\"StepperSpeed\":160}");
  scalar("Speed","","{\"StepperSpeed\":160}");
  scalar("Accel","800","{\"StepperAccel\":800}");
  scalar("Microsteps","16","{\"StepperMicrosteps\":16}");
  scalar("Mode","SpreadCycle","{\"StepperMode\":\"SpreadCycle\"}");
  scalar("Rsense","0.12","{\"StepperRsense\":0.120000}");
  scalar("HoldAfterMove","1","{\"StepperHoldAfterMove\":1}");
  expect("Enable","1","None");
  expect("Move","16","true");drain();
  assert(TmotorRuntime.enabled() && TmotorRuntime.position()==16);
  const auto id=TmotorRuntime.moveId();const auto event=events.back();
  const auto calls=fake::state.calls.size();const auto writes=fake::state.writes;
  const auto highs=fake::state.en_high,lows=fake::state.en_low;
  save_callback=reenterConfiguration;
  scalar("Speed","1600","{\"StepperSpeed\":1600}");
  scalar("Accel","8000","{\"StepperAccel\":8000}");
  save_callback=nullptr;
  assert(TmotorRuntime.enabled() && !TmotorRuntime.busy() && TmotorRuntime.positionValid());
  assert(TmotorRuntime.position()==16 && TmotorRuntime.moveId()==id && events.back()==event && events.size()==1);
  assert(fake::state.calls.size()==calls && fake::state.writes==writes && fake::state.en_high==highs && fake::state.en_low==lows && fake::state.gpio[2]==0);
  // Readback, regular SettingsSave and next-move waveform use the new values.
  TmotorLoadSettings();SettingsSave(0);
  assert(TmotorRuntime.settings().speed==1600 && TmotorRuntime.settings().accel==8000);
  assert(TmotorRuntime.enabled() && fake::state.en_high==highs);
  command("Status");
  for(const char* field:{"Enabled","Busy","Error","Speed","Accel","Microsteps","HoldAfterMove","LastMoveId","LastResult","LastPulseCount","StreamDiagnostic"})
    assert(strstr(response,(std::string("\"")+field+"\":").c_str()));
  assert(!strstr(response,"CurrentProvisional"));
  char json[4096];strcpy(json,response);JsonParser parser(json);assert(parser.getRootObject()["Stepper"].isObject());
  response[0]=0;Xdrv125(FUNC_JSON_APPEND);assert(!response[0]);
  for(const char* key:{"Speed","Accel","Microsteps","Current","HoldCurrent","CurrentLimit","Address","Rsense","Reverse","Mode","HoldAfterMove","Interpolation"}) {
    command(key);assert(!strstr(response,"\"Stepper\":{") && !strstr(response,"StreamDiagnostic"));
  }
  fake::state.running=true;expect("Move","160","true");
  const auto* stream=reinterpret_cast<tmotor::StreamEncoder*>(fake::state.active_encoder);
  assert(stream && stream->plan.hz==1600 && stream->plan.accel==8000);
  const auto stored=files[TmotorConfigFile];
  expect("Speed","160","Busy");expect("Accel","800","Busy");expect("Speed","0","Busy");
  assert(files[TmotorConfigFile]==stored && TmotorRuntime.settings().speed==1600);
  fakeComplete();drain();assert(TmotorRuntime.enabled() && TmotorRuntime.position()==176);
  assert(events.back().find("\"State\":\"Completed\"")!=std::string::npos && events.back().find("\"ExecutedKnown\":true")!=std::string::npos);
  // Every failed transaction preserves both live timing and holding output.
  for(int failure=0;failure<3;++failure) {
    save_fail=failure==0;short_write=failure==1;rename_fail=failure==2;
    expect("Speed","1234","SettingsSaveFailed");
    assert(TmotorRuntime.settings().speed==1600 && files[TmotorConfigFile]==stored);
    assert(TmotorRuntime.enabled() && fake::state.gpio[2]==0 && fake::state.en_high==highs);
    save_fail=short_write=rename_fail=false;
    scalar("Speed","1600","{\"StepperSpeed\":1600}");
  }
  expect("Speed","0","SpeedRange");expect("Accel","1000001","AccelRange");
  expect("Microsteps","32","DisableBeforeConfig");expect("Rsense","0.13","DisableBeforeConfig");
  // A stop/fault during persistence must not be undone by the commit.
  save_callback=[](){TmotorRuntime.externalFault("CommunicationLost");};
  scalar("Accel","9000","{\"StepperAccel\":9000}");save_callback=nullptr;
  assert(!TmotorRuntime.enabled() && !TmotorRuntime.positionValid() && fake::state.gpio[2]==1);
  assert(!strcmp(TmotorRuntime.error(),"CommunicationLost"));
  scalar("Speed","160","{\"StepperSpeed\":160}");
  assert(!TmotorRuntime.enabled());expect("Enable","1","PositionUnknown_ResetRequired");
  // Configured Rsense is always used, including old files with RsenseSet=0.
  fresh();scalar("Rsense","0.13","{\"StepperRsense\":0.130000}");
  const auto plan=tmotor::motionCurrent(TmotorRuntime.settings());
  assert(plan.irun==6 && plan.run_ma>185 && plan.run_ma<186);
  auto legacy=files[TmotorConfigFile];const auto at=legacy.find("\"RsenseSet\":1");assert(at!=std::string::npos);
  legacy.replace(at,13,"\"RsenseSet\":0");files[TmotorConfigFile]=legacy;TmotorLoadSettings();
  expect("Enable","1","None");assert(TmotorHardware.diagnostic().current.irun==plan.irun);
  assert(std::fabs(TmotorHardware.diagnostic().current.run_ma-plan.run_ma)<0.001);
  assert(TmotorHardware.diagnostic().current.run_ma<190); // Would be ~199 if Rsense were fixed at 0.12.
  expect("Enable","0","None");
  puts("PASS: enabled-idle timing transaction, no EN/UART interruption, reentrant move exclusion, persistence rollback, fault stop, compact JSON, Berry status fields, configured Rsense");
}
