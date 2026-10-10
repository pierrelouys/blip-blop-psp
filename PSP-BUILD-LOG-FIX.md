# PSP build log follow-up

## Shell failure after EBOOT.PBP creation

The workflow passed a multiline command to `sh -c '...'`. One comment inside
that single-quoted argument contained `game's`, which terminated the outer
shell quote early. The image build could finish and create `EBOOT.PBP`, but the
runner shell then reported `unexpected EOF while looking for matching '` and
returned exit code 2. The workflow now feeds the container script to `sh -eu`
through a quoted heredoc delimiter (`PSP_BUILD`), so apostrophes in comments or
commands cannot terminate an enclosing shell string.

## `psp-fixup-imports` warning

The prior PSP CMake branch manually appended a list of PSP SDK libraries after
SDL and libm. The link completed, but `psp-fixup-imports` reported stubs out of
order. The PSP branch now follows the SDL package-discovery/link pattern in the
attached Steel Blossom PSP CMake example: `pkg_search_module` for SDL2 and
SDL2_mixer, then only `${SDL2_LIBRARIES}` and `${SDL2_MIXER_LIBRARIES}` in
`target_link_libraries`. This avoids maintaining an extra manual SDK library
order. This is a source-level correction based on the example; the warning's
resolution still needs confirmation in the next PSPDEV CI run.

## Validation

- The workflow build step is now shell-parsable and contains no quoted `sh -c`
  body.
- `build-psp.sh` remains shell syntax checked.
- No local PSPDEV toolchain is installed here, so this archive does not claim a
  new PBP build or a verified absence of `stubs out of order` warnings.
