// SPDX-License-Identifier: GPL-3.0-or-later
#include "generic_stepper.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace generic_stepper;

struct Fake : Backend {
  std::vector<std::string> calls;
  int fail_stage = 0;
  bool halt_ok = true, release_ok = true, start_ok = true;
  Sample next;
  Error reserveUart(const Config&) override {
    calls.push_back("uart"); return fail_stage == 1 ? Error::UartUnavailable : Error::None;
  }
  Error verifyDriver(const Config&) override {
    calls.push_back("verify"); return fail_stage == 2 ? Error::DriverUnavailable : Error::None;
  }
  Error reservePulseEngine(const Config&) override {
    calls.push_back("engine"); return fail_stage == 3 ? Error::EngineUnavailable : Error::None;
  }
  bool halt() override { calls.push_back("halt"); return halt_ok; }
  bool release() override { calls.push_back("release"); return release_ok; }
  bool start(int32_t) override { calls.push_back("start"); return start_ok; }
  Sample sample() override { calls.push_back("sample"); return next; }
};

// Synthetic values for fake hardware only; not a motor/board recommendation.
Config config() {
  Config c;
  c.sense_ohm = 0.12f;
  c.run_rms_ma = 400; c.hold_rms_ma = 100; c.motor_limit_rms_ma = 500;
  c.speed_hz = 1000; c.acceleration = 1000; c.timeout_ms = 100;
  return c;
}
void ready(Controller& c) {
  assert(c.initialize(config()) == Error::None);
  assert(!c.positionKnown());
  assert(c.reference(0) == Error::None);
}
void checkCompletion(Controller& c, Error result, uint32_t job = 7) {
  Completion event;
  assert(c.takeCompletion(event));
  assert(event.job_id == job && event.result == result);
  assert(event.requested_pulses == 160);
  assert(!c.takeCompletion(event));
}

