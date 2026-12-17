// Theme regression harness (raylib-free). Proves the theme system reproduces the original
// hard-coded colors: (a) resolvePalette(Default) equals every original literal / displayed value,
// (b) blockColor(Default) is byte-identical to the original renderer's GRADIENT + colorForBlock,
// (c) Classic-mode semantics, (d) block-number ink stays black on Default, (e) JSON round trip and
// tolerance, (f) slug helpers, (g) the on-disk store in a temp dir.
//
//   build/theme_audit          (built by CMake; run from the repo root; exit code 0 = clean)
#include "theme.h"
#include "json_util.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

static int failures = 0;
static void check(bool ok, const std::string& what) {
    if (!ok) { std::printf("FAIL: %s\n", what.c_str()); ++failures; }
}
static std::string rgbStr(Rgb8 c) {
    char b[48]; std::snprintf(b, sizeof b, "{%d,%d,%d,%d}", c.r, c.g, c.b, c.a); return b;
}
static void expectRgb(const char* role, Rgb8 got, Rgb8 want) {
    check(got == want, std::string("palette.") + role + " = " + rgbStr(got) + " expected " + rgbStr(want));
}

// ── (b) oracle: the ORIGINAL renderer.cpp code, verbatim except Color -> C4 ─────────────────────
namespace old {
    struct C4 { unsigned char r, g, b, a; };
    constexpr C4 GRADIENT[9] = {
        C4{240, 192,  80, 255}, C4{160, 208,  64, 255}, C4{224,  96,  96, 255}, C4{240,  64, 102, 255},
        C4{240,  64, 144, 255}, C4{208,  64, 160, 255}, C4{ 96, 108, 192, 255}, C4{ 96, 160, 192, 255},
        C4{  0, 160, 160, 255}
    };
    inline C4 lerpColor(const C4 &a, const C4 &b, float t) {
        C4 out{};
        out.r = static_cast<unsigned char>(a.r + (b.r - a.r) * t);
        out.g = static_cast<unsigned char>(a.g + (b.g - a.g) * t);
        out.b = static_cast<unsigned char>(a.b + (b.b - a.b) * t);
        out.a = 255;
        return out;
    }
    inline C4 gradientAt(double t) {
        if (t <= 0.0) return GRADIENT[0];
        if (t >= 1.0) return GRADIENT[8];
        const int N = 9;
        double scaled = t * (N - 1);
        int idx = static_cast<int>(std::floor(scaled));
        float ft = static_cast<float>(scaled - idx);
        return lerpColor(GRADIENT[idx], GRADIENT[idx + 1], ft);
    }
    inline C4 colorForBlock(unsigned int v, int score, double scaleBase = 50.0) {
        double denom = scaleBase * std::exp(-static_cast<double>(score) / scaleBase) + static_cast<double>(score);
        double t = (denom > 0.0) ? (static_cast<double>(v) / denom) : 0.0;
        t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);
        return gradientAt(t);
    }
}
static bool same(Rgb8 a, old::C4 b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

int main() {
    const Theme& D = defaultTheme();
    check(Theme{} == D, "Theme{} equals defaultTheme()");
    check(D.blocks.size() == 9, "Default has 9 stops");

    // (a) the Default palette reproduces every original literal / displayed value
    {
        const Palette p = resolvePalette(D);
        auto g = [](unsigned char v) { return Rgb8{ v, v, v, 255 }; };
        expectRgb("bg",            p.bg,            g(32));
        expectRgb("bgMargin",      p.bgMargin,      g(38));
        expectRgb("stripe",        p.stripe,        g(40));
        expectRgb("panel",         p.panel,         g(46));
        expectRgb("toast",         p.toast,         Rgb8{ 20, 20, 20, 220 });
        expectRgb("backdrop",      p.backdrop,      Rgb8{ 18, 18, 18, 160 });
        expectRgb("scrim",         p.scrim,         Rgb8{ 0, 0, 0, 140 });
        expectRgb("btn",           p.btn,           g(64));
        expectRgb("btnPressed",    p.btnPressed,    g(80));
        expectRgb("btnDisabled",   p.btnDisabled,   g(48));
        expectRgb("toggleOff",     p.toggleOff,     g(60));
        expectRgb("toggleOn",      p.toggleOn,      Rgb8{ 150, 118, 35, 255 }); // accepted deviation from {150,118,40}
        expectRgb("rule",          p.rule,          g(70));
        expectRgb("track",         p.track,         g(90));
        expectRgb("fill",          p.fill,          g(150));
        expectRgb("text",          p.text,          g(255));
        expectRgb("textActive",    p.textActive,    g(230));
        expectRgb("textReadout",   p.textReadout,   g(215));
        expectRgb("textSecondary", p.textSecondary, g(190));
        expectRgb("textHint",      p.textHint,      g(180));
        expectRgb("textFps",       p.textFps,       Rgb8{ 170, 170, 170, 220 });
        expectRgb("textDisabled",  p.textDisabled,  g(160));
        expectRgb("textDim",       p.textDim,       g(150));
        expectRgb("textMuted",     p.textMuted,     g(110));
        expectRgb("shadow",        p.shadow,        Rgb8{ 0, 0, 0, 255 });
        expectRgb("accent",        p.accent,        Rgb8{ 255, 200, 60, 255 });
        expectRgb("accentInk",     p.accentInk,     g(0));   // the gold accent takes black ink
        // icons: the ORIGINAL displayed colors = old tint x the PNGs' 123 gray (icons are now whitened),
        // except where the panel floor lifted them (iconMuted 53 -> 80, iconDisabled 43 -> 68).
        expectRgb("icon",          p.icon,          g(123));
        expectRgb("iconPressed",   p.iconPressed,   g(111));
        expectRgb("iconDisabled",  p.iconDisabled,  g(68));
        expectRgb("iconAccent",    p.iconAccent,    Rgb8{ 123, 96, 29, 255 });
        expectRgb("iconMuted",     p.iconMuted,     g(80));
        expectRgb("iconSecondary", p.iconSecondary, g(92));
        expectRgb("iconExport",    p.iconExport,    Rgb8{ 82, 92, 101, 255 });
        expectRgb("ball",          p.ball,          g(255));
        expectRgb("aimDots",       p.aimDots,       g(255));
        expectRgb("particle",      p.particle,      Rgb8{ 240, 192, 80, 255 });
        expectRgb("danger",        p.danger,        Rgb8{ 240, 120, 120, 255 });
        expectRgb("trajectory",    p.trajectory,    Rgb8{ 90, 220, 240, 255 }); // the old Debug-overlay literal

        // light + mid backgrounds: the scale flips / the icon falls back to the ink
        Theme light = D; light.background = { 235, 235, 235 };
        const Palette pl = resolvePalette(light);
        expectRgb("light.text", pl.text, g(0));
        expectRgb("light.trajectory", pl.trajectory, Rgb8{ 0, 110, 130, 255 });
        check(pl.btn.r < 235 && pl.btn.r > 150, "light.btn is a darker cream, got " + rgbStr(pl.btn));
        expectRgb("light.icon", pl.icon, g(123));
        check(pl.shadow.a == 60, "light.shadow is faint");
        Theme mid = D; mid.background = { 123, 123, 123 };
        const Palette pm = resolvePalette(mid);
        expectRgb("mid.icon", pm.icon, g(255));
        expectRgb("mid.iconAccent", pm.iconAccent, Rgb8{ 255, 200, 60, 255 });
        Theme green = D; green.background = { 20, 60, 30 };
        const Palette pg = resolvePalette(green);
        check(pg.btn.g > pg.btn.r && pg.btn.g > pg.btn.b, "green.btn keeps the green tint " + rgbStr(pg.btn));
        check(pg.text == g(255), "green.text is white");
        // Perceptual calibration: every neutral role is as many L* steps from its background as the
        // original literal was from gray 32, whatever the background -- so a saturated red keeps
        // distinguishable margins/panels/buttons (the old fixed sRGB mix ratio lost them).
        const double dMargin = lstar(g(38)) - lstar(g(32)), dBtn = lstar(g(64)) - lstar(g(32));
        for (Rgb8 bgc : { Rgb8{ 180, 30, 30 }, Rgb8{ 110, 40, 160 }, Rgb8{ 0, 0, 0 }, Rgb8{ 240, 240, 235 }, Rgb8{ 30, 90, 200 } }) {
            Theme t = D; t.background = bgc;
            const Palette pp = resolvePalette(t);
            double m = std::fabs(lstar(pp.bgMargin) - lstar(pp.bg)), b = std::fabs(lstar(pp.btn) - lstar(pp.bg));
            check(std::fabs(m - dMargin) < 0.35, "bgMargin L* step on " + rgbStr(bgc) + " = " + std::to_string(m) + " (want " + std::to_string(dMargin) + ")");
            check(std::fabs(b - dBtn) < 0.35, "btn L* step on " + rgbStr(bgc) + " = " + std::to_string(b) + " (want " + std::to_string(dBtn) + ")");
            // Icons are drawn on cards too, so every icon tint must clear the PANEL, not just the bg
            // (the drag handle used to land ~3 L* from a card and was invisible).
            for (auto [name, c, floor] : { std::tuple<const char*, Rgb8, double>{ "iconMuted", pp.iconMuted, 15.0 },
                                           { "iconDisabled", pp.iconDisabled, 10.0 },
                                           { "iconSecondary", pp.iconSecondary, 14.0 },
                                           { "iconAccent", pp.iconAccent, 14.0 },
                                           { "iconExport", pp.iconExport, 14.0 },
                                           { "icon", pp.icon, 14.0 } }) {
                const double step = std::fabs(lstar(c) - lstar(pp.panel));
                check(step >= floor - 0.35, std::string(name) + " clears the panel on " + rgbStr(bgc) +
                                            ": " + std::to_string(step) + " L* (floor " + std::to_string(floor) + ")");
            }
        }
    }

    // (b) byte-identical block colors vs the original code
    {
        long mismatches = 0;
        for (int score = 1; score <= 300; ++score)
            for (unsigned v = 1; v <= 400; ++v)
                if (!same(blockColor(D, v, score), old::colorForBlock(v, score))) ++mismatches;
        check(mismatches == 0, "blockColor(Default) mismatches vs original: " + std::to_string(mismatches));
        long rampMis = 0;
        for (int i = 0; i <= 10000; ++i) {
            double t = i / 10000.0;
            if (!same(rampColorAt(D.blocks, t), old::gradientAt(t))) ++rampMis;
        }
        check(rampMis == 0, "rampColorAt(Default) mismatches vs original gradientAt: " + std::to_string(rampMis));
        check(rampColorAt(D.blocks, -1.0) == D.blocks.front(), "t<0 -> first stop");
        check(rampColorAt(D.blocks, 2.0) == D.blocks.back(), "t>1 -> last stop");
        std::vector<Rgb8> two = { { 0, 0, 0 }, { 200, 100, 50 } };
        check(rampColorAt(two, 0.5) == Rgb8{ 100, 50, 25, 255 }, "2-stop ramp midpoint");
        std::vector<Rgb8> twelve(12, Rgb8{ 10, 20, 30 });
        twelve[11] = { 250, 240, 230 };
        check(rampColorAt(twelve, 10.0 / 11.0 + 1e-12).r >= 10, "12-stop ramp indexes without overflow");
        check(rampColorAt({}, 0.5) == Rgb8{ 255, 0, 255, 255 }, "empty ramp -> magenta guard");
        check(rampColorAt({ Rgb8{ 1, 2, 3 } }, 0.7) == Rgb8{ 1, 2, 3, 255 }, "1-stop ramp -> that stop");
    }

    // (c) Classic mode
    {
        Theme c = D; c.ramp = RampMode::Classic; c.classicMax = 70;
        check(blockColor(c, 70, 1000) == D.blocks.back(), "classic: v == cap -> last stop");
        check(blockColor(c, 500, 5) == D.blocks.back(), "classic: v > cap -> last stop regardless of score");
        check(blockColor(c, 35, 1000) == rampColorAt(D.blocks, 0.5), "classic: v == cap/2 -> ramp midpoint");
        check(blockColor(c, 35, 3) == blockColor(c, 35, 999), "classic ignores score");
        check(blockColor(D, 35, 3) != blockColor(D, 35, 999), "relative depends on score");
    }

    // (d) block ink: ONE ink per ramp (worst-case contrast); Default is black
    {
        check(resolvePalette(D).blockText == Rgb8{ 0, 0, 0, 255 }, "Default ramp ink is black");
        std::vector<Rgb8> dark = { { 10, 10, 40 }, { 30, 20, 80 }, { 60, 20, 90 } };
        check(rampInk(dark) == Rgb8{ 255, 255, 255, 255 }, "dark ramp gets white ink");
        std::vector<Rgb8> tie = { { 255, 255, 255 }, { 0, 0, 0 } };
        check(rampInk(tie) == Rgb8{ 0, 0, 0, 255 }, "white->black ramp ties -> black");
    }

    // (e) hex + JSON
    {
        Rgb8 c;
        check(parseHex("#abcdef", c) && c == Rgb8{ 0xAB, 0xCD, 0xEF, 255 }, "parseHex lowercase");
        check(parseHex("ABCDEF", c) && c == Rgb8{ 0xAB, 0xCD, 0xEF, 255 }, "parseHex without #");
        check(!parseHex("#abc", c), "parseHex rejects short");
        check(!parseHex("#gg0000", c), "parseHex rejects non-hex");
        check(!parseHex("", c), "parseHex rejects empty");
        check(toHex({ 0, 160, 160 }) == "#00A0A0", "toHex uppercase padded");

        Theme t = D;
        t.name = "My \"Fancy\" Theme\\";
        t.ball = { 1, 2, 3 }; t.background = { 250, 251, 252 }; t.accent = { 9, 8, 7 };
        t.ramp = RampMode::Classic; t.classicMax = 120;
        t.blocks = { { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 } };
        Theme back;
        const std::string js = serializeTheme(t);
        check(parseTheme(js, back), "round trip parses");
        check(back.name == "My Fancy Theme", "name sanitized on parse (quotes/backslash dropped): '" + back.name + "'");
        Theme t2 = t; t2.name = back.name;
        check(back == t2, "round trip preserves every other field");
        check(js.find('\n') == std::string::npos, "serialized theme is one line");
        check(js.rfind("{\"version\":1,\"name\":\"My \\\"Fancy\\\" Theme\\\\\"", 0) == 0, "escaping in output: " + js);

        Theme u = D;
        check(!parseTheme("", u), "empty text rejected");
        check(!parseTheme("{}", u), "object without theme keys rejected");
        check(parseTheme("{\"name\":\"X\"}", u) && u.name == "X" && u.blocks == D.blocks && u.ball == D.ball, "missing fields keep defaults");
        check(parseTheme("{\"ball\":\"#abc\",\"ramp\":\"weird\",\"classicMax\":0}", u) && u.ball == D.ball && u.ramp == RampMode::Relative && u.classicMax == THEME_CLASSIC_MIN, "bad hex / unknown ramp / low cap tolerated");
        check(parseTheme("{\"classicMax\":9999,\"ramp\":\"CLASSIC\"}", u) && u.classicMax == THEME_CLASSIC_MAX && u.ramp == RampMode::Classic, "cap clamped, ramp case-insensitive");
        check(parseTheme("{\"blocks\":[\"#ff0000\"]}", u) && u.blocks == D.blocks, "1 stop -> default stops");
        std::string many = "{\"blocks\":[";
        for (int i = 0; i < 17; ++i) { if (i) many += ','; many += "\"#010203\""; }
        many += "]}";
        check(parseTheme(many, u) && u.blocks.size() == 16, "17 stops -> truncated to 16");
        check(parseTheme("{\"blocks\":[\"#ff0000\",\"junk\",\"00ff00\"]}", u) && u.blocks.size() == 2, "invalid stops skipped");
        check(parseTheme("{\"name\":\"ball\\\":\\\"#FF0000\",\"ball\":\"#000001\"}", u) && u.ball == Rgb8{ 0, 0, 1, 255 }, "escaped value cannot spoof a key");
        std::string longName(40, 'a');
        check(sanitizeThemeName("  " + longName + "  ").size() == static_cast<size_t>(THEME_NAME_MAX), "name truncated to max");
        check(sanitizeThemeName("\t\"\\\"").empty(), "name of only illegal chars -> empty");
    }

    // (f) slugs
    {
        check(slugify("My Theme!") == "my-theme", "slugify basic: " + slugify("My Theme!"));
        check(slugify("  --  ") == "theme", "slugify empty -> theme");
        check(slugify("Default") == "default", "slugify Default");
        check(slugify("  Ocean  Blue 2 ") == "ocean-blue-2", "slugify collapses runs: " + slugify("  Ocean  Blue 2 "));
        check(isValidSlug("ocean-blue-2") && !isValidSlug("-x") && !isValidSlug("Ocean") && !isValidSlug(""), "isValidSlug");
        ThemeEntry dflt; dflt.id = "default"; dflt.theme = D; dflt.builtin = true;
        std::vector<ThemeEntry> ex{ dflt };
        check(uniqueSlug("default", ex) == "default-2", "uniqueSlug avoids the built-in id");
        check(uniqueSlug("x", ex) == "x", "uniqueSlug passes free ids");
        Theme t1 = D; t1.name = "Theme 1";
        ThemeEntry taken; taken.id = "theme-1"; taken.theme = t1; taken.builtin = false;
        ex.push_back(taken);
        check(nextNewThemeName(ex) == "Theme 2", "nextNewThemeName skips taken names: " + nextNewThemeName(ex));
    }

    // (g) the store, in a scratch directory
    {
        std::random_device rd;
        const std::string dir = (std::filesystem::temp_directory_path() / ("not_enough_balls_theme_audit_" + std::to_string(rd()))).string();
        std::vector<ThemeEntry> none = loadThemes(dir);
        check(none.size() == 1 && none[0].builtin && none[0].id == "default", "missing dir -> just Default");
        Theme a = D; a.name = "Zebra"; a.ball = { 1, 1, 1 };
        Theme b = D; b.name = "apple"; b.ramp = RampMode::Classic;
        check(saveTheme(dir, "zebra", a), "saveTheme creates the dir and writes");
        check(saveTheme(dir, "apple", b), "saveTheme second");
        check(!saveTheme(dir, "default", a), "saveTheme refuses the reserved id");
        check(!saveTheme(dir, "Bad Id", a), "saveTheme refuses invalid ids");
        std::vector<ThemeEntry> all = loadThemes(dir);
        check(all.size() == 3, "loadThemes finds both");
        check(all.size() == 3 && all[0].id == "default" && all[1].id == "apple" && all[2].id == "zebra", "Default first, then by name (ci)");
        Theme got;
        check(loadThemeById(dir, "zebra", got) && got == a, "loadThemeById round trip");
        check(loadThemeById(dir, "default", got) && got == D, "loadThemeById default");
        check(!loadThemeById(dir, "nope", got), "loadThemeById missing -> false");
        check(deleteTheme(dir, "apple") && loadThemes(dir).size() == 2, "deleteTheme");
        check(!deleteTheme(dir, "default"), "deleteTheme refuses default");
        // import: a dropped export file installs under a fresh slug; identical content is refused
        const std::string dropDir = dir + "/drop";
        std::error_code ecd;
        std::filesystem::create_directories(dropDir, ecd);
        { std::ofstream f(dropDir + "/not_enough_balls_theme_zebra.json", std::ios::binary); f << serializeTheme(a) << "\n"; }
        Theme c = D; c.name = "Zebra"; c.accent = { 5, 6, 7 };
        { std::ofstream f(dropDir + "/not_enough_balls_theme_other.json", std::ios::binary); f << serializeTheme(c) << "\n"; }
        { std::ofstream f(dropDir + "/not_enough_balls_game_9.json", std::ios::binary); f << "{\"id\":9,\"rounds\":[{\"blocks\":[1,2,3]}]}\n"; }
        std::string im;
        check(importThemesFromDir(dropDir, dir, im) == 1, "import installs only the new theme: " + im);
        std::vector<ThemeEntry> after = loadThemes(dir);
        check(after.size() == 3 && after[2].id == "zebra-2" && after[2].theme == c, "imported duplicate name gets slug zebra-2");
        check(importThemesFromDir(dropDir, dir, im) == 0 && im.find("Nothing new") != std::string::npos, "re-import is a no-op: " + im);
        check(!importThemeFile(dropDir + "/not_enough_balls_game_9.json", dir, im), "a game record is not a theme");
        // ordering: saved ids come first in that order; unknown ids are skipped; unmentioned entries follow
        const std::string orderPath = dir + "/theme_order.txt";
        std::vector<ThemeEntry> ord = loadThemes(dir); // default, zebra, zebra-2 (by name)
        std::swap(ord[0], ord[2]);
        check(saveThemeOrder(orderPath, ord), "saveThemeOrder");
        { std::ofstream f(orderPath, std::ios::app | std::ios::binary); f << "ghost-theme\n"; } // an id that no longer exists
        std::vector<ThemeEntry> re = loadThemes(dir);
        applyThemeOrder(re, loadThemeOrder(orderPath));
        check(re.size() == 3 && re[0].id == ord[0].id && re[1].id == ord[1].id && re[2].id == ord[2].id, "applyThemeOrder restores the saved order and ignores ghosts");
        Theme fresh = D; fresh.name = "Newcomer";
        saveTheme(dir, "newcomer", fresh);
        std::vector<ThemeEntry> re2 = loadThemes(dir);
        applyThemeOrder(re2, loadThemeOrder(orderPath));
        check(re2.size() == 4 && re2[3].id == "newcomer", "an entry missing from the order file is appended");
        std::filesystem::remove_all(dir, ecd);
    }

    // (g) starter themes: installed once per id, never re-added, never clobbering
    {
        std::random_device rdg;
        const std::string dir = (std::filesystem::temp_directory_path() / ("not_enough_balls_starter_audit_" + std::to_string(rdg()))).string();
        std::error_code ecd;
        std::filesystem::create_directories(dir, ecd);
        auto stem = [](const char* f) { std::string s2 = f; size_t d = s2.find_last_of('.'); return d == std::string::npos ? s2 : s2.substr(0, d); };
        // the shipped list itself must be sane, and must match the files in assets/themes
        std::vector<std::string> ids;
        for (int i = 0; i < STARTER_THEME_COUNT; ++i) {
            const std::string id = stem(STARTER_THEME_FILES[i]);
            check(isValidSlug(id) && id != DEFAULT_THEME_ID, std::string("starter id is a usable slug: ") + id);
            check(std::find(ids.begin(), ids.end(), id) == ids.end(), "starter ids are unique: " + id);
            ids.push_back(id);
            std::error_code ecs;
            if (std::filesystem::exists(STARTER_THEME_ASSET_DIR, ecs))   // only meaningful from the repo root
                check(std::filesystem::exists(std::string(STARTER_THEME_ASSET_DIR) + "/" + STARTER_THEME_FILES[i], ecs),
                      std::string(STARTER_THEME_ASSET_DIR) + "/" + STARTER_THEME_FILES[i] + " exists (tracked, ships in the APK)");
        }

        const std::string sdir = dir + "/starters", spath = dir + "/seeded.txt";
        std::error_code ecs; std::filesystem::create_directories(sdir, ecs);
        auto reader = [&](const char* path) -> std::string {
            const std::string p2 = path;
            for (int i = 0; i < STARTER_THEME_COUNT; ++i)
                if (p2.find(STARTER_THEME_FILES[i]) != std::string::npos) {
                    Theme t = D; t.name = "Starter " + std::to_string(i);
                    return serializeTheme(t);
                }
            return "";   // not a listed starter: nothing bundled
        };
        // a build with no bundled assets must not burn the starters: nothing installed, nothing recorded
        auto noAssets = [](const char*) { return std::string(); };
        const std::string sorder = dir + "/order.txt";
        check(seedStarterThemes(sdir, spath, sorder, noAssets) == 0, "no bundled assets -> nothing installed");
        check(loadIdList(spath).empty(), "no bundled assets -> nothing recorded (it retries next launch)");
        check(seedStarterThemes(sdir, spath, sorder, reader) == STARTER_THEME_COUNT, "first run installs every starter");
        {   // the hub order must be the SHIPPED order, Default first -- not alphabetical
            std::vector<std::string> want{ DEFAULT_THEME_ID };
            for (const std::string& id : ids) want.push_back(id);
            check(loadIdList(sorder) == want, "installed starters land in the shipped order");
            std::vector<ThemeEntry> hub = loadThemes(sdir);
            applyThemeOrder(hub, loadIdList(sorder));
            bool ok = hub.size() == want.size();
            for (size_t k = 0; ok && k < want.size(); ++k) ok = (hub[k].id == want[k]);
            check(ok, "the hub lists them in the shipped order");
        }
        check((int)loadIdList(spath).size() == STARTER_THEME_COUNT, "every starter is recorded as offered");
        check(seedStarterThemes(sdir, spath, sorder, reader) == 0, "a second run (an app update) installs nothing");

        deleteTheme(sdir, ids[0]);
        check(seedStarterThemes(sdir, spath, sorder, reader) == 0, "a DELETED starter is never re-added");
        Theme gone;
        check(!loadThemeById(sdir, ids[0], gone) || jsonu::slurpFile(sdir + "/" + ids[0] + ".json").empty(),
              "the deleted starter really is still gone");

        // a fresh install whose user already owns one of the starter ids: never clobber it
        const std::string cdir = dir + "/clash", cpath = dir + "/clash_seeded.txt";
        std::filesystem::create_directories(cdir, ecs);
        Theme mine = D; mine.name = "Mine"; mine.accent = { 7, 8, 9 };
        check(saveTheme(cdir, ids[0], mine), "pre-existing theme saved under a starter id");
        check(seedStarterThemes(cdir, cpath, dir + "/clash_order.txt", reader) == STARTER_THEME_COUNT - 1, "the clashing starter is skipped");
        Theme back;
        check(loadThemeById(cdir, ids[0], back) && back.name == "Mine", "the player's theme survived seeding");
        std::filesystem::remove_all(dir, ecd);
    }

    if (failures == 0) std::printf("theme_audit: all checks passed\n");
    else std::printf("theme_audit: %d check(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
