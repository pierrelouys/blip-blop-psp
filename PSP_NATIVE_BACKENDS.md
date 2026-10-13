# PSP-native platform backends

The PSP target does not include SDL2 headers, link SDL2, or link SDL2_mixer.
Desktop builds continue to use the existing SDL2 and SDL2_mixer backends.

## PSP platform services

- Display/presentation: the native GU/GE and display backend in `graphics.cpp`.
- Controller: `sceCtrl` polling in `input.cpp`.
- Timers/delays: `sceKernelGetSystemTimeWide` and `sceKernelDelayThread`.
- Surface storage, pixel conversion, palette handling, blitting, and uncompressed
  BMP decoding: the project-owned implementation in `psp_sdl_compat.cpp`. PSP
  has no system-level SDL-style software-surface object, so this is local CPU
  code. Legacy call sites are source-compatible through compile-time aliases;
  none of those aliases resolve to SDL symbols in the PSP executable.
- Sound effects: PCM WAV decoding plus native `sceAudio` output.
- Music: Sony's `sceMp3` decoder and native audio SRC output.

## Format limitations

The PSP BMP loader accepts uncompressed 8-, 16-, 24-, and 32-bit BMP files; RLE
or other compressed BMP encodings are not handled. WAV effects currently accept
PCM, 8- or 16-bit, mono or stereo. The native music backend supports MP3 streams
(including MP3 data stored with a `.zik` extension); tracker-module playback is
not implemented and returns an unavailable-track result instead of crashing.
These limits are explicit because replacing SDL_mixer does not automatically
provide its optional codecs.

## Build selection

`CMakeLists.txt` selects `psp_sdl_compat.cpp` and `psp_fmod.cpp` only when the
PSP toolchain sets `PSP`. `fake_fmod.cpp` and all SDL package discovery/linking
are desktop-only. The PSP target links the GU, controller, display, audio, MP3,
and utility libraries from PSPSDK.
