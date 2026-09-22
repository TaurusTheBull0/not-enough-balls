#ifdef _WIN32
extern "C" __declspec(dllimport) int __stdcall FreeConsole(void);
#endif
#include <raylib.h>
#include "app.h"        // included after raylib so its #undef PI wins
#include "renderer.h"   // main drives Renderer directly (app.renderer->...)
#include "gameplay.h"
#include "settings.h"   // loadSettings over the Config defaults at startup
#include "sound.h"
#include "ui.h"
#include "theme_rl.h"   // rl(): palette roles -> raylib Color for the per-frame clear
#include <string>
#include <filesystem>
#include <system_error>
#if defined(PLATFORM_ANDROID)
#include "raymob.h"     // Raymob template: GetAndroidApp() -> struct android_app* (writable storage path)
#endif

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
#if defined(PLATFORM_ANDROID)
    SetConfigFlags(FLAG_MSAA_4X_HINT);                       // no resizable windows on Android
#else
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
#endif
    InitWindow(cfg.windowDim.x, cfg.windowDim.y, "Not Enough Balls");   // size is ignored on Android (fullscreen)
    // raylib's default exit key is ESC, which used to quit the desktop build outright — even from a
    // confirm modal (whose ESC-cancel branch therefore never mattered). ESC now only cancels modals /
    // text fields; quit via the window close button.
    SetExitKey(KEY_NULL);
#if !defined(PLATFORM_ANDROID)
    {
        Image icon = LoadImage("assets/icon.png");           // desktop window icon; Android uses the manifest/mipmap
        if (icon.data != nullptr) SetWindowIcon(icon);
        UnloadImage(icon);
    }
