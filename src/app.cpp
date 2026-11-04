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
#include <utility>

// Out-of-line so the unique_ptr<Game>/<Renderer> members are destroyed where both are complete.
App::App() = default;
App::~App() = default;

// Scene's special members live here for the same reason (app.h only forward-declares Game/Renderer).
Scene::Scene() = default;
Scene::~Scene() { reset(); }
Scene::Scene(Scene&& o) noexcept : game(std::move(o.game)), renderer(std::move(o.renderer)) {}
Scene& Scene::operator=(Scene&& o) noexcept {
    if (this != &o) {
        reset();                     // the OLD renderer goes before the OLD game it points at
        game     = std::move(o.game);
        renderer = std::move(o.renderer);
    }
    return *this;
}
void Scene::reset() { renderer.reset(); game.reset(); }

Scene makeScene(const Config& cfg, const Theme& theme, const Palette& pal,
                const Vec2D<int>& gridDim, double blockWidth, double ballRadius, const Vec2D<double>& ballStart) {
    Scene s;
    s.game     = std::make_unique<Game>(gridDim, blockWidth, ballRadius, ballStart);
    s.renderer = std::make_unique<Renderer>(*s.game, theme, pal);
    s.renderer->setAimConstraints(cfg.aimMinPull, cfg.aimMinAngle);
    applyGameTuning(*s.game, cfg);
    return s;
}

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

double fastForwardFactor(const Config& cfg, int score) {
    // Linear-in-score scaling with sensible clamps
    double proposed = 1.0 + cfg.ffPerScore * static_cast<double>(std::max(0, score - 1));
    if (proposed < cfg.minFastForwardFactor) proposed = cfg.minFastForwardFactor;
    if (proposed > cfg.maxFastForwardFactor) proposed = cfg.maxFastForwardFactor;
    return proposed;
}

void resetSpeedState(App& app) {
    app.sprintActive = false;
    app.fastForwardActive = false;
    app.fastForwardTimer = 0.0;
    app.sprintAvailable = false;
}

void pauseToMenu(App& app) {
    app.screen = Screen::MainMenu;
    app.isAiming = false;
    app.sprintActive = false; // stop sprint, but keep the fast-forward preference
}

std::string archiveLiveRun(const App& app, const Config& cfg) {
    FinalizeResult fin = finalizeAndAppendHistory(cfg.gameLogPath.c_str(), cfg.historyPath.c_str(), cfg.gameCounterPath.c_str(),
                                                  app.scene.game ? app.scene.game->getScore() : 0);
    std::string msg;
#if !defined(PLATFORM_ANDROID)
    // Settings: auto-export the freshly-appended record (desktop-only, like the Settings row that
    // enables it).
    if (fin.appended && cfg.autoExportFinishedGames) exportGameRecord(cfg.historyPath.c_str(), fin.lineIndex, fin.id, msg);
#else
    (void)fin;
#endif
    return msg;
}

namespace {
// Write a logged row-major grid into `g`, every cell (a missing entry reads as empty). The restore,
// replay and Debug seeders all go through here.
void seedBoard(Game& g, const std::vector<unsigned int>& blocks, const Vec2D<int>& dim) {
    for (int y = 0; y < dim.y; ++y) {
        for (int x = 0; x < dim.x; ++x) {
            std::size_t idx = static_cast<std::size_t>(y) * static_cast<std::size_t>(dim.x) + static_cast<std::size_t>(x);
            g.setBlock(x, y, idx < blocks.size() ? blocks[idx] : 0u);
        }
    }
}
} // namespace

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
    // A run abandoned via New Game just became a finished record too — auto-export covers it
    // (silently; the game-over path shows its own message).
    archiveLiveRun(app, cfg);

    app.scene = makeScene(cfg, app.theme, app.pal, cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    app.ballDir = Vec2D<double>(0, 1);
    // Reset aim state to prevent accidental launch from previous clicks
    app.isAiming = false;
    app.aimAnchor = app.scene.game->getBallStartPos();
    app.gameStarted = true;
    // Starting a new game should reset fast-forward/sprint states
    resetSpeedState(app);
    // Reset round index, write the header, and log the initial (round 0) setup state.
    app.roundIndex = 0;
    app.wasRowShiftAnimating = false;
    writeGameLogHeader(cfg.gameLogPath.c_str(), *app.scene.game);
    appendRoundSetup(cfg.gameLogPath.c_str(), *app.scene.game, app.roundIndex);
    // Starting a fresh game cancels any pending restore auto replay
    app.autoReplayPending = false;
    app.autoReplayArmed = false;
}

