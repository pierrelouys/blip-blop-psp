#include "bb_diag.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>

#if defined(__PSP__)
#include <malloc.h>
#include <pspsdk.h>
#endif

namespace {
FILE* g_diagFile = 0;
bool g_diagInitTried = false;
std::size_t g_surfacePixelBytes = 0;
std::size_t g_peakSurfacePixelBytes = 0;
std::size_t g_surfaceCount = 0;
std::size_t g_peakSurfaceCount = 0;

void EnsureOpen() {
    if (g_diagInitTried) return;
    g_diagInitTried = true;
    // Relative to the same working directory used for data/*. If that fails,
    // try inside data/ so the writable game directory can still be diagnosed.
    g_diagFile = std::fopen("bb-diagnostics.log", "w");
    if (!g_diagFile) g_diagFile = std::fopen("data/bb-diagnostics.log", "w");
}

bool EchoToPpsspp(const char* line) {
    // Avoid flooding PPSSPP's console with per-image samples; all samples are
    // still flushed to the file. Echo meaningful memory checkpoints only.
    if (std::strstr(line, "memory: context=")) {
        return std::strstr(line, "startup") ||
               std::strstr(line, "after InitApp") ||
               std::strstr(line, "picture bank loaded") ||
               std::strstr(line, "level resources released") ||
               std::strstr(line, "gameplay checkpoint");
    }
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
    EnsureOpen();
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

void BB_DiagTrackSurfaceAllocated(std::size_t pixelBytes) {
    g_surfacePixelBytes += pixelBytes;
    ++g_surfaceCount;
    if (g_surfacePixelBytes > g_peakSurfacePixelBytes)
        g_peakSurfacePixelBytes = g_surfacePixelBytes;
    if (g_surfaceCount > g_peakSurfaceCount)
        g_peakSurfaceCount = g_surfaceCount;
}

void BB_DiagTrackSurfaceReleased(std::size_t pixelBytes) {
    // Saturate on mismatched teardown rather than wrapping the diagnostic.
    if (pixelBytes > g_surfacePixelBytes) g_surfacePixelBytes = 0;
    else g_surfacePixelBytes -= pixelBytes;
    if (g_surfaceCount > 0) --g_surfaceCount;
}

void BB_DiagMemorySnapshot(const char* context) {
    const char* label = context ? context : "(unknown)";
#if defined(__PSP__)
    // sceKernelTotalFreeMemSize() reports the *kernel* partition and can be
    // almost constant while game allocations come from newlib's user heap.
    // The PSPSDK user-partition query and newlib mallinfo() are the useful
    // complementary measures here.
    const unsigned long userFree = (unsigned long)pspSdkTotalFreeUserMemSize();
    const struct mallinfo heap = mallinfo();
    const long long arena = heap.arena > 0 ? (long long)heap.arena : 0;
    const long long used = heap.uordblks > 0 ? (long long)heap.uordblks : 0;
    const long long freeHeap = heap.fordblks > 0 ? (long long)heap.fordblks : 0;
    const long long topFree = heap.keepcost > 0 ? (long long)heap.keepcost : 0;
    BB_DiagPrintf(
        "[BB-DIAG] memory: context='%s' user_partition_free=%lu bytes (%lu KiB) "
        "libc_heap_arena=%lld bytes heap_used=%lld bytes heap_free=%lld bytes "
        "heap_top_free=%lld bytes sdl_surface_pixel_bytes=%lu bytes (%lu KiB) "
        "sdl_surface_count=%lu peak_surface_bytes=%lu bytes peak_surface_count=%lu\n",
        label, userFree, userFree / 1024UL,
        arena, used, freeHeap, topFree,
        (unsigned long)g_surfacePixelBytes,
        (unsigned long)(g_surfacePixelBytes / 1024U),
        (unsigned long)g_surfaceCount,
        (unsigned long)g_peakSurfacePixelBytes,
        (unsigned long)g_peakSurfaceCount);
#else
    BB_DiagPrintf(
        "[BB-DIAG] memory: context='%s' sdl_surface_pixel_bytes=%lu bytes (%lu KiB) "
        "sdl_surface_count=%lu peak_surface_bytes=%lu bytes peak_surface_count=%lu "
        "(PSP heap stats unavailable in this build)\n",
        label,
        (unsigned long)g_surfacePixelBytes,
        (unsigned long)(g_surfacePixelBytes / 1024U),
        (unsigned long)g_surfaceCount,
        (unsigned long)g_peakSurfacePixelBytes,
        (unsigned long)g_peakSurfaceCount);
#endif
}
