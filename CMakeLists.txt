cmake_minimum_required(VERSION 3.20)
project(fc_emulator VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --------------------------------------------------------------------------
# Package manager
# --------------------------------------------------------------------------
include(cmake/get_cpm.cmake)

CPMAddPackage(
    NAME SDL2
    GITHUB_REPOSITORY libsdl-org/SDL
    GIT_TAG release-2.30.9
    OPTIONS
        "SDL_SHARED OFF"
        "SDL_STATIC ON"
        "SDL_TEST OFF"
        "SDL2_DISABLE_INSTALL ON"
)

CPMAddPackage(
    NAME imgui
    GITHUB_REPOSITORY ocornut/imgui
    GIT_TAG v1.91.8
    DOWNLOAD_ONLY YES
)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer2.cpp
)
target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui PUBLIC SDL2::SDL2-static)

CPMAddPackage(
    NAME nfd
    GITHUB_REPOSITORY btzy/nativefiledialog-extended
    GIT_TAG v1.2.1
)

# --------------------------------------------------------------------------
# Compiler warnings (cross-platform)
# --------------------------------------------------------------------------
if(MSVC)
    add_compile_options(/W4 /wd4100 /wd4244 /wd4267)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Wno-unused-parameter)
endif()

# --------------------------------------------------------------------------
# NES core library (platform-agnostic, no SDL dependency)
# --------------------------------------------------------------------------
add_library(nes_core STATIC
    src/nes/bus.cpp
    src/nes/nes.cpp
    src/nes/controller.cpp
    src/nes/cpu/cpu.cpp
    src/nes/cpu/cpu_ops.cpp
    src/nes/ppu/ppu.cpp
    src/nes/apu/apu.cpp
    src/nes/apu/pulse.cpp
    src/nes/apu/triangle.cpp
    src/nes/apu/noise.cpp
    src/nes/apu/dmc.cpp
    src/nes/cartridge/cartridge.cpp
    src/nes/cartridge/mapper000.cpp
    src/nes/cartridge/mapper001.cpp
    src/nes/cartridge/mapper002.cpp
    src/nes/cartridge/mapper003.cpp
    src/nes/cartridge/mapper004.cpp
)
target_include_directories(nes_core PUBLIC src)

# --------------------------------------------------------------------------
# SDL2 frontend
# --------------------------------------------------------------------------
add_executable(fc_emulator
    src/main.cpp
    src/platform/sdl_app.cpp
    src/platform/sdl_renderer.cpp
    src/platform/sdl_audio.cpp
    src/platform/home_window.cpp
)
target_include_directories(fc_emulator PRIVATE src)
target_link_libraries(fc_emulator PRIVATE nes_core SDL2::SDL2-static SDL2::SDL2main imgui nfd)

if(WIN32)
    # Copy SDL2.dll on Windows when using shared build (not needed for static)
    target_compile_definitions(fc_emulator PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# --------------------------------------------------------------------------
# Tests
# --------------------------------------------------------------------------
enable_testing()
add_subdirectory(tests)
