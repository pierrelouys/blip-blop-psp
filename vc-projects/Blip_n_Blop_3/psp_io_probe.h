#pragma once

// PSP startup file-I/O isolation probe. This deliberately opens/closes (but
// does not read or modify) bb.scr and uk.dat through each API used by the game.
// The last visible "begin" line identifies a call that blocks.
#ifdef BLIP_PSP
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <pspiofilemgr.h>
#include <unistd.h>
#include "ben_debug.h"

inline void PSPProbeOneFileAPI(const char* stage, const char* path) {
    debug << "IOPROBE [" << stage << "] POSIX open begin: " << path << "\n";
    errno = 0;
    int fd = ::open(path, O_RDONLY);
    int openErrno = errno;
    debug << "IOPROBE [" << stage << "] POSIX open returned fd=" << fd
          << " errno=" << openErrno << "\n";
    if (fd >= 0) {
        debug << "IOPROBE [" << stage << "] POSIX close begin: " << path << "\n";
        int rc = ::close(fd);
        debug << "IOPROBE [" << stage << "] POSIX close returned " << rc << "\n";
    }

    debug << "IOPROBE [" << stage << "] stdio fopen begin: " << path << "\n";
    errno = 0;
    FILE* fp = std::fopen(path, "rb");
    int fopenErrno = errno;
    debug << "IOPROBE [" << stage << "] stdio fopen returned "
          << (fp ? "non-null" : "NULL") << " errno=" << fopenErrno << "\n";
    if (fp) {
        debug << "IOPROBE [" << stage << "] stdio fclose begin: " << path << "\n";
        int rc = std::fclose(fp);
        debug << "IOPROBE [" << stage << "] stdio fclose returned " << rc << "\n";
    }

    debug << "IOPROBE [" << stage << "] ifstream open begin: " << path << "\n";
    std::ifstream in(path, std::ios::in | std::ios::binary);
    bool isOpen = in.is_open();
    debug << "IOPROBE [" << stage << "] ifstream open returned "
          << (isOpen ? "open" : "closed") << "\n";
    if (isOpen) {
        debug << "IOPROBE [" << stage << "] ifstream close begin: " << path << "\n";
        in.close();
        debug << "IOPROBE [" << stage << "] ifstream close returned\n";
    }

    debug << "IOPROBE [" << stage << "] sceIoOpen begin: " << path << "\n";
    SceUID nativeFd = sceIoOpen(path, PSP_O_RDONLY, 0);
    debug << "IOPROBE [" << stage << "] sceIoOpen returned fd=" << nativeFd << "\n";
    if (nativeFd >= 0) {
        debug << "IOPROBE [" << stage << "] sceIoClose begin: " << path << "\n";
        int rc = sceIoClose(nativeFd);
        debug << "IOPROBE [" << stage << "] sceIoClose returned " << rc << "\n";
    }
}

inline void PSPProbeFileOpenAPIs(const char* stage) {
    debug << "IOPROBE ===== stage begin: " << stage << " =====\n";
    PSPProbeOneFileAPI(stage, "data/bb.scr");
    PSPProbeOneFileAPI(stage, "data/uk.dat");
    debug << "IOPROBE ===== stage complete: " << stage << " =====\n";
}
#endif
