# PSP file-access audit (current Blip & Blop vs supplied SDL2 PSP examples)

## SDL2-PSP-Sample-sdl-2.0.12

- `src/main.c` initializes `SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_AUDIO`
  before attempting to load its sound file.
- It uses `SDL_LoadWAV("Roland-GR-1-Trumpet-C5.wav", ...)` with a relative path.
- `Makefile` creates `EBOOT.PBP`; the WAV is a normal external file, not
  embedded into the PBP.
- It reports failure through `SDL_Log("SDL_LoadWAV failed: %s", SDL_GetError())`.
- It does not call `chdir`, add an `ms0:` prefix, or construct absolute paths.

## Steel-Blossom-PSP-main

- `src/core/Main.cpp` initializes SDL before loading resources.
- `src/core/AssetManager.cpp` opens resources via `Mix_LoadWAV`, `Mix_LoadMUS`,
  and `IMG_Load`.
- The strings are relative paths, for example `assets/screens/bgmusic.ogg`
  and `assets/entities/player/aiko.png`.
- Its PSP CMake branch creates `EBOOT.PBP`; resources are not packed into that
  executable by the shown CMake configuration. Its release layout needs the
  `assets/` directory beside the PBP.
- It does not establish a different working directory or use absolute paths.

## What differs in Blip & Blop

Blip & Blop also uses relative asset strings: `data/uk.dat`, `data/menu.lft`,
`data/inter.gfx`, and others. The strings themselves match the relative-path
convention used by the sample repositories. Unlike their ready-made image/audio
loaders, Blip & Blop parses proprietary text/binary formats using `std::ifstream`;
that is a difference to note, but the supplied examples do not contain a custom
format parser and therefore do not prove that iostreams are the cause of failure.

Two concrete packaging hazards exist in the attached current tree: the PSP branch
in `CMakeLists.txt` executes `return()` immediately after `create_pbp_file`, so
the later general `install(DIRECTORY ./data ...)` rule is skipped in that branch.
Also, the original workflow uploaded only `EBOOT.PBP`, which does not include the
external files it opens. Asset files are not embedded in `EBOOT.PBP`. The relative
paths can only work if `data/` is copied into the application directory beside
the launched PBP.

## Changes in this patch

1. `build-psp.sh` conditionally copies the checkout's `data/` folder into
   `build-psp/data/`, alongside the generated PBP. If the source checkout has no
   `data/`, the helper emits an explicit warning.
2. `.github/workflows/psp-build.yml` now stages `data/` beside `EBOOT.PBP` and
   uploads both paths as one artifact. Previously the workflow uploaded only
   `EBOOT.PBP`, so downloading that artifact alone necessarily omitted the
   external files the code opens as `data/...`.
3. `PSP_PORT_README.md` now tells the user to copy the PBP and staged `data/`
   from the same output directory.
4. `Bug()` and `Warning()` report PSP failures through `SDL_Log`, following the
   error-reporting pattern in the SDL2 PSP sample. Previously `Bug()` only wrote
   to `std::cerr` (and used `"n"` instead of a newline), so the fatal open error
   was not routed through the PSP-specific log/debug path. The PSP startup-failure
   path now performs SDL shutdown and calls `sceKernelExitGame()`, following the
   sample's explicit shutdown pattern.

## Scope and validation limit

No CMake compiler/linker settings, renderer code, game paths, or parsers were
changed. The working examples do not provide evidence for changing resource path
strings to absolute paths or adding a `chdir`, so this patch does neither. The
provided current archive has no game `data/` directory and this environment has
no PSPDEV compiler or target runtime, so the actual asset-open could not be
reproduced against the user's local assets here.
