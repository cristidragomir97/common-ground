"""Motor bank with bounded acceleration and a simple supply-current model."""
from dataclasses import dataclass
import random

from bento import motor
from ..common import VirtualNode, descriptor, integer, number


@dataclass
class Shaft:
    position: float = 0
    velocity: float = 0
    current: float = 0
    mode: int = 0
    target: float = 0
    stalled: bool = False


def clamp(x, limit):
    return min(limit, max(-limit, x))


class MotorBank(VirtualNode):
    """Simulate one to sixteen independent shafts in a single Bento batch."""
    controlled = True
    commands = "stall ID on|off"

    def __init__(self, c):
        count = integer(c["motor_count"], 1, 16)
        integer(c["startup_ms"], 100, 60000)
        integer(c["watchdog_ms"], 10, 60000)
        if not isinstance(c["devices"], list):
            raise ValueError("Expected a device list")
        entries = c["devices"] or [{"id": i+1, "name": f"M{i+1}"} for i in range(count)]
        modes = c["modes"]
        if not isinstance(modes, list) or not modes or set(modes) - {"position", "velocity"}:
            raise ValueError("Invalid motor modes")
        self.caps = 0x700 | int("position" in modes) | (2 if "velocity" in modes else 0)
        self.devices = [descriptor(d["id"], d["name"], 1, self.caps) for d in entries]
        self.shafts = {d.device_id: Shaft() for d in self.devices}
        if len(entries) != count or len(self.shafts) != count:
            raise ValueError("Expected one unique device per motor")
        self.vmax = number(c["max_velocity"], 0.001)
        self.accel = number(c["max_acceleration"], 0.001)
        self.tau = number(c["response_time"], 0.001)
        self.load = number(c["load"], 0, 1)
        self.noise = number(c["encoder_noise"], 0)
        self.low, self.high = map(number, c["position_limits"])
        if not self.low < self.high or not self.low <= 0 <= self.high:
            raise ValueError("Position limits must include zero")

    def commit(self, batch):
        """Check all local constraints before committing any target."""
        for t in batch.motors:
            if t.mode == 1 and not self.low <= t.value <= self.high:
                return False
            if t.mode == 2 and abs(t.value) > self.vmax:
                return False
        for t in batch.motors:
            s = self.shafts[t.device_id]
            s.mode, s.target = t.mode, t.value
        return True

    def invalidate(self):
        for s in self.shafts.values():
            s.mode = s.target = s.velocity = s.current = 0

    def update(self, dt):
        for s in self.shafts.values():
            desired = (s.target - s.position) / self.tau if s.mode == 1 else s.target
            desired = clamp(desired, self.vmax)
            a = clamp((desired - s.velocity) / self.tau, self.accel / (1 + self.load))
            s.velocity = 0 if s.stalled else s.velocity + a * min(dt, self.tau)
            position = s.position + dt * s.velocity
            s.position = min(self.high, max(self.low, position))
            if s.position != position:
                s.velocity = 0
            s.current = (0.05 + self.load * abs(s.velocity) + 2 * abs(a) / self.accel) if s.mode else 0

    def publish(self, now):
        self.bus.publish(motor.State_0_2(motors=[
            motor.Sample_0_1(device_id=i, mode=s.mode, valid=7,
                             position_rad=s.position + random.gauss(0, self.noise),
                             velocity_rad_s=s.velocity, current_a=s.current)
            for i, s in self.shafts.items()]))

    def command(self, args):
        match args:
            case ["stall", device, state] if state in ("on", "off"):
                self.shafts[int(device)].stalled = state == "on"
                return "ok"
        return super().command(args)

    def preview(self):
        return {"motors": [{"device_id": i, "stalled": s.stalled, "load": self.load}
                           for i, s in self.shafts.items()]}
