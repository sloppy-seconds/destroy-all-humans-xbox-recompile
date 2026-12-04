/**
 * Manual function overrides and ICALL diagnostics
 *
 * This file provides:
 *   - recomp_lookup_manual()  : intercept specific Xbox VAs with hand-written code
 *   - recomp_icall_fail_log() : log when an indirect call target can't be resolved
 *   - ICALL trace ring buffer  : globals used by the RECOMP_ICALL macro
 *
 * The recomp pipeline generates an auto-dispatch table (recomp_lookup) that
 * resolves most function addresses. recomp_lookup_manual() is called FIRST,
 * giving you a chance to override any function with a custom implementation.
 *
 * Common reasons to add manual overrides:
 *   - Trace a function to understand call flow (wrap the generated version)
 *   - Fix a function the lifter translated incorrectly
 *   - Stub out a function that crashes (return early, set eax to a safe value)
 *   - Redirect a function to a native implementation (e.g., skip CRT init)
 *   - Intercept D3D/audio calls for custom rendering or sound
 */

#include <stdio.h>
#include <stdint.h>
#include <stddef.h>   /* ptrdiff_t */
#include <string.h>
#include <stdlib.h>
#include <signal.h>
#include <unistd.h>   /* _exit */
#include <pthread.h>
#include <sys/syscall.h>      /* gettid, to tell loader thread from consumer thread */

static int dah_tid(void) { return (int)syscall(SYS_gettid); }

#include "input/xinput_xbox.h"
#include "input/keyboard.h"

/* Guest memory access, for code that runs in place of a lifted function. */
#define DAH_MEM32(addr) (*(volatile uint32_t *)((uintptr_t)(uint32_t)(addr) + (uintptr_t)g_xbox_mem_offset))
#define DAH_MEM8(addr) (*(volatile uint8_t *)((uintptr_t)(uint32_t)(addr) + (uintptr_t)g_xbox_mem_offset))

extern ptrdiff_t g_xbox_mem_offset;   /* THROWAWAY: needed by the lock probe below */

/*
 * THROWAWAY DIAGNOSTIC -- level-load lock probe. Remove with the regenerated
 * code. The lifted call sites are direct calls, so recomp_lookup_manual() is
 * never consulted for them and this is the only way to see the values.
 *
 * The level load dies in a rep stosd whose destination is the return value of a
 * resource Lock(), and that value is a palette colour (0xFF666742). The lock
 * computes it as this->[0x10] + level. This records the object the lock was
 * called on, then reports only the results that cannot be an address.
 */
static uint32_t dah_lock_obj;

/* DIAGNOSTIC: dump an allocator descriptor at the moment it grants an address of interest.
 *
 * The claim under test is one line of allocator state. Two grants from the farm arena overlap:
 *   carve  block #6  = 0x8207C800   (sub_0019F390 via sub_000DE580, descriptor at recomp_0021.c:17667 esi)
 *   lock   blocks     = 0x8207C7D0, 0x8207C820, ... (sub_000DA4D0 via sub_000D97F0, descriptor esi)
 * and the lock headers were watched landing on top of the package data the carve had just
 * loaded into block #6 (rw2 hits 4-14 = sub_0019ECB0 fill, hits 15-17 = sub_000DA4D0 headers).
 *
 * So: do these two descriptors describe the same arena, and do they disagree about who owns
 * the granule at 0x8207C800? Header words are dumped raw because the field layout was inferred
 * from the constructor (granule, units-1, base, shift, mask, bitmap) and the carve's own
 * context object does not match it -- so let the data say which object is the arena.
 */
void dah_desc_dump(const char *tag, uint32_t desc, uint32_t addr)
{
    static unsigned n;
    int i;
    uint32_t w[10];
    if (n++ > 90u) return;
    for (i = 0; i < 10; i++) w[i] = DAH_MEM32(desc + (uint32_t)i * 4u);
    fprintf(stderr, "[DESC] %-5s desc=%08X addr=%08X |", tag, desc, addr);
    for (i = 0; i < 10; i++) fprintf(stderr, " +%02X=%08X", i * 4, w[i]);
    fprintf(stderr, "\n");
    fflush(stderr);
}

/* DIAGNOSTIC: read the arena bitmap around a granted address, using the layout that the
 * descriptor dump confirmed exactly (0025E7EC: +00 granule 0x800, +04 units-1 0x13FF,
 * +08 base 81DFA800, +0C shift 11, +10 mask 0x7FF, +14 bitmap 81DFA000).
 *
 * The arithmetic that makes this worth reading:
 *   granule(0x8207C7D0) = (0x8207C7D0 - 0x81DFA800) >> 11 = 0x503   -> 0x8207C000..0x8207C800
 *   granule(0x8207C800) =                                       0x504   -> 0x8207C800..0x8207D000
 * The sub-allocator's own limit field (0025E45C+08) is 0x8207D000 -- the END of granule 0x504,
 * while its first grant was 0x8207C7D0, inside granule 0x503. So either the arena handed that
 * sub-allocator two granules and then re-granted 0x504 to the carve, or the sub-allocator's
 * limit is one granule too far and it bumps into a live neighbour.
 *
 * Both encodings are printed because the bitmap is memset as a block and its element width was
 * not established: 5120 granules in a 0x800-byte page fits 1 bit each (640 B) but not 1 byte
 * each, so bits are expected -- but "expected" is what this checks.
 */
void dah_bitmap_dump(const char *tag, uint32_t desc, uint32_t addr)
{
    static unsigned n;
    uint32_t gran = DAH_MEM32(desc), units = DAH_MEM32(desc + 4), base = DAH_MEM32(desc + 8);
    uint32_t shift = DAH_MEM32(desc + 0xC), bm = DAH_MEM32(desc + 0x14);
    int i;

    if (n++ > 16u || gran == 0u || shift > 31u || bm < 0x80000000u || addr < base) return;
    {
        uint32_t idx = (addr - base) >> shift;
        uint32_t nz = 0, first = 0xFFFFFFFFu, last = 0;
        /* Census first: if the bitmap is entirely zero the arena is not using it for these
         * grants and every bit reading below is meaningless. */
        for (i = 0; i < 0x800; i += 4) {
            uint32_t w = DAH_MEM32(bm + i);
            if (w) {
                nz += 4u;
                if (first == 0xFFFFFFFFu) first = (uint32_t)i;
                last = (uint32_t)i;
            }
        }
        fprintf(stderr, "[BM] %s desc=%08X addr=%08X base=%08X gran=%08X units=%u bm=%08X idx=%u\n",
                tag, desc, addr, base, gran, units + 1u, bm, idx);
        fprintf(stderr, "[BM]   census: %u non-zero bytes in 0x800, first=%u last=%u\n", nz, first,
                last);
        /* Always report the two granules in dispute, whatever address triggered this dump, so the
         * marking order is readable across the whole carve. */
        fprintf(stderr, "[BM]   WATCH 1283:%d 1284:%d (word39=%08X word40=%08X)\n",
                (DAH_MEM32(bm + (1283u >> 5) * 4u) >> (1283u & 31u)) & 1,
                (DAH_MEM32(bm + (1284u >> 5) * 4u) >> (1284u & 31u)) & 1,
                DAH_MEM32(bm + (1283u >> 5) * 4u), DAH_MEM32(bm + (1284u >> 5) * 4u));
        /* Word-indexed bits: granule j lives in word j>>5 at bit j&31.
         * The +/-4 window must be clamped: the block-#1 dump has idx=0, and `idx - 4u` on an
         * unsigned wrapped to 0xFFFFFFFC, read unmapped memory and killed the process inside
         * the probe -- which surfaced as [ALLOC] collapsing from 172 grants to 1, not as an
         * obvious probe crash. */
        uint32_t lo = idx > 4u ? idx - 4u : 0u, hi = idx + 4u, j;
        fprintf(stderr, "[BM]   word-bits[%u..%u] word[%u]=%08X:", lo, hi, idx >> 5,
                DAH_MEM32(bm + (idx >> 5) * 4u));
        for (j = lo; j <= hi; j++)
            fprintf(stderr, " %u:%d", j, (DAH_MEM32(bm + (j >> 5) * 4u) >> (j & 31u)) & 1);
        /* Byte-per-granule, in case the page is a one-byte-per-granule state table. */
        fprintf(stderr, "\n[BM]   bytes[%u..%u]:", lo, hi);
        for (j = lo; j <= hi; j++)
            fprintf(stderr, " %u:%02X", j, DAH_MEM32(bm + (j & ~3u)) >> ((j & 3u) * 8u) & 0xFFu);
        fprintf(stderr, "\n");
        fflush(stderr);
    }
}

/* DIAGNOSTIC: the carve's per-block size arithmetic.
 *
 * Decoded from recomp_0021.c:17649-17666:
 *   eax  = ZX16(MEM16(edi))            table index (a 16-bit word)
 *   edx  = base + idx*40 + 4           entry pointer (stride 0x28)
 *   raw  = MEM32(edx + 8)              the declared size, entry+0x0C
 *   rnd  = (raw + mask) & ~mask        round_up(raw, granule)   <-- eax here
 * so the block stride is the ROUNDED size, and any systematic inflation shifts every later
 * block by the same amount. The measured skew this is hunting: the package's region pointer
 * resolves 0x1000-aligned (0x8207C000) while carve blocks land 0x800-aligned (0x8207C800),
 * and a live package region ended up on top of the dispatcher's record array.
 *
 * Reading this output: if sum(rnd) exceeds the observed carve span (0x611800 for 116 blocks),
 * or if rnd - raw is non-zero for entries whose raw is already granule-multiple, the rounding
 * is over-consuming and block #6 is displaced by exactly that much.
 */
void dah_size_probe(uint32_t idx, uint32_t entry, uint32_t raw, uint32_t rnd)
{
    static uint64_t sum_raw, sum_rnd;
    static unsigned n;

    sum_raw += raw;
    sum_rnd += rnd;
    fprintf(stderr, "[SZ] %3u idx=%3u entry=%08X raw=%7u rnd=%7u delta=%6u | cum_raw=%9llu cum_rnd=%9llu\n",
            n++, idx, entry, raw, rnd, rnd - raw, (unsigned long long)sum_raw,
            (unsigned long long)sum_rnd);
    if ((n & 31u) == 0u) fflush(stderr);
}

/* DIAGNOSTIC: the value that positions the whole collision.
 *
 * docs/arena-double-booking.md §4d: sub_000D97F0 takes the sub-allocator's region from
 * MEM32(stream_obj + 0x98) and installs it as [cursor, limit). That field has never been seen
 * being written -- only read. This is the read site, so it at least establishes how many distinct
 * stream objects feed the allocator, whether the field is stable per object, and when it changes.
 *
 * The collision is a one-granule discrepancy between this value (arena offset 0x281800) and the
 * carve's boundary (0x282000). If the field is *stable* here and the carve boundary is what moves,
 * the carve is the party to blame, and vice versa.
 */
void dah_stream_region(uint32_t obj, uint32_t base)
{
    static struct { uint32_t obj, last; unsigned seen; } hist[24];
    static unsigned n, nh;
    unsigned i;
    int changed = -1;

    if (n++ > 400u) return;
    for (i = 0; i < nh; i++) {
        if (hist[i].obj != obj) continue;
        if (hist[i].last != base) changed = (int)i;
        hist[i].last = base;
        hist[i].seen++;
        break;
    }
    if (i == nh && nh < 24u) {
        hist[nh].obj = obj;
        hist[nh].last = base;
        hist[nh].seen = 1u;
        nh++;
        changed = -2; /* first sighting of this object */
    }
    /* Only report new objects and changes; a stable field would otherwise flood the log. */
    if (changed == -1) return;
    fprintf(stderr, "[SREG] obj=%08X base=%08X %s seen=%u\n", obj, base,
            changed == -2 ? "(new)" : "(CHANGED)",
            changed == -2 ? 1u : hist[(unsigned)changed].seen);
    fflush(stderr);
}

/* DIAGNOSTIC: the region the sub-allocator is actually given.
 *
 * Corrects §4d of docs/arena-double-booking.md, which said the region came from package data.
 * It does not. At loc_000D9816 `MEM32(esi + 0x98)` is a REQUEST SIZE (0x1000), not an address --
 * proven by [SREG], which saw only two distinct "objects" (00F7FD64 -> 0x00010000 and the
 * allocator context 0025E45C -> 0x0001000) and values far too small to be pointers.
 *
 * The base comes from sub_000D81B0, i.e. it IS an arena allocation, and the observed 0x1000 size
 * matches the observed region [0x8207C000, 0x8207D000) exactly. So this is two arena allocations
 * after all -- the carve and this one -- and the question reverts to why the arena handed the same
 * granule to both.
 *
 * Note the trap that hid this: the pre-existing dah_tail_probe filters v < 0xE0000000, so it
 * silently dropped every arena-range address and the call looked uninstrumented.
 */
