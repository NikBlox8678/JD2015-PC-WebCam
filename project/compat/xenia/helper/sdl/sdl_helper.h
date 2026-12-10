#pragma once
#include <SDL3/SDL.h>
namespace xe::helper::sdl {
struct SDLHelper { static bool Prepare() { return SDL_Init(0); } };
}
