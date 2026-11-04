#include "game.h"
#include <algorithm>
#include <cmath>
#include <climits>

namespace {
    // Block-spawn tuning (see docs/reference/blockFrequency.txt): a filled
    // cell takes value 2*score with this probability, otherwise `score`.
    constexpr int TWO_X_PERCENT = 20;
    // Block-break shard burst (view units / seconds of sim time).
    constexpr int    PARTICLE_COUNT      = 12;
    constexpr double PARTICLE_DRAG       = 2.0;   // velocity damping per second
    constexpr double PARTICLE_SPEED_MIN  = 0.6,  PARTICLE_SPEED_RANGE = 1.0;
    constexpr double PARTICLE_LIFE_MIN   = 1.2,  PARTICLE_LIFE_RANGE  = 1.0;
    constexpr double PARTICLE_SIZE_MIN   = 0.05, PARTICLE_SIZE_RANGE  = 0.025;
}

Game::Game(const Vec2D<int>& gridDim_, double blockWidth_, double ballRadius_, const Vec2D<double>& ballStartPos_)
    : gridDim(gridDim_), blockWidth(blockWidth_), ballRadius(ballRadius_), ballStartPos(ballStartPos_), blocks(gridDim_.x * gridDim_.y)
{
    // seed the RNG once
    rng.seed(std::random_device{}());
    progressBlocks();
    // Initialize animation buffers to current blocks
    blocksPrevAnim = blocks;
    blocksNextAnim = blocks;
}

unsigned int Game::getBlock(int gx, int gy) const {
    if (gx < 0 || gx >= gridDim.x || gy < 0 || gy >= gridDim.y) return 0;
    return blocks[gy * gridDim.x + gx];
}

void Game::setBlock(int gx, int gy, unsigned int value) {
    if (gx < 0 || gx >= gridDim.x || gy < 0 || gy >= gridDim.y) return;
    blocks[gy * gridDim.x + gx] = value;
}

void Game::progressBlocks() {
    // Seed the initial board (constructor use) by running the same shift-and-fill
    // used between rounds, in place. From an all-zero grid this populates one row.
    computeShiftedBlocks(blocks, blocks);
}

void Game::computeShiftedBlocks(const std::vector<unsigned int>& src, std::vector<unsigned int>& dst) {
    // Shift every row up one (so the board visually descends a row) and fill the
    // new second-from-top row with a fresh random row. Spawn rule (see
    // docs/reference/blockFrequency.txt): exactly one cell guaranteed filled,
    // one guaranteed empty, each remaining cell filled with probability 1/2; each
    // filled cell is `score`, or `2*score` with probability TWO_X_PERCENT%.
    // `src` and `dst` may alias (in-place).
    const int cols = gridDim.x;
    const int rows = gridDim.y;
    if (cols <= 0 || rows <= 0) return;

    // Start from src so the untouched top row carries over (no-op when aliased).
    if (&dst != &src) dst = src;

    // Shift rows up: row r receives the contents of row r+1.
    for (int r = 0; r < rows - 1; ++r) {
        for (int c = 0; c < cols; ++c) {
            dst[r * cols + c] = src[(r + 1) * cols + c];
        }
    }

    // Fill the second-from-top row (index rows-2) with a new random row.
    const int newRow = rows - 2;
    if (cols >= 2) {
        int idxFilled = randInt(cols);
        int idxEmpty = randInt(cols);
        if (idxEmpty == idxFilled) idxEmpty = (idxEmpty + 1) % cols;
        for (int c = 0; c < cols; ++c) {
            unsigned int val = 0u;
            if (c == idxFilled) {
                // Guaranteed filled
                bool twoX = randInt(100) < TWO_X_PERCENT;
                val = static_cast<unsigned int>(twoX ? (2 * score) : score);
            } else if (c == idxEmpty) {
                // Guaranteed empty
                val = 0u;
            } else if (randInt(2) == 1) {
                // 50% chance to fill
                bool twoX = randInt(100) < TWO_X_PERCENT;
                val = static_cast<unsigned int>(twoX ? (2 * score) : score);
            }
            dst[newRow * cols + c] = val;
        }
    } else if (cols == 1) {
        // Degenerate single-column grid: always fill.
        bool twoX = randInt(100) < TWO_X_PERCENT;
        dst[newRow * cols + 0] = static_cast<unsigned int>(twoX ? (2 * score) : score);
    }
    // Bottom row is not cleared here; loss detection happens on the shift commit.
}

