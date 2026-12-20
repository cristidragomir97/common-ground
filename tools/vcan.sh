#!/usr/bin/env bash
set -euo pipefail
if ! ip link show vcan0 >/dev/null 2>&1; then
    sudo modprobe vcan
    sudo ip link add dev vcan0 type vcan
fi
ip -json -details link show vcan0 | python3 -c 'import json,sys; sys.exit(json.load(sys.stdin)[0]["linkinfo"]["info_kind"] != "vcan")'
if ! ip link show vcan0 | grep -q 'mtu 72 '; then
    sudo ip link set vcan0 down
    sudo ip link set vcan0 mtu 72
fi
if ! ip link show vcan0 | grep -q ',UP,'; then
    sudo ip link set vcan0 up
fi
ip -details link show vcan0
