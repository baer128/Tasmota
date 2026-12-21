// Compile/link contract only: no Tasmota hook, command or global constructor.
// The compatibility environment retains this symbol with --undefined so that
// linker garbage collection cannot hide missing library implementations.
// NEVER call this function on hardware: motor current and pins are not verified.
#ifdef TMOTOR_COMPAT_PROBE
#include <Arduino.h>
#include <TasmotaSerial.h>
#include <TMCStepper.h>
#include <FastAccelStepper.h>
#include "tmotor_hardware.h"

#ifndef SUPPORT_ESP32_RMT_V2
#error "This probe expects the ESP-IDF 5 RMT backend"
#endif

extern "C" __attribute__((noinline)) uint32_t tmotor_compat_probe(
    uint8_t step_pin, uint8_t dir_pin, uint8_t enable_pin,
    int8_t rx_pin, int8_t tx_pin, uint8_t address, uint16_t current_ma) {
  // Use Tasmota's UART allocator instead of claiming a fixed UART number.
  TasmotaSerial uart(rx_pin, tx_pin, 1);
  if (!uart.begin(115200, SERIAL_8N1)) {
    return UINT32_MAX;
  }
  TMC2209Stepper driver(&uart, TMOTOR_R_SENSE_OHM, address);
  driver.begin();
  driver.pdn_disable(true);
  driver.mstep_reg_select(true);
  driver.microsteps(16);
  driver.rms_current(current_ma);
  driver.en_spreadCycle(false);
  uint32_t result = driver.GCONF() ^ driver.CHOPCONF() ^ driver.IOIN();
  result ^= driver.IFCNT();

  FastAccelStepperEngine engine;
  engine.init();
  // v0.34.0 / classic ESP32 / IDF5 exposes only the RMT one-argument API.
  FastAccelStepper* stepper = engine.stepperConnectToPin(step_pin);
  if (stepper != nullptr) {
    stepper->setDirectionPin(dir_pin);
    stepper->setEnablePin(enable_pin, true);
    stepper->setAutoEnable(true);
    stepper->setDelayToDisable(100);
    result ^= stepper->setSpeedInHz(1000);
    result ^= stepper->setAcceleration(1000);
    result ^= static_cast<uint32_t>(stepper->move(160, false));
    result ^= stepper->isRunning();
    result ^= static_cast<uint32_t>(stepper->getCurrentPosition());
    stepper->stopMove();
    stepper->forceStop();
  }
  return result;
}
#endif
