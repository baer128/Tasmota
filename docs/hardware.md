# Hardware and commissioning

The driver uses configurable Tasmota GPIO roles. LILYGO T-Motor is the developer's
test platform, not a requirement. Other boards need a compatible ESP32 target,
free UART/RMT/PCNT resources, suitable pins and separate electrical validation.
No claim is made that every TMC2209 module or ESP32 variant works.

## GPIO assignments

The developer's LILYGO T-Motor uses ESP32-PICO-D4 with 4 MB flash. In
**Configuration → Configure Module**, assign each motor role exactly once:

| Role | GPIO | Notes |
| --- | ---: | --- |
| TMC2209 STEP | 23 | RMT output and PCNT edge counting |
| TMC2209 DIR | 18 | Direction |
| TMC2209 EN | 2 | Active LOW; ESP32 strapping pin |
| TMC2209 RX | 26 | ESP32 receive |
| TMC2209 TX | 27 | ESP32 transmit |
| I²C SCL | 21 | Bus 1, developer-confirmed |
| I²C SDA | 22 | Bus 1, developer-confirmed |
| B1 / B2 / B3 | 36 / 34 / 35 | Input-only; require external pull-ups |
| MT6816 CS / SCK / MISO / MOSI | 15 / 14 / 12 / 13 | Reserved hardware information; encoder not integrated |
| External STEP / DIR / EN | 25 / 32 / 33 | Separate optocoupler connection, not the internal TMC2209 signals |

Do not leave the five motor roles unassigned. STEP, DIR, EN and TX must be
output-capable. Roles must not conflict with console, flash, PSRAM or other board
functions. Valid ESP32 pin numbers alone do not establish that board connections
are free. Changing pins already owned by the driver requires a restart.
Buttons, OLED and encoder are not automatically linked to motion.

## Electrical requirements

Check motor, supply voltage, current limit, cooling and load for the actual board.
The developer tested a 17HE19-2004S motor (1.8°) with a 12 V supply; this is not a
universal rating. Disconnect motor power before rewiring, updating or changing
GPIO configuration. Never connect/disconnect a powered motor. Keep the mechanism
clear and provide a readily accessible power disconnect.

With valid pins, firmware drives EN HIGH during GPIO setup. It cannot guarantee
EN during boot ROM, reset, download mode, MCU power loss or a crash. GPIO2 is a
strapping pin: verify its electrical behavior and do not add an unverified pull-up.
Missing pin configuration also prevents any software guarantee of a safe EN level.

## UART and current configuration

UART runs at 115200 baud, 8N1. The backend reserves a free UART2 or falls back to
UART1, never UART0 or its console pins. It checks shared ownership and existing
IDF drivers rather than taking over an occupied port.

The address is `MS1 + 2 × MS2`, using electrical logic levels. In the reviewed
LILYGO schematic, pull-ups and switches to ground make both switches OFF correspond
to address 3. The developer confirmed communication at address 3. Do not assume
ON/OFF semantics for other revisions; check the circuit or measure levels safely.
There is no automatic address scan. UART microstep selection (`mstep_reg_select=1`)
overrides the DIP microstep preset, not the address pins.

