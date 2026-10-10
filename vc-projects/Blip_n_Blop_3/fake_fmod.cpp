#include "fmod.h"
#include "ben_debug.h"

#include <stdio.h>
#include <SDL2/SDL_mixer.h>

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
    int loop;
};

typedef struct FMUSIC_MODULE FMUSIC_MODULE;
typedef struct FSOUND_STREAM FSOUND_STREAM;
typedef struct FSOUND_SAMPLE FSOUND_SAMPLE;

static bool mixerInitialized = false;
static bool audioDeviceOpen = false;

FSOUND_SAMPLE* FSOUND_Sample_Load(int index,
                                  const char* buffer,
                                  unsigned int mode,
                                  int memlength) {
    (void)index;
    if (!buffer)
        return nullptr;

    FSOUND_SAMPLE* sample = new FSOUND_SAMPLE;
    sample->loop = 0;
    if (mode & FSOUND_LOADMEMORY) {
        if (memlength <= 0) {
            delete sample;
            return nullptr;
        }
        SDL_RWops* rw = SDL_RWFromConstMem(buffer, memlength);
        sample->chunk = rw ? Mix_LoadWAV_RW(rw, 1) : nullptr;
    } else {
        // Ordinary FSOUND_Sample_Load calls pass a filename and length=0.
        sample->chunk = Mix_LoadWAV(buffer);
    }
    if (!sample->chunk) {
        printf("SDL_mixer sample load failed: %s\n", Mix_GetError());
        delete sample;
        return nullptr;
    }
    return sample;
}
int FSOUND_PlaySound(int channel, FSOUND_SAMPLE* sptr) {
    if (!sptr || !sptr->chunk) return -1;
    return Mix_PlayChannel(channel, sptr->chunk, sptr->loop);
}
signed char FSOUND_Sample_SetLoopMode(FSOUND_SAMPLE* sptr,
                                      unsigned int loopmode) {
    if (sptr)
        sptr->loop = (loopmode & FSOUND_LOOP_NORMAL) ? -1 : 0;
    return true;
}

signed char FSOUND_StopSound(int channel) {
    Mix_HaltChannel(channel);
    return true;
}

void FSOUND_Sample_Free(FSOUND_SAMPLE* sptr) {
    if (!sptr) return;
    if (sptr->chunk) Mix_FreeChunk(sptr->chunk);
    delete sptr;
}

FSOUND_STREAM* FSOUND_Stream_OpenFile(const char* filename,
                                      unsigned int mode,
                                      int memlength) {
    (void)memlength; // The legacy call path opens music by filename.
    if (!filename)
        return nullptr;
    FSOUND_STREAM* stream = new FSOUND_STREAM;
    stream->music = Mix_LoadMUS(filename);
    stream->loops = (mode & FSOUND_LOOP_NORMAL) ? -1 : 0;
    if (!stream->music) {
        printf("Mix_LoadMUS(\"%s\"): %s\n", filename, Mix_GetError());
        delete stream;
        return nullptr;
    }
    return stream;
}
int FSOUND_Stream_Play(int channel, FSOUND_STREAM* stream) {
    (void)channel;
    if (!stream || !stream->music) return false;
    return Mix_PlayMusic(stream->music, stream->loops) == 0;
}
signed char FSOUND_Stream_Stop(FSOUND_STREAM* stream) {
    (void)stream;
    Mix_HaltMusic();
    return true;
}
signed char FSOUND_Stream_Close(FSOUND_STREAM* stream) {
    if (!stream) return true;
    if (stream->music) Mix_FreeMusic(stream->music);
    delete stream;
    return true;
}

