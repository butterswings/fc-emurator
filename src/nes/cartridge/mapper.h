#pragma once
#include <cstdint>

// Abstract base for all NES memory mappers.
// CPU/PPU bus reads and writes flow through these virtual methods.
class Mapper {
public:
    virtual ~Mapper() = default;

    // CPU address space: $4020-$FFFF
    virtual uint8_t cpu_read(uint16_t addr) = 0;
    virtual void    cpu_write(uint16_t addr, uint8_t data) = 0;

    // PPU address space: $0000-$1FFF (pattern tables / CHR)
    virtual uint8_t ppu_read(uint16_t addr) = 0;
    virtual void    ppu_write(uint16_t addr, uint8_t data) = 0;

    // Called once per PPU scanline (used by MMC3 IRQ counter)
    virtual void scanline_tick() {}

    // True if the mapper has a pending IRQ
    virtual bool irq_pending() { return false; }
    virtual void clear_irq()   {}

    // Dynamic mirroring: returns 0=H,1=V,2=Four,3=SingleLow,4=SingleHigh, or -1=unchanged
    virtual int mirror_mode_dynamic() const { return -1; }
};
