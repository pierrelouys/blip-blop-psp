# PSP black-screen/startup fix

This update retains the PSP compile/link fixes already in the package and makes three focused startup/runtime changes:

1. `BlipBlop.log` is configured for immediate flushing, so messages remain available if the process stalls instead of exiting normally.
2. `Game::go()` presents the existing `PLEASE WAIT` message before it starts opening/parsing the intro cinematic.
3. The cinematic parser now treats an unexpected end-of-file as the end of that cinematic instead of allowing `playScene()` to spin forever with `fini == false`. Renderer startup and major `InitApp()` stages are also logged.
4. New fine-grained trace points start immediately after `InitApp: SDL video/runtime initialized`, including before entering `FSOUND_Init()` and around each SDL_mixer operation (`Mix_Init`, `Mix_OpenAudio`, and `Mix_AllocateChannels`). This is intended to pinpoint the exact call that stops making progress.
5. The SDL2 display path has since been corrected to follow the PSP sample lifecycle: create the 480×272 window and accelerated renderer immediately after SDL video initialization, remove PSPSDK debug-screen writes after SDL takes over video, and upload each frame through one renderer-supported 480×272 streaming texture. Audio initialization is now attempted after the renderer is live.

## Testing on the PSP

Build `EBOOT.PBP` with the included `.github/workflows/psp-build.yml`, then place it in the normal PSP homebrew folder alongside the original `data/` assets. After launch, inspect `BlipBlop.log` in the application's working directory. The last `InitApp:` / `Graphics::SetGfxMode:` / `CINEPlayer:` entry should narrow down where startup stopped.

A successful PSPDEV build has not been run in this environment, and the actual PSP display/runtime behavior still needs validation on hardware or an emulator. These are source-level corrections, not a claim that the black-screen issue has been verified resolved. See `vc-projects/Blip_n_Blop_3/PSP_SDL2_RENDERER_FIX.md` for the SDL-specific changes and verification limits.
