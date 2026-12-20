#include <bento/runtime.hpp>

namespace bento {
namespace {
Outcome result(Runtime::Code code) {
    return {code == Runtime::Ok ? Completion::Succeeded : Completion::Failed, code, 0};
}
}

Runtime::Runtime(Platform p, LifecycleHooks h, RuntimeConfig c)
    : platform_(p), hooks_(h), config_(c) {
    state_.owner_node_id = nobody;
}

Outcome Runtime::begin(bool provisioned) {
    if (started_) return result(WrongState);
    const auto& c = config_;
    const auto& h = hooks_;
    if (!platform_.now || !platform_.fresh_nonce || !h.on_init || !h.on_configure ||
        !h.on_activate || !h.on_deactivate || !h.on_restart || !h.on_recover ||
        !h.on_fault || !h.on_maintenance_enter || !h.on_maintenance_exit ||
        !h.poll_pending || !h.invalidate || c.node > 127 ||
        (c.backup != nobody && (!c.backup || c.backup > 127)) ||
        (c.controlled && (c.auto_activate || !c.startup || !c.grace || !c.count)) ||
        c.count > 255 || (c.count && !c.devices)) return result(Invalid);
    for (std::size_t i = 0; i < c.count; ++i) {
        if (!c.devices[i].id || !c.devices[i].max_age) return result(Invalid);
        for (std::size_t j = 0; j < i; ++j)
            if (c.devices[i].id == c.devices[j].id) return result(Invalid);
    }
    state_.boot_nonce = platform_.fresh_nonce(platform_.context);
    if (!state_.boot_nonce) return result(Invalid);
    started_ = true;
    updated_ = now();
    clear_targets();
    return provisioned ? run(Step::Init) : stop(Reason::Maintenance);
}

void Runtime::clear_targets() {
    for (std::size_t i = 0; i < config_.count; ++i) config_.devices[i].seen = false;
    hooks_.invalidate(hooks_.context);
}

bool Runtime::candidate(NodeId source) const {
    return config_.controlled && (source == 0 || (source != nobody && source == config_.backup));
}

bool Runtime::expired(Microseconds time) const {
    if (!state_.generation) return false;
    if (state_.state == Ready) return time - since_ >= config_.startup;
    if (state_.state == Active) {
        for (std::size_t i = 0; i < config_.count; ++i) {
            const auto& d = config_.devices[i];
            if (d.seen ? time - d.last >= d.max_age : time - since_ >= config_.grace)
                return true;
        }
    }
    return false;
}

Runtime::Code Runtime::check(NodeId source, std::uint64_t boot, std::uint64_t grant) {
    if (!started_) return WrongState;
    if (expired(now())) {
        stop(Reason::ControllerLost);
        return Timeout;
    }
    if (!candidate(source)) return Unauthorized;
    if (!grant) return Invalid;
    if (boot != state_.boot_nonce) return Stale;
    if (state_.generation && state_.owner_node_id != source) return Unauthorized;
    if (state_.generation && state_.generation != grant) return Stale;
    return Ok;
}

Outcome Runtime::acquire(NodeId source, std::uint64_t boot, std::uint64_t grant) {
    const auto code = check(source, boot, grant);
    if (code != Ok) return result(code);
    if (step_ != Step::Idle) return result(Busy);
    if (state_.generation) return result(Ok); // Retry never extends the startup window.
    if (state_.state != Ready || !state_.quiescent) return result(WrongState);
    if (retired_[source != 0] == grant) return result(Stale);
    state_.owner_node_id = source;
    state_.generation = grant;
    since_ = now();
    return result(Ok);
}

Outcome Runtime::revoke(NodeId source, std::uint64_t boot, std::uint64_t grant) {
    const auto code = check(source, boot, grant);
    if (code != Ok) return result(code);
    if (!state_.generation) return result(WrongState);
    return stop(Reason::AuthorityRevoked);
}

Outcome Runtime::activate(NodeId source, std::uint64_t boot, std::uint64_t grant) {
    const auto code = check(source, boot, grant);
    if (code != Ok) return result(code);
    if (step_ != Step::Idle) return result(Busy);
    if (!state_.generation || state_.state != Ready || !state_.quiescent) return result(WrongState);
    return run(Step::Activate);
}

Outcome Runtime::deactivate(NodeId source, std::uint64_t boot, std::uint64_t grant) {
    const auto code = check(source, boot, grant);
    if (code != Ok) return result(code);
    if (step_ != Step::Idle) return result(Busy);
    if (!state_.generation || state_.state != Active) return result(WrongState);
    return stop(Reason::Requested);
}

Runtime::Code Runtime::command(MessageContext msg, NodeId dest, std::uint64_t grant,
                               DeviceId id, bool (*commit)(void*), void* context) {
    return command_batch(msg, dest, grant, &id, 1, commit, context);
}

Runtime::Code Runtime::command_batch(MessageContext msg, NodeId dest, std::uint64_t grant,
                                     const DeviceId* ids, std::size_t count,
                                     bool (*commit)(void*), void* context) {
    const auto code = check(msg.source, state_.boot_nonce, grant);
    if (code != Ok) return code;
    if (dest != config_.node) return Unauthorized;
    if (step_ != Step::Idle || state_.state != Active || !state_.generation) return WrongState;
    if (!ids || !count || count > config_.count || !commit) return Invalid;
    const auto time = now();
    if (msg.received_at < since_ || msg.received_at > time) return Stale;

    // One bit per ID. Check every timer before letting the application commit.
    std::uint32_t selected[8]{};
    for (std::size_t i = 0; i < count; ++i) {
        const auto id = ids[i];
        const auto bit = std::uint32_t{1} << (id % 32);
        if (!id || (selected[id / 32] & bit)) return Invalid;
        selected[id / 32] |= bit;
    }
    std::size_t matched = 0;
    for (std::size_t i = 0; i < config_.count; ++i) {
        const auto& d = config_.devices[i];
        if (!(selected[d.id / 32] & (std::uint32_t{1} << (d.id % 32)))) continue;
        if (time - msg.received_at >= d.max_age || (d.seen && msg.received_at <= d.last))
            return Stale;
        ++matched;
    }
    if (matched != count || !commit(context)) return Invalid;
    for (std::size_t i = 0; i < config_.count; ++i) {
        auto& d = config_.devices[i];
        if (selected[d.id / 32] & (std::uint32_t{1} << (d.id % 32))) {
            d.last = msg.received_at;
            d.seen = true;
        }
    }
    return Ok;
}

Outcome Runtime::recover(NodeId source, std::uint64_t boot) {
    if (!candidate(source)) return result(Unauthorized);
    if (boot != state_.boot_nonce) return result(Stale);
    return local_recover();
}

Outcome Runtime::local_recover() {
    if (step_ != Step::Idle || state_.state != Fault) return result(WrongState);
    return run(Step::Recover);
}

Outcome Runtime::enter_maintenance() {
    if (!started_ || step_ != Step::Idle || state_.state == Maintenance) return result(WrongState);
    return stop(Reason::Maintenance);
}

Outcome Runtime::exit_maintenance() {
    if (step_ != Step::Idle || state_.state != Maintenance) return result(WrongState);
    return run(Step::Exit);
}

Outcome Runtime::fault(std::uint16_t code, DeviceId device, std::uint32_t detail) {
    if (!started_ || !code) return result(Invalid);
    if (!state_.fault.code) state_.fault = {code, device, detail};
    return stop(Reason::Fault);
}

Outcome Runtime::stop(Reason reason) {
    const bool stopping = step_ == Step::Stop;
    reason_ = reason;
    if (reason != Reason::Requested) {
        if (state_.generation) retired_[state_.owner_node_id != 0] = state_.generation;
        state_.generation = 0;
        state_.owner_node_id = nobody;
    }

    if (reason == Reason::ControllerLost || reason == Reason::AuthorityRevoked)
        state_.state = Restarting;
    // Escalate an in-flight stop without cancelling or repeating its begin hook.
    if (stopping) return {Completion::Pending, Ok, 0};
    step_ = Step::Stop;
    hooks_.invalidate(hooks_.context);
    return state_.quiescent ? stopped() : run(Step::Stop);
}

Outcome Runtime::stopped() {
    step_ = Step::Idle;
    for (std::size_t i = 0; i < config_.count; ++i) config_.devices[i].seen = false;
    state_.quiescent = true;
    switch (reason_) {
    case Reason::Fault: return latch();
    case Reason::Maintenance:
        state_.state = Maintenance;
        return run(Step::Enter);
    case Reason::Requested:
        state_.state = Ready;
        since_ = now();
        return result(Ok);
    default:
        state_.state = Restarting;
        return run(Step::Reset);
    }
}

Outcome Runtime::latch() {
    step_ = Step::Idle;
    state_.state = Fault;
    const auto& f = state_.fault;
    hooks_.on_fault(hooks_.context, f.code, f.device_id, f.detail);
    return result(HardwareFailure);
}

Outcome Runtime::run(Step step) {
    step_ = step;
    void* ctx = hooks_.context;
    switch (step) {
    case Step::Init:
        state_.quiescent = false;
        return finish(hooks_.on_init(ctx));
    case Step::Configure: return finish(hooks_.on_configure(ctx));
    case Step::Activate:
        state_.quiescent = false;
        return finish(hooks_.on_activate(ctx));
    case Step::Stop: return finish(hooks_.on_deactivate(ctx, reason_));
    case Step::Reset:
        state_.quiescent = false;
        return finish(hooks_.on_restart(ctx, reason_));
    case Step::Recover: return finish(hooks_.on_recover(ctx));
    case Step::Enter: return finish(hooks_.on_maintenance_enter(ctx));
    case Step::Exit: return finish(hooks_.on_maintenance_exit(ctx));
    case Step::Idle: return result(Ok);
    }
    return result(Invalid);
}

Outcome Runtime::finish(Outcome out) {
    if (out.completion == Completion::Pending) return out;
    const auto step = step_;
    step_ = Step::Idle;
    if (out.completion == Completion::Failed) {
        if (step == Step::Recover || step == Step::Exit) return out;
        if (step == Step::Stop) {
            if (state_.generation) retired_[state_.owner_node_id != 0] = state_.generation;
            state_.generation = 0;
            state_.owner_node_id = nobody;
            if (!state_.fault.code) state_.fault = {3, 0, out.detail};
            return latch();
        }
        const auto code = step == Step::Init ? 1 : step == Step::Configure ? 2 :
                          step == Step::Reset ? 4 : 5;
        return fault(code, 0, out.detail);
    }
    switch (step) {
    case Step::Init: return run(Step::Configure);
    case Step::Configure:
    case Step::Reset:
        state_.quiescent = true;
        if (state_.fault.code) return latch();
        state_.state = Ready;
        if (!config_.controlled && config_.auto_activate) return run(Step::Activate);
        break;
    case Step::Activate:
        if (expired(now())) {
            auto outcome = stop(Reason::ControllerLost);
            return outcome.completion == Completion::Succeeded ? result(Timeout) : outcome;
        }
        for (std::size_t i = 0; i < config_.count; ++i) config_.devices[i].seen = false;
        state_.state = Active;
        since_ = now();
        break;
    case Step::Stop: return stopped();
    case Step::Recover:
        state_.fault = {};
        return stop(Reason::Restart);
    case Step::Exit:
        state_.state = Initializing;
        return run(Step::Init);
    default: break;
    }
    return out;
}

Outcome Runtime::spin() {
    if (!started_) return result(WrongState);
    const auto time = now();
    const auto elapsed = time - updated_;
    updated_ = time;
    if (expired(time)) {
        auto outcome = stop(Reason::ControllerLost);
        return outcome.completion == Completion::Succeeded ? result(Timeout) : outcome;
    }
    if (step_ != Step::Idle) return finish(hooks_.poll_pending(hooks_.context));
    if (state_.state == Active && hooks_.on_update) hooks_.on_update(hooks_.context, elapsed);
    return result(Ok);
}
} // namespace bento
