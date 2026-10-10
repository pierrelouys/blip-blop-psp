# PSP data-file stall: cause inventory and tests in this build

## What the current evidence says

The last confirmed message is `InitApp: about to load hi-scores file data/bb.scr`. The next known operation is `HiScores::load()` opening and reading `data/bb.scr`. In the earlier bypass experiment, startup then stopped at `data/uk.dat`, whose loader is a separate `std::ifstream`/`std::getline` parser. Since two different parsers appear to fail at the same startup phase, do not assume either file is the root cause. The common possibilities include PSP filesystem/stdio behavior, stream read failure handling, malformed/truncated input, or a shared runtime/resource problem.

## Candidate causes and how this build tests them

1. **`fopen` never returns / filesystem call stalls** — `HSLOAD T01` before and `T02` after `fopen` bracket it.
2. **Path is wrong relative to the process working directory** — `T02` reports open success/failure for the exact relative path. An open failure is returned cleanly; it is not treated as a hang.
3. **File exists but is unreadable, truncated, or has an unexpected size** — `T03`–`T06` bracket `fseek`/`ftell`/rewind and report the size; high-score file is expected to be 244 bytes with this build's 32-bit score format.
4. **A particular high-score `fread` stalls or returns short data** — `T07`/`T08` and `T09`/`T10` bracket every score and name read; `T11`/`T12` bracket checksum read.
5. **High-score file is malformed or generated for a different ABI/endianness/int width** — exact size test and checksum comparison (`T15`) identify this; checksum mismatch becomes a clean load failure and defaults are used.
6. **High-score decrypt/checksum logic hangs or corrupts data** — `T13` and `T14` bracket decrypt and checksum calculation; `T15` prints both values.
7. **`fclose` stalls** — `T15` and `T16` bracket it.
8. **C++ stream construction/open stalls for `uk.dat`** — `TXTDATA T01`/`T02` bracket construction/open.
9. **A `std::getline` operation stalls** — `TXTDATA T04`/`T05` bracket each record-id read; `T09`/`T10` bracket each text read.
10. **Stream enters fail/bad state without EOF, causing an infinite loop** — `TXTDATA T05`/`T06` and `T10`/`T11` report and abort on that state rather than spinning.
11. **Malformed, empty, negative, nonnumeric, or absurd record ID** — `TXTDATA T08` reports invalid IDs and rejects them instead of throwing from `stoi` or requesting unbounded resize.
12. **Excessive record ID / memory allocation failure or runaway vector growth** — ID capped at 100000; `TXTDATA T12` caps record count. These limits are diagnostic safety bounds, not claims about the file's intended maximum.
13. **Unexpected EOF / final record without trailing newline** — EOF/fail state and character counts are printed at each `getline`; EOF is handled as a terminal condition.
14. **CRLF, BOM, encoding, or delimiter formatting issue** — byte-preserving binary open plus per-record ID validation should expose the first malformed record. This build does not silently reinterpret arbitrary encodings.
15. **Log output itself hides the true stop point** — PSP build's existing logger uses PSPSDK `pspDebugScreenPrintData`; these labels use that same path. No second logging mechanism is introduced.
16. **Startup hangs after a successful read rather than inside file I/O** — successful completion is explicitly logged as `HSLOAD T16` or `TXTDATA T13`; the existing caller checkpoints then distinguish loader from following startup code.
17. **PSP media/storage transient or filesystem corruption** — bracketed operations and reported read counts can distinguish an open/read failure from later parsing; this build cannot independently validate the Memory Stick filesystem.
18. **PSP C/C++ library incompatibility with stream parsing** — `uk.dat` test keeps `ifstream` but adds fail-state guards. If the trace stops between a before/after pair, the operation is isolated; it is not presumed to be a general library bug in advance.

## How to use

Run this build with the same `data/` directory. Copy the complete visible debug output, especially the final `HSLOAD` or `TXTDATA` marker. The first missing matching `after` marker identifies the exact operation to investigate next. This is diagnostic instrumentation and defensive parsing, not a claim that the underlying hardware/filesystem cause is already known.
