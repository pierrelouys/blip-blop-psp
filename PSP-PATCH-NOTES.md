# PSP import-order correction (follow-up)

The latest build log still reported `stubs out of order`. Reviewing the actual
`Makefile.psp` exposed a mistake in the previous patch: it explicitly overrode
PSPSDK's `LINK.c` with `$(CXX)` (psp-g++). The static SDL2_mixer dependency list
already included `-lstdc++`, but the C++ driver adds its own standard C++ runtime
link automatically. The hidden driver-added copy occurs after the explicit
library arguments, potentially placing C++ import stubs after the PSP system
libraries even if the printed `LIBS` list appears correctly ordered.

The revised Makefile uses `$(CC)` (psp-gcc) for the final link, explicitly adds
`-lstdc++` once before the PSP system-library tail, and no longer manually puts
`-lg` and `-lc` in that tail; the C driver supplies its runtime libraries by its
normal specs. CI checks the selected link driver and continues to reject the build
if `psp-fixup-imports` emits ordering/NID warnings.

The supplied log confirms the old build emitted three `stubs out of order`
warnings and CI failed because it correctly rejected that output. This update is
not confirmed fixed until a fresh, clean PSPDEV build logs a `psp-gcc` link command
and runs import fixup without warnings. If warnings remain, capture `psp-fixup-imports
-v blipblop.elf` output before changing more library order.
