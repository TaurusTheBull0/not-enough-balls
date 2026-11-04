#pragma once
#include "physics.h"
#include <algorithm>
#include <climits>
#include <cstddef>

// A ball is a playback head over a shared Path: a pointer to the path (not owned), the index of the
// last collision it passed (its LOGICAL state -- "past collision i" <=> lastCollisionIndex >= i) and
// its path time, which Game::advanceTo assigns at every event and sets to the window end afterwards
// (rendering reads it; the simulation itself never does).
struct Ball {
    const Path* path = nullptr; // pointer to the path this ball follows (not owned)
    double time = 0.0;          // current time along the path (same units as Collision.time)
    int lastCollisionIndex = -1; // index of last collision passed; -1 means before first collision
    double spawnTime = 0.0;     // absolute volley time of the spawn (= id * spawn interval)
    int id = 0;                 // spawn ordinal within the volley (0-based); the event tie-break key

    bool done = false;          // landed or path exhausted; compacted out at the end of advanceTo

    // Interpolated position along the path at this->time. O(1): the ball is on the segment that
    // follows its last passed collision, so no scan is needed.
    Vec2D<double> position() const {
        if (!path) return Vec2D<double>(0.0, 0.0);
        const auto &colls = path->collisions;
        if (colls.empty()) return path->startPos;
        if (lastCollisionIndex < 0) {
            // Before the first collision. At or before launch the ball sits AT the launch origin --
            // never extrapolate backward: a newly spawned ball carries a NEGATIVE sub-frame-stagger
            // time (see Game::update), and a below-floor position would seed a trace from outside
            // the grid, where the broad phase finds nothing and the ball phases through every block.
            const double t1 = colls.front().time;
            if (time <= 0.0 || t1 <= 0.0) return path->startPos;
            const double alpha = std::min(1.0, time / t1);
            return Vec2D<double>(path->startPos.x + (colls.front().pos.x - path->startPos.x) * alpha,
                                 path->startPos.y + (colls.front().pos.y - path->startPos.y) * alpha);
        }
        const std::size_t i = static_cast<std::size_t>(lastCollisionIndex);
        if (i + 1 >= colls.size()) return colls.back().pos;          // at / after the last collision
        const double t0 = colls[i].time, t1 = colls[i + 1].time;
        if (t1 <= t0) return colls[i].pos;                            // a same-time pair has no extent
        const double alpha = std::clamp((time - t0) / (t1 - t0), 0.0, 1.0);
        return Vec2D<double>(colls[i].pos.x + (colls[i + 1].pos.x - colls[i].pos.x) * alpha,
                             colls[i].pos.y + (colls[i + 1].pos.y - colls[i].pos.y) * alpha);
    }

    // Unit direction of travel at this->time: along the current segment (same O(1) segment rule).
    // Exactly AT a collision the ball is on the segment that LEAVES it, so this is the outgoing
    // direction (the recorded one when the segment has no extent).
    Vec2D<double> direction() const {
        if (!path) return Vec2D<double>(0.0, 0.0);
        const auto &colls = path->collisions;
        if (colls.empty()) return path->startDir;
        Vec2D<double> d;
        if (lastCollisionIndex < 0) {
            d = colls.front().pos - path->startPos;
            if (d.length() == 0.0) return path->startDir;
        } else {
            const std::size_t i = static_cast<std::size_t>(lastCollisionIndex);
            if (i + 1 >= colls.size()) return colls.back().dir;
            d = colls[i + 1].pos - colls[i].pos;
            if (d.length() == 0.0) return colls[i].dir;
        }
        d.normalize();
        return d;
    }
};
