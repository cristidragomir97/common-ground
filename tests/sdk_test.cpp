#include <bento/node.hpp>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <deque>
using namespace bento;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"failed at %d: %s\n",__LINE__,#x); std::abort(); } } while(false)

struct Wire {
    Microseconds time = 10;
    std::deque<Frame> queue;
    static Wire& get(void* p) { return *static_cast<Wire*>(p); }
    Platform io{this,[](void* p){return get(p).time;},[](void*) -> uint64_t {return 7;},
        [](void* p,Frame& f){
            auto& q = get(p).queue;
            if (q.empty()) return false;
            f = q.front();
            q.pop_front();
            return true;
        },[](void* p,const Frame& f){get(p).queue.push_back(f); return true;}};
    static Outcome ok(void*) {return {Completion::Succeeded,0,0};}
    static Outcome stop(void*,Reason) {return ok(nullptr);}
    LifecycleHooks hooks{this,ok,ok,ok,stop,stop,ok,[](void*,uint16_t,DeviceId,uint32_t){},
                         ok,ok,ok,nullptr,[](void*){}};
};
int main() {
    Wire w;
    alignas(O1HEAP_ALIGNMENT) uint8_t a[8192], b[8192];
    DeviceTimer timers[]{{1,20},{2,20},{3,20}};
    Node<0,0> source(w.io,w.hooks,{0,255,false,true,0,0,nullptr,0},a,sizeof a,12);
    Node<3,2> sink(w.io,w.hooks,{10,255,true,false,30,30,timers,3},b,sizeof b,12);
    CHECK(!sink.device(0,Profile::Motor,"bad",1));
    CHECK(!sink.device(1,Profile::Motor,"bad",64));
    CHECK(sink.device(1,Profile::Motor,"left",2));
    CHECK(!sink.device(1,Profile::Motor,"duplicate",1));
    CHECK(sink.device(2,Profile::Motor,"right",2));
    CHECK(sink.device(3,Profile::Io,"switch",257));
    CHECK(!sink.device(4,Profile::Motor,"full",1));
    CHECK(sink.devices().at(1)->device_id == 2 && !sink.devices().at(3));
    CHECK(sink.devices().find(1)->friendly_name.count == 4);
    int commits = 0;
    auto commit = [&](const MessageContext&, const msg::MotorCommand& cmd) {
        if (cmd.motors.elements[0].value > 10) return false;
        ++commits;
        return true;
    };
    auto digital = [](const MessageContext&, const msg::IoCommand&){return true;};
    CHECK(sink.commands<msg::MotorCommand>(commit));
    CHECK(!sink.commands<msg::MotorCommand>(commit));
    CHECK(sink.begin().result_code == Runtime::Unavailable);
    CHECK(sink.commands<msg::IoCommand>(digital));
    CHECK(!sink.begin().result_code && !source.begin().result_code);
    CHECK(!sink.runtime.acquire(0,7,9).result_code && !sink.runtime.activate(0,7,9).result_code);
    auto pub = source.publisher<msg::MotorCommand>();
    CHECK(!source.publisher<msg::IoCommand>(Subject<msg::MotorCommand>::port));
    msg::MotorCommand cmd{};
    cmd.destination_node_id = 10;
    cmd.generation = 9;
    CHECK(!pub.publish(cmd,50));
    cmd.motors.count = 2;
    auto& m = cmd.motors.elements;
    m[0] = {1,2,1};
    m[1] = {1,2,1};
    CHECK(!pub.publish(cmd,50));
    m[1] = {2,2,std::numeric_limits<float>::infinity()};
    CHECK(!pub.publish(cmd,50));
    auto exchange = [&] {
        CHECK(source.publisher<msg::MotorCommand>().publish(cmd,50));
        source.spin();
        sink.spin();
    };
    m[1] = {2,1,1};
    exchange();
    CHECK(sink.last_rejection == Runtime::Unsupported && !timers[0].seen);
    m[1].mode = 2;
    cmd.generation = 8;
    exchange();
    CHECK(sink.last_rejection == Runtime::Stale && !commits);
    cmd.generation = 9;
    m[0].value = 11;
    exchange();
    CHECK(!timers[0].seen && !timers[1].seen);
    m[0].value = 1;
    exchange();
    CHECK(commits == 1 && timers[0].last == 10 && timers[1].last == 10);
    ++w.time;
    cmd.motors.count = 1;
    m[0].device_id = 2;
    exchange();
    CHECK(commits == 2 && timers[0].last == 10 && timers[1].last == 11);
    cmd.motors.count = 2;
    m[0].device_id = 1;
    exchange();
    CHECK(commits == 2 && timers[0].last == 10 && sink.last_rejection == Runtime::Stale);
    msg::IoCommand io{};
    io.destination_node_id = 10;
    io.generation = 9;
    io.channels.count = 1;
    io.channels.elements[0] = {3,1,1};
    CHECK(source.publisher<msg::IoCommand>().publish(io,50));
    source.spin();
    sink.spin();
    CHECK(timers[2].seen);
}
