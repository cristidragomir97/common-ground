/** @file
 * Typed subject aliases, generated port bindings and application-level validation.
 */
#pragma once
#include <cg/example_ports.h>
#include <cg/messages.h>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace cg {
namespace msg {
using Status = commonground_node_Status_0_1;
using MotorState = commonground_motor_State_0_2;
using MotorCommand = commonground_motor_Command_0_2;
using ImuState = commonground_imu_State_0_1;
using BatteryState = commonground_battery_State_0_1;
using PowerState = commonground_power_State_0_1;
using IoState = commonground_io_State_0_1;
using IoCommand = commonground_io_Command_0_1;
}
template<class T> struct Subject;
#define CG_CODEC(TYPE, PORT) \
    static constexpr auto port = CG_EXAMPLE_SUBJECT_##PORT; \
    static constexpr auto extent = TYPE##_EXTENT_BYTES_; \
    static constexpr auto capacity = TYPE##_SERIALIZATION_BUFFER_SIZE_BYTES_; \
    static constexpr auto encode = TYPE##_serialize_; \
    static constexpr auto decode = TYPE##_deserialize_;

template<> struct Subject<msg::Status> {
    CG_CODEC(commonground_node_Status_0_1, NODE_STATUS)
    static constexpr bool command = false;
};
#define CG_BATCH(TYPE, PORT, FIELD, COMMAND) \
    template<> struct Subject<TYPE> { \
        CG_CODEC(TYPE, PORT) \
        static constexpr auto field = &TYPE::FIELD; \
        static constexpr bool command = COMMAND; \
    }
CG_BATCH(commonground_motor_State_0_2, MOTOR_STATE, motors, false);
CG_BATCH(commonground_motor_Command_0_2, MOTOR_COMMAND, motors, true);
CG_BATCH(commonground_imu_State_0_1, IMU_STATE, sensors, false);
CG_BATCH(commonground_battery_State_0_1, BATTERY_STATE, batteries, false);
CG_BATCH(commonground_power_State_0_1, POWER_STATE, rails, false);
CG_BATCH(commonground_io_State_0_1, IO_STATE, channels, false);
CG_BATCH(commonground_io_Command_0_1, IO_COMMAND, channels, true);
#undef CG_BATCH
#undef CG_CODEC

namespace detail {
inline bool field(bool valid, float v) { return valid ? std::isfinite(v) : v == 0; }
inline bool sample(const commonground_motor_Target_0_1& t) {
    return t.mode <= 6 && std::isfinite(t.value) &&
           ((t.mode != 0 && t.mode != 6) || t.value == 0) &&
           (t.mode != 5 || std::abs(t.value) <= 1);
}
inline bool io_value(unsigned kind, float value) {
    return (kind == 1 && (value == 0 || value == 1)) ||
           (kind == 2 && std::isfinite(value)) || (kind == 3 && value >= 0 && value <= 1);
}
inline bool sample(const commonground_io_Target_0_1& t) { return io_value(t.kind,t.value); }
inline bool sample(const commonground_io_Sample_0_1& t) {
    return io_value(t.kind,t.value) && (t.valid || t.value == 0);
}
inline bool sample(const commonground_motor_Sample_0_1& s) {
    return s.mode <= 6 && s.valid <= 63 && field(s.valid & 1,s.position_rad) &&
        field(s.valid & 2,s.velocity_rad_s) && field(s.valid & 4,s.current_a) &&
        field(s.valid & 8,s._torque_nm) && field(s.valid & 16,s.voltage_v) &&
        field(s.valid & 32,s.temperature_k);
}
inline bool sample(const commonground_power_Sample_0_1& s) {
    return s.valid <= 7 && field(s.valid & 1,s.voltage_v) && field(s.valid & 2,s.current_a)
        && ((s.valid & 4) || !s.enabled);
}
inline bool sample(const commonground_battery_Sample_0_1& s) {
    if (s.cell_voltage_v.count > 32 || (!(s.valid & 16) && s.cell_voltage_v.count)) return false;
    for (std::size_t i=0; i<s.cell_voltage_v.count; ++i)
        if (!std::isfinite(s.cell_voltage_v.elements[i])) return false;
    return s.valid <= 127 && field(s.valid & 1,s.voltage_v) && field(s.valid & 2,s.current_a) &&
        field(s.valid & 4,s.state_of_charge) && s.state_of_charge >= 0 && s.state_of_charge <= 1 &&
        field(s.valid & 8,s.temperature_k) && ((s.valid & 32) || !s.discharge_allowed) &&
        ((s.valid & 64) || !s.charge_allowed);
}
inline bool sample(const commonground_imu_Sample_0_1& s) {
    for (float v : s.acceleration_m_s2) if (!field(s.valid & 1,v)) return false;
    for (float v : s.angular_velocity_rad_s) if (!field(s.valid & 2,v)) return false;
    float norm = 0;
    for (float v : s.orientation_xyzw) {
        if (!field(s.valid & 4,v)) return false;
        norm += v*v;
    }
    return s.valid <= 7 && (!(s.valid & 4) || std::abs(norm-1) <= 0.001F);
}
inline bool valid(const msg::Status& s) {
    return s.boot_nonce && s.state <= 5 && (s.owner_node_id == 255 ? !s.generation :
        s.owner_node_id <= 127 && s.generation);
}
template<class T> bool valid(const T& value) {
    if constexpr (Subject<T>::command)
        if (!value.generation || value.destination_node_id > 127) return false;
    const auto& a = value.*Subject<T>::field;
    if (!a.count || a.count > sizeof(a.elements)/sizeof(a.elements[0])) return false;
    for (std::size_t i=0; i<a.count; ++i) {
        if (!a.elements[i].device_id || !sample(a.elements[i])) return false;
        for (std::size_t j=0; j<i; ++j)
            if (a.elements[j].device_id == a.elements[i].device_id) return false;
    }
    return true;
}
}
}
