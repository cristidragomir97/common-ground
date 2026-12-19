/**
 * @file
 * Portable lifecycle and controller authority.
 */
#pragma once
#include <cg/api_contract.hpp>
#include <commonground/node/Status_0_1.h>

namespace cg {
/** Caller-owned per-device timer. Supply an ID and maximum age in microseconds. */
struct DeviceTimer {
    DeviceId id;
    Microseconds max_age;
    Microseconds last = 0;
    bool seen = false;
};

/** Local lifecycle policy. Timer storage must outlive the runtime. */
struct RuntimeConfig {
    /** Local CAN node ID, 0 through 127. */
    NodeId node;
    /** Optional backup controller ID, 1 through 127 or 255 for absent. */
    NodeId backup;
    /** Require a grant and per-device freshness checks. */
    bool controlled;
    /** Activate after successful configuration on passive nodes only. */
    bool auto_activate;
    /** Maximum microseconds from acquisition to activation. */
    Microseconds startup;
    /** Maximum microseconds after activation for each first target. */
    Microseconds grace;
    /** Borrowed array of unique controlled-device timers. */
    DeviceTimer* devices;
    /** Number of timers, independent of the descriptor count. */
    std::size_t count;
};

/** Single-threaded lifecycle, controller grants and per-device freshness checks. */
class Runtime {
public:
    using Status = commonground_node_Status_0_1;
    enum State : std::uint8_t { Initializing, Ready, Active, Restarting, Fault, Maintenance };
    enum Code : std::uint8_t { Ok, Unsupported, Invalid, WrongState, Busy, Timeout,
                               Unauthorized, Unavailable, HardwareFailure, PowerUnavailable, Stale };
    static constexpr NodeId nobody = 255;

    /** Copy callback tables and policy. Referenced storage remains caller-owned. */
    Runtime(Platform platform, LifecycleHooks hooks, RuntimeConfig config);
    Runtime(const Runtime&) = delete;
    Runtime& operator=(const Runtime&) = delete;
    /** Borrow the current generated status until the next runtime operation. */
    const Status& status() const { return state_; }
    /** Start once. Pass false for missing provisioning and local maintenance. */
    Outcome begin(bool provisioned = true);
    /** Check watchdogs, poll pending work or update the active application. */
    Outcome spin();
    /** Assign a configured source using this boot nonce and a fresh nonzero grant. */
    Outcome acquire(NodeId source, std::uint64_t boot, std::uint64_t grant);
    /** Release the matching owner and grant through the restart path. */
    Outcome revoke(NodeId source, std::uint64_t boot, std::uint64_t grant);
    /** Request activation under a matching grant. Confirm completion before commanding. */
    Outcome activate(NodeId source, std::uint64_t boot, std::uint64_t grant);
    /** Invalidate targets and request quiescence while retaining the grant. */
    Outcome deactivate(NodeId source, std::uint64_t boot, std::uint64_t grant);
    /** Recover an unowned faulted node for a configured controller on this boot. */
    Outcome recover(NodeId source, std::uint64_t boot);
    /** Request local recovery of a latched fault. */
    Outcome local_recover();
    /** Request local-only maintenance after stopping and clearing authority. */
    Outcome enter_maintenance();
    /** Exit local maintenance and reinitialize without clearing a latched fault. */
    Outcome exit_maintenance();
    /** Latch the first blocking fault. Device zero denotes a node-wide fault. */
    Outcome fault(std::uint16_t code, DeviceId device, std::uint32_t detail);
    // Call only after profile validation. The callback commits this one target.
    /** Submit one validated target using the same rules as command_batch(). */
    Code command(MessageContext msg, NodeId destination, std::uint64_t grant,
                 DeviceId device, bool (*commit)(void*), void* context);

    /**
     * Check all addressed devices before committing or refreshing any timer.
     * @param msg Transport source, subject and first-frame monotonic receipt time.
     * @param destination Addressed node ID.
     * @param grant Current nonzero controller generation.
     * @param ids Nonzero distinct device IDs.
     * @param count Number of entries in ids.
     * @param commit Invoked once after all checks. Return false to reject all targets.
     * @param context Passed through to commit.
     * @return Ok on acceptance, otherwise a protocol result code.
     */
    Code command_batch(MessageContext msg, NodeId destination, std::uint64_t grant,
                       const DeviceId* ids, std::size_t count, bool (*commit)(void*), void* context);

private:
    enum class Step { Idle, Init, Configure, Activate, Stop, Reset, Recover, Enter, Exit };
    Platform platform_;
    LifecycleHooks hooks_;
    RuntimeConfig config_;
    Status state_{};
    Step step_ = Step::Idle;
    Reason reason_ = Reason::Requested;
    Microseconds since_ = 0, updated_ = 0;
    std::uint64_t retired_[2]{}; // Last released generation per candidate.
    bool started_ = false;
    Microseconds now() const { return platform_.now(platform_.context); }
    bool candidate(NodeId) const;
    Code check(NodeId, std::uint64_t, std::uint64_t);
    bool expired(Microseconds) const;
    void clear_targets();
    Outcome run(Step);
    Outcome finish(Outcome);
    Outcome stop(Reason);
    Outcome stopped();
    Outcome latch();
};
} // namespace cg