The documented board uses two 120 mΩ / 1 W / 2012 sense resistors and a 1 kΩ R9
in the UART path. Set `StepperRsense` for the installed resistance. The default
0.12 Ω, 200 mA run and 85 mA hold configuration uses SpreadCycle; see the
[current calculation and limits](tmc2209.md#current-calculation).

## Optional OLED

The LILYGO profile includes a ROM descriptor for SSD1306, 64 × 32 pixels,
uDisplay **model 17**. The developer reported address 0x3C on bus 1 with
SCL21/SDA22. Use these confirmed assignments rather than generic ESP32 defaults.

1. Configure I²C as above. Set an otherwise unused GPIO entry, such as GPIO5, to
   **Option A3**. This is a virtual marker, not a wired function; do not replace
   any needed role or motor pin.
2. Save and restart with motor power disconnected. `DisplayModel 17` alone does
   not initialize the ROM descriptor.
3. Existing `/display.ini`, script or Rule3 descriptors take precedence. Back up
   and inspect them instead of deleting them indiscriminately.
4. Query `DisplayModel`, `DisplayWidth`, `DisplayHeight`: expect 17, 64 and 32.

Run individually to show two lines:

```text
DisplayMode 0
DisplayRotate 0
DisplayDimmer 50
DisplayText [z][O][f0][s1][C1][B0][x0][y0]T-Motor[x0][y12]Test[d]
```

`DisplayText [z][d]` clears, `[o]` switches off and `[O]` switches on.
A successful I²C scan alone does not prove visible rendering.

## Safe commissioning

These are manual checks, not automatic startup actions. Inspect each command
response; do not queue an unchecked sequence of enable/move commands.

1. Back up configuration, disconnect motor power, verify pins and restart.
   Check EN behavior electrically during boot/reset. Leave the motor disconnected
   for the initial UART diagnostic.
2. Check `StepperStatus`: disabled and idle. Configure the actual address,
   resistance and appropriate current limits while disabled. For the documented
   board configuration: address 3, Rsense 0.12, SpreadCycle, current limit/run
   current 200 mA, hold 85 mA and microsteps 16. Existing settings may require
   changes in a different order to satisfy combined validation.
3. After checking supply, wiring and EN, run
   `StepperHardwareTest 3 CONFIRM_POWER_WIRING_EN`. Expected: `Error:None`,
   `Communication`, `RegistersVerified`, `CurrentWriteAck`, `RmtAllocated` and
   `Cleanup` true, `ReadResult:ValidReply`. This diagnostic keeps EN HIGH/TOFF=0
   and does not generate motion. Its `HardwareLocked:true` describes the
   diagnostic mode, not a permanent motion lock. Resolve errors before enabling.
4. Power off before connecting the motor. For continuous holding between jobs,
   set `StepperHoldAfterMove 1` while disabled. Restore power and explicitly run
   `StepperEnable 1`, which can energize the motor.
5. While enabled and idle, set `StepperSpeed 160` and `StepperAccel 800`.
   Check status, run `StepperMove 160`, and wait for its matching Completed.
   Then try 1600/8000 without disabling, if mechanically appropriate. These are
   commissioning examples, not load or speed ratings.
6. Separately test Busy rejection, Stop, explicit disable and `SaveData 1`.
   Normal saves must not abort motion; stop/fault must disable. Following an
   abort, inspect the mechanism before explicitly resetting the relative position.
7. Check persistence after restart: settings remain, motor stays disabled.
   Measure current and temperature and verify web responsiveness under load.

## Test coverage and limitations

| Evidence | Scope |
| --- | --- |
| Implemented in source | UART/register checks, asynchronous RMT motion, PCNT counting, configuration, persistence and events |
| Automated software tests | Host simulations with UBSan, build/image checks and static stack checks; see the [build guide](build.md#tests-and-evidence) |
| Developer-reported hardware tests | LILYGO boot/Wi-Fi/web, UART address 3, register checks, holding torque, STEP/DIR motion with ramps and asynchronous completion, OLED operation |
| Not established | Independent hardware verification, other boards/platforms, a validated maximum pulse rate, complete fault/load/thermal qualification |

Hardware observations apply to the firmware versions actually tested by the
developer. Current streaming, stack and enabled-idle configuration changes still
need hardware regression coverage; successful simulation/builds do not establish
that every current path is verified. `HardwareValidatedMaxSpeed:0` reflects the
absence of a measured maximum, despite the 200000 pulses/s software ceiling.

PCNT counts GPIO edges, not rotor position. Encoder feedback, homing,
DIAG/StallGuard, jerk and multiple motors are not implemented. Flash accesses
outside deferred normal settings saves remain possible; complete cache/interrupt
safety and long-duration operation under load are not established. Boot/reset EN,
electrical current behavior, fault recovery, power-loss persistence and OTA
recovery require application-specific testing.

See the [experimental status and safety notice](../README.md#experimental-status-and-safety).
