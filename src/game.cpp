#include "game.h"
#include <algorithm>
#include <limits>
#include <queue>
#include <unordered_map>
#include <utility>
#include <cstdio>
#include <cstdlib>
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
    // seed the RNGs once
    rng.seed(std::random_device{}());
    particleRng.seed(std::random_device{}());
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

double Game::particleUnit() {
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    return dist(particleRng);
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
    volleyStartDir = startDir;
    // Clear existing active balls and reset the spawn clock
    activeBalls.clear();
    totalToSpawn = score;
    nextSpawnIndex = 0;
    activeBalls.reserve(score);
    // The launch path: traced from the stored start position along startDir; every ball starts on it
    paths.clear();
    paths.emplace_back(std::make_unique<Path>(computeBallPath(ballStartPos, startDir, ballRadius, blocks.data(), gridDim, blockWidth, maxBounces)));
    ++stats.traces;
    spawnPath = paths.front().get();
    // volley state
    volleyInProgress = true;
    soundEvents.launches++;
    movedStartThisVolley = false;
    // record origin start position for this volley
    volleyOriginStartPos = ballStartPos;

}

void Game::emitEvent(SimEvent::Kind kind, int ballId, double absTime, const Vec2D<int>& block,
                     const Vec2D<double>& pos, const Vec2D<double>& dir, double pathTime) {
    if (!sink) return;
    SimEvent e;
    e.kind = kind; e.absTime = absTime; e.ballId = ballId; e.block = block;
    e.pos = pos; e.dir = dir; e.pathTime = pathTime;
    sink(e);
}

namespace {
    // One queued event of an advanceTo call: a ball's next collision, validated by the ball's epoch
    // (a re-point bumps the epoch, so a stale entry is simply skipped when it surfaces).
    struct PendingEvent { double t; int idx; unsigned epoch; };
    struct LaterFirst {   // min-heap on (time, ball index); index order == spawn order == id order
        bool operator()(const PendingEvent& a, const PendingEvent& b) const {
            return a.t > b.t || (a.t == b.t && a.idx > b.idx);
        }
    };
    constexpr double NO_EVENT = std::numeric_limits<double>::infinity();
    // The frame path's event budget: only a guard against pathological (near-horizontal, tens of
    // thousands of bounces) paths; a cut is outcome-neutral, the next frame continues.
    constexpr long FRAME_EVENT_BUDGET = 4000000;
}

double Game::nextEventTime(const Ball& b) const {
    if (b.done || !b.path) return NO_EVENT;
    const std::size_t n = static_cast<std::size_t>(b.lastCollisionIndex + 1);
    if (n >= b.path->collisions.size()) return NO_EVENT;
    return b.spawnTime + b.path->collisions[n].time;
}

