#include "bb_perf.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bb_diag.h"

#if defined(__PSP__)
#include <pspkernel.h>
#include <pspthreadman.h>
#else
#include <SDL2/SDL.h>
#endif

bool g_bbPerfActive = false;
unsigned int g_bbPerfBlits = 0;
unsigned int g_bbPerfBlitPx = 0;

namespace {

typedef uint64_t u64;

struct PerfState {
    int cur;
    u64 last;         // timestamp of the last bucket change (us)
    u64 lastAudio;    // audio thread run-clock at that moment (us)
    bool haveAudio;   // lastAudio is valid for the current audio thread id
    u64 winStart;     // start of the current one-second window (us)
    u64 sessionStart;
    u64 acc[BBP_COUNT];
    unsigned int frames;
    unsigned int tics;
    unsigned int blits;
    unsigned int blitPx;
    int audioSearchWait;
};

PerfState g;
volatile int g_audioTid = 0;
volatile int g_musicTid = 0;   // hardware-MP3 feeder thread (0 = none)
bool g_audioTidLogged = false;

u64 NowUs() {
#if defined(__PSP__)
    return static_cast<u64>(sceKernelGetSystemTimeWide());
#else
    const u64 f = SDL_GetPerformanceFrequency();
    const u64 c = SDL_GetPerformanceCounter();
    return (c / f) * 1000000ULL + ((c % f) * 1000000ULL) / f;
#endif
}

// Cumulative CPU time the audio thread has used, in us. 0 if unknown.
u64 AudioRunUs(bool* ok) {
    *ok = false;
#if defined(__PSP__)
    const int tid = g_audioTid;
    if (tid <= 0) return 0;
    SceKernelThreadRunStatus st;
    memset(&st, 0, sizeof(st));
    st.size = sizeof(st);
    if (sceKernelReferThreadRunStatus(tid, &st) != 0) return 0;
    *ok = true;
    u64 total = (static_cast<u64>(st.runClocks.hi) << 32) | st.runClocks.low;
    // Add the music feeder thread, if there is one, so its work is reported as
    // audio rather than charged to whichever game bucket it happened to preempt.
    const int music = g_musicTid;
    if (music > 0) {
        SceKernelThreadRunStatus ms;
        memset(&ms, 0, sizeof(ms));
        ms.size = sizeof(ms);
        if (sceKernelReferThreadRunStatus(music, &ms) == 0) {
            total += (static_cast<u64>(ms.runClocks.hi) << 32) | ms.runClocks.low;
        }
    }
    return total;
#else
    return 0;
#endif
}

#if defined(__PSP__)
// Fallback when the post-mix hook has not run: look for a thread whose name
// mentions audio.
int FindAudioThreadByName() {
    SceUID ids[64];
    int count = 0;
    if (sceKernelGetThreadmanIdList(SCE_KERNEL_TMID_Thread, ids, 64, &count) < 0) return 0;
    const SceUID self = sceKernelGetThreadId();
    for (int i = 0; i < count && i < 64; ++i) {
        if (ids[i] == self) continue;
        SceKernelThreadInfo info;
        memset(&info, 0, sizeof(info));
        info.size = sizeof(info);
        if (sceKernelReferThreadStatus(ids[i], &info) != 0) continue;
        char name[32];
        int n = 0;
        for (; n < 31 && info.name[n]; ++n) {
            char c = info.name[n];
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            name[n] = c;
        }
        name[n] = 0;
        if (strstr(name, "audio")) return ids[i];
    }
    return 0;
}
#endif

// Credit the time since the last change to the current bucket, moving the audio
// thread's share into audio_synth. Keeps sum(acc) == last - winStart exactly.
void Account() {
    const u64 now = NowUs();
    bool ok = false;
    const u64 audio = AudioRunUs(&ok);
    u64 dt = now > g.last ? now - g.last : 0;
    u64 da = 0;
    if (ok) {
        if (g.haveAudio && audio > g.lastAudio) da = audio - g.lastAudio;
        g.lastAudio = audio;
        g.haveAudio = true;
    } else {
        g.haveAudio = false;
    }
    if (da > dt) da = dt;
    g.acc[g.cur] += dt - da;
    g.acc[BBP_AUDIO_SYNTH] += da;
    g.last = now > g.last ? now : g.last;
}

void ResetWindow() {
    memset(g.acc, 0, sizeof(g.acc));
    g.frames = 0;
    g.tics = 0;
    g.blits = 0;
    g.blitPx = 0;
    g.winStart = g.last;
    g_bbPerfBlits = 0;
    g_bbPerfBlitPx = 0;
}

// Frozen copy of a finished window, so printing it can be charged to the next
// window instead of disappearing from the totals.
struct Snapshot {
    u64 acc[BBP_COUNT];
    u64 elapsed;
    u64 endTime;
    unsigned int frames;
    unsigned int tics;
    unsigned int blits;
    unsigned int blitPx;
};

struct Col {
    const char* name;
    int bucket;
};

// Column order of the printed line (total first, `other` computed last so the
// printed values add up exactly).
const Col kCols[] = {
    {"move", BBP_MOVE},         {"disp", BBP_DISP},
    {"coll", BBP_COLL},         {"sound", BBP_SOUND},
    {"input", BBP_INPUT},       {"bg", BBP_BG},
    {"blit", BBP_BLIT},         {"rpg", BBP_RPG},
    {"upload", BBP_UPLOAD},     {"draw", BBP_DRAW},
    {"present", BBP_PRESENT},   {"sleep", BBP_SLEEP},
    {"log", BBP_LOG},           {"audio_sync", BBP_AUDIO_SYNC},
    {"audio_synth", BBP_AUDIO_SYNTH},
};
const int kNumCols = sizeof(kCols) / sizeof(kCols[0]);

void EmitLine(const Snapshot& w) {
    const u64 elapsed = w.elapsed;
    const double frames = static_cast<double>(w.frames);

    // Work in hundredths of a millisecond per frame.
    long long total_h = static_cast<long long>(
        static_cast<double>(elapsed) / frames / 10.0 + 0.5);
    long long col_h[BBP_COUNT];
    long long sum_h = 0;
    for (int i = 0; i < kNumCols; ++i) {
        col_h[i] = static_cast<long long>(
            static_cast<double>(w.acc[kCols[i].bucket]) / frames / 10.0 + 0.5);
        sum_h += col_h[i];
    }
    // `other` absorbs the un-instrumented time and the rounding remainder.
    const long long other_h = total_h - sum_h;

    char line[640];
    int n = 0;
    const double fps = elapsed ? frames * 1000000.0 / static_cast<double>(elapsed) : 0.0;
    const int t = static_cast<int>((w.endTime - g.sessionStart + 500000ULL) / 1000000ULL);
    n += snprintf(line + n, sizeof(line) - n, "perf: t=%ds fps=%.1f | ms/frame: total=%.2f other=%.2f",
                  t, fps, total_h / 100.0, other_h / 100.0);
    for (int i = 0; i < kNumCols && n < static_cast<int>(sizeof(line)); ++i) {
        n += snprintf(line + n, sizeof(line) - n, " %s=%.2f", kCols[i].name, col_h[i] / 100.0);
    }
    n += snprintf(line + n, sizeof(line) - n, " | tics=%.1f | blits=%.0f kpx=%.1f",
                  w.tics / frames, w.blits / frames, w.blitPx / frames / 1000.0);

    BBMemStats m;
    BB_MemoryStats(&m);
    if (m.valid) {
        n += snprintf(line + n, sizeof(line) - n,
                      " | free=%.1f MB (%llu B) top_block=%llu B in_use=%llu B arena=%llu B",
                      m.freeBytes / (1024.0 * 1024.0), m.freeBytes, m.topBlock, m.inUse, m.arena);
    } else {
        n += snprintf(line + n, sizeof(line) - n, " | free=n/a");
    }
    BB_DiagPrintf("[BB-DIAG] %s\n", line);
}

}  // namespace

