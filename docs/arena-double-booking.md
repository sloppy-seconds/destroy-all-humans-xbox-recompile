# The arena double-booking — what closed the first-mission investigation (2026-12-01)

Companion to `HANDOFF.md`. This file records **one thread of work**: the seven diagnostic
probes added on 2026-12-01, what each measured, what it gained, and what has been established
as a result. `HANDOFF.md` remains the entry point; where the two disagree, this file is later.

The probes are **removed** (their bodies are in the appendix, their call sites in
`tools/probe-sites.md`). Nothing here needs them to be re-run to be believed; the numbers are
in the logs listed against each probe.

---

## 1. What is established

> **Read this section with 4r in hand.** The measurements below are real, but the causal claim this
> section opened with -- that the fault is a double-booked memory range -- is wrong. The fault was a
> spurious second dereference in our own lifted code, and the whole arena investigation was chasing a
> self-inflicted wound. Rows 1-9 stand as measurements of the title's allocator model; the "consequence"
> sentence and two specifics below did not survive and are corrected in place rather than deleted, so the
> trail stays readable.

The fault is a **double-booked memory range**, created by the title's own allocator model going
wrong at construction time. The chain, each link measured:

| # | fact | how |
|---|---|---|
| 1 | `sub_0019F250` constructs a bitmap arena: it fills `+0xC` shift, `+0x14` bitmap, `+4` units−1, `+8` base, then clears the bitmap with `sub_000D51D0` | gdb watchpoint, hit once |
| 2 | Arena **A** = `obj 0025E7EC`, base `0x81DFA800`, 5120 × `0x800` = **10 MB**, bitmap `0x81DFA000` | `[CTOR]`, `[BM]` |
| 3 | Arena **B** = `obj 0025F3F0`, base `0x81EF0800`, 1536 × `0x800` = **3 MB**, bitmap `0x81EF0000` | `[CTOR]`, `[BM]` |
| 4 | **B lies entirely inside A**: `0x81EF0800..0x821F0800` ⊂ `0x81DFA800..0x827FA800` | arithmetic |
| 5 | The record block `0x8207C800` is inside **both** | arithmetic |
| 6 | A is constructed **twice**, same descriptor, same size: `0x81498800` then `0x81DFA800`. B is built **between** those two | `[CTOR]` |
| 7 | All five arena constructions come through the **same call site** (`000DDE55`, in `sub_000DDE30`) | `[CTOR]` stacks |
| 8 | Extents are **declared, never reserved**: A has granted 1377 granules physically inside B's range while B's own bitmap carries an independent count | `[CENSUS]` |
| 9 | The level's block carve is **not** at fault: 116 blocks, sizes read from the title's own table and rounded to `0x800`, last block ends exactly at the measured exit cursor `0x8240C000` | `[CSZ]` |
| 10 | The carve and the general allocator take **granule index 0 of their arenas** from `sub_0019F390` | `[GRANT]` |

~~which runs only **twice** in a whole run~~ — **wrong**, and 4d is what killed it: that routine performs
32 writes in a run, not two grants. The granule-index-0 observation is fine; the count was not.

Consequence: the record array at `0x8207C800` lives in memory that two of the title's allocators
each consider free. ~~and the memset fault follows from that~~ — **does not follow.** 4e removed the
phrasing and 4r replaced the theory: the fault is a wild *read* at guest `0xDEBE9`, not the memset, and
the records being unresolved is a separate observation from the crash. The double-booking is a real
property of the title's allocator; it is not what was crashing.

### Why this is a game-side defect, not an emulation one

Nothing in the chain involves the emulator: no MMIO, no device, no kernel call. The addresses are
computed by the title's own allocator arithmetic, and `HANDOFF.md` §7 had already shown the
recompiler heap never reaches them. The sequence is also **deterministic** — bit-identical across
independent runs (ng12, ng13).

~~Measured since — **§4a**: no RAM value reaches the title at all~~ — **wrong as written**, and the
correction turned out to matter: RAM values do reach the title, and our contiguous pool was filling
bottom-up where the console fills top-down. §4e fixed the placement model to match hardware within
~36 KB, and the crash survived anyway -- which is what finally showed the memory model, however
accurate, was not the problem.

The one place an emulation cause could still hide is **placement**: A's second construction landed
its bitmap page inside A's first declared range, and that depends on the title's free-memory
picture, which an emulator can distort (reported RAM, contiguous pools, holes). That is unmeasured.

---

## 2. The seven probes

| probe | where | what it measured | gained |
|---|---|---|---|
| `[CSZ]` `dah_carve_size` | `recomp_0021.c` carve loop (`loc_000DE600`) | every carved block: base, raw size from the title's descriptor, index | killed "the carve overruns"; **116 blocks**, not 12; sizes are title data |
| `[WIN]` (inline) | `dah_lock_probe_result` | allocator `+0x04/+0x08/+0x0C` on change | killed "4 KB window stepped past"; `+0x08` is an **end that grows**, in `0x1000` steps |
| `[GRANT]` `dah_grant_probe` | all 3 call sites of `sub_0019F390` | which caller got which base | provider runs **twice total**; both grants are granule **index 0** |
| `[BM]` entry `dah_bitmap_entry` | `loc_0019F310` | arena header before a grant + guest stack | both arenas' layout; proved both **pre-exist** their first grant |
| `[BM]` exit `dah_bitmap_exit` | `loc_0019F371` | unit index chosen, bitmap word tested | allocator returns an **index**, not an address |
| `[CTOR]` `dah_arena_ctor` | `sub_0019F250` header stores | obj, base, units, size, order, caller stacks | **A built twice, B in between**; same call site for all |
| `[CENSUS]` `dah_bitmap_census` | sampled from `dah_lock_probe_result` | set bits in A's and B's bitmaps; A's granules inside B | the decisive number: **1377** |

Supporting: `tools/gdb/watch_arena_b.gdb` — value-filtered hardware watchpoint on guest
`0x0025F3F0+8`, which named `sub_0019F250` as the constructor in one run. Kept, not removed.

Logs: `/var/tmp/ng7` (carve sizes), `ng8` (windows), `ng9` (grants), `ng10` (bitmap headers),
`ng11` (ordering + stacks), `ng12`/`ng13` (constructor, census). `/var/tmp/ab` (watchpoint).

---

## 3. Retractions — each was believed and then killed by measurement

Do not revive these without a new test:

1. **"Returns form one run per carved block, restarting at `block+0x20`."** Falsified. The 12
   (actually 116) blocks are exactly **contiguous**, so a continuous upward walk crosses them
   invisibly; first-return offsets vary as `+0x890, +0x2B0, +0xA0, +0x60, +0x20, +0x40, +0x5C00`
   — the sizes of whatever allocation straddled each boundary. The two `+0x20` cases were
   coincidence.
2. **"The allocator's extent disagrees by ~1600× (4 KB vs 6.36 MB)."** Wrong. `+0x08` is not a
   limit; it is an end that rises on demand (`0x81DFB000 → 0x81EA3000`, `0x1000` at a time).
3. **"The allocator hands out `0x81DFB090`, 0x90 past its own declared end."** Same error as 2.
4. **"Flips freeze ~12,000 log lines before the fault."** Wrong, and it was an artifact of the
   20-second `[GPU]` self-profile interval. The present census shows flips climbing `21–32` per
   2-second sample right up to the crash (563 → 585; fatal `[LOOP] #10` and the core dump are
   ~170 log lines apart). **No stall precedes the crash.**
5. **"The late freeze is a present-path hang."** Never observed. `[PRES] in == out == flips` at
   every sample, `inflight = 0` throughout, in both a frozen and a crashing run.
6. **"12 carved blocks."** A probe print cap (`n <= 12`). The carve runs **116** blocks to
   `0x8240C000`. Every block count in `newgame-plan.md` and `HANDOFF.md` inherits this cap.
7. **"The 21 allocations below `0x8207C800` and 35 above are two allocators colliding."** The
   split was produced by the probe's own 4 KiB filter window; arena-wide it is one stream.

---

## 4. The separate, occasional freeze (not the crash)

Distinct bug, seen in roughly one run in three, at ~401–409 flips — before the arena carve, with
no `[ARENA]` line and no record loop:

- Present **entries stop** (`in == out`, `inflight = 0`, `+0` per sample for many samples).
- The guest instead spins reading APU registers: `0xFE801000` = `NV_PAPU_ISTS` (interrupt
  status), and `0xFE802000`, with 48k–67k folded repeats.
- Runs that reach the crash (~536–585 flips) show none of that spin.

So: an upstream wait on APU interrupt status, unrelated to the record block. Worth its own
investigation only as a harness nuisance — it burns a run without reaching the crash point.

> *"The console kernel fills contiguous memory from the top … This arena fills it from the
> bottom"* — and notes that filling from the top "would match the console" but would move every
> address the logs and tools name, so it was not done.

So the console is **top-down** and we are **bottom-up**. Every contiguous address this title
receives, `0x81000000` included, is a placement the console would not have produced. `0x81DFA000`
is therefore an emulation-shaped *address*.

Whether the *overlap* is emulation-caused was a separate question, and it is now **answered: no**
— measured, not argued, in §4c: flipping the pool to the console's top-down direction moved every
arena by exactly `+0x1200000` and reproduced the overlap and the crash unchanged.

---

## 4a. Memory facts: what the title is told, and where the arenas are placed

Measured 2026-12-01 with temporary probes in the kernel shim, then removed (run log `/var/tmp/ng16`, 624 flips):

