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

std::vector<std::string> txt_data;

bool loadTxtData(const char* file) {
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
        // getline at EOF can still return the final unterminated text line.
        if (!gotText && buffer.empty()) break;
        if (entry == 0 && buffer.size() >= 3 &&
            static_cast<unsigned char>(buffer[0]) == 0xEF &&
            static_cast<unsigned char>(buffer[1]) == 0xBB &&
            static_cast<unsigned char>(buffer[2]) == 0xBF) {
            buffer.erase(0, 3);
        }
        const size_t num = static_cast<size_t>(parsed);
        if (num >= txt_data.size()) txt_data.resize(num + 1);
        txt_data[num] = buffer;
        ++entry;
        if (f.eof()) break;
    }
    debug << "loadTxtData: complete; entries=" << entry << " bad=" << f.bad() << "\n";
    return !f.bad();
}
