#include "pulse.h"

static const uint8_t LENGTH_TABLE[32] = {
    10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,
    12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30
};

void PulseChannel::write_reg(int n, uint8_t val) {
    switch (n) {
        case 0:
            duty_mode      = (val >> 6) & 0x03;
            length_halt    = (val >> 5) & 0x01;
            envelope_loop  = length_halt;
            constant_volume= (val >> 4) & 0x01;
            envelope_vol   = val & 0x0F;
            break;
        case 1:
            sweep_enabled = (val >> 7) & 0x01;
            sweep_period  = (val >> 4) & 0x07;
            sweep_negate  = (val >> 3) & 0x01;
            sweep_shift   = val & 0x07;
            sweep_reload  = true;
            break;
        case 2:
            timer_reload  = (timer_reload & 0x0700) | val;
            break;
        case 3:
            timer_reload  = (timer_reload & 0x00FF) | ((uint16_t)(val & 0x07) << 8);
            if (enabled) {
                length      = LENGTH_TABLE[val >> 3];
            }
            duty_pos      = 0;
            envelope_start= true;
            break;
    }
}

uint16_t PulseChannel::sweep_target() const {
    uint16_t delta = timer_reload >> sweep_shift;
    if (sweep_negate) {
        // Pulse 1 uses one's complement (subtract delta+1); pulse 2 uses two's complement (subtract delta).
        return timer_reload - delta - (channel == 1 ? 1 : 0);
    }
    return timer_reload + delta;
}

bool PulseChannel::sweep_muting() const {
    return timer_reload < 8 || (!sweep_negate && sweep_target() > 0x7FF);
}

void PulseChannel::clock_timer() {
    if (timer == 0) {
        timer    = timer_reload;
        duty_pos = (duty_pos + 1) & 0x07;
    } else {
        timer--;
    }
}

void PulseChannel::clock_envelope() {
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

void PulseChannel::clock_sweep() {
    if (sweep_div == 0 && sweep_enabled && !sweep_muting()) {
        timer_reload = sweep_target();
    }
    if (sweep_div == 0 || sweep_reload) {
        sweep_div    = sweep_period;
        sweep_reload = false;
    } else {
        sweep_div--;
    }
}

void PulseChannel::clock_length() {
    if (!length_halt && length > 0) {
        length--;
    }
}

uint8_t PulseChannel::output() const {
    if (!enabled || length == 0 || sweep_muting()) return 0;
    if (!DUTY_TABLE[duty_mode][duty_pos]) return 0;
    return constant_volume ? envelope_vol : envelope_cnt;
}
