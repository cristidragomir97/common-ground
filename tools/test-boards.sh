#!/usr/bin/env bash
# Host tests use the exact driver sources bundled in each project.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/board-tests
common=(-std=c++17 -DARDUINO=10819 -Itests/arduino
        tests/arduino/serial.cpp)
ft=dist/boards/mod_feetech/lib/FTServo/src
dd=dist/boards/mod_ddsm/lib/ddsm_example
g++ "${common[@]}" -Idist/boards/mod_feetech/{include,src,lib/Bento/src} -DMOD_FEETECH -DMOTOR_COUNT=10 -I"$ft" "$ft"/{SCS,SCSerial,SMS_STS}.cpp -o build/board-tests/ft
g++ "${common[@]}" -Idist/boards/mod_ddsm/{include,src,lib/Bento/src} -DMOD_DDSM -DMOTOR_COUNT=4 -I"$dd" "$dd"/ddsm_ctrl.cpp -o build/board-tests/dd
build/board-tests/ft
build/board-tests/dd
echo "STS3215 and DDSM115 host serial tests passed"
