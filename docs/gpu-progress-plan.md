# Plan: three lies about GPU progress

Status: **new plan, 2026-12-04.** Supersedes `docs/visibility-spin-brief.md` as the
forward plan. `docs/apu-list-corruption.md` stays as the evidence log and is not
rewritten — its measurements stand, its conclusions are superseded where noted here.

## Why this plan replaces the last one

The last twelve submodule commits (`655d080`..`8be08ef`) are all probes, and eleven of
them are documented as measured negative or hypothesis-wrong. That is not bad luck; it
is the signature of a hypothesis set that has been exhausted, which the log itself says
at the "stopping the probe chain here deliberately" section before continuing anyway.

The diagnostic error that produced them: **every instrument grades the walk's own
parse.** `DAH_PB_ARITY`, `DAH_PB_STALL`, `DAH_PB_LAG`, `DAH_PB_PUTBOUND` all ask "does
the decode look wrong", which cannot answer "is the decode wrong", because the thing
being graded is the grader. The log learned this at line 2325 and then built three more.

This plan changes the question. Instead of asking what the walk decoded, it asks:

> **Is the toolkit telling the title the truth about how far the GPU has got?**

There are three places where the answer is currently **no**, all of them ours, all
introduced after the header-mask fix, and none of them in the current docs. A ring
buffer's correctness rests entirely on that one contract. Break it and the title laps the
ring; the walk then reads last lap's bytes as commands, which is exactly the desync the
whole investigation has been chasing from the other end.

## The three lies

### Lie 1 — `dma_resolve()` accepts any offset (`nv2a_pb_exec.c:142`)

```c
if (offset < xbox_ContiguousAllocatedBytes())      /* g_contig_high */
    return XBOX_CONTIG_BASE + offset;
```

The comment justifies this as *"everything below its high-water mark is memory some
`MmAllocateContiguousMemory` call returned."* That was approximately true of a **bump
allocator growing upward**.

Commit `294b343` made the allocator **top-down first-fit**: `p = (top - n)`, and
`contig_take()` sets `g_contig_high = end`. The *first* allocation lands at the top of
the 64 MB window, so `g_contig_high ≈ 0x03FFF000` from the first call and never moves.
`offset < g_contig_high` is therefore true for **any** offset below 64 MB — every 24-bit
GET_REPORT offset, every garbage surface value, every thread-stack physical address the
walk has ever escaped to.

The log already identified this function as a guess (`apu-list-corruption.md`,
§"Root cause", link 2: *"a guess for exactly this case"*). Going top-down made the guess
unconditional. This is AGENTS.md rule 10 in its purest form: the bound is computed from
`g_contig_high`, which is derived from the state under test.

**It is also the only mechanism in the tree that can paint over the APU list**, because
the rasteriser's own bound (`39727d5`) is correct and has never fired.

### Lie 2 — `*get = put` runs even when the walk gave up (`xbox_memory_layout.c:1917`)

```c
/* Consumed, now that it has actually been executed. */
*get = put;
```

This sits *after* the walk/segment-scan branch, unconditionally. The walk can `break` on
`s_rs_escape`, `s_rs_runaway`, `s_rs_flowbound` or `s_rs_nested`
(`nv2a_pb_scan.c:1230-1290`) — and GET is still advanced to PUT. The title is told
"GPU consumed everything" for commands that were dropped.

The comment at :1795 documents that this exact bug was found and fixed once:
*"DMA_GET used to be set to DMA_PUT here, at the top of the tick, before the scan below
had executed anything."* It was half-fixed — moved below the scan, but not made
conditional on the scan succeeding.

The modular bound's own comment names the consequence: a walk more than half a lap ahead
reads *"last lap's bytes as commands"* (`nv2a_pb_scan.c:895`).

### Lie 3 — `dah_D3D_BlockOnTime` returns D3D_OK always (`src/recomp_manual.c:1712`)

On by default. `g_eax = 0; g_esp += 12;`. `D3D_BlockOnTime` (`0x001DF560`) is the title's
**ring back-pressure**: its real body compares the submitted-work counter against the
write-back slot and blocks when the GPU is behind. It is called from
`D3DDevice_MakeSpace`, `D3D_KickOffAndWaitForIdle`, `D3D_BlockOnResource`,
`CDevice_KickOff` and 6 more sites.

The commit that added it (`836fa4b`) justified it with *"the executor is already drained
(PUT == GET)"* — measured once, during the menu freeze, from a watchdog dump. It is not
true during play.

