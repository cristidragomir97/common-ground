#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/arm
flags=(-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -Os -DNDEBUG
       -ffunction-sections -fdata-sections -Icore/include -Icore/generated -Icore/third_party/libcanard
       -Icore/third_party/o1heap -Ibuild/arm)
libs=()
# Support an unpacked Debian cross-toolchain as well as a system installation.
prefix="$PWD/build/arm-tools/usr"
if [[ -x "$prefix/bin/arm-none-eabi-gcc" ]]; then
    export PATH="$prefix/bin:$PATH"
    inc="$prefix/include/newlib"
    cpp=("$inc"/c++/*)
    flags+=(-isystem "$inc" -isystem "$cpp" -isystem "$cpp/arm-none-eabi/thumb/v7e-m+fp/hard" -isystem "$cpp/arm-none-eabi")
    libs+=("-L$prefix/lib/arm-none-eabi/newlib/thumb/v7e-m+fp/hard")
fi
for src in core/third_party/libcanard/canard.c core/third_party/o1heap/o1heap.c; do
    arm-none-eabi-gcc "${flags[@]}" -std=c11 -c "$src" -o "build/arm/$(basename "$src").o"
done
for src in core/src/{runtime,transport,node,subjects}.cpp; do
    arm-none-eabi-g++ "${flags[@]}" -std=c++17 -fno-exceptions -fno-rtti -c "$src" -o "build/arm/$(basename "$src").o"
done
for n in 1 4 8 10 16; do
    build/bento_live fixture "$n" 2 >build/arm/frames.inc
    arm-none-eabi-g++ "${flags[@]}" -std=c++17 -fno-exceptions -fno-rtti -DMOTORS="$n" \
      -nostdlib -Wl,--gc-sections,-u,update -Tbenchmarks/arm.ld benchmarks/arm.cpp \
      build/arm/{runtime.cpp,transport.cpp,node.cpp,subjects.cpp,canard.c,o1heap.c}.o "${libs[@]}" -lc_nano -lgcc -o build/arm/node.elf
    .venv/bin/python benchmarks/measure.py "$n"
done
