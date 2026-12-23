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
   kind, writes), and **all three** declarations on one line next to the other
   one-line declarations near the top of the file, the lifted routine included:
   `void sub_001A7480(void); void view_glue_draw_list_append(void); int view_writes_draw_list_append(GuestRange *, int);`
   (a missing `sub_` declaration is the commonest build failure).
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
  is already verified. Those are `static`: put your routine in the same file as the one
  it calls (that is the right file anyway); do not add headers to reach across files.
- Never make `writes` return -1 to get past a check. -1 means "this call writes more than
  the harness can hold" and the call is then not compared at all; the check fails a
  routine whose calls are mostly skipped.
- Never use names from the 2004 development build. Names are our own, descriptive.
- Never run the system `python3`, not even for a one-line edit: always `.venv/bin/python`.
- Never rename with a file-wide `sed`: it rewrites other routines' code too. Before
  adding a name (type, `#define`, helper) `grep -nw` it in the file; after any edit,
  `git diff src/readable | grep '^-[^-]'` must show only lines you meant to change.
- Never turn a host pointer back into a guest address: `(uint32_t)(uintptr_t)&t->field`
  is the host address truncated, plausible in its low bits and wrong. A guest address
  is guest arithmetic: `self + offsetof(Struct, field)`. A float passed by value on the
  stack is its bits at `guest_arg(i)` (`memcpy` into a float), not a pointer to one.
  An array of guest pointers is `uint32_t[]`: `GUEST(T, GUEST(const uint32_t, arr)[i])`,
  never `T *[]` (8 bytes a slot on the host: it compiles and crashes).
- Never guess a constant or a table: `tools/read_va.py 0x225C28` (`tools/read_va.py
  0x6F3D4 6 --as dword` for a 6-entry jump table; an SSE operand is 16 bytes: read all
  four lanes, a "mask" may be `~0 ~0 ~0 0`, not an abs mask) reads the image; past a section's file data it says "written at run time".
  `--as string` prints a C string. The common floats have names in readable.h (`GAME_FLOAT_1_VA` ...). Do not assume a
  file includes `<string.h>` or `<stdbool.h>`: add what you use.
- Never share a glue between registry rows: one glue per row. The grade counts every
  other function as readable code, so shared logic takes plain C arguments and never
  touches `g_eax`, `g_ecx` or `guest_arg`. Another routine's public writes function
  (`leaves_writes_...`) may be called from yours: declare it `extern` in your file, and two
  rows may share one writes function when they write the same ranges (declare it on the
  first row's declaration line; the second row's line omits it). A writes
  function only reads: never store to guest memory or change `g_ecx`/`g_esp` in one.
  To reuse a callee's ranges with different inputs, split its writes into a helper
  taking plain arguments (`link_pool_release_chain_ranges` in lists.c) and call that.
  When the helper does not exist yet, write your own in your file: never edit another
  routine's code (the reviewer may move it into a shared helper later).
- Never pass `g_edx` to `guest_call` from the readable function (the grade fails it):
  `guest_thiscall` carries edx through. Before writing a loop a callee already does,
  look for its readable twin: `grep -n "0x00<VA>" src/readable/*.c`; a few are exported
  through `types/*.h`. A callee that takes no `this`: `guest_thiscall(va, 0, n, args)`
  with ecx as the original has it at the call (read in the glue, passed in as an
  argument: never a made-up 0), edx passing through as the original leaves it.
  `args` holds argument values, guest addresses for pointers, never host pointers.
- Never name a type or a writes function without `grep -nw "Name" src/readable/*.c
  src/readable/types/*.h` first (`vecmath_writes_arg0_vec2` already existed: reuse it): a name used earlier in the same file clashes too (`CountedTarget` in small.c).
