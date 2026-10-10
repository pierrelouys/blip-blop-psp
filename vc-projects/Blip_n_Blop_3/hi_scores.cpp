#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include "ben_debug.h"
#include "hi_scores.h"

#ifdef BLIP_PSP
#include <pspiofilemgr.h>

namespace {
// Use PSPSDK's native I/O for PSP builds. This avoids entering libc stdio's
// fopen path, which is the exact call where the current PSP run stops.
bool pspReadExact(SceUID fd, void *destination, int wanted, const char *what)
{
    char *out = static_cast<char *>(destination);
    int total = 0;
    int call = 0;
    while (total < wanted) {
        ++call;
        debug << "PSP I/O: " << what << ": before sceIoRead call=" << call
              << " remaining=" << (wanted - total) << "\n";
        int got = sceIoRead(fd, out + total, wanted - total);
        debug << "PSP I/O: " << what << ": sceIoRead returned=" << got << "\n";
        if (got <= 0) return false;
        total += got;
    }
    return true;
}

bool pspWriteExact(SceUID fd, const void *source, int wanted, const char *what)
{
    const char *in = static_cast<const char *>(source);
    int total = 0;
    int call = 0;
    while (total < wanted) {
        ++call;
        debug << "PSP I/O: " << what << ": before sceIoWrite call=" << call
              << " remaining=" << (wanted - total) << "\n";
        int put = sceIoWrite(fd, in + total, wanted - total);
        debug << "PSP I/O: " << what << ": sceIoWrite returned=" << put << "\n";
        if (put <= 0) return false;
        total += put;
    }
    return true;
}
}
#endif

void HiScores::init()
{
    int scr = 10000 * HS_NB_SCORES;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        scores[i] = scr;
        strcpy(names[i], "LOADED STUDIO");
        scr -= 10000;
    }
}

void HiScores::add(int scr, const char *name)
{
    int i = 0;
    while (i < HS_NB_SCORES && scores[i] > scr) i++;
    int j = HS_NB_SCORES - 1;
    while (j > i) {
        scores[j] = scores[j - 1];
        strcpy(names[j], names[j - 1]);
        j--;
    }
    if (i < HS_NB_SCORES) {
        scores[i] = scr;
        strcpy(names[i], name);
    }
}

void HiScores::crypte()
{
    // Defined 32-bit unsigned arithmetic and memcpy avoid signed-shift and
    // unaligned char*-to-int* undefined behavior on PSP toolchains.
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        const uint32_t key = UINT32_C(0x35674a1f) << i;
        uint32_t scoreBits;
        memcpy(&scoreBits, &scores[i], sizeof(scoreBits));
        scoreBits ^= key;
        memcpy(&scores[i], &scoreBits, sizeof(scoreBits));
        for (int j = 0; j < HS_NAME_LENGTH; j += 4) {
            uint32_t word;
            memcpy(&word, names[i] + j, sizeof(word));
            word ^= key;
            memcpy(names[i] + j, &word, sizeof(word));
        }
    }
}

bool HiScores::save(const char *file)
{
#ifdef BLIP_PSP
    debug << "HiScores::save: PSP native I/O path; path=" << file << "\n";
    SceUID fd = sceIoOpen(file, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    debug << "HiScores::save: sceIoOpen returned fd=" << fd << "\n";
    if (fd < 0) return false;

    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        som += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; j++) som += names[i][j];
    }

    crypte();
    bool ok = true;
    for (int i = 0; i < HS_NB_SCORES && ok; i++) {
        char label[64];
        // Labels are diagnostic only; field sizes are fixed by the legacy format.
        snprintf(label, sizeof(label), "save score %d (4 bytes)", i);
        ok = pspWriteExact(fd, &scores[i], sizeof(scores[i]), label);
        if (!ok) break;
        snprintf(label, sizeof(label), "save name %d (20 bytes)", i);
        ok = pspWriteExact(fd, names[i], HS_NAME_LENGTH, label);
    }
    if (ok) ok = pspWriteExact(fd, &som, sizeof(som), "save checksum (4 bytes)");
    crypte(); // Restore in-memory, plaintext scores on every return path.
    debug << "HiScores::save: about to sceIoClose\n";
    int closeResult = sceIoClose(fd);
    debug << "HiScores::save: sceIoClose returned=" << closeResult << " write_ok=" << ok << "\n";
    return ok && closeResult >= 0;
