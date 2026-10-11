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
#include "bb_diag.h"

std::vector<std::string> txt_data;
static std::string loadedTxtPath;

bool loadTxtData(const char* file) {
    std::ifstream f(file);
    if (!f.is_open()) {
        BB_AssetEvent("FAIL", "text-database", file, -1,
                      BB_AssetFileSize(file), "could not open text database");
        return false;
    }

    unsigned long long oldBytes = 0;
    for (std::size_t i = 0; i < txt_data.size(); ++i) oldBytes += txt_data[i].capacity() + 1ULL;
    if (!txt_data.empty()) {
        BB_AssetEvent("UNLOAD", "text-database", loadedTxtPath.empty() ? "(previous text database)" : loadedTxtPath.c_str(),
                      static_cast<long long>(oldBytes), -1,
                      "previous text strings replaced; capacity estimate includes terminators");
        txt_data.clear();
        txt_data.shrink_to_fit();
    }

    std::string buffer;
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
    }

    unsigned long long resident = 0;
    for (std::size_t i = 0; i < txt_data.size(); ++i) resident += txt_data[i].capacity() + 1ULL;
    loadedTxtPath = file ? file : "";
    BB_AssetEvent("LOAD", "text-database", loadedTxtPath.c_str(), static_cast<long long>(resident),
                  BB_AssetFileSize(file), "estimated string capacities; vector/map overhead excluded");
    return true;
}

void releaseTxtData() {
    unsigned long long resident = 0;
    for (std::size_t i = 0; i < txt_data.size(); ++i) resident += txt_data[i].capacity() + 1ULL;
    if (!txt_data.empty())
        BB_AssetEvent("UNLOAD", "text-database", loadedTxtPath.empty() ? "(text database)" : loadedTxtPath.c_str(),
                      static_cast<long long>(resident), -1,
                      "text database released at application shutdown; string-capacity estimate");
    txt_data.clear();
    txt_data.shrink_to_fit();
    loadedTxtPath.clear();
}
