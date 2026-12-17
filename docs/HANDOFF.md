# Current state (2026-12-17)

**Start with `issues/`.** That folder is the list of what is needed — one `.md` per
issue, with epics, the format and the definition-of-done standard in
`issues/README.md`. Pick something `status: ready` whose `depends` are closed.
Finished handover snapshots live in `docs/HANDOFF-done.md` and are not current.

Branch `feat/typescript`. Tree clean: no probe in `registry.c` or `CMakeLists.txt`,
nothing from `/var/tmp` committed.

## The farm from the disc (epic 043): entry found, collision traced, wasm link test (2026-12-17)

- **044 done.** The front end hands the farm a block path, a warm group and the
  progress store (`docs/level-load.md`). Only 7 of the store's 64 entries come from the
  save; the rest are front-end scripts'. `DAH_LUA_TRACE` now logs call arguments.
- **046 done.** The player's cast meets terrain shapes built by `world.Load("terrain")`
  from each `terrain` record's collision tail (block 2), the tree built at load.
  `world.Load` reaches 3,380 routines / 545 KB: not hand-portable.
- **047 in progress, waiting on the user.** `tools/wasm_link_test.sh`: the whole lifted
  game compiles to wasm unchanged and links into one 25 MB module needing 82 runtime
  symbols. Guest RAM folds to `addr & 0x03FFFFFF`. Decision owed: compile the lifted
  code and port the runtime, or hand-port (`docs/physics-step-plan.md` § wasm).
- `build/` is Release: ICALL site feedback is compiled out there.

## Steering and the per-frame update: verified; the position is the physics library's (2026-12-17)

Issue 001 is closed: `0x51270` is verified by trace (it was never shadow-checkable). The
owner's steering is readable C (`src/readable/movement_owner.c`) and TS
(`web/headless/src/jetpackMovement.ts`, `OWNER_ROUTINES`): `0x54060`, `0x54200`,
`0x54590`, `0x50FC0`. All five match the game in C and in TS on
`tools/routes/farm_jetpack_steer.txt` (540 s, 0 mismatches each, negative controls
flagging every call). `farm_jetpack` alone never moves the stick: it covered only the
dead zone, which hid a wrong `this` in `0x54060` that the steering route caught.
Unexercised on both: `0x54200`'s facing flip.

Two silent limits in the trace harness were found and fixed: span strings over 255
characters were cut, and ranges past the byte budget were dropped without a word
(including the frame). Both now print a `Warning:`; the budget is 0x2000.

**What this does not give the page:** a position. The ported routines produce a
velocity in a physics body; the character's position is copied back from that body by
`0x58A80`, so the integration is in the physics library's world step. Issue 042 has the
chain found by gdb; issue 006 (replace `body.ts`) now waits on it. It is Havok 2.x's
character proxy (276 routines, 67 KB under the step); the phased plan is
`docs/physics-step-plan.md`.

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

## Locomotion animation (2026-12-16)

Crypto walks, jogs and runs on the render page with the game's own clips. They are the
speed-band table in the character type record (`+0x2E8`), driven by `locomotion_drive`
(`0x56DC0`) and `speed_band_select` (`0x883A0`): `src/readable/locomotion.c`,
`web/headless/src/locomotion.ts`, `docs/formats/assets.md` § "Locomotion". The earlier
"walk starts no clip" finding was a trace bug (the `N` line printed the wrong argument;
fixed, the clip is now `c`). Details and what is deliberately not modelled: `issues/007`
"RESOLVED".

## Movement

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

## Things that turned out to be different from what was written here

The jetpack supply is **not** a rate you can fit. `+0x26C = 0.4` is used as a drain by
`0x4FC30` and as an add rate by the Active handler, the drain is skipped while the jump
button is held, and the refill is gated to states that exclude Active — so during a held
flight the supply is frozen both ways. `THRUST_TIME 3.2` measured an interval spanning
phases with different gating. See `issues/002`.

`0x00229A98` and `0x00229C48` **are vtables**, which a note in `issues/002` denied. It read
them as `"Foliage"` and `"GetBodyTwist"` through a file-offset→VA delta of `0x398C` where
`.rdata`'s is `0x3A20` — off by `0x94`, which lands the pointers in the string pool just
below them. Read through the XBE section table every entry is a code pointer, and
`0x00229C48` is confirmed independently by two constructors storing it as an object's own
vtable. The general form of the lesson is in `issues/003`: a wrong delta never looks wrong,
it produces plausible addresses.

