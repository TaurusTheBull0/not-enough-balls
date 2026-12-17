#pragma once
#include "Vec2D.h"
#include "ball.h"
#include "physics.h"
#include <vector>
#include <memory>
#include <random>
#include <algorithm>
#include <functional>
#include <utility>

// Per-frame sound-event ledger (raylib-free, like everything in this header). launchBall/update
// accumulate into it across however many update() calls one frame makes — the sprint busy-loop can
// run thousands — and main.cpp drains it exactly ONCE per frame (Game::drainSoundEvents) into the
// sound module, which caps/pitches the batch. Never reset inside update() itself.
struct GameSoundEvents {
    int  launches     = 0;        // volley actually started (past launchBall's guards) — plays no
                                  // cue by design, but resets the block-break pitch streak
    int  ballSpawns   = 0;        // balls entering flight (sub-frame stagger)
    int  blockHits    = 0;        // block damaged but survived
    int  blockBreaks  = 0;        // block destroyed
    int  wallBounces  = 0;        // left/right/top wall reflections (NOT the (-1,-1) splice markers)
    int  ballLandings = 0;        // bottom-wall arrivals (the docking first ball + returners)
};

// Per-volley work counters, reset by launchBall. Read by tests/volley_stats and tests/sim_oracle;
// the engine-stats overlay could show them too. Cheap: a handful of increments per event.
struct VolleyStats {
    long   traces = 0;                 // computeBallPath calls (the only expensive primitive)
    long   prefixCollisionsCopied = 0; // collisions copied into branch-path prefixes
    long   events = 0;                 // collisions processed (block hits, wall bounces, landings)
    long   spawns = 0, blockHits = 0, blockBreaks = 0, wallBounces = 0, landings = 0;
    long   capEndedBalls = 0;          // balls whose path hit MAX_PATH_BOUNCES without landing
    long   emptyPathBalls = 0;         // balls spawned onto a path with no collisions at all
    long   staleHits = 0;              // collisions with a block that was already 0 (must stay 0)
    long   budgetCuts = 0;             // advance calls that stopped early on their event budget
    long   updates = 0;                // update() calls while the volley was in progress
    size_t maxLivePaths = 0, maxActiveBalls = 0;
};

// One simulation event, in the order the engine processed it. absTime = spawnTime + pathTime is the
// volley-absolute time of the event; tests/sim_oracle compares these against an independent
// per-ball simulation. Only produced when a sink is installed (setEventSink), so it costs nothing
// in the game itself.
struct SimEvent {
    enum class Kind { Spawn, Hit, Break, Wall, Land, CapEnd };
    Kind          kind = Kind::Spawn;
    double        absTime = 0.0;
    int           ballId = 0;
    Vec2D<int>    block{ -2, -2 };   // grid cell, (-1, wallId) for walls, (-2,-2) for spawns
    Vec2D<double> pos, dir;          // the ball's position / outgoing direction at the event
    double        pathTime = 0.0;    // distance along the ball's path at the event
};
using EventSink = std::function<void(const SimEvent&)>;

class Game {
public:
    // gridDim, blockWidth, ballRadius, and ball start position are now owned by Game
    Game(const Vec2D<int>& gridDim, double blockWidth, double ballRadius, const Vec2D<double>& ballStartPos);

    const Vec2D<int>& getGridDim() const { return gridDim; }
    double getBlockWidth() const { return blockWidth; }
    double getBallRadius() const { return ballRadius; }
    const Vec2D<double>& getBallStartPos() const { return ballStartPos; }
    void setBallStartPos(const Vec2D<double>& p) { ballStartPos = p; }

    // Accessors
    const std::vector<unsigned int>& getBlocks() const { return blocks; }
    unsigned int getBlock(int gx, int gy) const;
    void setBlock(int gx, int gy, unsigned int value);

    // Seed the initial board (constructor only): one shift-and-fill pass over the empty grid.
    void progressBlocks();

    // Launch a volley of `score` balls along startDir from the stored start position. spawnInterval
    // is the sim-time gap between consecutive balls (1.0 = one path unit, since time == distance);
    // maxBounces caps every trace of the volley.
    void launchBall(const Vec2D<double>& startDir, double spawnInterval = 1.0, int maxBounces = MAX_PATH_BOUNCES);

