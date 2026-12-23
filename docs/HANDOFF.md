# Current state (2026-12-24)

## VR on the Quest 3S (branch `feat/vr`, local, not pushed)

Everything below was checked on the PC only. **Nothing has run on a headset.** Plan, switches and
results: `docs/vr-plan.md`; the camera: `docs/vr-camera.md`; the app: `android/README.md`.

- Each eye is drawn from its own place, with the head's turn, culling that follows the head, the
  HUD on a screen in the world, scenes and menus on a flat panel, first or third person.
- OpenXR through SDL (3.5.2 preview, `-DDAH_SDL3_XR=ON`), with the Touch controllers mapped.
- A frame's draws are gathered into few passes (`DAH_GPU_GATHER`), on when a VR switch is set.
- Two Android apps build in a container: `tools/android/apk.sh` (flat) and `--vr`.
- **Next: a device.** The flat app first (Vulkan features, gamepad, sound, frame time and heat over
  300 s on the farm), then the headset app. How to: `docs/quest.md`. The first-run list is in issue 060.
- The toolkit commit is on `feat/android` in the submodule, local like `feat/wasm-runtime` under it.
  **Both must be on the fork before this repository is pushed.**
- Open: a crash in DirectSound's voice list, not from this work (issue 065).

## Readable C: CF470 done, 171 new routines in, both audits fixed

- **CF470 and 14 others are verified** on `farm_jetpack` (300 s a phase, 0 mismatches, every
  control call caught, route finished): CF470, CF390, CF080, CDDA0, CED40, and the new 63E60,
  74000, 954D0, D1870, 110570, 112F0, BA420, B9CB0, 10D950, 10DFE0. CBB30 and E2630 were just
  as clean, but a few of their calls were skipped (below).
  `farm_jetpack` plays all of `farm_from_title` first, so one gate covers both routes.
- **The earlier clean CF470 figures are void** (2,132,905 shadow calls and the replays before
  it). Its writes function appended keys to guest memory before the snapshot, so both versions
  started from the altered state. Fixed; the same slip was in CBB30's.
- **171 new routines** from eight subagent batches, plus 0x8AEF0 rewritten: 140 pass the live gate
  with nothing skipped. The other 32 stay `written`: 17 never called on `farm_jetpack`, 12 passed
  with skipped calls, 3 failed on too many skipped calls. The manifest says which.
- **A skipped call was never compared**, so a routine with any goes back to `written` (Paul's
  decision, 2026-12-23): 0xCBB30, 0xE2630, and 0xE6430 / 0xE5FF0 before them. 0xE37E0 and
  0xE35F0 stay unwritten for the same reason.
- **"Verified" on a few calls means little.** An audit against the disassembly of the 230 routines
  with 3 or fewer calls found 20 with wrong behaviour. 27 fixes are in: 26 pass replay and the live
  gate (0 skipped), 675D0 is never called there and stays `written`. They still have 1 to 3 calls
  each, so the evidence is mainly the comparison with the disassembly.
- **Second audit (87 routines, 4 to 10 calls): 8 more bugs**, plus smaller differences and blind
  checks. 15 fixes pass replay and the live gate with nothing skipped.
- **`powers.c` is rewritten with named structs and checked by trace** (`DAH_READABLE=trace`; its shadow
  check always skips): 11 routines, 4 to 1938 calls, 0 mismatches, every control caught; `state_request`
  (0x4F6B0) by shadow: 140 calls, 0 mismatches, 0 skipped. A play-through
  on it makes the same 36 state changes as one on the original. The scan route needs
  `farm_pk_cows.eval` as its set-up and about 420 s. The rewrite also fixes 0x991A0, which read the
  pending state before the exit message instead of after; so did `fsmTick` in
  `web/headless/src/jetpackMovement.ts`. No recorded call has the case: only `test/fsm.test.ts` covers it.
- **Skipped calls surveyed** for the 1298 older entries without a figure (`survey` in the manifest):
  1256 clean, 16 with some calls skipped (back to `written`), 17 not called on the routes used, 4 lock-on routines that
  shadow cannot check, 4 from `powers.c` (above), and 0xC79D0, whose check was wrong, not its C (now
  by trace). Issue 058 lists them.
- **80 more routines** (2026-12-24): 65 from two batches and 15 of the camera and level of detail,
  for VR (issue 063). 74 are verified with nothing skipped: 59 on `farm_jetpack`, 9 on
  `farm_pk_cows` (420 s), 6 by trace. Still `written`: 0x1C260, 0x1C630, 0x29480, 0x299B0 and
  0x1138E0, which no route calls, and 0xE5150, which has no usable check yet.
- Manifest: **1566 verified / 81 written / 1 claimed** (1648 total).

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
