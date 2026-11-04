#include "ui.h"
#include "game.h"
#include "renderer.h"   // for app.renderer.reset() on Game Over
#include "export_log.h" // exportGameRecord() for the History row's export button
#include "settings.h"   // SETTINGS_RANGES / save + reset for the Settings screen
#include "sound.h"      // uiClick() on every committed activation + the SOUND settings rows
#include "ui_internal.h" // shared helpers (pressedOver/uiClick/drawConfirmModal/...) + RlPalette
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace ui {

// Touch-style press feedback. A phone has no hover: GetMousePosition() only reports where the
// finger last was, so a bare CheckCollisionPointRec would leave whatever the finger last touched
// permanently highlighted. Buttons therefore tint only while the pointer is actually held down on
// them — highlight on press, not on hover. (Press/release HIT-TESTING still uses CheckCollisionPointRec
// directly; this helper is only for the visual tint.)
bool pressedOver(Vector2 mp, Rectangle r) {
    return IsMouseButtonDown(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, r);
}

// One tap cue per COMMITTED activation (release-on-the-same-control, keyboard shortcut, etc.).
// Sprinkled at each commit site because the chrome has no shared button funnel.
void uiClick() { sound::play(sound::Id::UiClick); }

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

namespace {
// MSAA (main.cpp's FLAG_MSAA_4X_HINT) smooths GEOMETRY only -- it does nothing for texture sampling, so
// a 256 px icon drawn at 23 px with the default POINT filter samples one texel in nine and thin strokes
// break up. A mipmap chain + trilinear filtering is what actually fixes it.
Texture2D loadIconTexture(const char* path) {
    Texture2D t = LoadTexture(path);
    if (t.id == 0) return t;
    GenTextureMipmaps(&t);
    SetTextureFilter(t, t.mipmaps > 1 ? TEXTURE_FILTER_TRILINEAR : TEXTURE_FILTER_BILINEAR);
    return t;
}
} // namespace

void loadAssets(Assets& a) {
    a.sprint     = loadIconTexture("assets/sprint.png");
    a.fast       = loadIconTexture("assets/fast_forward.png");
    a.hamburger  = loadIconTexture("assets/hamburger.png");
    a.back       = loadIconTexture("assets/back.png");
    a.title      = loadIconTexture("assets/title.png");
    a.favorite   = loadIconTexture("assets/favorite.png");
    a.del        = loadIconTexture("assets/delete.png");
    a.exportIcon = loadIconTexture("assets/export.png");
    a.play       = loadIconTexture("assets/play.png");
    a.pause      = loadIconTexture("assets/pause.png");
    a.forward    = loadIconTexture("assets/forward.png"); // Debug next-round (triangle fallback if missing)
    a.reverse    = loadIconTexture("assets/reverse.png"); // Debug prev-round (triangle fallback if missing)
    a.importIcon = loadIconTexture("assets/import.png");
    a.grid       = loadIconTexture("assets/grid.png");
    a.list       = loadIconTexture("assets/list.png");
    a.edit       = loadIconTexture("assets/edit.png");
    a.copy       = loadIconTexture("assets/copy.png");
    a.save       = loadIconTexture("assets/save.png");
    a.reset      = loadIconTexture("assets/reset.png");
}

void unloadAssets(Assets& a) {
    for (Texture2D* t : { &a.sprint, &a.fast, &a.hamburger, &a.back, &a.title, &a.favorite, &a.del,
                          &a.exportIcon, &a.play, &a.pause, &a.forward, &a.reverse, &a.importIcon,
                          &a.grid, &a.list, &a.edit, &a.copy, &a.save, &a.reset }) {
        if (t->id != 0) UnloadTexture(*t);
        *t = Texture2D{};
    }
}

void drawIcon(const Texture2D& tex, Rectangle dst, Color tint) {
    if (tex.id == 0) return;
    Rectangle src{ 0, 0, (float)tex.width, (float)tex.height };
    DrawTexturePro(tex, src, dst, { 0, 0 }, 0.0f, tint);
}

Rectangle headerBackRect(const Layout& lo) {
    const double ppu = lo.pxPerUnit;
    const int pad = std::max(12, (int)std::lround(ppu * 0.25));
    int bb    = std::max(28, (int)std::lround(ppu * 0.6));
    int backX = pad;
    int backY = std::max(pad, (lo.gridY - bb) / 2);
    return Rectangle{ (float)backX, (float)backY, (float)bb, (float)bb };
}

void drawHeaderChrome(const Assets& assets, const Layout& lo, const char* title, const RlPalette& P) {
    Rectangle br = headerBackRect(lo);
    if (assets.back.id != 0) drawIcon(assets.back, br, P.icon);
    else drawShadowText("<", (int)br.x, (int)br.y, br.height, 1.0f, P.text, P.shadow, 1, 1);
    int   tfs = std::max(22, std::min((int)std::lround(lo.pxPerUnit * 0.5), 64));
    float tsp = std::max(1.0f, (float)tfs * 0.06f);
    Vector2 tsz = MeasureTextEx(GetFontDefault(), title, (float)tfs, tsp);
    drawShadowText(title, (GetScreenWidth() - (int)tsz.x) / 2, (int)br.y + ((int)br.height - tfs) / 2,
                   (float)tfs, tsp, P.text, P.shadow, 2, 2);
}

void drawHeaderChromeFit(const Assets& assets, const Layout& lo, const char* title, const RlPalette& P, int rightReservedPx) {
    Rectangle br = headerBackRect(lo);
    if (assets.back.id != 0) drawIcon(assets.back, br, P.icon);
    else drawShadowText("<", (int)br.x, (int)br.y, br.height, 1.0f, P.text, P.shadow, 1, 1);
    const int sw = GetScreenWidth();
    const int gap = std::max(10, (int)std::lround(lo.pxPerUnit * 0.15));
    const int left = (int)(br.x + br.width) + gap;
    const int right = sw - rightReservedPx - gap;
    int   tfs = std::max(22, std::min((int)std::lround(lo.pxPerUnit * 0.5), 64));
    float tsp = std::max(1.0f, (float)tfs * 0.06f);
    Vector2 tsz = MeasureTextEx(GetFontDefault(), title, (float)tfs, tsp);
    // Prefer window-centered; if the controls crowd it, shrink until it fits the free span, then center there.
    int tx = (sw - (int)tsz.x) / 2;
    if (tx < left || tx + (int)tsz.x > right) {
        while (tfs > 14 && (int)tsz.x > right - left) {
            tfs -= 2; tsp = std::max(1.0f, (float)tfs * 0.06f);
            tsz = MeasureTextEx(GetFontDefault(), title, (float)tfs, tsp);
        }
        tx = left + std::max(0, (right - left - (int)tsz.x) / 2);
    }
    drawShadowText(title, tx, (int)br.y + ((int)br.height - tfs) / 2, (float)tfs, tsp, P.text, P.shadow, 2, 2);
}

void drawToast(const std::string& msgStr, double until, const Layout& lo, int anchorBottomY, const RlPalette& P) {
    if (msgStr.empty() || GetTime() >= until) return;
    const char*  msg = msgStr.c_str();
    const double ppu = lo.pxPerUnit;
    const int    sw  = GetScreenWidth();
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    int   tfs = std::max(14, std::min((int)std::lround(ppu * 0.28), 34));
    float tsp = std::max(1.0f, (float)tfs * 0.06f);
    Vector2 tsz = MeasureTextEx(GetFontDefault(), msg, (float)tfs, tsp);
    int padX = std::max(10, (int)std::lround(ppu * 0.20));
    int padY = std::max(6,  (int)std::lround(ppu * 0.12));
    int boxW = (int)tsz.x + 2 * padX;
    int boxH = (int)tsz.y + 2 * padY;
    int boxX = std::max(pad, (sw - boxW) / 2);
    int boxY = anchorBottomY - boxH - std::max(8, (int)std::lround(ppu * 0.25));
    DrawRectangleRounded(Rectangle{ (float)boxX, (float)boxY, (float)boxW, (float)boxH }, 0.4f, 8, P.toast);
    drawShadowText(msg, boxX + padX, boxY + padY, (float)tfs, tsp, P.text, P.shadow, 1, 1);
}

Rectangle speedIconRect(const std::function<Vec2D<int>(const Vec2D<double>&)>& viewToWin, double pxPerUnit,
                        Vec2D<int> gridDim, double blockWidth, bool leftHanded) {
    // Row gridDim.y-1 is the always-empty buffer row, so both candidate cells are clear of blocks.
    double bxView = leftHanded ? 0.5 : static_cast<double>(gridDim.x) - 0.5;
    Vec2D<int> c = viewToWin(Vec2D<double>(bxView, static_cast<double>(gridDim.y) - 0.5));
    int cellPx = static_cast<int>(std::round(blockWidth * pxPerUnit));
    const int btnSize = std::max(24, static_cast<int>(std::round(cellPx * 0.7)));
    return Rectangle{ (float)(c.x - btnSize / 2), (float)(c.y - btnSize / 2), (float)btnSize, (float)btnSize };
}

namespace {
// Scroll feel. The glide is exponential (velocity *= DECAY each second), which is what iOS/Android
// lists do: fast at first, a long soft tail. STOP ends the tail once it is invisible. MAX_VEL keeps
// one dropped frame from launching the list into orbit, and VEL_TAU smooths the per-frame sampling
// without lagging a genuine flick.
constexpr float SCROLL_DECAY_PER_SEC = 0.135f; // velocity left after 1 s of gliding
constexpr float SCROLL_STOP          = 24.0f;  // px/s
constexpr float SCROLL_MAX_VEL       = 9000.0f;// px/s
constexpr float SCROLL_VEL_TAU       = 0.045f; // s, velocity smoothing
// Ends: a drag stretches past them with rising resistance (asymptote RUBBER_FRAC x viewport), a
// glide that runs off the end is absorbed in OVER_TAU, and SPRING_TAU eases the surface back.
constexpr float SCROLL_RUBBER_FRAC   = 0.35f;
constexpr float SCROLL_SPRING_TAU    = 0.075f; // s
constexpr float SCROLL_OVER_TAU      = 0.035f; // s

// Resistance curve: 1:1 for the first pixels, asymptotically capped at `maxOver`.
float rubber(float x, float maxOver) { return x / (1.0f + x / maxOver); }
float overLimit(float viewportH) { return std::max(48.0f, viewportH * SCROLL_RUBBER_FRAC); }

void trackVelocity(Scroll& s) {
    const double now = GetTime();
    const float dt = (float)(now - s.lastTime);
    if (dt <= 1e-4f) return;
    const float inst = (s.offset - s.lastOffset) / dt;
    s.velocity += (inst - s.velocity) * (1.0f - std::exp(-dt / SCROLL_VEL_TAU));
    s.velocity = std::clamp(s.velocity, -SCROLL_MAX_VEL, SCROLL_MAX_VEL);
    s.lastOffset = s.offset;
    s.lastTime = now;
}
} // namespace

void scrollPress(Scroll& s, float mouseY) {
    s.velocity = 0.0f;            // a press catches a gliding list
    s.dragging = true;
    s.grabOffset = s.offset;
    s.grabMouseY = mouseY;
    s.lastOffset = s.offset;
    s.lastTime = GetTime();
}

void scrollDrag(Scroll& s, float mouseY, float maxScroll, float viewportH) {
    if (!s.dragging) return;
    const float hi = std::max(0.0f, maxScroll);
    const float raw = s.grabOffset - (mouseY - s.grabMouseY);   // 1:1 with the finger inside the ends
    const float maxOver = overLimit(viewportH);
    if (raw < 0.0f)     s.offset = -rubber(-raw, maxOver);
    else if (raw > hi)  s.offset = hi + rubber(raw - hi, maxOver);
    else                s.offset = raw;
    trackVelocity(s);
}

void scrollRelease(Scroll& s) { s.dragging = false; } // the tracked velocity becomes the glide

void scrollUpdate(Scroll& s, float maxScroll, float viewportH) {
    if (s.dragging) return;                                  // the finger owns the offset
    const float dt = std::min(GetFrameTime(), 0.05f);        // a hitch must not teleport the list
    if (dt <= 0.0f) return;
    const float hi = std::max(0.0f, maxScroll);
    if (s.offset < 0.0f || s.offset > hi) {
        // Past an end (overscrolled by a drag, or a glide that ran off): absorb and spring back.
        const float target = (s.offset < 0.0f) ? 0.0f : hi;
        const float maxOver = overLimit(viewportH);
        s.offset = std::clamp(s.offset + s.velocity * dt, -maxOver, hi + maxOver);
        s.velocity *= std::exp(-dt / SCROLL_OVER_TAU);
        s.offset += (target - s.offset) * (1.0f - std::exp(-dt / SCROLL_SPRING_TAU));
        if (std::fabs(s.offset - target) < 0.5f && std::fabs(s.velocity) < SCROLL_STOP) {
            s.offset = target;
            s.velocity = 0.0f;
        }
    } else if (s.velocity != 0.0f) {
        s.offset += s.velocity * dt;
        s.velocity *= std::pow(SCROLL_DECAY_PER_SEC, dt);
        if (std::fabs(s.velocity) < SCROLL_STOP) s.velocity = 0.0f;
    }
    s.lastOffset = s.offset;     // keep the sampler honest for the next drag
    s.lastTime = GetTime();
}

void scrollWheel(Scroll& s, float delta, float maxScroll) {
    s.velocity = 0.0f;           // a notch is a direct move, not a throw
    s.offset = std::clamp(s.offset - delta, 0.0f, std::max(0.0f, maxScroll));
    s.lastOffset = s.offset;
    s.lastTime = GetTime();
}

bool scrollWasTap(const Scroll& s, float mouseY) { return std::fabs(mouseY - s.grabMouseY) < TAP_SLOP_PX; }

std::string fitText(const char* text, int fontSize, float spacing, float maxW) {
    std::string s = text;
    if (MeasureTextEx(GetFontDefault(), s.c_str(), (float)fontSize, spacing).x <= maxW) return s;
    while (!s.empty()) {
        s.pop_back();
        const std::string probe = s + "...";
        if (MeasureTextEx(GetFontDefault(), probe.c_str(), (float)fontSize, spacing).x <= maxW) return probe;
    }
    return s;
}

void drawHSlider(Rectangle track, double frac, int knobR, const RlPalette& P) {
    DrawRectangle((int)track.x, (int)track.y, (int)track.width, (int)track.height, P.track);
    int hx = (int)track.x + (int)std::lround(frac * track.width);
    DrawRectangle((int)track.x, (int)track.y, hx - (int)track.x, (int)track.height, P.fill);
    int cy = (int)(track.y + track.height * 0.5f);
    DrawCircle(hx, cy, (float)knobR, P.text);
    DrawCircle(hx, cy, (float)knobR * 0.55f, P.btn);
}

void drawGameOver(App& app, const Layout& lo) {
    if (!(app.screen == Screen::GameOver && app.game)) return;
    const RlPalette P = toRl(app.pal);

    // Background consistent with menus
    ClearBackground(P.bg);

    // Title: GAME OVER
    const char* title = "GAME OVER";
    int titleSize = std::max(28, std::min((int)std::lround(lo.pxPerUnit * 0.9), 120));
    float titleSpacing = std::max(1.0f, (float)titleSize * 0.06f);
    Vector2 ts = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing);
    int titleX = (GetScreenWidth() - (int)ts.x) / 2;
    int titleY = lo.gridY + 20 + (int)std::lround(lo.pxPerUnit);
    drawShadowText(title, titleX, titleY, (float)titleSize, titleSpacing, P.text, P.shadow, 2, 2);

    // Score line
    const char* scoreLbl = TextFormat("Score: %d", app.game->getScore());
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
    if (!app.gameOverExportMsg.empty()) {
        int   efs = std::max(14, (int)std::lround(scoreSize * 0.5));
        float esp = std::max(1.0f, (float)efs * 0.06f);
        Vector2 esz = MeasureTextEx(GetFontDefault(), app.gameOverExportMsg.c_str(), (float)efs, esp);
        int ey = btnY + btnH + std::max(10, (int)std::lround(lo.pxPerUnit * 0.25));
        drawShadowText(app.gameOverExportMsg.c_str(), (GetScreenWidth() - (int)esz.x) / 2, ey,
                       (float)efs, esp, P.textDisabled, P.shadow, 1, 1);
    }

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && over) {
        app.pressedGameOverBack = true;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (over && app.pressedGameOverBack) {
            uiClick();
            // Return to main menu: clear current game so there is nothing to continue
            app.game.reset();
            app.renderer.reset();
            app.gameStarted = false;
            app.confirmNewGame = false;
            app.confirmConsumeClick = false;
            app.gameOverExportMsg.clear();
            app.screen = Screen::MainMenu;
        }
        app.pressedGameOverBack = false;
    }
}

