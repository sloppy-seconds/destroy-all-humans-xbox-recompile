# Targeting and mind reading: the lock (LT) and the scan (LT+A)

Goal: in `web/render` with the headless engine, LT locks onto what the game would lock
onto (a cow, on the farm) and LT+A reads its mind as the game does. Every routine ported
to TS also gets readable C, shadow-verified where the harness allows.

Ground truth comes from `farm_scan_cows.txt` with the unlock and placement chunks
(`DAH_LUA_EVAL`, see the route's header), on a scratch copy of the saves
(`DAH_SAVE_DIR`). `DAH_LUA_EVAL` and `DAH_LUA_TRACE` work together since `3020cd3`.

## What the game does (established)

**The component.** The player character's `+0x138` is a targeting component (vtable
`0x22F7D8`). Its fields:

| offset | what |
|---|---|
| `+0x38` | the character's pose object (`0x82550`: at rest) |
| `+0x3C` | the character; its `+0x18` sub-object's vtable `+0` gives its position |
| `+0x40` | the line-of-sight helper (`0xA77F0(obj)`) |
| `+0x58` | the owner: vtable `+0x78` "may target", `+0x64`/`+0x68` told of a new or cleared target; its `+0x10` is the **config** |
| `+0x100`, `+0x104` | the view's yaw and pitch, from the camera's forward vector |
| `+0x108` | the **selected** target, a TargetRef `{x, y, z, radius, id}` (0x14 bytes; `0xA6F60` resolves it, `0xA7050` sets it, `0xA6F50` tests it, `0xA6F70` clears it) |
| `+0x11C` | the **current** target (what psychokinesis acts on), a TargetRef |
| `+0x1A4`, `+0x1A8` | when the target was set; when it was lost from sight (the grace timer) |
| `+0x1BC` | lock mode (`0x9FFF0` sets it) |
| `+0x1E0`, `+0x1EC` | two candidate lists, entries `{f, score, f, object}`: on screen, and by the character's facing |

**The config** (component `+0x58` -> `+0x10`) has two parameter sets, A at `+0xDC` and
B at `+0x124` (B used when enabled and the candidate's flags (vtable `+0x38`) have
`0x18`). On the farm, set A: range 16 (`+0x108`), eye pulled back 2 (`+0x114`), yaw
band -25..25 degrees, pitch band -15..40 degrees, facing-score weights 0.3/0.7
(`+0x118`/`+0x11C`), grace time `+0x17C`. Query mask `+0xD8` = `0x0C000166`.

**Per frame** (`0xA0AB0`): candidates from the world's spatial index around the player
(`0xA72E0`: within radius 16 of the player + 0.5 up, minus each object's radius; vtable
`+0x40` "targetable"); each tested by `0xA0120` (the filter, below); survivors scored:
* on screen (`+0x1E0`): `0.25 * (1 - dist/16) + 0.75 * ((1 - |sx - W/2|/(W/2)) + (1 - |sy - 0.33 H|/...))/2`;
* by facing (`+0x1EC`, only candidates already seen): `0.3 * (1 - |yaw|/25deg) + 0.7 * (1 - dist/16)`.
Lists sorted (`0xA04E0`); the movement state (`0x817C0`, states 0x1E-0x21 and 0x23) picks
which list's best becomes the selection (`0x9FF70`); the current target `+0x11C` is the
best on screen. With a lock mode set, the selected target is kept while in range
(`+0x108` + `+0x110`) and in sight, with a grace time once out of sight. A right-stick
flick (`+0x1B4`, thresholds `+0xCC`/`+0xD0`/`+0xD4`) switches to the best candidate on that
side (`0xA0800`).

**The filter** `0xA0120` -- readable C `targeting.c`, **shadow-verified**: owner's
test; range from an eye pulled back along the view; in front after turning by -yaw;
the kind's targetable flag; on screen inside a 5% margin; yaw in the set's band; the
height span (centre to centre + radius) meeting the pitch band; line of sight (skipped
when the caller's "visible" byte is set).

**Which objects** (matched by position against `assets/src/objects.ts`): placed objects
whose **type record's `+0x14` has bit 0 set**, and that are live (no layer, or their
layer started). Type word `+0` is the class CRC: `6051e88e` creatures (cows, radius
about 2; smaller animals 0.59), `ee2c62af` a vehicle-sized class, `3b4d0ed1` props
(only those with `+0x14 = 3`). Runtime objects are heap objects (the targetable part is
at `+0xBC` of the class; constructors `0x16F88`/`0x188D0`, `0x8C2B0`/`0x8D230`).

**What the scan looks like.** LT shows a round marker on the target and the action
list (Scan on A). A while locked: the marker turns red, a short beam runs from the
player's head to the target, and a thought plays (one `sound.Play`, then
`sound.IsPlaying` polls). Over in under 4 s.

**Thoughts.** A script module `thoughts` (registered by `0x97560`, dispatcher `0x97400`):
`Load(name)` reads a named record from the level's group (`0x970C0(crc)`);
`GetTypeThought(type, n)` / `GetTagThought(tag, n)` look up `(crc, n)` in the store at
`[0x265CB0]` (types `+0`, tags `+4`) through `0x97200` and return two strings.

## Steps

1. [x] Find the component, its config, the candidate source, the filter.
2. [x] Readable C for the filter `0xA0120`: 70,338 calls, 0 mismatches, `farm_scan_cows`
   300 s; negative control 36,708/36,708 flagged. Paths not seen on the farm: null
   object, owner refusal, kind flag, top edge, yaw below the band, the vertical band,
   line of sight failing.
3. [ ] The thoughts record format (`0x970C0`), the lookup (`0x97200`), and how the scan
   picks the type and plays the line (the native scan: find it from the beam or from
   the thought lookup's callers).
4. [ ] TS `web/headless/src/targeting.ts`: the filter and the scoring/selection, from
   placed objects (bit 0, live) and the camera; tests from the probe's frames.
5. [ ] TS thoughts: load the record, look up a type's thought, play the sound and show
   the line.
6. [ ] `web/render`: LT (held) locks, a marker on the target (our own drawing, not the
   game's art), LT+A scans: the beam, the thought.
7. [ ] Readable C for what step 4/5 port beyond the filter (`0xA0AB0` with lists and
   allocation: checked with `DAH_READABLE=on`; `0x97200`).
