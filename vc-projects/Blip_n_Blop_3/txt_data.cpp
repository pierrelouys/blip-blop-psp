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
    // Keep the standard file path used by the original game, but avoid
    // std::stoi exceptions on an unexpected encoding or malformed record.
    std::ifstream f(file, std::ios::in | std::ios::binary);
    if (!f.is_open()) {
        debug << "loadTxtData: cannot open " << file << "\n";
        return false;
    }

    std::string number;
    bool firstRecord = true;
    while (std::getline(f, number, '^')) {
        if (f.eof()) {
            // The original format may have no final caret after the last value.
            break;
        }

        if (firstRecord) {
            firstRecord = false;
            if (number.size() >= 3 &&
                (unsigned char)number[0] == 0xEF &&
                (unsigned char)number[1] == 0xBB &&
                (unsigned char)number[2] == 0xBF) {
                number.erase(0, 3); // UTF-8 BOM, if present
            }
        }

        char* end = NULL;
        const char* begin = number.c_str();
        long parsed = strtol(begin, &end, 10);
        while (end && *end == ' ') ++end;
        while (end && (*end == '\t' || *end == '\r')) ++end;
        if (end == begin || !end || *end != '\0' || parsed < 0 || parsed > 100000) {
            debug << "loadTxtData: invalid text id in " << file << ": [" << number << "]\n";
            return false;
        }

        std::string value;
        if (!std::getline(f, value, '\n') && value.empty()) {
            debug << "loadTxtData: missing text value for id " << parsed << " in " << file << "\n";
            return false;
        }
        if (!value.empty() && value.back() == '\r') value.pop_back();

        if ((size_t)parsed >= txt_data.size()) {
            txt_data.resize((size_t)parsed + 1);
        }
        txt_data[(size_t)parsed] = value;
    }

    if (f.bad()) {
        debug << "loadTxtData: I/O error reading " << file << "\n";
        return false;
    }

    debug << "loadTxtData: successfully loaded " << file
          << "; entries=" << txt_data.size() << "\n";
    return true;
}