void drawSpeedButtons(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (!(app.screen == Screen::InGame && app.game && app.game->isVolleyInProgress() && !app.sprintActive)) return;
    const RlPalette P = toRl(app.pal);

    // Settings: left-handed mode mirrors the button from the top-RIGHT buffer cell to the top-LEFT
    // one (row gridDim.y-1 is the always-empty buffer, so both cells are guaranteed clear of blocks).
    double bxView = cfg.leftHanded ? 0.5 : static_cast<double>(cfg.gridDim.x) - 0.5;
    Vec2D<int> cellCenterWin = lo.viewToWin(Vec2D<double>(bxView, static_cast<double>(cfg.gridDim.y) - 0.5));
    int cellPx = static_cast<int>(std::round(app.game->getBlockWidth() * lo.pxPerUnit));
    const int btnSize = std::max(24, static_cast<int>(std::round(cellPx * 0.7)));
    const int bx = cellCenterWin.x - btnSize / 2;
    const int by = cellCenterWin.y - btnSize / 2;
    auto drawIcon = [&](const Texture2D& icon) {
        if (icon.id == 0) return;
        Rectangle src{ 0, 0, (float)icon.width, (float)icon.height };
        Rectangle dst{ (float)bx, (float)by, (float)btnSize, (float)btnSize };
        DrawTexturePro(icon, src, dst, { 0, 0 }, 0.0f, P.icon);
    };
    // Settings: Skip FF bypasses the fast-forward stage entirely — the button offers sprint the
    // moment the volley starts (gameplay.cpp additionally ignores the FF factor under this flag).
    const bool skipFF = cfg.sprintEnabled && cfg.skipFastForward;
    if (skipFF)                       drawIcon(assets.sprint);
    else if (!app.fastForwardActive)  drawIcon(assets.fast);
    else if (app.sprintAvailable)     drawIcon(assets.sprint);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize) {
            app.pressedSpeedButton = true;
        }
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        Vector2 m = GetMousePosition();
        if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize && app.pressedSpeedButton) {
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
        app.pressedSpeedButton = false;
    }
}

