// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(ESP32) && defined(USE_GENERIC_STEPPER)
// Local experimental driver slot; recheck conflicts before rebasing upstream.
#define XDRV_125 125

#include "generic_stepper.h"

// Deliberately no backend or commissioning approval. No GPIO/UART/RMT/Task
// allocations, no runtime unlock, no persisted approval from previous boots.
generic_stepper::Controller GenericStepper;

void CmndStepperStatus(void);
void CmndStepperMove(void);
void CmndStepperStop(void);

const char kGenericStepperCommands[] PROGMEM = "Stepper|Status|Move|Stop";
void (* const GenericStepperCommands[])(void) PROGMEM = {
  &CmndStepperStatus, &CmndStepperMove, &CmndStepperStop
};

void CmndStepperStatus(void) {
  Response_P(PSTR("{\"Stepper\":{\"State\":\"%s\",\"Error\":\"%s\","
      "\"Busy\":%s,\"PositionReferenced\":%s,\"Unit\":\"STEP_pulses\","
      "\"HardwareBackend\":false}}"),
      generic_stepper::stateName(GenericStepper.state()),
      generic_stepper::errorName(GenericStepper.fault()),
      GenericStepper.busy() ? "true" : "false",
      GenericStepper.positionKnown() ? "true" : "false");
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

bool Xdrv125(uint32_t function) {
  switch (function) {
    case FUNC_COMMAND: return DecodeCommand(kGenericStepperCommands, GenericStepperCommands);
    case FUNC_ACTIVE: return true;
  }
  return false;
}
#endif
