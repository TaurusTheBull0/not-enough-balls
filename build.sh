#!/usr/bin/env bash
# Build "Not Enough Balls" on Linux. Produces ./NotEnoughBalls in the repo root.
#
#   ./build.sh                # release build (-O2)
#   OPT='-g -O0' ./build.sh   # debug build
#
# Requires a C++17 g++ and raylib (Arch: sudo pacman -S raylib).
set -euo pipefail

# Always operate from the repo root (this script's directory), whatever the CWD.
cd "$(dirname "$(readlink -f "$0")")"

OPT="${OPT:--O2}"

# ── Desktop build ─────────────────────────────────────────────────────────────────────────────
# Resolve raylib's compile/link flags (prefer pkg-config; fall back to a bare -lraylib).
if pkg-config --exists raylib 2>/dev/null; then
    RAYLIB_FLAGS="$(pkg-config --cflags --libs raylib)"
    echo "Using raylib $(pkg-config --modversion raylib) (via pkg-config)."
else
    echo "warning: pkg-config can't see raylib; assuming a system install (-lraylib)." >&2
    echo "         If linking fails, install raylib:  sudo pacman -S raylib" >&2
    RAYLIB_FLAGS="-lraylib"
fi

echo "Building ./NotEnoughBalls ($OPT)..."
# Word-splitting of $RAYLIB_FLAGS / $OPT and globbing of src/*.cpp are intentional.
# shellcheck disable=SC2086
g++ -std=c++17 $OPT -o NotEnoughBalls src/*.cpp $RAYLIB_FLAGS -lGL -lm -lpthread -ldl -lrt -lX11
echo "Done -> ./NotEnoughBalls"
