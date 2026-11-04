#pragma once
#include "Vec2D.h"
#include "game.h"
#include "theme.h"
#include <functional>

// Renderer owns every in-grid drawing call (blocks, balls, aim indicator, score, particles, the
// replay frame and the Debug trajectory overlay). It holds a reference to the Game state and uses an
// externally-provided transform to map view units to window pixels. This header is raylib-free;
// renderer.cpp owns the raylib include.
class Renderer {
public:
    // `theme`/`pal` are the color sources (block ramp + ramp mode from the theme; ball/aim/particle/
    // text/shadow roles from the palette). Stored as pointers: the referents are App members that
    // outlive every Renderer and are updated in place, so a theme change needs no rebuild.
    Renderer(Game &g, const Theme& theme, const Palette& pal);
    // Repoint the color sources (the Customization grid draws one shared preview Game through one
    // Renderer, re-themed per card). The referents must outlive the next draw call.
    void setTheme(const Theme& t, const Palette& p) { theme = &t; pal = &p; }

    // The view->window transform + scale for this frame (from Layout, or a scaled preview band).
    void setTransforms(std::function<Vec2D<int>(const Vec2D<double>&)> viewToWin, double pxPerUnit);

    // Update any input-driven renderer state (aiming)
    void updateAimState(bool isAiming, const Vec2D<double>& aimAnchor, const Vec2D<double>& mouseView, const Vec2D<double>& ballDir);

    // Perform the actual rendering (BeginDrawing()/EndDrawing() are handled by caller).
    // drawScoreText=false suppresses the centered score HUD — the Debug page shows the score in its
    // own data panel and the centered text would otherwise collide with the "Debug" title.
    void render(bool drawScoreText = true);

    // Draw a STATIC replay frame: blocks + the resting ball + the short aim ray only (no score
    // text, in-flight balls, particles, or spawn counter). The aim ray is shown iff a prior
    // updateAimState(true, ...) set an aiming direction (the round's fired direction).
    void renderReplay();

    // Draw a computed trajectory as a polyline (startPos -> each Collision impact) with a dot at
    // each impact, in the palette's `trajectory` role. Used by the Debug page's path overlay.
    void drawTrajectory(const Path& path, float thickness);

    // Set constraints coming from main (min pull / min angle)
    void setAimConstraints(double minPull, double minAngle) { aimMinPull = minPull; aimMinAngle = minAngle; }

private:
    Game &game;
    std::function<Vec2D<int>(const Vec2D<double>&)> viewToWin;
    double pxPerUnit = 1.0;

    // Aim state
    bool isAiming = false;
    Vec2D<double> aimAnchor{0,0};
    Vec2D<double> mouseView{0,0};
    Vec2D<double> ballDir{0,1};

    // Color sources (see the constructor)
    const Theme*   theme;
    const Palette* pal;

    // Aim visuals
    double aimMaxPull = 2.0;
    double aimMinPull = 0.8;
    double aimMinAngle = 0.045; // radians above horizontal (always overridden by main via setAimConstraints)
    int aimDotsCount = 15;
    double aimLenScale = 4.0;

    // Internal drawing helpers
    // The number on a block, in the theme's single block ink. `fadeA` is the row-shift fade alpha
    // (255 when static). Centered on (cx, cy).
    void drawBlockNumber(const char* text, int cx, int cy, int fontSize, unsigned char fadeA);
    void drawBlocks();
    void drawAimIndicator();
    void drawBalls();
    void drawScore();
};
