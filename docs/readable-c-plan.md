# Plan: readable C, a shadow-mode harness, a routine status page, xemu automation (2026-12-05)

Goal (user, 12-05): rewrite routines as **faithful, readable C**, proven equivalent to the
recompiled code without needing a byte-matching compiler; track every routine's state on a
status page; and drive xemu automatically so whole scenes can be compared with the real game.

Not the goal: byte-perfect matching. That needs MSVC 7.0/7.1 and is a separate project
(`references/old-builds/analysis/README.md` §6 has the toolchain fingerprint and the Lua 4.0
calibration idea).

## Ground rules

- **Reference = the lifted code.** `src/recomp/gen/` stays untouched. A readable routine is
  added beside it and wins only when the harness says it is equivalent.
- **Names.** Ghidra names (`analysis/`) are fine to commit. Names carried over from the 2004 dev
  build's `.sf` symbol file (`references/old-builds/analysis/retail_names_from_2004dev.tsv`) are
  legally undecided: they may guide the work and appear in *local* output (the status page is
  generated into `build/`), but committed files carry only the retail VA and a descriptive
  name of our own, not even the `.sf` name in a comment. The local status page joins the two.
- **Every claim states its window** (AGENTS.md rule 11): "shadow-verified" means N calls, 0
  mismatches, over a stated run.

## Part 1 — shadow-mode harness (`src/readable/`)

Hook: `recomp_lookup_manual()` (`src/recomp_manual.c`) is consulted on every direct call
(`RECOMP_ABI_CALL`) and on indirect/kernel callbacks. The harness registers its routines there.

Per routine, a table entry: retail VA, our name, the lifted function, a **glue** function
(guest calling convention -> plain C call -> guest result), the return kind (int / x87 float /
void), and a callback naming the guest memory the routine may write.

`DAH_READABLE` = `off` (default for now) | `shadow` | `on`. `DAH_READABLE_ONLY=<va,...>` limits it.

Shadow call, at entry (return address already pushed):
1. Save the register file (GPRs, ebp, x87 stack and top, eflags) and the declared memory plus a
   stack window.
2. Run the readable version; capture its outputs. Restore.
3. Run the lifted version (its result is what the game keeps).
4. Compare what the ABI makes observable: eax (or ST0 + x87 top for float returns),
   callee-saved ebx/esi/edi/ebp, esp, and the declared memory. ecx/edx/flags are
   caller-saved scratch and are not compared.
5. Count calls and mismatches per routine; log the first mismatches with their inputs;
   a summary line every N seconds and at exit (`[READABLE]`).

Known limits, written down rather than discovered later: writes outside the declared regions
are not detected; another guest thread writing the same memory mid-shadow could be undone by the
restore (regions are small and private for the first routines).

## Part 2 — first routines (easy, game code from the `Core` library)

| VA | what | convention | why first |
|---|---|---|---|
| 0x000D54A0 | string CRC (lowercased CRC-32/MPEG-2) | fastcall ecx=str, edx=seed | integer, tables, spec known (`ufo_crc.py`) |
| 0x000D4260 | RNG: set seed | thiscall | trivial: proves the glue |
| 0x000D4290 | RNG: integer in [0, n) | thiscall + 1 arg | LCG + rotate + modulo |
| 0x000D4350 | RNG: integer in [lo, hi] | thiscall + range ptr | struct arg |
| 0x000D42C0 | RNG: float in [0, 1) | thiscall, x87 return | float return path |
| 0x000D4300 | RNG: float in [lo, hi) | thiscall + range ptr, x87 | float + struct |
| 0x0010E290 | hash-table find | thiscall + key | a real loop over a data structure |

Each is written as plain C over typed structs, with a comment block: what it does, the
calling convention, the evidence (lifted file:line, Ghidra name if any), and its shadow result.

## Part 3 — routine status page

`tools/routine_status.py` (.venv python) -> `build/status/index.html` (local, not committed).
One row per lifted function (from the `Original:` headers in `src/recomp/gen/`): VA, size,
instructions, convention, section/library (XBE sections + name prefixes: game, D3D, DSOUND,
XAPI/CRT, Havok, Bink), names (Ghidra; dev-build name when the local tsv exists), and state:
`lifted` -> `readable (unverified)` -> `shadow-verified (N calls)`. Summary bars per library.
State of the readable routines comes from a manifest the harness and the docs share
(`src/readable/manifest.json`) plus the latest `[READABLE]` stats from a run log.

