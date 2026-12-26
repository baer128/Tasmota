// SPDX-License-Identifier: GPL-3.0-or-later
#ifdef USE_TMC2209
#include "tmotor_backend.h"
#include <TasmotaSerial.h>
#include <TMCStepper.h>
#include <driver/gpio.h>
#include <string.h>
#include <esp_heap_caps.h>
#include <esp32-hal-uart.h>
#include "tmotor_stream.h"
namespace tmotor {
bool HardwareBackend::setPins(const Pins& pins) {
  if(!pins.distinct() || !GPIO_IS_VALID_OUTPUT_GPIO(pins.step) || !GPIO_IS_VALID_OUTPUT_GPIO(pins.dir) ||
      !GPIO_IS_VALID_OUTPUT_GPIO(pins.enable) || !GPIO_IS_VALID_OUTPUT_GPIO(pins.tx) || !GPIO_IS_VALID_GPIO(pins.rx)) return false;
  // A free UART1/2 is not enough: never reroute an active UART0 console pad.
  const int console_rx=uart_get_RxPin(0), console_tx=uart_get_TxPin(0);
  const int assigned[]={pins.step,pins.dir,pins.enable,pins.rx,pins.tx};
  for(int pin:assigned) if(pin==console_rx || pin==console_tx) return false;
  if(pins == pins_) return true;
  if(approved_ || en_owned_ || serial_.port >= 0 || channel_ || encoder_) return false;
  pins_=pins;
  return true;
}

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

void HardwareBackend::snapshotStream() {
  if(!motion_ || !encoder_ || rmt_enabled_)return;
  auto* s=reinterpret_cast<StreamEncoder*>(encoder_);
  if(s->task || !s->plan.n)return;
  auto& r=stream_report_;r.valid=true;r.produced=s->produced.load();r.cause=s->fault.load();
  r.planned=s->plan.index;r.prepared=s->steps;r.queued=s->head.load()-s->tail.load();
  r.calls=s->calls;r.yields=s->yields;r.max_encode_us=s->max_encode_us;r.max_fill_us=s->max_fill_us;r.prefill_us=s->prefill_us;
  r.evaluations=s->plan.evaluations;r.min_queue=s->min_queue;r.copy_state=s->copy_state;r.copy_count=s->copy_count;
}

bool HardwareBackend::complete(bool hold) {
  if (!hold) return halt();
  // Only after wait_all_done: disable RMT before freeing its payload, keep
  // EN low and UART/channel/encoder owned for the next job. TMC2209 applies
  // the preloaded IHOLD using its standstill/TPOWERDOWN/IHOLDDELAY sequencer.
  if (!motion_ || !power_ || !rmt_enabled_ ||
      !tx_done_.load(std::memory_order_acquire)) return false;
  if (rmt_disable(channel_) != ESP_OK) return false;
  rmt_enabled_ = false;
  if (!reinterpret_cast<StreamEncoder*>(encoder_)->stopProducer()) return false;
  snapshotStream();
#if SOC_PCNT_SUPPORTED
  if(counter_running_) {
    if(pcnt_unit_stop(counter_)!=ESP_OK) return false;
    counter_running_=false;
  }
#endif
  return gpio_get_level(gpio_num_t(pins_.enable)) == 0;
}

bool HardwareBackend::halt() {
  if (!pins_.distinct() || (!approved_ && !en_owned_)) return false; // Only after explicit integration approval.
  // Set latch before enabling output. Boot hook runs AFTER ROM strapping.
  bool ok = gpio_set_level(gpio_num_t(pins_.enable), 1) == ESP_OK;
  if (ok) {
    // Keep the input buffer enabled: gpio_get_level() reads the pad, and
    // ESP-IDF returns zero unconditionally for output-only GPIOs.
    ok = gpio_set_direction(gpio_num_t(pins_.enable), GPIO_MODE_INPUT_OUTPUT) == ESP_OK;
    if (ok) en_owned_ = true;
  }
  ok = ok && gpio_get_level(gpio_num_t(pins_.enable)) == 1;
  power_ = false;
  if (rmt_enabled_) {
    if (rmt_disable(channel_) == ESP_OK) rmt_enabled_ = false;
    else ok = false;
  }
  if (!rmt_enabled_ && motion_ && encoder_ && !reinterpret_cast<StreamEncoder*>(encoder_)->stopProducer()) ok=false;
  snapshotStream();
#if SOC_PCNT_SUPPORTED
  if(counter_running_) {
    if(pcnt_unit_stop(counter_)==ESP_OK) counter_running_=false; else ok=false;
  }
#endif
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
  if (uart_set_pin(port, pins_.tx, pins_.rx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK)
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
    case 0x11: driver.TPOWERDOWN(value); break;
    case 0x13: driver.TPWMTHRS(value); break;
    case 0x14: driver.TCOOLTHRS(value); break;
    case 0x22: driver.VACTUAL(value); break;
    case 0x42: driver.COOLCONF(value); break;
    case 0x70: driver.PWMCONF(value); break;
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
  const uint32_t gconf = chopperGconf(motion_ ? 0 : d.gconf, d.ioin, d.spreadcycle_requested);
  if (!checkedWrite(0x00, gconf, true)) return Error::CommunicationLost;
  d.current = currentPlan(config.run_rms_ma,
      std::fmin(double(config.run_rms_ma), config.hold_rms_ma + 0.5), config.sense_ohm);
  if (!d.current.representable) return Error::InvalidConfig;
  uint32_t mres = 0;
  for (unsigned n = 256; n > config.microsteps; n >>= 1) ++mres;
  const uint32_t mask = 15U | (15U<<24) | (1U<<17) | (1U<<29) | (1U<<28);
  const uint32_t chop = ((motion_ ? 0x10010053U : d.chopconf) & ~mask) | (mres<<24) | (uint32_t(d.current.vsense)<<17) | (uint32_t(config.interpolate)<<28);
  if (!checkedWrite(0x6c, chop, true)) return Error::CommunicationLost;
  // Preload only, while EN=HIGH and TOFF=0. This NEVER authorizes coil current.
  const uint32_t current = (1U<<16) | (uint32_t(d.current.irun)<<8) | d.current.ihold;
  if (!checkedWrite(0x10, current, false)) return Error::CommunicationLost;
  if (motion_ && (!checkedWrite(0x22, 0, false) || // Disable internal velocity generator.
      !checkedWrite(0x13, 0, false) || // No automatic change to SpreadCycle.
      !checkedWrite(0x14, 0, false) || !checkedWrite(0x42, 0, false) || // CoolStep off.
      !checkedWrite(0x11, 20, false) || !checkedWrite(0x70, 0xc10d0024U, true)))
    return Error::CommunicationLost;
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
  cfg.gpio_num = gpio_num_t(pins_.step);
  cfg.clk_src = RMT_CLK_SRC_DEFAULT;
  cfg.resolution_hz = MotionClock;
  cfg.mem_block_symbols = motion_ ? 256 : 64;
  cfg.trans_queue_depth = 1;
  step_owned_ = true; // A failed allocator may have touched the output pin.
  if (rmt_new_tx_channel(&cfg, &channel_) != ESP_OK) return Error::EngineUnavailable;
  rmt_copy_encoder_config_t enc{};
  if ((motion_ ? newStreamEncoder(&encoder_) : rmt_new_copy_encoder(&enc, &encoder_)) != ESP_OK) return Error::EngineUnavailable;
  // No task, callback, rmt_enable or transmission in diagnostics. All resource
  // handles are checked and later deleted in reverse allocation order.
  if (motion_) {
#if SOC_PCNT_SUPPORTED
    pcnt_unit_config_t unit{};unit.high_limit=30000;unit.low_limit=-30000;unit.flags.accum_count=1;
    if(pcnt_new_unit(&unit,&counter_)!=ESP_OK) return Error::EngineUnavailable;
    // Append input sensing to the already configured RMT output, don't reset
    // the GPIO matrix or call pinMode after the RMT route was established.
    pcnt_chan_config_t input{};input.edge_gpio_num=pins_.step;input.level_gpio_num=-1;
    if(pcnt_new_channel(counter_,&input,&counter_channel_)!=ESP_OK ||
       pcnt_channel_set_edge_action(counter_channel_,PCNT_CHANNEL_EDGE_ACTION_INCREASE,PCNT_CHANNEL_EDGE_ACTION_HOLD)!=ESP_OK ||
       pcnt_channel_set_level_action(counter_channel_,PCNT_CHANNEL_LEVEL_ACTION_KEEP,PCNT_CHANNEL_LEVEL_ACTION_KEEP)!=ESP_OK ||
       pcnt_unit_add_watch_point(counter_,30000)!=ESP_OK) return Error::EngineUnavailable;
    counter_watch_=true;
    if(pcnt_unit_enable(counter_)!=ESP_OK) return Error::EngineUnavailable;
    counter_enabled_=true;
#else
    return Error::EngineUnavailable; // Physical pulse-count verification required.
#endif
    rmt_tx_event_callbacks_t callbacks{};
    callbacks.on_trans_done = txDone;
    if (rmt_tx_register_event_callbacks(channel_, &callbacks, this) != ESP_OK) return Error::EngineUnavailable;
  }
  diagnostic_.engine_checked = true;
  return Error::None;
}

bool HardwareBackend::release() {
  // Releasing an untouched object is a no-op, not an EN safety assertion.
  bool ok = (!approved_ && !en_owned_) || halt();
  if (rmt_enabled_) ok = false; // Keep encoder/channel alive if disable failed.
  if (!rmt_enabled_) {
#if SOC_PCNT_SUPPORTED
    if(counter_enabled_ && !counter_running_) {
      if(pcnt_unit_disable(counter_)==ESP_OK) counter_enabled_=false; else ok=false;
    }
    if(!counter_enabled_) {
      if(counter_watch_) { if(pcnt_unit_remove_watch_point(counter_,30000)==ESP_OK) counter_watch_=false; else ok=false; }
      if(counter_channel_) { if(pcnt_del_channel(counter_channel_)==ESP_OK) counter_channel_=nullptr; else ok=false; }
      if(counter_ && !counter_channel_ && !counter_watch_) { if(pcnt_del_unit(counter_)==ESP_OK) counter_=nullptr; else ok=false; }
    }
#endif
    if (encoder_) {
      if (rmt_del_encoder(encoder_) == ESP_OK) encoder_ = nullptr;
      else ok = false;
    }
    if (!encoder_ && channel_) {
      if (rmt_del_channel(channel_) == ESP_OK) channel_ = nullptr;
      else ok = false;
    }
    if (!channel_ && step_owned_) {
      if (gpio_reset_pin(gpio_num_t(pins_.step)) == ESP_OK) step_owned_ = false;
      else ok = false;
    }
  }
  if (dir_owned_ && ok) {
    if (gpio_reset_pin(gpio_num_t(pins_.dir)) == ESP_OK) dir_owned_ = false;
    else ok = false;
  }
  if (uart_owned_) {
    if (uart_driver_delete(uart_port_t(serial_.port)) == ESP_OK) uart_owned_ = false;
    else ok = false;
  }
  if (!uart_owned_) {
    if (uart_pins_) {
      const bool tx = gpio_reset_pin(gpio_num_t(pins_.tx)) == ESP_OK;
      const bool rx = gpio_reset_pin(gpio_num_t(pins_.rx)) == ESP_OK;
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

bool HardwareBackend::bootDisable() {
  if (approved_ || serial_.port >= 0 || channel_) return false;
  approved_ = true;
  const bool ok = halt();
  approved_ = false;
  return ok;
}

bool HardwareBackend::prepareMotion(bool spreadcycle) {
  if(!pins_.distinct()) return false;
  if (approved_ || cleanup_failed_ || serial_.port >= 0 || channel_ || encoder_) return false;
  diagnostic_ = Diagnostic{};
  diagnostic_.spreadcycle_requested = spreadcycle;
  motion_ = true;
  approved_ = true;
  monitor_index_ = 0;
  return true;
}

Error HardwareBackend::powerOn() {
  if (!motion_ || !approved_ || !diagnostic_.registers || !channel_ || !encoder_ ||
      !currentRangeAccepted(diagnostic_.current, diagnostic_.spreadcycle_requested)) return Error::NotReady;
  // TOFF=3, blank time=32 clocks, HSTRT=5, HEND=0. EN remains high until verified.
  const uint32_t chop = diagnostic_.chopconf | 3U;
  if (!checkedWrite(0x6c, chop, true)) return Error::CommunicationLost;
  diagnostic_.chopconf = chop;
  dir_owned_ = true;
  if (gpio_set_level(gpio_num_t(pins_.step), 0) != ESP_OK ||
      gpio_set_level(gpio_num_t(pins_.dir), 0) != ESP_OK ||
      gpio_set_direction(gpio_num_t(pins_.dir), GPIO_MODE_OUTPUT) != ESP_OK ||
      gpio_set_level(gpio_num_t(pins_.enable), 0) != ESP_OK ||
      gpio_get_level(gpio_num_t(pins_.enable)) != 0) return Error::StartFailed;
  power_ = true;
  return Error::None;
}

Error HardwareBackend::monitor() {
  if (!power_) return Error::NotReady;
  uint32_t value = 0;
  const uint8_t regs[] = {0x6f, 0x06, 0x00, 0x6c};
  const uint8_t reg = regs[monitor_index_++ % 4];
  if (!readRegister(reg, value)) return Error::CommunicationLost;
  if (reg == 0x6f && (value & 0x3fU)) return Error::DriverUnavailable;
  if (reg == 0x06 && ((value >> 24) != 0x21 || ((value >> 2) & 3) != config_.uart_address ||
      (value & 1) || spreadCycleSelected(diagnostic_.gconf,value) != diagnostic_.spreadcycle_requested)) return Error::DriverUnavailable;
  if (reg == 0x00 && value != diagnostic_.gconf) return Error::DriverUnavailable;
  if (reg == 0x6c && value != diagnostic_.chopconf) return Error::DriverUnavailable;
  return Error::None;
}

bool HardwareBackend::start(int32_t pulses) {
  if (!motion_ || !power_ || !approved_ || !channel_ || !encoder_ || rmt_enabled_ ||
      !pulses || pulses < -int32_t(MaxJobPulses) || pulses > int32_t(MaxJobPulses)) return false;
  stream_report_=StreamReport{};
  auto* stream=reinterpret_cast<StreamEncoder*>(encoder_);
  if(!stream->begin(pulses<0 ? -pulses : pulses,config_.speed_hz,config_.acceleration)) { halt();return false; }
  if (gpio_set_level(gpio_num_t(pins_.dir), (pulses > 0) != config_.reverse) != ESP_OK) { halt(); return false; }
#if SOC_PCNT_SUPPORTED
  if(pcnt_unit_clear_count(counter_)!=ESP_OK || pcnt_unit_start(counter_)!=ESP_OK) { halt();return false; }
  counter_running_=true;measured_pulses_=-1;
#endif
  if (rmt_enable(channel_) != ESP_OK) { halt(); return false; }
  rmt_enabled_ = true;
  tx_done_.store(false, std::memory_order_relaxed);
  rmt_transmit_config_t cfg{};
  cfg.flags.eot_level = 0;
  cfg.flags.queue_nonblocking = 1;
  requested_ = pulses;
  if (rmt_transmit(channel_, encoder_, stream, sizeof(*stream), &cfg) != ESP_OK) {
    halt(); return false;
  }
  return true;
}
bool IRAM_ATTR HardwareBackend::txDone(rmt_channel_handle_t, const rmt_tx_done_event_data_t*, void* context) {
  static_cast<HardwareBackend*>(context)->tx_done_.store(true, std::memory_order_release);
  return false;
}
generic_stepper::Sample HardwareBackend::sample() {
  generic_stepper::Sample result;
  if (!motion_ || !power_ || !rmt_enabled_) { result.error = Error::NotReady; return result; }
  const uint32_t fault=reinterpret_cast<StreamEncoder*>(encoder_)->fault.load(std::memory_order_acquire);
  if(fault) { result.error=fault==2 ? Error::TimingViolation : Error::StreamUnderrun; return result; }
  // Do not call wait_all_done on every loop: the SDK logs each pending timeout.
  if (!tx_done_.load(std::memory_order_acquire)) { result.running = true; return result; }
  const esp_err_t status = rmt_tx_wait_all_done(channel_, 0);
  result.running = status == ESP_ERR_TIMEOUT;
  if (status != ESP_OK && status != ESP_ERR_TIMEOUT) result.error = Error::EngineFailed;
  if(status==ESP_OK) {
#if SOC_PCNT_SUPPORTED
    if(pcnt_unit_stop(counter_)!=ESP_OK) { result.error=Error::EngineFailed;return result; }
    counter_running_=false;
    if(pcnt_unit_get_count(counter_,&measured_pulses_)!=ESP_OK || measured_pulses_<0 ||
       measured_pulses_ != (requested_<0 ? -requested_:requested_)) { result.error=Error::PositionMismatch;return result; }
    result.executed_pulses=requested_<0 ? -measured_pulses_:measured_pulses_;
#else
    result.error=Error::EngineFailed;
#endif
  }
  return result;
}

Diagnostic HardwareBackend::diagnose(uint8_t address, bool physical_checks_confirmed, const MotionSettings& settings) {
  if (!physical_checks_confirmed || !pins_.distinct() || address > 3 || cleanup_failed_ || serial_.port >= 0 || channel_ || encoder_) {
    Diagnostic rejected;
    rejected.error = cleanup_failed_ ? Error::CleanupFailed : Error::HardwareLocked;
    return rejected;
  }
  motion_ = false;
  diagnostic_ = Diagnostic{};
  diagnostic_.address = address;
  diagnostic_.spreadcycle_requested = settings.spread;
  approved_ = true;
  Config config;
  config.sense_ohm = settings.rsense_uohm / 1000000.0f;
  config.run_rms_ma = settings.run;
  config.hold_rms_ma = settings.hold;
  config.interpolate = settings.interpolate;
  config.motor_limit_rms_ma = settings.run; // Diagnostic cap, not motor rating.
  config.microsteps = settings.microsteps;
  config.uart_address = address;
  config.speed_hz = 1000; config.acceleration = 1000; config.timeout_ms = 5000;
  diagnostic_.current = currentPlan(config.run_rms_ma, std::fmin(double(config.run_rms_ma), config.hold_rms_ma + 0.5), config.sense_ohm);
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