`shadow-all` **cannot certify routines whose object lives above `0x4000000`**, which is
most of the game's objects: the copy covers the RAM window and the title's heap pointers
are mirror addresses. It now refuses instead of reporting (`49626ec`), but before that it
manufactured false mismatches — the "23% noise floor" recorded against `0x51270` was
mostly that.

**Rebuilding the copy does not fix it (tried 2026-12-16; patch kept in
`issues/041-shadow-all-aliasing-wip.patch`).** The mirrors and the contiguous window
(`0x80000000`, where the objects are, with its tiled alias at `0xF0000000`) can be
rebuilt in the copy from `/proc/self/maps` - one memfd per backing object, mapped at
every view - and heap/device regions copied per call. The self-test (lifted vs lifted)
still fails, for a reason no layout fixes: the swap sets `g_xbox_mem_offset`, a
**process-wide** global (`recomp_types.h:132`), so while the copy run is in progress
the audio thread runs on the copy too (it faulted on the copy's APU range) and writes
into it. A run on a copy is only isolated if the offset is per-thread - a toolkit change
touching every access in the generated code. Until then: routines on mirror/contiguous
objects are verified by the declared-range shadow (small ones) or not at all.

Also: `[CRASH] signal 11 ... Xbox VA of fault: 0xFE80xxxx` lines are the APU register
faults the layout services by design; a clean control has ~512 of them. Count
`dumped core`, not `[CRASH]`, for real crashes.

`0x7F490` is an initialiser called once per run, not a clip routine. Two separate wrong
readings of it are recorded and voided in `issues/007`.

## Bugs found in code that had already passed verification

Three, all with clean logs and byte-identical runs: a helper passed a vtable pointer
where the harness wanted the function at a slot, so it called a table of pointers as
code; a struct field thought to be at `+0xDC` was inside the embedded fsm; and
`active_thrust` passed one argument to a two-argument routine, writing the supply to
`table + garbage * 0x70 + 0x10` every frame the jetpack was Active.

**None was visible in a run.** The lesson is not "read harder" — it is that warnings and
clean runs are not evidence, and that meaning must come from the authoritative source
(the call site, the harness's own encoding, the call count) rather than inferred from
shape. `docs/routines/README.md` now carries the FPU flag table derived from
`RECOMP_FCMP_CC`, the probe recipe, and the audit that found the equality bug.

## The rules that bite

AGENTS.md, all of it. The ones that cost the most here: rule 13 (never give a port an
input you made up), rule 10 (bound a write against an external fact), rule 11 (state the
observation window with every clean result), rule 9 (treat every `Warning:` as blocking),
and rule 14 (keep `issues/` current; write corrections into the doc, not the closed
issue).

Before any GPU/APU probe: `docs/reference-criticism.md` § "Before you write a probe".

## Verification commands

```bash
cmake --build build -j16
tools/farm_run.sh <outdir> tools/routes/farm_jetpack.txt 150 \
  DAH_READABLE=on DAH_READABLE_ONLY=<comma-separated VAs>
tools/farm_run.sh <outdir> tools/routes/farm_jetpack.txt 150 \
  DAH_READABLE=shadow-all DAH_READABLE_ONLY=<VA> DAH_READABLE_SNAP_CALLS=120 \
  DAH_READABLE_SNAP_EVERY=20
.venv/bin/python tools/routine_grade.py --va <VA>      # then --write
.venv/bin/python tools/routine_plan.py --coverage <coverage.tsv>
```

Control for every comparison: same route, no readable code. Today's `farm_jetpack`
control is 0 warnings, 512 CRASH, 0 ICALL, route complete to loop 5142 (planned 5142).
**The loop a 150 s window reaches is not stable** — an earlier session recorded 3600 for
this same route and window, and today both control and port reached 5142. So "identical
loop count" is only meaningful between two runs taken close together, never against a
number copied out of a doc. A run that matches the control proves nothing on its own;
say what window it covers, and say which branches the window actually reaches — a probe
that prints once per branch is cheap and it is the difference between "the routine is
verified" and "one branch of it is".

**Commit real changes to `registry.c` before probing, not after.** Reverting it to
revert a probe also reverts whatever genuine work was sitting in that file.

Two tool traps, both silent:

- `routine_grade.py --va X --write` **writes nothing**: `--va` returns before `--write` is
  reached. Run `--write` on its own; it grades everything and stores the lot.
- `routine_plan.py` with no `--coverage` **deletes the `route calls` column** from all 33
  files. With a coverage file it rewrites ~2000 lines from that run, and the committed
  docs were not built from a TSV that is in the repo — so regenerating churns thousands of
  unrelated numbers to move one entry. Regenerate only when you mean to refresh coverage.
