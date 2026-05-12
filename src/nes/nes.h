#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "nes/bus.h"

class CPU;
class PPU;
class APU;
class Cartridge;
class Controller;

// Top-level NES system.  Owns all sub-components and drives the main loop.
//
// Usage:
//   NES nes;
//   nes.insert_cartridge(Cartridge::load("game.nes"));
//   nes.reset();
//   while (running) {
//       nes.step_frame();
//       display(nes.framebuffer());
//   }
//
class NES {
public:
    NES();
    ~NES();

    // Load a cartridge and reset the system.
    void insert_cartridge(std::unique_ptr<Cartridge> cart);

    // Hard reset (power cycle).
    void reset();

    // Emulate until one full video frame has been produced (~29780 CPU cycles).
    void step_frame();

    // Returns a pointer to the 256×240 ARGB frame buffer.
    const uint32_t* framebuffer() const;

    // Drain APU audio samples produced since last call.
    std::vector<float> drain_audio();

    // Controller input: buttons is a bitmask of Button:: constants.
    void set_controller(int port, uint8_t buttons);

    // True when an APU/DMC IRQ is asserted
    bool apu_irq() const;

    // True when a cartridge has been inserted.
    bool has_cartridge() const { return cart_ != nullptr; }

    // Raw CPU bus access (for cheat tools and memory inspection).
    uint8_t cpu_read(uint16_t addr);
    void    cpu_write(uint16_t addr, uint8_t value);

    // Replace the active Game Genie / cheat intercept list.
    void set_cheats(std::vector<CheatEntry> cheats);

    // Address-freeze list: after every step_frame() these bytes are written back.
    void set_freezes(std::vector<std::pair<uint16_t, uint8_t>> freezes);

private:
    std::unique_ptr<Bus>        bus_;
    std::unique_ptr<CPU>        cpu_;
    std::unique_ptr<PPU>        ppu_;
    std::unique_ptr<APU>        apu_;
    std::unique_ptr<Controller> ctrl1_;
    std::unique_ptr<Controller> ctrl2_;
    std::unique_ptr<Cartridge>  cart_;

    bool frame_ready_ = false;
    std::vector<std::pair<uint16_t, uint8_t>> freezes_;
};
