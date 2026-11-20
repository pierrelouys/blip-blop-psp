#include "ben_debug.h"

#include <streambuf>
#include <cstdio>
#include <chrono>
#if defined(__PSP__)
#include <pspkernel.h>
#endif

namespace {
// Prefixes every log line with seconds since first use: [  12.345]
class TimestampBuf : public std::streambuf {
public:
    explicit TimestampBuf(std::streambuf* sink) : sink_(sink), atLineStart_(true) {}
protected:
    int_type overflow(int_type c) override {
        if (c == traits_type::eof()) return traits_type::not_eof(c);
        if (atLineStart_) {
            char ts[24];
            const unsigned long long ms = NowMs();
            int n = std::snprintf(ts, sizeof(ts), "[%4llu.%03llu] ", ms / 1000ULL, ms % 1000ULL);
            sink_->sputn(ts, n);
            atLineStart_ = false;
        }
        if (c == '\n') atLineStart_ = true;
        return sink_->sputc((char)c) == traits_type::eof() ? traits_type::eof() : c;
    }
    std::streamsize xsputn(const char* s, std::streamsize n) override {
        for (std::streamsize i = 0; i < n; i++)
            if (overflow((unsigned char)s[i]) == traits_type::eof()) return i;
        return n;
    }
    int sync() override { return sink_->pubsync(); }
private:
    static unsigned long long NowMs() {
#if defined(__PSP__)
        static unsigned long long t0 = sceKernelGetSystemTimeWide();
        return (sceKernelGetSystemTimeWide() - t0) / 1000ULL;
#else
        static const auto t0 = std::chrono::steady_clock::now();
        return (unsigned long long)std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
#endif
    }
    std::streambuf* sink_;
    bool atLineStart_;
};
TimestampBuf* g_tsBuf = 0;
}

// The legacy debug stream is also controlled by the opt-in file-logging
// setting; constructing it must not create BlipBlop.log on a normal launch.
std::ofstream debug;

void SetDebugFileLogging(bool enabled) {
    if (enabled) {
        if (!debug.is_open()) {
            debug.clear();
            debug.open(FILE_LOG, std::ios::out | std::ios::trunc);
            if (debug.is_open() && !g_tsBuf) {
                // Wrap the ofstream's own filebuf; it stays the sink across reopen.
                g_tsBuf = new TimestampBuf(debug.rdbuf());
                static_cast<std::ios&>(debug).rdbuf(g_tsBuf);
            }
        }
    } else if (debug.is_open()) {
        debug.flush();
        debug.close();
        debug.clear();
    }
}
