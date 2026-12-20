"""Primary test controller with explicit grants and per-bank motion patterns."""
import math
import secrets
import time

from bento import node, motor
from bento.endpoint import IDENTITY, DEVICE, AUTHORITY, ACTION
from ..common import VirtualNode, emit, integer, number, STATES


class Controller(VirtualNode):
    """Discover devices over RPC and command only confirmed, locally acquired grants."""
    commands = ("peers, discover N, acquire N, activate N, velocity N V, position N P, "
                "sine N AMPLITUDE HZ, manual N ID position|velocity VALUE, "
                "stop N, deactivate N, release N")

    def __init__(self, c):
        self.emit = emit
        self.peers = {}
        self.inventory = {}
        self.pending = {}
        self.grants = {}
        self.deactivated = set()
        self.patterns = {}

    def attach(self, bus):
        super().attach(bus)
        bus.subscribe(node.Status_0_1, self.observe)

    def observe(self, ctx, status):
        peer = ctx.source
        if peer in self.peers and status.boot_nonce != self.peers[peer][0].boot_nonce:
            self.inventory.pop(peer, None)
            self.pending.pop(peer, None)
        self.peers[peer] = status, time.monotonic()
        if peer in self.grants and (status.owner_node_id != 0 or
                                    self.grants[peer] != (status.boot_nonce, status.generation)):
            self.forget(peer)

    def forget(self, peer):
        self.patterns.pop(peer, None)
        self.grants.pop(peer, None)
        self.deactivated.discard(peer)

    def invalidate(self):
        self.pending.clear()
        self.patterns.clear()
        self.grants.clear()
        self.deactivated.clear()

    def send(self, peer, port, **fields):
        tid = self.bus.request(peer, port, **fields)
        self.pending[peer] = (port, tid, time.monotonic()+0.75, fields)

    def replies(self, replies, now):
        for peer, (status, seen) in list(self.peers.items()):
            if now - seen > 1:
                self.forget(peer)
                self.inventory.pop(peer, None)
                self.pending.pop(peer, None)
                del self.peers[peer]
        for peer, (port, tid, deadline, fields) in list(self.pending.items()):
            if now > deadline:
                del self.pending[peer]
                self.emit({"peer": peer, "error": "RPC timeout"})
        for peer, port, tid, res in replies:
            if peer not in self.pending or self.pending[peer][:2] != (port, tid):
                continue
            fields = self.pending.pop(peer)[3]
            if res.result.code:
                self.emit({"peer": peer, "error": res.result.code})
                continue
            if port == IDENTITY:
                self.inventory[peer] = {"name": bytes(res.friendly_name).decode(errors="replace"),
                                        "count": res.device_count, "devices": {}}
            if port == DEVICE:
                d = res.device
                self.inventory[peer]["devices"][d.device_id] = {
                    "name": bytes(d.friendly_name).decode(errors="replace"),
                    "profile": d.profile, "caps": d.capabilities}
            if port in (IDENTITY, DEVICE):
                inv = self.inventory[peer]
                index = fields.get("index", -1) + 1
                if index < inv["count"]:
                    self.send(peer, DEVICE, index=index)
                else:
                    self.emit({"peer": peer, **inv})
                continue
            status = res.status
            self.peers[peer] = status, now
            if status.owner_node_id == 0 and status.boot_nonce == fields["boot_nonce"] and (
                    status.generation == fields["generation"]):
                self.grants[peer] = status.boot_nonce, status.generation
                if port == ACTION and fields["operation"] == node.Action_0_1.Request.DEACTIVATE:
                    self.deactivated.add(peer)
                else:
                    self.deactivated.discard(peer)
                if status.state == status.ACTIVE:
                    self.patterns[peer] = ("stop",)
            else:
                self.forget(peer)
            self.emit({"peer": peer, "state": STATES[status.state], "owner": status.owner_node_id})

    def command(self, args):
        if args == ["peers"]:
            return {i: STATES[s.state] for i, (s, _) in self.peers.items()}
        op, dest, *params = args
        peer = integer(int(dest), 1, 127)
        if peer in self.pending:
            raise ValueError("RPC pending")
        if op == "discover":
            if peer in self.grants:
                raise ValueError("Release before rediscovering")
            self.send(peer, IDENTITY)
            return "pending"
        if peer not in self.peers:
            raise ValueError("Waiting for fresh status")
        status = self.peers[peer][0]
        devices = self.inventory.get(peer, {}).get("devices", {})
        if op == "acquire":
            if not 1 <= len(devices) <= 16 or any(d["profile"] != 1 for d in devices.values()):
                raise ValueError("Discover a motor bank first")
            self.send(peer, AUTHORITY, operation=1, boot_nonce=status.boot_nonce,
                      generation=secrets.randbits(64) or 1)
            return "pending"
        if peer not in self.grants:
            raise ValueError("Acquire first")
        if op in ("activate", "deactivate", "release"):
            boot, grant = self.grants[peer]
            if op != "activate":
                self.patterns.pop(peer, None)
            self.send(peer, AUTHORITY if op == "release" else ACTION,
                      operation=1 if op == "activate" else 2, boot_nonce=boot, generation=grant)
            return "pending"
        if peer not in self.patterns:
            raise ValueError("Activate first")
        match args:
            case ["stop", _]:
                pattern = ("stop",)
            case ["velocity" | "position", _, value]:
                pattern = (op, number(float(value)))
            case ["sine", _, amp, hz]:
                pattern = (op, number(float(amp)), number(float(hz), 0, 100), time.monotonic())
            case ["manual", _, device, mode, value] if mode in ("position", "velocity"):
                i = int(device)
                if i not in devices:
                    raise ValueError("Unknown device")
                current = self.patterns[peer]
                targets = current[1].copy() if current[0] == "manual" else {}
                targets[i] = (1 if mode == "position" else 2, number(float(value)))
                pattern = ("manual", targets)
            case _:
                return super().command(args)
        self.patterns[peer] = pattern
        return "ok"

    def publish(self, now):
        for peer in self.patterns:
            self.publish_peer(peer, now)

    def publish_peer(self, peer, now):
        """Publish the confirmed active bank's current targets once."""
        pattern = self.patterns[peer]
        mode, value = 0, 0
        if pattern[0] in ("sine", "sweep"):
            wave = math.sin(math.tau * pattern[2] * (now-pattern[3]))
            if pattern[0] == "sine":
                mode, value = 1, pattern[1] * wave
        elif pattern[0] in ("position", "velocity"):
            mode, value = (1 if pattern[0] == "position" else 2), pattern[1]
        targets = []
        for device in self.inventory[peer]["devices"]:
            if pattern[0] == "manual":
                mode, value = pattern[1].get(device, (0, 0))
            elif pattern[0] == "sweep":
                mode, value = 0, 0
                if device in pattern[1]:
                    low, high = pattern[1][device]
                    mode, value = 1, low + (high-low) * (1+wave) / 2
            targets.append(motor.Target_0_1(device_id=device, mode=mode, value=value))
        self.bus.publish(motor.Command_0_2(destination_node_id=peer,
                         generation=self.grants[peer][1], motors=targets), ttl_us=50000)
    def preview(self):
        return {"owned": list(self.grants), "patterns": {k: v[0] for k, v in self.patterns.items()}}