void dah_region_grant(uint32_t obj, uint32_t base, uint32_t size)
{
    static unsigned n;

    if (base < 0x80000000u || base > 0x8FFFFFFFu) return;
    /* One-time identity check. sub_000D81B0 does not take an arena argument at all -- it reads a
     * global allocator pointer at guest 0x00250A9C and calls sub_000D99A0 with (obj+0x24). So the
     * page allocator's backing heap is whatever that global names, and the open question is whether
     * it is arena B (0025F3F0, the one measured inside A#5 in section 4c) or a third heap. Dump it
     * beside both arenas using the layout confirmed for 0025E7EC:
     *   +00 granule  +04 units-1  +08 base  +0C shift  +10 mask  +14 bitmap page
     */
    if (obj == 0x0025E45Cu) {
        static uint32_t last_g = 0xFFFFFFFFu;
        uint32_t g = DAH_MEM32(0x00250A9Cu);
        if (g != last_g) {
            static const uint32_t who[4] = { 0x00250A9Cu, 0x0025E7ECu, 0x0025F3F0u, 0x0025E45Cu };
            unsigned k;
            last_g = g;
            fprintf(stderr, "[RGN] --- backing heap changed to %08X at grant base=%08X\n", g, base);
            for (k = 0; k < 4u; k++) {
                uint32_t p = who[k], o = (k == 0u) ? g : p;
                fprintf(stderr,
                        "[RGN] %-10s %08X | +00=%08X +04=%08X +08=%08X +0C=%08X +10=%08X +14=%08X\n",
                        k == 0u ? "global" : (k == 1u ? "arenaA" : (k == 2u ? "arenaB" : "pagealloc")),
                        o, DAH_MEM32(o), DAH_MEM32(o + 4), DAH_MEM32(o + 8), DAH_MEM32(o + 0xC),
                        DAH_MEM32(o + 0x10), DAH_MEM32(o + 0x14));
            }
            fflush(stderr);
            /* The global is stable for the whole run, so this is the only chance to see the heap.
             * +04/+08 spell "\x01memory", so the first words are a tag, not an extent -- walk
             * further to find the span it believes it owns. That is the remaining question: the
             * page allocator was handed 0x81DFA000, the farm arena's own bookkeeping page, so
             * either this heap's free space covers the arena, or the arena was placed at an address
             * the heap was never told about. */
            {
                int q;
                for (q = 0; q < 16; q += 4)
                    fprintf(stderr,
                            "[RGN] heap +%02X: %08X %08X %08X %08X\n", q * 4,
                            DAH_MEM32(g + q * 4), DAH_MEM32(g + q * 4 + 4),
                            DAH_MEM32(g + q * 4 + 8), DAH_MEM32(g + q * 4 + 12));
                fflush(stderr);
            }
        }
    }
    fprintf(stderr, "[RGN] %3u obj=%08X base=%08X size=%06X end=%08X\n", n++, obj, base, size,
            base + size);
    if ((n & 15u) == 0u) fflush(stderr);
}

/* DIAGNOSTIC: the arena constructor's real arguments -- open question 5.6.
 *
 * The chain is sub_000DC160 -> sub_000DDE30 -> sub_0019F250, and sub_000DDE30 is a thin forwarder,
 * so the address originates above. Reading it statically mis-mapped the arguments once already (see
 * the removed [CSRC] probe), so read them off the guest stack instead of guessing which register
 * carries what.
 *
 * At loc_0019F250 entry the guest stack is: esp+0 return address, esp+4.. the pushed args. The
 * wrapper pushed five values, so dump six slots to be sure of the framing.
 *
 * What would settle 5.6: one of these args should be the bitmap page (0x81DFA000) or the arena base
 * (0x81DFA800). If it is, the caller above is who to blame. If instead the args are only sizes and
 * the address is *derived* inside the ctor, then the ctor itself is choosing a location the general
 * heap (which owns 0x81000000..0x82DE0000) was never told about -- a different fix entirely.
 */
void dah_ctor_args(uint32_t desc, uint32_t esp)
{
    static unsigned n;
    unsigned i;

    if (n++ > 8u) return;
    fprintf(stderr, "[CARGS] %u this=%08X ret=%08X |", n - 1u, desc, DAH_MEM32(esp));
    for (i = 1; i <= 6u; i++) fprintf(stderr, " +%X=%08X", i * 4u, DAH_MEM32(esp + i * 4u));
    fprintf(stderr, "\n");
    fflush(stderr);
}

/* DIAGNOSTIC: who computes the arena's address -- the frame above the ctor.
 *
 * [CARGS] proved the ctor is HANDED base (+8) and bitmap (+10), and that the farm arena
 * 0x81DFA800..0x827FA000 starts below A#3's end 0x81E98000 -- which is exactly where the page
 * allocator was anchored. So the overlap is created up here, not in the ctor.
 *
 * This is the call site in sub_000DC160 that pushes all seven arguments for sub_000DDE30. Dumping
 * the guest stack here (rather than tracing which register carries what, which already misled once)
 * shows the values before the wrapper reshuffles them, alongside the registers themselves.
 *
 * What would settle it: if one of these is a cursor that was simply advanced past a live region,
 * the fix is to make that reservation account for the page allocator's anchor. If instead the value
 * is computed from a size against some base, the arithmetic itself is what is wrong.
 */
void dah_arena_src(uint32_t eax, uint32_t ebx, uint32_t ecx, uint32_t edi, uint32_t esp)
{
    static unsigned n;
    unsigned i;

    if (n++ > 8u) return;
    fprintf(stderr, "[ASRC] %u eax=%08X ebx=%08X ecx=%08X edi=%08X | stack:", n - 1u, eax, ebx, ecx,
            edi);
    for (i = 0; i <= 7u; i++) fprintf(stderr, " +%X=%08X", i * 4u, DAH_MEM32(esp + i * 4u));
    fprintf(stderr, "\n");
    fflush(stderr);
}

/* DIAGNOSTIC: name the virtual call that produces the arena's address.
 *
 * sub_000DC160 stores the farm arena's bitmap address into its context field +0x4B8 (watchpoint:
 * three writes -- 0x81498000 for A#3, 0 by a teardown, then 0x81DFA000 for the farm), and it stores
 * it from `MEM32(eax)` where eax is the result of an INDIRECT call through the context object's
 * vtable. That dynamic dispatch is why static tracing dead-ended twice here.
 *
 * The dispatch at recomp_0021.c:loc_000DC3B2 is `ecx = esi; call MEM32(MEM32(esi))` -- vtable slot
 * 0 on the context object. Logging the vtable, that slot, and the struct it returns turns "some
 * indirect call produced this address" into a named function that can be read.
 *
 * The address it produces is the one at the centre of the whole investigation: 0x81DFA000 leads to an
 * arena at 0x81DFA800..0x827FA000, which starts below A#3's end 0x81E98000 -- the live region the
 * page allocator was anchored to.
 */
void dah_arena_vt(uint32_t ctx, uint32_t vtbl, uint32_t ret, uint32_t esp)
{
    static unsigned n;

    if (n++ > 8u) return;
    /* The flag byte at ctx+0x18 is what sub_000D9A10 branches on to pick which boundary to peek.
     * If it is constant across all five constructions, this run only ever exercised one path and a
     * reserving path may exist but be unreachable here -- which would point the fix at the caller
     * choosing the flag. If it varies, the peek-vs-reserve choice is per-arena and the farm simply
     * got the non-reserving one. */
    fprintf(stderr,
            "[AVT] %u ctx=%08X vtbl=%08X slot0=%08X -> struct=%08X {%08X %08X %08X} flag=%02X\n",
            n - 1u, ctx, vtbl, DAH_MEM32(vtbl), ret, DAH_MEM32(ret), DAH_MEM32(ret + 4),
            DAH_MEM32(ret + 8), DAH_MEM8(ctx + 0x18));
    fflush(stderr);
}

/* DIAGNOSTIC: how much RAM does the title think it has, and how does it find out?
 *
 * sub_000D80B0 is a trial-allocation loop: it doubles a size and calls the contiguous allocator
 * through import slot 0x225B00 until the call fails. sub_000D8220 then takes that total, subtracts
 * 0x1200000 (18 MB), allocates it, and installs the result as the heap span whose two boundaries the
 * arena allocator later peeks without reserving.
 *
 * So the entire arena layout descends from what our emulation answers here. If we happily satisfy
 * probes that a 64 MB console would refuse, the title derives a span it would never have had on
 * hardware -- and that would make the missing-reservation crash an emulation-side layout bug with a
 * clean fix, rather than title behaviour we have to work around.
 *
 * The arithmetic to compare against: a real Xbox has 64 MB (0x4000000) at 0x80000000, and the
 * observed heap span 0x81000000..0x82DE0000 is 0x1DE0000 (~30 MB). Whether that is what a 64 MB
 * probe sequence would produce is exactly what this prints.
 */
void dah_ram_probe(uint32_t esi, uint32_t edi, uint32_t eax)
{
    static unsigned n;

    if (n++ > 90u) return;
    fprintf(stderr, "[RAMP] %2d want=%08X (%6u) acc=%08X -> %s (%08X)\n", n - 1u, edi + esi,
            edi + esi, edi, eax ? "OK" : "FAIL", eax);
    fflush(stderr);
}

/* DIAGNOSTIC: every call to the arena-path allocator, with its requested size.
 *
 * The reconstruction in docs/arena-double-booking.md found a ~9.8 MB block (0x81242000..0x81c1a000)
 * still live at the instant the farm arena's 10 MB reservation failed, allocated through
 * sub_000DBA60. Its size matched none of the five arena sizes the ctor reported -- and a breakpoint
 * on sub_000DBA60 shows why: it is called 47 times per run, not 5, from several callers
 * (sub_000DBAD0, sub_000DBC20, sub_000DBB80, sub_000DC830). So "the arena path" is really a general
 * sub-allocator, and the 9.8 MB block is just the largest of 47 requests.
 *
 * Sizes are what decide whether that block is a leaked arena or a legitimate large request, so log
 * the guest argument slots at entry, before the prologue shifts esp.
 */
/* Heap boundary fields, guest addresses: the sub-allocator object is MEM32(0x250A9C)+0x24, whose +8
 * is the low boundary (bumps up) and +0xC the high boundary (bumps down). Free space is the gap.
 * Measured in tools/gdb/watch_heap_boundaries.gdb. */
#define DAH_HEAP_LOW  0x00278E84u
#define DAH_HEAP_HIGH 0x00278E88u

void dah_heap_free(uint32_t edx, uint32_t esp)
{
    static unsigned n;
    uint32_t lo = DAH_MEM32(DAH_HEAP_LOW), hi = DAH_MEM32(DAH_HEAP_HIGH);

    if (n >= 400u) return;
    n++;
    fprintf(stderr, "[AFREE] %3u edx=%08X  free %08X..%08X (%7u KB)\n", n - 1u, edx, lo, hi,
            (hi > lo ? hi - lo : 0) / 1024u);
    if (n == 400u) fprintf(stderr, "[AFREE] ... capped\n");
    fflush(stderr);
}

void dah_arena_call(uint32_t ctx, uint32_t esp)
{
    static unsigned n;
    uint32_t want = DAH_MEM32(esp + 8);
    uint32_t lo = DAH_MEM32(DAH_HEAP_LOW), hi = DAH_MEM32(DAH_HEAP_HIGH);
    uint32_t freeb = hi > lo ? hi - lo : 0;

    if (n >= 60u) return;
    n++;
    fprintf(stderr, "[ACALL] %2u ctx=%08X want=%08X (%6u KB) free=%08X..%08X (%7u KB) %s\n", n - 1u,
            ctx, want, want / 1024u, lo, hi, freeb / 1024u, want > freeb ? "<< WONT FIT" : "");
    fflush(stderr);
}

/* Probe for the faulting subscript at guest 0x000CE7C3.
 *
 * Ground truth (tools/gdb/xemu_slot.gdb) says hardware walks this table with a small counter:
 * idx = 0,1,2...25, ecx constant at 0x00270db0, targets 0x2741b4..0x274218, ebx holding contiguous
 * allocation pointers. Our core dump showed idx = 0x8B000000, outside the RAM window. So the table is
 * fine and the counter is corrupt -- this logs the counter and its frame so we can see where a
 * non-index got in.
 *
 * esp is passed in explicitly: the guest stack pointer is RECOMP_TLS and not reachable from here.
 * Nothing here writes back to the caller's register locals; values are read-only arguments, so the
 * compiler spills and reloads them across the call on its own.
 */
void dah_slot_probe(uint32_t esp, uint32_t eax, uint32_t ecx, uint32_t ebx)
{
    static unsigned n, bad;
    uint32_t idx = eax;
    uint32_t target = ecx + idx * 4u + 0x3404u;

    /* Hardware never exceeded 25 here; anything past a page is definitionally not an index. */
    int anomaly = idx > 0x1000u;
    if (n >= 400u && !anomaly) return;
    if (anomaly && bad >= 40u) return;
    n++;
    if (anomaly) bad++;
    fprintf(stderr,
            "[SLOT] %3u %s idx=%08X ecx=%08X ebx=%08X target=%08X | ret=%08X [esp+0x10]=%08X "
            "[esp+0x18]=%08X [esp+0x1C]=%08X\n",
            n - 1u, anomaly ? "<< BAD" : "     ", idx, ecx, ebx, target, DAH_MEM32(esp),
            DAH_MEM32(esp + 0x10u), DAH_MEM32(esp + 0x18u), DAH_MEM32(esp + 0x1Cu));
    fflush(stderr);
}

/* Logs the object sub_000F30A0 reads its argument pointer from.
 *
 * The chain, established by the probe above: sub_000CE770 faults on `ecx = MEM32(ebx)` with
 * ebx = 0xAD6D08C1. That ebx is the second pushed argument, which sub_000F30A0 computes as
 * MEM32(ecx + -24). So the garbage is a field at offset -24 of the object in ecx at entry here.
 * This names the object and shows the field, and only prints when the field is not a pointer into the
 * 64 MB RAM window -- i.e. only on the anomaly.
 */
/* Shared ordering counter for the paired probes.
 *
 * The two probes disagreed within a single run: the F30A0 probe reported fields E6405A53/D8CA8A2C/
 * 01498EB7 while the callee reported arg2 = 826A2800/826A2800/AD6D08C1, with matching call counts.
 * Both cannot describe the same three calls, so ordering must be proven, not assumed: both probes take
 * their sequence number from this counter, so the log interleaving IS the real order.
 */
static unsigned dah_seq;

/* Logs EVERY sub_000F30A0 call, not just the anomalous ones.
 *
 * Purpose: find the first entry where our sequence and hardware's diverge. The comparison at the fault
 * site (docs 4j) already differs at the first farm-path call, so the divergence starts earlier and the
 * whole sequence is needed, not just the bad values. esp is passed to recover the caller, which is at
 * [esp] on entry here.
 */
void dah_f30a0_probe(uint32_t esp, uint32_t obj)
{
    if (dah_seq >= 200u) return;
    uint32_t field = DAH_MEM32(obj - 24u);
    fprintf(stderr, "[F30A0] %3u obj=%08X f(-24)=%08X caller=%08X (-20)=%08X (-16)=%08X (-12)=%08X\n",
            ++dah_seq, obj, field, DAH_MEM32(esp), DAH_MEM32(obj - 20u), DAH_MEM32(obj - 16u),
            DAH_MEM32(obj - 12u));
    fflush(stderr);
}

