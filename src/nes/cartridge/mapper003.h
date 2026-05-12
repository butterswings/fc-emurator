#pragma once
#include "mapper.h"
#include <vector>

// Mapper 003 – CNROM
// Fixed PRG, switchable 8KB CHR bank.
// Games: Donkey Kong Classics, Paperboy, Q*bert
class Mapper003 : public Mapper {
public:
    Mapper003(std::vector<uint8_t>& prg, std::vector<uint8_t>& chr, bool chr_ram);

    uint8_t cpu_read(uint16_t addr) override;
    void    cpu_write(uint16_t addr, uint8_t data) override;
    uint8_t ppu_read(uint16_t addr) override;
    void    ppu_write(uint16_t addr, uint8_t data) override;

private:
    std::vector<uint8_t>& prg_;
    std::vector<uint8_t>& chr_;
    bool chr_ram_;
    uint8_t chr_bank_ = 0;
};
