#pragma once

#include <memory>
#include <vector>
#include <string>

#include "ben_debug.h"
#include "fmod.h"

#define CHANNEL_NUMBER 32

class Music {
   public:
    virtual ~Music() {}
    virtual void Play() const = 0;
    virtual void Stop() const = 0;
    virtual void set_volume(int v) = 0;
    virtual bool IsLoaded() const = 0;
    virtual void Prewarm() const {}
};

// TODO: ModMusic appears to be unused. Make sure it can safely be removed to
// simplify the code.
class ModMusic : public Music {
   public:
    ModMusic(const std::string& path) : mod_(FMUSIC_LoadSong(path.c_str())) {
        if (!mod_) {
            // An unavailable optional tracker decoder must not terminate the game.
            // Keep this slot so music indices in the original data remain valid.
            debug << "ModMusic(\"" << path << "\") unsupported; skipping track\n";
        }
    }

    ~ModMusic() override { if (mod_) FMUSIC_FreeSong(mod_); }
    void Play() const override { if (mod_) FMUSIC_PlaySong(mod_); }
    void Stop() const override { if (mod_) FMUSIC_StopSong(mod_); }
    void set_volume(int v) override {
        if (mod_) FMUSIC_SetMasterVolume(mod_, v);
    }
    bool IsLoaded() const override { return mod_ != nullptr; }

   private:
    FMUSIC_MODULE* mod_;
};

class Mp3Music : public Music {
   public:
    Mp3Music(const std::string& fname, bool loop = true)
        : mp3_(FSOUND_Stream_OpenFile(
              fname.c_str(), loop ? FSOUND_LOOP_NORMAL : FSOUND_LOOP_OFF, 0)) {
        if (!mp3_) {
            // Unsupported legacy .zik codecs should silence this track, not crash.
            debug << "Mp3Music(\"" << fname << "\") unsupported; skipping track\n";
        }
    }

    ~Mp3Music() override { if (mp3_) FSOUND_Stream_Close(mp3_); }
    void Play() const override { if (mp3_) FSOUND_Stream_Play(0, mp3_); }
    void Stop() const override { if (mp3_) FSOUND_Stream_Stop(mp3_); }
    void set_volume(int v) override {
        // The port's music volume is global (one track plays at a time).
        if (mp3_) BB_FSOUND_Stream_SetVolume(mp3_, v);
    }
    bool IsLoaded() const override { return mp3_ != nullptr; }
    void Prewarm() const override { if (mp3_) BB_FSOUND_Stream_Prewarm(mp3_); }

   private:
    FSOUND_STREAM* mp3_;
};

class MusicBank {
   protected:
    std::vector<std::unique_ptr<Music>> musics_;
    std::vector<std::string> musicPaths_;
    std::vector<long long> musicFileSizes_;
    std::string manifest_;       // manifest the current tracks were opened from
    bool manifestLoop_ = true;   // loop flag they were opened with

   public:
    MusicBank() = default;
    ~MusicBank();
    void clear();
    void setVol(int v);
    bool open(const char* file, bool loop = true);
    void play(int n);
    void stop(int n);
    void stop();  // Stoppe TOUTES les musiques
};
