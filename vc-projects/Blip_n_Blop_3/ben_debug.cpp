#include "ben_debug.h"

#ifdef BLIP_PSP
#include <SDL2/SDL.h>
#include <cstddef>
#include <streambuf>

namespace {
// Match the SDL2 PSP sample: report diagnostics with SDL_Log rather than
// calling pspdebug screen APIs that are not part of Steel Blossom's SDL link.
class SdlLogStreamBuf final : public std::streambuf {
public:
    SdlLogStreamBuf() : used_(0) {}

protected:
    std::streamsize xsputn(const char* data, std::streamsize count) override {
        if (!data || count <= 0)
            return 0;
        for (std::streamsize i = 0; i < count; ++i)
            append(data[i]);
        return count;
    }

    int_type overflow(int_type ch) override {
        if (!traits_type::eq_int_type(ch, traits_type::eof()))
            append(traits_type::to_char_type(ch));
        return traits_type::not_eof(ch);
    }

    int sync() override {
        flushLine();
        return 0;
    }

private:
    void append(char c) {
        if (c == '\n') {
            flushLine();
            return;
        }
        if (used_ + 1 >= sizeof(line_))
            flushLine();
        line_[used_++] = c;
    }

    void flushLine() {
        if (used_ == 0)
            return;
        line_[used_] = '\0';
        SDL_Log("%s", line_);
        used_ = 0;
    }

    char line_[512];
    size_t used_;
};

SdlLogStreamBuf sdlLogStreamBuf;
std::ostream sdlLogStream(&sdlLogStreamBuf);
}  // namespace

std::ostream& debug = sdlLogStream;

#else

namespace {
std::ofstream debugFile(FILE_LOG);
}
std::ostream& debug = debugFile;

#endif

namespace {
struct DebugAutoFlush {
    DebugAutoFlush() {
#ifndef BLIP_PSP
        debug << std::unitbuf;
#endif
    }
};

DebugAutoFlush debugAutoFlush;
}  // namespace
