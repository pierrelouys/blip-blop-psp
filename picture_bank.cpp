#include "bb_diag.h"
#include "psp_asset_paths.h"
#include "psp_image_format.h"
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
#include <cstdio>
#include <string.h>
#include <stdint.h>
#include <limits>
#include <cstdlib>
#include <string>
#include <cstdarg>
#include "ben_debug.h"
#include "dd_gfx.h"
#include "lgx_packer.h"
#include "bb_fileio.h"

PictureBank::PictureBank() : flag_fic(0), trans_fic(true) {}

PictureBank::~PictureBank() { clear(); }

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
    unsigned long long oldPixelBytes = 0;
    for (std::size_t i = 0; i < tab_.size(); ++i) {
        if (!tab_[i] || !tab_[i]->Surf() || !tab_[i]->Surf()->Get()) continue;
        const SDL_Surface* surface = tab_[i]->Surf()->Get();
        unsigned long long bytes = 0;
        if (surface->pitch > 0 && surface->h > 0) {
            bytes = static_cast<unsigned long long>(surface->pitch) *
                    static_cast<unsigned long long>(surface->h);
            oldPixelBytes += bytes;
        }
        char assetName[256];
        const std::string& loggedPath = assetPath_.empty() ? filename_ : assetPath_;
        std::snprintf(assetName, sizeof(assetName), "%.190s#image[%lu]", loggedPath.c_str(),
                      static_cast<unsigned long>(i));
        BB_AssetEvent("UNLOAD", "graphics-image", assetName,
                      static_cast<long long>(bytes), -1,
                      "decoded surface pixel buffer released; SDL metadata excluded");
    }
    // Picture::~Picture() releases each SDL surface as the unique_ptr is
    // destroyed. Swapping with an empty vector also releases the pointer array.
    tab_.clear();
    std::vector<std::unique_ptr<Picture> > empty;
    tab_.swap(empty);
    const std::string& loggedBankPath = assetPath_.empty() ? filename_ : assetPath_;
    if (!loggedBankPath.empty())
        BB_AssetEvent("UNLOAD", "graphics-bank", loggedBankPath.c_str(), 0, -1,
                      "bank container released; image bytes are logged individually");
    filename_.clear();
    assetPath_.clear();
    flag_fic = 0;
    trans_fic = true;
    if (oldCount != 0) {
        GfxDiag("bank clear released images=%lu decoded_pixel_bytes=%llu (%llu KiB)\n",
                static_cast<unsigned long>(oldCount), oldPixelBytes,
                oldPixelBytes / 1024ULL);
        BB_DiagMemorySnapshot("picture bank cleared");
    }
    return oldCount;
}

static bool ValidateP8IBlob(const void* blob, size_t size,
                            unsigned long long* decodedBytes) {
    if (!blob || size < sizeof(LGX_HEADER) + 768U) return false;
    const LGX_HEADER* h = static_cast<const LGX_HEADER*>(blob);
    if (h->id[0] != 'P' || h->id[1] != '8' || h->id[2] != 'I' ||
        (h->version != 0 && h->version != 1 && h->version != 2) || h->depth != 8 ||
        h->xsize == 0 || h->ysize == 0) return false;
    const uint64_t pixels = (uint64_t)h->xsize * (uint64_t)h->ysize;
    if (pixels > 16ULL * 1024ULL * 1024ULL) return false;
    const size_t extensionBytes = h->version == 2 ? 5U : 0U;
    if (h->version == 2) {
        int logicalWidth = 0, logicalHeight = 0, sourceVersion = 0;
        if (!PSPReadP8ILogicalSize(blob, size, &logicalWidth, &logicalHeight, &sourceVersion) ||
            size < sizeof(LGX_HEADER) + extensionBytes + 768U) return false;
    }
    const size_t paletteOffset = sizeof(LGX_HEADER) + extensionBytes;
    const unsigned char* encoded = static_cast<const unsigned char*>(blob) + paletteOffset + 768U;
    const size_t encodedSize = size - paletteOffset - 768U;
    size_t cursor = 0;
    uint64_t produced = 0;
    while (produced < pixels) {
        if (cursor >= encodedSize) return false;
        const unsigned char token = encoded[cursor++];
        const size_t count = (token & 0x80) ? (size_t)(token & 0x7f) + 1U
                                             : (size_t)token + 1U;
        if (count > pixels - produced) return false;
        if (token & 0x80) {
            if (cursor >= encodedSize) return false;
            ++cursor;
        } else {
            if (count > encodedSize - cursor) return false;
            cursor += count;
        }
        produced += count;
    }
    if (cursor != encodedSize) return false;
    *decodedBytes = pixels;
    return true;
}

