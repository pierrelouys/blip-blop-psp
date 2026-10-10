#pragma once

#include <cstdio>
#include <cstring>

// The regular BlipBlop.log stream stops at the last successful checkpoint.
// Open/close this independent trace for each event so every checkpoint is
// committed even if the process hangs or the C++ stream becomes unusable.
inline void PSPTrace(const char* message) {
#if defined(BLIP_PSP)
    FILE* file = std::fopen("BlipBlop.trace", "a");
    if (!file) return;
    std::fputs(message, file);
    std::fputc('\n', file);
    std::fflush(file);
    std::fclose(file);
#else
    (void)message;
#endif
}
