# Fresh-eyes review: the pushbuffer corruption and freeze (2026-12-04)

Status: **review, not a measurement.** Everything here comes from reading the lifted
code, the toolkit source, its docs and git history. Nothing in it has been run yet;
the experiments section says what to run and what each outcome would mean.

It answers three questions: did our code cause the bug, is the investigation on the
right track, and which submodule changes are dead weight.

## Verdict

The pushbuffer desync most likely starts in **our own code**: the `D3D_BlockOnTime`
override, `dah_D3D_BlockOnTime` in `src/recomp_manual.c`, which is on by default
(`DAH_BLOCK_ON_TIME=0` disables it) and was never measured off after it went in.
The walk investigation in `apu-list-corruption.md` has been studying the downstream
effects of that override.

## 1. What the override removes

`dah_D3D_BlockOnTime` returns `D3D_OK` immediately. The title's own code relies on
that function for back-pressure in three places, all read from `src/recomp/gen/recomp_0046.c`:

| caller | what the wait protects | consequence of returning at once |
|---|---|---|
| `D3D_MakeRequestedSpace_8` (`0x1DF6D0`) | ring wrap: waits for the fence covering the stretch it will reuse, then stores the new write limit to `dev+4` at `loc_001DF7C4` **without re-checking** | the title overwrites commands the executor has not read yet |
| `D3D_BlockOnResource` (`0x1DF890`) | vertex buffers, textures, pre-built pushbuffers still referenced by queued draws | the title rewrites them under queued draws |
| `D3D_KickOffAndWaitForIdle` (`0x1DF870`) | full idle | returns before the GPU is idle |

The real body (`0x1DF560`) returns early only when the semaphore at `*(dev+0x30)` has
passed the requested fence. Otherwise it kicks off, and if the GPU is more than 8 KB
behind it patches a `NO_OPERATION` with parameter 5 into the pushbuffer at the fence
(`loc_001DF61A`..`loc_001DF624`, the `0x40110`/`0x40100` stores) and sleeps on a KEVENT.

The toolkit already documents this failure, symptom for symptom:
`third_party/xboxrecomp/docs/technical/d3d8ltcg-device-context.md`, section *"When
Something Does Read the Pushbuffer"*. An "always caught up" fence wait with the
executor running makes D3D write over unread ring space and reused vertex memory. The
executor then decodes data as state (blend factors that are really vertex indices) and
logs `[PB] bad target` "usually just after the ring wrapped". Making the wait honest took
that title's desyncs "from hundreds a minute to none".

### History

| date | commit | effect |
|---|---|---|
| 11-29 | `de42189` | honest semaphore publisher (`dah_nv2a_sem_start`): the executor writes the title's own `0x1D70` releases where `BlockOnTime` polls |
| 11-30 | `836fa4b` | override added on top, to break a menu spin observed with `PUT == GET` |

The menu spin happened because the KEVENT that `BlockOnTime` sleeps on lives in guest
memory. Here it was passed to Win32 as a handle, so the wait failed at once with
`STATUS_UNSUCCESSFUL` and the title retried forever. `RECOMP_TITLE_KEVENTS` shadows such
events, but broke boot (`level-load-stall.md:406`), because nothing raises the graphics
interrupt that sets them.

`836fa4b` is the commit that first reached a new game. So **every crash and freeze
measurement since 11-30 was taken with the override on**, and no baseline without it
exists.

### The fix already exists in a reference tree

`references/blinx2-xboxrecomp` (tag `blinx2-v0.16.0`, the same XDK 5849 D3D) has both
missing pieces:

- `src/kernel/nv2a_gr_notify.h`: PGRAPH's notify interrupt for D3D software methods.
  It latches `TRAPPED_ADDR`/`TRAPPED_DATA`, raises `PGRAPH_INTR` ERROR, and lets
  `ServiceGrInterrupt` run method 5, which sets the event `BlockOnTime` sleeps on. It
  has unit tests (`tests/gr_notify`).
- `src/kernel/kernel_bridge.c`: a host-event shadow for guest KEVENTs. Its comment
  describes our menu freeze almost word for word.

Port those, then delete the override.

## 2. Other suspects of ours

