#ifdef _WIN32
extern "C" __declspec(dllimport) int __stdcall FreeConsole(void);
#endif
#include <raylib.h>
#include <algorithm>
#include <cmath>
#include "app.h"        // included after raylib so its #undef PI wins
#include "game.h"
#include "renderer.h"
#include "gameplay.h"
#include "game_log.h"

// NOTE (refactor, Checkpoint A): the persistence, layout, session and round/sim logic now live in
// game_log.*, app.*, gameplay.*. The menu/HUD "chrome" below is still inline and will move into
// ui.* in Checkpoint B. main() is the window/asset lifecycle + the per-frame dispatch loop.

int main()
{
    #ifdef _WIN32
        FreeConsole();
    #endif

    Config cfg;
    App app;

    // Window setup
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(cfg.windowDim.x, cfg.windowDim.y, "Not Enough Balls");
    {
        Image icon = LoadImage("assets/icon.png");
        if (icon.data != nullptr) {
            SetWindowIcon(icon);
        }
        UnloadImage(icon);
    }
    SetTargetFPS(60);

    // Assets (owned by main; passed to the still-inline UI below)
    Texture2D sprintTex = LoadTexture("assets/sprint.png");
    Texture2D fastTex = LoadTexture("assets/fast_forward.png");
    Texture2D backTex = LoadTexture("assets/back.png");
    Texture2D titleTex = LoadTexture("assets/title.png");

    const Color BACKGROUND_COLOR_1 = {32, 32, 32, 255};
    const Color BACKGROUND_COLOR_2 = {38, 38, 38, 255};

    // Attempt restore now (does nothing if file/log absent or malformed)
    (void)tryRestoreFromLog(app, cfg);

    // Game Loop
    while (!WindowShouldClose())
    {
        // Per-frame layout (handles window resize + margins)
        Layout lo = computeLayout(cfg, Vec2D<int>(GetScreenWidth(), GetScreenHeight()));

        // If the app is minimized, return to the main menu to effectively pause the game
        if (IsWindowMinimized()) {
            if (app.screen == Screen::InGame) {
                // Do not clear the game; keep gameStarted=true so Continue is available
                app.screen = Screen::MainMenu;
                // Reset transient interaction states
                app.isAiming = false;
                app.sprintActive = false; // stop sprint, but keep fast-forward preference
            }
        }

        // Sample input ONCE per frame (keeps gameplay/ui raylib-free; identical eval order)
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

        // Initialize Drawing
        BeginDrawing();
        if (app.screen == Screen::InGame) {
            // In game: differentiate margins (BACKGROUND_COLOR_2) and grid (BACKGROUND_COLOR_1)
            ClearBackground(BACKGROUND_COLOR_2);
            DrawRectangle(lo.gridX, lo.gridY, lo.gridW, lo.gridH, BACKGROUND_COLOR_1);
        } else {
            ClearBackground(BACKGROUND_COLOR_1);
        }

        // In-game drawing (board) via Renderer
        if (app.screen == Screen::InGame && app.game && app.renderer) {
            app.renderer->setTransforms(lo.viewToWin, lo.winToView, lo.pxPerUnit, lo.marginLeft, lo.marginRight, lo.marginTop, lo.marginBottom);
            app.renderer->updateAimState(app.isAiming, app.aimAnchor, in.mouseView, app.ballDir);
            app.renderer->render();
        }

        // Game Over screen
        if (app.screen == Screen::GameOver && app.game) {
            // Background consistent with menus
            ClearBackground(BACKGROUND_COLOR_1);

            // Title: GAME OVER
            const char* title = "GAME OVER";
            int titleSize = std::max(28, std::min((int)std::lround(lo.pxPerUnit * 0.9), 120));
            float titleSpacing = std::max(1.0f, (float)titleSize * 0.06f);
            Vector2 ts = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing);
            int titleX = (GetScreenWidth() - (int)ts.x) / 2;
            int titleY = lo.gridY + 20 + (int)std::lround(lo.pxPerUnit);
            DrawTextEx(GetFontDefault(), title, { (float)(titleX + 2), (float)(titleY + 2) }, (float)titleSize, titleSpacing, BLACK);
            DrawTextEx(GetFontDefault(), title, { (float)titleX, (float)titleY }, (float)titleSize, titleSpacing, WHITE);

            // Score line
            const char* scoreLbl = TextFormat("Score: %d", app.game->getScore());
            int scoreSize = std::max(20, (int)std::lround(titleSize * 0.6));
            float scoreSpacing = std::max(1.0f, (float)scoreSize * 0.06f);
            Vector2 ss = MeasureTextEx(GetFontDefault(), scoreLbl, (float)scoreSize, scoreSpacing);
            int scoreX = (GetScreenWidth() - (int)ss.x) / 2;
            int scoreY = titleY + (int)std::lround(ts.y) + std::max(10, (int)std::lround(lo.pxPerUnit * 0.5));
            DrawTextEx(GetFontDefault(), scoreLbl, { (float)(scoreX + 1), (float)(scoreY + 1) }, (float)scoreSize, scoreSpacing, BLACK);
            DrawTextEx(GetFontDefault(), scoreLbl, { (float)scoreX, (float)scoreY }, (float)scoreSize, scoreSpacing, WHITE);

            // Back button styled like the rounded gray menu buttons
            int btnW = std::min(std::max(240, (int)std::lround(lo.pxPerUnit * 3.5)), GetScreenWidth() - 80);
            int btnH = std::max(36, (int)std::lround(lo.pxPerUnit * 0.8));
            int btnX = (GetScreenWidth() - btnW) / 2;
            int btnY = scoreY + (int)std::lround(ss.y) + std::max(20, (int)std::lround(lo.pxPerUnit));
            Rectangle r{ (float)btnX, (float)btnY, (float)btnW, (float)btnH };
            float btnRoundness = 0.5f;
            Vector2 mp = GetMousePosition();
            bool hover = CheckCollisionPointRec(mp, r);
            Color bg = hover ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 };
            DrawRectangleRounded(r, btnRoundness, 10, bg);
            const char* label = "Back";
            int fs = std::max(18, (int)std::lround(btnH * 0.5));
            float letterSpacing = std::max(1.0f, (float)fs * 0.06f);
            Vector2 lsz = MeasureTextEx(GetFontDefault(), label, (float)fs, letterSpacing);
            int tx = (int)r.x + ((int)r.width - (int)lsz.x) / 2;
            int ty = (int)r.y + ((int)r.height - (int)lsz.y) / 2;
            DrawTextEx(GetFontDefault(), label, { (float)tx, (float)ty }, (float)fs, letterSpacing, WHITE);

            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hover) {
                app.pressedGameOverBack = true;
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (hover && app.pressedGameOverBack) {
                // Return to main menu: clear current game so there is nothing to continue
                app.game.reset();
                app.renderer.reset();
                app.gameStarted = false;
                // Clear any pending confirmation state
                app.confirmNewGame = false;
                app.confirmConsumeClick = false;
                app.screen = Screen::MainMenu;
                }
                app.pressedGameOverBack = false;
            }
        }

        // Speed buttons (top-right cell)
        if (app.screen == Screen::InGame && app.game && app.game->isVolleyInProgress() && !app.sprintActive) {
            Vec2D<int> cellCenterWin = lo.viewToWin(Vec2D<double>(static_cast<double>(cfg.gridDim.x) - 0.5, static_cast<double>(cfg.gridDim.y) - 0.5));
            int cellPx = static_cast<int>(std::round(app.game->getBlockWidth() * lo.pxPerUnit));
            const int btnSize = std::max(24, static_cast<int>(std::round(cellPx * 0.7)));
            const int bx = cellCenterWin.x - btnSize / 2;
            const int by = cellCenterWin.y - btnSize / 2;
            if (!app.fastForwardActive) {
                if (fastTex.id != 0) {
                    const float iconSize = btnSize * 1.0f;
                    Rectangle src{ 0, 0, (float)fastTex.width, (float)fastTex.height };
                    Rectangle dst{ (float)bx + (btnSize - iconSize) * 0.5f, (float)by + (btnSize - iconSize) * 0.5f, iconSize, iconSize };
                    DrawTexturePro(fastTex, src, dst, { 0, 0 }, 0.0f, WHITE);
                }
            } else if (app.sprintAvailable) {
                if (sprintTex.id != 0) {
                    const float iconSize = btnSize * 1.0f;
                    Rectangle src{ 0, 0, (float)sprintTex.width, (float)sprintTex.height };
                    Rectangle dst{ (float)bx + (btnSize - iconSize) * 0.5f, (float)by + (btnSize - iconSize) * 0.5f, iconSize, iconSize };
                    DrawTexturePro(sprintTex, src, dst, { 0, 0 }, 0.0f, WHITE);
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

        // Reset flags at volley end (must stay between the speed buttons and the back button)
        gameplay::resetSpeedFlagsAtVolleyEnd(app);

        // In-game Back button (icon) – left side of window, level with score text
        if (app.screen == Screen::InGame) {
            // Size similar to speed buttons
            int cellPx = static_cast<int>(std::round(app.game->getBlockWidth() * lo.pxPerUnit));
            const int btnSize = std::max(24, static_cast<int>(std::round(cellPx * 0.9)));
            const int paddingX = 12; // from left edge of window
            // Vertical center aligned with score (midway between window top and grid top)
            int gridTopY = lo.viewToWin(Vec2D<double>(0.0, static_cast<double>(cfg.gridDim.y))).y;
            int cy = static_cast<int>(std::round(gridTopY * 0.5));
            int bx = paddingX;
            int by = cy - btnSize / 2;
            if (backTex.id != 0) {
                Rectangle src{ 0, 0, (float)backTex.width, (float)backTex.height };
                Rectangle dst{ (float)bx, (float)by, (float)btnSize, (float)btnSize };
                DrawTexturePro(backTex, src, dst, { 0, 0 }, 0.0f, WHITE);
            }
            // Click handling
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

        // Main menu and placeholder screens
        if (app.screen == Screen::MainMenu) {
            const char* title = "NOT ENOUGH BALLS";
            // Scale title by grid scale; make it slightly larger overall with a slightly higher cap
            int titleSize = std::max(28, std::min((int)std::lround(lo.pxPerUnit * 0.9), 140));
            float titleSpacing = std::max(1.0f, (float)titleSize * 0.06f);
            Vector2 ts = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing);
            int titleX = (GetScreenWidth() - (int)ts.x) / 2;
            int titleY = lo.gridY + 20 + (int)std::lround(lo.pxPerUnit);
            DrawTextEx(GetFontDefault(), title, { (float)(titleX + 2), (float)(titleY + 2) }, (float)titleSize, titleSpacing, BLACK);
            DrawTextEx(GetFontDefault(), title, { (float)titleX, (float)titleY }, (float)titleSize, titleSpacing, WHITE);

            // Draw image title centered directly above the text title
            if (titleTex.id != 0) {
                int targetH = std::max(16, (int)std::lround(titleSize * 2.3));
                float scale = (float)targetH / (float)titleTex.height;
                int dstW = (int)std::lround(titleTex.width * scale);
                int dstH = (int)std::lround(titleTex.height * scale);
                int gap = std::max(6, std::min((int)std::lround(lo.pxPerUnit * 0.25), 16));
                int dstX = (GetScreenWidth() - dstW) / 2;
                int dstY = titleY - gap - dstH + (int)std::lround(lo.pxPerUnit * 0.25);
                Rectangle src{ 0, 0, (float)titleTex.width, (float)titleTex.height };
                Rectangle dst{ (float)dstX, (float)dstY, (float)dstW, (float)dstH };
                DrawTexturePro(titleTex, src, dst, { 0, 0 }, 0.0f, WHITE);
            }

            // Center buttons in the window with dynamic sizing
            float btnRoundness = 0.5f;
            int cellPx = (int)std::lround(lo.pxPerUnit * 0.87);
            int btnH = std::max(36, std::min((int)std::lround(cellPx * 0.95), 112));
            int spacing = std::max(12, std::min((int)std::lround(cellPx * 0.4), 48));
            int btnW = std::min(std::max(240, (int)std::lround(lo.pxPerUnit * 4.0)), GetScreenWidth() - 80);
            int totalH = 4 * btnH + 3 * spacing;
            int startY = (GetScreenHeight() - totalH) / 2;
            // Move buttons down by one view unit
            startY += (int)std::lround(lo.pxPerUnit);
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
                DrawRectangleRounded(r, btnRoundness, 10, bg);
                int fs = std::max(18, (int)std::lround(btnH * 0.56));
                float letterSpacing = std::max(1.0f, (float)fs * 0.06f);
                Vector2 lsz = MeasureTextEx(GetFontDefault(), label, (float)fs, letterSpacing);
                int tx = (int)r.x + ((int)r.width - (int)lsz.x) / 2;
                int ty = (int)r.y + ((int)r.height - (int)lsz.y) / 2;
                DrawTextEx(GetFontDefault(), label, { (float)tx, (float)ty }, (float)fs, letterSpacing, fg);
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
                            // If a restore is pending, arm the auto replay for this transition
                            if (app.autoReplayPending) {
                                app.autoReplayArmed = true;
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
                DrawTextEx(GetFontDefault(), line1, { (float)(l1x + 1), (float)(msgY + 1) }, (float)fsMsg, (float)std::max(1.0f, (float)fsMsg * 0.06f), BLACK);
                DrawTextEx(GetFontDefault(), line1, { (float)l1x, (float)msgY }, (float)fsMsg, (float)std::max(1.0f, (float)fsMsg * 0.06f), WHITE);
                int line2Y = msgY + (int)std::lround(l1sz_m.y) + lineGap;
                DrawTextEx(GetFontDefault(), line2, { (float)(l2x + 1), (float)(line2Y + 1) }, (float)fsMsg, (float)std::max(1.0f, (float)fsMsg * 0.06f), BLACK);
                DrawTextEx(GetFontDefault(), line2, { (float)l2x, (float)line2Y }, (float)fsMsg, (float)std::max(1.0f, (float)fsMsg * 0.06f), WHITE);

                // Buttons
                float btnRoundness = 0.5f;
                int btnY = dlgY + dlgH - pad - btnH2;
                Rectangle rCancel{ (float)(dlgX + pad), (float)btnY, (float)btnW2, (float)btnH2 };
                Rectangle rStart { (float)(dlgX + pad * 2 + btnW2), (float)btnY, (float)btnW2, (float)btnH2 };

                auto drawBtn = [&](Rectangle r, const char* text) {
                    Vector2 mp = GetMousePosition();
                    bool hov = CheckCollisionPointRec(mp, r);
                    Color bg = hov ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 };
                    DrawRectangleRounded(r, btnRoundness, 10, bg);
                    int fsb = std::max(18, (int)std::lround((r.height) * 0.5));
                    Vector2 tsz = MeasureTextEx(GetFontDefault(), text, (float)fsb, 1.0f);
                    int tx = (int)r.x + ((int)r.width - (int)tsz.x) / 2;
                    int ty = (int)r.y + ((int)r.height - (int)tsz.y) / 2;
                    DrawTextEx(GetFontDefault(), text, { (float)tx, (float)ty }, (float)fsb, (float)std::max(1.0f, (float)fsb * 0.06f), WHITE);
                };

                drawBtn(rCancel, "Cancel");
                drawBtn(rStart,  "Start New");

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
        } else if (app.screen == Screen::Customization || app.screen == Screen::Settings) {
            // Title: centered with proper letter spacing using DrawTextEx
            const char* title = (app.screen == Screen::Customization) ? "Customization" : "Settings";
            int titleSize = std::max(24, std::min((int)std::lround(lo.pxPerUnit * 0.7), 96));
            float titleSpacing2 = std::max(1.0f, (float)titleSize * 0.06f);
            Vector2 ts2 = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing2);
            int titleX = (GetScreenWidth() - (int)ts2.x) / 2;
            int titleY = lo.gridY + 40;
            DrawTextEx(GetFontDefault(), title, { (float)(titleX + 2), (float)(titleY + 2) }, (float)titleSize, titleSpacing2, BLACK);
            DrawTextEx(GetFontDefault(), title, { (float)titleX, (float)titleY }, (float)titleSize, titleSpacing2, WHITE);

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
            float btnRoundness2 = 0.5f;
            DrawRectangleRounded(r2, btnRoundness2, 10, bg2);
            const char* label2 = "Back";
            int fs2 = std::max(18, (int)std::lround(btnH2 * 0.5));
            float letterSpacing2 = std::max(1.0f, (float)fs2 * 0.06f);
            Vector2 lsz2 = MeasureTextEx(GetFontDefault(), label2, (float)fs2, letterSpacing2);
            int tx2 = (int)r2.x + ((int)r2.width - (int)lsz2.x) / 2;
            int ty2 = (int)r2.y + ((int)r2.height - (int)lsz2.y) / 2;
            DrawTextEx(GetFontDefault(), label2, { (float)tx2, (float)ty2 }, (float)fs2, letterSpacing2, WHITE);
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

        EndDrawing();
    }

    if (sprintTex.id != 0) UnloadTexture(sprintTex);
    if (fastTex.id != 0) UnloadTexture(fastTex);
    if (backTex.id != 0) UnloadTexture(backTex);
    if (titleTex.id != 0) UnloadTexture(titleTex);
    CloseWindow();
    return 0;
}
