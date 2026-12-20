#include <bento/node.hpp>
#include "Arduino.h"
#include "motor_bank.hpp"

static bool corrupt = false;
static bool silent = false;
#ifdef MOD_FEETECH
static bool torque = false;
static int goal = -1;
size_t HardwareSerial::write(const uint8_t *bytes, size_t n) {
    out.insert(out.end(), bytes, bytes + n);
    if (out.size() < 4 || out.size() < 4u + out[3])
        return n;
    uint8_t checksum = 0;
    for (size_t i = 2; i < out.size(); ++i)
        checksum += out[i];
    assert(checksum == 255 && out[0] == 255 && out[1] == 255);
    const auto id = out[2], reg = out[5];
    const uint8_t len = out[4] == 2 ? out[6] : 0;
    std::vector<uint8_t> resp{255, 255, id, uint8_t(2 + len), 0};
    resp.resize(5 + len);
    if (out[4] == 3) {
        if (reg == 40) {
            torque = out[6];
            assert(!torque || goal >= 0);
        } else if (reg == 41)
            goal = out[7] + 256 * out[8];
    } else if (reg == 40)
        resp[5] = torque;
    else if (reg == 56) {
        resp[6] = 8; // centre
        resp[7] = 3;
        resp[8] = 128; // -3 ticks/s
        resp[11] = 74;
        resp[12] = 29;
    } else
        assert(reg == 33);
    uint8_t sum = 0;
    for (size_t i = 2; i < resp.size(); ++i)
        sum += resp[i];
    resp.push_back(uint8_t(~sum) ^ corrupt);
    if (!silent)
        in.insert(in.end(), resp.begin(), resp.end());
    out.clear();
    return n;
}
#else
static int rpm = 0;
static bool wrong_id = false, stuck = false;
size_t HardwareSerial::write(const uint8_t *bytes, size_t n) {
    assert(n == 10);
    uint8_t crc = 0;
    for (unsigned i = 0; i < 9; ++i)
        crc = module::wheels.crc8_update(crc, bytes[i]);
    assert(crc == bytes[9]);
    if (bytes[1] == 0x64)
        rpm = stuck ? 3 : int16_t((bytes[2] << 8) | bytes[3]);
    else
        assert(bytes[1] == 0x74);
    uint8_t resp[10]{uint8_t(bytes[0] + wrong_id), 2, 0, 0, uint8_t(rpm >> 8), uint8_t(rpm)};
    for (unsigned i = 0; i < 9; ++i)
        resp[9] = module::wheels.crc8_update(resp[9], resp[i]);
    resp[9] ^= corrupt;
    if (!silent)
        in.insert(in.end(), resp, resp + 10);
    return n;
}
#endif

int main() {
    using namespace module;
    module::open();
    assert(init());
    bento::msg::MotorCommand cmd{};
    cmd.motors.count = 2;
    cmd.motors.elements[0] = {1, accepted_mode, -0.5F};
    cmd.motors.elements[1] = {2, accepted_mode, limit + 1};
    assert(!commit({}, cmd));
    armed = true;
    assert(!commit({}, cmd) && !targets[0].mode);
    cmd.motors.elements[1].value = 0;
    assert(commit({}, cmd));
    auto &s = state.motors.elements[0];
    assert(exchange(1, targets[0], s));
#ifdef MOD_FEETECH
    assert(Serial1.baud == 1000000 && torque && goal == 1722);
    assert(s.position_rad == 0 && s.velocity_rad_s < 0 && s.temperature_k > 300);
#else
    assert(Serial1.baud == 115200 && rpm == -5 && s.velocity_rad_s < 0);
    wrong_id = true;
    assert(!exchange(1, targets[0], s));
    wrong_id = false;
#endif
    corrupt = true;
    assert(!exchange(1, targets[0], s));
    corrupt = false;
    invalidate();
    assert(!armed && !targets[0].mode && stop());
#ifdef MOD_FEETECH
    assert(!torque);
#else
    assert(!rpm);
    stuck = true;
    assert(!stop());
    stuck = false;
#endif
    silent = true;
    assert(!exchange(1, targets[0], s));
}
