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
#include "physics.h"  // Path (the Debug page stores a computed trajectory by value); raylib-free
#include "theme.h"    // Theme / Palette / ThemeEntry: the active color theme lives in App; raylib-free

// raylib also defines a `PI` macro; drop any macro PI so our value below is a real constant.
#ifdef PI
#undef PI
#endif
inline constexpr double PI = 3.14159265358979323846;

class Game;
class Renderer;

enum class Screen { MainMenu, InGame, Customization, Settings, GameOver, History, Replay, Debug, ThemeEditor };

// Immutable-per-run configuration (was the block of constants at the top of main()).
struct Config {
    Vec2D<int>    windowDim{800, 1650};
    double        marginLeftU = 0.0, marginRightU = 0.0, marginTopU = 2.0, marginBottomU = 2.0;
    Vec2D<int>    gridDim{7, 9};
    double        blockWidth = 0.9;        // view units
    double        ballRadius = 0.15;       // view units
    Vec2D<double> ballStart{3.5, 0.15};    // launch origin (center-bottom)
    double        sprintDtStep = 0.0025;   // ~400 Hz base step while sprinting. FIXED, not a
                                           // setting: it is the sim-time quantum of the sprint
                                           // loop and bounds its event-ordering fidelity (finer
                                           // than any capped-FPS frame window; equality at 400 FPS)
    int           sprintMaxIters = 200000; // safety cap on the sprint busy-loop
    double        sprintUnlockSeconds = 3.0;
    double        speedMultiplier = 10.0;
    double        aimMinPull = 0.8;
    double        aimMinAngle = 0.045;
    double        ffPerScore = 0.02;
    double        minFastForwardFactor = 5.0;
    double        maxFastForwardFactor = 300.0;

    // ── Player-tunable settings ─────────────────────────────────────────────────────────────────
    // Persisted in settingsPath via src/settings.{h,cpp}: loadSettings() overlays data/settings.json
    // onto these defaults at startup, and the Settings screen (ui::drawSettings) mutates them live —
    // the one writer besides setDataDir. The speed/sprint fields above (speedMultiplier, ffPerScore,
    // sprintMaxIters, sprintUnlockSeconds) are settings too; the FF min/max clamps, sprintDtStep
    // (fidelity — see its comment), and every aiming/board/geometry value are deliberately NOT
    // settable (competitive integrity).
    bool   sprintEnabled = true;            // false: sprint never unlocks (fast-forward still works)
    bool   skipFastForward = false;         // with sprint on: bypass FF entirely — the speed button
                                            // offers sprint the moment a volley starts
    bool   particlesEnabled = true;         // block-break shard bursts
    bool   rowShiftAnimEnabled = true;      // false: the between-round shift commits after one frame
    int    targetFps = 60;                  // one of SETTINGS_FPS_CHOICES; 0 = uncapped (SetTargetFPS)
    bool   fpsOverlay = false;              // small FPS readout, every screen
    bool   leftHanded = false;              // mirror the in-game speed button to the top-LEFT buffer cell
    bool   autoExportFinishedGames = false; // desktop-only: export every finished game at game over
    bool   statsOverlay = false;            // in-game engine stats HUD (balls / paths / FF factor)
    bool   soundEnabled = true;             // master sound toggle (mixer muted while off)
    int    soundVolume = 80;                // master volume percent 0..100 (sound::applyVolume)
    std::string themeId = "default";        // active color theme: "default" (built-in) or the slug of a
                                            // themesDir/<id>.json file (see src/theme.h); persisted as "theme"
    bool   themesGridView = true;           // Customization hub: card grid (default) or the compact list

    std::string   gameLogPath = "data/game.json";
    std::string   historyPath = "data/history.jsonl";      // append-only NDJSON store of finished games
    std::string   gameCounterPath = "data/game_counter.txt"; // persistent monotonic game-id counter
    std::string   favoritesPath = "data/favorites.txt";    // game ids pinned to the top of History
    std::string   settingsPath = "data/settings.json";     // player settings (see src/settings.h)
    std::string   themesDir = "data/themes";               // user color themes, one <id>.json each (see src/theme.h)
    std::string   importDropPath = "data/import_theme.json"; // Android theme import hand-off file (see export_log.h)
    std::string   themeOrderPath = "data/theme_order.txt";  // the player's hub ordering, one id per line (theme.h)
    std::string   starterSeedPath = "data/themes_seeded.txt"; // starter-theme ids already offered (theme.h)

