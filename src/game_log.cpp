#include "game_log.h"
#include "game.h"
#include <fstream>
#include <sstream>
#include <iomanip>
#include <iterator>
#include <utility>
#include <cstdio>
#include <cstdlib>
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

// Days since 1970-01-01 for a civil (proleptic Gregorian) date. Portable; avoids the non-standard
// timegm. (Howard Hinnant's days_from_civil.)
static long daysFromCivil(int y, int m, int d) {
    y -= (m <= 2);
    long era = (y >= 0 ? y : y - 399) / 400;
    int  yoe = (int)(y - era * 400);
    int  doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int  doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097L + doe - 719468L;
}

std::string formatHistoryTimestamp(const std::string& isoUtc, std::time_t now) {
    // Expect "YYYY-MM-DDTHH:MM:SSZ"; fall back to the raw string if it doesn't match.
    if (isoUtc.size() < 19 || isoUtc[4] != '-' || isoUtc[7] != '-' || isoUtc[10] != 'T') return isoUtc;
    int Y  = std::atoi(isoUtc.substr(0, 4).c_str());
    int Mo = std::atoi(isoUtc.substr(5, 2).c_str());
    int D  = std::atoi(isoUtc.substr(8, 2).c_str());
    int H  = std::atoi(isoUtc.substr(11, 2).c_str());
    int Mi = std::atoi(isoUtc.substr(14, 2).c_str());
    int S  = std::atoi(isoUtc.substr(17, 2).c_str());
    if (Mo < 1 || Mo > 12 || D < 1 || D > 31) return isoUtc;

    // Reconstruct the UTC instant, then render it in local time (so "Today"/"Yesterday" and the
    // shown clock time match the player's wall clock, not UTC).
    std::time_t utc = (std::time_t)daysFromCivil(Y, Mo, D) * 86400 + H * 3600 + Mi * 60 + S;
    std::tm loc{};
    std::tm nloc{};
    #ifdef _WIN32
    localtime_s(&loc, &utc);
    localtime_s(&nloc, &now);
    #else
    localtime_r(&utc, &loc);
    localtime_r(&now, &nloc);
    #endif

    long entryDay = daysFromCivil(loc.tm_year + 1900, loc.tm_mon + 1, loc.tm_mday);
    long nowDay   = daysFromCivil(nloc.tm_year + 1900, nloc.tm_mon + 1, nloc.tm_mday);
    long diff = nowDay - entryDay; // whole local calendar days between the dates

    static const char* WD[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
    static const char* MO[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    char buf[64];

    if (diff <= 0) { // today (a slightly-future stamp from clock skew also reads as Today)
        int h12 = loc.tm_hour % 12; if (h12 == 0) h12 = 12;
        const char* ap = (loc.tm_hour < 12) ? "AM" : "PM";
        std::snprintf(buf, sizeof(buf), "Today %d:%02d %s", h12, loc.tm_min, ap);
    } else if (diff == 1) {
        std::snprintf(buf, sizeof(buf), "Yesterday");
    } else if (diff < 7) {
        std::snprintf(buf, sizeof(buf), "%s", WD[loc.tm_wday % 7]);
    } else if (loc.tm_year == nloc.tm_year) {
        std::snprintf(buf, sizeof(buf), "%s %d", MO[loc.tm_mon % 12], loc.tm_mday);
    } else {
        std::snprintf(buf, sizeof(buf), "%s %d, %d", MO[loc.tm_mon % 12], loc.tm_mday, loc.tm_year + 1900);
    }
    return std::string(buf);
}

std::string formatHistoryTimestampFull(const std::string& isoUtc) {
    if (isoUtc.size() < 19 || isoUtc[4] != '-' || isoUtc[7] != '-' || isoUtc[10] != 'T') return isoUtc;
    int Y  = std::atoi(isoUtc.substr(0, 4).c_str());
    int Mo = std::atoi(isoUtc.substr(5, 2).c_str());
    int D  = std::atoi(isoUtc.substr(8, 2).c_str());
    int H  = std::atoi(isoUtc.substr(11, 2).c_str());
    int Mi = std::atoi(isoUtc.substr(14, 2).c_str());
    int S  = std::atoi(isoUtc.substr(17, 2).c_str());
    if (Mo < 1 || Mo > 12 || D < 1 || D > 31) return isoUtc;

    std::time_t utc = (std::time_t)daysFromCivil(Y, Mo, D) * 86400 + H * 3600 + Mi * 60 + S;
    std::tm loc{};
    #ifdef _WIN32
    localtime_s(&loc, &utc);
    #else
    localtime_r(&utc, &loc);
    #endif

    static const char* MONTH[] = { "January", "February", "March", "April", "May", "June",
                                   "July", "August", "September", "October", "November", "December" };
    int h12 = loc.tm_hour % 12; if (h12 == 0) h12 = 12;
    const char* ap = (loc.tm_hour < 12) ? "AM" : "PM";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%s %d, %d at %d:%02d %s",
                  MONTH[loc.tm_mon % 12], loc.tm_mday, loc.tm_year + 1900, h12, loc.tm_min, ap);
    return std::string(buf);
}

long nextGameId(const char* counterPath, const char* historyPath) {
    long last = -1;
    {
        std::ifstream counterIn(counterPath, std::ios::in | std::ios::binary);
        if (counterIn) counterIn >> last;
    }
    if (last < 0) {
        // First run with no counter yet: seed once so ids continue past any pre-counter games.
        last = 0;
        std::ifstream hin(historyPath, std::ios::in | std::ios::binary);
        if (hin) last = (long)std::count(std::istreambuf_iterator<char>(hin),
                                         std::istreambuf_iterator<char>(), '\n');
    }
    long id = last + 1;
    std::ofstream counterOut(counterPath, std::ios::trunc | std::ios::binary);
    if (counterOut) counterOut << id << "\n";
    return id;
}

void writeGameLogHeader(const char* path, const Game& g) {
    std::ofstream ofs(path, std::ios::trunc | std::ios::binary);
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

// Collapse a (possibly multi-line) JSON record to a single physical line for NDJSON storage.
// Our records are already single-line, so in practice this is a defensive no-op.
static std::string collapseToOneLine(std::string s) {
    s.erase(std::remove(s.begin(), s.end(), '\n'), s.end());
    s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
    return s;
}

FinalizeResult finalizeAndAppendHistory(const char* path, const char* historyPath, const char* counterPath, int finalScore) {
    // No live log -> nothing to finalize. This makes the first-ever New Game and the New Game that
    // follows a game-over (where the log was already removed) safe no-ops: no bogus line appended.
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs) return {};
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ifs.close();
    if (content.empty()) { std::remove(path); return {}; }

    // The next game id comes from the persistent global counter (seeded once from the store).
    long nextId = nextGameId(counterPath, historyPath);

    // The record will land on the line after the current last one (0-based == current line count;
    // same counting idiom as nextGameId's seed).
    long lineIndex = 0;
    {
        std::ifstream hin(historyPath, std::ios::in | std::ios::binary);
        if (hin) lineIndex = (long)std::count(std::istreambuf_iterator<char>(hin),
                                              std::istreambuf_iterator<char>(), '\n');
    }

    // Build the finalized record IN MEMORY: insert id/endedAt/finalScore before the last '}'.
    auto endedAt = makeISO8601UTC(std::time(nullptr));
    size_t pos = content.find_last_of('}');
    if (pos != std::string::npos) {
        std::ostringstream meta;
        meta << ",\"id\":" << nextId << ",\"endedAt\":\"" << endedAt << "\",\"finalScore\":" << finalScore;
        content.insert(pos, meta.str());
    }

    // Append as one NDJSON line. If the append fails, keep game.json so the run is not lost.
    {
        std::ofstream hist(historyPath, std::ios::app | std::ios::binary);
        if (!hist) return {};
        hist << collapseToOneLine(content) << '\n';
        hist.flush();
        if (!hist.good()) return {};
    }
    // Remove the live log so the next launch will not restore a finished game.
    std::remove(path);
    return { true, nextId, lineIndex };
}

void clearHistoryStore(const char* historyPath, const char* favoritesPath, const char* counterPath) {
    // Removing the counter too makes the next nextGameId re-seed from the (now empty) store, so
    // numbering restarts at #1 — the Settings screen's "full fresh start" semantics.
    std::remove(historyPath);
    std::remove(favoritesPath);
    std::remove(counterPath);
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

    // A finalized log (already appended to the history store) must never be restored as a live run,
    // even if the post-finalize remove failed. The live log never contains finalScore until the
    // instant before removal, so this is a safe, cheap guard.
    if (s.find("\"finalScore\"") != std::string::npos) return res; // ok stays false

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

std::vector<HistoryEntry> loadHistory(const char* historyPath) {
    std::vector<HistoryEntry> out;
    std::ifstream ifs(historyPath, std::ios::in | std::ios::binary);
    if (!ifs) return out;

    // Pull the string value of a "<key>":" field out of a single record line (value has no quotes).
    auto extractQuoted = [](const std::string& line, const char* keyWithColonQuote) -> std::string {
        size_t p = line.find(keyWithColonQuote);
        if (p == std::string::npos) return std::string();
        size_t v = p + std::strlen(keyWithColonQuote); // lands on the first char of the value
        size_t e = line.find('"', v);
        if (e == std::string::npos) return std::string();
        return line.substr(v, e - v);
    };

    std::string line;
    long idx = 0;
    while (std::getline(ifs, line)) {
        long thisIdx = idx++;                          // advance for EVERY physical line
        size_t fp = line.find("\"finalScore\":");
        if (fp == std::string::npos) continue;         // not a finalized record -> skip (kept in file)
        int score = std::atoi(line.c_str() + fp + 13); // value starts right after "finalScore":
        if (score == 0) continue;                      // abandoned bare header -> hide from the table
        HistoryEntry e;
        e.finalScore = score;
        e.endedAt    = extractQuoted(line, "\"endedAt\":\"");
        e.startedAt  = extractQuoted(line, "\"startedAt\":\"");
        e.lineIndex  = thisIdx;
        size_t ip = line.find("\"id\":");
        e.id = (ip != std::string::npos) ? std::atol(line.c_str() + ip + 5) : (thisIdx + 1); // a record without an id: its line number
        out.push_back(std::move(e));
    }
    return out;
}

int historyBestScore(const std::vector<HistoryEntry>& entries) {
    int best = 0;
    for (const auto& e : entries) best = std::max(best, e.finalScore);
    return best;
}

void sortHistory(std::vector<HistoryEntry>& entries, int column, bool descending) {
    auto cmp = [column](const HistoryEntry& a, const HistoryEntry& b) -> bool {
        if (column == 1) { // Score
            if (a.finalScore != b.finalScore) return a.finalScore < b.finalScore;
            return a.id < b.id;  // tiebreak by game number
        }
        return a.id < b.id;      // column 0: Game number (monotonic with time)
    };
    std::stable_sort(entries.begin(), entries.end(),
        [&](const HistoryEntry& a, const HistoryEntry& b) {
            if (a.favorite != b.favorite) return a.favorite; // favorites pinned on top, always
            return descending ? cmp(b, a) : cmp(a, b);        // active sort within each group
        });
}

// Favorites file: one game id per line.
static std::vector<long> readFavoriteIds(const char* favoritesPath) {
    std::vector<long> ids;
    std::ifstream ifs(favoritesPath, std::ios::in | std::ios::binary);
    long v;
    while (ifs >> v) ids.push_back(v);
    return ids;
}
static void writeFavoriteIds(const char* favoritesPath, const std::vector<long>& ids) {
    std::ofstream ofs(favoritesPath, std::ios::trunc | std::ios::binary);
    if (!ofs) return;
    for (long v : ids) ofs << v << "\n";
}

void markFavorites(std::vector<HistoryEntry>& entries, const char* favoritesPath) {
    std::vector<long> ids = readFavoriteIds(favoritesPath);
    for (auto& e : entries)
        e.favorite = std::find(ids.begin(), ids.end(), e.id) != ids.end();
}

bool toggleFavorite(const char* favoritesPath, long id) {
    std::vector<long> ids = readFavoriteIds(favoritesPath);
    auto it = std::find(ids.begin(), ids.end(), id);
    bool nowFavorite;
    if (it != ids.end()) { ids.erase(it); nowFavorite = false; }
    else                 { ids.push_back(id); nowFavorite = true; }
    writeFavoriteIds(favoritesPath, ids);
    return nowFavorite;
}

void deleteGame(const char* historyPath, const char* favoritesPath, long lineIndex, long id) {
    // Rewrite the store without the line at lineIndex.
    std::ifstream ifs(historyPath, std::ios::in | std::ios::binary);
    if (ifs) {
        std::vector<std::string> kept;
        std::string line;
        long idx = 0;
        while (std::getline(ifs, line)) {
            if (idx != lineIndex) kept.push_back(line);
            ++idx;
        }
        ifs.close();
        std::ofstream ofs(historyPath, std::ios::trunc | std::ios::binary);
        if (ofs) for (const auto& l : kept) ofs << l << "\n";
    }
    // Prune the id from favorites (if present).
    std::vector<long> ids = readFavoriteIds(favoritesPath);
    auto it = std::find(ids.begin(), ids.end(), id);
    if (it != ids.end()) { ids.erase(it); writeFavoriteIds(favoritesPath, ids); }
}

// --- Replay record parsing ---------------------------------------------------------------------

// Parse a JSON number beginning at/after index i (skipping leading ws / ':' / ','); advances i.
static double jsonNumberAt(const std::string& s, size_t& i) {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == ':' || s[i] == ',')) ++i;
    size_t j = i;
    while (j < s.size()) {
        char c = s[j];
        if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') { ++j; continue; }
        break;
    }
    double v = 0.0;
    try { v = std::stod(s.substr(i, j - i)); } catch (...) { v = 0.0; }
    i = j;
    return v;
}

