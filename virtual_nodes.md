# Bento Lab — Backend & Virtual Nodes v0.1

## 1. Architecture

Bento Lab is a functional development environment for creating, monitoring, configuring and experimenting with Bento networks. The backend is a lightweight Python application using Flask. Virtual nodes are implemented in Python, run independently, and communicate over SocketCAN using the actual Bento protocol.

```mermaid
flowchart TD
    UI[Bento Lab · React / TypeScript] <--> API[Flask · REST + WebSocket]
    API --> PM[Node Manager]
    API --> BM[Bus Manager]
    API --> TM[Terminal Manager]
    PM --> Controller
    PM --> Motor
    PM --> IMU
    Controller[Controller] <--> CAN
    Motor[Motor bank] <--> CAN
    IMU[IMU] <--> CAN
    BM <--> CAN[SocketCAN · vcan0 / can0]
```

- Python virtual nodes are independent processes.
- The backend manages their execution but does not implement their behaviour.
- Nodes communicate through CAN, not through the backend.
- Lab is both a network observer and an interactive development tool.
- Virtual and physical nodes use the same wire protocol.
- No ROS dependency, database, authentication, message broker or external infrastructure.
- Reuse the existing protocol implementation and generated message definitions. Do not introduce a second incompatible implementation.
- This is the implementation target: the existing frontend has mock data, and there is no real backend yet.

## 2. Backend

| Component | Implementation |
|---|---|
| HTTP API | Flask |
| Real-time communication | Flask-SocketIO |
| Process management | Python subprocess |
| CAN access | SocketCAN |
| Physical terminals | pySerial |
| Virtual terminals | Process stdin/stdout |
| Persistence | JSON |
| Frontend | Existing Bento Lab |
| Protocol | Existing Bento library via Python bindings |

Suggested repository structure (adapt as needed):

```text
lab/
├── frontend/
├── backend/
│   ├── app.py
│   ├── api/
│   │   ├── interfaces.py
│   │   ├── nodes.py
│   │   ├── messages.py
│   │   └── workspaces.py
│   ├── services/
│   │   ├── bus_manager.py
│   │   ├── node_manager.py
│   │   ├── terminal_manager.py
│   │   └── workspace_manager.py
│   └── protocol/
│       └── adapter.py
└── virtual_nodes/
    ├── common/
    ├── controller/
    ├── motor/
    └── imu/
```

| Service | Responsibility |
|---|---|
| Bus manager | Connect to interfaces, capture frames, decode transfers, discover nodes and calculate traffic statistics |
| Node manager | Discover available virtual implementations, spawn processes, stop and restart them |
| Terminal manager | Access virtual stdin/stdout and physical USB serial |
| Workspace manager | Save and restore topology, interfaces and virtual node configurations |
| Protocol adapter | Expose existing Bento functionality to Python |

The backend does not run as a mandatory controller. Passive monitoring must remain possible without claiming a controller identity. Bind to localhost by default; physical transmission must be explicitly enabled.

## 3. Virtual node interface

Every virtual node consists of:

- A Python implementation, with independently runnable entry point.
- A manifest describing its capabilities and configuration.
- A local configuration file.
- A standard terminal interface.
- A simulated hardware model.
- An optional local visualization output.

Example gallery manifest:

```json
{
  "type": "motor_bank",
  "name": "Motor bank",
  "icon": "motor",
  "entrypoint": "virtual_nodes.motor",
  "description": "Configurable multi-motor controller",
  "preview": "motor_bank",
  "defaults": {
    "motor_count": 6,
    "publish_rate_hz": 100
  }
}
```

The gallery is populated dynamically from manifests. Adding a virtual node should not require modifying the backend's process management logic.

Suggested Python API (illustrative, adapt to SDK):

```python
class VirtualMotorBank(VirtualNode):

    def on_init(self):
        self.motors = create_motors(self.config)

    def on_activate(self):
        self.enable_outputs()

    def on_deactivate(self, reason):
        self.stop_motors()

    def on_restart(self, reason):
        self.clear_targets()

    def on_update(self, dt):
        self.update_motor_model(dt)
        self.publish_motor_state()

    def preview(self):
        return self.motor_snapshot()
```

