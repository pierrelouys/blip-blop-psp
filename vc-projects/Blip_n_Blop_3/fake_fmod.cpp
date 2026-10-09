#include "fmod.h"

#include <cstdio>
#include <SDL2/SDL_mixer.h>
#include "ben_debug.h"

extern "C" {
struct FMUSIC_MODULE {};
struct FSOUND_STREAM {
    Mix_Music* music;
    int loop;
};
struct FSOUND_SAMPLE {
    Mix_Chunk* chunk;
    int loop;
};

typedef struct FMUSIC_MODULE FMUSIC_MODULE;
typedef struct FSOUND_STREAM FSOUND_STREAM;
typedef struct FSOUND_SAMPLE FSOUND_SAMPLE;

FSOUND_SAMPLE* FSOUND_Sample_Load(int index,
                                  const char* buffer,
                                  unsigned int mode,
                                  int memlength) {
    debug << "FSOUND_Sample_Load: index=" << index << " mode=" << mode << " bytes=" << memlength << "\n";
    if (!buffer) { debug << "FSOUND_Sample_Load: NULL source\n"; return nullptr; }
    FSOUND_SAMPLE* sample = new FSOUND_SAMPLE;
    sample->loop = 0;
    if (mode & FSOUND_LOADMEMORY) {
        SDL_RWops* rw = SDL_RWFromConstMem(buffer, memlength);
        sample->chunk = rw ? Mix_LoadWAV_RW(rw, 1) : nullptr;
    } else {
        sample->chunk = Mix_LoadWAV(buffer);
    }
    if (!sample->chunk) {
        debug << "FSOUND_Sample_Load: failed: " << Mix_GetError() << "\n";
        delete sample; return nullptr;
    }
    debug << "FSOUND_Sample_Load: success\n";
    return sample;
}
int FSOUND_PlaySound(int channel, FSOUND_SAMPLE* sptr) {
    if (!sptr || !sptr->chunk) return -1;
    return Mix_PlayChannel(channel, sptr->chunk, sptr->loop);
}
signed char FSOUND_Sample_SetLoopMode(FSOUND_SAMPLE* sptr,
                                      unsigned int loopmode) {
    if (!sptr) return 0;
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
    debug << "FSOUND_Stream_OpenFile: before Mix_LoadMUS path=" << (filename ? filename : "(null)") << "\n";
    if (!filename) return nullptr;
    FSOUND_STREAM* stream = new FSOUND_STREAM;
    stream->loop = (mode & FSOUND_LOOP_NORMAL) ? 1 : 0;
    stream->music = Mix_LoadMUS(filename);
    if (!stream->music) {
        debug << "FSOUND_Stream_OpenFile: Mix_LoadMUS failed: " << Mix_GetError() << "\n";
        delete stream; return nullptr;
    }
    debug << "FSOUND_Stream_OpenFile: loaded\n";
    return stream;
}
int FSOUND_Stream_Play(int channel, FSOUND_STREAM* stream) {
    (void)channel;
    debug << "FSOUND_Stream_Play: entered\n";
    if (!stream || !stream->music) return false;
    int rc = Mix_PlayMusic(stream->music, stream->loop ? -1 : 0);
    debug << "FSOUND_Stream_Play: Mix_PlayMusic returned " << rc << "\n";
    return rc == 0;
}
signed char FSOUND_Stream_Stop(FSOUND_STREAM* stream) {
    debug << "FSOUND_Stream_Stop: entered\n";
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
    debug << "FSOUND_Init: entered mixrate=" << mixrate
          << " channels=" << maxsoftwarechannels << " flags=" << flags << "\n";
    int requested = MIX_INIT_FLAC | MIX_INIT_MOD | MIX_INIT_MP3 | MIX_INIT_OGG;
    debug << "FSOUND_Init: before Mix_Init flags=" << requested << "\n";
    int initted = Mix_Init(requested);
    debug << "FSOUND_Init: Mix_Init returned flags=" << initted
          << " error=\"" << Mix_GetError() << "\"\n";
    // Codec support is optional; the game may continue with effects even if a
    // packaged mixer omits a music decoder.
    (void)flags;
    debug << "FSOUND_Init: before Mix_OpenAudio\n";
    int audioResult = Mix_OpenAudio(mixrate, MIX_DEFAULT_FORMAT, 2, 1024);
    debug << "FSOUND_Init: Mix_OpenAudio returned " << audioResult
          << " error=\"" << Mix_GetError() << "\"\n";
    if (audioResult == -1) {
        debug << "FSOUND_Init: audio device failed; returning false\n";
        Mix_Quit();
        return 0;
    }
    int channelCount = Mix_AllocateChannels(maxsoftwarechannels > 0 ? maxsoftwarechannels : 8);
    debug << "FSOUND_Init: Mix_AllocateChannels returned " << channelCount << "\n";
    debug << "FSOUND_Init: returning success\n";
    return 1;
}
void FSOUND_Close() {
    debug << "FSOUND_Close: entered\n";
    Mix_HaltMusic();
    Mix_CloseAudio();
    Mix_Quit();
    debug << "FSOUND_Close: complete\n";
}
int FSOUND_GetError() { return true; }
signed char FMUSIC_PlaySong(FMUSIC_MODULE* mod) { return true; }
FMUSIC_MODULE* FMUSIC_LoadSong(const char* name) { return nullptr; }
signed char FMUSIC_SetMasterVolume(FMUSIC_MODULE* mod, int volume) {
    return true;
}
signed char FMUSIC_StopSong(FMUSIC_MODULE* mod) { return true; }
signed char FMUSIC_FreeSong(FMUSIC_MODULE* mod) { return true; }
signed char FSOUND_SetPriority(int channel, int priority) { return true; }
}
