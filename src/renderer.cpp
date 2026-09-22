#include "renderer.h"
#include <raylib.h>
#include "theme_rl.h"   // rl(): Rgb8 -> Color; blockColor comes from theme.h
#include <string>
#include "coordinate_transform.h"
#include <algorithm>
#include <cmath>

namespace {
    // (Block colors live in theme.cpp now: blockColor() = rampColorAt(theme.blocks, rampT(...)),
    //  byte-identical to the GRADIENT/colorForBlock code that used to sit here — see tests/theme_audit.)
    // Aim-indicator dot radius in view units (see docs/reference/parameters.txt).
    constexpr double INDICATOR_DOT_RADIUS_UNITS = 0.11;

    // Compute a font size for numeric text to fit inside a square cell of size cellPx with padding.
    // Behavior:
    // - Height-driven: choose size to fit the available height (keeps height stable)
    // - Magnitude-driven width: estimate width from digit count and a max per-digit advance, not glyph-specific width
    // - Only shrink if the estimated width would overflow
    // - Apply a hard max cap as a fraction of the cell size
    inline int fitFontSizeInCell(const std::string& text, int cellPx, float paddingFrac = 0.02f, float maxFrac = 0.4f, float maxDigitAdvanceFrac = 0.62f) {
        if (text.empty() || cellPx <= 0) return 8;
        float pad = std::max(0.0f, std::min(0.45f, paddingFrac));
        float availPx = static_cast<float>(cellPx) * (1.0f - 2.0f * pad); // both width and height available

        // Cap the maximum font size relative to the cell
        float mx = std::max(0.2f, std::min(1.0f, maxFrac));
        int capPx = static_cast<int>(std::floor(static_cast<float>(cellPx) * mx));
        if (capPx < 8) capPx = 8;

        // Base size: fit height within available height, clamped by cap
        int baseSize = static_cast<int>(std::floor(availPx));
        if (baseSize > capPx) baseSize = capPx;
        if (baseSize < 8) baseSize = 8;

        // Magnitude-based width estimate: use digit count times a conservative max advance per digit
        int digits = 0;
        for (char ch : text) { if (ch >= '0' && ch <= '9') ++digits; }
        if (digits <= 0) digits = static_cast<int>(text.size());
        if (digits <= 0) digits = 1;

        // Estimated width for the given height (baseSize)
        float estDigitAdvance = std::max(0.4f, std::min(1.0f, maxDigitAdvanceFrac)) * static_cast<float>(baseSize);
        float estWidth = static_cast<float>(digits) * estDigitAdvance;

        if (estWidth <= availPx) return baseSize;
        float scaleW = availPx / estWidth;
        int fitted = static_cast<int>(std::floor(static_cast<float>(baseSize) * scaleW));
        if (fitted < 8) fitted = 8;
        return fitted;
    }
}

Renderer::Renderer(Game &g, const Theme& t, const Palette& p) : game(g), theme(&t), pal(&p) {}

void Renderer::setTransforms(std::function<Vec2D<int>(const Vec2D<double>&)> vtow,
                            std::function<Vec2D<double>(const Vec2D<int>&)> wtov,
                            double pxPerUnit_,
                            double marginLeft_, double marginRight_, double marginTop_, double marginBottom_) {
    viewToWin = vtow;
    winToView = wtov;
    pxPerUnit = pxPerUnit_;
    marginLeft = marginLeft_;
    marginRight = marginRight_;
    marginTop = marginTop_;
    marginBottom = marginBottom_;
}

void Renderer::updateAimState(bool isAiming_, const Vec2D<double>& aimAnchor_, const Vec2D<double>& mouseView_, const Vec2D<double>& ballDir_) {
    isAiming = isAiming_;
    aimAnchor = aimAnchor_;
    mouseView = mouseView_;
    ballDir = ballDir_;
}

void Renderer::render(bool drawScoreText) {
    // Draw background and grid fill handled by caller in main; draw layers inside grid here
    drawBlocks();
    drawAimIndicator();
    if (drawScoreText) drawScore();
    drawBalls();
}

void Renderer::renderReplay() {
    // Static frame for the replay viewer: the round's blocks plus the resting ball and the short
    // aim ray (both from drawAimIndicator). No score text, in-flight balls, particles, or counter.
    drawBlocks();
    drawAimIndicator();
}

