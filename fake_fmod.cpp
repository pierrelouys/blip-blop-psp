#include "bb_diag.h"
#include "bb_perf.h"
#include "fmod.h"

#include <SDL2/SDL_mixer.h>
#include <cstdio>
#include <cstdarg>
#include <cstring>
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
    Mix_Music* music;
    int loops;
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
    int result;
    {
        BBPerfScope perfSync(BBP_AUDIO_SYNC);
        result = Mix_PlayMusic(stream->music, stream->loops);
    }
    AudioDiag("stream.play: end result=%d playing=%d mixer='%s'",
              result, Mix_PlayingMusic(), Mix_GetError());
    return result;
}

void BB_FSOUND_Stream_Prewarm(FSOUND_STREAM* stream) {
    if (!stream || !stream->music || Mix_PlayingMusic()) return;
    const int volume = Mix_VolumeMusic(-1);
    Mix_VolumeMusic(0);
    if (Mix_PlayMusic(stream->music, 0) == 0) Mix_HaltMusic();
    Mix_VolumeMusic(volume);
}

signed char FSOUND_Stream_Stop(FSOUND_STREAM* stream) {
    AudioDiag("stream.stop: begin stream=%p playing=%d",
              static_cast<void*>(stream), Mix_PlayingMusic());
    int result;
    {
        BBPerfScope perfSync(BBP_AUDIO_SYNC);
        result = Mix_HaltMusic();
    }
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
    AudioDiag("audio.init: begin rate=%d channels=%d", mixrate,
              maxsoftwarechannels);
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
