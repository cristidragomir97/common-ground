#include <cg/desktop.h>
#include <cg/node.hpp>
#include <cg/socketcan.hpp>
#include <chrono>
#include <cerrno>
#include <new>
#include <sys/random.h>

namespace {
using namespace cg;
Microseconds clock_us(void*) {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
std::uint64_t nonce(void*) {
    std::uint64_t value{};
    return getrandom(&value,sizeof value,0) == sizeof value ? value : 0;
}
Outcome ok(void*) { return {Completion::Succeeded,0,0}; }
Outcome stop(void* p, Reason) { return ok(p); }
struct Listener {
    cg_listener callback{};
    void* user{};
    template<class T> void operator()(const MessageContext& ctx, const T& value) {
        std::uint8_t data[Subject<T>::capacity];
        auto size = sizeof data;
        if (!Subject<T>::encode(&value,data,&size))
            callback(user,ctx.source,ctx.subject,ctx.received_at,data,size);
    }
};
}
struct cg_node {
    cg::SocketCan socket;
    alignas(O1HEAP_ALIGNMENT) std::uint8_t arena[32768];
    Listener listeners[6]{};
    unsigned used = 0;
    bool started = false;
    cg::Node<0,6> sdk;
    cg_node(const char* name, uint8_t id)
        : socket(name), sdk({&socket,clock_us,nonce,SocketCan::receive,SocketCan::send},
          {nullptr,ok,ok,ok,stop,stop,ok,[](void*,uint16_t,DeviceId,uint32_t){},ok,ok,ok,nullptr,[](void*){}},
          {id,255,false,true,0,0,nullptr,0},arena,sizeof arena,64) {}
};

extern "C" cg_node* cg_open(const char* name, uint8_t id) {
    if (!name || id > 127) { errno = EINVAL; return nullptr; }
    auto* n = new(std::nothrow) cg_node(name,id);
    if (!n) { errno = ENOMEM; return nullptr; }
    if (n->socket.fd() < 0 || !n->sdk.bus.valid()) {
        const auto err = n->socket.error;
        delete n;
        errno = err ? err : ENOMEM;
        return nullptr;
    }
    return n;
}
extern "C" void cg_close(cg_node* node) { delete node; }
extern "C" int cg_begin(cg_node* n) {
    if (!n || n->started) return -EINVAL;
    n->started = n->sdk.begin().completion == Completion::Succeeded;
    return n->started ? 0 : -EIO;
}
extern "C" int cg_spin(cg_node* n) {
    if (!n || !n->started) return -EINVAL;
    auto result = n->sdk.spin();
    if (result.completion == Completion::Failed) return -EIO;
    const int err = n->socket.error;
    return err == EAGAIN ? 0 : -err;
}
namespace {
template<class T> struct Type { using value = T; };
template<class F> int route(uint16_t port, F action) {
    switch (port) {
#define CG_ROUTE(T) case Subject<msg::T>::port: return action(Type<msg::T>{})
    CG_ROUTE(Status);
    CG_ROUTE(MotorState);
    CG_ROUTE(ImuState);
    CG_ROUTE(BatteryState);
    CG_ROUTE(PowerState);
    CG_ROUTE(IoState);
    CG_ROUTE(MotorCommand);
    CG_ROUTE(IoCommand);
#undef CG_ROUTE
    default: return -ENOENT;
    }
}
}
extern "C" int cg_subscribe(cg_node* n, uint16_t port, uint8_t src, uint8_t device,
                            cg_listener callback, void* user) {
    if (!n || n->started || !callback || n->used >= 6) return -EINVAL;
    return route(port,[&](auto type) {
        using T = typename decltype(type)::value;
        if constexpr (Subject<T>::command) return -ENOTSUP;
        else {
            auto& listener = n->listeners[n->used];
            listener = {callback,user};
            if (!n->sdk.subscribe<T>(listener,{src,device})) return -EINVAL;
            ++n->used;
            return 0;
        }
    });
}
extern "C" int cg_publish(cg_node* n, uint16_t port, const uint8_t* data, size_t size, uint64_t ttl) {
    const auto now = clock_us(nullptr);
    if (!n || !n->started || !data || !ttl || ttl > UINT64_MAX-now) return -EINVAL;
    return route(port,[&](auto type) {
        using T = typename decltype(type)::value;
        T value{};
        auto len = size;
        std::uint8_t canonical[Subject<T>::capacity];
        auto bytes = sizeof canonical;
        if (size > bytes || Subject<T>::decode(&value,data,&len) || !detail::valid(value) ||
            Subject<T>::encode(&value,canonical,&bytes) || bytes != size ||
            std::memcmp(data,canonical,size)) return -EBADMSG;
        return n->sdk.publisher<T>().publish(value,now+ttl) ? 0 : -EAGAIN;
    });
}