    // Advance the simulation by dt (sim-time units): every collision and spawn due within the window
    // is processed in global time order (see advanceTo), then the cosmetic state ticks. Outcomes do
    // not depend on dt.
    void update(double dt);

    // Resolve the rest of the current volley in one call (sprint): identical outcome to stepping it,
    // in at most `maxEvents` events. Returns false if the budget ran out first -- call again next
    // frame; the volley resumes from exactly where it stopped. True (and the volley ended) otherwise.
    bool sprintVolley(long maxEvents);

    // Active balls and every live path branch (the engine-stats overlay counts the latter)
    const std::vector<Ball>& getActiveBalls() const { return activeBalls; }
    const std::vector<std::unique_ptr<Path>>& getPaths() const { return paths; }

    // Return-ball animation accessors
    struct ReturnBall { Vec2D<double> pos; Vec2D<double> target; double speed; };
    const std::vector<ReturnBall>& getReturningBalls() const { return returningBalls; }
    bool hasDockedBall() const { return dockedBallActive; }
    Vec2D<double> getDockedBallPos() const { return dockedPos; }

    // Volley state accessors for renderer/UI
    bool isVolleyInProgress() const { return volleyInProgress; }
    bool hasMovedStartThisVolley() const { return movedStartThisVolley; }
    Vec2D<double> getVolleyOriginStartPos() const { return volleyOriginStartPos; }
    // Balls of the current volley that have not entered flight yet
    bool hasPendingSpawns() const { return nextSpawnIndex < totalToSpawn; }
    int getPendingSpawnCount() const { return totalToSpawn - nextSpawnIndex; }

    // Particle effects
    struct Particle { Vec2D<double> pos; Vec2D<double> vel; double life; double lifeMax; double size; };
    const std::vector<Particle>& getParticles() const { return particles; }

    // Instrumentation (tests / tooling): the per-volley counters and the optional event stream.
    const VolleyStats& getVolleyStats() const { return stats; }
    void setEventSink(EventSink s) { sink = std::move(s); }
    double getVolleyClock() const { return volleyClock; }   // sim time since the volley was launched

    // Copy-and-reset the accumulated sound events (see GameSoundEvents above). Called once per
    // frame by main.cpp; a frame with no update() calls just drains an all-zero batch.
    GameSoundEvents drainSoundEvents() {
        GameSoundEvents e = soundEvents;
        soundEvents = GameSoundEvents{};
        return e;
    }

    // Effects settings (Settings screen). Game deliberately doesn't see Config, so app.cpp's
    // applyGameTuning pushes these after construction and whenever a toggle changes mid-session.
    void setParticlesEnabled(bool on);                                 // off also clears live shards
    void setRowShiftAnimEnabled(bool on) { rowShiftAnimEnabled = on; } // off: shift commits after one frame

    // Between-round row-shift animation (existing blocks slide down, new row slides in)
    bool isRowShiftAnimating() const { return rowShiftAnimating; }
    // 0..1 progress of the row shift
    double getRowShiftAlpha() const { return rowShiftDuration > 0.0 ? std::min(1.0, std::max(0.0, rowShiftTime / rowShiftDuration)) : 1.0; }
    const std::vector<unsigned int>& getBlocksPrevAnim() const { return blocksPrevAnim; }
    const std::vector<unsigned int>& getBlocksNextAnim() const { return blocksNextAnim; }

private:
    Vec2D<int> gridDim;
    double blockWidth;
    double ballRadius;
    Vec2D<double> ballStartPos;
    std::vector<unsigned int> blocks;

