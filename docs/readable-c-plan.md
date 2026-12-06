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
