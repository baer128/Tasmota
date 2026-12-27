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
# Compile the unchanged upstream JSON parser with its GNU dialect; keep strict
# warnings on project-owned code, and UBSan on both.
"${CXX:-g++}" -std=gnu++11 -g -fsanitize=undefined -fno-sanitize-recover=all \
  -Itests/stepper/fakes -Iinclude -Ilib/default/jsmn-shadinger-1.0/src \
  -c lib/default/jsmn-shadinger-1.0/src/JsonParser.cpp -o "$stepper_test_dir/json.o"
"${CXX:-g++}" -std=gnu++11 -g -fsanitize=undefined -fno-sanitize-recover=all \
  -Itests/stepper/fakes -Iinclude -Ilib/default/jsmn-shadinger-1.0/src \
  -c lib/default/jsmn-shadinger-1.0/src/jsmn.cpp -o "$stepper_test_dir/jsmn.o"
for tmotor_chopper in 0 1; do
  "${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
    -g -fsanitize=undefined -fno-sanitize-recover=all \
    -DSTEPPER_HOST_TEST -DTMOTOR_TEST_SPREADCYCLE="$tmotor_chopper" -Itests/stepper/fakes -Iinclude -Ilib/default/jsmn-shadinger-1.0/src tasmota/generic_stepper.cpp "$stepper_test_dir/json.o" "$stepper_test_dir/jsmn.o" \
    tests/stepper/test_backend.cpp -o "$stepper_test_dir/backend"
  "$stepper_test_dir/backend"
done

"${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
  -g -fsanitize=undefined -fno-sanitize-recover=all \
  -DSTEPPER_HOST_TEST -Itests/stepper/fakes -Iinclude -Ilib/default/jsmn-shadinger-1.0/src tasmota/generic_stepper.cpp "$stepper_test_dir/json.o" "$stepper_test_dir/jsmn.o" \
  tests/stepper/test_motion.cpp -o "$stepper_test_dir/motion"
"$stepper_test_dir/motion"

"${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
  -g -fsanitize=undefined -fno-sanitize-recover=all \
  -DSTEPPER_HOST_TEST -DTMOTOR_TEST_SPREADCYCLE=1 -Itests/stepper/fakes -Iinclude -Ilib/default/jsmn-shadinger-1.0/src \
  tasmota/generic_stepper.cpp "$stepper_test_dir/json.o" "$stepper_test_dir/jsmn.o" \
  tests/stepper/test_universal.cpp -o "$stepper_test_dir/universal"
"$stepper_test_dir/universal"

"${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
  -g -fsanitize=undefined -fno-sanitize-recover=all \
  -DSTEPPER_HOST_TEST -DTMOTOR_TEST_SPREADCYCLE=1 -Itests/stepper/fakes -Iinclude -Ilib/default/jsmn-shadinger-1.0/src \
  tasmota/generic_stepper.cpp "$stepper_test_dir/json.o" "$stepper_test_dir/jsmn.o" \
  tests/stepper/test_streaming.cpp -o "$stepper_test_dir/streaming"
"$stepper_test_dir/streaming"

"${CXX:-g++}" -std=c++11 -Wall -Wextra -Werror -pedantic \
  -g -fsanitize=undefined -fno-sanitize-recover=all \
  -DSTEPPER_HOST_TEST -DTMOTOR_TEST_SPREADCYCLE=1 -Itests/stepper/fakes -Iinclude -Ilib/default/jsmn-shadinger-1.0/src \
  tasmota/generic_stepper.cpp "$stepper_test_dir/json.o" "$stepper_test_dir/jsmn.o" \
  tests/stepper/test_idle_config.cpp -o "$stepper_test_dir/idle_config"
"$stepper_test_dir/idle_config"