    // Active round state. The volley's launch direction (the spawn path is re-traced from the
    // origin along it after a break; see onBlockDestroyed).
    Vec2D<double> volleyStartDir{ 0.0, 1.0 };
    // All active path branches (owning, stable addresses for Ball::path)
    std::vector<std::unique_ptr<Path>> paths;
    // The path newly spawned balls should inherit (recomputed-from-start branch after breaks)
    const Path* spawnPath = nullptr;
    std::vector<Ball> activeBalls;
    // The spawn clock: ball k enters flight at volley time k * spawnInterval. O(1) per update
    // (the previous per-ball countdown timers made every update O(pending), i.e. a sprinted volley
    // O(score^2)).
    int totalToSpawn = 0;
    int nextSpawnIndex = 0;
    // Volley state: true while a volley is active (pending spawns or active balls exist)
    bool volleyInProgress = false;
    // Set to true after we've moved startPos for the current volley (so we only do it once)
    bool movedStartThisVolley = false;
    // Original start position at beginning of the volley (used to draw the original indicator)
    Vec2D<double> volleyOriginStartPos;
    // Current player score; number of balls fired per volley equals this value
    int score = 1; // balls per volley == base block health == fast-forward scale; starts at 1
    // Max bounces to use when computing paths (persist from last launch)
    int maxBouncesForLaunch = MAX_PATH_BOUNCES;
    // Spawn spacing of the current volley (sim-time units == path distance) and the sim time elapsed
    // since launch (the sum of every update's dt); together they decide which window a spawn lands in.
    double spawnInterval = 1.0;
    double volleyClock = 0.0;
    // Instrumentation
    VolleyStats stats;
    EventSink   sink;
    void emitEvent(SimEvent::Kind kind, int ballId, double absTime, const Vec2D<int>& block,
                   const Vec2D<double>& pos, const Vec2D<double>& dir, double pathTime);
public:
    int getScore() const { return score; }
    void setScore(int s) { if (s >= 1) score = s; }
    // Game over accessor
    bool isGameOver() const { return gameOver; }

private:
    // Shared-tail branching when a block is destroyed: one new path per (live path, D-index)
    // group, shared by every ball upstream of that contact (see game.cpp). Fills `repointed` with
    // the indices of the balls whose path changed (their next event must be re-queued).
    void onBlockDestroyed(const Vec2D<int>& D);
    std::vector<int> repointed;

    // The event loop: process every spawn and collision with absolute time <= horizon, in
    // (time, spawn-before-collision, ball id) order, re-branching on breaks. Stops early after
    // maxEvents (returns false; state is consistent, the next call continues). See game.cpp.
    bool advanceTo(double horizon, long maxEvents);
    double nextEventTime(const Ball& b) const;
    void finishVolleyIfDone();
    void tickReturningBalls(double dt);
    void tickRowShift(double dt);
    void tickParticles(double dt);

    // Setup next-round blocks and start animation without immediately mutating blocks
    void beginRowShiftAnimation();

    // Shift every row up one and fill a fresh second-from-top row into `dst`.
    // `src` and `dst` may refer to the same vector (in-place). Used both to seed
    // the initial board and to stage the between-round row shift.
    void computeShiftedBlocks(const std::vector<unsigned int>& src, std::vector<unsigned int>& dst);

    // Random number generation (mt19937, seeded once in the constructor). `rng` drives the BOARD
    // (block spawning) only; cosmetics draw from `particleRng` so toggling Particles never changes
    // the sequence of boards a game produces.
    std::mt19937 rng;
    std::mt19937 particleRng;
    int randInt(int nExclusive); // uniform int in [0, nExclusive)
    double randUnit();           // uniform real in [0, 1)
    double particleUnit();       // uniform real in [0, 1) from particleRng

    // Return-ball animation data
    std::vector<ReturnBall> returningBalls;
    bool dockedBallActive = false;
    Vec2D<double> dockedPos;

    // Row shift animation state
    bool rowShiftAnimating = false;
    double rowShiftTime = 0.0;
    double rowShiftDuration = 1.0; // seconds; set per shift from rowShiftAnimEnabled (see .cpp)
    // True only on the frame the row shift starts; used to prevent first-frame advancement
    bool rowShiftJustStarted = false;
    std::vector<unsigned int> blocksPrevAnim;
    std::vector<unsigned int> blocksNextAnim;
    // Effects settings (see the public setters)
    bool rowShiftAnimEnabled = true;
    bool particlesEnabled = true;
    // Particles storage
    std::vector<Particle> particles;

    // Emit a burst of particles when a block breaks (grid coordinates)
    void emitBlockBreakParticles(const Vec2D<int>& blockGridPos);

    // Sound-event accumulator (drained by main.cpp via drainSoundEvents)
    GameSoundEvents soundEvents;

    // Loss state
    bool gameOver = false;
};
