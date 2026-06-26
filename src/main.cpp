#ifdef _WIN32
extern "C" __declspec(dllimport) int __stdcall FreeConsole(void);
#endif
#include <raylib.h>
#include "app.h"        // included after raylib so its #undef PI wins
#include "renderer.h"   // main drives Renderer directly (app.renderer->...)
#include "gameplay.h"
#include "ui.h"

// Entry point + per-frame dispatch loop. Everything substantive lives in the modules:
//   app.*       config / session state / layout / restore + new-game lifecycle
//   game_log.*  JSON save/restore
//   gameplay.*  aiming, sprint/fast-forward stepping, game-over, round logging
//   renderer.*  the board drawing
//   ui.*        menus, modals, Game Over screen, HUD buttons (the "chrome")

int main()
{
    #ifdef _WIN32
        FreeConsole();
    #endif

    Config cfg;
    App app;

    // Window setup
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(cfg.windowDim.x, cfg.windowDim.y, "Not Enough Balls");
    {
        Image icon = LoadImage("assets/icon.png");
        if (icon.data != nullptr) SetWindowIcon(icon);
        UnloadImage(icon);
    }
    SetTargetFPS(60);

    // Assets (textures require the GL context, so load after InitWindow and unload before close)
    Assets assets;
    assets.sprint    = LoadTexture("assets/sprint.png");
    assets.fast      = LoadTexture("assets/fast_forward.png");
    assets.hamburger = LoadTexture("assets/hamburger.png");
    assets.back      = LoadTexture("assets/back.png");
    assets.title     = LoadTexture("assets/title.png");
    assets.favorite  = LoadTexture("assets/favorite.png");
    assets.del       = LoadTexture("assets/delete.png");

    // Restore a saved run if present (no-op otherwise)
    (void)tryRestoreFromLog(app, cfg);

    while (!WindowShouldClose())
    {
        Layout lo = computeLayout(cfg, Vec2D<int>(GetScreenWidth(), GetScreenHeight()));

        // Minimize -> bounce to the main menu (soft pause), keeping the run intact
        if (IsWindowMinimized() && app.screen == Screen::InGame) {
            app.screen = Screen::MainMenu;
            app.isAiming = false;
            app.sprintActive = false; // stop sprint, but keep fast-forward preference
        }

        // Sample input once per frame so the raylib-free gameplay module never polls raylib.
        FrameInput in;
        {
            Vector2 mp = GetMousePosition();
            in.mouseWin = Vec2D<int>(static_cast<int>(mp.x), static_cast<int>(mp.y));
            in.mouseView = lo.winToView(in.mouseWin);
            in.mouseLeftPressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
            in.mouseLeftDown = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
            in.mouseLeftReleased = IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
            in.keyEnterPressed = IsKeyPressed(KEY_ENTER);
            in.keyEscapePressed = IsKeyPressed(KEY_ESCAPE);
            in.dt = static_cast<double>(GetFrameTime());
            in.windowMinimized = IsWindowMinimized();
        }

        // Round / simulation control (in-game only)
        if (app.screen == Screen::InGame && app.game) {
            gameplay::handleAiming(app, cfg, in);
            gameplay::stepSimulation(app, cfg, in);
            gameplay::checkGameOver(app, cfg);
            gameplay::maybeLogResolvedRound(app, cfg);
        }

        BeginDrawing();
        if (app.screen == Screen::InGame || app.screen == Screen::Replay) {
            // In game / replay: differentiate margins (BACKGROUND_COLOR_2) from grid (BACKGROUND_COLOR_1)
            ClearBackground(BACKGROUND_COLOR_2);
            DrawRectangle(lo.gridX, lo.gridY, lo.gridW, lo.gridH, BACKGROUND_COLOR_1);
        } else {
            ClearBackground(BACKGROUND_COLOR_1);
        }

        // Board (Renderer owns all in-grid drawing)
        if (app.screen == Screen::InGame && app.game && app.renderer) {
            app.renderer->setTransforms(lo.viewToWin, lo.winToView, lo.pxPerUnit, lo.marginLeft, lo.marginRight, lo.marginTop, lo.marginBottom);
            app.renderer->updateAimState(app.isAiming, app.aimAnchor, in.mouseView, app.ballDir);
            app.renderer->render();
        }

        // Replay: a separate seeded Game/Renderer drawn as a static frame (blocks + ball + aim ray)
        if (app.screen == Screen::Replay && app.replayGame && app.replayRenderer) {
            if (app.replayNeedsApply) { applyReplayRound(app); app.replayNeedsApply = false; }
            app.replayRenderer->setTransforms(lo.viewToWin, lo.winToView, lo.pxPerUnit, lo.marginLeft, lo.marginRight, lo.marginTop, lo.marginBottom);
            app.replayRenderer->renderReplay();
        }

        // Chrome: each self-guards on app.screen. Order preserved from the original loop, with
        // resetSpeedFlagsAtVolleyEnd kept exactly between the speed buttons and the back button.
        ui::drawGameOver(app, lo);
        ui::drawSpeedButtons(app, cfg, assets, lo);
        gameplay::resetSpeedFlagsAtVolleyEnd(app);
        ui::drawInGameBackButton(app, cfg, assets, lo);
        ui::drawDebugIndicator(app, cfg, lo);
        ui::drawMainMenu(app, cfg, assets, lo);
        ui::drawPlaceholder(app, assets, lo);
        ui::drawHistory(app, cfg, assets, lo);
        ui::drawReplay(app, cfg, assets, lo);

        EndDrawing();
    }

    if (assets.sprint.id != 0)    UnloadTexture(assets.sprint);
    if (assets.fast.id != 0)      UnloadTexture(assets.fast);
    if (assets.hamburger.id != 0) UnloadTexture(assets.hamburger);
    if (assets.back.id != 0)      UnloadTexture(assets.back);
    if (assets.title.id != 0)     UnloadTexture(assets.title);
    if (assets.favorite.id != 0)  UnloadTexture(assets.favorite);
    if (assets.del.id != 0)       UnloadTexture(assets.del);
    CloseWindow();
    return 0;
}
