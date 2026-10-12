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
    struct LazyImageRecord {
        int xspot = 0;
        int yspot = 0;
        int size = 0;
        std::streamoff payloadOffset = 0;
    };

    // operator[] has historically been const, so its on-demand cache is mutable.
    mutable std::vector<std::unique_ptr<Picture>> tab_;
    std::string filename_;
    std::string assetPath_; // actual source path, may be data_psp/ while restore path remains original
    std::vector<LazyImageRecord> lazyRecords_;
    bool lazyEnabled_ = false;
    mutable int lazyLoadedIndex_ = -1;
    mutable std::vector<unsigned char> lazyFailed_;
    int flag_fic;
    bool trans_fic;

    Picture* getPicture(int n) const;
    bool loadLazyPicture(int n) const;
    void releaseLazyPicture() const;

   public:
    inline Picture* operator[](int n) const { return getPicture(n); };
    inline size_t getSize() const { return tab_.size(); };

    PictureBank();
    ~PictureBank();
    // Prefer compact indexed data_psp banks when available; hot sprite banks
    // can pass preferIndexed=false to keep per-frame blits on native LGX surfaces.
    bool loadGFX(const char* file, int flag = DDSURF_BEST, bool trans = true,
                 bool preferIndexed = true);
    // Index a graphics bank without decoding every image. At most one image
    // remains decoded; intended for background banks consumed sequentially by
    // the scrolling renderer.
    bool loadGFXLazy(const char* file, int flag = DDSURF_BEST, bool trans = true);
    bool restoreAll();
    // Release all decoded surfaces so PSP-1000 heap memory can be reused.
    std::size_t clear();
};
