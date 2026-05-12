#include "ppu.h"
#include "nes/bus.h"
#include "palette.h"
#include <algorithm>
#include <cstring>

// ── Length table (also used by APU) ──────────────────────────────────────
static const uint8_t LENGTH_TABLE[32] = {
    10,254,20,2,40,4,80,6,160,8,60,10,14,12,26,14,
    12,16,24,18,48,20,96,22,192,24,72,26,16,28,32,30
};

PPU::PPU(Bus& bus) : bus_(bus) {}

void PPU::reset() {
    ctrl_   = 0;
    mask_   = 0;
    status_ = 0;
    v_ = t_ = x_ = 0;
    w_ = false;
    scanline_  = 261;
    dot_       = 0;
    odd_frame_ = false;
    nmi_triggered = false;
    framebuffer_.fill(0);
    oam_.fill(0);
    vram_.fill(0);
    palette_.fill(0);
}

// ── Control register helpers ──────────────────────────────────────────────

uint16_t PPU::base_nt_addr()     const { return 0x2000 + (ctrl_ & 0x03) * 0x400; }
uint16_t PPU::bg_pattern_addr()  const { return (ctrl_ & 0x10) ? 0x1000 : 0x0000; }
uint16_t PPU::spr_pattern_addr() const { return (ctrl_ & 0x08) ? 0x1000 : 0x0000; }
uint8_t  PPU::sprite_height()    const { return (ctrl_ & 0x20) ? 16 : 8; }
uint8_t  PPU::vram_increment()   const { return (ctrl_ & 0x04) ? 32 : 1; }
bool     PPU::nmi_output()       const { return (ctrl_ & 0x80) != 0; }

bool PPU::rendering_enabled() const {
    return (mask_ & 0x18) != 0;
}

// ── Nametable mirroring ───────────────────────────────────────────────────

uint16_t PPU::nametable_mirror(uint16_t addr) const {
    // addr is $2000-$3EFF; map to one of 4 nametable slots (each 0x400 bytes)
    addr &= 0x0FFF; // offset within $2000-$2FFF
    uint16_t slot = addr >> 10; // 0-3
    uint16_t offset = addr & 0x3FF;

    // After mirroring, map to 0-0x7FF (two physical nametable pages)
    switch (mirror_) {
        case MirrorMode::Horizontal:
            // Slots 0&1 → page 0, slots 2&3 → page 1
            return ((slot >> 1) << 10) | offset;
        case MirrorMode::Vertical:
            // Slots 0&2 → page 0, slots 1&3 → page 1
            return ((slot & 1) << 10) | offset;
        case MirrorMode::SingleLow:
            return offset;
        case MirrorMode::SingleHigh:
            return 0x400 | offset;
        case MirrorMode::FourScreen:
            return addr & 0x07FF; // only 2KB physical VRAM; clamp to prevent OOB
        default:
            return addr & 0x07FF;
    }
}

// ── VRAM read/write ───────────────────────────────────────────────────────

uint8_t PPU::ppu_read(uint16_t addr) {
    addr &= 0x3FFF;
    if (addr < 0x2000) {
        return bus_.ppu_read(addr); // CHR via mapper
    }
    if (addr < 0x3F00) {
        // Nametable VRAM with mirroring
        return vram_[nametable_mirror(addr)];
    }
    // Palette RAM ($3F00-$3F1F, mirrored)
    addr &= 0x1F;
    if (addr == 0x10 || addr == 0x14 || addr == 0x18 || addr == 0x1C) {
        addr &= 0x0F; // backdrop colour mirrors
    }
    return palette_[addr];
}

void PPU::ppu_write(uint16_t addr, uint8_t data) {
    addr &= 0x3FFF;
    if (addr < 0x2000) {
        bus_.ppu_write(addr, data);
        return;
    }
    if (addr < 0x3F00) {
        vram_[nametable_mirror(addr)] = data;
        return;
    }
    addr &= 0x1F;
    if (addr == 0x10 || addr == 0x14 || addr == 0x18 || addr == 0x1C) {
        addr &= 0x0F;
    }
    palette_[addr] = data;
}

// ── CPU register access ───────────────────────────────────────────────────

uint8_t PPU::cpu_read(uint16_t addr) {
    uint8_t ret = 0;
    switch (addr & 0x07) {
        case 2: { // PPUSTATUS
            ret     = (status_ & 0xE0) | (data_buf_ & 0x1F);
            status_ &= ~0x80; // clear VBlank flag on read
            w_      = false;
            break;
        }
        case 4: // OAMDATA
            ret = oam_[oam_addr_];
            break;
        case 7: { // PPUDATA
            if ((v_ & 0x3FFF) < 0x3F00) {
                ret      = data_buf_;
                data_buf_ = ppu_read(v_);
            } else {
                // Palette reads return immediately
                ret      = ppu_read(v_);
                data_buf_ = ppu_read(v_ - 0x1000);
            }
            v_ += vram_increment();
            break;
        }
        default: break;
    }
    return ret;
}

