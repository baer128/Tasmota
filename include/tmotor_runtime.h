// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMOTOR_RUNTIME_H
#define TMOTOR_RUNTIME_H
#include "tmotor_backend.h"
#include <cstring>
namespace tmotor {
struct MoveResult {
  uint32_t id=0;
  int32_t requested=0;
  bool executed_known=false;
  const char* state="None";
  const char* error="None";
};
// One owner task, one outstanding job and one deferred terminal event.
// A result is removed from the queue BEFORE invoking rules/Berry (reentrancy).
class Runtime {
 public:
  explicit Runtime(HardwareBackend& hardware): hardware_(hardware), controller_(&hardware,true) {}
  void bootDisable() { error_ = hardware_.bootDisable() ? "None" : "StopFailed"; }
  void externalFault(const char* reason) { finish(reason); known_=false; }
  const MotionSettings& settings() const { return settings_; }
  bool enabled() const { return enabled_; }
  bool busy() const { return controller_.busy(); }
  bool positionValid() const { return known_ && !busy(); }
  int64_t position() const { return position_; }
  int32_t requested() const { return requested_; }
  uint32_t moveId() const { return job_id_; }
  const MoveResult& lastResult() const { return last_; }
  bool eventPending() const { return pending_; }
  bool takeEvent(MoveResult& result) { if(!pending_) return false; result=last_; pending_=false; return true; }
  const char* error() const { return error_; }
  const char* disableReason() const { return disable_reason_; }
  const char* state() const {
    if(busy()) return "Moving";
    if(enabled_) return "Enabled";
    return strcmp(error_,"None") && strcmp(error_,"Stopped") ? "Fault" : "Disabled";
  }
  const char* canConfigure(const MotionSettings& next) const {
    if(busy()) return "Busy";
    if(enabled_) return "DisableBeforeConfig";
    if(controller_.fault()==generic_stepper::Error::CleanupFailed) return "CleanupFailed";
    const char* error=validateMotion(next);
    return error ? error : "None";
  }
  const char* configure(const MotionSettings& next) {
    const char* error=canConfigure(next);
    if(strcmp(error,"None")) return error;
    // Never combine an existing relative position with a different angular unit.
    if(position_ && settings_.microsteps!=next.microsteps) known_=false;
    settings_=next;
    return "None";
  }
  const char* enable() {
    if(busy()) return "Busy";
    if(enabled_) return "None";
    disable_reason_="InitializationFailed";
    if(const char* error=validateMotion(settings_)) return error_=error;
    if(!settings_.rsense_set) return error_="RsenseNotConfigured";
    if(!known_) return error_="PositionUnknown_ResetRequired";
    if(controller_.shutdown()!=generic_stepper::Error::None) return error_="CleanupFailed";
    if(!hardware_.prepareMotion(settings_.spread)) return error_="PinsOrResourcesUnavailable";
    generic_stepper::Config c;
    c.sense_ohm=settings_.rsense_uohm/1000000.0f;
    c.run_rms_ma=settings_.run; c.hold_rms_ma=settings_.hold;
    c.motor_limit_rms_ma=settings_.current_limit;
    c.hold_after_move=settings_.hold_after_move; c.interpolate=settings_.interpolate;
    c.microsteps=settings_.microsteps; c.uart_address=settings_.address; c.reverse=settings_.reverse;
    c.speed_hz=settings_.speed; c.acceleration=settings_.accel; c.timeout_ms=5000;
    auto e=controller_.initialize(c);
    if(e==generic_stepper::Error::None) e=controller_.reference(0);
    if(e==generic_stepper::Error::None) e=hardware_.powerOn();
    if(e!=generic_stepper::Error::None) {
      error_=generic_stepper::errorName(e);
      if(controller_.shutdown()!=generic_stepper::Error::None) error_="CleanupFailed";
      return error_;
    }
    enabled_=true; last_monitor_=millis(); disable_reason_="None";
    return error_="None";
  }
  const char* stop(const char* reason="Command") {
    const char* result=finish(busy() ? "Stopped" : "None");
    disable_reason_=reason;
    return result;
  }
  const char* resetPosition() {
    if(busy()) return "Busy";
    if(enabled_) return "DisableBeforeReset";
    if(controller_.shutdown()!=generic_stepper::Error::None) return error_="CleanupFailed";
    position_=0; requested_=0; known_=true;
    return error_="None";
  }
  const char* move(int32_t pulses) {
    if(busy()) return "Busy";
    if(pending_) return "CompletionPending";
    if(!known_) return "PositionUnknown_ResetRequired";
    if(!enabled_) return "EnableRequired";
    if(!pulses || pulses < -int32_t(MaxJobPulses) || pulses > int32_t(MaxJobPulses)) return "MovePulseLimit_2147450879";
    if((pulses>0 && position_>INT64_MAX-pulses) || (pulses<0 && position_<INT64_MIN-int64_t(pulses))) return "PositionOverflow";
    const uint64_t duration_ms=jobTicks(pulses<0 ? -pulses:pulses,settings_.speed,settings_.accel)/(MotionClock/1000)+1;
    if(job_id_==UINT32_MAX) return "MoveIdExhausted_RestartRequired";
    requested_=pulses; ++job_id_; active_=true;
    const auto e=controller_.move(job_id_,pulses,millis(),duration_ms+duration_ms/100+5000);
    if(e!=generic_stepper::Error::None) return finish(generic_stepper::errorName(e));
    return error_="None";
  }
  void poll() {
    controller_.poll(millis());
    generic_stepper::Completion done;
    if(controller_.takeCompletion(done)) finish(generic_stepper::errorName(done.result));
    if(enabled_ && uint32_t(millis()-last_monitor_)>=100) {
      last_monitor_=millis();
      const auto e=hardware_.monitor();
      if(e!=generic_stepper::Error::None) externalFault(generic_stepper::errorName(e));
    }
  }
 private:
  const char* finish(const char* reason) {
    const bool hold=active_ && !strcmp(reason,"None") && settings_.hold_after_move;
    const auto e=hold ? generic_stepper::Error::None : controller_.shutdown();
    enabled_=hold;
    disable_reason_=hold ? "None" : !strcmp(reason,"None") ? (active_ ? "Completed" : "Command") : reason;
    error_=e==generic_stepper::Error::None ? reason : generic_stepper::errorName(e);
    if(active_) {
      const bool success=!strcmp(error_,"None");
      if(success) position_+=requested_; else known_=false;
      last_.id=job_id_; last_.requested=requested_; last_.executed_known=success;
      last_.error=error_; last_.state=success ? "Completed" : !strcmp(error_,"Stopped") ? "Aborted" : "Failed";
      active_=false; pending_=true;
    }
    return error_;
  }
  HardwareBackend& hardware_;
  generic_stepper::Controller controller_;
  MotionSettings settings_;
  bool enabled_=false, known_=true, active_=false, pending_=false;
  int64_t position_=0;
  int32_t requested_=0;
  uint32_t job_id_=0, last_monitor_=0;
  MoveResult last_;
  const char* error_="None";
  const char* disable_reason_="Boot";
};
}
#endif
