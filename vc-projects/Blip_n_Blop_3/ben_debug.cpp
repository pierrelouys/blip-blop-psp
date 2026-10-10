#include "ben_debug.h"

#ifdef BLIP_PSP
#include <pspdebug.h>
#include <streambuf>

namespace {
// PSPSDK's own debug-screen output path. This avoids std::ofstream/file I/O
// during PSP startup while keeping existing `debug << ...` call sites intact.
class PspDebugScreenStreamBuf final : public std::streambuf {
protected:
    std::streamsize xsputn(const char* data, std::streamsize count) override {
        if (data && count > 0) {
            pspDebugScreenPrintData(data, static_cast<int>(count));
        }
        return count;
    }

    int_type overflow(int_type ch) override {
        if (!traits_type::eq_int_type(ch, traits_type::eof())) {
            const char c = traits_type::to_char_type(ch);
            pspDebugScreenPrintData(&c, 1);
        }
        return traits_type::not_eof(ch);
    }

    int sync() override { return 0; }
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
