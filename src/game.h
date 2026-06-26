#pragma once
#include "Vec2D.h"
#include "ball.h"
#include "physics.h"
#include <vector>
#include <deque>
#include <memory>
#include <random>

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

    // Randomize blocks using same heuristic as original main (fill tail portion)
    void progressBlocks();

    // Launch a volley of balls along the computed path using startPos stored in Game.
    // ballCount: number of balls created
    // spawnInterval: time between ball spawns (seconds)
    // maxBounces: forwarded to computeBallPath
    // Launch a volley of balls. Number of balls fired equals Game::score.
    void launchBall(const Vec2D<double>& startDir, double spawnInterval = 1.0, int maxBounces = 100000);

    // Advance all active balls by dt; handle collisions (decrement blocks) and removal.
    void update(double dt);

    // Access active balls and the last computed path
    const std::vector<Ball>& getActiveBalls() const { return activeBalls; }
    const Path& getCurrentPath() const { return currentPath; }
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
    // Returns true while there are spawn timers remaining for the current volley
    bool hasPendingSpawns() const { return !pendingSpawns.empty(); }
    int getPendingSpawnCount() const { return static_cast<int>(pendingSpawns.size()); }

    // Particle effects
    struct Particle { Vec2D<double> pos; Vec2D<double> vel; double life; double lifeMax; double size; };
    const std::vector<Particle>& getParticles() const { return particles; }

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

    // Active round state
    Path currentPath;
    // All active path branches (owning, stable addresses for Ball::path)
    std::vector<std::unique_ptr<Path>> paths;
    // The path newly spawned balls should inherit (recomputed-from-start branch after breaks)
    const Path* spawnPath = nullptr;
    std::vector<Ball> activeBalls;
    // Pending spawns: each entry is time remaining until that ball should be spawned
    // deque used for efficient pop_front when spawning
    std::deque<double> pendingSpawns;
    // Volley state: true while a volley is active (pending spawns or active balls exist)
    bool volleyInProgress = false;
    // Set to true after we've moved startPos for the current volley (so we only do it once)
    bool movedStartThisVolley = false;
    // Original start position at beginning of the volley (used to draw the original indicator)
    Vec2D<double> volleyOriginStartPos;
    // Current player score; number of balls fired per volley equals this value
    int score = 1; // TEST: start new games at 100 (normally 1)
    // Max bounces to use when computing paths (persist from last launch)
    int maxBouncesForLaunch = 100000;
public:
    int getScore() const { return score; }
    void setScore(int s) { if (s >= 1) score = s; }
    // Game over accessor
    bool isGameOver() const { return gameOver; }

private:
    // Handle branching when a block is destroyed: recompute paths and reassign balls
    void onBlockDestroyed(const Vec2D<int>& destroyedBlock);

    // Setup next-round blocks and start animation without immediately mutating blocks
    void beginRowShiftAnimation();

    // Shift every row up one and fill a fresh second-from-top row into `dst`.
    // `src` and `dst` may refer to the same vector (in-place). Used both to seed
    // the initial board and to stage the between-round row shift.
    void computeShiftedBlocks(const std::vector<unsigned int>& src, std::vector<unsigned int>& dst);

    // Random number generation (mt19937, seeded once in the constructor).
    std::mt19937 rng;
    int randInt(int nExclusive); // uniform int in [0, nExclusive)
    double randUnit();           // uniform real in [0, 1)

    // Return-ball animation data
    std::vector<ReturnBall> returningBalls;
    bool dockedBallActive = false;
    Vec2D<double> dockedPos;

    // Row shift animation state
    bool rowShiftAnimating = false;
    double rowShiftTime = 0.0;
    double rowShiftDuration = 1.0; // seconds
    // True only on the frame the row shift starts; used to prevent first-frame advancement
    bool rowShiftJustStarted = false;
    std::vector<unsigned int> blocksPrevAnim;
    std::vector<unsigned int> blocksNextAnim;
    // Particles storage
    std::vector<Particle> particles;

    // Emit a burst of particles when a block breaks (grid coordinates)
    void emitBlockBreakParticles(const Vec2D<int>& blockGridPos);
    
    // Loss state
    bool gameOver = false;
};
