#!/usr/bin/env python3
"""Exercise two processes on an isolated vcan0, never a physical CAN interface."""
import json
from pathlib import Path
import subprocess as sp
import sys

info = json.loads(sp.check_output(["ip", "-j", "-d", "link", "show", "vcan0"]))[0]
if info["linkinfo"]["info_kind"] != "vcan" or info["mtu"] != 72 or "UP" not in info["flags"]:
    sys.exit("Run scripts/vcan.sh on an isolated virtual bus first")
exe = Path(__file__).resolve().parents[1] / "build/bento_live"
for count in (1, 4, 8, 10, 16):
    args = [str(count), sys.argv[1] if len(sys.argv) > 1 else "1000"]
    with sp.Popen([exe, "server", *args], stdout=sp.PIPE, text=True) as server:
        try:
            if server.stdout.readline().strip() != "ready":
                sys.exit("Server failed to start")
            sp.run([exe, "client", *args], check=True, timeout=60)
            if server.wait(timeout=3):
                sys.exit("Server failed")
        finally:
            if server.poll() is None:
                server.kill()

root = exe.parents[1]
sp.run([root / ".venv/bin/python",root / "tests/desktop_live.py"],check=True,timeout=10)
