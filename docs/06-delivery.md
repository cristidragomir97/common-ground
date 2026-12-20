# 06 — Delivery and validation

## Before Christmas
1. Freeze this architecture/message contract after schema generation and review. Resolve trial port bindings, dependency versions and regulated-type reuse.
2. Build portable C++ runtime, transport/dependencies, isolated unit tests and SocketCAN adapter. Validate real generated codecs against independent Cyphal tooling.
3. Build developer library, C ABI, Python bindings, USB/stdio terminal helper and examples. Separate SDK conveniences from protocol state.
4. Implement virtual nodes as independent processes on Linux vcan0: IMU; DC motor; multi-servo; battery/power hub; lighting; optional supervisor. Per-process config persisted separately; interactive stdin/stdout configuration. Physics simple and explicitly simulated; no direct shared memory bypass of CAN.
5. Python web control panel: discovery, descriptors, node lifecycle/ownership dashboard, typed send/receive, live motor/IMU/battery state, fault injection via virtual userspace, raw CAN inspection. Optional capture/playback later; playback never routes commands into a live controlled bus by default. Configuration is local only, not a bus tunnel. Web panel may be the primary controller in virtual tests, using node 0 with no conflicting ROS instance.

## Demonstration
Start virtual network; view all devices including six arm joints; drive a motor with node 0; lighting node reacts from subscribed observations without direct lighting commands. Put a node in MAINTENANCE via stdin and view state in web panel; exit and verify reinitialization. Stop primary; watchdogs restart controlled nodes; backup confirms group unowned then acquires and activates. Primary returns standby, explicit handover back. Passive IMU, power and lighting remain independently operational.

## Gates and acceptance
- Generate all DSDL with Nunavut; compile generated C and C++ consumer; compare encode/decode with PyCyphal independently. Validate max serialized sizes, truncation/version behavior and malformed reception.
- Verify common subject multiple publishers, multiple devices, single-element arrays, partial batches, source/device filters, wrong destination and grant.
- Verify startup/initialization failure, passive auto-activation, controller-required activation, deactivation, fault/recovery, watchdog restart, maintenance enter/exit, invalid config and failed persistence. Verify callback ordering and pending operation outcomes.
- Verify only current controller commands refresh active watchdog; stale targets never replay; boot nonce changes, stale grant rejected; partial takeover, simultaneous candidates, backup loss, SBC restart and primary return. Never assert a group is active until required members confirm and match generation.
- Verify resource limits: queue exhaustion, failed allocation, malformed frame, missing device, unsupported mode, callback latency. No silent acceptance of rejected target.
- Validate vcan end-to-end from independent processes, compare decoded observations with Yakut/PyCyphal, and test raw capture. vcan is not physical arbitration/electrical simulation.
- Verify config changes only local console; maintenance inhibits actuation, saving/applying handles failure, virtual stdio processes behave identically to local console contract.
- Verify autonomous lighting responds to measurements without controller commanding lighting; lost/stale telemetry produces explicit application fallback.
- No physical motion before actual hardware validation, stopping/holding policy, limits, fault/regen behavior and electrical protection reviews.

## After Christmas
6. ROS 2: ros2_control, sensor publishers, common host config and backend adapters (ODrive, MIT, Seeed MotorBridge); separate native CAN FD and classical segments.
7. Firmware library/PlatformIO/Arduino RA4M1 with external CAN FD controller. Profile memory and latency; choose upstream wrapper after benchmarking.
8. Breadboard IMU, Feetech, DDSM/DC and lighting demos; hub/power and supervisor as appropriate.
9. Physical network verification and article; publish community documentation and reference implementations.
10. Manufacture revised boards, integrate Dieter, consider low-power supervisor and extensions.

## Deferred
Leases, automatic elections, distributed consensus, multiple control groups, dynamic network provisioning, delta/sparse encoding, global software emergency stop protocol, authenticated control, OTA, time synchronization, redundancy, network-wide config, dedicated lighting wire type. Extensions are driven by real needs; original custom framing is retired.
