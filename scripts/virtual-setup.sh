#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
cd "$root"
revision=86e2f332419ff015f4cc9f1bb7843b02d5f7a5ed
dir=build/regulated-$revision
if [[ ! -d $dir/.git ]]; then
    git clone --no-checkout https://github.com/OpenCyphal/public_regulated_data_types.git "$dir"
fi
git -C "$dir" checkout --detach "$revision"
python - "$dir/uavcan" <<'PY'
import pycyphal.dsdl, sys
pycyphal.dsdl.compile(sys.argv[1], output_directory="build/python")
PY
