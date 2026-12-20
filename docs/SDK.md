# Bento developer guide

The portable C++17 SDK provides a cooperative node, local descriptor registry, lifecycle hooks, typed subjects and controlled command dispatch. The Linux desktop library exposes passive and controlled motor endpoints through opaque C handles. Python calls that same shared library with ctypes and uses generated PyCyphal classes.

## Run the examples

From the repository root on Debian or Ubuntu with the [build dependencies](../README.md) installed, run

```sh
./tools/setup.sh
./tools/test.sh
./build/typed_example
./tools/vcan.sh
./tools/live.py 1000
.venv/bin/python examples/python/desktop.py
```

The C++ example runs in memory. Keep vcan0 isolated from hardware bridges for the desktop examples. The live script runs the controller and simulated motor node, then checks Python filtering, error propagation and the C-to-Python exchange. The example node IDs must be unused on that bus.

Generate the JavaDoc-style C and C++ reference and Python module documentation with `./tools/docs.sh` after building. Install `doxygen` with apt if unavailable. Open `build/docs/html/index.html` for the native APIs or `build/docs/html/bento.html` for Python. The source comments are in [node.hpp](../core/include/bento/node.hpp), [runtime.hpp](../core/include/bento/runtime.hpp), [transport.hpp](../core/include/bento/transport.hpp) and [desktop.h](../core_linux/include/bento/desktop.h).

## C++17

Link the CMake target `bento_core` and include `<bento/node.hpp>`. Start with [typed.cpp](../examples/cpp/typed.cpp). A `Node<10, 2, 3>` holds ten descriptors, two incoming subjects and three outgoing streams. Size the separate O1Heap arena for queued frames and RX sessions. Each subscription consumes additional static memory. A subscription per motor is unnecessary when motors share a subject.

1. Supply a monotonic microsecond clock, unique nonzero boot nonce provider and nonblocking frame adapters. The fixed nonce and clock in the example are for deterministic testing only.
2. Keep the aligned arena, callback objects, contexts and device timer array alive for the node lifetime. All lifecycle hooks except on_update are required. The invalidate hook must discard stale targets and cancel pending work synchronously. Flush queued commands on invalidation.
3. Register descriptors and incoming subjects before begin(). A device ID identifies one device across profiles. An enumeration index is a separate zero-based position. Use devices().at(index) or devices().find(id). Names occupy up to 48 bytes.
4. Check each registration and the outcome of begin(). Call spin() frequently from one thread. The default budget is eight frames in each direction per call. Watch bus.counters, bus.memory(), rejected_commands and last_rejection. A successful publish means the transfer entered the queue. Deadlines are absolute monotonic microseconds.
5. The SDK keeps one callback per received subject. A filter of `{10, 2}` selects node 10 and device 2, delivering a singleton batch. The default accepts all named sources and all entries. Copy any data retained beyond the callback. Do not reenter the node from callbacks.

### Controlled targets

Use commands() for motor and I/O targets. Every controlled timer must match a local descriptor and registered command profile. Example for a velocity-only device with a locally chosen limit, using a previously constructed controlled node and application-owned variables

```cpp
auto accept = [&](const bento::MessageContext&, const bento::msg::MotorCommand& cmd) {
    for (std::size_t i = 0; i < cmd.motors.count; ++i) {
        const auto& t = cmd.motors.elements[i];
        if (t.mode != 2 || std::abs(t.value) > local_limit) return false;
    }
    latest = cmd;
    return true;
};
if (!node.device(1, bento::Profile::Motor, "axis", 1U << 1) ||
    !node.commands<bento::msg::MotorCommand>(accept)) return false;
```

The SDK validates batch shape, unique IDs, finite values, profile capabilities, source, destination, generation and all device deadlines. The application must validate its own ranges and mode transitions before mutating anything. Returning false leaves every watchdog unchanged. Partial batches refresh only listed devices. Authorization uses the runtime’s local grant. The application must connect service calls to the authority methods and provide its own group policy. See [the test node](../benchmarks/node.hpp) for acquisition and activation RPCs.

## Linux C interface

Link `bento_desktop` and include `<bento/desktop.h>`. [desktop.c](../examples/c/desktop.c) publishes a simulated rail voltage. The ABI uses serialized DSDL buffers and an opaque pointer. No C++ object layout crosses the boundary. All status functions return zero or negative errno. Check bento_open() for NULL and read errno on failure. Install callbacks before bento_begin(), then pump bento_spin() and finally call bento_close(). Callback data is borrowed. The caller owns callback context until close. TX lifetime is relative in microseconds.

## Python

Setup registers the in-tree package and generated types in the project virtual environment. Rebuild after editing DSDL or port configuration. Run setup again if the checkout moves. The binding is Linux-only and currently loads `build/libbento_desktop.so` from this checkout.

```python
from bento import Node, motor

with Node(42) as viewer:
    viewer.subscribe(motor.State_0_2, lambda ctx, msg: print(ctx.source, msg),
                     source=41, device=10)
    viewer.begin()
    viewer.spin()
```

Call spin() repeatedly in your event loop. Python callbacks run after native dispatch and can retain the decoded message. Use a context manager or close() explicitly. A missing interface raises OSError. Queue pressure raises BlockingIOError. Invalid payloads raise OSError or a PyCyphal validation exception. The [complete Python example](../examples/python/desktop.py) creates a publisher too.

| Subject | Python class under bento | C++ alias under bento::msg |
|---|---|---|
| node.status | node.Status_0_1 | Status |
| motor.state | motor.State_0_2 | MotorState |
| motor.command | motor.Command_0_2 | MotorCommand |
| imu.state | imu.State_0_1 | ImuState |
| battery.state | battery.State_0_1 | BatteryState |
| power.state | power.State_0_1 | PowerState |
| io.state | io.State_0_1 | IoState |
| io.command | io.Command_0_1 | IoCommand |

The passive bento.Node uses the example bindings for subscriptions and publication. Sending a command does not create a grant. C++ callers can override numeric subject IDs when binding streams. Keep bindings consistent across the deployment.

## Service endpoints

After running `./tools/virtual-setup.sh`, import `Endpoint` from `bento.endpoint`. Supply the node ID, interface, name, UUID, generated device descriptors and optional motor model. Call begin once and spin frequently. Each spin answers discovery and lifecycle requests and returns decoded responses as (peer, port, transfer ID, response) tuples. Match responses to the ID returned by request. Read status for a native snapshot, use maintenance for local transitions, and schedule heartbeat and status publication in the application.

A controlled motor model supplies synchronous commit(batch) and invalidate() callbacks. Validate local constraints before changing any target. Returning false rejects the batch without refreshing timers. Invalidation clears all outputs immediately. These two callbacks run inside native dispatch, so avoid blocking or calling the endpoint from either callback. See the [motor implementation](../lab/virtual_nodes/motor/__init__.py) and [controller](../lab/virtual_nodes/controller/__init__.py).
