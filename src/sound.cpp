// Sound-effects implementation (one of the raylib-including modules: main / renderer / ui / ui_theme / sound).
#include <raylib.h>
#include "sound.h"
#include "app.h"
#include "game.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace {

constexpr int N_IDS = static_cast<int>(sound::Id::Count);
constexpr int N_ALIASES = 6;   // polyphony per cue; matches the largest per-frame cap

// One row per cue, in sound::Id order (static_assert'ed): file, gain, and the burst limiter's
// per-cue refractory interval (real seconds; explained with the limiter below). Relative loudness
// between cues lives HERE, not in the files (they are all peak-normalized to -3 dBFS — see
// assets/sounds/CREDITS.md).
struct CueSpec { sound::Id id; const char* file; float gain; double minInterval; };
constexpr CueSpec CUES[N_IDS] = {
    { sound::Id::UiClick,    "assets/sounds/ui_click.ogg",    0.70f, 0.0   },  // user-paced: bypasses the limiter
    { sound::Id::BallSpawn,  "assets/sounds/spawn.ogg",       0.25f, 0.050 },
    { sound::Id::BlockHit,   "assets/sounds/block_hit.ogg",   0.55f, 0.030 },
    { sound::Id::BlockBreak, "assets/sounds/block_break.ogg", 0.85f, 0.022 },  // the payoff cue: most responsive
    { sound::Id::WallBounce, "assets/sounds/wall.ogg",        0.40f, 0.045 },
    { sound::Id::BallLand,   "assets/sounds/land.ogg",        0.40f, 0.045 },
};
constexpr bool cuesInIdOrder() {
    for (int i = 0; i < N_IDS; ++i) if (static_cast<int>(CUES[i].id) != i) return false;
    return true;
}
static_assert(cuesInIdOrder(), "CUES must be listed in sound::Id order");

// The frame's event count for a gameplay cue (the GameSoundEvents field it is wired to).
int freshCount(sound::Id id, const GameSoundEvents& ev) {
    switch (id) {
        case sound::Id::BallSpawn:  return ev.ballSpawns;
        case sound::Id::BlockHit:   return ev.blockHits;
        case sound::Id::BlockBreak: return ev.blockBreaks;
        case sound::Id::WallBounce: return ev.wallBounces;
        case sound::Id::BallLand:   return ev.ballLandings;
        default:                    return 0;   // UiClick is not a gameplay event
    }
}

// ── Gameplay burst limiter ──────────────────────────────────────────────────────────────────────
// Dense volleys under fast-forward can raise hundreds of collision events per second; starting an
// overlapping one-shot for each stacks sample-aligned copies until small (phone) speakers clip and
// crackle. Gameplay cues therefore pass through a time-domain limiter instead of raw per-frame caps:
//   • ONE onset per cue per frame — a frame's N same-type events coalesce into a single play whose
//     volume is nudged up with density (log-scaled, clamped), so heavy action reads as a denser,
//     slightly louder texture rather than a machine-gun of identical samples;
//   • a per-cue refractory interval (CUES[].minInterval, real seconds via GetTime) bounds the
//     sustained onset rate independently of FPS;
//   • at most MAX_ONSETS_PER_FRAME gameplay onsets per drain, filled in PRIORITY order, so the
//     meaningful cues win under pressure;
//   • events blocked by refractory/budget fold into a short-lived pending counter and fire on a
//     following drain (a one-frame deferral is inaudible); pending older than PENDING_MAX_AGE is
//     dropped so stale pressure never replays into a quiet moment.
// UiClick is user-paced and bypasses the limiter entirely.
constexpr double PENDING_MAX_AGE      = 0.10; // seconds a deferred onset may wait before it expires
constexpr int    MAX_ONSETS_PER_FRAME = 2;    // gameplay onsets per drain (UI clicks not counted)
constexpr sound::Id PRIORITY[] = {
    sound::Id::BlockBreak, sound::Id::BallLand, sound::Id::BlockHit,
    sound::Id::WallBounce, sound::Id::BallSpawn,
};

double lastOnsetAt[N_IDS]  = {};   // GetTime() of each cue's last onset (0 = "long ago")
int    pendingCount[N_IDS] = {};   // deferred events awaiting a free slot
double pendingAt[N_IDS]    = {};   // when that pending pressure was last refreshed

bool  audioReady = false;
Sound baseSounds[N_IDS] = {};
Sound aliasPool[N_IDS][N_ALIASES] = {};
int   aliasCursor[N_IDS] = {};   // round-robin per cue

// Module-local RNG for pitch jitter (Game::rng is the sim's — audio must never perturb it).
std::mt19937 jitterRng{std::random_device{}()};

double jitter(double lo, double hi) {
    std::uniform_real_distribution<double> d(lo, hi);
    return d(jitterRng);
}

// Consecutive block-breaks played this volley; drives the rising-pitch pop ramp.
int breakStreak = 0;

