#include "ben_debug.h"

// The legacy debug stream is also controlled by the opt-in file-logging
// setting; constructing it must not create BlipBlop.log on a normal launch.
std::ofstream debug;

void SetDebugFileLogging(bool enabled) {
    if (enabled) {
        if (!debug.is_open()) {
            debug.clear();
            debug.open(FILE_LOG, std::ios::out | std::ios::trunc);
        }
    } else if (debug.is_open()) {
        debug.flush();
        debug.close();
        debug.clear();
    }
}
