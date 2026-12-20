#pragma once
#include <stdint.h>

namespace module {
// Both DDSM115 response forms carry signed whole rpm in bytes 4 and 5.
// Only the 0x64 reply includes the high-resolution angle.
struct Feedback {
    int rpm;
    uint16_t angle;
    template <class Driver> bool parse(Driver &driver, const uint8_t (&data)[10], uint8_t expected) {
        uint8_t crc = 0;
        for (unsigned i = 0; i < 9; ++i)
            crc = driver.crc8_update(crc, data[i]);
        if (data[9] != crc || data[0] != expected || data[1] != 2 || data[8])
            return false;
        rpm = int16_t((data[4] << 8) | data[5]);
        angle = (data[6] << 8) | data[7];
        return true;
    }
};
} // namespace module
