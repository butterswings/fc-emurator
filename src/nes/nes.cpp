#include "nes.h"
#include "bus.h"
#include "controller.h"
#include "nes/cpu/cpu.h"
#include "nes/ppu/ppu.h"
#include "nes/apu/apu.h"
#include "nes/cartridge/cartridge.h"

#include <vector>

NES::NES()
    : bus_ (std::make_unique<Bus>())
    , cpu_ (std::make_unique<CPU>(*bus_))
    , ppu_ (std::make_unique<PPU>(*bus_))
    , apu_ (std::make_unique<APU>(*bus_))
    , ctrl1_(std::make_unique<Controller>())
    , ctrl2_(std::make_unique<Controller>())
{
    bus_->attach_cpu (cpu_.get());
    bus_->attach_ppu (ppu_.get());
    bus_->attach_apu (apu_.get());
    bus_->attach_controllers(ctrl1_.get(), ctrl2_.get());
}

NES::~NES() = default;

void NES::insert_cartridge(std::unique_ptr<Cartridge> cart) {
    cart_ = std::move(cart);
    bus_->attach_cartridge(cart_.get());

    // Sync mirroring mode from cartridge to PPU
    using PM = PPU::MirrorMode;
    static const PM mirror_map[] = {
        PM::Horizontal, PM::Vertical, PM::FourScreen, PM::SingleLow, PM::SingleHigh
    };
    int mirror_idx = (int)cart_->mirror_mode();
    constexpr int kMirrorMapSize = (int)(sizeof(mirror_map) / sizeof(mirror_map[0]));
    if (mirror_idx >= 0 && mirror_idx < kMirrorMapSize)
        ppu_->set_mirror_mode(mirror_map[mirror_idx]);

    reset();
}

void NES::reset() {
    cpu_->reset();
    ppu_->reset();
    apu_->reset();
}

void NES::step_frame() {
    frame_ready_ = false;

    while (!frame_ready_) {
        uint32_t cycles;

        // OAM DMA stalls the CPU for 513 cycles, but PPU/APU keep running.
        if (bus_->dma_stall > 0) {
            bus_->dma_stall--;
            cycles = 1;
        } else {
            cycles = cpu_->step();

            // Check for mapper IRQ (level-triggered: stays asserted until game
            // acknowledges via mapper register write, e.g. MMC3 $E000 write).
            if (cart_ && cart_->mapper() && cart_->mapper()->irq_pending()) {
                cpu_->irq();
            }

            // APU IRQ
            if (apu_->irq_pending()) {
                cpu_->irq();
            }
        }

        // PPU runs 3 ticks per CPU cycle regardless of DMA stall.
        // Stop as soon as the frame is complete so we don't render pixels
        // of the next frame into the framebuffer before it is presented.
        for (uint32_t i = 0; i < cycles * 3; i++) {
            bool frame_done = ppu_->tick();
            // Check NMI before breaking so it isn't lost when frame_done
            // and nmi_triggered both occur on the same tick.
            if (ppu_->nmi_triggered) {
                ppu_->nmi_triggered = false;
                cpu_->nmi();
            }
            if (frame_done) {
                frame_ready_ = true;
                break;
            }
        }

        // APU runs 1 tick per CPU cycle
        for (uint32_t i = 0; i < cycles; i++) {
            apu_->tick();
        }
    }

    // Address-freeze: write back pinned values after every frame
    for (auto& [addr, val] : freezes_)
        bus_->cpu_write(addr, val);
}

const uint32_t* NES::framebuffer() const {
    return ppu_->framebuffer().data();
}

std::vector<float> NES::drain_audio() {
    return apu_->drain_samples();
}

void NES::set_controller(int port, uint8_t buttons) {
    if (port == 0) ctrl1_->set_buttons(buttons);
    else            ctrl2_->set_buttons(buttons);
}

bool NES::apu_irq() const {
    return apu_->irq_pending();
}

uint8_t NES::cpu_read(uint16_t addr) {
    return bus_->cpu_read(addr);
}

void NES::cpu_write(uint16_t addr, uint8_t value) {
    bus_->cpu_write(addr, value);
}

void NES::set_cheats(std::vector<CheatEntry> cheats) {
    bus_->set_cheats(std::move(cheats));
}

void NES::set_freezes(std::vector<std::pair<uint16_t, uint8_t>> freezes) {
    freezes_ = std::move(freezes);
}
