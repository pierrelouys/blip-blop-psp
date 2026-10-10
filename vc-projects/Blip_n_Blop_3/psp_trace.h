#pragma once

#ifdef BLIP_PSP
#include <pspiofilemgr.h>
#include <cstring>

// Use PSP kernel file I/O rather than the C++ log stream. Each record is
// opened, appended, and closed, so the last trace survives a hang/crash.
inline void BB3PspTrace(const char* message) {
    const char* path = "BlipBlop_PSP_trace.log";
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_APPEND, 0777);
    if (fd < 0) return;
    if (message) sceIoWrite(fd, message, std::strlen(message));
    sceIoWrite(fd, "\r\n", 2);
    sceIoClose(fd);
}

inline void BB3PspTraceReset() {
    const char* path = "BlipBlop_PSP_trace.log";
    SceUID fd = sceIoOpen(path, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return;
    const char* initial = "PSP native trace started\r\n";
    sceIoWrite(fd, initial, std::strlen(initial));
    sceIoClose(fd);
}
#else
inline void BB3PspTrace(const char*) {}
inline void BB3PspTraceReset() {}
#endif