/* Logs the element count of the list that drives the sub_000F30A0 producer.
 *
 * docs 4l established our run makes 3 producer calls where hardware makes 9-17. The loop at guest
 * 0x000DEBB7 reads the count as MEM32(list), so this prints exactly the quantity that differs.
 */
void dah_count_probe(uint32_t list)
{
    static unsigned n;
    if (n >= 200u) return;
    fprintf(stderr, "[COUNT] %3u list=%08X count=%u\n", ++n, list, DAH_MEM32(list));
    if ((n & 7u) == 0u) fflush(stderr);
}

/* Logs sub_000CE770's incoming arguments at its entry, before it pushes anything.
 * At entry: [esp]=return address, [esp+4]=arg1, [esp+8]=arg2. The function then does
 * PUSH ecx; PUSH ebx; ebx = MEM32(esp + 0x10), which resolves to arg2 -- so arg2 is the value that
 * ends up in ebx and eventually gets dereferenced.
 */
void dah_ce770_entry_probe(uint32_t esp)
{
    /* Only the calls arriving from sub_000F30A0; this function is called far too often to log whole.
     * That makes the pairing with dah_f30a0_probe exactly 1:1.
     */
    if (DAH_MEM32(esp) != 0x000F30B4u) return;
    if (dah_seq >= 200u) return;
    fprintf(stderr, "[CE770 ] %3u ret=%08X arg1=%08X arg2=%08X\n",
            ++dah_seq, DAH_MEM32(esp), DAH_MEM32(esp + 4), DAH_MEM32(esp + 8));
    fflush(stderr);
}

/* Logs the record address the farm loop hands to sub_000F30A0.
 *
 * Chain, now verified end to end: the loop computes table + idx*24 + 4; sub_000F30A0 forwards it as its
 * own incoming value; sub_000CE770 receives it as arg2, moves it into ebx, and dereferences it. Ours
 * faults on 0xAD6D08C1, hardware on nothing -- so either idx or the table base is wrong here.
 */
void dah_recaddr_probe(uint32_t rec, uint32_t idx3)
{
    static unsigned n;
    if (n >= 60u) return;
    fprintf(stderr, "[REC] %3u rec=%08X idx=%u (edx3=%08X)\n", ++n, rec, idx3 / 3u, idx3);
    fflush(stderr);
}

/* Logs the double pointer chase whose result becomes the faulting ebx.
 *
 * At guest 0x000DEBE9: a = *(rec+0xC); b = *(a+0xC); base = *(esi+0x14); the pushed value is b + base.
 * On hardware that sum is a valid record address; ours faults on 0xAD6D08C1, so one of a, b, base is
 * wrong here. This names which.
 */
void dah_chase_probe(uint32_t rec, uint32_t esi)
{
    static unsigned n;
    if (n >= 60u) return;
    uint32_t a = DAH_MEM32(rec + 0xC);
    uint32_t b = (a >= 0x00010000u && a < 0x84000000u) ? DAH_MEM32(a + 0xC) : 0xDEADBEEFu;
    uint32_t base = (esi >= 0x00010000u && esi < 0x84000000u) ? DAH_MEM32(esi + 0x14) : 0xDEADBEEFu;
    int bad = (b + base) < 0x80000000u || (b + base) > 0x84000000u;
    fprintf(stderr, "[CHASE] %3u rec=%08X a=%08X b=%08X base=%08X sum=%08X%s\n",
            ++n, rec, a, b, base, b + base, bad ? "  << WILD" : "");
    fflush(stderr);
}

void dah_lock_probe_obj(uint32_t obj) { dah_lock_obj = obj; }

void dah_lock_probe_result(uint32_t result)
{
    static int n;
    /* Overlap test, widened: log every lock-and-allocate result anywhere in the farm arena so
     * the sub-heap's full footprint can be compared against the carve grant list offline. */
    if (result >= 0x81DFA800u && result < 0x827FA800u) {
        static int nl;
        if (nl++ < 400)
            fprintf(stderr, "[SUBHEAP] %08X obj=%08X\n", result, dah_lock_obj);
    }
    if (result >= 0x8207C000u && result < 0x8207D000u) {
        fprintf(stderr, "[ALLOC] returned %08X  (obj=%08X)\n", result, dah_lock_obj);
        fflush(stderr);
    }
    if (result < 0xE0000000u && n++ >= 5) return;
    fprintf(stderr, "[LOCK] result=%08X obj=%08X obj+0=%08X obj+0x10=%08X obj+0x14=%08X\n",
            result, dah_lock_obj,
            DAH_MEM32(dah_lock_obj), DAH_MEM32(dah_lock_obj + 0x10),
            DAH_MEM32(dah_lock_obj + 0x14));
}

/*
 * THROWAWAY -- catches the fill destination at the moment it is read out of the
 * table, which is where the bad value is provably present regardless of which
 * call produced it. The lock probe above turned out not to fire for the crashing
 * value, so the chain assumption needs testing here instead.
 */
uint32_t dah_lock_vt;   /* set by the lock probe in chunk 9 */
uint32_t dah_stored;    /* value the caller wrote into the table slot */
uint32_t dah_storebase; /* the table base it wrote it through */
uint32_t dah_storebase;
void dah_store_probe(uint32_t v, uint32_t b) { dah_stored = v; dah_storebase = b; }

/* THROWAWAY: which handler the completion dispatcher selects */
void dah_sw(uint32_t idx)
{
    static uint32_t last = 0xFFFFFFFFu;
    static unsigned n;
    if (idx != last && n++ < 60) { fprintf(stderr, "[SW] idx=%u\n", idx); last = idx; }
}

/* THROWAWAY: the completion-callback dispatch target */
void dah_icall(uint32_t t)
{
    static uint32_t last = 1u;
    static unsigned n;
    if (t != last && n++ < 50) { fprintf(stderr, "[ICALL] target=%08X\n", t); last = t; }
}

/* THROWAWAY: the wait result that selects the releasing branch */
void dah_wprobe(uint32_t res, uint32_t handle)
{
    static uint32_t lr = 0xDEADBEEFu, lh;
    static unsigned n;
    if ((res != lr || handle != lh) && n++ < 200) {
        fprintf(stderr, "[W] res=%u handle=%08X\n", res, handle);
        lr = res; lh = handle;
    }
}

/* THROWAWAY: count the two dequeue paths; silent = frees without signalling */
/* THROWAWAY: per-(queue object, site) dequeue accounting.
 * Splits "dequeue without release" into queue conflation vs a missed release on the
 * queue that actually feeds the stream thread. */
struct DahDq { uint32_t q, site, n; };
static struct DahDq dah_dq_t[64];
static int dah_dq_n;
void dah_dq(uint32_t q, uint32_t site)
{
    static int armed;
    int i;
    struct DahDq *e = 0;
    if (!armed) { armed = 1; }
    for (i = 0; i < dah_dq_n; i++)
        if (dah_dq_t[i].q == q && dah_dq_t[i].site == site) { e = &dah_dq_t[i]; break; }
    if (!e) {
        if (dah_dq_n < 64) {
            e = &dah_dq_t[dah_dq_n++];
            e->q = q; e->site = site; e->n = 0;
            fprintf(stderr, "[DQ] NEW q=%08X site=%u\n", q, site);
        } else { return; }
    }
    e->n++;
    if ((e->n & 31) == 1)
        fprintf(stderr, "[DQ] q=%08X site=%u n=%u\n", q, site, e->n);
}
static void dah_cnt_dump(void);
static void dah_dq_dump(void);

/* THROWAWAY: per-caller entry vs Signal() counts, split before/after the stream
 * thread is parked on 0x48000002. Atomics only; dumped once at the fatal handler. */
static volatile unsigned g_gate_pre[5][2];
static volatile unsigned g_gate_post[5][2];
static volatile unsigned g_parked;
static volatile unsigned g_park_events;
static volatile unsigned g_gate_snap;

void dah_gate_mark_parked(void)
{
    unsigned i, s = 0;
    __atomic_store_n(&g_parked, 1u, __ATOMIC_RELEASE);
    __atomic_fetch_add(&g_park_events, 1u, __ATOMIC_RELAXED);
    /* Snapshot so the dump can report what happened during the LAST park only. */
    for (i = 0; i < 5; i++)
        s += g_gate_post[i][0] + g_gate_post[i][1] + g_gate_pre[i][0] + g_gate_pre[i][1];
    __atomic_store_n(&g_gate_snap, s, __ATOMIC_RELAXED);
}
void dah_gate_clear_parked(void)
{
    __atomic_store_n(&g_parked, 0u, __ATOMIC_RELEASE);
}
void dah_gate_hit(unsigned idx, unsigned is_signal)
{
    if (idx > 4u || is_signal > 1u) return;
    if (!__atomic_load_n(&g_parked, __ATOMIC_ACQUIRE))
        __atomic_fetch_add(&g_gate_pre[idx][is_signal], 1u, __ATOMIC_RELAXED);
    else
        __atomic_fetch_add(&g_gate_post[idx][is_signal], 1u, __ATOMIC_RELAXED);
}
static void dah_gate_dump(void)
{
    static const char *nm[5] = { "DD540/DD58A", "DEDF0/DEF77", "DD4A0/DD4D6",
                                 "DAEC0", "5A3C0" };
    unsigned i, tot = 0;
    for (i = 0; i < 5; i++)
        tot += g_gate_pre[i][0] + g_gate_pre[i][1]
             + g_gate_post[i][0] + g_gate_post[i][1];
    fprintf(stderr, "[GATE] park_events=%u parked=%u during_last_park=%u\n",
            g_park_events, g_parked, tot - g_gate_snap);
    for (i = 0; i < 5; i++)
        fprintf(stderr, "[GATE] %-14s pre=%u/%u post=%u/%u\n", nm[i],
                g_gate_pre[i][0], g_gate_pre[i][1],
                g_gate_post[i][0], g_gate_post[i][1]);
}

/* THROWAWAY: called from the icall path when an indirect call resolves to
 * sub_0005A3C0 -- the single-pointer callback above the stall chain. */
void dah_icall_watch(uint32_t va, uint32_t site)
{
    (void)va;
    dah_dq(site, 6);
}

/* THROWAWAY: find the true guest VA of the single pointer to sub_0005A3C0 by
 * scanning the image region of guest RAM. The XBE header is XOR-encrypted, so the
 * file-offset -> VA mapping cannot be read from the file. */
void dah_scan_5a3c0(void)
{
    extern ptrdiff_t g_xbox_mem_offset;
    uint32_t va;
    int n = 0;
    if (!g_xbox_mem_offset) { fprintf(stderr, "[SCAN] ram not mapped\n"); return; }
    for (va = 0x00001000u; va < 0x00400000u && n < 16; va += 4) {
        if (*(volatile uint32_t *)((uintptr_t)va + (uintptr_t)g_xbox_mem_offset) == 0x0005A3C0u) {
            fprintf(stderr, "[SCAN] ptr to 5A3C0 at VA %08X\n", va);
            n++;
        }
    }
    fprintf(stderr, "[SCAN] total %d\n", n);
}

/* THROWAWAY: dump the neighbourhood of the callback pointer so the table's shape is
 * visible: how many entries, what else lives there, and whether the object seen at
 * the sub_000DAEC0 entry (0x0022B510) is part of it. */
void dah_dump_cbtable(void)
{
    extern ptrdiff_t g_xbox_mem_offset;
    uint32_t va;
    if (!g_xbox_mem_offset) return;
    for (va = 0x0022B4F0u; va <= 0x0022B580u; va += 4) {
        uint32_t v = *(volatile uint32_t *)((uintptr_t)va + (uintptr_t)g_xbox_mem_offset);
        fprintf(stderr, "[TBL] %08X = %08X%s", va, v,
                v == 0x0005A3C0u ? "   <-- callback to sub_0005A3C0" : "");
        if (va == 0x0022B510u) fprintf(stderr, "   <-- object seen at DAEC0 entry");
        fprintf(stderr, "\n");
    }
}

/* THROWAWAY: called from the fatal signal handler so a crashing run still reports
 * exact totals. fprintf from a handler is not strictly async-signal-safe; this is a
 * diagnostic on a process that is about to die anyway. */
void dah_diag_dump(void)
{
    dah_cnt_dump();
    dah_dq_dump();
    dah_gate_dump();
    dah_scan_5a3c0();
    dah_dump_cbtable();
}

static void dah_dq_dump(void)
{
    int i;
    for (i = 0; i < dah_dq_n; i++)
        fprintf(stderr, "[DQ] FINAL q=%08X site=%u n=%u\n",
                dah_dq_t[i].q, dah_dq_t[i].site, dah_dq_t[i].n);
}
static unsigned dah_cnt_v[15];

/* THROWAWAY: poor-man's watchpoint on the consumer's arena cursor. The bump
 * allocator's walk is the thing under test -- its steps should be comparable to
 * the entry-table offsets (0x580, 0x700, 0x880, ...). Polling a known guest
 * address avoids the line-attribution problems in the lifted code. */
static void dah_cursor_watch(void)
{
    static uint32_t last;
    uint32_t v = DAH_MEM32(0x811F1114u);
    if (v != last) {
        fprintf(stderr, "[CUR] %08X -> %08X (delta %d)\n", last, v,
                (int)(v - last));
        last = v;
    }
}

static void dah_cnt_dump(void)
{
    dah_cursor_watch();
    fprintf(stderr, "[CNT] enq=%u/%u/%u/%u/%u deq=%u/%u rel=%u flg=%u/%u calls=%u\n",
            dah_cnt_v[4], dah_cnt_v[10], dah_cnt_v[11], dah_cnt_v[12], dah_cnt_v[13],
            dah_cnt_v[0] + dah_cnt_v[9], dah_cnt_v[14], dah_cnt_v[3],
            dah_cnt_v[1], dah_cnt_v[7], dah_cnt_v[2]);
}
void dah_cnt(int which)
{
    static int armed;
    static unsigned laststate, lastcalls, lines;
    unsigned state = 0, i;
    dah_cnt_v[which]++;
    if (!armed) { armed = 1; atexit(dah_cnt_dump); atexit(dah_dq_dump); }
    /* Sum everything EXCEPT `calls` (index 2), which climbs forever and would
     * flood the log. Also emit every 1000 calls so the tail always shows the
     * frozen state with `calls` still moving. */
    for (i = 0; i < 15; i++) if (i != 2) state += dah_cnt_v[i];
    if (lines < 3000 && (state != laststate ||
                         dah_cnt_v[2] - lastcalls >= 1000)) {
        laststate = state; lastcalls = dah_cnt_v[2]; lines++;
        dah_cnt_dump();
    }
}

