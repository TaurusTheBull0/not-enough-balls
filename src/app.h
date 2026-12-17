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
#include "Vec2D.h"   // Vec2D + NEB_PI
#include "game_log.h" // HistoryEntry + persistence API (raylib-free, like this header)
#include "physics.h"  // Path (the Debug page stores a computed trajectory by value); raylib-free
#include "theme.h"    // Theme / Palette / ThemeEntry: the active color theme lives in App; raylib-free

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
    int           sprintMaxIters = 200000; // sprint: max simulation events resolved per frame (a cut
                                           // volley resumes next frame; outcomes never depend on it)
    double        sprintUnlockSeconds = 3.0;
    double        speedMultiplier = 10.0;
    double        aimMinPull = 0.8;
    double        aimMinAngle = 0.045;
    double        ffPerScore = 0.02;
    double        minFastForwardFactor = 5.0;
    double        maxFastForwardFactor = 300.0;

    // ── Player-tunable settings ─────────────────────────────────────────────────────────────────
    // Persisted in settingsPath via src/settings.{h,cpp}: loadSettings() overlays data/settings.json
    // onto these defaults at startup, and the Settings screen (ui::drawSettings) mutates them live;
    // the other writers are setDataDir (paths), setActiveTheme (themeId) and the Customization hub's
    // grid/list toggle (themesGridView). The speed/sprint fields above (speedMultiplier, ffPerScore,
    // sprintMaxIters, sprintUnlockSeconds) are settings too; the FF min/max clamps and every
    // aiming/board/geometry value are deliberately NOT settable (competitive integrity).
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
    double lastTime = 0.0;     // raylib GetTime() seconds; written in ui_widgets.cpp
};

// Input sampled ONCE per frame in main(), then passed to gameplay/ui so those units never call
// raylib directly. raylib input is frame-stable, so this is equivalent to inline polling.
struct FrameInput {
    Vec2D<int>    mouseWin;
    Vec2D<double> mouseView;
    bool mouseLeftPressed = false;
    bool mouseLeftDown = false;
    bool mouseLeftReleased = false;
    double dt = 0.0;
};

// A Game and the Renderer that draws it, built together (makeScene) and torn down together. The
// renderer holds a Game&, so it must die FIRST: ~Scene and reset() go renderer-then-game, and the
// move assignment resets the old pair in that order before taking the new one. Game/Renderer are
// incomplete in this (raylib-free) header, so the special members are defined in app.cpp.
struct Scene {
    std::unique_ptr<Game>     game;
    std::unique_ptr<Renderer> renderer;
    Scene();
    ~Scene();
    Scene(Scene&& o) noexcept;
    Scene& operator=(Scene&& o) noexcept;
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    explicit operator bool() const { return game && renderer; }   // both built
    void reset();                                                  // renderer first, then the game
};
// Build a Scene: Game(gridDim, blockWidth, ballRadius, ballStart) plus the Renderer drawing it from
// `theme`/`pal` (App members, updated in place, that outlive it — see App), with cfg's aim constraints
// (setAimConstraints) and effects tuning (applyGameTuning) applied. Every Game/Renderer pair in App
// comes from here: the live run, the replay viewer, the Debug page and the two preview scenes.
Scene makeScene(const Config& cfg, const Theme& theme, const Palette& pal,
                const Vec2D<int>& gridDim, double blockWidth, double ballRadius, const Vec2D<double>& ballStart);

// A confirm dialog's state: `open`, plus `consumeClick` = swallow the release of the press that opened
// it (drawConfirmModal clears it). raise() is the "open it from a tap" idiom.
struct ConfirmModal {
    bool open = false;
    bool consumeClick = false;
    void raise() { open = true; consumeClick = true; }
};

// A transient status message shown until `until` (raylib GetTime() seconds, written in the ui TUs;
// this header stays raylib-free). An empty message shows nothing.
struct Toast {
    std::string msg;
    double      until = 0.0;
};

