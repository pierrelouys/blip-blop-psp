#include "bb_diag.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstdint>

#if defined(__PSP__)
#include <malloc.h>
extern "C" int sceKernelQueryMemoryInfo(unsigned int address, int* partitionId, int* blockId);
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
               std::strstr(line, "after briefing image released") ||
               std::strstr(line, "P8I SDL_CreateRGBSurface allocation failed") ||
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


#if defined(__PSP__)
namespace {
// PSP-1000 main user partition: 0x08800000..0x0A000000 (24 MiB).
// sceKernelQueryMemoryInfo is a passive SysMemUserForUser query. A block ID of -1
// (and partition ID of -1 or 2) means no SysMem block owns that address.
// Scanning page starts gives a 4-KiB-resolution estimate of unallocated address space.
static const unsigned int kPsp1000UserBase = 0x08800000u;
static const unsigned int kPsp1000UserBytes = 24u * 1024u * 1024u;
static const unsigned int kMemoryScanPageBytes = 4096u;

struct UserMemoryMapStats {
    bool available;
    unsigned int queryCalls;
    unsigned int unallocatedPages;
    unsigned int unallocatedBytes;
    unsigned int largestUnallocatedRunBytes;
    unsigned int queryNegativeReturns;
    unsigned int unexpectedPartitionPages;
    int probeResult;
    int probePartition;
    int probeBlock;
};

static UserMemoryMapStats ScanPsp1000UserAddressMap() {
    UserMemoryMapStats stats = {};
    stats.probePartition = -1;
    stats.probeBlock = -1;

    // Calibrate the import with a known-valid address before trusting scan results.
    // If the import is unresolved/unsupported, never report the whole range as free.
    int probeRc = sceKernelQueryMemoryInfo(
        static_cast<unsigned int>(reinterpret_cast<uintptr_t>(&g_diagFile)),
        &stats.probePartition, &stats.probeBlock);
    stats.probeResult = probeRc;
    if (probeRc < 0 || stats.probeBlock < 0 || stats.probePartition != 2) {
        stats.available = false;
        return stats;
    }

    unsigned int currentRunBytes = 0;
    for (unsigned int offset = 0; offset < kPsp1000UserBytes; offset += kMemoryScanPageBytes) {
        int partitionId = -1;
        int blockId = -1;
        const int rc = sceKernelQueryMemoryInfo(kPsp1000UserBase + offset, &partitionId, &blockId);
        ++stats.queryCalls;
        if (rc < 0) ++stats.queryNegativeReturns;

        // -1/-1 is the SDK's documented result when no memory block owns the address.
        // Treat a query error with other output values as unknown, not as free.
        // A failed query must never be interpreted as a free page. Output values
        // are initialized to -1 before each call, so gate both free tests on success.
        const bool querySucceeded = rc >= 0;
        const bool noBlock = querySucceeded && partitionId == -1 && blockId == -1;
        const bool freeInUserPartition = querySucceeded && partitionId == 2 && blockId == -1;
        const bool freePage = noBlock || freeInUserPartition;
        const bool unknownPartition = !querySucceeded || (!freePage && (partitionId != 2 || blockId < 0));
        if (unknownPartition) ++stats.unexpectedPartitionPages;

        if (freePage) {
            ++stats.unallocatedPages;
            currentRunBytes += kMemoryScanPageBytes;
            if (currentRunBytes > stats.largestUnallocatedRunBytes)
                stats.largestUnallocatedRunBytes = currentRunBytes;
        } else {
            currentRunBytes = 0;
        }
    }
    stats.unallocatedBytes = stats.unallocatedPages * kMemoryScanPageBytes;
    stats.available = true;
    return stats;
}

static bool ShouldScanUserMemoryMap(const char* label) {
    if (!label) return false;
    return std::strstr(label, "after InitApp") != 0 ||
           std::strstr(label, "picture bank loaded") != 0 ||
           std::strstr(label, "after briefing image released") != 0 ||
           std::strstr(label, "P8I SDL_CreateRGBSurface allocation failed") != 0 ||
           std::strstr(label, "gameplay checkpoint") != 0;
}
}
#endif