## Part 4 — xemu automation (Linux)

Same idea as the other DAH project's parity lab, built for this machine:
- Isolated xemu: the flatpak with a private config and a scratch copy of the HDD image,
  `-snapshot`, GDB stub on its own port; never the user's running instance.
- Input: a GDB breakpoint on the title's XInputGetState (0x002216B5); at each hit write the
  scripted pad state into the caller's buffer and return (eax=0, ret 8). Routes timed by guest
  frame/loop count, not wall clock.
- State: read guest memory regions over GDB.
- Frames: first try xemu's QMP `screendump`; otherwise decode the scanout from guest RAM.
- Deliverable tonight: a tool that boots the game in an isolated xemu, replays a short route,
  and saves a frame + a memory snapshot; and the matching recomp run for comparison.

## Order

1 harness -> 2 routines verified in shadow (headless farm runs) -> 3 status page -> 4 xemu.
Results and numbers are appended below as each part lands.

## Part 7 — readability pass (planned 2026-12-07)

Goal (user, 12-07): readable C that "a lead games programmer would be proud of". The bar
is now written down as the **readability standard** in `docs/routines/README.md`, with
grades R1 (transliterated) / R2 (typed) / R3 (finished) and a review step in the
procedure. This part brings the routines already verified up to it.

**Where it stands (read 12-07, not measured routine by routine):** of 565 verified
routines, roughly 150 are R2-R3 already (`rng.c`, `vecmath.c`, `matrix.c`, `memstr.c`,
`containers.c`, most of `objects.c`): real structs, honest names, comments that explain.
About 400 are R1, almost all in `leaves.c` (341 routines, one struct, 597
offset-plus-base accesses, 77 address-named routines across the registry) and the
accessor half of `small.c`. Correct and proven, but they read as commented disassembly:
raw offsets, `0x3F800000` for 1.0f, names like `construct_23a35c`, register residue
(`g_ecx = rec; g_edx = i * 3u;`) inside the logic, comments in instruction terms.

Why: the work went bottom-up by leaf count. A leaf converted before its callers cannot
know what `+0xD8` is, so it can only say `+0xD8`. Throughput was measured in verified
routines, which rewarded that.

The harness makes all of this a safe refactor: each step below ends in a full shadow
run (300 s farm route, 0 mismatches, every routine called) and a negative control.

### Steps

1. **Is the register residue needed?** The harness does not compare ecx/edx, yet many
   R1 glues set them. Either a caller reads them (LTCG lets the compiler rely on a
   callee's register use -- then the residue is behaviour and stays, in the glue, with
   a comment naming the caller), or nothing does and it is noise to delete. Find out
   per routine: scan each routine's call sites in the lifted code for a read of ecx/edx
   after the call before a write. Script it (`tools/`), do not guess.
2. **Grade every verified routine.** Done 12-07: `tools/routine_grade.py` computes the
   grade from the source, `--write` stores it in the manifest, and the checklists show
   it. First pass, all 565: **R1 454, R2 41, R3? 70, R3 0** (R3? = passes every check,
   not yet reviewed by a person). Findings: offsets in the readable function 382,
   logic left in the glue 331, instruction words in comments 323, address-named 275,
   registers 31, float bit patterns 15; `leaves.c` 341. Spot-checked: no false
   positives left after dropping `push`/`pop`/`test` (English words) from the
   instruction list and limiting float patterns to round floats (hashed ids looked
   like floats). Still to do: the status page (`tools/routine_status.py`).
3. **Shared types.** `src/readable/types/` with one header per subsystem. Start with the
   objects that recur most in `leaves.c` (find them by which offsets cluster on the same
   base across routines: the object with an id record at +0xD8, the 0x248-byte record
   table, the transform node with vtable 0x0023A35C, the clock at 0x00286768 ...).
   `offsetof` asserts on every named field. Common math types (`Vec3`, `Vec4`, `Mat3x4`,
   `Mat4`) move out of `vecmath.c`/`matrix.c` into `types/math.h`.
4. **Empty `leaves.c`** subsystem by subsystem into `transform.c`, `actor.c`,
   `lua_bind.c`, `strings.c`, `records.c` ..., rewriting each routine onto the shared
   types as it moves. One subsystem per commit, each with its shadow run.
5. **Rename from the top.** Converting callers is what reveals what a placeholder-named
   routine is for. When a caller is understood, rename its callees in the same commit
   (registry name, manifest, function names) and upgrade their grade.
