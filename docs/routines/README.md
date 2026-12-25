# Readable C, routine by routine: the work plan

<!-- README.md is generated from README.template.md by tools/routine_plan.py. Edit the template. -->

Every routine the recompiler lifted from the retail XBE has a line in one of the checklist
files below. The goal for each is a **faithful, readable C version**: same observable
behaviour as the generated C (results, memory writes, x87 rounding, quirks), written the way
a person would write it, with real types and names, and **proven equal by the shadow
harness** on real gameplay, not by reading it twice.

Proven equal is half of it. The other half is the **readability standard** below: the
bar is code a lead games programmer would be proud to put their name on, not commented
disassembly. A routine that passes the harness but reads like the lifted C is verified,
not finished.

Any agent or person can pick a routine, claim it, do it, verify it and mark it done, without
coordinating beyond the claim. This file is the procedure; the checklist files are the
inventory.

12679 routines lifted · readable C: 3310 verified, 375 written, 1 claimed (`src/readable/manifest.json`, 2026-12-25; the tables below are from 2026-12-15 and were not regenerated) · game-side tiers (.text and other non-library sections): T1 3302, T2 995, T3 7028, T4 104

## The procedure for one routine

Copy this checklist into your notes for each routine. A routine is **done** only when every
box is ticked.

- [ ] **1. Pick.** Prefer a **whole class or subsystem** over a scattered routine: a
      struct and all the methods that touch it, done together, are what make names and
      field names knowable (a lone leaf only ever learns "the dword at +0x0C"). Within
      that, take an unclaimed line in this order: T1 before T2 before T3;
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
- [ ] **5. Write it** to the **readability standard** below (read it once before your
      first routine). In `src/readable/<topic>.c` (group related routines: all of one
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
        At most `READABLE_MAX_RANGES` (512) ranges of up to 512 bytes, 32 KB together
        (`READABLE_SNAP_BYTES`): return **-1** when a call would write more,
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
      (see "Running a verification"). Pass: `calls` > 0 and `mismatches=0` in the
      `[READABLE] final` line, no `[READABLE] MISMATCH` line for it, and no `Warning:`
      lines that were not there before. Not the last `summary` line: it prints at most
      every 30 s and only when a compared routine runs, so it can stop short of a
      routine's last calls (a burst during a load read as 0 calls, and a mismatch after
      it was not counted, until 2026-12-20). `timeout`'s SIGTERM prints the `final` line.
      `skipped=N` counts calls run as the original only (nested too deep, or `writes`
      returned -1); they are not in `calls`. Report it when it is not 0.
- [ ] **10. Negative control.** Same run with `DAH_READABLE_BREAK=0xVA` for ~60 s: every
      call must be reported as a mismatch. If not, the comparison is not looking at the
      channel your routine uses (wrong result kind, missing `writes`) -- fix that first.
- [ ] **11. Alive with it on.** A `DAH_READABLE=on` run of the same route reaches the same
      place (compare a `DAH_SHOT_LOOP` screenshot with a shadow-mode one).
- [ ] **12. Readability review.** Read the readable function cold, without the lifted C
      beside it, and go through the **review checklist** at the end of the standard. Fix
      what fails and re-run step 9 (a refactor can break equivalence; the harness is the
      net). Then `tools/routine_grade.py --va 0xVA` runs the mechanical checks. When it
      says `R3?`, a person who has read the routine cold records the review with
      `tools/routine_grade.py review 0xVA --by <who>`. R3 is the target; R2 is acceptable
      only with a note in the `summary` saying what is still unknown.
- [ ] **13. Record and mark done.** `tools/routine_plan.py record <run>/log --route <name>
      --window <secs>` stores the evidence in the manifest (state `verified`); regenerate;
      commit the source, registry, CMake, manifest and checklist together. Commit message:
      `readable: <name> (0xVA) -- <N> calls, 0 mismatches, <route> <secs> s`.

If shadow mode reports mismatches: the report prints the entry registers and both results.
The generated C is right by definition (it is what the game runs); find what your version
does differently. A mismatch you cannot explain is not "close enough": leave the state at
`written` and write what you found in the manifest `summary`.

## The readability standard

The test: a lead programmer who has never seen the lifted code opens the file and
understands what each routine does, for which object, and why -- and would accept it in a
code review on a shipping game. Faithfulness is not traded for this: every quirk stays.
What changes is where things live and what they are called.

### Two layers, kept apart

Every routine has a **readable function** and a **glue** function. They do different jobs
and must not leak into each other.

