#ifndef PSP_SYSTEM_H
#define PSP_SYSTEM_H

// PSP system services: HOME-button exit callback + Sony on-screen keyboard.
// On non-PSP builds everything here compiles to harmless no-ops.

#if defined(__PSP__)

// Registers the exit callback (HOME button -> "Exit Game"). Call once at
// startup, before anything else. The callback sets app_killed so the game
// unwinds normally (hi-scores + config saved); if the game has not exited
// within a few seconds it forces sceKernelExitGame().
void PspSystemInit();

// Starts the Sony OSK for a hi-score name. Returns false if it could not start.
bool PspOskStart(const char* title);

// True while the OSK is on screen / being shut down.
bool PspOskActive();

// Drives the OSK. Called from Graphics::Flip() after the GE has finished the
// frame and before the buffer swap (the OSK draws over the current frame).
void PspOskPump();

// Copies the typed name (ASCII, upper-case, trimmed to maxLen chars) into out.
// Returns false if cancelled or empty (out is then left untouched).
bool PspOskGetResult(char* out, int maxLen);

#else

inline void PspSystemInit() {}
inline bool PspOskActive() { return false; }
inline void PspOskPump() {}

#endif

#endif
