# Bento boards

The Nano R4 firmware uses the shared portable core and an experimental MCP2518FD adapter. All nodes expose Cyphal Heartbeat and GetInfo, Bento identity, device descriptors, status and lifecycle services. Physical timing, watchdogs and CAN FD operation still need bench verification.

| Environment | Node ID | Hardware | Scheduled telemetry ceiling |
|---|---:|---|---:|
| mod_imu | 12 | 1 LSM6DSOX | 100 Hz |
| mod_feetech | 21 | 10 STS3215 | 66.7 Hz |
| mod_feetech_6 | 21 | 6 STS3215 | 111 Hz |
| mod_ddsm | 22 | 4 DDSM115 | 50 Hz |

Change NODE_ID in [the Feetech project](mod_feetech/platformio.ini) before using both Feetech builds together. Set MOTOR_COUNT to the exact bank size. Use consecutive motor IDs starting at 1. Each motor scan publishes after one exchange per device. UART delays and CAN load can lower these rates.

## Build

Run `./tools/setup.sh` from the repository root and install PlatformIO Core and Git. Run `./tools/boards.sh` to generate standalone projects in `dist/boards/`, compile all four images, run the host serial tests and check memory. Pass a project name to build just its default image. First use may download the platform, Arduino framework and toolchain.

Edit the templates in `arduino/boards/` and regenerate after SDK, driver or DSDL changes. Each generated project can be copied elsewhere and built with `pio run`. Feetech defaults to ten servos. Use `pio run -e mod_feetech_6` for six.

To upload only the IMU and open USB diagnostics with pio on PATH, run

```sh
cd dist/boards/mod_imu
pio run -t upload
pio device monitor -b 115200
```

## Interfaces

- Connect a 40 MHz MCP2518FD with CAN FD transceiver to SPI (D11 COPI, D12 CIPO, D13 SCK, D10 CS). ACAN2517FD polls over SPI. No interrupt wire is required. Set MCP_CS and MCP_CLOCK_MHZ in platformio.ini. The bus uses 1 Mbit/s arbitration and 2 Mbit/s data with BRS. Terminate both ends.
- Connect the LSM6DSOX to Wire (A4 SDA, A5 SCL) at 400 kHz. The ST driver configures 104 Hz sampling at address 0x6B or 0x6A. Reports use sensor axes in m/s² and rad/s without orientation fusion.
- Both motor boards use Serial1 (D0 RX, D1 TX). Provide a compatible automatic-direction interface without local echo. Use half-duplex TTL at 1 Mbaud for STS3215 and RS-485 at 115200 baud for DDSM115. Verify voltage compatibility and supply motors separately.
- STS3215 requires position mode 0 and write acknowledgements. Bento mode 1 accepts ±1 rad around tick 2048 with speed 300 and acceleration 10. Verify the mechanical range first. Stop disables torque and checks the register. Support suspended loads before powering up.
- DDSM115 requires speed mode 2. Bento mode 2 accepts rad/s up to ±30 rpm equivalent. The adapter uses Waveshare's writer and CRC with DDSM115 feedback decoding for both reply paths. Lifecycle stop sends zero to all verified wheels and checks for zero reported rpm with a 150 ms polling budget. This does not hold a load.

## Bench checks

Use an isolated bus, unloaded mechanisms and an independent emergency stop. Startup probes the configured devices and issues stop commands. A controller reset or broken UART may leave a motor driving. Verify external shutdown before commanding motion.

1. Send newline-terminated `status` over USB at 115200. Check discovery, device count, heartbeat and stationary feedback. Inspect wiring and mode on fault. Use `recover` after correcting the cause.
2. On motor nodes acquire authority from a physical CAN controller, send `arm` locally in READY, then activate from the controller. Start with disabled targets. Refresh every device well inside 250 ms. Activate within 15 seconds of acquisition. Stopping clears local arming.
3. Check one small movement at a time. Test `disarm`, command timeout and lost feedback. Active disarm requests maintenance. Use `exit` to leave maintenance. Verify actual motion stops independently of status.
4. Measure scan latency, dropped frames, stack and heap peaks under load before deployment. Physical tests are pending.

## Memory

Bytes from the linked images and maps, using the pinned toolchain.

| Build | Flash used | Flash free | Static RAM | Estimated RAM margin |
|---|---:|---:|---:|---:|
| mod_imu | 80100 | 165660 | 14912 | 5312 |
| mod_feetech_6 | 79252 | 166508 | 15360 | 4864 |
| mod_feetech | 79268 | 166492 | 15768 | 4456 |
| mod_ddsm | 87544 | 158216 | 15544 | 4680 |

Compared with the recorded pre-migration images, flash increased by 148, 196, 196 and 176 bytes respectively. Static RAM increased by 8 bytes on IMU and DDSM and stayed unchanged on both Feetech builds.

[The memory check](../../benchmarks/board_size.py) counts the binary against 240 KiB after the 16 KiB bootloader. Static RAM includes the 6144-byte Bento arena. From 32 KiB SRAM it subtracts static usage, 256 bytes for vectors, the 8192-byte Arduino heap allowance including CAN queues and a total 4096-byte stack budget in place of the linker's 1024-byte marker. These allowances are estimates. Runtime peaks remain unmeasured.