void drawInGameBackButton(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::InGame) return;
    const RlPalette P = toRl(app.pal);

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
        DrawTexturePro(assets.hamburger, src, dst, { 0, 0 }, 0.0f, P.icon);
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
            uiClick();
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
        Rectangle src{ 0, 0, (float)assets.title.width, (float)assets.title.height };
        Rectangle dst{ (float)dstX, (float)dstY, (float)dstW, (float)dstH };
        DrawTexturePro(assets.title, src, dst, { 0, 0 }, 0.0f, P.text); // white-on-alpha wordmark -> the text ink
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
        const char* resumeLabel = (app.gameStarted && app.game)
            ? TextFormat("Resume (%d)", app.game->getScore()) : "Resume";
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
        if (!app.confirmNewGame && enabled && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && app.pressedMainMenuIndex == -1) {
            Vector2 m = GetMousePosition();
            if (CheckCollisionPointRec(m, r)) app.pressedMainMenuIndex = i;
        }
        if (!app.confirmNewGame && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            Vector2 m = GetMousePosition();
            if (app.pressedMainMenuIndex == i && CheckCollisionPointRec(m, r) && enabled) {
                uiClick();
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
                    app.themesNeedsReload = true; // reload data/themes + reset scroll on entry
                    app.themesScroll = Scroll{};
                    app.hubPreviewReseed = true;  // a fresh random preview scene per visit (grid view)
                } else if (i == 4) {
                    app.screen = Screen::Settings;
                    app.settingsScrollReset = true; // reset scroll/latches/toast on entry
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
        DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), P.scrim);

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
        DrawRectangleRounded(Rectangle{ (float)dlgX, (float)dlgY, (float)dlgW, (float)dlgH }, 0.2f, 10, P.panel);

        // Message (two lines, each centered)
        int msgY = dlgY + pad;
        int l1x = dlgX + (dlgW - (int)l1sz_m.x) / 2;
        int l2x = dlgX + (dlgW - (int)l2sz_m.x) / 2;
        float msgSpacing = std::max(1.0f, (float)fsMsg * 0.06f);
        drawShadowText(line1, l1x, msgY, (float)fsMsg, msgSpacing, P.text, P.shadow, 1, 1);
        int line2Y = msgY + (int)std::lround(l1sz_m.y) + lineGap;
        drawShadowText(line2, l2x, line2Y, (float)fsMsg, msgSpacing, P.text, P.shadow, 1, 1);

        // Buttons
        int btnY = dlgY + dlgH - pad - btnH2;
        Rectangle rCancel{ (float)(dlgX + pad), (float)btnY, (float)btnW2, (float)btnH2 };
        Rectangle rStart { (float)(dlgX + pad * 2 + btnW2), (float)btnY, (float)btnW2, (float)btnH2 };
        {
            Vector2 mp = GetMousePosition();
            Color bgC = pressedOver(mp, rCancel) ? P.btnPressed : P.btn;
            drawRoundedButton(rCancel, "Cancel", bgC, P.text, 0.5f, 0.5f);
            Color bgS = pressedOver(mp, rStart) ? P.btnPressed : P.btn;
            drawRoundedButton(rStart, "Start New", bgS, P.text, 0.5f, 0.5f);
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
                    uiClick();
                    startNewGame(app, cfg);
                    app.confirmNewGame = false;
                    app.screen = Screen::InGame;
                } else if (app.pressedModalButton == 1 && CheckCollisionPointRec(m, rCancel)) {
                    uiClick();
                    app.confirmNewGame = false;
                }
                app.pressedModalButton = 0;
            }
        }

        // Keyboard shortcuts
        if (IsKeyPressed(KEY_ENTER)) {
            uiClick();
            startNewGame(app, cfg);
            app.confirmNewGame = false;
            app.screen = Screen::InGame;
        } else if (IsKeyPressed(KEY_ESCAPE)) {
            uiClick();
            app.confirmNewGame = false;
        }
    }
}

