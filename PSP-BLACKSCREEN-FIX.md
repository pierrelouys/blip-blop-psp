# PSP black-screen/startup fix

This update retains the PSP compile/link fixes already in the package and makes three focused startup/runtime changes:

1. `BlipBlop.log` is configured for immediate flushing, so messages remain available if the process stalls instead of exiting normally.
2. `Game::go()` presents the existing `PLEASE WAIT` message before it starts opening/parsing the intro cinematic.
3. The cinematic parser now treats an unexpected end-of-file as the end of that cinematic instead of allowing `playScene()` to spin forever with `fini == false`. Renderer startup and major `InitApp()` stages are also logged.
4. New fine-grained trace points start immediately after `InitApp: SDL video/runtime initialized`, including before entering `FSOUND_Init()` and around each SDL_mixer operation (`Mix_Init`, `Mix_OpenAudio`, and `Mix_AllocateChannels`). This is intended to pinpoint the exact call that stops making progress.

## Testing on the PSP

Build `EBOOT.PBP` with the included `.github/workflows/psp-build.yml`, then place it in the normal PSP homebrew folder alongside the original `data/` assets. After launch, inspect `BlipBlop.log` in the application's working directory. The last `InitApp:` / `Graphics::SetGfxMode:` / `CINEPlayer:` entry should narrow down where startup stopped.

A successful build has not been run in this environment, and the actual PSP display/runtime behavior still needs validation on hardware or an emulator. This package is a source-level fix plus better diagnostics, not a claim that the black-screen issue has been verified resolved.


## File-access follow-up (working-directory anchoring)

The SDL2 sample stores its WAV beside EBOOT.PBP and opens it with a relative
filename. Blip & Blop uses relative `data/...` filenames; the PSP entry point now
sets the working directory to the directory part of `argv[0]` before `InitApp`
opens resources. It prints `PSP file base directory: [...]` on startup. When
`data/uk.dat` cannot open, the native debug output also prints the exact filename
and current directory. Keep the full original `data/` directory directly beside
EBOOT.PBP in the installed `PSP/GAME/BlipBlop/` directory.
