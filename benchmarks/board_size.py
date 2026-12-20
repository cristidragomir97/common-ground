"""Check Nano R4 application space, including explicit dynamic RAM budgets."""
import re
from pathlib import Path

boards = Path(__file__).resolve().parents[1] / "dist/boards"
capacity = 256 * 1024 - 0x4000
print("Environment     Flash used  Flash free  Static RAM  RAM margin (bytes)")
for name in ("mod_imu", "mod_feetech_6", "mod_feetech", "mod_ddsm"):
    folder = boards / name.removesuffix("_6") / ".pio/build" / name
    flash = (folder / "firmware.bin").stat().st_size
    layout = (folder / "firmware.map").read_text()

    def address(symbol):
        return int(re.search(rf"(?m)^ +([0-9a-fxA-F]+) +{symbol} =", layout)[1], 16)

    static = address("__HeapBase") - 0x20000000
    heap = int(re.search(r"(?m)^\.heap +0x\w+ +(0x\w+)", layout)[1], 16)
    margin = address("__StackTop") - address("__HeapBase") - heap - 4096
    print(f"{name:15} {flash:10} {capacity-flash:11} {static:11} {margin:11}")
    if margin < 0 or flash > capacity:
        raise SystemExit(f"{name} exceeds budget")
