# Black-screen diagnostics 3

This build adds a second logging channel, `BlipBlop_PSP_trace.log`, written with the PSP SDK's direct `sceIoOpen` / `sceIoWrite` / `sceIoClose` APIs. It does not depend on `std::ofstream`, SDL, or the logger's buffering. It traces the exact boundary around `FSOUND_Init` and the individual SDL_mixer calls, plus SDL video, window/renderer creation, and further `InitApp` stages.

Launch this build once and retrieve `BlipBlop_PSP_trace.log` from the same homebrew working directory as `BlipBlop.log`. The final line identifies the last stage reached. This archive is source-only; PSP build and hardware execution are not available in this environment.
