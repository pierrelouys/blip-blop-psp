#include "bb_diag.h"
#include "bb_perf.h"
#include "music_bank.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <fstream>
#include <iostream>
#include <string>
#include "ben_debug.h"
#include "config.h"
#include "fmod__errors.h"

#define TYPE_MOD 0
#define TYPE_MP3 1

MusicBank::~MusicBank() { clear(); }

void MusicBank::clear() {
    for (std::size_t i = 0; i < musicPaths_.size(); ++i) {
        if (musicPaths_[i].empty()) continue; // failed loads have FAIL, not UNLOAD
        char note[160];
        std::snprintf(note, sizeof(note), "stream/decoder RAM is backend-managed and not exposed; %s",
                      i < musicFileSizes_.size() ? "source size recorded" : "source size unknown");
        BB_AssetEvent("UNLOAD", "music-track", musicPaths_[i].c_str(), -1,
                      i < musicFileSizes_.size() ? musicFileSizes_[i] : -1, note);
    }
    musics_.clear();
    musicPaths_.clear();
    musicFileSizes_.clear();
    manifest_.clear();
}

bool MusicBank::open(const char* file, bool loop) {
    BB_DiagPrintf( "[BB-DIAG] musicbank.open: begin file='%s' loop=%d music_on=%d\n",
                 file ? file : "(null)", loop ? 1 : 0, music_on ? 1 : 0);
    fflush(stderr);
    if (!music_on) {
        BB_AssetEvent("SKIP", "music-bank", file, 0, BB_AssetFileSize(file),
                      "music disabled; manifest and tracks not opened");
        BB_DiagPrintf( "[BB-DIAG] musicbank.open: skipped because music is disabled\n");
        fflush(stderr);
        return true;
    }

    // Same manifest, same loop mode, every track opened: the streams are only
    // handles on the files, so keep them (opening an MP3 stream costs a scan of
    // the whole file) and just make sure nothing is playing.
    if (file && !musics_.empty() && manifest_ == file && manifestLoop_ == loop) {
        bool allOpen = true;
        for (std::size_t i = 0; i < musics_.size(); ++i) {
            if (!musics_[i] || !musics_[i]->IsLoaded() || i >= musicPaths_.size() ||
                musicPaths_[i].empty()) {
                allOpen = false;
                break;
            }
        }
        if (allOpen) {
            stop();
            BB_DiagPrintf("[BB-DIAG] musicbank.open: reuse file='%s' count=%lu (already open)\n",
                          file, static_cast<unsigned long>(musics_.size()));
            return true;
        }
    }

    std::ifstream f(file, std::ios::in);

    if (f.is_open() == 0) {
        BB_AssetEvent("FAIL", "music-manifest", file, -1,
                      BB_AssetFileSize(file), "could not open music manifest");
        debug << "MusicBank::load() -> Impossible d'ouvrir le fichier " << file
              << "\n";
        return false;
    }

    BB_AssetEvent("LOAD", "music-manifest", file, 0, BB_AssetFileSize(file),
                  "manifest parsed; file buffer is transient");
    int nb_musics;
    f >> nb_musics;
    BB_DiagPrintf( "[BB-DIAG] musicbank.open: count=%d file='%s'\n",
                 nb_musics, file ? file : "(null)");
    fflush(stderr);

    if (nb_musics < 1) {
        f.close();
        BB_AssetEvent("UNLOAD", "music-manifest", file, 0, BB_AssetFileSize(file),
                      "invalid manifest rejected; transient file buffer closed");
        debug << "MusicBank::load() -> Fichier " << file << " corrompu ("
              << nb_musics << ")\n";
        return false;
    }

    clear();
    musics_.resize(nb_musics);
    musicPaths_.resize(nb_musics);
    musicFileSizes_.resize(nb_musics, -1);

    for (int i = 0; i < nb_musics; i++) {
        int type;
        f >> type;
        std::string fname;
        f >> fname;
        std::replace(fname.begin(), fname.end(), '\\', '/');

        BB_DiagPrintf( "[BB-DIAG] musicbank.open: entry index=%d type=%d path='%s'\n",
                     i, type, fname.c_str());
        fflush(stderr);
        const long long sourceBytes = BB_AssetFileSize(fname.c_str());
        if (type == TYPE_MOD) {
            musics_[i].reset(new ModMusic(fname));
        } else {  // TYPE_MP3
            musics_[i].reset(new Mp3Music(fname, loop));
        }
        musicFileSizes_[i] = sourceBytes;
        if (musics_[i] && musics_[i]->IsLoaded()) {
            musicPaths_[i] = fname;
            BB_AssetEvent("LOAD", "music-track", fname.c_str(), -1,
                          sourceBytes,
                          type == TYPE_MOD
                            ? "module loaded; resident RAM not exposed by backend"
                            : "stream opened; decoder/buffer RAM not exposed by backend");
        } else {
            BB_AssetEvent("FAIL", "music-track", fname.c_str(), -1, sourceBytes,
                          "music backend failed to load track");
        }
        BB_DiagPrintf( "[BB-DIAG] musicbank.open: entry loaded index=%d object=%p\n",
                     i, static_cast<void*>(musics_[i].get()));
        fflush(stderr);
    }

    // The first Mix_PlayMusic() of a freshly opened stream can stall for over a
    // second on the large track. Pay that here, while the level is still
    // loading, instead of as a mid-level hitch. Set to false to skip.
    static const bool kPrewarmMusic = true;
    if (kPrewarmMusic) {
        for (std::size_t i = 0; i < musics_.size(); ++i)
            if (musics_[i] && musics_[i]->IsLoaded()) musics_[i]->Prewarm();
    }

    f.close();
    manifest_ = file ? file : "";
    manifestLoop_ = loop;
    BB_AssetEvent("UNLOAD", "music-manifest", file, 0, BB_AssetFileSize(file),
                  "manifest parsing complete; no persistent file buffer retained");
    BB_DiagPrintf( "[BB-DIAG] musicbank.open: end file='%s' count=%d\n",
                 file ? file : "(null)", nb_musics);
    fflush(stderr);
    return true;
}

