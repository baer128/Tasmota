#include "sdk.h"
class TasmotaSerial {
 public:
  static bool claimExternalUart(uint32_t port) {
    fake::state.calls.emplace_back("claim");
    const uint32_t installed = fake::state.installed[port] ? 1U<<port : 0;
    return fake::state.registry.claim(port,3,installed,true);
  }
  static bool releaseExternalUart(uint32_t port) {
    fake::state.calls.emplace_back("release_claim");
    return !fake::state.installed[port] && fake::state.registry.release(port,true);
  }
};
