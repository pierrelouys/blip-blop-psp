#include "fmod.h"

#include <SDL2/SDL_mixer.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <new>

namespace {
// Flush every diagnostic line so PPSSPP's stderr log retains the last known
// stage even when the audio thread faults asynchronously.
void AudioDiag(const char* format, ...) {
    std::fprintf(stderr, "[BB-DIAG t=%lu] ",
                 static_cast<unsigned long>(SDL_GetTicks()));
    va_list args;
    va_start(args, format);
    std::vfprintf(stderr, format, args);
    va_end(args);
    std::fputc('\n', stderr);
    std::fflush(stderr);
}

static unsigned int g_sfx_load_count = 0;
static unsigned int g_sfx_play_count = 0;
static unsigned int g_sfx_free_count = 0;
static unsigned int g_music_load_count = 0;
static unsigned int g_music_play_count = 0;
static unsigned int g_postmix_callback_count = 0;

// Called by SDL_mixer's audio thread after a complete mix callback. Log only
// the first few invocations, so the trace can distinguish an audio-thread
// startup fault from a decoder/channel fault without flooding PPSSPP's log.
void SDLCALL PostMixDiagnostic(void*, Uint8*, int length) {
    ++g_postmix_callback_count;
    if (g_postmix_callback_count <= 3) {
        std::fprintf(stderr,
                     "[BB-DIAG] audio.postmix: callback=%u length=%d\n",
                     g_postmix_callback_count, length);
        std::fflush(stderr);
    }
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

// Original FMOD 3 detected music formats from file contents. SDL_mixer's
// filename-based loader can mistake the game's .zik files for tracker modules,
// so sniff file contents and explicitly select a decoder first.
Mix_Music* LoadMusicBySignature(const char* filename) {
    if (!filename) {
        AudioDiag("music.load: null filename");
        return nullptr;
    }

    const unsigned int load_id = ++g_music_load_count;
    AudioDiag("music.load[%u]: begin path='%s'", load_id, filename);

    // Read enough to find MP3 frame headers behind legacy padding, while keeping
    // memory usage tiny on the PSP-1000.
    Uint8 header[8192] = {};
    size_t bytes = 0;
    Sint64 file_size = -1;
    SDL_RWops* probe = SDL_RWFromFile(filename, "rb");
    if (probe) {
        file_size = SDL_RWsize(probe);
        bytes = SDL_RWread(probe, header, 1, sizeof(header));
        SDL_RWclose(probe);
    } else {
        AudioDiag("music.load[%u]: probe-open FAILED SDL='%s'", load_id,
                  SDL_GetError());
    }

    AudioDiag("music.load[%u]: probe size=%ld bytes_read=%lu head=%02x %02x %02x %02x SDL='%s'",
              load_id, static_cast<long>(file_size),
              static_cast<unsigned long>(bytes), header[0], header[1], header[2],
              header[3], SDL_GetError());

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

    AudioDiag("music.load[%u]: detected type=%d offset=%lu file_size=%ld",
              load_id, static_cast<int>(type),
              static_cast<unsigned long>(music_offset), static_cast<long>(file_size));

    if (type != MUS_NONE) {
        SDL_RWops* src = SDL_RWFromFile(filename, "rb");
        if (!src) {
            AudioDiag("music.load[%u]: reopen FAILED path='%s' SDL='%s'",
                      load_id, filename, SDL_GetError());
            return nullptr;
        }
        if (music_offset != 0) {
            const Sint64 seek_result = SDL_RWseek(
                src, static_cast<Sint64>(music_offset), RW_SEEK_SET);
            AudioDiag("music.load[%u]: seek-to-frame offset=%lu result=%ld SDL='%s'",
                      load_id, static_cast<unsigned long>(music_offset),
                      static_cast<long>(seek_result), SDL_GetError());
            if (seek_result < 0) {
                SDL_RWclose(src);
                return nullptr;
            }
        }
        AudioDiag("music.load[%u]: Mix_LoadMUSType_RW BEGIN type=%d stream=%p",
                  load_id, static_cast<int>(type), static_cast<void*>(src));
        Mix_Music* music = Mix_LoadMUSType_RW(src, type, 1);
        AudioDiag("music.load[%u]: Mix_LoadMUSType_RW END music=%p error='%s'",
                  load_id, static_cast<void*>(music), Mix_GetError());
        if (music) return music;
        AudioDiag("music.load[%u]: decoder rejected recognized type %d; not falling back to extension probe",
                  load_id, static_cast<int>(type));
        return nullptr;
    }

    AudioDiag("music.load[%u]: no signature detected; Mix_LoadMUS BEGIN path='%s'",
              load_id, filename);
    Mix_Music* music = Mix_LoadMUS(filename);
    AudioDiag("music.load[%u]: Mix_LoadMUS END music=%p type=%d error='%s'",
              load_id, static_cast<void*>(music),
              music ? static_cast<int>(Mix_GetMusicType(music)) : -1,
              Mix_GetError());
    return music;
}
}  // namespace

// Small FMOD 3 compatibility layer backed by SDL_mixer. The game only uses a
// small subset of the old FMOD API; keep this shim local to the port.
extern "C" {
struct FMUSIC_MODULE {
    Mix_Music* music;
};
struct FSOUND_STREAM {
    Mix_Music* music;
    int loops;
};
struct FSOUND_SAMPLE {
    Mix_Chunk* chunk;
    int loops;
};

FSOUND_SAMPLE* FSOUND_Sample_Load(int, const char* source,
                                  unsigned int mode, int memlength) {
    const unsigned int load_id = ++g_sfx_load_count;
    if (load_id <= 24 || (load_id % 64u) == 0u) {
        AudioDiag("sfx.load[%u]: BEGIN source=%p memory=%d length=%d mode=0x%08x",
                  load_id, static_cast<const void*>(source),
                  (mode & FSOUND_LOADMEMORY) != 0, memlength, mode);
    }
    FSOUND_SAMPLE* sample = new (std::nothrow) FSOUND_SAMPLE{};
    if (!sample) return nullptr;

    sample->loops = 0;
    if ((mode & FSOUND_LOADMEMORY) != 0) {
        if (!source || memlength <= 0) {
            delete sample;
            return nullptr;
        }
        SDL_RWops* rw = SDL_RWFromConstMem(source, memlength);
        sample->chunk = rw ? Mix_LoadWAV_RW(rw, 1) : nullptr;
    } else {
        sample->chunk = source ? Mix_LoadWAV(source) : nullptr;
    }

    if (!sample->chunk) {
        AudioDiag("sfx.load[%u]: FAILED sample=%p chunk=NULL error='%s'",
                  load_id, static_cast<void*>(sample), Mix_GetError());
        delete sample;
        return nullptr;
    }
    if (load_id <= 24 || (load_id % 64u) == 0u) {
        AudioDiag("sfx.load[%u]: END sample=%p chunk=%p",
                  load_id, static_cast<void*>(sample),
                  static_cast<void*>(sample->chunk));
    }
    return sample;
}

int FSOUND_PlaySound(int channel, FSOUND_SAMPLE* sample) {
    const unsigned int play_id = ++g_sfx_play_count;
    const bool trace_this = play_id <= 40 || (play_id % 128u) == 0u;
    if (!sample || !sample->chunk) {
        if (trace_this) AudioDiag("sfx.play[%u]: SKIP invalid sample=%p", play_id,
                                  static_cast<void*>(sample));
        return -1;
    }
    if (trace_this) {
        AudioDiag("sfx.play[%u]: BEGIN channel=%d sample=%p chunk=%p loops=%d",
                  play_id, channel, static_cast<void*>(sample),
                  static_cast<void*>(sample->chunk), sample->loops);
    }
    const int result = Mix_PlayChannel(channel, sample->chunk, sample->loops);
    if (trace_this) {
        AudioDiag("sfx.play[%u]: END result_channel=%d mixer_error='%s'",
                  play_id, result, Mix_GetError());
    }
    return result;
}

signed char FSOUND_Sample_SetLoopMode(FSOUND_SAMPLE* sample, unsigned int mode) {
    if (!sample) return 0;
    sample->loops = (mode & FSOUND_LOOP_NORMAL) ? -1 : 0;
    return 1;
}

signed char FSOUND_StopSound(int channel) {
    return Mix_HaltChannel(channel) >= 0 ? 1 : 0;
}

void FSOUND_Sample_Free(FSOUND_SAMPLE* sample) {
    if (!sample) return;
    const unsigned int free_id = ++g_sfx_free_count;
    const bool trace_this = free_id <= 32 || (free_id % 64u) == 0u;
    if (trace_this) {
        AudioDiag("sfx.free[%u]: BEGIN sample=%p chunk=%p",
                  free_id, static_cast<void*>(sample),
                  static_cast<void*>(sample->chunk));
    }
    if (sample->chunk) Mix_FreeChunk(sample->chunk);
    delete sample;
    if (trace_this) AudioDiag("sfx.free[%u]: END", free_id);
}

FSOUND_STREAM* FSOUND_Stream_OpenFile(const char* filename,
                                      unsigned int mode, int) {
    AudioDiag("stream.open: BEGIN path='%s' mode=0x%08x", filename ? filename : "(null)", mode);
    if (!filename) return nullptr;
    FSOUND_STREAM* stream = new (std::nothrow) FSOUND_STREAM{};
    if (!stream) {
        AudioDiag("stream.open: allocation FAILED path='%s'", filename);
        return nullptr;
    }
    stream->music = LoadMusicBySignature(filename);
    stream->loops = (mode & FSOUND_LOOP_NORMAL) ? -1 : 0;
    if (!stream->music) {
        AudioDiag("stream.open: FAILED path='%s' error='%s'",
                  filename, Mix_GetError());
        delete stream;
        return nullptr;
    }
    AudioDiag("stream.open: END path='%s' stream=%p music=%p type=%d loops=%d",
              filename, static_cast<void*>(stream),
              static_cast<void*>(stream->music),
              static_cast<int>(Mix_GetMusicType(stream->music)), stream->loops);
    return stream;
}

int FSOUND_Stream_Play(int, FSOUND_STREAM* stream) {
    const unsigned int play_id = ++g_music_play_count;
    if (!stream || !stream->music) {
        AudioDiag("stream.play[%u]: SKIP invalid stream=%p music=%p", play_id,
                  static_cast<void*>(stream),
                  stream ? static_cast<void*>(stream->music) : nullptr);
        return -1;
    }
    AudioDiag("stream.play[%u]: Mix_PlayMusic BEGIN stream=%p music=%p type=%d loops=%d already_playing=%d",
              play_id, static_cast<void*>(stream),
              static_cast<void*>(stream->music),
              static_cast<int>(Mix_GetMusicType(stream->music)), stream->loops,
              Mix_PlayingMusic());
    const int result = Mix_PlayMusic(stream->music, stream->loops);
    AudioDiag("stream.play[%u]: Mix_PlayMusic END result=%d playing=%d error='%s'",
              play_id, result, Mix_PlayingMusic(), Mix_GetError());
    return result;
}

signed char FSOUND_Stream_Stop(FSOUND_STREAM* stream) {
    AudioDiag("stream.stop: BEGIN stream=%p music=%p playing=%d",
              static_cast<void*>(stream),
              stream ? static_cast<void*>(stream->music) : nullptr,
              Mix_PlayingMusic());
    const int result = Mix_HaltMusic();
    AudioDiag("stream.stop: END result=%d playing=%d error='%s'",
              result, Mix_PlayingMusic(), Mix_GetError());
    return result == 0 ? 1 : 0;
}

signed char FSOUND_Stream_Close(FSOUND_STREAM* stream) {
    if (!stream) {
        AudioDiag("stream.close: null stream");
        return 0;
    }
    AudioDiag("stream.close: BEGIN stream=%p music=%p",
              static_cast<void*>(stream), static_cast<void*>(stream->music));
    if (stream->music) Mix_FreeMusic(stream->music);
    delete stream;
    AudioDiag("stream.close: END");
    return 1;
}

signed char FSOUND_Init(int mixrate, int maxsoftwarechannels, unsigned int) {
    AudioDiag("FSOUND_Init: BEGIN requested_rate=%d max_channels=%d", mixrate,
              maxsoftwarechannels);
    // Keep the existing SDL_mixer initialization path; diagnostics here are
    // intentionally observational and do not alter PSP audio settings.
    const int optional_codecs = MIX_INIT_FLAC | MIX_INIT_MOD | MIX_INIT_MP3 | MIX_INIT_OGG;
    const int codec_flags = Mix_Init(optional_codecs);
    AudioDiag("FSOUND_Init: Mix_Init requested=0x%x returned=0x%x error='%s'",
              optional_codecs, codec_flags, Mix_GetError());

    const int output_rate = mixrate;
    const int output_channels = 2;
    const int output_buffer = 1024;
    AudioDiag("FSOUND_Init: Mix_OpenAudio BEGIN rate=%d format=0x%x channels=%d buffer=%d driver='%s'",
              output_rate, MIX_DEFAULT_FORMAT, output_channels, output_buffer,
              SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "(null)");
    if (Mix_OpenAudio(output_rate, MIX_DEFAULT_FORMAT, output_channels, output_buffer) == -1) {
        AudioDiag("FSOUND_Init: Mix_OpenAudio FAILED error='%s'", Mix_GetError());
        Mix_Quit();
        return 0;
    }

    int actual_rate = 0;
    Uint16 actual_format = 0;
    int actual_channels = 0;
    const int query_ok = Mix_QuerySpec(&actual_rate, &actual_format, &actual_channels);
    AudioDiag("FSOUND_Init: Mix_OpenAudio OK QuerySpec=%d actual_rate=%d format=0x%x channels=%d SDL-current-driver='%s' SDL-error='%s'",
              query_ok, actual_rate, actual_format, actual_channels,
              SDL_GetCurrentAudioDriver() ? SDL_GetCurrentAudioDriver() : "(null)",
              SDL_GetError());
    Mix_SetPostMix(PostMixDiagnostic, nullptr);
    AudioDiag("FSOUND_Init: Mix_SetPostMix diagnostic hook installed");
    if (maxsoftwarechannels > 0) {
        const int allocated = Mix_AllocateChannels(maxsoftwarechannels);
        AudioDiag("FSOUND_Init: Mix_AllocateChannels requested=%d returned=%d error='%s'",
                  maxsoftwarechannels, allocated, Mix_GetError());
    }
    AudioDiag("FSOUND_Init: END");
    return 1;
}

void FSOUND_Close() {
    AudioDiag("FSOUND_Close: BEGIN playing_music=%d playing_channels=%d",
              Mix_PlayingMusic(), Mix_Playing(-1));
    Mix_HaltMusic();
    Mix_HaltChannel(-1);
    AudioDiag("FSOUND_Close: after halt; closing audio device");
    Mix_CloseAudio();
    AudioDiag("FSOUND_Close: audio closed; Mix_Quit");
    Mix_Quit();
    AudioDiag("FSOUND_Close: END");
}

int FSOUND_GetError() { return 0; }
int FSOUND_GetChannelsPlaying() { return Mix_Playing(-1); }
signed char FSOUND_SetPriority(int, int) { return 1; }

signed char FMUSIC_PlaySong(FMUSIC_MODULE* module) {
    if (!module || !module->music) {
        AudioDiag("fmusic.play: SKIP module=%p music=%p",
                  static_cast<void*>(module),
                  module ? static_cast<void*>(module->music) : nullptr);
        return 0;
    }
    AudioDiag("fmusic.play: Mix_PlayMusic BEGIN module=%p music=%p type=%d playing=%d",
              static_cast<void*>(module), static_cast<void*>(module->music),
              static_cast<int>(Mix_GetMusicType(module->music)), Mix_PlayingMusic());
    const int result = Mix_PlayMusic(module->music, -1);
    AudioDiag("fmusic.play: Mix_PlayMusic END result=%d playing=%d error='%s'",
              result, Mix_PlayingMusic(), Mix_GetError());
    return result == 0 ? 1 : 0;
}
FMUSIC_MODULE* FMUSIC_LoadSong(const char* filename) {
    AudioDiag("fmusic.load: BEGIN path='%s'", filename ? filename : "(null)");
    if (!filename) return nullptr;
    FMUSIC_MODULE* module = new (std::nothrow) FMUSIC_MODULE{};
    if (!module) {
        AudioDiag("fmusic.load: allocation FAILED path='%s'", filename);
        return nullptr;
    }
    module->music = Mix_LoadMUS(filename);
    if (!module->music) {
        AudioDiag("fmusic.load: FAILED path='%s' error='%s'", filename, Mix_GetError());
        delete module;
        return nullptr;
    }
    AudioDiag("fmusic.load: END path='%s' module=%p music=%p type=%d",
              filename, static_cast<void*>(module), static_cast<void*>(module->music),
              static_cast<int>(Mix_GetMusicType(module->music)));
    return module;
}
signed char FMUSIC_SetMasterVolume(FMUSIC_MODULE*, int volume) {
    const int clamped = volume < 0 ? 0 : (volume > 255 ? 255 : volume);
    Mix_VolumeMusic(clamped * MIX_MAX_VOLUME / 255);
    return 1;
}
signed char FMUSIC_StopSong(FMUSIC_MODULE* module) {
    AudioDiag("fmusic.stop: BEGIN module=%p music=%p playing=%d",
              static_cast<void*>(module),
              module ? static_cast<void*>(module->music) : nullptr,
              Mix_PlayingMusic());
    const int result = Mix_HaltMusic();
    AudioDiag("fmusic.stop: END result=%d playing=%d", result, Mix_PlayingMusic());
    return result == 0 ? 1 : 0;
}
signed char FMUSIC_FreeSong(FMUSIC_MODULE* module) {
    if (!module) return 0;
    AudioDiag("fmusic.free: BEGIN module=%p music=%p",
              static_cast<void*>(module), static_cast<void*>(module->music));
    if (module->music) Mix_FreeMusic(module->music);
    delete module;
    AudioDiag("fmusic.free: END");
    return 1;
}
}
