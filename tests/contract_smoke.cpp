#include <cg/api_contract.hpp>
#include <cg/example_ports.h>
#include <type_traits>
int main() {
    static_assert(sizeof(cg::Frame::payload) == 64);
    static_assert(std::is_standard_layout<cg::Platform>::value);
    static_assert(CG_EXAMPLE_SUBJECT_MOTOR_STATE != CG_EXAMPLE_SUBJECT_MOTOR_COMMAND);
    return 0;
}
