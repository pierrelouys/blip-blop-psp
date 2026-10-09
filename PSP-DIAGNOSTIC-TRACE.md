# PSP diagnostic trace build

This source build still skips the opening cinematic on PSP. It adds `BlipBlop_trace.log`, written using PSPSDK `sceIoOpen`/`sceIoWrite`/`sceIoClose` rather than C++ iostreams.

After building and running this version, retrieve **both** `BlipBlop.log` and `BlipBlop_trace.log` from the same directory as the EBOOT (or the current working directory used by the homebrew loader).

The first line of `BlipBlop_trace.log` should be:

`TRACE main: entered main()`

If `BlipBlop_trace.log` is missing or does not contain `TRACE v2`, the newly built EBOOT is probably not the binary being launched, or the PSP's relative working directory is different from where the log is being checked.

The important checkpoints are:

- `TRACE 2`: SDL initialization returned.
- `TRACE 4`: immediately before the FMOD shim call.
- `TRACE 6`: audio initialization section returned.
- `TRACE 8`: configuration loaded.
- `TRACE 11`: `data/uk.dat` loaded.
- `TRACE 16`: `InitApp` completed; the title-menu/game path is next.

This is a diagnostic source package, not a prebuilt or hardware-tested EBOOT.PBP. Use PSPDEV's build workflow to compile it.
