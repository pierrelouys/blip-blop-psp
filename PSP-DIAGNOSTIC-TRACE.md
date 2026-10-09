# PSP startup checkpoint build

This build deliberately does **not** use the experimental direct-PSP-I/O tracer from the previous diagnostic package. It uses the existing `BlipBlop.log` stream only, flushing each checkpoint before entering the function being tested.

Expected early log:

1. `InitApp: beginning initialization`
2. `InitApp: before DDInitDirectDraw / SDL_Init`
3. `InitApp: SDL video/runtime initialized`
4. `InitApp: entering FSOUND_Init`

Interpretation:

- If the log stops after item 2, startup is getting stuck inside `DDInitDirectDraw()` / `Graphics::Init()` / `SDL_Init()`.
- If item 3 appears but item 4 does not, inspect the logging/build output because the statements are adjacent; otherwise the next call to investigate is audio initialization.
- This build still skips the opening cinematic on PSP, but the current startup checkpoints occur before `Game::go()`, so the cinematic is not involved in the early hang.

This is a source package, not a prebuilt or hardware-tested `EBOOT.PBP`.
