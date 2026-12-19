# AGENTS.md — Not Enough Balls

The working guide for this repository: what it is, how to build and test it, where things live, the
conventions, and the invariants that bite. The longer material lives in `docs/`:
`ARCHITECTURE.md` (modules, screens, persistence, themes, sound, platforms), `PHYSICS.md`
(the simulation and its invariants), `paper/not_enough_balls.tex` (the paper: the algorithm and its
cost, with figures; `latexmk -pdf` in `docs/paper/`), `HISTORY.md` (the bugs that shaped the physics
and the decisions that stand), and `docs/reference/` (the original Python prototype and design notes).

## What this is

A single-player ball-and-brick game in **C++17 on raylib** (5.5 or newer; developed against 6.2),
for a portrait touch-style screen (default window 800x1650, shrunk in proportion on a smaller
monitor). It builds and runs on Linux, macOS and Windows; the sources also carry `PLATFORM_ANDROID`
branches. It implements the rules of an existing mobile game (named in `README.md` and in the paper,
nowhere else; call it "the original game") with an engine of its own. The player fires a stack of `score` balls from a slingshot at a 7x9 grid of
numbered blocks; balls fly in straight lines with no gravity, every contact takes one point off a
block, the board descends a row per volley, and the game ends when a block reaches the bottom row.
The main menu also opens a History browser with replays, a Customization hub with a Theme Editor,
Settings, and (desktop only) a Debug page.

The core is a path-sharing, event-ordered simulation: a volley of thousands of balls is a handful of
shared trajectories, and outcomes do not depend on the step size. Read `docs/PHYSICS.md` before
touching `physics.*`, `ball.h` or `game.*`.

## Build, run, test

CMake (3.24 or newer) is the only build; the same commands work on Linux, macOS and Windows. Run
everything from the repo root: `assets/`, `data/` and the fixtures are reached by relative paths.

```sh
cmake -B build                              # configure once: an installed raylib, else 6.2 is downloaded and built
cmake --build build --parallel              # the game -> ./NotEnoughBalls; the harnesses -> build/
ctest --test-dir build                      # every harness, about a second (Visual Studio, Xcode: add -C Release)
cmake --build build --target screenshots    # the ui_smoke screenshot set -> build/screenshots (needs a display)
```

- `CMakeLists.txt` lists every source; add a new file there. The default build type is Release.
  A raylib built from source needs the X11 and OpenGL development headers on Linux (the README has
  the package line).
- The build is warning-free at `-Wall -Wextra` (GCC, Clang) and `/W4` (MSVC); keep it that way. CI
  (`.github/workflows/ci.yml`) builds everything and runs CTest on Linux, macOS and Windows.
- The raylib-free modules are the `neb_core` library. It is compiled with `tests/no_raylib/raylib.h`,
  an `#error`, first on its include path, so every build checks the boundary; after a core or
  persistence edit, `cmake --build build --target neb_core` is the quick check.
- CTest runs `physics_audit` (collision unit cases + a trajectory audit of every recorded round),
  `volley_stats`, `sim_oracle` (the engine must agree **bit for bit** with an independent per-ball
  simulation, in four stepping modes), `theme_audit` (palette calibration, ramp math, theme JSON, the
  store, starters) and `title_audit` (the menu title's geometry against its design, and its
  animation). The paper's figure generator (`docs/paper/figdata.cpp`) is built with them.
- After **any** change to `physics.*`, `ball.h` or `game.*`: CTest must stay clean. The oracle is
  the arbiter; if it disagrees with the engine, the engine is wrong until proven otherwise.
- After a palette or chrome change: the `screenshots` target, and eyeball the PNGs. They are
  byte-stable run to run at a given window size, so `cmp` against a saved set works, with two
  exceptions: the FPS overlay's number, and (rarely, on a busy machine) one pixel of the color
  picker's blended gradient that the GPU rounds one level differently.

## Repository layout

```
CMakeLists.txt  the build: the game, the harnesses, the CTest suite
src/            all sources, flat (module map below)
tests/          harnesses, fixtures/ (recorded games: the regression corpus), no_raylib/ (the boundary stand-in)
assets/         PNG icons (pure white on alpha), title.png (the title's "Balls"), sounds/*.ogg (Kenney CC0),
                themes/ (the shipped starters)
docs/           ARCHITECTURE, PHYSICS, HISTORY, images/ (the README's pictures), reference/, paper/
                (not_enough_balls.tex, the built PDF, and figdata.cpp, which regenerates figures/ from
                the engine and the fixtures)
.github/        the CI workflow
data/           runtime saves (live run, history store, counter, favorites, settings, user themes); not in git
exports/        exported games/themes and the desktop theme-import drop folder; not in git
build/          the CMake build tree (harness binaries, screenshots); not in git
LICENSE         MIT
```