**`294b343` (top-down contiguous allocator) made an upstream guess unconditional.**
`dma_resolve()` (`nv2a_pb_exec.c:142`, upstream code) maps any offset below
`xbox_ContiguousAllocatedBytes()` into the contiguous window, on the assumption that the
allocator is a bump allocator. Top-down, the first grant lands near 64 MB, the high-water
mark sits near `0x03FE0000` almost from boot, and the test passes for every offset. A
garbage `SET_SURFACE_COLOR_OFFSET` from a desynced walk then rasterises into real guest
RAM, which is the "rasteriser paints over the APU list" link. This turns desync into
damage; it does not cause desync. The fix is to bound by `xbox_ContiguousBlockFor()`,
as `gpu-progress-plan.md` §1.1 describes.

**`DAH_RAM_ACK=0x80774810:3` is misidentified.** `recomp_manual.c` and `HANDOFF.md` call
it a D3D state-marker handshake. The spinning function, `sub_001F05CF`, is categorised
`game_audio` by the toolkit, sits among the DirectSound HRTF routines
(`CHRTFSource_SetFullHRTF5Channel` is two functions earlier), and is called from APU code
(`sub_001F083C`). Its shape is an **audio DSP command mailbox**: `rep movs` a block to
`[obj+0x20]`, store `3` to `obj+0x810`, spin until it reads 0. Every repro script sets it,
so every run tells the title the DSP finished work that nothing did. That is a candidate
for the APU-list corruption itself. The toolkit already has a mechanism for this
(`dsp_ack_tick` in `xbox_memory_layout.c`).

**Upstream, not ours, and latent:** the unconditional `*get = put`
(`xbox_memory_layout.c:1922`, `6ebeeab`). It publishes "consumed" even when the walk
bailed out early. That mostly happens after a lap, so it is downstream of the override.

**Not suspects:** the header mask (`2ef6185`) matches xemu `pfifo.c`. The ring bound
(`9f00d8d`) comes from the allocation table (rule 10). Both stand.

## 3. Is the investigation on the right track? No.

Eleven of the last twelve submodule commits grade the walk's own decoding: arity, stall,
lag, PUT bound, oracle, containments. That cannot locate a bug that lies in what the
title was told about GPU progress. The toolkit doc answered the progress question before
any of those probes were written. AGENTS.md's "search the toolkit docs for the symptom"
step would have found it; `bad target` is the literal string in that doc.

The uncommitted `gpu-progress-plan.md` found the override ("Lie 3") but ranked it as one
of three equal ablations. It missed the blinx2 fix and the `DAH_RAM_ACK`
misidentification.

The visibility-test freeze (`visibility-spin-brief.md`) probably folds into this: a
`GET_REPORT` overwritten by a lap leaves a poll that never completes.

## 4. Experiments, in order

| # | change | prediction | if wrong |
|---|---|---|---|
| 1 | `DAH_BLOCK_ON_TIME=0`, nothing else | the menu spin from 11-30 returns (`BlockOnTime` retrying on a failed KEVENT wait) | if the game runs, the semaphore path already suffices: delete the override and re-measure everything |
| 2 | port blinx2 `gr_notify` + event shadow, override off | menu passes; `bad targets` and ring escapes fall sharply; the freeze rate falls | if the desync counters do not move, the override was not the source and the thesis is dead |
| 3 | `DAH_RAM_ACK` off (or toolkit DSP ack instead) | APU-list corruption changes rate | if no change, audio mailbox is not involved |
| 4 | re-ablate `MODPUT` and the containments | no longer load-bearing | keep them |

State the window with every result (rule 11).

## 4a. Results so far

> **Measurement error, caught in the same session.** Runs `bot0`..`bot3` set
> `RECOMP_WATCHDOG_SECS=20`. The watchdog is a timer, not a hang detector: it dumps
> 20 s after start and then `_exit(3)`s (`xbox_memory_layout.c`, `xbox_watchdog_thread`).
> Every one of those runs was cut off at about 20 s. Their flip counts are 20 s
> counts, and their dumps are 20 s snapshots, not hangs. In particular, `bot2`/`bot3`
> (the fix) showing the title in its visibility poll at 20 s is **not** evidence of a
> freeze. The dumps' *content* (which wait the title is in) stands. The re-run at full
> length, without the watchdog, is `/var/tmp/abc_*`.

**Experiment 1, `DAH_BLOCK_ON_TIME=0`, nothing else: consistent with the prediction
(20 s snapshot; full-length run pending).**
`tools/run_newgame.sh /var/tmp/bot0 180`. Flips at the 20 s cut-off: **372**. The watchdog shows
`eax=C0000001` (`STATUS_UNSUCCESSFUL`), an ICALL ring of nothing but `FE000128` (the
kernel wait thunk), and `NV2A USER PUT=GET`. That is the 11-30 menu spin exactly.

