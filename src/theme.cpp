#include "theme.h"
#include "json_util.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <utility>


namespace {

// The original renderer's GRADIENT[9], low -> high value (see docs/ARCHITECTURE.md).
const Rgb8 DEFAULT_STOPS[9] = {
    {240, 192,  80}, {160, 208,  64}, {224,  96,  96}, {240,  64, 102}, {240,  64, 144},
    {208,  64, 160}, { 96, 108, 192}, { 96, 160, 192}, {  0, 160, 160}
};

// Calibration constants of the derivation (all measured on the original literals).
constexpr double ICON_GRAY      = 123.0; // the chrome PNGs' native gray (they are whitened at load)
constexpr double TOGGLE_ON_SCALE = 0.588; // toggle-ON track = accent at 58.8% (orig {150,118,40} -> {150,118,35})
constexpr int    ICON_EXPORT_COOL = 20;  // export icon = secondary text cooled by 20 (r-20, b+20)
// Minimum L* an icon tint must clear the PANEL by (see clearPanel in resolvePalette): the drag handle
// is the subtlest tier that still has to read on a card, disabled icons may sit closer, and the rest
// is a safety net for themes whose panel lands near a tint.
constexpr double ICON_PANEL_STEP_HANDLE = 15.0;
constexpr double ICON_PANEL_STEP_DIM    = 10.0;
constexpr double ICON_PANEL_STEP        = 14.0;

unsigned char to8(double v) {
    long r = std::lround(v);
    return static_cast<unsigned char>(r < 0 ? 0 : (r > 255 ? 255 : r));
}
Rgb8 mixTo(Rgb8 from, Rgb8 to, double k) {
    return { to8(from.r + (to.r - from.r) * k), to8(from.g + (to.g - from.g) * k), to8(from.b + (to.b - from.b) * k), 255 };
}
Rgb8 scaled(Rgb8 c, double f) { return { to8(c.r * f), to8(c.g * f), to8(c.b * f), 255 }; }
Rgb8 withA(Rgb8 c, unsigned char a) { c.a = a; return c; }
Rgb8 cooled(Rgb8 c, int d) { return { to8(c.r - d), c.g, to8(c.b + d), 255 }; }
Rgb8 gray(unsigned char v) { return { v, v, v, 255 }; }

// CIE L* of an (un-rounded) sRGB triple.
double srgbToLin(double c) { c /= 255.0; return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
double lstarF(double r, double g, double b) {
    const double Y = 0.2126 * srgbToLin(r) + 0.7152 * srgbToLin(g) + 0.0722 * srgbToLin(b);
    return Y > 0.008856 ? 116.0 * std::cbrt(Y) - 16.0 : 903.3 * Y;
}
// Mix `from` toward `to` until the mix's L* reaches `target` (bisection; clamps at either end).
Rgb8 mixToLstar(Rgb8 from, Rgb8 to, double target) {
    auto L = [&](double k) {
        return lstarF(from.r + (to.r - from.r) * k, from.g + (to.g - from.g) * k, from.b + (to.b - from.b) * k);
    };
    const double L0 = L(0.0), L1 = L(1.0);
    const bool up = L1 >= L0;
    if (up ? target >= L1 : target <= L1) return mixTo(from, to, 1.0);
    if (up ? target <= L0 : target >= L0) return mixTo(from, to, 0.0);
    double lo = 0.0, hi = 1.0;
    for (int i = 0; i < 40; ++i) {
        const double mid = 0.5 * (lo + hi);
        if ((L(mid) < target) == up) lo = mid; else hi = mid;
    }
    return mixTo(from, to, 0.5 * (lo + hi));
}

std::string lower(std::string s) {
    for (char& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}
bool nameTaken(const std::vector<ThemeEntry>& existing, const std::string& name) {
    const std::string n = lower(name);
    for (const ThemeEntry& e : existing) if (lower(e.theme.name) == n) return true;
    return false;
}
bool idTaken(const std::vector<ThemeEntry>& existing, const std::string& id) {
    for (const ThemeEntry& e : existing) if (e.id == id) return true;
    return false;
}
std::string themePath(const std::string& dir, const std::string& id) {
    return (std::filesystem::path(dir) / (id + ".json")).string();
}

} // namespace

// ── Theme ───────────────────────────────────────────────────────────────────────────────────────

Theme::Theme()
    : name("Default"), ball{255, 255, 255}, background{32, 32, 32}, accent{255, 200, 60},
      blocks(DEFAULT_STOPS, DEFAULT_STOPS + 9), ramp(RampMode::Relative), classicMax(THEME_CLASSIC_DEFAULT) {}

bool operator==(const Theme& a, const Theme& b) {
    return a.name == b.name && a.ball == b.ball && a.background == b.background && a.accent == b.accent &&
           a.blocks == b.blocks && a.ramp == b.ramp && a.classicMax == b.classicMax;
}

const Theme& defaultTheme() {
    static const Theme t{};
    return t;
}

double luma(Rgb8 c) { return 0.299 * c.r + 0.587 * c.g + 0.114 * c.b; }
double lstar(Rgb8 c) { return lstarF(c.r, c.g, c.b); }

// ── Palette derivation ──────────────────────────────────────────────────────────────────────────
// Every neutral role is the background mixed toward the "ink" (white on dark backgrounds, black on
// light ones) until it is as PERCEPTIBLY lighter/darker as the original literal was: the role's
// CIE L* step is measured on the Default (gray 32 -> 32+d) and reproduced on whatever background the
// theme has. So Default is exactly the original literals, a colored background tints every surface
// and text tier consistently, a light background flips the whole scale, and -- the reason for L*
// rather than a fixed mix ratio -- a saturated mid-tone background (a red, a purple) still gets
// margins/panels/buttons that read as distinct, where a 2.7 % sRGB mix vanished into it.
Palette resolvePalette(const Theme& t) {
    const Rgb8 bg = withA(t.background, 255);
    const bool isDark = luma(bg) < 128.0;
    const Rgb8 ink     = isDark ? gray(255) : gray(0);
    const Rgb8 antiInk = isDark ? gray(0)   : gray(255);
    const double Lbg = lstar(bg);
    const double L32 = lstarF(32, 32, 32);
    auto neutral = [&](int d) {                       // Default: 32 -> 32+d, toward the ink
        const double step = lstarF(32 + d, 32 + d, 32 + d) - L32;
        return mixToLstar(bg, ink, isDark ? Lbg + step : Lbg - step);
    };
    auto neutralDown = [&](int d) {                   // Default: 32 -> 32-d, toward the anti-ink
        const double step = L32 - lstarF(32 - d, 32 - d, 32 - d);
        return mixToLstar(bg, antiInk, isDark ? Lbg - step : Lbg + step);
    };

    Palette p{};
    // surfaces                                   Default:
    p.bg            = bg;                      // 32
    p.bgMargin      = neutral(6);              // 38  in-game margins
    p.stripe        = neutral(8);              // 40  History odd-row stripe
    p.panel         = neutral(14);             // 46  modal panel
    p.toast         = withA(neutralDown(12), 220); // 20 @220
    p.backdrop      = withA(neutralDown(14), 160); // 18 @160 translucent data panel
    p.scrim         = { 0, 0, 0, 140 };
    // controls
    p.btn           = neutral(32);             // 64  button idle / slider knob inner
    p.btnPressed    = neutral(48);             // 80
    p.btnDisabled   = neutral(16);             // 48
    p.toggleOff     = neutral(28);             // 60
    p.toggleOn      = scaled(t.accent, TOGGLE_ON_SCALE); // {150,118,35}
    p.rule          = neutral(38);             // 70  separators
    p.track         = neutral(58);             // 90  slider track / disabled control
    p.fill          = neutral(118);            // 150 slider filled portion
    // text
    p.text          = ink;                     // 255 primary: always the full ink
    p.textActive    = neutral(198);            // 230 pressed/active highlight
    p.textReadout   = neutral(183);            // 215 data readouts
    p.textSecondary = neutral(158);            // 190 section headers
    p.textHint      = neutral(148);            // 180 hints
    p.textFps       = withA(neutral(138), 220);// 170 @220 FPS overlay
    p.textDisabled  = neutral(128);            // 160 disabled labels
    p.textDim       = neutral(118);            // 150 dim labels
    p.textMuted     = neutral(78);             // 110 inactive sort arrow
    p.shadow        = isDark ? Rgb8{ 0, 0, 0, 255 } : Rgb8{ 0, 0, 0, 60 };
    // accent + icons. Icons: keep the PNGs' native gray (123) wherever it contrasts with the
    // background, and slide toward the ink when the background's value approaches that gray. The
    // other icon tints are the corresponding UI colors dimmed by the same factor the gray PNG used
    // to apply on the GPU (123/255) -- then floored against the PANEL (clearPanel below).
    p.accent        = withA(t.accent, 255);
    p.accentInk     = luma(p.accent) >= 128.0 ? gray(0) : gray(255);
    {
        // Icons are drawn on panels (cards, modals) as well as on the background, and panel is the
        // tighter constraint: the dimmed tints land within a few L* of it (the card drag handle was
        // invisible on Default -- 53 on a 46 panel). Push a tint that lands too close to the panel
        // toward the ink. A FLOOR: tints that already clear it (the pinned star, delete) are untouched.
        const double Lpanel = lstar(p.panel);
        auto clearPanel = [&](Rgb8 c, double minStep) {
            const double target = isDark ? Lpanel + minStep : Lpanel - minStep;
            const double Lc = lstar(c);
            if (isDark ? (Lc >= target) : (Lc <= target)) return c;
            return mixToLstar(c, ink, target);
        };
        const double nearMid = std::clamp((60.0 - std::fabs(luma(bg) - ICON_GRAY)) / 40.0, 0.0, 1.0);
        const double f = (ICON_GRAY / 255.0) + (1.0 - ICON_GRAY / 255.0) * nearMid;
        p.icon          = mixTo(gray(static_cast<unsigned char>(ICON_GRAY)), ink, nearMid); // 123
        p.iconPressed   = scaled(p.icon, 230.0 / 255.0);      // 111
        p.iconDisabled  = clearPanel(scaled(p.icon, 90.0 / 255.0), ICON_PANEL_STEP_DIM);
        p.iconAccent    = clearPanel(scaled(p.accent, f), ICON_PANEL_STEP);            // pinned star
        p.iconMuted     = clearPanel(scaled(p.textMuted, f), ICON_PANEL_STEP_HANDLE);  // drag handle
        p.iconSecondary = clearPanel(scaled(p.textSecondary, f), ICON_PANEL_STEP);     // delete icon
        p.iconExport    = clearPanel(scaled(cooled(p.textSecondary, ICON_EXPORT_COOL), f), ICON_PANEL_STEP);
    }
    // board
    p.ball          = withA(t.ball, 255);
    p.aimDots       = p.ball;
    p.particle      = t.blocks.empty() ? Rgb8{ 240, 192, 80, 255 } : withA(t.blocks.front(), 255);
    p.danger        = { 240, 120, 120, 255 };
    p.blockText     = rampInk(t.blocks);                       // Default: black
    p.trajectory    = isDark ? Rgb8{ 90, 220, 240, 255 } : Rgb8{ 0, 110, 130, 255 }; // Debug overlay (alpha at the draw site)
    return p;
}

// ── Ramp math (byte-identical to the original renderer.cpp) ─────────────────────────────────────

Rgb8 lerpRgb(Rgb8 a, Rgb8 b, float t) {
    Rgb8 out{};
    out.r = static_cast<unsigned char>(a.r + (b.r - a.r) * t);
    out.g = static_cast<unsigned char>(a.g + (b.g - a.g) * t);
    out.b = static_cast<unsigned char>(a.b + (b.b - a.b) * t);
    out.a = 255;
    return out;
}

Rgb8 rampColorAt(const std::vector<Rgb8>& stops, double t) {
    if (stops.empty()) return { 255, 0, 255, 255 }; // magenta: "no stops" (never after parseTheme)
    if (stops.size() == 1 || t <= 0.0) return stops.front();
    if (t >= 1.0) return stops.back();
    const int N = static_cast<int>(stops.size());
    double scaled = t * (N - 1);
    int idx = static_cast<int>(std::floor(scaled));
    if (idx > N - 2) idx = N - 2;
    float ft = static_cast<float>(scaled - idx);
    return lerpRgb(stops[static_cast<size_t>(idx)], stops[static_cast<size_t>(idx) + 1], ft);
}

double rampT(const Theme& th, unsigned v, int score) {
    double t;
    if (th.ramp == RampMode::Classic) {
        const double cap = th.classicMax > 0 ? static_cast<double>(th.classicMax) : 1.0;
        t = static_cast<double>(v) / cap;
    } else {
        const double denom = RELATIVE_SCALE_BASE * std::exp(-static_cast<double>(score) / RELATIVE_SCALE_BASE)
                           + static_cast<double>(score);
        t = (denom > 0.0) ? (static_cast<double>(v) / denom) : 0.0;
    }
    return std::clamp(t, 0.0, 1.0);
}

Rgb8 blockColor(const Theme& th, unsigned v, int score) {
    return rampColorAt(th.blocks, rampT(th, v, score));
}

Rgb8 rampInk(const std::vector<Rgb8>& stops) {
    // Worst-case contrast of each candidate ink over the ramp (sampled between the stops too).
    double worstBlack = 100.0, worstWhite = 100.0;
    const int samples = 64;
    for (int i = 0; i <= samples; ++i) {
        const double L = lstar(rampColorAt(stops, (double)i / samples));
        worstBlack = std::min(worstBlack, L);          // black ink: contrast = L - 0
        worstWhite = std::min(worstWhite, 100.0 - L);  // white ink: contrast = 100 - L
    }
    return worstWhite > worstBlack ? Rgb8{ 255, 255, 255, 255 } : Rgb8{ 0, 0, 0, 255 };
}

// ── Hex + JSON ──────────────────────────────────────────────────────────────────────────────────

std::string toHex(Rgb8 c) {
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X", c.r, c.g, c.b);
    return buf;
}

bool parseHex(const std::string& s, Rgb8& out) {
    size_t i = 0;
    if (i < s.size() && s[i] == '#') ++i;
    if (s.size() - i != 6) return false;
    unsigned v[6];
    for (int k = 0; k < 6; ++k) {
        char ch = s[i + static_cast<size_t>(k)];
        if (ch >= '0' && ch <= '9')      v[k] = static_cast<unsigned>(ch - '0');
        else if (ch >= 'a' && ch <= 'f') v[k] = static_cast<unsigned>(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') v[k] = static_cast<unsigned>(ch - 'A' + 10);
        else return false;
    }
    out = { static_cast<unsigned char>(v[0] * 16 + v[1]), static_cast<unsigned char>(v[2] * 16 + v[3]),
            static_cast<unsigned char>(v[4] * 16 + v[5]), 255 };
    return true;
}

std::string sanitizeThemeName(const std::string& raw) {
    std::string out;
    for (char ch : raw) {
        unsigned char u = static_cast<unsigned char>(ch);
        if (u >= 32 && u <= 126 && ch != '"' && ch != '\\') out += ch;
    }
    size_t b = out.find_first_not_of(' ');
    if (b == std::string::npos) return {};
    size_t e = out.find_last_not_of(' ');
    out = out.substr(b, e - b + 1);
    if (out.size() > static_cast<size_t>(THEME_NAME_MAX)) out.resize(static_cast<size_t>(THEME_NAME_MAX));
    return out;
}

std::string serializeTheme(const Theme& t) {
    std::string s = "{\"version\":1";
    s += ",\"name\":\"" + jsonu::jsonEscape(t.name) + "\"";
    s += ",\"ball\":\"" + toHex(t.ball) + "\"";
    s += ",\"background\":\"" + toHex(t.background) + "\"";
    s += ",\"accent\":\"" + toHex(t.accent) + "\"";
    s += std::string(",\"ramp\":\"") + (t.ramp == RampMode::Classic ? "classic" : "relative") + "\"";
    s += ",\"classicMax\":" + std::to_string(t.classicMax);
    s += ",\"blocks\":[";
    for (size_t i = 0; i < t.blocks.size(); ++i) {
        if (i) s += ',';
        s += "\"" + toHex(t.blocks[i]) + "\"";
    }
    s += "]}";
    return s;
}

bool parseTheme(const std::string& json, Theme& out) {
    if (json.empty()) return false;
    Theme t{}; // every field starts at its Default
    bool any = false;
    std::string str;
    Rgb8 c;
    if (jsonu::readStr(json, "\"name\":", str)) {
        any = true;
        std::string n = sanitizeThemeName(str);
        if (!n.empty()) t.name = n;
    }
    if (jsonu::readStr(json, "\"ball\":", str))       { any = true; if (parseHex(str, c)) t.ball = c; }
    if (jsonu::readStr(json, "\"background\":", str)) { any = true; if (parseHex(str, c)) t.background = c; }
    if (jsonu::readStr(json, "\"accent\":", str))     { any = true; if (parseHex(str, c)) t.accent = c; }
    if (jsonu::readStr(json, "\"ramp\":", str))       { any = true; t.ramp = (lower(str) == "classic") ? RampMode::Classic : RampMode::Relative; }
    double v = 0.0;
    if (jsonu::readNum(json, "\"classicMax\":", v)) {
        any = true;
        if (std::isfinite(v)) t.classicMax = std::clamp(static_cast<int>(std::lround(v)), THEME_CLASSIC_MIN, THEME_CLASSIC_MAX);
    }
    std::vector<std::string> arr;
    if (jsonu::readStrArray(json, "\"blocks\":", arr) || !arr.empty()) {
        any = true;
        std::vector<Rgb8> stops;
        for (const std::string& h : arr) if (parseHex(h, c)) stops.push_back(c);
        if (stops.size() > static_cast<size_t>(THEME_MAX_STOPS)) stops.resize(static_cast<size_t>(THEME_MAX_STOPS));
        if (stops.size() >= static_cast<size_t>(THEME_MIN_STOPS)) t.blocks = stops;
    }
    if (!any) return false;
    out = t;
    return true;
}

// ── Store ───────────────────────────────────────────────────────────────────────────────────────

std::string slugify(const std::string& name) {
    std::string out;
    bool pendingDash = false;
    for (char ch : name) {
        unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u)) {
            if (pendingDash && !out.empty()) out += '-';
            pendingDash = false;
            out += static_cast<char>(std::tolower(u));
        } else {
            pendingDash = true;
        }
    }
    if (out.empty()) out = "theme";
    return out;
}

bool isValidSlug(const std::string& id) {
    if (id.empty() || id.size() > 64) return false;
    if (id.front() == '-' || id.back() == '-') return false;
    for (char ch : id) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-')) return false;
    }
    return true;
}

