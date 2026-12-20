#include <cstring>
#include <bento/desktop.h>
#include <bento/node.hpp>
#include <bento/socketcan.hpp>
#include <chrono>
#include <cerrno>
#include <new>
#include <sys/random.h>

namespace {
using namespace bento;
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
    bento_listener callback{};
    void* user{};
    template<class T> void operator()(const MessageContext& ctx, const T& value) {
        std::uint8_t data[Subject<T>::capacity];
        auto size = sizeof data;
        if (!Subject<T>::encode(&value,data,&size))
            callback(user,ctx.source,ctx.subject,ctx.received_at,data,size);
    }
};
}
struct bento_node {
    bento::SocketCan socket;
    alignas(O1HEAP_ALIGNMENT) std::uint8_t arena[32768];
    Listener listeners[6]{};
    unsigned used = 0;
    bool started = false;
    DeviceTimer timers[255]{};
    unsigned registered = 0;
    uint8_t motors;
    uint64_t watchdog;
    bento_commit commit;
    bento_rpc rpc = nullptr;
    CanardRxSubscription services[9]{};
    uint8_t heartbeat_tid = 0;
    bento::Node<255,7> sdk;

    bool operator()(const MessageContext&, const msg::MotorCommand& cmd) {
        uint8_t data[Subject<msg::MotorCommand>::capacity];
        auto size = sizeof data;
        return !Subject<msg::MotorCommand>::encode(&cmd,data,&size) && commit(data,size) == 1;
    }
    bento_node(const char* name, uint8_t id, uint8_t count=0, uint64_t age=0, uint64_t startup=0, bento_commit fn=nullptr)
        : socket(name), motors(count), watchdog(age), commit(fn), sdk({&socket,clock_us,nonce,SocketCan::receive,SocketCan::send},
          {this,ok,ok,ok,stop,stop,ok,[](void*,uint16_t,DeviceId,uint32_t){},ok,ok,ok,nullptr,[](void* p){
              auto fn = static_cast<bento_node*>(p)->commit;
              if (fn) fn(nullptr,0);
          }},
          {id,255,count!=0,count==0,startup,age,timers,count},arena,sizeof arena,64) {}
};

