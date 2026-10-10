# PSP black-screen isolation build

This build targets the observed startup boundary in `InitApp`: the last saved line is `InitApp: SDL video/runtime initialized`, and the next source statement is the trace immediately before `FSOUND_Init`.

Changes:
- On PSP only, bypass `FSOUND_Init`/SDL_mixer startup and force `sound_on` and `music_on` off. This is a targeted isolation workaround, not a claim that the root cause is proven. If initialization proceeds, the SDL_mixer startup path is implicated.
- Use PSPSDK's `pspDebugScreenInit` before SDL takes over video, then `pspDebugScreenPrintf` at the boundary without reinitializing the display. These are from the official PSPDEV PSPSDK debug API and are already linked by the PSP target.
- Desktop behavior is unchanged.

The PSP build should display `SDL init returned` and `SDL_mixer startup bypassed; silent mode` briefly/over the startup screen. If it gets farther, send the updated `BlipBlop.log`. This source archive has not been compiled or tested on hardware in this environment.
