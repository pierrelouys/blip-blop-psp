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
    debug << "loadTxtData: enter path=" << file << "\n";
    std::ifstream f(file);
    debug << "loadTxtData: open returned is_open=" << f.is_open()
          << " good=" << f.good() << "\n";
    if (!f.is_open()) {
        debug << "loadTxtData: FAILED to open " << file << "\n";
        return false;
    }

    std::string buffer;
    size_t rowsLoaded = 0;
    while (true) {
        std::getline(f, buffer, '^');

        if (f.eof()) {
            break;
        }

        int num = std::stoi(buffer);
        std::getline(f, buffer, '\n');

        if (num >= txt_data.size()) {
            txt_data.resize(num + 1);
        }
        txt_data[num] = buffer;
        ++rowsLoaded;
        if ((rowsLoaded % 100) == 0)
            debug << "loadTxtData: rows=" << rowsLoaded << " currentIndex=" << num << "\n";
    }

    debug << "loadTxtData: success rows=" << rowsLoaded << " vectorSize=" << txt_data.size() << "\n";
    return true;
}
