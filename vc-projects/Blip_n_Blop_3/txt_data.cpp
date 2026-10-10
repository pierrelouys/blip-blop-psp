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
    debug << "loadTxtData: entering; file=" << file << "\n";
    debug << "loadTxtData: ifstream constructor/open begin\n";
    std::ifstream f(file);
    debug << "loadTxtData: ifstream constructor/open returned; is_open=" << f.is_open() << "\n";

    if (!f.is_open()) {
        return false;
    }

    std::string buffer;
    std::size_t recordsSeen = 0;
    while (true) {
        debug << "loadTxtData: getline delimiter '^' begin record=" << recordsSeen << "\n";
        std::getline(f, buffer, '^');
        debug << "loadTxtData: getline delimiter '^' returned record=" << recordsSeen
              << ", bytes=" << buffer.size() << ", eof=" << f.eof() << "\n";

        if (f.eof()) {
            break;
        }

        debug << "loadTxtData: stoi begin record=" << recordsSeen << " token='" << buffer << "'\n";
        int num = std::stoi(buffer);
        debug << "loadTxtData: stoi returned record=" << recordsSeen << " id=" << num << "\n";
        debug << "loadTxtData: getline newline begin record=" << recordsSeen << "\n";
        std::getline(f, buffer, '\n');
        debug << "loadTxtData: getline newline returned record=" << recordsSeen
              << ", text bytes=" << buffer.size() << "\n";

        if (num >= static_cast<int>(txt_data.size())) {
            debug << "loadTxtData: resize begin new_size=" << (num + 1) << "\n";
            txt_data.resize(num + 1);
            debug << "loadTxtData: resize returned size=" << txt_data.size() << "\n";
        }
        txt_data[num] = buffer;
        ++recordsSeen;
        if (recordsSeen <= 3 || recordsSeen % 64 == 0) {
            debug << "loadTxtData: stored record count=" << recordsSeen << " id=" << num << "\n";
        }
    }

    return true;
}
