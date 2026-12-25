// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMOTOR_POLICY_H
#define TMOTOR_POLICY_H
#include <cmath>
#include <stdint.h>
#include "tmotor_hardware.h"
namespace tmotor {
struct CurrentPlan {
  bool representable = false;
  bool stealthchop_range = false;
  bool best_resolution = false;
  uint8_t irun = 0, ihold = 0;
  double run_ma = 0, hold_ma = 0;
  bool vsense = true;
};
// Floor both currents independently: never increase a requested current.
inline CurrentPlan currentPlan(double run, double hold, double sense) {
  CurrentPlan p;
  if (!std::isfinite(run) || !std::isfinite(hold) || !std::isfinite(sense) ||
      run <= 0 || hold <= 0 || hold > run || sense <= 0 || sense > 1) return p;
  double unit = 0.180 / ((sense + 0.020) * std::sqrt(2.0) * 32) * 1000;
  if (run > 32 * unit) {
    p.vsense = false;
    unit = 0.325 / ((sense + 0.020) * std::sqrt(2.0) * 32) * 1000;
  }
  const double r = std::floor(run / unit), h = std::floor(hold / unit);
  if (r < 1 || r > 32 || h < 1 || h > 32) return p;
  p.representable = true;
  p.irun = static_cast<uint8_t>(r - 1);
  p.ihold = static_cast<uint8_t>(h - 1);
  p.run_ma = r * unit; p.hold_ma = h * unit;
  p.stealthchop_range = p.irun >= 8;
  p.best_resolution = p.irun >= 16;
  return p;
}
// GCONF.en_spreadCycle is inverted by the physical SPREAD input (IOIN bit 8).
inline bool spreadCycleSelected(uint32_t gconf, uint32_t ioin) {
  return bool(gconf & (1U << 2)) != bool(ioin & (1U << 8));
}
inline uint32_t chopperGconf(uint32_t previous, uint32_t ioin, bool spreadcycle) {
  const bool invert = spreadcycle != bool(ioin & (1U << 8));
  return ((previous | (1U << 6) | (1U << 7)) & ~7U) | (uint32_t(invert) << 2);
}
inline bool currentRangeAccepted(const CurrentPlan& p, bool spreadcycle) {
  // Register-range policy only; never a statement about measured current quality.
  return p.representable && (spreadcycle || p.stealthchop_range);
}
// Bounded finite RMT preparation, 1 MHz ticks. Reject unrepresentable periods;
// never silently increase speed. One symbol = 4 us high + remainder low.
inline uint32_t pulsePeriod(unsigned index, unsigned count, uint32_t hz, uint32_t acceleration) {
  if (!count || count > 256 || index >= count || !hz || hz > 10000 || !acceleration) return 0;
  const double up = std::sqrt(2.0 * acceleration * (index + 1));
  const double down = std::sqrt(2.0 * acceleration * (count - index));
  const double speed = std::fmin(double(hz), std::fmin(up, down));
  const double period = std::ceil(1000000.0 / speed);
  return period >= 8 && period <= 32767 ? uint32_t(period) : 0;
}
inline uint8_t crc(const uint8_t* bytes, unsigned count) {
  uint8_t result = 0;
  for (unsigned i = 0; i < count; ++i) {
    uint8_t value = bytes[i];
    for (unsigned bit = 0; bit < 8; ++bit) {
      result = ((result >> 7) ^ (value & 1)) ? (result << 1) ^ 0x07 : result << 1;
      value >>= 1;
    }
  }
  return result;
}
// Hardware replies must carry sync, master address, requested register and CRC.
inline bool reply(const uint8_t* frame, uint8_t reg, uint32_t& value) {
  if (frame[0] != 0x05 || frame[1] != 0xff || frame[2] != reg ||
      frame[7] != crc(frame, 7)) return false;
  value = (uint32_t(frame[3]) << 24) | (uint32_t(frame[4]) << 16) |
          (uint32_t(frame[5]) << 8) | frame[6];
  return true;
}
inline bool addressMatches(uint32_t ioin, uint8_t address) {
  return address <= 3 && (ioin >> 24) == 0x21 &&
      ((ioin >> 2) & 3) == address && (ioin & 1); // ENN must be high.
}
inline bool writeCount(uint32_t before, uint32_t after) {
  return before <= 255 && after <= 255 && uint8_t(after - before) == 1;
}
} // namespace tmotor
#endif
