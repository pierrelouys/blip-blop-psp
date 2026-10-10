# Blip & Blop PSP: durable startup trace

This package adds a second diagnostic file, `BlipBlop.trace`. Unlike `BlipBlop.log`, the trace opens and closes the file for every checkpoint. It is meant to locate the exact last startup step on the PSP-1000.

## Rebuild carefully

1. Extract this archive and use the project at `bbdebug/vc-projects/Blip_n_Blop_3`.
2. Remove the old `build-psp` directory so CMake cannot reuse old objects.
3. Reconfigure and build with PSPDEV (`psp-cmake -S . -B build-psp -DCMAKE_BUILD_TYPE=Release`, then `cmake --build build-psp --parallel 2`).
4. Copy the newly generated `build-psp/EBOOT.PBP` to the PSP and overwrite the previous one.
5. Delete the old `BlipBlop.trace` before launch, then launch the game and retrieve the new trace.

The new executable's first trace line must be `TRACE_BUILD=PSP_TRACE_20261010_A`. If that exact line is absent, the newly built EBOOT is not the one being run, or the trace file is being read from the wrong working directory.

## Interpreting the last trace line

- `Graphics::Init: immediately before SDL_Init` but no success line: the call itself did not return successfully.
- `Graphics::Init: SDL_Init returned success` but no `DDInitDirectDraw: after Graphics::Init`: inspect return/unwind immediately after SDL initialization.
- `DDInitDirectDraw: returned` but no `InitApp: immediately after SDL video/runtime log write`: the regular `debug` stream insertion may be the point of failure.
- `InitApp: immediately before FSOUND_Init call`: audio initialization is next.
- `fake_fmod: before Mix_Init` or `fake_fmod: before Mix_OpenAudio`: the trace now isolates the audio call.

This is diagnostic-only; it does not skip or change audio initialization.
