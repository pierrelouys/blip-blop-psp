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
#include "ben_debug.h"
#include "dd_gfx.h"
#include "lgx_packer.h"

PictureBank::PictureBank() : flag_fic(0) {}

static void GfxDiag(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[BB-DIAG] gfx: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    fflush(stderr);
    va_end(ap);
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
    const bool legacy16 = (h->version == 0 || h->version == 1) && h->depth == 16;
    const bool indexed8 = (h->version == 2) && h->depth == 8;
    if ((!legacy16 && !indexed8) || h->xsize == 0 || h->ysize == 0) {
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
    if (h->version == 2) {
        const size_t payloadOffset = sizeof(LGX_HEADER);
        if (size < payloadOffset + sizeof(Uint16)) {
            GfxDiag("LGX v2 indexed palette header truncated");
            return false;
        }
        const unsigned char* bytes = static_cast<const unsigned char*>(blob);
        const unsigned int paletteCount = (unsigned int)bytes[payloadOffset] |
                                          ((unsigned int)bytes[payloadOffset + 1] << 8);
        if (paletteCount == 0 || paletteCount > 256) {
            GfxDiag("LGX v2 invalid palette count=%u", paletteCount);
            return false;
        }
        const size_t paletteBytes = sizeof(Uint16) + (size_t)paletteCount * sizeof(Uint16);
        if (size < payloadOffset + paletteBytes ||
            pixels > size - payloadOffset - paletteBytes) {
            GfxDiag("LGX v2 indexed payload truncated width=%u height=%u palette=%u size=%lu",
                    (unsigned int)h->xsize, (unsigned int)h->ysize, paletteCount, (unsigned long)size);
            return false;
        }
        const unsigned char* indices = bytes + payloadOffset + paletteBytes;
        for (size_t i = 0; i < (size_t)pixels; ++i) {
            if (indices[i] >= paletteCount) {
                GfxDiag("LGX v2 pixel index out of range at=%lu value=%u palette=%u",
                        (unsigned long)i, (unsigned int)indices[i], paletteCount);
                return false;
            }
        }
        *decodedBytes = (unsigned long long)pixels;
        return true;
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
    tab_.resize((size_t)nb_pic);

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

        tab_[i] = std::make_unique<Picture>();
        tab_[i]->SetSpot(xspot, yspot);
        tab_[i]->SetSurface(surf);

        if (trans) {
            GfxDiag("image[%d] color key begin", i);
            if (version == 2) {
                // Indexed LGX v2 reserves palette entry 0 for transparency.
                // Use the exact index, not SDL_MapRGB's nearest-color lookup.
                SDL_SetColorKey(surf->Get(), SDL_TRUE, 0);
            } else if (version == 1) {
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

        free(ptr);

        if (surf == NULL) {
            debug << "PictureBank::restoreAll() - surface à NULL\n";
            return false;
        }

        tab_[i]->SetSpot(xspot, yspot);
        tab_[i]->SetSurface(surf);

        if (trans_fic) {
            if (version == 2)
                SDL_SetColorKey(surf->Get(), SDL_TRUE, 0);
            else if (version == 1)
                tab_[i]->SetColorKey(RGB(250, 206, 152));
            else
                tab_[i]->SetColorKey(RGB(250, 214, 152));
        }
    }

    return true;
}
