<!--
ARCHIVE. Finished handover snapshots, newest first. Nothing here is current.

The live file is docs/HANDOFF.md: current state plus pointers. Snapshots move here
when they stop being current (AGENTS.md rule 14). Read the live file first; come
here only for how something was decided or what was already ruled out.
-->

# Status (2026-12-13, handover): phase A, step 1 in progress. Start here

**Read this section first.** Branch `feat/typescript`. The previous agent stopped here
because the weekly limit was near. The tree is clean: no probe in
`registry.c`/`CMakeLists.txt`.

**The rule:** AGENTS.md rule 13. The user's words: "we can't make stuff up, its either
the original game behavior that's translated to both readable C and TS, or we stop and
come up with a plan to do so".

**What the user asked for next:** phase A of `docs/mind-read-fidelity-plan.md`, all
four steps in order (subagents allowed where they make sense):
1. find what reads A;
2. find why LT+A and menus don't jump;
3. readable C, verified;
4. TS, removing the page's direct jump (the bug the user reported: A jumps under LT+A
   and in menus).

The plan's section **"Phase A, what the code says"** has everything found so far,
including the correction (the jump message is most likely an animation event key, so
A is read by whatever starts that clip), the steps with addresses, and **"How to
probe"**.

**Tools committed for this:**
- `tools/farm_run.sh OUT ROUTE SECS [ENV=VAL...]`: a farm run on a scratch copy of the
  saves, with the eval chunks in `/var/tmp/dah-eval/` (game-derived, never commit
  them). It prints the `Warning:` count; treat any as blocking.
- `tools/fdis_va.py LO HI REGEX`: regex over the disassembly, one function at a time
  (e.g. `'0x96ae7ac4'`, `'call +0x4f7a0$'`).
- `tools/xref_va.py VA`: finds where an address is stored in data (vtables, tables).
- `tools/disasm_va.py VA --bytes N` (existing).
- `tools/routine_record1.py VA name file convention summary state calls route
  window`: records one verified routine. Use it instead of `routine_plan --write`,
  which clobbers other entries.
- `DAH_COVERAGE=<file>`: a with/without-the-press diff of it names what only the
  button causes.

**Routes:** `tools/routes/farm_jetpack.txt` (on-foot A presses from line 26; jump
press at loop 3046) and `farm_scan_cows.txt` (LT with A tapped and held).

**Steps 1 and 3 of the previous request are done** (below). Phase A is read but not
ported.

# Status (2026-12-13, end): health/weapon from the disc; phase A read; system plans

**Read this section first.** Branch `feat/typescript`.

- **Step 1 done** (`6516ee8`): health comes from the player character record (readable C
  `pool_from_range` `0x10E9E0`, shadow-verified 409 calls / 0 mismatches at 200 s);
  weapon rates from the weapon record; no defaults (no record, no character). Left
  items are in `docs/guess-audit.md`'s health/weapon rows (RNG seed, fall spread draw,
  regeneration's readable C, `START_FRAMES` vs record `+0x6C`).
