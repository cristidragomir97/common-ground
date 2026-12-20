/** @file A typed IMU publisher and filtered listener connected by an in-memory frame queue. */
#include <bento/node.hpp>
#include <cstdio>

struct Link {
    bento::Frame frame{};
    bool full = false;
    static bool send(void* p, const bento::Frame& frame) {
        auto& link = *static_cast<Link*>(p);
        if (link.full) return false;
        link.frame = frame;
        return link.full = true;
    }
    static bool receive(void* p, bento::Frame& frame) {
        auto& link = *static_cast<Link*>(p);
        if (!link.full) return false;
        frame = link.frame;
        link.full = false;
        return true;
    }
};

int main() {
    using namespace bento;
    Link link;
    Platform io{&link,[](void*) -> Microseconds {return 100;},
                [](void*) -> std::uint64_t {return 1;},Link::receive,Link::send};
    auto ok = +[](void*) -> Outcome {return {Completion::Succeeded,0,0};};
    auto stop = +[](void*,Reason) -> Outcome {return {Completion::Succeeded,0,0};};
    LifecycleHooks hooks{nullptr,ok,ok,ok,stop,stop,ok,[](void*,uint16_t,DeviceId,uint32_t){},
                         ok,ok,ok,nullptr,[](void*){}};
    alignas(O1HEAP_ALIGNMENT) std::uint8_t a[4096], b[4096];
    Node<1,0> sensor(io,hooks,{10,255,false,true,0,0,nullptr,0},a,sizeof a,8);
    Node<0,1> viewer(io,hooks,{11,255,false,true,0,0,nullptr,0},b,sizeof b,8);
    auto imu = sensor.publisher<msg::ImuState>();
    bool received = false;
    auto print = [&](const MessageContext& ctx, const msg::ImuState& state) {
        const auto& s = state.sensors.elements[0];
        std::printf("node %u, sensor %u, acceleration Z %.2f m/s^2\n",
                    ctx.source,s.device_id,s.acceleration_m_s2[2]);
        received = s.acceleration_m_s2[2] == 9.81F;
    };
    if (!sensor.device(1,Profile::Imu,"base",1) ||
        !viewer.subscribe<msg::ImuState>(print,{10,1}) ||
        sensor.begin().result_code || viewer.begin().result_code) return 1;
    msg::ImuState state{};
    state.sensors.count = 1;
    auto& sample = state.sensors.elements[0];
    sample.device_id = 1;
    sample.valid = 1;
    sample.acceleration_m_s2[2] = 9.81F;
    if (!imu.publish(state,200)) return 1;
    sensor.spin();
    viewer.spin();
    return received ? 0 : 1;
}
