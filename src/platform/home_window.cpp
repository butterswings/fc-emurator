#include "home_window.h"
#include "game_genie.h"
#include "nes/nes.h"
#include "nes/bus.h"

#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_sdlrenderer2.h>
#include <nfd.h>

#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <cctype>

HomeWindow::HomeWindow() {}

HomeWindow::~HomeWindow() {
    shutdown();
}

bool HomeWindow::init() {
    window_ = SDL_CreateWindow(
        "FC Emulator — Home",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        500, 720,
        SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE
    );
    if (!window_) return false;

    renderer_ = SDL_CreateRenderer(window_, -1,
        SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    imgui_initialized_ = true;
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr; // don't write imgui.ini

    ImGui::StyleColorsDark();

    ImGui_ImplSDL2_InitForSDLRenderer(window_, renderer_);
    ImGui_ImplSDLRenderer2_Init(renderer_);

    visible_ = true;

    if (NFD_Init() == NFD_OKAY) nfd_initialized_ = true;

    return true;
}

void HomeWindow::shutdown() {
    if (nfd_initialized_) {
        NFD_Quit();
        nfd_initialized_ = false;
    }
    if (imgui_initialized_) {
        ImGui_ImplSDLRenderer2_Shutdown();
        ImGui_ImplSDL2_Shutdown();
        ImGui::DestroyContext();
        imgui_initialized_ = false;
    }
    if (renderer_) {
        SDL_DestroyRenderer(renderer_);
        renderer_ = nullptr;
    }
    if (window_) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
}

void HomeWindow::handle_event(const SDL_Event& e) {
    ImGui_ImplSDL2_ProcessEvent(&e);

    if (e.type == SDL_WINDOWEVENT &&
        e.window.windowID == SDL_GetWindowID(window_)) {
        if (e.window.event == SDL_WINDOWEVENT_CLOSE) {
            SDL_HideWindow(window_);
            visible_ = false;
        }
    }
}

void HomeWindow::toggle() {
    if (!window_) return;
    if (visible_) {
        SDL_HideWindow(window_);
        visible_ = false;
    } else {
        SDL_ShowWindow(window_);
        SDL_RaiseWindow(window_);
        visible_ = true;
    }
}

uint32_t HomeWindow::window_id() const {
    return window_ ? SDL_GetWindowID(window_) : 0;
}

std::string HomeWindow::take_pending_rom() {
    return std::move(pending_rom_);
}

void HomeWindow::clear_game_state() {
    gg_entries_.clear();
    gg_input_buf_[0] = '\0';
    gg_status_.clear();
    freeze_entries_.clear();
    freeze_addr_buf_[0] = '\0';
    freeze_val_buf_[0]  = '\0';
    freeze_status_.clear();
    scan_results_.clear();
    scan_has_run_ = false;
    scan_value_buf_[0] = '\0';
}

// ── Private helpers ────────────────────────────────────────────────────────

void HomeWindow::push_cheats(NES* nes) {
    if (!nes) return;
    std::vector<CheatEntry> entries;
    for (auto& g : gg_entries_) {
        if (g.active)
            entries.push_back({g.address, g.value, g.compare});
    }
    nes->set_cheats(std::move(entries));
}

void HomeWindow::push_freezes(NES* nes) {
    if (!nes) return;
    std::vector<std::pair<uint16_t, uint8_t>> entries;
    for (auto& f : freeze_entries_) {
        if (f.active)
            entries.push_back({f.addr, f.val});
    }
    nes->set_freezes(std::move(entries));
}

// ── Render ─────────────────────────────────────────────────────────────────

void HomeWindow::render(NES* nes, const std::string& current_rom) {
    if (!visible_ || !window_ || !renderer_) return;

    ImGui_ImplSDLRenderer2_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    // Full-screen window (no title bar, no resize handle — ImGui fills the SDL window)
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##home", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoSavedSettings);

    // ── Header ──────────────────────────────────────────────────────────
    ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, 1.0f), "FC Emulator — Home");
    ImGui::Separator();

    // ── ROM Selector ────────────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::Text("Now playing: %s",
        current_rom.empty() ? "(none)" : current_rom.c_str());
    ImGui::Spacing();

    float browse_w = 80.0f;
    float load_w   = 55.0f;
    float spacing  = ImGui::GetStyle().ItemSpacing.x;
    ImGui::SetNextItemWidth(
        ImGui::GetContentRegionAvail().x - browse_w - load_w - spacing * 2.0f);
    ImGui::InputText("##rompath", rom_path_buf_, sizeof(rom_path_buf_));
    ImGui::SameLine();
    if (!nfd_initialized_) ImGui::BeginDisabled();
    bool browse_clicked = ImGui::Button("Browse...", ImVec2(browse_w, 0));
    if (!nfd_initialized_) {
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("File dialog unavailable (NFD init failed)");
    }
    if (browse_clicked && nfd_initialized_) {
        nfdfilteritem_t filter[1] = {{"NES ROM", "nes,NES"}};
        nfdu8char_t* out_path = nullptr;
        if (NFD_OpenDialog(&out_path, filter, 1, nullptr) == NFD_OKAY) {
            std::strncpy(rom_path_buf_, out_path, sizeof(rom_path_buf_) - 1);
            rom_path_buf_[sizeof(rom_path_buf_) - 1] = '\0';
            pending_rom_ = rom_path_buf_;
            NFD_FreePath(out_path);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Load", ImVec2(load_w, 0)) && rom_path_buf_[0] != '\0') {
        pending_rom_ = rom_path_buf_;
    }
    ImGui::TextDisabled("Browse or paste a .nes ROM path above.");

    ImGui::Separator();

    // ── Game Genie ──────────────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.4f, 1.0f), "Game Genie Codes");
    ImGui::Spacing();

    // Input row
    ImGui::SetNextItemWidth(120.0f);
    ImGui::InputText("##gginput", gg_input_buf_, sizeof(gg_input_buf_),
        ImGuiInputTextFlags_CallbackCharFilter,
        [](ImGuiInputTextCallbackData* d) -> int {
            d->EventChar = (ImWchar)std::toupper((unsigned char)d->EventChar);
            return 0;
        });
    ImGui::SameLine();
    bool gg_add_clicked = ImGui::Button("Add##gg");
    if (!gg_status_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", gg_status_.c_str());
    }

    if (gg_add_clicked) {
        gg_status_.clear();
        auto result = decode_game_genie(gg_input_buf_);
        if (!result) {
            gg_status_ = "Invalid code (6 or 8 chars: A P Z L G I T Y E O X U K S V N)";
        } else {
            // Update in-place if the same code was already added
            auto it = std::find_if(gg_entries_.begin(), gg_entries_.end(),
                [&](const GGEntry& e){ return std::strncmp(e.code, gg_input_buf_, sizeof(e.code)) == 0; });
            if (it != gg_entries_.end()) {
                it->address = result->address;
                it->value   = result->value;
                it->compare = result->compare;
                it->active  = true;
            } else {
                GGEntry entry{};
                std::strncpy(entry.code, gg_input_buf_, sizeof(entry.code) - 1);
                entry.address = result->address;
                entry.value   = result->value;
                entry.compare = result->compare;
                entry.active  = true;
                gg_entries_.push_back(entry);
            }
            gg_input_buf_[0] = '\0';
            push_cheats(nes);
        }
    }

    // GG table
    if (!gg_entries_.empty()) {
        ImGui::Spacing();
        if (ImGui::BeginTable("##ggtable", 5,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Code",    ImGuiTableColumnFlags_WidthFixed, 80.0f);
            ImGui::TableSetupColumn("Addr",    ImGuiTableColumnFlags_WidthFixed, 60.0f);
            ImGui::TableSetupColumn("Value",   ImGuiTableColumnFlags_WidthFixed, 50.0f);
            ImGui::TableSetupColumn("Compare", ImGuiTableColumnFlags_WidthFixed, 65.0f);
            ImGui::TableSetupColumn("##del",   ImGuiTableColumnFlags_WidthFixed, 30.0f);
            ImGui::TableHeadersRow();

            int to_delete = -1;
            bool cheat_changed = false;
            for (int i = 0; i < (int)gg_entries_.size(); i++) {
                auto& g = gg_entries_[i];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushID(i);
                bool prev = g.active;
                ImGui::Checkbox(g.code, &g.active);
                if (g.active != prev) cheat_changed = true;
                ImGui::TableSetColumnIndex(1);
                ImGui::Text("$%04X", g.address);
                ImGui::TableSetColumnIndex(2);
                ImGui::Text("$%02X", g.value);
                ImGui::TableSetColumnIndex(3);
                if (g.compare < 0) ImGui::TextDisabled("—");
                else ImGui::Text("$%02X", (uint8_t)g.compare);
                ImGui::TableSetColumnIndex(4);
                if (ImGui::SmallButton("X")) { to_delete = i; cheat_changed = true; }
                ImGui::PopID();
            }
            ImGui::EndTable();

            if (to_delete >= 0)
                gg_entries_.erase(gg_entries_.begin() + to_delete);
            if (cheat_changed)
                push_cheats(nes);
        }
    }

    ImGui::Separator();

    // ── Address Freeze ──────────────────────────────────────────────────
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(0.4f, 0.7f, 1.0f, 1.0f), "Address Freeze");
    ImGui::TextDisabled("Freezes a RAM address at a fixed value every frame.");
    ImGui::Spacing();

    ImGui::Text("Addr (hex):");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(60.0f);
    ImGui::InputText("##faddr", freeze_addr_buf_, sizeof(freeze_addr_buf_));
    ImGui::SameLine();
    ImGui::Text("Value (hex):");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(40.0f);
    ImGui::InputText("##fval", freeze_val_buf_, sizeof(freeze_val_buf_));
    ImGui::SameLine();
    bool freeze_add = ImGui::Button("Add##freeze");
    if (!freeze_status_.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", freeze_status_.c_str());
    }

    // Helper: parse hex with optional leading '$'
    auto parse_hex = [](const char* buf, long lo, long hi, bool* ok) -> long {
        const char* s = (*buf == '$') ? buf + 1 : buf;
        char* end = nullptr;
        long v = std::strtol(s, &end, 16);
        if (ok) *ok = (end != s && *end == '\0' && v >= lo && v <= hi);
        return v;
    };

    if (freeze_add) {
        freeze_status_.clear();
        bool addr_ok = false, val_ok = false;
        long addr = parse_hex(freeze_addr_buf_, 0, 0xFFFF, &addr_ok);
        long val  = parse_hex(freeze_val_buf_,  0, 0xFF,   &val_ok);
        if (!addr_ok || !val_ok) {
            freeze_status_ = "Invalid address or value (hex, e.g. 075A / 09)";
        }
        if (addr_ok && val_ok) {
            // If address already exists, update value in place
            bool found = false;
            for (auto& fe : freeze_entries_) {
                if (fe.addr == (uint16_t)addr) {
                    fe.val    = (uint8_t)val;
                    fe.active = true;
                    std::snprintf(fe.val_buf, sizeof(fe.val_buf), "%02X", fe.val);
                    found = true;
                    break;
                }
            }
            if (!found) {
                FreezeEntry fe{};
                fe.addr   = (uint16_t)addr;
                fe.val    = (uint8_t)val;
                fe.active = true;
                std::snprintf(fe.addr_buf, sizeof(fe.addr_buf), "%04X", fe.addr);
                std::snprintf(fe.val_buf,  sizeof(fe.val_buf),  "%02X", fe.val);
                freeze_entries_.push_back(fe);
            }
            freeze_addr_buf_[0] = '\0';
            freeze_val_buf_[0]  = '\0';
            push_freezes(nes);
        }
    }

    if (!freeze_entries_.empty()) {
        ImGui::Spacing();
        if (ImGui::BeginTable("##fztable", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY,
            ImVec2(0, 140.0f))) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Active", ImGuiTableColumnFlags_WidthFixed, 55.0f);
            ImGui::TableSetupColumn("Addr",   ImGuiTableColumnFlags_WidthFixed, 70.0f);
            ImGui::TableSetupColumn("Value",  ImGuiTableColumnFlags_WidthFixed, 55.0f);
            ImGui::TableSetupColumn("##del",  ImGuiTableColumnFlags_WidthFixed, 30.0f);
            ImGui::TableHeadersRow();

            int to_delete = -1;
            bool freeze_changed = false;
            for (int i = 0; i < (int)freeze_entries_.size(); i++) {
                auto& f = freeze_entries_[i];
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::PushID(&f); // use pointer as ID — unique regardless of list size
                bool prev = f.active;
                ImGui::Checkbox("##active", &f.active);
                if (f.active != prev) freeze_changed = true;
                ImGui::TableSetColumnIndex(1);
                ImGui::SetNextItemWidth(65.0f);
                // Use only IsItemDeactivatedAfterEdit to avoid double-trigger
                // (EnterReturnsTrue + deactivate both fire on Enter press)
                ImGui::InputText("##fe_addr", f.addr_buf, sizeof(f.addr_buf),
                                 ImGuiInputTextFlags_CharsHexadecimal);
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    char* end = nullptr;
                    long a = std::strtol(f.addr_buf, &end, 16);
                    bool valid = (end != f.addr_buf && *end == '\0' && a >= 0 && a <= 0xFFFF);
                    // reject if another entry already uses this address
                    if (valid && (uint16_t)a != f.addr) {
                        for (const auto& other : freeze_entries_) {
                            if (&other != &f && other.addr == (uint16_t)a) {
                                valid = false;
                                break;
                            }
                        }
                    }
                    if (valid) {
                        f.addr = (uint16_t)a;
                    }
                    // always normalise display (revert on invalid/duplicate)
                    std::snprintf(f.addr_buf, sizeof(f.addr_buf), "%04X", f.addr);
                    freeze_changed = true;
                }
                ImGui::TableSetColumnIndex(2);
                ImGui::SetNextItemWidth(50.0f);
                ImGui::InputText("##fe_val", f.val_buf, sizeof(f.val_buf),
                                 ImGuiInputTextFlags_CharsHexadecimal);
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                    char* end = nullptr;
                    long v = std::strtol(f.val_buf, &end, 16);
                    if (end != f.val_buf && *end == '\0' && v >= 0 && v <= 255) {
                        f.val = (uint8_t)v;
                        std::snprintf(f.val_buf, sizeof(f.val_buf), "%02X", f.val);
                    } else {
                        std::snprintf(f.val_buf, sizeof(f.val_buf), "%02X", f.val);
                    }
                    freeze_changed = true;
                }
                ImGui::TableSetColumnIndex(3);
                if (ImGui::SmallButton("X")) { to_delete = i; freeze_changed = true; }
                ImGui::PopID();
            }
            ImGui::EndTable();

            if (to_delete >= 0)
                freeze_entries_.erase(freeze_entries_.begin() + to_delete);
            if (freeze_changed)
                push_freezes(nes);
        }
    }

    ImGui::Separator();

    // ── Presets ──────────────────────────────────────────────────────────
    render_presets(nes);

    ImGui::Separator();

    // ── RAM Scanner ──────────────────────────────────────────────────────
    render_scanner(nes);

    ImGui::Separator();

    // ── Controls ────────────────────────────────────────────────────────
    ImGui::Spacing();
    if (ImGui::Button("Reset NES") && nes)
        nes->reset();
    ImGui::SameLine();
    ImGui::TextDisabled("  F1 = Reset  |  F2 = Toggle this window  |  Esc = Quit");

    ImGui::End();

    // Render
    ImGui::Render();
    SDL_SetRenderDrawColor(renderer_, 30, 30, 30, 255);
    SDL_RenderClear(renderer_);
    ImGui_ImplSDLRenderer2_RenderDrawData(ImGui::GetDrawData(), renderer_);
    SDL_RenderPresent(renderer_);
}