/* THROWAWAY: consumer queue depth, printed only on change */
void dah_q_probe(uint32_t pend, uint32_t c2)
{
    static uint32_t lp = 0xFFFFFFFFu, lc = 0xFFFFFFFFu;
    static unsigned n;
    if ((pend != lp || c2 != lc) && n++ < 500) {
        fprintf(stderr, "[Q] pending=%u c13C0=%u\n", pend, c2);
        lp = pend; lc = c2;
    }
}

/* THROWAWAY: base + record offset that produced the bad resource.
 * Prints the consumer too: field 0x14 of it is the arena base, so consumer+0x14
 * is the address to watchpoint in order to catch the writer. */
/* THROWAWAY: every guest address still holding a pointer to the recycled block.
 * gdb's `find` over 64 MB takes minutes through ptrace; in C it is milliseconds.
 * A hit list this small means one owner; a long list means a pool-wide reference. */
static void dah_find_ptrs_to(uint32_t target, uint32_t lo, uint32_t hi, int max)
{
    int found = 0, scanned = 0;
    for (uint32_t a = lo; a + 4 <= hi; a += 4) {
        scanned++;
        if (DAH_MEM32(a) == target) {
            if (found < max)
                fprintf(stderr, "[PTR] %08X -> %08X\n", a, target);
            found++;
        }
    }
    fprintf(stderr, "[PTR] %d hits for %08X over %d dwords\n", found, target, scanned);
}

/* THROWAWAY: guest address of the entry's arena-offset field, so it can be
 * watchpointed. The entry passed the validity guard but its offset reads 0. */
void dah_rec_addr_probe(uint32_t addr)
{
    static unsigned n;
    if (n++ < 8)
        fprintf(stderr, "[RECA] #%u offset_field=%08X value=%08X\n", n, addr,
                DAH_MEM32(addr));
    /* THROWAWAY EXPERIMENT: entries 1..7 form a strict +0x180 progression that
     * back-extrapolates to 0x400 for entry 0, which currently reads 0. Force it
     * and see whether the level loads. Falsifiable: if the crash survives, the
     * zero-offset reading is not the cause. DAH_FIXENTRY=1 to enable. */
    if (getenv("DAH_FIXENTRY") && addr == 0x828A08B0u && DAH_MEM32(addr) == 0) {
        DAH_MEM32(addr) = 0x400u;
        fprintf(stderr, "[RECA-FIX] %08X := 00000400 (readback %08X)\n", addr,
                DAH_MEM32(addr));
    }
}

/* THROWAWAY EXPERIMENT, applied at the consumer's own read so no address aliasing
 * can hide it: entry[0]'s arena offset reads 0 where the +0x180 progression of
 * entries 1..7 says 0x400. Force it and see if the level loads. DAH_FIXENTRY=1. */
/* THROWAWAY, and it did not pay off: instrumenting the two stores in sub_000DA4D0
 * that the gdb line attribution implicated showed a hot generic routine (many heap
 * destinations, small decreasing values, plus a fixed stack slot 0x00F7FD70), not
 * a dedicated builder of the bad object. Removed from the lifted code; kept here
 * so the negative result is not mistaken for a missing probe. */
void dah_ctor_probe(uint32_t dest, uint32_t val)
{
    (void)dest; (void)val;
}

/* THROWAWAY, negative result: instrumented at the call to sub_000DA190 to test
 * whether the 32 seen in obj->[0xC] was this routine's capacity cap. It was not:
 * returns were 4..18 over the first 40 calls and the cap was never reached. The
 * cmp eax,0x20 near the store is real, but it is not where this 32 came from.
 * Removed from the lifted code; kept as a stub so the negative is not read as an
 * untried idea. */
void dah_ret_probe(uint32_t v)
{
    (void)v;
}

/* THROWAWAY: the value the lock-and-allocate actually returns to the resource loop.
 * The fast path (sub_000DA4D0) never produced the bad pointer, so this catches the
 * fallback path's result -- the last hop before it becomes a memset destination. */
void dah_vt_result(uint32_t r)
{
    if (r >= 0xFD000000u) {
        fprintf(stderr, "[VTR] lock-and-allocate returned %08X (obj=%08X obj+0x98=%08X)\n",
                r, dah_lock_obj, DAH_MEM32(dah_lock_obj + 0x98));
        fflush(stderr);
    }
}

/* THROWAWAY: the strncpy-style routine that faults. Logs source, destination and the real
 * return address, because the crash report's frame attribution for this site was wrong. */
void dah_str_probe(uint32_t src, uint32_t dst, uint32_t guest_esp)
{
    static unsigned n = 0;
    if (src >= 0xFD000000u || dst >= 0xFD000000u || src == dst) {
        fprintf(stderr, "[STR %u] src=%08X dst=%08X ret=%08X\n", ++n, src, dst,
                DAH_MEM32(guest_esp));
        fflush(stderr);
    }
}

/* THROWAWAY: byte-wise copy store, logged only when it targets the dispatcher's gate
 * halfword (consumer+0x10). Goes to the same unbuffered stderr as the dispatcher probe,
 * so ordering against the dispatcher's READ is trustworthy -- unlike interleaving gdb
 * watchpoint output with program output, which is buffering-dependent. */
void dah_gate_wr(uint32_t dest)
{
    if (dest == 0x811F1110u || dest == 0x811F1111u)
        fprintf(stderr, "[GW] write to %08X (gate halfword)\n", dest);
}

/* EXPERIMENT: the dispatcher's gate decides whether the relocation pass is applied at the
 * block head or at base+size+status (the tail). The gate value is loaded data and was seen to
 * vary between runs. DAH_FORCEBASE=1 forces the head path for the stream whose descriptor is
 * the consumer object, to test whether the negative gate value is the defect. */
void dah_disp_gate(uint32_t *status, uint32_t desc)
{
    static int inited = -1;
    if (inited < 0) inited = getenv("DAH_FORCEBASE") != NULL;
    if (inited && desc == 0x811F1100u && (int16_t)*status < 0) {
        fprintf(stderr, "[FORCEBASE] gate %04X -> 0 for desc %08X\n",
                (unsigned)(uint16_t)*status, desc);
        fflush(stderr);
        *status = 0;
    }
}

/* THROWAWAY: the stream dispatcher gates on a 16-bit status in the stream descriptor.
 * A stream whose status is the 0xFFFE sentinel is skipped, so its records never get a
 * table. Log status/descriptor/table-base and tally the sentinels. */
void dah_disp_probe(uint32_t status, uint32_t desc, uint32_t table)
{
    static unsigned n, sent, neg, pos;
    n++;
    if (status == 0xFFFFFFFEu) sent++;
    else if ((int32_t)status < 0) neg++;
    else pos++;
    if (n <= 30)
        fprintf(stderr, "[DISP] #%u status=%08X desc=%08X table=%08X  [d0=%08X d4=%08X d8=%08X dC=%08X d14=%08X]\n",
                n, status, desc, table,
                DAH_MEM32(desc - 4), DAH_MEM32(desc), DAH_MEM32(desc + 4),
                DAH_MEM32(desc + 8), DAH_MEM32(desc + 0x14));
    if (n == 30 || status == 0xFFFFFFFEu)
        fprintf(stderr, "[DISP] tally n=%u sentinel=%u negative=%u nonneg=%u\n",
                n, sent, neg, pos);
}

/* THROWAWAY: the table installer. Healthy records get their +8 filled here; the bad
 * record never appears, which is the actual defect. */
/* DIAGNOSTIC: DAH_SKIPALIAS=1 makes the resource loop skip a record whose table span
 * overlaps the record itself. That layout is arithmetically impossible for a real record:
 * it means the "table" is not a table (measured: a heap chunk header 60 bytes below a
 * 32-entry record, so index 17 lands on the record's own table-pointer field). Skipping
 * uses the same exit the existing bound<=0 case uses, so it is a no-op record. */
/* DIAGNOSTIC: DAH_FIXTBL=1 supplies the table pointer the record was never given.
 * The value is the first real table the installer wrote for this stream's region. If the
 * hypothesis "the defect is a missing store" is right, this should let the level load. */
/* DIAGNOSTIC: DAH_ZEROTBL=1 makes a record whose +8 aliases the record itself read as an
 * EMPTY table, so the resource loop walks `bound` null entries and moves on.
 *
 * Why this is the right discriminator now:
 *   - all six relocation tables are applied in full (per-table tally: 90271 declared, 90271
 *     processed) and the big table's destination span tops out at 0x8181B088, so relocation
 *     provably never touches the farm arena -- the missing +8 is not a dropped fixup;
 *   - DAH_SKIPALIAS=1 skips record 0 and record 1 immediately reads bound=272781C3, so the
 *     whole array is stale allocator linkage, not one bad record;
 *   - the loop already treats a null table entry as "nothing to do" (loc_000F0A31 skips on a
 *     zero entry), so a zeroed table is a well-defined no-op rather than a fabrication.
 * If the level loads with zeroed tables, the record CONTENT is the only blocker and we hunt
 * the fill. If it still dies somewhere else, we have more than one bug and stop chasing this.
 *
 * Scratch comes from the top of the farm arena, below its declared end, one page per distinct
 * bound, zeroed on first use. */
void dah_fix_tbl(uint32_t obj)
{
    static int on = -1;
    static uint32_t scratch_next;
    static struct { uint32_t n, addr; } pool[16];
    static int pool_n;
    static unsigned fired;
    uint32_t t, n, sp;
    int i;

    if (on < 0) {
        on = getenv("DAH_ZEROTBL") != NULL;
        scratch_next = 0x827F0000u;
    }
    if (!on || fired > 200u) return;

    n = DAH_MEM32(obj + 0xC);
    t = DAH_MEM32(obj + 8);
    if (n == 0u || n > 4096u) return;
    /* Only the aliasing case: a table that reaches back into the record it belongs to. */
    if (!(t < obj && t + (uint64_t)n * 4u > obj)) return;

    sp = 0;
    for (i = 0; i < pool_n; i++)
        if (pool[i].n == n) { sp = pool[i].addr; break; }
    if (sp == 0 && pool_n < 16 && scratch_next > 0x82410000u) {
        uint32_t j;
        sp = scratch_next - n * 4u;
        for (j = 0; j < n; j++) DAH_MEM32(sp + j * 4u) = 0u;
        scratch_next = sp - 0x10u;
        pool[pool_n].n = n;
        pool[pool_n].addr = sp;
        pool_n++;
    }
    if (sp == 0) return;

    DAH_MEM32(obj + 8) = sp;
    if (fired++ < 24)
        fprintf(stderr, "[ZEROTBL] record=%08X bound=%u stale=%08X -> zeroed table %08X\n", obj, n,
                t, sp);
    fflush(stderr);
}

int dah_bad_layout(uint32_t table, uint32_t bound, uint32_t obj)
{
    static int inited = -1;
    if (inited < 0) inited = getenv("DAH_SKIPALIAS") != NULL;
    if (!inited || bound == 0) return 0;
    if (table >= obj) return 0;                       /* table above the record: normal */
    if (table + (uint64_t)bound * 4u <= obj) return 0; /* table ends before the record */
    fprintf(stderr, "[SKIPALIAS] record=%08X table=%08X bound=%u -> table span reaches the record\n",
            obj, table, bound);
    return 1;
}

/* DIAGNOSTIC: DAH_SKIPBAD=1 lets the resource loop survive a fill whose destination was
 * never relocated, so we can see whether the relocation pass later reaches that record. */
int dah_skip_bad(uint32_t dest)
{
    static int inited = -1;
    if (inited < 0) inited = getenv("DAH_SKIPBAD") != NULL;
    if (!inited || dest < 0xFD000000u) return 0;
    fprintf(stderr, "[SKIPBAD] skipped fill into %08X\n", dest);
    return 1;
}

uint32_t g_bigcount = 0;    /* big-table entries processed so far */

/* TEMP-MEASURE: per-relocation-table accounting, file scope so the periodic tally can see it. */
#define DAH_MAXTAB 24
struct dah_tbl {
    uint32_t cont, decl, done;
};
static struct dah_tbl g_tbl[DAH_MAXTAB];
static int g_tbl_n;

void dah_tbl_tally(uint32_t n)
{
    int i;
    uint32_t d = 0, p = 0;
    for (i = 0; i < g_tbl_n; i++) { d += g_tbl[i].decl; p += g_tbl[i].done; }
    fprintf(stderr, "[RTAB-TALLY] n=%u tables=%d declared=%u processed=%u %s\n", n, g_tbl_n, d, p,
            p == d ? "(all applied)" : "*** ENTRIES DROPPED ***");
    for (i = 0; i < g_tbl_n; i++)
        if (g_tbl[i].done != g_tbl[i].decl)
            fprintf(stderr, "[RTAB-TALLY]   table %08X declared=%u processed=%u\n", g_tbl[i].cont,
                    g_tbl[i].decl, g_tbl[i].done);
    fflush(stderr);
}

uint32_t g_bigspan_hi = 0;      /* highest destination the big relocation table has written */
uint32_t g_bigspan_lo = 0xFFFFFFFFu;

