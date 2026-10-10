# PSP file-I/O boundary probe

Based on `Blip_Blop_3_PSP1000_sdl2main_moduleinfo_fix.zip`. This is a diagnostic build, not a claimed fix. It performs the same POSIX `open("data/bb.scr", O_RDONLY)` and `close()` at three boundaries:

1. `before InitApp/SDL` — before SDL initialization.
2. `after SDL_Init, before FMOD/audio` — immediately after `DDInitDirectDraw()` returns.
3. `after FSOUND_Init/audio` — after the mixer/audio initialization returns.

Interpret the last line:
- Stops at probe 1's `before open`: the problem is independent of SDL/audio; focus on PSP filesystem mount/path/runtime or the libc open path.
- Probe 1 returns, but probe 2 stops at `before open`: SDL initialization is the boundary.
- Probes 1 and 2 return, but probe 3 stops: FMOD shim / SDL_mixer initialization is the boundary.
- All three return: the open hang reported inside `HiScores::load` is not reproduced by a simple open; next isolate its call context and `debug` stream output rather than changing file APIs again.

Each probe reports `fd`, `errno`, and close checkpoints. It does not change the score-file contents or bypass game startup.
