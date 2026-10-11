#pragma once

#include <cstdarg>

// Duplicates diagnostics to stderr (selected useful lines only) and to
// bb-diagnostics.log in the application's current working directory.
void BB_DiagInit();
void BB_DiagPrintf(const char* format, ...);
void BB_DiagVPrintf(const char* format, va_list args);
void BB_DiagFlush();
void BB_DiagClose();

// Current newlib allocator statistics on PSP (heap, not kernel-partition free space).
void BB_DiagMemorySnapshot(const char* context);
