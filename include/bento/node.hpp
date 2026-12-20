/**
 * @file
 * Bounded C++ node, device registry and typed subjects.
 */
#pragma once
#include <bento/subjects.hpp>
#include <bento/runtime.hpp>
#include <bento/transport.hpp>
#include <array>
#include <cstring>
#include <type_traits>

namespace bento {
/** Device profiles encoded by the generated DeviceDescriptor type. */
enum class Profile : std::uint8_t { Motor=1, Imu, Battery, Power, Io };
/** Wire descriptor with an inline name of at most 48 bytes. */
using Descriptor = bento_node_DeviceDescriptor_0_1;

/**
 * Fixed-storage descriptor table, enumerated in insertion order.
 * @tparam Capacity Maximum number of local devices, up to 255.
 */
template<std::size_t Capacity> class Registry {
    static_assert(Capacity <= 255);
    std::array<Descriptor,Capacity> devices_{};
    std::size_t size_ = 0;
public:
    /** Return the number of registered devices. */
    std::size_t size() const { return size_; }
    /** Look up a zero-based enumeration index. Returns nullptr if out of range. */
    const Descriptor* at(std::size_t index) const {
        return index < size_ ? &devices_[index] : nullptr;
    }
    /** Look up a stable, nonzero device ID. Returns nullptr if unknown. */
    const Descriptor* find(DeviceId id) const {
        for (std::size_t i=0; i<size_; ++i)
            if (devices_[i].device_id == id) return &devices_[i];
        return nullptr;
    }
    /**
     * Copy one local descriptor into the table.
     * @param id Nonzero device ID unique within this node.
     * @param profile Application profile used to validate capability bits.
     * @param name Null-terminated name of at most 48 bytes.
     * @param capabilities Profile-specific bit mask from spec/03-messages.md.
     * @return False on invalid input, duplicate ID or exhausted capacity.
     */
    bool add(DeviceId id, Profile profile, const char* name, std::uint32_t capabilities) {
        constexpr std::uint32_t masks[]{0,0x3f3f,7,127,7,0x107};
        const auto code = static_cast<std::uint8_t>(profile);
        if (!id || !name || size_ == Capacity || find(id) || !code || code > 5 ||
            (capabilities & ~masks[code])) return false;
        const auto len = std::strlen(name);
        if (len > sizeof(Descriptor{}.friendly_name.elements)) return false;
        auto& d = devices_[size_++];
        d.device_id = id;
        d.profile = code;
        d.capabilities = capabilities;
        d.friendly_name.count = len;
        std::memcpy(d.friendly_name.elements,name,len);
        return true;
    }
};

/** Observation filter. Apply source selection before decoding, then device selection. */
struct Filter {
    NodeId source = Runtime::nobody; // any non-anonymous publisher
    DeviceId device = 0;            // all entries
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
        CanardTransferMetadata meta{CanardPriorityNominal,CanardTransferKindMessage,
                                    port_,CANARD_NODE_ID_UNSET,*tid_};
        if (Subject<T>::encode(&value,buffer,&size) ||
            !bus_->push(meta,deadline,buffer,size)) return false;
        *tid_ = (*tid_ + 1U) & 31U;
        return true;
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
    struct Listener {
        CanardRxSubscription storage{};
        Filter filter{};
        void* callback{};
        bool (*invoke)(Node&, Listener&, const MessageContext&, const CanardRxTransfer&){};
    };
    struct Stream {
        CanardPortID port;
        CanardPortID type;
        std::uint8_t tid;
    };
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
    Microseconds now() const { return platform_.now(platform_.context); }

    static bool receive(void* p, const CanardRxTransfer& rx) {
        auto& node = *static_cast<Node*>(p);
        if (rx.metadata.transfer_kind != CanardTransferKindMessage)
            return node.service_ && node.service_(node.service_context_,rx);
        const auto src = rx.metadata.remote_node_id;
        if (src == Runtime::nobody) return true;
        for (std::size_t i=0; i<node.listening_; ++i) {
            auto& sub = node.listeners_[i];
            if (sub.storage.port_id != rx.metadata.port_id) continue;
            if (sub.filter.source != Runtime::nobody && sub.filter.source != src) return true;
            return sub.invoke(node,sub,{src,rx.metadata.port_id,rx.timestamp_usec},rx);
        }
        return false;
    }