    // Re-root the save paths above (+ themesDir) under `dir` (call once at startup, before any file I/O).
    // Desktop passes "data" (paths unchanged); Android passes the app-private internal-storage dir
    // (the only writable location). See main()'s PLATFORM_ANDROID branch and Config::setDataDir.
    void setDataDir(const std::string& dir);

    // Debug page source: a standalone export file (one full game record per line, see export_log.h)
    // that the desktop-only Debug screen loads and scrubs/plays through. Point it at any exported
    // game (exports/not_enough_balls_game_<id>.json); the default is a tracked regression fixture (game 4, the
    // "round 7" corner-graze repro) so the page works from a fresh clone.
    std::string debugSourcePath = "tests/fixtures/not_enough_balls_game_4.json";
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

// A touch-scrolled surface: the offset plus the physics that makes it feel like a modern app --
// flick inertia, rubber-banding past the ends, and a spring that settles back inside. One per
// scrolling page (History, Settings, Customization, Theme Editor); the page owns the geometry and
// drives it through the ui:: helpers in ui_internal.h. raylib-free: only plain numbers live here.
struct Scroll {
    float  offset = 0.0f;      // px scrolled from the top; sits OUTSIDE [0,max] while rubber-banding
    float  velocity = 0.0f;    // px/sec, carried after the finger lifts
    bool   dragging = false;
    float  grabOffset = 0.0f;  // offset when the finger went down...
    float  grabMouseY = 0.0f;  // ...and where, which is also the tap-vs-drag reference
    float  lastOffset = 0.0f;  // velocity sampling
    double lastTime = 0.0;     // raylib GetTime() seconds; written in ui.cpp
};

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
    // Active color theme + its resolved palette. Declared FIRST: every Renderer below holds pointers to
    // these (Renderer(Game&, const Theme&, const Palette&)), so they must outlive the renderers.
    // Assigning a new theme/palette IN PLACE re-themes every live renderer without a rebuild; the UI
    // reads `pal` every frame. (theme.h, raylib-free.) Both start as the built-in Default.
    Theme   theme;
    Palette pal = resolvePalette(Theme{});
    // The Theme Editor's in-progress copy (+ the saved baseline for dirty detection) and its palette:
    // the preview renderer and the editor page itself draw from these, never from `theme`/`pal`.
    Theme   editTheme, editBaseline;
    Palette editPal = resolvePalette(Theme{});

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
    Scroll historyScroll;           // px scrolled from top (reset on entry/sort)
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

    // Debug page (desktop-only bug-investigation tool). A separate Game/Renderer — like the replay
    // viewer — so a live in-progress run is never disturbed. Unlike replay, it can actually run the
    // round's shot through the real physics (play/pause) and overlays the full computed trajectory.
    std::unique_ptr<Game>     debugGame;
    std::unique_ptr<Renderer> debugRenderer;
    ReplayData  debugData;                 // parsed record loaded from cfg.debugSourcePath
    Path        debugTrajectory;           // full computed path for the current round's shot (overlay)
    std::string debugFileError;            // non-empty => source file couldn't be loaded (shown on-page)
    int   debugRound        = 0;           // current round index [0, rounds-1]
    bool  debugNeedsApply   = true;        // reseed board/trajectory on the next render
    bool  debugPlaying      = false;       // actively stepping the simulation
    bool  debugVolleyLive   = false;       // a volley has been fired and hasn't settled yet
    // Debug controls (press latches, mirror the replay controls)
    bool  pressedDebugBack     = false;
    int   pressedDebugArrow    = -1;       // -1 none, 0 reverse (prev round), 1 forward (next round)
    bool  pressedDebugPlay     = false;
    bool  debugSliderDragging  = false;

    // Settings screen (one scrolling page; scroll/drag/tap mirrors the History screen).
    Scroll settingsScroll;
    bool  settingsScrollReset = true;      // reset scroll + latches + toast on next draw (set on entry)
    int   settingsActiveSlider = -1;       // row index whose inline slider captured the press (-1 none)
    bool  pressedSettingsBack = false;
    std::string settingsToastMsg;          // transient toast (export-all / clear / reset feedback)
    double      settingsToastUntil = 0.0;  // raylib GetTime() seconds; written in ui.cpp
    // Confirm modals raised from the Data section (all share drawConfirmModal + pressedConfirmButton)
    bool confirmClearHistory  = false;  bool confirmClearConsumeClick     = false;
    bool confirmExportAll     = false;  bool confirmExportAllConsumeClick = false;
    bool confirmResetSettings = false;  bool confirmResetConsumeClick     = false;

