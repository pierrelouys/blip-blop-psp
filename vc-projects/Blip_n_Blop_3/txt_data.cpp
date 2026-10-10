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
#ifdef BLIP_PSP
#include <pspiofilemgr.h>
#endif

#include "ben_debug.h"

std::vector<std::string> txt_data;

bool loadTxtData(const char* file) {
#ifdef BLIP_PSP
    debug << "loadTxtData: sceIoOpen begin: " << file << "\n";
    SceUID fd = sceIoOpen(file, PSP_O_RDONLY, 0);
    debug << "loadTxtData: sceIoOpen returned " << fd << "\n";
    if (fd < 0) return false;
    SceOff fileSize = sceIoLseek(fd, 0, PSP_SEEK_END);
    debug << "loadTxtData: file size=" << (long long)fileSize << "\n";
    if (fileSize < 0 || fileSize > 4 * 1024 * 1024) { sceIoClose(fd); return false; }
    SceOff seekResult = sceIoLseek(fd, 0, PSP_SEEK_SET);
    debug << "loadTxtData: rewind=" << (long long)seekResult << "\n";
    if (seekResult < 0) { sceIoClose(fd); return false; }
    std::string contents;
    contents.resize((size_t)fileSize);
    size_t total = 0;
    while (total < contents.size()) {
        int got = sceIoRead(fd, &contents[total], (unsigned int)(contents.size() - total));
        debug << "loadTxtData: read returned " << got << "\n";
        if (got <= 0) { sceIoClose(fd); return false; }
        total += (size_t)got;
    }
    debug << "loadTxtData: closing file; bytes=" << total << "\n";
    sceIoClose(fd);
    size_t pos = 0;
    while (pos < contents.size()) {
        size_t sep = contents.find('^', pos);
        if (sep == std::string::npos) break;
        std::string number = contents.substr(pos, sep - pos);
        size_t lineEnd = contents.find('\n', sep + 1);
        if (lineEnd == std::string::npos) lineEnd = contents.size();
        int num = std::stoi(number);
        std::string value = contents.substr(sep + 1, lineEnd - (sep + 1));
        if (!value.empty() && value.back() == '\r') value.pop_back();
        if (num < 0 || num > 100000) return false;
        if ((size_t)num >= txt_data.size()) txt_data.resize((size_t)num + 1);
        txt_data[(size_t)num] = value;
        pos = lineEnd + 1;
    }
    debug << "loadTxtData: parsed entries=" << txt_data.size() << "\n";
    return true;
#else
    std::ifstream f(file);
    if (!f.is_open()) return false;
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
