# Blip & Blop 3 — PSP file-I/O battery diagnostic

This is a **diagnostic-only build**, not the gameplay build. It runs a timed test matrix, then leaves the final report on the PSP screen. It does not need controller input to finish.

## What it tests

At each lifecycle point it probes the same known files using independent access paths:

- POSIX `open/read/close` on `data/bb.scr`, `./data/bb.scr`, and `data/uk.dat`.
- PSP-native `sceIoOpen/read/close`.
- C stdio `fopen/fread/fclose`.
- C++ `ifstream`.
- SDL `SDL_RWFromFile/SDL_RWread/SDL_RWclose`.
- POSIX `opendir/readdir/closedir` and PSP-native `sceIoDopen/Dread/Dclose`.
- POSIX `stat` and PSP-native `sceIoGetstat`.

Stages are baseline (before SDL), `SDL_Init(0)`, TIMER, EVENTS, AUDIO, JOYSTICK, GAMECONTROLLER, VIDEO, FMOD init, window creation, renderer creation, joystick query/open/close, FMOD close, window teardown, VIDEO shutdown and `SDL_Quit`.

Each API probe runs in a worker thread with a 350 ms watchdog. If a call stalls, the battery records the operation phase and attempts to terminate that worker so remaining tests can run. The baseline open/close is also performed directly on the main thread before SDL. After the live-SDL API matrix is displayed, the battery makes one final, deliberately unguarded `open()` on the main thread (the same context used by `HiScores::load`). If no worker operation timed out, a final main-thread probe is made with live SDL; if that reproduces the hang, the last visible marker is `MAIN THREAD open(data/bb.scr): BEFORE CALL`, with the completed matrix retained above it. The main-thread probe is intentionally skipped if a worker timed out, because terminating a stuck I/O worker could itself leave shared file-manager state uncertain. If open returns but close hangs, the final row shows `MAIN close(fd): BEFORE CALL`.

## Reading the result

The screen is cleared on startup and carries a build timestamp so results cannot be confused with earlier runs. The compact matrix uses:

- `.` — all parts of that API test returned successfully.
- `E` — API returned an error (raw result and `errno` are recorded where relevant).
- `T` — a probe timed out; the report shows its phase (open/stat, read/readdir, close, etc.).
- `X` — PSP worker creation/start failed. If probe-thread setup or cleanup fails, the battery stops starting more worker probes to avoid concurrent access to shared state.

Find the **first row that changes from `.`** for each API family. If POSIX, stdio, C++ streams, SDL RW and PSP-native I/O all first fail at the same SDL lifecycle stage, that points to a shared PSP I/O/runtime interaction. If only one wrapper fails while `sceIo*` remains good, the wrapper/API path becomes the focus. If calls fail only after FMOD or renderer/window setup, that stage is distinct from SDL subsystem startup.

The tests run sequentially; after a timeout, a PSP file-manager lock could affect later API probes in the same process. Therefore, the first timeout row/phase is the primary signal; later `T` entries should be treated as potential cascade effects, not independent proof.

## Build

The PSP CMake target in this archive defines `BLIP_PSP_IO_BATTERY=1`, which routes startup into the test harness. Build it with the same PSPDEV workflow as the previous EBOOT. Use the normal source ZIP, not this diagnostic ZIP, when returning to gameplay work.

**Note:** this environment does not have the PSPDEV toolchain installed, so the archive is source-patched and ZIP-validated, but not cross-compiled or hardware-tested here.
