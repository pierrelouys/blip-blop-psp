# Blip & Blop 3 — PSP file-I/O battery diagnostic (safe-stop revision)

This is a diagnostic-only build, not the gameplay build. It does not require controller input. The battery tests multiple file-access APIs at successive SDL lifecycle stages and leaves the result on the PSP debug screen.

## Important safety correction

The earlier battery revision could terminate a worker blocked inside libc/libstdc++/file I/O and then continue into SDL initialization. That can strand a shared runtime or file-manager lock and contaminate later results. This revision **never terminates a timed-out probe thread and immediately stops the entire battery at the first timeout or probe-thread failure**. The output is therefore about the earliest observed failing probe, not a matrix filled by continuing after a potentially poisoned runtime. Power-cycle the PSP before each new run if a timeout occurred.

## What it tests

At each lifecycle point it probes `data/bb.scr`, `./data/bb.scr`, and `data/uk.dat` through POSIX `open/read/close`, PSP-native `sceIoOpen/read/close`, C `fopen/fread/fclose`, C++ `ifstream`, SDL RWops, directory enumeration, and file metadata. Stages include baseline before SDL, `SDL_Init(0)`, TIMER, EVENTS, AUDIO, JOYSTICK, GAMECONTROLLER, VIDEO, FMOD/audio init, window/renderer creation, joystick calls, and shutdown.

Each individual probe runs in a worker with a 350 ms watchdog to keep a blocked call from freezing the main thread. If a worker times out, it is left alone (not terminated), the screen reports the stage/API/phase, and **no additional tests or SDL stages run**. This deliberately trades a completed matrix for trustworthy first-failure data. API errors that return normally are recorded and do not stop the battery.

## Reading the screen

- `.` — test returned successfully.
- `E` — API returned an error.
- `T` — test did not finish before the watchdog. The phase identifies whether it hung in open/stat, read/readdir, or close.
- `X` — PSP worker creation/start failed.
- `-` — test was not run.

`STEP: SDL_Init(0) ENTERING` is written immediately before the call; `RETURN SDL_Init(0) rc=...` is written only after it returns. The stage matrix appears only after the listed stage's probes complete, or immediately after a probe timeout.

## Build

Build with the existing PSPDEV workflow and package the same `data/` directory as the game. Use the ordinary source ZIP when returning to gameplay work. This environment lacks the PSPDEV cross-toolchain, so this archive has not been cross-compiled or hardware-tested.