    // Customization hub: the themes list (Default + data/themes/*.json). Reloaded on entry and after
    // the editor saves/deletes (themesNeedsReload), never per frame. See src/ui_theme.cpp.
    std::vector<ThemeEntry> themes;
    bool  themesNeedsReload = true;
    bool  themesLaidOutGrid = true;           // the view the hub last LAID OUT; a change resets the scroll
                                              // at the top of the next frame (see drawCustomization)
    Scroll themesScroll;                // History-style wheel + click-drag scroll
    bool  pressedThemesBack = false;
    bool  pressedThemesNew  = false;          // the pinned "New theme" button latch
    bool  pressedThemesView = false;          // header: compact <-> grid view toggle
    bool  pressedThemesImport = false;        // header: import
    // Reorder drag (grab the hamburger handle): the dragged entry floats under the pointer while the
    // others shift to show where it will land; release commits the order to cfg.themeOrderPath.
    int   themesDragIdx = -1;                 // index in app.themes being dragged (-1 none)
    int   themesDropIdx = -1;                 // slot it would land in
    float themesDragGrabX = 0.0f, themesDragGrabY = 0.0f; // pointer offset inside the grabbed slot
    // The grid view's preview scene: ONE Game drawn through ONE Renderer that is re-themed per card
    // (Renderer::setTheme), so every card shows the same board. Reseeded on entry from the main menu.
    std::unique_ptr<Game>     hubPreviewGame;
    std::unique_ptr<Renderer> hubPreviewRenderer;
    bool  hubPreviewReseed = true;
    std::string themesToastMsg;               // export / delete feedback (GetTime()-timed, written in ui_theme.cpp)
    double      themesToastUntil = 0.0;
    bool  confirmDeleteTheme = false;  bool confirmDeleteThemeConsumeClick = false;
    std::string pendingDeleteThemeId, pendingDeleteThemeName;

    // ── Theme Editor (Screen::ThemeEditor). editTheme/editBaseline/editPal are at the top of App. ──
    // Explicit Save + Discard: edits live in editTheme until Save writes themesDir/<editId>.json;
    // Back with unsaved changes raises the discard confirm. Nothing here is persisted.
    std::string editId;                       // store id being edited; "" until a NEW theme is first saved
    bool  editIsNew = false;                  // not on disk yet (New / Duplicate): Save creates the file
    std::unique_ptr<Game>     previewGame;    // the frozen dummy scene (score 100, banded random rows)
    std::unique_ptr<Renderer> previewRenderer;// draws previewGame from editTheme/editPal
    Scroll editScroll;                  // collapsing-header scroll: the first (H0-Hmin) px shrink the scene
    enum class EditCapture { None, Sv, Hue };
    EditCapture editCapture = EditCapture::None; // a press on a picker square / hue bar captures the drag
    int   editCaptureTarget = -2;             // which picker target the capture edits (see editOpenPicker)
    int   editOpenPicker = -1;                // accordion picker under: -1 none, 0 ball, 1 background, 2 accent
                                              // (the ramp-stop picker, target -1, is always shown under the ramp)
    int   editSelectedStop = 0;               // ramp editor selection [0, editTheme.blocks.size())
    float editHsvH = 0.0f, editHsvS = 0.0f, editHsvV = 1.0f; // picker HSV state (hue survives s/v == 0)
    int   editHsvFor = -2;                    // the target editHsv* describes (-2 none) — resynced on switch
    enum class EditField { None, Name, Hex };
    EditField   editFocus = EditField::None;  // focused text field (desktop keyboard / Raymob soft keyboard)
    int         editFocusTarget = -2;         // Hex field: which picker target it edits
    std::string editBuf, editBufOriginal;     // field buffer + the value ESC restores
    bool  pressedEditBack = false;
    bool  pressedEditSave = false;
    bool  confirmDiscardEdit = false;  bool confirmDiscardConsumeClick = false;
    std::string editToastMsg;
    double      editToastUntil = 0.0;

    // Live-sim readouts / hooks for the Settings overlays and the Game Over screen.
    double lastFfFactor = 1.0;             // speed factor applied by the latest stepSimulation frame
    std::string gameOverExportMsg;         // auto-export result line shown on the Game Over screen

    App();
    ~App();   // out-of-line (Game/Renderer complete in app.cpp)
};

// Build a fresh Game/Renderer and reset session state (archives any prior log first).
void startNewGame(App& app, const Config& cfg);

// Attempt to restore a run from cfg.gameLogPath; on success builds Game/Renderer, seeds App,
// and arms a one-shot auto-replay. Returns true if a continuable run was loaded.
bool tryRestoreFromLog(App& app, const Config& cfg);

