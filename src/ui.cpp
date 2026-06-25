#include "ui.h"
#include "game.h"
#include "renderer.h"   // for app.renderer.reset() on Game Over
#include <algorithm>
#include <cmath>

namespace ui {

void drawShadowText(const char* text, int x, int y, float fontSize, float spacing,
                    Color fg, Color shadow, int dx, int dy) {
    DrawTextEx(GetFontDefault(), text, { (float)(x + dx), (float)(y + dy) }, fontSize, spacing, shadow);
    DrawTextEx(GetFontDefault(), text, { (float)x, (float)y }, fontSize, spacing, fg);
}

void drawRoundedButton(Rectangle r, const char* label, Color bg, Color fg,
                       float roundness, float fontFrac) {
    DrawRectangleRounded(r, roundness, 10, bg);
    int fs = std::max(18, (int)std::lround(r.height * fontFrac));
    float letterSpacing = std::max(1.0f, (float)fs * 0.06f);
    Vector2 lsz = MeasureTextEx(GetFontDefault(), label, (float)fs, letterSpacing);
    int tx = (int)r.x + ((int)r.width - (int)lsz.x) / 2;
    int ty = (int)r.y + ((int)r.height - (int)lsz.y) / 2;
    DrawTextEx(GetFontDefault(), label, { (float)tx, (float)ty }, (float)fs, letterSpacing, fg);
}

void drawGameOver(App& app, const Layout& lo) {
    if (!(app.screen == Screen::GameOver && app.game)) return;

    // Background consistent with menus
    ClearBackground(BACKGROUND_COLOR_1);

    // Title: GAME OVER
    const char* title = "GAME OVER";
    int titleSize = std::max(28, std::min((int)std::lround(lo.pxPerUnit * 0.9), 120));
    float titleSpacing = std::max(1.0f, (float)titleSize * 0.06f);
    Vector2 ts = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing);
    int titleX = (GetScreenWidth() - (int)ts.x) / 2;
    int titleY = lo.gridY + 20 + (int)std::lround(lo.pxPerUnit);
    drawShadowText(title, titleX, titleY, (float)titleSize, titleSpacing, WHITE, BLACK, 2, 2);

    // Score line
    const char* scoreLbl = TextFormat("Score: %d", app.game->getScore());
    int scoreSize = std::max(20, (int)std::lround(titleSize * 0.6));
    float scoreSpacing = std::max(1.0f, (float)scoreSize * 0.06f);
    Vector2 ss = MeasureTextEx(GetFontDefault(), scoreLbl, (float)scoreSize, scoreSpacing);
    int scoreX = (GetScreenWidth() - (int)ss.x) / 2;
    int scoreY = titleY + (int)std::lround(ts.y) + std::max(10, (int)std::lround(lo.pxPerUnit * 0.5));
    drawShadowText(scoreLbl, scoreX, scoreY, (float)scoreSize, scoreSpacing, WHITE, BLACK, 1, 1);

    // Back button styled like the rounded gray menu buttons
    int btnW = std::min(std::max(240, (int)std::lround(lo.pxPerUnit * 3.5)), GetScreenWidth() - 80);
    int btnH = std::max(36, (int)std::lround(lo.pxPerUnit * 0.8));
    int btnX = (GetScreenWidth() - btnW) / 2;
    int btnY = scoreY + (int)std::lround(ss.y) + std::max(20, (int)std::lround(lo.pxPerUnit));
    Rectangle r{ (float)btnX, (float)btnY, (float)btnW, (float)btnH };
    Vector2 mp = GetMousePosition();
    bool hover = CheckCollisionPointRec(mp, r);
    Color bg = hover ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 };
    drawRoundedButton(r, "Back", bg, WHITE, 0.5f, 0.5f);

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hover) {
        app.pressedGameOverBack = true;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (hover && app.pressedGameOverBack) {
            // Return to main menu: clear current game so there is nothing to continue
            app.game.reset();
            app.renderer.reset();
            app.gameStarted = false;
            app.confirmNewGame = false;
            app.confirmConsumeClick = false;
            app.screen = Screen::MainMenu;
        }
        app.pressedGameOverBack = false;
    }
}

