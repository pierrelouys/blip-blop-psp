# PSP native-debug-screen test — superseded

This diagnostic variant is no longer used. It routed C++ stream output through
`pspDebugScreenPrintData()` after `SDL_Init(SDL_INIT_VIDEO)`, even though SDL's
PSP video backend owns the display framebuffer. The current source removes
`pspDebugScreenInit()` and `pspDebugScreenPrintData()` from the application path
and writes `debug` output to `BlipBlop.log` instead.

The current renderer/startup corrections are described in
`vc-projects/Blip_n_Blop_3/PSP_SDL2_RENDERER_FIX.md`. PSPDEV cross-compilation and
PSP-1000/PPSSPP runtime verification are still required.
