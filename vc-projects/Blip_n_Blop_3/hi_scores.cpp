
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "ben_debug.h"
#ifdef BLIP_PSP
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>
#ifndef O_BINARY
#define O_BINARY 0
#endif
#endif
#include "hi_scores.h"


#ifdef BLIP_PSP
namespace {
bool readExactFd(int fd, void *destination, size_t wanted)
{
    char *out = static_cast<char *>(destination);
    size_t done = 0;
    while (done < wanted) {
        const ssize_t got = ::read(fd, out + done, wanted - done);
        if (got <= 0) return false;
        done += static_cast<size_t>(got);
    }
    return true;
}

bool writeExactFd(int fd, const void *source, size_t wanted)
{
    const char *in = static_cast<const char *>(source);
    size_t done = 0;
    while (done < wanted) {
        const ssize_t put = ::write(fd, in + done, wanted - done);
        if (put <= 0) return false;
        done += static_cast<size_t>(put);
    }
    return true;
}
}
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
    // Preserve the legacy XOR byte pattern without signed-shift overflow or
    // potentially-aliasing/unaligned int access to the character buffers.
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
#ifdef BLIP_PSP
    debug << "HiScores::save: about to POSIX open(O_WRONLY|O_CREAT|O_TRUNC) path=" << file << "\n";
    const int fd = ::open(file, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0666);
    debug << "HiScores::save: POSIX open returned fd=" << fd << "\n";
    if (fd < 0) return false;

    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        som += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; j++) som += names[i][j];
    }

    crypte();
    bool ok = true;
    for (int i = 0; i < HS_NB_SCORES && ok; i++) {
        ok = writeExactFd(fd, &scores[i], sizeof(scores[i])) &&
             writeExactFd(fd, names[i], HS_NAME_LENGTH);
    }
    if (ok) ok = writeExactFd(fd, &som, sizeof(som));
    crypte(); // Restore plaintext in-memory scores even if a write failed.
    const int closeResult = ::close(fd);
    debug << "HiScores::save: POSIX close returned=" << closeResult << ", write_ok=" << ok << "\n";
    return ok && closeResult == 0;
#else
    FILE *f = fopen(file, "wb");
    if (f == NULL) return false;

    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        som += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; j++) som += names[i][j];
    }

    crypte();
    bool ok = true;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        ok = ok && fwrite(&scores[i], 1, sizeof(scores[i]), f) == sizeof(scores[i]);
        ok = ok && fwrite(names[i], 1, HS_NAME_LENGTH, f) == HS_NAME_LENGTH;
    }
    ok = ok && fwrite(&som, 1, sizeof(som), f) == sizeof(som);
    crypte();
    const int closeResult = fclose(f);
    return ok && closeResult == 0;
#endif
}

bool HiScores::load(const char * file)
{
#ifdef BLIP_PSP
    debug << "HiScores::load: about to POSIX open(O_RDONLY|O_BINARY) path=" << file << "\n";
    const int fd = ::open(file, O_RDONLY | O_BINARY);
    debug << "HiScores::load: POSIX open returned fd=" << fd << "\n";
    if (fd < 0) return false;

    int som = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        if (!readExactFd(fd, &scores[i], sizeof(scores[i])) ||
            !readExactFd(fd, names[i], HS_NAME_LENGTH)) {
            debug << "HiScores::load: short/error read in record=" << i << "\n";
            ::close(fd);
            return false;
        }
    }
    if (!readExactFd(fd, &som, sizeof(som))) {
        debug << "HiScores::load: short/error reading checksum\n";
        ::close(fd);
        return false;
    }
    const int closeResult = ::close(fd);
    debug << "HiScores::load: POSIX close returned=" << closeResult << "\n";
    if (closeResult != 0) return false;
#else
    FILE *f;
    int som;
    f = fopen(file, "rb");
    if (f == NULL) return false;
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
    if (fclose(f) != 0) return false;
#endif

    crypte();
    int crc = 0;
    for (int i = 0; i < HS_NB_SCORES; i++) {
        crc += scores[i];
        for (int j = 0; j < HS_NAME_LENGTH; j++) crc += names[i][j];
    }
    debug << "HiScores::load: checksum stored=" << som << " calculated=" << crc << "\n";
    return (som == crc);
}
