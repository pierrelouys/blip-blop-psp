# PSP high-score file I/O status

This build restores the original `hi_scores.load("data/bb.scr")` and
`hi_scores.save("data/bb.scr")` calls on PSP. There is no high-score bypass in
this version. The startup investigation now checks the working directory and
uses PSPSDK-native file I/O for the first text bank (`data/uk.dat` / `data/fr.dat`).
