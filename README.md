# Tasmota TMC2209

A universal, native TMC2209 stepper motor driver for Tasmota on ESP32.
**Experimental — under development.** This is an independent fork of
[official Tasmota](https://github.com/arendst/Tasmota).

The driver was developed and tested using a LILYGO T-Motor board. The developer
uses it in an aquarium fish feeder controlled by a separate Berry application.
The motor driver itself is application-independent.

## Features

- UART configuration of run current, hold current, microsteps and chopper mode.
- Asynchronous STEP/DIR motion with acceleration ramps using ESP32 RMT.
- Console commands, persistent settings and a native web configuration page.
- Move IDs and completion events for Tasmota Rules, MQTT and Berry.
- Explicit motor enable, fault shutdown and relative position tracking.

## Hardware compatibility

The development platform is a LILYGO T-Motor with ESP32-PICO-D4 and 4 MB flash.
The driver uses configurable GPIO roles and is not restricted to this board.
Other hardware requires compatible UART, RMT and PCNT resources, suitable pins
and electrical validation. Not all ESP32 variants or TMC2209 boards are verified.
See [hardware requirements and test coverage](docs/hardware.md).

## Build and installation

Set up the isolated PlatformIO environment in the [build guide](docs/build.md), then:

```sh
./tools/test-stepper.sh
./tools/build-tmotor.sh -e tasmota32-tmc2209
```

OTA firmware: `build_output/firmware/tasmota32-tmc2209.bin`.
The `.factory.bin` image is for initial serial installation, not OTA.
Back up device settings and `/tmc2209.json` separately before updating.

## Basic commands

After checking wiring, supply, GPIO assignments and current settings, start with
the motor disabled. Run commands individually and check each response:

```text
StepperSpeed 160
StepperAccel 800
StepperEnable 1
StepperMove 160
StepperStatus
```

Move distance is in STEP pulses, speed in pulses/s and acceleration in pulses/s².
Wait for the matching `Completed` event before starting another move.
`StepperStop` aborts immediately. See the [command reference](docs/tmc2209.md)
for holding, recovery and current limits.

## Documentation

- [Commands, configuration, status and events](docs/tmc2209.md)
- [Build, tests and installation](docs/build.md)
- [Hardware, GPIOs and safe commissioning](docs/hardware.md)
- [Official Tasmota documentation](https://tasmota.github.io/docs/)

## Experimental status and safety

**DEVELOPMENT VERSION — NOT APPROVED FOR PRODUCTION USE**

This firmware and its TMC2209 driver are under development and evaluation.
They have not been fully tested or approved for safety-critical applications.

The software is provided without warranty to the extent permitted by law.
Liability for damage, data loss, malfunctions or consequential losses is excluded
to the extent permitted by law. Mandatory statutory liabilities remain unaffected.
Use is at your own risk. This notice supplements, and does not replace, the
existing license terms.

`StepperEnable 1` can energize the motor. No automatic enable occurs at startup,
but software cannot guarantee a safe EN level during reset, boot or loss of MCU
power. Check the electrical design, particularly GPIO2 on the LILYGO board.
Disconnect motor power before rewiring or updating. Never connect or disconnect
a motor while powered. For mains-connected equipment, use qualified personnel
and never work on or serial-flash a circuit connected to mains power.

## License, credits and AI disclosure

This program is licensed under GPL-3.0-only

See [LICENSE.txt](LICENSE.txt). Tasmota is by Theo Arends and its contributors;
the [upstream acknowledgements](docs/credits.md) and third-party copyright and
license notices are preserved. See [AI_DISCLOSURE.md](AI_DISCLOSURE.md) for a
factual disclosure of AI assistance in this fork.
