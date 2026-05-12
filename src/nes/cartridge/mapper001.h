#pragma once
#include "mapper.h"
#include <vector>

// Mapper 001 – MMC1 (SxROM)
// Configurable PRG/CHR banking via a serial shift register.
// Games: Mega Man 2, Metroid, The Legend of Zelda, Castlevania II
class Mapper001 : public Mapper {
public:
    Mapper001(std::vector<uint8_t>& prg, std::vector<uint8_t>& chr,
              std::vector<uint8_t>& prg_ram, bool chr_ram);

    uint8_t cpu_read(uint16_t addr) override;
    void    cpu_write(uint16_t addr, uint8_t data) override;
    uint8_t ppu_read(uint16_t addr) override;
    void    ppu_write(uint16_t addr, uint8_t data) override;
    int     mirror_mode_dynamic() const override;

private:
    std::vector<uint8_t>& prg_;
    std::vector<uint8_t>& chr_;
    std::vector<uint8_t>& prg_ram_;
    bool chr_ram_;

    // Shift register
    uint8_t shift_reg_  = 0x10; // reset state: bit4 set
    uint8_t shift_count_ = 0;

    // Internal registers (written via shift)
    uint8_t ctrl_reg_     = 0x0C; // PRG mode 3, CHR mode 0
    uint8_t chr_bank_0_   = 0;
    uint8_t chr_bank_1_   = 0;
    uint8_t prg_bank_     = 0;

    void write_register(uint16_t addr, uint8_t data);
    uint32_t prg_offset(int slot) const;  // slot 0 = $8000, slot 1 = $C000
    uint32_t chr_offset(int slot) const;  // slot 0 = $0000, slot 1 = $1000
};
