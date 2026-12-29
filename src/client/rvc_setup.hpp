#pragma once
#include <SDL3/SDL.h>
namespace em::rvc {
void poll_setup();
bool setup_busy();
const char* setup_status();
void confirm_install(SDL_Window* window);
void confirm_starters(SDL_Window* window);
void confirm_import(SDL_Window* window, int rate);
} // namespace em::rvc
