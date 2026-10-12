#include "bb_diag.h"
#include "ben_debug.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>

#if defined(__PSP__)
#include <malloc.h>
#endif

namespace {
FILE* g_diagFile = 0;
FILE* g_assetFile = 0;
bool g_diagInitTried = false;
bool g_assetInitTried = false;
bool g_fileLoggingEnabled = false;
unsigned long long g_assetSequence = 0;
long long g_assetKnownLiveBytes = 0;

void EnsureAssetOpen() {
    if (!g_fileLoggingEnabled || g_assetInitTried) return;
    g_assetInitTried = true;
    g_assetFile = std::fopen("bb-assets.log", "w");
    if (!g_assetFile) g_assetFile = std::fopen("data/bb-assets.log", "w");
    if (g_assetFile) {
        std::fprintf(g_assetFile, "# Asset lifetime ledger; resident_bytes=-1 means unknown, not zero.\n");
        std::fprintf(g_assetFile, "# seq action type path resident_bytes source_bytes known_live_resident_bytes note\n");
        std::fflush(g_assetFile);
    }
}

void EnsureOpen() {
    if (!g_fileLoggingEnabled || g_diagInitTried) return;
    g_diagInitTried = true;
    // Relative to the same working directory used for data/*. If that fails,
    // try inside data/ so the writable game directory can still be diagnosed.
    g_diagFile = std::fopen("bb-diagnostics.log", "w");
    if (!g_diagFile) g_diagFile = std::fopen("data/bb-diagnostics.log", "w");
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
    // File logging is deliberately disabled until the saved setting is read.
    // Diagnostics still go to stderr so startup failures remain observable.
    if (g_diagFile) {
        std::fclose(g_diagFile);
        g_diagFile = 0;
    }
    if (g_assetFile) {
        std::fclose(g_assetFile);
        g_assetFile = 0;
    }
    g_fileLoggingEnabled = false;
    SetDebugFileLogging(false);
    g_diagInitTried = false;
    g_assetInitTried = false;
    BB_DiagPrintf("[BB-DIAG] log: file logging disabled by default\n");
}

void BB_SetFileLogging(bool enabled) {
    if (g_fileLoggingEnabled == enabled) return;

    g_fileLoggingEnabled = enabled;
    SetDebugFileLogging(enabled);
    if (!enabled) {
        if (g_diagFile) {
            std::fflush(g_diagFile);
            std::fclose(g_diagFile);
            g_diagFile = 0;
        }
        if (g_assetFile) {
            std::fflush(g_assetFile);
            std::fclose(g_assetFile);
            g_assetFile = 0;
        }
        g_diagInitTried = true;
        g_assetInitTried = true;
        return;
    }

    // Start fresh logs only after the user opts in. A later opt-out closes both
    // streams; opting in again starts a new session rather than appending stale data.
    g_diagInitTried = false;
    g_assetInitTried = false;
    g_assetSequence = 0;
    g_assetKnownLiveBytes = 0;
    EnsureOpen();
    EnsureAssetOpen();
    if (!g_diagFile)
        std::fprintf(stderr, "[BB-DIAG] WARNING: file logging enabled but diagnostics log could not be opened\n");
    if (!g_assetFile)
        std::fprintf(stderr, "[BB-DIAG] WARNING: file logging enabled but asset log could not be opened\n");
    BB_DiagPrintf("[BB-DIAG] log: file logging enabled\n");
}

bool BB_FileLoggingEnabled() {
    return g_fileLoggingEnabled;
}

void BB_DiagVPrintf(const char* format, va_list args) {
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

    if (g_fileLoggingEnabled) EnsureOpen();
    if (g_fileLoggingEnabled && g_diagFile) {
        std::fputs(line, g_diagFile);
        std::fflush(g_diagFile);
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
    if (g_diagFile) std::fflush(g_diagFile);
    std::fflush(stderr);
}

void BB_DiagClose() {
    if (g_diagFile) {
        std::fflush(g_diagFile);
        std::fclose(g_diagFile);
        g_diagFile = 0;
    }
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
    if (g_assetFile) {
        std::fclose(g_assetFile);
        g_assetFile = 0;
    }
    g_assetInitTried = false;
    g_assetSequence = 0;
    g_assetKnownLiveBytes = 0;
    // Don't create a file until logging is enabled in Settings (or loaded as
    // enabled from the saved config).
    if (g_fileLoggingEnabled) EnsureAssetOpen();
}

void BB_AssetLogClose() {
    // Keep the stream open until process exit: global sound/music/font objects
    // can be destroyed after main() returns and must still log their unloads.
    if (g_assetFile) std::fflush(g_assetFile);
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
    if (!g_fileLoggingEnabled) return;
    EnsureAssetOpen();
    if (!g_assetFile) return;
    const char* a = action ? action : "EVENT";
    const char* t = type ? type : "unknown";
    const char* p = path ? path : "(null)";
    if (residentBytes >= 0) {
        if (std::strcmp(a, "LOAD") == 0 || std::strcmp(a, "ALLOC") == 0) {
            g_assetKnownLiveBytes += residentBytes;
        } else if (std::strcmp(a, "UNLOAD") == 0 || std::strcmp(a, "FREE") == 0) {
            g_assetKnownLiveBytes -= residentBytes;
            if (g_assetKnownLiveBytes < 0) g_assetKnownLiveBytes = 0;
        }
    }
    ++g_assetSequence;
    std::fprintf(g_assetFile,
        "%06llu %s type=%s path=\"%s\" resident_bytes=%lld source_bytes=%lld known_live_resident_bytes=%lld note=\"%s\"\n",
        g_assetSequence, a, t, p, residentBytes, sourceBytes,
        g_assetKnownLiveBytes, note ? note : "");
    std::fflush(g_assetFile);
}
