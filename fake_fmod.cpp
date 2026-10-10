#include "fmod.h"

#include <SDL2/SDL_mixer.h>
#include <cstdio>
#include <cstring>
#include <new>

namespace {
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


// SDL_mixer music decoders may seek back to logical offset zero while opening
// or decoding. Passing a file RWops positioned at the MP3 frame is insufficient:
// an absolute seek would expose the legacy zero-filled .zik prefix again. This
// lightweight view makes the first valid MP3 frame the beginning of the stream
// without copying the whole music file into the PSP-1000's limited RAM.
struct OffsetRWData {
    SDL_RWops* base;
    Sint64 start;
    Sint64 length;
};

Sint64 SDLCALL OffsetRWSize(SDL_RWops* context) {
    const OffsetRWData* state = static_cast<const OffsetRWData*>(context->hidden.unknown.data1);
    return state ? state->length : -1;
}

Sint64 SDLCALL OffsetRWSeek(SDL_RWops* context, Sint64 offset, int whence) {
    OffsetRWData* state = static_cast<OffsetRWData*>(context->hidden.unknown.data1);
    if (!state || !state->base) return -1;

    Sint64 target = 0;
    switch (whence) {
        case RW_SEEK_SET: target = offset; break;
        case RW_SEEK_CUR: {
            const Sint64 absolute = SDL_RWtell(state->base);
            if (absolute < state->start) return -1;
            target = absolute - state->start + offset;
            break;
        }
        case RW_SEEK_END: target = state->length + offset; break;
        default: return -1;
    }
    if (target < 0 || target > state->length) return -1;
    const Sint64 absolute = SDL_RWseek(state->base, state->start + target, RW_SEEK_SET);
    return absolute < 0 ? -1 : absolute - state->start;
}

size_t SDLCALL OffsetRWRead(SDL_RWops* context, void* ptr, size_t size, size_t maxnum) {
    OffsetRWData* state = static_cast<OffsetRWData*>(context->hidden.unknown.data1);
    return (state && state->base) ? SDL_RWread(state->base, ptr, size, maxnum) : 0;
}

size_t SDLCALL OffsetRWWrite(SDL_RWops*, const void*, size_t, size_t) {
    return 0;  // Music sources are read-only.
}

int SDLCALL OffsetRWClose(SDL_RWops* context) {
    if (!context) return 0;
    OffsetRWData* state = static_cast<OffsetRWData*>(context->hidden.unknown.data1);
    if (state) {
        if (state->base) SDL_RWclose(state->base);
        delete state;
    }
    SDL_FreeRW(context);
    return 0;
}

SDL_RWops* CreateOffsetRW(SDL_RWops* base, size_t start) {
    if (!base) return nullptr;
    const Sint64 total = SDL_RWsize(base);
    if (total < 0 || static_cast<Sint64>(start) >= total ||
        SDL_RWseek(base, static_cast<Sint64>(start), RW_SEEK_SET) < 0) {
        SDL_RWclose(base);
        return nullptr;
    }

    SDL_RWops* view = SDL_AllocRW();
    OffsetRWData* state = new (std::nothrow) OffsetRWData{
        base, static_cast<Sint64>(start), total - static_cast<Sint64>(start)};
    if (!view || !state) {
        if (view) SDL_FreeRW(view);
        delete state;
        SDL_RWclose(base);
        return nullptr;
    }

    view->size = OffsetRWSize;
    view->seek = OffsetRWSeek;
    view->read = OffsetRWRead;
    view->write = OffsetRWWrite;
    view->close = OffsetRWClose;
    view->type = SDL_RWOPS_UNKNOWN;
    view->hidden.unknown.data1 = state;
    view->hidden.unknown.data2 = nullptr;
    return view;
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
    if (!filename) return nullptr;

    // Read enough to find MP3 frame headers behind legacy padding, while keeping
    // memory usage tiny on the PSP-1000.
    Uint8 header[8192] = {};
    size_t bytes = 0;
    SDL_RWops* probe = SDL_RWFromFile(filename, "rb");
    if (probe) {
        bytes = SDL_RWread(probe, header, 1, sizeof(header));
        SDL_RWclose(probe);
    }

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

    if (type != MUS_NONE) {
        SDL_RWops* base = SDL_RWFromFile(filename, "rb");
        if (!base) {
            std::fprintf(stderr, "Could not reopen detected music '%s': %s\n",
                         filename, SDL_GetError());
            return nullptr;
        }
        SDL_RWops* src = music_offset != 0
            ? CreateOffsetRW(base, music_offset)
            : base;
        if (!src) {
            std::fprintf(stderr,
                         "Could not create a music stream for '%s' at byte %lu: %s\n",
                         filename, static_cast<unsigned long>(music_offset),
                         SDL_GetError());
            return nullptr;
        }
        Mix_Music* music = Mix_LoadMUSType_RW(src, type, 1);
        if (music) return music;
        std::fprintf(stderr,
                     "SDL_mixer detected music type %d at byte %lu in '%s' but its decoder failed: %s\n",
                     static_cast<int>(type),
                     static_cast<unsigned long>(music_offset), filename, Mix_GetError());
        // Don't let extension-based probing misroute a recognised MP3 .zik to
        // ModPlug. Return cleanly if this SDL_mixer build lacks the MP3 decoder.
        return nullptr;
    }

    // Keep SDL_mixer's regular extension-based probing only for unknown files.
    return Mix_LoadMUS(filename);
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
        std::fprintf(stderr, "SDL_mixer could not load sound: %s\n", Mix_GetError());
        delete sample;
        return nullptr;
    }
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
    if (sample->chunk) Mix_FreeChunk(sample->chunk);
    delete sample;
}

