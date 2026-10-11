#pragma once

#include <cstdarg>

// Duplicates diagnostics to stderr (selected useful lines only) and to
// bb-diagnostics.log in the application's current working directory.
void BB_DiagInit();
void BB_DiagPrintf(const char* format, ...);
void BB_DiagVPrintf(const char* format, va_list args);
void BB_DiagFlush();
void BB_DiagClose();

// Current newlib allocator statistics (libc heap).
void BB_DiagMemorySnapshot(const char* context);
// Expensive, explicit probe of user-partition allocations plus libc statistics.
// Uses PSP sysmem allocations; unlike pspSdkTotalFreeUserMemSize(), it does not
// disable interrupts. The temporary allocations are released before returning.
void BB_DiagMemoryProbeSnapshot(const char* context);
