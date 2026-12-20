#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
cd "$root"
source tools/regulated.sh
python - "$dir/uavcan" <<'PY'
import pycyphal.dsdl, sys
pycyphal.dsdl.compile(sys.argv[1], output_directory="build/python")
PY
cp "$dir/LICENSE" build/python/LICENSE-uavcan
