#include "ui.h"
#include "game.h"
#include "renderer.h"   // for app.renderer.reset() on Game Over
#include "export_log.h" // exportGameRecord() for the History row's export button
#include <algorithm>
#include <cmath>
#include <string>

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
    const int btnSize = std::max(14, static_cast<int>(std::round(cellPx * 0.54)));
    const int paddingX = 30; // from left edge of window
    // Vertical center aligned with score (midway between window top and grid top)
    int gridTopY = lo.viewToWin(Vec2D<double>(0.0, static_cast<double>(cfg.gridDim.y))).y;
    int cy = static_cast<int>(std::round(gridTopY * 0.5));
    int bx = paddingX;
    int by = cy - btnSize / 2;
    if (assets.hamburger.id != 0) {
        Rectangle src{ 0, 0, (float)assets.hamburger.width, (float)assets.hamburger.height };
        Rectangle dst{ (float)bx, (float)by, (float)btnSize, (float)btnSize };
        DrawTexturePro(assets.hamburger, src, dst, { 0, 0 }, 0.0f, WHITE);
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
    // One extra button on desktop only: the Debug page. Android drops it (the i==5 dispatch is #if'd
    // out below), so numButtons stays 5 there and the layout re-centres for 5.
    int numButtons = 5;
#if !defined(PLATFORM_ANDROID)
    numButtons = 6;
#endif
    int totalH = numButtons * btnH + (numButtons - 1) * spacing;
    int startY = (GetScreenHeight() - totalH) / 2;
    startY += (int)std::lround(lo.pxPerUnit); // move buttons down by one view unit
    int cx = (GetScreenWidth() - btnW) / 2;
    for (int i = 0; i < numButtons; ++i) {
        const char* resumeLabel = (app.gameStarted && app.game)
            ? TextFormat("Resume (%d)", app.game->getScore()) : "Resume";
        const char* label = (i == 0) ? resumeLabel : (i == 1) ? "New Game" : (i == 2) ? "History" : (i == 3) ? "Customization" : (i == 4) ? "Settings" : "Debug";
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
                    app.screen = Screen::History;
                    app.historyNeedsReload = true; // reload the store + reset scroll on entry
                } else if (i == 3) {
                    app.screen = Screen::Customization;
                } else if (i == 4) {
                    app.screen = Screen::Settings;
#if !defined(PLATFORM_ANDROID)
                } else if (i == 5) {
                    openDebug(app, cfg); // desktop-only Debug page (reads cfg.debugSourcePath)
#endif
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

void drawPlaceholder(App& app, const Assets& assets, const Layout& lo) {
    if (!(app.screen == Screen::Customization || app.screen == Screen::Settings)) return;

    const int    sw  = GetScreenWidth();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    Vector2 mp = GetMousePosition();

    // Small back button (top-left) — identical to the History/Replay header style.
    int bb    = std::max(28, (int)std::lround(ppu * 0.6));
    int backX = pad;
    int backY = std::max(pad, (lo.gridY - bb) / 2);
    Rectangle backRect{ (float)backX, (float)backY, (float)bb, (float)bb };
    if (assets.back.id != 0) {
        Rectangle src{ 0, 0, (float)assets.back.width, (float)assets.back.height };
        DrawTexturePro(assets.back, src, backRect, { 0, 0 }, 0.0f, WHITE);
    } else {
        drawShadowText("<", backX, backY, (float)bb, 1.0f, WHITE, BLACK, 1, 1);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect)) {
        app.pressedBackSimple = true;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (app.pressedBackSimple && CheckCollisionPointRec(mp, backRect)) {
            app.screen = Screen::MainMenu;
        }
        app.pressedBackSimple = false;
    }

    // Title centered in the top bar (matches History).
    const char* title = (app.screen == Screen::Customization) ? "Customization" : "Settings";
    int   tfs = std::max(22, std::min((int)std::lround(ppu * 0.5), 64));
    float tsp = std::max(1.0f, (float)tfs * 0.06f);
    Vector2 tsz = MeasureTextEx(GetFontDefault(), title, (float)tfs, tsp);
    drawShadowText(title, (sw - (int)tsz.x) / 2, backY + (bb - tfs) / 2, (float)tfs, tsp, WHITE, BLACK, 2, 2);
}

// Shared confirm modal (dim overlay + panel + Cancel/OK), mirroring the New Game dialog. Draws an
// arbitrary stack of centered text lines and returns the user's choice THIS frame. `pressedLatch`
// (0 none/1 cancel/2 ok) and `consumeClick` (swallow the click that opened the modal) persist in App.
enum class ModalResult { None, Cancel, Confirm };
static ModalResult drawConfirmModal(const Layout& lo, const std::vector<std::string>& lines,
                                    const char* cancelLabel, const char* okLabel,
                                    int& pressedLatch, bool& consumeClick) {
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, Color{ 0, 0, 0, 140 });

    int pad = std::max(12, (int)std::lround(lo.pxPerUnit * 0.35));
    int fsMsg = std::max(18, (int)std::lround(lo.pxPerUnit * 0.3));
    float msgSpacing = std::max(1.0f, (float)fsMsg * 0.06f);
    int lineGap = std::max(4, (int)std::lround(fsMsg * 0.25));
    int lineH = fsMsg;
    int nLines = (int)lines.size();
    int maxLineW = 0;
    for (const auto& s : lines) {
        int w = (int)MeasureTextEx(GetFontDefault(), s.c_str(), (float)fsMsg, msgSpacing).x;
        if (w > maxLineW) maxLineW = w;
    }
    int textH = nLines * lineH + (nLines > 0 ? (nLines - 1) * lineGap : 0);
    int btnH = std::max(36, (int)std::lround(lo.pxPerUnit * 0.6));
    int dlgW = std::min(std::max(std::max(360, maxLineW + pad * 2), (int)std::lround(lo.pxPerUnit * 5.5)), sw - 40);
    int btnW = (dlgW - pad * 3) / 2;
    int dlgH = pad + textH + pad + btnH + pad;
    int dlgX = (sw - dlgW) / 2, dlgY = (sh - dlgH) / 2;
    DrawRectangleRounded(Rectangle{ (float)dlgX, (float)dlgY, (float)dlgW, (float)dlgH }, 0.2f, 10, Color{ 46, 46, 46, 255 });

    int y = dlgY + pad;
    for (const auto& s : lines) {
        int w = (int)MeasureTextEx(GetFontDefault(), s.c_str(), (float)fsMsg, msgSpacing).x;
        drawShadowText(s.c_str(), dlgX + (dlgW - w) / 2, y, (float)fsMsg, msgSpacing, WHITE, BLACK, 1, 1);
        y += lineH + lineGap;
    }

    int btnY = dlgY + dlgH - pad - btnH;
    Rectangle rC{ (float)(dlgX + pad), (float)btnY, (float)btnW, (float)btnH };
    Rectangle rO{ (float)(dlgX + pad * 2 + btnW), (float)btnY, (float)btnW, (float)btnH };
    Vector2 mp = GetMousePosition();
    drawRoundedButton(rC, cancelLabel, CheckCollisionPointRec(mp, rC) ? Color{ 80,80,80,255 } : Color{ 64,64,64,255 }, WHITE, 0.5f, 0.5f);
    drawRoundedButton(rO, okLabel,     CheckCollisionPointRec(mp, rO) ? Color{ 80,80,80,255 } : Color{ 64,64,64,255 }, WHITE, 0.5f, 0.5f);

    ModalResult res = ModalResult::None;
    if (consumeClick) {
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) consumeClick = false;
    } else {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mp, rO)) pressedLatch = 2;
            else if (CheckCollisionPointRec(mp, rC)) pressedLatch = 1;
            else pressedLatch = 0;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (pressedLatch == 2 && CheckCollisionPointRec(mp, rO)) res = ModalResult::Confirm;
            else if (pressedLatch == 1 && CheckCollisionPointRec(mp, rC)) res = ModalResult::Cancel;
            pressedLatch = 0;
        }
    }
    if (IsKeyPressed(KEY_ENTER)) res = ModalResult::Confirm;
    else if (IsKeyPressed(KEY_ESCAPE)) res = ModalResult::Cancel;
    return res;
}

