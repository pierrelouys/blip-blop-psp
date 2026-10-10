# PSP link fix

The previous attempt still linked with `psp-g++`. That was an error: GNU `g++`
automatically links `libstdc++`, while this project's dependency closure already adds
`-lstdc++` explicitly. The extra driver-injected copy can end up after PSP import
libraries and defeat `psp-fixup-imports` ordering.

`Makefile.psp` now explicitly uses the PSPSDK-standard `psp-gcc` linker driver, ensures
`-lstdc++` is present exactly once before the system library tail, and removes explicit
`-lg`/`-lc` from that tail because the GCC driver supplies its normal runtime libraries.
The SDL/codec libraries precede one final PSP library group. CI verifies this driver
choice and still rejects a build that emits the import-fixup warnings.

This is a targeted correction based on the actual link command. It must still be
confirmed by a real PSPDEV build: if `psp-fixup-imports` continues to warn, use its
verbose output and the complete `psp-gcc` link command to identify the remaining stub
interleaving. Do not suppress the warning or publish the EBOOT as fixed.
