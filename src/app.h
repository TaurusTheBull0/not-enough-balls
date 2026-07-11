#pragma once
// Core app state for Not Enough Balls: configuration, per-frame layout, sampled input, and the
// mutable session state shared across the (immediate-mode) game loop.
//
// This header is deliberately raylib-free: Game/Renderer are forward-declared and App has an
// out-of-line destructor (defined in app.cpp where those types are complete). That lets the
// game_log and gameplay translation units include app.h and still compile without raylib.

#include <memory>
#include <functional>
#include <vector>
#include <string>
#include "Vec2D.h"   // may define a `PI` macro; neutralized just below
#include "game_log.h" // HistoryEntry + persistence API (raylib-free, like this header)

// raylib also defines a `PI` macro; drop any macro PI so our value below is a real constant.
#ifdef PI
#undef PI
#endif
inline constexpr double PI = 3.14159265358979323846;

class Game;
class Renderer;

enum class Screen { MainMenu, InGame, Customization, Settings, GameOver, History, Replay };

// Immutable-per-run configuration (was the block of constants at the top of main()).
struct Config {
    Vec2D<int>    windowDim{800, 1650};
    double        marginLeftU = 0.0, marginRightU = 0.0, marginTopU = 2.0, marginBottomU = 2.0;
    Vec2D<int>    gridDim{7, 9};
    double        blockWidth = 0.9;        // view units
    double        ballRadius = 0.15;       // view units
    Vec2D<double> ballStart{3.5, 0.15};    // launch origin (centre-bottom)
    double        sprintDtStep = 0.0025;   // ~400 Hz base step while sprinting
    int           sprintMaxIters = 200000; // safety cap on the sprint busy-loop
    double        sprintUnlockSeconds = 3.0;
    double        speedMultiplier = 10.0;
    double        aimMinPull = 0.8;
    double        aimMinAngle = 0.045;
    double        ffPerScore = 0.02;
    double        minFastForwardFactor = 5.0;
    double        maxFastForwardFactor = 300.0;
    std::string   gameLogPath = "data/game.json";
    std::string   historyPath = "data/history.jsonl";      // append-only NDJSON store of finished games
    std::string   gameCounterPath = "data/game_counter.txt"; // persistent monotonic game-id counter
    std::string   favoritesPath = "data/favorites.txt";    // game ids pinned to the top of History

    // Re-root the four save paths above under `dir` (call once at startup, before any file I/O).
    // Desktop passes "data" (paths unchanged); Android passes the app-private internal-storage dir
    // (the only writable location). See main()'s PLATFORM_ANDROID branch and Config::setDataDir.
    void setDataDir(const std::string& dir);

    // ── Debug scenario launcher (a permanent bug-investigation tool) ────────────────────────────
    // When `enabled`, starting a New Game loads a specific logged round from the history store
    // (data/history.jsonl) instead of a fresh random board, and — if `autoFire` — immediately
    // replays that round's recorded shot. Built to reproduce collision/path bugs from a saved game
    // (e.g. a ball phasing through a block). A debug-scenario run is ephemeral: it writes nothing to
    // any save file (not the live log, the history store, or the id counter). Set `enabled = false`
    // for normal play — that is the normal state. See applyDebugScenario().
    struct DebugScenario {
        bool enabled     = false;   // master toggle; false = normal New Game (the normal-play state)
        long gameId      = 0;      // history.jsonl game id ("#N") to load
        int  round       = 0;     // log roundIndex to fire; an unfired "setup" round falls back to the last real shot
        bool autoFire    = true;   // replay the recorded shot on entry (false = load the board and aim manually)
        bool fastForward = false;  // also engage fast-forward when firing (to match a fast-forward-only bug)
    };
    DebugScenario debugScenario;
};

// Per-frame derived layout (was main()'s transform-recompute block). raylib-free: the caller
// samples GetScreenWidth/Height() once and passes the dims in.
struct Layout {
    Vec2D<int> winDim;
    double pxPerUnit = 1.0;
    double marginLeft = 0.0, marginRight = 0.0, marginTop = 0.0, marginBottom = 0.0;
    std::function<Vec2D<int>(const Vec2D<double>&)> viewToWin;
    std::function<Vec2D<double>(const Vec2D<int>&)> winToView;
    int gridX = 0, gridY = 0, gridW = 0, gridH = 0;
};
Layout computeLayout(const Config& cfg, Vec2D<int> winDim);

// Input sampled ONCE per frame in main(), then passed to gameplay/ui so those units never call
// raylib directly. raylib input is frame-stable, so this is equivalent to inline polling.
struct FrameInput {
    Vec2D<int>    mouseWin;
    Vec2D<double> mouseView;
    bool mouseLeftPressed = false;
    bool mouseLeftDown = false;
    bool mouseLeftReleased = false;
    bool keyEnterPressed = false;
    bool keyEscapePressed = false;
    double dt = 0.0;
    bool windowMinimized = false;
};

// All mutable session/UI state (was the scattered locals in main()).
struct App {
    std::unique_ptr<Game>     game;
    std::unique_ptr<Renderer> renderer;

    Screen screen = Screen::MainMenu;
    bool   gameStarted = false;      // controls Continue availability

    // Aim
    Vec2D<double> ballDir{0, 1};
    bool          isAiming = false;
    Vec2D<double> aimAnchor{0, 0};

