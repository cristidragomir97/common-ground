# Bento virtual nodes

Run a motor bank, IMU and primary controller as independent Python 3 processes. Each opens its own SocketCAN socket through the native Bento SDK. All discovery, authority, commands and measurements travel over CAN. The browser and Flask are optional for these processes.

## Quick start

From the repository root on Linux, follow the [Debian setup](../../README.md) with Git and Python 3.11+ installed. Use an isolated virtual CAN FD interface with no physical bridges. The launcher checks the Linux interface kind and accepts only vcan devices.

```sh
./scripts/setup.sh
./scripts/build.sh
./scripts/virtual-setup.sh
./scripts/vcan.sh
```

The virtual setup script checks out a pinned OpenCyphal public regulated data types revision under build/ and generates standard Python types for Heartbeat and GetInfo. The first run needs network access. Rerun after cleaning build/.

Use three terminals in the repository root, one per line.

```sh
./scripts/virtual.sh motor
./scripts/virtual.sh imu
./scripts/virtual.sh controller
```

Defaults are motor bank 21 with six motors, IMU 12 and controller 0. Keep IDs unique on each bus. The same processes run from lab/ with `../.venv/bin/python -m virtual_nodes.motor` and the corresponding imu and controller modules.

## Drive the bank

Enter these commands in the **controller terminal**, one at a time. Wait for the JSON reply after each pending operation. Allow a moment for the first status broadcast.

```text
peers
discover 12
discover 21
acquire 21
activate 21
velocity 21 1
stop 21
position 21 0.5
sine 21 0.4 0.25
manual 21 2 velocity -0.5
deactivate 21
release 21
```

Discovery enumerates descriptors by index. The controller needs the motor bank inventory before acquisition. Activate within 15 seconds of acquisition by default. Activation starts periodic disabled targets until you select motion. Velocity is in rad/s, position and sinusoidal amplitude in radians, frequency in Hz. Manual commands accumulate by device ID while in manual mode. Switching into manual disables unaddressed devices. Stop sends disabled targets while keeping the grant. Deactivation retains the grant temporarily. Release clears it.

The controller transmits at 100 Hz by default. Set the period comfortably below the bank watchdog. If a batch exceeds a local limit or uses an unsupported mode the entire batch is rejected. Missing valid commands for any motor clears all targets and ownership through the native watchdog (250 ms by default). A stopped controller never resumes motion automatically. Discover and acquire again after a restart.

## Simulate hardware

| Terminal | Example | Effect |
|---|---|---|
| Motor | `stall 1 on` or `stall 1 off` | Lock or unlock shaft 1 |
| IMU | `mode stationary` | Hold configured orientation |
| IMU | `mode oscillating` | Oscillate about roll |
| IMU | `mode rotation` | Rotate about world Z |
| IMU | `orient 0 0.2 1` | Set manual roll, pitch and yaw in radians |
| IMU | `noise 0.01` | Set Gaussian noise standard deviation for acceleration and gyro |

Motor position is relative to zero at initialization. The model limits acceleration and speed, integrates shaft position, applies hard stops and estimates supply current in amperes. Load is normalized from 0 to 1. Encoder noise is in radians. These values are illustrative. The IMU is at the rotation centre with X forward, Y left, Z up. It publishes body-frame specific force, angular velocity and a normalized XYZW quaternion. At rest and level Z reads +9.80665 m/s².

## Local configuration

Each module has a manifest with its defaults. The first launch fills in missing settings and a UUID in lab/virtual_nodes/instances/<module>.json. Use a distinct file and node ID for each additional instance. Paths resolve from your working directory.

```sh
printf '%s\n' '{"node_id":22,"name":"Wrist","motor_count":2,"devices":[{"id":7,"name":"Pitch"},{"id":8,"name":"Roll"}]}' > /tmp/wrist.json
./scripts/virtual.sh motor --config /tmp/wrist.json --interface vcan0
```

Use `help`, `node info`, `device list` and `status` locally. To provision a ten-motor bank with automatic device numbering, enter the following in the motor terminal.

```text
maintenance
set devices []
set motor_count 10
save
exit
```

Use JSON values with `set`. Use `discard` to revert staged changes. Save validates the entire configuration before replacing the file. Exit reapplies saved changes and reopens the endpoint when needed. Rediscover a changed bank. The model supports 1–16 devices per bank, matching one motor command batch. No grants, targets or active outputs are saved. Use `quit` to terminate a process.

For integration, pass a separate inherited writable pipe with `--preview-fd N` (N ≥ 3). The process sends best-effort newline-delimited JSON snapshots at 15 Hz. The instance ID is the configuration filename stem. Keep it unique. Terminal replies remain on stdout. Obtain measurements from CAN. The mock Lab frontend is still separate.

## Tests

Run `./scripts/virtual.sh test` with IDs 0, 12, 21 and 119 free on isolated vcan0. Stop the demo processes first. The live test uses temporary files, starts all three nodes, observes the bus independently and kills its own controller to trigger the watchdog.

Run only the model tests from lab/ with `../.venv/bin/python -m unittest virtual_nodes.test_models`. They exercise motion limits, batch rejection and IMU math without opening CAN.
