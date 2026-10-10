#include "ben_debug.h"

#ifdef BLIP_PSP
namespace {
// Keep the log independent of SDL's display takeover. PPSSPP maps ms0:/ to
// its configured Memory Stick root, not necessarily the directory containing
// EBOOT.PBP. Fall back to the process working directory if that path cannot
// be opened, and write an immediate marker so an empty/missing log is visible.
std::ofstream debugFile;
const char* debugFilePath = "(not opened)";
struct OpenPspDebugFile {
    OpenPspDebugFile() {
        debugFile.open("ms0:/BlipBlop.log", std::ios::out | std::ios::trunc);
        if (debugFile.is_open()) {
            debugFilePath = "ms0:/BlipBlop.log";
        } else {
            debugFile.clear();
            debugFile.open("BlipBlop.log", std::ios::out | std::ios::trunc);
            if (debugFile.is_open())
                debugFilePath = "BlipBlop.log (working-directory fallback)";
        }
        if (debugFile.is_open()) {
            debugFile << "[BlipBlop] logger opened: " << debugFilePath << "\n";
            debugFile.flush();
        }
    }
};
OpenPspDebugFile openPspDebugFile;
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
