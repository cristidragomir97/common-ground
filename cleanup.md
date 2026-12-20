# Bento — Repository & Build Layout Specification

**Status:** Proposed refactor  
**Baseline:** Common Ground repository, Bento v0.4 implementation  
**Scope:** Portable C++ core, Linux integration, Arduino integration, existing Python SDK and Lab.  
**Goal:** Simplify the repository without changing protocol behaviour.

## 1. Design principles

1. **One portable implementation.** All Bento protocol behaviour belongs in the core. Platform integrations supply I/O and OS facilities, not alternate implementations of the protocol.
2. **Two supported integration targets for now:** Linux and Arduino. Do not introduce Zephyr, Renesas FSP, generic platform registries or hypothetical platform packages.
3. **Headers describe interfaces.** Move non-template implementation into compiled source files. Retain templates, type traits, compile-time constants and genuinely small inline functions where appropriate.
4. **Bounded embedded operation.** Preserve compile-time storage sizing, caller-owned memory and existing bounded, cooperative processing.
5. **One source tree, multiple distributions.** Linux native libraries and Arduino packages derive from the same portable source. Never maintain copied implementations by hand.
6. **Keep the migration behavioural-neutral.** Preserve the wire format, generated codecs, public SDK semantics and existing Python ABI; do not combine this refactor with new protocol features.

## 2. Target repository structure

```text
bento/
├── core/
│   ├── include/bento/
│   │   ├── platform.hpp
│   │   ├── node.hpp
│   │   ├── runtime.hpp
│   │   ├── transport.hpp
│   │   ├── subjects.hpp
│   │   ├── messages.h
│   │   └── example_ports.h
│   ├── src/
│   │   ├── node.cpp
│   │   ├── runtime.cpp
│   │   ├── transport.cpp
│   │   └── subjects.cpp
│   ├── generated/
│   ├── third_party/
│   │   ├── libcanard/
│   │   ├── o1heap/
│   │   └── README.md
│   └── CMakeLists.txt
├── core_linux/
│   ├── include/bento/
│   │   ├── socketcan.hpp
│   │   └── desktop.h
│   ├── src/
│   │   ├── socketcan.cpp
│   │   └── desktop.cpp
│   └── CMakeLists.txt
├── arduino/
│   ├── src/
│   │   ├── platform.hpp
│   │   └── platform.cpp
│   ├── examples/
│   └── library.properties
├── python/
│   ├── bento/
│   └── pyproject.toml
├── lab/
│   ├── frontend/
│   ├── backend/
│   └── virtual_nodes/
├── protocol/
│   ├── dsdl/
│   └── example-ports.json
├── examples/
│   ├── cpp/
│   ├── c/
│   └── python/
├── tests/
├── benchmarks/
├── docs/
├── tools/
├── CMakeLists.txt
├── README.md
├── LICENSE
└── .gitignore
```

The tree is the desired layout, not a claim that every target already exists. In particular, Arduino integration is new. Add a root LICENSE only after the project owner selects one; preserve all upstream license notices.

## 3. Directory ownership

| Directory | Owns | Must not own |
|---|---|---|
| `core/` | Portable runtime, registry, typed SDK, validation, transport, generated codecs and pinned dependencies | Linux APIs, Arduino APIs, ROS, Lab, device-specific drivers |
| `core_linux/` | SocketCAN, monotonic clock and nonce implementation, Linux C ABI and desktop node ownership | Alternate lifecycle or validation logic |
| `arduino/` | Arduino integration, supported controller/driver adapters, examples and packaging metadata | A separately maintained copy of Bento |
| `python/` | Python SDK, native-library loading, Python packaging | A second native runtime or duplicate wire protocol |
| `lab/` | Web UI, backend, simulation and virtual node application logic | Portable native protocol implementation |
| `protocol/` | DSDL schema sources and example deployment port assignments | Handwritten serialization code |
| `examples/` | Standalone C++, C and Python examples | Production implementation imported by the core |
| `tests/` | Automated unit, integration and regression tests | Production implementation |
| `benchmarks/` | Existing performance tests and resource measurements | Runtime-critical logic |
| `docs/` | Specification, architecture, SDK and implementation documentation | Executable protocol rules |
| `tools/` | Generation, setup, building, testing, packaging and documentation entry points | Runtime dependencies |

## 4. Portable core

The core is C++17 with the existing C upstream dependencies. Once message generation has been performed, the folder is self-contained for compilation: a consumer can build it without incorporating Linux, Arduino, the web UI or Python.

### 4.1 API and implementation

| Public header | Compiled source | Responsibility |
|---|---|---|
| `platform.hpp` | None | Common platform callbacks, frame type, clock, lifecycle hooks and console contract |
| `node.hpp` | `node.cpp` | Registry, node processing, routing, capability checks and typed SDK |
| `runtime.hpp` | `runtime.cpp` | Lifecycle, authority grants, device watchdogs, command acceptance, fault and recovery |
| `transport.hpp` | `transport.cpp` | Cyphal framing, transfer queues, RX/TX deadlines, allocation and counters |
| `subjects.hpp` | `subjects.cpp` | Typed subject bindings and semantic message validation |
| `messages.h` | Generated headers | Umbrella include for Nunavut-generated codecs |
| `example_ports.h` | Generated constants | Default deployment-specific subject and service IDs |

