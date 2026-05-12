#pragma once
#include <cstdint>

// Standard NES controller button mask.
// Bit order matches the shift register read sequence.
namespace Button {
    constexpr uint8_t A      = 0x01;
    constexpr uint8_t B      = 0x02;
    constexpr uint8_t SELECT = 0x04;
    constexpr uint8_t START  = 0x08;
    constexpr uint8_t UP     = 0x10;
    constexpr uint8_t DOWN   = 0x20;
    constexpr uint8_t LEFT   = 0x40;
    constexpr uint8_t RIGHT  = 0x80;
}

// Models one NES controller port ($4016 or $4017).
class Controller {
public:
    // Set the button state from the host (SDL2) input handler.
    void set_buttons(uint8_t state) { current_ = state; }

    // Strobe write ($4016 bit 0).  While strobe is high the shift
    // register is continuously reloaded from current state.
    void write(uint8_t val);

    // Serial read – returns bit 0 of the shift register, then shifts.
    uint8_t read();

private:
    uint8_t current_ = 0;  // live button state
    uint8_t latch_   = 0;  // snapshot taken on strobe falling edge
    uint8_t index_   = 0;  // bit position (0–7; >7 returns 1)
    bool    strobe_  = false;
};
