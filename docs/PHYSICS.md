# The simulation

What the engine computes, how it is structured, and the invariants that keep it exact. This is the
engineering description; the argument for why it is fast, with figures and measurements, is the
paper in `paper/not_enough_balls.pdf` (source `paper/not_enough_balls.tex`).
Files: `src/physics.h/.cpp` (collision and tracing), `src/ball.h`, `src/game.h/.cpp` (the volley).

## The model

Balls travel in straight lines. There is no gravity, no friction, no spin: a ball is a disc of radius
`r = 0.15` that moves at unit speed and reflects specularly off the four walls and off blocks, which
are squares of side `w = 0.9` centered in unit grid cells. Because the speed is one, **time equals
distance along the trajectory**, and the whole trajectory of a ball is determined by its launch point
and direction plus the set of live blocks.

Every volley fires `score` balls from one point in one direction, one path unit apart. The
environment changes only when a block's health reaches zero.

## Collision

`ballBlockCollision(P, U, C, w, r, ...)` is analytic: for a disc at `P` moving along the unit vector
`U` toward the square centered at `C`, it returns the distance to contact, the contact position of the
disc's center and the reflected direction. Geometrically the disc-versus-square problem is a
ray-versus-rounded-square problem (the square grown by `r`, with quarter-circle corners of radius
`r`). The function handles three regimes, exact vertical, exact horizontal and the general slope, each
with flat-face contacts (reflect one component) and corner contacts (a ray-versus-circle solve in
distance space, entering contacts only, reflected about the contact normal). An early-out rejects a
block only when the disc lies wholly beyond the expanded extent on an axis it is moving away along.
These details were hardened twice against recorded phantom passes; the four coordinated edits are
listed in `HISTORY.md` and covered by `tests/physics_audit.cpp`.

`firstBlockHit` is the broad phase: it precomputes the nearest wall along the ray, then marches the
grid cells the ray crosses (a DDA) and tests the 3x3 neighborhood of each cell, returning the earliest
block contact or the wall. Ties between candidates go to scan order. A ray that starts outside the
grid is marched into it first.

`computeBallPath` repeats `firstBlockHit` and reflects until the ball lands on the bottom wall or
`MAX_PATH_BOUNCES` is reached, recording a `Collision` per contact: position, outgoing direction,
cumulative time, and the cell hit (or `(-1, wallId)`; wall 3 is the floor and ends the path). A
trace can start at a nonzero `tStart` so that a tail traced from a mid-path collision accumulates its
times with the same floating-point association as a trace from the origin.

## Paths and balls

A `Path` is the launch state plus its ordered collisions. A `Ball` is a playback head over a path:

```
const Path* path;        // not owned; Game keeps every path alive until the volley ends
int lastCollisionIndex;  // the ball's logical state: "past collision i" <=> index >= i
double time;             // path time, for rendering only
double spawnTime;        // absolute volley time of the spawn = id * spawnInterval
int id;                  // spawn ordinal; the event tie-break key
bool done;               // landed or path exhausted
```

The absolute time of a ball's next event is `spawnTime + path->collisions[index + 1].time`. The
ball's position is interpolated along its current segment in O(1). A position is never extrapolated
backward past the launch point.

## The volley as a stream of events

`Game::advanceTo(horizon, maxEvents)` is the core. Two kinds of event exist: a spawn, at
`k * spawnInterval` for ball `k`, and a ball's next collision. Both are known in advance, so the
loop keeps a min-heap of the pending collisions keyed by (absolute time, ball index) and compares its
top with the next spawn time. Order: earlier time first; a spawn before a collision at the same time;
the lower ball id on ties. Ball indices in `activeBalls` are id order (balls are appended in spawn
order and only compacted at the end of a call), so the heap's index key is the id key.

Processing a collision moves the ball by assignment to exactly one index (`index = i; time =
c.time`), so a pair of collisions at the same time is two events. A block hit decrements health; a
wall bounce counts; a landing finishes the ball, and the first landing in true time docks the next
volley's start position. When a block breaks, `onBlockDestroyed` re-branches every affected path and
the re-pointed balls are re-queued: each ball carries an epoch, a re-point bumps it, and a stale heap
entry is skipped when it surfaces.

The loop stops when the next event is later than the horizon or when `maxEvents` were processed (a
budget cut; the next call continues from exactly that state). At the end the surviving balls' rendering
times are set to the horizon and finished balls are compacted out.

