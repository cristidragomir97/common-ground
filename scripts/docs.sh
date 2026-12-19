#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ -x build/doc-tools/usr/bin/doxygen ]]; then
    export PATH="$PWD/build/doc-tools/usr/bin:$PATH"
    export LD_LIBRARY_PATH="$PWD/build/doc-tools/usr/lib/$(gcc -dumpmachine):${LD_LIBRARY_PATH:-}"
fi
doxygen Doxyfile
(cd build/docs/html && ../../../.venv/bin/python -m pydoc -w common_ground)
echo "Open build/docs/html/index.html and build/docs/html/common_ground.html"