6. **Float readability.** Small helpers (`x87_add`, `x87_mul`, `x87_sub`) so the
   rounding chain reads as arithmetic, and a formula comment above every x87 routine.

### Change of order for new routines

Pick by **class or subsystem**, not by leaf count: a struct and all the methods that
touch it, done together, so names and fields are known when the code is written.
Bottom-up still holds *within* a subsystem. New routines are written to R3 from the
start; R2 needs a note saying what is unknown.

### Done when

No R1 routine left; `leaves.c` gone; every recurring object a shared struct; a full
shadow run at 300 s with 0 mismatches and every routine called; the negative control
flags every call (bar the known unflaggable three); and a `DAH_READABLE=on` run reaches
the same frame as shadow mode.

## Part 8 — keeping a reimplementation possible (decided 2026-12-08)

The recompile stays the goal. But readable C is also the specification a new engine
(the OpenMW / OpenRCT2 model: our own engine, the player's own disc for every asset
and script) would be written from, in any language, a TypeScript engine included. Such
an engine ships none of the game's code. We don't build it now; we choose the order of
work and what we write down so that it stays possible.

**Subsystems first, in this order** (within each, Part 7's rule holds: a struct and
every method touching it, together):

1. **Disc formats**: the loaders for `blocks/*.pkg`, `*.dir`, models, textures,
   animation, audio banks. These are the part of a reimplementation that is hardest
   to rediscover, and the recompile needs them understood anyway.
2. **Lua bindings**: every C function the scripts can call, its arguments and what it
   does. The mission logic is in the disc's scripts; a JS Lua VM could run the player's
   own copies, so the bindings are the boundary a new engine has to reproduce.
3. **Scene graph and entities**: the node classes, transforms, the update and draw
   order, what an entity owns.
4. **Then the rest** by the existing rules (coverage, class by class).

**What to write down, as each piece lands:**

- **`docs/formats/<format>.md`**: one per disc format: the layout as a table (offset,
  type, meaning), how it is found on the disc, what reads it. Behaviour in plain words,
  not addresses. No game data in these files, not even short samples: they describe the
  format; the player's disc supplies the content.
- **`docs/lua-api.md`**: the binding catalogue: name (the string the retail XBE
  registers), arguments, return values, effect, the readable routine behind it.
- **Field meanings in `types/*.h`**: a comment on every field whose meaning is known,
  and `unknown_0xNN` for the rest. The struct header is the spec, so a field's meaning
  goes there, not only in the routine that uses it.
- **Engine-neutral wording**: say what the code does in game terms ("the actor's
  health"), and keep the Xbox mechanics (guest addresses, x87 rounding, the
  pushbuffer) in the glue and in notes marked as such.

**What this does not change:** the shadow harness remains the proof. A format note or a
binding entry is written from readable code that passed it, and quotes the routine.

## Results

### Part 1 + 2: harness and first routines (2026-12-05)

`DAH_READABLE=shadow` runs both versions of each routine on every call from identical
register/stack/declared-memory state and compares esp, callee-saved registers, eax or
ST0 + x87 top, and the declared written ranges; the game keeps the generated result.
`DAH_READABLE=on` runs the readable version alone. `DAH_READABLE_BREAK=<va>`
deliberately corrupts one routine's result (the negative control).

| routine | VA | 200 s run calls | 420 s run calls | mismatches |
|---|---|---:|---:|---:|
| string_crc | 0x000D54A0 | 100,130 | 212,991 | 0 |
| rng_set_seed | 0x000D4260 | 1 | 1 | 0 |
| rng_below | 0x000D4290 | 1,369 | 2,351 | 0 |
| rng_unit | 0x000D42C0 | 507,800 | 1,196,417 | 0 |
| rng_in_range_float | 0x000D4300 | 1,516 | 2,467 | 0 |
| rng_in_range_int | 0x000D4350 | 496 | 1,373 | 0 |
| hash_find | 0x0010E290 | 99,896 | 274,097 | 0 |

Windows: headless farm route (`tools/gpu_shots.sh`), last summary line at ~180 s and
~400 s respectively; 1,689,697 calls compared in the 420 s run. No `Warning:` lines.

Negative control (75 s each): breaking string_crc → 32,363/32,363 calls flagged (eax);
rng_unit → 167,609/167,609 (ST0); rng_set_seed → 1/1 (memory at 0x00278A58). The
harness does see a wrong result in each return channel.

