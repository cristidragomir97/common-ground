#pragma once
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

// Host serial double. A callback receives complete requests from the vendor driver.
inline unsigned long micros() {
    static unsigned long now;
    return now += 100;
}
inline unsigned long millis() {
    return micros() / 1000;
}
inline void delay(unsigned long) {}
struct HardwareSerial {
    unsigned baud{};
    std::deque<uint8_t> in;
    std::vector<uint8_t> out;
    void begin(unsigned v) { baud = v; }
    int available() { return in.size(); }
    int read() {
        if (in.empty())
            return -1;
        auto b = in.front();
        in.pop_front();
        return b;
    }
    size_t readBytes(uint8_t *dst, size_t n) {
        size_t used = 0;
        while (used < n && !in.empty())
            dst[used++] = read();
        return used;
    }
    size_t write(const uint8_t *bytes, size_t n);
};
inline HardwareSerial Serial1;
