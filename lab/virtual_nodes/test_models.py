"""Model-only tests. No CAN traffic."""
import json
import math
from pathlib import Path
import unittest

from bento import motor
from .motor import MotorBank
from .imu import Imu


def defaults(name):
    return json.loads((Path(__file__).parent / name / "manifest.json").read_text())["defaults"]


class Models(unittest.TestCase):
    def test_batch_and_limits(self):
        for count in (1, 10, 16):
            bank = MotorBank(dict(defaults("motor"), motor_count=count))
            self.assertEqual(len(bank.devices), count)
        with self.assertRaises(ValueError):
            MotorBank(dict(defaults("motor"), motor_count=17))
        batch = motor.Command_0_2(motors=[motor.Target_0_1(device_id=1, mode=2, value=2),
                                          motor.Target_0_1(device_id=2, mode=1, value=90)])
        self.assertFalse(bank.commit(batch))
        self.assertEqual(bank.shafts[1].target, 0)
        batch.motors[1].value = 1
        self.assertTrue(bank.commit(batch))
        bank.update(.01)
        self.assertTrue(0 < bank.shafts[1].velocity <= .2)
        for _ in range(1000):
            bank.update(.01)
        self.assertAlmostEqual(bank.shafts[1].position, bank.high)
        self.assertAlmostEqual(bank.shafts[2].position, 1)
        bank.invalidate()
        self.assertTrue(all(s.mode == s.target == s.velocity == 0 for s in bank.shafts.values()))

    def test_imu(self):
        model = Imu(defaults("imu"))
        for mode in model.modes:
            model.command(["mode", mode])
            model.update(.3)
            sample = model.sample()
            self.assertAlmostEqual(math.hypot(*sample.orientation_xyzw), 1, places=6)
            self.assertAlmostEqual(math.hypot(*sample.acceleration_m_s2), 9.80665, places=5)
        model.command(["orient", "0", str(math.pi/2), "0"])
        self.assertAlmostEqual(model.sample().acceleration_m_s2[0], -9.80665, places=5)
