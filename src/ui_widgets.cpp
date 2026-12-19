// Shared chrome widgets for Not Enough Balls: everything ui_internal.h declares (press feedback, the UI
// click, shadow text + rounded buttons, icons, the sub-page header chrome, toasts, sliders, the
// confirm modal, the touch-scroll engine, text fitting, the hub/editor icon buttons and ramp bar,
// and the preview scene band) plus the Assets loader. No page logic lives here — each page is its
// own ui_<page>.cpp; main.cpp sees only ui.h.
#include "ui_internal.h"          // the declarations this file defines + RlPalette
#include "renderer.h"             // drawSceneBand draws a preview Game through its Renderer
#include "coordinate_transform.h" // viewToWindow for the scaled preview boards
#include "sound.h"                // uiClick()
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

// The title's lower line. The picture's alpha is its ink; its color is ignored, because the palette's
// text ink is the tint. A missing file leaves the artwork empty and the title without that line.
title::LowerArt loadTitleArt(const char* path) {
    Image img = LoadImage(path);
    if (img.data == nullptr) return {};
    ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_GRAY_ALPHA);   // two bytes a pixel: gray, alpha
    const unsigned char* px = static_cast<const unsigned char*>(img.data);
    std::vector<unsigned char> coverage(static_cast<size_t>(img.width) * static_cast<size_t>(img.height));
    for (size_t i = 0; i < coverage.size(); ++i) coverage[i] = px[2 * i + 1];
    title::LowerArt art = title::prepareLower(coverage.data(), img.width, img.height);
    UnloadImage(img);
    return art;
}
} // namespace

void loadAssets(Assets& a) {
    a.sprint     = loadIconTexture("assets/sprint.png");
    a.fast       = loadIconTexture("assets/fast_forward.png");
    a.hamburger  = loadIconTexture("assets/hamburger.png");
    a.back       = loadIconTexture("assets/back.png");
    a.favorite   = loadIconTexture("assets/favorite.png");
    a.del        = loadIconTexture("assets/delete.png");
    a.exportIcon = loadIconTexture("assets/export.png");
    a.play       = loadIconTexture("assets/play.png");
    a.pause      = loadIconTexture("assets/pause.png");
    a.importIcon = loadIconTexture("assets/import.png");
    a.grid       = loadIconTexture("assets/grid.png");
    a.list       = loadIconTexture("assets/list.png");
    a.edit       = loadIconTexture("assets/edit.png");
    a.copy       = loadIconTexture("assets/copy.png");
    a.save       = loadIconTexture("assets/save.png");
    a.reset      = loadIconTexture("assets/reset.png");
    a.title.art  = loadTitleArt("assets/title.png");
}

void unloadAssets(Assets& a) {
    for (Texture2D* t : { &a.sprint, &a.fast, &a.hamburger, &a.back, &a.title.upper, &a.title.lower, &a.title.ball,
                          &a.favorite, &a.del, &a.exportIcon, &a.play, &a.pause,
                          &a.importIcon, &a.grid, &a.list, &a.edit, &a.copy, &a.save, &a.reset }) {
        if (t->id != 0) UnloadTexture(*t);
        *t = Texture2D{};
    }
    a.title = TitleTextures{};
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

// Shared confirm modal (dim overlay + panel + Cancel/OK), used by every confirmation in the chrome. Draws an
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

} // namespace ui
