# PSP high-score I/O startup workaround

The PSP startup trace stops at `hi_scores.load("data/bb.scr")`. The game has
already called `hi_scores.init()`, which populates a valid default table.

For `BLIP_PSP` only, this build bypasses the legacy high-score file read and
retains those defaults. It also bypasses high-score saving for PSP while this
workaround is enabled, so it will not overwrite the user's existing `bb.scr`
with a default/session-only table. Desktop builds continue to load and save
high scores as before.

This is a targeted workaround to get startup past the observed boundary. It
does not claim to diagnose why the legacy PSP read path stopped progressing;
high-score persistence on PSP is temporarily disabled.