// Shared confirm modal (dim overlay + panel + Cancel/OK), mirroring the New Game dialog. Draws an
// arbitrary stack of centered text lines and returns the user's choice THIS frame. `pressedLatch`
// (0 none/1 cancel/2 ok) and `consumeClick` (swallow the click that opened the modal) persist in App.
ModalResult drawConfirmModal(const Layout& lo, const std::vector<std::string>& lines,
                             const char* cancelLabel, const char* okLabel,
                             int& pressedLatch, bool& consumeClick, const RlPalette& P) {
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    DrawRectangle(0, 0, sw, sh, P.scrim);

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
    DrawRectangleRounded(Rectangle{ (float)dlgX, (float)dlgY, (float)dlgW, (float)dlgH }, 0.2f, 10, P.panel);

    int y = dlgY + pad;
    for (const auto& s : lines) {
        int w = (int)MeasureTextEx(GetFontDefault(), s.c_str(), (float)fsMsg, msgSpacing).x;
        drawShadowText(s.c_str(), dlgX + (dlgW - w) / 2, y, (float)fsMsg, msgSpacing, P.text, P.shadow, 1, 1);
        y += lineH + lineGap;
    }

    int btnY = dlgY + dlgH - pad - btnH;
    Rectangle rC{ (float)(dlgX + pad), (float)btnY, (float)btnW, (float)btnH };
    Rectangle rO{ (float)(dlgX + pad * 2 + btnW), (float)btnY, (float)btnW, (float)btnH };
    Vector2 mp = GetMousePosition();
    drawRoundedButton(rC, cancelLabel, pressedOver(mp, rC) ? P.btnPressed : P.btn, P.text, 0.5f, 0.5f);
    drawRoundedButton(rO, okLabel,     pressedOver(mp, rO) ? P.btnPressed : P.btn, P.text, 0.5f, 0.5f);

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
    if (res != ModalResult::None) uiClick(); // one shared cue for every confirm modal's resolve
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
    const RlPalette P = toRl(app.pal);

    // Reload + resort + reset scroll on entry (the menu button sets historyNeedsReload). Never read
    // the file per frame.
    if (app.historyNeedsReload) {
        reloadHistory(app, cfg);
        app.historyScroll = Scroll{};
        app.historyNeedsReload = false;
    }

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    innerPad = std::max(8, (int)std::lround(ppu * 0.18));
    const Color  triActive = P.textActive;
    const Color  triDim = P.textMuted;
    const Color  lblDim = P.textDim;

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
                uiClick();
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
            uiClick();
            if (rel == app.historySortColumn) {
                app.historySortDescending = !app.historySortDescending; // toggle direction
            } else {
                app.historySortColumn = rel;
                app.historySortDescending = true; // both columns default to descending when selected
            }
            sortHistory(app.historyEntries, app.historySortColumn, app.historySortDescending);
            app.historyScroll = Scroll{};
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
            DrawTexturePro(assets.back, bsrc, backRect, { 0, 0 }, 0.0f, P.icon);
        } else {
            drawShadowText("<", backX, backY, (float)bb, 1.0f, P.text, P.shadow, 1, 1);
        }
        {
            const char* pageTitle = "History";
            int   tfs = std::max(22, std::min((int)std::lround(ppu * 0.5), 64));
            float tsp = std::max(1.0f, (float)tfs * 0.06f);
            Vector2 tsz = MeasureTextEx(GetFontDefault(), pageTitle, (float)tfs, tsp);
            int tx = (sw - (int)tsz.x) / 2;
            int ty = backY + (bb - tfs) / 2;
            drawShadowText(pageTitle, tx, ty, (float)tfs, tsp, P.text, P.shadow, 2, 2);
        }
        {
            const char* bestLbl = TextFormat("Best: %d", app.historyBest);
            int   bfs = std::max(16, std::min((int)std::lround(ppu * 0.34), 44));
            float bsp = std::max(1.0f, (float)bfs * 0.06f);
            Vector2 bsz = MeasureTextEx(GetFontDefault(), bestLbl, (float)bfs, bsp);
            int bx = sw - pad - (int)bsz.x;
            int by = backY + (bb - bfs) / 2;
            drawShadowText(bestLbl, bx, by, (float)bfs, bsp, P.text, P.shadow, 1, 1);
        }
        bool a0 = (app.historySortColumn == 0);
        bool a1 = (app.historySortColumn == 1);
        drawShadowText("Game", listX + innerPad, hy, (float)headFS, headSpacing,
                       a0 ? P.text : lblDim, P.shadow, 1, 1);
        Vector2 l0 = MeasureTextEx(GetFontDefault(), "Game", (float)headFS, headSpacing);
        drawSortTri((float)(listX + innerPad) + l0.x + triS + 6.0f, triCy, triS,
                    a0 ? app.historySortDescending : true, a0 ? triActive : triDim);
        {
            const char* hdr = "Score";
            Vector2 l1 = MeasureTextEx(GetFontDefault(), hdr, (float)headFS, headSpacing);
            float tri1cx = (float)scoreRight - triS;
            int   lbl1x = (int)(tri1cx - triS - 6.0f - l1.x);
            drawShadowText(hdr, lbl1x, hy, (float)headFS, headSpacing, a1 ? P.text : lblDim, P.shadow, 1, 1);
            drawSortTri(tri1cx, triCy, triS, a1 ? app.historySortDescending : true,
                        a1 ? triActive : triDim);
        }
        DrawRectangle(listX, listTop - 3, listW, 2, P.rule); // separator under header
    };

    int   n = (int)app.historyEntries.size();
    float contentH = (float)n * (float)rowH;
    float maxScroll = std::max(0.0f, contentH - (float)listH);

    Rectangle listRect{ (float)listX, (float)listTop, (float)listW, (float)listH };
    if (!modalUp) {
        // Wheel scroll
        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) scrollWheel(app.historyScroll, wheel * (float)rowH * 3.0f, maxScroll);

        // A press in the list starts a drag; if it barely moves before release it counts as a row
        // click and opens that game's replay (touch-style: drag = scroll, tap = open).
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, listRect)) {
            scrollPress(app.historyScroll, mp.y);
        }
        if (app.historyScroll.dragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                scrollDrag(app.historyScroll, mp.y, maxScroll, (float)listH);
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (scrollWasTap(app.historyScroll, mp.y) &&
                    CheckCollisionPointRec(mp, listRect) && n > 0) {
                    int row = (int)std::floor(((float)mp.y - (float)listTop + app.historyScroll.offset) / (float)rowH);
                    if (row >= 0 && row < n) {
                        uiClick(); // any row tap commits one of the four actions below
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
                scrollRelease(app.historyScroll);
            }
        }
    }
    scrollUpdate(app.historyScroll, maxScroll, (float)listH);

    std::time_t nowT = std::time(nullptr); // anchor for the relative date shown in the Game column
    if (n == 0) {
        const char* empt = "No games yet.";
        int   efs = std::max(16, std::min((int)std::lround(ppu * 0.4), 48));
        float esp = std::max(1.0f, (float)efs * 0.06f);
        Vector2 esz = MeasureTextEx(GetFontDefault(), empt, (float)efs, esp);
        int ex = (sw - (int)esz.x) / 2;
        int ey = listTop + (listH - (int)esz.y) / 2;
        drawShadowText(empt, ex, ey, (float)efs, esp, lblDim, P.shadow, 1, 1);
    } else {
        for (int i = 0; i < n; ++i) {
            float ry = (float)listTop - app.historyScroll.offset + (float)i * (float)rowH;
            if (ry + rowH < (float)listTop || ry > (float)(listTop + listH)) continue; // cull off-screen
            const HistoryEntry& e = app.historyEntries[(size_t)i];
            if (i % 2 == 1) DrawRectangle(listX, (int)ry, listW, rowH, P.stripe);
            int ty = (int)ry + (rowH - rowFS) / 2;
            std::string when = formatHistoryTimestamp(e.endedAt, nowT);
            const char* left = TextFormat("#%ld - %s", e.id, when.c_str());
            drawShadowText(left, listX + innerPad, ty, (float)rowFS, rowSpacing, P.text, P.shadow, 1, 1);
            // Score, right-aligned just left of the action buttons.
            const char* right = TextFormat("%d", e.finalScore);
            Vector2 rsz = MeasureTextEx(GetFontDefault(), right, (float)rowFS, rowSpacing);
            drawShadowText(right, scoreRight - (int)rsz.x, ty, (float)rowFS, rowSpacing, P.text, P.shadow, 1, 1);
            // Action buttons. No hover states (touch game): the favorite icon only reflects whether
            // the game is pinned; the delete icon is a constant color.
            int byB = (int)ry + (rowH - actBtn) / 2;
            Color favTint = e.favorite ? P.iconAccent : P.iconMuted;
            Color expTint = P.iconExport; // cool gray-blue, distinct from fav gold / del gray
            Color delTint = P.iconSecondary;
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
    DrawRectangle(0, listTop + listH, sw, sh - (listTop + listH), P.bg);
    DrawRectangle(0, 0, sw, listTop, P.bg);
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
                             0.4f, 8, P.toast);
        drawShadowText(msg, boxX + padX, boxY + padY, (float)tfs, tsp, P.text, P.shadow, 1, 1);
    }

    // Open-replay confirmation (raised by a row click). Drawn last so it overlays the list.
    if (app.confirmOpenReplay) {
        std::vector<std::string> lines = {
            std::string("Open Replay: Game #") + std::to_string(app.pendingReplayId),
            std::string("Score: ") + std::to_string(app.pendingReplayScore),
            std::string("Ended: ") + formatHistoryTimestampFull(app.pendingReplayEndedAt)
        };
        ModalResult res = drawConfirmModal(lo, lines, "Cancel", "Open",
                                           app.pressedConfirmButton, app.confirmOpenConsumeClick, P);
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
                                           app.pressedConfirmButton, app.confirmDeleteConsumeClick, P);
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
    const RlPalette P = toRl(app.pal);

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
        DrawTexturePro(assets.back, src, backRect, { 0, 0 }, 0.0f, P.icon);
    } else {
        drawShadowText("<", backX, backY, (float)bb, 1.0f, P.text, P.shadow, 1, 1);
    }
    {
        const char* t = TextFormat("Game #%ld", app.replayId);
        int   tfs = std::max(20, std::min((int)std::lround(ppu * 0.45), 56));
        float tsp = std::max(1.0f, (float)tfs * 0.06f);
        Vector2 tsz = MeasureTextEx(GetFontDefault(), t, (float)tfs, tsp);
        drawShadowText(t, (sw - (int)tsz.x) / 2, backY + (bb - tfs) / 2, (float)tfs, tsp, P.text, P.shadow, 2, 2);
    }
    if (!modalUp) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect))
            app.pressedReplayBack = true;
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.pressedReplayBack && CheckCollisionPointRec(mp, backRect)) {
                uiClick();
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
        drawShadowText(lbl, (sw - (int)lsz.x) / 2, labelCY - (int)lsz.y / 2, (float)lfs, lsp, P.text, P.shadow, 2, 2);
    }

    // Track + handle
    int trackThk = std::max(3, (int)std::lround(ppu * 0.04));
    DrawRectangle(trackX, sliderCY - trackThk / 2, trackW, trackThk, P.track);
    float frac = (n > 1) ? (float)cur / (float)(n - 1) : 0.0f;
    int handleX = trackX + (int)std::lround(frac * trackW);
    int handleR = std::max(8, (int)std::lround(ppu * 0.16));
    DrawCircle(handleX, sliderCY, (float)handleR, P.text);
    DrawCircle(handleX, sliderCY, (float)handleR * 0.55f, P.btn);

    // Arrow buttons (apex-left / apex-right triangles), dimmed at the ends
    Rectangle laRect{ (float)pad, (float)(sliderCY - arrowW / 2), (float)arrowW, (float)arrowW };
    Rectangle raRect{ (float)(sw - pad - arrowW), (float)(sliderCY - arrowW / 2), (float)arrowW, (float)arrowW };
    bool laOn = (cur > 0), raOn = (cur < n - 1);
    Color laCol = laOn ? (pressedOver(mp, laRect) ? P.textActive : P.text) : P.track;
    Color raCol = raOn ? (pressedOver(mp, raRect) ? P.textActive : P.text) : P.track;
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
                uiClick(); app.replayRound--; app.replayNeedsApply = true;
            } else if (app.pressedReplayArrow == 1 && CheckCollisionPointRec(mp, raRect) && app.replayRound < n - 1) {
                uiClick(); app.replayRound++; app.replayNeedsApply = true;
            }
            app.pressedReplayArrow = -1;
        }
        // Keyboard arrows for fine control
        if (IsKeyPressed(KEY_LEFT)  && app.replayRound > 0)     { uiClick(); app.replayRound--; app.replayNeedsApply = true; }
        if (IsKeyPressed(KEY_RIGHT) && app.replayRound < n - 1) { uiClick(); app.replayRound++; app.replayNeedsApply = true; }
    }

    // --- Exit confirmation -> back to History ---
    if (app.confirmExitReplay) {
        ModalResult res = drawConfirmModal(lo, { "Exit replay?", "Return to history." }, "Cancel", "Exit",
                                           app.pressedConfirmButton, app.confirmExitConsumeClick, P);
        if (res == ModalResult::Confirm) exitReplay(app);
        else if (res == ModalResult::Cancel) app.confirmExitReplay = false;
    }
}

