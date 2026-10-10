# PSP file-I/O boundary fix

This source variant restores normal hi-score reads and writes. It does not bypass `data/bb.scr`.

Changes:
- The PSP startup code uses `argv[0]` as PSPSDK's reported boot path and attempts to change the current directory to the EBOOT's parent, making relative `data/...` paths stable when the runtime supplies a directory-qualified boot path. The result is logged.
- The PSP config branch performs a real `sceIoOpen`/`sceIoClose` of `data/bb.cfg` for verification, while retaining PSP-specific control defaults instead of applying PC keyboard mappings. Previously, that branch never opened the file at all.
- The PSP language text loader uses PSPSDK-native `sceIoOpen`/`sceIoRead`/`sceIoClose` rather than `std::ifstream`, logs the PSP return code and byte count, and validates each text-record ID before allocating the vector.
- Desktop I/O remains based on the existing standard library APIs.

The PSPDEV APIs `sceIoOpen` and `sceIoRead` are used in the official PSPSDK file-I/O samples. Their user-mode import stubs are part of PSPSDK `libpspuser.a` (`IoFileMgrForUser`); there is no separate `pspiofilemgr` library dependency. This source has not been compiled or run on hardware in this environment.
