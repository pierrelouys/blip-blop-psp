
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
    debug << "HSLOAD T01: entered; path=" << file << "\n";
    FILE *f = fopen(file, "rb");
    debug << "HSLOAD T02: fopen returned " << (f ? "non-null" : "NULL") << "\n";
    if (f == NULL) return false;

    if (fseek(f, 0, SEEK_END) != 0) {
        debug << "HSLOAD T03: fseek-end failed\n";
        fclose(f); return false;
    }
    long fileSize = ftell(f);
    debug << "HSLOAD T04: ftell size=" << fileSize << " expected="
          << (HS_NB_SCORES * (static_cast<long>(sizeof(int)) + HS_NAME_LENGTH) + sizeof(int)) << "\n";
    if (fileSize < 0 || fseek(f, 0, SEEK_SET) != 0) {
        debug << "HSLOAD T05: rewind failed\n";
        fclose(f); return false;
    }
    const long expectedSize = HS_NB_SCORES * (static_cast<long>(sizeof(int)) + HS_NAME_LENGTH) + sizeof(int);
    if (fileSize != expectedSize) {
        debug << "HSLOAD T06: unexpected file size; refusing to parse\n";
        fclose(f); return false;
    }

    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        debug << "HSLOAD T07: before score fread index=" << i << "\n";
        size_t nr = fread(&scores[i], sizeof(scores[i]), 1, f);
        debug << "HSLOAD T08: score fread index=" << i << " items=" << nr << "\n";
        if (nr != 1) { fclose(f); init(); return false; }
        debug << "HSLOAD T09: before name fread index=" << i << "\n";
        nr = fread(names[i], 1, HS_NAME_LENGTH, f);
        debug << "HSLOAD T10: name fread index=" << i << " bytes=" << nr << "\n";
        if (nr != HS_NAME_LENGTH) { fclose(f); init(); return false; }
    }
    debug << "HSLOAD T11: before checksum fread\n";
    if (fread(&som, sizeof(som), 1, f) != 1) {
        debug << "HSLOAD T12: checksum fread failed\n";
        fclose(f); init(); return false;
    }
    debug << "HSLOAD T13: checksum read; before decrypt\n";
    crypte();
    debug << "HSLOAD T14: decrypt done; before checksum validation\n";
    int crc = 0;
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        crc += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; ++j) crc += names[i][j];
    }
    debug << "HSLOAD T15: checksum calculated; stored=" << som << " calculated=" << crc << "\n";
    fclose(f);
    debug << "HSLOAD T16: fclose done; returning " << (som == crc) << "\n";
    return som == crc;
}
