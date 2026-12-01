# Level-load stall — Turnipseed Farm

Status: **open**. Root cause not found. The failure is precisely characterised and
the surrounding machinery has been measured and ruled out, but the thing that
actually stops is not yet identified.

This document is the consolidated current state. The chronological record — every
probe, every intermediate claim and every retraction — is in
[[newgame-plan.md]], sections dated 2026-12-01 from
*The consumer is a linked-list dequeue* onward. This file supersedes it for
"what do we know"; that file is the audit trail for "why do we know it".

---

## 0. Project context

What this project is, since the stall only makes sense inside it.

**The game.** *Destroy All Humans!* (Xbox, 2005, THQ / Pandemic Studios). Files under
`game_files/`: `default.xbe` (2,568,192 bytes), `blocks/`, `movies/`. The farm level
lives in `sites/farm/` as `farm.dir`, `resident.pkg`, `stream.pkg`, `discard.pkg`.

**The approach.** Static recompilation, not emulation. The Xbox binary is analysed
offline and lifted to C, then compiled natively. The toolkit is
[`xboxrecomp`](https://github.com/sp00nznet/xboxrecomp), vendored as a git submodule
at `third_party/xboxrecomp` on branch **`posix-port-fixes`** — a Linux port of a
toolkit written for Windows. Our work on that branch includes:

| Commit | What |
|---|---|
| `a4fcd4d` | Decode the ALU/TEST group on POSIX trapped MMIO, not just MOV |
| `1c2820a` | Dump the guest stack window at each bridged `SetEvent` |
| `fbdb2c3` | Log handle-token creation; pair blocking waits |
| `e9e28d7` | Add `const Nv2aCombiner *rc` to `Nv2aBatch` |

**Analysis pipeline.** Ghidra 12.2 (Homebrew) with openjdk@25, driven through
PyGhidra 3.2.0 and capstone, inside `.venv` (CPython 3.12.16). System Python 3.15.2
is too new for capstone — do not use it. capstone reports 5.0.7 installed while
`DECOMP_LOG.md` records 5.0.9; the log may be stale. Scripts in `scripts/`
(`run_ghidra_xbe.sh`, `run_ghidra_export.sh`, `ghidra_scripts/`). Full procedure and
every divergence from upstream's Windows-oriented `GETTING_STARTED.md` is in
`DECOMP_LOG.md`.

**What the pipeline produced.** 12,176 lifted functions across 53 generated C files
in `src/recomp/gen/`. Generated files are disposable by design and untracked — that
is what makes throwaway probes cheap (§11). Lifted code is goto-based C mirroring
x86 control flow (`MEM32()`, `CMP_EQ()`, `PUSH32()`, `loc_` labels), which is why
reading it produces plausible-sounding and frequently wrong theories (§12).

**Build.** CMake 4.3.0, GCC 16.2.1, SDL3 from linuxbrew (`libSDL3.so.0.4.20`,
v3.4 series). `cmake --build build -j$(nproc)` from the project root.

**Our code, as distinct from the toolkit's** (`src/`, ~6,300 lines):

| File | Role |
|---|---|
| `main.c` (1,156) | Entry, crash handler, MMIO log coalescer |
| `dah_gpu_draw.c` (3,181) | SDL3 GPU backend: NV2A batches → Vulkan via SDL GPU, register-combiner→GLSL translator, texture decode, render targets |
| `dah_gpu_sdl3.c` (977) | Window, present, input, scripted key injector (`DAH_KEYS`) |
| `recomp_manual.c` (928) | Hand-written bridges and diagnostic probes |
| `dah_fb_stub.c` (91) | Framebuffer stub for the CPU path |

**Host.** `jarvis`, Bazzite 45 (Fedora Atomic), Wayland (`wayland-1`), NVIDIA RTX
4070 Ti SUPER, driver 580.196.07, Vulkan 1.4.312.

**Two render paths, both live.** The CPU rasteriser in the toolkit writes the
framebuffer into guest RAM; the SDL3 GPU path renders to GPU textures. The GPU path
is what made the window work; the CPU path must never be broken and is used as
measurement ground truth. Rendering is **not** the bottleneck here — both paths run
at ~14.9 fps, set by the recompiled game code's execution rate.

**Reference material** in `references/`: `xemu` + `xemu-src` (GPU format decode,
swizzle, combiners — reference only, different architecture), `sdl3-xboxrecomp` (a
second SDL3 GPU port, milestones 0–1 only, 2D), `blinx2-xboxrecomp`,
`burnout3-recomp`, `Destroy-All-Humans-2005-Static-Recompilation` (static analysis of
this exact title), `xbox`. xemu is also installed as a flatpak
(`flatpak run app.xemu.xemu`) and runs the same disc — it is the behavioural ground
truth for what the farm level should do, but it cannot host probes, so it cannot be
used as a comparison rig for this investigation.

**Other project docs:** `docs/newgame-plan.md` (chronological trail),
`docs/gpu-device-loss-plan.md` (the GPU work that preceded this),
`docs/gpu-diagnostics.md` (all 64 `DAH_GPU_*` switches and their traps),
`docs/posix-nv2a-port.md`, `DECOMP_LOG.md`.

---

## 1. The failure

After the title screen, save load, hanger and `INVADE!`, the game begins loading the
farm level and stops partway through.

- All four farm packages open successfully: `farm.dir`, `resident.pkg`,
  `stream.pkg`, `discard.pkg`. No missing files, no short reads, no I/O errors.
- `stream.pkg` reaches **16,712,197 of 18,364,424 bytes** (91 %) and never advances.
- Deterministic: the same byte offset in every run.
- Farm opens at ~55 s; the position is frozen for the following 185+ s.
- Screen is black after `INVADE!`. That black screen **is** the stall, not a
  cosmetic bug.
- The transition movies (`m4_dvin1.pmv`, `m4_dvin2.pmv`, `saucer.bik`, `plan9.bik`)
  exist in `game_files/movies/` and are never requested.

Reference behaviour (xemu, `~/Videos/Screencasts/Screencast_20261201_062921.webm`):
`DESTINATION EARTH!` card → night sky → Blue Moon drive-in → farm level with cows,
saucer landing, Crypto teleport. None of this is reached.

### Reproduction

```sh
./tools/run_farm.sh <outdir> <seconds>      # reaches farm at ~55 s
EXTRA_ENV="RECOMP_WAIT_LOG=1" ./tools/run_farm.sh /var/tmp/run 170
```

`tools/run_farm.sh` keys on `sites/farm` and on the farm's own `stream.pkg`
position — not on "any `stream.pkg`", which matters (see §7).

---

## 2. Current diagnosis

1. The consumer is exonerated by arithmetic: one queue, 12 pre-linked + 16 enqueued
   = 28 dequeued = 28 releases = 28 flag sets. Nothing is lost anywhere.
2. The `rep stosd` crash into AGP range is a **symptom** downstream of the stall,
   not a second bug.
3. The stream thread is parked in `NtWaitForSingleObjectEx` on `0x48000002`.

**One condition, not two.** "The stream thread stopped enqueueing" and "a release it
received did not satisfy its wait" are the same fact seen from two ends: a thread
parked in a wait *cannot* enqueue, so the first is not an independent mystery and was
framed as one. The only question is the second, and it narrows to two candidates:

- **release identity mismatch** — the consumer releases a slot or buffer that is not
  the one the stream thread's predicate checks, or
- **wake-before-sleep / status-code mismatch** — the release lands while the stream
  thread is not yet parked, and the status that gates the wait (the 3-or-4 value in
  §3) is never re-checked against it.

Both are single-bug explanations. Nothing measured so far distinguishes them, and
neither has been tested.

**Update (§13):** the combined run shows the consumer *is* still entered and still
dequeues after the stream thread parks, but stops releasing -- and `deq(74) != rel(34)`
in that run, so the clean balance below is run-specific and this exoneration is
**provisional**, not established.

---

## 3. The mechanism as understood

Two threads, one queue, two events.

**Stream thread** — tid 1005, guest thread T18.

```
XapiThreadStartup → sub_000DD5B0 → sub_000DA920 → sub_000B42F1
                  → sub_000B41DB → NtWaitForSingleObjectEx
```

Loop: read the next chunk of `stream.pkg` → signal the consumer → wait for a buffer
release. It is a **victim, not a cause**: it cannot advance without a released
buffer.

**Main thread** — tid 1003. Healthy throughout: game loop running, flip count
advancing (600 → 900 → 1200 → 1500 → 1800 during the "stall"), stack varies between
samples (`sub_000E02E0`, `sub_000D24D0`, `sub_001F4F98`) i.e. cycling normally.
Its level-load consumer is `sub_000DEDF0`.

**Events.**

| Guest token | Native handle | Role |
|---|---|---|
| `0x48000002` | `0x5A000020` | buffer released (stream thread waits on this) |
| — | `0x5A000024` | data ready (stream thread signals this) |

`0x48000002` is a real `NtCreateEvent` (notification, initially non-signalled)
created by the main thread at boot and never closed. All observed signals of
`0x5A000020` come from one guest call site, `0x000B414F` — the `SetEvent()` API
wrapper — whose real caller is `sub_000DEDF0`.

**The consumer's signal is conditional**: `if (flag != 0) Signal()`, where the flag
means "I actually moved something". A thread parked in `Wait()` may therefore simply
be idle with nothing queued, which is normal and was initially misread as a
deadlock.

### The queue

Single object at **`0x0025C00C`** — in the image's static data region, alongside
other static tables (e.g. `0x0025E45C`). Confirmed identical at both ends:

```
dequeue queue obj: 0x0025C00C
enqueue queue obj: 0x0025C00C      # unchanged for the whole run
```

Doubly-linked nodes with a depth counter at `+0x10`.

| Site | Address | Count |
|---|---|---|
| enqueue | `loc_000DF097` in `sub_000DF010` | 16 |
| dequeue (silent) | `loc_000DEF18` | 16 |
| dequeue (second site) | the block jumping to `loc_000DEECB` | 12 |
| release | `SetEvent` from `sub_000DEDF0` | 28 |
| flag setter 1 | `loc_000DEEC4` | 16 |
| flag setter 2 | `loc_000DEF5C` | 12 |

`12 pre-linked + 16 enqueued = 28 dequeued = 28 releases = 16 + 12 flags`.
The twelve pre-linked items are consistent with a statically initialised queue; no
missing producer is required.

**What the identity check does not prove.** It shows the enqueue site and the observed
dequeue site touch the same list object. It says nothing about **buffer ownership**.
Between the stream thread's chunk reader and `sub_000DEDF0` there may be a second
ring, a slot array, or an ownership table deciding which buffer is free to fill, and
a release could be recorded correctly there while naming the wrong slot. The queue
being one object is not the same as the handoff being one object; the single-queue
result does not close this.

### The gate that does not open

`loc_000DEEC4` (flag setter 1) is reached only when a status value is zero:

```asm
loc_000DEEB6:  if (eax == 5) goto loc_000DEE54
loc_000DEEBB:  if (eax == 0) goto loc_000DEEC4   ; sets the release flag
loc_000DEEBF:  if (eax != 4) goto loc_000DEEC9   ; skips past it
```

Through the whole stalling period that status reads **3 or 4, never 0**. So the
branch that would set the flag is not taken because this status is not zero.

When the status is 2 the routine instead makes a four-argument indirect call through
`MEM32(MEM32(ebp + 0x10C))`, and the return path is:

```asm
loc_000DEEA3:
    MEM32(ebp + 0x10C) = 0
    MEM32(ebp + 4) = 3          ; state := 3
    goto loc_000DEEC9            ; skips the flag setter
```

The status at the stall is 3 or 4 — the same numbers the post-call path leaves
behind. **This is a clue, not causation, and it must be held that way.** The obvious
version was tested and failed (§6): the `status == 2` path is demonstrably live at the
stall (`stat2=14`, with `flag2=12` and `deq2=12` moving with it), so state 3 is not a
parked state. What is frozen is only the `eax == 0` branch. Reading `state := 3` as
the cause would be exactly the failure mode §12 warns about — a plausible story from
goto-heavy lifted C, produced without a counter behind it.

---

## 4. Complete measurement set

Final counter line, one run:

```
[CNT] enq=16 silent=16 flag1=16 calls=281 releases=28 via_fall=16 via_wait=0
      flag2=12 stat2=14 deq2=12
```

Other durable measurements:

- Consumer is alive and correctly idle: `calls` keeps climbing while everything else
  is frozen; pending oscillates 1↔2 (a working depth-2 pipeline) and last reads empty.
- Every silent dequeue arrives via `loc_000DEF09`; the post-wait silent route
  (`via_wait`) is zero. `loc_000DEF09` is a **callback return site** — the indirect
  call through `MEM32(edx)` returns into it. The durable part is the **invariant**
  `via_fall == silent` with `via_wait == 0`, which held in every run. Absolute counts
  are run-specific: an earlier longer run read 45/45, the runs above read 16/16. Do
  not quote either as *the* number.
- Callback dispatch is healthy: two stable targets, `0x000D2DB0` and `0x000DCDE0`,
  alternating, neither garbage. `sub_000DCDE0` is a 6-way state dispatcher and the
  state machine cycles normally (idx 0–4).
- The blocking wait always returns **0 (success), never 4**, on handles
  `08000000/01/02`, across the whole stalling run.
- Thread census during the stall (26 threads): 1 running (spinner), 19
  `futex_do_wait`, 5 `hrtimer_nanosleep`, 1 `poll_schedule_timeout`.
- Kernel call summary during the stall (187 M calls): ordinal 128
  `KeQuerySystemTime` 150 M, ordinal 234 `NtWaitForSingleObjectEx` 57.5 M,
  ordinal 221 `NtReleaseMutant` 57.5 M.
- Worker threads 1006–1009 poll `0x5a000054` / `0x5a000064` at 76 ms / 200 ms and
  always get `WAIT_TIMEOUT`.
- Three load waits complete normally (22.8 s, 38.5 s, 13.8 s); the fourth never
  returns.

---

## 5. The crash (symptom, not a second bug)

After the POSIX MMIO decoder fix (§8) the failure moved from a pure freeze to a
freeze **plus** a fault within seconds.

Chain: `sub_0005A3C0 → sub_000DAEC0 → sub_000DE9F0 → sub_000F0CE0 → sub_000F09A0 →
sub_000D51D0`. Inside `sub_000D51D0`, a `rep stosd` executes with
`edi = 0xFF666742` (unaligned, AGP/MMIO range, no aperture mapped there).
Guest regs: `eax=0 ecx=3 edx=0xC esi=edi=0xFF666742`.

Observed destinations: `0xFF666742`, `0xF800F804`, `0xE73A0842` — all in
`0xE0000000+`, the AGP/MMIO half of the Xbox map.

Fully traced mechanism:

- Loop bound `MEM32(obj + 0xC) = 32` over a **15-slot** table → out-of-bounds write.
- The bound of 32 comes from the D3D runtime, not from the resource.
- Slot 17 lands on `obj + 8`, which is the table pointer itself. The store
  overwrites it; the reload yields the lock's buffer; slot 17 of *that* is palette
  data; the `rep stosd` then faults.
- `store_base = 0x8207C7C4`, `idx = 0x11`, and `0x8207C7C4 + 0x44 = 0x8207C808 = obj+8`.
  Predicted before the run, confirmed exactly.
- The "resource" at `0x8207C800` is **not a real resource**: its record offset is
  zero, so it is just the container base. Control group: nine other resources have
  bound 0/2/7, tables in a separate region, objects in pairs at stride 0x20.
- `0xFF666742` is live palette data (ARGB A=255, RGB=(102,103,66), olive/khaki
  family) found in the `0x8xxxxxxx` mirror region — not data from any farm package.

**Interpretation:** the consumer proceeds on an unfilled table. The crash is the
stall one stage later. Fixing the stall should remove the crash; that verification
has not been run.

---

## 6. Hypotheses offered and withdrawn

Nine. Each is listed with what killed it, because each looked reasonable at the time
and each was generated by reading lifted code rather than by counting.

| # | Hypothesis | Killed by |
|---|---|---|
| 1 | The consumer stopped releasing | Counters: consumer alive, `calls` climbing, queue drained to empty |
| 2 | The producer stopped enqueueing (early form) | Enqueue count was still advancing in a longer run |
| 3 | The silent dequeue path is broken | It is the *normal* drain; `releases > flagged` proved uninstrumented flag setters |
| 4 | The blocking wait returns 4 and takes a bad branch | Wait returns 0, never 4, across the whole run |
| 5 | The callback dispatch is corrupt | Two stable, alternating, sane targets |
| 6 | `sub_000DCDE0` is the completion handler | It is a 6-way state dispatcher; state machine cycles normally |
| 7 | Releases exceed flags → arithmetic impossibility | The flag has **two** setters; `28 = 16 + 12` exactly |
| 8 | Parked in state 3, so the `status == 2` branch is dead | State is 3 as predicted, but that branch fires 14 times anyway |
| 9 | Six producers; the missing twelve are in the `DExxx` family | All five candidate sites count zero across a full run |

Also closed as a **design** question rather than a bug, and unrelated to this stall:
the Earth-ocean gap in the GPU path (see [[gpu-device-loss-plan.md]]).

---

## 7. Instrument-induced errors (read before trusting any number)

These are errors of measurement, not of theory. They cost more time than the bugs.

- **Menu stream mistaken for level load.** "Deterministic stall at 11,594,044" was
  the *menu's* `stream.pkg` going idle. That number is not a level-load datum and
  was retracted. Detectors must key on `sites/farm`.
- **`[READ]` log is capped at 500 lines.** The "last reads" pulled from a log were
  the 500th reads, not the final ones. The fd position is the only trustworthy
  measure of where reading stopped.
- **A single backtrace is not a wedge.** The main thread's stack differs between
  samples; one sample says nothing.
- **`grep | head -N` truncation is not absence.** A truncated grep nearly caused a
  "fix" to code that was already correct.
- **A partial output is not a total.** Reading the first periodic log line as the
  final answer produced "zero feedback binds" where the real count was 176,848.
- **Probe placed before a `ZX8` load** measured the table offset instead of the
  handler index.
- **Global diagnostic latches latch.** A per-batch assignment to a global switch
  disabled it for every later batch in the run.
- **A count read at one instant is not a trend.** Both "the producer stopped" and
  "the producer did not stop" were read from single samples of a moving number, and
  both were wrong.
- **Two switches in one run interact.** Results that look like the thing under test
  are often the other switch. Change one at a time.
- **Control runs are mandatory.** Before a statistic becomes a diagnosis, measure the
  same thing on unrelated input. Costs one command; caught a degenerate-triangle
  count that was the inactive CPU rasteriser, not a game signal.

---

## 8. Fixed along the way (real bugs, not the stall)

| Fix | Commit | Effect |
|---|---|---|
| POSIX MMIO decoder ALU/TEST group | fork `a4fcd4d` | `mmio_decode_x86_64.h` was MOV-only while the Windows decoder had full ALU/TEST/CMP. An undecoded SIB `TEST` had silently disarmed the APU page. APU registers now populate (`SECTL=0xf`, `SSL=0x800`); audio wedge gone. **Did not move the stall.** New test suite added (the old one is Windows-only). |
| Log coalescing | `244eca3` | 431,624 → 5,337 lines (98.8 %). Fault site prints in full on first sight, then counts, running total every 1000. `RECOMP_MMIO_LOG=1` restores detail. Signal-handler safe. |
| Handle diagnostics | `fbdb2c3` | Logs handle-token creation (token, native handle, creating tid) and pairs blocking waits with start/end, tid, result, duration. |
| Stack-window diagnostic | `1c2820a` | Dumps 12 words of guest stack at each bridged `NtSetEvent` — the only way the real caller of a leaf `SetEvent` wrapper was found. |
| `tools/run_farm.sh` | `c3b82ac` | Correct reproduction of the stall. |

Also investigated and correctly left alone: the "MCIP registers" at
`0xFE8202F8/FC/304/368` are **not MCIP** — they are NV1BA0 voice-processor front-end
PIO commands, already implemented via `fe_method()`. Mapping them as RAM would
silently drop voice commands. Honest ceiling on fault reduction from remaining
unmodelled registers is ~11 % (an AC97 pair), not the ~26 % first claimed.

---

## 9. Ruled out, with the evidence

- **Audio / APU wedge.** Main thread cycles normally; `KeStallExecutionProcessor(0x2710)`
  is a normal 10 ms per-frame stall in `DirectSoundDoWork`; the toolkit already has
  full APU interrupt delivery (`update_irq`, `apu_call_isr`, `Xbox_IrqPost(XBOX_IRQ_APU)`,
  vector 5, IRQL gating). `g_state->vp.voice_locked` all zeros — the game dies before
  it plays anything.
- **Undelivered DPCs.** `KeInsertQueueDpc` (ordinal 119) never appears in the call
  summary; zero "DPC routine not in dispatch" messages.
- **MMIO fault storm.** Same rate (~925–1600/s) at the menu where the game works.
  Background noise.
- **Slow loading.** Nine-minute run: `stream.pkg` frozen, fourth wait pending ~7 min,
  zero progress.
- **Missing or short file reads.** All farm packages open; no short reads.
- **`RECOMP_TITLE_KEVENTS`.** Enabling it breaks boot at 1 frame.
- **`RECOMP_ASYNC_IO`.** Off by default is correct; enabling it crashed before
  reaching the farm.
- **Out of memory.** `xbox_HeapAlloc: out of memory` never fires.
- **`DAH_GPU_WRITEBACK`.** Defaults off; not the crash cause.
- **The `0x80000000` mirror not aliasing physical RAM.** Real observation, but the
  separation is **deliberate** and documented ("Deliberately NOT a view of the 64 MB
  RAM mapping"). The contiguous window maps fine in normal runs; the `ENOMEM` was
  gdb-only. Four separate root-cause claims were retracted on this path.
- **The lock chain `sub_0006B6F0 → sub_000D97F0 → sub_000DA4D0`.** Correct. Guard
  hit confirmed (`lock_vt_target=000D97F0`); both returns probed and never bad.
- **Indirect-call misses.** Guard miss falls through to `RECOMP_ICALL_SAFE_AT`, which
  resolves dynamically; unresolvable targets return `eax=0`, not a colour. No icall
  failures in the run.
- **Two different queues.** Identity check: same object `0x0025C00C` at both ends.
- **gdb as an instrument.** Cannot run this process at all — it dies within 128 lines
  of output. The MMIO storm makes every fault trap into the debugger even with
  `handle SIGSEGV nostop noprint pass`. No watchpoint available from that side.
  Fault reduction cannot fix this: traffic is writes (32 write sites vs 10 read
  sites), only ~18 % servable from memory, and gdb needs ~100×.
- **xemu as a comparison rig.** Not practical — xemu runs the original binary, so C
  probes cannot be placed in it.

---

## 10. Open question and next step

**Open:** does the release name the buffer the stream thread is waiting on, and is the
status that gates its wait re-checked after a release that arrives before it parks?
(§2: one condition, two candidate mechanisms.)

**Next step:** instrument release and wait as a matched pair rather than as counts.
For each release, log which buffer or slot it frees and on which thread. For each
entry to and exit from the wait on `0x48000002`, log the buffer the stream thread
expects. If the identities differ, it is a release-identity mismatch. If a release
lands between the stream thread's decision to wait and its entry into the wait, it is
wake-before-sleep. Either answer is actionable, and a counter alone cannot produce
either.

**Also open:** whether any buffer-ownership structure exists between the chunk reader
and `sub_000DEDF0` (§3). If one does, the balance in §4 is being read off the wrong
object and needs re-deriving.

**Then:** verify the crash disappears when the stall is fixed.

**Then:** remove the throwaway probes (see §11).

---

## 11. Instrumentation currently in the tree

Throwaway probes live in `src/recomp_manual.c` and in generated files
(`recomp_0009.c`, `recomp_0021.c`, `recomp_0023.c`, `recomp_0039.c`). Generated
files are untracked by design, so probes there are free to lose. `git status` shows
only `src/recomp_manual.c` modified.

Probe helpers: `dah_cnt(int)` (counter array, coalesced `[CNT]` dump, `atexit`),
`dah_wprobe(uint32_t value, uint32_t tag)` (coalesced value-change log),
`dah_lock_probe_obj`, `dah_lock_probe_result`, `dah_lock_probe_vt`, `dah_fill_probe`,
`dah_tail_probe`.

To clear: `git checkout src/recomp_manual.c`, regenerate, rebuild.

Useful environment switches: `RECOMP_WAIT_LOG=1`, `RECOMP_MISSING_FILES=1`,
`RECOMP_MMIO_LOG=1`, `RECOMP_MMIO_LOG_EVERY`, `RECOMP_INPUT_TRACE=1`,
`RECOMP_APU_TRACE=1`, `RECOMP_KERNEL_LOG_BUDGET`, `RECOMP_WATCHDOG_SECS`,
`RECOMP_FB_DUMP` (+ `RECOMP_FB_DUMP_FLIPS`), `DAH_KEYS`.

Helper script: `/var/tmp/catch_stall.sh` — attaches gdb the instant the `stream.pkg`
position stops moving (0.5 s poll, 6 stable samples), dumps all-thread backtraces,
and takes three repeated main-thread samples to distinguish "stuck" from "sampled
here". Note gdb itself is unusable on this process (§9).

**Disk hygiene:** `RECOMP_FB_DUMP` writes a BMP per flip with no cap (4–6 GB
directories). Long runs with MMIO storms write ~500 MB/min. Cap dumps with a stride
and pipe logs through `tail -c` / `head -c`. Scratch goes under `/var/tmp`, never
`/tmp`.

---

## 13. The combined run overturns two findings (2026-12-01)

First run with `RECOMP_WAIT_LOG=1` and the `[CNT]` probes in the **same process**,
so the wait sequence and the consumer counters share one timeline. Stall reproduced
at the same byte, 16,712,197.

Final state:

```
[CNT] enq=58/0/1/116/0 deq=74/0 rel=34 flg=20/14 calls=1484
```

Three things follow, and two of them contradict §4 and §6.

**1. `calls` keeps climbing after the stream thread parks.** The last three `[CNT]`
lines all appear *after* the final `START tid=1005 token=0x48000002`, with
`calls=1484` and `deq` advancing 73 -> 74 while `rel` stays 34. So the consumer
routine **is** still entered and **does** still dequeue after the stream thread is
parked forever. It simply does not release. This is the answer §10 asked for: the
code path is reached; the release is what does not follow.

**2. The "five dead enqueue sites" finding is wrong.** `sub_000DE637` fired **116
times** in this run. In the earlier runs it counted zero. Those sites are not dead;
they activate later in the load, and the runs that measured them as dead had not
progressed far enough to reach them. §6 row 9 is retracted.

**3. The exact balance was run-specific, not a law.** This run gives
`deq=74` against `rel=34` -- forty dequeues with no release. The earlier
`deq(28) = rel(28) = flg(28)` held only in runs where a single queue was active.
With more of the load progressing, additional queues come alive and the counters
conflate them -- the exact hazard §3 warned about, now demonstrated rather than
speculated.

What still holds: `rel(34) = flg(20+14)`, exactly. Releases still track the flag
setters one for one. The gap has moved to **dequeues versus releases**, which is
where the missing releases now have to be looked for -- and it means the consumer
exoneration in §2 and §4 is not established and must be treated as provisional.

**Instrumentation note.** The first combined run truncated `[CNT]` at its own 400-line
cap, line 3490 of 8044, so it could not answer the question at all; the trigger now
ignores `calls` and emits every 1000 calls so the tail always shows the frozen state
with `calls` moving. Reading that truncated tail as "counters frozen" would have been
the §7 error again.

---

## 14. Queue conflation proven: dequeue site 2 is a different queue (2026-12-01)

Per-`(queue, site)` counters, one run:

```
[DQ] q=0025CBCC site=0 (enqueue)   n=33+
[DQ] q=0025CBCC site=1 (dequeue 1) n=33+
[DQ] q=0025C5A0 site=2 (dequeue 2) n=1
```

**Dequeue site 2 operates on a different queue object than site 0/1.** The
`deq = silent + deq2` sum that produced `deq(74) != rel(34)` was adding two unrelated
queues. The gap was conflation, not forty lost releases.

On the queue that matters, enqueue and dequeue site 1 agree, and `rel(28) =
flg(16+12)` still balances exactly.

**Two caveats, both of them §7 again:**

- The `n=33` figures are **lower bounds**. The periodic print fires every 32 hits and
  this run segfaulted before the `atexit` FINAL dump ran, so the true totals are
  unknown. Do not read 33 = 33 as a proven balance.
- The stream queue here is `0x0025CBCC`; an earlier run reported `0x0025C00C` at the
  same sites. Either the title uses several queue objects in that static region or
  the earlier reading was of a different field. Unresolved.

**Net:** the consumer is provisionally back in good standing on its own queue, and the
release gap that §13 opened is an artifact. The open question returns to §2's second
candidate, now with a cleaner target: on queue `0x0025CBCC`, items are enqueued and
dequeued and releases are issued -- so which release was the stream thread's 41st
wait waiting for, and did it ever get one?

Fix before the next run: make the FINAL dump survive a segfault (dump on the fatal
handler, not only `atexit`), or print every hit for the stream queue only.



## 16. Exact totals at fault time (2026-12-01)

Fatal-handler dump added and working. One run, exact numbers, no stride sampling:

```
[DQ] FINAL q=0025CBCC site=0 (enqueue)   n=47
[DQ] FINAL q=0025CBCC site=1 (dequeue 1) n=47
[DQ] FINAL q=0025C5A0 site=2 (dequeue 2) n=12
[CNT] enq=47/0/1/0/0 deq=59/0 rel=28 flg=16/12 calls=1291

  tid=1005 waits on 0x48000002:  90 START / 89 END   (parked on the 90th)
  NtSetEvent(0x5A000020) total:  89
  NtSetEvent(0x5A000024) total: 221
```

Internal consistency is now exact: `deq(59) = site1(47) + site2(12)`, and
`enq(47) = site0(47)`.

**Three things this settles.**

1. **On the stream queue, the consumer drains everything.** 47 enqueued, 47 dequeued,
   exactly. No item is left sitting in `0x0025CBCC`.
2. **The event plumbing is perfect.** 89 releases, 89 wakes, one for one. Every
   `NtSetEvent(0x5A000020)` produced exactly one return from the stream thread's
   wait. The wake-before-sleep candidate is now dead on exact numbers, not inference.
3. **The release event has more than one setter.** `rel` -- counted at
   `sub_000DEDF0` -- is 28, but 89 releases were issued on `0x5A000020`. So 61
   releases come from elsewhere. Any statement of the form "the consumer releases N
   times" was describing one contributor to a shared event, not the event.

**And the sharpest form of the question yet.** The stream thread signals
`0x5A000024` (data ready) **221** times and receives **89** releases, then parks on
its 90th wait forever. Those are not the same order of magnitude, so "data ready" and
"buffer released" are not a per-item handshake -- the ratio alone rules that model
out. Whatever the stream thread's 90th wait was waiting for, it was not simply "one
more release than has been issued".

Next: count releases **per setter**, not per event. If 61 of 89 come from a path
other than `sub_000DEDF0`, the release the stream thread needs may belong to a
handshake that has its own condition -- and that condition, not the consumer's flag,
is what stopped firing.


## 18. The release event has seven setters, all on the main thread (2026-12-01)

No new instrumentation: the existing `RECOMP_WAIT_LOG` line already carries `esp=`, and
stack depth distinguishes call sites. Grouping the 89 releases on `0x5A000020`:

```
42  esp=0x00F7FC60   tid=1003
28  esp=0x00F7FCD8   tid=1003
 8  esp=0x00F7FBAC   tid=1003
 4  esp=0x00F7FC7C   tid=1003
 4  esp=0x00F7FBD0   tid=1003
 2  esp=0x00F7FBC0   tid=1003
 1  esp=0x00F7FC04   tid=1003
```

Sums to 89. **Seven distinct call frames, every one on tid 1003.** So:

- The stream thread's release event is signalled **exclusively by the main thread**,
  from at least seven different code paths -- not a dedicated ack from
  `sub_000DEDF0`. The largest group (42) is not even the one `rel` was counting (28).
- **Zero releases occur after the stream thread's 90th START.** Not "few" -- none,
  from any of the seven. The main thread keeps running for the rest of the log and
  stops signalling this event from every path that ever signalled it.

That last point reframes the stall again. It is not that one setter stopped; it is
that **all seven stopped together**, while the thread that hosts them continues to
run the game loop, render frames, and take MMIO faults. Seven independent call sites
in one thread do not stop by coincidence. The likely shape is a single upstream
condition -- a state field, a queue that is now empty of a particular kind of item, or
a phase flag -- that gates entry to the whole region these seven live in.

Next: name the seven sites. The stack-window dump (`1c2820a`) gives 12 words of guest
stack per bridged `SetEvent`; run it and map each `esp` group to a return address, so
"all seven stopped" can be tested against "one gate stopped".


## 19. The seven esp buckets are three call sites in one call tree (2026-12-01)

Mapping each esp bucket through the guest stack dump. **Every bucket contains
`000DA918`** -- the return inside `sub_000DA910`, the `Signal()` method. So all seven
frames are the same funnel at different depths, and the real callers are three:

| esp bucket | n | caller return address | where |
|---|---|---|---|
| `0x00F7FC60` | 42 | **`0x000DD58A`** | `sub_000DD5B0` family |
| `0x00F7FCD8` | 26 | **`0x000DEF77`** | inside `sub_000DEDF0` (the consumer) |
| `0x00F7FBAC` | 8 | **`0x000DD4D6`** | `sub_000DD4xx` |
| `0x00F7FC7C` | 4 | `0x000DD58A` | same as first |
| `0x00F7FBD0` | 4 | `0x000DD4D6` | same as third |
| `0x00F7FBC0` | 2 | `0x000DD4D6` | same as third |
| `0x00F7FC04` | 1 | `0x000DD58A` | same as first |

**They cluster; they are not spread across subsystems.** Three return addresses, all
inside `0x000DD4xx`--`0x000DEF7x`, all funnelling through one `Signal()` method. The
`0x000DEF77` group (26) matches the `rel=28` counter, which anchors the mapping.

The other two groups -- 47 of the 89 releases, the majority -- come from
`0x000DD58A` and `0x000DD4D6`, which sit in the **same routine family as the stream
thread's own loop** (`sub_000DD5B0`) and the enqueue caller (`sub_000DD540`). Producer
and the majority of releasers are neighbours in one module.

So "all seven stopped" is really **"three call sites stopped, and they share a
module"** -- which is much closer to one gate than seven bugs. The gate hunt narrows
to what gates entry to `sub_000DD4xx`/`sub_000DD5B0` and to the `Signal()` call inside
`sub_000DEDF0`.

Note the shape worth testing first: `sub_000DD5B0` is the stream thread's loop, yet
these releases are issued by **tid 1003**, not tid 1005. Either the routine runs on
both threads, or the thread attribution and the routine family need rechecking --
which is the kind of thing that has been assumed wrongly before.


## 20. The gate is above the three sites, not inside them (2026-12-01)

Per-caller entry vs `Signal()` counts, with a snapshot taken at each park entry so
the **final** park can be isolated from the 111 ordinary ones.

```
[GATE] park_events=112 parked=1 during_last_park=2
[GATE] DD540/DD58A    pre=1/2    post=57/56
[GATE] DEDF0/DEF77    pre=0/8    post=1465/1457
[GATE] DD4A0/DD4D6    pre=0/5    post=18/13
```

(`entry/signal` per caller; `post` = while the stream thread is parked.)

**The discriminator the design was built for, and it comes back clean:** during the
final, permanent park the three sites together were touched **twice** -- against
thousands of entries during the ordinary parked periods (`DEDF0` alone: 1465 entries,
1457 `Signal()` calls). So:

- The callers are **not** being entered and failing an internal guard. They are
  essentially never entered at all.
- The gate therefore sits **above** `sub_000DD540`, `sub_000DEDF0` and `sub_000DD4A0`,
  in whatever dispatches work to them on tid 1003.
- Two touches, not zero: something still reaches them twice. Worth naming, but it does
  not change the shape.

This is the first result in the investigation that matches the "one upstream gate"
prediction rather than merely failing an alternative. It also retires the framing that
the consumer "stops releasing": it is not reached often enough to release.

**Next:** find what calls into this `0x000DD4xx`--`0x000DEF7x` region from tid 1003's
game loop, and what condition it checks. That is one site, not seven, and not three.

**Instrumentation note.** Two gaps had to be closed before this was readable: the dump
only ran on `SIGSEGV`, so a clean timeout-kill produced no totals (now also on the
terminate handler); and `post` initially meant "after the first park", which made the
first run's numbers meaningless. The per-park snapshot is what isolates the final one.


## 21. The gate is a magic-value dispatch, and the consumer is one arm of it (2026-12-01)

Two more gate counters, one level up the chain. `sub_000DEDF0` has exactly one caller,
inside `sub_000DAEC0`, which is called from `sub_0005A3C0` -- the same function at the
head of the crash chain.

```
[GATE] park_events=110 parked=1 during_last_park=5
[GATE] DD540/DD58A    pre=1/1  post=57/57
[GATE] DEDF0/DEF77    pre=0/6  post=1450/1444
[GATE] DD4A0/DD4D6    pre=0/4  post=18/14
[GATE] DAEC0          pre=32/0 post=4331/0
[GATE] 5A3C0          pre=61/0 post=4302/0
```

`sub_0005A3C0` and `sub_000DAEC0` are entered **thousands** of times during parked
periods -- they are hot, in the frame loop, and they do not stop. But `sub_000DEDF0`
is entered only ~1450 times. So the gate is **between `DAEC0` and `DEDF0`**, and there
is exactly one call site. Reading it:

```asm
loc_000DAEE3:  if (eax != 0x1AE7CEFD) goto loc_000DB040
loc_000DAEEE:  eax = MEM32(esp + 0xC)
               if (eax == 0x56EF664A) goto loc_000DAFD9
loc_000DAEFD:  if (eax != 0x9F05E66F) goto loc_000DB0CD
loc_000DAF08:  ecx = MEM32(esi + 0x1A14)
               call sub_000DEDF0          ; <-- the only call to the consumer
```

**`sub_000DAEC0` is a switch on magic constants, and the consumer is the arm taken
only when the value is `0x9F05E66F`.** That is the gate: a command or state code, not
a queue depth, not a buffer count, not a lock. If that value stops being
`0x9F05E66F`, the consumer is never called, no release is issued, and the stream
thread parks forever -- which is exactly the pattern measured in §20.

It also explains why the consumer looked "alive but not releasing": it *is* still
called, just far less often than its parent, and only on one dispatch arm.

**Next, and it is one probe:** log the dispatch value at the top of `sub_000DAEC0`
(the `eax` and the `MEM32(esp+0xC)` that feed this switch) and see what it holds
during the stall instead of `0x9F05E66F`. That names the state the load is stuck in.

**Build note:** the first run of this probe silently reused the previous binary -- a
redeclaration error meant the build failed while the run proceeded, and the `[GATE]`
lines looked plausible with only three rows. Always confirm the build produced a new
binary before believing a measurement.


## 22. The dispatch has two live values, and the whole chain stops being entered (2026-12-01)

Probing the actual comparison point (`loc_000DAEFD`), not the function entry -- the
first probe logged `eax` at entry and got `0x0022B510`, a data pointer, because the
switch loads `eax` later. Fourth time an instrument measured something adjacent to
what was asked.

At the real dispatch point the value is only ever one of two:

```
[DQ] FINAL q=9F05E66F site=5 n=1458   -> takes the consumer arm
[DQ] FINAL q=BDF7C019 site=5 n=1457   -> falls through, skips the consumer
```

Almost exactly 1:1. So the gate is **not** "the value stops being `0x9F05E66F`" -- both
values keep appearing right up to the end, alternating. The dispatch itself is healthy.

Combined with §20 (`during_last_park=5`), the shape is: during the final park the whole
chain `5A3C0 -> DAEC0 -> DEDF0` simply **stops being entered**, while tid 1003 keeps
running the game loop, rendering and faulting. The gate is above `sub_0005A3C0`.

**And `sub_0005A3C0` has no direct callers.** No `RECOMP_ABI_CALL(0x0005A3C0u)` exists
anywhere in the lifted code -- it is reached only indirectly, through a function-pointer
table or dispatch registration. That fits a phase/state callback: something decides
*whether to invoke this handler at all*, and that decision is what stops.

Next: find where `0x0005A3C0` is stored as a callback (grep the lifted image and the
static data for the literal `0x0005A3C0`), identify the table it lives in, and count
how often that table entry is dispatched -- before and during the final park.


## 23. One callback pointer, one place (2026-12-01)

`sub_0005A3C0` appears in the lifted code only as a dispatch-table entry -- the generic
address-to-function map used for indirect calls. So the reference that invokes it lives
in **data**, not code. Searching the XBE image for the 4-byte literal `0x0005A3C0`:

```
file size 2,568,192   hits: 1   at file offset 0x227B28
```

**One hit in the whole image.** There is exactly one pointer to this handler, sitting
in the static data region -- the same neighbourhood as the queue objects
(`0x0025C00C`, `0x0025CBCC`) and the value seen at the `sub_000DAEC0` entry probe
(`0x0022B510`). The file offset maps to a guest VA near `0x00227B28`; the exact VA needs
confirming against the XBE section table rather than assuming offset == VA.

That is as narrow as this gets: a single data word is the callback registration, and
the stall means whatever walks that table stops walking it.

Next: instrument the indirect-call path so that any icall resolving to `0x0005A3C0`
logs its call site, and count those before versus during the final park. If the count
goes to zero while tid 1003 keeps running, the caller of that table walk is the gate,
and the icall log names it directly.


## 24. Regression: the farm run stopped reaching the farm (2026-12-01)

The icall hook added for §23's next step did not produce usable data and left the
reproduction broken.

What happened:

1. A weak-symbol hook was added to `RECOMP_ICALL_SAFE_AT` (in both
   `templates/runtime/recomp_types.h` and the generated copy) to log the call site of
   any indirect call resolving to `0x0005A3C0`.
2. The run that produced the site histogram **never reached the farm** -- the runner
   reported `farm=0 stream=- presented 1 frames`, and the log contains no
   `sites/farm` open. So the reported sites (`0x000DAA3F` x1218, three others x3) are
   **boot/menu data, not stall data**. They are recorded here only so they are not
   mistaken for a finding later.
3. The hook was reverted from both headers (verified: zero occurrences, fork diff
   clean, binary rebuilt). **The farm run still does not reach the farm** -- same
   `presented 1 frames`, `park_events=59`.
4. The binary itself boots fine: a plain 40 s run with no keys and no `RECOMP_WAIT_LOG`
   starts, runs, and dumps icall feedback normally. Disk has 425 G free.

So the regression is real, survives the revert, and is **not yet explained**. It is
bounded: the binary boots, so this is not a general breakage; it is specific to the
farm run path or to the current probe set.

**Do not build on §23's icall numbers.** Before any further probe work, restore the
farm reproduction and confirm a known-good run reproduces `stream=16712197` again.
If it does not, bisect the probe set (the gate probes in `recomp_0007.c` /
`recomp_0021.c` and the terminate-handler dump are the candidates added since the last
known-good run).

This is the state at the session boundary: the stall is localised to a single callback
pointer and a chain above `sub_0005A3C0`, and the reproduction harness is currently
regressed.


## 25. The regression was environmental: vblank pacing stopped (2026-12-01)

§24 recorded the reproduction as broken and unexplained. It is now explained, and it
was **not** the probes.

Control runs, no probes, no extra env:

| vblank mode | result |
|---|---|
| `paced` (the baseline) | flips **frozen** at 371--563, `0.00 fps`, never reaches the farm |
| `immediate` | flips advance normally (1089+), frames present |

So the main loop was stalling in vblank pacing, not in the game logic. The likely
mechanism is Wayland: an unmapped or occluded window stops sending frame callbacks, and
a paced swap waits on them indefinitely. Nothing in the tree changed to cause it -- the
display state did. GPU utilisation was 0 % with no stray processes, which fits: the
process was waiting, not working.

**Corrections to §24:** the icall hook was innocent; reverting it changed nothing because
the cause was never in the tree. The `0x000DAA3F` icall numbers remain void, but for the
mundane reason that those runs never reached the farm because the loop was stalled on
vblank.

**Practical note for future runs:** `EXTRA_ENV="RECOMP_VBLANK=immediate"` overrides the
baseline (it is appended after `RECOMP_VBLANK=paced`, so the later assignment wins).
If a run suddenly shows `0.00 fps` with a frozen flip count, **check the display state
before suspecting the code** -- that cost a full detour here.

Still open: with `immediate` the run presents frames but did not reach the farm within
90 s, so the key-press schedule may need retiming for the different pacing. That is the
next thing to settle before further stall probing resumes.


## 26. `0x0022B510` is the base of a function-pointer table (2026-12-01)

The runtime scan found the callback pointer's true guest VA: **`0x0022B548`** -- not the
`0x00227B28` guessed from the file offset. The XBE header is XOR-encrypted, so
file offset does not map linearly to VA; the guess was wrong by ~16 KB and only a
runtime scan could settle it.

Dumping the neighbourhood turned up something larger than expected. `0x0022B548` is not
an isolated pointer -- it sits **inside a table of code addresses**:

```
0022B508 = 2E6F6675   "uo."
0022B50C = 00676F6C   "log"      <- ASCII strings end here
0022B510 = 0006B7E0   <-- base of the pointer table
0022B514 = 0006B800
0022B518 = 0006B820
0022B51C = 000DB180
   ...  (all entries are code addresses in 0x0005Axxx-0x000EBxxx)
0022B544 = 0005A370
0022B548 = 0005A3C0   <-- the callback above the stall
0022B54C = 000DB0E0
   ...
0022B580 = 0005A540
```

**Why this matters:** `0x0022B510` is the value the `sub_000DAEC0` entry probe had been
reporting 2912 times -- which I had dismissed as "a data pointer, wrong register." It is
this table's base, and the dequeue probe independently logged it as `q=0022B510` 2241
times. So the dispatch that gates the consumer is being handed **this table**, and the
`5A3C0` callback is one slot in it.

That reframes the gate: it is not "some upstream caller stops calling" in the abstract --
it is a dispatcher walking a known table and stopping before, or skipping, one entry.

## 27. Crash signature at the hanger (2026-12-01)

With `RECOMP_VBLANK=immediate` the run now dies earlier than the farm stall -- at ~55 s,
in the hanger:

```
fault Xbox VA = 0xD285118B   (wild; esi = 0xD285118B as well)
in sub_00081A30+0x66
guest stack: 0x00063A8F, 0x00065E1B
```

Same class as the earlier non-deterministic corruptions: a wild pointer, different
address each run. Not yet connected to the table finding.


## 28. Method note

Nine explanations were offered and withdrawn. Every one of them came from reading
lifted game code and reasoning about what it meant. Every durable fact in this
document came from counting. That asymmetry is the most useful thing here: when the
next hypothesis is formed, the test should be a counter, not another read of the
listing.
