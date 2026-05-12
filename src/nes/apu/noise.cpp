#include "noise.h"

static const uint8_t LENGTH_TABLE[32] = {
    10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,
    12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30
};

void NoiseChannel::write_reg(int n, uint8_t val) {
    switch (n) {
        case 0:
            length_halt    = (val >> 5) & 0x01;
            envelope_loop  = length_halt;
            constant_volume= (val >> 4) & 0x01;
            envelope_vol   = val & 0x0F;
            break;
        case 2:
            mode         = (val >> 7) & 0x01;
            timer_reload = TIMER_TABLE[val & 0x0F];
            break;
        case 3:
            if (enabled) {
                length = LENGTH_TABLE[val >> 3];
            }
            envelope_start = true;
            break;
    }
}

void NoiseChannel::clock_timer() {
    if (timer == 0) {
        timer = timer_reload;
        // LFSR feedback: mode=0 uses bit 1, mode=1 uses bit 6
        uint16_t feedback = mode
            ? ((lfsr >> 6) & 0x01)
            : ((lfsr >> 1) & 0x01);
        feedback ^= (lfsr & 0x01);
        lfsr >>= 1;
        lfsr |= (feedback << 14);
    } else {
        timer--;
    }
}

void NoiseChannel::clock_envelope() {
    if (envelope_start) {
        envelope_start = false;
        envelope_cnt   = 15;
        envelope_div   = envelope_vol;
    } else {
        if (envelope_div == 0) {
            envelope_div = envelope_vol;
            if (envelope_cnt > 0) {
                envelope_cnt--;
            } else if (envelope_loop) {
                envelope_cnt = 15;
            }
        } else {
            envelope_div--;
        }
    }
}

void NoiseChannel::clock_length() {
    if (!length_halt && length > 0) {
        length--;
    }
}

uint8_t NoiseChannel::output() const {
    if (!enabled || length == 0 || (lfsr & 0x01)) return 0;
    return constant_volume ? envelope_vol : envelope_cnt;
}
