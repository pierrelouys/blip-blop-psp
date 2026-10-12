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

static bool ValidateLGXBlob(const void* blob, size_t size,
                            unsigned long long* decodedBytes);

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
    lazyRecords_.clear();
    lazyEnabled_ = false;
    lazyLoadedIndex_ = -1;
    lazyFailed_.clear();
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

Picture* PictureBank::getPicture(int n) const {
    if (n < 0 || static_cast<std::size_t>(n) >= tab_.size()) return nullptr;
    if (!lazyEnabled_) return tab_[static_cast<std::size_t>(n)].get();
    if (!loadLazyPicture(n)) return nullptr;
    return tab_[static_cast<std::size_t>(n)].get();
}

void PictureBank::releaseLazyPicture() const {
    if (lazyLoadedIndex_ < 0 ||
        static_cast<std::size_t>(lazyLoadedIndex_) >= tab_.size()) {
        lazyLoadedIndex_ = -1;
        return;
    }

    const std::size_t index = static_cast<std::size_t>(lazyLoadedIndex_);
    if (tab_[index] && tab_[index]->Surf() && tab_[index]->Surf()->Get()) {
        const SDL_Surface* surface = tab_[index]->Surf()->Get();
        const long long bytes = surface->pitch > 0 && surface->h > 0
            ? static_cast<long long>(surface->pitch) * surface->h : 0;
        char assetName[256];
        std::snprintf(assetName, sizeof(assetName), "%.190s#image[%lu]",
                      assetPath_.c_str(), static_cast<unsigned long>(index));
        BB_AssetEvent("UNLOAD", "graphics-image", assetName, bytes, -1,
                      "lazy background cache replaced; decoded surface released before next decode");
    }
    tab_[index].reset();
    lazyLoadedIndex_ = -1;
}

bool PictureBank::loadLazyPicture(int n) const {
    if (!lazyEnabled_ || n < 0 ||
        static_cast<std::size_t>(n) >= lazyRecords_.size() ||
        static_cast<std::size_t>(n) >= tab_.size()) {
        return false;
    }
    if (lazyLoadedIndex_ == n && tab_[static_cast<std::size_t>(n)]) return true;
    const std::size_t imageIndex = static_cast<std::size_t>(n);
    if (imageIndex >= lazyFailed_.size() || lazyFailed_[imageIndex]) return false;
    const auto failLoad = [this, imageIndex]() {
        lazyFailed_[imageIndex] = 1;
        return false;
    };

    // Drop the previous full-screen source *before* allocating the replacement.
    // This keeps the background bank's decoded-surface peak at one image.
    releaseLazyPicture();

    const LazyImageRecord& record = lazyRecords_[static_cast<std::size_t>(n)];
    std::ifstream fic(assetPath_.c_str(), std::ios::binary);
    if (!fic.good()) {
        GfxDiag("lazy image[%d] open failed path='%s'", n, assetPath_.c_str());
        return failLoad();
    }
    fic.seekg(record.payloadOffset, std::ios::beg);
    if (!fic.good()) {
        GfxDiag("lazy image[%d] seek failed offset=%lld path='%s'", n,
                static_cast<long long>(record.payloadOffset), assetPath_.c_str());
        return failLoad();
    }

    void* ptr = std::malloc(static_cast<std::size_t>(record.size));
    if (!ptr) {
        GfxDiag("lazy image[%d] payload allocation failed size=%d", n, record.size);
        return failLoad();
    }
    fic.read(static_cast<char*>(ptr), record.size);
    if (!fic || fic.gcount() != static_cast<std::streamsize>(record.size)) {
        GfxDiag("lazy image[%d] short read wanted=%d got=%lld", n, record.size,
                static_cast<long long>(fic.gcount()));
        std::free(ptr);
        return failLoad();
    }

    unsigned long long decodedBytes = 0;
    const LGX_HEADER* h = static_cast<const LGX_HEADER*>(ptr);
    if (!ValidateLGXBlob(ptr, static_cast<std::size_t>(record.size), &decodedBytes)) {
        GfxDiag("lazy image[%d] failed packed-image validation path='%s'", n,
                assetPath_.c_str());
        std::free(ptr);
        return failLoad();
    }

    int version = 0;
    SDL::Surface* surf = (h->id[0] == 'P' && h->id[1] == '8' && h->id[2] == 'I')
        ? LGXpaker.loadP8I(ptr, static_cast<std::size_t>(record.size), flag_fic, &version)
        : LGXpaker.loadLGX(ptr, flag_fic, &version);
    std::free(ptr);

    if (!surf || !surf->Get()) {
        if (surf) surf->Release();
        GfxDiag("lazy image[%d] decode/surface allocation failed path='%s'", n,
                assetPath_.c_str());
        char assetName[256];
        std::snprintf(assetName, sizeof(assetName), "%.180s#image[%d]",
                      assetPath_.c_str(), n);
        BB_AssetEvent("FAIL", "graphics-image", assetName, -1, record.size,
                      "lazy decode failed; no full-screen background surface retained");
        return failLoad();
    }

    const SDL_Surface* rawSurface = surf->Get();
    if (rawSurface->pitch > 0 && rawSurface->h > 0) {
        decodedBytes = static_cast<unsigned long long>(rawSurface->pitch) * rawSurface->h;
    }
    std::unique_ptr<Picture> picture(new Picture());
    picture->SetSpot(record.xspot, record.yspot);
    picture->SetSurface(surf);
    if (trans_fic) picture->SetLGXColorKey(version);
    tab_[static_cast<std::size_t>(n)] = std::move(picture);
    lazyLoadedIndex_ = n;

    char assetName[256];
    std::snprintf(assetName, sizeof(assetName), "%.180s#image[%d]", assetPath_.c_str(), n);
    BB_AssetEvent("LOAD", "graphics-image", assetName,
                  static_cast<long long>(decodedBytes), record.size,
                  "lazy-decoded background image; at most one source surface resident");
    GfxDiag("lazy image[%d] decoded bytes=%llu packed=%d path='%s'",
            n, decodedBytes, record.size, assetPath_.c_str());
    BB_DiagMemorySnapshot("lazy background image decoded");
    return true;
}

