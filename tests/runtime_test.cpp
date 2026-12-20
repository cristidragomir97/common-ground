#include <bento/runtime.hpp>
#include <cstdio>
#include <cstdlib>
#include <string>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #x); std::abort(); } } while (false)
using namespace bento;
using R = Runtime;
constexpr Outcome ok{Completion::Succeeded, 0, 0};
constexpr Outcome failed{Completion::Failed, R::HardwareFailure, 42};
constexpr Outcome pending{Completion::Pending, 0, 0};

struct Rig {
    Microseconds time = 100;
    std::string events;
    char fail = 0, wait = 0;
    bool target = false;
    DeviceTimer timers[2]{{1, 10}, {2, 20}};
    static Rig& get(void* p) { return *static_cast<Rig*>(p); }
    template<char event> static Outcome hook(void* p) {
        auto& r = get(p);
        r.events += event;
        return r.fail == event ? failed : r.wait == event ? pending : ok;
    }
    Platform platform{this, [](void* p){ return get(p).time; },
                      [](void*) -> std::uint64_t { return 77; }, nullptr, nullptr};
    LifecycleHooks hooks{
        this, hook<'i'>, hook<'c'>, hook<'a'>,
        [](void* p, Reason){ CHECK(!get(p).target); return hook<'d'>(p); },
        [](void* p, Reason){ return hook<'r'>(p); }, hook<'v'>,
        [](void* p, std::uint16_t, DeviceId, std::uint32_t){ hook<'f'>(p); },
        hook<'m'>, hook<'e'>, hook<'p'>, nullptr,
        [](void* p){ get(p).target = false; hook<'x'>(p); }};
    RuntimeConfig config{10, 2, true, false, 50, 15, timers, 2};
    R node{platform, hooks, config};
    const R::Status& s = node.status();

    void assigned() {
        CHECK(node.begin().result_code == R::Ok);
        CHECK(events == "xic" && s.state == R::Ready && s.quiescent);
        CHECK(node.acquire(0, 77, 9).result_code == R::Ok);
    }
    void active() {
        assigned();
        CHECK(node.activate(0, 77, 9).result_code == R::Ok);
        CHECK(s.state == R::Active && !s.quiescent);
    }
    R::Code send(DeviceId id, Microseconds at, NodeId src = 0, NodeId dest = 10,
                 std::uint64_t grant = 9, bool valid = true) {
        return node.command({src, 1011, at}, dest, grant, id,
            valid ? +[](void* p){ get(p).target = true; return true; }
                  : +[](void*){ return false; }, this);
    }
};

