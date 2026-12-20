#!/usr/bin/env python3
"""Generate canonical C wire headers with Nunavut; example port constants from JSON."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


def port_header(table):
    lines = ["/* Generated from protocol/example-ports.json; deployment defaults, not fixed wire IDs. */",
             "#pragma once", "#include <stdint.h>", ""]
    for group, max_id in (("subjects", 6143), ("services", 255)):
        values = table[group]
        if len(set(values.values())) != len(values) or any(type(v) is not int or not 0 <= v <= max_id for v in values.values()):
            raise ValueError(f"Invalid or duplicate {group}")
        for key, value in values.items():
            name = "BENTO_EXAMPLE_" + group[:-1].upper() + "_" + key.upper().replace(".", "_")
            lines.append(f"#define {name} UINT16_C({value})")
    return lines


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--ports-only", action="store_true")
    parser.add_argument("--regulated-root", type=Path, help="Checkout of OpenCyphal/public_regulated_data_types (optional; generates standard uavcan types too)")
    args = parser.parse_args()
    table = json.loads((ROOT / "protocol/example-ports.json").read_text())
    lines = port_header(table)
    (ROOT / "core/include/bento/example_ports.h").write_text("\n".join(lines)+"\n")
    if args.ports_only:
        return
    local = Path(sys.executable).with_name("nnvg")
    nnvg = str(local) if local.is_file() else shutil.which("nnvg")
    if not nnvg:
        sys.exit("Nunavut nnvg not installed. Install tools/requirements.txt into an active Python environment.")
    out = ROOT / "core/generated"
    cmd = [nnvg, "--target-language", "c", "--outdir", str(out)]
    subprocess.run(cmd + [str(ROOT / "protocol/dsdl/bento")], check=True)
    if args.regulated_root:
        uavcan = args.regulated_root.resolve() / "uavcan"
        subprocess.run(cmd + [str(uavcan)], check=True)
    print("C wire headers generated in", out)
if __name__ == "__main__":
    main()