#endif

    // Audio: open the device and load the assets/sounds/*.ogg cues. If the device fails to open
    // (e.g. headless), every sound:: call degrades to a silent no-op — the game runs fine muted.
    InitAudioDevice();
    sound::init();

    // Assets (textures require the GL context, so load after InitWindow and unload before close).
    // Every icon PNG is pure white on alpha (assets/ were converted), so a tint is the displayed color.
    Assets assets;
    ui::loadAssets(assets);

    // Resolve the writable data directory and ensure it exists BEFORE any save I/O. On desktop this is
    // the repo-relative "data/" (behavior unchanged). On Android, the save files are written with plain
    // std::ofstream (which bypasses raylib's asset manager and hits the real filesystem), so the four
    // paths must point at the app-private internal storage -- the only writable location -- which
    // Raymob's GetAndroidApp() exposes. Creating the directory is essential: game_log's writes silently
    // no-op if it is missing, so saves would vanish without it.
    {
#if defined(PLATFORM_ANDROID)
        std::string dataDir = std::string(GetAndroidApp()->activity->internalDataPath) + "/data";
#else
        std::string dataDir = "data";
#endif
        std::error_code ec;
        std::filesystem::create_directories(dataDir, ec);    // no-op if it already exists; never throws
        cfg.setDataDir(dataDir);
    }

    // Player settings: overlay data/settings.json onto the Config defaults. Must run after the
    // data-dir seam above (so the path is re-rooted on Android) and before the restore below (so
    // effects tuning is already loaded when the restored Game is built).
    loadSettings(cfg);
    // Starter themes: install the ones this device has never been offered (see theme.h). Needs the
    // asset manager, so it must follow InitWindow; the lambda is the only raylib in this path.
    seedStarterThemes(cfg.themesDir, cfg.starterSeedPath, cfg.themeOrderPath, [](const char* assetPath) {
        char* txt = LoadFileText(assetPath);          // Android: reads the APK via the asset manager
        std::string out = (txt != nullptr) ? txt : "";
        if (txt != nullptr) UnloadFileText(txt);
        return out;
    });
    loadActiveTheme(app, cfg); // cfg.themeId -> app.theme/pal, BEFORE any Renderer exists (restore below)
    SetTargetFPS(cfg.targetFps); // 0 = uncapped
    sound::applyVolume(cfg);     // saved mute/volume applies from the first frame

    // Restore a saved run if present (no-op otherwise)
    (void)tryRestoreFromLog(app, cfg);

    while (!WindowShouldClose())
    {
        Layout lo = computeLayout(cfg, Vec2D<int>(GetScreenWidth(), GetScreenHeight()));

#if !defined(PLATFORM_ANDROID)
        // Minimize -> bounce to the main menu (soft pause), keeping the run intact. On Android raylib
        // auto-pauses the render loop when the app is backgrounded, so the run is preserved without this.
        if (IsWindowMinimized() && app.screen == Screen::InGame) {
            app.screen = Screen::MainMenu;
            app.isAiming = false;
            app.sprintActive = false; // stop sprint, but keep fast-forward preference
        }
#endif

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

        // Sound: drain the frame's accumulated gameplay events into one bounded burst (the sprint
        // busy-loop may have run thousands of updates). Unconditional: idle frames just drain
        // all-zero batches.
        if (app.game) sound::playGameEvents(app.game->drainSoundEvents());

        BeginDrawing();
        if (app.screen == Screen::InGame || app.screen == Screen::Replay || app.screen == Screen::Debug) {
            // In game / replay / debug: differentiate margins (pal.bgMargin) from the board (pal.bg)
            ClearBackground(rl(app.pal.bgMargin));
            DrawRectangle(lo.gridX, lo.gridY, lo.gridW, lo.gridH, rl(app.pal.bg));
        } else {
            ClearBackground(rl(app.pal.bg));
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

        // Debug page: a separate seeded Game/Renderer. Steps the real physics while playing, draws the
        // live sim (or the static pre-fire frame), and overlays the full computed trajectory.
        if (app.screen == Screen::Debug && app.debugGame && app.debugRenderer) {
            if (app.debugNeedsApply) { applyDebugRound(app, cfg); app.debugNeedsApply = false; }
            stepDebug(app, cfg, in.dt);
            sound::playGameEvents(app.debugGame->drainSoundEvents()); // Debug play sounds like real play
            app.debugRenderer->setTransforms(lo.viewToWin, lo.winToView, lo.pxPerUnit, lo.marginLeft, lo.marginRight, lo.marginTop, lo.marginBottom);
            if (app.debugVolleyLive) app.debugRenderer->render(/*drawScoreText=*/false);
            else                     app.debugRenderer->renderReplay();
            app.debugRenderer->drawTrajectory(app.debugTrajectory, Color{ 90, 220, 240, 200 }, 2.0f);
        }

        // Chrome: each self-guards on app.screen. Order preserved from the original loop, with
        // resetSpeedFlagsAtVolleyEnd kept exactly between the speed buttons and the back button.
        ui::drawGameOver(app, lo);
        ui::drawSpeedButtons(app, cfg, assets, lo);
        gameplay::resetSpeedFlagsAtVolleyEnd(app);
        ui::drawInGameBackButton(app, cfg, assets, lo);
        ui::drawMainMenu(app, cfg, assets, lo);
        ui::drawCustomization(app, cfg, assets, lo); // themes hub (mutates cfg.themeId)
        ui::drawSettings(app, cfg, assets, lo);   // mutates cfg (the settings ARE the Config fields)
        ui::drawHistory(app, cfg, assets, lo);
        ui::drawReplay(app, cfg, assets, lo);
        ui::drawDebug(app, cfg, assets, lo);
        ui::drawThemeEditor(app, cfg, assets, lo);   // clears with the IN-EDIT palette itself
        ui::drawOverlays(app, cfg, lo);           // FPS / engine-stats overlays; drawn last, on top

        EndDrawing();
    }

    ui::unloadAssets(assets);
    sound::shutdown();
    CloseAudioDevice();
    CloseWindow();
    return 0;
}
