# PSP link-order diagnostics

The current Makefile uses PSPSDK's `$(PSPSDK)/lib/build.mak` packaging/link rules.
The PSP linker driver must be `psp-gcc`, not `psp-g++`: GCC's C++ driver automatically
adds `-lstdc++` to the link, and a second implicit copy can land after the explicitly
ordered PSP import libraries. This can cause `psp-fixup-imports` to report `stubs out
of order` even though the printed `LIBS` variable appears ordered. The build now adds
`-lstdc++` exactly once explicitly, before the PSP system-library group.

Build from `vc-projects/Blip_n_Blop_3` with:

```sh
make -f Makefile.psp clean
make -f Makefile.psp psp-link-info EBOOT.PBP
```

Inspect the emitted `psp-gcc` command. The final explicit libraries must have the
shape `... SDL/codec libs ... -lstdc++ -lm ... PSP system libs ...`; there must not be
a `psp-g++` link-driver invocation. PSPSDK's C driver still adds its regular runtime
libraries through its specs, as it does in normal `build.mak` projects.

The build wrapper refuses to accept EBOOTs if `psp-fixup-imports` reports stubs out
of order, unmatched NIDs, invalid stub addresses, or missing import/module metadata.
If the warning persists with this driver fix, retain the complete link command and run
`psp-fixup-imports -v blipblop.elf`; further diagnosis should identify the exact
interleaved import blocks rather than trying arbitrary library reorderings.
