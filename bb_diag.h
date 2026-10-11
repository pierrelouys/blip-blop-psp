#pragma once

#include <cstdarg>
#include <cstddef>

// Duplicates diagnostics to stderr (selected useful lines only) and to
// bb-diagnostics.log in the application's current working directory.
void BB_DiagInit();
void BB_DiagPrintf(const char* format, ...);
void BB_DiagVPrintf(const char* format, va_list args);
void BB_DiagFlush();
void BB_DiagClose();

// Memory diagnostics deliberately separate allocator statistics from surface
// pixel payloads: they measure different things and should not be conflated.
void BB_DiagMemorySnapshot(const char* context);
void BB_DiagTrackSurfaceAllocated(std::size_t pixelBytes);
void BB_DiagTrackSurfaceReleased(std::size_t pixelBytes);
