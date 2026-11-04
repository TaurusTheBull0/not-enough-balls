// History browser (data/history.jsonl: sortable list with favorite / export / delete per row, the
// open-replay and delete confirms) and the Replay viewer chrome over the static scene main.cpp renders.
// The round scrubber (slider + arrows + keys) is shared with the Debug page.
#include "ui_internal.h"
#include "export_log.h" // exportGameRecord() for the History row's export button
#include <algorithm>
#include <cmath>
#include <ctime>
#include <string>
#include <vector>

namespace ui {

// Reload the cached history list from disk: entries + favorite marks + best score, then re-sort with
// the current column/direction. Does NOT touch scroll (callers decide whether to reset it).
static void reloadHistory(App& app, const Config& cfg) {
    app.history.entries = loadHistory(cfg.historyPath.c_str());
    markFavorites(app.history.entries, cfg.favoritesPath.c_str());
    app.history.best = historyBestScore(app.history.entries);
    sortHistory(app.history.entries, app.history.sortColumn, app.history.sortDescending);
}

void drawHistory(App& app, const Config& cfg, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::History) return;
    const RlPalette P = toRl(app.pal);

    // Reload + resort + reset scroll on entry (the menu button sets historyNeedsReload). Never read
    // the file per frame.
    if (app.history.needsReload) {
        reloadHistory(app, cfg);
        app.history.scroll = Scroll{};
        app.history.needsReload = false;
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
    const bool modalUp = app.history.confirmOpenReplay.open || app.history.confirmDeleteGame.open; // any modal swallows input

    // Sort arrow: apex-down for descending (largest/newest on top), apex-up for ascending.
    // Vertex order keeps raylib's CCW winding so the triangle is not back-face culled.
    auto drawSortTri = [](float cx, float cy, float s, bool down, Color col) {
        if (down)
            DrawTriangle(Vector2{ cx + s, cy - s }, Vector2{ cx - s, cy - s }, Vector2{ cx, cy + s }, col);
        else
            DrawTriangle(Vector2{ cx, cy - s }, Vector2{ cx - s, cy + s }, Vector2{ cx + s, cy + s }, col);
    };

    // --- Top bar: small back button (left), title (center), best score (right) ---
    const Rectangle backRect = headerBackRect(lo);
    const int bb    = (int)backRect.height;
    const int backY = (int)backRect.y;
    if (!modalUp) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect)) {
            app.history.pressedBack = true;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.history.pressedBack && CheckCollisionPointRec(mp, backRect)) {
                uiClick();
                app.screen = Screen::MainMenu;
            }
            app.history.pressedBack = false;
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
        if (CheckCollisionPointRec(mp, endedHeader)) app.history.pressedHeader = 0;
        else if (CheckCollisionPointRec(mp, scoreHeader)) app.history.pressedHeader = 1;
    }
    if (!modalUp && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        int rel = -1;
        if (CheckCollisionPointRec(mp, endedHeader)) rel = 0;
        else if (CheckCollisionPointRec(mp, scoreHeader)) rel = 1;
        if (rel != -1 && app.history.pressedHeader == rel) {
            uiClick();
            if (rel == app.history.sortColumn) {
                app.history.sortDescending = !app.history.sortDescending; // toggle direction
            } else {
                app.history.sortColumn = rel;
                app.history.sortDescending = true; // both columns default to descending when selected
            }
            sortHistory(app.history.entries, app.history.sortColumn, app.history.sortDescending);
            app.history.scroll = Scroll{};
        }
        app.history.pressedHeader = -1;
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
    auto drawHeaderBar = [&]() {
        drawHeaderChrome(assets, lo, "History", P);
        {
            const char* bestLbl = TextFormat("Best: %d", app.history.best);
            int   bfs = std::max(16, std::min((int)std::lround(ppu * 0.34), 44));
            float bsp = std::max(1.0f, (float)bfs * 0.06f);
            Vector2 bsz = MeasureTextEx(GetFontDefault(), bestLbl, (float)bfs, bsp);
            int bx = sw - pad - (int)bsz.x;
            int by = backY + (bb - bfs) / 2;
            drawShadowText(bestLbl, bx, by, (float)bfs, bsp, P.text, P.shadow, 1, 1);
        }
        bool a0 = (app.history.sortColumn == 0);
        bool a1 = (app.history.sortColumn == 1);
        drawShadowText("Game", listX + innerPad, hy, (float)headFS, headSpacing,
                       a0 ? P.text : lblDim, P.shadow, 1, 1);
        Vector2 l0 = MeasureTextEx(GetFontDefault(), "Game", (float)headFS, headSpacing);
        drawSortTri((float)(listX + innerPad) + l0.x + triS + 6.0f, triCy, triS,
                    a0 ? app.history.sortDescending : true, a0 ? triActive : triDim);
        {
            const char* hdr = "Score";
            Vector2 l1 = MeasureTextEx(GetFontDefault(), hdr, (float)headFS, headSpacing);
            float tri1cx = (float)scoreRight - triS;
            int   lbl1x = (int)(tri1cx - triS - 6.0f - l1.x);
            drawShadowText(hdr, lbl1x, hy, (float)headFS, headSpacing, a1 ? P.text : lblDim, P.shadow, 1, 1);
            drawSortTri(tri1cx, triCy, triS, a1 ? app.history.sortDescending : true,
                        a1 ? triActive : triDim);
        }
        DrawRectangle(listX, listTop - 3, listW, 2, P.rule); // separator under header
    };

    int   n = (int)app.history.entries.size();
    float contentH = (float)n * (float)rowH;
    float maxScroll = std::max(0.0f, contentH - (float)listH);

    Rectangle listRect{ (float)listX, (float)listTop, (float)listW, (float)listH };
    if (!modalUp) {
        // Wheel scroll
        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) scrollWheel(app.history.scroll, wheel * (float)rowH * 3.0f, maxScroll);

        // A press in the list starts a drag; if it barely moves before release it counts as a row
        // click and opens that game's replay (touch-style: drag = scroll, tap = open).
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, listRect)) {
            scrollPress(app.history.scroll, mp.y);
        }
        if (app.history.scroll.dragging) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                scrollDrag(app.history.scroll, mp.y, maxScroll, (float)listH);
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (scrollWasTap(app.history.scroll, mp.y) &&
                    CheckCollisionPointRec(mp, listRect) && n > 0) {
                    int row = (int)std::floor(((float)mp.y - (float)listTop + app.history.scroll.offset) / (float)rowH);
                    if (row >= 0 && row < n) {
                        uiClick(); // any row tap commits one of the four actions below
                        if (mp.x >= (float)favX && mp.x < (float)(favX + actBtn)) {
                            // Favorite toggle: no confirmation; flip + re-pin in place, keeping scroll.
                            HistoryEntry& he = app.history.entries[(size_t)row];
                            he.favorite = toggleFavorite(cfg.favoritesPath.c_str(), he.id);
                            sortHistory(app.history.entries, app.history.sortColumn, app.history.sortDescending);
                        } else if (mp.x >= (float)expX && mp.x < (float)(expX + actBtn)) {
                            // Export: non-destructive, so fire immediately (like favorite) and toast the
                            // result. Desktop writes exports/not_enough_balls_game_<id>.json; Android opens the
                            // system save-location picker (see export_log.cpp).
                            const HistoryEntry& he = app.history.entries[(size_t)row];
                            std::string msg;
                            exportGameRecord(cfg.historyPath.c_str(), he.lineIndex, he.id, msg);
                            app.history.toast = Toast{ msg, GetTime() + 3.0 };
                        } else if (mp.x >= (float)delX && mp.x < (float)(delX + actBtn)) {
                            // Delete: needs confirmation.
                            const HistoryEntry& he = app.history.entries[(size_t)row];
                            app.history.pendingDeleteLineIndex = he.lineIndex;
                            app.history.pendingDeleteId        = he.id;
                            app.history.confirmDeleteGame.raise();
                        } else {
                            // Elsewhere on the row: open the replay.
                            const HistoryEntry& he = app.history.entries[(size_t)row];
                            app.history.pendingReplayLineIndex = he.lineIndex;
                            app.history.pendingReplayId        = he.id;
                            app.history.pendingReplayScore     = he.finalScore;
                            app.history.pendingReplayEndedAt   = he.endedAt; // raw ISO-8601 for the popup
                            app.history.confirmOpenReplay.raise(); // swallows this same release in the modal
                        }
                    }
                }
                scrollRelease(app.history.scroll);
            }
        }
    }
    scrollUpdate(app.history.scroll, maxScroll, (float)listH);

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
            float ry = (float)listTop - app.history.scroll.offset + (float)i * (float)rowH;
            if (ry + rowH < (float)listTop || ry > (float)(listTop + listH)) continue; // cull off-screen
            const HistoryEntry& e = app.history.entries[(size_t)i];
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
            drawIcon(assets.favorite,   Rectangle{ (float)favX, (float)byB, (float)actBtn, (float)actBtn }, favTint);
            drawIcon(assets.exportIcon, Rectangle{ (float)expX, (float)byB, (float)actBtn, (float)actBtn }, expTint);
            drawIcon(assets.del,        Rectangle{ (float)delX, (float)byB, (float)actBtn, (float)actBtn }, delTint);
        }
    }
    // Clip the list by over-drawing the background outside it (Android-safe; see drawHeaderBar),
    // then lay the header chrome over the top so the first row can't bleed up under it.
    DrawRectangle(0, listTop + listH, sw, sh - (listTop + listH), P.bg);
    DrawRectangle(0, 0, sw, listTop, P.bg);
    drawHeaderBar();

    // Transient status toast (e.g. the export-saved path) near the bottom of the list. This is the
    // desktop feedback for the export button; on Android the SAF picker and a Java Toast are the real
    // feedback, so it is merely cosmetic there.
    drawToast(app.history.toast, lo, listTop + listH, P);

    // Open-replay confirmation (raised by a row click). Drawn last so it overlays the list.
    if (app.history.confirmOpenReplay.open) {
        std::vector<std::string> lines = {
            std::string("Open Replay: Game #") + std::to_string(app.history.pendingReplayId),
            std::string("Score: ") + std::to_string(app.history.pendingReplayScore),
            std::string("Ended: ") + formatHistoryTimestampFull(app.history.pendingReplayEndedAt)
        };
        ModalResult res = drawConfirmModal(lo, lines, "Cancel", "Open",
                                           app.pressedConfirmButton, app.history.confirmOpenReplay.consumeClick, P);
        if (res == ModalResult::Confirm) openReplay(app, cfg, app.history.pendingReplayLineIndex, app.history.pendingReplayId);
        else if (res == ModalResult::Cancel) app.history.confirmOpenReplay.open = false;
    }

    // Delete confirmation (raised by a row's delete button).
    if (app.history.confirmDeleteGame.open) {
        std::vector<std::string> lines = {
            std::string("Delete Game #") + std::to_string(app.history.pendingDeleteId) + "?",
            "This cannot be undone."
        };
        ModalResult res = drawConfirmModal(lo, lines, "Cancel", "Delete",
                                           app.pressedConfirmButton, app.history.confirmDeleteGame.consumeClick, P);
        if (res == ModalResult::Confirm) {
            deleteGame(cfg.historyPath.c_str(), cfg.favoritesPath.c_str(), app.history.pendingDeleteLineIndex, app.history.pendingDeleteId);
            app.history.confirmDeleteGame.open = false;
            reloadHistory(app, cfg); // recompute lineIndices after the line shift; keep scroll
        } else if (res == ModalResult::Cancel) {
            app.history.confirmDeleteGame.open = false;
        }
    }
}

