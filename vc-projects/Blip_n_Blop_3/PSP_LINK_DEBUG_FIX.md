# PSP link failure fix: pspdebug symbols

The build error reported unresolved references to `pspDebugScreenInit` and
`pspDebugScreenPrintData`. Those symbols were introduced by the PSP debug-screen
implementation in `blip_n_blop_3.cpp` and `ben_debug.cpp`, but the PSP CMake path
intentionally followed Steel Blossom's SDL2 package linking pattern and did not
link `pspdebug`. This was an inconsistency in the prior port changes.

The fix follows the provided SDL2 PSP sample's diagnostics approach:

- Removed the direct `pspDebugScreenInit()` startup call and `pspdebug.h` include.
- Replaced the PSP-only debug stream buffer with a line-buffered adapter that
  calls `SDL_Log`, matching the sample's use of `SDL_Log`.
- Kept `debug << ...` call sites and the existing SDL-only PSP CMake link setup.
- Kept PSP line buffering enabled across complete log lines rather than emitting
  every individual stream insertion as a separate message.

Validation in this environment: no source references to `pspDebugScreenInit`,
`pspDebugScreenPrintData`, or `pspdebug.h` remain in the game code; the PSP debug
adapter passes a host C++ syntax check against the SDL2 sample headers. A full
PSPDEV link still needs to be run in the project's CI environment.
