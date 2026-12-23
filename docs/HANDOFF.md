# Current state (2026-12-23)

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
- Manifest: **1492 verified / 75 written / 1 claimed** (1568 total).
- **VR on the Quest 3S** is planned, nothing built: `docs/vr-plan.md`, issues 059 to 064.

## Previous current state

**Start with `issues/`.** That folder is the list of what is needed — one `.md` per
issue, with epics, the format and the definition-of-done standard in
`issues/README.md`. Pick something `status: ready` whose `depends` are closed.
Finished handover snapshots live in `docs/HANDOFF-done.md` and are not current.

Branch `feat/typescript`. At that earlier snapshot the tree was clean: no probe
in `registry.c` or `CMakeLists.txt`, nothing from `/var/tmp` committed.

## Latest readable-C update (2026-12-23)

- **0x001A0090 facing_node_set_world**, **0x0014A2F0 update_if_less**,
  **0x0014A1D0 update_pair_if_less**, and **0x00123700
  inline_ids_state_update** are verified on `farm_from_title` (16/16, 17/17,
  17/17, and 17/17 replay cases respectively; live calls 31,881, 90,572,
  94,851, and 112,469, all with 0 mismatches and 0 skipped).
- **0x0009B740 camera_ring_update** is verified: replay 14/14 genuine cases;
  live 15,051 calls, 0 mismatches, 0 skipped over 300 s. Its composed write
  predictor covers both the orientation-ring and camera-array callees.
- **0x001DF9B0 mat4_multiply_full** is verified: replay 17/17 usable cases
  (one lifted-replay-unfaithful case excluded); live 140,805 calls, 0
  mismatches, 0 skipped over 300 s.
- **0x000B6FF0 box_bounds_vectors** is verified: replay 16/16 genuine cases;
  live 46,262 calls, 0 mismatches, 0 skipped over 300 s. A separate shadow run
  with its existing caller `box_world_bounds` also enabled finished with
  46,261 caller calls and 0 mismatches.
- **0x001DD430 resource_type_status** is verified: replay 15/15 genuine cases
  on `farm_from_title` and 24/24 on a dense `farm_pk_cows` capture; live 19,122
  calls, 0 mismatches, 0 skipped over 300 s. The captured resource headers are
  concentrated on type `0x50000`, so the other lifted branches were not
  independently exercised.
- **0x00197160 lua_token_index** is verified: replay 3/3 genuine cases; live 5
  calls, 0 mismatches, 0 skipped over 300 s. It returns 0 for the current token,
  a one-based table slot for a match, and -1 for a null current token or no match.
- **0x000B4B08 list_record_update** is verified: replay 8/8 genuine cases; live
  19 calls, 0 mismatches, 0 skipped over 300 s. Its predictor covers the owner,
  argument slots, visited records, list links, and possible data targets.
- Manifest: **1360 verified / 25 written / 1 claimed** (1386 total).
- The related `0x14358B` multiply remains deferred: registering it would
  change existing readable callers. The `0x108EA0`, movie family, and
  oversized write-range cases remain pending.

## Readable C by cheaper agents (issue 057, 2026-12-19)

- **Batches 13b–17 landed 2026-12-21** (in-session, no subagents per user): 28 routines
  verified live, 4 written. Batch 17 took the vector-append pair 69660/59E50 (7+5 calls):
  both open one slot at the end via their gap routine and write the new slot address
  through arg 0 — the callee's `ret 8` pops the two gap-call locals, so the tail's
  `[esp+…]` reads are relative to `E-0xC`, not the entry frame.
