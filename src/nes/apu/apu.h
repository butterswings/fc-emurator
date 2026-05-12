#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "pulse.h"
#include "triangle.h"
#include "noise.h"
#include "dmc.h"

class Bus;

// NES Audio Processing Unit (part of the 2A03).
//
// The APU is clocked every CPU cycle.  Audio samples are generated at
// ~1789773 Hz and must be downsampled for the host audio device.
//
class APU {
public:
    static constexpr double CPU_HZ      = 1789773.0;
    static constexpr int    SAMPLE_RATE = 44100;

    explicit APU(Bus& bus);

    void reset();

    // Step one CPU cycle.  Returns true if a new audio sample is ready.
    bool tick();

    // CPU register access ($4000–$4017)
    uint8_t cpu_read(uint16_t addr);
    void    cpu_write(uint16_t addr, uint8_t data);

    // Drain buffered samples; called by the audio backend each frame.
    std::vector<float> drain_samples();

    bool irq_pending() const { return frame_irq_ || dmc_.irq_flag; }

private:
    Bus& bus_;

    PulseChannel    pulse1_, pulse2_;
    TriangleChannel triangle_;
    NoiseChannel    noise_;
    DMCChannel      dmc_;

    // Frame counter / sequencer
    bool     five_step_mode_  = false; // false = 4-step, true = 5-step
    bool     irq_inhibit_     = false;
    bool     frame_irq_       = false;
    uint32_t frame_counter_   = 0;
    int      frame_step_      = 0;
    bool     apu_half_        = false; // toggles every CPU cycle; drives pulse/noise timer phase

    // Sample accumulator (audio output)
    double   sample_accum_       = 0.0;  // sum of mix outputs since last sample
    int      sample_accum_count_ = 0;    // number of accumulated values
    double   sample_period_      = CPU_HZ / SAMPLE_RATE;
    double   sample_timer_       = 0.0;
    // NES hardware signal chain (inside 2A03 + external RC):
    //   mix → HP1(90Hz) → LP(14kHz) → HP2(440Hz) → output
    // HP: y[n] = α*(y[n-1] + x[n] - x[n-1]),  α = e^(-2π*fc/fs)
    // LP: y[n] = (1-β)*x[n] + β*y[n-1],        β = e^(-2π*fc/fs)
    float    hp1_prev_in_  = 0.0f;   // HP1 ~90 Hz
    float    hp1_prev_out_ = 0.0f;
    float    hp2_prev_in_  = 0.0f;   // HP2 ~440 Hz
    float    hp2_prev_out_ = 0.0f;
    float    lp_prev_out_  = 0.0f;   // LP  ~14 kHz
    std::vector<float> sample_buf_;

    void clock_frame_sequencer(int step);
    void clock_quarter_frame();
    void clock_half_frame();
    float mix_output();

    // Lookup tables for non-linear mixing
    float pulse_table_[31]  = {};
    float tnd_table_[203]   = {};
    void  build_mix_tables();
};