The lift settles what it is waiting for. `loc_001DF6A8`..`loc_001DF6B4` is
`KeWaitForSingleObject(dev+0x1DCC, 6, 1, 0, NULL)` retried while it fails.
`dev+0x1DCC = 0x1EA73C`, the `esi` in the dump. After it wakes, the function still spins
at `loc_001DF697` until the semaphore passes the fence. So the only thing missing is
the setter of that event: D3D's software method 5, raised when the GPU reaches the
`NO_OPERATION(5)` that `BlockOnTime` patched in at the fence.

**Fix implemented (uncommitted):**

- **Submodule**, branch `feat/d3d-swmethod-hook`, title-independent:
  - `nv2a_pb_set_swmethod_hook()`: the executor calls it on any non-zero `NO_OPERATION`.
  - `xbox_KeSetGuestEvent()`: host-side `KeSetEvent` with the bridge's own object
    resolution.
- **Project:** `dah_d3d_swmethod()` in `src/recomp_manual.c` sets `dev+0x1DCC` on
  method 5.

It needs `RECOMP_TITLE_KEVENTS=1` so the wait blocks instead of failing.

## 4b. New finding: the POSIX register trap splits every register in two

Upstream on Windows traps only the PVIDEO page; the rest of the aperture is plain
RAM, and the handshake tables (`NV2A_ACK`, `NV2A_IDLE`) are written for that.

Our `49c8f8c` write-traps all 16 MB on POSIX. A trapped guest store goes to
`nv2a_mmio_write()`, i.e. into the xemu-derived model (`pgraph_write` stores to
`d->pgraph.regs[]`), and **never reaches RAM**. Guest reads are not trapped, so they
come from RAM. The guest therefore never reads back a register it wrote.

On top of that, `nv2a_posix_veh` `mprotect`s a page read-write whenever a store is not
decoded, so whether a page is trapped depends on what ran before. That is the likely
reason the PGRAPH page "came up writable" in `c37e681`.

Consequences to check:

- Why a faithful PGRAPH notify interrupt (blinx2's `nv2a_gr_notify.h`) cannot be
  ported as-is. Its "serviced" test reads the ISR's write to `PGRAPH_FIFO` back from
  RAM.
- Whether the D3D vblank ISR ever claims a vblank on Linux. The first three in every
  log say `ISR declined it`. Host-side `InterlockedOr`s into a trapped page are
  decoded as guest stores into the model too.

Not yet verified at runtime.

## 5. Submodule changes that are dead weight

Checked against the code's own defaults, not commit messages.

- **Dead code:**
  - `e18451a` store tracer, about 700 lines. Commented out in `src/kernel/CMakeLists.txt` as `TEMP-DISABLED`.
  - `cbf6967`, which says DO NOT MERGE.
  - `fa81bec` and its revert `54baa56`.
  - Diagnostics `051f998`, `cf55c78`, `87bc028`, `47329ee`.
- **Off-by-default probes in the hot walk loop:** `DAH_PB_ARITY`, `PUTBOUND`, `LAG`,
  `MARKGUARD`, `LINEAR`, `NOFLOW`, `DUMP`, `HDRLOG`, `RAW`, `TRACE`. That is about 1,100
  lines added to `nv2a_pb_scan.c`. Keep `DAH_PB_STALL` as an instrument; history keeps
  the rest.
- **On by default, likely workarounds for the lap:** `DAH_PB_MODPUT` and the
  stack/ring containments (`DAH_NC_STACK`, `DAH_NC_RING` disable them). Re-measure after
  experiment 2.
- **Keep and upstream:** POSIX VEH, register traps, AC'97, the mmio decoder, the header
  mask, the ring bound, the raster bound, the alpha-test fix, the XInput rename
  (the list in `gpu-progress-plan.md` is right).

## Corrections owed elsewhere

- `HANDOFF.md` ("`DAH_RAM_ACK` ... is the RAM-resident GPU handshake") and the comment
  above `g_ram_ack` in `recomp_manual.c`: it is an audio DSP mailbox.
- `8be08ef`'s message says `GET_REPORT` executed zero times; that was retracted in
  `apu-list-corruption.md`.
