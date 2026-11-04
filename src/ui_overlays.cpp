// Post-chrome overlays, drawn LAST every frame: the FPS readout (every screen) and the in-game
// engine-stats panel. Draw-only — no input.
#include "ui_internal.h"
#include "game.h"       // engine stats: balls / pending spawns / paths
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ui {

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
    if (cfg.statsOverlay && app.screen == Screen::InGame && app.scene.game) {
        const Game& g = *app.scene.game;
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
        const Rectangle br = headerBackRect(lo);              // the Debug data panel's anchor math
        int x = (int)br.x;
        int y = (int)(br.y + br.height) + std::max(4, (int)std::lround(lo.pxPerUnit * 0.08));
        DrawRectangle(x - 4, y - 4, (int)wmax + 12, 3 * lineH + 6, P.backdrop);
        for (const char* s : lines) {
            drawShadowText(s, x, y, (float)fs, sp, P.textReadout, P.shadow, 1, 1);
            y += lineH;
        }
    }
}

} // namespace ui