The existing master state machine remains authoritative. Virtual node implementations provide application behaviour through callbacks rather than directly modifying lifecycle state. Use existing local console commands, configured ports, device descriptors and generated codecs. Use monotonic time and keep simulated outputs separate from targets.

## 4. Virtual node implementations

Version 0.1 includes only the motor bank, IMU and primary controller.

### 4.1 Motor bank

Simulates a controller managing one or more motors.

**Configuration:** motor count; individual device IDs and names; supported control modes; maximum velocity and acceleration; position limits; motor response time; simulated load and encoder noise; publication frequency.

**Behaviour:** position and velocity control initially; gradual acceleration and deceleration; simulated inertia and current consumption; position integration; simulated motor stalls; actual Bento watchdog, authority and lifecycle behaviour.

**CAN interface:** subscribe to `motor.command`, publish `motor.state`, advertise devices through existing discovery services. Use the existing target format rather than inventing additional fields or control modes.

**Topology card**

```text
┌────────────────────────────────┐
│ ◇ #21    Arm / 6 motors        │
│          ● Active              │
│                                │
│  M1  M2  M3  M4  M5  M6        │
│  ━●  ●━  ━●  ●━  ━●  ●━        │
│                                │
│  6 motors          100 Hz      │
└────────────────────────────────┘
```

For single-motor and dual-motor configurations, use rotating shaft indicators driven by measured position. Larger motor banks should use compact gauges.

### 4.2 IMU

Simulates an inertial measurement unit.

**Configuration:** publication frequency, initial orientation, noise level, motion amplitude/frequency, operating mode.

**Operating modes:** stationary, oscillating, continuous rotation, manually controlled orientation.

**Behaviour:** simulated acceleration, angular velocity, normalized orientation quaternion, coherent measurements using the existing coordinate convention.

**CAN interface:** publish `imu.state`.

**Topology card**

```text
┌────────────────────────────────┐
│ ◎ #12    IMU                   │
│          ● Active              │
│                                │
│       ╲────────╲               │
│        ╲________╲              │
│                                │
│ Roll 12.4°        Pitch  −3.1° │
└────────────────────────────────┘
```

Miniature animated attitude indicator. Detailed acceleration and gyroscope plots belong in the inspector.

### 4.3 Controller

A minimal virtual controller for testing Bento networks without ROS.

**Behaviour:** primary controller identity, node ID 0; heartbeats; explicit acquisition and activation of controlled nodes; periodic command publications; configurable test patterns; deactivation and release of controlled nodes.

**Test patterns:** constant velocity, fixed position, sinusoidal position, manual setpoints.

Use the existing authority and lifecycle mechanisms. No automatic motion on startup; no supervisor or backup-controller policy in this implementation.

**Topology card**

```text
┌────────────────────────────────┐
│ ▣ #0     Controller            │
│          ● Active              │
│                                │
│  ╱╲    ╱╲    ╱╲    ╱╲           │
│ ╱  ╲__╱  ╲__╱  ╲__╱  ╲          │
│                                │
│  Sinusoidal position · 100 Hz  │
│  Controlled nodes: 2           │
└────────────────────────────────┘
```

## 5. Live visualization architecture

Two distinct sources of information:

**Protocol telemetry.** Actual CAN traffic: motor position/velocity, IMU orientation/acceleration, node lifecycle, heartbeat and bus traffic. The backend decodes this information for both physical and virtual nodes.

**Virtual hardware output.** Local simulated device state not necessarily published on CAN: internal motor load, simulated stalls and IMU noise settings.

Each virtual node can expose a lightweight local preview stream, separate from its configuration terminal and CAN transport.

Example:

```json
{
  "instance_id": "arm-demo",
  "type": "motor_bank",
  "data": {
    "motors": [
      {"device_id": 1, "stalled": false},
      {"device_id": 2, "stalled": true}
    ]
  }
}
```

The backend forwards snapshots to the frontend. A separate local pipe or simple snapshot mechanism is sufficient. Do not mix structured previews into terminal stdout.

**Do not introduce new CAN messages to support UI visualizations.**

