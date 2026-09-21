#pragma once
// Sound-effects facade for Not Enough Balls. This header is raylib-free (includable from any module);
// sound.cpp is the raylib owner: it loads the assets/sounds/*.ogg cues and holds the Sound handles
// plus per-cue alias pools for polyphony. Gameplay audio flows through GameSoundEvents (game.h):
// Game accumulates counters across however many update() calls a frame runs (the sprint busy-loop
// can run thousands), main.cpp drains them once per frame into playGameEvents(), which caps and
// pitches the batch. Master volume/mute is a single SetMasterVolume driven by the Settings fields.

struct Config;            // app.h (soundEnabled / soundVolume)
struct GameSoundEvents;   // game.h (per-frame gameplay event counters)

namespace sound {

// One id per cue file (assets/sounds/<name>.ogg — see FILES/GAINS in sound.cpp). Volley start,
// the round-end row shift, game over, and new-best deliberately have NO cue — every musical
// jingle/tune was removed on player feedback (don't re-add); only non-tonal foley + the UI click.
enum class Id {
    UiClick, BallSpawn, BlockHit, BlockBreak,
    WallBounce, BallLand,
    Count
};

// Load every cue + its alias pool. Call once at startup, after InitAudioDevice(). No audio device
// or a missing/undecodable file degrades to silent no-ops — never a crash.
void init();

// Unload alias pools then base sounds. Call before CloseAudioDevice().
void shutdown();

// Fire-and-forget one-shot at neutral pitch (UI clicks and other chrome).
void play(Id id);

// Play one drained frame batch of gameplay events through the burst limiter (per-cue refractory
// intervals + a per-frame onset budget + density-to-volume coalescing — see sound.cpp), with
// pitch jitter and the block-break streak ramp. Call it EVERY frame, batch or no batch: deferred
// onsets flush on later drains.
void playGameEvents(const GameSoundEvents& ev);

// Push the Settings volume/mute into the mixer: SetMasterVolume(enabled ? volume/100 : 0).
// Call at startup (after loadSettings) and from the Settings side-effect funnel.
void applyVolume(const Config& cfg);

} // namespace sound