int Game::randInt(int nExclusive) {
    if (nExclusive <= 1) return 0;
    std::uniform_int_distribution<int> dist(0, nExclusive - 1);
    return dist(rng);
}

double Game::randUnit() {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    return dist(rng);
}

void Game::beginRowShiftAnimation() {
    // Stage the next blocks state (shift + new row) without committing to `blocks`.
    const int cols = gridDim.x;
    const int rows = gridDim.y;
    if (cols <= 0 || rows <= 0) return;

    blocksPrevAnim = blocks;                       // snapshot current for the slide-out
    computeShiftedBlocks(blocks, blocksNextAnim);  // next state slides in

    // Start animation clock. With the animation disabled (Settings), an EPSILON duration — not an
    // instant in-update commit — makes the shift complete on its first advanced frame while still
    // leaving isRowShiftAnimating() observable true for one frame: gameplay::maybeLogResolvedRound
    // logs the resolved round off that true->false edge, so skipping the animating state entirely
    // would silently break save/restore.
    rowShiftDuration = rowShiftAnimEnabled ? 1.0 : 1e-9;
    rowShiftAnimating = true;
    rowShiftTime = 0.0;
    rowShiftJustStarted = true;
}

void Game::launchBall(const Vec2D<double>& startDir, double interval, int maxBounces) {
    // Disallow launching a new volley while one is already in progress
    if (volleyInProgress) return;
    // Disallow launching if the game is over
    if (gameOver) return;
    // Also block launches during between-round row shift animation
    if (rowShiftAnimating) return;
    maxBouncesForLaunch = maxBounces;
    spawnInterval = interval;
    volleyClock = 0.0;
    stats = VolleyStats{};
    // compute a new path using stored ball start position and provided startDir
    currentPath = computeBallPath(ballStartPos, startDir, ballRadius, blocks.data(), gridDim, blockWidth, maxBounces);
    ++stats.traces;
    // Clear existing active balls and reset pending spawns
    activeBalls.clear();
    pendingSpawns.clear();
    activeBalls.reserve(score);
    // Initialize branch paths container with the primary path
    paths.clear();
    paths.emplace_back(std::make_unique<Path>(currentPath));
    spawnPath = paths.front().get();
    // volley state
    volleyInProgress = true;
    soundEvents.launches++;
    movedStartThisVolley = false;
    // record origin start position for this volley
    volleyOriginStartPos = ballStartPos;

    // Enqueue spawn timers. First ball spawns immediately (time 0), subsequent balls spawn after spawnInterval, etc.
    for (int i = 0; i < score; ++i) {
        pendingSpawns.push_back(static_cast<double>(i) * spawnInterval);
    }
}

void Game::emitEvent(SimEvent::Kind kind, int ballId, double absTime, const Vec2D<int>& block,
                     const Vec2D<double>& pos, const Vec2D<double>& dir, double pathTime) {
    if (!sink) return;
    SimEvent e;
    e.kind = kind; e.absTime = absTime; e.ballId = ballId; e.block = block;
    e.pos = pos; e.dir = dir; e.pathTime = pathTime;
    sink(e);
}

