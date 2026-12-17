#include "title_mark.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "Vec2D.h"   // NEB_PI

namespace title {
namespace {

// The letters as absolute SVG path data (M L H V Q Z) in the reference frame. They are outlines of
// Geist (weight 735 for the upper line, 260 for "Balls"), Copyright 2024 The Geist Project Authors,
// SIL Open Font License 1.1. The two o's are not letters here: they are the balls.
const char* const UPPER_LETTERS[] = {
    // N
    "M35.69 236.37V35.51H84.61L162.3 169.58V35.51H207.48V236.37H158L80.87 107.21V236.37Z",
    // t
    "M471.79 236.37Q447.82 236.37 436.64 225.23Q425.46 214.09 425.46 189.93V48.89H470.07V184.44"
    "Q470.07 195.38 474.7 199.44Q479.32 203.49 488.84 203.49H509.96V236.37ZM400.74 117.41V84.54"
    "H509.96V117.41Z",
    // E
    "M589.15 236.37V35.51H730.48V73.11H634.32V117.04H727.09V154.27H634.32V198.77H732.74V236.37Z",
    // n
    "M757.19 236.37V84.54H797.36L799.16 129.74L793.67 128.52Q795.75 111.05 802.72 100.72"
    "Q809.7 90.39 820.12 85.76Q830.54 81.14 843.09 81.14Q859.4 81.14 870.95 88.21"
    "Q882.51 95.28 888.69 108.15Q894.87 121.02 894.87 138.76V236.37H850.25V153.7"
    "Q850.25 141.73 848.33 133.39Q846.4 125.05 841.51 120.67Q836.62 116.29 827.95 116.29"
    "Q815.25 116.29 808.52 125.95Q801.8 135.61 801.8 153.7V236.37Z",
    // u
    "M1140.81 239.76Q1117.33 239.76 1104.08 224.63Q1090.83 209.49 1090.83 182.33V84.54H1135.44V171.84"
    "Q1135.44 188.89 1140.67 196.75Q1145.89 204.61 1156.89 204.61Q1169.41 204.61 1176.18 196"
    "Q1182.96 187.38 1182.96 169.76V84.54H1227.57V236.37H1187.12L1185.79 191.92L1191.18 192.95"
    "Q1188.17 216.26 1175.44 228.01Q1162.71 239.76 1140.81 239.76Z",
    // g
    "M1324 282.2Q1301.62 282.2 1286.81 276.82Q1271.99 271.45 1263.41 261.83"
    "Q1254.83 252.21 1251.34 239.77L1297.09 236.55Q1299.34 243.61 1305.32 247.61"
    "Q1311.29 251.6 1324 251.6Q1338.49 251.6 1346.26 244.54Q1354.02 237.47 1354.02 221.82V206.4"
    "Q1348.65 216.76 1336.77 223.08Q1324.88 229.39 1310.17 229.39Q1291.6 229.39 1277.22 220.25"
    "Q1262.84 211.1 1254.78 194.5Q1246.72 177.91 1246.72 155.55Q1246.72 133.67 1254.73 116.93"
    "Q1262.75 100.19 1277.03 90.67Q1291.32 81.14 1309.8 81.14Q1326.59 81.14 1337.95 88.5"
    "Q1349.3 95.85 1355.15 107.92V84.54H1399.01V220.88Q1399.01 241.45 1389.48 255.08"
    "Q1379.95 268.71 1363.06 275.45Q1346.17 282.2 1324 282.2ZM1323.63 197.1"
    "Q1337.74 197.1 1346.03 186.03Q1354.31 174.96 1354.4 155.17Q1354.5 142.08 1350.78 132.7"
    "Q1347.06 123.33 1340.14 118.29Q1333.23 113.25 1323.63 113.25Q1308.94 113.25 1300.8 124.7"
    "Q1292.65 136.14 1292.65 155.17Q1292.65 174.39 1301.08 185.74Q1309.51 197.1 1323.63 197.1Z",
    // h
    "M1426.63 236.37V35.51H1471.24V120.1L1465.38 120.29Q1467.45 106.9 1474.15 98.31"
    "Q1480.84 89.73 1490.84 85.43Q1500.83 81.14 1512.72 81.14Q1529.79 81.14 1541.25 88.45"
    "Q1552.71 95.76 1558.51 108.82Q1564.31 121.88 1564.31 138.76V236.37H1519.69V149.15"
    "Q1519.69 132.87 1514.66 124.58Q1509.63 116.29 1497.77 116.29Q1485.35 116.29 1478.3 124.86"
    "Q1471.24 133.43 1471.24 150.38V236.37Z",
};
const char* const LOWER_LETTERS[] = {
    // B
    "M35.69 847.39V308.95H211.18Q304.61 308.95 351.33 344.37Q398.04 379.78 398.04 453.44"
    "Q398.04 489.04 381.99 516.46Q365.94 543.89 337.17 559.39Q308.4 574.88 269.37 574.88"
    "L268.97 570.33Q339.39 570.33 380.09 606.23Q420.79 642.13 420.79 701.63"
    "Q420.79 774.13 375.14 810.76Q329.49 847.39 241.51 847.39ZM81.8 802.8H241.51"
    "Q305.72 802.8 339.04 776.86Q372.36 750.93 372.36 699.61Q372.36 652.54 337.63 625.47"
    "Q302.89 598.39 241.51 598.39H81.8ZM81.8 553.8H211.18Q277.76 553.8 313.69 528.07"
    "Q349.61 502.33 349.61 455.06Q349.61 404.1 315.18 378.82Q280.75 353.54 211.18 353.54H81.8Z",
    // a
    "M615.64 856.49Q555.58 856.49 519.33 827.32Q483.08 798.15 483.08 747.99"
    "Q483.08 699.26 515.36 670.56Q547.64 641.87 607.6 630.8L759.02 602.49Q759.02 538.58 732.3 508.96"
    "Q705.58 479.33 651.44 479.33Q603.36 479.33 574.84 502.33Q546.33 525.34 537.58 568.01"
    "L489.9 564.12Q500.93 505.11 542.76 470.74Q584.6 436.36 651.44 436.36Q725.25 436.36 764.43 478.37"
    "Q803.61 520.38 803.61 600.16V847.39H763.67L761.05 753.25L767.52 754.77"
    "Q760.08 784.14 738.14 807.12Q716.2 830.1 684.4 843.29Q652.6 856.49 615.64 856.49ZM619.59 815.94"
    "Q661.55 815.94 692.82 798.98Q724.09 782.02 741.56 752.8Q759.02 723.57 759.02 687.02V642.28"
    "L617.26 669.02Q573.12 677.31 551.56 695.51Q530 713.72 530 744.05Q530 778.48 553.63 797.21"
    "Q577.27 815.94 619.59 815.94Z",
    // l
    "M982.64 847.39Q949.52 847.39 930.36 830.6Q911.2 813.82 911.2 778.63V308.95H955.79V775.8"
    "Q955.79 791.12 964.19 799.33Q972.58 807.55 988.96 807.55H1018.89V847.39Z",
    // l
    "M1157.06 847.39Q1123.95 847.39 1104.79 830.6Q1085.63 813.82 1085.63 778.63V308.95H1130.22V775.8"
    "Q1130.22 791.12 1138.61 799.33Q1147 807.55 1163.38 807.55H1193.31V847.39Z",
    // s
    "M1414.71 856.49Q1361.11 856.49 1324.46 839.4Q1287.81 822.31 1268.24 792.48"
    "Q1248.67 762.66 1245.99 724.99L1292.56 721.15Q1296.85 762.86 1326.23 788.19"
    "Q1355.6 813.52 1414.71 813.52Q1464.86 813.52 1491.12 796.53Q1517.39 779.54 1517.39 744.66"
    "Q1517.39 725.9 1509.65 712.63Q1501.92 699.36 1477.5 689.27Q1453.08 679.18 1403.63 670.54"
    "Q1347.51 660.28 1317.08 645.23Q1286.64 630.19 1275.17 608.33Q1263.69 586.46 1263.69 555.67"
    "Q1263.69 502.54 1302.44 469.45Q1341.19 436.36 1408.69 436.36Q1460 436.36 1492.69 453.87"
    "Q1525.38 471.39 1542.46 499.73Q1559.55 528.07 1564.05 560.68L1517.49 565.23"
    "Q1515.26 542.73 1503.81 523.04Q1492.36 503.34 1469.28 491.34Q1446.2 479.33 1407.88 479.33"
    "Q1361.11 479.33 1335.86 499.38Q1310.61 519.42 1310.61 554.05Q1310.61 576.96 1319.28 591.42"
    "Q1327.95 605.88 1350.7 614.9Q1373.45 623.93 1415.06 631.05Q1473.15 640.56 1505.81 655.19"
    "Q1538.47 669.83 1551.39 691.5Q1564.31 713.16 1564.31 743.95Q1564.31 797.89 1523.58 827.19"
    "Q1482.86 856.49 1414.71 856.49Z",
};

inline constexpr double FLATTEN_TOLERANCE_PX = 0.01;   // a curve's chords stay this close to it
// "Balls" is scaled about this point; the ripple starts under the bouncing ball.
inline constexpr double LOWER_CENTER_X = FRAME_W / 2.0;
inline constexpr double LOWER_CENTER_Y = (LOWER_TOP + LOWER_BOTTOM) / 2.0;

struct Pt { double x, y; };

// Signed-area accumulation: every edge adds the area it sweeps to the cells of each row it crosses,
// and a running sum along the row turns that into the exact fraction of each pixel inside the outline.
// Contours of opposite direction cancel, which is how a letter's counters stay open.
struct Accum {
    int w, h, stride;
    std::vector<double> a;
    Accum(int w_, int h_) : w(w_), h(h_), stride(w_ + 2), a(static_cast<size_t>(w_ + 2) * static_cast<size_t>(h_), 0.0) {}

