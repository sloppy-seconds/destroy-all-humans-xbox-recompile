# Cleanup plan: diagnostics and workarounds left from the pushbuffer hunt

Written 2026-12-04, after a throwaway write-watchpoint was found crashing every farm load
(`docs/session-log-2026-12-04.md` entry 30). Days of investigation left probes, hooks and
workarounds in the build. Some are inert, some run on every pass through the game's own
code, and at least one was corrupting a run. This is the list, the order, and how each
step is verified. Tick items off here as they land.

## Rules for this cleanup

- **Checkpoint first.** Commit the working state before deleting anything, so a step that
  breaks the game can be bisected against a known-good commit.
- **One category per step, verified before the next.** Verification =
  build with no new warnings + `tools/bench_farm.sh` **twice**, farm reached
  (`farm_refs>0`), `alive=yes` at 270 s, fps within noise of the checkpoint
  (checkpoint: 7.10 / 7.30 fps at 150-270 s).
- **Deleting a diagnostic is safe; removing a workaround changes behaviour.** Workarounds
  get an A/B run, not just a delete.
- History keeps everything. Docs that describe a removed probe stay as history; they are
  not rewritten, but `AGENTS.md` / `HANDOFF.md` must not tell anyone to use a switch that
  no longer exists.

## Inventory

### A. Hand edits in generated code -- always compiled in, in the game's own paths

`git diff f0725c2 -- src/recomp/gen` (f0725c2 = "clean lifted-code baseline"): 209 added
lines, 2 files, **all diagnostics**:

| probe | file | runs when | risk |
|---|---|---|---|
| `[DCLH]` list probe + write-watch arm | recomp_0048.c | every DirectSound list change | **crashed 4/4 farm loads**; gated 12-04 |
| RR window (`[RROVERLAP]`/`[RRRD]`) | recomp_0048.c | every AC'97 register read pass | atomics + host tid lookup in the audio path, always on |
| `DAH_POOL` | recomp_0048.c | env-gated | getenv check on a hot path |
| `DAH_PTR` | recomp_0048.c | env-gated | same |
| `DAH_VISIT` | recomp_0046.c | env-gated | in `GetVisibilityTestResult`, polled 390k times |

**Action:** `git checkout f0725c2 -- src/recomp/gen`. One step removes all five.

### B. Project diagnostics in `src/main.c`

- Write-watchpoint (`dah_watch_set`, `dah_watch_fault`, `DAH_WATCH`): the fault handler
  hook ("first refusal on the fault") and `sigaction(SIGTRAP)` are installed on every run.
- Host thread identity (`dah_host_tid`, `SYS_gettid` include): only used by the RR probe.
- `DAH_RAMIN` scan thread: opt-in, "Throwaway" per its own comment.

**Action:** delete all three.

### C. Dead code in `src/recomp_manual.c`

About 60 `dah_*` probe functions with **zero callers** anywhere (their hooks were
removed or regenerated away), including the behaviour-changing ones that are therefore
already inert: `DAH_FIXENTRY`, `DAH_ZEROTBL`, `DAH_SKIPALIAS`, `DAH_SKIPBAD`.
Plus diagnostic call counters installed as live overrides on the input path:
`dah_count_input_chain`, `dah_wrap_ff520/ff430/ff4f0/ffaf0`, `dah_count_xinputclose`,
`dah_count_xinputsetstate`.

**Keep (real fixes):** `dah_XGetDeviceChanges`, `dah_XInputOpen`, `dah_XInputGetState`,
the keyboard/input init, `dah_d3d_swmethod` + `dah_nv2a_sem_start`, `DAH_KEYS`.

**Action:** delete the dead functions and the counter overrides.

Found while doing it, also removed:
- `dah_diag_dump()` and everything only it kept alive (DQ / gate / cursor / table scans),
  called from main.c's fatal-signal and SIGTERM handlers.
- `dah_input_init`: a constructor that **replaced the process's SIGTERM/SIGINT handlers**
  with one that `_exit(0)`s, on every run, to print input counters.
- `dah_fence_emu_start` / `RECOMP_FENCE_EMU`: superseded write-back mirror that poked guest
  RAM (opt-in). Its address helpers moved up, since the semaphore thread uses them.
- `recomp_manual.c` 2257 -> ~700 lines; `main.c` -234 lines.

### D. `D3D_BlockOnTime` override

Off by default since 12-04 (`DAH_BLOCK_ON_TIME=1` re-enables it for comparison). It is the
workaround that removed the GPU back-pressure.

**Action:** keep until the crash-rate runs (step 7) are done, then delete.

### E. `DAH_RAM_ACK=0x80774810:3` -- workaround, set by every script

Forces a value in guest RAM. The fresh-eyes review found the address is an audio mailbox
(`sub_001F05CF`), not the GPU handshake the docs describe.