void Game::update(double dt) {
    if (volleyInProgress) { volleyClock += dt; ++stats.updates; }
    // Process pending spawns: decrement timers and spawn balls whose timer reached zero
    if (!pendingSpawns.empty()) {
        for (double &t : pendingSpawns) t -= dt;
        // spawn in order; when a spawn timer <= 0, create a Ball back-dated by the sub-frame stagger
        while (!pendingSpawns.empty() && pendingSpawns.front() <= 0.0) {
            // New balls start on the current spawnPath (updated when branching occurs)
            const Path* p0 = spawnPath ? spawnPath : (paths.empty() ? &currentPath : paths.front().get());
            // Sub-frame stagger. pendingSpawns.front() (<= 0) is how far PAST its spawn moment
            // this ball already is; the overshoot `o = -front` (in [0, dt)) is the time it should
            // already have traveled within this frame. Spawn it at time `o - dt` so the shared
            // +dt advance in the stepping loop below lands it at exactly `o`. Without this, every
            // ball whose timer crosses zero in the same frame starts at time 0 and they collapse
            // into one cluster; at high fast-forward dt > spawnInterval, so clusters end up
            // spaced exactly dt apart and advance dt/frame -> a perfect strobe lock (balls look
            // frozen, and the gap grows with the fast-forward factor / score).
            const double overshoot = -pendingSpawns.front();
            Ball b(p0, overshoot - dt);
            b.lastCollisionIndex = -1;
            b.id = score - static_cast<int>(pendingSpawns.size());   // spawn ordinal
            b.spawnTime = static_cast<double>(b.id) * spawnInterval;
            activeBalls.push_back(b);
            soundEvents.ballSpawns++;
            ++stats.spawns;
            if (p0->collisions.empty()) ++stats.emptyPathBalls;
            emitEvent(SimEvent::Kind::Spawn, b.id, b.spawnTime, Vec2D<int>(-2, -2), p0->startPos, p0->startDir, 0.0);
            // remove the first pending spawn efficiently
            pendingSpawns.pop_front();
        }
    }

    // Step each active ball and handle ALL collisions that occur within this dt
    for (size_t bi = 0; bi < activeBalls.size(); ++bi) {
        Ball &b = activeBalls[bi];

        // Target absolute time after this update for this ball
        double targetTime = b.time + dt;
        // Safety to prevent infinite loops in pathological cases
        int safetyCounter = 0;
        const int safetyMax = 2048;

        while (safetyCounter++ < safetyMax) {
            const Path* pUsed = b.path ? b.path : &currentPath;
            const auto &colls = pUsed->collisions;
            int nextIdx = b.lastCollisionIndex + 1;
            // No more collisions on this path or next collision lies beyond target time
            if (nextIdx >= static_cast<int>(colls.size())) break;
            double nextT = colls[nextIdx].time;
            if (nextT > targetTime) break;

            // Advance exactly to the next collision boundary
            double advance = nextT - b.time;
            if (advance < 0.0) advance = 0.0; // guard against FP issues
            if (advance > 0.0) {
                // Advance to the next collision's time; step() crosses it (and any collision sharing
                // that exact time -- only the last of such a pair is processed below)
                (void)b.step(advance);
            } else {
                // If already exactly at collision time, bump index manually
                b.lastCollisionIndex = nextIdx;
            }

            // Process the collision we just reached
            int idx = b.lastCollisionIndex;
            if (idx < 0 || idx >= static_cast<int>(colls.size())) break;
            const Collision c = colls[idx];   // a copy: a break below may re-point this ball's path
            const Vec2D<int> hit = c.block;
            ++stats.events;
            const double absT = b.spawnTime + c.time;

            // Block collision
            if (hit.x >= 0 && hit.y >= 0) {
                unsigned int val = getBlock(hit.x, hit.y);
                if (val == 0) ++stats.staleHits;
                if (val > 0) {
                    setBlock(hit.x, hit.y, val - 1);
                    if (val - 1 == 0) {
                        ++stats.blockBreaks;
                        emitEvent(SimEvent::Kind::Break, b.id, absT, hit, c.pos, c.dir, c.time);
                        // The current ball broke this block. Before branching other balls,
                        // recompute this ball's tail starting exactly at this collision using
                        // the outgoing (reflected) direction c.dir under the updated blocks.
                        // This guarantees the breaker reflects correctly and follows the
                        // up-to-date environment (fixes cases where it might continue straight).
                        const Path* pOrig = b.path ? b.path : &currentPath;
                        // Build a personalized path: prefix up to and including this collision,
                        // then append a freshly computed tail from c.pos/c.dir with times offset by c.time.
                        auto personal = std::make_unique<Path>();
                        personal->startPos = pOrig->startPos;
                        personal->startDir = pOrig->startDir;
                        {
                            int prefixEnd = idx; // include the just-processed collision
                            for (int k = 0; k <= prefixEnd && k < static_cast<int>(pOrig->collisions.size()); ++k) {
                                personal->collisions.push_back(pOrig->collisions[k]);
                            }
                        }
                        // Compute tail from the collision point/direction in the updated grid
                        Path tail = computeBallPath(c.pos, c.dir, ballRadius,
                                                     blocks.data(), gridDim, blockWidth, maxBouncesForLaunch);
                        ++stats.traces;
                        stats.prefixCollisionsCopied += idx + 1;
                        for (const Collision& ct : tail.collisions) {
                            Collision c2 = ct;
                            c2.time += c.time; // offset to maintain absolute timeline
                            personal->collisions.push_back(c2);
                        }
                        Path* personalPtr = personal.get();
                        paths.emplace_back(std::move(personal));
                        b.path = personalPtr;
                        b.lastCollisionIndex = idx; // we've processed the collision at idx

                        // Now update other balls and spawn path as usual
                        onBlockDestroyed(hit);
                        emitBlockBreakParticles(hit);
                        soundEvents.blockBreaks++;
                    } else {
                        soundEvents.blockHits++;
                        ++stats.blockHits;
                        emitEvent(SimEvent::Kind::Hit, b.id, absT, hit, c.pos, c.dir, c.time);
                    }
                }
            }

            // Side/top wall reflection. Explicit y range: splice markers are (-1,-1), bottom is (-1,3).
            if (hit.x == -1 && hit.y >= 0 && hit.y <= 2) {
                soundEvents.wallBounces++;
                ++stats.wallBounces;
                emitEvent(SimEvent::Kind::Wall, b.id, absT, hit, c.pos, c.dir, c.time);
            }

            // Bottom wall hit sentinel
            if (hit.x == -1 && hit.y == 3) {
                soundEvents.ballLandings++;
                ++stats.landings;
                emitEvent(SimEvent::Kind::Land, b.id, absT, hit, c.pos, c.dir, c.time);
                // Exact ground-hit position from collision data
                Vec2D<double> hitPos = c.pos;

                if (!movedStartThisVolley) {
                    setBallStartPos(hitPos);
                    movedStartThisVolley = true;
                    dockedBallActive = true;
                    dockedPos = hitPos;
                } else {
                    ReturnBall rb{ hitPos, dockedPos, 1.0 /* base units/sec; scaled by speedMultiplier via dt */ };
                    returningBalls.push_back(rb);
                }
            }

            // Loop continues to check if more collisions fall within targetTime; re-fetch path each time
        }

        // Advance any remaining time leftover in this frame without crossing a collision
        if (b.time < targetTime) {
            double leftover = targetTime - b.time;
            if (leftover > 0.0) (void)b.step(leftover);
        }
    }

    stats.maxLivePaths = std::max(stats.maxLivePaths, paths.size());
    stats.maxActiveBalls = std::max(stats.maxActiveBalls, activeBalls.size());

    // Remove balls that have passed the end of their path (supports branching)
    activeBalls.erase(std::remove_if(activeBalls.begin(), activeBalls.end(), [&](const Ball &b){
        if (!b.path) return true; // safety: kill if no path
        const auto &colls = b.path->collisions;
        if (colls.empty()) return false; // no collisions => treat as infinite path
        double endT = colls.back().time;
        if (b.time < endT) return false;
        if (!(colls.back().block.x == -1 && colls.back().block.y == 3)) {   // ended by the bounce cap, not a landing
            ++stats.capEndedBalls;
            emitEvent(SimEvent::Kind::CapEnd, b.id, b.spawnTime + endT, colls.back().block, colls.back().pos, colls.back().dir, endT);
        }
        return true;
    }), activeBalls.end());

    // Advance return animations at constant speed
    if (!returningBalls.empty()) {
        for (auto it = returningBalls.begin(); it != returningBalls.end(); ) {
            Vec2D<double> toTarget = it->target - it->pos;
            double dist = toTarget.length();
            if (dist <= 1e-9) { it = returningBalls.erase(it); continue; }
            Vec2D<double> dir = toTarget * (1.0 / dist);
            double step = it->speed * dt;
            if (step >= dist) { it = returningBalls.erase(it); continue; }
            it->pos = it->pos + dir * step;
            ++it;
        }
    }

    // If volley finished (no pending spawns, no active balls, and no return animations), clear volley state
    if (pendingSpawns.empty() && activeBalls.empty() && returningBalls.empty()) {
        if (volleyInProgress) {
            // volley just completed: mark end of round and increment score
            volleyInProgress = false;
            movedStartThisVolley = false;
            // Drop all branched paths from this volley
            paths.clear();
            spawnPath = nullptr;
            dockedBallActive = false;
            returningBalls.clear();
            ++score;
            // Begin row shift animation for the next round
            beginRowShiftAnimation();
        } else {
            // ensure flags cleared
            volleyInProgress = false;
            movedStartThisVolley = false;
            dockedBallActive = false;
            returningBalls.clear();
        }
    }

    // Advance row shift animation if active; commit when finished
    if (rowShiftAnimating) {
        // Don't advance on the exact frame the animation started; consume the flag
        if (rowShiftJustStarted) {
            rowShiftJustStarted = false;
        } else {
            rowShiftTime += dt;
        }
        if (rowShiftTime >= rowShiftDuration) {
            rowShiftAnimating = false;
            rowShiftTime = rowShiftDuration;
            // Commit next state to live blocks
            blocks = blocksNextAnim;
            // Loss detection: if any block is in the bottom row after the shift, it's game over
            const int cols = gridDim.x;
            if (cols > 0) {
                for (int c = 0; c < cols; ++c) {
                    if (blocks[c] != 0) { gameOver = true; break; }
                }
            }
        }
    }

    // Update particles (simple Euler, fade by life)
    if (!particles.empty()) {
        const double drag = PARTICLE_DRAG; // stronger damping for slower shards
        for (auto it = particles.begin(); it != particles.end(); ) {
            it->life -= dt;
            if (it->life <= 0.0) { it = particles.erase(it); continue; }
            it->pos = it->pos + it->vel * dt;
            it->vel = it->vel * std::max(0.0, 1.0 - drag * dt);
            ++it;
        }
    }
}

