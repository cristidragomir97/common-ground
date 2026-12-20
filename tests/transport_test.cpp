#include <bento/transport.hpp>
#include <cstdio>
#include <cstdlib>

using namespace bento;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"failed at %d: %s\n",__LINE__,#x); std::abort(); } } while(false)

int main() {
    alignas(O1HEAP_ALIGNMENT) std::uint8_t arena[4096];
    Transport invalid(0,arena+1,sizeof arena-1,12);
    CHECK(!invalid.valid());
    Transport bus(0,arena,sizeof arena,2);
    CHECK(bus.valid());
    CanardTransferMetadata meta{CanardPriorityNominal,CanardTransferKindMessage,1010,255,1};
    std::uint8_t bytes[128]{};
    CHECK(!bus.push(meta,50,bytes,128));
    CHECK(bus.counters.rejected == 1 && bus.queued() == 0 && !bus.memory().allocated);
    CHECK(bus.push(meta,50,bytes,70));
    CHECK(bus.queued() == 2);
    CHECK(!bus.transmit(49,nullptr,[](void*,const Frame&){return false;}));
    CHECK(bus.counters.blocked == 1 && bus.queued() == 2);
    CHECK(bus.transmit(50,nullptr,nullptr));
    CHECK(bus.counters.expired == 1 && bus.queued() == 1);
    bus.flush();
    CHECK(!bus.memory().allocated);

    alignas(O1HEAP_ALIGNMENT) std::uint8_t small[1024];
    Transport limited(1,small,sizeof small,64);
    CHECK(limited.valid());
    unsigned sent = 0;
    while (limited.push(meta,100,bytes,20)) ++sent;
    CHECK(sent && sent < 64 && limited.memory().oom_count);
    limited.flush();
    CHECK(!limited.memory().allocated);
    CanardRxSubscription sub{};
    CHECK(limited.subscribe(sub,CanardTransferKindMessage,1010,128));
    Frame frame{};
    auto capture = [](void* p, const Frame& f){ *static_cast<Frame*>(p) = f; return true; };
    CHECK(bus.push(meta,50,bytes,1));
    CHECK(bus.transmit(1,&frame,capture));
    auto reject = [](void*,const CanardRxTransfer&){return false;};
    CHECK(!limited.receive(2,frame,nullptr,reject));
    CHECK(limited.counters.decode_errors == 1);
    frame.size = 9;
    CHECK(!limited.receive(3,frame,nullptr,reject));
    CHECK(limited.counters.rx_errors == 1);
}
