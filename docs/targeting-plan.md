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
`Load(name)` reads a named record (type `0xED5F16B8`) from the level's group
(`0x970C0(crc)`); `GetTypeThought(type, n)` / `GetTagThought(tag, n)` look up the key in
the store at `[0x265CB0]` (types `+0`, tags `+4`) through `0x97200` and return two
strings. The record (`web/assets/src/thoughts.ts`): a types table and a tags table,
each slot `{key CRC, options, number map}`; options are a count, then pairs (cue CRC,
line CRC). On the farm: 18 types, 3 tags; the cow's type has 4 options on one cue.

**The scan** is native: the component's message handler `0xA1AF0`, message `0x9E7EDF34`.
It tries a tag thought for the target (`0x10E420` on `[0x286774]`, then `0x973C0`),
else the type thought keyed by the type record's `+0x08` (`0x97380`), and keeps the key
at `+0x108` (type) / `+0x10C` (tag) -- what `mission.GetLastTypeThought` reads (through
`0x738C0`). The cue goes through the cue pick (`0xD1870` finds the cue in
`[0x24B87C]`, `0xD17F0` picks its sound); the line CRC is copied beside the target's id
(`+0x104` / `+0x100`) for the box the HUD shows below the player. **The line CRC is a
key of the startup string table** (164 of the farm's 169 lines are there).

**Which sound or thought.** The thought lookup `0x97200` keeps a play state per key
`{played mask, count, last, -, key}` (made on first use) and picks with `0x96CF0`: at
random (the shared generator `0xD4290` at `0x278A58`) among entries not yet played;
once all are, only the last stays marked, so none repeats back to back. A cue picks its
sound by the mode in its `+0x0B` low bits (`0xD17F0`): 0 at random, 1 in order, 2 the
same no-repeat pick, 3 the first.

## Steps

1. [x] Find the component, its config, the candidate source, the filter.
2. [x] Readable C for the filter `0xA0120`: 70,338 calls, 0 mismatches, `farm_scan_cows`
   300 s; negative control 36,708/36,708 flagged. Paths not seen on the farm: null
   object, owner refusal, kind flag, top edge, yaw below the band, the vertical band,
   line of sight failing.
3. [x] The thoughts record (`assets/src/thoughts.ts`), the lookup, the scan's handler
   and what it keeps (above).
4. [x] TS `web/headless/src/targeting.ts`: the filter's tests and `0xA0AB0`'s on-screen
   score as geometry (plain floating point), the lock with its grace time; tests.
   Not modelled: line of sight, parameter set B, the facing-scored list and the
   movement states that prefer it, the right-stick flick (`0xA0800`), tag thoughts.
5. [x] TS thoughts and picks: `web/headless/src/pick.ts` (the generator, the no-repeat
   pick, the cue pick); `ThoughtPicker`; the page's audio picks a cue's sound by its mode.
6. [x] `web/render/src/lock.ts`: targetable placed objects (type `+0x14` bit 0, while
   shown), a ring of our own (grey / blue locked / red scanning), LT locks, A while
   locked scans: a line from the head, the thought's cue, its line in a plain box from
   the string table, and `mission.GetLastTypeThought` set (the farm's tutorial
   objective completes). No lock or scan while a popup or loading screen has the GUI's
   focus. Checked in the page: the target picked by the cows is the object at the
   game's own target position.
7. [~] Readable C, all shadow-verified on `farm_scan_cows` 300 s with negative controls
   and on-runs: `0x96CF0` pick_unplayed (245 calls), `0xD17F0` cue_pick (204),
   `0x97200` thought_lookup (753; first uses run the original alone: heap insert),
   `0xA04E0` candidates_sort (10,101). **Next: `0xA0AB0`** itself (568 instructions,
   x87, the lists' allocation: check with `DAH_READABLE=on`), then `0xA72E0` (the
   candidate query) and `0xA0800` (the flick; not reached on the routes).