void drawSpeedButtons(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (!(app.screen == Screen::InGame && app.game && app.game->isVolleyInProgress() && !app.sprintActive)) return;

    Vec2D<int> cellCenterWin = lo.viewToWin(Vec2D<double>(static_cast<double>(cfg.gridDim.x) - 0.5, static_cast<double>(cfg.gridDim.y) - 0.5));
    int cellPx = static_cast<int>(std::round(app.game->getBlockWidth() * lo.pxPerUnit));
    const int btnSize = std::max(24, static_cast<int>(std::round(cellPx * 0.7)));
    const int bx = cellCenterWin.x - btnSize / 2;
    const int by = cellCenterWin.y - btnSize / 2;
    if (!app.fastForwardActive) {
        if (assets.fast.id != 0) {
            const float iconSize = btnSize * 1.0f;
            Rectangle src{ 0, 0, (float)assets.fast.width, (float)assets.fast.height };
            Rectangle dst{ (float)bx + (btnSize - iconSize) * 0.5f, (float)by + (btnSize - iconSize) * 0.5f, iconSize, iconSize };
            DrawTexturePro(assets.fast, src, dst, { 0, 0 }, 0.0f, WHITE);
        }
    } else if (app.sprintAvailable) {
        if (assets.sprint.id != 0) {
            const float iconSize = btnSize * 1.0f;
            Rectangle src{ 0, 0, (float)assets.sprint.width, (float)assets.sprint.height };
            Rectangle dst{ (float)bx + (btnSize - iconSize) * 0.5f, (float)by + (btnSize - iconSize) * 0.5f, iconSize, iconSize };
            DrawTexturePro(assets.sprint, src, dst, { 0, 0 }, 0.0f, WHITE);
        }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize) {
            app.pressedSpeedButton = true;
        }
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize && app.pressedSpeedButton) {
            if (!app.fastForwardActive) {
                app.fastForwardActive = true;
                app.fastForwardTimer = 0.0;
                app.sprintAvailable = false;
            } else if (app.sprintAvailable) {
                app.sprintActive = true;
                app.fastForwardActive = false;
            }
        }
        app.pressedSpeedButton = false;
    }
}

void drawInGameBackButton(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::InGame) return;

    // Size similar to speed buttons
    int cellPx = static_cast<int>(std::round(app.game->getBlockWidth() * lo.pxPerUnit));
    const int btnSize = std::max(24, static_cast<int>(std::round(cellPx * 0.9)));
    const int paddingX = 12; // from left edge of window
    // Vertical center aligned with score (midway between window top and grid top)
    int gridTopY = lo.viewToWin(Vec2D<double>(0.0, static_cast<double>(cfg.gridDim.y))).y;
    int cy = static_cast<int>(std::round(gridTopY * 0.5));
    int bx = paddingX;
    int by = cy - btnSize / 2;
    if (assets.back.id != 0) {
        Rectangle src{ 0, 0, (float)assets.back.width, (float)assets.back.height };
        Rectangle dst{ (float)bx, (float)by, (float)btnSize, (float)btnSize };
        DrawTexturePro(assets.back, src, dst, { 0, 0 }, 0.0f, WHITE);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize) {
            app.pressedBackInGame = true;
        }
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize && app.pressedBackInGame) {
            // Preserve fast-forward state when returning to main menu
            app.sprintActive = false;
            app.isAiming = false;
            app.screen = Screen::MainMenu;
        }
        app.pressedBackInGame = false;
    }
}

