#include <bento/transport.hpp>
#include <cstring>

namespace bento {
namespace {
void* allocate(CanardInstance* bus, std::size_t size) {
    return o1heapAllocate(static_cast<O1HeapInstance*>(bus->user_reference), size);
}
void release(CanardInstance* bus, void* ptr) {
    if (ptr) o1heapFree(static_cast<O1HeapInstance*>(bus->user_reference), ptr);
}
}
Transport::Transport(NodeId id, void* arena, std::size_t bytes, std::size_t frames)
    : bus_(canardInit(allocate, release)), queue_(canardTxInit(frames, CANARD_MTU_CAN_FD)) {
    if (id > CANARD_NODE_ID_MAX || !frames || !arena || bytes < o1heapMinArenaSize ||
        reinterpret_cast<std::uintptr_t>(arena) % O1HEAP_ALIGNMENT) return;
    heap_ = o1heapInit(arena, bytes);
    bus_.user_reference = heap_;
    bus_.node_id = id;
}
bool Transport::subscribe(CanardRxSubscription& sub, CanardTransferKind kind,
                          CanardPortID port, std::size_t extent) {
    return valid() && canardRxSubscribe(&bus_, kind, port, extent,
        CANARD_DEFAULT_TRANSFER_ID_TIMEOUT_USEC, &sub) >= 0;
}
bool Transport::push(CanardTransferMetadata meta, Microseconds deadline,
                     const void* data, std::size_t size) {
    if (!valid() || size > 65535 || canardTxPush(&queue_, &bus_, deadline, &meta, size, data) <= 0) {
        ++counters.rejected;
        return false;
    }
    return true;
}
void Transport::pop() {
    release(&bus_, canardTxPop(&queue_, canardTxPeek(&queue_)));
}
void Transport::flush() {
    while (queue_.size) pop();
}
bool Transport::transmit(Microseconds now, void* ctx, bool (*send)(void*, const Frame&)) {
    const auto* item = canardTxPeek(&queue_);
    if (!item) return false;
    if (now >= item->tx_deadline_usec) {
        ++counters.expired;
    } else {
        Frame f{item->frame.extended_can_id, static_cast<std::uint8_t>(item->frame.payload_size), {}};
        std::memcpy(f.payload, item->frame.payload, f.size);
        if (!send || !send(ctx, f)) {
            ++counters.blocked;
            return false;
        }
    }
    pop();
    return true;
}
bool Transport::receive(Microseconds now, const Frame& f, void* ctx, Handler handler) {
    if (!valid() || !handler || !f.size || f.size > 64 ||
        CanardCANDLCToLength[CanardCANLengthToDLC[f.size]] != f.size) {
        ++counters.rx_errors;
        return false;
    }
    const CanardFrame frame{f.extended_id, f.size, f.payload};
    CanardRxTransfer transfer{};
    const auto rc = canardRxAccept(&bus_, now, &frame, 0, &transfer, nullptr);
    if (rc < 0) ++counters.rx_errors;
    if (rc != 1) return false;
    const bool ok = handler(ctx, transfer);
    release(&bus_, transfer.payload);
    if (!ok) ++counters.decode_errors;
    return ok;
}
}
