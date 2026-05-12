#include "mapper004.h"
#include <algorithm>

Mapper004::Mapper004(std::vector<uint8_t>& prg,
                     std::vector<uint8_t>& chr,
                     std::vector<uint8_t>& prg_ram,
                     bool chr_ram)
    : prg_(prg), chr_(chr), prg_ram_(prg_ram), chr_ram_(chr_ram) {
    update_prg_offsets();
    update_chr_offsets();
}

// ── PRG bank offsets ──────────────────────────────────────────────────────

void Mapper004::update_prg_offsets() {
    int    num_banks = (int)(prg_.size() / 8192);
    int    last      = num_banks - 1;
    int    second    = num_banks - 2;

    if (bank_select_ & 0x40) {
        // PRG mode 1: fixed first two banks, switch last two
        prg_offsets_[0] = (uint32_t)(second % num_banks) * 8192;
        prg_offsets_[1] = (uint32_t)(bank_regs_[7] % num_banks) * 8192;
        prg_offsets_[2] = (uint32_t)(bank_regs_[6] % num_banks) * 8192;
        prg_offsets_[3] = (uint32_t)(last % num_banks) * 8192;
    } else {
        // PRG mode 0: switch first two banks, fixed last two
        prg_offsets_[0] = (uint32_t)(bank_regs_[6] % num_banks) * 8192;
        prg_offsets_[1] = (uint32_t)(bank_regs_[7] % num_banks) * 8192;
        prg_offsets_[2] = (uint32_t)(second % num_banks) * 8192;
        prg_offsets_[3] = (uint32_t)(last % num_banks) * 8192;
    }
}

// ── CHR bank offsets ──────────────────────────────────────────────────────

void Mapper004::update_chr_offsets() {
    int num_banks = (int)(chr_.size() / 1024); // 1KB units
    if (num_banks == 0) { chr_offsets_.fill(0); return; }

    if (bank_select_ & 0x80) {
        // CHR mode 1: four 1KB banks at $0000, two 2KB at $1000
        chr_offsets_[0] = (uint32_t)((bank_regs_[2] & 0xFF) % num_banks) * 1024;
        chr_offsets_[1] = (uint32_t)((bank_regs_[3] & 0xFF) % num_banks) * 1024;
        chr_offsets_[2] = (uint32_t)((bank_regs_[4] & 0xFF) % num_banks) * 1024;
        chr_offsets_[3] = (uint32_t)((bank_regs_[5] & 0xFF) % num_banks) * 1024;
        chr_offsets_[4] = (uint32_t)((bank_regs_[0] & 0xFE) % num_banks) * 1024;
        chr_offsets_[5] = (uint32_t)(((bank_regs_[0] & 0xFE) | 1) % num_banks) * 1024;
        chr_offsets_[6] = (uint32_t)((bank_regs_[1] & 0xFE) % num_banks) * 1024;
        chr_offsets_[7] = (uint32_t)(((bank_regs_[1] & 0xFE) | 1) % num_banks) * 1024;
    } else {
        // CHR mode 0: two 2KB banks at $0000, four 1KB at $1000
        chr_offsets_[0] = (uint32_t)((bank_regs_[0] & 0xFE) % num_banks) * 1024;
        chr_offsets_[1] = (uint32_t)(((bank_regs_[0] & 0xFE) | 1) % num_banks) * 1024;
        chr_offsets_[2] = (uint32_t)((bank_regs_[1] & 0xFE) % num_banks) * 1024;
        chr_offsets_[3] = (uint32_t)(((bank_regs_[1] & 0xFE) | 1) % num_banks) * 1024;
        chr_offsets_[4] = (uint32_t)((bank_regs_[2] & 0xFF) % num_banks) * 1024;
        chr_offsets_[5] = (uint32_t)((bank_regs_[3] & 0xFF) % num_banks) * 1024;
        chr_offsets_[6] = (uint32_t)((bank_regs_[4] & 0xFF) % num_banks) * 1024;
        chr_offsets_[7] = (uint32_t)((bank_regs_[5] & 0xFF) % num_banks) * 1024;
    }
}

// ── CPU bus ───────────────────────────────────────────────────────────────

uint8_t Mapper004::cpu_read(uint16_t addr) {
    if (addr >= 0x6000 && addr <= 0x7FFF) {
        if (prg_ram_enabled_) {
            return prg_ram_[(addr - 0x6000) % prg_ram_.size()];
        }
        return 0;
    }
    if (addr >= 0x8000) {
        int slot = (addr - 0x8000) / 8192;
        return prg_[prg_offsets_[slot] + (addr & 0x1FFF)];
    }
    return 0;
}

void Mapper004::cpu_write(uint16_t addr, uint8_t data) {
    if (addr >= 0x6000 && addr <= 0x7FFF) {
        if (prg_ram_enabled_ && !prg_ram_protect_) {
            prg_ram_[(addr - 0x6000) % prg_ram_.size()] = data;
        }
        return;
    }

    bool even = (addr & 0x01) == 0;
    if (addr >= 0x8000 && addr <= 0x9FFF) {
        if (even) {
            bank_select_ = data;
        } else {
            bank_regs_[bank_select_ & 0x07] = data;
        }
        update_prg_offsets();
        update_chr_offsets();
    } else if (addr >= 0xA000 && addr <= 0xBFFF) {
        if (even) {
            h_mirroring_ = (data & 0x01) != 0; // 0=vertical, 1=horizontal
        } else {
            prg_ram_enabled_ = (data & 0x80) != 0;
            prg_ram_protect_ = (data & 0x40) != 0;
        }
    } else if (addr >= 0xC000 && addr <= 0xDFFF) {
        if (even) irq_latch_  = data;
        else       irq_reload_ = true;
    } else if (addr >= 0xE000) {
        if (even) { irq_enabled_ = false; irq_pending_ = false; }
        else        irq_enabled_ = true;
    }
}

// ── PPU bus ───────────────────────────────────────────────────────────────

uint8_t Mapper004::ppu_read(uint16_t addr) {
    if (addr >= 0x2000) return 0;
    int slot = addr / 1024;
    return chr_[chr_offsets_[slot] + (addr & 0x03FF)];
}

void Mapper004::ppu_write(uint16_t addr, uint8_t data) {
    if (chr_ram_ && addr < 0x2000) {
        int slot = addr / 1024;
        chr_[chr_offsets_[slot] + (addr & 0x03FF)] = data;
    }
}

// ── Scanline IRQ counter ──────────────────────────────────────────────────

void Mapper004::scanline_tick() {
    if (irq_counter_ == 0 || irq_reload_) {
        irq_counter_ = irq_latch_;
        irq_reload_  = false;
    } else {
        irq_counter_--;
    }

    if (irq_counter_ == 0 && irq_enabled_) {
        irq_pending_ = true;
    }
}
