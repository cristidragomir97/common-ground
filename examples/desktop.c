/** @file Publish a simulated power-rail reading on an isolated vcan0. */
#include <bento/desktop.h>
#include <bento/example_ports.h>
#include <bento/messages.h>
#include <stdio.h>

int main(void) {
    bento_node* node = bento_open("vcan0", 44);
    if (!node) {
        perror("bento_open");
        return 1;
    }
    bento_power_State_0_1 state = {0};
    state.rails.count = 1;
    state.rails.elements[0].device_id = 1;
    state.rails.elements[0].valid = 1;
    state.rails.elements[0].voltage_v = 12.5F;
    uint8_t bytes[bento_power_State_0_1_SERIALIZATION_BUFFER_SIZE_BYTES_];
    size_t size = sizeof bytes;
    int rc = bento_begin(node);
    if (!rc) rc = bento_power_State_0_1_serialize_(&state,bytes,&size);
    if (!rc) rc = bento_publish(node,BENTO_EXAMPLE_SUBJECT_POWER_STATE,bytes,size,100000);
    if (!rc) rc = bento_spin(node);
    bento_close(node);
    if (rc) fprintf(stderr,"Publication failed (%d)\n",rc);
    return rc != 0;
}