void drawDebug(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::Debug) return;
    const RlPalette P = toRl(app.pal);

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
        DrawTexturePro(assets.back, src, backRect, { 0, 0 }, 0.0f, P.icon);
    } else {
        drawShadowText("<", backX, backY, (float)bb, 1.0f, P.text, P.shadow, 1, 1);
    }
    {
        const char* t = "Debug";
        int   tfs = std::max(20, std::min((int)std::lround(ppu * 0.45), 56));
        float tsp = std::max(1.0f, (float)tfs * 0.06f);
        Vector2 tsz = MeasureTextEx(GetFontDefault(), t, (float)tfs, tsp);
        drawShadowText(t, (sw - (int)tsz.x) / 2, backY + (bb - tfs) / 2, (float)tfs, tsp, P.text, P.shadow, 2, 2);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect))
        app.pressedDebugBack = true;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (app.pressedDebugBack && CheckCollisionPointRec(mp, backRect)) { uiClick(); exitDebug(app); return; }
        app.pressedDebugBack = false;
    }

    // --- File-error state: no record loaded; show the reason + a hint, nothing else. ---
    if (!app.debugData.ok || n == 0) {
        const char* msg = app.debugFileError.empty() ? "No debug file loaded." : app.debugFileError.c_str();
        int   efs = std::max(16, std::min((int)std::lround(ppu * 0.34), 40));
        float esp = std::max(1.0f, (float)efs * 0.06f);
        Vector2 esz = MeasureTextEx(GetFontDefault(), msg, (float)efs, esp);
        drawShadowText(msg, (sw - (int)esz.x) / 2, sh / 2 - efs, (float)efs, esp, P.danger, P.shadow, 1, 1);
        const char* hint = "Point Config::debugSourcePath at an exported game (e.g. exports/not_enough_balls_game_<id>.json).";
        int   hfs = std::max(12, std::min((int)std::lround(ppu * 0.22), 26));
        float hsp = std::max(1.0f, (float)hfs * 0.06f);
        Vector2 hsz = MeasureTextEx(GetFontDefault(), hint, (float)hfs, hsp);
        drawShadowText(hint, (sw - (int)hsz.x) / 2, sh / 2 + efs / 2, (float)hfs, hsp, P.textHint, P.shadow, 1, 1);
        return;
    }

    const ReplayRound& rr = app.debugData.rounds[(size_t)cur];
    bool hasShot = !(rr.firedDir.x == 0.0 && rr.firedDir.y == 0.0);

    // --- Data readout panel (top-left, below the bar; translucent so it stays legible over blocks) ---
    {
        double ang = hasShot ? std::atan2(rr.firedDir.y, rr.firedDir.x) * 180.0 / NEB_PI : 0.0;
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
        DrawRectangle(pad - 4, dataY - 4, (int)wmax + 12, 3 * (dfs + 4) + 6, P.backdrop);
        int yy = dataY;
        for (auto* s : lines) { drawShadowText(s->c_str(), pad, yy, (float)dfs, dsp, P.textReadout, P.shadow, 1, 1); yy += dfs + 4; }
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
        const bool playPressed = pressedOver(mp, playRect);
        Color tint     = !hasShot ? P.track        : (playPressed ? P.textActive  : P.text); // bar/triangle fallbacks
        Color tintIcon = !hasShot ? P.iconDisabled : (playPressed ? P.iconPressed : P.icon); // whitened PNG
        if (icon.id != 0) {
            Rectangle src{ 0,0,(float)icon.width,(float)icon.height };
            DrawTexturePro(icon, src, playRect, { 0,0 }, 0.0f, tintIcon);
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
        drawShadowText(lbl, (sw - (int)lsz.x) / 2, labelCY - (int)lsz.y / 2, (float)lfs, lsp, P.text, P.shadow, 2, 2);
    }

    // Track + handle
    int trackThk = std::max(3, (int)std::lround(ppu * 0.04));
    DrawRectangle(trackX, sliderCY - trackThk / 2, trackW, trackThk, P.track);
    float frac = (n > 1) ? (float)cur / (float)(n - 1) : 0.0f;
    int handleX = trackX + (int)std::lround(frac * trackW);
    int handleR = std::max(8, (int)std::lround(ppu * 0.16));
    DrawCircle(handleX, sliderCY, (float)handleR, P.text);
    DrawCircle(handleX, sliderCY, (float)handleR * 0.55f, P.btn);

    // Prev/next-round arrows: reverse.png (left) / forward.png (right), triangle fallback if absent.
    Rectangle laRect{ (float)pad, (float)(sliderCY - arrowW / 2), (float)arrowW, (float)arrowW };
    Rectangle raRect{ (float)(sw - pad - arrowW), (float)(sliderCY - arrowW / 2), (float)arrowW, (float)arrowW };
    bool laOn = (cur > 0), raOn = (cur < n - 1);
    Color laCol = laOn ? (pressedOver(mp, laRect) ? P.textActive : P.text) : P.track;            // triangle fallback
    Color raCol = raOn ? (pressedOver(mp, raRect) ? P.textActive : P.text) : P.track;
    Color laColIcon = laOn ? (pressedOver(mp, laRect) ? P.iconPressed : P.icon) : P.iconDisabled; // whitened PNG
    Color raColIcon = raOn ? (pressedOver(mp, raRect) ? P.iconPressed : P.icon) : P.iconDisabled;
    {
        float acy = (float)sliderCY, as = arrowW * 0.28f;
        if (assets.reverse.id != 0) {
            Rectangle src{ 0,0,(float)assets.reverse.width,(float)assets.reverse.height };
            DrawTexturePro(assets.reverse, src, laRect, { 0,0 }, 0.0f, laColIcon);
        } else {
            float lx = laRect.x + arrowW * 0.5f;
            DrawTriangle(Vector2{ lx - as, acy }, Vector2{ lx + as, acy + as }, Vector2{ lx + as, acy - as }, laCol);
        }
        if (assets.forward.id != 0) {
            Rectangle src{ 0,0,(float)assets.forward.width,(float)assets.forward.height };
            DrawTexturePro(assets.forward, src, raRect, { 0,0 }, 0.0f, raColIcon);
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
        if (app.pressedDebugPlay && CheckCollisionPointRec(mp, playRect) && hasShot) { uiClick(); toggleDebugPlay(app, cfg); }
        app.pressedDebugPlay = false;
    }
    if (IsKeyPressed(KEY_SPACE) && hasShot) { uiClick(); toggleDebugPlay(app, cfg); }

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
            uiClick(); app.debugRound--; app.debugNeedsApply = true;
        } else if (app.pressedDebugArrow == 1 && CheckCollisionPointRec(mp, raRect) && app.debugRound < n - 1) {
            uiClick(); app.debugRound++; app.debugNeedsApply = true;
        }
        app.pressedDebugArrow = -1;
    }
    // Keyboard arrows for round scrub.
    if (IsKeyPressed(KEY_LEFT)  && app.debugRound > 0)     { uiClick(); app.debugRound--; app.debugNeedsApply = true; }
    if (IsKeyPressed(KEY_RIGHT) && app.debugRound < n - 1) { uiClick(); app.debugRound++; app.debugNeedsApply = true; }
}

// ─── Settings screen ────────────────────────────────────────────────────────────────────────────

// One row of the Settings page. The list is rebuilt every frame (buildSettingsRows), so conditional
// rows — Sprint unlock hides while Sprint is off; the export rows are desktop-only — simply fall
// out of the build instead of needing enable flags.
enum class SRowKind { Header, Number, Toggle, Choice, Button, Readout };
enum class SRowId {
    None, SpeedMult, FfPerScore, SprintOn, SkipFf, SprintUnlock, FfReadout,
    SoundOn, SoundVolume,
    ParticlesOn, RowShiftAnim, TargetFps, FpsOverlay, LeftHanded,
    AutoExport, ExportAll, ClearHistory, ResetAll,
    SprintIters, StatsOverlay
};
struct SettingsRowDef {
    SRowKind kind = SRowKind::Header;
    SRowId   id   = SRowId::None;
    const char* label = "";
    double* dv = nullptr;          // Number rows bind a double Config field...
    int*    iv = nullptr;          // ...or an int one (sprintMaxIters); Choice uses iv (targetFps)
    bool*   bv = nullptr;          // Toggle rows
    NumRange range{ 0.0, 0.0, 1.0 };
    double  defNum  = 0.0;         // default value (Number/Choice)
    bool    defBool = false;       // default value (Toggle)
    const char* btnLabel = "";     // Button rows: the caption on the right-side button
};

// Decimal places implied by a slider step (0.5 -> 1, 0.005 -> 3, 20000 -> 0), so every value
// readout shows exactly the tuning granularity — no more, no less.
static int stepDecimals(double step) {
    int d = 0;
    while (d < 6 && std::fabs(step - std::round(step)) > 1e-9) { step *= 10.0; ++d; }
    return d;
}
static void fmtSettingValue(char* buf, size_t n, const SettingsRowDef& d, double v) {
    if (d.iv) std::snprintf(buf, n, "%d", (int)std::lround(v));
    else      std::snprintf(buf, n, "%.*f", stepDecimals(d.range.step), v);
}
static void fmtSettingDefault(char* buf, size_t n, const SettingsRowDef& d) {
    if (d.iv) std::snprintf(buf, n, "(default %d)", (int)std::lround(d.defNum));
    else      std::snprintf(buf, n, "(default %.*f)", stepDecimals(d.range.step), d.defNum);
}