static bool ValidateP8IBlob(const void* blob, size_t size,
                            unsigned long long* decodedBytes) {
    if (!blob || size < sizeof(LGX_HEADER) + 768U) return false;
    const LGX_HEADER* h = static_cast<const LGX_HEADER*>(blob);
    if (h->id[0] != 'P' || h->id[1] != '8' || h->id[2] != 'I' ||
        (h->version != 0 && h->version != 1) || h->depth != 8 ||
        h->xsize == 0 || h->ysize == 0) return false;
    const uint64_t pixels = (uint64_t)h->xsize * (uint64_t)h->ysize;
    if (pixels > 16ULL * 1024ULL * 1024ULL) return false;
    const unsigned char* encoded = static_cast<const unsigned char*>(blob) + sizeof(LGX_HEADER) + 768U;
    const size_t encodedSize = size - sizeof(LGX_HEADER) - 768U;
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

bool PictureBank::loadGFX(const char* file, int flag, bool trans, bool preferIndexed) {
    SDL::Surface* surf;
    int xspot;
    int yspot;
    int version;

    char memoryContext[160];
    std::snprintf(memoryContext, sizeof(memoryContext), "graphics load begin %.100s",
                  file ? file : "(null)");
    BB_DiagMemorySnapshot(memoryContext);
    std::string resolvedPath = file ? file : "";
#if defined(__PSP__)
    // Indexed P8I surfaces cut RAM use, but SDL must palette-expand them on
    // each blit. Most banks stay compact; hot actor/effect banks can request
    // native LGX surfaces to avoid repeated palette expansion.
    if (preferIndexed && resolvedPath.compare(0, 5, "data/") == 0) {
        const std::string candidate = std::string("data_psp/") + resolvedPath.substr(5);
        std::ifstream converted(candidate.c_str(), std::ios::binary);
        if (converted.good()) {
            resolvedPath = candidate;
            converted.close();
        }
    }
#endif
    GfxDiag("load begin path='%s' resolved='%s'", file ? file : "(null)", resolvedPath.c_str());
    std::ifstream fic(resolvedPath.c_str(), std::ios::binary);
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
                  resolvedPath != (file ? file : "") ? "using converted data_psp asset" : "original graphics bank");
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
        if (h->id[0] == 'P' && h->id[1] == '8' && h->id[2] == 'I')
            surf = LGXpaker.loadP8I(ptr, (size_t)size, flag, &version);
        else
            surf = LGXpaker.loadLGX(ptr, flag, &version);
        free(ptr);

        GfxDiag("image[%d] decode end surface=%p version=%d", i,
                (void*)surf, surf ? version : -1);
        if (surf != NULL && surf->Get() != NULL &&
            surf->Get()->pitch > 0 && surf->Get()->h > 0) {
            imageDecodedBytes = static_cast<unsigned long long>(surf->Get()->pitch) *
                                static_cast<unsigned long long>(surf->Get()->h);
        }
        if (surf == NULL) {
            char failedAssetName[256];
            std::snprintf(failedAssetName, sizeof(failedAssetName), "%.180s#image[%d]", assetPath_.c_str(), i);
            BB_AssetEvent("FAIL", "graphics-image", failedAssetName, -1, (long long)size,
                          "decode/surface allocation failed; estimated decoded bytes logged in bb-diagnostics.log");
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

        if (trans) {
            GfxDiag("image[%d] color key begin", i);
            tab_[i]->SetLGXColorKey(version);
            GfxDiag("image[%d] color key end", i);
        }
        decodedBytesTotal += imageDecodedBytes;
        char assetName[256];
        std::snprintf(assetName, sizeof(assetName), "%.180s#image[%d]", assetPath_.c_str(), i);
        BB_AssetEvent("LOAD", "graphics-image", assetName,
                      static_cast<long long>(imageDecodedBytes), (long long)size,
                      h->id[0] == 'P' && h->id[1] == '8' && h->id[2] == 'I'
                          ? "indexed 8-bit surface; pitch*height, palette and SDL metadata excluded"
                          : "decoded surface; pitch*height, SDL metadata excluded");
        GfxDiag("image[%d] complete actualSurfaceBytes=%llu totalDecodedSurfaceBytes=%llu",
                i, imageDecodedBytes, decodedBytesTotal);
        std::snprintf(memoryContext, sizeof(memoryContext), "graphics image %d %.80s",
                      i, file ? file : "(null)");
        BB_DiagMemorySnapshot(memoryContext);
    }

    filename_ = file ? file : "";
    flag_fic = flag;
    trans_fic = trans;
    GfxDiag("load complete path='%s' images=%d actualDecodedPixelBytes=%llu (%llu KiB)",
            file, nb_pic, decodedBytesTotal, decodedBytesTotal / 1024ULL);
    std::snprintf(memoryContext, sizeof(memoryContext), "picture bank loaded %.100s",
                  file ? file : "(null)");
    BB_DiagMemorySnapshot(memoryContext);
    return true;
}

