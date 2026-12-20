#pragma once
#include <ddsm_ctrl.h>
#include "ddsm_feedback.hpp"

namespace module {
constexpr char name[] = "mod_ddsm";
constexpr char implementation[] = "org.bento.ddsm115";
constexpr uint32_t capabilities = 0x0202; // Velocity, including idle feedback.
constexpr uint8_t accepted_mode = 2;
constexpr uint32_t slot = 5000;
constexpr float rpm_to_rad = 6.28318530718F / 60;
constexpr float limit = 30 * rpm_to_rad;

// The pinned Waveshare helper dispatches 0x64 to ddsm210_fb even on a 115.
// Retain its packet writer and CRC; validate both response paths here.
class Wheels : public DDSM_CTRL {
    uint8_t expected = 0;
    bool valid = false;
    int read115() {
        const auto start = micros();
        while (pSerial->available() < 10)
            if (uint32_t(micros() - start) >= 4500)
                return -1;
        uint8_t bytes[10];
        for (auto &b : bytes)
            b = pSerial->read();
        valid = feedback.parse(*this, bytes, expected);
        return valid ? 1 : -1;
    }
    int ddsm115_fb() override { return read115(); }
    int ddsm210_fb() override { return read115(); }

  public:
    Feedback feedback{};
    bool transfer(uint8_t id, bool drive, int rpm = 0) {
        expected = id;
        valid = false;
        clear_ddsm_buffer();
        if (drive)
            ddsm_ctrl(id, rpm, 0);
        else
            ddsm_get_info(id);
        return valid;
    }
};
Wheels wheels;
bool enabled[MOTOR_COUNT]{};
void open() {
    Serial1.begin(DDSM_BAUDRATE);
    wheels.pSerial = &Serial1;
    wheels.set_ddsm_type(TYPE_DDSM115);
}
bool disable(uint8_t id) {
    if (!wheels.transfer(id, true, 0))
        return false;
    enabled[id - 1] = false;
    return true;
}
bool probe(uint8_t id) {
    // Refuse the wrong operating mode instead of reprogramming a motor.
    return wheels.transfer(id, false) && disable(id);
}
bool exchange(uint8_t id, const bento_motor_Target_0_1 &t, bento_motor_Sample_0_1 &s) {
    auto &on = enabled[id - 1];
    if (!wheels.transfer(id, t.mode || on, t.mode ? lroundf(t.value / rpm_to_rad) : 0))
        return false;
    on = t.mode != 0;
    s.velocity_rad_s = wheels.feedback.rpm * rpm_to_rad;
    s.valid = 2;
    return true;
}
} // namespace module
