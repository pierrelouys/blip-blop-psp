#include "bb_diag.h"
#include "bb_perf.h"
#include "ben_debug.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>

#if defined(__PSP__)
#include <malloc.h>
#include <unistd.h>
#include <stdint.h>
#include <pspkernel.h>
#endif

namespace {
#if defined(__PSP__)
// Heap end is not exported by the SDK: measure it once, early, by filling the
// (nearly empty) heap with chained blocks, reading sbrk(0), then freeing all.
uintptr_t g_heapEnd = 0;
void CalibrateHeapEnd() {
    static const size_t steps[] = {256u * 1024u, 64u * 1024u, 16u * 1024u, 4u * 1024u};
    void* head = 0;
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
        void* block;
        while ((block = std::malloc(steps[i])) != 0) {
            *(void**)block = head;
            head = block;
        }
    }
    void* brk = sbrk(0);
    while (head) {
        void* next = *(void**)head;
        std::free(head);
        head = next;
    }
    if (brk != (void*)-1) g_heapEnd = (uintptr_t)brk;
}
#endif
bool g_fileLoggingEnabled = false;
unsigned long long g_assetSequence = 0;
long long g_assetKnownLiveBytes = 0;

// Per-image / per-glyph / per-decode chatter that made the log ~15k lines.
// Define BB_LOG_VERBOSE to get it back.
bool IsFileNoise(const char* line) {
#ifdef BB_LOG_VERBOSE
    (void)line; return false;
#else
    if (std::strncmp(line, "[BB-DIAG] lgx:", 14) == 0) return true;
    if (std::strncmp(line, "[BB-DIAG] gfx: image[", 21) == 0) return true;
    if (std::strstr(line, "[BB-DIAG] memory: context='graphics image ")) return true;
    return false;
#endif
}
bool IsAssetNoise(const char* type) {
#ifdef BB_LOG_VERBOSE
    (void)type; return false;
#else
    return std::strcmp(type, "graphics-image") == 0 ||
           std::strcmp(type, "font-glyph") == 0 ||
           std::strcmp(type, "font-ui-glyph") == 0;
#endif
}

bool EchoToPpsspp(const char* line) {
    // Keep per-image memory samples in the file; echo only useful checkpoints.
    if (std::strstr(line, "[BB-DIAG] memory:")) {
        return std::strstr(line, "after InitApp") ||
               std::strstr(line, "picture bank loaded") ||
               std::strstr(line, "before level picture release") ||
               std::strstr(line, "after level picture release") ||
               std::strstr(line, "gameplay checkpoint");
    }
    // The log file receives every diagnostic, but PPSSPP gets only decisive
    // checkpoints so verbose graphics/audio tracing does not bury the failure.
    if (!std::strstr(line, "[BB-DIAG]")) return true; // native errors / warnings
    return std::strstr(line, "PAUSE") ||
           std::strstr(line, "FAILED") ||
           std::strstr(line, "failed") ||
           std::strstr(line, "FAIL") ||
           std::strstr(line, "jouePartie ENTER") ||
           std::strstr(line, "jouePartie EXIT") ||
           std::strstr(line, "jouePartie RETURN") ||
           std::strstr(line, "FIRST LEVEL") ||
           std::strstr(line, "chargePartie end") ||
           std::strstr(line, "loaded part count") ||
           std::strstr(line, "part loop end") ||
           std::strstr(line, "loadList BEGIN") ||
           std::strstr(line, "loadList COMPLETE") ||
           std::strstr(line, "no PART_LEVEL") ||
           std::strstr(line, "Game::go") ||
           std::strstr(line, "main:") ||
           std::strstr(line, "input.pad");
}
}

void BB_DiagInit() {
#if defined(__PSP__)
    if (!g_heapEnd) CalibrateHeapEnd();
#endif
    // File logging is deliberately disabled until the saved setting is read.
    // Diagnostics still go to stderr so startup failures remain observable.
    g_fileLoggingEnabled = false;
    SetDebugFileLogging(false);
    BB_DiagPrintf("[BB-DIAG] log: file logging disabled by default\n");
}

