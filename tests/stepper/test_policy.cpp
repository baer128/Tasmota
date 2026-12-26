// SPDX-License-Identifier: GPL-3.0-or-later
#include "tmotor_hardware.h"
#include "tmotor_policy.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main() {
  auto p = tmotor::currentPlan(TMOTOR_TEST_RUN_RMS_MA, TMOTOR_TEST_HOLD_RMS_MA, TMOTOR_R_SENSE_OHM);
  assert(p.representable && p.vsense && p.irun == 6 && p.ihold == 2);
  assert(!p.stealthchop_range && !p.best_resolution);
  assert(p.run_ma > 198 && p.run_ma < 200 && p.hold_ma > 85 && p.hold_ma < 100);
  assert(tmotor::currentRangeAccepted(p,true));
  assert(!tmotor::currentRangeAccepted(p,false));
  assert(!tmotor::currentRangeAccepted(tmotor::CurrentPlan{},true));
  for(bool spread : {false,true}) for(bool high : {false,true}) {
    uint32_t ioin=high ? 1U<<8 : 0;
    uint32_t g=tmotor::chopperGconf(0x108,ioin,spread);
    assert((g&0xc3)==0xc0 && (g&0x108)==0x108);
    assert(tmotor::spreadCycleSelected(g,ioin)==spread);
    assert(tmotor::spreadCycleSelected(g,ioin^(1U<<8))!=spread);
  }
  // Quantization never rounds requested run/hold current up, at either sense range.
  for(double sense : {.11,.12,.13}) for(double run : {100.0,200.0,260.0,500.0,1000.0}) {
    const auto r=tmotor::currentPlan(run,run/2,sense);
    assert(r.representable && r.run_ma<=run && r.hold_ma<=run/2);
  }
  assert(std::fabs(p.run_ma-198.873782)<0.001);
  assert(std::fabs(p.hold_ma-85.231621)<0.001);
  assert(std::fabs(p.run_ma*9/7-255.694863)<0.01);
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
