#include <bento/node.hpp>
#include <cstring>

namespace bento::detail {

const Descriptor* lookup(const Descriptor* devices_, std::size_t size_, DeviceId id) {
    for (std::size_t i=0; i<size_; ++i)
        if (devices_[i].device_id == id) return &devices_[i];
    return nullptr;
}

bool insert(Descriptor* devices_, std::size_t& size_, std::size_t Capacity, DeviceId id, Profile profile, const char* name, std::uint32_t capabilities) {
    constexpr std::uint32_t masks[]{0,0x3f3f,7,127,7,0x107};
    const auto code = static_cast<std::uint8_t>(profile);
    if (!id || !name || size_ == Capacity || lookup(devices_,size_,id) || !code || code > 5 ||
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

bool enqueue(Transport& bus, CanardPortID port_, std::uint8_t& tid, Microseconds deadline, const std::uint8_t* buffer, std::size_t size) {
    CanardTransferMetadata meta{CanardPriorityNominal,CanardTransferKindMessage,
                                port_,CANARD_NODE_ID_UNSET,tid};
    if (!bus.push(meta,deadline,buffer,size)) return false;
    tid = (tid + 1U) & 31U;
    return true;
}

bool route(void* node, const CanardRxTransfer& rx, Listener* listeners_, std::size_t listening_, Transport::Handler service_, void* service_context_) {
    if (rx.metadata.transfer_kind != CanardTransferKindMessage)
        return service_ && service_(service_context_,rx);
    const auto src = rx.metadata.remote_node_id;
    if (src == Runtime::nobody) return true;
    for (std::size_t i=0; i<listening_; ++i) {
        auto& sub = listeners_[i];
        if (sub.storage.port_id != rx.metadata.port_id) continue;
        if (sub.filter.source != Runtime::nobody && sub.filter.source != src) return true;
        return sub.invoke(node,sub,{src,rx.metadata.port_id,rx.timestamp_usec},rx);
    }
    return false;
}

Runtime::Code check_target(const Descriptor* d, const bento_motor_Target_0_1& t) {
    if (!d) return Runtime::Invalid;
    if (d->profile != 1 || (t.mode && !(d->capabilities & (1U << (t.mode-1))))) return Runtime::Unsupported;
    return Runtime::Ok;
}

Runtime::Code check_target(const Descriptor* d, const bento_io_Target_0_1& t) {
    if (!d) return Runtime::Invalid;
    if (d->profile != 5 || !(d->capabilities & 256) || !(d->capabilities & (1U << (t.kind-1)))) return Runtime::Unsupported;
    return Runtime::Ok;
}

bool listen(Transport& bus, Listener* listeners, std::size_t& count, std::size_t capacity,
            Filter filter, CanardPortID port, std::size_t extent, void* callback,
            decltype(Listener::invoke) invoke) {
    if (count == capacity || port > 6143 ||
        (filter.source > 127 && filter.source != Runtime::nobody)) return false;
    for (std::size_t i = 0; i < count; ++i)
        if (listeners[i].storage.port_id == port) return false;
    auto& entry = listeners[count];
    if (!bus.subscribe(entry.storage,CanardTransferKindMessage,port,extent)) return false;
    entry.callback = callback;
    entry.filter = filter;
    entry.invoke = invoke;
    ++count;
    return true;
}

template<class T>
Runtime::Code dispatch_command(Runtime& runtime, const Descriptor* devices, std::size_t count,
                      const MessageContext& ctx, const T& value,
                      bool (*commit)(void*), void* context) {
    const auto& batch = value.*Subject<T>::field;
    DeviceId ids[sizeof(batch.elements)/sizeof(batch.elements[0])];
    for (std::size_t i = 0; i < batch.count; ++i) {
        const auto& target = batch.elements[i];
        ids[i] = target.device_id;
        const auto code = check_target(lookup(devices,count,ids[i]),target);
        if (code != Runtime::Ok) return code;
    }
    return runtime.command_batch(ctx,value.destination_node_id,value.generation,
                                 ids,batch.count,commit,context);
}

Runtime::Code command(Runtime& runtime, const Descriptor* devices, std::size_t count,
                      const MessageContext& ctx, const msg::MotorCommand& value,
                      bool (*commit)(void*), void* context) {
    return dispatch_command(runtime,devices,count,ctx,value,commit,context);
}

Runtime::Code command(Runtime& runtime, const Descriptor* devices, std::size_t count,
                      const MessageContext& ctx, const msg::IoCommand& value,
                      bool (*commit)(void*), void* context) {
    return dispatch_command(runtime,devices,count,ctx,value,commit,context);
}

std::uint8_t* stream(Transport& bus, Stream* streams_, std::size_t& publishing_, std::size_t Publishers, CanardPortID port, CanardPortID type) {
    if (bus.valid() && port <= 6143) {
        for (std::size_t i=0; i<publishing_; ++i) {
            auto& s = streams_[i];
            if (s.port == port)
                return s.type == type ? &s.tid : nullptr;
        }
        if (publishing_ < Publishers) {
            auto& s = streams_[publishing_++];
            s = {port,type,0};
            return &s.tid;
        }
    }
    return nullptr;
}

Outcome start(bool& started_, Transport& bus, const Platform& platform_, const RuntimeConfig& config_, const Descriptor* devices, std::size_t count, bool motor_commands_, bool io_commands_, Runtime& runtime, bool provisioned) {
    if (started_) return {Completion::Failed,Runtime::WrongState,0};
    if (!bus.valid() || !platform_.try_send || !platform_.try_receive)
        return {Completion::Failed,Runtime::Unavailable,0};
    if (config_.controlled) {
        if (!config_.devices || config_.count > count)
            return {Completion::Failed,Runtime::Invalid,0};
        for (std::size_t i=0; i<config_.count; ++i) {
            const auto* d = lookup(devices,count,config_.devices[i].id);
            if (!d || !((d->profile == 1 && motor_commands_) ||
                        (d->profile == 5 && (d->capabilities & 256) && io_commands_)))
                return {Completion::Failed,Runtime::Unavailable,0};
        }
    }
    started_ = true;
    return runtime.begin(provisioned);
}

Outcome process(bool started_, const Platform& platform_, Transport& bus, Runtime& runtime, std::size_t budget, void* context, Transport::Handler receive) {
    if (!started_ || !platform_.now) return {Completion::Failed,Runtime::WrongState,0};
    auto out = runtime.spin();
    Frame frame{};
    for (std::size_t i=0; i<budget && platform_.try_receive(platform_.context,frame); ++i)
        bus.receive(platform_.now(platform_.context),frame,context,receive);
    for (std::size_t i=0; i<budget && bus.queued(); ++i)
        if (!bus.transmit(platform_.now(platform_.context),platform_.context,platform_.try_send)) break;
    return out;
}
}
