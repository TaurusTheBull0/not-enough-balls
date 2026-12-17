#pragma once
// Immediate-mode UI "chrome" for Not Enough Balls: the public surface main.cpp drives, one draw function
// per screen plus the overlays and the Assets loader. Each per-screen function draws AND handles its
// own input, self-guarding on app.screen. The implementations are one file per page — ui_menu.cpp,
// ui_history.cpp (History + Replay), ui_debug.cpp, ui_settings.cpp, ui_overlays.cpp, ui_hub.cpp,
// ui_editor.cpp — over the shared widgets in ui_widgets.cpp (declared in ui_internal.h). Together
// with main.cpp / renderer.cpp / sound.cpp these are the only raylib includers.
#include <raylib.h>
#include "app.h"   // App, Config, Layout

// The main-menu title mark as textures (white on alpha, like the icons). It has no image file: the
// menu rasterizes the outlines in title_mark.h at the exact pixel size it draws them, again when a
// window resize changes that size, and the lower line again for every frame of its swell.
struct TitleTextures {
    int frameH = 0;            // the frame height these were rasterized for (0: not built yet)
    Texture2D upper{};         // the upper line and the fixed first ball
    Texture2D lower{};         // "Balls", updated in place while it swells
    Texture2D ball{};          // the bouncing ball, at rest
    int upperX = 0, upperY = 0, lowerX = 0, lowerY = 0, ballX = 0, ballY = 0; // top-lefts inside the frame, px
    double lowerScale = 0.0;   // the scale `lower` currently holds
};

// Game textures, loaded by main() after InitWindow (the UI is their only user, so they live here).
// Every chrome icon is PURE WHITE on alpha, so the tint passed to DrawTexturePro IS the displayed
// color (the palette's icon* roles).
struct Assets {
    Texture2D sprint{};    // assets/sprint.png
    Texture2D fast{};      // assets/fast_forward.png
    Texture2D hamburger{}; // assets/hamburger.png (in-game top-left menu button)
    Texture2D back{};      // assets/back.png (small back arrow, e.g. the History screen)
    mutable TitleTextures title; // a size-keyed cache the menu fills while drawing, hence mutable
    Texture2D favorite{};  // assets/favorite.png (History row: pin to top)
    Texture2D del{};       // assets/delete.png   (History row: delete game)
    Texture2D exportIcon{};// assets/export.png   (History row: export game log). NOTE: `export` is a
                           // reserved C++ keyword, so the field can't be named `export`.
    Texture2D play{};      // assets/play.png    (Debug page: run the round's simulation)
    Texture2D pause{};     // assets/pause.png   (Debug page: hold the simulation)
    Texture2D forward{};   // assets/forward.png (Debug page: next round; triangle fallback if absent)
    Texture2D reverse{};   // assets/reverse.png (Debug page: previous round; triangle fallback if absent)
    // Customization hub / Theme Editor controls. Each falls back to a labeled text button while its PNG
    // is absent (id == 0), so the pages work before the art exists.
    Texture2D importIcon{};// assets/import.png    (hub header: import a theme file)
    Texture2D grid{};      // assets/grid.png      (hub header: switch to the card grid)
    Texture2D list{};      // assets/list.png      (hub header: switch to the compact list)
    Texture2D edit{};      // assets/edit.png      (hub row/card: open the editor)
    Texture2D copy{};      // assets/copy.png      (hub row/card: edit a copy of the theme)
    Texture2D save{};      // assets/save.png      (editor header: save)
    Texture2D reset{};     // assets/reset.png     (editor: restore the Default ramp stops)
};

// (The background colors formerly hard-coded here are palette roles now: app.pal.bg / bgMargin.)

namespace ui {

// Load / free every texture in `Assets` (one list, shared by main() and tests/ui_smoke.cpp so they can
// never drift). Icons are mipmapped + trilinear: they are 256 px PNGs drawn at 20-60 px, and raylib's
// default POINT filter with no mipmaps makes that downscale alias badly. A missing file leaves id 0 and
// every call site falls back. Needs the GL context: call after InitWindow, free before CloseWindow.
void loadAssets(Assets& a);
void unloadAssets(Assets& a);

// --- shared widgets (collapse the previously-duplicated drawing) ---

// Draw `text` with a drop shadow: the shadow at (x+dx, y+dy), then the text at (x, y).
void drawShadowText(const char* text, int x, int y, float fontSize, float spacing,
                    Color fg, Color shadow, int dx, int dy);

// Draw a rounded button: a filled rounded rect `bg` with `label` centered in `fg`. The caller
// owns the press-highlight choice and the press/release latch (so latch semantics stay per-control).
void drawRoundedButton(Rectangle r, const char* label, Color bg, Color fg,
                       float roundness = 0.5f, float fontFrac = 0.5f);

// --- per-screen draw + input (each returns immediately unless its screen is active) ---
void drawGameOver(App& app, const Layout& lo);
void drawSpeedButtons(App& app, const Config& cfg, const Assets& assets, const Layout& lo);
void drawInGameBackButton(App& app, const Config& cfg, const Assets& assets, const Layout& lo);
void drawMainMenu(App& app, const Config& cfg, const Assets& assets, const Layout& lo);
// Customization hub (Screen::Customization): the themes list — tap to select, Edit / Duplicate,
// export, delete, plus a pinned "New theme" — and the Theme Editor page (Screen::ThemeEditor) it
// opens (src/ui_hub.cpp and src/ui_editor.cpp). They take Config& because the active theme id is a setting.
void drawCustomization(App& app, Config& cfg, const Assets& assets, const Layout& lo);
void drawThemeEditor(App& app, Config& cfg, const Assets& assets, const Layout& lo);

// One scrolling Settings page (History-style scroll/drag/tap): speed & fast-forward tuning,
// effects/display toggles, data tools, and an Advanced section. Mutates Config directly — the
// settings ARE the tunable Config fields — persisting write-through via saveSettings(). See
// src/settings.h for the ranges table and the competitive-integrity scope rules.
void drawSettings(App& app, Config& cfg, const Assets& assets, const Layout& lo);

// Post-chrome overlays, drawn LAST every frame: the FPS readout (every screen) and the in-game
// engine-stats panel (balls / paths / FF factor), both Settings toggles. Draw-only — no input.
void drawOverlays(App& app, const Config& cfg, const Layout& lo);

// Push the settings that act beyond their Config field: the active theme (cfg.themeId -> app.theme/pal,
// in place), the frame cap (SetTargetFPS), the live game's effects tuning (applyGameTuning) and the
// mixer volume. Startup (right after loadSettings, before any Renderer exists) and Settings -> Reset
// all both go through here.
void applySettingsSideEffects(App& app, const Config& cfg);
// Scrollable, sortable list of every finished game (data/history.jsonl): Ended At + Score columns,
// small back.png top-left, best score top-right. Sort state is remembered for the app session.
void drawHistory(App& app, const Config& cfg, const Assets& assets, const Layout& lo);

// Replay viewer chrome over the static scene rendered by main: small back.png (top-left, opens the
// exit confirm), "Score: X" label, and a discrete round slider with arrow buttons at the bottom.
void drawReplay(App& app, const Config& cfg, const Assets& assets, const Layout& lo);

// Desktop-only Debug page: scrub/play a game loaded from cfg.debugSourcePath (an exported log), with
// the full computed trajectory overlaid and a play/pause transport that runs the real physics.
void drawDebug(App& app, const Config& cfg, const Assets& assets, const Layout& lo);

} // namespace ui
