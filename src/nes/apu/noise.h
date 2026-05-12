#pragma once
#include <cstdint>

// NES APU Noise channel (LFSR-based).
struct NoiseChannel {
    // Timer period lookup table (NTSC)
    static constexpr uint16_t TIMER_TABLE[16] = {
        4, 8, 16, 32, 64, 96, 128, 160, 202, 254, 380, 508, 762, 1016, 2034, 4068
    };

    bool enabled = false;

    // Envelope
    bool    envelope_loop   = false;
    bool    constant_volume = false;
    uint8_t envelope_vol    = 0;
    uint8_t envelope_div    = 0;
    uint8_t envelope_cnt    = 0;
    bool    envelope_start  = false;

    // Mode / timer
    bool     mode          = false; // short (93-bit) or long (32767-bit) sequence
    uint16_t timer_reload  = 0;
    uint16_t timer         = 0;

    // Length counter
    bool    length_halt = false;
    uint8_t length      = 0;

    // LFSR – 15-bit shift register, seed to 1
    uint16_t lfsr = 1;

    void write_reg(int n, uint8_t val);
    void clock_timer();
    void clock_envelope();
    void clock_length();
    uint8_t output() const;
};
