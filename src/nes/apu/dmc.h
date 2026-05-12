#pragma once
#include <cstdint>
#include <functional>

// NES APU Delta Modulation Channel (DMC).
// Streams 1-bit delta-encoded samples from ROM.
struct DMCChannel {
    // Rate table (NTSC CPU cycles between output clock ticks)
    static constexpr uint16_t RATE_TABLE[16] = {
        428, 380, 340, 320, 286, 254, 226, 214,
        190, 160, 142, 128, 106,  84,  72,  54
    };

    bool enabled = false;

    bool    irq_enabled = false;
    bool    loop        = false;
    uint8_t rate_index  = 0;
    uint16_t timer_reload = 0;
    uint16_t timer        = 0;

    uint8_t  output_level = 0;  // 7-bit DAC level

    uint16_t sample_addr    = 0xC000;
    uint16_t sample_length  = 1;
    uint16_t cur_addr       = 0xC000;
    uint16_t bytes_remaining= 0;

    uint8_t  shift_reg      = 0;
    uint8_t  bits_remaining = 0;
    uint8_t  sample_buf     = 0;
    bool     sample_buf_empty = true;
    bool     silence        = true;

    bool irq_flag = false;

    // Callback to read a byte from CPU bus (set by APU/Bus)
    std::function<uint8_t(uint16_t)> dma_read;

    void write_reg(int n, uint8_t val);
    void restart();
    void clock_timer();
    uint8_t output() const { return output_level; }
};
