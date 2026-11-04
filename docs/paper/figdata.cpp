// figdata -- the coordinates and measurements behind not_enough_balls.tex, taken from the engine itself.
//
// Build and run from the repo root:
//   g++ -std=c++17 -O2 -Isrc src/physics.cpp src/game.cpp src/game_log.cpp docs/paper/figdata.cpp -o build/figdata
//   build/figdata
//
// Writes into docs/paper/figures/:
//   volley.tex   one recorded volley as TikZ macros: the board, the launch path and its contact times,
//                the balls in flight, the first repair, every segment flown with its ball count, and
//                every contact in the order the engine applied it
//   branch.tex   a small synthetic scene for the branch diagram: a path, the block that breaks, the
//                repaired tail, and the balls at the instant of the break
//   rounds.dat   balls, traces, breaks and events of every recorded round in tests/fixtures/
//   scale.dat    the volley of volley.tex at larger ball counts (block values scaled alike): events,
//                traces, contacts computed by those traces, peak balls in flight, the position
//                updates a per-ball stepper would need, and the time of one sprint call

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <map>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "game.h"
#include "game_log.h"

namespace {

using V = Vec2D<double>;

const char* const FIXTURES[] = {
    "tests/fixtures/not_enough_balls_game_3.json", "tests/fixtures/not_enough_balls_game_4.json",
    "tests/fixtures/not_enough_balls_game_10.json", "tests/fixtures/live_run_173.json",
};
const char* const VOLLEY_FIXTURE = "tests/fixtures/not_enough_balls_game_10.json";
const int    VOLLEY_ROUND = 137;       // 137 balls, a 12-contact launch path, two breaks
const double SHARE_TIME   = 22.6;      // the instant drawn in the "share" panel
const double AFTER_BREAK  = 0.35;      // the "repair" panel is drawn this long after the first break
const long   SCALE_COUNTS[] = { 137, 300, 1000, 3000, 10000, 30000, 100000 };
const double STEP = 1.0 / 6.0;         // one 60 Hz frame at the game's 10 cells per second

Game seeded(const ReplayData& rec, const ReplayRound& rr, int balls, double blockScale) {
    Game g(rec.gridDim, rec.blockWidth, rec.ballRadius, rec.ballStart);
    g.setParticlesEnabled(false);
    g.setRowShiftAnimEnabled(false);
    g.setScore(balls);
    for (int y = 0; y < rec.gridDim.y; ++y)
        for (int x = 0; x < rec.gridDim.x; ++x) {
            const std::size_t i = static_cast<std::size_t>(y) * rec.gridDim.x + x;
            const unsigned v = i < rr.blocks.size() ? rr.blocks[i] : 0u;
            g.setBlock(x, y, v ? static_cast<unsigned>(v * blockScale) : 0u);
        }
    g.setBallStartPos(rr.firedPos);
    return g;
}

void resolve(Game& g) {
    while (g.isVolleyInProgress()) g.sprintVolley(1L << 40);
}

const ReplayRound* firedRound(const ReplayData& rec, int round) {
    for (const ReplayRound& r : rec.rounds)
        if (r.roundIndex + 1 == round && r.hasShot()) return &r;
    return nullptr;
}

// The point a ball reaches after flying `t` along a path.
V pointAt(const Path& p, double t) {
    Ball b;
    b.path = &p;
    b.time = t;
    for (std::size_t i = 0; i < p.collisions.size() && p.collisions[i].time <= t; ++i) b.lastCollisionIndex = static_cast<int>(i);
    return b.position();
}

void defPolyline(std::FILE* f, const char* name, const std::vector<V>& pts) {
    std::fprintf(f, "\\def\\%s{", name);
    for (std::size_t i = 0; i < pts.size(); ++i) std::fprintf(f, "%s(%.4f,%.4f)", i ? "--" : "", pts[i].x, pts[i].y);
    std::fprintf(f, "}\n");
}

void defPoints(std::FILE* f, const char* name, const char* macro, const std::vector<V>& pts) {
    std::fprintf(f, "\\def\\%s{", name);
    for (const V& p : pts) std::fprintf(f, "\\%s{%.4f}{%.4f}", macro, p.x, p.y);
    std::fprintf(f, "}\n");
}

std::vector<V> contactsFrom(const Path& p, std::size_t first, V lead) {
    std::vector<V> pts{ lead };
    for (std::size_t i = first; i < p.collisions.size(); ++i) pts.push_back(p.collisions[i].pos);
    return pts;
}

bool sameCell(const Vec2D<int>& a, const Vec2D<int>& b) { return a.x == b.x && a.y == b.y; }

// ---- volley.tex ---------------------------------------------------------------------------------

int writeVolley(const char* out) {
    const ReplayData rec = loadGameRecord(VOLLEY_FIXTURE, 0);
    const ReplayRound* rr = rec.ok ? firedRound(rec, VOLLEY_ROUND) : nullptr;
    if (!rr) { std::fprintf(stderr, "figdata: round %d not found in %s\n", VOLLEY_ROUND, VOLLEY_FIXTURE); return 1; }
    const int balls = VOLLEY_ROUND;

    // The whole volley: what every ball flew, and which blocks broke when.
    Game g = seeded(rec, *rr, balls, 1.0);
    struct Applied { double time; int ball; bool fromLaunch; };
    std::vector<std::vector<V>> flown(static_cast<std::size_t>(balls));
    std::vector<SimEvent> breaks;
    std::vector<Applied> applied;                           // every contact, in the order the engine applied it
    Path launch;
    g.setEventSink([&](const SimEvent& e) {
        std::vector<V>& mine = flown[static_cast<std::size_t>(e.ballId)];
        if (e.kind != SimEvent::Kind::Spawn) {              // contact number mine.size()-1 of this ball
            const std::size_t i = mine.size() - 1;
            applied.push_back({ e.absTime, e.ballId, i < launch.collisions.size() && launch.collisions[i].time == e.pathTime });
        }
        mine.push_back(e.pos);
        if (e.kind == SimEvent::Kind::Break) breaks.push_back(e);
    });
    g.launchBall(rr->firedDir);
    launch = *g.getPaths().front();
    resolve(g);
    const VolleyStats stats = g.getVolleyStats();
    if (breaks.empty() || launch.collisions.empty()) { std::fprintf(stderr, "figdata: the volley has no break\n"); return 1; }

    // The engine's state just after the first break: the launch path, its repair, the balls on each.
    const SimEvent first = breaks.front();
    Game h = seeded(rec, *rr, balls, 1.0);
    h.launchBall(rr->firedDir);
    h.update(first.absTime + AFTER_BREAK);
    if (h.getPaths().size() != 2) { std::fprintf(stderr, "figdata: expected exactly one repaired path after the first break\n"); return 1; }
    const Path& p = *h.getPaths()[0];
    const Path& q = *h.getPaths()[1];
    std::size_t cut = 0;                                    // index of the contact with the broken block
    while (cut < p.collisions.size() && !sameCell(p.collisions[cut].block, first.block)) ++cut;
    const V seed = cut ? p.collisions[cut - 1].pos : p.startPos;
    std::vector<V> prefix{ p.startPos };
    for (std::size_t i = 0; i < cut; ++i) prefix.push_back(p.collisions[i].pos);
    std::vector<V> kept, moved;
    for (const Ball& b : h.getActiveBalls()) (b.path == &p ? kept : moved).push_back(b.position());

    std::vector<V> shared;                                  // the balls in flight at SHARE_TIME
    for (int k = 0; k < balls && k <= SHARE_TIME; ++k)
        if (SHARE_TIME - k < launch.collisions.back().time) shared.push_back(pointAt(launch, SHARE_TIME - k));

    // Every distinct segment flown, with the number of balls that flew it; thin strands first.
    std::map<std::tuple<double, double, double, double>, int> flow;
    std::set<std::vector<std::pair<double, double>>> routes;
    for (const std::vector<V>& path : flown) {
        std::vector<std::pair<double, double>> route;
        for (std::size_t i = 0; i < path.size(); ++i) {
            route.emplace_back(path[i].x, path[i].y);
            if (i) ++flow[{ path[i - 1].x, path[i - 1].y, path[i].x, path[i].y }];
        }
        routes.insert(route);
    }
    std::vector<std::pair<int, std::tuple<double, double, double, double>>> strands;
    for (const auto& kv : flow) strands.emplace_back(kv.second, kv.first);
    std::sort(strands.begin(), strands.end());

    std::FILE* f = std::fopen(out, "w");
    if (!f) { std::fprintf(stderr, "figdata: cannot write %s\n", out); return 1; }
    std::fprintf(f, "%% Generated by figdata.cpp: round %d of %s.\n", VOLLEY_ROUND, VOLLEY_FIXTURE);
    std::fprintf(f, "\\def\\VBlocks{");
    for (int y = 0; y < rec.gridDim.y; ++y)
        for (int x = 0; x < rec.gridDim.x; ++x)
            if (const unsigned v = rr->blocks[static_cast<std::size_t>(y) * rec.gridDim.x + x]) std::fprintf(f, "\\blk{%d}{%d}{%u}", x, y, v);
    std::fprintf(f, "}\n");
    defPolyline(f, "VLaunch", contactsFrom(launch, 0, launch.startPos));
    {
        std::vector<V> dots;
        for (std::size_t i = 0; i + 1 < launch.collisions.size(); ++i) dots.push_back(launch.collisions[i].pos);
        defPoints(f, "VContacts", "contact", dots);
    }
    defPoints(f, "VShared", "ball", shared);
    std::fprintf(f, "\\def\\VTicks{");                    // the launch path unrolled: \tick{distance}{kind}
    for (std::size_t i = 0; i < launch.collisions.size(); ++i) {
        const Collision& c = launch.collisions[i];
        const char* kind = c.block.x >= 0 ? (i == cut ? "broken" : "block") : (c.block.y == 3 ? "floor" : "wall");
        std::fprintf(f, "\\tick{%.4f}{%s}", c.time, kind);
    }
    std::fprintf(f, "}\n\\def\\VBands{");                 // \band{center}{index of a ball there}{width}
    for (std::size_t i = 0; i < launch.collisions.size(); ++i) {
        const double from = i ? launch.collisions[i - 1].time : 0.0, to = launch.collisions[i].time;
        std::fprintf(f, "\\band{%.4f}{%d}{%.4f}", 0.5 * (from + to), static_cast<int>(i) - 1, to - from);
    }
    std::fprintf(f, "}\n\\def\\VSharedAt{");
    for (int k = 0; k < balls && k <= SHARE_TIME; ++k)
        if (SHARE_TIME - k < launch.collisions.back().time) std::fprintf(f, "\\flown{%.4f}", SHARE_TIME - k);
    std::fprintf(f, "}\n");
    defPolyline(f, "VPrefix", prefix);
    defPolyline(f, "VOldTail", contactsFrom(p, cut, seed));
    defPolyline(f, "VNewTail", contactsFrom(q, cut, seed));
    defPoints(f, "VKept", "ball", kept);
    defPoints(f, "VMoved", "ball", moved);
    std::fprintf(f, "\\def\\VFirstBroken{\\gone{%d}{%d}}\n\\def\\VBroken{", first.block.x, first.block.y);
    for (const SimEvent& b : breaks) std::fprintf(f, "\\gone{%d}{%d}", b.block.x, b.block.y);
    std::fprintf(f, "}\n\\def\\VFlow{");
    for (const auto& s : strands)
        std::fprintf(f, "\\strand{%.4f}{%.4f}{%.4f}{%.4f}{%d}", std::get<0>(s.second), std::get<1>(s.second), std::get<2>(s.second), std::get<3>(s.second), s.first);
    std::fprintf(f, "}\n");
    std::fprintf(f, "\\def\\VApplied{");                  // every contact: \\ev{time}{ball}{from the launch trace?}
    for (const Applied& a : applied) std::fprintf(f, "\\ev{%.3f}{%d}{%d}", a.time, a.ball, a.fromLaunch ? 1 : 0);
    std::fprintf(f, "}\n\\def\\VBreakMarks{");
    for (const SimEvent& b : breaks) std::fprintf(f, "\\brk{%.3f}{%d}", b.absTime, b.ballId);
    std::fprintf(f, "}\n");
    std::fprintf(f, "\\def\\VStart{(%.4f,%.4f)}\n", launch.startPos.x, launch.startPos.y);
    std::fprintf(f, "\\def\\VBalls{%d}\\def\\VLaunchContacts{%zu}\\def\\VLaunchLength{%.1f}\\def\\VShareTime{%.1f}\\def\\VSharedCount{%zu}\n",
                 balls, launch.collisions.size(), launch.collisions.back().time, SHARE_TIME, shared.size());
    std::fprintf(f, "\\def\\VBreakTime{%.1f}\\def\\VAheadCount{%zu}\\def\\VMovedCount{%zu}\\def\\VWaiting{%d}\n",
                 first.absTime, kept.size() - 1, moved.size(), h.getPendingSpawnCount());   // kept = the breaker + those ahead
    std::fprintf(f, "\\def\\VTraces{%ld}\\def\\VRoutes{%zu}\\def\\VEvents{%ld}\n", stats.traces, routes.size(), stats.events);
    std::fclose(f);
    std::printf("volley: %d balls, launch path %zu contacts (length %.1f); first break t=%.2f by ball %d at contact %zu: %zu keep, %zu move, %d waiting; "
                "%ld breaks, %ld traces, %zu routes, %ld events, %zu strands\n",
                balls, launch.collisions.size(), launch.collisions.back().time, first.absTime, first.ballId + 1, cut, kept.size(), moved.size(),
                h.getPendingSpawnCount(), stats.blockBreaks, stats.traces, routes.size(), stats.events, strands.size());
    return 0;
}

// ---- branch.tex ---------------------------------------------------------------------------------

int writeBranch(const char* out) {
    // A 6 x 5 board with two blocks. The path meets D = (2,2) at its third contact; with D gone the
    // tail from the contact before it runs through D's cell and reflects off the block at (3,1).
    const Vec2D<int> dim(6, 5);
    const double width = 0.9, radius = 0.15;
    const Vec2D<int> D(2, 2);
    std::vector<unsigned> blocks(static_cast<std::size_t>(dim.x * dim.y), 0u);
    blocks[static_cast<std::size_t>(D.y * dim.x + D.x)] = 1;
    blocks[static_cast<std::size_t>(1 * dim.x + 3)] = 1;
    const V start(1.62, radius);
    V dir(-0.48, 0.877);
    dir.normalize();

    const Path p = computeBallPath(start, dir, radius, blocks.data(), dim, width, MAX_PATH_BOUNCES);
    std::size_t cut = 0;
    while (cut < p.collisions.size() && !sameCell(p.collisions[cut].block, D)) ++cut;
    if (cut == 0 || cut >= p.collisions.size()) { std::fprintf(stderr, "figdata: the branch scene no longer meets D\n"); return 1; }
    blocks[static_cast<std::size_t>(D.y * dim.x + D.x)] = 0;
    const Collision& prev = p.collisions[cut - 1];
    const Path tail = computeBallPath(prev.pos, prev.dir, radius, blocks.data(), dim, width, MAX_PATH_BOUNCES, prev.time);

    // The instant of the break: the breaker is at the contact, the others one unit apart.
    const double tBreak = p.collisions[cut].time, length = p.collisions.back().time;
    std::vector<V> behind, ahead;
    for (double t = tBreak - 1.0; t > 0.0; t -= 1.0) behind.push_back(pointAt(p, t));
    for (double t = tBreak + 1.0; t < length; t += 1.0) ahead.push_back(pointAt(p, t));

    std::vector<V> prefix{ p.startPos };
    for (std::size_t i = 0; i < cut; ++i) prefix.push_back(p.collisions[i].pos);
    std::vector<V> newTail{ prev.pos };
    for (const Collision& c : tail.collisions) newTail.push_back(c.pos);

    std::FILE* f = std::fopen(out, "w");
    if (!f) { std::fprintf(stderr, "figdata: cannot write %s\n", out); return 1; }
    std::fprintf(f, "%% Generated by figdata.cpp: a 6 x 5 board, D = (%d,%d), second block (3,1).\n", D.x, D.y);
    defPolyline(f, "BPrefix", prefix);
    defPolyline(f, "BOldTail", contactsFrom(p, cut, prev.pos));
    defPolyline(f, "BNewTail", newTail);
    defPoints(f, "BBehind", "ball", behind);
    defPoints(f, "BAhead", "ball", ahead);
    std::fprintf(f, "\\def\\BSeed{(%.4f,%.4f)}\\def\\BHit{(%.4f,%.4f)}\n", prev.pos.x, prev.pos.y, p.collisions[cut].pos.x, p.collisions[cut].pos.y);
    std::fprintf(f, "\\def\\BBehindCount{%zu}\\def\\BAheadCount{%zu}\\def\\BTotal{%zu}\n",
                 behind.size(), ahead.size(), behind.size() + ahead.size() + 1);
    std::fclose(f);
    std::printf("branch: path of %zu contacts meets D at index %zu (t=%.2f of %.2f); new tail %zu contacts; %zu balls behind, %zu ahead\n",
                p.collisions.size(), cut, tBreak, length, tail.collisions.size(), behind.size(), ahead.size());
    return 0;
}

// ---- rounds.dat ---------------------------------------------------------------------------------

int writeRounds(const char* out) {
    std::FILE* f = std::fopen(out, "w");
    if (!f) { std::fprintf(stderr, "figdata: cannot write %s\n", out); return 1; }
    std::fprintf(f, "balls traces breaks events\n");
    long rounds = 0, totalBalls = 0, totalTraces = 0, maxTraces = 0, totalBreaks = 0;
    int maxBalls = 0;
    for (const char* fixture : FIXTURES) {
        const ReplayData rec = loadGameRecord(fixture, 0);
        if (!rec.ok) { std::fprintf(stderr, "figdata: cannot load %s\n", fixture); std::fclose(f); return 1; }
        for (const ReplayRound& rr : rec.rounds) {
            if (!rr.hasShot()) continue;
            const int balls = rr.roundIndex + 1;
            Game g = seeded(rec, rr, balls, 1.0);
            g.launchBall(rr.firedDir);
            resolve(g);
            const VolleyStats& s = g.getVolleyStats();
            std::fprintf(f, "%d %ld %ld %ld\n", balls, s.traces, s.blockBreaks, s.events);
            ++rounds; totalBalls += balls; totalTraces += s.traces; totalBreaks += s.blockBreaks;
            maxTraces = std::max(maxTraces, s.traces); maxBalls = std::max(maxBalls, balls);
        }
    }
    std::fclose(f);
    std::printf("rounds: %ld rounds, up to %d balls; %ld balls, %ld breaks, %ld traces in total; %.1f traces per round on average, %ld at most\n",
                rounds, maxBalls, totalBalls, totalBreaks, totalTraces, static_cast<double>(totalTraces) / static_cast<double>(rounds), maxTraces);
    return 0;
}

// ---- scale.dat ----------------------------------------------------------------------------------

int writeScale(const char* out) {
    const ReplayData rec = loadGameRecord(VOLLEY_FIXTURE, 0);
    const ReplayRound* rr = rec.ok ? firedRound(rec, VOLLEY_ROUND) : nullptr;
    if (!rr) return 1;
    std::FILE* f = std::fopen(out, "w");
    if (!f) { std::fprintf(stderr, "figdata: cannot write %s\n", out); return 1; }
    std::fprintf(f, "balls events traces contacts inflight steps ms\n");
    for (const long balls : SCALE_COUNTS) {
        const double blockScale = static_cast<double>(balls) / VOLLEY_ROUND;
        // One instrumented run: the distance flown by all balls (what a per-ball stepper pays for) and
        // the peak number of balls in flight.
        Game g = seeded(rec, *rr, static_cast<int>(balls), blockScale);
        double flown = 0.0;
        long inFlight = 0, peak = 0, traced = 0;
        g.setEventSink([&](const SimEvent& e) {
            if (e.kind == SimEvent::Kind::Spawn) peak = std::max(peak, ++inFlight);
            if (e.kind == SimEvent::Kind::Land || e.kind == SimEvent::Kind::CapEnd) { --inFlight; flown += e.pathTime; }
            long stored = 0;                                // contacts computed = contacts stored - prefixes copied
            for (const auto& path : g.getPaths()) stored += static_cast<long>(path->collisions.size());
            traced = stored - g.getVolleyStats().prefixCollisionsCopied;
        });
        g.launchBall(rr->firedDir);
        resolve(g);
        const VolleyStats stats = g.getVolleyStats();
        // Timed runs without the sink: the median of nine.
        std::vector<double> ms;
        for (int run = 0; run < 9; ++run) {
            Game t = seeded(rec, *rr, static_cast<int>(balls), blockScale);
            const auto t0 = std::chrono::steady_clock::now();
            t.launchBall(rr->firedDir);
            resolve(t);
            ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        }
        std::sort(ms.begin(), ms.end());
        std::fprintf(f, "%ld %ld %ld %ld %ld %.0f %.3f\n", balls, stats.events, stats.traces, traced, peak, flown / STEP, ms[ms.size() / 2]);
        std::printf("scale: %6ld balls  %8ld events  %ld traces (%ld contacts)  %ld in flight at peak  %.3g stepped updates  %.3f ms\n",
                    balls, stats.events, stats.traces, traced, peak, flown / STEP, ms[ms.size() / 2]);
    }
    std::fclose(f);
    return 0;
}

} // namespace

int main() {
    int rc = 0;
    rc += writeVolley("docs/paper/figures/volley.tex");
    rc += writeBranch("docs/paper/figures/branch.tex");
    rc += writeRounds("docs/paper/figures/rounds.dat");
    rc += writeScale("docs/paper/figures/scale.dat");
    return rc == 0 ? 0 : 1;
}