void Renderer::drawTrajectory(const Path& path, Color color, float thickness) {
    // Polyline from the launch point through each reflected impact, plus a dot at each impact so
    // corner/edge hits are easy to spot. Empty path (unfired round) => nothing drawn.
    Vec2D<int> prev = viewToWin(path.startPos);
    for (const Collision& c : path.collisions) {
        Vec2D<int> cur = viewToWin(c.pos);
        DrawLineEx({ (float)prev.x, (float)prev.y }, { (float)cur.x, (float)cur.y }, thickness, color);
        DrawCircle(cur.x, cur.y, std::max(2.0f, thickness * 1.3f), color);
        prev = cur;
    }
}

void Renderer::drawScore() {
    // Draw the current score centered; scale with pxPerUnit and shift with grid top when centered
    const double cellPx = game.getBlockWidth() * pxPerUnit;
    int fontSize = static_cast<int>(std::round(cellPx * 1.0)); // scale similar to other texts
    if (fontSize < 16) fontSize = 16;
    const std::string scoreText = TextFormat("%d", game.getScore());
    Vector2 size = MeasureTextEx(GetFontDefault(), scoreText.c_str(), static_cast<float>(fontSize), 1.0f);

    // Horizontal center: use view center
    Vec2D<int> centerWin = viewToWin(Vec2D<double>(static_cast<double>(game.getGridDim().x) * 0.5, 0.0));
    int x = centerWin.x - static_cast<int>(std::round(size.x * 0.5f));

    // Vertical position: center between window top and the current grid top, so it shifts down with board when needed
    int gridTopY = viewToWin(Vec2D<double>(0.0, static_cast<double>(game.getGridDim().y))).y;
    int y = static_cast<int>(std::round((gridTopY) * 0.5 - size.y * 0.5));

    // Shadow + text for legibility
    DrawText(scoreText.c_str(), x + 2, y + 2, fontSize, rl(pal->shadow));
    DrawText(scoreText.c_str(), x, y, fontSize, rl(pal->text));
}

void Renderer::drawBlockNumber(const char* text, int cx, int cy, int fontSize, unsigned char fadeA) {
    Vector2 textSize = MeasureTextEx(GetFontDefault(), text, static_cast<float>(fontSize), 1.0f);
    int textX = cx - static_cast<int>(std::round(textSize.x * 0.5f));
    int textY = cy - static_cast<int>(std::round(textSize.y * 0.5f));
    Color ink = rl(pal->blockText);
    ink.a = fadeA;
    DrawText(text, textX, textY, fontSize, ink);
}

