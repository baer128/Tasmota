// SPDX-License-Identifier: GPL-3.0-or-later
// Tasmota adapter: GPIO roles, durable settings, status and deferred rules events.
#ifndef TMC2209_TASMOTA_H
#define TMC2209_TASMOTA_H
#ifndef USE_UFILESYS
#error "USE_TMC2209 requires USE_UFILESYS for persistent motor configuration"
#endif
#include "tmc2209_settings.h"
#include <esp_system.h>
static const char TmotorConfigFile[]="/tmc2209.json";
static const char TmotorTempFile[]="/tmc2209.tmp";
static const char* TmotorStorageError="None";
static char TmotorBootId[17]="0000000000000000";
// Rules may synchronously call commands while a shutdown event is dispatched.
static bool TmotorInShutdownHook=false, TmotorInterruptsPaused=false, TmotorRestarting=false;
bool TmotorInhibited() { return TmotorInShutdownHook || TmotorInterruptsPaused || TmotorRestarting; }

// Only normal SettingsSave(0) is deferred. Forced saves (OTA/reset) stop first.
static bool TmotorSavePending=false;
void SettingsSave(uint8_t rotate);
bool TmotorDeferSettingsSave(uint8_t rotate) {
  if(TmotorRuntime.busy()) {
    if(!rotate) { TmotorSavePending=true; return true; }
    TmotorRuntime.stop("ForcedSettingsSave");
  }
  TmotorSavePending=false;
  return false;
}
void TmotorFlushSettings() {
  if(TmotorSavePending && !TmotorRuntime.busy()) SettingsSave(0);
}