static std::vector<SettingsRowDef> buildSettingsRows(Config& cfg) {
    static const Config DEF{}; // built-in defaults, for the "(default X)" hints + per-row reset
    const SettingsRanges& R = SETTINGS_RANGES;
    std::vector<SettingsRowDef> rows;
    auto header = [&](const char* l) {
        SettingsRowDef d; d.kind = SRowKind::Header; d.label = l; rows.push_back(d);
    };
    auto number = [&](SRowId id, const char* l, double* v, const NumRange& r, double def) {
        SettingsRowDef d; d.kind = SRowKind::Number; d.id = id; d.label = l; d.dv = v; d.range = r; d.defNum = def; rows.push_back(d);
    };
    auto numberI = [&](SRowId id, const char* l, int* v, const NumRange& r, int def) {
        SettingsRowDef d; d.kind = SRowKind::Number; d.id = id; d.label = l; d.iv = v; d.range = r; d.defNum = (double)def; rows.push_back(d);
    };
    auto toggle = [&](SRowId id, const char* l, bool* v, bool def) {
        SettingsRowDef d; d.kind = SRowKind::Toggle; d.id = id; d.label = l; d.bv = v; d.defBool = def; rows.push_back(d);
    };
    auto choice = [&](SRowId id, const char* l, int* v, int def) {
        SettingsRowDef d; d.kind = SRowKind::Choice; d.id = id; d.label = l; d.iv = v; d.defNum = (double)def; rows.push_back(d);
    };
    auto button = [&](SRowId id, const char* l, const char* btn) {
        SettingsRowDef d; d.kind = SRowKind::Button; d.id = id; d.label = l; d.btnLabel = btn; rows.push_back(d);
    };
    auto readout = [&](SRowId id) {
        SettingsRowDef d; d.kind = SRowKind::Readout; d.id = id; rows.push_back(d);
    };

    header("SPEED & FAST-FORWARD");
    number (SRowId::SpeedMult,   "Base speed",   &cfg.speedMultiplier, R.speedMultiplier, DEF.speedMultiplier);
    number (SRowId::FfPerScore,  "FF per score", &cfg.ffPerScore,      R.ffPerScore,      DEF.ffPerScore);
    toggle (SRowId::SprintOn,    "Sprint",       &cfg.sprintEnabled,   DEF.sprintEnabled);
    if (cfg.sprintEnabled) { // dependent settings: hidden while their parent toggle is off
        toggle(SRowId::SkipFf, "Skip FF (instant sprint)", &cfg.skipFastForward, DEF.skipFastForward);
        if (!cfg.skipFastForward) // the unlock hold-time is moot when FF is skipped entirely
            number(SRowId::SprintUnlock, "Sprint unlock (s)", &cfg.sprintUnlockSeconds, R.sprintUnlockSeconds, DEF.sprintUnlockSeconds);
    }
    readout(SRowId::FfReadout);

    header("SOUND");
    toggle (SRowId::SoundOn, "Sound", &cfg.soundEnabled, DEF.soundEnabled);
    if (cfg.soundEnabled) // volume is moot while sound is off (the sprint-row hide pattern)
        numberI(SRowId::SoundVolume, "Volume (%)", &cfg.soundVolume, R.soundVolume, DEF.soundVolume);

    header("EFFECTS & DISPLAY");
    toggle (SRowId::ParticlesOn,  "Particles",           &cfg.particlesEnabled,    DEF.particlesEnabled);
    toggle (SRowId::RowShiftAnim, "Row-shift animation", &cfg.rowShiftAnimEnabled, DEF.rowShiftAnimEnabled);
    choice (SRowId::TargetFps,    "Target FPS",          &cfg.targetFps,           DEF.targetFps);
    toggle (SRowId::FpsOverlay,   "FPS overlay",         &cfg.fpsOverlay,          DEF.fpsOverlay);
    toggle (SRowId::LeftHanded,   "Left-handed mode",    &cfg.leftHanded,          DEF.leftHanded);

    header("DATA");
#if !defined(PLATFORM_ANDROID)
    // Desktop-only rows (the same hide pattern as the main menu's Debug entry): on Android a SAF
    // create-document picker per record would be unusable.
    toggle (SRowId::AutoExport,   "Auto-export finished games", &cfg.autoExportFinishedGames, DEF.autoExportFinishedGames);
    button (SRowId::ExportAll,    "Export all games",   "Export");
#endif
    button (SRowId::ClearHistory, "Clear history",      "Clear");
    button (SRowId::ResetAll,     "Reset all settings", "Reset");

    header("ADVANCED");
    // (No sprint-step row: sprintDtStep is a fixed engine constant — it bounds sprint's
    // event-ordering fidelity, so the player must not control it. See settings.h / AGENTS.md §6.)
    numberI(SRowId::SprintIters,  "Sprint max iters",     &cfg.sprintMaxIters, R.sprintMaxIters, DEF.sprintMaxIters);
    toggle (SRowId::StatsOverlay, "Engine stats overlay", &cfg.statsOverlay,   DEF.statsOverlay);
    return rows;
}

