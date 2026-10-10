# PSP SDL joystick-boundary diagnostic

This archive is a diagnostic iteration, not a verified permanent fix. It is based on the prior timer-bypass source package.

The latest hardware log showed successful file-open/close probes after `GAMECONTROLLER`, after the VIDEO shutdown control test, and after AUDIO. The last complete boundary was `SDL_InitSubSystem(JOYSTICK) returned 0`, followed by a probe that did not show an `open returned` line.

Changes in this archive:

- Keeps the prior `SDL_INIT_TIMER` bypass test.
- Skips the explicit `SDL_INIT_JOYSTICK` call in `Graphics::Init`, while preserving EVENTS, AUDIO, GAMECONTROLLER, and the VIDEO control test.
- Adds per-call markers in `Input::open()` around `SDL_JoystickEventState`, `SDL_NumJoysticks`, `SDL_JoystickOpen`, and `SDL_JoystickName`. This catches a possible later joystick initialization/access boundary after game data has started loading.

Run it on the PSP and report the last `SDL FILEIO PROBE` or `Input::open:` marker. If it reaches the asset-loading messages, include the last asset-loading marker too. Keep the game's required `data/` assets in the PSP package.

The archive passed a ZIP integrity check in this environment. It has not been compiled with PSPDEV or tested on PSP hardware here.
