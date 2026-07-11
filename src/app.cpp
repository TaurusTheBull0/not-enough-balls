#include "app.h"
#include "game.h"
#include "renderer.h"   // pulls <raylib.h>; this TU is therefore not raylib-free
#include "game_log.h"
#include "coordinate_transform.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>

// Out-of-line so the unique_ptr<Game>/<Renderer> members are destroyed where both are complete.
App::App() = default;
App::~App() = default;

// Re-root the four persistent-save paths under `dir`. Called once at startup from main() before any
// file I/O, so on Android the paths point at the app-private writable directory and on desktop they
// remain the repo-relative "data/...". See Config::setDataDir doc in app.h.
void Config::setDataDir(const std::string& dir) {
    gameLogPath     = dir + "/game.json";
    historyPath     = dir + "/history.jsonl";
    gameCounterPath = dir + "/game_counter.txt";
    favoritesPath   = dir + "/favorites.txt";
}

Layout computeLayout(const Config& cfg, Vec2D<int> winDim) {
    Layout lo;
    lo.winDim = winDim;
    const Vec2D<int>& gridDim = cfg.gridDim;

    // Compute pxPerUnit from total units including margins so margins scale with window
    double viewW = static_cast<double>(gridDim.x);
    double viewH = static_cast<double>(gridDim.y);
    double totalUnitsX = viewW + cfg.marginLeftU + cfg.marginRightU;
    double totalUnitsY = viewH + cfg.marginTopU + cfg.marginBottomU;
    if (totalUnitsX <= 0.0) totalUnitsX = viewW;
    if (totalUnitsY <= 0.0) totalUnitsY = viewH;
    double pxPerUnit = std::min(static_cast<double>(winDim.x) / totalUnitsX,
                                static_cast<double>(winDim.y) / totalUnitsY);
    if (pxPerUnit <= 0.0) pxPerUnit = 1.0;
    lo.pxPerUnit = pxPerUnit;

    // Convert unit-margins to pixels
    lo.marginLeft = cfg.marginLeftU * pxPerUnit;
    lo.marginRight = cfg.marginRightU * pxPerUnit;
    lo.marginTop = cfg.marginTopU * pxPerUnit;
    lo.marginBottom = cfg.marginBottomU * pxPerUnit;

    // Build transforms using pixel margins
    lo.viewToWin = viewToWindow(winDim, gridDim, lo.marginLeft, lo.marginRight, lo.marginTop, lo.marginBottom);
    lo.winToView = windowToView(winDim, gridDim, lo.marginLeft, lo.marginRight, lo.marginTop, lo.marginBottom);

    // Compute grid rectangle in window
    double availW = static_cast<double>(winDim.x) - lo.marginLeft - lo.marginRight;
    double availH = static_cast<double>(winDim.y) - lo.marginTop - lo.marginBottom;
    if (availW <= 0.0) availW = 1.0;
    if (availH <= 0.0) availH = 1.0;
    double offsetX = lo.marginLeft + (availW - viewW * pxPerUnit) * 0.5;
    double offsetY = lo.marginTop + (availH - viewH * pxPerUnit) * 0.5;
    lo.gridX = static_cast<int>(std::round(offsetX));
    lo.gridY = static_cast<int>(std::round(offsetY));
    lo.gridW = static_cast<int>(std::round(viewW * pxPerUnit));
    lo.gridH = static_cast<int>(std::round(viewH * pxPerUnit));
    return lo;
}

