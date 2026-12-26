// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(ESP32) && defined(USE_GENERIC_STEPPER)
// Local experimental driver slot; recheck conflicts before rebasing upstream.
#define XDRV_125 125

#include "generic_stepper.h"

// Motion-capable builds remain disabled at boot. Enable is an explicit command.
#ifdef USE_TMOTOR_BACKEND
#include "tmotor_runtime.h"
tmotor::HardwareBackend TmotorHardware;
tmotor::Runtime TmotorRuntime(TmotorHardware);
#else
generic_stepper::Controller GenericStepper;
#endif

void CmndStepperStatus(void);
void CmndStepperMove(void);
void CmndStepperStop(void);

#ifdef USE_TMOTOR_BACKEND
void CmndStepperHardwareTest(void);
void CmndStepperSpeed(void);
void CmndStepperAccel(void);
void CmndStepperMicrosteps(void);
void CmndStepperCurrent(void);
void CmndStepperHoldCurrent(void);
void CmndStepperMode(void);
void CmndStepperEnable(void);
void CmndStepperReset(void);
void CmndStepperAddress(void);
const char kGenericStepperCommands[] PROGMEM = "Stepper|Status|Move|Stop|HardwareTest|Speed|Accel|Microsteps|Current|HoldCurrent|Mode|Enable|Reset|Address";
#else
const char kGenericStepperCommands[] PROGMEM = "Stepper|Status|Move|Stop";
#endif
void (* const GenericStepperCommands[])(void) PROGMEM = {
  &CmndStepperStatus, &CmndStepperMove, &CmndStepperStop
#ifdef USE_TMOTOR_BACKEND
  , &CmndStepperHardwareTest, &CmndStepperSpeed, &CmndStepperAccel,
  &CmndStepperMicrosteps, &CmndStepperCurrent, &CmndStepperHoldCurrent,
  &CmndStepperMode, &CmndStepperEnable, &CmndStepperReset, &CmndStepperAddress
#endif
};

void CmndStepperStatus(void) {
#ifdef USE_TMOTOR_BACKEND
  const auto& s=TmotorRuntime.settings();
  const auto p=tmotor::motionCurrent(s);
  char position[24]; snprintf(position,sizeof(position),"%lld",(long long)TmotorRuntime.position());
  Response_P(PSTR("{\"Stepper\":{\"State\":\"%s\",\"Error\":\"%s\",\"HardwareBackend\":true,"
      "\"HardwareLocked\":false,\"Enabled\":%s,\"Busy\":%s,\"Position\":%s,\"PositionValid\":%s,"
      "\"AbsolutePosition\":false,\"Unit\":\"Microsteps\",\"RequestedMove\":%d,"
      "\"Address\":%u,\"Mode\":\"%s\",\"Microsteps\":%u,\"Speed\":%u,\"Accel\":%u,"
      "\"Current\":%u,\"HoldCurrent\":%u,\"NominalRun_uA\":%u,\"NominalHold_uA\":%u,"
      "\"Sense_uOhm\":%u,\"CurrentProvisional\":true,\"IRUN\":%u,\"IHOLD\":%u,"
      "\"SpeedUnit\":\"FullSteps/s\",\"AccelUnit\":\"FullSteps/s^2\",\"MaxMoveMicrosteps\":%u,\"MaxDuration_s\":120,\"HoldAfterMove\":false}}"),
      TmotorRuntime.state(),TmotorRuntime.error(),TmotorRuntime.enabled()?"true":"false",
      TmotorRuntime.busy()?"true":"false",position,TmotorRuntime.positionValid()?"true":"false",
      TmotorRuntime.requested(),s.address,s.spread?"SpreadCycle":"StealthChop",s.microsteps,
      s.speed,s.accel,s.run,s.hold,unsigned(p.run_ma*1000),unsigned(p.hold_ma*1000),
      unsigned(TMOTOR_R_SENSE_OHM*1000000+0.5),p.irun,p.ihold,tmotor::MaxJobPulses);
#else
  Response_P(PSTR("{\"Stepper\":{\"State\":\"%s\",\"Error\":\"%s\","
      "\"Busy\":%s,\"PositionReferenced\":%s,\"Unit\":\"STEP_pulses\","
      "\"HardwareBackend\":%s}}"),
      generic_stepper::stateName(GenericStepper.state()),
      generic_stepper::errorName(GenericStepper.fault()),
      GenericStepper.busy() ? "true" : "false",
      GenericStepper.positionKnown() ? "true" : "false",
#ifdef USE_TMOTOR_BACKEND
      "true"
#else
      "false"
#endif
  );
#endif
}

void CmndStepperMove(void) {
#ifdef USE_TMOTOR_BACKEND
  int32_t pulses;
  const char* error=generic_stepper::parsePulses(XdrvMailbox.data,XdrvMailbox.data_len,pulses)
      ? TmotorRuntime.move(pulses) : "InvalidMoveInteger";
  Response_P(PSTR("{\"StepperMove\":{\"Accepted\":%s,\"Error\":\"%s\"}}"),
      !strcmp(error,"None")?"true":"false",error);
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
#ifdef USE_TMOTOR_BACKEND
      TmotorRuntime.stop());
#else
      generic_stepper::errorName(GenericStepper.stop()));
#endif
}

