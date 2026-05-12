#pragma once
#include <SDL.h>
#include <cstdint>
#include <array>

// Wraps an SDL_Texture that is updated each frame from the NES frame buffer.
class SDLRenderer {
public:
    static constexpr int NES_W = 256;
    static constexpr int NES_H = 240;
    static constexpr int SCALE = 3;

    // gamma > 1.0 darkens mid-tones (compensates for CRT→LCD difference).
    // Default 1.8 reduces overexposure while keeping dark areas intact.
    explicit SDLRenderer(SDL_Renderer* renderer, float gamma = 1.8f);
    ~SDLRenderer();

    // Upload a 256×240 ARGB pixel array and present it.
    void present(const uint32_t* framebuffer);

private:
    SDL_Renderer* renderer_ = nullptr;
    SDL_Texture*  texture_  = nullptr;

    // Pre-computed gamma LUT: lut_[i] = round(255 * (i/255)^gamma)
    std::array<uint8_t, 256> lut_;

    std::array<uint32_t, NES_W * NES_H> buf_; // gamma-corrected copy
};