    void edge(Pt p0, Pt p1) {
        p0.x = std::clamp(p0.x, 0.0, static_cast<double>(w));
        p1.x = std::clamp(p1.x, 0.0, static_cast<double>(w));
        if (p0.y == p1.y) return;
        double dir = 1.0;
        if (p0.y > p1.y) { std::swap(p0, p1); dir = -1.0; }
        const double dxdy = (p1.x - p0.x) / (p1.y - p0.y);
        double x = p0.x;
        if (p0.y < 0.0) x -= p0.y * dxdy;
        const int yEnd = std::min(h, static_cast<int>(std::ceil(p1.y)));
        for (int y = std::max(0, static_cast<int>(std::floor(p0.y))); y < yEnd; ++y) {
            double* row = &a[static_cast<size_t>(y) * static_cast<size_t>(stride)];
            const double dy = std::min(y + 1.0, p1.y) - std::max(static_cast<double>(y), p0.y);
            const double xNext = x + dxdy * dy;
            const double d = dy * dir;
            const double x0 = std::min(x, xNext), x1 = std::max(x, xNext);
            const double x0Floor = std::floor(x0), x1Ceil = std::ceil(x1);
            const int x0i = static_cast<int>(x0Floor), x1i = static_cast<int>(x1Ceil);
            if (x1i <= x0i + 1) {                      // the edge stays inside one pixel column
                const double xmf = 0.5 * (x + xNext) - x0Floor;
                row[x0i]     += d - d * xmf;
                row[x0i + 1] += d * xmf;
            } else {                                   // it crosses several: a trapezoid per column
                const double s = 1.0 / (x1 - x0);
                const double x0f = x0 - x0Floor;
                const double a0 = 0.5 * s * (1.0 - x0f) * (1.0 - x0f);
                const double x1f = x1 - x1Ceil + 1.0;
                const double am = 0.5 * s * x1f * x1f;
                row[x0i] += d * a0;
                if (x1i == x0i + 2) {
                    row[x0i + 1] += d * (1.0 - a0 - am);
                } else {
                    const double a1 = s * (1.5 - x0f);
                    row[x0i + 1] += d * (a1 - a0);
                    for (int xi = x0i + 2; xi < x1i - 1; ++xi) row[xi] += d * s;
                    const double a2 = a1 + (x1i - x0i - 3) * s;
                    row[x1i - 1] += d * (1.0 - a2 - am);
                }
                row[x1i] += d * am;
            }
            x = xNext;
        }
    }

