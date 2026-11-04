#pragma once
// Player-settings persistence for Not Enough Balls. The settings ARE the tunable Config fields (see the
// "Player-tunable settings" block in app.h): loadSettings() overlays data/settings.json onto the
// built-in defaults at startup, and the Settings screen (ui::drawSettings) mutates Config directly
// and calls saveSettings() write-through on every committed change. raylib-free, so it joins the
// fast syntax check (docs/ARCHITECTURE.md).
#include "app.h"

// Legal range + UI step for one numeric setting. The single source of truth shared by the loader's
// clamps (settings.cpp) and the Settings screen's sliders/steppers (ui_settings.cpp), so a hand-edited
// settings.json can never push a value outside what the UI itself allows.
struct NumRange { double min, max, step; };
struct SettingsRanges {
    NumRange speedMultiplier     {1.0,     40.0,      0.5};
    NumRange ffPerScore          {0.0,     0.2,       0.005};
    NumRange sprintUnlockSeconds {0.0,     10.0,      0.25};
    NumRange sprintMaxIters      {20000.0, 1000000.0, 20000.0};
    NumRange soundVolume         {0.0,     100.0,     5.0};
    // There is no sprint-step setting: the simulation is event-ordered (docs/PHYSICS.md), so a
    // sprinted volley's outcome never depends on any step size; sprintMaxIters is only the number
    // of events resolved per frame.
};
inline constexpr SettingsRanges SETTINGS_RANGES{};

// The Target-FPS choice list (0 = uncapped). Shared by the loader (snapping garbage to a legal
// choice) and the Settings screen's cycling choice row.
inline constexpr int SETTINGS_FPS_CHOICES[] = { 30, 60, 90, 120, 144, 240, 0 };
inline constexpr int SETTINGS_FPS_CHOICE_COUNT =
    (int)(sizeof(SETTINGS_FPS_CHOICES) / sizeof(SETTINGS_FPS_CHOICES[0]));

// Load cfg.settingsPath over cfg's current (default) values. Silent no-op if the file is absent
// (first run). Every numeric is clamped to SETTINGS_RANGES — with non-finite values falling back to
// the default (stod parses "nan"/"inf", which would sail through a clamp) — and targetFps snaps to a
// legal choice, so a hand-edited file can never freeze the game. Unknown keys are ignored.
void loadSettings(Config& cfg);

// Persist the tunable fields to cfg.settingsPath as one line of JSON ("version":1). Truncate-write;
// silent no-op if the file can't be opened (matching the game_log writers).
void saveSettings(const Config& cfg);

// Reset ONLY the tunable fields to a default-constructed Config's values. The save paths (already
// re-rooted by setDataDir) and debugSourcePath are left untouched. The caller saves + re-applies
// (SetTargetFPS, applyGameTuning).
void resetSettingsToDefaults(Config& cfg);