void drawSettings(App& app, Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::Settings) return;
    const RlPalette P = toRl(app.pal);

    // Entry reset (the main-menu Settings button sets the flag).
    if (app.settingsScrollReset) {
        app.settingsScroll = Scroll{};
        app.settingsActiveSlider = -1;
        app.pressedSettingsBack = false;
        app.settingsToastMsg.clear();
        app.settingsScrollReset = false;
    }

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    innerPad = std::max(8, (int)std::lround(ppu * 0.18));
    const Color  lblDim = P.textDim;
    const Color  accent = P.accent; // the History favorite gold, here the "non-default" marker
    Vector2 mp = GetMousePosition();
    const bool modalUp = app.confirmClearHistory || app.confirmExportAll || app.confirmResetSettings;

    std::vector<SettingsRowDef> rows = buildSettingsRows(cfg);
    const int n = (int)rows.size();

    // --- Top bar geometry (identical to History) + back input ---
    int bb    = std::max(28, (int)std::lround(ppu * 0.6));
    int backX = pad;
    int backY = std::max(pad, (lo.gridY - bb) / 2);
    Rectangle backRect{ (float)backX, (float)backY, (float)bb, (float)bb };
    if (!modalUp) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect))
            app.pressedSettingsBack = true;
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.pressedSettingsBack && CheckCollisionPointRec(mp, backRect)) {
                uiClick();
                app.settingsScroll.dragging = false; // press-latch hygiene on the screen switch
                app.settingsActiveSlider = -1;
                app.screen = Screen::MainMenu;
            }
            app.pressedSettingsBack = false;
        }
    }

    // --- Row geometry: variable heights -> prefix-sum offsets ---
    int listX = pad;
    int listW = sw - 2 * pad;
    int listTop = backY + bb + std::max(pad, (int)std::lround(ppu * 0.3));
    int bottomMargin = std::max(pad, (int)std::lround(ppu * 0.5));
    int listH = std::max(0, (sh - bottomMargin) - listTop);
    int rowFS = std::max(14, std::min((int)std::lround(ppu * 0.30), 40));
    float rowSpacing = std::max(1.0f, (float)rowFS * 0.06f);
    int hintFS = std::max(11, (int)std::lround(rowFS * 0.72));
    float hintSp = std::max(1.0f, (float)hintFS * 0.06f);

    int hHeader = std::max(30, (int)std::lround(ppu * 0.55));
    int hNumber = std::max(64, (int)std::lround(ppu * 1.35)); // two visual lines: label/value + slider
    int hPlain  = std::max(40, (int)std::lround(ppu * 0.8));  // the History row height
    auto rowHeight = [&](const SettingsRowDef& d) -> int {
        switch (d.kind) {
            case SRowKind::Header:  return hHeader;
            case SRowKind::Number:  return hNumber;
            case SRowKind::Readout: return std::max(24, (int)std::lround(hPlain * 0.7));
            default:                return hPlain;
        }
    };
    std::vector<int> rowY((size_t)n + 1, 0);
    for (int i = 0; i < n; ++i) rowY[(size_t)i + 1] = rowY[(size_t)i] + rowHeight(rows[(size_t)i]);
    float contentH = (float)rowY[(size_t)n];
    float maxScroll = std::max(0.0f, contentH - (float)listH);
    Rectangle listRect{ (float)listX, (float)listTop, (float)listW, (float)listH };
    auto rowTopY = [&](int i) -> float { return (float)listTop - app.settingsScroll.offset + (float)rowY[(size_t)i]; };
    auto rowAt = [&](float my) -> int {
        float rel = my - (float)listTop + app.settingsScroll.offset;
        if (rel < 0.0f || rel >= contentH) return -1;
        for (int i = 0; i < n; ++i) if (rel < (float)rowY[(size_t)i + 1]) return i;
        return -1;
    };

    // Per-kind control geometry, computed identically for drawing and hit-testing.
    struct NumRects { Rectangle minus, plus, track, trackHit, reset; bool modified; int line1Y; };
    auto numberRects = [&](const SettingsRowDef& d, float ry) -> NumRects {
        NumRects g{};
        g.line1Y = (int)ry + std::max(4, (int)std::lround(hNumber * 0.10));
        int line2CY = (int)ry + (int)std::lround(hNumber * 0.70);
        int bs  = std::max(24, (int)std::lround(hNumber * 0.36));
        int gap = std::max(10, (int)std::lround(ppu * 0.2));
        g.minus = Rectangle{ (float)(listX + innerPad), (float)(line2CY - bs / 2), (float)bs, (float)bs };
        g.plus  = Rectangle{ (float)(listX + listW - innerPad - bs), (float)(line2CY - bs / 2), (float)bs, (float)bs };
        float tx = g.minus.x + (float)bs + (float)gap;
        float tw = std::max(1.0f, g.plus.x - (float)gap - tx);
        g.track    = Rectangle{ tx, (float)(line2CY - 2), tw, 4.0f };
        g.trackHit = Rectangle{ tx - 6.0f, (float)(line2CY - bs / 2), tw + 12.0f, (float)bs };
        double v = d.dv ? *d.dv : (double)*d.iv;
        g.modified = std::fabs(v - d.defNum) > d.range.step * 0.5;
        if (g.modified) {
            // The gold dot + "(default X)" hint sit left of the value; together they are the
            // per-row reset tap target.
            char vb[32], hb[48];
            fmtSettingValue(vb, sizeof vb, d, v);
            fmtSettingDefault(hb, sizeof hb, d);
            Vector2 vsz = MeasureTextEx(GetFontDefault(), vb, (float)rowFS, rowSpacing);
            Vector2 hsz = MeasureTextEx(GetFontDefault(), hb, (float)hintFS, hintSp);
            float dotR = std::max(3.0f, (float)hintFS * 0.18f);
            float hx = (float)(listX + listW - innerPad) - vsz.x - (float)std::max(8, rowFS / 2) - hsz.x;
            g.reset = Rectangle{ hx - dotR * 4.0f, (float)g.line1Y - 4.0f, hsz.x + dotR * 4.0f, (float)rowFS + 8.0f };
        }
        return g;
    };
    auto rightCtlRect = [&](const SettingsRowDef& d, float ry) -> Rectangle {
        int rh = rowHeight(d);
        int h  = std::max(24, (int)std::lround(hPlain * 0.55));
        int w  = (d.kind == SRowKind::Toggle) ? std::max(56, (int)std::lround(ppu * 0.95))
                                              : std::max(100, (int)std::lround(ppu * 1.7));
        return Rectangle{ (float)(listX + listW - innerPad - w), ry + (float)(rh - h) * 0.5f, (float)w, (float)h };
    };

    auto snapToStep = [](double v, const NumRange& r) -> double {
        double snapped = r.min + std::round((v - r.min) / r.step) * r.step;
        return std::clamp(snapped, r.min, r.max);
    };
    auto numGet = [](const SettingsRowDef& d) -> double { return d.dv ? *d.dv : (double)*d.iv; };
    auto numSet = [](const SettingsRowDef& d, double v) { if (d.dv) *d.dv = v; else *d.iv = (int)std::lround(v); };

    // The single change funnel: push side effects where a setting needs applying beyond the Config
    // field itself, then persist write-through (commit=false while a slider drags: cfg updates live,
    // the disk write waits for release).
    auto applySettingChange = [&](SRowId id, bool commit) {
        switch (id) {
            case SRowId::ParticlesOn:
            case SRowId::RowShiftAnim:
                if (app.game) applyGameTuning(*app.game, cfg); // replay/debug Games are rebuilt on entry
                break;
            case SRowId::TargetFps:
                SetTargetFPS(cfg.targetFps); // 0 = uncapped
                break;
            case SRowId::SoundOn:
            case SRowId::SoundVolume:
                sound::applyVolume(cfg); // runs on commit=false too, so a slider drag is heard live
                break;
            default: break; // everything else is read live from cfg
        }
        if (commit) saveSettings(cfg);
    };

    // --- Input (all gated while a modal is up) ---
    if (!modalUp) {
        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) scrollWheel(app.settingsScroll, wheel * (float)hPlain * 3.0f, maxScroll);

        // A press on a Number row's slider track captures the slider (horizontal drag); a press
        // anywhere else in the list starts a touch-style scroll drag whose near-stationary release
        // counts as a tap — exactly the History-row model.
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, listRect)) {
            int r = rowAt(mp.y);
            bool captured = false;
            if (r >= 0 && rows[(size_t)r].kind == SRowKind::Number) {
                NumRects g = numberRects(rows[(size_t)r], rowTopY(r));
                if (CheckCollisionPointRec(mp, g.trackHit)) {
                    app.settingsActiveSlider = r;
                    captured = true;
                }
            }
            if (!captured) {
                scrollPress(app.settingsScroll, mp.y);
            }
        }
        if (app.settingsActiveSlider >= 0 && app.settingsActiveSlider < n &&
            rows[(size_t)app.settingsActiveSlider].kind == SRowKind::Number) {
            const SettingsRowDef& d = rows[(size_t)app.settingsActiveSlider];
            NumRects g = numberRects(d, rowTopY(app.settingsActiveSlider));
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                float f = std::clamp((mp.x - g.track.x) / g.track.width, 0.0f, 1.0f);
                double v = snapToStep(d.range.min + (double)f * (d.range.max - d.range.min), d.range);
                if (v != numGet(d)) { numSet(d, v); applySettingChange(d.id, false); }
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                applySettingChange(d.id, true); // persist once, on release
                uiClick(); // release-only (no per-step drag noise); on the Volume row this previews the new level
                app.settingsActiveSlider = -1;
            }
        } else {
            app.settingsActiveSlider = -1;
        }
        if (app.settingsScroll.dragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                scrollDrag(app.settingsScroll, mp.y, maxScroll, (float)listH);
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (scrollWasTap(app.settingsScroll, mp.y) && CheckCollisionPointRec(mp, listRect)) {
                    int r = rowAt(mp.y);
                    if (r >= 0) {
                        const SettingsRowDef& d = rows[(size_t)r];
                        float ry = rowTopY(r);
                        if (d.kind == SRowKind::Number) {
                            NumRects g = numberRects(d, ry);
                            double v = numGet(d);
                            auto commitNum = [&](double nv) {
                                nv = snapToStep(nv, d.range);
                                if (nv != numGet(d)) { numSet(d, nv); applySettingChange(d.id, true); uiClick(); }
                            };
                            if (CheckCollisionPointRec(mp, g.minus))                  commitNum(v - d.range.step);
                            else if (CheckCollisionPointRec(mp, g.plus))              commitNum(v + d.range.step);
                            else if (g.modified && CheckCollisionPointRec(mp, g.reset)) commitNum(d.defNum);
                        } else if (d.kind == SRowKind::Toggle && CheckCollisionPointRec(mp, rightCtlRect(d, ry))) {
                            *d.bv = !*d.bv;
                            applySettingChange(d.id, true);
                            uiClick(); // after the volume side effect: muting is silent, unmuting clicks
                        } else if (d.kind == SRowKind::Choice && CheckCollisionPointRec(mp, rightCtlRect(d, ry))) {
                            int cur = 0;
                            for (int c = 0; c < SETTINGS_FPS_CHOICE_COUNT; ++c)
                                if (SETTINGS_FPS_CHOICES[c] == *d.iv) { cur = c; break; }
                            *d.iv = SETTINGS_FPS_CHOICES[(cur + 1) % SETTINGS_FPS_CHOICE_COUNT];
                            applySettingChange(d.id, true);
                            uiClick();
                        } else if (d.kind == SRowKind::Button && CheckCollisionPointRec(mp, rightCtlRect(d, ry))) {
                            uiClick();
                            if (d.id == SRowId::ExportAll)    { app.confirmExportAll    = true; app.confirmExportAllConsumeClick = true; }
                            if (d.id == SRowId::ClearHistory) { app.confirmClearHistory = true; app.confirmClearConsumeClick     = true; }
                            if (d.id == SRowId::ResetAll)     { app.confirmResetSettings = true; app.confirmResetConsumeClick    = true; }
                        }
                    }
                }
                scrollRelease(app.settingsScroll);
            }
        }
    }
    scrollUpdate(app.settingsScroll, maxScroll, (float)listH);

    // --- Rows ---
    for (int i = 0; i < n; ++i) {
        const SettingsRowDef& d = rows[(size_t)i];
        float ry = rowTopY(i);
        int rh = rowHeight(d);
        if (ry + (float)rh < (float)listTop || ry > (float)(listTop + listH)) continue; // cull off-screen
        int tyC = (int)ry + (rh - rowFS) / 2;
        switch (d.kind) {
        case SRowKind::Header: {
            int hfs = std::max(13, (int)std::lround(rowFS * 0.8));
            drawShadowText(d.label, listX + innerPad, (int)ry + rh - hfs - 6, (float)hfs,
                           std::max(1.0f, (float)hfs * 0.1f), P.textSecondary, P.shadow, 1, 1);
            DrawRectangle(listX, (int)ry + rh - 2, listW, 2, P.rule);
            break;
        }
        case SRowKind::Number: {
            NumRects g = numberRects(d, ry);
            drawShadowText(d.label, listX + innerPad, g.line1Y, (float)rowFS, rowSpacing, P.text, P.shadow, 1, 1);
            double v = numGet(d);
            char vb[32];
            fmtSettingValue(vb, sizeof vb, d, v);
            Vector2 vsz = MeasureTextEx(GetFontDefault(), vb, (float)rowFS, rowSpacing);
            drawShadowText(vb, listX + listW - innerPad - (int)vsz.x, g.line1Y, (float)rowFS, rowSpacing, P.text, P.shadow, 1, 1);
            if (g.modified) {
                char hb[48];
                fmtSettingDefault(hb, sizeof hb, d);
                float dotR = std::max(3.0f, (float)hintFS * 0.18f);
                int hy = g.line1Y + (rowFS - hintFS) / 2 + 1;
                drawShadowText(hb, (int)(g.reset.x + dotR * 4.0f), hy, (float)hintFS, hintSp, lblDim, P.shadow, 1, 1);
                DrawCircle((int)(g.reset.x + dotR * 1.5f), g.line1Y + rowFS / 2, dotR, accent);
            }
            bool pressM = !modalUp && pressedOver(mp, g.minus);
            bool pressP = !modalUp && pressedOver(mp, g.plus);
            drawRoundedButton(g.minus, "-", pressM ? P.btnPressed : P.btn, P.text, 0.35f, 0.6f);
            drawRoundedButton(g.plus,  "+", pressP ? P.btnPressed : P.btn, P.text, 0.35f, 0.6f);
            DrawRectangle((int)g.track.x, (int)g.track.y, (int)g.track.width, (int)g.track.height, P.track);
            double frac = (d.range.max > d.range.min) ? (v - d.range.min) / (d.range.max - d.range.min) : 0.0;
            int hx2 = (int)g.track.x + (int)std::lround(frac * g.track.width);
            DrawRectangle((int)g.track.x, (int)g.track.y, hx2 - (int)g.track.x, (int)g.track.height, P.fill);
            int cy2 = (int)(g.track.y + g.track.height * 0.5f);
            int hr = std::max(7, (int)std::lround(ppu * 0.13));
            DrawCircle(hx2, cy2, (float)hr, P.text);
            DrawCircle(hx2, cy2, (float)hr * 0.55f, P.btn);
            break;
        }
        case SRowKind::Toggle: {
            drawShadowText(d.label, listX + innerPad, tyC, (float)rowFS, rowSpacing, P.text, P.shadow, 1, 1);
            Rectangle pr = rightCtlRect(d, ry);
            bool on = *d.bv;
            DrawRectangleRounded(pr, 1.0f, 8, on ? P.toggleOn : P.toggleOff);
            float kr = pr.height * 0.5f - 3.0f;
            float kx = on ? (pr.x + pr.width - kr - 4.0f) : (pr.x + kr + 4.0f);
            DrawCircle((int)kx, (int)(pr.y + pr.height * 0.5f), kr, P.text);
            if (*d.bv != d.defBool)
                DrawCircle((int)pr.x - 12, (int)(pr.y + pr.height * 0.5f), std::max(3.0f, (float)hintFS * 0.18f), accent);
            break;
        }
        case SRowKind::Choice: {
            drawShadowText(d.label, listX + innerPad, tyC, (float)rowFS, rowSpacing, P.text, P.shadow, 1, 1);
            Rectangle pr = rightCtlRect(d, ry);
            char cb[16];
            if (*d.iv == 0) std::snprintf(cb, sizeof cb, "Uncapped");
            else            std::snprintf(cb, sizeof cb, "%d", *d.iv);
            bool pressed = !modalUp && pressedOver(mp, pr);
            drawRoundedButton(pr, cb, pressed ? P.btnPressed : P.btn, P.text, 0.5f, 0.5f);
            if (*d.iv != (int)std::lround(d.defNum))
                DrawCircle((int)pr.x - 12, (int)(pr.y + pr.height * 0.5f), std::max(3.0f, (float)hintFS * 0.18f), accent);
            break;
        }
        case SRowKind::Button: {
            drawShadowText(d.label, listX + innerPad, tyC, (float)rowFS, rowSpacing, P.text, P.shadow, 1, 1);
            Rectangle pr = rightCtlRect(d, ry);
            bool pressed = !modalUp && pressedOver(mp, pr);
            drawRoundedButton(pr, d.btnLabel, pressed ? P.btnPressed : P.btn, P.text, 0.5f, 0.5f);
            break;
        }
        case SRowKind::Readout: {
            // Live FF preview: mirrors gameplay.cpp stepSimulation EXACTLY, including the fixed
            // min/max clamps (which are deliberately not settings).
            int s = (app.gameStarted && app.game) ? app.game->getScore() : 100;
            double proposed = 1.0 + cfg.ffPerScore * (double)std::max(0, s - 1);
            if (proposed < cfg.minFastForwardFactor) proposed = cfg.minFastForwardFactor;
            if (proposed > cfg.maxFastForwardFactor) proposed = cfg.maxFastForwardFactor;
            char rb[96];
            if (app.gameStarted && app.game)
                std::snprintf(rb, sizeof rb, "Fast-forward now (score %d): x%.1f", s, proposed);
            else
                std::snprintf(rb, sizeof rb, "Fast-forward at score %d: x%.1f", s, proposed);
            drawShadowText(rb, listX + innerPad, (int)ry + (rh - hintFS) / 2, (float)hintFS, hintSp, lblDim, P.shadow, 1, 1);
            break;
        }
        }
    }

    // Clip by over-drawing the background outside the list (Android-safe; see drawHistory's
    // scissor rationale), then the header chrome on top so the first row can't bleed up under it.
    DrawRectangle(0, listTop + listH, sw, sh - (listTop + listH), P.bg);
    DrawRectangle(0, 0, sw, listTop, P.bg);
    if (assets.back.id != 0) {
        Rectangle src{ 0, 0, (float)assets.back.width, (float)assets.back.height };
        DrawTexturePro(assets.back, src, backRect, { 0, 0 }, 0.0f, P.icon);
    } else {
        drawShadowText("<", backX, backY, (float)bb, 1.0f, P.text, P.shadow, 1, 1);
    }
    {
        const char* pageTitle = "Settings";
        int   tfs = std::max(22, std::min((int)std::lround(ppu * 0.5), 64));
        float tsp = std::max(1.0f, (float)tfs * 0.06f);
        Vector2 tsz = MeasureTextEx(GetFontDefault(), pageTitle, (float)tfs, tsp);
        drawShadowText(pageTitle, (sw - (int)tsz.x) / 2, backY + (bb - tfs) / 2, (float)tfs, tsp, P.text, P.shadow, 2, 2);
    }
    DrawRectangle(listX, listTop - 3, listW, 2, P.rule);

    // Transient status toast (export-all / clear / reset feedback) — the History-toast idiom.
    if (!app.settingsToastMsg.empty() && GetTime() < app.settingsToastUntil) {
        const char* msg = app.settingsToastMsg.c_str();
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
                             0.4f, 8, P.toast);
        drawShadowText(msg, boxX + padX, boxY + padY, (float)tfs, tsp, P.text, P.shadow, 1, 1);
    }

    // --- Confirm modals (only one can be up; each raised by its own Data-row button) ---
    if (app.confirmExportAll) {
        ModalResult res = drawConfirmModal(lo, { "Export all games?", "Writes exports/not_enough_balls_game_<id>.json" },
                                           "Cancel", "Export", app.pressedConfirmButton, app.confirmExportAllConsumeClick, P);
        if (res == ModalResult::Confirm) {
            std::string msg;
            exportAllGameRecords(cfg.historyPath.c_str(), msg);
            app.settingsToastMsg = msg;
            app.settingsToastUntil = GetTime() + 3.0;
            app.confirmExportAll = false;
        } else if (res == ModalResult::Cancel) {
            app.confirmExportAll = false;
        }
    }
    if (app.confirmClearHistory) {
        ModalResult res = drawConfirmModal(lo, { "Clear all history?", "Deletes every game and favorite.",
                                                "Game numbering restarts at #1." },
                                           "Cancel", "Clear", app.pressedConfirmButton, app.confirmClearConsumeClick, P);
        if (res == ModalResult::Confirm) {
            clearHistoryStore(cfg.historyPath.c_str(), cfg.favoritesPath.c_str(), cfg.gameCounterPath.c_str());
            app.historyEntries.clear();   // refresh the session caches; the live run is untouched
            app.historyBest = 0;
            app.historyNeedsReload = true;
            app.settingsToastMsg = "History cleared";
            app.settingsToastUntil = GetTime() + 3.0;
            app.confirmClearHistory = false;
        } else if (res == ModalResult::Cancel) {
            app.confirmClearHistory = false;
        }
    }
    if (app.confirmResetSettings) {
        ModalResult res = drawConfirmModal(lo, { "Reset all settings?", "Restores every default." },
                                           "Cancel", "Reset", app.pressedConfirmButton, app.confirmResetConsumeClick, P);
        if (res == ModalResult::Confirm) {
            resetSettingsToDefaults(cfg);
            saveSettings(cfg);
            loadActiveTheme(app, cfg); // the theme choice is a setting too: back to Default, live
            SetTargetFPS(cfg.targetFps);
            if (app.game) applyGameTuning(*app.game, cfg);
            sound::applyVolume(cfg);
            app.settingsToastMsg = "Settings reset";
            app.settingsToastUntil = GetTime() + 3.0;
            app.confirmResetSettings = false;
        } else if (res == ModalResult::Cancel) {
            app.confirmResetSettings = false;
        }
    }
}

