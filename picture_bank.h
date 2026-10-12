/******************************************************************
 *
 *
 *              ------------------
 *                PictureBank.h
 *              ------------------
 *
 *              Classe PictureBank
 *
 *              Représente un tableau/une banque d'images.
 *
 *
 *              Prosper / LOADED -   V 0.2 - 13 Juillet 2000
 *
 *
 *
 ******************************************************************/

#pragma once

#include <memory>
#include <cstddef>
#include <string>
#include <vector>

#include "picture.h"

class PictureBank {
   private:
    std::vector<std::unique_ptr<Picture>> tab_;
    std::string filename_;
    std::string assetPath_; // actual source path, resolved runtime path; logical request remains original
    int flag_fic;
    bool trans_fic;

   public:
    inline Picture* operator[](int n) const { return tab_[n].get(); };
    inline size_t getSize() const { return tab_.size(); };

    PictureBank();
    ~PictureBank();
    bool loadGFX(const char* file, int flag = DDSURF_BEST, bool trans = true);
    bool restoreAll();
    // Release all decoded surfaces so PSP-1000 heap memory can be reused.
    std::size_t clear();
};
