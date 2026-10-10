#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include "hi_scores.h"
#include "ben_debug.h"

namespace {
// Preserve the original little-endian 32-bit save format without signed
// overflow or type-punning through an int* into a char buffer.
static uint32_t scoreCryptKey(int index)
{
    return (UINT32_C(0x35674a1f) << index);
}

static void cryptOneRecord(int &score, char *name, int index)
{
    const uint32_t key = scoreCryptKey(index);
    uint32_t scoreBits = 0;
    memcpy(&scoreBits, &score, sizeof(scoreBits));
    scoreBits ^= key;
    memcpy(&score, &scoreBits, sizeof(scoreBits));

    for (int offset = 0; offset < HS_NAME_LENGTH; offset += 4) {
        uint32_t word = 0;
        memcpy(&word, name + offset, sizeof(word));
        word ^= key;
        memcpy(name + offset, &word, sizeof(word));
    }
}
}

void HiScores::init()
{
    int scr = 10000 * HS_NB_SCORES;

    for (int i = 0; i < HS_NB_SCORES; i++) {
        scores[i] = scr;
        strcpy(names[i], "LOADED STUDIO");
        scr -= 10000;
    }
}

void HiScores::add(int scr, const char * name)
{
    int i = 0;

    while (i < HS_NB_SCORES && scores[i] > scr)
        i++;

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
    for (int i = 0; i < HS_NB_SCORES; i++)
        cryptOneRecord(scores[i], names[i], i);
}

bool HiScores::save(const char * file)
{
    FILE *f = fopen(file, "wb");
    if (f == NULL) {
        debug << "HiScores::save: fopen failed\n";
        return false;
    }

    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        som += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; j++)
            som += names[i][j];
    }

    crypte();
    bool ok = true;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        if (fwrite(&scores[i], 1, sizeof(scores[i]), f) != sizeof(scores[i]))
            ok = false;
        if (fwrite(names[i], 1, HS_NAME_LENGTH, f) != HS_NAME_LENGTH)
            ok = false;
    }
    if (fwrite(&som, 1, sizeof(som), f) != sizeof(som))
        ok = false;

    crypte();
    if (fclose(f) != 0)
        ok = false;
    debug << "HiScores::save: write " << (ok ? "succeeded" : "failed") << "\n";
    return ok;
}

bool HiScores::load(const char * file)
{
    debug << "HiScores::load: opening " << file << "\n";
    FILE *f = fopen(file, "rb");
    if (f == NULL) {
        debug << "HiScores::load: fopen failed; using defaults\n";
        return false;
    }
    debug << "HiScores::load: fopen succeeded\n";

    // Read into temporary storage so a short/corrupt file cannot partially
    // overwrite the currently initialized table.
    int loadedScores[HS_NB_SCORES];
    char loadedNames[HS_NB_SCORES][HS_NAME_LENGTH];
    int storedChecksum = 0;
    bool readOK = true;

    for (int i = 0; i < HS_NB_SCORES; i++) {
        debug << "HiScores::load: reading score " << i << "\n";
        if (fread(&loadedScores[i], 1, sizeof(loadedScores[i]), f) != sizeof(loadedScores[i])) {
            debug << "HiScores::load: short read at score " << i << "\n";
            readOK = false;
            break;
        }
        if (fread(loadedNames[i], 1, HS_NAME_LENGTH, f) != HS_NAME_LENGTH) {
            debug << "HiScores::load: short read at name " << i << "\n";
            readOK = false;
            break;
        }
    }

    if (readOK) {
        debug << "HiScores::load: reading checksum\n";
        if (fread(&storedChecksum, 1, sizeof(storedChecksum), f) != sizeof(storedChecksum)) {
            debug << "HiScores::load: short read at checksum\n";
            readOK = false;
        }
    }

    if (fclose(f) != 0) {
        debug << "HiScores::load: fclose reported an error\n";
        readOK = false;
    }
    if (!readOK) {
        debug << "HiScores::load: incomplete file; using defaults\n";
        return false;
    }

    debug << "HiScores::load: reads complete; decrypting records\n";
    for (int i = 0; i < HS_NB_SCORES; i++)
        cryptOneRecord(loadedScores[i], loadedNames[i], i);

    debug << "HiScores::load: decrypt complete; checking checksum\n";
    long long calculatedChecksum = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        calculatedChecksum += loadedScores[i];
        for (int j = 0; j < HS_NAME_LENGTH; j++)
            calculatedChecksum += loadedNames[i][j];
    }

    if (calculatedChecksum != static_cast<long long>(storedChecksum)) {
        debug << "HiScores::load: checksum mismatch; using defaults\n";
        return false;
    }

    for (int i = 0; i < HS_NB_SCORES; i++) {
        scores[i] = loadedScores[i];
        memcpy(names[i], loadedNames[i], HS_NAME_LENGTH);
    }

    debug << "HiScores::load: checksum valid; loaded scores successfully\n";
    return true;
}