std::string uniqueSlug(const std::string& base, const std::vector<ThemeEntry>& existing) {
    const std::string b = isValidSlug(base) ? base : slugify(base);
    if (!idTaken(existing, b)) return b;
    for (int n = 2; n < 10000; ++n) {
        std::string cand = b + "-" + std::to_string(n);
        if (!idTaken(existing, cand)) return cand;
    }
    return b + "-x";
}

std::string nextNewThemeName(const std::vector<ThemeEntry>& existing) {
    for (int n = 1; n < 10000; ++n) {
        std::string name = "Theme " + std::to_string(n);
        if (!nameTaken(existing, name) && !idTaken(existing, slugify(name))) return name;
    }
    return "Theme";
}

std::vector<ThemeEntry> loadThemes(const std::string& dir) {
    std::vector<ThemeEntry> out;
    out.push_back({ DEFAULT_THEME_ID, defaultTheme(), resolvePalette(defaultTheme()), true });

    std::vector<ThemeEntry> user;
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, ec);
    if (!ec) {
        for (const auto& entry : it) {
            std::error_code ec2;
            if (!entry.is_regular_file(ec2)) continue;
            const std::filesystem::path& p = entry.path();
            if (p.extension() != ".json") continue;
            const std::string id = p.stem().string();
            if (id == DEFAULT_THEME_ID || !isValidSlug(id)) continue;
            Theme t;
            if (!parseTheme(jsonu::slurpFile(p.string()), t)) continue;
            Palette pal = resolvePalette(t);
            user.push_back({ id, std::move(t), pal, false });
        }
    }
    std::sort(user.begin(), user.end(), [](const ThemeEntry& a, const ThemeEntry& b) {
        const std::string la = lower(a.theme.name), lb = lower(b.theme.name);
        return la != lb ? la < lb : a.id < b.id;
    });
    for (ThemeEntry& e : user) out.push_back(std::move(e));
    return out;
}

