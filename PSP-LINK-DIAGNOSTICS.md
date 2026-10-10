# PSP link-diagnostics

Build the PSP target from the game directory with:

```sh
make -f Makefile.psp psp-link-info EBOOT.PBP
```

`psp-link-info` prints the original `psp-pkg-config --static --libs SDL2_mixer`
closure, the flattened SDL/codec library group, and the PSP system-library group
that the link recipe puts after it. The build uses PSPSDK's own
`$(PSPSDK)/lib/build.mak` rule and `psp-g++` as the linker driver.

The build is not accepted if output contains `stubs out of order`, `could not
fixup imports`, unmatched NIDs, invalid stub addresses, or missing `.sceNid` /
module-info sections. In GitHub Actions, open `build-psp.log` from the failing job
log to see the exact linker command and dependency groups.
