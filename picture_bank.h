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
#include <ios>
#include <string>
#include <vector>

#include "picture.h"

class PictureBank {
   private:
    struct StreamRecord {
        std::streamoff dataOffset;
        int size;
        int xspot;
        int yspot;
    };

    std::vector<std::unique_ptr<Picture>> tab_;
    std::vector<StreamRecord> streamRecords_;
    std::string filename_;
    int flag_fic;
    bool trans_fic;
    bool streaming_;

    bool ensureImageLoaded(int n);

   public:
    Picture* operator[](int n) const {
        if (n < 0 || static_cast<std::size_t>(n) >= tab_.size()) return nullptr;
        if (streaming_ && !const_cast<PictureBank*>(this)->ensureImageLoaded(n))
            return nullptr;
        return tab_[static_cast<std::size_t>(n)].get();
    }
    inline size_t getSize() const { return tab_.size(); };

    PictureBank();
    bool loadGFX(const char* file, int flag = DDSURF_BEST, bool trans = true);
    // Keep only image metadata in RAM; decode a single image when first used.
    // Intended for the level background bank, whose images are consumed in order.
    bool loadGFXStreaming(const char* file, int flag = DDSURF_BEST, bool trans = true);
    // Release a streamed image after its full 640-pixel background tile is consumed.
    bool unloadImage(int index);
    bool restoreAll();
    // Release all decoded surfaces so PSP-1000 heap memory can be reused.
    std::size_t clear();
};