`DAH_READABLE=on`, 420 s: in the farm at 400 s and 420 s, 22.7 fps vs 22.5 in shadow
mode; the 420 s frame is identical to the shadow-mode run's frame.

Not covered: string_crc's high-byte quirk path (bytes >= 0x80) is written but these
runs only ever hash ASCII asset names; the RNG range routines were not seen with
low > high.

### Part 3: status page

`.venv/bin/python -I tools/routine_status.py --log <run>/log` → `build/status/index.html`
(gitignored; it includes dev-build names when the local file exists, `--public` drops
them). 12,676 lifted routines from the generator's `Original:` headers, grouped by
library (XBE section; inside `.text`, by name), with state lifted / readable /
shadow-verified / mismatch. "Unclassified .text" (9,719) is everything without a name
yet.

### Part 4: xemu automation

`tools/xemu_lab.py run --route tools/routes/farm_from_title.txt --out DIR --shot-loop 3571`
boots a private xemu (own config in `/var/tmp/dah-xemu-lab`, a copy of the HDD image,
`-snapshot`, GDB on 1235, QMP on 4445; refuses if any xemu is running), replays the
route and saves `loop<N>.png`, `frame.png`, `input_events.json` and `--mem` dumps.
The same file drives the recomp: `DAH_ROUTE=<route> DAH_SHOT_LOOP=3571`.

How it works, and what didn't:
- Port 1 must be bound in the lab config (`[input.bindings] port1 = 'keyboard'`):
  with nothing plugged in the title polls `XGetDeviceChanges` forever and never
  calls `XInputGetState`.
- A breakpoint on every `XInputGetState` worked but ran ~30x slower than real time
  (14 min of wall time for ~26 s of guest clock): the title polls several times a
  frame. Now the function is overwritten in guest memory with a 25-byte stub that
  copies a pad buffer inside the same function; GDB halts the guest only to rewrite
  that buffer at each step (route of 23 steps: 77.5 s wall).
- The clock is the title's frame counter `0x0025B1DC`, read over QMP (`x`) while the
  guest runs; loop 0 is the counter at the first `XInputGetState` call (xemu: 490,
  recomp: 0 -- absolute values differ, the relative clock does not). xemu steps land
  within 2 loops of plan; the recomp's land exactly.
- xemu has no QMP `screendump`. Frames: `savevm` on the running guest (makes xemu
  write its GPU surfaces back to RAM), then `xp` of PCRTC_START `0xFD600800` and
  `pmemsave` of 640x480x4 from that address. Memory: `memsave`. No GDB after savevm.

Result (2026-12-05): both sides replay the route and reach gameplay. **The pictures
are of different scenes**: the xemu HDD copy's "continue" loads an on-foot farm save,
the recomp's own save loads the saucer. Next step for a real comparison: put the same
save on both sides (copy the save from the xemu HDD image into the recomp's save
location, or start NEW GAME on both).

### Part 5: working through the plan (2026-12-05, overnight)

121 routines readable and shadow-verified (7 from part 2, 114 new), all from the
starter picks or their neighbours. One run covers all of them:

- `/var/tmp/dah-v11`: farm route (`tools/routes/farm_from_title.txt`), headless,
  **300 s**: 109.9 M compared calls, **0 mismatches**, every routine called at least
  once, 0 `Warning:` lines. Hottest: `scalar_abs` 9.9 M, `vec3_scale` 9.1 M,
  `scalar_sqrt` 7.1 M, `fast_cos` 6.0 M, `float_fmod` 4.3 M.
- Negative control (`DAH_READABLE_BREAK=all`, 90 s): every call flagged for every
  routine that has a result channel. Unflaggable by construction: the two empty
  routines, and `lua_unref_checked` on a negative ref (writes nothing).
- `DAH_READABLE=on`, 300 s: alive, reaches the same place (loop 6000 on foot at
  the farm); 0 `Warning:` lines. Frames are not pixel-identical, but neither are
  two shadow runs of the same build (animation phase, an animal present or not):
  the run is not frame-deterministic, so this check is "same place", not "same
  pixels".

Files: `vecmath.c` (scalar/vector/quaternion math, fast trig and its tables),
`matrix.c`, `memstr.c`, `objects.c` (accessors, constructors, a context stack, a
spring, Lua stack type tests), `containers.c` (linked list, slot table, probe
table, arrays), `small.c`, plus the part-2 files.

