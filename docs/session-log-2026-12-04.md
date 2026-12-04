# Session log, 2026-12-04: fresh-eyes review and the `BlockOnTime` override

A running log: what was done, why, and what it showed, positive or negative. Newest
entries at the bottom. The analysis these entries support is in
`docs/fresh-eyes-review.md`.

Window convention (AGENTS.md rule 11): every result states how long the run was.
**Runs 3–6 below were cut off at ~20 s by the watchdog** (see entry 9); their flip
counts are 20 s counts.

---

### 1. Orientation: read the evidence, not the conclusions

- **What:** read `HANDOFF.md`, `visibility-spin-brief.md`, the uncommitted
  `gpu-progress-plan.md`, the section index of `apu-list-corruption.md` (3,800
  lines), and `git log v0.18.0..HEAD` in the submodule (63 commits).
- **Why:** you asked for an independent check. The docs' conclusions have been
  retracted several times, so I used them only as pointers to code.
- **Result:** the last twelve submodule commits are probes, eleven of them documented
  as negative. Every one grades the walk's own decoding.

### 2. Verify "Lie 1": `dma_resolve()` bound

- **What:** read `nv2a_pb_exec.c:124` and `294b343` (top-down allocator).
- **Why:** the plan claimed the bound became unconditional.
- **Result: confirmed.** The bound is upstream code. Our top-down allocator puts the
  first grant near 64 MB, so `offset < g_contig_high` holds for nearly every offset.
  It turns desync into memory damage; it does not cause desync.

### 3. Verify "Lie 3": the `D3D_BlockOnTime` override

- **What:** read the override (`src/recomp_manual.c`), the title's real
  `D3D_BlockOnTime` (`0x1DF560`), and its callers `D3D_MakeRequestedSpace_8`,
  `D3D_BlockOnResource` and `KickOffAndWaitForIdle` in `src/recomp/gen/recomp_0046.c`.
  Also read the toolkit doc `d3d8ltcg-device-context.md`.
- **Why:** the override removes the title's only back-pressure on the GPU.
- **Result: confirmed, and the toolkit doc already describes this failure.**
  `MakeRequestedSpace` waits once and then advances its write limit without
  re-checking. With the override it overwrites unread ring space. The doc's symptom
  list (garbage state, `[PB] bad target` after a ring wrap) matches ours. The override
  (`836fa4b`, 11-30) was layered on top of the honest semaphore publisher (11-29), and
  every measurement since 11-30 was taken with it on.

### 4. Check `DAH_RAM_ACK` (set in every repro script)

- **What:** found the spinning site `0x001F0734` in `sub_001F05CF`.
- **Why:** a host thread clearing a guest word in every run is a suspect.
- **Result: misidentified in the docs.** The code calls it a D3D handshake, but the
  toolkit categorises the function as `game_audio`. It sits among the DirectSound HRTF
  code and is called from APU code. It is an audio DSP mailbox. Not tested yet.

### 5. Verify "Lie 2": `*get = put`

- **What:** `git blame` on `xbox_memory_layout.c:1922`.
- **Result:** real, but **upstream code, not ours**. It only matters after a lap.

### 6. Look for an existing fix for the KEVENT wait

- **What:** searched `references/` for `BlockOnTime`.
- **Result: positive.** `references/blinx2-xboxrecomp` (blinx2-v0.16.0) describes our
  11-30 menu freeze almost word for word. It has a PGRAPH notify interrupt
  (`nv2a_gr_notify.h`) and a guest-KEVENT shadow.

### 7. Count dead code in the submodule

- **Result:** the store tracer is disabled in CMake. Ten `DAH_PB_*` probes default
  off. `MODPUT` and the containments default on. List in the review doc §5.

### 8. Wrote `docs/fresh-eyes-review.md`

### 9. Experiment 1: `DAH_BLOCK_ON_TIME=0`, nothing else (run `bot0`)

- **Why:** the plan's own first experiment. Prediction: the menu spin returns.
- **Result:** dump shows `eax=C0000001`, ICALL ring all `FE000128` (kernel wait),
  `PUT=GET`. Consistent with the prediction.
- **Caveat found later (entry 15):** this was a 20 s snapshot, not a confirmed hang.

### 10. Read the wait itself

- **What:** `loc_001DF6A8..loc_001DF6B4`.
- **Result:** `KeWaitForSingleObject(dev+0x1DCC)` is retried while it fails.
  `dev+0x1DCC = 0x1EA73C`, matching the dump. After waking, the function still spins
  until the semaphore passes the fence (`loc_001DF697`), so setting the event early
  cannot let it run ahead.

### 11. Assess porting blinx2's notify interrupt

