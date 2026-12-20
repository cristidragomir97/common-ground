// Built only after successful Nunavut generation.
#include <bento/messages.h>
#include <cassert>
#include <cstddef>
#include <cstdint>
int main() {
    bento_motor_State_0_2 tx{};
    tx.motors.count = 1;
    tx.motors.elements[0].device_id = 1;
    tx.motors.elements[0].velocity_rad_s = 1.25F;
    tx.motors.elements[0].valid = 2;
    std::uint8_t buffer[bento_motor_State_0_2_SERIALIZATION_BUFFER_SIZE_BYTES_]{};
    std::size_t size = sizeof(buffer);
    assert(bento_motor_State_0_2_serialize_(&tx, buffer, &size) == 0);
    bento_motor_State_0_2 rx{};
    assert(bento_motor_State_0_2_deserialize_(&rx, buffer, &size) == 0);
    assert(rx.motors.count == 1 && rx.motors.elements[0].device_id == 1);
    assert(rx.motors.elements[0].velocity_rad_s == 1.25F);
}
