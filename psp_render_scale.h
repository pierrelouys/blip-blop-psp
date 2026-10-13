#pragma once

// The game's assets and sprites keep their original 9/16 PSP scale; they are
// never stretched to the physical display. Non-stage screens use the historic
// 360x270 viewport centered on the 480x272 PSP screen. During stages, the
// viewport widens to 853 logical pixels (480 physical pixels), revealing more
// of the level horizontally. The original 480-logical-pixel stage height is
// retained; the final two physical rows extend the bottom edge instead of
// resizing the artwork vertically.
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