static void WriteLibcMemorySnapshot(const char* label) {
#if defined(__PSP__)
    // mallinfo is passive: it reports the free/used chunks inside newlib's heap.
    // It is not by itself a report of the whole PSP-1000 user partition.
    const struct mallinfo info = mallinfo();
    const unsigned long long arena = info.arena > 0 ? (unsigned long long)info.arena : 0ULL;
    const unsigned long long used = info.uordblks > 0 ? (unsigned long long)info.uordblks : 0ULL;
    const unsigned long long freeBytes = info.fordblks > 0 ? (unsigned long long)info.fordblks : 0ULL;
    const unsigned long long topFree = info.keepcost > 0 ? (unsigned long long)info.keepcost : 0ULL;
    const unsigned long long mapped = info.hblkhd > 0 ? (unsigned long long)info.hblkhd : 0ULL;
    const unsigned long long mappedRegions = info.hblks > 0 ? (unsigned long long)info.hblks : 0ULL;
    const unsigned long long totalManaged = arena + mapped;
    const unsigned long long totalUsed = used + mapped;

    if (ShouldScanUserMemoryMap(label)) {
        const UserMemoryMapStats map = ScanPsp1000UserAddressMap();
        if (map.available) {
            const unsigned long long totalFreeEstimate = (unsigned long long)map.unallocatedBytes + freeBytes;
            BB_DiagPrintf(
                "[BB-DIAG] memory: context='%s' psp_user_range='0x08800000-0x0A000000' "
                "psp_user_map_unallocated_estimate=%u bytes (%u KiB) psp_user_map_largest_unallocated_estimate=%u bytes (%u KiB) "
                "map_resolution=%u bytes map_query_calls=%u map_query_negative_returns=%u map_unexpected_pages=%u "
                "libc_total_managed=%llu bytes (%llu KiB) libc_used=%llu bytes (%llu KiB) "
                "libc_heap_free_chunks=%llu bytes (%llu KiB) libc_top_free_chunk=%llu bytes (%llu KiB) "
                "libc_mapped_allocations=%llu bytes mapped_regions=%llu "
                "user_free_total_estimate=%llu bytes (%llu KiB)\n",
                label, map.unallocatedBytes, map.unallocatedBytes / 1024u,
                map.largestUnallocatedRunBytes, map.largestUnallocatedRunBytes / 1024u,
                kMemoryScanPageBytes, map.queryCalls, map.queryNegativeReturns, map.unexpectedPartitionPages,
                totalManaged, totalManaged / 1024ULL, totalUsed, totalUsed / 1024ULL,
                freeBytes, freeBytes / 1024ULL, topFree, topFree / 1024ULL, mapped, mappedRegions,
                totalFreeEstimate, totalFreeEstimate / 1024ULL);
        } else {
            BB_DiagPrintf(
                "[BB-DIAG] memory: context='%s' psp_user_map_scan=UNAVAILABLE probe_rc=%d "
                "probe_partition=%d probe_block=%d libc_total_managed=%llu bytes (%llu KiB) "
                "libc_used=%llu bytes (%llu KiB) libc_heap_free_chunks=%llu bytes (%llu KiB) "
                "libc_top_free_chunk=%llu bytes (%llu KiB) libc_mapped_allocations=%llu bytes mapped_regions=%llu\n",
                label, map.probeResult, map.probePartition, map.probeBlock,
                totalManaged, totalManaged / 1024ULL, totalUsed, totalUsed / 1024ULL,
                freeBytes, freeBytes / 1024ULL, topFree, topFree / 1024ULL, mapped, mappedRegions);
        }
    } else {
        // Per-image samples intentionally avoid repeating the 6,144-query map scan.
        BB_DiagPrintf(
            "[BB-DIAG] memory: context='%s' psp_user_map_scan=not_sampled_for_asset "
            "libc_total_managed=%llu bytes (%llu KiB) libc_used=%llu bytes (%llu KiB) "
            "libc_heap_free_chunks=%llu bytes (%llu KiB) libc_top_free_chunk=%llu bytes (%llu KiB) "
            "libc_mapped_allocations=%llu bytes mapped_regions=%llu\n",
            label, totalManaged, totalManaged / 1024ULL, totalUsed, totalUsed / 1024ULL,
            freeBytes, freeBytes / 1024ULL, topFree, topFree / 1024ULL, mapped, mappedRegions);
    }
#else
    BB_DiagPrintf("[BB-DIAG] memory: context='%s' libc_heap_stats=PSP-only\n", label);
#endif
}

void BB_DiagMemorySnapshot(const char* context) {
    WriteLibcMemorySnapshot(context ? context : "(unknown)");
}
