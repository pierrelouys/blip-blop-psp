#include "bb_diag.h"
#include "fmod.h"

#include <SDL2/SDL_mixer.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cstddef>
#include <new>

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
}  // namespace

namespace {
size_t g_liveSfxPcmBytes = 0;
size_t g_peakSfxPcmBytes = 0;
size_t g_liveSfxChunks = 0;
}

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
    size_t decoded_bytes;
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
        SDL_RWops* rw = SDL_RWFromConstMem(source, memlength);
        sample->chunk = rw ? Mix_LoadWAV_RW(rw, 1) : nullptr;
    } else {
        sample->chunk = source ? Mix_LoadWAV(source) : nullptr;
    }

    if (!sample->chunk) {
        BB_DiagPrintf( "SDL_mixer could not load sound: %s\n", Mix_GetError());
        delete sample;
        return nullptr;
    }
    sample->decoded_bytes = static_cast<size_t>(sample->chunk->alen);
    g_liveSfxPcmBytes += sample->decoded_bytes;
    ++g_liveSfxChunks;
    if (g_liveSfxPcmBytes > g_peakSfxPcmBytes) {
        g_peakSfxPcmBytes = g_liveSfxPcmBytes;
    }
    AudioDiag("sfx.chunk loaded decoded_bytes=%lu live_decoded_bytes=%lu peak_decoded_bytes=%lu live_chunks=%lu",
              static_cast<unsigned long>(sample->decoded_bytes),
              static_cast<unsigned long>(g_liveSfxPcmBytes),
              static_cast<unsigned long>(g_peakSfxPcmBytes),
              static_cast<unsigned long>(g_liveSfxChunks));
    return sample;
}

int FSOUND_PlaySound(int channel, FSOUND_SAMPLE* sample) {
    if (!sample || !sample->chunk) return -1;
    return Mix_PlayChannel(channel, sample->chunk, sample->loops);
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
    if (sample->chunk) {
        Mix_FreeChunk(sample->chunk);
        sample->chunk = nullptr;
        if (g_liveSfxPcmBytes >= sample->decoded_bytes) {
            g_liveSfxPcmBytes -= sample->decoded_bytes;
        } else {
            g_liveSfxPcmBytes = 0;
        }
        if (g_liveSfxChunks > 0) --g_liveSfxChunks;
        AudioDiag("sfx.chunk freed decoded_bytes=%lu live_decoded_bytes=%lu live_chunks=%lu",
                  static_cast<unsigned long>(sample->decoded_bytes),
                  static_cast<unsigned long>(g_liveSfxPcmBytes),
                  static_cast<unsigned long>(g_liveSfxChunks));
    }
    delete sample;
}

FSOUND_STREAM* FSOUND_Stream_OpenFile(const char* filename,
                                      unsigned int mode, int) {
    AudioDiag("stream.open: begin path='%s' mode=0x%x",
              filename ? filename : "(null)", mode);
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
}

int FSOUND_Stream_Play(int, FSOUND_STREAM* stream) {
    if (!stream || !stream->music) {
        AudioDiag("stream.play: invalid stream=%p", static_cast<void*>(stream));
        return -1;
    }
    AudioDiag("stream.play: begin stream=%p music=%p loops=%d",
              static_cast<void*>(stream), static_cast<void*>(stream->music),
              stream->loops);
    const int result = Mix_PlayMusic(stream->music, stream->loops);
    AudioDiag("stream.play: end result=%d playing=%d mixer='%s'",
              result, Mix_PlayingMusic(), Mix_GetError());
    return result;
}

signed char FSOUND_Stream_Stop(FSOUND_STREAM* stream) {
    AudioDiag("stream.stop: begin stream=%p playing=%d",
              static_cast<void*>(stream), Mix_PlayingMusic());
    const int result = Mix_HaltMusic();
    AudioDiag("stream.stop: end result=%d playing=%d", result, Mix_PlayingMusic());
    return result == 0 ? 1 : 0;
}

