/******************************************************************
 * TxtData.cpp - text data loading
 ******************************************************************/

#define TXT_DATA_CPP

#include "txt_data.h"

#include <stdlib.h>
#include <string.h>
#include <fstream>
#include "ben_debug.h"

#ifdef BLIP_PSP
#include <fcntl.h>
#include <sys/types.h>
#include <unistd.h>
#ifndef O_BINARY
#define O_BINARY 0
#endif
#endif

std::vector<std::string> txt_data;

bool loadTxtData(const char* file) {
#ifdef BLIP_PSP
    // Follow the working Wolf4SDL-PSP approach: libc/POSIX open/read/close,
    // not direct sceIoOpen and not C++ ifstream file opening.
    debug << "loadTxtData: about to POSIX open(O_RDONLY|O_BINARY) path=" << file << "\n";
    const int fd = ::open(file, O_RDONLY | O_BINARY);
    debug << "loadTxtData: POSIX open returned fd=" << fd << "\n";
    if (fd < 0) return false;

    std::string contents;
    char chunk[4096];
    bool readOk = true;
    for (;;) {
        const ssize_t got = ::read(fd, chunk, sizeof(chunk));
        if (got < 0) {
            debug << "loadTxtData: POSIX read failed; stopping load\n";
            readOk = false;
            break;
        }
        if (got == 0) break;
        // A text table should be small; reject a wrong-path/unbounded read.
        if (contents.size() + static_cast<size_t>(got) > 8u * 1024u * 1024u) {
            debug << "loadTxtData: text file exceeds 8 MiB safety bound\n";
            readOk = false;
            break;
        }
        contents.append(chunk, static_cast<size_t>(got));
    }
    const int closeResult = ::close(fd);
    debug << "loadTxtData: POSIX close returned=" << closeResult
          << "; bytes=" << contents.size() << " read_ok=" << readOk << "\n";
    if (!readOk || closeResult != 0) return false;

    // Strip UTF-8 BOM and handle CRLF, without invoking ifstream's file opener.
    if (contents.size() >= 3 &&
        static_cast<unsigned char>(contents[0]) == 0xEF &&
        static_cast<unsigned char>(contents[1]) == 0xBB &&
        static_cast<unsigned char>(contents[2]) == 0xBF) {
        contents.erase(0, 3);
    }

    size_t cursor = 0;
    unsigned long entry = 0;
    while (cursor < contents.size()) {
        const size_t caret = contents.find('^', cursor);
        if (caret == std::string::npos) {
            bool onlyTrailingWhitespace = true;
            for (size_t i = cursor; i < contents.size(); ++i) {
                const char c = contents[i];
                if (c != '\r' && c != '\n' && c != ' ' && c != '\t') {
                    onlyTrailingWhitespace = false;
                    break;
                }
            }
            if (onlyTrailingWhitespace) break;
            debug << "loadTxtData: missing ^ delimiter at byte=" << cursor << "\n";
            return false;
        }

        const std::string number = contents.substr(cursor, caret - cursor);
        if (number.empty()) {
            debug << "loadTxtData: empty entry number at row=" << entry << "\n";
            return false;
        }
        char* end = NULL;
        const long parsed = strtol(number.c_str(), &end, 10);
        while (end && (*end == ' ' || *end == '\t' || *end == '\r')) ++end;
        if (end == number.c_str() || !end || *end != '\0' || parsed < 0 || parsed > 100000) {
            debug << "loadTxtData: invalid entry number at row=" << entry << "\n";
            return false;
        }

        const size_t textStart = caret + 1;
        const size_t newline = contents.find('\n', textStart);
        const size_t textEnd = newline == std::string::npos ? contents.size() : newline;
        std::string text = contents.substr(textStart, textEnd - textStart);
        if (!text.empty() && text.back() == '\r') text.pop_back();

        const size_t index = static_cast<size_t>(parsed);
        if (index >= txt_data.size()) txt_data.resize(index + 1);
        txt_data[index] = text;
        ++entry;
        if (newline == std::string::npos) break;
        cursor = newline + 1;
    }
    debug << "loadTxtData: POSIX load complete; entries=" << entry << "\n";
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
        if (num >= static_cast<int>(txt_data.size())) txt_data.resize(num + 1);
        txt_data[num] = buffer;
    }
    return true;
#endif
}
