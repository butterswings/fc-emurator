#include "bus.h"
#include "nes/cpu/cpu.h"
#include "nes/ppu/ppu.h"
#include "nes/apu/apu.h"
#include "nes/cartridge/cartridge.h"
#include "nes/controller.h"

static const PPU::MirrorMode kMirrorTable[] = {
    PPU::MirrorMode::Horizontal,
    PPU::MirrorMode::Vertical,
    PPU::MirrorMode::FourScreen,
    PPU::MirrorMode::SingleLow,
    PPU::MirrorMode::SingleHigh,
};

Bus::Bus() {}

// ── CPU bus ───────────────────────────────────────────────────────────────

uint8_t Bus::cpu_read(uint16_t addr) {
    uint8_t result = 0;
    if (addr <= 0x1FFF) {
        result = ram_[addr & 0x07FF]; // 2KB mirrored
    } else if (addr <= 0x3FFF) {
        if (ppu_) result = ppu_->cpu_read(0x2000 + (addr & 0x0007));
    } else if (addr == 0x4015) {
        if (apu_) result = apu_->cpu_read(addr);
    } else if (addr == 0x4016) {
        if (ctrl1_) result = ctrl1_->read() | 0x40;
    } else if (addr == 0x4017) {
        if (ctrl2_) result = ctrl2_->read() | 0x40;
    } else if (addr >= 0x4020) {
        if (cart_) result = cart_->mapper()->cpu_read(addr);
    }
    // Game Genie / cheat intercept: substitute value when address matches
    for (const auto& c : cheats_) {
        if (c.address == addr && (c.compare < 0 || c.compare == result))
            return c.value;
    }
    return result;
}

void Bus::cpu_write(uint16_t addr, uint8_t data) {
    if (addr <= 0x1FFF) {
        ram_[addr & 0x07FF] = data;
        return;
    }
    if (addr <= 0x3FFF) {
        if (ppu_) ppu_->cpu_write(0x2000 + (addr & 0x0007), data);
        return;
    }
    if (addr == 0x4014) {
        // OAM DMA – suspend CPU for 513 (or 514) cycles
        if (ppu_) { ppu_->oam_dma(data); dma_stall = 513; }
        return;
    }
    if (addr >= 0x4000 && addr <= 0x4017) {
        if (apu_) apu_->cpu_write(addr, data);
        if (addr == 0x4016) {
            if (ctrl1_) ctrl1_->write(data);
            if (ctrl2_) ctrl2_->write(data);
        }
        return;
    }
    if (addr >= 0x4020) {
        if (!cart_) return;
        cart_->mapper()->cpu_write(addr, data);
        // Propagate dynamic mirroring changes (MMC1, MMC3, etc.)
        int m = cart_->mapper()->mirror_mode_dynamic();
        constexpr int kMirrorTableSize = (int)(sizeof(kMirrorTable) / sizeof(kMirrorTable[0]));
        if (m >= 0 && m < kMirrorTableSize && ppu_)
            ppu_->set_mirror_mode(kMirrorTable[m]);
    }
}

void Bus::scanline_tick() {
    if (cart_) cart_->mapper()->scanline_tick();
}

// ── PPU bus ───────────────────────────────────────────────────────────────

uint8_t Bus::ppu_read(uint16_t addr) {
    if (addr < 0x2000) {
        if (cart_) return cart_->mapper()->ppu_read(addr);
    }
    return 0; // nametables handled inside PPU using its own VRAM
}

void Bus::ppu_write(uint16_t addr, uint8_t data) {
    if (addr < 0x2000 && cart_) {
        cart_->mapper()->ppu_write(addr, data);
    }
}
