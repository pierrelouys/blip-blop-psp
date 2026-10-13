#pragma once

#include <cstdint>

#if defined(__PSP__)
#include <pspkernel.h>

// PSP system time is returned in microseconds. Match SDL_GetTicks' millisecond
// and 32-bit wrap semantics so the existing timer/countdown logic is unchanged.
static inline std::uint32_t PlatformTicksMs() {
    return static_cast<std::uint32_t>(sceKernelGetSystemTimeWide() / 1000ULL);
}

// sceKernelDelayThread takes microseconds in a SceUInt. Split unusually long
// waits so multiplication cannot overflow; the game currently uses short waits.
static inline void PlatformDelayMs(std::uint32_t milliseconds) {
    // Keep each chunk comfortably inside the unsigned microsecond argument.
    constexpr std::uint32_t maxChunkMs = 4'000'000u;
    while (milliseconds != 0) {
        const std::uint32_t chunkMs = milliseconds > maxChunkMs
            ? maxChunkMs : milliseconds;
        sceKernelDelayThread(chunkMs * 1000u);
        milliseconds -= chunkMs;
    }
}
#else
#include <SDL2/SDL.h>

static inline std::uint32_t PlatformTicksMs() {
    return static_cast<std::uint32_t>(SDL_GetTicks());
}

static inline void PlatformDelayMs(std::uint32_t milliseconds) {
    SDL_Delay(milliseconds);
}
#endif
