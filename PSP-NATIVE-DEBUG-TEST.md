# PSP startup diagnostics (updated)

This build writes `debug` output to `ms0:/BlipBlop.log` on the Memory Stick.
It deliberately does not rely on `pspDebugScreenPrintData` after SDL takes over
the PSP display: renderer swaps can make the debug-screen trace appear to stop
while the program is still running.

The log records the SDL base path, probes both `<SDL base>/data/uk.dat` and the
relative `data/uk.dat` path, records SDL/mixer setup, and catches exceptions from
initialization and the game loop. `Bug()` and `Warning()` report through the same
logger rather than relying on `std::cerr`, which is not normally visible when
an EBOOT is launched from the XMB.

The PSP main thread is now explicitly marked `THREAD_ATTR_USER | THREAD_ATTR_VFPU`
because SDL's PSP renderer uses VFPU instructions while queuing texture copies.
The patch also specifies a 512 KiB thread stack and `PSP_HEAP_SIZE_KB(-1024)` as
initial settings; memory use must still be measured on the PSP-1000.

After launching, inspect `ms0:/BlipBlop.log`. The first thing to check is whether
`fopen(base/data/uk.dat)` and `fopen(relative data/uk.dat)` succeed. This package
still does not include the game's original `data/` assets, and this patch has not
been compiled with PSPDEV or tested on hardware / PPSSPP here.
