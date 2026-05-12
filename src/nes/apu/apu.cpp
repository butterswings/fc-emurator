#include "apu.h"
#include "nes/bus.h"
#include <cmath>

static const uint8_t LENGTH_TABLE[32] = {
    10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,
    12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30
};

APU::APU(Bus& bus) : bus_(bus) {
    pulse1_.channel = 1;
    pulse2_.channel = 2;

    // Wire up DMC DMA read callback
    dmc_.dma_read = [&](uint16_t addr) -> uint8_t {
        return bus_.cpu_read(addr);
    };

    build_mix_tables();
    sample_buf_.reserve(1024);
}

void APU::reset() {
    frame_counter_   = 0;
    frame_step_      = 0;
    apu_half_        = false;
    five_step_mode_  = false;
    irq_inhibit_     = false;
    frame_irq_       = false;
    sample_timer_       = 0.0;
    sample_accum_       = 0.0;
    sample_accum_count_ = 0;
    hp1_prev_in_  = 0.0f;
    hp1_prev_out_ = 0.0f;
    hp2_prev_in_  = 0.0f;
    hp2_prev_out_ = 0.0f;
    lp_prev_out_  = 0.0f;
    sample_buf_.clear();
}

void APU::build_mix_tables() {
    // Non-linear mixing as specified in NES dev wiki
    pulse_table_[0] = 0.0f;
    for (int i = 1; i < 31; i++) {
        pulse_table_[i] = 95.52f / (8128.0f / i + 100.0f);
    }
    tnd_table_[0] = 0.0f;
    for (int i = 1; i < 203; i++) {
        tnd_table_[i] = 163.67f / (24329.0f / i + 100.0f);
    }
}

float APU::mix_output() {
    uint8_t p1  = pulse1_.output();
    uint8_t p2  = pulse2_.output();
    uint8_t tri = triangle_.output();
    uint8_t noi = noise_.output();
    uint8_t dmc = dmc_.output();

    float pulse_out = pulse_table_[p1 + p2];
    float tnd_out   = tnd_table_[3 * tri + 2 * noi + dmc];
    return pulse_out + tnd_out;
}

// ── CPU register access ───────────────────────────────────────────────────

uint8_t APU::cpu_read(uint16_t addr) {
    if (addr == 0x4015) {
        uint8_t status = 0;
        if (pulse1_.length   > 0) status |= 0x01;
        if (pulse2_.length   > 0) status |= 0x02;
        if (triangle_.length > 0) status |= 0x04;
        if (noise_.length    > 0) status |= 0x08;
        if (dmc_.bytes_remaining > 0) status |= 0x10;
        if (frame_irq_)            status |= 0x40;
        if (dmc_.irq_flag)         status |= 0x80;
        frame_irq_    = false;
        dmc_.irq_flag = false; // reading $4015 clears DMC interrupt flag
        return status;
    }
    return 0;
}

void APU::cpu_write(uint16_t addr, uint8_t data) {
    if (addr >= 0x4000 && addr <= 0x4003) {
        pulse1_.write_reg(addr - 0x4000, data);
    } else if (addr >= 0x4004 && addr <= 0x4007) {
        pulse2_.write_reg(addr - 0x4004, data);
    } else if (addr >= 0x4008 && addr <= 0x400B) {
        if (addr != 0x4009) // $4009 is unused
            triangle_.write_reg(addr - 0x4008, data);
    } else if (addr >= 0x400C && addr <= 0x400F) {
        if (addr != 0x400D) // $400D is unused
            noise_.write_reg(addr - 0x400C, data);
    } else if (addr >= 0x4010 && addr <= 0x4013) {
        dmc_.write_reg(addr - 0x4010, data);
    } else if (addr == 0x4015) {
        pulse1_.enabled    = (data & 0x01) != 0;
        pulse2_.enabled    = (data & 0x02) != 0;
        triangle_.enabled  = (data & 0x04) != 0;
        noise_.enabled     = (data & 0x08) != 0;
        dmc_.enabled       = (data & 0x10) != 0;

        if (!pulse1_.enabled)   pulse1_.length   = 0;
        if (!pulse2_.enabled)   pulse2_.length   = 0;
        if (!triangle_.enabled) triangle_.length = 0;
        if (!noise_.enabled)    noise_.length    = 0;
        if (!dmc_.enabled) {
            dmc_.bytes_remaining = 0;
        } else if (dmc_.bytes_remaining == 0) {
            dmc_.restart();
        }
        dmc_.irq_flag = false;
    } else if (addr == 0x4017) {
        five_step_mode_ = (data & 0x80) != 0;
        irq_inhibit_    = (data & 0x40) != 0;
        if (irq_inhibit_) frame_irq_ = false;
        frame_counter_  = 0;
        frame_step_     = 0;
        if (five_step_mode_) {
            clock_quarter_frame();
            clock_half_frame();
        }
    }
}

