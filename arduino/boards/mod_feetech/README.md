# mod_feetech

In the generated standalone project, open this folder in PlatformIO and run `pio run` for Arduino Nano R4. PlatformIO installs the platform and toolchain on first use. All firmware sources, generated headers and libraries are local.

## Driver revisions

- https://github.com/pierremolinaro/acan2517FD.git#74e5b29fdbba16caeddac1d2535f49a24bb8b42c
- https://github.com/ftservo/FTServo_Arduino.git#64922cda46e56b21b8c1d9e830d936a1941645ae

## Hardware

- Connect a 40 MHz MCP2518FD with CAN FD transceiver to SPI (D11 COPI, D12 CIPO, D13 SCK, D10 CS). ACAN2517FD polls over SPI. No interrupt wire is required. Set MCP_CS and MCP_CLOCK_MHZ in platformio.ini. The bus uses 1 Mbit/s arbitration and 2 Mbit/s data with BRS. Terminate both ends.
- Both motor boards use Serial1 (D0 RX, D1 TX). Provide a compatible automatic-direction interface without local echo. Use half-duplex TTL at 1 Mbaud for STS3215 and RS-485 at 115200 baud for DDSM115. Verify voltage compatibility and supply motors separately.
- STS3215 requires position mode 0 and write acknowledgements. Bento mode 1 accepts ±1 rad around tick 2048 with speed 300 and acceleration 10. Verify the mechanical range first. Stop disables torque and checks the register. Support suspended loads before powering up.

Node ID 21. Default 10 motors. Use `pio run -e mod_feetech_6` for six. Set MOTOR_COUNT in platformio.ini and assign consecutive IDs starting at 1.

## Bench checks

Use an isolated bus, unloaded mechanisms and an independent emergency stop. Startup probes the configured devices and issues stop commands. A controller reset or broken UART may leave a motor driving. Verify external shutdown before commanding motion.

1. Send newline-terminated `status` over USB at 115200. Check discovery, device count, heartbeat and stationary feedback. Inspect wiring and mode on fault. Use `recover` after correcting the cause.
2. On motor nodes acquire authority from a physical CAN controller, send `arm` locally in READY, then activate from the controller. Start with disabled targets. Refresh every device well inside 250 ms. Activate within 15 seconds of acquisition. Stopping clears local arming.
3. Check one small movement at a time. Test `disarm`, command timeout and lost feedback. Active disarm requests maintenance. Use `exit` to leave maintenance. Verify actual motion stops independently of status.
4. Measure scan latency, dropped frames, stack and heap peaks under load before deployment. Physical tests are pending.
