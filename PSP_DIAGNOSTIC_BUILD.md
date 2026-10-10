Blip’n Blop 3 PSP — file-I/O path fix (link fix)

Linker correction: removed the nonexistent `-lpspiofilemgr` dependency. PSPSDK declares the API in `pspiofilemgr.h`, but the corresponding user-mode import stubs are provided by `libpspuser.a`.

Changes in this package:
- Keeps the established PSPSDK debug-screen and BlipBlop.log diagnostic stream.
- Restores normal high-score reads and writes; `data/bb.scr` is not bypassed.
- Does not use `argv[0]` to change directories; instead it skips the directory-listing probe because `sceIoDopen(".")` stalled before `InitApp` on hardware; the actual `sceIoOpen("data/uk.dat")` result is the next useful file-access test.
- Makes the PSP config path perform a real PSPSDK-native `sceIoOpen`/`sceIoClose` check. The PSP version still keeps handheld control defaults rather than importing PC keyboard mappings.
- Replaces `std::ifstream` for the PSP language text bank with PSPSDK-native `sceIoOpen`/`sceIoRead`/`sceIoClose`, logging the open result, read result, byte count, and parse milestones.
- Validates language-record IDs before resizing the text vector, avoiding an uncaught `std::stoi` exception or invalid negative/huge index during startup.
- Leaves the desktop text loading path as the original standard-library implementation.
- Links the PSPSDK `pspuser` import library; its `IoFileMgrForUser` stubs provide the native `sceIoOpen`/`sceIoRead`/`sceIoClose`/`sceIoChdir` calls. No separate `pspiofilemgr` library is required.

Reference implementation: the official PSPSDK `src/samples/kernel/fileio/main.c` demonstrates `sceIoOpen` and `sceIoRead`; PSPSDK declares these calls in `pspiofilemgr.h`.

Verification: ZIP integrity checked. The PSPDEV toolchain is unavailable in this environment, so this archive has not been built with PSPDEV or tested on hardware. The original game `data/` assets are not included and must be supplied alongside EBOOT.PBP.
