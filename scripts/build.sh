#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
cd "$root"
cmake -S . -B build -DPython3_EXECUTABLE="$root/.venv/bin/python"
cmake --build build --target validation
.venv/bin/python tools/python_types.py
