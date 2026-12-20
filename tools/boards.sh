#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd -P)"
cd "$root"
export PATH="$PATH:$HOME/.platformio/penv/bin"
command -v pio >/dev/null || { echo "Install PlatformIO Core first" >&2; exit 1; }
case "${1:-all}" in
    all|mod_imu|mod_feetech|mod_ddsm) ;;
    *) echo "Usage: $0 [mod_imu|mod_feetech|mod_ddsm]" >&2; exit 2 ;;
esac
./tools/package-arduino.sh --boards
if [[ ${1:-all} != all ]]; then
    exec pio run -d "dist/boards/$1" -j 4
fi
pio run -d dist/boards/mod_imu -j 4
pio run -d dist/boards/mod_feetech -j 4 -e mod_feetech -e mod_feetech_6
pio run -d dist/boards/mod_ddsm -j 4
./tools/test-boards.sh
python3 benchmarks/board_size.py
