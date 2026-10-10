# Black-screen diagnostic patch notes

This package is a patched version of the currently attached repository. It adds:

- PSP main-thread VFPU attribute and explicit stack/heap metadata.
- Persistent Memory Stick logging to `ms0:/BlipBlop.log` to avoid display takeover
  hiding `pspDebugScreen` diagnostics.
- A path probe that checks both `<SDL_GetBasePath()>/data/uk.dat` and the
  relative `data/uk.dat` path.
- Fatal/warning logging and exception logging for `InitApp()` and `game.go()`.
- A guard for `SDL_CreateRGBSurface()` failure before wrapping the surface.
- A root-cause report comparing this source to the PSPDEV SDL2 sample, SDL's PSP
  renderer, PSPSDK thread metadata, and SDLPal's PSP asset prefix.

No original game assets were added. The PSPDEV toolchain was not present in the
execution environment, so no `EBOOT.PBP` build or PSP/PPSSPP runtime test was
possible. See `PSP-BLACKSCREEN-ROOT-CAUSE-ANALYSIS.md` before interpreting the
patch as a resolution.