// Reload the cached history list from disk: entries + favorite marks + best score, then re-sort with
// the current column/direction. Does NOT touch scroll (callers decide whether to reset it).
static void reloadHistory(App& app, const Config& cfg) {
    app.historyEntries = loadHistory(cfg.historyPath.c_str());
    markFavorites(app.historyEntries, cfg.favoritesPath.c_str());
    app.historyBest = historyBestScore(app.historyEntries);
    sortHistory(app.historyEntries, app.historySortColumn, app.historySortDescending);
}

void drawHistory(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::History) return;

    // Reload + resort + reset scroll on entry (the menu button sets historyNeedsReload). Never read
    // the file per frame.
    if (app.historyNeedsReload) {
        reloadHistory(app, cfg);
        app.historyScroll = 0.0f;
        app.historyNeedsReload = false;
    }

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    innerPad = std::max(8, (int)std::lround(ppu * 0.18));
    const Color  triActive{ 230, 230, 230, 255 };
    const Color  triDim{ 110, 110, 110, 255 };
    const Color  lblDim{ 150, 150, 150, 255 };

    Vector2 mp = GetMousePosition();
    const bool modalUp = app.confirmOpenReplay || app.confirmDeleteGame; // any modal swallows input

    // Sort arrow: apex-down for descending (largest/newest on top), apex-up for ascending.
    // Vertex order keeps raylib's CCW winding so the triangle is not back-face culled.
    auto drawSortTri = [](float cx, float cy, float s, bool down, Color col) {
        if (down)
            DrawTriangle(Vector2{ cx + s, cy - s }, Vector2{ cx - s, cy - s }, Vector2{ cx, cy + s }, col);
        else
            DrawTriangle(Vector2{ cx, cy - s }, Vector2{ cx - s, cy + s }, Vector2{ cx + s, cy + s }, col);
    };

    // --- Top bar: small back button (left), title (center), best score (right) ---
    int bb    = std::max(28, (int)std::lround(ppu * 0.6));
    int backX = pad;
    int backY = std::max(pad, (lo.gridY - bb) / 2);
    Rectangle backRect{ (float)backX, (float)backY, (float)bb, (float)bb };
    if (!modalUp) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect)) {
            app.pressedHistoryBack = true;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.pressedHistoryBack && CheckCollisionPointRec(mp, backRect)) {
                app.screen = Screen::MainMenu;
            }
            app.pressedHistoryBack = false;
        }
    }

    // --- Column headers (two clickable columns with sort triangles) ---
    int listX = pad;
    int listW = sw - 2 * pad;
    // Per-row action buttons (favorite, export, delete) reserved on the right; the Score sits left of
    // them. Rows are tall (touch targets) on this mobile-style screen.
    int rowH    = std::max(40, (int)std::lround(ppu * 0.8));
    int actBtn  = std::max(18, (int)std::lround(rowH * 0.55));
    int actGap  = std::max(12, (int)std::lround(ppu * 0.16));
    int delX    = listX + listW - innerPad - actBtn; // rightmost (delete)
    int expX    = delX - actGap - actBtn;            // export, left of delete
    int favX    = expX - actGap - actBtn;            // favorite, left of export
    int scoreRight = favX - std::max(18, (int)std::lround(ppu * 0.3)); // padding before the buttons
    int headerY = backY + bb + std::max(pad, (int)std::lround(ppu * 0.3));
    int headerH = std::max(24, (int)std::lround(ppu * 0.5));
    int headFS  = std::max(16, std::min((int)std::lround(ppu * 0.34), 48));
    float headSpacing = std::max(1.0f, (float)headFS * 0.06f);
    int hy = headerY + (headerH - headFS) / 2;
    float triS = std::max(4.0f, (float)headFS * 0.22f);
    float triCy = (float)headerY + headerH * 0.5f;
    int splitX = listX + (int)std::lround(listW * 0.62);
    Rectangle endedHeader{ (float)listX, (float)headerY, (float)(splitX - listX), (float)headerH };
    Rectangle scoreHeader{ (float)splitX, (float)headerY, (float)(scoreRight - splitX), (float)headerH };

    // Header click -> select column / toggle direction, then resort + reset scroll
    if (!modalUp && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mp, endedHeader)) app.pressedHistoryHeader = 0;
        else if (CheckCollisionPointRec(mp, scoreHeader)) app.pressedHistoryHeader = 1;
    }
    if (!modalUp && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        int rel = -1;
        if (CheckCollisionPointRec(mp, endedHeader)) rel = 0;
        else if (CheckCollisionPointRec(mp, scoreHeader)) rel = 1;
        if (rel != -1 && app.pressedHistoryHeader == rel) {
            if (rel == app.historySortColumn) {
                app.historySortDescending = !app.historySortDescending; // toggle direction
            } else {
                app.historySortColumn = rel;
                app.historySortDescending = true; // both columns default to descending when selected
            }
            sortHistory(app.historyEntries, app.historySortColumn, app.historySortDescending);
            app.historyScroll = 0.0f;
        }
        app.pressedHistoryHeader = -1;
    }

    // --- Scrollable list ---
    int listTop = headerY + headerH + std::max(6, (int)std::lround(ppu * 0.12));
    int bottomMargin = std::max(pad, (int)std::lround(ppu * 0.5));
    int listH = std::max(0, (sh - bottomMargin) - listTop);
    int rowFS = std::max(14, std::min((int)std::lround(ppu * 0.30), 40));
    float rowSpacing = std::max(1.0f, (float)rowFS * 0.06f);

    // Header chrome (back button, title, best score, sortable column headers, separator). Drawn AFTER
    // the list so it cleanly masks any list overflow at the top: we clip the list by over-drawing the
    // background instead of BeginScissorMode, whose GL scissor box lands ~50px too low on Android's
    // immersive/cutout surface (raylib flips the scissor Y by GetScreenHeight(), shorter there than the
    // real framebuffer) and would otherwise trim the top row.
    auto drawHeaderChrome = [&]() {
        if (assets.back.id != 0) {
            Rectangle bsrc{ 0, 0, (float)assets.back.width, (float)assets.back.height };
            DrawTexturePro(assets.back, bsrc, backRect, { 0, 0 }, 0.0f, WHITE);
        } else {
            drawShadowText("<", backX, backY, (float)bb, 1.0f, WHITE, BLACK, 1, 1);
        }
        {
            const char* pageTitle = "History";
            int   tfs = std::max(22, std::min((int)std::lround(ppu * 0.5), 64));
            float tsp = std::max(1.0f, (float)tfs * 0.06f);
            Vector2 tsz = MeasureTextEx(GetFontDefault(), pageTitle, (float)tfs, tsp);
            int tx = (sw - (int)tsz.x) / 2;
            int ty = backY + (bb - tfs) / 2;
            drawShadowText(pageTitle, tx, ty, (float)tfs, tsp, WHITE, BLACK, 2, 2);
        }
        {
            const char* bestLbl = TextFormat("Best: %d", app.historyBest);
            int   bfs = std::max(16, std::min((int)std::lround(ppu * 0.34), 44));
            float bsp = std::max(1.0f, (float)bfs * 0.06f);
            Vector2 bsz = MeasureTextEx(GetFontDefault(), bestLbl, (float)bfs, bsp);
            int bx = sw - pad - (int)bsz.x;
            int by = backY + (bb - bfs) / 2;
            drawShadowText(bestLbl, bx, by, (float)bfs, bsp, WHITE, BLACK, 1, 1);
        }
        bool a0 = (app.historySortColumn == 0);
        bool a1 = (app.historySortColumn == 1);
        drawShadowText("Game", listX + innerPad, hy, (float)headFS, headSpacing,
                       a0 ? WHITE : lblDim, BLACK, 1, 1);
        Vector2 l0 = MeasureTextEx(GetFontDefault(), "Game", (float)headFS, headSpacing);
        drawSortTri((float)(listX + innerPad) + l0.x + triS + 6.0f, triCy, triS,
                    a0 ? app.historySortDescending : true, a0 ? triActive : triDim);
        {
            const char* hdr = "Score";
            Vector2 l1 = MeasureTextEx(GetFontDefault(), hdr, (float)headFS, headSpacing);
            float tri1cx = (float)scoreRight - triS;
            int   lbl1x = (int)(tri1cx - triS - 6.0f - l1.x);
            drawShadowText(hdr, lbl1x, hy, (float)headFS, headSpacing, a1 ? WHITE : lblDim, BLACK, 1, 1);
            drawSortTri(tri1cx, triCy, triS, a1 ? app.historySortDescending : true,
                        a1 ? triActive : triDim);
        }
        DrawRectangle(listX, listTop - 3, listW, 2, Color{ 70, 70, 70, 255 }); // separator under header
    };

    int   n = (int)app.historyEntries.size();
    float contentH = (float)n * (float)rowH;
    float maxScroll = std::max(0.0f, contentH - (float)listH);

    Rectangle listRect{ (float)listX, (float)listTop, (float)listW, (float)listH };
    if (!modalUp) {
        // Wheel scroll
        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) app.historyScroll -= wheel * (float)rowH * 3.0f;

        // A press in the list starts a drag; if it barely moves before release it counts as a row
        // click and opens that game's replay (touch-style: drag = scroll, tap = open).
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, listRect)) {
            app.historyDragging = true;
            app.historyDragAnchorMouseY = mp.y;
            app.historyDragAnchorScroll = app.historyScroll;
        }
        if (app.historyDragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT))
                app.historyScroll = app.historyDragAnchorScroll - (mp.y - app.historyDragAnchorMouseY);
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (std::fabs(mp.y - app.historyDragAnchorMouseY) < 6.0f &&
                    CheckCollisionPointRec(mp, listRect) && n > 0) {
                    int row = (int)std::floor(((float)mp.y - (float)listTop + app.historyScroll) / (float)rowH);
                    if (row >= 0 && row < n) {
                        if (mp.x >= (float)favX && mp.x < (float)(favX + actBtn)) {
                            // Favorite toggle: no confirmation; flip + re-pin in place, keeping scroll.
                            HistoryEntry& he = app.historyEntries[(size_t)row];
                            he.favorite = toggleFavorite(cfg.favoritesPath.c_str(), he.id);
                            sortHistory(app.historyEntries, app.historySortColumn, app.historySortDescending);
                        } else if (mp.x >= (float)expX && mp.x < (float)(expX + actBtn)) {
                            // Export: non-destructive, so fire immediately (like favorite) and toast the
                            // result. Desktop writes exports/not_enough_balls_game_<id>.json; Android opens the
                            // system save-location picker (see export_log.cpp).
                            const HistoryEntry& he = app.historyEntries[(size_t)row];
                            std::string msg;
                            exportGameRecord(cfg.historyPath.c_str(), he.lineIndex, he.id, msg);
                            app.historyToastMsg   = msg;
                            app.historyToastUntil = GetTime() + 3.0;
                        } else if (mp.x >= (float)delX && mp.x < (float)(delX + actBtn)) {
                            // Delete: needs confirmation.
                            const HistoryEntry& he = app.historyEntries[(size_t)row];
                            app.pendingDeleteLineIndex = he.lineIndex;
                            app.pendingDeleteId        = he.id;
                            app.confirmDeleteGame = true;
                            app.confirmDeleteConsumeClick = true;
                        } else {
                            // Elsewhere on the row: open the replay.
                            const HistoryEntry& he = app.historyEntries[(size_t)row];
                            app.pendingReplayLineIndex = he.lineIndex;
                            app.pendingReplayId        = he.id;
                            app.pendingReplayScore     = he.finalScore;
                            app.pendingReplayEndedAt   = he.endedAt; // raw ISO-8601 for the popup
                            app.confirmOpenReplay = true;
                            app.confirmOpenConsumeClick = true; // swallow this same release in the modal
                        }
                    }
                }
                app.historyDragging = false;
            }
        }
    }
    app.historyScroll = std::clamp(app.historyScroll, 0.0f, maxScroll);

    std::time_t nowT = std::time(nullptr); // anchor for the relative date shown in the Game column
    if (n == 0) {
        const char* empt = "No games yet.";
        int   efs = std::max(16, std::min((int)std::lround(ppu * 0.4), 48));
        float esp = std::max(1.0f, (float)efs * 0.06f);
        Vector2 esz = MeasureTextEx(GetFontDefault(), empt, (float)efs, esp);
        int ex = (sw - (int)esz.x) / 2;
        int ey = listTop + (listH - (int)esz.y) / 2;
        drawShadowText(empt, ex, ey, (float)efs, esp, lblDim, BLACK, 1, 1);
    } else {
        for (int i = 0; i < n; ++i) {
            float ry = (float)listTop - app.historyScroll + (float)i * (float)rowH;
            if (ry + rowH < (float)listTop || ry > (float)(listTop + listH)) continue; // cull off-screen
            const HistoryEntry& e = app.historyEntries[(size_t)i];
            if (i % 2 == 1) DrawRectangle(listX, (int)ry, listW, rowH, Color{ 40, 40, 40, 255 });
            int ty = (int)ry + (rowH - rowFS) / 2;
            std::string when = formatHistoryTimestamp(e.endedAt, nowT);
            const char* left = TextFormat("#%ld - %s", e.id, when.c_str());
            drawShadowText(left, listX + innerPad, ty, (float)rowFS, rowSpacing, WHITE, BLACK, 1, 1);
            // Score, right-aligned just left of the action buttons.
            const char* right = TextFormat("%d", e.finalScore);
            Vector2 rsz = MeasureTextEx(GetFontDefault(), right, (float)rowFS, rowSpacing);
            drawShadowText(right, scoreRight - (int)rsz.x, ty, (float)rowFS, rowSpacing, WHITE, BLACK, 1, 1);
            // Action buttons. No hover states (touch game): the favorite icon only reflects whether
            // the game is pinned; the delete icon is a constant colour.
            int byB = (int)ry + (rowH - actBtn) / 2;
            Color favTint = e.favorite ? Color{ 255, 200, 60, 255 } : Color{ 110, 110, 110, 255 };
            Color expTint = Color{ 170, 190, 210, 255 }; // subtle cool grey, distinct from fav gold / del grey
            Color delTint = Color{ 190, 190, 190, 255 };
            if (assets.favorite.id != 0) {
                Rectangle fs{ 0, 0, (float)assets.favorite.width, (float)assets.favorite.height };
                DrawTexturePro(assets.favorite, fs, Rectangle{ (float)favX, (float)byB, (float)actBtn, (float)actBtn }, { 0, 0 }, 0.0f, favTint);
            }
            if (assets.exportIcon.id != 0) {
                Rectangle es{ 0, 0, (float)assets.exportIcon.width, (float)assets.exportIcon.height };
                DrawTexturePro(assets.exportIcon, es, Rectangle{ (float)expX, (float)byB, (float)actBtn, (float)actBtn }, { 0, 0 }, 0.0f, expTint);
            }
            if (assets.del.id != 0) {
                Rectangle ds{ 0, 0, (float)assets.del.width, (float)assets.del.height };
                DrawTexturePro(assets.del, ds, Rectangle{ (float)delX, (float)byB, (float)actBtn, (float)actBtn }, { 0, 0 }, 0.0f, delTint);
            }
        }
    }
    // Clip the list by over-drawing the background outside it (Android-safe; see drawHeaderChrome),
    // then lay the header chrome over the top so the first row can't bleed up under it.
    DrawRectangle(0, listTop + listH, sw, sh - (listTop + listH), BACKGROUND_COLOR_1);
    DrawRectangle(0, 0, sw, listTop, BACKGROUND_COLOR_1);
    drawHeaderChrome();

    // Transient status toast (e.g. the export-saved path) near the bottom of the list. This is the
    // desktop feedback for the export button; on Android the SAF picker and a Java Toast are the real
    // feedback, so it is merely cosmetic there.
    if (!app.historyToastMsg.empty() && GetTime() < app.historyToastUntil) {
        const char* msg = app.historyToastMsg.c_str();
        int   tfs = std::max(14, std::min((int)std::lround(ppu * 0.28), 34));
        float tsp = std::max(1.0f, (float)tfs * 0.06f);
        Vector2 tsz = MeasureTextEx(GetFontDefault(), msg, (float)tfs, tsp);
        int padX = std::max(10, (int)std::lround(ppu * 0.20));
        int padY = std::max(6,  (int)std::lround(ppu * 0.12));
        int boxW = (int)tsz.x + 2 * padX;
        int boxH = (int)tsz.y + 2 * padY;
        int boxX = std::max(pad, (sw - boxW) / 2);
        int boxY = listTop + listH - boxH - std::max(8, (int)std::lround(ppu * 0.25));
        DrawRectangleRounded(Rectangle{ (float)boxX, (float)boxY, (float)boxW, (float)boxH },
                             0.4f, 8, Color{ 20, 20, 20, 220 });
        drawShadowText(msg, boxX + padX, boxY + padY, (float)tfs, tsp, WHITE, BLACK, 1, 1);
    }

    // Open-replay confirmation (raised by a row click). Drawn last so it overlays the list.
    if (app.confirmOpenReplay) {
        std::vector<std::string> lines = {
            std::string("Open Replay: Game #") + std::to_string(app.pendingReplayId),
            std::string("Score: ") + std::to_string(app.pendingReplayScore),
            std::string("Ended: ") + formatHistoryTimestampFull(app.pendingReplayEndedAt)
        };
        ModalResult res = drawConfirmModal(lo, lines, "Cancel", "Open",
                                           app.pressedConfirmButton, app.confirmOpenConsumeClick);
        if (res == ModalResult::Confirm) openReplay(app, cfg, app.pendingReplayLineIndex, app.pendingReplayId);
        else if (res == ModalResult::Cancel) app.confirmOpenReplay = false;
    }

    // Delete confirmation (raised by a row's delete button).
    if (app.confirmDeleteGame) {
        std::vector<std::string> lines = {
            std::string("Delete Game #") + std::to_string(app.pendingDeleteId) + "?",
            "This cannot be undone."
        };
        ModalResult res = drawConfirmModal(lo, lines, "Cancel", "Delete",
                                           app.pressedConfirmButton, app.confirmDeleteConsumeClick);
        if (res == ModalResult::Confirm) {
            deleteGame(cfg.historyPath.c_str(), cfg.favoritesPath.c_str(), app.pendingDeleteLineIndex, app.pendingDeleteId);
            app.confirmDeleteGame = false;
            reloadHistory(app, cfg); // recompute lineIndices after the line shift; keep scroll
        } else if (res == ModalResult::Cancel) {
            app.confirmDeleteGame = false;
        }
    }
}

