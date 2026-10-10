# PSP startup / SDL joystick workaround

Based on `Blip_Blop_3_PSP1000_optional_codec_fix.zip`.

The observed startup log reaches the first high-score file open only after SDL and SDL_mixer initialize. The PSP SDL joystick subsystem is the strongest specific suspect from the subsystem boundary probes; the linked `macosx/SDLMain.m` is a Cocoa/macOS launcher, not the PSP entry point. Its `setupWorkingDirectory` helper is not executed by this PSP CMake target.

This revision makes a code change rather than adding more logging:

- PSP SDL startup requests only VIDEO, AUDIO and EVENTS; it does not explicitly start TIMER, JOYSTICK or GAMECONTROLLER.
- PSP input uses PSPSDK `sceCtrlReadBufferPositive` and maps the physical controls to the game's existing joystick aliases. Desktop SDL joystick behavior is unchanged.
- Audio initialization and high-score loading remain enabled.

This is a targeted workaround for the SDL subsystem interaction, not a claim of a hardware-verified fix. Build with PSPDEV and test the actual EBOOT on hardware.
