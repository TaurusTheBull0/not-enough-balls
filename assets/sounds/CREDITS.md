# Sound credits

All sound effects are from [Kenney.nl](https://kenney.nl) asset packs, licensed
**Creative Commons Zero (CC0)** — free for any use, no attribution required
(credit given anyway, because Kenney is great).

Processed with ffmpeg: mono, 44.1 kHz, head-silence trimmed, peak-normalized to
−3 dBFS, Vorbis q4. Relative loudness between cues is set in code
(`src/sound.cpp` gain table), not in the files.

| Game file | Source pack | Original file |
| --- | --- | --- |
| `ui_click.ogg` | UI Audio | `click1.ogg` |
| `spawn.ogg` | Casino Audio | `card-slide-2.ogg` (sped 1.15×, trimmed 0.28 s, lowpass 6.5 kHz — a soft friction "flick", deliberately a different sound class from the impact taps) |
| `block_hit.ogg` | Impact Sounds | `impactWood_light_000.ogg` |
| `block_break.ogg` | Impact Sounds | `impactSoft_heavy_001.ogg` (trimmed to 0.5 s + fade) |
| `wall.ogg` | Impact Sounds | `impactSoft_medium_001.ogg` |
| `land.ogg` | Impact Sounds | `impactPunch_heavy_002.ogg` (pitched 0.9×, lowpass 1.8 kHz, trimmed 0.42 s — a dark round whump; the earlier plank knock read as pointed/piercing) |

**No musical cues anywhere, by design.** Volley start (pluck), the round-end row
shift (whoosh), game over, and new-best (both pizzicato jingles) were all cut on
player feedback — "silly little tunes". Everything that remains is non-tonal
foley plus the UI click; if replacing a cue, avoid anything with pitch or melody.

Pack pages: [Impact Sounds](https://kenney.nl/assets/impact-sounds) ·
[UI Audio](https://kenney.nl/assets/ui-audio) ·
[Casino Audio](https://kenney.nl/assets/casino-audio)

## Swapping the style

The current set is the "soft & minimal" direction. Good CC0 alternates from the
same packs (re-run the same ffmpeg processing):

- **Retro / 8-bit:** Kenney *Digital Audio* pack — `tone1`/`pepSound3` (hit) —
  though note the no-tunes rule above before going tonal.
- **Punchy:** Impact Sounds `impactPunch_medium_*` (hit),
  `impactGlass_heavy_*`/`impactPlate_medium_*` (break), `impactWood_heavy_*` (land).
