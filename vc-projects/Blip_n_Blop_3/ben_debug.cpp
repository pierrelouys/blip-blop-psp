#include "ben_debug.h"

// SDL owns the PSP display once SDL_INIT_VIDEO succeeds. Keep diagnostic output
// in a file instead of calling pspDebugScreenPrintData against that framebuffer.
namespace {
std::ofstream debugFile(FILE_LOG);
}

std::ostream& debug = debugFile;

namespace {
struct DebugAutoFlush {
    DebugAutoFlush() { debug << std::unitbuf; }
};

DebugAutoFlush debugAutoFlush;
}  // namespace
