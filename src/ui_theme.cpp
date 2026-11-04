// Customization hub (the themes list, compact or card grid) + the Theme Editor page. See AGENTS.md
// §9 and src/theme.h.
//
// Both pages use the History/Settings touch model: wheel + click-drag scroll, a near-stationary
// release is a tap, presses on a picker square / hue bar capture the drag instead of scrolling. The
// editor is drawn in the IN-EDIT palette (app.editPal) — the page is itself the live sample of the UI
// colors — and its preview scene is a collapsing header: pinned at 3/4 of the live board size,
// shrinking to a mini board as the list scrolls so it stays visible while tuning.
//
// Icons: every hub/editor control prefers its PNG (Assets.importIcon/grid/list/edit/copy/reset)
// and falls back to a labeled text button while the art is absent (texture id == 0).
#include "ui_internal.h"
#include "game.h"
#include "renderer.h"
#include "export_log.h"           // exportTextDocument + the import request / desktop import dir
#include "settings.h"             // saveSettings: the view toggle is a persisted setting
#include "coordinate_transform.h" // viewToWindow/windowToView for the scaled preview boards
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#if defined(PLATFORM_ANDROID)
#include "raymob.h"               // soft keyboard: Show/HideSoftKeyboard, GetLastSoftKeyChar, ClearLastSoftKey
#endif

namespace ui {

namespace {

// Preview scene scale relative to the live board: at the top of the scroll (the requested 3/4 size)
// and fully collapsed (the mini board that stays visible while the pickers are in use).
constexpr double PREVIEW_SCALE_MAX = 0.75;
constexpr double PREVIEW_SCALE_MIN = 0.35;
constexpr double PREVIEW_TOP_U     = 1.6;  // score band above the board, in (scaled) view units
constexpr double PREVIEW_BOTTOM_U  = 0.4;
constexpr double PREVIEW_UNITS_H   = PREVIEW_TOP_U + PREVIEW_BOTTOM_U; // + gridDim.y

Rgb8 toRgb8(Color c) { return Rgb8{ c.r, c.g, c.b, 255 }; }

// DrawRectangleRoundedLinesEx draws its stroke OUTSIDE the rect it is given (both the rounded and the
// square path expand by lineThick), so the inset has to be the FULL thickness to keep the outline inside
// -- half of it still poked above the top row, where the scroll clip ends exactly at the card's top edge.
constexpr float CARD_OUTLINE = 3.0f;
Rectangle inset(Rectangle r, float d) { return { r.x + d, r.y + d, r.width - 2.0f * d, r.height - 2.0f * d }; }

// Icon-or-text control: the PNG tinted `tint` when loaded, else a labeled button.
void drawIconOrText(const Texture2D& tex, Rectangle r, Color tint, const char* label, bool pressed, const RlPalette& P) {
    if (tex.id != 0) drawIcon(tex, r, pressed ? P.iconPressed : tint);
    else drawRoundedButton(r, label, pressed ? P.btnPressed : P.btn, P.text, 0.35f, 0.42f);
}
// A rounded button with an icon beside its label (icon omitted while the PNG is absent).
void drawIconTextButton(Rectangle r, const Texture2D& icon, const char* label, Color bg, Color fg, Color iconTint) {
    DrawRectangleRounded(r, 0.5f, 10, bg);
    int fs = std::max(18, (int)std::lround(r.height * 0.5f));
    float sp = std::max(1.0f, (float)fs * 0.06f);
    Vector2 lsz = MeasureTextEx(GetFontDefault(), label, (float)fs, sp);
    int ic = icon.id != 0 ? (int)std::lround(r.height * 0.65f) : 0;
    int gap = icon.id != 0 ? std::max(8, fs / 2) : 0;
    int total = ic + gap + (int)lsz.x;
    int x = (int)r.x + ((int)r.width - total) / 2;
    int cy = (int)r.y + (int)r.height / 2;
    if (ic > 0) drawIcon(icon, Rectangle{ (float)x, (float)(cy - ic / 2), (float)ic, (float)ic }, iconTint);
    DrawTextEx(GetFontDefault(), label, { (float)(x + ic + gap), (float)(cy - (int)lsz.y / 2) }, (float)fs, sp, fg);
}
// Width such a control needs: square for an icon, wide enough for the label otherwise.
int ctlWidth(const Texture2D& tex, int iconSize, const char* label, double ppu) {
    if (tex.id != 0) return iconSize;
    int fs = std::max(18, (int)std::lround(iconSize * 0.42));
    float sp = std::max(1.0f, (float)fs * 0.06f);
    return (int)MeasureTextEx(GetFontDefault(), label, (float)fs, sp).x + std::max(16, (int)std::lround(ppu * 0.25));
}

// A color ramp as N-1 horizontal gradient segments — the GPU's linear interpolation equals
// rampColorAt up to rounding, so the bar shows exactly what blocks will get.
void drawRampBar(Rectangle r, const std::vector<Rgb8>& stops) {
    if (stops.empty())     return;   // parseTheme guarantees >= THEME_MIN_STOPS; nothing to draw otherwise
    if (stops.size() == 1) { DrawRectangleRec(r, rl(stops[0])); return; }
    const int N = (int)stops.size();
    for (int i = 0; i < N - 1; ++i) {
        int x0 = (int)std::lround(r.x + r.width * (float)i / (float)(N - 1));
        int x1 = (int)std::lround(r.x + r.width * (float)(i + 1) / (float)(N - 1));
        DrawRectangleGradientH(x0, (int)r.y, std::max(1, x1 - x0), (int)r.height, rl(stops[(size_t)i]), rl(stops[(size_t)i + 1]));
    }
}

// The frozen preview scene inside `band` (margins fill + board + score + FF icon), drawn through
// `ren` re-themed to `th`/`pal`. `ppuS` is the scene's pixels-per-unit; the board is centered.
void drawSceneBand(Renderer& ren, const Theme& th, const Palette& pal, Rectangle band, double ppuS,
                   const Config& cfg, const Assets& assets) {
    const RlPalette P = toRl(pal);
    DrawRectangleRec(band, P.bgMargin);
    const int cols = cfg.gridDim.x, rowsG = cfg.gridDim.y;
    const int boardW = (int)std::lround(cols * ppuS), boardH = (int)std::lround(rowsG * ppuS);
    const int tx = (int)std::lround(band.x + (band.width - boardW) * 0.5f);
    const int ty = (int)std::lround(band.y + PREVIEW_TOP_U * ppuS);
    DrawRectangle(tx, ty, boardW, boardH, P.bg);
    const int sw = GetScreenWidth(), sh = GetScreenHeight();
    const Vec2D<int> winDim(sw, sh);
    const double mL = tx, mT = ty, mR = sw - tx - boardW, mB = sh - ty - boardH;
    auto v2w = viewToWindow(winDim, cfg.gridDim, mL, mR, mT, mB);
    ren.setTheme(th, pal);
    ren.setTransforms(v2w, ppuS);
    ren.renderReplay();
    // score, centered in the band above the board (Renderer::drawScore's look, scene-relative)
    char st[16];
    std::snprintf(st, sizeof st, "%d", PREVIEW_SCENE_SCORE);
    int fs = std::max(10, (int)std::lround(cfg.blockWidth * ppuS));
    int tw = MeasureText(st, fs);
    int sx = tx + boardW / 2 - tw / 2;
    int sy = (int)band.y + (int)std::lround((PREVIEW_TOP_U * ppuS - fs) * 0.5);
    DrawText(st, sx + 2, sy + 2, fs, P.shadow);
    DrawText(st, sx, sy, fs, P.text);
    // the fast-forward / sprint button in the top buffer cell, like the live HUD
    const bool skipFF = cfg.sprintEnabled && cfg.skipFastForward;
    Rectangle ir = speedIconRect(v2w, ppuS, cfg.gridDim, cfg.blockWidth, cfg.leftHanded);
    if (ir.width > 6.0f) drawIcon(skipFF ? assets.sprint : assets.fast, ir, P.icon);
}

// The color a picker target edits: 0 ball, 1 background, 2 accent, -1 the selected ramp stop.
Rgb8& targetColor(App& app, int target) {
    switch (target) {
        case 0:  return app.editTheme.ball;
        case 1:  return app.editTheme.background;
        case 2:  return app.editTheme.accent;
        default: {
            std::vector<Rgb8>& b = app.editTheme.blocks;
            if (b.empty()) b.push_back(defaultTheme().blocks.front());   // unreachable: >= THEME_MIN_STOPS
            app.editSelectedStop = std::clamp(app.editSelectedStop, 0, (int)b.size() - 1);
            return b[(size_t)app.editSelectedStop];
        }
    }
}
void retint(App& app) { app.editPal = resolvePalette(app.editTheme); }
// Picker HSV state follows one target at a time; resync when the target changes so hue is stable
// through s == 0 / v == 0 while dragging (RGB alone would forget it).
void syncHsv(App& app, int target) {
    Vector3 hsv = ColorToHSV(rl(targetColor(app, target)));
    app.editHsvH = hsv.x; app.editHsvS = hsv.y; app.editHsvV = hsv.z;
    app.editHsvFor = target;
}
void applyHsv(App& app, int target) {
    targetColor(app, target) = toRgb8(ColorFromHSV(app.editHsvH, app.editHsvS, app.editHsvV));
    retint(app);
}
void selectStop(App& app, int i) {
    const int N = (int)app.editTheme.blocks.size();
    app.editSelectedStop = std::clamp(i, 0, std::max(0, N - 1));
    syncHsv(app, -1);   // the picker + hex now describe the newly selected stop
}

// ── text fields (theme name, hex) ───────────────────────────────────────────────────────────────
void focusField(App& app, App::EditField f, int target, const std::string& initial) {
    app.editFocus = f;
    app.editFocusTarget = target;
    app.editBuf = initial;
#if defined(PLATFORM_ANDROID)
    ShowSoftKeyboard();
#endif
}
void commitField(App& app) {
    if (app.editFocus == App::EditField::Name) {
        std::string n = sanitizeThemeName(app.editBuf);
        if (!n.empty()) app.editTheme.name = n;      // empty: keep the old name
    } else if (app.editFocus == App::EditField::Hex) {
        Rgb8 c;
        if (parseHex(app.editBuf, c) && app.editFocusTarget != -2) { // invalid hex: revert silently
            targetColor(app, app.editFocusTarget) = c;
            syncHsv(app, app.editFocusTarget);
            retint(app);
        }
    }
}
void blurField(App& app, bool commit) {
    if (app.editFocus == App::EditField::None) return;
    if (commit) commitField(app);
    app.editFocus = App::EditField::None;
    app.editFocusTarget = -2;
    app.editBuf.clear();
#if defined(PLATFORM_ANDROID)
    HideSoftKeyboard();
#endif
}
void pollTextInput(App& app) {
    if (app.editFocus == App::EditField::None) return;
    const bool   isHex  = (app.editFocus == App::EditField::Hex);
    const size_t maxLen = isHex ? 7u : (size_t)THEME_NAME_MAX;
    auto accept = [&](int c) -> bool {
        if (isHex) return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') || c == '#';
        return c >= 32 && c <= 126 && c != '"' && c != '\\';
    };
    auto push = [&](int c) { if (accept(c) && app.editBuf.size() < maxLen) app.editBuf += (char)c; };
    bool enter = false, escape = false, backspace = false;
#if defined(PLATFORM_ANDROID)
    // raylib's Android backend never fills GetCharPressed()'s queue; Raymob's soft keyboard reports
    // the last key instead (one JNI round-trip per call, so only polled while a field is focused).
    char c = GetLastSoftKeyChar();
    if (c != 0) {
        if (c == '\b') backspace = true;
        else if (c == '\n' || c == '\r') enter = true;
        else push((unsigned char)c);
        ClearLastSoftKey();
    }
#else
    for (int c = GetCharPressed(); c != 0; c = GetCharPressed()) push(c);
#endif
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) backspace = true;
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) enter = true;
    if (IsKeyPressed(KEY_ESCAPE)) escape = true; // main.cpp disables raylib's ESC-quits default
    if (backspace && !app.editBuf.empty()) app.editBuf.pop_back();
    if (enter)       { blurField(app, true); uiClick(); }
    else if (escape) { blurField(app, false); }
}
void drawTextField(Rectangle r, const char* text, bool focused, int fs, const RlPalette& P) {
    DrawRectangleRec(r, P.btn);
    DrawRectangleLinesEx(r, 2.0f, focused ? P.accent : P.rule);
    float sp = std::max(1.0f, (float)fs * 0.06f);
    Vector2 tsz = MeasureTextEx(GetFontDefault(), text, (float)fs, sp);
    int pad = std::max(6, fs / 3);
    int tx = (int)r.x + pad;
    // The line box comes from the FONT SIZE, never from tsz.y: raylib returns {0,0} for an empty
    // string, which used to drop the caret half a line and clip it against the bottom edge.
    int ty = (int)r.y + ((int)r.height - fs) / 2;
    DrawTextEx(GetFontDefault(), text, { (float)tx, (float)ty }, (float)fs, sp, P.text);
    if (focused && std::fmod(GetTime(), 1.0) < 0.5)
        DrawRectangle(tx + (int)tsz.x + 2, ty, 2, fs, P.text);
}