extern "C" bento_node* bento_open(const char* name, uint8_t id) {
    if (!name || id > 127) { errno = EINVAL; return nullptr; }
    auto* n = new(std::nothrow) bento_node(name,id);
    if (!n) { errno = ENOMEM; return nullptr; }
    if (n->socket.fd() < 0 || !n->sdk.bus.valid()) {
        const auto err = n->socket.error;
        delete n;
        errno = err ? err : ENOMEM;
        return nullptr;
    }
    return n;
}
extern "C" void bento_close(bento_node* node) { delete node; }
extern "C" int bento_begin(bento_node* n) {
    if (!n || n->started) return -EINVAL;
    n->started = n->sdk.begin().completion == Completion::Succeeded;
    return n->started ? 0 : -EIO;
}
extern "C" int bento_spin(bento_node* n) {
    if (!n || !n->started) return -EINVAL;
    auto result = n->sdk.spin();
    if (result.completion == Completion::Failed && result.result_code != Runtime::Timeout) return -EIO;
    if (n->socket.conflict) return -EADDRINUSE;
    const int err = n->socket.error;
    return err == EAGAIN ? 0 : -err;
}
namespace {
template<class T> struct Type { using value = T; };
template<class F> int route(uint16_t port, F action) {
    switch (port) {
#define BENTO_ROUTE(T) case Subject<msg::T>::port: return action(Type<msg::T>{})
    BENTO_ROUTE(Status);
    BENTO_ROUTE(MotorState);
    BENTO_ROUTE(ImuState);
    BENTO_ROUTE(BatteryState);
    BENTO_ROUTE(PowerState);
    BENTO_ROUTE(IoState);
    BENTO_ROUTE(MotorCommand);
    BENTO_ROUTE(IoCommand);
#undef BENTO_ROUTE
    default: return -ENOENT;
    }
}
}
extern "C" int bento_subscribe(bento_node* n, uint16_t port, uint8_t src, uint8_t device,
                            bento_listener callback, void* user) {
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
extern "C" int bento_publish(bento_node* n, uint16_t port, const uint8_t* data, size_t size, uint64_t ttl) {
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

namespace {
constexpr uint16_t identity = BENTO_EXAMPLE_SERVICE_NODE_GET_IDENTITY;
constexpr uint16_t device = BENTO_EXAMPLE_SERVICE_NODE_GET_DEVICE;
constexpr uint16_t authority = BENTO_EXAMPLE_SERVICE_NODE_AUTHORITY;
constexpr uint16_t action = BENTO_EXAMPLE_SERVICE_NODE_ACTION;
constexpr uint16_t get_info = 430;
}

extern "C" bento_node* bento_endpoint(const char* name, uint8_t id, uint8_t motors,
                                      uint64_t age, uint64_t startup, bento_commit commit, bento_rpc rpc) {
    if (!name || id > 127 || !rpc || (motors && (!age || !startup || !commit))) {
        errno = EINVAL;
        return nullptr;
    }
    auto* n = new(std::nothrow) bento_node(name,id,motors,age,startup,motors ? commit : nullptr);
    if (!n) { errno = ENOMEM; return nullptr; }
    n->socket.guarded_id = id;
    n->rpc = rpc;
    n->sdk.services([](void* context, const CanardRxTransfer& t) {
        const auto& m = t.metadata;
        static_cast<bento_node*>(context)->rpc(m.transfer_kind == CanardTransferKindRequest,
            m.port_id,m.remote_node_id,m.transfer_id,static_cast<const uint8_t*>(t.payload),t.payload_size);
        return true;
    },n);
    bool valid = n->socket.fd() >= 0 && n->sdk.bus.valid() &&
                 (!motors || n->sdk.commands<msg::MotorCommand>(*n));
    unsigned i = 0;
    for (auto port : {identity,device,authority,action,get_info}) {
        valid = valid && n->sdk.bus.subscribe(n->services[i++],CanardTransferKindRequest,port,64);
        if (port != get_info)
            valid = valid && n->sdk.bus.subscribe(n->services[i++],CanardTransferKindResponse,port,128);
    }
    if (valid) return n;
    const auto err = n->socket.error;
    delete n;
    errno = err ? err : EINVAL;
    return nullptr;
}

extern "C" int bento_device(bento_node* n, uint8_t id, uint8_t profile, const char* name, uint32_t caps) {
    if (!n || (profile != 1 && profile != 2) ||
        (profile == 1 && n->registered >= n->motors) ||
        !n->sdk.device(id,static_cast<Profile>(profile),name,caps)) return -EINVAL;
    if (profile == 1) n->timers[n->registered++] = {id,n->watchdog};
    return 0;
}

extern "C" int bento_status(bento_node* n, uint8_t* data, size_t size) {
    if (!n || !data || !n->started ||
        Subject<msg::Status>::encode(&n->sdk.runtime.status(),data,&size)) return -EINVAL;
    return static_cast<int>(size);
}

extern "C" int bento_control(bento_node* n, uint16_t port, uint8_t op, uint8_t src,
                             uint64_t boot, uint64_t grant) {
    if (!n || !n->started) return Runtime::WrongState;
    auto& r = n->sdk.runtime;
    if (port == authority) {
        if (op == 1) return r.acquire(src,boot,grant).result_code;
        if (op == 2) return r.revoke(src,boot,grant).result_code;
    } else if (port == action) {
        if (op == 1) return r.activate(src,boot,grant).result_code;
        if (op == 2) return r.deactivate(src,boot,grant).result_code;
        if (op == 3 && !grant) return r.recover(src,boot).result_code;
    }
    return Runtime::Invalid;
}

extern "C" int bento_maintenance(bento_node* n, int enter) {
    if (!n || !n->started) return Runtime::WrongState;
    auto& r = n->sdk.runtime;
    return (enter ? r.enter_maintenance() : r.exit_maintenance()).result_code;
}

extern "C" int bento_service_send(bento_node* n, int request, uint16_t port, uint8_t peer,
                                  uint8_t tid, const uint8_t* data, size_t size) {
    if (!n || !n->started || !data || peer > 127 || tid > 31 || size > 448 ||
        (port != identity && port != device && port != authority && port != action &&
         (port != get_info || request))) return -EINVAL;
    const auto kind = request ? CanardTransferKindRequest : CanardTransferKindResponse;
    return n->sdk.bus.push({CanardPriorityNominal,kind,port,peer,tid},
                           clock_us(nullptr)+100000,data,size) ? 0 : -EAGAIN;
}

extern "C" int bento_heartbeat(bento_node* n, const uint8_t* data, size_t size) {
    if (!n || !n->started || !data || size != 7) return -EINVAL;
    if (!n->sdk.bus.push({CanardPriorityNominal,CanardTransferKindMessage,7509,
                          CANARD_NODE_ID_UNSET,n->heartbeat_tid},clock_us(nullptr)+100000,data,size))
        return -EAGAIN;
    n->heartbeat_tid = (n->heartbeat_tid+1) & 31;
    return 0;
}
