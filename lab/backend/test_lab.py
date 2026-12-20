"""Integration tests requiring an isolated vcan0 and unused IDs 0, 12 and 21."""

import tempfile
import time
import unittest
from pathlib import Path

from bento import Node, imu

from .app.main import create


class Lab(unittest.TestCase):
    def setUp(self):
        self.path = (
            Path(self.enterContext(tempfile.TemporaryDirectory())) / "workspace.json"
        )
        self.open()

    def open(self):
        app, self.io, self.manager = create(self.path)
        self.addCleanup(self.manager.close)
        self.client = app.test_client()
        self.session = self.io.test_client(app)
        self.addCleanup(self.session.disconnect)
        self.net = self.manager.networks["vcan0"]
        self.assertTrue(self.net.virtual)

    def operation(self, op, **args):
        return self.session.emit(
            "operation", dict(interface="vcan0", op=op, **args), callback=True
        )

    def send(self, op, **args):
        result = self.operation(op, **args)
        self.assertNotIn("error", result)
        return result["uid"]

    def until(self, condition, timeout=4):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            self.net.tick(self.manager.sessions)
            if condition():
                return
            time.sleep(0.002)
        self.fail(str(self.net.events))

    def test_controller_conflict(self):
        with Node(0) as other:
            other.begin()
            other.publish(imu.State_0_1(sensors=[imu.Sample_0_1(device_id=1)]))
            other.spin()
            self.net.wait = 0
            self.net.tick({})
            self.assertFalse(self.net.control)
            self.assertFalse(self.net.settings["controller"])

    def test_workspace(self):
        self.assertEqual(set(self.client.get("/api/gallery").json), {"motor", "imu"})
        for action in ("Delete", "Stop", "Restart"):
            self.assertIn("error", self.operation("process", uid="lab", action=action))
        self.assertIn("error", self.operation("spawn", kind="controller"))
        self.net.wait = 0
        bank = self.send("spawn", kind="motor")
        sensor = self.send("spawn", kind="imu")
        self.until(
            lambda: (
                len(self.net.nodes()[1]["subdevices"]) == 6
                and "imu.state" in self.net.nodes()[2]["telemetry"]
            )
        )
        self.assertTrue(any("motors" in r["fields"] for r in self.net.capture.frames))
        self.send("terminal", uid=sensor, line="mode rotation")
        self.until(lambda: self.net.nodes()[2]["preview"].get("mode") == "rotation")
        self.send("terminal", uid="lab", line="acquire 21")
        self.until(lambda: 21 in self.net.control.grants)
        self.send("terminal", uid="lab", line="activate 21")
        self.until(lambda: 21 in self.net.control.patterns)
        message = {
            "subject": "motor.command",
            "source": 0,
            "target": 21,
            "mode": "Velocity",
            "motors": [{"id": 1, "velocity": 1.5}],
        }
        self.assertIn(
            "error", self.operation("send", message=dict(message, source=12), rate=20)
        )
        self.session.emit("lease")
        self.send("send", message=message, rate=20)
        self.assertIn("error", self.operation("send", message=message, rate=20))

        def shaft():
            return self.net.nodes()[1]["telemetry"]["motor.state"]["motors"][0]

        self.until(lambda: shaft()["velocity_rad_s"] > 0.2)
        self.manager.sessions.update(dict.fromkeys(self.manager.sessions, 0))
        self.until(lambda: shaft()["mode"] == 0 and not self.net.leases)
        self.session.emit("lease")
        sweep = dict(message, mode="Sweep", frequency_hz=1,
                     motors=[{"id": 1, "minimum": -0.5, "maximum": 0.5}])
        for invalid, rate in [(sweep, 0), (sweep, 5),
                              (dict(sweep, motors=[{"id":1,"minimum":0,"maximum":7}]), 20)]:
            self.assertIn("error", self.operation("send", message=invalid, rate=rate))
        self.send("send", message=sweep, rate=50)
        self.until(lambda: shaft()["position_rad"] > 0.15)
        self.until(lambda: shaft()["position_rad"] < -0.15)
        self.assertEqual(self.net.nodes()[1]["telemetry"]["motor.state"]["motors"][1]["mode"],0)
        self.send("stop")
        self.until(lambda: shaft()["mode"] == 0 and not self.net.leases)
        self.send("terminal", uid="lab", line="deactivate 21")
        self.until(lambda: self.net.nodes()[1]["deactivated"])
        self.send("terminal", uid="lab", line="release 21")
        self.until(lambda: not self.net.nodes()[1]["owned"])
        self.assertFalse(self.net.nodes()[1]["deactivated"])
        self.send("move", uid="lab", position={"x": 42, "y": 10})
        self.send("process", uid=bank, action="Stop")
        self.assertFalse(self.net.nodes()[1]["telemetry"])
        self.send("process", uid=sensor, action="Restart")
        self.until(lambda: bool(self.net.children[sensor].preview))
        self.send("process", uid=sensor, action="Delete")
        self.manager.close()
        self.open()
        nodes = self.net.nodes()
        self.assertEqual(nodes[0]["position"]["x"], 42)
        self.assertEqual(nodes[1]["state"], "Stopped")
        self.assertFalse(self.net.leases)
        self.assertNotIn("generation", self.path.read_text())
