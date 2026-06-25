#!/usr/bin/env bash
# Build (only if sources changed) and run "Not Enough Balls" from the repo root, so the
# game's relative asset/ and data/ paths resolve correctly.
set -euo pipefail

# Always operate from the repo root (this script's directory), whatever the CWD.
cd "$(dirname "$(readlink -f "$0")")"

# Rebuild when the binary is missing or any source is newer than it.
needs_build=0
if [[ ! -x ./NotEnoughBalls ]]; then
    needs_build=1
else
    for f in src/*.cpp src/*.h; do
        if [[ "$f" -nt ./NotEnoughBalls ]]; then needs_build=1; break; fi
    done
fi
if [[ "$needs_build" -eq 1 ]]; then
    ./build.sh
fi

exec ./NotEnoughBalls
