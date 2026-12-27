// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(ESP32) && (defined(USE_TMC2209) || defined(USE_GENERIC_STEPPER))
// Local experimental driver slot; recheck conflicts before rebasing upstream.
#define XDRV_125 125

#include "generic_stepper.h"

// Motion-capable builds remain disabled at boot. Enable is an explicit command.
#ifdef USE_TMC2209
#include "tmotor_runtime.h"
tmotor::HardwareBackend TmotorHardware;
tmotor::Runtime TmotorRuntime(TmotorHardware);
#include "tmc2209_tasmota.h"
#ifdef USE_WEBSERVER
#include "tmc2209_web.h"
#endif
#else
generic_stepper::Controller GenericStepper;
#endif

void CmndStepperStatus(void);
void CmndStepperMove(void);
void CmndStepperStop(void);

#ifdef USE_TMC2209
void CmndStepperHardwareTest(void);
void CmndStepperSpeed(void);
void CmndStepperAccel(void);
void CmndStepperMicrosteps(void);
void CmndStepperCurrent(void);
void CmndStepperHoldCurrent(void);
void CmndStepperHoldAfterMove(void);
void CmndStepperInterpolation(void);
void CmndStepperMode(void);
void CmndStepperEnable(void);
void CmndStepperReset(void);
void CmndStepperAddress(void);
void CmndStepperRsense(void);
void CmndStepperReverse(void);
void CmndStepperCurrentLimit(void);
const char kGenericStepperCommands[] PROGMEM = "Stepper|Status|Move|Stop|HardwareTest|Speed|Accel|Microsteps|Current|HoldCurrent|Mode|Enable|Reset|Address|Rsense|Reverse|CurrentLimit|HoldAfterMove|Interpolation";
#else
const char kGenericStepperCommands[] PROGMEM = "Stepper|Status|Move|Stop";
#endif
void (* const GenericStepperCommands[])(void) PROGMEM = {
  &CmndStepperStatus, &CmndStepperMove, &CmndStepperStop
#ifdef USE_TMC2209
  , &CmndStepperHardwareTest, &CmndStepperSpeed, &CmndStepperAccel,
  &CmndStepperMicrosteps, &CmndStepperCurrent, &CmndStepperHoldCurrent,
  &CmndStepperMode, &CmndStepperEnable, &CmndStepperReset, &CmndStepperAddress, &CmndStepperRsense, &CmndStepperReverse, &CmndStepperCurrentLimit, &CmndStepperHoldAfterMove, &CmndStepperInterpolation
#endif
};

__attribute__((noinline)) void CmndStepperStatus(void) {
#ifdef USE_TMC2209
  char json[2304]; TmotorStatusJson(json,sizeof(json));
  Response_P(PSTR("{\"Stepper\":%s}"),json);
#else
  Response_P(PSTR("{\"Stepper\":{\"State\":\"%s\",\"Error\":\"%s\","
      "\"Busy\":%s,\"PositionReferenced\":%s,\"Unit\":\"STEP_pulses\","
      "\"HardwareBackend\":%s}}"),
      generic_stepper::stateName(GenericStepper.state()),
      generic_stepper::errorName(GenericStepper.fault()),
      GenericStepper.busy() ? "true" : "false",
      GenericStepper.positionKnown() ? "true" : "false",
#ifdef USE_TMC2209
      "true"
#else
      "false"
#endif
  );
#endif
}