bool tryRestoreFromLog(App& app, const Config& cfg) {
    RestoreResult r = parseRestoreLog(cfg.gameLogPath.c_str(), cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    if (!r.ok) return false;

    // Build game and renderer matching the logged params
    app.scene = makeScene(cfg, app.theme, app.pal, r.gridDim, r.blockWidth, r.ballRadius, r.ballStart);
    // Apply blocks from the last logged round state
    seedBoard(*app.scene.game, r.blocks, r.gridDim);
    // Set ball start to the logged fired position and score to k+1
    app.scene.game->setBallStartPos(r.firedPos);
    app.scene.game->setScore(r.lastRoundIdx + 1);
    app.aimAnchor = app.scene.game->getBallStartPos();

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
    app.history.confirmOpenReplay.open = false;
    if (!rd.ok || rd.rounds.empty()) return; // unreadable / no rounds: stay on History
    app.replay.data = std::move(rd);
    app.replay.id = id;
    app.replay.round = 0;
    // A separate Scene so the live run (app.scene) is untouched. (The tuning is uniformity only; the
    // replay never updates/emits anyway.)
    const ReplayData& d = app.replay.data;
    app.replay.scene = makeScene(cfg, app.theme, app.pal, d.gridDim, d.blockWidth, d.ballRadius, d.ballStart);
    app.replay.needsApply = true;
    app.replay.sliderDragging = false;
    app.screen = Screen::Replay;
}

void applyReplayRound(App& app) {
    if (!app.replay.scene || app.replay.data.rounds.empty()) return;
    int n = static_cast<int>(app.replay.data.rounds.size());
    int r = app.replay.round;
    if (r < 0) r = 0; else if (r >= n) r = n - 1;
    app.replay.round = r;

    const ReplayRound& rr = app.replay.data.rounds[static_cast<std::size_t>(r)];
    Game& g = *app.replay.scene.game;
    g.setScore(rr.roundIndex + 1); // the block value-gradient depends on score, so match the round
    seedBoard(g, rr.blocks, app.replay.data.gridDim);
    g.setBallStartPos(rr.firedPos);

    // Show the short aim ray only for rounds that were actually fired. Reuse the in-game aim
    // indicator by supplying a pull of length 1 opposite the fired direction (>= aimMinPull, so the
    // dotted ray renders along firedDir).
    Vec2D<double> mouseView = rr.firedPos - rr.firedDir;
    app.replay.scene.renderer->updateAimState(rr.hasShot(), rr.firedPos, mouseView, rr.firedDir);
}

void exitReplay(App& app) {
    app.replay = ReplayState{};   // nothing survives a visit: openReplay seeds everything it shows
    app.screen = Screen::History;
}

// ── Debug page lifecycle (desktop-only bug-investigation tool) ─────────────────────────────────

void openDebug(App& app, const Config& cfg) {
    // Load the standalone export file as a single record (physical line 0). Unlike the replay
    // viewer, this reads cfg.debugSourcePath (a shared exported game), not the history store.
    app.debug = DebugState{};
    app.debug.data = loadGameRecord(cfg.debugSourcePath.c_str(), 0);
    if (!app.debug.data.ok || app.debug.data.rounds.empty()) {
        app.debug.fileError = std::string("Could not load ") + cfg.debugSourcePath;
    } else {
        applyDebugRound(app, cfg);   // build the game + trajectory now (the render branch needs a Game)
        app.debug.needsApply = false;
    }
    app.screen = Screen::Debug;
}

void applyDebugRound(App& app, const Config& cfg) {
    if (!app.debug.data.ok || app.debug.data.rounds.empty()) return;
    int n = static_cast<int>(app.debug.data.rounds.size());
    int r = app.debug.round;
    if (r < 0) r = 0; else if (r >= n) r = n - 1;
    app.debug.round = r;

    const ReplayRound& rr = app.debug.data.rounds[static_cast<std::size_t>(r)];

    // Rebuild a FRESH Game each time: a completed volley leaves the score bumped and a row-shift
    // animation armed (which would make launchBall no-op), so starting clean is the robust way to
    // re-run a round. The renderer holds a Game&, so it is rebuilt alongside (one Scene). Debug plays
    // the real physics, so the effects settings makeScene applies matter here.
    const ReplayData& d = app.debug.data;
    app.debug.scene = makeScene(cfg, app.theme, app.pal, d.gridDim, d.blockWidth, d.ballRadius, d.ballStart);

    Game& g = *app.debug.scene.game;
    g.setScore(rr.roundIndex + 1); // score == balls-per-volley == base block health == round + 1
    seedBoard(g, rr.blocks, app.debug.data.gridDim);
    g.setBallStartPos(rr.firedPos);

    // No dotted aim ray on the Debug page (the full trajectory overlay replaces it); drawAimIndicator
    // then draws only the resting ball marker at the launch origin.
    app.debug.scene.renderer->updateAimState(false, rr.firedPos, rr.firedPos, rr.firedDir);

    // Compute the full initial trajectory from the pristine board for the overlay (empty for an
    // unfired "setup" round).
    if (rr.hasShot()) {
        app.debug.trajectory = computeBallPath(rr.firedPos, rr.firedDir, g.getBallRadius(),
                                              g.getBlocks().data(), g.getGridDim(), g.getBlockWidth(), MAX_PATH_BOUNCES);
    } else {
        app.debug.trajectory = Path{};
    }

    app.debug.playing = false;
    app.debug.volleyLive = false;
}

void stepDebug(App& app, const Config& cfg, double dt) {
    if (!app.debug.playing || !app.debug.volleyLive || !app.debug.scene.game) return;
    Game& g = *app.debug.scene.game;
    g.update(dt * cfg.speedMultiplier); // base speed only (no fast-forward) so the flight is watchable
    // Volley finished (all balls settled): stop and hold the settled frame; pressing play re-fires.
    if (!g.isVolleyInProgress() && g.getActiveBalls().empty() && g.getReturningBalls().empty()) {
        app.debug.playing = false;
        app.debug.volleyLive = false;
        // Undo the post-volley score bump so the settled board's color gradient matches the round.
        g.setScore(app.debug.data.rounds[static_cast<std::size_t>(app.debug.round)].roundIndex + 1);
    }
}

void toggleDebugPlay(App& app, const Config& cfg) {
    if (!app.debug.data.ok || app.debug.data.rounds.empty()) return;
    if (app.debug.volleyLive) {
        app.debug.playing = !app.debug.playing; // mid-volley: just toggle run/hold
        return;
    }
    // Static or settled frame: (re)build the pristine round and fire the recorded shot.
    applyDebugRound(app, cfg);
    const ReplayRound& rr = app.debug.data.rounds[static_cast<std::size_t>(app.debug.round)];
    if (!rr.hasShot() || !app.debug.scene.game) return; // nothing to fire (unfired "setup" round)
    app.debug.scene.game->launchBall(rr.firedDir);
    app.debug.volleyLive = true;
    app.debug.playing = true;
}

void exitDebug(App& app) {
    app.debug = DebugState{};   // nothing survives a visit: openDebug reloads everything it shows
    app.screen = Screen::MainMenu;
}

// ── Theme Editor lifecycle ──────────────────────────────────────────────────────────────────────

void seedPreviewScene(Game& g, Renderer& r, const Config& cfg) {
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
    app.editor.preview = makeScene(cfg, app.editTheme, app.editPal, cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    seedPreviewScene(*app.editor.preview.game, *app.editor.preview.renderer, cfg);
}

void ensureHubPreview(App& app, const Config& cfg) {
    if (app.hub.preview && !app.hub.previewReseed) return;
    app.hub.preview = makeScene(cfg, app.theme, app.pal, cfg.gridDim, cfg.blockWidth, cfg.ballRadius, cfg.ballStart);
    seedPreviewScene(*app.hub.preview.game, *app.hub.preview.renderer, cfg);
    app.hub.previewReseed = false;
}

void openThemeEditor(App& app, const Config& cfg, const Theme& src, const std::string& id, bool isNew) {
    app.editTheme    = src;
    app.editBaseline = src;
    app.editPal      = resolvePalette(app.editTheme);
    app.editor       = ThemeEditorState{};   // nothing is remembered across visits (the HSV cache resyncs on use)
    app.editor.id    = isNew ? std::string() : id;
    app.editor.isNew = isNew;
    seedThemePreview(app, cfg);
    app.screen = Screen::ThemeEditor;
}

bool themeEditDirty(const App& app) {
    return app.editor.isNew || !(app.editTheme == app.editBaseline);
}

bool saveThemeEdits(App& app, Config& cfg, std::string& msg) {
    app.editTheme.name = sanitizeThemeName(app.editTheme.name);
    if (app.editTheme.name.empty()) { msg = "Give the theme a name first"; return false; }
    if (app.editor.isNew || app.editor.id.empty())
        app.editor.id = uniqueSlug(slugify(app.editTheme.name), app.hub.themes); // ids are immutable from here on
    if (!saveTheme(cfg.themesDir, app.editor.id, app.editTheme)) {
        msg = "Save failed: " + cfg.themesDir;
        return false;
    }
    const bool created = app.editor.isNew;
    app.editor.isNew    = false;
    app.editBaseline = app.editTheme;
    if (created) {
        // A theme you just made becomes the one you are playing -- backing out lands on it selected.
        setActiveTheme(app, cfg, app.editor.id);
    } else if (app.editor.id == cfg.themeId) {    // editing the active theme: the live game follows
        app.theme = app.editTheme;
        app.pal   = app.editPal;
    }
    app.hub.needsReload = true;
    msg = "Saved \"" + app.editTheme.name + "\"";
    return true;
}

void exitThemeEditor(App& app) {
    app.editor = ThemeEditorState{};   // nothing survives a visit: openThemeEditor seeds everything it shows
    app.hub.needsReload = true;
    app.screen = Screen::Customization;
}
