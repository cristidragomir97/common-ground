/**
 * @file
 * Bounded C++ node, device registry and typed subjects.
 */
#pragma once
#include <bento/subjects.hpp>
#include <bento/runtime.hpp>
#include <bento/transport.hpp>
#include <array>
#include <type_traits>

namespace bento {
/** Device profiles encoded by the generated DeviceDescriptor type. */
enum class Profile : std::uint8_t { Motor=1, Imu, Battery, Power, Io };
/** Wire descriptor with an inline name of at most 48 bytes. */
using Descriptor = bento_node_DeviceDescriptor_0_1;

/** Observation filter. Apply source selection before decoding, then device selection. */
struct Filter {
    NodeId source = Runtime::nobody; // any non-anonymous publisher
    DeviceId device = 0;            // all entries
};

namespace detail {
struct Listener {
    CanardRxSubscription storage{};
    Filter filter{};
    void* callback{};
    bool (*invoke)(void*, Listener&, const MessageContext&, const CanardRxTransfer&){};
};
struct Stream {
    CanardPortID port;
    CanardPortID type;
    std::uint8_t tid;
};
const Descriptor* lookup(const Descriptor* devices_, std::size_t size_, DeviceId id);
bool insert(Descriptor* devices_, std::size_t& size_, std::size_t Capacity, DeviceId id, Profile profile, const char* name, std::uint32_t capabilities);
bool enqueue(Transport& bus, CanardPortID port_, std::uint8_t& tid, Microseconds deadline, const std::uint8_t* buffer, std::size_t size);
bool route(void* node, const CanardRxTransfer& rx, Listener* listeners_, std::size_t listening_, Transport::Handler service_, void* service_context_);
bool listen(Transport& bus, Listener* listeners, std::size_t& count, std::size_t capacity,
            Filter filter, CanardPortID port, std::size_t extent, void* callback,
            decltype(Listener::invoke) invoke);
Runtime::Code command(Runtime& runtime, const Descriptor* devices, std::size_t count,
                      const MessageContext& ctx, const msg::MotorCommand& value,
                      bool (*commit)(void*), void* context);
Runtime::Code command(Runtime& runtime, const Descriptor* devices, std::size_t count,
                      const MessageContext& ctx, const msg::IoCommand& value,
                      bool (*commit)(void*), void* context);
std::uint8_t* stream(Transport& bus, Stream* streams_, std::size_t& publishing_, std::size_t Publishers, CanardPortID port, CanardPortID type);
Outcome start(bool& started_, Transport& bus, const Platform& platform_, const RuntimeConfig& config_, const Descriptor* devices, std::size_t count, bool motor_commands_, bool io_commands_, Runtime& runtime, bool provisioned);
Outcome process(bool started_, const Platform& platform_, Transport& bus, Runtime& runtime, std::size_t budget, void* context, Transport::Handler receive);
}

/**
 * Fixed-storage descriptor table, enumerated in insertion order.
 * @tparam Capacity Maximum number of local devices, up to 255.
 */
template<std::size_t Capacity> class Registry {
    static_assert(Capacity <= 255);
    std::array<Descriptor,Capacity> devices_{};
    std::size_t size_ = 0;
public:
    const Descriptor* data() const { return devices_.data(); }
    /** Return the number of registered devices. */
    std::size_t size() const { return size_; }
    /** Look up a zero-based enumeration index. Returns nullptr if out of range. */
    const Descriptor* at(std::size_t index) const {
        return index < size_ ? &devices_[index] : nullptr;
    }
    /** Look up a stable, nonzero device ID. Returns nullptr if unknown. */
    const Descriptor* find(DeviceId id) const {
        return detail::lookup(devices_.data(),size_,id);
    }
    /**
     * Copy one local descriptor into the table.
     * @param id Nonzero device ID unique within this node.
     * @param profile Application profile used to validate capability bits.
     * @param name Null-terminated name of at most 48 bytes.
     * @param capabilities Profile-specific bit mask from docs/03-messages.md.
     * @return False on invalid input, duplicate ID or exhausted capacity.
     */
    bool add(DeviceId id, Profile profile, const char* name, std::uint32_t capabilities) {
        return detail::insert(devices_.data(),size_,Capacity,id,profile,name,capabilities);
    }
};


/**
 * Non-owning typed handle. Copies share the node’s transfer-ID counter.
 * @tparam T Generated subject type, such as bento::msg::ImuState.
 */
template<class T> class Publisher {
    Transport* bus_;
    CanardPortID port_;
    std::uint8_t* tid_;
public:
    /** Internal binding constructor. Prefer Node::publisher(). */
    Publisher(Transport* bus, CanardPortID port, std::uint8_t* tid)
        : bus_(bus), port_(port), tid_(tid) {}
    /** Whether a stream slot was allocated for this binding. */
    explicit operator bool() const { return bus_ && tid_; }
    /**
     * Validate, encode and enqueue a complete transfer.
     * @param value Generated message. Borrowed only for this call.
     * @param deadline Absolute monotonic expiry in microseconds on the platform clock.
     * @return False on invalid binding, validation failure or queue pressure.
     * @note Successful enqueue does not confirm delivery. Call Node::spin() regularly.
     */
    bool publish(const T& value, Microseconds deadline) const {
        if (!*this || !detail::valid(value)) return false;
        std::uint8_t buffer[Subject<T>::capacity];
        auto size = sizeof buffer;
        return !Subject<T>::encode(&value,buffer,&size) &&
               detail::enqueue(*bus_,port_,*tid_,deadline,buffer,size);
    }
};

// Fixed capacities are independent of the maximum array length of each profile.
/**
 * Cooperative single-threaded node. Keep callback objects and storage alive until destruction.
 * @tparam Devices Descriptor slots, independent of maximum wire batch length.
 * @tparam Subscriptions Number of distinct incoming subjects.
 * @tparam Publishers Number of distinct outgoing subjects.
 */
template<std::size_t Devices, std::size_t Subscriptions, std::size_t Publishers = 8>
class Node {
    using Listener = detail::Listener;
    using Stream = detail::Stream;
    Platform platform_;
    RuntimeConfig config_;
    Registry<Devices> registry_;
    std::array<Listener,Subscriptions> listeners_{};
    std::array<Stream,Publishers> streams_{};
    std::size_t listening_ = 0, publishing_ = 0;
    bool started_ = false;
    Transport::Handler service_ = nullptr;
    void* service_context_ = nullptr;
    bool motor_commands_ = false, io_commands_ = false;

