# Universal TMC2209 driver: implementation audit

Baseline: `aadd3cd`, branch `feature/tmc2209-fish-feeder`, 26 December 2026.
The working tree was clean. No existing changes were discarded.

## Initial state, before this task

| Requirement | Baseline state | Evidence |
| --- | --- | --- |
| UART address 0–3, real readback, IFCNT | Implemented | `tmotor_backend.cpp`; user confirmed address 3 |
| Current policy, SpreadCycle/StealthChop | Implemented with configurable Rsense | `tmotor_policy.h`, `tmotor-current-policy.md` |
| Asynchronous finite RMT ramp, abort/cleanup | Implemented and host-tested | `tmotor_backend.cpp`, `generic_stepper.cpp` |
| Consistent microstep units | Implemented | `tmotor-pulse-units-results.json` |
| GPIOs / optional generic feature | Partial: fixed LILYGO pins, old build flags | `tmotor_hardware.h`, custom PlatformIO environments |
| Adjustable persistent R_SENSE | Missing | Only a compile-time override existed |
| Persistent settings and reverse | Missing | Runtime settings were volatile |
| Native web configuration | Missing | Only console handlers existed |
| Job IDs / asynchronous Berry result | Missing | Internal constant job ID, no exposed result event |
| Safe explicit normal operation | Implemented | Enable required; EN off on completion, no automatic STEP output |
| OLED | Implemented; user now confirms display operation | Native uDisplay 17, SSD1306 64×32 |
| Universal status and telemetry | Partial | No persistence, reverse, connection or motion-result fields |

The earlier UART/current/OLED reports are historical. The current user report
confirms UART/register access, SpreadCycle selection and OLED operation; no new
motor behavior is claimed to have been physically tested by the agent.

## Architectural choices

Reuse the existing controller, actual UART register transactions, resource leases,
current formula and RMT implementation. The legacy `tmotor_*` filenames and C++
namespace are retained to avoid gratuitous churn; their runtime no longer contains
LILYGO GPIO constants. `USE_TMC2209` selects the backend. Five GPIO IDs are appended
to Tasmota's enum and names, never inserted among existing IDs; the selectable
list is conditional on the feature.

Persistence uses existing Tasmota Tfs helpers with a dedicated `/tmc2209.json`,
a temporary file, exact readback and rename. It does not change the global binary
Settings layout or share/replace another driver's configuration. A missing file
uses configured defaults; invalid storage blocks
normal enable. The decimal value is stored in ohms with six fractional digits.

Speed and Accel can also be saved while enabled and idle; other hardware changes require disable. Both web and console use the same
strict parser and complete configuration validation. The nominal current is
recomputed from the configured sense resistor; hardware registers are rewritten
and verified on the next explicit Enable, never by a configuration save.

Existing MQTT/Rules dispatch forwards terminal events to Berry. The RMT ISR only
sets its existing atomic completion flag. Runtime copies and dequeues a terminal
result before publishing it, preventing duplicate/reentrant delivery. Aborted
partial pulse counts remain unknown. No feeder, encoder, StallGuard, DIAG or
multi-motor feature is added.

## Review findings and regression scope

- UART peripheral ownership alone did not protect console pads on arbitrary
  boards. The backend now rejects all five motor roles if they overlap the
  actual Arduino UART0 RX/TX mapping; no console is detached by this driver.
- Rules/Berry callbacks are synchronous inside the deferred event dispatch.
  Shutdown/save hooks now inhibit reentrant Enable/configuration/diagnosis;
  interrupt pauses remain inhibited until FUNC_INTERRUPT_START, actual restart
  remains inhibited. FUNC_SAVE_BEFORE_RESTART also occurs for SaveData, so it
  does not permanently latch a restart state by itself.
- Changing microstep resolution with a nonzero relative counter invalidates
  that origin until an explicit StepperReset. Counts are never silently scaled.
- Current registers are derived from editable Rsense on the next explicit
  Enable. Configuration writes cannot energize the motor. The initial 200 mA
  software ceiling requires a separate explicit change before raising current.
- The default 0.12 ohm is a normal configurable hardware parameter.
  The status distinguishes nominal calculations from active register settings.
- No global Tasmota Settings binary layout, partition table, safeboot, OLED
  driver or existing GPIO enum order was changed.

The host suite executes eight binaries/runs with UBSan (plus a C11 include
check). It uses the actual upstream JSON parser and project backend/HTTP handler,
with SDK, UART frames, filesystem and HTTP transport replaced by controlled
fakes. Coverage includes write/short-write/rename failure, full parameter
round-trip, malformed settings, console/web validation, authentication/token,
current calculations at six sense values, alternative pins/address, console
conflicts, reverse DIR, pulse/ramp limits at all resolutions, cleanup faults,
exactly one local terminal dispatch, reentrant callbacks, stop and startup errors.

The Berry bridge was reviewed in `MqttPublishPrefixTopicRulesProcess_P`,
`XdrvRulesProcess` and `Tasmota.try_rule`/`exec_rules`. Host tests exercise
synchronous callback reentry at the dispatch boundary. They do not execute a
Berry VM, a real broker or a browser JavaScript engine. The web handler is
executed in tests; browser rendering/client validation remain a physical/UI test.