// ── Presets ────────────────────────────────────────────────────────────────

namespace {
struct PresetAddr { uint16_t addr; uint8_t val; const char* label; };
struct Preset     { const char* name; const PresetAddr* addrs; int count; };

static const PresetAddr kMario[] = {
    { 0x075A, 0x09, "1P Lives"      },
    { 0x0756, 0x02, "1P Fire Mario" },
    { 0x075B, 0x09, "2P Lives"      },
    { 0x0757, 0x02, "2P Fire Mario" },
};
static const PresetAddr kContra[] = {
    { 0x0032, 0x09, "1P Lives"   },
    { 0x00AA, 0x03, "1P Weapon S"},
    { 0x0033, 0x09, "2P Lives"   },
    { 0x00AB, 0x03, "2P Weapon S"},
};
static const Preset kPresets[] = {
    { "Super Mario Bros (USA)", kMario,  4 },
    { "Contra (USA)",           kContra, 4 },
};
} // namespace

void HomeWindow::render_presets(NES* nes) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(1.0f, 0.5f, 1.0f, 1.0f), "Presets");
    ImGui::TextDisabled("One-click cheat freeze sets for known games.");
    ImGui::Spacing();

    bool freeze_changed = false;
    for (const auto& preset : kPresets) {
        if (ImGui::Button(preset.name)) {
            for (int i = 0; i < preset.count; ++i) {
                const auto& pa = preset.addrs[i];
                // avoid duplicate address
                bool found = false;
                for (auto& fe : freeze_entries_) {
                    if (fe.addr == pa.addr) {
                        fe.val    = pa.val;
                        fe.active = true;
                        std::snprintf(fe.val_buf, sizeof(fe.val_buf), "%02X", fe.val);
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    FreezeEntry fe{};
                    fe.addr   = pa.addr;
                    fe.val    = pa.val;
                    fe.active = true;
                    std::snprintf(fe.addr_buf, sizeof(fe.addr_buf), "%04X", fe.addr);
                    std::snprintf(fe.val_buf,  sizeof(fe.val_buf),  "%02X", fe.val);
                    freeze_entries_.push_back(fe);
                }
            }
            freeze_changed = true;
        }
        // Show addresses inline as tooltip / hint
        if (ImGui::IsItemHovered()) {
            ImGui::BeginTooltip();
            for (int i = 0; i < preset.count; ++i)
                ImGui::Text("%s  $%04X = $%02X", preset.addrs[i].label,
                            preset.addrs[i].addr, preset.addrs[i].val);
            ImGui::EndTooltip();
        }
        ImGui::SameLine();
    }
    ImGui::NewLine();

    if (freeze_changed)
        push_freezes(nes);
}

