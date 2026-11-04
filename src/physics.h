#pragma once
#include "Vec2D.h"
#include <vector>

// ---------------------------------------------------------------------------
// Physics / path model
//
// The simulation never moves balls one-by-one through the world. Instead an
// entire volley fired in a given direction shares ONE precomputed trajectory
// -- a Path -- and each Ball (ball.h) is merely a "playback head" (a time
// offset) along it. This is what makes firing thousands of balls cheap.
//
//   Collision : one impact along a path -- the impact position, the reflected
//               outgoing direction, the cumulative distance `time` from the
//               launch point, and which block/wall was hit.
//   Path      : the launch pos/dir plus the ordered list of Collisions, from
//               launch until the ball lands back on the bottom wall.
//
// A Path only becomes stale when a block is destroyed -- the sole event that
// changes the environment a ball traverses. game.cpp performs the branching
// that recomputes the affected balls' tails at that moment.
//
// Wall encoding: a Collision with block.x == -1 is a wall hit, and block.y is
// the wall id (0 = left, 1 = right, 2 = top, 3 = bottom). The bottom wall (3)
// terminates a path: the ball has returned to the floor.
// ---------------------------------------------------------------------------

struct Collision {
    Vec2D<double> pos;   // impact position (view/grid coordinates)
    Vec2D<double> dir;   // outgoing (reflected) direction, normalized
    double time;         // cumulative distance from launch to this impact
    Vec2D<int> block;    // grid cell hit, or (-1, wallId) for a wall
};

// Analytic circle-vs-square collision: does a ball of radius r at P moving in
// direction U hit the axis-aligned block centered at C with side w? Outputs the
// distance (hitTime), impact point (hitPos) and reflected direction (hitDir).
// See physics.cpp for the per-edge / per-corner derivation.
bool ballBlockCollision(
    const Vec2D<double>& P,
    const Vec2D<double>& U,
    const Vec2D<double>& C,
    double w,
    double r,
    double& hitTime,
    Vec2D<double>& hitPos,
    Vec2D<double>& hitDir
);

// Broad phase: find the first block OR wall the ball hits along ballDir, using
// a DDA grid walk over `blocks` (row-major, gridDim.x by gridDim.y).
bool firstBlockHit(
    const Vec2D<double>& ballPos,
    const Vec2D<double>& ballDir,
    double ballRadius,
    const unsigned int* blocks,
    const Vec2D<int>& gridDim,
    double blockWidth,
    Collision & outCollision
);

// Path/tracing API
// Cap on the collisions one trace may record: a near-horizontal trajectory can bounce between the
// side walls thousands of times before it reaches the floor.
inline constexpr int MAX_PATH_BOUNCES = 100000;

struct Path {
    Vec2D<double> startPos;
    Vec2D<double> startDir;
    std::vector<Collision> collisions;

    void addCollision(const Collision& c);
};

// Trace a full trajectory from startPos along startDir until the ball lands on the bottom wall (or
// maxBounces collisions). Collision times are cumulative distances; `tStart` is the time the trace
// starts at, so a tail traced from a mid-path collision accumulates its times with the SAME
// floating-point association as a trace from the origin would (which keeps a branched path
// bit-identical to a fresh trace -- see Game::onBlockDestroyed).
Path computeBallPath(const Vec2D<double>& startPos,
                     const Vec2D<double>& startDir,
                     double radius,
                     const unsigned int* blocks,
                     const Vec2D<int>& gridDim,
                     double blockWidth,
                     int maxBounces,
                     double tStart = 0.0);
