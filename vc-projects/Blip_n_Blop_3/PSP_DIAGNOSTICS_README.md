# Blip & Blop PSP-1000 diagnostic build

Read `../PSP-DIAGNOSTIC-LOGGING.md` after extracting this ZIP. This source retains a PSPDEV CMake/PBP build and instruments the next likely hang point (`FSOUND_Init` / SDL_mixer) as well as later assets/rendering/cinematics.

Build in GitHub Actions from the included `.github/workflows/psp-build.yml`. Replace the existing EBOOT on the PSP, keep the same original `data/` folder next to it, remove the previous `BlipBlop.log`, launch once, and inspect the new log.
