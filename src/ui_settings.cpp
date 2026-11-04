// Settings page: the table-driven rows (buildSettingsRows), the scrolling page with its sliders /
// toggles / choice chips / Data-section confirms, and applySettingsSideEffects (the funnel for the
// settings that act beyond their Config field).
#include "ui_internal.h"
#include "game.h"       // the live Game's score for the FF readout + applyGameTuning
#include "export_log.h" // exportAllGameRecords (Settings -> Export all)
#include "settings.h"   // SETTINGS_RANGES / save + reset
#include "sound.h"      // sound::applyVolume on the SOUND rows
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace ui {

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
    // (No sprint-step row: the simulation is event-ordered, so a sprinted volley's outcome never
    // depends on any step; "max iters" is only the number of events resolved per frame. docs/PHYSICS.md)
    numberI(SRowId::SprintIters,  "Sprint max iters",     &cfg.sprintMaxIters, R.sprintMaxIters, DEF.sprintMaxIters);
    toggle (SRowId::StatsOverlay, "Engine stats overlay", &cfg.statsOverlay,   DEF.statsOverlay);
    return rows;
}

void drawSettings(App& app, Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::Settings) return;
    const RlPalette P = toRl(app.pal);

    // Entry reset (the main-menu Settings button sets the flag).
    if (app.settings.scrollReset) {
        app.settings = SettingsState{};   // nothing is remembered across visits
        app.settings.scrollReset = false;
    }

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    innerPad = std::max(8, (int)std::lround(ppu * 0.18));
    const Color  lblDim = P.textDim;
    const Color  accent = P.accent; // the History favorite gold, here the "non-default" marker
    Vector2 mp = GetMousePosition();
    const bool modalUp = app.settings.confirmClearHistory.open || app.settings.confirmExportAll.open || app.settings.confirmResetSettings.open;

    std::vector<SettingsRowDef> rows = buildSettingsRows(cfg);
    const int n = (int)rows.size();

    // --- Top bar geometry (identical to History) + back input ---
    const Rectangle backRect = headerBackRect(lo);
    if (!modalUp) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect))
            app.settings.pressedBack = true;
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.settings.pressedBack && CheckCollisionPointRec(mp, backRect)) {
                uiClick();
                app.settings.scroll.dragging = false; // press-latch hygiene on the screen switch
                app.settings.activeSlider = -1;
                app.screen = Screen::MainMenu;
            }
            app.settings.pressedBack = false;
        }
    }

    // --- Row geometry: variable heights -> prefix-sum offsets ---
    int listX = pad;
    int listW = sw - 2 * pad;
    int listTop = (int)(backRect.y + backRect.height) + std::max(pad, (int)std::lround(ppu * 0.3));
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
    auto rowTopY = [&](int i) -> float { return (float)listTop - app.settings.scroll.offset + (float)rowY[(size_t)i]; };
    auto rowAt = [&](float my) -> int {
        float rel = my - (float)listTop + app.settings.scroll.offset;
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
                if (app.scene.game) applyGameTuning(*app.scene.game, cfg); // replay/debug Games are rebuilt on entry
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
        if (wheel != 0.0f) scrollWheel(app.settings.scroll, wheel * (float)hPlain * 3.0f, maxScroll);

        // A press on a Number row's slider track captures the slider (horizontal drag); a press
        // anywhere else in the list starts a touch-style scroll drag whose near-stationary release
        // counts as a tap — exactly the History-row model.
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, listRect)) {
            int r = rowAt(mp.y);
            bool captured = false;
            if (r >= 0 && rows[(size_t)r].kind == SRowKind::Number) {
                NumRects g = numberRects(rows[(size_t)r], rowTopY(r));
                if (CheckCollisionPointRec(mp, g.trackHit)) {
                    app.settings.activeSlider = r;
                    captured = true;
                }
            }
            if (!captured) {
                scrollPress(app.settings.scroll, mp.y);
            }
        }
        if (app.settings.activeSlider >= 0 && app.settings.activeSlider < n &&
            rows[(size_t)app.settings.activeSlider].kind == SRowKind::Number) {
            const SettingsRowDef& d = rows[(size_t)app.settings.activeSlider];
            NumRects g = numberRects(d, rowTopY(app.settings.activeSlider));
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                float f = std::clamp((mp.x - g.track.x) / g.track.width, 0.0f, 1.0f);
                double v = snapToStep(d.range.min + (double)f * (d.range.max - d.range.min), d.range);
                if (v != numGet(d)) { numSet(d, v); applySettingChange(d.id, false); }
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                applySettingChange(d.id, true); // persist once, on release
                uiClick(); // release-only (no per-step drag noise); on the Volume row this previews the new level
                app.settings.activeSlider = -1;
            }
        } else {
            app.settings.activeSlider = -1;
        }
        if (app.settings.scroll.dragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                scrollDrag(app.settings.scroll, mp.y, maxScroll, (float)listH);
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (scrollWasTap(app.settings.scroll, mp.y) && CheckCollisionPointRec(mp, listRect)) {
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
                            if (d.id == SRowId::ExportAll)    app.settings.confirmExportAll.raise();
                            if (d.id == SRowId::ClearHistory) app.settings.confirmClearHistory.raise();
                            if (d.id == SRowId::ResetAll)     app.settings.confirmResetSettings.raise();
                        }
                    }
                }
                scrollRelease(app.settings.scroll);
            }
        }
    }
    scrollUpdate(app.settings.scroll, maxScroll, (float)listH);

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
            double frac = (d.range.max > d.range.min) ? (v - d.range.min) / (d.range.max - d.range.min) : 0.0;
            drawHSlider(g.track, frac, std::max(7, (int)std::lround(ppu * 0.13)), P);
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
            // Live FF preview: the same fastForwardFactor gameplay.cpp's stepSimulation applies,
            // fixed min/max clamps included (which are deliberately not settings).
            int s = (app.gameStarted && app.scene.game) ? app.scene.game->getScore() : 100;
            double proposed = fastForwardFactor(cfg, s);
            char rb[96];
            if (app.gameStarted && app.scene.game)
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
    drawHeaderChrome(assets, lo, "Settings", P);
    DrawRectangle(listX, listTop - 3, listW, 2, P.rule);

    // Transient status toast (export-all / clear / reset feedback) — the History-toast idiom.
    drawToast(app.settings.toast, lo, listTop + listH, P);

    // --- Confirm modals (only one can be up; each raised by its own Data-row button) ---
    if (app.settings.confirmExportAll.open) {
        ModalResult res = drawConfirmModal(lo, { "Export all games?", "Writes exports/not_enough_balls_game_<id>.json" },
                                           "Cancel", "Export", app.pressedConfirmButton, app.settings.confirmExportAll.consumeClick, P);
        if (res == ModalResult::Confirm) {
            std::string msg;
            exportAllGameRecords(cfg.historyPath.c_str(), msg);
            app.settings.toast = Toast{ msg, GetTime() + 3.0 };
            app.settings.confirmExportAll.open = false;
        } else if (res == ModalResult::Cancel) {
            app.settings.confirmExportAll.open = false;
        }
    }
    if (app.settings.confirmClearHistory.open) {
        ModalResult res = drawConfirmModal(lo, { "Clear all history?", "Deletes every game and favorite.",
                                                "Game numbering restarts at #1." },
                                           "Cancel", "Clear", app.pressedConfirmButton, app.settings.confirmClearHistory.consumeClick, P);
        if (res == ModalResult::Confirm) {
            clearHistoryStore(cfg.historyPath.c_str(), cfg.favoritesPath.c_str(), cfg.gameCounterPath.c_str());
            app.history.entries.clear();   // refresh the session caches; the live run is untouched
            app.history.best = 0;
            app.history.needsReload = true;
            app.settings.toast = Toast{ "History cleared", GetTime() + 3.0 };
            app.settings.confirmClearHistory.open = false;
        } else if (res == ModalResult::Cancel) {
            app.settings.confirmClearHistory.open = false;
        }
    }
    if (app.settings.confirmResetSettings.open) {
        ModalResult res = drawConfirmModal(lo, { "Reset all settings?", "Restores every default." },
                                           "Cancel", "Reset", app.pressedConfirmButton, app.settings.confirmResetSettings.consumeClick, P);
        if (res == ModalResult::Confirm) {
            resetSettingsToDefaults(cfg);
            saveSettings(cfg);
            applySettingsSideEffects(app, cfg); // the theme choice is a setting too: back to Default, live
            app.settings.toast = Toast{ "Settings reset", GetTime() + 3.0 };
            app.settings.confirmResetSettings.open = false;
        } else if (res == ModalResult::Cancel) {
            app.settings.confirmResetSettings.open = false;
        }
    }
}

void applySettingsSideEffects(App& app, const Config& cfg) {
    loadActiveTheme(app, cfg);                     // cfg.themeId -> app.theme/pal, in place (live renderers follow)
    SetTargetFPS(cfg.targetFps);                   // 0 = uncapped
    if (app.scene.game) applyGameTuning(*app.scene.game, cfg); // replay/debug Games are rebuilt on entry
    sound::applyVolume(cfg);
}

} // namespace ui
