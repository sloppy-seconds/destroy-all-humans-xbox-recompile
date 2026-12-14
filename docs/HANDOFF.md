# Current state (2026-12-14)

**Start with `issues/`.** That folder is the list of what is needed — one `.md` per
issue, with epics, the format and the definition-of-done standard in
`issues/README.md`. Pick something `status: ready` whose `depends` are closed.
Finished handover snapshots live in `docs/HANDOFF-done.md` and are not current.

Branch `feat/typescript`. Tree clean: no probe in `registry.c` or `CMakeLists.txt`,
nothing from `/var/tmp` committed.

## Where the movement work got to

The movement state machine is **closed**: all seven handlers ported (Closed, Opening,
Active, Sputter, Hit, Inactive, closing) plus the two small vtable slots
(`movement_put_away`, `movement_shutdown`). The state table is static at `0x00247598`,
seven records of `{ crc, 0, handler, 0 }`, handlers stored in at startup by a block at
`0x001AE4B0`.

Also settled this session: `0x0004F5C0` is the **thrust band updater** (four bands at
0.25/0.5/0.75, a different clip per band on animation channel 3), not a generic state
tail; `0x00050690` is the movement constructor and confirms the fsm is 0x18 bytes, so
`+0xD8`/`+0xDC` are its own `current`/`pending` and the next real field is `+0xE4`.

Still open, in `issues/`: **001** `0x00051270` (the per-frame integrator that would
replace `body.ts`'s fitted constants — blocked on **004**, identifying its six vtable
slots), **002** `0x0004FC30` (jetpack, where the fit is weakest), **003** `0x00051680`.

## Two ways this path produced a confident wrong answer

Both are in the definition of done, because nothing warned about either.

A helper passed a vtable pointer where the harness wanted the function at a slot, so
it called a table of pointers as code. Zero warnings, clean log. Caught because both
new routines failed *identically alone*, which pointed at the shared helper, and
because loop count and CRASH count differed from the control run.

Separately, a struct comment claimed a field sat at `+0xDC`; it was inside the
embedded fsm. The code was unaffected by luck. A test that always reads zero can still
produce the same transitions by accident — the run was byte-identical before and after
that fix.

**The lesson is not "read the disassembly harder".** It is that warnings are not
evidence, and the comparison that matters is counters against a control run, with the
observation window stated.

## The rules that bite

AGENTS.md, all of it. The ones that cost the most here: rule 13 (never give a port an
input you made up), rule 10 (bound a write against an external fact, never against a
value derived from the state under test), rule 11 (state the observation window with
every clean result), rule 9 (treat every `Warning:` as blocking), and rule 14 (keep
`issues/` current; write corrections into the doc, not the closed issue).

Before any GPU/APU probe: `docs/reference-criticism.md` § "Before you write a probe".

## Verification commands

```bash
cmake --build build -j16
tools/farm_run.sh <outdir> tools/routes/farm_jetpack.txt 150 \
  DAH_READABLE=on DAH_READABLE_ONLY=<comma-separated VAs>
.venv/bin/python tools/routine_grade.py --va <VA>      # then --write
.venv/bin/python tools/routine_plan.py --coverage <coverage.tsv>
```

`DAH_READABLE_ONLY` restricts which routines run readable, which is how one routine is
isolated. `DAH_GPU_INPUT_FRAMES=<a>-<b>` logs every batch on those flips.
