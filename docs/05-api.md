# 05 — Portable stack and developer library

The examples below are design sketches. For implemented signatures and runnable programs use the [SDK guide](SDK.md).

## Phase 2: plain portable C++
Use C++17 or newer when upstream compiler requirements permit, CMake, no OS/Arduino/ROS-specific headers in the core. Build upstream C transport and generated C codecs as dependencies; keep allocator sizing and queue limits explicit. Platform passes monotonic microsecond clock, unique nonce provider, nonblocking CAN FD RX/TX and local persistence/console adapters. Runtime executes cooperatively in one thread, with bounded work per spin, services watchdogs even under load. Hardware control loops may run independently; code using multiple execution contexts manages safe handoff. No callbacks invoked directly from interrupt context by the core. No required exception support.

Expose transport backpressure, RX/TX drops, allocator exhaustion, stale commands and failed decode counts. Missing required resources prevents activation. No unbounded target queues. O1Heap backed by finite arena preferred for MCU; Linux host may use larger configured storage. Do not fork libcanard merely to remove runtime allocations. Benchmark flash, static RAM, peak stack, allocator high-water and missed deadlines on RA4M1 after Christmas.

## Phase 3: developer-facing library
C++ typed publisher/subscriber abstraction over subject bindings, device registry, lifecycle callback registration or class hooks. A plain C-compatible boundary for Python bindings later; no C++ ABI shared across Python. Keep local console a convenience library. No mandatory profile proxy type or automatic cache. A developer creates publishers, subscribes to message types, filters by source node/device ID, and implements actual peripheral operations themselves.

`core/include/bento/platform.hpp` defines the platform and lifecycle callbacks used by the portable runtime. `core/include/bento/messages.h` is an umbrella for generated C headers; `core/include/bento/example_ports.h` has example deployment binding constants generated from JSON. The message headers themselves are generated from DSDL.

### Pseudocode: IMU
```cpp
Node node(platform, config);
auto imu = node.publisher<msg::ImuState>("imu.state");
node.device({1, Profile::Imu, "imu", capabilities});
node.onInit([] { return sensor.begin() ? OK : HardwareFailure; });
node.onUpdate([&](Duration dt) {
    imu.publish(oneSample(1, sensor.read()));
});
node.begin();
while (running) node.spin();
```

### Pseudocode: multi-motor
```cpp
node.requireController(true);
node.device({1, Profile::Motor, "shoulder", capabilities});
node.device({2, Profile::Motor, "elbow", capabilities});
node.onActivate([&] { return driver.prepare(); });
node.onDeactivate([&](Reason why) { return driver.quiesce(why); });
node.onRestart([&](Reason why) { return driver.resetControlState(); });
node.onRecover([&] { return driver.verifyFaultCleared(); });
node.onUpdate([&](Duration dt) {
    if (node.active()) driver.consumeLatestValidatedTargets(node.targets());
    motorState.publish(driver.samples());
});
```
The runtime's validated command dispatch verifies state/source/destination/generation/device/ranges (range/mode checks can delegate to userspace validators). Low-level hardware loops consume accepted targets independently. No raw publisher callback is permitted to bypass controlled-output dispatch policy in the reference implementation.

### Pseudocode: autonomous lighting
```cpp
node.subscribe<msg::MotorState>("motor.state", {driveNode},
    [&](const MessageContext& ctx, const auto& batch) {
        motionCache.update(ctx, batch); // optional local helper
    });
node.subscribe<msg::BatteryState>("battery.state", {hubNode},
    [&](const MessageContext& ctx, const auto& batch) {
        batteryCache.update(ctx, batch);
    });
node.onUpdate([&](Duration dt) {
    lights.update(motionCache.fresh(), batteryCache.fresh(), dt);
});
```
No ROS dependency, no dedicated lighting command. Use measured motion, appropriate geometry/conventions, age checks and application-chosen effects. Demo indications are not safety signals.

### Pseudocode: local configuration
```cpp
terminal.command("servo scan", applicationScan);
terminal.command("servo assign", applicationAssign);
node.attachConsole(platform.console());
```
These commands are merely examples of registered userspace functions. Physical USB and virtual stdin/stdout use the same local console API.

### Pseudocode: supervisor
```cpp
if (policy.shouldTakeOver()) {
    // Nonblocking userspace orchestration across configured required members.
    handover.requestAcquisition(backupId);
}
if (handover.allMembersActive()) runAutonomousBehavior();
```
No mandatory coordinator component. Group manifest, policy and actual fallback behavior remain userspace.

## Interface boundaries
- Core: frame transport, DSDL codecs, port binding, dispatch, device registry, lifecycle and authority, diagnostics.
- Library: convenience node API, typed send/listen, local config/terminal, registry helper, cache helper, controller orchestration helper, C ABI/Python wrapper.
- Userspace: hardware drivers, provisioning procedures, PID/FOC, battery policy, local fault handling, lighting patterns, supervisor policy, robot topology.
