#include "controller.h"

void Controller::write(uint8_t val) {
    bool new_strobe = (val & 0x01) != 0;

    // On high strobe: keep reloading the latch continuously
    if (new_strobe) {
        latch_ = current_;
        index_ = 0;
    } else if (strobe_) {
        // Falling edge of strobe: snapshot buttons and reset read index
        latch_ = current_;
        index_ = 0;
    }

    strobe_ = new_strobe;
}

uint8_t Controller::read() {
    if (strobe_) {
        // While strobe is high, always return A button status
        return (current_ & 0x01);
    }

    if (index_ >= 8) {
        return 1; // Bus goes high after all 8 bits shifted out
    }

    uint8_t bit = (latch_ >> index_) & 0x01;
    index_++;
    return bit;
}
