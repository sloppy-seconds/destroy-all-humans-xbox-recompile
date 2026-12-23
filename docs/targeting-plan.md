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

## The runtime sequence (probed on `farm_scan_cows`, game clock 30 Hz)

Logged by wrapping the routines below (route loop, game clock, arguments):

| loop | event |
|---|---|
| 3896 | LT pressed. From 3897, input sub-id `0x92389A8B` every frame while held: `0x9D440` makes the **lock ability** (vtable `0x22F478`) the targeting component's owner (`+0x58`) and copies its line-of-sight range (config `+0x180` -> LOS `+0x28`). |
| 3897-3942 | The lock waits: `0x9A6C0` begins targeting only when the body's height over the ground (`[char+0x130]+0x20`) is at most 0.3 (`0x225C40`); otherwise the ability's state machine goes to `0xD08C8E0B`. Here the player was in a jump (body states 150-190) from the A press at 3888. |
| 3943 | Landed (body state back to 20): `0x9A6C0` -> `0x97C90` begin targeting: owner `+0x34` = 1 (config `+0xC5` or `+0xC8` by a camera flag), mode request 1 (config `+0xB9`; `+0xBA` gives 2) -> mode 3 (`0x9FFF0`: 1 becomes 3, 4 or 5 by config `+0xBB`/`+0xBC`); the ability's state becomes `0x12067E39`. |
| 4196 | A pressed while locked: input `0x998414B8`; the **scan ability** (vtable `0x22F9E0`) begins targeting (mode request 2) and enters its first state (handler `0xA16C0`): messages enter `0x9E7EDF34`, then update `0xBDF7C019` with dt each frame. |
| 4204 | A released: input `0x37D3BB78`. |
| 4212 | After 15 frames (0.5 s) the first state exits (`0x37EC8C25`) and the scan state (handler `0xA1AF0`) enters: the thought lookup, the voice, the beam; mode request 0 (`0x97D70`), then the update's tail requests 2 again next frame. |
| 4243 | After 30 frames (1.0 s) the scan ends: `0x98050` ends targeting (mode 0); LT still held, the lock ability begins again at once (mode 3). |

The scan's state handlers are installed by a static table at `0x24A888` (written at
`0x1AE7A0`): `0xA1A90`, `0xA16C0`, `0xA1AF0`, `0xA1850`. Input sub-ids handled by the
targeting component (`0x9ECF0`): `0x2FC1CD5D` / `0x2B00D0EA` the right stick into
`+0x1B4` / `+0x1B8`; `0xD0FD9F42` / `0xFBC87C3E` request mode 1 / 0 and set / clear
`+0x1C0`; others queue actions on the ability slots `+0x4C` / `+0x50` / `+0x54`.

Select (`0x9FF70`): if not already selected, unhighlight the old one (vt+0x18(0)), set
`+0x108`, `+0x1A4` = now, `+0x1A8` = 0, `+0x1AC` = 1, highlight (vt+0x18(1)), tell the
owner (vt+0x64). Clear (`0x9FED0`): unhighlight, tell the owner (vt+0x68), id `+0x118`
= -1, timers and flags `+0x1A4..+0x1B8` reset, `+0x1AD` = (config `+0x178` > 0).

## Steps

1. [x] Find the component, its config, the candidate source, the filter.
2. [x] Readable C for the filter `0xA0120`: 70,338 calls, 0 mismatches, `farm_scan_cows`
   300 s; negative control 36,708/36,708 flagged. Paths not seen on the farm: null
   object, owner refusal, kind flag, top edge, yaw below the band, the vertical band,
   line of sight failing.
3. [x] The thoughts record (`assets/src/thoughts.ts`), the lookup, the scan's handler
   and what it keeps (above).