`.gitignore` is a whitelist: a NEW root-level file or directory is ignored until it gets a
re-include line. Saves, exports, build output and anything private to one machine stay out of git
that way; do not re-include them.

## Module map

| File | Responsibility |
| --- | --- |
| `main.cpp` | window/asset/audio lifecycle and the per-frame dispatch loop; no game logic |
| `app.h/.cpp` | `Config` (tuning constants, the settings fields, the data paths); `App` = the session fields plus one state struct per screen (`menu`, `history`, `replay`, `debug`, `settings`, `hub`, `editor`, built from the reusable `ConfirmModal` and `Toast`); the active `Theme`/`Palette` come first because every `Renderer` points at them; `Scene` (a `Game` plus the `Renderer` that draws it, built by `makeScene`, torn down renderer-first); `Layout`, `FrameInput`; the new-game / restore / replay / debug / theme-editor lifecycles and the shared session helpers |
| `gameplay.h/.cpp` | aiming, speed control (fast-forward, sprint via `Game::sprintVolley`), game over, round logging; raylib-free |
| `game.h/.cpp` | the `Game`: blocks, paths, balls, the event-ordered `advanceTo`, shared-tail branching, board progression, cosmetic state, the sound-event ledger, `VolleyStats` and the event sink |
| `ball.h` | `Ball`, a playback head over a shared `Path` |
| `physics.h/.cpp` | `ballBlockCollision`, `firstBlockHit`, `computeBallPath`, `MAX_PATH_BOUNCES` |
| `Vec2D.h`, `coordinate_transform.h` | vector math + `NEB_PI`; view-to-window transforms |
| `game_log.h/.cpp` | live run log, history store, replay records, favorites, game ids, timestamps |
| `export_log.h/.cpp` | game/theme export and theme import (desktop files; Android SAF through JNI) |
| `settings.h/.cpp` | settings persistence; `SETTINGS_RANGES` is the single source of clamps and slider ranges |
| `theme.h/.cpp`, `json_util.h`, `theme_rl.h` | themes, the derived palette, ramp math, the theme store and starters; flat-JSON readers; the raylib view of the palette |
| `renderer.h/.cpp` | all in-grid drawing; raylib-free header |
| `title_mark.h/.cpp` | the main-menu title: the upper line's outlines and their exact-area rasterizer, the lower line as a picture's ink filtered to any pose, and the animation (the bounce and its trail; the lower line's rock, breath, swell and ripple) as functions of the menu clock; raylib-free |
| `ui.h`, `ui_internal.h` | the public per-screen draw functions and `Assets` (the icon textures, the title's picture and its size-keyed rasters); the helpers every page shares (header chrome, toasts, sliders, the confirm modal, the round scrubber, the scroll engine, the preview scene band) |
| `ui_widgets.cpp` | the definitions of everything `ui_internal.h` declares, plus `loadAssets`/`unloadAssets` |
| `ui_menu.cpp`, `ui_history.cpp`, `ui_debug.cpp`, `ui_settings.cpp`, `ui_overlays.cpp` | main menu (and the title mark's textures, placement and clock) + Game Over + HUD; History + Replay (and the shared round scrubber); the Debug page; Settings (table-driven rows, `applySettingsSideEffects`); the FPS / engine-stats overlays |
| `ui_hub.cpp`, `ui_editor.cpp` | the Customization hub; the Theme Editor (`EditorLayout` geometry + press / release / drag / tap handlers) |
| `sound.h/.cpp` | cue table, polyphony pools, burst limiter, master-bus soft limiter |

raylib is included only by `main.cpp`, `renderer.cpp`, `sound.cpp` and the eight `ui_*.cpp` files
(through `ui.h`/`theme_rl.h`). Everything else must compile without it, and the build fails if it
does not (`neb_core`, above).

## Conventions

- Functions and variables `camelCase`; types `PascalCase`; file-scope constants `UPPER_SNAKE_CASE`;
  `#pragma once`; spaces, not tabs.
- Portable C++17 and nothing else: no compiler extensions, no POSIX-only calls, and every file
  includes the standard headers it uses (libstdc++, libc++ and the MSVC library differ in what one
  header drags in). File streams are opened in binary mode, so a save is the same bytes everywhere.
- The name is written "Not Enough Balls"; the binary is `NotEnoughBalls`, files the game writes start
  with `not_enough_balls_`, and project macros and constants start with `NEB_`.
- **American English everywhere** (color, gray, center, canceled); no helper or explainer text in the UI.
- Random numbers only through `Game::rng` (boards) and `Game::particleRng` (cosmetics); never `std::rand`.
- Every UI color is a palette role (`const RlPalette P = toRl(app.pal)`); the HSV picker's spectrum
  is the only literal. New icon PNGs are pure white on alpha and load through `ui::loadAssets`. The
  title mark is "Not Enough" as outlines in `title_mark.cpp` over "Balls" as `assets/title.png`. Only
  that picture's alpha is used (it is the ink, in any color), so the palette's text ink tints both.
- Settings are competitively neutral only: no aiming, board or difficulty knobs of any kind.
- No musical cues; every cue is non-tonal foley plus one UI click.
- Commit messages describe the why; the harnesses are green at every commit. No co-author or
  tool-attribution trailers.

## Invariants that bite

**Simulation (`docs/PHYSICS.md` has the full list).**
- A ball's logical state is `(path, lastCollisionIndex)`; `Ball::time` is for rendering only.
  Advance to a collision by assignment, never by adding a difference to the time.
- A position is never extrapolated backward past the launch point, and a trace never starts outside
  the grid (both guards stay: a below-floor seed made balls phase through blocks).
- Group tails are seeded from the **previous** collision with `tStart`, never from the impact point;
  that is what keeps every live path bit-identical to an origin trace and the oracle tolerance-free.
- `activeBalls` is append-only inside `advanceTo` and compacted only at its end; index order is id order.
- The four corner-collision edits in `ballBlockCollision` (expanded-extent early-out, entering-only
  corner contacts, approach gates in the exact-axis regimes) must stay together.
- The wall-direction re-normalization in `firstBlockHit` moves last bits and stays.

**Session and round logging.**
- `Game` never sees `Config`; `applyGameTuning` pushes the effects settings after every `Game`
  construction and whenever a toggle changes.
- The row-shift animation keeps an observable one-frame "animating" state even when disabled (an
  epsilon duration, never an instant commit); `gameplay::maybeLogResolvedRound` logs the resolved
  round off that falling edge, and save/restore depends on it.
- Sound events accumulate in the `Game` ledger and are drained once per **frame** in `main.cpp`;
  never reset the ledger inside the simulation.
- Restore refuses a log containing `finalScore`; a fired last entry arms a one-shot auto-replay.
- Game ids come from `data/game_counter.txt`, never from scanning the store; Clear history resets it.

**UI.**
- Controls activate on **release** (a tap), never on press; a press only starts a scroll or grabs a
  drag control. Anything that activates on press steals every scroll that begins on it.
- One scroll engine (`Scroll` + the `scroll*` helpers); never clamp an offset yourself, the spring does.
- Input that changes the layout must not change what the current frame draws from (defer to the top
  of the next frame, as the hub's grid/list toggle does).
- `Renderer` holds pointers into `App` (`theme`/`pal`, or the editor's copies): assign those in place,
  never move them; construct renderers with the right pair.
- `DrawRectangleRoundedLinesEx` centers its stroke; triangles are drawn counter-clockwise; raylib's
  `PI` is a float macro, use `NEB_PI`; `export` is a keyword, the texture field is `exportIcon`.
- Every pixel size is a fraction of `ppu`, i.e. of the screen width; structural padding wants at
  least `ppu * 0.15` or it vanishes on a phone. Screenshots cannot catch this, only a device can.
- Theme Editor draw order is load-bearing: rows, the background over-draw, the preview band, the
  header chrome. Every selection change in the ramp editor goes through `selectStop`.
- Icon tints are floored against the panel color (`clearPanel`); add new icon roles through it.
- The title mark draws 1:1 from rasters built for the exact frame height (`Assets::title`, rebuilt on
  a resize); never scale or turn them: the lower line's picture is filtered again as its pose moves.
  The picture's ink is fitted into the lower line's box (`LOWER_TOP`..`LOWER_BOTTOM`), and
  `LOWER_BOTTOM` and `FRAME_H` are set for the proportions of `assets/title.png`: change them with it.
  The whole animation is a pure function of `app.menu.titleClock`, which restarts when the menu
  reappears (`titlePin` holds it for the screenshot harness). Tune the motion in `title_mark.h` and
  the placement at the top of `ui_menu.cpp`; `build/title_audit --dump` shows the result without a
  display (give it the picture's alpha as a PGM with `--art`).
- Android has no `GetCharPressed`; text fields poll Raymob's soft keyboard (unverified on a device).

**Persistence and data.**
- Starter themes ship from `assets/themes/` (tracked). `data/` is runtime-only; never add it to git.
- The settings file is one flat JSON line; `json_util.h` understands flat objects only.
- Exports are byte-identical to the history line, so they round-trip into the Debug page
  (`Config::debugSourcePath`, default `tests/fixtures/not_enough_balls_game_4.json`).
