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
#include <new>
#include <cstdarg>
#include "ben_debug.h"
#include "dd_gfx.h"
#include "lgx_packer.h"

PictureBank::PictureBank() : flag_fic(0), trans_fic(true), streaming_(false) {}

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
    std::vector<StreamRecord> emptyRecords;
    streamRecords_.swap(emptyRecords);
    streaming_ = false;
    flag_fic = 0;
    trans_fic = true;
    if (oldCount != 0) {
        GfxDiag("bank clear released images=%lu\n",
                static_cast<unsigned long>(oldCount));
    }
    return oldCount;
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


// Load only the picture-bank directory and each small LGX header. Decoded
// background surfaces are loaded on demand by operator[] and released after
// the corresponding 640-pixel strip has been copied into videoA.
bool PictureBank::loadGFXStreaming(const char* file, int flag, bool trans) {
    GfxDiag("stream load begin path='%s'", file ? file : "(null)");
    if (!file) {
        GfxDiag("stream load rejected null path");
        return false;
    }

    std::ifstream fic(file, std::ios::binary);
    if (!fic.good()) {
        GfxDiag("stream open failed path='%s'", file);
        return false;
    }

    fic.seekg(0, std::ios::end);
    const std::streamoff fileSize = fic.tellg();
    fic.seekg(0, std::ios::beg);
    if (fileSize < static_cast<std::streamoff>(sizeof(int))) {
        GfxDiag("stream invalid file size=%lld", static_cast<long long>(fileSize));
        return false;
    }

    int imageCount = -1;
    fic.read(reinterpret_cast<char*>(&imageCount), sizeof(imageCount));
    if (!fic || imageCount < 0 || imageCount > 4096 ||
        static_cast<uint64_t>(imageCount) >
            static_cast<uint64_t>(fileSize - static_cast<std::streamoff>(sizeof(int))) /
                (sizeof(int) * 3)) {
        GfxDiag("stream invalid image count=%d fileSize=%lld", imageCount,
                static_cast<long long>(fileSize));
        return false;
    }

    // Replace the previous bank only after the new file's basic header checks.
    clear();
    unsigned long long eagerDecodedEstimate = 0;
    unsigned long long largestImageEstimate = 0;
#if defined(__PSP__)
    const unsigned long long estimatedBytesPerPixel = 2ULL;
#else
    const unsigned long long estimatedBytesPerPixel = 4ULL;
#endif
    try {
        tab_.resize(static_cast<std::size_t>(imageCount));
        streamRecords_.resize(static_cast<std::size_t>(imageCount));
        for (int i = 0; i < imageCount; ++i) {
            int xspot = 0;
            int yspot = 0;
            int size = -1;
            fic.read(reinterpret_cast<char*>(&xspot), sizeof(xspot));
            fic.read(reinterpret_cast<char*>(&yspot), sizeof(yspot));
            fic.read(reinterpret_cast<char*>(&size), sizeof(size));
            if (!fic || size < static_cast<int>(sizeof(LGX_HEADER))) {
                GfxDiag("stream image[%d] invalid record size=%d", i, size);
                clear();
                return false;
            }

            const std::streamoff dataOffset = fic.tellg();
            if (dataOffset < 0 || dataOffset > fileSize ||
                static_cast<std::streamoff>(size) > fileSize - dataOffset) {
                GfxDiag("stream image[%d] payload outside file offset=%lld size=%d fileSize=%lld",
                        i, static_cast<long long>(dataOffset), size,
                        static_cast<long long>(fileSize));
                clear();
                return false;
            }

            LGX_HEADER header = {};
            fic.read(reinterpret_cast<char*>(&header), sizeof(header));
            if (!fic || header.id[0] != 'L' || header.id[1] != 'G' || header.id[2] != 'X' ||
                (header.version != 0 && header.version != 1) || header.depth != 16 ||
                header.xsize == 0 || header.ysize == 0) {
                GfxDiag("stream image[%d] invalid LGX header streamOk=%d id='%.3s' version=%u dims=%ux%u depth=%u",
                        i, fic.good() ? 1 : 0, header.id,
                        static_cast<unsigned int>(static_cast<unsigned char>(header.version)),
                        static_cast<unsigned int>(header.xsize),
                        static_cast<unsigned int>(header.ysize),
                        static_cast<unsigned int>(header.depth));
                clear();
                return false;
            }

            const unsigned long long pixels =
                static_cast<unsigned long long>(header.xsize) *
                static_cast<unsigned long long>(header.ysize);
            const unsigned long long imageEstimate = pixels * estimatedBytesPerPixel;
            eagerDecodedEstimate += imageEstimate;
            if (imageEstimate > largestImageEstimate) largestImageEstimate = imageEstimate;

            streamRecords_[static_cast<std::size_t>(i)] = {dataOffset, size, xspot, yspot};
            tab_[static_cast<std::size_t>(i)] = std::make_unique<Picture>();
            tab_[static_cast<std::size_t>(i)]->SetSpot(xspot, yspot);

            fic.seekg(dataOffset + static_cast<std::streamoff>(size), std::ios::beg);
            if (!fic) {
                GfxDiag("stream image[%d] failed seeking to next record", i);
                clear();
                return false;
            }
        }
    } catch (const std::bad_alloc&) {
        GfxDiag("stream metadata allocation failed imageCount=%d", imageCount);
        clear();
        return false;
    }

    filename_ = file;
    flag_fic = flag;
    trans_fic = trans;
    streaming_ = true;
    GfxDiag("stream load complete path='%s' images=%d decoded_surfaces=0 "
            "eager_decoded_estimate=%llu bytes (%llu KiB) largest_image_estimate=%llu bytes "
            "one-resident-image-policy estimated_steady_saving=%llu bytes (%llu KiB)",
            file, imageCount, eagerDecodedEstimate, eagerDecodedEstimate / 1024ULL,
            largestImageEstimate,
            eagerDecodedEstimate > largestImageEstimate ? eagerDecodedEstimate - largestImageEstimate : 0ULL,
            (eagerDecodedEstimate > largestImageEstimate ? eagerDecodedEstimate - largestImageEstimate : 0ULL) / 1024ULL);
    BB_DiagMemorySnapshot("streaming background bank loaded");
    return true;
}

