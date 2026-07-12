#pragma once
// Export a single finished game (one NDJSON record from the history store) as a standalone,
// shareable file. This is a debug/sharing convenience only -- there is no symmetrical import.
//
// A game is already exactly one JSON line in data/history.jsonl, so exporting is verbatim: read the
// raw line at its physical `lineIndex` and write it back out unchanged (the exported file is
// byte-identical to the store line, so it round-trips into the Debug page, Config::debugSourcePath).
//
// Behaviour is platform-specific (see export_log.cpp):
//   Desktop: writes "exports/not_enough_balls_game_<id>.json" next to the run (created on demand), returning
//            the path in `outMsg`.
//   Android: hands the record to NativeLoader.exportDocument() via JNI, which launches the system
//            Storage Access Framework "create document" picker so the user chooses a location; the
//            actual write happens later in NativeLoader.onActivityResult (a normal file save, not
//            the share sheet).
//
// raylib-free (the Android branch pulls JNI via raymob.h, not raylib), so it can be syntax-checked
// standalone:  g++ -std=c++17 -fsyntax-only -Isrc src/export_log.cpp

#include <string>

// Export the finished game at physical line `lineIndex` of `historyPath` (its stored id is `id`,
// used only for the suggested filename). Returns true on success -- on desktop that means the file
// was written; on Android it means the picker was launched (the write's success is reported by the
// Java side). `outMsg` receives a short status string suitable for an on-screen toast.
bool exportGameRecord(const char* historyPath, long lineIndex, long id, std::string& outMsg);