void Renderer::drawBlocks() {
    Vec2D<int> gridDim = game.getGridDim();
    const int cols = gridDim.x;
    const int rows = gridDim.y;
    const int cellWindowWidth = static_cast<int>(std::round(game.getBlockWidth() * pxPerUnit));

    const bool anim = game.isRowShiftAnimating();
    const double alpha = anim ? game.getRowShiftAlpha() : 1.0;

    if (!anim) {
        // Static draw
        for (int gx = 0; gx < cols; ++gx) {
            for (int gy = 0; gy < rows; ++gy) {
                unsigned int value = game.getBlock(gx, gy);
                if (value == 0) continue;
                Vec2D<int> cellWindowPos = viewToWin({ gx + 0.5, gy + 0.5 });
                const Rgb8 fill = blockColor(*theme, value, game.getScore());
                Color c = rl(fill);
                DrawRectangle(
                    cellWindowPos.x - cellWindowWidth / 2,
                    cellWindowPos.y - cellWindowWidth / 2,
                    cellWindowWidth,
                    cellWindowWidth,
                    c
                );
                const char* text = TextFormat("%u", value);
                drawBlockNumber(text, cellWindowPos.x, cellWindowPos.y, fitFontSizeInCell(text, cellWindowWidth), 255);
            }
        }
        return;
    }

    // Animated draw: interpolate previous state sliding down and next state sliding into place
    const auto& prev = game.getBlocksPrevAnim();
    const auto& next = game.getBlocksNextAnim();
    // Both the block rect and its number share one fade alpha per state (outgoing / incoming).
    const unsigned char aPrev = static_cast<unsigned char>(std::round(255.0 * (1.0 - alpha)));
    const unsigned char aNext = static_cast<unsigned char>(std::round(255.0 * alpha));

    // Previous state sliding down by alpha rows
    for (int gx = 0; gx < cols; ++gx) {
        for (int gy = 0; gy < rows; ++gy) {
            unsigned int value = prev[gy * cols + gx];
            if (value == 0) continue;
            Vec2D<double> center = { static_cast<double>(gx) + 0.5, static_cast<double>(gy) + 0.5 - alpha };
            // Skip if fully below grid
            if (center.y < -0.5) continue;
            Vec2D<int> cellWindowPos = viewToWin(center);
            const Rgb8 fill = blockColor(*theme, value, game.getScore());
            Color c = rl(fill);
            c.a = aPrev; // match fading
            DrawRectangle(
                cellWindowPos.x - cellWindowWidth / 2,
                cellWindowPos.y - cellWindowWidth / 2,
                cellWindowWidth,
                cellWindowWidth,
                c
            );
            const char* text = TextFormat("%u", value);
            drawBlockNumber(text, cellWindowPos.x, cellWindowPos.y, fitFontSizeInCell(text, cellWindowWidth), aPrev);
        }
    }

    // Next state sliding from above into position (one row above at start)
    for (int gx = 0; gx < cols; ++gx) {
        for (int gy = 0; gy < rows; ++gy) {
            unsigned int value = next[gy * cols + gx];
            if (value == 0) continue;
            Vec2D<double> center = { static_cast<double>(gx) + 0.5, static_cast<double>(gy) + 0.5 + (1.0 - alpha) };
            // Optionally skip if far above view
            if (center.y > static_cast<double>(rows) + 0.5) continue;
            Vec2D<int> cellWindowPos = viewToWin(center);
            const Rgb8 fill = blockColor(*theme, value, game.getScore());
            Color c = rl(fill);
            c.a = aNext; // match fading
            DrawRectangle(
                cellWindowPos.x - cellWindowWidth / 2,
                cellWindowPos.y - cellWindowWidth / 2,
                cellWindowWidth,
                cellWindowWidth,
                c
            );
            const char* text = TextFormat("%u", value);
            drawBlockNumber(text, cellWindowPos.x, cellWindowPos.y, fitFontSizeInCell(text, cellWindowWidth), aNext);
        }
    }
}

void Renderer::drawAimIndicator() {
    Vec2D<double> startPos = game.getBallStartPos();

    // Draw start-position indicator(s):
    // - If a volley is in progress, always draw the original volley origin indicator
    // - If the volley has moved the start this volley, also draw an indicator at the new startPos
    // - If no volley in progress, draw a single indicator at current startPos
    // Show original volley origin only while volley is actively firing (has pending spawns)
    if (game.isVolleyInProgress() && game.hasPendingSpawns()) {
        Vec2D<double> origin = game.getVolleyOriginStartPos();
        Vec2D<int> originWin = viewToWin(origin);
        DrawCircle(originWin.x, originWin.y, static_cast<float>(game.getBallRadius()*pxPerUnit), rl(pal->ball));
    }

    // Draw the current startPos if either no volley is in progress, or the volley has already moved the start
    if (!game.isVolleyInProgress() || game.hasMovedStartThisVolley()) {
        Vec2D<int> curWin = viewToWin(startPos);
        DrawCircle(curWin.x, curWin.y, static_cast<float>(game.getBallRadius()*pxPerUnit), rl(pal->ball));
    }

    if (isAiming) {
        Vec2D<double> dir = ballDir;
        dir.normalize();
        double r = game.getBallRadius();

        Vec2D<double> pull = mouseView - aimAnchor;
        double pullLen = pull.length();
        double visualLen = std::min(aimMaxPull, pullLen) * aimLenScale;
        if (pullLen >= aimMinPull) {
            // compute shot direction and angle from horizontal; don't render indicator if angle below threshold
            Vec2D<double> newDir = aimAnchor - mouseView;
            if (newDir.length() > 1e-9) {
                // don't show indicator for downward shots
                if (newDir.y <= 0.0) return;
                newDir.normalize();
                double angleFromHorizontal = std::atan2(std::abs(newDir.y), std::abs(newDir.x));
                if (angleFromHorizontal < aimMinAngle) return; // skip drawing aim indicator entirely
            }
            double spacing = (aimDotsCount > 0) ? (visualLen / static_cast<double>(aimDotsCount)) : 0.0;
            double minSpacing = 0.05;
            float indicatorScale = pullLen/std::max(aimMaxPull, pullLen);
            if (spacing < minSpacing) spacing = minSpacing;
            float dotPx = static_cast<float>(std::max(1.0, indicatorScale * pxPerUnit * INDICATOR_DOT_RADIUS_UNITS));
            for (int i = 1; i <= aimDotsCount; ++i) {
                double frac = static_cast<double>(i) / static_cast<double>(aimDotsCount);
                double distFromCenter = r + frac * visualLen;
                Vec2D<double> dotPos = startPos + dir * distFromCenter;
                Vec2D<int> dotWin = viewToWin(dotPos);
                DrawCircle(dotWin.x, dotWin.y, dotPx, rl(pal->aimDots));
            }
        }
    }
}

