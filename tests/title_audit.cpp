// Title-mark harness (raylib-free). Pins src/title_mark.* against the design it was drawn from:
//   (a) the rasterizer measures areas exactly (a disc comes out as pi r^2),
//   (b) both lines of the mark start and finish on the same ink edges, the cap lines and the lowest
//       ink are where the design puts them, and the g never touches "Balls",
//   (c) the counters of the letters are open and the stems are solid (contours cut holes),
//   (d) the bouncing ball's raster sits on the frame's pixel grid at its rest position, and the
//       lower line's raster keeps one rectangle while the word swells inside it,
//   (e) the bounce: at rest between bounces, a throw to the apex and back, a small thump on landing,
//   (f) the trail: under the ball on the way up, over it on the way down, spread with its speed,
//   (g) the lower line's answer: the swell and the ripple start at the landing and both die out.
//
//   build/title_audit                       run the checks (exit code 0 = clean)
//   build/title_audit --dump DIR [HEIGHT [FPS]]
//                                           also write DIR/title_rest.pgm and one title_NNN.pgm per
//                                           frame from a launch until the lower line is back at rest
//                                           (white ink on black, HEIGHT px tall, default 268; FPS
//                                           frames a second, default 60), to look at the animation
//                                           without a display
#include "title_mark.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { ++failures; std::printf("FAIL: %s\n", what); }
}
void checkNear(double got, double want, double tol, const char* what) {
    if (!(std::fabs(got - want) <= tol)) {
        ++failures;
        std::printf("FAIL: %s (got %.4f, want %.4f +/- %.4f)\n", what, got, want, tol);
    }
}

// Coverage at a FRAME pixel (0 outside the raster).
unsigned char at(const title::Raster& r, int fx, int fy) {
    const int x = fx - r.x, y = fy - r.y;
    if (x < 0 || y < 0 || x >= r.w || y >= r.h) return 0;
    return r.a[static_cast<size_t>(y) * static_cast<size_t>(r.w) + static_cast<size_t>(x)];
}

// Sub-pixel ink extent, in frame pixels: the outermost partly covered pixels count by their coverage.
struct Extent { double left = 1e9, right = -1e9, top = 1e9, bottom = -1e9; bool any = false; };
Extent inkExtent(const title::Raster& r) {
    Extent e;
    for (int fy = r.y; fy < r.y + r.h; ++fy) {
        int first = -1, last = -1;
        unsigned char rowMax = 0;
        for (int fx = r.x; fx < r.x + r.w; ++fx) {
            const unsigned char v = at(r, fx, fy);
            if (v != 0) { if (first < 0) first = fx; last = fx; rowMax = std::max(rowMax, v); }
        }
        if (first < 0) continue;
        e.any = true;
        e.left = std::min(e.left, first + 1.0 - at(r, first, fy) / 255.0);
        e.right = std::max(e.right, last + at(r, last, fy) / 255.0);
        e.top = std::min(e.top, fy + 1.0 - rowMax / 255.0);
        e.bottom = std::max(e.bottom, fy + rowMax / 255.0);
    }
    return e;
}

double area(const title::Raster& r) {
    double sum = 0.0;
    for (unsigned char v : r.a) sum += v;
    return sum / 255.0;
}

// The frame as the menu draws it (ink = white, source-over): the upper line, the lower line at the
// pose's scale with the ripple's ink, the trail from its oldest echo to its newest, then the ball.
// The ball raster is sampled linearly in y, as the GPU does at a fractional height.
std::vector<unsigned char> compose(int frameH, const title::Pose& pose, int& w) {
    const title::Raster upper = title::rasterizeUpper(frameH);
    const title::Raster lower = title::rasterizeLower(frameH, 1.0 + pose.swell);
    const title::Raster ball = title::rasterizeBall(frameH);
    w = upper.w;
    const double unitsPerPx = title::FRAME_H / frameH;
    std::vector<double> img(static_cast<size_t>(w) * static_cast<size_t>(frameH), 0.0);
    auto blend = [&](int fx, int fy, double cov) {
        if (fx < 0 || fy < 0 || fx >= w || fy >= frameH || cov <= 0.0) return;
        double& px = img[static_cast<size_t>(fy) * static_cast<size_t>(w) + static_cast<size_t>(fx)];
        px = px + (1.0 - px) * cov;
    };
    for (int fy = 0; fy < frameH; ++fy)
        for (int fx = 0; fx < w; ++fx) {
            blend(fx, fy, at(upper, fx, fy) / 255.0);
            blend(fx, fy, at(lower, fx, fy) / 255.0 * title::lowerInk(pose, (fx + 0.5) * unitsPerPx));
        }
    const double liftPx = title::HOP_LIFT * frameH / title::FRAME_H;
    auto stamp = [&](double lift, double opacity) {
        if (opacity <= 0.0) return;
        const double top = ball.y - lift * liftPx;
        const int rowShift = static_cast<int>(std::floor(top));
        const double frac = top - rowShift;   // raster row r lands (1-frac) on frame row rowShift+r, frac on the next
        for (int y = 0; y <= ball.h; ++y)
            for (int x = 0; x < ball.w; ++x) {
                const double here = at(ball, ball.x + x, ball.y + y), above = at(ball, ball.x + x, ball.y + y - 1);
                blend(ball.x + x, rowShift + y, ((1.0 - frac) * here + frac * above) / 255.0 * opacity);
            }
    };
    for (int i = title::TRAIL_COUNT - 1; i >= 0; --i)
        if (std::fabs(pose.trail[i] - pose.lift) > 1e-9) stamp(pose.trail[i], title::TRAIL[i].opacity);
    stamp(pose.lift, 1.0);
    std::vector<unsigned char> out(img.size());
    for (size_t i = 0; i < img.size(); ++i) out[i] = static_cast<unsigned char>(std::lround(255.0 * std::clamp(img[i], 0.0, 1.0)));
    return out;
}

