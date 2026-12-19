// Main menu (+ the New Game confirm), the in-game HUD buttons (speed / hamburger) and the Game Over
// screen. Each function draws AND handles its own input, self-guarding on app.screen.
#include "ui_internal.h"
#include "game.h"       // the live Game's score, volley state and block width
#include "title_mark.h" // the main-menu title: its outlines and picture, their rasterizers, the animation
#include <rlgl.h>        // the title's lower line is a strip of quads with per-vertex ink
#include <algorithm>
#include <cmath>
#include <vector>

namespace ui {

namespace {

// Title placement, in the terms the menu is laid out in. The mark's ink is this multiple of the button
// column's width; the frame sits TITLE_GAP_U view units above the first button and shrinks only when
// the window leaves less than TITLE_TOP_PAD_U above it.
inline constexpr double TITLE_INK_OVER_BUTTON_W = 1.0;
inline constexpr double TITLE_GAP_U             = 0.7;
inline constexpr double TITLE_TOP_PAD_U         = 0.35;
// A gap this long between two menu frames means the menu was left and came back: the title's clock restarts.
inline constexpr double TITLE_REENTRY_SECONDS   = 0.25;
// "Balls" is rasterized again once its ends have moved this many pixels from the pose its texture holds.
inline constexpr double TITLE_RERASTER_PX       = 1.0 / 32.0;

// A raster as white-on-alpha pixels (two bytes each), so the tint is the displayed color, as with the
// icon PNGs.
std::vector<unsigned char> grayAlpha(const title::Raster& r) {
    std::vector<unsigned char> px(r.a.size() * 2);
    for (size_t i = 0; i < r.a.size(); ++i) { px[2 * i] = 255; px[2 * i + 1] = r.a[i]; }
    return px;
}

Texture2D rasterTexture(const title::Raster& r) {
    std::vector<unsigned char> px = grayAlpha(r);
    Image img{};
    img.data = px.data();
    img.width = r.w;
    img.height = r.h;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA;
    Texture2D t = LoadTextureFromImage(img);   // copies the pixels; `px` is freed on return
    if (t.id != 0) SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);   // the ball is drawn at fractional heights
    return t;
}

// The title mark in a frame `frameH` px tall with its top-left at (frameX, frameY), `clock` seconds into
// the menu. Three rasters on one pixel grid, all drawn 1:1: the upper line with the fixed ball; "Balls",
// rasterized again as its pose moves and drawn as a strip of quads whose vertex alpha is the ripple; and
// the bouncing ball, drawn once per trail echo and once solid at its own height.
void drawTitleMark(TitleTextures& t, int frameX, int frameY, int frameH, double clock, Color ink) {
    if (t.frameH != frameH || t.upper.id == 0 || t.lower.id == 0 || t.ball.id == 0) {   // first use, or a resize
        for (Texture2D* tex : { &t.upper, &t.lower, &t.ball }) {
            if (tex->id != 0) UnloadTexture(*tex);
            *tex = Texture2D{};
        }
        const title::Raster up = title::rasterizeUpper(frameH), lo = title::rasterizeLower(t.art, frameH, 1.0, 0.0);
        const title::Raster ball = title::rasterizeBall(frameH);
        t.upper = rasterTexture(up);  t.upperX = up.x;  t.upperY = up.y;
        t.lower = rasterTexture(lo);  t.lowerX = lo.x;  t.lowerY = lo.y;
        t.ball = rasterTexture(ball); t.ballX = ball.x; t.ballY = ball.y;
        t.lowerScale = 1.0;
        t.lowerTilt = 0.0;
        t.frameH = frameH;
    }
    if (t.upper.id == 0 || t.lower.id == 0 || t.ball.id == 0) return;
    const title::Pose pose = title::poseAt(clock);

    // The picture filtered again at each new pose is sharper than turning or stretching the texture. A
    // pose within a sliver of a pixel of the one the texture holds reuses it, unless it is the designed
    // pose itself.
    const double halfInkPx = (title::INK_RIGHT - title::INK_LEFT) * 0.5 * frameH / title::FRAME_H;
    const double moved = halfInkPx * (std::fabs(pose.lowerScale - t.lowerScale) + std::fabs(pose.lowerTilt - t.lowerTilt));
    const bool designed = pose.lowerScale == 1.0 && pose.lowerTilt == 0.0;
    if (moved > TITLE_RERASTER_PX || (moved > 0.0 && designed)) {
        const title::Raster lo = title::rasterizeLower(t.art, frameH, pose.lowerScale, pose.lowerTilt);
        if (lo.w == t.lower.width && lo.h == t.lower.height) {
            const std::vector<unsigned char> px = grayAlpha(lo);
            UpdateTexture(t.lower, px.data());
            t.lowerScale = pose.lowerScale;
            t.lowerTilt = pose.lowerTilt;
        }
    }

    DrawTexture(t.upper, frameX + t.upperX, frameY + t.upperY, ink);

    const int lx = frameX + t.lowerX, ly = frameY + t.lowerY;
    if (!(pose.sinceLanding >= 0.0 && pose.sinceLanding < title::RIPPLE_LIFE)) {
        DrawTexture(t.lower, lx, ly, ink);
    } else {
        const int w = t.lower.width, h = t.lower.height;
        const int step = std::max(4, w / 96);
        const double unitsPerPx = title::FRAME_H / frameH;
        auto inkAt = [&](int x) {
            return (unsigned char)std::lround((double)ink.a * title::lowerInk(pose, (double)(t.lowerX + x) * unitsPerPx));
        };
        rlSetTexture(t.lower.id);
        rlBegin(RL_QUADS);
        rlNormal3f(0.0f, 0.0f, 1.0f);
        for (int x0 = 0; x0 < w; x0 += step) {     // columns on whole texels, so sampling stays 1:1
            const int x1 = std::min(w, x0 + step);
            const unsigned char a0 = inkAt(x0), a1 = inkAt(x1);
            const float u0 = (float)x0 / (float)w, u1 = (float)x1 / (float)w;
            rlColor4ub(ink.r, ink.g, ink.b, a0); rlTexCoord2f(u0, 0.0f); rlVertex2f((float)(lx + x0), (float)ly);
            rlColor4ub(ink.r, ink.g, ink.b, a0); rlTexCoord2f(u0, 1.0f); rlVertex2f((float)(lx + x0), (float)(ly + h));
            rlColor4ub(ink.r, ink.g, ink.b, a1); rlTexCoord2f(u1, 1.0f); rlVertex2f((float)(lx + x1), (float)(ly + h));
            rlColor4ub(ink.r, ink.g, ink.b, a1); rlTexCoord2f(u1, 0.0f); rlVertex2f((float)(lx + x1), (float)ly);
        }
        rlEnd();
        rlSetTexture(0);
    }

    const float liftPx = (float)(title::HOP_LIFT * frameH / title::FRAME_H);
    auto ball = [&](double lift, double opacity) {
        Color c = ink;
        c.a = (unsigned char)std::lround((double)ink.a * std::min(1.0, opacity));
        DrawTextureV(t.ball, Vector2{ (float)(frameX + t.ballX), (float)(frameY + t.ballY) - (float)lift * liftPx }, c);
    };
    for (int i = title::TRAIL_COUNT - 1; i >= 0; --i)   // oldest first; an echo at the ball's own height is hidden
        if (pose.trail[i] != pose.lift) ball(pose.trail[i], title::TRAIL[i].opacity);
    ball(pose.lift, 1.0);
}

} // namespace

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

    // Center buttons in the window with dynamic sizing
    float btnRoundness = 0.5f;
    int cellPx = (int)std::lround(lo.pxPerUnit * 0.87);
    int btnH = std::max(36, std::min((int)std::lround(cellPx * 0.95), 112));
    int spacing = std::max(12, std::min((int)std::lround(cellPx * 0.4), 48));
    int btnW = std::min(std::max(240, (int)std::lround(lo.pxPerUnit * 4.0)), GetScreenWidth() - 80);
    // One extra button on desktop only: the Debug page (Android drops it — the i==5 dispatch is
    // #if'd out below). The five core buttons are ALWAYS centered as a block of five; the desktop
    // Debug button is appended BELOW them and deliberately left OUT of the centering math, so its
    // presence never shifts the other five up (Resume stays clear of the title mark either way).
    const int coreButtons = 5;
    int numButtons = coreButtons;
