#include "bb_diag.h"
#include "bb_perf.h"
#include "fmod.h"

#include <SDL2/SDL_mixer.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <new>

#if defined(__PSP__)
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <pspkernel.h>
#include <pspaudio.h>
#include <psputility.h>
#include <psputils.h>
#include <pspmp3.h>
#endif

#if defined(__PSP__)
// One MP3 file prepared for sceMp3 playback (filled by HwProbeTrack).
struct BBHwMp3Track {
    char path[256];
    int start;  // file offset of the first real audio frame
    int end;    // file offset one past the last audio byte
    int rate;   // Hz, from the first frame header
    int loops;  // -1 loop forever, 0 play once
};
#endif

namespace {
// Focused diagnostics for the PSP/PPSSPP audio-thread crash. Keep these logs
// on the calling thread, not inside SDL_mixer's real-time audio callback.
void AudioDiag(const char* format, ...) {
    char message[1024];
    va_list args;
    va_start(args, format);
    std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    BB_DiagPrintf("[BB-DIAG] %s", message);
}

// MPEG audio files can have junk/padding before the first frame. This is
// important for the game's .zik assets: gameover.zik is a valid MPEG-1 Layer III
// stream, but its first 417 bytes are zero-filled, so extension-based loading
// misidentifies it as a tracker module. Validate the MPEG header and the next
// frame, then start SDL_mixer exactly at the first frame.
size_t Mp3FrameLength(const Uint8* p, size_t remaining) {
    if (!p || remaining < 4) return 0;
    const unsigned int h = (static_cast<unsigned int>(p[0]) << 24) |
                           (static_cast<unsigned int>(p[1]) << 16) |
                           (static_cast<unsigned int>(p[2]) << 8) |
                           static_cast<unsigned int>(p[3]);
    if ((h & 0xFFE00000u) != 0xFFE00000u) return 0;  // 11-bit sync

    const unsigned int version = (h >> 19) & 0x3u;
    const unsigned int layer = (h >> 17) & 0x3u;
    const unsigned int bitrate_index = (h >> 12) & 0xFu;
    const unsigned int sample_index = (h >> 10) & 0x3u;
    const unsigned int padding = (h >> 9) & 0x1u;
    if (version == 1 || layer != 1 || bitrate_index == 0 ||
        bitrate_index == 15 || sample_index == 3) {
        return 0;
    }

    static const int mpeg1_l3_kbps[16] = {
        0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
    static const int mpeg2_l3_kbps[16] = {
        0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
    static const int sample_rates[3] = {44100, 48000, 32000};
    int sample_rate = sample_rates[sample_index];
    if (version == 2) sample_rate /= 2;       // MPEG-2
    else if (version == 0) sample_rate /= 4;  // MPEG-2.5
    const int bitrate = (version == 3 ? mpeg1_l3_kbps[bitrate_index]
                                      : mpeg2_l3_kbps[bitrate_index]) * 1000;
    const int coefficient = version == 3 ? 144 : 72;
    const size_t frame_length = static_cast<size_t>(coefficient * bitrate / sample_rate + padding);
    return frame_length >= 4 ? frame_length : 0;
}

size_t FindMp3FrameOffset(const Uint8* data, size_t bytes) {
    for (size_t i = 0; i + 4 <= bytes; ++i) {
        const size_t frame_length = Mp3FrameLength(data + i, bytes - i);
        if (!frame_length || i + frame_length + 4 > bytes) continue;
        if (Mp3FrameLength(data + i + frame_length,
                           bytes - i - frame_length) != 0) {
            return i;
        }
    }
    return static_cast<size_t>(-1);
}

#if !defined(__PSP__)
// Original FMOD 3 detected music formats from file contents. SDL_mixer's
// filename-based loader can mistake the game's .zik files for tracker modules,
// so sniff file contents and explicitly select a decoder first.
Mix_Music* LoadMusicBySignature(const char* filename) {
    if (!filename) {
        AudioDiag("music.load: null filename");
        return nullptr;
    }
    AudioDiag("music.load: begin path='%s'", filename);

    // Read enough to find MP3 frame headers behind legacy padding, while keeping
    // memory usage tiny on the PSP-1000.
    Uint8 header[8192] = {};
    size_t bytes = 0;
    SDL_RWops* probe = SDL_RWFromFile(filename, "rb");
    if (probe) {
        bytes = SDL_RWread(probe, header, 1, sizeof(header));
        SDL_RWclose(probe);
    } else {
        AudioDiag("music.load: probe open failed path='%s' SDL='%s'",
                  filename, SDL_GetError());
    }
    AudioDiag("music.load: probe bytes=%lu prefix=%02x %02x %02x %02x",
              static_cast<unsigned long>(bytes), header[0], header[1],
              header[2], header[3]);

    Mix_MusicType type = MUS_NONE;
    size_t music_offset = 0;
    if (bytes >= 12 && std::memcmp(header, "RIFF", 4) == 0 &&
        std::memcmp(header + 8, "WAVE", 4) == 0) {
        type = MUS_WAV;
    } else if (bytes >= 4 && std::memcmp(header, "OggS", 4) == 0) {
        type = MUS_OGG;
    } else if (bytes >= 4 && std::memcmp(header, "fLaC", 4) == 0) {
        type = MUS_FLAC;
    } else if (bytes >= 3 && std::memcmp(header, "ID3", 3) == 0) {
        type = MUS_MP3;
    } else if (bytes >= 4 && std::memcmp(header, "MThd", 4) == 0) {
        type = MUS_MID;
    } else if (bytes >= 17 &&
               std::memcmp(header, "Extended Module: ", 17) == 0) {
        type = MUS_MOD;
    } else if (bytes >= 4 && std::memcmp(header, "IMPM", 4) == 0) {
        type = MUS_MOD;
    } else if (bytes >= 48 && std::memcmp(header + 44, "SCRM", 4) == 0) {
        type = MUS_MOD;
    } else {
        // Validate MPEG frame headers across the prefix instead of searching
        // only the first few bytes: some .zik assets start with a zero-filled
        // frame-sized block before the actual MP3 frames.
        const size_t mp3_offset = FindMp3FrameOffset(header, bytes);
        if (mp3_offset != static_cast<size_t>(-1)) {
            type = MUS_MP3;
            music_offset = mp3_offset;
        }
        // ProTracker / FastTracker MOD files store their format tag at 1080.
        if (type == MUS_NONE && bytes >= 1084) {
            const char* tag = reinterpret_cast<const char*>(header + 1080);
            if (std::memcmp(tag, "M.K.", 4) == 0 ||
                std::memcmp(tag, "M!K!", 4) == 0 ||
                std::memcmp(tag, "4CHN", 4) == 0 ||
                std::memcmp(tag, "6CHN", 4) == 0 ||
                std::memcmp(tag, "8CHN", 4) == 0 ||
                std::memcmp(tag, "FLT4", 4) == 0 ||
                std::memcmp(tag, "FLT8", 4) == 0) {
                type = MUS_MOD;
            }
        }
    }

    AudioDiag("music.load: detected type=%d offset=%lu",
              static_cast<int>(type), static_cast<unsigned long>(music_offset));

    if (type != MUS_NONE) {
        SDL_RWops* src = SDL_RWFromFile(filename, "rb");
        if (!src) {
            AudioDiag("music.load: reopen failed path='%s' SDL='%s'",
                      filename, SDL_GetError());
            return nullptr;
        }
        if (music_offset != 0) {
            const Sint64 seek_result = SDL_RWseek(
                src, static_cast<Sint64>(music_offset), RW_SEEK_SET);
            AudioDiag("music.load: seek offset=%lu result=%ld",
                      static_cast<unsigned long>(music_offset),
                      static_cast<long>(seek_result));
            if (seek_result < 0) {
                AudioDiag("music.load: seek failed SDL='%s'", SDL_GetError());
                SDL_RWclose(src);
                return nullptr;
            }
        }
        AudioDiag("music.load: decoder begin type=%d", static_cast<int>(type));
        Mix_Music* music = Mix_LoadMUSType_RW(src, type, 1);
        AudioDiag("music.load: decoder end music=%p error='%s'",
                  static_cast<void*>(music), Mix_GetError());
        if (music) return music;
        BB_DiagPrintf(
                     "SDL_mixer detected music type %d at byte %lu in '%s' but its decoder failed: %s\n",
                     static_cast<int>(type),
                     static_cast<unsigned long>(music_offset), filename, Mix_GetError());
        // Don't let extension-based probing misroute a recognised MP3 .zik to
        // ModPlug. Return cleanly if this SDL_mixer build lacks the MP3 decoder.
        return nullptr;
    }

    // Keep SDL_mixer's regular extension-based probing only for unknown files.
    AudioDiag("music.load: fallback decoder begin path='%s'", filename);
    Mix_Music* music = Mix_LoadMUS(filename);
    AudioDiag("music.load: fallback decoder end music=%p error='%s'",
              static_cast<void*>(music), Mix_GetError());
    return music;
}

#endif  // !__PSP__

#if defined(__PSP__)
// ---------------------------------------------------------------------------
// Hardware MP3 music: sceMp3 (libmp3) decodes on the Media Engine.
//
// Design:
//   * Opening a stream only probes the file (ID3 tags, first real frame, sample
//     rate). sceMp3 allows 2 handles at once and the game keeps every track of
//     a bank open, so the decoder handle is reserved on Play and released on
//     Stop. One track plays at a time, as with SDL_mixer music.
//   * Music bypasses SDL_mixer entirely. A feeder thread reads the file, hands
//     the data to libmp3, and sends each decoded frame (1152 stereo S16 samples,
//     a multiple of 64 as sceAudio requires) straight to a hardware audio channel
//     of its own with sceAudioOutputBlocking(). The channel runs at 44.1 kHz, so
//     the music files are 44.1 kHz MP3 and no resampling happens. The hardware
//     mixes that channel with SDL's channel (sound effects at the mixer's own,
//     lower rate), and the call blocks while the previous frame plays, which
//     paces the feeder.
//   * Volume is the hardware channel's volume (0..PSP_AUDIO_VOLUME_MAX); it does
//     not follow Mix_VolumeMusic().
//   * There is no software fallback on PSP. Anything that goes wrong is written
//     to the log and the program aborts (HwFatal).
// ---------------------------------------------------------------------------
[[noreturn]] void HwFatal(const char* format, ...) {
    char message[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    // "FAILED" makes BB_DiagPrintf echo the line to stderr as well as the log.
    BB_DiagPrintf("[BB-DIAG] hwmusic: FATAL: %s -- FAILED, aborting\n", message);
    BB_DiagFlush();
    BB_DiagClose();
    std::abort();
    for (;;) sceKernelExitGame();
}

constexpr int kHwMp3BufBytes = 16384;     // input buffer: multiple of 64, >= 8192
constexpr int kHwMp3BufAlloc = 16384 + 1536;  // + 1472 B libmp3 workspace, rounded to 64
constexpr int kHwPcmBufBytes = 9216;      // libmp3 minimum (2 x 1152 x 2 x 2)
constexpr int kHwFrameSamples = 1152;     // MPEG-1 Layer III frame; 18 x 64
constexpr int kHwMaxFrameBytes = kHwFrameSamples * 4;  // one frame of stereo S16
constexpr int kHwRate = 44100;            // sceAudio channels are fixed at 44.1 kHz
constexpr int kHwPrewarmFrames = 4;       // decoded (not played) by a silent prewarm

struct HwMusic {
    bool ready = false;                  // modules loaded, resources and thread created
    SceUID sema = -1;                    // guards handle/fd/state against the feeder thread
    SceUID wake = -1;                    // signalled to wake the idle feeder at once
    SceUID thread = -1;
    volatile bool quit = false;
    std::atomic<bool> active{false};     // a handle is reserved
    std::atomic<bool> audible{false};    // frames go to the audio channel (else decoded only for prewarm)
    std::atomic<bool> finished{false};   // non-looping track fully decoded
    const BBHwMp3Track* track = nullptr;
    int handle = -1;
    int fd = -1;
    int channel = -1;                    // hardware audio channel, -1 when none is reserved
    int frameBytes = 0;
    unsigned int frames = 0;             // decoded this play (feeder thread / main under sema)
    std::atomic<int> volume{PSP_AUDIO_VOLUME_MAX};
    alignas(64) Uint8 mp3Buf[kHwMp3BufAlloc];
    alignas(64) Uint8 pcmBuf[kHwPcmBufBytes];
};
HwMusic g_hw;

// ---- file probing ----------------------------------------------------------

// Reads up to `max` bytes at `offset`. Returns the count (short only at EOF) or -1.
long HwReadAt(int fd, long offset, void* dst, long max) {
    if (lseek(fd, static_cast<off_t>(offset), SEEK_SET) != static_cast<off_t>(offset)) return -1;
    long got = 0;
    while (got < max) {
        const ssize_t n = read(fd, static_cast<Uint8*>(dst) + got, static_cast<size_t>(max - got));
        if (n < 0) return -1;
        if (n == 0) break;
        got += n;
    }
    return got;
}

int Mp3HeaderSampleRate(const Uint8* p) {
    const unsigned int version = (p[1] >> 3) & 0x3u;
    const unsigned int sample_index = (p[2] >> 2) & 0x3u;
    static const int rates[3] = {44100, 48000, 32000};
    int rate = rates[sample_index % 3u];
    if (version == 2) rate /= 2;
    else if (version == 0) rate /= 4;
    return rate;
}

// True when the frame is a Xing/Info/VBRI tag frame: a silent frame that holds
// no music. It is skipped so a looping track doesn't replay it every cycle.
bool Mp3IsInfoFrame(const Uint8* p, size_t frame_length) {
    const unsigned int version = (p[1] >> 3) & 0x3u;
    const bool crc = (p[1] & 1u) == 0;
    const bool mono = ((p[3] >> 6) & 0x3u) == 3u;
    const size_t side = version == 3 ? (mono ? 17 : 32) : (mono ? 9 : 17);
    const size_t at = 4 + (crc ? 2 : 0) + side;
    if (at + 4 <= frame_length &&
        (std::memcmp(p + at, "Xing", 4) == 0 || std::memcmp(p + at, "Info", 4) == 0)) {
        return true;
    }
    return 36 + 4 <= frame_length && std::memcmp(p + 36, "VBRI", 4) == 0;
}

void HwProbeTrack(const char* path, int loops, BBHwMp3Track* out) {
    if (!path || !*path) HwFatal("stream.open: empty path");
    if (std::strlen(path) >= sizeof(out->path)) HwFatal("stream.open: path too long '%s'", path);

    const int fd = open(path, O_RDONLY);
    if (fd < 0) HwFatal("stream.open: cannot open '%s' (errno %d)", path, errno);
    const off_t size = lseek(fd, 0, SEEK_END);
    if (size <= 0 || size > INT32_MAX) HwFatal("stream.open: bad size %ld for '%s'", static_cast<long>(size), path);

    // ID3v2 tag at the start (libmp3 cannot skip tags itself).
    long audio_start = 0;
    Uint8 id3[10];
    if (HwReadAt(fd, 0, id3, 10) == 10 && std::memcmp(id3, "ID3", 3) == 0) {
        if ((id3[6] | id3[7] | id3[8] | id3[9]) & 0x80) HwFatal("stream.open: corrupt ID3v2 size in '%s'", path);
        audio_start = 10 + ((static_cast<long>(id3[6]) << 21) | (static_cast<long>(id3[7]) << 14) |
                            (static_cast<long>(id3[8]) << 7) | static_cast<long>(id3[9]));
        if (id3[5] & 0x10) audio_start += 10;  // footer present
    }
    // ID3v1 tag at the end.
    long audio_end = static_cast<long>(size);
    Uint8 v1[3];
    if (audio_end - audio_start >= 128 && HwReadAt(fd, audio_end - 128, v1, 3) == 3 &&
        std::memcmp(v1, "TAG", 3) == 0) {
        audio_end -= 128;
    }
    if (audio_start >= audio_end) HwFatal("stream.open: no audio data in '%s'", path);

    // First real frame: skip padding/junk, require two consecutive valid headers.
    Uint8 window[8192];
    long want = audio_end - audio_start;
    if (want > static_cast<long>(sizeof(window))) want = static_cast<long>(sizeof(window));
    const long got = HwReadAt(fd, audio_start, window, want);
    if (got <= 0) HwFatal("stream.open: read failed at %ld in '%s' (errno %d)", audio_start, path, errno);
    const size_t offset = FindMp3FrameOffset(window, static_cast<size_t>(got));
    if (offset == static_cast<size_t>(-1)) {
        HwFatal("stream.open: no MPEG Layer III frame within %ld bytes after offset %ld in '%s'",
                got, audio_start, path);
    }
    const size_t frame_length = Mp3FrameLength(window + offset, static_cast<size_t>(got) - offset);
    long start = audio_start + static_cast<long>(offset);
    if (Mp3IsInfoFrame(window + offset, frame_length)) start += static_cast<long>(frame_length);
    const int rate = Mp3HeaderSampleRate(window + offset);
    close(fd);

    // libmp3 cannot resample and the hardware audio channel is fixed at 44.1 kHz.
    if (rate != kHwRate) {
        HwFatal("stream.open: '%s' is %d Hz but music must be %d Hz (sceMp3 cannot resample)",
                path, rate, kHwRate);
    }

    std::strcpy(out->path, path);
    out->start = static_cast<int>(start);
    out->end = static_cast<int>(audio_end);
    out->rate = rate;
    out->loops = loops;
}

// ---- decoder ---------------------------------------------------------------

// Hands file data to libmp3 when it asks for it (or unconditionally for the
// very first fill). Caller holds g_hw.sema.
void HwFeed(bool force) {
    const int h = g_hw.handle;
    if (!force) {
        const int need = sceMp3CheckStreamDataNeeded(h);
        if (need < 0) HwFatal("sceMp3CheckStreamDataNeeded=0x%08x in '%s'", static_cast<unsigned>(need), g_hw.track->path);
        if (need == 0) return;
    }
    SceUChar8* dst = nullptr;
    SceInt32 writable = 0, src_pos = 0;
    const int r = sceMp3GetInfoToAddStreamData(h, &dst, &writable, &src_pos);
    if (r < 0) HwFatal("sceMp3GetInfoToAddStreamData=0x%08x in '%s'", static_cast<unsigned>(r), g_hw.track->path);
    if (writable <= 0 || !dst) {
        if (force) HwFatal("sceMp3GetInfoToAddStreamData offered no space for the first fill in '%s'", g_hw.track->path);
        return;
    }
    const BBHwMp3Track* t = g_hw.track;
    if (src_pos < t->start || src_pos > t->end) {
        HwFatal("libmp3 asked for offset %d outside [%d,%d] in '%s'", src_pos, t->start, t->end, t->path);
    }
    if (src_pos + writable > t->end) writable = t->end - src_pos;
    if (writable <= 0) return;
    const long n = HwReadAt(g_hw.fd, src_pos, dst, writable);
    if (n < 0) HwFatal("read of %d bytes at %d failed in '%s' (errno %d)", writable, src_pos, t->path, errno);
    if (n != writable) HwFatal("short read %ld/%d at %d in '%s'", n, writable, src_pos, t->path);
    // The Media Engine reads this buffer behind the CPU cache.
    sceKernelDcacheWritebackInvalidateRange(dst, static_cast<unsigned int>(n));
    if (force) {
        // First fill: record exactly what libmp3 is about to parse in sceMp3Init.
        AudioDiag("music.hw: first fill path='%s' src_pos=%d bytes=%ld start=%d end=%d head=%02x %02x %02x %02x %02x %02x %02x %02x",
                  t->path, src_pos, n, t->start, t->end, dst[0], dst[1], dst[2], dst[3], dst[4], dst[5], dst[6], dst[7]);
        BB_DiagFlush();
    }
    const int nr = sceMp3NotifyAddStreamData(h, static_cast<SceInt32>(n));
    if (nr < 0) HwFatal("sceMp3NotifyAddStreamData=0x%08x in '%s'", static_cast<unsigned>(nr), t->path);
}

// Decodes one MPEG frame and, when the track is audible, plays it on the hardware
// channel. sceAudioOutputBlocking() returns once the channel can take the frame,
// i.e. while the previous one is still playing, so this paces itself. Caller
// holds g_hw.sema.
void HwPumpOne() {
    HwFeed(false);
    SceShort16* pcm = nullptr;
    const int bytes = sceMp3Decode(g_hw.handle, &pcm);
    const BBHwMp3Track* t = g_hw.track;
    if (bytes < 0) {
        HwFatal("sceMp3Decode=0x%08x after %u frames in '%s'", static_cast<unsigned>(bytes), g_hw.frames, t->path);
    }
    if (bytes == 0) {
        if (t->loops != 0) HwFatal("sceMp3Decode returned 0 bytes in looping track '%s' after %u frames", t->path, g_hw.frames);
        g_hw.finished.store(true, std::memory_order_release);  // played once, now over
        return;
    }
    // Every frame must be exactly one channel buffer (the channel's sample count is fixed).
    if (!pcm || bytes != g_hw.frameBytes) {
        HwFatal("sceMp3Decode returned %d bytes (pcm=%p, expected %d) in '%s'", bytes, static_cast<void*>(pcm), g_hw.frameBytes, t->path);
    }
    // The Media Engine wrote this behind the CPU cache.
    sceKernelDcacheWritebackInvalidateRange(pcm, static_cast<unsigned int>(bytes));
    ++g_hw.frames;
    if (g_hw.audible.load(std::memory_order_relaxed)) {
        const int r = sceAudioOutputBlocking(g_hw.channel, g_hw.volume.load(std::memory_order_relaxed), pcm);
        if (r < 0) HwFatal("sceAudioOutputBlocking=0x%08x after %u frames in '%s'", static_cast<unsigned>(r), g_hw.frames, t->path);
    }
}

// One frame per lock: Play/Stop wait at most for the frame being played. While
// nothing is playing the thread idles on g_hw.wake (timed, so it also notices quit).
int HwThreadMain(SceSize, void*) {
    while (!g_hw.quit) {
        if (g_hw.active.load() && g_hw.audible.load() && !g_hw.finished.load()) {
            sceKernelWaitSema(g_hw.sema, 1, nullptr);
            if (g_hw.active.load() && g_hw.audible.load() && !g_hw.finished.load()) HwPumpOne();
            sceKernelSignalSema(g_hw.sema, 1);
        } else {
            SceUInt timeout = 20000;
            sceKernelWaitSema(g_hw.wake, 1, &timeout);
        }
    }
    sceKernelExitThread(0);
    return 0;
}

void HwEnsureInit() {
    if (g_hw.ready) return;
    int r = sceUtilityLoadModule(PSP_MODULE_AV_AVCODEC);
    if (r < 0 && static_cast<unsigned>(r) != SCE_ERROR_MODULE_ALREADY_LOADED) {
        HwFatal("sceUtilityLoadModule(AVCODEC)=0x%08x", static_cast<unsigned>(r));
    }
    r = sceUtilityLoadModule(PSP_MODULE_AV_MP3);
    if (r < 0 && static_cast<unsigned>(r) != SCE_ERROR_MODULE_ALREADY_LOADED) {
        HwFatal("sceUtilityLoadModule(MP3)=0x%08x", static_cast<unsigned>(r));
    }
    r = sceMp3InitResource();
    if (r < 0) HwFatal("sceMp3InitResource=0x%08x", static_cast<unsigned>(r));
    g_hw.sema = sceKernelCreateSema("bb_mp3_lock", 0, 1, 1, nullptr);
    if (g_hw.sema < 0) HwFatal("sceKernelCreateSema=0x%08x", static_cast<unsigned>(g_hw.sema));
    g_hw.wake = sceKernelCreateSema("bb_mp3_wake", 0, 0, 1, nullptr);
    if (g_hw.wake < 0) HwFatal("sceKernelCreateSema(wake)=0x%08x", static_cast<unsigned>(g_hw.wake));
    // Slightly more urgent than the game thread: the feeder spends nearly all of
    // its time blocked (file I/O, Media Engine), so it must never wait for a turn.
    const int main_priority = sceKernelGetThreadCurrentPriority();
    const int priority = main_priority > 9 ? main_priority - 1 : main_priority;
    g_hw.quit = false;
    g_hw.thread = sceKernelCreateThread("bb_mp3_feed", HwThreadMain, priority, 0x8000, THREAD_ATTR_USER, nullptr);
    if (g_hw.thread < 0) HwFatal("sceKernelCreateThread=0x%08x", static_cast<unsigned>(g_hw.thread));
    r = sceKernelStartThread(g_hw.thread, 0, nullptr);
    if (r < 0) HwFatal("sceKernelStartThread=0x%08x", static_cast<unsigned>(r));
    BB_PerfNoteMusicThread(static_cast<int>(g_hw.thread));
    g_hw.ready = true;
    AudioDiag("music.hw: ready feeder priority=%d (game thread %d)", priority, main_priority);
}

// Stops whatever hardware music is playing (global, like Mix_HaltMusic).
void HwStopAll() {
    if (!g_hw.ready) return;
    sceKernelWaitSema(g_hw.sema, 1, nullptr);  // the feeder is not inside libmp3 or sceAudio now
    if (g_hw.active.load()) {
        g_hw.active.store(false);
        g_hw.audible.store(false);
        if (g_hw.channel >= 0) {
            const int cr = sceAudioChRelease(g_hw.channel);
            if (cr < 0) HwFatal("sceAudioChRelease(%d)=0x%08x in '%s'", g_hw.channel, static_cast<unsigned>(cr), g_hw.track->path);
            g_hw.channel = -1;
        }
        const int r = sceMp3ReleaseMp3Handle(g_hw.handle);
        if (r < 0) HwFatal("sceMp3ReleaseMp3Handle=0x%08x in '%s'", static_cast<unsigned>(r), g_hw.track->path);
        close(g_hw.fd);
        AudioDiag("music.hw: stop path='%s' frames=%u", g_hw.track->path, g_hw.frames);
        g_hw.handle = -1;
        g_hw.fd = -1;
    }
    sceKernelSignalSema(g_hw.sema, 1);
}

// Starts `track` from its beginning. With audible=false the decoder is started
// and a few frames are decoded but no audio channel is reserved and nothing is
// played (used to prewarm at load time).
void HwStart(const BBHwMp3Track* track, bool audible) {
    HwStopAll();
    HwEnsureInit();
    sceKernelWaitSema(g_hw.sema, 1, nullptr);

    g_hw.fd = open(track->path, O_RDONLY);
    if (g_hw.fd < 0) HwFatal("play: cannot open '%s' (errno %d)", track->path, errno);

    SceMp3InitArg arg;
    std::memset(&arg, 0, sizeof(arg));
    arg.mp3StreamStart = track->start;
    arg.mp3StreamEnd = track->end;
    arg.mp3Buf = g_hw.mp3Buf;
    arg.mp3BufSize = kHwMp3BufBytes;
    arg.pcmBuf = g_hw.pcmBuf;
    arg.pcmBufSize = kHwPcmBufBytes;
    const int handle = sceMp3ReserveMp3Handle(&arg);
    if (handle < 0) HwFatal("sceMp3ReserveMp3Handle=0x%08x for '%s'", static_cast<unsigned>(handle), track->path);

    g_hw.track = track;
    g_hw.handle = handle;
    g_hw.frames = 0;
    g_hw.finished.store(false);

    HwFeed(true);
    int r = sceMp3Init(handle);
    if (r < 0) {
        HwFatal("sceMp3Init=0x%08x for '%s' (header said %d Hz, start=%d end=%d, mp3Buf=%p pcmBuf=%p)",
                static_cast<unsigned>(r), track->path, track->rate, track->start, track->end,
                static_cast<void*>(g_hw.mp3Buf), static_cast<void*>(g_hw.pcmBuf));
    }
    const int rate = sceMp3GetSamplingRate(handle);
    if (rate != track->rate) HwFatal("sceMp3GetSamplingRate=%d, header said %d, in '%s'", rate, track->rate, track->path);
    const int max_samples = sceMp3GetMaxOutputSample(handle);
    if (max_samples != kHwFrameSamples || max_samples * 4 > kHwMaxFrameBytes) {
        HwFatal("sceMp3GetMaxOutputSample=%d (expected %d) in '%s'", max_samples, kHwFrameSamples, track->path);
    }
    g_hw.frameBytes = max_samples * 4;
    // libmp3's default is to loop forever, so set it explicitly either way.
    r = sceMp3SetLoopNum(handle, track->loops < 0 ? -1 : 0);
    if (r < 0) HwFatal("sceMp3SetLoopNum=0x%08x for '%s'", static_cast<unsigned>(r), track->path);

    if (audible) {
        g_hw.channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, kHwFrameSamples, PSP_AUDIO_FORMAT_STEREO);
        if (g_hw.channel < 0) {
            HwFatal("sceAudioChReserve=0x%08x for '%s' (no free hardware audio channel?)",
                    static_cast<unsigned>(g_hw.channel), track->path);
        }
    }
    g_hw.audible.store(audible);
    g_hw.active.store(true);
    // Decode the first frame(s) here so any decoder problem shows up on this call,
    // not later on the feeder thread. An audible start plays one frame (the channel
    // takes it at once) and the feeder, woken below, supplies the rest; a prewarm
    // only decodes.
    const int prime = audible ? 1 : kHwPrewarmFrames;
    for (int i = 0; i < prime && !g_hw.finished.load(); ++i) HwPumpOne();
    sceKernelSignalSema(g_hw.sema, 1);
    if (audible) sceKernelSignalSema(g_hw.wake, 1);
    AudioDiag("music.hw: start path='%s' handle=%d rate=%d ch=%d bitrate=%d frame_bytes=%d loops=%d audible=%d",
              track->path, handle, rate, sceMp3GetMp3ChannelNum(handle), sceMp3GetBitRate(handle),
              g_hw.frameBytes, track->loops, audible ? 1 : 0);
}

void HwShutdown() {
    HwStopAll();
    if (!g_hw.ready) return;
    g_hw.quit = true;
    sceKernelSignalSema(g_hw.wake, 1);
    BB_PerfNoteMusicThread(0);
    sceKernelWaitThreadEnd(g_hw.thread, nullptr);  // let it leave libmp3 on its own (SDK guidance)
    sceKernelDeleteThread(g_hw.thread);
    sceKernelDeleteSema(g_hw.sema);
    sceKernelDeleteSema(g_hw.wake);
    const int r = sceMp3TermResource();
    if (r < 0) AudioDiag("music.hw: sceMp3TermResource=0x%08x", static_cast<unsigned>(r));
    sceUtilityUnloadModule(PSP_MODULE_AV_MP3);
    sceUtilityUnloadModule(PSP_MODULE_AV_AVCODEC);
    g_hw.ready = false;
}
#endif  // __PSP__

// 0..255 (FMOD scale) to the mixer's 0..128 for SDL_mixer music (tracker modules),
// and to the audio channel's 0..PSP_AUDIO_VOLUME_MAX for hardware MP3 music.
void SetMusicVolume255(int volume) {
    const int clamped = volume < 0 ? 0 : (volume > 255 ? 255 : volume);
    const int mixer_volume = clamped * MIX_MAX_VOLUME / 255;
    Mix_VolumeMusic(mixer_volume);
#if defined(__PSP__)
    g_hw.volume.store(clamped * PSP_AUDIO_VOLUME_MAX / 255);
#endif
}

// Fast path for WAVs that are already 16-bit PCM at the mixer's rate.
// Mix_LoadWAV_RW builds an SDL audio converter for every sample; for this
// layout the whole conversion is (at most) mono -> stereo duplication, which is
// done here directly with the same result. Anything else (other rates, 8-bit,
// ADPCM, unusual chunk layouts) returns nullptr and the caller falls back to
// SDL_mixer unchanged.
static Uint32 BBRead32(const Uint8* p) {
    return (Uint32)p[0] | ((Uint32)p[1] << 8) | ((Uint32)p[2] << 16) | ((Uint32)p[3] << 24);
}
static Uint32 BBRead16(const Uint8* p) { return (Uint32)p[0] | ((Uint32)p[1] << 8); }

static Mix_Chunk* LoadPcmWavFast(const void* memory, int length) {
#if SDL_BYTEORDER != SDL_LIL_ENDIAN
    (void)memory; (void)length;
    return nullptr;
#else
    int devFreq = 0, devChannels = 0;
    Uint16 devFormat = 0;
    if (!Mix_QuerySpec(&devFreq, &devFormat, &devChannels)) return nullptr;
    if (devFormat != AUDIO_S16SYS || devChannels != 2) return nullptr;
    const Uint8* data = static_cast<const Uint8*>(memory);
    if (!data || length < 12 || std::memcmp(data, "RIFF", 4) != 0 ||
        std::memcmp(data + 8, "WAVE", 4) != 0)
        return nullptr;

    const Uint8* p = data + 12;
    const Uint8* end = data + length;
    bool haveFmt = false;
    Uint32 tag = 0, channels = 0, rate = 0, bits = 0;
    const Uint8* pcm = nullptr;
    size_t pcmBytes = 0;
    while (end - p >= 8) {
        const Uint32 size = BBRead32(p + 4);
        const Uint8* body = p + 8;
        const size_t avail = static_cast<size_t>(end - body);
        if (std::memcmp(p, "fmt ", 4) == 0) {
            if (size < 16 || avail < 16) return nullptr;
            tag = BBRead16(body);
            channels = BBRead16(body + 2);
            rate = BBRead32(body + 4);
            bits = BBRead16(body + 14);
            haveFmt = true;
        } else if (std::memcmp(p, "data", 4) == 0) {
            if (size > avail) return nullptr;  // truncated: let SDL decide
            pcm = body;
            pcmBytes = size;
            break;
        }
        const size_t advance = static_cast<size_t>(size) + (size & 1U);
        if (advance > avail) return nullptr;
        p = body + advance;
    }
    if (!haveFmt || !pcm || tag != 1 || bits != 16 || (channels != 1 && channels != 2) ||
        rate != static_cast<Uint32>(devFreq))
        return nullptr;

    const size_t frames = pcmBytes / (channels * 2U);
    if (frames == 0) return nullptr;
    const size_t outBytes = frames * 4U;

    Mix_Chunk* chunk = static_cast<Mix_Chunk*>(SDL_malloc(sizeof(Mix_Chunk)));
    if (!chunk) return nullptr;
    Uint8* out = static_cast<Uint8*>(SDL_malloc(outBytes));
    if (!out) {
        SDL_free(chunk);
        return nullptr;
    }
    if (channels == 2) {
        std::memcpy(out, pcm, outBytes);
    } else {
        for (size_t i = 0; i < frames; ++i) {
            const Uint8 lo = pcm[i * 2], hi = pcm[i * 2 + 1];
            out[i * 4 + 0] = lo;
            out[i * 4 + 1] = hi;
            out[i * 4 + 2] = lo;
            out[i * 4 + 3] = hi;
        }
    }
    chunk->allocated = 1;  // Mix_FreeChunk() releases abuf and the chunk
    chunk->abuf = out;
    chunk->alen = static_cast<Uint32>(outBytes);
    chunk->volume = MIX_MAX_VOLUME;
    return chunk;
#endif
}

// Runs on the SDL_mixer audio thread at the end of every callback. It only
// records the thread id so the frame accounting can read that thread's CPU time.
void SDLCALL PerfPostMixHook(void*, Uint8*, int) { BB_PerfNoteAudioThread(); }
}  // namespace

// Small FMOD 3 compatibility layer backed by SDL_mixer. The game only uses a
// small subset of the old FMOD API; keep this shim local to the port.
extern "C" {
struct FMUSIC_MODULE {
    Mix_Music* music;
};
struct FSOUND_STREAM {
#if defined(__PSP__)
    BBHwMp3Track hw;  // sceMp3 hardware decode; there is no software path on PSP
#else
    Mix_Music* music;
    int loops;
#endif
};
struct FSOUND_SAMPLE {
    Mix_Chunk* chunk;
    int loops;
};

FSOUND_SAMPLE* FSOUND_Sample_Load(int, const char* source,
                                  unsigned int mode, int memlength) {
    FSOUND_SAMPLE* sample = new (std::nothrow) FSOUND_SAMPLE{};
    if (!sample) return nullptr;

    sample->loops = 0;
    if ((mode & FSOUND_LOADMEMORY) != 0) {
        if (!source || memlength <= 0) {
            delete sample;
            return nullptr;
        }
        sample->chunk = LoadPcmWavFast(source, memlength);
        if (!sample->chunk) {
            SDL_RWops* rw = SDL_RWFromConstMem(source, memlength);
            sample->chunk = rw ? Mix_LoadWAV_RW(rw, 1) : nullptr;
        }
    } else {
        sample->chunk = source ? Mix_LoadWAV(source) : nullptr;
    }

    if (!sample->chunk) {
        BB_DiagPrintf( "SDL_mixer could not load sound: %s\n", Mix_GetError());
        delete sample;
        return nullptr;
    }
    return sample;
}

int FSOUND_PlaySound(int channel, FSOUND_SAMPLE* sample) {
    if (!sample || !sample->chunk) return -1;
    BBPerfScope perfSync(BBP_AUDIO_SYNC);
    return Mix_PlayChannel(channel, sample->chunk, sample->loops);
}

signed char FSOUND_Sample_SetLoopMode(FSOUND_SAMPLE* sample, unsigned int mode) {
    if (!sample) return 0;
    sample->loops = (mode & FSOUND_LOOP_NORMAL) ? -1 : 0;
    return 1;
}

signed char FSOUND_StopSound(int channel) {
    BBPerfScope perfSync(BBP_AUDIO_SYNC);
    return Mix_HaltChannel(channel) >= 0 ? 1 : 0;
}

void FSOUND_Sample_Free(FSOUND_SAMPLE* sample) {
    if (!sample) return;
    if (sample->chunk) Mix_FreeChunk(sample->chunk);
    delete sample;
}

unsigned int BB_FSOUND_Sample_GetDecodedBytes(FSOUND_SAMPLE* sample) {
    return sample && sample->chunk ? static_cast<unsigned int>(sample->chunk->alen) : 0U;
}

void BB_FSOUND_Sample_Halt(FSOUND_SAMPLE* sample) {
    if (!sample || !sample->chunk) return;
    BBPerfScope perfSync(BBP_AUDIO_SYNC);
    const int count = Mix_AllocateChannels(-1);
    for (int i = 0; i < count; ++i) {
        if (Mix_Playing(i) && Mix_GetChunk(i) == sample->chunk) Mix_HaltChannel(i);
    }
}

FSOUND_STREAM* FSOUND_Stream_OpenFile(const char* filename,
                                      unsigned int mode, int) {
    AudioDiag("stream.open: begin path='%s' mode=0x%x",
              filename ? filename : "(null)", mode);
#if defined(__PSP__)
    // Probe only: tags, first frame, sample rate. The decoder handle is reserved
    // on Play. Every failure is fatal (HwFatal logs, then aborts).
    FSOUND_STREAM* stream = new (std::nothrow) FSOUND_STREAM{};
    if (!stream) HwFatal("stream.open: out of memory for '%s'", filename ? filename : "(null)");
    HwProbeTrack(filename, (mode & FSOUND_LOOP_NORMAL) ? -1 : 0, &stream->hw);
    AudioDiag("stream.open: hw track path='%s' start=%d end=%d rate=%d loops=%d",
              stream->hw.path, stream->hw.start, stream->hw.end, stream->hw.rate,
              stream->hw.loops);
    return stream;
#else
    if (!filename) return nullptr;
    FSOUND_STREAM* stream = new (std::nothrow) FSOUND_STREAM{};
    if (!stream) return nullptr;
    stream->music = LoadMusicBySignature(filename);
    stream->loops = (mode & FSOUND_LOOP_NORMAL) ? -1 : 0;
    if (!stream->music) {
        AudioDiag("stream.open: music load failed path='%s' mixer='%s'",
                  filename, Mix_GetError());
        BB_DiagPrintf(
                     "SDL_mixer cannot decode music '%s' (format unsupported or invalid): %s\n",
                     filename, Mix_GetError());
        delete stream;
        return nullptr;
    }
    AudioDiag("stream.open: success stream=%p music=%p loops=%d",
              static_cast<void*>(stream), static_cast<void*>(stream->music),
              stream->loops);
    return stream;
#endif
}

int FSOUND_Stream_Play(int, FSOUND_STREAM* stream) {
#if defined(__PSP__)
    if (!stream) HwFatal("stream.play: null stream");
    AudioDiag("stream.play: begin stream=%p path='%s' loops=%d",
              static_cast<void*>(stream), stream->hw.path, stream->hw.loops);
    {
        BBPerfScope perfSync(BBP_AUDIO_SYNC);
        HwStart(&stream->hw, true);
    }
    AudioDiag("stream.play: end stream=%p", static_cast<void*>(stream));
    return 0;
#else
    if (!stream || !stream->music) {
        AudioDiag("stream.play: invalid stream=%p", static_cast<void*>(stream));
        return -1;
    }
    AudioDiag("stream.play: begin stream=%p music=%p loops=%d",
              static_cast<void*>(stream), static_cast<void*>(stream->music),
              stream->loops);
    int result;
    {
        BBPerfScope perfSync(BBP_AUDIO_SYNC);
        result = Mix_PlayMusic(stream->music, stream->loops);
    }
    AudioDiag("stream.play: end result=%d playing=%d mixer='%s'",
              result, Mix_PlayingMusic(), Mix_GetError());
    return result;
#endif
}

void BB_FSOUND_Stream_Prewarm(FSOUND_STREAM* stream) {
#if defined(__PSP__)
    // Dry run of the real start-up path (module/handle/decoder init, first fill,
    // first frames) so a broken track fails while the level loads. Nothing is
    // routed to the mixer. Skipped while another track is playing: libmp3 has
    // only two handles and the playing one must not be disturbed.
    if (!stream || (g_hw.active.load() && !g_hw.finished.load())) return;
    BBPerfScope perfSync(BBP_AUDIO_SYNC);
    HwStart(&stream->hw, false);
    HwStopAll();
#else
    if (!stream || !stream->music || Mix_PlayingMusic()) return;
    const int volume = Mix_VolumeMusic(-1);
    Mix_VolumeMusic(0);
    if (Mix_PlayMusic(stream->music, 0) == 0) Mix_HaltMusic();
    Mix_VolumeMusic(volume);
#endif
}

void BB_FSOUND_Stream_SetVolume(FSOUND_STREAM*, int volume) {
    // Music volume is global (one track plays at a time), as with SDL_mixer.
    SetMusicVolume255(volume);
}

signed char FSOUND_Stream_Stop(FSOUND_STREAM* stream) {
    AudioDiag("stream.stop: begin stream=%p playing=%d",
              static_cast<void*>(stream), Mix_PlayingMusic());
    int result = 0;
    {
        BBPerfScope perfSync(BBP_AUDIO_SYNC);
#if defined(__PSP__)
        HwStopAll();  // global, like Mix_HaltMusic: stops whatever music is playing
#else
        result = Mix_HaltMusic();
#endif
    }
    AudioDiag("stream.stop: end result=%d playing=%d", result, Mix_PlayingMusic());
    return result == 0 ? 1 : 0;
}

signed char FSOUND_Stream_Close(FSOUND_STREAM* stream) {
    if (!stream) {
        AudioDiag("stream.close: null stream");
        return 0;
    }
#if defined(__PSP__)
    AudioDiag("stream.close: begin stream=%p path='%s'", static_cast<void*>(stream), stream->hw.path);
    if (g_hw.active.load() && g_hw.track == &stream->hw) {
        BBPerfScope perfSync(BBP_AUDIO_SYNC);
        HwStopAll();  // a playing stream being freed stops, as Mix_FreeMusic did
    }
#else
    AudioDiag("stream.close: begin stream=%p music=%p",
              static_cast<void*>(stream), static_cast<void*>(stream->music));
    if (stream->music) Mix_FreeMusic(stream->music);
#endif
    delete stream;
    AudioDiag("stream.close: end");
    return 1;
}

signed char FSOUND_Init(int mixrate, int maxsoftwarechannels, unsigned int) {
    AudioDiag("audio.init: begin rate=%d channels=%d", mixrate,
              maxsoftwarechannels);
#if defined(__PSP__)
    // Music bypasses the mixer (see the hardware MP3 section), so the mixer keeps
    // the caller's rate and the sound effects keep their native 22.05 kHz load path.
#endif
    // SDL_mixer may not have every optional codec enabled in a given PSPSDK
    // build; WAV sound effects should still work when optional music codecs do
    // not. Mix_OpenAudio is the authoritative test for audio availability.
    const int optional_codecs = MIX_INIT_FLAC | MIX_INIT_MOD | MIX_INIT_MP3 | MIX_INIT_OGG;
    const int codec_result = Mix_Init(optional_codecs);
    AudioDiag("audio.init: Mix_Init requested=0x%x returned=0x%x error='%s'",
              optional_codecs, codec_result, Mix_GetError());
    AudioDiag("audio.init: Mix_OpenAudio begin rate=%d format=0x%x channels=2 buffer=1024",
              mixrate, MIX_DEFAULT_FORMAT);
    if (Mix_OpenAudio(mixrate, MIX_DEFAULT_FORMAT, 2, 1024) == -1) {
        AudioDiag("audio.init: Mix_OpenAudio failed error='%s'", Mix_GetError());
        Mix_Quit();
        return 0;
    }
    int actual_rate = 0;
    Uint16 actual_format = 0;
    int actual_channels = 0;
    const int query_ok = Mix_QuerySpec(&actual_rate, &actual_format, &actual_channels);
    AudioDiag("audio.init: Mix_OpenAudio ok query=%d rate=%d format=0x%x channels=%d",
              query_ok, actual_rate, actual_format, actual_channels);
    if (maxsoftwarechannels > 0) {
        const int allocated = Mix_AllocateChannels(maxsoftwarechannels);
        AudioDiag("audio.init: allocated channels requested=%d result=%d",
                  maxsoftwarechannels, allocated);
    }
    Mix_SetPostMix(PerfPostMixHook, nullptr);
    AudioDiag("audio.init: end");
    return 1;
}

void FSOUND_Close() {
    AudioDiag("audio.close: begin music=%d channels=%d",
              Mix_PlayingMusic(), Mix_Playing(-1));
#if defined(__PSP__)
    HwShutdown();
#endif
    Mix_HaltMusic();
    Mix_HaltChannel(-1);
    Mix_CloseAudio();
    Mix_Quit();
    AudioDiag("audio.close: end");
}

int FSOUND_GetError() { return 0; }
int FSOUND_GetChannelsPlaying() { return Mix_Playing(-1); }
signed char FSOUND_SetPriority(int, int) { return 1; }

signed char FMUSIC_PlaySong(FMUSIC_MODULE* module) {
    AudioDiag("fmusicsong.play: begin module=%p music=%p",
              static_cast<void*>(module),
              module ? static_cast<void*>(module->music) : nullptr);
    if (!module || !module->music) {
        AudioDiag("fmusicsong.play: invalid module/music");
        return 0;
    }
#if defined(__PSP__)
    HwStopAll();  // one music track at a time: stop any hardware MP3 before the module starts
#endif
    const int result = Mix_PlayMusic(module->music, -1);
    AudioDiag("fmusicsong.play: end result=%d playing=%d mixer='%s'",
              result, Mix_PlayingMusic(), Mix_GetError());
    return result == 0 ? 1 : 0;
}
FMUSIC_MODULE* FMUSIC_LoadSong(const char* filename) {
    if (!filename) return nullptr;
    FMUSIC_MODULE* module = new (std::nothrow) FMUSIC_MODULE{};
    if (!module) return nullptr;
    module->music = Mix_LoadMUS(filename);
    if (!module->music) {
        BB_DiagPrintf( "SDL_mixer could not load tracker music '%s': %s\n",
                     filename, Mix_GetError());
        delete module;
        return nullptr;
    }
    return module;
}
signed char FMUSIC_SetMasterVolume(FMUSIC_MODULE*, int volume) {
    SetMusicVolume255(volume);
    return 1;
}
signed char FMUSIC_StopSong(FMUSIC_MODULE*) {
    return Mix_HaltMusic() == 0 ? 1 : 0;
}
signed char FMUSIC_FreeSong(FMUSIC_MODULE* module) {
    if (!module) return 0;
    if (module->music) Mix_FreeMusic(module->music);
    delete module;
    return 1;
}
}
