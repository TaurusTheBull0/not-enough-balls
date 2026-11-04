#pragma once
// Color themes for Not Enough Balls (raylib-free).
//
// A Theme is the small set of colors a player actually chooses: the ball, the block color RAMP
// (2..16 stops + how block value maps onto it), and TWO UI colors -- a background and an accent --
// from which resolvePalette() derives every other shade the chrome uses (panels, buttons, rules,
// text tiers, icon tints, ...). The derivation is calibrated so the built-in Default theme reproduces
// the game's original hard-coded literals exactly (see resolvePalette in theme.cpp and
// tests/theme_audit.cpp, which asserts it). Themes persist as one-line JSON files, one per theme,
// in Config::themesDir (data/themes/<id>.json); the active one is the "theme" key in settings.json.
//
// This header is include-light (string/vector only) so app.h, renderer.h and the tests can use it
// without raylib; ui/renderer convert Rgb8 -> raylib Color through theme_rl.h.
#include <functional>
#include <string>
#include <vector>

struct Rgb8 { unsigned char r = 0, g = 0, b = 0, a = 255; };
inline bool operator==(Rgb8 x, Rgb8 y) { return x.r == y.r && x.g == y.g && x.b == y.b && x.a == y.a; }
inline bool operator!=(Rgb8 x, Rgb8 y) { return !(x == y); }

// How a block's value picks a position on the ramp.
//   Relative: t = v / (50*e^(-score/50) + score)  -- the ramp tracks the score: the newest (~score)
//             row is always the last stop, leftovers fall back toward the first. (The original
//             Not Enough Balls behavior.)
//   Classic:  t = v / classicMax                  -- a fixed sweep from 0 to classicMax (70 in the
//             game this clone is based on); every block above the cap is the last stop. Iconic.
enum class RampMode { Relative, Classic };

inline constexpr int    THEME_MIN_STOPS       = 2;
inline constexpr int    THEME_MAX_STOPS       = 16;
inline constexpr int    THEME_NAME_MAX        = 24;   // characters; printable ASCII minus `"` and `\`
inline constexpr int    THEME_CLASSIC_MIN     = 10;
inline constexpr int    THEME_CLASSIC_MAX     = 500;
inline constexpr int    THEME_CLASSIC_DEFAULT = 70;
inline constexpr double RELATIVE_SCALE_BASE   = 50.0; // the Relative formula's soft "expected max"
inline constexpr const char* DEFAULT_THEME_ID = "default"; // reserved id of the built-in theme

struct Theme {
    Theme(); // == defaultTheme(): the original colors, so Theme{} is always a complete valid theme
    std::string       name;
    Rgb8              ball;
    Rgb8              background;
    Rgb8              accent;
    std::vector<Rgb8> blocks;      // ramp stops, low -> high value, evenly spaced (THEME_MIN/MAX_STOPS)
    RampMode          ramp;
    int               classicMax;  // Classic cap (THEME_CLASSIC_MIN..MAX); ignored in Relative
};
bool operator==(const Theme& a, const Theme& b);
inline bool operator!=(const Theme& a, const Theme& b) { return !(a == b); }

// Every color role the game draws with, resolved from a Theme. Templated on the color type so
// theme_rl.h can instantiate the same role list over raylib's Color (PaletteT<Color>) without a
// second field list. Neutrals are named by role; the Default values are in resolvePalette's table.
template<class C> struct PaletteT {
    // surfaces
    C bg, bgMargin, stripe, panel, toast, backdrop, scrim;
    // controls
    C btn, btnPressed, btnDisabled, toggleOff, toggleOn, rule, track, fill;
    // text tiers (text = primary ink) + the drop shadow under text
    C text, textActive, textReadout, textSecondary, textHint, textFps, textDisabled, textDim, textMuted, shadow;
    // accent + icon tints (icon PNGs are whitened at load, so a tint IS the displayed color)
    // accentInk = the ink that reads ON the accent (a filled accent chip's label/icon).
    C accent, accentInk, icon, iconPressed, iconDisabled, iconAccent, iconMuted, iconSecondary, iconExport;
    // board. blockText is ONE ink for the whole ramp (never flips per block; see rampInk).
    // trajectory is the Debug page's computed-path overlay: a fixed diagnostic cyan/teal by ink polarity.
    C ball, aimDots, particle, danger, blockText, trajectory;
};
using Palette = PaletteT<Rgb8>;

const Theme& defaultTheme();
Palette      resolvePalette(const Theme& t);
double       luma(Rgb8 c);  // 0.299 r + 0.587 g + 0.114 b, in [0,255] (the light/dark + icon decisions)
double       lstar(Rgb8 c); // CIE L* perceptual lightness in [0,100] (the neutral-shade derivation)

// Ramp math (identical arithmetic to the original renderer -- truncating lerp, alpha forced 255).
Rgb8   lerpRgb(Rgb8 a, Rgb8 b, float t);
Rgb8   rampColorAt(const std::vector<Rgb8>& stops, double t); // t in [0,1]; piecewise-linear over N stops
double rampT(const Theme& t, unsigned v, int score);          // block value -> ramp position [0,1]
Rgb8   blockColor(const Theme& t, unsigned v, int score);     // = rampColorAt(t.blocks, rampT(...))
// The number ink for a whole ramp: black or white, whichever has the better WORST-CASE L* contrast over
// the sampled ramp (ties -> black). One ink per theme, so a block being whittled down never flicks its
// text between white and black. Deliberately NO per-block contrast logic beyond that.
Rgb8   rampInk(const std::vector<Rgb8>& stops);