void drawReplay(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::Replay) return;
    (void)cfg;

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    n   = (int)app.replayData.rounds.size();
    Vector2 mp = GetMousePosition();
    const bool modalUp = app.confirmExitReplay; // the exit modal swallows back/slider/arrow input

    int cur = app.replayRound;
    if (n > 0) { if (cur < 0) cur = 0; else if (cur > n - 1) cur = n - 1; }

    // --- Top bar: small back.png (left) + "Game <id>" (center) ---
    int bb    = std::max(28, (int)std::lround(ppu * 0.6));
    int backX = pad;
    int backY = std::max(pad, (lo.gridY - bb) / 2);
    Rectangle backRect{ (float)backX, (float)backY, (float)bb, (float)bb };
    if (assets.back.id != 0) {
        Rectangle src{ 0, 0, (float)assets.back.width, (float)assets.back.height };
        DrawTexturePro(assets.back, src, backRect, { 0, 0 }, 0.0f, WHITE);
    } else {
        drawShadowText("<", backX, backY, (float)bb, 1.0f, WHITE, BLACK, 1, 1);
    }
    {
        const char* t = TextFormat("Game #%ld", app.replayId);
        int   tfs = std::max(20, std::min((int)std::lround(ppu * 0.45), 56));
        float tsp = std::max(1.0f, (float)tfs * 0.06f);
        Vector2 tsz = MeasureTextEx(GetFontDefault(), t, (float)tfs, tsp);
        drawShadowText(t, (sw - (int)tsz.x) / 2, backY + (bb - tfs) / 2, (float)tfs, tsp, WHITE, BLACK, 2, 2);
    }
    if (!modalUp) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect))
            app.pressedReplayBack = true;
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.pressedReplayBack && CheckCollisionPointRec(mp, backRect)) {
                app.confirmExitReplay = true;
                app.confirmExitConsumeClick = true;
            }
            app.pressedReplayBack = false;
        }
    }

    // --- Bottom slider in the empty margin below the grid ---
    int gridBottom = lo.gridY + lo.gridH;
    int region   = std::max(1, sh - gridBottom);
    int labelCY  = gridBottom + (int)(region * 0.30);
    int sliderCY = gridBottom + (int)(region * 0.62);
    int arrowW   = std::max(26, (int)std::lround(ppu * 0.5));
    int trackX   = pad + arrowW + 12;
    int trackRight = sw - pad - arrowW - 12;
    int trackW   = std::max(1, trackRight - trackX);

    // "Score: X" label above the slider
    {
        int score = (n > 0) ? app.replayData.rounds[(size_t)cur].roundIndex + 1 : 1;
        const char* lbl = TextFormat("Score: %d", score);
        int   lfs = std::max(18, std::min((int)std::lround(ppu * 0.42), 56));
        float lsp = std::max(1.0f, (float)lfs * 0.06f);
        Vector2 lsz = MeasureTextEx(GetFontDefault(), lbl, (float)lfs, lsp);
        drawShadowText(lbl, (sw - (int)lsz.x) / 2, labelCY - (int)lsz.y / 2, (float)lfs, lsp, WHITE, BLACK, 2, 2);
    }

    // Track + handle
    int trackThk = std::max(3, (int)std::lround(ppu * 0.04));
    DrawRectangle(trackX, sliderCY - trackThk / 2, trackW, trackThk, Color{ 90, 90, 90, 255 });
    float frac = (n > 1) ? (float)cur / (float)(n - 1) : 0.0f;
    int handleX = trackX + (int)std::lround(frac * trackW);
    int handleR = std::max(8, (int)std::lround(ppu * 0.16));
    DrawCircle(handleX, sliderCY, (float)handleR, WHITE);
    DrawCircle(handleX, sliderCY, (float)handleR * 0.55f, Color{ 64, 64, 64, 255 });

    // Arrow buttons (apex-left / apex-right triangles), dimmed at the ends
    Rectangle laRect{ (float)pad, (float)(sliderCY - arrowW / 2), (float)arrowW, (float)arrowW };
    Rectangle raRect{ (float)(sw - pad - arrowW), (float)(sliderCY - arrowW / 2), (float)arrowW, (float)arrowW };
    bool laOn = (cur > 0), raOn = (cur < n - 1);
    Color laCol = laOn ? (CheckCollisionPointRec(mp, laRect) ? Color{ 230,230,230,255 } : WHITE) : Color{ 90,90,90,255 };
    Color raCol = raOn ? (CheckCollisionPointRec(mp, raRect) ? Color{ 230,230,230,255 } : WHITE) : Color{ 90,90,90,255 };
    {
        float acy = (float)sliderCY, as = arrowW * 0.28f;
        float lx = laRect.x + arrowW * 0.5f;
        DrawTriangle(Vector2{ lx - as, acy }, Vector2{ lx + as, acy + as }, Vector2{ lx + as, acy - as }, laCol);
        float rx = raRect.x + arrowW * 0.5f;
        DrawTriangle(Vector2{ rx + as, acy }, Vector2{ rx - as, acy - as }, Vector2{ rx - as, acy + as }, raCol);
    }

    // --- Input (guarded while the exit modal is up) ---
    if (!modalUp) {
        // Track drag / click-to-jump (generous vertical hit area)
        Rectangle trackHit{ (float)trackX, (float)(sliderCY - arrowW), (float)trackW, (float)(arrowW * 2) };
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, trackHit))
            app.replaySliderDragging = true;
        if (app.replaySliderDragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                float f = std::clamp((float)(mp.x - trackX) / (float)trackW, 0.0f, 1.0f);
                int nr = (n > 1) ? (int)std::lround(f * (n - 1)) : 0;
                if (nr != app.replayRound) { app.replayRound = nr; app.replayNeedsApply = true; }
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) app.replaySliderDragging = false;
        }
        // Arrow buttons (latched)
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mp, laRect)) app.pressedReplayArrow = 0;
            else if (CheckCollisionPointRec(mp, raRect)) app.pressedReplayArrow = 1;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.pressedReplayArrow == 0 && CheckCollisionPointRec(mp, laRect) && app.replayRound > 0) {
                app.replayRound--; app.replayNeedsApply = true;
            } else if (app.pressedReplayArrow == 1 && CheckCollisionPointRec(mp, raRect) && app.replayRound < n - 1) {
                app.replayRound++; app.replayNeedsApply = true;
            }
            app.pressedReplayArrow = -1;
        }
        // Keyboard arrows for fine control
        if (IsKeyPressed(KEY_LEFT)  && app.replayRound > 0)     { app.replayRound--; app.replayNeedsApply = true; }
        if (IsKeyPressed(KEY_RIGHT) && app.replayRound < n - 1) { app.replayRound++; app.replayNeedsApply = true; }
    }

    // --- Exit confirmation -> back to History ---
    if (app.confirmExitReplay) {
        ModalResult res = drawConfirmModal(lo, { "Exit replay?", "Return to history." }, "Cancel", "Exit",
                                           app.pressedConfirmButton, app.confirmExitConsumeClick);
        if (res == ModalResult::Confirm) exitReplay(app);
        else if (res == ModalResult::Cancel) app.confirmExitReplay = false;
    }
}

