#pragma once
// Round / simulation control for Not Enough Balls: the non-UI gameplay glue that used to live
// inline in the game loop. raylib-free — input arrives via FrameInput sampled in main().
#include "app.h"

namespace gameplay {

// Slingshot aiming -> launchBall + appendRoundLog (+ one-shot auto-replay). Caller gates on
// screen==InGame && app.game.
void handleAiming(App& app, const Config& cfg, const FrameInput& in);

// Advance the simulation: sprint busy-loop, or fast-forward-scaled single step with the
// row-shift cutoff and sprint-unlock timer.
void stepSimulation(App& app, const Config& cfg, const FrameInput& in);

// Detect the loss condition; on game over reset interactive state, finalize+archive the log,
// and switch to the Game Over screen.
void checkGameOver(App& app, const Config& cfg);

// Clear sprint/fast-forward flags once the volley has ended (in-game only).
void resetSpeedFlagsAtVolleyEnd(App& app);

// Detect a just-resolved round (row shift committed) and log the new resolved board as the next
// round's setup entry, so a later restore loads it rather than replaying the finished round.
void maybeLogResolvedRound(App& app, const Config& cfg);

} // namespace gameplay
