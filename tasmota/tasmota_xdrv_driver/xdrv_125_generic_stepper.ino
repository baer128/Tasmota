// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(ESP32) && defined(USE_GENERIC_STEPPER)
// Local experimental driver slot; recheck conflicts before rebasing upstream.
#define XDRV_125 125

#include "generic_stepper.h"

// No commissioning approval at boot. An optional backend is accessed only by
// the explicit diagnostic command; the Controller has no runtime motion unlock.
#ifdef USE_TMOTOR_BACKEND
#include "tmotor_backend.h"
tmotor::HardwareBackend TmotorHardware;
generic_stepper::Controller GenericStepper(&TmotorHardware, false);
#else
generic_stepper::Controller GenericStepper;
#endif

void CmndStepperStatus(void);
void CmndStepperMove(void);
void CmndStepperStop(void);

#ifdef USE_TMOTOR_BACKEND
void CmndStepperHardwareTest(void);
const char kGenericStepperCommands[] PROGMEM = "Stepper|Status|Move|Stop|HardwareTest";
#else
const char kGenericStepperCommands[] PROGMEM = "Stepper|Status|Move|Stop";
#endif
void (* const GenericStepperCommands[])(void) PROGMEM = {
  &CmndStepperStatus, &CmndStepperMove, &CmndStepperStop
#ifdef USE_TMOTOR_BACKEND
  , &CmndStepperHardwareTest
#endif
};

void CmndStepperStatus(void) {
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
}

void CmndStepperMove(void) {
  int32_t pulses;
  // Motion dispatch remains unavailable until the transport/job-ID protocol
  // and a verified hardware backend exist. Do not invent a job ID here.
  const generic_stepper::Error result =
      generic_stepper::parsePulses(XdrvMailbox.data, XdrvMailbox.data_len, pulses)
      ? generic_stepper::Error::HardwareLocked : generic_stepper::Error::InvalidMove;
  Response_P(PSTR("{\"StepperMove\":{\"Accepted\":false,\"Error\":\"%s\"}}"),
      generic_stepper::errorName(result));
}

void CmndStepperStop(void) {
  Response_P(PSTR("{\"StepperStop\":{\"Error\":\"%s\"}}"),
      generic_stepper::errorName(GenericStepper.stop()));
}

#ifdef USE_TMOTOR_BACKEND
void CmndStepperHardwareTest(void) {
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
  }
  return false;
}
#endif
