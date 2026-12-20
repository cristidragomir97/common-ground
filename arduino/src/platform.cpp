#include "platform.hpp"
#include <cstring>

extern "C" fsp_err_t HW_SCE_McuSpecificInit(void);
extern "C" fsp_err_t HW_SCE_RNG_Read(uint32_t *);

namespace bento {
uint32_t NanoCan::begin(uint8_t mhz) {
    auto clock_source = ACAN2517FDSettings::OSC_40MHz;
    if (mhz == 20) clock_source = ACAN2517FDSettings::OSC_20MHz;
    else if (mhz == 4) clock_source = ACAN2517FDSettings::OSC_4MHz10xPLL;
    else if (mhz != 40) return UINT32_MAX;
    SPI.begin();
    ACAN2517FDSettings settings(clock_source, 1000000, DataBitRateFactor::x2);
    settings.mDriverReceiveFIFOSize = 16;
    settings.mDriverTransmitFIFOSize = 8;
    settings.mControllerTransmitFIFORetransmissionAttempts = ACAN2517FDSettings::ThreeAttempts;
    return chip.begin(settings, nullptr);
}

Microseconds NanoCan::now() {
    const uint32_t current = micros();
    elapsed += uint32_t(current - previous);
    previous = current;
    return elapsed;
}
uint64_t NanoCan::nonce(void *) {
    uint32_t words[4]{};
    if (HW_SCE_McuSpecificInit() != FSP_SUCCESS || HW_SCE_RNG_Read(words) != FSP_SUCCESS)
        return 0;
    return (uint64_t(words[0]) << 32) | words[1];
}
bool NanoCan::receive(void *p, bento::Frame &f) {
    CANFDMessage m;
    if (!static_cast<NanoCan*>(p)->chip.receive(m) || !m.ext || m.type == CANFDMessage::CAN_REMOTE || !m.len || m.len > 64)
        return false;
    f.extended_id = m.id;
    f.size = m.len;
    memcpy(f.payload, m.data, m.len);
    return true;
}
bool NanoCan::send(void *p, const bento::Frame &f) {
    CANFDMessage m;
    m.ext = true;
    m.id = f.extended_id;
    m.type = CANFDMessage::CANFD_WITH_BIT_RATE_SWITCH;
    m.len = f.size;
    memcpy(m.data, f.payload, f.size);
    return static_cast<NanoCan*>(p)->chip.tryToSend(m);
}
} // namespace bento
