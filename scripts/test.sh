#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
./scripts/build.sh
(cd build && ctest --output-on-failure)
./build/codec_smoke
echo "codec_smoke passed"
.venv/bin/python -m unittest discover -s tests
.venv/bin/python tests/interop.py
