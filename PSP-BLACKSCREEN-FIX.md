# PSP black-screen follow-up

This source update makes the earlier diagnostics actionable. See
`PSP-BLACKSCREEN-ROOT-CAUSE-ANALYSIS.md` for the source analysis and comparison
to the official PSPDEV SDL2 example, SDL's PSP renderer, and PSPSDK startup
macros.

Main changes in the current package:

1. Sets `PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU)` because SDL's
   PSP renderer uses VFPU instructions during `SDL_RenderCopy` command setup.
2. Explicitly sets a 512 KiB main thread stack and `PSP_HEAP_SIZE_KB(-1024)` as
   starting memory settings for the PSP-1000.
3. Writes logs to `ms0:/BlipBlop.log`, not the debug-screen buffer that SDL takes
   over when video initializes.
4. Reports fatal file-load errors through the log, logs SDL base path and tests
   whether the game's first language file is present via both base-relative and
   current-relative paths, catches startup/game exceptions, and guards a failed
   software-surface allocation.

This is a focused diagnostic patch, **not a verified working EBOOT**. Build with
PSPDEV, inspect `ms0:/BlipBlop.log` after a launch, and confirm the original game
resources are installed. The uploaded source archive did not contain `data/`.


## Follow-up from PPSSPP import warnings

The PPSSPP log later showed PSP NIDs associated with the wrong import module names (file-I/O NIDs under `sceDisplay`/`sceGe_user`, and display/controller/GE NIDs under `ThreadManForUser`). See `PSP-IMPORT-TABLE-DIAGNOSIS.md`. This patch reorders PSP system libraries to PSPDEV's canonical relative order and makes CI fail if import fixup reports ordering/NID errors. The fix still needs a fresh PSPDEV build and PPSSPP run.
