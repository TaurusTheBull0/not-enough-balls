# History

How Not Enough Balls got to where it is, and the decisions that should not be relitigated. The
guidance for working in the repo is in `AGENTS.md`; the design is in `ARCHITECTURE.md` and
`PHYSICS.md`. This file is the narrative.

## Origins

The project started as a C++ port of a Python/pygame prototype of the collision math (the prototype
is preserved in `reference/collision_prototype.py`). The
core idea, the path-sharing simulation, was there from the start; see `PHYSICS.md` for what it is.

## Chronology

| When | What |
| --- | --- |
| June 2026 | Initial commit of the Linux version. `main.cpp` split into modules: `game_log` (JSON persistence), `app` (session state and lifecycles), `gameplay` (aiming, speed, round control), `ui` (every screen), `renderer`. History screen and the replay viewer over an append-only NDJSON history store; game ids from a persistent counter; favorites. The first branching bug fixed. |
| July 2026 | The `PLATFORM_ANDROID` branches: the writable-data-directory seam, export through the Storage Access Framework, later theme import through the system file picker. The desktop-only Debug page: scrub a recorded game, play a round through the real physics, overlay the computed trajectory, built as a permanent tool rather than scaffolding. The corner pass-through collision fix (below), with recorded repro rounds that are now regression fixtures. |
| Sept 2026 | Sound: non-tonal foley cues through a burst limiter and a master-bus soft limiter. Color themes, the derived palette, the Theme Editor, starter themes. |
| Nov 2026 | The reference-quality pass: repository hygiene, documentation reshaped into `docs/`, light restructuring of the UI layer, and the three core-engine upgrades verified by an independent oracle (shared-tail branching, the O(1) spawn clock, the event-ordered simulation). |
| Dec 2026 | The menu title became a vector mark rasterized from outlines, with a ball that bounces. The repository was prepared for release under the MIT license. |

## The bugs that shaped the physics

**Corner pass-through (fixed twice).** The original rounded-corner reflection used a closed form in
x-space that selected the wrong circle intersection on near-vertical grazes and had an unguarded
square root. It was replaced by a ray-versus-corner-circle solve in distance space. Later, the "block
is behind the ball" early-out was found to reject on the bare half-width, so a ball sliding nearly
parallel to a face with a slight drift away from it was culled before its genuine corner contact was
tested and phased through the corner, dealing no damage. The fix is four coordinated edits in
`ballBlockCollision` that must stay together: the early-out rejects only beyond the expanded extent,
corner contacts are entering-only, and the exact-axis regimes gained approach gates. Repro rounds:
game 3 round 29, game 4 round 7, game 10 round 137, all in `tests/fixtures/`.

**Balls phasing through blocks under fast-forward.** A freshly spawned ball carries a negative
sub-frame-stagger time. Reading its position extrapolated backward to below the floor, and a branch
recomputed from there started the grid march outside the grid, where the scan never ran and every
block was skipped. The position clamp and the broad-phase guard both stay.

**The branching bug.** An earlier version of the branch logic re-spliced balls onto recomputed paths
with inconsistent time offsets. The November 2026 engine removed per-ball re-splicing entirely: see
"the three upgrades" below.

## The three upgrades (November 2026)

Measured on the recorded games before the change, the engine traced a trajectory almost once per
ball (18.5 traces per block break) because every ball upstream of a broken block was re-traced
individually, and a sprinted volley was quadratic in the score because every pending spawn timer was
decremented on every update. Outcomes were also exact only "up to a window": within one update balls
were processed in spawn order, so a fast-forwarded volley could resolve differently from a watched
one.

1. **Shared-tail branching.** One new path per (live path, contact) group, seeded from the previous
   collision so every live path stays bit-identical to a fresh trace from the origin.
2. **The spawn clock.** Ball k enters flight at volley time k times the spawn interval.
3. **The event-ordered simulation.** `Game::advanceTo` pops spawns and collisions from a heap in
   global time order; `update(dt)` and `sprintVolley` are the same loop with different horizons.

Every step was verified against `tests/sim_oracle.cpp`, an independent per-ball simulation; the
final engine agrees with it bit for bit on all 346 recorded rounds in every stepping mode. Numbers
and the argument are in the paper, `paper/not_enough_balls.pdf`.

## Decisions that stand

- **No aiming, board, or difficulty settings of any kind**, not even guide cosmetics: competitive
  integrity. The Settings page holds only competitively neutral tunables.
- **No musical cues.** Volley start, the row shift, game over and new-best are silent on player
  request; every cue is non-tonal foley plus one UI click.
- **One block-number ink per theme, never a per-block flip.** Three contrast guards were tried and
  rejected (an opposite-ink halo, a lightness-only slide, a Lab lightness-plus-chroma path). A ramp
  that runs into its own ink simply loses its numbers at that end; the player asked for that ramp.
- **Explicit Save and Discard in the Theme Editor**; Settings stays write-through.
- **The Debug page reads an export file and writes nothing.** Bug-investigation tooling is built as
  a permanent, toggleable feature, not throwaway scaffolding.
- **Clear history resets the game-id counter** (the one deliberate exception to "ids never repeat").
- **American English everywhere**, and no helper or explainer text in the UI.
- **Starter themes ship from `assets/themes/`** (tracked); `data/` is runtime-only and never in git.
- **The scripts build the desktop target only.** The sources keep their `PLATFORM_ANDROID` branches,
  but no Android project, tooling or notes live in the repository.
- **Commits carry no co-author or tool-attribution trailers.**
