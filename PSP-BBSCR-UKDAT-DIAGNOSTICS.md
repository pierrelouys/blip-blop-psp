# PSP startup: bb.scr / uk.dat targeted I/O fix

## Confirmed failure boundary
The last visible message in the latest hardware run was `HiScores::load: about to fopen(rb)`. That line is immediately followed by `fopen(file, "rb")`; the next message is not emitted. The first concrete suspect is therefore the PSP libc `fopen` call (or the filesystem path resolution it enters), not the score decryption, file reads, checksum, or `uk.dat` parser, none of which have been reached yet.

One important nuance: on PSP, `load_BB3_config()` is compiled to call `set_default_config(true)` and return. The message saying configuration was loaded does **not** establish that `fopen` works, because the PSP build deliberately bypasses configuration-file reads.

## Changes in this build

1. **`HiScores::load()` no longer calls `fopen()` on PSP.** It opens `data/bb.scr` using PSPSDK `sceIoOpen()`, then reads the legacy 244-byte data layout using `sceIoRead()`. Every open/read/close call has matching before/after traces. A missing file or a short/error read returns `false`, allowing the existing default-score fallback to run.
2. **PSP score saving also uses `sceIoOpen()`/`sceIoWrite()`**, so the same libc stdio path will not be reintroduced when saving at exit. Partial writes are handled; in-memory scores are decrypted back even if a write fails.
3. **The PSP `uk.dat` loader now uses the same native I/O path.** It reads text in bounded 4 KiB chunks (4 MiB maximum), logs each native read, closes the descriptor, then parses in memory. It handles CRLF and a UTF-8 BOM at the beginning of the file and uses checked index parsing. This also addresses the known next startup boundary if high-score loading is skipped or succeeds.
4. Desktop builds retain their original C stdio / `ifstream` code paths.
5. No new logging system was added; all diagnostics still go through the current `debug` stream backed by PSPSDK's debug screen on PSP.

The native I/O call pattern follows the official PSPSDK API and its file-I/O sample, which use `sceIoOpen`, `sceIoRead`, and `sceIoClose` (API header and sample: https://github.com/pspdev/pspsdk/blob/master/src/user/pspiofilemgr.h and https://github.com/pspdev/pspsdk/blob/master/src/samples/kernel/fileio/main.c).

## Interpreting the next run

- If the log stops at `about to sceIoOpen`, the native PSP open/path resolution itself is where execution stops.
- If `sceIoOpen returned fd=<negative>`, open returned an error instead of hanging; its code is logged and startup proceeds using default scores.
- If open succeeds but a `before sceIoRead` has no matching return, the specific native read call is blocked.
- If score loading reaches its checksum and then the log moves to `loadTxtData`, compare its open/read traces. This separates score-file I/O from text-file I/O.
- If both native file loads finish, subsequent logs should show the next initialization stage; that would confirm progress past the current block, though full gameplay still needs hardware verification.

This is a targeted source change, not a claim that the EBOOT has been compiled or proven fixed on hardware.
