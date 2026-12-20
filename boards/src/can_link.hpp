#pragma once
#include <SPI.h>
#include <ACAN2517FD.h>

extern "C" fsp_err_t HW_SCE_McuSpecificInit(void);
extern "C" fsp_err_t HW_SCE_RNG_Read(uint32_t *);

namespace link_fd {
ACAN2517FD chip(MCP_CS, SPI, 255); // SPI polling, no external IRQ.
#if MCP_CLOCK_MHZ == 40
constexpr auto clock_source = ACAN2517FDSettings::OSC_40MHz;
#elif MCP_CLOCK_MHZ == 20
constexpr auto clock_source = ACAN2517FDSettings::OSC_20MHz;
#elif MCP_CLOCK_MHZ == 4
constexpr auto clock_source = ACAN2517FDSettings::OSC_4MHz10xPLL;
#else
#error Unsupported MCP clock
#endif

uint32_t begin() {
    SPI.begin();
    ACAN2517FDSettings settings(clock_source, 1000000, DataBitRateFactor::x2);
    settings.mDriverReceiveFIFOSize = 16;
    settings.mDriverTransmitFIFOSize = 8;
    settings.mControllerTransmitFIFORetransmissionAttempts = ACAN2517FDSettings::ThreeAttempts;
    return chip.begin(settings, nullptr);
}

bento::Microseconds now(void *) {
    static uint32_t previous = 0;
    static uint64_t elapsed = 0;
    const uint32_t current = micros();
    elapsed += uint32_t(current - previous);
    previous = current;
    return elapsed;
}
uint64_t nonce(void *) {
    uint32_t words[4]{};
    if (HW_SCE_McuSpecificInit() != FSP_SUCCESS || HW_SCE_RNG_Read(words) != FSP_SUCCESS)
        return 0;
    return (uint64_t(words[0]) << 32) | words[1];
}
bool receive(void *, bento::Frame &f) {
    CANFDMessage m;
    if (!chip.receive(m) || !m.ext || m.type == CANFDMessage::CAN_REMOTE || !m.len || m.len > 64)
        return false;
    f.extended_id = m.id;
    f.size = m.len;
    memcpy(f.payload, m.data, m.len);
    return true;
}
bool send(void *, const bento::Frame &f) {
    CANFDMessage m;
    m.ext = true;
    m.id = f.extended_id;
    m.type = CANFDMessage::CANFD_WITH_BIT_RATE_SWITCH;
    m.len = f.size;
    memcpy(m.data, f.payload, f.size);
    return chip.tryToSend(m);
}
} // namespace link_fd
