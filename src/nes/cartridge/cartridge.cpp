#include "cartridge.h"
#include "mapper000.h"
#include "mapper001.h"
#include "mapper002.h"
#include "mapper003.h"
#include "mapper004.h"

#include <fstream>
#include <stdexcept>
#include <cstring>

std::unique_ptr<Cartridge> Cartridge::load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        throw std::runtime_error("Cannot open ROM: " + path);
    }

    iNESHeader hdr;
    f.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));

    if (std::memcmp(hdr.magic, "NES\x1A", 4) != 0) {
        throw std::runtime_error("Not a valid iNES ROM: " + path);
    }

    // Determine mapper number
    uint8_t mapper_id = (hdr.flags7 & 0xF0) | (hdr.flags6 >> 4);

    // Skip trainer if present
    if (hdr.flags6 & 0x04) {
        f.seekg(512, std::ios::cur);
    }

    auto cart = std::unique_ptr<Cartridge>(new Cartridge());

    // Read PRG-ROM
    size_t prg_size = hdr.prg_banks * 16384;
    cart->prg_rom_.resize(prg_size);
    f.read(reinterpret_cast<char*>(cart->prg_rom_.data()), prg_size);

    // Read CHR-ROM (0 banks = CHR-RAM)
    size_t chr_size = hdr.chr_banks * 8192;
    bool   chr_ram  = (chr_size == 0);
    if (chr_ram) {
        cart->chr_rom_.resize(8192, 0); // allocate 8KB RAM
    } else {
        cart->chr_rom_.resize(chr_size);
        f.read(reinterpret_cast<char*>(cart->chr_rom_.data()), chr_size);
    }

    // PRG-RAM (battery-backed save)
    cart->battery_ = (hdr.flags6 & 0x02) != 0;
    cart->prg_ram_.resize(8192, 0);

    // Mirroring
    if (hdr.flags6 & 0x08) {
        cart->mirror_ = MirrorMode::FourScreen;
    } else if (hdr.flags6 & 0x01) {
        cart->mirror_ = MirrorMode::Vertical;
    } else {
        cart->mirror_ = MirrorMode::Horizontal;
    }

    // Create mapper
    switch (mapper_id) {
        case 0:
            cart->mapper_ = std::make_unique<Mapper000>(
                cart->prg_rom_, cart->chr_rom_, chr_ram);
            break;
        case 1:
            cart->mapper_ = std::make_unique<Mapper001>(
                cart->prg_rom_, cart->chr_rom_, cart->prg_ram_, chr_ram);
            break;
        case 2:
            cart->mapper_ = std::make_unique<Mapper002>(
                cart->prg_rom_, cart->chr_rom_, chr_ram);
            break;
        case 3:
            cart->mapper_ = std::make_unique<Mapper003>(
                cart->prg_rom_, cart->chr_rom_, chr_ram);
            break;
        case 4:
            cart->mapper_ = std::make_unique<Mapper004>(
                cart->prg_rom_, cart->chr_rom_, cart->prg_ram_, chr_ram);
            break;
        default:
            throw std::runtime_error("Unsupported mapper: " +
                                     std::to_string(mapper_id));
    }

    return cart;
}