- **What:** compared blinx2's wiring with our tree.
- **Result: negative for a straight port.** Most of the IRQ machinery exists here, but
  blinx2 assumes NV2A registers are plain RAM. On our build that assumption fails, which
  led to entry 12.

### 12. Finding: the POSIX register trap splits registers

- **What:** read `nv2a_mmio_hook.c`, `nv2a_core.c` (`pgraph_write`).
- **Result: new finding.** Our `49c8f8c` write-traps all 16 MB (upstream Windows traps
  only PVIDEO). Guest writes go into the model, guest reads come from RAM, so the guest
  never reads back what it wrote. A decode miss `mprotect`s a page read-write
  permanently. Possible consequence, not yet verified: the D3D vblank ISR never claims
  a vblank on Linux (every log shows the first three as `declined`).

### 13. Implemented: software-method hook (method 5 sets `BlockOnTime`'s event)

- **Submodule**, branch `feat/d3d-swmethod-hook` (uncommitted):
  - `nv2a_pb_set_swmethod_hook()`, called on any non-zero `NO_OPERATION`.
  - `xbox_KeSetGuestEvent()`.
- **Project:** `dah_d3d_swmethod()` sets `dev+0x1DCC` on method 5.
- **Why:** models the effect of the interrupt the console raises, without needing the
  register semantics from entry 12.

### 14. Experiment 2: hook + global `RECOMP_TITLE_KEVENTS=1` (run `bot1`)

- **Result: negative, and informative.** It hung after 1 flip on `0x1EA72C =
  dev+0x1DBC`, D3D's **vblank** event (`D3DDevice_BlockUntilVerticalBlank`). Nothing
  sets it, consistent with entry 12's vblank suspicion. Shadowing every title-built
  event trades one hang for another. That matches `level-load-stall.md`'s "breaks boot
  at 1 frame".
- **Follow-up:** added a per-event opt-in, `xbox_KeTitleEventAllow()` (submodule). The
  project registers only `dev+0x1DCC`. Added `DAH_NO_SWMETHOD=1` for A/B.

### 15. Experiment 2b, then the watchdog discovery (runs `bot2`, `bot3`)

- **Result:** method 5 fires and the event is set, the menu spin is gone, and the run
  reaches the farm load. The dump showed the title in the visibility poll.
- **Then a measurement error caught:** `RECOMP_WATCHDOG_SECS` is a timer. It dumps at
  N s and `_exit(3)`s, hang or not. Runs `bot0`–`bot3` were all cut at ~20 s. AGENTS.md
  had described it as dumping "at a hang"; corrected there and in the review doc.

### 16. Clean A/B/C: 180 s each, no watchdog (runs `abc_*`)

| run | condition | flips | draws | reached farm | bad targets |
|---|---|---|---|---|---|
| control | override on (default) | 422, stalled | ~7,400 | no | 1 |
| exp 1 | override off | 369, stalled | ~4,000 | no | 0 |
| fix | override off + hook | 779, stalled | ~86,200 | **yes** | 0 |

- **Positive:** the fix gets much further than today's default.
- **Negative/unexpected:** the control also stalls (~420 flips) in this headless
  driver. That contradicts `HANDOFF.md`'s 11,611 flips, so the old baseline is stale.
- **Inconclusive:** desync counters are ~0 everywhere at this length.

### 17. You observed the fix frozen in the farm mission. Captured the freeze (run `frz`)

- **What:** a wait on a condition (two `0.00 fps` lines), then a gdb all-thread
  backtrace, then the watchdog dump at 110 s.
- **Result:** the executor thread is **idle** (`nanosleep`), `PUT == GET`. The title is
  in `sub_000EA0D0` → `GetVisibilityTestResult`, returning `D3DERR_TESTINCOMPLETE`
  (`0x88760828`). This is the freeze from `visibility-spin-brief.md`, now reproducible
  in about a minute.

### 18. Which report is missing (run `rep`, `DAH_REPORTLOG=2`)

- **What:** made `DAH_REPORTLOG=2` log every `GET_REPORT`. At the freeze, used gdb to
  read the report tables, the device's table array (`dev+0x7D4`), and the guest stack.
- **Result:**
  - The executor writes reports correctly: six targets (slots 0–2 of the tables at
    `0x80D85000` and `0x80D83000`), all marked done.
  - The poll's argument is `index=0x800` → table 8 → `0x80D83000` slot 0.
  - That slot is **re-armed**: fence `0x12B5`, done `FFFFFFFF`. Its `GET_REPORT` was
    never submitted.
  - Device state: write cursor `0x813C38DC`, `DMA_PUT = GET = 0x813B8F08`. About
    **43 KB were written but never kicked**, holding fences `0x12A4..0x12CB`. The
    newest is `0x12CB`; the semaphore is at `0x12A3`.
  - The poll kicks only when the slot's fence is the newest, so it never kicks.