void PPU::cpu_write(uint16_t addr, uint8_t data) {
    switch (addr & 0x07) {
        case 0: // PPUCTRL
            ctrl_ = data;
            // t: ...GH.. ........ = d: ......GH
            t_ = (t_ & 0xF3FF) | ((uint16_t)(data & 0x03) << 10);
            break;
        case 1: // PPUMASK
            mask_ = data;
            break;
        case 3: // OAMADDR
            oam_addr_ = data;
            break;
        case 4: // OAMDATA
            oam_[oam_addr_++] = data;
            break;
        case 5: // PPUSCROLL
            if (!w_) {
                t_ = (t_ & 0xFFE0) | (data >> 3);
                x_ = data & 0x07;
            } else {
                t_ = (t_ & 0x8C1F) | ((uint16_t)(data & 0xF8) << 2) |
                     ((uint16_t)(data & 0x07) << 12);
            }
            w_ = !w_;
            break;
        case 6: // PPUADDR
            if (!w_) {
                t_ = (t_ & 0x00FF) | ((uint16_t)(data & 0x3F) << 8);
            } else {
                t_ = (t_ & 0xFF00) | data;
                v_ = t_;
            }
            w_ = !w_;
            break;
        case 7: // PPUDATA
            ppu_write(v_, data);
            v_ += vram_increment();
            break;
    }
}

// OAM DMA: write 256 bytes from CPU page into OAM
void PPU::oam_dma(uint8_t page) {
    uint16_t base = (uint16_t)page << 8;
    for (int i = 0; i < 256; i++) {
        oam_[(oam_addr_ + i) & 0xFF] = bus_.cpu_read(base + i);
    }
}

// ── Background fetch helpers ──────────────────────────────────────────────

void PPU::fetch_nt() {
    nt_latch_ = ppu_read(0x2000 | (v_ & 0x0FFF));
}

void PPU::fetch_at() {
    uint16_t at_addr = 0x23C0
        | (v_ & 0x0C00)                // nametable select
        | ((v_ >> 4) & 0x38)           // coarse Y / 4
        | ((v_ >> 2) & 0x07);          // coarse X / 4
    uint8_t  at      = ppu_read(at_addr);
    // Select the 2-bit palette entry for the current tile's quadrant.
    // Attribute byte layout: bits[1:0]=TL, bits[3:2]=TR, bits[5:4]=BL, bits[7:6]=BR
    // coarse_Y[1] = v_[6], coarse_X[1] = v_[1]
    if (v_ & 0x40) at >>= 4;  // bottom half (coarse Y bit 1)
    if (v_ & 0x02) at >>= 2;  // right half  (coarse X bit 1)
    at_latch_ = at & 0x03;
}

void PPU::fetch_bg_lo() {
    uint16_t fine_y = (v_ >> 12) & 0x07;
    bg_lo_latch_ = ppu_read(bg_pattern_addr() + nt_latch_ * 16 + fine_y);
}

void PPU::fetch_bg_hi() {
    uint16_t fine_y = (v_ >> 12) & 0x07;
    bg_hi_latch_ = ppu_read(bg_pattern_addr() + nt_latch_ * 16 + fine_y + 8);
}

void PPU::reload_shifters() {
    bg_shift_lo_ = (bg_shift_lo_ & 0xFF00) | bg_lo_latch_;
    bg_shift_hi_ = (bg_shift_hi_ & 0xFF00) | bg_hi_latch_;
    bg_attr_lo_  = (bg_attr_lo_ & 0xFF00) | ((at_latch_ & 0x01) ? 0xFF : 0x00);
    bg_attr_hi_  = (bg_attr_hi_ & 0xFF00) | ((at_latch_ & 0x02) ? 0xFF : 0x00);
}

void PPU::shift_bg() {
    bg_shift_lo_ <<= 1;
    bg_shift_hi_ <<= 1;
    bg_attr_lo_  <<= 1;
    bg_attr_hi_  <<= 1;
}

void PPU::inc_coarse_x() {
    if ((v_ & 0x001F) == 31) {
        v_ &= ~0x001F;
        v_ ^= 0x0400; // switch nametable
    } else {
        v_++;
    }
}