// The core of the simulation. Every ball's next collision is known in advance (its path), so the
// volley is a stream of events -- spawns at k * spawnInterval and collisions at
// spawnTime + collision.time -- and advancing the clock means popping them in global time order.
// Ties: a spawn before a collision, then the lower ball id. Processing a collision moves the ball
// by assignment to exactly that index (no stepping, so a same-time pair is two events), damages or
// breaks the block, and after a break re-branches the affected paths (onBlockDestroyed), re-queuing
// the re-pointed balls. Because nothing depends on where the window boundaries fall, a volley
// resolves identically whether it is watched frame by frame, fast-forwarded, or sprinted in one call
// (tests/sim_oracle asserts this against an independent per-ball simulation).
bool Game::advanceTo(double horizon, long maxEvents) {
    // Fast exit for an empty window (most frames at normal speed): nothing is due, so only the
    // rendering times move. Same outcome as the full loop below, without building the heap.
    {
        double tFirst = nextSpawnIndex < totalToSpawn ? static_cast<double>(nextSpawnIndex) * spawnInterval : NO_EVENT;
        for (const Ball& b : activeBalls) tFirst = std::min(tFirst, nextEventTime(b));
        if (tFirst > horizon && horizon < NO_EVENT) {
            for (Ball& b : activeBalls) if (!b.done) b.time = std::max(b.time, horizon - b.spawnTime);
            volleyClock = horizon;
            return true;
        }
    }
    std::priority_queue<PendingEvent, std::vector<PendingEvent>, LaterFirst> heap;
    std::vector<unsigned> epoch(activeBalls.size(), 0u);
    auto push = [&](int idx) {
        ++epoch[static_cast<std::size_t>(idx)];
        const double t = nextEventTime(activeBalls[static_cast<std::size_t>(idx)]);
        if (t < NO_EVENT) heap.push(PendingEvent{ t, idx, epoch[static_cast<std::size_t>(idx)] });
    };
    for (int i = 0; i < static_cast<int>(activeBalls.size()); ++i) push(i);

    long events = 0;
    bool complete = true;
    double tLast = volleyClock;
    for (;;) {
        const double tSpawn = nextSpawnIndex < totalToSpawn ? static_cast<double>(nextSpawnIndex) * spawnInterval : NO_EVENT;
        while (!heap.empty() && heap.top().epoch != epoch[static_cast<std::size_t>(heap.top().idx)]) heap.pop();   // stale
        const double tColl = heap.empty() ? NO_EVENT : heap.top().t;
        const double tNext = std::min(tSpawn, tColl);
        if (tNext == NO_EVENT || tNext > horizon) break;              // nothing left at all, or nothing due in this window
        if (events >= maxEvents) { complete = false; ++stats.budgetCuts; break; }
        ++events;
        tLast = tNext;

        if (tSpawn <= tColl) {                                        // ---- spawn (wins ties) ----
            const Path* p0 = spawnPath ? spawnPath : paths.front().get();
            Ball b;
            b.path = p0;
            b.time = 0.0;
            b.lastCollisionIndex = -1;
            b.spawnTime = tSpawn;
            b.id = nextSpawnIndex;
            activeBalls.push_back(b);                                 // reserve(score) at launch: no reallocation
            epoch.push_back(0u);
            ++nextSpawnIndex;
            soundEvents.ballSpawns++;
            ++stats.spawns;
            emitEvent(SimEvent::Kind::Spawn, b.id, b.spawnTime, Vec2D<int>(-2, -2), p0->startPos, p0->startDir, 0.0);
            const int idx = static_cast<int>(activeBalls.size()) - 1;
            if (p0->collisions.empty()) { activeBalls[static_cast<std::size_t>(idx)].done = true; ++stats.emptyPathBalls; }
            else push(idx);
            continue;
        }

        const PendingEvent ev = heap.top();                           // ---- collision ----
        heap.pop();
        Ball& b = activeBalls[static_cast<std::size_t>(ev.idx)];
        const int i = b.lastCollisionIndex + 1;
        const Collision c = b.path->collisions[static_cast<std::size_t>(i)];   // a copy: a break may re-point b
        b.lastCollisionIndex = i;                                     // advance by ASSIGNMENT: exactly one index
        b.time = c.time;
        const Vec2D<int> hit = c.block;
        const double absT = b.spawnTime + c.time;
        ++stats.events;

        if (hit.x >= 0 && hit.y >= 0) {                               // block
            const unsigned int val = getBlock(hit.x, hit.y);
            if (val == 0) {
                ++stats.staleHits;                                    // impossible by construction (no live path meets a dead block)
            } else {
                setBlock(hit.x, hit.y, val - 1);
                if (val - 1 == 0) {
                    ++stats.blockBreaks;
                    emitEvent(SimEvent::Kind::Break, b.id, absT, hit, c.pos, c.dir, c.time);
                    onBlockDestroyed(hit);                            // re-branches; fills `repointed`
                    emitBlockBreakParticles(hit);
                    soundEvents.blockBreaks++;
                    for (int r : repointed) if (r != ev.idx) push(r);
                } else {
                    soundEvents.blockHits++;
                    ++stats.blockHits;
                    emitEvent(SimEvent::Kind::Hit, b.id, absT, hit, c.pos, c.dir, c.time);
                }
            }
        } else if (hit.x == -1 && hit.y >= 0 && hit.y <= 2) {         // side / top wall
            soundEvents.wallBounces++;
            ++stats.wallBounces;
            emitEvent(SimEvent::Kind::Wall, b.id, absT, hit, c.pos, c.dir, c.time);
        } else if (hit.x == -1 && hit.y == 3) {                       // bottom wall: the ball landed
            soundEvents.ballLandings++;
            ++stats.landings;
            emitEvent(SimEvent::Kind::Land, b.id, absT, hit, c.pos, c.dir, c.time);
            if (!movedStartThisVolley) {                              // the TRUE first lander docks
                setBallStartPos(c.pos);
                movedStartThisVolley = true;
                dockedBallActive = true;
                dockedPos = c.pos;
            } else {
                returningBalls.push_back(ReturnBall{ c.pos, dockedPos, 1.0 /* base units/sec; scaled by speedMultiplier via dt */ });
            }
            b.done = true;
        }
        if (!b.done && b.lastCollisionIndex + 1 >= static_cast<int>(b.path->collisions.size())) {
            // The path ended without a landing: it hit MAX_PATH_BOUNCES. The ball ends here.
            ++stats.capEndedBalls;
            emitEvent(SimEvent::Kind::CapEnd, b.id, absT, hit, c.pos, c.dir, c.time);
            b.done = true;
        }
        if (!b.done) push(ev.idx);
    }

    // Window end: live balls sit at the window's time (rendering only -- never below a processed
    // event's time); a budget cut stops at the last processed event instead.
    const double T = complete ? horizon : tLast;
    if (T < NO_EVENT) {
        for (Ball& b : activeBalls) if (!b.done) b.time = std::max(b.time, T - b.spawnTime);
        volleyClock = T;
    } else {
        volleyClock = tLast;
    }
    stats.maxLivePaths = std::max(stats.maxLivePaths, paths.size());
    stats.maxActiveBalls = std::max(stats.maxActiveBalls, activeBalls.size());
    activeBalls.erase(std::remove_if(activeBalls.begin(), activeBalls.end(), [](const Ball& b) { return b.done; }), activeBalls.end());
    return complete;
}