    static bool receive(void* p, const CanardRxTransfer& rx) {
        auto& node = *static_cast<Node*>(p);
        return detail::route(p,rx,node.listeners_.data(),node.listening_,node.service_,node.service_context_);
    }

    template<class T, class F>
    static bool dispatch(void* context, Listener& sub, const MessageContext& ctx,
                         const CanardRxTransfer& rx) {
        auto& node = *static_cast<Node*>(context);
        T value{};
        auto size = rx.payload_size;
        if (Subject<T>::decode(&value,static_cast<const std::uint8_t*>(rx.payload),&size) ||
            !detail::valid(value)) return false;
        auto& callback = *static_cast<F*>(sub.callback);
        if constexpr (Subject<T>::command) {
            const auto& batch = value.*Subject<T>::field;
            // Do not accept implicit zero extension of a truncated setpoint.
            if (size != 10 + 6*batch.count) return false;
            struct Call { F& fn; const MessageContext& ctx; const T& value; } call{callback,ctx,value};
            auto code = detail::command(node.runtime,node.registry_.data(),node.registry_.size(),
                ctx,value,[](void* p) {
                    auto& c = *static_cast<Call*>(p);
                    return c.fn(c.ctx,c.value);
                },&call);
            if (code != Runtime::Ok) return node.reject(code);
        } else {
            if constexpr (!std::is_same_v<T,msg::Status>) {
                if (sub.filter.device) {
                    auto& batch = value.*Subject<T>::field;
                    std::size_t i = 0;
                    while (i < batch.count && batch.elements[i].device_id != sub.filter.device) ++i;
                    if (i == batch.count) return true;
                    batch.elements[0] = batch.elements[i];
                    batch.count = 1;
                }
            }
            callback(ctx,static_cast<const T&>(value));
        }
        return true;
    }
    bool reject(Runtime::Code code) {
        ++rejected_commands;
        last_rejection = code;
        return true; // Transport decoding succeeded.
    }
    template<class T, class F>
    bool listen(F& callback, Filter filter, CanardPortID port) {
        return !started_ && detail::listen(bus,listeners_.data(),listening_,Subscriptions,
                                           filter,port,Subject<T>::extent,&callback,dispatch<T,F>);
    }
public:
    /** Transport counters, arena diagnostics and explicit TX flush. */
    Transport bus;
    /** Master state machine for authority, faults and local maintenance. */
    Runtime runtime;
    /** Decoded command batches rejected by profile, application or authority checks. */
    std::uint32_t rejected_commands = 0;
    /** Most recent policy rejection. Decode errors are counted separately on bus. */
    Runtime::Code last_rejection = Runtime::Ok;