FSOUND_STREAM* FSOUND_Stream_OpenFile(const char* filename,
                                      unsigned int mode, int) {
    if (!filename) return nullptr;
    FSOUND_STREAM* stream = new (std::nothrow) FSOUND_STREAM{};
    if (!stream) return nullptr;
    stream->music = LoadMusicBySignature(filename);
    stream->loops = (mode & FSOUND_LOOP_NORMAL) ? -1 : 0;
    if (!stream->music) {
        std::fprintf(stderr,
                     "SDL_mixer cannot decode music '%s' (format unsupported or invalid): %s\n",
                     filename, Mix_GetError());
        delete stream;
        return nullptr;
    }
    return stream;
}

int FSOUND_Stream_Play(int, FSOUND_STREAM* stream) {
    if (!stream || !stream->music) return -1;
    return Mix_PlayMusic(stream->music, stream->loops);
}

signed char FSOUND_Stream_Stop(FSOUND_STREAM*) {
    return Mix_HaltMusic() == 0 ? 1 : 0;
}

signed char FSOUND_Stream_Close(FSOUND_STREAM* stream) {
    if (!stream) return 0;
    if (stream->music) Mix_FreeMusic(stream->music);
    delete stream;
    return 1;
}

signed char FSOUND_Init(int mixrate, int maxsoftwarechannels, unsigned int) {
    // SDL_mixer may not have every optional codec enabled in a given PSPSDK
    // build; WAV sound effects should still work when optional music codecs do
    // not. Mix_OpenAudio is the authoritative test for audio availability.
    const int optional_codecs = MIX_INIT_FLAC | MIX_INIT_MOD | MIX_INIT_MP3 | MIX_INIT_OGG;
    (void)Mix_Init(optional_codecs);

    // Match the conservative configuration used by the working SDL2 PSP
    // example: mono 22.05 kHz output with a larger callback buffer. The PSP
    // resamples decoded 44.1 kHz stereo music into this device format.
    int output_rate = mixrate;
    int output_channels = 2;
    int output_buffer = 1024;
#if defined(__PSP__) || defined(__psp__)
    output_rate = 22050;
    output_channels = 1;
    output_buffer = 2048;
#endif
    if (Mix_OpenAudio(output_rate, MIX_DEFAULT_FORMAT, output_channels, output_buffer) == -1) {
        std::fprintf(stderr, "Mix_OpenAudio: %s\n", Mix_GetError());
        Mix_Quit();
        return 0;
    }
    if (maxsoftwarechannels > 0) Mix_AllocateChannels(maxsoftwarechannels);
    return 1;
}

void FSOUND_Close() {
    Mix_HaltMusic();
    Mix_HaltChannel(-1);
    Mix_CloseAudio();
    Mix_Quit();
}

int FSOUND_GetError() { return 0; }
int FSOUND_GetChannelsPlaying() { return Mix_Playing(-1); }
signed char FSOUND_SetPriority(int, int) { return 1; }

signed char FMUSIC_PlaySong(FMUSIC_MODULE* module) {
    if (!module || !module->music) return 0;
    return Mix_PlayMusic(module->music, -1) == 0 ? 1 : 0;
}
FMUSIC_MODULE* FMUSIC_LoadSong(const char* filename) {
    if (!filename) return nullptr;
    FMUSIC_MODULE* module = new (std::nothrow) FMUSIC_MODULE{};
    if (!module) return nullptr;
    module->music = Mix_LoadMUS(filename);
    if (!module->music) {
        std::fprintf(stderr, "SDL_mixer could not load tracker music '%s': %s\n",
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
