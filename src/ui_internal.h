#pragma once
// Helpers shared by the ui_*.cpp translation units (ui_menu / ui_history / ui_debug / ui_settings /
// ui_overlays / ui_hub / ui_editor). Not part of the public ui.h surface that main.cpp sees. Defined in
// ui_widgets.cpp (except the round scrubber, which lives with its first user in ui_history.cpp).
#include "ui.h"
#include "theme_rl.h"
#include <functional>
#include <string>
#include <vector>

class Renderer; // renderer.h (raylib-free, but only the TUs that draw a scene need it)

namespace ui {

// A press that moves less than this (px) before release counts as a TAP on a scrolling list; more is
// a scroll drag. (The History/Settings/Themes pages all share the touch-style drag-or-tap model.)
inline constexpr float TAP_SLOP_PX = 6.0f;

// Touch-style press feedback: true only while the pointer is held down over `r` (no hover tint).
bool pressedOver(Vector2 mp, Rectangle r);
// One UI click cue per committed activation.
void uiClick();

// Shared confirm modal (dim overlay + panel + Cancel/OK, ENTER/ESC). Returns the choice made THIS
// frame; `pressedLatch` (0 none/1 cancel/2 ok) and `consumeClick` persist in App.
enum class ModalResult { None, Cancel, Confirm };
ModalResult drawConfirmModal(const Layout& lo, const std::vector<std::string>& lines,
                             const char* cancelLabel, const char* okLabel,
                             int& pressedLatch, bool& consumeClick, const RlPalette& P);

// Draw a whole texture into `dst` with `tint`; silent no-op if the texture failed to load.
void drawIcon(const Texture2D& tex, Rectangle dst, Color tint);
// The small top-left back button every sub-page shares (History/Replay/Debug/Settings/Themes).
Rectangle headerBackRect(const Layout& lo);
// Header chrome: the back icon (or a "<" fallback) + a centered page title. Drawing only — each page
// owns its own press/release latch and hit-tests headerBackRect itself.
void drawHeaderChrome(const Assets& assets, const Layout& lo, const char* title, const RlPalette& P);
// Same, but the title shrinks to fit between the back button and `rightReservedPx` of header controls
// (the hub's Import / view toggle), staying centered on the window while it fits.
void drawHeaderChromeFit(const Assets& assets, const Layout& lo, const char* title, const RlPalette& P, int rightReservedPx);
// Transient status toast, bottom-anchored at `anchorBottomY` (the History/Settings idiom). No-op when
// `msg` is empty or GetTime() >= until.
void drawToast(const std::string& msg, double until, const Layout& lo, int anchorBottomY, const RlPalette& P);
inline void drawToast(const Toast& t, const Layout& lo, int anchorBottomY, const RlPalette& P) {
    drawToast(t.msg, t.until, lo, anchorBottomY, P);
}
// Where the in-game speed (fast-forward/sprint) icon sits: the top buffer cell, mirrored by the
// left-handed setting. Shared by the HUD and the Theme Editor's preview scene.
Rectangle speedIconRect(const std::function<Vec2D<int>(const Vec2D<double>&)>& viewToWin, double pxPerUnit,
                        Vec2D<int> gridDim, double blockWidth, bool leftHanded);
// ── Touch scrolling (the Scroll state lives in app.h) ───────────────────────────────────────────
// One surface, five calls, in this order each frame:
//   scrollWheel  on a wheel notch (desktop: a direct move, no throw)
//   scrollPress  on the press that starts a drag -- it also catches a list that is still gliding
//   scrollDrag   every frame the finger is down (rubber-bands past either end)
//   scrollRelease on the release, after using scrollWasTap to decide tap-vs-drag
//   scrollUpdate once per frame AFTER all input, in place of the old clamp: it advances the glide,
//                absorbs it at the ends and springs back inside.
// `viewportH` is the visible height of the list; the rubber-band distance scales with it.
void scrollPress(Scroll& s, float mouseY);
void scrollDrag(Scroll& s, float mouseY, float maxScroll, float viewportH);
void scrollRelease(Scroll& s);
void scrollUpdate(Scroll& s, float maxScroll, float viewportH);
void scrollWheel(Scroll& s, float delta, float maxScroll);
bool scrollWasTap(const Scroll& s, float mouseY);

// Truncate `text` with a trailing "..." until it fits `maxW` (the default font has no ellipsis glyph).
std::string fitText(const char* text, int fontSize, float spacing, float maxW);

// Horizontal slider visual (track + filled portion + knob), the Settings-row look.
void drawHSlider(Rectangle track, double frac, int knobR, const RlPalette& P);

// The discrete round scrubber the Replay viewer and the Debug page share (defined in ui_history.cpp):
// the track + knob centered on `sliderCY`, prev/next arrow buttons at the window edges (reverse.png /
// forward.png, apex triangles while the art is absent, dimmed at the ends), click / drag on the track,
// and the Left / Right keys. Draws first, then handles input unless `inputEnabled` is false (a modal is
// up). `round` is the caller's round index (clamped to [0, n-1] for drawing); `pressedArrow` (-1 none,
// 0 prev, 1 next) and `sliderDragging` are the caller's latches. Returns true when `round` changed this
// frame — the caller sets its needs-apply flag.
bool drawRoundScrubber(const Assets& assets, const Layout& lo, int sliderCY, int n, int& round,
                       int& pressedArrow, bool& sliderDragging, bool inputEnabled, const RlPalette& P);

// ── Preview scenes (the hub's cards + the Theme Editor's collapsing header) ─────────────────────
// Scale relative to the live board: at the top of the editor's scroll (the requested 3/4 size) and
// fully collapsed (the mini board that stays visible while the pickers are in use).
inline constexpr double PREVIEW_SCALE_MAX = 0.75;
inline constexpr double PREVIEW_SCALE_MIN = 0.35;
inline constexpr double PREVIEW_TOP_U     = 1.6;  // score band above the board, in (scaled) view units
inline constexpr double PREVIEW_BOTTOM_U  = 0.4;
inline constexpr double PREVIEW_UNITS_H   = PREVIEW_TOP_U + PREVIEW_BOTTOM_U; // + gridDim.y
// The frozen preview scene inside `band` (margins fill + board + score + FF icon), drawn through `ren`
// re-themed to `th`/`pal`. `ppuS` is the scene's pixels-per-unit; the board is centered.
void drawSceneBand(Renderer& ren, const Theme& th, const Palette& pal, Rectangle band, double ppuS,
                   const Config& cfg, const Assets& assets);

// ── Hub / editor controls ───────────────────────────────────────────────────────────────────────
// Icon-or-text control: the PNG tinted `tint` when loaded, else a labeled button (the art may be absent).
void drawIconOrText(const Texture2D& tex, Rectangle r, Color tint, const char* label, bool pressed, const RlPalette& P);
// A rounded button with an icon beside its label (icon omitted while the PNG is absent).
void drawIconTextButton(Rectangle r, const Texture2D& icon, const char* label, Color bg, Color fg, Color iconTint);
// Width such a control needs: square for an icon, wide enough for the label otherwise.
int ctlWidth(const Texture2D& tex, int iconSize, const char* label, double ppu);
// A color ramp as N-1 horizontal gradient segments (the GPU's linear interpolation equals rampColorAt).
void drawRampBar(Rectangle r, const std::vector<Rgb8>& stops);

} // namespace ui
