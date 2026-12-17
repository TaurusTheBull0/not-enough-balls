# Not Enough Balls

A single-player ball-and-brick game written in C++17 on raylib for a portrait, touch-style screen.
You aim a slingshot at the bottom of the board and fire a stack of identical balls at a grid of
numbered blocks; every ball that hits a block takes one point off it, the board descends one row per
volley, and the game ends when a block reaches the bottom. It implements the rules of the mobile
game Ballz (Ketchapp, 2017) with an engine of its own, and is not affiliated with or endorsed by
Ketchapp or Ubisoft.

The interesting part is the simulation. A volley can be thousands of balls fired from one point in
one direction, and the engine does not simulate them one by one: every ball is a playback head over
one shared, analytically computed trajectory, which only has to branch when a block is destroyed.
The volley is resolved as a stream of events in global time order, so watching it, fast-forwarding
it, or sprinting it in one call give bit-identical outcomes, and a volley of ten thousand balls
resolves in a few milliseconds. The paper is
[docs/paper/not_enough_balls.pdf](docs/paper/not_enough_balls.pdf).

## Build and run

Requires a C++17 `g++` and raylib (Arch: `sudo pacman -S raylib`). Run from the repo root so the
relative `assets/` and `data/` paths resolve.

```sh
./build.sh          # desktop build -> ./NotEnoughBalls
./run.sh            # rebuild if needed, then run
tests/run_all.sh    # every regression harness (add --ui for the screenshot harness)
```

The scripts build for desktop Linux. The sources also carry `PLATFORM_ANDROID` branches, written
against the [Raymob](https://github.com/Bigfoot71/raymob) template, which these scripts do not build.

## Layout

| Path | What is there |
| --- | --- |
| `src/` | all sources (flat); `AGENTS.md` has the module map |
| `tests/` | the harnesses, `run_all.sh`, and the recorded-game fixtures in `tests/fixtures/` |
| `assets/` | textures, sound cues, and the shipped starter themes in `assets/themes/` |
| `data/` | runtime saves (live run, history, settings, user themes); created on first run, not in git |
| `exports/` | exported games and themes; not in git |
| `docs/` | [ARCHITECTURE](docs/ARCHITECTURE.md), [PHYSICS](docs/PHYSICS.md), the [paper](docs/paper/not_enough_balls.pdf), [HISTORY](docs/HISTORY.md), and the original design notes in `docs/reference/` |

## Tests

`tests/run_all.sh` builds into `build/` and runs, in order: a syntax check of every module that must
compile without raylib, the collision unit tests and the trajectory audit over every recorded round,
the volley statistics harness, the simulation oracle (the engine must agree bit for bit with an
independent per-ball simulation in four stepping modes), the theme audit, and the title audit. Exit
code 0 means everything is clean.

## License

The code is under the MIT License; see [LICENSE](LICENSE). The sound effects are CC0, from Kenney.nl
asset packs; see [assets/sounds/CREDITS.md](assets/sounds/CREDITS.md). The title lettering is drawn
from outlines of Geist (Copyright 2024 The Geist Project Authors, SIL Open Font License 1.1).
