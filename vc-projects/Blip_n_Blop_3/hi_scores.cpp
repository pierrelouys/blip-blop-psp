
#include <stdio.h>
#include <string.h>
#include "hi_scores.h"
#include "ben_debug.h"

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
	for (int i = 0; i < HS_NB_SCORES; i++) {
		scores[i] ^= 0x35674a1f << i;

		int * ptr = (int*) names[i];

		for (int j = 0; j < HS_NAME_LENGTH; j += 4) {
			*(ptr++) ^= 0x35674a1f << i;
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

bool HiScores::load(const char * file)
{
    debug << "HiScores::load: opening " << file << "\n";
    FILE *f = fopen(file, "rb");
    if (f == NULL) {
        debug << "HiScores::load: fopen failed\n";
        return false;
    }
    debug << "HiScores::load: fopen succeeded; reading records\n";

    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        size_t scoreBytes = fread(&scores[i], 1, sizeof(scores[i]), f);
        if (scoreBytes != sizeof(scores[i])) {
            debug << "HiScores::load: short score read at record " << i
                  << ", bytes=" << scoreBytes << "\n";
            fclose(f);
            return false;
        }
        size_t nameBytes = fread(names[i], 1, HS_NAME_LENGTH, f);
        if (nameBytes != HS_NAME_LENGTH) {
            debug << "HiScores::load: short name read at record " << i
                  << ", bytes=" << nameBytes << "\n";
            fclose(f);
            return false;
        }
    }

    if (fread(&som, 1, sizeof(som), f) != sizeof(som)) {
        debug << "HiScores::load: short checksum read\n";
        fclose(f);
        return false;
    }
    debug << "HiScores::load: all bytes read; decrypting/checking checksum\n";

    crypte();
    int crc = 0;
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        crc += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; ++j)
            crc += names[i][j];
    }

    fclose(f);
    debug << "HiScores::load: checksum complete; valid=" << (som == crc) << "\n";
    return som == crc;
}
