# PSP file-access comparison and focused fix

## What was inspected

- `paper-psp-main`: all 23 files in the supplied archive (17 source/config/documentation files plus screenshots and metadata). Its `src/main.c` initializes SDL2 and runs the game loop. The project contains **no runtime file-open/read calls**, no file-backed resources, and no working-directory setup. It cannot provide a file-loading implementation to copy.
- `SDL2-PSP-Sample-sdl-2.0.12`: all 92 archive files, including the full public SDL2 headers, PSP config header, static `libSDL2.a`, Makefile, README, WAV, and sample source. The runtime sample's asset read is `SDL_LoadWAV(MUS_PATH, ...)`, where `MUS_PATH` is the relative filename `Roland-GR-1-Trumpet-C5.wav`. That WAV is stored in the project root and `Makefile` generates `EBOOT.PBP` in that same root. The SDL2 header in the attachment defines `SDL_LoadWAV(file, ...)` in terms of `SDL_RWFromFile(file, "rb")`. The sample does not call `chdir()` or `SDL_GetBasePath()`.
- The attached Blip & Blop repository: followed startup from `main()` through `InitApp()` and the first `loadTxtData("data/uk.dat")` call, plus the resource-loading helpers and literal/dynamically built paths.

## File-access mismatch found

Blip & Blop keeps paths relative (`data/uk.dat`, `data/menu.lft`, `data/inter.gfx`, and so on), but the PSP entry point did not explicitly ensure its current working directory was the directory containing the launched EBOOT. The PSP build's output is `build-psp/EBOOT.PBP`, while the source tree's resource directory—when present—is `Blip_n_Blop_3/data`. An EBOOT launched with a different current directory cannot resolve `data/...` even if the assets exist elsewhere on the Memory Stick.

The other confusing part was the failure path: `loadTxtData()` returned `false` without printing the failed filename, then `Bug()` wrote to `std::cerr`. On PSP that is not the debug-screen stream used by the existing startup diagnostics, so a missing relative path looked like a silent black screen.

There was also one literal Windows-style asset path in `menu_main.cpp`: `data\bb.sfx`. It is now `data/bb.sfx`, matching the relative slash-style paths used by the SDL2 example.

## Focused changes made

1. **Before `InitApp()` opens any files**, the PSP-only startup code derives the directory from `argv[0]` and calls `chdir()` to that directory. It does not hard-code `ms0:/`, so it can use the launch path supplied for the actual device. It prints the final working directory and reports a failed `chdir()` through the existing PSP debug-screen stream.
2. `loadTxtData()` now logs the exact filename that failed and the current directory before returning `false`.
3. PSP-side `Bug()` and `Warning()` output goes through the same `debug` stream as the native PSP startup trace instead of `std::cerr`.
4. Changed the one literal `data\bb.sfx` path to `data/bb.sfx`.

The CMake/build files, rendering, audio setup, data formats, and game logic were not changed for this file-access pass. I did **not** replace all C++ streams with SDL_RWops: the supplied SDL sample proves `SDL_RWFromFile` for its WAV path, but neither attached example demonstrates that `std::ifstream` is unsupported. The evidence points first to path anchoring/deployment and the invisible failure message, so the patch addresses those directly without rewriting every loader.

## Install layout to match the examples

The installed application directory must contain:

```
ms0:/PSP/GAME/BlipBlop/EBOOT.PBP
ms0:/PSP/GAME/BlipBlop/data/uk.dat
ms0:/PSP/GAME/BlipBlop/data/menu.lft
ms0:/PSP/GAME/BlipBlop/data/inter.gfx
...the rest of the original data/ tree...
```

The full original `data/` directory must be present, not only those example files. After this patch, the debug console prints the directory selected from `argv[0]`; if the first open still fails, `loadTxtData` reports the path it tried and the current directory. That makes the remaining cause observable instead of silently black-screening.

## Verification limits

The attached SDL sample demonstrates the SDL2 relative-file pattern, and source inspection verifies the code changes and path references. This environment has no PSPDEV compiler or PSP runtime, and the uploaded Blip & Blop archive contains no original data assets. Therefore this ZIP is not claimed to be a compiled or hardware-verified fix.
