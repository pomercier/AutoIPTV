#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [[ -x ./autoiptv ]]; then exec ./autoiptv "$@"; fi
if [[ ! -x build/autoiptv ]]; then
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
  cmake --build build -j"$(nproc)"
fi
exec ./build/autoiptv "$@"