bool PictureBank::ensureImageLoaded(int n) {
    if (!streaming_) {
        return n >= 0 && static_cast<std::size_t>(n) < tab_.size() &&
               tab_[static_cast<std::size_t>(n)] != nullptr &&
               tab_[static_cast<std::size_t>(n)]->Surf() != nullptr;
    }
    if (n < 0 || static_cast<std::size_t>(n) >= tab_.size() ||
        static_cast<std::size_t>(n) >= streamRecords_.size() ||
        !tab_[static_cast<std::size_t>(n)]) {
        GfxDiag("stream image index invalid index=%d count=%lu", n,
                static_cast<unsigned long>(tab_.size()));
        return false;
    }

    Picture* picture = tab_[static_cast<std::size_t>(n)].get();
    if (picture->Surf() != nullptr && picture->Surf()->Get() != nullptr) return true;
    if (picture->Surf() != nullptr) picture->ClearSurface();

    const StreamRecord& record = streamRecords_[static_cast<std::size_t>(n)];
    std::ifstream fic(filename_.c_str(), std::ios::binary);
    if (!fic.good()) {
        GfxDiag("stream image[%d] reopen failed path='%s'", n, filename_.c_str());
        return false;
    }
    fic.seekg(record.dataOffset, std::ios::beg);
    if (!fic) {
        GfxDiag("stream image[%d] seek failed offset=%lld", n,
                static_cast<long long>(record.dataOffset));
        return false;
    }

    void* blob = std::malloc(static_cast<std::size_t>(record.size));
    if (!blob) {
        GfxDiag("stream image[%d] compressed allocation failed size=%d", n, record.size);
        BB_DiagMemorySnapshot("stream image compressed allocation failed");
        return false;
    }
    fic.read(static_cast<char*>(blob), record.size);
    if (!fic || fic.gcount() != static_cast<std::streamsize>(record.size)) {
        GfxDiag("stream image[%d] short read wanted=%d got=%lld", n, record.size,
                static_cast<long long>(fic.gcount()));
        std::free(blob);
        return false;
    }

    unsigned long long estimatedBytes = 0;
    if (!ValidateLGXBlob(blob, static_cast<std::size_t>(record.size), &estimatedBytes)) {
        GfxDiag("stream image[%d] rejected before decode", n);
        std::free(blob);
        return false;
    }

    int version = -1;
    GfxDiag("stream image[%d] decode begin compressed=%d estimatedSurfaceBytes=%llu",
            n, record.size, estimatedBytes);
    SDL::Surface* surface = LGXpaker.loadLGX(blob, flag_fic, &version);
    std::free(blob);
    if (!surface) {
        GfxDiag("stream image[%d] decode failed version=%d", n, version);
        BB_DiagMemorySnapshot("stream image surface allocation failed");
        return false;
    }

    picture->SetSpot(record.xspot, record.yspot);
    picture->SetSurface(surface);
    if (trans_fic) {
        if (version == 1)
            picture->SetColorKey(RGB(246, 205, 148));
        else
            picture->SetColorKey(RGB(246, 210, 148));
    }

    unsigned long long actualBytes = 0;
    if (surface->Get() && surface->Get()->pitch > 0 && surface->Get()->h > 0) {
        actualBytes = static_cast<unsigned long long>(surface->Get()->pitch) *
                      static_cast<unsigned long long>(surface->Get()->h);
    }
    GfxDiag("stream image[%d] loaded actualSurfaceBytes=%llu (%llu KiB) version=%d",
            n, actualBytes, actualBytes / 1024ULL, version);
    BB_DiagMemorySnapshot("streamed background image decoded");
    return true;
}

bool PictureBank::unloadImage(int index) {
    if (!streaming_ || index < 0 || static_cast<std::size_t>(index) >= tab_.size() ||
        !tab_[static_cast<std::size_t>(index)]) return false;
    Picture* picture = tab_[static_cast<std::size_t>(index)].get();
    if (!picture->Surf()) return true;
    unsigned long long bytes = 0;
    if (picture->Surf()->Get() && picture->Surf()->Get()->pitch > 0 &&
        picture->Surf()->Get()->h > 0) {
        bytes = static_cast<unsigned long long>(picture->Surf()->Get()->pitch) *
                static_cast<unsigned long long>(picture->Surf()->Get()->h);
    }
    picture->ClearSurface();
    GfxDiag("stream image[%d] unloaded decoded_pixel_bytes=%llu (%llu KiB)",
            index, bytes, bytes / 1024ULL);
    BB_DiagMemorySnapshot("streamed background image released");
    return true;
}

bool PictureBank::restoreAll() {
    if (filename_.empty()) {
        return true;
    }
    if (streaming_) {
        // restore.cpp resets scrolling to image zero. Drop any cached image;
        // the next draw reloads only the tile that is actually needed.
        for (std::size_t i = 0; i < tab_.size(); ++i) {
            if (tab_[i] && tab_[i]->Surf()) unloadImage(static_cast<int>(i));
        }
        GfxDiag("stream restore complete: cached background surfaces dropped\n");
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
            if (version == 1)
                tab_[i]->SetColorKey(RGB(250, 206, 152));
            else
                tab_[i]->SetColorKey(RGB(250, 214, 152));
        }
    }

    return true;
}