// ── Per-screen state. Each page owns exactly one of these in App; its press-release latches (press
// and release must land on the same control), confirm modals, toast and scroll live together. ──

// Main menu, in-game HUD buttons and the Game Over screen.
struct MenuState {
    ConfirmModal confirmNewGame;          // New Game over a live run asks first
    bool pressedGameOverBack = false;
    bool pressedSpeedButton  = false;     // in-game speed (fast-forward / sprint) button
    bool pressedBackInGame   = false;     // in-game hamburger
    int  pressedButton       = -1;        // main-menu button index held (-1 none)
    std::string gameOverExportMsg;        // auto-export result line shown on the Game Over screen
    // The title mark's hop (title_mark.h) runs on a clock that restarts whenever the menu reappears.
    double titleClock  = 0.0;             // seconds the menu has been showing
    double titleSeenAt = -1.0;            // raylib GetTime() of the last menu frame (-1: never drawn)
    double titlePin    = -1.0;            // >= 0 holds the clock there (the screenshot harness)
};

// History screen. Session-scoped: App is constructed once per process, so the sort choice is
// remembered while the app stays open and resets only on relaunch (nothing here is persisted).
struct HistoryState {
    std::vector<HistoryEntry> entries;    // cached projection of historyPath
    int    best = 0;                      // max finalScore across the store
    bool   needsReload = true;            // reload + resort + reset-scroll on next draw
    int    sortColumn = 0;                // 0 = Game (id == chronological), 1 = Score   (REMEMBERED)
    bool   sortDescending = true;         // newest/highest first                     (REMEMBERED)
    Scroll scroll;                        // reset on entry/sort
    int    pressedHeader = -1;            // -1 none, 0 = Game header, 1 = Score header
    bool   pressedBack = false;
    Toast  toast;                         // e.g. the export-saved path
    // Open-replay confirm (raised from a row tap) + the row it is about
    ConfirmModal confirmOpenReplay;
    long   pendingReplayLineIndex = -1;
    long   pendingReplayId = 0;
    int    pendingReplayScore = 0;        // shown in the popup
    std::string pendingReplayEndedAt;     // raw ISO-8601, shown in the popup
    // Delete-game confirm (raised from a row's delete button) + the row it is about
    ConfirmModal confirmDeleteGame;
    long   pendingDeleteLineIndex = -1;
    long   pendingDeleteId = 0;
};

// Replay viewer: a separate Game/Renderer (so a live in-progress run is never disturbed) seeded to
// one logged round at a time. Built by openReplay, torn down whole by exitReplay.
struct ReplayState {
    Scene scene;
    ReplayData data;                      // parsed full record of the game being replayed
    long id = 0;                          // the game's stored id (shown in the UI)
    int  round = 0;                       // current round index [0, rounds-1]
    bool needsApply = true;               // reseed blocks/ball/aim on the next render
    ConfirmModal confirmExit;             // raised from the back button
    bool pressedBack = false;
    int  pressedArrow = -1;               // -1 none, 0 left, 1 right
    bool sliderDragging = false;
};

// Debug page (desktop-only bug-investigation tool). A separate Game/Renderer — like the replay
// viewer — so a live in-progress run is never disturbed. Unlike replay, it can actually run the
// round's shot through the real physics (play/pause) and overlays the full computed trajectory.
// Built by openDebug, torn down whole by exitDebug.
struct DebugState {
    Scene scene;                          // rebuilt fresh for every round / re-fire (applyDebugRound)
    ReplayData  data;                     // parsed record loaded from cfg.debugSourcePath
    Path        trajectory;               // full computed path for the current round's shot (overlay)
    std::string fileError;                // non-empty => source file couldn't be loaded (shown on-page)
    int  round = 0;                       // current round index [0, rounds-1]
    bool needsApply = true;               // reseed board/trajectory on the next render
    bool playing = false;                 // actively stepping the simulation
    bool volleyLive = false;              // a volley has been fired and hasn't settled yet
    bool pressedBack = false;             // press latches, mirroring the replay controls
    int  pressedArrow = -1;               // -1 none, 0 reverse (prev round), 1 forward (next round)
    bool pressedPlay = false;
    bool sliderDragging = false;
};