- A routine whose only writes are its own frame (a callee's output into a local)
  declares 0 ranges and compares eax (`RET_INT`/`RET_AL`). A `lea eax,[esp+N]; push eax`
  that points into your own argument area is trap 3: the glue passes that slot's guest
  address, and the slot's final value is compared. To see a small routine whole,
  `tools/disasm_va.py 0x<VA>` is quicker than the lifted C.
- Never pick `RET_AL`/`RET_VOID` without reading what each caller does after the call:
  `.venv/bin/python tools/recomp_query.py callers 0x<VA>`, then for each
  `tools/disasm_va.py 0x<caller> | grep -A4 "call.*0x<va>"` (`test al,al` reads al
  only; a `mov`/`push` of eax, or a `ret` that hands it up, reads all of it). No static
  callers (reached only through a vtable): nothing says which part is read, so use
  `RET_INT` and reproduce all of eax (`g_eax = (g_eax & ~0xFFu) | v` for `mov al`).
- A constant routine (`return 1`) still has a readable function; logic in the glue
  fails R1. Compiler idioms are plain C: `imul 0x2AAAAAAB` + shifts is a signed `/ 12`,
  `sar` on a signed value is a floor shift, not `/`; `cdq; sub eax, edx; sar eax, 1` is
  a signed `/ 2` (towards zero), the midpoint of a binary search.
- Never use a file's private helper you have not read. Declare ranges with
  `add_write_range(out, max, n, va, len)` from readable.h (returns the new count);
  `containers.c`'s local `add_range` looks similar and returns 0/-1 instead.

## The loop

```bash
# 1. read the specification: the lifted C, and who calls it. `def` prints where the
#    body is (file:line); read it there (sed -n), or disassemble.
#    Count stack offsets from entry: argument i is [esp+4+4i] at entry; each push or
#    `sub esp, N` before the read adds 4 (or N). Check the mapping against a [REPLAY]
#    line: a hash-like value where you expect a pointer means the count is wrong.
.venv/bin/python tools/recomp_query.py def sub_000F34D0
.venv/bin/python tools/recomp_query.py callers sub_000F34D0
.venv/bin/python tools/disasm_va.py 0xF34D0        # when the lifted C is unclear

# 2. look for a twin before writing: the same shape may already be readable
grep -rn "0x<offset>\|<what it does>" src/readable/*.c | head
.venv/bin/python tools/recomp_query.py callees sub_000F34D0   # readable callees to reuse
grep -n "0x000D7AA0u" src/readable/registry.c   # per callee: the card's "not readable"
                                                # tag may be stale; the registry is not

# 3. write it (contract above), then check. Fast: replays stored calls, ~10 s a routine
.venv/bin/python tools/readable_check.py 0xF34D0
```

Read every `[FAIL]` line: it names the step and what to do. Fix, re-run, repeat.
Several routines go in one command: `readable_check.py 0xA 0xB 0xC`. A corpus captured
into its own store is named with `--store /var/tmp/dah-replay/<route>`; that store's
name is the route you record in the manifest.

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

**Which file.** The subsystem's file: where its callers' or callees' readable versions
live (`recomp_query.py callers/callees`, then `grep -l` their names in `src/readable/`).
One-field accessors and other one-liners go in `small.c` beside the others: no new file
for one trivial routine. Nothing related readable yet and the routine has substance: a
new `src/readable/<topic>.c` (add it to `CMakeLists.txt`), never `leaves.c`.

**What is compared.** esp after return; ebx, esi, edi, ebp; the result (eax, al or ST0, by
the row's result kind); every byte of the declared write ranges, the caller's argument
area, and (in replay) all of guest memory outside the routine's own stack frame. ecx,
edx and the flags are scratch in every convention the title uses and are not compared:
the lifted code setting `g_eflags` or clobbering edx is not something to copy.

## The five traps (each has cost someone a day)

1. **Partial registers.** `sete al`, `mov al, 1`, `xor al, al` change the low byte only;
   the rest of eax is whatever was there, and eax is compared. Write
   `g_eax = (g_eax & ~0xFFu) | (result ? 1u : 0u);` in the glue, or use result kind
   `RET_AL` when callers only read al.
2. **x87 precision.** The title runs the FPU at 24-bit precision. Every intermediate the
   original stores or rounds goes through `x87_round()` (`x87_add`, `x87_mul` ... in
   readable.h). A plain `float` expression in C gives a different last bit, and the
   check will find it. A routine ending in `fnstsw ax` (a compare) leaves eax as residue:
   the status word in the low half, whatever was in ax's upper half above it. Worked
   example: `tween_advance` in geometry.c (eax = the float's high bits | the status of
   the compare with 1.0, from `x87_compare` + `x87_status_word`, or
   `x87_compare_pushed` when the compare is against a pushed value). Branches on a
   compare (`fcom; fnstsw ax; test ah, N; jcc`): N=0x01 is "below or unordered",
   0x40 "equal or unordered", 0x41 "below, equal or unordered"; 0x05 with `jp` is
   "unordered or below" via the parity flag. Write the C comparison so NaN takes the
   same branch as the original (`!(a >= b)`, not `a < b`, for 0x01 + `jne`). SSE is the
   same: `comiss a, b` then `jbe` jumps when `!(a > b)`, `jb` when `!(a >= b)` (NaN
   jumps); `ja`/`jae` are `a > b` / `a >= b` (NaN falls through).
3. **Arguments used as scratch.** The original may store a temporary over its own stack
   argument (`[esp+4]`), and the caller's argument area is compared. Leave the same value
   there (see `lod_index` in small.c: the quotient left in the distance's slot). At entry
   stack argument i is at `g_esp + 4 + 4*i` (what `guest_arg(i)` reads). Inside the
   routine, after k pushes, the same slot is `[esp + 4 + 4*i + 4*k]`: so a store to
   `[esp+0x10]` after 2 pushes is argument (0x10 - 4 - 8) / 4 = 1.
4. **Declared writes.** Declare generously: the whole struct, not the one field you think
   changes, and any argument slot the routine stores into (trap 3), even on paths where
   it does not. Declare what the callees write too (a random draw advances the
   generator's state: declare it). Never declare the routine's own locals below the
   stack pointer. The fast check fails both (`UNDECLARED`, with the address). An undeclared write is invisible to the live check, and a void routine
   with nothing declared makes the negative control blind. A routine that does nothing
   at all (a bare `ret 8`): register it `RET_INT` and leave eax alone in the glue, so
   the control can flip eax (the caller's eax passes through: say so in a comment).
   A glue that sets `g_eax` needs a row that compares it: `RET_INT`, never `RET_VOID`,
   even when the callers ignore it (`RET_VOID` leaves eax unchecked; the check fails it).
   A struct with fields you do not know: declare `sizeof` the whole struct. An array
   whose length comes from the data declares its real length; past the harness limit the call
   is skipped, and more than 1 call in 10 skipped fails the live gate. A glue that
   leaves eax alone (callers ignore it, the original's is path-dependent residue): the
   row is `RET_VOID`, but then some range must be declared on every path, and better a
   data range than only an argument slot, or the control is blind.
   A `RET_INT`/`RET_AL` routine whose eax above al is residue: every call the original
   makes before returning shapes it, getters included. Reading a global on the host
   instead of calling the guest's one-line getter (`mov eax, [g]; ret`) drops the eax
   that getter leaves when a later callee returns without changing it. Replay can miss
   this (active_slot_claim 0xCFC00 passed 8/8 and failed 2 of 99 live): when residue
   matters, make each of the original's calls through `guest_thiscall`.
   An eax that is a stack address (a callee returning the pointer to a local it was
   given) is compared too: put that local at the original's address, counted from entry
   (pushes and `sub esp` before it; `and esp, -16` makes it `((entry - 4) & ~15) - size`).
   The harness holds 512 ranges (`READABLE_MAX_RANGES`) covering at most 32 KB together
   (`READABLE_SNAP_BYTES`): a word in each of 300 list members fits. A routine that can write more in one call
   (a pass over a long array) cannot be verified yet: give it up and report it. Never
   declare part of what it writes: shadow mode restores only the declared ranges before
   running your version, so a partial declaration makes it run on data the original
   already changed. That passes replay (which restores all memory) and fails live.
   A callee that dispatches through a vtable (`call [eax+4]` on an object of unknown
   class) writes whatever the handler writes: never size the object from an UNDECLARED
   address you saw in replay (a 0x40-byte guess failed live, 14 calls in 4859). Declare
   it only from a fact: the size the constructor or the allocator gives. Without one,
   give the routine up and report it. Walking the guest's own links from the entry
   state (a list, a face graph's twin edges) in the writes function is a fact, not a
   guess: declare what the walk reaches and return -1 past a cap you state. The same goes for a callee that pushes to the D3D
   push-buffer (`D3DDevice_*`: its MakeSpace path moves the write pointer). The card
   says so: "reaches indirect calls" / "reaches D3D" puts a routine in hard.
5. **Calls out.** `guest_call` and `guest_thiscall` leave `g_ecx`/`g_edx` as the callee
   left them: read every register input (`self = g_ecx`) at the top of the glue, before
   the readable function runs, never after (a constructor returning `g_ecx` returned the
   callee's value that way, three times in one batch; quat_interp's glue copied its
   result out through `g_ecx` after the trig calls, wrote 16 bytes to guest address 0 on
   every call, and passed nothing for five days because nobody re-gated it after the
   edit). Editing a verified routine, even its glue, means gating it again. If the original still holds a value in a register across a call (eax
   unchanged by the callee, say), that register is an input to the callee: set it before
   `guest_call`, exactly as the original had it, all 32 bits: a `mov cx, ...` leaves
   ecx's top half whatever it was, and replay matches ecx exactly. When the callee has a
   readable twin, calling it directly avoids the question. A routine that tail-jumps on
   with its own arguments: `guest_thiscall(va, ecx, nargs, args)` with the same arguments,
   then `guest_return(4 * nargs)` (the callee's `ret` popped them for both). When the
   callee stores into its argument slots (scratch), that copy hides the stores: use
   `guest_tail_jump(va, ecx)` and no `guest_return` (readable.h says why). A callee that
   takes the address of a local: the glue lowers `g_esp` below the local before the
   call and restores it before `guest_return` (`view_project_point` in view.c); the
   readable function never touches `g_esp`. A callee that stores one of its own
   uninitialised locals (only a byte of it set) copies stack residue into memory: the
   replay shows one odd word on the heap. Put the callee's frame where the original's
   was: the glue lowers `g_esp` by the original's pushes before the call (`follow_focus`
   in lists.c). Read every `guest_arg()` first: it is
   relative to `g_esp`. Replay and shadow run callees for real (only
   `DAH_READABLE=trace` answers them from a recording), so a callee that writes a
   local through a pointer works as long as the local sits in your frame. Pushed arguments: the last push before the
   call is argument 0. A pushed value is the value, not a pointer to it, even when the
   compiler builds it through `mov ecx, esp; mov [ecx], v`.

Inputs in other registers (eax, esi, edx: the compiler's own conventions) are read in
the glue (`g_esi`) and passed to the readable function as ordinary arguments. Plain C
`float` arithmetic is exact for SSE (`-ffp-contract=off`); only x87 needs `x87_round`.

## Readability (what the grade checks, and what it cannot)

The grade reads your code literally. It fails (R1) any number used as an offset or stride
in the readable function, `table + 16u * i` as much as `GUEST_U32(x + 0x1C)`: index a typed
array, and when an address is the result write `sizeof`/`offsetof`. It warns (R2) on
instruction words in comments of the readable function (`eax`, `ret 8`, `esp`): say what
the routine returns and pops in the glue's comment instead. A comment is charged to the
function below it, so a comment above a helper counts as the helper's. A residue the original
leaves only on some paths is the glue's to write: the readable function returns what
happened (a `bool *`), the glue does the store under that one `if`.

`readable_check.py` runs `tools/routine_grade.py --va`: **R1 fails** (registers, offsets or
addresses left in the readable function, logic in the glue). **R2 passes** with a
warning: typed and clean, but some names are placeholders (`unknown_0x0C`) because the
owning object is not understood yet. That is acceptable: say what is unknown in the
manifest `summary`. A naming pass over the whole subsystem makes it R3 later.

What the tool cannot judge, you must: the opening comment says what the routine does
**in game terms** in one to three lines; every float formula is written out in a comment;
the function is under 40 lines; it lives in its subsystem's file, not `leaves.c`.

## Recording

`src/readable/manifest.json` holds one entry per line. Add yours with
`tools/readable_manifest.py add 0xF34D0 --name ... --file ... --convention ...
--summary ... --cases 13 --owner <you> --route <the store's route>` (it appends one line, fixes the comma, refuses a
duplicate and checks the file parses; `verify <live output>` marks routines verified).
Never re-dump the whole file. The `[RUN] replay: 900 s` line
is a timeout, not a time taken. After
the fast check passes, the entry is `written`, with the case count the `[PASS]` line
printed (`13 of 14 cases`: record the usable count, 13; an unfaithful call is one the
replay cannot reproduce, not a failure):

```json
{"va": "0x000F34D0", "state": "written", "owner": "<you>", "claimed": "<date>", "name": "lod_index", "file": "src/readable/small.c", "convention": "thiscall 1p; ret 4; eax", "summary": "the detail level for a distance; ...", "replay": {"cases": 16, "mismatches": 0, "route": "farm_from_title", "date": "<date>"}}
```

After `--live` passes, `state` becomes `verified` and a `verified` block is added, with
`calls` from the `[PASS]` line:
`"verified": {"calls": 1234567, "mismatches": 0, "route": "farm_from_title", "window_s": 300, "date": "<date>"}`.
Check the file still parses: `.venv/bin/python -c "import json; json.load(open('src/readable/manifest.json'))"`.
Then commit your files together:

```
readable: lod_index (0xF34D0) -- 1234567 calls, 0 mismatches, farm_from_title 300 s
```

Check `git diff --stat` before committing: your `.c` file, `registry.c`, maybe
`CMakeLists.txt`, `manifest.json`, and nothing else.

## When you are stuck

A mismatch you cannot explain is not "close enough". Leave `state` at `written`, write
what you found in the manifest `summary` (which calls, which channel differs, what you
tried), commit that, and stop. A clear note is a useful result; a forced pass is not.
