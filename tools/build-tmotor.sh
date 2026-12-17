#!/bin/sh
# Keep Python packages and PlatformIO tools separate from the editor installation.
set -eu
project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tmotor_venv="${TMOTOR_BUILD_VENV:-$HOME/.local/share/tasmota-build-venv}"
export PLATFORMIO_CORE_DIR="${TMOTOR_PIO_CORE_DIR:-$HOME/.local/share/tasmota-platformio}"
if [ ! -x "$tmotor_venv/bin/pio" ]; then
    printf '%s\n' "Build environment missing. Follow docs/build.md." >&2
    exit 1
fi
cd "$project_root"
exec "$tmotor_venv/bin/pio" run "$@"