// ── the solid-color picker panel (SV square + hue bar + hex field + swatch) ────────────────────
struct PickerRects { Rectangle panel, sv, hue, hex, swatch; };
// The picker is a centered group -- SV square + hue bar, hex field + swatch below -- and `panel` is the
// backdrop hugging that group (not the row width).
PickerRects pickerRects(float ry, int rh, int listX, int listW, int innerPad, double ppu, int hPlain) {
    int padP = std::max(10, (int)std::lround(ppu * 0.2));
    int hexH = std::max(30, (int)std::lround(hPlain * 0.7));
    int gap  = std::max(10, (int)std::lround(ppu * 0.18));
    int hueW = std::max(22, (int)std::lround(ppu * 0.3));
    int availW = listW - 2 * innerPad - 2 * padP;
    int sq = std::max(80, std::min(rh - 2 * padP - hexH - gap, availW - hueW - gap));
    int groupW = sq + gap + hueW;
    float x0 = (float)(listX + (listW - groupW) / 2);
    float y0 = ry + (float)padP;
    PickerRects r;
    r.sv     = Rectangle{ x0, y0, (float)sq, (float)sq };
    r.hue    = Rectangle{ x0 + (float)sq + (float)gap, y0, (float)hueW, (float)sq };
    int hexW = std::min(groupW - hexH - gap, std::max(140, (int)std::lround(ppu * 1.9)));
    float hx = x0 + (float)(groupW - (hexW + gap + hexH)) * 0.5f;                // centered under the group
    r.hex    = Rectangle{ hx, y0 + (float)sq + (float)gap, (float)hexW, (float)hexH };
    r.swatch = Rectangle{ r.hex.x + r.hex.width + (float)gap, r.hex.y, (float)hexH, (float)hexH };
    r.panel  = Rectangle{ x0 - (float)padP, ry + 2.0f, (float)(groupW + 2 * padP), (float)(padP + sq + gap + hexH + padP) };
    return r;
}
// Two one-axis gradient layers give an EXACT HSV square: white->hue across (s), then transparent->
// black down (v). Each layer varies along a single axis, so per-triangle GPU interpolation is exact
// (a single 4-color quad would not be: its bilinear cross term can't be reproduced by triangles).
void drawPicker(App& app, int target, const PickerRects& r, bool hexFocused, int fs, const RlPalette& P) {
    float h, s, v;
    if (app.editHsvFor == target) { h = app.editHsvH; s = app.editHsvS; v = app.editHsvV; }
    else { Vector3 hsv = ColorToHSV(rl(targetColor(app, target))); h = hsv.x; s = hsv.y; v = hsv.z; }
    const Color hue = ColorFromHSV(h, 1.0f, 1.0f);
    DrawRectangleGradientEx(r.sv, WHITE, WHITE, hue, hue);
    DrawRectangleGradientEx(r.sv, Color{ 0, 0, 0, 0 }, Color{ 0, 0, 0, 255 }, Color{ 0, 0, 0, 255 }, Color{ 0, 0, 0, 0 });
    DrawRectangleLinesEx(r.sv, 1.0f, P.rule);
    // hue bar: six vertical segments R->Y->G->C->B->M->R. The picker's spectrum, its white/black
    // SV layers and its black/white cursor rings are fixed by definition -- the one deliberate
    // exception to "every color is a palette role".
    static const Color HUES[7] = { { 255,0,0,255 }, { 255,255,0,255 }, { 0,255,0,255 }, { 0,255,255,255 },
                                   { 0,0,255,255 }, { 255,0,255,255 }, { 255,0,0,255 } };
    for (int i = 0; i < 6; ++i) {
        int y0 = (int)std::lround(r.hue.y + r.hue.height * i / 6.0f);
        int y1 = (int)std::lround(r.hue.y + r.hue.height * (i + 1) / 6.0f);
        DrawRectangleGradientV((int)r.hue.x, y0, (int)r.hue.width, std::max(1, y1 - y0), HUES[i], HUES[i + 1]);
    }
    DrawRectangleLinesEx(r.hue, 1.0f, P.rule);
    // cursors
    float cx = r.sv.x + s * r.sv.width, cy = r.sv.y + (1.0f - v) * r.sv.height;
    DrawCircleLines((int)cx, (int)cy, 7.0f, BLACK);
    DrawCircleLines((int)cx, (int)cy, 6.0f, WHITE);
    float hy = r.hue.y + (h / 360.0f) * r.hue.height;
    DrawRectangleLinesEx(Rectangle{ r.hue.x - 3.0f, hy - 3.0f, r.hue.width + 6.0f, 6.0f }, 2.0f, WHITE);
    DrawRectangleLinesEx(Rectangle{ r.hue.x - 4.0f, hy - 4.0f, r.hue.width + 8.0f, 8.0f }, 1.0f, BLACK);
    // hex field + live swatch
    const Rgb8 cur = targetColor(app, target);
    drawTextField(r.hex, hexFocused ? app.editBuf.c_str() : toHex(cur).c_str(), hexFocused, fs, P);
    DrawRectangleRec(r.swatch, rl(cur));
    DrawRectangleLinesEx(r.swatch, 2.0f, P.rule);
}

