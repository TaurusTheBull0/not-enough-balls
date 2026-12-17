#pragma once
// The main-menu title mark (raylib-free): "Not Enough" over a larger, lighter "Balls", both lines
// starting and ending on the same ink edges. The o of "Not" and the o of "Enough" are balls. Every
// few seconds the second one bounces: it leaves a trail of where it just was, lands with a small
// thump, and the word "Balls" answers the landing by swelling slightly while a dimmer band ripples
// outward through it from under the ball.
//
// All geometry is in the mark's reference frame: FRAME_W x FRAME_H design units, origin top-left,
// y down, clear space included. A frame drawn `frameH` pixels tall scales every length by
// frameH / FRAME_H.
//
// The rasterize* functions turn the outlines into 8-bit coverage at an exact pixel size; the ui layer
// uploads them as white-on-alpha textures, so the palette ink is a tint, as with the icons. poseAt
// and lowerInk are the whole animation as pure functions of the menu clock. tests/title_audit.cpp
// pins the geometry and the motion.
#include <vector>

namespace title {

// ── geometry ────────────────────────────────────────────────────────────────────────────────────
inline constexpr double FRAME_W = 1600.0;
inline constexpr double FRAME_H = 892.0;
inline constexpr double INK_LEFT  = 35.695;     // both lines start on this edge ...
inline constexpr double INK_RIGHT = 1564.305;   // ... and finish on this one
inline constexpr double BALL_RADIUS = 79.310;
inline constexpr double BALL1_X = 308.240;      // the o of "Not": fixed
inline constexpr double BALL2_X = 992.390;      // the o of "Enough": the one that bounces
inline constexpr double BALL_REST_Y = 160.451;  // both centers at rest
inline constexpr double CAP_LINE_LIFT = 45.631; // the lift that puts the ball's top on the cap line
inline constexpr double LOWER_TOP    = 308.951; // "Balls": its highest ink (the cap line) ...
inline constexpr double LOWER_BOTTOM = 856.490; // ... and its lowest

// ── the bounce (seconds; heights as fractions of HOP_LIFT) ──────────────────────────────────────
inline constexpr double HOP_LIFT        = 68.0;   // rest to apex, in design units: half again past the cap line
inline constexpr double HOP_FIRST_DELAY = 1.5;    // the menu appears -> the first launch
inline constexpr double HOP_INTERVAL    = 4.5;    // one launch -> the next
inline constexpr double HOP_AIR         = 0.52;   // launch -> landing: a throw under constant gravity
inline constexpr double THUMP_LIFT      = 0.08;   // the rebound off the landing (0 = no thump)
inline constexpr double THUMP_AIR       = 0.147;  // its air time: HOP_AIR * sqrt(THUMP_LIFT), the same gravity

// The trail: copies of the ball where it was `lag` seconds ago, nearest first. They sit under the
// ball on the way up and over it on the way down, spread in proportion to its speed, and fall back
// into it at the apex and after the landing.
struct TrailEcho { double lag; double opacity; };
inline constexpr int TRAIL_COUNT = 3;
inline constexpr TrailEcho TRAIL[TRAIL_COUNT] = { { 0.036, 0.42 }, { 0.072, 0.26 }, { 0.108, 0.14 } };

// ── "Balls" answers the landing ─────────────────────────────────────────────────────────────────
inline constexpr double SWELL_AMOUNT = 0.012;   // the lower line grows by this much about its center ...
inline constexpr double SWELL_ATTACK = 0.09;    // ... this fast ...
inline constexpr double SWELL_DECAY  = 1.30;    // ... and eases back over this long (0 amount = off)
inline constexpr double RIPPLE_DIM   = 0.22;    // how far the ripple's band dims the ink (0 = off)
inline constexpr double RIPPLE_SPEED = 1150.0;  // its two fronts leave the point under the ball this fast (units/s)
inline constexpr double RIPPLE_WIDTH = 170.0;   // half-width of each front's band
inline constexpr double RIPPLE_LIFE  = 1.00;    // seconds from the landing until it has faded out

// ── rasters ─────────────────────────────────────────────────────────────────────────────────────
// 8-bit coverage, row-major (0 = outside the ink, 255 = fully inside), with its top-left corner in
// frame pixels: the raster covers frame pixels [x, x + w) x [y, y + h).
struct Raster {
    int x = 0, y = 0, w = 0, h = 0;
    std::vector<unsigned char> a;
};

// The upper line (N t E n u g h) and the fixed first ball, for a frame `frameH` pixels tall.
Raster rasterizeUpper(int frameH);
// "Balls", scaled by `scale` about the lower line's center. For a given frameH the raster's rectangle
// is the same at every scale up to 1 + SWELL_AMOUNT, so one texture can be updated in place.
Raster rasterizeLower(int frameH, double scale);
// The bouncing ball alone, at rest, on the frame's pixel grid, with a one-pixel clear border so it
// can be drawn at a fractional height.
Raster rasterizeBall(int frameH);

// ── animation ───────────────────────────────────────────────────────────────────────────────────
struct Pose {
    double lift = 0.0;                // the bouncing ball's height above rest: 0 at rest, 1 at the apex
    double trail[TRAIL_COUNT] = {};   // its height TRAIL[i].lag seconds ago (equal to lift = hidden)
    double swell = 0.0;               // the lower line is drawn at scale 1 + swell
    double sinceLanding = -1.0;       // seconds since the ball last landed; negative before the first landing
};
// `clock` is seconds since the menu appeared. Between bounces everything is at rest: two solid balls.
Pose poseAt(double clock);
// The ink multiplier of the lower line at frame x (design units): 1 everywhere except inside the
// ripple's band, where it dips by up to RIPPLE_DIM.
double lowerInk(const Pose& pose, double x);

} // namespace title
