# AI-assisted development disclosure

Status: 2026-12-24. This is an unofficial fork of Tasmota for LILYGO T-Motor
and a planned 20-chamber aquarium fish feeder.

## Tools and work performed

OpenAI ChatGPT and Codex have assisted with reading the project instructions,
reviewing upstream source code and manufacturer documentation, proposing the
architecture, setting up the local Git repository, and writing project
documentation, preparing isolated PlatformIO build environments, selecting
compile-time features, and analyzing build results. Repository checks use Git,
file hashes, source comparisons, and generated preprocessor definitions.
A compile/link-only probe for TMCStepper and FastAccelStepper has been added,
with pinned dependencies and source-based resource analysis. The probe has no
runtime entry through Tasmota. No operational motor driver or feeder logic exists.

AI assistance now also includes a portable generic stepper controller, a backend
interface, locked Tasmota diagnostic handlers, and host tests with injected faults.
The dedicated hardware-test environment now includes a real ESP-IDF UART/RMT
backend and TMCStepper register writes, with motion permanently locked. AI work
also includes current quantization/range checks, direct UART response validation,
a shared UART ownership extension to TasmotaSerial, and SDK fault-injection tests.
No physical diagnostic or motor test has been executed.

## Verification limits

- The Tasmota v16.1.0 tag was resolved against the official Git remote and checked
  against the downloaded commit. This is not a claim of signature verification.
- Original project instructions and editor recommendations were preserved and
  checked with SHA-256 hashes.
- Original Tasmota device drivers, core, upstream build files, license and author
  notices are unchanged. The TasmotaSerial helper library now has a documented
  UART ownership/exhaustion fix (`docs/uart-leases.md`); it is no longer an
  unchanged upstream dependency. Project-owned override files select the base-build
  features; a central header records the provisional 0.12-ohm sense resistance.
- Base firmware compilation has been performed; exact release/debug results
  and limitations are recorded in `docs/build.md`. Controller and command-handler
  host tests use fake hardware and UndefinedBehaviorSanitizer; they do not test
  actual motor behavior, Tasmota networking or the future feeder. See
  `docs/stepper-adapter.md` and `docs/tmotor-hardware-backend.md`. The latter tests
  actual backend code with SDK substitutes; they cannot establish electrical
  behavior. No flashing or hardware tests have been performed.
- The isolated compatibility build links the retained API probe successfully;
  evidence and resource-allocation limitations are in `docs/stepper-compatibility.md`.
  Compilation is not a test of motion, UART communication or runtime coexistence.
- Board revision, electrical details, mechanical tolerances, and actual motor
  behavior still require verification. The manufacturer schematic has been
  inspected, but the delivered board has not been verified.
- AI-produced analysis can contain errors. No completed independent human review
  is claimed.

## Responsibility and upstream attribution

OLED follow-up: the user confirmed I2C bus 1 at 0x3C with SCL21/SDA22.
AI-assisted work added a ROM descriptor for native Tasmota uDisplay, based on
the manufacturer's SSD1306 64x32_1F selection, and a console-test procedure.
This does not establish visible rendering on hardware. TMC2209 source and
HardwareLocked were not changed. See `docs/tmotor-oled.md`.

The user subsequently reported successful UART/register checks at address 3.
AI-assisted datasheet review retained the StealthChop IRUN-range check and added
an explicitly selected, disabled SpreadCycle diagnostic configuration with
SPREAD-pin verification. Current values and HardwareLocked are unchanged.
New mode tests are simulated; no physical current regulation or motion is claimed.
See `docs/tmotor-current-policy.md`.

Subsequent user testing confirmed boot, Wi-Fi and the web interface on the board,
but the first IOIN diagnostic failed. AI-assisted investigation added transport
and identity failure details with simulated tests, while retaining HardwareLocked.
See `docs/tmotor-uart-investigation.md` for the distinction between user-reported
hardware observations and local build/test evidence. The agent did not flash or
access hardware; the physical UART failure cause is not yet established.

On 2026-12-25, AI-assisted preflight review found an EN GPIO readback defect:
ESP-IDF requires the input buffer enabled to read an output pad. The local fix
and a more accurate SDK fake passed the five host suites and the hardwaretest
release build. Offline factory-image checks and a disconnected-motor diagnostic
procedure are recorded in `docs/commissioning.md` and `docs/tmotor-preflight-results.json`.
HardwareLocked remains active. No device access, flashing or physical verification
was performed by the agent; the reported ESP32-PICO-D4/4 MB detection is user supplied.

The project maintainer remains responsible for review, testing, hardware safety,
and release decisions. AI assistance does not replace these activities.
This disclosure applies to this fork's custom work and does not make claims about
the origin of upstream Tasmota code. Upstream license, copyright and author
notices remain applicable and unchanged.

Before publishing a release or submitting a pull request, recheck the then-current
upstream contribution rules, license and PR template, and disclose AI assistance
in the contribution description. No PR or release has been created by this setup.

