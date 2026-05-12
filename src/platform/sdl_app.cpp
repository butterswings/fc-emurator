#include "sdl_app.h"
#include "sdl_renderer.h"
#include "sdl_audio.h"
#include "home_window.h"
#include "nes/nes.h"
#include "nes/cartridge/cartridge.h"
#include "nes/controller.h"

#include <stdexcept>
#include <chrono>
#include <thread>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>

// ── Key binding config file ───────────────────────────────────────────────
//
// Format: lines of   key_name = SDL key name
// Blank lines and lines starting with '#' are ignored.
// SDL key names: https://wiki.libsdl.org/SDL_GetKeyFromName
// Examples: "Z", "X", "Return", "Right Shift", "Up", "Down", "Left", "Right"
//
// Default keybindings.cfg is written next to the executable on first run.

static const char* DEFAULT_CFG = R"(# FC Emulator configuration
# Use SDL key names: https://wiki.libsdl.org/SDL_GetKeyFromName

[display]
# gamma > 1.0 darkens mid-tones to compensate for CRT→LCD brightness difference.
# 1.0 = no correction  1.8 = default (recommended)  2.2 = strong darkening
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
b      = Keypad 2
start  = Keypad 3
select = Keypad 4
up     = Keypad 8
down   = Keypad 5
left   = Keypad 4
right  = Keypad 6
)";

static SDL_Scancode parse_key(const std::string& name) {
    SDL_Keycode kc = SDL_GetKeyFromName(name.c_str());
    if (kc == SDLK_UNKNOWN) return SDL_SCANCODE_UNKNOWN;
    return SDL_GetScancodeFromKey(kc);
}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

void SDLApp::load_keybindings(const std::string& dir) {
    // Defaults
    p1_bindings_ = {
        SDL_SCANCODE_Z, SDL_SCANCODE_X,
        SDL_SCANCODE_RETURN, SDL_SCANCODE_RSHIFT,
        SDL_SCANCODE_UP, SDL_SCANCODE_DOWN,
        SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT
    };
    p2_bindings_ = {
        SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN,
        SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN,
        SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN,
        SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_UNKNOWN
    };

    std::string path = dir + "/keybindings.cfg";
    std::ifstream f(path);
    if (!f.is_open()) {
        // Write default config so the user can edit it
        std::ofstream out(path);
        if (out.is_open()) out << DEFAULT_CFG;
        return;
    }

    enum class Section { None, Display, Player1, Player2 } section = Section::None;
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;

        if (line == "[display]")  { section = Section::Display; continue; }
        if (line == "[player1]")  { section = Section::Player1; continue; }
        if (line == "[player2]")  { section = Section::Player2; continue; }
        if (section == Section::None) continue;

        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key_name  = trim(line.substr(0, eq));
        std::string key_value = trim(line.substr(eq + 1));

        // Lowercase the field name for matching
        std::string field = key_name;
        std::transform(field.begin(), field.end(), field.begin(),
                        [](unsigned char c){ return std::tolower(c); });

        if (section == Section::Display) {
            if (field == "gamma") {
                try { gamma_ = std::stof(key_value); }
                catch (...) {} // ignore malformed value, keep default
            }
            continue;
        }

        SDL_Scancode sc = parse_key(key_value);
        KeyBindings& b = (section == Section::Player1) ? p1_bindings_ : p2_bindings_;

        if      (field == "a")      b.a      = sc;
        else if (field == "b")      b.b      = sc;
        else if (field == "start")  b.start  = sc;
        else if (field == "select") b.select = sc;
        else if (field == "up")     b.up     = sc;
        else if (field == "down")   b.down   = sc;
        else if (field == "left")   b.left   = sc;
        else if (field == "right")  b.right  = sc;
    }
}

// ── SDLApp ────────────────────────────────────────────────────────────────

SDLApp::SDLApp() {}

SDLApp::~SDLApp() {
    home_.reset();
    nes_renderer_.reset();
    audio_.reset();
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_)   SDL_DestroyWindow(window_);
    SDL_Quit();
}

bool SDLApp::load_rom(const std::string& path) {
    try {
        auto cart = Cartridge::load(path);
        nes_->insert_cartridge(std::move(cart));
        current_rom_path_ = path;
        // Strip to filename for display
        auto sep = current_rom_path_.find_last_of("/\\");
        if (sep != std::string::npos)
            current_rom_path_ = current_rom_path_.substr(sep + 1);
        return true;
    } catch (const std::exception& e) {
        SDL_Log("ROM load failed: %s", e.what());
        return false;
    }
}

bool SDLApp::init(const std::string& rom_path) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        return false;
    }

    constexpr int W = SDLRenderer::NES_W * SDLRenderer::SCALE;
    constexpr int H = SDLRenderer::NES_H * SDLRenderer::SCALE;

    window_ = SDL_CreateWindow(
        "FC Emulator",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        W, H,
        SDL_WINDOW_SHOWN
    );
    if (!window_) return false;

    // Load config before creating renderer (gamma_ must be set first)
    std::string dir = ".";
    char* base = SDL_GetBasePath();
    if (base) {
        dir = base;
        if (!dir.empty() && (dir.back() == '/' || dir.back() == '\\'))
            dir.pop_back();
        SDL_free(base);
    }
    load_keybindings(dir);

    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED);
    if (!renderer_) return false;

    nes_renderer_ = std::make_unique<SDLRenderer>(renderer_, gamma_);

    audio_ = std::make_unique<SDLAudio>();
    if (!audio_->init()) {
        SDL_Log("Warning: audio init failed — running without sound");
    }

    nes_ = std::make_unique<NES>();

    if (!rom_path.empty()) {
        load_rom(rom_path);
    }

    home_ = std::make_unique<HomeWindow>();
    if (!home_->init()) {
        SDL_Log("Warning: HOME window init failed");
        home_.reset();
    }

    running_ = true;
    return true;
}

