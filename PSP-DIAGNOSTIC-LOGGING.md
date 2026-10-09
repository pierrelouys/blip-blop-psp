# PSP black-screen diagnostic build

This build expands logging at every major startup/runtime boundary. `BlipBlop.log`
uses `std::unitbuf`, so a stall does not leave earlier writes stuck in userspace.

## Most important check

The last known log ended immediately after SDL initialization. The next source operation is `FSOUND_Init`; this update records checkpoints inside `FSOUND_Init`, specifically before/after `Mix_Init`, `Mix_OpenAudio`, and `Mix_AllocateChannels`. Those lines should tell us whether the PSP SDL_mixer audio open is where execution stops.

The trace also covers SDL init/driver selection, graphics creation, display mode and renderer fallback, input joystick setup, config and language files, hi-score file, each font, picture bank image progress, music bank startup, intro loading and cinematic command parsing, the loading-screen flip, and entry/exit of `Game::go()`.

The log intentionally does not write a line on every frame forever: first ten render/input iterations are logged and the main renderer reports periodically after that to avoid filling the Memory Stick. Renderer failure paths always log immediately.

## Install/test

Build with the included `.github/workflows/psp-build.yml`, then replace the existing homebrew folder's EBOOT with the new `EBOOT.PBP` and use the same real `data/` directory. Delete the old log before launch. Share the new `BlipBlop.log` after it stops progressing.

This diagnostic source tree was not compiled here because PSPDEV/SDL2 PSP packages are not installed in this environment. The ZIP is an instrumented source package, not a claimed working binary.
