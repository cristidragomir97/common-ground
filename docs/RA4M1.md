# RA4M1 feasibility, 2026-12-19

See [Nano R4 firmware measurements](../arduino/boards/README.md#memory) for complete Arduino builds including peripheral drivers.

A ten-motor communications node fits the measured memory budget. The [Renesas RA4M1](https://www.renesas.com/en/products/ra4m1) has a 48 MHz Cortex-M4, 256 KiB code flash and 32 KiB SRAM. Its integrated CAN controller supports CAN 2.0B. This design needs an external CAN FD controller and transceiver.

The post-refactor Cortex-M4 run matched all five recorded flash, static RAM, stack and heap measurements below. Full Arduino image deltas are in the linked firmware measurements.

## Reproduce

After project setup, run the following on Debian or Ubuntu. The Arm tools and Unicorn are optional benchmark dependencies.

```sh
./tools/test.sh
./tools/vcan.sh
./tools/live.py 1000
sudo apt install gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi libstdc++-arm-none-eabi-dev
.venv/bin/python -m pip install unicorn==2.1.4
./tools/arm.sh
```

The Linux client sends Authority and Action RPCs before timing requests. The second process runs a simulated velocity echo node. Each sample spans command construction through decoded state verification. Fixed IDs, grant and boot nonce are test fixtures. The measured Linux run used the default CMake build on AArch64. [SocketCAN](https://docs.kernel.org/networking/can.html) vcan timing includes process scheduling but omits physical bus arbitration, bit timing and SPI.

The Arm benchmark uses the same node with generated input frames. GCC Arm 13.2.1 targets Thumb Cortex-M4 hard float at -Os, with exceptions and RTTI disabled. Unicorn executes setup and two updates per size. Each update runs watchdog checks, reassembles a command, decodes and checks every target, serializes state, queues frames and drains them to a counter. The table shows the second update's instruction count. Stack is maximum observed SP displacement across startup and both updates. O1Heap peak is already included in static RAM.

| Motors | Linux RTT median / p99 µs | Flash B | Static RAM B | Stack B | Heap peak B | Arm instructions | State frames |
|---:|---:|---:|---:|---:|---:|---:|---:|
| 1 | 17 / 44 | 10840 | 8376 | 1648 | 448 | 2949 | 1 |
| 4 | 31 / 45 | 10864 | 8480 | 1648 | 576 | 7507 | 2 |
| 8 | 34 / 50 | 10876 | 8624 | 1660 | 832 | 13457 | 4 |
| 10 | 43 / 68 | 11064 | 8696 | 1676 | 960 | 17337 | 5 |
| 16 | 42 / 59 | 11064 | 8912 | 1676 | 1344 | 26777 | 8 |

These results use atomic batch dispatch in the portable runtime. The benchmark includes its own registry-free test node. Add the chosen SDK registry and stream storage when estimating a complete application.

## Ten-motor budget

- Static RAM includes seven 552-byte subscriptions (command, four node requests, GetInfo and Heartbeat), a 4 KiB O1Heap arena with 3,936 usable bytes, 12-frame queue capacity, timers, latest floats and benchmark counters. Only command, acquisition and activation receive traffic. More publishers or pending transfers consume additional arena space.
- Reserving 4 KiB for stack leaves 19,976 bytes (19.5 KiB, 61%) of SRAM. Code flash remaining is 251,080 bytes (245.2 KiB). The benchmark image includes input fixtures and omits board startup, interrupt handlers, drivers, full service implementations, USB, RTOS, persistence and motor control. Recheck the complete firmware link map and worst-case interrupt stack before committing to hardware.
- CPU is a sensitivity calculation. At 48 MHz and an assumed 1–3 cycles per instruction, 17,337 instructions consume 3.6–10.8% at 100 Hz, 9.0–27.1% at 250 Hz, or 36.1–108.4% at 1 kHz. These assumptions are illustrative. Measure cycles on the board including flash stalls, SPI and interrupts. There is no measured real-time guarantee.
- One 70-byte command and 281-byte reply consume two and five CAN FD frames respectively. Their data fields total 76 + 288 = 364 bytes including padding, CRC where applicable and transfer tails. At 2 Mbit/s data rate this alone takes 1.456 ms per exchange before headers, arbitration, CAN CRC, stuffing and gaps. That is at least 14.6% bus use at 100 Hz and 36.4% at 250 Hz for one node. Full 1 kHz exchanges cannot fit at that bitrate. A slower telemetry rate can reduce traffic.

Start board measurements at 100 Hz. Measure actual command age, queue pressure, worst-case update time, allocator peak and stack with the intended motor drivers and other bus users before increasing rates.