bool PictureBank::loadGFXLazy(const char* file, int flag, bool trans) {
    char memoryContext[160];
    std::snprintf(memoryContext, sizeof(memoryContext), "lazy graphics index begin %.100s",
                  file ? file : "(null)");
    BB_DiagMemorySnapshot(memoryContext);

    std::string resolvedPath = file ? file : "";
#if defined(__PSP__)
    if (resolvedPath.compare(0, 5, "data/") == 0) {
        const std::string candidate = std::string("data_psp/") + resolvedPath.substr(5);
        std::ifstream converted(candidate.c_str(), std::ios::binary);
        if (converted.good()) {
            resolvedPath = candidate;
            converted.close();
        }
    }
#endif

    std::ifstream fic(resolvedPath.c_str(), std::ios::binary);
    if (!fic.good()) {
        BB_AssetEvent("FAIL", "graphics-bank", resolvedPath.c_str(), -1,
                      BB_AssetFileSize(resolvedPath.c_str()), "could not open lazy graphics bank");
        GfxDiag("lazy index open failed path='%s'", resolvedPath.c_str());
        return false;
    }
    fic.seekg(0, std::ios::end);
    const std::streamoff fileSize = fic.tellg();
    fic.seekg(0, std::ios::beg);
    if (fileSize < static_cast<std::streamoff>(sizeof(int))) {
        GfxDiag("lazy index invalid file size=%lld path='%s'",
                static_cast<long long>(fileSize), resolvedPath.c_str());
        return false;
    }

    int imageCount = -1;
    fic.read(reinterpret_cast<char*>(&imageCount), sizeof(imageCount));
    if (!fic || imageCount < 0 || imageCount > 4096 ||
        static_cast<uint64_t>(imageCount) >
            static_cast<uint64_t>(fileSize - static_cast<std::streamoff>(sizeof(int))) /
                (sizeof(int) * 3)) {
        GfxDiag("lazy index invalid image count=%d fileSize=%lld path='%s'",
                imageCount, static_cast<long long>(fileSize), resolvedPath.c_str());
        return false;
    }

    std::vector<LazyImageRecord> records;
    records.reserve(static_cast<std::size_t>(imageCount));
    for (int i = 0; i < imageCount; ++i) {
        LazyImageRecord record;
        fic.read(reinterpret_cast<char*>(&record.xspot), sizeof(record.xspot));
        fic.read(reinterpret_cast<char*>(&record.yspot), sizeof(record.yspot));
        fic.read(reinterpret_cast<char*>(&record.size), sizeof(record.size));
        if (!fic || record.size < static_cast<int>(sizeof(LGX_HEADER))) {
            GfxDiag("lazy index image[%d] invalid record size=%d", i, record.size);
            return false;
        }
        record.payloadOffset = fic.tellg();
        if (record.payloadOffset < 0 || record.payloadOffset > fileSize ||
            static_cast<std::streamoff>(record.size) > fileSize - record.payloadOffset) {
            GfxDiag("lazy index image[%d] payload out of bounds offset=%lld size=%d fileSize=%lld",
                    i, static_cast<long long>(record.payloadOffset), record.size,
                    static_cast<long long>(fileSize));
            return false;
        }

        // Check the fixed header now, but leave packed payload validation and
        // surface creation until this image is actually used by the scroller.
        LGX_HEADER header = {};
        fic.read(reinterpret_cast<char*>(&header), sizeof(header));
        if (!fic || header.xsize == 0 || header.ysize == 0 ||
            (header.version != 0 && header.version != 1) ||
            !((header.id[0] == 'P' && header.id[1] == '8' && header.id[2] == 'I' && header.depth == 8) ||
              (header.id[0] == 'L' && header.id[1] == 'G' && header.id[2] == 'X' && header.depth == 16))) {
            GfxDiag("lazy index image[%d] invalid header id='%.3s' version=%u dims=%ux%u depth=%u",
                    i, header.id, static_cast<unsigned int>(static_cast<unsigned char>(header.version)),
                    static_cast<unsigned int>(header.xsize), static_cast<unsigned int>(header.ysize),
                    static_cast<unsigned int>(header.depth));
            return false;
        }
        // The P8I palette is part of its fixed payload and must be present.
        if (header.id[0] == 'P' && header.id[1] == '8' && header.id[2] == 'I' &&
            record.size < static_cast<int>(sizeof(LGX_HEADER) + 768U)) {
            GfxDiag("lazy index image[%d] truncated P8I palette size=%d", i, record.size);
            return false;
        }
        fic.seekg(record.payloadOffset + static_cast<std::streamoff>(record.size), std::ios::beg);
        if (!fic) {
            GfxDiag("lazy index image[%d] unable to seek to next record", i);
            return false;
        }
        records.push_back(record);
    }

    clear();
    filename_ = file ? file : "";
    assetPath_ = resolvedPath;
    lazyRecords_.swap(records);
    lazyEnabled_ = true;
    lazyLoadedIndex_ = -1;
    lazyFailed_.assign(static_cast<std::size_t>(imageCount), 0);
    flag_fic = flag;
    trans_fic = trans;
    tab_.resize(static_cast<std::size_t>(imageCount));

    BB_AssetEvent("LOAD", "graphics-bank", assetPath_.c_str(), 0,
                  BB_AssetFileSize(assetPath_.c_str()),
                  "lazy-indexed bank; packed records indexed without retaining decoded surfaces");
    GfxDiag("lazy index complete path='%s' images=%d decoded_surfaces=0", assetPath_.c_str(), imageCount);
    std::snprintf(memoryContext, sizeof(memoryContext), "lazy graphics index complete %.100s",
                  file ? file : "(null)");
    BB_DiagMemorySnapshot(memoryContext);
    return true;
}

