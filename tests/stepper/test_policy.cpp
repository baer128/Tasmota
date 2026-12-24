// SPDX-License-Identifier: GPL-3.0-or-later
#include "tmotor_policy.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main() {
  auto p = tmotor::currentPlan(TMOTOR_TEST_RUN_RMS_MA, TMOTOR_TEST_HOLD_RMS_MA, TMOTOR_R_SENSE_OHM);
  assert(p.representable && p.vsense && p.irun == 6 && p.ihold == 2);
  assert(!p.stealthchop_range && !p.best_resolution);
  assert(p.run_ma > 198 && p.run_ma < 200 && p.hold_ma > 85 && p.hold_ma < 100);
  for (double bad : {0.0, -1.0, double(INFINITY), double(NAN)}) {
    assert(!tmotor::currentPlan(bad, 100, .12).representable);
    assert(!tmotor::currentPlan(200, 100, bad).representable);
  }
  assert(!tmotor::currentPlan(200, 201, .12).representable);
  assert(!tmotor::currentPlan(1, 1, .12).representable);
  assert(!tmotor::currentPlan(5000, 100, .12).representable);
  auto q = tmotor::currentPlan(260, 100, .12);
  assert(q.irun == 8 && q.stealthchop_range && q.run_ma <= 260);
  assert(tmotor::writeCount(255, 0) && !tmotor::writeCount(0, 0));
  assert(!tmotor::writeCount(0, 2) && !tmotor::writeCount(0, 257));
  for (uint8_t a = 0; a < 4; ++a) {
    assert(tmotor::addressMatches(0x21000001 | (a << 2), a));
    assert(!tmotor::addressMatches(0x21000000 | (a << 2), a));
    assert(!tmotor::addressMatches(0x20000001 | (a << 2), a));
  }
  const uint8_t gconf_request[] = {5,0,0};
  assert(tmotor::crc(gconf_request,3)==0x48);
  uint8_t frame[] = {5, 255, 0x6c, 1, 2, 3, 4, 0}; frame[7] = tmotor::crc(frame,7);
  uint32_t value = 0;
  assert(tmotor::reply(frame,0x6c,value) && value == 0x01020304);
  assert(!tmotor::reply(frame,0x6f,value));
  for (unsigned i=0; i<8; ++i) {
    frame[i] ^= 1; assert(!tmotor::reply(frame,0x6c,value)); frame[i] ^= 1;
  }
  printf("PASS: current policy IRUN=%u IHOLD=%u actual=%.3f/%.3f mA; low-current lock; UART reply validation\n",p.irun,p.ihold,p.run_ma,p.hold_ma);
}