// Push the Config's effects settings (particles, row-shift animation) into a Game. Game deliberately
// doesn't see Config, so the Settings screen's toggles reach it through this — called after every
// Game construction and again whenever one of those settings changes mid-session.
void applyGameTuning(Game& g, const Config& cfg);

// Resolve cfg.themeId ("default" or a themesDir/<id>.json slug) into app.theme + app.pal; an unknown
// or unreadable id falls back to the built-in Default. Called at startup right after loadSettings
// (BEFORE any Renderer exists — tryRestoreFromLog builds one) and whenever the setting changes.
void loadActiveTheme(App& app, const Config& cfg);

// Make `id` the active theme: load it (falling back to Default, which also rewrites cfg.themeId),
// resolve the palette in place so live renderers follow, and persist the choice via saveSettings.
void setActiveTheme(App& app, Config& cfg, const std::string& id);

// ── Theme Editor lifecycle (src/ui_theme.cpp draws it) ──────────────────────────────────────────
// Open the editor on a copy of `src`. `id` is its store id ("" + isNew=true for a theme that is not on
// disk yet: New / Duplicate — Save then picks a fresh slug from the name). Builds the preview scene.
void openThemeEditor(App& app, const Config& cfg, const Theme& src, const std::string& id, bool isNew);
// The score every dummy preview scene (Theme Editor + hub cards) is frozen at. The top value band ends
// here too, so a preview never shows a block the score could not have produced.
inline constexpr int PREVIEW_SCENE_SCORE = 99;

// Seed a frozen preview scene into `g`/`r`: PREVIEW_SCENE_SCORE with rows 7..1 holding 2-4 random blocks
// in the value bands [80,99] [60,80] [40,60] [30,40] [20,30] [10,20] [1,10] (top-down; the top buffer row and
// the bottom game-over row stay empty), the resting ball at cfg.ballStart, and the aim ray along a
// random legal upward direction. Random per call; frozen afterwards.
void seedPreviewScene(Game& g, Renderer& r, const Config& cfg);
// The editor's preview pair (previewGame/previewRenderer, drawn from editTheme/editPal).
void seedThemePreview(App& app, const Config& cfg);
// The hub grid's shared preview pair; (re)built when hubPreviewReseed is set or it does not exist yet.
void ensureHubPreview(App& app, const Config& cfg);
// Save editTheme to themesDir/<editId>.json (allocating the id for a new theme). If it is the active
// theme, app.theme/pal follow in place. Returns false with a toast-ready reason (empty name, I/O).
bool saveThemeEdits(App& app, Config& cfg, std::string& msg);
// Unsaved changes? (a never-saved new theme always counts)
bool themeEditDirty(const App& app);
// Tear down the preview and return to the Customization hub (which reloads its list).
void exitThemeEditor(App& app);

// Open the replay viewer for the game at physical line `lineIndex` of the history store (`id` is
// the game's stored id, shown to the user). Builds a separate replayGame/replayRenderer and moves
// to Screen::Replay. No-op if the record can't be loaded.
void openReplay(App& app, const Config& cfg, long lineIndex, long id);

// Reseed replayGame to the current replayRound (blocks/ball/score) and point the replay aim ray
// along that round's fired direction. Called when the round changes (replayNeedsApply).
void applyReplayRound(App& app);

// Tear down the replay viewer and return to the History screen.
void exitReplay(App& app);

// ── Debug page lifecycle (desktop-only bug-investigation tool) ─────────────────────────────────
// Open the Debug page: load cfg.debugSourcePath (a standalone export file, parsed as a single
// record via loadGameRecord(path, 0)), build a separate debugGame/debugRenderer, and move to
// Screen::Debug. If the file can't be loaded it still switches to Debug but shows an error
// (debugFileError set).
void openDebug(App& app, const Config& cfg);

// (Re)seed debugGame to the current debugRound: rebuild a fresh Game (clearing any prior volley /
// row-shift state so a re-fire is always allowed), set the round's blocks/score/ball-start, and
// recompute debugTrajectory. Resets playback to the static pre-fire frame. Called on entry and on
// every round change (debugNeedsApply).
void applyDebugRound(App& app, const Config& cfg);

// Advance the Debug simulation by dt while playing: steps the real physics at the base speed and
// stops at volley end. No-op unless a volley is live and playback is active.
void stepDebug(App& app, const Config& cfg, double dt);

// Toggle Debug playback (the play/pause button): fire the round's shot (rebuilding first) when
// starting from a static/settled frame, resume when paused mid-volley, or pause when running.
void toggleDebugPlay(App& app, const Config& cfg);

// Tear down the Debug page and return to the main menu.
void exitDebug(App& app);