// ── RAM Scanner ────────────────────────────────────────────────────────────

void HomeWindow::render_scanner(NES* nes) {
    ImGui::Spacing();
    ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "RAM Scanner");
    ImGui::TextDisabled("Find unknown cheat addresses. Enter current value, search, then die/take hit and refine.");
    ImGui::Spacing();

    // Value input
    ImGui::SetNextItemWidth(70.0f);
    ImGui::InputText("##scanval", scan_value_buf_, sizeof(scan_value_buf_));
    ImGui::SameLine();

    // Parse value (decimal, or hex with $ prefix)
    auto parse_val = [&](bool* ok) -> uint8_t {
        char* end = nullptr;
        const char* s = scan_value_buf_;
        const char* start = (*s == '$') ? s + 1 : s;
        int base = (*s == '$') ? 16 : 10;
        long v = std::strtol(start, &end, base);
        if (ok) *ok = (end != start && *end == '\0' && v >= 0 && v <= 255);
        return (uint8_t)v;
    };

    bool val_ok = false;
    uint8_t target = parse_val(&val_ok);

    // ── Buttons ──
    bool do_search  = ImGui::Button("Search");        // first search or reset+search
    ImGui::SameLine();
    bool do_refine  = ImGui::Button("Refine =Value"); // keep only == target
    ImGui::SameLine();
    bool do_decr    = ImGui::Button("Decreased");     // keep only current < snapshot
    ImGui::SameLine();
    bool do_reset   = ImGui::Button("Reset##scan");

    if (!nes || !nes->has_cartridge()) {
        ImGui::TextDisabled("(no ROM loaded)");
        return;
    }

    // ── Actions ──
    if (do_reset) {
        scan_results_.clear();
        scan_has_run_ = false;
    }

    if (do_search && val_ok) {
        scan_results_.clear();
        // Internal RAM $0000-$07FF + WRAM $6000-$7FFF
        auto scan_range = [&](uint16_t lo, uint16_t hi) {
            for (uint16_t a = lo; a <= hi; ++a) {
                uint8_t v = nes->cpu_read(a);
                if (v == target)
                    scan_results_.push_back({a, v});
            }
        };
        scan_range(0x0000, 0x07FF);
        scan_range(0x6000, 0x7FFF);
        scan_has_run_ = true;
    }

    if (do_refine && val_ok && scan_has_run_) {
        scan_results_.erase(
            std::remove_if(scan_results_.begin(), scan_results_.end(),
                [&](const ScanResult& r) {
                    return nes->cpu_read(r.addr) != target;
                }),
            scan_results_.end());
        // Update snapshots
        for (auto& r : scan_results_)
            r.snapshot_val = nes->cpu_read(r.addr);
    }

    if (do_decr && scan_has_run_) {
        scan_results_.erase(
            std::remove_if(scan_results_.begin(), scan_results_.end(),
                [&](const ScanResult& r) {
                    return nes->cpu_read(r.addr) >= r.snapshot_val;
                }),
            scan_results_.end());
        for (auto& r : scan_results_)
            r.snapshot_val = nes->cpu_read(r.addr);
    }

    // ── Status ──
    if (!scan_has_run_) {
        ImGui::TextDisabled("No scan yet. Enter a value and press Search.");
        return;
    }

    ImGui::Text("Candidates: %d", (int)scan_results_.size());
    if (scan_results_.empty()) {
        ImGui::TextColored(ImVec4(1,0.4f,0.4f,1), "No matches. Reset and try again.");
        return;
    }

    // ── Results table (cap at 256 rows) ──
    constexpr int MAX_ROWS = 256;
    int show = (int)std::min((int)scan_results_.size(), MAX_ROWS);
    if ((int)scan_results_.size() > MAX_ROWS)
        ImGui::TextDisabled("Showing first %d of %d — keep refining.", MAX_ROWS, (int)scan_results_.size());

    if (ImGui::BeginTable("##scantable", 4,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg |
        ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY,
        ImVec2(0, 140.0f))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Addr",     ImGuiTableColumnFlags_WidthFixed, 55.0f);
        ImGui::TableSetupColumn("Snapshot", ImGuiTableColumnFlags_WidthFixed, 68.0f);
        ImGui::TableSetupColumn("Current",  ImGuiTableColumnFlags_WidthFixed, 60.0f);
        ImGui::TableSetupColumn("##freeze", ImGuiTableColumnFlags_WidthFixed, 55.0f);
        ImGui::TableHeadersRow();

        for (int i = 0; i < show; i++) {
            auto& r = scan_results_[i];
            uint8_t cur = nes->cpu_read(r.addr);

            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::Text("$%04X", r.addr);
            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%d ($%02X)", r.snapshot_val, r.snapshot_val);
            ImGui::TableSetColumnIndex(2);
            if (cur != r.snapshot_val)
                ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "%d ($%02X)", cur, cur);
            else
                ImGui::Text("%d ($%02X)", cur, cur);
            ImGui::TableSetColumnIndex(3);
            ImGui::PushID(&r);
            if (ImGui::SmallButton("Freeze")) {
                bool found = false;
                for (auto& fe : freeze_entries_) {
                    if (fe.addr == r.addr) {
                        fe.val    = cur;
                        fe.active = true;
                        std::snprintf(fe.val_buf, sizeof(fe.val_buf), "%02X", cur);
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    FreezeEntry fe{};
                    fe.addr   = r.addr;
                    fe.val    = cur;
                    fe.active = true;
                    std::snprintf(fe.addr_buf, sizeof(fe.addr_buf), "%04X", fe.addr);
                    std::snprintf(fe.val_buf,  sizeof(fe.val_buf),  "%02X", cur);
                    freeze_entries_.push_back(fe);
                }
                push_freezes(nes);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}
