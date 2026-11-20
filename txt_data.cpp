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
#include <cctype>

#include "ben_debug.h"
#include "bb_diag.h"

std::vector<std::string> txt_data;
static std::string loadedTxtPath;

#if defined(__PSP__)
namespace {
// Replace only whole, case-insensitive phrases, so words such as "space"
// in ordinary narrative text are not rewritten accidentally.
static void replaceTextPhrase(std::string& text, const char* from, const char* to) {
    if (!from || !*from) return;
    std::string needle(from);
    std::string lowerNeedle(needle.size(), '\0');
    for (std::size_t i = 0; i < needle.size(); ++i)
        lowerNeedle[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(needle[i])));

    std::size_t pos = 0;
    while (pos < text.size()) {
        std::string lowerText(text.size(), '\0');
        for (std::size_t i = 0; i < text.size(); ++i)
            lowerText[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(text[i])));
        const std::size_t hit = lowerText.find(lowerNeedle, pos);
        if (hit == std::string::npos) break;
        const std::size_t after = hit + needle.size();
        const bool leftWord = hit > 0 && std::isalnum(static_cast<unsigned char>(text[hit - 1]));
        const bool rightWord = after < text.size() && std::isalnum(static_cast<unsigned char>(text[after]));
        if (leftWord || rightWord) {
            pos = hit + 1;
            continue;
        }
        std::string replacement(to);
        if (!replacement.empty() &&
            std::isupper(static_cast<unsigned char>(text[hit]))) {
            replacement[0] = static_cast<char>(
                std::toupper(static_cast<unsigned char>(replacement[0])));
        }
        text.replace(hit, needle.size(), replacement);
        pos = hit + replacement.size();
    }
}

static std::string pspControlText(std::string text) {
    // Confirm/start, jump, cow-bomb, and cancel map to Cross/Start, Circle,
    // Square, and Circle respectively in the PSP input bridge.
    const struct { const char* from; const char* to; } replacements[] = {
        {"press any key", "press CROSS or START"},
        {"press a key", "press CROSS or START"},
        {"press the space bar", "press CIRCLE"},
        {"press space bar", "press CIRCLE"},
        {"press the space key", "press CIRCLE"},
        {"press spacebar", "press CIRCLE"},
        {"press the enter key", "press CROSS"},
        {"press the return key", "press CROSS"},
        {"press the escape key", "press START"},
        {"press the ctrl key", "press SQUARE"},
        {"press the control key", "press SQUARE"},
        {"press the alt key", "press CROSS"},
        {"press the tab key", "press SQUARE"},
        {"press enter", "press CROSS"},
        {"press return", "press CROSS"},
        {"press escape", "press START"},
        {"press esc", "press START"},
        {"press control", "press SQUARE"},
        {"press ctrl", "press SQUARE"},
        {"press alt", "press CROSS"},
        {"press space", "press CIRCLE"},
        {"press tab", "press SQUARE"},
        {"hold the space bar", "hold CIRCLE"},
        {"hold space bar", "hold CIRCLE"},
        {"hold space", "hold CIRCLE"},
        {"hit space", "press CIRCLE"},
        {"use the enter key", "use CROSS"},
        {"use the escape key", "use START"},
        {"spacebar", "CIRCLE button"},
        {"space bar", "CIRCLE button"},
        {"space key", "CIRCLE button"},
        {"enter key", "CROSS button"},
        {"return key", "CROSS button"},
        {"escape key", "START button"},
        {"esc key", "START button"},
        {"ctrl key", "SQUARE button"},
        {"control key", "SQUARE button"},
        {"alt key", "CROSS button"},
        {"tab key", "SQUARE button"},
        {"touche espace", "bouton CIRCLE"},
        {"touche entree", "bouton CROSS"},
        {"touche echap", "bouton START"},
        {"press the arrow keys", "use the D-pad"},
        {"use the arrow keys", "use the D-pad"},
        {"arrow keys", "D-pad"},
        {"direction keys", "D-pad"},
        {"appuyez sur une touche", "appuyez sur CROSS ou START"},
        {"appuyer sur une touche", "appuyez sur CROSS ou START"},
        {"appuyez sur espace", "appuyez sur CIRCLE"},
        {"appuyer sur espace", "appuyez sur CIRCLE"},
        {"appuyez sur entree", "appuyez sur CROSS"},
        {"appuyer sur entree", "appuyez sur CROSS"},
        {"appuyez sur echap", "appuyez sur START"},
        {"appuyer sur echap", "appuyez sur START"},
        {"touches directionnelles", "D-pad"},
        {"fleches directionnelles", "D-pad"},
        {"keyboard", "PSP controls"},
        {"clavier", "commandes PSP"},
    };
    for (const auto& item : replacements)
        replaceTextPhrase(text, item.from, item.to);
    return text;
}
} // namespace
#endif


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
#if defined(__PSP__)
        txt_data[num] = pspControlText(buffer);
#else
        txt_data[num] = buffer;
#endif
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
