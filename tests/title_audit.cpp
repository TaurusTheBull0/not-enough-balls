// Title-mark harness (raylib-free). Pins src/title_mark.* against the design it was drawn from:
//   (a) the rasterizer measures areas exactly (a disc comes out as pi r^2),
//   (b) the upper line starts and finishes on the design's ink edges, its highest and lowest ink are
//       where the design puts them, and the g stays clear of the lower line's box,
//   (c) the gaps and counters of the letters are open and their strokes are solid (contours cut holes),
//   (d) the lower line: a picture's ink is found to a fraction of a pixel whatever margin it has, it
//       is fitted into the box from edge to edge (or smaller, if it is taller than the box), at any
//       frame size, and its raster keeps one rectangle while the word rocks, breathes and swells,
//   (e) the bounce: at rest between bounces, a throw to the apex and back, a small thump on landing,
//   (f) the trail: under the ball on the way up, over it on the way down, spread with its speed,
//   (g) the lower line's motion: a rock and a breath on their own periods, and on top of them the
//       landing's swell and ripple, which both die out.
// The harness cannot read a PNG, so (d) runs on artwork it generates.
//
//   build/title_audit                       run the checks (exit code 0 = clean)
//   build/title_audit [--art FILE.pgm] --dump DIR [HEIGHT [FPS [START [SECONDS]]]]
//                                           also write DIR/title_rest.pgm (the clock at 0) and one
//                                           title_NNN.pgm per frame, to look at the animation without a
//                                           display: white ink on black, HEIGHT px tall (default 268),
//                                           FPS frames a second (default 60), from clock START (default:
//                                           the first launch) for SECONDS (default: until the landing's
//                                           swell and ripple are over). FILE.pgm is the lower line's
//                                           picture as a binary PGM of its alpha channel (white = ink);
//                                           without it the frames show the upper line and the ball only.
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

// An edge of the ink along a row or a column, in frame pixels: the coverage summed outward from a
// pixel well inside the ink (`inside`, a frame coordinate) toward the low or the high end. A filter
// spreads an edge over a few pixels but keeps their sum, so this finds it to a small fraction of one.
double areaEdge(const title::Raster& r, bool alongX, int line, int inside, bool lowSide) {
    const int n = alongX ? r.w : r.h, origin = alongX ? r.x : r.y;
    auto v = [&](int i) { return (alongX ? at(r, origin + i, line) : at(r, line, origin + i)) / 255.0; };
    const int k = std::clamp(inside - origin, 0, n - 1);
    double sum = 0.0;
    if (lowSide) { for (int i = k; i >= 0; --i) sum += v(i); return origin + k + 1 - sum; }
    for (int i = k; i < n; ++i) sum += v(i);
    return origin + k + sum;
}

// Generated artwork: a `canvasW` x `canvasH` picture whose ink is five solid bars, the first starting
// at (inkX, inkY) and the last ending at inkX + inkW, all inkH tall. `leftEdge` and `rightEdge` are
// the coverage of the outermost pixel columns (255 = a hard edge).
std::vector<unsigned char> bars(int canvasW, int canvasH, int inkX, int inkY, int inkW, int inkH,
                                unsigned char leftEdge = 255, unsigned char rightEdge = 255) {
    std::vector<unsigned char> px(static_cast<size_t>(canvasW) * static_cast<size_t>(canvasH), 0);
    for (int y = inkY; y < inkY + inkH; ++y)
        for (int x = inkX; x < inkX + inkW; ++x) {
            const int ninth = (x - inkX) * 9 / inkW;        // bar, gap, bar, gap, ...
            unsigned char v = (ninth % 2 == 0) ? 255 : 0;
            if (x == inkX) v = leftEdge;
            if (x == inkX + inkW - 1) v = rightEdge;
            px[static_cast<size_t>(y) * static_cast<size_t>(canvasW) + static_cast<size_t>(x)] = v;
        }
    return px;
}

