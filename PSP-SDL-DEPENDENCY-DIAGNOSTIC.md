# PSP SDL dependency-boundary diagnostic

This diagnostic build is based on the preceding SDL subsystem file-I/O probe. It changes only `graphics.cpp`'s PSP SDL initialization order and adds one control test.

Test sequence:
1. `SDL_Init(0)` then `open(data/bb.scr)`.
2. Initialize TIMER, EVENTS, AUDIO, JOYSTICK, and GAMECONTROLLER one at a time, probing after each.
3. Initialize VIDEO, then shut VIDEO down before the next open probe. This tests whether file I/O recovers when the PSP SDL video backend (which starts its input polling thread) is stopped.
4. Reinitialize VIDEO for the ordinary application startup path.

Interpretation:
- First failure after TIMER/EVENTS/AUDIO/JOYSTICK/GAMECONTROLLER: the named subsystem or a dependency is the boundary.
- If all preceding probes work, VIDEO init returns, VIDEO shutdown returns, and the open after VIDEO quit works: likely interaction with the active VIDEO subsystem/backend thread; not yet a fix.
- If the post-VIDEO-quit open also does not return: this run does not support a simple active-thread-only explanation. Consider whether output itself is being lost after the SDL transition.
- If shutdown itself stops progressing, report the last `Graphics::Init` marker.

This is diagnostic only. ZIP integrity is checked, but it has not been compiled with PSPDEV or tested on hardware.
