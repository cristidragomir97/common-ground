#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ! -x .venv/bin/python ]]; then
    python3 -m venv .venv
fi
.venv/bin/python -m pip install -r tools/requirements.txt
.venv/bin/python -m pip check
# Make the in-tree desktop package and generated types available in this venv.
.venv/bin/python - <<'PY'
from pathlib import Path
import sysconfig
Path(sysconfig.get_path("purelib"), "common_ground.pth").write_text(
    f"{Path.cwd() / 'python'}\n{Path.cwd() / 'build/python'}\n")
PY