On 2026-12-25, the maintainer explicitly requested replacing the permanent motion
lock with console-operated motion. AI assistance implemented and tested the
motion settings/runtime, full-step conversion, finite asynchronous RMT ramp,
explicit enable/disable, abort/recovery and documentation. The generic controller
and diagnostic path remain separate from any feeder application. Earlier lock
statements above describe historical builds. New motion is only host-simulated
and compiled; the agent has not accessed/flashed hardware or pushed changes.
See `docs/tmotor-motion.md` and `docs/tmotor-motion-results.json` for limits and
the distinction from the maintainer's earlier UART/SpreadCycle hardware tests.

On 2026-12-26, the maintainer corrected the command units: StepperMove now sends
microsteps (STEP pulses) directly, and Position counts those pulses. Speed and
acceleration retain their existing full-step units. AI assistance updated the
implementation, regression tests, instructions and OTA build; no hardware access,
flashing or push was performed. See `docs/tmotor-microsteps-results.json`.

The subsequent 2026-12-26 correction also changes StepperSpeed and StepperAccel
to microsteps/s and microsteps/s^2, without resolution multiplication. Numeric
defaults remain 100/200; pulse-rate ceilings remain 10000/1000000. Regression
tests compare identical pulse timing across all nine resolutions. No jerk,
additional motion commands or feeder logic were introduced. Evidence is in
`docs/tmotor-pulse-units-results.json`; earlier unit statements are historical.

On 2026-12-26, the universal driver task added optional USE_TMC2209, native
GPIO roles, persistent decimal Rsense/current ceiling/reverse settings, native
web configuration, and asynchronous job events through existing MQTT/Rules/Berry.
AI-assisted changes include shared validation, simulated SDK/HTTP/persistence
tests, documentation and local builds. Previous electrical and OLED observations
are user-reported; new features have not been physically tested. See
`docs/tmc2209.md` and `docs/tmc2209-results.json`. No hardware access, flashing,
remote repository writes or publication were performed.

AI-assisted follow-up reproduced the silent idle disable after settings-save
hooks, preserved idle enable across those hooks while retaining motion/interrupt/
restart stops, and added state/reason reporting and regression tests. No device
access or flashing; see `docs/tmc2209-enable-fix.md`.

The 2026-12-26 SettingsSave/HoldAfterMove follow-up defers normal settings saves
while moving and adds persistent console/web hold policy with fault-safe disable.
AI assistance covered implementation, simulated regression tests, local builds
and documentation. The maintainer reports successful physical UART, RMT STEP/DIR,
ramp and asynchronous motion tests on the prior firmware with a 17HE19-2004S;
no pulse timing correction was needed. The new save/hold behavior and physical
hold-current transition have not yet been tested on hardware. No agent hardware
access, flashing, push or publication. See `docs/tmc2209-save-hold.md`.

The subsequent high-frequency/long-motion task replaces whole-job RMT arrays
with a bounded planner/encoder stream and adds independent PCNT edge counting,
refill deadline checks, per-job 64-bit timing, exact position strings and
persistent MicroPlyer control. AI-assisted validation includes simulated SDK
faults, million-pulse host cases, resource cleanup and ELF IRAM inspection.
100/200 kHz are development targets, not measured hardware performance. No
agent hardware tests, flashing, remote writes or publication were performed.
See `docs/tmc2209-streaming.md` for limits and the separate hardware test plan.

The maintainer subsequently reported a real StreamUnderrun at 1600 pulses,
10000 pulses/s and 50000 pulses/s^2. AI-assisted follow-up removes redundant
planner searches/calculations, prioritizes bounded producer batches and adds
latched stream diagnostics plus targeted regressions. The old coarse error
cannot establish the exact hardware failure path; CPU starvation remains a
plausible explanation pending the instrumented board retest. No autonomous
hardware tests, flashing or push were performed.

## StepperSpeed-DoubleException (2026-12-26)

KI-gestützte Analyse zuerst anhand der zum gemeldeten Build passenden, archivierten
ELF und addr2line/Disassembly. Belegte Stackregression: Xdrv125 reserviert den
Telemetriepuffer auch für Konsolenbefehle. Minimaler Fix durch separaten noinline-
Telemetriehelfer; keine Änderung am Streaming. Regressionen für 4000 Setteraufrufe
im deaktivierten Zustand und gelinktes Xtensa-Stackbudget. Ein kausaler Nachweis
für die konkrete Hardware-DoubleException bleibt mangels vollständigem Panicdump
und manuellem Retest offen. Keine Hardwarezugriffe, kein Flashen, kein Push.

## Aktivierter Stillstand und Konfigurationsantworten (27.12.2026)

KI-gestützte Implementierung von persistenten Speed-/Accel-Änderungen im
aktivierten Stillstand mit Transaktionsschutz gegen reentrante Bewegungsstarts.
Befehlsspezifische Wertantworten, explizite Diagnose statt automatischer
Stepper-Telemetrie und normale Rsense-Konfiguration. Bewegungsereignisse und
Berry-Dateien unverändert. Host-/Buildnachweise sind lokal dokumentiert; keine
Hardwaretests, kein Flashen und kein Push durch den Agenten.
