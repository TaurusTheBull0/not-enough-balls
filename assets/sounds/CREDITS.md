# Sound credits

All sound effects are from [Kenney.nl](https://kenney.nl) asset packs, licensed
**Creative Commons Zero (CC0)**: free for any use, no attribution required. Credit given anyway.

Processed with ffmpeg: mono, 44.1 kHz, head-silence trimmed, peak-normalized to -3 dBFS, Vorbis q4.
Relative loudness between cues is set in code (the gain table in `src/sound.cpp`), not in the files.

| Game file | Source pack | Original file |
| --- | --- | --- |
| `ui_click.ogg` | UI Audio | `click1.ogg` |
| `spawn.ogg` | Casino Audio | `card-slide-2.ogg` (sped 1.15x, trimmed 0.28 s, lowpass 6.5 kHz) |
| `block_hit.ogg` | Impact Sounds | `impactWood_light_000.ogg` |
| `block_break.ogg` | Impact Sounds | `impactSoft_heavy_001.ogg` (trimmed to 0.5 s + fade) |
| `wall.ogg` | Impact Sounds | `impactSoft_medium_001.ogg` |
| `land.ogg` | Impact Sounds | `impactPunch_heavy_002.ogg` (pitched 0.9x, lowpass 1.8 kHz, trimmed 0.42 s) |

Pack pages: [Impact Sounds](https://kenney.nl/assets/impact-sounds),
[UI Audio](https://kenney.nl/assets/ui-audio), [Casino Audio](https://kenney.nl/assets/casino-audio).

There are no musical cues, by design: every cue is non-tonal foley plus the UI click. When replacing
one, avoid anything with pitch or melody.
