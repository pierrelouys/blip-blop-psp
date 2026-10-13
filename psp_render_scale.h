#pragma once

// The game simulation and level data remain in their historical 640x480
// coordinate system. PSP render targets and prepared art use a 9/16 scale,
// which is exactly 360x270 (4:3) and leaves a 60px/1px border on a 480x272 PSP.
#if defined(__PSP__)
inline int PSPScaleCoord(int value) {
    const int numerator = value * 9;
    return numerator >= 0 ? (numerator + 8) / 16 : (numerator - 8) / 16;
}
inline int PSPScaleExtent(int value) {
    return PSPScaleCoord(value);
}
#else
inline int PSPScaleCoord(int value) { return value; }
inline int PSPScaleExtent(int value) { return value; }
#endif