    template<class T, class F>
    static bool dispatch(Node& node, Listener& sub, const MessageContext& ctx,
                         const CanardRxTransfer& rx) {
        T value{};
        auto size = rx.payload_size;
        if (Subject<T>::decode(&value,static_cast<const std::uint8_t*>(rx.payload),&size) ||
            !detail::valid(value)) return false;
        auto& callback = *static_cast<F*>(sub.callback);
        if constexpr (Subject<T>::command) {
            const auto& batch = value.*Subject<T>::field;
            // Do not accept implicit zero extension of a truncated setpoint.
            if (size != 10 + 6*batch.count) return false;
            DeviceId ids[sizeof(batch.elements)/sizeof(batch.elements[0])];
            for (std::size_t i=0; i<batch.count; ++i) {
                const auto& t = batch.elements[i];
                ids[i] = t.device_id;
                const auto* d = node.registry_.find(ids[i]);
                if (!d) return node.reject(Runtime::Invalid);
                if constexpr (std::is_same_v<T,msg::MotorCommand>) {
                    if (d->profile != 1 || (t.mode && !(d->capabilities & (1U << (t.mode-1)))))
                        return node.reject(Runtime::Unsupported);
                } else {
                    if (d->profile != 5 || !(d->capabilities & 256) ||
                        !(d->capabilities & (1U << (t.kind-1)))) return node.reject(Runtime::Unsupported);
                }
            }
            struct Call { F& fn; const MessageContext& ctx; const T& value; } call{callback,ctx,value};
            auto code = node.runtime.command_batch(ctx,value.destination_node_id,value.generation,
                ids,batch.count,[](void* p) {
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
        if (started_ || listening_ == Subscriptions || port > 6143 ||
            (filter.source > 127 && filter.source != Runtime::nobody)) return false;
        for (std::size_t i=0; i<listening_; ++i)
            if (listeners_[i].storage.port_id == port) return false;
        auto& entry = listeners_[listening_];
        if (!bus.subscribe(entry.storage,CanardTransferKindMessage,port,Subject<T>::extent)) return false;
        entry.callback = &callback;
        entry.filter = filter;
        entry.invoke = dispatch<T,F>;
        ++listening_;
        return true;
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
        if (bus.valid() && port <= 6143) {
            for (std::size_t i=0; i<publishing_; ++i) {
                auto& s = streams_[i];
                if (s.port == port)
                    return {&bus,port,s.type == Subject<T>::port ? &s.tid : nullptr};
            }
            if (publishing_ < Publishers) {
                auto& s = streams_[publishing_++];
                s = {port,Subject<T>::port,0};
                return {&bus,port,&s.tid};
            }
        }
        return {nullptr,port,nullptr};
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
        if (started_) return {Completion::Failed,Runtime::WrongState,0};
        if (!bus.valid() || !platform_.try_send || !platform_.try_receive)
            return {Completion::Failed,Runtime::Unavailable,0};
        if (config_.controlled) {
            if (!config_.devices || config_.count > registry_.size())
                return {Completion::Failed,Runtime::Invalid,0};
            for (std::size_t i=0; i<config_.count; ++i) {
                const auto* d = registry_.find(config_.devices[i].id);
                if (!d || !((d->profile == 1 && motor_commands_) ||
                            (d->profile == 5 && (d->capabilities & 256) && io_commands_)))
                    return {Completion::Failed,Runtime::Unavailable,0};
            }
        }
        started_ = true;
        return runtime.begin(provisioned);
    }
    /**
     * Service watchdogs, then receive and transmit bounded frame counts.
     * @param budget Maximum frames per direction. Zero services only the runtime.
     * @return Lifecycle outcome. Inspect bus.counters for frame and codec failures.
     */
    Outcome spin(std::size_t budget = 8) {
        if (!started_ || !platform_.now) return {Completion::Failed,Runtime::WrongState,0};
        auto out = runtime.spin();
        Frame frame{};
        for (std::size_t i=0; i<budget && platform_.try_receive(platform_.context,frame); ++i)
            bus.receive(now(),frame,this,receive);
        for (std::size_t i=0; i<budget && bus.queued(); ++i)
            if (!bus.transmit(now(),platform_.context,platform_.try_send)) break;
        return out;
    }
};
}