And it is now **redundant**: `dah_nv2a_sem_start` (`src/recomp_manual.c:2083`) plus the
`0x1D70` release (`nv2a_pb_exec.c:4824`) is the real fix — the title's own
`BACK_END_WRITE_SEMAPHORE_RELEASE` value is written where `D3D_BlockOnTime` polls. If
that path works, the override is masking it. If the path does not work, the override is
hiding a real bug. Either way the override must go to find out which.

### Also ours, and to be treated as suspects rather than background

| suspect | where | why it is not safely assumed |
|---|---|---|
| `DAH_RAM_ACK=0x80774810:3` | `tools/play.sh:56`, `run_newgame.sh`, `run_farm.sh` | a host thread writing a hardcoded guest word, in every repro command. Zero validation that the address still means what it meant. |
| `dah_sem_thread` | `src/recomp_manual.c:2050` | reads `dev+0x30` from guest memory and trusts it. `fence_addr_mapped()` accepts `0x00010000..0xC0000000`, which contains the XBE image (0x1E9xxx) and the whole heap. Not a bound. |
| top-down allocator | `294b343` | probably correct emulation, but it moved every arena and invalidated every absolute address in every doc and tool. "Direction is not the defect" was a one-run measurement. |

## What is *not* a suspect, so nobody re-litigates it

- **The header mask** (`2ef6185`). `(w & 0xE0030003)`, matches xemu's `pfifo.c`. Real
  upstream bug, correctly fixed. Stands.
- **The ring bound** (`9f00d8d`). Derived from `xbox_ContiguousBlockFor()`, an external
  fact. Two independent routes agree on `0x012ED000`. Rule-10 compliant and doing real
  work (388 escapes per healthy run).
- **The AC'97 work**, the POSIX VEH work, the mmio decoder work. All correct,
  title-independent, upstream-worthy.

---

## Phase 0 — hygiene, before any experiment

Four things, all cheap, all of which currently make measurement unreliable.

**0.1 — Stop the tree from lying about itself.**
`HANDOFF.md` §10 says *"the lifted baseline is a clean lift: zero hand edits, zero
probes."* `git diff f0725c2..HEAD -- src/recomp/gen/` is **197 lines of hand-written
probes** (DAH_VISIT in `recomp_0046.c`, DCLH/POOL/PTR in `recomp_0048.c`).
`tools/verify_lift.sh` is supposed to enforce this.

Decide, don't drift: keep the probes (they are the only instruments running *inside* the
title's own code, and that is exactly why they are trustworthy) and make
`verify_lift.sh` fail on anything **not** on an explicit whitelist of those three. Then
correct §10. A check that is silently bypassed is worse than no check — this is the
failure that `HANDOFF` says cost five wrong theories.

**0.2 — Correct the retracted fact in the submodule history.**
`8be08ef`'s message asserts *"GET_REPORT (0x17D0) executed ZERO times... nothing ever
writes it."* `apu-list-corruption.md:3053-3064` retracts that — a watchpoint caught the
handler executing correctly. The retraction lives in `docs/`, the false assertion lives
in `git log`. Do not rewrite history; add the correction to `docs/` and put a
`CORRECTION:` paragraph at the top of the next commit that touches `nv2a_pb_scan.c`.
Anyone reading `git log` next month gets the wrong fact otherwise.

**0.3 — A freeze detector that is a tool, not a snippet.**
The `streak > 1000` rule (`visibility-spin-brief.md`, "Detecting it cheaply") is the only
in-band signal this bug has ever had, and it exists as a Python comment in a markdown
file. Write `tools/freeze_detect.py`: reads a log with `DAH_VISIT=1`, prints the longest
run of consecutive identical `(slot, done)` pairs and an `OK`/`FROZEN` verdict. Every
experiment below is scored with it.

**0.4 — Fix the measurement vocabulary.**
Primary signals are the counters already in the log, not crash rate at 400 s:

| signal | source | what it tells you |
|---|---|---|
| `ring escapes` | `[PB]` totals | walk left the ring — bound doing work, or CALL target mishandled |
| `bad targets` | `[PB]` totals | flow target in a stack or outside RAM |
| `resync moved / escape / nested` | `[PB]` totals | *which* recovery path is firing |
| `pushbuffer calls followed` | `[PB]` totals | is the walk following subroutines at all |
| `alpha_func` outliers | `DAH_FUNCLOG` | non-comparison writes — desync damage proxy |
| freeze streak | `tools/freeze_detect.py` | the only thing that separates healthy from frozen |

