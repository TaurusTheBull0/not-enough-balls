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

// Full, human-readable absolute local date + time for a stored UTC ISO-8601 timestamp, e.g.
// "June 25, 2026 at 3:42 PM". Falls back to the raw string if it can't be parsed.
std::string formatHistoryTimestampFull(const std::string& isoUtc);

// Next monotonic game id from a persistent counter file (the single source of truth for game
// numbers). The counter is incremented and rewritten on every call. If the counter file is absent,
// it is seeded ONCE from the current number of records in historyPath (so ids continue past any
// pre-counter games), then issued purely from the counter thereafter. raylib-free.
long nextGameId(const char* counterPath, const char* historyPath);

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

// Result of finalizeAndAppendHistory: whether a record was actually appended, the id it was
// stamped with, and the 0-based physical line it landed on in historyPath — enough for the caller
// to immediately re-read or export the fresh record (the Settings auto-export hook).
struct FinalizeResult {
    bool appended  = false;
    long id        = 0;
    long lineIndex = -1;
};

// Finalize the live run log at `path` (insert id/endedAt/finalScore into its root object, the id
// coming from the persistent counter at `counterPath`), append it as ONE NDJSON line to
// `historyPath`, then remove `path`. No-ops (returning appended=false) if `path` is absent (so the
// first-ever new game and the post-game-over New Game append nothing). If the history append fails,
// `path` is left intact so the run is not lost. `finalScore` is supplied by the caller so this stays
// Game-agnostic. The live log vanishing is what stops a finished run from being restored.
FinalizeResult finalizeAndAppendHistory(const char* path, const char* historyPath, const char* counterPath, int finalScore);

// Wipe the whole history: removes the NDJSON store, the favorites file, AND the game-id counter, so
// numbering restarts at #1 — the one deliberate exception to "ids never repeat" (per-game deleteGame
// still leaves gaps). The live run log is untouched. No-op on absent files. Raised from the Settings
// screen's Clear-history button (behind a confirm modal).
void clearHistoryStore(const char* historyPath, const char* favoritesPath, const char* counterPath);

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
    long        lineIndex  = 0; // 0-based physical line in historyPath (load/delete key)
    long        id         = 0; // stable incrementing game id stored in the record (shown to user)
    bool        favorite   = false; // pinned to the top (from the favorites file; see markFavorites)
};

// Load + project every finished game from the NDJSON store. Lines with no finalScore (corrupt) or
// finalScore == 0 (an abandoned bare header — score starts at 1) are skipped in the result, but
// still advance lineIndex so indices stay aligned with the physical file. Returns file order; the
// caller sorts. Returns empty if the store is absent.
std::vector<HistoryEntry> loadHistory(const char* historyPath);

// Max finalScore across `entries` (the player's best score), or 0 if empty.
int historyBestScore(const std::vector<HistoryEntry>& entries);

// Stable-sort in place. Favorites are ALWAYS pinned on top (regardless of `descending`); within the
// favorite and non-favorite groups, column 0 = game id (== chronological), 1 = finalScore (id as
// tiebreak), with `descending` reversing each group's order.
void sortHistory(std::vector<HistoryEntry>& entries, int column, bool descending);

// Set each entry's `favorite` from the favorites file (one game id per line). No-op if absent.
void markFavorites(std::vector<HistoryEntry>& entries, const char* favoritesPath);

// Toggle game `id` in the favorites file (add if absent, remove if present). Returns the new state.
bool toggleFavorite(const char* favoritesPath, long id);

// Delete the game at physical line `lineIndex` from the NDJSON store (rewrites it without that line)
// and prune game `id` from the favorites file. raylib-free.
void deleteGame(const char* historyPath, const char* favoritesPath, long lineIndex, long id);

// --- Replay (full game reconstruction for the History replay viewer) ----------------------------
// One logged round: the board the player faced, where the ball launched from, and the direction
// they fired ([0,0] if that round was never fired, e.g. a final abandoned setup).
struct ReplayRound {
    int           roundIndex = 0;
    Vec2D<double> firedPos;
    Vec2D<double> firedDir{0.0, 0.0};
    std::vector<unsigned int> blocks; // row-major grid the player faced this round
    // Was this round actually fired? ([0,0] is the never-fired sentinel.)
    bool hasShot() const { return !(firedDir.x == 0.0 && firedDir.y == 0.0); }
};
// A whole game's reconstructable state, parsed from one NDJSON record.
struct ReplayData {
    bool          ok = false;
    long          id = 0;
    Vec2D<int>    gridDim{7, 9};
    double        blockWidth = 0.9;
    double        ballRadius = 0.15;
    Vec2D<double> ballStart{3.5, 0.15};
    std::vector<ReplayRound> rounds;
};
// Read the record at physical line `lineIndex` of the NDJSON store and parse its params + ALL
// rounds for replay. ok=false if the line is absent/garbled or has no rounds.
ReplayData loadGameRecord(const char* historyPath, long lineIndex);