    // Speed control
    bool   sprintActive = false;
    bool   fastForwardActive = false;
    double fastForwardTimer = 0.0;
    bool   sprintAvailable = false;

    // Modal + press-release latches (press-then-release must occur on the same control)
    bool confirmNewGame = false;
    bool confirmConsumeClick = false;
    bool pressedGameOverBack = false;
    bool pressedSpeedButton = false;
    bool pressedBackInGame = false;
    int  pressedMainMenuIndex = -1;  // -1 when none
    int  pressedModalButton = 0;     // 0 none, 1 Cancel, 2 Start New
    bool pressedBackSimple = false;

    // One-shot auto-replay after a restore
    bool          autoReplayPending = false;
    bool          autoReplayArmed = false;
    Vec2D<double> autoReplayDir{0.0, 1.0};

    // Logging
    int roundIndex = 0;
    // Tracks the row-shift animation across frames so the loop can detect when a round just
    // resolved (animation committed) and log the new resolved state.
    bool wasRowShiftAnimating = false;

    // History screen (session-scoped: these reset only on app launch, since App is constructed once
    // per process — which is exactly the "remember the sort while the app stays open" semantics).
    std::vector<HistoryEntry> historyEntries;      // cached projection of historyPath
    int   historyBest            = 0;              // max finalScore across the store
    bool  historyNeedsReload     = true;           // reload + resort + reset-scroll on next draw
    int   historySortColumn      = 0;              // 0 = Ended At, 1 = Score   (REMEMBERED)
    bool  historySortDescending  = true;           // newest/highest first      (REMEMBERED)
    float historyScroll          = 0.0f;           // px scrolled from top (reset on entry/sort)
    bool  historyDragging        = false;          // click-drag scroll in the list body
    float historyDragAnchorMouseY = 0.0f;
    float historyDragAnchorScroll = 0.0f;
    int   pressedHistoryHeader   = -1;             // -1 none, 0 = Ended At header, 1 = Score header
    bool  pressedHistoryBack     = false;          // small top-left back-button latch
    // Transient status toast on the History screen (e.g. the export-saved path). Shown until
    // historyToastUntil (raylib GetTime() seconds); an empty message shows nothing. Written in
    // ui.cpp (which has GetTime); app.h stays raylib-free -- it only stores the values.
    std::string historyToastMsg;
    double      historyToastUntil = 0.0;

    // Replay viewer (a separate Game/Renderer so a live in-progress run is never disturbed).
    std::unique_ptr<Game>     replayGame;
    std::unique_ptr<Renderer> replayRenderer;
    ReplayData replayData;                // parsed full record of the game being replayed
    long  replayId          = 0;          // the game's stored id (shown in the UI)
    int   replayRound       = 0;          // current round index [0, rounds-1]
    bool  replayNeedsApply  = true;       // reseed blocks/ball/aim on the next render

    // Open-replay confirm (raised from a History row click)
    bool  confirmOpenReplay         = false;
    bool  confirmOpenConsumeClick   = false;
    long  pendingReplayLineIndex    = -1;
    long  pendingReplayId           = 0;
    int   pendingReplayScore        = 0;          // shown in the open-replay popup
    std::string pendingReplayEndedAt;             // raw ISO-8601, shown in the popup
    // Delete-game confirm (raised from a History row's delete button)
    bool  confirmDeleteGame         = false;
    bool  confirmDeleteConsumeClick = false;
    long  pendingDeleteLineIndex    = -1;
    long  pendingDeleteId           = 0;
    // Exit-replay confirm (raised from the replay back button)
    bool  confirmExitReplay         = false;
    bool  confirmExitConsumeClick   = false;
    int   pressedConfirmButton      = 0;  // shared latch for both modals (0 none, 1 cancel, 2 ok)
    // Replay controls
    bool  pressedReplayBack    = false;
    int   pressedReplayArrow   = -1;      // -1 none, 0 left, 1 right
    bool  replaySliderDragging = false;

    App();
    ~App();   // out-of-line (Game/Renderer complete in app.cpp)
};

// Build a fresh Game/Renderer and reset session state (archives any prior log first).
void startNewGame(App& app, const Config& cfg);

// Attempt to restore a run from cfg.gameLogPath; on success builds Game/Renderer, seeds App,
// and arms a one-shot auto-replay. Returns true if a continuable run was loaded.
bool tryRestoreFromLog(App& app, const Config& cfg);

// Debug bug-investigation tool: if cfg.debugScenario.enabled, replace the just-started game's board
// with a logged round from the history store and (optionally) arm its recorded shot, so a saved
// collision/path bug can be reproduced deterministically on New Game. Called at the end of
// startNewGame. Returns true if a scenario was loaded; a no-op returning false when disabled or the
// requested game/round can't be found, so normal New Game proceeds unchanged.
bool applyDebugScenario(App& app, const Config& cfg);

// Open the replay viewer for the game at physical line `lineIndex` of the history store (`id` is
// the game's stored id, shown to the user). Builds a separate replayGame/replayRenderer and moves
// to Screen::Replay. No-op if the record can't be loaded.
void openReplay(App& app, const Config& cfg, long lineIndex, long id);

// Reseed replayGame to the current replayRound (blocks/ball/score) and point the replay aim ray
// along that round's fired direction. Called when the round changes (replayNeedsApply).
void applyReplayRound(App& app);

// Tear down the replay viewer and return to the History screen.
void exitReplay(App& app);