- **`DAH_RAM_ACK` is not a RAM report.** It is the RAM-resident *GPU handshake* workaround
  (`src/recomp_manual.c:1395`): a thread that clears a D3D state marker at guest `0x80774810`
  when it reads `3`. An earlier draft of this file and of `HANDOFF.md` described it as a
  memory-size patch; **it is not**. (Corrected here; HANDOFF's pointer block is corrected too.)
- **The title never asks the kernel about memory.** Zero calls in a whole run to
  `MmQueryStatistics` (ordinal 181), `MmAllocateContiguousMemory` (165) or
  `MmAllocateContiguousMemoryEx` (166) — the probe inside `xbox_MmQueryStatistics` never fired.
  No reported-RAM value reaches the title through the kernel shim, so the arena layout cannot be
  an artifact of one. (For the record, if it *were* called it reports `TotalPhysicalPages = 16384`
  — 64 MB, correct — and `AvailablePages = min(host free pages, 8192)`, clamped to 32 MB and
  derived from **host** free RAM. Worth fixing; not on this path.)
- **The title probes the contiguous pool instead**: 583 `xbox_ContiguousAllocEx` calls. One run of
  them is a size-escalation search — `32 MB`, then `+2, +4, +8, +16, +32 … +64 KB` — every one
  returning **`0x81000000`**.
- **All three arena bitmap pages live inside that 32 MB block:** `0x81498000` (+0x498000),
  `0x81DFA000` (+0xDFA000), `0x81EF0000` (+0xEF0000). The title carves its own arenas out of
  whatever block it was granted.

---

## 4c. The direction experiment: the overlap is inherent

The one variable between our placement and the console's is allocation **direction** (§4a). So it
was set: `DAH_CONTIG_TOPDOWN=1` added a top-down search to `xbox_ContiguousAllocEx` (env-gated,
default off, lower bound and low reserve unchanged), and the same binary was run both ways.

| | control (bottom-up, `/var/tmp/ctl1`) | top-down (`/var/tmp/td1`) |
|---|---|---|
| flips | 570 | 561 |
| arena 1 `0025CFE4` (1 MB) | `81388800` | `82588800` |
| arena 2 `0025DBE8` (1 MB) | `82610800` | `83810800` |
| **A#3** `0025E7EC` (10 MB) | `81498800` → `81E98800` | `82698800` → `83098800` |
| **B** `0025F3F0` (3 MB) | `81EF0800` → `821F0800` | `830F0800` → `833F0800` |
| **A#5** `0025E7EC` (10 MB) | `81DFA800` → `827FA800` | `82FFA800` → `839FA800` |
| fatal loop | `obj=8207C800 bound=32 h8=8207C7C4` | `obj=8327C800 bound=32 h8=8327C7C4` |
| outcome | dumped core | dumped core |

**Every arena shifted by exactly `+0x1200000`, and nothing else changed.** Same objects, same order,
same sizes. B is inside A#5 in *both* runs (`0x830F0800..0x833F0800` ⊂ `0x82FFA800..0x839FA800`),
and the fatal loop instance reproduces with identical fields — `bound=32`, `h8 = record − 0x3C` —
at the translated address, then dumps core.

The layout is rigidly relative to the block the title is granted. **Conclusion: the double-booking
is inherent title behaviour, not an artifact of our bottom-up pool.** On a console — top-down —
the same overlap occurs at different addresses and the same fault follows. No reference emulator
run is needed to decide this; it is measured.

---

## 4d. The second owner of `0x8207C800` — a page allocator sharing the arena

§4c concluded the overlap is inherent but did not name the second party. It is now named, and
instrumented at the grant.

**The second party is a 4 KB page allocator, descriptor `0x0025E45C`.** It bumps linearly, one page
at a time, from `0x81E98000` upward — 1291 grants of exactly `0x1000` in one run (`[RGN]`,
`dah_region_grant` at `recomp_0021.c:loc_000D9836`):

```text
[RGN] #26  obj=0025E45C base=81E98000 size=1000
[RGN] #27  obj=0025E45C base=81E99000 size=1000
...
[RGN] #510 obj=0025E45C base=8207C000 size=1000 end=8207D000     <-- granule 1284
[RGN] #511 obj=0025E45C base=8207D000 size=1000
```

Grant **#510 is `0x8207C000..0x8207D000`** — the region whose headers were watched landing on the
record block. Carve block #6 starts at `0x8207C800`, the middle of that page. **90 page-allocator
grants overlap carve block #6's extent.**

The same base is handed out twice — #510 and #1705 are both `0x8207C000` — which is the farm arena
re-construction (§5.1) showing up on this side too.

**So this is two arena allocations after all**, not package data: a block allocator (the carve,
descriptor `0025E7EC`) and a page allocator (`0025E45C`), each with its own cursor, drawing through
one arena. The carve walks up from the arena base `0x81DFA800`; the page allocator walks up from
`0x81E98000`. They meet at granule 1284 and neither knows the other exists.

The sub-allocator's own fields, read directly, are consistent with this being a page-fed bump
region rather than an arena block: `+08` limit `0x8207D000` (= end of grant #510), `+0C` cursor
`0x8207C808 → 0x8207C834`, `+10` remaining shrinking by `0x2C` per allocation.

### Retraction: the "package-described region" reading was wrong

The version of this section committed in `cda8a4e` claimed the region came from
`MEM32(stream_obj + 0x98)` and was therefore title-side package data. **It is not.** A probe at
`loc_000D9816` printed the value of that field and its object:

```text
[SREG] obj=00F7FD64 base=00010000 (new)
[SREG] obj=0025E45C base=00001000 (new)
```

`0x1000` and `0x10000` are not addresses. `MEM32(esi + 0x98)` is a **request size** — `0x1000`,
matching the observed region exactly. The base comes from `sub_000D81B0`, which is an arena
allocation. The chain is:

```text
edi = MEM32(esi + 0x98)      request SIZE (0x1000)
call sub_000D81A0            availability check: bail if size > eax
call sub_000D81B0            ALLOCATE edi bytes -> eax = base      <-- the arena grant
sub_000DA3A0(eax, eax+edi)   install [base, base+size) as [cursor, limit)
```

**Why this was missed:** the call already had a probe on it — `dah_tail_probe("D81B0", eax)` — but
that probe begins `if (v < 0xE0000000u) return;`, so it silently discarded every arena-range
address. A call that looked instrumented was returning nothing, and the absence was read as
"nothing interesting comes out of here". Filtered probes must be checked against the value range
they are expected to see.

### What span the page allocator was handed — answering open question 5

`0025E45C+04` is not a bitmap pointer. It is the allocator's **base**, and it is written exactly
twice in a run, both times by `sub_000DA2E0` (`recomp_0021.c:4523`), which is the initialiser:

```text
MEM32(ebp + 4)  = esi    base
MEM32(ebp + 8)  = eax    limit
MEM32(ebp + 0xC) = esi   cursor
MEM32(ebp + 0x10) = edi  remaining
sub_000D51D0(ebp + 0x14, 0, 0x80)
```

`sub_000DA2E0` is called from `sub_000DA3A0`, which forwards the `(base, end)` pair it was given —
so the base is whatever `sub_000D81B0` returned. The two values seen:

| write | `+04` | corresponds to |
|---|---|---|
| 1 | `0x81E98000` | the shell/intro arena |
| 2 | `0x81DFA000` | **the farm arena's own page** — exactly `0025E7EC+14` |

The farm arena's data base is `0x81DFA800`; its descriptor's `+14` page is `0x81DFA000`, one granule
below. So the page allocator's farm span begins at the arena's own bookkeeping page and walks upward
through the same 10 MB the block allocator is laying blocks out in.

**This answers the question directly: the arena is genuinely shared, and the coordination structure
is the page at `0x81DFA000`.** Both descriptors reference it — `0025E45C+04` and `0025E7EC+14` are
the same address. There is no external reservation step missing; the two allocators were handed the
same span *by design* and are meant to arbitrate through that page, and they are failing to.

That also rehabilitates the `[BM]` observation without over-claiming from it: the page reads
all-ones before any grant, which is consistent with "all free" under a memset-to-`0xFF`
constructor. What is *not* established is the encoding — the non-zero run stops at offset 388 while
words 0–40 are all-ones, so the page is not a plain 1-bit-per-granule array at the index assumed.
**The next measurement is how each allocator updates that page on a grant**, not how it reads it.

### The arbitration page's encoding, and which side ignores it

Watchpointing the two words that cover the disputed granules settles both the encoding and the
blame (`tools/gdb/watch_arbitration_page.gdb`, `/var/tmp/arb1`, `/var/tmp/arb2`).

**Encoding: 1 bit per granule, packed into words, `0` = free, `1` = used.** At process start
`word39 = word40 = word0 = 0`. The arena constructor's memset (`sub_000D51D0` from `sub_0019F250`)
zeroes the page, and `sub_0019F390` — the arena's block allocator — ORs bits in as it grants:

```text
word40 -> 00000001 -> 00000003 -> 00000007 -> 0000000f -> 0000001f -> ... -> FFFFFFFF
            #0 sub_0019F390  #1 sub_000DE580 (the carve)  #2 sub_000DC160
```

32 writes to `word40`, every one from `sub_0019F390` under the carve, marching one bit at a time.
`word40` covers granules 1280–1311, so **granule 1284 — `0x8207C800`, the dispatcher's record array
— is marked used by the carve**, at the fifth write (`0x1f`, bit 4).

**So the block allocator marks correctly, and the page allocator does not consult.** Its base is set
to `0x81DFA000` and it bumps upward in 4 KB steps without reading the bitmap: from `0x81DFA000` to
grant #510's `0x8207C000` is exactly 130 pages, matching a blind bump. The carve had already marked
granule 1284 used before that grant. That is the defect in one sentence: **the page allocator walks
the arena by cursor and never looks at the structure that says which granules are taken.**

### Second retraction: the bitmap retraction was itself wrong

The note above (§4d, "the `[BM]` bitmap readings are void") was wrong in its reasoning. The
all-ones readings were taken *during* the carve, after grants had been marked — not before — so
they were meaningful, and `1` means used, not free. The probe was right; the interpretation written
alongside it was not. What remains true is only that the encoding had not been established at the
time.

### The root: the general heap owns the arena's span

`sub_000D81B0` takes no arena argument at all — it reads a global pointer at guest `0x00250A9C` and
calls `sub_000D99A0` with `(obj + 0x24)`. That global is **stable for the whole run** and names a
heap object at `0x00278E58` (`/var/tmp/who2`, `who3`), so the page allocator is *not* arena B's
allocator — that hypothesis is falsified.

The heap's own header gives its extent:

```text
heap +20: 00278E58  81000000  82DE0000  81E99000
          (self)    start     end       cursor
heap +30: 82603000  002338D8
          2nd cursor
```

**The general heap owns `0x81000000 .. 0x82DE0000` — 30 MB — and the farm arena
(`0x81DFA800 .. 0x827FA800`) sits entirely inside it.** The heap bumps upward through the arena's
territory; both of its cursors (`0x81E99000`, `0x82603000`) are inside the arena.

That closes the chain end to end:

```text
general heap owns 0x81000000..0x82DE0000
  farm arena placed at 0x81DFA800, inside that span
    arena bitmap marks granule 1284 used (watched, bit by bit, from sub_0019F390)
    heap hands page allocator 0x8207C000..0x8207D000 (grant #510) — never consults that bitmap
      free-list headers land on 0x8207C800, the dispatcher's record array
        resource loop reads headers as table_ptr and count
          crash
```

The arena's arbitration is correct internally. The overlap is between **the arena and the general
heap**, which is the original §4c double-booking seen from the other side — and the heap is the side
that does not respect it.

### Incidental: what the five arena constructions are keyed on

A probe aimed at the ctor's address source was mis-aimed (see below) but fired exactly five times —
once per construction — and the values it did print are worth keeping:

```text
[CSRC] 0 global=0025D1F8   [CSRC] 1 global=0025DDFC   [CSRC] 2 global=0025EA00
[CSRC] 3 global=0025F604   [CSRC] 4 global=0025EA00
```

Two things fall out. **`0025EA00` appears twice** (hits 2 and 4) — the duplicate construction of
arena A is driven by the *same* context object both times, so it is not two different subsystems
racing. And the objects reached at `+0x240` hold buffers whose first words are ASCII path fragments
(`"ks\s"` `"tart"` `"up\E"` → `"...\startup\E"`; `"s\sk"` `"ells"` `"\E"` → `"...\shell\..."`, and
`"...\shell\main\farm\s..."` on the last). So the constructions are keyed to package paths, which is
direct support for §5.1's "level loader pass" reading and against a reset or an abandoned attempt.

**The probe itself was wrong and has been removed.** At `recomp_0021.c:10912-10913` the sequence is
`PUSH32(esp, edi); edi = MEM32(eax + 8);` — the *old* `edi` is the argument, and the assignment
after it feeds something else. Logging `edi` after the assignment therefore measured the wrong
value, which is why the printed `derived` fields point into filename buffers rather than at a bitmap.
When a call site pushes a register and then immediately reuses it, the argument is the pre-reuse
value.

### Where the arena's address comes from — answering §5.6

Reading the arguments off the guest stack at the ctor entry (`[CARGS]`, `dah_ctor_args` at
`recomp_0039.c:loc_0019F250`) rather than guessing register roles:

```text
this=0025CFE4  +4=00000800  +8=81388800  +C=000FF800  +10=81388000  +14=00000800  +18=0025B1D0
this=0025DBE8  +4=00000800  +8=82610800  +C=000FF800  +10=82610000  +14=00000800  +18=0025B1D0
this=0025E7EC  +4=00000800  +8=81498800  +C=009FF800  +10=81498000  +14=00000800  +18=0025B1D0
this=0025F3F0  +4=00000800  +8=81EF0800  +C=002FF800  +10=81EF0000  +14=00000800  +18=0025B1D0
this=0025E7EC  +4=00000800  +8=81DFA800  +C=009FF800  +10=81DFA000  +14=00000800  +18=0025B1D0
```

The framing is now unambiguous: **`+8` is the arena base and `+10` is the bitmap page, both supplied
by the caller** — the ctor does not derive a location, it is handed one. `+4`/`+14` are the granule
(`0x800`), `+C` is the size, `+18` is the constant handover object `0025B1D0`. `+10` is always
`+8 − 0x800`, which is why "base is always bitmap + 0x800" looked like a ctor rule; it is a caller
convention.

**And the five extents show the overlap directly.** The farm arena is the last line:

| arena | base | size | end |
|---|---|---|---|
| A#3 `0025E7EC` | `0x81498800` | `0x9FF800` (10 MB) | **`0x81E98000`** |
| B `0025F3F0` | `0x81EF0800` | `0x2FF800` (3 MB) | `0x821F0000` |
| **A#5 `0025E7EC`** | **`0x81DFA800`** | `0x9FF800` (10 MB) | `0x827FA000` |

A#5's base `0x81DFA800` is **below A#3's end `0x81E98000`** — the two ten-megabyte arenas overlap by
`0x9D800` (~630 KB). And `0x81E98000` is exactly the value the page allocator was anchored to
(§4d): the page allocator's region begins `0xE8800` *inside* the farm arena.

So the ordering is the defect, stated at last:

```text
A#3 occupies 0x81498800..0x81E98000
  page allocator is anchored at 0x81E98000, just past it, and bumps upward
    A#5 is then allocated at 0x81DFA800..0x827FA000 -- swallowing 0x81E98000
      the page allocator's upward bump walks straight into A#5
        ...
```

The arena allocator handed the farm a span that already contained a live allocator's region, and
nothing in the arena's own bitmap can express that, because the bitmap only describes granules the
*arena* hands out.

### The arena and the page allocator draw from one heap — which double-sold

Following the virtual call to its end (`[AVT]` → `sub_000DBAD0` → `sub_000DBA60` → `sub_000D8210`):

```text
sub_000DBAD0   vtable 00233BC4 slot 0; returns {bitmap, size, bitmap}
sub_000DBA60   rounds size up to 4 KB:  (size + 0xFFF) & ~0xFFF
sub_000D8210   ecx = MEM32(0x250A9C) + 0x24;  call sub_000D9A10
```

`MEM32(0x250A9C)` is `0x00278E58` — **the same general heap the page allocator uses** (§4d), and
`sub_000D81B0` reaches it the same way (`heap + 0x24`), differing only in the entry point
(`sub_000D99A0` vs `sub_000D9A10`).

**This falsifies the note above that "A#5 was not allocated from the general heap".** It was. One
heap object served both the 10 MB arena and the 4 KB page grants, and it returned:

```text
arena request  0xA00000  ->  0x81DFA000 .. 0x827FA000
page grants    0x1000    ->  0x81E98000, 0x81E99000, ... straight through that range
```

`0x81E98000` is inside the arena's span. **The heap sold overlapping ranges to two of its own
callers.** That is a narrower and more tractable statement than "two allocators with independent
cursors": there is one allocator, and its accounting is wrong.

The remaining question is now a single, readable one: what do `sub_000D9A10` and `sub_000D99A0` do
differently on the heap's free structure, and why does the bump path not respect the range handed to
the arena path. That is a read of the heap implementation, not another probe.

### The defect: the arena's base comes from a non-reserving peek

> **SUPERSEDED — see "Correction: the reservation is attempted" below.** This section is kept because
> the peek itself is real and still matters, but the conclusion drawn from it ("the arena never
> reserves") was wrong: `sub_000DBA60` goes on to call the reserving entry and simply ignores the
> failure. Reading only the first half of that function caused the error.

Both heap entry points are small enough to read outright, and they are not symmetric.

`sub_000D99A0` — the page allocator's entry — **is** an allocator. It reads `+8` and `+0xC`, computes
the remaining span, and on success advances one of them:

```text
MEM32(ecx + 8)  += size      // bump the low pointer up
   ... or ...
MEM32(ecx + 0xC) -= size     // bump the high pointer down
```

A two-ended allocator: low and high grow toward each other, selected by a flag byte.

`sub_000D9A10` — the arena's entry — **is not an allocator at all**:

```text
if (flag) return MEM32(ecx + 8);      // peek low boundary
else      return MEM32(ecx + 0xC);    // peek high boundary
```

It returns a boundary pointer and **advances nothing**. `sub_000DBA60` rounds the requested size up to
4 KB, takes that pointer as the arena's base, and the arena is built there — but the heap's
accounting was never touched. **The arena never removes its 10 MB from the heap.**

That is why the heap went on handing out pages inside the arena's span: from the heap's point of
view the arena's memory was never taken. The page allocator's entry does reserve; the arena's entry
only looks. The asymmetry between two calls on the same object, `heap+0x24`, is the whole bug.

What remains to decide the *fix*: whether the flag byte is supposed to select a reserving path that
this run never took, or whether a separate call is meant to advance the boundary after the arena is
built and does not. The flag is `MEM8(esp + 4)` in `sub_000D9A10`, threaded from `MEM8(ctx + 0x18)`.

### The heap is a two-ended LIFO stack allocator, and the farm arena never reserved anything

> **SUPERSEDED in its last clause.** The two-ended LIFO finding is solid and stands. "The farm arena
> never reserved anything" is the error corrected below — it *tried* to reserve and failed.

Watching both boundary fields for a whole run (`tools/gdb/watch_heap_boundaries.gdb`, 1907 writes)
settles the reconciliation and reframes the allocator:

```text
writers                                   count
sub_000D99A0:2229  (advance low upward)    1348
sub_000D99A0:2242  (advance high downward)  508
sub_000D99E0:2300/2314  (free: pop a boundary back)  50
```

**It is a stack allocator, not a free-list heap.** Alloc pushes `low` up or pulls `high` down; a free
pops the same boundary back, strictly LIFO — the observed unwind was
`0x820c3000 → 0x81e98000 → 0x81498000 → 0x812b8000 → …`, exactly the inverse of the preceding
allocations. The two boundaries grow toward each other and meet in the middle.

That answers the unreconciled point: **the low boundary really does move down**, via the free path
`sub_000D99E0`. Possibility (a), not (b).

And the decisive comparison — which arenas actually reserved:

```text
large upward jumps in low, matching an arena size:
   81388000 -> 81488000   (+0x100000)
   81498000 -> 81e98000   (+0xA00000)      <- A#3, a real 10 MB reservation
```

**Two of the five arenas show a reservation jump. The farm arena is not one of them.** A#3's span
`0x81498000..0x81E98000` is visible as a single genuine allocation through the reserving path. The
farm's `0x81DFA000` appears only as a *boundary value the heap passed through* — `low` reaches it
during the free unwind, and `high` descends through it (`0x81e00000, 0x81dff000, … 0x81dfa000,
0x81df9000`) — never as the base of a reservation.

So the root cause, stated with nothing inferred:

```text
the farm arena obtained its base from sub_000D9A10, a peek that advances nothing
  -> no reservation was ever made for those 10 MB
    -> the heap, correctly tracking only its own reservations, kept allocating in that range
      -> page grants landed on the arena's record array
        -> the dispatcher read free-list headers as record fields -> crash
```

The earlier framing — "the arena allocator handed the farm a span containing a live region" — was
almost right and slightly wrong. It did not hand the farm a span. **It handed the farm a pointer and
never told the heap the span was taken.** The overlap is not a bad placement; it is a missing
reservation.

### Correction: the reservation is attempted, and it fails — the failure is ignored

The previous section said the arena "never reserves". That was wrong: `sub_000DBA60` does more than
peek. After the peek it rounds the size and calls `sub_000D81B0` — the *reserving* entry — at
`recomp_0021.c:loc_000DBAA9`. Reading only the first half of the function produced the error.

Re-checking the boundary log against all five arenas, with the flag→end mapping (`flag != 0` peeks
low, `flag == 0` peeks high), **four of the five show a reservation jump on the correct end**:

```text
arena                flag   expected end   observed boundary jump
#0   1 MB  0x81388000  01    low            LOW  81388000 -> 81488000  (+0x100000)   OK
#1   1 MB  0x82610000  00    high           HIGH 82710000 -> 82610000  (-0x100000)   OK
#2  10 MB  0x81498000  01    low            LOW  81498000 -> 81e98000  (+0xA00000)   OK
#3   3 MB  0x81EF0000  00    high           HIGH 821f0000 -> 81ef0000  (-0x300000)   OK
#4  10 MB  0x81DFA000  01    low            (nothing)                                 FAIL
```

For the farm arena there is **no `+0xA00000` jump on low**, and `0x827FA000` — the end such a
reservation would have produced — **never appears as a boundary value anywhere in the run**.

And the reason is visible in the same log. The two boundaries converged on the farm arena's base from
opposite directions:

```text
idx  907   HIGH -> 0x81dfa000     (high descended 0x81e00000 -> ... -> 0x81dfa000 in 0x1000 steps)
idx 1168   LOW  -> 0x81dfa000     (low climbed to the same address)
```

**The heap was exhausted.** Low and high met at `0x81DFA000`. The farm's 10 MB reservation could not
be satisfied, `sub_000D99A0` returned failure — and `sub_000DBA60` **does not check it**:

```text
loc_000DBAA9:  ecx = edi;  call sub_000D81B0      # the reservation attempt
loc_000DBAB2:  eax = MEM32(esp + 0x14)            # return value never tested
               MEM32(eax)     = esi              # writes the peeked base anyway
               MEM32(eax + 8) = ebp
               MEM32(eax + 4) = ecx
               MEM32(eax + 0xC) = edi
```

So the corrected root cause is:

```text
the heap runs out of room: low and high converge at 0x81DFA000
  the farm arena's 10 MB reservation fails
    sub_000DBA60 ignores the failure and installs the peeked base anyway
      an arena is built on live, already-allocated memory
        the heap keeps allocating there -> headers land on the record array -> crash
```

That is a different and much more actionable bug than a missing reservation: **the question is why the
heap is exhausted**, not why a reservation is absent. Four arenas totalling 24 MB were allocated and
at least one 10 MB arena was returned to the heap by the free cascade, yet by the time the farm asks
for its 10 MB there is no room in a ~30 MB span.

### What is holding the heap at the moment of exhaustion

The boundary log is a complete allocation history, so the live set at convergence can be
reconstructed without another run: 1072 live blocks totalling **27.6 MB** in a ~30 MB span. The heap
was genuinely full.

One block dominates:

```text
0x81242000..0x81c1a000   10,080 KB (~9.8 MB)   still live at convergence
  #0 sub_000D99A0:2229        (advance low)
  #1 sub_000D81B0:15877       (reserving entry)
  #2 sub_000DBA60:9748        <-- the ARENA allocation path
  #3 sub_000DBAD0:9796        <-- the arena vtable slot
```

**A ~9.8 MB arena-path allocation is still resident at the moment the farm arena fails to reserve its
10 MB.** That is the shape of the problem: an arena-sized block from the same allocator, not released,
in a heap that only has room for about three of them.

Its size (`0x9D8000`) does not match any of the five arena sizes the constructor reported
(`0x100000, 0x100000, 0xA00000, 0x300000, 0xA00000`), so either it predates the constructor calls that
were captured, or the reservation is sized differently from the arena proper — `sub_000DBA60` reserves
`rounded_size + size`, which is larger than the arena's own extent.

This is the next thing to identify, and it is the most promising lead in the investigation: if that
block belongs to a phase that should already have been torn down, the heap exhaustion — and therefore
the whole crash — is a leak, not a capacity problem.

### Why the heap is exhausted: the farm group requests ~39 MB into a ~30 MB heap

`sub_000DBA60` is called **47 times per run, not 5** — it is a general sub-allocator with several
 callers (`sub_000DBAD0`, `sub_000DBC20`, `sub_000DBB80`, `sub_000DC830`), so "the arena path" was a
 misnomer. Logging the requested size (argument `+8`) for every call, grouped by context object, gives
 the actual demand:

```text
shell group   ctx 0025E3F0, first construction
  0x1D90  0x5BF10  0x4A48  0x1B62  0x2000  0x5000  0x5C000  0xC6900  0xA00000
  total ~ 11.6 MB

farm group    ctx 0025E3F0, second construction (same context object)
  0x52F50  0x4D7942  0x5CDEE  0x387205  0x41622  0xCEB07
  0x388000  0x774A0  0x4D8000  0x9D70AE  0xA00000
  total ~ 39.2 MB
```

The last two farm requests are the ones that matter, and they are adjacent:

```text
  #45  0x9D70AE   ~9.8 MB   <- the block found still live at convergence; rounds to 0x9D8000
  #46  0xA00000   10.0 MB   <- the farm arena itself, which FAILS
```

So the picture is complete and it is not a leak and not a missing reservation:

```text
the farm package group requests ~39 MB of sub-allocations
  the heap span is ~30 MB (probed free RAM minus the title's own 18 MB reservation)
    the 9.8 MB request succeeds and pushes the two boundaries together
      the farm arena's 10 MB request fails
        sub_000DBA60 ignores the failure and installs the peeked base anyway
          arena built on live memory -> headers on the record array -> crash
```

The shell group needed 11.6 MB and fitted comfortably. The farm needs 39.2 MB and cannot fit, so the
failure is a **capacity mismatch**, and the unchecked return value is what turns an out-of-memory
condition into memory corruption instead of a clean error.

Two independent things follow from that, and they are worth separating:

1. **The unchecked reservation failure is a real robustness bug** regardless of capacity — an OOM here
   silently corrupts memory rather than reporting. That is the defensible fix on our side.
2. **Why the farm needs 39 MB where the shell needed 11 MB** is the open question. Either the title
   really does need that much (and on hardware the heap is larger, or earlier blocks are freed sooner),
   or something in our run is holding the shell group's memory past its lifetime.

### The margin is ~3.7 MB — and it is not a leak

> **SUPERSEDED as a cause — see "Falsified: heap capacity is not the cause" below.** The ledger, the
> 3.7 MB margin and the heap arithmetic are all correct measurements. The inference that closing the
> margin would let the farm load was wrong: giving the title 17 MB more heap does not stop the crash.

Pairing every allocation with every free (instrumenting `sub_000DBA60` for requests and `sub_000D81D0`
for releases, `edx` being the freed size) gives a full ledger, and it rules the leak hypothesis out:

```text
total requested across the run:  79.0 MB
total freed   across the run:    64.5 MB
frees during the farm group:     14 releases totalling 30.3 MB
```

Memory is being released, and heavily. The tail of the ledger shows the release pattern is healthy —
blocks are handed back as they are consumed:

```text
  A 44  want  4960 KB   free 13056 KB
  A 45  want 10076 KB   free 13056 KB     <- succeeds
  A 46  want 10240 KB   free  6496 KB     << WONT FIT  (short by 3744 KB)
```

**The farm arena misses by about 3.7 MB.** That is a narrow margin, and it reframes the whole problem
from "the farm cannot possibly fit" to "the heap is ~4 MB too small".

The heap's size is fully determined, and the arithmetic closes exactly:

```text
free contiguous region      0x81000000 .. 0x84000000   = 48 MB
  title subtracts its own literal 0x1200000           = 18 MB
    heap span                                           = 30 MB   (matches measurement)
```

So there are exactly two ways to gain the missing 4 MB, and they are on different sides of the
emulation boundary:

1. **Make the free region start lower than `0x81000000`.** The first 16 MB of guest RAM
   (`0x80000000..0x81000000`) holds the title image plus our own runtime. If our loader or runtime
   reserves more there than a real Xbox's would, the contiguous region — and so the heap — is that
   much smaller. This is the faithful thing to check first.
2. **Increase total emulated RAM.** There is a `xbox_SetTotalRam()` but nothing calls it, and this
   changes the machine rather than fixing our use of it — a last resort, not a fix.

Option 1 is the next investigation, and it is a bounded one: inventory what occupies
`0x80000000..0x81000000` and how much of it is ours rather than the title's.

### The low reserve is not the lever — tested and falsified

The low 16 MB looked like the missing 4 MB. Grants below `0x81000000` only reach **`0x80A01000`**
(~10 MB, mostly video buffers at 2400 KB and 1200 KB plus the probe loop's own allocations), so
roughly 5 MB sits between there and the reserve — almost exactly the 3.7 MB the farm needs. And
`CONTIG_LOW_RESERVE_START/END` (15–16 MB) forces any request straddling that band entirely above
16 MB, which is why the title's probe always lands its heap at `0x81000000`.

Measured, with the reserve bypassed:

| configuration | flips | `arena exhausted` errors |
|---|---|---|
| bottom-up, reserve (baseline) | ~540–570 | 0 |
| **bottom-up, no reserve** | **393** | **524** |
| top-down, reserve | 573 | 10 |
| top-down, no reserve | 566 | 14 |

Removing the reserve in bottom-up mode is **dramatically worse** — 524 failures, which is precisely
the D3D visibility-report-page starvation the reserve was added to prevent. In top-down mode it
changes nothing material, and the crash still occurs at the same plateau.

So the trade-off the reserve encodes is real: on a console, top-down placement gives the title a high
heap *and* leaves the low 16 MB free for the GPU's 24-bit-offset report pages, so both needs are
satisfied at once. Our bottom-up mode cannot do both, and the reserve chooses the GPU. Neither
direction reclaims the farm's 3.7 MB.

**What this rules out:** the heap size is not being clipped by our placement policy. It is set by the
title's own arithmetic — a ~48 MB probed region minus its own hardcoded 18 MB — and closing a 3.7 MB
shortfall would require either more emulated RAM or changing that constant in guest code. Both change
the machine rather than fix our use of it.

Adds `DAH_CONTIG_LOG` (gated) to `xbox_ContiguousAllocEx`, which is what made the low-region
inventory possible.

### Falsified: heap capacity is not the cause

The capacity chain was measured correctly and the conclusion drawn from it was wrong. Tested directly.

The title's heap size comes from one instruction in `sub_000D8220` — `esi = eax - 0x1200000`, its own
18 MB reservation for kernel and graphics. Shrinking that constant in the generated code to 14 MB
should have given a ~34 MB heap, comfortably more than the 3.7 MB the farm was short.

Measured with `tools/gdb/print_heap_span.gdb`:

```text
baseline   heap 0x81000000..0x82DE0000   30 MB   crash at ~540-575 flips
experiment heap 0x81000000..0x83F00000   47 MB   crash at ~540 flips
```

**The heap grew by 17 MB — more than four times the shortfall — and the game still crashes at the same
plateau.** With the larger heap the run dies *earlier* in one trial (423 flips, before the farm group
begins allocating at all), so the extra memory changes where it fails, not that it fails.

The reservation failure at request #46 is therefore a **symptom, not the cause**. Everything measured
before it stands — the record array really is overwritten with allocator headers, the page allocator
really does hand out pages inside the arena's span — but the inference that the failed reservation is
what puts the arena in the wrong place is not supported. A larger heap gives the reservation room and
the crash persists.

This is recorded rather than quietly dropped because the chain to it was built entirely from
measurements; the error was the causal step, not the data.

### Runtime guest-code patching is inert in a static recompiler

The first attempt at this experiment poked the guest bytes at `0x000D8245` — found exactly where
predicted, verified in memory as `81 ee 00 00 0e 00` — and changed nothing. The heap span was
identical.

**The guest bytes are never executed.** The translator turned them into C at build time; the bytes sit
in guest memory as data. Patching them cannot affect behaviour, and — worse — the poke *looks*
successful: the write verifies, the run proceeds, and the result reads as a negative experimental
finding rather than an untested one.

Two consequences:

- Any experiment that changes guest *code* must edit the generated C in `src/recomp/gen/` (gitignored,
  rebuilt from the XBE by the translator) or the translator itself.
- `RECOMP_POKE`-style patching remains valid for guest *data* — flags, table values, save state — but
  not for instructions. Worth stating explicitly because the tooling does not distinguish them.

A related trap hit while building this: gdb's `find` command **prints** a match but does not assign it
to a convenience variable. An early version assumed it did, so the address variable kept its initial
value and the patch landed at the start of the search range, corrupting guest code at `0x10002` and
killing the run before a frame was drawn. `tools/gdb/poke_heap_reserve.gdb` now uses gdb Python,
which returns the address as a value.

### Probe defects that caused a false alarm

Worth recording because both looked like findings about the game:

- **Unsigned underflow inside the probe.** The `[BM]` window was `idx-4 .. idx+4`; at `idx = 0`
   the lower bound wrapped to `0xFFFFFFFC`, the probe read unmapped memory and killed the process
   *inside the probe*. The visible symptom was `[ALLOC]` collapsing from 172 grants to 1, which
   reads as "the carve stopped early" — a game behaviour — not "my probe segfaulted". Fixed by
   clamping the window.
- **Register clobber at a probe site.** The `[DESC]`/`[BM]` carve probe sits immediately before
   `MEM32(edx+0x14) = ebx` with `edx`/`ebx` live across it. A call there goes through the ABI and
   destroys caller-saved registers. The pre-existing `dah_alloc_probe` at the same site survives
   without saving, because the compiler happens to reload — which is not something a probe
   watching that exact write may rely on. All probes at that site now save and restore explicitly.

After both fixes, `ALLOC=172` and every observation in this section reproduces unchanged, so the
substantive findings above were not affected by the defects.

---

## 4e. Ground truth from xemu: the memory model was wrong, and fixing it does not fix the crash

A real Xbox was finally available for comparison: xemu 0.8.136 (Flathub) running the retail disc on a
Complex 4627 dev BIOS. The title boots and reaches the farm normally. Because the translator preserved
guest addresses, the same functions could be breakpointed at the same addresses, and QEMU's monitor
could read guest RAM without halting the title.

### The title's demand is identical on both sides

Full farm-group ledger, hardware (`tools/gdb/xemu_ledger.gdb`) versus our recompiler in **bottom-up**
mode, the historical default:

| want | ours, bottom-up | hardware |
|---|---|---|
| 331 KB | 11,388 KB free | 24,732 KB free |
| 4,958 KB | 11,056 KB | 24,400 KB |
| 3,612 KB | 5,724 KB | 19,068 KB |
| 4,960 KB | 13,056 KB | 26,400 KB |
| 10,076 KB | 13,056 KB | 26,400 KB |
| **10,240 KB** | **6,496 KB — FAILS** | **19,840 KB — succeeds** |

Every request matches to the byte, in the same order, from the same return addresses
(`000dbae6`, `000dbbc4`, `000dbc80`). The title is not asking for more on our side. It simply has 13 MB
less to work with, and the farm's arena does not fit.

### The cause was our placement direction, and top-down fixes it exactly

Bottom-up placement plus the 15–16 MB low reserve caps the largest contiguous block at
`0x81000000..0x84000000` = 48 MB, so the title's trial-allocation probe sizes its heap from 48 MB.
A real kernel allocates from the top, leaves low memory free, and yields 60 MB — a 42 MB heap instead
of 30 MB.

Measured in top-down mode (now the default, from the sdl3 port), the ledger matches hardware to
within ~36 KB on every single request:

| want | ours, top-down | hardware |
|---|---|---|
| 494 KB | 33,940 KB | 33,904 KB |
| 2,472 KB | 33,608 KB | 33,572 KB |
| 3,072 KB | 29,272 KB | 29,236 KB |
| 4,960 KB | 26,436 KB | 26,400 KB |
| 10,076 KB | 26,436 KB | 26,400 KB |
| **10,240 KB** | **19,876 KB — succeeds** | **19,840 KB — succeeds** |

`WONT FIT` count across the whole run: **0**. The reservation failure is gone.

### And the game still crashes

At the same plateau, ~568 flips, same core dump — with a memory ledger that now matches hardware
almost exactly and with the farm's arena successfully reserved.

So the reservation failure was a genuine defect of bottom-up placement, and the top-down port fixed
something real, but **it was never the cause of this crash.** The capacity chain is now closed on both
counts: bottom-up starved the heap (fixed), and that starvation was not what faulted (confirmed twice —
once by patching the title's reservation constant, once by matching hardware's geometry outright).

### What this leaves

The memory model is validated against ground truth, which makes it a usable baseline rather than a
suspect. The crash survives correct memory geometry, so the remaining candidates are the ones xemu can
also be asked about: GPU and APU behaviour, timing, and the record-array corruption itself, whose
origin is still not explained by capacity.

Adds `tools/monitor_poll.py` (reads guest RAM over the QEMU monitor at full speed; note `x/` is virtual
and `xp/` physical, and the XDK runs with the MMU on so only the virtual form matches gdb) and
`tools/gdb/xemu_ledger.gdb`. The earlier `xemu_drive_capture.gdb` read `ecx` for the size and `+0x24`
for the cursors; both were wrong and its numbers should not be trusted.

### Running xemu for this comparison

```sh
# Disc goes in the config, NOT on the command line: xemu builds its own QEMU argv and appends CLI
# args after it, so a CLI -cdrom is shadowed by its own empty cdrom drive -> "please insert an xbox disk".
#   [sys.files] dvd_path = '.../Destroy All Humans (USA).iso'      # NOT [frontpanel] disc (rejected)
# Settings are only written on a CLEAN exit. SIGTERM discards them, which is why the input device kept
# reverting. Quit via the monitor:  echo quit | (exec 3<>/dev/tcp/127.0.0.1/4444; cat >&3; cat <&3)
export WAYLAND_DISPLAY=wayland-1 XDG_RUNTIME_DIR=/run/user/1000
flatpak run app.xemu.xemu -s -S -monitor tcp::4444,server,nowait
```

## 4f. The crash, re-identified in top-down mode from an unperturbed core

The old fault analysis was all bottom-up, and gdb turned out to be unusable here: run under gdb the
recompiler dies in early init instead — twice, at two different sites (`sub_000B3CA1` in the XAPI
startup thread reading `MEM32(0x8001003C)`, and `sub_001E1831` inside `CMiniport_InitHardware`), never
rendering a frame. So gdb could not be the diff instrument.

What works: run normally with cores enabled and analyse afterwards. Fedora routes them to
systemd-coredump, so:

```sh
( ulimit -c unlimited; ./build/dah_recomp ... )      # crashes at ~574 flips, exit 139
coredumpctl list --no-pager | tail -1
coredumpctl dump <PID> --output=/var/tmp/cores/core.dah
gdb -batch -ex 'bt 12' ./build/dah_recomp /var/tmp/cores/core.dah
```

That gives the real site with zero perturbation:

```text
#4  sub_000CE770   recomp_0019.c:21924     <-- fault
#5  sub_000F30A0   recomp_0023.c:26196
#6  sub_000DE9F0   recomp_0021.c:18776     <-- the +0x1C cursor writer identified earlier
#7  sub_000DAEC0   recomp_0021.c:7458
#8  sub_0005A3C0   recomp_0007.c:28868
```

Same resource-dispatcher chain as bottom-up, so the top-down port changed addresses but not the bug —
further confirmation that memory geometry was not the cause.

### The fault is a wild write from a corrupt index

```c
loc_000CE7C3:
    MEM32(ecx + eax * 4 + 0x3404) = ebx;   /* faults */
```

with `eax = 0x8B000000`, `ecx = 0x27426C`, `ebx = 0xFFF9FE2C`. `eax` is used as a 32-bit array
subscript, so the target lands far outside the 64 MB RAM window.

What makes it interesting rather than just a wild pointer: `eax` is read from the guest stack
(`eax = MEM32(esp + 0x14)`), and the function *does* validate it — it compares against `0x100` and
against `0xFFFFFFFF` before use. `0x8B000000` passes both tests and then indexes wildly. So the
sentinel checks are not the guard we would want; the value is a slot index that is garbage in a way the
title does not expect.

That is the same phenomenon the bottom-up analysis found — record fields containing allocator headers
rather than records — now expressed as a concrete, reproducible bad subscript in the mode we actually
ship.

### Next comparison

xemu can be asked the same question directly: breakpoint `sub_000CE770` on hardware and dump the same
`[esp+0x14]` slot. If hardware holds a sane small index there, the diff is in whatever fills that
record, which is a much narrower question than "why does it crash".

**Done — hardware is clean.** `tools/gdb/xemu_slot.gdb` breaks on the faulting instruction and on the
function entry. Across the boot and a driven farm transition, hardware shows a textbook table walk:

```text
[SLOT] 39  idx=24  ecx=00270db0  ebx=81bbfe8c  target=00274214
[SLOT] 40  idx=25  ecx=00270db0  ebx=81bcc740  target=00274218
```

Indices 0..25, `ecx` constant at `0x00270db0`, targets walking `0x2741b4 → 0x274218`, and `ebx` holding
contiguous allocation pointers. So the instruction stores allocation handles into a table indexed by a
small counter. Ours had `idx = 0x8B000000`, which is outside the RAM window entirely — so the counter
itself is corrupt, not the table.

Callers seen on hardware: `0x000F7282` (27×), `0x000F2FB2` (7×), `0x000F0891` (6×).

### Blocker for the next step, and it is mechanical

To find where our garbage index comes from we need the guest stack at the fault — but the generated
code is built with optimisation, so the guest `esp` (a C local, not the host register) is not available
in the core dump. `info registers esp` returns the *host* stack pointer, and `print esp` returns nothing.

So the next step is a debug build of the generated code (`-O0`/`-g` for `src/recomp/gen/`), or a C probe
at `loc_000CE7C3` that logs `esp`, `[esp+0x14]` and the surrounding slots the way the other probes do.
The probe route is cheaper and consistent with everything else in this file.

Adds `tools/gdb/xemu_slot.gdb`.

## 4g. Correction: the fault is a wild READ of a handed-in pointer, not a bad subscript

Section 4f concluded "wild write from a corrupt subscript" from an optimised core dump. **That was
wrong**, and the cause of the error is worth recording because it applies to every optimised core in
this project: the values read with `info registers` were **host** registers. The translator keeps guest
registers in C locals, and the compiler shuffles them freely, so guest `eax` was sitting in host `edx`
and so on. The core showed `eax = 0x8B000000`, `edx = 0xAD6D08C1`; a C-level probe showed the guest
index was `0x2E` — perfectly sane — and the garbage was in `ebx`.

With probes reading the actual C locals (`dah_slot_probe`, `dah_f30a0_probe`), the real chain is:

```text
[SLOT] 51  idx=2D  ebx=826A2800   valid pointer
[SLOT] 52  idx=2E  ebx=AD6D08C1   GARBAGE          <-- last entry before the fault
         fault at recomp_0019.c:21929  ==  ecx = MEM32(ebx);
```

So the faulting instruction is `ecx = MEM32(ebx)` — a **read** of a pointer the function was handed,
not a write through a bad index. The subscript was never the problem.

### Where the garbage pointer comes from

`sub_000F30A0` builds the argument:

```asm
loc_000F30A0:
    eax = MEM32(esp + 4);
    ecx = MEM32(ecx + -24);      ; <-- the pointer argument
    PUSH32(esp, eax); PUSH32(esp, ecx);
    ecx = MEM32(0x2745B4);
    call sub_000CE770            ; return address 0x000F30B4
```

`dah_f30a0_probe` names the object and shows the field, only when the field is not a pointer into the
RAM window:

```text
[F30A0] obj=82F6E85C field(-24)=E6405A53  neighbours: (-20)=82F6E8E0 (-16)=00000000 (-12)=00000007
[F30A0] obj=82F7A4EC field(-24)=D8CA8A2C  neighbours: (-20)=82F7A570 (-16)=00000000 (-12)=00000007
[F30A0] obj=82F7FB4C field(-24)=01498EB7  neighbours: (-20)=82F7FBD0 (-16)=00000000 (-12)=00000007
```

Three different objects, same shape: the field at `obj-24` is random-looking, while `obj-20` holds a
sane self-relative pointer (`obj+0x84`) and the following fields are small integers. So a specific
field is garbage in our run where hardware has a valid pointer.

### Also notable

The farm-path caller `0x000F30B4` (inside `sub_000F30A0`) **never appears among hardware's callers** in
the captured window — hardware reached `sub_000CE770` only from `0x000F7282`, `0x000F2FB2`, `0x000F0891`.
So this is not only a bad value, it may be a call site hardware does not take at all. That is the next
thing to check on xemu, and it is a sharper question than anything earlier in this document.

### Explicitly not yet explained

A tempting reading is "uninitialised memory — our allocator does not zero what it hands out". Checked:
there is no `ZERO_MEMORY` handling in the contiguous path, but the real kernel only zeroes on request
(`bZeroMemory`), and reused pool memory is dirty on hardware too. So this is **not** established, and
after two wrong causal theories in this file it is recorded as a hypothesis to test, not a conclusion.

Adds `dah_slot_probe` and `dah_f30a0_probe` to `recomp_manual.c` (call sites reverted; bodies kept for
re-insertion).

## 4h. Correction to 4g: that field is NOT corrupt — hardware holds the same values

4g claimed "a specific field is garbage in our run where hardware has a valid pointer". **Wrong**, and
falsified directly: `tools/gdb/xemu_f30a0.gdb` breaks on `sub_000F30A0` on hardware and dumps the same
field with the same rule.

```text
hardware:  obj=82f7785c  f(-24)=e6405a53  caller=000debf4  (-20)=82f778e0  (-16)=0  (-12)=7
ours:      obj=82F6E85C  f(-24)=E6405A53  (-20)=82F6E8E0   (-16)=0  (-12)=7
```

All nine hardware hits were flagged by the same "not a pointer into the RAM window" filter, and
`e6405a53`, `d8ca8a2c`, `01498eb7` appear on **both** sides, from the same caller `0x000DEBF4`. So the
field is ordinary data — a hash or tagged value, most likely — and the filter was the wrong test, not a
detection.

### What that leaves, stated precisely

The value is normal on both sides. The difference is that **our run dereferences it and hardware does
not.** Looking back at the code, the path to the fault is guarded:

```asm
    edx = MEM32(ecx + eax * 4 + 0x3404);
    if (CMP_NE(edx, 0)) goto loc_000CE826;   ; table[idx] already filled -> skip, never touch ebx
loc_000CE7C3:
    MEM32(ecx + eax * 4 + 0x3404) = ebx;
    ecx = MEM32(ebx);                        ; <-- our fault
```

So `ebx` is only dereferenced when `table[idx] == 0`. Hardware walked indices 0..25; ours reached
`idx = 0x2E` (46). The live question is now: **why does our run reach an index whose table slot is still
zero, when hardware's walk never does?** That is a control-flow / table-population difference, not a
memory-corruption one.

### Meta, because it matters for how the rest of this file is read

This is the third causal theory in this document that measurement has killed: heap capacity, the corrupt
subscript, and the corrupt field. Each was built from real measurements and each failed on the causal
step — usually by treating a value that looked wrong as a value that *was* wrong, without a reference
for what correct looks like. The xemu comparison is what caught the last two, and it should be treated
as mandatory before any future theory here is written down as a finding.

## 4i. The difference is ordering, not values — hardware fills the slot first

With the walk captured uncapped through the farm (`tools/gdb/xemu_walk_full.gdb`, both arms of the guard
broken on), hardware and ours agree on the index and disagree on what happens there.

```text
hardware:  EMPTY  idx=46  ebx=826bf330   valid pointer
ours:      EMPTY  idx=46  ebx=AD6D08C1   tagged value -> fault
```

Both sides take the EMPTY arm at idx 46, so the index is not the difference. Across all 63 EMPTY hits on
hardware, **every `ebx` was a pointer inside the RAM window — zero exceptions** — and hardware walked to
idx 53, further than our 46. So hardware is not avoiding this index; it is arriving with a different
argument.

### The ordering, visible directly

```text
[WALK] 53 EMPTY  idx=46  ebx=826bf330     <- a valid-pointer caller fills slot 46
[WALK] 63 FILLED idx=46  ecx=826c11dc     <- the F30A0 call arrives later, finds it FILLED, skips
```

On hardware the slot is populated *before* `sub_000F30A0` calls in, so the guard sends it down the skip
arm and its tagged-value argument is never dereferenced. In our run the order is reversed: the
`sub_000F30A0` call arrives while slot 46 is still EMPTY, takes the arm that dereferences its argument,
and faults — because that argument is a tagged value that was never meant to be dereferenced.

That reconciles everything that looked contradictory earlier: the field at `obj-24` is genuinely a
tagged value on both sides (4h), and it is genuinely never dereferenced on hardware — not because the
value differs, but because the guard skips it there.

### So the question is now about scheduling

Same code, same values, different order. The title is multithreaded, and the ordering of "table slot
filled" versus "`sub_000F30A0` calls in" is exactly the kind of thing thread interleaving decides. That
makes the next question: **what determines that order, and is our thread model or timing letting the
`sub_000F30A0` call win a race that hardware loses?**

Worth checking, in rough order of cost:

1. Whether the fill and the `sub_000F30A0` call happen on different threads in our run (the recompiler's
   thread mapping), and whether hardware's ordering is enforced by a lock we are not reproducing.
2. Whether the fill is driven by something that is slower on our side — an I/O or streaming completion,
   given the fills carry contiguous allocation pointers.
3. Whether a `Sleep`/yield difference changes the interleaving.

## 4j. Correction to 4i: it is not ordering — same arm, same caller, same index; only the value differs

4i concluded the difference was ordering, based on hardware showing `EMPTY idx=46` then later
`FILLED idx=46`. That reading was wrong: the walk capture did not record **which caller** took each arm,
and the two events were not causally linked. With callers logged
(`tools/gdb/xemu_walk_full.gdb`, return address read at `[esp+0x10]`), hardware takes the EMPTY arm at
idx 46 **from the same call site we do**:

```text
hardware EMPTY from 000f30b4:        ours (SLOT probe):
  idx=44  ebx=826ab800                 idx=44  ebx=826A2800
  idx=45  ebx=826b7f50                 idx=45  ebx=826A2800   <- same value twice
  idx=46  ebx=826bf330                 idx=46  ebx=AD6D08C1   <- fault
  idx=47  ebx=826c172c
  idx=48  ebx=826c4140
  idx=49  ebx=826c44ac
```

So there is no race and no divergent call site. Same function, same index, same arm of the guard. The
only difference is the argument.

And the shape of that difference is informative: hardware's values are **distinct and ascending** — a
sequence of separate allocations, `826ab800 → 826b7f50 → 826bf330 → 826c172c → 826c4140 → 826c44ac`.
Ours repeats one value (`826A2800` at both idx 44 and 45) and then yields a tagged value. So the object
whose `-24` field supplies this argument is not being advanced the way hardware's is.

### Also correcting 4h

4h used nine `sub_000F30A0` hits taken during **boot** to conclude the `obj-24` field was never a
pointer. Those nine came from caller `0x000DEBF4` on a boot path. The farm-path calls are a different
population and on hardware they do carry valid pointers. Both 4h and 4i over-generalised from a sample
that did not cover the failing path — the recurring failure mode in this file.

### The question, restated for the fourth time, now with matched samples

For the farm-path `sub_000F30A0` calls, what fills the object's `-24` field, and why does our run hold
a stale/duplicated value where hardware holds a fresh allocation pointer each time?

To answer it, capture on both sides at `sub_000F30A0` entry: the object pointer, the `-24` field, and a
sequence number, restricted to the farm window. Then diff the object, not the field in isolation.

## 4k. The divergence is deterministic — races and timing are ruled out

Ran the game twice with the slot probe active and diffed the logs.

```text
run1: flips=576  slot lines=53
run2: flips=569  slot lines=53
[diff of the 53 slot lines]: IDENTICAL
```

Byte-identical, including the garbage: both runs end

```text
[SLOT] 51 idx=2D ebx=826A2800
[SLOT] 52 idx=2E ebx=AD6D08C1   <- same value, both runs
```

Flip counts differed (576 vs 569), so wall-clock timing genuinely varies between runs — the sequence is
not merely replayed at a different speed, it is the same sequence computed the same way.

### What that eliminates

**Thread races and timing-dependent interleaving are out.** A race would move the divergence point
between runs; it did not move at all. This retroactively kills the framing of 4i (which was already
wrong for a different reason, see 4j) and it also weakens the broader "multithreaded title, we lose a
race" family of explanations that had not yet been tested.

### What it does NOT establish

Determinism is not the same as "translation bug". Deterministic causes still on the list:

1. A mis-emitted instruction or wrong struct offset in the translator — no marker is left, so grep cannot
   rule it out, and only 11 instructions in the whole binary are marked `RECOMP_UNIMPL` (all privileged
   stubs at `0x000B3DA4`/`0x000B6D64`, none on this path), so nothing was *dropped*.
2. A deterministic difference in an emulated input — file/stream read, a syscall return, a value the
   title reads from emulated hardware.
3. A deterministic state difference earlier in the run that propagates here.

### Why this makes the remaining work tractable

A deterministic divergence means an **instruction-level trace diff will actually converge**: single-step
both sides over the same window and the first differing state is the answer, with no need to average over
runs or reproduce a race. That is the expensive instrument we have been avoiding, and it is now the right
one rather than a coin flip.

## 4l. We take the whole path 3 times where hardware takes it 9–17 — this is not a bad value

Logging **every** `sub_000F30A0` call rather than only the anomalous ones changes the shape of the
problem entirely.

```text
ours:      3 calls,  every one from caller 0x000DEBF4
hardware:  9 calls in one captured session, 17 implied by the walk capture in another,
           also every one from caller 0x000DEBF4
```

Same caller, wildly different count. The three calls we do make account exactly for the three EMPTY
entries at idx 44/45/46 seen earlier — so nothing is hidden, we simply **do not go around this loop often
enough**.

That inverts the framing used since 4f. There is no corrupt value to explain; there is a producer that
runs three times where it should run a dozen-plus. The tagged value at `obj-24` is what the field
contains when the object has not been filled — which is exactly what you would expect from a path that
was entered before its inputs arrived, or that stopped early.

### What to chase now

One level up: the function containing call site `0x000DEBF4`. On hardware it drives a dozen-plus
iterations; in our run three. Candidate explanations, all checkable by counting at that call site:

1. A loop whose trip count depends on a count read from a header, directory, or stream — we would be
   seeing a smaller count.
2. A callback/registration list that is shorter in our run because fewer items were registered earlier.
3. An early exit: a branch taken on the third iteration that hardware does not take.

(3) is the most likely and the cheapest to confirm — if the third call is followed by the caller
returning rather than looping, that is an early exit and the next question is the branch condition.

### Method note

Every prior theory in this file examined the *value* at the divergence point. The count was visible the
whole time and nobody counted. Logging the full sequence rather than a filtered anomaly is the
cheapest instrument in this toolkit and produced the first structural finding of the investigation.

## 4m. Two dead ends, recorded so they are not retried

### The `contentmeta.xbx` thread — abandoned as speculative

`tools/gdb/xemu_hw_open.py` breaks on the kernel routine behind the title's import slot `0x225A9C`
(resolves to `0x8001694D` on hardware) and tries to decode `OBJECT_ATTRIBUTES` names from the stack.
It never matched a name. Two hazards found on the way, both worth remembering:

- the import table is **not populated at attach time** — the slot reads 0 until the XBE is resident, so
  the target address must be read from a breakpoint inside the title, not at connection time;
- **deleting a breakpoint from inside its own `stop()` callback segfaults gdb** — a fatal internal SIGSEGV,
  not a Python exception. Guard with a flag instead.

The thread was speculative to begin with: on a dev kit with no LIVE content, that open fails normally,
so our `ERROR_PATH_NOT_FOUND` is very likely ordinary. Not pursued further.

### The list-count probe — premise only partly true

`dah_count_probe` at guest `0x000DEBB7` assumes `eax` is the list and `MEM32(eax)` the element count.
Our run produced counts of 1 and 2 mostly, but also `6`, `7`, `18`, `897` and **`61072`**. A list of
61072 elements is not plausible, so the label is reached with `eax` holding something that is not a
list. Any conclusion drawn from this probe without separating those cases would be another 4h/4i-class
over-generalisation, so it is left as-is and uninterpreted.

### Where that leaves the investigation

The solid results are unchanged and negative in useful ways: memory geometry matches hardware; the
divergence is deterministic; no dropped instructions; no stubbed kernel thunks; the fault is a legitimate
tagged value dereferenced because a guard took the other branch. What is **not** established is why our
run reaches that state, and four attempts to answer that have each been overturned.

## 4n. Independent audit: the live theory is contradicted by our own logs

An `evidence-auditor` subagent on a different model (`local/deepseek-flash`) was given this document and
the raw capture files, with instructions to judge only whether conclusions follow from evidence. Its
verdict, and the two points verified by hand afterwards:

### The central defect: the `ebx = MEM32(obj-24)` identity was never verified, and is false

Sections 4g through 4l all assume the faulting `ebx` is the `-24` field read by `sub_000F30A0`. The two
probes disagree:

```text
F30A0 probe, field values:            E6405A53   D8CA8A2C   01498EB7
values actually passed at calls from
0x000F30B4 (SLOT probe, [esp+0x18]):  826A2800   826A2800   AD6D08C1
```

**No value matches.** Either the `sub_000F30A0` probe is missing calls (its entry breakpoint does not see
every arrival), or the field is simply not the argument. Both possibilities destroy the chain of reasoning
built on it. The audit's phrasing is fair: whoever writes the next theory must show the register carrying
the faulting value, on both sides, before naming a field.

This also means §4l's "producer runs 3 times instead of 9–17" cannot be trusted — the 3 came from the
same probe that demonstrably does not see every call.

### A real signal that was never examined

Our own run log contains, in plain sight:

```text
[icall-feedback] analysis/icall_sites.dump: 1240 sites, 12 saturated; guarded arms hit=19521 missed=19
```

Twelve **saturated indirect-call sites** and nineteen **missed guarded arms** are exactly the translator
control-flow anomaly class that the `RECOMP_UNIMPL` count cannot see — so "no instructions were dropped"
was overstated, and this is the first concrete, unexamined evidence bearing on the bad-translation
hypothesis. It should be looked at before anything else.

### Other corrections owed by this document

- **§4d arithmetic is wrong.** `0x8207C000 − 0x81DFA000 = 0x282000` = 642 pages, not 130; from the first
  base `0x81E98000` it is 484. The "matches a blind bump" argument does not survive its own numbers.
- **§1 still asserts things later sections falsified**: the double-booked record array as the cause of the
  fault (4e/4g show the fault is a read, elsewhere, and survives matched geometry); "no RAM value reaches
  the title" (4e shows the trial-allocation probe sizes the heap from 48 MB); `sub_0019F390` "runs only
  twice" (4d reports 32 writes from it).
- **"Memory geometry matches hardware" is weaker than stated**: six ledger rows per table, the two tables
  covering different rows, one run per side, an unexplained constant ~36 KB residual, and it compares
  free-space bookkeeping rather than placement. No hardware arena address was ever compared with ours.
- **§4h's scope was overstated**: the three shared tagged values are real, but the value actually
  dereferenced, `AD6D08C1`, appears in no hardware capture. Calling it "legitimate" was an extrapolation.
- **§4c's "nothing else changed"** is falsified by its own flip column (570 vs 561).

### What survives

The negative results: capacity was not the cause; the reservation bug was real but not the cause; the
fault is a read of a bad pointer; the slot sequence is reproducible run to run. The audit's summary is
that nearly every *positive* causal statement still on the page fails, and the current live theory is a
fifth instance of the exact error this file names — promoting the odd-looking number to cause without
checking it is the value being dereferenced.

## 4o. The icall-feedback lead was a dead end — checked before it became a theory

The audit flagged `12 saturated` and `missed=19` as the first concrete evidence for the bad-translation
hypothesis. Reading the mechanism showed it is telemetry, not correctness:

- `saturated` means a site reached more than `SITE_MAX` (6) distinct targets. The source comment is
  explicit: *"which the lifter reads as 'do not guard this one'"* — it is an optimization hint consumed
  by the **next** build, not a runtime failure.
- `RECOMP_ICALL_GUARD_HIT()` / `MISS()` expand to `((void)g_icall_guard_hits++)` — pure counters with no
  control-flow effect.
- `RECOMP_ICALL_SAFE_AT` performs a real lookup chain (`recomp_lookup_manual` → `recomp_lookup` →
  `recomp_lookup_kernel`) and calls whatever it resolves, so a guard miss falls back to a correct
  dynamic dispatch rather than a wrong one.
- `icall_targets.dump` reports **927 resolved, 0 unresolved targets**.

So this *narrows* the translation hypothesis rather than supporting it: every indirect call observed in
this run resolved to lifted code. What it does **not** exclude is a function that was lifted but lifted
*incorrectly* — a wrong arithmetic op or struct offset leaves no trace in any of these counters.

Recorded so nobody spends another pass on `saturated`.

## 4p. The argument chain, verified end to end — and the audit's objection was correct

The audit's central objection was that `ebx = MEM32(obj-24)` was never verified. Paired probes with a
shared sequence counter settled it in one run:

```text
[F30A0] obj=82F6E85C f(-24)=E6405A53
[CE770] ret=000F30B4 arg1=E6405A53  arg2=826A2800
```

The field is **arg1**, not arg2. `sub_000F30A0` pushes `eax` then `ecx`, so `ecx` lands nearer the return
address. Sections 4g–4l were built on the wrong argument, exactly as the audit said.

`ebx = MEM32(esp + 0x10)` after `PUSH ecx; PUSH ebx` does resolve to arg2, so the callee side was right;
the error was identifying arg2 with the `-24` field.

### Where arg2 actually comes from

`loc_000DEBE9`, not the loop arithmetic:

```c
eax = MEM32(eax + 0xC);
eax = MEM32(eax + 0xC);          // double pointer chase -> an offset
...
eax = eax + MEM32(esi + 0x14);   // plus a base
PUSH32(esp, eax);                // becomes F30A0's incoming value -> CE770's arg2 -> ebx
```

So the faulting value is `MEM32(MEM32(rec+0xC)+0xC) + MEM32(esi+0x14)` — a double dereference plus a
base, which is the record chain §1 and §4c were about.

### What that rules in and out

- The loop's own record addresses are **all valid**: 51 of 51 inside the RAM window, and `AD6D08C1`
  appears as none of them. So the garbage is **not** a bad index or a bad table base — it comes from the
  double dereference reading something that was never written.
- `dah_rec_fix()` sits on this path but is gated on `DAH_FIXENTRY` and returns its argument unchanged by
  default. Inert; not the cause.
- This path already carries three probes from an earlier session (`dah_rec_addr_probe`, `dah_rec_fix`,
  `dah_rec_probe`) targeting `0x8207C800`. The record-array story in §1 was never as dead as §4e made it
  look — the faulting value is computed by that chain, even if §1's causal sentence about it was wrong.

### Next question, stated narrowly

What should `MEM32(MEM32(rec+0xC)+0xC)` hold, and who writes it? On hardware the sum lands on a valid
record; in our run the chase yields a value that, plus the base, is `0xAD6D08C1`. That is a specific
field at a specific offset with a specific producer — not a mystery value.

## 4q. The record's `+0xC` field holds a raw offset where hardware holds a pointer

A probe at `loc_000DEBE9` logging the chase `a = *(rec+0xC)`, `b = *(a+0xC)`, `base = *(esi+0x14)` lands
exactly on the faulting value:

```text
[CHASE] 28 rec=816F6FCC a=00013B30 b=2B02E0C1 base=826A2800 sum=AD6D08C1  << WILD
```

`AD6D08C1` is the value `sub_000CE770` dereferences and dies on. The chain is now fully accounted for.

### The actual defect

`a` — the result of the first dereference — is **not a pointer**. Every value seen at that position is a
small, evenly spaced number:

```text
00000000  00000580  00000700  00000880  00000A00  00000B80  00000D00  00000E80  00001000  00001580 ...
```

Those are **offsets**. The code then dereferences `a + 0xC`, which reads low guest memory and returns
noise. So the field at `rec+0xC` contains an unresolved offset in our run, and the code expects a
resolved pointer.

The arithmetic supports it: `base + offset = 0x826A2800 + 0x13B30 = 0x826B6330`, and hardware's value at
the same index was `0x826BF330` — same block, same shape. Had the offset been resolved to a pointer the
way hardware's is, the result would have landed in the same neighbourhood.

### What this rehabilitates

§1's record-array story was not wrong in kind — the record fields really are unresolved. What was wrong
was §1's causal sentence ("the memset fault follows from that"): the fault is a read, elsewhere, and the
mechanism is an unresolved offset rather than a double-booking per se. §4e showed the crash survives
matched geometry, which was read as killing the record theory; it kills only that causal phrasing.

### Next question, narrow and checkable

On hardware, at the same label, what does `*(rec+0xC)` hold? If it is a pointer, then the divergence is
a **fixup pass that our run does not perform (or performs too late)** — a patch-up step that converts
stored offsets into addresses. That is a concrete, findable piece of title code, and it is the first
question in this investigation whose answer is a specific routine rather than a category.

## 4r. RESOLVED — a spurious second dereference in the lifted code caused the crash

Disassembling the real guest bytes settles it. `game_files/default.xbe`, `.text` is `VA 0x11000 -> raw
0x1000`, so guest `0xDEBE9` is file offset `0xCEBE9`:

```asm
mov eax, [eax+0xc]        ; one dereference -> a stored OFFSET
add eax, [esi+0x14]       ; ADD the base -- not a dereference
mov edx, [ecx]
push eax
call [edx]
```

The lifted C carried **two** `eax = MEM32(eax + 0xC);` lines. The second one turned the stored offset
into a pointer and dereferenced low guest memory, producing the noise that, plus the base, became
`0xAD6D08C1`. Removing the duplicate gives the intended `offset + base`.

**Result: no crash, and the ~570-flip plateau that had held for the entire investigation is gone.**

Two claims I made here at the time and both were wrong, recorded so nobody re-derives them:

- *"777 flips"* was a **truncated reading**. That run was interrupted mid-flight; the same log later
  showed 2896 flips. The clean lift did not buy a 4x improvement over the probe-laden tree -- both reach
  roughly 2900.
- *"through the farm"* was not established. The `d:\blocks\sites\farm\*.pkg` opens happen in the old
  ~570-flip runs too; they were never new. What changed is that the run no longer dies there.

What is actually established: the fault is gone, and runs now continue to the end of the measurement
window (~2900 flips at ~0.84 fps on the CPU rasterizer) instead of stopping at ~570. Whether that 2900
is a hang or simply the time limit is a separate question -- see 4u.

### What this means for everything above

Sections 4c through 4q were investigating a self-inflicted wound. That explains the pattern that made
this bug so stubborn: every theory was built on measurements that were *accurate* — the offsets really
were offsets, the geometry really did match, the divergence really was deterministic — but they were
measurements of a defect we had written ourselves into the lifted code. No amount of hardware comparison
could find it, because hardware was running the correct instruction all along.

The one durable methodological lesson: the disassembly of the original binary was available the whole
time (`game_files/default.xbe` plus `objdump`), and it takes seconds. Every theory in this file compared
our behaviour against hardware's *behaviour*. Nobody compared our lifted code against the *original
instruction*, which is the only check that can catch a bad lift.

### Follow-ups this creates

1. **`src/recomp/gen/` is gitignored.** The fix lives only in a generated file and will be lost on the
   next lift. Determine where the duplicate came from — a hand edit, or the translator emitting two
   statements for one instruction — and fix it at that source.
2. **Audit the lifted code for other unmarked hand edits.** There are roughly seventy `THROWAWAY` probe
   sites from earlier sessions, and the line that caused this had no marker at all, so marker-based
   searching is not sufficient. A diff against a freshly lifted tree is the only reliable check.
3. **The probes are now stale.** `dah_chase_probe` in particular models the two-dereference chain that no
   longer exists and now reports 58/60 "wild" — an artifact of the probe, not the program. Remove them.

### Follow-up 1 answered: the reference lift is correct, so this was our corruption

`references/Destroy-All-Humans-2005-Static-Recompilation/work/dah-recomp/src/recomp/gen/recomp_0010.c`
(that tree splits files differently; this region is in `recomp_0010.c`, not `recomp_0021.c`) contains:

```c
    eax = MEM32(eax + 0xC);
    eax = eax + MEM32(esi + 0x14);
```

One dereference, then the addition — exactly what the disassembly says. So the translator never emitted a
duplicate; the second line was introduced into **our** tree, almost certainly an earlier session's
speculative "fix" that was never reverted. It carried no `THROWAWAY` marker, which is why marker-based
cleanup never caught it.

That makes follow-up 2 concrete and cheap rather than open-ended: the reference tree is an independent
lift of the same title, so **diffing our `src/recomp/gen/` against it will surface every other hand
edit we have accumulated**. Two caveats for whoever does it — the file splits differ between the trees,
and the reference tree has its own hand edits (guarded `getenv("DAH_PAIR_TRACE")` debug blocks), so the
diff needs to be per-function and expect some noise.

## 4s. Origin established: the lift is clean, so the corruption was ours — and regenerating is safe

The fresh lift is the control that answers how the corrupt code got there.

**Inputs were identical.** `third_party/xboxrecomp/tools/disasm/output/{functions,labels,strings}.json`
are untouched since Nov 28 — the same artifacts that produced our tree. Re-running
`python -m tools.recomp game_files/default.xbe --all --split 250 --gen-dir /var/tmp/gen_fresh`
(53 files, 56 MB, same split) produced, at the same address in the same file:

```c
loc_000DEBE9: ;
    eax = MEM32(eax + 0xC);
    eax = eax + MEM32(esi + 0x14);      // one dereference, then the add -- correct
```

**The translator never emitted the duplicate.** It was hand-inserted into our tree, and the fresh lift
reproduces the correct code from the same inputs.

### The Ghidra-combining step is exonerated too

The pipeline (`scripts/rerun_with_seeds.sh`) is six steps, and steps 1-5 are the "combining": disasm ->
`func_id` -> `abi_analysis` -> `merge_names.py` applying Ghidra XBE-profile names ->
`rename_libc_collisions.py`. All of that writes into `disasm/output/functions.json`. **Nothing in the
pipeline writes into `src/recomp/gen/` after step 6** — the only other script naming `--gen-dir` is
`tools/fusion/lifter_diff.py`, and it opens files read-only.

So the combining feeds the lift rather than post-processing it, and the control already covers it: the
fresh lift read the same `functions.json` (Nov 28 21:16, i.e. *after* names and libc-renames were
applied; `functions.json.bak` at 16:37 is the pre-naming copy). The function metadata both lifts saw is
byte-identical — same `Original: 0x000DE9F0 - 0x000DEC74 (644 bytes, 214 insns)`, same `CC: cdecl, 0
params`, same `Frame: fpo_leaf` — yet the outputs differ by exactly the hand-inserted line. Identical
combined input, different output, and the difference is ours.

The exact step-6 command is `tools.recomp "$XBE" --all --split 250 --gen-dir ... --game-name dah`; the
control run omitted only `--game-name`, which accounts for the 2-line banner difference in every file.

### Full diff of our tree against a clean lift

Snapshot first (`/var/tmp/gen_working_snapshot`, md5-verified) — `gen/` is gitignored, so that snapshot
was the only copy of a working tree. Diffing it against `/var/tmp/gen_fresh` classifies every difference:

| bucket | what | risk |
|---|---|---|
| banner | `--game-name` differs (`dah` vs `Destroy All Humans!`), 2 lines per file | none |
| probes | ~70 `THROWAWAY` sites, plus save/restore scaffolding (`_sv_eax` …) | marked; scaffolding can itself corrupt live registers — one comment records a probe cutting `[ALLOC]` from 172 grants to 1 |
| diagnostic | one early-return in `recomp_0020.c` gated on `dah_skip_bad()` | marked; env-gated on `DAH_SKIPBAD`, inert by default |
| **unmarked corruption** | the duplicate `eax = MEM32(eax + 0xC);` at `0xDEBE9` | **was the crash**; no marker, no comment |

That is the whole list. Nothing else in the lifted code differs from a clean lift.

### So: yes, regenerate — and it is now demonstrably safe

A clean lift plus a curated re-application of only the edits we actually want is strictly better than the
current tree, because the only *load-bearing* difference in the whole 56 MB was the bug. Two guards worth
adding so this cannot recur:

1. **`gen/` needs a manifest.** A checksum file committed alongside it, or a CI step that re-lifts to a
   scratch dir and diffs. Any unmarked edit then fails loudly instead of costing five theories.
2. **Never hand-edit `src/recomp/gen/` without a marker.** The rule that would have prevented this had it
   existed; the duplicate had none, which is why every cleanup pass walked straight past it.

## 4t. The full pipeline re-run reproduces the baseline byte-for-byte

`scripts/rerun_with_seeds.sh analysis/seeds_none.json` was run end to end — disasm (with the
extra-sections convergence loop), `func_id`, `abi_analysis`, the Ghidra name merge, the libc-collision
renames, and the recompile into `src/recomp/gen/`. Result: **`git diff src/recomp/gen/` is empty.**

That is the reproducibility result, and the evidence is the mtimes rather than the diff. Every file kept
its old mtime — `recomp_funcs.h` still reads 2026-11-28 21:16 — because `translator.py:192`
`write_if_changed()` only writes when the bytes differ. A no-op re-run and a byte-identical re-run look
the same in a diff; they look very different in mtimes, and the tool's own docstring explains why it
compares first (an mtime bump forces the compiler to redo the whole 365 MB at /O2). So the untouched
mtimes mean the translator ran, produced identical output, and declined to rewrite.

Independent confirmation: `tools/verify_lift.sh` re-lifted from the *new* `functions.json` (rewritten
08:18) and reported 55/55 identical to the committed baseline.

Two notes for whoever runs this next:

- **`seeds_none.json` is the current seed** (superseded 2026-12-09 by `seeds_crt_dispatch.json`, see
  `docs/HANDOFF.md` section 10). `seeds_all`, `seeds_d3d` and `seeds_tailjmp` are documented
  as obsolete workarounds in `docs/posix-nv2a-port.md`; the empty seed list matches the timestamp on the
  `functions.json` the pipeline had been using.
- **The script took a seed path relative to `$TOOL_DIR`, not the caller's cwd**, so the documented usage
  (`from anywhere`) failed with a bare "No such file or directory" in a log nobody watches. Fixed to
  resolve against the caller's cwd and fail with a clear message.

Because `gen/` is byte-identical, the binary is unchanged and the 2903-flip result stands — no re-run of
the game was needed to conclude that.

## 4u. Verified: NEW GAME reaches and renders the first mission

A 1800-second run on the clean baseline, CPU rasterizer:

- **11,611 flips**, climbing linearly the whole time (6141 → 7094 → 8044 → 8988 → 9926 → 10863), so the
  ~2900 seen earlier was purely the 400-second measurement window, not a hang.
- **Zero fatal signals.** The `[CRASH] signal N ... fault addr 0xFD...` lines are MMIO-window accesses the
  emulator attributes and resumes from — the same class that appeared before the fix, just with more
  distinct addresses as more of the title runs.

Frame dumps settle the question the logs could not. The final frame shows the farm level rendered: the
protagonist standing in the field at dusk, barn and trees in the background, the tractor-beam column and
the mothership. All **178 dumped frames are distinct**, and the character's pose changes between them, so
the world is animating rather than frozen. No input is being supplied, so the character simply stands
there — which is the expected result for an unattended run.

That is the original goal: NEW GAME now reaches the first mission instead of faulting on the way in.

Evidence, committed so it survives the tmpfs the run wrote it to:

- `evidence/farm_first_mission.png` — final frame of the 1800s run.
- `evidence/farm_first_mission_earlier.png` — frame 150, same scene with a different character pose,
  which is what distinguishes an animating world from a frozen one.

## 5. Open questions

> These are open questions about the **title's allocator model**, which is a real and interesting
> double-booking. They are no longer open questions about *the crash* -- that was resolved in 4r and had
> nothing to do with any of this. Worth keeping, but they should not be read as blocking progress.

1. **Why is A constructed twice?** *Partly answered — see "Incidental: what the five arena
   constructions are keyed on".* The two constructions are driven by the same context object
   (`0025EA00`), and the constructions key on package paths (`...\shell\...`,
   `...\shell\main\farm\...`), which supports the level-loader-pass reading and rules out a reset or
   an abandoned attempt. Still open: why the loader needs a fresh 10 MB arena for the farm rather
   than reusing the shell's.
2. **Where does the base come from?** It is always `bitmap + 0x800`; the bitmap page itself is
   granted by the title's allocator. Who asks for 10 MB has not been found — the `[CTOR]` stacks
   are identical at the top for every construction, so the difference is deeper in the frame.
3. **Does the overlap reproduce on hardware?** **Answered — yes, see §4c.** Flipping our contiguous
   pool to top-down (the console's direction) moved every arena by exactly `+0x1200000` and
   reproduced the overlap, the fatal loop instance and the crash. The double-booking is inherent
   title behaviour; our pool direction only moves the addresses.
4. **What does the record array at `0x8207C800` do with block 6?** Still the original question in
   `HANDOFF.md` §3. ~~the double-booking explains why its memory is corrupt~~ — 4h showed the field is
   **not** corrupt: hardware holds the same values there. What remains genuinely unknown is what block 6
   is *for*, not why it looks wrong.
5. **Why do two allocators share one arena?** **Answered — they are meant to, and the arbitration
   structure works on one side only.** The page allocator's farm base is `0x81DFA000`, the same page
   the arena descriptor names at `+14`. The bitmap is 1 bit per granule, `0` = free, `1` = used; the
   block allocator marks every granule it grants (granule 1284 included, watched bit by bit) and the
   page allocator never reads it. See "The root: the general heap owns the arena's span" above.
6. **Who placed the arena at `0x81DFA800`, and why is it not accounted for in the heap?**
   **Answered — the caller supplies it, and it overlaps a live region.** `[CARGS]`: the ctor is
   handed base (`+8`) and bitmap (`+10`) directly. The farm arena `0x81DFA800..0x827FA000` starts
   *below* A#3's end `0x81E98000`, and `0x81E98000` is exactly where the page allocator was anchored.
   So the arena allocator handed the farm a span containing a live allocator's region. Open: who
   computes `+8` above `sub_000DC160`, and what it was supposed to be checking.

---

## 6. Appendix — the probe bodies, for re-insertion

Call sites are in `tools/probe-sites.md`. Bodies, as removed from `src/recomp_manual.c`:

```c
/* [CSZ] every carved block: base, raw size from the title's table, index. */
void dah_carve_size(uint32_t base, uint32_t raw, uint32_t idx)
{
    static unsigned n;
    static uint32_t lo, hi;
    static uint64_t sum;
    if (!n) { lo = hi = base; sum = 0; }
    n++;
    if (base < lo) lo = base;
    if (base > hi) hi = base;
    sum += raw;
    if (n <= 200)
        fprintf(stderr, "[CSZ] #%u idx=%u base=%08X raw=%08X\n", n, idx, base, raw);
    if (n % 8 == 0 || n <= 2)
        fprintf(stderr, "[CSZ]   so far: n=%u span=%08X..%08X raw_sum=%llu\n",
                n, lo, hi, (unsigned long long)sum);
    fflush(stderr);
}
```

```c
/* [GRANT] which caller got which base from sub_0019F390 (3 call sites). */
void dah_grant_probe(uint32_t site, uint32_t base, uint32_t esp)
{
    static unsigned n;
    static uint32_t lo = 0xFFFFFFFFu, hi;
    n++;
    if (base && base < lo) lo = base;
    if (base > hi) hi = base;
    if (n <= 500u) {
        fprintf(stderr, "[GRANT] #%u site=%u base=%08X seen=%08X..%08X\n",
                n, site, base, lo, hi);
        dah_stack("GRANT", esp);
    }
    fflush(stderr);
}
```

```c
/* [BM] arena header at sub_0019F310 entry / chosen index at loc_0019F371. */
void dah_bitmap_entry(uint32_t obj, uint32_t esp)
{
    s_bm_obj = obj;
    fprintf(stderr, "[BM] in obj=%08X  +0=%08X +4=%08X +8=%08X +C=%08X +10=%08X +14=%08X\n",
            obj, DAH_MEM32(obj), DAH_MEM32(obj + 4), DAH_MEM32(obj + 8),
            DAH_MEM32(obj + 0xC), DAH_MEM32(obj + 0x10), DAH_MEM32(obj + 0x14));
    dah_stack("BM", esp);
    fflush(stderr);
}

void dah_bitmap_exit(uint32_t base, uint32_t idx)
{
    uint32_t bm = DAH_MEM32(s_bm_obj + 0x14);
    uint32_t word = bm ? DAH_MEM32(bm + (idx >> 5) * 4u) : 0u;
    fprintf(stderr, "[BM] out idx=%u objbase=%08X bm=%08X word=%08X (returned index %u)\n",
            idx, DAH_MEM32(s_bm_obj), bm, word, base);
    fflush(stderr);
}
```

```c
/* [CTOR] every arena construction, with size computed from its own numbers. */
void dah_arena_ctor(uint32_t obj, uint32_t base, uint32_t units, uint32_t esp)
{
    uint32_t gran = DAH_MEM32(obj);
    uint32_t n = units + 1u;
    unsigned long long size = (unsigned long long)n * (unsigned long long)gran;
    fprintf(stderr, "[CTOR] obj=%08X base=%08X units=%u granule=%08X size=%llu end=%08X\n",
            obj, base, n, gran, size, base + (uint32_t)size);
    dah_stack("CTOR", esp);
    fflush(stderr);
}
```

```c
/* [CENSUS] are extents reserved?  Count A's granted granules inside B. */
void dah_bitmap_census(unsigned sample)
{
    if (DAH_MEM32(0x0025E7ECu + 8) != 0x81DFA800u ||
        DAH_MEM32(0x0025F3F0u + 8) != 0x81EF0800u)
        return;
    {
        unsigned a_set = dah_popcount_bits(0x81DFA000u, 5120u);
        unsigned b_set = dah_popcount_bits(0x81EF0000u, 1536u);
        unsigned i, a_inside_b = 0;
        for (i = 0; i < 5120u; i++) {
            uint32_t addr = 0x81DFA800u + i * 0x800u;
            if (addr < 0x81EF0800u) continue;
            if (addr >= 0x821F0800u) break;
            if (DAH_MEM32(0x81DFA000u + (i >> 5) * 4u) & (1u << (i & 31u)))
                a_inside_b++;
        }
        fprintf(stderr, "[CENSUS] sample=%u A_set=%u A_granted_inside_B=%u B_set=%u\n",
                sample, a_set, a_inside_b, b_set);
        fflush(stderr);
    }
}
```

Also needed by `[GRANT]`/`[CTOR]`/`[BM]` — guest stack dump (`esp` is passed in because `g_esp`
is `RECOMP_TLS` and is not visible from `recomp_manual.c`):

```c
static void dah_stack(const char *tag, uint32_t esp)
{
    int i;
    if (esp < 0x00100000u || esp >= 0x10000000u) return;
    fprintf(stderr, "[%s]   esp=%08X:", tag, esp);
    for (i = 0; i < 20; i++) fprintf(stderr, " %08X", DAH_MEM32(esp + (uint32_t)i * 4u));
    fprintf(stderr, "\n");
}
```

The `[WIN]` measurement lived inline in `dah_lock_probe_result` (log `obj+0x04/+0x08/+0x0C` when
the pair changes); it is five lines and not worth keeping in the appendix.
