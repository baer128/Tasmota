// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMOTOR_BACKEND_H
#define TMOTOR_BACKEND_H
#ifdef USE_TMC2209
#include <Arduino.h>
#include <atomic>
#include <driver/uart.h>
#include <driver/rmt_tx.h>
#include <driver/rmt_encoder.h>
#include <driver/pulse_cnt.h>
#include "generic_stepper.h"
#include "tmotor_policy.h"
#include "tmotor_motion.h"
#include "tmotor_stream_report.h"
#include "tmc2209_pins.h"
namespace tmotor {
struct Diagnostic {
  generic_stepper::Error error = generic_stepper::Error::HardwareLocked;
  uint32_t ioin = 0, gconf = 0, chopconf = 0, drv_status = 0, pwm_scale = 0;
  uint8_t address = 255, ifcnt = 0;
  int uart_port = -1;
  bool communication = false, registers = false, current_write_ack = false;
  bool engine_checked = false, cleanup = true;
  bool uart_ready = false, ioin_read = false;
  bool spreadcycle_requested = true;
  bool chopper_verified = false;
  const char* stage = "NotStarted";
  const char* reason = "None";
  const char* read_result = "NotAttempted";
  uint8_t read_register = 255;
  uint32_t rx_bytes = 0;
  CurrentPlan current;
};
class UartStream : public Stream {
 public:
  int port = -1;
  bool failed = false;
  int available() override;
  int read() override;
  int peek() override { return -1; } // TMCStepper's write path does not use peek.
  void flush() override;
  size_t write(uint8_t byte) override;
};
class HardwareBackend : public generic_stepper::Backend {
 public:
  // Construction is IO-free. Every diagnostic needs a fresh explicit approval.
  Diagnostic diagnose(uint8_t address, bool physical_checks_confirmed, const MotionSettings& settings);
  bool setPins(const Pins& pins);
  const StreamReport& streamReport() const { return stream_report_; }
  int lastPulseCount() const { return measured_pulses_; } // -1 until a completed count read.
  const Pins& pins() const { return pins_; }
  const Diagnostic& diagnostic() const { return diagnostic_; }
  generic_stepper::Error reserveUart(const generic_stepper::Config&) override;
  generic_stepper::Error verifyDriver(const generic_stepper::Config&) override;
  generic_stepper::Error reservePulseEngine(const generic_stepper::Config&) override;
  bool complete(bool hold) override;
  bool halt() override;
  bool release() override;
  bool start(int32_t pulses) override;
  generic_stepper::Sample sample() override;
  bool bootDisable(); // Post-GPIO-init only: EN high, no UART, no pulses.
  bool prepareMotion(bool spreadcycle);
  generic_stepper::Error powerOn();
  generic_stepper::Error monitor(); // One bounded UART register per invocation.
  // Owner-task idle configuration only; no GPIO/UART/resource operations.
  void setNextMotionTiming(uint32_t speed, uint32_t accel) {
    config_.speed_hz=speed; config_.acceleration=accel;
  }
 private:
  void snapshotStream();
  StreamReport stream_report_;
  bool readRegister(uint8_t reg, uint32_t& value);
  bool checkedWrite(uint8_t reg, uint32_t value, bool readable);
  bool approved_ = false, en_owned_ = false, uart_owned_ = false, uart_pins_ = false;
  bool step_owned_ = false, rmt_enabled_ = false, cleanup_failed_ = false;
  pcnt_unit_handle_t counter_ = nullptr;
  pcnt_channel_handle_t counter_channel_ = nullptr;
  bool counter_enabled_ = false, counter_running_ = false, counter_watch_ = false;
  int measured_pulses_ = -1;
  bool motion_ = false, power_ = false, dir_owned_ = false;
  std::atomic<bool> tx_done_{false};
  static bool IRAM_ATTR txDone(rmt_channel_handle_t, const rmt_tx_done_event_data_t*, void* context);
  uint8_t monitor_index_ = 0;
  int32_t requested_ = 0;
  Pins pins_;
  UartStream serial_;
  generic_stepper::Config config_;
  Diagnostic diagnostic_;
  rmt_channel_handle_t channel_ = nullptr;
  rmt_encoder_handle_t encoder_ = nullptr;
};
}
#endif
#endif
