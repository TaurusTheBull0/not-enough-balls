// Visual smoke harness for the chrome pages (needs raylib + a display; NOT part of the game).
// Opens a window, drives each page for a few frames from synthetic state in a scratch data dir, and
// writes one screenshot per page (ui_smoke_<page>.png), so a change to the palette / hub / editor can
// be eyeballed without clicking through the game.
//
// Every randomly seeded scene (the hub cards, the Theme Editor preview, a new game's first row) is
// overwritten with a FIXED board + aim ray (freezeScene), so the PNGs are byte-reproducible run to run:
// after a refactor, `cmp` against a saved set proves the pixels did not move. Two exceptions:
// ui_smoke_editor_fps.png shows the live FPS readout, and on a busy machine the GPU can round one
// pixel of the color picker's blended gradient one level differently (three shots show the picker).
//
//   cmake --build build --target screenshots    (runs it from the repo root; PNGs in build/screenshots)
//   build/ui_smoke [outDir [width height]]       (from the repo root; outDir defaults to the current directory)
// The scratch data dir is <system temp>/not_enough_balls_ui_smoke, wiped at the start of every run.
#include <raylib.h>
#include <rlgl.h>       // rlDrawRenderBatchActive: flush the frame before reading it back
#include "app.h"
#include "game.h"
#include "renderer.h"
#include "ui.h"
#include "theme_rl.h"
#include "settings.h"
#include "sound.h"      // the Debug branch drains gameplay sound events (a no-op without sound::init)
#include "title_mark.h" // the clock values that hold the menu title mid-bounce
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

// Replace a scene's random board with a fixed layout. `preview` = the editor/hub dummy scene (rows 7..1
// in the value bands seedPreviewScene uses, score PREVIEW_SCENE_SCORE, the dotted aim ray shown);
// otherwise a live game's first row (score 1 values) with the ball resting, no ray.
void freezeScene(Game& g, Renderer& r, const Config& cfg, bool preview) {
    const Vec2D<int>& dim = g.getGridDim();
    for (int y = 0; y < dim.y; ++y)
        for (int x = 0; x < dim.x; ++x) g.setBlock(x, y, 0u);
    if (preview) {
        static const unsigned int ROWS[7][7] = {   // top-down: 80-99, 60-80, 40-60, 30-40, 20-30, 10-20, 1-10
            {  0, 92,  0, 85,  0,  0, 99 },
            { 70,  0,  0, 64, 77,  0,  0 },
            {  0,  0, 45,  0, 58, 41,  0 },
            { 33,  0,  0, 38,  0,  0, 30 },
            {  0, 25, 21,  0,  0, 28,  0 },
            {  0,  0,  0, 12, 19,  0, 15 },
            {  7,  0,  1,  0,  0,  3,  0 },
        };
        for (int b = 0, y = dim.y - 2; b < 7 && y >= 1; ++b, --y)
            for (int x = 0; x < dim.x && x < 7; ++x) g.setBlock(x, y, ROWS[b][x]);
    } else {
        static const unsigned int FIRST_ROW[7] = { 1, 0, 1, 2, 0, 0, 1 };
        for (int x = 0; x < dim.x && x < 7; ++x) g.setBlock(x, dim.y - 2, FIRST_ROW[x]);
    }
    const double a = 1.15;                                   // ~66 degrees: a legal upward aim
    const Vec2D<double> dir(std::cos(a), std::sin(a));
    r.updateAimState(preview, cfg.ballStart, cfg.ballStart - dir, dir);
}

// Seed the scratch history store with the finished-game fixtures (each file is one NDJSON record,
// byte-identical to a history.jsonl line) so the History / Replay pages have rows to show.
void seedHistory(const Config& cfg) {
    std::ofstream h(cfg.historyPath, std::ios::binary | std::ios::trunc);
    for (const char* f : { "tests/fixtures/not_enough_balls_game_3.json", "tests/fixtures/not_enough_balls_game_4.json",
                           "tests/fixtures/not_enough_balls_game_10.json" }) {
        std::ifstream in(f, std::ios::binary);
        std::string line;
        if (std::getline(in, line)) h << line << '\n';
        else std::fprintf(stderr, "ui_smoke: missing fixture %s (run from the repo root)\n", f);
    }
}

} // namespace

