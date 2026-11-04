#pragma once
// Export a single finished game (one NDJSON record from the history store) as a standalone,
// shareable file. This is a debug/sharing convenience only -- there is no symmetrical import.
//
// A game is already exactly one JSON line in data/history.jsonl, so exporting is verbatim: read the
// raw line at its physical `lineIndex` and write it back out unchanged (the exported file is
// byte-identical to the store line, so it round-trips into the Debug page, Config::debugSourcePath).
//
// Behavior is platform-specific (see export_log.cpp):
//   Desktop: writes "exports/not_enough_balls_game_<id>.json" next to the run (created on demand), returning
//            the path in `outMsg`.
//   Android: hands the record to NativeLoader.exportDocument() via JNI, which launches the system
//            Storage Access Framework "create document" picker so the user chooses a location; the
//            actual write happens later in NativeLoader.onActivityResult (a normal file save, not
//            the share sheet).
//
// raylib-free on desktop, so it can be syntax-checked standalone:
//   g++ -std=c++17 -fsyntax-only -Isrc src/export_log.cpp
// (the Android branch includes raymob.h for JNI, which itself pulls in raylib.h)

#include <string>

// Export the finished game at physical line `lineIndex` of `historyPath` (its stored id is `id`,
// used only for the suggested filename). Returns true on success -- on desktop that means the file
// was written; on Android it means the picker was launched (the write's success is reported by the
// Java side). `outMsg` receives a short status string suitable for an on-screen toast.
bool exportGameRecord(const char* historyPath, long lineIndex, long id, std::string& outMsg);

// The platform-split write itself, shared by exportGameRecord and the theme export (ui_theme.cpp):
// desktop writes exports/<fileName> (created on demand), Android hands `content` to the SAF picker.
// `content` is written verbatim (include the trailing newline yourself).
bool exportTextDocument(const std::string& fileName, const std::string& content, std::string& outMsg);

// Theme import. Desktop: there is no file picker -- the player drops not_enough_balls_theme_*.json files into
// THEME_IMPORT_DIR_DESKTOP and taps Import (theme.h importThemesFromDir); requestImportDocument returns
// false there. Android: launches the system "open document" (SAF) picker via
// NativeLoader.importDocument(String targetPath); the Java side copies the chosen file to `targetPath`
// (written as <targetPath>.part, then renamed, so it is never read half-written) and the hub polls for
// it every frame it is open (ui_theme.cpp drawCustomization). Returns true when the picker was launched.
inline constexpr const char* THEME_IMPORT_DIR_DESKTOP = "exports";
bool requestImportDocument(const std::string& targetPath, std::string& outMsg);

// Export EVERY finished game in the store in ONE pass over the file (desktop: one
// exports/not_enough_balls_game_<id>.json per record, skipping abandoned finalScore==0 lines exactly like
// loadHistory). Returns the number written; `outMsg` is a toast-ready summary. Raised from the
// Settings screen's Export-all button; on Android that row is compiled out and this stub returns 0
// (a per-game SAF picker parade would be unusable).
int exportAllGameRecords(const char* historyPath, std::string& outMsg);
