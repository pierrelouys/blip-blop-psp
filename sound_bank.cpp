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
#include <fstream>
#include <algorithm>
#include <string>
#include "bb_diag.h"

#include "ben_debug.h"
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

    std::string resolved_path = nom_fic ? nom_fic : "";
    std::replace(resolved_path.begin(), resolved_path.end(), '\\', '/');
#if defined(__PSP__)
    // The asset converter writes lower-rate mono SFX banks to data_psp/ while
    // leaving originals intact. Prefer converted banks when present.
    if (resolved_path.compare(0, 5, "data/") == 0) {
        const std::string converted_path = std::string("data_psp/") + resolved_path.substr(5);
        std::ifstream converted(converted_path.c_str(), std::ios::binary);
        if (converted.good()) {
            resolved_path = converted_path;
            converted.close();
        }
    }
#endif
    BB_DiagPrintf("[BB-DIAG] sfxbank.load: requested='%s' resolved='%s'\n",
                  nom_fic ? nom_fic : "(null)", resolved_path.c_str());

    std::ifstream fh(resolved_path.c_str(), std::ios::binary);

    if (!fh.good()) {
        debug << "SoundBank::loadSFX() -> Impossible d'ouvrir le fichier "
              << resolved_path << "\n";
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

    filename_ = resolved_path;

    return true;
}
