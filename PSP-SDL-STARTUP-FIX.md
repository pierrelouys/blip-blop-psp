## PSP startup / import-table fix candidate

The uploaded EBOOT.PBP has mismatched import descriptor NID ranges. In its `.lib.stub` table, descriptors for later libraries point into NID ranges already consumed by earlier entries; PPSSPP consequently reports valid-looking NIDs under the wrong library (including controller NIDs under `ThreadManForUser`) and then emits invalid lightweight-mutex calls as SDL worker threads start. That points to broken executable import metadata, not to `data/bb.scr` as the root cause.

The source now uses PSPSDK's normal import-fixup-before-strip sequence: `psp-fixup-imports` runs on the linked, unstripped ELF; `psp-strip` then creates a separate ELF for the PBP. This matches the order in PSPSDK `build.mak`. The upstream CMake helper in some PSPDEV versions does the reverse in Release builds (strip first, then fixup), which is inconsistent with that working makefile sequence.

The game source explicitly relies on SDL2main to supply PSP module metadata, the PSP entry point, main-thread attributes, and the exit callback, so SDL2main is retained in the PSP link line. A workflow check now verifies that entry-point setup and the custom PBP packaging order.

## Validation status

The source ZIP and workflow were checked for consistency and ZIP integrity. This environment does not have the PSPDEV compiler/tools, so a rebuilt EBOOT has not been produced or tested here. The key verification is to run the workflow's PSPDEV build and then check PPSSPP's import warnings on that resulting EBOOT.
