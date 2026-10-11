#pragma once

#include <cstdarg>

// Duplicates diagnostics to stderr (selected useful lines only) and to
// bb-diagnostics.log in the application's current working directory.
void BB_DiagInit();
void BB_DiagPrintf(const char* format, ...);
void BB_DiagVPrintf(const char* format, va_list args);
void BB_DiagFlush();
void BB_DiagClose();

// Cheap newlib allocator statistics; safe to call during graphics loading.
void BB_DiagMemorySnapshot(const char* context);

// Expensive PSP-wide memory probe. Call only at named checkpoints, never per asset.
void BB_DiagPspMemoryCheckpoint(const char* context);
