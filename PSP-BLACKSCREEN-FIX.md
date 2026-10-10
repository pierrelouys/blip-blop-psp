# PSP black-screen/startup fix

This update retains the PSP compile/link fixes already in the package and makes three focused startup/runtime changes:

1. `BlipBlop.log` is configured for immediate flushing, so messages remain available if the process stalls instead of exiting normally.
2. `Game::go()` presents the existing `PLEASE WAIT` message before it starts opening/parsing the intro cinematic.
3. The cinematic parser now treats an unexpected end-of-file as the end of that cinematic instead of allowing `playScene()` to spin forever with `fini == false`. Renderer startup and major `InitApp()` stages are also logged.
4. New fine-grained trace points start immediately after `InitApp: SDL video/runtime initialized`, including before entering `FSOUND_Init()` and around each SDL_mixer operation (`Mix_Init`, `Mix_OpenAudio`, and `Mix_AllocateChannels`). This is intended to pinpoint the exact call that stops making progress.

## Testing on the PSP

Build `EBOOT.PBP` with the included `.github/workflows/psp-build.yml`, then place it in the normal PSP homebrew folder alongside the original `data/` assets. After launch, inspect `BlipBlop.log` in the application's working directory. The last `InitApp:` / `Graphics::SetGfxMode:` / `CINEPlayer:` entry should narrow down where startup stopped.

A successful build has not been run in this environment, and the actual PSP display/runtime behavior still needs validation on hardware or an emulator. This package is a source-level fix plus better diagnostics, not a claim that the black-screen issue has been verified resolved.


## Follow-up: resolve PSP working directory before opening resources

The current startup path now calls `SDL_GetBasePath()` after SDL initialization,
changes the process directory to the executable's directory, and only then
continues to `FSOUND_Init()` and the game's relative `data/...` file opens. If
SDL's PSP backend does not return a usable base path, it tries the directory in
`argv[0]`. It probes `data/uk.dat` immediately and stops with a native debug
screen message if that required file is not readable. This avoids continuing
into resource loading with a wrong working directory.

Deploy the original assets as a sibling folder, not inside `build-psp/`:

```
ms0:/PSP/GAME/BlipBlop/EBOOT.PBP
ms0:/PSP/GAME/BlipBlop/data/uk.dat
ms0:/PSP/GAME/BlipBlop/data/...
```

The uploaded source archive does not include the original game data. This code
fixes executable-relative path resolution; it cannot recreate missing assets.
The startup trace reports whether `data/uk.dat` opens, and whether changing to
the SDL or `argv[0]` executable path succeeded.
