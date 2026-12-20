"""One controller, passive capture socket and set of managed processes per interface."""

import json
import math
import time
import uuid
from collections import deque

from bento.endpoint import Endpoint
from virtual_nodes.common import STATES, integer, label, number
from virtual_nodes.controller import Controller

from .capture import Capture, stamp
from .process import GALLERY, MODELS, Child


def position(i):
    return {"x": (i % 3 + 3 * (i // 6)) * 278, "y": i // 3 % 2 * 260}


def check_position(p):
    return {k: number(p[k]) for k in ("x", "y")}


class Network:
    def __init__(self, link, directory, saved):
        self.name = link["ifname"]
        self.virtual = link.get("linkinfo", {}).get("info_kind") == "vcan"
        self.directory = directory
        self.capture = Capture(self.name)
        self.events = deque(maxlen=80)
        self.output = deque(maxlen=100)
        self.history = deque(maxlen=50)
        self.children = {}
        self.settings = saved or {
            "nodes": {},
            "positions": {},
            "name": "Bento Lab",
            "rate": 100,
            "heartbeat": 1,
            "uuid": str(uuid.uuid4()),
            "controller": self.virtual,
        }
        for uid, item in self.settings["nodes"].items():
            self.children[uid] = Child(
                directory / (str(uuid.UUID(uid)) + ".json"), self.name, item["kind"]
            )
        self.control = None
        self.wait = time.monotonic() + 3
        self.leases = {}
        self.retry = {}
        self.sent = 0
        self.log("Listening on " + self.name)

    def log(self, text, warning=False):
        self.events.appendleft({"time": stamp(), "text": text, "warning": warning})

    def terminal(self, uid, value):
        self.output.append(
            {"uid": uid, "line": value if isinstance(value, str) else json.dumps(value)}
        )

    def close(self):
        self.disable()
        for child in self.children.values():
            child.stop()
        self.capture.socket.close()

    def disable(self, reason=None):
        if self.control:
            self.control.bus.close()
            self.capture.last.pop(0, None)
            for key in list(self.capture.values):
                if key[0] == 0:
                    del self.capture.values[key]
            self.control = None
        self.leases.clear()
        if reason:
            self.settings["controller"] = False
            self.log(reason, True)

    def enable(self, now):
        if not self.virtual or now - self.capture.last.get(0, -10) < 3:
            self.disable(
                "Monitoring only · node #0 already present or physical interface"
            )
            return
        c = Controller({})
        c.emit = self.result
        c.attach(
            Endpoint(
                0,
                self.name,
                self.settings["name"],
                uuid.UUID(self.settings["uuid"]),
                [],
            )
        )
        c.bus.begin()
        self.control = c
        self.start = self.publish = self.heartbeat = self.status = now
        self.log("Bento Lab · controller #0 online")

    def result(self, result):
        self.terminal("lab", result)
        if "error" in result or "state" in result:
            self.log(
                f"#{result['peer']} · " + str(result.get("state", result.get("error"))),
                "error" in result,
            )

    def tick(self, sessions):
        now = time.monotonic()
        self.capture.poll(now, bool(self.control))
        for uid, child in self.children.items():
            child.poll(lambda line, uid=uid: self.terminal(uid, line))
        if not self.control and self.settings["controller"] and now >= self.wait:
            self.enable(now)
        c = self.control
        if not c:
            return
        c.replies(c.bus.spin(), now)
        for peer, (sid, rate, due) in list(self.leases.items()):
            if peer not in c.patterns or now - sessions.get(sid, -10) > 2:
                self.cancel(peer)
                self.log(f"#{peer} · Command stream ended")
        for peer in c.peers:
            if (
                peer not in c.inventory
                and peer not in c.pending
                and self.retry.get(peer, 0) < now
            ):
                c.command(["discover", str(peer)])
                self.retry[peer] = now + 3
        if now >= self.heartbeat:
            c.bus.heartbeat(int(now - self.start))
            self.heartbeat = now + 0.95 / self.settings["heartbeat"]
        if now >= self.status:
            c.bus.publish(c.bus.status)
            self.status = now + 0.2
        for peer in list(c.patterns):
            if peer in self.leases:
                sid, rate, due = self.leases[peer]
                if now >= due:
                    c.publish_peer(peer, now)
                    if rate:
                        self.leases[peer] = (
                            sid,
                            rate,
                            max(now + 0.5 / rate, due + 1 / rate),
                        )
                    else:
                        self.cancel(peer)
            elif now >= self.publish:
                c.publish_peer(peer, now)
        if now >= self.publish:
            self.publish = max(
                now + 0.5 / self.settings["rate"],
                self.publish + 1 / self.settings["rate"],
            )

    def cancel(self, peer):
        self.leases.pop(peer, None)
        if self.control and peer in self.control.patterns:
            self.control.patterns[peer] = ("stop",)

    def require(self):
        if not self.control:
            raise ValueError("Monitor mode · controller unavailable")
        return self.control

    def command(self, uid, line, sid):
        if (
            not isinstance(line, str)
            or not line.strip()
            or len(line) > 512
            or not line.isprintable()
        ):
            raise ValueError("Enter one command")
        args = line.split()
        if uid != "lab":
            # Provisioning belongs to the validated workspace settings.
            if args[0] not in (
                "help",
                "node",
                "status",
                "device",
                "stall",
                "mode",
                "orient",
                "noise",
                "maintenance",
                "exit",
            ):
                raise ValueError("Use Settings for provisioning and process controls")
            self.children[uid].send(line)
            return
        c = self.require()
        if line in ("help", "status", "info"):
            self.terminal(uid, c.commands if line == "help" else c.preview())
            return
        peer = int(args[1]) if len(args) > 1 else None
        motion = args[0] in ("velocity", "position", "sine", "manual")
        if motion and peer in self.leases and self.leases[peer][0] != sid:
            raise ValueError("Another session controls this stream")
        result = c.command(args)
        if motion:
            self.leases[peer] = sid, self.settings["rate"], 0
        elif args[0] in ("stop", "deactivate", "release"):
            self.cancel(peer)
        self.terminal(uid, result)

    def compose(self, message, rate, sid):
        c = self.require()
        if (
            not isinstance(message, dict)
            or not isinstance(message.get("motors"), list)
            or len(message["motors"]) > 16
        ):
            raise ValueError("Expected a motor command batch")
        peer = integer(message["target"], 1, 127)
        integer(rate, 0, 100)
        if (
            message["source"] != 0
            or message["subject"] != "motor.command"
            or peer not in c.patterns
        ):
            raise ValueError("Acquire and activate this motor bank first")
        if peer in c.pending:
            raise ValueError("Lifecycle request pending")
        if peer in self.leases:
            raise ValueError("Stop the existing stream first")
        sweep = message["mode"] == "Sweep"
        mode = {"Position": 1, "Velocity": 2, "Sweep": 1}[message["mode"]]
        if sweep:
            frequency = number(message["frequency_hz"], 0.01, 10)
            if rate < 10 * frequency:
                raise ValueError("Sweep requires at least 10 updates per cycle")
        targets = {}
        inventory = c.inventory[peer]["devices"]
        for row in message["motors"]:
            i = integer(row["id"], 1, 255)
            if i in targets or i not in inventory or not inventory[i]["caps"] & mode:
                raise ValueError("Unsupported mode or device")
            if sweep:
                low, high = number(row["minimum"]), number(row["maximum"])
                if low >= high:
                    raise ValueError("Minimum must be below maximum")
                targets[i] = (low, high)
            else:
                targets[i] = mode, number(row[message["mode"].lower()])
        if not targets:
            raise ValueError("Select devices")
        for item in self.settings["nodes"].values():
            cfg = item["config"]
            if cfg["node_id"] == peer and item["kind"] == "motor":
                if rate and 1000 / rate >= cfg["watchdog_ms"]:
                    raise ValueError("Rate too low for the motor watchdog")
                for first, v in targets.values():
                    if sweep:
                        number(first, *cfg["position_limits"])
                        number(v, *cfg["position_limits"])
                        if math.pi * frequency * (v-first) > cfg["max_velocity"]:
                            raise ValueError("Sweep exceeds motor velocity limit")
                    elif mode == 1:
                        number(v, *cfg["position_limits"])
                    else:
                        number(v, -cfg["max_velocity"], cfg["max_velocity"])
        c.patterns[peer] = (("sweep", targets, frequency, time.monotonic())
                            if sweep else ("manual", targets))
        self.leases[peer] = sid, rate, 0
        self.history.appendleft({"time": stamp(), "message": message, "rate": rate})
        self.log(f"motor.command → #{peer} · " + (f"{rate} Hz" if rate else "single"))

    def busy(self, skip=None):
        ids = {
            x["config"]["node_id"]
            for uid, x in self.settings["nodes"].items()
            if uid != skip
        }
        ids.update(i for i, t in self.capture.last.items() if time.monotonic() - t < 3)
        return ids

    def spawn(self, kind, at):
        if at is not None:
            at = check_position(at)
        if not self.virtual or kind not in GALLERY:
            raise ValueError("Choose a virtual node on vcan")
        cfg = GALLERY[kind]["defaults"].copy()
        ids = self.busy()
        if cfg["node_id"] in ids:
            cfg["node_id"] = next((i for i in range(1, 128) if i not in ids), None)
        if not cfg["node_id"]:
            raise ValueError("No free node IDs")
        uid = cfg["uuid"] = str(uuid.uuid4())
        cfg["name"] = GALLERY[kind]["name"]
        self.children[uid] = Child(self.directory / (uid + ".json"), self.name, kind)
        self.settings["nodes"][uid] = {"kind": kind, "config": cfg}
        occupied = self.settings["positions"]
        if not at:
            at = next(
                position(i)
                for i in range(1, 512)
                if position(i) not in occupied.values()
            )
        occupied[uid] = check_position(at)
        self.act(uid, "Start")
        return uid

    def act(self, uid, action):
        if uid not in self.children:
            raise ValueError("Only managed simulations have process controls")
        child = self.children[uid]
        cfg = self.settings["nodes"][uid]["config"]
        if action in ("Stop", "Restart", "Delete"):
            child.stop()
            peer = cfg["node_id"]
            self.cancel(peer)
            if self.control:
                self.control.forget(peer)
                self.control.inventory.pop(peer, None)
                self.control.peers.pop(peer, None)
                self.control.pending.pop(peer, None)
                self.retry.pop(peer, None)
            self.capture.last.pop(peer, None)
            for key in list(self.capture.values):
                if key[0] == peer:
                    del self.capture.values[key]
        if action == "Delete":
            del self.children[uid], self.settings["nodes"][uid]
            self.settings["positions"].pop(uid, None)
            child.path.unlink(missing_ok=True)
        elif action in ("Start", "Restart"):
            child.start(cfg)
        elif action != "Stop":
            raise ValueError("Invalid process action")
        self.log(f"{cfg['name']} · {action}")

    def configure(self, uid, d):
        name = label(d["name"].strip())
        rate = integer(d["rate"], 1, 250)
        if uid == "lab":
            control = d["controller"]
            if type(control) is not bool or (control and not self.virtual):
                raise ValueError("Physical interfaces are read-only")
            heartbeat = integer(d["heartbeat"], 1, 5)
            if rate < 5:
                raise ValueError("Use at least 5 Hz for the default watchdog")
            if control != self.settings["controller"]:
                self.disable()
                self.wait = time.monotonic() + 3
            if self.control:
                self.control.bus.name = name.encode()
            self.settings.update(
                name=name, rate=rate, heartbeat=heartbeat, controller=control
            )
            self.log("Controller settings saved")
            return
        child = self.children[uid]
        cfg = self.settings["nodes"][uid]["config"]
        peer = integer(d["id"], 1, 127)
        if peer != cfg["node_id"] and peer in self.busy(uid):
            raise ValueError("Node ID already in use")
        new = dict(cfg, name=name, node_id=peer, publish_rate_hz=rate)
        if child.kind == "motor":
            new["motor_count"] = integer(d["amount"], 1, 16)
        MODELS[child.kind](new)
        if self.control and cfg["node_id"] in self.control.grants:
            raise ValueError("Release the bank before changing its settings")
        running = bool(child.p)
        if running:
            self.act(uid, "Stop")
        cfg.update(new)
        if running:
            self.act(uid, "Start")

    def nodes(self):
        now = time.monotonic()
        cap, c, cfg = self.capture, self.control, self.settings
        mode = "Controller" if c else "Checking" if cfg["controller"] else "Monitor"
        lab = {
            "uid": "lab",
            "id": 0 if c else -1,
            "kind": "controller",
            "role": "lab",
            "name": cfg["name"],
            "state": "Operational",
            "lifecycle": mode,
            "controller": cfg["controller"],
            "rate": cfg["rate"],
            "heartbeat": cfg["heartbeat"],
            "amount": 0,
            "subdevices": [],
            "position": cfg["positions"].get("lab", position(0)),
            "preview": c.preview() if c else {},
            "telemetry": cap.telemetry(0, now) if c else {},
        }
        nodes = [lab]
        managed = {item["config"]["node_id"]: uid for uid, item in cfg["nodes"].items()}
        peers = list(managed)
        peers.extend(
            i
            for i, t in cap.last.items()
            if now - t < 3 and i not in managed and i != 0
        )
        if not c and now - cap.last.get(0, -10) < 3:
            peers.append(0)
        for peer in peers:
            uid = managed.get(peer, f"remote-{peer}")
            child = self.children.get(uid)
            item = cfg["nodes"].get(uid, {})
            local = item.get("config", {})
            running = child is None or child.p is not None
            telemetry = cap.telemetry(peer, now) if running else {}
            status = telemetry.get("node.status", {})
            state = status.get("state")
            life = (
                STATES[state]
                if state in range(len(STATES))
                else "Stale"
                if running
                else "Stopped"
            )
            inv = c.inventory.get(peer, {}) if c and running else {}
            kind = item.get("kind") or (
                "motor"
                if "motor.state" in telemetry
                else "imu"
                if "imu.state" in telemetry
                else "controller"
                if peer == 0
                else "generic"
            )
            descriptors = [
                {
                    "id": i,
                    "name": d["name"],
                    "type": "Motor" if d["profile"] == 1 else "Sensor",
                    "caps": d["caps"],
                }
                for i, d in inv.get("devices", {}).items()
            ]
            nodes.append(
                {
                    "uid": uid,
                    "id": peer,
                    "kind": kind,
                    "role": "managed" if child else "remote",
                    "name": local.get("name") or inv.get("name") or f"Node {peer}",
                    "state": "Operational" if running else "Stopped",
                    "lifecycle": life,
                    "owner": status.get("owner_node_id", 255),
                    "owned": bool(c and peer in c.grants),
                    "deactivated": bool(c and peer in c.deactivated),
                    "amount": local.get("motor_count", 1),
                    "rate": local.get("publish_rate_hz", 0),
                    "subdevices": descriptors,
                    "position": cfg["positions"].get(uid, position(len(nodes))),
                    "preview": child.preview
                    if child and child.p and now - child.seen < 1
                    else {},
                    "telemetry": telemetry,
                }
            )
        lab["amount"] = len(nodes) - 1
        return nodes

    def snapshot(self):
        cap = self.capture
        nodes = self.nodes()
        mode = nodes[0]["lifecycle"]
        frames = [r for r in cap.frames if r["key"] > self.sent]
        self.sent = cap.total
        output = list(self.output)
        self.output.clear()
        return {
            "name": self.name,
            "virtual": self.virtual,
            "nodes": nodes,
            "events": list(self.events),
            "frames": frames,
            "metrics": cap.metrics.copy(),
            "total": cap.total,
            "output": output,
            "history": list(self.history),
            "periodic": list(self.leases),
            "mode": mode,
        }
