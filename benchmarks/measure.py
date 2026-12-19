"""Execute the Cortex-M4 benchmark image. Count instructions, not clock cycles."""
import struct
import subprocess as sp
import sys
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_THUMB, UC_MODE_MCLASS, UC_HOOK_CODE
from unicorn.arm_const import (UC_ARM_REG_R0, UC_ARM_REG_SP, UC_ARM_REG_LR,
                               UC_ARM_REG_C1_C0_2, UC_ARM_REG_FPEXC, UC_CPU_ARM_CORTEX_M4)

elf = "build/arm/node.elf"
symbols = {name: int(addr,16) for addr, _, name in
           (line.split() for line in sp.check_output(["arm-none-eabi-nm",elf],text=True).splitlines()
            if len(line.split()) == 3)}
text, data, bss = map(int, sp.check_output(["arm-none-eabi-size",elf],text=True).splitlines()[1].split()[:3])
if data:
    sys.exit("Benchmark expects zero initialized data")
image = Path("build/arm/node.bin")
sp.run(["arm-none-eabi-objcopy","-O","binary",elf,image],check=True)
cpu = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M4)
cpu.mem_map(0x10000, 0x30000)
cpu.mem_write(0x10000, image.read_bytes())
cpu.mem_map(0x20000000, 32768)
cpu.reg_write(UC_ARM_REG_C1_C0_2, 0xf00000)
cpu.reg_write(UC_ARM_REG_FPEXC, 1 << 30)
top = 0x20008000
cpu.reg_write(UC_ARM_REG_SP, top)
peak = 0
instructions = 0

def trace(uc, address, size, user):
    global instructions, peak
    instructions += 1
    peak = max(peak, top - uc.reg_read(UC_ARM_REG_SP))

cpu.hook_add(UC_HOOK_CODE, trace)
def call(name, arg=0):
    global instructions
    instructions = 0
    cpu.reg_write(UC_ARM_REG_LR, 0x3ff01)
    cpu.reg_write(UC_ARM_REG_R0, arg)
    cpu.emu_start(symbols[name] | 1, 0x3ff00, count=1000000)
    if cpu.reg_read(UC_ARM_REG_R0) != 1 or cpu.reg_read(UC_ARM_REG_SP) != top or instructions >= 1000000:
        sys.exit(f"{name} failed")
    return instructions

call("start")
cold = call("update")
warm = call("update", 1)
node, sub, frames, payload, heap, capacity = struct.unpack("<6I",cpu.mem_read(symbols["stats"],24))
print(f"{sys.argv[1]} motors: flash={text} bss={bss} node={node} sub={sub} stack={peak} "
      f"heap={heap}/{capacity} tx={frames} frames/{payload} B instructions={cold}/{warm}")
