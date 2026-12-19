// Built only after successful Nunavut generation.
#include <cg/messages.h>
#include <cassert>
#include <cstddef>
#include <cstdint>
int main() {
    commonground_motor_State_0_2 tx{};
    tx.motors.count = 1;
    tx.motors.elements[0].device_id = 1;
    tx.motors.elements[0].velocity_rad_s = 1.25F;
    tx.motors.elements[0].valid = 2;
    std::uint8_t buffer[commonground_motor_State_0_2_SERIALIZATION_BUFFER_SIZE_BYTES_]{};
    std::size_t size = sizeof(buffer);
    assert(commonground_motor_State_0_2_serialize_(&tx, buffer, &size) == 0);
    commonground_motor_State_0_2 rx{};
    assert(commonground_motor_State_0_2_deserialize_(&rx, buffer, &size) == 0);
    assert(rx.motors.count == 1 && rx.motors.elements[0].device_id == 1);
    assert(rx.motors.elements[0].velocity_rad_s == 1.25F);
}
