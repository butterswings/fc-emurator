#include "triangle.h"

static const uint8_t LENGTH_TABLE[32] = {
    10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,
    12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30
};

void TriangleChannel::write_reg(int n, uint8_t val) {
    switch (n) {
        case 0:
            lc_halt = (val >> 7) & 0x01;
            lc_load = val & 0x7F;
            break;
        case 2:
            timer_reload = (timer_reload & 0x0700) | val;
            break;
        case 3:
            timer_reload = (timer_reload & 0x00FF) | ((uint16_t)(val & 0x07) << 8);
            if (enabled) {
                length = LENGTH_TABLE[val >> 3];
            }
            lc_reload = true;
            break;
    }
}

void TriangleChannel::clock_timer() {
    if (timer == 0) {
        timer = timer_reload;
        if (length > 0 && lc_count > 0) {
            seq_pos = (seq_pos + 1) & 0x1F;
        }
    } else {
        timer--;
    }
}

void TriangleChannel::clock_linear_counter() {
    if (lc_reload) {
        lc_count = lc_load;
    } else if (lc_count > 0) {
        lc_count--;
    }
    if (!lc_halt) {
        lc_reload = false;
    }
}

void TriangleChannel::clock_length() {
    if (!lc_halt && length > 0) {
        length--;
    }
}

uint8_t TriangleChannel::output() const {
    if (!enabled || length == 0 || lc_count == 0) return 0;
    // Silence ultrasonic frequencies (timer < 2 causes buzzing)
    if (timer_reload < 2) return 0;
    return SEQUENCE[seq_pos];
}