void Game::update(double dt) {
    if (volleyInProgress) {
        ++stats.updates;
        advanceTo(volleyClock + dt, FRAME_EVENT_BUDGET);
    }
    tickReturningBalls(dt);
    finishVolleyIfDone();
    tickRowShift(dt);
    tickParticles(dt);
}

bool Game::sprintVolley(long maxEvents) {
    if (!volleyInProgress) return true;
    ++stats.updates;
    if (!advanceTo(NO_EVENT, maxEvents)) return false;   // budget: the next call continues exactly here
    returningBalls.clear();                               // the return flight is cosmetic and never rendered mid-sprint
    finishVolleyIfDone();
    tickRowShift(0.0);                                    // consume rowShiftJustStarted without advancing, as a frame would
    return true;
}

void Game::tickReturningBalls(double dt) {
    // Advance return animations at constant speed; drop the ones that arrived
    if (returningBalls.empty()) return;
    returningBalls.erase(std::remove_if(returningBalls.begin(), returningBalls.end(), [dt](ReturnBall& rb) {
        const Vec2D<double> toTarget = rb.target - rb.pos;
        const double dist = toTarget.length();
        if (dist <= 1e-9) return true;
        const double step = rb.speed * dt;
        if (step >= dist) return true;
        rb.pos = rb.pos + toTarget * (step / dist);
        return false;
    }), returningBalls.end());
}

void Game::finishVolleyIfDone() {
    // If volley finished (no pending spawns, no active balls, and no return animations), clear volley state
    if (!(!hasPendingSpawns() && activeBalls.empty() && returningBalls.empty())) return;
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

void Game::tickRowShift(double dt) {
    // Advance row shift animation if active; commit when finished
    if (!rowShiftAnimating) return;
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
                if (blocks[static_cast<std::size_t>(c)] != 0) { gameOver = true; break; }
            }
        }
    }
}

void Game::tickParticles(double dt) {
    // Update particles (simple Euler, fade by life); drop the expired ones
    if (particles.empty()) return;
    particles.erase(std::remove_if(particles.begin(), particles.end(), [dt](Particle& p) {
        p.life -= dt;
        if (p.life <= 0.0) return true;
        p.pos = p.pos + p.vel * dt;
        p.vel = p.vel * std::max(0.0, 1.0 - PARTICLE_DRAG * dt);
        return false;
    }), particles.end());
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
        double ang = particleUnit() * 2.0 * NEB_PI;
        double speed = PARTICLE_SPEED_MIN + PARTICLE_SPEED_RANGE * particleUnit();
        Vec2D<double> vel{ std::cos(ang) * speed, std::sin(ang) * speed };
        double life = PARTICLE_LIFE_MIN + PARTICLE_LIFE_RANGE * particleUnit();
        double size = PARTICLE_SIZE_MIN + PARTICLE_SIZE_RANGE * particleUnit(); // in world units
        particles.push_back(Particle{ center, vel, life, life, size });
    }
}

