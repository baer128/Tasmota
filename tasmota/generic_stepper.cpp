// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(USE_TMC2209) || defined(USE_GENERIC_STEPPER) || defined(STEPPER_HOST_TEST)
#include "generic_stepper.h"
#include <cmath>
#include <limits>

namespace generic_stepper {

Controller::Controller(Backend* backend, bool commissioned)
    : backend_(backend),
      state_(commissioned ? State::Uninitialized : State::Locked),
      fault_(commissioned ? Error::None : Error::HardwareLocked) {}

bool Controller::validConfig(const Config& c) {
  // Software ceilings only; not a claim that hardware supports these values.
  return std::isfinite(c.sense_ohm) && c.sense_ohm > 0 && c.sense_ohm <= 1 &&
      c.run_rms_ma > 0 && c.run_rms_ma <= c.motor_limit_rms_ma &&
      c.hold_rms_ma <= c.run_rms_ma && c.microsteps > 0 && c.microsteps <= 256 &&
      (c.microsteps & (c.microsteps - 1)) == 0 && c.uart_address <= 3 &&
      c.speed_hz > 0 && c.speed_hz <= 200000 &&
      c.acceleration > 0 && c.acceleration <= 1000000 &&
      c.timeout_ms > 0 && c.timeout_ms <= INT64_MAX;
}

Error Controller::shutdown() {
  if (state_ == State::Locked) return Error::HardwareLocked;
  if (busy()) stop();
  if (backend_ && !backend_->release()) {
    state_ = State::Fault;
    return fault_ = Error::CleanupFailed;
  }
  state_ = State::Uninitialized;
  fault_ = Error::None;
  position_known_ = false;
  completion_pending_ = false;
  return Error::None;
}

Error Controller::initialize(const Config& config) {
  if (state_ == State::Locked) { return Error::HardwareLocked; }
  if (state_ != State::Uninitialized) { return Error::AlreadyInitialized; }
  if (!validConfig(config)) { return Error::InvalidConfig; }
  if (!backend_) { return Error::BackendUnavailable; }
  config_ = config;
  // EN off precedes all resource acquisition. No fallback to UART0 is allowed
  // by the backend contract; a failed stage must not start a later stage.
  if (!backend_->halt()) { return failInitialization(Error::StopFailed); }
  Error error = backend_->reserveUart(config);
  if (error != Error::None) { return failInitialization(error); }
  error = backend_->verifyDriver(config);
  if (error != Error::None) { return failInitialization(error); }
  error = backend_->reservePulseEngine(config);
  if (error != Error::None) { return failInitialization(error); }
  state_ = State::Ready;
  return Error::None;
}

Error Controller::failInitialization(Error error) {
  const bool halted = backend_->halt();
  const bool released = backend_->release(); // Also when halt failed.
  fault_ = (halted && released) ? error : Error::CleanupFailed;
  state_ = State::Fault;
  position_known_ = false;
  return fault_;
}

Error Controller::reference(int64_t pulse_position) {
  if (busy()) { return Error::Busy; }
  if (state_ != State::Ready) { return Error::NotReady; }
  if (completion_pending_) { return Error::CompletionPending; }
  position_ = pulse_position;
  position_known_ = true;
  return Error::None;
}

Error Controller::move(uint32_t job_id, int32_t pulses, uint32_t now_ms, uint64_t timeout_ms) {
  if (state_ == State::Locked) { return Error::HardwareLocked; }
  if (busy()) { return Error::Busy; }
  if (state_ != State::Ready) { return Error::NotReady; }
  if (completion_pending_) { return Error::CompletionPending; }
  if (!position_known_) { return Error::PositionUnknown; }
  if (!job_id || !pulses || pulses == INT32_MIN ||
      (pulses > 0 && position_ > INT64_MAX - pulses) ||
      (pulses < 0 && position_ < INT64_MIN - static_cast<int64_t>(pulses))) {
    return Error::InvalidMove;
  }
  target_ = position_ + pulses;
  completion_.job_id = job_id;
  completion_.requested_pulses = pulses;
  completion_.result = Error::None;
  last_ms_ = now_ms; elapsed_ms_ = 0; timeout_ms_ = timeout_ms ? timeout_ms : config_.timeout_ms;
  state_ = State::Moving;
  if (!backend_->start(pulses)) {
    failMotion(Error::StartFailed);
    return fault_;
  }
  return Error::None; // Accepted, not completed.
}

void Controller::failMotion(Error error) {
  fault_ = backend_->halt() ? error : Error::StopFailed;
  state_ = State::Fault;
  position_known_ = false;
  completion_.result = fault_;
  completion_pending_ = true;
  // Keep resources alive after an active job: no racing task/ISR destruction.
  // shutdown() must succeed before a separate explicit reinitialization.
}

Error Controller::stop() {
  if (state_ == State::Locked) { return Error::HardwareLocked; }
  if (busy()) {
    failMotion(Error::Stopped);
    return fault_;
  }
  if (state_ == State::Fault && backend_) {
    if (!backend_->halt()) { fault_ = Error::StopFailed; }
    return fault_; // A retry may stop hardware but never clears the fault.
  }
  return state_ == State::Ready ? Error::None : Error::NotReady;
}

void Controller::poll(uint32_t now_ms) {
  if (!busy()) { return; }
  // Unsigned elapsed time handles one millis() wrap; poll regularly.
  elapsed_ms_ += uint32_t(now_ms-last_ms_); last_ms_=now_ms;
  if (elapsed_ms_ >= timeout_ms_) {
    failMotion(Error::Timeout);
    return;
  }
  const Sample sample = backend_->sample();
  if (sample.error != Error::None) { failMotion(sample.error); return; }
  const int32_t requested = completion_.requested_pulses;
  if ((requested > 0 && (sample.executed_pulses < 0 || sample.executed_pulses > requested)) ||
      (requested < 0 && (sample.executed_pulses > 0 || sample.executed_pulses < requested))) {
    failMotion(Error::PositionMismatch);
    return;
  }
  if (sample.running) { return; }
  if (sample.executed_pulses != completion_.requested_pulses) {
    failMotion(Error::PositionMismatch);
    return;
  }
  // Successful completion may retain power; abort/fault always uses halt().
  if (!backend_->complete(config_.hold_after_move)) { failMotion(Error::StopFailed); return; }
  position_ = target_;
  state_ = State::Ready;
  completion_pending_ = true;
}

bool Controller::takeCompletion(Completion& completion) {
  if (!completion_pending_) { return false; }
  completion = completion_;
  completion_pending_ = false;
  return true;
}

bool parsePulses(const char* data, size_t length, int32_t& pulses) {
  if (!data || !length) { return false; }
  size_t offset = 0;
  bool negative = false;
  if (data[0] == '-' || data[0] == '+') {
    negative = data[0] == '-';
    if (++offset == length) { return false; }
  }
  uint32_t value = 0;
  for (; offset < length; ++offset) {
    if (data[offset] < '0' || data[offset] > '9') { return false; }
    const uint32_t digit = data[offset] - '0';
    if (value > (static_cast<uint32_t>(INT32_MAX) - digit) / 10) { return false; }
    value = value * 10 + digit;
  }
  if (!value) { return false; }
  pulses = negative ? -static_cast<int32_t>(value) : static_cast<int32_t>(value);
  return true;
}

const char* errorName(Error error) {
  switch (error) {
#define STEPPER_ERROR_NAME(name) case Error::name: return #name;
    STEPPER_ERROR_NAME(None) STEPPER_ERROR_NAME(HardwareLocked)
    STEPPER_ERROR_NAME(BackendUnavailable) STEPPER_ERROR_NAME(InvalidConfig)
    STEPPER_ERROR_NAME(AlreadyInitialized) STEPPER_ERROR_NAME(NotReady)
    STEPPER_ERROR_NAME(PositionUnknown) STEPPER_ERROR_NAME(InvalidMove)
    STEPPER_ERROR_NAME(Busy) STEPPER_ERROR_NAME(CompletionPending)
    STEPPER_ERROR_NAME(UartUnavailable) STEPPER_ERROR_NAME(DriverUnavailable)
    STEPPER_ERROR_NAME(EngineUnavailable) STEPPER_ERROR_NAME(CleanupFailed)
    STEPPER_ERROR_NAME(StartFailed) STEPPER_ERROR_NAME(CommunicationLost)
    STEPPER_ERROR_NAME(EngineFailed) STEPPER_ERROR_NAME(Timeout)
    STEPPER_ERROR_NAME(Stopped) STEPPER_ERROR_NAME(StopFailed)
    STEPPER_ERROR_NAME(PositionMismatch) STEPPER_ERROR_NAME(StreamUnderrun) STEPPER_ERROR_NAME(TimingViolation)
#undef STEPPER_ERROR_NAME
  }
  return "Unknown";
}

const char* stateName(State state) {
  switch (state) {
    case State::Locked: return "Locked";
    case State::Uninitialized: return "Uninitialized";
    case State::Ready: return "Ready";
    case State::Moving: return "Moving";
    case State::Fault: return "Fault";
  }
  return "Unknown";
}
}  // namespace generic_stepper
#endif