// Settings screen (one scrolling page; scroll/drag/tap mirrors the History screen). Nothing is
// remembered across visits: the menu button sets scrollReset and the page starts from a fresh struct.
struct SettingsState {
    Scroll scroll;
    bool scrollReset = true;              // reset scroll + latches + toast on next draw (set on entry)
    int  activeSlider = -1;               // row index whose inline slider captured the press (-1 none)
    bool pressedBack = false;
    Toast toast;                          // export-all / clear / reset feedback
    // Confirm modals raised from the Data section (all share drawConfirmModal + App::pressedConfirmButton)
    ConfirmModal confirmClearHistory, confirmExportAll, confirmResetSettings;
};

// Customization hub: the themes list (Default + data/themes/*.json), reloaded on entry and after the
// editor saves/deletes (needsReload), never per frame. Remembered across visits: `themes` (until the
// next reload) and `laidOutGrid` (the view the hub last LAID OUT — a change resets the scroll at the top
// of the next frame, see drawCustomization); the rest is reset explicitly on entry/exit. See ui_hub.cpp.
struct ThemesHubState {
    std::vector<ThemeEntry> themes;
    bool   needsReload = true;
    bool   laidOutGrid = true;
    Scroll scroll;                        // History-style wheel + click-drag scroll
    bool   pressedBack = false;
    bool   pressedNew = false;            // the pinned "New theme" button latch
    bool   pressedView = false;           // the grid <-> list segmented toggle
    bool   pressedImport = false;         // header: import
    // Reorder drag (grab the hamburger handle): the dragged entry floats under the pointer while the
    // others shift to show where it will land; release commits the order to cfg.themeOrderPath.
    int    dragIdx = -1;                  // index in `themes` being dragged (-1 none)
    int    dropIdx = -1;                  // slot it would land in
    float  dragGrabX = 0.0f, dragGrabY = 0.0f; // pointer offset inside the grabbed slot
    // The grid view's preview scene: ONE Game drawn through ONE Renderer that is re-themed per card
    // (Renderer::setTheme), so every card shows the same board. Reseeded on entry from the main menu.
    Scene  preview;
    bool   previewReseed = true;
    Toast  toast;                         // export / import / delete feedback
    ConfirmModal confirmDelete;           // + the theme it is about
    std::string pendingDeleteId, pendingDeleteName;
};

// Theme Editor (Screen::ThemeEditor). The theme being edited (App::editTheme / editBaseline / editPal)
// stays at the top of App because the preview renderer points at it; everything else about the page
// is here. Explicit Save + Discard: edits live in editTheme until Save writes themesDir/<id>.json;
// Back with unsaved changes raises the discard confirm. Nothing is persisted or remembered across
// visits: openThemeEditor starts from a fresh struct and exitThemeEditor drops it whole.
struct ThemeEditorState {
    std::string id;                       // store id being edited; "" until a NEW theme is first saved
    bool  isNew = false;                  // not on disk yet (New / Duplicate): Save creates the file
    Scene preview;                        // the frozen dummy scene (PREVIEW_SCENE_SCORE, banded random rows),
                                          // drawn from editTheme/editPal
    Scroll scroll;                        // collapsing-header scroll: the first (H0-Hmin) px shrink the scene
    enum class Capture { None, Sv, Hue };
    Capture capture = Capture::None;      // a press on a picker square / hue bar captures the drag
    int   captureTarget = -2;             // which picker target the capture edits (see openPicker)
    int   openPicker = -1;                // accordion picker under: -1 none, 0 ball, 1 background, 2 accent
                                          // (the ramp-stop picker, target -1, is always shown under the ramp)
    int   selectedStop = 0;               // ramp editor selection [0, editTheme.blocks.size())
    float hsvH = 0.0f, hsvS = 0.0f, hsvV = 1.0f; // picker HSV state (hue survives s/v == 0)
    int   hsvFor = -2;                    // the target hsv* describes (-2 none) — resynced on switch
    enum class Field { None, Name, Hex };
    Field focus = Field::None;            // focused text field (desktop keyboard / Raymob soft keyboard)
    int   focusTarget = -2;               // Hex field: which picker target it edits
    std::string buf;                      // the focused field's buffer (ESC discards it)
    bool  pressedBack = false;
    bool  pressedSave = false;
    ConfirmModal confirmDiscard;          // Back with unsaved changes
    Toast toast;                          // save / export feedback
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

