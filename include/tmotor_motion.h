// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMOTOR_MOTION_H
#define TMOTOR_MOTION_H
#include "tmotor_policy.h"
#include "generic_stepper.h"
namespace tmotor {
constexpr uint32_t MaxJobPulses = INT32_MAX - 32768; // PCNT signed accumulator plus overrun headroom.
constexpr uint32_t MaxSpeed = 200000; // Development ceiling, not a measured hardware rating.
constexpr uint32_t MotionClock = 8000000; // 125 ns ticks, APB divider 10.
constexpr uint32_t StepHighTicks = 8; // 1 us; LOW >=1 us throughout the range.
struct MotionSettings {
  uint16_t run = 200, hold = 85, microsteps = 16;
  uint16_t current_limit = 200; // User-supplied motor/board ceiling, not a rating.
  uint32_t rsense_uohm = 120000; // Editable provisional default; JSON stores decimal ohms.
  bool rsense_set = false, reverse = false;
  uint32_t speed = 100, accel = 200; // STEP pulses/s and STEP pulses/s^2.
  uint8_t address = 3;
  bool spread = true;
  bool hold_after_move = false;
  bool interpolate = true; // Preserve the prior INTPOL=1 default.
};
// Run current is still floored. The hold request is rounded to the closest
// *whole-mA nominal register value*: 85 mA selects 85.232 mA, not 56.821 mA.
// This is an explicit <= 0.5 mA allowance, never a whole register-step uplift.
inline CurrentPlan motionCurrent(const MotionSettings& s) {
  return currentPlan(s.run, std::fmin(double(s.run), s.hold + 0.5), s.rsense_uohm / 1000000.0);
}
inline const char* validateMotion(const MotionSettings& s) {
  if(s.rsense_uohm < 10000 || s.rsense_uohm > 1000000) return "RsenseRange_0.01_1.0_Ohm";
  if(s.current_limit < 29 || s.current_limit > 1000) return "CurrentLimitRange_29_1000";
  if(s.run > s.current_limit) return "RunExceedsCurrentLimit";
  if (s.address > 3) return "AddressRange_0_3";
  if (!s.microsteps || s.microsteps > 256 || (s.microsteps & (s.microsteps-1))) return "MicrostepsPowerOfTwo_1_256";
  if (!s.speed || s.speed > MaxSpeed) return "SpeedRange_1_200000";
  if (!s.accel || s.accel > 1000000) return "AccelRange_1_1000000";
  if (s.run < 29 || s.run > 1000) return "CurrentRange_29_1000";
  if (s.hold < 29 || s.hold > s.run) return "HoldCurrentRange_29_RunCurrent";
  const auto p = motionCurrent(s);
  if (!p.representable) return "CurrentNotRepresentable";
  if (!currentRangeAccepted(p,s.spread)) return "StealthChopRequiresIRUN_8_31";
  return nullptr;
}
// Integrate a symmetric trapezoid in distance, including half-step endpoints.
// Interval = time at distance i+1 minus time at i. No instantaneous launch at vmax.
inline double rampTime(double x, double n, double v, double a) {
  const double d = std::fmin(n/2, v*v/(2*a));
  const double peak = std::sqrt(2*a*d);
  const double ta = peak/a, total = 2*ta+(n-2*d)/peak;
  if (x <= d) return std::sqrt(2*x/a);
  if (x >= n-d) return total-std::sqrt(2*(n-x)/a);
  return ta+(x-d)/peak;
}
// Integrate each pulse interval directly. No subtraction of two large absolute
// times: this retains precision near the end of multi-billion-pulse jobs.
inline uint32_t motionTicks(uint32_t i,uint32_t n,uint32_t hz,uint32_t accel) {
  if (!n || n > MaxJobPulses || i >= n || !hz || hz > MaxSpeed || !accel || accel > 1000000) return 0;
  i=i<n-1-i ? i : n-1-i; // Canonical half: exactly symmetric tick rounding.
  const double d=std::fmin(n/2.0,double(hz)*hz/(2.0*accel));
  const double peak=std::sqrt(2.0*accel*d), scale=std::sqrt(2.0/accel);
  double x=i, end=double(i)+1, seconds=0;
  if(x<d) { const double y=std::fmin(end,d); seconds+=scale*(y-x)/(std::sqrt(y)+std::sqrt(x)); x=y; }
  if(x<end && x<n-d) { const double y=std::fmin(end,n-d); seconds+=(y-x)/peak; x=y; }
  if(x<end) seconds+=scale*(end-x)/(std::sqrt(n-x)+std::sqrt(n-end));
  return uint32_t(std::ceil(MotionClock*seconds));
}
inline uint64_t jobTicks(uint32_t n,uint32_t hz,uint32_t accel) {
  if(!n || n>MaxJobPulses || !hz || hz>MaxSpeed || !accel || accel>1000000) return 0;
  // Conservative duration bound: analytic time plus <=1 tick rounding per pulse.
  return uint64_t(std::ceil(MotionClock*rampTime(n,n,hz,accel)))+n+MotionClock/1000;
}
struct IntervalRun { uint32_t ticks=0, count=0; };
class StreamPlan {
 public:
  uint32_t n=0,hz=0,accel=0,index=0;
  void begin(uint32_t steps,uint32_t speed,uint32_t acceleration) { n=steps;hz=speed;accel=acceleration;index=0; }
  bool next(IntervalRun& run) {
    if(index>=n) return false;
    const double d=std::fmin(n/2.0,double(hz)*hz/(2.0*accel));
    const uint32_t up=uint32_t(std::floor(d)), down=uint32_t(std::ceil(n-d));
    uint32_t limit=index<up ? up : index>=down ? n : index>=d && index+1<=n-d ? uint32_t(std::floor(n-d)) : index+1;
    run.ticks=motionTicks(index,n,hz,accel);
    // Each phase is monotone. Find the maximal run with this tick interval.
    uint32_t lo=index+1,hi=limit;
    while(lo<hi) { const uint32_t mid=lo+(hi-lo)/2; if(motionTicks(mid,n,hz,accel)==run.ticks) lo=mid+1; else hi=mid; }
    run.count=lo-index;index=lo;return true;
  }
};
}
#endif
