#include <bento/api_contract.hpp>
#include <bento/example_ports.h>
#include <type_traits>
int main() {
    static_assert(sizeof(bento::Frame::payload) == 64);
    static_assert(std::is_standard_layout<bento::Platform>::value);
    static_assert(BENTO_EXAMPLE_SUBJECT_MOTOR_STATE != BENTO_EXAMPLE_SUBJECT_MOTOR_COMMAND);
    return 0;
}