void drawOverlays(App& app, const Config& cfg, const Layout& lo) {
    // These sit on top of EVERY screen, so they must use the palette the screen underneath was painted
    // in -- the Theme Editor repaints the whole window in the in-edit palette, and the FPS readout kept
    // the active theme's tint over it.
    const RlPalette P = toRl(app.screen == Screen::ThemeEditor ? app.editPal : app.pal);
    // FPS overlay: every screen, dim, top-RIGHT corner (the top-left is taken by the header back
    // buttons / in-game hamburger).
    if (cfg.fpsOverlay) {
        const char* t = TextFormat("%d FPS", GetFPS());
        const float fs = 22.0f;
        Vector2 z = MeasureTextEx(GetFontDefault(), t, fs, 1.0f);
        drawShadowText(t, GetScreenWidth() - (int)z.x - 8, 6, fs, 1.0f, P.textFps, P.shadow, 1, 1);
    }
    // Engine stats overlay: in-game only, tucked between the score row and the top of the board —
    // the same top-bar anchor as the Debug page's data panel, so it overlays the top margin band
    // without pushing the board down. Draw-only — it can never eat aim input.
    if (cfg.statsOverlay && app.screen == Screen::InGame && app.game) {
        const Game& g = *app.game;
        char l0[64], l1[80], l2[32];
        std::snprintf(l0, sizeof l0, "FPS %d   FF x%.1f%s", GetFPS(), app.lastFfFactor,
                      app.sprintActive ? "   SPRINT" : "");
        std::snprintf(l1, sizeof l1, "balls %d (+%d pending, %d returning)",
                      (int)g.getActiveBalls().size(), g.getPendingSpawnCount(), (int)g.getReturningBalls().size());
        std::snprintf(l2, sizeof l2, "paths %d", (int)g.getPaths().size());
        const char* lines[3] = { l0, l1, l2 };
        int   fs = std::max(12, std::min((int)std::lround(lo.pxPerUnit * 0.2), 22));
        float sp = std::max(1.0f, (float)fs * 0.06f);
        float wmax = 0.0f;
        for (const char* s : lines) {
            Vector2 z = MeasureTextEx(GetFontDefault(), s, (float)fs, sp);
            if (z.x > wmax) wmax = z.x;
        }
        int lineH = fs + 4;
        int pad = std::max(12, (int)std::lround(lo.pxPerUnit * 0.25));
        int bb  = std::max(28, (int)std::lround(lo.pxPerUnit * 0.6));
        int backY = std::max(pad, (lo.gridY - bb) / 2);       // the Debug data panel's anchor math
        int x = pad;
        int y = backY + bb + std::max(4, (int)std::lround(lo.pxPerUnit * 0.08));
        DrawRectangle(x - 4, y - 4, (int)wmax + 12, 3 * lineH + 6, P.backdrop);
        for (const char* s : lines) {
            drawShadowText(s, x, y, (float)fs, sp, P.textReadout, P.shadow, 1, 1);
            y += lineH;
        }
    }
}

} // namespace ui