    Scene scene;                     // the live run (empty until a game is started or restored)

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

    // One-shot auto-replay after a restore
    bool          autoReplayPending = false;
    bool          autoReplayArmed = false;
    Vec2D<double> autoReplayDir{0.0, 1.0};

    // Logging
    int roundIndex = 0;
    // Tracks the row-shift animation across frames so the loop can detect when a round just
    // resolved (animation committed) and log the new resolved state.
    bool wasRowShiftAnimating = false;

    // ── Per-screen state (see the structs above) ──
    MenuState    menu;
    HistoryState history;
    ReplayState  replay;
    DebugState   debug;
    SettingsState settings;
    ThemesHubState hub;
    ThemeEditorState editor;
    int pressedConfirmButton = 0;         // shared press latch for EVERY confirm modal (0 none, 1 cancel, 2 ok)

    // Live-sim readout for the Settings engine-stats overlay.
    double lastFfFactor = 1.0;             // speed factor applied by the latest stepSimulation frame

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

// The speed factor fast-forward applies at `score`: linear in score (cfg.ffPerScore) between the FIXED
// min/max clamps (deliberately not settings). Shared by gameplay::stepSimulation and the Settings
// page's live readout, so the two can never drift.
double fastForwardFactor(const Config& cfg, int score);

// Clear the sprint / fast-forward state (sprintActive, fastForwardActive, fastForwardTimer,
// sprintAvailable): a new game, game over, and every volley end go through here.
void resetSpeedState(App& app);

// Soft pause: back to the main menu with the run intact — stops sprint and any aim in progress but
// keeps the fast-forward preference. The in-game back button and the desktop minimize both use it.
void pauseToMenu(App& app);

// Finalize + append the live run log to the history store (the live game's score; a no-op without a
// live log), then, with the auto-export setting on (desktop only), export the fresh record. Returns
// the export's status line ("" when nothing was exported): Game Over shows it, New Game ignores it.
std::string archiveLiveRun(const App& app, const Config& cfg);

// Resolve cfg.themeId ("default" or a themesDir/<id>.json slug) into app.theme + app.pal; an unknown
// or unreadable id falls back to the built-in Default. Called at startup right after loadSettings
// (BEFORE any Renderer exists — tryRestoreFromLog builds one) and whenever the setting changes.
void loadActiveTheme(App& app, const Config& cfg);

// Make `id` the active theme: load it (falling back to Default, which also rewrites cfg.themeId),
// resolve the palette in place so live renderers follow, and persist the choice via saveSettings.
void setActiveTheme(App& app, Config& cfg, const std::string& id);

// ── Theme Editor lifecycle (src/ui_editor.cpp draws it) ─────────────────────────────────────────
// Open the editor on a copy of `src`. `id` is its store id ("" + isNew=true for a theme that is not on
// disk yet: New / Duplicate — Save then picks a fresh slug from the name). Builds the preview scene.
void openThemeEditor(App& app, const Config& cfg, const Theme& src, const std::string& id, bool isNew);
// The score every dummy preview scene (Theme Editor + hub cards) is frozen at. The top value band ends
// here too, so a preview never shows a block the score could not have produced.
inline constexpr int PREVIEW_SCENE_SCORE = 99;

// Seed a frozen preview scene into `g`/`r` (a makeScene pair): PREVIEW_SCENE_SCORE with rows 7..1 holding 2-4 random blocks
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
