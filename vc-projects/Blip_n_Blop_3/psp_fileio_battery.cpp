#include "fmod.h"

#include <SDL2/SDL.h>
#include <pspdebug.h>
#include <pspiofilemgr.h>
#include <pspthreadman.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <ios>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#ifndef O_BINARY
#define O_BINARY 0
#endif

namespace {

// This diagnostic deliberately uses PSP kernel threads for file probes. A
// watchdog can then mark an individual operation as stuck and continue the
// remaining probes instead of hanging the entire diagnostic at the first open.
// All probes are sequential; no worker writes to the screen.

enum class ProbeApi : int {
    PosixBB,
    PosixDotBB,
    PosixText,
    SceIoBB,
    StdioBB,
    IstreamBB,
    SdlRwBB,
    PosixDirectory,
    SceIoDirectory,
    PosixStat,
    SceIoStat,
    Count
};

struct ProbeJob {
    volatile int done;
    volatile int phase;
    volatile int timedOut;
    int status;          // 0=success, 1=API returned an error, 2=worker failure
    long apiValue;       // last return value, file handle, or byte count
    int errorValue;      // errno for POSIX/libc/SDL operations
    ProbeApi api;
    const char* path;
};

struct ProbeResult {
    char code;           // '.'=success, 'E'=returned error, 'T'=timeout, 'X'=thread error
    int phase;
    long apiValue;
    int errorValue;
    int cleanupCode;
};

struct StageResult {
    char name[16];
    int initResult;
    int extraResult;
    int extraResult2;
    int wasInit;
    ProbeResult probes[static_cast<int>(ProbeApi::Count)];
};

constexpr int kApiCount = static_cast<int>(ProbeApi::Count);
constexpr int kStageMax = 20;
constexpr unsigned int kProbeTimeoutUs = 350000;
constexpr unsigned int kPollSliceUs = 10000;
constexpr int kPollCount = static_cast<int>(kProbeTimeoutUs / kPollSliceUs);

StageResult gStages[kStageMax];
int gStageCount = 0;
ProbeJob gJob{};
bool gAbortProbes = false;
bool gAnyTimeout = false;
int gMainOpenResult = -999;
int gMainOpenErrno = 0;
int gMainCloseResult = -999;
bool gMainThreadProbeRan = false;

const char* apiName(ProbeApi api) {
    switch (api) {
        case ProbeApi::PosixBB: return "POSIX-open-bb.scr";
        case ProbeApi::PosixDotBB: return "POSIX-open-./data";
        case ProbeApi::PosixText: return "POSIX-open-uk.dat";
        case ProbeApi::SceIoBB: return "sceIo-open-bb.scr";
        case ProbeApi::StdioBB: return "fopen-bb.scr";
        case ProbeApi::IstreamBB: return "ifstream-bb.scr";
        case ProbeApi::SdlRwBB: return "SDL_RW-bb.scr";
        case ProbeApi::PosixDirectory: return "opendir-data";
        case ProbeApi::SceIoDirectory: return "sceIoDopen-data";
        case ProbeApi::PosixStat: return "stat-bb.scr";
        case ProbeApi::SceIoStat: return "sceIoGetstat-bb.scr";
        default: return "unknown";
    }
}

char apiCode(ProbeApi api) {
    switch (api) {
        case ProbeApi::PosixBB: return 'P';
        case ProbeApi::PosixDotBB: return '.';
        case ProbeApi::PosixText: return 'U';
        case ProbeApi::SceIoBB: return 'I';
        case ProbeApi::StdioBB: return 'F';
        case ProbeApi::IstreamBB: return 'C';
        case ProbeApi::SdlRwBB: return 'R';
        case ProbeApi::PosixDirectory: return 'D';
        case ProbeApi::SceIoDirectory: return 'd';
        case ProbeApi::PosixStat: return 'S';
        case ProbeApi::SceIoStat: return 's';
        default: return '?';
    }
}

const char* phaseName(int p) {
    switch (p) {
        case 1: return "OPEN/STAT";
        case 2: return "OPEN-RET";
        case 3: return "READ";
        case 4: return "READ-RET";
        case 5: return "CLOSE";
        case 6: return "CLOSE-RET";
        case 7: return "DOPEN";
        case 8: return "DOPEN-RET";
        case 9: return "DREAD";
        case 10: return "DREAD-RET";
        default: return "?";
    }
}

static void markStep(const char* step) {
    pspDebugScreenSetXY(0, 1);
    pspDebugScreenPrintf("STEP: %-58s\n", step);
}

static void finishJob(ProbeJob* j, int status, long apiValue, int errorValue) {
    j->status = status;
    j->apiValue = apiValue;
    j->errorValue = errorValue;
    j->done = 1;
}

static int probeWorker(SceSize, void* argp) {
    ProbeJob* j = nullptr;
    if (argp && sizeof(j) <= sizeof(void*)) {
        memcpy(&j, argp, sizeof(j));
    }
    if (!j) return -1;

    const char* path = j->path;
    int status = 0;
    long value = 0;
    int savedErrno = 0;
    char byte = 0;

    switch (j->api) {
        case ProbeApi::PosixBB:
        case ProbeApi::PosixDotBB:
        case ProbeApi::PosixText: {
            j->phase = 1;
            errno = 0;
            const int fd = ::open(path, O_RDONLY | O_BINARY);
            savedErrno = errno;
            value = fd;
            j->phase = 2;
            if (fd < 0) { status = 1; break; }
            j->phase = 3;
            errno = 0;
            const ssize_t got = ::read(fd, &byte, 1);
            savedErrno = errno;
            value = static_cast<long>(got);
            j->phase = 4;
            if (got < 0) status = 1;
            j->phase = 5;
            errno = 0;
            const int cr = ::close(fd);
            if (cr < 0) { status = 1; savedErrno = errno; }
            value = cr;
            j->phase = 6;
            break;
        }
        case ProbeApi::SceIoBB: {
            j->phase = 1;
            const SceUID fd = sceIoOpen(path, PSP_O_RDONLY, 0);
            value = fd;
            j->phase = 2;
            if (fd < 0) { status = 1; break; }
            j->phase = 3;
            const int got = sceIoRead(fd, &byte, 1);
            value = got;
            j->phase = 4;
            if (got < 0) status = 1;
            j->phase = 5;
            const int cr = sceIoClose(fd);
            value = cr;
            j->phase = 6;
            if (cr < 0) status = 1;
            break;
        }
        case ProbeApi::StdioBB: {
            j->phase = 1;
            errno = 0;
            FILE* f = fopen(path, "rb");
            savedErrno = errno;
            j->phase = 2;
            if (!f) { status = 1; break; }
            j->phase = 3;
            errno = 0;
            const size_t got = fread(&byte, 1, 1, f);
            savedErrno = errno;
            value = static_cast<long>(got);
            j->phase = 4;
            if (ferror(f)) status = 1;
            j->phase = 5;
            errno = 0;
            const int cr = fclose(f);
            if (cr != 0) { status = 1; savedErrno = errno; }
            value = cr;
            j->phase = 6;
            break;
        }
        case ProbeApi::IstreamBB: {
            j->phase = 1;
            std::ifstream f(path, std::ios::in | std::ios::binary);
            j->phase = 2;
            if (!f.is_open()) { status = 1; break; }
            j->phase = 3;
            f.read(&byte, 1);
            value = static_cast<long>(f.gcount());
            j->phase = 4;
            if (f.bad()) status = 1;
            j->phase = 5;
            f.close();
            j->phase = 6;
            if (f.fail() && !f.eof()) status = 1;
            break;
        }
        case ProbeApi::SdlRwBB: {
            j->phase = 1;
            errno = 0;
            SDL_RWops* rw = SDL_RWFromFile(path, "rb");
            savedErrno = errno;
            j->phase = 2;
            if (!rw) { status = 1; break; }
            j->phase = 3;
            const Sint64 fileSize = SDL_RWsize(rw);
            const size_t got = SDL_RWread(rw, &byte, 1, 1);
            value = static_cast<long>(got);
            j->phase = 4;
            if (fileSize < 0 || (fileSize > 0 && got == 0)) status = 1;
            j->phase = 5;
            const int cr = SDL_RWclose(rw);
            value = cr;
            j->phase = 6;
            if (cr < 0) status = 1;
            break;
        }
        case ProbeApi::PosixDirectory: {
            j->phase = 7;
            errno = 0;
            DIR* d = opendir(path);
            savedErrno = errno;
            j->phase = 8;
            if (!d) { status = 1; value = -1; break; }
            j->phase = 9;
            errno = 0;
            struct dirent* ent = readdir(d);
            savedErrno = errno;
            value = ent ? 1 : 0;
            j->phase = 10;
            if (!ent && savedErrno != 0) status = 1;
            j->phase = 5;
            const int cr = closedir(d);
            j->phase = 6;
            if (cr != 0) { status = 1; savedErrno = errno; }
            value = cr;
            break;
        }
        case ProbeApi::SceIoDirectory: {
            j->phase = 7;
            const SceUID d = sceIoDopen(path);
            value = d;
            j->phase = 8;
            if (d < 0) { status = 1; break; }
            SceIoDirent ent;
            memset(&ent, 0, sizeof(ent));
            j->phase = 9;
            const int count = sceIoDread(d, &ent);
            value = count;
            j->phase = 10;
            if (count < 0) status = 1;
            j->phase = 5;
            const int cr = sceIoDclose(d);
            value = cr;
            j->phase = 6;
            if (cr < 0) status = 1;
            break;
        }
        case ProbeApi::PosixStat: {
            j->phase = 1;
            errno = 0;
            struct stat st;
            const int rc = ::stat(path, &st);
            savedErrno = errno;
            value = rc;
            j->phase = 2;
            if (rc != 0) status = 1;
            else value = static_cast<long>(st.st_size);
            break;
        }
        case ProbeApi::SceIoStat: {
            j->phase = 1;
            SceIoStat st;
            memset(&st, 0, sizeof(st));
            const int rc = sceIoGetstat(path, &st);
            value = rc;
            j->phase = 2;
            if (rc < 0) status = 1;
            break;
        }
        default:
            status = 1;
            break;
    }

    finishJob(j, status, value, savedErrno);
    return 0;
}

static const char* pathFor(ProbeApi api) {
    switch (api) {
        case ProbeApi::PosixBB:
        case ProbeApi::SceIoBB:
        case ProbeApi::StdioBB:
        case ProbeApi::IstreamBB:
        case ProbeApi::SdlRwBB:
        case ProbeApi::PosixStat:
        case ProbeApi::SceIoStat:
            return "data/bb.scr";
        case ProbeApi::PosixDotBB:
            return "./data/bb.scr";
        case ProbeApi::PosixText:
            return "data/uk.dat";
        case ProbeApi::PosixDirectory:
        case ProbeApi::SceIoDirectory:
            return "data";
        default:
            return "data/bb.scr";
    }
}

static ProbeResult runOne(ProbeApi api) {
    ProbeResult result{};
    result.code = 'X';
    result.phase = 0;
    result.apiValue = 0;
    result.errorValue = 0;
    result.cleanupCode = 0;

    if (gAbortProbes) {
        result.code = '-';
        return result;
    }

    memset(&gJob, 0, sizeof(gJob));
    gJob.api = api;
    gJob.path = pathFor(api);

    SceUID tid = sceKernelCreateThread("bb3_io_probe", probeWorker, 0x30,
                                       0x6000, PSP_THREAD_ATTR_USER, nullptr);
    if (tid < 0) {
        result.code = 'X';
        result.apiValue = tid;
        gAbortProbes = true;
        return result;
    }

    ProbeJob* arg = &gJob;
    const int startRc = sceKernelStartThread(tid, sizeof(arg), &arg);
    if (startRc < 0) {
        result.code = 'X';
        result.apiValue = startRc;
        result.cleanupCode = sceKernelTerminateDeleteThread(tid);
        gAbortProbes = true;
        return result;
    }

    int i = 0;
    for (; i < kPollCount && !gJob.done; ++i) {
        sceKernelDelayThread(kPollSliceUs);
    }

    if (!gJob.done) {
        // Recheck after the final sleep to avoid calling a just-completed probe
        // a timeout merely because it finished at the watchdog boundary.
        if (gJob.done) {
            sceKernelWaitThreadEnd(tid, nullptr);
            sceKernelDeleteThread(tid);
        } else {
            result.code = 'T';
            gAnyTimeout = true;
            result.phase = gJob.phase;
            result.apiValue = gJob.apiValue;
            result.errorValue = gJob.errorValue;
            // IMPORTANT: do NOT terminate a thread blocked in libc/libstdc++/I/O.
            // Killing it can strand a shared runtime or file-manager lock and make
            // later SDL_Init/file probes hang for reasons caused by the test itself.
            // The caller reports this first timeout and halts the battery immediately.
            result.cleanupCode = 0;
            return result;
        }
    } else {
        sceKernelWaitThreadEnd(tid, nullptr);
        sceKernelDeleteThread(tid);
    }

    result.phase = gJob.phase;
    result.apiValue = gJob.apiValue;
    result.errorValue = gJob.errorValue;
    result.code = (gJob.status == 0) ? '.' : 'E';
    return result;
}

static StageResult* newStage(const char* name, int initResult) {
    if (gStageCount >= kStageMax) return nullptr;
    StageResult& s = gStages[gStageCount++];
    memset(&s, 0, sizeof(s));
    strncpy(s.name, name, sizeof(s.name) - 1);
    s.name[sizeof(s.name) - 1] = '\0';
    s.initResult = initResult;
    for (int j = 0; j < kApiCount; ++j) { s.probes[j].code = '-'; }
    s.wasInit = static_cast<int>(SDL_WasInit(SDL_INIT_EVERYTHING));
    for (int i = 0; i < kApiCount; ++i) {
        pspDebugScreenSetXY(0, 2);
        pspDebugScreenPrintf("RUN %-10s  probe %02d/%02d: %-23s\n",
                             s.name, i + 1, kApiCount,
                             apiName(static_cast<ProbeApi>(i)));
        s.probes[i] = runOne(static_cast<ProbeApi>(i));
        // Stop at the first timeout/thread failure. Do not start a second probe
        // while a worker may still be blocked inside a shared PSP I/O/runtime lock.
        if (gAnyTimeout || gAbortProbes) break;
    }
    return &s;
}

static void reportBattery(int currentJoyCount, int fmodResult,
                          int windowResult, int rendererResult) {
    pspDebugScreenClear();
    pspDebugScreenSetXY(0, 0);
    pspDebugScreenPrintf("BB3 FILE I/O BATTERY v1 %s %s\n", __DATE__, __TIME__);
    pspDebugScreenPrintf("P=POSIX bb .=./data U=uk.dat I=sceIo F=fopen C=ifstream\n");
    pspDebugScreenPrintf("R=SDL_RW D=opendir d=sceIoD S=stat s=sceIoStat\n");
    pspDebugScreenPrintf("'.'=PASS E=API error T=timeout X=thread failure - =skipped\n");
    pspDebugScreenPrintf("STAGE(rc)  P . U I F C R D d S s\n");
    for (int i = 0; i < gStageCount; ++i) {
        const StageResult& s = gStages[i];
        pspDebugScreenPrintf("%-10s(%3d) ", s.name, s.initResult);
        for (int j = 0; j < kApiCount; ++j) {
            pspDebugScreenPrintf("%c", s.probes[j].code ? s.probes[j].code : '-');
        }
        pspDebugScreenPrintf("\n");
    }

    // Pack first-failure details into short lines so the entire matrix remains
    // visible on the PSP's 34-line debug screen.
    pspDebugScreenPrintf("FIRST NON-PASS (API@stage/phase; rc,errno):\n");
    char line[96] = {0};
    bool haveFailureDetail = false;
    for (int api = 0; api < kApiCount; ++api) {
        const ProbeResult* first = nullptr;
        int firstStage = -1;
        for (int si = 0; si < gStageCount; ++si) {
            const ProbeResult& r = gStages[si].probes[api];
            if (r.code == '-') continue;
            if (r.code && r.code != '.') {
                first = &r;
                firstStage = si;
                break;
            }
        }
        if (!first) continue;
        haveFailureDetail = true;
        char item[64];
        char apiLabel[8] = {0};
        if (apiCode(static_cast<ProbeApi>(api)) == '.') {
            strcpy(apiLabel, "Pdot");
        } else {
            apiLabel[0] = apiCode(static_cast<ProbeApi>(api));
        }
        snprintf(item, sizeof(item), "%s:%c@%s/%s r%ld e%d",
                 apiLabel, first->code, gStages[firstStage].name,
                 phaseName(first->phase), first->apiValue, first->errorValue);
        if (line[0] && strlen(line) + strlen(item) + 2 >= 66) {
            pspDebugScreenPrintf("%s\n", line);
            line[0] = '\0';
        }
        if (line[0]) strcat(line, "; ");
        strcat(line, item);
    }
    if (line[0]) pspDebugScreenPrintf("%s\n", line);
    if (!haveFailureDetail) pspDebugScreenPrintf("none: all tested APIs passed\n");
    if (fmodResult != -999 || windowResult != -999 || rendererResult != -999 || currentJoyCount != -999) {
        pspDebugScreenPrintf("extra: FMOD=%d WIN=%d RENDER=%d JOY=%d\n",
                             fmodResult, windowResult, rendererResult, currentJoyCount);
    }
    if (gMainThreadProbeRan) {
        pspDebugScreenPrintf("main-thread POSIX: fd=%d errno=%d close=%d\n",
                             gMainOpenResult, gMainOpenErrno, gMainCloseResult);
    } else if (gAnyTimeout) {
        pspDebugScreenPrintf("main-thread POSIX: skipped after worker timeout\n");
    } else {
        pspDebugScreenPrintf("main-thread POSIX: not completed\n");
    }
    if (gAbortProbes)
        pspDebugScreenPrintf("STOP: probe thread failure; remaining API probes skipped\n");
    pspDebugScreenPrintf("Battery done; report remains on screen.\n");
}
static void stopAfterUnsafeProbe() {
    if (!gAnyTimeout && !gAbortProbes) return;
    reportBattery(-999, -999, -999, -999);
    pspDebugScreenSetXY(0, 30);
    pspDebugScreenPrintf("STOP: first timeout/failure shown above.\n");
    pspDebugScreenPrintf("No more tests were started after it.\n");
    pspDebugScreenPrintf("Power-cycle the PSP before another run.\n");
    for (;;) sceKernelDelayThread(1000000);
}

static void runStage(const char* name, int initResult = 0) {
    newStage(name, initResult);
    stopAfterUnsafeProbe();
}

} // namespace

