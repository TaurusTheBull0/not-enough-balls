#include <cmath>
#include <utility>
#include <vector>
#include <limits>
#include <set>
#include "Vec2D.h"
#include "physics.h"
#include <algorithm>


// Helper sign function
inline int sign(double x) { return (x > 0) - (x < 0); }

// Symbol legend (kept terse to match the math derivation and the Python
// prototype in docs/reference/collision_prototype.py):
//   P = ball position       U = ball direction (unit)   C = block center
//   w = block side length    r = ball radius
// Returns false when the block is behind the ball or off its line. The body
// splits into three regimes -- vertical (U.x==0), horizontal (U.y==0) and the
// general slope case -- each handling flat-edge hits (reflect one component)
// and rounded-corner hits (a circle-vs-corner quadratic).
bool ballBlockCollision(
    const Vec2D<double>& P,
    const Vec2D<double>& U,
    const Vec2D<double>& C,
    double w,
    double r,
    double& hitTime,
    Vec2D<double>& hitPos,
    Vec2D<double>& hitDir
) {
    // default outputs
    hitPos = Vec2D<double>(0,0);
    hitDir = Vec2D<double>(0,0);
    hitTime = 0.0;

    // Return if block is behind ball (use normalized direction). Reject only
    // when the ball's DISC lies wholly beyond the block's expanded extent
    // (w/2 + r) on an axis it is moving away along -- only then is future
    // contact impossible. Rejecting on the bare half-width here wrongly culled
    // grazing corner hits from the r-wide band beside a face: a ball sliding
    // nearly parallel to a face, drifting slightly away from it, phased
    // straight through the block's corner.
    const double h = w / 2 + r;
    if ((P.y <= C.y - h && U.y < 0) ||
        (P.x <= C.x - h && U.x < 0) ||
        (P.y >= C.y + h && U.y > 0) ||
        (P.x >= C.x + h && U.x > 0)) {
        return false;
    }

    if (U.x == 0) { // Trivial vertical trajectory
        if (std::abs(P.x - C.x) < w / 2 + r) {
            if (P.y < C.y) {
                if (U.y <= 0) return false; // below the block moving away: no contact
                if (P.x - C.x > w / 2) { // c1
                    double a = (P.x - (C.x + w / 2)) / r;
                    hitPos = Vec2D<double>(P.x, (C.y - w / 2) - std::sqrt(r * r - (P.x - (C.x + w / 2)) * (P.x - (C.x + w / 2))));
                    hitDir = Vec2D<double>(2 * a * std::sqrt(1 - a * a), 2 * a * a - 1);
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
                else if (P.x - C.x < -w / 2) { // c2
                    double a = (P.x - (C.x - w / 2)) / r;
                    hitPos = Vec2D<double>(P.x, (C.y - w / 2) - std::sqrt(r * r - (P.x - (C.x - w / 2)) * (P.x - (C.x - w / 2))));
                    hitDir = Vec2D<double>(2 * a * std::sqrt(1 - a * a), 2 * a * a - 1);
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
                else { // e1
                    hitPos = Vec2D<double>(P.x, C.y - w / 2 - r);
                    hitDir = Vec2D<double>(0, -1);
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
            }
            else {
                if (U.y >= 0) return false; // above the block moving away: no contact
                if (P.x - C.x < -w / 2) { // c3
                    double a = (P.x - (C.x - w / 2)) / r;
                    hitPos = Vec2D<double>(P.x, (C.y + w / 2) + std::sqrt(r * r - (P.x - (C.x - w / 2)) * (P.x - (C.x - w / 2))));
                    hitDir = Vec2D<double>(2 * a * std::sqrt(1 - a * a), 1 - 2 * a * a);
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
                else if (P.x - C.x > w / 2) { // c4
                    double a = (P.x - (C.x + w / 2)) / r;
                    hitPos = Vec2D<double>(P.x, (C.y + w / 2) + std::sqrt(r * r - (P.x - (C.x + w / 2)) * (P.x - (C.x + w / 2))));
                    hitDir = Vec2D<double>(2 * a * std::sqrt(1 - a * a), 1 - 2 * a * a);
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
                else { // e3
                    hitPos = Vec2D<double>(P.x, C.y + w / 2 + r);
                    hitDir = Vec2D<double>(0, 1);
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
            }
        }
    }
    else if (U.y == 0) { // Trivial horizontal trajectory
        if (std::abs(P.y - C.y) < w / 2 + r) {
            if (P.x > C.x) {
                if (U.x >= 0) return false; // right of the block moving away: no contact
                if (P.y - C.y < -w / 2) { // c1
                    double a = (P.y - (C.y - w / 2)) / r;
                    hitPos = Vec2D<double>((C.x + w / 2) + std::sqrt(r * r - (P.y - (C.y - w / 2)) * (P.y - (C.y - w / 2))), P.y);
                    hitDir = Vec2D<double>(1 - 2 * a * a, 2 * a * std::sqrt(1 - a * a));
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
                else if (P.y - C.y > w / 2) { // c4
                    double a = (P.y - (C.y + w / 2)) / r;
                    hitPos = Vec2D<double>((C.x + w / 2) + std::sqrt(r * r - (P.y - (C.y + w / 2)) * (P.y - (C.y + w / 2))), P.y);
                    hitDir = Vec2D<double>(1 - 2 * a * a, 2 * a * std::sqrt(1 - a * a));
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
                else { // e4
                    hitPos = Vec2D<double>(C.x + w / 2 + r, P.y);
                    hitDir = Vec2D<double>(1, 0);
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
            }
            else {
                if (U.x <= 0) return false; // left of the block moving away: no contact
                if (P.y - C.y < -w / 2) { // c2
                    double a = (P.y - (C.y - w / 2)) / r;
                    hitPos = Vec2D<double>((C.x - w / 2) - std::sqrt(r * r - (P.y - (C.y - w / 2)) * (P.y - (C.y - w / 2))), P.y);
                    hitDir = Vec2D<double>(2 * a * a - 1, 2 * a * std::sqrt(1 - a * a));
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
                else if (P.y - C.y > w / 2) { // c3
                    double a = (P.y - (C.y + w / 2)) / r;
                    hitPos = Vec2D<double>((C.x - w / 2) - std::sqrt(r * r - (P.y - (C.y + w / 2)) * (P.y - (C.y + w / 2))), P.y);
                    hitDir = Vec2D<double>(2 * a * a - 1, 2 * a * std::sqrt(1 - a * a));
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
                else { // e2
                    hitPos = Vec2D<double>(C.x - w / 2 - r, P.y);
                    hitDir = Vec2D<double>(-1, 0);
                    hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                    return true;
                }
            }
        }
    }
    else { // Non-trivial trajectory
        double m = U.y / U.x;
        // Check Edges
        double top_y = C.y - w / 2 - r;
        double left_x = C.x - w / 2 - r;
        double bottom_y = C.y + w / 2 + r;
        double right_x = C.x + w / 2 + r;
        if (P.y < top_y) {  // e1 is not backface
            double x = P.x + (top_y - P.y) / m;
            if (std::abs(x - C.x) < w / 2) {  // e1 collision
                hitPos = Vec2D<double>(x, top_y);
                hitDir = Vec2D<double>(U.x, -U.y);
                hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                return true;
            }
        }
        if (P.x < left_x) {  // e2 is not backface
            double y = P.y + (left_x - P.x) * m;
            if (std::abs(y - C.y) < w / 2) {  // e4 collision
                hitPos = Vec2D<double>(left_x, y);
                hitDir = Vec2D<double>(-U.x, U.y);
                hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                return true;
            }
        }
        if (P.y > bottom_y) {  // e3 is not backface
            double x = P.x + (bottom_y - P.y) / m;
            if (std::abs(x - C.x) < w / 2) {  // e3 collision
                hitPos = Vec2D<double>(x, bottom_y);
                hitDir = Vec2D<double>(U.x, -U.y);
                hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                return true;
            }
        }
        if (P.x > right_x) {  // e4 is not backface
            double y = P.y + (right_x - P.x) * m;
            if (std::abs(y - C.y) < w / 2) {  // e4 collision
                hitPos = Vec2D<double>(right_x, y);
                hitDir = Vec2D<double>(-U.x, U.y);
                hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
                return true;
            }
        }
        // Check Corners
        bool c1_checked = false;
        bool c2_checked = false;
        bool c3_checked = false;
        bool c4_checked = false;
        // Reflect off a rounded corner by intersecting the shot RAY with the circle
        // of radius r about the corner, parameterised by distance t along the unit
        // direction U:  |(P - corner) + t*U|^2 = r^2  =>
        //   t^2 + 2(D.U) t + (|D|^2 - r^2) = 0,   D = P - corner.
        // Only an ENTERING contact counts: from outside the circle that is the
        // smaller root, and it must lie ahead (t >= 0). The EXITING root is never
        // a collision -- accepting it (the old "fall back to tFar" did) re-reflects
        // a ball resting exactly ON the circle right after a corner bounce, kicking
        // it back INTO the block. A ball already overlapping the circle (boundary
        // states, adjacent-block corner overlap) bounces immediately at t=0 if
        // approaching the corner, and is left alone if separating. This replaces
        // the previous x-space closed form, which (a) selected the root by
        // sign(U.x) -- ill-conditioned for near-vertical shots, so a corner graze
        // could pick the FAR contact and reflect the ball back through the block --
        // and (b) used an unguarded sqrt(r*r - a*a) that could go NaN on grazing
        // hits. Working in distance space has no m = U.y/U.x blow-up and no
        // corner-arc sqrt at all.
        auto check_corner = [&](double bx, double by, bool /*invert*/, bool& checked) -> bool {
            Vec2D<double> D(P.x - bx, P.y - by);
            double dDotU = D.x*U.x + D.y*U.y;
            double d2 = D.x*D.x + D.y*D.y;
            double disc = dDotU*dDotU - d2 + r*r;
            if (disc < 0.0) return false;                  // ray misses the corner circle
            double t;
            if (d2 >= r*r) {                               // outside (or exactly on) the circle
                t = -dDotU - std::sqrt(disc);              // entering intersection only
                if (t < 0.0) return false;                 // entry behind ball (incl. on-circle separating)
            } else {                                       // already overlapping the circle
                if (dDotU >= 0.0) return false;            // separating: let it escape, no bounce
                t = 0.0;                                   // approaching: bounce right here
            }
            Vec2D<double> contact(P.x + U.x*t, P.y + U.y*t);
            // Outward normal at contact (corner -> ball center); reflect U about it.
            Vec2D<double> n(contact.x - bx, contact.y - by);
            double nlen = std::hypot(n.x, n.y);
            if (nlen <= 0.0) return false;                 // degenerate: center on the corner
            n.x /= nlen; n.y /= nlen;
            double uDotN = U.x*n.x + U.y*n.y;
            if (uDotN >= 0.0) return false;                // exact tangent graze: no bounce
            hitPos = contact;
            hitDir = Vec2D<double>(U.x - 2.0*uDotN*n.x, U.y - 2.0*uDotN*n.y);
            hitTime = std::hypot(hitPos.x - P.x, hitPos.y - P.y);
            checked = true;
            return true;
        };
        if (P.y <= C.y - w/2 && P.x >= C.x + w/2) { // c1
            if (check_corner(C.x + w/2, C.y - w/2, false, c1_checked)) return true;
        }
        if (P.y <= C.y - w/2 && P.x <= C.x - w/2) { // c2
            if (check_corner(C.x - w/2, C.y - w/2, false, c2_checked)) return true;
        }
        if (P.y >= C.y + w/2 && P.x <= C.x - w/2) { // c3
            if (check_corner(C.x - w/2, C.y + w/2, true, c3_checked)) return true;
        }
        if (P.y >= C.y + w/2 && P.x >= C.x + w/2) { // c4
            if (check_corner(C.x + w/2, C.y + w/2, true, c4_checked)) return true;
        }
        // Fallback corner checks
        if (!c1_checked && (P.y < C.y - w/2 - r || P.x > C.x + w/2 + r)) { if (check_corner(C.x + w/2, C.y - w/2, false, c1_checked)) return true; }
        if (!c2_checked && (P.y < C.y - w/2 - r || P.x < C.x - w/2 - r)) { if (check_corner(C.x - w/2, C.y - w/2, false, c2_checked)) return true; }
        if (!c3_checked && (P.y > C.y + w/2 + r || P.x < C.x - w/2 - r)) { if (check_corner(C.x - w/2, C.y + w/2, true, c3_checked)) return true; }
        if (!c4_checked && (P.y > C.y + w/2 + r || P.x > C.x + w/2 + r)) { if (check_corner(C.x + w/2, C.y + w/2, true, c4_checked)) return true; }
    }
    return false;
}

// Helper: init DDA components for one axis
static void initDdaAxis(double p, double dir, int& step, double& tDelta, double& tMax) {
    if (dir == 0.0) {
        step = 0;
        tDelta = std::numeric_limits<double>::infinity();
        tMax = std::numeric_limits<double>::infinity();
        return;
    }
    if (dir > 0) {
        step = 1;
        tDelta = 1.0 / dir;
        tMax = (std::ceil(p) - p) / dir;
    } else {
        step = -1;
        tDelta = -1.0 / dir;
        tMax = (p - std::floor(p)) / -dir;
    }
}

bool firstBlockHit(
    const Vec2D<double>& ballPos,
    const Vec2D<double>& ballDir,
    double ballRadius,
    const unsigned int* blocks,
    const Vec2D<int>& gridDim,
    double blockWidth,
    Collision & outCollision
) {
    // Normalize direction and prepare DDA using the normalized ray (so t = distance)
    Vec2D<double> U = ballDir;
    if (U.length() == 0.0) return false;
    U.normalize();

    // Precompute earliest wall intersection along the normalized ray so we can
    // compare any block hits against it and return whichever is first.
    double tWallHit = std::numeric_limits<double>::infinity();
    int wallHitId = -1; // 0=left,1=right,2=top,3=bottom
    Vec2D<double> wallHitPos(0,0);
    Vec2D<double> wallHitDir(0,0);

    // Left wall (x = 0 + r)
    double leftX = 0.0 + ballRadius;
    if (U.x < 0) {
        double t = (leftX - ballPos.x) / U.x; // U.x negative
        if (t >= 0) {
            double y = ballPos.y + U.y * t;
            if (y >= 0.0 && y <= static_cast<double>(gridDim.y)) {
                if (t < tWallHit) { tWallHit = t; wallHitPos = Vec2D<double>(leftX, y); wallHitDir = Vec2D<double>(-U.x, U.y); wallHitId = 0; }
            }
        }
    }
    // Right wall (x = gridDim.x - r)
    double rightX = static_cast<double>(gridDim.x) - ballRadius;
    if (U.x > 0) {
        double t = (rightX - ballPos.x) / U.x;
        if (t >= 0) {
            double y = ballPos.y + U.y * t;
            if (y >= 0.0 && y <= static_cast<double>(gridDim.y)) {
                if (t < tWallHit) { tWallHit = t; wallHitPos = Vec2D<double>(rightX, y); wallHitDir = Vec2D<double>(-U.x, U.y); wallHitId = 1; }
            }
        }
    }
    // Top wall (y = gridDim.y - r)
    double topY = static_cast<double>(gridDim.y) - ballRadius;
    if (U.y > 0) {
        double t = (topY - ballPos.y) / U.y; // U.y positive
        if (t >= 0) {
            double x = ballPos.x + U.x * t;
            if (x >= 0.0 && x <= static_cast<double>(gridDim.x)) {
                if (t < tWallHit) { tWallHit = t; wallHitPos = Vec2D<double>(x, topY); wallHitDir = Vec2D<double>(U.x, -U.y); wallHitId = 2; }
            }
        }
    }
    // Bottom wall (y = 0 + r)
    double bottomY = 0.0 + ballRadius;
    if (U.y < 0) {
        double t = (bottomY - ballPos.y) / U.y; // U.y negative
        if (t >= 0) {
            double x = ballPos.x + U.x * t;
            if (x >= 0.0 && x <= static_cast<double>(gridDim.x)) {
                if (t < tWallHit) { tWallHit = t; wallHitPos = Vec2D<double>(x, bottomY); wallHitDir = Vec2D<double>(U.x, -U.y); wallHitId = 3; }
            }
        }
    }

    // Starting cell
    Vec2D<int> cell(static_cast<int>(std::floor(ballPos.x)), static_cast<int>(std::floor(ballPos.y)));

    int stepX, stepY;
    double tDeltaX, tDeltaY, tMaxX, tMaxY;
    initDdaAxis(ballPos.x, U.x, stepX, tDeltaX, tMaxX);
    initDdaAxis(ballPos.y, U.y, stepY, tDeltaY, tMaxY);

    auto insideGrid = [&](int cx, int cy) -> bool {
        return cx >= 0 && cy >= 0 && cx < gridDim.x && cy < gridDim.y;
    };

    // Guard: if the ray ORIGINATES outside the grid, march the DDA until the cell first enters it.
    // Without this the scan below (`while (insideGrid(cell))`) never starts, so EVERY block is
    // silently skipped and only a wall hit is returned -- the ball phases straight through any blocks
    // in its way. Normal play never starts a path out-of-grid, but a degenerate origin -- e.g. a
    // sub-frame-staggered spawn position a hair below the floor (see Ball::position(), §11) -- would
    // otherwise produce exactly that. Bounded, so a ray that never enters the grid still terminates
    // (falling through to the wall hit). No-op for the normal in-grid case.
    for (int guard = 0, guardMax = 2 * (gridDim.x + gridDim.y) + 4;
         !insideGrid(cell.x, cell.y) && guard < guardMax; ++guard) {
        if (tMaxX < tMaxY) { cell.x += stepX; tMaxX += tDeltaX; }
        else               { cell.y += stepY; tMaxY += tDeltaY; }
    }

    while (insideGrid(cell.x, cell.y)) {
        // Narrow phase: test 3x3 neighborhood
        double bestT = std::numeric_limits<double>::infinity();
        Vec2D<double> bestPos(0,0), bestDir(0,0);
        bool found = false;
        int bestCx = -1, bestCy = -1;
        double tNext = std::min(tMaxX, tMaxY);

        for (int nx = -1; nx <= 1; ++nx) {
            for (int ny = -1; ny <= 1; ++ny) {
                int cx = cell.x + nx;
                int cy = cell.y + ny;
                if (!insideGrid(cx, cy)) continue;
                unsigned int blockVal = blocks[cy * gridDim.x + cx];
                if (blockVal == 0) continue;

                // Compute block center in world/grid coordinates
                Vec2D<double> blockCenter(static_cast<double>(cx) + 0.5, static_cast<double>(cy) + 0.5);
                double hitT = 0.0;
                Vec2D<double> hitP(0,0), hitD(0,0);
                bool hit = ballBlockCollision(ballPos, U, blockCenter, blockWidth, ballRadius, hitT, hitP, hitD);
                // Only consider block hits that occur before the next DDA boundary
                // and before any previously computed wall hit. This ensures a
                // wall intersection that happens earlier than a block will win.
                double tThresh = std::min(tNext, tWallHit);
                if (hit && hitT >= 0.0 && hitT < tThresh && hitT < bestT) {
                    bestT = hitT;
                    bestPos = hitP;
                    bestDir = hitD;
                    bestCx = cx;
                    bestCy = cy;
                    found = true;
                }
            }
        }

        if (found) {
            // If the best block hit is sooner than the earliest wall hit, return it.
            if (bestT <= tWallHit) {
                outCollision.pos = bestPos;
                outCollision.dir = bestDir;
                outCollision.time = bestT;
                outCollision.block.x = bestCx;
                outCollision.block.y = bestCy;
                return true;
            } else {
                // Otherwise return the precomputed wall hit.
                double len = std::hypot(wallHitDir.x, wallHitDir.y);
                if (len != 0.0) { wallHitDir.x /= len; wallHitDir.y /= len; }
                outCollision.pos = wallHitPos;
                outCollision.dir = wallHitDir;
                outCollision.time = tWallHit;
                outCollision.block = Vec2D<int>(-1, wallHitId);
                return true;
            }
        }

        // Advance DDA
        if (tMaxX < tMaxY) {
            cell.x += stepX;
            tMaxX += tDeltaX;
        } else {
            cell.y += stepY;
            tMaxY += tDeltaY;
        }
    }

    // If we exhausted the grid search without returning a block hit, but we
    // precomputed a wall intersection earlier, return the wall hit now.
    if (wallHitId != -1 && tWallHit < std::numeric_limits<double>::infinity()) {
        double len = std::hypot(wallHitDir.x, wallHitDir.y);
        if (len != 0.0) { wallHitDir.x /= len; wallHitDir.y /= len; }
        outCollision.pos = wallHitPos;
        outCollision.dir = wallHitDir;
        outCollision.time = tWallHit;
        outCollision.block = Vec2D<int>(-1, wallHitId);
        return true;
    }

    // No block and no wall intersection found.
    return false;
}

// Path/tracing implementation
void Path::addCollision(const Collision& c) {
    collisions.push_back(c);
}

Path computeBallPath(
    const Vec2D<double>& startPos,
    const Vec2D<double>& startDir,
    double radius,
    const unsigned int* blocks,
    const Vec2D<int>& gridDim,
    double blockWidth,
    int maxBounces
) {
    Path path;
    path.startPos = startPos;
    path.startDir = startDir;

    Vec2D<double> pos = startPos;
    Vec2D<double> dir = startDir;

    double tAccum = 0.0; // absolute distance/time since launch

    for (int bounce = 0; bounce < maxBounces; ++bounce) {
        Collision outCollision;
        bool hit = firstBlockHit(pos, dir, radius, blocks, gridDim, blockWidth, outCollision);
        if (!hit) break;

        // out.time is the distance along this segment; accumulate to absolute time
        tAccum += outCollision.time;
        outCollision.time = tAccum;

        path.addCollision(outCollision);

        // If this was a bottom-wall collision (block.x == -1 and block.y == 3), end the path
        if (outCollision.block.x == -1 && outCollision.block.y == 3) {
            break;
        }

        // advance for next bounce
        pos = outCollision.pos;
        dir = outCollision.dir;
    }

    return path;
}