// ── Frame sequencer ───────────────────────────────────────────────────────

void APU::clock_quarter_frame() {
    pulse1_.clock_envelope();
    pulse2_.clock_envelope();
    triangle_.clock_linear_counter();
    noise_.clock_envelope();
}

void APU::clock_half_frame() {
    pulse1_.clock_length();
    pulse2_.clock_length();
    triangle_.clock_length();
    noise_.clock_length();
    pulse1_.clock_sweep();
    pulse2_.clock_sweep();
}

void APU::clock_frame_sequencer(int step) {
    // NESDev timing table is in APU half-cycles (CPU/2); frame_counter_ increments every
    // full CPU cycle, so all thresholds are doubled from the raw NESDev values.
    //   Raw NESDev (APU half-cycles): 3728.5, 7456.5, 11185.5, 14914.5  → frame 14915
    //   CPU cycles (×2):              7457,   14913,  22371,   29829    → frame 29830
    if (five_step_mode_) {
        // 5-step: QF at steps 0,1,2,4; HF at steps 1,4; step 3 has no events.
        // Raw NESDev: 3728.5, 7456.5, 11185.5, 14914(no events), 18640.5 → frame 18641
        static const int STEPS5[5] = {7457, 14913, 22371, 29828, 37281};
        if (frame_counter_ == (uint32_t)STEPS5[step]) {
            if (step != 3) clock_quarter_frame(); // step 3 has no events
            if (step == 1 || step == 4) clock_half_frame();
            frame_step_ = (frame_step_ + 1) % 5;
        }
    } else {
        // 4-step: QF at all steps; HF at steps 1,3; IRQ at step 3.
        static const int STEPS4[4] = {7457, 14913, 22371, 29829};
        if (frame_counter_ == (uint32_t)STEPS4[step]) {
            clock_quarter_frame();
            if (step == 1 || step == 3) clock_half_frame();
            if (step == 3 && !irq_inhibit_) frame_irq_ = true;
            frame_step_ = (frame_step_ + 1) % 4;
        }
    }
}

// ── Main tick ─────────────────────────────────────────────────────────────

bool APU::tick() {
    frame_counter_++;

    int max_steps = five_step_mode_ ? 5 : 4;
    clock_frame_sequencer(frame_step_ % max_steps);
    if (frame_counter_ >= (five_step_mode_ ? 37282u : 29830u)) {
        frame_counter_ = 0;
        frame_step_    = 0;
    }

    // Clock timers
    // Pulse and noise clock at half the CPU rate; triangle and DMC clock every cycle.
    // Use apu_half_ (not frame_counter_ % 2) so the phase is continuous across frame resets.
    apu_half_ = !apu_half_;
    if (apu_half_) {
        pulse1_.clock_timer();
        pulse2_.clock_timer();
        noise_.clock_timer();
    }
    triangle_.clock_timer();
    dmc_.clock_timer();

    // Audio sample output — box-filter averaging to anti-alias downsampling
    sample_accum_ += mix_output();
    sample_accum_count_++;
    sample_timer_ += 1.0;
    bool new_sample = false;
    if (sample_timer_ >= sample_period_) {
        sample_timer_ -= sample_period_;
        float avg = (sample_accum_count_ > 0)
                    ? (float)(sample_accum_ / sample_accum_count_) : 0.0f;
        sample_accum_       = 0.0;
        sample_accum_count_ = 0;
        // NES hardware filter chain (matches 2A03 + external RC):
        //   mix → HP1(90Hz) → LP(14kHz) → HP2(440Hz) → output
        // HP1: α = e^(-2π*90/44100) ≈ 0.9873  (inside 2A03, removes DC first)
        float hp1 = 0.9873f * (hp1_prev_out_ + avg - hp1_prev_in_);
        hp1_prev_in_  = avg;
        hp1_prev_out_ = hp1;
        // LP:  β = e^(-2π*14000/44100) ≈ 0.1367  (inside 2A03, smooths aliases)
        float lp = 0.8633f * hp1 + 0.1367f * lp_prev_out_;
        lp_prev_out_ = lp;
        // HP2: α = e^(-2π*440/44100) ≈ 0.9394  (external cap)
        float hp2 = 0.9394f * (hp2_prev_out_ + lp - hp2_prev_in_);
        hp2_prev_in_  = lp;
        hp2_prev_out_ = hp2;
        sample_buf_.push_back(hp2);
        new_sample = true;
    }

    return new_sample;
}

std::vector<float> APU::drain_samples() {
    std::vector<float> out;
    out.swap(sample_buf_);
    sample_buf_.reserve(1024);
    return out;
}
