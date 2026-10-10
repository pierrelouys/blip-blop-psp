/******************************************************************
 *
 *
 *              -----------------
 *                 TxtData.cpp
 *              -----------------
 *
 *              Permet de charger les textes
 *
 *
 *              Prosper / LOADED -   V 0.1 - 17 Juillet 2000
 *
 *
 *
 ******************************************************************/

#define TXT_DATA_CPP

#include "txt_data.h"

#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fstream>

#include "ben_debug.h"

std::vector<std::string> txt_data;

#ifdef BLIP_PSP
#include <pspiofilemgr.h>
#include <errno.h>
#include <stdlib.h>

// Read the language bank through the same documented PSPSDK sceIo* API used
// by the PSPSDK file-I/O samples, avoiding an unverified libstdc++ ifstream
// dependency at the current startup boundary.
static bool readTextFilePSP(const char* file, std::string& contents) {
    debug << "loadTxtData: PSP native open requested for '" << file << "'\n";
    const SceUID fd = sceIoOpen(file, PSP_O_RDONLY, 0777);
    debug << "loadTxtData: sceIoOpen returned " << fd << " for '" << file << "'\n";
    if (fd < 0) {
        debug << "loadTxtData: native open failed (PSP error " << fd << ")\n";
        return false;
    }

    char chunk[4096];
    int readResult = 0;
    std::size_t totalBytes = 0;
    do {
        readResult = sceIoRead(fd, chunk, sizeof(chunk));
        if (readResult > 0) {
            contents.append(chunk, static_cast<std::size_t>(readResult));
            totalBytes += static_cast<std::size_t>(readResult);
        }
    } while (readResult > 0);

    const int closeResult = sceIoClose(fd);
    debug << "loadTxtData: native read ended with result=" << readResult
          << ", bytes=" << totalBytes << ", close=" << closeResult << "\n";
    if (readResult < 0) {
        debug << "loadTxtData: native read failed (PSP error " << readResult << ")\n";
        return false;
    }
    if (contents.empty()) {
        debug << "loadTxtData: file opened but was empty\n";
        return false;
    }
    return true;
}

static bool parseTextBank(const std::string& contents, const char* file) {
    std::size_t pos = 0;
    std::size_t recordsLoaded = 0;
    const std::size_t size = contents.size();

    // Accept an optional UTF-8 BOM. Original data files are usually ANSI, but
    // this prevents a BOM from making the first integer unparsable.
    if (size >= 3 && static_cast<unsigned char>(contents[0]) == 0xEF &&
        static_cast<unsigned char>(contents[1]) == 0xBB &&
        static_cast<unsigned char>(contents[2]) == 0xBF) {
        pos = 3;
    }

    while (pos < size) {
        const std::size_t caret = contents.find('^', pos);
        // Match the legacy loader: trailing content without another '^' is EOF.
        if (caret == std::string::npos) break;

        const std::string idToken = contents.substr(pos, caret - pos);
        errno = 0;
        char* end = nullptr;
        const long parsedId = std::strtol(idToken.c_str(), &end, 10);
        if (errno == ERANGE || end == idToken.c_str() || *end != '\0' ||
            parsedId < 0 || parsedId > 65535) {
            debug << "loadTxtData: invalid record ID in '" << file
                  << "' at byte " << pos << "; token='" << idToken << "'\n";
            return false;
        }

        const std::size_t textStart = caret + 1;
        std::size_t lineEnd = contents.find('\n', textStart);
        if (lineEnd == std::string::npos) lineEnd = size;
        std::string text = contents.substr(textStart, lineEnd - textStart);
        if (!text.empty() && text.back() == '\r') text.pop_back();

        const std::size_t id = static_cast<std::size_t>(parsedId);
        if (id >= txt_data.size()) txt_data.resize(id + 1);
        txt_data[id] = text;
        ++recordsLoaded;
        if (recordsLoaded == 1) {
            debug << "loadTxtData: first record parsed; id=" << id
                  << ", text bytes=" << text.size() << "\n";
        } else if (recordsLoaded % 64 == 0) {
            debug << "loadTxtData: records loaded=" << recordsLoaded
                  << ", latest id=" << id << "\n";
        }

        if (lineEnd == size) break;
        pos = lineEnd + 1;
    }

    debug << "loadTxtData: parse finished for '" << file
          << "'; records=" << recordsLoaded << "\n";
    if (recordsLoaded == 0) {
        debug << "loadTxtData: no records were parsed from '" << file << "'\n";
        return false;
    }
    return true;
}
#endif

bool loadTxtData(const char* file) {
    debug << "loadTxtData: entered for '" << file << "'\n";
#ifdef BLIP_PSP
    std::string contents;
    if (!readTextFilePSP(file, contents)) return false;
    return parseTextBank(contents, file);
#else
    std::ifstream f(file);
    if (!f.is_open()) {
        return false;
    }

    std::string buffer;
    while (true) {
        std::getline(f, buffer, '^');
        if (f.eof()) break;

        int num = std::stoi(buffer);
        std::getline(f, buffer, '\n');
        if (num >= txt_data.size()) txt_data.resize(num + 1);
        txt_data[num] = buffer;
    }
    return true;
#endif
}
