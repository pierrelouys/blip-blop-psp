# PSP file-open hang: cause matrix and tests in this diagnostic build

The observed boundary is after SDL and the FMOD compatibility shim initialize, at the first high-score file load. `HiScores::init()` itself performs no file I/O. If skipping that load moves the same symptom to `data/uk.dat`, the two sites share a startup/file-open boundary, but that does not prove a single cause.

This build tests each hypothesis with checkpoints rather than assuming the cause:

| Candidate cause | Test included | How to interpret it |
|---|---|---|
| Relative path / wrong working directory / case mismatch | Open the exact literal `data/bb.scr` and `data/uk.dat` before SDL and at each later stage | A baseline failure is path/package setup; baseline success followed by failure after a stage implicates that stage or its effects. |
| File absent, permissions, invalid PSP path, mounted-device issue | Record the return from POSIX `open`, `fopen`, `std::ifstream`, and `sceIoOpen` on both exact paths | Compare APIs and return values; a missing file should return/fail, not silently hang. |
| PSP POSIX `open`/`close` deadlock | Separate begin/return markers around `open` and `close` | Last `begin` without its matching `returned` identifies the call. |
| C stdio `fopen`/`fclose` deadlock | Separate begin/return markers around both operations | If POSIX open passes but `fopen` does not, suspect libc stdio/reentrancy rather than the file itself. |
| C++ `ifstream` constructor/open/close deadlock | Separate begin/return markers around construction and close | If POSIX and C stdio pass but this stalls, suspect libstdc++ file-stream behavior. |
| PSP-native `sceIoOpen`/`sceIoClose` problem | Separate markers around both PSPSDK I/O calls | Compares the native I/O API against libc and C++ streams. |
| SDL subsystem side effect | Initialize VIDEO, AUDIO, TIMER, EVENTS, JOYSTICK and GAMECONTROLLER individually, running the full open/close matrix after each | The first stage where a previously passing operation stalls narrows the responsible subsystem; `SDL_WasInit` records implicit dependencies. |
| SDL audio init vs FMOD shim (`Mix_Init`, `Mix_OpenAudio`, channels) | Repeat the same matrix immediately after `FSOUND_Init` and after `FSOUND_SetPriority` | If it passes after SDL but fails after `FSOUND_Init`, investigate SDL_mixer/audio-device setup, not hi-score parsing. |
| Earlier startup side effect / memory corruption | Repeat immediately before `HiScores::load`, after `hi_scores.init()` | If file probes pass here but the actual load fails, the issue is specific to the actual call path or state used by `HiScores::load`. |
| Actual `fopen` in `HiScores::load` vs probe | Add function-entry and before/after `fopen` checkpoints, then checkpoints for each `fread` and `fclose` | Distinguishes entry, open, read, and close; read/decryption/checksum cannot explain a stall before `fopen` returns. |
| Actual `ifstream` in `loadTxtData` | Add constructor/open and per-record `getline` checkpoints | Distinguishes opening `uk.dat` from reading/parsing its contents. |
| Corrupt/short file, unexpected record format | The per-read byte counts and per-record lengths/eof state are logged | Only relevant if open returns and execution advances into reads. |
| Storage/device contention or thread/interrupt interaction | Same APIs are retested at each SDL/audio boundary; the first regression point is recorded | If all open APIs fail only after a subsystem, investigate its threads/locks and PSP storage interaction. This build does not claim to prove a kernel-level root cause by itself. |

No finite list can literally cover every hardware/firmware defect, but this matrix covers the plausible application-level causes consistent with the reported boundary. This is a diagnostic build: it intentionally probes file opens and may stop at the first call that blocks, with the last visible `IOPROBE ... begin` line identifying that call.