int main() {
  {
    Fake f; Controller c(&f,true); auto cfg=config(); cfg.hold_after_move=true;
    assert(c.initialize(cfg)==Error::None && c.reference(0)==Error::None);
    assert(c.move(7,160,0)==Error::None); f.next.executed_pulses=160;
    c.poll(1); // A backend without explicit hold support must fail safely.
    assert(c.fault()==Error::StopFailed && !c.positionKnown());
    checkCompletion(c,Error::StopFailed);
  }
  {
    Fake f; Controller c(&f); // Physical backend presence alone cannot unlock.
    assert(c.initialize(config()) == Error::HardwareLocked);
    assert(c.move(7, 160, 0) == Error::HardwareLocked);
    assert(c.stop() == Error::HardwareLocked);
    c.poll(100);
    assert(f.calls.empty());
    Controller absent(nullptr, true);
    assert(absent.initialize(config()) == Error::BackendUnavailable);
  }
  {
    Fake f; Controller c(&f, true);
    std::vector<Config> invalid;
    auto add = [&](Config v) { invalid.push_back(v); };
    Config v = config(); v.sense_ohm = NAN; add(v);
    v = config(); v.sense_ohm = INFINITY; add(v);
    v = config(); v.sense_ohm = 0; add(v);
    v = config(); v.run_rms_ma = 0; add(v);
    v = config(); v.motor_limit_rms_ma = 399; add(v);
    v = config(); v.hold_rms_ma = 401; add(v);
    v = config(); v.microsteps = 3; add(v);
    v = config(); v.microsteps = 0; add(v);
    v = config(); v.microsteps = 512; add(v);
    v = config(); v.uart_address = 4; add(v);
    v = config(); v.speed_hz = 200001; add(v);
    v = config(); v.acceleration = 0; add(v);
    v = config(); v.timeout_ms = UINT64_MAX; add(v);
    v = config(); v.timeout_ms = 0; add(v);
    for (auto bad : invalid) { assert(c.initialize(bad) == Error::InvalidConfig); }
    assert(f.calls.empty());
    for (uint16_t ms = 1; ms <= 256; ms *= 2) {
      v = config(); v.microsteps = ms; assert(Controller::validConfig(v));
    }
  }
  for (int stage = 1; stage <= 3; ++stage) {
    Fake f; f.fail_stage = stage; Controller c(&f, true);
    const Error errors[] = {Error::None, Error::UartUnavailable,
                            Error::DriverUnavailable, Error::EngineUnavailable};
    assert(c.initialize(config()) == errors[stage]);
    std::vector<std::string> expected = {"halt", "uart"};
    if (stage >= 2) expected.push_back("verify");
    if (stage >= 3) expected.push_back("engine");
    expected.push_back("halt"); expected.push_back("release");
    assert(f.calls == expected);
    assert(c.state() == State::Fault && !c.positionKnown());
    auto count = f.calls.size();
    assert(c.initialize(config()) == Error::AlreadyInitialized);
    assert(f.calls.size() == count); // Never spawn a second engine after failure.
  }
  for (bool halt_fails : {false, true}) {
    Fake f; f.fail_stage = 1; f.halt_ok = !halt_fails; f.release_ok = false;
    Controller c(&f, true);
    assert(c.initialize(config()) == Error::CleanupFailed);
    assert(f.calls.back() == "release");
  }
  {
    Fake f; Controller c(&f, true);
    assert(c.initialize(config()) == Error::None);
    assert((f.calls == std::vector<std::string>{"halt", "uart", "verify", "engine"}));
    assert(c.move(7, 160, 0) == Error::PositionUnknown);
    assert(c.reference(0) == Error::None);
    assert(c.move(0, 160, 0) == Error::InvalidMove);
    assert(c.move(7, 0, 0) == Error::InvalidMove);
    assert(c.move(7, INT32_MIN, 0) == Error::InvalidMove);
    assert(c.reference(INT64_MAX) == Error::None);
    assert(c.move(7, 1, 0) == Error::InvalidMove);
    assert(c.reference(INT64_MIN) == Error::None);
    assert(c.move(7, -1, 0) == Error::InvalidMove);
    assert(c.reference(0) == Error::None);
    assert(c.move(7, 160, 0) == Error::None);
    assert(c.busy() && !c.positionKnown());
    assert(c.move(8, -160, 1) == Error::Busy);
    assert(c.reference(0) == Error::Busy);
    Completion event; assert(!c.takeCompletion(event));
    f.next.running = true; c.poll(1);
    assert(c.busy() && c.position() == 0);
    f.next.running = false; f.next.executed_pulses = 160; c.poll(2);
    assert(!c.busy() && c.positionKnown() && c.position() == 160);
    assert(c.move(8, -160, 3) == Error::CompletionPending);
    assert(c.reference(0) == Error::CompletionPending);
    checkCompletion(c, Error::None);
    assert(c.move(8, -160, 3) == Error::None);
    f.next.executed_pulses = -160; c.poll(4);
    assert(c.position() == 0);
    assert(c.takeCompletion(event) && event.job_id == 8 && event.result == Error::None);
  }
  for (auto error : {Error::CommunicationLost, Error::EngineFailed, Error::PositionMismatch,
                     Error::Timeout, Error::Stopped, Error::StartFailed, Error::StopFailed}) {
    Fake f; Controller c(&f, true); ready(c);
    if (error == Error::StartFailed) f.start_ok = false;
    auto start = c.move(7, 160, UINT32_MAX - 49);
    assert(start == (error == Error::StartFailed ? error : Error::None));
    if (error == Error::Stopped) { assert(c.stop() == error); }
    else if (error == Error::Timeout) { c.poll(50); } // 100 ms across wrap.
    else if (error == Error::StopFailed) {
      f.halt_ok = false; assert(c.stop() == error);
      f.halt_ok = true; assert(c.stop() == error); // Retry never clears fault.
    } else if (error != Error::StartFailed) {
      f.next.error = error == Error::PositionMismatch ? Error::None : error;
      f.next.executed_pulses = 159; c.poll(0);
    }
    assert(c.state() == State::Fault && !c.positionKnown());
    assert(c.position() == 0);
    checkCompletion(c, error);
    assert(c.move(8, 160, 51) == Error::NotReady);
    assert(c.reference(0) == Error::NotReady);
    auto count = f.calls.size(); c.poll(200); assert(f.calls.size() == count);
  }
  {
    Fake f; Controller c(&f, true); ready(c);
    c.move(7, 160, UINT32_MAX - 49);
    f.next.running = true; c.poll(49); assert(c.busy()); // 99 ms, no early timeout.
    c.poll(50); checkCompletion(c, Error::Timeout);
  }
  {
    Fake f; Controller c(&f, true); ready(c);
    c.move(7, 160, 0); f.next.executed_pulses = 160; f.halt_ok = false;
    c.poll(1); checkCompletion(c, Error::StopFailed);
    assert(!c.positionKnown());
  }
  for (int32_t requested : {160, -160}) {
    for (int32_t observed : {161, -161}) {
      Fake f; Controller c(&f, true); ready(c);
      c.move(7, requested, 0);
      f.next.running = true; f.next.executed_pulses = observed; c.poll(1);
      assert(c.fault() == Error::PositionMismatch && !c.busy());
    }
  }
  {
    int32_t value = 42;
    for (const char* text : {"", "-", "+", "0", "-0", " 1", "1 ", "1x", "1.5",
                             "2147483648", "-2147483648", "99999999999999999999"}) {
      assert(!parsePulses(text, strlen(text), value));
      assert(value == 42);
    }
    assert(!parsePulses(nullptr, 1, value));
    const char embedded[] = {'1', '\0', '2'};
    assert(!parsePulses(embedded, sizeof(embedded), value));
    assert(parsePulses("+160", 4, value) && value == 160);
    assert(parsePulses("-2147483647", 11, value) && value == -INT32_MAX);
    assert(parsePulses("2147483647", 10, value) && value == INT32_MAX);
  }
  puts("PASS: configuration, initialization rollback, motion lifecycle, faults, wraparound, parser");
}
