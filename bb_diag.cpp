#include "bb_diag.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>

#if defined(__PSP__)
#include <malloc.h>
#include <pspsdk.h>
#include <pspsysmem.h>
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
    // The four explicit PSP-wide probes are important even though they are sparse.
    if (std::strstr(line, "[BB-DIAG] PSP checkpoint:")) return true;
    // Keep per-image memory samples in the file; echo only useful checkpoints.
    if (std::strstr(line, "[BB-DIAG] memory:")) {
        return std::strstr(line, "after InitApp") ||
               std::strstr(line, "PSP checkpoint") ||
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


void BB_DiagPspMemoryCheckpoint(const char* context) {
    const char* label = context ? context : "(unknown)";
#if defined(__PSP__)
    // This PSPSDK routine probes user memory by allocating/freeing blocks and
    // disables interrupts while probing. Deliberately call it only at the four
    // requested milestones, never from the per-image diagnostics.
    const unsigned int userFree = (unsigned int)pspSdkTotalFreeUserMemSize();
    // These sceKernel* counters refer to the kernel partition, not user heap.
    // Keep their names explicit so they cannot be mistaken for user memory.
    const unsigned int kernelFree = (unsigned int)sceKernelTotalFreeMemSize();
    const unsigned int kernelLargest = (unsigned int)sceKernelMaxFreeMemSize();
    // Take libc stats after the PSPSDK probe has returned and freed its probes.
    BB_DiagMemorySnapshot(label);
    BB_DiagPrintf(
        "[BB-DIAG] PSP checkpoint: context='%s' user_partition_free=%u bytes (%u KiB) "
        "kernel_partition_free=%u bytes (%u KiB) "
        "kernel_partition_largest_free_block=%u bytes (%u KiB)\n",
        label, userFree, userFree / 1024U, kernelFree, kernelFree / 1024U,
        kernelLargest, kernelLargest / 1024U);
#else
    BB_DiagMemorySnapshot(label);
    BB_DiagPrintf("[BB-DIAG] PSP checkpoint: context='%s' PSP-only counters unavailable on host\n", label);
#endif
}
