// Visual smoke harness for the chrome pages (needs raylib + a display; NOT part of the game).
// Opens a window, drives each page for a few frames from synthetic state in a scratch data dir, and
// writes screenshots (ui_smoke_<page>.png into the CWD — raylib's TakeScreenshot ignores directories),
// so a change to the palette / hub / editor can be eyeballed without clicking through the game.
//
//   g++ -std=c++17 -O2 -Isrc $(ls src/*.cpp | grep -v '/main.cpp') tests/ui_smoke.cpp \
//       $(pkg-config --cflags --libs raylib) -lGL -lm -lpthread -ldl -lrt -lX11 -o tests/ui_smoke
//   tests/ui_smoke [scratchDataDir]     (run from the repo root so assets/ resolve)
#include <raylib.h>
#include "app.h"
#include "game.h"
#include "renderer.h"
#include "ui.h"
#include "theme_rl.h"
#include "settings.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

int main(int argc, char** argv) {
    Config cfg;
    App app;
    const std::string dataDir = argc > 1 ? argv[1] : std::string("/tmp/not_enough_balls_ui_smoke");
    if (dataDir.find("not_enough_balls_ui_smoke") == std::string::npos) {   // it is wiped below: refuse anything else
        std::fprintf(stderr, "ui_smoke: refusing to wipe '%s' (the scratch dir name must contain 'not_enough_balls_ui_smoke')\n", dataDir.c_str());
        return 2;
    }
    std::error_code ec;
    std::filesystem::remove_all(dataDir, ec);
    std::filesystem::create_directories(dataDir, ec);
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

    if (argc > 3) { cfg.windowDim.x = std::atoi(argv[2]); cfg.windowDim.y = std::atoi(argv[3]); }
    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(cfg.windowDim.x, cfg.windowDim.y, "Not Enough Balls ui_smoke");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);
    Assets assets;
    ui::loadAssets(assets);
    loadSettings(cfg);
    loadActiveTheme(app, cfg);

    auto shot = [&](const char* name, auto&& drawFn) {
        for (int i = 0; i < 4; ++i) {
            Layout lo = computeLayout(cfg, Vec2D<int>(GetScreenWidth(), GetScreenHeight()));
            BeginDrawing();
            ClearBackground(rl(app.pal.bg));
            drawFn(lo);
            EndDrawing();
        }
        TakeScreenshot(name);
        std::printf("wrote %s (%dx%d)\n", name, GetScreenWidth(), GetScreenHeight());
    };

    app.screen = Screen::MainMenu;
    shot("ui_smoke_menu.png", [&](const Layout& lo) { ui::drawMainMenu(app, cfg, assets, lo); });

    app.screen = Screen::Settings; app.settingsScrollReset = true;
    shot("ui_smoke_settings.png", [&](const Layout& lo) { ui::drawSettings(app, cfg, assets, lo); });

    app.screen = Screen::Customization; app.themesNeedsReload = true; app.hubPreviewReseed = true;
    cfg.themesGridView = false;
    shot("ui_smoke_hub.png", [&](const Layout& lo) { ui::drawCustomization(app, cfg, assets, lo); });
    cfg.themesGridView = true;
    shot("ui_smoke_hub_grid.png", [&](const Layout& lo) { ui::drawCustomization(app, cfg, assets, lo); });
    cfg.themesGridView = false;

    Theme t;
    loadThemeById(cfg.themesDir, "forest", t);
    openThemeEditor(app, cfg, t, "forest", false);
    shot("ui_smoke_editor_top.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); });

    app.editOpenPicker = 1; app.editScroll.offset = 700.0f;
    shot("ui_smoke_editor_picker.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); });

    app.editOpenPicker = -1; app.editScroll.offset = 100000.0f; // clamps to the bottom: ramp editor + its picker
    shot("ui_smoke_editor_ramp.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); });

    loadThemeById(cfg.themesDir, "paper", t);
    openThemeEditor(app, cfg, t, "paper", false);
    app.editScroll.offset = 500.0f;
    shot("ui_smoke_editor_paper.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); });

    loadThemeById(cfg.themesDir, "cherry", t);
    openThemeEditor(app, cfg, t, "cherry", false);
    app.editOpenPicker = 1; app.editScroll.offset = 600.0f;
    shot("ui_smoke_editor_cherry.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); });
    cfg.fpsOverlay = true;                    // the overlay must follow the IN-EDIT palette
    loadThemeById(cfg.themesDir, "paper", t);
    openThemeEditor(app, cfg, t, "paper", false);
    shot("ui_smoke_editor_fps.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); ui::drawOverlays(app, cfg, lo); });
    cfg.fpsOverlay = false;
    loadThemeById(cfg.themesDir, "mono", t);
    openThemeEditor(app, cfg, t, "mono", false);
    shot("ui_smoke_editor_mono.png", [&](const Layout& lo) { ui::drawThemeEditor(app, cfg, assets, lo); }); // a ramp that runs into its own ink

    // In-game look with Forest active (the main.cpp render branch, inlined).
    exitThemeEditor(app);
    setActiveTheme(app, cfg, "forest");
    startNewGame(app, cfg);
    app.screen = Screen::InGame;
    shot("ui_smoke_game_forest.png", [&](const Layout& lo) {
        ClearBackground(rl(app.pal.bgMargin));
        DrawRectangle(lo.gridX, lo.gridY, lo.gridW, lo.gridH, rl(app.pal.bg));
        app.renderer->setTransforms(lo.viewToWin, lo.winToView, lo.pxPerUnit, lo.marginLeft, lo.marginRight, lo.marginTop, lo.marginBottom);
        app.renderer->updateAimState(false, app.aimAnchor, app.aimAnchor, app.ballDir);
        app.renderer->render();
        ui::drawInGameBackButton(app, cfg, assets, lo);
    });

    CloseWindow();
    return 0;
}