- **The readable function is game code.** Typed parameters (`Actor *actor`, `float dt`),
  struct fields, named constants, a typed return value. It never touches `g_eax`, `g_ecx`,
  `g_edx`, `g_esp` or the x87 stack, and never mentions a register, an instruction or a
  flag. If you could not paste it into a C codebase that has never heard of the Xbox, it
  is not finished.
- **The glue is the calling convention.** Arguments from `g_ecx` / `guest_arg(i)`, the
  result to `g_eax` / `guest_return_st0()`, the pop, and *all* register residue the
  original leaves behind (a status word in eax, a pointer's upper bits under `al`, a
  value left in ecx that a caller is known to read). Residue gets one comment saying why
  it is there.

### Types and fields

- **Every object a routine reads or writes is a struct**, not a base address plus offsets.
  `GUEST_U32(self + 0x0C)` in a readable function is a defect. Declare the struct, even
  if most of it is `uint8_t unknown_0x10[0x30]`, and add a `_Static_assert(offsetof(...))`
  for each named field so a wrong layout fails the build, not the harness.
- **Structs that recur live in one header** (`src/readable/types/*.h`, one per
  subsystem), never re-declared per file. When a second routine touches the same object,
  extend the shared struct; do not start a parallel one.
- Field names say what the field *means* (`parent`, `ref_count`, `cooldown_s`), not
  where it is (`field_0c`). Unknown fields stay `unknown_0xNN` -- honest beats invented.
- Guest pointers inside structs are `uint32_t` (they are 32-bit guest addresses); give
  them a name that says what they point to (`parent_va`) and reach them with a typed
  accessor (`GUEST(Node, n->parent_va)`), not by hand at each use.
