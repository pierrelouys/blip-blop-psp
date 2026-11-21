#!/usr/bin/env bash
# Converts data_orig/ into data/ at the repo root (see tools/assetconv/assetconv.cpp).
# Builds the converter on first use and whenever its source changes.
# usage: tools/convert_assets.sh [input_dir] [output_dir]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
SRC=tools/assetconv/assetconv.cpp
BIN=tools/assetconv/bin/assetconv
if [[ ! -x "$BIN" || "$SRC" -nt "$BIN" ]]; then
  mkdir -p "$(dirname "$BIN")"
  g++ -O2 -std=c++17 -pthread -o "$BIN" "$SRC"
fi
exec "$BIN" "${1:-data_orig}" "${2:-data}"