What the harness caught, each time on the first run:
- `str_append` returned the end pointer; the original returns dst (107/107 calls).
- `vec3_rotate_by_quat` leaves t.x in its q argument's stack slot -- the slot is
  scratch (505,243/505,243 calls). Several routines do this (`fast_cos`,
  `fast_acos`, `vec2_angle`, `quat_multiply`); the comparison of the caller's
  argument area is what makes it visible.
- `spring_step`, 3 mismatches in 46,382 calls: `x87_round()` cast to float, which
  turns a tiny intermediate into a float subnormal; the x87 under single-precision
  control narrows the mantissa only and keeps the exponent. `x87_round` now uses
  the toolkit's model (`recomp_fp_round24`). Applies to every x87 routine.

Harness change: a `writes` function may return **-1** ("too large to snapshot"),
and the harness then runs only the original for that call. Needed for in-place
shifts (array erase, slot runs): with a partial snapshot the second execution
would shift the unsnapshotted part twice and corrupt the game.

Library calls from readable code go through `guest_call` so the shipped runtime's
answer is used: `acos` (0x0013ACB4), `fmod` (0x0013B596, via the two-argument
intrinsic dispatcher), the Lua 4.0 type query, string test and unref.

Not done: routines with indirect calls, jump tables or calls into unconverted
routines (the next starter picks: 0x000EA010, 0x000E9ED0, 0x000C7FF0). Nothing
committed.

### Part 6: second session (2026-12-06)

224 routines readable (103 new), including the three "next picks" above: the
jump-table routine 0x000E9ED0 (`pool_entry_init`), its caller 0x000E7000
(`entry_pool_add`), 0x000EA010 (`item_register`, with its two callees) and the SSE
0x000C7FF0 (`mat4_multiply_inverse_rigid_sse`). New kinds of routine: SSE matrix
and quaternion code (affine and inverse-rigid multiplies, Hamilton product, vector
rotation, matrix to quaternion, a 48-bit packed quaternion), a binary heap, a
keyframe curve sampler, a quad vertex buffer, a collision filter test, a pair set,
and many small virtual methods (getters, message-id tests).

Runs (farm route, headless, all routines in each):
- `/var/tmp/dah-v12` (158 routines), `/var/tmp/dah-v13` (172), `/var/tmp/dah-v14`
  (204): each **300 s, 0 mismatches**, every routine called, 0 `Warning:` lines.
- Negative control at 172 (`/var/tmp/dah-neg13`, 90 s): every call flagged, except
  the same three unflaggable cases as before.
- `DAH_READABLE=on` at 172 (`/var/tmp/dah-on13`, 300 s): alive, same place at
  loop 6000.
- **Final set, all 224 routines:** `/var/tmp/dah-v15`, **300 s**: 201.4 M compared
  calls, **0 mismatches**, every routine called, 0 `Warning:` lines (skipped: 223
  calls of `value_list_erase_range`, 4 of `node_list_erase`). Negative control
  `/var/tmp/dah-neg15` (90 s): all 224 called, every call flagged except the three
  unflaggable cases. `DAH_READABLE=on` `/var/tmp/dah-on15` (300 s): alive, and the
  loop-6000 frame matches the shadow run's.

What the harness caught this time (all fixed before the full runs):
- `dword_array_make_room` keeps a loop count in an argument slot -- the first
  argument, not the second as it first looked: a `push edi` sits between the
  slot's address computation and the store (1,144/1,144 calls).
- `lod_blend` stores 2^(k-1) into its argument slot, not a local: the register
  pops come *before* that store, so `[esp+8]` has moved up to the argument. It
  also leaves the level in eax.
- `velocity_step`: `fnstsw ax` puts the x87 status word in eax, and the callee
  after it leaves eax alone, so the status word is part of the result. A readable
  routine that calls out through `guest_call` must hand eax over (`g_eax = ...`)
  where the original would still hold it.

Modelling notes:
- x87 compares from readable code: `x87_compare(a, b)` sets the condition codes
  exactly as the generated code does, and `x87_status_word()` is what `fnstsw ax`
  reads. Routines that return with the status word in eax (`closest_point_on_segment`,
  `heap_pop`) reproduce it, together with the upper half of whatever eax held.
- Partial-register results (`mov al, 1` / `sete al` over a pointer, `xor al, al`)
  are modelled as `(eax & ~0xFF) | bit`; the upper bits are compared.