Rename `api_contract.hpp` to `platform.hpp`. A temporary forwarding header may preserve existing consumers of the old include path. Retain the current public Platform, Runtime, Transport and Node API names wherever possible.

### 4.2 Keep template logic small

Keep `Node<Devices, Subscriptions, Publishers>`, `Registry<Capacity>` and `Publisher<T>` as public typed wrappers. Their compile-time sizing remains useful on MCUs.

Move implementation that does not depend on template parameters to source files:

- Registry lookup, insertion and descriptor/capability validation.
- Node startup checks, RX/TX processing and non-type-specific dispatch.
- Publisher stream allocation and transfer ID handling where practical.
- Common command routing, destination and capability checks.
- Concrete per-profile semantic validation functions.

For operations genuinely dependent on generated types or application callback types, keep the minimum adapter code in the header. Use declarations and non-templated helpers operating on existing arrays/pointers and capacities; introduce a small private implementation class only if necessary to avoid duplication. Do not add a new public NodeCore abstraction.

Preserve registry and subscription storage lifetimes, callback ownership, command atomicity, transfer-ID semantics, lifecycle semantics and per-spin frame budgets. No heap allocations or virtual dispatch should be introduced solely by the refactor.

Generated Nunavut codecs may remain header-defined. Do not rewrite or manually edit generated serialization functions. Upstream Libcanard and O1Heap remain unchanged.

### 4.3 Platform contract

Use the existing explicit callback-injection model:

- Local monotonic microsecond clock.
- Fresh nonzero boot nonce.
- Nonblocking frame receive.
- Nonblocking frame send.
- Optional caller-supplied console interface for configuration.

The core owns lifecycle transitions and transport processing. Actuator stop policies, actual motor control, sensor sampling and hardware-specific error handling belong to application hooks or drivers. There is no global singleton or mandatory platform detection. Multiple node instances and simulated test platforms must remain possible.

## 5. Linux integration

Move the current Linux-specific headers and implementations without changing the externally visible API:

```text
include/bento/socketcan.hpp → core_linux/include/bento/socketcan.hpp
include/bento/desktop.h    → core_linux/include/bento/desktop.h
src/socketcan.cpp          → core_linux/src/socketcan.cpp
src/desktop.cpp            → core_linux/src/desktop.cpp
```

Linux owns SocketCAN opening, filtering, nonblocking I/O, queue overflow reporting, duplicate-ID diagnostics, time and nonce sources, and the opaque desktop C handle.

The desktop handle continues to use the portable node, runtime and transport; do not implement Linux-specific versions of their logic.

Preserve the current public `bento_*` C symbols, signatures, callback conventions, errno results and lifecycle behaviour. Update native-library discovery for the Python SDK if output paths change, without breaking the existing Python API.

The current transport uses Cyphal/CAN FD. Keep its behaviour unchanged. CAN Classic support, mixed-bus routing and USB bridging are separate feature decisions.

## 6. Arduino integration and packaging

The `arduino/` directory contains the platform integration and packaging inputs, not a second portable library.

Implement the existing Platform callback contract against supported Arduino hardware. Timer sources must be monotonic across rollover, nonce provision must meet the existing boot nonce requirements, and CAN callbacks must not block. Keep controller/driver dependencies out of the portable core.

For the initial Arduino release, select and document a tested CAN FD-capable controller/driver. Native RA4M1 CAN Classic does not make the current CAN FD transport usable without explicit additional transport support. Do not advertise physical board support before it has been tested.

The source repository's `arduino/` directory is not necessarily a directly installable Arduino library. A packaging tool shall produce one:

```text
dist/Bento/
├── library.properties
├── examples/
└── src/
    ├── Bento.h
    ├── bento/                 # Public headers and generated Bento codecs
    ├── nunavut/               # Generated support headers, as required
    ├── core/                  # Portable .cpp files
    ├── third_party/           # Required upstream implementation and headers
    └── arduino/               # Arduino platform implementation
```

The packager must arrange vendored header paths so the existing includes resolve under Arduino's library compilation model (for example, placing required public third-party headers at the package's src include root). Compile each required translation unit once. Do not include Linux sources, host tests, benchmarks, Python or Lab. Preserve upstream licenses. Include a thin public umbrella header and a minimal example. The Arduino package remains an output of the canonical repository; do not edit it or check it in as a second implementation.

An Arduino compile check for a chosen supported toolchain/board is a release gate for the Arduino package, not a prerequisite for the initial directory-only migration.

## 7. Build system

The root CMake project orchestrates subdirectories. Keep the existing C++17 requirement and C11 requirement for vendored C source.

| Public target | Kind | Sources / dependencies |
|---|---|---|
| `bento_core` | Static | Portable implementation, generated codecs, Libcanard, O1Heap |
| `bento_linux` | Static | SocketCAN adapter, links to `bento_core` |
| `bento_desktop` | Shared | Desktop C ABI, links to `bento_linux` |

