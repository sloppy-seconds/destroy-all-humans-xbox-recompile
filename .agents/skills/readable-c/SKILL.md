---
name: readable-c
description: Write a faithful, readable C version of a lifted routine (src/recomp/gen sub_XXXXXXXX) and get it verified. Use when asked to port, rewrite, decompile or make readable a routine of the title, or to work a line of docs/routines/. The routine is done only when tools/readable_check.py says PASS.
---

# Readable C, one routine at a time

You turn one lifted routine into plain C that a games programmer would be happy to read,
**and prove it computes exactly the same thing**. The proof is not your judgement: it is
`tools/readable_check.py`, which runs your version and the lifted one on real calls of the
game and compares every result and every byte they write. You are done when it prints
`[PASS]` for your routine. Not before, and not "nearly".

Full procedure and the readability standard: `docs/routines/README.md`. This page is the
short contract. If the two disagree, the README wins; tell the person.

## The contract

You write, and only write:

1. **`src/readable/<topic>.c`**: three parts per routine.
   - the **readable function**: plain C over typed structs from `src/readable/types/`,
     `GUEST(type, va)` to reach guest memory. No `g_eax`/`g_ecx`/`g_esp`, no raw
     `GUEST_U32(x + 0x1C)`, no float bit patterns.
   - the **glue** `<topic>_glue_<name>(void)`: reads arguments (`g_ecx`, `guest_arg(i)`),
     calls the readable function, sets the result (`g_eax`, or the x87 stack), pops what
     the original pops (`guest_return(bytes)`). No logic.
   - the **writes** function `<topic>_writes_<name>(GuestRange *out, int max)`: every
     guest range the routine may write, from the entry state. 0 if it writes nothing.
2. **One row** in `k_routines` in `src/readable/registry.c` (VA, name, lifted, glue, result
   kind, writes), plus the `extern` declarations beside it.
3. Your file in `CMakeLists.txt` with the other `src/readable/` files, if it is new.
4. Your **manifest entry** in `src/readable/manifest.json`, by hand (see "Recording").

`readable_check.py` refuses to run if anything else in the working tree is changed.

## Never

- Never edit `src/recomp/gen/`, `third_party/`, or another routine's code. The lifted code
  is the specification: if it looks wrong, it is still right.
- Never run `tools/routine_plan.py record`, `tools/routine_plan.py` without `--coverage`,
  or `tools/routine_grade.py --write`. Each rewrites hundreds of unrelated entries.
- Never "fix" a quirk (an off-by-one, a signed index, odd rounding). Keep it and say
  `(kept)` in a comment.
- Never call a lifted `sub_XXXXXXXX()` directly from the readable function. Call out
  through `guest_call()` (readable.h), or call another routine's readable function if it
  is already verified.
- Never make `writes` return -1 to get past a check. -1 means "this call writes more than
  the harness can hold" and the call is then not compared at all; the check fails a
  routine whose calls are mostly skipped.
- Never use names from the 2004 development build. Names are our own, descriptive.

## The loop

```bash
# 1. read the specification: the lifted C, and who calls it
.venv/bin/python tools/recomp_query.py def sub_000F34D0
.venv/bin/python tools/recomp_query.py callers sub_000F34D0
.venv/bin/python tools/disasm_va.py 0xF34D0        # when the lifted C is unclear

# 2. write it (contract above), then check. Fast: replays stored calls, ~10 s a routine
.venv/bin/python tools/readable_check.py 0xF34D0
```

Read every `[FAIL]` line: it names the step and what to do. Fix, re-run, repeat.
Several routines go in one command: `readable_check.py 0xA 0xB 0xC`.

- `no replay result` / `NO-CASES`: the corpus has no calls of this routine. Add
  `--capture` (one game run of about 5 minutes), then plain runs are fast again.
- `NOT-REPLAYABLE` / `PASS-THIN`: the routine reads state outside guest memory (a kernel
  object, a device). Use `--live` for it.
- `BLIND`: a void routine declared no write range on some path. Declare the object it
  changes on every path, even where this call leaves it alone.
- A `MISMATCH` report shows the entry registers and both results. The lifted result is
  right by definition: find what yours does differently.

When the batch passes the fast check, the **gate** is the live run (about 12 minutes for
the whole batch, so collect several routines first):

```bash
.venv/bin/python tools/readable_check.py --live 0xA 0xB 0xC
```

## The five traps (each has cost someone a day)

1. **Partial registers.** `sete al`, `mov al, 1`, `xor al, al` change the low byte only;
   the rest of eax is whatever was there, and eax is compared. Write
   `g_eax = (g_eax & ~0xFFu) | (result ? 1u : 0u);` in the glue, or use result kind
   `RET_AL` when callers only read al.
2. **x87 precision.** The title runs the FPU at 24-bit precision. Every intermediate the
   original stores or rounds goes through `x87_round()` (`x87_add`, `x87_mul` ... in
   readable.h). A plain `float` expression in C gives a different last bit, and the
   check will find it.
3. **Arguments used as scratch.** The original may store a temporary over its own stack
   argument (`[esp+4]`), and the caller's argument area is compared. Leave the same value
   there (see `lod_index` in small.c: the quotient left in the distance's slot). Count
   esp at *that* instruction: every push in between moves `[esp+N]` by 4.
4. **Declared writes.** Declare generously: the whole struct, not the one field you think
   changes. An undeclared write is invisible to the live check, and a void routine with
   nothing declared makes the negative control blind.
5. **Calls out.** If the original still holds a value in a register across a call (eax
   unchanged by the callee, say), that register is an input to the callee: set it before
   `guest_call`, exactly as the original had it.

## Readability (what the grade checks, and what it cannot)

`readable_check.py` runs `tools/routine_grade.py --va`: **R1 fails** (registers, offsets or
addresses left in the readable function, logic in the glue). **R2 passes** with a
warning: typed and clean, but some names are placeholders (`unknown_0x0C`) because the
owning object is not understood yet. That is acceptable: say what is unknown in the
manifest `summary`. A naming pass over the whole subsystem makes it R3 later.

What the tool cannot judge, you must: the opening comment says what the routine does
**in game terms** in one to three lines; every float formula is written out in a comment;
the function is under 40 lines; it lives in its subsystem's file, not `leaves.c`.

## Recording (by hand)

Add or update only your routine's entry in `src/readable/manifest.json`:

```json
{ "va": "0x000F34D0", "state": "verified", "owner": "<you>", "claimed": "<date>",
  "name": "lod_index", "file": "src/readable/small.c", "convention": "thiscall; eax",
  "summary": "the detail level for a distance; ...",
  "verified": { "calls": 1234567, "mismatches": 0, "route": "farm_from_title",
                "window_s": 300, "date": "<date>" } }
```

`state` is `verified` only after `--live` passed; after the fast check alone it is
`written`. Copy `calls` from the `[READABLE]` summary line in
`/var/tmp/dah-check/shadow.log`. Then commit your files together:

```
readable: lod_index (0xF34D0) -- 1234567 calls, 0 mismatches, farm_from_title 300 s
```

Check `git diff --stat` before committing: your `.c` file, `registry.c`, maybe
`CMakeLists.txt`, `manifest.json`, and nothing else.

## When you are stuck

A mismatch you cannot explain is not "close enough". Leave `state` at `written`, write
what you found in the manifest `summary` (which calls, which channel differs, what you
tried), commit that, and stop. A clear note is a useful result; a forced pass is not.
