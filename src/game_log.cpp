#include "game_log.h"
#include "game.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <algorithm>

std::string makeISO8601UTC(std::time_t t) {
    std::tm tm{};
    #ifdef _WIN32
    gmtime_s(&tm, &t);
    #else
    gmtime_r(&t, &tm);
    #endif
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

void writeGameLogHeader(const char* path, const Game& g) {
    std::ofstream ofs(path, std::ios::trunc);
    if (!ofs) return;
    auto startedAt = makeISO8601UTC(std::time(nullptr));
    ofs << std::setprecision(17);
    // Single JSON object with a rounds array we will append into
    ofs << "{\"startedAt\":\"" << startedAt << "\",";
    ofs << "\"params\":{";
    ofs << "\"gridDim\":[" << g.getGridDim().x << "," << g.getGridDim().y << "],";
    ofs << "\"blockWidth\":" << g.getBlockWidth() << ",";
    ofs << "\"ballRadius\":" << g.getBallRadius() << ",";
    ofs << "\"ballStartPos\":[" << g.getBallStartPos().x << "," << g.getBallStartPos().y << "]";
    ofs << "},\"rounds\":[]}\n";
}

void appendRoundSetup(const char* path, const Game& g, int roundIndex) {
    // Read entire file into memory
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs) return;
    std::string s((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ifs.close();

    std::string entry;
    {
        std::ostringstream oss;
        oss << std::setprecision(17);
        oss << "{";
        oss << "\"roundIndex\":" << roundIndex;
        oss << ",\"firedPos\":[" << g.getBallStartPos().x << "," << g.getBallStartPos().y << "]";
        oss << ",\"firedDir\":[0,0]"; // sentinel: this round has not been fired yet
        oss << ",\"blocks\":[";
        const auto& blks = g.getBlocks();
        for (size_t i = 0; i < blks.size(); ++i) {
            oss << blks[i];
            if (i + 1 < blks.size()) oss << ',';
        }
        oss << "]}";
        entry = oss.str();
    }

    // Append into rounds array: if empty ([]), replace [] with [entry]; else replace ]} with ,entry]}
    bool replaced = false;
    size_t emptyPos = s.find("\"rounds\":[]");
    if (emptyPos != std::string::npos) {
        size_t bracketPos = s.find("[]", emptyPos);
        if (bracketPos != std::string::npos) {
            s.replace(bracketPos, 2, "[" + entry + "]");
            replaced = true;
        }
    }
    if (!replaced) {
        size_t tail = s.rfind("]}");
        if (tail != std::string::npos) {
            s.replace(tail, 2, "," + entry + "]}");
            replaced = true;
        }
    }
    if (!replaced) return; // give up silently if format unexpected

    std::ofstream ofs(path, std::ios::trunc | std::ios::binary);
    if (!ofs) return;
    ofs.write(s.data(), (std::streamsize)s.size());
}

void updateRoundFired(const char* path, const Vec2D<double>& firedDir) {
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs) return;
    std::string s((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ifs.close();

    // Replace the LAST entry's firedDir value (the current round's [0,0] sentinel).
    size_t key = s.rfind("\"firedDir\":");
    if (key == std::string::npos) return;
    size_t lb = s.find('[', key);
    if (lb == std::string::npos) return;
    size_t rb = s.find(']', lb);
    if (rb == std::string::npos) return;

    std::ostringstream oss;
    oss << std::setprecision(17);
    oss << "[" << firedDir.x << "," << firedDir.y << "]";
    s.replace(lb, rb - lb + 1, oss.str());

    std::ofstream ofs(path, std::ios::trunc | std::ios::binary);
    if (!ofs) return;
    ofs.write(s.data(), (std::streamsize)s.size());
}

void finalizeAndArchiveLog(const char* path, int finalScore) {
    // Only act if the log exists (matches the new-game site; equivalent to the game-over
    // site, whose extra rename of a missing file would just fail silently).
    std::ifstream chk(path, std::ios::in | std::ios::binary);
    if (!chk.good()) return;
    chk.close();

    // Load current JSON, insert endedAt/finalScore before the last closing brace, rewrite.
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (ifs) {
        std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        ifs.close();
        auto finishedAt = makeISO8601UTC(std::time(nullptr));
        size_t pos = content.find_last_of('}');
        if (pos != std::string::npos) {
            std::ostringstream meta;
            meta << ",\"endedAt\":\"" << finishedAt << "\",\"finalScore\":" << finalScore;
            content.insert(pos, meta.str());
            std::ofstream ofs(path, std::ios::trunc | std::ios::binary);
            if (ofs) {
                ofs.write(content.data(), (std::streamsize)content.size());
            }
        }
    }
    // Archive the finalized log with a unique epoch timestamp.
    std::time_t now = std::time(nullptr);
    long long epoch = static_cast<long long>(now);
    char dstPath[256];
    std::snprintf(dstPath, sizeof(dstPath), "data/log/%lld.json", epoch);
    std::rename(path, dstPath); // ignore failures silently
}

RestoreResult parseRestoreLog(const char* path,
                              const Vec2D<int>& defGridDim,
                              double defBlockWidth, double defBallRadius,
                              const Vec2D<double>& defBallStart) {
    RestoreResult res;
    res.gridDim    = defGridDim;
    res.blockWidth = defBlockWidth;
    res.ballRadius = defBallRadius;
    res.ballStart  = defBallStart;
    res.firedPos   = defBallStart;

    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs) return res; // ok stays false
    std::string s((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ifs.close();
    if (s.empty()) return res;

    auto parseNumber = [&](const std::string& hay, size_t& i) -> double {
        // skip whitespace
        while (i < hay.size() && (hay[i] == ' ' || hay[i] == '\n' || hay[i] == '\r' || hay[i] == '\t' || hay[i] == ':')) ++i;
        bool neg = false;
        if (i < hay.size() && (hay[i] == '-' || hay[i] == '+')) { neg = (hay[i]=='-'); ++i; }
        size_t j = i;
        bool dotSeen = false; bool expSeen = false;
        while (j < hay.size()) {
            char c = hay[j];
            if ((c >= '0' && c <= '9') || c == '.') {
                if (c == '.') { if (dotSeen) break; dotSeen = true; }
                ++j; continue;
            }
            if (c == 'e' || c == 'E') { if (expSeen) break; expSeen = true; ++j; if (j < hay.size() && (hay[j]=='+'||hay[j]=='-')) ++j; continue; }
            break;
        }
        std::string num = hay.substr(i, j - i);
        i = j;
        try { double v = std::stod(num); return neg ? -v : v; } catch (...) { return 0.0; }
    };
    auto parseVec2 = [&](const std::string& hay, size_t from, const char* key, bool /*integers*/, Vec2D<double>& out) -> bool {
        size_t p = hay.find(key, from);
        if (p == std::string::npos) return false;
        size_t b = hay.find('[', p);
        if (b == std::string::npos) return false;
        ++b;
        size_t i = b;
        double x = parseNumber(hay, i);
        // skip comma
        while (i < hay.size() && hay[i] != ',') ++i;
        if (i < hay.size()) ++i;
        double y = parseNumber(hay, i);
        out = Vec2D<double>(x, y);
        return true;
    };
    auto parseScalar = [&](const std::string& hay, size_t from, const char* key, double& out) -> bool {
        size_t p = hay.find(key, from);
        if (p == std::string::npos) return false;
        size_t i = p + ::strlen(key);
        out = parseNumber(hay, i);
        return true;
    };

    // Extract params (overriding the defaults where present)
    Vec2D<double> gridDimD(static_cast<double>(defGridDim.x), static_cast<double>(defGridDim.y));
    Vec2D<int> gridDimR = defGridDim;
    double blockWidth = defBlockWidth;
    double ballRadius = defBallRadius;
    Vec2D<double> ballStart = defBallStart;
    {
        size_t paramsPos = s.find("\"params\"");
        if (paramsPos != std::string::npos) {
            Vec2D<double> gtmp;
            if (parseVec2(s, paramsPos, "\"gridDim\"", true, gtmp)) { gridDimD = gtmp; }
            gridDimR = Vec2D<int>((int)std::round(gridDimD.x), (int)std::round(gridDimD.y));
            double bw = 0.0; if (parseScalar(s, paramsPos, "\"blockWidth\"", bw)) blockWidth = bw;
            double br = 0.0; if (parseScalar(s, paramsPos, "\"ballRadius\"", br)) ballRadius = br;
            Vec2D<double> bsp;
            if (parseVec2(s, paramsPos, "\"ballStartPos\"", false, bsp)) ballStart = bsp;
        }
    }

    // Find last round entry
    size_t lastRI = s.rfind("\"roundIndex\"");
    if (lastRI == std::string::npos) return res; // no rounds -> nothing to continue

    int lastRoundIdx = 0;
    {
        size_t i = lastRI + ::strlen("\"roundIndex\"");
        double v = parseNumber(s, i);
        lastRoundIdx = (int)std::llround(v);
    }
    Vec2D<double> firedPos = defBallStart;
    parseVec2(s, lastRI, "\"firedPos\"", false, firedPos);
    Vec2D<double> firedDir(0.0, 1.0);
    parseVec2(s, lastRI, "\"firedDir\"", false, firedDir);

    std::vector<unsigned int> blocksParsed;
    {
        size_t bp = s.find("\"blocks\"", lastRI);
        if (bp == std::string::npos) return res;
        size_t lb = s.find('[', bp);
        if (lb == std::string::npos) return res;
        size_t i = lb + 1;
        blocksParsed.clear();
        while (i < s.size()) {
            if (s[i] == ']') { ++i; break; }
            double dv = parseNumber(s, i);
            long long iv = (long long)std::llround(dv);
            if (iv < 0) iv = 0;
            if (iv > 0xFFFFFFFFLL) iv = 0xFFFFFFFFLL;
            blocksParsed.push_back((unsigned int)iv);
            while (i < s.size() && s[i] != ']' && s[i] != ',') ++i;
            if (i < s.size() && s[i] == ',') ++i;
        }
    }
    // Sanity: ensure block count matches grid
    int expected = std::max(1, gridDimR.x * gridDimR.y);
    if ((int)blocksParsed.size() < expected) {
        blocksParsed.resize((size_t)expected, 0u);
    }

    res.ok         = true;
    res.gridDim    = gridDimR;
    res.blockWidth = blockWidth;
    res.ballRadius = ballRadius;
    res.ballStart  = ballStart;
    res.blocks     = std::move(blocksParsed);
    res.firedPos   = firedPos;
    res.firedDir   = firedDir;
    res.lastRoundIdx = lastRoundIdx;
    // A [0,0] firedDir is the "not yet fired" sentinel (real shots are unit vectors with y>0).
    // A real firedDir on the last entry means the game was closed mid-volley -> replay it.
    res.pendingShot = !(firedDir.x == 0.0 && firedDir.y == 0.0);
    return res;
}
