#include "mapper002.h"

Mapper002::Mapper002(std::vector<uint8_t>& prg,
                     std::vector<uint8_t>& chr,
                     bool chr_ram)
    : prg_(prg), chr_(chr), chr_ram_(chr_ram) {}

uint8_t Mapper002::cpu_read(uint16_t addr) {
    if (addr < 0x8000) return 0;
    int bank_count = (int)(prg_.size() / 16384);
    if (addr < 0xC000) {
        // Switchable bank
        return prg_[(prg_bank_ % bank_count) * 16384 + (addr & 0x3FFF)];
    }
    // Fixed last bank
    return prg_[(bank_count - 1) * 16384 + (addr & 0x3FFF)];
}

void Mapper002::cpu_write(uint16_t addr, uint8_t data) {
    if (addr >= 0x8000) {
        prg_bank_ = data & 0x0F;
    }
}

uint8_t Mapper002::ppu_read(uint16_t addr) {
    if (addr >= 0x2000) return 0;
    return chr_[addr % chr_.size()];
}

void Mapper002::ppu_write(uint16_t addr, uint8_t data) {
    if (chr_ram_ && addr < 0x2000) {
        chr_[addr] = data;
    }
}
