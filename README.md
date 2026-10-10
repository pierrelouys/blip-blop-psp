# Blip’n Blop — Sony PSP-1000 port

This is a PSP-oriented SDL2 port of the supplied `Blip_n_Blop_3` source tree. The original game code and its SDL surface compatibility layer are retained; the port adds a PSP build/package path, physical PSP controls, and a presentation path for the PSP-1000’s 480×272 display. The project structure and SDL2/PSP CMake approach are based on the supplied Steel Blossom PSP example.

## Important: game assets are not included

The source ZIP did not contain the original `data/` assets. They are not generated or redistributed by this port. Copy your complete original `data/` directory into this project before launching the game. See [`data/README-assets.md`](data/README-assets.md) for examples of files the game expects.

CI can verify compilation and produce an `EBOOT.PBP` without the original data, but that asset-free package will stop during startup because required game data files are absent.

## Build

Requirements: the PSPDEV toolchain, the PSP SDL2 and SDL2_mixer packages, CMake, and a PSP with custom firmware or PPSSPP for running the output.

The canonical CMake configuration is at the repository root. A compatibility
entry point at `Blip_n_Blop_3/CMakeLists.txt` is also provided for CI scripts
that expect the original source-directory name; both configure the same source
tree and generate the package in the selected build directory.

With a local PSPDEV installation:

```sh
export PSPDEV=/path/to/pspdev
export PATH="$PSPDEV/bin:$PATH"
psp-pacman -Sy --noconfirm
psp-pacman -S --needed --noconfirm sdl2 sdl2-mixer
cmake -S . -B build-psp \
  -DCMAKE_TOOLCHAIN_FILE="$PSPDEV/psp/share/pspdev.cmake" \
  -DCMAKE_BUILD_TYPE=Release \
  -DPSP=ON
cmake --build build-psp --parallel 2
```

The packaged output is written to:

```text
build-psp/PSP/GAME/BLIPBLOP/EBOOT.PBP
build-psp/PSP/GAME/BLIPBLOP/data/
```

The build step copies the contents of this project’s `data/` directory beside `EBOOT.PBP`. Copy your original game data into `data/` before building, or copy it into the generated package directory afterward.

To install, copy the complete `BLIPBLOP` directory into `ms0:/PSP/GAME/` on a PSP memory stick. A PSP-1000 has 32 MB of RAM and 2 MB of VRAM, so test on that model specifically; the port reduces the presentation texture footprint, but the original game’s legacy asset/surface allocations have not yet been profiled on physical hardware. If performance is low, try the PSP VSH CPU clock setting at 333/166 MHz.

## Controls

The default physical controls are bridged into the original keyboard bindings, so existing `data/bb.cfg` key settings can still be used:

| PSP control | Game input |
| --- | --- |
| D-pad / analog nub | Directions and menu navigation |
| Cross | Confirm / fire |
| Circle | Jump |
| Triangle or Square | Super action |
| Start | Escape |
| Select | Backspace |
| L / R trigger | Left / right Shift |

The D-pad is mapped to SDL arrow keys; Cross is also mapped to Enter and the original fire binding. The in-game key configuration screen can still be used where supported by the supplied data files.

## PSP-specific changes

- Uses a 480×272 SDL window on PSP while leaving the original gameplay surfaces at 640×480.
- Scales the 4:3 game image to a centered 363×272 RGB565 presentation surface with black side bars. This preserves the original aspect ratio.
- Reuses one streaming SDL texture between frames instead of allocating and destroying a texture on each flip.
- Initializes SDL before SDL_mixer, bridges PSP controls to the old keyboard-oriented input system, and bounds-checks legacy joystick event indices.
- Makes the legacy FMOD header compatible with PSPDEV’s non-Windows GNU toolchain; the port’s `fake_fmod.cpp` supplies the SDL_mixer-backed compatibility implementation.
- Uses `-O2` for the release target rather than assuming the PSP’s best performance always comes from `-O3`.
- Does not use the Media Engine or experimental VME features; this is a 2D SDL surface game, and the port prioritizes a conventional SDL2 path that can also run under PPSSPP.

## GitHub Actions

`.github/workflows/psp.yml` builds inside `pspdev/pspdev:latest`, installs the PSP SDL2 packages, creates `EBOOT.PBP`, and uploads `build-psp/PSP/GAME/BLIPBLOP/` as the `Blip-Blop-PSP-EBOOT` artifact on pushes, pull requests, and manual workflow dispatches.

## Validation status

Source-level and packaging checks were performed when preparing this archive. This environment did not have PSPDEV, PSP SDL2 development libraries, PPSSPP, or PSP hardware available, so a cross-compile, emulator smoke test, and PSP-1000 performance/memory test could not be performed here. The first run with the real assets should be treated as the necessary runtime validation step.
