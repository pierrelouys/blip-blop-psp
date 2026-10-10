#!/usr/bin/env sh
set -eu

if ! command -v psp-config >/dev/null 2>&1 || ! command -v psp-pkg-config >/dev/null 2>&1; then
  echo "PSPDEV was not found. Install PSPDEV and add its bin directory to PATH." >&2
  exit 1
fi

psp-pacman -Sy --noconfirm
psp-pacman -S --needed --noconfirm sdl2 sdl2-mixer

# Use PSPSDK's build.mak-based link path, not the disabled CMake PSP branch.
make -f Makefile.psp clean
if ! make -f Makefile.psp psp-link-info EBOOT.PBP > build-psp.log 2>&1; then
  cat build-psp.log
  exit 1
fi
cat build-psp.log
if grep -Eiq 'stubs out of order|could not fixup imports|unmatched NIDs|invalid stub address|no nid section|no sceModuleInfo section' build-psp.log; then
  echo "Invalid PSP import/module metadata: refusing to use EBOOT.PBP." >&2
  exit 1
fi
if [ ! -s EBOOT.PBP ]; then
  echo "The build did not produce a non-empty EBOOT.PBP." >&2
  exit 1
fi
printf '\nBuilt: %s/EBOOT.PBP\n' "$(pwd)"
printf 'Copy EBOOT.PBP and the original data/ directory to ms0:/PSP/GAME/BlipBlop/.\n'
