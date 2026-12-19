"""Publish ten simulated observations and select motor 10 over isolated vcan0."""
from time import monotonic, sleep
from common_ground import Node, motor

with Node(41) as source, Node(42) as viewer:
    viewer.subscribe(motor.State_0_2, lambda ctx, msg: print(ctx, msg), source=41, device=10)
    viewer.begin()
    source.begin()
    source.publish(motor.State_0_2(motors=[
        motor.Sample_0_1(device_id=i, valid=2, velocity_rad_s=i/10) for i in range(1,11)
    ]))
    deadline = monotonic() + 1
    while monotonic() < deadline:
        source.spin()
        if viewer.spin():
            break
        sleep(0.001)
    else:
        raise TimeoutError("No matching observation on vcan0")
