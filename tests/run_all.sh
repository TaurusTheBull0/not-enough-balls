#!/usr/bin/env bash
# Build + run every regression harness from the repo root. Binaries go to build/ (gitignored).
#   tests/run_all.sh          # the raylib-free harnesses (physics unit + audits, theme and title audits)
#   tests/run_all.sh --ui     # + the ui_smoke screenshot harness (needs raylib and a display)
# Exit code 0 = everything clean.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/.."
CXX="${CXX:-g++}"
FLAGS="-std=c++17 -O2 -Wall -Wextra -Isrc"
mkdir -p build

echo "== raylib boundary (every module that must compile without raylib)"
$CXX -std=c++17 -fsyntax-only -Wall -Wextra -Isrc \
    src/settings.cpp src/export_log.cpp src/game_log.cpp src/theme.cpp src/gameplay.cpp \
    src/game.cpp src/physics.cpp src/app.cpp src/title_mark.cpp

echo "== docs/paper/figdata.cpp (the paper's figure data must still build against the engine)"
$CXX $FLAGS -fsyntax-only docs/paper/figdata.cpp

echo "== physics_audit"
$CXX $FLAGS src/physics.cpp src/game_log.cpp tests/physics_audit.cpp -o build/physics_audit
build/physics_audit --unit
build/physics_audit --audit tests/fixtures/*.json

echo "== volley_stats (engine work counters)"
$CXX $FLAGS src/physics.cpp src/game.cpp src/game_log.cpp tests/volley_stats.cpp -o build/volley_stats
build/volley_stats --every 0 tests/fixtures/not_enough_balls_game_3.json

echo "== sim_oracle (the engine must match an independent per-ball simulation bit for bit)"
$CXX $FLAGS -DNEB_SIM_CHECKS src/physics.cpp src/game.cpp src/game_log.cpp tests/sim_oracle.cpp -o build/sim_oracle
build/sim_oracle --tol 0 --dt 0.025 --max-report 3 tests/fixtures/*.json       # frame-stepped at the old sprint step
build/sim_oracle --tol 0 --dt 50 --max-report 3 tests/fixtures/*.json          # windows of several board crossings
build/sim_oracle --tol 0 --engine sprint --max-report 3 tests/fixtures/*.json  # one call per volley
build/sim_oracle --tol 0 --engine sprint --budget 97 --max-report 3 tests/fixtures/*.json   # cut + resume

echo "== theme_audit"
$CXX $FLAGS src/theme.cpp tests/theme_audit.cpp -o build/theme_audit
build/theme_audit

echo "== title_audit (the menu title's rasters against its design, and its animation)"
$CXX $FLAGS src/title_mark.cpp tests/title_audit.cpp -o build/title_audit
build/title_audit

if [[ "${1:-}" == "--ui" ]]; then
    echo "== ui_smoke (screenshots land in the CWD as ui_smoke_*.png)"
    # shellcheck disable=SC2046
    $CXX $FLAGS $(ls src/*.cpp | grep -v '/main.cpp') tests/ui_smoke.cpp \
        $(pkg-config --cflags --libs raylib) -lGL -lm -lpthread -ldl -lrt -lX11 -o build/ui_smoke
    build/ui_smoke /tmp/not_enough_balls_ui_smoke
fi
echo "all harnesses clean"