- **Step 2, phase A: read, not ported** (`docs/mind-read-fidelity-plan.md`, "Phase A,
  what the code says"): the frame's message order and dt, the pad's event path, and the
  jump as message `0x96AE7AC4` posted by the movement object's own data-driven graph.
  Next: the graph node that reads A, then what LT and menus do to it. The page's
  direct jump stays listed as invented until then.
- **Step 3 done**: `docs/engine-systems-plan.md` (character, camera, spawning, cinematic
  player, audio), each with what is known, the reading order, verification and data.
- Temporary probes used are in the scratchpad only; the tree's registry/CMake are clean.

# Status (2026-12-13, latest): the lock and the scan abilities are ported; PK started

**Read this section first.** Branch `feat/typescript`.

- **Rule (user, 2026-12-13): no made-up inputs.** The page's mind read runs the game's
  ported update on invented inputs, and `powers.ts` has assumptions of its own; all are
  listed in `docs/mind-read-fidelity-plan.md`, which is the plan from here. Nothing gets
  a placeholder: port the producer, or stop and plan.

- `docs/targeting-plan.md`: steps 1-8 done. Step 8 ported the abilities that own the
  lock: readable C `src/readable/powers.c` (12 routines; `DAH_POWERS_LOG=1` prints every
  state change and the lock's slot abilities, `DAH_POWERS_BREAK=1` is the negative
  control), TS `web/headless/src/powers.ts` (test replays `farm_scan_cows`' pad and gets
  the game's loops), used by `web/render/src/lock.ts` with the timing read from the disc.
- Follow-ups there, each with what was found and the next step: line of sight (a ray
  through the collision world; needs the disc's collision data), the object radius
  (per instance, set at spawn; its writer not found yet, and `RECOMP_WATCH` caught no
  write at these heap addresses, not even a known one), the flick (read; the new route
  `farm_scan_flick.txt` flicks but never switches targets), and three that need systems
  the page does not have (movement state, the sphere query's order, the pose test).
- `docs/pk-plan.md`: psychokinesis is the lock's slot 3 (vtable `0x0022FF50`), a class of
  its own; what is established and four steps.

# Status (2026-12-13): the lock is the game's own, ported exactly

**Read this section first.** Branch `feat/typescript`. Plan and findings:
`docs/targeting-plan.md` (steps 1-7 done, 8 next).

- The targeting in TS (`web/headless/src/targeting.ts`, `fastmath.ts`) is now ported
  from the readable C (`src/readable/lockon.c`, `targeting.c`, `vecmath.c`), in single
  precision, configs read from the disc's type records. It replaced a geometric version
  that had been written without the C and did not match the game.
- Checking it: `cd web/headless && node tools/lockon-replay.ts <trace>`. The trace:
  `DAH_READABLE=on DAH_READABLE_ONLY=0xA0AB0,0x9FFF0,0x9FF70,0x9FED0
  DAH_LOCKON_PREDICT=1 DAH_LOCKON_TRACE=<file>` on a farm run (runtime state only;
  keep it out of the repo). 300 s of `farm_scan_cows`: 7,403 frames, 0 mismatches.
  `DAH_LOCKON_DUMP=1` prints the targeting configs the game uses.
- The page (`render/src/lock.ts`) feeds the port the page's camera, objects, facing and
  height. Its stated gaps are inputs: line of sight, an object's radius (`+0x6C`), and
  the abilities around the update (LT's ground check, the scan's 0.5 s / 1.0 s states),
  which run as probed, not yet as ported. Step 8 of the plan ports them.
  Every gap is a checkbox under "Follow-ups" in `docs/targeting-plan.md`.
- Driving the page: `?engine=1`, two A presses past the loading screens, then
  `dahTeleport(945, 530, 11)` puts the stand-in by the cows; A dismisses the tutorial
  popup; LT is key 1, A is Z. `globalThis.dahLock` is the lock view for test drivers.
- The thought name for a scripts-side eval loop lives only in `/var/tmp/dah-eval/`
  (`thought_loop.lua`), never in the repo.

# Status (2026-12-12): the lock and the mind read in the page

Superseded by the section above: the TS targeting described here was the geometric one.

Branch `feat/typescript`. Plan and findings:
`docs/targeting-plan.md` (steps 1-6 done, 7 in progress).

- `web/render` with `?engine=1`: hold LT (key 1, or the controller's LT) to lock onto
  what is in front (placed objects whose type `+0x14` has bit 0, while shown); A while
  locked reads its mind -- the thought's cue from the disc's audio, its line in a box
  from the string table, and the mission sees the read (the farm's tutorial objective
  completes). Ring, line and box are our own drawing. No lock while a popup or a
  loading screen has the GUI's focus (`gui.inGameplay()`).
- TS: `assets/src/thoughts.ts`, `headless/src/targeting.ts` (geometric: no line of
  sight, no flick, no facing list), `headless/src/pick.ts` (the game's generator and
  its picks; the page's cues use it), `render/src/lock.ts`.
- Readable C, shadow-verified: `sounds.c` (`0x96CF0`, `0xD17F0`, `0x97200`),
  `targeting.c` (`0xA0120`, `0xA04E0`). Owed: `0xA0AB0` (the per-frame update; the TS
  ports its score), then `0xA72E0`, `0xA0800`.
- Driving the page: `?engine=1`, two A presses past the loading screens, then
  `dahTeleport(945, 530, 11)` puts the stand-in by the cows; A dismisses the tutorial
  popup. `globalThis.dahLock` is the lock view for test drivers.
- The thought name for a scripts-side eval loop lives only in `/var/tmp/dah-eval/`
  (`thought_loop.lua`), never in the repo.

# Status (2026-12-12, later): the front end in the headless engine -- title to level

Branch `feat/typescript`.

- Movies: `web/render` plays the disc's Bink files in the page (unbikit, pure TS;
  `src/movie*.ts`); headless `systems/movies.ts` answers `movie.IsPlaying` from each
  file's frame count (the game polls once per movie frame). Readable C: `movie.c`.
- Headless verify can drive the front end: `--boot-route R --boot-route-group
  shell/main --boot-route-at 813` (the pad is neutral before that group) and
  `--saves <dir>` (the player's save files fill the slots; runtime input only).
- The save screens' native GUI class (vtable `0x22AD38`; names `0x063580`, event
  `0x063510`, poll `0x063320`) drives a storage flow whose status record comes from
  `0x0898E0`. TS: `systems/storage.ts` + the class in `systems/gui.ts`; readable C:
  `progression.c` (calls script hooks, so shadow declines it: checked with
  `DAH_READABLE=on`, 300 s, on both Load Game and New Game -- the same hook sequence,
  the level reached at the same group frame; a negative control answering "abort"
  diverged at the first step and the load retried).
- Records measured with a probe on `0x0898E0`: each step is one poll (the work is done
  by the next one). Boot, Index: done at once. Load: working (800 ms), done. Save:
  working (1100 ms), working, a one-answer question, done after the answer.
- **New Game**: `farm_from_title.txt` with an **empty `DAH_SAVE_DIR`** (no saves: the
  menu's default item is New). Never run a New Game route against the player's save
  folder: with slot 1 used the save asks to overwrite, and a "yes" would replace their
  save. Headless verify without `--saves` is the same path.
- The game's ms clock `0xD83E0` is wall time (`rdtsc` at 733 MHz). An unpaced headless
  recomp run goes ~277 frames per wall second, so its traces put wall-clock delays at
  ~4x too many frames (the save's 1100 ms is ~300 frames there, 66 at 60 fps); the
  headless engine's 60 fps clock is the real hardware's rate. Expect those spots to
  differ in frames, not in order.
- Result: `npm run verify -- --boot-frames 2300 --boot-route
  ../../tools/routes/farm_from_title.txt --saves <UDATA>` reaches the farm through Load
  Game, 0 Lua errors, the farm's first 3000 calls in the game's order
  (`lua_trace_compare.py --group 4`); without `--saves` (`--boot-frames 2700`) New Game
  reaches the level, 0 Lua errors. Pre-existing: the menu group differs at call 411
  (game `actor.SetAnim`, headless `mesh.SetAnim`).
- Next: the intro's input (START during the movies) and its timing; hook
  `movie.FullScreen` to the page player; the save file itself (Save writes nothing
  yet). Pre-existing: `3-mission` fails at ignition (2 Lua errors) -- not new.

# Status (2026-12-12): gameplay -- health, weapons, damage, the zap gun's arc

**Read this section first.** Branch `feat/typescript`, all committed. Each readable
routine: shadow 300 s, 0 mismatches, 0 `Warning:` lines, a negative control that
flagged every call, and a `DAH_READABLE=on` run showing the same frames.

- Routes and chunks: `tools/routes/farm_zap.txt` (the alien weapon fired in four
  bursts; equip with `tools/routes/make_weapon_eval.py`, `--finite` for a draining
  meter), `farm_jetpack.txt` + `farm_jetpack_health.eval`, `farm_pk.txt` /
  `farm_lt_buttons.txt` with `make_unlock_eval.py` (every weapon/ability key),
  `farm_fear.txt` + `lua/fear_max.lua` (alert held at the top level). Generators write
  game data to `/var/tmp/dah-eval` only and print counts.
- `DAH_LUA_EVAL` chunks can report back: a global `OUT` is printed after the chunk
  (`lua/report_health.lua`, `lua/report_pos.lua`).
- Harness: `RET_AL` compares only al (a bool whose upper eax bits are callee leftovers).
- Readable C: weapons.c (arc angles, the weapon message handler with the power
  recharge), damage.c (take-damage leaves), vecmath.c (spline, UV transform, vec3
  keyframe curve), view.c (frustum sphere test), anim.c (step/curve tracks, texture
  animation, its player). TS: `web/headless/src/weapon.ts` (power meter, matches the
  game's frame-by-frame writes) next to `health.ts`.
- Findings: the zap meter drains 0.25/s, recharges 0.6/s after release, needs a full
  meter to start; `0x7E8B0`'s damage component is the player's alone (one instance in
  a dump), so its gauge/hit-vector leaves (written, not verified) need the player to
  be shot -- at the top alert level nobody reached the farm's start in 100 s.
- Targets: nothing lockable is near the start. `lua/place_by_cows.lua` puts the player
  beside the cows (A dismisses the tutorial that brings up); there the lock (LT) finds
  a cow every time. `farm_pk_cows.txt` / `farm_pk_sticks.txt` (Y: psychokinesis),
  `farm_zap_cows.txt` (RT: the weapon; its damage tick `0xA8E80` runs, 39 calls),
  `farm_scan_cows.txt` (A: the scan -- starts the tutorial cutscene, so its coverage
  is mostly cutscene and mission code).
- Psychokinesis is a weapon class at `0xA5xxx` and its beam is the zap arc.
  abilities.c: kind checks, mode queries, `pk_steer` (stick -> held object: direct axis
  past 0.0001, else 10 sign(b) ((|b| - 0.2) 1.25)^3); TS `psychokinesis.ts`.
- Harness: `shadow_call` restores the entry registers after the writes function, so a
  writes function may `guest_call` pure queries (pk_steer finds its target that way).
- The arc update `0x093480` now has every callee verified (three checked casts and
  `0x112E0`); it is ~1.6 KB with a `_chkstk` vertex buffer. Under the damage tick:
  `best_slot_offer`, `tagged_reset`, and the heap's allocator `heap_alloc` (`0xDA4D0`,
  all five paths seen) -- the heap now has both alloc and free in readable C.
- Next: `0x093480` itself; the damage tick `0xA8E80` and the PK update `0xA5AF0` (both
  ~290 instructions; `0xA8E80`'s callees `0x0D97F0` and `0x191F80` still have undone
  children); a scan on a cow outside the tutorial; enemies that reach the player.

# Status (2026-12-09): the slot-pool class and the heap free are lifted; indirect calls have a pattern

**Read this section first.** Seven routines went in this session, 564 -> 571 verified,
all committed (`fe59741`..`8514099`). Each one: shadow 300 s on
`tools/routes/farm_from_title.txt`, 0 mismatches, 0 new `Warning:` lines, a negative
control that flagged, and a `DAH_READABLE=on` run reaching the same frame counter.

## The game runs in wasm and loads the farm (issue 052, 2026-12-18)

- **`tools/wasm_boot_build.sh`** compiles the whole native runtime and the lifted game to
  one wasm module; **`tools/wasm_boot_run.sh <out> [secs] [route]`** runs it in node,
  headless, on a route (`NATIVE=1`: the same run on `build/dah_recomp`). Guest VA is the
  wasm address; device traps are direct calls (`tools/wasm/memops.py` rewrites `gen/`'s
  `MEMn`); details and measurements in `docs/physics-step-plan.md` § "The runtime: the
  game boots in wasm".
- On `farm_from_title.txt` it boots, draws the front end (CPU rasteriser), loads the
  save and opens the farm's blocks. The hand-over at the switch (progress store, warm
  group, block path) is **byte-identical to native**; `.data` differs no more than two
  native runs do (`tools/wasm/cmp_dumps.py`, `RECOMP_DUMP_ON_OPEN`). The farm renders
  the same scene as native (flip dumps; doc).
- Submodule branch **`feat/wasm-runtime`** (local only, like the others).
- 045 and 050 closed as superseded. **Next: 042**, Crypto's step from the wasm game.
- Speed: about the native headless run's pace with the CPU rasteriser: the route's 2988
  loops took ~360 s in node, ~330 s native (one machine, other runs alongside).

## Jetpack: the TS cluster matches the game, and a page plays it (2026-12-17)

`0x54680` (the controller's move: player.Move's stick into the movement, the jump into
the thrust step) is readable C, trace-verified: 7092 calls, 0 mismatches, 300 s; negative
control 4482/4482. The whole jetpack cluster is ported to TS
(`web/headless/src/jetpackMovement.ts`: 0x54680, 0x4FC30, the message handler, the seven
states, put-away, shutdown, the fsm request/tick, the band) and checked two ways on
`farm_jetpack`, 300 s:

- per routine over `DAH_READABLE_TRACE_LOG` recordings (`tools/jetpack-replay.ts`):
  0 mismatches on every record, `--break` flags every record;
- composed, over a `DAH_READABLE_LEAFLOG` recording of the cluster's edges
  (`--composed`): 11492 messages, 3 jump requests, 7787 owner moves, 0 mismatches;
  `--break` 19282/19282.

`tools/jetpack-session.ts` turns the leaf log into a session (the bytes the cluster read
and did not write, the calls' answers); running it reproduces the movement object after
all 19282 entries (supply nudged one ulp: 11801 of the 12179 jetpack entries flagged).
`web/render/jetpack.html?session=farm_jetpack` plays it on the recorded clock: state,
supply, band, clips started. Three flights, each Opening, Active, Sputter as the supply
crosses 0.5, Inactive at 0, Hit, Closing, Closed refilling.

Not yet: the figure flying on the main page. The body's integration (`0x51270`, issue
001) and `0x54680`'s steering callees (`0x54060`, `0x54200`, `0x54590`, `0x50FC0`) are
leaves answered from the recording; the main page's stand-in still has its fitted
"thrust" phase, which rule 13 says must go when this replaces it.

## Branch `feat/typescript` (2026-12-10, latest)

Lua engine, disc formats and the three.js viewer: `docs/lua-engine-plan.md` (status at
the end of Phase 4), `docs/formats/assets.md` (formats, what is checked, what is not).
Objects, models and skins are decoded (`assets.md`, "Objects", "Models", "Skins");
animation clips too ("Animation"): the viewer draws all 808 farm objects and plays
clips on the skins, with each material's blending ("Blending", checked against the
game: `verify-blend.ts`). Open there: the terrain's blue-tinted vertex colours. Clips
the game plays are captured per object and per skin (`clips-from-trace.ts`, "Which
clip plays"): 25 of 84 placed skin objects in a 200 s run. Next: actors driven by the
headless engine.
Side by side with the game: `camera-from-capture.ts` and the viewer's `?match=` ("Camera").
Placed objects in layers appear only when a script starts the layer ("Layers",
`layers-from-trace.ts`). The headless engine runs in the viewer (`?engine=1`) and its
started layers drive the switches: on the farm the same 2 as the game. The headless engine
now runs objectives' per-frame `Process`, keeps the player's focus, and reads pads
(a route file in `npm run verify -- --route ... --route-at L`, the keyboard in the
viewer). In the viewer a stand-in player starts at the game's
entry position with a follow camera (`web/render/src/player.ts`; stand-in movement
and camera, labelled as such). The GUI input objects are modelled (`web/headless/src/systems/gui.ts`): on the farm
the headless engine makes 174,219 binding calls against the game's 205,089 over 7,881
frames. Next: `cin.IsReadyToPlay` / `cin.Play` (the game starts 21 objectives, the
headless engine 11), then the GUI display tree (`gui.display.Call` / `CallRemote`).
Tools: `web/assets/tools/inspect.ts`, `verify-gpu.ts`; captures with
`DAH_SCENE_TRACE` (what the draw methods get), `DAH_GPU_INPUT_LOG` /
`DAH_GPU_INPUT_ALL`; `DAH_LUA_TRACE` for binding calls.

## What went in

| VA | name | compared | grade |
|---|---|---|---|
| `0x000D8660` | `slot_pool_release` | 197 | R3? |
| `0x00111590` | `slot_object_destroy` | 169 | R3? |
| `0x000D87A0` | `slot_pool_take` | 406 | R3? |
| `0x000D8850` | `slot_pool_acquire` | 406 | R3? |
| `0x00111620` | `slot_object_construct` | 406 | R3? |
| `0x000DA760` | `heap_free` | 18,509 | R2 |
| `0x0006B710` | `heap_dealloc` | 8,157 | R3 |

New headers: `src/readable/types/slot_pool.h` (SlotPool/SlotBlock/SlotLink/SlotObject,
pool global at `0x0028676C`) and `src/readable/types/heap.h` (HeapBlock/Heap, the
free-list buckets, the merge and free VAs). `highest_bit` (`0x000DA190`) is no longer
static -- the free needs it, and it is declared in `readable.h` alongside the other
cross-file helpers rather than duplicated.

## The reusable finding: how to verify an indirect call

`0x0006B710` is the game's `free`: read the allocator context, take vtable slot 2,
call it. It shows `callers 632` and had never been picked because the target is not a
literal. **The harness needed no change.** The writes function checks the target at run
time and only then declares the callee's write set:

```c
int memory_writes_heap_dealloc(GuestRange *out, int max)
{
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;                      /* some other deallocator: unknown */
    return memory_heap_free_writes(out, max, guest_arg(0));
}
```

Two prerequisites, both cheap: the callee must itself be readable with its own `writes()`
(so factor it out and take the pointer as a parameter -- see `memory_heap_free_writes`),
and the target must be pinned from measurement, not guessed. `RECOMP_ICALL_FEEDBACK=1`
is already compiled in dev builds (`CMakeLists.txt:46`) and dumps
`analysis/icall_sites.dump`; site `0x0006B71E` resolves to exactly one target with no
`[+]` truncation marker, which is what makes the equality check honest. A site that fans
out to several targets is not this pattern -- model each, or decline.

**0 of the previously verified routines had an indirect call**, so this was untested
terrain. It is now a template.

## Correct the rule you may have internalised about `skipped=`

`registry.c:2174` increments `skipped` for **two** reasons: `writes()` returning `-1`,
*and* shadow nesting past `SHADOW_DEPTH` (8). So a large `skipped` does not mean the
writes function is declining a lot, and the compared count moves between runs of an
identical binary (heap_free: 27,984 then 18,509) because it depends on how deep each
call landed. The valid direction is the narrow one: `skipped=0` proves neither fired,
which is still how we know `slot_pool_take`'s buy-a-block path never ran on this route.

## Unblocked, and what is owed

- **`0x001115E0`, the deleting destructor, is next.** It was blocked on `0x0006B710`,
  which is now verified. It calls the free through the wrapper, so the write set should
  come from the same helper.
- **`heap_free`'s fold path is a declared debt, not a blind spot.** `0x000DA220` writes
  across two blocks, two buckets and the byte counters -- more than the free can name,
  so `writes()` returns `-1` whenever a neighbour reads free. Merge ran ~33k times in
  the window, so the path is real and exercised, by the original alone. Making it
  comparable means lifting `0x000DA220` itself (75 insns, cdecl 3p, calls `highest_bit`
  and `bucket_unlink`, both already verified).
- **`heap_free` grades R2 for a reason outside itself**: the only finding is a machine
  word in a comment inside its callee `highest_bit` (`small.c`), which is arguably
  correct documentation of a register convention. Either clean that comment or teach
  the grader that a callee's prose is not the caller's grade.
- **`slot_pool_take`'s grow/rebuild branches** need a route that allocates enough slots
  to force them. Route-authoring task, not a code task.

## Working tree

All routine work is committed. The uncommitted changes in `git status` are unrelated Lua
work (`docs/lua-*`, `tools/lua_*`, `web/`, and the `CMakeLists.txt` /
`src/recomp_manual.c` edits that go with it). Do not sweep them into a routine commit.

---

# Status (2026-12-07, overnight): readable-C plan Part 7, steps 1, 4, 6 done; 5 started

**Read this section first.** Nothing from tonight is committed (commit only when asked).
Every step below ended in a 300 s shadow run on the farm route with 0 mismatches and
0 `Warning:` lines; `twiddle_table` stays uncalled on that route. Full write-up:
`docs/readable-c-plan.md`, Part 7 step 1 / step 4 / step 5 / step 6.

- **Step 1, register residue:** `tools/residue_scan.py` finds, per routine, whether any
  caller reads the ecx/edx it leaves. 104 dead residue statements removed from 75 glues;
  live, unknown and indirect residue stays. The shadow run caught a bug in the first
  pass (a deleted line held the readable call itself).
- **Step 4, `leaves.c` emptied by subsystem:** `tools/readable_move.py` moved 241
  routines into twelve files (`lists`, `arrays`, `records`, `handles`, `memory`,
  `vertex`, `ids`, `geometry`, `timing`, `nodes`, `globals`, `classes`), each with
  a shared `types/*.h`. `leaves.c` keeps 100 field accessors whose objects are not
  understood yet. Grades: R1 1 (`velocity_step`, on purpose), R2 371, R3? 193.
- **Step 6, float helpers:** `x87_add/sub/mul/div` in `readable.h`; 55 sites rewritten.
- **Step 5, names from callers:** `tools/caller_context.py` gathers evidence (strings
  from the retail XBE, readable routines called). Two renames made (`event_queue_mark`,
  `fixed_pools_init`); the rest need their callers read. Notes in the plan.
- **Status page** has a Grade column (`tools/routine_status.py`).
- **Declined:** using names from the prototype builds and disguising where they came
  from. The rule stands: no names from the 2004 dev build anywhere.

Suggested commits (cumulative `git diff HEAD` of each verified step:
`/var/tmp/dah-r2-patches/01..15`): residue scan + pruning; mover + `add_write_range`; the
moves (one commit per file is possible from the patches); renames; status-page grade
column; x87 helpers; docs.

---

# Status (2026-12-04): artifacts/freezes fixed, farm playable on the CPU rasteriser

**Read this section first; everything after the rule below is history.**

- **The pushbuffer artifacts, freezes and crashes were our own workaround.** The
  `D3D_BlockOnTime` override returned from D3D's fence wait at once, removing its only
  back-pressure: the title lapped the 2 MB ring and reused buffers the executor had not
  consumed. The real wait now works (the executor's `NO_OPERATION(5)` sets D3D's KEVENT at
  `dev+0x1DCC`), and the walk's progress test no longer uses the half-lap rule, which froze
  the farm once back-pressure was real. The override is off by default
  (`DAH_BLOCK_ON_TIME=1` only to compare). Full account: `docs/fresh-eyes-review.md`,
  `docs/session-log-2026-12-04.md`.
- **The user played it: graphics correct, sound working.** Farm ~7.3-7.5 fps
  (`tools/bench_farm.sh`, 150-270 s), up from 6.47 with the rasteriser changes.
- **Cleanup in progress: `docs/cleanup-plan.md`.** Throwaway probes, a racy write-watchpoint
  (it crashed 4/4 farm loads), `DAH_RAM_ACK` and dead submodule diagnostics have been
  removed. The `DAH_SKIP*` / `DAH_FIXENTRY` table below and every `DAH_*` probe named in
  older docs no longer exist.
- **Baselines quoted further down (e.g. 11,611 flips) are stale**: they were measured with
  the override on.
- **Open:** crash rate at 400 s+ (step 7 of the cleanup plan); performance (the frame is not
  bound by total pixel work -- next suspect is hand-off latency between the title and the
  executor, unmeasured).
- **Measure with `tools/bench_farm.sh`**, which reaches the farm via LOAD GAME and reports
  `farm_refs` and crashes. `play.sh`'s 5 Enters stop at the hangar.

---

# Status: the first mission is reached and rendered

**Resolved 2026-12-02.** The crash that this file was written about was a **spurious second
dereference in our own lifted code** at guest `0xDEBE9` -- not a memory-model defect, not the arena
double-booking, and not anything the emulator got wrong about the Xbox. The full account, including five
wrong theories and what each one got wrong, is `docs/arena-double-booking.md` §4r-§4u. Read that before
re-deriving anything here.

What fixed it: the lifted C had two `eax = MEM32(eax + 0xC);` lines where the real instruction is one
dereference followed by an `add`. `objdump` on `game_files/default.xbe` shows it in seconds, and nobody
had done that. The guard now in place so it cannot recur: `src/recomp/gen/` is tracked in git, and
`tools/verify_lift.sh` re-lifts to scratch and fails on any unmarked hand edit.

Everything below is preserved as the audit trail it is. Sections 1-3 and 11 describe the pre-fix state
and are marked where that state no longer holds; §6 (method rules) and §7 (ruled out) are still worth
reading and were not invalidated.

---

## Current open work (2026-12-02, later than everything above)

The GPU path now renders the title correctly (specular and fog were missing from the vertex buffer;
committed). Two failures remain and neither is a rendering bug:

* **`docs/apu-list-corruption.md`** — the play-session crash and the intermittent freeze. Start here.
  It has what is confirmed, nine retracted theories with the measurement that killed each, the
  diagnostic probes currently uncommitted in the tree, and the one next step.
* Read `§6` below before writing another theory. Nearly every wrong turn in that file, and in the new
  one, came from the same habit: reasoning about a mechanism instead of reading its definition, or
  trusting a counter whose semantics were never checked.

---

Written 2026-12-01 after a 66-commit investigation (`09e0fa2..486c270`). This file is
self-contained: you do not need to read `newgame-plan.md` (7,400-line chronological audit
trail, many retracted headings) to start. Read this, then grep `newgame-plan.md` only if you
need the provenance of a specific claim.

> **UPDATE (later on 2026-12-01): `docs/arena-double-booking.md`.** The §5 test below was run and
> **falsified the sub-allocator framing**; the root cause has since been traced to arena
> construction, not allocation. Read that file before acting on §5 or §11 — three paragraphs here
> are now known wrong:
>
> - **§5's "one cheap test"** — done, negative. Returns do **not** restart at `block+0x20`; the
>   carved blocks are exactly contiguous, and the `+0x20` offsets are the sizes of allocations
>   straddling each boundary. Independent-collision framing stands.
> - **"Runs freeze ~12,000 log lines before the fault"** — wrong. That gap is the 20-second
>   `[GPU]` self-profile interval. Flips climb steadily right up to the crash. No stall precedes
>   the fault. The only real freeze is a separate, occasional one at ~401–409 flips that spins on
>   `NV_PAPU_ISTS` and never reaches the arena at all.
> - **"12 carved blocks"** (here and in `newgame-plan.md`) — a probe print cap. The carve lays out
>   **116** blocks from the title's own size table, `0x81DFA800` to `0x8240C000`.
>
> Established instead: the record block `0x8207C800` sits inside **two** bitmap arenas whose
> extents overlap (`0x81DFA800` 10 MB and `0x81EF0800` 3 MB), each with its own bitmap, neither
> reserving anything. Measured: 1377 granules granted by one arena lie inside the other's range.
>
> **Correction, same day:** `DAH_RAM_ACK=0x80774810:3` is **not** a memory-size patch — it is the
> RAM-resident GPU handshake (a thread clearing a D3D state marker). The title never queries kernel
> memory information at all: zero `MmQueryStatistics` / `MmAllocateContiguousMemory*` calls in a
> run. What *is* emulation-specific is placement — our contiguous pool fills **bottom-up** where
> the console fills **top-down**, so every contiguous address the title receives is ours, not the
> console's. See `docs/arena-double-booking.md` §4a.

---

## 1. Current state

**Works:** boot, BINK intro movies, title screen, menu, NEW GAME selection, **and entry into the first
mission**. The farm level loads and renders -- protagonist in the field at dusk, barn, trees, tractor
beam, mothership -- and animates. Evidence frames are committed at `docs/evidence/`.

~~**Does not work:** selecting NEW GAME (or loading the farm save) never reaches the mission.~~
**This is no longer true.** The two-bug table below described the pre-fix state:

| | symptom | status |
|---|---|---|
| **A. The crash** | SIGSEGV in a `memset` to an unmapped guest address | **fixed** -- spurious dereference in lifted code, see §4r |
| **B. The stall** | process lives, rendering never resumes | **not reproduced** since the fix; a 1800s run climbed linearly to 11,611 flips with no stall |

The open question is no longer "why does it crash" but "is it playable": the CPU rasterizer runs the
farm at ~0.8 fps, and no input is scripted past the menu, so nobody has driven the character around yet.

## 2. Reproduce

```bash
cd /var/home/paul/Projects/agents/dah/my_xbox_game
tools/run_newgame.sh /var/tmp/ng 300        # CPU rasterizer, scripted Enter presses
```

**Progress metric = the `flips` counter** in the `... fps (N flips)` line. **Do not use the
`.bmp` dump count** — a run reaching 540 flips and a run dying early both report `dumps: 2`.
This cost real time.

Baseline **before the fix**: ~540 flips, then the crash. **Now**: 11,611 flips in 1800s, climbing
linearly, no crash -- the run ends because the time limit expires, not because anything fails.
`tools/README.md` indexes the helper scripts; `tools/gdb/` holds 21 working gdb scripts (see §6 for the
recipe they encode).

Before rebuilding after a lifted-code change, run `tools/verify_lift.sh` -- it re-lifts to scratch and
fails if `src/recomp/gen/` contains an unmarked hand edit.

## 3. Bug A — the crash, fully traced

```
consumer sub_000DE9F0 reads arena base at consumer+0x14, adds a record offset
  -> hands the result to the resource loop sub_000F09A0 as a "record"
loop reads table = record+0x08, bound = record+0x0C
  bad record 0x8207C800: bound = 32, table = 0x8207C7C4
  the region at 0x8207C7C4 holds 0x38 (56 bytes) at +4 => capacity ~14 dwords
  index 17 -> 0x8207C7C4 + 68 = 0x8207C808 = record+0x08  (the table-pointer field itself)
  the loop's own store overwrites the field it then re-reads
  re-read follows the corrupted value -> memset (sub_000D51D0) to 0xFF666742 -> SIGSEGV
```

Verified facts, not inference:
- The faulting routine is a **memset**, established by `addr2line` on the crash RIP. The crash
  report's own attribution was wrong; so was a `strncpy` theory (its probe never fired).
- **All writes to the aliased slot are on one thread.** There is no race.
- The next record, `0x8207C820`, is equally garbage (`bound=656900547`, header bytes match raw
  data at `0x8207C860`). Patching record 1 only advances the loop to record 2.

## 4. Diagnostics available (all env-gated, all off by default)

Bodies in `src/recomp_manual.c` (committed). **Call sites live in gitignored generated files**
— the 45 insertion sites are listed in `tools/probe-sites.md`; re-insert after regeneration.

| env var | effect | result |
|---|---|---|
| `DAH_SKIPALIAS=1` | skip records whose table span overlaps the record | removes crash → **stall** |
| `DAH_FIXTBL=1` | writes a real installer table pointer into `record+8` | removes crash → **stall** |
| `DAH_SKIPBAD=1` | neutralise the fatal memset fill | survives, no rendering |
| `DAH_FORCEBASE=1` | force dispatcher base path for desc `0x811F1100` | **no effect** |
| `DAH_FIXENTRY=1` | force entry offset 0 → 0x400 at consumer read | **no effect** |

Observers: `[LOOP] [FRAME] [ARR] [ALLOC] [ARENA] [TBL] [FILL] [SCAN]`.

## 5. Bug A's cause — where it stands

**Established:** the record array's memory is shared with the title's general allocator.

```
arena base installed   0x81DFA800   (once, by the game, via sub_000DE580)
bump blocks carved     81DFA800, 81F26800, 81F7C000, 81FD1800, 82027000,
                       8207C800 <- record block, 820A8800, 820D3800 ...
general allocator      21 allocations ending 0x8207C7D0, then 35 starting 0x8207C820
                       strictly monotonic across the whole log
```

**⚠️ Read this before trusting the "collision" framing.** I concluded two *independent*
allocators collide, citing strict monotonicity. **That reading is probably wrong.** Monotonic
growth is exactly what a *block-consuming sub-allocator* does: fill block N, move to N+1. The
21 allocations ending at `0x8207C7D0` are plausibly the tail of the *previous* bump block, not
evidence of an independent allocator.

**The better hypothesis, untested:** the general allocator legitimately sub-allocates from bump
blocks, and the bug is a **0x20-byte overlap** — the record header is meant to occupy
`block+0x00..0x3F`, but the sub-allocation arena starts at `block+0x20` instead of past the
header. Record #2 sits at exactly `block+0x20`, the same address the sub-allocator handed out
first. Not a random collision — an off-by-header-size in where the arena's usable start is set.
This is more economical and explains why the overlap is *precisely* at `+0x20`.

**The one cheap test that decides it:** widen the general-allocator probe's filter from the
current `0x8207C000..0x8207D000` window to the whole arena. If returns form **runs, one per
bump block, each starting at `block+0x20`** → sub-allocation confirmed, hunt for who sets the
arena's usable start. If they wander freely across block boundaries → the independent-collision
framing stands. One probe change, one run.

## 6. Method rules — each of these cost hours

- **Run the control.** Thirteen theories died because a plausible story substituted for a test.
  The AC'97 "fix" (§8) is the worst example: no control, and the CPU path never needed it.
- **`addr2line` the crash RIP.** Definitive, costs one second. Every conclusion drawn from
  *which function a report or backtrace named* was wrong. Backtrace line attribution in lifted
  code is off by several lines; frame #0 names are not trustworthy either.
- **Watch unconditionally.** Value-conditioned watchpoints find one write and invite a story;
  watching all writes revealed the missing step every time.
- **A count at one instant is not a total.** Cumulative counters must be read as deltas.
- **Reading a recycled object after the fact is invalid.** Frame objects get reused; sample
  them at their own loop iteration.
- **`src/recomp/gen/` IS the disassembly.** Don't re-disassemble; compute displacements
  arithmetically. It is gitignored.

### gdb recipe (works; earlier "the debugger can't be unlocked" was three script bugs)

```
set disable-randomization off        # BEFORE run
break main.c:707                     # where g_xbox_mem_offset is set
run
next                                 # now XBOX_PTR() works
watch *$p if *$p == VALUE            # NOT `watch -a`; `watch -fxh` unsupported
find /w                              # not /wx
```
- Guest addr = `addr + g_xbox_mem_offset`. Still 0 at `main` entry.
- **Guest registers are C locals, not gdb-visible.** `if $ecx == 0x...` tests the *host* reg and
  never matches. Use memory watchpoints with value conditions.
- `$_threadnum` invalid; use `$_gthread`.
- Pointer scans must cover `0x00000000..0x0FFFFFFF` (image, low heap, **stack**) — scanning only
  the `0x80000000` mirror misses the stack. Use the C scanner `dah_find_ptrs_to`, not gdb `find`
  (which times out on 84 MB).
- gdb watchpoint output interleaved with program stderr is buffering-dependent. Route both
  through the same unbuffered stream (C probe → stderr) when ordering matters.

## 7. Ruled out — do not re-litigate

Each was a confident conclusion, killed by measurement:

- **Recompiler heap boundary.** Recompiler heap is `0x00F80000-0x04000000` and *does* overlap
  `0x0207C800` (mirror of the record block) in principle — but recompiler allocations top out
  at `0x012FCFF0`. **Cursor never reaches the range.** Real overlap, latent, not causal.
- **`NtAllocateVirtualMemory`.** Two calls in the whole run: a 1 MB reserve with `base=0`
  satisfied at `0x00F90000`, and a `MEM_COMMIT` no-op. Neither near the arena. The game chose
  `0x81DFA800` itself.
- **Use-after-free.** The object is constructed before the pointer is taken (two-watchpoint
  ordering test).
- **Relocation gap.** `sub_0019EAE0` runs ~69,398× for healthy records, completes 100%, and
  covers only `0x81242000..0x81C18E90`. The bad record is a heap block outside that span and
  never will be relocated. Healthy records' `+8` looks like a table *because* they're inside.
- **Entry-table offset 0.** Forcing it to `0x400` does nothing; 19 entries carry 0 normally.
- **Capacity cap / counter underflow.** The 16-bit "counter" is loaded package data (7 writes,
  no increment structure). `sub_000DA190` returns 4..18, never 32.
- **Tail-allocated records.** Retracted; the head *is* the structured record.
- **Block overlap from the allocator.** The allocator never returned `0x8207C7C4`; it's computed
  as `record-60`.
- **D3D8 stubs.** `libxbox_d3d8.a` is not linked at all — stale build artifacts. The title's
  D3D8 runs as lifted guest code.
- **Load-game as a control.** The farm load crashes identically. **No surviving control path
  exists**; the only valid control is intra-run (healthy `[LOOP]` instances vs the bad one).
- **Bump allocator arithmetic.** `sub_000DE580` is arithmetically correct. Bug is in inputs.

### Functions — names are labels, not claims
`sub_000F09A0` resource loop · `sub_000DE9F0` consumer · `sub_000DE580` bump allocator
(installs arena base once) · `sub_000D51D0` memset (the fault) · `sub_0019EAE0` relocation pass
· `sub_0019EC10` stream dispatcher · `sub_000D97F0` object lock method (called via virtual
dispatch from the loop) · `sub_000CF2F0` sizes allocations as `count*5*4`.

## 8. The AC'97 false fix — do not repeat

A change to `ac97_posix_wr` (deposit-time `CR_RR` semantics, xemu-style) was landed on the
strength of "the intro played after I made it." **No control was run.** The control now exists:

| | flips | loop hits | fatal |
|---|---|---|---|
| with change | 537 | 10 | 1 |
| **reverted** | **541** | **10** | **1** |

Identical. The CPU rasterizer never needed it. **Reverted and deleted.** Kept as tag
`archive/ac97-unverified` in the submodule for reference only.

Why it matters: a rasterizer switch has no plausible causal path to AC'97 register semantics, so
if an intro freeze is real on the GPU path the mechanism is probably timing/scheduling — and the
change **masked** it rather than fixing it. **If the intro freeze reappears on GPU, diagnose from
scratch; do not re-apply the archived change.** See `boot-freeze-bink-audio.md` § *Correction*.

## 9. Explicitly out of scope

- **GPU rasterizer** (`DAH_GPU_DRAW=1`) — deprioritized by Paul. Known GPU-only defects (desaturated
  Earth, missing title saucer) are **not regressions**. `DAH_GPU_SDL3=1` *without* `DAH_GPU_DRAW=1`
  is the correct config. Never compare `RECOMP_FB_DUMP` (CPU) against a `spectacle` screenshot (GPU).
- **Audio crackle** — Paul: sidetrack, drop it.
- **Never `RECOMP_VBLANK=paced`** — freezes flips at 0.00 fps via Wayland occlusion. Use `immediate`.
- Store tracer is commented out of CMakeLists; the `--trace-stores` generator half was never
  ported and it can't trace MMIO addresses.
- `capture_screenshot` doesn't work in this environment; use `spectacle -b -n -o`.

## 10. Repo state

- **`src/recomp/gen/` is now tracked in git** (it used to be ignored as "regenerate from the XBE").
  That reversal is deliberate and documented in `.gitignore`: an unmarked hand edit in lifted code was
  invisible and cost five wrong theories. `tools/verify_lift.sh` is the check that enforces it.
  **Before publishing this repo, `gen/` must come out of history** -- it is mechanically derived from the
  retail XBE, same reason `game_files/` is excluded.
- The lifted baseline is a **clean lift**: zero hand edits, zero probes. Probes from the investigation were
  removed rather than kept; their bodies survive in `src/recomp_manual.c` and the call sites are in
  `/var/tmp/gen_working_snapshot` if any need re-inserting.
- `scripts/rerun_with_seeds.sh analysis/seeds_none.json` reproduces `gen/` **byte-for-byte** (verified
  2026-12-02). `seeds_all`/`seeds_d3d`/`seeds_tailjmp` are obsolete workarounds.
  **Superseded 2026-12-09:** the current seed is `analysis/seeds_crt_dispatch.json` (the CRT
  `fmod` handlers, `docs/lua-vm-validation.md`), and the script now installs
  `analysis/icall_sites_lifted.json` as the guarded-call database; without it the re-lift
  is not byte-identical.
- Parent `486c270`, submodule `38bd9aa` on branch `local-diag-hooks` (diagnostic hooks only).
  **Both trees clean.**
- Open upstream PR from branch `posix-port-fixes` (`a4fcd4d`). `local-diag-hooks` carries a
  "DO NOT MERGE" commit — do not upstream it.
- `archive/ac97-unverified` tag holds the reverted AC'97 commit; delete if unwanted.
- Trust `build.ninja`, not the build tree, for what is compiled — CMake leaves stale objects.
- Build and test are separate steps: check exit code **and** binary mtime before running, or a
  failed build silently reuses the old binary.
- Scratch files go in `/var/tmp`, never `/tmp` (tmpfs = RAM). Repro scripts live in `tools/`.

## 11. Suggested first move

**The crash is fixed; the questions below are about the title's allocator, not about progress.** They
were the live questions when this file was written and they are still genuinely interesting, but none of
them blocks anything any more -- see `docs/arena-double-booking.md` §4r.

What is actually worth doing next, in order of value:

1. **Drive the game.** No input is scripted past the menu, so nobody has confirmed the character can
   move, aim, or abduct. Extend `tools/run_newgame.sh` to send controller input after load and see what
   breaks. This is the first time that has been possible.
2. **Performance.** ~0.8 fps on the CPU rasterizer is unplayable. The farm is the first real scene, so
   it is the right place to profile.
3. **The occasional freeze** at ~401-409 flips spinning on `NV_PAPU_ISTS` (§1) -- never reached the arena,
   so it is a genuinely separate bug that the crash used to hide. Check whether it still occurs now that
   runs get further.

Still-open allocator questions, unchanged in substance: why arena A is constructed twice (same descriptor,
same 10 MB, same call site, bases `0x81498800` then `0x81DFA800`, arena B in between); what the record
array at `0x8207C800` is for. Note that "why its memory is corrupt" is no longer a question -- 4h showed
the field is not corrupt, hardware holds the same values.

Any eventual fix to the double-booking has to reserve a declared extent or reject a construction that
overlaps a live arena -- both title-side behaviour, not emulator-side.

## Jetpack: the C side is verified (2026-12-16)

The jetpack's whole state machine and its thrust step are readable C verified by the new
`DAH_READABLE=trace` mode (`docs/routines/README.md` § trace): the seven state handlers,
`movement_message` (0x4F800), `movement_thrust_step` (0x4FC30, issue 002), the thrust band,
the emitters and the clip accessors - 0 mismatches at 300 s on `farm_jetpack`, every
negative control flagging. With all 19 live (`DAH_READABLE=on`) the route completes and
the flight screenshots sit inside the lifted-vs-lifted noise (0.24-0.63 % of pixels: the
thrust glows flicker run to run). Next producer: the controller's move `0x54680`, which
supplies the thrust input and the stick (issue 002, last section); then the TS port.

## Locomotion animation (2026-12-16)

Crypto walks, jogs and runs on the render page with the game's own clips. They are the
speed-band table in the character type record (`+0x2E8`), driven by `locomotion_drive`
(`0x56DC0`) and `speed_band_select` (`0x883A0`): `src/readable/locomotion.c`,
`web/headless/src/locomotion.ts`, `docs/formats/assets.md` § "Locomotion". The earlier
"walk starts no clip" finding was a trace bug (the `N` line printed the wrong argument;
fixed, the clip is now `c`). Details and what is deliberately not modelled: `issues/007`
"RESOLVED".

## Movement (snapshot moved 2026-12-18)

The state machine is **closed**: all seven handlers ported plus `movement_put_away` and
`movement_shutdown`. State table static at `0x00247598`, seven records of
`{ crc, 0, handler, 0 }`. `0x0004F5C0` is the thrust band updater (four bands at
0.25/0.5/0.75, a different clip per band on animation channel 3); `0x00050690` is the
constructor and confirms the fsm is 0x18 bytes, so `+0xD8`/`+0xDC` are its own
`current`/`pending` and the next real field is `+0xE4`.

Beyond that, three states:

- **`0x00051680`** — **written, and checked by running on it.** The owner's message
  handler: slot `+0x58` of vtable `0x00229C48`, no direct callers, and **this is what
  drives `0x00051270`** — nothing else reaches it, direct or through a vtable. Four
  message kinds, all decoded with the title's own hash: `simulate` (blend, fsm pump,
  `0x51270`, post `Recharge`), `presimulate`, `collide` (knockdown damage and the landing
  sound), and a property set where `jetpack` + `on` is what asks for a jump. Shadow
  declined: it posts messages, plays sounds and applies damage, so running it twice per
  frame is a different game, not a comparison. `issues/003`.
- **`0x00051270`** — written, provably live, **not verified**. Blocked twice over: it
  reads state outside guest RAM (identical code disagrees with itself 23% of the time),
  and readable-on-a-COW-copy crashes at the first comparison while lifted-on-copy
  survives. `issues/001` has the four-quadrant localisation.
- **`0x0004FC30`** — **fully briefed, not ported.** `issues/002` carries measured
  type-record constants, both drain gates, the clock source, `E` identified as
  `max(min(a,b), c)` floored at zero, all 13 FPU branches decoded with their masks, and
  every callee named with its convention. Read it before starting; the port is the last
  step, not the first.

That is all nine movement roots read except `0x00050690`, the constructor, which `issues/005`
leaves unported on purpose.

**`lea ecx,[reg+d]` versus `mov ecx,[reg+d]` is a bug class of its own.** Three of them in
the first draft of `0x51680`, none visible on the page, all caught only by a segfault at
loop 2210. An **embedded** sub-object's `this` is the field's *address* and the field
itself holds the vtable (the message list at `owner+0x8C`, the sub-object at
`vehicle+0xC0`); a pointer field's `this` is the *value* read out of it (the audio object
at `[[[owner+4]+0x38]+0x28]`). The disassembly names the same register either way, so
there is nothing to pattern-match — read the addressing mode.

## The page: jump, jetpack, HUD (2026-12-17, later)

- **A no longer jumps under LT or in a menu.** `body.ts` started a jump on the held edge
  of the scripts' `up`; only the TAKEOFF request does in the game (`0x4F9E0`). Checked
  on the page headless. One request is one step (a slow frame made it jump + thrust).
- **Jetpack (041):** the invented flame cone is gone; the user chose to wait for 052/042
  before driving it live. On Crypto: `?session=live&engine=1` replays the live
  session's own clip starts and draws on his node 3B3D89AF (`sessionJetpack.ts`); the
  fold plays (`0x4FBF0` now in the cluster; one-key tracks write only at clip start,
  `0x0CB490`/`0x0CF570`). Parts match the game's draws to 0.01. **Open:** the arm
  meshes' 0.94 fins - the clips' texture anims (`0x0CEB80`) are not ported (041).
  Particles are issue 053 (ready).
- **HUD (040, taken over):** the blips use the script's `SetColourBlips*` colours (read
  from `0x5FF90`/`0xF8800`); the parked invented colours are dropped. The blip value is
  the energy meter, producer unported (row 5). Next: the right-hand green bar.
