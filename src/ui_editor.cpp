// Theme Editor: the collapsing preview scene over the Name / Ball / Background / Accent rows with the
// accordion HSV picker, the ramp mode chip and the ramp-stop editor with its own picker, Export, and
// the explicit Save / Discard. Drawn in the IN-EDIT palette (app.editPal): the page is itself the live
// sample of the UI colors. See docs/ARCHITECTURE.md and src/theme.h.
#include "ui_internal.h"
#include "renderer.h"   // the preview scene draws through app.editor.preview.renderer
#include "export_log.h" // exportTextDocument (the Export button)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#if defined(PLATFORM_ANDROID)
#include "raymob.h"     // soft keyboard: Show/HideSoftKeyboard, GetLastSoftKeyChar, ClearLastSoftKey
#endif

namespace ui {

namespace {

Rgb8 toRgb8(Color c) { return Rgb8{ c.r, c.g, c.b, 255 }; }

// The color a picker target edits: 0 ball, 1 background, 2 accent, -1 the selected ramp stop.
Rgb8& targetColor(App& app, int target) {
    switch (target) {
        case 0:  return app.editTheme.ball;
        case 1:  return app.editTheme.background;
        case 2:  return app.editTheme.accent;
        default: {
            std::vector<Rgb8>& b = app.editTheme.blocks;
            if (b.empty()) b.push_back(defaultTheme().blocks.front());   // unreachable: >= THEME_MIN_STOPS
            app.editor.selectedStop = std::clamp(app.editor.selectedStop, 0, (int)b.size() - 1);
            return b[(size_t)app.editor.selectedStop];
        }
    }
}
void retint(App& app) { app.editPal = resolvePalette(app.editTheme); }
// Picker HSV state follows one target at a time; resync when the target changes so hue is stable
// through s == 0 / v == 0 while dragging (RGB alone would forget it).
void syncHsv(App& app, int target) {
    Vector3 hsv = ColorToHSV(rl(targetColor(app, target)));
    app.editor.hsvH = hsv.x; app.editor.hsvS = hsv.y; app.editor.hsvV = hsv.z;
    app.editor.hsvFor = target;
}
void applyHsv(App& app, int target) {
    targetColor(app, target) = toRgb8(ColorFromHSV(app.editor.hsvH, app.editor.hsvS, app.editor.hsvV));
    retint(app);
}
void selectStop(App& app, int i) {
    const int N = (int)app.editTheme.blocks.size();
    app.editor.selectedStop = std::clamp(i, 0, std::max(0, N - 1));
    syncHsv(app, -1);   // the picker + hex now describe the newly selected stop
}

// ── text fields (theme name, hex) ───────────────────────────────────────────────────────────────
void focusField(App& app, ThemeEditorState::Field f, int target, const std::string& initial) {
    app.editor.focus = f;
    app.editor.focusTarget = target;
    app.editor.buf = initial;
#if defined(PLATFORM_ANDROID)
    ShowSoftKeyboard();
#endif
}
void commitField(App& app) {
    if (app.editor.focus == ThemeEditorState::Field::Name) {
        std::string n = sanitizeThemeName(app.editor.buf);
        if (!n.empty()) app.editTheme.name = n;      // empty: keep the old name
    } else if (app.editor.focus == ThemeEditorState::Field::Hex) {
        Rgb8 c;
        if (parseHex(app.editor.buf, c) && app.editor.focusTarget != -2) { // invalid hex: revert silently
            targetColor(app, app.editor.focusTarget) = c;
            syncHsv(app, app.editor.focusTarget);
            retint(app);
        }
    }
}
void blurField(App& app, bool commit) {
    if (app.editor.focus == ThemeEditorState::Field::None) return;
    if (commit) commitField(app);
    app.editor.focus = ThemeEditorState::Field::None;
    app.editor.focusTarget = -2;
    app.editor.buf.clear();
#if defined(PLATFORM_ANDROID)
    HideSoftKeyboard();
#endif
}
void pollTextInput(App& app) {
    if (app.editor.focus == ThemeEditorState::Field::None) return;
    const bool   isHex  = (app.editor.focus == ThemeEditorState::Field::Hex);
    const size_t maxLen = isHex ? 7u : (size_t)THEME_NAME_MAX;
    auto accept = [&](int c) -> bool {
        if (isHex) return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F') || c == '#';
        return c >= 32 && c <= 126 && c != '"' && c != '\\';
    };
    auto push = [&](int c) { if (accept(c) && app.editor.buf.size() < maxLen) app.editor.buf += (char)c; };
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
    if (backspace && !app.editor.buf.empty()) app.editor.buf.pop_back();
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
    if (app.editor.hsvFor == target) { h = app.editor.hsvH; s = app.editor.hsvS; v = app.editor.hsvV; }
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
    drawTextField(r.hex, hexFocused ? app.editor.buf.c_str() : toHex(cur).c_str(), hexFocused, fs, P);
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

} // namespace

// ═══════════════════════════════════════════════════════════════════════════════════════════════
// Theme Editor
// ═══════════════════════════════════════════════════════════════════════════════════════════════
namespace {

// The editor page's per-frame geometry: the row table + heights, the collapsing-header math and the
// control rects, shared by the press / release / tap handlers and the row drawing so hit-tests and
// pixels can never disagree. Rebuilt every frame (like the rows themselves, so the accordion picker
// simply falls in and out of the table).
struct EditorLayout {
    std::vector<TRow> rows;
    std::vector<int>  rowY;               // prefix sums of the row heights (n + 1 entries)
    int    n = 0;
    double ppu = 1.0;
    int    sw = 0, sh = 0, pad = 0, innerPad = 0;
    int    rowFS = 14; float rowSp = 1.0f;
    int    hHeader = 0, hPlain = 0, hPicker = 0, hRamp = 0;
    int    ctlH = 0, ctlW = 0, resetW = 0;
    int    headerBottom = 0, listBottom = 0, listX = 0, listW = 0;
    float  H0 = 0.0f, Hmin = 0.0f, collapseRange = 0.0f, contentH = 0.0f, viewportH = 1.0f, maxScroll = 0.0f;
    Rectangle backRect{}, saveRect{};

