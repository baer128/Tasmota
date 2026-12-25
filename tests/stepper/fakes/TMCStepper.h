#include "sdk.h"
// Write-only SDK substitute. No read/getter API: hardware checks must use UART.
class TMC2209Stepper {
 public:
  TMC2209Stepper(Stream* s,float,uint8_t address):stream(s),addr(address) {}
  void GCONF(uint32_t value) { write(0,value); }
  void CHOPCONF(uint32_t value) { write(0x6c,value); }
  void IHOLD_IRUN(uint32_t value) { write(0x10,value); }
  void VACTUAL(uint32_t value) { write(0x22,value); }
  void TPWMTHRS(uint32_t value) { write(0x13,value); }
  void TCOOLTHRS(uint32_t value) { write(0x14,value); }
  void TPOWERDOWN(uint32_t value) { write(0x11,value); }
  void COOLCONF(uint32_t value) { write(0x42,value); }
  void PWMCONF(uint32_t value) { write(0x70,value); }
 private:
  Stream* stream;
  uint8_t addr;
  void write(uint8_t reg,uint32_t value) {
    uint8_t bytes[]={5,addr,uint8_t(reg|128),uint8_t(value>>24),uint8_t(value>>16),uint8_t(value>>8),uint8_t(value),0};
    bytes[7]=tmotor::crc(bytes,7);
    for(uint8_t b:bytes) stream->write(b);
  }
};
