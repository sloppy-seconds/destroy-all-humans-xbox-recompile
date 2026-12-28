# Current state (2026-12-29)

Branch `main`, local, not pushed. What is needed: `issues/`.

## VR on the Quest

- **Played on a Quest 2 on 2026-12-24**, on the farm, at about 28 of the game's 30 pictures a second and with the
  head followed at 71. What was slow, what crashed and what is left: `docs/vr-plan.md`, "On a Quest 2".
  Installing and playing: `docs/quest.md`; the app: `android/README.md`; the camera: `docs/vr-camera.md`.
- **Next, with the user in the headset:** a session of 15 minutes or more with the cable in (is the crash gone?), a second start
  (are the pauses gone?), `DAH_GPU_MIP_BIAS=1.0` against shimmer. Then the saucer, the jetpack, first person, vibration.
- **The PC with the headset's shared changes**: `farm_from_title`, 110 s, no window, 2x and MSAA 4, one run each: 61.3 s of processor time
  before, 56.2 after, 54.3 the second time, when 85 pipelines were made ahead in 0.1 s and none inside a frame (8 the first time).
  The picture has not been compared again. What is left to check: issue 066.
- The toolkit commits are on `feat/android` in the submodule, local like `feat/wasm-runtime` under it.
  **Both must be on the fork before this repository is pushed.**
- Open: a crash in DirectSound's voice list, not from this work (issue 065).

## Readable C

**Totals: 3396 verified, 333 written, 1 claimed** (3730), updated 2026-12-29.

