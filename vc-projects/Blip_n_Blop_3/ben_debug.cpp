#include "ben_debug.h"

std::ofstream debug(FILE_LOG);

namespace {
struct DebugAutoFlush {
    DebugAutoFlush() { debug << std::unitbuf; }
};

// Keep startup diagnostics on disk even if the game stops making progress.
DebugAutoFlush debugAutoFlush;
}  // namespace