bool drawRoundScrubber(const Assets& assets, const Layout& lo, int sliderCY, int n, int& round,
                       int& pressedArrow, bool& sliderDragging, bool inputEnabled, const RlPalette& P) {
    const int    sw  = GetScreenWidth();
    const double ppu = lo.pxPerUnit;
    const int    pad = std::max(12, (int)std::lround(ppu * 0.25));
    Vector2 mp = GetMousePosition();
    int cur = round;
    if (n > 0) { if (cur < 0) cur = 0; else if (cur > n - 1) cur = n - 1; }
    int arrowW   = std::max(26, (int)std::lround(ppu * 0.5));
    int trackX   = pad + arrowW + 12;
    int trackRight = sw - pad - arrowW - 12;
    int trackW   = std::max(1, trackRight - trackX);

    // Track + handle
    int trackThk = std::max(3, (int)std::lround(ppu * 0.04));
    DrawRectangle(trackX, sliderCY - trackThk / 2, trackW, trackThk, P.track);
    float frac = (n > 1) ? (float)cur / (float)(n - 1) : 0.0f;
    int handleX = trackX + (int)std::lround(frac * trackW);
    int handleR = std::max(8, (int)std::lround(ppu * 0.16));
    DrawCircle(handleX, sliderCY, (float)handleR, P.text);
    DrawCircle(handleX, sliderCY, (float)handleR * 0.55f, P.btn);

    // Prev/next arrows: reverse.png (left) / forward.png (right), apex-left / apex-right triangles while
    // the art is absent; dimmed at the ends.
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
            drawIcon(assets.reverse, laRect, laColIcon);
        } else {
            float lx = laRect.x + arrowW * 0.5f;
            DrawTriangle(Vector2{ lx - as, acy }, Vector2{ lx + as, acy + as }, Vector2{ lx + as, acy - as }, laCol);
        }
        if (assets.forward.id != 0) {
            drawIcon(assets.forward, raRect, raColIcon);
        } else {
            float rx = raRect.x + arrowW * 0.5f;
            DrawTriangle(Vector2{ rx + as, acy }, Vector2{ rx - as, acy - as }, Vector2{ rx - as, acy + as }, raCol);
        }
    }

    if (!inputEnabled) return false;
    bool changed = false;
    // Track drag / click-to-jump (generous vertical hit area)
    Rectangle trackHit{ (float)trackX, (float)(sliderCY - arrowW), (float)trackW, (float)(arrowW * 2) };
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, trackHit))
        sliderDragging = true;
    if (sliderDragging) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float f = std::clamp((float)(mp.x - trackX) / (float)trackW, 0.0f, 1.0f);
            int nr = (n > 1) ? (int)std::lround(f * (n - 1)) : 0;
            if (nr != round) { round = nr; changed = true; }
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) sliderDragging = false;
    }
    // Arrow buttons (latched)
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mp, laRect)) pressedArrow = 0;
        else if (CheckCollisionPointRec(mp, raRect)) pressedArrow = 1;
    }
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        if (pressedArrow == 0 && CheckCollisionPointRec(mp, laRect) && round > 0) {
            uiClick(); round--; changed = true;
        } else if (pressedArrow == 1 && CheckCollisionPointRec(mp, raRect) && round < n - 1) {
            uiClick(); round++; changed = true;
        }
        pressedArrow = -1;
    }
    // Keyboard arrows for fine control
    if (IsKeyPressed(KEY_LEFT)  && round > 0)     { uiClick(); round--; changed = true; }
    if (IsKeyPressed(KEY_RIGHT) && round < n - 1) { uiClick(); round++; changed = true; }
    return changed;
}

