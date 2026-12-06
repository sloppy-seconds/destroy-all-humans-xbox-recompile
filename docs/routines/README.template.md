# Readable C, routine by routine: the work plan

<!-- README.md is generated from README.template.md by tools/routine_plan.py. Edit the template. -->

Every routine the recompiler lifted from the retail XBE has a line in one of the checklist
files below. The goal for each is a **faithful, readable C version**: same observable
behaviour as the generated C (results, memory writes, x87 rounding, quirks), written the way
a person would write it, with real types and names, and **proven equal by the shadow
harness** on real gameplay, not by reading it twice.

Any agent or person can pick a routine, claim it, do it, verify it and mark it done, without
coordinating beyond the claim. This file is the procedure; the checklist files are the
inventory.

{{COUNTS}} (generated {{DATE}})

## The procedure for one routine

Copy this checklist into your notes for each routine. A routine is **done** only when every
box is ticked.

- [ ] **1. Pick.** Take an unclaimed line, preferring this order: T1 before T2 before T3;
      a routine whose callees are already done before one whose callees are not (bottom-up
      keeps every readable routine calling readable routines); a routine the coverage route
      calls (`route calls` > 0) before one it never calls -- a routine no route reaches
      cannot be verified yet. The **Starter picks** table below is that order, precomputed.
- [ ] **2. Claim.** `tools/routine_plan.py claim 0xVA --owner <you>`, regenerate
      (`tools/routine_plan.py --coverage <file>`), commit `src/readable/manifest.json` and
      `docs/routines/` together. A claim older than 7 days with no commit touching it may be
      taken over.
- [ ] **3. Read it.** The generated C (the `gen` link) is the specification -- it *is* the
      program. Work out arguments and convention (the `CC:` line is the lifter's guess; check
      how callers set up `ecx`/`edx`/the stack and how much the routine pops on `ret`), the
      result channel (eax, x87 ST0, a hidden result pointer, memory only), every memory
      write, and every callee. Read its callers to learn what it is for. Disassemble it when
      the lifted C is unclear: `tools/disasm_va.py 0xVA`.
- [ ] **4. Name it.** Pick an honest descriptive name of our own (`string_crc`,
      `rng_below`). See **Names** below: no names from the 2004 dev build in anything
      committed.
