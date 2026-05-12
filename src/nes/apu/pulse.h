#pragma once
#include <cstdint>

// NES APU Pulse channel (square wave).
// The APU has two identical pulse channels (Pulse 1 and Pulse 2).
// They differ only in sweep negate behaviour.
struct PulseChannel {
    // Duty cycle waveforms (8 steps each)
    static constexpr uint8_t DUTY_TABLE[4][8] = {
        {0,1,0,0,0,0,0,0},  // 12.5%
        {0,1,1,0,0,0,0,0},  // 25%
        {0,1,1,1,1,0,0,0},  // 50%
        {1,0,0,1,1,1,1,1},  // 25% negated (75%)
    };

    bool enabled = false;
    int  channel = 0;  // 1 or 2 (affects sweep negate)

    // Envelope
    bool  envelope_loop   = false;
    bool  constant_volume = false;
    uint8_t envelope_vol  = 0;
    uint8_t envelope_div  = 0;
    uint8_t envelope_cnt  = 0;
    bool    envelope_start = false;

    // Sweep
    bool    sweep_enabled = false;
    uint8_t sweep_period  = 0;
    bool    sweep_negate  = false;
    uint8_t sweep_shift   = 0;
    bool    sweep_reload  = false;
    uint8_t sweep_div     = 0;

    // Timer
    uint16_t timer_reload = 0;
    uint16_t timer        = 0;

    // Length counter
    bool    length_halt = false;
    uint8_t length      = 0;

    // Duty / sequence
    uint8_t duty_mode = 0;
    uint8_t duty_pos  = 0;

    void write_reg(int n, uint8_t val); // n = 0..3 ($4000/$4004 offset)
    void clock_timer();
    void clock_envelope();
    void clock_sweep();
    void clock_length();
    uint8_t output() const;

private:
    bool sweep_muting() const;
    uint16_t sweep_target() const;
};
