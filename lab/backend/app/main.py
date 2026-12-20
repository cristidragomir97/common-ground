"""Single-process Bento Lab server. All SDK operations share one serialized event loop."""

import atexit
import json
import os
import signal
import subprocess
import sys
import threading
import time
from pathlib import Path

from flask import Flask, jsonify, request
from flask_socketio import SocketIO
from virtual_nodes.common import save

from .network import Network, check_position
from .process import GALLERY, LAB


def links():
    data = json.loads(subprocess.check_output(["ip", "-j", "-d", "link", "show"]))
    return {
        i["ifname"]: i
        for i in data
        if i.get("link_type") == "can" and "UP" in i["flags"]
    }


class Manager:
    def __init__(self, path):
        self.path = path
        self.lock = threading.RLock()
        self.sessions = {}
        self.networks = {}
        self.closed = False
        self.saved = json.loads(path.read_text()) if path.exists() else {}
        available = links()
        for name in self.saved or (
            ["vcan0"] if "vcan0" in available else list(available)[:1]
        ):
            if name in available:
                self.attach(name, available)

    def attach(self, name, available):
        if name in self.networks or name not in available:
            raise ValueError("Choose an existing, up, unattached CAN interface")
        net = Network(
            available[name], self.path.parent / "instances", self.saved.get(name)
        )
        self.networks[name] = net
        self.saved[name] = net.settings

    def close(self):
        with self.lock:
            self.closed = True
            for net in self.networks.values():
                net.close()
            self.networks.clear()

    def loop(self, io):
        next_update = 0
        while not self.closed:
            snapshots = None
            with self.lock:
                for net in self.networks.values():
                    try:
                        net.tick(self.sessions)
                    except (OSError, ValueError, RuntimeError) as e:
                        net.disable(str(e))
                if self.sessions and time.monotonic() >= next_update:
                    next_update = time.monotonic() + 0.1
                    snapshots = [net.snapshot() for net in self.networks.values()]
            if snapshots is not None:
                io.emit("workspace", snapshots)
            time.sleep(0.001)

    def apply(self, name, action, data, sid=None):
        with self.lock:
            uid = data.get("uid")
            if action == "attach":
                self.attach(name, links())
            else:
                net = self.networks[name]
                if action == "detach":
                    net.close()
                    del self.networks[name], self.saved[name]
                elif action == "spawn":
                    uid = net.spawn(data["kind"], data.get("position"))
                elif action == "process":
                    net.act(uid, data["action"])
                elif action == "move":
                    if uid not in {"lab", *net.children}:
                        raise ValueError("Unknown managed instance")
                    net.settings["positions"][uid] = check_position(data["position"])
                elif action == "save":
                    net.configure(uid, data)
                elif action == "terminal":
                    if time.monotonic() - self.sessions.get(sid, -10) > 2:
                        raise ValueError("Connect a live session first")
                    net.command(uid, data["line"], sid)
                elif action == "send":
                    if time.monotonic() - self.sessions.get(sid, -10) > 2:
                        raise ValueError("Connect a live session first")
                    net.compose(data["message"], data["rate"], sid)
                elif action == "stop":
                    for peer in list(net.leases):
                        if data.get("peer", peer) == peer:
                            net.cancel(peer)
                elif action == "clear":
                    net.history.clear()
                else:
                    raise ValueError("Unknown operation")
            if action in ("attach", "detach", "save", "spawn", "move", "process"):
                save(self.path, self.saved)
            return {"uid": uid}


def create(path):
    manager = Manager(path)
    app = Flask(
        __name__, static_folder=str(LAB / "frontend" / "dist"), static_url_path=""
    )
    app.config["MAX_CONTENT_LENGTH"] = 65536
    io = SocketIO(app, async_mode="threading", max_http_buffer_size=65536, logger=False)

    @app.get("/")
    def index():
        return app.send_static_file("index.html")

    @app.get("/health")
    def health():
        return {"status": "ok"}

    @app.get("/api/gallery")
    def gallery():
        return jsonify(GALLERY)

    @app.get("/api/interfaces")
    def interfaces():
        return jsonify(
            [
                {
                    "name": n,
                    "virtual": l.get("linkinfo", {}).get("info_kind") == "vcan",
                    "attached": n in manager.networks,
                }
                for n, l in links().items()
            ]
        )

    @app.get("/api/workspace")
    def workspace():
        with manager.lock:
            return jsonify(manager.saved)

    @app.get("/api/nodes")
    def nodes():
        with manager.lock:
            return jsonify(manager.networks[request.args["interface"]].nodes())

    @app.get("/api/messages/types")
    def types():
        return jsonify(["motor.command"])

    @app.errorhandler(AttributeError)
    @app.errorhandler(IndexError)
    @app.errorhandler(KeyError)
    @app.errorhandler(ValueError)
    @app.errorhandler(TypeError)
    @app.errorhandler(OSError)
    def invalid(e):
        return jsonify(error=str(e)), 400

    @app.route("/api/interfaces", methods=["POST"])
    @app.route("/api/interfaces/<name>", methods=["DELETE"])
    @app.route("/api/nodes", methods=["POST"])
    @app.route("/api/nodes/<uid>", methods=["DELETE", "PUT"])
    @app.route("/api/nodes/<uid>/<operation>", methods=["POST"])
    @app.route("/api/messages/send", methods=["POST"])
    @app.route("/api/messages/periodic", methods=["POST"])
    @app.route("/api/messages/periodic/<int:peer>", methods=["DELETE"])
    @app.put("/api/workspace")
    def change(name=None, uid=None, operation=None, peer=None):
        data = request.get_json(silent=True) or {}
        if not isinstance(data, dict):
            raise TypeError("Expected an object")
        name = name or data["interface"]
        sid = data.get("session")
        if request.path.startswith("/api/interfaces"):
            action = "attach" if request.method == "POST" else "detach"
        elif request.path.startswith("/api/nodes"):
            action = (
                "spawn" if not uid else "save" if request.method == "PUT" else "process"
            )
            if uid:
                data.update(uid=uid, action=(operation or "delete").capitalize())
        elif request.path == "/api/workspace":
            action = "move"
        elif peer is not None:
            action = "stop"
            data["peer"] = peer
        else:
            action = "send"
            if request.path.endswith("/send"):
                data["rate"] = 0
        return manager.apply(name, action, data, sid)

    @io.on("connect")
    def connect(auth=None):
        with manager.lock:
            manager.sessions[request.sid] = time.monotonic()

    @io.on("lease")
    def lease():
        with manager.lock:
            if request.sid in manager.sessions:
                manager.sessions[request.sid] = time.monotonic()

    @io.on("disconnect")
    def disconnect(reason=None):
        with manager.lock:
            manager.sessions.pop(request.sid, None)

    @io.on("operation")
    def operate(data):
        try:
            return manager.apply(data["interface"], data["op"], data, request.sid)
        except (
            ValueError,
            TypeError,
            KeyError,
            IndexError,
            OSError,
            AttributeError,
            OverflowError,
        ) as e:
            return {"error": str(e)}

    return app, io, manager


if __name__ == "__main__":
    path = Path(
        os.environ.get("BENTO_WORKSPACE", LAB / "backend" / "local" / "workspace.json")
    )
    app, io, manager = create(path)
    atexit.register(manager.close)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    io.start_background_task(manager.loop, io)
    try:
        io.run(
            app,
            host="127.0.0.1",
            port=int(os.environ.get("BENTO_PORT", "5000")),
            allow_unsafe_werkzeug=True,
            use_reloader=False,
        )
    finally:
        manager.close()