void drawMainMenu(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::MainMenu) return;

    const char* title = "NOT ENOUGH BALLS";
    int titleSize = std::max(28, std::min((int)std::lround(lo.pxPerUnit * 0.9), 140));
    float titleSpacing = std::max(1.0f, (float)titleSize * 0.06f);
    Vector2 ts = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing);
    int titleX = (GetScreenWidth() - (int)ts.x) / 2;
    int titleY = lo.gridY + 20 + (int)std::lround(lo.pxPerUnit);
    drawShadowText(title, titleX, titleY, (float)titleSize, titleSpacing, WHITE, BLACK, 2, 2);

    // Logo image centered directly above the text title
    if (assets.title.id != 0) {
        int targetH = std::max(16, (int)std::lround(titleSize * 2.3));
        float scale = (float)targetH / (float)assets.title.height;
        int dstW = (int)std::lround(assets.title.width * scale);
        int dstH = (int)std::lround(assets.title.height * scale);
        int gap = std::max(6, std::min((int)std::lround(lo.pxPerUnit * 0.25), 16));
        int dstX = (GetScreenWidth() - dstW) / 2;
        int dstY = titleY - gap - dstH + (int)std::lround(lo.pxPerUnit * 0.25);
        Rectangle src{ 0, 0, (float)assets.title.width, (float)assets.title.height };
        Rectangle dst{ (float)dstX, (float)dstY, (float)dstW, (float)dstH };
        DrawTexturePro(assets.title, src, dst, { 0, 0 }, 0.0f, WHITE);
    }

    // Center buttons in the window with dynamic sizing
    float btnRoundness = 0.5f;
    int cellPx = (int)std::lround(lo.pxPerUnit * 0.87);
    int btnH = std::max(36, std::min((int)std::lround(cellPx * 0.95), 112));
    int spacing = std::max(12, std::min((int)std::lround(cellPx * 0.4), 48));
    int btnW = std::min(std::max(240, (int)std::lround(lo.pxPerUnit * 4.0)), GetScreenWidth() - 80);
    int totalH = 4 * btnH + 3 * spacing;
    int startY = (GetScreenHeight() - totalH) / 2;
    startY += (int)std::lround(lo.pxPerUnit); // move buttons down by one view unit
    int cx = (GetScreenWidth() - btnW) / 2;
    for (int i = 0; i < 4; ++i) {
        const char* label = (i == 0) ? "Continue" : (i == 1) ? "New Game" : (i == 2) ? "Customization" : "Settings";
        bool enabled = (i == 0) ? app.gameStarted : true;
        int y = startY + i * (btnH + spacing);
        Rectangle r{ (float)cx, (float)y, (float)btnW, (float)btnH };
        Vector2 mp = GetMousePosition();
        bool hover = enabled && CheckCollisionPointRec(mp, r);
        Color bg = enabled ? (hover ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 }) : Color{ 48, 48, 48, 255 };
        Color fg = enabled ? WHITE : Color{ 160, 160, 160, 255 };
        drawRoundedButton(r, label, bg, fg, btnRoundness, 0.56f);
        // Press latch per button
        if (!app.confirmNewGame && enabled && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && app.pressedMainMenuIndex == -1) {
            Vector2 m = GetMousePosition();
            if (CheckCollisionPointRec(m, r)) app.pressedMainMenuIndex = i;
        }
        if (!app.confirmNewGame && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            Vector2 m = GetMousePosition();
            if (app.pressedMainMenuIndex == i && CheckCollisionPointRec(m, r) && enabled) {
                if (i == 1) { // New Game: confirm only if a run exists
                    if (app.gameStarted) {
                        app.confirmNewGame = true;
                        app.confirmConsumeClick = true; // prevent immediate click-through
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
                    app.screen = Screen::Customization;
                } else if (i == 3) {
                    app.screen = Screen::Settings;
                }
            }
            if (app.pressedMainMenuIndex == i) app.pressedMainMenuIndex = -1;
        }
    }

    // Confirmation modal to start a new game (clears current one)
    if (app.confirmNewGame) {
        // Backdrop overlay
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Color{ 0, 0, 0, 140 });

        // Dialog metrics
        int pad = std::max(12, (int)std::lround(lo.pxPerUnit * 0.35));
        int dlgW = std::min(std::max(360, (int)std::lround(lo.pxPerUnit * 5.5)), GetScreenWidth() - 80);
        int fsMsg = std::max(18, (int)std::lround(lo.pxPerUnit * 0.3));
        const char* line1 = "Start a new game?";
        const char* line2 = "This will clear the current run.";
        Vector2 l1sz_m = MeasureTextEx(GetFontDefault(), line1, (float)fsMsg, 1.0f);
        Vector2 l2sz_m = MeasureTextEx(GetFontDefault(), line2, (float)fsMsg, 1.0f);
        int lineGap = std::max(4, (int)std::lround(fsMsg * 0.25));
        int textBlockH = (int)std::lround(l1sz_m.y) + lineGap + (int)std::lround(l2sz_m.y);
        int btnH2 = std::max(36, (int)std::lround(lo.pxPerUnit * 0.6));
        int btnW2 = (dlgW - pad * 3) / 2;
        int dlgH = pad + textBlockH + pad + btnH2 + pad;
        int dlgX = (GetScreenWidth() - dlgW) / 2;
        int dlgY = (GetScreenHeight() - dlgH) / 2;

        // Dialog panel
        DrawRectangleRounded(Rectangle{ (float)dlgX, (float)dlgY, (float)dlgW, (float)dlgH }, 0.2f, 10, Color{ 46, 46, 46, 255 });

        // Message (two lines, each centered)
        int msgY = dlgY + pad;
        int l1x = dlgX + (dlgW - (int)l1sz_m.x) / 2;
        int l2x = dlgX + (dlgW - (int)l2sz_m.x) / 2;
        float msgSpacing = std::max(1.0f, (float)fsMsg * 0.06f);
        drawShadowText(line1, l1x, msgY, (float)fsMsg, msgSpacing, WHITE, BLACK, 1, 1);
        int line2Y = msgY + (int)std::lround(l1sz_m.y) + lineGap;
        drawShadowText(line2, l2x, line2Y, (float)fsMsg, msgSpacing, WHITE, BLACK, 1, 1);

        // Buttons
        int btnY = dlgY + dlgH - pad - btnH2;
        Rectangle rCancel{ (float)(dlgX + pad), (float)btnY, (float)btnW2, (float)btnH2 };
        Rectangle rStart { (float)(dlgX + pad * 2 + btnW2), (float)btnY, (float)btnW2, (float)btnH2 };
        {
            Vector2 mp = GetMousePosition();
            Color bgC = CheckCollisionPointRec(mp, rCancel) ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 };
            drawRoundedButton(rCancel, "Cancel", bgC, WHITE, 0.5f, 0.5f);
            Color bgS = CheckCollisionPointRec(mp, rStart) ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 };
            drawRoundedButton(rStart, "Start New", bgS, WHITE, 0.5f, 0.5f);
        }

        // Mouse interactions: latch press and require release on the same button
        if (app.confirmConsumeClick) {
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                app.confirmConsumeClick = false;
            }
        } else {
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                Vector2 m = GetMousePosition();
                if (CheckCollisionPointRec(m, rStart)) app.pressedModalButton = 2;
                else if (CheckCollisionPointRec(m, rCancel)) app.pressedModalButton = 1;
                else app.pressedModalButton = 0;
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                Vector2 m = GetMousePosition();
                if (app.pressedModalButton == 2 && CheckCollisionPointRec(m, rStart)) {
                    startNewGame(app, cfg);
                    app.confirmNewGame = false;
                    app.screen = Screen::InGame;
                } else if (app.pressedModalButton == 1 && CheckCollisionPointRec(m, rCancel)) {
                    app.confirmNewGame = false;
                }
                app.pressedModalButton = 0;
            }
        }

        // Keyboard shortcuts
        if (IsKeyPressed(KEY_ENTER)) {
            startNewGame(app, cfg);
            app.confirmNewGame = false;
            app.screen = Screen::InGame;
        } else if (IsKeyPressed(KEY_ESCAPE)) {
            app.confirmNewGame = false;
        }
    }
}