- Floats are floats: `1.0f`, not `0x3F800000`. Bit patterns only where the original
  produces one a float literal cannot (and then a comment: `0x3F000010`, "0.5 with a low
  bit set -- the original ORs 0x10 in").
- Booleans are `bool` in the readable function; the glue converts to whatever eax holds.

### Names

- **Routines are named for what they do to what**: `transform_node_init`,
  `actor_is_alien`, `cooldown_elapsed`. A name containing an address or an offset
  (`construct_23a35c`, `global_250a9c_field_fc`, `kind_d8_is_one_of_two`) is a
  placeholder: allowed while the owner object is unknown, and listed as debt (grade R1).
- Globals and constants get names: `#define CLOCK_HOLDER_VA 0x00286768u` is the minimum;
  a typed accessor (`static GameClock *game_clock(void)`) is better.
- Magic ids (hashed names like `0x279E961B`) get a named constant when anything is known
  about them, and a comment saying what set they belong to when not.
- Consistent prefixes per subsystem: `vec3_`, `mat4_`, `rng_`, `list_`, `actor_`.

### Comments

- **Say what and why, in game terms.** "Returns true once the interval has passed since
  the last trigger, and restarts it." Not "test ah, 5; jp".
- Keep the *evidence* short and at the end: the VA, and one line on anything surprising
  (the quirk, the rounding). The instruction-level reasoning that got you there belongs
  in the commit message or the manifest `summary`, not in the source.
- Quirks are marked `(kept)` with one line of why it is observable. Never fix one.
- **x87 float code** gets the plain formula in a comment above it
  (`/* v' = v + a dt;  p' = p + (v' + a dt / 2) dt */`), because the `x87_round()` chain
  below it is unreadable on its own. Prefer small named helpers (`x87_mul`, `x87_add`)
  over nested `x87_round(x87_round(...))`.

### Structure

- **Files by subsystem**, not by how the routine was found: `transform.c`, `actor.c`,
  `lua_bind.c`, `strings.c`. No new routines in `leaves.c`; it is being emptied (see
  `docs/readable-c-plan.md`, Part 7).
- Order within a file: the struct and its constants, then its routines (constructor,
  accessors, operations), then the glue block, then the `_writes` declarations.
- A routine longer than ~40 lines is split into named helpers, each `static`.
- Loops over fields (`for (off = 0x10; off < 0x40; off += 4)`) become struct operations
  (`memset(&n->rotation, 0, sizeof n->rotation)`, `n->rotation = MAT3_IDENTITY`) when the
  harness agrees they write the same bytes.

### Example

Before (verified, grade R1):

```c
/* 0x00165160: constructor of a transform node with a parent (argument):
 * +0x0C := parent, word +0x06 := 1 ... */
void leaves_glue_construct_23a35c(void)
{
    uint32_t d = g_ecx, parent = guest_arg(0);
    GUEST_U32(d + 0x0Cu) = parent;
    *GUEST(uint16_t, d + 6u) = 1;
    GUEST_U32(d + 8u) = 0;
    GUEST_U32(d) = 0x0023A35Cu;
    for (uint32_t off = 0x10; off < 0x40u; off += 4u) GUEST_U32(d + off) = 0;
    GUEST_U32(d + 0x10u) = 0x3F800000u;  /* ... */
```

After (grade R3):

```c
/* types/transform.h */
typedef struct {
    uint32_t  vtable;            /* +0x00 */
    uint16_t  unknown_0x04;
    uint16_t  ref_count;         /* +0x06 */
    uint32_t  unknown_0x08;
    uint32_t  parent_va;         /* +0x0C  TransformNode * */
    Mat3x4    rotation;          /* +0x10  rows 16 bytes apart */
    Vec4      translation;       /* +0x40 */
} TransformNode;

/* transform.c -- 0x00165160. A new node starts with one reference (its
 * creator's), an identity rotation and no translation, and holds a
 * reference on its parent. */
static void transform_node_init(TransformNode *node, uint32_t parent_va)
{
    node->vtable      = TRANSFORM_NODE_VTABLE;
    node->ref_count   = 1;
    node->unknown_0x08 = 0;
    node->parent_va   = parent_va;
    node->rotation    = MAT3X4_IDENTITY;
    node->translation = VEC4_ZERO;
    transform_node_ref(GUEST(TransformNode, parent_va));
}

void transform_glue_node_init(void)
{
    uint32_t self = g_ecx;
    transform_node_init(GUEST(TransformNode, self), guest_arg(0));
    g_eax = self;
    /* residue: the original leaves the parent in ecx (only if a caller reads it) */
    g_ecx = GUEST(TransformNode, self)->parent_va;
    guest_return(4);
}
```

### Grades

Computed by `tools/routine_grade.py` from the source, stored per routine in the manifest
(`"grade"`, `"grade_why"`; `--write`), and shown on each checklist line. The tool finds
what is mechanically wrong (registers or offsets in the readable function, logic left in
the glue, an address in the name, instruction words in the comment, float bit patterns,
a function over 40 lines, `leaves.c`); it cannot judge whether a name or a comment is
*good*. So a routine that passes every check is `R3?` until a person reviews it, and
`--check` fails if a reviewed routine later regresses.

- **R1 -- transliterated.** Behaviour proven, but offsets, addresses or register residue
  sit in the readable function, or the name is a placeholder. Debt, not done.
- **R2 -- typed.** Structs and named fields throughout, residue confined to the glue,
  but some names are still placeholders because the owning object is not understood yet.
- **R3 -- finished.** Meets everything above: named for what it does to what, comments
  in game terms, shared types, would pass a lead's code review.

### Review checklist

- [ ] No `g_*` register, `GUEST_U32(x + off)` or raw float bit pattern in the readable function.
- [ ] Every object is a struct from `src/readable/types/`, with `offsetof` asserts.
- [ ] No address or offset in the routine's name, or it is graded R1/R2 with a reason.
- [ ] The opening comment says what and why in game terms, in one to three lines.
- [ ] Every quirk is marked `(kept)`; nothing was "fixed".
- [ ] Float code has its formula in a comment.
- [ ] The routine is in its subsystem's file, not `leaves.c`.
- [ ] Shadow re-run after the cleanup: 0 mismatches, window stated.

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
- `DAH_LUA_EVAL=<loop>:<file>;...` (src/dah_lua_eval.c) runs a Lua chunk in the level's
  script state when the route clock reaches `<loop>`: the way to reach a routine that only a
  script call triggers (e.g. `tools/routes/lua/health_*.lua`, scheduled by
  `tools/routes/farm_jetpack_health.eval`). Chunks are inputs like the route: commit them,
  and use only engine binding names in them. A chunk that leaves a string or number in
  the global `OUT` gets it printed as `[LUA-EVAL] OUT ...` (read game state back).
- `DAH_READABLE_ONLY=0xA,0xB` restricts the harness to those routines (the others run the
  generated code).
- Always state the window with the result ("0 mismatches, 1.2 M calls, 300 s farm route").

## Capture and replay: checking in seconds (`tools/readable_check.py`)

A live shadow run costs minutes and a build per attempt. For the write-check-fix loop,
calls of the game are recorded once and replayed without it (`src/readable/replay.c`):

- `DAH_READABLE=capture` on any route stores, for each enabled routine, calls 1, 2, 4, 8,
  ... (up to `DAH_CAPTURE_CALLS`, default 24): guest RAM and the contiguous window at
  0x80000000 (the heap; a separate mapping, not a RAM mirror) as 4 KB pages stored once
  by content, every per-thread register, and what the live call produced.
  `DAH_CAPTURE_VAS=0xA,...` adds up to 256 routines that have no readable version yet,
  so a corpus can be recorded before anyone writes them.
- `DAH_READABLE=replay` (no game: `main.c` hands over once memory and the kernel are up)
  runs each stored call in forked processes: lifted, lifted again (must agree), readable
  (must equal lifted), and readable with its result corrupted (must differ: the negative
  control, always on). A call whose replay does not do what the live call did (it reads
  host-side state: kernel objects, devices) is counted unfaithful and not used. The
  runtime's kernel-data page (region base + 0x40000, `KeTickCount`) is never compared.
  Replay also finds what the live shadow cannot: every word the original changes outside
  the declared ranges, the argument area and its own frame (a callee's global, the middle
  of a partly declared array), and a declared range inside the frame. Shadow restores
  only declared ranges, so either one passes replay's comparison and fails live; replay
  reports it as `VERDICT=UNDECLARED` with the address. Guest memory is a shared mapping
  (the RAM mirrors alias it), so a child's writes show in the parent: the parent reloads
  the entry pages before asking `writes()`.
- `tools/readable_check.py 0xA 0xB ...` wraps both and the rest of the procedure: scope
  (only routine files changed), build, registry row, grade (R1 fails, R2 warns), replay.
  `--capture` records first; `--live` is the gate instead: shadow, break and on runs of
  the whole batch, and no `Warning:` line the reference run does not print.

Measured (2026-12-19, `farm_from_title`, 200 s capture): six routines (void, int, x87,
SSE), 15-21 calls each, every call usable, 0 mismatches, every control caught, ~6 s a
routine; 298 MB of pages. A doubled size in `lod_index` failed 4 of 20 calls. A change
inside a band no captured call reached (the cap compared at 0.999x) passed: replay sees
only the sampled calls, so **state stays `written` until `--live` passes**.

The skill for agents doing this work: `.agents/skills/readable-c/SKILL.md`.

## What the harness compares, and what it cannot see

Compared on every call: esp after return, the callee-saved registers (ebx, esi, edi, ebp),
eax for an integer result (only al for RET_AL, a bool whose upper bits are callee leftovers),
ST0 and the x87 stack depth for a float result, every byte of the
declared write ranges, and the caller's argument area on the stack. ecx, edx and the flags
are scratch in every convention the title uses and are not compared.

Not seen: a write outside the declared ranges (declare generously -- a whole struct, not the
one field you think changes), and side effects through callees that touch memory you did not
declare. A routine with callees must declare what its callees write too, or be verified
after its callees are readable. `g_fs_base` is saved per replay case but never compared: an
SEH-touching port (one that registers a chain frame) passes replay while corrupting the
chain, and only the live gate shows it. And `guest_call_raw` writes its arguments at the
current `g_esp` — a glue that builds a frame below entry esp must move `g_esp` below that
frame before calling, or the call lands on the frame's slots (181490's saved chain read
back the return mark).

