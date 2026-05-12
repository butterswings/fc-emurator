#pragma once
#include <array>
#include <cstdint>
#include <functional>

class Bus;

// NES Picture Processing Unit (2C02).
//
// Rendering timeline:
//   Scanlines  0-239 : Visible scanlines (256 pixels each)
//   Scanline   240   : Post-render (idle)
//   Scanlines 241-260: VBlank – NMI fires at scanline 241, dot 1
//   Scanline   261   : Pre-render (sprite evaluation, scroll reloads)
//
// One PPU clock = 1/3 CPU clock (NTSC).
// One frame = 89342 PPU clocks (even) / 89341 (odd, rendering on) → avg 89341.5.
//
class PPU {
public:
    static constexpr int SCREEN_W = 256;
    static constexpr int SCREEN_H = 240;

    explicit PPU(Bus& bus);

    void reset();

    // Step one PPU dot. Returns true when a complete frame is ready.
    bool tick();

    // CPU-side register access ($2000–$2007)
    uint8_t cpu_read(uint16_t addr);
    void    cpu_write(uint16_t addr, uint8_t data);

    // OAM DMA ($4014 write) – CPU writes 256 bytes starting at page*$100
    void oam_dma(uint8_t page);

    // Frame buffer: 256×240 packed 0x00RRGGBB pixels
    const std::array<uint32_t, SCREEN_W * SCREEN_H>& framebuffer() const {
        return framebuffer_;
    }

    bool nmi_triggered = false; // set by PPU, consumed by CPU/NES

    // Nametable mirroring – set by NES after cartridge is loaded.
    // Mappers that change mirroring dynamically should call set_mirror_mode.
    enum class MirrorMode { Horizontal, Vertical, FourScreen, SingleLow, SingleHigh };
    void set_mirror_mode(MirrorMode m) { mirror_ = m; }

private:
    Bus& bus_;
    MirrorMode mirror_ = MirrorMode::Horizontal;

    // ── VRAM / nametable / palette RAM ──────────────────────────────────
    std::array<uint8_t, 2048> vram_      = {};  // 2KB nametable RAM
    std::array<uint8_t, 32>   palette_   = {};  // 32-byte palette RAM
    std::array<uint8_t, 256>  oam_       = {};  // 64 sprites × 4 bytes
    std::array<uint8_t, 32>   oam2_      = {};  // secondary OAM (8 sprites)

    // ── Registers ────────────────────────────────────────────────────────
    uint8_t ctrl_   = 0;  // $2000 PPUCTRL
    uint8_t mask_   = 0;  // $2001 PPUMASK
    uint8_t status_ = 0;  // $2002 PPUSTATUS
    uint8_t oam_addr_ = 0; // $2003

    // Loopy registers for scroll / VRAM addressing
    uint16_t v_ = 0;   // current VRAM address  (15-bit)
    uint16_t t_ = 0;   // temporary VRAM address (15-bit)
    uint8_t  x_ = 0;   // fine X scroll          (3-bit)
    bool     w_ = false; // first/second write toggle

    uint8_t  data_buf_ = 0; // delayed read buffer for PPUDATA

    // ── Rendering position ───────────────────────────────────────────────
    int  scanline_  = 261; // start at pre-render line
    int  dot_       = 0;
    bool odd_frame_ = false; // NTSC: odd frames skip dot 340 of pre-render scanline

    // ── Background shift registers ───────────────────────────────────────
    uint16_t bg_shift_lo_  = 0;
    uint16_t bg_shift_hi_  = 0;
    uint16_t bg_attr_lo_   = 0;
    uint16_t bg_attr_hi_   = 0;

    // Latches filled during fetch phase
    uint8_t nt_latch_   = 0;
    uint8_t at_latch_   = 0;
    uint8_t bg_lo_latch_ = 0;
    uint8_t bg_hi_latch_ = 0;

    // ── Sprite rendering ─────────────────────────────────────────────────
    struct Sprite {
        uint8_t x, y;
        uint8_t tile;
        uint8_t attr;
        uint8_t lo, hi;   // pattern data
        bool    valid;
    };
    std::array<Sprite, 8> sprites_      = {};
    int                   sprite_count_ = 0;
    bool                  sprite0_here_ = false; // scanline has sprite 0

    uint8_t oam_eval_n_ = 0; // sprite evaluation index

    // ── Output ───────────────────────────────────────────────────────────
    std::array<uint32_t, SCREEN_W * SCREEN_H> framebuffer_ = {};

    // ── Internal helpers ─────────────────────────────────────────────────
    uint8_t  ppu_read(uint16_t addr);
    void     ppu_write(uint16_t addr, uint8_t data);
    uint16_t nametable_mirror(uint16_t addr) const;

    bool rendering_enabled() const;

    // Background pipeline
    void fetch_nt();
    void fetch_at();
    void fetch_bg_lo();
    void fetch_bg_hi();
    void reload_shifters();
    void shift_bg();
    void inc_coarse_x();
    void inc_fine_y();
    void copy_x();
    void copy_y();

    // Sprite evaluation for next scanline
    void eval_sprites();
    void fetch_sprites();

    // Put one pixel
    void render_pixel();

    // Ctrl register helpers
    uint16_t base_nt_addr()      const;
    uint16_t bg_pattern_addr()   const;
    uint16_t spr_pattern_addr()  const;
    uint8_t  sprite_height()     const; // 8 or 16
    uint8_t  vram_increment()    const; // 1 or 32
    bool     nmi_output()        const;
};