    Raster resolve(int originX, int originY) const {
        Raster r;
        r.x = originX; r.y = originY; r.w = w; r.h = h;
        r.a.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
        for (int y = 0; y < h; ++y) {
            const double* row = &a[static_cast<size_t>(y) * static_cast<size_t>(stride)];
            double acc = 0.0;
            for (int x = 0; x < w; ++x) {
                acc += row[x];
                const double cover = std::min(1.0, std::fabs(acc));
                r.a[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)] =
                    static_cast<unsigned char>(std::lround(255.0 * cover));
            }
        }
        return r;
    }
};

// Design units -> raster pixels: p * k + (bx, by).
struct Map {
    double k, bx, by;
    Pt operator()(double x, double y) const { return Pt{ x * k + bx, y * k + by }; }
};

// One quadratic Bezier as chords: n segments keep the curve within |p0 - 2 p1 + p2| / (4 n^2).
void addQuad(Accum& acc, Pt p0, Pt p1, Pt p2) {
    const double ddx = p0.x - 2.0 * p1.x + p2.x, ddy = p0.y - 2.0 * p1.y + p2.y;
    const double dd = std::sqrt(ddx * ddx + ddy * ddy);
    const int n = std::max(1, static_cast<int>(std::ceil(std::sqrt(dd / (4.0 * FLATTEN_TOLERANCE_PX)))));
    Pt prev = p0;
    for (int i = 1; i <= n; ++i) {
        const double t = static_cast<double>(i) / n, u = 1.0 - t;
        const Pt p{ u * u * p0.x + 2.0 * u * t * p1.x + t * t * p2.x,
                    u * u * p0.y + 2.0 * u * t * p1.y + t * t * p2.y };
        acc.edge(prev, p);
        prev = p;
    }
}

// Absolute M / L / H / V / Q / Z path data through `m` into `acc`. After an M, further coordinate
// pairs are lines, as in SVG. H and V carry one design coordinate, so they are mapped on their axis.
void addPath(Accum& acc, const char* d, const Map& m) {
    Pt cur{ 0.0, 0.0 }, start{ 0.0, 0.0 };
    char cmd = 0;
    const char* p = d;
    auto number = [&p]() {
        char* end = nullptr;
        const double v = std::strtod(p, &end);
        p = end;
        return v;
    };
    while (*p != '\0') {
        const char ch = *p;
        if (ch == ' ' || ch == ',') { ++p; continue; }
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
            cmd = ch;
            ++p;
            if (cmd == 'Z') { acc.edge(cur, start); cur = start; }
            continue;
        }
        switch (cmd) {
            case 'M': { const double x = number(), y = number(); cur = start = m(x, y); cmd = 'L'; break; }
            case 'L': { const double x = number(), y = number(); const Pt q = m(x, y); acc.edge(cur, q); cur = q; break; }
            case 'H': { const Pt q{ number() * m.k + m.bx, cur.y }; acc.edge(cur, q); cur = q; break; }
            case 'V': { const Pt q{ cur.x, number() * m.k + m.by }; acc.edge(cur, q); cur = q; break; }
            case 'Q': {
                const double x1 = number(), y1 = number(), x2 = number(), y2 = number();
                const Pt c = m(x1, y1), q = m(x2, y2);
                addQuad(acc, cur, c, q);
                cur = q;
                break;
            }
            default: ++p; break;   // not a command this data uses: skip the character
        }
    }
}