    // The collapsing header at one scroll offset: the band height H and scene scale s, where the list
    // starts, and how far its rows have scrolled (the first collapseRange px shrink the scene instead).
    struct Geom { float H, s, listTop, listOffset; };
    Geom geomFor(float scroll) const {
        Geom g;
        float c = std::clamp(scroll, 0.0f, collapseRange);
        float f = collapseRange > 0.0f ? c / collapseRange : 1.0f;
        g.H = H0 - c;
        g.s = (float)(PREVIEW_SCALE_MAX + (PREVIEW_SCALE_MIN - PREVIEW_SCALE_MAX) * f);
        g.listTop = (float)headerBottom + g.H;
        g.listOffset = scroll - c;   // rows hold still while the scene shrinks, then scroll
        return g;
    }
    int rowHeight(const TRow& d) const {
        switch (d.kind) {
            case TKind::Header: return hHeader;
            case TKind::Picker: return hPicker;
            case TKind::Ramp:   return hRamp;
            case TKind::Export: return hPlain + 3 * std::max(14, (int)std::lround(ppu * 0.3)); // gap / divider / gap / button / gap
            default:            return hPlain;
        }
    }
    float rowTopY(const Geom& g, int i) const { return g.listTop - g.listOffset + (float)rowY[(size_t)i]; }
    int rowAt(const Geom& g, float my) const {
        float rel = my - g.listTop + g.listOffset;
        if (rel < 0.0f || rel >= contentH) return -1;
        for (int i = 0; i < n; ++i) if (rel < (float)rowY[(size_t)i + 1]) return i;
        return -1;
    }
    Rectangle listRectFor(const Geom& g) const { return Rectangle{ (float)listX, g.listTop, (float)listW, (float)listBottom - g.listTop }; }
    Rectangle rightCtl(float ry, int rh, int w, int h) const {
        return Rectangle{ (float)(listX + listW - innerPad - w), ry + (float)(rh - h) * 0.5f, (float)w, (float)h };
    }
    Rectangle chipRect(float ry, int rh) const { return rightCtl(ry, rh, ctlW, ctlH); }   // the Relative / Classic chip
    Rectangle exportBtnRect(float ry) const {
        int w = std::min(std::max(240, (int)std::lround(ppu * 4.0)), listW);
        int g = std::max(14, (int)std::lround(ppu * 0.3));
        return Rectangle{ (float)(listX + (listW - w) / 2), ry + (float)(2 * g), (float)w, (float)hPlain };
    }
    Rectangle nameFieldRect(float ry, int rh) const {
        int w = std::min((int)std::lround(listW * 0.55), std::max(200, (int)std::lround(ppu * 3.2)));
        return rightCtl(ry, rh, w, std::max(28, (int)std::lround(hPlain * 0.62)));
    }
    PickerRects pickRects(float ry, int rh) const { return pickerRects(ry, rh, listX, listW, innerPad, ppu, hPlain); }
    RampRects   rampR(float ry) const { return rampRects(ry, listX, listW, innerPad, ppu, hPlain, resetW); }
    // The focused text field's rect (empty when none): a press outside it commits the field.
    Rectangle focusedFieldRect(const App& app, const Geom& g) const {
        for (int i = 0; i < n; ++i) {
            const TRow& d = rows[(size_t)i];
            if (app.editor.focus == ThemeEditorState::Field::Name && d.kind == TKind::Name) return nameFieldRect(rowTopY(g, i), rowHeight(d));
            if (app.editor.focus == ThemeEditorState::Field::Hex && d.kind == TKind::Picker && d.target == app.editor.focusTarget)
                return pickRects(rowTopY(g, i), rowHeight(d)).hex;
        }
        return Rectangle{ 0, 0, 0, 0 };
    }
};

EditorLayout editorLayout(const App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    EditorLayout L;
    L.sw  = GetScreenWidth();
    L.sh  = GetScreenHeight();
    L.ppu = lo.pxPerUnit;
    L.pad = std::max(12, (int)std::lround(L.ppu * 0.25));
    L.innerPad = std::max(8, (int)std::lround(L.ppu * 0.18));
    L.backRect = headerBackRect(lo);
    L.headerBottom = (int)(L.backRect.y + L.backRect.height) + std::max(L.pad, (int)std::lround(L.ppu * 0.3));
    int saveW = ctlWidth(assets.save, (int)L.backRect.height, "Save", L.ppu);
    L.saveRect = Rectangle{ (float)(L.sw - L.pad - saveW), L.backRect.y, (float)saveW, L.backRect.height };

    // --- Row table (rebuilt per frame) ---
    auto add = [&](TKind k, int t, const char* l) { L.rows.push_back(TRow{ k, t, l }); };
    add(TKind::Header, -2, "THEME");
    add(TKind::Name,   -2, "Name");
    add(TKind::Header, -2, "COLORS");
    add(TKind::Color, 0, "Ball");        if (app.editor.openPicker == 0) add(TKind::Picker, 0, "");
    add(TKind::Color, 1, "Background");  if (app.editor.openPicker == 1) add(TKind::Picker, 1, "");
    add(TKind::Color, 2, "Accent");      if (app.editor.openPicker == 2) add(TKind::Picker, 2, "");
    add(TKind::Header, -2, "BLOCKS");
    add(TKind::Chip,   -2, "Color ramp");
    add(TKind::Ramp,   -1, "Ramp stops");
    add(TKind::Picker, -1, "");
    add(TKind::Export, -2, "Export");
    L.n = (int)L.rows.size();

    L.rowFS = std::max(14, std::min((int)std::lround(L.ppu * 0.30), 40));
    L.rowSp = std::max(1.0f, (float)L.rowFS * 0.06f);
    L.hHeader = std::max(30, (int)std::lround(L.ppu * 0.55));
    L.hPlain  = std::max(40, (int)std::lround(L.ppu * 0.8));
    L.hPicker = std::clamp((int)std::lround(L.ppu * 4.2), 300, 560);
    L.hRamp   = rampRowHeight(L.ppu, L.hPlain);
    L.rowY.assign((size_t)L.n + 1, 0);
    for (int i = 0; i < L.n; ++i) L.rowY[(size_t)i + 1] = L.rowY[(size_t)i] + L.rowHeight(L.rows[(size_t)i]);
    L.contentH = (float)L.rowY[(size_t)L.n];

    // --- Collapsing header geometry ---
    const double bandUnits = PREVIEW_UNITS_H + (double)cfg.gridDim.y;
    L.H0   = (float)(bandUnits * PREVIEW_SCALE_MAX * L.ppu);
    L.Hmin = (float)(bandUnits * PREVIEW_SCALE_MIN * L.ppu);
    L.collapseRange = std::max(0.0f, L.H0 - L.Hmin);
    const int bottomMargin = std::max(L.pad, (int)std::lround(L.ppu * 0.5));
    L.listBottom = L.sh - bottomMargin;
    L.listX = L.pad;
    L.listW = L.sw - 2 * L.pad;
    L.viewportH = std::max(1.0f, (float)L.listBottom - ((float)L.headerBottom + L.Hmin));
    L.maxScroll = L.collapseRange + std::max(0.0f, L.contentH - L.viewportH);
    L.ctlH = std::max(24, (int)std::lround(L.hPlain * 0.55));
    L.ctlW = std::max(100, (int)std::lround(L.ppu * 1.7));
    L.resetW = ctlWidth(assets.reset, std::max(24, (int)std::lround(L.hPlain * 0.55)), "Reset", L.ppu);
    return L;
}

// A press: commit a focused text field when the press lands elsewhere; latch the header buttons; on a
// picker square / hue bar start a captured drag; on the ramp zone select the nearest stop; anywhere
// else in the list (or on the preview band) start a touch scroll. Controls themselves act on the TAP.
void editorHandlePress(App& app, const EditorLayout& L, const EditorLayout::Geom& g, Vector2 mp) {
    // A press anywhere outside the focused text field commits it (then the press proceeds).
    if (app.editor.focus != ThemeEditorState::Field::None && !CheckCollisionPointRec(mp, L.focusedFieldRect(app, g))) blurField(app, true);

    if (CheckCollisionPointRec(mp, L.backRect)) {
        app.editor.pressedBack = true;
    } else if (themeEditDirty(app) && CheckCollisionPointRec(mp, L.saveRect)) {
        app.editor.pressedSave = true;
    } else if (CheckCollisionPointRec(mp, L.listRectFor(g))) {
        bool captured = false;
        int r = L.rowAt(g, mp.y);
        if (r >= 0) {
            const TRow& d = L.rows[(size_t)r];
            float ry = L.rowTopY(g, r);
            int rh = L.rowHeight(d);
            if (d.kind == TKind::Picker) {
                PickerRects pr = L.pickRects(ry, rh);
                if (CheckCollisionPointRec(mp, pr.sv) || CheckCollisionPointRec(mp, pr.hue)) {
                    if (app.editor.hsvFor != d.target) syncHsv(app, d.target);
                    app.editor.capture = CheckCollisionPointRec(mp, pr.sv) ? ThemeEditorState::Capture::Sv : ThemeEditorState::Capture::Hue;
                    app.editor.captureTarget = d.target;
                    captured = true;
                }   // the hex field focuses on TAP (editorDispatchTap), so a press there can still scroll
            } else if (d.kind == TKind::Ramp) {
                RampRects rr = L.rampR(ry);
                if (CheckCollisionPointRec(mp, rr.zone)) { // select the nearest stop (a drag may still scroll)
                    const int N = (int)app.editTheme.blocks.size();
                    int best = 0; float bestD = 1e9f;
                    for (int i = 0; i < N; ++i) {
                        float dx = std::fabs(mp.x - stopMarkerX(rr.bar, i, N));
                        if (dx < bestD) { bestD = dx; best = i; }
                    }
                    if (best != app.editor.selectedStop) uiClick();
                    selectStop(app, best);
                }
            }
        }
        if (!captured) {
            scrollPress(app.editor.scroll, mp.y);
        }
    } else if (mp.y >= (float)L.headerBottom && mp.y < g.listTop) {
        scrollPress(app.editor.scroll, mp.y);   // dragging on the preview scrolls the page too
    }
}

// A release over a latched header button: Back (unsaved changes raise the discard confirm, otherwise
// leave) or Save. Returns true when the editor was exited — the caller must stop drawing this frame.
bool editorHandleHeaderRelease(App& app, Config& cfg, const EditorLayout& L, Vector2 mp) {
    if (app.editor.pressedBack && CheckCollisionPointRec(mp, L.backRect)) {
        uiClick();
        blurField(app, true);
        if (themeEditDirty(app)) app.editor.confirmDiscard.raise();
        else { exitThemeEditor(app); return true; }
    }
    if (app.editor.pressedSave && CheckCollisionPointRec(mp, L.saveRect) && themeEditDirty(app)) {
        uiClick();
        blurField(app, true);
        std::string msg;
        saveThemeEdits(app, cfg, msg);
        app.editor.toast = Toast{ msg, GetTime() + 3.0 };
    }
    app.editor.pressedBack = false;
    app.editor.pressedSave = false;
    return false;
}

// A captured picker drag (square / hue bar): follow the pointer while held; the release ends it with
// one click cue, and the capture also ends if its picker row vanished (the accordion closed).
void editorUpdateCapturedDrag(App& app, const EditorLayout& L, const EditorLayout::Geom& g, Vector2 mp) {
    if (app.editor.capture == ThemeEditorState::Capture::None) return;
    bool found = false;
    for (int i = 0; i < L.n && !found; ++i) {
        const TRow& d = L.rows[(size_t)i];
        if (d.kind == TKind::Picker && d.target == app.editor.captureTarget) {
            found = true;
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                PickerRects pr = L.pickRects(L.rowTopY(g, i), L.rowHeight(d));
                if (app.editor.capture == ThemeEditorState::Capture::Sv) {
                    app.editor.hsvS = std::clamp((mp.x - pr.sv.x) / pr.sv.width, 0.0f, 1.0f);
                    app.editor.hsvV = 1.0f - std::clamp((mp.y - pr.sv.y) / pr.sv.height, 0.0f, 1.0f);
                } else {
                    app.editor.hsvH = std::clamp((mp.y - pr.hue.y) / pr.hue.height, 0.0f, 0.9999f) * 360.0f;
                }
                applyHsv(app, d.target);
            }
        }
    }
    if (!found || IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (found) uiClick();
        app.editor.capture = ThemeEditorState::Capture::None;
        app.editor.captureTarget = -2;
    }
}

// A tap (a near-stationary release) on row `r`: focus a text field, toggle a color's accordion picker,
// flip the ramp mode, export the theme, or operate the ramp-stop editor.
void editorDispatchTap(App& app, const EditorLayout& L, const EditorLayout::Geom& g, int r, Vector2 mp) {
    const TRow& d = L.rows[(size_t)r];
    float ry = L.rowTopY(g, r);
    int rh = L.rowHeight(d);
    switch (d.kind) {
    case TKind::Name: {
        if (CheckCollisionPointRec(mp, L.nameFieldRect(ry, rh)) &&
            app.editor.focus != ThemeEditorState::Field::Name) {
            uiClick();
            focusField(app, ThemeEditorState::Field::Name, -2, app.editTheme.name);
        }
        break;
    }
    case TKind::Picker: {
        PickerRects pr = L.pickRects(ry, rh);
        if (CheckCollisionPointRec(mp, pr.hex) &&
            !(app.editor.focus == ThemeEditorState::Field::Hex && app.editor.focusTarget == d.target)) {
            uiClick();
            focusField(app, ThemeEditorState::Field::Hex, d.target, toHex(targetColor(app, d.target)));
        }
        break;
    }
    case TKind::Color: {
        uiClick();
        app.editor.openPicker = (app.editor.openPicker == d.target) ? -1 : d.target;
        if (app.editor.openPicker == d.target) syncHsv(app, d.target);
        break;
    }
    case TKind::Chip: {
        if (CheckCollisionPointRec(mp, L.chipRect(ry, rh))) {
            uiClick();
            app.editTheme.ramp = (app.editTheme.ramp == RampMode::Classic) ? RampMode::Relative : RampMode::Classic;
        }
        break;
    }
    case TKind::Export: {
        if (CheckCollisionPointRec(mp, L.exportBtnRect(ry))) {
            uiClick();
            Theme t = app.editTheme;                   // the colors on screen, saved or not
            t.name = sanitizeThemeName(t.name);
            std::string msg;
            exportTextDocument("not_enough_balls_theme_" + slugify(t.name) + ".json", serializeTheme(t) + "\n", msg);
            app.editor.toast = Toast{ msg, GetTime() + 3.0 };
        }
        break;
    }
    case TKind::Ramp: {
        RampRects rr = L.rampR(ry);
        std::vector<Rgb8>& b = app.editTheme.blocks;
        int sel = std::clamp(app.editor.selectedStop, 0, (int)b.size() - 1);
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

} // namespace

void drawThemeEditor(App& app, Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::ThemeEditor) return;
    const RlPalette P = toRl(app.editPal);   // the page IS the sample: everything here uses the in-edit palette
    ClearBackground(P.bg);                   // (main.cpp cleared with the ACTIVE palette; repaint)
    Vector2 mp = GetMousePosition();
    const bool modalUp = app.editor.confirmDiscard.open;
    const EditorLayout L = editorLayout(app, cfg, assets, lo);

    // --- Input: text keys, wheel, press, header release, captured picker drag, scroll drag + tap ---
    if (!modalUp) {
        pollTextInput(app);

        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) scrollWheel(app.editor.scroll, wheel * (float)L.hPlain * 3.0f, L.maxScroll);
        const EditorLayout::Geom gIn = L.geomFor(app.editor.scroll.offset);

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) editorHandlePress(app, L, gIn, mp);
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && editorHandleHeaderRelease(app, cfg, L, mp)) return;
        editorUpdateCapturedDrag(app, L, gIn, mp);