void BB_PerfBegin() {
    memset(&g, 0, sizeof(g));
    g.cur = BBP_OTHER;
    g.last = NowUs();
    g.winStart = g.last;
    g.sessionStart = g.last;
    g_bbPerfBlits = 0;
    g_bbPerfBlitPx = 0;
    g_bbPerfActive = true;
    // Prime the audio baseline so the first delta is not the thread's lifetime.
    Account();
}

void BB_PerfEnd() { g_bbPerfActive = false; }

int BB_PerfSwitch(int bucket) {
    const int prev = g.cur;
    Account();
    g.cur = bucket;
    return prev;
}

void BB_PerfTick() {
    if (g_bbPerfActive) ++g.tics;
}

void BB_PerfFrame() {
    if (!g_bbPerfActive) return;
    ++g.frames;
    if (NowUs() - g.winStart < 1000000ULL) return;

    // Everything from here on (stats gathering, formatting, file write) is
    // charged to `log` in the *next* window; the finished window is frozen at
    // the moment the scope switches.
    BBPerfScope scope(BBP_LOG);
    g.blits = g_bbPerfBlits;
    g.blitPx = g_bbPerfBlitPx;

    Snapshot w;
    memcpy(w.acc, g.acc, sizeof(w.acc));
    w.elapsed = g.last - g.winStart;
    w.endTime = g.last;
    w.frames = g.frames;
    w.tics = g.tics;
    w.blits = g.blits;
    w.blitPx = g.blitPx;
    ResetWindow();

#if defined(__PSP__)
    if (g_audioTid <= 0 && --g.audioSearchWait <= 0) {
        g.audioSearchWait = 2;
        const int found = FindAudioThreadByName();
        if (found > 0) g_audioTid = found;
    }
    if (g_audioTid > 0 && !g_audioTidLogged) {
        g_audioTidLogged = true;
        BB_DiagPrintf("[BB-DIAG] perf: audio thread id=%d\n", static_cast<int>(g_audioTid));
    }
#endif

    EmitLine(w);
}

void BB_PerfNoteMusicThread(int tid) {
#if defined(__PSP__)
    g_musicTid = tid;
#else
    (void)tid;
#endif
}

void BB_PerfNoteAudioThread() {
#if defined(__PSP__)
    if (g_audioTid <= 0) g_audioTid = sceKernelGetThreadId();
#endif
}
