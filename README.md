# Blip & Blop for PSP

A PlayStation Portable port of **Blip'n Blop 3**, a 2D side-scrolling shooter
originally made by LOADED Studio in 2002. You play Blip or Blop (one player, or
two players on the original desktop version) and blast through the levels.

This project is forked from [benkaraban/blip-blop](https://github.com/benkaraban/blip-blop),
the open-sourced, SDL2-modernised version of the original game. Credit for the
game and its code goes to the original authors; this fork adapts it to run on
PSP hardware.

The original game data is **not** included in this repository. You need your
own copy of the original assets (see [Game data](#game-data)).

## What is different from the desktop version

- Rendering goes straight through the PSP's GU. The game still simulates in its
  historical 640x480 space and presents a 9/16 scaled frame (360x270, 4:3)
  centred on the 480x272 screen.
- Graphics are converted ahead of time to 9/16-size indexed images (`.gfx`).
- Music is decoded by the PSP's Media Engine through `sceMp3`, so music files
  must be 44.1 kHz MP3.
- High-score names are typed with the Sony on-screen keyboard.
- The HOME button exits cleanly and saves the configuration and high scores.

## Controls

| PSP | In game | In menus |
|---|---|---|
| D-pad / analog stick | Move | Navigate |
| Cross | Jump | Confirm |
| Square | Shoot | |
| Circle | Cow bomb (special attack) | |
| Triangle | | Back / cancel |
| Start | Pause menu, skip cutscenes | |
| HOME | Exit the game (saves first) | |

Entering a high score opens the on-screen keyboard: type up to three letters
and confirm.

## Building

You need a Linux environment with the [PSPDEV](https://pspdev.github.io/)
toolchain (`psp-cmake`) and the PSP builds of SDL2 and SDL2_mixer. On Windows,
use WSL2. The `pspdev/pspdev` Docker image has everything, and it is what the
CI workflow in `.github/workflows/psp.yml` uses.

```sh
tools/build.sh
```

This configures CMake with `psp-cmake` on the first run, builds with every
available core, and produces `build/EBOOT.PBP`, which already contains
`ICON0.png`. Without the wrapper:

```sh
psp-cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
```

## Game data

The game reads its assets from a `data/` folder next to the executable. Create
it from the original files:

1. Put the original assets in `data_orig/` at the root of the repository
   (`.gfx`, `.lft`, `.sfx`, `.mbk`, `.zik`, `.mp3`, `.lvl`, `.rpg`, `.cin`,
   `.scr`, `.lst`, `.cfg`, `uk.dat`, ...).
2. Run the asset converter:

   ```sh
   tools/convert_assets.sh
   ```

   It writes `data/` at the repository root (the old contents are deleted
   first; `data_orig/` is never modified):

   - `.gfx` banks are downscaled to 9/16 with a Lanczos filter and stored as
     indexed P8I images,
   - `.zik` and `.mp3` music is re-encoded to 44.1 kHz / 128 kb/s MP3, keeping
     the file names,
   - everything else (fonts, sound-effect banks, levels, ...) is copied as is.

   The converter is a single C++ file (`tools/assetconv/assetconv.cpp`) that the
   script builds with `g++` the first time. It uses `ffmpeg` from your `PATH`
   if it has `libmp3lame`, and otherwise downloads a static build once
   (this needs `curl` and `xz-utils`).

## Installing on a PSP

Copy these to the Memory Stick, for example in `ms0:/PSP/GAME/BlipBlop/`:

```
EBOOT.PBP
data/
```

The game needs custom firmware (or an emulator such as PPSSPP) to run
homebrew.

## Running through PSPLink (development)

`tools/psplink/run.sh` builds the game as a PRX, serves the staged folder over
USB with `usbhostfs_pc`, and starts it with PSPLink. On WSL2 it attaches the
PSP through `usbipd-win`. Use `--build-only` to build and stage without
launching.

## Repository layout

```
CMakeLists.txt        PSP build (EBOOT.PBP with icon)
ICON0.png             XMB icon (144x80)
src/                  game sources (.cpp, .h), key tables, menus/
tools/build.sh        build wrapper
tools/convert_assets.sh   data_orig/ -> data/
tools/assetconv/      asset converter source
tools/psplink/        PSPLink run/debug scripts
tools/normalize_sfx.py    experimental sound-bank normaliser, not part of the normal flow
.github/workflows/    CI build
MyDX.001              leftover Visual C++ project file from the original code
```

## Credits and license

- Original game: Blip'n Blop 3 by LOADED Studio.
- Source release and SDL2 modernisation:
  [benkaraban/blip-blop](https://github.com/benkaraban/blip-blop). Check that
  repository for the license terms that apply to the code.
- The game assets belong to their original rights holders and are not
  distributed here.