Every reported result states its **window** (rule 11). "0 crashes" means nothing without
"at N s over M runs".

---

## Phase 1 — three ablations, each one variable

Ordered by cost, not by importance. Each has a stated prediction, so a negative is
informative rather than just another "measured negative".

### 1.1 — `dma_resolve()` validated against the block that contains the offset

*Cost: ~15 lines. One variable. Independent of pacing, so it is safe to run first.*

Replace the high-water test with the allocator's own answer for *this* address:

```c
uint32_t base, size;
if (xbox_ContiguousBlockFor(XBOX_CONTIG_BASE | offset, &base, &size)
        && size && offset >= (base & 0x0FFFFFFF)
        && offset <  (base & 0x0FFFFFFF) + size)
    return XBOX_CONTIG_BASE + offset;
```

Gate it (`DAH_DMA_STRICT=0` restores the old branch) so the A/B is one env var.

**Prediction, falsifiable:** `[GPU] skipping clear on unusable surface` and the
rasteriser's clip guards start firing; the residual clobber rate drops toward zero; the
APU-list SIGSEGV stops. *If the clobber rate is unchanged, Lie 1 is not the residual
route* — and that kills the plan's central claim cheaply, which is the point of running
it first.

Watch for a regression too: if legitimate surfaces stop resolving, the screen goes black
and that is a real answer, not a failure of the experiment. `DAH_DRAWLOG=1` distinguishes
"drawing wrong" from "not drawing".

### 1.2 — `DAH_BLOCK_ON_TIME=0`

*Cost: zero. One variable. Already implemented.*

Run with the semaphore publisher active (it is, unconditionally, from `main.c:1100`).

**Prediction:** the title blocks in `D3D_BlockOnTime` within a minute if the `0x1D70` →
`dev+0x30` handshake is not actually landing where `D3D_BlockOnTime` polls. That is a
*direct* answer to a question the log has been circling for days, and it costs one run.

- **Hangs** → the semaphore path is wrong. `dah_fence_thread`'s successor is writing to
  an address the title is not reading, or `dev+0x30` is not the write-back slot. That is
  the bug, and it explains the whole freeze story better than anything in the docs.
- **Runs** → the override is redundant. Remove it permanently. Then the title has real
  back-pressure for the first time since `836fa4b`, and Lies 1 and 2 become testable in
  the state they were meant to be tested in.

Note the interaction: with the override *on*, the ring is lapped, `pb_mod_avail()` sees
"more than half a lap ahead", the walk concludes "nothing to do", and `*get = put`
advances GET anyway — so commands are dropped **silently**. That is a coherent single
account of both the freeze (visibility query never issued) and the corruption (walk
desyncs into data on the next lap). 1.2 tests the cause; 1.3 tests the mechanism.

### 1.3 — `*get = put` only when the walk reached PUT

*Cost: ~5 lines. One variable. Run it with 1.2, since honest GET with dishonest pacing
does nothing.*

Track whether the walk terminated normally or `break`ed, and only publish PUT in the
first case. On a `break`, leave GET where the walk got to.

**Prediction:** the title is no longer told "consumed" for dropped commands. Either it
now blocks (correctly — and the freeze moves *earlier*, which is progress and is
measurably different), or the desync rate drops because the walk is no longer handed
last lap's bytes.

---

## Phase 2 — the one unresolved measurement

`DAH_VISIT` reported the frozen slot's done field as `0xFFFFFFFF`; a live gdb read of the
same process said `0x00000000`. `visibility-spin-brief.md` calls this **"the most
interesting open fact about the freeze"** and says **"do this first"**. It was not done.

Do it now, in parallel with Phase 1 — it needs no code change, just one run with
`DAH_VISIT=1` that actually freezes, plus an attach:

```
g_xbox_mem_offset + (0x80000000 | phys)
```

If the probe samples a different slot than the one the spin is stuck on, **every
visibility measurement in `apu-list-corruption.md` is void** — the ~33k polls/run figure,
the 200-vs-2168 streak, the whole "visibility-query starvation" reading. If it samples the
same slot and the field really changed after the last print, the freeze is a *progress*
bug and Phase 1.2/1.3 is the right frame. Either answer is decisive and neither requires
writing an instrument.

---

## Phase 3 — only if Phase 1 is negative

Not scheduled. Reaching Phase 3 means the "truthful progress" thesis is dead, and the
plan should be rewritten rather than extended.

