#include "node.hpp"
#include <new>
using namespace bench;
using MotorNode = Node<MOTORS>;
alignas(MotorNode) static unsigned char storage[sizeof(MotorNode)];
static constexpr Frame input[] = {
#include "frames.inc"
};
extern "C" {
unsigned stats[6];
int start() {
    auto* node = new(storage) MotorNode(MOTORS);
    stats[0] = sizeof(*node);
    stats[1] = sizeof(CanardRxSubscription);
    if (!node->start()) return 0;
    for (unsigned i=0; i<2; ++i) {
        if (!node->bus.receive(node->clock,input[i],node,MotorNode::handle)) return 0;
        node->bus.flush();
    }
    return node->runtime.status().state == Runtime::Active;
}
int update(unsigned seq) {
    auto& node = *reinterpret_cast<MotorNode*>(storage);
    node.clock += 1000;
    if (node.runtime.spin().result_code) return 0;
    constexpr unsigned frames = (sizeof(input)/sizeof(Frame)-2)/2;
    bool accepted = false;
    for (unsigned i=0; i<frames; ++i)
        accepted = node.bus.receive(node.clock,input[2+seq*frames+i],&node,MotorNode::handle);
    if (!accepted || node.targets[MOTORS-1] != float(seq+MOTORS)) return 0;
    stats[2] = node.bus.queued();
    stats[3] = 0;
    while (node.bus.queued()) {
        if (!node.bus.transmit(node.clock,nullptr,[](void*,const Frame& f){
            stats[3] += f.size;
            return true;
        })) return 0;
    }
    const auto mem = node.bus.memory();
    stats[4] = mem.peak_allocated;
    stats[5] = mem.capacity;
    return mem.oom_count == 0;
}
}