// ── ramp editor row geometry: [Reset] [+] [-] [<] [>] on top, the bar + stop markers below ──────
struct RampRects { Rectangle bar, zone, reset, plus, minus, left, right; float markerY, markerR; int top, bs; };
RampRects rampRects(float ry, int listX, int listW, int innerPad, double ppu, int hPlain, int resetW) {
    RampRects r{};
    int padR = std::max(6, (int)std::lround(ppu * 0.1));
    r.bs     = std::max(24, (int)std::lround(hPlain * 0.55));
    int gap  = std::max(8, (int)std::lround(ppu * 0.12));
    int barH = std::max(16, (int)std::lround(ppu * 0.3));
    r.markerR = std::max(6.0f, (float)(ppu * 0.11));
    r.top = (int)ry + padR;
    float right = (float)(listX + listW - innerPad);
    float top = (float)r.top;
    r.right = Rectangle{ right - (float)r.bs, top, (float)r.bs, (float)r.bs };
    r.left  = Rectangle{ r.right.x - (float)gap - (float)r.bs, top, (float)r.bs, (float)r.bs };
    r.minus = Rectangle{ r.left.x - (float)gap - (float)r.bs, top, (float)r.bs, (float)r.bs };
    r.plus  = Rectangle{ r.minus.x - (float)gap - (float)r.bs, top, (float)r.bs, (float)r.bs };
    r.reset = Rectangle{ r.plus.x - (float)gap * 2.0f - (float)resetW, top, (float)resetW, (float)r.bs };
    r.bar   = Rectangle{ (float)(listX + innerPad), top + (float)r.bs + (float)gap, (float)(listW - 2 * innerPad), (float)barH };
    r.markerY = r.bar.y + r.bar.height + r.markerR + 6.0f;
    r.zone  = Rectangle{ r.bar.x - r.markerR, r.bar.y, r.bar.width + 2.0f * r.markerR, (r.markerY + r.markerR + 4.0f) - r.bar.y };
    return r;
}
int rampRowHeight(double ppu, int hPlain) {
    int padR = std::max(6, (int)std::lround(ppu * 0.1));
    int bs   = std::max(24, (int)std::lround(hPlain * 0.55));
    int gap  = std::max(8, (int)std::lround(ppu * 0.12));
    int barH = std::max(16, (int)std::lround(ppu * 0.3));
    int mr   = (int)std::ceil(std::max(6.0, ppu * 0.11));
    return padR * 2 + bs + gap + barH + 2 * mr + 14;
}
float stopMarkerX(const Rectangle& bar, int i, int N) {
    return N <= 1 ? bar.x + bar.width * 0.5f : bar.x + bar.width * (float)i / (float)(N - 1);
}

// Editor rows (rebuilt every frame like the Settings page, so the accordion picker just falls in
// and out of the build).
enum class TKind { Header, Name, Color, Picker, Chip, Ramp, Export };
struct TRow { TKind kind; int target; const char* label; };

// Hub card-grid geometry (grid view).
// `p` is the horizontal inset (it also sets the gap to the scene, see §11); `pv` is the vertical one,
// deliberately tighter -- the same value top and bottom looked airy on a card.
struct CardGeom { int cols, gap, cardW, cardH, p, pv, nameH, sceneH, stripH, actBtn, swSz, handle; double ppuS; };
CardGeom cardGeom(int listW, double ppu, int rowFS, const Config& cfg) {
    CardGeom g{};
    g.gap = std::max(10, (int)std::lround(ppu * 0.14));
    int minCardW = std::max(230, (int)std::lround(ppu * 2.9)); // ~2 columns on a phone, more when wider
    g.cols = std::max(2, (listW + g.gap) / (minCardW + g.gap));
    g.cardW = (listW - (g.cols - 1) * g.gap) / g.cols;
    // Card inner padding. Every pixel size here is a fraction of ppu, i.e. a fixed fraction of SCREEN
    // WIDTH -- so it is ~3x smaller PHYSICALLY on a phone than in a desktop window of the same layout.
    // At the old 0.10 (1.4% of width) this was 2.6 mm on desktop but 0.95 mm on a 6" phone, and since it
    // separates two near-identical grays (panel vs the scene's bgMargin) it read as no padding at all.
    // 0.18 matches the page's `innerPad` and survives the trip to a handset.
    g.p = std::max(10, (int)std::lround(ppu * 0.18));
    g.actBtn = std::max(30, (int)std::lround(ppu * 0.46)); // touch targets win over the swatch strip
    g.swSz   = std::max(12, (int)std::lround(ppu * 0.2));
    g.pv = std::max(6, (int)std::lround(g.p * 0.55));          // vertical inset: tighter than horizontal
    g.handle = std::max(14, (int)std::lround(g.actBtn * 0.53)); // the drag grip, sized with the actions
    g.nameH  = std::max(rowFS, g.handle) + g.pv;               // the name strip grows to fit the grip
    g.ppuS = (double)(g.cardW - 2 * g.p) / ((double)cfg.gridDim.x + 0.6); // 0.3-unit side margins
    g.sceneH = (int)std::lround((PREVIEW_UNITS_H + cfg.gridDim.y) * g.ppuS);
    g.stripH = std::max(g.actBtn, g.swSz) + g.pv;
    g.cardH = g.pv + g.nameH + g.sceneH + g.pv + g.stripH + g.pv;
    return g;
}

} // namespace

// ═══════════════════════════════════════════════════════════════════════════════════════════════
// Customization hub
// ═══════════════════════════════════════════════════════════════════════════════════════════════
void drawCustomization(App& app, Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::Customization) return;
    const RlPalette P = toRl(app.pal);

    if (app.themesNeedsReload) {
        app.themes = loadThemes(cfg.themesDir);
        applyThemeOrder(app.themes, loadThemeOrder(cfg.themeOrderPath)); // the player's order, robust to gaps
        app.themesNeedsReload = false;
        app.themesDragIdx = -1;
    }
    ensureHubPreview(app, cfg);

    // The toggle flips cfg mid-frame, but this frame's geometry was already captured for the OLD
    // view -- so the scroll reset belongs here, on the first frame that actually lays the new view
    // out. Resetting at the tap showed one frame of "old view, scrolled back to the top".
    if (app.themesLaidOutGrid != cfg.themesGridView) {
        app.themesLaidOutGrid = cfg.themesGridView;
        app.themesScroll = Scroll{};
    }

#if defined(PLATFORM_ANDROID)
    // The system file picker hands its file over by dropping it at cfg.importDropPath
    // (NativeLoader.importDocument writes "<path>.part" and renames, so the name appearing means the
    // file is complete). Polled whenever the hub is open rather than gated on a "picker is open"
    // flag: a canceled pick simply leaves nothing behind, and a slow one is still collected.
    {
        std::error_code ec;
        if (std::filesystem::exists(cfg.importDropPath, ec)) {
            std::string msg;
            importThemeFile(cfg.importDropPath, cfg.themesDir, msg);
            std::remove(cfg.importDropPath.c_str());
            app.themesToastMsg = msg;
            app.themesToastUntil = GetTime() + 3.0;
            app.themesNeedsReload = true;
        }
    }