void BB_SetFileLogging(bool enabled) {
    if (g_fileLoggingEnabled == enabled) return;

    g_fileLoggingEnabled = enabled;
    SetDebugFileLogging(enabled);  // the single log file: BlipBlop.log
    g_assetSequence = 0;
    g_assetKnownLiveBytes = 0;
    if (enabled && !debug.is_open())
        std::fprintf(stderr, "[BB-DIAG] WARNING: file logging enabled but BlipBlop.log could not be opened\n");
    if (enabled) BB_DiagPrintf("[BB-DIAG] log: file logging enabled\n");
}

bool BB_FileLoggingEnabled() {
    return g_fileLoggingEnabled;
}

void BB_DiagVPrintf(const char* format, va_list args) {
    BBPerfScope perfScope(BBP_LOG);
    char line[1536];
    va_list copyForBuffer;
    va_copy(copyForBuffer, args);
    int n = std::vsnprintf(line, sizeof(line), format, copyForBuffer);
    va_end(copyForBuffer);
    if (n < 0) return;
    line[sizeof(line)-1] = '\0';
    size_t len = std::strlen(line);
    if (!len || line[len-1] != '\n') {
        if (len + 1 < sizeof(line)) {
            line[len++] = '\n';
            line[len] = '\0';
        }
    }

    if (g_fileLoggingEnabled && debug.is_open() && !IsFileNoise(line)) {
        debug << line;
        debug.flush();
    }
    if (EchoToPpsspp(line)) {
        std::fputs(line, stderr);
        std::fflush(stderr);
    }
}

void BB_DiagPrintf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    BB_DiagVPrintf(format, args);
    va_end(args);
}

void BB_DiagFlush() {
    if (debug.is_open()) debug.flush();
    std::fflush(stderr);
}

void BB_DiagClose() {
    if (debug.is_open()) debug.flush();
}

void BB_DiagMemorySnapshot(const char* context) {
    const char* label = context ? context : "(unknown)";
#if defined(__PSP__)
    // The game and SDL use newlib malloc/new. The kernel-partition free-space
    // counter is not a useful measure of these allocations; mallinfo reports
    // the allocator arena and its allocated/free blocks instead.
    const struct mallinfo info = mallinfo();
    const unsigned long long arena = info.arena > 0 ? (unsigned long long)info.arena : 0ULL;
    const unsigned long long used = info.uordblks > 0 ? (unsigned long long)info.uordblks : 0ULL;
    const unsigned long long freeBytes = info.fordblks > 0 ? (unsigned long long)info.fordblks : 0ULL;
    const unsigned long long topFree = info.keepcost > 0 ? (unsigned long long)info.keepcost : 0ULL;
    const unsigned long long mapped = info.hblkhd > 0 ? (unsigned long long)info.hblkhd : 0ULL;
    const unsigned long long mappedRegions = info.hblks > 0 ? (unsigned long long)info.hblks : 0ULL;
    const unsigned long long totalManaged = arena + mapped;
    const unsigned long long totalUsed = used + mapped;
    BB_DiagPrintf(
        "[BB-DIAG] memory: context='%s' libc_total_managed=%llu bytes (%llu KiB) "
        "libc_used=%llu bytes (%llu KiB) libc_heap_free_chunks=%llu bytes (%llu KiB) "
        "libc_top_free_chunk=%llu bytes (%llu KiB) libc_mapped_allocations=%llu bytes "
        "mapped_regions=%llu\n",
        label, totalManaged, totalManaged / 1024ULL, totalUsed, totalUsed / 1024ULL,
        freeBytes, freeBytes / 1024ULL, topFree, topFree / 1024ULL,
        mapped, mappedRegions);
#else
    BB_DiagPrintf(
        "[BB-DIAG] memory: context='%s' libc_heap_stats=PSP-only\n", label);
#endif
}


void BB_AssetLogInit() {
    // Asset events share BlipBlop.log; just restart the running totals.
    g_assetSequence = 0;
    g_assetKnownLiveBytes = 0;
}