The one fact that would then deserve the whole budget is from `67e42c7`: **every freeze
lands at 1144–1183 flips.** A race does not happen at a point. That is a guest-logic
path taken at a fixed moment in the level, and the right instrument is a breakpoint on
that flip, not another counter on the walk.

---

## What not to do

- **No more in-band plausibility detectors.** Anything that grades the walk's own parse
  is answering the wrong question; eleven of them have now returned negative.
- **No more measurements at 200 s presented as fixes.** 18/18 alive at 200 s and 1-in-3
  crashed at 400 s is in the log as a lesson already.
- **Do not ablate two of Lies 1–3 at once.** Each has a distinct mechanism class and the
  whole point is to learn which one is load-bearing.
- **Do not delete `apu-list-corruption.md` content.** It is the evidence log. Mark
  superseded sections; do not tidy them.
- **Do not chase the allocator.** `arena-double-booking.md` §4r already retired that line,
  and Lie 1 explains the same corruption without needing a title-side fault.

---

## Submodule cleanup — do this alongside Phase 1, not after

The toolkit carries **~2,400 lines of modification for one title**:
`nv2a_pb_scan.c` 557 → 1679, `nv2a_pb_exec.c` +912, `xbox_memory_layout.c` +489. Every
one of those lines is a candidate cause, and rule 3 says DAH-specific work belongs in
`scripts/`, not here. Splitting the branch is what makes the suspects countable.

### Keep and send upstream — real, title-independent

`5195432` XInput rename · `03f67b2` POSIX VEH · `49c8f8c` register trap · `eb4a08c`
PFIFO page · `c4125b0` AvRegion · `daee958` altstack · `b173f84` `6497b4b` `e58f12b`
`8c804cd` AC'97 · `2095e0b` `ef43bf2` mmio decoder · `ba7b2f2` silent store · `c37e681`
PGRAPH trap · `ec7de20` VP reads · `6700526` div-by-zero · `ea419cb` `06c45db`
KEY_PRESS · `cbc6431` wait cap · `80eecca` sched_yield · `2ef6185` **header mask** ·
`e565ae9` alpha-test · `39727d5` raster bound · `9f00d8d` ring bound · `40bd095` tile idle.

That is a coherent fork worth PR'ing: *"POSIX host support + pushbuffer correctness"*.

### Delete — dead on arrival

| commit | lines | why |
|---|---|---|
| `e18451a` store tracer | 701 | disabled in CMake, generator half never ported, cannot trace MMIO |
| `cbf6967` "DO NOT MERGE" | 145 | its own message says not to merge |
| `fa81bec` + `54baa56` | ~90 | route then revert; net zero |
| `051f998` AC97/RAMHT probe | ~90 | pure diagnostic |
| `cf55c78` clobber trace | ~120 | pure diagnostic |
| `87bc028` contig tracing | ~60 | diagnostic |
| `47329ee` DAH_CONTIG_LOG | ~30 | `DAH_*` name in a third-party repo |

### Collapse to gated probes — keep the history, retire the code

`655d080 b1da7ef fb4a2e1 f20ee69 db224f5 598aa70 4d2ae49 f2ee1ca e5d1167 67e42c7 8be08ef`

Eleven commits, all documented as negative or hypothesis-wrong. Keeping them as commits
with "measured negative" in the message is honest and worth doing. Keeping their code live
in the hot walk loop while the conclusion is "this does not work" is cost with no benefit.

Exactly one of these is on by default and load-bearing: `pb_modput_on()`
(`nv2a_pb_scan.c:878`). Everything else should reduce to an env var read and a counter.
`DAH_PB_STALL` in particular earned its keep once — it produced the 1024-kick /
1144-flip data — so keep that one as a real instrument and drop the rest.

### Two code-hygiene tells worth fixing while in there

- `pb_ring_note()` prints an ungated `fprintf` on first PUT — a library writing to stderr
  permanently.
- `static int s_in_call;` is defined twice (`:568`, `:1432`). Legal C (tentative
  definitions merge), so it compiles, but it is a sign the file has stopped being readable.

---

## Decision point

After Phase 1 (three runs each, one variable, scored with `freeze_detect.py` and the
`[PB]` counters) plus Phase 2 (one frozen run with an attach), stop and reassess.

- **Any of Lies 1–3 moves a counter** → rewrite this plan around the one that did, and
  the rest is cleanup.
- **None of them moves a counter** → the "truthful progress" thesis is dead. Go to
  Phase 3, on the 1144-flip point, and do not write another walk instrument.

Either way the answer arrives in roughly three run-groups, not another twelve commits.