void SDLApp::handle_game_event(const SDL_Event& ev) {
    switch (ev.type) {
        case SDL_QUIT:
            running_ = false;
            break;
        case SDL_WINDOWEVENT:
            if (ev.window.windowID == SDL_GetWindowID(window_) &&
                ev.window.event == SDL_WINDOWEVENT_CLOSE) {
                running_ = false;
            }
            break;
        case SDL_KEYDOWN:
            if (ev.key.keysym.sym == SDLK_ESCAPE) running_ = false;
            if (ev.key.keysym.sym == SDLK_F1)    nes_->reset();
            if (ev.key.keysym.sym == SDLK_F2 && home_) home_->toggle();
            break;
    }
}

uint8_t SDLApp::poll_buttons(const KeyBindings& b) const {
    const uint8_t* keys = SDL_GetKeyboardState(nullptr);
    uint8_t state = 0;
    auto pressed = [&](SDL_Scancode sc) -> bool {
        return sc != SDL_SCANCODE_UNKNOWN && keys[sc];
    };
    if (pressed(b.a))      state |= Button::A;
    if (pressed(b.b))      state |= Button::B;
    if (pressed(b.start))  state |= Button::START;
    if (pressed(b.select)) state |= Button::SELECT;
    if (pressed(b.up))     state |= Button::UP;
    if (pressed(b.down))   state |= Button::DOWN;
    if (pressed(b.left))   state |= Button::LEFT;
    if (pressed(b.right))  state |= Button::RIGHT;
    return state;
}

void SDLApp::run() {
    using clock = std::chrono::steady_clock;
    constexpr double FRAME_TIME = 1.0 / 60.0988; // NTSC ~60.099 Hz

    using dur = std::chrono::duration<double>;
    auto next_frame = clock::now() + dur(0);

    while (running_) {
        // ── Event routing ──────────────────────────────────────────────
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            uint32_t home_id = home_ ? home_->window_id() : 0;
            if (home_ && home_id != 0 && ev.type != SDL_QUIT) {
                // Window events and mouse/keyboard: route by windowID
                uint32_t eid = 0;
                if (ev.type == SDL_WINDOWEVENT)             eid = ev.window.windowID;
                else if (ev.type == SDL_KEYDOWN ||
                         ev.type == SDL_KEYUP)              eid = ev.key.windowID;
                else if (ev.type == SDL_MOUSEBUTTONDOWN ||
                         ev.type == SDL_MOUSEBUTTONUP)      eid = ev.button.windowID;
                else if (ev.type == SDL_MOUSEMOTION)        eid = ev.motion.windowID;
                else if (ev.type == SDL_MOUSEWHEEL)         eid = ev.wheel.windowID;
                else if (ev.type == SDL_TEXTINPUT) {
                    eid = ev.text.windowID;
                    // Some platforms report windowID==0 for IME text input;
                    // fall back to whichever window currently has keyboard focus.
                    if (eid == 0) {
                        SDL_Window* focused = SDL_GetKeyboardFocus();
                        if (focused) eid = SDL_GetWindowID(focused);
                    }
                }

                if (eid == home_id) {
                    home_->handle_event(ev);
                    continue; // consumed by HOME
                }
            }
            handle_game_event(ev);
        }

        // ── ROM hot-switch ─────────────────────────────────────────────
        if (home_ && home_->has_pending_rom()) {
            std::string path = home_->take_pending_rom();
            if (load_rom(path)) {
                // Clear per-game UI state and NES-side cheat/freeze lists
                home_->clear_game_state();
                nes_->set_cheats({});
                nes_->set_freezes({});
            }
        }

        // ── HOME window render ──────────────────────────────────────────
        if (home_)
            home_->render(nes_.get(), current_rom_path_);

        // ── NES emulation frame ────────────────────────────────────────
        if (nes_->has_cartridge()) {
            nes_->set_controller(0, poll_buttons(p1_bindings_));
            nes_->set_controller(1, poll_buttons(p2_bindings_));
            nes_->step_frame();
            audio_->push_samples(nes_->drain_audio());
            nes_renderer_->present(nes_->framebuffer());
        } else {
            // No ROM loaded — blank the game window
            SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255);
            SDL_RenderClear(renderer_);
            SDL_RenderPresent(renderer_);
        }

        // ── Frame pacing ───────────────────────────────────────────────
        next_frame += dur(FRAME_TIME);
        auto now = clock::now();
        // If we're already late, discard accumulated lag rather than
        // trying to catch up — avoids multi-frame burst after a hitch.
        if (now > next_frame)
            next_frame = now;
        auto sleep_until = next_frame - dur(0.001);
        if (now < sleep_until)
            std::this_thread::sleep_for(sleep_until - now);
        while (clock::now() < next_frame) {}
    }
}