- **This retires the "dropped command" and "wrote it elsewhere" readings.** The
  command is sitting un-submitted in the title's own pushbuffer.

### 19. Hypothesis: D3D's "no GPU" kick path — negative

- **What:** `CDevice_KickOff` has a branch that repoints `dev+0x1C20` (the channel
  register block) at `0x1E84B0` in XBE data, which would send PUT into RAM.
- **Result: ruled out.** In the frozen process `dev+0x1C20 = 0xFD800000` (the real
  registers), and `dev+8 = 3` takes the normal path.
- **Open:** what is supposed to submit a fence older than the newest when the title
  only polls? Next: read `D3D_SetFence`'s kick condition, and where else PUT is
  written.

### 20. Who submits a fence that is not the newest? (static reading)

- **What:** read `D3D_SetFence` (`0x1DF4A0`), then every writer of the channel PUT
  (`[dev+0x1C20]+0x40`).
- **Result:**
  - `SetFence(flags)` advances the newest fence by 2 and kicks only if flag bit 2 is
    clear. So the 20 un-submitted fences (`0x12A5..0x12CB`) were all set no-kick. That
    is normal D3D behaviour, not a lifting error.
  - PUT writers: `CDevice_KickOff`; device init/teardown (`sub_001DE940`,
    `sub_001DEE10`); `sub_001DF250`/`sub_001DF2D0` (read side); and `sub_001DF430`, a
    second kick routine. Its only caller, `sub_001DB8F0`, is reached only via a
    callback stored next to a `0xABCDEF00` magic in device init. That looks like a
    debug-monitor or profiler hook, so probably not called on retail.
- **Negative:** static reading did not find the console-side submitter. Switched to an
  experiment rather than reading further (entry 21).

### 21. Experiment: hand-submit the pending pushbuffer in a frozen process (run `kick`)

- **What:** reach the freeze, then use gdb to write `DMA_PUT = dev[0] & 0x0FFFFFFF`
  (D3D's write cursor) into the PFIFO page, which we leave writable.
- **Why:** decides between "the freeze is only a missing kick" and "something else is
  also wrong", in one run.
- **Result: negative for "only a missing kick", and decisive in another way.** PUT
  went from `0x0133BB00` to the cursor `0x0134061C` (19 KB). The executor then
  reported `GET = PUT`, but the **GPU semaphore stayed at `0x14EF`**, though that
  19 KB holds releases up to `0x151B`, and flips stayed at 707. The executor
  advanced GET over the commands **without executing them**.

### 22. Why the walk skips: its position is more than half a ring behind PUT

- **What:** in the same frozen process, used gdb to read the walk's internal state
  (`'nv2a_pb_scan.c'::s_get`, the `s_rs_*` recovery counters).
- **Result: root cause of the freeze.**
  - `s_get = 0x01426334` with `PUT = 0x0134061C`, in a 2 MB ring. Modular distance
    from the walk to PUT is 1.1 MB, **more than half the ring**.
  - Recovery counters: one escape (at boot, address 0, benign), everything else 0.
  - `pb_mod_avail()` (the `DAH_PB_MODPUT` rule, ours, on by default) returns "nothing
    to do" whenever more than half a ring is outstanding, assuming the walk must
    then be ahead of the producer.
  - Then the unconditional `*get = put` (upstream) tells the title everything was
    consumed. Every later command is dropped silently: reports, semaphore releases,
    draws. The title polls a report forever.
- **Why it surfaced now:** the rule was tuned while the override let the title lap
  the GPU at will. With honest back-pressure the producer may legitimately be up to a
  whole ring ahead of a slow walk (CPU rasteriser). The rule misreads that
  legitimate state as "walk ahead".

### 23. Fix: drop the half-lap clause from the walk's own progress test

- **What:** `pb_at_put()` now uses `pb_mod_avail_ex(..., halflap=0)`. Flow targets
  (`pb_flow_allowed`) keep the half-lap rule, where "far ahead of PUT" really is
  stale. `DAH_PB_HALFLAP=1` restores the old behaviour for A/B. Submodule, branch
  `feat/d3d-swmethod-hook`, uncommitted.
- **Why:** the console's GPU walks GET to PUT, full stop. Full and empty are told
  apart by the producer never filling the ring, which D3D's MakeSpace guarantees.
- **Result: positive, n=1 at 300 s.** Run `hl`, fix condition (override off +
  method-5 hook + this), 300 s:
  - **No freeze.** Flips climb steadily through the farm mission (430 at 20 s, 782,
    1027, 1531, 2025, **2260 at 300 s**, ~0.9 fps, the CPU rasteriser's in-mission
    rate). Previously this condition froze at 677–779 flips within about 60 s.
  - `[PB]`: 0 bad targets, 520 flows followed, 1 walk outside the ring (the boot-time
    one), 0 pixel writes clipped by the allocation bound. No crash.
  - **Caveats:** one run, 300 s. The original crash showed up at about 1 in 7 runs at
    400 s. Needs repeats at longer windows before any claim about the crash.


### 24. Interactive play session, then the override goes off by default

- **What:** launched `tools/play.sh` with `EXTRA_ENV="DAH_BLOCK_ON_TIME=0"` (hook + half-lap
  fix) for the user to play. Then flipped the default in `src/recomp_manual.c`:
  `dah_block_on_time_enabled()` now returns true only for `DAH_BLOCK_ON_TIME=1`; the
  override's comment is marked SUPERSEDED with the reason.
- **Why:** user played it and reported "the graphics are all correct"; asked to make it the
  default.
- **Result: positive (user observation, one interactive session, no window stated).** Rebuilt
  clean. Plain `tools/play.sh` / `run_newgame.sh` now run the fixed configuration.
  Still owed: repeat headless runs at >=400 s for the crash rate (rule 11), and commit.

### 25. Profile of the farm (CPU rasteriser): where the frame time goes

- **What:** `perf record -e cycles:u -p <pid>` for 15 s on the user's interactive farm
  session (`/var/tmp/perfroot/usr/bin/perf`; symbols resolved against `/proc/<pid>/exe`
  because `build/dah_recomp` had been rebuilt after launch). Also `top -H` and three gdb
  stack samples.
- **Why:** user asked what can be done about 6-8 fps in the farm.
- **Result:** per-pixel work is ~78% of all CPU: `nv2a_rc_eval` 22.6%, `xf_rows` 16.4%,
  `sample_tex` 15.6%, `read_rgb` 5.7%, `unpack_cached` 5.5%, `rc_tent` 4.2%,
  `nv2a_rc_unpack` 3.8%. The executor thread runs at ~90% of a core; the 10 workers at
  ~56%, so they also wait on the executor's serial share (vertex shading `run_mac` +
  `vsh_run_decoded` = 19% of the executor). Main thread: 63% spinning in
  `GetVisibilityTestResult` (waiting, not a cost). **Negative note:** my first reading
  from gdb samples alone ("the executor is the bottleneck") overstated it; perf corrected it.

