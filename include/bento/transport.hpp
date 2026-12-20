/**
 * @file
 * Portable Cyphal/CAN FD transport.
 */
#pragma once
#include <bento/api_contract.hpp>
#include <canard.h>
#include <o1heap.h>

namespace bento {
/** Cumulative frame, queue and decoding diagnostics. */
struct Counters {
    std::uint32_t rejected{}, blocked{}, expired{}, rx_errors{}, decode_errors{};
};

/** Single-interface libcanard instance using one exclusive O1Heap arena. */
class Transport {
public:
    using Handler = bool (*)(void*, const CanardRxTransfer&);
    /** Bind a local node ID and an aligned, caller-owned arena with a frame queue limit. */
    Transport(NodeId id, void* arena, std::size_t bytes, std::size_t frames);
    Transport(const Transport&) = delete;
    Transport& operator=(const Transport&) = delete;
    /** Return whether the node ID, arena and queue were accepted. */
    bool valid() const { return heap_ != nullptr; }
    // Subscription storage must remain stable for the lifetime of the transport.
    /** Bind stable subscription storage for the transport lifetime. Extent is in bytes. */
    bool subscribe(CanardRxSubscription&, CanardTransferKind, CanardPortID, std::size_t extent);
    /** Enqueue serialized bytes with an absolute expiry in microseconds. False on failure. */
    bool push(CanardTransferMetadata, Microseconds deadline, const void*, std::size_t);
    // Each call consumes at most one frame. A blocked send retains the frame.
    /** Attempt one frame. Return true if sent or expired. Retain blocked frames for retry. */
    bool transmit(Microseconds now, void*, bool (*send)(void*, const Frame&));
    // The handler may only borrow the payload until it returns.
    /** Process one frame. Return true on a completed, accepted transfer. The handler borrows payload storage only until return. */
    bool receive(Microseconds now, const Frame&, void*, Handler);
    /** Discard all queued transmissions and reclaim their arena storage. */
    void flush();
    /** Count pending frames including fragments. */
    std::size_t queued() const { return queue_.size; }
    /** Read allocator capacity, high-water mark and failure counts. */
    O1HeapDiagnostics memory() const { return heap_ ? o1heapGetDiagnostics(heap_) : O1HeapDiagnostics{}; }
    Counters counters{};
private:
    O1HeapInstance* heap_{};
    CanardInstance bus_;
    CanardTxQueue queue_;
    void pop();
};
}
