#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
exec "$root/.venv/bin/python" "$root/tools/generate.py" "$@"
