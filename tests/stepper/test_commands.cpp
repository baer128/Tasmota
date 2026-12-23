// SPDX-License-Identifier: GPL-3.0-or-later
// Host shim tests actual project command handlers, not Tasmota's dispatcher/MQTT.
#include <cassert>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#define ESP32
#define USE_GENERIC_STEPPER
#define PROGMEM
#define PSTR(x) x
constexpr uint32_t FUNC_COMMAND = 1, FUNC_ACTIVE = 2;
struct { char* data; size_t data_len; } XdrvMailbox;
char response[512];
void Response_P(const char* fmt, ...) {
  va_list ap; va_start(ap, fmt); vsnprintf(response, sizeof(response), fmt, ap); va_end(ap);
}
uint32_t millis() { return 100; }
bool DecodeCommand(const char*, void (* const*)(void)) { return false; }
#include "../../tasmota/tasmota_xdrv_driver/xdrv_125_generic_stepper.ino"
int main() {
  CmndStepperStatus();
  assert(std::string(response) == "{\"Stepper\":{\"State\":\"Locked\",\"Error\":\"HardwareLocked\",\"Busy\":false,\"PositionReferenced\":false,\"Unit\":\"STEP_pulses\",\"HardwareBackend\":false}}");
  for (const char* input : {"160", "-160", "+160", "2147483647"}) {
    XdrvMailbox.data = const_cast<char*>(input); XdrvMailbox.data_len = strlen(input);
    CmndStepperMove();
    assert(std::string(response) == "{\"StepperMove\":{\"Accepted\":false,\"Error\":\"HardwareLocked\"}}");
  }
  for (const char* input : {"", "160x", "0", "2147483648"}) {
    XdrvMailbox.data = const_cast<char*>(input); XdrvMailbox.data_len = strlen(input);
    CmndStepperMove(); assert(strstr(response, "InvalidMove"));
  }
  CmndStepperStop(); assert(strstr(response, "HardwareLocked"));
  assert(Xdrv125(FUNC_ACTIVE));
  assert(!Xdrv125(999));
  puts("PASS: locked Tasmota status/move/stop command handlers");
}
