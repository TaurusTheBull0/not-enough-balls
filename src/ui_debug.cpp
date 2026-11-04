// Desktop-only Debug page: scrub / play a game loaded from cfg.debugSourcePath (an exported log) with
// the full computed trajectory overlaid (main.cpp renders the scene; this is the chrome + input).
#include "ui_internal.h"
#include "game.h"       // live balls / blocks left for the data panel
#include <algorithm>
#include <cmath>
#include <string>

namespace ui {

void drawDebug(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::Debug) return;
    const RlPalette P = toRl(app.pal);

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    n   = (int)app.debug.data.rounds.size();
    Vector2 mp = GetMousePosition();

    int cur = app.debug.round;
    if (n > 0) { if (cur < 0) cur = 0; else if (cur > n - 1) cur = n - 1; }

    // --- Top bar: small back.png (left) + "Debug" (center). Back -> straight to the main menu. ---
    const Rectangle backRect = headerBackRect(lo);
    drawHeaderChrome(assets, lo, "Debug", P);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect))
        app.debug.pressedBack = true;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (app.debug.pressedBack && CheckCollisionPointRec(mp, backRect)) { uiClick(); exitDebug(app); return; }
        app.debug.pressedBack = false;
    }

    // --- File-error state: no record loaded; show the reason + a hint, nothing else. ---
    if (!app.debug.data.ok || n == 0) {
        const char* msg = app.debug.fileError.empty() ? "No debug file loaded." : app.debug.fileError.c_str();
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

    const ReplayRound& rr = app.debug.data.rounds[(size_t)cur];
    const bool hasShot = rr.hasShot();

    // --- Data readout panel (top-left, below the bar; translucent so it stays legible over blocks) ---
    {
        double ang = hasShot ? std::atan2(rr.firedDir.y, rr.firedDir.x) * 180.0 / NEB_PI : 0.0;
        int liveBalls = app.debug.scene.game ? (int)app.debug.scene.game->getActiveBalls().size() : 0;
        int blocksLeft = 0;
        if (app.debug.scene.game) for (unsigned int v : app.debug.scene.game->getBlocks()) if (v != 0) ++blocksLeft;
        const char* state = app.debug.playing ? "PLAYING" : (app.debug.volleyLive ? "PAUSED" : "READY");
        std::string l0 = TextFormat("Game #%ld   round %d/%d   score %d   %s", app.debug.data.id, cur + 1, n, rr.roundIndex + 1, state);
        std::string l1 = hasShot
            ? std::string(TextFormat("pos (%.3f, %.3f)   dir (%.4f, %.4f)  %.1f deg", rr.firedPos.x, rr.firedPos.y, rr.firedDir.x, rr.firedDir.y, ang))
            : std::string(TextFormat("pos (%.3f, %.3f)   dir: unfired setup round", rr.firedPos.x, rr.firedPos.y));
        std::string l2 = TextFormat("path bounces %d   blocks left %d   live balls %d", (int)app.debug.trajectory.collisions.size(), blocksLeft, liveBalls);
        const std::string* lines[3] = { &l0, &l1, &l2 };
        int dfs = std::max(12, std::min((int)std::lround(ppu * 0.2), 24));
        float dsp = std::max(1.0f, (float)dfs * 0.06f);
        float wmax = 0.0f;
        for (auto* s : lines) { Vector2 z = MeasureTextEx(GetFontDefault(), s->c_str(), (float)dfs, dsp); if (z.x > wmax) wmax = z.x; }
        int dataY = (int)(backRect.y + backRect.height) + std::max(4, (int)std::lround(ppu * 0.08));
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

    // Play / pause button (icon reflects the run state; dimmed for an unfired setup round).
    int playSz = std::max(32, (int)std::lround(ppu * 0.72));
    Rectangle playRect{ (float)((sw - playSz) / 2), (float)(playCY - playSz / 2), (float)playSz, (float)playSz };
    {
        Texture2D icon = app.debug.playing ? assets.pause : assets.play;
        const bool playPressed = pressedOver(mp, playRect);
        Color tint     = !hasShot ? P.track        : (playPressed ? P.textActive  : P.text); // bar/triangle fallbacks
        Color tintIcon = !hasShot ? P.iconDisabled : (playPressed ? P.iconPressed : P.icon); // whitened PNG
        if (icon.id != 0) {
            drawIcon(icon, playRect, tintIcon);
        } else if (app.debug.playing) { // pause fallback: two bars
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

    // --- Input ---
    // Play/pause (latched) + Space shortcut.
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, playRect))
        app.debug.pressedPlay = true;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (app.debug.pressedPlay && CheckCollisionPointRec(mp, playRect) && hasShot) { uiClick(); toggleDebugPlay(app, cfg); }
        app.debug.pressedPlay = false;
    }
    if (IsKeyPressed(KEY_SPACE) && hasShot) { uiClick(); toggleDebugPlay(app, cfg); }

    // Round scrubber (the shared widget: track + knob, prev/next arrows, Left/Right keys), drawn after
    // the play input so the input order stays play -> slider -> arrows -> keys. Changing round re-seeds
    // (applyDebugRound) and stops playback.
    if (drawRoundScrubber(assets, lo, sliderCY, n, app.debug.round, app.debug.pressedArrow,
                          app.debug.sliderDragging, true, P))
        app.debug.needsApply = true;
}

} // namespace ui