bool loadThemeById(const std::string& dir, const std::string& id, Theme& out) {
    if (id == DEFAULT_THEME_ID) { out = defaultTheme(); return true; }
    if (!isValidSlug(id)) return false;
    return parseTheme(jsonu::slurpFile(themePath(dir, id)), out);
}

bool saveTheme(const std::string& dir, const std::string& id, const Theme& t) {
    if (id == DEFAULT_THEME_ID || !isValidSlug(id)) return false;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec); // no-op if present; never throws
    std::ofstream ofs(themePath(dir, id), std::ios::trunc | std::ios::binary);
    if (!ofs) return false;
    ofs << serializeTheme(t) << '\n';
    ofs.flush();
    return static_cast<bool>(ofs) && ofs.good();
}

bool deleteTheme(const std::string& dir, const std::string& id) {
    if (id == DEFAULT_THEME_ID || !isValidSlug(id)) return false;
    return std::remove(themePath(dir, id).c_str()) == 0;
}

// ── Import ──────────────────────────────────────────────────────────────────────────────────────

bool importThemeFile(const std::string& path, const std::string& themesDir, std::string& msg) {
    Theme t;
    const std::string js = jsonu::slurpFile(path);
    if (js.empty() || js.find("\"blocks\":") == std::string::npos || !parseTheme(js, t)) {
        msg = "Not a theme file";
        return false;
    }
    const std::vector<ThemeEntry> existing = loadThemes(themesDir);
    for (const ThemeEntry& e : existing) {
        if (e.theme == t) { msg = "\"" + t.name + "\" is already installed"; return false; }
    }
    const std::string id = uniqueSlug(slugify(t.name), existing);
    if (!saveTheme(themesDir, id, t)) { msg = "Import failed: " + themesDir; return false; }
    msg = "Imported \"" + t.name + "\"";
    return true;
}

