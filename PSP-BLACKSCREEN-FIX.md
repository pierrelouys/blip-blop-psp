# PSP black-screen/startup fix

This update retains the PSP compile/link fixes already in the package and makes three focused startup/runtime changes:

1. `BlipBlop.log` is configured for immediate flushing, so messages remain available if the process stalls instead of exiting normally.
2. `Game::go()` presents the existing `PLEASE WAIT` message before it starts opening/parsing the intro cinematic.
3. The cinematic parser now treats an unexpected end-of-file as the end of that cinematic instead of allowing `playScene()` to spin forever with `fini == false`. Renderer startup and major `InitApp()` stages are also logged.

## Testing on the PSP

Build `EBOOT.PBP` with the included `.github/workflows/psp-build.yml`, then place it in the normal PSP homebrew folder alongside the original `data/` assets. After launch, inspect `BlipBlop.log` in the application's working directory. The last `InitApp:` / `Graphics::SetGfxMode:` / `CINEPlayer:` entry should narrow down where startup stopped.

A successful build has not been run in this environment, and the actual PSP display/runtime behavior still needs validation on hardware or an emulator. This package is a source-level fix plus better diagnostics, not a claim that the black-screen issue has been verified resolved.


## Follow-up: bypass the opening cinematic on PSP

The PSP build now skips `intro.gfx`, `mbk_interl.play(0)`, and `intro.cin` in `Game::go()` and proceeds directly to the title menu. Desktop builds retain the original cinematic. The PSP audio shim also bypasses SDL_mixer initialization, and startup logging marks entry/exit from `FSOUND_Init`.
