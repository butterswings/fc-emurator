#include "mapper001.h"

Mapper001::Mapper001(std::vector<uint8_t>& prg,
                     std::vector<uint8_t>& chr,
                     std::vector<uint8_t>& prg_ram,
                     bool chr_ram)
    : prg_(prg), chr_(chr), prg_ram_(prg_ram), chr_ram_(chr_ram) {}

// ── CPU bus ──────────────────────────────────────────────────────────────

uint8_t Mapper001::cpu_read(uint16_t addr) {
    if (addr >= 0x6000 && addr <= 0x7FFF) {
        return prg_ram_[(addr - 0x6000) % prg_ram_.size()];
    }
    if (addr >= 0x8000) {
        return prg_[prg_offset((addr < 0xC000) ? 0 : 1) + (addr & 0x3FFF)];
    }
    return 0;
}

void Mapper001::cpu_write(uint16_t addr, uint8_t data) {
    if (addr >= 0x6000 && addr <= 0x7FFF) {
        prg_ram_[(addr - 0x6000) % prg_ram_.size()] = data;
        return;
    }
    if (addr < 0x8000) return;

    if (data & 0x80) {
        // Reset shift register
        shift_reg_   = 0x10;
        shift_count_ = 0;
        ctrl_reg_   |= 0x0C; // PRG mode 3
        return;
    }

    // Shift one bit in (LSB first)
    shift_reg_ = ((data & 0x01) << 4) | (shift_reg_ >> 1);
    shift_count_++;

    if (shift_count_ == 5) {
        write_register(addr, shift_reg_ & 0x1F);
        shift_reg_   = 0x10;
        shift_count_ = 0;
    }
}

void Mapper001::write_register(uint16_t addr, uint8_t data) {
    if (addr <= 0x9FFF)      ctrl_reg_   = data;
    else if (addr <= 0xBFFF) chr_bank_0_ = data;
    else if (addr <= 0xDFFF) chr_bank_1_ = data;
    else                     prg_bank_   = data & 0x0F;
}

// ── PRG bank offset calculation ──────────────────────────────────────────

uint32_t Mapper001::prg_offset(int slot) const {
    int last = (int)(prg_.size() / 16384) - 1;
    int mode = (ctrl_reg_ >> 2) & 0x03;

    if (mode == 0 || mode == 1) {
        // 32KB switchable – ignore lower bit of bank
        int bank = (prg_bank_ & 0xFE) + slot;
        return (uint32_t)(bank % (prg_.size() / 16384)) * 16384;
    }
    if (mode == 2) {
        // Fix first bank at $8000, switch last bank at $C000
        if (slot == 0) return 0;
        return (uint32_t)(prg_bank_ % (prg_.size() / 16384)) * 16384;
    }
    // mode == 3: Fix last bank at $C000, switch first bank at $8000
    if (slot == 0) return (uint32_t)(prg_bank_ % (prg_.size() / 16384)) * 16384;
    return (uint32_t)last * 16384;
}

// ── CHR bank offset calculation ──────────────────────────────────────────

uint32_t Mapper001::chr_offset(int slot) const {
    int banks = (int)(chr_.size() / 4096);
    if (banks == 0) return 0;

    if (ctrl_reg_ & 0x10) {
        // 4KB switching mode
        uint8_t bank = (slot == 0) ? chr_bank_0_ : chr_bank_1_;
        return (uint32_t)(bank % banks) * 4096;
    }
    // 8KB switching mode – chr_bank_0_ selects a 8KB block (bit 0 ignored)
    int bank = (chr_bank_0_ & 0xFE) + slot;
    return (uint32_t)(bank % banks) * 4096;
}

// ── PPU bus ──────────────────────────────────────────────────────────────

uint8_t Mapper001::ppu_read(uint16_t addr) {
    if (addr >= 0x2000) return 0;
    int slot = (addr < 0x1000) ? 0 : 1;
    return chr_[chr_offset(slot) + (addr & 0x0FFF)];
}

// ctrl_reg_[1:0]: 0=SingleLow, 1=SingleHigh, 2=Vertical, 3=Horizontal
int Mapper001::mirror_mode_dynamic() const {
    static const int tbl[4] = { 3, 4, 1, 0 }; // SingleLow, SingleHigh, Vertical, Horizontal
    return tbl[ctrl_reg_ & 0x03];
}

void Mapper001::ppu_write(uint16_t addr, uint8_t data) {
    if (chr_ram_ && addr < 0x2000) {
        int slot = (addr < 0x1000) ? 0 : 1;
        chr_[chr_offset(slot) + (addr & 0x0FFF)] = data;
    }
}
