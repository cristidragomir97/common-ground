# 03 — Message contracts and application profiles

The DSDL definitions in `dsdl/commonground` are normative draft wire layouts. Namespace commonground, draft motor.Command and motor.State version 0.2, other types version 0.1; project architecture version v0.4. No hand-maintained packed C structs or memcpy serialization. Use Nunavut generated C codecs in C++ and optionally generate Python types for independent tools.

## Subjects and services

One shared subject for each semantic stream on a Common Ground segment. For example all motor nodes publish motor.state; the source Cyphal node ID and each sample's device ID identify the motor. Subscribers choose a stream by binding its DSDL type to a subject, then optionally filter by sender/device. No subscription by DSDL name alone on the wire.

Port IDs are deployment bindings, not fixed IDs encoded in public DSDL filenames. The example uses application-specific numbers; integrators can select different nonconflicting subject/service IDs. All nodes agree. Standard heartbeat/GetInfo retain their standard ports. No network provisioning.

| Stream | DSDL | Example subject |
|---|---|---:|
| Node lifecycle/authority/fault | node.Status | 1000 |
| Motor observations | motor.State | 1010 |
| Motor targets | motor.Command | 1011 |
| IMU observations | imu.State | 1020 |
| Battery observations | battery.State | 1030 |
| Power rail observations | power.State | 1040 |
| GPIO/analog observations | io.State | 1050 |
| GPIO/analog targets | io.Command | 1051 |

| Addressed service | DSDL | Example service |
|---|---|---:|
| Logical identity | node.GetIdentity | 100 |
| Device enumeration | node.GetDevice | 101 |
| Control acquisition/revocation | node.Authority | 102 |
| Activation/deactivation/recovery | node.Action | 103 |

### Binding and reuse review

Keep all eight example subjects and four services. They are unique within each port kind and fall within the unregulated ranges (subjects 0–6143, services 0–255). The test suite checks the tables against the JSON configuration. Check for conflicts with other applications before deployment.

