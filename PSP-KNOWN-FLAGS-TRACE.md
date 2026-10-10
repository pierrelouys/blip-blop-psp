# Known-flags startup trace diagnostic

This diagnostic deliberately restores the original combined SDL subsystem flags:
SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER | SDL_INIT_EVENTS |
SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER. It does not attempt video-only
initialization, because that experiment regressed on the user's PSP.

Build fingerprint: PSP_KNOWN_FLAGS_TRACE_20261010_B

Delete BlipBlop.trace before running. The first trace entry must be the build
fingerprint. If it is absent, the running EBOOT or retrieved trace is stale.
If present, the last trace entry identifies the last completed checkpoint.
This is a diagnostic build and is not claimed to fix the black screen yet.