#ifdef USE_TMOTOR_BACKEND
bool TmotorPinsFree() {
  const uint8_t pins[] = {TMOTOR_ENABLE, TMOTOR_STEP, TMOTOR_DIR, TMOTOR_UART_RX, TMOTOR_UART_TX};
  for(uint8_t pin:pins) if(GetPin(pin)!=GPIO_NONE) return false;
  return true;
}
void TmotorResult(const char* command,const char* error) {
  Response_P(PSTR("{\"%s\":{\"Error\":\"%s\"}}"),command,error);
}
bool TmotorNumber(int32_t& value) {
  if(XdrvMailbox.data && XdrvMailbox.data_len==1 && XdrvMailbox.data[0]=='0') { value=0; return true; }
  return generic_stepper::parsePulses(XdrvMailbox.data,XdrvMailbox.data_len,value);
}
void TmotorSetting(const char* command,unsigned field) {
  if(!XdrvMailbox.data_len) { CmndStepperStatus(); return; }
  int32_t value;
  if(!TmotorNumber(value) || value<0 || value>1000000) { TmotorResult(command,"InvalidUnsignedInteger"); return; }
  auto s=TmotorRuntime.settings();
  // Validate BEFORE narrowing to uint16/uint8.
  if(field==0) s.speed=value;
  if(field==1) s.accel=value;
  if(field==2) { if(value>256) { TmotorResult(command,"MicrostepsPowerOfTwo_1_256"); return; } s.microsteps=value; }
  if(field==3 || field==4) {
    if(value>1000) { TmotorResult(command,"CurrentRange_29_1000"); return; }
    if(field==3) s.run=value; else s.hold=value;
  }
  if(field==5) { if(value>3) { TmotorResult(command,"AddressRange_0_3"); return; } s.address=value; }
  TmotorResult(command,TmotorRuntime.configure(s));
}
void CmndStepperSpeed() { TmotorSetting("StepperSpeed",0); }
void CmndStepperAccel() { TmotorSetting("StepperAccel",1); }
void CmndStepperMicrosteps() { TmotorSetting("StepperMicrosteps",2); }
void CmndStepperCurrent() { TmotorSetting("StepperCurrent",3); }
void CmndStepperHoldCurrent() { TmotorSetting("StepperHoldCurrent",4); }
void CmndStepperAddress() { TmotorSetting("StepperAddress",5); }
void CmndStepperMode() {
  if(!XdrvMailbox.data_len) { CmndStepperStatus(); return; }
  auto s=TmotorRuntime.settings();
  if(XdrvMailbox.data_len==11 && !strncasecmp(XdrvMailbox.data,"SpreadCycle",11)) s.spread=true;
  else if(XdrvMailbox.data_len==11 && !strncasecmp(XdrvMailbox.data,"StealthChop",11)) s.spread=false;
  else { TmotorResult("StepperMode","ExpectedSpreadCycleOrStealthChop"); return; }
  TmotorResult("StepperMode",TmotorRuntime.configure(s));
}
void CmndStepperEnable() {
  if(!XdrvMailbox.data_len) { CmndStepperStatus(); return; }
  int32_t v;
  if(!TmotorNumber(v) || (v!=0 && v!=1)) { TmotorResult("StepperEnable","Expected_0_1"); return; }
  TmotorResult("StepperEnable",v ? (TmotorPinsFree()?TmotorRuntime.enable():"PinConflict") : TmotorRuntime.stop());
}
void CmndStepperReset() {
  TmotorResult("StepperReset",XdrvMailbox.data_len ? "UnexpectedArgument" : TmotorRuntime.resetPosition());
}
void CmndStepperHardwareTest(void) {
  if(TmotorRuntime.enabled() || TmotorRuntime.busy()) { TmotorResult("StepperHardwareTest","DisableBeforeDiagnosis"); return; }
  const char confirmation[] = " CONFIRM_POWER_WIRING_EN";
  const bool confirmed = XdrvMailbox.data && XdrvMailbox.data_len == sizeof(confirmation) &&
      XdrvMailbox.data[0] >= '0' && XdrvMailbox.data[0] <= '3' &&
      !memcmp(XdrvMailbox.data + 1, confirmation, sizeof(confirmation) - 1);
  bool free_pins = true;
  const uint8_t pins[] = {TMOTOR_ENABLE, TMOTOR_STEP, TMOTOR_DIR, TMOTOR_UART_RX, TMOTOR_UART_TX};
  for (uint8_t pin : pins) if (GetPin(pin) != GPIO_NONE) free_pins = false;
  if (!confirmed || !free_pins) {
    Response_P(PSTR("{\"StepperHardwareTest\":{\"Error\":\"%s\",\"HardwareLocked\":true}}"),
        confirmed ? "PinConflict" : "ExplicitConfirmationRequired");
    return;
  }
  const tmotor::Diagnostic d = TmotorHardware.diagnose(XdrvMailbox.data[0] - '0', true);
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
#ifdef USE_TMOTOR_BACKEND
    case FUNC_PRE_INIT:
      if(TmotorPinsFree()) TmotorRuntime.bootDisable();
      break;
    case FUNC_LOOP:
    case FUNC_SLEEP_LOOP:
      if(TmotorRuntime.enabled() && !TmotorPinsFree()) TmotorRuntime.externalFault("PinConflict");
      TmotorRuntime.poll();
      break;
    case FUNC_SAVE_SETTINGS:
    case FUNC_SAVE_BEFORE_RESTART:
    case FUNC_INTERRUPT_STOP:
    case FUNC_ABOUT_TO_RESTART:
      if(TmotorRuntime.enabled() || TmotorRuntime.busy()) TmotorRuntime.stop();
      break;
#endif
  }
  return false;
}
#endif
