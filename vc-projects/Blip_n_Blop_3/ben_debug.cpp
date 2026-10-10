#include "ben_debug.h"

#ifdef BLIP_PSP
namespace {
// SDL owns the PSP display after SDL_Init. A pspDebugScreen-backed ostream
// can therefore appear to stop logging even while startup continues. Keep a
// durable log on the Memory Stick that can be inspected after an early exit.
std::ofstream debugFile("ms0:/BlipBlop.log", std::ios::out | std::ios::trunc);
}
std::ostream& debug = debugFile;
#else

namespace {
std::ofstream debugFile(FILE_LOG);
}
std::ostream& debug = debugFile;

#endif

namespace {
struct DebugAutoFlush {
    DebugAutoFlush() { debug << std::unitbuf; }
};

DebugAutoFlush debugAutoFlush;
}  // namespace
