#pragma once
// Immediate-mode UI "chrome" for Not Enough Balls: the main menu + confirm modal, the Game Over
// screen, the in-game HUD buttons, the Settings page, and the Customization placeholder. Each
// per-screen function draws AND handles its own input, self-guarding on app.screen. This is the
// only module besides main.cpp / renderer.cpp that includes raylib.
#include <raylib.h>
#include "app.h"   // App, Config, Layout

// Game textures, loaded by main() after InitWindow (the UI is their only user, so they live here).
struct Assets {
    Texture2D sprint{};    // assets/sprint.png
    Texture2D fast{};      // assets/fast_forward.png
    Texture2D hamburger{}; // assets/hamburger.png (in-game top-left menu button)
    Texture2D back{};      // assets/back.png (small back arrow, e.g. the History screen)
    Texture2D title{};     // assets/title.png
    Texture2D favorite{};  // assets/favorite.png (History row: pin to top)
    Texture2D del{};       // assets/delete.png   (History row: delete game)
    Texture2D exportIcon{};// assets/export.png   (History row: export game log). NOTE: `export` is a
                           // reserved C++ keyword, so the field can't be named `export`.
    Texture2D play{};      // assets/play.png    (Debug page: run the round's simulation)
    Texture2D pause{};     // assets/pause.png   (Debug page: hold the simulation)
    Texture2D forward{};   // assets/forward.png (Debug page: next round; triangle fallback if absent)
    Texture2D reverse{};   // assets/reverse.png (Debug page: previous round; triangle fallback if absent)
};

// Background palette (formerly locals in main()).
inline constexpr Color BACKGROUND_COLOR_1 = {32, 32, 32, 255}; // grid / menu fill
inline constexpr Color BACKGROUND_COLOR_2 = {38, 38, 38, 255}; // in-game margins

namespace ui {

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
void drawPlaceholder(App& app, const Assets& assets, const Layout& lo); // Customization only

// One scrolling Settings page (History-style scroll/drag/tap): speed & fast-forward tuning,
// effects/display toggles, data tools, and an Advanced section. Mutates Config directly — the
// settings ARE the tunable Config fields — persisting write-through via saveSettings(). See
// src/settings.h for the ranges table and the competitive-integrity scope rules.
void drawSettings(App& app, Config& cfg, const Assets& assets, const Layout& lo);

// Post-chrome overlays, drawn LAST every frame: the FPS readout (every screen) and the in-game
// engine-stats panel (balls / paths / FF factor), both Settings toggles. Draw-only — no input.
void drawOverlays(App& app, const Config& cfg, const Layout& lo);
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
