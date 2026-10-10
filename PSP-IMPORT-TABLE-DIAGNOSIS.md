# PPSSPP black-screen log: what it proves and the next fix

This report supersedes the earlier VFPU-first guess for the specific EBOOT shown in the user's PPSSPP log.

## 1. Main finding: PSP import NIDs are associated with the wrong modules

The PPSSPP log is not just reporting an unsupported renderer call. It reports NIDs associated with the wrong PSP import-module names:

- `0x810C4BC3`, `0x109F50BC`, and `0x6A638D83` are the `sceIoClose`, `sceIoOpen`, and `sceIoRead` NIDs, but the log lists them under `sceDisplay` and `sceGe_user`.
- `0x984C27E7` (`sceDisplayWaitVblankStart`), `0x6A2774F3` (`sceCtrlInit`), and `0x1F6752AD` (a GE memory API) show up under `ThreadManForUser`.
- Those are distinct PSP modules. Their mixing is strong evidence of malformed/misaligned import metadata, consistent with the custom system-library link order in the port. The PSPSDK fixup tool specifically warns that import stubs can be out of order and instructs developers to fix SDK library order.

This is the most likely reason startup and file I/O are broken. Newlib's `std::ofstream` uses PSP file I/O imports, so the same mismatch can prevent `ms0:/BlipBlop.log` from opening or being written. SDL display/GE/thread calls can also fail before any useful frame is rendered.

## 2. Changes included in this patch

- Reordered the explicit PSP system libraries in both `CMakeLists.txt` and the GitHub Actions rewrite step to match the relative order in PSPDEV's CMake toolchain: `pspdebug`, `pspctrl`, `pspsdk`, `pspaudiolib`, `pspvfpu`, `pspdisplay`, `pspaudio`, `pspgu`, `pspge`, `pspuser` (SDL2/SDL2_mixer and libm precede them).
- Updated CI to start from a clean build directory, save a build log, and refuse to publish an EBOOT if `psp-fixup-imports` reports `stubs out of order`, a missing NID section, or missing module info.
- Improved the file logger: it records which path opened and falls back from `ms0:/BlipBlop.log` to `BlipBlop.log` in the process working directory.
- Confirmed the supplied PPSSPP thread-create line includes attributes `0x80004000`, which includes user mode (`0x80000000`) and VFPU (`0x4000`). So the missing VFPU thread attribute is not the leading explanation for this exact EBOOT.

## 3. The MEMSIZE warning is separate

PSPSDK's `CreatePBP.cmake` documents `MEMSIZE=1` as requesting all memory available on the current model. On PSP-1000 hardware, that still means the PSP-1000's available memory, not a magically expanded 64 MiB. PPSSPP explicitly reports that it ignores the PSP-2000 full-memory request while running in PSP-1000 mode. This warning is not fatal and isn't the best explanation for the blank screen; the flag is retained to avoid arbitrarily reducing a memory-constrained port's heap.

## 4. Where the log should be

The logger first opens `ms0:/BlipBlop.log`. In the PPSSPP installation shown in the submitted log, `ms0:/` maps to the emulator's Memory Stick root, normally:

`C:\Users\Me\Downloads\ppsspp_win\memstick\BlipBlop.log`

It is not automatically next to `EBOOT.PBP`. Since the PPSSPP loader log shows this EBOOT launched from `C:\Users\Me\Downloads\Blip-Blop-PSP1000-EBOOT\EBOOT.PBP`, I recommend installing EBOOT and all original assets in the PPSSPP Memory Stick layout instead of launching it as a loose PBP:

`memstick/PSP/GAME/BlipBlop/EBOOT.PBP`

`memstick/PSP/GAME/BlipBlop/data/uk.dat` (plus the rest of the original `data/` folder)

Launch from PPSSPP's Games list. If file opens fail after the imports are corrected, the next suspect is the relative `data/...` path: all current asset opens use relative paths, so the game's working directory must be the folder containing `data/`.

## 5. The other PPSSPP messages

- `ISO looks bogus, expected CD001 signature`: PPSSPP tried an ISO probe and fell back; an EBOOT homebrew is not an ISO. Not the failure.
- `No DiscID found - generating a fake one`: normal for a homebrew PBP without a disc ID.
- `Game requested full PSP-2000 memory access, ignoring in PSP-1000 mode`: caused by `PARAM.SFO` `MEMSIZE=1`; expected in PSP-1000 emulation and non-fatal by itself.
- `Unknown syscall from known HLE module` with cross-module NIDs: actionable abnormal evidence.

## 6. Verification steps

1. Rebuild from a clean `build-psp/` directory using the updated CMake/workflow.
2. Require `psp-fixup-imports` to complete with no `stubs out of order` or related import/NID errors. The included workflow now fails instead of uploading an EBOOT if those phrases occur in the build output.
3. Boot the *new* PBP and confirm the cross-module unknown-NID warnings are gone. If they persist, capture the verbose link line and full `psp-fixup-imports` output; do not debug the game renderer before import metadata is known good.
4. Locate `BlipBlop.log` at the PPSSPP Memory Stick root. Confirm the initial `[BlipBlop] logger opened:` marker appears.
5. Install the game with its full original `data/` folder in `memstick/PSP/GAME/BlipBlop/` and launch from Games.
6. Only after imports and file paths work, test the rendering path with a minimal PSPDEV SDL2 sample (480×272, flags 0, accelerated renderer, clear, draw a solid rectangle, present). Then bring back the tiled game renderer, file loaders, and audio in that order.

## Validation limits

This is a source/build-configuration correction inferred from the PPSSPP log; it has not been built with PSPDEV or run on PPSSPP/hardware in this environment. It is not a verified working EBOOT. The original game's `data/` assets must still be installed alongside the EBOOT.


## Superseding update (2026-10-10)

The previous fix's CMake link-library reorder did not work: the user's CI still
reported `psp-fixup-imports: stubs out of order`. Do not follow the older CMake
build steps above. The PSP CMake branch now stops intentionally, and the current
path is `vc-projects/Blip_n_Blop_3/Makefile.psp`, which uses PSPSDK `build.mak`
and flattens SDL2_mixer's pkg-config static dependency closure before appending
one final PSP system-library group. This new link path remains unverified until
PSPDEV CI reports no import-fixup warnings.
