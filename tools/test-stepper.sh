#!/bin/sh
# Portable controller tests; no PlatformIO, GPIO access or firmware upload.
set -eu
project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stepper_test_dir=$(mktemp -d)
trap 'rm -rf "$stepper_test_dir"' EXIT HUP INT TERM
cd "$project_root"
# This override header is also force-included by Berry's C translation units.
printf '#include "tmotor_hardware.h"\n' | "${CC:-cc}" -x c -std=c11 -Werror -Iinclude -fsyntax-only -
for test in controller commands policy uart_registry; do
  "${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
    -g -fsanitize=undefined -fno-sanitize-recover=all \
    -DSTEPPER_HOST_TEST -Iinclude tasmota/generic_stepper.cpp \
    "tests/stepper/test_${test}.cpp" -o "$stepper_test_dir/$test"
  "$stepper_test_dir/$test"
done
for tmotor_chopper in 0 1; do
  "${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
    -g -fsanitize=undefined -fno-sanitize-recover=all \
    -DSTEPPER_HOST_TEST -DTMOTOR_TEST_SPREADCYCLE="$tmotor_chopper" -Itests/stepper/fakes -Iinclude tasmota/generic_stepper.cpp \
    tests/stepper/test_backend.cpp -o "$stepper_test_dir/backend"
  "$stepper_test_dir/backend"
done

"${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
  -g -fsanitize=undefined -fno-sanitize-recover=all \
  -DSTEPPER_HOST_TEST -Itests/stepper/fakes -Iinclude tasmota/generic_stepper.cpp \
  tests/stepper/test_motion.cpp -o "$stepper_test_dir/motion"
"$stepper_test_dir/motion"
