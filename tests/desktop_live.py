"""Run only on the isolated virtual bus checked by scripts/live.py."""
import gc
from pathlib import Path
import subprocess
from time import monotonic, sleep
import unittest

from common_ground import Node, motor, power


def pump(node):
    deadline = monotonic() + 1
    while monotonic() < deadline:
        if node.spin():
            return
        sleep(0.001)
    raise TimeoutError("Expected a matching observation")


class Desktop(unittest.TestCase):
    def test_c_to_python(self):
        seen = []
        with Node(45) as listener:
            listener.subscribe(power.State_0_1, lambda ctx, m: seen.append((ctx.source,m)), source=44)
            listener.begin()
            subprocess.run([Path(__file__).resolve().parents[1] / "build/c_example"],check=True)
            pump(listener)
        self.assertEqual(seen[0][0],44)
        self.assertEqual(seen[0][1].rails[0].voltage_v,12.5)

    def test_filters_and_errors(self):
        seen = []
        with Node(41) as source, Node(42) as viewer, Node(43) as other:
            viewer.subscribe(motor.State_0_2,lambda ctx,m: seen.append((ctx,m)),source=41,device=10)
            gc.collect()
            with self.assertRaises(OSError):
                viewer.subscribe(motor.State_0_2,lambda *_: None)
            with self.assertRaises(OSError):
                viewer.subscribe(motor.Command_0_2,lambda *_: None)
            for n in (source,viewer,other):
                n.begin()
            with self.assertRaises(OSError):
                source.publish(motor.State_0_2())
            msg = motor.State_0_2(motors=[motor.Sample_0_1(device_id=i) for i in range(1,17)])
            other.publish(msg)
            other.spin()
            source.publish(motor.State_0_2(motors=[motor.Sample_0_1(device_id=1)]))
            source.publish(msg)
            source.spin()
            source.spin()
            pump(viewer)
            self.assertEqual(len(seen),1)
            ctx, result = seen[0]
            self.assertEqual(ctx.source,41)
            self.assertEqual([s.device_id for s in result.motors],[10])
        viewer.close()
        with self.assertRaises(OSError):
            viewer.spin()

    def test_exceptions(self):
        def fail(*_):
            raise RuntimeError("application error")
        with Node(46) as source, Node(47) as viewer:
            viewer.subscribe(motor.State_0_2,fail)
            viewer.begin()
            source.begin()
            source.publish(motor.State_0_2(motors=[motor.Sample_0_1(device_id=1)]))
            source.spin()
            with self.assertRaisesRegex(RuntimeError,"application error"):
                pump(viewer)


if __name__ == "__main__":
    unittest.main()