- **Batch 18 (2026-12-21): the "allocator wall" was a frame-marshalling wall.**
  11D560 (sorted_dword_insert) and 10E720 (dword_vector_insert) failed replay because
  their callees (0x10E520, 0x10E370, 0x40890) **read the caller's saved-register and
  scratch slots off the frame the original built** — `guest_call_raw` pushes args at
  different offsets, so the callee saw different memory and behaved differently. The
  fix: the glue rebuilds the original frame word for word (register pushes, arg pushes,
  return-address slot) and `guest_tail_jump`s into the callee at the exact entry esp.
  Both verified live (3 calls each, 0 mismatches, 300 s). Lessons: trace the callee's
  frame reads, not just its args; do esp arithmetic in hex carefully (E-0x20+12 is
  E-0x14, not E-8); `compare()` reports the FIRST difference only — an eax mismatch can
  mask a memory mismatch; `guest_arg(i)` reads from the CURRENT g_esp, capture args at
  entry before moving it. C79D0 (848 calls) likely unlocks the same way — its callee
  0x174850 reads caller slots too. (The trio it named as next landed in batch 19
  except 17BD70.)
- **Batch 19 (2026-12-21): C79D0 unlocked, plus the x87 pair.** C79D0
  (forward_range_request, 848 route calls — the biggest card) is a pure 6-arg
  forwarder to 0x174850; no frame marshalling was needed, only `guest_thiscall`
  with the handler's `this` = `[self+0x34]` and generous declared spans for the
  blocks reached through `[[arg+4]]` chains (9 replay cases, **424 live calls**,
  0 mismatches). CEEE0 (scale_lookup, RET_ST0): the found path's `fild` reads
  the frame slot the original overwrote — `[E-C+0x14] = [E+8]`, a hex slip that
  cost two rounds — and the multiply needs `x87_mul` (precision-control
  rounding), not plain double math; the found path also returns eax = table
  base. 1A72F0 (vec3_minmax_accum): min/max box over strided vec3s via
  `x87_compare_pushed`; its `esp += 4; return` is a plain `ret` (guest_return(0))
  and the writes function must NOT double-deref `guest_arg(3)`. All three
  verified live (4 and 3 calls, 0 mismatches, 300 s). Next: 17BD70 (170 insns,
  multi-loop trig table — needs `x87_fcos`/`x87_fsin`, precedent in vecmath.c);
  small 1-call cards 89980 / 8AEF0 / 5FF10; 9E0D0 (easy, 73
  insns of /6 arithmetic) was deferred from batch 15.
- **Batch 21 (2026-12-21): 17BD70, the last medium.** sincos_table_fill — the
  hierarchical trig-table builder (x87 sweep + halving loop) — passed replay
  2/2 and live (2 calls, 0 mismatches, 300 s) after two corrections: (1) the
  grader's R1 rejects raw `ptr + const` arithmetic — the table had to be
  modelled as a `float[]` view, not offset math; (2) the outer loop indexes
  **floats** (`edi + ebx*4`), not 16-byte entries — the first entry-struct
  reading passed nothing and the float-index reading matched eax exactly.
  Lesson: derive the stride from the lifted address expression, not from what
  the data "looks like". The x87 ring needed no modelling: every block is
  net-zero depth and no stale reads, so plain locals + the x87 helpers
  reproduce it. That empties the medium head: remaining cards are ~137 easy
- **Batch 22 (2026-12-21): six forwarders, all live first try.** 11DFD0
  (zero_fill_30), B83C0 (clear_return_self), CFCD0 (claim_object), 93BF0
  (node_list_erase_self), CF0B0 (curve_sample_next), 9BF40 (forward_flag_zero)
  — each a thin shell over a verified callee; the write functions mirror the
  callee's declared spans (undeclared_writes compares ALL RAM, so nested
  readable writes must be covered by the outer mask too). Lessons: (1) a
  struct field named `child_0x04` sits at offset 0 unless you pad it —
  `_Static_assert(offsetof(...))` catches this, and CFCD0's first replay did;
  (2) `POP32 esp,ecx; esp += 4; return` is plain `ret` again (93BF0: the
  esp += 4 is the return-address pop, guest_return(0)); (3) frame-slot writes
  (below entry esp) must NOT be declared — undeclared_writes returns -2 for a
  declared range inside the frame window; (4) 75470 stays out: its callee
  chain writes 63 KB, over the 32 KB snapshot cap, so no write function can
  cover it. Medium head after this batch: ~64 T2 cards, mostly 1–2 route
  calls, x87/SSE bodies, or callees that are not readable yet.