### 26. Step 1: `-march=native` on the rasteriser only

- **What:** `DAH_NATIVE_RASTER` option in the project `CMakeLists.txt`: `-march=native
  -ffp-contract=off` on `nv2a_pb_exec.c` and `nv2a_combiner.c` only.
- **Why:** cheap vectorisation of the per-pixel float code. Not global: on the recompiled
  game code `-march=native` enables FMA contraction and would change guest float results;
  `-ffp-contract=off` keeps the rasteriser bit-identical too.
- **Result:** pending benchmark.

### 27. Benchmark harness, and a wrong first version

- **What:** `tools/bench_farm.sh outdir [T0] [T1]`: fps = flips between T0 and T1.
- **Negative:** the first version used play.sh's 5 Enters, which stop at the hangar
  (needs A for "INVADE!" and A for the destination). The user spotted it in the window.
  Two baseline runs were discarded. Fixed by using run_farm.sh's `DAH_KEYS` path (Enter x3,
  then z = A every 5 s to 120 s), and the score line now prints `farm_refs` so a run that
  never reached the farm cannot pass as a farm number.

### 28. Step 2 prepared: combiner decoded once per triangle

- **What:** `nv2a_rc_compile()` + `nv2a_rc_run()` (scratch copy, not yet applied):
  ICW/OCW decoding and constant unpacking move out of the per-pixel path.
- **Result: positive (correctness only).** Fuzz test, original vs new, 3,000,000 random
  programs and inputs, at `-O2` and at `-O3 -march=native -ffp-contract=off`:
  **0 mismatches** (bitwise `memcmp`). Speed pending benchmark.

### 29. Benchmarks: steps 1 and 2 (farm, 150-270 s, n=1 each)

- baseline 6.47 fps (user saw ~6 in the window, so the harness measures the right thing);
  step 1 (`-march=native` on the rasteriser) 6.86; step 2 (combiner compiled per
  triangle) 7.08. **+9% total, n=1 each, inside plausible noise.** Much less than the
  ~32% of CPU the combiner decode occupied: the frame is not bound by total pixel work.
  Step 2b (`_pdep_u32` for the swizzle deposit, exhaustively checked identical over 2.2 M
  coordinates) was built next.

### 30. Crash: the 2b build died 4/4 at ~1136 flips, before the farm -- NOT caused by 2b

