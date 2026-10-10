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
    debug << "TXTDATA T01: entered; path=" << file << "\n";
    std::ifstream f(file, std::ios::in | std::ios::binary);
    debug << "TXTDATA T02: ifstream constructor returned; is_open=" << f.is_open() << "\n";
    if (!f.is_open()) {
        debug << "TXTDATA T03: open failed\n";
        return false;
    }

    std::string buffer;
    size_t recordCount = 0;
    while (true) {
        debug << "TXTDATA T04: before getline(record-id); record=" << recordCount << "\n";
        std::getline(f, buffer, '^');
        debug << "TXTDATA T05: after getline(record-id); eof=" << f.eof()
              << " fail=" << f.fail() << " bad=" << f.bad()
              << " chars=" << buffer.size() << "\n";
        if (f.eof()) break;
        if (!f) {
            debug << "TXTDATA T06: stream failed without EOF; aborting instead of looping\n";
            return false;
        }
        if (buffer.empty()) {
            debug << "TXTDATA T07: empty record id; aborting\n";
            return false;
        }
        char* endPtr = NULL;
        long parsed = strtol(buffer.c_str(), &endPtr, 10);
        if (endPtr == buffer.c_str() || *endPtr != '\0' || parsed < 0 || parsed > 100000) {
            debug << "TXTDATA T08: invalid/out-of-range record id; chars=" << buffer.size() << "\n";
            return false;
        }
        const size_t num = static_cast<size_t>(parsed);
        debug << "TXTDATA T09: parsed record id=" << num << "; before getline(text)\n";
        std::getline(f, buffer, '\n');
        debug << "TXTDATA T10: after getline(text); eof=" << f.eof()
              << " fail=" << f.fail() << " bad=" << f.bad()
              << " chars=" << buffer.size() << "\n";
        if (f.bad() || (f.fail() && !f.eof())) {
            debug << "TXTDATA T11: text read failed; aborting\n";
            return false;
        }
        if (num >= txt_data.size()) txt_data.resize(num + 1);
        txt_data[num] = buffer;
        ++recordCount;
        if (recordCount > 100000) {
            debug << "TXTDATA T12: record limit exceeded; aborting\n";
            return false;
        }
        if (f.eof()) break;
    }
    debug << "TXTDATA T13: completed; records=" << recordCount << "\n";
    return true;
}
