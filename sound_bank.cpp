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
#include "bb_fileio.h"
#include <cstdio>

//-----------------------------------------------------------------------------
//		Méthodes
//-----------------------------------------------------------------------------

SoundBank::~SoundBank() { clear(); }

void SoundBank::clear() {
    for (std::size_t i = 0; i < tab_.size(); ++i) {
        if (!tab_[i]) continue;
        unsigned long long bytes = i < residentEstimates_.size() ? residentEstimates_[i] : 0ULL;
        if (bytes == 0ULL) continue; // failed/empty samples have no measured decoded payload to unload
        char assetName[256];
        std::snprintf(assetName, sizeof(assetName), "%.180s#sample[%lu]", residentFilename_.c_str(),
                      static_cast<unsigned long>(i));
        BB_AssetEvent("UNLOAD", "sound-sample", assetName,
                      static_cast<long long>(bytes), -1,
                      "decoded sample released; resident size estimated from FMOD sample mode/length");
    }
    tab_.clear();
    residentEstimates_.clear();
    if (assetResident_ && !residentFilename_.empty())
        BB_AssetEvent("UNLOAD", "sound-bank", residentFilename_.c_str(), 0, -1,
                      "bank container released; sample estimates logged individually");
    assetResident_ = false;
    residentFilename_.clear();
    filename_.clear();
}

void SoundBank::reload() {
    if (!filename_.empty()) {
        loadSFXFile(filename_.c_str(), false);
    }
}

bool SoundBank::loadSFX(const char* nom_fic) { return loadSFXFile(nom_fic, true); }

bool SoundBank::loadSFXFile(const char* nom_fic, bool allowReuse) {
    int n_buff;  // Nombre de buffers
    int taille;  // Taille d'un WAV
    void* ptr;
    // Preserve the path when reload() passes filename_.c_str(): clear() resets filename_.
    const std::string sourceName = nom_fic ? nom_fic : "";

    // Same bank as the one already resident (e.g. smurf.sfx for snuf1 -> snuf2):
    // the decoded samples are never modified, so keep them and only reset
    // playback state. Banks with a failed/empty sample are re-read in full.
    if (allowReuse && assetResident_ && !tab_.empty() && sourceName == filename_ &&
        residentEstimates_.size() == tab_.size()) {
        bool intact = true;
        for (std::size_t i = 0; i < tab_.size(); ++i) {
            if (!tab_[i] || residentEstimates_[i] == 0ULL) { intact = false; break; }
        }
        if (intact) {
            for (std::size_t i = 0; i < tab_.size(); ++i) tab_[i]->resetPlayback();
            return true;
        }
    }

    std::vector<char> ioBuffer;  // declared before `fh` so it outlives the stream
    std::ifstream fh;
    BBOpenBufferedRead(fh, ioBuffer, sourceName.c_str());

    if (!fh.good()) {
        BB_AssetEvent("FAIL", "sound-bank", sourceName.c_str(), -1,
                      BB_AssetFileSize(sourceName.c_str()), "could not open SFX bank");
        debug << "SoundBank::loadSFX() -> Impossible d'ouvrir le fichier "
              << nom_fic << "\n";
        return false;
    }

    int nb_snd;
    fh.read(reinterpret_cast<char*>(&nb_snd), sizeof(nb_snd));

    if (nb_snd < 1) {
        BB_AssetEvent("FAIL", "sound-bank", sourceName.c_str(), -1,
                      BB_AssetFileSize(sourceName.c_str()), "invalid SFX bank sample count");
        debug << "SoundBank::loadSFX() -> Fichier " << nom_fic << " corrompu\n";
        return false;
    }
    // Preserve the original bank replacement behavior: resize in place and
    // replace samples as the file is read, rather than clearing the whole bank first.
    const std::string previousName = assetResident_ ? residentFilename_ : std::string();
    const std::size_t previousCount = tab_.size();
    if (assetResident_ && !previousName.empty())
        BB_AssetEvent("UNLOAD", "sound-bank", previousName.c_str(), 0, -1,
                      "bank replaced; individual sample releases are logged below");
    assetResident_ = false;
    for (std::size_t i = static_cast<std::size_t>(nb_snd); i < previousCount; ++i) {
        if (!tab_[i]) continue;
        const unsigned long long bytes = i < residentEstimates_.size() ? residentEstimates_[i] : 0ULL;
        char oldAssetName[256];
        std::snprintf(oldAssetName, sizeof(oldAssetName), "%.180s#sample[%lu]", previousName.c_str(),
                      static_cast<unsigned long>(i));
        BB_AssetEvent("UNLOAD", "sound-sample", oldAssetName,
                      static_cast<long long>(bytes), -1,
                      "sample removed while resizing/replacing sound bank");
    }
    tab_.resize(nb_snd);
    residentEstimates_.resize(nb_snd, 0ULL);
    filename_ = sourceName;
    residentFilename_ = sourceName;
    BB_AssetEvent("LOAD", "sound-bank", filename_.c_str(), 0,
                  BB_AssetFileSize(sourceName.c_str()), "SFX bank container; samples logged individually");
    assetResident_ = true;

    for (int i = 0; i < nb_snd; i++) {
        // Nombre de buffers
        fh.read(reinterpret_cast<char*>(&n_buff), sizeof(n_buff));
        fh.read(reinterpret_cast<char*>(&taille), sizeof(taille));  // Taille

        ptr = malloc(taille);

        if (ptr == NULL) {
            debug << "SoundBank::loadSFX() -> Pas assez de mémoire\n";
            BB_AssetEvent("FAIL", "sound-sample", sourceName.c_str(), -1, taille,
                          "temporary buffer allocation failed; existing/partial bank remains resident");
            return false;
        }

        // Copie le schnuf en mémoire
        //
        fh.read(reinterpret_cast<char*>(ptr), taille);

        if (tab_[i] && i < residentEstimates_.size() && residentEstimates_[i] > 0ULL) {
            const unsigned long long oldBytes = residentEstimates_[i];
            char oldAssetName[256];
            std::snprintf(oldAssetName, sizeof(oldAssetName), "%.180s#sample[%d]", previousName.c_str(), i);
            BB_AssetEvent("UNLOAD", "sound-sample", oldAssetName,
                          static_cast<long long>(oldBytes), -1,
                          "previous sample replaced by new bank entry");
        }
        tab_[i] = std::make_unique<Sound>();
        residentEstimates_[i] = 0ULL;
        const bool loaded = tab_[i]->loadFromMem(ptr, taille);
        free(ptr);
        if (!loaded) {
            char assetName[256];
            std::snprintf(assetName, sizeof(assetName), "%.180s#sample[%d]", sourceName.c_str(), i);
            BB_AssetEvent("FAIL", "sound-sample", assetName, -1, taille,
                          "FMOD failed to decode embedded sample; original loader continues after failure");
            residentEstimates_[i] = 0ULL;
            continue;
        }
        residentEstimates_[i] = tab_[i]->residentBytes();
        char assetName[256];
        std::snprintf(assetName, sizeof(assetName), "%.180s#sample[%d]", sourceName.c_str(), i);
        BB_AssetEvent("LOAD", "sound-sample", assetName,
                      static_cast<long long>(residentEstimates_[i]), taille,
                      "resident estimate from FMOD sample length and bit-depth/channel mode");
    }

    return true;
}
