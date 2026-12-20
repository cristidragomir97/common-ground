"""Standalone simulation loop, configuration and local console."""
import argparse
import json
import math
import os
from pathlib import Path
import select
import subprocess
import sys
import tempfile
import time
import uuid

from bento import node
from bento.endpoint import Endpoint

STATES = ("INITIALIZING", "READY", "ACTIVE", "RESTARTING", "FAULT", "MAINTENANCE")


def number(x, low=-1e6, high=1e6):
    if type(x) not in (int, float) or not math.isfinite(x) or not low <= x <= high:
        raise ValueError(f"Expected a number in [{low}, {high}]")
    return x


def integer(x, low, high):
    if type(x) is not int:
        raise ValueError("Expected an integer")
    return number(x, low, high)


def label(name):
    if not isinstance(name, str) or not name or len(name.encode()) > 48 or "\0" in name:
        raise ValueError("Expected a name of 1–48 bytes")
    return name


def descriptor(device, name, profile, caps):
    return node.DeviceDescriptor_0_1(device_id=integer(device, 1, 255), profile=profile,
                                    friendly_name=label(name).encode(), capabilities=caps)


class VirtualNode:
    """One local device model. The native runtime alone owns lifecycle state."""
    devices = ()
    controlled = False
    commands = ""

    def attach(self, bus):
        self.bus = bus

    def replies(self, replies, now):
        pass

    def update(self, dt):
        pass

    def publish(self, now):
        raise NotImplementedError

    def preview(self):
        return {}

    def command(self, args):
        raise ValueError("Unknown command, try help")

    def invalidate(self):
        pass


def save(path, config):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile("w", dir=path.parent, delete=False) as f:
        json.dump(config, f, indent=2)
        f.flush()
        os.fsync(f.fileno())
    os.replace(f.name, path)


def emit(value):
    try:
        os.write(1, (json.dumps(value) + "\n").encode())
    except (BlockingIOError, BrokenPipeError):
        pass


class Console:
    """Read at most one bounded line per tick, including when piped."""
    def __init__(self):
        self.buffer = b""
        self.eof = False

    def read(self):
        if not self.eof and b"\n" not in self.buffer and select.select([0], [], [], 0)[0]:
            try:
                chunk = os.read(0, 4096)
                self.eof = not chunk
                self.buffer += chunk
            except BlockingIOError:
                pass
        if b"\n" in self.buffer:
            line, self.buffer = self.buffer.split(b"\n", 1)
            return line.decode(errors="replace").strip()
        if len(self.buffer) > 8192:
            self.buffer = b""
            emit({"error": "Line too long"})


def run(cls):
    """Load a manifest and local instance file, then run until quit or SIGINT."""
    folder = Path(sys.modules[cls.__module__].__file__).parent
    manifest = json.loads((folder / "manifest.json").read_text())
    parser = argparse.ArgumentParser(description=manifest["description"])
    parser.add_argument("--config", type=Path, default=folder.parent / "instances" / (folder.name + ".json"))
    parser.add_argument("--interface", default="vcan0")
    parser.add_argument("--preview-fd", type=int)
    args = parser.parse_args()
    # Restrict these simulations to Linux virtual CAN devices.
    interface = args.interface
    if not os.isatty(1):
        os.set_blocking(1, False)
    links = json.loads(subprocess.check_output(["ip", "-j", "-d", "link", "show"]))
    if not any(link["ifname"] == interface and link.get("linkinfo", {}).get("info_kind") == "vcan"
               for link in links):
        parser.error("Use a local virtual CAN interface such as vcan0")
    if args.preview_fd is not None:
        if args.preview_fd < 3:
            parser.error("Use a separate preview pipe")
        os.set_blocking(args.preview_fd, False)
    path = args.config
    original = json.loads(path.read_text()) if path.exists() else {}
    config = {**manifest["defaults"], "uuid": str(uuid.uuid4()), **original}

    def validate(c):
        if c.keys() != manifest["defaults"].keys() | {"uuid"}:
            raise ValueError("Unknown configuration field")
        if not isinstance(c["uuid"], str):
            raise ValueError("Expected UUID string")
        uuid.UUID(c["uuid"])
        label(c["name"])
        integer(c["node_id"], 0 if folder.name == "controller" else 1,
                0 if folder.name == "controller" else 127)
        number(c["publish_rate_hz"], 1, 500)
        return cls(c)

    console = Console()
    while True:
        model = validate(config)
        if config != original:
            save(path, config)
            original = config
        staged = config.copy()
        with Endpoint(config["node_id"], interface, config["name"], uuid.UUID(config["uuid"]),
                      model.devices, model if model.controlled else None,
                      config.get("watchdog_ms", 250), config.get("startup_ms", 15000)) as bus:
            model.attach(bus)
            bus.begin()
            start = previous = time.monotonic()
            publish = heartbeat = status_due = preview = start
            last = None
            emit({"ready": manifest["type"], "node_id": config["node_id"]})
            while True:
                replies = bus.spin()
                now = time.monotonic()
                status = bus.status
                model.replies(replies, now)
                key = (status.state, status.generation, status.owner_node_id, status.fault.code)
                if key != last or now >= status_due:
                    bus.publish(status)
                    last, status_due = key, now + 0.2
                if now >= heartbeat:
                    bus.heartbeat(int(now - start))
                    heartbeat = now + 0.95
                if status.state == status.ACTIVE:
                    model.update(min(now - previous, 0.05))
                previous = now
                if now >= publish and status.state in (status.READY, status.ACTIVE):
                    model.publish(now)
                    period = 1 / config["publish_rate_hz"]
                    publish = max(publish + period, now + period / 2)
                if args.preview_fd is not None and now >= preview:
                    preview = now + 1/15
                    data = {"instance_id": path.stem, "type": manifest["type"], "data": model.preview()}
                    try:
                        os.write(args.preview_fd, (json.dumps(data, separators=(",", ":")) + "\n").encode())
                    except BlockingIOError:
                        pass
                    except BrokenPipeError:
                        args.preview_fd = None
                line = console.read()
                if line:
                    try:
                        if line == "quit":
                            return
                        if line == "help":
                            emit(["status", "node info", "device list", "maintenance", "set KEY JSON",
                                  "save", "discard", "exit", "quit", model.commands])
                        elif line == "status":
                            emit({"state": STATES[status.state], "owner": status.owner_node_id,
                                  "generation": status.generation, **model.preview()})
                        elif line == "node info":
                            emit(staged)
                        elif line == "device list":
                            emit({d.device_id: bytes(d.friendly_name).decode() for d in model.devices})
                        elif line == "maintenance":
                            bus.maintenance(True)
                            model.invalidate()
                            emit("MAINTENANCE")
                        elif status.state == status.MAINTENANCE:
                            if line == "exit":
                                if staged != config:
                                    raise ValueError("Save or discard changes first")
                                if config != original:
                                    original = config
                                    break
                                bus.maintenance(False)
                            elif line == "discard":
                                staged = config.copy()
                            elif line == "save":
                                validate(staged)
                                save(path, staged)
                                config = staged.copy()
                            elif line.startswith("set "):
                                _, k, v = line.split(maxsplit=2)
                                if k not in config:
                                    raise ValueError("Unknown setting")
                                staged[k] = json.loads(v)
                            else:
                                raise ValueError("In maintenance, try help")
                            emit("ok")
                        else:
                            emit(model.command(line.split()))
                    except (ValueError, KeyError, TypeError, IndexError, OverflowError, OSError) as e:
                        emit({"error": str(e)})
                time.sleep(0.001)
