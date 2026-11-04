// physics_audit -- standalone, raylib-free audit/regression harness for the
// path-based collision simulation (physics.cpp).
//
// Build (from the repo root):
//   g++ -std=c++17 -O2 -Isrc src/physics.cpp src/game_log.cpp tests/physics_audit.cpp -o tests/physics_audit
//
// Modes:
//   tests/physics_audit --unit
//       Edge-case unit checks of ballBlockCollision (grazing corner approaches,
//       post-bounce boundary states, exact-axis regimes, face hits).
//
//   tests/physics_audit --audit exports/not_enough_balls_game_3.json [more.json ...]
//       Replays every fired round of each exported game record through
//       computeBallPath and flags any path segment whose swept ball
//       penetrates a live block (distance from segment to the block square
//       < ballRadius - eps), plus any path that fails to land on the floor.
//
// Exit code 0 = clean, 1 = failures/penetrations found.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>

#include "physics.h"
#include "game_log.h"

// ---------------------------------------------------------------------------
// Geometry helpers: exact distance from a segment to an axis-aligned square.
// ---------------------------------------------------------------------------

static double pointSegDist(const vec2d& p, const vec2d& a, const vec2d& b) {
    vec2d ab(b.x - a.x, b.y - a.y);
    vec2d ap(p.x - a.x, p.y - a.y);
    double len2 = ab.x * ab.x + ab.y * ab.y;
    double t = (len2 > 0.0) ? std::clamp((ap.x * ab.x + ap.y * ab.y) / len2, 0.0, 1.0) : 0.0;
    return std::hypot(p.x - (a.x + ab.x * t), p.y - (a.y + ab.y * t));
}

