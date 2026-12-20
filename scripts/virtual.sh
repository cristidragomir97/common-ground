#!/usr/bin/env bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
export PYTHONPATH="$root/lab${PYTHONPATH:+:$PYTHONPATH}"
case "${1:-}" in
    controller|imu|motor) node=$1; shift; exec python -m "virtual_nodes.$node" "$@" ;;
    test) exec python -m unittest -v virtual_nodes.test_models virtual_nodes.test_live ;;
    *) echo "Usage: $0 motor|imu|controller|test [--config FILE] [--interface vcan0]" >&2; exit 2 ;;
esac
