#include "mapper000.h"

Mapper000::Mapper000(std::vector<uint8_t>& prg,
                     std::vector<uint8_t>& chr,
                     bool chr_ram)
    : prg_(prg), chr_(chr), chr_ram_(chr_ram) {}

uint8_t Mapper000::cpu_read(uint16_t addr) {
    if (addr < 0x8000) return 0;
    // Mirror $C000-$FFFF to $8000-$BFFF when only 1 PRG bank (16KB)
    uint16_t offset = addr - 0x8000;
    if (prg_.size() == 16384) {
        offset &= 0x3FFF; // mirror
    }
    return prg_[offset % prg_.size()];
}

void Mapper000::cpu_write(uint16_t /*addr*/, uint8_t /*data*/) {
    // NROM has no bank switching – writes are ignored
}

uint8_t Mapper000::ppu_read(uint16_t addr) {
    if (addr >= 0x2000) return 0;
    return chr_[addr % chr_.size()];
}

void Mapper000::ppu_write(uint16_t addr, uint8_t data) {
    // Only writable if CHR-RAM
    if (chr_ram_ && addr < 0x2000) {
        chr_[addr] = data;
    }
}