void drawDebug(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::Debug) return;

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    n   = (int)app.debugData.rounds.size();
    Vector2 mp = GetMousePosition();

    int cur = app.debugRound;
    if (n > 0) { if (cur < 0) cur = 0; else if (cur > n - 1) cur = n - 1; }

    // --- Top bar: small back.png (left) + "Debug" (center). Back -> straight to the main menu. ---
    int bb    = std::max(28, (int)std::lround(ppu * 0.6));
    int backX = pad;
    int backY = std::max(pad, (lo.gridY - bb) / 2);
    Rectangle backRect{ (float)backX, (float)backY, (float)bb, (float)bb };
    if (assets.back.id != 0) {
        Rectangle src{ 0, 0, (float)assets.back.width, (float)assets.back.height };
        DrawTexturePro(assets.back, src, backRect, { 0, 0 }, 0.0f, WHITE);
    } else {
        drawShadowText("<", backX, backY, (float)bb, 1.0f, WHITE, BLACK, 1, 1);
    }
    {
        const char* t = "Debug";
        int   tfs = std::max(20, std::min((int)std::lround(ppu * 0.45), 56));
        float tsp = std::max(1.0f, (float)tfs * 0.06f);
        Vector2 tsz = MeasureTextEx(GetFontDefault(), t, (float)tfs, tsp);
        drawShadowText(t, (sw - (int)tsz.x) / 2, backY + (bb - tfs) / 2, (float)tfs, tsp, WHITE, BLACK, 2, 2);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect))
        app.pressedDebugBack = true;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (app.pressedDebugBack && CheckCollisionPointRec(mp, backRect)) { exitDebug(app); return; }
        app.pressedDebugBack = false;
    }

    // --- File-error state: no record loaded; show the reason + a hint, nothing else. ---
    if (!app.debugData.ok || n == 0) {
        const char* msg = app.debugFileError.empty() ? "No debug file loaded." : app.debugFileError.c_str();
        int   efs = std::max(16, std::min((int)std::lround(ppu * 0.34), 40));
        float esp = std::max(1.0f, (float)efs * 0.06f);
        Vector2 esz = MeasureTextEx(GetFontDefault(), msg, (float)efs, esp);
        drawShadowText(msg, (sw - (int)esz.x) / 2, sh / 2 - efs, (float)efs, esp, Color{ 240, 120, 120, 255 }, BLACK, 1, 1);
        const char* hint = "Point Config::debugSourcePath at an exported game (e.g. exports/not_enough_balls_game_<id>.json).";
        int   hfs = std::max(12, std::min((int)std::lround(ppu * 0.22), 26));
        float hsp = std::max(1.0f, (float)hfs * 0.06f);
        Vector2 hsz = MeasureTextEx(GetFontDefault(), hint, (float)hfs, hsp);
        drawShadowText(hint, (sw - (int)hsz.x) / 2, sh / 2 + efs / 2, (float)hfs, hsp, Color{ 180, 180, 180, 255 }, BLACK, 1, 1);
        return;
    }

    const ReplayRound& rr = app.debugData.rounds[(size_t)cur];
    bool hasShot = !(rr.firedDir.x == 0.0 && rr.firedDir.y == 0.0);

    // --- Data readout panel (top-left, below the bar; translucent so it stays legible over blocks) ---
    {
        double ang = hasShot ? std::atan2(rr.firedDir.y, rr.firedDir.x) * 180.0 / PI : 0.0;
        int liveBalls = app.debugGame ? (int)app.debugGame->getActiveBalls().size() : 0;
        int blocksLeft = 0;
        if (app.debugGame) for (unsigned int v : app.debugGame->getBlocks()) if (v != 0) ++blocksLeft;
        const char* state = app.debugPlaying ? "PLAYING" : (app.debugVolleyLive ? "PAUSED" : "READY");
        std::string l0 = TextFormat("Game #%ld   round %d/%d   score %d   %s", app.debugData.id, cur + 1, n, rr.roundIndex + 1, state);
        std::string l1 = hasShot
            ? std::string(TextFormat("pos (%.3f, %.3f)   dir (%.4f, %.4f)  %.1f deg", rr.firedPos.x, rr.firedPos.y, rr.firedDir.x, rr.firedDir.y, ang))
            : std::string(TextFormat("pos (%.3f, %.3f)   dir: unfired setup round", rr.firedPos.x, rr.firedPos.y));
        std::string l2 = TextFormat("path bounces %d   blocks left %d   live balls %d", (int)app.debugTrajectory.collisions.size(), blocksLeft, liveBalls);
        const std::string* lines[3] = { &l0, &l1, &l2 };
        int dfs = std::max(12, std::min((int)std::lround(ppu * 0.2), 24));
        float dsp = std::max(1.0f, (float)dfs * 0.06f);
        float wmax = 0.0f;
        for (auto* s : lines) { Vector2 z = MeasureTextEx(GetFontDefault(), s->c_str(), (float)dfs, dsp); if (z.x > wmax) wmax = z.x; }
        int dataY = backY + bb + std::max(4, (int)std::lround(ppu * 0.08));
        DrawRectangle(pad - 4, dataY - 4, (int)wmax + 12, 3 * (dfs + 4) + 6, Color{ 18, 18, 18, 160 });
        int yy = dataY;
        for (auto* s : lines) { drawShadowText(s->c_str(), pad, yy, (float)dfs, dsp, Color{ 215, 215, 215, 255 }, BLACK, 1, 1); yy += dfs + 4; }
    }

    // --- Bottom region: play/pause (top) + round label + round slider with prev/next arrows ---
    int gridBottom = lo.gridY + lo.gridH;
    int region   = std::max(1, sh - gridBottom);
    int playCY   = gridBottom + (int)(region * 0.28);
    int labelCY  = gridBottom + (int)(region * 0.52);
    int sliderCY = gridBottom + (int)(region * 0.74);
    int arrowW   = std::max(26, (int)std::lround(ppu * 0.5));
    int trackX   = pad + arrowW + 12;
    int trackRight = sw - pad - arrowW - 12;
    int trackW   = std::max(1, trackRight - trackX);

    // Play / pause button (icon reflects the run state; dimmed for an unfired setup round).
    int playSz = std::max(32, (int)std::lround(ppu * 0.72));
    Rectangle playRect{ (float)((sw - playSz) / 2), (float)(playCY - playSz / 2), (float)playSz, (float)playSz };
    {
        Texture2D icon = app.debugPlaying ? assets.pause : assets.play;
        Color tint = !hasShot ? Color{ 90,90,90,255 }
                              : (CheckCollisionPointRec(mp, playRect) ? Color{ 230,230,230,255 } : WHITE);
        if (icon.id != 0) {
            Rectangle src{ 0,0,(float)icon.width,(float)icon.height };
            DrawTexturePro(icon, src, playRect, { 0,0 }, 0.0f, tint);
        } else if (app.debugPlaying) { // pause fallback: two bars
            float bw = playSz * 0.16f, gap = playSz * 0.12f, h = playSz * 0.5f;
            float cy = playRect.y + (playSz - h) * 0.5f, cx = playRect.x + playSz * 0.5f;
            DrawRectangle((int)(cx - gap - bw), (int)cy, (int)bw, (int)h, tint);
            DrawRectangle((int)(cx + gap),      (int)cy, (int)bw, (int)h, tint);
        } else {                       // play fallback: right-pointing triangle
            float s = playSz * 0.26f, cx = playRect.x + playSz * 0.52f, cy = playRect.y + playSz * 0.5f;
            DrawTriangle(Vector2{ cx - s, cy - s }, Vector2{ cx - s, cy + s }, Vector2{ cx + s, cy }, tint);
        }
    }

    // "round X / N" label between the play button and the slider.
    {
        const char* lbl = TextFormat("round %d / %d", cur + 1, n);
        int   lfs = std::max(16, std::min((int)std::lround(ppu * 0.34), 44));
        float lsp = std::max(1.0f, (float)lfs * 0.06f);
        Vector2 lsz = MeasureTextEx(GetFontDefault(), lbl, (float)lfs, lsp);
        drawShadowText(lbl, (sw - (int)lsz.x) / 2, labelCY - (int)lsz.y / 2, (float)lfs, lsp, WHITE, BLACK, 2, 2);
    }

    // Track + handle
    int trackThk = std::max(3, (int)std::lround(ppu * 0.04));
    DrawRectangle(trackX, sliderCY - trackThk / 2, trackW, trackThk, Color{ 90, 90, 90, 255 });
    float frac = (n > 1) ? (float)cur / (float)(n - 1) : 0.0f;
    int handleX = trackX + (int)std::lround(frac * trackW);
    int handleR = std::max(8, (int)std::lround(ppu * 0.16));
    DrawCircle(handleX, sliderCY, (float)handleR, WHITE);
    DrawCircle(handleX, sliderCY, (float)handleR * 0.55f, Color{ 64, 64, 64, 255 });

    // Prev/next-round arrows: reverse.png (left) / forward.png (right), triangle fallback if absent.
    Rectangle laRect{ (float)pad, (float)(sliderCY - arrowW / 2), (float)arrowW, (float)arrowW };
    Rectangle raRect{ (float)(sw - pad - arrowW), (float)(sliderCY - arrowW / 2), (float)arrowW, (float)arrowW };
    bool laOn = (cur > 0), raOn = (cur < n - 1);
    Color laCol = laOn ? (CheckCollisionPointRec(mp, laRect) ? Color{ 230,230,230,255 } : WHITE) : Color{ 90,90,90,255 };
    Color raCol = raOn ? (CheckCollisionPointRec(mp, raRect) ? Color{ 230,230,230,255 } : WHITE) : Color{ 90,90,90,255 };
    {
        float acy = (float)sliderCY, as = arrowW * 0.28f;
        if (assets.reverse.id != 0) {
            Rectangle src{ 0,0,(float)assets.reverse.width,(float)assets.reverse.height };
            DrawTexturePro(assets.reverse, src, laRect, { 0,0 }, 0.0f, laCol);
        } else {
            float lx = laRect.x + arrowW * 0.5f;
            DrawTriangle(Vector2{ lx - as, acy }, Vector2{ lx + as, acy + as }, Vector2{ lx + as, acy - as }, laCol);
        }
        if (assets.forward.id != 0) {
            Rectangle src{ 0,0,(float)assets.forward.width,(float)assets.forward.height };
            DrawTexturePro(assets.forward, src, raRect, { 0,0 }, 0.0f, raCol);
        } else {
            float rx = raRect.x + arrowW * 0.5f;
            DrawTriangle(Vector2{ rx + as, acy }, Vector2{ rx - as, acy - as }, Vector2{ rx - as, acy + as }, raCol);
        }
    }

    // --- Input ---
    // Play/pause (latched) + Space shortcut.
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, playRect))
        app.pressedDebugPlay = true;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (app.pressedDebugPlay && CheckCollisionPointRec(mp, playRect) && hasShot) toggleDebugPlay(app, cfg);
        app.pressedDebugPlay = false;
    }
    if (IsKeyPressed(KEY_SPACE) && hasShot) toggleDebugPlay(app, cfg);

    // Round slider drag / click-to-jump. Changing round re-seeds (applyDebugRound) and stops playback.
    Rectangle trackHit{ (float)trackX, (float)(sliderCY - arrowW), (float)trackW, (float)(arrowW * 2) };
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, trackHit))
        app.debugSliderDragging = true;
    if (app.debugSliderDragging) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float f = std::clamp((float)(mp.x - trackX) / (float)trackW, 0.0f, 1.0f);
            int nr = (n > 1) ? (int)std::lround(f * (n - 1)) : 0;
            if (nr != app.debugRound) { app.debugRound = nr; app.debugNeedsApply = true; }
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) app.debugSliderDragging = false;
    }
    // Prev/next-round arrows (latched).
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mp, laRect)) app.pressedDebugArrow = 0;
        else if (CheckCollisionPointRec(mp, raRect)) app.pressedDebugArrow = 1;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (app.pressedDebugArrow == 0 && CheckCollisionPointRec(mp, laRect) && app.debugRound > 0) {
            app.debugRound--; app.debugNeedsApply = true;
        } else if (app.pressedDebugArrow == 1 && CheckCollisionPointRec(mp, raRect) && app.debugRound < n - 1) {
            app.debugRound++; app.debugNeedsApply = true;
        }
        app.pressedDebugArrow = -1;
    }
    // Keyboard arrows for round scrub.
    if (IsKeyPressed(KEY_LEFT)  && app.debugRound > 0)     { app.debugRound--; app.debugNeedsApply = true; }
    if (IsKeyPressed(KEY_RIGHT) && app.debugRound < n - 1) { app.debugRound++; app.debugNeedsApply = true; }
}

} // namespace ui