int main(int argc, char** argv) {
    Config cfg;
    App app;
    const std::filesystem::path outDir = argc > 1 ? argv[1] : ".";
    std::error_code ec;
    const std::filesystem::path tempDir = std::filesystem::temp_directory_path(ec);
    if (ec) { std::fprintf(stderr, "ui_smoke: no temp directory (%s)\n", ec.message().c_str()); return 2; }
    const std::string dataDir = (tempDir / "not_enough_balls_ui_smoke").string();   // wiped: never a caller's path
    std::filesystem::remove_all(dataDir, ec);
    std::filesystem::create_directories(dataDir, ec);
    std::filesystem::create_directories(outDir, ec);
    cfg.setDataDir(dataDir);

    // Two user themes: a dark green one and a light "paper" one in Classic mode.
    Theme forest; forest.name = "Forest"; forest.background = { 20, 60, 30 }; forest.accent = { 240, 180, 60 }; forest.ball = { 230, 255, 230 };
    forest.blocks = { { 250, 220, 120 }, { 120, 200, 90 }, { 40, 160, 120 }, { 30, 110, 150 }, { 90, 70, 160 } };
    saveTheme(cfg.themesDir, "forest", forest);
    Theme paper; paper.name = "Paper"; paper.background = { 235, 230, 220 }; paper.accent = { 200, 60, 40 }; paper.ball = { 30, 30, 30 };
    paper.ramp = RampMode::Classic;
    saveTheme(cfg.themesDir, "paper", paper);
    Theme mono; mono.name = "Mono"; mono.blocks = { { 255, 255, 255 }, { 0, 0, 0 } };
    saveTheme(cfg.themesDir, "mono", mono);
    Theme cherry; cherry.name = "Cherry"; cherry.background = { 180, 30, 30 }; cherry.accent = { 255, 220, 90 }; cherry.ball = { 255, 240, 240 };
    saveTheme(cfg.themesDir, "cherry", cherry);

    // Three finished games (ids 3, 4, 10) for History / Replay; #4 pinned so the gold star renders.
    seedHistory(cfg);
    toggleFavorite(cfg.favoritesPath.c_str(), 4);

    if (argc > 3) { cfg.windowDim.x = std::atoi(argv[2]); cfg.windowDim.y = std::atoi(argv[3]); }
    int failedShots = 0;
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(cfg.windowDim.x, cfg.windowDim.y, "Not Enough Balls ui_smoke");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    Assets assets;
    ui::loadAssets(assets);
    loadSettings(cfg);
    loadActiveTheme(app, cfg);

    // `frames` runs the page that many frames first: an over-scrolled page needs ~1 s for the scroll
    // spring (real frame time) to settle on its end stop, or the offset in the PNG is timing-dependent.
    auto shot = [&](const char* name, auto&& drawFn, int frames = 4) {
        for (int i = 0; i < frames; ++i) {
            Layout lo = computeLayout(cfg, Vec2D<int>(GetScreenWidth(), GetScreenHeight()));
            BeginDrawing();
            ClearBackground(rl(app.pal.bg));
            drawFn(lo);
            if (i == frames - 1) {
                // Read the last frame back before the swap (what the back buffer holds after it is
                // undefined). LoadImageFromScreen + ExportImage rather than TakeScreenshot, which
                // older raylibs pin to the CWD.
                rlDrawRenderBatchActive();
                Image frame = LoadImageFromScreen();
                const std::string path = (outDir / name).string();
                const bool ok = ExportImage(frame, path.c_str());
                UnloadImage(frame);
                std::printf("%s %s (%dx%d)\n", ok ? "wrote" : "FAILED to write", path.c_str(), GetScreenWidth(), GetScreenHeight());
                if (!ok) ++failedShots;
            }
            EndDrawing();
        }
    };
    // Open the editor on a stored theme and freeze its preview scene.
    auto openEditor = [&](const char* id) {
        Theme t;
        loadThemeById(cfg.themesDir, id, t);
        openThemeEditor(app, cfg, t, id, false);
        freezeScene(*app.editor.preview.game, *app.editor.preview.renderer, cfg, true);
    };

    // Main menu: the title at rest, then mid-rise (the trail under the ball), then just after the landing
    // (the thump, "Balls" swollen, the ripple on its way out).
    app.screen = Screen::MainMenu; app.menu.titlePin = 0.0;
    shot("ui_smoke_menu.png", [&](const Layout& lo) { ui::drawMainMenu(app, cfg, assets, lo); });
    app.menu.titlePin = title::HOP_FIRST_DELAY + 0.24;
    shot("ui_smoke_menu_hop.png", [&](const Layout& lo) { ui::drawMainMenu(app, cfg, assets, lo); });
    app.menu.titlePin = title::HOP_FIRST_DELAY + title::HOP_AIR + 0.22;
    shot("ui_smoke_menu_thump.png", [&](const Layout& lo) { ui::drawMainMenu(app, cfg, assets, lo); });
    app.menu.titlePin = 0.0;   // every later menu shot is at rest too

    app.screen = Screen::Settings; app.settings.scrollReset = true;
    shot("ui_smoke_settings.png", [&](const Layout& lo) { ui::drawSettings(app, cfg, assets, lo); });
    // + the reset-all confirm over a status toast
    app.settings.toast.msg = "Settings reset"; app.settings.toast.until = GetTime() + 60.0;
    app.settings.confirmResetSettings.raise();
    shot("ui_smoke_settings_confirm.png", [&](const Layout& lo) { ui::drawSettings(app, cfg, assets, lo); });
    app.settings.confirmResetSettings.open = false; app.settings.toast.msg.clear();

    app.screen = Screen::Customization; app.hub.needsReload = true; app.hub.previewReseed = true;
    ensureHubPreview(app, cfg);
    freezeScene(*app.hub.preview.game, *app.hub.preview.renderer, cfg, true);
    cfg.themesGridView = false;
    shot("ui_smoke_hub.png", [&](const Layout& lo) { ui::drawCustomization(app, cfg, assets, lo); });
    cfg.themesGridView = true;
    shot("ui_smoke_hub_grid.png", [&](const Layout& lo) { ui::drawCustomization(app, cfg, assets, lo); });
    cfg.themesGridView = false;

    openEditor("forest");
    shot("ui_smoke_editor_top.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); });

    app.editor.openPicker = 1; app.editor.scroll.offset = 700.0f;
    shot("ui_smoke_editor_picker.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); });

    app.editor.openPicker = -1; app.editor.scroll.offset = 100000.0f; // springs back to the bottom: ramp editor + its picker
    shot("ui_smoke_editor_ramp.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); }, 60);

    openEditor("paper");
    app.editor.scroll.offset = 500.0f;
    shot("ui_smoke_editor_paper.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); });

    openEditor("cherry");
    app.editor.openPicker = 1; app.editor.scroll.offset = 600.0f;
    shot("ui_smoke_editor_cherry.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); });
    cfg.fpsOverlay = true;                    // the overlay must follow the IN-EDIT palette
    openEditor("paper");
    shot("ui_smoke_editor_fps.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); ui::drawOverlays(app, cfg, lo); });
    cfg.fpsOverlay = false;
    openEditor("mono");
    shot("ui_smoke_editor_mono.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); }); // a ramp that runs into its own ink

    // In-game look with Forest active (the main.cpp render branch, inlined).
    exitThemeEditor(app);
    setActiveTheme(app, cfg, "forest");
    startNewGame(app, cfg);
    freezeScene(*app.scene.game, *app.scene.renderer, cfg, false);
    app.screen = Screen::InGame;
    shot("ui_smoke_game_forest.png", [&](const Layout& lo) {
        ClearBackground(rl(app.pal.bgMargin));
        DrawRectangle(lo.gridX, lo.gridY, lo.gridW, lo.gridH, rl(app.pal.bg));
        app.scene.renderer->setTransforms(lo.viewToWin, lo.pxPerUnit);
        app.scene.renderer->updateAimState(false, app.aimAnchor, app.aimAnchor, app.ballDir);
        app.scene.renderer->render();
        ui::drawInGameBackButton(app, cfg, assets, lo);
    });

    // Game Over for that run, with the auto-export line under the Back button.
    app.screen = Screen::GameOver; app.menu.gameOverExportMsg = "Saved: exports/not_enough_balls_game_7.json";
    shot("ui_smoke_gameover.png", [&](const Layout& lo) { ui::drawGameOver(app, lo); });
    app.menu.gameOverExportMsg.clear();

    // Main menu with the New Game confirm up (a run exists, so New Game asks first). Default theme from here.
    setActiveTheme(app, cfg, DEFAULT_THEME_ID);
    app.screen = Screen::MainMenu; app.menu.confirmNewGame.raise();
    shot("ui_smoke_menu_confirm.png", [&](const Layout& lo) { ui::drawMainMenu(app, cfg, assets, lo); });
    app.menu.confirmNewGame = ConfirmModal{};

    // History: the three fixture games (one pinned), an export toast up; then the open-replay popup.
    app.screen = Screen::History; app.history.needsReload = true;
    app.history.toast.msg = "Saved: exports/not_enough_balls_game_3.json"; app.history.toast.until = GetTime() + 60.0;
    shot("ui_smoke_history.png", [&](const Layout& lo) { ui::drawHistory(app, cfg, assets, lo); });
    app.history.confirmOpenReplay.raise();
    app.history.pendingReplayLineIndex = 0; app.history.pendingReplayId = 3; app.history.pendingReplayScore = 31;
    app.history.pendingReplayEndedAt = "2026-06-26T10:34:02Z";
    shot("ui_smoke_history_confirm.png", [&](const Layout& lo) { ui::drawHistory(app, cfg, assets, lo); });
    app.history.confirmOpenReplay.open = false; app.history.toast.msg.clear();

    // Replay viewer: game #3 (physical line 0) scrubbed to round 6 (main.cpp's replay branch, inlined).
    openReplay(app, cfg, 0, 3);
    app.replay.round = 5; app.replay.needsApply = true;
    shot("ui_smoke_replay.png", [&](const Layout& lo) {
        ClearBackground(rl(app.pal.bgMargin));
        DrawRectangle(lo.gridX, lo.gridY, lo.gridW, lo.gridH, rl(app.pal.bg));
        if (app.replay.needsApply) { applyReplayRound(app); app.replay.needsApply = false; }
        app.replay.scene.renderer->setTransforms(lo.viewToWin, lo.pxPerUnit);
        app.replay.scene.renderer->renderReplay();
        ui::drawReplay(app, cfg, assets, lo);
    });
    exitReplay(app);

    // Debug page: cfg.debugSourcePath (the game-4 fixture) scrubbed to round 7, the corner-graze repro
    // (main.cpp's Debug branch, inlined — static frame + the full computed trajectory).
    openDebug(app, cfg);
    app.debug.round = 6; app.debug.needsApply = true;
    shot("ui_smoke_debug.png", [&](const Layout& lo) {
        ClearBackground(rl(app.pal.bgMargin));
        DrawRectangle(lo.gridX, lo.gridY, lo.gridW, lo.gridH, rl(app.pal.bg));
        if (app.debug.needsApply) { applyDebugRound(app, cfg); app.debug.needsApply = false; }
        stepDebug(app, cfg, static_cast<double>(GetFrameTime()));
        sound::playGameEvents(app.debug.scene.game->drainSoundEvents());
        app.debug.scene.renderer->setTransforms(lo.viewToWin, lo.pxPerUnit);
        if (app.debug.volleyLive) app.debug.scene.renderer->render(/*drawScoreText=*/false);
        else                     app.debug.scene.renderer->renderReplay();
        app.debug.scene.renderer->drawTrajectory(app.debug.trajectory, 2.0f);
        ui::drawDebug(app, cfg, assets, lo);
    });
    exitDebug(app);

    CloseWindow();
    return failedShots == 0 ? 0 : 1;
}