void Game::onBlockDestroyed(const Vec2D<int>& D) {
    // Shared-tail branching. Removing block D changes a trajectory only where it HIT D, so a path
    // that never meets D stays valid as it is, and one that does stays valid up to that contact.
    // For each live path p and each index i at which p hits D, ONE new path serves every ball that
    // has not passed i yet:
    //     q(p,i) = p[0..i-1] + trace(from p[i-1], or the launch state when i == 0) under the new grid
    // Seeding the tail from the PREVIOUS collision rather than from the impact point keeps q
    // bit-identical to a fresh trace from the origin under the current grid -- the property that
    // lets tests/sim_oracle compare the engine with an independent per-ball simulation exactly.
    // (Corner bounces amplify a last-bit difference ~13-67x each, so any other seed drifts.)
    // A re-pointed ball keeps its time and lastCollisionIndex: the prefix is the same data. The
    // breaker is just a ball whose lastCollisionIndex is at (or past) the impact, and the spawn
    // path is a pseudo-ball at index -1, so one rule covers everything; a typical break costs ONE
    // trace, shared by the spawn path and every upstream ball on the main path.
    if (paths.empty()) return;

    // Live paths in first-seen order (deterministic), plus the spawn path even if no ball is on it.
    std::vector<const Path*> order;
    std::unordered_map<const Path*, std::vector<int>> ballsOn;
    repointed.clear();
    for (int bi = 0; bi < static_cast<int>(activeBalls.size()); ++bi) {
        const Ball& b = activeBalls[static_cast<std::size_t>(bi)];
        if (b.done) continue;
        if (ballsOn.find(b.path) == ballsOn.end()) order.push_back(b.path);
        ballsOn[b.path].push_back(bi);
    }
    if (spawnPath && ballsOn.find(spawnPath) == ballsOn.end()) { order.push_back(spawnPath); ballsOn[spawnPath]; }

    auto buildGroup = [&](const Path* p, int i) -> Path* {
        auto q = std::make_unique<Path>();
        q->startPos = p->startPos;
        q->startDir = p->startDir;
        q->collisions.assign(p->collisions.begin(), p->collisions.begin() + i);
        stats.prefixCollisionsCopied += i;
        Vec2D<double> seedPos = p->startPos, seedDir = p->startDir;
        double tStart = 0.0;
        if (i > 0) {
            const Collision& prev = p->collisions[static_cast<std::size_t>(i) - 1];
            seedPos = prev.pos; seedDir = prev.dir; tStart = prev.time;
        }
        const Path tail = computeBallPath(seedPos, seedDir, ballRadius, blocks.data(), gridDim, blockWidth, maxBouncesForLaunch, tStart);
        ++stats.traces;
        q->collisions.insert(q->collisions.end(), tail.collisions.begin(), tail.collisions.end());
        Path* raw = q.get();
        paths.emplace_back(std::move(q));
        return raw;
    };

    for (const Path* p : order) {
        std::vector<int> dIdx;   // every index at which p hits D, ascending
        for (int i = 0; i < static_cast<int>(p->collisions.size()); ++i) {
            const Collision& c = p->collisions[static_cast<std::size_t>(i)];
            if (c.block.x == D.x && c.block.y == D.y) dIdx.push_back(i);
        }
        if (dIdx.empty()) continue;                       // untouched by D: zero work
        std::vector<std::pair<int, Path*>> groups;        // built lazily, per D-index
        auto groupFor = [&](int i) -> Path* {
            for (const auto& g : groups) if (g.first == i) return g.second;
            Path* q = buildGroup(p, i);
            groups.emplace_back(i, q);
            return q;
        };
        for (int bi : ballsOn[p]) {
            Ball& b = activeBalls[static_cast<std::size_t>(bi)];
            auto it = std::upper_bound(dIdx.begin(), dIdx.end(), b.lastCollisionIndex);   // first D-index ahead
            if (it == dIdx.end()) continue;                                              // past every D contact: keep the path
#ifdef NEB_SIM_CHECKS
            const Vec2D<double> pos0 = b.position(), dir0 = b.direction();
#endif
            b.path = groupFor(*it);
            repointed.push_back(bi);
#ifdef NEB_SIM_CHECKS
            {   // prefix identity: the re-point must not move the ball (bit-identical unless its
                // current segment is the one that used to end on D, whose far end moved along the ray)
                const Vec2D<double> pos1 = b.position(), dir1 = b.direction();
                const bool segmentToD = b.lastCollisionIndex + 1 == *it;
                const double tol = segmentToD ? 1e-12 : 0.0;
                if (std::fabs(pos0.x - pos1.x) > tol || std::fabs(pos0.y - pos1.y) > tol ||
                    std::fabs(dir0.x - dir1.x) > tol || std::fabs(dir0.y - dir1.y) > tol) {
                    std::fprintf(stderr, "NEB_SIM_CHECKS: re-point moved ball %d (lci %d, D-index %d): (%.17g,%.17g)->(%.17g,%.17g)\n",
                                 b.id, b.lastCollisionIndex, *it, pos0.x, pos0.y, pos1.x, pos1.y);
                    std::abort();
                }
            }
#endif
        }
        if (p == spawnPath) spawnPath = groupFor(dIdx.front());   // the pseudo-ball at index -1
    }
}
