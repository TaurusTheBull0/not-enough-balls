#include <iostream>
#ifdef _WIN32
extern "C" __declspec(dllimport) int __stdcall FreeConsole(void);
#endif
#include <cstdlib>
#include <ctime>
#include <raylib.h>
#include "Vec2D.h"
#include "coordinate_transform.h"
#include "physics.h"
#include "game.h"
#include "renderer.h"
#include <cmath>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <ctime>
#include <cstdio>
#include <cstring>

// Raylib defines a PI macro; undefine it to avoid name collision and then define a double PI
#ifdef PI
#undef PI
#endif
const double PI = 3.14159265358979323846;

#include <memory>
int main()
{
    #ifdef _WIN32
        FreeConsole();
    #endif

    // Window & View
    Vec2D<int> WINDOW_DIM(800, 1650);
    // Margins in VIEW UNITS (scale with window); previously pixels
    double marginLeftU = 0.0, marginRightU = 0.0, marginTopU = 2.0, marginBottomU = 2.0;
    const Color BACKGROUND_COLOR_1 = {32, 32, 32, 255};
    const Color BACKGROUND_COLOR_2 = {38, 38, 38, 255};
    const Vec2D<int> gridDim(7, 9);
    // Gameplay config (mirrors docs/reference/parameters.txt; also used as the
    // defaults when restoring a logged game).
    const double        BLOCK_WIDTH = 0.9;      // block side length, view units
    const double        BALL_RADIUS = 0.15;     // ball radius, view units
    const Vec2D<double> BALL_START(3.5, 0.15);  // launch origin (centre-bottom)
    // Sprint / fast-forward pacing
    const double SPRINT_DT_STEP = 0.0025;       // ~400 Hz base step while sprinting
    const int    SPRINT_MAX_ITERS = 200000;     // safety cap on the sprint busy-loop
    const double SPRINT_UNLOCK_SECONDS = 3.0;   // fast-forward seconds before sprint unlocks

    // Simulation and input state
    std::unique_ptr<Game> game;
    std::unique_ptr<Renderer> renderer;
    Vec2D<double> ballDir(0, 1);
    double speedMultiplier = 10.0;
    bool isAiming = false;
    Vec2D<double> aimAnchor(0,0);
    const double aimMinPull = 0.8;
    const double aimMinAngle = 0.045;

    // Screens
    enum class Screen { MainMenu, InGame, Customization, Settings, GameOver };
    Screen screen = Screen::MainMenu;
    bool gameStarted = false; // controls Continue availability

    // Window setup
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(WINDOW_DIM.x, WINDOW_DIM.y, "Not Enough Balls");
    // Set application/window icon
    {
        Image icon = LoadImage("assets/icon.png");
        if (icon.data != nullptr) {
            SetWindowIcon(icon);
        }
        UnloadImage(icon);
    }
    SetTargetFPS(60);

    // Assets
    Texture2D sprintTex = LoadTexture("assets/sprint.png");
    Texture2D fastTex = LoadTexture("assets/fast_forward.png");
    Texture2D backTex = LoadTexture("assets/back.png");
    Texture2D titleTex = LoadTexture("assets/title.png");

    // Speed control state
    bool sprintActive = false;
    bool fastForwardActive = false;
    double fastForwardTimer = 0.0;
    bool sprintAvailable = false;
    bool confirmNewGame = false; // modal confirmation for starting a new game
    bool confirmConsumeClick = false; // ignore the click that opened the modal until mouse is released
    // Button press tracking (press-release must occur on same button)
    bool pressedGameOverBack = false;
    bool pressedSpeedButton = false;
    bool pressedBackInGame = false;
    int  pressedMainMenuIndex = -1; // -1 when none
    int  pressedModalButton = 0;    // 0 none, 1=Cancel, 2=Start New
    bool pressedBackSimple = false; // Customization/Settings back
    // Fast-forward scaling: make simulation speed scale with score so FF keeps up at large scores
    // ffPerScore is the proportionality constant; effective factor = clamp(1 + ffPerScore*(score-1), minFF, maxFF)
    const double ffPerScore = 0.02; // 2% extra speed per score point
    const double minFastForwardFactor = 5.0; // never slower than the old 5x
    const double maxFastForwardFactor = 300.0; // safety cap to avoid absurdly large steps

    // --- Simple JSON log (NDJSON) state ---
    const char* GAME_LOG_PATH = "data/game.json";
    int roundIndex = 0; // incremented on each volley fire
    auto makeISO8601UTC = [](std::time_t t) {
        std::tm tm{};
        #ifdef _WIN32
        gmtime_s(&tm, &t);
        #else
        gmtime_r(&t, &tm);
        #endif
        std::ostringstream oss;
        oss << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
        return oss.str();
    };
    auto writeGameLogHeader = [&](const Game& g) {
        std::ofstream ofs(GAME_LOG_PATH, std::ios::trunc);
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
    };
    auto appendRoundLog = [&](const Game& g, int idx, const Vec2D<double>& firedPos, const Vec2D<double>& firedDir) {
        // Read entire file into memory
        std::ifstream ifs(GAME_LOG_PATH, std::ios::in | std::ios::binary);
        if (!ifs) return;
        std::string s((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        ifs.close();

        auto buildEntry = [&]() {
            std::ostringstream oss;
            oss << std::setprecision(17);
            oss << "{";
            oss << "\"roundIndex\":" << idx;
            oss << ",\"firedPos\":[" << firedPos.x << "," << firedPos.y << "]";
            oss << ",\"firedDir\":[" << firedDir.x << "," << firedDir.y << "]";
            oss << ",\"blocks\":[";
            const auto& blks = g.getBlocks();
            for (size_t i = 0; i < blks.size(); ++i) {
                oss << blks[i];
                if (i + 1 < blks.size()) oss << ',';
            }
            oss << "]}";
            return oss.str();
        };
        std::string entry = buildEntry();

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

        std::ofstream ofs(GAME_LOG_PATH, std::ios::trunc | std::ios::binary);
        if (!ofs) return;
        ofs.write(s.data(), (std::streamsize)s.size());
    };

    // --- Restore from existing log file (if present) ---
    bool autoReplayPending = false;         // restore found and ready for an auto replay
    bool autoReplayArmed = false;           // set to true when user presses Continue the first time after restore
    Vec2D<double> autoReplayDir(0.0, 1.0);  // direction to use for that launch
    auto tryRestoreFromLog = [&]() -> bool {
        std::ifstream ifs(GAME_LOG_PATH, std::ios::in | std::ios::binary);
        if (!ifs) return false;
        std::string s((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        ifs.close();
        if (s.empty()) return false;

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
        auto parseVec2 = [&](const std::string& hay, size_t from, const char* key, bool integers, Vec2D<double>& out) -> bool {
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

        // Extract params
        Vec2D<double> gridDimD(static_cast<double>(gridDim.x), static_cast<double>(gridDim.y));
        Vec2D<int> gridDimR = gridDim;
        double blockWidth = BLOCK_WIDTH;
        double ballRadius = BALL_RADIUS;
        Vec2D<double> ballStart = BALL_START;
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
        if (lastRI == std::string::npos) return false; // no rounds -> nothing to continue
        // roundIndex value
        int lastRoundIdx = 0;
        {
            size_t i = lastRI + ::strlen("\"roundIndex\"");
            double v = parseNumber(s, i);
            lastRoundIdx = (int)std::llround(v);
        }
        // firedPos
        Vec2D<double> firedPos = BALL_START;
        parseVec2(s, lastRI, "\"firedPos\"", false, firedPos);
        // firedDir
        Vec2D<double> firedDir(0.0, 1.0);
        parseVec2(s, lastRI, "\"firedDir\"", false, firedDir);
        // blocks array
        std::vector<unsigned int> blocksParsed;
        {
            size_t bp = s.find("\"blocks\"", lastRI);
            if (bp == std::string::npos) return false;
            size_t lb = s.find('[', bp);
            if (lb == std::string::npos) return false;
            size_t i = lb + 1;
            blocksParsed.clear();
            while (i < s.size()) {
                // end of blocks
                if (s[i] == ']') { ++i; break; }
                double dv = parseNumber(s, i);
                long long iv = (long long)std::llround(dv);
                if (iv < 0) iv = 0;
                if (iv > 0xFFFFFFFFLL) iv = 0xFFFFFFFFLL;
                blocksParsed.push_back((unsigned int)iv);
                // skip separators
                while (i < s.size() && s[i] != ']' && s[i] != ',') ++i;
                if (i < s.size() && s[i] == ',') ++i;
            }
        }
        // Sanity: ensure block count matches grid
        int expected = std::max(1, gridDimR.x * gridDimR.y);
        if ((int)blocksParsed.size() < expected) {
            blocksParsed.resize((size_t)expected, 0u);
        }

        // Build game and renderer matching the logged params
        game = std::make_unique<Game>(gridDimR, blockWidth, ballRadius, ballStart);
        renderer = std::make_unique<Renderer>(*game);
        renderer->setAimConstraints(aimMinPull, aimMinAngle);
        // Apply blocks from the last logged round state
        for (int y = 0; y < gridDimR.y; ++y) {
            for (int x = 0; x < gridDimR.x; ++x) {
                size_t idx = (size_t)y * (size_t)gridDimR.x + (size_t)x;
                if (idx < blocksParsed.size()) {
                    game->setBlock(x, y, blocksParsed[idx]);
                }
            }
        }
        // Set ball start to the logged fired position and score to k+1
        game->setBallStartPos(firedPos);
        game->setScore(lastRoundIdx + 1);
        aimAnchor = game->getBallStartPos();

        // Prepare one-time auto replay on entering InGame, without logging
        autoReplayPending = true;
        autoReplayDir = firedDir;
        // Set roundIndex to next index for future real logging
        roundIndex = lastRoundIdx + 1;
        // Mark game as started so Continue is enabled
        gameStarted = true;
        return true;
    };
    // Attempt restore now (does nothing if file/log absent or malformed)
    (void)tryRestoreFromLog();

    // Helper to start a new game instance
    auto startNewGame = [&]() {
        // If an existing game log is present, finalize it with endedAt/finalScore and archive before overwriting
        {
            std::ifstream chk(GAME_LOG_PATH, std::ios::in | std::ios::binary);
            if (chk.good()) {
                chk.close();
                // Load current JSON, add endedAt and finalScore to root, rewrite
                std::ifstream ifs(GAME_LOG_PATH, std::ios::in | std::ios::binary);
                if (ifs) {
                    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
                    ifs.close();
                    auto finishedAt = makeISO8601UTC(std::time(nullptr));
                    int finalScorePrev = game ? game->getScore() : 0;
                    size_t pos = content.find_last_of('}');
                    if (pos != std::string::npos) {
                        std::ostringstream meta;
                        meta << ",\"endedAt\":\"" << finishedAt << "\",\"finalScore\":" << finalScorePrev;
                        content.insert(pos, meta.str());
                        std::ofstream ofs(GAME_LOG_PATH, std::ios::trunc | std::ios::binary);
                        if (ofs) {
                            ofs.write(content.data(), (std::streamsize)content.size());
                        }
                    }
                }
                // Archive the finalized log
                std::time_t now = std::time(nullptr);
                long long epoch = static_cast<long long>(now);
                char dstPath[256];
                std::snprintf(dstPath, sizeof(dstPath), "data/log/%lld.json", epoch);
                std::rename(GAME_LOG_PATH, dstPath); // ignore failures silently
            }
        }
        game = std::make_unique<Game>(gridDim, BLOCK_WIDTH, BALL_RADIUS, BALL_START);
        renderer = std::make_unique<Renderer>(*game);
        renderer->setAimConstraints(aimMinPull, aimMinAngle);
        ballDir = Vec2D<double>(0, 1);
    // Reset aim state to prevent accidental launch from previous clicks
    isAiming = false;
    aimAnchor = game->getBallStartPos();
        gameStarted = true;
        // Starting a new game should reset fast-forward/sprint states
        sprintActive = false;
        fastForwardActive = false;
        fastForwardTimer = 0.0;
        sprintAvailable = false;
        // Reset round index and write header log
        roundIndex = 0;
        writeGameLogHeader(*game);
        // Starting a fresh game cancels any pending restore auto replay
        autoReplayPending = false;
        autoReplayArmed = false;
    };

    // Game Loop
    while (!WindowShouldClose())
    {
        // recompute transforms to handle resized window and margins
        Vec2D<int> currentWinDim(GetScreenWidth(), GetScreenHeight());
    // Compute pxPerUnit from total units including margins so margins scale with window
    double viewW = static_cast<double>(gridDim.x);
    double viewH = static_cast<double>(gridDim.y);
    double totalUnitsX = viewW + marginLeftU + marginRightU;
    double totalUnitsY = viewH + marginTopU + marginBottomU;
    if (totalUnitsX <= 0.0) totalUnitsX = viewW;
    if (totalUnitsY <= 0.0) totalUnitsY = viewH;
    double pxPerUnit = std::min(static_cast<double>(currentWinDim.x) / totalUnitsX,
                    static_cast<double>(currentWinDim.y) / totalUnitsY);
    if (pxPerUnit <= 0.0) pxPerUnit = 1.0;

    // Convert unit-margins to pixels
    double marginLeft = marginLeftU * pxPerUnit;
    double marginRight = marginRightU * pxPerUnit;
    double marginTop = marginTopU * pxPerUnit;
    double marginBottom = marginBottomU * pxPerUnit;

    // Build transforms using pixel margins
    auto viewToWin = viewToWindow(currentWinDim, gridDim, marginLeft, marginRight, marginTop, marginBottom);
    auto winToView = windowToView(currentWinDim, gridDim, marginLeft, marginRight, marginTop, marginBottom);

    // If the app is minimized, return to the main menu to effectively pause the game
    if (IsWindowMinimized()) {
        if (screen == Screen::InGame) {
            // Do not clear the game; keep gameStarted=true so Continue is available when restored
            screen = Screen::MainMenu;
            // Reset transient interaction states
            isAiming = false;
            sprintActive = false; // stop sprint, but keep fast-forward preference
        }
        // Proceed to next frame (we still draw the current screen if not in-game)
    }

    // Compute grid rectangle in window
    double availW = static_cast<double>(currentWinDim.x) - marginLeft - marginRight;
    double availH = static_cast<double>(currentWinDim.y) - marginTop - marginBottom;
    if (availW <= 0.0) availW = 1.0;
    if (availH <= 0.0) availH = 1.0;
    double offsetX = marginLeft + (availW - viewW * pxPerUnit) * 0.5;
    double offsetY = marginTop + (availH - viewH * pxPerUnit) * 0.5;
    int gridX = static_cast<int>(std::round(offsetX));
    int gridY = static_cast<int>(std::round(offsetY));
    int gridW = static_cast<int>(std::round(viewW * pxPerUnit));
    int gridH = static_cast<int>(std::round(viewH * pxPerUnit));

        // Mouse aiming (slingshot): press anywhere to set anchor, drag back to point ball forward
        Vector2 mouseWin = GetMousePosition();
        Vec2D<int> mouseWinI(static_cast<int>(mouseWin.x), static_cast<int>(mouseWin.y));
        Vec2D<double> mouseView = winToView(mouseWinI);
        if (screen == Screen::InGame && game) {
            // On first Continue press after a restore, auto-launch the last logged volley (no logging, one-time)
            if (autoReplayPending && autoReplayArmed && !game->isVolleyInProgress()) {
                game->launchBall(autoReplayDir);
                autoReplayPending = false; // ensure it only happens once
                autoReplayArmed = false;
            }
            if (!game->isVolleyInProgress() && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                aimAnchor = mouseView;
                isAiming = true;
            }
            if (isAiming && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                Vec2D<double> pull = mouseView - aimAnchor;
                if (pull.length() > 1e-6) {
                    Vec2D<double> newDir = aimAnchor - mouseView; // opposite of pull
                    newDir.normalize();
                    ballDir = newDir;
                }
            }
            if (isAiming && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                Vec2D<double> pull = mouseView - aimAnchor;
                double pullLen = pull.length();
                if (pullLen >= aimMinPull) {
                    Vec2D<double> newDir = aimAnchor - mouseView; // opposite of pull
                    newDir.normalize();
                    ballDir = newDir;
                    double angleFromHorizontal = std::atan2(std::abs(newDir.y), std::abs(newDir.x));
                    const double minY = std::sin(aimMinAngle);
                    if (newDir.y >= minY && angleFromHorizontal >= aimMinAngle) {
                        // Launch volley and log round immediately
                        game->launchBall(ballDir);
                        appendRoundLog(*game, roundIndex, game->getBallStartPos(), ballDir);
                        ++roundIndex;
                    }
                }
                isAiming = false;
            }
        }

        // Update game simulation (support sprint/fast-forward)
        double dt = static_cast<double>(GetFrameTime());
        if (screen == Screen::InGame && game) {
            if (sprintActive && game->isVolleyInProgress()) {
                const double dtFast = SPRINT_DT_STEP; // ~400 Hz base step
                const int maxIterations = SPRINT_MAX_ITERS; // safety cap
                int it = 0;
                while (game->isVolleyInProgress() && it < maxIterations) {
                    game->update(dtFast * speedMultiplier);
                    ++it;
                }
            } else {
                double ffFactor = 1.0;
                if (fastForwardActive) {
                    int s = game->getScore();
                    // Linear-in-score scaling with sensible clamps
                    double proposed = 1.0 + ffPerScore * static_cast<double>(std::max(0, s - 1));
                    if (proposed < minFastForwardFactor) proposed = minFastForwardFactor;
                    if (proposed > maxFastForwardFactor) proposed = maxFastForwardFactor;
                    ffFactor = proposed;
                }
                double scale = speedMultiplier * ffFactor;
                game->update(dt * scale);
                // If the update triggered the row shift, stop fast-forward now so it ends before the animation frames
                if (fastForwardActive && game->isRowShiftAnimating()) {
                    fastForwardActive = false;
                    fastForwardTimer = 0.0;
                    sprintAvailable = false;
                }
                if (fastForwardActive) {
                    fastForwardTimer += dt;
                    if (fastForwardTimer >= SPRINT_UNLOCK_SECONDS) {
                        sprintAvailable = true;
                    }
                }
            }
            // Transition to Game Over when detected
            if (game->isGameOver()) {
                // Reset interactive states
                sprintActive = false;
                fastForwardActive = false;
                fastForwardTimer = 0.0;
                sprintAvailable = false;
                isAiming = false;
                // No game to continue anymore
                gameStarted = false;
                screen = Screen::GameOver;
                // Add finished timestamp and final score to log, then archive it
                {
                    // Load current JSON
                    std::ifstream ifs(GAME_LOG_PATH, std::ios::in | std::ios::binary);
                    std::string content;
                    if (ifs) {
                        content.assign((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
                        ifs.close();
                        // Compute finished metadata
                        auto finishedAt = makeISO8601UTC(std::time(nullptr));
                        int finalScore = game->getScore();
                        // Insert before the last closing brace of the root object
                        size_t pos = content.find_last_of('}');
                        if (pos != std::string::npos) {
                            std::ostringstream meta;
                            meta << ",\"endedAt\":\"" << finishedAt << "\",\"finalScore\":" << finalScore;
                            content.insert(pos, meta.str());
                            std::ofstream ofs(GAME_LOG_PATH, std::ios::trunc | std::ios::binary);
                            if (ofs) {
                                ofs.write(content.data(), (std::streamsize)content.size());
                            }
                        }
                    }
                    // Archive the game log file with a unique epoch timestamp
                    std::time_t now = std::time(nullptr);
                    long long epoch = static_cast<long long>(now);
                    char dstPath[256];
                    std::snprintf(dstPath, sizeof(dstPath), "data/log/%lld.json", epoch);
                    std::rename(GAME_LOG_PATH, dstPath); // ignore failures silently
                }
            }
        }

        // Initialize Drawing
        BeginDrawing();
        if (screen == Screen::InGame) {
            // In game: differentiate margins (BACKGROUND_COLOR_2) and grid (BACKGROUND_COLOR_1)
            ClearBackground(BACKGROUND_COLOR_2);
            DrawRectangle(gridX, gridY, gridW, gridH, BACKGROUND_COLOR_1);
        } else {
            // In menus: make entire background the grid color (no margin differentiation)
            ClearBackground(BACKGROUND_COLOR_1);
            // No need to draw the grid rect separately; whole window is filled
        }

        // In-game drawing
        if (screen == Screen::InGame && game && renderer) {
            renderer->setTransforms(viewToWin, winToView, pxPerUnit, marginLeft, marginRight, marginTop, marginBottom);
            renderer->updateAimState(isAiming, aimAnchor, mouseView, ballDir);
            renderer->render();
        }

        // Game Over screen
        if (screen == Screen::GameOver && game) {
            // Background consistent with menus
            ClearBackground(BACKGROUND_COLOR_1);

            // Title: GAME OVER
            const char* title = "GAME OVER";
            int titleSize = std::max(28, std::min((int)std::lround(pxPerUnit * 0.9), 120));
            float titleSpacing = std::max(1.0f, (float)titleSize * 0.06f);
            Vector2 ts = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing);
            int titleX = (GetScreenWidth() - (int)ts.x) / 2;
            int titleY = gridY + 20 + (int)std::lround(pxPerUnit);
            DrawTextEx(GetFontDefault(), title, { (float)(titleX + 2), (float)(titleY + 2) }, (float)titleSize, titleSpacing, BLACK);
            DrawTextEx(GetFontDefault(), title, { (float)titleX, (float)titleY }, (float)titleSize, titleSpacing, WHITE);

            // Score line
            const char* scoreLbl = TextFormat("Score: %d", game->getScore());
            int scoreSize = std::max(20, (int)std::lround(titleSize * 0.6));
            float scoreSpacing = std::max(1.0f, (float)scoreSize * 0.06f);
            Vector2 ss = MeasureTextEx(GetFontDefault(), scoreLbl, (float)scoreSize, scoreSpacing);
            int scoreX = (GetScreenWidth() - (int)ss.x) / 2;
            int scoreY = titleY + (int)std::lround(ts.y) + std::max(10, (int)std::lround(pxPerUnit * 0.5));
            DrawTextEx(GetFontDefault(), scoreLbl, { (float)(scoreX + 1), (float)(scoreY + 1) }, (float)scoreSize, scoreSpacing, BLACK);
            DrawTextEx(GetFontDefault(), scoreLbl, { (float)scoreX, (float)scoreY }, (float)scoreSize, scoreSpacing, WHITE);

            // Back button styled like the rounded gray menu buttons
            int btnW = std::min(std::max(240, (int)std::lround(pxPerUnit * 3.5)), GetScreenWidth() - 80);
            int btnH = std::max(36, (int)std::lround(pxPerUnit * 0.8));
            int btnX = (GetScreenWidth() - btnW) / 2;
            int btnY = scoreY + (int)std::lround(ss.y) + std::max(20, (int)std::lround(pxPerUnit));
            Rectangle r{ (float)btnX, (float)btnY, (float)btnW, (float)btnH };
            float btnRoundness = 0.5f;
            Vector2 mp = GetMousePosition();
            bool hover = CheckCollisionPointRec(mp, r);
            Color bg = hover ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 };
            DrawRectangleRounded(r, btnRoundness, 10, bg);
            const char* label = "Back";
            int fs = std::max(18, (int)std::lround(btnH * 0.5));
            float letterSpacing = std::max(1.0f, (float)fs * 0.06f);
            Vector2 lsz = MeasureTextEx(GetFontDefault(), label, (float)fs, letterSpacing);
            int tx = (int)r.x + ((int)r.width - (int)lsz.x) / 2;
            int ty = (int)r.y + ((int)r.height - (int)lsz.y) / 2;
            DrawTextEx(GetFontDefault(), label, { (float)tx, (float)ty }, (float)fs, letterSpacing, WHITE);

            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hover) {
                pressedGameOverBack = true;
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (hover && pressedGameOverBack) {
                // Return to main menu: clear current game so there is nothing to continue
                game.reset();
                renderer.reset();
                gameStarted = false;
                // Clear any pending confirmation state
                confirmNewGame = false;
                confirmConsumeClick = false;
                screen = Screen::MainMenu;
                }
                pressedGameOverBack = false;
            }
        }

        // Speed buttons (top-right cell)
        if (screen == Screen::InGame && game && game->isVolleyInProgress() && !sprintActive) {
            Vec2D<int> cellCenterWin = viewToWin(Vec2D<double>(static_cast<double>(gridDim.x) - 0.5, static_cast<double>(gridDim.y) - 0.5));
            int cellPx = static_cast<int>(std::round(game->getBlockWidth() * pxPerUnit));
            const int btnSize = std::max(24, static_cast<int>(std::round(cellPx * 0.7)));
            const int bx = cellCenterWin.x - btnSize / 2;
            const int by = cellCenterWin.y - btnSize / 2;
            if (!fastForwardActive) {
                if (fastTex.id != 0) {
                    const float iconSize = btnSize * 1.0f;
                    Rectangle src{ 0, 0, (float)fastTex.width, (float)fastTex.height };
                    Rectangle dst{ (float)bx + (btnSize - iconSize) * 0.5f, (float)by + (btnSize - iconSize) * 0.5f, iconSize, iconSize };
                    DrawTexturePro(fastTex, src, dst, { 0, 0 }, 0.0f, WHITE);
                }
            } else if (sprintAvailable) {
                if (sprintTex.id != 0) {
                    const float iconSize = btnSize * 1.0f;
                    Rectangle src{ 0, 0, (float)sprintTex.width, (float)sprintTex.height };
                    Rectangle dst{ (float)bx + (btnSize - iconSize) * 0.5f, (float)by + (btnSize - iconSize) * 0.5f, iconSize, iconSize };
                    DrawTexturePro(sprintTex, src, dst, { 0, 0 }, 0.0f, WHITE);
                }
            }
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                Vector2 m = GetMousePosition();
                if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize) {
                    pressedSpeedButton = true;
                }
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                Vector2 m = GetMousePosition();
                if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize && pressedSpeedButton) {
                    if (!fastForwardActive) {
                        fastForwardActive = true;
                        fastForwardTimer = 0.0;
                        sprintAvailable = false;
                    } else if (sprintAvailable) {
                        sprintActive = true;
                        fastForwardActive = false;
                    }
                }
                pressedSpeedButton = false;
            }
        }

        // Reset flags at volley end
        if (screen == Screen::InGame && game && !game->isVolleyInProgress()) {
            sprintActive = false;
            fastForwardActive = false;
            fastForwardTimer = 0.0;
            sprintAvailable = false;
        }

        // In-game Back button (icon) – left side of window, level with score text
        if (screen == Screen::InGame) {
            // Size similar to speed buttons
            int cellPx = static_cast<int>(std::round(game->getBlockWidth() * pxPerUnit));
            const int btnSize = std::max(24, static_cast<int>(std::round(cellPx * 0.9)));
            const int paddingX = 12; // from left edge of window
            // Vertical center aligned with score (midway between window top and grid top)
            int gridTopY = viewToWin(Vec2D<double>(0.0, static_cast<double>(gridDim.y))).y;
            int cy = static_cast<int>(std::round(gridTopY * 0.5));
            int bx = paddingX;
            int by = cy - btnSize / 2;
            if (backTex.id != 0) {
                Rectangle src{ 0, 0, (float)backTex.width, (float)backTex.height };
                Rectangle dst{ (float)bx, (float)by, (float)btnSize, (float)btnSize };
                DrawTexturePro(backTex, src, dst, { 0, 0 }, 0.0f, WHITE);
            }
            // Click handling
            if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                Vector2 m = GetMousePosition();
                if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize) {
                    pressedBackInGame = true;
                }
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                Vector2 m = GetMousePosition();
                if (m.x >= bx && m.x <= bx + btnSize && m.y >= by && m.y <= by + btnSize && pressedBackInGame) {
                    // Preserve fast-forward state when returning to main menu
                    sprintActive = false;
                    isAiming = false;
                    screen = Screen::MainMenu;
                }
                pressedBackInGame = false;
            }
        }

        // Main menu and placeholder screens
        if (screen == Screen::MainMenu) {
            const char* title = "NOT ENOUGH BALLS";
            // Scale title by grid scale; make it slightly larger overall with a slightly higher cap
            int titleSize = std::max(28, std::min((int)std::lround(pxPerUnit * 0.9), 140));
            float titleSpacing = std::max(1.0f, (float)titleSize * 0.06f);
            Vector2 ts = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing);
            int titleX = (GetScreenWidth() - (int)ts.x) / 2;
            int titleY = gridY + 20 + (int)std::lround(pxPerUnit);
            DrawTextEx(GetFontDefault(), title, { (float)(titleX + 2), (float)(titleY + 2) }, (float)titleSize, titleSpacing, BLACK);
            DrawTextEx(GetFontDefault(), title, { (float)titleX, (float)titleY }, (float)titleSize, titleSpacing, WHITE);

            // Draw image title centered directly above the text title
            if (titleTex.id != 0) {
                // Slightly larger title image above the text title
                int targetH = std::max(16, (int)std::lround(titleSize * 2.3));
                float scale = (float)targetH / (float)titleTex.height;
                int dstW = (int)std::lround(titleTex.width * scale);
                int dstH = (int)std::lround(titleTex.height * scale);
                int gap = std::max(6, std::min((int)std::lround(pxPerUnit * 0.25), 16));
                int dstX = (GetScreenWidth() - dstW) / 2;
                int dstY = titleY - gap - dstH + (int)std::lround(pxPerUnit * 0.25);
                Rectangle src{ 0, 0, (float)titleTex.width, (float)titleTex.height };
                Rectangle dst{ (float)dstX, (float)dstY, (float)dstW, (float)dstH };
                DrawTexturePro(titleTex, src, dst, { 0, 0 }, 0.0f, WHITE);
            }

            // Center buttons in the window with dynamic sizing
            float btnRoundness = 0.5f;
            int cellPx = (int)std::lround(pxPerUnit * 0.87);
            // Slightly taller buttons with a higher cap
            int btnH = std::max(36, std::min((int)std::lround(cellPx * 0.95), 112));
            int spacing = std::max(12, std::min((int)std::lround(cellPx * 0.4), 48));
            // Slightly wider buttons
            int btnW = std::min(std::max(240, (int)std::lround(pxPerUnit * 4.0)), GetScreenWidth() - 80);
            int totalH = 4 * btnH + 3 * spacing;
            int startY = (GetScreenHeight() - totalH) / 2;
            // Move buttons down by one view unit
            startY += (int)std::lround(pxPerUnit);
            int cx = (GetScreenWidth() - btnW) / 2;
            for (int i = 0; i < 4; ++i) {
                const char* label = (i == 0) ? "Continue" : (i == 1) ? "New Game" : (i == 2) ? "Customization" : "Settings";
                bool enabled = (i == 0) ? gameStarted : true;
                int y = startY + i * (btnH + spacing);
                Rectangle r{ (float)cx, (float)y, (float)btnW, (float)btnH };
                Vector2 mp = GetMousePosition();
                bool hover = enabled && CheckCollisionPointRec(mp, r);
                Color bg = enabled ? (hover ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 }) : Color{ 48, 48, 48, 255 };
                Color fg = enabled ? WHITE : Color{ 160, 160, 160, 255 };
                DrawRectangleRounded(r, btnRoundness, 10, bg);
                // Slightly larger button label font
                int fs = std::max(18, (int)std::lround(btnH * 0.56));
                float letterSpacing = std::max(1.0f, (float)fs * 0.06f);
                Vector2 lsz = MeasureTextEx(GetFontDefault(), label, (float)fs, letterSpacing);
                int tx = (int)r.x + ((int)r.width - (int)lsz.x) / 2;
                int ty = (int)r.y + ((int)r.height - (int)lsz.y) / 2;
                DrawTextEx(GetFontDefault(), label, { (float)tx, (float)ty }, (float)fs, letterSpacing, fg);
                // Press latch per button
                if (!confirmNewGame && enabled && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && pressedMainMenuIndex == -1) {
                    Vector2 m = GetMousePosition();
                    if (CheckCollisionPointRec(m, r)) pressedMainMenuIndex = i;
                }
                if (!confirmNewGame && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                    Vector2 m = GetMousePosition();
                    if (pressedMainMenuIndex == i && CheckCollisionPointRec(m, r) && enabled) {
                        if (i == 1) { // New Game: confirm only if a run exists
                            if (gameStarted) {
                                confirmNewGame = true;
                                confirmConsumeClick = true; // prevent immediate click-through
                            } else {
                                startNewGame();
                                screen = Screen::InGame;
                            }
                        } else if (i == 0 && gameStarted) { // Continue
                            // If a restore is pending, arm the auto replay for this transition
                            if (autoReplayPending) {
                                autoReplayArmed = true;
                            }
                            screen = Screen::InGame;
                        } else if (i == 2) {
                            screen = Screen::Customization;
                        } else if (i == 3) {
                            screen = Screen::Settings;
                        }
                    }
                    if (pressedMainMenuIndex == i) pressedMainMenuIndex = -1;
                }
            }

            // Confirmation modal to start a new game (clears current one)
            if (confirmNewGame) {
                // Backdrop overlay
                DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Color{ 0, 0, 0, 140 });

                // Dialog metrics
                int pad = std::max(12, (int)std::lround(pxPerUnit * 0.35));
                int dlgW = std::min(std::max(360, (int)std::lround(pxPerUnit * 5.5)), GetScreenWidth() - 80);
                int fsMsg = std::max(18, (int)std::lround(pxPerUnit * 0.3));
                const char* line1 = "Start a new game?";
                const char* line2 = "This will clear the current run.";
                Vector2 l1sz_m = MeasureTextEx(GetFontDefault(), line1, (float)fsMsg, 1.0f);
                Vector2 l2sz_m = MeasureTextEx(GetFontDefault(), line2, (float)fsMsg, 1.0f);
                int lineGap = std::max(4, (int)std::lround(fsMsg * 0.25));
                int textBlockH = (int)std::lround(l1sz_m.y) + lineGap + (int)std::lround(l2sz_m.y);
                int btnH2 = std::max(36, (int)std::lround(pxPerUnit * 0.6));
                int btnW2 = (dlgW - pad * 3) / 2;
                int dlgH = pad + textBlockH + pad + btnH2 + pad;
                int dlgX = (GetScreenWidth() - dlgW) / 2;
                int dlgY = (GetScreenHeight() - dlgH) / 2;

                // Dialog panel
                DrawRectangleRounded(Rectangle{ (float)dlgX, (float)dlgY, (float)dlgW, (float)dlgH }, 0.2f, 10, Color{ 46, 46, 46, 255 });

                // Message (two lines, each centered)
                int msgY = dlgY + pad;
                int l1x = dlgX + (dlgW - (int)l1sz_m.x) / 2;
                int l2x = dlgX + (dlgW - (int)l2sz_m.x) / 2;
                DrawTextEx(GetFontDefault(), line1, { (float)(l1x + 1), (float)(msgY + 1) }, (float)fsMsg, (float)std::max(1.0f, (float)fsMsg * 0.06f), BLACK);
                DrawTextEx(GetFontDefault(), line1, { (float)l1x, (float)msgY }, (float)fsMsg, (float)std::max(1.0f, (float)fsMsg * 0.06f), WHITE);
                int line2Y = msgY + (int)std::lround(l1sz_m.y) + lineGap;
                DrawTextEx(GetFontDefault(), line2, { (float)(l2x + 1), (float)(line2Y + 1) }, (float)fsMsg, (float)std::max(1.0f, (float)fsMsg * 0.06f), BLACK);
                DrawTextEx(GetFontDefault(), line2, { (float)l2x, (float)line2Y }, (float)fsMsg, (float)std::max(1.0f, (float)fsMsg * 0.06f), WHITE);

                // Buttons
                float btnRoundness = 0.5f;
                int btnY = dlgY + dlgH - pad - btnH2;
                Rectangle rCancel{ (float)(dlgX + pad), (float)btnY, (float)btnW2, (float)btnH2 };
                Rectangle rStart { (float)(dlgX + pad * 2 + btnW2), (float)btnY, (float)btnW2, (float)btnH2 };

                auto drawBtn = [&](Rectangle r, const char* text) {
                    Vector2 mp = GetMousePosition();
                    bool hov = CheckCollisionPointRec(mp, r);
                    Color bg = hov ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 };
                    DrawRectangleRounded(r, btnRoundness, 10, bg);
                    int fsb = std::max(18, (int)std::lround((r.height) * 0.5));
                    Vector2 tsz = MeasureTextEx(GetFontDefault(), text, (float)fsb, 1.0f);
                    int tx = (int)r.x + ((int)r.width - (int)tsz.x) / 2;
                    int ty = (int)r.y + ((int)r.height - (int)tsz.y) / 2;
                    DrawTextEx(GetFontDefault(), text, { (float)tx, (float)ty }, (float)fsb, (float)std::max(1.0f, (float)fsb * 0.06f), WHITE);
                };

                drawBtn(rCancel, "Cancel");
                drawBtn(rStart,  "Start New");

                // Mouse interactions: latch press and require release on the same button
                if (confirmConsumeClick) {
                    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                        confirmConsumeClick = false;
                    }
                } else {
                    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                        Vector2 m = GetMousePosition();
                        if (CheckCollisionPointRec(m, rStart)) pressedModalButton = 2;
                        else if (CheckCollisionPointRec(m, rCancel)) pressedModalButton = 1;
                        else pressedModalButton = 0;
                    }
                    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                        Vector2 m = GetMousePosition();
                        if (pressedModalButton == 2 && CheckCollisionPointRec(m, rStart)) {
                            startNewGame();
                            confirmNewGame = false;
                            screen = Screen::InGame;
                        } else if (pressedModalButton == 1 && CheckCollisionPointRec(m, rCancel)) {
                            confirmNewGame = false;
                        }
                        pressedModalButton = 0;
                    }
                }

                // Keyboard shortcuts
                if (IsKeyPressed(KEY_ENTER)) {
                    startNewGame();
                    confirmNewGame = false;
                    screen = Screen::InGame;
                } else if (IsKeyPressed(KEY_ESCAPE)) {
                    confirmNewGame = false;
                }
            }
        } else if (screen == Screen::Customization || screen == Screen::Settings) {
            // Title: centered with proper letter spacing using DrawTextEx
            const char* title = (screen == Screen::Customization) ? "Customization" : "Settings";
            int titleSize = std::max(24, std::min((int)std::lround(pxPerUnit * 0.7), 96));
            float titleSpacing2 = std::max(1.0f, (float)titleSize * 0.06f);
            Vector2 ts2 = MeasureTextEx(GetFontDefault(), title, (float)titleSize, titleSpacing2);
            int titleX = (GetScreenWidth() - (int)ts2.x) / 2;
            int titleY = gridY + 40;
            DrawTextEx(GetFontDefault(), title, { (float)(titleX + 2), (float)(titleY + 2) }, (float)titleSize, titleSpacing2, BLACK);
            DrawTextEx(GetFontDefault(), title, { (float)titleX, (float)titleY }, (float)titleSize, titleSpacing2, WHITE);

            // Back button: match Game Over rounded gray style
            int cellPx = (int)std::lround(pxPerUnit * 0.87);
            int btnH2 = std::max(36, std::min((int)std::lround(cellPx * 0.8), 96));
            int btnW2 = std::min(std::max(200, (int)std::lround(pxPerUnit * 3.2)), GetScreenWidth() - 80);
            int bx = (GetScreenWidth() - btnW2) / 2;
            int by = titleY + (int)std::lround(ts2.y) + 40;
            Rectangle r2{ (float)bx, (float)by, (float)btnW2, (float)btnH2 };
            Vector2 mp2 = GetMousePosition();
            bool hover2 = CheckCollisionPointRec(mp2, r2);
            Color bg2 = hover2 ? Color{ 80, 80, 80, 255 } : Color{ 64, 64, 64, 255 };
            float btnRoundness2 = 0.5f;
            DrawRectangleRounded(r2, btnRoundness2, 10, bg2);
            const char* label2 = "Back";
            int fs2 = std::max(18, (int)std::lround(btnH2 * 0.5));
            float letterSpacing2 = std::max(1.0f, (float)fs2 * 0.06f);
            Vector2 lsz2 = MeasureTextEx(GetFontDefault(), label2, (float)fs2, letterSpacing2);
            int tx2 = (int)r2.x + ((int)r2.width - (int)lsz2.x) / 2;
            int ty2 = (int)r2.y + ((int)r2.height - (int)lsz2.y) / 2;
            DrawTextEx(GetFontDefault(), label2, { (float)tx2, (float)ty2 }, (float)fs2, letterSpacing2, WHITE);
            if (hover2 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                pressedBackSimple = true;
            }
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (hover2 && pressedBackSimple) {
                    screen = Screen::MainMenu;
                }
                pressedBackSimple = false;
            }
        }

        EndDrawing();
    }

    if (sprintTex.id != 0) UnloadTexture(sprintTex);
    if (fastTex.id != 0) UnloadTexture(fastTex);
    if (backTex.id != 0) UnloadTexture(backTex);
    if (titleTex.id != 0) UnloadTexture(titleTex);
    CloseWindow();
    return 0;
}



