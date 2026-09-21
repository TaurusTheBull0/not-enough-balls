#include "gameplay.h"
#include "game.h"
#include "game_log.h"
#include "export_log.h" // auto-export of the finalized record at game over (Settings, desktop-only)
#include <cmath>
#include <algorithm>

namespace gameplay {

// (was main.cpp aiming block, inside `if (screen==InGame && game)`)
void handleAiming(App& app, const Config& cfg, const FrameInput& in) {
    Game* game = app.game.get();
    if (!game) return;

    // On first Continue press after a restore, auto-launch the last logged volley
    // (no logging, one-time). This pre-empts manual aim on this frame.
    if (app.autoReplayPending && app.autoReplayArmed && !game->isVolleyInProgress()) {
        game->launchBall(app.autoReplayDir);
        app.autoReplayPending = false; // ensure it only happens once
        app.autoReplayArmed = false;
    }
    if (!game->isVolleyInProgress() && in.mouseLeftPressed) {
        app.aimAnchor = in.mouseView;
        app.isAiming = true;
    }
    if (app.isAiming && in.mouseLeftDown) {
        Vec2D<double> pull = in.mouseView - app.aimAnchor;
        if (pull.length() > 1e-6) {
            Vec2D<double> newDir = app.aimAnchor - in.mouseView; // opposite of pull
            newDir.normalize();
            app.ballDir = newDir;
        }
    }
    if (app.isAiming && in.mouseLeftReleased) {
        Vec2D<double> pull = in.mouseView - app.aimAnchor;
        double pullLen = pull.length();
        if (pullLen >= cfg.aimMinPull) {
            Vec2D<double> newDir = app.aimAnchor - in.mouseView; // opposite of pull
            newDir.normalize();
            app.ballDir = newDir;
            double angleFromHorizontal = std::atan2(std::abs(newDir.y), std::abs(newDir.x));
            const double minY = std::sin(cfg.aimMinAngle);
            if (newDir.y >= minY && angleFromHorizontal >= cfg.aimMinAngle) {
                // Launch volley and record the shot direction into the current round's entry.
                game->launchBall(app.ballDir);
                updateRoundFired(cfg.gameLogPath.c_str(), app.ballDir);
            }
        }
        app.isAiming = false;
    }
}

// (was main.cpp sprint/fast-forward block)
void stepSimulation(App& app, const Config& cfg, const FrameInput& in) {
    Game* game = app.game.get();
    if (!game) return;

    if (app.sprintActive && cfg.sprintEnabled && game->isVolleyInProgress()) {
        const double dtFast = cfg.sprintDtStep;   // ~400 Hz base step
        const int maxIterations = cfg.sprintMaxIters; // safety cap
        int it = 0;
        while (game->isVolleyInProgress() && it < maxIterations) {
            game->update(dtFast * cfg.speedMultiplier);
            ++it;
        }
    } else {
        // Settings: Skip FF jumps straight to sprint (see drawSpeedButtons) — the FF factor and its
        // unlock timer are bypassed entirely, even if a stale fastForwardActive survived toggling
        // the setting mid-run.
        const bool skipFF = cfg.sprintEnabled && cfg.skipFastForward;
        double ffFactor = 1.0;
        if (app.fastForwardActive && !skipFF) {
            int s = game->getScore();
            // Linear-in-score scaling with sensible clamps
            double proposed = 1.0 + cfg.ffPerScore * static_cast<double>(std::max(0, s - 1));
            if (proposed < cfg.minFastForwardFactor) proposed = cfg.minFastForwardFactor;
            if (proposed > cfg.maxFastForwardFactor) proposed = cfg.maxFastForwardFactor;
            ffFactor = proposed;
        }
        double scale = cfg.speedMultiplier * ffFactor;
        app.lastFfFactor = ffFactor; // surfaced by the Settings engine-stats overlay
        game->update(in.dt * scale);
        // If the update triggered the row shift, stop fast-forward now so it ends before the animation frames
        if (app.fastForwardActive && game->isRowShiftAnimating()) {
            app.fastForwardActive = false;
            app.fastForwardTimer = 0.0;
            app.sprintAvailable = false;
        }
        if (app.fastForwardActive && !skipFF) {
            app.fastForwardTimer += in.dt;
            // Settings: with sprint disabled the unlock never arms, so the sprint icon never appears.
            if (cfg.sprintEnabled && app.fastForwardTimer >= cfg.sprintUnlockSeconds) {
                app.sprintAvailable = true;
            }
        }
    }
}

// (was main.cpp game-over detection block)
void checkGameOver(App& app, const Config& cfg) {
    Game* game = app.game.get();
    if (!game) return;
    if (game->isGameOver()) {
        // Reset interactive states
        app.sprintActive = false;
        app.fastForwardActive = false;
        app.fastForwardTimer = 0.0;
        app.sprintAvailable = false;
        app.isAiming = false;
        // No game to continue anymore
        app.gameStarted = false;
        app.screen = Screen::GameOver;
        // Add finished timestamp + final score to the log, then append it to the history store.
        FinalizeResult fin = finalizeAndAppendHistory(cfg.gameLogPath.c_str(), cfg.historyPath.c_str(), cfg.gameCounterPath.c_str(), game->getScore());
        app.gameOverExportMsg.clear();
#if !defined(PLATFORM_ANDROID)
        // Settings: auto-export the freshly-appended record (desktop-only, like the Settings row
        // that enables it); the result line is shown on the Game Over screen.
        if (fin.appended && cfg.autoExportFinishedGames) {
            std::string msg;
            exportGameRecord(cfg.historyPath.c_str(), fin.lineIndex, fin.id, msg);
            app.gameOverExportMsg = msg;
        }
#else
        (void)fin;
#endif
    }
}

// Detect when a round has just resolved (the row-shift animation committed a new board) and log
// the new resolved state as the next round's "setup" entry, so a restore loads it instead of
// replaying the finished round. Must run every in-game frame (after stepSimulation/checkGameOver).
void maybeLogResolvedRound(App& app, const Config& cfg) {
    Game* game = app.game.get();
    if (!game) return;
    bool nowAnimating = game->isRowShiftAnimating();
    if (app.wasRowShiftAnimating && !nowAnimating && !game->isGameOver()) {
        // Row shift just committed -> blocks now hold the new resolved board.
        app.roundIndex = game->getScore() - 1; // round index of the freshly-readied round
        appendRoundSetup(cfg.gameLogPath.c_str(), *game, app.roundIndex);
    }
    app.wasRowShiftAnimating = nowAnimating;
}

// (was main.cpp "Reset flags at volley end" block)
void resetSpeedFlagsAtVolleyEnd(App& app) {
    Game* game = app.game.get();
    if (app.screen == Screen::InGame && game && !game->isVolleyInProgress()) {
        app.sprintActive = false;
        app.fastForwardActive = false;
        app.fastForwardTimer = 0.0;
        app.sprintAvailable = false;
    }
}

} // namespace gameplay