Use [OpenCyphal regulated types](https://github.com/OpenCyphal/public_regulated_data_types) for `uavcan.node.Heartbeat.1.0` on subject 7509 and `uavcan.node.GetInfo.1.0` on service 430. Heartbeat provides standard liveness and health. Common Ground Status adds ownership, generation and fault details. GetInfo describes the implementation and hardware. GetIdentity supplies deployment identity and device inventory metadata. Keep these functions separate. Retain the custom profile batches for device IDs, validity masks and command grants. No standard schemas are copied into this tree.

Cyphal v1.0 specifies regulated fixed identifiers and deployment-selected unregulated identifiers. See specification sections 2 and 5, and https://github.com/OpenCyphal/public_regulated_data_types. These public custom schemas deliberately do not declare fixed identifiers.

## Array semantics
- Motor Command and State v0.2 each allow 16 entries per transfer. This bounds codec storage independently of node device count. Use additional batches for larger nodes. Replace both v0.1 endpoints together on example subjects 1010 and 1011 before enabling v0.2 traffic. A v0.1 decoder cannot accept counts above eight.
- Every profile state publication contains a bounded array of device samples, even if there is only one device.
- An empty array is not a valid Common Ground publication. Device IDs must be unique within a batch. Different batches from the same node may cover different devices. Omission does not invalidate a previously observed device or imply deletion; there is no delta compression in this version. All present entries are complete observations of their valid fields.
- Never put multiple physical source nodes into a state batch. Receivers use source metadata; do not duplicate source ID in payload.
- No implicit coherent snapshot spanning batches. A single IMU sample's vectors are coherent according to the sensor implementation.
- Use bounded batches adapted to rates and MTU. Libcanard handles multi-frame transfers; for latency-sensitive data prefer encoded payloads <=63 bytes. Serialized sizes are generator-derived, not sizeof(). Motor samples are 28 bytes (two fit in one FD transfer plus count); targets are 6 bytes (eight fit with command header). Larger batches and battery cell data can fragment. Benchmark under realistic traffic.
- Commands are publications to a shared stream, carrying destination node ID, grant generation, and per-device targets. No broadcast motion target in v0.4. Reject malformed, unknown, duplicate-device or unsupported-mode batch before updating any target. A valid batch replaces only listed latest targets; no queue of obsolete setpoints. An action service is for discrete operations and returns result. Async completion returns BUSY and host verifies status; no physical success implied by bus enqueue.
- On wire, fields with invalid validity bit contain zero (not invented data). All valid numeric fields finite. Units SI; temperature kelvin. Receiver rejects nonfinite command values, checks ranges and modes against local configuration. Telemetry receivers discard malformed batches. Per-source/device age from local monotonic time; cache is optional and user-managed. No invented synchronized measurement timestamp. Add time-synchronized types later.

## Profiles

### Motor (profile ID 1)
Position rad, velocity rad/s, current A, torque N m, supply voltage V, temperature K. Motor feedback validity bits describe what is measured. Device convention must specify measured current (supply/phase/q-axis etc.) and position type (single-turn, continuous absolute or relative) in local documentation/config; only calibrated joint torque may map to ROS effort. Target modes 1 position, 2 velocity, 3 current, 4 torque, 5 duty (normalized -1..1), 6 brake (value 0; optional driver-defined behavior); 0 disabled (value 0). Mode transitions are application policy; reject unsupported or unsafe transition. Node-level deactivation is a separate action. Capability flags bits 0..5 = modes position, velocity, current, torque, duty, brake; bits 8..13 = valid feedback fields in Sample order. No unsupported capability implied.

### IMU (2)
Acceleration m/s², angular velocity rad/s, orientation quaternion XYZW. Use right-handed ROS-compatible body axes x forward, y left, z up; document reference frame, transform vendor conventions in userspace. Quaternion must be normalized if valid; absence indicated by validity bit. Capability bits 0..2 correspond to Sample flags. No synthesized orientation or covariance. Optional future synchronized timestamp/covariance.

### Battery (3)
Pack voltage, signed pack current (positive discharge), state of charge 0..1, temperature, cell voltages (up to 32), charge/discharge permission. Battery permissions are optional observations determined by application/BMS; missing validity cannot authorize an application that explicitly requires the permission. Capability bits 0..6 correspond to Sample flags. ROS bridge inverts battery current sign where required by ROS convention. Charging management belongs to hub userspace; no charge command defined. No universal power or protection thresholds.

### Power (4)
Rail voltage, current (positive consumption; negative regeneration if measured), actual enabled state when known. Capabilities bits 0..2 follow Sample flags. Initial contract observation-only; local hub manages charging, switching and regen policy. Remote switching action deferred pending concrete hardware needs. Independent hardware power isolation/protection outside the protocol.

### I/O (5)
Digital (0/1), analog voltage (V), normalized analog (0..1). Capabilities bits 0 digital, 1 analog voltage, 2 normalized; bit 8 writable. Command follows same authority rule as motor for externally controlled endpoints. No mandatory PWM, color strip or proprietary peripheral protocol. Autonomous lighting demo uses motor/battery/status messages and local hardware code; no dedicated lighting message needed initially.

## Standard types and extension
Use upstream standard heartbeat and GetInfo rather than duplicating. Evaluate regulated SI and UDRAL profiles before promoting any custom type from draft; the bundled compact scalar arrays are proposed Common Ground-specific compositions for device IDs/batching, not claims of UDRAL wire interoperability. Generic typed publishers may use upstream types as well, with explicit bindings. New types may be added by application developers without modifying the core. Version incompatible wire changes with new type version and coordinated subject binding migration. Sealed draft types must not be changed under the same published version.

## Status, discovery and error details

Node.Status periodically and on transitions, ownership changes, fault changes; recommend 5 Hz in virtual demos. Standard Heartbeat at standard cadence. Status.boot_nonce nonzero, stable for process/hardware boot; owner unset=255 and generation=0. quiescent confirms the application-defined inactive/holding condition, not safety certification. FAULT retains primary blocking Fault until verified recovery; fault code 0 none; device ID 0 means node-level. Generic runtime fault codes 1 init, 2 configure, 3 deactivate failure, 4 restart failure, 5 transport/resource failure. Profile-specific codes >=256; motor example 256 driver failure, 257 encoder, 258 overtemperature, 259 overcurrent, 260 disconnected. Other profiles document their extensions. Result.detail is operation-specific numeric detail, zero if unavailable. Human-readable strings are host-side.

GetIdentity returns logical UUID/name, device count, backup ID and whether external control is required. GetDevice enumerates descriptors by index (0..count-1), with unique stable device IDs; descriptor capability mask defined per profile, reserved bits zero. Device mapping is stable during normal operation and changes through local maintenance. Read-only services are available to any normally addressed node in trusted network. Standard GetInfo hardware identity separate. Node.Action is for controlled nodes only: ACTIVATE/DEACTIVATE from current owner with matching generation; RECOVER from configured primary or backup only while FAULT, with boot nonce matching and no competing owner, then return READY/unowned. Passive node recovery may also be local or explicitly permitted by application. Maintenance never entered or exited via CAN.
