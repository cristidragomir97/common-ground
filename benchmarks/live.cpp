#include "node.hpp"
#include <cg/socketcan.hpp>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <poll.h>
#include <vector>

using namespace bench;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"failed at %d: %s\n",__LINE__,#x); std::exit(1); } } while(false)
static Microseconds now() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
static Frame read_frame(SocketCan& io) {
    pollfd fd{io.fd(), POLLIN, 0};
    CHECK(poll(&fd,1,1500) == 1);
    Frame f{};
    CHECK(SocketCan::receive(&io, f));
    return f;
}
static void drain(Transport& bus, SocketCan& io) {
    while (bus.queued()) CHECK(bus.transmit(now(), &io, SocketCan::send));
    CHECK(!bus.counters.expired && !io.dropped);
}
static void serve(SocketCan& io, unsigned n, unsigned rounds) {
    Node<16> node(n);
    node.clock = now();
    CHECK(node.start());
    std::puts("ready");
    std::fflush(stdout);
    rounds += 2; // acquisition and activation RPCs
    while (rounds) {
        auto f = read_frame(io);
        node.clock = now();
        CHECK(!node.runtime.spin().result_code);
        if (node.bus.receive(node.clock, f, &node, Node<16>::handle)) {
            drain(node.bus, io);
            --rounds;
        }
    }
}
struct Expected { unsigned count, seq; };
static bool verify(void* p, const CanardRxTransfer& transfer) {
    auto& e = *static_cast<Expected*>(p);
    State state{};
    auto len = transfer.payload_size;
    if (transfer.metadata.remote_node_id != 10 || transfer.metadata.transfer_id != (e.seq & 31) ||
        commonground_motor_State_0_2_deserialize_(&state,
            static_cast<const std::uint8_t*>(transfer.payload), &len) ||
        state.motors.count != e.count) return false;
    for (unsigned i=0; i<e.count; ++i) {
        auto& m = state.motors.elements[i];
        if (m.device_id != i+1 || m.valid != 2 || m.velocity_rad_s != float(e.seq+i+1)) return false;
    }
    return true;
}
static void fixture(Transport& bus, Microseconds start) {
    while (bus.queued()) CHECK(bus.transmit(start,nullptr,[](void*,const Frame& f){
        std::printf("{%u,%u,{", f.extended_id, f.size);
        for (unsigned j=0; j<f.size; ++j) std::printf("%u,", f.payload[j]);
        std::puts("}},");
        return true;
    }));
}

template<class Req, class Res, auto encode, auto decode>
static void setup(Transport& bus, SocketCan* io, CanardRxSubscription& sub, CanardPortID port,
                  Runtime::State expected) {
    CHECK(bus.subscribe(sub, CanardTransferKindResponse, port, 64));
    Req req{1,77,9};
    std::uint8_t bytes[64];
    auto size = sizeof bytes;
    CHECK(!encode(&req,bytes,&size));
    CHECK(bus.push({CanardPriorityNominal,CanardTransferKindRequest,port,10,0},now()+100000,bytes,size));
    if (!io) { fixture(bus,now()); return; }
    drain(bus,*io);
    auto f = read_frame(*io);
    CHECK(bus.receive(now(),f,&expected,[](void* p, const CanardRxTransfer& rx){
        Res res{};
        auto len = rx.payload_size;
        return rx.metadata.remote_node_id == 10 &&
               !decode(&res,static_cast<const std::uint8_t*>(rx.payload),&len) &&
               res.result.code == 0 && res.status.owner_node_id == 0 && res.status.generation == 9 &&
               res.status.state == *static_cast<Runtime::State*>(p);
    }));
}
static void client(SocketCan* io, unsigned n, unsigned rounds) {
    alignas(O1HEAP_ALIGNMENT) std::uint8_t arena[8192];
    Transport bus(0,arena,sizeof arena,12);
    CanardRxSubscription sub{};
    CHECK(bus.subscribe(sub, CanardTransferKindMessage, state_port, commonground_motor_State_0_2_EXTENT_BYTES_));
    CanardRxSubscription auth{}, action{};
    setup<commonground_node_Authority_Request_0_1,commonground_node_Authority_Response_0_1,
          commonground_node_Authority_Request_0_1_serialize_,commonground_node_Authority_Response_0_1_deserialize_>
          (bus,io,auth,Node<16>::authority,Runtime::Ready);
    setup<commonground_node_Action_Request_0_1,commonground_node_Action_Response_0_1,
          commonground_node_Action_Request_0_1_serialize_,commonground_node_Action_Response_0_1_deserialize_>
          (bus,io,action,Node<16>::action,Runtime::Active);
    std::vector<Microseconds> samples;
    for (unsigned seq=0; seq<rounds; ++seq) {
        const auto start = now();
        Command cmd{};
        cmd.destination_node_id = 10;
        cmd.generation = 9;
        cmd.motors.count = n;
        for (unsigned i=0; i<n; ++i) cmd.motors.elements[i] = {DeviceId(i+1),2,float(seq+i+1)};
        std::uint8_t bytes[commonground_motor_Command_0_2_SERIALIZATION_BUFFER_SIZE_BYTES_];
        auto size = sizeof bytes;
        CHECK(!commonground_motor_Command_0_2_serialize_(&cmd,bytes,&size));
        CHECK(bus.push(metadata(command_port,seq & 31),start+100000,bytes,size));
        if (!io) { fixture(bus,start); continue; }
        drain(bus,*io);
        Expected e{n,seq};
        do {
            auto f = read_frame(*io);
            if (bus.receive(now(),f,&e,verify)) break;
            CHECK(!bus.counters.decode_errors);
        } while (true);
        samples.push_back(now()-start);
    }
    if (io) {
        std::sort(samples.begin(),samples.end());
        std::printf("%u motors, %u validated exchanges, RTT us p50=%llu p99=%llu max=%llu\n",
            n,rounds,(unsigned long long)samples[rounds/2],(unsigned long long)samples[rounds*99/100],
            (unsigned long long)samples.back());
    }
}
int main(int argc, char** argv) {
    CHECK(argc==4);
    unsigned n = std::atoi(argv[2]), rounds = std::atoi(argv[3]);
    CHECK(n && n<=16 && rounds && rounds<=100000);
    if (*argv[1]=='f') { client(nullptr,n,rounds); return 0; }
    SocketCan io("vcan0");
    CHECK(io.fd()>=0);
    if (*argv[1]=='s') serve(io,n,rounds);
    else client(&io,n,rounds);
}
