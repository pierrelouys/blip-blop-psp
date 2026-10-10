# PSP SDL initialization isolation build

This is a diagnostic source build, not a verified hardware fix. The last observed trace from the previous build was `Graphics::Init: immediately before SDL_Init`, with no return marker.

Changes in this build:

1. On PSP only, call `SDL_Init(SDL_INIT_VIDEO)` first.
2. Call `SDL_InitSubSystem(SDL_INIT_TIMER)` separately and log whether it succeeds.
3. Call `SDL_InitSubSystem(SDL_INIT_JOYSTICK)` separately and log whether it succeeds. This source uses the SDL_Joystick API and does not use SDL_GameController APIs.
4. Leave audio out of initial `SDL_Init`; SDL2_mixer's `Mix_OpenAudio` initializes SDL audio when it is not initialized.
5. Keep the per-checkpoint `BlipBlop.trace` instrumentation.

Rebuild from `bbdebug/vc-projects/Blip_n_Blop_3` using a clean `build-psp` directory, replace `EBOOT.PBP`, remove the previous `BlipBlop.trace`, and relaunch.

Interpret the last trace line:

- `before SDL_Init(SDL_INIT_VIDEO only)`: even minimal video startup did not return.
- `SDL_INIT_VIDEO succeeded`: the original combined flags were implicated; check the timer/joystick lines next.
- `before SDL_InitSubSystem(TIMER)`: timer subsystem init is where execution stopped.
- `before SDL_InitSubSystem(JOYSTICK)`: joystick subsystem init is where execution stopped.
- Both TIMER and JOYSTICK succeeded: continue investigating later initialization rather than SDL_Init.

The PSPDEV SDL2 package sample initializes `SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER`; this port uses the legacy joystick API, so this patch uses VIDEO first and JOYSTICK separately to make failures easier to isolate.
