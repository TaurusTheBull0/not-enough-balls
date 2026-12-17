#include "title_mark.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>
#include "Vec2D.h"   // NEB_PI

namespace title {
namespace {

// The letters as absolute SVG path data (M L H V Q Z) in the reference frame. The two o's are not
// letters here: they are the balls.
// @font
// Outlines of Saira, wdth 96 (weight 797 for the upper line, 350 for "Balls"),
// Copyright 2020 The Saira Project Authors, SIL Open Font License 1.1.
const char* const UPPER_LETTERS[] = {
// @upper
    // N
    "M39.19 259.86V55.62H98.81L148.95 149.68H150.75V55.62H206.62V259.86H152.61L96.65 152.92H95.07"
    "V259.86Z",
    // t
    "M425.97 259.86V147.95H401.02V108.46H425.97V64.53H480.65V108.46H510.96V147.95H480.65V259.86Z",
    // E
    "M596.91 259.86V55.62H736.37V99.42H655.29V135.21H723.35V178.25H655.29V216.06H736.37V259.86Z",
    // n
    "M760.51 259.86V108.46H812.19L813.37 126.07H816.12Q820.7 118.38 827.05 114.05"
    "Q833.41 109.73 841 107.91Q848.59 106.09 856.4 106.09Q870.59 106.09 879.1 109.82"
    "Q887.61 113.56 891.96 120.92Q896.31 128.28 897.75 139.17Q899.19 150.05 899.19 164.43V259.86"
    "H845.31V179.53Q845.31 168.73 844.88 162.63Q844.44 156.52 843.03 153.69"
    "Q841.62 150.86 838.56 150.13Q835.5 149.4 830.4 149.4Q824.89 149.4 821.55 150.52"
    "Q818.2 151.63 816.76 154.89Q815.32 158.15 814.86 164.37Q814.39 170.58 814.39 180.83V259.86Z",
    // u
    "M1139.17 262.23Q1125.01 262.23 1116.48 258.48Q1107.94 254.72 1103.58 247.33"
    "Q1099.22 239.93 1097.8 229.06Q1096.38 218.19 1096.38 203.89V108.46H1150.26V188.79"
    "Q1150.26 199.61 1150.7 205.74Q1151.13 211.87 1152.55 214.69Q1153.97 217.52 1157.05 218.22"
    "Q1160.13 218.92 1165.24 218.92Q1170.87 218.92 1174.09 217.88Q1177.32 216.84 1178.77 213.64"
    "Q1180.23 210.45 1180.7 204.18Q1181.18 197.91 1181.18 187.49V108.46H1235.06V259.86H1183.37"
    "L1182.2 242.25H1179.47Q1175.13 249.85 1168.72 254.23Q1162.32 258.62 1154.75 260.42"
    "Q1147.18 262.23 1139.17 262.23Z",
    // g
    "M1321.14 320.92Q1311.54 320.92 1301.47 320.39Q1291.4 319.86 1282.68 318.92"
    "Q1273.97 317.99 1267.85 316.88V281.11Q1274.03 281.19 1280.48 281.27"
    "Q1286.92 281.34 1293.61 281.38Q1300.3 281.42 1306.82 281.42Q1320.2 281.42 1327.58 280.6"
    "Q1334.96 279.78 1338.3 276.95Q1341.63 274.13 1342.45 268.35Q1343.26 262.56 1343.26 252.66V240.31"
    "H1340.65Q1336.24 247.62 1330.31 251.53Q1324.37 255.44 1317.34 256.84"
    "Q1310.31 258.23 1302.24 258.23Q1289.73 258.23 1280.91 254.6Q1272.08 250.96 1266.45 242.42"
    "Q1260.82 233.87 1258.25 219.15Q1255.68 204.42 1255.68 182.06Q1255.68 159.4 1258.31 144.61"
    "Q1260.94 129.82 1266.51 121.46Q1272.09 113.11 1280.82 109.6Q1289.56 106.09 1301.8 106.09"
    "Q1309.79 106.09 1317.29 107.66Q1324.78 109.23 1331.01 113.56Q1337.24 117.88 1341.37 126.04"
    "H1344.27L1345.45 108.46H1397.14V242.88Q1397.14 262.4 1395.27 277.02"
    "Q1393.39 291.64 1386.15 301.37Q1378.9 311.09 1363.59 316Q1348.28 320.92 1321.14 320.92Z"
    "M1326.49 215.47Q1333.41 215.47 1336.69 213.86Q1339.97 212.25 1341.27 207.06"
    "Q1342.59 203.05 1342.92 197.04Q1343.26 191.04 1343.26 182.35Q1343.26 174.13 1343.01 168.14"
    "Q1342.77 162.15 1341.51 158.56Q1340.24 152.55 1336.85 150.83Q1333.47 149.12 1326.49 149.12"
    "Q1320.36 149.12 1316.92 149.98Q1313.49 150.84 1311.92 153.96Q1310.35 157.08 1309.88 163.81"
    "Q1309.41 170.54 1309.41 182.35Q1309.41 194.14 1309.89 200.86Q1310.36 207.59 1311.93 210.67"
    "Q1313.5 213.76 1316.94 214.62Q1320.37 215.47 1326.49 215.47Z",
    // h
    "M1422.13 259.86V39.3H1476.01V125.69H1478.68Q1483.25 118.11 1489.43 113.87"
    "Q1495.62 109.63 1503.07 107.9Q1510.53 106.16 1518.13 106.16Q1532.33 106.16 1540.78 109.86"
    "Q1549.23 113.56 1553.58 120.92Q1557.93 128.28 1559.37 139.17Q1560.81 150.05 1560.81 164.43"
    "V259.86H1506.93V179.53Q1506.93 168.73 1506.5 162.63Q1506.06 156.52 1504.65 153.69"
    "Q1503.24 150.86 1500.18 150.13Q1497.12 149.4 1492.02 149.4Q1486.51 149.4 1483.16 150.52"
    "Q1479.82 151.63 1478.38 154.89Q1476.94 158.15 1476.47 164.37Q1476.01 170.58 1476.01 180.83"
    "V259.86Z",
};
const char* const LOWER_LETTERS[] = {
// @lower
    // B
    "M39.19 934.45V396.29H273.45Q325.21 396.29 355.36 412.85Q385.52 429.41 398.36 459.49"
    "Q411.2 489.57 411.2 531.16Q411.2 565.88 402.05 591.92Q392.9 617.96 373.18 634.62"
    "Q353.46 651.29 321.37 657.88V661Q360.95 667.92 381.53 686.95Q402.11 705.98 409.52 733.22"
    "Q416.93 760.45 416.93 792.98Q416.93 821.4 410.81 847.07Q404.68 872.73 388.8 892.2"
    "Q372.93 911.66 344.12 923.06Q315.31 934.45 269.66 934.45ZM96.05 885.03H258.85"
    "Q297.81 885.03 319.87 874.85Q341.93 864.68 350.97 842.58Q360.02 820.48 360.02 785.98"
    "Q360.02 750.62 349.95 728.74Q339.88 706.86 317.83 696.73Q295.77 686.61 258.85 686.61H96.05Z"
    "M96.05 636.91H256.02Q289.14 636.91 310.81 626.36Q332.47 615.81 343.38 594.46"
    "Q354.29 573.11 354.29 541.78Q354.29 507.66 345.86 486.6Q337.43 465.53 316.16 455.79"
    "Q294.88 446.04 256.02 446.04H96.05Z",
    // a
    "M638.62 940.7Q594.98 940.7 566.06 930.94Q537.14 921.17 523.08 896.04Q509.01 870.9 509.01 825.17"
    "Q509.01 780.38 519.26 754.68Q529.51 728.99 555.05 718.1Q580.58 707.21 626.26 707.21"
    "Q635.11 707.21 651.85 707.57Q668.58 707.93 690.03 708.55Q711.47 709.17 733.28 709.59"
    "Q755.1 710 773.88 710.78V682.79Q773.88 645.24 769.43 623.73Q764.98 602.21 752.2 591.75"
    "Q739.43 581.28 715.57 578.4Q691.71 575.51 653.2 575.51Q636.68 575.51 614.26 576.88"
    "Q591.85 578.26 570.45 580.05Q549.05 581.84 534.7 584.35V539.64Q562.35 534.67 597.91 531.96"
    "Q633.47 529.26 671.96 529.26Q711.81 529.26 739.41 533.95Q767.01 538.64 784.62 549.13"
    "Q802.23 559.62 811.39 577.36Q820.56 595.09 824.18 620.82Q827.8 646.54 827.8 681.58V934.45H780.04"
    "L777.29 876.3H773.22Q762.08 904.57 739.98 918.49Q717.89 932.41 691.11 936.55"
    "Q664.34 940.7 638.62 940.7ZM655.92 895.29Q678.96 895.29 699.13 892.64Q719.3 890 734.65 881.68"
    "Q750 873.36 758.04 856.59Q766.64 838.34 770.26 818.05Q773.88 797.76 773.88 771.22V747.47H640.3"
    "Q608.67 747.47 591.65 752.7Q574.63 757.93 568.34 773.74Q562.04 789.55 562.04 821.46"
    "Q562.04 851.74 569.3 867.82Q576.56 883.91 596.93 889.6Q617.31 895.29 655.92 895.29Z",
    // l
    "M942.9 934.45V353.26H996.81V934.45Z",
    // l
    "M1113.42 934.45V353.26H1167.33V934.45Z",
    // s
    "M1419.65 940.7Q1398.77 940.7 1374.01 939.36Q1349.26 938.03 1325.69 935.9"
    "Q1302.11 933.78 1283.35 931.16V886.11Q1302.52 888.23 1319.5 889.79Q1336.48 891.36 1352.77 892.37"
    "Q1369.06 893.37 1385.3 893.94Q1401.54 894.51 1419.43 894.51Q1458.95 894.51 1477.78 887.71"
    "Q1496.6 880.92 1502.63 865.75Q1508.67 850.58 1508.67 826.09Q1508.67 797.99 1504.58 785.2"
    "Q1500.5 772.41 1489.65 768.13Q1478.81 763.85 1457.46 761.44L1355.34 750.13"
    "Q1321.12 745.94 1302.91 734.58Q1284.7 723.21 1278.02 701.22Q1271.33 679.23 1271.33 645.18"
    "Q1271.33 606.25 1281.57 582.99Q1291.8 559.74 1311.31 548.14Q1330.82 536.54 1358.68 532.9"
    "Q1386.54 529.26 1421.06 529.26Q1440.45 529.26 1462.02 530.6Q1483.58 531.94 1504.06 534.2"
    "Q1524.53 536.46 1539.8 539.87V584.63Q1520.42 581.33 1500.58 579.35Q1480.74 577.37 1460.16 576.42"
    "Q1439.59 575.46 1417.52 575.46Q1387.87 575.46 1366.83 579.2Q1345.8 582.94 1334.8 596.78"
    "Q1323.8 610.61 1323.8 641.86Q1323.8 666.35 1327.67 678.73Q1331.54 691.11 1342.53 695.9"
    "Q1353.52 700.69 1373.94 703.11L1477.57 714.52Q1509.17 717.66 1527.19 726.68"
    "Q1545.22 735.7 1553.01 758.02Q1560.81 780.35 1560.81 825.04Q1560.81 860.99 1552.35 883.69"
    "Q1543.89 906.38 1526.19 918.8Q1508.49 931.22 1481.98 935.96Q1455.48 940.7 1419.65 940.7Z",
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

// Design units -> raster pixels, any affine map: x' = a x + b y + tx, y' = c x + d y + ty.
struct Map {
    double a, b, c, d, tx, ty;
    Pt operator()(double x, double y) const { return Pt{ a * x + b * y + tx, c * x + d * y + ty }; }
};
Map uniform(double s) { return Map{ s, 0.0, 0.0, s, 0.0, 0.0 }; }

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
// pairs are lines, as in SVG. The current point is kept in design units, because H and V carry one
// design coordinate each and the map may turn the axes.
void addPath(Accum& acc, const char* d, const Map& m) {
    double x = 0.0, y = 0.0, startX = 0.0, startY = 0.0;
    char cmd = 0;
    const char* p = d;
    auto number = [&p]() {
        char* end = nullptr;
        const double v = std::strtod(p, &end);
        p = end;
        return v;
    };
    auto lineTo = [&](double nx, double ny) { acc.edge(m(x, y), m(nx, ny)); x = nx; y = ny; };
    while (*p != '\0') {
        const char ch = *p;
        if (ch == ' ' || ch == ',') { ++p; continue; }
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
            cmd = ch;
            ++p;
            if (cmd == 'Z') lineTo(startX, startY);
            continue;
        }
        switch (cmd) {
            case 'M': { x = startX = number(); y = startY = number(); cmd = 'L'; break; }
            case 'L': { const double nx = number(), ny = number(); lineTo(nx, ny); break; }
            case 'H': { lineTo(number(), y); break; }
            case 'V': { lineTo(x, number()); break; }
            case 'Q': {
                const double x1 = number(), y1 = number(), x2 = number(), y2 = number();
                addQuad(acc, m(x, y), m(x1, y1), m(x2, y2));
                x = x2; y = y2;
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
              "the landing's swell and ripple must be over before the next landing");
static_assert(SWAY_PERIOD > 0.0 && BREATH_PERIOD > 0.0, "the rock and the breath need a period");

} // namespace

Raster rasterizeUpper(int frameH) {
    frameH = std::max(1, frameH);
    const double s = frameH / FRAME_H;
    // rows down to just under the upper line's lowest ink
    const int h = std::min(frameH, static_cast<int>(std::ceil(UPPER_BOTTOM * s)) + 1);
    Accum acc(static_cast<int>(std::ceil(FRAME_W * s)), std::max(1, h));
    const Map m = uniform(s);
    for (const char* letter : UPPER_LETTERS) addPath(acc, letter, m);
    addDisc(acc, BALL1_X * s, BALL_REST_Y * s, BALL_RADIUS * s);
    return acc.resolve(0, 0);
}

Raster rasterizeLower(int frameH, double scale, double tilt) {
    frameH = std::max(1, frameH);
    const double s = frameH / FRAME_H;
    // One rectangle for every pose: the word's box at its largest scale, turned as far as it rocks,
    // plus a pixel of clear border.
    const double grow = (1.0 + std::max(0.0, BREATH_AMOUNT)) * (1.0 + std::max(0.0, SWELL_AMOUNT));
    const double reach = std::fabs(SWAY_DEGREES) * NEB_PI / 180.0;
    const double halfW = (INK_RIGHT - INK_LEFT) / 2.0, halfH = (LOWER_BOTTOM - LOWER_TOP) / 2.0;
    const double extX = grow * (halfW * std::cos(reach) + halfH * std::sin(reach));
    const double extY = grow * (halfW * std::sin(reach) + halfH * std::cos(reach));
    const int x0 = static_cast<int>(std::floor((LOWER_CENTER_X - extX) * s)) - 1;
    const int x1 = static_cast<int>(std::ceil((LOWER_CENTER_X + extX) * s)) + 1;
    const int y0 = static_cast<int>(std::floor((LOWER_CENTER_Y - extY) * s)) - 1;
    const int y1 = static_cast<int>(std::ceil((LOWER_CENTER_Y + extY) * s)) + 1;
    scale = std::clamp(scale, 0.5, grow);
    tilt = std::clamp(tilt, -reach, reach);
    Accum acc(std::max(1, x1 - x0), std::max(1, y1 - y0));
    // p' = s * (C + scale * R(tilt) * (p - C)) - origin, with y down (a positive tilt lowers the right end)
    const double cs = std::cos(tilt) * scale * s, sn = std::sin(tilt) * scale * s;
    const Map m{ cs, -sn, sn, cs,
                 s * LOWER_CENTER_X - (cs * LOWER_CENTER_X - sn * LOWER_CENTER_Y) - x0,
                 s * LOWER_CENTER_Y - (sn * LOWER_CENTER_X + cs * LOWER_CENTER_Y) - y0 };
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
    if (!(clock >= 0.0)) clock = 0.0;   // also catches a NaN clock
    pose.lift = heightAt(clock);
    for (int i = 0; i < TRAIL_COUNT; ++i) pose.trail[i] = heightAt(clock - TRAIL[i].lag);
    // the rock and the breath: two sines that start from the designed pose
    pose.lowerTilt = SWAY_DEGREES * NEB_PI / 180.0 * std::sin(2.0 * NEB_PI * clock / SWAY_PERIOD);
    const double breath = 1.0 + BREATH_AMOUNT * std::sin(2.0 * NEB_PI * clock / BREATH_PERIOD);
    const double t = sinceLaunch(clock);
    if (t >= HOP_AIR) {
        pose.sinceLanding = t - HOP_AIR;
        const double rise = smoothstep(0.0, SWELL_ATTACK, pose.sinceLanding);
        const double fall = 1.0 - smoothstep(SWELL_ATTACK, SWELL_ATTACK + SWELL_DECAY, pose.sinceLanding);
        pose.swell = SWELL_AMOUNT * rise * fall;
    }
    pose.lowerScale = breath * (1.0 + pose.swell);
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
