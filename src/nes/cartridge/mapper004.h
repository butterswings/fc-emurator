#pragma once
#include "mapper.h"
#include <array>
#include <vector>

// Mapper 004 – MMC3 (TxROM)
// 8KB switchable PRG/CHR banks, scanline IRQ counter.
// Games: Super Mario Bros. 3, Contra, Double Dragon II, Kirby's Adventure
class Mapper004 : public Mapper {
public:
    Mapper004(std::vector<uint8_t>& prg, std::vector<uint8_t>& chr,
              std::vector<uint8_t>& prg_ram, bool chr_ram);

    uint8_t cpu_read(uint16_t addr) override;
    void    cpu_write(uint16_t addr, uint8_t data) override;
    uint8_t ppu_read(uint16_t addr) override;
    void    ppu_write(uint16_t addr, uint8_t data) override;

    void scanline_tick() override;
    bool irq_pending()  override { return irq_pending_; }
    void clear_irq()    override { irq_pending_ = false; }
    int  mirror_mode_dynamic() const override { return h_mirroring_ ? 0 : 1; } // 0=H, 1=V

private:
    std::vector<uint8_t>& prg_;
    std::vector<uint8_t>& chr_;
    std::vector<uint8_t>& prg_ram_;
    bool chr_ram_;

    // Bank select register
    uint8_t bank_select_   = 0;   // R6/R7 = PRG, R0-R5 = CHR
    std::array<uint8_t, 8> bank_regs_ = {};

    // Mirroring (bit 0 of even $A000 write: 0=vertical, 1=horizontal)
    bool h_mirroring_ = false;

    // PRG-RAM protect
    bool prg_ram_enabled_ = true;
    bool prg_ram_protect_ = false;

    // IRQ
    uint8_t irq_latch_   = 0;
    uint8_t irq_counter_ = 0;
    bool    irq_reload_  = false;
    bool    irq_enabled_ = false;
    bool    irq_pending_ = false;

    // Cached bank offsets (recalculated on bank register writes)
    std::array<uint32_t, 4> prg_offsets_ = {};
    std::array<uint32_t, 8> chr_offsets_ = {};

    void update_prg_offsets();
    void update_chr_offsets();
};