## `DAH_READABLE=trace`: routines with unported callees

`shadow` cannot check a routine whose callees are not ported (it would run them twice) and
`shadow-all` cannot isolate its copy (`g_xbox_mem_offset` is process-wide; see
`docs/HANDOFF.md`). `trace` runs the lifted routine once while recording every **depth-1**
call it makes (target, ecx, 8 stack args, eax, an x87 push, and the before/after bytes of
the watched ranges), restores the ranges and the argument area, then runs the readable
routine with `guest_call` answered from that recording: each call must match in order,
target, ecx (skipped when the readable passes 0, a cdecl callee) and arguments, and gets
the callee's recorded byte changes applied. At the end the watched ranges, the argument
area, esp, the callee-saved registers and the result are compared. The game keeps the
lifted results.

```bash
DAH_READABLE=trace DAH_READABLE_ONLY=0x50120 \
DAH_READABLE_TRACE_SPAN="0x114,0x28:0x58,0x28/0x8:0x1E0,0xC0:0x400" \
DAH_READABLE_TRACE_FRAME=0x40 DAH_READABLE_TRACE_DUMP=0xD8,0xE4,0x10C ...
```

- `TRACE_SPAN`: comma-separated ranges from ecx. `len` alone = ecx..ecx+len; `path:len`
  follows pointers (`0x28/0x8:0x1E0` = `[[ecx+0x28]+0x8]`, 0x1E0 bytes). At most 24 ranges,
  0x2000 bytes in all (frame included); anything over that, or past 24 ranges, is left out with a `Warning:`. `@ADDR` starts from an absolute address instead of ecx
  (`@0x286768/0:0x14` = the world's first 0x14 bytes) and a final `+off` adds without
  following (`@0x286768/0+0x303C:1`). `$N` starts from the value of stack argument N
  (`$0:0x10` = the message a handler was given). **Declare the whole object**, not the fields you expect: the
  movement struct was 4 bytes off for every field past +0xCC and a shadow comparing only
  the declared (wrong) offsets passed it; the trace over the whole 0x114 caught it at once.
- `TRACE_FRAME=n`: also replay the n bytes below esp, and the return address and 0x40
  bytes of arguments above it (callees writing into the caller's locals or argument
  slots through pointers: out-parameters, vectors scaled in place, `0x54680`'s `&a3`).
  Replayed, never compared as a range; the argument area has its own comparison. The readable routine must then reproduce the original's frame layout (locals
  at the same `esp_at_entry - k`), as `movement_thrust_step` does.
- `TRACE_DUMP=off,...`: on a mismatch, print those dwords of range 0 at entry / lifted /
  readable.
- Calls the routine makes while already inside a traced routine are not traced (no
  nesting): trace a callee on its own (`DAH_READABLE_ONLY` = just it) to count it.
- Negative control as always: `DAH_READABLE_BREAK` flips one byte of the readable result.
- What it found on its first day (2026-12-16): a struct 4 bytes off, two AND-for-OR
  slips, a direct C call where the original went through the guest (not replayable), an
  argument slot the original reuses as a local, a wrong float literal and three
  strictness errors. Every one had passed `shadow` or `on`.
- Before you blame the C for a mismatch, or trust a clean run (2026-12-24):
  - **A list that leaves the watched ranges** replays wrongly or never ends: watch every node the walk reads.
  - **"in the argument area"** usually means that a callee writes its own argument slots: give a `TRACE_FRAME`.
  - **More depth-1 calls than `TRACE_MAX_CALLS`**, or a frame over the byte limit, needs a test build with both raised.
  - **The control flips byte 0x10 of the packed ranges.** If a range before it can drop out (a null pointer), some
    calls are not flagged: make the first range at least 0x11 bytes.
  - **A tail jump is not seen** unless the test build sends it through `RECOMP_ABI_CALL`.
  - **A path the route never takes is not checked**, however many calls passed. The jetpack states used a field's
    value as an address and still traced clean on 2026-12-16. `-Wfloat-conversion` found it: compile new C with it.
  - **Every traced call may have left early.** The ribbon (0x00093480) traced clean on 600 calls that all returned
    before drawing. Look at what the calls did, not only at how many passed.
- And before you write the C (2026-12-25), the mistakes the checks caught most often:
  - **A register the original merely leaves behind** (ecx at a cdecl call, the upper half of a pushed bool): pass 0
    for ecx, which trace then does not compare. Do not invent a meaning for it.
  - **The call to 0x00139D50 counts.** The C runtime moves the stack down there for a frame over 4 KB (eax = bytes).
    Leave it out and every later call is compared with the wrong one: 0x000F6420 had passed with it missing.
  - **A local whose address goes to a callee** sits at the original's own offset below the entry esp.
  - **Count from the original's loop bound, not from the array.** 0x00092DB0 subtracts 3 twice; the C did it once
    and laid three points too many in all 47,720 live calls.
  - **A list head's address and the list's own** differ by 0x10 here (0x0011A060): check which one the callee takes.
  - **Read the arguments before you move `g_esp`.** `guest_arg` counts from it. 0x00113FF0 read its first argument after
    and crashed the game; nothing had run it yet.
- **After merging a batch, play a route with all of it on** (`DAH_READABLE=on`, no list). It takes two minutes, and it is
  how the fault above was found. It is no proof of anything else.
- Trace cannot see a result returned in an xmm register, and a counter that another thread changes shows up as a
  false mismatch.

## Compiled, not ported: the lifted C in wasm

Since 2026-12-17 (issue 047, the user's decision) the web side can also run the lifted
code itself: `src/recomp/gen` compiled unchanged to wasm. That is the game's code, not a
translation, so it takes no readable C; it is checked by `tools/wasm_build.sh` and a
capture of the live game instead (`docs/physics-step-plan.md` § "wasm"). Everything
written by hand in TypeScript still follows this file.

## Checking a TypeScript port against the game

`DAH_READABLE_TRACE_LOG=<file>` (with `trace`) writes every traced call as the original
ran it: its arguments, the watched ranges before, each depth-1 call with its result and
byte changes, the ranges after. `web/headless/tools/jetpack-replay.ts <log>` runs the TS
port of each routine over that, with its calls answered from the log, and holds it to the
same comparison the C passed (`--break` is the negative control). Reads outside the logged
ranges fall back to the XBE's read-only sections; anything else is reported, so a missing
range shows up as an error naming the address, never as a guess.

`DAH_READABLE=on` with `DAH_READABLE_LEAFLOG=<file>` records a whole cluster at its edges
instead (the knobs are in the comment above `leaflog_init` in `registry.c`): each entry
from the game, the ranges and a stack window, and only the calls out of the cluster.
`jetpack-replay.ts --composed` runs the cluster composed - its routines call each other
in TS - and reports which movement-object bytes something outside the cluster changed
between entries. `tools/jetpack-session.ts <leaf.log> <out.json>` (all of it: `tools/record_jetpack_session.sh`) turns the same log into
a session for a page: the bytes the cluster read and did not write, and the leaves'
answers, checked by running the session runner (`src/jetpackSession.ts`) over it.

## Tiers

- **T1** -- starter: leaf (calls nothing), <= 40 instructions, no indirect calls
- **T2** -- easy: <= 120 instructions, no indirect calls, every callee is a leaf
- **T3** -- medium: <= 400 instructions
- **T4** -- hard: > 400 instructions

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
most direct callers first. No coverage file given: 'route calls' columns are absent.

| VA | tier | insns | callers | route calls | generated |
|---|---|---:|---:|---:|---|
| 0x000D6480 | T2 | 6 | 66 | ? | [recomp_0020.c:12317](../../src/recomp/gen/recomp_0020.c#L12317) |
| 0x00139AF0 | T1 | 37 | 65 | ? | [recomp_0031.c:10212](../../src/recomp/gen/recomp_0031.c#L10212) |
| 0x00018A40 | T1 | 2 | 63 | ? | [recomp_0001.c:5235](../../src/recomp/gen/recomp_0001.c#L5235) |
| 0x001390A0 | T1 | 1 | 53 | ? | [recomp_0031.c:7676](../../src/recomp/gen/recomp_0031.c#L7676) |
| 0x00104710 | T1 | 5 | 53 | ? | [recomp_0025.c:9750](../../src/recomp/gen/recomp_0025.c#L9750) |
| 0x001390F0 | T1 | 1 | 51 | ? | [recomp_0031.c:7782](../../src/recomp/gen/recomp_0031.c#L7782) |
| 0x001392C0 | T1 | 2 | 42 | ? | [recomp_0031.c:8321](../../src/recomp/gen/recomp_0031.c#L8321) |
| 0x00139120 | T1 | 1 | 41 | ? | [recomp_0031.c:7826](../../src/recomp/gen/recomp_0031.c#L7826) |
| 0x0001AFD0 | T2 | 26 | 40 | ? | [recomp_0001.c:13326](../../src/recomp/gen/recomp_0001.c#L13326) |
| 0x000CFB60 | T2 | 20 | 33 | ? | [recomp_0019.c:25234](../../src/recomp/gen/recomp_0019.c#L25234) |
| 0x00190BD0 | T1 | 15 | 27 | ? | [recomp_0038.c:4711](../../src/recomp/gen/recomp_0038.c#L4711) |
| 0x000A6F60 | T1 | 2 | 25 | ? | [recomp_0015.c:24968](../../src/recomp/gen/recomp_0015.c#L24968) |
| 0x001047C0 | T1 | 5 | 23 | ? | [recomp_0025.c:10113](../../src/recomp/gen/recomp_0025.c#L10113) |
| 0x00139D50 | T1 | 27 | 19 | ? | [recomp_0031.c:10928](../../src/recomp/gen/recomp_0031.c#L10928) |
| 0x000417C0 | T1 | 6 | 16 | ? | [recomp_0005.c:15013](../../src/recomp/gen/recomp_0005.c#L15013) |
| 0x0013F82A | T1 | 10 | 15 | ? | [recomp_0032.c:15629](../../src/recomp/gen/recomp_0032.c#L15629) |
| 0x000D83E0 | T2 | 12 | 14 | ? | [recomp_0020.c:16379](../../src/recomp/gen/recomp_0020.c#L16379) |
| 0x00190AD0 | T1 | 4 | 13 | ? | [recomp_0038.c:4423](../../src/recomp/gen/recomp_0038.c#L4423) |
| 0x00104720 | T1 | 5 | 13 | ? | [recomp_0025.c:9783](../../src/recomp/gen/recomp_0025.c#L9783) |
| 0x001391D0 | T1 | 1 | 12 | ? | [recomp_0031.c:8006](../../src/recomp/gen/recomp_0031.c#L8006) |
| 0x00035040 | T1 | 2 | 12 | ? | [recomp_0004.c:5605](../../src/recomp/gen/recomp_0004.c#L5605) |
| 0x000F86E0 | T1 | 2 | 12 | ? | [recomp_0024.c:3990](../../src/recomp/gen/recomp_0024.c#L3990) |
| 0x00081800 | T1 | 3 | 12 | ? | [recomp_0011.c:25376](../../src/recomp/gen/recomp_0011.c#L25376) |
| 0x0003A3A0 | T1 | 4 | 12 | ? | [recomp_0004.c:21742](../../src/recomp/gen/recomp_0004.c#L21742) |
| 0x000380F0 | T2 | 13 | 12 | ? | [recomp_0004.c:14715](../../src/recomp/gen/recomp_0004.c#L14715) |
| 0x00123CC0 | T2 | 52 | 12 | ? | [recomp_0028.c:20840](../../src/recomp/gen/recomp_0028.c#L20840) |
| 0x00097B80 | T1 | 3 | 11 | ? | [recomp_0014.c:5796](../../src/recomp/gen/recomp_0014.c#L5796) |
| 0x00041780 | T1 | 6 | 11 | ? | [recomp_0005.c:14924](../../src/recomp/gen/recomp_0005.c#L14924) |
| 0x0008AD10 | T2 | 24 | 11 | ? | [recomp_0012.c:29571](../../src/recomp/gen/recomp_0012.c#L29571) |
| 0x00094D00 | T2 | 29 | 11 | ? | [recomp_0013.c:27826](../../src/recomp/gen/recomp_0013.c#L27826) |
| 0x0009BDB0 | T2 | 40 | 11 | ? | [recomp_0014.c:18526](../../src/recomp/gen/recomp_0014.c#L18526) |
| 0x001342B0 | T2 | 61 | 11 | ? | [recomp_0030.c:18937](../../src/recomp/gen/recomp_0030.c#L18937) |
| 0x00136220 | T2 | 66 | 10 | ? | [recomp_0030.c:25019](../../src/recomp/gen/recomp_0030.c#L25019) |
| 0x0012C4D0 | T1 | 2 | 9 | ? | [recomp_0029.c:22011](../../src/recomp/gen/recomp_0029.c#L22011) |
| 0x00181040 | T1 | 2 | 9 | ? | [recomp_0036.c:22877](../../src/recomp/gen/recomp_0036.c#L22877) |
| 0x0001AF40 | T1 | 3 | 9 | ? | [recomp_0001.c:13159](../../src/recomp/gen/recomp_0001.c#L13159) |
| 0x00111540 | T1 | 5 | 9 | ? | [recomp_0026.c:19590](../../src/recomp/gen/recomp_0026.c#L19590) |
| 0x000BB0A0 | T1 | 26 | 9 | ? | [recomp_0017.c:22272](../../src/recomp/gen/recomp_0017.c#L22272) |
| 0x00139470 | T2 | 6 | 9 | ? | [recomp_0031.c:8763](../../src/recomp/gen/recomp_0031.c#L8763) |
| 0x001393F0 | T2 | 7 | 9 | ? | [recomp_0031.c:8611](../../src/recomp/gen/recomp_0031.c#L8611) |

## Checklist files

| file | range | routines | T1 | T2 | T3 | T4 | verified |
|---|---|---:|---:|---:|---:|---:|---:|
| [text-010000](text-010000.md) | .text 0x010000-0x01FFFF | 504 | 168 | 27 | 306 | 3 | 41 |
| [text-020000](text-020000.md) | .text 0x020000-0x02FFFF | 420 | 39 | 22 | 358 | 1 | 6 |
| [text-030000](text-030000.md) | .text 0x030000-0x03FFFF | 438 | 112 | 35 | 289 | 2 | 13 |
| [text-040000](text-040000.md) | .text 0x040000-0x04FFFF | 378 | 130 | 17 | 231 | 0 | 25 |
| [text-050000](text-050000.md) | .text 0x050000-0x05FFFF | 319 | 65 | 34 | 218 | 2 | 19 |
| [text-060000](text-060000.md) | .text 0x060000-0x06FFFF | 439 | 70 | 34 | 333 | 2 | 19 |
| [text-070000](text-070000.md) | .text 0x070000-0x07FFFF | 440 | 107 | 21 | 309 | 3 | 7 |
| [text-080000](text-080000.md) | .text 0x080000-0x08FFFF | 414 | 116 | 32 | 263 | 3 | 22 |
| [text-090000](text-090000.md) | .text 0x090000-0x09FFFF | 429 | 82 | 37 | 307 | 3 | 31 |
| [text-0A0000](text-0A0000.md) | .text 0x0A0000-0x0AFFFF | 353 | 76 | 16 | 258 | 3 | 24 |
| [text-0B0000](text-0B0000.md) | .text 0x0B0000-0x0BFFFF | 457 | 128 | 35 | 289 | 5 | 40 |
| [text-0C0000](text-0C0000.md) | .text 0x0C0000-0x0CFFFF | 360 | 107 | 63 | 186 | 4 | 54 |
| [text-0D0000](text-0D0000.md) | .text 0x0D0000-0x0DFFFF | 525 | 160 | 89 | 273 | 3 | 137 |
| [text-0E0000](text-0E0000.md) | .text 0x0E0000-0x0EFFFF | 395 | 75 | 31 | 285 | 4 | 30 |
| [text-0F0000](text-0F0000.md) | .text 0x0F0000-0x0FFFFF | 358 | 75 | 31 | 246 | 6 | 41 |
| [text-100000](text-100000.md) | .text 0x100000-0x10FFFF | 408 | 81 | 52 | 271 | 4 | 28 |
| [text-110000](text-110000.md) | .text 0x110000-0x11FFFF | 469 | 116 | 39 | 311 | 3 | 37 |
| [text-120000](text-120000.md) | .text 0x120000-0x12FFFF | 448 | 132 | 49 | 266 | 1 | 24 |
| [text-130000](text-130000.md) | .text 0x130000-0x13FFFF | 589 | 192 | 62 | 333 | 2 | 20 |
| [text-140000](text-140000.md) | .text 0x140000-0x14FFFF | 333 | 47 | 47 | 228 | 11 | 1 |
| [text-150000](text-150000.md) | .text 0x150000-0x15FFFF | 220 | 7 | 3 | 201 | 9 | 0 |
| [text-160000](text-160000.md) | .text 0x160000-0x16FFFF | 250 | 43 | 37 | 161 | 9 | 12 |
| [text-170000](text-170000.md) | .text 0x170000-0x17FFFF | 118 | 15 | 22 | 69 | 12 | 3 |
| [text-180000](text-180000.md) | .text 0x180000-0x18FFFF | 471 | 88 | 41 | 337 | 5 | 5 |
| [text-190000](text-190000.md) | .text 0x190000-0x19FFFF | 462 | 67 | 32 | 361 | 2 | 1 |
| [text-1A0000](text-1A0000.md) | .text 0x1A0000-0x1AFFFF | 1423 | 995 | 87 | 339 | 2 | 0 |
| [text-1B0000](text-1B0000.md) | .text 0x1B0000-0x1BFFFF | 9 | 9 | 0 | 0 | 0 | 0 |
| [lib-bink](lib-bink.md) (deferred) | Bink sections (BINKYUY2 ...) | 225 | 42 | 68 | 105 | 10 | 0 |
| [lib-d3d](lib-d3d.md) (deferred) | D3D section | 268 | 56 | 40 | 168 | 4 | 0 |
| [lib-dsound](lib-dsound.md) (deferred) | DSOUND section | 461 | 70 | 33 | 358 | 0 | 0 |
| [lib-xgrph](lib-xgrph.md) (deferred) | XGRPH section | 24 | 5 | 9 | 9 | 1 | 0 |
| [lib-xmv](lib-xmv.md) (deferred) | XMV section | 71 | 13 | 15 | 36 | 7 | 0 |
| [lib-xpp](lib-xpp.md) (deferred) | XPP section | 201 | 49 | 13 | 139 | 0 | 0 |

## Tools

| tool | what |
|---|---|
| `tools/routine_plan.py` | regenerates this directory; `claim` and `record` subcommands |
| `tools/routine_grade.py` | readability grade of every routine (summary, `--list R1`, `--va`, `--write`, `review`, `--check`) |
| `tools/disasm_va.py` | disassembles one routine from the retail XBE |
| `tools/routine_status.py` | local HTML status page (`build/status/index.html`, gitignored; may show dev-build names) |
| `tools/xemu_lab.py` | isolated xemu running the retail game on the same route: reference frames and memory |
| `src/readable/` | the readable routines, the harness (`registry.c`), helpers (`readable.h`) |
| `docs/readable-c-plan.md` | how the harness came about, first results, known limits |