Render cards at approximately 10–20 Hz rather than attempting to display every received frame. Stopped, disconnected or stale nodes must cease presenting their data as live. Preserve the existing dark Lab design, profile colors, compact cards and process affordances.

## 6. Backend API

| Method | Endpoint | Purpose |
|---|---|---|
| GET | `/api/interfaces` | List available CAN interfaces |
| POST | `/api/interfaces` | Attach an interface |
| DELETE | `/api/interfaces/{id}` | Detach an interface |
| GET | `/api/nodes` | List discovered and managed nodes |
| GET | `/api/gallery` | List virtual node types |
| POST | `/api/nodes` | Spawn a virtual node |
| DELETE | `/api/nodes/{id}` | Remove a virtual node |
| POST | `/api/nodes/{id}/start` | Start process |
| POST | `/api/nodes/{id}/stop` | Stop process |
| POST | `/api/nodes/{id}/restart` | Restart process |
| GET | `/api/messages/types` | Available message definitions |
| POST | `/api/messages/send` | Transmit a typed message |
| POST | `/api/messages/periodic` | Start periodic transmission |
| DELETE | `/api/messages/periodic/{id}` | Stop periodic transmission |
| GET | `/api/workspace` | Retrieve workspace |
| PUT | `/api/workspace` | Save workspace |

Managed virtual nodes use a local instance identifier distinct from their CAN node ID, since different interfaces may contain identical node IDs. Do not use a raw client-supplied executable string to spawn processes; resolve known manifests and pass validated arguments.

### Socket.IO events

```text
node.discovered
node.updated
node.removed
node.preview

bus.frame
bus.transfer
bus.metrics

terminal.output
terminal.input

transmission.updated
```

Batch high-frequency bus events and bound all capture buffers. Do not send an individual WebSocket event for every motor measurement at kilohertz rates. Terminal commands address explicit local sessions. Periodic sends must be cancellable, use valid protocol identities and respect controller authority; the composer must not silently impersonate another running node.

## 7. Node inspector

Retain Settings and Terminal tabs and introduce a third:

| Tab | Purpose |
|---|---|
| Settings | Identity, update rates, local configuration and process controls |
| Terminal | Direct stdin/stdout or USB serial interaction |
| Monitor | Detailed live telemetry, visualization and virtual hardware controls |

Monitor includes simulated conditions such as motor stalls, IMU rotation and sensor noise. Persistent device provisioning still follows the local configuration interface. No configuration writes over CAN.

## 8. Workspace persistence

A workspace is a JSON file containing interfaces, virtual node definitions, per-instance configuration references, topology positions and optional message composer presets.

Do not persist running processes, controller grants, active actuator states or stale motor targets. This lets users distribute complete demonstration networks alongside articles and launch them directly in Bento Lab.

## 9. Implementation order

1. Python virtual node base and protocol adapter.
2. Flask backend and SocketCAN integration.
3. Motor bank and IMU.
4. Connect existing Lab topology and analyzer to real backend data.
5. Controller and message composer integration.
6. Live previews and Monitor inspector.
7. Workspace persistence.

If Python bindings are not implemented, they are an integration prerequisite, not something to silently replace with mocked wire behaviour. Use the actual repository's message definitions and SDK as authority; sample API names and visual data in this document are illustrative.

## 10. Acceptance

- Standalone virtual node processes work without Flask or a browser.
- A real vcan0 test demonstrates controller commands, motor feedback, IMU telemetry, discovery, network capture, node state transitions and watchdog handling.
- The frontend can spawn/stop/restart managed nodes, inspect real traffic, use local terminals, compose valid messages and show live previews.
- Replacing the frontend's mock adapter does not require redesigning the views.
- Stopping a node or losing telemetry produces visibly stopped or stale previews.
- Save/restore does not restore authority or active motor commands.
- Document startup, configs and tests; distinguish model-only tests from actual CAN/runtime integration.

Not in scope: ROS, supervisor/handover, physical-to-virtual bridging, physical hardware drivers, production deployment, authentication, new wire contracts or full physics simulation.

**Bento Lab observes a simulation; it is not the simulation itself.** You should be able to close Lab entirely, launch the same Python nodes from a terminal, connect a real Renesas board to the network and have everything behave according to the same protocol.