void PPU::inc_fine_y() {
    if ((v_ & 0x7000) != 0x7000) {
        v_ += 0x1000;
    } else {
        v_ &= ~0x7000;
        uint16_t coarse_y = (v_ >> 5) & 0x1F;
        if (coarse_y == 29) {
            coarse_y = 0;
            v_ ^= 0x0800; // switch nametable
        } else if (coarse_y == 31) {
            coarse_y = 0;
        } else {
            coarse_y++;
        }
        v_ = (v_ & ~0x03E0) | (coarse_y << 5);
    }
}

void PPU::copy_x() {
    // v: ....F.. ...EDCBA = t: ....F.. ...EDCBA
    v_ = (v_ & 0xFBE0) | (t_ & 0x041F);
}

void PPU::copy_y() {
    // v: IHGF.ED CBA..... = t: IHGF.ED CBA.....
    v_ = (v_ & 0x841F) | (t_ & 0x7BE0);
}

// ── Sprite evaluation ─────────────────────────────────────────────────────

void PPU::eval_sprites() {
    sprite_count_ = 0;
    sprite0_here_ = false;
    std::memset(oam2_.data(), 0xFF, 32);

    for (int n = 0; n < 64 && sprite_count_ < 8; n++) {
        uint8_t y = oam_[n * 4 + 0];
        int     row = scanline_ - y;
        if (row >= 0 && row < sprite_height()) {
            if (sprite_count_ == 0 && n == 0) sprite0_here_ = true;
            oam2_[sprite_count_ * 4 + 0] = oam_[n * 4 + 0];
            oam2_[sprite_count_ * 4 + 1] = oam_[n * 4 + 1];
            oam2_[sprite_count_ * 4 + 2] = oam_[n * 4 + 2];
            oam2_[sprite_count_ * 4 + 3] = oam_[n * 4 + 3];
            sprite_count_++;
        }
    }

    // Set sprite overflow flag (simplified: just check if > 8)
    for (int n = 8; n < 64; n++) {
        uint8_t y   = oam_[n * 4 + 0];
        int     row = scanline_ - y;
        if (row >= 0 && row < sprite_height()) {
            status_ |= 0x20;
            break;
        }
    }
}

void PPU::fetch_sprites() {
    for (int i = 0; i < sprite_count_; i++) {
        uint8_t y    = oam2_[i * 4 + 0];
        uint8_t tile = oam2_[i * 4 + 1];
        uint8_t attr = oam2_[i * 4 + 2];
        uint8_t sx   = oam2_[i * 4 + 3];

        int row = scanline_ - y;
        bool flip_v = (attr & 0x80) != 0;
        bool flip_h = (attr & 0x40) != 0;

        uint16_t pattern_base;
        if (sprite_height() == 8) {
            pattern_base = spr_pattern_addr();
            if (flip_v) row = 7 - row;
        } else {
            // 8×16: tile bit 0 selects pattern table
            pattern_base = (tile & 0x01) ? 0x1000 : 0x0000;
            tile &= 0xFE;
            if (flip_v) row = 15 - row;
            if (row >= 8) { tile++; row -= 8; }
        }

        uint8_t lo = ppu_read(pattern_base + tile * 16 + row);
        uint8_t hi = ppu_read(pattern_base + tile * 16 + row + 8);

        if (flip_h) {
            // Reverse bit order
            auto rev = [](uint8_t b) {
                b = (b & 0xF0) >> 4 | (b & 0x0F) << 4;
                b = (b & 0xCC) >> 2 | (b & 0x33) << 2;
                b = (b & 0xAA) >> 1 | (b & 0x55) << 1;
                return b;
            };
            lo = rev(lo);
            hi = rev(hi);
        }

        sprites_[i] = { sx, y, tile, attr, lo, hi, true };
    }
    for (int i = sprite_count_; i < 8; i++) {
        sprites_[i].valid = false;
    }
}

// ── Pixel output ──────────────────────────────────────────────────────────

