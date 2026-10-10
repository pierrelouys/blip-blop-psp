# PSP high-score I/O startup workaround

The startup trace reaches the attempt to load `data/bb.scr` and then stops. `hi_scores.init()` runs immediately before that call and has already populated the default high-score table.

For `BLIP_PSP` builds, this patch skips reading the legacy high-score file and retains the defaults. It also skips saving high scores on PSP, so a shutdown cannot overwrite the existing file with defaults or session-only values. Desktop builds keep the original load/save behavior.

This is a targeted workaround for startup; it does not claim to identify the underlying cause of the PSP file-I/O hang. High-score persistence is temporarily disabled on PSP.
