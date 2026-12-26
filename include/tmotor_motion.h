// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMOTOR_MOTION_H
#define TMOTOR_MOTION_H
#include "tmotor_policy.h"
#include "generic_stepper.h"
namespace tmotor {
constexpr unsigned MaxJobPulses = 4096;
constexpr uint32_t MotionClock = 1000000; // 1 MHz fits the classic ESP32 APB divider.
struct MotionSettings {
  uint16_t run = 200, hold = 85, microsteps = 16;
  uint16_t current_limit = 200; // User-supplied motor/board ceiling, not a rating.
  uint32_t rsense_uohm = 120000; // Editable provisional default; JSON stores decimal ohms.
  bool rsense_set = false, reverse = false;
  uint32_t speed = 100, accel = 200; // STEP pulses/s and STEP pulses/s^2.
  uint8_t address = 3;
  bool spread = true;
  bool hold_after_move = false;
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
  if (!s.speed || s.speed > 10000) return "SpeedRange_1_10000";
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
inline uint32_t motionTicks(unsigned i,unsigned n,uint32_t hz,uint32_t accel) {
  if (!n || n > MaxJobPulses || i >= n || !hz || hz > 10000 || !accel || accel > 1000000) return 0;
  return uint32_t(std::ceil(MotionClock * (rampTime(i+1,n,hz,accel)-rampTime(i,n,hz,accel))));
}
inline uint32_t jobTicks(unsigned n,uint32_t hz,uint32_t accel) {
  uint64_t ticks=1000; // 1 ms setup before the first rising edge.
  for(unsigned i=0;i<n;++i) {
    const uint32_t t=motionTicks(i,n,hz,accel);
    if(t<2) return 0;
    ticks+=t;
    if(ticks>120*MotionClock) return 0;
  }
  return n && n<=MaxJobPulses ? uint32_t(ticks) : 0;
}
}
#endif