bool writePgm(const std::string& path, const std::vector<unsigned char>& px, int w, int h) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f << "P5\n" << w << " " << h << "\n255\n";
    f.write(reinterpret_cast<const char*>(px.data()), static_cast<std::streamsize>(px.size()));
    return static_cast<bool>(f);
}

} // namespace

int main(int argc, char** argv) {
    using namespace title;
    const double launch = HOP_FIRST_DELAY, apex = launch + HOP_AIR / 2.0, landing = launch + HOP_AIR;

    // (a) exact areas: the ball raster is one disc; (d) it sits on the frame's grid at rest
    for (int frameH : { 150, 268, 892 }) {
        const Raster ball = rasterizeBall(frameH);
        const double r = BALL_RADIUS * frameH / FRAME_H;
        checkNear(area(ball) / (3.14159265358979323846 * r * r), 1.0, 0.002, "disc area is pi r^2");
        double sx = 0.0, sy = 0.0, sum = 0.0;
        for (int y = 0; y < ball.h; ++y)
            for (int x = 0; x < ball.w; ++x) {
                const double v = ball.a[static_cast<size_t>(y) * static_cast<size_t>(ball.w) + static_cast<size_t>(x)];
                sx += v * (x + 0.5); sy += v * (y + 0.5); sum += v;
            }
        checkNear(ball.x + sx / sum, BALL2_X * frameH / FRAME_H, 0.02, "ball raster centroid x");
        checkNear(ball.y + sy / sum, BALL_REST_Y * frameH / FRAME_H, 0.02, "ball raster centroid y");
        check(ball.a.front() == 0 && ball.a.back() == 0, "ball raster has a clear border");
    }

    // (b) the design's measurements, at 1:1 (one pixel per design unit)
    {
        const int H = static_cast<int>(FRAME_H);
        const Raster up = rasterizeUpper(H), lo = rasterizeLower(H, 1.0);
        check(up.x == 0 && up.y == 0 && up.w == static_cast<int>(FRAME_W), "1:1 upper raster spans the frame's width");
        const Extent u = inkExtent(up), l = inkExtent(lo);
        checkNear(u.left,  INK_LEFT,  0.15, "upper line: left ink edge");
        checkNear(u.right, INK_RIGHT, 0.15, "upper line: right ink edge");
        checkNear(l.left,  INK_LEFT,  0.15, "lower line: left ink edge");
        checkNear(l.right, INK_RIGHT, 0.15, "lower line: right ink edge");
        checkNear(u.top,    35.510, 0.15, "upper cap line");
        checkNear(u.bottom, 282.196, 0.15, "lowest point of the g");
        checkNear(l.top,    LOWER_TOP, 0.15, "lower cap line");
        checkNear(l.bottom, LOWER_BOTTOM, 0.15, "lowest ink of the lower line");
        check(u.bottom < l.top - 20.0, "clear gap between the g and Balls");
        checkNear(INK_LEFT, FRAME_W - INK_RIGHT, 1e-9, "the ink is centered in the frame");
        // the first ball: solid, round, sitting on the baseline like an o
        check(at(up, 308, 160) == 255, "first ball is solid at its center");
        check(at(up, 308, 81) != 0 && at(up, 308, 80) == 0, "first ball's top is at 81.14");
        check(at(up, 992, 160) == 0, "the second o is not in the upper raster: it is the moving ball");
        // (c) stems solid, counters open
        check(at(up, 58, 140) == 255,   "N left stem is solid");
        check(at(up, 610, 140) == 255,  "E stem is solid");
        check(at(up, 700, 97) == 0 && at(up, 700, 178) == 0, "E arms stay apart");
        check(at(up, 826, 200) == 0,    "n arch is open");
        check(at(up, 1160, 120) == 0,   "u is open at the top");
        check(at(up, 1448, 60) == 255,  "h ascender is solid");
        check(at(up, 1497, 200) == 0,   "h arch is open");
        check(at(lo, 58, 541) == 255,   "B stem is solid");
        check(at(lo, 198, 451) == 0,    "B upper counter is open");
        check(at(lo, 218, 701) == 0,    "B lower counter is open");
        check(at(lo, 640, 731) == 0,    "a bowl is open");
        check(at(lo, 933, 641) == 255 && at(lo, 1108, 641) == 255, "both l stems are solid");
        check(at(lo, 1021, 641) == 0,   "the two l's stay apart");
    }

    // (d) the lower line swells inside one rectangle; at a menu size the ink is as wide as designed
    {
        const Raster rest = rasterizeLower(268, 1.0), grown = rasterizeLower(268, 1.0 + SWELL_AMOUNT);
        check(rest.x == grown.x && rest.y == grown.y && rest.w == grown.w && rest.h == grown.h, "lower raster keeps its rectangle");
        const Extent a = inkExtent(rest), b = inkExtent(grown);
        const double inkW = (INK_RIGHT - INK_LEFT) * 268.0 / FRAME_H;
        checkNear(a.right - a.left, inkW, 0.1, "lower ink width at rest");
        checkNear(b.right - b.left, inkW * (1.0 + SWELL_AMOUNT), 0.1, "lower ink width at full swell");
        checkNear((a.left + a.right) / 2.0, (b.left + b.right) / 2.0, 0.05, "the swell is centered");
        bool clear = true;
        for (int x = 0; x < grown.w; ++x)
            clear = clear && at(grown, grown.x + x, grown.y) == 0 && at(grown, grown.x + x, grown.y + grown.h - 1) == 0;
        for (int y = 0; y < grown.h; ++y)
            clear = clear && at(grown, grown.x, grown.y + y) == 0 && at(grown, grown.x + grown.w - 1, grown.y + y) == 0;
        check(clear, "full swell stays inside the lower raster");
        const Extent u = inkExtent(rasterizeUpper(268));
        checkNear(u.right - u.left, inkW, 0.1, "upper ink width at a menu size");
    }

    // (e) the bounce
    {
        const Pose rest = poseAt(0.0);
        check(rest.lift == 0.0 && rest.swell == 0.0 && rest.sinceLanding < 0.0, "at rest when the menu appears");
        check(poseAt(launch - 1e-6).lift == 0.0, "still at rest just before the first launch");
        checkNear(poseAt(apex).lift, 1.0, 1e-9, "apex lift");
        checkNear(poseAt(apex + HOP_INTERVAL).lift, 1.0, 1e-9, "the bounce repeats every HOP_INTERVAL");
        checkNear(poseAt(landing).lift, 0.0, 1e-9, "back on the baseline at the landing");
        checkNear(poseAt(landing + THUMP_AIR / 2.0).lift, THUMP_LIFT, 1e-9, "the thump's apex");
        checkNear(THUMP_AIR, HOP_AIR * std::sqrt(THUMP_LIFT), 0.002, "the thump falls under the same gravity");
        check(poseAt(landing + THUMP_AIR + 1e-6).lift == 0.0, "at rest after the thump");
        check(HOP_LIFT > CAP_LINE_LIFT, "the apex clears the cap line");
        check(BALL_REST_Y - BALL_RADIUS - HOP_LIFT > 0.0, "the apex stays inside the frame");
        bool inRange = true;
        double prev = 0.0, maxStep = 0.0;
        for (double t = 0.0; t < launch + 2.0 * HOP_INTERVAL; t += 1.0 / 960.0) {
            const Pose p = poseAt(t);
            if (p.lift < 0.0 || p.lift > 1.0 + 1e-12) inRange = false;
            maxStep = std::max(maxStep, std::fabs(p.lift - prev));
            prev = p.lift;
        }
        check(inRange, "lift stays in range");
        check(maxStep < 0.012, "the ball never jumps (continuous motion)");
    }

    // (f) the trail
    {
        const Pose rest = poseAt(launch - 0.5);
        bool hidden = true;
        for (int i = 0; i < TRAIL_COUNT; ++i) hidden = hidden && rest.trail[i] == rest.lift;
        check(hidden, "no trail at rest");
        const Pose up = poseAt(launch + 0.12), near = poseAt(apex - 0.03);
        bool below = true, ordered = true;
        for (int i = 0; i < TRAIL_COUNT; ++i) {
            below = below && up.trail[i] < up.lift;
            if (i > 0) ordered = ordered && up.trail[i] < up.trail[i - 1];
        }
        check(below && ordered, "rising: every echo is under the ball, older ones lower");
        check(up.lift - up.trail[TRAIL_COUNT - 1] > 2.0 * (near.lift - near.trail[TRAIL_COUNT - 1]),
              "the trail shortens as the ball slows toward the apex");
        const Pose down = poseAt(landing - 0.10);
        bool above = true;
        for (int i = 0; i < TRAIL_COUNT; ++i) {
            above = above && down.trail[i] > down.lift;
            if (i > 0) above = above && down.trail[i] > down.trail[i - 1];
        }
        check(above, "falling: every echo is over the ball, older ones higher");
        // near-steady speed => spread roughly proportional to the lag
        const double d0 = up.lift - up.trail[0], d1 = up.lift - up.trail[1];
        checkNear(d1 / d0, TRAIL[1].lag / TRAIL[0].lag, 0.35, "echo spacing follows the lag");
        const Pose settled = poseAt(landing + THUMP_AIR + TRAIL[TRAIL_COUNT - 1].lag + 1e-6);
        hidden = true;
        for (int i = 0; i < TRAIL_COUNT; ++i) hidden = hidden && settled.trail[i] == 0.0;
        check(hidden && settled.lift == 0.0, "the trail has fallen back into the ball after the thump");
        bool faint = true;
        for (int i = 0; i < TRAIL_COUNT; ++i)
            faint = faint && TRAIL[i].opacity > 0.0 && TRAIL[i].opacity < 1.0 &&
                    (i == 0 || (TRAIL[i].lag > TRAIL[i - 1].lag && TRAIL[i].opacity < TRAIL[i - 1].opacity));
        check(faint, "echoes are ordered nearest first and fade with age");
    }

    // (g) the lower line's answer
    {
        check(poseAt(landing - 1e-6).swell == 0.0, "no swell before the landing");
        checkNear(poseAt(landing + SWELL_ATTACK).swell, SWELL_AMOUNT, 1e-9, "full swell after the attack");
        check(poseAt(landing + SWELL_ATTACK + SWELL_DECAY + 1e-6).swell == 0.0, "the swell is over after its decay");
        bool inRange = true, calm = true;
        for (double t = 0.0; t < launch + 2.0 * HOP_INTERVAL; t += 1.0 / 240.0) {
            const Pose p = poseAt(t);
            if (p.swell < 0.0 || p.swell > SWELL_AMOUNT + 1e-12) inRange = false;
            for (double x = 0.0; x <= FRAME_W; x += 8.0) {
                const double ink = lowerInk(p, x);
                if (ink < 1.0 - RIPPLE_DIM - 1e-12 || ink > 1.0) inRange = false;
                const bool rippling = p.sinceLanding >= 0.0 && p.sinceLanding < RIPPLE_LIFE;
                if (!rippling && ink != 1.0) calm = false;
            }
        }
        check(inRange, "swell and ripple stay in range");
        check(calm, "full ink everywhere outside the ripple's life");
        const Pose early = poseAt(landing + 0.10), late = poseAt(landing + 0.40);
        check(lowerInk(early, BALL2_X + RIPPLE_SPEED * 0.10) < 1.0 && lowerInk(early, BALL2_X - RIPPLE_SPEED * 0.10) < 1.0,
              "the ripple leaves the point under the ball both ways");
        check(lowerInk(late, BALL2_X) == 1.0, "the ink behind the fronts is back to full");
        check(lowerInk(late, BALL2_X - RIPPLE_SPEED * 0.40) < 1.0, "the left front is still traveling");
    }

    if (argc >= 3 && std::strcmp(argv[1], "--dump") == 0) {
        const std::string dir = argv[2];
        const int frameH = argc >= 4 ? std::max(24, std::atoi(argv[3])) : 268;
        const double fps = argc >= 5 ? std::max(1.0, std::atof(argv[4])) : 60.0;
        int w = 0;
        bool ok = true;
        auto frame = [&](const std::string& name, double clock) {
            const std::vector<unsigned char> px = compose(frameH, poseAt(clock), w);   // sets w
            ok = writePgm(dir + name, px, w, frameH) && ok;
        };
        frame("/title_rest.pgm", 0.0);
        const double end = HOP_AIR + std::max(SWELL_ATTACK + SWELL_DECAY, RIPPLE_LIFE);
        int n = 0;
        for (double t = 0.0; t <= end + 1.0 / fps; t += 1.0 / fps, ++n) {
            char name[64];
            std::snprintf(name, sizeof name, "/title_%03d.pgm", n);
            frame(name, launch + t);
        }
        std::printf("%s %d frames + rest in %s (%dx%d, %.0f fps)\n", ok ? "wrote" : "FAILED to write", n, dir.c_str(), w, frameH, fps);
        if (!ok) ++failures;
    }

    if (failures == 0) std::printf("title_audit: all checks passed\n");
    else std::printf("title_audit: %d check(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
