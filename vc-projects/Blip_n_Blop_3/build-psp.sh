#!/usr/bin/env sh
set -eu

if ! command -v psp-cmake >/dev/null 2>&1; then
  echo "psp-cmake was not found. Install PSPDEV and add its bin directory to PATH." >&2
  exit 1
fi

psp-pacman -Sy --noconfirm
psp-pacman -S --needed --noconfirm sdl2 sdl2-mixer
psp-cmake -S . -B build-psp -DCMAKE_BUILD_TYPE=Release
cmake --build build-psp --parallel

# The attached SDL2 PSP examples keep files outside EBOOT.PBP and load them
# with relative paths from the launch directory. Stage data/ beside the PBP.
if [ -d data ]; then
  rm -rf build-psp/data
  cp -R data build-psp/data
  printf 'Staged resources: %s\n' "$(pwd)/build-psp/data"
else
  printf 'WARNING: ./data was not found. Put the original data/ directory beside EBOOT.PBP before launching.\n' >&2
fi

printf '\nBuild output folder: %s\n' "$(pwd)/build-psp"
printf 'Copy the contents of build-psp/ (EBOOT.PBP and data/) to ms0:/PSP/GAME/BlipBlop/.\n'
