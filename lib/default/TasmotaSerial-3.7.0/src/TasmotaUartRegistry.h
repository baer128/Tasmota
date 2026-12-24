// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef TASMOTA_UART_REGISTRY_H
#define TASMOTA_UART_REGISTRY_H
#include <stdint.h>
// Caller serializes access with the ESP32 portMUX. No hardware access here.
class TasmotaUartRegistry {
 public:
  bool claim(uint32_t port, uint32_t count, uint32_t installed, bool external) {
    if (count > 32 || port >= count || (external && port == 0)) return false;
    const uint32_t bit = uint32_t(1) << port;
    if ((used_ | installed) & bit) return false;
    used_ |= bit;
    if (external) external_ |= bit;
    return true;
  }
  int claimAny(uint32_t count, uint32_t installed) {
    if (count > 32) return -1;
    for (int port = int(count) - 1; port >= 0; --port) {
      if (claim(port, count, installed, false)) return port;
    }
    return -1;
  }
  bool release(uint32_t port, bool external) {
    if (port >= 32) return false;
    const uint32_t bit = uint32_t(1) << port;
    if (!(used_ & bit) || bool(external_ & bit) != external) return false;
    used_ &= ~bit; external_ &= ~bit;
    return true;
  }
 private:
  uint32_t used_ = 0, external_ = 0;
};
#endif
