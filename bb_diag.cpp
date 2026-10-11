#include "bb_diag.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>

#if defined(__PSP__)
#include <malloc.h>
#include <pspmodulemgr.h>  // PSP_MEMORY_PARTITION_USER
#include <pspsysmem.h>     // PSP_SMEM_High, sceKernelAllocPartitionMemory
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
    if (std::strstr(line, "[BB-DIAG] memory.probe:")) return true;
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
// We deliberately do not use pspSdkTotalFreeUserMemSize(): the PSPSDK
// implementation allocates/frees through libc while interrupts are disabled.
// These probes use the PSP user partition directly and always release their
// temporary blocks before returning. Results are reported as the bytes that
// the PSP partition allocator actually accepted, not as an OS-reported guess.
static const SceSize kUserProbeMinChunk = 4U * 1024U;
static const unsigned int kUserProbeMaxBlocks = 2048;
static SceUID g_userProbeBlocks[kUserProbeMaxBlocks];

static SceSize ProbeLargestUserPartitionBlock() {
    // The PSP-2000 user partition is larger than the PSP-1000's, so use a
    // 64 MiB upper bound rather than assuming a 24 MiB model.
    SceSize low = 0;
    SceSize high = 64U * 1024U * 1024U;
    while (high - low > kUserProbeMinChunk) {
        SceSize middle = (low + high) / 2U;
        middle = (middle / kUserProbeMinChunk) * kUserProbeMinChunk;
        if (middle <= low) middle = low + kUserProbeMinChunk;
        const SceUID id = sceKernelAllocPartitionMemory(
            PSP_MEMORY_PARTITION_USER, "bbdiag_max_probe", PSP_SMEM_High,
            middle, NULL);
        if (id >= 0) {
            sceKernelFreePartitionMemory(id);
            low = middle;
        } else {
            high = middle;
        }
    }
    return low;
}

struct UserPartitionProbeResult {
    unsigned long long allocatableBytes;
    SceSize largestBlockBytes;
    unsigned int blockCount;
    unsigned int blocksHeld;
    int truncated;
};

static UserPartitionProbeResult ProbeUserPartition() {
    UserPartitionProbeResult result;
    result.allocatableBytes = 0;
    result.largestBlockBytes = ProbeLargestUserPartitionBlock();
    result.blockCount = 0;
    result.blocksHeld = 0;
    result.truncated = 0;

    // Greedy power-of-two allocations measure the sum of memory the PSP's
    // actual user-partition allocator accepts. 4 KiB is the smallest probe,
    // so the residual uncertainty is bounded by the small free regions that
    // cannot fit a 4 KiB request. The static UID list avoids malloc during the
    // measurement and does not grow with the reported free-memory amount. The
    // field is intentionally labelled a probe/estimate rather than a passive
    // hardware counter.
    for (SceSize chunk = 32U * 1024U * 1024U;
         chunk >= kUserProbeMinChunk; chunk >>= 1U) {
        while (result.blockCount < kUserProbeMaxBlocks) {
            const SceUID id = sceKernelAllocPartitionMemory(
                PSP_MEMORY_PARTITION_USER, "bbdiag_total_probe", PSP_SMEM_High,
                chunk, NULL);
            if (id < 0) break;
            g_userProbeBlocks[result.blockCount++] = id;
            result.allocatableBytes += (unsigned long long)chunk;
        }
        if (result.blockCount >= kUserProbeMaxBlocks) {
            // Reaching the fixed table is only truncation if another minimum
            // block really is available; do not flag an exact-capacity result.
            const SceUID extra = sceKernelAllocPartitionMemory(
                PSP_MEMORY_PARTITION_USER, "bbdiag_cap_probe", PSP_SMEM_High,
                kUserProbeMinChunk, NULL);
            if (extra >= 0) {
                result.truncated = 1;
                sceKernelFreePartitionMemory(extra);
            }
            break;
        }
    }

    result.blocksHeld = result.blockCount;
    // Free in reverse order to encourage the system allocator to coalesce
    // adjacent regions in the same order they were acquired.
    while (result.blockCount > 0) {
        --result.blockCount;
        sceKernelFreePartitionMemory(g_userProbeBlocks[result.blockCount]);
    }
    // Report the number of blocks attempted/held as a useful effort metric;
    // this is saved before the list is cleared above.
    return result;
}
}
#endif

static void WriteLibcMemorySnapshot(const char* label,
                                    const char* userProbeFields) {
#if defined(__PSP__)
    // mallinfo describes the newlib heap only. It does not include unreserved
    // user-partition memory measured by the explicit PSP sysmem probe below.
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
        "[BB-DIAG] memory: context='%s' %s"
        "libc_total_managed=%llu bytes (%llu KiB) libc_used=%llu bytes (%llu KiB) "
        "libc_heap_free_chunks=%llu bytes (%llu KiB) libc_top_free_chunk=%llu bytes (%llu KiB) "
        "libc_mapped_allocations=%llu bytes mapped_regions=%llu\n",
        label, userProbeFields ? userProbeFields : "",
        totalManaged, totalManaged / 1024ULL, totalUsed, totalUsed / 1024ULL,
        freeBytes, freeBytes / 1024ULL, topFree, topFree / 1024ULL,
        mapped, mappedRegions);
#else
    BB_DiagPrintf("[BB-DIAG] memory: context='%s' libc_heap_stats=PSP-only\n", label);
#endif
}

void BB_DiagMemorySnapshot(const char* context) {
    WriteLibcMemorySnapshot(context ? context : "(unknown)", "");
}

void BB_DiagMemoryProbeSnapshot(const char* context) {
    const char* label = context ? context : "(unknown)";
#if defined(__PSP__)
    BB_DiagPrintf("[BB-DIAG] memory.probe: begin context='%s' method=temporary_user_partition_allocations min_chunk=%lu bytes\n",
                  label, (unsigned long)kUserProbeMinChunk);
    const UserPartitionProbeResult result = ProbeUserPartition();
    const struct mallinfo afterProbe = mallinfo();
    const unsigned long long libcFreeAfterProbe =
        afterProbe.fordblks > 0 ? (unsigned long long)afterProbe.fordblks : 0ULL;
    const unsigned long long combinedAllocatable =
        result.allocatableBytes + libcFreeAfterProbe;
    char fields[448];
    std::snprintf(fields, sizeof(fields),
        "user_partition_allocatable_probe=%llu bytes (%llu KiB) "
        "user_partition_largest_probe=%lu bytes (%lu KiB) "
        "userland_free_allocatable_estimate=%llu bytes (%llu KiB) "
        "user_probe_min_chunk=%lu bytes user_probe_blocks=%u user_probe_truncated=%d ",
        result.allocatableBytes, result.allocatableBytes / 1024ULL,
        (unsigned long)result.largestBlockBytes,
        (unsigned long)(result.largestBlockBytes / 1024U),
        combinedAllocatable, combinedAllocatable / 1024ULL,
        (unsigned long)kUserProbeMinChunk, result.blocksHeld, result.truncated);
    BB_DiagPrintf("[BB-DIAG] memory.probe: complete context='%s' user_partition_allocatable_probe=%llu bytes largest_request=%lu bytes blocks=%u truncated=%d\n",
                  label, result.allocatableBytes,
                  (unsigned long)result.largestBlockBytes,
                  result.blocksHeld, result.truncated);
    WriteLibcMemorySnapshot(label, fields);
#else
    WriteLibcMemorySnapshot(label, "user_partition_probe=PSP-only ");
#endif
}
