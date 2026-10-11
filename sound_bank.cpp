/******************************************************************
 *
 *
 *		------------------
 *		  SoundBank.cpp
 *		------------------
 *
 *		Classe SoundBank
 *
 *		Représente un tableau/une banque de sons (Sound).
 *
 *
 *		Prosper / LOADED -   V 0.1 - 16 Juillet 2000
 *
 *
 *
 ******************************************************************/

//-----------------------------------------------------------------------------
//		Headers
//-----------------------------------------------------------------------------

#include <malloc.h>
#include <string.h>
#include <algorithm>
#include <fstream>
#include <string>

#include "ben_debug.h"
#include "bb_diag.h"
#include "sound.h"
#include "sound_bank.h"

//-----------------------------------------------------------------------------
//		Méthodes
//-----------------------------------------------------------------------------

void SoundBank::reload() {
    if (!filename_.empty()) {
        loadSFX(filename_.c_str());
    }
}

bool SoundBank::loadSFX(const char* nom_fic) {
    int n_buff;  // Nombre de buffers
    int taille;  // Taille d'un WAV
    void* ptr;
    if (!nom_fic || !*nom_fic) return false;

    std::string resolvedPath(nom_fic);
    std::replace(resolvedPath.begin(), resolvedPath.end(), '\\', '/');
#if defined(__PSP__)
    // Converted IMA ADPCM SFX banks live beside the indexed graphics mirror.
    // Prefer them on PSP, but transparently fall back to the original bank.
    if (resolvedPath.compare(0, 5, "data/") == 0) {
        const std::string convertedPath = std::string("data_psp/") + resolvedPath.substr(5);
        std::ifstream converted(convertedPath.c_str(), std::ios::binary);
        if (converted.good()) resolvedPath = convertedPath;
    }
#endif
    std::ifstream fh(resolvedPath.c_str(), std::ios::binary);

    if (!fh.good()) {
        debug << "SoundBank::loadSFX() -> Impossible d'ouvrir le fichier "
              << resolvedPath << "\n";
        return false;
    }

    int nb_snd;
    fh.read(reinterpret_cast<char*>(&nb_snd), sizeof(nb_snd));

    if (nb_snd < 1) {
        debug << "SoundBank::loadSFX() -> Fichier " << nom_fic << " corrompu\n";
        return false;
    }
    tab_.resize(nb_snd);

    for (int i = 0; i < nb_snd; i++) {
        // Nombre de buffers
        fh.read(reinterpret_cast<char*>(&n_buff), sizeof(n_buff));
        fh.read(reinterpret_cast<char*>(&taille), sizeof(taille));  // Taille

        ptr = malloc(taille);

        if (ptr == NULL) {
            debug << "SoundBank::loadSFX() -> Pas assez de mémoire\n";
            return false;
        }

        // Copie le schnuf en mémoire
        //
        fh.read(reinterpret_cast<char*>(ptr), taille);

        tab_[i] = std::make_unique<Sound>();
        tab_[i]->loadFromMem(ptr, taille);

        free(ptr);
    }

    filename_ = resolvedPath;
    BB_DiagPrintf("[BB-DIAG] soundbank: loaded path='%s' sounds=%d\n",
                  resolvedPath.c_str(), nb_snd);

    return true;
}
