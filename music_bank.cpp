#include "bb_diag.h"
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

void MusicBank::clear() {
    // Stop tracks directly: stop() intentionally honors the user-facing
    // music_on toggle, but teardown must stop handles even after it is off.
    for (std::size_t i = 0; i < musics_.size(); ++i) {
        if (musics_[i]) musics_[i]->Stop();
    }
    musics_.clear();
    std::vector<std::unique_ptr<Music> > empty;
    musics_.swap(empty);
}

bool MusicBank::open(const char* file, bool loop) {
    BB_DiagPrintf( "[BB-DIAG] musicbank.open: begin file='%s' loop=%d music_on=%d\n",
                 file ? file : "(null)", loop ? 1 : 0, music_on ? 1 : 0);
    fflush(stderr);
    if (!music_on) {
        BB_DiagPrintf( "[BB-DIAG] musicbank.open: skipped because music is disabled\n");
        fflush(stderr);
        return true;
    }

    std::ifstream f(file, std::ios::in);

    if (f.is_open() == 0) {
        debug << "MusicBank::load() -> Impossible d'ouvrir le fichier " << file
              << "\n";
        return false;
    }

    int nb_musics;
    f >> nb_musics;
    BB_DiagPrintf( "[BB-DIAG] musicbank.open: count=%d file='%s'\n",
                 nb_musics, file ? file : "(null)");
    fflush(stderr);

    if (nb_musics < 1) {
        f.close();
        debug << "MusicBank::load() -> Fichier " << file << " corrompu ("
              << nb_musics << ")\n";
        return false;
    }

    // Release the old decoded tracks before constructing their replacements.
    clear();
    musics_.resize(nb_musics);

    for (int i = 0; i < nb_musics; i++) {
        int type;
        f >> type;
        std::string fname;
        f >> fname;
        std::replace(fname.begin(), fname.end(), '\\', '/');

        BB_DiagPrintf( "[BB-DIAG] musicbank.open: entry index=%d type=%d path='%s'\n",
                     i, type, fname.c_str());
        fflush(stderr);
        if (type == TYPE_MOD) {
            musics_[i].reset(new ModMusic(fname));
        } else {  // TYPE_MP3
            musics_[i].reset(new Mp3Music(fname, loop));
        }
        BB_DiagPrintf( "[BB-DIAG] musicbank.open: entry loaded index=%d object=%p\n",
                     i, static_cast<void*>(musics_[i].get()));
        fflush(stderr);
    }

    f.close();
    BB_DiagPrintf( "[BB-DIAG] musicbank.open: end file='%s' count=%d\n",
                 file ? file : "(null)", nb_musics);
    fflush(stderr);
    return true;
}

void MusicBank::play(int n) {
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
