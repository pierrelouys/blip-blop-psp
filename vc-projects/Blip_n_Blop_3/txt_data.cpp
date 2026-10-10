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
#include <errno.h>
#include <string.h>
#include <fstream>

#include "ben_debug.h"

std::vector<std::string> txt_data;

bool loadTxtData(const char* file) {
    debug << "loadTxtData: opening " << file << "\n";
    std::ifstream f(file.c_str(), std::ios::in | std::ios::binary);
    if (!f.is_open()) {
        debug << "loadTxtData: open failed\n";
        return false;
    }
    debug << "loadTxtData: open succeeded; parsing records\n";

    std::string number;
    std::string text;
    unsigned long record = 0;
    while (std::getline(f, number, '^')) {
        if (number.empty()) {
            // Ignore a final empty field, but don't spin on stream errors.
            if (f.eof()) break;
            debug << "loadTxtData: empty record index at record " << record << "\n";
            return false;
        }
        char *end = NULL;
        errno = 0;
        long num = strtol(number.c_str(), &end, 10);
        if (errno != 0 || end == number.c_str() || *end != '\0' || num < 0 || num > 100000) {
            debug << "loadTxtData: invalid record index at record " << record << "\n";
            return false;
        }
        if (!std::getline(f, text, '\n')) {
            // A trailing index without text is malformed rather than a reason to loop.
            debug << "loadTxtData: missing text for record " << record << "\n";
            return false;
        }
        if (num >= static_cast<long>(txt_data.size()))
            txt_data.resize(static_cast<size_t>(num) + 1);
        txt_data[static_cast<size_t>(num)] = text;
        ++record;
    }
    if (f.bad()) {
        debug << "loadTxtData: stream I/O error after " << record << " records\n";
        return false;
    }
    debug << "loadTxtData: parsed " << record << " records\n";
    return true;
}
