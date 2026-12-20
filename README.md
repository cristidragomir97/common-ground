# Bento v0.4 — architecture and implementation specification

**Status:** implementation draft, 2026-12-19. Supersedes the v0.3 draft; no compatibility with the earlier custom wire format. Not a released standard or safety-certified system.

Bento is a robotics application contract and node runtime on Cyphal/CAN FD. Keep transport, serialization and bounded allocation upstream; implement the master state machine, typed messaging, device model and minimal primary/backup control authority ourselves.
## Nano R4 firmware

[Build and bench-test the IMU, Feetech and DDSM nodes](boards/README.md).


## Bento Lab

[Launch the Lab controller, analyzer and message composer](lab/README.md) on an isolated virtual CAN network.

## Virtual nodes

[Run the Python motor bank, IMU and primary controller](lab/virtual_nodes/README.md) on isolated vcan0. The virtual nodes use the native runtime and work independently of Lab.

## Developer SDK

See the [C++, C and Python guide](spec/SDK.md) for examples, lifecycle rules and API documentation. After setup and build, run `./build/typed_example` or `.venv/bin/python examples/desktop.py` on an isolated vcan0. Generate the native and Python references with `./scripts/docs.sh` (Doxygen required).

## Read in order
- [Architecture](spec/01-architecture.md)
- [Master state machine and authority](spec/02-lifecycle-authority.md)
- [Messaging and application profiles](spec/03-messages.md)
- [USB / stdio configuration](spec/04-configuration.md)
- [Portable stack and developer library](spec/05-api.md)
- [Virtual nodes, web panel and acceptance](spec/06-delivery.md)

## Debian-based development setup

The commands below target Debian or Ubuntu. They install the compiler and tools for the current contract and DSDL-codec validation work, plus CAN utilities for later SocketCAN/vcan work. Python packages are isolated in a virtual environment to avoid modifying the distribution-managed Python installation.

Install system packages:

```sh
sudo apt update
sudo apt install build-essential cmake python3 python3-pip python3-venv iproute2 can-utils git
```

Run setup once, then build and test with the project scripts. They use `.venv` automatically.

```sh
./scripts/setup.sh       # Create or reuse .venv and install Python dependencies
./scripts/test.sh        # Build, run smoke tests, check ports and compare C/PyCyphal codecs
```

For individual steps, run any of the following.

```sh
./scripts/generate.sh               # Compile DSDL into generated/ and refresh example ports
./scripts/generate.sh --ports-only  # Refresh include/bento/example_ports.h only
./scripts/build.sh                  # Generate headers and build the runtime and tests in build/
```

See [validation status](spec/VALIDATION.md) for coverage and remaining work.

### Portable node runtime

The C++17 `bento_runtime` target implements the single-node lifecycle, authority checks and per-device watchdogs. See [runtime.hpp](include/bento/runtime.hpp) and the [simulated clock tests](tests/runtime_test.cpp). Run `./scripts/test.sh` for the full suite. No CAN interface is required.

- Supply a monotonic microsecond clock, a fresh nonzero boot nonce, lifecycle hooks and caller-owned device timers that outlive the runtime. Each controlled device needs its own positive maximum age. Configure startup and first-command grace locally.
- Call `begin()` once and `spin()` regularly on one thread. Use bounded, non-reentrant hooks. Pending work is polled once per spin. The mandatory `invalidate` hook must synchronously discard targets and cancel outstanding work. Successful deactivation confirms quiescence. A failed stop latches a fault.
- Pass the transport source ID to authority methods. Validate profile, subject, transfer ordering and device-specific constraints before calling `command`. Its commit callback returns true only after accepting the target. Receipt timestamps must increase per device. Flush queued targets on invalidation.
- The runtime remembers the last retired grant for each candidate. Controllers must still issue unique generations and coordinate whole-group takeover. The transport, persistent configuration and hardware adapters remain separate work.

### Optional standard Cyphal types

The Bento schemas currently generate on their own. When generating the standard `uavcan.node.Heartbeat` and `uavcan.node.GetInfo` types as well, clone the OpenCyphal regulated data type repository and pass its checkout to the generator:

```sh
git clone --depth 1 https://github.com/OpenCyphal/public_regulated_data_types.git /tmp/public_regulated_data_types
./scripts/generate.sh --regulated-root /tmp/public_regulated_data_types
```

### CAN FD transport and benchmarks

`bento_transport` uses [pinned upstream libcanard and O1Heap](third_party/README.md) with caller-owned aligned memory, a finite frame queue and absolute microsecond TX deadlines. Give each subscription its own stable storage. Inspect `counters`, `memory()`, and the Linux adapter's `error` and `dropped` values. Handlers borrow transfer payloads only during dispatch. Drivers must bound work per spin and supply monotonic timestamps.

Motor Command and State now use v0.2 with up to 16 entries per transfer. Upgrade both ends together. Ten motors fit in one command transfer and one state transfer, each fragmented into CAN FD frames.

```sh
./scripts/test.sh
./scripts/vcan.sh         # Create or verify an isolated Linux virtual CAN FD interface
./scripts/live.py 1000    # Two processes, 1,000 round trips per motor count
```

The live benchmark uses node IDs 0 and 10 on vcan0 with synthetic targets. Keep the interface isolated from hardware bridges. See [RA4M1 measurements and reproduction](spec/RA4M1.md) for the optional cross-build.

`config/example-ports.json` is a sample deployment's subject/service bindings, not globally reserved Cyphal port numbers. All native nodes on a bus use the same compatible bindings.

The five pre-Christmas steps: specification; plain portable C++; developer library; virtual nodes; web control panel. ROS, embedded board support and physical testing follow the break.
