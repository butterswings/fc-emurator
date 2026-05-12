#pragma once
#include <SDL.h>
#include <cstdint>
#include <string>
#include <vector>

class NES;

// Second SDL window showing ROM selector, Game Genie codes, and address freeze.
// All state (cheat lists, pending ROM) lives here; SDLApp queries it each frame.
class HomeWindow {
public:
    HomeWindow();
    ~HomeWindow();

    // Create the SDL window + renderer and initialise ImGui.
    bool init();
    void shutdown();

    // Route an SDL event that belongs to this window.
    void handle_event(const SDL_Event& e);

    // Render one ImGui frame into this window.
    // nes may be nullptr if no cartridge is loaded yet.
    // current_rom is displayed as the "now playing" label.
    void render(NES* nes, const std::string& current_rom);

    // True when the user has requested a ROM load.
    bool        has_pending_rom() const { return !pending_rom_.empty(); }
    // Retrieve and clear the pending ROM path.
    std::string take_pending_rom();

    // Toggle visibility (used by F2 hotkey in the game window).
    void toggle();
    bool is_visible() const { return visible_; }

    // Clear per-game UI state (call after loading a new ROM).
    void clear_game_state();

    uint32_t window_id() const;

private:
    SDL_Window*   window_            = nullptr;
    SDL_Renderer* renderer_          = nullptr;
    bool          visible_           = true;
    bool          imgui_initialized_ = false;
    bool          nfd_initialized_   = false;

    std::string pending_rom_;

    // ── UI state ─────────────────────────────────────────────────────────
    char rom_path_buf_[512] = {};

    // Game Genie
    char gg_input_buf_[16]  = {};
    std::string gg_status_;        // "" = ok, otherwise error message
    struct GGEntry {
        char         code[16];
        uint16_t     address;
        uint8_t      value;
        int          compare;
        bool         active;
    };
    std::vector<GGEntry> gg_entries_;

    // Address freeze
    char        freeze_addr_buf_[8] = {};
    char        freeze_val_buf_[4]  = {};
    std::string freeze_status_;
    struct FreezeEntry {
        uint16_t addr;
        uint8_t  val;
        bool     active;
        char     addr_buf[6]; // hex edit buffer, e.g. "075A"
        char     val_buf[6];  // hex edit buffer, e.g. "09"
    };
    std::vector<FreezeEntry> freeze_entries_;

    // RAM Scanner
    struct ScanResult {
        uint16_t addr;
        uint8_t  snapshot_val; // value recorded at last search
    };
    std::vector<ScanResult> scan_results_;
    bool  scan_has_run_   = false;
    char  scan_value_buf_[8] = {};

    // ── Helpers ──────────────────────────────────────────────────────────
    void push_cheats(NES* nes);
    void push_freezes(NES* nes);
    void render_scanner(NES* nes);
    void render_presets(NES* nes);
};
