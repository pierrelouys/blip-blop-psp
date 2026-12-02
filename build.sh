#!/usr/bin/env bash
# Blip & Blop PSP build script.
#
#   ./build.sh            build EBOOT.PBP only                      -> build/EBOOT.PBP
#   ./build.sh release    build EBOOT.PBP and package BLIP_BLOP_PSP_YYYYMMDD/
#   ./build.sh all        release, then build the PSPLink PRX (same objects, one more link),
#                         stage BLIP_BLOP_PSP_PSPLINK_YYYYMMDD/ and run it through PSPLink
#   ./build.sh psplink    build and stage BLIP_BLOP_PSP_PSPLINK_YYYYMMDD/ without launching
#   ./build.sh clean      remove build output, the release folder and the PSPLink folder
#
# release, all and psplink convert data_orig/ into data/ first if data/ is missing.
# The release folder is flat: EBOOT.PBP, data/, README.md, LICENSE, THIRD_PARTY_NOTICES.md.
# The PRX is for PSPLink only; it is staged in BLIP_BLOP_PSP_PSPLINK_YYYYMMDD/ and never goes in the release.
# The game has no compile-time debug aids (file logging is a runtime option, off by default),
# so release and all build the same EBOOT.
set -euo pipefail

ROOT="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"
WHAT="${1:-psp}"
JOBS="$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1)"
BUILD="$ROOT/build"
PROJECT="BLIP_BLOP_PSP"
MAXLEN=31
STAMP="$(date +%Y%m%d)"
# Both folder names end in _YYYYMMDD and are never longer than MAXLEN; the project part is cut to fit.
NAME="${PROJECT:0:$((MAXLEN - 1 - ${#STAMP}))}_${STAMP}"
PL_SUFFIX="_PSPLINK_${STAMP}"
PL_NAME="${PROJECT:0:$((MAXLEN - ${#PL_SUFFIX}))}${PL_SUFFIX}"
RELEASE="$ROOT/$NAME"
PSPLINK_DIR="$ROOT/$PL_NAME"

say() { printf '\033[1;34m[build]\033[0m %s\n' "$*"; }
die() { printf '\033[1;31m[error]\033[0m %s\n' "$*" >&2; exit 1; }

[[ ${#NAME} -le $MAXLEN && ${#PL_NAME} -le $MAXLEN ]] || die "folder name '$NAME' or '$PL_NAME' is longer than $MAXLEN characters"

find_pspdev() {
  if [[ -z "${PSPDEV:-}" ]]; then
    local c
    for c in "${HOME:-}/pspdev" "/usr/local/pspdev" "/opt/pspdev"; do
      [[ -x "$c/bin/psp-gcc" ]] && { PSPDEV="$c"; break; }
    done
  fi
  [[ -n "${PSPDEV:-}" && -d "$PSPDEV" ]] || die "PSPDEV not found. Set it to your pspdev install."
  export PSPDEV PATH="$PSPDEV/bin:$PATH"
  command -v psp-cmake >/dev/null 2>&1 || die "psp-cmake not found in $PSPDEV/bin"
}

# configure <psplink: ON|OFF>
configure() {
  find_pspdev
  psp-cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DBB_PSPLINK="$1"
}

build_eboot() {
  configure OFF
  cmake --build "$BUILD" --target blipblop -j"$JOBS"
  [[ -s "$BUILD/EBOOT.PBP" ]] || die "$BUILD/EBOOT.PBP was not produced"
}

# PSPLink folder at the repo root: PRX, ELF and a copy of data/ (the game loads it relative to host0:/).
# Older dated PSPLink folders are deleted first.
stage_psplink() {
  rm -rf "$ROOT"/BLIP_BLOP_PSP_PSPLINK_[0-9]*
  mkdir -p "$PSPLINK_DIR"
  cp -f "$BUILD/psplink/blipblop.prx" "$PSPLINK_DIR/"
  [[ -s "$BUILD/psplink/blipblop" ]] && cp -f "$BUILD/psplink/blipblop" "$PSPLINK_DIR/blipblop.elf"
  cp -a "$ROOT/data" "$PSPLINK_DIR/data"
  say "PSPLink folder: $PSPLINK_DIR"
}

# Same configuration as the EBOOT; only the extra PRX link step is new.
build_psplink() {
  configure ON
  cmake --build "$BUILD" --target blipblop blipblop_prx -j"$JOBS"
  [[ -s "$BUILD/psplink/blipblop.prx" ]] || die "$BUILD/psplink/blipblop.prx was not produced"
  stage_psplink
}

# Converted assets: if data/ is not there, run the asset converter on data_orig/ first.
ensure_data() {
  [[ -d "$ROOT/data" ]] && return 0
  [[ -d "$ROOT/data_orig" ]] || die "Neither data/ nor data_orig/ exists. Put the original assets in data_orig/ (see README.md, Game data)."
  say "data/ not found: converting data_orig/ -> data/"
  "$ROOT/tools/convert_assets.sh" data_orig data
  [[ -d "$ROOT/data" ]] || die "Asset conversion did not produce data/"
}

package_release() {
  rm -rf "$ROOT"/BLIP_BLOP_PSP_[0-9]*
  mkdir -p "$RELEASE"
  cp -f "$BUILD/EBOOT.PBP" "$RELEASE/"
  cp -a "$ROOT/data" "$RELEASE/data"
  cp -f "$ROOT/tools/release/README.md" "$RELEASE/README.md"
  cp -f "$ROOT/tools/release/THIRD_PARTY_NOTICES.md" "$RELEASE/"
  cp -f "$ROOT/LICENSE" "$RELEASE/"
  say "Release: $RELEASE"
}

case "$WHAT" in
  psp)     build_eboot ;;
  release) ensure_data; build_eboot; package_release ;;
  all)     ensure_data; build_psplink; package_release; BB_SKIP_BUILD=1 "$ROOT/tools/psplink/run.sh" ;;
  psplink) ensure_data; build_psplink; BB_SKIP_BUILD=1 "$ROOT/tools/psplink/run.sh" --build-only ;;
  clean)   rm -rf "$BUILD" "$ROOT"/BLIP_BLOP_PSP_[0-9]* "$ROOT"/BLIP_BLOP_PSP_PSPLINK_[0-9]* ;;
  *)       echo "usage: $0 [psp|release|all|psplink|clean]" >&2; exit 2 ;;
esac