#endif

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    innerPad = std::max(8, (int)std::lround(ppu * 0.18));
    Vector2 mp = GetMousePosition();
    const bool modalUp = app.confirmDeleteTheme;
    const Rectangle backRect = headerBackRect(lo);
    const int bb = (int)backRect.height;

    // Header right: [import]. The grid/list switch is a segmented toggle on the THEMES row below.
    int impW = ctlWidth(assets.importIcon, bb, "Import", ppu);
    Rectangle impRect{ (float)(sw - pad - impW), backRect.y, (float)impW, (float)bb };

    if (!modalUp) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mp, backRect))     app.pressedThemesBack = true;
            else if (CheckCollisionPointRec(mp, impRect)) app.pressedThemesImport = true;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.pressedThemesBack && CheckCollisionPointRec(mp, backRect)) {
                uiClick();
                app.themesScroll.dragging = false;
                app.themesDragIdx = -1;
                app.hubPreviewGame.reset();
                app.hubPreviewRenderer.reset();
                app.hubPreviewReseed = true;
                app.pressedThemesBack = false;
                app.screen = Screen::MainMenu;
                return;
            }
            if (app.pressedThemesImport && CheckCollisionPointRec(mp, impRect)) {
                uiClick();
                std::string msg;
#if defined(PLATFORM_ANDROID)
                requestImportDocument(cfg.importDropPath, msg);   // the poll above collects the result
#else
                importThemesFromDir(THEME_IMPORT_DIR_DESKTOP, cfg.themesDir, msg);
                app.themesNeedsReload = true;
#endif
                app.themesToastMsg = msg;
                app.themesToastUntil = GetTime() + 3.5;
            }
            app.pressedThemesBack = false;
            app.pressedThemesImport = false;
        }
    }

    // --- Geometry: a section header, then either compact rows or a card grid; "New theme" pinned below ---
    int listX = pad;
    int listW = sw - 2 * pad;
    int listTop = (int)(backRect.y + backRect.height) + std::max(pad, (int)std::lround(ppu * 0.3));
    int hHeader = std::max(30, (int)std::lround(ppu * 0.55));
    int topPad  = std::max(10, (int)std::lround(ppu * 0.18)); // breathing room under the section divider
    int hPlain  = std::max(40, (int)std::lround(ppu * 0.8));
    int hRow    = std::max(56, (int)std::lround(ppu * 1.15));
    int rowFS   = std::max(14, std::min((int)std::lround(ppu * 0.30), 40));
    float rowSp = std::max(1.0f, (float)rowFS * 0.06f);
    int bottomMargin = std::max(pad, (int)std::lround(ppu * 0.5));
    int btnW = std::min(std::max(240, (int)std::lround(ppu * 4.0)), sw - 80);
    Rectangle newBtn{ (float)((sw - btnW) / 2), (float)(sh - bottomMargin - hPlain), (float)btnW, (float)hPlain };
    int listBottom = (int)newBtn.y - pad;
    // The THEMES row (label + divider + view toggle) is PINNED at listTop so the toggle is always
    // reachable; only the slots below it scroll.
    int slotsTop = listTop + hHeader + topPad;
    int slotsH   = std::max(0, listBottom - slotsTop);
    Rectangle listRect{ (float)listX, (float)slotsTop, (float)listW, (float)slotsH };
    const int n = (int)app.themes.size();
    const bool gridView = cfg.themesGridView;
    const CardGeom cg = cardGeom(listW, ppu, rowFS, cfg);
    const int cardRows = (n + cg.cols - 1) / cg.cols;
    float contentH = (gridView ? (float)cardRows * (float)(cg.cardH + cg.gap) - (float)cg.gap
                               : (float)n * (float)hRow) + (float)topPad;
    float maxScroll = std::max(0.0f, contentH - (float)slotsH);

    // The segmented grid/list toggle, right-aligned on the THEMES row and vertically aligned with its
    // label: both icons always visible on a dimmed-accent track, the active half filled with the accent.
    const int hfsHdr = std::max(13, (int)std::lround(rowFS * 0.8));
    const int segH   = std::clamp((int)std::lround(ppu * 0.36), 22, std::max(22, hHeader - 8));
    const int segW   = (int)std::lround(segH * 2.3);
    const int segY   = std::min(listTop + hHeader - hfsHdr - 6 + hfsHdr / 2 - segH / 2,
                                listTop + hHeader - 4 - segH);
    Rectangle viewToggle{ (float)(listX + listW - segW), (float)segY, (float)segW, (float)segH };

    // Slot k (position in the displayed order) -> its rectangle, in either view.
    auto slotRect = [&](int k) -> Rectangle {
        float base = (float)slotsTop - app.themesScroll.offset;
        if (gridView) {
            int col = k % cg.cols, row = k / cg.cols;
            return Rectangle{ (float)(listX + col * (cg.cardW + cg.gap)), base + (float)(row * (cg.cardH + cg.gap)), (float)cg.cardW, (float)cg.cardH };
        }
        return Rectangle{ (float)listX, base + (float)k * (float)hRow, (float)listW, (float)hRow };
    };
    // The slot a pointer position is closest to (for dropping a dragged entry).
    auto slotNear = [&](Vector2 m) -> int {
        if (n == 0) return 0;
        float base = (float)slotsTop - app.themesScroll.offset;
        if (gridView) {
            int col = std::clamp((int)std::floor((m.x - (float)listX + (float)cg.gap * 0.5f) / (float)(cg.cardW + cg.gap)), 0, cg.cols - 1);
            int row = std::max(0, (int)std::floor((m.y - base + (float)cg.cardH * 0.5f) / (float)(cg.cardH + cg.gap)));
            return std::clamp(row * cg.cols + col, 0, n - 1);
        }
        return std::clamp((int)std::floor((m.y - base + (float)hRow * 0.5f) / (float)hRow), 0, n - 1);
    };
    // Per-entry controls inside a slot. Fixed action slots from the right -- [copy] [edit] [delete] -- so
    // every entry lines up; the built-in Default simply leaves edit/delete empty. Export lives in the
    // editor. The hamburger is the reorder handle.
    struct Ctls { Rectangle handle, copy, edit, del, strip; bool hasEdit, hasDel; int nameX, nameY, nameFS; };
    auto ctlsFor = [&](Rectangle r, bool builtin) -> Ctls {
        Ctls k{};
        k.hasEdit = k.hasDel = !builtin;
        if (gridView) {
            // ONLY the grip icon drags the card. (It used to be the whole top strip, which stole
            // every scroll that happened to start there.)
            k.handle = Rectangle{ r.x + r.width - (float)cg.p - (float)cg.handle,
                                  r.y + (float)cg.pv + (float)(cg.nameH - cg.handle) * 0.5f,
                                  (float)cg.handle, (float)cg.handle };
            k.nameFS = rowFS;   // same size as the list view; long names are truncated when drawn
            k.nameX = (int)r.x + cg.p;
            k.nameY = (int)r.y + cg.pv + (cg.nameH - k.nameFS) / 2;
            float stripY = r.y + (float)cg.pv + (float)cg.nameH + (float)cg.sceneH + (float)cg.pv;
            float cy = stripY + ((float)cg.stripH - (float)cg.pv - (float)cg.actBtn) * 0.5f;
            int cgap = std::max(8, (int)std::lround(ppu * 0.1));
            float x = r.x + r.width - (float)cg.p;
            auto place = [&](Rectangle& out) {
                out = Rectangle{ x - (float)cg.actBtn, cy, (float)cg.actBtn, (float)cg.actBtn };
                x = out.x - (float)cgap;
            };
            place(k.del); place(k.edit); place(k.copy);
            k.strip = Rectangle{ r.x + (float)cg.p, stripY, x - (r.x + (float)cg.p), (float)cg.stripH - (float)cg.pv };
        } else {
            int actBtn = std::max(20, (int)std::lround(hRow * 0.42));
            int actGap = std::max(12, (int)std::lround(ppu * 0.16));
            float cy = r.y + ((float)hRow - (float)actBtn) * 0.5f;
            int hb = std::max(14, (int)std::lround(actBtn * 0.6f));   // the list handle is a small glyph
            k.handle = Rectangle{ r.x + (float)innerPad, r.y + ((float)hRow - (float)hb) * 0.5f, (float)hb, (float)hb };
            float x = r.x + r.width - (float)innerPad;
            auto place = [&](Rectangle& out) {
                out = Rectangle{ x - (float)actBtn, cy, (float)actBtn, (float)actBtn };
                x = out.x - (float)actGap;
            };
            place(k.del); place(k.edit); place(k.copy);
            k.nameFS = rowFS;
            k.nameX = (int)(k.handle.x + k.handle.width) + innerPad + (int)std::lround(rowFS * 0.6) + innerPad; // after the active dot
            k.nameY = (int)r.y + (int)std::lround(hRow * 0.14);
            k.strip = Rectangle{ (float)k.nameX, r.y + (float)std::lround(hRow * 0.52), x - (float)innerPad - (float)k.nameX, (float)hRow * 0.34f };
        }
        return k;
    };

    // Shared action dispatch for a tapped theme entry.
    auto actOn = [&](int idx, const Ctls& k) {
        const ThemeEntry& e = app.themes[(size_t)idx];
        uiClick();
        if (k.hasDel && CheckCollisionPointRec(mp, k.del)) {
            app.pendingDeleteThemeId   = e.id;
            app.pendingDeleteThemeName = e.theme.name;
            app.confirmDeleteTheme = true;
            app.confirmDeleteThemeConsumeClick = true;
        } else if (k.hasEdit && CheckCollisionPointRec(mp, k.edit)) {
            openThemeEditor(app, cfg, e.theme, e.id, false);
        } else if (CheckCollisionPointRec(mp, k.copy)) {
            Theme t = e.theme;
            t.name = sanitizeThemeName(e.theme.name + " copy");
            openThemeEditor(app, cfg, t, "", true);
        } else {
            setActiveTheme(app, cfg, e.id);    // applies instantly, live game included
        }
    };

    // --- Input ---
    if (!modalUp) {
        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) scrollWheel(app.themesScroll, wheel * (float)hRow * 2.0f, maxScroll);

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mp, viewToggle)) {
                app.pressedThemesView = true;
            } else if (CheckCollisionPointRec(mp, newBtn)) {
                app.pressedThemesNew = true;
            } else if (CheckCollisionPointRec(mp, listRect)) {
                // A press on an entry's hamburger handle starts a reorder drag; anywhere else scrolls.
                int grabbed = -1;
                for (int i = 0; i < n; ++i) {
                    Rectangle r = slotRect(i);
                    if (CheckCollisionPointRec(mp, ctlsFor(r, app.themes[(size_t)i].builtin).handle)) {
                        grabbed = i;
                        app.themesDragGrabX = mp.x - r.x;
                        app.themesDragGrabY = mp.y - r.y;
                        break;
                    }
                }
                if (grabbed >= 0) {
                    app.themesDragIdx = grabbed;
                    app.themesDropIdx = grabbed;
                } else {
                    scrollPress(app.themesScroll, mp.y);
                }
            }
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && app.pressedThemesView) {
            if (CheckCollisionPointRec(mp, viewToggle)) {   // tapping either half flips the view
                uiClick();
                cfg.themesGridView = !cfg.themesGridView;   // the scroll resets next frame, when the
                saveSettings(cfg);                          // new view is first laid out
            }
            app.pressedThemesView = false;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && app.pressedThemesNew) {
            if (CheckCollisionPointRec(mp, newBtn)) {
                uiClick();
                Theme t = defaultTheme();                  // a blank slate, always
                t.name = nextNewThemeName(app.themes);
                openThemeEditor(app, cfg, t, "", true);
            }
            app.pressedThemesNew = false;
        }
        // Reorder drag in progress
        if (app.themesDragIdx >= 0 && app.themesDragIdx < n) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                app.themesDropIdx = slotNear(mp);
                const float edge = std::max(24.0f, (float)ppu * 0.5f);            // auto-scroll near the list edges
                const float speed = (float)ppu * 6.0f * GetFrameTime();
                if (mp.y < (float)slotsTop + edge)        app.themesScroll.offset -= speed;
                else if (mp.y > (float)listBottom - edge) app.themesScroll.offset += speed;
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                int from = app.themesDragIdx, to = std::clamp(app.themesDropIdx, 0, n - 1);
                if (from != to) {
                    ThemeEntry moved = app.themes[(size_t)from];
                    app.themes.erase(app.themes.begin() + from);
                    app.themes.insert(app.themes.begin() + to, moved);
                    saveThemeOrder(cfg.themeOrderPath, app.themes);
                    uiClick();
                }
                app.themesDragIdx = -1;
                app.themesDropIdx = -1;
            }
        } else {
            app.themesDragIdx = -1;
        }
        if (app.themesScroll.dragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                scrollDrag(app.themesScroll, mp.y, maxScroll, (float)slotsH);
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (scrollWasTap(app.themesScroll, mp.y) && CheckCollisionPointRec(mp, listRect)) {
                    for (int i = 0; i < n; ++i) {
                        Rectangle r = slotRect(i);
                        if (CheckCollisionPointRec(mp, r)) { actOn(i, ctlsFor(r, app.themes[(size_t)i].builtin)); break; }
                    }
                }
                scrollRelease(app.themesScroll);
            }
        }
    }
    // A reorder drag scrolls by its own auto-scroll, so it must not glide or spring under the card.
    if (app.themesDragIdx >= 0) app.themesScroll.offset = std::clamp(app.themesScroll.offset, 0.0f, maxScroll);
    else                        scrollUpdate(app.themesScroll, maxScroll, (float)slotsH);
    if (app.screen != Screen::Customization) return; // opened the editor this frame: it draws next

    // The pinned THEMES row + its view toggle (drawn after the clip over-draw, at the tail).
    auto drawSectionHeader = [&]() {
        drawShadowText("THEMES", listX + innerPad, listTop + hHeader - hfsHdr - 6, (float)hfsHdr,
                       std::max(1.0f, (float)hfsHdr * 0.1f), P.textSecondary, P.shadow, 1, 1);
        DrawRectangle(listX, listTop + hHeader - 2, listW, 2, P.rule);
        if (assets.grid.id == 0 || assets.list.id == 0) {   // no art yet: a plain labeled switch
            drawRoundedButton(viewToggle, cfg.themesGridView ? "List" : "Grid",
                              pressedOver(mp, viewToggle) ? P.btnPressed : P.btn, P.text, 0.5f, 0.45f);
            return;
        }
        DrawRectangleRounded(viewToggle, 1.0f, 10, P.toggleOn);        // track: the dimmed accent
        const float hw = viewToggle.width * 0.5f;
        DrawRectangleRounded(Rectangle{ cfg.themesGridView ? viewToggle.x : viewToggle.x + hw,
                                        viewToggle.y, hw, viewToggle.height }, 1.0f, 10, P.accent);
        const float ic = viewToggle.height * 0.78f;   // fill the half; the pill itself stays this size
        const float iy = viewToggle.y + (viewToggle.height - ic) * 0.5f;
        Color on = P.accentInk, off = P.accentInk; off.a = 115;        // the ink that reads on the accent
        drawIcon(assets.grid, Rectangle{ viewToggle.x + (hw - ic) * 0.5f, iy, ic, ic },
                 cfg.themesGridView ? on : off);
        drawIcon(assets.list, Rectangle{ viewToggle.x + hw + (hw - ic) * 0.5f, iy, ic, ic },
                 cfg.themesGridView ? off : on);
    };

    auto drawSwatchStrip = [&](const ThemeEntry& e, int sx, int sy, int sz, int maxW) {
        // Keep a third of the strip for the ramp bar: the swatches shrink first when space is tight.
        sz = std::clamp((maxW - std::max(24, maxW / 3)) / 3 - 6, 10, sz);
        const Rgb8 sw3[3] = { e.theme.background, e.theme.accent, e.theme.ball };
        for (const Rgb8& c : sw3) {
            DrawRectangle(sx, sy, sz, sz, rl(c));
            DrawRectangleLinesEx(Rectangle{ (float)sx, (float)sy, (float)sz, (float)sz }, 1.0f, P.rule);
            sx += sz + 6;
        }
        int rampW = std::min((int)std::lround(ppu * 1.8), maxW - (3 * (sz + 6)));
        if (rampW > 12) {
            Rectangle bar{ (float)sx, (float)sy, (float)rampW, (float)sz };
            drawRampBar(bar, e.theme.blocks);
            DrawRectangleLinesEx(bar, 1.0f, P.rule);
        }
    };
    // One entry drawn into slot rectangle `r` (either view). `ghost` = the floating dragged copy.
    auto drawEntry = [&](const ThemeEntry& e, Rectangle r, bool ghost) {
        const bool active = (e.id == cfg.themeId);
        const Ctls k = ctlsFor(r, e.builtin);
        const bool pressable = !modalUp && !ghost && app.themesDragIdx < 0;
        if (gridView) {
            Color panel = P.panel; if (ghost) panel.a = 235;
            DrawRectangleRounded(r, 0.08f, 8, panel);
            if (active) DrawRectangleRoundedLinesEx(inset(r, CARD_OUTLINE), 0.08f, 8, CARD_OUTLINE, P.accent);
            float nameSp = std::max(1.0f, (float)k.nameFS * 0.06f);
            const float nameW = (r.x + r.width - (float)cg.p - (float)cg.handle) - (float)k.nameX - (float)cg.p;
            drawShadowText(fitText(e.theme.name.c_str(), k.nameFS, nameSp, nameW).c_str(),
                           k.nameX, k.nameY, (float)k.nameFS, nameSp, P.text, P.shadow, 1, 1);
            drawIcon(assets.hamburger, k.handle, ghost ? P.iconPressed : P.iconMuted);
            Rectangle band{ r.x + (float)cg.p, r.y + (float)cg.pv + (float)cg.nameH, r.width - 2.0f * (float)cg.p, (float)cg.sceneH };
            if (app.hubPreviewRenderer) drawSceneBand(*app.hubPreviewRenderer, e.theme, e.pal, band, cg.ppuS, cfg, assets);
            drawSwatchStrip(e, (int)k.strip.x, (int)(k.strip.y + (k.strip.height - cg.swSz) * 0.5f), cg.swSz, (int)k.strip.width);
        } else {
            if (ghost) { Color panel = P.panel; panel.a = 235; DrawRectangleRec(r, panel); }
            drawIcon(assets.hamburger, k.handle, ghost ? P.iconPressed : P.iconMuted);
            const float markerR = std::max(6.0f, (float)rowFS * 0.28f);
            int cx = (int)(k.handle.x + k.handle.width) + innerPad + (int)markerR, cy = (int)r.y + hRow / 2;
            if (active) DrawCircle(cx, cy, markerR, P.accent);
            else        DrawCircleLines(cx, cy, markerR, P.rule);
            drawShadowText(e.theme.name.c_str(), k.nameX, k.nameY, (float)rowFS, rowSp, P.text, P.shadow, 1, 1);
            int swSz = std::max(14, (int)std::lround(hRow * 0.26));
            drawSwatchStrip(e, (int)k.strip.x, (int)k.strip.y, swSz, (int)k.strip.width);
        }
        drawIconOrText(assets.copy, k.copy, P.icon, "Copy", pressable && pressedOver(mp, k.copy), P);
        if (k.hasEdit) drawIconOrText(assets.edit, k.edit, P.icon, "Edit", pressable && pressedOver(mp, k.edit), P);
        if (k.hasDel)  drawIcon(assets.del, k.del, P.iconSecondary);
    };

    // Displayed order: the dragged entry is lifted out and shown at its drop slot.
    std::vector<int> order((size_t)n);
    for (int i = 0; i < n; ++i) order[(size_t)i] = i;
    const bool reordering = (app.themesDragIdx >= 0 && app.themesDragIdx < n);
    if (reordering) {
        order.erase(order.begin() + app.themesDragIdx);
        order.insert(order.begin() + std::clamp(app.themesDropIdx, 0, n - 1), app.themesDragIdx);
    }
    for (int k = 0; k < n; ++k) {
        Rectangle r = slotRect(k);
        if (r.y + r.height < (float)slotsTop || r.y > (float)listBottom) continue;
        const int idx = order[(size_t)k];
        if (reordering && idx == app.themesDragIdx) {
            DrawRectangleRoundedLinesEx(inset(r, 2.0f), gridView ? 0.08f : 0.0f, 8, 2.0f, P.rule); // the landing slot
            continue;
        }
        if (!gridView && k % 2 == 1) DrawRectangle(listX, (int)r.y, listW, hRow, P.stripe);
        drawEntry(app.themes[(size_t)idx], r, false);
    }
    if (app.hubPreviewRenderer) app.hubPreviewRenderer->setTheme(app.theme, app.pal); // never leave it pointing into the list

    // Clip by over-drawing (Android-safe, see drawHistory), then the pinned THEMES row, the floating
    // entry, the pinned button and the header chrome.
    DrawRectangle(0, listBottom, sw, sh - listBottom, P.bg);
    DrawRectangle(0, 0, sw, slotsTop, P.bg);
    drawSectionHeader();
    if (reordering) {
        Rectangle r = slotRect(0);
        r.x = mp.x - app.themesDragGrabX;
        r.y = mp.y - app.themesDragGrabY;
        drawEntry(app.themes[(size_t)app.themesDragIdx], r, true);
        if (app.hubPreviewRenderer) app.hubPreviewRenderer->setTheme(app.theme, app.pal);
    }
    {
        bool np = !modalUp && pressedOver(mp, newBtn);
        drawIconTextButton(newBtn, assets.edit, "New Theme", np ? P.btnPressed : P.btn, P.text, P.icon);
    }
    drawHeaderChromeFit(assets, lo, "Customization", P, sw - (int)impRect.x);
    drawIconOrText(assets.importIcon, impRect, P.icon, "Import", !modalUp && pressedOver(mp, impRect), P);
    drawToast(app.themesToastMsg, app.themesToastUntil, lo, listBottom, P);

    if (app.confirmDeleteTheme) {
        ModalResult res = drawConfirmModal(lo, { "Delete theme \"" + app.pendingDeleteThemeName + "\"?", "This cannot be undone." },
                                           "Cancel", "Delete", app.pressedConfirmButton, app.confirmDeleteThemeConsumeClick, P);
        if (res == ModalResult::Confirm) {
            deleteTheme(cfg.themesDir, app.pendingDeleteThemeId);
            if (app.pendingDeleteThemeId == cfg.themeId) setActiveTheme(app, cfg, DEFAULT_THEME_ID);
            app.themesNeedsReload = true;
            app.confirmDeleteTheme = false;
        } else if (res == ModalResult::Cancel) {
            app.confirmDeleteTheme = false;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════════════════════
// Theme Editor
// ═══════════════════════════════════════════════════════════════════════════════════════════════
void drawThemeEditor(App& app, Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::ThemeEditor) return;
    const RlPalette P = toRl(app.editPal);   // the page IS the sample: everything here uses the in-edit palette
    ClearBackground(P.bg);                   // (main.cpp cleared with the ACTIVE palette; repaint)

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    innerPad = std::max(8, (int)std::lround(ppu * 0.18));
    Vector2 mp = GetMousePosition();
    const bool modalUp = app.confirmDiscardEdit;
    const Rectangle backRect = headerBackRect(lo);
    const int headerBottom = (int)(backRect.y + backRect.height) + std::max(pad, (int)std::lround(ppu * 0.3));
    int saveW = ctlWidth(assets.save, (int)backRect.height, "Save", ppu);
    Rectangle saveRect{ (float)(sw - pad - saveW), backRect.y, (float)saveW, backRect.height };

    // --- Row table (rebuilt per frame) ---
    std::vector<TRow> rows;
    auto add = [&](TKind k, int t, const char* l) { rows.push_back(TRow{ k, t, l }); };
    add(TKind::Header, -2, "THEME");
    add(TKind::Name,   -2, "Name");
    add(TKind::Header, -2, "COLORS");
    add(TKind::Color, 0, "Ball");        if (app.editOpenPicker == 0) add(TKind::Picker, 0, "");
    add(TKind::Color, 1, "Background");  if (app.editOpenPicker == 1) add(TKind::Picker, 1, "");
    add(TKind::Color, 2, "Accent");      if (app.editOpenPicker == 2) add(TKind::Picker, 2, "");
    add(TKind::Header, -2, "BLOCKS");
    add(TKind::Chip,   -2, "Color ramp");
    add(TKind::Ramp,   -1, "Ramp stops");
    add(TKind::Picker, -1, "");
    add(TKind::Export, -2, "Export");
    const int n = (int)rows.size();

    int rowFS = std::max(14, std::min((int)std::lround(ppu * 0.30), 40));
    float rowSp = std::max(1.0f, (float)rowFS * 0.06f);
    int hHeader = std::max(30, (int)std::lround(ppu * 0.55));
    int hPlain  = std::max(40, (int)std::lround(ppu * 0.8));
    int hPicker = std::clamp((int)std::lround(ppu * 4.2), 300, 560);
    int hRamp   = rampRowHeight(ppu, hPlain);
    auto rowHeight = [&](const TRow& d) -> int {
        switch (d.kind) {
            case TKind::Header: return hHeader;
            case TKind::Picker: return hPicker;
            case TKind::Ramp:   return hRamp;
            case TKind::Export: return hPlain + 3 * std::max(14, (int)std::lround(ppu * 0.3)); // gap / divider / gap / button / gap
            default:            return hPlain;
        }
    };
    std::vector<int> rowY((size_t)n + 1, 0);
    for (int i = 0; i < n; ++i) rowY[(size_t)i + 1] = rowY[(size_t)i] + rowHeight(rows[(size_t)i]);
    const float contentH = (float)rowY[(size_t)n];

    // --- Collapsing header geometry ---
    const double bandUnits = PREVIEW_UNITS_H + (double)cfg.gridDim.y;
    const float H0   = (float)(bandUnits * PREVIEW_SCALE_MAX * ppu);
    const float Hmin = (float)(bandUnits * PREVIEW_SCALE_MIN * ppu);
    const float collapseRange = std::max(0.0f, H0 - Hmin);
    const int   bottomMargin = std::max(pad, (int)std::lround(ppu * 0.5));
    const int   listBottom = sh - bottomMargin;
    const int   listX = pad, listW = sw - 2 * pad;
    struct Geom { float H, s, listTop, listOffset; };
    auto geomFor = [&](float scroll) -> Geom {
        Geom g;
        float c = std::clamp(scroll, 0.0f, collapseRange);
        float f = collapseRange > 0.0f ? c / collapseRange : 1.0f;
        g.H = H0 - c;
        g.s = (float)(PREVIEW_SCALE_MAX + (PREVIEW_SCALE_MIN - PREVIEW_SCALE_MAX) * f);
        g.listTop = (float)headerBottom + g.H;
        g.listOffset = scroll - c;   // rows hold still while the scene shrinks, then scroll
        return g;
    };
    const float editViewportH = std::max(1.0f, (float)listBottom - ((float)headerBottom + Hmin));
    const float maxScroll = collapseRange + std::max(0.0f, contentH - editViewportH);
    auto rowTopY = [&](const Geom& g, int i) -> float { return g.listTop - g.listOffset + (float)rowY[(size_t)i]; };
    auto rowAt   = [&](const Geom& g, float my) -> int {
        float rel = my - g.listTop + g.listOffset;
        if (rel < 0.0f || rel >= contentH) return -1;
        for (int i = 0; i < n; ++i) if (rel < (float)rowY[(size_t)i + 1]) return i;
        return -1;
    };
    auto rightCtl = [&](float ry, int rh, int w, int h) {
        return Rectangle{ (float)(listX + listW - innerPad - w), ry + (float)(rh - h) * 0.5f, (float)w, (float)h };
    };
    const int ctlH = std::max(24, (int)std::lround(hPlain * 0.55));
    const int ctlW = std::max(100, (int)std::lround(ppu * 1.7));
    auto exportBtnRect = [&](float ry, int rh) {
        int w = std::min(std::max(240, (int)std::lround(ppu * 4.0)), listW);
        int g = std::max(14, (int)std::lround(ppu * 0.3));
        (void)rh;
        return Rectangle{ (float)(listX + (listW - w) / 2), ry + (float)(2 * g), (float)w, (float)hPlain };
    };
    const int resetW = ctlWidth(assets.reset, std::max(24, (int)std::lround(hPlain * 0.55)), "Reset", ppu);
    auto nameFieldRect = [&](float ry, int rh) {
        int w = std::min((int)std::lround(listW * 0.55), std::max(200, (int)std::lround(ppu * 3.2)));
        return rightCtl(ry, rh, w, std::max(28, (int)std::lround(hPlain * 0.62)));
    };
    auto pickRects = [&](float ry, int rh) { return pickerRects(ry, rh, listX, listW, innerPad, ppu, hPlain); };
    auto rampR     = [&](float ry) { return rampRects(ry, listX, listW, innerPad, ppu, hPlain, resetW); };
    auto focusedFieldRect = [&](const Geom& g) -> Rectangle {
        for (int i = 0; i < n; ++i) {
            const TRow& d = rows[(size_t)i];
            if (app.editFocus == App::EditField::Name && d.kind == TKind::Name) return nameFieldRect(rowTopY(g, i), rowHeight(d));
            if (app.editFocus == App::EditField::Hex && d.kind == TKind::Picker && d.target == app.editFocusTarget)
                return pickRects(rowTopY(g, i), rowHeight(d)).hex;
        }
        return Rectangle{ 0, 0, 0, 0 };
    };
    auto listRectFor = [&](const Geom& g) { return Rectangle{ (float)listX, g.listTop, (float)listW, (float)listBottom - g.listTop }; };

    // --- Input ---
    if (!modalUp) {
        pollTextInput(app);

        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) scrollWheel(app.editScroll, wheel * (float)hPlain * 3.0f, maxScroll);
        Geom g = geomFor(app.editScroll.offset);
        Rectangle listRect = listRectFor(g);

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            // A press anywhere outside the focused text field commits it (then the press proceeds).
            if (app.editFocus != App::EditField::None && !CheckCollisionPointRec(mp, focusedFieldRect(g))) blurField(app, true);

            if (CheckCollisionPointRec(mp, backRect)) {
                app.pressedEditBack = true;
            } else if (themeEditDirty(app) && CheckCollisionPointRec(mp, saveRect)) {
                app.pressedEditSave = true;
            } else if (CheckCollisionPointRec(mp, listRect)) {
                bool captured = false;
                int r = rowAt(g, mp.y);
                if (r >= 0) {
                    const TRow& d = rows[(size_t)r];
                    float ry = rowTopY(g, r);
                    int rh = rowHeight(d);
                    if (d.kind == TKind::Picker) {
                        PickerRects pr = pickRects(ry, rh);
                        if (CheckCollisionPointRec(mp, pr.sv) || CheckCollisionPointRec(mp, pr.hue)) {
                            if (app.editHsvFor != d.target) syncHsv(app, d.target);
                            app.editCapture = CheckCollisionPointRec(mp, pr.sv) ? App::EditCapture::Sv : App::EditCapture::Hue;
                            app.editCaptureTarget = d.target;
                            captured = true;
                        }   // the hex field focuses on TAP (below), so a press there can still scroll
                    } else if (d.kind == TKind::Ramp) {
                        RampRects rr = rampR(ry);
                        if (CheckCollisionPointRec(mp, rr.zone)) { // select the nearest stop (a drag may still scroll)
                            const int N = (int)app.editTheme.blocks.size();
                            int best = 0; float bestD = 1e9f;
                            for (int i = 0; i < N; ++i) {
                                float dx = std::fabs(mp.x - stopMarkerX(rr.bar, i, N));
                                if (dx < bestD) { bestD = dx; best = i; }
                            }
                            if (best != app.editSelectedStop) uiClick();
                            selectStop(app, best);
                        }
                    }
                }
                if (!captured) {
                    scrollPress(app.editScroll, mp.y);
                }
            } else if (mp.y >= (float)headerBottom && mp.y < g.listTop) {
                scrollPress(app.editScroll, mp.y);   // dragging on the preview scrolls the page too
            }
        }

        // Header buttons (release on the same control)
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.pressedEditBack && CheckCollisionPointRec(mp, backRect)) {
                uiClick();
                blurField(app, true);
                if (themeEditDirty(app)) { app.confirmDiscardEdit = true; app.confirmDiscardConsumeClick = true; }
                else { exitThemeEditor(app); return; }
            }
            if (app.pressedEditSave && CheckCollisionPointRec(mp, saveRect) && themeEditDirty(app)) {
                uiClick();
                blurField(app, true);
                std::string msg;
                saveThemeEdits(app, cfg, msg);
                app.editToastMsg = msg;
                app.editToastUntil = GetTime() + 3.0;
            }
            app.pressedEditBack = false;
            app.pressedEditSave = false;
        }

        // Captured drags: picker square / hue bar
        if (app.editCapture != App::EditCapture::None) {
            bool found = false;
            for (int i = 0; i < n && !found; ++i) {
                const TRow& d = rows[(size_t)i];
                if (d.kind == TKind::Picker && d.target == app.editCaptureTarget) {
                    found = true;
                    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                        PickerRects pr = pickRects(rowTopY(g, i), rowHeight(d));
                        if (app.editCapture == App::EditCapture::Sv) {
                            app.editHsvS = std::clamp((mp.x - pr.sv.x) / pr.sv.width, 0.0f, 1.0f);
                            app.editHsvV = 1.0f - std::clamp((mp.y - pr.sv.y) / pr.sv.height, 0.0f, 1.0f);
                        } else {
                            app.editHsvH = std::clamp((mp.y - pr.hue.y) / pr.hue.height, 0.0f, 0.9999f) * 360.0f;
                        }
                        applyHsv(app, d.target);
                    }
                }
            }
            if (!found || IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (found) uiClick();
                app.editCapture = App::EditCapture::None;
                app.editCaptureTarget = -2;
            }
        }

        // Scroll drag + tap dispatch
        if (app.editScroll.dragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                scrollDrag(app.editScroll, mp.y, maxScroll, editViewportH);
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                Geom g2 = geomFor(std::clamp(app.editScroll.offset, 0.0f, maxScroll));
                if (scrollWasTap(app.editScroll, mp.y) && CheckCollisionPointRec(mp, listRectFor(g2))) {
                    int r = rowAt(g2, mp.y);
                    if (r >= 0) {
                        const TRow& d = rows[(size_t)r];
                        float ry = rowTopY(g2, r);
                        int rh = rowHeight(d);
                        switch (d.kind) {
                        case TKind::Name: {
                            if (CheckCollisionPointRec(mp, nameFieldRect(ry, rh)) &&
                                app.editFocus != App::EditField::Name) {
                                uiClick();
                                focusField(app, App::EditField::Name, -2, app.editTheme.name);
                            }
                            break;
                        }
                        case TKind::Picker: {
                            PickerRects pr = pickRects(ry, rh);
                            if (CheckCollisionPointRec(mp, pr.hex) &&
                                !(app.editFocus == App::EditField::Hex && app.editFocusTarget == d.target)) {
                                uiClick();
                                focusField(app, App::EditField::Hex, d.target, toHex(targetColor(app, d.target)));
                            }
                            break;
                        }
                        case TKind::Color: {
                            uiClick();
                            app.editOpenPicker = (app.editOpenPicker == d.target) ? -1 : d.target;
                            if (app.editOpenPicker == d.target) syncHsv(app, d.target);
                            break;
                        }
                        case TKind::Chip: {
                            if (CheckCollisionPointRec(mp, rightCtl(ry, rh, ctlW, ctlH))) {
                                uiClick();
                                app.editTheme.ramp = (app.editTheme.ramp == RampMode::Classic) ? RampMode::Relative : RampMode::Classic;
                            }
                            break;
                        }
                        case TKind::Export: {
                            if (CheckCollisionPointRec(mp, exportBtnRect(ry, rh))) {
                                uiClick();
                                Theme t = app.editTheme;                   // the colors on screen, saved or not
                                t.name = sanitizeThemeName(t.name);
                                std::string msg;
                                exportTextDocument("not_enough_balls_theme_" + slugify(t.name) + ".json", serializeTheme(t) + "\n", msg);
                                app.editToastMsg = msg;
                                app.editToastUntil = GetTime() + 3.0;
                            }
                            break;
                        }
                        case TKind::Ramp: {
                            RampRects rr = rampR(ry);
                            std::vector<Rgb8>& b = app.editTheme.blocks;
                            int sel = std::clamp(app.editSelectedStop, 0, (int)b.size() - 1);
                            const int N = (int)b.size();
                            if (CheckCollisionPointRec(mp, rr.reset)) {
                                b = defaultTheme().blocks;                 // back to the original 9 stops
                                selectStop(app, 0); retint(app); uiClick();
                            } else if (CheckCollisionPointRec(mp, rr.plus) && N < THEME_MAX_STOPS) {
                                Rgb8 c = (sel + 1 < N) ? lerpRgb(b[(size_t)sel], b[(size_t)sel + 1], 0.5f) : b[(size_t)sel];
                                b.insert(b.begin() + sel + 1, c);
                                selectStop(app, sel + 1); retint(app); uiClick();
                            } else if (CheckCollisionPointRec(mp, rr.minus) && N > THEME_MIN_STOPS) {
                                b.erase(b.begin() + sel);
                                selectStop(app, std::min(sel, (int)b.size() - 1)); retint(app); uiClick();
                            } else if (CheckCollisionPointRec(mp, rr.left) && sel > 0) {
                                selectStop(app, sel - 1); uiClick();      // arrows MOVE THE SELECTION, not the stop
                            } else if (CheckCollisionPointRec(mp, rr.right) && sel + 1 < N) {
                                selectStop(app, sel + 1); uiClick();
                            }
                            break;
                        }
                        default: break;
                        }
                    }
                }
                scrollRelease(app.editScroll);
            }
        }
    }
    scrollUpdate(app.editScroll, maxScroll, editViewportH);
    const Geom g = geomFor(app.editScroll.offset);
    const int listTop = (int)std::lround(g.listTop);
    const bool dirty = themeEditDirty(app);

    // --- Rows ---
    for (int i = 0; i < n; ++i) {
        const TRow& d = rows[(size_t)i];
        float ry = rowTopY(g, i);
        int rh = rowHeight(d);
        if (ry + (float)rh < g.listTop || ry > (float)listBottom) continue;
        int tyC = (int)ry + (rh - rowFS) / 2;
        switch (d.kind) {
        case TKind::Header: {
            int hfs = std::max(13, (int)std::lround(rowFS * 0.8));
            drawShadowText(d.label, listX + innerPad, (int)ry + rh - hfs - 6, (float)hfs,
                           std::max(1.0f, (float)hfs * 0.1f), P.textSecondary, P.shadow, 1, 1);
            DrawRectangle(listX, (int)ry + rh - 2, listW, 2, P.rule);
            break;
        }
        case TKind::Name: {
            drawShadowText(d.label, listX + innerPad, tyC, (float)rowFS, rowSp, P.text, P.shadow, 1, 1);
            const bool focused = (app.editFocus == App::EditField::Name);
            drawTextField(nameFieldRect(ry, rh), focused ? app.editBuf.c_str() : app.editTheme.name.c_str(), focused, rowFS, P);
            break;
        }
        case TKind::Color: {
            drawShadowText(d.label, listX + innerPad, tyC, (float)rowFS, rowSp, P.text, P.shadow, 1, 1);
            const Rgb8 c = targetColor(app, d.target);
            int sz = std::max(22, (int)std::lround(hPlain * 0.5));
            Rectangle swatch{ (float)(listX + listW - innerPad - sz), ry + (float)(rh - sz) * 0.5f, (float)sz, (float)sz };
            DrawRectangleRounded(swatch, 0.25f, 8, rl(c));
            DrawRectangleLinesEx(swatch, 2.0f, app.editOpenPicker == d.target ? P.accent : P.rule);
            std::string hex = toHex(c);
            Vector2 hsz = MeasureTextEx(GetFontDefault(), hex.c_str(), (float)rowFS, rowSp);
            drawShadowText(hex.c_str(), (int)swatch.x - innerPad - (int)hsz.x, tyC, (float)rowFS, rowSp, P.textDim, P.shadow, 1, 1);
            break;
        }
        case TKind::Picker: {
            PickerRects pr = pickRects(ry, rh);
            DrawRectangleRounded(pr.panel, 0.06f, 8, P.panel);
            const bool hexFocused = (app.editFocus == App::EditField::Hex && app.editFocusTarget == d.target);
            drawPicker(app, d.target, pr, hexFocused, rowFS, P);
            break;
        }
        case TKind::Chip: {
            drawShadowText(d.label, listX + innerPad, tyC, (float)rowFS, rowSp, P.text, P.shadow, 1, 1);
            Rectangle pr = rightCtl(ry, rh, ctlW, ctlH);
            bool pressed = !modalUp && pressedOver(mp, pr);
            const bool classic = (app.editTheme.ramp == RampMode::Classic);
            drawRoundedButton(pr, classic ? "Classic" : "Relative", pressed ? P.btnPressed : P.btn, P.text, 0.5f, 0.5f);
            break;
        }
        case TKind::Export: {
            DrawRectangle(listX, (int)ry + std::max(14, (int)std::lround(ppu * 0.3)), listW, 2, P.rule); // divider closing the BLOCKS section
            Rectangle br = exportBtnRect(ry, rh);
            bool pressed = !modalUp && pressedOver(mp, br);
            drawIconTextButton(br, assets.exportIcon, "Export", pressed ? P.btnPressed : P.btn, P.text, P.icon);
            break;
        }
        case TKind::Ramp: {
            RampRects rr = rampR(ry);
            const std::vector<Rgb8>& b = app.editTheme.blocks;
            const int N = (int)b.size();
            int sel = std::clamp(app.editSelectedStop, 0, std::max(0, N - 1));
            auto btn = [&](Rectangle r, const char* t, bool enabled) {
                bool pressed = enabled && !modalUp && pressedOver(mp, r);
                drawRoundedButton(r, t, enabled ? (pressed ? P.btnPressed : P.btn) : P.btnDisabled, enabled ? P.text : P.textDisabled, 0.35f, 0.6f);
            };
            const bool isDefaultRamp = (b == defaultTheme().blocks);
            if (assets.reset.id != 0) // text tints, to match the +/-/</> glyphs it sits beside
                drawIcon(assets.reset, rr.reset, isDefaultRamp ? P.textDisabled
                                                               : (!modalUp && pressedOver(mp, rr.reset) ? P.textActive : P.text));
            else                      btn(rr.reset, "Reset", !isDefaultRamp);
            btn(rr.plus,  "+", N < THEME_MAX_STOPS);
            btn(rr.minus, "-", N > THEME_MIN_STOPS);
            btn(rr.left,  "<", sel > 0);
            btn(rr.right, ">", sel + 1 < N);
            drawRampBar(rr.bar, b);
            DrawRectangleLinesEx(rr.bar, 1.0f, P.rule);
            for (int k = 0; k < N; ++k) {
                float mx = stopMarkerX(rr.bar, k, N);
                bool isSel = (k == sel);
                float r = isSel ? rr.markerR * 1.25f : rr.markerR;
                if (isSel) DrawCircle((int)mx, (int)rr.markerY, r + 3.0f, P.accent);
                DrawCircle((int)mx, (int)rr.markerY, r, rl(b[(size_t)k]));
                DrawCircleLines((int)mx, (int)rr.markerY, r, P.text);
            }
            break;
        }
        }
    }

    // --- Clip (over-draw, Android-safe), then the preview band ON TOP of the clip, then the header ---
    DrawRectangle(0, listBottom, sw, sh - listBottom, P.bg);
    DrawRectangle(0, 0, sw, listTop, P.bg);
    if (app.previewRenderer) {
        Rectangle band{ 0.0f, (float)headerBottom, (float)sw, (float)std::lround(g.H) };
        drawSceneBand(*app.previewRenderer, app.editTheme, app.editPal, band, g.s * ppu, cfg, assets);
    }
    drawHeaderChromeFit(assets, lo, "Edit Theme", P, sw - (int)saveRect.x);
    if (dirty) { // hidden, not grayed: a derived "disabled" tint is not reliably readable on every background
        bool sp = !modalUp && pressedOver(mp, saveRect);
        drawIconOrText(assets.save, saveRect, P.icon, "Save", sp, P);
    }
    drawToast(app.editToastMsg, app.editToastUntil, lo, listBottom, P);

    if (app.confirmDiscardEdit) {
        ModalResult res = drawConfirmModal(lo, { "Discard changes?", "Unsaved edits to \"" + app.editTheme.name + "\" will be lost." },
                                           "Cancel", "Discard", app.pressedConfirmButton, app.confirmDiscardConsumeClick, P);
        if (res == ModalResult::Confirm) { exitThemeEditor(app); return; }
        if (res == ModalResult::Cancel) app.confirmDiscardEdit = false;
    }
}

} // namespace ui
