#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

// P8I version 2 stores the *physical* (9/16) dimensions in its ordinary
// header, then this 5-byte extension immediately before the 768-byte palette:
// original width (LE u16), original height (LE u16), source LGX version (u8).
// The original dimensions let the simulation retain exact world-space bounds.
inline bool PSPReadP8ILogicalSize(const void* blob, std::size_t size,
                                  int* width, int* height, int* sourceVersion = 0) {
    if (!blob || size < 15 || !width || !height) return false;
    const unsigned char* bytes = static_cast<const unsigned char*>(blob);
    if (bytes[0] != 'P' || bytes[1] != '8' || bytes[2] != 'I' || bytes[3] != 2)
        return false;
    uint16_t w = 0, h = 0;
    std::memcpy(&w, bytes + 10, sizeof(w));
    std::memcpy(&h, bytes + 12, sizeof(h));
    if (w == 0 || h == 0 || bytes[14] > 1) return false;
    *width = static_cast<int>(w);
    *height = static_cast<int>(h);
    if (sourceVersion) *sourceVersion = bytes[14];
    return true;
}