#else
    FILE *f = fopen(file, "wb");
    if (f == NULL) return false;
    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        som += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; j++) som += names[i][j];
    }
    crypte();
    for (int i = 0; i < HS_NB_SCORES; i++) {
        fwrite(&scores[i], 1, sizeof(scores[i]), f);
        fwrite(names[i], 1, HS_NAME_LENGTH, f);
    }
    fwrite(&som, 1, sizeof(som), f);
    crypte();
    fclose(f);
    return true;
#endif
}

bool HiScores::load(const char *file)
{
#ifdef BLIP_PSP
    // Important: do not call fopen() on PSP here. The previous run's final
    // visible checkpoint was immediately before fopen("data/bb.scr", "rb").
    debug << "HiScores::load: PSP native I/O path entered; path=" << file << "\n";
    debug << "HiScores::load: about to sceIoOpen(read-only)\n";
    SceUID fd = sceIoOpen(file, PSP_O_RDONLY, 0);
    debug << "HiScores::load: sceIoOpen returned fd=" << fd << "\n";
    if (fd < 0) {
        debug << "HiScores::load: native open failed; code=" << fd << "\n";
        return false;
    }

    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        char label[64];
        snprintf(label, sizeof(label), "load record %d score (4 bytes)", i);
        if (!pspReadExact(fd, &scores[i], sizeof(scores[i]), label)) {
            debug << "HiScores::load: short/error score read; closing\n";
            sceIoClose(fd);
            return false;
        }
        snprintf(label, sizeof(label), "load record %d name (20 bytes)", i);
        if (!pspReadExact(fd, names[i], HS_NAME_LENGTH, label)) {
            debug << "HiScores::load: short/error name read; closing\n";
            sceIoClose(fd);
            return false;
        }
    }
    if (!pspReadExact(fd, &som, sizeof(som), "load checksum (4 bytes)")) {
        debug << "HiScores::load: short/error checksum read; closing\n";
        sceIoClose(fd);
        return false;
    }
    debug << "HiScores::load: about to sceIoClose\n";
    int closeResult = sceIoClose(fd);
    debug << "HiScores::load: sceIoClose returned=" << closeResult << "\n";
    if (closeResult < 0) return false;

    debug << "HiScores::load: about to decrypt records\n";
    crypte();
    int crc = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        crc += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; j++) crc += names[i][j];
    }
    debug << "HiScores::load: checksum stored=" << som << " calculated=" << crc << "\n";
    return som == crc;
#else
    debug << "HiScores::load: entered; path=" << file << "\n";
    debug << "HiScores::load: about to fopen(rb)\n";
    FILE *f = fopen(file, "rb");
    if (f == NULL) {
        debug << "HiScores::load: fopen failed\n";
        return false;
    }
    debug << "HiScores::load: fopen succeeded\n";
    debug << "HiScores::load: about to fseek end\n";
    const int seekResult = fseek(f, 0, SEEK_END);
    debug << "HiScores::load: fseek end returned " << seekResult << "\n";
    if (seekResult == 0) {
        debug << "HiScores::load: about to ftell\n";
        const long fileSize = ftell(f);
        debug << "HiScores::load: ftell returned " << fileSize << " (expected 244)\n";
    }
    debug << "HiScores::load: about to rewind\n";
    rewind(f);
    debug << "HiScores::load: rewind returned\n";

    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        debug << "HiScores::load: record " << i << " about to read score (4 bytes)\n";
        const size_t scoreBytes = fread(&scores[i], 1, sizeof(scores[i]), f);
        debug << "HiScores::load: record " << i << " score read=" << scoreBytes << "\n";
        if (scoreBytes != sizeof(scores[i])) { fclose(f); return false; }
        debug << "HiScores::load: record " << i << " about to read name (20 bytes)\n";
        const size_t nameBytes = fread(names[i], 1, HS_NAME_LENGTH, f);
        debug << "HiScores::load: record " << i << " name read=" << nameBytes << "\n";
        if (nameBytes != HS_NAME_LENGTH) { fclose(f); return false; }
    }
    debug << "HiScores::load: about to read checksum (4 bytes)\n";
    const size_t checksumBytes = fread(&som, 1, sizeof(som), f);
    debug << "HiScores::load: checksum read=" << checksumBytes << "\n";
    if (checksumBytes != sizeof(som)) { fclose(f); return false; }
    debug << "HiScores::load: about to close file\n";
    const int closeResult = fclose(f);
    debug << "HiScores::load: fclose returned " << closeResult << "\n";
    debug << "HiScores::load: about to decrypt records\n";
    crypte();
    int crc = 0;
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        crc += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; ++j) crc += names[i][j];
    }
    debug << "HiScores::load: checksum stored=" << som << " calculated=" << crc << "\n";
    return som == crc;
#endif
}
