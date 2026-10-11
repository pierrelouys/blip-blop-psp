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

#include "ben_debug.h"
#include "sound.h"
#include "sound_bank.h"
#include "bb_diag.h"

//-----------------------------------------------------------------------------
//		Méthodes
//-----------------------------------------------------------------------------

void SoundBank::reload() {
    if (!filename_.empty()) {
        loadSFX(filename_.c_str());
    }
}

bool SoundBank::loadSFX(const char* nom_fic) {
    std::ifstream fh(nom_fic, std::ios::binary);
    if (!fh.good()) {
        debug << "SoundBank::loadSFX() -> Impossible d'ouvrir le fichier "
              << nom_fic << "\n";
        return false;
    }

    int nb_snd = 0;
    fh.read(reinterpret_cast<char*>(&nb_snd), sizeof(nb_snd));
    if (!fh || nb_snd < 1 || nb_snd > 4096) {
        debug << "SoundBank::loadSFX() -> Fichier " << nom_fic << " corrompu\n";
        return false;
    }

    BB_DiagPrintf("[BB-DIAG] audio.sfxbank: indexed path='%s' entries=%d (PCM deferred until play)\n", nom_fic, nb_snd);
    std::vector<std::unique_ptr<Sound>> new_tab;
    new_tab.reserve((size_t)nb_snd);
    for (int i = 0; i < nb_snd; ++i) {
        int n_buff = 0;
        int taille = 0;
        fh.read(reinterpret_cast<char*>(&n_buff), sizeof(n_buff));
        fh.read(reinterpret_cast<char*>(&taille), sizeof(taille));
        if (!fh || taille <= 0) {
            debug << "SoundBank::loadSFX() -> Entrée invalide " << i
                  << " dans " << nom_fic << "\n";
            return false;
        }
        const std::streamoff offset = fh.tellg();
        if (offset < 0) return false;
        fh.seekg((std::streamoff)taille, std::ios::cur);
        if (!fh) {
            debug << "SoundBank::loadSFX() -> Données tronquées entrée " << i
                  << " dans " << nom_fic << "\n";
            return false;
        }
        std::unique_ptr<Sound> sound(new Sound());
        if (!sound->loadFromFileRange(nom_fic, (long)offset, taille)) return false;
        new_tab.push_back(std::move(sound));
    }

    tab_.swap(new_tab);
    filename_ = nom_fic;
    BB_DiagPrintf("[BB-DIAG] audio.sfxbank: ready path='%s' entries=%lu decodedPCM=0 bytes\n", nom_fic, (unsigned long)tab_.size());
    return true;
}
