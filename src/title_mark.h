#pragma once
// The main-menu title mark (raylib-free): "Not Enough" over a larger "Balls", both lines starting and
// ending on the same ink edges. "Not Enough" is lettering kept here as outlines, and its two o's are
// balls. "Balls" is a picture, assets/title.png, fitted under it. Every few seconds the second ball
// bounces: it leaves a trail of where it just was and lands with a small thump. The word "Balls" is
// never quite still: it rocks and breathes on two slow sines, and it answers each landing by swelling
// a little more while a dimmer band ripples outward through it from under the ball.
//
// All geometry is in the mark's reference frame: FRAME_W x FRAME_H design units, origin top-left,
// y down, clear space included. A frame drawn `frameH` pixels tall scales every length by
// frameH / FRAME_H.
//
// The rasterize* functions produce 8-bit coverage at an exact pixel size, from the outlines and from
// the picture; the ui layer uploads them as white-on-alpha textures, so the palette ink is a tint, as
// with the icons. poseAt and lowerInk are the whole animation as pure functions of the menu clock.
// tests/title_audit.cpp pins the geometry and the motion.
#include <cstddef>
#include <vector>

namespace title {

// ── the upper line: one typesetting; these numbers and the outlines in title_mark.cpp go together ──
inline constexpr double FRAME_W = 1600.0;
inline constexpr double INK_LEFT  = 39.192;     // @geometry  both lines start on this edge ...
inline constexpr double INK_RIGHT = 1560.808;   // @geometry  ... and finish on this one
inline constexpr double UPPER_TOP    = 39.297;  // @geometry  the upper line: its highest ink ...
inline constexpr double UPPER_BOTTOM = 320.916; // @geometry  ... and its lowest (the g)
inline constexpr double BALL_RADIUS = 78.071;   // @geometry
inline constexpr double BALL1_X = 307.663;      // @geometry  the o of "Not": fixed
inline constexpr double BALL2_X = 997.779;      // @geometry  the o of "Enough": the one that bounces
inline constexpr double BALL_REST_Y = 184.159;  // @geometry  both centers at rest
inline constexpr double CAP_LINE_LIFT = 50.464; // @geometry  the lift that puts the ball's top on the cap line

// ── the lower line's box ─────────────────────────────────────────────────────────────────────────
// The picture's ink (its non-transparent part, whatever empty margin surrounds it) is fitted into
// INK_LEFT..INK_RIGHT x LOWER_TOP..LOWER_BOTTOM: from edge to edge, with its top on LOWER_TOP, or
// smaller and centered if that would make it taller than the box. LOWER_BOTTOM and FRAME_H are set
// for assets/title.png, whose ink is 1299.3 x 416.6 pixels: change them with the picture's proportions.
// (The picture is the word set in Anta, Copyright 2019 The Anta Project Authors, SIL Open Font
// License 1.1.)
inline constexpr double LOWER_TOP    = 353.265; // a clear gap under the g of "Enough"
inline constexpr double LOWER_BOTTOM = 841.2;   // where the ink of assets/title.png ends
inline constexpr double FRAME_H      = 881.0;   // LOWER_BOTTOM plus the clear space the top has

// ── the bounce (seconds; heights as fractions of HOP_LIFT) ──────────────────────────────────────
inline constexpr double HOP_LIFT        = 136.0;  // rest to apex, in design units: well past the cap line
inline constexpr double HOP_FIRST_DELAY = 1.5;    // the menu appears -> the first launch
inline constexpr double HOP_INTERVAL    = 4.5;    // one launch -> the next
inline constexpr double HOP_AIR         = 0.735;  // launch -> landing: a throw under constant gravity
inline constexpr double THUMP_LIFT      = 0.12;   // the rebound off the landing (0 = no thump)
inline constexpr double THUMP_AIR       = 0.255;  // its air time: HOP_AIR * sqrt(THUMP_LIFT), the same gravity

// The trail: copies of the ball where it was `lag` seconds ago, nearest first. They sit under the
// ball on the way up and over it on the way down, spread in proportion to its speed (a longer lag is
// a longer trail), and fall back into it at the apex and after the landing.
struct TrailEcho { double lag; double opacity; };
inline constexpr int TRAIL_COUNT = 3;
inline constexpr TrailEcho TRAIL[TRAIL_COUNT] = { { 0.072, 0.42 }, { 0.144, 0.26 }, { 0.216, 0.14 } };

// ── "Balls" at rest: a slow rock and a slow breath, each on its own period ───────────────────────
inline constexpr double SWAY_DEGREES  = 1.0;    // it tilts this far each way about its center ...
inline constexpr double SWAY_PERIOD   = 6.1;    // ... once per this many seconds (0 degrees = off)
inline constexpr double BREATH_AMOUNT = 0.010;  // it grows and shrinks by this fraction ...
inline constexpr double BREATH_PERIOD = 3.7;    // ... once per this many seconds (0 amount = off)

// ── "Balls" answers the landing, on top of the rock and the breath ──────────────────────────────
inline constexpr double SWELL_AMOUNT = 0.012;   // it grows by this much more ...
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

// The lower line's artwork, prepared once from a picture's coverage: its ink at the picture's own
// size and at every halving, so a pose at any frame size is a short filter away.
struct LowerArt {
    // `w` x `h` pixels stored inside a border of one empty pixel, (w + 2) x (h + 2) bytes in all, so
    // that a filter can read past any edge.
    struct Level {
        int w = 0, h = 0;
        std::vector<unsigned char> a;
        unsigned char at(int x, int y) const { return a[static_cast<size_t>(y + 1) * static_cast<size_t>(w + 2) + static_cast<size_t>(x + 1)]; }
    };
    std::vector<Level> levels;                             // levels[0] is the ink's pixel box; empty: no artwork
    double left = 0.0, right = 0.0, top = 0.0, bottom = 0.0;   // the ink's sub-pixel extent inside levels[0]
};
// `coverage` is `w` x `h` bytes, row-major, 0 = empty and 255 = ink: the alpha channel of the picture.
LowerArt prepareLower(const unsigned char* coverage, int w, int h);

// The upper line (N t E n u g h) and the fixed first ball, for a frame `frameH` pixels tall.
Raster rasterizeUpper(int frameH);
// "Balls": the artwork fitted into the lower line's box, then scaled by `scale` and turned by `tilt`
// radians (positive lowers its right end) about the box's center. For a given frameH the raster's
// rectangle is the same for every pose the animation can reach, so one texture can be updated in
// place. Without artwork the raster is empty.
Raster rasterizeLower(const LowerArt& art, int frameH, double scale, double tilt);
// The bouncing ball alone, at rest, on the frame's pixel grid, with a one-pixel clear border so it
// can be drawn at a fractional height.
Raster rasterizeBall(int frameH);

// ── animation ───────────────────────────────────────────────────────────────────────────────────
struct Pose {
    double lift = 0.0;                // the bouncing ball's height above rest: 0 at rest, 1 at the apex
    double trail[TRAIL_COUNT] = {};   // its height TRAIL[i].lag seconds ago (equal to lift = hidden)
    double lowerScale = 1.0;          // "Balls" is drawn at this scale: the breath times the swell ...
    double lowerTilt = 0.0;           // ... and turned by this many radians: the rock
    double swell = 0.0;               // the landing's share of the scale (lowerScale = breath * (1 + swell))
    double sinceLanding = -1.0;       // seconds since the ball last landed; negative before the first landing
};
// `clock` is seconds since the menu appeared. At 0 everything is in its designed place.
Pose poseAt(double clock);
// The ink multiplier of the lower line at frame x (design units): 1 everywhere except inside the
// ripple's band, where it dips by up to RIPPLE_DIM.
double lowerInk(const Pose& pose, double x);

} // namespace title