void dah_tbl_probe(uint32_t dest, uint32_t val, uint32_t cont, uint32_t count)
{
    static unsigned n;
    static uint32_t hi;
    n++;
    if (dest > hi)
        hi = dest;
    if (n % 15000u == 0u)
        dah_tbl_tally(n);
    /* One line per distinct relocation table: base, declared count, and how many entries
     * this pass has written so far for it. Compares the healthy section against this one. */
    {
        static uint32_t last_cont = 0xFFFFFFFFu;
        static unsigned seen = 0;
        /* TEMP-MEASURE: declared vs processed, per relocation table. The six tables that appear
         * declare 3437+19806+2373+3529+54+61072 = 90271 fixups, but the installer was counted at
         * only 69398 when the healthy record was installed. If a table stops short of its declared
         * count, its later entries -- which is where the farm's records would be -- are dropped. */
        int si;
        for (si = 0; si < g_tbl_n; si++)
            if (g_tbl[si].cont == cont) { g_tbl[si].done++; break; }
        if (si == g_tbl_n && g_tbl_n < DAH_MAXTAB) {
            g_tbl[g_tbl_n].cont = cont; g_tbl[g_tbl_n].decl = count; g_tbl[g_tbl_n].done = 1;
            g_tbl_n++;
        }
        if (cont != last_cont && seen < 60) {
            seen++;
            if (g_tbl_n >= 2)
                fprintf(stderr, "[RTAB] table %08X CLOSED declared=%u processed=%u %s\n",
                        g_tbl[g_tbl_n - 2].cont, g_tbl[g_tbl_n - 2].decl, g_tbl[g_tbl_n - 2].done,
                        g_tbl[g_tbl_n - 2].done == g_tbl[g_tbl_n - 2].decl
                            ? "complete" : "*** SHORT ***");
            last_cont = cont;
            fprintf(stderr, "[RTAB] tid=%d table=%08X count=%u  first_dest=%08X first_val=%08X\n",
                    dah_tid(), cont, count, dest, val);
        }
        (void)si;
        /* Is the bad record inside the big table's relocated span at all? */
        if (cont == 0x823DA000u) {
            uint32_t lo = g_bigspan_lo, hi2 = g_bigspan_hi;
            g_bigcount++;
            if (dest < g_bigspan_lo) g_bigspan_lo = dest;
            if (dest > g_bigspan_hi) g_bigspan_hi = dest;
            lo = g_bigspan_lo; hi2 = g_bigspan_hi;
            if (dest == 0x8207C808u)
                fprintf(stderr, "[RTAB] *** big table DOES relocate 0x8207C808 -> %08X\n", val);
            /* Is the arena block's ADDRESS itself a relocation value? If some fixup writes
             * 0x8207C800 into a descriptor, the descriptor was pointed into the runtime arena
             * by the load, and the record there was never meant to be relocated. */
            if (val == 0x8207C800u)
                fprintf(stderr, "[RTAB] *** big table WRITES the address 8207C800 into %08X\n",
                        dest);
            if (n % 20000 == 0)
                fprintf(stderr, "[RTAB] big table span so far: %08X .. %08X (contains 8207C808: %s)\n",
                        lo, hi2, (dest >= lo && dest <= hi2) ? "?" : "no");
        }
    }
    if (dest >= 0x8207C800u && dest < 0x8207C900u)
        fprintf(stderr, "[TBL] HIT  %08X = %08X (n=%u)\n", dest, val, n);
    else if (dest >= 0x82C02000u && dest < 0x82C03000u)
        fprintf(stderr, "[TBL] OFFSETPATH %08X = %08X (n=%u)\n", dest, val, n);
    else if (dest == 0x8176E008u) {
        unsigned i;
        fprintf(stderr, "[TBL] healthy record table installed: %08X = %08X (n=%u)\n", dest, val, n);
        fprintf(stderr, "[TBL]   container=%08X count=%u  cont[0..0x1C]:", cont, count);
        for (i = 0; i <= 0x1C; i += 4)
            fprintf(stderr, " %08X", DAH_MEM32(cont + i));
        fprintf(stderr, "\n");
    }
    /* Report the highest destination reached, so we can see whether the installer ever
     * worked on addresses at or beyond the bad block. */
    if (hi >= 0x8207C800u && hi < 0x8207C900u + 0x1000u) {
        static int once;
        if (!once) { once = 1; fprintf(stderr, "[TBL] highest dest seen = %08X\n", hi); }
    }
}

/* THROWAWAY: the allocator's arithmetic is correct, so its input base is what
 * overlaps the lock-free list head at 0x8207C800. Log block start and the arena's
 * own cursor fields, and flag the call that produces the bad base. */
/* DIAGNOSTIC: the value handed to the allocator's grant call at loc_000DE5BA.
 *
 * MISNAMED AT FIRST: it was written to capture a requested SIZE. It is not a size. It fires
 * ONCE, with 0x81DFA800, while the block probe fires 12 times -- so this call installs the
 * ARENA BASE and the blocks are carved elsewhere. Renamed to say so.
 *
 * Useful property: it answers "did the recompiler hand this arena to the game?" without any
 * unit interpretation. It did not -- see docs/newgame-plan.md. */
void dah_arena_base_probe(uint32_t v)
{
    static unsigned n;
    n++;
    fprintf(stderr, "[ARENA] #%u arena base installed = %08X\n", n, v);
}

/* TEMP-MEASURE 2026-12-01 -- the level-load completion poll, ported from the reference DAH
 * recompilation (references/Destroy-All-Humans-2005-Static-Recompilation/.../recomp_0009.c,
 * sub_000DB450 immediately after the icall through MEM32(edx+0x60)).
 *
 * It is a state machine, not a flag: their working runs walk six DISTINCT results and then
 * commit. Their stuck levels return one value unchanged for dozens of calls while nothing draws.
 *
 *  working: 00000001, 0025CF01, 0025DB01, 0025E701, 00274500, 0025F301 -> committed after #6
 *  stuck:   00000001, 0025CF01, 0025DB01, 00000000, 0025E701, 00274500 -> 00274500 forever
 *
 * Those handles sit in the same 0x0025xxxx heap region as our five per-package arena objects
 * (0025CFE4, 0025DBE8, 0025E7EC, 0025F3F0), so this polls the same handover we watched being
 * constructed -- and it is the step our load actually fails in. */
void dah_finish_ready(uint32_t result, uint32_t thisp, uint32_t esp)
{
    static uint32_t n;
    ++n;
    if (n <= 64u || (n % 10000u) == 0u) {
        const uint32_t vtbl = DAH_MEM32(thisp);
        fprintf(stderr, "[FINISH-READY] call=%u result=%08X this=%08X vtbl=%08X handler=%08X "
                        "st4A28=%08X st4A30=%08X\n",
                n, result, thisp, vtbl, DAH_MEM32(vtbl + 0x60), DAH_MEM32(thisp + 0x4A28),
                DAH_MEM32(thisp + 0x4A30));
        fflush(stderr);
    }
}

/* TEMP-MEASURE 2026-12-01 -- who hands the poll its result.
 * The poll returns a stream of 0x0025xxxx handles; we want the producer, so log every
 * write into the object's cursor/state words while the handover is running. */
void dah_ready_state(uint32_t thisp, uint32_t off, uint32_t val, uint32_t esp)
{
    fprintf(stderr, "[READY-W] this=%08X +0x%X = %08X (st=%08X)\n", thisp, off, val,
            DAH_MEM32(thisp + 0x4A30));
    fflush(stderr);
}

void dah_alloc_probe(uint32_t start, uint32_t cur, uint32_t mask)
{
    static unsigned n;
    n++;
    /* TEMP-MEASURE: dump EVERY carve grant, not the first 12. The grant list plus the next
     * grant's start gives each block's extent, which is what we need to decide whether the
     * lock-and-allocate blocks at 8207C7D0/8207C820 really sit inside carve block #6 -- and,
     * more importantly, whether the HEALTHY records (825CD600, bound=7, table above it) are
     * carve grants too. If they are, arena residency is not the defect and only this one
     * block is wrong. */
    if (start == 0x8207C800u)
        fprintf(stderr, "[ALLOC] #%u BAD base: start=%08X arena_cur=%08X mask=%08X\n",
                n, start, cur, mask);
    else
        fprintf(stderr, "[ALLOC] #%u start=%08X arena_cur=%08X mask=%08X\n", n, start, cur, mask);
}

uint32_t dah_rec_fix(uint32_t off)
{
    static int on = -1;
    if (on < 0)
        on = getenv("DAH_FIXENTRY") != NULL;
    if (on && off == 0) {
        fprintf(stderr, "[FIX] offset 0 -> 0x400\n");
        return 0x400u;
    }
    return off;
}

void dah_rec_probe(uint32_t off, uint32_t base, uint32_t consumer)
{
    if (off + base != 0x8207C800u)
        return;
    fprintf(stderr, "[REC] off=%08X base=%08X res=%08X consumer=%08X watch=%08X\n",
            off, base, off + base, consumer, consumer + 0x14);
    /* gdb watchpoints are unavailable here, so identify the consumer by its
     * header instead: dword 0 is the vtable, and a vtable constant is greppable
     * in the lifted code, which names the constructor that writes +0x14. */
    fprintf(stderr, "[RECH] c+0=%08X c+4=%08X c+8=%08X c+C=%08X c+10=%08X"
                    " c+14=%08X c+18=%08X c+1C=%08X c+20=%08X c+24=%08X c+28=%08X\n",
            DAH_MEM32(consumer), DAH_MEM32(consumer + 4), DAH_MEM32(consumer + 8),
            DAH_MEM32(consumer + 0xC), DAH_MEM32(consumer + 0x10),
            DAH_MEM32(consumer + 0x14), DAH_MEM32(consumer + 0x18),
            DAH_MEM32(consumer + 0x1C), DAH_MEM32(consumer + 0x20),
            DAH_MEM32(consumer + 0x24), DAH_MEM32(consumer + 0x28));
    dah_find_ptrs_to(consumer, 0x00010000u, 0x10000000u, 40);   /* image, low heap, stack */
    dah_find_ptrs_to(consumer, 0x80000000u, 0x84000000u, 40);   /* physical RAM mirror */
}

/* THROWAWAY: the getter that produced the bad resource; prints only the culprit */
void dah_get_probe(uint32_t cont, uint32_t table, uint32_t entry)
{
    uint32_t res = entry + DAH_MEM32(cont);
    if (res == 0x8207C800u)
        fprintf(stderr, "[GET] cont=%08X base=%08X table=%08X entry=%08X res=%08X\n",
                cont, DAH_MEM32(cont), table, entry, res);
}

/* THROWAWAY: the loop walks an array: base = ebp+0x24, count = ebp+0x28, and a
 * stride read from the frame. The table pointer is written by design at X+8 by
 * sub_000F0CE0, so "table below object" is layout, not corruption. The question
 * is whether the walk lands on a real element. */
void dah_arr_probe(uint32_t base, uint32_t count, uint32_t stride)
{
    static unsigned n;
    if (n++ < 24) {
        unsigned i;
        fprintf(stderr, "[ARR] #%u base=%08X count=%u stride=%08X\n", n, base, count, stride);
        fprintf(stderr, "[ARR]   region base-0x40 .. base+0x60 (dwords, obj fields at +0):\n");
        for (i = 0; i < 8; i++) {
            uint32_t a = base - 0x40 + i * 8;
            fprintf(stderr, "[ARR]   %08X: %08X %08X %08X %08X\n", a,
                    DAH_MEM32(a), DAH_MEM32(a + 4), DAH_MEM32(a + 8), DAH_MEM32(a + 0xC));
        }
    }
}

/* THROWAWAY: who hands a resource to the loader, and from where */
void dah_res_probe(uint32_t res, uint32_t ra)
{
    static unsigned n;
    if (n++ < 300)
        fprintf(stderr, "[RES] #%u res=%08X ret=%08X\n", n, res, ra);
}

/* THROWAWAY: what does the slot loop think its bound is, and what is the header */
/* TEMP-MEASURE 2026-12-01: the two questions left after the double-booking was proven.
 *
 * (a) WHY IS ARENA A BUILT TWICE? Both constructions show an identical C stack (same function,
 *     same line 0021:11318), and sub_000DDE30 has exactly one call site, guarded. So either the
 *     enclosing routine runs twice or it loops. Count entries into the two frames the stack runs
 *     through (sub_000DC160, sub_000DAEC0) and compare with the 5 constructions.
 *
 * (b) WHAT IS A HEALTHY sub_000F09A0 RECORD? Every healthy instance has a non-zero +0x08 that
 *     points into the relocated image span (0x81242000..0x81C18E90); the failing one has a heap
 *     address there. Dump what +8 points AT, so the record's meaning is data rather than a guess. */
void dah_setup_count(uint32_t site)
{
    static unsigned n[4];
    if (site < 4) {
        n[site]++;
        if (n[site] <= 12)
            fprintf(stderr, "[SETUP] site=%u entry #%u\n", site, n[site]);
    }
}

static int dah_in_image_span(uint32_t a)
{
    return a >= 0x81242000u && a < 0x81C18E90u;
}