    /**
     * Construct an unstarted node. No I/O occurs until the application starts it.
     * @param platform Monotonic clock, nonce and nonblocking frame adapters.
     * @param hooks Bounded lifecycle callbacks and invalidation hook.
     * @param config Node identity, controller policy and caller-owned device timers.
     * @param arena Exclusive O1HEAP_ALIGNMENT-aligned memory lasting as long as this node.
     * @param bytes Arena length in bytes.
     * @param frames Maximum queued CAN frames, including transfer fragments.
     */
    Node(Platform platform, LifecycleHooks hooks, RuntimeConfig config,
         void* arena, std::size_t bytes, std::size_t frames)
        : platform_(platform), config_(config), bus(config.node,arena,bytes,frames),
          runtime(platform,hooks,config) {}
    /** Route subscribed RPC transfers separately from subject listeners. */
    void services(Transport::Handler handler, void* context) {
        service_ = handler;
        service_context_ = context;
    }
    /** Borrow the local descriptor table. */
    const Registry<Devices>& devices() const { return registry_; }
    /** Register a device before begin(). See Registry::add() for constraints. */
    bool device(DeviceId id, Profile profile, const char* name, std::uint32_t caps) {
        return !started_ && registry_.add(id,profile,name,caps);
    }
    /**
     * Bind an outgoing type to one application subject.
     * @param port Deployment subject ID, defaulting to the generated example binding.
     * @return A handle valid for the node lifetime, or a false handle on binding failure.
     */
    template<class T> Publisher<T> publisher(CanardPortID port = Subject<T>::port) {
        return {&bus,port,detail::stream(bus,streams_.data(),publishing_,Publishers,port,Subject<T>::port)};
    }
    /**
     * Register a typed observation callback before begin().
     * @param callback Persistent callable taking const MessageContext& and const T&. Copy retained data.
     * @param filter Optional source ID and device ID. A device match delivers a singleton batch.
     * @param port Subject binding in the unregulated range 0 through 6143.
     * @return False for a duplicate port, invalid filter or exhausted listener storage.
     */
    template<class T, class F>
    bool subscribe(F& callback, Filter filter = {}, CanardPortID port = Subject<T>::port) {
        static_assert(!Subject<T>::command, "Use commands() for controlled dispatch");
        if (std::is_same_v<T,msg::Status> && filter.device) return false;
        return listen<T>(callback,filter,port);
    }
    /**
     * Register a controlled motor or I/O endpoint before begin().
     * @param commit Persistent callable taking const MessageContext& and const T&. Validate all local limits before applying any target. Return true only upon atomic acceptance.
     * @param port Command subject binding.
     * @return False for passive nodes or a failed subscription.
     * @warning The callback must be bounded and non-reentrant. Returning false leaves watchdog timestamps unchanged.
     */
    template<class T, class F>
    bool commands(F& commit, CanardPortID port = Subject<T>::port) {
        static_assert(Subject<T>::command);
        if (!config_.controlled || !listen<T>(commit,{},port)) return false;
        if constexpr (std::is_same_v<T,msg::MotorCommand>) motor_commands_ = true;
        else io_commands_ = true;
        return true;
    }
    /**
     * Check required bindings and start initialization once.
     * @param provisioned False requests local maintenance instead of normal startup.
     * @return Initial lifecycle outcome. Poll pending work with spin().
     */
    Outcome begin(bool provisioned = true) {
        return detail::start(started_,bus,platform_,config_,registry_.data(),registry_.size(),
                             motor_commands_,io_commands_,runtime,provisioned);
    }
    /**
     * Service watchdogs, then receive and transmit bounded frame counts.
     * @param budget Maximum frames per direction. Zero services only the runtime.
     * @return Lifecycle outcome. Inspect bus.counters for frame and codec failures.
     */
    Outcome spin(std::size_t budget = 8) {
        return detail::process(started_,platform_,bus,runtime,budget,this,receive);
    }
};
}