void CmndStepperMove(void) {
#ifdef USE_TMC2209
  int32_t pulses;
  const uint32_t previous=TmotorRuntime.moveId();
  const char* error=!generic_stepper::parsePulses(XdrvMailbox.data,XdrvMailbox.data_len,pulses) ? "InvalidMoveInteger" :
      TmotorInhibited() ? "SystemStopping" : !TmotorPinsFree() ? "PinsMissingOrInvalid" : TmotorRuntime.move(pulses);
  char id[32]; TmotorId(TmotorRuntime.moveId()!=previous ? TmotorRuntime.moveId() : 0,id,sizeof(id));
  Response_P(PSTR("{\"StepperMove\":{\"Accepted\":%s,\"MoveId\":\"%s\",\"Error\":\"%s\"}}"),
      !strcmp(error,"None")?"true":"false",id,error);
#else
  int32_t pulses;
  // Motion dispatch remains unavailable until the transport/job-ID protocol
  // and a verified hardware backend exist. Do not invent a job ID here.
  const generic_stepper::Error result =
      generic_stepper::parsePulses(XdrvMailbox.data, XdrvMailbox.data_len, pulses)
      ? generic_stepper::Error::HardwareLocked : generic_stepper::Error::InvalidMove;
  Response_P(PSTR("{\"StepperMove\":{\"Accepted\":false,\"Error\":\"%s\"}}"),
      generic_stepper::errorName(result));
#endif
}

void CmndStepperStop(void) {
  Response_P(PSTR("{\"StepperStop\":{\"Error\":\"%s\"}}"),
#ifdef USE_TMC2209
      TmotorRuntime.stop());
#else
      generic_stepper::errorName(GenericStepper.stop()));
#endif
}

