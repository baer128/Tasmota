#!/bin/sh
# Portable controller tests; no PlatformIO, GPIO access or firmware upload.
set -eu
project_root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
stepper_test_dir=$(mktemp -d)
trap 'rm -rf "$stepper_test_dir"' EXIT HUP INT TERM
cd "$project_root"
for test in controller commands policy uart_registry; do
  "${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
    -g -fsanitize=undefined -fno-sanitize-recover=all \
    -DSTEPPER_HOST_TEST -Iinclude tasmota/generic_stepper.cpp \
    "tests/stepper/test_${test}.cpp" -o "$stepper_test_dir/$test"
  "$stepper_test_dir/$test"
done
"${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
  -g -fsanitize=undefined -fno-sanitize-recover=all \
  -DSTEPPER_HOST_TEST -Itests/stepper/fakes -Iinclude tasmota/generic_stepper.cpp \
  tests/stepper/test_backend.cpp -o "$stepper_test_dir/backend"
"$stepper_test_dir/backend"
