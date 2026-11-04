// volley_stats -- how much work the shared-path engine does per volley, measured on recorded games
// (or on a synthetic high-score board). raylib-free. The numbers in docs/WHITEPAPER.md come from here.
//
// Build (from the repo root):
//   g++ -std=c++17 -O2 -Isrc src/physics.cpp src/game.cpp src/game_log.cpp tests/volley_stats.cpp -o build/volley_stats
// Run:
//   build/volley_stats [--dt 0.025 | --dt 0 (sprint)] [--every N] tests/fixtures/not_enough_balls_game_10.json ...
//       per fired round: balls, blocks broken, traces (computeBallPath calls), peak live paths,
//       prefix collisions copied, events processed, update() calls, peak balls in flight
//   build/volley_stats --scale 100,300,1000,3000 [--round 91] tests/fixtures/not_enough_balls_game_10.json
//       time one volley at each score on that round's board (block values scaled with the score)

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "game.h"
#include "game_log.h"

namespace {

Game seeded(const ReplayData& rec, const ReplayRound& rr, int score, double blockScale) {
    Game g(rec.gridDim, rec.blockWidth, rec.ballRadius, rec.ballStart);
    g.setParticlesEnabled(false);
    g.setRowShiftAnimEnabled(false);
    g.setScore(score);
    for (int y = 0; y < rec.gridDim.y; ++y)
        for (int x = 0; x < rec.gridDim.x; ++x) {
            const size_t idx = (size_t)y * (size_t)rec.gridDim.x + (size_t)x;
            const unsigned int v = idx < rr.blocks.size() ? rr.blocks[idx] : 0u;
            g.setBlock(x, y, v ? (unsigned int)(v * blockScale) : 0u);
        }
    g.setBallStartPos(rr.firedPos);
    return g;
}

void runVolley(Game& g, const Vec2D<double>& dir, double dt) {
    g.launchBall(dir);
    long guard = 0;
    if (dt <= 0.0) { while (g.isVolleyInProgress() && guard++ < 200000000L) g.sprintVolley(200000); return; }   // --dt 0: sprint
    while (g.isVolleyInProgress() && guard++ < 200000000L) g.update(dt);
}

int statsFile(const std::string& path, double dt, int every) {
    ReplayData rec = loadGameRecord(path.c_str(), 0);
    if (!rec.ok) { std::printf("could not load %s\n", path.c_str()); return 1; }
    std::printf("%s\n%-6s %-6s %-7s %-7s %-8s %-9s %-8s %-8s %-9s\n", path.c_str(),
                "round", "balls", "breaks", "traces", "maxPaths", "prefixCpy", "events", "updates", "maxBalls");
    long tBalls = 0, tBreaks = 0, tTraces = 0, tPrefix = 0, tEvents = 0, tUpdates = 0; int rounds = 0;
    for (const ReplayRound& rr : rec.rounds) {
        if (!(rr.firedDir.x != 0.0 || rr.firedDir.y != 0.0)) continue;
        const int score = rr.roundIndex + 1;
        Game g = seeded(rec, rr, score, 1.0);
        runVolley(g, rr.firedDir, dt);
        const VolleyStats& s = g.getVolleyStats();
        ++rounds; tBalls += score; tBreaks += s.blockBreaks; tTraces += s.traces; tPrefix += s.prefixCollisionsCopied;
        tEvents += s.events; tUpdates += s.updates;
        if (every > 0 && (rounds == 1 || rounds % every == 0))
            std::printf("%-6d %-6d %-7ld %-7ld %-8zu %-9ld %-8ld %-8ld %-9zu\n", score, score, s.blockBreaks, s.traces,
                        s.maxLivePaths, s.prefixCollisionsCopied, s.events, s.updates, s.maxActiveBalls);
    }
    std::printf("TOTAL rounds=%d balls=%ld breaks=%ld traces=%ld (%.2f per break, %.3f per ball) prefixCopied=%ld events=%ld updates=%ld\n\n",
                rounds, tBalls, tBreaks, tTraces, tBreaks ? (double)tTraces / (double)tBreaks : 0.0,
                tBalls ? (double)tTraces / (double)tBalls : 0.0, tPrefix, tEvents, tUpdates);
    return 0;
}

int scaleRun(const std::string& path, const std::string& scores, int round, double dt) {
    ReplayData rec = loadGameRecord(path.c_str(), 0);
    if (!rec.ok) { std::printf("could not load %s\n", path.c_str()); return 1; }
    const ReplayRound* rr = nullptr;
    for (const ReplayRound& r : rec.rounds) if (r.roundIndex + 1 == round && (r.firedDir.x != 0.0 || r.firedDir.y != 0.0)) rr = &r;
    if (!rr) { std::printf("round %d not found / not fired in %s\n", round, path.c_str()); return 1; }
    std::printf("%s round %d scaled:\n%-7s %-9s %-8s %-9s %-9s %-10s\n", path.c_str(), round, "score", "updates", "traces", "events", "maxBalls", "time(ms)");
    std::string s = scores;
    for (char& ch : s) if (ch == ',') ch = ' ';
    for (const char* p = s.c_str(); *p; ) {
        char* end = nullptr; const long score = std::strtol(p, &end, 10);
        if (end == p) break;
        p = end;
        Game g = seeded(rec, *rr, (int)score, (double)score / (double)round);
        const auto t0 = std::chrono::steady_clock::now();
        runVolley(g, rr->firedDir, dt);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        const VolleyStats& st = g.getVolleyStats();
        std::printf("%-7ld %-9ld %-8ld %-9ld %-9zu %-10.1f\n", score, st.updates, st.traces, st.events, st.maxActiveBalls, ms);
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    double dt = 0.025; int every = 10; int round = 91; std::string scale; std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto need = [&](const char* what) { if (i + 1 >= argc) { std::fprintf(stderr, "%s needs a value\n", what); std::exit(2); } return std::string(argv[++i]); };
        if (a == "--dt") dt = std::atof(need("--dt").c_str());
        else if (a == "--every") every = std::atoi(need("--every").c_str());
        else if (a == "--round") round = std::atoi(need("--round").c_str());
        else if (a == "--scale") scale = need("--scale");
        else if (a.rfind("--", 0) == 0) { std::fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
        else files.push_back(a);
    }
    if (files.empty()) { std::printf("usage: volley_stats [--dt X] [--every N] [--scale s1,s2,.. [--round R]] <record.json>...\n"); return 2; }
    int rc = 0;
    for (const std::string& f : files) rc += scale.empty() ? statsFile(f, dt, every) : scaleRun(f, scale, round, dt);
    return rc == 0 ? 0 : 1;
}
