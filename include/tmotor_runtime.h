// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMOTOR_RUNTIME_H
#define TMOTOR_RUNTIME_H
#include "tmotor_backend.h"
#include <cstring>
namespace tmotor {
// Single Tasmota owner task. No settings persistence or boot enable.
class Runtime {
 public:
  explicit Runtime(HardwareBackend& hardware): hardware_(hardware), controller_(&hardware,true) {}
  void bootDisable() { error_ = hardware_.bootDisable() ? "None" : "StopFailed"; }
  void externalFault(const char* reason) {
    stop(); known_=false;
    if(controller_.fault()!=generic_stepper::Error::CleanupFailed) error_=reason;
  }
  const MotionSettings& settings() const { return settings_; }
  bool enabled() const { return enabled_; }
  bool busy() const { return controller_.busy(); }
  bool positionValid() const { return known_ && !busy(); }
  int64_t position() const { return position_; }
  int32_t requested() const { return requested_; }
  const char* error() const { return error_; }
  const char* state() const {
    if (busy()) return "Moving";
    if (enabled_) return "Enabled";
    return strcmp(error_,"None") && strcmp(error_,"Stopped") ? "Fault" : "Disabled";
  }
  const char* configure(const MotionSettings& next) {
    if (busy()) return "Busy";
    if (enabled_) return "DisableBeforeConfig";
    if (const char* error=validateMotion(next)) return error;
    settings_=next;
    return "None";
  }
  const char* enable() {
    if (busy()) return "Busy";
    if (enabled_) return "None";
    if (const char* error=validateMotion(settings_)) return error_ = error;
    if (!known_) return error_ = "PositionUnknown_ResetRequired";
    if (controller_.shutdown()!=generic_stepper::Error::None) return error_="CleanupFailed";
    if (!hardware_.prepareMotion(settings_.spread)) return error_="CleanupFailed";
    generic_stepper::Config c;
    c.sense_ohm=TMOTOR_R_SENSE_OHM;
    c.run_rms_ma=settings_.run; c.hold_rms_ma=settings_.hold;
    c.motor_limit_rms_ma=1000; // Software ceiling, NOT a verified motor rating.
    c.microsteps=settings_.microsteps; c.uart_address=settings_.address;
    c.speed_hz=settings_.speed*settings_.microsteps;
    c.acceleration=settings_.accel*settings_.microsteps;
    c.timeout_ms=122000;
    auto e=controller_.initialize(c);
    if (e==generic_stepper::Error::None) e=controller_.reference(0);
    if (e==generic_stepper::Error::None) e=hardware_.powerOn();
    if (e!=generic_stepper::Error::None) {
      error_=generic_stepper::errorName(e);
      if(controller_.shutdown()!=generic_stepper::Error::None) error_="CleanupFailed";
      return error_;
    }
    enabled_=true;
    last_monitor_=millis();
    return error_="None";
  }
  const char* stop() {
    const bool moving=busy();
    if(moving) known_=false;
    const auto e=controller_.shutdown();
    enabled_=false;
    return error_=e!=generic_stepper::Error::None ? generic_stepper::errorName(e) : moving ? "Stopped" : "None";
  }
  const char* resetPosition() {
    if (busy()) return "Busy";
    if (enabled_) return "DisableBeforeReset";
    if (controller_.shutdown()!=generic_stepper::Error::None) return error_="CleanupFailed";
    position_=0; requested_=0; known_=true;
    return error_="None";
  }
  const char* move(int32_t pulses) {
    if (busy()) return "Busy";
    if (!known_) return "PositionUnknown_ResetRequired";
    if (!enabled_) return "EnableRequired";
    const int32_t limit=MaxJobPulses;
    if(!pulses || pulses < -limit || pulses > limit) return "MovePulseLimit_4096";
    if ((pulses>0 && position_>INT64_MAX-pulses) || (pulses<0 && position_<INT64_MIN-int64_t(pulses))) return "PositionOverflow";
    // Move and position count STEP pulses; only speed/acceleration use full steps.
    if (!jobTicks(pulses<0 ? -pulses:pulses,settings_.speed*settings_.microsteps,
                  settings_.accel*settings_.microsteps)) return "MoveDurationLimit_120s";
    requested_=pulses;
    const auto e=controller_.move(1,pulses,millis()); // One job, no queue or re-entrant owner.
    if(e!=generic_stepper::Error::None) {
      known_=false; enabled_=false;
      error_=generic_stepper::errorName(e);
      if(controller_.shutdown()!=generic_stepper::Error::None) error_="CleanupFailed";
      return error_;
    }
    return error_="None";
  }
  void poll() {
    controller_.poll(millis());
    generic_stepper::Completion done;
    if(controller_.takeCompletion(done)) {
      if(done.result==generic_stepper::Error::None) position_+=requested_;
      else known_=false;
      enabled_=false;
      error_=generic_stepper::errorName(done.result);
      if(controller_.shutdown()!=generic_stepper::Error::None) { known_=false; error_="CleanupFailed"; }
    }
    if(enabled_ && uint32_t(millis()-last_monitor_)>=100) {
      last_monitor_=millis();
      const auto e=hardware_.monitor();
      if(e!=generic_stepper::Error::None) {
        stop(); known_=false;
        if(controller_.fault()!=generic_stepper::Error::CleanupFailed) error_=generic_stepper::errorName(e);
      }
    }
  }
 private:
  HardwareBackend& hardware_;
  generic_stepper::Controller controller_;
  MotionSettings settings_;
  bool enabled_=false, known_=true;
  int64_t position_=0;
  int32_t requested_=0;
  uint32_t last_monitor_=0;
  const char* error_="None";
};
}
#endif
