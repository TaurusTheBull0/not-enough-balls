#include <raylib.h>
#include "app.h"        // Config / App / Layout / FrameInput
#include "renderer.h"   // main drives Renderer directly (app.scene.renderer->...)
#include "gameplay.h"
#include "settings.h"   // loadSettings over the Config defaults at startup
#include "sound.h"
#include "ui.h"
#include "theme_rl.h"   // rl(): palette roles -> raylib Color for the per-frame clear
#include <algorithm>
#include <string>
#include <filesystem>
#include <system_error>
#if defined(PLATFORM_ANDROID)
#include "raymob.h"     // Raymob template: GetAndroidApp() -> struct android_app* (writable storage path)
#endif

// Entry point + per-frame dispatch loop. Everything substantive lives in the modules:
//   app.*         config / session state / layout / restore + new-game / replay / debug / editor lifecycles
//   game_log.*    JSON save/restore + the history store;  export_log.*  standalone exports/imports
//   settings.*    player settings persistence;            theme.*       color themes + the palette
//   gameplay.*    aiming, sprint/fast-forward stepping, game-over, round logging
//   renderer.*    the board drawing;                       sound.*       cues + the burst limiter
//   ui.h + ui_<page>.cpp  every screen's immediate-mode chrome (ui_widgets.cpp holds the shared widgets)

#if !defined(PLATFORM_ANDROID)
// The window is designed at Config::windowDim, which is taller than most laptop screens. Called while
// the window is still hidden: on a monitor too small for it, shrink it in proportion and center it.
static void fitWindowToMonitor()
{
    constexpr double FIT = 0.85;   // of the monitor: leaves room for a title bar and a taskbar or dock
    const int monitor = GetCurrentMonitor();
    const int monitorW = GetMonitorWidth(monitor), monitorH = GetMonitorHeight(monitor);
    const int w = GetScreenWidth(), h = GetScreenHeight();
    if (monitorW <= 0 || monitorH <= 0 || w <= 0 || h <= 0) return;
    const double scale = std::min(FIT * monitorW / w, FIT * monitorH / h);
    if (scale >= 1.0) return;
    const int fitW = static_cast<int>(w * scale), fitH = static_cast<int>(h * scale);
    const Vector2 origin = GetMonitorPosition(monitor);
    SetWindowSize(fitW, fitH);
    SetWindowPosition(static_cast<int>(origin.x) + (monitorW - fitW) / 2,
                      static_cast<int>(origin.y) + (monitorH - fitH) / 2);
}
#endif

int main()
{
#if !defined(PLATFORM_ANDROID)
    // assets/, data/ and exports/ are reached by relative paths. Started from another directory (a file
    // manager, a shortcut), run from the executable's own folder instead.
    if (!DirectoryExists("assets")) ChangeDirectory(GetApplicationDirectory());
#endif

    Config cfg;
    App app;

    // Window setup
#if defined(PLATFORM_ANDROID)
    SetConfigFlags(FLAG_MSAA_4X_HINT);                       // no resizable windows on Android
#else
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_WINDOW_HIDDEN);   // shown once it fits
#endif
    InitWindow(cfg.windowDim.x, cfg.windowDim.y, "Not Enough Balls");   // size is ignored on Android (fullscreen)
#if !defined(PLATFORM_ANDROID)
    fitWindowToMonitor();
    ClearWindowState(FLAG_WINDOW_HIDDEN);
#endif
    // ESC cancels modals and text fields, so it must not also be raylib's default exit key: the
    // window's close button quits.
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
    // std::ofstream (which bypasses raylib's asset manager and hits the real filesystem), so every save
    // path must point at the app-private internal storage -- the only writable location -- which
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
    // Theme (cfg.themeId -> app.theme/pal, BEFORE any Renderer exists — the restore below builds one),
    // frame cap, and the saved mute/volume, all from the first frame.
    ui::applySettingsSideEffects(app, cfg);

    // Restore a saved run if present (no-op otherwise)
    (void)tryRestoreFromLog(app, cfg);

    while (!WindowShouldClose())
    {
        Layout lo = computeLayout(cfg, Vec2D<int>(GetScreenWidth(), GetScreenHeight()));

#if !defined(PLATFORM_ANDROID)
        // Minimize -> bounce to the main menu (soft pause), keeping the run intact. On Android raylib
        // auto-pauses the render loop when the app is backgrounded, so the run is preserved without this.
        if (IsWindowMinimized() && app.screen == Screen::InGame) pauseToMenu(app);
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
            in.dt = static_cast<double>(GetFrameTime());
        }

        // Round / simulation control (in-game only)
        if (app.screen == Screen::InGame && app.scene.game) {
            gameplay::handleAiming(app, cfg, in);
            gameplay::stepSimulation(app, cfg, in);
            gameplay::checkGameOver(app, cfg);
            gameplay::maybeLogResolvedRound(app, cfg);
        }

        // Sound: drain the frame's accumulated gameplay events into one bounded burst (the sprint
        // busy-loop may have run thousands of updates). Unconditional: idle frames just drain
        // all-zero batches.
        if (app.scene.game) sound::playGameEvents(app.scene.game->drainSoundEvents());

        BeginDrawing();
        if (app.screen == Screen::InGame || app.screen == Screen::Replay || app.screen == Screen::Debug) {
            // In game / replay / debug: differentiate margins (pal.bgMargin) from the board (pal.bg)
            ClearBackground(rl(app.pal.bgMargin));
            DrawRectangle(lo.gridX, lo.gridY, lo.gridW, lo.gridH, rl(app.pal.bg));
        } else {
            ClearBackground(rl(app.pal.bg));
        }

        // Board (Renderer owns all in-grid drawing)
        if (app.screen == Screen::InGame && app.scene) {
            app.scene.renderer->setTransforms(lo.viewToWin, lo.pxPerUnit);
            app.scene.renderer->updateAimState(app.isAiming, app.aimAnchor, in.mouseView, app.ballDir);
            app.scene.renderer->render();
        }

        // Replay: a separate seeded Game/Renderer drawn as a static frame (blocks + ball + aim ray)
        if (app.screen == Screen::Replay && app.replay.scene) {
            if (app.replay.needsApply) { applyReplayRound(app); app.replay.needsApply = false; }
            app.replay.scene.renderer->setTransforms(lo.viewToWin, lo.pxPerUnit);
            app.replay.scene.renderer->renderReplay();
        }

        // Debug page: a separate seeded Game/Renderer. Steps the real physics while playing, draws the
        // live sim (or the static pre-fire frame), and overlays the full computed trajectory.
        if (app.screen == Screen::Debug && app.debug.scene) {
            if (app.debug.needsApply) { applyDebugRound(app, cfg); app.debug.needsApply = false; }
            stepDebug(app, cfg, in.dt);
            sound::playGameEvents(app.debug.scene.game->drainSoundEvents()); // Debug play sounds like real play
            app.debug.scene.renderer->setTransforms(lo.viewToWin, lo.pxPerUnit);
            if (app.debug.volleyLive) app.debug.scene.renderer->render(/*drawScoreText=*/false);
            else                     app.debug.scene.renderer->renderReplay();
            app.debug.scene.renderer->drawTrajectory(app.debug.trajectory, 2.0f);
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
