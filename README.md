# FC Emulator

A cycle-accurate NES/Famicom emulator written in C++17.

## Features

- **CPU** — Full MOS 6502 (2A03) with all 56 official opcodes, key unofficial opcodes (LAX, SAX, DCP, ISB, SLO, RLA, SRE, RRA), cycle-accurate timing, NMI / IRQ / BRK interrupt handling. Passes 100% of the nestest reference log (8991/8991 instructions).
- **PPU** — Loopy scroll registers (v/t/x/w), 16-bit background shift registers with correct attribute timing, sprite evaluation (8×8 and 8×16), OAM DMA, VBlank NMI, sprite-0 hit, sprite overflow. NTSC odd-frame dot skip (89341/89342 PPU clocks, avg 89341.5).
- **APU** — All 5 channels: Pulse ×2 (envelope, sweep, duty), Triangle (linear counter), Noise (LFSR), DMC (DMA sample playback). Cycle-accurate frame sequencer (4-step / 5-step). Non-linear mixing table. Box-filter averaging for alias-free downsampling. Hardware filter chain: HP(90 Hz) → LP(14 kHz) → HP(440 Hz). Outputs at 44100 Hz via SDL2 audio callback.
- **Mappers** — 0 NROM · 1 MMC1 · 2 UxROM · 3 CNROM · 4 MMC3 (scanline IRQ). Covers ~80% of the NES library.
- **HOME window** — Dear ImGui overlay (F2 to toggle) with ROM file picker (native OS dialog), Game Genie code entry, address freeze, RAM scanner, and one-click presets for popular games.
- **Cross-platform** — Windows / macOS / Linux via CMake + SDL2 (downloaded automatically by CPM).

## Release

### Windows

A ready-to-run 64-bit build is available in `release/windows/`. No installation or dependencies required:

1. Copy all files from `release/windows/` into the same folder.
2. Double-click `fc_emulator.exe`, or run from the command line:
   ```
   fc_emulator.exe "path\to\game.nes"
   ```
3. Alternatively, launch without arguments and use the HOME window (**F2**) to browse for a ROM.

| File | Description |
|------|-------------|
| `fc_emulator.exe` | Emulator executable |
| `keybindings.cfg` | Key binding / gamma config (edit with any text editor) |
| `libgcc_s_seh-1.dll` | MinGW runtime |
| `libstdc++-6.dll` | MinGW C++ runtime |
| `libwinpthread-1.dll` | MinGW thread library |

### macOS

