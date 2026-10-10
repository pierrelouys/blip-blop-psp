# PSP SDL subsystem / file-I/O diagnostic

This is a diagnostic build, not a claimed runtime fix. It is based on the current `Blip_Blop_3_PSP1000_fileio_boundary_probe.zip` and preserves the pre-SDL and post-FMOD probes in `blip_n_blop_3.cpp`.

On PSP, `Graphics::Init()` now calls `SDL_Init(0)`, probes `open("data/bb.scr", O_RDONLY)`, then initializes VIDEO, AUDIO, TIMER, EVENTS, JOYSTICK, and GAMECONTROLLER separately. It performs the same file-open probe after each subsystem. Desktop initialization is unchanged.

Interpret the last visible `SDL FILEIO PROBE` marker:

- `after SDL_Init(0)` succeeds but the log stops at `before SDL_InitSubSystem(VIDEO)`: video initialization itself is hanging.
- A subsystem's `SDL_InitSubSystem(NAME) returned 0` appears, followed by `before open(data/bb.scr)` and no `open returned`: that subsystem's completed initialization correlates with the file-open hang.
- The probe succeeds after a subsystem but the log stops at the next `before SDL_InitSubSystem(NAME)`: that subsystem's initialization itself hangs.
- Every per-subsystem probe succeeds and the original open-after-SDL probe also succeeds: the staged initialization altered the behavior; report that complete trace, as it may provide a workaround as well as a clue.

The debug screen has been observed to split/concatenate chunks of output, so use the marker text rather than visual line breaks as the boundary. Ensure the PSP package still contains the game's real `data/` directory, including `bb.scr`.

This archive has not been built with PSPDEV or tested on hardware in this environment.