- SSE `maxps`/`minps` return the second operand when either is NaN; `cvttss2si`
  gives 0x80000000 out of range. Both written out (`sse_max`, `sse_cvttss2si`).

Harness change: the summary line now ends in `skipped=N`, the calls run as the
original only (too deep, or a `writes` list that returned -1). In v14 only two
routines skipped any: `value_list_erase_range` 225 (1.7 %, erases of more than
three nodes) and `node_list_erase` 4. Everything else compared every call.

Skipped as library code: the XDK's millisecond-to-timeout conversion (0x000B40B4),
the CRT's `_ftol2` (0x00139AF0), D3DX's SSE vector-matrix multiply (0x0014358B),
Lua's own table lookup and object compare (0x00197A90, 0x00195BB0), and several
Havok routines (0x00138990, 0x0014A2F0, 0x0014A1D0: a triangle accessor and
ray-hit collectors). Still not done: routines with indirect calls, and callers of
unconverted routines (0x00111540, 0x000DB160, the 0x0010471x handle forwarders).

### Part 7: the R1 → R2 pass (2026-12-07)

Every R1 routine rewritten to R2 except one. Grades, all 565 verified routines
(`tools/routine_grade.py`):

| | R1 | R2 | R3? | R3 |
|---|---|---|---|---|
| first grading (step 2) | 454 | 41 | 70 | 0 |
| after this pass | **1** | 465 | 99 | 0 |

`leaves.c` went from 341 routines with one struct to 0 R1 / 341 R2: each routine now
has a `static` readable function over a typed partial struct (`unknown_0xNN`
padding, an `offsetof` assert per named field) and a glue that only reads the
arguments, writes the register residue (marked `/* residue */`), and returns. Write
lists (`leaves_writes_*`) were left as they were, so the harness checks the new code
against the old bounds. The objects that recur across files went to `types/globals.h`
(`LodGlobals`, `ContextStack`, the handle table, `World` and its bump arenas) and
`types/objects.h` (`RigidBody`, `LodModel`, `DirtyValues`, `DwordArray`, `KeyValuePair`).
Shared within `leaves.c`: `Record248` and its handle, `PooledList`, `IntrusiveList`,
`EventQueue`, `VertexFormat` (one size table for `vertex_size`, `_9`, `part_end`,
`part_end2`), `Cubic`, `MaskedValues`, `TransformNode`.

What is still R2 is honest about it: the remaining findings are placeholder names
(273: `construct_23a35c`, `field_0_a0`), instruction words in comments (96), round
floats as bit patterns (6, in residue lines), and living in `leaves.c` (341). Those
are step 4 and step 5, which need callers understood first.

**`velocity_step` stays R1, on purpose.** Its logic is three `guest_call`s chained
through registers: the first callee is entered with eax = dt, the second with the
first's edx, and the compare's `fnstsw ax` must sit in eax for the third callee,
which leaves eax alone (Part 6). A readable function would have to take and hand
on registers, which is what R1 means. It goes to R2 when the two callees
(0x000D4B10 `vec3_add_scaled`, 0x000D4EA0 `vec3_length_sq`) can be called as C
from readable code without a register contract, or when its callers are converted
and stop relying on eax.

**`twiddle_table` is rewritten but not verified:** the farm route never calls it
(uncalled in every run since it was added). Its arithmetic was kept step for step.

Verification, farm route, headless, **300 s each**, one run per group of batches:

| run | calls compared | mismatches | uncalled | `Warning:` lines |
|---|---|---|---|---|
| non-`leaves.c` rewrites | 183,935,676 | 0 | `twiddle_table` | 0 |
| `leaves.c` batches 1-5 | 205,004,698 | 0 | `twiddle_table` | 0 |
| batches 6-11 | 203,470,995 | 0 | `twiddle_table` | 0 |
| batches 12-17 | 205,332,333 | 0 | `twiddle_table` | 0 |
| batches 18-21 | 181,215,834 | 0 | `twiddle_table` | 0 |
| batches 22-27 | 183,007,011 | 0 | `twiddle_table` | 0 |
| batches 28-33 | 180,004,600 | **1** (`pools_3a40_init` 1/2) | `twiddle_table` | 0 |
| final, all 565 (`/var/tmp/dah-r2-final-all`) | 205,304,001 | **0** | `twiddle_table` | 0 |

