#pragma once
#include "mapper.h"
#include <vector>

// Mapper 000 – NROM
// Fixed 16KB or 32KB PRG-ROM, 8KB CHR-ROM (or CHR-RAM).
// Games: Super Mario Bros., Donkey Kong, Duck Hunt
class Mapper000 : public Mapper {
public:
    Mapper000(std::vector<uint8_t>& prg, std::vector<uint8_t>& chr, bool chr_ram);

    uint8_t cpu_read(uint16_t addr) override;
    void    cpu_write(uint16_t addr, uint8_t data) override;
    uint8_t ppu_read(uint16_t addr) override;
    void    ppu_write(uint16_t addr, uint8_t data) override;

private:
    std::vector<uint8_t>& prg_;
    std::vector<uint8_t>& chr_;
    bool chr_ram_;          // true = CHR-RAM instead of CHR-ROM
};