// Find `key` from `from`, then parse the following "[x,y]" into out. Returns false if not found.
static bool jsonVec2After(const std::string& s, size_t from, const char* key, Vec2D<double>& out) {
    size_t p = s.find(key, from);
    if (p == std::string::npos) return false;
    size_t b = s.find('[', p);
    if (b == std::string::npos) return false;
    size_t i = b + 1;
    double x = jsonNumberAt(s, i);
    while (i < s.size() && s[i] != ',') ++i;
    if (i < s.size()) ++i;
    double y = jsonNumberAt(s, i);
    out = Vec2D<double>(x, y);
    return true;
}

ReplayData loadGameRecord(const char* historyPath, long lineIndex) {
    ReplayData rd;
    std::ifstream ifs(historyPath, std::ios::in | std::ios::binary);
    if (!ifs) return rd;

    std::string line;
    long idx = 0;
    bool found = false;
    while (std::getline(ifs, line)) {
        if (idx == lineIndex) { found = true; break; }
        ++idx;
    }
    if (!found || line.empty()) return rd;

    // id (root)
    {
        size_t ip = line.find("\"id\":");
        if (ip != std::string::npos) { size_t i = ip + 5; rd.id = (long)std::llround(jsonNumberAt(line, i)); }
    }
    // params
    {
        size_t pp = line.find("\"params\"");
        size_t from = (pp == std::string::npos) ? 0 : pp;
        Vec2D<double> g;
        if (jsonVec2After(line, from, "\"gridDim\"", g))
            rd.gridDim = Vec2D<int>((int)std::llround(g.x), (int)std::llround(g.y));
        size_t bw = line.find("\"blockWidth\"", from);
        if (bw != std::string::npos) { size_t i = bw + std::strlen("\"blockWidth\""); rd.blockWidth = jsonNumberAt(line, i); }
        size_t br = line.find("\"ballRadius\"", from);
        if (br != std::string::npos) { size_t i = br + std::strlen("\"ballRadius\""); rd.ballRadius = jsonNumberAt(line, i); }
        Vec2D<double> bs;
        if (jsonVec2After(line, from, "\"ballStartPos\"", bs)) rd.ballStart = bs;
    }
    // rounds (parse every "roundIndex" object in order)
    int cells = std::max(1, rd.gridDim.x * rd.gridDim.y);
    size_t pos = line.find("\"roundIndex\"");
    while (pos != std::string::npos) {
        size_t nextPos = line.find("\"roundIndex\"", pos + 1);
        ReplayRound r;
        { size_t i = pos + std::strlen("\"roundIndex\""); r.roundIndex = (int)std::llround(jsonNumberAt(line, i)); }
        jsonVec2After(line, pos, "\"firedPos\"", r.firedPos);
        jsonVec2After(line, pos, "\"firedDir\"", r.firedDir);
        size_t bp = line.find("\"blocks\"", pos);
        if (bp != std::string::npos) {
            size_t lb = line.find('[', bp);
            if (lb != std::string::npos) {
                size_t i = lb + 1;
                while (i < line.size()) {
                    if (line[i] == ']') { ++i; break; }
                    double dv = jsonNumberAt(line, i);
                    long iv = (long)std::llround(dv);
                    if (iv < 0) iv = 0;
                    r.blocks.push_back((unsigned int)iv);
                    while (i < line.size() && line[i] != ']' && line[i] != ',') ++i;
                    if (i < line.size() && line[i] == ',') ++i;
                }
            }
        }
        if ((int)r.blocks.size() < cells) r.blocks.resize((size_t)cells, 0u);
        rd.rounds.push_back(std::move(r));
        pos = nextPos;
    }

    rd.ok = !rd.rounds.empty();
    return rd;
}
