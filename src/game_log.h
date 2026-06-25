#pragma once
// Persistence for Not Enough Balls: the hand-rolled JSON run log (data/game.json) and
// its archival to data/log/<epoch>.json. This unit is raylib-free and Renderer-free
// (it only reads Game via const accessors), so it can be compiled/syntax-checked
// standalone without raylib.
#include <string>
#include <vector>
#include <ctime>
#include "Vec2D.h"

class Game; // full type included in game_log.cpp

// ISO-8601 UTC timestamp, e.g. "2025-09-22T08:52:44Z".
std::string makeISO8601UTC(std::time_t t);

// (Re)write the run-log header at `path` (truncates): {startedAt, params{...}, rounds:[]}.
void writeGameLogHeader(const char* path, const Game& g);

// Append a "round setup" entry for the board the player now faces: {roundIndex, firedPos =
// current ball start, firedDir = [0,0] sentinel (not yet fired), blocks = current grid}. Logged
// at new-game and whenever a round resolves (a new row has been generated). Silently no-ops if
// the file is missing or malformed.
void appendRoundSetup(const char* path, const Game& g, int roundIndex);

// Fill in the most recent entry's firedDir (replaces the [0,0] sentinel) when the shot is fired.
// This marks that round as "fired" so a later restore knows a volley was in flight.
void updateRoundFired(const char* path, const Vec2D<double>& firedDir);

// Insert endedAt/finalScore into the root object and rename the log to data/log/<epoch>.json.
// No-ops silently on any I/O / rename failure. `finalScore` is supplied by the caller so this
// stays Game-agnostic and preserves the two call sites' differing null-guards.
void finalizeAndArchiveLog(const char* path, int finalScore);

// Parsed result of an existing run log; the caller builds Game/Renderer from this.
struct RestoreResult {
    bool ok = false;                  // a continuable run (>= 1 round) was parsed
    Vec2D<int>    gridDim;            // parsed, else the provided default
    double        blockWidth = 0.0;
    double        ballRadius = 0.0;
    Vec2D<double> ballStart;          // params.ballStartPos, else default
    std::vector<unsigned int> blocks; // last round's grid, resized to >= grid cells
    Vec2D<double> firedPos;           // last round firedPos
    Vec2D<double> firedDir{0.0, 1.0}; // last round firedDir
    int           lastRoundIdx = 0;
    bool          pendingShot = false; // last entry was fired (mid-volley) -> caller should replay
};

// Parse the log at `path` using the supplied defaults for any missing params.
// Returns ok=false (and leaves App untouched, by the caller) when the file is absent,
// empty, or contains no rounds. raylib-free and Game-free.
RestoreResult parseRestoreLog(const char* path,
                              const Vec2D<int>& defGridDim,
                              double defBlockWidth, double defBallRadius,
                              const Vec2D<double>& defBallStart);
