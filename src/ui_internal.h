#pragma once
// Helpers shared by the ui*.cpp translation units (ui.cpp = menus/History/Replay/Debug/Settings,
// ui_theme.cpp = the Customization hub + Theme Editor). Not part of the public ui.h surface that
// main.cpp sees; defined in ui.cpp.
#include "ui.h"
#include "theme_rl.h"
#include <functional>
#include <string>
#include <vector>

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

} // namespace ui
