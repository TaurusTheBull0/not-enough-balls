// Main menu (+ the New Game confirm), the in-game HUD buttons (speed / hamburger) and the Game Over
// screen. Each function draws AND handles its own input, self-guarding on app.screen.
#include "ui_internal.h"
#include "game.h"       // the live Game's score, volley state and block width
#include <algorithm>
#include <cmath>

namespace ui {

void drawGameOver(App& app, const Layout& lo) {
    if (!(app.screen == Screen::GameOver && app.scene.game)) return;
    const RlPalette P = toRl(app.pal);

    // Title: GAME OVER
    const char* title = "GAME OVER";
    int titleSize = std::max(28, std::min((int)std::lround(lo.pxPerUnit * 0.9), 120));
    float titleSpacing = std::max(1.0f, (float)titleSize * 0.06f);
    Vector2 ts = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing);
    int titleX = (GetScreenWidth() - (int)ts.x) / 2;
    int titleY = lo.gridY + 20 + (int)std::lround(lo.pxPerUnit);
    drawShadowText(title, titleX, titleY, (float)titleSize, titleSpacing, P.text, P.shadow, 2, 2);

    // Score line
    const char* scoreLbl = TextFormat("Score: %d", app.scene.game->getScore());
    int scoreSize = std::max(20, (int)std::lround(titleSize * 0.6));
    float scoreSpacing = std::max(1.0f, (float)scoreSize * 0.06f);
    Vector2 ss = MeasureTextEx(GetFontDefault(), scoreLbl, (float)scoreSize, scoreSpacing);
    int scoreX = (GetScreenWidth() - (int)ss.x) / 2;
    int scoreY = titleY + (int)std::lround(ts.y) + std::max(10, (int)std::lround(lo.pxPerUnit * 0.5));
    drawShadowText(scoreLbl, scoreX, scoreY, (float)scoreSize, scoreSpacing, P.text, P.shadow, 1, 1);

    // Back button styled like the rounded gray menu buttons
    int btnW = std::min(std::max(240, (int)std::lround(lo.pxPerUnit * 3.5)), GetScreenWidth() - 80);
    int btnH = std::max(36, (int)std::lround(lo.pxPerUnit * 0.8));
    int btnX = (GetScreenWidth() - btnW) / 2;
    int btnY = scoreY + (int)std::lround(ss.y) + std::max(20, (int)std::lround(lo.pxPerUnit));
    Rectangle r{ (float)btnX, (float)btnY, (float)btnW, (float)btnH };
    Vector2 mp = GetMousePosition();
    bool over = CheckCollisionPointRec(mp, r); // pointer over the button (used by the click latch below)
    Color bg = pressedOver(mp, r) ? P.btnPressed : P.btn;
    drawRoundedButton(r, "Back", bg, P.text, 0.5f, 0.5f);

    // Auto-export result (the Settings toggle), e.g. "Saved: exports/not_enough_balls_game_12.json".
    if (!app.menu.gameOverExportMsg.empty()) {
        int   efs = std::max(14, (int)std::lround(scoreSize * 0.5));
        float esp = std::max(1.0f, (float)efs * 0.06f);
        Vector2 esz = MeasureTextEx(GetFontDefault(), app.menu.gameOverExportMsg.c_str(), (float)efs, esp);
        int ey = btnY + btnH + std::max(10, (int)std::lround(lo.pxPerUnit * 0.25));
        drawShadowText(app.menu.gameOverExportMsg.c_str(), (GetScreenWidth() - (int)esz.x) / 2, ey,
                       (float)efs, esp, P.textDisabled, P.shadow, 1, 1);
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && over) {
        app.menu.pressedGameOverBack = true;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (over && app.menu.pressedGameOverBack) {
            uiClick();
            // Return to main menu: clear current game so there is nothing to continue
            app.scene.reset();
            app.gameStarted = false;
            app.menu.confirmNewGame = ConfirmModal{};
            app.menu.gameOverExportMsg.clear();
            app.screen = Screen::MainMenu;
        }
        app.menu.pressedGameOverBack = false;
    }
}

