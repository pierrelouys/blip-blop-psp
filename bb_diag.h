#pragma once

#include <cstdarg>

// Duplicates diagnostics to stderr (selected useful lines only) and to
// bb-diagnostics.log in the application's current working directory.
void BB_DiagInit();
void BB_DiagPrintf(const char* format, ...);
// Log free PSP user-partition memory; a no-op on non-PSP builds.
void BB_DiagMemory(const char* context);
void BB_DiagVPrintf(const char* format, va_list args);
void BB_DiagFlush();
void BB_DiagClose();