No pre-built binary available yet — build from source (see [Building](#building) below).

### Linux

No pre-built binary available yet — build from source (see [Building](#building) below).

> **Note**: ROMs must be in iNES (`.nes`) format. If a downloaded file is a ZIP archive, extract the `.nes` file inside first.

## Building

Requirements: CMake 3.20+, Ninja, C++17 compiler (GCC / Clang / MSVC), internet access on first build (CPM downloads SDL2, Dear ImGui, and nativefiledialog-extended automatically).

```bash
# Configure — downloads and builds SDL2 via CPM on first run (~250 MB per build directory)
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release

# Build
cmake --build build/release

# Run (ROM path is optional — use the HOME window to load one at runtime)
./build/release/fc_emulator
./build/release/fc_emulator "nes/super mario.nes"
```

A debug build (with the CPU accuracy test) can be configured separately:

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
```

To build with MinGW-w64 GCC instead of Ninja, use the `mingw-release` preset (MinGW Makefiles generator, `mingw32-make`; ccache auto-detection for SDL is turned off so the build does not depend on a writable global ccache directory):

```bash
cmake --preset mingw-release
cmake --build --preset mingw-release
# → build/mingw-release/fc_emulator.exe
```

The MinGW executable needs `libgcc_s_seh-1.dll`, `libstdc++-6.dll` and `libwinpthread-1.dll` next to it; copies live in `release/windows/`.

> **Note**: ROMs must be in iNES (`.nes`) format. If a ROM file is actually a ZIP archive
> (common with older downloads), extract it first — the real `.nes` file is inside.

## Controls

Default key bindings for Player 1. All bindings are fully remappable via `keybindings.cfg` (see Configuration).

| Key         | NES Button |
|-------------|------------|
| Z           | A          |
| X           | B          |
| Enter       | Start      |
| Right Shift | Select     |
| Arrow Keys  | D-Pad      |
| F1          | Reset NES  |
| F2          | Toggle HOME window |
| Escape      | Quit       |

## Configuration

On first launch, `keybindings.cfg` is created next to the executable (`build/release/keybindings.cfg`). Edit it with any text editor and restart the emulator.

```ini
[display]
# Gamma > 1.0 darkens mid-tones to compensate for CRT → LCD brightness difference.
# 1.0 = no correction (default)   1.8 = noticeable darkening   2.2 = strong
gamma = 1.0

[player1]
a      = Z
b      = X
start  = Return
select = Right Shift
up     = Up
down   = Down
left   = Left
right  = Right

[player2]
a      = Keypad 1
# ... etc.
```

Key names follow SDL conventions: `A`–`Z`, `Return`, `Space`, `Left Shift`, `Left Ctrl`,
`Left Alt`, `Up`, `Down`, `Left`, `Right`, `Keypad 0`–`Keypad 9`, `F1`–`F12`, etc.
Full list: <https://wiki.libsdl.org/SDL_GetKeyFromName>

## HOME Window

A second SDL window (toggle with **F2**) provides in-game tooling via Dear ImGui:

| Feature | Description |
|---------|-------------|
| **ROM Selector** | Click **Browse…** to open a native OS file picker (`.nes` filter), or paste a path manually and click **Load**. ROM hot-swaps without restarting. |
| **Game Genie** | Enter 6- or 8-character codes (alphabet `APZLGITYEOXUKSVN`). Codes are decoded and intercept CPU reads at the target address. Toggle or remove individual codes. |
| **Address Freeze** | Pin any CPU RAM address to a fixed value. Frozen values are written back every frame. Inline editing of both address and value directly in the table. |
| **Presets** | One-click freeze sets for Super Mario Bros (USA) and Contra (USA) — lives, fire form, weapon type, etc. Hover for address details. |
| **RAM Scanner** | Search `$0000–$07FF` (internal RAM) and `$6000–$7FFF` (WRAM) by value. Refine by equal-to or decreased. Click **Freeze** on any candidate to pin it immediately. |

## Architecture

The codebase is split into a platform-agnostic NES core (`nes_core` static library) and an
SDL2 frontend. The core has no dependency on SDL2 and can be tested headlessly.

```
fc-emurator/
├── CMakeLists.txt              Root build — defines nes_core + fc_emulator targets
├── CMakePresets.json           debug / release presets (Ninja)
├── cmake/
│   └── get_cpm.cmake           Downloads CPM.cmake; sets shared source cache
├── nes/                        ROM files
│   ├── mario-us.NES
│   ├── contra-us.nes
│   └── tank.nes
├── src/
│   ├── main.cpp                Entry point — argument check, SDLApp init + run
│   ├── nes/                    ── NES core (platform-agnostic) ──────────────────
│   │   ├── nes.h / nes.cpp     Top-level NES class; drives CPU / PPU / APU per frame
│   │   ├── bus.h / bus.cpp     Memory map: RAM, PPU regs, APU, OAM DMA, mapper
│   │   ├── controller.h/.cpp   Joypad strobe / shift-register
│   │   ├── cpu/
│   │   │   ├── cpu.h / cpu.cpp 256-opcode dispatch, addressing modes, interrupts
│   │   │   └── cpu_ops.cpp     All instruction implementations (official + unofficial)
│   │   ├── ppu/
│   │   │   ├── ppu.h / ppu.cpp Loopy scroll, bg/sprite pipeline, VBlank, OAM DMA
│   │   │   └── palette.h       64-entry NTSC palette (classic 2C02 reference)
│   │   ├── apu/
│   │   │   ├── apu.h / apu.cpp Frame counter sequencer, mixing, sample output
│   │   │   ├── pulse.h/.cpp    Pulse channel (envelope, sweep, duty cycle)
│   │   │   ├── triangle.h/.cpp Triangle channel (linear counter)
│   │   │   ├── noise.h/.cpp    Noise channel (LFSR)
│   │   │   └── dmc.h/.cpp      DMC sample channel (DMA callback)
│   │   └── cartridge/
│   │       ├── cartridge.h/.cpp iNES header parser, PRG/CHR/RAM loader, mapper factory
│   │       ├── mapper.h        Abstract base: cpu_read/write, ppu_read/write, irq
│   │       ├── mapper000.h/.cpp NROM (32 KB PRG, fixed CHR)
│   │       ├── mapper001.h/.cpp MMC1 (serial shift, PRG/CHR banking, mirroring)
│   │       ├── mapper002.h/.cpp UxROM (switchable PRG low bank)
│   │       ├── mapper003.h/.cpp CNROM (switchable CHR bank)
│   │       └── mapper004.h/.cpp MMC3 (8-bank PRG/CHR, scanline IRQ counter)
│   └── platform/               ── SDL2 frontend ─────────────────────────────────
│       ├── sdl_app.h/.cpp      Window, event loop, keybinding config, frame pacing
│       ├── sdl_renderer.h/.cpp Framebuffer → SDL_Texture; per-frame gamma LUT
│       ├── sdl_audio.h/.cpp    Ring-buffer audio; SDL2 callback; latency cap
│       ├── home_window.h/.cpp  Dear ImGui HOME window (ROM picker, cheats, scanner)
│       └── game_genie.h        Inline 6/8-char Game Genie decoder (pure header)
└── tests/
    ├── CMakeLists.txt
    └── cpu_test.cpp            nestest.nes runner — compares against reference log
```

### Clock model

| Component | Rate |
|-----------|------|
| CPU       | 1× (master clock unit) |
| PPU       | 3× per CPU cycle — 341 dots × 262 scanlines = 89 342 PPU clocks/frame (even) / 89 341 (odd, rendering on) |
| APU       | 1× per CPU cycle |
| Target    | 60.099 Hz (NTSC) |

OAM DMA stalls the CPU for 513 cycles; the PPU and APU continue ticking during the stall.

## Testing CPU Accuracy

`nestest.nes` and `nestest.log` are included in the project root. Build the debug target and run:

```bash
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
./build/debug/tests/cpu_test nestest.nes nestest.log
# Expected: PASS: 8991 instructions verified.
```

The test verifies PC, A, X, Y, P, SP, and cycle count after every instruction against the Nintendulator reference log.

## License

MIT
