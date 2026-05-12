#include "sdl_audio.h"
#include <cstring>
#include <algorithm>

SDLAudio::SDLAudio() {
    ring_.resize(SAMPLE_RATE); // 1 second of buffer
}

SDLAudio::~SDLAudio() {
    if (device_) SDL_CloseAudioDevice(device_);
}

bool SDLAudio::init() {
    SDL_AudioSpec want{}, got{};
    want.freq     = SAMPLE_RATE;
    want.format   = AUDIO_F32SYS;
    want.channels = CHANNELS;
    want.samples  = BUFFER_SAMPLES;
    want.callback = audio_callback;
    want.userdata = this;

    device_ = SDL_OpenAudioDevice(nullptr, 0, &want, &got, 0);
    if (!device_) return false;

    SDL_PauseAudioDevice(device_, 0); // start playing
    return true;
}

void SDLAudio::push_samples(std::vector<float> samples) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (float s : samples) {
        // Discard samples that would push buffered ahead beyond ~93ms (4096 samples)
        if (write_pos_ - read_pos_ >= 4096) continue;
        ring_[write_pos_ % ring_.size()] = s;
        write_pos_++;
    }
}

void SDLAudio::pause(bool p) {
    if (device_) SDL_PauseAudioDevice(device_, p ? 1 : 0);
}

void SDLAudio::audio_callback(void* userdata, uint8_t* stream, int len) {
    auto* self = static_cast<SDLAudio*>(userdata);
    int   count = len / sizeof(float);
    self->fill_buffer(reinterpret_cast<float*>(stream), count);
}

void SDLAudio::fill_buffer(float* out, int count) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (int i = 0; i < count; i++) {
        if (read_pos_ < write_pos_) {
            last_sample_ = ring_[read_pos_++ % ring_.size()];
        }
        // On underrun, hold last sample (avoids click from sudden jump to 0)
        out[i] = last_sample_;
    }
}
