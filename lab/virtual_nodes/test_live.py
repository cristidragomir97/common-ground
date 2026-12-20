"""Three standalone processes and an independent CAN observer on isolated vcan0."""
import json
import os
from pathlib import Path
import select
import subprocess as sp
import sys
import uuid
import tempfile
import time
import unittest

from bento import imu, motor, node
from bento.endpoint import Endpoint, AUTHORITY


class Network(unittest.TestCase):
    def launch(self, name, **settings):
        path = self.directory / (name + ".json")
        path.write_text(json.dumps(settings))
        args = [sys.executable, "-m", "virtual_nodes." + name, "--config", str(path)]
        read, write = os.pipe()
        self.addCleanup(os.close, read)
        try:
            p = sp.Popen(args + ["--preview-fd", str(write)], pass_fds=(write,),
                         stdin=sp.PIPE, stdout=sp.PIPE, bufsize=0)
        finally:
            os.close(write)
        p.preview = read
        self.addCleanup(p.__exit__, None, None, None)
        self.addCleanup(p.kill)
        self.assertIn("ready", self.reply(p))
        return p

    def reply(self, process, command=None):
        if command:
            process.stdin.write((command + "\n").encode())
        self.assertTrue(select.select([process.stdout], [], [], 3)[0], command)
        raw = process.stdout.readline()
        self.assertTrue(raw, f"process exited during {command}")
        value = json.loads(raw)
        if value == "pending":
            return self.reply(process)
        self.assertNotIn("error", value, command)
        return value

    def wait_for(self, condition):
        until = time.monotonic() + 3
        while time.monotonic() < until:
            self.replies.extend(self.bus.spin())
            if condition():
                return
            time.sleep(.001)
        self.fail(f"Timed out waiting for CAN data: {self.latest}")

    def test_network(self):
        link = json.loads(sp.check_output(["ip", "-j", "-d", "link", "show", "vcan0"]))[0]
        self.assertEqual(link["linkinfo"]["info_kind"], "vcan")
        self.directory = Path(self.enterContext(tempfile.TemporaryDirectory()))
        bank = self.launch("motor", motor_count=10)
        sensor = self.launch("imu")
        primary = self.launch("controller")
        self.bus = self.enterContext(Endpoint(119, "vcan0", "Observer", uuid.uuid4(), []))
        self.replies = []
        self.latest = {}
        for cls, src in ((imu.State_0_1, 12), (motor.State_0_2, 21), (node.Status_0_1, 21)):
            self.bus.subscribe(cls, lambda ctx, msg: self.latest.update({type(msg): msg}), source=src)
        self.bus.begin()
        self.wait_for(lambda: len(self.latest) == 3)
        shafts = lambda: self.latest[motor.State_0_2].motors
        status = lambda: self.latest[node.Status_0_1]
        self.assertEqual(len(shafts()), 10)
        self.assertEqual(status().owner_node_id, 255)
        self.bus.request(21, AUTHORITY, operation=1, boot_nonce=status().boot_nonce, generation=32)
        self.wait_for(lambda: self.replies)
        self.assertEqual(self.replies.pop()[3].result.code, node.Result_0_1.UNAUTHORIZED)
        self.reply(sensor, "mode rotation")
        self.wait_for(lambda: self.latest[imu.State_0_1].sensors[0].angular_velocity_rad_s[2] > 1)
        self.assertEqual(self.reply(primary, "discover 12")["count"], 1)
        self.assertEqual(self.reply(primary, "discover 21")["count"], 10)

        def activate():
            self.assertEqual(self.reply(primary, "acquire 21")["owner"], 0)
            self.assertEqual(self.reply(primary, "activate 21")["state"], "ACTIVE")
            self.wait_for(lambda: status().state == 2 and all(s.mode == 0 for s in shafts()))

        activate()
        # A different publisher cannot command the bank even with the current generation.
        self.bus.publish(motor.Command_0_2(destination_node_id=21, generation=status().generation,
                         motors=[motor.Target_0_1(device_id=1, mode=2, value=6)]))
        first = shafts()
        self.wait_for(lambda: shafts() is not first)
        self.assertEqual(shafts()[0].mode, 0)
        self.reply(primary, "velocity 21 1")
        self.wait_for(lambda: all(s.velocity_rad_s > .25 for s in shafts()))
        self.reply(bank, "stall 1 on")
        self.wait_for(lambda: shafts()[0].velocity_rad_s == 0 and shafts()[1].velocity_rad_s > .25)
        self.reply(bank, "stall 1 off")
        self.reply(primary, "manual 21 2 position 0.5")
        self.wait_for(lambda: shafts()[0].mode == 0 and shafts()[1].mode == 1)
        self.reply(primary, "sine 21 1 0.5")
        self.wait_for(lambda: all(s.mode == 1 for s in shafts()))
        self.assertEqual(self.reply(primary, "deactivate 21")["state"], "READY")
        self.assertEqual(self.reply(primary, "release 21")["owner"], 255)
        self.wait_for(lambda: status().owner_node_id == 255)
        activate()
        self.reply(primary, "position 21 2")
        self.wait_for(lambda: all(s.velocity_rad_s > .1 for s in shafts()))
        primary.kill()
        primary.wait(timeout=2)
        self.wait_for(lambda: status().owner_node_id == 255 and status().state == 1
                      and all(s.mode == 0 and s.velocity_rad_s == 0 for s in shafts()))
        self.assertEqual(self.reply(bank, "maintenance"), "MAINTENANCE")
        self.reply(bank, 'set name "Bench"')
        self.reply(bank, "save")
        self.assertIn("ready", self.reply(bank, "exit"))
        self.assertEqual(self.reply(bank, "node info")["name"], "Bench")
        self.assertEqual(self.reply(bank, "status")["owner"], 255)
        self.assertTrue(select.select([bank.preview], [], [], 1)[0])
        snapshot = json.loads(os.read(bank.preview, 4096).splitlines()[0])
        self.assertEqual(len(snapshot["data"]["motors"]), 10)
