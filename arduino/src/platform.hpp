#pragma once
#include <bento/platform.hpp>
#include <SPI.h>
#include <ACAN2517FD.h>

namespace bento {
/** Nano R4 SPI adapter. Keep alive for the lifetime of the node. */
class NanoCan {
    ACAN2517FD chip;
    uint32_t previous = 0;
    uint64_t elapsed = 0;
    static uint64_t nonce(void*);
    static bool receive(void*, Frame&);
    static bool send(void*, const Frame&);
public:
    explicit NanoCan(uint8_t cs = 10) : chip(cs, SPI, 255) {}
    /** Configure 1/2 Mbit/s CAN FD. Returns zero on success. */
    uint32_t begin(uint8_t oscillator_mhz = 40);
    /** Service SPI before each node spin. */
    void poll() { chip.poll(); }
    /** Call at least once per micros() rollover interval. */
    Microseconds now();
    Platform platform() {
        return {this, [](void* p) { return static_cast<NanoCan*>(p)->now(); }, nonce, receive, send};
    }
};
}
