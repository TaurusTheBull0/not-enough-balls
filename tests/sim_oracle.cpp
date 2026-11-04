// sim_oracle -- an INDEPENDENT reference simulation of a volley, compared event by event against
// the shared-path engine (Game::update). raylib-free.
//
// The reference simulates every ball on its own: each ball carries its own position, direction and
// path time, its next contact is re-queried with firstBlockHit from its own last contact, every
// in-flight ball is re-queried after a block breaks, and events are processed in global time order
// (ties: spawns before collisions, then lower ball id). It shares only the collision primitive
// (firstBlockHit) and the record reader with the engine -- no Path, no prefix sharing, no heap.
//
// Build (from the repo root):
//   g++ -std=c++17 -O2 -Isrc src/physics.cpp src/game.cpp src/game_log.cpp tests/sim_oracle.cpp -o build/sim_oracle
// Run:
//   build/sim_oracle [--engine frame|sprint] [--dt 0.025] [--tol 0] [--round N] [--max-report 10]
//                    [--trace] tests/fixtures/*.json
//   --tol 0 (default): every event must match EXACTLY (kind, ball, block, time, position, path time).
//   --tol T: numeric fields may differ by up to T; the first larger mismatch is classified as
//            ORDER (two adjacent events swapped: a window-ordering difference), DRIFT (same event,
//            numbers differ: a trace seeded from a different point) or DIVERGE (anything else).
// Exit code 0 = every fired round of every file matches.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <limits>
#include <string>
#include <vector>

#include "physics.h"
#include "game.h"
#include "game_log.h"

