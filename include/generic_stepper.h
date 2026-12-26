// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef GENERIC_STEPPER_H
#define GENERIC_STEPPER_H

#include <stddef.h>
#include <stdint.h>

namespace generic_stepper {

enum class Error : uint8_t {
  None, HardwareLocked, BackendUnavailable, InvalidConfig, AlreadyInitialized,
  NotReady, PositionUnknown, InvalidMove, Busy, CompletionPending,
  UartUnavailable, DriverUnavailable, EngineUnavailable, CleanupFailed,
  StartFailed, CommunicationLost, EngineFailed, Timeout, Stopped, StopFailed,
  PositionMismatch, StreamUnderrun, TimingViolation
};
enum class State : uint8_t { Locked, Uninitialized, Ready, Moving, Fault };

struct Config {
  float sense_ohm = 0;
  uint16_t run_rms_ma = 0;       // No motor current default.
  uint16_t hold_rms_ma = 0;
  uint16_t motor_limit_rms_ma = 0; // Must come from verified motor/board limits.
  uint16_t microsteps = 16;
  uint32_t speed_hz = 0;        // STEP pulses per second.
  uint32_t acceleration = 0;    // STEP pulses per second squared.
  uint64_t timeout_ms = 0;
  bool reverse = false;
  bool hold_after_move = false;
  bool interpolate = true;
  uint8_t uart_address = 0;
};

struct Sample {
  Error error = Error::None;
  bool running = false;
  int32_t executed_pulses = 0;  // Signed displacement for this job, not rotor feedback.
};

// All methods run in one owner task, never an ISR. Backend must outlive Controller.
// reserve* must report actual allocation failures, including partial allocation.
// UART reservation must coordinate with Tasmota and never fall back to its console.
// verifyDriver must check identity, writes and configuration readback with EN off.
// halt must stop pulse production and disable EN even after partial initialization.
// release must quiesce/join callbacks/tasks before freeing anything; idempotent.
// start failure may have emitted pulses. sample must be a nonblocking cached
// snapshot, including queued motion and UART/engine faults; schedule UART
// diagnostics separately. A queued job is running even before its first pulse.
// Integration must explicitly approve initialization; constructing a controller
// never reserves resources or enables a motor.
class Backend {
 public:
  virtual ~Backend() = default;
  virtual Error reserveUart(const Config&) = 0;
  virtual Error verifyDriver(const Config&) = 0;
  virtual Error reservePulseEngine(const Config&) = 0;
  // Called only after sample confirms completion. Hold must quiesce pulses
  // without disabling power; unsupported backends reject it safely.
  virtual bool complete(bool hold) { return !hold && halt(); }
  virtual bool halt() = 0;
  virtual bool release() = 0;
  virtual bool start(int32_t pulses) = 0;
  virtual Sample sample() = 0;
};

struct Completion {
  uint32_t job_id = 0;
  Error result = Error::None;
  int32_t requested_pulses = 0;
};

class Controller {
 public:
  // Production objects must have application lifetime. No implicit destructor
  // cleanup: an engine task/ISR may still own references after a failed halt.
  // Commissioning approval is supplied by integration code, never a motion command.
  explicit Controller(Backend* backend = nullptr, bool commissioned = false);
  Controller(const Controller&) = delete;
  Controller& operator=(const Controller&) = delete;
  Error initialize(const Config& config);
  Error reference(int64_t pulse_position); // Manual software reference, no sensor claim.
  Error move(uint32_t job_id, int32_t pulses, uint32_t now_ms, uint64_t timeout_ms = 0);
  Error stop();
  Error shutdown(); // Release safely; permits explicit reinitialization after a fault.
  void poll(uint32_t now_ms);
  bool takeCompletion(Completion& completion);
  State state() const { return state_; }
  Error fault() const { return fault_; }
  bool positionKnown() const { return position_known_ && !busy(); }
  int64_t position() const { return position_; }
  bool busy() const { return state_ == State::Moving; }
  static bool validConfig(const Config& config);

 private:
  Error failInitialization(Error error);
  void failMotion(Error error);
  Backend* backend_;
  State state_;
  Error fault_;
  Config config_;
  bool position_known_ = false;
  int64_t position_ = 0;
  int64_t target_ = 0;
  uint32_t last_ms_ = 0;
  uint64_t elapsed_ms_ = 0, timeout_ms_ = 0;
  Completion completion_;
  bool completion_pending_ = false;
};

const char* errorName(Error error);
const char* stateName(State state);
bool parsePulses(const char* data, size_t length, int32_t& pulses);

}  // namespace generic_stepper
#endif
