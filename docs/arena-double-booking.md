# The arena double-booking — what closed the first-mission investigation (2026-12-01)

Companion to `HANDOFF.md`. This file records **one thread of work**: the seven diagnostic
probes added on 2026-12-01, what each measured, what it gained, and what has been established
as a result. `HANDOFF.md` remains the entry point; where the two disagree, this file is later.

The probes are **removed** (their bodies are in the appendix, their call sites in
`tools/probe-sites.md`). Nothing here needs them to be re-run to be believed; the numbers are
in the logs listed against each probe.

---

## 1. What is established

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
| 10 | The carve and the general allocator take **granule index 0 of their arenas** from `sub_0019F390`, which runs only **twice** in a whole run | `[GRANT]` |

Consequence: the record array at `0x8207C800` lives in memory that two of the title's allocators
each consider free, and the memset fault follows from that.

### Why this is a game-side defect, not an emulation one

Nothing in the chain involves the emulator: no MMIO, no device, no kernel call. The addresses are
computed by the title's own allocator arithmetic, and `HANDOFF.md` §7 had already shown the
recompiler heap never reaches them. The sequence is also **deterministic** — bit-identical across
independent runs (ng12, ng13).

Where an emulation cause could still live is the *placement* of the block the arenas are carved
from. Measured since — **§4a**: no RAM value reaches the title at all, but our contiguous pool
fills bottom-up where the console fills top-down, so the absolute addresses are ours even though
the allocator arithmetic that produces the overlap is the title's.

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

## 4d. The second owner of `0x8207C800` is a package-described region

§4c concluded the overlap is inherent but did not name the second party. It is now named, and it is
not another arena grant.

**The sub-allocator.** Descriptor `0x0025E45C` is a bump allocator whose fields were read directly
(`[DESC]`, `src/recomp_manual.c`):

| field | value | meaning, from the writes observed |
|---|---|---|
| `+04` | `81DFA000` | same page as the farm arena's `+14` (see caveat below) |
| `+08` | `8207D000` | region limit |
| `+0C` | `8207C808` → `8207C834` | cursor, advancing `0x2C` per grant |
| `+10` | `0000089C` → `00000870` | remaining, shrinking `0x2C` per grant |

It is installed by `sub_000DA3A0` (`recomp_0021.c:4695` limit, `:4699` cursor), reached from
`sub_000D97F0`, which does not obtain the region from an arena at all:

```text
edi = MEM32(esi + 0x98)      region base  <- package/stream object field
call sub_000D81A0            limit check
call sub_000D81B0(edi)       eax = size available
sub_000DA3A0(eax, eax+edi)   installs [edi, edi+eax) as [cursor, limit)
```

The installed region was `[0x8207C000, 0x8207D000)` — `0x1000`, spanning granules 1283 and 1284.
Granule 1284 is carve block #6's first granule, i.e. the dispatcher's record array. So the two
owners of `0x8207C800` are a carve-assigned block and a package-described region.

**The region is arena-relative, not absolute.** Bottom-up put the sub-heap's first grant at
`0x81E98040`; top-down put it at `0x82387040` — a delta of exactly `+0x4EF000`, the same as the
arena base shift. This is the mechanism behind §4c: both parties translate together, so no pool
placement can separate them. §4c's conclusion stands, but for a reason — not because placement is
arbitrary, but because both consumers are anchored to the same base.

**The quantitative discrepancy.** Within the arena, the package region sits at offset `0x281800`
(granule 1283) while the carve's boundary is at `0x282000` (granule 1284) — one granule apart,
identically in both placements. That is the collision in one line. It is *not* yet attributable:
the `[ALLOC]` starts are not contiguous (cumulative strides account for 1026 granules against an
observed 1284), so roughly 258 granules of other arena activity lie in between and either party
could be the one out of place.

### Corrections to earlier sections

Two claims in this document were produced by probes that were themselves defective.

1. **The `[BM]` bitmap readings are void.** At carve block #1 — before any grant — `word[0]`
   through `word[40]` already read `FFFFFFFF`, and granules 1283/1284 read 1. A field that is
   all-ones before anything was granted carries no information about grants. The page at
   `0x81DFA000` is not a plain granule bitmap: non-zero bytes stop at offset 388 while words 0–40
   are all-ones, so it holds more than granule state and the indexing used here was wrong.
   *Nothing should be concluded from it until its format is actually established.*
2. **"Both allocators share one bitmap" is weaker than stated.** `0025E45C+04` and
   `0025E7EC+14` do both equal `0x81DFA000`, but with the page's role unestablished this should be
   read as "both reference the same header page", not as a shared free-list.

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

### What has *not* been observed

`MEM32(stream_obj + 0x98)` — the value that positions the whole collision — has never been seen
being written. That is the next input worth instrumenting, and the reference project's
`[DAH-BLOCK-CB]`/`[DAH-STREAM-CB]` package callbacks are the ready-made map for it.

---

## 5. Open questions

1. **Why is A constructed twice?** Same site, same size, different base, ~2,400 log lines apart
   with B's construction between them. Candidates (all untested): level setup running twice, an
   arena re-created after a reset, an abandoned first attempt. Cheap test: correlate the two
   constructions with package I/O (`tools/iopoll.sh`) — if `farm.dir`/`resident.pkg`/`stream.pkg`
   activity brackets both, it is a second pass of the level loader.
2. **Where does the base come from?** It is always `bitmap + 0x800`; the bitmap page itself is
   granted by the title's allocator. Who asks for 10 MB has not been found — the `[CTOR]` stacks
   are identical at the top for every construction, so the difference is deeper in the frame.
3. **Does the overlap reproduce on hardware?** **Answered — yes, see §4c.** Flipping our contiguous
   pool to top-down (the console's direction) moved every arena by exactly `+0x1200000` and
   reproduced the overlap, the fatal loop instance and the crash. The double-booking is inherent
   title behaviour; our pool direction only moves the addresses.
4. **What does the record array at `0x8207C800` do with block 6?** Still the original question in
   `HANDOFF.md` §3; the double-booking explains why its memory is corrupt, not what it is for.
5. **Which party is out of place by one granule?** §4d pins the package region at arena offset
   `0x281800` and the carve boundary at `0x282000`, but ~258 granules of other arena activity sit
   between the accounted strides and the observed boundary, so neither can yet be blamed. Resolving
   this needs `stream_obj+0x98` observed at the moment it is written, not read after the fact.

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
