# Blip'n Blop — PSP-1000 port

This repository adapts the supplied SDL2-based Blip'n Blop source tree for a
PSP homebrew build. The project layout and `create_pbp_file()` flow are based
on the supplied working Steel Blossom PSP SDL2 project.

## Status and important caveat

This is a **porting/build integration**, not a claim that the game has already
been compiled or tested on a PSP. The source archive did not include the game's
`data/` directory, and no PSP toolchain/emulator is available in this workspace
to verify the final binary. The first CI run is expected to expose any remaining
toolchain/source compatibility issues.

## Required game assets

The supplied source archive contained no game assets. Copy the original game's
`data/` directory into this repository's `src/data/` (or adjust the runtime
paths if your asset pack uses a different layout) before running the game.
The game loads relative paths such as `data/uk.dat`, `data/bb.cfg`, and other
data files. Keep the original asset directory structure intact. Assets are
intentionally not included in this port ZIP.

## Build with PSPSDK

Use a PSPDEV/PSPSDK environment with the PSP SDL2 and SDL2_mixer packages installed.
The official PSPDEV CMake toolchain in current images is `pspdev.cmake` (not
`psp.cmake`). Install the PSP SDL dependencies first:

```sh
psp-pacman -Sy --noconfirm sdl2 sdl2-mixer
```

The included GitHub Actions workflow performs this dependency installation
automatically before configuring the project.

```sh
cmake -S . -B build \
  -DCMAKE_TOOLCHAIN_FILE="$PSPDEV/psp/share/pspdev.cmake" \
  -DPSP=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
```

Expected output: `build/EBOOT.PBP`. Install the resulting homebrew folder under
`ms0:/PSP/GAME/BlipBlop/` on a PSP with custom firmware.

## Controls / PSP-1000

The original input layer was written around SDL keyboard input and desktop
joysticks. On PSP, use the SDL PSP backend's controller/joystick input support;
the game's original keyboard aliases may need explicit PSP button translation
if the SDL port doesn't expose those buttons as the expected keyboard events.
This is listed as a porting validation item rather than claiming untested input
mapping is complete.

## PSP-1000 performance notes

- Target the PSP-1000's 32 MB main RAM and 2 MB VRAM; avoid assuming PSP-2000+
  memory capacities.
- Keep the SDL2 path as the initial backend, matching the supplied reference
  project. Profile on hardware before attempting a GU rewrite.
- Avoid adding Media Engine/VME work unless a substantial asynchronous workload
  is measured; this game is primarily a 2D SDL surface/rendering port.
- `-O2` is the initial compiler setting; benchmark alternatives on hardware
  rather than assuming `-O3` or `-Os` is faster.
- Texture swizzling / CLUT formats are not applied blindly because the supplied
  renderer uses SDL surfaces and asset loading, not a custom PSP texture cache.

## CI

`.github/workflows/psp.yml` configures and builds the PSP target in the PSPDEV
container and uploads `EBOOT.PBP` as a workflow artifact. CI will also validate
that the output file exists. It does not bundle the proprietary/user-supplied
game assets.

## Source

The C++ source files are from the user-provided `vc-projects.zip` archive,
under `Blip_n_Blop_3`, including the existing SDL2 compatibility renderer.
