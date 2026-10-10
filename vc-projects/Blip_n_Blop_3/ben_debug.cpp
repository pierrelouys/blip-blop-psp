#include "ben_debug.h"

#if defined(BLIP_PSP) || defined(__PSP__)
#include <pspdebug.h>
#include <streambuf>

namespace {
// Mirror the existing debug stream to both BlipBlop.log and the PSPSDK debug
// screen. The screen output uses PSPSDK's documented pspDebugScreenPrintData()
// API, which the SDK itself uses inside pspDebugScreenPrintf().
class PspFileAndScreenStreamBuf final : public std::streambuf {
public:
    explicit PspFileAndScreenStreamBuf(const char* path) : file_(path) {}

protected:
    std::streamsize xsputn(const char* data, std::streamsize count) override {
        if (data == nullptr || count <= 0) {
            return 0;
        }
        file_.write(data, count);
        pspDebugScreenPrintData(data, static_cast<int>(count));
        return count;
    }

    int_type overflow(int_type ch) override {
        if (traits_type::eq_int_type(ch, traits_type::eof())) {
            return traits_type::not_eof(ch);
        }
        const char c = traits_type::to_char_type(ch);
        file_.put(c);
        pspDebugScreenPrintData(&c, 1);
        return ch;
    }

    int sync() override {
        file_.flush();
        return 0; // A disk-log failure must not suppress PSP screen diagnostics.
    }

private:
    std::ofstream file_;
};

PspFileAndScreenStreamBuf pspDebugBuffer(FILE_LOG);
std::ostream pspDebugStream(&pspDebugBuffer);
}  // namespace

std::ostream& debug = pspDebugStream;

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
