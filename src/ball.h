#pragma once
#include "physics.h"
#include <climits>

// Ball represents a ball moving along a precomputed Path.
// It stores a pointer to the Path (not owned), the current time along the path
// and the index of the most recent collision the ball passed (for branching logic).
struct Ball {
    const Path* path = nullptr; // pointer to the path this ball follows (not owned)
    double time = 0.0;          // current time along the path (same units as Collision.time)
    int lastCollisionIndex = -1; // index of last collision passed; -1 means before first collision

    Ball() = default;
    Ball(const Path* p, double t = 0.0) : path(p), time(t), lastCollisionIndex(-1) {}

    // Efficiently set lastCollisionIndex for the current time by scanning forward
    // starting from the current lastCollisionIndex (safe if lastCollisionIndex == -1).
    void refreshLastCollisionIndex() {
        if (!path) { lastCollisionIndex = -1; return; }
        const auto &colls = path->collisions;
        int idx = lastCollisionIndex;
        if (idx < -1) idx = -1;
        // advance until the next collision has time > current time
        while (idx + 1 < static_cast<int>(colls.size()) && colls[idx+1].time <= time) ++idx;
        lastCollisionIndex = idx;
    }

    // Step the ball forward by dt (dt must be non-negative).
    // Returns the integer block coordinate of the first NEW collision crossed during this step.
    // If no collision was crossed, returns Vec2D<int>(INT_MIN, INT_MIN).
    // Note: a wall collision is encoded as block.x == -1 in the Collision.block field;
    // this method returns that same sentinel when a wall was hit.
    Vec2D<int> step(double dt) {
        if (!path || dt <= 0.0) {
            time += dt;
            return Vec2D<int>(INT_MIN, INT_MIN);
        }

        const auto &colls = path->collisions;
        double newTime = time + dt;

        // Efficiently check only subsequent collisions (do not scan from start).
        int nextIdx = lastCollisionIndex + 1;
        Vec2D<int> firstHit(INT_MIN, INT_MIN);
        while (nextIdx < static_cast<int>(colls.size()) && colls[nextIdx].time <= newTime) {
            // record the first collision we cross
            if (firstHit.x == INT_MIN) firstHit = colls[nextIdx].block;
            lastCollisionIndex = nextIdx;
            ++nextIdx;
        }

        time = newTime;
        return firstHit;
    }

    // Interpolated position along the path at this->time.
    Vec2D<double> position() const {
        if (!path) return Vec2D<double>(0.0, 0.0);
        const auto &colls = path->collisions;
        if (colls.empty()) return path->startPos;

        // before first collision
        if (time <= colls.front().time) {
            // At or before launch: the ball sits AT the launch origin. Never extrapolate backward.
            // Newly spawned balls are given a NEGATIVE sub-frame-stagger time (see Game::update);
            // extrapolating from a negative time would place the ball behind/below the origin (e.g.
            // y < 0). If onBlockDestroyed then re-splices such a ball, computeBallPath starts from a
            // point OUTSIDE the grid, where firstBlockHit's DDA loop never runs and silently skips
            // ALL blocks -> the ball inherits a straight-to-the-wall path and phases through blocks.
            double t1 = colls.front().time;
            if (time <= 0.0 || t1 <= 0.0) return path->startPos;
            double alpha = time / t1;
            return Vec2D<double>(path->startPos.x + (colls.front().pos.x - path->startPos.x) * alpha,
                                 path->startPos.y + (colls.front().pos.y - path->startPos.y) * alpha);
        }

        // between collisions
        for (size_t i = 0; i + 1 < colls.size(); ++i) {
            double t0 = colls[i].time;
            double t1 = colls[i+1].time;
            if (time <= t1) {
                double alpha = (time - t0) / (t1 - t0);
                return Vec2D<double>(colls[i].pos.x + (colls[i+1].pos.x - colls[i].pos.x) * alpha,
                                     colls[i].pos.y + (colls[i+1].pos.y - colls[i].pos.y) * alpha);
            }
        }

        // after last collision: return last collision pos
        return colls.back().pos;
    }

    // Direction of travel at this->time: normalized vector pointing along the current segment.
    Vec2D<double> direction() const {
        if (!path) return Vec2D<double>(0.0, 0.0);
        const auto &colls = path->collisions;
        if (colls.empty()) return path->startDir;

        // before first collision
        if (time <= colls.front().time) {
            Vec2D<double> d = colls.front().pos - path->startPos;
            if (d.length() == 0) return path->startDir;
            d.normalize();
            return d;
        }

        // between collisions
        for (size_t i = 0; i + 1 < colls.size(); ++i) {
            if (time <= colls[i+1].time) {
                Vec2D<double> d = colls[i+1].pos - colls[i].pos;
                if (d.length() == 0) return colls[i].dir;
                d.normalize();
                return d;
            }
        }

        // after last collision: return the last collision's recorded direction
        return colls.back().dir;
    }
};