`update(dt)` is `advanceTo(clock + dt)` followed by the cosmetic ticks (return flights, the volley-end
transition, the row shift, particles). `sprintVolley(budget)` is `advanceTo(+infinity, budget)`
followed by the same transition. Nothing in the outcome depends on where window boundaries fall, so a
watched, fast-forwarded or sprinted volley is bit-identical, and the per-frame event budget is only a
guard against pathological paths. Windows with no event due take a fast exit without building the heap.

## Branching when a block breaks

Removing a block changes a trajectory only where that trajectory hit the block. So a path that never
meets block D stays valid as it is, and a path that does stays valid up to that contact. Rule, applied
uniformly to every live ball and to the spawn path (a pseudo-ball at index -1):

1. On the ball's path, find the first collision with D at an index greater than the ball's
   `lastCollisionIndex`. None: the ball keeps its path, no work.
2. Otherwise re-point the ball to the group path `q(p, i)`, built once per (path, index):
   the prefix `p[0..i-1]` plus a tail traced from the previous collision (`p[i-1]`, or the launch
   state when `i == 0`) under the updated grid, with `tStart = p[i-1].time`.

The ball keeps its time and index because the prefix is the same data. The breaker is just a ball
whose index is already at the impact (its reflection is on its path; it re-traces only if that path
meets D again later), and the spawn path is re-pointed by the same rule, so a typical break costs
one trace shared by every upstream ball.

**Why the seed matters.** `firstBlockHit` returns the first contact along a segment; removing a
block that was not a segment's winner cannot change that segment. Therefore a group tail seeded from
the previous collision is bit-identical to what a fresh trace from the origin under the current grid
would compute from that point on. By induction, **every live path equals an origin trace under the
current grid, from its balls' positions onward**. Seeding from the impact point instead would differ
in the last bits, and corner reflections amplify a last-bit difference by roughly 13 to 67 times per
bounce, so no tolerance-based comparison with an independent simulation would survive.

Paths are owned by `Game::paths` (unique pointers, stable addresses) and freed at volley end; after
`B` breaks there are at most `B + 1 + (groups)` of them. With the self-check build flag
`NEB_SIM_CHECKS`, every re-point asserts that the ball did not move.

## Costs

| Operation | Cost |
| --- | --- |
| one trace | `O(L * W * 9)` collision tests: `L` segments, `W` grid cells crossed per segment |
| one event | `O(log A)` for the heap plus `O(1)` for the index advance, `A` balls in flight |
| one break | a scan of every live path for the broken cell plus one trace per (path, index) group |
| one window | `O(A)` to find the earliest event; the heap is built only when something is due |
| a sprinted volley | proportional to its events: spawns plus collisions |

The spawn clock is `O(1)` per update (a countdown timer per ball would make a sprinted volley
quadratic in the score). The number of traces per volley is bounded by live paths times breaks,
independent of the score.

## Verification

- `tests/physics_audit.cpp`: unit cases for `ballBlockCollision` and an audit that traces every
  recorded round and checks that no segment penetrates a live block and every path lands.
- `tests/sim_oracle.cpp`: an independent per-ball simulation (each ball on its own, re-queried after
  every break, global time order) compared event by event with the engine. The default mode demands
  bit-exact agreement; CTest runs it frame-stepped at two step sizes, sprinted, and sprinted with a
  97-event budget over every recorded round in `tests/fixtures/`.
- `tests/volley_stats.cpp`: the per-volley work counters (`VolleyStats`) and synthetic high-score
  timings.
- `docs/paper/figdata.cpp`: drives the engine the same way to produce every coordinate and number
  in the paper's figures; it is built with the harnesses, so it cannot fall behind the engine.
- The desktop Debug page plays any recorded round through the real engine with the full trajectory
  overlaid, for looking at a specific shot.

## Invariants to keep

- A ball's logical state is its path and `lastCollisionIndex`; `time` is for rendering only and is
  never read by the simulation.
- Advance to a collision by assignment, never by adding a difference to the time.
- A ball's position is never extrapolated backward past the launch point, and a trace never starts
  outside the grid.
- Group tails are seeded from the previous collision with `tStart`, never from the impact point.
- `activeBalls` is append-only inside a window and compacted only at the end; index order is id order.
- `Game::rng` drives the board only; particles have their own generator, so the Particles toggle
  cannot change the boards a game produces.
- The row-shift animation keeps an observable one-frame "animating" state even when disabled; round
  logging hangs off its falling edge.
- Wall bounces are the collisions with `block.x == -1` and `block.y` in 0..2; the floor is 3.
- The build keeps floating-point contraction off (`-ffp-contract=off` in `CMakeLists.txt`; MSVC's
  default model does not contract). Bit-exactness needs an expression to round the same way wherever
  the compiler inlines it, and a fused multiply-add at one call site breaks that.
