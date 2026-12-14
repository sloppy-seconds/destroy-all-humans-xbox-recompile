# Current state (2026-12-14)

**Start with `issues/`.** That folder is the list of what is needed — one `.md` per
issue, with epics, the format and the definition-of-done standard in
`issues/README.md`. Pick something `status: ready` whose `depends` are closed.
Finished handover snapshots live in `docs/HANDOFF-done.md` and are not current.

Branch `feat/typescript`. Tree clean: no probe in `registry.c` or `CMakeLists.txt`,
nothing from `/var/tmp` committed.

## Movement

The state machine is **closed**: all seven handlers ported plus `movement_put_away` and
`movement_shutdown`. State table static at `0x00247598`, seven records of
`{ crc, 0, handler, 0 }`. `0x0004F5C0` is the thrust band updater (four bands at
0.25/0.5/0.75, a different clip per band on animation channel 3); `0x00050690` is the
constructor and confirms the fsm is 0x18 bytes, so `+0xD8`/`+0xDC` are its own
`current`/`pending` and the next real field is `+0xE4`.

Beyond that, three states:

- **`0x00051270`** — written, provably live, **not verified**. Blocked twice over: it
  reads state outside guest RAM (identical code disagrees with itself 23% of the time),
  and readable-on-a-COW-copy crashes at the first comparison while lifted-on-copy
  survives. `issues/001` has the four-quadrant localisation.
- **`0x0004FC30`** — **fully briefed, not ported.** `issues/002` carries measured
  type-record constants, both drain gates, the clock source, `E` identified as
  `max(min(a,b), c)` floored at zero, all 13 FPU branches decoded with their masks, and
  every callee named with its convention. Read it before starting; the port is the last
  step, not the first.
- **`0x00051680`** — 1375 B, role not yet established. `issues/003`.

## Things that turned out to be different from what was written here

The jetpack supply is **not** a rate you can fit. `+0x26C = 0.4` is used as a drain by
`0x4FC30` and as an add rate by the Active handler, the drain is skipped while the jump
button is held, and the refill is gated to states that exclude Active — so during a held
flight the supply is frozen both ways. `THRUST_TIME 3.2` measured an interval spanning
phases with different gating. See `issues/002`.

`shadow-all` **cannot certify routines whose object lives above `0x4000000`**, which is
most of the game's objects: the copy covers the RAM window and the title's heap pointers
are mirror addresses. It now refuses instead of reporting (`49626ec`), but before that it
manufactured false mismatches — the "23% noise floor" recorded against `0x51270` was
mostly that.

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

Control for every comparison: same route, no readable code — 0 warnings, loop 3600,
512 CRASH. A run that matches the control proves nothing on its own; say what window it
covers.

**Commit real changes to `registry.c` before probing, not after.** Reverting it to
revert a probe also reverts whatever genuine work was sitting in that file.