// Start `id` on a FREE alias only — never restart one mid-tail. A restart is a waveform step
// discontinuity (an audible click), and stacking those was part of the phone-speaker crackle.
// A fully busy pool means this cue is already as dense as it can sound: the onset is dropped,
// not stolen. This also hard-caps per-cue overlap at N_ALIASES voices.
void playVoiced(sound::Id id, float pitch, float vol) {
    const int i = static_cast<int>(id);
    if (!audioReady || baseSounds[i].frameCount == 0) return;
    for (int k = 0; k < N_ALIASES; ++k) {
        Sound& a = aliasPool[i][(aliasCursor[i] + k) % N_ALIASES];
        if (IsSoundPlaying(a)) continue;
        aliasCursor[i] = (aliasCursor[i] + k + 1) % N_ALIASES;
        SetSoundPitch(a, pitch);
        SetSoundVolume(a, std::min(1.0f, vol));
        PlaySound(a);
        return;
    }
}

// raylib opens its audio device as stereo interleaved float (raudio.c: AUDIO_DEVICE_CHANNELS = 2,
// AUDIO_DEVICE_FORMAT = ma_format_f32), and that is the stream the mixed-output callback receives.
constexpr unsigned int MIX_CHANNELS = 2;

// Master-bus soft limiter, run on the AUDIO thread over the final mixed stream (see
// AttachAudioMixedProcessor in raylib.h). The burst limiter bounds how
// often onsets START, but several long tails still overlap and their SUM can pass full scale
// (a few near-full-scale bass pops ≈ 2–3×) — and the mixer hard-clips that sum, sustained for
// the whole volley: the real "crackle". tanh soft-saturation makes overload mathematically
// impossible while staying transparent at normal levels (|x| < 0.4 changes < 5%). Keep this
// callback allocation-free and lock-free.
void softLimitMixedOutput(void* buffer, unsigned int frames) {
    float* s = static_cast<float*>(buffer);
    for (unsigned int n = 0; n < frames * MIX_CHANNELS; ++n) s[n] = std::tanh(s[n]);
}

void playOne(sound::Id id, float pitch) {
    playVoiced(id, pitch, CUES[static_cast<int>(id)].gain);
}

// N coalesced events -> one onset's volume boost: log-scaled and gentle (x1.0 at 1, ~x1.2 at 4,
// capped ~x1.4), so density is audible without restoring the very stacking the limiter removes.
float densityBoost(int n) {
    return 1.0f + 0.10f * std::log2(static_cast<float>(std::min(n, 16)));
}

} // namespace

namespace sound {

void init() {
    audioReady = IsAudioDeviceReady();
    if (!audioReady) return;   // headless / device init failed: every call stays a safe no-op
    for (int i = 0; i < N_IDS; ++i) {
        baseSounds[i] = LoadSound(CUES[i].file);
        if (baseSounds[i].frameCount == 0) continue;   // missing file => this cue is silent
        for (int a = 0; a < N_ALIASES; ++a) {
            aliasPool[i][a] = LoadSoundAlias(baseSounds[i]);
            SetSoundVolume(aliasPool[i][a], CUES[i].gain);
        }
    }
    AttachAudioMixedProcessor(softLimitMixedOutput); // anti-clip soft limiter on the master bus
}

void shutdown() {
    if (!audioReady) return;
    DetachAudioMixedProcessor(softLimitMixedOutput);
    for (int i = 0; i < N_IDS; ++i) {
        if (baseSounds[i].frameCount == 0) continue;
        for (int a = 0; a < N_ALIASES; ++a) UnloadSoundAlias(aliasPool[i][a]);
        UnloadSound(baseSounds[i]);
        baseSounds[i] = Sound{};
    }
    audioReady = false;
}

void play(Id id) { playOne(id, 1.0f); }

void playGameEvents(const GameSoundEvents& ev) {
    if (!audioReady) return;
    // A new volley resets the break-streak ramp. The launch itself is deliberately silent
    // (player feedback) — don't re-add a cue for it.
    if (ev.launches > 0) breakStreak = 0;

    // Run the batch through the burst limiter (see the constants block up top). This drain runs
    // every frame — including event-free ones — which is what lets deferred (pending) onsets
    // flush a frame later instead of being lost.
    const double now = GetTime();
    int onsets = 0;
    for (sound::Id id : PRIORITY) {
        const int i = static_cast<int>(id);
        if (pendingCount[i] > 0 && now - pendingAt[i] > PENDING_MAX_AGE) pendingCount[i] = 0;
        const int fresh = freshCount(id, ev);
        const int n = fresh + pendingCount[i];
        if (n <= 0) continue;
        if (fresh > 0) pendingAt[i] = now; // fresh pressure re-arms the expiry window
        if (onsets >= MAX_ONSETS_PER_FRAME || now - lastOnsetAt[i] < CUES[i].minInterval) {
            pendingCount[i] = n; // defer: coalesces with the next frames' events
            continue;
        }
        float pitch = static_cast<float>(jitter(0.94, 1.06));
        if (id == Id::BlockBreak) {
            // Breaks ride a rising-pitch streak within the volley (capped at +50%) + a little jitter.
            pitch = static_cast<float>(std::min(1.5, 1.0 + 0.045 * breakStreak++) * jitter(0.98, 1.04));
        }
        playVoiced(id, pitch, CUES[i].gain * densityBoost(n));
        pendingCount[i] = 0;
        lastOnsetAt[i] = now;
        ++onsets;
    }
}

void applyVolume(const Config& cfg) {
    if (!audioReady) return;
    const int v = std::clamp(cfg.soundVolume, 0, 100);
    SetMasterVolume(cfg.soundEnabled ? static_cast<float>(v) / 100.0f : 0.0f);
}

} // namespace sound
