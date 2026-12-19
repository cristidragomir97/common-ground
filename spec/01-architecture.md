# 01 — Architecture

## Scope and principles

- Adopt Cyphal v1.0 wire semantics on CAN FD (29-bit extended identifiers). No new framing, CRC, transfer IDs or fragmentation.
- Use unmodified upstream libcanard and Nunavut-generated C serialization. Use a configured O1Heap arena or the upstream-supported bounded allocator. No prohibition on dynamic allocation merely for its own sake. Profile memory and latency before changing upstream code.
- A Common Ground node is a physical or virtual network participant; devices are local endpoints implemented by userspace. A node may contain many devices. No virtual Cyphal node per servo.
- Each node owns its hardware, local control and application logic. Nodes may consume other nodes' telemetry directly; the primary controller is not a message router.
- USB/stdio provisioning only; the CAN network carries runtime commands, observations and read-only introspection.
- One controller group in this phase, fixed primary node 0, optional explicitly configured backup. No coordinator hardware, elections, leases or automatic primary preemption.
- No separate RemoteProfile classes, mandatory dependency graph or vendor driver framework.
- ROS is an optional later consumer. Legacy classical CAN devices use a separate interface on the SBC/hub with host-side adapters. Never transmit FD onto a classical-only segment with incompatible nodes.

## Layering

    ROS / Python control panel / supervisor application
    Common Ground developer library (typed publishers/subscribers, helpers)
    Portable C++ runtime (master state machine, registry, authority, diagnostics)
    Cyphal application services + generated DSDL codecs
    libcanard + O1Heap (or upstream-compatible allocator)
    SocketCAN / CAN FD controller HAL
    Physical CAN FD or Linux vcan

The portable stack is independent of Arduino, ROS, Linux headers and USB. Only adapters include platform-specific facilities. Application callbacks implement hardware behavior. The developer library is a separate ergonomic layer over the portable stack.

## Identity and addressing

| Identifier | Scope | Representation |
|---|---|---|
| Cyphal node ID | Segment | 0–127, unique; 0 primary, 255 is local/payload sentinel only |
| Device ID | Node | uint8, 1–254; 0 denotes node-level, 255 reserved |
| Logical node UUID | Deployment | 128 bits, configurable and persistent |
| Friendly name | Human | 1–48 UTF-8 bytes, configurable |
| Hardware UID | Board or virtual installation | 128-bit persistent unique identity reported in standard GetInfo |

An endpoint is (node ID, device ID); stable host identity is (logical UUID, device ID). Device names are display labels, not routing keys. IDs are provisioned locally. Servo native IDs and logical device IDs may coincide, but no runtime requirement imposes this. An unprovisioned node cannot become an active actuator. Duplicate IDs/UUIDs are provisioning faults; host reports collisions where detectable, not a guarantee of automatic detection.

Single-device nodes publish the same array-based types as multi-device nodes, with one entry. Use device ID 1 even for single-device nodes.

## Standard compatibility and dependency choices

Use standard `uavcan.node.Heartbeat.1.0` and `uavcan.node.GetInfo.1.0` through upstream DSDL. Cyphal heartbeat health is separate from application lifecycle. Node name in standard GetInfo is a firmware product name; friendly name and logical UUID are returned via Common Ground introspection. Port list is desirable, but optional for this first profile. No register Access requirement.

Target stable compatible libcanard release + O1Heap + Nunavut; pin exact commits/versions after compile and vcan interoperability validation. Do not equate 107-Arduino-Cyphal's bundled older libcanard with the newer development API. Evaluate Alexander Entinger's existing wrapper during firmware phase. No upstream fork assumed.

References:
- https://specification.opencyphal.org/Cyphal_Specification.pdf
- https://github.com/OpenCyphal/libcanard
- https://github.com/OpenCyphal/nunavut
- https://github.com/OpenCyphal/public_regulated_data_types
- https://github.com/pavel-kirienko/o1heap
- https://github.com/107-systems/107-Arduino-Cyphal