void runPspIoBattery() {
    pspDebugScreenClear();
    pspDebugScreenSetXY(0, 0);
    pspDebugScreenPrintf("BB3 FILE I/O BATTERY v1  %s %s\n", __DATE__, __TIME__);
    pspDebugScreenPrintf("Main thread ID=%d; each probe has a 350ms watchdog.\n",
                         sceKernelGetThreadId());
    pspDebugScreenPrintf("Probe files: data/bb.scr and data/uk.dat.\n");
    pspDebugScreenPrintf("Testing baseline I/O before SDL initialization...\n");

    // Baseline: make an actual unguarded open in the main thread first because
    // it previously worked in the user's trace. The timed battery below then
    // probes the same operations in workers, so one stuck call won't freeze
    // the rest of the API matrix.
    errno = 0;
    const int baselineFd = ::open("data/bb.scr", O_RDONLY | O_BINARY);
    const int baselineErrno = errno;
    if (baselineFd >= 0) {
        const int closeRc = ::close(baselineFd);
        pspDebugScreenPrintf("MAIN POSIX baseline: fd=%d close=%d errno=%d\n",
                             baselineFd, closeRc, baselineErrno);
    } else {
        pspDebugScreenPrintf("MAIN POSIX baseline failed: fd=%d errno=%d\n",
                             baselineFd, baselineErrno);
    }

    runStage("BASE");

    markStep("SDL_Init(0) ENTERING");
    int rc = SDL_Init(0);
    pspDebugScreenSetXY(0, 1);
    pspDebugScreenPrintf("RETURN SDL_Init(0) rc=%d\n", rc);
    runStage("SDL0", rc);

    markStep("SDL_InitSubSystem(TIMER)");
    rc = SDL_InitSubSystem(SDL_INIT_TIMER);
    runStage("TIMER", rc);

    markStep("SDL_InitSubSystem(EVENTS)");
    rc = SDL_InitSubSystem(SDL_INIT_EVENTS);
    runStage("EVENTS", rc);

    markStep("SDL_InitSubSystem(AUDIO)");
    rc = SDL_InitSubSystem(SDL_INIT_AUDIO);
    runStage("AUDIO", rc);

    markStep("SDL_InitSubSystem(JOYSTICK)");
    rc = SDL_InitSubSystem(SDL_INIT_JOYSTICK);
    runStage("JOYSTICK", rc);

    markStep("SDL_InitSubSystem(GAMECONTROLLER)");
    rc = SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
    runStage("CTRL", rc);

    markStep("SDL_InitSubSystem(VIDEO)");
    rc = SDL_InitSubSystem(SDL_INIT_VIDEO);
    runStage("VIDEO", rc);

    markStep("FSOUND_Init / SDL_mixer Mix_OpenAudio");
    int fmodResult = FSOUND_Init(44100, 32, 0);
    runStage("FMOD", fmodResult);

    markStep("SDL_CreateWindow");
    SDL_Window* window = SDL_CreateWindow(
        "BB3 I/O diagnostic", SDL_WINDOWPOS_UNDEFINED,
        SDL_WINDOWPOS_UNDEFINED, 480, 272, 0);
    const int windowResult = window ? 0 : -1;
    runStage("WINDOW", windowResult);

    markStep("SDL_CreateRenderer (accelerated/vsync, accelerated, software)");
    SDL_Renderer* renderer = nullptr;
    if (window) {
        renderer = SDL_CreateRenderer(window, -1,
                     SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
        if (!renderer) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    const int rendererResult = renderer ? 0 : -1;
    runStage("RENDER", rendererResult);

    markStep("SDL_JoystickEventState / SDL_NumJoysticks");
    SDL_JoystickEventState(SDL_ENABLE);
    const int joyCount = SDL_NumJoysticks();
    runStage("JOYQUERY", joyCount);
    if (joyCount > 0) {
        markStep("SDL_JoystickOpen(0)");
        SDL_Joystick* joy = SDL_JoystickOpen(0);
        const int openJoyResult = joy ? 0 : -1;
        runStage("JOYOPEN", openJoyResult);
        if (joy) {
            SDL_JoystickClose(joy);
            runStage("JOYCLOSE", 0);
        }
    }

    // First display the full active-SDL matrix, then make one final open from
    // the actual main thread (the context used by HiScores::load). This is the
    // only deliberately unguarded probe, placed last among live-SDL tests: if
    // this reproduces the hang, the already-rendered matrix remains on screen
    // with the exact before-open marker at the bottom.
    if (!gAbortProbes && !gAnyTimeout) {
        reportBattery(joyCount, fmodResult, windowResult, rendererResult);
        pspDebugScreenSetXY(0, 31);
        pspDebugScreenPrintf("MAIN THREAD open(data/bb.scr): BEFORE CALL\n");
        errno = 0;
        gMainOpenResult = ::open("data/bb.scr", O_RDONLY | O_BINARY);
        gMainOpenErrno = errno;
        gMainThreadProbeRan = true;
        pspDebugScreenSetXY(0, 32);
        pspDebugScreenPrintf("MAIN open fd=%d errno=%d\n",
                             gMainOpenResult, gMainOpenErrno);
        if (gMainOpenResult >= 0) {
            pspDebugScreenSetXY(0, 33);
            pspDebugScreenPrintf("MAIN close(fd): BEFORE CALL");
            gMainCloseResult = ::close(gMainOpenResult);
        }
    }

    // Check whether shutting down optional audio or graphics recovers I/O.
    markStep("FSOUND_Close / Mix_CloseAudio");
    FSOUND_Close();
    runStage("FCLOSE", 0);

    markStep("SDL_DestroyRenderer / SDL_DestroyWindow");
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);

    markStep("SDL_QuitSubSystem(VIDEO)");
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    runStage("VIDQUIT", 0);

    markStep("SDL_Quit");
    SDL_Quit();
    runStage("SDLQUIT", 0);

    reportBattery(joyCount, fmodResult, windowResult, rendererResult);
    for (;;) sceKernelDelayThread(1000000);
}
