// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TMC2209_PINS_H
#define TMC2209_PINS_H
namespace tmotor {
struct Pins {
  int step=-1, dir=-1, enable=-1, rx=-1, tx=-1;
  bool distinct() const {
    const int pins[]={step,dir,enable,rx,tx};
    for(unsigned i=0;i<5;++i) {
      if(pins[i]<0) return false;
      for(unsigned j=0;j<i;++j) if(pins[i]==pins[j]) return false;
    }
    return true;
  }
  bool operator==(const Pins& p) const {
    return step==p.step && dir==p.dir && enable==p.enable && rx==p.rx && tx==p.tx;
  }
};
}
#endif