void Renderer::drawBalls() {
    // Active balls
    for (const Ball &b : game.getActiveBalls()) {
        Vec2D<double> pos = b.position();
        Vec2D<int> pwin = viewToWin(pos);
        DrawCircle(pwin.x, pwin.y, static_cast<float>(game.getBallRadius() * pxPerUnit), rl(pal->ball));
    }

    // Docked first-ground-hit ball (stays visible at docked position during volley)
    if (game.hasDockedBall()) {
        Vec2D<int> pwin = viewToWin(game.getDockedBallPos());
        DrawCircle(pwin.x, pwin.y, static_cast<float>(game.getBallRadius() * pxPerUnit), rl(pal->ball));
    }

    // Returning animations for later balls
    for (const auto &rb : game.getReturningBalls()) {
        Vec2D<int> pwin = viewToWin(rb.pos);
        DrawCircle(pwin.x, pwin.y, static_cast<float>(game.getBallRadius() * pxPerUnit), rl(pal->ball));
    }

    // Block-break particles
    if (!game.getParticles().empty()) {
        for (const auto &p : game.getParticles()) {
            Vec2D<int> w = viewToWin(p.pos);
            int half = static_cast<int>(std::round(p.size * pxPerUnit));
            unsigned char a = static_cast<unsigned char>(std::max(0.0, std::min(1.0, p.life / p.lifeMax)) * 255.0);
            Color c = rl(pal->particle);
            c.a = a;
            DrawRectangle(w.x - half, w.y - half, 2 * half, 2 * half, c);
        }
    }

    // Remaining-to-fire counter: draw last so it stays on top
    {
        bool drawCounter = false;
        int value = 0;
        if (game.isVolleyInProgress()) {
            if (game.hasPendingSpawns()) {
                drawCounter = true;
                value = game.getPendingSpawnCount();
            }
        } else {
            // Between volleys: show the next volley size (score)
            drawCounter = true;
            value = game.getScore();
        }

        if (drawCounter && value > 0) {
            // Anchor rule:
            // - During a volley: always use the original volley origin so the text doesn't drift to the first docked ball
            // - Between volleys: use the current start position (which reflects the last docked location)
            Vec2D<double> anchorView = game.isVolleyInProgress()
                ? game.getVolleyOriginStartPos()
                : game.getBallStartPos();
            Vec2D<int> anchorWin = viewToWin(anchorView);
            const char* text = TextFormat("%d", value);
            int fontSize = static_cast<int>(std::round(game.getBlockWidth() * pxPerUnit * 0.35));
            Vector2 size = MeasureTextEx(GetFontDefault(), text, static_cast<float>(fontSize), 1.0f);
            int textX = anchorWin.x - static_cast<int>(std::round(size.x * 0.5f));
            int textY = anchorWin.y - static_cast<int>(std::round(game.getBallRadius() * pxPerUnit)) - static_cast<int>(std::round(size.y)) - 4;
            // Shadow for legibility
            DrawText(text, textX + 1, textY + 1, fontSize, rl(pal->shadow));
            DrawText(text, textX, textY, fontSize, rl(pal->text));
        }
    }
}
