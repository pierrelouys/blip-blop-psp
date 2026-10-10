# PSP SDL startup and file-I/O port notes

This port uses SDL2main for PSP entry-point setup, matching the working
Wolf4SDL-PSP project (`-lSDL2main -lSDL2`). The game entry point remains
`main`, which SDL's PSP headers map to `SDL_main`; no duplicate
`PSP_MODULE_INFO` is declared in game code.

`Graphics::Init()` now uses one combined SDL initialization call on PSP with
the same requested subsystems as Wolf4SDL-PSP:

```cpp
SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO |
         SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER);
```

It does not split video initialization into `SDL_InitSubSystem`, and does not
explicitly add `SDL_INIT_TIMER` or `SDL_INIT_EVENTS`. This matches the startup
sequence at `https://github.com/Wolf3s/Wolf4SDL-PSP/blob/main/wl_main.c`.

PSP high-score and text-table reads continue to use POSIX `open/read/close`,
which matches the asset-loading pattern in Wolf4SDL-PSP's `id_ca.c`. Desktop
file handling is unchanged.

This package is source-only and has not been compiled with PSPDEV or tested on
physical PSP hardware in this environment. The user must keep the game's
`data/` assets alongside the EBOOT as expected by the existing source.
