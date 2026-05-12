#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "mapper.h"

// iNES / NES 2.0 ROM header
struct iNESHeader {
    uint8_t  magic[4];      // "NES\x1A"
    uint8_t  prg_banks;     // 16KB PRG-ROM units
    uint8_t  chr_banks;     // 8KB CHR-ROM units (0 = CHR-RAM)
    uint8_t  flags6;        // Mapper lo nibble, mirroring, battery, trainer
    uint8_t  flags7;        // Mapper hi nibble, NES2 identifier
    uint8_t  prg_ram_size;  // 8KB units of PRG-RAM
    uint8_t  flags9;
    uint8_t  flags10;
    uint8_t  padding[5];
};

enum class MirrorMode {
    Horizontal,
    Vertical,
    FourScreen,
    SingleLow,
    SingleHigh,
};

// Holds ROM data and owns the Mapper instance.
class Cartridge {
public:
    static std::unique_ptr<Cartridge> load(const std::string& path);

    Mapper*    mapper()      const { return mapper_.get(); }
    MirrorMode mirror_mode() const { return mirror_; }
    bool       has_battery() const { return battery_; }

    // Raw data accessors (used by mappers)
    std::vector<uint8_t>& prg_rom() { return prg_rom_; }
    std::vector<uint8_t>& chr_rom() { return chr_rom_; }
    std::vector<uint8_t>& prg_ram() { return prg_ram_; }

private:
    Cartridge() = default;

    std::vector<uint8_t> prg_rom_;
    std::vector<uint8_t> chr_rom_;
    std::vector<uint8_t> prg_ram_;

    MirrorMode mirror_ = MirrorMode::Horizontal;
    bool       battery_ = false;

    std::unique_ptr<Mapper> mapper_;
};
