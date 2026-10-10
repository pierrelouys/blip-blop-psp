# Blip & Blop 3 PSP-1000 black-screen investigation

## Executive summary

The attached repository has at least two independent high-priority problems. The first is a likely renderer crash; the second can cause an intentional early exit that looks exactly like a black screen. They need to be tested separately. This analysis is based on the attached source, not a successful PSP run; this environment has no PSPDEV build toolchain or a PSP/PPSSPP runtime.

## Findings ranked by priority

### 1. Main PSP thread is not marked as VFPU-capable — high-priority likely crash

`vc-projects/Blip_n_Blop_3/blip_n_blop_3.cpp` declares `PSP_MODULE_INFO(...)`, but the original attached repo had no `PSP_MAIN_THREAD_ATTR`, `PSP_MAIN_THREAD_STACK_SIZE_KB`, or `PSP_HEAP_SIZE_KB` anywhere.

This matters to this particular graphics path: the upstream SDL2 PSP renderer contains Allegrex VFPU assembly (`vabs.s`) in `MathAbs()`, and its `PSP_QueueCopy()` calls `MathAbs()` while queuing a texture copy. The first loading-screen `DDFlipV()` in `Game::go()` reaches `SDL_RenderCopy()` through the new six-tile PSP rendering path. PSPSDK's default main-thread attribute is not a guarantee of VFPU context; its module header provides `PSP_MAIN_THREAD_ATTR(...)`, and its sample programs explicitly set thread attributes and heap/stack sizes. See the references below.

**Correction included in this bundle:** explicitly declares `PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU)`, a 512 KiB main-thread stack, and `PSP_HEAP_SIZE_KB(-1024)`. The stack/heap values are conservative starting points, not measured final settings. The VFPU attribute is the key change. If the user's installed SDL2 build has a modified renderer, verify that exact source too.

### 2. PSP logging is switched to the debug screen after SDL takes the display — definite diagnostic defect

The debug screen is initialized in `main()` before `InitApp()`. `InitApp()` immediately calls `DDInitDirectDraw()`, and `Graphics::Init()` invokes `SDL_Init()`. The attached `ben_debug.cpp` routes every log line to `pspDebugScreenPrintData`. Once SDL starts using the PSP display/GE, those writes are not a reliable record of later execution. A log that visually stops at `InitApp: SDL video/runtime initialized` does **not** prove execution hung inside the next statement or at `FSOUND_Init()`.

**Correction included:** PSP `debug` now writes to `ms0:/BlipBlop.log`, independent of SDL's framebuffers. This log should be read after exit. `Bug()` and `Warning()` now write to that same logger rather than relying on `std::cerr` which is normally not visible in an EBOOT launch.

### 3. The attached archive lacks the game data; failed data opens exit silently — definite packaging/runtime risk

There is no `data/` directory anywhere in the attached ZIP. `InitApp()` opens `data/uk.dat` or `data/fr.dat` via `loadTxtData()`. If the open fails, it calls `Bug(...)` and returns `false`; `main()` then returns `-1`. Before this patch, `Bug()` sent the error to `std::cerr` and had a typo (`"n"` rather than a newline), so the player could see only a black screen.

This analysis cannot tell whether your memory stick has separately supplied the original assets. If it does, the relative path remains unverified: the game calls `ifstream("data/uk.dat")`, so the process's current directory must be the directory immediately above `data/`. Other PSP SDL ports often use an explicit prefix; for example SDLPal's PSP configuration defines a PSP-specific `PAL_PREFIX` rather than assuming every process has the expected working directory.

**Correction included:** the durable log records `SDL_GetBasePath()` and probes both the SDL-base-relative asset path and `fopen("data/uk.dat", "rb")` immediately after SDL startup. Ensure the install layout is:

```
ms0:/PSP/GAME/BlipBlop/EBOOT.PBP
ms0:/PSP/GAME/BlipBlop/data/uk.dat
ms0:/PSP/GAME/BlipBlop/data/menu.lft
...the rest of the original data files...
```

If the relative probe fails but the files exist, fix one root-path helper for *all* game file opens; don't patch filenames one at a time.

### 4. Exceptions and surface allocation failures can terminate before an error reaches the user

`SDL_ErrWrap()` throws a `std::runtime_error` if SDL window/renderer creation fails. `main()` previously had no catch around `InitApp()` or `game.go()`. Also, `Graphics::CreateSurface()` passed the return of `SDL_CreateRGBSurface()` directly into `SDL::Surface`, whose constructor calls `SDL_SetSurfaceAlphaMod()` without a null check. An allocation failure can therefore crash instead of producing a useful message.

**Correction included:** exceptions from initialization and the game loop are written into `ms0:/BlipBlop.log`, and the surface allocation is checked before it is wrapped.

### 5. PSP-1000 memory pressure is credible, but not yet proven to be the first failure

The game keeps three 640×480 32-bit software surfaces plus an 840×480 32-bit fallback surface in the usual startup path: approximately 5.3 MB decimal (5.05 MiB) before decoded sprites, fonts, audio, SDL internals and GE allocations. The PSP presenter adds six reusable 256×256×32-bit tiles (1.5 MiB if fully allocated at 32bpp). These allocations are significant on the PSP-1000's 32 MiB main RAM / 2 MiB VRAM baseline. The supplied PSP survival guide makes the same memory distinction; see also the current PSP hardware/build references in the linked sources.

