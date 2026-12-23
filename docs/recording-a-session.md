# Recording a play session

How to capture a human session so the input, the animation trace, and the
pictures are all the *same* run and joinable afterwards. This exists because a
record-then-replay analysis produced a confident wrong answer (see "Why live"
below).

## One command

```sh
tools/record_session.sh [name]        # -> /var/tmp/dah-rec/<name>/
```

Everything captures live, in one process, on one clock:

| file | contents | clock |
|---|---|---|
| `input.txt` | route file: `<loops> <buttons> [lx ly rx ry]`, run-length | polls (the title's frame counter) |
| `scene.txt` | scene trace: `P` clip starts, `Q` pair requests, `N` per-channel starts, `T` route markers, `M` visibility | flips (same counter) |
| `shots/shotN.png` | screenshot at second N (cap 500 s, `SHOT_MAX` in `src/dah_gpu_sdl3.c`) | wall seconds |
| `run.log` | game stderr | — |

Before starting, tell the player: **keep the right stick still unless camera
movement is the subject** — Sunshine virtual pads jitter and every jitter is a
recorded step.

## Analysing afterwards

Calibrate once: `fps = total loops / shot count` (both tools print it).

```sh
node tools/session-map.mjs   <dir>   # button windows -> loop range -> seconds
node tools/session-clips.mjs <dir>   # Q pair requests -> caller -> seconds
```

A pair whose seconds coincide with a button window is that action's animation.
Verified mapping from the 2026-12-15 session (`/var/tmp/dah-gp/live`):

| action | pair | handler |
|---|---|---|
| mind read (cortex beam) | `26C57B6A+BA8419BA` | `00055CD0` |
| PK lift/hold | `5AA229D5+C6E34B05` | `000556D8` |
| PK push/throw | `B7AB4C1F+2BEA2ECF` | `000556D8` |
| zap gun fire | `C5351961+DA80672E` | `00052FC7` |
| zap gun lower | `A0D79A8C+3C96F85C` | `00053207` |
| weapon ready/aim | `6B6B470D+F72A25DD` | idle handlers |
| brain extraction | `5A571652+C6167482` +3 more | `00054xxx` cluster |

To see the session itself, montage the shots (51 per sheet keeps labels legible):

```sh
cd <dir>/shots && list=$(ls shot*.png | sed 's/shot//;s/\.png//' | sort -n |
  awk '$1>=1 && $1<=51 {printf "shot%s.png ", $1}')
montage $list -tile 9x6 -geometry 213x160+1+1 -label '%f' /var/tmp/sheet0.png
```

## Replaying it on the page

The render page can replay the session's clip timeline on the real skeleton, next
to the game's own screenshot for that second — the validation loop:

```sh
node tools/session-timeline.mjs <dir>          # reduces scene.txt to timeline.json
DAH_DISC=../../game_files npm run dev          # in web/render; DAH_SESSION defaults to /var/tmp/dah-rec
# open  http://localhost:5173/?session=<name>&engine=1  and load the level the session was played in
```

`engine=1` is needed: the player figure is built only when the headless engine starts
the level (without it the page loads the level and the session clock, and nothing plays).

**The jetpack.** `session-timeline.mjs` also writes `jetpack`: every `C` line (clip_start)
on the jetpack prop's animator - found from the `P` lines whose owner is its Lod
`5DC7746C` - with clip, channel and start fraction, and the spans of flips in which
the game drew that Lod (`L` lines). The page puts the prop on Crypto's node `3B3D89AF`
through `attachFollow` (0x1095C0) and replays those starts (`web/render/src/sessionJetpack.ts`).
The trace has no hook on the channel rate (0x4F4C0): the Active clip's rate is the
type record's (duration x `+0x26C`), as `sessionJetpack.ts` says. In `live` (2026-12-15)
the jetpack is used twice: flips 2359-2587 and 6920-7014 (72-79 s, 212-215 s); the
fold `267D4D75` starts 23 flips before the last draw.

The page restarts each pair exactly where the game asserted it (every `Q` line),
shows the shot for the current second top-right, and the scrubber walks the
session. What the comparison measures: whether a held pair loops or holds its
final pose, whether clip phase runs on wall-clock seconds or one key frame per
game frame, and root motion (the clips never move the root bone — verified — so
any drift between our character and the shot's is the code's doing, not the
clip's).

## Why live, and when replay is still right

**The game is not deterministic across runs.** Same route file, same save: a
replay drifts — camera, AI, physics, and whether an action happens at all. A
replay of a session where the zap gun visibly fired showed *no beam and no
weapon clips*, because the replayed state never let it fire; the replay-based
conclusion "weapon fire starts no clips" was wrong, and the live trace showed
the fire pair on every trigger press.

So:

- **"What did the player cause?"** (which action plays which clip, does ability
  X use the pair system) — **trace the live session.** Always.
- **"Which input window did this clip start in?"** on a long route — replay is
  still the right tool, because the `T` route markers only exist in a replay
  and window assignment needs them (issue 039). Accept the drift; use it for
  timing, not for causation.

## Gotchas

- `DAH_SHOT_AT` takes a comma list of seconds, capped at `SHOT_MAX` (512).
- The trace file is large (~100 MB per 2 k flips): stream it, never `readFileSync`.
- `Q` lines are per-frame *assertions* of the active pair, not discrete starts:
  a held PK pose asserts 358 times; a tapped action a few. `N` lines with ret
  `00057C32`/`00057C70` are the player's actual per-channel starts.
- Sunshine exposes one virtual pad per session and SDL assigns port 0 to
  whichever enumerated first — the game now follows the pad that moves
  (`src/recomp_manual.c`), but a stale pad on the machine is worth knowing about.
