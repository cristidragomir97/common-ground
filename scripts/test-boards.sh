#!/usr/bin/env bash
# Host tests use the exact driver sources downloaded by PlatformIO.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/board-tests
common=(-std=c++17 -DARDUINO=10819 -Iboards/tests -Iboards/src -Iinclude -Igenerated
        -Ithird_party/libcanard -Ithird_party/o1heap boards/tests/serial.cpp)
ft=boards/.pio/libdeps/mod_feetech/FTServo/src
dd=boards/.pio/libdeps/mod_ddsm/ddsm_example
g++ "${common[@]}" -DMOD_FEETECH -DMOTOR_COUNT=10 -I"$ft" "$ft"/{SCS,SCSerial,SMS_STS}.cpp -o build/board-tests/ft
g++ "${common[@]}" -DMOD_DDSM -DMOTOR_COUNT=4 -I"$dd" "$dd"/ddsm_ctrl.cpp -o build/board-tests/dd
build/board-tests/ft
build/board-tests/dd
echo "STS3215 and DDSM115 host serial tests passed"