```text
bento_desktop → bento_linux → bento_core
                              ├── Libcanard
                              └── O1Heap
```

- Define native targets in their owning directories; root CMake uses `add_subdirectory()`.
- Build Linux targets only on Linux. Ensure portable tests still compile independently.
- Export include roots through target usage requirements rather than hardcoding repository-relative paths in consumer source.
- Enable position-independent code for static targets linked into the Linux shared library.
- Keep existing validation and benchmark behaviour; internal test or generation targets are allowed.
- Replace old split runtime/transport/SDK targets with the consolidated core target, updating all in-tree consumers. Temporary CMake aliases are acceptable for a transition if they are truly compatible.
- Generated headers are a prerequisite of targets that include them. Keep generation separate from ordinary compilation of an already-generated core.

## 8. Protocol and generation

Move all DSDL source definitions into `protocol/dsdl/` and move `config/example-ports.json` into `protocol/`.

The message generator shall read these canonical inputs and produce:

- `core/generated/`: generated C codecs and supporting headers.
- `core/include/bento/example_ports.h`: generated deployment defaults.

Update the existing generator and port-consistency checks to use the new paths. Maintain the project's generated-file policy; generated board packages include the required artifacts regardless of whether they are tracked in Git.

Do not change DSDL versions, message capacities, data types, subject IDs, service IDs or serialization behaviour during this migration.

## 9. Development workflow

Consolidate the current `scripts/` and `tools/` into `tools/`. Preserve useful existing commands and arguments, updating documentation and internal paths.

Expected entry points include setup, generation, native build, test, documentation, virtual CAN setup and Arduino packaging.

```sh
./tools/setup.sh
./tools/generate.sh
./tools/build.sh
./tools/test.sh
./tools/package_arduino.sh  # once the Arduino integration is ready
```

These names define proposed shell entry points; retain existing useful helper scripts rather than creating duplicate wrappers. Remove stale root-level directories and update README links, Doxygen inputs, Python packaging, Lab scripts, examples and benchmarks.

The Linux build should still produce the desktop shared library consumed by the Python SDK. Virtual nodes and Lab remain independently runnable as they are today; keep simulated devices in `lab/virtual_nodes/`, not in the native platform layer.

## 10. Migration sequence

1. Record the baseline: build, tests, codec parity checks, native C ABI, virtual nodes, benchmarks and existing resource measurements where available.
2. Move portable headers, implementation and pinned dependencies into `core/`.
3. Move Linux headers and sources into `core_linux/`. Update CMake and consumers; verify baseline tests before modifying implementation.
4. Move protocol inputs, generation outputs, documentation and tooling; fix paths and repeat validation.
5. Extract non-template implementation from `node.hpp` and `subjects.hpp` incrementally, running tests after each extraction. Preserve existing behaviour.
6. Add the Arduino integration and generated distribution process in a separate implementation increment.
7. Update the README and developer documentation; remove stale references and transitional paths once consumers have migrated.

Separate commits for structural moves and behaviour-preserving code extraction are preferred. Hardware feature work belongs in subsequent commits.

## 11. Acceptance criteria

### Repository refactor

- [ ] Top-level layout follows the agreed module boundaries.
- [ ] No Linux or Arduino headers are needed to compile the portable core.
- [ ] Existing portable lifecycle, transport, SDK and codec tests pass.
- [ ] Existing C++ and C examples compile; existing Python and Lab entry points work.
- [ ] Existing virtual motor, IMU and controller workflows work on isolated vcan0.
- [ ] C ABI symbols, function signatures and callback conventions are preserved.
- [ ] Generated codecs match baseline wire behaviour.
- [ ] No new general-purpose allocation, unbounded processing or duplicated protocol logic is introduced.
- [ ] Substantial non-template implementations are in .cpp files.
- [ ] Existing benchmark and cross-build workflows are updated; new flash/RAM measurements are compared against the baseline using equivalent configurations.
- [ ] Documentation matches the actual build, generation and packaging commands.

### Arduino integration (separate completion gate)

- [ ] Packaging creates an installable Arduino library from canonical sources.
- [ ] A minimal example builds for the selected supported board/toolchain.
- [ ] Generated library contains required codecs, dependencies and matching license notices but no Linux implementation.
- [ ] Timing and nonce callbacks meet the platform contract.
- [ ] Bounded RX/TX and watchdog behaviour are verified on the supported configuration before physical support is advertised.

## 12. Explicit non-goals

- Supporting every embedded OS or MCU family.
- Introducing additional framework layers, plugin registries or public abstraction packages.
- Rewriting Cyphal, Libcanard, O1Heap or generated DSDL codecs.
- Changing transport capabilities, the wire protocol, lifecycle semantics or controller authority.
- Implementing ROS integration as part of this migration.
- Making unverified claims about Arduino CAN FD hardware support, resource consumption or safety certification.

**The core is the product's portable protocol implementation. Linux and Arduino are integration targets. Everything else is development tooling or application code.**
