#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
./tools/build.sh
(cd build && ctest --output-on-failure)
.venv/bin/python -m unittest discover -s tests
.venv/bin/python tests/interop.py
