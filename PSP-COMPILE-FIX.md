# PSP-1000 compile fix (legacy FMOD header)

The first PSPDEV build failed before reaching the game code because the 2001-era `fmod.h` only defined `_cdecl` and `_stdcall` for Linux and Windows GCC. PSP GCC defines neither platform condition, so `F_API` expanded to an unknown `_stdcall` token and produced hundreds of cascading declaration errors.

The fix adds `BLIP_PSP` and `__PSP__` to the header's GCC calling-convention compatibility condition. `F_API` then expands to an empty `_stdcall` macro on PSP, which is correct for this SDL2_mixer compatibility layer. The corrected header passes a host C++ compile smoke test with `BLIP_PSP` defined.

The workflow also applies this one-line compatibility fix to the checked-out source before compiling, so the CI check works even if you update only `.github/workflows/psp-build.yml`. The actual source header in this archive is fixed too.

The workflow's next run may reveal further compiler errors; each new first error should be addressed in order. This package is not represented as a tested EBOOT: the original game `data/` assets are not present in the uploaded source archive, and a successful compile has not yet been run here with PSPDEV.
