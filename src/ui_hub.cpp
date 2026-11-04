// Customization hub: the themes list as a card grid or a compact list — tap to select, copy / edit /
// delete per entry, hamburger reorder drag, Import, the pinned New Theme button. See docs/ARCHITECTURE.md and
// src/theme.h. Touch model: wheel + click-drag scroll, a near-stationary release is a tap, only the
// hamburger grip starts a reorder drag.
#include "ui_internal.h"
#include "renderer.h"   // Renderer::setTheme: the one shared card preview is re-themed per card
#include "export_log.h" // requestImportDocument / THEME_IMPORT_DIR_DESKTOP (the import button)
#include "settings.h"   // saveSettings: the view toggle is a persisted setting
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace ui {

namespace {

// DrawRectangleRoundedLinesEx draws its stroke OUTSIDE the rect it is given (both the rounded and the
// square path expand by lineThick), so the inset has to be the FULL thickness to keep the outline inside
// -- half of it still poked above the top row, where the scroll clip ends exactly at the card's top edge.
constexpr float CARD_OUTLINE = 3.0f;
Rectangle inset(Rectangle r, float d) { return { r.x + d, r.y + d, r.width - 2.0f * d, r.height - 2.0f * d }; }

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

    if (app.hub.needsReload) {
        app.hub.themes = loadThemes(cfg.themesDir);
        applyThemeOrder(app.hub.themes, loadThemeOrder(cfg.themeOrderPath)); // the player's order, robust to gaps
        app.hub.needsReload = false;
        app.hub.dragIdx = -1;
    }
    ensureHubPreview(app, cfg);

    // The toggle flips cfg mid-frame, but this frame's geometry was already captured for the OLD
    // view -- so the scroll reset belongs here, on the first frame that actually lays the new view
    // out. Resetting at the tap showed one frame of "old view, scrolled back to the top".
    if (app.hub.laidOutGrid != cfg.themesGridView) {
        app.hub.laidOutGrid = cfg.themesGridView;
        app.hub.scroll = Scroll{};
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
            app.hub.toast = Toast{ msg, GetTime() + 3.0 };
            app.hub.needsReload = true;
        }
    }
#endif

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    const int    innerPad = std::max(8, (int)std::lround(ppu * 0.18));
    Vector2 mp = GetMousePosition();
    const bool modalUp = app.hub.confirmDelete.open;
    const Rectangle backRect = headerBackRect(lo);
    const int bb = (int)backRect.height;

    // Header right: [import]. The grid/list switch is a segmented toggle on the THEMES row below.
    int impW = ctlWidth(assets.importIcon, bb, "Import", ppu);
    Rectangle impRect{ (float)(sw - pad - impW), backRect.y, (float)impW, (float)bb };

    if (!modalUp) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mp, backRect))     app.hub.pressedBack = true;
            else if (CheckCollisionPointRec(mp, impRect)) app.hub.pressedImport = true;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.hub.pressedBack && CheckCollisionPointRec(mp, backRect)) {
                uiClick();
                app.hub.scroll.dragging = false;
                app.hub.dragIdx = -1;
                app.hub.preview.reset();
                app.hub.previewReseed = true;
                app.hub.pressedBack = false;
                app.screen = Screen::MainMenu;
                return;
            }
            if (app.hub.pressedImport && CheckCollisionPointRec(mp, impRect)) {
                uiClick();
                std::string msg;
#if defined(PLATFORM_ANDROID)
                requestImportDocument(cfg.importDropPath, msg);   // the poll above collects the result
#else
                importThemesFromDir(THEME_IMPORT_DIR_DESKTOP, cfg.themesDir, msg);
                app.hub.needsReload = true;
#endif
                app.hub.toast = Toast{ msg, GetTime() + 3.5 };
            }
            app.hub.pressedBack = false;
            app.hub.pressedImport = false;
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
    const int n = (int)app.hub.themes.size();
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
        float base = (float)slotsTop - app.hub.scroll.offset;
        if (gridView) {
            int col = k % cg.cols, row = k / cg.cols;
            return Rectangle{ (float)(listX + col * (cg.cardW + cg.gap)), base + (float)(row * (cg.cardH + cg.gap)), (float)cg.cardW, (float)cg.cardH };
        }
        return Rectangle{ (float)listX, base + (float)k * (float)hRow, (float)listW, (float)hRow };
    };
    // The slot a pointer position is closest to (for dropping a dragged entry).
    auto slotNear = [&](Vector2 m) -> int {
        if (n == 0) return 0;
        float base = (float)slotsTop - app.hub.scroll.offset;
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
        const ThemeEntry& e = app.hub.themes[(size_t)idx];
        uiClick();
        if (k.hasDel && CheckCollisionPointRec(mp, k.del)) {
            app.hub.pendingDeleteId   = e.id;
            app.hub.pendingDeleteName = e.theme.name;
            app.hub.confirmDelete.raise();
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
        if (wheel != 0.0f) scrollWheel(app.hub.scroll, wheel * (float)hRow * 2.0f, maxScroll);

        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mp, viewToggle)) {
                app.hub.pressedView = true;
            } else if (CheckCollisionPointRec(mp, newBtn)) {
                app.hub.pressedNew = true;
            } else if (CheckCollisionPointRec(mp, listRect)) {
                // A press on an entry's hamburger handle starts a reorder drag; anywhere else scrolls.
                int grabbed = -1;
                for (int i = 0; i < n; ++i) {
                    Rectangle r = slotRect(i);
                    if (CheckCollisionPointRec(mp, ctlsFor(r, app.hub.themes[(size_t)i].builtin).handle)) {
                        grabbed = i;
                        app.hub.dragGrabX = mp.x - r.x;
                        app.hub.dragGrabY = mp.y - r.y;
                        break;
                    }
                }
                if (grabbed >= 0) {
                    app.hub.dragIdx = grabbed;
                    app.hub.dropIdx = grabbed;
                } else {
                    scrollPress(app.hub.scroll, mp.y);
                }
            }
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && app.hub.pressedView) {
            if (CheckCollisionPointRec(mp, viewToggle)) {   // tapping either half flips the view
                uiClick();
                cfg.themesGridView = !cfg.themesGridView;   // the scroll resets next frame, when the
                saveSettings(cfg);                          // new view is first laid out
            }
            app.hub.pressedView = false;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && app.hub.pressedNew) {
            if (CheckCollisionPointRec(mp, newBtn)) {
                uiClick();
                Theme t = defaultTheme();                  // a blank slate, always
                t.name = nextNewThemeName(app.hub.themes);
                openThemeEditor(app, cfg, t, "", true);
            }
            app.hub.pressedNew = false;
        }
        // Reorder drag in progress
        if (app.hub.dragIdx >= 0 && app.hub.dragIdx < n) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                app.hub.dropIdx = slotNear(mp);
                const float edge = std::max(24.0f, (float)ppu * 0.5f);            // auto-scroll near the list edges
                const float speed = (float)ppu * 6.0f * GetFrameTime();
                if (mp.y < (float)slotsTop + edge)        app.hub.scroll.offset -= speed;
                else if (mp.y > (float)listBottom - edge) app.hub.scroll.offset += speed;
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                int from = app.hub.dragIdx, to = std::clamp(app.hub.dropIdx, 0, n - 1);
                if (from != to) {
                    ThemeEntry moved = app.hub.themes[(size_t)from];
                    app.hub.themes.erase(app.hub.themes.begin() + from);
                    app.hub.themes.insert(app.hub.themes.begin() + to, moved);
                    saveThemeOrder(cfg.themeOrderPath, app.hub.themes);
                    uiClick();
                }
                app.hub.dragIdx = -1;
                app.hub.dropIdx = -1;
            }
        } else {
            app.hub.dragIdx = -1;
        }
        if (app.hub.scroll.dragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                scrollDrag(app.hub.scroll, mp.y, maxScroll, (float)slotsH);
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (scrollWasTap(app.hub.scroll, mp.y) && CheckCollisionPointRec(mp, listRect)) {
                    for (int i = 0; i < n; ++i) {
                        Rectangle r = slotRect(i);
                        if (CheckCollisionPointRec(mp, r)) { actOn(i, ctlsFor(r, app.hub.themes[(size_t)i].builtin)); break; }
                    }
                }
                scrollRelease(app.hub.scroll);
            }
        }
    }
    // A reorder drag scrolls by its own auto-scroll, so it must not glide or spring under the card.
    if (app.hub.dragIdx >= 0) app.hub.scroll.offset = std::clamp(app.hub.scroll.offset, 0.0f, maxScroll);
    else                        scrollUpdate(app.hub.scroll, maxScroll, (float)slotsH);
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
        const bool pressable = !modalUp && !ghost && app.hub.dragIdx < 0;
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
            if (app.hub.preview.renderer) drawSceneBand(*app.hub.preview.renderer, e.theme, e.pal, band, cg.ppuS, cfg, assets);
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
    const bool reordering = (app.hub.dragIdx >= 0 && app.hub.dragIdx < n);
    if (reordering) {
        order.erase(order.begin() + app.hub.dragIdx);
        order.insert(order.begin() + std::clamp(app.hub.dropIdx, 0, n - 1), app.hub.dragIdx);
    }
    for (int k = 0; k < n; ++k) {
        Rectangle r = slotRect(k);
        if (r.y + r.height < (float)slotsTop || r.y > (float)listBottom) continue;
        const int idx = order[(size_t)k];
        if (reordering && idx == app.hub.dragIdx) {
            DrawRectangleRoundedLinesEx(inset(r, 2.0f), gridView ? 0.08f : 0.0f, 8, 2.0f, P.rule); // the landing slot
            continue;
        }
        if (!gridView && k % 2 == 1) DrawRectangle(listX, (int)r.y, listW, hRow, P.stripe);
        drawEntry(app.hub.themes[(size_t)idx], r, false);
    }
    if (app.hub.preview.renderer) app.hub.preview.renderer->setTheme(app.theme, app.pal); // never leave it pointing into the list

    // Clip by over-drawing (Android-safe, see drawHistory), then the pinned THEMES row, the floating
    // entry, the pinned button and the header chrome.
    DrawRectangle(0, listBottom, sw, sh - listBottom, P.bg);
    DrawRectangle(0, 0, sw, slotsTop, P.bg);
    drawSectionHeader();
    if (reordering) {
        Rectangle r = slotRect(0);
        r.x = mp.x - app.hub.dragGrabX;
        r.y = mp.y - app.hub.dragGrabY;
        drawEntry(app.hub.themes[(size_t)app.hub.dragIdx], r, true);
        if (app.hub.preview.renderer) app.hub.preview.renderer->setTheme(app.theme, app.pal);
    }
    {
        bool np = !modalUp && pressedOver(mp, newBtn);
        drawIconTextButton(newBtn, assets.edit, "New Theme", np ? P.btnPressed : P.btn, P.text, P.icon);
    }
    drawHeaderChromeFit(assets, lo, "Customization", P, sw - (int)impRect.x);
    drawIconOrText(assets.importIcon, impRect, P.icon, "Import", !modalUp && pressedOver(mp, impRect), P);
    drawToast(app.hub.toast, lo, listBottom, P);

    if (app.hub.confirmDelete.open) {
        ModalResult res = drawConfirmModal(lo, { "Delete theme \"" + app.hub.pendingDeleteName + "\"?", "This cannot be undone." },
                                           "Cancel", "Delete", app.pressedConfirmButton, app.hub.confirmDelete.consumeClick, P);
        if (res == ModalResult::Confirm) {
            deleteTheme(cfg.themesDir, app.hub.pendingDeleteId);
            if (app.hub.pendingDeleteId == cfg.themeId) setActiveTheme(app, cfg, DEFAULT_THEME_ID);
            app.hub.needsReload = true;
            app.hub.confirmDelete.open = false;
        } else if (res == ModalResult::Cancel) {
            app.hub.confirmDelete.open = false;
        }
    }
}

} // namespace ui
