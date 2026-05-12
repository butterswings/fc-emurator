#pragma once
#include <SDL.h>
#include <memory>
#include <string>

class NES;
class SDLRenderer;
class SDLAudio;
class HomeWindow;

// Per-player key bindings: one SDL_Scancode per NES button.
struct KeyBindings {
    SDL_Scancode a, b, start, select, up, down, left, right;
};

// Main application: creates the SDL2 window, drives the emulation loop,
// maps keyboard input to NES controller buttons.
class SDLApp {
public:
    SDLApp();
    ~SDLApp();

    // rom_path may be empty; ROM can be loaded later via the HOME window.
    bool init(const std::string& rom_path);

    // Enter the main event loop (blocks until the game window is closed).
    void run();

private:
    // SDL2 objects (game window)
    SDL_Window*   window_   = nullptr;
    SDL_Renderer* renderer_ = nullptr;

    // Emulator
    std::unique_ptr<NES>         nes_;
    std::unique_ptr<SDLRenderer> nes_renderer_;
    std::unique_ptr<SDLAudio>    audio_;
    std::unique_ptr<HomeWindow>  home_;

    bool running_ = false;
    std::string current_rom_path_;

    // Key bindings and display settings (loaded from keybindings.cfg)
    KeyBindings p1_bindings_;
    KeyBindings p2_bindings_;
    float gamma_ = 1.0f; // CRT→LCD gamma compensation (1.0 = off, 1.8 = default)

    // Load keybindings.cfg from the given directory; fills defaults if missing.
    void load_keybindings(const std::string& dir);

    // Load a ROM from path into the NES, returns false on failure.
    bool load_rom(const std::string& path);

    // Input handling — only processes events for the game window.
    void handle_game_event(const SDL_Event& ev);
    uint8_t poll_buttons(const KeyBindings& b) const;
};
