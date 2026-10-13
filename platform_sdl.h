#pragma once

// Platform graphics/input/time declarations. SDL is used only by desktop builds.
#if defined(__PSP__)
#include "psp_sdl_compat.h"
#else
#include <SDL2/SDL.h>
#endif