4. [x] TS `web/headless/src/targeting.ts`, **ported from the readable C** (it replaces a
   geometric approximation that was written before the C and did not match the game):
   the update `0xA0AB0`, set_mode / select / clear, the filter `0xA0120`, the sort
   `0xA04E0`, the query's own test `0xA72E0`, the projection `0xE1660`, and the fast
   maths in `fastmath.ts` (table cosine and sine, arccos, the angle of a 2-vector, the
   vector helpers; every step rounded to a float as the x87 at single precision does).
   The tables are built the way the game builds them (`0xD4390`) and match its 97
   entries bit for bit. The configs are read from the disc: the lock's type record
   (name CRC `0x711032DF`) and the scan's (`0x98FBC022`). Checked by
   `web/headless/tools/lockon-replay.ts` on a trace of the game (`DAH_LOCKON_TRACE`,
   predict mode): `farm_scan_cows` 300 s, 7,403 frames, 20,548 list entries, 5,123
   frames with a selection, 1,845 locked: **0 mismatches** in every field and list
   entry; a one-ulp change to the aim point (negative control) gives 1,468.
   Not ported: the flick `0xA0800` (not reached on the route; the flag is set and
   `notify.flick` called where the game calls it).
5. [x] TS thoughts and picks: `web/headless/src/pick.ts` (the generator, the no-repeat
   pick, the cue pick); `ThoughtPicker`; the page's audio picks a cue's sound by its mode.
6. [x] `web/render/src/lock.ts` drives the port. It gives the game's inputs from the
   page: the camera as the game's (its backward axis `+0x60`, confirmed on the trace:
   the character lies against it in 149 of 149 sampled frames; a viewport matrix with
   view x left, y up, z ahead), targetable placed objects (type `+0x14` bit 0, while
   shown), the body's facing and its height over the ground. Checked in the page (the
   Playwright driver): LT locks (mode 3), LT+A reads and voices a thought, a second scan
   picks another, the farm's objectives complete. Our own ring (grey / blue locked /
   red scanning), beam and text box.
   **The page's stated gaps** (inputs, not the port): line of sight (no collision
   world: always in sight); an object's radius (the game's `+0x6C`, computed at run
   time and not found on the disc yet: the page uses half its model box's diagonal;
   the TargetRef's 0.8 of it is the game's); the order of the world's sphere query
   (ties only); the movement state (never one of the facing states on the route); and
   the abilities around the update, which run as probed above (LT waits for the body
   within 0.3 of the ground; the scan's 0.5 s and 1.0 s states), not yet ported.
7. [x] Readable C, all verified on `farm_scan_cows` 300 s with negative controls and
   on-runs: `0x96CF0` pick_unplayed (245 calls), `0xD17F0` cue_pick (204), `0x97200`
   thought_lookup (753; first uses run the original alone: heap insert), `0xA04E0`
   candidates_sort (10,101), `0xA0AB0` the update with `0x9FFF0` / `0x9FF70` /
   `0x9FED0` (predict-checked: 7,200 frames, 19,740 list entries, 0 mismatches; a
   one-ulp score change is caught; on-run: the same cow locked and scanned).
8. [x] The abilities around the update, in readable C (`src/readable/powers.c`) and
   then TS (`web/headless/src/powers.ts`, used by `web/render/src/lock.ts`): the state
   machine every ability and effect runs (`0x4F6B0` request, `0x991A0` tick), begin and
   end targeting (`0x97C90`, `0x98050`, `0x97D70`), the lock (`0x9A6C0`, `0x9A760`) and
   the scan (`0xA19F0`, `0x99120`, `0x98FA0`, `0xA1A30`, `0xA3C90`). Verified on
   `farm_scan_cows`, 200 s: with all twelve readable, the state changes logged by
   `DAH_POWERS_LOG` are the original's (24 of 24 from loop 3900: lock, scan and both
   effects); `0x4F6B0` also in the shadow harness (105 calls, 0 mismatches); a broken
   counter (`DAH_POWERS_BREAK`) loses the read and 7 changes.
   The scan's timing, as read: the windup's counter is the target type's `+0x508`
   (the farm's cows: 1); a pulse (an effect whose tween runs at the rate of the record
   named by config `+0x1EC`: 2, so 15 frames) takes config `+0x1E0` off it; A held
   fires another pulse every config `+0x1E4` s, a tap fires one at once, the release
   stops them; at zero the read, whose beam runs at the rate of config `+0x244`'s
   record (1: 30 frames); one update after it the scan ends and the lock begins again.
   The TS test replays the route's pad and gets the game's loops for every change.

## Follow-ups: where the page still differs from the game

**Superseded by `docs/mind-read-fidelity-plan.md`**: no input may be made up; every one
below, and the assumptions in `web/headless/src/powers.ts`, is listed there with the
game code that produces it and the order to port it.