void drawSpeedButtons(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (!(app.screen == Screen::InGame && app.scene.game && app.scene.game->isVolleyInProgress() && !app.sprintActive)) return;
    const RlPalette P = toRl(app.pal);

    // Settings: left-handed mode mirrors the button from the top-RIGHT buffer cell to the top-LEFT
    // one (row gridDim.y-1 is the always-empty buffer, so both cells are guaranteed clear of blocks).
    const Rectangle btn = speedIconRect(lo.viewToWin, lo.pxPerUnit, cfg.gridDim, cfg.blockWidth, cfg.leftHanded);
    const int bx = (int)btn.x, by = (int)btn.y, btnSize = (int)btn.width;
    // Settings: Skip FF bypasses the fast-forward stage entirely — the button offers sprint the
    // moment the volley starts (gameplay.cpp additionally ignores the FF factor under this flag).
    const bool skipFF = cfg.sprintEnabled && cfg.skipFastForward;
    if (skipFF)                       drawIcon(assets.sprint, btn, P.icon);
    else if (!app.fastForwardActive)  drawIcon(assets.fast, btn, P.icon);
    else if (app.sprintAvailable)     drawIcon(assets.sprint, btn, P.icon);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize) {
            app.menu.pressedSpeedButton = true;
        }
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize && app.menu.pressedSpeedButton) {
            if (skipFF) {
                uiClick();
                app.sprintActive = true;
                app.fastForwardActive = false;
            } else if (!app.fastForwardActive) {
                uiClick();
                app.fastForwardActive = true;
                app.fastForwardTimer = 0.0;
                app.sprintAvailable = false;
            } else if (app.sprintAvailable) {
                uiClick();
                app.sprintActive = true;
                app.fastForwardActive = false;
            }
        }
        app.menu.pressedSpeedButton = false;
    }
}

void drawInGameBackButton(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (!(app.screen == Screen::InGame && app.scene.game)) return;
    const RlPalette P = toRl(app.pal);

    // Size similar to speed buttons
    int cellPx = static_cast<int>(std::round(app.scene.game->getBlockWidth() * lo.pxPerUnit));
    const int btnSize = std::max(14, static_cast<int>(std::round(cellPx * 0.54)));
    const int paddingX = 30; // from left edge of window
    // Vertical center aligned with score (midway between window top and grid top)
    int gridTopY = lo.viewToWin(Vec2D<double>(0.0, static_cast<double>(cfg.gridDim.y))).y;
    int cy = static_cast<int>(std::round(gridTopY * 0.5));
    int bx = paddingX;
    int by = cy - btnSize / 2;
    drawIcon(assets.hamburger, Rectangle{ (float)bx, (float)by, (float)btnSize, (float)btnSize }, P.icon);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize) {
            app.menu.pressedBackInGame = true;
        }
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize && app.menu.pressedBackInGame) {
            uiClick();
            pauseToMenu(app); // keeps the fast-forward preference
        }
        app.menu.pressedBackInGame = false;
    }
}

void drawMainMenu(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::MainMenu) return;
    const RlPalette P = toRl(app.pal);

    const char* title = "NOT ENOUGH BALLS";
    int titleSize = std::max(28, std::min((int)std::lround(lo.pxPerUnit * 0.9), 140));
    float titleSpacing = std::max(1.0f, (float)titleSize * 0.06f);
    Vector2 ts = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing);
    int titleX = (GetScreenWidth() - (int)ts.x) / 2;
    int titleY = lo.gridY + 20 + (int)std::lround(lo.pxPerUnit);
    drawShadowText(title, titleX, titleY, (float)titleSize, titleSpacing, P.text, P.shadow, 2, 2);

    // Logo image centered directly above the text title.
    // Multiplier calibrated to the wordmark's share of the canvas (~84% of height in
    // the current title.png); retune if the asset's margins change.
    if (assets.title.id != 0) {
        int targetH = std::max(16, (int)std::lround(titleSize * 1.6));
        float scale = (float)targetH / (float)assets.title.height;
        int dstW = (int)std::lround(assets.title.width * scale);
        int dstH = (int)std::lround(assets.title.height * scale);
        int gap = std::max(6, std::min((int)std::lround(lo.pxPerUnit * 0.25), 16));
        int dstX = (GetScreenWidth() - dstW) / 2;
        int dstY = titleY - gap - dstH - (int)std::lround(lo.pxPerUnit * 0.05);
        drawIcon(assets.title, Rectangle{ (float)dstX, (float)dstY, (float)dstW, (float)dstH }, P.text); // white-on-alpha wordmark -> the text ink
    }

    // Center buttons in the window with dynamic sizing
    float btnRoundness = 0.5f;
    int cellPx = (int)std::lround(lo.pxPerUnit * 0.87);
    int btnH = std::max(36, std::min((int)std::lround(cellPx * 0.95), 112));
    int spacing = std::max(12, std::min((int)std::lround(cellPx * 0.4), 48));
    int btnW = std::min(std::max(240, (int)std::lround(lo.pxPerUnit * 4.0)), GetScreenWidth() - 80);
    // One extra button on desktop only: the Debug page (Android drops it — the i==5 dispatch is
    // #if'd out below). The five core buttons are ALWAYS centered as a block of five; the desktop
    // Debug button is appended BELOW them and deliberately left OUT of the centering math, so its
    // presence never shifts the other five up (Resume stays clear of the title logo either way).
    const int coreButtons = 5;
    int numButtons = coreButtons;
