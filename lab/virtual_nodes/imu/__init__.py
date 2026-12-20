"""Z-up IMU at the rotation centre with body-frame specific force."""
from math import sin, cos, tau
import random

from bento import imu
from ..common import VirtualNode, descriptor, number


class Imu(VirtualNode):
    """Use roll, pitch and yaw in radians, applied as Rz Ry Rx."""
    commands = "mode stationary|oscillating|rotation|manual, orient R P Y, noise SIGMA"
    modes = ("stationary", "oscillating", "rotation", "manual")

    def __init__(self, c):
        self.devices = [descriptor(1, c["name"], 2, 7)]
        self.roll, self.pitch, self.yaw = map(number, c["orientation"])
        self.mode = c["mode"]
        if self.mode not in self.modes:
            raise ValueError("Invalid IMU mode")
        self.amplitude = number(c["amplitude"], 0, tau)
        self.rate = tau * number(c["frequency"], 0, 100)
        self.noise = number(c["noise"], 0, 100)
        self.elapsed = 0

    def update(self, dt):
        self.elapsed += dt

    def sample(self):
        r, p, y = self.roll, self.pitch, self.yaw
        phase = self.elapsed * self.rate
        omega = [0., 0., 0.]
        if self.mode == "oscillating":
            r += self.amplitude * sin(phase)
            omega[0] = self.amplitude * self.rate * cos(phase)
        elif self.mode == "rotation":
            y += phase
            omega = [self.rate * x for x in (-sin(p), cos(p)*sin(r), cos(p)*cos(r))]
        acc = [-sin(p), cos(p)*sin(r), cos(p)*cos(r)]
        sr, sp, sy = [sin(a/2) for a in (r, p, y)]
        cr, cp, cy = [cos(a/2) for a in (r, p, y)]
        return imu.Sample_0_1(device_id=1, valid=7,
            acceleration_m_s2=[random.gauss(9.80665*x, self.noise) for x in acc],
            angular_velocity_rad_s=[random.gauss(x, self.noise) for x in omega],
            orientation_xyzw=[sr*cp*cy-cr*sp*sy, cr*sp*cy+sr*cp*sy,
                              cr*cp*sy-sr*sp*cy, cr*cp*cy+sr*sp*sy])

    def publish(self, now):
        self.bus.publish(imu.State_0_1(sensors=[self.sample()]))

    def command(self, args):
        match args:
            case ["mode", mode] if mode in self.modes:
                self.mode, self.elapsed = mode, 0
            case ["orient", r, p, y]:
                self.roll, self.pitch, self.yaw = [number(float(x)) for x in (r, p, y)]
                self.mode = "manual"
            case ["noise", value]:
                self.noise = number(float(value), 0, 100)
            case _:
                return super().command(args)
        return self.preview()

    def preview(self):
        return {"mode": self.mode, "noise": self.noise}
