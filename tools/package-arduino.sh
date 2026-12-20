#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
cd "$root"
source tools/regulated.sh
./tools/generate.sh --regulated-root "$dir"
python tools/package_arduino.py "$dir" "$@"
