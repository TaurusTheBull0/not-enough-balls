# Architecture

How the program is put together: modules, the raylib boundary, screens, persistence, themes, input,
sound, and the platform branches. The simulation itself is described in `PHYSICS.md`; the day-to-day
rules for editing are in `AGENTS.md`.

## Modules

Everything lives flat in `src/`. Four layers:

| Layer | Files | Role |
| --- | --- | --- |
| Simulation core | `physics.h/.cpp`, `ball.h`, `game.h/.cpp`, `Vec2D.h`, `coordinate_transform.h` | analytic collision, the DDA broad phase, shared trajectories, the event-ordered volley loop, board progression |
| Persistence and settings | `game_log.h/.cpp`, `export_log.h/.cpp`, `settings.h/.cpp`, `theme.h/.cpp`, `json_util.h` | hand-rolled JSON: the live run log, the history store, exports and imports, player settings, color themes and the derived palette |
| Session and control | `app.h/.cpp`, `gameplay.h/.cpp`, `sound.h/.cpp`, `main.cpp` | `Config`; `App` (the session fields plus one state struct per screen, built from the reusable `ConfirmModal` and `Toast`); `Scene` (a `Game` and its `Renderer`, built by `makeScene`); `Layout`, `FrameInput`; the new-game / restore / replay / debug / editor lifecycles; aiming, speed control and round logging; sound cues; the per-frame dispatch loop |
| Presentation | `renderer.h/.cpp`, `ui.h`, `ui_internal.h`, `ui_widgets.cpp`, `ui_menu.cpp`, `ui_history.cpp`, `ui_debug.cpp`, `ui_settings.cpp`, `ui_overlays.cpp`, `ui_hub.cpp`, `ui_editor.cpp`, `theme_rl.h`, `title_mark.h/.cpp` | the board drawing; the shared widgets and scroll engine; one file per screen of immediate-mode chrome; the menu title's outlines, rasterizer and animation |

**The raylib boundary.** Only `main.cpp`, `renderer.cpp`, `sound.cpp` and the `ui_*.cpp` files
include raylib (`ui.h` and `theme_rl.h` do so for `Texture2D` and `Color`). Everything in the first
three layers, `app.cpp` included, compiles without it, as does `title_mark.cpp`, and
`tests/run_all.sh` enforces that with a syntax check. Input reaches the raylib-free modules through `FrameInput`, sampled once per frame in
`main.cpp`. The `Renderer` holds pointers to the active `Theme` and `Palette`, which are the first
members of `App` so they outlive every renderer; a theme switch assigns them in place and every live
renderer follows without a rebuild.

**The entry point.** `main.cpp` opens the window and audio, loads the textures (every icon is pure
white on alpha so a palette tint is the displayed color), resolves the writable data directory,
loads settings, installs any missing starter themes, resolves the active theme, restores a saved run,
then runs the loop: compute the layout, sample input, run the in-game control functions, drain the
sound ledger, clear with the palette's background, draw the board (or the replay or debug scene),
then every screen's chrome in a fixed order (each self-guards on `app.screen`), then the overlays.

## Screens

`enum class Screen { MainMenu, InGame, Customization, Settings, GameOver, History, Replay, Debug,
ThemeEditor }`. Flow: `MainMenu` to `InGame` to `GameOver` and back; the menu opens `History`,
`Customization`, `Settings` and, on desktop only, `Debug`; `History` opens `Replay`;
`Customization` opens `ThemeEditor`.

- **Main menu**: Resume, New Game (an inline confirm when a run exists), History, Customization,
  Settings, plus Debug on desktop, under the title mark (below).
- **In game**: the board, the aim slingshot (press to anchor, drag opposite the shot, release to
  fire; a minimum pull and a minimum upward angle), the speed button in the top buffer cell
  (fast-forward, then sprint once it unlocks; left-handed mode mirrors it), the hamburger back to the
  menu. Minimizing the window bounces to the menu without discarding the run.
- **History**: a scrollable, sortable table of every finished game (favorites pinned on top), with
  per-row favorite, export and delete actions; a near-stationary tap opens the replay.
- **Replay**: a static frame of one logged round (blocks, the resting ball, the short aim ray) with
  a round scrubber. It reuses the game `Renderer` against a separate seeded `Game`.
- **Debug** (desktop only): reads a standalone export file (`Config::debugSourcePath`), scrubs rounds,
  plays the recorded shot through the real physics at base speed, and overlays the full computed
  trajectory. It writes nothing. See `PHYSICS.md` for what to look at.
- **Settings**: one scrolling page of competitively neutral tunables (speed and fast-forward, sound,
  effects and display, data tools, advanced). The settings are the `Config` fields themselves,
  clamped to `SETTINGS_RANGES` on load and written through on every committed change.
- **Customization**: the themes hub (card grid or compact list) with copy / edit / delete / reorder /
  import; tapping an entry makes it active instantly.
- **Theme Editor**: a collapsing preview scene over the name, the three base colors with an accordion
  HSV picker, the ramp mode chip and the ramp-stop editor; explicit Save and Discard; Export.

