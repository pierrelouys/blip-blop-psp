#include "ben_debug.h"

#ifdef BLIP_PSP
#include <pspdebug.h>
#include <streambuf>
#include <stdio.h>

namespace {
// Keep a persistent file log as well as the PSPSDK debug screen. SDL_Init
// takes over the PSP display, so debug-screen output alone is invisible after
// video startup; the file log remains available when an asset open fails.
class PspDebugScreenStreamBuf final : public std::streambuf {
    FILE* log_ = nullptr;

    void writeLog(const char* data, size_t count) {
        if (!log_) log_ = fopen(FILE_LOG, "wb");
        if (log_ && data && count) {
            fwrite(data, 1, count, log_);
            fflush(log_);
        }
    }

protected:
    std::streamsize xsputn(const char* data, std::streamsize count) override {
        if (data && count > 0) {
            pspDebugScreenPrintData(data, static_cast<int>(count));
            writeLog(data, static_cast<size_t>(count));
        }
        return count;
    }

    int_type overflow(int_type ch) override {
        if (!traits_type::eq_int_type(ch, traits_type::eof())) {
            const char c = traits_type::to_char_type(ch);
            pspDebugScreenPrintData(&c, 1);
            writeLog(&c, 1);
        }
        return traits_type::not_eof(ch);
    }

    int sync() override {
        if (log_) fflush(log_);
        return 0;
    }
};

PspDebugScreenStreamBuf pspDebugScreenStreamBuf;
std::ostream pspDebugScreenStream(&pspDebugScreenStreamBuf);
}  // namespace

std::ostream& debug = pspDebugScreenStream;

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
