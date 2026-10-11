#include "bb_diag.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdlib>

#if defined(__PSP__)
#include <malloc.h>
#include <pspsdk.h>
#endif

namespace {
FILE* g_diagFile = 0;
bool g_diagInitTried = false;

void EnsureOpen() {
    if (g_diagInitTried) return;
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
               std::strstr(line, "gameplay checkpoint") ||
               std::strstr(line, "allocation failed") ||
               std::strstr(line, "surface failure");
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
    // Start every session with a fresh log, including if an early diagnostic
    // happened to open the file before main reached BB_DiagInit().
    if (g_diagFile) {
        std::fclose(g_diagFile);
        g_diagFile = 0;
    }
    g_diagInitTried = true;
    g_diagFile = std::fopen("bb-diagnostics.log", "w");
    if (!g_diagFile) g_diagFile = std::fopen("data/bb-diagnostics.log", "w");
    if (!g_diagFile) {
        std::fprintf(stderr, "[BB-DIAG] FATAL: could not open bb-diagnostics.log or data/bb-diagnostics.log for writing\n");
        std::fflush(stderr);
    }
    BB_DiagPrintf("[BB-DIAG] log: initialized file=bb-diagnostics.log file_open=%d\n", g_diagFile ? 1 : 0);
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

    EnsureOpen();
    if (g_diagFile) {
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

#if defined(__PSP__)
namespace {
// Probe the largest malloc request that the current libc allocator can satisfy.
// The temporary allocation is immediately freed. Resolution is 4 KiB to keep
// the probe bounded (about 13-15 allocations for PSP-sized heaps).
unsigned long long ProbeLargestMallocRequest(unsigned long long upperBound) {
    const unsigned long long quantum = 4096ULL;
    unsigned long long low = 0;
    unsigned long long high = (upperBound / quantum) * quantum;
    while (low + quantum <= high) {
        const unsigned long long mid = ((low + high + quantum) / (2ULL * quantum)) * quantum;
        if (mid <= low || mid > high) break;
        void* block = std::malloc(static_cast<size_t>(mid));
        if (block) {
            std::free(block);
            low = mid;
        } else {
            high = mid - quantum;
        }
    }
    return low;
}
}
#endif

void BB_DiagMemorySnapshot(const char* context) {
    const char* label = context ? context : "(unknown)";
#if defined(__PSP__)
    // pspSdkTotalFreeUserMemSize() measures free memory in PSP user partition(s).
    // It is intentionally distinct from sceKernelTotalFreeMemSize(), which is
    // the kernel partition and does not represent game-available user RAM.
    const unsigned long long pspUserFree =
        static_cast<unsigned long long>(pspSdkTotalFreeUserMemSize());
    const struct mallinfo info = mallinfo();
    const unsigned long long arena = info.arena > 0 ? static_cast<unsigned long long>(info.arena) : 0ULL;
    const unsigned long long used = info.uordblks > 0 ? static_cast<unsigned long long>(info.uordblks) : 0ULL;
    const unsigned long long freeBytes = info.fordblks > 0 ? static_cast<unsigned long long>(info.fordblks) : 0ULL;
    const unsigned long long topFree = info.keepcost > 0 ? static_cast<unsigned long long>(info.keepcost) : 0ULL;
    const unsigned long long mapped = info.hblkhd > 0 ? static_cast<unsigned long long>(info.hblkhd) : 0ULL;
    const unsigned long long mappedRegions = info.hblks > 0 ? static_cast<unsigned long long>(info.hblks) : 0ULL;
    const unsigned long long totalManaged = arena + mapped;
    const unsigned long long totalUsed = used + mapped;
    const unsigned long long probeLimit = totalManaged + pspUserFree;
    const unsigned long long largestMalloc = ProbeLargestMallocRequest(probeLimit);
    BB_DiagPrintf(
        "[BB-DIAG] memory: context='%s' psp_user_partition_free=%llu bytes (%llu KiB) "
        "libc_total_managed=%llu bytes (%llu KiB) libc_used=%llu bytes (%llu KiB) "
        "libc_heap_free_chunks=%llu bytes (%llu KiB) libc_top_free_chunk=%llu bytes (%llu KiB) "
        "libc_largest_tested_malloc=%llu bytes (%llu KiB) probe_resolution=4096 "
        "libc_mapped_allocations=%llu bytes mapped_regions=%llu\n",
        label, pspUserFree, pspUserFree / 1024ULL,
        totalManaged, totalManaged / 1024ULL, totalUsed, totalUsed / 1024ULL,
        freeBytes, freeBytes / 1024ULL, topFree, topFree / 1024ULL,
        largestMalloc, largestMalloc / 1024ULL, mapped, mappedRegions);
#else
    BB_DiagPrintf(
        "[BB-DIAG] memory: context='%s' libc_heap_stats=PSP-only\n", label);
#endif
}
