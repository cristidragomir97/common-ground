#include <Bento.h>

bento::NanoCan adapter;
bento::Platform callbacks = adapter.platform();
alignas(O1HEAP_ALIGNMENT) uint8_t arena[4096];
bento::Transport bus(12, arena, sizeof arena, 8);
bool ready = false;

void setup() {
    ready = bus.valid() && adapter.begin() == 0 && callbacks.fresh_nonce(callbacks.context) != 0;
}

void loop() {
    if (!ready) return;
    adapter.poll();
    const auto now = adapter.now();
    bento::Frame frame{};
    if (callbacks.try_receive(callbacks.context, frame))
        bus.receive(now, frame, nullptr, [](void*, const CanardRxTransfer&) { return true; });
}
