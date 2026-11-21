#pragma once

// Per-second frame cost accounting.
//
// The frame is a state machine: at any instant exactly one bucket is "current"
// and every microsecond of wall time is credited to it, so the buckets always
// add up to the total. Code marks a region with BBPerfScope; leaving the scope
// returns to the enclosing bucket (scopes nest). Anything not covered by a
// scope lands in `other`.
//
// Audio thread: SDL_mixer decodes music and mixes channels on its own thread,
// which preempts the game thread. The thread's kernel run-clock is sampled at
// every bucket change; the audio CPU time that elapsed inside a region is moved
// out of that region's bucket into `audio_synth`, so nothing is counted twice.

enum BBPerfBucket {
    BBP_OTHER = 0,    // everything not covered below
    BBP_MOVE,         // entity / world update, scroll logic
    BBP_DISP,         // event dispatch (spawn / wake-up of level events)
    BBP_COLL,         // collision tests
    BBP_SOUND,        // game-side sound / music requests (excl. mixer calls)
    BBP_INPUT,        // controller / event polling
    BBP_BG,           // scrolling background composite
    BBP_BLIT,         // sprites, HUD, text drawn into the back surface
    BBP_RPG,          // dialogue scene logic and drawing
    BBP_UPLOAD,       // back surface -> VRAM texture copy + cache flush
    BBP_DRAW,         // GU command build + wait for the GE to finish
    BBP_PRESENT,      // buffer swap
    BBP_SLEEP,        // blocked waiting for vblank
    BBP_LOG,          // diagnostics: file writes, stats gathering, on-screen text
    BBP_AUDIO_SYNC,   // game thread inside SDL_mixer API calls
    BBP_AUDIO_SYNTH,  // audio thread CPU (channel mixing) + music feeder thread
    BBP_COUNT
};

extern bool g_bbPerfActive;
extern unsigned int g_bbPerfBlits;
extern unsigned int g_bbPerfBlitPx;

// Start / stop a measurement session (level loop). Cheap no-ops when inactive.
void BB_PerfBegin();
void BB_PerfEnd();

// Switch the current bucket, returns the previous one.
int BB_PerfSwitch(int bucket);

// One game update step ("tic") was executed.
void BB_PerfTick();

// One frame was presented. Emits the per-second line when a second has passed.
void BB_PerfFrame();

// Called from the SDL_mixer post-mix hook (audio thread) to learn its thread id.
void BB_PerfNoteAudioThread();
// The hardware-MP3 feeder thread does audio work too (file reads, Media Engine
// hand-off, ring copy): its run time is counted with the audio thread. 0 clears it.
void BB_PerfNoteMusicThread(int tid);

inline void BB_PerfBlit(int w, int h) {
    if (g_bbPerfActive && w > 0 && h > 0) {
        ++g_bbPerfBlits;
        g_bbPerfBlitPx += static_cast<unsigned int>(w) * static_cast<unsigned int>(h);
    }
}

class BBPerfScope {
   public:
    explicit BBPerfScope(int bucket) : prev_(-1) {
        if (g_bbPerfActive) prev_ = BB_PerfSwitch(bucket);
    }
    ~BBPerfScope() {
        if (prev_ >= 0 && g_bbPerfActive) BB_PerfSwitch(prev_);
    }

   private:
    BBPerfScope(const BBPerfScope&);
    BBPerfScope& operator=(const BBPerfScope&);
    int prev_;
};
