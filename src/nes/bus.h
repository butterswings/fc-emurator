#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

// A single Game Genie / cheat entry intercepted during CPU reads.
struct CheatEntry {
    uint16_t address;
    uint8_t  value;
    int      compare; // -1 = unconditional; 0-255 = replace only when read value == compare
};

class CPU;
class PPU;
class APU;
class Cartridge;
class Controller;

// Main NES system bus.
//
// Memory map ($0000–$FFFF):
//   $0000–$07FF  2KB internal RAM (mirrored ×4 to $1FFF)
//   $2000–$2007  PPU registers    (mirrored to $3FFF)
//   $4000–$4013  APU channel registers
//   $4014        OAM DMA
//   $4015        APU status / IRQ
//   $4016        Controller 1 strobe / read
//   $4017        Controller 2 read / APU frame counter
//   $4020–$FFFF  Cartridge (mapper)
//
class Bus {
public:
    Bus();

    // Component attachment (called by NES before reset)
    void attach_cpu(CPU* cpu)               { cpu_ = cpu; }
    void attach_ppu(PPU* ppu)               { ppu_ = ppu; }
    void attach_apu(APU* apu)               { apu_ = apu; }
    void attach_cartridge(Cartridge* cart)  { cart_ = cart; }
    void attach_controllers(Controller* c1, Controller* c2) {
        ctrl1_ = c1; ctrl2_ = c2;
    }

    // CPU bus access
    uint8_t cpu_read(uint16_t addr);
    void    cpu_write(uint16_t addr, uint8_t data);

    // PPU bus access (for cartridge CHR / nametable mirroring)
    uint8_t ppu_read(uint16_t addr);
    void    ppu_write(uint16_t addr, uint8_t data);

    // Clock the mapper's scanline IRQ counter (call once per PPU visible scanline)
    void scanline_tick();

    // Replace the active cheat list (Game Genie intercepts on cpu_read).
    void set_cheats(std::vector<CheatEntry> cheats) { cheats_ = std::move(cheats); }

    // Pending DMA stall cycles (OAM DMA suspends the CPU)
    int  dma_stall = 0;

private:
    std::array<uint8_t, 2048> ram_ = {};
    std::vector<CheatEntry>   cheats_;

    CPU*        cpu_   = nullptr;
    PPU*        ppu_   = nullptr;
    APU*        apu_   = nullptr;
    Cartridge*  cart_  = nullptr;
    Controller* ctrl1_ = nullptr;
    Controller* ctrl2_ = nullptr;
};
