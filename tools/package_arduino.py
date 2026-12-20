"""Assemble the Arduino library and optional standalone PlatformIO projects."""
import argparse
from pathlib import Path
from shutil import copy2, copytree, rmtree

arduino = Path("arduino")
core = Path("core")
package = Path("dist/Bento")
src = package / "src"


def library(regulated):
    if package.exists():
        rmtree(package)
    copytree(arduino / "examples", package / "examples")
    copy2(arduino / "library.properties", package)
    copytree(core / "include", src)
    for name in ("bento", "nunavut"):
        copytree(core / "generated" / name, src / name, dirs_exist_ok=True)
    (src / "uavcan/node").mkdir(parents=True)
    for name in ("GetInfo", "Heartbeat", "Mode", "Health", "Version"):
        copy2(core / f"generated/uavcan/node/{name}_1_0.h", src / "uavcan/node")
    copy2(regulated / "LICENSE", src / "uavcan")
    copytree(core / "src", src / "core")
    copytree(core / "third_party", src / "third_party")
    for header in (src / "third_party").glob("*/*.h"):
        header.rename(src / header.name)
    copy2(arduino / "src/Bento.h", src)
    (src / "arduino").mkdir()
    for path in (arduino / "src").glob("platform.*"):
        copy2(path, src / "arduino")

    # ACAN uses angle includes and drains pending interrupts on every poll,
    # even inside receive(). Bound each poll on this SPI-only adapter.
    driver = arduino / "third_party/ACAN2517FD"
    copytree(driver / "src", src, dirs_exist_ok=True)
    copy2(driver / "LICENSE", src / "third_party/ACAN2517FD-LICENSE")
    impl = src / "ACAN2517FD.cpp"
    code = impl.read_text()
    if code.count("while (handled)") != 1:
        raise ValueError("Review polling bound for updated ACAN driver")
    code = code.replace("while (handled)", "for (unsigned n = 0; handled && n < 16; ++n)")
    code = code.replace("#include <ACAN2517FD.h>", """#include <ACAN2517FD.h>
#ifndef NOT_AN_INTERRUPT
#define NOT_AN_INTERRUPT (-1)
#endif""")
    impl.write_text(code)


def project(name):
    template = arduino / "boards" / name
    output = Path("dist/boards") / name
    copytree(template, output, dirs_exist_ok=True)
    local = output / "lib/Bento"
    if local.exists():
        rmtree(local)
    copytree(package, local)
    (output / "src").mkdir(exist_ok=True)
    copy2(arduino / "boards/common/main.cpp", output / "src")
    if name != "mod_imu":
        copy2(arduino / "boards/common/motor_bank.hpp", output / "src")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("regulated", type=Path)
    parser.add_argument("--boards", action="store_true")
    args = parser.parse_args()
    library(args.regulated)
    if args.boards:
        for folder in sorted((arduino / "boards").glob("mod_*")):
            project(folder.name)
