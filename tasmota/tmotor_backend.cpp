// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef USE_TMOTOR_BACKEND
#include "tmotor_backend.h"
#include <TasmotaSerial.h>
#include <TMCStepper.h>
#include <driver/gpio.h>
#include <string.h>
namespace tmotor {
using generic_stepper::Config;
using generic_stepper::Error;

int UartStream::available() {
  size_t count = 0;
  if (port < 0 || uart_get_buffered_data_len(uart_port_t(port), &count) != ESP_OK) {
    failed = true; return 0;
  }
  return int(count);
}
int UartStream::read() {
  uint8_t b;
  if (port < 0) { failed = true; return -1; }
  int count = uart_read_bytes(uart_port_t(port), &b, 1, 0);
  if (count < 0) failed = true;
  return count == 1 ? b : -1;
}
size_t UartStream::write(uint8_t b) {
  if (port < 0 || uart_write_bytes(uart_port_t(port), &b, 1) != 1) {
    failed = true; return 0;
  }
  return 1;
}
void UartStream::flush() {
  if (port < 0 || uart_wait_tx_done(uart_port_t(port), pdMS_TO_TICKS(20)) != ESP_OK) failed = true;
}

bool HardwareBackend::halt() {
  if (!approved_ && !en_owned_) return false; // Never touch GPIO2 at boot.
  // Set latch before enabling output. Only after explicit physical EN/strap checks.
  bool ok = gpio_set_level(gpio_num_t(TMOTOR_ENABLE), 1) == ESP_OK;
  if (ok) {
    // Keep the input buffer enabled: gpio_get_level() reads the pad, and
    // ESP-IDF returns zero unconditionally for output-only GPIOs.
    ok = gpio_set_direction(gpio_num_t(TMOTOR_ENABLE), GPIO_MODE_INPUT_OUTPUT) == ESP_OK;
    if (ok) en_owned_ = true;
  }
  ok = ok && gpio_get_level(gpio_num_t(TMOTOR_ENABLE)) == 1;
  if (rmt_enabled_) {
    if (rmt_disable(channel_) == ESP_OK) rmt_enabled_ = false;
    else ok = false;
  }
  return ok;
}

Error HardwareBackend::reserveUart(const Config& config) {
  if (!approved_) return Error::HardwareLocked;
  if (serial_.port >= 0 || cleanup_failed_) return Error::UartUnavailable;
  if (!generic_stepper::Controller::validConfig(config)) return Error::InvalidConfig;
  config_ = config;
  for (int port = 2; port >= 1; --port) {
    if (TasmotaSerial::claimExternalUart(port)) { serial_.port = port; break; }
  }
  if (serial_.port < 0) return Error::UartUnavailable;
  diagnostic_.uart_port = serial_.port;
  serial_.failed = false;
  const auto port = uart_port_t(serial_.port);
  // Claim is held until deletion succeeds. Never delete a driver we did not install.
  if (uart_driver_install(port, 256, 0, 0, nullptr, 0) != ESP_OK) return Error::UartUnavailable;
  uart_owned_ = true;
  uart_config_t cfg{};
  cfg.baud_rate = 115200;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_DEFAULT;
  if (uart_param_config(port, &cfg) != ESP_OK) return Error::UartUnavailable;
  // Track pins before the call, including partial attachment on failure.
  uart_pins_ = true;
  if (uart_set_pin(port, TMOTOR_UART_TX, TMOTOR_UART_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK)
    return Error::UartUnavailable;
  diagnostic_.uart_ready = true;
  return Error::None;
}

bool HardwareBackend::readRegister(uint8_t reg, uint32_t& value) {
  auto& d = diagnostic_;
  d.read_register = reg;
  d.rx_bytes = 0;
  d.read_result = "ReadNotAllowed";
  if (!uart_owned_ || !approved_) return false;
  // IHOLD_IRUN (0x10) is write-only. No cache fallback or invented readback.
  if (reg == 0x10) return false;
  const auto port = uart_port_t(serial_.port);
  uint8_t request[] = {5, config_.uart_address, reg, 0};
  request[3] = crc(request, 3);
  d.read_result = "FlushFailed";
  if (uart_flush_input(port) != ESP_OK) return false;
  d.read_result = "TxFailed";
  if (uart_write_bytes(port, request, 4) != 4) return false;
  d.read_result = "TxTimeout";
  if (uart_wait_tx_done(port, pdMS_TO_TICKS(20)) != ESP_OK) return false;
  d.read_result = "NoBytes";
  bool echo_only = true;
  uint8_t window[8] = {};
  unsigned used = 0;
  const uint32_t begin = millis();
  // Bounded single transaction, no unbounded retry loop. Echo is discarded by
  // the sliding response validator. Driver/master/register/CRC must all match.
  while (uint32_t(millis() - begin) < 20) {
    uint8_t b;
    const int count = uart_read_bytes(port, &b, 1, 1);
    if (count < 0) { d.read_result = "RxFailed"; return false; }
    if (!count) continue;
    if (d.rx_bytes >= sizeof(request) || b != request[d.rx_bytes]) echo_only = false;
    ++d.rx_bytes;
    if (used == 8) { for (unsigned i=1;i<8;++i) window[i-1]=window[i]; --used; }
    window[used++] = b;
    if (used == 8 && reply(window, reg, value)) {
      d.read_result = "ValidReply"; return true;
    }
    // Report identifiable invalid replies; keep sliding to allow noise/echo
    // before a later valid frame. No invalid frame is accepted as IOIN.
    if (used == 8 && window[0] == 5) {
      if (window[1] == 0xff && window[2] == reg) d.read_result = "CrcMismatch";
      else if (crc(window, 7) == window[7])
        d.read_result = window[1] != 0xff ? "MasterMismatch" : "RegisterMismatch";
    }
  }
  if (d.rx_bytes == sizeof(request) && echo_only) d.read_result = "EchoOnly";
  else if (d.rx_bytes && !strcmp(d.read_result, "NoBytes")) d.read_result = "NoValidFrame";
  return false;
}

bool HardwareBackend::checkedWrite(uint8_t reg, uint32_t value, bool readable) {
  uint32_t before, after, actual;
  if (!readRegister(0x02, before)) return false;
  serial_.failed = false;
  TMC2209Stepper driver(&serial_, config_.sense_ohm, config_.uart_address);
  switch (reg) {
    case 0x00: driver.GCONF(value); break;
    case 0x6c: driver.CHOPCONF(value); break;
    case 0x10: driver.IHOLD_IRUN(value); break;
    default: return false;
  }
  serial_.flush();
  if (serial_.failed || !readRegister(0x02, after) || !writeCount(before, after)) return false;
  diagnostic_.ifcnt = uint8_t(after);
  return !readable || (readRegister(reg, actual) && actual == value);
}

Error HardwareBackend::verifyDriver(const Config& config) {
  if (!approved_ || !uart_owned_) return Error::HardwareLocked;
  if (config.uart_address != config_.uart_address || config.sense_ohm != config_.sense_ohm ||
      config.run_rms_ma != config_.run_rms_ma || config.hold_rms_ma != config_.hold_rms_ma ||
      config.microsteps != config_.microsteps) return Error::InvalidConfig;
  auto& d = diagnostic_;
  d.stage = "Identity";
  if (!readRegister(0x06, d.ioin)) { d.reason = "IoinReadFailed"; return Error::CommunicationLost; }
  d.ioin_read = true;
  if ((d.ioin >> 24) != 0x21) { d.reason = "VersionMismatch"; return Error::DriverUnavailable; }
  if (((d.ioin >> 2) & 3) != config.uart_address) { d.reason = "AddressMismatch"; return Error::DriverUnavailable; }
  if (!(d.ioin & 1)) { d.reason = "EnnLow"; return Error::DriverUnavailable; }
  d.communication = true;
  d.stage = "Registers";
  d.reason = "RegisterVerificationFailed";
  if (!readRegister(0x00, d.gconf) || !readRegister(0x6c, d.chopconf)) return Error::CommunicationLost;
  // Disable chopper before changing the current source; ENN was verified high.
  if (!checkedWrite(0x6c, d.chopconf & ~15U, true)) return Error::CommunicationLost;
  // Digital reference and external shunts; account for the real SPREAD input.
  const uint32_t gconf = chopperGconf(d.gconf, d.ioin, d.spreadcycle_requested);
  if (!checkedWrite(0x00, gconf, true)) return Error::CommunicationLost;
  d.current = currentPlan(config.run_rms_ma, config.hold_rms_ma, config.sense_ohm);
  if (!d.current.representable) return Error::InvalidConfig;
  uint32_t mres = 0;
  for (unsigned n = 256; n > config.microsteps; n >>= 1) ++mres;
  const uint32_t mask = 15U | (15U<<24) | (1U<<17) | (1U<<29);
  const uint32_t chop = (d.chopconf & ~mask) | (mres<<24) | (uint32_t(d.current.vsense)<<17);
  if (!checkedWrite(0x6c, chop, true)) return Error::CommunicationLost;
  // Preload only, while EN=HIGH and TOFF=0. This NEVER authorizes coil current.
  const uint32_t current = (1U<<16) | (uint32_t(d.current.irun)<<8) | d.current.ihold;
  if (!checkedWrite(0x10, current, false)) return Error::CommunicationLost;
  d.current_write_ack = true; // Transport receipt only, not hardware register readback.
  if (!readRegister(0x00, d.gconf) || d.gconf != gconf ||
      !readRegister(0x6c, d.chopconf) || d.chopconf != chop ||
      !readRegister(0x06, d.ioin) || !addressMatches(d.ioin, config.uart_address) ||
      !readRegister(0x6f, d.drv_status) || !readRegister(0x71, d.pwm_scale)) return Error::CommunicationLost;
  if (d.drv_status & 0x3fU) { d.reason = "DriverFaultFlags"; return Error::DriverUnavailable; }
  if (spreadCycleSelected(d.gconf, d.ioin) != d.spreadcycle_requested) {
    d.reason = "ChopperSelectionChanged"; return Error::InvalidConfig;
  }
  d.chopper_verified = true; // Static selection only; EN high / TOFF zero.
  d.registers = true;
  d.stage = "CurrentPolicy";
  const bool accepted = currentRangeAccepted(d.current, d.spreadcycle_requested);
  d.reason = accepted ? "None" : "StealthChopRange";
  // Read CS_ACTUAL for diagnosis, but EN-off status cannot prove programmed IRUN/IHOLD.
  return accepted ? Error::None : Error::InvalidConfig;
}

Error HardwareBackend::reservePulseEngine(const Config&) {
  if (!approved_ || !diagnostic_.registers || channel_ || encoder_) return Error::EngineUnavailable;
  if (!halt()) return Error::StopFailed;
  rmt_tx_channel_config_t cfg{};
  cfg.gpio_num = gpio_num_t(TMOTOR_STEP);
  cfg.clk_src = RMT_CLK_SRC_DEFAULT;
  cfg.resolution_hz = 1000000;
  cfg.mem_block_symbols = 64;
  cfg.trans_queue_depth = 1;
  step_owned_ = true; // A failed allocator may have touched the output pin.
  if (rmt_new_tx_channel(&cfg, &channel_) != ESP_OK) return Error::EngineUnavailable;
  rmt_copy_encoder_config_t enc{};
  if (rmt_new_copy_encoder(&enc, &encoder_) != ESP_OK) return Error::EngineUnavailable;
  // No task, callback, rmt_enable or transmission in diagnostics. All resource
  // handles are checked and later deleted in reverse allocation order.
  diagnostic_.engine_checked = true;
  return Error::None;
}

bool HardwareBackend::release() {
  // Releasing an untouched object is a no-op, not an EN safety assertion.
  bool ok = (!approved_ && !en_owned_) || halt();
  if (rmt_enabled_) ok = false; // Keep encoder/channel alive if disable failed.
  if (!rmt_enabled_) {
    if (encoder_) {
      if (rmt_del_encoder(encoder_) == ESP_OK) encoder_ = nullptr;
      else ok = false;
    }
    if (!encoder_ && channel_) {
      if (rmt_del_channel(channel_) == ESP_OK) channel_ = nullptr;
      else ok = false;
    }
    if (!channel_ && step_owned_) {
      if (gpio_reset_pin(gpio_num_t(TMOTOR_STEP)) == ESP_OK) step_owned_ = false;
      else ok = false;
    }
  }
  if (uart_owned_) {
    if (uart_driver_delete(uart_port_t(serial_.port)) == ESP_OK) uart_owned_ = false;
    else ok = false;
  }
  if (!uart_owned_) {
    if (uart_pins_) {
      const bool tx = gpio_reset_pin(gpio_num_t(TMOTOR_UART_TX)) == ESP_OK;
      const bool rx = gpio_reset_pin(gpio_num_t(TMOTOR_UART_RX)) == ESP_OK;
      if (tx && rx) uart_pins_ = false;
      else ok = false;
    }
    if (!uart_pins_ && serial_.port >= 0) {
      if (TasmotaSerial::releaseExternalUart(serial_.port)) serial_.port = -1;
      else ok = false;
    }
  }
  // EN remains owned HIGH until reboot; resetting it to input could enable coils.
  approved_ = false;
  cleanup_failed_ = !ok;
  return ok;
}

bool HardwareBackend::start(int32_t pulses) {
  if (!MotionReleased || !approved_ || !diagnostic_.registers ||
      !diagnostic_.current.stealthchop_range || !channel_ || !encoder_ || rmt_enabled_ ||
      pulses == 0 || pulses < -256 || pulses > 256) return false;
  const unsigned count = pulses < 0 ? unsigned(-pulses) : unsigned(pulses);
  for (unsigned i=0; i<count; ++i) {
    const uint32_t period = pulsePeriod(i, count, config_.speed_hz, config_.acceleration);
    if (!period) return false;
    pulses_[i].level0 = 1; pulses_[i].duration0 = 4;
    pulses_[i].level1 = 0; pulses_[i].duration1 = period - 4;
  }
  if (gpio_set_level(gpio_num_t(TMOTOR_DIR), pulses > 0) != ESP_OK ||
      gpio_set_direction(gpio_num_t(TMOTOR_DIR), GPIO_MODE_OUTPUT) != ESP_OK) return false;
  if (rmt_enable(channel_) != ESP_OK) return false;
  rmt_enabled_ = true;
  if (gpio_set_level(gpio_num_t(TMOTOR_ENABLE), 0) != ESP_OK) { halt(); return false; }
  rmt_transmit_config_t cfg{};
  cfg.loop_count = 0;
  cfg.flags.eot_level = 0;
  cfg.flags.queue_nonblocking = 1;
  if (rmt_transmit(channel_, encoder_, pulses_, count * sizeof(pulses_[0]), &cfg) != ESP_OK) {
    halt(); return false;
  }
  requested_ = pulses;
  return true;
}
generic_stepper::Sample HardwareBackend::sample() {
  generic_stepper::Sample result;
  if (!MotionReleased) { result.error = Error::HardwareLocked; return result; }
  const esp_err_t status = rmt_tx_wait_all_done(channel_, 0);
  result.running = status == ESP_ERR_TIMEOUT;
  if (status != ESP_OK && status != ESP_ERR_TIMEOUT) result.error = Error::EngineFailed;
  // Only successful completion proves the requested pulse count; aborts remain uncertain.
  result.executed_pulses = status == ESP_OK ? requested_ : 0;
  return result;
}

Diagnostic HardwareBackend::diagnose(uint8_t address, bool physical_checks_confirmed) {
  if (!physical_checks_confirmed || address > 3 || cleanup_failed_ || serial_.port >= 0 || channel_ || encoder_) {
    Diagnostic rejected;
    rejected.error = cleanup_failed_ ? Error::CleanupFailed : Error::HardwareLocked;
    return rejected;
  }
  diagnostic_ = Diagnostic{};
  diagnostic_.address = address;
  approved_ = true;
  Config config;
  config.sense_ohm = TMOTOR_R_SENSE_OHM;
  config.run_rms_ma = TMOTOR_TEST_RUN_RMS_MA;
  config.hold_rms_ma = TMOTOR_TEST_HOLD_RMS_MA;
  config.motor_limit_rms_ma = TMOTOR_TEST_RUN_RMS_MA; // Diagnostic cap, not motor rating.
  config.microsteps = TMOTOR_TEST_MICROSTEPS;
  config.uart_address = address;
  config.speed_hz = 1000; config.acceleration = 1000; config.timeout_ms = 5000;
  diagnostic_.current = currentPlan(config.run_rms_ma, config.hold_rms_ma, config.sense_ohm);
  diagnostic_.stage = "Enable";
  diagnostic_.reason = "EnableNotHigh";
  Error error = Error::StopFailed;
  if (halt()) {
    diagnostic_.stage = "UartSetup";
    diagnostic_.reason = "UartSetupFailed";
    error = reserveUart(config);
  }
  if (error == Error::None) error = verifyDriver(config);
  // It is safe to exercise allocation only, even when the current-range policy
  // blocks movement. A verified EN-high/TOFF-zero configuration is prerequisite.
  if (diagnostic_.registers) {
    const Error engine = reservePulseEngine(config);
    if (engine != Error::None) {
      error = engine; diagnostic_.stage = "RmtAllocation"; diagnostic_.reason = "RmtSetupFailed";
    }
  }
  diagnostic_.cleanup = release();
  diagnostic_.error = diagnostic_.cleanup ? error : Error::CleanupFailed;
  return diagnostic_;
}
} // namespace tmotor
#endif