int main() {
    {
        Rig r;
        r.assigned();
        CHECK(r.node.acquire(2, 77, 1).result_code == R::Unauthorized);
        CHECK(r.node.activate(0, 76, 9).result_code == R::Stale);
        CHECK(r.node.activate(0, 77, 8).result_code == R::Stale);
        r.time += 49;
        CHECK(r.node.acquire(0, 77, 9).result_code == R::Ok);
        ++r.time;
        r.node.spin();
        CHECK(r.events == "xicxr" && r.s.owner_node_id == 255);
        CHECK(r.node.acquire(0, 77, 9).result_code == R::Stale);
        CHECK(r.node.acquire(2, 77, 10).result_code == R::Ok);
        CHECK(r.node.revoke(0, 77, 10).result_code == R::Unauthorized);
        CHECK(r.node.activate(2, 77, 10).result_code == R::Ok);
        CHECK(r.node.revoke(2, 77, 10).result_code == R::Ok);
        CHECK(r.s.state == R::Ready && !r.s.generation && r.s.quiescent);
    }
    {
        Rig r;
        r.active();
        CHECK(r.send(1, 100) == R::Ok);
        r.time = 109;
        CHECK(r.send(1, 100) == R::Stale);
        CHECK(r.send(1, 110) == R::Stale);
        CHECK(r.send(1, 109, 2) == R::Unauthorized);
        CHECK(r.send(1, 109, 0, 11) == R::Unauthorized);
        CHECK(r.send(1, 109, 0, 10, 8) == R::Stale);
        CHECK(r.send(1, 109, 0, 10, 9, false) == R::Invalid);
        CHECK(r.send(3, 109) == R::Invalid);
        CHECK(r.send(2, 109) == R::Ok);
        ++r.time;
        CHECK(r.send(1, 110) == R::Timeout);
        CHECK(!r.target && r.events == "xicaxdr" && !r.s.generation);
    }
    {
        Rig r;
        r.active();
        r.time += 14;
        CHECK(r.send(1, r.time) == R::Ok);
        ++r.time;
        r.node.spin(); // Device 2 never received a command.
        CHECK(r.s.state == R::Ready && !r.target);
    }
    {
        Rig r;
        r.assigned();
        r.wait = 'a';
        CHECK(r.node.activate(0, 77, 9).completion == Completion::Pending);
        CHECK(r.send(1, 100) == R::WrongState);
        r.time += 50;
        CHECK(r.node.spin().result_code == R::Timeout);
        CHECK(r.events == "xicaxdr" && !r.s.generation);
    }
    {
        Rig r;
        r.active();
        r.wait = 'd';
        CHECK(r.node.deactivate(0, 77, 9).completion == Completion::Pending);
        CHECK(r.send(1, 100) == R::WrongState);
        r.time += 15;
        r.node.spin();
        CHECK(r.s.state == R::Restarting && !r.s.generation);
        r.node.spin();
        CHECK(r.events == "xicaxdpr" && r.s.state == R::Ready);
    }
    {
        Rig r;
        r.active();
        r.node.deactivate(0, 77, 9);
        CHECK(r.s.state == R::Ready && r.s.generation == 9);
        r.node.activate(0, 77, 9);
        r.node.enter_maintenance();
        CHECK(r.s.state == R::Maintenance && !r.s.generation);
        CHECK(r.node.acquire(0, 77, 10).result_code == R::WrongState);
        r.node.exit_maintenance();
        CHECK(r.s.state == R::Ready && r.events == "xicaxdaxdmeic");
    }
    {
        Rig r;
        r.active();
        r.fail = 'd';
        r.node.enter_maintenance();
        CHECK(r.s.state == R::Fault && !r.s.quiescent && r.s.fault.code == 3);
        CHECK(r.s.fault.detail == 42 && r.events == "xicaxdf");
        r.fail = 0;
        r.node.enter_maintenance();
        r.node.exit_maintenance();
        CHECK(r.s.state == R::Fault && r.s.fault.code == 3);
        CHECK(r.node.recover(2, 76).result_code == R::Stale);
        r.fail = 'v';
        r.node.recover(2, 77);
        CHECK(r.s.state == R::Fault && r.s.fault.code == 3);
        r.fail = 0;
        r.node.recover(2, 77);
        CHECK(r.s.state == R::Ready && !r.s.fault.code && !r.s.generation);
    }
    {
        Rig r;
        r.active();
        r.node.fault(256, 2, 17);
        CHECK(r.s.fault.device_id == 2 && r.s.fault.detail == 17 && r.events == "xicaxdf");
    }
    {
        Rig r;
        r.assigned();
        r.wait = 'a';
        r.node.activate(0, 77, 9);
        CHECK(r.node.spin().completion == Completion::Succeeded);
        CHECK(r.s.state == R::Active && r.events == "xicap");
        r.wait = 'd';
        r.fail = 'p';
        r.node.deactivate(0, 77, 9);
        r.node.spin();
        CHECK(r.s.state == R::Fault && !r.s.quiescent && !r.s.generation);
    }
    {
        Rig r;
        r.assigned();
        r.wait = 'r';
        r.node.revoke(0, 77, 9);
        CHECK(r.s.state == R::Restarting && !r.s.quiescent);
        CHECK(r.node.acquire(2, 77, 10).result_code == R::Busy);
        r.node.spin();
        CHECK(r.s.state == R::Ready && r.s.quiescent);
    }
    for (char failure : {'i', 'c', 'r'}) {
        Rig r;
        r.fail = failure;
        r.node.begin();
        if (failure == 'r') {
            r.node.acquire(0, 77, 9);
            r.node.revoke(0, 77, 9);
        }
        CHECK(r.s.state == R::Fault && !r.s.generation);
    }
    {
        Rig r;
        r.config.controlled = false;
        r.config.auto_activate = true;
        R passive(r.platform, r.hooks, r.config);
        passive.begin(false);
        CHECK(passive.status().state == R::Maintenance);
        passive.exit_maintenance();
        CHECK(passive.status().state == R::Active);
        CHECK(passive.acquire(0, 77, 1).result_code == R::Unauthorized);
    }
    {
        Rig r;
        r.timers[1].id = 1;
        CHECK(r.node.begin().result_code == R::Invalid);
        CHECK(r.events.empty());
    }
}