What the harness caught: `pools_3a40_init` sets up four `{live, used, size, base}`
pool descriptors at +0x3A4C. The rewrite left the fourth `live` byte alone, from a
misread of the original's store list; the mismatch named the address (this +
0x3A7C), the fix was one line. It matched on the other call only because the byte
was already 1. It is called **twice per run**, so a clean result for it is two
calls, not millions; the same holds for every construct-once routine.

Final checks on the finished build:
- Negative control (`DAH_READABLE_BREAK=all`, 90 s): 49.0 M of 49.5 M calls flagged;
  every called routine flagged on every call except the known three (`nothing`,
  `nothing_1arg`, and `lua_unref_checked` on a negative ref, which writes nothing).
- `DAH_READABLE=on`, 300 s: route finished (step 23 at loop 2988), on foot at the farm
  at loop 6000, same place as the shadow run; 0 `Warning:` lines.

Grader fixes found on the way (`tools/routine_grade.py`): it skipped any callee named
`sub_*` (meant for lifted `sub_XXXXXXXX`; it hid `sub_delta`), and it stopped at shared
`glue_*` helpers instead of looking through them (it hid `dequant_s16x3` behind
`glue_dequant`). `x87_compare_pushed` (a compare made with a value pushed, so the
status word shows the deeper TOP) moved to `x87.c` beside `x87_compare`: it is x87
machinery, not routine logic.

### Part 7, step 1: is the register residue needed? (2026-12-07, overnight)

`tools/residue_scan.py` answers it per routine and register (ecx, edx), from the lifted
code: at every direct call site it walks every path from the return address within the
caller -- goto between `loc_` labels -- until the register is written (settled), read
(live) or the path leaves the caller (unknown). A call on the way is followed into the
callee from its entry (memoized): a callee that reads the register first makes it live,
one that writes it first settles it, one that does neither passes through. Two
patterns are not reads: `pop reg`, and `push reg` whose slot is stored over by the next
statement (stack space for an `fstp`). Everything else that mentions the register is
a read, including partial writes (`SET_LO8` keeps the upper 24 bits). `--why` prints
the line that made a register live.

Result over the 565 verified routines:

| | dead | live | unknown | indirect (no direct call site) |
|---|---|---|---|---|
| ecx | 181 | 116 | 154 | 114 |
| edx | 117 | 89 | 245 | 114 |

Only `dead` licensed a deletion. One override: edx after `vec3_add_scaled`
(0x000D4B10) is live because `velocity_step` hands it to `vec3_length_sq`. Live,
unknown and indirect residue stays. Genuinely live examples exist, which is the
reason step 1 had to be scripted rather than assumed away: `store_in_free_slot`'s
caller indexes with the ecx it leaves (`MEM32(ecx + eax * 4 + 0x3004) = edx`).

Deleted: 104 residue statements in 75 glues. What the shadow run caught: the first
pass deleted `g_edx = list_move_to_tail(...)` whole, readable call included, in two
glues (493/546 and 34/57 calls mismatched). The deletion now keeps any call with
effects. The `DAH_READABLE=on` run of that broken build still finished the route and
reached the farm: "reaches the same place" is a weak check, and only the shadow run
catches a missing side effect.

What the scan cannot see: indirect callers (vtables, callbacks) and callers that
return straight on to their own caller with the register untouched. Those stay
`unknown` and keep their residue; resolving them needs the callers converted.

### Part 7, step 4: emptying `leaves.c` (2026-12-07, overnight)