namespace {

constexpr double INF = std::numeric_limits<double>::infinity();
constexpr double SPAWN_INTERVAL = 1.0;   // Game::launchBall's default spacing

struct Ev {
    SimEvent::Kind kind;
    double absTime;
    int ballId;
    Vec2D<int> block;
    Vec2D<double> pos, dir;
    double pathTime;
};

const char* kindName(SimEvent::Kind k) {
    switch (k) {
        case SimEvent::Kind::Spawn:  return "spawn";
        case SimEvent::Kind::Hit:    return "hit";
        case SimEvent::Kind::Break:  return "break";
        case SimEvent::Kind::Wall:   return "wall";
        case SimEvent::Kind::Land:   return "land";
        case SimEvent::Kind::CapEnd: return "capend";
    }
    return "?";
}

struct Outcome {
    std::vector<Ev> events;
    std::vector<unsigned int> grid;
    long spawns = 0, hits = 0, breaks = 0, walls = 0, landings = 0, capEnds = 0, staleHits = 0;
    long localityViolations = 0;   // oracle only: a ball NOT heading to the broken block got a different next contact
    bool docked = false; Vec2D<double> dock; int dockBall = -1;
    std::vector<double> landX, pathLen;   // by ball id; NaN = never landed
};

void note(Outcome& o, const Ev& e) {
    o.events.push_back(e);
    switch (e.kind) {
        case SimEvent::Kind::Spawn:  ++o.spawns; break;
        case SimEvent::Kind::Hit:    ++o.hits; break;
        case SimEvent::Kind::Break:  ++o.breaks; break;
        case SimEvent::Kind::Wall:   ++o.walls; break;
        case SimEvent::Kind::CapEnd: ++o.capEnds; break;
        case SimEvent::Kind::Land:
            ++o.landings;
            if (e.ballId >= 0 && (size_t)e.ballId < o.landX.size()) { o.landX[(size_t)e.ballId] = e.pos.x; o.pathLen[(size_t)e.ballId] = e.pathTime; }
            if (!o.docked) { o.docked = true; o.dock = e.pos; o.dockBall = e.ballId; }
            break;
    }
}

bool sameCollision(const Collision& a, const Collision& b) {
    return a.pos.x == b.pos.x && a.pos.y == b.pos.y && a.dir.x == b.dir.x && a.dir.y == b.dir.y
        && a.time == b.time && a.block.x == b.block.x && a.block.y == b.block.y;
}

// ---------------------------------------------------------------------------------------------
// The reference simulator.
// ---------------------------------------------------------------------------------------------
Outcome runOracle(const ReplayData& rec, const ReplayRound& rr, int score, int maxBounces) {
    struct OBall {
        int id = 0; Vec2D<double> pos, dir; double tPath = 0.0, spawnTime = 0.0;
        bool inFlight = true; int bounces = 0; Collision next; bool hasNext = false;
    };
    const int cells = rec.gridDim.x * rec.gridDim.y;
    Outcome out;
    out.grid = rr.blocks; out.grid.resize((size_t)cells, 0u);
    out.landX.assign((size_t)score, NAN); out.pathLen.assign((size_t)score, NAN);
    std::vector<OBall> balls; balls.reserve((size_t)score);

    auto query = [&](OBall& b) {
        b.hasNext = firstBlockHit(b.pos, b.dir, rec.ballRadius, out.grid.data(), rec.gridDim, rec.blockWidth, b.next);
    };
    auto absNext = [&](const OBall& b) { return b.spawnTime + (b.tPath + b.next.time); };

    int k = 0;   // next ball to spawn
    for (;;) {
        const double tSpawn = k < score ? static_cast<double>(k) * SPAWN_INTERVAL : INF;
        int best = -1; double tColl = INF;
        for (size_t i = 0; i < balls.size(); ++i) {            // balls are in id order: strict < keeps the lowest id on ties
            const OBall& b = balls[i];
            if (!b.inFlight || !b.hasNext) continue;
            const double t = absNext(b);
            if (t < tColl) { tColl = t; best = (int)i; }
        }
        if (tSpawn == INF && best < 0) break;
        if (tSpawn <= tColl) {                                    // spawns win ties
            OBall b; b.id = k; b.pos = rr.firedPos; b.dir = rr.firedDir; b.spawnTime = tSpawn;
            note(out, Ev{ SimEvent::Kind::Spawn, tSpawn, k, Vec2D<int>(-2, -2), b.pos, b.dir, 0.0 });
            query(b);
            if (!b.hasNext) b.inFlight = false;
            balls.push_back(b);
            ++k;
            continue;
        }
        OBall& b = balls[(size_t)best];
        const Collision c = b.next;
        b.pos = c.pos; b.dir = c.dir; b.tPath += c.time; ++b.bounces;
        const double tAbs = b.spawnTime + b.tPath;
        if (c.block.x >= 0) {
            unsigned int& v = out.grid[(size_t)c.block.y * (size_t)rec.gridDim.x + (size_t)c.block.x];
            if (v > 0) {
                --v;
                if (v == 0) {
                    note(out, Ev{ SimEvent::Kind::Break, tAbs, b.id, c.block, c.pos, c.dir, b.tPath });
                    const Vec2D<int> D = c.block;
                    for (OBall& j : balls) {                       // naive: every in-flight ball re-queried
                        if (!j.inFlight || j.id == b.id) continue;
                        const Collision old = j.next; const bool hadNext = j.hasNext;
                        query(j);
                        const bool wasHeadingToD = hadNext && old.block.x == D.x && old.block.y == D.y;
                        if (hadNext && !wasHeadingToD && !(j.hasNext && sameCollision(old, j.next))) ++out.localityViolations;
                        if (!j.hasNext) j.inFlight = false;
                    }
                } else {
                    note(out, Ev{ SimEvent::Kind::Hit, tAbs, b.id, c.block, c.pos, c.dir, b.tPath });
                }
            } else {
                ++out.staleHits;
            }
        } else if (c.block.y <= 2) {
            note(out, Ev{ SimEvent::Kind::Wall, tAbs, b.id, c.block, c.pos, c.dir, b.tPath });
        } else {
            note(out, Ev{ SimEvent::Kind::Land, tAbs, b.id, c.block, c.pos, c.dir, b.tPath });
            b.inFlight = false;
        }
        if (b.inFlight) {
            if (b.bounces >= maxBounces) {
                note(out, Ev{ SimEvent::Kind::CapEnd, tAbs, b.id, c.block, c.pos, c.dir, b.tPath });
                b.inFlight = false;
            } else {
                query(b);
                if (!b.hasNext) b.inFlight = false;
            }
        }
    }
    return out;
}

// ---------------------------------------------------------------------------------------------
// The engine, driven to volley end (fresh Game per round, seeded exactly like the Debug page).
// ---------------------------------------------------------------------------------------------
struct EngineMode { bool sprint = false; double dt = 0.025; long budget = 200000; };

Outcome runEngine(const ReplayData& rec, const ReplayRound& rr, int score, const EngineMode& mode, VolleyStats* statsOut) {
    Game g(rec.gridDim, rec.blockWidth, rec.ballRadius, rec.ballStart);
    g.setParticlesEnabled(false);
    g.setRowShiftAnimEnabled(false);
    g.setScore(score);
    for (int y = 0; y < rec.gridDim.y; ++y)
        for (int x = 0; x < rec.gridDim.x; ++x) {
            const size_t idx = (size_t)y * (size_t)rec.gridDim.x + (size_t)x;
            g.setBlock(x, y, idx < rr.blocks.size() ? rr.blocks[idx] : 0u);
        }
    g.setBallStartPos(rr.firedPos);
    Outcome out;
    out.landX.assign((size_t)score, NAN); out.pathLen.assign((size_t)score, NAN);
    g.setEventSink([&](const SimEvent& e) { note(out, Ev{ e.kind, e.absTime, e.ballId, e.block, e.pos, e.dir, e.pathTime }); });
    g.launchBall(rr.firedDir);
    long guard = 0;
    while (g.isVolleyInProgress() && guard++ < 200000000L) {
        if (mode.sprint) g.sprintVolley(mode.budget);   // a small --budget exercises the cut/resume path
        else g.update(mode.dt);
    }
    out.grid = g.getBlocks();
    out.staleHits = g.getVolleyStats().staleHits;
    if (statsOut) *statsOut = g.getVolleyStats();
    return out;
}

// ---------------------------------------------------------------------------------------------
// Comparison.
// ---------------------------------------------------------------------------------------------
bool near(double a, double b, double tol) {
    if (std::isnan(a) && std::isnan(b)) return true;
    return tol == 0.0 ? a == b : std::fabs(a - b) <= tol;
}
bool sameIdentity(const Ev& a, const Ev& b) {
    return a.kind == b.kind && a.ballId == b.ballId && a.block.x == b.block.x && a.block.y == b.block.y;
}
bool sameNumbers(const Ev& a, const Ev& b, double tol) {
    return near(a.absTime, b.absTime, tol) && near(a.pos.x, b.pos.x, tol) && near(a.pos.y, b.pos.y, tol)
        && near(a.dir.x, b.dir.x, tol) && near(a.dir.y, b.dir.y, tol) && near(a.pathTime, b.pathTime, tol);
}
bool sameEv(const Ev& a, const Ev& b, double tol) { return sameIdentity(a, b) && sameNumbers(a, b, tol); }

std::string evStr(const Ev& e) {
    char buf[200];
    std::snprintf(buf, sizeof buf, "%-6s ball %3d block (%2d,%2d) t=%.12g pos=(%.9f,%.9f)",
                  kindName(e.kind), e.ballId, e.block.x, e.block.y, e.absTime, e.pos.x, e.pos.y);
    return buf;
}

struct RoundReport {
    std::string cls;        // "" = clean, else ORDER / DRIFT / DIVERGE / LENGTH / AGGREGATE
    size_t index = 0;
    std::string detail;
    bool aggregatesOk = true;
    long localityViolations = 0;
};

RoundReport compareRound(const Outcome& O, const Outcome& E, double tol) {
    RoundReport r;
    r.localityViolations = O.localityViolations;
    const size_t n = std::min(O.events.size(), E.events.size());
    for (size_t i = 0; i < n; ++i) {
        if (sameEv(O.events[i], E.events[i], tol)) continue;
        r.index = i;
        const bool swapped = i + 1 < n && sameEv(O.events[i], E.events[i + 1], tol) && sameEv(O.events[i + 1], E.events[i], tol);
        if (swapped) r.cls = "ORDER";
        else if (sameIdentity(O.events[i], E.events[i])) r.cls = "DRIFT";
        else r.cls = "DIVERGE";
        r.detail = "  oracle: " + evStr(O.events[i]) + "\n  engine: " + evStr(E.events[i]);
        break;
    }
    if (r.cls.empty() && O.events.size() != E.events.size()) {
        r.cls = "LENGTH"; r.index = n;
        r.detail = "  oracle has " + std::to_string(O.events.size()) + " events, engine " + std::to_string(E.events.size());
    }
    // aggregates (reported even when the sequence already differs)
    bool ok = O.grid == E.grid && O.spawns == E.spawns && O.hits == E.hits && O.breaks == E.breaks
           && O.walls == E.walls && O.landings == E.landings && O.capEnds == E.capEnds
           && O.staleHits == E.staleHits && O.docked == E.docked && O.dockBall == E.dockBall
           && near(O.dock.x, E.dock.x, tol) && near(O.dock.y, E.dock.y, tol);
    for (size_t b = 0; ok && b < O.landX.size(); ++b) ok = near(O.landX[b], E.landX[b], tol) && near(O.pathLen[b], E.pathLen[b], tol);
    r.aggregatesOk = ok;
    if (r.cls.empty() && !ok) { r.cls = "AGGREGATE"; r.detail = "  events match but the final grid / counts / landings differ"; }
    return r;
}

struct Options {
    EngineMode mode; double tol = 0.0; int onlyRound = -1; int maxReport = 10; bool trace = false;
    std::vector<std::string> files;
};

int runFile(const std::string& path, const Options& opt, long& totalRounds, long& totalClean) {
    ReplayData rec = loadGameRecord(path.c_str(), 0);
    if (!rec.ok) { std::printf("FAIL  %s: could not load/parse record\n", path.c_str()); return 1; }
    long rounds = 0, clean = 0, order = 0, drift = 0, diverge = 0, other = 0, aggOnly = 0, locality = 0;
    int reported = 0;
    for (const ReplayRound& rr : rec.rounds) {
        if (!(rr.firedDir.x != 0.0 || rr.firedDir.y != 0.0)) continue;   // unfired setup sentinel
        if (opt.onlyRound >= 0 && rr.roundIndex + 1 != opt.onlyRound) continue;
        const int score = rr.roundIndex + 1;
        ++rounds;
        Outcome O = runOracle(rec, rr, score, MAX_PATH_BOUNCES);
        VolleyStats st;
        Outcome E = runEngine(rec, rr, score, opt.mode, &st);
        RoundReport rep = compareRound(O, E, opt.tol);
        locality += rep.localityViolations;
        if (opt.trace) {
            std::printf("--- %s round %d: %zu oracle events, %zu engine events\n", path.c_str(), score, O.events.size(), E.events.size());
            const size_t n = std::max(O.events.size(), E.events.size());
            for (size_t i = 0; i < n; ++i)
                std::printf("%5zu | %-78s | %s\n", i, i < O.events.size() ? evStr(O.events[i]).c_str() : "",
                            i < E.events.size() ? evStr(E.events[i]).c_str() : "");
        }
        if (rep.cls.empty()) { ++clean; continue; }
        if (rep.cls == "ORDER") ++order; else if (rep.cls == "DRIFT") ++drift; else if (rep.cls == "DIVERGE") ++diverge; else ++other;
        if (rep.aggregatesOk) ++aggOnly;
        if (reported++ < opt.maxReport)
            std::printf("MISMATCH %-9s %s round %d (score %d) at event %zu%s\n%s\n", rep.cls.c_str(), path.c_str(), score, score,
                        rep.index, rep.aggregatesOk ? " [final grid/counts/landings still agree]" : "", rep.detail.c_str());
    }
    totalRounds += rounds; totalClean += clean;
    std::printf("%-5s %s: %ld fired rounds, %ld exact, %ld ORDER, %ld DRIFT, %ld DIVERGE, %ld other"
                " (%ld of the mismatches agree on the final outcome), %ld locality violations\n",
                clean == rounds ? "OK" : "DIFF", path.c_str(), rounds, clean, order, drift, diverge, other, aggOnly, locality);
    return clean == rounds ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&](const char* what) { if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a value\n", what); std::exit(2); } return std::string(argv[++i]); };
        if (a == "--engine") { const std::string m = need("--engine"); opt.mode.sprint = (m == "sprint"); }
        else if (a == "--dt") opt.mode.dt = std::atof(need("--dt").c_str());
        else if (a == "--budget") opt.mode.budget = std::atol(need("--budget").c_str());
        else if (a == "--tol") opt.tol = std::atof(need("--tol").c_str());
        else if (a == "--round") opt.onlyRound = std::atoi(need("--round").c_str());
        else if (a == "--max-report") opt.maxReport = std::atoi(need("--max-report").c_str());
        else if (a == "--trace") opt.trace = true;
        else if (a.rfind("--", 0) == 0) { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
        else opt.files.push_back(a);
    }
    if (opt.files.empty()) {
        std::printf("usage: sim_oracle [--engine frame|sprint] [--dt X] [--budget N] [--tol T] [--round N] [--max-report K] [--trace] <record.json>...\n");
        return 2;
    }
    std::printf("engine: %s%s, tolerance %g\n", opt.mode.sprint ? "sprint" : "frame dt=", opt.mode.sprint ? "" : std::to_string(opt.mode.dt).c_str(), opt.tol);
    int failures = 0; long rounds = 0, clean = 0;
    for (const std::string& f : opt.files) failures += runFile(f, opt, rounds, clean);
    std::printf("TOTAL %ld fired rounds, %ld exact matches\n", rounds, clean);
    return failures == 0 ? 0 : 1;
}