Each is an input the page gives the ported update (`web/render/src/lock.ts`), not the
port itself. Close one by porting the game's side (readable C, verified, then TS) or by
giving the page the real data; then remove its line from the gaps list in `lock.ts`.

- [ ] **Line of sight** (`0xA77F0`, called with the component's `+0x40`). The page has
  no collision world and answers "in sight" for everything. It matters: in the 300 s
  trace, some candidates were out of sight in 6,114 of 7,403 frames. Read: the eye
  (`+0x68`) is copied to `+0xB4`; closer than the float at `0x230174` to the object's
  position (vtable `+0x1C`) is in sight at once; otherwise a ray from the eye to the
  object goes through the collision world (the object at `+0x14`: vtable `+0x60`, `+0x18`,
  then `0x9D4B0`, `0x16950`, the cast `0x1242E0`), and a hit (`0xA74D0` keeps it at
  `+0xD0`) on anything other than the target (`+0x88`, resolved by `0xA6F60`) means out of
  sight. Next: the collision data on the disc (what `0x1242E0` walks), then the cast.
- [ ] **An object's radius** (`+0x6C`; vtable `+0x28` returns it, `+0x2C` returns 0.8 of
  it via `0x225DCC`). The page uses half its model box's diagonal. Found so far
  (`farm_scan_cows`, 160 s, `obj` now in `DAH_LOCKON_TRACE`): constant per object from
  its first traced frame; differs between cows of one type (1.96, 2.09, 2.62) whose
  placement scale is 1, so it is not the type's value times the placement's scale. Not
  written by any of the 163 functions with a direct `fst`/`fstp`/`mov` to `[reg+0x6C]`,
  nor through `memmove_000B9BE0` / `memmove_00139DE0` (each wrapped, a change of the
  scanned cow's word checked around every call: no hit). `RECOMP_WATCH` arms but reports
  no write here, not even a known one (the lock's state word at `0x82E6A21C`, which
  changes at loop 3943), at the `0x8xxxxxxx` address or its 64 MB alias. Next: wrap the
  object's construction path (the spawn at loop 3600) and test the word after each call.
- [x] **The abilities around the update**: ported (step 8). What the page still
  answers for them: every target is a creature (kind `0x54473A6E`) whose own machine
  does not refuse (`+0xBC` vtable `+0x48`); the energy meter (character `+0x370`,
  changed by config `+0x1E8` through `0x59560`) is full; LT's release ends the owner,
  not forced, and the lock begins again after a scan while LT is held (the game's
  route is the input handler `0x9ECF0` and the lock's `+0x9C`, not read); A on a
  target that is not a creature keeps the lock (the game hands over and the scan
  fails to begin; what gives the component back is not read).
- [ ] **The right-stick flick** `0xA0800`: not ported. The update sets the flag and
  calls `notify.flick` where the game calls it; the page never pushes the stick there.
  Read: for each candidate in the list but the current target, `0xA0120` (the candidate
  test, with the flick's arguments) must pass; then the angle from the current target
  to it (`0xD4680`, `0x10EE10`), on the side the stick points to, within the owner
  config's `+0x188` (1.396 rad on the farm, both configs) and compared with the
  run-time float at `0x24A7B8`; the smallest wins and is selected (`0x9FF70`, the ref at
  `+0x11C` by `0xA7050`). Route `tools/routes/farm_scan_flick.txt` (LT held, nine right-
  stick flicks; trace 200 s): the flag set on every flick, the stub's result matched the
  game on all 4,694 frames, because no flick switched targets there (up to nine valid
  candidates each time). Next: a route where a flick switches (another target within 80°
  on the flicked side), then readable C, a predict check over the switches, then TS.
- [ ] **The movement state** (`0x817C0`): the page passes 0. Only states `0x1E`-`0x21`
  and `0x23` change the pick (the facing list's best); none occurred on the route.
  Needs the player's movement states in the headless engine, or proof the page never
  enters them.
- [ ] **The order of the world's sphere query** (`0x1104A0`): the page lists objects in
  its own order. It decides only ties between equal scores, but is not the game's.
- [ ] **The pose test** (`0x82550`, the component's `+0x38`): the page passes false. It was
  false in every traced frame; when true, the filter skips the half-unit eye lift and
  set_mode takes the request as given.
