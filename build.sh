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

# ── Starter themes (assets/themes) ────────────────────────────────────────────────────────────
# The shipped themes live in data/themes -- the single source of truth, editable in-game like any
# other theme. The game installs them on first run by reading assets/themes (see theme.h
# STARTER_THEME_FILES / seedStarterThemes), because assets/ is the only content directory that also
# reaches the APK. Mirror exactly the files that list names. GENERATED + gitignored: never hand-edit
# assets/themes, and never let the two lists drift -- a missing file is warned about, loudly.
STARTER_SRC="data/themes"
STARTER_DEST="assets/themes"
mkdir -p "$STARTER_DEST"
rm -f "${STARTER_DEST:?}"/*.json
starter_count=0
while read -r themeFile; do
    [[ -z "$themeFile" ]] && continue
    if [[ -f "$STARTER_SRC/$themeFile" ]]; then
        cp -f "$STARTER_SRC/$themeFile" "$STARTER_DEST/$themeFile"
        starter_count=$((starter_count + 1))
    else
        echo "warning: starter theme '$STARTER_SRC/$themeFile' is missing -- it will NOT ship." >&2
        echo "         Fix the file, or drop it from STARTER_THEME_FILES in src/theme.h." >&2
    fi
done < <(sed -n '/STARTER_THEME_FILES\[\] *= *{/,/};/p' src/theme.h | grep -oE '"[^"]+\.json"' | tr -d '"')
echo "Starter themes -> $STARTER_DEST/ ($starter_count shipped)"
