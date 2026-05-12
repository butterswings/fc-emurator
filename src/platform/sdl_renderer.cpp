#include "sdl_renderer.h"
#include <stdexcept>
#include <string>
#include <cmath>

SDLRenderer::SDLRenderer(SDL_Renderer* renderer, float gamma)
    : renderer_(renderer)
{
    texture_ = SDL_CreateTexture(
        renderer_,
        SDL_PIXELFORMAT_ARGB8888,
        SDL_TEXTUREACCESS_STREAMING,
        NES_W, NES_H
    );
    if (!texture_) {
        throw std::runtime_error(std::string("SDL_CreateTexture: ") + SDL_GetError());
    }

    // Pre-compute gamma LUT
    for (int i = 0; i < 256; i++) {
        lut_[i] = static_cast<uint8_t>(
            std::round(255.0f * std::pow(i / 255.0f, gamma)));
    }
}

SDLRenderer::~SDLRenderer() {
    if (texture_) SDL_DestroyTexture(texture_);
}

void SDLRenderer::present(const uint32_t* framebuffer) {
    // Apply gamma correction to each pixel
    for (int i = 0; i < NES_W * NES_H; i++) {
        uint32_t c = framebuffer[i];
        uint8_t r = lut_[(c >> 16) & 0xFF];
        uint8_t g = lut_[(c >>  8) & 0xFF];
        uint8_t b = lut_[ c        & 0xFF];
        buf_[i] = 0xFF000000u | (uint32_t(r) << 16) | (uint32_t(g) << 8) | b;
    }

    SDL_UpdateTexture(texture_, nullptr, buf_.data(), NES_W * sizeof(uint32_t));
    SDL_RenderClear(renderer_);

    SDL_Rect dst = { 0, 0, NES_W * SCALE, NES_H * SCALE };
    SDL_RenderCopy(renderer_, texture_, nullptr, &dst);
    SDL_RenderPresent(renderer_);
}
