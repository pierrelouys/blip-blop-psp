# PSP module metadata fix

The linker stage failed with `Error, no sceModuleInfo section found` because the application source did not define PSP module metadata. The PSPDEV toolchain expects an executable module to declare `PSP_MODULE_INFO` in a translation unit.

The PSP-only block in `vc-projects/Blip_n_Blop_3/blip_n_blop_3.cpp` now includes `<pspmoduleinfo.h>` and declares `PSP_MODULE_INFO(BlipBlop3, PSP_MODULE_USER, 1, 0);`. It is guarded by `BLIP_PSP`, so desktop builds do not depend on PSPSDK headers.

The GitHub Actions workflow also applies this source change idempotently before building. This addresses the reported missing-section error; it does not guarantee the next build will be free of other compile/link/runtime issues. The original game data assets are still required for a playable build.


## Follow-up: missing NID section during post-link fixup

The next CI run reported `Error, no nid section found`. This is a different
problem from missing module metadata. The port's CMake had enabled
`-ffunction-sections`, `-fdata-sections`, and `-Wl,--gc-sections`, which are not
part of PSPSDK's normal CMake setup and can discard PSP import/NID sections before
`psp-fixup-imports` runs. The PSP build no longer enables those flags. The CI
workflow also removes these flags from the checked-out CMake file before building,
so updating only the workflow is sufficient to test the fix.