void Game::setParticlesEnabled(bool on) {
    particlesEnabled = on;
    if (!on) particles.clear(); // immediate feedback: live shards vanish too
}

void Game::emitBlockBreakParticles(const Vec2D<int>& blockGridPos) {
    if (!particlesEnabled) return; // Settings toggle
    // Center of the grid cell
    Vec2D<double> center{ static_cast<double>(blockGridPos.x) + 0.5, static_cast<double>(blockGridPos.y) + 0.5 };
    // Emit a few shards in random directions
    for (int i = 0; i < PARTICLE_COUNT; ++i) {
        double ang = randUnit() * 2.0 * NEB_PI;
        double speed = PARTICLE_SPEED_MIN + PARTICLE_SPEED_RANGE * randUnit();
        Vec2D<double> vel{ std::cos(ang) * speed, std::sin(ang) * speed };
        double life = PARTICLE_LIFE_MIN + PARTICLE_LIFE_RANGE * randUnit();
        double size = PARTICLE_SIZE_MIN + PARTICLE_SIZE_RANGE * randUnit(); // in world units
        particles.push_back(Particle{ center, vel, life, life, size });
    }
}

void Game::onBlockDestroyed(const Vec2D<int>& destroyedBlock) {
    // A block just reached health 0, so every path that passed through it is now
    // stale. For each existing path, at every collision with destroyedBlock,
    // rebuild a personalized branch for the balls that have NOT yet reached that
    // collision: [unchanged prefix] + [a "splice" marker at the ball's current
    // pos/dir] + [a freshly recomputed tail under the updated grid]. Balls already
    // past the block keep their path; not-yet-spawned balls follow the refreshed
    // spawnPath set at the end. Branch Paths are appended to `paths` (unique_ptr)
    // so their addresses stay stable for Ball::path.
    if (paths.empty()) return;

    // Only consider paths that existed at entry; newly created branches will be handled by future events
    const size_t originalCount = paths.size();

    for (size_t pi = 0; pi < originalCount; ++pi) {
        Path* p = paths[pi].get();
        for (int i = 0; i < static_cast<int>(p->collisions.size()); ++i) {
            const Collision& c = p->collisions[i];
            if (!(c.block.x == destroyedBlock.x && c.block.y == destroyedBlock.y)) continue;

            // For all balls still on this path that haven't reached this collision,
            // create a personalized branch that splices at the ball's current time/position.
            const double currSplitTime = c.time;
            for (Ball& b : activeBalls) {
                if (b.path != p) continue;
                if (!(b.time < currSplitTime && b.lastCollisionIndex < i)) continue;

                // Ball's current pos/dir on p at absolute time b.time
                const Vec2D<double> curPos = b.position();
                const Vec2D<double> curDir = b.direction();

                // Compute tail from the ball's current state with updated blocks
                Path tail = computeBallPath(curPos, curDir, ballRadius, blocks.data(), gridDim, blockWidth, maxBouncesForLaunch);
                ++stats.traces;

                // Build a new path: prefix up to b.lastCollisionIndex, then a splice collision at b.time,
                // then the new tail with times offset by b.time so the absolute-time timeline is preserved.
                auto personal = std::make_unique<Path>();
                personal->startPos = p->startPos;
                personal->startDir = p->startDir;
                int prefixEnd = std::max(-1, b.lastCollisionIndex);
                for (int k = 0; k <= prefixEnd && k < static_cast<int>(p->collisions.size()); ++k) {
                    personal->collisions.push_back(p->collisions[k]);
                }
                stats.prefixCollisionsCopied += prefixEnd + 1;
                // Splice marker collision at the ball's current state (block sentinel -1,-1)
                Collision splice;
                splice.pos = curPos;
                splice.dir = curDir;
                splice.time = b.time;
                splice.block = Vec2D<int>(-1, -1);
                personal->collisions.push_back(splice);

                for (const Collision& ct : tail.collisions) {
                    Collision c2 = ct;
                    c2.time += b.time;
                    personal->collisions.push_back(c2);
                }

                Path* personalPtr = personal.get();
                paths.emplace_back(std::move(personal));

                // Reassign ball to its personalized path; set lastCollisionIndex to splice index
                b.path = personalPtr;
                b.lastCollisionIndex = prefixEnd + 1; // index of splice we just inserted
            }
        }
    }

    // Also update the default spawn path to a freshly computed path from the volley's origin
    // so balls spawned after this destruction follow the updated environment.
    // Use the original volley origin as the launch point and the original launch direction.
    // The direction is stored in the currentPath.startDir (initial main path for this volley).
    if (!paths.empty()) {
        Path updated = computeBallPath(volleyOriginStartPos, currentPath.startDir, ballRadius,
                                       blocks.data(), gridDim, blockWidth, maxBouncesForLaunch);
        ++stats.traces;
        paths.emplace_back(std::make_unique<Path>(updated));
        spawnPath = paths.back().get();
    }
}