int importThemesFromDir(const std::string& dir, const std::string& themesDir, std::string& msg) {
    std::error_code ec;
    std::filesystem::directory_iterator it(dir, ec);
    if (ec) { msg = "No " + dir + "/ folder"; return 0; }
    std::vector<std::filesystem::path> files;
    for (const auto& e : it) {
        std::error_code ec2;
        if (!e.is_regular_file(ec2)) continue;
        const std::string stem = e.path().stem().string();
        if (e.path().extension() == ".json" && stem.rfind("not_enough_balls_theme_", 0) == 0) files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    int imported = 0, already = 0;
    for (const auto& p : files) {
        std::string m;
        if (importThemeFile(p.string(), themesDir, m)) ++imported;
        else if (m.find("already installed") != std::string::npos) ++already;
    }
    if (imported > 0) msg = "Imported " + std::to_string(imported) + (imported == 1 ? " theme" : " themes") + " from " + dir + "/";
    else if (already > 0) msg = "Nothing new in " + dir + "/";
    else msg = "No not_enough_balls_theme_*.json in " + dir + "/";
    return imported;
}

// ── Ordering ─────────────────────────────────────────────────────────────────────────────────────

std::vector<std::string> loadThemeOrder(const std::string& path) { return loadIdList(path); }

std::vector<std::string> loadIdList(const std::string& path) {
    std::vector<std::string> out;
    const std::string s = jsonu::slurpFile(path);
    size_t i = 0;
    while (i < s.size()) {
        size_t e = s.find('\n', i);
        if (e == std::string::npos) e = s.size();
        std::string id = s.substr(i, e - i);
        if (!id.empty() && id.back() == '\r') id.pop_back();
        if (isValidSlug(id)) out.push_back(id);
        i = e + 1;
    }
    return out;
}

bool saveIdList(const std::string& path, const std::vector<std::string>& ids) {
    std::ofstream ofs(path, std::ios::trunc | std::ios::binary);
    if (!ofs) return false;
    for (const std::string& id : ids) ofs << id << '\n';
    ofs.flush();
    return static_cast<bool>(ofs) && ofs.good();
}

void applyThemeOrder(std::vector<ThemeEntry>& entries, const std::vector<std::string>& order) {
    std::vector<ThemeEntry> sorted;
    std::vector<bool> placed(entries.size(), false);
    for (const std::string& id : order) {
        for (size_t k = 0; k < entries.size(); ++k) {
            if (!placed[k] && entries[k].id == id) { sorted.push_back(entries[k]); placed[k] = true; break; }
        }
    }
    for (size_t k = 0; k < entries.size(); ++k) if (!placed[k]) sorted.push_back(entries[k]);
    entries = std::move(sorted);
}

bool saveThemeOrder(const std::string& path, const std::vector<ThemeEntry>& entries) {
    std::ofstream ofs(path, std::ios::trunc | std::ios::binary);
    if (!ofs) return false;
    for (const ThemeEntry& e : entries) ofs << e.id << '\n';
    ofs.flush();
    return static_cast<bool>(ofs) && ofs.good();
}

int seedStarterThemes(const std::string& themesDir, const std::string& seededPath,
                      const std::string& orderPath,
                      const std::function<std::string(const char*)>& readAsset) {
    std::vector<std::string> offered = loadIdList(seededPath);
    std::vector<std::string> order   = loadIdList(orderPath);
    auto alreadyOffered = [&](const std::string& id) {
        return std::find(offered.begin(), offered.end(), id) != offered.end();
    };

    int installed = 0;
    bool recordChanged = false;
    for (int i = 0; i < STARTER_THEME_COUNT; ++i) {
        const std::string file = STARTER_THEME_FILES[i];
        const size_t dot = file.find_last_of('.');
        const std::string id = dot == std::string::npos ? file : file.substr(0, dot);
        if (!isValidSlug(id) || id == DEFAULT_THEME_ID || alreadyOffered(id)) continue;

        if (!jsonu::slurpFile(themePath(themesDir, id)).empty()) {
            offered.push_back(id);          // the player already owns this id: never clobber, never reconsider
            recordChanged = true;
            continue;
        }
        Theme t;
        if (!parseTheme(readAsset((std::string(STARTER_THEME_ASSET_DIR) + "/" + file).c_str()), t))
            continue;                       // not bundled (the asset is missing from this build): retry next launch
        if (!saveTheme(themesDir, id, t)) continue;
        offered.push_back(id);              // offered once is offered forever, so a later delete sticks
        recordChanged = true;
        ++installed;
        // Take the shipped order into the hub: Default leads an empty ordering, then the starters.
        if (order.empty()) order.push_back(DEFAULT_THEME_ID);
        if (std::find(order.begin(), order.end(), id) == order.end()) order.push_back(id);
    }
    if (recordChanged) {
        saveIdList(seededPath, offered);
        if (installed > 0) saveIdList(orderPath, order);
    }
    return installed;
}
