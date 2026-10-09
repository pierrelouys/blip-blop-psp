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
printf '\nBuilt: %s\n' "$(pwd)/build-psp/EBOOT.PBP"
printf 'Copy EBOOT.PBP and the original data/ directory to ms0:/PSP/GAME/BlipBlop/.\n'
