# Bento Lab

Lab runs a Flask and Socket.IO server with the native Bento Python bindings. The permanent Lab card represents one shared controller per virtual interface. The gallery starts independent [IMU and motor bank processes](virtual_nodes/README.md). Their commands and measurements travel over SocketCAN.

## Start

Use Python 3.11+, Git, Node.js 22.12+ and the [Debian dependencies](../README.md). From the repository root, use the project environment for both the SDK and Flask.

```sh
./scripts/setup.sh
./scripts/build.sh
./scripts/virtual-setup.sh
.venv/bin/python -m pip install -e lab/backend
./scripts/vcan.sh
(cd lab/frontend && npm ci && npm run build)
./scripts/lab.sh
```

Open [Lab on localhost](http://127.0.0.1:5000). Run one backend process without an auto-reloader. For frontend development run `cd lab/frontend && npm run dev` in another terminal. Vite proxies /api and /socket.io to port 5000. Binding Vite to 0.0.0.0 also exposes these controls to clients on the network. Lab has no authentication. Use a trusted development network and an isolated vcan0 without hardware bridges.

## Try it

1. Allow three seconds for Lab to check for another controller. On virtual CAN it claims #0 only when the bus check succeeds. On collision it switches to Monitor. Silent or disconnected controllers cannot be detected ahead of time. Stop a standalone controller before enabling Lab control. Physical interfaces support passive capture only.
2. Open **+** and add Motor bank and IMU. The defaults are #21 and #12. View each node's Settings, Terminal and Monitor. Start, stop and restart affect the local process. Saving changed settings restarts a running simulation. Release owned banks first.
3. Select the motor bank and click **Acquire**, then **Activate** within 15 seconds. The controller initially publishes disabled targets. Open Message composer, select Velocity, enter 1 rad/s for M1, choose Periodic at 20 Hz and send. Inspect motor feedback in Monitor. Stop the stream, deactivate and release. A single shot sends one batch before resuming disabled targets. Omitted motors are disabled.
4. Use the Lab terminal for `peers`, `discover 21`, `acquire 21`, `activate 21`, `sine 21 0.5 0.25`, `stop 21`, `deactivate 21` and `release 21`. Wait for each RPC reply. Use the IMU terminal for `mode rotation` or change the simulated conditions in Monitor.
5. The analyzer shows reassembled transfers on the last CAN frame in Decoded view. Raw view includes individual fragments. Pause to freeze the rolling 300-frame buffer and export filtered CSV. Choose **Max bitrate** in Bus overview to rescale the percentage and last 60 seconds of load for this interface. The browser remembers the choice. The estimate divides payload plus 70 overhead bits per frame by the selected capacity. Values above 100% indicate excess demand. This single-rate approximation does not model separate CAN FD arbitration and data phases or configure the interface. Virtual CAN has no physical arbitration. TX counts frames from the active Lab controller.

Each motion stream belongs to a connected browser session. The client refreshes a lease twice a second. Disconnecting or missing refreshes for two seconds switches the affected banks to disabled targets. This does not release ownership. The native motor watchdog handles controller process loss. These are development tools for simulation.

## Multiple motor banks

Each motor bank gets a sender tab automatically. Acquire and activate each bank separately. Switch tabs to edit another bank while the first is sending. Each tab keeps its own draft, mode and rate for the current browser session. **Sending** marks running streams. **Stop** affects only the selected bank. A bank can run one command stream at a time.

## Motor sweep

Acquire and activate a motor bank, then select **Sweep** in the message composer. Set each motor’s minimum and maximum angle in radians. All included motors follow the same sinusoidal cycle, starting at their range midpoint and moving toward the maximum. Omitted motors are disabled. The default range is −0.5 to +0.5 rad at 0.25 Hz (four seconds per cycle). Choose a periodic update rate of at least ten times the cycle frequency. **Start sweep** streams position commands until **Stop** or browser session expiry.

## Workspace and API

Lab saves interfaces, settings, virtual definitions and card positions to `lab/backend/local/workspace.json` by default. Override with `BENTO_WORKSPACE`. Restarting restores managed nodes stopped, with no grants, targets or active streams. Stop Lab with Ctrl+C to close sockets and child processes.

- GET /api/interfaces, /api/nodes?interface=vcan0, /api/gallery, /api/messages/types and /api/workspace expose current data.
- POST /api/nodes accepts a JSON object with interface and kind (motor or imu). Use the returned uid for /api/nodes/{uid}/start, stop or restart. PUT /api/nodes/{uid} updates settings. DELETE /api/nodes/{uid} removes a managed node. Supply the interface in the JSON body.
- POST /api/interfaces and DELETE /api/interfaces/{name} attach and detach active Linux CAN devices. PUT /api/workspace changes one card position. Settings and process changes save automatically.
- The [live adapter](frontend/src/data/live.ts) uses Socket.IO operation acknowledgements and bounded workspace batches at 10 Hz. The motor command composer uses the current controller grant. HTTP transmissions also require a live Socket.IO session ID and lease. The controller validates authority and constructs the outgoing command. Physical serial terminals and hardware actuation are outside this build.

## Verify

Stop the running backend and other nodes first. Reserve node IDs 0, 12, 21 and 119 on isolated vcan0. From the repository root run

```sh
./scripts/test.sh
./scripts/virtual.sh test
(cd lab && ../.venv/bin/python -m unittest -v backend.test_lab)
(cd lab/frontend && npm run build)
```

Backend tests cover duplicate #0, protected process controls, discovery, authority, transmission, loss of a session, simulated IMU input, process restart and restoration of a temporary workspace.
