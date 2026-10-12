#pragma once

#include <string>

// On PSP, art/font banks must be converted before launch because render
// coordinates and asset pixels are both scaled to 9/16. Resolve all data/
// graphics/font bank paths to the converted mirror; do not silently fall back
// to full-size art, which would draw at the wrong size on a 360x270 target.
inline std::string PSPResolveAssetPath(const char* input) {
    const std::string original = input ? input : "";
#if defined(__PSP__)
    std::string normalized = original;
    for (std::string::iterator it = normalized.begin(); it != normalized.end(); ++it)
        if (*it == '\\') *it = '/';
    if (normalized.compare(0, 5, "data/") == 0)
        return "data_psp/" + normalized.substr(5);
#endif
    return original;
}