- **What:** every 2b run segfaulted ~60 s in, in DirectSound
  (`CDirectSound_CreateSoundBuffer` -> `sub_001EC700` etc.), always guest page `0x80D71000`.
- **Bisect:** 2b disabled -> **also crashed** at 1135 flips. 2b exonerated.
- **Cause (confirmed from the logs):** the throwaway write-watchpoint added on 12-03
  (`0ca2f3e`; `dah_watch_set` in `src/main.c`, re-armed from the `[DCLH]` list probe in
  `src/recomp/gen/recomp_0048.c`) armed **unconditionally** on every run. It
  write-protects the page of a freshly linked DirectSound list node and single-steps each
  store. Race: while the probe moves the watch (old page -> RW, then new page -> RO), a
  thread finishing its single-step re-protects `s_watch_page`, which still names the old
  page. The old page stays read-only, untracked; the next store faults, the handler does not
  claim it, the process dies. The no-2b run shows it exactly: watch last armed on page
  `0x80D58000`, fault on `0x80D717C8` (the page it had just left).
- **Fix:** the probe only arms the watch when `DAH_WATCH` is set.
- **Negative, mine:** a `perf` profile I analysed as "the farm" was taken at 190 s from a run
  that was actually in its menu/loading phase (every run crashed at ~60 s and the harness
  launched the next). Its conclusion -- main thread spinning, executor idle -- is
  **retracted**: it describes loading, not the farm.
- **Consequence for 12-03:** the watch went in after the 1-in-7 crash was measured, so it is
  not the original bug, but any crash in runs since `0ca2f3e` may be this instead.

### 31. Cleanup (docs/cleanup-plan.md), run in order with a bench after each step

- **Why:** the user asked whether the investigation had left time bombs. It had: the
  watchpoint (entry 30) was one; the inventory found more always-on code in game paths.
- **Done, each verified by `tools/bench_farm.sh` x2 (150-270 s), all farm reached, alive:**
  - checkpoint `ce82c7d` (submodule work as three upstream-shaped commits).
  - 1: generated code restored to the clean lift `f0725c2` (209 lines of probes): 7.30/7.33.
  - 2+3: main.c and recomp_manual.c diagnostics (2257 -> 673 lines), incl. a constructor
    that replaced SIGTERM/SIGINT on every run, input counters as live overrides, the fence
    write-back mirror. Link failed first: submodule `051f998` called a project symbol;
    reverted it. 7.34/7.36.
  - 4: `DAH_RAM_ACK` never fired (0 clears); without it 7.31/7.61. Removed everywhere.
  - 5: four dead submodule commits reverted. 7.43/7.46.
  - 6: **decided against** ablating MODPUT / containments -- they are the correct ring
    rule and real bounds (rule 10), not workarounds.
- **Negative, mine:** a wait loop exited on a stale score file from an earlier failed
  attempt, and I briefly read it as a result. Fixed by waiting on the process instead.
- fps drifted up slightly through the cleanup (7.10-7.30 -> 7.31-7.61). n=2 per step; not
  claimed as an improvement.

### 32. Cleanup finished

- 5b (pushbuffer probes stripped) + override deleted: 7.49 / 7.50 fps, alive.
- Step 7: 5/5 alive at 420 s. **Not conclusive**: at the old 1-in-7 rate, five clean runs
  happen ~46% of the time by chance; ~20 are needed for p<0.05.
- `tools/verify_lift.sh` could not run: the disasm outputs it re-lifts from
  (`third_party/xboxrecomp/tools/disasm/output/*.json`) are absent; copies exist only in
  `third_party/xboxrecomp.pre-strip-archive/`. Not regenerated (hard rule 4: re-running the
  disassembler wipes the 409 applied names). Its question is answered anyway: gen is
  byte-identical to `f0725c2`, the clean-lift commit. Also noted: the script only fails on
  *unmarked* edits, so it would have passed the always-on watch probe, which was marked.

### 33. Switching to the real-GPU path (`DAH_GPU_DRAW=1`)

- **Why:** user's call. The CPU rasteriser ended at ~7.45 fps (from 6.47) and its ceiling
  is plausibly the teens; the GPU path is the only route to full speed. Hypothesis worth
  testing first: some of its known defects (desaturated Earth, missing title-screen saucer,
  docs/rasterizer-paths.md) were the same pushbuffer corruption that the back-pressure fix
  removed, since stale commands reach both renderers.
- **First run:** farm bench with `DAH_GPU_DRAW=1`, render-target dumps every 300 flips
  (`DAH_GPU_DUMP`), desktop capture at 200 s.