void dah_loop_probe(uint32_t obj, uint32_t bound, uint32_t frame)
{
    static unsigned n;
    static int scanned;
    if (n++ < 40)
        fprintf(stderr, "[LOOP] #%u obj=%08X bound=%u h0=%08X h4=%08X h8=%08X hC=%08X frame=%08X\n",
                n, obj, bound, DAH_MEM32(obj), DAH_MEM32(obj + 4),
                DAH_MEM32(obj + 8), DAH_MEM32(obj + 0xC), frame);
    /* TEMP-MEASURE (b): what a healthy record's +8 actually points at. */
    if (obj != 0x8207C800u && bound != 32u) {
        static unsigned nh;
        uint32_t t = DAH_MEM32(obj + 8);
        if (nh++ < 3) {
            int i;
            fprintf(stderr, "[REC] healthy obj=%08X bound=%u table=%08X in_image_span=%d\n",
                    obj, bound, t, dah_in_image_span(t));
            fprintf(stderr, "[REC]   obj+0x00..0x1C:");
            for (i = 0; i < 8; i++) fprintf(stderr, " %08X", DAH_MEM32(obj + (uint32_t)i * 4u));
            fprintf(stderr, "\n[REC]   table[0..7]:");
            if (t) for (i = 0; i < 8; i++) fprintf(stderr, " %08X", DAH_MEM32(t + (uint32_t)i * 4u));
            fprintf(stderr, "\n[REC]   h0:%08X h4:%08X\n", DAH_MEM32(obj), DAH_MEM32(obj + 4));
            fflush(stderr);
        }
    }
    /* Sample each frame AT ITS OWN ITERATION. Reading frames later is invalid: the
     * healthy frame objects get recycled and their fields then read as garbage. */
    {
        static uint32_t last_frame;
        if (frame && frame != last_frame) {
            last_frame = frame;
            fprintf(stderr, "[FRAME] %08X +08=%08X +0C=%u +10=%u +14=%08X +18=%08X"
                            " +20=%08X +24=%08X +28=%u\n",
                    frame, DAH_MEM32(frame + 0x8),
                    (*((volatile uint8_t *)((uintptr_t)(uint32_t)(frame + 0xCu)
                       + (uintptr_t)g_xbox_mem_offset))),
                    DAH_MEM32(frame + 0x10), DAH_MEM32(frame + 0x14),
                    DAH_MEM32(frame + 0x18), DAH_MEM32(frame + 0x20),
                    DAH_MEM32(frame + 0x24), DAH_MEM32(frame + 0x28));
            {
                uint32_t d = DAH_MEM32(frame + 0x14);
                fprintf(stderr, "[FRAME]   desc@%08X:", d);
                for (int q = 0; q < 8; q++) fprintf(stderr, " %08X", DAH_MEM32(d + q*4u));
                fprintf(stderr, "\n");
            }
        }
    }
    /* Whoever owns the lock-free list must hold a pointer to its head. Scan for
     * holders of the bad address once, at the moment we know it is bad. */
    if (obj == 0x8207C800u && !scanned) {
        scanned = 1;
        /* Head vs tail. If the tail block holds a sane (table, count) pair and the head does
         * not, the tail is the real record and the loop was handed the wrong end. */
        fprintf(stderr, "[VS] head @8207C800:");
        for (int i = 0; i < 8; i++) fprintf(stderr, " %08X", DAH_MEM32(0x8207C800u + i*4u));
        fprintf(stderr, "\n[VS] tail @82C02758:");
        for (int i = 0; i < 8; i++) fprintf(stderr, " %08X", DAH_MEM32(0x82C02758u + i*4u));
        fprintf(stderr, "\n[VS] tail-0x1C @82C0273C:");
        for (int i = 0; i < 8; i++) fprintf(stderr, " %08X", DAH_MEM32(0x82C0273Cu + i*4u));
        fprintf(stderr, "\n");
        /* Side-by-side: a healthy record that the same loop processed successfully. */
        fprintf(stderr, "[VS] healthy @8176E000:");
        for (int i = 0; i < 8; i++) fprintf(stderr, " %08X", DAH_MEM32(0x8176E000u + i*4u));
        fprintf(stderr, "\n[VS] healthy @8122D900:");
        for (int i = 0; i < 8; i++) fprintf(stderr, " %08X", DAH_MEM32(0x8122D900u + i*4u));
        fprintf(stderr, "\n[VS] healthy @8173F000:");
        for (int i = 0; i < 8; i++) fprintf(stderr, " %08X", DAH_MEM32(0x8173F000u + i*4u));
        fprintf(stderr, "\n");
        /* Is the FFFFFFFF a broad poison fill, or specific to this record? */
        /* The frame object that produced these records, vs a healthy one. */
        {
            static const uint32_t fr[6] = {0x81F0AA00u,0x81E62560u,0x81F236F0u,
                                           0x81F93490u,0x81F9BD70u,0x8208B590u};
            fprintf(stderr, "[VS] frame        +0C  +10  +14      +18      +24(array)");
            for (int k = 0; k < 6; k++)
                fprintf(stderr, "\n[VS]   %08X  %2u %4u %08X %08X %08X", fr[k],
                        (*((volatile uint8_t *)((uintptr_t)(uint32_t)(fr[k]+0xCu) + (uintptr_t)g_xbox_mem_offset))), DAH_MEM32(fr[k]+0x10),
                        DAH_MEM32(fr[k]+0x14), DAH_MEM32(fr[k]+0x18),
                        DAH_MEM32(fr[k]+0x24));
            fprintf(stderr, "\n");
        }
        fprintf(stderr, "[VS] BAD frame  @8208B590:");
        for (int i = 0; i < 10; i++) fprintf(stderr, " %08X", DAH_MEM32(0x8208B590u + i*4u));
        fprintf(stderr, "\n[VS] good frame @81F9BD70:");
        for (int i = 0; i < 10; i++) fprintf(stderr, " %08X", DAH_MEM32(0x81F9BD70u + i*4u));
        fprintf(stderr, "\n");
        fprintf(stderr, "[VS] wide around 8207C800:");
        for (int i = 0; i < 48; i++) {
            if (i % 8 == 0) fprintf(stderr, "\n  +%03X:", i * 4);
            fprintf(stderr, " %08X", DAH_MEM32(0x8207C7C0u + i * 4u));
        }
        fprintf(stderr, "\n");
    }
    if (0) if (obj == 0x8207C800u && !scanned) {
        scanned = 1;
        fprintf(stderr, "[SCAN] holders of 0x8207C800 (list head == resource record):\n");
        dah_find_ptrs_to(0x8207C800u, 0x00010000u, 0x10000000u, 40);
        dah_find_ptrs_to(0x8207C800u, 0x80000000u, 0x84000000u, 40);
        /* The record offset the loop needed was size+status = 0xB86000-168 = 0xB85F58.
         * If that value exists anywhere, the scan points at the field meant to hold it. */
        fprintf(stderr, "[SCAN] holders of the expected tail offset 0x00B85F58:\n");
        dah_find_ptrs_to(0x00B85F58u, 0x00010000u, 0x10000000u, 40);
        dah_find_ptrs_to(0x00B85F58u, 0x80000000u, 0x84000000u, 60);
    }
}

void dah_fill_probe(uint32_t dest, uint32_t obj, uint32_t idx)
{
    if (dest < 0xE0000000u) return;
    extern uint32_t g_bigspan_hi, g_bigspan_lo;
    fprintf(stderr, "[FILL] tid=%d dest=%08X stored=%08X store_base=%08X obj=%08X idx=%08X table=%08X\n",
            dah_tid(), dest, dah_stored, dah_storebase, obj, idx, DAH_MEM32(obj + 8));
    /* Ordering test: had the big relocation pass reached this record yet? */
    extern uint32_t g_bigcount;
    fprintf(stderr, "[ORDER] big-table span at this moment: %08X .. %08X   record=%08X  reached=%s\n",
            g_bigspan_lo, g_bigspan_hi, obj,
            (g_bigspan_hi >= obj) ? "YES" : "NO -- loop ran ahead of relocation");
    fprintf(stderr, "[ORDER] big-table entries processed: %u of 61072 (%.1f%%)\n",
            g_bigcount, 100.0 * (double)g_bigcount / 61072.0);
}

/* The vtable slot the lock's virtual call actually reached. The lifted guard
 * expects 0x000D97F0; if this differs, the guard missed and something else ran. */
void dah_lock_probe_vt(uint32_t vt) { dah_lock_vt = vt; }

/* THROWAWAY -- bisects sub_000D97F0's tail. The function returns ebx, not the
 * sub-call result, and the probe at loc_000D980F showed every sub-call returning
 * a good pointer. So ebx is reassigned somewhere in here. */
void dah_tail_probe(const char *w, uint32_t v)
{
    if (v < 0xE0000000u) return;
    fprintf(stderr, "[TAIL] %s -> %08X\n", w, v);
}

/* ── ICALL trace ring buffer ───────────────────────────────── */

/*
 * These globals are written by the RECOMP_ICALL macro (defined in
 * recomp_types.h) every time an indirect call is dispatched. When a
 * crash occurs, the VEH handler or recomp_icall_fail_log() can dump
 * the last 16 call targets to help you trace what happened.
 *
 * The runtime owns them: xbox_kernel defines all three in
 * src/kernel/xbox_memory_layout.c, and recomp_types.h declares them extern.
 * Declare, do not define -- a definition here as well is a duplicate symbol,
 * and a project copied from this template failed to link on all three:
 *
 *   xbox_memory_layout.obj : error LNK2005: g_icall_count already defined
 *                            in recomp_manual.obj
 */
extern volatile uint32_t g_icall_trace[16];
extern volatile uint32_t g_icall_trace_idx;
extern volatile uint64_t g_icall_count;

typedef void (*recomp_func_t)(void);

/* ── Register state (defined in xbox_memory_layout.c) ──────── */

extern __thread uint32_t g_eax;  /* RECOMP_TLS in recomp_types.h */
extern __thread uint32_t g_esp;   /* a plain extern here is a TLS/non-TLS
                                   * link mismatch once the symbol is used */
extern ptrdiff_t g_xbox_mem_offset;

/* ── Input: the title's own XInput ─────────────────────────── */

/*
 * Destroy All Humans! links the XDK's XInput statically. Its XInputGetState
 * lives at 0x002216B5 (XPP section) and reads a device object the console's USB
 * stack would have enumerated. Nothing enumerates here, so every poll reports
 * ERROR_DEVICE_NOT_CONNECTED -- 0x48F, which the lifted body sets into ebx on
 * its failure path -- and the title sits on PRESS START forever.
 *
 * Replace it with the toolkit's keyboard-as-pad, which is the pad a player on
 * this host actually has. RECOMP_KEYBOARD=1 turns the pad on; Enter is START.
 *
 * RECOMP_INPUT_TRACE=1 logs the first calls so the argument shapes can be
 * checked against a real run rather than inferred from the lift.
 */
#define DAH_XINPUT_GETSTATE_VA 0x002216B5u

int recomp_manual_override_count = 1;   /* read by RECOMP_ABI_CALL */
unsigned long recomp_manual_dispatch_calls;

static uint32_t g_dah_input_trace;
static uint32_t g_dah_input_calls;
static uint32_t g_dah_input_packet;
static uint32_t g_dah_input_prev;

static uint32_t g_dah_xio_open, g_dah_xio_close, g_dah_xio_set;

/* The chain that reaches XInputGetState is
 *   0x0005A468 -> 0x000F85D0 -> (tail) 0x000FFB50 -> 0x000FF520 -> XInputGetState
 * and only the first link is a RECOMP_ABI_CALL, so that is where the counter
 * goes: a zero here means the title's input poll is never entered at all.
 */
extern void sub_000F85D0(void);
extern void sub_000FF520(void);
extern void sub_000FF430(void);
extern void sub_000FF4F0(void);
extern void sub_000FFAF0(void);
static uint32_t g_dah_input_chain;
static uint32_t g_dah_c_ff520, g_dah_c_ff430, g_dah_c_ff4f0, g_dah_c_ffaf0;
#define DAH_WRAP(fn, ext, ctr) static void fn(void) { ctr++; ext(); }
DAH_WRAP(dah_wrap_ff520, sub_000FF520, g_dah_c_ff520)
/* sub_000FF430 walks the four ports and only opens the ones whose bit is set in
 * its first parameter, so the mask says whether the title ever asked for a pad.
 */
static void dah_wrap_ff430(void)
{
    g_dah_c_ff430++;
    fprintf(stderr, "[INPUT] input-init called once with port mask 0x%08X, second arg 0x%08X\n",
            DAH_MEM32(g_esp + 4), DAH_MEM32(g_esp + 8));
    fflush(stderr);
    sub_000FF430();
}
DAH_WRAP(dah_wrap_ff4f0, sub_000FF4F0, g_dah_c_ff4f0)
DAH_WRAP(dah_wrap_ffaf0, sub_000FFAF0, g_dah_c_ffaf0)
static void dah_count_input_chain(void)
{
    g_dah_input_chain++;
    sub_000F85D0();
}

/* Wrappers, not stubs: these are XPP entry points that clean their own
 * arguments, so a counter that merely returns corrupts the caller's stack.
 */
extern void XInputClose(void);
extern void XInputSetState(void);
static void dah_count_xinputclose(void)   { g_dah_xio_close++; XInputClose(); }
static void dah_count_xinputsetstate(void){ g_dah_xio_set++;   XInputSetState(); }

static void dah_input_report(void)
{
    if (getenv("RECOMP_INPUT_TRACE"))
        fprintf(stderr, "[INPUT] direct calls consulted the override table %lu times, "
                        "GetState=%u Open=%u Close=%u Set=%u chain=%u "
                        "ff520=%u ff430=%u ff4f0=%u ffaf0=%u\n",
                recomp_manual_dispatch_calls, g_dah_input_calls,
                g_dah_xio_open, g_dah_xio_close, g_dah_xio_set, g_dah_input_chain,
                g_dah_c_ff520, g_dah_c_ff430, g_dah_c_ff4f0, g_dah_c_ffaf0);
}

/* A run under `timeout` dies by signal, and atexit handlers do not run for a
 * signal death, so the counts would never print. Catch the two the harness
 * actually sends. */
static void dah_input_on_term(int sig)
{
    (void)sig;
    dah_input_report();
    _exit(0);
}

__attribute__((constructor)) static void dah_input_init(void)
{
    struct sigaction sa;
    g_dah_input_trace = getenv("RECOMP_INPUT_TRACE") ? 1u : 2u;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = dah_input_on_term;
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
}

/* Diagnostic: SDL and the toolkit install their own signal handlers over the
 * one above, so a timed run needs another way to report. Remove with the trace.
 */
static void *dah_input_watch(void *arg)
{
    (void)arg;
    for (;;) {
        sleep(15);
        dah_input_report();
    }
    return NULL;
}

__attribute__((constructor)) static void dah_input_watch_init(void)
{
    pthread_t th;
    if (!getenv("RECOMP_INPUT_TRACE")) return;
    if (pthread_create(&th, NULL, dah_input_watch, NULL) == 0)
        pthread_detach(th);
}

