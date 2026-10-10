# Blip & Blop — PSP-1000 source port

This tree contains a PSP-targeted SDL2 port of the supplied C++ game. It is
intended for PSPDEV and the SDL2/SDL2_mixer PSP packages. The render surface and
game logic remain 640×480; the PSP SDL2 renderer presents that frame at the
native 480×272 display size. This avoids reworking the many fixed 640/480 world
coordinates in the legacy game, at the cost of some aspect-ratio distortion.

## What changed for PSP-1000

- Added a PSPDEV CMake path that generates `EBOOT.PBP` and explicitly uses
  `MEMSIZE=1` (the PSP-1000 baseline, not the later models' extra memory).
- Reused streaming textures instead of creating and destroying a full frame
  texture on every frame. The PSP path splits the 640×480 game surface into six
  256×256-or-smaller source tiles, avoiding a single texture wider than the PSP
  GE can handle. Tiles are uploaded and composited at 480×272; the desktop path
  uses one streaming texture with a compatibility fallback.
- Initializes SDL before the SDL_mixer-backed legacy audio shim, tries PSP
  renderer modes in descending order of preference, and initializes only the
  needed SDL subsystems on PSP.
- Maps the PSP D-pad/analog stick and face buttons to the game's existing input
  aliases; Cross/Start also serve as Return/Escape in menus and pause.
- Made audio initialization tolerant of optional codecs absent from a given
  SDL2_mixer build, while preserving SFX audio if the device can open.
- Uses `-O2 -G0` as a conservative starting point and deliberately keeps PSP
  import/NID sections intact for `psp-fixup-imports`; measure other flags on hardware.

The renderer is still a software-surface compositor upstream of SDL2: sprites
are blitted into a 32-bit 640×480 surface, then uploaded as six tiled chunks on
the PSP. The legacy LGX decoder and half-tone routines explicitly write 32-bit
pixels, so changing all surfaces to RGB565 without a wider renderer/data-path
refactor would corrupt the output. Per the supplied optimisation guide, the port avoids custom Media
Engine code (which would introduce asynchronous pipeline/PPSSPP compatibility
risk) and does not add unmeasured VFPU/GE micro-optimisations.

## Build prerequisites

Install a current PSPDEV toolchain and its library packages. On an existing
PSPDEV installation:

```sh
export PSPDEV="$HOME/pspdev"       # adjust to your installation
export PATH="$PSPDEV/bin:$PATH"
psp-pacman -Sy
psp-pacman -S --needed sdl2 sdl2-mixer
```

From this `Blip_n_Blop_3` directory, configure/build with the official PSPDEV
CMake toolchain wrapper:

```sh
psp-cmake -S . -B build-psp -DCMAKE_BUILD_TYPE=Release
cmake --build build-psp --parallel
```

If your PSPDEV installation does not provide `psp-cmake`, use the toolchain
file directly:

```sh
cmake -S . -B build-psp \
  -DCMAKE_TOOLCHAIN_FILE="$PSPDEV/psp/share/pspdev.cmake" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build-psp --parallel
```

A successful PSPDEV build emits `build-psp/EBOOT.PBP`. The supplied
`build-psp.sh` stages your local `data/` directory as `build-psp/data/` if it
exists. Copy **both** `EBOOT.PBP` and `data/` from that same output folder into
the same folder on the Memory Stick, for example:

```
ms0:/PSP/GAME/BlipBlop/EBOOT.PBP
ms0:/PSP/GAME/BlipBlop/data/...
```

This matches the attached SDL2 PSP examples: the SDL sample loads its WAV file
beside the PBP, while Steel Blossom refers to a relative `assets/` directory
beside the PBP. Blip & Blop's equivalent is `data/`; copying only `EBOOT.PBP`
leaves all `data/...` paths unresolved. Then run it from the PSP Game menu or
PPSSPP for a first functional check.

## Required original game data (not included in the supplied archive)

The uploaded ZIP contains C++ headers/sources and the level-editor project, but
no `Blip_n_Blop_3/data/` directory. The game cannot reach its menu without the
original game resources. At minimum, startup references files including:

- `data/uk.dat` (or `data/fr.dat`, depending on language)
- `data/menu.lft`, `data/menus.lft`, `data/cool.lft`, `data/rpg.lft`
- `data/inter.gfx`, `data/inter.mbk`, `data/interl.mbk`

Gameplay and cinematics reference many more `.gfx`, `.mbk`, `.lvl`, `.cin`,
`.lft`, `.sfx`, `.lst`, `.cfg`, and score/resource files. Supply the original
assets into `data/` before expecting a playable build. They have not been
fabricated or replaced with empty placeholders here.

## Controls

- D-pad or analog stick: move / navigate menus
- Cross: fire / confirm
- Circle: jump
- Square: special action
- Start: pause / back (Escape)

The PSP is treated as a single-player target; the PC's two-keyboard-player
layout is not a practical fit for the handheld controls.

## Test status / known limits

- Source/build configuration was prepared for the PSPDEV SDL2 toolchain.
- This environment did not have `psp-gcc`, PSPDEV CMake helpers, or PSP SDL2
  development libraries installed, so an `EBOOT.PBP` could not be compiled here.
- No asset directory was present in the uploaded ZIP, so runtime/playability and
  memory use with the original levels cannot be verified here.
- Actual PSP-1000 memory headroom depends on the size and count of decoded `.gfx`
  assets and should be measured on hardware. The port intentionally does not
  assume PSP-2000+ RAM/VRAM.