void startNewGame(App& app, const Config& cfg) {
    // Finalize + append any existing log to the history store before overwriting it, using the OLD
    // game's score. No-op if there is no live log yet (first-ever game / already-archived game-over).
    // Skipped for debug-scenario runs: those are ephemeral and must never touch the save files (and
    // must not archive themselves into the very store we read scenarios from).
    if (!cfg.debugScenario.enabled)
        finalizeAndAppendHistory(cfg.gameLogPath.c_str(), cfg.historyPath.c_str(), cfg.gameCounterPath.c_str(), app.game ? app.game->getScore() : 0);

    app.game = std::make_unique<Game>(cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    app.renderer = std::make_unique<Renderer>(*app.game);
    app.renderer->setAimConstraints(cfg.aimMinPull, cfg.aimMinAngle);
    app.ballDir = Vec2D<double>(0, 1);
    // Reset aim state to prevent accidental launch from previous clicks
    app.isAiming = false;
    app.aimAnchor = app.game->getBallStartPos();
    app.gameStarted = true;
    // Starting a new game should reset fast-forward/sprint states
    app.sprintActive = false;
    app.fastForwardActive = false;
    app.fastForwardTimer = 0.0;
    app.sprintAvailable = false;
    // Reset round index, write the header, and log the initial (round 0) setup state. Suppressed for
    // debug-scenario runs (see above): they write nothing to disk, so an in-progress real run logged
    // in data/game.json is left untouched while you investigate.
    app.roundIndex = 0;
    app.wasRowShiftAnimating = false;
    if (!cfg.debugScenario.enabled) {
        writeGameLogHeader(cfg.gameLogPath.c_str(), *app.game);
        appendRoundSetup(cfg.gameLogPath.c_str(), *app.game, app.roundIndex);
    }
    // Starting a fresh game cancels any pending restore auto replay
    app.autoReplayPending = false;
    app.autoReplayArmed = false;

    // Debug bug-investigation tool: optionally replace this fresh random board with a logged round to
    // reproduce a saved collision bug. Runs last so it overrides the board/score/ball-start and the
    // auto-replay reset above. No-op (normal New Game) unless cfg.debugScenario.enabled.
    applyDebugScenario(app, cfg);
}

bool tryRestoreFromLog(App& app, const Config& cfg) {
    RestoreResult r = parseRestoreLog(cfg.gameLogPath.c_str(), cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    if (!r.ok) return false;

    // Build game and renderer matching the logged params
    app.game = std::make_unique<Game>(r.gridDim, r.blockWidth, r.ballRadius, r.ballStart);
    app.renderer = std::make_unique<Renderer>(*app.game);
    app.renderer->setAimConstraints(cfg.aimMinPull, cfg.aimMinAngle);
    // Apply blocks from the last logged round state
    for (int y = 0; y < r.gridDim.y; ++y) {
        for (int x = 0; x < r.gridDim.x; ++x) {
            std::size_t idx = (std::size_t)y * (std::size_t)r.gridDim.x + (std::size_t)x;
            if (idx < r.blocks.size()) {
                app.game->setBlock(x, y, r.blocks[idx]);
            }
        }
    }
    // Set ball start to the logged fired position and score to k+1
    app.game->setBallStartPos(r.firedPos);
    app.game->setScore(r.lastRoundIdx + 1);
    app.aimAnchor = app.game->getBallStartPos();

    // Auto-replay ONLY if the game was closed mid-volley (the last entry is a fired shot). If it
    // was closed between rounds, the last entry is an unfired "setup" entry holding the resolved
    // board the player faces -> load it as-is and let the player aim fresh (no replay).
    app.autoReplayPending = r.pendingShot;
    app.autoReplayArmed = false;
    app.autoReplayDir = r.firedDir;
    // roundIndex is the current round (= score-1 = lastRoundIdx); the last log entry IS this round.
    app.roundIndex = r.lastRoundIdx;
    app.wasRowShiftAnimating = false;
    // Mark game as started so Continue is enabled
    app.gameStarted = true;
    return true;
}

bool applyDebugScenario(App& app, const Config& cfg) {
    const Config::DebugScenario& ds = cfg.debugScenario;
    if (!ds.enabled || !app.game) return false;

    // Map the requested game id ("#N") to its physical line in the append-only history store.
    long lineIndex = -1;
    for (const HistoryEntry& e : loadHistory(cfg.historyPath.c_str())) {
        if (e.id == ds.gameId) { lineIndex = e.lineIndex; break; }
    }
    if (lineIndex < 0) {
        std::printf("[debug-scenario] game #%ld not found in %s\n", ds.gameId, cfg.historyPath.c_str());
        return false;
    }

    ReplayData rd = loadGameRecord(cfg.historyPath.c_str(), lineIndex);
    if (!rd.ok || rd.rounds.empty()) {
        std::printf("[debug-scenario] could not load a record for game #%ld\n", ds.gameId);
        return false;
    }

    // Pick the requested round. If it is an unfired "setup" stub (firedDir == [0,0], e.g. the final
    // board a lost game left behind), fall back to the most recent actually-fired round at or before
    // it -- so pointing at the round number shown in the log "just works".
    const ReplayRound* rr = nullptr;
    for (const ReplayRound& r : rd.rounds) {
        if (r.roundIndex > ds.round) break;
        if (!(r.firedDir.x == 0.0 && r.firedDir.y == 0.0)) rr = &r;
    }
    if (!rr) {
        std::printf("[debug-scenario] game #%ld has no fired round at or before %d\n", ds.gameId, ds.round);
        return false;
    }

    // Seed the live board from the logged round (mirrors applyReplayRound's seeding of replayGame).
    Game& g = *app.game;
    g.setScore(rr->roundIndex + 1); // score == balls-per-volley == base block health == round + 1
    const Vec2D<int>& dim = g.getGridDim();
    for (int y = 0; y < dim.y; ++y) {
        for (int x = 0; x < dim.x; ++x) {
            std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(dim.x) + static_cast<std::size_t>(x);
            g.setBlock(x, y, idx < rr->blocks.size() ? rr->blocks[idx] : 0u);
        }
    }
    g.setBallStartPos(rr->firedPos);
    app.aimAnchor = g.getBallStartPos();
    app.roundIndex = rr->roundIndex;

    // Optionally replay the recorded shot. Reuses the restore auto-replay machinery: handleAiming
    // fires app.autoReplayDir on the first in-game frame (no Continue, no logging). fastForward
    // matches the conditions a fast-forward-only bug needs.
    if (ds.autoFire) {
        app.autoReplayDir = rr->firedDir;
        app.autoReplayPending = true;
        app.autoReplayArmed = true;
        app.fastForwardActive = ds.fastForward;
    }

    std::printf("[debug-scenario] game #%ld round %d: score=%d, %s, pos=(%.4f,%.4f) dir=(%.6f,%.6f)\n",
                ds.gameId, rr->roundIndex, rr->roundIndex + 1,
                ds.autoFire ? (ds.fastForward ? "auto-fire+fast-forward" : "auto-fire") : "manual aim",
                rr->firedPos.x, rr->firedPos.y, rr->firedDir.x, rr->firedDir.y);
    return true;
}

void openReplay(App& app, const Config& cfg, long lineIndex, long id) {
    ReplayData rd = loadGameRecord(cfg.historyPath.c_str(), lineIndex);
    app.confirmOpenReplay = false;
    if (!rd.ok || rd.rounds.empty()) return; // unreadable / no rounds: stay on History
    app.replayData = std::move(rd);
    app.replayId = id;
    app.replayRound = 0;
    // A separate Game/Renderer so a live run (app.game) is untouched.
    app.replayGame = std::make_unique<Game>(app.replayData.gridDim, app.replayData.blockWidth,
                                            app.replayData.ballRadius, app.replayData.ballStart);
    app.replayRenderer = std::make_unique<Renderer>(*app.replayGame);
    app.replayRenderer->setAimConstraints(cfg.aimMinPull, cfg.aimMinAngle);
    app.replayNeedsApply = true;
    app.replaySliderDragging = false;
    app.screen = Screen::Replay;
}

void applyReplayRound(App& app) {
    if (!app.replayGame || !app.replayRenderer || app.replayData.rounds.empty()) return;
    int n = static_cast<int>(app.replayData.rounds.size());
    int r = app.replayRound;
    if (r < 0) r = 0; else if (r >= n) r = n - 1;
    app.replayRound = r;

    const ReplayRound& rr = app.replayData.rounds[static_cast<std::size_t>(r)];
    Game& g = *app.replayGame;
    g.setScore(rr.roundIndex + 1); // the block value-gradient depends on score, so match the round
    const Vec2D<int>& dim = app.replayData.gridDim;
    for (int y = 0; y < dim.y; ++y) {
        for (int x = 0; x < dim.x; ++x) {
            std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(dim.x) + static_cast<std::size_t>(x);
            g.setBlock(x, y, idx < rr.blocks.size() ? rr.blocks[idx] : 0u);
        }
    }
    g.setBallStartPos(rr.firedPos);

    // Show the short aim ray only for rounds that were actually fired. Reuse the in-game aim
    // indicator by supplying a pull of length 1 opposite the fired direction (>= aimMinPull, so the
    // dotted ray renders along firedDir).
    bool hasShot = !(rr.firedDir.x == 0.0 && rr.firedDir.y == 0.0);
    Vec2D<double> mouseView = rr.firedPos - rr.firedDir;
    app.replayRenderer->updateAimState(hasShot, rr.firedPos, mouseView, rr.firedDir);
}

void exitReplay(App& app) {
    app.replayGame.reset();
    app.replayRenderer.reset();
    app.replayData = ReplayData{};
    app.replayRound = 0;
    app.confirmExitReplay = false;
    app.replaySliderDragging = false;
    app.screen = Screen::History;
}
