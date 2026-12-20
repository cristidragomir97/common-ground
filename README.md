# Bento v0.4 — architecture and implementation specification

**Status:** implementation draft, 2026-12-19. Supersedes the v0.3 draft; no compatibility with the earlier custom wire format. Not a released standard or safety-certified system.

Bento is a robotics application contract and node runtime on Cyphal/CAN FD. Keep transport, serialization and bounded allocation upstream; implement the master state machine, typed messaging, device model and minimal primary/backup control authority ourselves.
## Nano R4 firmware

[Build and bench-test the IMU, Feetech and DDSM nodes](arduino/boards/README.md).


## Bento Lab

[Launch the Lab controller, analyzer and message composer](lab/README.md) on an isolated virtual CAN network.

## Virtual nodes

[Run the Python motor bank, IMU and primary controller](lab/virtual_nodes/README.md) on isolated vcan0. The virtual nodes use the native runtime and work independently of Lab.

## Developer SDK

See the [C++, C and Python guide](docs/SDK.md) for examples, lifecycle rules and API documentation. After setup and build, run `./build/typed_example` or `.venv/bin/python examples/python/desktop.py` on an isolated vcan0. Generate the native and Python references with `./tools/docs.sh` (Doxygen required).

## Read in order
- [Architecture](docs/01-architecture.md)
- [Master state machine and authority](docs/02-lifecycle-authority.md)
- [Messaging and application profiles](docs/03-messages.md)
- [USB / stdio configuration](docs/04-configuration.md)
- [Portable stack and developer library](docs/05-api.md)
- [Virtual nodes, web panel and acceptance](docs/06-delivery.md)

## Debian-based development setup

The commands below target Debian or Ubuntu. They install the compiler and tools for the current contract and DSDL-codec validation work, plus CAN utilities for later SocketCAN/vcan work. Python packages are isolated in a virtual environment to avoid modifying the distribution-managed Python installation.

Install system packages:

```sh
sudo apt update
sudo apt install build-essential cmake python3 python3-pip python3-venv iproute2 can-utils git
```

Run setup once, then build and test with the project scripts. They use `.venv` automatically.

```sh
./tools/setup.sh       # Create or reuse .venv and install Python dependencies
./tools/test.sh        # Build, run smoke tests, check ports and compare C/PyCyphal codecs
```

For individual steps, run any of the following.

```sh
./tools/generate.sh               # Compile DSDL into core/generated/ and refresh example ports
./tools/generate.sh --ports-only  # Refresh core/include/bento/example_ports.h only
./tools/build.sh                  # Generate headers and build the runtime and tests in build/
```

See [validation status](docs/VALIDATION.md) for coverage and remaining work.

### Portable node runtime

The C++17 `bento_core` target implements the single-node lifecycle, authority checks and per-device watchdogs. See [runtime.hpp](core/include/bento/runtime.hpp) and the [simulated clock tests](tests/runtime_test.cpp). Run `./tools/test.sh` for the full suite. No CAN interface is required.

- Supply a monotonic microsecond clock, a fresh nonzero boot nonce, lifecycle hooks and caller-owned device timers that outlive the runtime. Each controlled device needs its own positive maximum age. Configure startup and first-command grace locally.
- Call `begin()` once and `spin()` regularly on one thread. Use bounded, non-reentrant hooks. Pending work is polled once per spin. The mandatory `invalidate` hook must synchronously discard targets and cancel outstanding work. Successful deactivation confirms quiescence. A failed stop latches a fault.
- Pass the transport source ID to authority methods. Validate profile, subject, transfer ordering and device-specific constraints before calling `command`. Its commit callback returns true only after accepting the target. Receipt timestamps must increase per device. Flush queued targets on invalidation.
- The runtime remembers the last retired grant for each candidate. Controllers must still issue unique generations and coordinate whole-group takeover. Persistent configuration remains application-specific.

### Optional standard Cyphal types

The Bento schemas currently generate on their own. When generating the standard `uavcan.node.Heartbeat` and `uavcan.node.GetInfo` types as well, clone the OpenCyphal regulated data type repository and pass its checkout to the generator:

```sh
git clone --depth 1 https://github.com/OpenCyphal/public_regulated_data_types.git /tmp/public_regulated_data_types
./tools/generate.sh --regulated-root /tmp/public_regulated_data_types
```

### CAN FD transport and benchmarks

The transport in `bento_core` uses [pinned upstream libcanard and O1Heap](core/third_party/README.md) with caller-owned aligned memory, a finite frame queue and absolute microsecond TX deadlines. Give each subscription its own stable storage. Inspect `counters`, `memory()`, and the Linux adapter's `error` and `dropped` values. Handlers borrow transfer payloads only during dispatch. Drivers must bound work per spin and supply monotonic timestamps.

Motor Command and State now use v0.2 with up to 16 entries per transfer. Upgrade both ends together. Ten motors fit in one command transfer and one state transfer, each fragmented into CAN FD frames.

```sh
./tools/test.sh
./tools/vcan.sh         # Create or verify an isolated Linux virtual CAN FD interface
./tools/live.py 1000    # Two processes, 1,000 round trips per motor count
```

The live benchmark uses node IDs 0 and 10 on vcan0 with synthetic targets. Keep the interface isolated from hardware bridges. See [RA4M1 measurements and reproduction](docs/RA4M1.md) for the optional cross-build.

`protocol/example-ports.json` is a sample deployment's subject/service bindings, not globally reserved Cyphal port numbers. All native nodes on a bus use the same compatible bindings.

## Build targets and distributions

After `./tools/generate.sh`, run `cmake -S core -B build/portable` and `cmake --build build/portable` for the standalone C++17 core. The root Linux build adds `bento_linux` for SocketCAN and `bento_desktop` for the C ABI used by Python.

After `./tools/build.sh`, run `./tools/virtual-setup.sh` to generate standard Cyphal types. Build the Linux wheel with `.venv/bin/python -m pip wheel --no-deps ./python -w dist`. It includes the native library, generated Python types and deployment defaults.

### Experimental Arduino package

Run `./tools/package-arduino.sh` after setup to assemble `dist/Bento/`. The package includes ACAN2517FD 2.1.16 for an external MCP2518FD. Native RA4M1 CAN Classic cannot carry this CAN FD transport. Run `./tools/test-arduino.sh` with PlatformIO Core to compile the minimal example for Nano R4.

Call `NanoCan::poll()` before each spin and sample the clock at least once per 32-bit microsecond wrap (about 71 minutes). The packaged driver limits each poll to 16 interrupt handling iterations. The adapter obtains boot nonces from the RA4M1 hardware RNG. A zero result prevents startup. Physical CAN operation, RNG behavior and watchdog timing remain unverified.
