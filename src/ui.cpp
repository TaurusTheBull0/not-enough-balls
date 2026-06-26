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
    int totalH = 5 * btnH + 4 * spacing;
    int startY = (GetScreenHeight() - totalH) / 2;
    startY += (int)std::lround(lo.pxPerUnit); // move buttons down by one view unit
    int cx = (GetScreenWidth() - btnW) / 2;
    for (int i = 0; i < 5; ++i) {
        const char* resumeLabel = (app.gameStarted && app.game)
            ? TextFormat("Resume (%d)", app.game->getScore()) : "Resume";
        const char* label = (i == 0) ? resumeLabel : (i == 1) ? "New Game" : (i == 2) ? "History" : (i == 3) ? "Customization" : "Settings";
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

void drawHistory(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::History) return;

    // Reload + resort + reset scroll on entry (the menu button sets historyNeedsReload). Never read
    // the file per frame.
    if (app.historyNeedsReload) {
        app.historyEntries = loadHistory(cfg.historyPath);
        app.historyBest = historyBestScore(app.historyEntries);
        sortHistory(app.historyEntries, app.historySortColumn, app.historySortDescending);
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
    if (assets.back.id != 0) {
        Rectangle src{ 0, 0, (float)assets.back.width, (float)assets.back.height };
        DrawTexturePro(assets.back, src, backRect, { 0, 0 }, 0.0f, WHITE);
    } else {
        drawShadowText("<", backX, backY, (float)bb, 1.0f, WHITE, BLACK, 1, 1);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect)) {
        app.pressedHistoryBack = true;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (app.pressedHistoryBack && CheckCollisionPointRec(mp, backRect)) {
            app.screen = Screen::MainMenu;
        }
        app.pressedHistoryBack = false;
    }

    // Title (centered in the top bar)
    {
        const char* pageTitle = "History";
        int   tfs = std::max(22, std::min((int)std::lround(ppu * 0.5), 64));
        float tsp = std::max(1.0f, (float)tfs * 0.06f);
        Vector2 tsz = MeasureTextEx(GetFontDefault(), pageTitle, (float)tfs, tsp);
        int tx = (sw - (int)tsz.x) / 2;
        int ty = backY + (bb - tfs) / 2;
        drawShadowText(pageTitle, tx, ty, (float)tfs, tsp, WHITE, BLACK, 2, 2);
    }

    // Best score (right-aligned)
    {
        const char* bestLbl = TextFormat("Best: %d", app.historyBest);
        int   bfs = std::max(16, std::min((int)std::lround(ppu * 0.34), 44));
        float bsp = std::max(1.0f, (float)bfs * 0.06f);
        Vector2 bsz = MeasureTextEx(GetFontDefault(), bestLbl, (float)bfs, bsp);
        int bx = sw - pad - (int)bsz.x;
        int by = backY + (bb - bfs) / 2;
        drawShadowText(bestLbl, bx, by, (float)bfs, bsp, WHITE, BLACK, 1, 1);
    }

    // --- Column headers (two clickable columns with sort triangles) ---
    int listX = pad;
    int listW = sw - 2 * pad;
    int headerY = backY + bb + std::max(pad, (int)std::lround(ppu * 0.3));
    int headerH = std::max(24, (int)std::lround(ppu * 0.5));
    int headFS  = std::max(16, std::min((int)std::lround(ppu * 0.34), 48));
    float headSpacing = std::max(1.0f, (float)headFS * 0.06f);
    int hy = headerY + (headerH - headFS) / 2;
    float triS = std::max(4.0f, (float)headFS * 0.22f);
    float triCy = (float)headerY + headerH * 0.5f;
    int splitX = listX + (int)std::lround(listW * 0.62);
    Rectangle endedHeader{ (float)listX, (float)headerY, (float)(splitX - listX), (float)headerH };
    Rectangle scoreHeader{ (float)splitX, (float)headerY, (float)(listX + listW - splitX), (float)headerH };

    bool act0 = (app.historySortColumn == 0);
    bool act1 = (app.historySortColumn == 1);

    // Ended At (left-aligned label + trailing arrow)
    drawShadowText("Ended At", listX + innerPad, hy, (float)headFS, headSpacing,
                   act0 ? WHITE : lblDim, BLACK, 1, 1);
    Vector2 l0 = MeasureTextEx(GetFontDefault(), "Ended At", (float)headFS, headSpacing);
    drawSortTri((float)(listX + innerPad) + l0.x + triS + 6.0f, triCy, triS,
                act0 ? app.historySortDescending : true, act0 ? triActive : triDim);

    // Score (right-aligned group: label then arrow at the far right)
    {
        const char* hdr = "Score";
        Vector2 l1 = MeasureTextEx(GetFontDefault(), hdr, (float)headFS, headSpacing);
        float tri1cx = (float)(listX + listW - innerPad) - triS;
        int   lbl1x = (int)(tri1cx - triS - 6.0f - l1.x);
        drawShadowText(hdr, lbl1x, hy, (float)headFS, headSpacing, act1 ? WHITE : lblDim, BLACK, 1, 1);
        drawSortTri(tri1cx, triCy, triS, act1 ? app.historySortDescending : true,
                    act1 ? triActive : triDim);
    }

    // Header click -> select column / toggle direction, then resort + reset scroll
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mp, endedHeader)) app.pressedHistoryHeader = 0;
        else if (CheckCollisionPointRec(mp, scoreHeader)) app.pressedHistoryHeader = 1;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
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
    int rowH  = std::max(28, (int)std::lround(ppu * 0.55));
    int rowFS = std::max(14, std::min((int)std::lround(ppu * 0.30), 40));
    float rowSpacing = std::max(1.0f, (float)rowFS * 0.06f);

    DrawRectangle(listX, listTop - 3, listW, 2, Color{ 70, 70, 70, 255 }); // separator under header

    int   n = (int)app.historyEntries.size();
    float contentH = (float)n * (float)rowH;
    float maxScroll = std::max(0.0f, contentH - (float)listH);

    // Wheel scroll
    float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) app.historyScroll -= wheel * (float)rowH * 3.0f;

    // Click-drag scroll within the list body (touch-style; rows aren't clickable, headers are above)
    Rectangle listRect{ (float)listX, (float)listTop, (float)listW, (float)listH };
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, listRect)) {
        app.historyDragging = true;
        app.historyDragAnchorMouseY = mp.y;
        app.historyDragAnchorScroll = app.historyScroll;
    }
    if (app.historyDragging) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT))
            app.historyScroll = app.historyDragAnchorScroll - (mp.y - app.historyDragAnchorMouseY);
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
            app.historyDragging = false;
    }
    app.historyScroll = std::clamp(app.historyScroll, 0.0f, maxScroll);

    std::time_t nowT = std::time(nullptr); // anchor for Windows-style relative date formatting
    BeginScissorMode(listX, listTop, listW, listH);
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
            std::string left = formatHistoryTimestamp(e.endedAt, nowT);
            drawShadowText(left.c_str(), listX + innerPad, ty, (float)rowFS, rowSpacing, WHITE, BLACK, 1, 1);
            const char* right = TextFormat("%d", e.finalScore);
            Vector2 rsz = MeasureTextEx(GetFontDefault(), right, (float)rowFS, rowSpacing);
            int rx = listX + listW - innerPad - (int)rsz.x;
            drawShadowText(right, rx, ty, (float)rowFS, rowSpacing, WHITE, BLACK, 1, 1);
        }
    }
    EndScissorMode();
}

} // namespace ui
