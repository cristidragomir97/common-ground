# mod_imu

In the generated standalone project, open this folder in PlatformIO and run `pio run` for Arduino Nano R4. PlatformIO installs the platform and toolchain on first use. All firmware sources, generated headers and libraries are local.

## Driver revisions

- https://github.com/pierremolinaro/acan2517FD.git#74e5b29fdbba16caeddac1d2535f49a24bb8b42c
- https://github.com/stm32duino/LSM6DSOX.git#093107387ec3c7f42c4471fd9b75361aed7c5917

## Hardware

- Connect a 40 MHz MCP2518FD with CAN FD transceiver to SPI (D11 COPI, D12 CIPO, D13 SCK, D10 CS). ACAN2517FD polls over SPI. No interrupt wire is required. Set MCP_CS and MCP_CLOCK_MHZ in platformio.ini. The bus uses 1 Mbit/s arbitration and 2 Mbit/s data with BRS. Terminate both ends.
- Connect the LSM6DSOX to Wire (A4 SDA, A5 SCL) at 400 kHz. The ST driver configures 104 Hz sampling at address 0x6B or 0x6A. Reports use sensor axes in m/s² and rad/s without orientation fusion.

Node ID 12. Send `status` on USB at 115200 baud to check startup.