        if (app.editor.scroll.dragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                scrollDrag(app.editor.scroll, mp.y, L.maxScroll, L.viewportH);
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                const EditorLayout::Geom g2 = L.geomFor(std::clamp(app.editor.scroll.offset, 0.0f, L.maxScroll));
                if (scrollWasTap(app.editor.scroll, mp.y) && CheckCollisionPointRec(mp, L.listRectFor(g2))) {
                    int r = L.rowAt(g2, mp.y);
                    if (r >= 0) editorDispatchTap(app, L, g2, r, mp);
                }
                scrollRelease(app.editor.scroll);
            }
        }
    }
    scrollUpdate(app.editor.scroll, L.maxScroll, L.viewportH);
    const EditorLayout::Geom g = L.geomFor(app.editor.scroll.offset);
    const int listTop = (int)std::lround(g.listTop);
    const bool dirty = themeEditDirty(app);

    // --- Rows ---
    for (int i = 0; i < L.n; ++i) {
        const TRow& d = L.rows[(size_t)i];
        float ry = L.rowTopY(g, i);
        int rh = L.rowHeight(d);
        if (ry + (float)rh < g.listTop || ry > (float)L.listBottom) continue;
        int tyC = (int)ry + (rh - L.rowFS) / 2;
        switch (d.kind) {
        case TKind::Header: {
            int hfs = std::max(13, (int)std::lround(L.rowFS * 0.8));
            drawShadowText(d.label, L.listX + L.innerPad, (int)ry + rh - hfs - 6, (float)hfs,
                           std::max(1.0f, (float)hfs * 0.1f), P.textSecondary, P.shadow, 1, 1);
            DrawRectangle(L.listX, (int)ry + rh - 2, L.listW, 2, P.rule);
            break;
        }
        case TKind::Name: {
            drawShadowText(d.label, L.listX + L.innerPad, tyC, (float)L.rowFS, L.rowSp, P.text, P.shadow, 1, 1);
            const bool focused = (app.editor.focus == ThemeEditorState::Field::Name);
            drawTextField(L.nameFieldRect(ry, rh), focused ? app.editor.buf.c_str() : app.editTheme.name.c_str(), focused, L.rowFS, P);
            break;
        }
        case TKind::Color: {
            drawShadowText(d.label, L.listX + L.innerPad, tyC, (float)L.rowFS, L.rowSp, P.text, P.shadow, 1, 1);
            const Rgb8 c = targetColor(app, d.target);
            int sz = std::max(22, (int)std::lround(L.hPlain * 0.5));
            Rectangle swatch{ (float)(L.listX + L.listW - L.innerPad - sz), ry + (float)(rh - sz) * 0.5f, (float)sz, (float)sz };
            DrawRectangleRounded(swatch, 0.25f, 8, rl(c));
            DrawRectangleLinesEx(swatch, 2.0f, app.editor.openPicker == d.target ? P.accent : P.rule);
            std::string hex = toHex(c);
            Vector2 hsz = MeasureTextEx(GetFontDefault(), hex.c_str(), (float)L.rowFS, L.rowSp);
            drawShadowText(hex.c_str(), (int)swatch.x - L.innerPad - (int)hsz.x, tyC, (float)L.rowFS, L.rowSp, P.textDim, P.shadow, 1, 1);
            break;
        }
        case TKind::Picker: {
            PickerRects pr = L.pickRects(ry, rh);
            DrawRectangleRounded(pr.panel, 0.06f, 8, P.panel);
            const bool hexFocused = (app.editor.focus == ThemeEditorState::Field::Hex && app.editor.focusTarget == d.target);
            drawPicker(app, d.target, pr, hexFocused, L.rowFS, P);
            break;
        }
        case TKind::Chip: {
            drawShadowText(d.label, L.listX + L.innerPad, tyC, (float)L.rowFS, L.rowSp, P.text, P.shadow, 1, 1);
            Rectangle pr = L.chipRect(ry, rh);
            bool pressed = !modalUp && pressedOver(mp, pr);
            const bool classic = (app.editTheme.ramp == RampMode::Classic);
            drawRoundedButton(pr, classic ? "Classic" : "Relative", pressed ? P.btnPressed : P.btn, P.text, 0.5f, 0.5f);
            break;
        }
        case TKind::Export: {
            DrawRectangle(L.listX, (int)ry + std::max(14, (int)std::lround(L.ppu * 0.3)), L.listW, 2, P.rule); // divider closing the BLOCKS section
            Rectangle br = L.exportBtnRect(ry);
            bool pressed = !modalUp && pressedOver(mp, br);
            drawIconTextButton(br, assets.exportIcon, "Export", pressed ? P.btnPressed : P.btn, P.text, P.icon);
            break;
        }
        case TKind::Ramp: {
            RampRects rr = L.rampR(ry);
            const std::vector<Rgb8>& b = app.editTheme.blocks;
            const int N = (int)b.size();
            int sel = std::clamp(app.editor.selectedStop, 0, std::max(0, N - 1));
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
    DrawRectangle(0, L.listBottom, L.sw, L.sh - L.listBottom, P.bg);
    DrawRectangle(0, 0, L.sw, listTop, P.bg);
    if (app.editor.preview.renderer) {
        Rectangle band{ 0.0f, (float)L.headerBottom, (float)L.sw, (float)std::lround(g.H) };
        drawSceneBand(*app.editor.preview.renderer, app.editTheme, app.editPal, band, g.s * L.ppu, cfg, assets);
    }
    drawHeaderChromeFit(assets, lo, "Edit Theme", P, L.sw - (int)L.saveRect.x);
    if (dirty) { // hidden, not grayed: a derived "disabled" tint is not reliably readable on every background
        bool sp = !modalUp && pressedOver(mp, L.saveRect);
        drawIconOrText(assets.save, L.saveRect, P.icon, "Save", sp, P);
    }
    drawToast(app.editor.toast, lo, L.listBottom, P);

    if (app.editor.confirmDiscard.open) {
        ModalResult res = drawConfirmModal(lo, { "Discard changes?", "Unsaved edits to \"" + app.editTheme.name + "\" will be lost." },
                                           "Cancel", "Discard", app.pressedConfirmButton, app.editor.confirmDiscard.consumeClick, P);
        if (res == ModalResult::Confirm) { exitThemeEditor(app); return; }
        if (res == ModalResult::Cancel) app.editor.confirmDiscard.open = false;
    }
}

} // namespace ui