**Action:** A/B -- farm bench x2 without it. If the game is unaffected, remove it from
`tools/*.sh`, then delete the mechanism. If something breaks, document what it really
answers and keep it.

### F. `DAH_GPU_*` switches (~40, `src/dah_gpu_draw.c`, `src/dah_gpu_sdl3.c`)

Opt-in debugging switches for the deprioritised GPU draw path; inert unless
`DAH_GPU_DRAW=1`. **Action:** none now; revisit when the GPU path is picked back up.

### G. Submodule `third_party/xboxrecomp` (branch work since v0.18.0)

From `docs/fresh-eyes-review.md` section 5:
- dead: `e18451a` store tracer (~700 lines, `TEMP-DISABLED` in CMake), `cbf6967`
  ("DO NOT MERGE"), `fa81bec` + its revert `54baa56`, diagnostics `051f998`, `cf55c78`,
  `87bc028`, `47329ee`.
- off-by-default probes in the hot walk loop of `nv2a_pb_scan.c` (~1,100 lines):
  `DAH_PB_ARITY`, `PUTBOUND`, `LAG`, `MARKGUARD`, `LINEAR`, `NOFLOW`, `DUMP`, `HDRLOG`,
  `RAW`, `TRACE`. Keep `DAH_PB_STALL`.
- on by default, likely workarounds for the lap: `DAH_PB_MODPUT`, stack/ring containments
  (`DAH_NC_STACK`, `DAH_NC_RING`). Need A/B now that back-pressure is real.

**Action:** revert the dead commits on the branch; strip the off-by-default walk probes;
A/B the on-by-default workarounds. This is the largest step and goes last.

### H. Docs pointing at removed switches

After each step: `grep -rn "<SWITCH>" AGENTS.md docs/HANDOFF.md docs/rasterizer-paths.md tools/`
and fix live instructions (history docs stay as they are).

## Order and status

| # | step | verify | status |
|---|---|---|---|
| 0 | checkpoint commit (submodule branch + parent) | build | **done** -- parent `ce82c7d`; submodule `e62162d`, `dfe545d`, `71dda5d` |
| 1 | A: restore generated code to `f0725c2` | build + bench x2 | **done** -- 7.30 / 7.33 fps, alive |
| 2+3 | B + C together (main.c called into the recomp_manual.c code C removes, so neither builds alone) | build + bench x2 | **done** -- 7.34 / 7.36 fps, alive. Needed submodule revert `c9c2469` of `051f998` (its AC97 probe called the removed `dah_host_tid`) |
| 4 | E: `DAH_RAM_ACK` A/B, remove if inert | bench x2 without it | **done** -- never fired (0 clears); without it 7.31 / 7.61 fps, alive. Removed from scripts and code |
| 5 | G: submodule dead commits | build + bench x2 | **done** -- reverted `cbf6967`, `47329ee`, `87bc028`, `e18451a` (+ `051f998` in step 2+3); 7.43 / 7.46 fps, alive. `cf55c78` conflicts (layered under the walk probes): goes with step 5b. `60e23be`/`f63c7c3` kept: `RECOMP_WAIT_LOG` instrument |
| 5b | G: strip the off-by-default `DAH_PB_*` walk probes (+ `cf55c78`) and `DAH_*` probes in `nv2a_pb_exec.c` | build + bench x2 | **done** -- 7.49 / 7.50 fps, alive (built with the override deletion). scan 1713 -> ~1060 lines (ARITY, DUMP, LINEAR, NOFLOW, PUTBOUND, LAG, MARKGUARD, HDRLOG, RAW, TRACE); exec 5859 -> ~5390 (FUNCLOG = cf55c78, DMA_PROBE, TEXDUMP_AT, PIXWATCH -- per pixel --, VTXPROBE -- per triangle --, DRAWLOG). Kept: STALL, REPORTLOG, HALFLAP, MODPUT, containments and their ablation knobs |
| 6 | G: A/B `DAH_PB_MODPUT`, `DAH_NC_*` | -- | **not done, by decision**: on reading them, MODPUT is the standard ring rule (forward distance mod ring size, as xemu computes it), correct now that the half-lap fix is in; the containments are bounds against the ring's real allocation (hard rule 10). Ablating correct bounds proves nothing. Kept |
| 7 | crash-rate runs (n>=5, 400 s+), then D: delete override | 5 x 420 s | **done** -- 5/5 alive at 420 s, 7.43-7.80 fps. Not conclusive on its own: at the old 1-in-7 rate, 5 clean runs happen ~46% of the time by chance; ~20 clean runs would be needed for p<0.05. Override deleted (built with 5b) |
| 8 | H: docs sweep | grep | **done** -- HANDOFF.md current-state section; run docs no longer name removed switches. verify_lift.sh could not run (disasm outputs absent; see session log 32); gen == f0725c2 byte for byte |