- Finished verification snapshots are archived in `docs/HANDOFF-done.md`.
- **Verified on 2026-12-29:** `0x0011C820` (`prop_base_delete`, renamed from the numeric-suffix name) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 2 calls, 0 mismatches, 0 skipped; break 2/2; on 2 calls, 0 mismatches. Replay passed 1/1 case in `farm_pk_cows_nh`; grade R3? with no findings.
- **Verified on 2026-12-29:** `0x000DDE30` (`resource_cache_construct`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 5 calls, 0 mismatches, 0 skipped; break 5/5; on 5 calls, 0 mismatches. Replay passed 3/3 in `farm_jetpack_nf` and 2/2 in `farm_pk_cows_shape_extra`, with 0 undeclared and 0 too-big; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x000FE860` (`script_safe_area_x`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 3 calls, 0 mismatches, 0 skipped; break 3/3; on 3 calls, 0 mismatches. Replay passed 2/2 cases in `farm_jetpack_ng`; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x000FE810` (`script_screen_height`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 4 calls, 0 mismatches, 0 skipped; break 4/4; on 4 calls, 0 mismatches. Replay passed 3/3 cases in `farm_jetpack_ng`; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00100A60` (`script_controller_button`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 7398 calls, 0 mismatches, 0 skipped; break 7397/7397; on 7397 calls, 0 mismatches. Replay passed 12/12 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x001009B0` (`script_controller_connected`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 2 calls, 0 mismatches, 0 skipped; break 2/2; on 2 calls, 0 mismatches. Replay passed 2/2 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00100B20` (`script_controller_motor`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 16 calls, 0 mismatches, 0 skipped; break 16/16; on 16 calls, 0 mismatches. Replay passed 4/4 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x0010BDB0` (`attached_effect_set_strength`) passed the formal live gate on `farm_zap_cows` at 300 s: shadow 5938 calls, 0 mismatches, 0 skipped; break 5938/5938; on 5935 calls, 0 mismatches. Replay passed 12/12 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x0011AEC0` (`played_effect_take_place`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 156 calls, 0 mismatches, 0 skipped; break 150/150; on 156 calls, 0 mismatches. Replay passed 9/9 cases in `farm_jetpack_nh` and 3/3 in `farm_pk_cows_shape_extra`; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x000F84A0` (`text_get`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 7580 calls, 0 mismatches, 0 skipped; break 7580/7580; on 7580 calls, 0 mismatches. Replay passed 9/9 cases in each of `farm_pk_cows_shape_extra` and `farm_jetpack_ng`; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x000FC7A0` (`tween_wave`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 33 calls, 0 mismatches, 0 skipped; break 33/33; on 33 calls, 0 mismatches. Replay passed 5/5 cases in `farm_jetpack_ng` and 3/3 in `farm_pk_cows_shape_extra`; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x000FC6D0` (`tween_ease`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 2 calls, 0 mismatches, 0 skipped; break 2/2; on 2 calls, 0 mismatches. Replay passed 2/2 cases in `farm_jetpack_ng` and 1/1 in `farm_pk_cows_shape_extra`; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x0010FED0` (`vector48_insert`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 30 calls, 0 mismatches, 0 skipped; break 22/22; on 22 calls, 0 mismatches. Replay passed 6/6 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x0010C6D0` (`track_player_list_start`) passed the formal live gate on `farm_jetpack` at 300 s: shadow 15 calls, 0 mismatches, 0 skipped; break 15/15; on 15 calls, 0 mismatches. Replay passed 4/4 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x0012F770` (`ragdoll_velocity`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 1265 calls, 0 mismatches, 0 skipped; break 1304/1304; on 1305 calls, 0 mismatches. Replay passed 11/11 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x0012F830` (`ragdoll_spin`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 834 calls, 0 mismatches, 0 skipped; break 834/834; on 834 calls, 0 mismatches. Replay passed 10/10 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x001064E0` (`prop_spots_place`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 179 calls, 0 mismatches, 0 skipped; break 178/178; on 177 calls, 0 mismatches. Replay passed 8/8 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00100AC0` (`script_controller_axis`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 59154 calls, 0 mismatches, 0 skipped; break 59164/59164; on 59154 calls, 0 mismatches. Replay passed 14 usable cases with one unfaithful case excluded; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00100BD0` (`script_access_get`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 7476 calls, 0 mismatches, 0 skipped; break 7476/7476; on 7476 calls, 0 mismatches. Replay passed 2/2 cases in `farm_pk_cows_shape_extra`; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00100940` (`script_access_clear`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 5 calls, 0 mismatches, 0 skipped; break 5/5; on 5 calls, 0 mismatches. Replay passed 3/3 cases in both `farm_jetpack_ng` and `farm_pk_cows_shape_extra`; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00100B80` (`script_access_set`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 8 calls, 0 mismatches, 0 skipped; break 8/8; on 8 calls, 0 mismatches. Replay passed 3/3 cases in `farm_jetpack_ng` and 2/2 in `farm_pk_cows_shape_extra`; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x001339E0` (`ragdoll_leave_state`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 6 calls, 0 mismatches, 0 skipped; break 6/6; on 6 calls, 0 mismatches. Replay passed 3/3 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00130100` (`ragdoll_all_limbs_answer`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 31 calls, 0 mismatches, 0 skipped; break 31/31; on 31 calls, 0 mismatches. Replay passed 5/5 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00133900` (`ragdoll_enter_state`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 4 calls, 0 mismatches, 0 skipped; break 4/4; on 4 calls, 0 mismatches. Replay passed 3/3 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x0001C630` (`state_delete`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 54 calls, 0 mismatches, 0 skipped; break 108/108; on 180 calls, 0 mismatches. Replay passed 5/5 cases; grade R3? with no findings. The `farm_jetpack` route had zero target calls and was not accepted.
- **Still written but not verified:** `0x000956B0` (`listener_queue_of`) builds at R3?, but no replay cases were captured on `farm_scan_cows`, `farm_from_title`, or `farm_jetpack`, including caller-aware and nested-capture attempts; live verification has not run.
- **Still written but not verified:** `0x00076DA0` (`embedded_child_address`) builds at R3?, but the `farm_from_title` capture completed all 23 steps with zero target cases; the older coverage count is not verification and no live run was accepted.
- **Still written but not verified:** `0x00081C80` (`special_value_lookup`) builds at R3?, but its `farm_pk_cows` capture recorded zero target cases; the combined coverage ranking was from another route, so no live run was accepted.
- **Still written but not verified:** `0x000329C0` (`timed_state_float_store`) builds at R3? with no findings, but its `farm_from_title` capture completed with zero target cases; no replay or live verification was accepted.
- **Still written but not verified:** `0x000417C0` (`script_value_read`) builds at R3? with no findings, but the default replay corpus and a fresh 300 s `farm_from_title` capture recorded zero target cases; the capture finished all 23 route steps and produced no replay store, so no replay or live verification was accepted.
- **Still written but not verified:** `0x00143034` (`indirect_get`) builds at R3? with no findings, but replay is NOT-REPLAYABLE (21/21 unfaithful in `farm_from_title`; 24/24 in `farm_pk_cows_shape_extra`). The 300 s `farm_from_title` live shadow run failed with 9,593,622 calls, 11,682 mismatches, and 0 skipped; no break, on, reference, or final checker PASS was accepted. Caller `0x0020EBF0` invokes `QueryPerformanceCounter` (`0x0014355E`) immediately before this getter, so the pointed-to value is mutable timing state.
- **Still written but not verified:** `0x000FE780` (`screen_call`) and `0x000FF090` (`control_pressed_or_repeats`) replay 13/13 and 12/12, but `writes()` overflowed on 13/13 and 12/12 cases; live checks would skip them and fail past 1 in 10.
- **Still written but not verified:** `0x000E5FF0` (`handle_owner_set_handle`) replays 16/16 with 0 too-big, but its 300 s `farm_from_title` shadow run had 45,789 calls, 0 mismatches, and 3 skipped calls; the shared release write set declines the unissued-owner teardown.
- **Still written but not verified:** `0x000E3650` (`shared_object_copy`) replays 5/5 with 0 too-big, but its 300 s `farm_pk_cows` shadow run had 186 calls, 0 mismatches, and 7 skipped calls; stopped before break/on/reference/final PASS.
- **Still written but not verified:** `0x000E3430` (`resource_object_share`) replayed 12/12 in `farm_jetpack_i145` and 10/10 in `farm_pk_cows_shape_extra`, but `writes()` overflowed on 3 cases in each corpus; the two graphics-buffer resource types are declined, exceeding the 10% live skip allowance. No live gate was launched.
- **Still written but not verified:** `0x0008C0D0` (`buffer_grow`) replayed 4/4 with 0 too-big, but a fresh 300 s `farm_from_title` shadow run recorded zero target calls; stopped before break/on/reference/final PASS.
- **Still written but not verified:** `0x0008C0B0` (`block_zero_init`) replayed 1/1 with 0 too-big, but a fresh 300 s `farm_from_title` shadow run recorded zero target calls; stopped before break/on/reference/final PASS.
- **Still written but not verified:** `0x000D5200` (`mem_copy`) replayed 15/15 with 0 too-big, but its 300 s `farm_pk_cows` shadow run had 3,985,818 calls, 0 mismatches, and 6 skipped calls; stopped before break/on/reference/final PASS.
- **Still written but not verified:** `0x000F8CF0` (`list_erase_range`) replayed 4/4, but `writes()` overflowed on 1 of 4 cases (25%, above the 10% live skip allowance); no live gate was launched.
- **Still written but not verified:** `0x00168600` (`lanes_above_threshold`) builds at R3? with no findings, but the 300 s `farm_from_title` capture completed the route with zero target cases and no replay store; no live gate was launched.
- **Still written but not verified:** `0x0003BF80` (`byte_getter`) builds at R3? with no findings, but its fresh 300 s `farm_from_title` capture completed all 23 route steps with zero target cases and no replay store; no replay or live verification was accepted.
- **Still written but not verified:** `0x0002FAF0` (`value_list_remove`) builds at R3? with no findings, but its fresh 300 s `farm_scan_cows` capture recorded zero target cases and no replay store; no replay or live verification was accepted.
- **Still written but not verified:** `0x000E3080` (`object_sets_keep`) replayed 10/10 on `farm_jetpack_nf`, but its 300 s `farm_pk_cows` shadow had 758 calls, 0 mismatches, and 1 skipped call; stopped before break/on/reference/final PASS.
- **Still written but not verified:** `0x000FBC30` (`part_wait_over`) replayed 12/12 and 18/18 on two stored corpora, but its direct callee `0x000D83E0` executes `rdtsc` before `allmul`/`alldiv`; no clean live-gate candidate.
- **Verified on 2026-12-28:** `0x00168690` (`vec4_replace_below`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 792 calls, 0 mismatches, 0 skipped; break 792/792; on 726 calls, 0 mismatches. Fresh replay capture passed 10/10 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00168640` (`vec4_inverse_sqrt_lanes`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 792 calls, 0 mismatches, 0 skipped; break 726/726; on 726 calls, 0 mismatches. Fresh replay capture passed 10/10 cases; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00095700` (`sorted_words_find`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 10 calls, 0 mismatches, 0 skipped; break 8/8; on 9 calls, 0 mismatches. Fresh replay capture passed 3 usable cases with 1 unfaithful snapshot excluded; grade R3? with no findings.
- **Verified on 2026-12-28:** `0x00095640` (`hash_find_address`) passed the formal live gate on `farm_pk_cows` at 300 s: shadow 7 calls, 0 mismatches, 0 skipped; break 13/13; on 8 calls, 0 mismatches. Fresh replay capture passed 4/4 cases; grade R3? with no findings.

- **How they were checked** is in the manifest, routine by routine. `verified` means: the live gate, or a trace with its deliberately
  broken twin caught on every call; 0 mismatches and nothing skipped. A routine with one skipped call stays `written` (the user's
  decision, 2026-12-23). `written` means it compiles and was compared with the disassembly by its author, no more.
- **What the checks found in code that was committed as verified:** the slot pool's rebuild (0xD87A0), the jetpack states'
  `reaction_allowed`, and the scene pass 0xF6420, which left out a call. Each had passed on the calls it was given.
- **Not checked at all yet:** the last three lists (166 routines: `q1`, `p2`, `p4` below). Run these first.
- **All of it switched on at once** (`DAH_READABLE=on`, 2026-12-25): `farm_jetpack` (finished),
  `farm_zap_cows` and `farm_pk_cows` ran their 200 s without a crash. A first run had crashed at once: 0x00113FF0 read an argument from
  the wrong place (fixed). That is a smoke test, not a comparison with the original.
- **Differences still open** (all `written`):

  | routine | what differs |
  |---|---|
  | 0xF6420 (the scene pass) | 3,318 of 5,298 calls: the watching: the original clears flag 0x10 of a node (`+0x2C`), the nodes are not watched, so the readable run finds it cleared and leaves out one call |
  | 0xE1220 | probably the tool: the original ends in a jump to a Direct3D routine, which trace does not see, so it records that routine's own first call instead |
  | 0xE65D0 | 71 of 7,664 calls: probably the watching: the lifted run's calls load the texture, its `+0x1C` is not watched, so the readable run finds it loaded and asks for nothing |
  | 0xFAD20 (1 of 292), 0x12B890 (1 of 1), 0x136DF0 (6 of 36), 0xDEDF0 (2 of 55) | not looked into; watched memory suspected |
  | 0x1129F0, 0xD0AB0, 0x122D20, 0xE6A90, 0xE6ED0, 0xF0600, 0xF0DD0 | the unused upper half of an argument or of ecx: probably harmless |

- **Cannot be traced:** 0x128040, 0x12A7E0, 0x12D960, 0x130650, 0x136470. **Never called on the routes:** 0x112890, 0x126150, 0x131600,
  0x52F20, 0x53160; 0x93480 is called but always returns early.
- **Left out on purpose:** 0xE37E0, 0xE35F0 and 0xE6430 (the user's decision), and 0xF85D0, 0xF86D0, 0xE3430, 0xE3650, 0xDAAE0, 0xD83E0,
  0xECD20 (the water), 0xDD5B0 (never returns), 0xF7AF0 (its result is in xmm0).
- **Names that mislead**, kept for now: `speed` at +0x20 in `movement_owner.c` is the height above the ground; `sound` at +0x104 in
  `health.c` is the building's collision body; `camera_array_update` (0x92EC0) lays points along a curve.
- **Unfinished lists** are on branches of their own, not merged and not checked: `wip/readable-q2`, `-q3`, `-r1`, `-r2`, `-s1`, `-t1`, `-u1`.
  Working files (traces, job lists, the lists not started) are in `/var/tmp/dah-wt`; `BRIEF.md` there is what a writer is given.
- The lookup table in `registry.c` holds up to 4,096 routines at its size: raise `INDEX_BITS` after that (the compiler says so).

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