#if !defined(PLATFORM_ANDROID)
    numButtons = coreButtons + 1; // + Debug, hung below the centered five
#endif
    int totalH = coreButtons * btnH + (coreButtons - 1) * spacing; // center on the five, not numButtons
    int startY = (GetScreenHeight() - totalH) / 2;
    startY += (int)std::lround(lo.pxPerUnit); // move buttons down by one view unit
    int cx = (GetScreenWidth() - btnW) / 2;
    for (int i = 0; i < numButtons; ++i) {
        const char* resumeLabel = (app.gameStarted && app.scene.game)
            ? TextFormat("Resume (%d)", app.scene.game->getScore()) : "Resume";
        const char* label = (i == 0) ? resumeLabel : (i == 1) ? "New Game" : (i == 2) ? "History" : (i == 3) ? "Customization" : (i == 4) ? "Settings" : "Debug";
        bool enabled = (i == 0) ? app.gameStarted : true;
        int y = startY + i * (btnH + spacing);
        Rectangle r{ (float)cx, (float)y, (float)btnW, (float)btnH };
        Vector2 mp = GetMousePosition();
        bool pressed = enabled && pressedOver(mp, r);
        Color bg = enabled ? (pressed ? P.btnPressed : P.btn) : P.btnDisabled;
        Color fg = enabled ? P.text : P.textDisabled;
        drawRoundedButton(r, label, bg, fg, btnRoundness, 0.56f);
        // Press latch per button
        if (!app.menu.confirmNewGame.open && enabled && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && app.menu.pressedButton == -1) {
            Vector2 m = GetMousePosition();
            if (CheckCollisionPointRec(m, r)) app.menu.pressedButton = i;
        }
        if (!app.menu.confirmNewGame.open && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            Vector2 m = GetMousePosition();
            if (app.menu.pressedButton == i && CheckCollisionPointRec(m, r) && enabled) {
                uiClick();
                if (i == 1) { // New Game: confirm only if a run exists
                    if (app.gameStarted) {
                        app.menu.confirmNewGame.raise(); // swallows this same release in the modal
                    } else {
                        startNewGame(app, cfg);
                        app.screen = Screen::InGame;
                    }
                } else if (i == 0 && app.gameStarted) { // Continue
                    if (app.autoReplayPending) {
                        app.autoReplayArmed = true; // arm the one-time replay for this transition
                    }
                    app.screen = Screen::InGame;
                } else if (i == 2) {
                    app.screen = Screen::History;
                    app.history.needsReload = true; // reload the store + reset scroll on entry
                } else if (i == 3) {
                    app.screen = Screen::Customization;
                    app.hub.needsReload = true; // reload data/themes + reset scroll on entry
                    app.hub.scroll = Scroll{};
                    app.hub.previewReseed = true;  // a fresh random preview scene per visit (grid view)
                } else if (i == 4) {
                    app.screen = Screen::Settings;
                    app.settings.scrollReset = true; // reset scroll/latches/toast on entry
#if !defined(PLATFORM_ANDROID)
                } else if (i == 5) {
                    openDebug(app, cfg); // desktop-only Debug page (reads cfg.debugSourcePath)
#endif
                }
            }
            if (app.menu.pressedButton == i) app.menu.pressedButton = -1;
        }
    }

    // Confirmation modal to start a new game (clears the current one): the shared confirm dialog.
    if (app.menu.confirmNewGame.open) {
        ModalResult res = drawConfirmModal(lo, { "Start a new game?", "This will clear the current run." },
                                           "Cancel", "Start New", app.pressedConfirmButton, app.menu.confirmNewGame.consumeClick, P);
        if (res == ModalResult::Confirm) {
            startNewGame(app, cfg);
            app.menu.confirmNewGame.open = false;
            app.screen = Screen::InGame;
        } else if (res == ModalResult::Cancel) {
            app.menu.confirmNewGame.open = false;
        }
    }
}

} // namespace ui