- **Batch 23 (2026-12-21): six wrapper mediums, all live first try.** 11D650
  (pool_take_clear), 1320B0 (vec4_send_zero), 6F620 (noop_clear60), AA6C0
  (construct_sentinel), 128C80 (quat_self_from_matrix), 125040
  (attachment_vec3). Lessons: (1) the R1 offset check fires on a single raw
  `addr + const` in a readable function — every field touch needs a named
  struct field, even one; (2) read the lifted branches, not just the straight
  line — 128C80 skips its whole call when `[self+0x24] == 0` and the filtered
  view hid it; the symptom was a callee-saved-register mismatch, not a memory
  one; (3) stack-arg `ecx` reassignment: 11D650's pool is the stack arg
  (`ecx = [esp+8]` before the call), not self; (4) local-frame addresses are
  observable through eax (1320B0 returns the aligned scratch pointer —
  reproduce `(esp-4) & ~0xF` exactly) and through stale reads (128C80 reads
  the slot below its quat — keep the garbage); (5) a callee's writes must be
  declared by the outer writes() from entry state — for pool_take_clear that
  means predicting the node as `[pool+0xCCC]` before the callee runs.
- **Batch 24 (2026-12-21): four more mediums, all live first try.** 49BD0 +
  89440 (erase-by-value over the 11C50 array eraser), 48F10
  (construct_tuned), 1AF060 (stamp_globals). Lessons: (1) float constants in
  lifted code must be decoded from the hex, not guessed — 0x3CA3D70A is 0.02f
  and 0x3DA3D70A is 0.08f, and three fields differed by a factor of ten until
  the replay diffs said so; (2) when a lifted body writes a run of absolute
  global addresses, build the struct from the base and keep the padding
  arithmetic honest (`unknown_0x1C[0x30]`, not `[0x4C]` — the _Static_assert
  catches it); (3) the xmm constants a body stores may be loaded after a
  call — read them where the original reads them; (4) 1AF060 is boot-time:
  farm_from_title reaches it exactly once, so its live evidence is 1 call at
  300 s. Deferred with notes: 181490 (SEH chain registration through
  `g_fs_base`, callee args in eax/edx not on the stack despite the pushes),
  D2200 (SET_LO8 leaves old eax bits in the return value on two paths).
