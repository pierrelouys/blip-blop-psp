#pragma once

#include <memory>
#include <vector>

#include "ben_debug.h"
#include "fmod.h"

#define CHANNEL_NUMBER 32

class Music {
   public:
    virtual ~Music() {}
    virtual void Play() const = 0;
    virtual void Stop() const = 0;
    virtual void set_volume(int v) = 0;
};

// TODO: ModMusic appears to be unused. Make sure it can safely be removed to
// simplify the code.
class ModMusic : public Music {
   public:
    explicit ModMusic(const std::string& path) : path_(path), mod_(nullptr) {}
    ~ModMusic() override { Stop(); }
    void Play() const override {
        if (!mod_) mod_ = FMUSIC_LoadSong(path_.c_str());
        if (!mod_) {
            debug << "ModMusic(\"" << path_ << "\") unsupported; skipping track\n";
            return;
        }
        FMUSIC_PlaySong(mod_);
    }
    void Stop() const override {
        if (mod_) {
            FMUSIC_StopSong(mod_);
            FMUSIC_FreeSong(mod_);
            mod_ = nullptr;
        }
    }
    void set_volume(int v) override { if (mod_) FMUSIC_SetMasterVolume(mod_, v); }
   private:
    std::string path_;
    mutable FMUSIC_MODULE* mod_;
};

class Mp3Music : public Music {
   public:
    Mp3Music(const std::string& fname, bool loop = true)
        : path_(fname), loop_(loop), mp3_(nullptr) {}
    ~Mp3Music() override { Stop(); }
    void Play() const override {
        if (!mp3_) {
            mp3_ = FSOUND_Stream_OpenFile(
                path_.c_str(), loop_ ? FSOUND_LOOP_NORMAL : FSOUND_LOOP_OFF, 0);
        }
        if (!mp3_) {
            debug << "Mp3Music(\"" << path_ << "\") unsupported; skipping track\n";
            return;
        }
        if (FSOUND_Stream_Play(0, mp3_) < 0) {
            FSOUND_Stream_Close(mp3_);
            mp3_ = nullptr;
        }
    }
    void Stop() const override {
        if (mp3_) {
            FSOUND_Stream_Stop(mp3_);
            FSOUND_Stream_Close(mp3_);
            mp3_ = nullptr;
        }
    }
    void set_volume(int) override {
        // SDL_mixer uses a global music volume; retain the old per-track no-op.
    }
   private:
    std::string path_;
    bool loop_;
    mutable FSOUND_STREAM* mp3_;
};

class MusicBank {
   protected:
    std::vector<std::unique_ptr<Music>> musics_;

   public:
    void setVol(int v);
    bool open(const char* file, bool loop = true);
    void play(int n);
    void stop(int n);
    void stop();  // Stoppe TOUTES les musiques
};