// A binary PGM (P5, maxval 255) as coverage. Empty on any error.
std::vector<unsigned char> readPgm(const std::string& path, int& w, int& h) {
    std::ifstream f(path, std::ios::binary);
    std::string magic;
    int maxval = 0;
    w = h = 0;
    auto next = [&](int& out) {                              // a number, past blanks and # comments
        for (;;) {
            const int c = f.peek();
            if (c == '#') { std::string skip; std::getline(f, skip); }
            else if (c == ' ' || c == '\t' || c == '\n' || c == '\r') f.get();
            else break;
        }
        return static_cast<bool>(f >> out);
    };
    if (!(f >> magic) || magic != "P5" || !next(w) || !next(h) || !next(maxval) || maxval != 255 || w <= 0 || h <= 0) { w = h = 0; return {}; }
    f.get();                                                 // the single blank after the header
    std::vector<unsigned char> px(static_cast<size_t>(w) * static_cast<size_t>(h));
    f.read(reinterpret_cast<char*>(px.data()), static_cast<std::streamsize>(px.size()));
    if (static_cast<size_t>(f.gcount()) != px.size()) { w = h = 0; return {}; }
    return px;
}

// The frame as the menu draws it (ink = white, source-over): the upper line, the lower line at the
// pose's scale with the ripple's ink, the trail from its oldest echo to its newest, then the ball.
// The ball raster is sampled linearly in y, as the GPU does at a fractional height. The picture is the
// frame plus the rows above it that the ball reaches at its apex: `h` rows of `w` pixels.
std::vector<unsigned char> compose(const title::LowerArt& art, int frameH, const title::Pose& pose, int& w, int& h) {
    const title::Raster upper = title::rasterizeUpper(frameH);
    const title::Raster lower = title::rasterizeLower(art, frameH, pose.lowerScale, pose.lowerTilt);
    const title::Raster ball = title::rasterizeBall(frameH);
    w = upper.w;
    const double unitsPerPx = title::FRAME_H / frameH;
    const double over = std::max(0.0, title::HOP_LIFT - (title::BALL_REST_Y - title::BALL_RADIUS));
    const int pad = static_cast<int>(std::ceil(over / unitsPerPx)) + 2;   // rows above the frame
    h = frameH + pad;
    std::vector<double> img(static_cast<size_t>(w) * static_cast<size_t>(h), 0.0);
    auto blend = [&](int fx, int fy, double cov) {
        if (fx < 0 || fy < -pad || fx >= w || fy >= frameH || cov <= 0.0) return;
        double& px = img[static_cast<size_t>(fy + pad) * static_cast<size_t>(w) + static_cast<size_t>(fx)];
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
    for (int frameH : { 150, 268, static_cast<int>(FRAME_H) }) {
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
        const Raster up = rasterizeUpper(H);
        check(FRAME_H == H, "the frame is a whole number of design units tall, so 1:1 is exact");
        check(up.x == 0 && up.y == 0 && up.w == static_cast<int>(FRAME_W), "1:1 upper raster spans the frame's width");
        const Extent u = inkExtent(up);
        checkNear(u.left,  INK_LEFT,  0.15, "upper line: left ink edge");
        checkNear(u.right, INK_RIGHT, 0.15, "upper line: right ink edge");
        checkNear(u.top,    UPPER_TOP, 0.15, "highest ink of the upper line");
        checkNear(u.bottom, UPPER_BOTTOM, 0.15, "lowest point of the g");
        check(u.bottom < LOWER_TOP - 20.0, "clear gap between the g and the lower line's box");
        check(LOWER_BOTTOM > LOWER_TOP && LOWER_BOTTOM < FRAME_H, "the lower line's box is inside the frame");
        checkNear(FRAME_H - LOWER_BOTTOM, UPPER_TOP, 1.0, "as much clear space under the box as over the upper line");
        checkNear(INK_LEFT, FRAME_W - INK_RIGHT, 1e-6, "the ink is centered in the frame");
        // the first ball: solid, round, sitting on the baseline like an o
        const int bx = static_cast<int>(BALL1_X), by = static_cast<int>(BALL_REST_Y);
        const int top = static_cast<int>(std::floor(BALL_REST_Y - BALL_RADIUS));
        check(at(up, bx, by) == 255, "first ball is solid at its center");
        check(at(up, bx, top) != 0 && at(up, bx, top - 1) == 0, "first ball's top is where its radius puts it");
        check(at(up, static_cast<int>(BALL2_X), by) == 0, "the second o is not in the upper raster: it is the moving ball");
        // (c) on three cuts through every letter: the first stroke is solid, the first gap is open
        struct Sample { int x, y; bool solid; char letter; };
        static const Sample SAMPLES[] = {
        // @points
        { 83, 107, true, 'N' },
        { 138, 107, false, 'N' },
        { 67, 158, true, 'N' },
        { 67, 209, true, 'N' },
        { 110, 209, false, 'N' },
        { 456, 113, true, 't' },
        { 453, 162, true, 't' },
        { 453, 211, true, 't' },
        { 626, 107, true, 'E' },
        { 660, 158, true, 'E' },
        { 626, 209, true, 'E' },
        { 829, 145, true, 'n' },
        { 787, 183, true, 'n' },
        { 830, 183, false, 'n' },
        { 787, 221, true, 'n' },
        { 830, 221, false, 'n' },
        { 1123, 147, true, 'u' },
        { 1166, 147, false, 'u' },
        { 1123, 185, true, 'u' },
        { 1166, 185, false, 'u' },
        { 1166, 224, true, 'u' },
        { 1283, 160, true, 'g' },
        { 1326, 160, false, 'g' },
        { 1286, 214, true, 'g' },
        { 1326, 214, false, 'g' },
        { 1369, 267, true, 'g' },
        { 1449, 94, true, 'h' },
        { 1455, 150, true, 'h' },
        { 1492, 150, false, 'h' },
        { 1449, 205, true, 'h' },
        { 1491, 205, false, 'h' },        // @end points
        };
        int wrong = 0;
        for (const Sample& p : SAMPLES) {
            const unsigned char v = at(up, p.x, p.y);
            if (v != (p.solid ? 255 : 0)) {
                ++wrong;
                std::printf("  %c at (%d, %d): coverage %d, expected %s\n", p.letter, p.x, p.y, v, p.solid ? "solid" : "open");
            }
        }
        check(wrong == 0 && sizeof(SAMPLES) / sizeof(SAMPLES[0]) >= 30, "strokes are solid and gaps are open in every letter");
    }

    // (d) the lower line, on generated artwork
    {
        const double boxW = INK_RIGHT - INK_LEFT, boxH = LOWER_BOTTOM - LOWER_TOP;
        const double maxScale = (1.0 + BREATH_AMOUNT) * (1.0 + SWELL_AMOUNT), maxTilt = SWAY_DEGREES * 3.14159265358979323846 / 180.0;

        // the ink is found to a fraction of a pixel, and the picture's margins do not matter (the wide
        // artwork is five times as wide as tall, wider than any box a real picture's proportions give)
        const std::vector<unsigned char> tight = bars(600, 120, 0, 0, 600, 120), roomy = bars(900, 420, 170, 90, 600, 120);
        const LowerArt wide = prepareLower(tight.data(), 600, 120), wide2 = prepareLower(roomy.data(), 900, 420);
        check(!wide.levels.empty() && wide.levels[0].w == 600 && wide.levels[0].h == 120, "the artwork is the ink's pixel box");
        check(wide.left == 0.0 && wide.right == 600.0 && wide.top == 0.0 && wide.bottom == 120.0, "hard edges: the ink is the whole box");
        check(wide2.levels.size() == wide.levels.size() && wide2.levels[0].a == wide.levels[0].a && wide2.left == wide.left &&
              wide2.right == wide.right && wide2.top == wide.top && wide2.bottom == wide.bottom, "an empty margin changes nothing");
        const std::vector<unsigned char> softPx = bars(700, 300, 50, 50, 600, 120, 51, 204);
        const LowerArt soft = prepareLower(softPx.data(), 700, 300);
        checkNear(soft.left, 1.0 - 51.0 / 255.0, 1e-12, "a partly covered left column counts by its coverage");
        checkNear(soft.right, 599.0 + 204.0 / 255.0, 1e-12, "and so does the right one");
        check(wide.levels.size() >= 4 && wide.levels[1].w == 300 && wide.levels[1].h == 60 && wide.levels[1].at(0, 0) == 255 &&
              wide.levels[0].a.size() == 602u * 122u && wide.levels[0].a[0] == 0, "each level halves the one before, inside an empty border");
        const std::vector<unsigned char> blank(64 * 64, 0);
        const LowerArt none = prepareLower(blank.data(), 64, 64);
        check(none.levels.empty() && prepareLower(nullptr, 0, 0).levels.empty(), "an empty picture is no artwork");

        // the fit: from edge to edge of the box with the top on LOWER_TOP, at a menu size, at 1:1, and
        // from a picture large enough to need its halved levels
        const std::vector<unsigned char> bigPx = bars(2500, 900, 40, 30, 2400, 480);
        const LowerArt big = prepareLower(bigPx.data(), 2500, 900);
        struct Fit { const LowerArt* art; double inkW, inkH; int frameH; const char* what; };
        const Fit fits[] = { { &wide, 600.0, 120.0, 268, "at a menu size" }, { &wide, 600.0, 120.0, static_cast<int>(FRAME_H), "at 1:1" },
                             { &big, 2400.0, 480.0, 268, "from a large picture" }, { &big, 2400.0, 480.0, 96, "from a large picture, drawn small" } };
        for (const Fit& f : fits) {
            const double s = f.frameH / FRAME_H, unit = boxW / f.inkW;
            const Raster r = rasterizeLower(*f.art, f.frameH, 1.0, 0.0);
            // a row through the middle of the bars, and the columns through the first and the last bar
            const int midY = static_cast<int>((LOWER_TOP + unit * f.inkH / 2.0) * s);
            const int firstBar = static_cast<int>((INK_LEFT + unit * f.inkW / 18.0) * s), lastBar = static_cast<int>((INK_RIGHT - unit * f.inkW / 18.0) * s);
            const double tol = 0.08;   // of a raster pixel
            checkNear(areaEdge(r, true, midY, firstBar, true),  INK_LEFT * s,  tol, f.what);
            checkNear(areaEdge(r, true, midY, lastBar, false),  INK_RIGHT * s, tol, f.what);
            checkNear(areaEdge(r, false, firstBar, midY, true),  LOWER_TOP * s, tol, f.what);
            checkNear(areaEdge(r, false, firstBar, midY, false), (LOWER_TOP + unit * f.inkH) * s, tol, f.what);
            checkNear(area(r), 5.0 / 9.0 * f.inkW * f.inkH * unit * unit * s * s, 0.01 * f.inkW * f.inkH * unit * unit * s * s, "the fit keeps the ink's area");
        }
        check(boxW / 600.0 * 120.0 < boxH, "the generated artwork is wider than the box, like the real one");
        // a picture taller than the box is fitted to its height instead, and centered
        const std::vector<unsigned char> tallPx = bars(300, 300, 20, 20, 250, 250);
        const LowerArt tall = prepareLower(tallPx.data(), 300, 300);
        {
            const double s = 268.0 / FRAME_H, unit = boxH / 250.0, cx = (INK_LEFT + INK_RIGHT) / 2.0;
            const Raster r = rasterizeLower(tall, 268, 1.0, 0.0);
            const int midY = static_cast<int>((LOWER_TOP + boxH / 2.0) * s);
            const int firstBar = static_cast<int>((cx - unit * 125.0 + unit * 250.0 / 18.0) * s), lastBar = static_cast<int>((cx + unit * 125.0 - unit * 250.0 / 18.0) * s);
            checkNear(areaEdge(r, true, midY, firstBar, true),  (cx - unit * 125.0) * s, 0.08, "a tall picture is centered: left edge");
            checkNear(areaEdge(r, true, midY, lastBar, false),  (cx + unit * 125.0) * s, 0.08, "a tall picture is centered: right edge");
            checkNear(areaEdge(r, false, firstBar, midY, true),  LOWER_TOP * s, 0.08, "a tall picture starts on the box's top");
            checkNear(areaEdge(r, false, firstBar, midY, false), LOWER_BOTTOM * s, 0.08, "a tall picture ends on the box's bottom");
        }

        // the pose: one rectangle for all of them, the scale about the center, the tilt's direction
        const Raster rest = rasterizeLower(wide, 268, 1.0, 0.0), grown = rasterizeLower(wide, 268, maxScale, 0.0);
        const double s = 268.0 / FRAME_H, unit = boxW / 600.0;
        const int midY = static_cast<int>((LOWER_TOP + unit * 60.0) * s);
        const int leftBar = static_cast<int>((INK_LEFT + unit * 600.0 / 18.0) * s), rightBar = static_cast<int>((INK_RIGHT - unit * 600.0 / 18.0) * s);
        const double l0 = areaEdge(rest, true, midY, leftBar, true), r0 = areaEdge(rest, true, midY, rightBar, false);
        const double l1 = areaEdge(grown, true, midY, leftBar, true), r1 = areaEdge(grown, true, midY, rightBar, false);
        checkNear(r0 - l0, boxW * s, 0.1, "lower ink width at rest");
        checkNear(r1 - l1, boxW * s * maxScale, 0.1, "lower ink width at its largest");
        checkNear((l0 + r0) / 2.0, (l1 + r1) / 2.0, 0.05, "the scale is centered");
        bool sameRect = true, clear = true;
        for (const LowerArt* art : { &wide, &tall, &none })
            for (double tilt : { -maxTilt, 0.0, maxTilt }) {
                const Raster r = rasterizeLower(*art, 268, maxScale, tilt);
                sameRect = sameRect && r.x == rest.x && r.y == rest.y && r.w == rest.w && r.h == rest.h;
                for (int x = 0; x < r.w; ++x) clear = clear && at(r, r.x + x, r.y) == 0 && at(r, r.x + x, r.y + r.h - 1) == 0;
                for (int y = 0; y < r.h; ++y) clear = clear && at(r, r.x, r.y + y) == 0 && at(r, r.x + r.w - 1, r.y + y) == 0;
            }
        check(sameRect, "lower raster keeps its rectangle in every pose, with any artwork or none");
        check(clear, "the largest, most tilted pose stays inside the lower raster");
        check(area(rasterizeLower(none, 268, 1.0, 0.0)) == 0.0, "no artwork, no ink");
        // a positive tilt lowers the right end and raises the left one
        const Raster tipped = rasterizeLower(wide, 268, 1.0, maxTilt);
        const double centerX = (INK_LEFT + INK_RIGHT) / 2.0 * s;
        auto drop = [&](int column) { return std::tan(maxTilt) * (column + 0.5 - centerX); };   // of the bar's lower edge on that column
        checkNear(areaEdge(tipped, false, rightBar, midY, false) - areaEdge(rest, false, rightBar, midY, false), drop(rightBar), 0.08, "a positive tilt lowers the right end");
        checkNear(areaEdge(tipped, false, leftBar, midY, false) - areaEdge(rest, false, leftBar, midY, false), drop(leftBar), 0.08, "and raises the left one as much");
        check(drop(rightBar) > 1.0 && drop(leftBar) < -1.0, "the rock moves the ends by more than a pixel at a menu size");
        const Extent u = inkExtent(rasterizeUpper(268));
        checkNear(u.right - u.left, boxW * s, 0.1, "upper ink width at a menu size");
    }

    // (e) the bounce
    {
        const Pose rest = poseAt(0.0);
        check(rest.lift == 0.0 && rest.swell == 0.0 && rest.sinceLanding < 0.0, "at rest when the menu appears");
        check(rest.lowerScale == 1.0 && rest.lowerTilt == 0.0, "the lower line starts in its designed place");
        check(poseAt(launch - 1e-6).lift == 0.0, "still at rest just before the first launch");
        checkNear(poseAt(apex).lift, 1.0, 1e-9, "apex lift");
        checkNear(poseAt(apex + HOP_INTERVAL).lift, 1.0, 1e-9, "the bounce repeats every HOP_INTERVAL");
        checkNear(poseAt(landing).lift, 0.0, 1e-9, "back on the baseline at the landing");
        checkNear(poseAt(landing + THUMP_AIR / 2.0).lift, THUMP_LIFT, 1e-9, "the thump's apex");
        checkNear(THUMP_AIR, HOP_AIR * std::sqrt(THUMP_LIFT), 0.002, "the thump falls under the same gravity");
        check(poseAt(landing + THUMP_AIR + 1e-6).lift == 0.0, "at rest after the thump");
        check(HOP_LIFT > CAP_LINE_LIFT, "the apex clears the cap line");
        check(HOP_LIFT - (BALL_REST_Y - BALL_RADIUS) < BALL_RADIUS, "at the apex the ball is at most half out of the frame's top");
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
        // a moment on the way up when even the oldest echo has left the ground, and one just under the apex
        const double rising = launch + TRAIL[TRAIL_COUNT - 1].lag + 0.02;
        check(rising < apex, "the oldest echo is airborne before the apex");
        const Pose up = poseAt(rising), near = poseAt(apex - 0.01);
        bool below = true, ordered = true;
        for (int i = 0; i < TRAIL_COUNT; ++i) {
            below = below && up.trail[i] < up.lift;
            if (i > 0) ordered = ordered && up.trail[i] < up.trail[i - 1];
        }
        check(below && ordered, "rising: every echo is under the ball, older ones lower");
        check(up.lift - up.trail[0] > 2.0 * (near.lift - near.trail[0]), "the trail shortens as the ball slows toward the apex");
        const Pose down = poseAt(landing - 0.10);
        bool above = true;
        for (int i = 0; i < TRAIL_COUNT; ++i) {
            above = above && down.trail[i] > down.lift;
            if (i > 0) above = above && down.trail[i] > down.trail[i - 1];
        }
        check(above, "falling: every echo is over the ball, older ones higher");
        // spread roughly proportional to the lag (the ball is slowing, so older echoes are a little farther still)
        const double d0 = up.lift - up.trail[0], d1 = up.lift - up.trail[1];
        const double lagRatio = TRAIL[1].lag / TRAIL[0].lag;
        checkNear(d1 / d0, lagRatio, 0.3 * lagRatio, "echo spacing follows the lag");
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

    // (g) the lower line: the rock and the breath, then the landing's answer on top of them
    {
        const double degrees = 180.0 / 3.14159265358979323846;
        checkNear(poseAt(SWAY_PERIOD / 4.0).lowerTilt * degrees, SWAY_DEGREES, 1e-9, "the rock reaches its full tilt");
        checkNear(poseAt(3.0 * SWAY_PERIOD / 4.0).lowerTilt * degrees, -SWAY_DEGREES, 1e-9, "and the same the other way");
        check(SWAY_PERIOD != HOP_INTERVAL && BREATH_PERIOD != HOP_INTERVAL && SWAY_PERIOD != BREATH_PERIOD,
              "the rock, the breath and the bounce keep different periods");
        bool composed = true, bounded = true;
        for (double t = 0.0; t < 4.0 * HOP_INTERVAL; t += 1.0 / 120.0) {
            const Pose p = poseAt(t);
            const double breath = 1.0 + BREATH_AMOUNT * std::sin(2.0 * 3.14159265358979323846 * t / BREATH_PERIOD);
            if (std::fabs(p.lowerScale - breath * (1.0 + p.swell)) > 1e-12) composed = false;
            if (std::fabs(p.lowerTilt) * degrees > SWAY_DEGREES + 1e-9) bounded = false;
            if (p.lowerScale > (1.0 + BREATH_AMOUNT) * (1.0 + SWELL_AMOUNT) + 1e-12 || p.lowerScale < 1.0 - BREATH_AMOUNT - 1e-12) bounded = false;
        }
        check(composed, "the swell multiplies the breath");
        check(bounded, "tilt and scale stay within their amplitudes");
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

    LowerArt dumpArt;
    if (argc >= 3 && std::strcmp(argv[1], "--art") == 0) {
        int aw = 0, ah = 0;
        const std::vector<unsigned char> px = readPgm(argv[2], aw, ah);
        dumpArt = prepareLower(px.data(), aw, ah);
        if (dumpArt.levels.empty()) { std::printf("FAIL: %s is not a binary PGM with ink in it\n", argv[2]); ++failures; }
        argv += 2;
        argc -= 2;
    }
    if (argc >= 3 && std::strcmp(argv[1], "--dump") == 0) {
        const std::string dir = argv[2];
        const int frameH = argc >= 4 ? std::max(24, std::atoi(argv[3])) : 268;
        const double fps = argc >= 5 ? std::max(1.0, std::atof(argv[4])) : 60.0;
        int w = 0, h = 0;
        bool ok = true;
        auto frame = [&](const std::string& name, double clock) {
            const std::vector<unsigned char> px = compose(dumpArt, frameH, poseAt(clock), w, h);   // sets w and h
            ok = writePgm(dir + name, px, w, h) && ok;
        };
        frame("/title_rest.pgm", 0.0);
        const double start = argc >= 6 ? std::atof(argv[5]) : launch;
        const double seconds = argc >= 7 ? std::max(0.0, std::atof(argv[6])) : HOP_AIR + std::max(SWELL_ATTACK + SWELL_DECAY, RIPPLE_LIFE);
        int n = 0;
        for (double t = 0.0; t <= seconds + 0.5 / fps; t += 1.0 / fps, ++n) {
            char name[64];
            std::snprintf(name, sizeof name, "/title_%03d.pgm", n);
            frame(name, start + t);
        }
        std::printf("%s %d frames + rest in %s (%dx%d, %.0f fps)\n", ok ? "wrote" : "FAILED to write", n, dir.c_str(), w, h, fps);
        if (!ok) ++failures;
    }

    if (failures == 0) std::printf("title_audit: all checks passed\n");
    else std::printf("title_audit: %d check(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
