/**
 * @file
 * Platform callbacks shared by the runtime and C++ SDK.
 */
#pragma once
#include <cstddef>
#include <cstdint>

namespace bento {
// Wire message types are exclusively generated from DSDL.
using NodeId = std::uint8_t;
using DeviceId = std::uint8_t;
using Microseconds = std::uint64_t;
/** One extended CAN frame with up to 64 data bytes. */
struct Frame {
    std::uint32_t extended_id;
    std::uint8_t size;
    std::uint8_t payload[64];
};
/** Application adapter table. All callbacks receive context as the first argument. */
struct Platform {
    void* context;
    /** Nondecreasing local clock in microseconds. */
    Microseconds (*now)(void*);
    /** Provide a fresh nonzero boot nonce. */
    std::uint64_t (*fresh_nonce)(void*);
    /** Read at most one frame without waiting. False when unavailable. */
    bool (*try_receive)(void*, Frame&);
    /** Attempt one frame without waiting. False retains it for retry. */
    bool (*try_send)(void*, const Frame&);
};
/** Cause supplied to deactivation and restart hooks. */
enum class Reason : std::uint8_t {
    Requested, ControllerLost, AuthorityRevoked, Fault, Maintenance, Restart
};
/** Pending work is polled by subsequent runtime spins. */
enum class Completion : std::uint8_t { Succeeded, Failed, Pending };
/** Lifecycle completion, protocol result code and application detail. */
struct Outcome {
    Completion completion;
    std::uint8_t result_code;
    std::uint32_t detail;
};
/** Transport source ID, subject ID and first-frame processing time in microseconds. */
struct MessageContext {
    NodeId source;
    std::uint16_t subject;
    Microseconds received_at;
};
// Callbacks are invoked by the master state machine. Pending completion must
// be polled by runtime/application without blocking; do not re-invoke begin hooks.
/**
 * Bounded non-reentrant callbacks. All hooks except on_update are required.
 * A successful stop must confirm quiescence. Pending hooks are not invoked a second time.
 */
struct LifecycleHooks {
    void* context;
    /** Initialize local resources. Failure initiates the fault path. */
    Outcome (*on_init)(void*);
    /** Apply validated configuration before entering READY. */
    Outcome (*on_configure)(void*);
    /** Prepare for fresh targets without replaying old commands. */
    Outcome (*on_activate)(void*);
    /** Request the application stop policy. Succeed only once quiescent. */
    Outcome (*on_deactivate)(void*, Reason);
    /** Reset application state after targets and authority have been invalidated. */
    Outcome (*on_restart)(void*, Reason);
    /** Verify that the blocking fault has cleared before restart. */
    Outcome (*on_recover)(void*);
    /** Receive the latched fault code, affected device ID and detail word. */
    void (*on_fault)(void*, std::uint16_t, DeviceId, std::uint32_t);
    /** Open local maintenance after quiescence has been confirmed. */
    Outcome (*on_maintenance_enter)(void*);
    /** Finish servicing before reinitialization. */
    Outcome (*on_maintenance_exit)(void*);
    /** Advance the current operation once without waiting. */
    Outcome (*poll_pending)(void*);
    /** Optional active-state update. Elapsed time is in microseconds. */
    void (*on_update)(void*, Microseconds);
    // Synchronously discard application targets and cancel any pending work.
    /** Synchronously discard targets and cancel outstanding application work. */
    void (*invalidate)(void*) = nullptr;
};
/** Caller-supplied nonblocking byte stream for local configuration. */
struct Console {
    void* context;
    // Return number of bytes processed; must not block.
    std::size_t (*read)(void*, char*, std::size_t);
    std::size_t (*write)(void*, const char*, std::size_t);
};
} // namespace bento
