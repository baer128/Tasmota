# Build and installation

## Environment

Use Git, Python with `venv`, a C/C++ compiler for host tests and network access
for initial dependency installation. [requirements-build.txt](../requirements-build.txt)
pins PlatformIO Core 6.2.0. Python 3.14 was used on the development machine.
From the repository root:

```sh
python3 -m venv "$HOME/.local/share/tasmota-build-venv"
"$HOME/.local/share/tasmota-build-venv/bin/pip" install -r requirements-build.txt
./tools/build-tmotor.sh -e tasmota32-tmc2209
```

The [build wrapper](../tools/build-tmotor.sh) uses
`~/.local/share/tasmota-platformio` for PlatformIO packages and tools.
Override paths with `TMOTOR_BUILD_VENV` and `TMOTOR_PIO_CORE_DIR` if needed.
It does not change editor settings. Use these commands in the terminal;
editor build buttons may not inherit the isolated paths.
Always specify `-e tasmota32-tmc2209`: the repository's default environment
is not the motor-driver target.

## Target and output

[platformio_tasmota_cenv.ini](../platformio_tasmota_cenv.ini) defines the target;
[user_config_override.h](../tasmota/user_config_override.h) selects features.
The image label is `TMC2209`; its version comes from the unchanged
[tasmota_version.h](../tasmota/include/tasmota_version.h).

| Output | Purpose |
| --- | --- |
| `build_output/firmware/tasmota32-tmc2209.bin` | OTA application image |
| `build_output/firmware/tasmota32-tmc2209.factory.bin` | Combined image for serial installation at offset 0x0 |
| `.pio/build/tasmota32-tmc2209/firmware.elf` | Matching symbols for crash analysis and stack checks |

The provided ESP32 target includes Wi-Fi, web server, MQTT, OTA, Rules, timers,
Berry, filesystem, I²C and uDisplay. Custom targets need `USE_TMC2209`,
`USE_UFILESYS` and TMCStepper, pinned here to commit
`c425c40f0adfa24c1c21ce7d6428bcffc2c921ae`. `USE_WEBSERVER` enables the native
configuration page. Berry is optional for console operation.

`tasmota32c3-tmc2209` is a compile-compatibility target, not a LILYGO image or
validation of PCNT streaming on ESP32-C3. Run builds sequentially because Tasmota
produces shared generated Berry files. Retain the ELF matching each installed image.

## Flash layout and installation

The supplied LILYGO target uses board `esp32`, 4 MiB flash, DIO/40 MHz flash,
160 MHz CPU and no PSRAM assumption. Its unchanged
[partition table](../partitions/esp32_partition_app2880k_fs320k.csv) is:

| Region | Offset | Size |
| --- | --- | --- |
| NVS | 0x9000 | 20 KiB |
| OTA metadata | 0xE000 | 8 KiB |
| Safeboot | 0x10000 | 832 KiB |
| Application | 0xE0000 | 2880 KiB |
| Filesystem | 0x3B0000 | 320 KiB |

1. Verify chip and flash layout. Back up the original firmware, Tasmota settings
   and `/tmc2209.json` separately; the normal settings backup excludes this file.
   Disconnect motor power before updating.
2. For a compatible existing Tasmota installation, upload `tasmota32-tmc2209.bin`
   through **Firmware Upgrade**. Do not upload `.factory.bin` through OTA.
3. For initial serial installation, use the combined factory image and the
   [official installation guide](https://tasmota.github.io/docs/Getting-Started/).
4. After reboot, verify [GPIO assignments](hardware.md#gpio-assignments) and
   stored settings before restoring motor power.

OTA uses Safeboot, not two equal application slots. The configured OTA URL is
empty; this project does not configure a public update channel. Failed OTA may
require serial recovery. The upstream factory-image script downloads Safeboot
from a changing endpoint: reproducible releases must also pin and verify that
component, or build it separately from source.

## Tests and evidence

```sh
./tools/test-stepper.sh
python3 tools/check-tmotor-dispatch-stack.py .pio/build/tasmota32-tmc2209/firmware.elf "$HOME/.local/share/tasmota-platformio/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp-elf-objdump"
```

The host runner covers controller states, commands, persistence, UART ownership
and simulated SDK/streaming faults with UBSan. These are software tests, not
physical motor tests. The retained [build manifest](tmc2209-rename-results.json)
records ten successful test runs, a release build, image/stack checks and artifact
hashes for that build. A known build warning is repeated definition of
`__STDC_WANT_LIB_EXT1__` during JPEGDEC assembler compilation.

The [verification baseline](tmotor-pulse-units-results.json) remains an input to
[verify-tmc2209.py](../tools/verify-tmc2209.py); do not remove or rewrite it as a
current test report. That tool can regenerate `docs/tmc2209-results.json` as output.
Use the host runner above for current tests. Neither static RAM figures nor
simulation establish runtime memory margins or [hardware coverage](hardware.md#test-coverage-and-limitations).

## Implementation map

The [portable controller](../include/generic_stepper.h) separates state handling
from the [hardware backend](../tasmota/tmotor_backend.cpp).
The [Tasmota adapter](../include/tmc2209_tasmota.h) and
[command handlers](../tasmota/tasmota_xdrv_driver/xdrv_125_generic_stepper.ino)
provide persistence, GPIO roles and events without application logic.

Preserve these invariants when changing the driver:

- Claim UART ownership through `TasmotaSerial::claimExternalUart()`, never UART0.
  Delete only the backend's own IDF driver before releasing the reservation;
  failed cleanup must remain visible and must not release another owner's port.
- Keep ramp planning outside the bounded RMT encoder callback. Verify IRAM
  placement in the linked ELF and retain PCNT, timing and underrun checks.
- Keep status formatting in its separate `noinline` function. The stack check
  limits the command dispatcher frame to 256 bytes.
- Preserve the configuration transaction guard across validation, storage and
  commit. It protects owner-context reentrancy, not arbitrary multithreaded access.

See the [experimental status and safety notice](../README.md#experimental-status-and-safety).
