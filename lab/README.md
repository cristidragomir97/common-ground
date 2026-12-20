# Bento / Lab

Lab is a desktop-first, interactive UI prototype. All interfaces, nodes, traffic, terminal responses and transmissions are local mock data. Nothing opens a CAN interface, serial port or node process. Reloading resets the workspace.

The [standalone virtual nodes](virtual_nodes/README.md) use the actual Bento protocol on virtual CAN. The frontend still uses its mock adapter.

## Frontend

Use Node.js 22.12+ and npm. From the repository root, install the locked dependencies once and start Vite.

```sh
cd lab/frontend
npm ci
npm run dev
```

Open the local URL printed by Vite, normally http://localhost:5173. Subsequent runs need only `npm run dev`. No Python server, hardware, ROS or elevated privileges are needed. The frontend bundles its fonts and icons locally.

Run `npm run build` for the TypeScript check and production bundle. Use `npm run preview` to serve the built `dist/` locally.

## Try the workspace

- **Topology** opens on vcan0 with the full graph visible. Bus overview sits on the left. Click the floating **+** at the bottom right of the canvas to open the searchable node gallery. Click a template or drag it onto the canvas. Drag cards, pan on the canvas, or use the zoom and fit controls. Cards list subdevices with their local IDs. Click the colored count to collapse or expand the list, and scroll longer lists inside the card. Click a node to open Settings and Terminal in the right panel. Escape dismisses the gallery or panel. The right edge of each virtual node has Delete, Start/Stop and Details controls, in that order. Right-click for Restart. Try assigning a duplicate node ID. Type `help`, `info`, `status` or `clear` in the mock terminal.
- **Interfaces** are shared across tabs. Click the interface badge or Add interface to manage mock buses. Choose can0 to see read-only discovery and a simulated USB serial terminal. Physical interfaces are representations only. Estimated load is illustrative.
- **Bus analyzer** shows a rolling 300-row capture. Pause, filter by node, subject or CAN ID, inspect a row, switch to raw presentation or export the filtered rows as CSV. Clear pauses capture. Resume starts filling it again. The hex bytes and decoded values are independent examples.
- **Message composer** supports editable motor batches and scalar or vector examples. Send once or start a periodic local timer at 1–100 Hz. The timer continues across tabs until Stop or an interface change. History retains the latest 80 sends. Raw encoding is deliberately unavailable.

## Optional backend

The FastAPI scaffold runs independently with Python 3.10+. From the repository root, use a separate virtual environment.

```sh
cd lab/backend
python3 -m venv .venv
.venv/bin/python -m pip install -e .
.venv/bin/python -m uvicorn app.main:app --host 127.0.0.1 --port 8000
```

The only route is `GET /health`. Verify with `curl http://127.0.0.1:8000/health`. It returns `{"status":"ok"}`. The frontend makes no requests to this service.

## Integration boundary

[Source](frontend/src/data/source.ts) defines UI-facing types. [The mock adapter](frontend/src/data/mock/index.ts) owns the in-memory workspace, events, capture stream, terminal sessions and timer. Its [fixtures](frontend/src/data/mock/fixtures.ts) are illustrative. [The shell](frontend/src/main.tsx) creates the adapter and passes it to the three views. Replace that adapter when native integration is ready. Derive wire types and identifiers from the Bento stack at that point.

The frontend uses React, TypeScript, Vite, React Flow and xterm.js. The Python health scaffold and UI have no build dependency on the repository’s C++ SDK.