static void dah_XInputGetState(void)
{
    uint32_t a0 = DAH_MEM32(g_esp + 4);
    uint32_t a1 = DAH_MEM32(g_esp + 8);

    if (!g_dah_input_trace) {
        g_dah_input_trace = getenv("RECOMP_INPUT_TRACE") ? 1u : 2u;
        atexit(dah_input_report);
    }

    /* Log before anything can return early, or a title that polls with the pad
     * off looks identical to one that never polls at all. */
    if (g_dah_input_trace == 1 && g_dah_input_calls < 8) {
        fprintf(stderr, "[INPUT] XInputGetState a0=0x%08X a1=0x%08X\n", a0, a1);
        fflush(stderr);
    }
    g_dah_input_calls++;

    XBOX_INPUT_STATE st;
    memset(&st, 0, sizeof st);
    if (!xbox_InputKeyboardPoll(&st)) {
        g_eax = 0x48F;                    /* ERROR_DEVICE_NOT_CONNECTED */
        return;
    }

    /* A packet number that never changes reads as "no new input" to a title
     * that diffs it, which is the usual XInput idiom. Bump it whenever the
     * digital mask moves.
     */
    if (st.Gamepad.wButtons != g_dah_input_prev) {
        g_dah_input_prev = st.Gamepad.wButtons;
        g_dah_input_packet++;
        if (g_dah_input_trace == 1)
            fprintf(stderr, "[INPUT] pad -> buttons=0x%04X packet=%u size=%u\n",
                    st.Gamepad.wButtons, g_dah_input_packet,
                    (unsigned)sizeof st.Gamepad);
    }
    st.dwPacketNumber = g_dah_input_packet;

    if (!a1) { g_eax = 0x48F; return; }
    DAH_MEM32(a1 + 0) = st.dwPacketNumber;
    memcpy((void *)((uintptr_t)(uint32_t)(a1 + 4) + (uintptr_t)g_xbox_mem_offset),
           &st.Gamepad, sizeof st.Gamepad);
    g_eax = 0;                            /* ERROR_SUCCESS */
    g_esp += 12;   /* lift: `ret 8` -- 4 + 8 */
}

/* XGetDeviceChanges(ctx, pA, pB) -- the title only opens a port this reports as
 * newly connected. With no USB stack there is never a change to report, so it
 * always returns zero, no port is opened, and no poll ever follows: that is the
 * whole reason PRESS START never reacts. Report port 0 appearing once, then
 * settle to "nothing changed" the way a real console does after enumeration.
 */
static uint32_t g_dah_dev_announced;
static void dah_XGetDeviceChanges(void)
{
    uint32_t p2 = DAH_MEM32(g_esp + 8);
    uint32_t p3 = DAH_MEM32(g_esp + 12);
    uint32_t mask = g_dah_dev_announced ? 0u : 1u;
    /* Which of the two out slots the caller actually reads is worth knowing once;
     * the lift says both, so both are written and the trace says which was which.
     */
    if (g_dah_input_trace == 1)
        fprintf(stderr, "[INPUT] XGetDeviceChanges slots p2=0x%08X p3=0x%08X mask=%u\n",
                p2, p3, mask);
    if (p2) DAH_MEM32(p2) = mask;
    if (p3) DAH_MEM32(p3) = mask;
    g_dah_dev_announced = 1;
    g_eax = mask;
    /* The XPP entry points clean their own arguments. Without this the caller
     * finds the argument slots still under its return address and reads the
     * pointers it pushed as if they were the mask it asked for.
     */
    g_esp += 16;   /* lift: `ret 12` -- 4 for the guest return address + 12 args */
}

/* XInputOpen(ctx, port, 0, 0) -> a handle, not a status. The caller stores the
 * result in the port slot and reads zero as absent: the open path skips a port
 * whose slot is already non-zero, and the poll path only calls XInputGetState
 * when the slot is non-zero. Returning S_OK in the usual sense therefore reads
 * as failure, which is exactly why no poll ever followed. Hand back a distinct
 * non-zero handle per port.
 */
static void dah_XInputOpen(void)
{
    uint32_t port = DAH_MEM32(g_esp + 8);
    if (g_dah_input_trace == 1)
        fprintf(stderr, "[INPUT] XInputOpen port %u -> handle 0x%08X\n",
                port, 0x2A000000u + port);
    g_eax = 0x2A000000u + port;
    g_esp += 20;   /* lift: `ret 16` -- 4 + 16 */
}

/* ── D3D_BlockOnTime (0x001DF560) ────────────────────────────
 *
 * The title's menu freezes in a busy loop. D3D_BlockOnTime calls
 * KeWaitForSingleObject on a KEVENT the XDK built inside guest memory; that
 * address is not a host handle, so the wait returns STATUS_UNSUCCESSFUL
 * (eax=C0000001) at once and the caller retries -- 331,568 calls in one run,
 * one core at 100%, no frames. The toolkit documents this exact shape, down
 * to the register and the "the menu froze" outcome, and offers an opt-in fix
 * (RECOMP_TITLE_KEVENTS). That switch kills the title at boot here, because
 * what sets the event on hardware is the graphics interrupt and no interrupt
 * is ever delivered. The same documentation says to bridge the entry point
 * that owns the wait rather than synthesise interrupts, which is this.
 *
 * Returning immediately is honest, not a stub: there is nothing to wait for.
 * The watchdog dump taken during the freeze showed the pushbuffer fully
 * drained -- NV2A USER PUT == GET -- so the executor had already consumed
 * everything the title submitted. A caught-up device is exactly the case this
 * call is allowed to return for.
 *
 * SUPERSEDED (2026-12-04) -- OFF BY DEFAULT. Returning at once removed D3D's
 * only back-pressure: the title could lap the pushbuffer ring and reuse
 * buffers the executor had not consumed yet, which is the corruption behind
 * the artifacts/crashes. The real wait now works because dah_d3d_swmethod()
 * sets the KEVENT at dev+0x1DCC when the executor reaches NO_OPERATION(5),
 * as the GPU interrupt does on hardware. See docs/fresh-eyes-review.md and
 * docs/session-log-2026-12-04.md. DAH_BLOCK_ON_TIME=1 re-enables this
 * override for comparison only.
 */
static void dah_D3D_BlockOnTime(void)
{
    static unsigned long calls;

    if (calls++ == 0)
        fprintf(stderr, "[DAH] D3D_BlockOnTime bridged: returning D3D_OK, "
                        "the executor is already drained\n");
    g_eax = 0;             /* D3D_OK */
    g_esp += 12;           /* lift: `ret 8` -- 4 + 8 */
}

static int dah_block_on_time_enabled(void)
{
    static int v = -1;

    if (v < 0) {
        const char *e = getenv("DAH_BLOCK_ON_TIME");
        v = (e && *e == '1');   /* default OFF: the real wait is used */
    }
    return v;
}

/* ── Manual function overrides ─────────────────────────────── */

/*
 * Return a function pointer to override the given Xbox VA, or NULL
 * to fall through to the auto-generated dispatch table.
 *
 * This is called on every indirect call (RECOMP_ICALL) and every
 * direct call through the dispatch table, so keep it fast. A chain
 * of if-statements on uint32_t compiles to a simple comparison
 * sequence; for large override tables, consider a sorted array
 * with binary search.
 *
 * Examples of common override patterns:
 *
 *   // Trace wrapper: log entry/exit around the generated function
 *   extern void sub_00012345(void);
 *   static void traced_sub_00012345(void) {
 *       fprintf(stderr, "[TRACE] sub_00012345 entered, eax=0x%08X\n", g_eax);
 *       sub_00012345();
 *       fprintf(stderr, "[TRACE] sub_00012345 returned, eax=0x%08X\n", g_eax);
 *   }
 *
 *   // Stub: skip a function entirely (return 0 in eax)
 *   static void stub_00067890(void) {
 *       g_eax = 0;
 *   }
 *
 *   // Fix: replace a broken lifted function with correct C
 *   static void fixed_sub_000ABCDE(void) {
 *       // Read arguments from stack/registers per calling convention
 *       uint32_t arg1 = g_ecx;
 *       uint32_t arg2 = MEM32(g_esp + 4);
 *       // ... correct implementation ...
 *       g_eax = result;
 *   }
 */
recomp_func_t recomp_lookup_manual(uint32_t xbox_va)
{
    /* Diagnostic: is any link of the title's input chain reached at all? */
    switch (xbox_va) {
    case 0x000F85D0u: return dah_count_input_chain;
    case 0x000FF520u: return dah_wrap_ff520;
    case 0x000FF430u: return dah_wrap_ff430;
    case 0x000FF4F0u: return dah_wrap_ff4f0;
    case 0x000FFAF0u: return dah_wrap_ffaf0;
    case 0x00221584u: return dah_XGetDeviceChanges;
    case 0x00221653u: return dah_XInputOpen;
    case 0x002216A9u: return dah_count_xinputclose;
    case 0x00221728u: return dah_count_xinputsetstate;
    default: break;
    }
    if (xbox_va == DAH_XINPUT_GETSTATE_VA) return dah_XInputGetState;
    if (xbox_va == 0x001DF560u && dah_block_on_time_enabled())
        return dah_D3D_BlockOnTime;
    /*
     * TODO: Add your overrides here. Examples:
     *
     * if (xbox_va == 0x00012345) return traced_sub_00012345;
     * if (xbox_va == 0x00067890) return stub_00067890;
     * if (xbox_va == 0x000ABCDE) return fixed_sub_000ABCDE;
     */

    (void)xbox_va;
    return (recomp_func_t)0;
}

/* ── ICALL failure logging ─────────────────────────────────── */

/*
 * Called when RECOMP_ICALL cannot resolve a target address.
 * This usually means one of:
 *   - A vtable dispatch to an address not in the dispatch table
 *   - A function pointer loaded from uninitialized or corrupt memory
 *   - A kernel thunk address that the bridge doesn't handle
 *
 * During early bring-up you will see many of these. Most are harmless
 * (the ICALL macro pops the dummy return address and continues).
 * Focus on the ones that cause crashes or incorrect behavior.
 */
void recomp_icall_fail_log(uint32_t va)
{
    fprintf(stderr, "[ICALL] Failed to resolve VA 0x%08X (total calls: %llu)\n",
            va, (unsigned long long)g_icall_count);

    /* Dump last 16 call targets from the ring buffer */
    fprintf(stderr, "  Recent ICALL targets:\n");
    for (int i = 0; i < 16; i++) {
        int idx = (g_icall_trace_idx - 16 + i) & 15;
        if (g_icall_trace[idx])
            fprintf(stderr, "    [%2d] 0x%08X\n", i, g_icall_trace[idx]);
    }
    fflush(stderr);
}

/* An indirect call whose target is not code: a null or wild function pointer.
 *
 * Skipping these is right -- calling a data address is worse -- but skipping
 * them *silently* is not. They almost always arrive inside a loop, so the
 * symptom is a hang with no output rather than a diagnosable null vtable call.
 *
 * Rate-limited per address: a spin can produce millions of these, and the
 * useful information is which addresses occur, not how often.
 */
void recomp_icall_not_code_log(uint32_t va)
{
    enum { SLOTS = 16 };
    static uint32_t seen[SLOTS];
    static uint64_t hits[SLOTS];
    static int count;
    int i;

    for (i = 0; i < count; i++)
        if (seen[i] == va)
            break;
    if (i == count) {
        if (count == SLOTS)
            return;
        seen[count] = va;
        hits[count] = 0;
        count++;
    }
    hits[i]++;
    /* Report at 1, 10, 100, 1000 ... rather than once. A single line says a
     * wild pointer was skipped; the progression says it is being skipped in a
     * loop, which is the difference between a curiosity and the reason the
     * title is hung. */
    {
        uint64_t n = hits[i];
        while (n >= 10 && n % 10 == 0)
            n /= 10;
        if (n != 1)
            return;
    }
    /* The macro pushes the guest return address before dispatching, and only
     * pops it after this call, so [g_esp] right now is the guest VA of the
     * call site. Without it the line says "a null pointer was called"
     * somewhere in 431M calls; with it it names the call, and a null vtable
     * slot is nearly always one uninitialised structure away. */
    fprintf(stderr, "[ICALL] target 0x%08X is not code -- skipped %llu time(s) "
                    "(null or wild function pointer, at call #%llu) "
                    "caller=0x%08X esp=0x%08X\n",
            va, (unsigned long long)hits[i],
            (unsigned long long)g_icall_count,
            DAH_MEM32(g_esp), g_esp);
    /* And a shallow scan of the guest stack for anything that looks like a
     * return address, because one caller is often a leaf helper and the frame
     * above it is the interesting one. */
    {
        fprintf(stderr, "[ICALL]   stack:");
        for (uint32_t off = 0; off <= 64; off += 4) {
            uint32_t w = DAH_MEM32(g_esp + off);
            if (w >= 0x00010000u && w < 0x00280000u)
                fprintf(stderr, " 0x%08X", w);
        }
        fprintf(stderr, "\n");
    }
    fflush(stderr);
}

/* ── Untranslated instructions ───────────────────────────────────────────
 *
 * The lifter emits RECOMP_UNIMPL(text, va) at every instruction it has no
 * translation for, in place of the bare comment it used to leave. The
 * instruction is still a no-op; this only stops the omission being silent.
 * RECOMP_UNIMPL_TRAP=1 aborts at the first hit, at the guest address of the
 * cause rather than wherever the damage surfaces. */
#include <stdlib.h>

void recomp_unimpl(const char *text, uint32_t va)
{
    static int printed;
    const char *trap = getenv("RECOMP_UNIMPL_TRAP");
    int stop = trap && *trap && *trap != '0';

    if (printed < 50 || stop) {
        printed++;
        fprintf(stderr,
                "[UNIMPL] untranslated instruction REACHED: `%s` at 0x%08X"
                " (a no-op; set RECOMP_UNIMPL_TRAP=1 to stop here)\n",
                text, va);
        fflush(stderr);
    }
    if (stop) abort();
}

/* ── NV2A fence write-back mirroring (superseded, opt-in) ─────────────
 *
 * Crude predecessor of the back-end write semaphore below: it copies the
 * device's submitted-work counter into the word D3D_BlockOnTime polls, with no
 * reference to what the pushbuffer actually asked for. Kept only as a fallback
 * and for comparison runs; RECOMP_FENCE_EMU=1 turns it on.
 *
 * Title-specific: D3D_g_pDevice is at 0x1E8968 in this XBE, named by
 * XbSymbolDatabase. That is why this lives in the project and not the toolkit.
 */