#ifdef USE_TMC2209
void TmotorResult(const char* command,const char* error) {
  Response_P(PSTR("{\"%s\":{\"Error\":\"%s\"}}"),command,error);
}
bool TmotorNumber(int32_t& value) {
  if(XdrvMailbox.data && XdrvMailbox.data_len==1 && XdrvMailbox.data[0]=='0') { value=0; return true; }
  return generic_stepper::parsePulses(XdrvMailbox.data,XdrvMailbox.data_len,value);
}
void TmotorSettingValue(const char* key) {
  const auto& s=TmotorRuntime.settings();
  if(!strcmp(key,"Mode")) { Response_P(PSTR("{\"StepperMode\":\"%s\"}"),s.spread?"SpreadCycle":"StealthChop"); return; }
  if(!strcmp(key,"Rsense")) { Response_P(PSTR("{\"StepperRsense\":%u.%06u}"),s.rsense_uohm/1000000,s.rsense_uohm%1000000); return; }
  uint32_t value=0;
  if(!strcmp(key,"Speed")) value=s.speed;
  else if(!strcmp(key,"Accel")) value=s.accel;
  else if(!strcmp(key,"Microsteps")) value=s.microsteps;
  else if(!strcmp(key,"Current")) value=s.run;
  else if(!strcmp(key,"HoldCurrent")) value=s.hold;
  else if(!strcmp(key,"CurrentLimit")) value=s.current_limit;
  else if(!strcmp(key,"Address")) value=s.address;
  else if(!strcmp(key,"Reverse")) value=s.reverse;
  else if(!strcmp(key,"HoldAfterMove")) value=s.hold_after_move;
  else if(!strcmp(key,"Interpolation")) value=s.interpolate;
  Response_P(PSTR("{\"Stepper%s\":%u}"),key,value);
}
void TmotorSetting(const char* key) {
  if(!XdrvMailbox.data_len) { TmotorSettingValue(key); return; }
  auto settings=TmotorRuntime.settings();
  const char* error=TmotorRuntime.busy() ? "Busy" : tmotor::setSetting(settings,key,XdrvMailbox.data);
  if(!strcmp(error,"None")) error=TmotorApplySettings(settings);
  if(!strcmp(error,"None")) { TmotorSettingValue(key); return; }
  char command[32]; snprintf(command,sizeof(command),"Stepper%s",key);
  TmotorResult(command,error);
}
void CmndStepperSpeed() { TmotorSetting("Speed"); }
void CmndStepperAccel() { TmotorSetting("Accel"); }
void CmndStepperMicrosteps() { TmotorSetting("Microsteps"); }
void CmndStepperCurrent() { TmotorSetting("Current"); }
void CmndStepperHoldCurrent() { TmotorSetting("HoldCurrent"); }
void CmndStepperInterpolation() { TmotorSetting("Interpolation"); }
void CmndStepperHoldAfterMove() {
  if(XdrvMailbox.data_len) { TmotorSetting("HoldAfterMove"); return; }
  Response_P(PSTR("{\"StepperHoldAfterMove\":%u}"),TmotorRuntime.settings().hold_after_move?1:0);
}
void CmndStepperAddress() { TmotorSetting("Address"); }
void CmndStepperMode() { TmotorSetting("Mode"); }
void CmndStepperRsense() { TmotorSetting("Rsense"); }
void CmndStepperReverse() { TmotorSetting("Reverse"); }
void CmndStepperCurrentLimit() { TmotorSetting("CurrentLimit"); }
void CmndStepperEnable() {
  if(!XdrvMailbox.data_len) { Response_P(PSTR("{\"StepperEnable\":%u}"),TmotorRuntime.enabled()?1:0); return; }
  int32_t v=0;
  const char* error;
  if(!TmotorNumber(v) || (v!=0 && v!=1)) error="Expected_0_1";
  else if(v && TmotorInhibited()) error="SystemStopping";
  else if(!v) error=TmotorRuntime.stop();
  else if(strcmp(TmotorStorageError,"None")) error=TmotorStorageError;
  else if(!TmotorPinsFree()) error="PinsMissingOrInvalid";
  else error=TmotorRuntime.enable(); // Synchronous: UART/register/RMT/EN checks complete before reply.
  Response_P(PSTR("{\"StepperEnable\":{\"Error\":\"%s\",\"State\":\"%s\",\"Enabled\":%s}}"),
    error,TmotorRuntime.state(),TmotorRuntime.enabled()?"true":"false");
}
void CmndStepperReset() {
  TmotorResult("StepperReset",XdrvMailbox.data_len ? "UnexpectedArgument" : TmotorRuntime.resetPosition());
}
void CmndStepperHardwareTest(void) {
  if(TmotorInhibited()) { TmotorResult("StepperHardwareTest","SystemStopping"); return; }
  if(TmotorRuntime.enabled() || TmotorRuntime.busy()) { TmotorResult("StepperHardwareTest","DisableBeforeDiagnosis"); return; }
  const char confirmation[] = " CONFIRM_POWER_WIRING_EN";
  const bool confirmed = XdrvMailbox.data && XdrvMailbox.data_len == sizeof(confirmation) &&
      XdrvMailbox.data[0] >= '0' && XdrvMailbox.data[0] <= '3' &&
      !memcmp(XdrvMailbox.data + 1, confirmation, sizeof(confirmation) - 1);
  const bool free_pins=TmotorPinsFree();
  if (!confirmed || !free_pins) {
    Response_P(PSTR("{\"StepperHardwareTest\":{\"Error\":\"%s\",\"HardwareLocked\":true}}"),
        confirmed ? "PinsMissingOrInvalid" : "ExplicitConfirmationRequired");
    return;
  }
  const tmotor::Diagnostic d = TmotorHardware.diagnose(XdrvMailbox.data[0] - '0', true,TmotorRuntime.settings());
  Response_P(PSTR("{\"StepperHardwareTest\":{\"Error\":\"%s\",\"HardwareLocked\":true,"
      "\"Address\":%u,\"UartPort\":%d,\"Communication\":%s,\"RegistersVerified\":%s,\"IFCNT\":%u,"
      "\"GCONF\":%u,\"CHOPCONF\":%u,\"IOIN\":%u,\"DRV_STATUS\":%u,\"PWM_SCALE\":%u,"
      "\"IRUN\":%u,\"IHOLD\":%u,\"StealthChopRange\":%s,"
      "\"CurrentWriteAck\":%s,\"CurrentRegisterReadback\":\"NotSupported_WriteOnly\","
      "\"RmtAllocated\":%s,\"Cleanup\":%s,"
      "\"Stage\":\"%s\",\"Reason\":\"%s\",\"UartReady\":%s,\"IOINRead\":%s,"
      "\"ReadRegister\":%u,\"ReadResult\":\"%s\",\"RxBytes\":%u,"
      "\"ChopperRequested\":\"%s\",\"ChopperSelectionVerified\":%s,\"BestCurrentResolution\":%s}}"),
      generic_stepper::errorName(d.error), d.address, d.uart_port, d.communication ? "true" : "false",
      d.registers ? "true" : "false", d.ifcnt, d.gconf, d.chopconf, d.ioin, d.drv_status, d.pwm_scale,
      d.current.irun, d.current.ihold, d.current.stealthchop_range ? "true" : "false",
      d.current_write_ack ? "true" : "false", d.engine_checked ? "true" : "false", d.cleanup ? "true" : "false",
      d.stage, d.reason, d.uart_ready ? "true" : "false", d.ioin_read ? "true" : "false",
      d.read_register, d.read_result, d.rx_bytes,
      d.spreadcycle_requested ? "SpreadCycle" : "StealthChop",
      d.chopper_verified ? "true" : "false", d.current.best_resolution ? "true" : "false");
}
#endif

