#include "bb_diag.h"
/******************************************************************
 *
 *
 *		------------------
 *		  PictureBank.cpp
 *		------------------
 *
 *		Classe PictureBank
 *
 *		Représente un tableau/une banque d'images.
 *
 *
 *		Prosper / LOADED -   V 0.2 - 13 Juillet 2000
 *
 *
 *
 ******************************************************************/

#include "picture_bank.h"

#include <fstream>

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <limits>
#include <cstdlib>
#include <cstdarg>
#include <vector>
#include <string>
#include "ben_debug.h"
#include "dd_gfx.h"
#include "lgx_packer.h"

PictureBank::PictureBank() : flag_fic(0), trans_fic(true) {}

static void GfxDiag(const char* fmt, ...) {
    char message[1200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(message, sizeof(message), fmt, ap);
    va_end(ap);
    BB_DiagPrintf("[BB-DIAG] gfx: %s", message);
}

std::size_t PictureBank::clear() {
    const std::size_t oldCount = tab_.size();
    // Picture::~Picture() releases each SDL surface as the unique_ptr is
    // destroyed. Swapping with an empty vector also releases the pointer array.
    tab_.clear();
    std::vector<std::unique_ptr<Picture> > empty;
    tab_.swap(empty);
    filename_.clear();
    flag_fic = 0;
    trans_fic = true;
    if (oldCount != 0) {
        GfxDiag("bank clear released images=%lu\n",
                static_cast<unsigned long>(oldCount));
    }
    return oldCount;
}

struct GfxScaleInfo {
    int width;
    int height;
    int xspot;
    int yspot;
};

// Optional sidecar written by scale_blipblop_assets.py. It avoids guessing
// original dimensions after rounding tiny sprites down to very few pixels.
static bool ReadGfxScaleInfo(const char* gfxPath, int expectedCount,
                             std::vector<GfxScaleInfo>& records) {
    if (!gfxPath || expectedCount < 0) return false;
    std::string sidecarPath(gfxPath);
    sidecarPath += ".bbscale";
    std::ifstream meta(sidecarPath.c_str(), std::ios::binary);
    if (!meta.good()) return false;

    char magic[4] = {0, 0, 0, 0};
    int count = -1;
    meta.read(magic, sizeof(magic));
    meta.read(reinterpret_cast<char*>(&count), sizeof(count));
    if (!meta || memcmp(magic, "BGS1", 4) != 0 || count != expectedCount)
        return false;

    std::vector<GfxScaleInfo> loaded(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        meta.read(reinterpret_cast<char*>(&loaded[i].width), sizeof(int));
        meta.read(reinterpret_cast<char*>(&loaded[i].height), sizeof(int));
        meta.read(reinterpret_cast<char*>(&loaded[i].xspot), sizeof(int));
        meta.read(reinterpret_cast<char*>(&loaded[i].yspot), sizeof(int));
        if (!meta || loaded[i].width <= 0 || loaded[i].height <= 0) return false;
    }
    records.swap(loaded);
    return true;
}

static bool ValidateLGXBlob(const void* blob, size_t size,
                            unsigned long long* decodedBytes) {
    if (!blob || size < sizeof(LGX_HEADER)) {
        GfxDiag("LGX invalid: header too short size=%lu", (unsigned long)size);
        return false;
    }

    const LGX_HEADER* h = static_cast<const LGX_HEADER*>(blob);
    if (h->id[0] != 'L' || h->id[1] != 'G' || h->id[2] != 'X') {
        GfxDiag("LGX invalid magic %.3s size=%lu", h->id, (unsigned long)size);
        return false;
    }
    if ((h->version != 0 && h->version != 1) || h->depth != 16 ||
        h->xsize == 0 || h->ysize == 0) {
        GfxDiag("LGX invalid header version=%u width=%u height=%u depth=%u",
                (unsigned int)(unsigned char)h->version,
                (unsigned int)h->xsize, (unsigned int)h->ysize,
                (unsigned int)h->depth);
        return false;
    }

    const uint64_t pixels = (uint64_t)h->xsize * (uint64_t)h->ysize;
    if (pixels > (uint64_t)(std::numeric_limits<size_t>::max() / 4)) {
        GfxDiag("LGX dimensions overflow width=%u height=%u",
                (unsigned int)h->xsize, (unsigned int)h->ysize);
        return false;
    }
#if defined(__PSP__)
    *decodedBytes = (unsigned long long)pixels * 2ULL;
#else
    *decodedBytes = (unsigned long long)pixels * 4ULL;
#endif
    const size_t payloadBytes = size - sizeof(LGX_HEADER);

    if (h->version == 0) {
        if (pixels > payloadBytes / sizeof(unsigned short)) {
            GfxDiag("LGX v0 truncated width=%u height=%u pixels=%llu payload=%lu",
                    (unsigned int)h->xsize, (unsigned int)h->ysize,
                    (unsigned long long)pixels, (unsigned long)payloadBytes);
            return false;
        }
        return true;
    }

    // Preflight the v1 RLE stream: check every token before the legacy decoder
    // reads it, and ensure runs cannot write beyond width*height.
    const unsigned short* words = reinterpret_cast<const unsigned short*>(
        static_cast<const unsigned char*>(blob) + sizeof(LGX_HEADER));
    const size_t wordCount = payloadBytes / sizeof(unsigned short);
    size_t cursor = 0;
    uint64_t produced = 0;
    while (produced < pixels) {
        if (cursor >= wordCount) {
            GfxDiag("LGX v1 truncated RLE produced=%llu/%llu words=%lu",
                    (unsigned long long)produced, (unsigned long long)pixels,
                    (unsigned long)wordCount);
            return false;
        }
        const unsigned short token = words[cursor++];
        if (token & 0x8000) {
            if (cursor >= wordCount) {
                GfxDiag("LGX v1 truncated run colour at word=%lu", (unsigned long)(cursor - 1));
                return false;
            }
            const unsigned short colour = words[cursor++];
            const uint64_t run = token & 0x7fff;
            if (run == 0 || colour >= 0x8000 || run > pixels - produced) {
                GfxDiag("LGX v1 invalid run token=0x%04x colour=0x%04x run=%llu remaining=%llu",
                        (unsigned int)token, (unsigned int)colour,
                        (unsigned long long)run,
                        (unsigned long long)(pixels - produced));
                return false;
            }
            produced += run;
        } else {
            ++produced;
        }
    }
    return true;
}

bool PictureBank::loadGFX(const char* file, int flag, bool trans) {
    SDL::Surface* surf;
    int xspot;
    int yspot;
    int version;

    GfxDiag("load begin path='%s'", file ? file : "(null)");
    std::ifstream fic(file, std::ios::binary);
    if (!fic.good()) {
        GfxDiag("open failed path='%s'", file ? file : "(null)");
        debug << "PictureBank::loadGFX() - Impossible de charger le fichier "
              << file << "\n";
        return false;
    }

    fic.seekg(0, std::ios::end);
    const std::streamoff fileSize = fic.tellg();
    fic.seekg(0, std::ios::beg);
    if (fileSize < (std::streamoff)sizeof(int)) {
        GfxDiag("invalid file size=%lld", (long long)fileSize);
        return false;
    }

    int nb_pic = -1;
    fic.read(reinterpret_cast<char*>(&nb_pic), sizeof(nb_pic));
    if (!fic || nb_pic < 0 || nb_pic > 4096 ||
        (uint64_t)nb_pic > (uint64_t)(fileSize - (std::streamoff)sizeof(int)) /
                              (sizeof(int) * 3)) {
        GfxDiag("invalid image count=%d fileSize=%lld streamOk=%d", nb_pic,
                (long long)fileSize, fic.good() ? 1 : 0);
        return false;
    }
    GfxDiag("header fileSize=%lld imageCount=%d", (long long)fileSize, nb_pic);
    // loadGFX replaces this bank; discard any previous bank before allocating
    // the new one instead of temporarily keeping both on the PSP heap.
    clear();
    tab_.resize((size_t)nb_pic);
    std::vector<GfxScaleInfo> scaleInfo;
    const bool hasScaleInfo = ReadGfxScaleInfo(file, nb_pic, scaleInfo);
    GfxDiag("scale metadata %s path='%s' images=%d\n",
            hasScaleInfo ? "loaded" : "not found/invalid", file, nb_pic);

    unsigned long long decodedBytesTotal = 0;
    for (int i = 0; i < nb_pic; i++) {
        const std::streamoff recordOffset = fic.tellg();
        int size = -1;
        // Hot-spot coordinates and packed image size.
        fic.read(reinterpret_cast<char*>(&xspot), sizeof(xspot));
        fic.read(reinterpret_cast<char*>(&yspot), sizeof(yspot));
        fic.read(reinterpret_cast<char*>(&size), sizeof(size));
        if (!fic || size < (int)sizeof(LGX_HEADER)) {
            GfxDiag("image[%d] bad record offset=%lld size=%d streamOk=%d", i,
                    (long long)recordOffset, size, fic.good() ? 1 : 0);
            return false;
        }

        const std::streamoff dataOffset = fic.tellg();
        if (dataOffset < 0 || dataOffset > fileSize ||
            (std::streamoff)size > fileSize - dataOffset) {
            GfxDiag("image[%d] payload outside file record=%lld data=%lld size=%d fileSize=%lld",
                    i, (long long)recordOffset, (long long)dataOffset, size,
                    (long long)fileSize);
            return false;
        }

        void* ptr = malloc((size_t)size);
        if (!ptr) {
            GfxDiag("image[%d] allocation failed size=%d decodedSoFar=%llu",
                    i, size, decodedBytesTotal);
            return false;
        }
        fic.read(static_cast<char*>(ptr), size);
        if (!fic || fic.gcount() != (std::streamsize)size) {
            GfxDiag("image[%d] short read wanted=%d got=%lld", i, size,
                    (long long)fic.gcount());
            free(ptr);
            return false;
        }

        unsigned long long imageDecodedBytes = 0;
        const LGX_HEADER* h = static_cast<const LGX_HEADER*>(ptr);
        GfxDiag("image[%d] record=%lld payload=%lld size=%d spot=(%d,%d) header='%.3s' ver=%u dims=%ux%u depth=%u",
                i, (long long)recordOffset, (long long)dataOffset, size,
                xspot, yspot, h->id,
                (unsigned int)(unsigned char)h->version,
                (unsigned int)h->xsize, (unsigned int)h->ysize,
                (unsigned int)h->depth);
        if (!ValidateLGXBlob(ptr, (size_t)size, &imageDecodedBytes)) {
            GfxDiag("image[%d] rejected before decode", i);
            free(ptr);
            return false;
        }
        GfxDiag("image[%d] decode begin estimatedSurfaceBytes=%llu bankBytesBefore=%llu",
                i, imageDecodedBytes, decodedBytesTotal);
        surf = LGXpaker.loadLGX(ptr, flag, &version);
        free(ptr);

        GfxDiag("image[%d] decode end surface=%p version=%d", i,
                (void*)surf, surf ? version : -1);
        if (surf == NULL) {
            GfxDiag("image[%d] decoder returned null; releasing partial bank", i);
            debug << "PictureBank::loadGFX() - surface à NULL\n";
            tab_.clear();
            return false;
        }

        surf->MarkPrescaledAsset();
        if (hasScaleInfo)
            surf->SetLogicalSize(scaleInfo[(size_t)i].width, scaleInfo[(size_t)i].height);
        const int logicalXSpot = hasScaleInfo ? scaleInfo[(size_t)i].xspot
                                             : surf->AssetCoordinateToLogical(xspot);
        const int logicalYSpot = hasScaleInfo ? scaleInfo[(size_t)i].yspot
                                             : surf->AssetCoordinateToLogical(yspot);
        tab_[i] = std::make_unique<Picture>();
        tab_[i]->SetSurface(surf);
        // Restore original coordinates while retaining the small decoded art.
        tab_[i]->SetSpot(logicalXSpot, logicalYSpot);
        GfxDiag("image[%d] presentation actual=%dx%d logical=%dx%d hotspot=(%d,%d)\n",
                i, surf->Get()->w, surf->Get()->h, surf->LogicalWidth(),
                surf->LogicalHeight(), logicalXSpot, logicalYSpot);

        if (trans) {
            GfxDiag("image[%d] color key begin", i);
            if (version == 1) {
                tab_[i]->SetColorKey(RGB(246, 205, 148));
            } else {
                tab_[i]->SetColorKey(RGB(246, 210, 148));
            }
            GfxDiag("image[%d] color key end", i);
        }
        decodedBytesTotal += imageDecodedBytes;
        GfxDiag("image[%d] complete totalDecodedSurfaceBytes=%llu", i,
                decodedBytesTotal);
    }

    filename_ = file;
    flag_fic = flag;
    trans_fic = trans;
    GfxDiag("load complete path='%s' images=%d estimatedDecodedBytes=%llu",
            file, nb_pic, decodedBytesTotal);
    return true;
}

bool PictureBank::restoreAll() {
    if (filename_.empty()) {
        return true;
    }
    SDL::Surface* surf;
    int xspot;
    int yspot;
    int taille;
    int version;
    void* ptr;

    std::ifstream fic(filename_.c_str(), std::ios::binary);
    if (!fic.good()) {
        debug << "PictureBank::restoreAll() - Impossible de charger le "
                 "fichier "
              << filename_ << "\n";
        return false;
    }

    int nb_pic;
    fic.read(reinterpret_cast<char*>(&nb_pic), sizeof(nb_pic));
    std::vector<GfxScaleInfo> scaleInfo;
    const bool hasScaleInfo = ReadGfxScaleInfo(filename_.c_str(), nb_pic, scaleInfo);

    for (int i = 0; i < nb_pic; i++) {
        // Libère l'ancienne surface
        //
        surf = tab_[i]->Surf();
        surf->Release();

        fic.read(reinterpret_cast<char*>(&xspot),
                 sizeof(xspot));  // Coordonnées du point chaud
        fic.read(reinterpret_cast<char*>(&yspot), sizeof(yspot));

        fic.read(reinterpret_cast<char*>(&taille), sizeof(taille));

        ptr = malloc(taille);

        if (ptr == NULL) {
            debug << "PictureBank::restoreAll() - Impossible d'allouer "
                  << taille << " octets \n";
            return false;
        }

        fic.read(reinterpret_cast<char*>(ptr), taille);
        surf = LGXpaker.loadLGX(ptr, flag_fic, &version);
        if (surf) {
            surf->MarkPrescaledAsset();
            if (hasScaleInfo && (size_t)i < scaleInfo.size())
                surf->SetLogicalSize(scaleInfo[(size_t)i].width, scaleInfo[(size_t)i].height);
        }

        free(ptr);

        if (surf == NULL) {
            debug << "PictureBank::restoreAll() - surface à NULL\n";
            return false;
        }

        tab_[i]->SetSurface(surf);
        if (hasScaleInfo && (size_t)i < scaleInfo.size()) {
            tab_[i]->SetSpot(scaleInfo[(size_t)i].xspot, scaleInfo[(size_t)i].yspot);
        } else {
            tab_[i]->SetSpot(surf->AssetCoordinateToLogical(xspot),
                             surf->AssetCoordinateToLogical(yspot));
        }

        if (trans_fic) {
            // Match loadGFX() so restored surfaces retain the same transparency key.
            if (version == 1)
                tab_[i]->SetColorKey(RGB(246, 205, 148));
            else
                tab_[i]->SetColorKey(RGB(246, 210, 148));
        }
    }

    return true;
}
