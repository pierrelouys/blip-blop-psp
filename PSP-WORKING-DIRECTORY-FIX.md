# PSP working-directory correction

## Observed failure boundary

The latest on-device trace stops at `HiScores::load: about to POSIX open ... path=data/bb.scr`; the statement after `open()` is never printed. Reads, decryption, checksum validation, and text parsing have not been reached.

## Change in this build

PSPSDK's newlib `open()` implementation first calls `__path_absolute()`. For relative names that function appends the input to the libcglue global `__cwd`; `__init_cwd()` only calls `chdir()` when `argv[0]` contains a slash. An SDL2 entry-point wrapper can make relying on that implicit argv-based current-directory setup fragile.

Before `InitApp()` touches any relative paths, this build takes the executable path passed as `argv[0]` by SDL2main, extracts its containing directory, and calls `chdir()` with that explicit PSP path. The previous revision incorrectly called `sceKernelInitFileName()` from a user-mode application: that declaration is part of PSPSDK's `InitForKernel` interface, and this produced a C++-mangled unresolved reference in the link step. The kernel-only call is removed entirely. It logs both the path and the result of `chdir()` via the existing PSPSDK debug-screen stream. If this fails, startup stops with a clear fatal message rather than entering the same unresolved relative-open path.

This fixes the compile failure and keeps the intended current-directory setup rather than adding more trace statements at the file open. Once initialized, the existing relative POSIX/C++ file loads should resolve against the directory containing EBOOT.PBP, including `data/bb.scr`, `data/uk.dat`, and the other game assets.

The PSP link set also adds `pthread` and `pthreadglue`, matching the working Wolf4SDL-PSP SDL2 build's threading libraries.

## What success looks like

The first new startup lines should show the executable filename, its parent directory, and `chdir returned 0`. After that, `HiScores::load` should return from `open()` and log its returned file descriptor. A nonzero `chdir` result narrows the issue to the executable path / directory selection.

Source references: [PSPSDK `cwd.c`](https://github.com/pspdev/pspsdk/blob/master/src/libcglue/cwd.c) and [PSPSDK `glue.c`](https://github.com/pspdev/pspsdk/blob/master/src/libcglue/glue.c).
