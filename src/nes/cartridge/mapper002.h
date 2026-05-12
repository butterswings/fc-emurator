#pragma once
#include "mapper.h"
#include <vector>

// Mapper 002 – UxROM
// Switchable 16KB PRG bank at $8000, fixed last bank at $C000.
// Games: Mega Man, Castlevania, Contra, Duck Tales
class Mapper002 : public Mapper {
public:
    Mapper002(std::vector<uint8_t>& prg, std::vector<uint8_t>& chr, bool chr_ram);

    uint8_t cpu_read(uint16_t addr) override;
    void    cpu_write(uint16_t addr, uint8_t data) override;
    uint8_t ppu_read(uint16_t addr) override;
    void    ppu_write(uint16_t addr, uint8_t data) override;

private:
    std::vector<uint8_t>& prg_;
    std::vector<uint8_t>& chr_;
    bool chr_ram_;
    uint8_t prg_bank_ = 0;
};