**Input model.** Controls activate on release (a tap), never on press. A press only starts a scroll
drag or grabs a drag control (a slider track, the picker square or hue bar, a card's reorder grip).
All four scrolling pages share one touch-scroll engine (`Scroll` in `app.h`, the `scroll*` helpers):
flick inertia, rubber-banding past the ends, a spring back; never clamp a scroll offset yourself.
Text fields use `GetCharPressed` on desktop and Raymob's soft keyboard on Android.

## Persistence

All persistence is hand-rolled one-line JSON (no library); the flat-object readers in `json_util.h`
serve settings and themes, `game_log.cpp` has its own. Everything lives under `data/`, which the game
creates on first run and which is never in git:

| File | Contents |
| --- | --- |
| `game.json` | the live run: a single-line object with `startedAt`, a `params` block and a `rounds` array of `{ roundIndex, firedPos, firedDir, blocks[] }`; a "setup" entry with `firedDir = [0,0]` is appended for the board the player faces, and firing fills in the direction |
| `history.jsonl` | one finished game per line, the live-run object plus `id`, `endedAt`, `finalScore`; append-only; finalize is append-then-remove so a failed append never loses the run |
| `game_counter.txt` | the monotonic game-id counter, the single source of truth for `#N`; only Clear history resets it |
| `favorites.txt` | pinned game ids, one per line |
| `settings.json` | the tunables (speed, sprint, sound, effects, display, auto-export, the active theme slug, the hub view) |
| `themes/<id>.json` | user color themes, one flat object each; the id is the immutable file stem |
| `theme_order.txt`, `themes_seeded.txt` | the hub ordering, and which starter ids this install has been offered |

**Restore.** On launch the last entry of `game.json` rebuilds the `Game`. A log containing
`finalScore` is refused. If the last entry was fired, the run was closed mid-volley and that shot is
auto-replayed once on the first Continue; a setup entry loads as-is.

**Exports.** A finished game exports verbatim (byte-identical to its history line) to
`exports/not_enough_balls_game_<id>.json` on desktop or through the Storage Access Framework picker on Android;
themes export the same way. Desktop import installs every `exports/not_enough_balls_theme_*.json`; Android opens
the system file picker and the hub polls a hand-off file the Java side writes atomically.

**Starter themes** ship in `assets/themes/` (tracked; `assets/` is the one content directory that
also reaches the APK) and are installed into `data/themes/` on first run, where they are ordinary
editable, deletable themes. `themes_seeded.txt` records which ids were offered, so a deleted starter
never returns and a new starter file installs on the next launch.

## Themes and the palette

A `Theme` is a name, the ball color, a background, an accent, 2 to 16 ramp stops for the block
values, and a ramp mode (relative to the score, or the original fixed sweep to 70). `resolvePalette`
derives every UI color role from the background and accent in CIE L*, calibrated so the built-in
Default reproduces the original hard-coded colors (asserted by `tests/theme_audit.cpp`). Block
numbers use one ink per theme, chosen by worst-case contrast over the ramp, never a per-block flip.
The icon tints are floored against the panel color so dim ones stay visible. Every color in the
UI is a palette role; the only literals are the HSV picker's spectrum.

## Sound

Cues are non-tonal foley plus one UI click. `Game` counts gameplay events into a raylib-free ledger
across every update of a frame; `main.cpp` drains it once per frame into `sound::playGameEvents`,
which runs a burst limiter (one onset per cue per frame with a density-scaled volume, per-cue
refractory intervals, a per-frame onset budget in priority order, short-lived deferral). Each cue has
a six-voice alias pool and is only started on a free voice. A `tanh` soft limiter on the master bus
makes clipping impossible; the two bass-heavy cues are high-passed for phone speakers.

## Coordinates

View units are grid cells: `x` in `[0, 7]`, `y` in `[0, 9]`, y up. Window pixels are y down.
`coordinate_transform.h` maps between them with an aspect-preserving letterbox; `computeLayout`
reserves two units of top and bottom margin and recomputes the scale every frame. Every pixel size in
the UI is a fraction of `ppu`, so it is a fixed fraction of the screen width: a gap that looks fine in
a desktop window can be sub-millimeter on a phone, and only a device catches that.

## The title mark

The menu title is two lines of lettering, "Not Enough" over a larger, lighter "Balls", whose ink
starts and ends on the same edges. The o of "Not" and the o of "Enough" are balls. Every few seconds
the second one bounces: it is thrown up past the cap line and falls back under constant gravity,
trailed by copies of itself where it was a few hundredths of a second earlier (under it on the way
up, over it on the way down, spread in proportion to its speed), and lands with a small rebound. The
word "Balls" answers the landing: it swells by about a percent and eases back, while a dimmer band
ripples outward through it from the point under the ball.

There is no image file. `title_mark.cpp` holds the letter outlines as path data in a 1600 x 892
reference frame, an exact-area rasterizer (signed-area accumulation, the method font rasterizers
use), and the whole animation as pure functions of the menu clock (`poseAt`, `lowerInk`).
`ui_menu.cpp` keeps three rasters on one pixel grid, built for the exact pixel height it draws and
rebuilt on a window resize, so nothing is ever scaled: the upper line with the fixed ball; "Balls",
rasterized again at each new scale while it swells and drawn as a strip of quads whose vertex alpha
is the ripple; and the bouncing ball, drawn once per trail echo and once solid. The palette's text
ink is the tint. The mark's ink is as wide as the button column. `tests/title_audit.cpp` checks the
rasters against the design's measurements and the motion against its rules, and can dump the frames
of a bounce as images.

## Platform branches

The scripts build for desktop Linux. The sources also carry `PLATFORM_ANDROID` branches, written
against the Raymob template (they include its `raymob.h`); nothing in this repository builds them.
Under that define the save paths are re-rooted under the app's internal storage
(`Config::setDataDir`), export and import go through JNI to the Storage Access Framework (calling
document-picker methods the host activity has to provide), text fields poll the template's soft
keyboard, and the Debug page and the export-all row are compiled out.
