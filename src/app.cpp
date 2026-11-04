#include "app.h"
#include "game.h"
#include "renderer.h"   // raylib-free header (renderer.cpp owns the raylib include), so this TU is raylib-free too
#include "game_log.h"
#include "export_log.h" // auto-export of the record finalized when New Game replaces a live run
#include "settings.h"   // saveSettings: setActiveTheme persists the theme choice
#include "coordinate_transform.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <numeric>
#include <random>

// Out-of-line so the unique_ptr<Game>/<Renderer> members are destroyed where both are complete.
App::App() = default;
App::~App() = default;

// Re-root the persistent-save paths (+ the themes dir) under `dir`. Called once at startup from main() before any
// file I/O, so on Android the paths point at the app-private writable directory and on desktop they
// remain the repo-relative "data/...". See Config::setDataDir doc in app.h.
void Config::setDataDir(const std::string& dir) {
    gameLogPath     = dir + "/game.json";
    historyPath     = dir + "/history.jsonl";
    gameCounterPath = dir + "/game_counter.txt";
    favoritesPath   = dir + "/favorites.txt";
    settingsPath    = dir + "/settings.json";
    themesDir       = dir + "/themes";
    importDropPath  = dir + "/import_theme.json";
    themeOrderPath  = dir + "/theme_order.txt";
    starterSeedPath = dir + "/themes_seeded.txt";
}

void applyGameTuning(Game& g, const Config& cfg) {
    g.setParticlesEnabled(cfg.particlesEnabled);
    g.setRowShiftAnimEnabled(cfg.rowShiftAnimEnabled);
}

void loadActiveTheme(App& app, const Config& cfg) {
    Theme t;
    if (!loadThemeById(cfg.themesDir, cfg.themeId, t)) t = defaultTheme();
    app.theme = t;                          // in place: live renderers point at app.theme/app.pal
    app.pal   = resolvePalette(app.theme);
}