// Hex "#RRGGBB" <-> Rgb8 (parse also accepts "RRGGBB"; case-insensitive; alpha is always 255).
std::string toHex(Rgb8 c);
bool        parseHex(const std::string& s, Rgb8& out);

// One-line JSON: {"version":1,"name":"..","ball":"#..","background":"#..","accent":"#..",
//                 "ramp":"relative"|"classic","classicMax":70,"blocks":["#..",...]}
// parseTheme is tolerant: a missing/invalid field keeps its Default value, <2 valid stops -> the
// Default stops, >16 -> truncated, classicMax clamped, unknown ramp -> Relative. Returns false (and
// leaves `out` untouched) only when the text contains none of the theme keys.
std::string serializeTheme(const Theme& t);
bool        parseTheme(const std::string& json, Theme& out);
std::string sanitizeThemeName(const std::string& raw); // printable ASCII minus `"` `\`, trimmed, <= THEME_NAME_MAX

// ── The store: data/themes/<id>.json, one theme per file ────────────────────────────────────────
// Ids are immutable slugs chosen from the name at creation (renaming later only changes the JSON
// "name"). The built-in Default is compiled in under the reserved id "default" and never on disk.
struct ThemeEntry { std::string id; Theme theme; Palette pal; bool builtin = false; }; // pal = resolvePalette(theme)

std::string slugify(const std::string& name);       // lowercase [a-z0-9-], runs collapsed, trimmed; "" -> "theme"
bool        isValidSlug(const std::string& id);
std::string uniqueSlug(const std::string& base, const std::vector<ThemeEntry>& existing); // base, base-2, base-3...
std::string nextNewThemeName(const std::vector<ThemeEntry>& existing);                    // "Theme N", unused

std::vector<ThemeEntry> loadThemes(const std::string& dir); // Default first, then user themes by name (ci)
bool loadThemeById(const std::string& dir, const std::string& id, Theme& out); // "default" -> the built-in
bool saveTheme  (const std::string& dir, const std::string& id, const Theme& t); // creates dir; refuses "default"
bool deleteTheme(const std::string& dir, const std::string& id);                 // refuses "default"

// Import: install the theme file at `path` under a fresh slug (skipped if an identical theme is already
// installed). importThemesFromDir installs every not_enough_balls_theme_*.json in `dir` (the desktop path: the
// player drops files into exports/ and taps Import). Both return a toast-ready `msg`.
bool importThemeFile(const std::string& path, const std::string& themesDir, std::string& msg);
int  importThemesFromDir(const std::string& dir, const std::string& themesDir, std::string& msg);

// Player ordering of the hub list: a plain file of ids, one per line (Config::themeOrderPath).
// applyThemeOrder is a stable reorder: ids in the file first (in that order, unknown/deleted ids are
// skipped), then every entry the file does not mention in their existing (name) order -- so an
// externally deleted theme or a freshly imported one never breaks it. saveThemeOrder writes all current ids.
std::vector<std::string> loadThemeOrder(const std::string& path);
// A plain file of theme ids, one per line (both the hub ordering and the starter-seed record).
std::vector<std::string> loadIdList(const std::string& path);
bool saveIdList(const std::string& path, const std::vector<std::string>& ids);
void applyThemeOrder(std::vector<ThemeEntry>& entries, const std::vector<std::string>& order);
bool saveThemeOrder(const std::string& path, const std::vector<ThemeEntry>& entries);

// ── Starter themes (shipped with the app) ───────────────────────────────────────────────────────
// The themes a fresh install comes with. Their files are tracked in the repo at assets/themes/<file>
// (STARTER_THEME_ASSET_DIR; assets/ is the one content directory that also reaches the Android APK)
// and are installed into the runtime store (Config::themesDir, data/themes/, never in git) on first
// run, where they are ordinary editable, deletable themes. To change a shipped starter, edit it in the
// game and copy the saved data/themes/<id>.json back over assets/themes/<id>.json. The id is the stem.
// ORDER MATTERS: this is the order a fresh install sees them in the hub (seedStarterThemes appends
// each installed id to the ordering file), so keep it as the shipped order, not alphabetical.
inline constexpr const char* STARTER_THEME_FILES[] = {
    "light.json", "mono.json", "billiards.json", "candy.json", "ocean.json",
};
inline constexpr int STARTER_THEME_COUNT = (int)(sizeof(STARTER_THEME_FILES) / sizeof(STARTER_THEME_FILES[0]));
inline constexpr const char* STARTER_THEME_ASSET_DIR = "assets/themes";

// Install every starter this install has never been offered, and record that it was offered in
// `seededPath` (one id per line). Consequences, all deliberate:
//   * first run installs them all;
//   * a starter the player DELETED never comes back (its id stays in the record);
//   * an update re-runs this and does nothing -- until the list gains a new file, which is the
//     "cache buster": a new id is unknown to the record, so only that one is installed;
//   * an id the player already owns is never clobbered (it is recorded as offered and skipped);
//   * a starter that is not bundled (a build that skipped build.sh) is NOT recorded, so it installs
//     as soon as the asset shows up rather than being burnt for good.
// Installed ids are appended to `orderPath` in list order (seeding an empty file with the built-in
// Default first), so a fresh install shows them in the shipped order instead of alphabetically.
// `readAsset` returns a bundled file's text ("" if absent). It is a callback because reading
// assets/ needs raylib's asset manager on Android, while this module stays raylib-free.
// Returns how many themes were actually written.
int seedStarterThemes(const std::string& themesDir, const std::string& seededPath,
                      const std::string& orderPath,
                      const std::function<std::string(const char*)>& readAsset);
