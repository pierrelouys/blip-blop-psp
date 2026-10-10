# PSP startup and file I/O correction

This revision makes two structural changes based on PSP SDL source code, not just additional trace statements.

## 1. Use SDL2main's PSP entry point

The prior code used `#undef main`, declared a native `main()`, manually emitted `PSP_MODULE_INFO`, and initialized the PSP debug screen itself. That bypasses SDL's PSP entry point.

The Wolf3s/Wolf4SDL-PSP Makefile links `-lSDL2main -lSDL2`. SDL 2's PSP implementation of SDL2main provides `PSP_MODULE_INFO`, `PSP_MAIN_THREAD_ATTR(THREAD_ATTR_VFPU | THREAD_ATTR_USER)`, the exit callback thread, calls `SDL_SetMainReady()`, and then invokes `SDL_main()`:

- https://github.com/Wolf3s/Wolf4SDL-PSP/blob/main/Makefile.psp
- https://raw.githubusercontent.com/libsdl-org/SDL/release-2.30.11/src/main/psp/SDL_psp_main.c

This build links `SDL2main`, removes the manual module-info block, and allows SDL's `main` macro to rename the game's entry point to `SDL_main`. This is the most important correction because the native file open freezes occurred after SDL had already initialized; the entry point/thread setup was not matching a working PSP SDL2 executable.

## 2. Use the same file API pattern as Wolf4SDL-PSP

Wolf4SDL-PSP's `id_ca.c` uses POSIX `open(filename, O_RDONLY | O_BINARY)`, then `lseek`, `read`, and `close` to load the game data. It calls SDL_Init first, then later invokes `CA_Startup()` to open the resource files. It does not use `sceIoOpen` for these assets:

- https://raw.githubusercontent.com/Wolf3s/Wolf4SDL-PSP/main/id_ca.c
- https://raw.githubusercontent.com/Wolf3s/Wolf4SDL-PSP/main/wl_main.c

This build uses POSIX `open/read/close` for PSP high-score load/save and for `data/uk.dat`. It deliberately does not use the native `sceIoOpen` call that the prior test got stuck inside. The desktop file paths remain unchanged.

## Test expectation

On the PSP, the first new high-score line should be `HiScores::load: POSIX open returned fd=...`. A valid non-negative descriptor means the open returned and the next checkpoint will be a record read/close. A negative descriptor should make the game fall back to default high scores and proceed to `data/uk.dat`, rather than blocking at C++ stream parsing.

This source archive was not compiled with PSPDEV or tested on physical hardware in this environment.
