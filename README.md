<p align="center">
  <img src="docs/images/title.gif" alt="Not Enough Balls" width="480">
</p>

<p align="center">
  <b>A slingshot, a wall of numbered blocks, and never quite enough balls.</b><br>
  A fast little ball-and-brick game in C++17 and raylib, for Linux, macOS and Windows.
</p>

<p align="center">
  <a href="https://github.com/TaurusTheBull0/not-enough-balls/actions/workflows/ci.yml"><img src="https://github.com/TaurusTheBull0/not-enough-balls/actions/workflows/ci.yml/badge.svg" alt="CI"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue.svg" alt="MIT license"></a>
  <img src="https://img.shields.io/badge/C%2B%2B-17-00599C.svg" alt="C++17">
  <img src="https://img.shields.io/badge/raylib-6.2-333333.svg" alt="raylib 6.2">
</p>

<p align="center">
  <img src="docs/images/volley.gif" alt="A 122-ball volley, fast-forwarded" width="260">
  &nbsp;
  <img src="docs/images/themes.png" alt="The theme hub" width="260">
  &nbsp;
  <img src="docs/images/editor.png" alt="The theme editor" width="260">
</p>

## The game

Pull back, let go, and a stream of balls pours out of the slingshot. Every bounce off a block takes
one point off it, and a block that reaches zero pops. After each volley the wall drops a row and you
get one more ball. It is never quite enough. Let a block reach the floor and the run is over.

It plays by the rules of the mobile game Ballz (Ketchapp, 2017), on an engine written from scratch.
It is not affiliated with or endorsed by Ketchapp or Ubisoft.

What is in the box:

- **Volleys of any size.** The engine resolves a ten-thousand-ball volley in under two milliseconds.
- **Fast-forward and sprint.** Speed a volley up, or skip straight to where every ball lands. The
  result is exactly the one you would have watched.
- **History and replays.** Every finished game is kept. Sort them, pin your favorites, and scrub
  through any game round by round.
- **Themes.** Five starter themes and a full editor: pick the colors, shape the block-color ramp,
  watch a live preview, then export a theme or import a friend's.
- **A Debug page.** Load any recorded game and play its shots back through the real engine with the
  computed trajectory drawn on top.
- **Sound that stays out of the way.** Soft clicks and thuds, no jingles.

## Build it

You need CMake 3.24 or newer and a C++17 compiler. That is all: if raylib is not installed, CMake
downloads and builds it.

```sh
git clone https://github.com/TaurusTheBull0/not-enough-balls.git
cd not-enough-balls
cmake -B build
cmake --build build --config Release --parallel
./NotEnoughBalls
```

The game lands in the repo root, next to its `assets/`. On Windows it is `NotEnoughBalls.exe`.

- **Windows:** Visual Studio 2022 with the C++ workload, which ships CMake. (MinGW-w64 should work
  too; CI builds with MSVC.)
- **macOS:** the Xcode command line tools and `brew install cmake`.
- **Linux:** a compiler, CMake, and either a raylib package (Arch: `sudo pacman -S raylib`) or the
  headers raylib needs to build:

  ```sh
  # Debian, Ubuntu
  sudo apt install build-essential cmake libasound2-dev libgl1-mesa-dev libx11-dev libxcursor-dev libxi-dev libxinerama-dev libxrandr-dev
  # Fedora
  sudo dnf install gcc-c++ cmake alsa-lib-devel mesa-libGL-devel libX11-devel libXcursor-devel libXi-devel libXinerama-devel libXrandr-devel
  ```

The first configure fetches raylib 6.2 (about 50 MB) and compiles it once. After that a build takes
seconds.

## Play it

- **Aim** like a slingshot: press anywhere, drag away from where you want to shoot, release. A dotted
  line shows the shot.
- **Speed up** a volley with the button in the top corner of the board: first fast-forward, then
  sprint once it unlocks.
- **Leave any time.** The menu button, or closing the window, keeps your run. It is there when you
  come back.
- **Make it yours** under Customization, and tune speed, sound and effects under Settings (there is a
  left-handed mode too).

Saves live in `data/` and exports in `exports/`, both next to the game.

## Under the hood

A volley is a stack of identical balls fired from one point in one direction, so simulating them one
by one is mostly doing the same work again. This engine computes the trajectory once and lets every
ball play it back. When a block breaks, only the part of a trajectory that touched it is traced
again, once, for every ball behind it. Contacts are then applied in true time order from a queue.

That buys two things. A volley costs a handful of traces whether it has 137 balls or 100,000 (the
second resolves in about 15 ms on one desktop core). And the outcome cannot depend on how you step time:
watched at full speed, fast-forwarded, or sprinted in a single call, the result is identical bit for
bit.

<p align="center">
  <img src="docs/images/debug.png" alt="The Debug page: a recorded shot with its computed trajectory" width="260">
</p>

The claim is tested, not assumed. An independent simulator that moves every ball on its own replays
all 346 recorded rounds in `tests/fixtures/`, and the engine has to agree with it event by event,
with zero tolerance, in four stepping modes:

```sh
ctest --test-dir build        # Visual Studio and Xcode: add -C Release
```

Want the details?

- [The paper](docs/paper/not_enough_balls.pdf): the algorithm and its cost, in five pages with figures.
- [PHYSICS.md](docs/PHYSICS.md): the simulation as implemented, and the invariants that keep it exact.
- [ARCHITECTURE.md](docs/ARCHITECTURE.md): modules, screens, saves, themes, sound, platforms.
- [HISTORY.md](docs/HISTORY.md): the bugs that shaped the physics and the decisions that stuck.
- [AGENTS.md](AGENTS.md): the working guide to the code, for people and coding agents alike.

## Credits

The code is under the [MIT License](LICENSE). Built on [raylib](https://www.raylib.com). The sound
effects are CC0, from [Kenney](https://kenney.nl) asset packs
([details](assets/sounds/CREDITS.md)). The title lettering is drawn from outlines of Saira
(Copyright 2020 The Saira Project Authors, SIL Open Font License 1.1). The icons are original, drawn
for this game.
