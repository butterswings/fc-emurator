#pragma once
#include <SDL.h>
#include <vector>
#include <mutex>

// SDL2 audio output backend.
// Receives float samples from the APU and feeds them to SDL2's audio callback.
class SDLAudio {
public:
    static constexpr int SAMPLE_RATE    = 44100;
    static constexpr int CHANNELS       = 1;     // mono
    static constexpr int BUFFER_SAMPLES = 1024;  // SDL callback size

    SDLAudio();
    ~SDLAudio();

    bool init();

    // Push samples produced this frame into the ring buffer.
    void push_samples(std::vector<float> samples);

    void pause(bool p);

private:
    SDL_AudioDeviceID device_ = 0;

    // Lock-free ring buffer (mutex-protected for simplicity)
    std::vector<float> ring_;
    std::mutex         mutex_;
    size_t             write_pos_ = 0;
    size_t             read_pos_  = 0;
    float              last_sample_ = 0.0f; // held on underrun to avoid click

    static void audio_callback(void* userdata, uint8_t* stream, int len);
    void        fill_buffer(float* out, int count);
};