The source has unchecked malloc/read paths in `PictureBank::loadGFX()` and `Fonte::load()`. Those should be hardened after startup has a durable log. Don't jump directly to RGB565: the legacy LGX and blending paths assume 32-bit pixels, and a format change requires a consistent end-to-end refactor.

### 6. `Precache()` contains a bug, but it is not the direct explanation for a black screen

`precache.h` assigns `int len = fseek(f, 0, SEEK_END)`. `fseek()` returns a status code, not the file length; on success it returns 0, so the `if (len > 0)` branch won't run. This means the intended read-through cache never happens. It can make file-loading behaviour different/slower than intended, but it does not explain a renderer crash by itself.

### 7. SDL2 window startup mostly matches the official PSP example; the project-specific presentation path is the riskier divergence

PSPDEV's SDL2 sample uses `SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)`, a 480×272 `SDL_CreateWindow(..., flags=0)`, an accelerated renderer, then a conventional `SDL_RenderClear()` / draw / `SDL_RenderPresent()` loop. The project's 480×272 window with flags `0` is consistent with this. What differs materially is the custom path: software-render a 640×480 image, create six streaming textures, and upload/copy all six every frame. That code should be tested with a tiny standalone SDL-only screen before involving the game's assets or mixer.

The PSP tile path does not clear before drawing. Since the six destinations are intended to cover the entire display, this isn't by itself the best black-screen hypothesis, but a failed texture update or copy returns before `SDL_RenderPresent()`. The new persistent logger should capture those errors.

## Recommended diagnostic order

1. Build and run the included diagnostic version; inspect `ms0:/BlipBlop.log` after exit. Check the `SDL_GetBasePath` and `fopen(data/uk.dat)` lines first.
2. If it reaches the first `SDL_RenderCopy` and crashes, test the VFPU thread-attribute correction. Then build a minimal PSP SDL program based on PSPDEV's sample: initialize video/controller only, draw a solid rectangle, clear and present. Do not load the game or open audio in this test.
3. If the minimal program works, test exactly one 256×256 streaming texture with update + `SDL_RenderCopy`; then two; then all six tiles. Log and check every SDL return code.
4. Once rendering is stable, test the required text/font/resource files with a tiny open/read/close probe, and only then restore `FSOUND_Init()` and cinematic loading.
5. Add explicit size/read/allocation validation to the LGX/font loaders and record free/allocated memory around each asset stage. PSP-1000 is the target baseline, not PSP-2000's larger RAM/VRAM.
6. Confirm the EBOOT on the device is the freshly built PBP, not an older copy. The attached workflow/docs themselves say the current package has not been run on hardware.

## Comparison sources

- PSPDEV SDL2 sample (`main.c.sample`): https://github.com/pspdev/psp-packages/blob/master/sdl2/main.c.sample — standard 480×272 window, accelerated renderer, clear/draw/present loop. citeturn815453search1
- SDL2 PSP renderer source for SDL 2.32.10 (the version shown in the PSP package index): https://fossies.org/linux/SDL2/src/render/psp/SDL_render_psp.c — contains VFPU `vabs.s` inside `MathAbs()`. citeturn507646search4turn507646search2
- PSPSDK `pspmoduleinfo.h`: https://github.com/pspdev/pspsdk/blob/master/src/user/pspmoduleinfo.h — declares main-thread attributes, stack-size and heap-size macros. citeturn815453search0
- PSPSDK MP3 sample: https://github.com/pspdev/pspsdk/blob/master/src/samples/mp3/main.c — a standard sample uses `PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER)` and `PSP_HEAP_SIZE_KB(-1024)`. citeturn815453search4
- SDL2 PSP platform notes: https://wiki.libsdl.org/SDL2/README-psp — official PSP build/toolchain guidance. citeturn731540search1
- SDLPal PSP resource prefix: https://github.com/weimzh/sdlpal/blob/master/common.h — example of a port using a PSP-specific `ms0:/` path prefix. citeturn731540search9

## Validation status

The source and diagnostic path were reviewed and edited, and the ZIP was checked for integrity. There is no PSPDEV compiler, PSP hardware or PPSSPP runtime in this environment, so this is a focused diagnostic patch, **not** a verified fix or a runnable EBOOT. The original `data/` assets were not included in the uploaded repository and are not recreated here.

## Superseding finding from the later PPSSPP log (2026-10-10)

The later runtime log is stronger evidence than the earlier hypothesis about the main thread's VFPU attribute. `sceKernelCreateThread(user_main, ..., priority 0x20, stack 524288, attr 0x80004000)` shows the attribute passed to the main thread includes `THREAD_ATTR_VFPU` (`0x4000`) plus user mode (`0x80000000`). So for this exact diagnostic EBOOT, the missing VFPU attribute is not the leading cause.

The decisive clue is that the loader reports NIDs associated with the wrong import modules: file-I/O NIDs `0x810C4BC3` (sceIoClose), `0x109F50BC` (sceIoOpen), and `0x6A638D83` (sceIoRead) are listed under `sceDisplay`/`sceGe_user`; display/controller/GE NIDs are listed under `ThreadManForUser`. That points at malformed import ordering/fixup caused by the custom PSP library link order. See `PSP-IMPORT-TABLE-DIAGNOSIS.md`; it supersedes the old renderer/VFPU-first ranking for this run.

The earlier claim that `MEMSIZE=1` is a PSP-1000-specific memory setting was inaccurate. PSPDEV documents this as requesting all memory available on the model; PPSSPP explicitly ignores the PSP-2000 extra-memory request in PSP-1000 mode. It is not, by itself, the black-screen cause.