// A disc as a closed polygon fine enough that its edge is within the flattening tolerance.
void addDisc(Accum& acc, double cx, double cy, double r) {
    const double step = std::acos(std::max(-1.0, 1.0 - FLATTEN_TOLERANCE_PX / std::max(r, 1.0)));
    const int n = std::max(32, static_cast<int>(std::ceil(NEB_PI / std::max(step, 1e-6))));
    Pt prev{ cx + r, cy };
    for (int i = 1; i <= n; ++i) {
        const double ang = 2.0 * NEB_PI * i / n;
        const Pt p{ cx + r * std::cos(ang), cy + r * std::sin(ang) };
        acc.edge(prev, p);
        prev = p;
    }
}

double smoothstep(double lo, double hi, double v) {
    const double t = std::clamp((v - lo) / (hi - lo), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// The ball's height `t` seconds after a launch, in units of HOP_LIFT: the throw, then the thump.
double heightAfterLaunch(double t) {
    if (t <= 0.0) return 0.0;
    if (t < HOP_AIR) { const double u = t / HOP_AIR; return 4.0 * u * (1.0 - u); }
    t -= HOP_AIR;
    if (t < THUMP_AIR) { const double u = t / THUMP_AIR; return THUMP_LIFT * 4.0 * u * (1.0 - u); }
    return 0.0;
}

// Seconds since the latest launch at `clock`, or a negative number before the first one.
double sinceLaunch(double clock) {
    if (!(clock >= HOP_FIRST_DELAY)) return -1.0;   // also catches a NaN clock
    return std::fmod(clock - HOP_FIRST_DELAY, HOP_INTERVAL);
}

double heightAt(double clock) {
    const double t = sinceLaunch(clock);
    return t < 0.0 ? 0.0 : heightAfterLaunch(t);
}

static_assert(HOP_AIR + THUMP_AIR + TRAIL[TRAIL_COUNT - 1].lag < HOP_INTERVAL, "a bounce and its trail must end before the next launch");
static_assert(HOP_AIR + SWELL_ATTACK + SWELL_DECAY < HOP_INTERVAL && HOP_AIR + RIPPLE_LIFE < HOP_INTERVAL,
              "the lower line must be back at rest before the next landing");

} // namespace

Raster rasterizeUpper(int frameH) {
    frameH = std::max(1, frameH);
    const double s = frameH / FRAME_H;
    // rows down to the top of the lower line: everything the upper line can reach
    const int h = std::min(frameH, static_cast<int>(std::floor(LOWER_TOP * s)));
    Accum acc(static_cast<int>(std::ceil(FRAME_W * s)), std::max(1, h));
    const Map m{ s, 0.0, 0.0 };
    for (const char* letter : UPPER_LETTERS) addPath(acc, letter, m);
    addDisc(acc, BALL1_X * s, BALL_REST_Y * s, BALL_RADIUS * s);
    return acc.resolve(0, 0);
}

Raster rasterizeLower(int frameH, double scale) {
    frameH = std::max(1, frameH);
    const double s = frameH / FRAME_H;
    // one rectangle for every scale the swell can reach, plus a pixel of clear border
    const double grow = 1.0 + std::max(0.0, SWELL_AMOUNT);
    const int x0 = static_cast<int>(std::floor((LOWER_CENTER_X + (INK_LEFT - LOWER_CENTER_X) * grow) * s)) - 1;
    const int x1 = static_cast<int>(std::ceil((LOWER_CENTER_X + (INK_RIGHT - LOWER_CENTER_X) * grow) * s)) + 1;
    const int y0 = static_cast<int>(std::floor((LOWER_CENTER_Y + (LOWER_TOP - LOWER_CENTER_Y) * grow) * s)) - 1;
    const int y1 = static_cast<int>(std::ceil((LOWER_CENTER_Y + (LOWER_BOTTOM - LOWER_CENTER_Y) * grow) * s)) + 1;
    scale = std::clamp(scale, 0.5, grow);
    Accum acc(std::max(1, x1 - x0), std::max(1, y1 - y0));
    const Map m{ s * scale, s * LOWER_CENTER_X * (1.0 - scale) - x0, s * LOWER_CENTER_Y * (1.0 - scale) - y0 };
    for (const char* letter : LOWER_LETTERS) addPath(acc, letter, m);
    return acc.resolve(x0, y0);
}

Raster rasterizeBall(int frameH) {
    frameH = std::max(1, frameH);
    const double s = frameH / FRAME_H;
    const double cx = BALL2_X * s, cy = BALL_REST_Y * s, r = BALL_RADIUS * s;
    const int x0 = static_cast<int>(std::floor(cx - r)) - 1, y0 = static_cast<int>(std::floor(cy - r)) - 1;
    Accum acc(static_cast<int>(std::ceil(cx + r)) + 1 - x0, static_cast<int>(std::ceil(cy + r)) + 1 - y0);
    addDisc(acc, cx - x0, cy - y0, r);
    return acc.resolve(x0, y0);
}

Pose poseAt(double clock) {
    Pose pose;
    pose.lift = heightAt(clock);
    for (int i = 0; i < TRAIL_COUNT; ++i) pose.trail[i] = heightAt(clock - TRAIL[i].lag);
    const double t = sinceLaunch(clock);
    if (t >= HOP_AIR) {
        pose.sinceLanding = t - HOP_AIR;
        const double rise = smoothstep(0.0, SWELL_ATTACK, pose.sinceLanding);
        const double fall = 1.0 - smoothstep(SWELL_ATTACK, SWELL_ATTACK + SWELL_DECAY, pose.sinceLanding);
        pose.swell = SWELL_AMOUNT * rise * fall;
    }
    return pose;
}

double lowerInk(const Pose& pose, double x) {
    const double age = pose.sinceLanding;
    if (age < 0.0 || age >= RIPPLE_LIFE || RIPPLE_DIM <= 0.0) return 1.0;
    // strength: a quick fade in at the landing, then a long fade out while the fronts travel
    const double strength = RIPPLE_DIM * smoothstep(0.0, 0.05, age) * (1.0 - smoothstep(0.3 * RIPPLE_LIFE, RIPPLE_LIFE, age));
    const double reach = RIPPLE_SPEED * age;
    const double nearest = std::min(std::fabs(x - (BALL2_X - reach)), std::fabs(x - (BALL2_X + reach)));
    if (nearest >= RIPPLE_WIDTH) return 1.0;
    const double band = std::cos(0.5 * NEB_PI * nearest / RIPPLE_WIDTH);
    return 1.0 - strength * band * band;
}

} // namespace title
