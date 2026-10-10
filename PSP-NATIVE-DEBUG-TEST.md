# PSP native-debug build (based on blackscreen_debug2)

This build deliberately replaces the PSP `std::ofstream` logger with PSPSDK's
`pspDebugScreenPrintData` via a `std::ostream` stream buffer. Desktop builds
continue to write `BlipBlop.log`.

Reason: in `InitApp`, the last line reported is `InitApp: SDL video/runtime
initialized`; the next statement is another write through the same `debug`
stream, before `FSOUND_Init` is called. The stream output itself (or a stale EBOOT)
must be ruled out before attributing the stop to audio initialization. This
build keeps the normal PSP startup/audio path unchanged so the on-screen trace
can show whether execution reaches `FSOUND_Init` and the later setup calls.

The PSP screen output uses the PSPSDK debug API also used in PSPSDK's own
examples. This build is a targeted test; it has not been compiled on a PSPDEV
toolchain or tested on physical PSP hardware in this environment.
