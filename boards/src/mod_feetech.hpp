#pragma once
#include <SMS_STS.h>

namespace module {
constexpr char name[] = "mod_feetech";
constexpr char implementation[] = "org.bento.feetech";
constexpr uint32_t capabilities = 0x3301; // Position commands, position/speed/voltage/temperature.
constexpr uint8_t accepted_mode = 1;
constexpr uint32_t slot = 1500;
constexpr float tick = 6.28318530718F / 4096;
constexpr float limit = 1.0F; // radians either side of the calibrated midpoint
SMS_STS servo(0, 1);
bool enabled[MOTOR_COUNT]{};

void open() {
    Serial1.begin(1000000);
    servo.pSerial = &Serial1;
    servo.IOTimeOut = 2;
}

bool disable(uint8_t id) {
    if (!servo.EnableTorque(id, 0) || servo.getState() || servo.readByte(id, SMS_STS_TORQUE_ENABLE) != 0 ||
        servo.getState())
        return false;
    enabled[id - 1] = false;
    return true;
}

bool probe(uint8_t id) {
    return servo.readByte(id, SMS_STS_MODE) == 0 && !servo.getState() && disable(id);
}

bool exchange(uint8_t id, const bento_motor_Target_0_1 &t, bento_motor_Sample_0_1 &s) {
    auto &on = enabled[id - 1];
    if (t.mode) {
        // Load the target before enabling torque. Never reuse an earlier goal.
        const int pos = 2048 + lroundf(t.value / tick);
        if (!servo.WritePosEx(id, pos, 300, 10) || servo.getState())
            return false;
        if (!on && (!servo.EnableTorque(id, 1) || servo.getState()))
            return false;
        on = true;
    } else if (on && !disable(id))
        return false;
    if (servo.FeedBack(id) < 0 || servo.getState())
        return false;
    const int pos = servo.ReadPos(-1);
    if (pos < 0 || pos > 4095)
        return false;
    s.position_rad = (pos - 2048) * tick;
    s.velocity_rad_s = servo.ReadSpeed(-1) * tick;
    s.voltage_v = servo.ReadVoltage(-1) * 0.1F;
    s.temperature_k = servo.ReadTemper(-1) + 273.15F;
    s.valid = 0x33;
    return true;
}
} // namespace module