void MusicBank::play(int n) {
    BBPerfScope perfSound(BBP_SOUND);
    BB_DiagPrintf( "[BB-DIAG] musicbank.play: begin index=%d count=%lu music_on=%d\n",
                 n, static_cast<unsigned long>(musics_.size()), music_on ? 1 : 0);
    fflush(stderr);
    if (!music_on) {
        BB_DiagPrintf( "[BB-DIAG] musicbank.play: skipped because music is disabled\n");
        fflush(stderr);
        return;
    }

    if (n < 0 || n >= musics_.size()) {
        debug << "MusicBank::play() -> Tentative de jouer une musique non "
                 "chargée : "
              << n << "\n";
        return;
    }

    Music* selected = musics_[n].get();
    BB_DiagPrintf( "[BB-DIAG] musicbank.play: dispatch index=%d object=%p\n",
                 n, static_cast<void*>(selected));
    fflush(stderr);
    selected->Play();
    BB_DiagPrintf( "[BB-DIAG] musicbank.play: returned index=%d\n", n);
    fflush(stderr);
}

void MusicBank::stop(int n) {
    BBPerfScope perfSound(BBP_SOUND);
    if (!music_on) return;

    if (n < 0 || n >= musics_.size()) {
        debug << "MusicBank::stop() -> Tentative de stoper une musique non "
                 "chargée : "
              << n << "\n";
        return;
    }

    musics_[n]->Stop();
}

void MusicBank::stop() {
    for (int i = 0; i < musics_.size(); i++) {
        stop(i);
    }
}

void MusicBank::setVol(int v) {
    if (!music_on) return;

    for (int i = 0; i < musics_.size(); i++) {
        musics_[i]->set_volume(v);
    }
}