void PPU::render_pixel() {
    int x = dot_ - 1;
    int y = scanline_;

    // Background pixel
    // All four shift registers are 16-bit; fine X selects from bit 15 downward.
    // Upper byte = current tile data, lower byte = next tile pre-loaded.
    uint8_t bg_pixel = 0, bg_palette = 0;
    if ((mask_ & 0x08) && (x >= 8 || (mask_ & 0x02))) {
        uint16_t mux16 = (uint16_t)(0x8000u >> x_);
        bg_pixel   = ((bg_shift_hi_ & mux16) ? 2 : 0) |
                     ((bg_shift_lo_ & mux16) ? 1 : 0);
        bg_palette = ((bg_attr_hi_  & mux16) ? 2 : 0) |
                     ((bg_attr_lo_  & mux16) ? 1 : 0);
    }

    // Sprite pixel
    uint8_t spr_pixel = 0, spr_palette = 0;
    bool    spr_priority = false, is_sprite0 = false;

    if (mask_ & 0x10) {
        for (int i = 0; i < sprite_count_; i++) {
            if (!sprites_[i].valid) continue;
            int dx = x - sprites_[i].x;
            if (dx < 0 || dx > 7) continue;
            if (x < 8 && !(mask_ & 0x04)) continue;

            uint8_t bit   = (uint8_t)(0x80 >> dx);
            uint8_t pixel = ((sprites_[i].hi & bit) ? 2 : 0) |
                            ((sprites_[i].lo & bit) ? 1 : 0);
            if (pixel == 0) continue;

            spr_pixel    = pixel;
            spr_palette  = (sprites_[i].attr & 0x03) + 4;
            spr_priority = (sprites_[i].attr & 0x20) == 0;
            is_sprite0   = (i == 0 && sprite0_here_);
            break;
        }
    }

    // Sprite 0 hit detection
    if (is_sprite0 && bg_pixel && spr_pixel && x < 255) {
        status_ |= 0x40;
    }

    // Mux: choose which pixel to display
    uint8_t final_pixel   = 0;
    uint8_t final_palette = 0;

    if (!bg_pixel && !spr_pixel) {
        // Both transparent → backdrop
    } else if (!bg_pixel) {
        final_pixel   = spr_pixel;
        final_palette = spr_palette;
    } else if (!spr_pixel) {
        final_pixel   = bg_pixel;
        final_palette = bg_palette;
    } else {
        if (spr_priority) {
            final_pixel   = spr_pixel;
            final_palette = spr_palette;
        } else {
            final_pixel   = bg_pixel;
            final_palette = bg_palette;
        }
    }

    uint8_t colour_idx = ppu_read(0x3F00 + final_palette * 4 + final_pixel);
    colour_idx &= 0x3F;

    framebuffer_[y * SCREEN_W + x] = NES_PALETTE[colour_idx];
}

// ── Main tick ─────────────────────────────────────────────────────────────

bool PPU::tick() {
    bool frame_done = false;

    bool visible_line = (scanline_ >= 0 && scanline_ <= 239);
    bool pre_render   = (scanline_ == 261);
    bool render_line  = visible_line || pre_render;

    // ── Background tiles ─────────────────────────────────────────────────
    if (rendering_enabled() && render_line) {
        if ((dot_ >= 1 && dot_ <= 256) || (dot_ >= 321 && dot_ <= 336)) {
            shift_bg();
            switch ((dot_ - 1) % 8) {
                case 0: reload_shifters(); fetch_nt(); break;
                case 2: fetch_at(); break;
                case 4: fetch_bg_lo(); break;
                case 6: fetch_bg_hi(); break;
                case 7: inc_coarse_x(); break;
            }
        }
        if (dot_ == 256) inc_fine_y();
        if (dot_ == 257) copy_x();
        if (dot_ >= 280 && dot_ <= 304 && pre_render) copy_y();
        // Garbage NT fetches at 337-340 (not strictly needed)
    }

    // ── Scanline IRQ (MMC3): clock at dot 260 of visible scanlines ────────
    if (visible_line && dot_ == 260 && rendering_enabled()) {
        bus_.scanline_tick();
    }

    // ── Sprite evaluation ─────────────────────────────────────────────────
    if (rendering_enabled()) {
        if (dot_ == 257) {
            if (visible_line) eval_sprites();
            else              sprite_count_ = 0;
        }
        if (dot_ == 321 && visible_line) fetch_sprites();
    }

    // ── Pixel output ──────────────────────────────────────────────────────
    if (visible_line && dot_ >= 1 && dot_ <= 256) {
        render_pixel();
    }

    // ── VBlank ────────────────────────────────────────────────────────────
    if (scanline_ == 241 && dot_ == 1) {
        status_ |= 0x80; // set VBlank flag
        if (nmi_output()) {
            nmi_triggered = true;
        }
    }

    // ── Pre-render: clear flags ───────────────────────────────────────────
    if (pre_render && dot_ == 1) {
        status_ &= ~0xE0; // clear VBlank, sprite-0-hit, overflow
        nmi_triggered = false;
    }

    // ── Advance position ──────────────────────────────────────────────────
    dot_++;
    // NTSC: on odd frames with rendering enabled, dot 340 of the pre-render
    // scanline is skipped (89341 PPU clocks vs 89342 on even frames).
    // This gives the correct average frame length of 89341.5 PPU clocks.
    bool skip = pre_render && dot_ == 340 && odd_frame_ && rendering_enabled();
    if (skip || dot_ > 340) {
        dot_ = 0;
        scanline_++;
        if (scanline_ > 261) {
            scanline_ = 0;
            odd_frame_ = !odd_frame_;
            frame_done = true;
        }
    }

    return frame_done;
}
