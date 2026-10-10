# PSP-1000 link correction

This revision supersedes the previous CMake-library-order patch, which still
produced `psp-fixup-imports: stubs out of order` warnings. The PSP build now uses
`Makefile.psp` and PSPSDK's official `build.mak` rules. The Makefile keeps one
SDL2_mixer pkg-config static dependency closure before a single canonical tail
of PSP system libraries; it filters early copies of PSP SDK libs and C runtime
libs to avoid duplicates.

The PSP CMake path deliberately refuses to produce an EBOOT, while desktop CMake
remains unchanged. CI compiles through `Makefile.psp`, checks import fixup output,
and refuses to upload an EBOOT on any import/NID warning. This correction is not
claimed as runtime-verified until a PSPDEV build has completed with zero import
warnings and the resulting EBOOT runs under PPSSPP/PSP hardware.
