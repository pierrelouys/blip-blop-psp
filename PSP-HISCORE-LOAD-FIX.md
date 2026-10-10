# PSP hi-score loading fix

The last reported startup checkpoint is `InitApp: about to load hi-scores file data/bb.scr`. The next operation is `HiScores::load()` in `vc-projects/Blip_n_Blop_3/hi_scores.cpp`.

Changes in this revision:
- Reworked the hi-score XOR transformation to use `uint32_t` and `memcpy`, avoiding signed left-shift overflow and accessing a `char[]` as an `int*`.
- Added checks for short reads and write failures.
- Reads the table into temporary storage and only updates the live table after the checksum validates.
- Added checkpoints inside `HiScores::load()` for open, individual record reads, checksum read, decrypt, and validation. They use the same existing `debug` stream, which maps to the PSP debug screen in `BLIP_PSP` builds.
- The save format is preserved: a host-side test confirmed the new save output matches the legacy implementation for the default score table (244-byte file), and new save/load round-trips successfully.

This is a source-level fix and diagnostic build. It has not been compiled with PSPDEV or tested on PSP hardware in this environment.