bool Xdrv125(uint32_t function) {
  switch (function) {
    case FUNC_COMMAND: return DecodeCommand(kGenericStepperCommands, GenericStepperCommands);
    case FUNC_ACTIVE: return true;
#ifdef USE_TMC2209
    case FUNC_PRE_INIT:
      TmotorInShutdownHook=TmotorInterruptsPaused=TmotorRestarting=false;
      snprintf(TmotorBootId,sizeof(TmotorBootId),"%08x%08x",esp_random(),esp_random());
      TmotorLoadSettings();
      if(TmotorPinsFree()) TmotorRuntime.bootDisable();
      break;
    case FUNC_LOOP:
    case FUNC_SLEEP_LOOP:
      if(TmotorRuntime.enabled() && !TmotorPinsFree()) TmotorRuntime.externalFault("PinConflict");
      TmotorRuntime.poll();
      TmotorFlushSettings();
      TmotorPublishEvent();
      break;
    // Full diagnostics are explicit StepperStatus responses, not telemetry.
    // Terminal movement events are independently published by TmotorPublishEvent.
    case FUNC_RESET_SETTINGS:
      TmotorRuntime.stop();
      TmotorApplySettings(tmotor::MotionSettings{});
      break;
#ifdef USE_WEBSERVER
    case FUNC_WEB_ADD_BUTTON:
      WSContentSend_P(HTTP_FORM_BUTTON,PSTR("tmc2209"),PSTR("Configure TMC2209"));
      break;
    case FUNC_WEB_ADD_HANDLER:
      WebServer_on(PSTR("/tmc2209"),HandleTmc2209);
      break;
#endif
    case FUNC_SAVE_SETTINGS:
    case FUNC_SAVE_BEFORE_RESTART:
      // These hooks also run on ordinary saves; only real shutdown hooks stop.
      // SettingsSave itself defers normal flash writes until the job finishes.
      break;
    case FUNC_INTERRUPT_STOP:
    case FUNC_ABOUT_TO_RESTART:
      TmotorInShutdownHook=true;
      if(function==FUNC_INTERRUPT_STOP) TmotorInterruptsPaused=true;
      if(function==FUNC_ABOUT_TO_RESTART) TmotorRestarting=true;
      if(TmotorRuntime.enabled() || TmotorRuntime.busy())
        TmotorRuntime.stop(function==FUNC_INTERRUPT_STOP ? "InterruptStop" : "Restart");
      TmotorPublishEvent();
      TmotorInShutdownHook=false;
      break;
    case FUNC_INTERRUPT_START:
      TmotorInterruptsPaused=false;
      break;
#endif
  }
  return false;
}
#endif
