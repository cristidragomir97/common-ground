# Shared by the build and generation scripts.
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
export PATH="$root/.venv/bin:$PATH"
if [[ ! -x "$root/.venv/bin/nnvg" ]]; then
    echo "Missing Nunavut. Run $root/scripts/setup.sh first." >&2
    exit 1
fi
