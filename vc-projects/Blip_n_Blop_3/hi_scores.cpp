
#include <stdio.h>
#include <string.h>
#include "hi_scores.h"
#include "ben_debug.h"

#ifdef BLIP_PSP
#include <pspiofilemgr.h>
#endif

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
#ifdef BLIP_PSP
    // The PSP version reads this small fixed-format file with PSPSDK I/O
    // directly. The previous fopen/fread path could stop during startup on
    // PSP, and ignored short reads. The on-disk format is 10*(int + 20 bytes)+int.
    debug << "HiScores::load: PSP sceIoOpen begin: " << file << "\n";
    SceUID fd = sceIoOpen(file, PSP_O_RDONLY, 0);
    debug << "HiScores::load: PSP sceIoOpen returned " << fd << "\n";
    if (fd < 0) return false;

    // sceIoRead may legally return a partial read; consume each field fully.
    const auto readExact = [fd](void* destination, unsigned int wanted) -> int {
        unsigned int total = 0;
        char* out = static_cast<char*>(destination);
        while (total < wanted) {
            int got = sceIoRead(fd, out + total, wanted - total);
            if (got <= 0) return got < 0 ? got : (int)total;
            total += (unsigned int)got;
        }
        return (int)total;
    };
    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; ++i) {
        int got = readExact(&scores[i], sizeof(scores[i]));
        debug << "HiScores::load: score " << i << " bytes=" << got << "\n";
        if (got != (int)sizeof(scores[i])) { sceIoClose(fd); return false; }
        got = readExact(names[i], HS_NAME_LENGTH);
        debug << "HiScores::load: name " << i << " bytes=" << got << "\n";
        if (got != HS_NAME_LENGTH) { sceIoClose(fd); return false; }
    }
    int got = readExact(&som, sizeof(som));
    debug << "HiScores::load: checksum bytes=" << got << "\n";
    if (got != (int)sizeof(som)) { sceIoClose(fd); return false; }
    int closeResult = sceIoClose(fd);
    debug << "HiScores::load: close=" << closeResult << "; decrypting\n";
#else
    FILE * f = fopen(file, "rb");
    if (f == NULL) return false;
    int som = 0;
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
    fclose(f);
#endif

    crypte();
    int crc = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        crc += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; j++) crc += names[i][j];
    }
    debug << "HiScores::load: checksum expected=" << som << " calculated=" << crc << "\n";
    return som == crc;
}
