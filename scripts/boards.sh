#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
cd "$root"
export PATH="$PATH:$HOME/.platformio/penv/bin"
command -v pio >/dev/null || { echo "Install PlatformIO Core first" >&2; exit 1; }
source scripts/regulated.sh
./scripts/generate.sh --regulated-root "$dir"
pio run -d boards -j 4 -e mod_imu -e mod_feetech -e mod_feetech_6 -e mod_ddsm
./scripts/test-boards.sh
python boards/size.py
