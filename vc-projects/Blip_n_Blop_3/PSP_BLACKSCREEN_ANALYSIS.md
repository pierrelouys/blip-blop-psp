# PSP black-screen analysis and focused fix

## What the supplied code shows

- `InitApp()` calls `SDL_Init()` before loading `data/bb.cfg` and `data/uk.dat`, but does not create the SDL window/renderer until later. Any early file-open failure therefore happens on a black screen.
- `Bug()` writes only to `std::cerr` on PSP. The submitted PSP debug stream used the PSPSDK debug screen, but SDL video initialization takes over that display; this is not a reliable post-`SDL_Init()` diagnostic channel.
- The PSP entry point never set the working directory. The game uses relative paths (`data/uk.dat`, `data/menu.lft`, etc.), so launch-directory assumptions can make all asset opens fail even when the assets are installed next to `EBOOT.PBP`.
- `Graphics::SetGfxMode()` logged renderer creation failure and then passed a null renderer to SDL functions, which could crash rather than fail clearly.

## Focused changes

1. On PSP, derive the application directory from `argv[0]` when it includes a path and `chdir()` there before any relative file access. If the loader supplies only `EBOOT.PBP`, the existing working directory is retained.
2. The PSP debug stream now writes to `BlipBlop.log` as well as the PSPSDK debug screen, flushing each write so startup failures remain observable after SDL takes over the display. The log is created after the working-directory adjustment.
3. Renderer creation failure now throws with SDL's error rather than dereferencing a null renderer.

## Comparison with the referenced SDL2 PSP examples

The PSPDEV SDL2 sample initializes SDL, creates a 480x272 window with flags `0`, creates an accelerated SDL renderer, polls events, and presents frames with `SDL_RenderPresent()`. This project should use those same SDL2 lifecycle assumptions and not depend on desktop window/fullscreen behavior. The supplied game is more complex because it draws into a legacy 640x480 software surface, so the frame-upload code is game-specific; it is not copied from either simple sample.

References: [PSPDEV SDL2 sample](https://github.com/pspdev/psp-packages/blob/master/sdl2/main.c.sample), [joel16 SDL2-PSP-Sample](https://github.com/joel16/SDL2-PSP-Sample), [paper-psp](https://github.com/jeromeberg/paper-psp).

## Verification

This is a source-level diagnosis. The PSPDEV compiler/runtime and a PSP/PPSSPP session are not available here, so the resulting build has not been claimed as tested. Check `BlipBlop.log` from the app directory after the next run; the final `InitApp:` line should identify the first failing stage.
