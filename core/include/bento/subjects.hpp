/** @file
 * Typed subject aliases, generated port bindings and application-level validation.
 */
#pragma once
#include <bento/example_ports.h>
#include <bento/messages.h>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace bento {
namespace msg {
using Status = bento_node_Status_0_1;
using MotorState = bento_motor_State_0_2;
using MotorCommand = bento_motor_Command_0_2;
using ImuState = bento_imu_State_0_1;
using BatteryState = bento_battery_State_0_1;
using PowerState = bento_power_State_0_1;
using IoState = bento_io_State_0_1;
using IoCommand = bento_io_Command_0_1;
}
template<class T> struct Subject;
#define BENTO_CODEC(TYPE, PORT) \
    static constexpr auto port = BENTO_EXAMPLE_SUBJECT_##PORT; \
    static constexpr auto extent = TYPE##_EXTENT_BYTES_; \
    static constexpr auto capacity = TYPE##_SERIALIZATION_BUFFER_SIZE_BYTES_; \
    static constexpr auto encode = TYPE##_serialize_; \
    static constexpr auto decode = TYPE##_deserialize_;

template<> struct Subject<msg::Status> {
    BENTO_CODEC(bento_node_Status_0_1, NODE_STATUS)
    static constexpr bool command = false;
};
#define BENTO_BATCH(TYPE, PORT, FIELD, COMMAND) \
    template<> struct Subject<TYPE> { \
        BENTO_CODEC(TYPE, PORT) \
        static constexpr auto field = &TYPE::FIELD; \
        static constexpr bool command = COMMAND; \
    }
BENTO_BATCH(bento_motor_State_0_2, MOTOR_STATE, motors, false);
BENTO_BATCH(bento_motor_Command_0_2, MOTOR_COMMAND, motors, true);
BENTO_BATCH(bento_imu_State_0_1, IMU_STATE, sensors, false);
BENTO_BATCH(bento_battery_State_0_1, BATTERY_STATE, batteries, false);
BENTO_BATCH(bento_power_State_0_1, POWER_STATE, rails, false);
BENTO_BATCH(bento_io_State_0_1, IO_STATE, channels, false);
BENTO_BATCH(bento_io_Command_0_1, IO_COMMAND, channels, true);
#undef BENTO_BATCH
#undef BENTO_CODEC

namespace detail {
bool field(bool valid, float v);
bool sample(const bento_motor_Target_0_1& t);
bool io_value(unsigned kind, float value);
bool sample(const bento_io_Target_0_1& t);
bool sample(const bento_io_Sample_0_1& t);
bool sample(const bento_motor_Sample_0_1& s);
bool sample(const bento_power_Sample_0_1& s);
bool sample(const bento_battery_Sample_0_1& s);
bool sample(const bento_imu_Sample_0_1& s);
bool valid(const msg::Status& s);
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