static bool ValidateLGXBlob(const void* blob, size_t size,
                            unsigned long long* decodedBytes) {
    if (!blob || size < sizeof(LGX_HEADER)) {
        GfxDiag("LGX invalid: header too short size=%lu", (unsigned long)size);
        return false;
    }

    const LGX_HEADER* h = static_cast<const LGX_HEADER*>(blob);
    if (h->id[0] == 'P' && h->id[1] == '8' && h->id[2] == 'I')
        return ValidateP8IBlob(blob, size, decodedBytes);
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

    char memoryContext[160];
    std::snprintf(memoryContext, sizeof(memoryContext), "graphics load begin %.100s",
                  file ? file : "(null)");
    BB_DiagMemorySnapshot(memoryContext);
    std::string resolvedPath = PSPResolveAssetPath(file);
    // Same bank, same decode flags: the surfaces are never written to after
    // load (draws only read them), so consecutive levels that name the same
    // art bank (e.g. snufenn.gfx for snuf1 -> snuf2) keep what is resident.
    if (!tab_.empty() && !filename_.empty() && filename_ == resolvedPath &&
        flag_fic == flag && trans_fic == trans) {
        GfxDiag("load reuse path='%s' images=%lu (already resident)",
                file ? file : "(null)", static_cast<unsigned long>(tab_.size()));
        return true;
    }
// PSP art banks must come from the converted data directory.
    GfxDiag("load begin path='%s' resolved='%s'", file ? file : "(null)", resolvedPath.c_str());
    std::vector<char> ioBuffer;  // declared before `fic` so it outlives the stream
    std::ifstream fic;
    BBOpenBufferedRead(fic, ioBuffer, resolvedPath.c_str());
    if (!fic.good()) {
        BB_AssetEvent("FAIL", "graphics-bank", resolvedPath.c_str(), -1,
                      BB_AssetFileSize(resolvedPath.c_str()), "could not open graphics bank");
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
    assetPath_ = resolvedPath;
    BB_AssetEvent("LOAD", "graphics-bank", assetPath_.c_str(), 0,
                  BB_AssetFileSize(resolvedPath.c_str()),
                  resolvedPath != (file ? file : "") ? "using converted data asset" : "original graphics bank");
    tab_.resize((size_t)nb_pic);

    unsigned long long decodedBytesTotal = 0;
    // Track the file position arithmetically; tellg() is an lseek syscall.
    std::streamoff streamPos = (std::streamoff)sizeof(int);
    for (int i = 0; i < nb_pic; i++) {
        const std::streamoff recordOffset = streamPos;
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

        const std::streamoff dataOffset = recordOffset + 3 * (std::streamoff)sizeof(int);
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
        streamPos = dataOffset + size;

        unsigned long long imageDecodedBytes = 0;
        int logicalWidth = 0, logicalHeight = 0;
        const LGX_HEADER* h = static_cast<const LGX_HEADER*>(ptr);
        const bool isP8IAsset = h->id[0] == 'P' && h->id[1] == '8' && h->id[2] == 'I';
        const unsigned char sourceHeaderVersion = (unsigned char)h->version;
        const bool hasLogicalSize = PSPReadP8ILogicalSize(ptr, (size_t)size,
                                                          &logicalWidth, &logicalHeight);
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
        if (isP8IAsset)
            surf = LGXpaker.loadP8I(ptr, (size_t)size, flag, &version);
        else
            surf = LGXpaker.loadLGX(ptr, flag, &version);
        free(ptr);

        GfxDiag("image[%d] decode end surface=%p version=%d headerVersion=%u", i,
                (void*)surf, surf ? version : -1, (unsigned int)sourceHeaderVersion);
        if (surf != NULL && surf->Get() != NULL &&
            surf->Get()->pitch > 0 && surf->Get()->h > 0) {
            imageDecodedBytes = static_cast<unsigned long long>(surf->Get()->pitch) *
                                static_cast<unsigned long long>(surf->Get()->h);
        }
        if (surf == NULL) {
            char failedAssetName[256];
            std::snprintf(failedAssetName, sizeof(failedAssetName), "%.180s#image[%d]", assetPath_.c_str(), i);
            BB_AssetEvent("FAIL", "graphics-image", failedAssetName, -1, (long long)size,
                          "decode/surface allocation failed; estimated decoded bytes logged in BlipBlop.log");
            GfxDiag("image[%d] decoder returned null; releasing partial bank", i);
            debug << "PictureBank::loadGFX() - surface à NULL\n";
            // Keep the original failure cleanup semantics (clear vector contents
            // without swapping away its capacity), while logging every partial surface.
            for (std::size_t j = 0; j < tab_.size(); ++j) {
                if (!tab_[j] || !tab_[j]->Surf() || !tab_[j]->Surf()->Get()) continue;
                SDL_Surface* partial = tab_[j]->Surf()->Get();
                const long long bytes = partial->pitch > 0 && partial->h > 0
                    ? static_cast<long long>(partial->pitch) * partial->h : 0;
                char partialName[256];
                std::snprintf(partialName, sizeof(partialName), "%.180s#image[%lu]", assetPath_.c_str(),
                              static_cast<unsigned long>(j));
                BB_AssetEvent("UNLOAD", "graphics-image", partialName, bytes, -1,
                              "partial bank released after decode failure");
            }
            BB_AssetEvent("UNLOAD", "graphics-bank", assetPath_.c_str(), 0, -1,
                          "partial bank released after decode failure");
            tab_.clear();
            assetPath_.clear();
            return false;
        }

        tab_[i] = std::make_unique<Picture>();
        tab_[i]->SetSpot(xspot, yspot);
        tab_[i]->SetSurface(surf);
        if (hasLogicalSize) tab_[i]->SetLogicalSize(logicalWidth, logicalHeight);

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
        char assetName[256];
        std::snprintf(assetName, sizeof(assetName), "%.180s#image[%d]", assetPath_.c_str(), i);
        BB_AssetEvent("LOAD", "graphics-image", assetName,
                      static_cast<long long>(imageDecodedBytes), (long long)size,
                      isP8IAsset
                          ? "indexed 8-bit surface; pitch*height, palette and SDL metadata excluded"
                          : "decoded surface; pitch*height, SDL metadata excluded");
        GfxDiag("image[%d] complete actualSurfaceBytes=%llu totalDecodedSurfaceBytes=%llu",
                i, imageDecodedBytes, decodedBytesTotal);
        std::snprintf(memoryContext, sizeof(memoryContext), "graphics image %d %.80s",
                      i, file ? file : "(null)");
        BB_DiagMemorySnapshot(memoryContext);
    }

    filename_ = resolvedPath;
    flag_fic = flag;
    trans_fic = trans;
    GfxDiag("load complete path='%s' images=%d actualDecodedPixelBytes=%llu (%llu KiB)",
            file, nb_pic, decodedBytesTotal, decodedBytesTotal / 1024ULL);
    std::snprintf(memoryContext, sizeof(memoryContext), "picture bank loaded %.100s",
                  file ? file : "(null)");
    BB_DiagMemorySnapshot(memoryContext);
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
        int logicalWidth = 0, logicalHeight = 0;
        const bool hasLogicalSize = PSPReadP8ILogicalSize(ptr, (size_t)taille,
                                                          &logicalWidth, &logicalHeight);
        const unsigned char* rawBytes = static_cast<const unsigned char*>(ptr);
        const bool isP8I = taille >= 3 && rawBytes[0] == 'P' && rawBytes[1] == '8' && rawBytes[2] == 'I';
        surf = isP8I ? LGXpaker.loadP8I(ptr, (size_t)taille, flag_fic, &version)
                     : LGXpaker.loadLGX(ptr, flag_fic, &version);

        free(ptr);

        if (surf == NULL) {
            debug << "PictureBank::restoreAll() - surface à NULL\n";
            return false;
        }

        tab_[i]->SetSpot(xspot, yspot);
        tab_[i]->SetSurface(surf);
        if (hasLogicalSize) tab_[i]->SetLogicalSize(logicalWidth, logicalHeight);

        if (trans_fic) {
            if (version == 1)
                tab_[i]->SetColorKey(RGB(246, 205, 148));
            else
                tab_[i]->SetColorKey(RGB(246, 210, 148));
        }
    }

    return true;
}
