#include "mapper003.h"

Mapper003::Mapper003(std::vector<uint8_t>& prg,
                     std::vector<uint8_t>& chr,
                     bool chr_ram)
    : prg_(prg), chr_(chr), chr_ram_(chr_ram) {}

uint8_t Mapper003::cpu_read(uint16_t addr) {
    if (addr < 0x8000) return 0;
    // Mirror to available PRG size
    return prg_[(addr - 0x8000) % prg_.size()];
}

void Mapper003::cpu_write(uint16_t addr, uint8_t data) {
    if (addr >= 0x8000) {
        chr_bank_ = data & 0x03;
    }
}

uint8_t Mapper003::ppu_read(uint16_t addr) {
    if (addr >= 0x2000) return 0;
    int bank_count = (int)(chr_.size() / 8192);
    return chr_[(chr_bank_ % bank_count) * 8192 + addr];
}

void Mapper003::ppu_write(uint16_t addr, uint8_t data) {
    if (chr_ram_ && addr < 0x2000) {
        chr_[addr] = data;
    }
}