void BB_AssetLogClose() {
    // Keep the stream open until process exit: global sound/music/font objects
    // can be destroyed after main() returns and must still log their unloads.
    if (debug.is_open()) debug.flush();
}

long long BB_AssetFileSize(const char* path) {
    if (!path || !*path) return -1;
    FILE* f = std::fopen(path, "rb");
    if (!f) return -1;
    if (std::fseek(f, 0, SEEK_END) != 0) { std::fclose(f); return -1; }
    long size = std::ftell(f);
    std::fclose(f);
    return size < 0 ? -1 : (long long)size;
}

void BB_AssetEvent(const char* action, const char* type, const char* path,
                   long long residentBytes, long long sourceBytes,
                   const char* note) {
    if (!g_fileLoggingEnabled || !debug.is_open()) return;
    const char* a = action ? action : "EVENT";
    const char* t = type ? type : "unknown";
    const char* p = path ? path : "(null)";
    const bool quiet = IsAssetNoise(t);  // still tallied, just not written
    if (residentBytes >= 0) {
        if (std::strcmp(a, "LOAD") == 0 || std::strcmp(a, "ALLOC") == 0) {
            g_assetKnownLiveBytes += residentBytes;
        } else if (std::strcmp(a, "UNLOAD") == 0 || std::strcmp(a, "FREE") == 0) {
            g_assetKnownLiveBytes -= residentBytes;
            if (g_assetKnownLiveBytes < 0) g_assetKnownLiveBytes = 0;
        }
    }
    ++g_assetSequence;
    if (quiet) return;
    char line[1536];
    std::snprintf(line, sizeof(line),
        "[BB-ASSET] %06llu %s type=%s path=\"%s\" resident_bytes=%lld source_bytes=%lld known_live_resident_bytes=%lld note=\"%s\"\n",
        g_assetSequence, a, t, p, residentBytes, sourceBytes,
        g_assetKnownLiveBytes, note ? note : "");
    debug << line;
    debug.flush();
}

void BB_MemoryStats(BBMemStats* out) {
    if (!out) return;
    out->valid = false;
    out->freeBytes = out->topBlock = out->inUse = out->arena = 0;
#if defined(__PSP__)
    const struct mallinfo mi = mallinfo();
    void* brk = sbrk(0);
    unsigned long long room = 0;
    if (brk != (void*)-1 && g_heapEnd > (uintptr_t)brk) room = g_heapEnd - (uintptr_t)brk;
    out->freeBytes = (mi.fordblks > 0 ? (unsigned long long)mi.fordblks : 0ULL) + room;
    out->topBlock = (mi.keepcost > 0 ? (unsigned long long)mi.keepcost : 0ULL) + room;
    out->inUse = mi.uordblks > 0 ? (unsigned long long)mi.uordblks : 0ULL;
    out->arena = mi.arena > 0 ? (unsigned long long)mi.arena : 0ULL;
    out->valid = true;
#endif
}

void BB_MemoryCounterText(char* text, unsigned size) {
    if (!text || !size) return;
#if defined(__PSP__)
    static unsigned lastUs = 0;
    static bool have = false;
    static unsigned long long freeBytes = 0;
    const unsigned now = sceKernelGetSystemTimeLow();
    if (!have || (unsigned)(now - lastUs) >= 3000000u) {
        lastUs = now;
        have = true;
        const struct mallinfo mi = mallinfo();
        void* brk = sbrk(0);
        unsigned long long room = 0;
        if (brk != (void*)-1 && g_heapEnd > (uintptr_t)brk) room = g_heapEnd - (uintptr_t)brk;
        freeBytes = (mi.fordblks > 0 ? (unsigned long long)mi.fordblks : 0ULL) + room;
    }
    const unsigned tenths = (unsigned)((freeBytes * 10ULL) / (1024ULL * 1024ULL));
    std::snprintf(text, size, "%u.%u MB", tenths / 10u, tenths % 10u);
#else
    std::snprintf(text, size, "n/a");
#endif
}
