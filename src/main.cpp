#include "platform/sdl_app.h"
#include <SDL_main.h>
#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    std::string rom_path = (argc >= 2) ? argv[1] : "";

    SDLApp app;
    try {
        if (!app.init(rom_path)) {
            std::cerr << "Failed to initialise: " << SDL_GetError() << "\n";
            return 1;
        }
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }

    return 0;
}
