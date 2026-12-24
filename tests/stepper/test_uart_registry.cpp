// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../lib/default/TasmotaSerial-3.7.0/src/TasmotaUartRegistry.h"
#include <cassert>
#include <cstdio>
int main() {
  TasmotaUartRegistry r;
  assert(!r.claim(0,3,0,true) && !r.claim(3,3,0,true));
  assert(!r.claim(2,3,4,true)); // Already installed by a non-Tasmota user.
  assert(r.claim(2,3,0,true));
  assert(r.claimAny(3,0)==1 && r.claimAny(3,0)==0);
  for(int n=0;n<10;++n) assert(r.claimAny(3,0)==-1); // No unsigned wrap.
  assert(!r.release(2,false) && !r.release(1,true));
  assert(r.release(2,true) && !r.release(2,true));
  assert(r.claimAny(3,0)==2 && !r.claim(2,3,0,true));
  assert(r.release(2,false));
  assert(r.claimAny(3,4)==-1);
  assert(r.claimAny(33,0)==-1 && !r.release(32,true));
  puts("PASS: shared UART registry, ownership, installed ports, exhaustion, no external UART0");
}