signed char FSOUND_Init(int mixrate,
                        int maxsoftwarechannels,
                        unsigned int flags) {
    (void)flags;
    debug << "fake_fmod: FSOUND_Init entered; mixrate=" << mixrate
          << ", channels=" << maxsoftwarechannels << "\n";
    debug << "fake_fmod: preparing optional codec flags\n";
#if defined(BLIP_PSP) || defined(__PSP__)
    // The PSP SDL2_mixer package reports MOD/MP3/OGG support (flags 0x1a)
    // but does not provide FLAC (flag 0x01). Do not request FLAC on PSP:
    // it is optional and the game does not need it to initialize audio.
    const int requestedCodecs = MIX_INIT_MOD | MIX_INIT_MP3 | MIX_INIT_OGG;
#else
    const int requestedCodecs =
        MIX_INIT_FLAC | MIX_INIT_MOD | MIX_INIT_MP3 | MIX_INIT_OGG;
#endif
    debug << "fake_fmod: about to call Mix_Init\n";
    const int initializedCodecs = Mix_Init(requestedCodecs);
    debug << "fake_fmod: Mix_Init returned flags=" << initializedCodecs << "\n";
    mixerInitialized = true;
    debug << "fake_fmod: mixerInitialized set\n";
#if defined(BLIP_PSP) || defined(__PSP__)
    // Avoid the PSP printf/Mix_GetError diagnostic path here. Missing optional
    // decoders must never prevent the application from reaching Mix_OpenAudio.
    if ((initializedCodecs & requestedCodecs) != requestedCodecs) {
        debug << "fake_fmod: one or more requested optional codecs unavailable; continuing\n";
    }
#else
    if ((initializedCodecs & requestedCodecs) != requestedCodecs) {
        printf("Mix_Init: optional codecs unavailable: %s\n", Mix_GetError());
    }
#endif

    debug << "fake_fmod: about to call Mix_OpenAudio\n";
    if (Mix_OpenAudio(mixrate, MIX_DEFAULT_FORMAT, 2, 1024) == -1) {
        debug << "fake_fmod: Mix_OpenAudio failed\n";
        printf("Mix_OpenAudio: %s\n", Mix_GetError());
        Mix_Quit();
        mixerInitialized = false;
        return 0;
    }
    debug << "fake_fmod: Mix_OpenAudio succeeded\n";
    audioDeviceOpen = true;
    debug << "fake_fmod: audioDeviceOpen set\n";
    debug << "fake_fmod: about to call Mix_AllocateChannels\n";
    const int allocatedChannels = Mix_AllocateChannels(maxsoftwarechannels > 0 ? maxsoftwarechannels : 8);
    debug << "fake_fmod: Mix_AllocateChannels returned " << allocatedChannels << "\n";
    debug << "fake_fmod: FSOUND_Init returning success\n";
    return 1;
}
void FSOUND_Close() {
    if (audioDeviceOpen) {
        Mix_CloseAudio();
        audioDeviceOpen = false;
    }
    if (mixerInitialized) {
        Mix_Quit();
        mixerInitialized = false;
    }
}
int FSOUND_GetError() { return true; }
signed char FMUSIC_PlaySong(FMUSIC_MODULE* mod) {
    if (!mod || !mod->music)
        return false;
    return Mix_PlayMusic(mod->music, -1) == 0;
}
FMUSIC_MODULE* FMUSIC_LoadSong(const char* name) {
    if (!name)
        return nullptr;
    FMUSIC_MODULE* mod = new FMUSIC_MODULE;
    mod->music = Mix_LoadMUS(name);
    if (!mod->music) {
        printf("Mix_LoadMUS(\"%s\"): %s\n", name, Mix_GetError());
        delete mod;
        return nullptr;
    }
    return mod;
}
signed char FMUSIC_SetMasterVolume(FMUSIC_MODULE* mod, int volume) {
    if (!mod || !mod->music)
        return false;
    if (volume < 0) volume = 0;
    if (volume > 255) volume = 255;
    Mix_VolumeMusic(volume * MIX_MAX_VOLUME / 255);
    return true;
}
signed char FMUSIC_StopSong(FMUSIC_MODULE* mod) {
    if (!mod)
        return false;
    Mix_HaltMusic();
    return true;
}
signed char FMUSIC_FreeSong(FMUSIC_MODULE* mod) {
    if (!mod)
        return true;
    if (mod->music)
        Mix_FreeMusic(mod->music);
    delete mod;
    return true;
}
signed char FSOUND_SetPriority(int channel, int priority) { return true; }
}