#if !defined(PLATFORM_ANDROID)
    numButtons = coreButtons + 1; // + Debug, hung below the centered five
#endif
    int totalH = coreButtons * btnH + (coreButtons - 1) * spacing; // center on the five, not numButtons
    int startY = (GetScreenHeight() - totalH) / 2;
    startY += (int)std::lround(lo.pxPerUnit); // move buttons down by one view unit
    int cx = (GetScreenWidth() - btnW) / 2;

    // Title mark, above the buttons. Its clock restarts when the menu reappears, so the first bounce
    // always waits out HOP_FIRST_DELAY; the frame lands on whole pixels so the rasters draw 1:1.
    {
        const double now = GetTime();
        if (app.menu.titleSeenAt < 0.0 || now - app.menu.titleSeenAt > TITLE_REENTRY_SECONDS) app.menu.titleClock = 0.0;
        else app.menu.titleClock += now - app.menu.titleSeenAt;
        app.menu.titleSeenAt = now;
        const double clock = app.menu.titlePin >= 0.0 ? app.menu.titlePin : app.menu.titleClock;

        const double inkShare = (title::INK_RIGHT - title::INK_LEFT) / title::FRAME_W;
        const double wantH = btnW * TITLE_INK_OVER_BUTTON_W / inkShare * title::FRAME_H / title::FRAME_W;
        const int gap = (int)std::lround(lo.pxPerUnit * TITLE_GAP_U);
        // at its apex the bouncing ball rises above the frame's top: keep that much more room over it
        const double overshoot = std::max(0.0, title::HOP_LIFT - (title::BALL_REST_Y - title::BALL_RADIUS)) / title::FRAME_H;
        const int room = (int)((startY - gap - std::lround(lo.pxPerUnit * TITLE_TOP_PAD_U)) / (1.0 + overshoot));
        const int frameH = std::max(24, std::min((int)std::lround(wantH), room));
        const int frameW = (int)std::ceil(frameH * title::FRAME_W / title::FRAME_H);
        drawTitleMark(assets.title, (GetScreenWidth() - frameW) / 2, startY - gap - frameH, frameH, clock, P.text);
    }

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
