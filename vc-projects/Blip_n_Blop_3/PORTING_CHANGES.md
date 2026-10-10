# PSP-1000 porting change log

The port is targeted at the PSP-1000 through PSPDEV + its SDL2 / SDL2_mixer
packages. This file records the main source changes from the supplied archive.

- `CMakeLists.txt`: adds a PSPDEV configuration path and PBP generation with
  `MEMSIZE=1` (all memory available on the current hardware); avoids section
  garbage collection so PSP import/NID metadata remains available to
  `psp-fixup-imports`; leaves the native desktop path available. The latest
  PPSSPP log led to a further fix aligning PSP system libraries to PSPDEV's
  canonical order.
- `graphics.cpp`, `graphics.h`: initializes only the SDL subsystems needed on PSP,
  uses the native 480×272 screen, reuses frame textures and tiles the legacy
  640×480 32-bit software frame into six 256×256 GE-safe textures on PSP.
- `input.cpp`, `config.cpp`: bounds joystick handling, maps SDL2 PSP button IDs,
  D-pad and analog axis state into the game's legacy input aliases, and selects
  handheld defaults instead of PC keyboard bindings.
- `fake_fmod.cpp`, `music_bank.h`: makes WAV disk-vs-memory loading match the
  legacy API, makes SDL_mixer initialization/shutdown idempotent, supports music
  modules via `Mix_Music`, tolerates optional codecs, and fixes loop selection.
- `blip_n_blop_3.cpp`: initializes SDL before opening the SDL_mixer audio device.
- `build-psp.sh`, `PSP_PORT_README.md`: add a reproducible PSPDEV build helper,
  controller map, deployment layout, asset requirements and test limitations.

## PSP optimization choices

The game is a 2D legacy software-surface renderer, so changing all surfaces to
RGB565 would invalidate code that writes 32-bit pixels directly. The port keeps
that path compatible and limits new work by reusing the uploaded frame tiles.
It does not add Media Engine code, scratchpad tricks, VFPU assembly or custom GE
micro-optimizations without profiling evidence. The 32 MiB PSP-1000 and its
2 MiB VRAM are the baseline; measured runtime memory use still needs checking on
a PSP-1000 with the complete original assets.

## Not included / not verified

The provided source archive has no `Blip_n_Blop_3/data/` resource directory.
The proprietary/original game assets are not synthesized by this port. The
current environment also lacks PSPDEV, so no `EBOOT.PBP` was generated or tested
on hardware/PPSSPP. Follow `PSP_PORT_README.md` after installing PSPDEV and
supplying the original `data/` files.
