
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include "ben_debug.h"
#include "hi_scores.h"

void HiScores::init()
{
	int	scr = 10000 * HS_NB_SCORES;

	for (int i = 0; i < HS_NB_SCORES; i++) {
		scores[i] = scr;
		strcpy(names[i], "LOADED STUDIO");
		scr -= 10000;
	}
}

void HiScores::add(int scr, const char * name)
{
	int		i = 0;

	while (i < HS_NB_SCORES && scores[i] > scr)
		i++;

	int		j = HS_NB_SCORES - 1;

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
    // Use defined 32-bit unsigned arithmetic and memcpy; the old signed
    // left-shift and char*-to-int* cast were undefined on PSP toolchains.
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

bool HiScores::save(const char * file)
{
	FILE *	f;

	f = fopen(file, "wb");

	if (f == NULL)
		return false;

	int som = 0;

	for (int i = 0; i < HS_NB_SCORES; i++) {
		som += scores[i];

		for (int j = 0; j < HS_NAME_LENGTH; j++)
			som += names[i][j];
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
}

bool HiScores::load(const char *file)
{
    debug << "HiScores::load: entered; path=" << file << "\n";
    debug << "HiScores::load: about to fopen(rb)\n";
    FILE *f = fopen(file, "rb");
    if (f == NULL) {
        debug << "HiScores::load: fopen failed\n";
        return false;
    }
    debug << "HiScores::load: fopen succeeded\n";

    // Diagnostic-only metadata test. Each operation has a before/after marker
    // so a PSP filesystem call that blocks can be identified precisely.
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
        if (scoreBytes != sizeof(scores[i])) {
            debug << "HiScores::load: truncated score; closing and rejecting file\n";
            fclose(f); return false;
        }
        debug << "HiScores::load: record " << i << " about to read name (20 bytes)\n";
        const size_t nameBytes = fread(names[i], 1, HS_NAME_LENGTH, f);
        debug << "HiScores::load: record " << i << " name read=" << nameBytes << "\n";
        if (nameBytes != HS_NAME_LENGTH) {
            debug << "HiScores::load: truncated name; closing and rejecting file\n";
            fclose(f); return false;
        }
    }
    int storedChecksum = 0;
    debug << "HiScores::load: about to read checksum (4 bytes)\n";
    const size_t checksumBytes = fread(&storedChecksum, 1, sizeof(storedChecksum), f);
    debug << "HiScores::load: checksum read=" << checksumBytes << "\n";
    if (checksumBytes != sizeof(storedChecksum)) {
        debug << "HiScores::load: missing/truncated checksum; closing and rejecting file\n";
        fclose(f); return false;
    }
    debug << "HiScores::load: about to close file\n";
    const int closeResult = fclose(f);
    debug << "HiScores::load: fclose returned " << closeResult << "\n";

    debug << "HiScores::load: about to decrypt records\n";
    crypte();
    debug << "HiScores::load: decrypt complete\n";
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        som += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; ++j) som += names[i][j];
    }
    debug << "HiScores::load: checksum stored=" << storedChecksum << " calculated=" << som << "\n";
    return storedChecksum == som;
}
