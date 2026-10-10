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
#include <fstream>

#include "ben_debug.h"

#ifdef BLIP_PSP
#include <pspiofilemgr.h>
#endif

std::vector<std::string> txt_data;

bool loadTxtData(const char* file) {
#ifdef BLIP_PSP
    // Use the same PSPSDK native I/O API as the SDK's own file-I/O samples.
    // This also avoids a C++ ifstream open path that previously stalled in
    // attempted PSP runs. Keep the text parser in memory after native reads.
    debug << "loadTxtData: PSP native I/O path entered; path=" << file << "\n";
    debug << "loadTxtData: about to sceIoOpen(read-only)\n";
    SceUID fd = sceIoOpen(file, PSP_O_RDONLY, 0);
    debug << "loadTxtData: sceIoOpen returned fd=" << fd << "\n";
    if (fd < 0) {
        debug << "loadTxtData: native open failed; code=" << fd << "\n";
        return false;
    }

    std::string contents;
    char chunk[4096];
    unsigned long chunkIndex = 0;
    bool readOk = true;
    for (;;) {
        debug << "loadTxtData: before sceIoRead chunk=" << chunkIndex << " capacity=" << sizeof(chunk) << "\n";
        int got = sceIoRead(fd, chunk, sizeof(chunk));
        debug << "loadTxtData: sceIoRead chunk=" << chunkIndex << " returned=" << got << "\n";
        if (got < 0) {
            readOk = false;
            break;
        }
        if (got == 0) break;
        if (contents.size() + static_cast<size_t>(got) > 4u * 1024u * 1024u) {
            debug << "loadTxtData: file exceeds 4 MiB safety limit; rejecting\n";
            readOk = false;
            break;
        }
        contents.append(chunk, static_cast<size_t>(got));
        ++chunkIndex;
    }
    debug << "loadTxtData: about to sceIoClose\n";
    int closeResult = sceIoClose(fd);
    debug << "loadTxtData: sceIoClose returned=" << closeResult
          << "; bytes=" << contents.size() << " readOk=" << readOk << "\n";
    if (!readOk || closeResult < 0) return false;
    // A UTF-8 BOM, when present, belongs at the beginning of the whole file
    // (before the first numeric index), not just at the start of the first text.
    if (contents.size() >= 3 &&
        static_cast<unsigned char>(contents[0]) == 0xEF &&
        static_cast<unsigned char>(contents[1]) == 0xBB &&
        static_cast<unsigned char>(contents[2]) == 0xBF) {
        contents.erase(0, 3);
        debug << "loadTxtData: stripped UTF-8 BOM from file start\n";
    }

    size_t cursor = 0;
    unsigned long entry = 0;
    while (cursor < contents.size()) {
        debug << "loadTxtData: parsing entry=" << entry << " cursor=" << cursor << "\n";
        size_t caret = contents.find('^', cursor);
        if (caret == std::string::npos) {
            debug << "loadTxtData: no index delimiter found; rejecting file\n";
            return false;
        }
        std::string indexText = contents.substr(cursor, caret - cursor);
        if (indexText.empty()) {
            debug << "loadTxtData: empty index at entry=" << entry << "; rejecting file\n";
            return false;
        }
        char* end = NULL;
        const long parsed = strtol(indexText.c_str(), &end, 10);
        if (end == indexText.c_str() || *end != '\0' || parsed < 0 || parsed > 100000) {
            debug << "loadTxtData: invalid index at entry=" << entry << "; rejecting file\n";
            return false;
        }
        const size_t textStart = caret + 1;
        size_t newline = contents.find('\n', textStart);
        const bool hasNewline = newline != std::string::npos;
        size_t textEnd = hasNewline ? newline : contents.size();
        std::string text = contents.substr(textStart, textEnd - textStart);
        if (!text.empty() && text[text.size() - 1] == '\r') text.erase(text.size() - 1);
        if (entry == 0 && text.size() >= 3 &&
            static_cast<unsigned char>(text[0]) == 0xEF &&
            static_cast<unsigned char>(text[1]) == 0xBB &&
            static_cast<unsigned char>(text[2]) == 0xBF) {
            text.erase(0, 3);
        }
        const size_t index = static_cast<size_t>(parsed);
        if (index >= txt_data.size()) txt_data.resize(index + 1);
        txt_data[index] = text;
        debug << "loadTxtData: parsed entry=" << entry << " index=" << index
              << " textLength=" << text.size() << "\n";
        ++entry;
        if (!hasNewline) break;
        cursor = newline + 1;
    }
    debug << "loadTxtData: native load complete; entries=" << entry << "\n";
    return true;
#else
    debug << "loadTxtData: entered; path=" << file << "\n";
    debug << "loadTxtData: about to construct ifstream\n";
    std::ifstream f(file, std::ios::in | std::ios::binary);
    debug << "loadTxtData: ifstream constructed; is_open=" << f.is_open() << " good=" << f.good() << "\n";
    if (!f.is_open()) return false;

    std::string buffer;
    unsigned long entry = 0;
    while (true) {
        debug << "loadTxtData: entry " << entry << " about to getline(index delimiter ^)\n";
        const bool gotIndex = static_cast<bool>(std::getline(f, buffer, '^'));
        debug << "loadTxtData: entry " << entry << " index getline returned=" << gotIndex
              << " length=" << buffer.size() << " eof=" << f.eof() << " fail=" << f.fail() << "\n";
        if (!gotIndex) break;
        if (buffer.empty()) {
            debug << "loadTxtData: empty index; rejecting input rather than parsing invalid integer\n";
            return false;
        }
        char* end = NULL;
        const long parsed = strtol(buffer.c_str(), &end, 10);
        if (end == buffer.c_str() || *end != '\0' || parsed < 0 || parsed > 100000) {
            debug << "loadTxtData: invalid index token at entry " << entry << "; rejecting file\n";
            return false;
        }
        debug << "loadTxtData: entry " << entry << " about to getline(text delimiter newline)\n";
        const bool gotText = static_cast<bool>(std::getline(f, buffer, '\n'));
        debug << "loadTxtData: entry " << entry << " text getline returned=" << gotText
              << " length=" << buffer.size() << " eof=" << f.eof() << " fail=" << f.fail() << "\n";
        if (!gotText && buffer.empty()) break;
        if (entry == 0 && buffer.size() >= 3 &&
            static_cast<unsigned char>(buffer[0]) == 0xEF &&
            static_cast<unsigned char>(buffer[1]) == 0xBB &&
            static_cast<unsigned char>(buffer[2]) == 0xBF) buffer.erase(0, 3);
        const size_t num = static_cast<size_t>(parsed);
        if (num >= txt_data.size()) txt_data.resize(num + 1);
        txt_data[num] = buffer;
        ++entry;
        if (f.eof()) break;
    }
    debug << "loadTxtData: complete; entries=" << entry << " bad=" << f.bad() << "\n";
    return !f.bad();
#endif
}
