#pragma once
#include "Vec2D.h"
#include "game.h"
#include <functional>
#include <raylib.h>

// Renderer is responsible for all drawing code previously in main.cpp.
// It holds a reference to the Game state and uses externally-provided
// transform lambdas to convert between view and window coordinates.
class Renderer {
public:
    Renderer(Game &g);

    // Provide transforms and layout info from main
    void setTransforms(std::function<Vec2D<int>(const Vec2D<double>&)> viewToWin,
                       std::function<Vec2D<double>(const Vec2D<int>&)> winToView,
                       double pxPerUnit,
                       double marginLeft,
                       double marginRight,
                       double marginTop,
                       double marginBottom);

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
    // each impact, in the current view->window transform. Used by the Debug page's path overlay.
    void drawTrajectory(const Path& path, Color color, float thickness);

    // Set constraints coming from main (min pull / min angle)
    void setAimConstraints(double minPull, double minAngle) { aimMinPull = minPull; aimMinAngle = minAngle; }

private:
    Game &game;
    std::function<Vec2D<int>(const Vec2D<double>&)> viewToWin;
    std::function<Vec2D<double>(const Vec2D<int>&)> winToView;
    double pxPerUnit = 1.0;
    double marginLeft = 0.0, marginRight = 0.0, marginTop = 0.0, marginBottom = 0.0;

    // Aim state
    bool isAiming = false;
    Vec2D<double> aimAnchor{0,0};
    Vec2D<double> mouseView{0,0};
    Vec2D<double> ballDir{0,1};

    // Visual defaults
    Color ballColor = WHITE;
    Color aimIndicatorColor = WHITE;

    // Aim visuals
    double aimMaxPull = 2.0;
    double aimMinPull = 0.8;
    double aimMinAngle = 0.045; // radians above horizontal (always overridden by main via setAimConstraints)
    int aimDotsCount = 15;
    double aimLenScale = 4.0;

    // Internal drawing helpers
    void drawBlocks();
    void drawAimIndicator();
    void drawBalls();
    void drawScore();
};