bool TmotorPinsFree() {
  const uint16_t roles[]={GPIO_TMC2209_STEP,GPIO_TMC2209_DIR,GPIO_TMC2209_EN,GPIO_TMC2209_RX,GPIO_TMC2209_TX};
  for(uint16_t role:roles) {
    if(!PinUsed(role)) return false;
    unsigned count=0;
    for(unsigned pin=0;pin<SOC_GPIO_PIN_COUNT;++pin) if((GetPin(pin)>>5)==role) ++count;
    if(count!=1) return false;
  }
  tmotor::Pins pins;
  pins.step=Pin(GPIO_TMC2209_STEP); pins.dir=Pin(GPIO_TMC2209_DIR); pins.enable=Pin(GPIO_TMC2209_EN);
  pins.rx=Pin(GPIO_TMC2209_RX); pins.tx=Pin(GPIO_TMC2209_TX);
  return TmotorHardware.setPins(pins);
}
bool TmotorSaveSettings(const tmotor::MotionSettings& next) {
  char json[384];
  if(!tmotor::encodeSettings(next,json,sizeof(json))) return false;
  if(TfsLoadString(TmotorConfigFile)==json) return true;
  // Read back before rename: TfsSaveFile alone does not detect short writes.
  if(!TfsSaveFile(TmotorTempFile,reinterpret_cast<const uint8_t*>(json),strlen(json)) ||
      TfsLoadString(TmotorTempFile)!=json || !TfsRenameFile(TmotorTempFile,TmotorConfigFile) ||
      TfsLoadString(TmotorConfigFile)!=json) return false;
  return true;
}
const char* TmotorApplySettings(const tmotor::MotionSettings& next) {
  if(TmotorInhibited()) return "SystemStopping";
  const char* error=TmotorRuntime.canConfigure(next);
  if(strcmp(error,"None")) return error;
  if(!TmotorSaveSettings(next)) return TmotorStorageError="SettingsSaveFailed";
  TmotorStorageError="None";
  return TmotorRuntime.configure(next);
}
void TmotorLoadSettings() {
  TmotorStorageError="None";
  if(!TfsFileExists(TmotorConfigFile)) return; // Provisional defaults cannot enable.
  String json=TfsLoadString(TmotorConfigFile);
  tmotor::MotionSettings settings;
  if(!tmotor::decodeSettings(const_cast<char*>(json.c_str()),settings) ||
      strcmp(TmotorRuntime.configure(settings),"None")) TmotorStorageError="SettingsInvalid";
}
void TmotorId(uint32_t id,char* out,size_t size) {
  if(id) snprintf(out,size,"%s-%u",TmotorBootId,id); else out[0]=0;
}
void TmotorStatusJson(char* out,size_t size) {
  const auto& s=TmotorRuntime.settings(); const auto p=tmotor::motionCurrent(s);
  const auto& d=TmotorHardware.diagnostic(); const auto& last=TmotorRuntime.lastResult();
  char id[32],last_id[32]; TmotorId(TmotorRuntime.moveId(),id,sizeof(id)); TmotorId(last.id,last_id,sizeof(last_id));
  const bool pins=TmotorPinsFree();
  const auto& sr=TmotorHardware.streamReport();
  snprintf(out,size,"{\"State\":\"%s\",\"Error\":\"%s\",\"StorageError\":\"%s\",\"DisableReason\":\"%s\",\"HardwareBackend\":true,"
    "\"HardwareLocked\":false,\"Initialized\":%s,\"PinsConfigured\":%s,\"Communication\":%s,\"Enabled\":%s,\"Busy\":%s,"
    "\"Position\":%lld,\"PositionExact\":\"%lld\",\"PositionValid\":%s,\"AbsolutePosition\":false,\"Unit\":\"Microsteps\",\"RequestedMove\":%d,"
    "\"MoveId\":\"%s\",\"LastMoveId\":\"%s\",\"LastResult\":\"%s\",\"LastError\":\"%s\","
    "\"Address\":%u,\"Rsense\":%u.%06u,\"RsenseConfigured\":%s,\"CurrentProvisional\":true,\"Reverse\":%u,"
    "\"Mode\":\"%s\",\"Microsteps\":%u,\"Speed\":%u,\"Accel\":%u,\"Current\":%u,\"HoldCurrent\":%u,\"CurrentLimit\":%u,"
    "\"NominalRun_uA\":%u,\"NominalHold_uA\":%u,\"IRUN\":%u,\"IHOLD\":%u,\"VSENSE\":%u,"
    "\"RegistersApplied\":%s,\"CurrentRegisterReadback\":\"NotSupported_WriteOnly\","
    "\"SpeedUnit\":\"Microsteps/s\",\"AccelUnit\":\"Microsteps/s^2\",\"MaxMoveMicrosteps\":2147450879,\"MaxSpeed\":200000,\"HardwareValidatedMaxSpeed\":0,\"PulseVerification\":\"PCNT_GPIO\",\"TimeoutPolicy\":\"PlannedDurationPlusMargin\",\"LastPulseCount\":%d,\"Interpolation\":%s,\"HoldAfterMove\":%s,\"StreamDiagnostic\":{\"Valid\":%s,\"Cause\":\"%s\",\"ProducerDone\":%s,\"PlannedSteps\":%u,\"PreparedSteps\":%u,\"QueuedRuns\":%u,\"EncodeCalls\":%u,\"BufferYields\":%u,\"MaxEncode_us\":%u,\"MaxPlanBatch_us\":%u,\"Prefill_us\":%u,\"PlanEvaluations\":%u,\"MinQueuedRuns\":%u,\"CopyState\":%u,\"CopyCount\":%u}}",
    TmotorRuntime.state(),TmotorRuntime.error(),TmotorStorageError,TmotorRuntime.disableReason(),TmotorRuntime.enabled()?"true":"false",pins?"true":"false",
    TmotorRuntime.enabled()&&d.communication?"true":"false",TmotorRuntime.enabled()?"true":"false",TmotorRuntime.busy()?"true":"false",
    (long long)TmotorRuntime.position(),(long long)TmotorRuntime.position(),TmotorRuntime.positionValid()?"true":"false",TmotorRuntime.requested(),
    id,last_id,last.state,last.error,s.address,s.rsense_uohm/1000000,s.rsense_uohm%1000000,s.rsense_set?"true":"false",s.reverse?1:0,
    s.spread?"SpreadCycle":"StealthChop",s.microsteps,s.speed,s.accel,s.run,s.hold,s.current_limit,
    unsigned(p.run_ma*1000),unsigned(p.hold_ma*1000),p.irun,p.ihold,p.vsense?1:0,
    TmotorRuntime.enabled()&&d.registers&&d.current_write_ack?"true":"false",TmotorHardware.lastPulseCount(),s.interpolate?"true":"false",s.hold_after_move?"true":"false",
    sr.valid?"true":"false",tmotor::streamCause(sr.cause),sr.produced?"true":"false",sr.planned,sr.prepared,sr.queued,
    sr.calls,sr.yields,sr.max_encode_us,sr.max_fill_us,sr.prefill_us,sr.evaluations,sr.min_queue,sr.copy_state,sr.copy_count);
}
void TmotorPublishEvent() {
  tmotor::MoveResult result;
  if(!TmotorRuntime.takeEvent(result)) return;
  char id[32],executed[16]; TmotorId(result.id,id,sizeof(id));
  if(result.executed_known) snprintf(executed,sizeof(executed),"%d",result.requested);
  else strcpy(executed,"null");
  Response_P(PSTR("{\"Stepper\":{\"MoveId\":\"%s\",\"State\":\"%s\",\"Requested\":%d,\"Executed\":%s,\"ExecutedKnown\":%s,\"Error\":\"%s\",\"Unit\":\"Microsteps\"}}"),
    id,result.state,result.requested,executed,result.executed_known?"true":"false",result.error);
  MqttPublishPrefixTopicRulesProcess_P(RESULT_OR_STAT,PSTR("Stepper"));
}
#endif