void drawPlaceholder(App& app, const Layout& lo) {
    if (!(app.screen == Screen::Customization || app.screen == Screen::Settings)) return;

    const char* title = (app.screen == Screen::Customization) ? "Customization" : "Settings";
    int titleSize = std::max(24, std::min((int)std::lround(lo.pxPerUnit * 0.7), 96));
    float titleSpacing2 = std::max(1.0f, (float)titleSize * 0.06f);
    Vector2 ts2 = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing2);
    int titleX = (GetScreenWidth() - (int)ts2.x) / 2;
    int titleY = lo.gridY + 40;
    drawShadowText(title, titleX, titleY, (float)titleSize, titleSpacing2, WHITE, BLACK, 2, 2);

    // Back button: match Game Over rounded gray style
    int cellPx = (int)std::lround(lo.pxPerUnit * 0.87);
    int btnH2 = std::max(36, std::min((int)std::lround(cellPx * 0.8), 96));
    int btnW2 = std::min(std::max(200, (int)std::lround(lo.pxPerUnit * 3.2)), GetScreenWidth() - 80);
    int bx = (GetScreenWidth() - btnW2) / 2;
    int by = titleY + (int)std::lround(ts2.y) + 40;
    Rectangle r2{ (float)bx, (float)by, (float)btnW2, (float)btnH2 };
    Vector2 mp2 = GetMousePosition();
    bool hover2 = CheckCollisionPointRec(mp2, r2);
    Color bg2 = hover2 ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 };
    drawRoundedButton(r2, "Back", bg2, WHITE, 0.5f, 0.5f);
    if (hover2 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        app.pressedBackSimple = true;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (hover2 && app.pressedBackSimple) {
            app.screen = Screen::MainMenu;
        }
        app.pressedBackSimple = false;
    }
}

} // namespace ui
