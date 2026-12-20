#pragma once
#include <Wire.h>
#include <LSM6DSOXSensor.h>

namespace module {
constexpr unsigned count = 1;
constexpr char name[] = "mod_imu";
constexpr char implementation[] = "org.bento.imu";
constexpr auto profile = bento::Profile::Imu;
constexpr uint32_t capabilities = 3; // Acceleration and angular velocity only.
constexpr uint32_t period = 10000;
using State = bento::msg::ImuState;
State state{};
uint8_t address;
float acceleration_scale, angular_scale;

void open() {
    Wire.begin();
    Wire.setClock(400000);
}

// The upstream Wire wrapper reports success even on short reads. Read the
// sample as one checked burst, using the scales configured by the ST driver.
bool read(uint8_t reg, uint8_t *bytes, uint8_t length) {
    Wire.beginTransmission(address);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(address, length) != length)
        return false;
    for (unsigned i = 0; i < length; ++i) {
        const int value = Wire.read();
        if (value < 0)
            return false;
        bytes[i] = value;
    }
    return true;
}

bool init() {
    for (auto addr : {LSM6DSOX_I2C_ADD_H, LSM6DSOX_I2C_ADD_L}) {
        address = addr >> 1;
        uint8_t id = 0;
        if (!read(LSM6DSOX_WHO_AM_I, &id, 1) || id != LSM6DSOX_ID)
            continue;
        LSM6DSOXSensor sensor(&Wire, addr);
        if (sensor.begin() || sensor.Enable_X() || sensor.Enable_G() || sensor.Set_X_ODR(104) ||
            sensor.Set_G_ODR(104) || sensor.Get_X_Sensitivity(&acceleration_scale) ||
            sensor.Get_G_Sensitivity(&angular_scale))
            return false;
        uint8_t ctrl[3];
        return read(LSM6DSOX_CTRL1_XL, ctrl, 3) && (ctrl[0] >> 4) == 4 && (ctrl[1] >> 4) == 4 &&
               (ctrl[2] & 0x44) == 0x44;
    }
    return false;
}

bool sample() {
    uint8_t bytes[12];
    if (!read(LSM6DSOX_OUTX_L_G, bytes, sizeof bytes))
        return false;
    state.sensors.count = 1;
    auto &s = state.sensors.elements[0];
    s.device_id = 1;
    s.valid = 3;
    for (unsigned i = 0; i < 3; ++i) {
        const auto gyro = int16_t(bytes[2 * i] | (bytes[2 * i + 1] << 8));
        const auto accel = int16_t(bytes[2 * i + 6] | (bytes[2 * i + 7] << 8));
        s.acceleration_m_s2[i] = accel * acceleration_scale * 0.00980665F;      // mg
        s.angular_velocity_rad_s[i] = gyro * angular_scale * 0.00001745329252F; // mdps
    }
    return true;
}
bool stop() {
    return true;
}
void invalidate() {}
} // namespace module
