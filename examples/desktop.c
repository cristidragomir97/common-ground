/** @file Publish a simulated power-rail reading on an isolated vcan0. */
#include <cg/desktop.h>
#include <cg/example_ports.h>
#include <cg/messages.h>
#include <stdio.h>

int main(void) {
    cg_node* node = cg_open("vcan0", 44);
    if (!node) {
        perror("cg_open");
        return 1;
    }
    commonground_power_State_0_1 state = {0};
    state.rails.count = 1;
    state.rails.elements[0].device_id = 1;
    state.rails.elements[0].valid = 1;
    state.rails.elements[0].voltage_v = 12.5F;
    uint8_t bytes[commonground_power_State_0_1_SERIALIZATION_BUFFER_SIZE_BYTES_];
    size_t size = sizeof bytes;
    int rc = cg_begin(node);
    if (!rc) rc = commonground_power_State_0_1_serialize_(&state,bytes,&size);
    if (!rc) rc = cg_publish(node,CG_EXAMPLE_SUBJECT_POWER_STATE,bytes,size,100000);
    if (!rc) rc = cg_spin(node);
    cg_close(node);
    if (rc) fprintf(stderr,"Publication failed (%d)\n",rc);
    return rc != 0;
}
