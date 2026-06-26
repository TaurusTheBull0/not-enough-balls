#pragma once
// Persistence for Not Enough Balls: the hand-rolled JSON live run log (data/game.json) and the
// append-only NDJSON history store (data/history.jsonl, one full finished-game record per line)
// that backs the History screen. This unit is raylib-free and Renderer-free (it only reads Game
// via const accessors), so it can be compiled/syntax-checked standalone without raylib.
#include <string>
#include <vector>
#include <ctime>
#include "Vec2D.h"

class Game; // full type included in game_log.cpp

// ISO-8601 UTC timestamp, e.g. "2025-09-22T08:52:44Z".
std::string makeISO8601UTC(std::time_t t);

// Human-readable, Windows-style relative date for a stored UTC ISO-8601 timestamp, evaluated in the
// machine's local timezone against `now`: "Today 3:42 PM", "Yesterday", a weekday name within the
// past week ("Monday"), "Jun 25" earlier this year, or "Jun 25, 2026" for older. Time of day is
// shown only for Today. Falls back to the raw string if it can't be parsed.
std::string formatHistoryTimestamp(const std::string& isoUtc, std::time_t now);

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

// Finalize the live run log at `path` (insert endedAt/finalScore into its root object), append it
// as ONE NDJSON line to `historyPath`, then remove `path`. No-ops if `path` is absent (so the
// first-ever new game and the post-game-over New Game append nothing). If the history append
// fails, `path` is left intact so the run is not lost. `finalScore` is supplied by the caller so
// this stays Game-agnostic. Replaces the old per-game data/log/<epoch>.json archival; the live log
// vanishing (now via remove, formerly via rename) is what stops a finished run being restored.
void finalizeAndAppendHistory(const char* path, const char* historyPath, int finalScore);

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

// --- History store (the table behind the History screen) ---------------------------------------
// One finished game projected to just the columns the History list needs. The FULL per-game record
// stays on its NDJSON line in historyPath (for the future replay feature); this is only the view.
struct HistoryEntry {
    std::string endedAt;      // ISO-8601 UTC; fixed-width, so lexicographic order == chronological
    std::string startedAt;    // ISO-8601 UTC (captured for a future duration column)
    int         finalScore = 0;
    long        lineIndex  = 0; // 0-based physical line in historyPath (stable replay key)
};

// Load + project every finished game from the NDJSON store. Lines with no finalScore (corrupt) or
// finalScore == 0 (an abandoned bare header — score starts at 1) are skipped in the result, but
// still advance lineIndex so indices stay aligned with the physical file. Returns file order; the
// caller sorts. Returns empty if the store is absent.
std::vector<HistoryEntry> loadHistory(const char* historyPath);

// Max finalScore across `entries` (the player's best score), or 0 if empty.
int historyBestScore(const std::vector<HistoryEntry>& entries);

// Stable-sort in place. column: 0 = endedAt (chronological), 1 = finalScore (endedAt as tiebreak).
// `descending` reverses the order.
void sortHistory(std::vector<HistoryEntry>& entries, int column, bool descending);