- **Result (user watched, plus a desktop capture in the farm):** washed-out colour is
  still there, from the main menu on, so it was **not** the pushbuffer corruption. The
  farm loads and runs at **~14 fps** (CPU path ~7.5). Visible defects in the farm frame:
  terrain, trees, sky and HUD icons draw; the player character is almost entirely
  missing (a few black shapes); a black vertical bar stands in mid-screen; a patch of
  rainbow noise at top right (garbage texture or an uninitialised target); ground tinted
  grey-pink. The earlier benchmark run froze right after farm load; this run did not.
  Render-target dumps (`DAH_GPU_DUMP`) were all black, so they are not dumping the
  presented target -- don't use them as evidence until that is understood.

### 34. GPU path audit started (docs/gpu-audit.md)

- **Why:** user's direction -- compare our SDL3 renderer with the toolkit's SDL3 renderer
  (`references/sdl3-xboxrecomp`) and xemu (gold standard), instead of patching symptoms.
- **Found in the first pass** (details in the audit doc):
  1. combiner alpha-replicate read red, not alpha -- fixed, unmeasured;
  2. a 9th render surface drops all its draws (299,534 refusals in one farm session);
     toolkit evicts LRU after downloading;
  3. only 6 texture formats, others draw untextured;
  5. one UV set for all four texture stages.
- Game closed at the user's request.

### 35. Fix 1 test attempt: no evidence yet (setup errors, mine)

- First launch ran from `build/` (binary needs the project root) and the screenshot timer
  read the output folder's mtime, which each screenshot resets. Nothing captured.
- `tools/gpu_shots.sh` written to do it properly (fixed launch time, project root). Its
  first run lacked `WAYLAND_DISPLAY`/`XDG_RUNTIME_DIR` (play.sh sets them): the game had
  no window, ran ~1.7 fps offscreen and never reached the farm. Fixed in the script.
- Every desktop capture, including one with no game running, is solid black (10,927
  bytes): the monitor is asleep. The gpu1 benchmark's "freeze" at 2,161 flips may be the
  same thing -- a present blocked while the output is off -- not a game bug. Unverified.

### 36. GPU fixes 1-3 + unswizzle: first visible improvement

- Fix 2 (render targets): LRU, 32 slots. A first version also evicted by address alone;
  the title uses one address at 640x480 and 55x32 every frame, so that recreated the back
  buffer several times a frame (6.9 fps, contents lost). Reverted to (address, size) keys
  as in the toolkit. Farm: 0 refusals, 0 evictions.
- Fix 3 (formats): measured, not a farm problem -- 0 stage-0 refusals. 0x3A added.
- **Found while checking the upload: swizzled textures were never unswizzled.** Fixed
  with `xbox_unswizzle_rect` (audit finding 7).
- Screen awake again (user): farm capture shows the noise patch gone, health bar back,
  ground colour corrected. Character, a black bar and a black square still wrong.
  `docs/img/gpu-farm-before-after-2026-12-04.png`.
- **Negative, mine:** I let several runs go by with the monitor asleep instead of asking
  the user to wake it.

### 37. HUD restored: the back end was sizing targets from the clip rectangle

- User compared against xemu at the same spot: many textures missing.
- Stats run: 0 texture skips, 0 rejected batches; 99.5% of batches carry stage 1-3
  textures; and the render-target list showed the back buffers at 120x107, 574x25,
  135x54... -- HUD clips, each turned into its own never-presented texture.
