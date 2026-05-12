#include "dmc.h"

void DMCChannel::write_reg(int n, uint8_t val) {
    switch (n) {
        case 0:
            irq_enabled  = (val >> 7) & 0x01;
            loop         = (val >> 6) & 0x01;
            rate_index   = val & 0x0F;
            timer_reload = RATE_TABLE[rate_index];
            if (!irq_enabled) irq_flag = false;
            break;
        case 1:
            output_level = val & 0x7F;
            break;
        case 2:
            sample_addr   = 0xC000 + (uint16_t)val * 64;
            break;
        case 3:
            sample_length = (uint16_t)val * 16 + 1;
            break;
    }
}

void DMCChannel::restart() {
    cur_addr        = sample_addr;
    bytes_remaining = sample_length;
}

void DMCChannel::clock_timer() {
    if (!enabled) return;

    if (timer > 0) {
        timer--;
        return;
    }
    timer = timer_reload;

    // Reload shift register when empty — must happen BEFORE applying output
    // so the first bit of every byte is used, not a garbage bit.
    if (bits_remaining == 0) {
        bits_remaining = 8;
        if (sample_buf_empty) {
            silence = true;
        } else {
            silence          = false;
            shift_reg        = sample_buf;
            sample_buf_empty = true;
        }
    }

    // Output unit: push bit from shift register into DAC
    if (!silence) {
        if (shift_reg & 0x01) {
            if (output_level <= 125) output_level += 2;
        } else {
            if (output_level >= 2)   output_level -= 2;
        }
    }
    shift_reg >>= 1;
    bits_remaining--;

    // Fetch next sample byte if buffer is empty
    if (sample_buf_empty && bytes_remaining > 0) {
        if (dma_read) {
            sample_buf       = dma_read(cur_addr);
            sample_buf_empty = false;
        }
        cur_addr++;
        if (cur_addr == 0) cur_addr = 0x8000; // wrap
        bytes_remaining--;

        if (bytes_remaining == 0) {
            if (loop) {
                restart();
            } else if (irq_enabled) {
                irq_flag = true;
            }
        }
    }
}