`tools/readable_move.py` moves routines by registry name into a subsystem file. Each
routine's chunk runs from just after the previous routine's last glue or write function
to its own last one, so the types written above a header comment travel with it. Glue
and write functions take the new file's prefix; registry.c, the manifest and
CMakeLists follow. Then both files are compiled with `-fsyntax-only -Wall` until they
build: a type, define or static helper that one needs and the other defines moves into
the subsystem's shared header (`types/<name>.h`), static functions becoming `static
inline`, layout asserts following their type. Nothing is written unless both compile.
The write-range helper went to `readable.h` as `add_write_range` first, since every
file needs it.

Moved, one shadow run per group of moves (300 s each, below):

| file | routines | header | what it holds |
|---|---|---|---|
| `lists.c` | 30 | `types/lists.h` | circular and intrusive lists, free-list pools, the event queue |
| `arrays.c` | 27 | `types/arrays.h` | dword arrays and stacks, open-addressing sets and maps, slot tables |
| `records.c` | 8 | `types/records.h` | the 0x248-byte record table and its handles |
| `handles.c` | 7 | `types/handles.h` | the handle table, the eight-slot table |
| `memory.c` | 16 | `types/memory.h` | memcpy/memset/strlen/strcmp, wide strings, bit streams, spans, arenas |
| `vertex.c` | 4 | `types/vertex.h` | vertex format sizes |
| `ids.c` | 24 | `types/ids.h` | id-set tests and classification |
| `geometry.c` | 36 | `types/geometry.h` | matrices, segments, lerp, cubics, clamps, extents |
| `timing.c` | 17 | `types/timing.h` | timers, countdowns, ramps, eased channels |
| `nodes.c` | 14 | `types/node_classes.h` | reference-counted node classes |
| `globals.c` | 15 | `types/global_objects.h` | state reached through global pointers |
| `classes.c` | 43 | `types/classes.h` | constructors and initialisers of small classes |

`leaves.c` keeps 100 routines: field accessors and setters on objects not yet
understood (`flag_12d_or_flags_11c`, `set_vec4_50`, `child_10_set_2c` ...). They have no
subsystem until their callers are converted; putting them in a file by shape would be
the bottom-up mistake again under another name.

Grades after the moves: R1 1, R2 371, R3? 193 (from 118: a routine out of `leaves.c`
loses that finding, and those with no other finding pass every check).

Renames justified by behaviour alone: `rec16_24_flag` -> `event_queue_mark` (marks the
queued event with an id), `pools_3a40_init` -> `fixed_pools_init` (sets up four
fixed-size pools; struct `FixedPools`). The other placeholder names in the new files
(`list_60_find`, `construct_228b88`, `release_to_free_list_140` ...) differ only by
which object they act on, and naming that object needs its callers: step 5.

Grader fix: it scanned only the top level of `src/readable/`, so helpers moved into
`types/*.h` were invisible and a glue calling one looked like logic in the glue.

### Part 7, step 6: float readability (2026-12-07, overnight)

`readable.h` has `x87_add`, `x87_sub`, `x87_mul`, `x87_div`: one x87 operation, rounded
under the control word in force (`x87_round`). 55 single-operator sites
(`x87_round(a * b)`) now read `x87_mul(a, b)`; the 106 that wrap a compound expression
are left as written. The helpers take doubles. That cannot change a result for these
four operations: a double holds 53 bits (>= 2 x 24 + 2), so rounding the exact result to
double and then to 24 bits equals rounding it to 24 bits directly. Where the old code
multiplied two floats in C, the helper is the more faithful of the two: under a
double-precision control word `x87_round` does not narrow, and a C float multiply
already had. Formula comments above x87 routines: still to do, routine by routine.

### Part 7, step 5: names from callers (started 2026-12-07)

`tools/caller_context.py 0xVA [--depth 2]` lists a routine's direct callers in the
lifted code, the strings each references in the retail XBE, and the readable routines it
calls. Evidence comes only from the retail disc and our own manifest. Our Ghidra map has
no non-placeholder name for any R2 routine, so it does not help here.

First look, not acted on (each needs its callers read, not just listed):
- `list_60_find`: all four callers are small Lua bindings that copy a string
  (`str_copy_bounded`), hash it (`string_crc`) and look the hash up: a find by name
  hash, the entry's state 1 meaning something like "active".
- `list_10_find_3c`: one caller references `'SetActivated'` and `'Changed'`.
- `list_44_find_2c`: reached from a 1,121-line routine whose callers format
  `'%s.start'` / `'%s.end'`: sequence or animation markers, possibly.

Rule for this step: a rename's commit quotes the evidence (a caller's string, the
shape of the data) that justifies it; where there is none, the placeholder stays.

### Part 7, overnight 12-07: final checks on the finished tree

- Shadow, 300 s (after the x87 helpers, the last change): 181,077,509 calls, 0
  mismatches, 0 `Warning:` lines; `twiddle_table` uncalled.
- Negative control (`DAH_READABLE_BREAK=all`, 90 s): 48.96 M of 49.44 M calls flagged;
  every called routine on every call except the known three (`nothing`, `nothing_1arg`,
  `lua_unref_checked` on a negative ref).
- `DAH_READABLE=on`, 300 s: route finished, on foot at the farm at loop 6000; 0
  `Warning:` lines. (A weak check, see step 1: it also passed a build with two broken
  list moves.)
