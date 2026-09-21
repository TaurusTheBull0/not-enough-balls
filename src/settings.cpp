#include "settings.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <string>

namespace {

// Find `keyWithColon` (e.g. "\"speedMultiplier\":") and stod the number after it — the same
// key-scan + try/catch idiom as game_log.cpp's parseScalar. Returns false (out untouched) if the
// key is absent or unparseable.
bool readNum(const std::string& s, const char* keyWithColon, double& out) {
    size_t k = s.find(keyWithColon);
    if (k == std::string::npos) return false;
    size_t i = k + std::strlen(keyWithColon);
    while (i < s.size() && s[i] == ' ') ++i;
    try {
        out = std::stod(s.substr(i));
        return true;
    } catch (...) {
        return false;
    }
}

bool readBool(const std::string& s, const char* keyWithColon, bool& out) {
    size_t k = s.find(keyWithColon);
    if (k == std::string::npos) return false;
    size_t i = k + std::strlen(keyWithColon);
    while (i < s.size() && s[i] == ' ') ++i;
    if (s.compare(i, 4, "true") == 0  || (i < s.size() && s[i] == '1')) { out = true;  return true; }
    if (s.compare(i, 5, "false") == 0 || (i < s.size() && s[i] == '0')) { out = false; return true; }
    return false;
}

// Clamp into the range; a non-finite value (stod parses "nan"/"inf", which would sail straight
// through std::clamp) falls back to the built-in default instead.
double clampNum(double v, const NumRange& r, double def) {
    if (!std::isfinite(v)) return def;
    return std::clamp(v, r.min, r.max);
}

} // namespace

void loadSettings(Config& cfg) {
    std::ifstream ifs(cfg.settingsPath, std::ios::in | std::ios::binary);
    if (!ifs) return; // first run: keep the defaults
    std::string s((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (s.empty()) return;

    const Config def{}; // built-in defaults, the fallback for garbage values
    const SettingsRanges& R = SETTINGS_RANGES;
    double v = 0.0;
    if (readNum(s, "\"speedMultiplier\":", v))     cfg.speedMultiplier     = clampNum(v, R.speedMultiplier, def.speedMultiplier);
    if (readNum(s, "\"ffPerScore\":", v))          cfg.ffPerScore          = clampNum(v, R.ffPerScore, def.ffPerScore);
    if (readNum(s, "\"sprintUnlockSeconds\":", v)) cfg.sprintUnlockSeconds = clampNum(v, R.sprintUnlockSeconds, def.sprintUnlockSeconds);
    // ("sprintDtStep" in older files is deliberately ignored — it is no longer a setting.)
    if (readNum(s, "\"sprintMaxIters\":", v))
        cfg.sprintMaxIters = (int)std::lround(clampNum(v, R.sprintMaxIters, (double)def.sprintMaxIters));
    if (readNum(s, "\"soundVolume\":", v))
        cfg.soundVolume = (int)std::lround(clampNum(v, R.soundVolume, (double)def.soundVolume));
    if (readNum(s, "\"targetFps\":", v)) {
        // Snap to a legal choice: <=0 (or garbage that rounds there) means uncapped; anything else
        // goes to the nearest real cap so a weird value can't produce a weird frame limit.
        int fps = def.targetFps;
        if (std::isfinite(v)) {
            int iv = (int)std::lround(v);
            if (iv <= 0) {
                fps = 0;
            } else {
                double bestD = 1e18;
                for (int c : SETTINGS_FPS_CHOICES) {
                    if (c == 0) continue;
                    double d = std::fabs((double)c - (double)iv);
                    if (d < bestD) { bestD = d; fps = c; }
                }
            }
        }
        cfg.targetFps = fps;
    }
    bool b = false;
    if (readBool(s, "\"sprintEnabled\":", b))           cfg.sprintEnabled = b;
    if (readBool(s, "\"skipFastForward\":", b))         cfg.skipFastForward = b;
    if (readBool(s, "\"particlesEnabled\":", b))        cfg.particlesEnabled = b;
    if (readBool(s, "\"rowShiftAnimEnabled\":", b))     cfg.rowShiftAnimEnabled = b;
    if (readBool(s, "\"fpsOverlay\":", b))              cfg.fpsOverlay = b;
    if (readBool(s, "\"leftHanded\":", b))              cfg.leftHanded = b;
    if (readBool(s, "\"autoExportFinishedGames\":", b)) cfg.autoExportFinishedGames = b;
    if (readBool(s, "\"statsOverlay\":", b))            cfg.statsOverlay = b;
    if (readBool(s, "\"soundEnabled\":", b))            cfg.soundEnabled = b;
    // "version" is deliberately ignored for now (tolerated hook for future migration).
}

void saveSettings(const Config& cfg) {
    std::ofstream ofs(cfg.settingsPath, std::ios::trunc);
    if (!ofs) return;
    ofs << std::setprecision(17) << std::boolalpha;
    ofs << "{\"version\":1"
        << ",\"speedMultiplier\":"         << cfg.speedMultiplier
        << ",\"ffPerScore\":"              << cfg.ffPerScore
        << ",\"sprintEnabled\":"           << cfg.sprintEnabled
        << ",\"skipFastForward\":"         << cfg.skipFastForward
        << ",\"sprintUnlockSeconds\":"     << cfg.sprintUnlockSeconds
        << ",\"sprintMaxIters\":"          << cfg.sprintMaxIters
        << ",\"particlesEnabled\":"        << cfg.particlesEnabled
        << ",\"rowShiftAnimEnabled\":"     << cfg.rowShiftAnimEnabled
        << ",\"targetFps\":"               << cfg.targetFps
        << ",\"fpsOverlay\":"              << cfg.fpsOverlay
        << ",\"leftHanded\":"              << cfg.leftHanded
        << ",\"autoExportFinishedGames\":" << cfg.autoExportFinishedGames
        << ",\"statsOverlay\":"            << cfg.statsOverlay
        << ",\"soundEnabled\":"            << cfg.soundEnabled
        << ",\"soundVolume\":"             << cfg.soundVolume
        << "}\n";
}

void resetSettingsToDefaults(Config& cfg) {
    const Config def{};
    // Field-by-field, NEVER a whole-struct copy: that would clobber the setDataDir'd paths.
    cfg.speedMultiplier         = def.speedMultiplier;
    cfg.ffPerScore              = def.ffPerScore;
    cfg.sprintEnabled           = def.sprintEnabled;
    cfg.skipFastForward         = def.skipFastForward;
    cfg.sprintUnlockSeconds     = def.sprintUnlockSeconds;
    cfg.sprintMaxIters          = def.sprintMaxIters;
    cfg.particlesEnabled        = def.particlesEnabled;
    cfg.rowShiftAnimEnabled     = def.rowShiftAnimEnabled;
    cfg.targetFps               = def.targetFps;
    cfg.fpsOverlay              = def.fpsOverlay;
    cfg.leftHanded              = def.leftHanded;
    cfg.autoExportFinishedGames = def.autoExportFinishedGames;
    cfg.statsOverlay            = def.statsOverlay;
    cfg.soundEnabled            = def.soundEnabled;
    cfg.soundVolume             = def.soundVolume;
}