bool PictureBank::restoreAll() {
    if (filename_.empty()) {
        return true;
    }
    if (lazyEnabled_) {
        // RestoreAllSurfaces may invalidate PSP video-backed surfaces. Discard
        // the sole cached source; the next scroller lookup will decode it again.
        releaseLazyPicture();
        return true;
    }

    const std::string restorePath = assetPath_.empty() ? filename_ : assetPath_;
    std::ifstream fic(restorePath.c_str(), std::ios::binary);
    if (!fic.good()) {
        GfxDiag("restore open failed path='%s'", restorePath.c_str());
        debug << "PictureBank::restoreAll() - Impossible de charger le fichier "
              << restorePath << "\n";
        return false;
    }

    int nb_pic = -1;
    fic.read(reinterpret_cast<char*>(&nb_pic), sizeof(nb_pic));
    if (!fic || nb_pic < 0 || static_cast<std::size_t>(nb_pic) != tab_.size()) {
        GfxDiag("restore bank count mismatch path='%s' count=%d expected=%lu",
                restorePath.c_str(), nb_pic, static_cast<unsigned long>(tab_.size()));
        return false;
    }

    for (int i = 0; i < nb_pic; ++i) {
        int xspot = 0, yspot = 0, size = 0, version = 0;
        fic.read(reinterpret_cast<char*>(&xspot), sizeof(xspot));
        fic.read(reinterpret_cast<char*>(&yspot), sizeof(yspot));
        fic.read(reinterpret_cast<char*>(&size), sizeof(size));
        if (!fic || size < static_cast<int>(sizeof(LGX_HEADER))) {
            GfxDiag("restore image[%d] invalid record size=%d", i, size);
            return false;
        }

        void* ptr = std::malloc(static_cast<std::size_t>(size));
        if (!ptr) {
            GfxDiag("restore image[%d] allocation failed size=%d", i, size);
            return false;
        }
        fic.read(static_cast<char*>(ptr), size);
        if (!fic || fic.gcount() != static_cast<std::streamsize>(size)) {
            GfxDiag("restore image[%d] short read wanted=%d got=%lld", i, size,
                    static_cast<long long>(fic.gcount()));
            std::free(ptr);
            return false;
        }

        unsigned long long decodedBytes = 0;
        if (!ValidateLGXBlob(ptr, static_cast<std::size_t>(size), &decodedBytes)) {
            GfxDiag("restore image[%d] validation failed path='%s'", i,
                    restorePath.c_str());
            std::free(ptr);
            return false;
        }
        const LGX_HEADER* header = static_cast<const LGX_HEADER*>(ptr);
        // Release the old surface before allocating its replacement so a
        // restore cannot temporarily double this bank's decoded pixel memory.
        if (tab_[static_cast<std::size_t>(i)])
            tab_[static_cast<std::size_t>(i)]->Close();
        SDL::Surface* restored =
            (header->id[0] == 'P' && header->id[1] == '8' && header->id[2] == 'I')
                ? LGXpaker.loadP8I(ptr, static_cast<std::size_t>(size), flag_fic, &version)
                : LGXpaker.loadLGX(ptr, flag_fic, &version);
        std::free(ptr);

        if (!restored || !restored->Get()) {
            if (restored) restored->Release();
            GfxDiag("restore image[%d] decode failed path='%s'", i,
                    restorePath.c_str());
            return false;
        }

        if (tab_[static_cast<std::size_t>(i)]) {
            tab_[static_cast<std::size_t>(i)]->SetSpot(xspot, yspot);
            tab_[static_cast<std::size_t>(i)]->SetSurface(restored);
            if (trans_fic) tab_[static_cast<std::size_t>(i)]->SetLGXColorKey(version);
        } else {
            restored->Release();
            GfxDiag("restore image[%d] missing Picture owner", i);
            return false;
        }
    }

    return true;
}
