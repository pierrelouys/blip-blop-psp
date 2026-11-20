#!/usr/bin/env bash
# PSP build, always using every available core.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
JOBS="${JOBS:-$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1)}"
export CMAKE_BUILD_PARALLEL_LEVEL="$JOBS"
[[ -f build/CMakeCache.txt ]] || psp-cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$JOBS"