- **Batch 25 (2026-12-21): four mediums, all live first try.** D1C80
  (flag_objects), FF280 (construct_record_248 — it is the Record248
  constructor, reusing records.c's struct), 113EE0 (reset_init_block),
  C6EB0 (construct_params). Lessons: (1) the filtered lift view hides the
  CMP operands — D1C80's loop guard looked like a null check on the slot but
  was `cmp u16 [obj+0x44], 0`; read the raw `_fa/_fb` lines before writing
  any branch; (2) a conditional-writer void routine goes BLIND when no
  captured case writes — declare every byte the routine *can* write (all
  non-null obj flags), not only the ones this case touched, so the control
  byte exists; (3) more float decodings: 0xC11CCCCD = -9.8f, 0x3F7FBE77 =
  0.999f, 0xBCF5C28F = -0.03f.
- **Batch 26 (2026-12-21): FEF30 retire_record_node**, live 4 calls 0
  mismatches. A doubly-linked list retire over the Record248 machinery; the
  record pointer doubles as its own handle (record +0 = index, +4 = live),
  which is exactly what construct_record_248 stamps. The read-only not-found
  path declares the list head as the control flip byte so the negative
  control still fires. The remaining medium head (91600, 8A730, 5AE00,
  37EA0, 5FE50, DDF10) is magic-number division (0x2AAAAAAB = /3,
  0x38E38E39 = /25) and frame-marshalled callees — a slower class, each
  needing the raw `_fa/_fb` trace.
- **Batch 27 (2026-12-21): the division class, four routines, all live first
  try.** 91600 shift_records (/3 magic, 24-byte records), 5AE00
  gap_shift_records (>>3, 8-byte records, backward), 37EA0 search_record
  (binary search, 0x1C records), 8A730 shift_records_72 (/72 magic).
  Lessons: (1) **magic-number division must be verified against the record
  size, not guessed** — 0x38E38E39 with sar 4 is signed /72 (M·72 = 2^36+8),
  not /25; the eax diff after fixing everything else was the tell; (2) the
  imul-high + sar + sign-correct pattern equals C truncating division, so
  plain `/` is faithful; (3) several of these park loop counters or scratch
  in slots **above** entry esp (arg slots, [E+4]/[E+C]) — visible writes
  that must be reproduced and declared, unlike frame slots below esp.
- **Batch 28 (2026-12-21): 5FE50 find_slot (RET_AL, slot-table lookup) and
  DDF10 erase_six_lists (six `node_list_erase` calls over list heads at
  self+0x44..0xA8).** DDF10's FACE0 arg0 is a frame slot below entry esp —
  invisible, so the glue passes a scratch pointer there and the writes fn
  must NOT declare it (frame-window rule). The grade's `R1 registers:
  g_esp` fires when a readable fn touches g_esp — pass the scratch in from
  the glue instead.
- **Batch 29 (2026-12-21): four boot-time x87 global inits (1AE890/1AE8B0
  init_scaled_a/b, 1AF470/1AF480 init_cos_a/b).** Lesson: `MEMF` in lifted
  C is a **float** load (`fld float`), `MEMD` is a double — reading a
  float global as double gave 1024.0 where the lifted wrote 35.0.
- **Batch 30 (2026-12-21): 135A50/135A60 tail-forwarders (guest_tail_jump
  with ecx = inner object, callee pops the caller's float arg), 1AE6E0
  clear_boot_block (tail to 0x8C090), 1AE5B0 init_cos_84 (guest_call +
  guest_pop_st0 over verified fast_cos).** `guest_tail_jump` glues must
  NOT call guest_return (the callee's `ret N` pops for the glue) and set
  g_eax after the jump.
- **Batch 31 (2026-12-21): 50F30 reset_state (field-init with a padded
  struct — the 0x1EC→0x1FC gap tripped a _Static_assert), 1AE630
  init_table (constant table; the callee's arg order is REVERSED from the
  push order — first push is the LAST arg block read), DDCE0
  bitmap_clear_fwd (callee ecx = entry ecx+4, NOT arg0+4 — DDCE0 ignores
  its ecx for the object but advances it for the callee).**
- **Batch 32 (2026-12-21): 7B9F0 scatter_copy (x87 ring as a pure value
  pipe — model final values, not the fst/fstp dance; the two chain links
  are +0x34 and +0x134, NOT the same offset — a debug print in the glue
  pinned it), EC3E0 quantize_pair (SSE; the swap's write to the caller's
  arg slot [E+8] is visible and must be declared; comiss jbe = `!(a > b)`
  so the block guard is plain `>`).**
- **Batch 33 (2026-12-21): eleven one-instruction accessors. `mov [ecx], imm`
  does NOT set eax — immediate-store setters are RET_VOID (the replay's
  eax diff caught all four at once). A raw `self + 0x38u` read grades R1 —
  even a one-field getter needs a padded struct.**
- **Batch 34-35 (2026-12-21): constructor arrays. A callee's write spans are
  relative to the ELEMENT (self+0x10+i*stride+field), not self+i*stride —
  an off-by-element-base undeclared write shows as "N words outside".
  The pointer-table loop's first entry was `self`, not `self+0x10` — trace
  the loop init register, don't assume it matches the ctor loop. R2 name
  fires on address-like tokens (d36c0) and R2 machine_words on `eax` in
  comments; callees clobber ecx — capture self before guest_call_raw.**
- **Batch 36 (2026-12-21): CE8A0 lookup_flag, E36C0 map_insert_via_slots —
  frame-marshalling wrappers whose pointer args point at the caller's own
  arg slots (pass `g_esp+4`/`g_esp+8` straight through). Both are `ret 8`
  despite the plain-ret look of the lift's tail block — read the return
  line of EVERY exit, not the first. A readable fn touching `g_ecx` also
  grades R1: return the popped ecx and let the glue assign it.**
- **Session end (2026-12-21): 1234 verified, 27 written, 1 claimed. Medium
  head exhausted: 680E0 deferred (needs 675D0 ported first — its callee
  writes are unknown), 181490 (SEH), D2200 (eax residue), 75470 (callee
  chain > 32 KB snapshot cap). Remaining easy head: 8A8E0/8A970 (60/95
  insn binary searches over 72-byte records), 363B0 (80 insns, callee is
  the empty routine 29B30).**
- **Batch 37 (2026-12-21): the last three easy-head cards.** 8A8E0
  find_record_slot (binary search over the 72-byte array; the empty-array
  path *returns immediately* — a truncated lift view had made it look like
  a fall-through, and the wrong model wrote through a double-dereferenced
  out pointer; the args are out-pointer/key-pointer, both deref'd once),
  8A970 insert_record_gap (opens an n1-record gap via two backward rep-movsd
  loops, counters parked in the caller's arg slots — visible writes), and
  363B0 erase_record_gap (the inverse over 20-byte records, 18 of 20 bytes
  copied, tail records handed to the verified empty 29B30; passed replay
  first try). All three verified live (1/1/3 calls, 0 mismatches, 300 s).
  Grade lessons: register-named locals (esi/edi) fire R1; arithmetic inside
  a `GUEST(...)` address argument fires R1 offsets — precompute the address
  into a variable first. Easy head now exhausted; next value is porting
  675D0 to unlock 680E0.
- **Batch 38 (2026-12-21): 675D0 insert_record_gap64 — the 680E0 unlock.**
  The 64-byte-record sibling of 8A970 (unrolled ×4 + remainder + tail loop,
  counters parked in the arg slots). No farm route reached it: its callers
  are vtable-reached and the one farm path (680E0) needs a non-empty
  sub-array. **Unlocked with a Lua eval chunk**: `instance
  .SetDirectedSpawnLevel(1, {{...}})` (the farm's own directed-spawn
  binding, 6A260 → 69A70 → 675D0) — new route `farm_dspawn` (txt symlink +
  .eval + tools/routes/lua/directed_spawn_level.lua). 2 replay cases pass,
  live 2 calls 0 mismatches, grade R3?. Lua 4.0 gotcha: no pcall — a chunk
  that errors dies silently (status=1 syntax / 3 runtime, no message).
  680E0 is now unblocked: its callee 675D0 is readable.
- **Batch 39 (2026-12-21): 680E0 rebuild_spawn_vector — the 675D0 unlock paid
  off at once.** Clears the 64-byte vector at self+0x6B0 (record64_erase over
  the whole range), then for each 56-byte sub-record of the last 0x11C record
  with a non-empty sub-array: scratch-copy, rng_in_range_float draw over the
  float pair at sub+0x10, insert_record_gap64 append, scratch + float bits at
  +0x38 + zero at +0x3C. Two traps: the erase happens *before* the empty
  branch, so the empty path erases too and returns the sub-array start, not
  self; and the loop re-reads the sub-count from the record each round (the
  append can land on top of the record array — that is why the scratch copy
  exists). All three callees were already readable, so the port is three
  guest_call sites. 4 replay cases, live 9 calls 0 mismatches, grade R2
  (42-line body, genuinely that shape). farm_dspawn route again. 1239 verified.
- **Batch 40 (2026-12-21): the three deferred cards, all closed.**
  **D2200 slot_take_or_release** — five paths, three of which return register
  residue: the return register is the low byte written over whatever the last
  load or callee left, so the no-node path returns the *entry* value masked,
  the release paths return the released object masked, and the emptying path
  returns the record pointer masked. The two null guards differ: the first
  leaves the caller's value, the second's load zeroes it. Grade R3?.
  **181490 construct_buffered_object** — the SEH card. The registration lives
  entirely in frame slots below entry esp and restores the chain before
  returning, so the port reproduces it slot for slot in the glue and the only
  visible effect is the chain value passing through. **The trap: `guest_call_raw`
  writes its arguments at `g_esp`, so calling at entry esp lands the return
  mark on the saved-chain slot and the restore reads `0xCA11BAC0` back into
  `g_fs_base`.** Replay cannot see this at all — `fs_base` is saved per case
  but never compared — and it passed 2/2 while the live shadow crashed at boot
  0.3 s. Fix: move `g_esp` below the SEH frame before the call, as the
  original's own pushes did. Grade R3?. **75470 construct_thread_pool** —
  unblocked by raising `READABLE_SNAP_BYTES` 32 KB → 96 KB (the pool's
  free-list thread is one 60 KB range) and lifting the matching cap inside
  `lists_writes_pool_thread_free_list`; the capture format is page-based and
  unaffected. 507B0 re-gated with the raised cap: 313 calls, 0 mismatches.
  1242 verified.
- **Batches 41–42 (2026-12-22): the easy head, fully harvested.** 57 routines,
  all verified live: batch 41 was the 38 trivial T1 boot stubs (class-init pairs,
  float/pointer table fills, free-list pushes, single-word boot setters, static
  getters, cubic forwarders, the 0x400-record free pool); batch 42a took 7 small
  accessors; batch 42b took the 12 remaining T2s — the std::vector range family
  (59C40/5CA70 erase, 59B40 insert, both element sizes 0x4C/0x1C, magic-number
  division replaced by honest C division) and six boot constructors
  (CE570, 134650, DB2D0, 97950, D1E30, 677B0) plus 7B900 matrix_gather_rows.
  **The grade's R1-offsets rule fires on any numeric literal inside a `GUEST()`
  address argument — precompute into a variable, or (better for field soup) use
  a padded struct with `_Static_assert` and typed-pointer array indexing.**
  Two faithfulness catches: 59B40 parks its two split counts in the caller's
  arg slots `[E+4]`/`[E+8]` (glue writes them, declared); 10E370's empty-vector
  path returns arg0, not 0. 134650's slot has an 8th write (float at +0x1C) and
  D1E30's float loop runs 16 iterations (contiguous 0x8DC..0x9DC runs) — both
  caught by replay word diffs, not inference. **Easy and medium cards are now
  both at 0; 1299 verified, 27 written, 2837 hard remain.**
- **Batch 20 (2026-12-21): the four deferred smalls.** 89980 (retire_global_block,
  tail-jump chain via `guest_tail_jump` after a real `guest_thiscall` notify),
  5FF10 (refresh_selection, two callee calls + kind-pick), 9E0D0
  (records_drop_between, magic-number signed /20 reproduced literally — passed
  replay first try), 8AEF0 (records_grow_by_12). All four verified live
  (1 call each, 0 mismatches, 300 s window — thin, but the corpus calls each
  exactly once). Two lessons: (1) **hex esp arithmetic again** — the callee's
  `ret 8` pops the local pair, so the caller's tail `[esp+0x18]` is `[E+C]`
  (the third arg), not `[E+8]`; a static trace that keeps making the same
  subtraction slip is the failure mode, and the decisive tool was a
  **passthrough diagnostic**: a temporary `getenv` branch in the glue that
  calls the lifted routine verbatim (mark at `[E]`, `g_esp = E`) — if the
  passthrough passes replay but the port fails, the port is wrong, and
  instrumenting the passthrough shows the true writes without trusting any
  trace. (2) `guest_call_raw` restores `g_esp` itself, so a callee that pops
  its own args needs the frame rebuilt (register-push slots included) but no
  manual esp fixup after the call.
- **Capture and replay** (`src/readable/replay.c`): `DAH_READABLE=capture` records real
  calls (RAM + the contiguous window, pages stored once); `DAH_READABLE=replay` checks a
  readable routine against them in seconds, no game. `DAH_CAPTURE_VAS` records routines
  not written yet. Sampled calls only: `verified` still needs the live run.
- **One check:** `tools/readable_check.py 0xA 0xB ...` (replay) / `--live` (the gate).
  Fail-closed; refuses when files outside a routine's scope are changed.
- **The skill:** `.agents/skills/readable-c/SKILL.md`. Next: a corpus, task cards, a
  pilot with a cheaper model (057's DoD).

## The game in the browser, on the GPU (issues 054, 055, 2026-12-18)

- **Architecture (user's decision, 2026-12-18):** the whole recompiled game in wasm is
  the core; the browser is its front end (GPU, sound, input). "Cut 1": the game's own
  draw work, taken at the executor's `Nv2aBackend`, drawn with WebGL2. Cut 2 (three.js
  drawing the game's objects from its state) can be layered on later. The three.js
  page with the TypeScript engine is the reconstruction viewer (`/viewer.html`), not
  the game; it no longer runs the wasm game unless `?wasm=1`.
- **`/` is the game** (`web/render/index.html`, `src/game.ts`): its frames, your
  buttons from the logos on. Build `WEB=1 tools/wasm_boot_build.sh`; serve from
  `web/render`: `DAH_DISC=../../game_files DAH_SAVES=<a scratch copy of the saves>
  DAH_HTTPS_CERT=~/.local/share/dah-dev-cert/cert.pem
  DAH_HTTPS_KEY=~/.local/share/dah-dev-cert/key.pem npx vite --host 0.0.0.0 --port 5199`;
  open `https://192.168.86.102:5199/` (HTTPS for SharedArrayBuffer; self-signed).
  `?draw=gl|cpu|0`, `?route=<name>` (plays a route, then hands over the pad), F2 log.
- **WebGL2 back end** `src/dah_gpu_webgl.c` (issue 055): batches, combiners
  (`src/dah_rc_glsl.c`, shared with the SDL3 back end), vertex programs, render to
  texture, all on the GPU. The frame goes to the page as an ImageBitmap (no readback),
  at 2x with MSAA 4, aniso 16, trilinear and the title's gamma ramp: the desktop's
  `play.sh` set (`?enhance=0` the console's own 640x480; `?scale= ?msaa= ?aniso=
  ?trilinear= ?present=0`), plus A2C and CAS; texture packs (`?texdump=1`, F4). The
  farm at 30 (headless RTX). Same-flip GL/CPU comparison: two diffs open (055 item 9).
- **Sound** (055 item 6): the APU's output copied to a ring in guest memory, played by
  an AudioWorklet (`web/render/src/audioOut.ts`), which paces the APU while it runs;
  starts on the first click or key (`?sound=0` off). 0 gaps over ~180 s headless.
- **Start-up 0.5 s:** the saves list used to carry the 5.2 GB of sparse partition
  images, copied into the browser at every start (~60 s). The runtime makes its own.
- **Headless checks:** Playwright's Chromium
  (`~/.cache/ms-playwright/chromium-1255/chrome-linux64/chrome --headless=new --no-sandbox
  --use-gl=angle --use-angle=gl-egl --ignore-gpu-blocklist`: the real GPU), not Firefox
  (no WebGL headless). `?report=1` posts the log and a PNG every 10 s to `/log`.
- Crypto's position equals native's over a jump and three jetpack flights
  (`DAH_POSLOG`, `tools/wasm/cmp_pos.py`); the proxy step is exact on the wasm-built
  world (`DAH_CAPTURE`).

## The farm from the disc (epic 043): entry found, collision traced, wasm link test (2026-12-17)

- **044 done.** The front end hands the farm a block path, a warm group and the
  progress store (`docs/level-load.md`). Only 7 of the store's 64 entries come from the
  save; the rest are front-end scripts'. `DAH_LUA_TRACE` now logs call arguments.
- **046 done.** The player's cast meets terrain shapes built by `world.Load("terrain")`
  from each `terrain` record's collision tail (block 2), the tree built at load.
  `world.Load` reaches 3,380 routines / 545 KB: not hand-portable.
- **047 done: the user chose wasm.** The lifted game compiles unchanged; on the proxy
  step `0x12B2F0` (two captured calls) the native harness equals the live game and wasm
  equals native-exact, byte for byte (`tools/wasm_build.sh`, `tools/wasm_capture.sh`,
  `docs/physics-step-plan.md` § wasm). Guest memory is **two** stores (RAM; the
  contiguous window + tiled alias), not one. Rule 13 has the written exception.
- **Next: 052** (the wasm runtime: boot to the farm, headless). **051**: `rsqrtss`/`rcpss`
  are the host CPU's estimates (AMD here, Intel on the console); native and wasm differ
  only there.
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
