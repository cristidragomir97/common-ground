#!/usr/bin/env bash
# Build the packaged sketch with no board application or repository include paths.
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$PATH:$HOME/.platformio/penv/bin"
./tools/package-arduino.sh
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp"/{lib,src}
cp -r dist/Bento "$tmp/lib/"
cp dist/Bento/examples/Minimal/Minimal.ino "$tmp/src/"
sed -n '/^\[env\]$/,/^monitor_speed/p' arduino/boards/mod_imu/platformio.ini > "$tmp/platformio.ini"
echo '[env:minimal]' >> "$tmp/platformio.ini"
pio run -d "$tmp" -j 4