signed char FSOUND_Stream_Close(FSOUND_STREAM* stream) {
    if (!stream) {
        AudioDiag("stream.close: null stream");
        return 0;
    }
    AudioDiag("stream.close: begin stream=%p music=%p",
              static_cast<void*>(stream), static_cast<void*>(stream->music));
    if (stream->music) Mix_FreeMusic(stream->music);
    delete stream;
    AudioDiag("stream.close: end");
    return 1;
}

signed char FSOUND_Init(int mixrate, int maxsoftwarechannels, unsigned int) {
#if defined(__PSP__)
    // SDL_mixer stores every Mix_Chunk in its mixer format. The previous
    // 44100 Hz stereo output expanded mono 22050 Hz effects by 4x in RAM.
    // Keep SFX chunks mono/22050 on PSP-1000; SDL's audio device layer converts
    // to the hardware's native output format as required. Music remains streamed.
    const int output_rate = 22050;
    const Uint16 output_format = AUDIO_S16SYS;
    const int output_channels = 1;
    const int output_buffer = 512;
#else
    const int output_rate = mixrate;
    const Uint16 output_format = MIX_DEFAULT_FORMAT;
    const int output_channels = 2;
    const int output_buffer = 1024;
#endif
    AudioDiag("audio.init: begin requested_rate=%d output_rate=%d output_format=0x%x output_channels=%d channels=%d",
              mixrate, output_rate, output_format, output_channels,
              maxsoftwarechannels);
    // SDL_mixer may not have every optional codec enabled in a given PSPSDK
    // build; WAV sound effects should still work when optional music codecs do
    // not. Mix_OpenAudio is the authoritative test for audio availability.
    const int optional_codecs = MIX_INIT_FLAC | MIX_INIT_MOD | MIX_INIT_MP3 | MIX_INIT_OGG;
    const int codec_result = Mix_Init(optional_codecs);
    AudioDiag("audio.init: Mix_Init requested=0x%x returned=0x%x error='%s'",
              optional_codecs, codec_result, Mix_GetError());
    AudioDiag("audio.init: Mix_OpenAudio begin rate=%d format=0x%x channels=%d buffer=%d",
              output_rate, output_format, output_channels, output_buffer);
    if (Mix_OpenAudio(output_rate, output_format, output_channels, output_buffer) == -1) {
        AudioDiag("audio.init: Mix_OpenAudio failed error='%s'", Mix_GetError());
        Mix_Quit();
        return 0;
    }
    int actual_rate = 0;
    Uint16 actual_format = 0;
    int actual_channels = 0;
    const int query_ok = Mix_QuerySpec(&actual_rate, &actual_format, &actual_channels);
    AudioDiag("audio.init: Mix_OpenAudio ok query=%d rate=%d format=0x%x channels=%d; cached_sfx_chunks=%lu decoded_sfx_bytes=%lu",
              query_ok, actual_rate, actual_format, actual_channels,
              static_cast<unsigned long>(g_liveSfxChunks),
              static_cast<unsigned long>(g_liveSfxPcmBytes));
    if (maxsoftwarechannels > 0) {
        const int allocated = Mix_AllocateChannels(maxsoftwarechannels);
        AudioDiag("audio.init: allocated channels requested=%d result=%d",
                  maxsoftwarechannels, allocated);
    }
    AudioDiag("audio.init: end");
    return 1;
}

void FSOUND_Close() {
    AudioDiag("audio.close: begin music=%d channels=%d live_sfx_chunks=%lu decoded_sfx_bytes=%lu peak_decoded_sfx_bytes=%lu",
              Mix_PlayingMusic(), Mix_Playing(-1),
              static_cast<unsigned long>(g_liveSfxChunks),
              static_cast<unsigned long>(g_liveSfxPcmBytes),
              static_cast<unsigned long>(g_peakSfxPcmBytes));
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
    const int clamped = volume < 0 ? 0 : (volume > 255 ? 255 : volume);
    Mix_VolumeMusic(clamped * MIX_MAX_VOLUME / 255);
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