#include <pthread.h>
#include <unistd.h>

/* Declared by the runtime; recomp_types.h cannot be included here because it
 * re-declares the register globals this file already provides. */
extern ptrdiff_t g_xbox_mem_offset;
#define FENCE_MEM32(addr) (*(volatile uint32_t *)((uintptr_t)(uint32_t)(addr) + g_xbox_mem_offset))

#define DAH_D3D_G_PDEVICE  0x1E8968u   /* D3D_g_pDevice: pointer to device obj */
#define DAH_DEV_PROGRESS   0x2Cu       /* submitted-work counter               */
#define DAH_DEV_WBPTR      0x30u       /* pointer to the write-back slot       */

static volatile int g_fence_run;

/* MEM32 adds g_xbox_mem_offset to whatever it is handed, so an unmapped
 * address segfaults instead of failing politely. The write-back slot lives in
 * the contiguous aperture (0x8080C000), so the window has to cover it while
 * still refusing the MMIO apertures at 0xFDxxxxxx. */
static int fence_addr_mapped(uint32_t a)
{
    return a >= 0x00010000u && a < 0xC0000000u;
}

static void *dah_fence_thread(void *arg)
{
    (void)arg;
    int logged = 0;

    while (g_fence_run) {
        uint32_t dev = FENCE_MEM32(DAH_D3D_G_PDEVICE);
        if (fence_addr_mapped(dev)) {
            uint32_t want = FENCE_MEM32(dev + DAH_DEV_PROGRESS);
            uint32_t slot = FENCE_MEM32(dev + DAH_DEV_WBPTR);
            if (fence_addr_mapped(slot) && FENCE_MEM32(slot) != want) {
                if (logged < 5) {
                    fprintf(stderr, "  [FENCE] write-back @0x%08X: 0x%X -> 0x%X\n",
                            slot, FENCE_MEM32(slot), want);
                    fflush(stderr);
                    logged++;
                }
                FENCE_MEM32(slot) = want;
            }
        }
        usleep(200);
    }
    return NULL;
}

void dah_fence_emu_start(void)
{
    pthread_t t;
    const char *off = getenv("RECOMP_FENCE_EMU");

    /* Superseded by the back-end write semaphore below, which writes what the
     * title asked for instead of what its counter says. Opt-in now, kept only
     * as a fallback and for comparison runs. */
    if (!off || *off != '1') {
        fprintf(stderr, "  [FENCE] write-back mirroring off (superseded by the"
                " back-end semaphore; RECOMP_FENCE_EMU=1 to force)\n");
        return;
    }
    if (g_fence_run) return;

    g_fence_run = 1;
    if (pthread_create(&t, NULL, dah_fence_thread, NULL) != 0) {
        g_fence_run = 0;
        fprintf(stderr, "  [FENCE] could not start write-back thread\n");
        return;
    }
    pthread_detach(t);
    fprintf(stderr, "  [FENCE] write-back emulation active (D3D_g_pDevice @0x%08X)\n",
            DAH_D3D_G_PDEVICE);
    fflush(stderr);
}

/* ── NV2A back-end write semaphore ────────────────────────────────────
 *
 * D3D_BlockOnTime spins on a word in guest RAM that only the GPU writes:
 *
 *     edx = [dev+0x30];  esi = [dev+0x2C];  eax = esi - want
 *     do { ecx = [edx]; } while (eax < esi - ecx);     // until [edx] >= want
 *
 * Measured here (gdb, guest memory): dev = 0x1E8970, the word it polls is
 * 0x8080C000, it sat at 3, and the title wanted 5. Nothing moved it, so boot
 * stopped in D3D_KickOffAndWaitForIdle inside Direct3D_CreateDevice.
 *
 * The title already says what the value should be. Each kick ends with
 * NV097_BACK_END_WRITE_SEMAPHORE_RELEASE (subchannel 0, method 0x1D70)
 * carrying the value, preceded by NV097_SET_SEMAPHORE_OFFSET (0x1D6C) which
 * this title sets to 0 -- the first init pushbuffer (physical 0x80D000..
 * 0x80D280) ends `sub0 m=0x1D70 param=0x00000005`, which is exactly the 5 the
 * wait needed. Poking 5 into the word with gdb walked the guest straight on to
 * D3DDevice_SetRenderState_CullMode, so the wait and the release are the same
 * handshake seen from the two ends.
 *
 * The toolkit's pushbuffer executor already implements the release; it only
 * needs to be told where the semaphore lives, because on real hardware the
 * address comes from a DMA object the executor does not resolve through RAMIN
 * (see nv2a_backend.h). The device struct holds that pointer, and reading it
 * is title-specific, so it belongs here and not in the toolkit.
 *
 * This is deliberately not the mirror above: the value written is the title's
 * own release, in pushbuffer order, so the semaphore and the kick marker's
 * fence bits tell the same story. Mirroring the submitted counter instead is
 * what the toolkit's comment at nv2a_pb_exec_method warns about.
 *
 * Requires the executor, i.e. RECOMP_PB_EXEC; main.c turns it on.
 */

/* Where the title's BACK_END_WRITE_SEMAPHORE_RELEASE values have to land.
 * Declared rather than included: nv2a_backend.h is not on this target's
 * include path, same reason as g_xbox_mem_offset above. */
extern void nv2a_pb_set_semaphore_target(uint32_t guest_va);

#define DAH_DEV_SEM_PTR 0x30u   /* device field: pointer to the GPU's semaphore word */

static volatile int g_sem_run;

void dah_nv2a_ram_ack_start(void);

extern int xbox_KeSetGuestEvent(uint32_t guest_va);
extern void xbox_KeTitleEventAllow(uint32_t guest_va);
typedef void (*dah_swmethod_fn)(uint32_t, uint32_t);
extern void nv2a_pb_set_swmethod_hook(dah_swmethod_fn fn);

#define DAH_DEV_BLOCK_EVENT 0x1DCCu   /* device field: BlockOnTime's KEVENT */

static void *dah_sem_thread(void *arg)
{
    uint32_t published = 0;
    uint32_t last_dev = 0;          /* 0 before the title creates the device */

    (void)arg;
    while (g_sem_run) {
        static int ack_started;
        if (!ack_started) { ack_started = 1; dah_nv2a_ram_ack_start(); }
        uint32_t dev = FENCE_MEM32(DAH_D3D_G_PDEVICE);
        if (dev != last_dev) {
            /* Worth a line: a device that appears and then disappears is
             * Direct3D_CreateDevice failing and cleaning up after itself,
             * which is a different bug from the one this thread fixes. */
            fprintf(stderr, "  [NV2A] D3D_g_pDevice = 0x%08X\n", dev);
            fflush(stderr);
            last_dev = dev;
            /* BlockOnTime's event is set by dah_d3d_swmethod, so its wait
             * can block for real. Only this one: D3D's other self-built
             * events (the vblank one at +0x1DBC) have no setter yet and
             * would hang instead of failing at once. */
            if (fence_addr_mapped(dev) && dah_block_on_time_enabled() == 0
                    && !getenv("DAH_NO_SWMETHOD"))
                xbox_KeTitleEventAllow(dev + DAH_DEV_BLOCK_EVENT);
        }
        if (fence_addr_mapped(dev)) {
            uint32_t sem = FENCE_MEM32(dev + DAH_DEV_SEM_PTR);
            if (sem != published && fence_addr_mapped(sem)) {
                published = sem;
                nv2a_pb_set_semaphore_target(sem);
                fprintf(stderr, "  [NV2A] back-end write semaphore -> 0x%08X"
                        " (device+0x%X)\n", sem, DAH_DEV_SEM_PTR);
                fflush(stderr);
            }
        }
        usleep(1000);
    }
    return NULL;
}

/* D3D software method 5: wake D3D_BlockOnTime's far-path sleep.
 *
 * D3D_BlockOnTime (0x001DF560), finding the GPU more than 8 KB behind the fence
 * it wants, patches NO_OPERATION(5) into the pushbuffer at that fence and sleeps
 * in KeWaitForSingleObject(device+0x1DCC) (loc_001DF6B4: `esi += 0x1DCC`, then
 * the wait, retried while it fails). On the console the GPU traps that NOP and
 * D3D's interrupt handler sets the event. Nothing raised it here, so the title
 * retried a failing wait forever -- the 11-30 menu freeze, and the reason the
 * D3D_BlockOnTime override existed (docs/fresh-eyes-review.md).
 *
 * The executor calls this when it reaches the NOP, after every command and
 * semaphore release before it, which is when the console's trap fires. The
 * wait only blocks for real with RECOMP_TITLE_KEVENTS=1 (the event is one D3D
 * built itself); without it the wait still fails at once, as before. After it
 * wakes, D3D_BlockOnTime still spins on the semaphore reaching the fence
 * (loc_001DF697), so waking it early cannot let it run ahead. */
static volatile unsigned long g_swm5_set, g_swm5_miss;

static void dah_d3d_swmethod(uint32_t subch, uint32_t param)
{
    uint32_t dev;

    (void)subch;
    if ((param & 0x1Fu) != 5u)
        return;                       /* 1 is the swap: the flip hold's */
    dev = FENCE_MEM32(DAH_D3D_G_PDEVICE);
    if (!fence_addr_mapped(dev))
        return;
    if (xbox_KeSetGuestEvent(dev + DAH_DEV_BLOCK_EVENT)) {
        if (g_swm5_set++ < 3) {
            fprintf(stderr, "  [NV2A] software method 5 (param 0x%08X): set"
                    " BlockOnTime event 0x%08X\n", param,
                    dev + DAH_DEV_BLOCK_EVENT);
            fflush(stderr);
        }
    } else if (g_swm5_miss++ < 3) {
        fprintf(stderr, "  [NV2A] software method 5: event 0x%08X not a known"
                " event (RECOMP_TITLE_KEVENTS=1?)\n", dev + DAH_DEV_BLOCK_EVENT);
        fflush(stderr);
    }
}

void dah_nv2a_sem_start(void)
{
    pthread_t t;

    if (g_sem_run) return;
    /* DAH_NO_SWMETHOD=1 leaves software methods inert, as before, for A/B. */
    if (!getenv("DAH_NO_SWMETHOD"))
        nv2a_pb_set_swmethod_hook(dah_d3d_swmethod);
    g_sem_run = 1;
    if (pthread_create(&t, NULL, dah_sem_thread, NULL) != 0) {
        g_sem_run = 0;
        fprintf(stderr, "  [NV2A] could not start the semaphore publisher;"
                " D3D fence waits will hang\n");
        return;
    }
    pthread_detach(t);
}

/*
 * RAM-resident GPU handshake, opt-in via DAH_RAM_ACK=<guest_va>[:expect].
 *
 * The toolkit's NV2A_ACK table clears busy bits in NV2A aperture registers from a
 * thread, on the grounds that on hardware the GPU clears them asynchronously and
 * the emulation layer really does the work. Destroy All Humans! has the same
 * handshake in contiguous RAM: the D3D runtime stores a state marker at
 * struct+0x810 and spins for 0 (post site 0x001F0734). NV2A_ACK is keyed by
 * aperture offset, so it cannot express a RAM address.
 *
 * Off unless named, and deliberately not clever: clearing a handshake word is only
 * honest when the work it stands for is actually completed, so this exists to test
 * that, not to assume it. Point it at an address the watchdog named and watch
 * whether the title advances or corrupts.
 */
#define DAH_RAM_ACK_MAX 4
static struct {
    uint32_t va;
    uint32_t expect;   /* clear when the word equals this */
} g_ram_ack[DAH_RAM_ACK_MAX];
static int g_ram_ack_n;
static volatile int g_ram_ack_run;

static void *dah_ram_ack_thread(void *arg)
{
    unsigned long hits = 0;
    int i;

    (void)arg;
    while (g_ram_ack_run) {
        /* Same guard the fence thread uses. Without it this thread can run before
         * g_xbox_mem_offset is set, and then (uint32_t)va + 0 dereferences the raw
         * guest address as a host pointer and faults -- which is exactly the
         * SIGSEGV at this line, in a thread whose whole job is watching. */
        if (!g_xbox_mem_offset) {
            usleep(200);
            continue;
        }
        for (i = 0; i < g_ram_ack_n; i++) {
            if (!fence_addr_mapped(g_ram_ack[i].va))
                continue;
            if (FENCE_MEM32(g_ram_ack[i].va) == g_ram_ack[i].expect) {
                FENCE_MEM32(g_ram_ack[i].va) = 0;
                if (++hits <= 8)
                    fprintf(stderr, "  [RAMACK] cleared 0x%08X (hit %lu)\n",
                            g_ram_ack[i].va, hits);
                fflush(stderr);
            }
        }
        usleep(200);
    }
    return NULL;
}

void dah_nv2a_ram_ack_start(void)
{
    const char *e = getenv("DAH_RAM_ACK");
    pthread_t t;

    if (!e || !*e) return;
    /* "0x80774810:3,0xdeadbeef" -- comma separated, expect defaults to any
     * non-zero value the first time it is seen if omitted. */
    while (*e && g_ram_ack_n < DAH_RAM_ACK_MAX) {
        uint32_t va, expect = 0;
        char *end;
        int have;

        va = (uint32_t)strtoul(e, &end, 0);
        have = (end != e);
        e = end;
        if (*e == ':') {
            e++;
            expect = (uint32_t)strtoul(e, &end, 0);
            e = end;
        } else {
            expect = 1;
        }
        if (!have || !va) break;
        g_ram_ack[g_ram_ack_n].va = va;
        g_ram_ack[g_ram_ack_n].expect = expect;
        fprintf(stderr, "  [RAMACK] watching 0x%08X for %u -> 0\n", va, expect);
        g_ram_ack_n++;
        if (*e == ',') e++;
        else break;
    }
    if (!g_ram_ack_n) return;
    g_ram_ack_run = 1;
    if (pthread_create(&t, NULL, dah_ram_ack_thread, NULL) != 0) {
        g_ram_ack_run = 0;
        fprintf(stderr, "  [RAMACK] could not start the ack thread\n");
        return;
    }
    pthread_detach(t);
}