- [ ] **5. Write it.** In `src/readable/<topic>.c` (group related routines: all of one
      class's methods in one file). Three parts:
      - the **readable function**: plain C on typed structs, `GUEST(type, va)` to reach
        guest memory, no `g_eax`/`g_esp` register globals. Structs get field names for what
        the fields mean; unknown fields are `unknown_0x0C`.
      - the **glue** `xxx_glue(void)`: reads the arguments from the guest registers/stack
        (`guest_arg(i)`, `g_ecx`, `g_edx`), calls the readable function, sets the result
        (`g_eax`, `guest_return_st0()`), and pops what the original pops
        (`guest_return(bytes)`).
      - `xxx_writes(GuestRange *, int)`, declaring every guest range the routine may write
        (the harness compares and restores exactly these; return 0 if it writes nothing).
        At most 7 ranges of 512 bytes each: return **-1** when a call would write more,
        and the harness runs only the original for that call. Never declare less than
        is written for a routine that moves data in place -- it would run twice over
        the undeclared part.
      Faithful means faithful: keep a quirk (signed char index, off-by-one, unusual rounding)
      and document it in a comment rather than "fixing" it. Float code runs at x87 extended
      precision under the title's control word: route every intermediate the original
      stores to memory or rounds through `x87_round()`. Watch for stack argument slots
      used as scratch (the original stores a temporary over its own argument): the
      harness compares them, so the readable version must leave the same value there.
      Work out which slot from esp *at that instruction*: a push or pop between the
      prologue and the store moves `[esp+N]` by 4. Partial-register results
      (`sete al`, `mov al, 1`, `xor al, al`, `fnstsw ax`) leave the rest of eax as it
      was, and eax is compared: model them as `(eax & ~0xFF) | bit`, and use
      `x87_compare()`/`x87_status_word()` for x87 compares.
- [ ] **6. Calls out.** A readable routine that calls another routine calls it through
      `guest_call()` (readable.h: pushes the arguments, runs the routine through the normal
      dispatch, so overrides and the harness still apply), or calls the readable function
      directly if the callee is itself readable and verified. Never call a `sub_XXXXXXXX`
      with hand-made register state you have not checked against the original call site.
      Registers the original still holds across a call are inputs to it: if the callee
      leaves eax alone, set `g_eax` to what the original would have there before
      `guest_call`.
- [ ] **7. Register it.** In `src/readable/registry.c`: declare the lifted `sub_XXXXXXXX`
      and your glue/writes, add one row to `k_routines` (VA, name, lifted, glue, result
      kind, writes). Add your file to `CMakeLists.txt` (with the other `src/readable/`
      files). Fill `name`, `file`, `convention`, `summary` in the manifest entry; set
      `"state": "written"`.
- [ ] **8. Build clean.** `cmake --build build -j16` with no new warnings.
- [ ] **9. Shadow-verify.** A headless run of a route that calls it, with
      `DAH_READABLE=shadow` (optionally `DAH_READABLE_ONLY=0xVA`), at least **300 s**
      (see "Running a verification"). Pass: `calls` > 0 and `mismatches=0` in the last
      `[READABLE] summary` line, and no `Warning:` lines that were not there before.
      `skipped=N` counts calls run as the original only (nested too deep, or `writes`
      returned -1); they are not in `calls`. Report it when it is not 0.
- [ ] **10. Negative control.** Same run with `DAH_READABLE_BREAK=0xVA` for ~60 s: every
      call must be reported as a mismatch. If not, the comparison is not looking at the
      channel your routine uses (wrong result kind, missing `writes`) -- fix that first.
- [ ] **11. Alive with it on.** A `DAH_READABLE=on` run of the same route reaches the same
      place (compare a `DAH_SHOT_LOOP` screenshot with a shadow-mode one).
- [ ] **12. Record and mark done.** `tools/routine_plan.py record <run>/log --route <name>
      --window <secs>` stores the evidence in the manifest (state `verified`); regenerate;
      commit the source, registry, CMake, manifest and checklist together. Commit message:
      `readable: <name> (0xVA) -- <N> calls, 0 mismatches, <route> <secs> s`.

If shadow mode reports mismatches: the report prints the entry registers and both results.
The generated C is right by definition (it is what the game runs); find what your version
does differently. A mismatch you cannot explain is not "close enough": leave the state at
`written` and write what you found in the manifest `summary`.

## Running a verification

```bash
OUT=/var/tmp/dah-verify; mkdir -p $OUT
env -u WAYLAND_DISPLAY -u DISPLAY RECOMP_HEADLESS=1 DAH_GPU_NOWIN=1 \
    DAH_GPU_SDL3=1 DAH_GPU_DRAW=1 RECOMP_MISSING_FILES=1 DAH_INTRO=0 \
    DAH_ROUTE=tools/routes/farm_from_title.txt \
    DAH_SHOT_DIR=$OUT DAH_SHOT_LOOP=3571,6000 \
    DAH_COVERAGE=$OUT/coverage.tsv \
    DAH_READABLE=shadow \
    timeout 300 ./build/dah_recomp > $OUT/log 2>&1
grep '\[READABLE\]' $OUT/log | tail -20
grep -c 'Warning:' $OUT/log
```

- `DAH_ROUTE` replays a pad script timed by the title's frame counter; the same file drives
  the xemu reference (`tools/xemu_lab.py`). Routes live in `tools/routes/`. A routine that
  only runs in another part of the game needs a route that goes there: write one and add it
  to that directory.
- `DAH_COVERAGE` writes `VA<TAB>calls` for every routine the run called; feed it to
  `tools/routine_plan.py --coverage <file>` to refresh the `route calls` column.
- `DAH_READABLE_ONLY=0xA,0xB` restricts the harness to those routines (the others run the
  generated code).
- Always state the window with the result ("0 mismatches, 1.2 M calls, 300 s farm route").

## What the harness compares, and what it cannot see

Compared on every call: esp after return, the callee-saved registers (ebx, esi, edi, ebp),
eax for an integer result, ST0 and the x87 stack depth for a float result, every byte of the
declared write ranges, and the caller's argument area on the stack. ecx, edx and the flags
are scratch in every convention the title uses and are not compared.

Not seen: a write outside the declared ranges (declare generously -- a whole struct, not the
one field you think changes), and side effects through callees that touch memory you did not
declare. A routine with callees must declare what its callees write too, or be verified
after its callees are readable.

## Tiers

{{TIERS}}

Flags on each line: `leaf` or `depth N` (longest chain of direct callees), `indirect calls`
(virtual or function-pointer calls: you need to know the possible targets), `x87` (floating
point: mind the rounding), `hw` (port I/O, rdtsc, cpuid: these talk to the toolkit, not the
guest). `callers` counts direct call sites in the lifted code (indirect callers are not
counted).

## What to skip

- **Library sections** (`lib-*` files: D3D, XGRPH, DSOUND, XPP, XMV, Bink). Microsoft XDK and
  RAD middleware linked into the title. The toolkit already replaces or emulates much of it,
  readable versions add little, and its licensing is not ours. Deferred; listed for
  completeness.
- **Library code inside `.text`.** `.text` also holds the C runtime, Havok, D3DX and
  Lua 4.0 (Lua's source is public: a calibration oracle, not a target). Routines with a
  Ghidra name (shown on the line) are library/CRT matches: skip them. Many without one are
  library code too: the CRT from about 0x00139A00 to 0x00145000 (`_ftol2` 0x00139AF0, the
  stack probe 0x00139D50, `acos` 0x0013ACB4, `fmod` 0x0013B596) -- just after the game's
  own Lua glue (0x00139270-0x001394B0), D3DX's SSE math (0x0014358B), Havok's collision
  code (ray-hit collectors and shape accessors around 0x00138000 and 0x0014A000), Lua's
  core around 0x00190000-0x0019FFFF, and the XDK timeout helper 0x000B40B4. When in
  doubt, skip. Whoever has the local status page
  (`tools/routine_status.py`) can see more of the split; check it before claiming a large
  `.text` routine.

## Names

The repository never contains names that come from the 2004 dev build (its symbol files,
its TSVs, its function names), not even in comments or commit messages. Its legal status is
undecided and it stays gitignored under `references/old-builds/`. If you have it locally you
may *read* it to understand a routine; then choose your own descriptive name. Ghidra names
in `analysis/` and names we invent are fine.

## Starter picks

Unclaimed T1/T2 routines in `.text` without a library name, that the coverage route calls,
most direct callers first. {{COVERAGE}}

{{PICKS}}

## Checklist files

{{FILES}}

## Tools

| tool | what |
|---|---|
| `tools/routine_plan.py` | regenerates this directory; `claim` and `record` subcommands |
| `tools/disasm_va.py` | disassembles one routine from the retail XBE |
| `tools/routine_status.py` | local HTML status page (`build/status/index.html`, gitignored; may show dev-build names) |
| `tools/xemu_lab.py` | isolated xemu running the retail game on the same route: reference frames and memory |
| `src/readable/` | the readable routines, the harness (`registry.c`), helpers (`readable.h`) |
| `docs/readable-c-plan.md` | how the harness came about, first results, known limits |
