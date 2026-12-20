#pragma once
#if defined(MOD_FEETECH)
#include "mod_feetech.hpp"
#else
#include "mod_ddsm.hpp"
#endif

namespace module {
constexpr unsigned count = MOTOR_COUNT;
static_assert(count >= 1 && count <= 16);
constexpr auto profile = bento::Profile::Motor;
using State = bento::msg::MotorState;
State state{};
bento_motor_Target_0_1 targets[count]{};
bento::DeviceTimer timers[count]{};
bool armed = false;
bool verified[count]{};

void invalidate() {
    armed = false;
    for (auto &t : targets)
        t = {};
}
bool stop() {
    bool ok = true;
    for (unsigned i = 0; i < count; ++i)
        if (verified[i] && !disable(i + 1))
            ok = false;
#ifdef MOD_DDSM
    // Send zero to every wheel before waiting on any one wheel.
    const auto start = micros();
    while (ok) {
        bool moving = false;
        for (unsigned i = 0; i < count; ++i) {
            if (!verified[i])
                continue;
            if (!wheels.transfer(i + 1, false))
                return false;
            moving |= wheels.feedback.rpm != 0;
        }
        if (!moving)
            break;
        if (uint32_t(micros() - start) >= 150000)
            return false;
    }
#endif
    return ok;
}
bool init() {
    invalidate();
    state = {};
    state.motors.count = count;
    bool ok = true;
    for (unsigned i = 0; i < count; ++i) {
        state.motors.elements[i].device_id = i + 1;
        verified[i] = probe(i + 1);
        if (!verified[i])
            ok = false;
    }
    return stop() && ok;
}
struct Commit {
    bool operator()(const bento::MessageContext &, const bento::msg::MotorCommand &cmd) {
        if (!armed)
            return false;
        for (size_t i = 0; i < cmd.motors.count; ++i) {
            const auto &t = cmd.motors.elements[i];
            if (!t.device_id || t.device_id > count || (t.mode && t.mode != accepted_mode) ||
                !std::isfinite(t.value) || fabsf(t.value) > limit)
                return false;
        }
        for (size_t i = 0; i < cmd.motors.count; ++i) {
            const auto &t = cmd.motors.elements[i];
            targets[t.device_id - 1] = t;
        }
        return true;
    }
} commit;
} // namespace module
