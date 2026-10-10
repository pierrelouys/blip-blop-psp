
#include <stdio.h>
#include <string.h>
#include <stdint.h>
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
    // Use unsigned 32-bit arithmetic: the legacy signed left shift overflows
    // for rows 2..9, which is undefined behavior. memcpy also avoids making
    // alignment/aliasing assumptions about the allocated name buffers.
    static_assert(sizeof(int) == sizeof(uint32_t), "hi-score format requires 32-bit int");
    static_assert(HS_NAME_LENGTH % 4 == 0, "hi-score names must contain whole 32-bit words");

    for (int i = 0; i < HS_NB_SCORES; ++i) {
        const uint32_t key = UINT32_C(0x35674a1f) << i;
        uint32_t scoreBits = 0;
        memcpy(&scoreBits, &scores[i], sizeof(scoreBits));
        scoreBits ^= key;
        memcpy(&scores[i], &scoreBits, sizeof(scoreBits));

        for (int j = 0; j < HS_NAME_LENGTH; j += (int)sizeof(uint32_t)) {
            uint32_t word = 0;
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

bool HiScores::load(const char * file)
{
	FILE *	f;
	int		som;

	f = fopen(file, "rb");

	if (f == NULL)
		return false;


	for (int i = 0; i < HS_NB_SCORES; i++) {
        if (fread(&scores[i], 1, sizeof(scores[i]), f) != sizeof(scores[i]) ||
            fread(names[i], 1, HS_NAME_LENGTH, f) != HS_NAME_LENGTH) {
            fclose(f);
            return false;
        }
	}

    if (fread(&som, 1, sizeof(som), f) != sizeof(som)) {
        fclose(f);
        return false;
    }

	crypte();

	int crc = 0;

	for (int i = 0; i < HS_NB_SCORES; i++) {
		crc += scores[i];

		for (int j = 0; j < HS_NAME_LENGTH; j++)
			crc += names[i][j];
	}


	fclose(f);
	return (som == crc);
}
