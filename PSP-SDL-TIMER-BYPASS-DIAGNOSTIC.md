# PSP SDL timer-bypass diagnostic build

This archive is a diagnostic build, not a verified fix. It is based on the preceding SDL dependency-boundary diagnostic ZIP.

The last PSP log showed this sequence:

- `SDL_Init(0)` returned and `open("data/bb.scr", O_RDONLY)` succeeded.
- `SDL_InitSubSystem(SDL_INIT_TIMER)` returned 0.
- The next identical file-open probe did not return.

This build deliberately does not initialize `SDL_INIT_TIMER`. It still probes file access after SDL events, audio, joystick, game-controller, and video initialization. That will show whether the title can pass the timer boundary and identify any later subsystem boundary.

The game source contains `SDL_GetTicks()` / `SDL_Delay()` uses but no `SDL_AddTimer()` or `SDL_RemoveTimer()` calls. Skipping the timer subsystem is therefore a targeted test of whether the SDL timer thread is involved; it is not a claim that all SDL timer API behavior remains supported or that the game is fixed.

Read the last complete `SDL FILEIO PROBE` marker. If the probe after EVENTS succeeds, the file-open issue is no longer reproduced at the previous boundary. If it stops after AUDIO, JOYSTICK, GAMECONTROLLER, or VIDEO, report that exact marker.

The archive has not been compiled with PSPDEV or tested on hardware in this environment. Keep the actual game's required `data/` assets in the PSP package.
