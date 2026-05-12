#pragma once
#include <cstdint>

// NES APU Triangle channel.
struct TriangleChannel {
    static constexpr uint8_t SEQUENCE[32] = {
        15,14,13,12,11,10,9,8,7,6,5,4,3,2,1,0,
         0, 1, 2, 3, 4, 5,6,7,8,9,10,11,12,13,14,15,
    };

    bool enabled = false;

    // Linear counter
    bool    lc_halt   = false; // also == length counter halt for triangle
    bool    lc_reload = false;
    uint8_t lc_load   = 0;
    uint8_t lc_count  = 0;

    // Length counter
    uint8_t length = 0;

    // Timer
    uint16_t timer_reload = 0;
    uint16_t timer        = 0;

    // Sequence position
    uint8_t seq_pos = 0;

    void write_reg(int n, uint8_t val);
    void clock_timer();
    void clock_linear_counter();
    void clock_length();
    uint8_t output() const;
};