void drawReplay(App& app, const Config& /*cfg*/, const Assets& assets, const Layout& lo) {
    if (app.screen != Screen::Replay) return;
    const RlPalette P = toRl(app.pal);

    const int    sw  = GetScreenWidth();
    const int    sh  = GetScreenHeight();
    const double ppu = lo.pxPerUnit;
    const int    n   = (int)app.replay.data.rounds.size();
    Vector2 mp = GetMousePosition();
    const bool modalUp = app.replay.confirmExit.open; // the exit modal swallows back/slider/arrow input

    int cur = app.replay.round;
    if (n > 0) { if (cur < 0) cur = 0; else if (cur > n - 1) cur = n - 1; }

    // --- Top bar: small back.png (left) + "Game <id>" (center) ---
    const Rectangle backRect = headerBackRect(lo);
    drawHeaderChrome(assets, lo, TextFormat("Game #%ld", app.replay.id), P);
    if (!modalUp) {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mp, backRect))
            app.replay.pressedBack = true;
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (app.replay.pressedBack && CheckCollisionPointRec(mp, backRect)) {
                uiClick();
                app.replay.confirmExit.raise();
            }
            app.replay.pressedBack = false;
        }
    }

    // --- Bottom slider in the empty margin below the grid ---
    int gridBottom = lo.gridY + lo.gridH;
    int region   = std::max(1, sh - gridBottom);
    int labelCY  = gridBottom + (int)(region * 0.30);
    int sliderCY = gridBottom + (int)(region * 0.62);

    // "Score: X" label above the slider
    {
        int score = (n > 0) ? app.replay.data.rounds[(size_t)cur].roundIndex + 1 : 1;
        const char* lbl = TextFormat("Score: %d", score);
        int   lfs = std::max(18, std::min((int)std::lround(ppu * 0.42), 56));
        float lsp = std::max(1.0f, (float)lfs * 0.06f);
        Vector2 lsz = MeasureTextEx(GetFontDefault(), lbl, (float)lfs, lsp);
        drawShadowText(lbl, (sw - (int)lsz.x) / 2, labelCY - (int)lsz.y / 2, (float)lfs, lsp, P.text, P.shadow, 2, 2);
    }

    // Round scrubber: track + knob, prev/next arrows, Left/Right keys (input guarded while the exit
    // modal is up). A round change re-seeds the scene on the next render.
    if (drawRoundScrubber(assets, lo, sliderCY, n, app.replay.round, app.replay.pressedArrow,
                          app.replay.sliderDragging, !modalUp, P))
        app.replay.needsApply = true;

    // --- Exit confirmation -> back to History ---
    if (app.replay.confirmExit.open) {
        ModalResult res = drawConfirmModal(lo, { "Exit replay?", "Return to history." }, "Cancel", "Exit",
                                           app.pressedConfirmButton, app.replay.confirmExit.consumeClick, P);
        if (res == ModalResult::Confirm) exitReplay(app);
        else if (res == ModalResult::Cancel) app.replay.confirmExit.open = false;
    }
}

} // namespace ui
