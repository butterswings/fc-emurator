// cpu_test.cpp
// Runs nestest.nes in "automation mode" (start PC = $C000) and compares
// CPU state against the nestest.log reference log.
//
// Build and run:
//   cmake --build build/debug
//   ./build/debug/tests/cpu_test path/to/nestest.nes path/to/nestest.log
//
#include "nes/bus.h"
#include "nes/cpu/cpu.h"
#include "nes/ppu/ppu.h"
#include "nes/apu/apu.h"
#include "nes/cartridge/cartridge.h"
#include "nes/controller.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

// Parse one nestest.log line and extract PC, A, X, Y, P, SP, CYC.
struct LogEntry {
    uint16_t pc = 0;
    uint8_t  a = 0, x = 0, y = 0, p = 0, sp = 0;
    uint64_t cyc = 0;
};

static bool parse_log_line(const std::string& line, LogEntry& e) {
    if (line.size() < 78) return false;
    try {
        e.pc  = (uint16_t)std::stoul(line.substr(0, 4),  nullptr, 16);
        e.a   = (uint8_t) std::stoul(line.substr(50, 2), nullptr, 16);
        e.x   = (uint8_t) std::stoul(line.substr(55, 2), nullptr, 16);
        e.y   = (uint8_t) std::stoul(line.substr(60, 2), nullptr, 16);
        e.p   = (uint8_t) std::stoul(line.substr(65, 2), nullptr, 16);
        e.sp  = (uint8_t) std::stoul(line.substr(71, 2), nullptr, 16);
        // CYC field starts around column 90
        size_t cyc_pos = line.find("CYC:");
        if (cyc_pos != std::string::npos) {
            e.cyc = std::stoull(line.substr(cyc_pos + 4));
        }
        return true;
    } catch (...) {
        return false;
    }
}

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::cerr << "Usage: cpu_test <nestest.nes> <nestest.log>\n";
        return 1;
    }

    // Create minimal system (no SDL)
    Bus        bus;
    CPU        cpu(bus);
    PPU        ppu(bus);
    APU        apu(bus);
    Controller ctrl1, ctrl2;

    bus.attach_cpu(&cpu);
    bus.attach_ppu(&ppu);
    bus.attach_apu(&apu);
    bus.attach_controllers(&ctrl1, &ctrl2);

    auto cart = Cartridge::load(argv[1]);
    bus.attach_cartridge(cart.get());

    cpu.reset();
    ppu.reset();
    // nestest automation: force PC to $C000
    cpu.pc = 0xC000;
    cpu.total_cycles = 7;

    std::ifstream log_file(argv[2]);
    if (!log_file) {
        std::cerr << "Cannot open log: " << argv[2] << "\n";
        return 1;
    }

    int    line_num   = 0;
    int    mismatches = 0;
    std::string line;

    while (std::getline(log_file, line)) {
        line_num++;
        LogEntry expected;
        if (!parse_log_line(line, expected)) continue;

        // Check state BEFORE executing the instruction
        bool ok = true;
        auto check = [&](const char* name, uint32_t got, uint32_t want) {
            if (got != want) {
                if (mismatches == 0) {
                    std::cerr << "MISMATCH at line " << line_num
                              << " (" << name << "): "
                              << "got=" << std::hex << got
                              << " want=" << want << "\n"
                              << "  Log: " << line << "\n";
                }
                ok = false;
            }
        };

        check("PC",  cpu.pc,                    expected.pc);
        check("A",   cpu.a,                    expected.a);
        check("X",   cpu.x,                    expected.x);
        check("Y",   cpu.y,                    expected.y);
        check("P",   cpu.get_p(),              expected.p);
        check("SP",  cpu.sp,                   expected.sp);
        check("CYC", (uint32_t)cpu.total_cycles, (uint32_t)expected.cyc);

        if (!ok) mismatches++;
        if (mismatches > 5) break;

        // Step one instruction
        uint32_t cyc = cpu.step();

        // Tick PPU 3× per CPU cycle
        for (uint32_t i = 0; i < cyc * 3; i++) {
            ppu.tick();
        }
    }

    if (mismatches == 0) {
        std::cout << "PASS: " << line_num << " instructions verified.\n";
        return 0;
    } else {
        std::cout << "FAIL: " << mismatches << " mismatches in "
                  << line_num << " lines.\n";
        return 1;
    }
}
