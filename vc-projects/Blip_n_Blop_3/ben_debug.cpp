#include "ben_debug.h"

#include <cstdio>

std::ofstream debug(FILE_LOG);

namespace {
struct DebugAutoFlush {
    DebugAutoFlush() {
        debug << std::unitbuf;
        debug << "[trace] logger initialized; automatic flush enabled; is_open="
              << debug.is_open() << "\n";
        debug.flush();
        if (!debug.is_open()) std::fprintf(stderr, "BlipBlop.log could not be opened\n");
    }
};
DebugAutoFlush debugAutoFlush;
}
