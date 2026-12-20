# mod_ddsm

In the generated standalone project, open this folder in PlatformIO and run `pio run` for Arduino Nano R4. PlatformIO installs the platform and toolchain on first use. All firmware sources, generated headers and libraries are local.

## Driver revisions

- https://github.com/pierremolinaro/acan2517FD.git#74e5b29fdbba16caeddac1d2535f49a24bb8b42c
- https://github.com/waveshareteam/ddsm_example.git#79bfd6f21f9f8f15c231797184a3a93bf881c8a7

## Hardware

- Connect a 40 MHz MCP2518FD with CAN FD transceiver to SPI (D11 COPI, D12 CIPO, D13 SCK, D10 CS). ACAN2517FD polls over SPI. No interrupt wire is required. Set MCP_CS and MCP_CLOCK_MHZ in platformio.ini. The bus uses 1 Mbit/s arbitration and 2 Mbit/s data with BRS. Terminate both ends.
- Both motor boards use Serial1 (D0 RX, D1 TX). Provide a compatible automatic-direction interface without local echo. Use half-duplex TTL at 1 Mbaud for STS3215 and RS-485 at 115200 baud for DDSM115. Verify voltage compatibility and supply motors separately.
- DDSM115 requires speed mode 2. Bento mode 2 accepts rad/s up to ±30 rpm equivalent. The adapter uses Waveshare's writer and CRC with DDSM115 feedback decoding for both reply paths. Lifecycle stop sends zero to all verified wheels and checks for zero reported rpm with a 150 ms polling budget. This does not hold a load.

Node ID 22. Default four motors. Set MOTOR_COUNT in platformio.ini and assign consecutive IDs starting at 1.

## Bench checks

Use an isolated bus, unloaded mechanisms and an independent emergency stop. Startup probes the configured devices and issues stop commands. A controller reset or broken UART may leave a motor driving. Verify external shutdown before commanding motion.

1. Send newline-terminated `status` over USB at 115200. Check discovery, device count, heartbeat and stationary feedback. Inspect wiring and mode on fault. Use `recover` after correcting the cause.
2. On motor nodes acquire authority from a physical CAN controller, send `arm` locally in READY, then activate from the controller. Start with disabled targets. Refresh every device well inside 250 ms. Activate within 15 seconds of acquisition. Stopping clears local arming.
3. Check one small movement at a time. Test `disarm`, command timeout and lost feedback. Active disarm requests maintenance. Use `exit` to leave maintenance. Verify actual motion stops independently of status.
4. Measure scan latency, dropped frames, stack and heap peaks under load before deployment. Physical tests are pending.