void setActiveTheme(App& app, Config& cfg, const std::string& id) {
    Theme t;
    if (loadThemeById(cfg.themesDir, id, t)) cfg.themeId = id;
    else { t = defaultTheme(); cfg.themeId = DEFAULT_THEME_ID; } // missing/garbage file: back to Default
    app.theme = t;
    app.pal   = resolvePalette(app.theme);
    saveSettings(cfg);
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
    FinalizeResult fin = finalizeAndAppendHistory(cfg.gameLogPath.c_str(), cfg.historyPath.c_str(), cfg.gameCounterPath.c_str(), app.game ? app.game->getScore() : 0);
#if !defined(PLATFORM_ANDROID)
    // A run abandoned via New Game just became a finished record too — auto-export covers it
    // (silently; the game-over path shows its own message). Desktop-only, like the Settings row.
    if (fin.appended && cfg.autoExportFinishedGames) {
        std::string msg;
        exportGameRecord(cfg.historyPath.c_str(), fin.lineIndex, fin.id, msg);
    }
#else
    (void)fin;
#endif

    app.game = std::make_unique<Game>(cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    app.renderer = std::make_unique<Renderer>(*app.game, app.theme, app.pal);
    app.renderer->setAimConstraints(cfg.aimMinPull, cfg.aimMinAngle);
    applyGameTuning(*app.game, cfg);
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
    // Reset round index, write the header, and log the initial (round 0) setup state.
    app.roundIndex = 0;
    app.wasRowShiftAnimating = false;
    writeGameLogHeader(cfg.gameLogPath.c_str(), *app.game);
    appendRoundSetup(cfg.gameLogPath.c_str(), *app.game, app.roundIndex);
    // Starting a fresh game cancels any pending restore auto replay
    app.autoReplayPending = false;
    app.autoReplayArmed = false;
}

bool tryRestoreFromLog(App& app, const Config& cfg) {
    RestoreResult r = parseRestoreLog(cfg.gameLogPath.c_str(), cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    if (!r.ok) return false;

    // Build game and renderer matching the logged params
    app.game = std::make_unique<Game>(r.gridDim, r.blockWidth, r.ballRadius, r.ballStart);
    app.renderer = std::make_unique<Renderer>(*app.game, app.theme, app.pal);
    app.renderer->setAimConstraints(cfg.aimMinPull, cfg.aimMinAngle);
    applyGameTuning(*app.game, cfg);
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
    app.replayRenderer = std::make_unique<Renderer>(*app.replayGame, app.theme, app.pal);
    app.replayRenderer->setAimConstraints(cfg.aimMinPull, cfg.aimMinAngle);
    applyGameTuning(*app.replayGame, cfg); // uniformity; the replay never updates/emits anyway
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

// ── Debug page lifecycle (desktop-only bug-investigation tool) ─────────────────────────────────

void openDebug(App& app, const Config& cfg) {
    // Load the standalone export file as a single record (physical line 0). Unlike the replay
    // viewer, this reads cfg.debugSourcePath (a shared exported game), not the history store.
    app.debugData = loadGameRecord(cfg.debugSourcePath.c_str(), 0);
    app.debugRound = 0;
    app.debugPlaying = false;
    app.debugVolleyLive = false;
    app.debugSliderDragging = false;
    app.pressedDebugArrow = -1;
    app.pressedDebugBack = false;
    app.pressedDebugPlay = false;
    app.debugTrajectory = Path{};
    if (!app.debugData.ok || app.debugData.rounds.empty()) {
        app.debugFileError = std::string("Could not load ") + cfg.debugSourcePath;
        app.debugGame.reset();
        app.debugRenderer.reset();
    } else {
        app.debugFileError.clear();
        applyDebugRound(app, cfg);   // build the game + trajectory now (the render branch needs a Game)
        app.debugNeedsApply = false;
    }
    app.screen = Screen::Debug;
}

void applyDebugRound(App& app, const Config& cfg) {
    if (!app.debugData.ok || app.debugData.rounds.empty()) return;
    int n = static_cast<int>(app.debugData.rounds.size());
    int r = app.debugRound;
    if (r < 0) r = 0; else if (r >= n) r = n - 1;
    app.debugRound = r;

    const ReplayRound& rr = app.debugData.rounds[static_cast<std::size_t>(r)];

    // Rebuild a FRESH Game each time: a completed volley leaves the score bumped and a row-shift
    // animation armed (which would make launchBall no-op), so starting clean is the robust way to
    // re-run a round. The renderer holds a Game&, so it is rebuilt alongside.
    app.debugGame = std::make_unique<Game>(app.debugData.gridDim, app.debugData.blockWidth,
                                           app.debugData.ballRadius, app.debugData.ballStart);
    app.debugRenderer = std::make_unique<Renderer>(*app.debugGame, app.theme, app.pal);
    app.debugRenderer->setAimConstraints(cfg.aimMinPull, cfg.aimMinAngle);
    applyGameTuning(*app.debugGame, cfg); // Debug plays the real physics, so effects settings apply

    Game& g = *app.debugGame;
    g.setScore(rr.roundIndex + 1); // score == balls-per-volley == base block health == round + 1
    const Vec2D<int>& dim = app.debugData.gridDim;
    for (int y = 0; y < dim.y; ++y) {
        for (int x = 0; x < dim.x; ++x) {
            std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(dim.x) + static_cast<std::size_t>(x);
            g.setBlock(x, y, idx < rr.blocks.size() ? rr.blocks[idx] : 0u);
        }
    }
    g.setBallStartPos(rr.firedPos);

    // No dotted aim ray on the Debug page (the full trajectory overlay replaces it); drawAimIndicator
    // then draws only the resting ball marker at the launch origin.
    app.debugRenderer->updateAimState(false, rr.firedPos, rr.firedPos, rr.firedDir);

    // Compute the full initial trajectory from the pristine board for the overlay (empty for an
    // unfired "setup" round).
    bool hasShot = !(rr.firedDir.x == 0.0 && rr.firedDir.y == 0.0);
    if (hasShot) {
        app.debugTrajectory = computeBallPath(rr.firedPos, rr.firedDir, g.getBallRadius(),
                                              g.getBlocks().data(), g.getGridDim(), g.getBlockWidth(), MAX_PATH_BOUNCES);
    } else {
        app.debugTrajectory = Path{};
    }

    app.debugPlaying = false;
    app.debugVolleyLive = false;
}

void stepDebug(App& app, const Config& cfg, double dt) {
    if (!app.debugPlaying || !app.debugVolleyLive || !app.debugGame) return;
    Game& g = *app.debugGame;
    g.update(dt * cfg.speedMultiplier); // base speed only (no fast-forward) so the flight is watchable
    // Volley finished (all balls settled): stop and hold the settled frame; pressing play re-fires.
    if (!g.isVolleyInProgress() && g.getActiveBalls().empty() && g.getReturningBalls().empty()) {
        app.debugPlaying = false;
        app.debugVolleyLive = false;
        // Undo the post-volley score bump so the settled board's color gradient matches the round.
        g.setScore(app.debugData.rounds[static_cast<std::size_t>(app.debugRound)].roundIndex + 1);
    }
}

void toggleDebugPlay(App& app, const Config& cfg) {
    if (!app.debugData.ok || app.debugData.rounds.empty()) return;
    if (app.debugVolleyLive) {
        app.debugPlaying = !app.debugPlaying; // mid-volley: just toggle run/hold
        return;
    }
    // Static or settled frame: (re)build the pristine round and fire the recorded shot.
    applyDebugRound(app, cfg);
    const ReplayRound& rr = app.debugData.rounds[static_cast<std::size_t>(app.debugRound)];
    bool hasShot = !(rr.firedDir.x == 0.0 && rr.firedDir.y == 0.0);
    if (!hasShot || !app.debugGame) return; // nothing to fire (unfired "setup" round)
    app.debugGame->launchBall(rr.firedDir);
    app.debugVolleyLive = true;
    app.debugPlaying = true;
}

void exitDebug(App& app) {
    app.debugGame.reset();
    app.debugRenderer.reset();
    app.debugData = ReplayData{};
    app.debugTrajectory = Path{};
    app.debugFileError.clear();
    app.debugRound = 0;
    app.debugPlaying = false;
    app.debugVolleyLive = false;
    app.debugSliderDragging = false;
    app.pressedDebugArrow = -1;
    app.pressedDebugBack = false;
    app.pressedDebugPlay = false;
    app.screen = Screen::MainMenu;
}

// ── Theme Editor lifecycle ──────────────────────────────────────────────────────────────────────

void seedPreviewScene(Game& g, Renderer& r, const Config& cfg) {
    r.setAimConstraints(cfg.aimMinPull, cfg.aimMinAngle);
    applyGameTuning(g, cfg);
    const Vec2D<int>& dim = cfg.gridDim;
    for (int y = 0; y < dim.y; ++y)             // the constructor seeds a random first row: clear it
        for (int x = 0; x < dim.x; ++x) g.setBlock(x, y, 0u);
    g.setScore(PREVIEW_SCENE_SCORE);

    std::mt19937 rng(std::random_device{}());
    static const int BANDS[7][2] = { { 80, PREVIEW_SCENE_SCORE }, { 60, 80 }, { 40, 60 }, { 30, 40 }, { 20, 30 }, { 10, 20 }, { 1, 10 } };
    std::vector<int> cols(static_cast<std::size_t>(dim.x));
    int y = dim.y - 2;                          // second-from-top row (row dim.y-1 is the empty buffer)
    for (int b = 0; b < 7 && y >= 1; ++b, --y) { // row 0 stays empty: a block there means game over
        std::iota(cols.begin(), cols.end(), 0);
        std::shuffle(cols.begin(), cols.end(), rng);
        std::uniform_int_distribution<int> count(2, 4);
        std::uniform_int_distribution<int> value(BANDS[b][0], BANDS[b][1]);
        const int k = std::min(count(rng), dim.x);
        for (int i = 0; i < k; ++i) g.setBlock(cols[static_cast<std::size_t>(i)], y, static_cast<unsigned int>(value(rng)));
    }
    g.setBallStartPos(cfg.ballStart);

    // Aim ray along a random legal upward direction (comfortably inside the min-angle guard), via
    // the replay trick: a pull of length 1 (>= aimMinPull) opposite the direction.
    std::uniform_real_distribution<double> angle(cfg.aimMinAngle + 0.15, NEB_PI - cfg.aimMinAngle - 0.15);
    const double a = angle(rng);
    const Vec2D<double> dir(std::cos(a), std::sin(a));
    r.updateAimState(true, cfg.ballStart, cfg.ballStart - dir, dir);
}

void seedThemePreview(App& app, const Config& cfg) {
    // A separate Game/Renderer (like Replay/Debug) so a live run is untouched. The renderer draws
    // from the editor's in-progress theme/palette, so every picker drag re-tints it immediately.
    app.previewGame = std::make_unique<Game>(cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    app.previewRenderer = std::make_unique<Renderer>(*app.previewGame, app.editTheme, app.editPal);
    seedPreviewScene(*app.previewGame, *app.previewRenderer, cfg);
}

void ensureHubPreview(App& app, const Config& cfg) {
    if (app.hubPreviewGame && app.hubPreviewRenderer && !app.hubPreviewReseed) return;
    app.hubPreviewGame = std::make_unique<Game>(cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    app.hubPreviewRenderer = std::make_unique<Renderer>(*app.hubPreviewGame, app.theme, app.pal);
    seedPreviewScene(*app.hubPreviewGame, *app.hubPreviewRenderer, cfg);
    app.hubPreviewReseed = false;
}

void openThemeEditor(App& app, const Config& cfg, const Theme& src, const std::string& id, bool isNew) {
    app.editTheme    = src;
    app.editBaseline = src;
    app.editPal      = resolvePalette(app.editTheme);
    app.editId       = isNew ? std::string() : id;
    app.editIsNew    = isNew;
    app.editScroll   = Scroll{};
    app.editCapture  = App::EditCapture::None;
    app.editCaptureTarget = -2;
    app.editOpenPicker    = -1;
    app.editSelectedStop  = 0;
    app.editHsvFor        = -2;
    app.editFocus         = App::EditField::None;
    app.editFocusTarget   = -2;
    app.editBuf.clear();
    app.pressedEditBack = false;
    app.pressedEditSave = false;
    app.confirmDiscardEdit = false;
    app.confirmDiscardConsumeClick = false;
    app.editToastMsg.clear();
    seedThemePreview(app, cfg);
    app.screen = Screen::ThemeEditor;
}

bool themeEditDirty(const App& app) {
    return app.editIsNew || !(app.editTheme == app.editBaseline);
}

bool saveThemeEdits(App& app, Config& cfg, std::string& msg) {
    app.editTheme.name = sanitizeThemeName(app.editTheme.name);
    if (app.editTheme.name.empty()) { msg = "Give the theme a name first"; return false; }
    if (app.editIsNew || app.editId.empty())
        app.editId = uniqueSlug(slugify(app.editTheme.name), app.themes); // ids are immutable from here on
    if (!saveTheme(cfg.themesDir, app.editId, app.editTheme)) {
        msg = "Save failed: " + cfg.themesDir;
        return false;
    }
    const bool created = app.editIsNew;
    app.editIsNew    = false;
    app.editBaseline = app.editTheme;
    if (created) {
        // A theme you just made becomes the one you are playing -- backing out lands on it selected.
        setActiveTheme(app, cfg, app.editId);
    } else if (app.editId == cfg.themeId) {    // editing the active theme: the live game follows
        app.theme = app.editTheme;
        app.pal   = app.editPal;
    }
    app.themesNeedsReload = true;
    msg = "Saved \"" + app.editTheme.name + "\"";
    return true;
}

void exitThemeEditor(App& app) {
    app.previewGame.reset();
    app.previewRenderer.reset();
    app.editCapture  = App::EditCapture::None;
    app.editScroll.dragging = false;
    app.editFocus    = App::EditField::None;
    app.confirmDiscardEdit = false;
    app.themesNeedsReload  = true;
    app.screen = Screen::Customization;
}