Final build sizes, source/artifact hashes and protected-file checks are recorded
in `tmc2209-results.json`. `tools/verify-tmc2209.py` reproduces the offline
artifact checks from locally retained build outputs and logs. Existing base
build naming and toolchain macro warnings are recorded, not silently counted
as failures or suppressed. Runtime free heap, pulse timing under interrupt load,
physical current, filesystem power-loss behavior and motor operation remain
unmeasured. No hardware access, flash, remote writes or publication occurred.

## Local implementation commit

`29214ab` — `feat: add universal TMC2209 configuration and asynchronous job events`

Changed implementation/test files:

```text
include/generic_stepper.h
include/tmc2209_pins.h
include/tmc2209_settings.h
include/tmc2209_tasmota.h
include/tmc2209_web.h
include/tmotor_backend.h
include/tmotor_motion.h
include/tmotor_policy.h
include/tmotor_runtime.h
platformio_tasmota_cenv.ini
tasmota/generic_stepper.cpp
tasmota/include/tasmota_template.h
tasmota/tasmota_xdrv_driver/xdrv_125_generic_stepper.ino
tasmota/tmotor_backend.cpp
tests/stepper/fakes/esp32-hal-uart.h
tests/stepper/fakes/esp_system.h
tests/stepper/fakes/sdk.h
tests/stepper/fakes/tasmota_web.h
tests/stepper/test_backend.cpp
tests/stepper/test_motion.cpp
tests/stepper/test_policy.cpp
tests/stepper/test_universal.cpp
tools/test-stepper.sh
```

The following documentation/evidence commit adds this report, `tmc2209.md`,
`tmc2209-results.json` and `tools/verify-tmc2209.py`, and updates README,
AI_DISCLOSURE, project/build status and historical motor/OLED reports with links
to the current configuration and migration instructions. Neither commit is pushed.

## Final validation results

| Check | Result | Scope |
| --- | --- | --- |
| Host suite | 8/8 PASS, UBSan; C11 header check PASS | SDK/UART/filesystem/HTTP simulation |
| LILYGO release | SUCCESS, 1664 compiled objects with empty cache | ESP32-PICO-D4, 4 MB, no PSRAM dependency |
| ESP32-C3 | SUCCESS | Generic profile, USE_TMC2209 without LILYGO/legacy feature flag |
| Feature off | SUCCESS | Link map has no backend, TMC webpage or Xdrv125 symbols |
| GPIO enum | PASS | Existing enum order unchanged |
| Factory / OTA image | PASS | Image headers/checksums/hash, app embedding, bootloader, OTA data, safeboot, partitions |
| Protected sources | Unchanged | Board, partition, safeboot, OLED and existing board settings |
| New physical tests | Not performed | No device access or flash |

LILYGO OTA image: **1,426,928 bytes**; linked flash sections: **1,426,354 bytes**.
Static RAM: **60,724 bytes**; app partition: **2,949,120 bytes**, remaining
**1,522,192 bytes** after the actual image. Runtime heap usage is not measured.
Factory image: **2,344,432 bytes**. RMT completion callback is in IRAM.
The six existing `__STDC_WANT_LIB_EXT1__` redefinition warnings remain; no new
driver compilation errors. The pre-existing `tmotor-base` environment-name
warning occurs in the successful feature-off build.

The new OTA image is at `build_output/firmware/tasmota32-tmotor-hwtest.bin`.
Its SHA-256 is:

```text
f2644f8021fc134545a446d33c459e33eeabad458b43e06720dca86d232ad3e4
```

## 2026-12-26: SettingsSave and persistent hold policy

Follow-up commits `34c1579` and `3507d4c` supersede the earlier always-disable
completion and save-hook abort policies. Normal SettingsSave calls are deferred
during motion; real restart/interrupt stops remain safe. HoldAfterMove is opt-in,
persisted and exposed in the console/web form, never enabling the motor at boot.
The maintainer reports successful physical motion on the prior firmware. New
save/hold changes are host-tested and release-built, not yet hardware-verified.
See [implementation and hardware test procedure](tmc2209-save-hold.md) and
[artifact/test evidence](tmc2209-save-hold-results.json).

## 2026-12-26: long-motion streaming and high-frequency development targets

Source commit `8fefbe5` replaces whole-job arrays with a bounded run ring/custom
RMT encoder and same-core planner task. PCNT counts STEP GPIO edges; starvation,
refill deadline violation and count mismatch invalidate completion. Pulse timing
is now 8 MHz/1 us HIGH; transaction limits follow the signed PCNT accumulator.
Position/time arithmetic is 64 bit, status includes an exact decimal position
string, and MicroPlyer is configurable and persistent with schema migration.
Nine UBSan host runs and the ESP32 release build passed. 100/200 kHz have not been
physically measured. [Architecture, limitations and test plan](tmc2209-streaming.md),
[build and artifact evidence](tmc2209-streaming-results.json).