- Fix: executor passes `clip_x/clip_y` (submodule); back end keys targets by address,
  sizes them to the whole buffer, scissors to the clip (as the toolkit's SDL3 renderer).
- Result (farm, 200 s): HUD bars, radar, beam reticle back, matching xemu; black square
  above the character gone. 6 targets instead of ~18. fps unchanged.

### 38. Per-stage texture coordinates, stage modes, perspective: correct, no visible change

- Executor passes per-stage (s,t,r,q); the combiner shader samples each stage by its
  `stage_program` mode; positions now carry w. All per xemu / the CPU path.
- **Negative:** the farm frame is essentially unchanged -- ground still flat violet,
  character still black. So those two are not caused by stage coordinates. Cause still
  unknown; next step is to stop guessing and isolate the batches that draw them.
- Seen: stage 1 uses mode 3 (cube map) and mode 15 (dependent AR), not implemented.

### 39. Title screen as test case; depth was cleared before every batch

- User: even PRESS START is wrong. Switched to it (static, 20 s in), CPU vs GPU capture
  pair via `GPU_DRAW=0 tools/gpu_shots.sh`.
- Experiment A (combiner off) showed geometry our combiner hid. Texture decode via the
  executor sampler: correct per toolkit, no visible change.
- **Found: depth cleared at the start of every render pass, i.e. every batch.** Fixed.
  Title: the purple band through the saucer is gone. Farm: character, tree, fence and
  grass drawn for the first time. Remaining: black ground patches, radar missing again,
  logo washed out with a light ghost.
- GPU-side clears (depth/stencil) implemented, opt-in: no visible gain alone.
- `DAH_GPU_SKIP_DEPTH=1` crashed SDL (NULL-texture depth description): fixed.
- User's direction: port xemu's psh.c directly (GPL-2) instead of hand-writing.
  `third_party/xemu-psh/` set up and compiling standalone; integration next.

### 40. xemu's generator ported, then moved to a branch; pipeline cache bug

- Ported xemu's pixel-shader generator directly (GPL-2.0) at the user's request to see if
  it worked. Title "looks great", farm "mostly recognisable". Kept on branch
  `xemu-psh-port` (`7790677`).
- Found while wiring it: combiner pipelines were cached on the program alone, ignoring
  blend/depth/cull/mask (audit finding 13).
- A/B with our own combiner plus that fix: same picture. The cache bug was most of the
  win. Master: xemu code reverted (forward commit), cache fix kept.
- History: master was later rewritten with the user's go-ahead (entry 43) so no
  master commit contains xemu source.

### 41. Clears: the HUD was behind the scene

- User: the radar is drawn, only behind things (visible when jetpacking into the sky).
- GPU clears on: top bars, sky, saucer, beam back; radar not. Counter: 5.7k of 10.8k
  clears were clip-rectangle clears, skipped. Implemented them as a scissored triangle
  writing the clear depth/stencil/colour: radar back. Clears now default on.
- Remaining vs xemu: darker/cooler overall, a black band right of the beam reticle,
  fps 5.2 (each clear is its own submit -- to batch).

### 42. Speed, keyboard, intro, window

- Speed (flat perf; `-g`/attach not permitted): game thread spins in
  `D3DDevice_GetVisibilityTestResult` waiting on the executor; executor ~60% in the
  vertex-shader interpreter. DXT now hashed on compressed bytes, decoded on change.
  Post-transform vertex cache (submodule `296e509`): ~90% of transforms skipped, fps
  unchanged within noise (on 6.8/7.2/7.2, off 6.1/8.0/5.6). Scripted runs ~7 fps vs
  ~18-20 fps in live play: suspect `RECOMP_VBLANK=immediate` (scripts only), untested.
- Keyboard: only A/Z/Enter/Backspace reached the guest; `sdl_vk()` now maps all
  letters, digits, F-keys and the keypad.
- Intro: embedded MPEG-1 720p (`#embed`, pl_mpeg), played in a forked child so no GPU
  driver mapping lands in the game's address space. `DAH_INTRO=0` skips it.
- Window: resizable with aspect-preserving letterbox scaling; the close button quits
  (previously only marked the window dead). User confirmed both.

### 43. xemu source taken out of master's history

- User asked for it. No remote, so local only. The old `f41899c` (depth fix plus an
  unlinked xemu copy) became `c94e01a` without `third_party/xemu-psh/`; `7790677` and
  `379eeac` (port in, port out) became one commit, `8698b15`, with just the cache-key
  fix; the later commits were replayed on top. The final tree is byte-identical, and a scan of every
  master commit finds no `third_party/xemu-psh` or `src/dah_xemu_psh.c`.
- Branch `xemu-psh-port` (`7790677`) still holds the port. Tag
  `backup/master-before-xemu-rewrite` points at the old master (`85b1f70`).

### 44. Headless screenshots; scripted-run speed; fog; jetpack smoke

- In-game screenshots: `DAH_SHOT_DIR` + `DAH_SHOT_AT` (PNG from the presented frame),
  F12 in the window, `DAH_SHOT_VA` for a guest surface. Headless works with no display
  (SDL `offscreen` driver keeps Vulkan; scripted keys get their own thread when
  `DAH_GPU_NOWIN=1`). `tools/gpu_shots.sh` and `bench_farm.sh` now run headless.
- Speed: `RECOMP_VBLANK=immediate` vs default, headless, two runs each: identical (13.4
  on the log's fps line). Not the cause. The windowed scripted runs were throttled by
  the compositor: `bench_farm.sh` (flips/s) 7.3 windowed vs ~25.5 headless. Careful:
  the log's `N fps` line is about half the flips/s, so my first comparison (7 vs 13.4)
  mixed units. With fog + feedback: 25.19 flips/s on `bench_farm.sh` (150-270 s),
  log line 14.2 vs 13.4 before -- no slowdown.
- Jetpack smoke (black squares): batch log + `DAH_GPU_HIDE_TEX` + CPU-path reference.
  The heat-haze quads sample `0x80DBE000`, a scene copy the title renders; render-target
  feedback was off, so they read guest memory (A=FF, RGB=0). Feedback on by default now
  (audit finding 15). Title gains its sun bloom too.
- Black wedge above the hills, and part of the darkness: the executor handed back-ends
  the raw fog coordinate as the fog register; the combiner mixed toward black instead of
  the fog colour. Executor now passes fog colour + factor (finding 14, submodule
  `0fa0d00`). GPU frame now matches the CPU path (RMSE 0.032).
- Still open: both our renderers look darker/less warm than the user's xemu farm
  capture -- shared by the CPU path, so not in the GPU back end.

### 45. Colour: stencil shadows and the gamma ramp

- User: "fix the color". Both renderers were lower-contrast and bluer than the user's
  xemu farm capture (median pixel ours 30/33/26, xemu 37/37/17).
- Fog ruled out (`DAH_GPU_FOG_DBG=1`: no change). Glow chain decoded (bright pass,
  2 blurs, add): working, weak only because the scene was dark.
- Cause 1: a full-screen 50% dark-blue overlay with `stencil NOTEQUAL 128`, and no
  stencil test anywhere (GPU pipelines; the CPU rasteriser has no stencil at all), so it
  covered everything. Implemented the stencil test (finding 16).
- Cause 2: the shadow marks are colour draws into the depth/stencil buffer itself
  (`surf == zeta == 0x80F68000`, blue only = the stencil byte). Redirected into the real
  stencil (finding 17). Also colour mask 0 was "all channels" (finding 18).
- Cause 3: the title's gamma ramp (ramp 1 in play: 64->49, 128->117, 192->189), applied
  by the DAC at scanout on the Xbox, applied nowhere here. Read from the D3D device and
  applied to the presented frame (finding 19).
- Result: median pixel 37/38/17 vs xemu 37/37/17; lit grass 53/48/14 vs 51/45/12.
- Open: dark leaf-like streaks across the top of the jetpack frame at 162 s (seen twice,
  GPU path); possibly the camera inside the tree canopy -- not verified.

### 46. Crackly game audio (2026-12-05)

- User: game audio crackles; the intro movie is fine. A WAV of exactly what the APU
  hands the device (`RECOMP_AUDIO_WAV`) crackled too, so the mix itself was damaged.
- Per-voice dumps (`RECOMP_APU_VOICE_DUMP=all`) were clean, and the mixbins were
  non-zero on every rendered frame, but `ep_frame_div` ran ahead of the rendered
  frames: lightweight (silent) frames. 11-89% of the 32-sample slices in the mix were
  digital zero (100 s / 150 s headless farm runs).
- Cause: DirectSound's SSL routine stops the sequencer (SECTL 0x07) and restarts it
  (0x0F) every 43 ms; ours takes 5-20 ms (histogram: none under 5 ms), and the APU
  frame thread held only 5 ms before playing silence.
- Fix: hold 50 ms (submodule `ffef4b8`, `RECOMP_APU_SEQ_HOLD_MS`), and an 85 ms device
  queue (`src/main.c`: `RECOMP_AUDIO_BUF_COUNT=8` default). 150 s headless: silent
  slices 0%; host starves 364 (4.8 s) before, 502 (6.9 s) with the hold alone, 5
  (68 ms) with both. User confirmed by ear: "sounds much better".
- Open: why the restart takes 5-20 ms (likely interrupt/DPC delivery latency).

### 47. The slow sequencer: DirectSound rebooting the EP (2026-12-05)

- User: "take a look at the slow sequencer". Timestamps: the SSL interrupt is delivered
  within ~1 us and runs ~100 us; the off->on gap is 10.02 ms every time, on the game's
  main thread (DirectSoundDoWork -> CMcpxAPU::ServiceDeferredCommandsLow ->
  sub_001F0D51), not in the ISR.
- sub_001F0D51 stops the sequencer, rewrites EP registers, calls
  KeStallExecutionProcessor(10000) (import slot 0x225B84), restarts. Its caller runs it
  whenever the word at EP P:6 (0xFE85A018, pointer at 0x20A7B0) is not 0xCCCCCC.
- EP program memory was all zero (6 non-zero words in the whole GP/EP window): the EP
  loads its program by DMA on hardware, here it is a stub, so the check failed every
  pass -- ~22 reboots/s, ~220 ms/s of main-thread busy-wait.
- Fix: toolkit `ad141c0`, the frame thread writes the marker (RECOMP_APU_EP_ALIVE=0
  off). 150 s headless: frames by 150 s 6843 -> 9046-9334 (menus/loading ~35% faster),
  host starves 5 -> 0; farm rate 150-270 s unchanged (27.42 off; 27.36 and 24.99 on).
  The 50 ms hold and 85 ms queue stay as margin.