static double orient(const vec2d& a, const vec2d& b, const vec2d& c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

static bool segsCross(const vec2d& a, const vec2d& b, const vec2d& c, const vec2d& d) {
    double o1 = orient(a, b, c), o2 = orient(a, b, d);
    double o3 = orient(c, d, a), o4 = orient(c, d, b);
    return ((o1 > 0) != (o2 > 0)) && ((o3 > 0) != (o4 > 0));
}

static double segSegDist(const vec2d& a, const vec2d& b, const vec2d& c, const vec2d& d) {
    if (segsCross(a, b, c, d)) return 0.0;
    return std::min(std::min(pointSegDist(a, c, d), pointSegDist(b, c, d)),
                    std::min(pointSegDist(c, a, b), pointSegDist(d, a, b)));
}

// Distance from segment [a,b] to the filled square [x0,x1]x[y0,y1] (0 if it enters it).
static double segSquareDist(const vec2d& a, const vec2d& b,
                            double x0, double y0, double x1, double y1) {
    auto inside = [&](const vec2d& p) {
        return p.x >= x0 && p.x <= x1 && p.y >= y0 && p.y <= y1;
    };
    if (inside(a) || inside(b)) return 0.0;
    vec2d c00(x0, y0), c10(x1, y0), c11(x1, y1), c01(x0, y1);
    double d = segSegDist(a, b, c00, c10);
    d = std::min(d, segSegDist(a, b, c10, c11));
    d = std::min(d, segSegDist(a, b, c11, c01));
    return std::min(d, segSegDist(a, b, c01, c00));
}

// ---------------------------------------------------------------------------
// --audit: replay exported rounds, flag block penetrations along each path.
// ---------------------------------------------------------------------------

static int auditFile(const char* path) {
    ReplayData rec = loadGameRecord(path, 0);
    if (!rec.ok) {
        std::printf("FAIL  %s: could not load/parse record\n", path);
        return 1;
    }
    const int cells = rec.gridDim.x * rec.gridDim.y;
    const double eps = 1e-6;
    int flagged = 0, audited = 0;

    for (const ReplayRound& rr : rec.rounds) {
        if (rr.firedDir.x == 0.0 && rr.firedDir.y == 0.0) continue; // unfired setup sentinel
        if ((int)rr.blocks.size() != cells) {
            std::printf("FAIL  %s round idx %d: bad blocks size %zu\n", path, rr.roundIndex, rr.blocks.size());
            ++flagged;
            continue;
        }
        ++audited;
        Path p = computeBallPath(rr.firedPos, rr.firedDir, rec.ballRadius,
                                 rr.blocks.data(), rec.gridDim, rec.blockWidth, MAX_PATH_BOUNCES);

        bool landed = !p.collisions.empty() &&
                      p.collisions.back().block.x == -1 && p.collisions.back().block.y == 3;
        if (!landed) {
            std::printf("FAIL  %s round %d/%zu (idx %d): path did not land on the floor (%zu collisions)\n",
                        path, rr.roundIndex + 1, rec.rounds.size(), rr.roundIndex, p.collisions.size());
            ++flagged;
        }

        // Audit every straight segment of the path against every live block.
        vec2d from = p.startPos;
        for (size_t si = 0; si < p.collisions.size(); ++si) {
            vec2d to = p.collisions[si].pos;
            for (int cy = 0; cy < rec.gridDim.y; ++cy) {
                for (int cx = 0; cx < rec.gridDim.x; ++cx) {
                    if (rr.blocks[(size_t)cy * rec.gridDim.x + cx] == 0) continue;
                    double half = rec.blockWidth / 2.0;
                    double bx = cx + 0.5, by = cy + 0.5;
                    double d = segSquareDist(from, to, bx - half, by - half, bx + half, by + half);
                    if (d < rec.ballRadius - eps) {
                        std::printf("FAIL  %s round %d/%zu (idx %d): segment %zu (%.4f,%.4f)->(%.4f,%.4f) "
                                    "penetrates block (%d,%d) by %.4f\n",
                                    path, rr.roundIndex + 1, rec.rounds.size(), rr.roundIndex, si,
                                    from.x, from.y, to.x, to.y, cx, cy, rec.ballRadius - d);
                        ++flagged;
                    }
                }
            }
            from = to;
        }
    }
    if (flagged == 0)
        std::printf("OK    %s: %d fired rounds audited, no penetrations\n", path, audited);
    else
        std::printf("      %s: %d fired rounds audited, %d failures\n", path, audited, flagged);
    return flagged;
}

// ---------------------------------------------------------------------------
// --unit: direct ballBlockCollision edge cases.  Block C=(2.5,7.5), w=0.9,
// r=0.15 -> faces x[2.05,2.95] y[7.05,7.95], expanded planes 1.9/3.1, 6.9/8.1.
// ---------------------------------------------------------------------------

struct UnitStats { int run = 0, failed = 0; };

static void check(UnitStats& st, const char* name, bool cond) {
    ++st.run;
    if (!cond) ++st.failed;
    std::printf("%s  %s\n", cond ? "PASS" : "FAIL", name);
}

static bool near(double a, double b, double tol) { return std::fabs(a - b) <= tol; }

static int runUnit() {
    const vec2d C(2.5, 7.5);
    const double w = 0.9, r = 0.15;
    UnitStats st;
    double t; vec2d pos, dir;

    // 1. THE BUG: ball in the r-band right of the block, falling nearly
    //    parallel to the face with a small drift AWAY from it. Its disc grazes
    //    the top-right corner (perp distance 0.0605 < r) and must collide.
    {
        vec2d P(3.0, 9.0), U(0.01, -1.0); U.normalize();
        bool hit = ballBlockCollision(P, U, C, w, r, t, pos, dir);
        check(st, "band graze drifting away (right side) collides", hit
              && near(std::hypot(pos.x - 2.95, pos.y - 7.95), r, 1e-9)
              && near(t, 0.9122, 1e-3));
    }
    // 2. Beyond the expanded extent (x >= 3.1) moving away: no contact possible.
    {
        vec2d P(3.2, 9.0), U(0.01, -1.0); U.normalize();
        check(st, "beyond expanded extent moving away rejected",
              !ballBlockCollision(P, U, C, w, r, t, pos, dir));
    }
    // 3. Post-corner-bounce state: ball exactly ON the corner circle, moving
    //    away (the reflected direction from the game-3 repro). Must NOT re-hit.
    {
        vec2d n(0.11562, 0.99329);
        vec2d P(2.95 + r * n.x, 7.95 + r * n.y);
        vec2d U(0.233671, 0.972310); U.normalize();
        check(st, "on corner circle separating does not re-collide",
              !ballBlockCollision(P, U, C, w, r, t, pos, dir));
    }
    // 4. On the corner circle moving INTO the corner: immediate bounce at t=0.
    {
        vec2d P(2.95 + r * 0.6, 7.95 + r * 0.8), U(-0.6, -0.8);
        bool hit = ballBlockCollision(P, U, C, w, r, t, pos, dir);
        check(st, "on corner circle approaching bounces at t=0", hit
              && near(t, 0.0, 1e-9) && near(dir.x, 0.6, 1e-9) && near(dir.y, 0.8, 1e-9));
    }
    // 5. Exact vertical (U.x==0) in the right band from below: corner formula.
    {
        vec2d P(3.0, 5.0), U(0.0, 1.0);
        bool hit = ballBlockCollision(P, U, C, w, r, t, pos, dir);
        check(st, "exact vertical in-band from below hits corner", hit
              && near(pos.y, 6.90857864, 1e-8)
              && near(dir.x, 0.62853936, 1e-8) && near(dir.y, -0.77777778, 1e-8));
    }
    // 6. Exact vertical in the band ABOVE the block moving up (away): no hit.
    {
        vec2d P(2.5, 8.05), U(0.0, 1.0);
        check(st, "exact vertical above block moving away rejected",
              !ballBlockCollision(P, U, C, w, r, t, pos, dir));
    }
    // 7. Exact vertical mid-face hit from above.
    {
        vec2d P(2.5, 9.0), U(0.0, -1.0);
        bool hit = ballBlockCollision(P, U, C, w, r, t, pos, dir);
        check(st, "exact vertical mid-face hit", hit
              && near(pos.y, 8.1, 1e-12) && near(dir.y, 1.0, 1e-12) && near(t, 0.9, 1e-12));
    }
    // 8. General-slope mid-face hit (reflects one component).
    {
        vec2d P(2.5, 9.0), U(0.3, -1.0); U.normalize();
        bool hit = ballBlockCollision(P, U, C, w, r, t, pos, dir);
        check(st, "general slope mid-face hit", hit
              && near(pos.x, 2.77, 1e-9) && near(pos.y, 8.1, 1e-9)
              && near(dir.x, U.x, 1e-12) && near(dir.y, -U.y, 1e-12));
    }
    // 9. The exact game-3 round-29 phantom segment: fall from the top wall at
    //    x=2.9643 (band right of column-2 faces), drifting right by 0.004.
    {
        vec2d P(2.964281, 8.85), U(0.004077, -0.999994); U.normalize();
        bool hit = ballBlockCollision(P, U, C, w, r, t, pos, dir);
        check(st, "game-3 round-29 repro segment collides", hit
              && near(pos.x, 2.96734, 2e-3) && near(pos.y, 8.09900, 2e-3));
    }
    // 10. Mirror of (1) on the LEFT side, drifting left.
    {
        vec2d P(2.0, 9.0), U(-0.01, -1.0); U.normalize();
        bool hit = ballBlockCollision(P, U, C, w, r, t, pos, dir);
        check(st, "band graze drifting away (left side) collides", hit
              && near(std::hypot(pos.x - 2.05, pos.y - 7.95), r, 1e-9));
    }
    // 11. Exact horizontal (U.y==0) in the band above, approaching: corner formula.
    {
        vec2d P(4.0, 8.05), U(-1.0, 0.0);
        bool hit = ballBlockCollision(P, U, C, w, r, t, pos, dir);
        check(st, "exact horizontal in-band approaching hits corner", hit
              && near(pos.x, 3.06180340, 1e-8)
              && near(dir.x, 0.11111111, 1e-8) && near(dir.y, 0.99380799, 1e-8));
    }
    // 12. Same position moving away horizontally: no hit.
    {
        vec2d P(4.0, 8.05), U(1.0, 0.0);
        check(st, "exact horizontal in-band moving away rejected",
              !ballBlockCollision(P, U, C, w, r, t, pos, dir));
    }

    std::printf("\n%d/%d unit checks passed\n", st.run - st.failed, st.run);
    return st.failed;
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::strcmp(argv[1], "--unit") == 0) {
        return runUnit() == 0 ? 0 : 1;
    }
    if (argc >= 3 && std::strcmp(argv[1], "--audit") == 0) {
        int failures = 0;
        for (int i = 2; i < argc; ++i) failures += auditFile(argv[i]);
        return failures == 0 ? 0 : 1;
    }
    std::printf("usage: %s --unit | --audit <export.json>...\n", argv[0]);
    return 2;
}
