#include "fmod.h"

#include <SDL2/SDL_mixer.h>
#include <cstdio>
#include <cstring>
#include <new>

namespace {
// Original FMOD 3 detected music formats from file contents. SDL_mixer's
// filename-based loader can mistake the game's .zik files for tracker modules,
// so sniff common signatures and explicitly select a decoder first.
Mix_Music* LoadMusicBySignature(const char* filename) {
    if (!filename) return nullptr;

    Uint8 header[1100] = {};
    size_t bytes = 0;
    SDL_RWops* probe = SDL_RWFromFile(filename, "rb");
    if (probe) {
        bytes = SDL_RWread(probe, header, 1, sizeof(header));
        SDL_RWclose(probe);
    }

    Mix_MusicType type = MUS_NONE;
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
        // MP3 files without an ID3 tag begin with an MPEG audio frame sync.
        // Search a small prefix because a few encoders prepend padding bytes.
        const size_t scan = bytes < 32 ? bytes : 32;
        for (size_t i = 0; i + 1 < scan; ++i) {
            if (header[i] == 0xFF && (header[i + 1] & 0xE0) == 0xE0) {
                type = MUS_MP3;
                break;
            }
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
        SDL_RWops* src = SDL_RWFromFile(filename, "rb");
        if (src) {
            Mix_Music* music = Mix_LoadMUSType_RW(src, type, 1);
            if (music) return music;
            std::fprintf(stderr,
                         "SDL_mixer decoder %d could not load music '%s': %s\n",
                         static_cast<int>(type), filename, Mix_GetError());
        }
    }

    // Keep SDL_mixer's regular extension-based probing as a final fallback.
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
    if (Mix_OpenAudio(mixrate, MIX_DEFAULT_FORMAT, 2, 1024) == -1) {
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
