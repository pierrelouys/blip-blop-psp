# Blip & Blop for PSP

A PSP port of **Blip'n Blop**, the 2002 freeware side-scrolling shooter by LOADED Studio. You pick Blip or Blop and shoot your way through the levels. It is a port of [benkaraban/blip-blop](https://github.com/benkaraban/blip-blop), the open-sourced SDL2 version of the game.

It runs on a real PSP-1000.

![Forest level on a real PSP-1000](img/20261202040550.png)

*A forest level, captured on a real PSP-1000. Blip is at the bottom of the screen among the trees, with giant mushrooms floating overhead, a few more enemies on the ground and light rain falling. The score reads 0004850 at the top left, next to the life ring and a counter.*

![Mushroom tower level on a real PSP-1000](img/20261202040649.png)

*Further on, also on a real PSP-1000. A character in a green helmet says "Finally... Here's their base" in the dialogue bar, with the white mushroom-capped tower in view on the right and rain still falling. The score is 0014730.*

## How it fits on a PSP

The PSP screen is 480x272, so full-size art would be wasted on it, and on a PSP-1000 it would also run the console out of memory. So the original assets are converted ahead of time instead of at run time:

- Graphics are downscaled to 9/16 with a Lanczos filter and stored as 8-bit indexed images. The game still simulates in its original 640x480 space and draws a 360x270 (4:3) frame centred on the screen.
- Music is re-encoded to 44.1 kHz, 128 kb/s MP3 and decoded by the PSP's Media Engine through `sceMp3`, so the main CPU is not spent on it.
- Sound effects, fonts, levels and the rest are copied unchanged.

Other changes from the desktop version: rendering goes straight through the GU instead of SDL's renderer, the CPU runs at a fixed 222/222/111 MHz, high-score names are typed on the Sony on-screen keyboard, and HOME exits cleanly after saving the configuration and high scores.

## Controls

| PSP | In game | In menus |
|---|---|---|
| D-pad / analog stick | Move | Navigate |
| Cross | Jump | Confirm |
| Square | Shoot | |
| Circle | Cow bomb | |
| Triangle | | Back |
| Start | Pause menu | |
| HOME | Exit (saves first) | |

## Logging

File logging is an option in the game's options menu and is off by default. When it is on, the game writes `BlipBlop.log` with timings and memory use, shows an FPS and memory counter in game, and Select toggles a god mode.

## Game data

The game does not run without a `data/` folder next to `EBOOT.PBP`. To make `data/`:

Run `tools/convert_assets.sh` (or just `./build.sh release`, which runs it when `data/` is missing). It builds the converter (`tools/assetconv/assetconv.cpp`) with `g++` on first use and writes `data/`. `data_orig/` is never modified; an existing `data/` is replaced. It uses `ffmpeg` from your `PATH` if that has `libmp3lame`, and otherwise downloads a static build once.

## Building

Needs the [pspdev](https://pspdev.github.io/) toolchain.

```sh
./build.sh            # EBOOT.PBP -> build/EBOOT.PBP
./build.sh release    # EBOOT.PBP and the release folder BLIP_BLOP_PSP_YYYYMMDD/
./build.sh all        # release, then the PSPLink PRX, staged and run through PSPLink
./build.sh psplink    # build and stage the PSPLink folder without launching
./build.sh clean
```

The release folder sits at the repository root and holds `EBOOT.PBP`, `data/`, this project's README, LICENSE and THIRD_PARTY_NOTICES.md. If `data/` is missing, `release`, `all` and `psplink` run the asset converter on `data_orig/` first and package the result. Copy it to `ms0:/PSP/GAME/`.

The PRX is for PSPLink only. It is staged in `BLIP_BLOP_PSP_PSPLINK_YYYYMMDD/` at the repository root (older dated ones are deleted, names never exceed 31 characters), next to a copy of `data/` and the unstripped ELF, and is never part of the release. It is linked from the same objects as the EBOOT, so `all` compiles once. PSPLink scripts and the WSL2 `usbipd` helper live in `tools/psplink/`; the game reads `data/` and writes its log relative to the folder it was launched from, which under PSPLink is `BLIP_BLOP_PSP_PSPLINK_YYYYMMDD/`.

## Repository layout

```
build.sh              build and release script
CMakeLists.txt        PSP build (EBOOT.PBP with icon)
src/                  game sources, menus/
tools/convert_assets.sh, tools/assetconv/   asset converter
tools/psplink/        PSPLink scripts
tools/release/        README and notices that go into the release folder
tools/normalize_sfx.py  experimental sound-bank normaliser, not part of the normal flow
MyDX.001              leftover Visual C++ project file from the original code
```

## Credits

Original game: Blip'n Blop by LOADED Studio. Source release and SDL2 modernisation: [benkaraban/blip-blop](https://github.com/benkaraban/blip-blop). The game assets belong to their original rights holders and are not distributed in this repository. See `LICENSE`.
