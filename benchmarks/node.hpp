#pragma once
#include <cg/transport.hpp>
#include <cg/runtime.hpp>
#include <cg/example_ports.h>
#include <cg/messages.h>
#include <cmath>

namespace bench {
using namespace cg;
using Command = commonground_motor_Command_0_2;
using State = commonground_motor_State_0_2;
constexpr auto command_port = CG_EXAMPLE_SUBJECT_MOTOR_COMMAND;
constexpr auto state_port = CG_EXAMPLE_SUBJECT_MOTOR_STATE;
inline CanardTransferMetadata metadata(CanardPortID port, std::uint8_t tid) {
    return {CanardPriorityNominal, CanardTransferKindMessage, port, CANARD_NODE_ID_UNSET, tid};
}
inline Outcome ok(void*) { return {Completion::Succeeded, 0, 0}; }
inline Outcome stop(void* p, Reason) { return ok(p); }

// Synthetic echo node. No hardware outputs. Only the velocity fixture is accepted.
template<unsigned N>
struct Node {
    alignas(O1HEAP_ALIGNMENT) std::uint8_t arena[4096];
    Transport bus{10, arena, sizeof arena, 12};
    CanardRxSubscription sub{}, services[5]{}, heartbeat{};
    static constexpr auto authority = CG_EXAMPLE_SERVICE_NODE_AUTHORITY;
    static constexpr auto action = CG_EXAMPLE_SERVICE_NODE_ACTION;
    DeviceTimer timers[N]{};
    float targets[N]{};
    Microseconds clock = 1;
    unsigned count;
    static Node& get(void* p) { return *static_cast<Node*>(p); }
    Platform platform{this, [](void* p){return get(p).clock;},
        [](void*) -> std::uint64_t {return 77;}, nullptr, nullptr};
    LifecycleHooks hooks{this, ok, ok, ok, stop, stop, ok,
        [](void*, std::uint16_t, DeviceId, std::uint32_t){}, ok, ok, ok, nullptr,
        [](void* p){ for (auto& t : get(p).targets) t = 0; get(p).bus.flush(); }};
    Runtime runtime;
    explicit Node(unsigned n): count(n), runtime(platform, hooks, {10, 2, true, false,
        1000000, 1000000, timers, n}) {}
    bool start() {
        if (!count || count > N || count > 16) return false;
        for (unsigned i=0; i<count; ++i) timers[i] = {DeviceId(i+1), 1000000};
        return bus.subscribe(sub, CanardTransferKindMessage, command_port,
                             commonground_motor_Command_0_2_EXTENT_BYTES_) &&
               bus.subscribe(services[0], CanardTransferKindRequest, authority,
                             commonground_node_Authority_Request_0_1_EXTENT_BYTES_) &&
               bus.subscribe(services[1], CanardTransferKindRequest, action,
                             commonground_node_Action_Request_0_1_EXTENT_BYTES_) &&
               bus.subscribe(services[2], CanardTransferKindRequest, CG_EXAMPLE_SERVICE_NODE_GET_IDENTITY, 0) &&
               bus.subscribe(services[3], CanardTransferKindRequest, CG_EXAMPLE_SERVICE_NODE_GET_DEVICE,
                             commonground_node_GetDevice_Request_0_1_EXTENT_BYTES_) &&
               bus.subscribe(services[4], CanardTransferKindRequest, 430, 0) &&
               bus.subscribe(heartbeat, CanardTransferKindMessage, 7509, 7) &&
               !runtime.begin().result_code;
    }
    // Only the two setup operations used by this benchmark are implemented.
    template<class Request, class Response, auto decode, auto encode>
    bool setup(const CanardRxTransfer& transfer) {
        Request req{};
        Response res{};
        auto len = transfer.payload_size;
        if (decode(&req, static_cast<const std::uint8_t*>(transfer.payload), &len) ||
            len != 17 || req.operation != 1) return false;
        auto meta = transfer.metadata;
        const auto src = meta.remote_node_id;
        const auto out = meta.port_id == authority ?
            runtime.acquire(src, req.boot_nonce, req.generation) :
            runtime.activate(src, req.boot_nonce, req.generation);
        res.result.code = out.result_code;
        res.status = runtime.status();
        meta.transfer_kind = CanardTransferKindResponse;
        std::uint8_t bytes[64];
        len = sizeof bytes;
        return !encode(&res, bytes, &len) && bus.push(meta, clock+100000, bytes, len);
    }
    static bool handle(void* p, const CanardRxTransfer& transfer) {
        auto& self = get(p);
        if (transfer.metadata.transfer_kind == CanardTransferKindRequest) {
            if (transfer.metadata.port_id == authority)
                return self.template setup<commonground_node_Authority_Request_0_1,
                    commonground_node_Authority_Response_0_1,
                    commonground_node_Authority_Request_0_1_deserialize_,
                    commonground_node_Authority_Response_0_1_serialize_>(transfer);
            if (transfer.metadata.port_id == action)
                return self.template setup<commonground_node_Action_Request_0_1,
                    commonground_node_Action_Response_0_1,
                    commonground_node_Action_Request_0_1_deserialize_,
                    commonground_node_Action_Response_0_1_serialize_>(transfer);
            return false;
        }
        if (transfer.metadata.port_id != command_port) return false;
        Command c{};
        auto len = transfer.payload_size;
        if (commonground_motor_Command_0_2_deserialize_(&c,
            static_cast<const std::uint8_t*>(transfer.payload), &len) ||
            c.motors.count != self.count || len != 10 + self.count*6) return false;
        for (unsigned i=0; i<self.count; ++i) {
            const auto& t = c.motors.elements[i];
            if (t.device_id != i+1 || t.mode != 2 || !std::isfinite(t.value)) return false;
        }
        DeviceId ids[16];
        for (unsigned i=0; i<self.count; ++i) ids[i] = c.motors.elements[i].device_id;
        MessageContext ctx{transfer.metadata.remote_node_id, command_port, transfer.timestamp_usec};
        struct Batch { Node& node; const Command& cmd; } batch{self,c};
        auto code = self.runtime.command_batch(ctx,c.destination_node_id,c.generation,ids,self.count,
            [](void* p) {
                auto& b = *static_cast<Batch*>(p);
                for (unsigned i=0; i<b.node.count; ++i)
                    b.node.targets[i] = b.cmd.motors.elements[i].value;
                return true;
            },&batch);
        if (code != Runtime::Ok) return false;
        return self.reply(transfer.metadata.transfer_id);
    }
    bool reply(std::uint8_t tid) {
        State state{};
        state.motors.count = count;
        for (unsigned i=0; i<count; ++i) {
            auto& m = state.motors.elements[i];
            m.device_id = i+1;
            m.mode = 2;
            m.valid = 2;
            m.velocity_rad_s = targets[i];
        }
        std::uint8_t bytes[commonground_motor_State_0_2_SERIALIZATION_BUFFER_SIZE_BYTES_];
        auto size = sizeof bytes;
        return !commonground_motor_State_0_2_serialize_(&state, bytes, &size) &&
               bus.push(metadata(state_port, tid), clock+100000, bytes, size);
    }
};
}
