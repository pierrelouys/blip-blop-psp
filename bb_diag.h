#pragma once

#include <cstdarg>

// Duplicates diagnostics to stderr (selected useful lines only) and to the
// single log file BlipBlop.log (shared with the legacy `debug` stream and the
// asset ledger) when file logging is enabled.
void BB_DiagInit();
// File logging is opt-in; stderr diagnostics remain available when disabled.
void BB_SetFileLogging(bool enabled);
bool BB_FileLoggingEnabled();
void BB_DiagPrintf(const char* format, ...);
void BB_DiagVPrintf(const char* format, va_list args);
void BB_DiagFlush();
void BB_DiagClose();

// Separate chronological asset lifetime ledger. residentBytes is -1 when the
// backend does not expose a trustworthy resident-memory measurement; sourceBytes
// is the on-disk/embedded source size, not a claim about decoded RAM usage.
void BB_AssetLogInit();
void BB_AssetLogClose();
void BB_AssetEvent(const char* action, const char* type, const char* path,
                   long long residentBytes, long long sourceBytes,
                   const char* note = 0);
long long BB_AssetFileSize(const char* path);

// Current newlib allocator statistics on PSP (heap, not kernel-partition free space).
void BB_DiagMemorySnapshot(const char* context);

// On-screen memory counter text (PSP: free heap, e.g. "12.3 MB"). Cached; resamples every 3 s.
void BB_MemoryCounterText(char* text, unsigned size);
// Allocator snapshot taken fresh on every call (no caching). `freeBytes` counts
// free chunks plus the heap room still available from sbrk, `topBlock` is the
// largest contiguous block at the top of the heap (top chunk + sbrk room).
struct BBMemStats {
    bool valid;
    unsigned long long freeBytes;
    unsigned long long topBlock;
    unsigned long long inUse;
    unsigned long long arena;
};
void BB_MemoryStats(BBMemStats* out);
