# PSP startup: bb.scr / uk.dat diagnostic build

## Current failure boundary
The last confirmed message is `InitApp: about to load hi-scores file data/bb.scr`. The call immediately after it is `hi_scores.load(HISCORES_FILE)`. Therefore the first suspect is inside `HiScores::load`, not `uk.dat` and not audio. The prior experiment that skipped the high-score load and then stopped at `uk.dat` means there may be a second shared file-I/O/parser issue, or the apparent stopping point may be misleading; it does not prove `bb.scr` is the only fault.

## Candidate causes and tests included
1. **`fopen()`/relative-path filesystem operation blocks** — log immediately before and after `fopen`.
2. **Open succeeds but seek/metadata operation blocks or fails** — before/after markers around `fseek`, `ftell`, and `rewind`; file length is reported (expected legacy format: 244 bytes).
3. **A read blocks or returns short data** — before/after each score/name read and checksum read, including exact byte counts. Short/truncated data is rejected instead of using uninitialized values.
4. **`fclose()` blocks/fails** — before/after markers and result.
5. **Decrypt arithmetic invokes undefined behavior** — the old code left-shifted a signed integer and cast `char*` to `int*`; replaced with `uint32_t` plus `memcpy` so the transform is defined and alignment/aliasing safe.
6. **Checksum mismatch/corrupt or wrong-version `bb.scr`** — logs stored and calculated checksum, then returns failure so caller can use defaults.
7. **`uk.dat` open/stream construction blocks or fails** — before/after markers around construction and reports `is_open`/`good`.
8. **Text parser blocks on a particular delimiter/read** — every index and text `getline` has a before/after marker and reports lengths/eof/fail flags.
9. **Malformed text index triggers exception or pathological allocation** — replaces `stoi` with checked `strtol`, rejects invalid/negative/out-of-range indices, and logs the offending entry rather than throwing or attempting a huge resize.
10. **End-of-file / truncated final record handling** — parser reports each read state and total accepted entries; stream `bad()` is checked.
11. **The apparent stop is only a logging/output issue** — messages are emitted through the existing PSPSDK debug-screen-backed `debug` stream; no second logger or new logging mechanism is introduced.

## How to interpret the next run
- Last line `about to fopen`: investigate the PSP C runtime/filesystem open call.
- `fopen succeeded` but no `fseek ... returned`: seek is the blocking operation; if seek returns and `ftell` does not, `ftell` is implicated.
- A `about to read ...` line without its matching `... read=N` line identifies the exact `fread` call.
- `decrypt complete` followed by checksum mismatch means the file was read but is invalid/incompatible; it is not a hang in file opening.
- In `loadTxtData`, a `about to getline` without its matching return line identifies the stream operation; an `invalid index token` is a content-format problem rather than a hang.

These are diagnostic source changes; the archive has not been compiled or tested on PSP hardware in this environment.
