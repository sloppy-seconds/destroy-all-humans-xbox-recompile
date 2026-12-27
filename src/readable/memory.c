/*
 * Memory, strings, bit streams, spans and arenas.
 *
 * Readable versions of retail routines, shadow-verified against the lifted
 * code (see docs/readable-c-plan.md). Each routine: a readable function on
 * typed structs, a glue that moves arguments and register residue, and the
 * list of guest memory it may write.
 */
#include "readable.h"
#include "types/globals.h"
#include "types/heap.h"
#include "types/nodes.h"
#include "types/objects.h"
#include <float.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "types/lists.h"
#include "types/arrays.h"
#include "types/records.h"
#include "types/handles.h"
#include "types/memory.h"
#include "types/simulation.h"


/* 0x00144810: two forward dword-copy phases over an array owned by ecx.
 * The owner fields are read again between phases, and +4 is updated before
 * the second copy. Keep the phases separate rather than collapsing them into
 * one memmove: the intermediate owner reads and writes are observable. */
enum { ARRAY_SHIFT_DWORD_BYTES = 4 };
typedef struct {
    uint32_t base;
    uint32_t other;
} ArrayShiftOwner;
typedef struct {
    uint32_t dst;
    uint32_t src;
    uint32_t count;
    int present;
} ArrayShiftCopy;
typedef struct {
    uint32_t result;
    ArrayShiftCopy first;
    ArrayShiftCopy second;
    uint32_t owner_value;
} ArrayShiftPlan;
_Static_assert(offsetof(ArrayShiftOwner, other) == 4, "ArrayShiftOwner layout");

static ArrayShiftCopy array_shift_make(uint32_t dst, uint32_t end, uint32_t skip)
{
    ArrayShiftCopy copy = { dst, dst + skip, ((end - dst - 1u) >> 2) + 1u, 1 };
    return copy;
}

static ArrayShiftPlan array_shift_first(uint32_t owner, uint32_t first, uint32_t second)
{
    const ArrayShiftOwner *o = GUEST(const ArrayShiftOwner, owner);
    const uint32_t start = o->base + first * ARRAY_SHIFT_DWORD_BYTES;
    const uint32_t end = o->base + second * ARRAY_SHIFT_DWORD_BYTES - ARRAY_SHIFT_DWORD_BYTES;
    ArrayShiftPlan plan = { 0 };
    plan.result = start;
    if (start < end) {
        plan.first = array_shift_make(start, end, 4u);
        plan.result = start + plan.first.count * ARRAY_SHIFT_DWORD_BYTES;
    }
    return plan;
}

static void array_shift_second(uint32_t owner, ArrayShiftPlan *plan)
{
    const ArrayShiftOwner *o = GUEST(const ArrayShiftOwner, owner);
    const uint32_t other = o->other;
    const uint32_t end = o->base + (other - 2u) * ARRAY_SHIFT_DWORD_BYTES;
    plan->owner_value = other - 2u;
    if (plan->result < end)
        plan->second = array_shift_make(plan->result, end, 8u);
}

static void array_shift_copy(uint32_t dst, uint32_t src, uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t value = GUEST_U32(src + i * ARRAY_SHIFT_DWORD_BYTES);
        GUEST_U32(dst + i * ARRAY_SHIFT_DWORD_BYTES) = value;
    }
}

void memory_glue_array_shift_copy_phases(void)
{
    ArrayShiftPlan plan = array_shift_first(g_ecx, guest_arg(0), guest_arg(1));
    if (plan.first.present)
        array_shift_copy(plan.first.dst, plan.first.src, plan.first.count);
    array_shift_second(g_ecx, &plan);
    GUEST_U32(g_ecx + 4u) = plan.owner_value;
    if (plan.second.present)
        array_shift_copy(plan.second.dst, plan.second.src, plan.second.count);
    g_eax = plan.result;
    guest_return(8);
}

static int array_shift_add_range(GuestRange *out, int max, int n,
                                 const ArrayShiftCopy *copy)
{
    const uint64_t bytes = (uint64_t)copy->count * ARRAY_SHIFT_DWORD_BYTES;
    if (bytes > UINT32_MAX)
        return -1;
    return add_write_range(out, max, n, copy->dst, (uint32_t)bytes);
}

int memory_writes_array_shift_copy_phases(GuestRange *out, int max)
{
    ArrayShiftPlan plan = array_shift_first(g_ecx, guest_arg(0), guest_arg(1));
    int n = 0;
    if (plan.first.present) {
        n = array_shift_add_range(out, max, n, &plan.first);
        if (n < 0) return -1;
    }
    array_shift_second(g_ecx, &plan);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ArrayShiftOwner, other),
                        sizeof(uint32_t));
    if (n < 0) return -1;
    if (plan.second.present) {
        n = array_shift_add_range(out, max, n, &plan.second);
        if (n < 0) return -1;
    }
    return n;
}

/* The world's two bump arenas (types/globals.h). */
static uint32_t arena_a_va(void) { return world_va() + (uint32_t)offsetof(World, arena_a); }
static uint32_t arena_b_va(void) { return world_va() + (uint32_t)offsetof(World, arena_b); }

/* 0x00111460: the offset of a pointer within the first arena. */
static uint32_t arena_offset(uint32_t p) { return p - arena_a_va(); }

void memory_glue_arena_offset(void) { g_eax = arena_offset(g_ecx); guest_return(0); }

/* A record that keeps a pointer together with its offset in the first arena: the
 * class's vtable, the pointer as given, and arena_offset() of the second pointer. */
typedef struct {
    uint32_t vtable_va;          /* 0x00235F90 */
    uint32_t ptr;                /* the first argument, as given */
    uint32_t arena_offset;       /* arena_offset() of the second argument */
} ArenaRef;
_Static_assert(sizeof(ArenaRef) == 12, "ArenaRef layout");

#define ARENA_REF_VTABLE_VA 0x00235F90u

/* 0x001114A0: initialise an ArenaRef in place. */
static void arena_ref_init(uint32_t self, uint32_t ptr, uint32_t pos)
{
    ArenaRef *r = GUEST(ArenaRef, self);
    r->vtable_va = ARENA_REF_VTABLE_VA;
    r->ptr = ptr;
    r->arena_offset = arena_offset(pos);
}

/* Thiscall, ret 8: ecx = the record; stack args: ptr, pos. eax on return is the
 * record itself (the original's `mov eax, esi`). */
void memory_glue_arena_ref_init(void)
{
    arena_ref_init(g_ecx, guest_arg(0), guest_arg(1));
    g_eax = g_ecx;
    guest_return(8);
}

int memory_writes_arena_ref_init(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ArenaRef));
}

/* Allocate size bytes: the size goes in a dword at the fill level, the
 * level moves past it and the space, and the space is returned. */
static uint32_t arena_alloc(uint32_t data_va, uint32_t *level, uint32_t size)
{
    uint32_t header = data_va + *level;
    GUEST_U32(header) = size;
    *level += size + 4u;
    return header + 4u;
}

static void glue_arena_alloc(uint32_t data_va, uint32_t *level)
{
    uint32_t size = g_ecx;
    g_eax = arena_alloc(data_va, level, size);
    g_ecx = size + 4u;                   /* residue: the step, the header */
    g_edx = g_eax - 4u;
    guest_return(0);
}

/* 0x00111470 / 0x001114D0: allocate ecx bytes from the first / second
 * arena. */
void memory_glue_arena_alloc_a(void) { glue_arena_alloc(arena_a_va(), &world()->arena_a.level); }
void memory_glue_arena_alloc_b(void) { glue_arena_alloc(arena_b_va(), &world()->arena_b.level); }

static int writes_arena_alloc(GuestRange *out, int max, uint32_t data_va, uint32_t level_va)
{
    int n = add_write_range(out, max, 0, data_va + GUEST_U32(level_va), 4);
    return add_write_range(out, max, n, level_va, 4);
}

int memory_writes_arena_alloc_a(GuestRange *out, int max)
{
    return writes_arena_alloc(out, max, arena_a_va(), arena_a_va() + 0x2000u);
}

int leaves_writes_arena_alloc_b(GuestRange *out, int max)
{
    return writes_arena_alloc(out, max, arena_b_va(), arena_b_va() + 0x1000u);
}

/* 0x000B9BC0: memcpy, cdecl: n / 4 dwords forward, then the n % 4 bytes.
 * Returns n. */
static uint32_t memcpy_cdecl(uint32_t dst, uint32_t src, uint32_t n)
{
    uint32_t *d = GUEST(uint32_t, dst);
    const uint32_t *s = GUEST(const uint32_t, src);
    uint32_t words = n / 4u;
    for (uint32_t i = 0; i < words; i++)
        d[i] = s[i];
    uint8_t *db = (uint8_t *)(d + words);
    const uint8_t *sb = (const uint8_t *)(s + words);
    for (uint32_t i = 0; i < (n & 3u); i++)
        db[i] = sb[i];
    return n;
}

void memory_glue_memcpy_cdecl(void)
{
    g_eax = memcpy_cdecl(guest_arg(0), guest_arg(1), guest_arg(2));
    g_ecx = 0;                           /* residue: rep movsd's count */
    guest_return(0);
}

int memory_writes_memcpy_cdecl(GuestRange *out, int max)
{
    uint32_t n = guest_arg(2);
    if (n > 7u * 512u)
        return -1;
    return add_write_range(out, max, 0, guest_arg(0), n);
}

/* 0x000D99A0: take n bytes from a span [lo, hi): from the bottom (returns
 * the old lo) or from the top (returns the new hi); 0 when n exceeds what
 * is left. */
uint32_t span_take(Span8 *s, uint32_t n, bool from_bottom)
{
    uint32_t r;
    if (n > s->hi - s->lo)
        return 0;
    if (from_bottom) {
        r = s->lo;
        s->lo += n;
    } else {
        s->hi -= n;
        r = s->hi;
    }
    return r;
}

void memory_glue_span_take(void)
{
    Span8 *s = GUEST(Span8, g_ecx);
    uint32_t n = guest_arg(0), lo = s->lo, hi = s->hi;
    bool from_bottom = *GUEST(uint8_t, g_esp + 8u) != 0;
    g_eax = span_take(s, n, from_bottom);
    g_edx = (n <= hi - lo && from_bottom) ? lo + n : hi;     /* residue */
    guest_return(8);
}

/* 0x000F8110: read n bits from a bit stream, least significant first. A
 * zero mask means "next byte": the pointer advances and the mask restarts
 * at 1. Returns them as an integer, the first bit lowest. */
typedef struct {
    uint32_t byte;               /* +0x00  uint8_t * */
    uint8_t  mask;               /* +0x04  the next bit to read */
} BitStream;

static uint32_t bitstream_read(BitStream *s, uint32_t n)
{
    uint32_t r = 0, w = 1;
    for (; n; n--, w <<= 1) {
        uint8_t m;
        if (!s->mask) {
            s->byte++;
            s->mask = 1;
        }
        m = s->mask;
        s->mask = (uint8_t)(m << 1);
        if (*GUEST(uint8_t, s->byte) & m)
            r |= w;
    }
    return r;
}

void memory_glue_bitstream_read(void) { g_eax = bitstream_read(GUEST(BitStream, g_ecx), guest_arg(0)); guest_return(4); }

int memory_writes_ecx_5(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 5); }
/* 0x000F8160: read bytes of 8 bits each from the bit stream into dst. The
 * count is kept in its own argument slot and counted down to 0 there
 * (kept). Returns 0, or the count when it was not positive. */
static int32_t bitstream_read_bytes(BitStream *s, uint8_t *dst, uint32_t *count_slot)
{
    int32_t n = (int32_t)*count_slot;
    if (n <= 0)
        return n;
    for (; n > 0; n--) {
        *dst++ = (uint8_t)bitstream_read(s, 8);
        *count_slot = (uint32_t)(n - 1);
    }
    return 0;
}

void memory_glue_bitstream_read_bytes(void)
{
    g_eax = (uint32_t)bitstream_read_bytes(GUEST(BitStream, g_ecx), GUEST(uint8_t, guest_arg(0)),
                                           GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

int memory_writes_bitstream_read_bytes(GuestRange *out, int max)
{
    int32_t n = (int32_t)guest_arg(1);
    int k = add_write_range(out, max, 0, g_ecx, 5);
    if (n > 0) {
        if (n > 6 * 512)
            return -1;
        k = add_write_range(out, max, k, guest_arg(0), (uint32_t)n);
    }
    return k;
}

/* 0x00101300: widen a string into 16-bit chars, sign-extended, at most max
 * of them, then a 0 terminator. When the copy reaches max the terminator
 * overwrites the last char -- and with max <= 0 and a non-empty string it
 * lands one slot before the buffer (kept). Returns the terminator's index. */
static int32_t widen_string(const int8_t *src, uint32_t dst_va, int32_t max)
{
    int32_t i = 0;
    if (src[0]) {
        while (i < max) {
            GUEST(int16_t, dst_va)[i] = src[i];
            i++;
            if (!src[i])
                break;
        }
    }
    if (i == max)
        i--;
    GUEST(int16_t, dst_va)[i] = 0;
    return i;
}

void memory_glue_widen_string(void)
{
    g_eax = (uint32_t)widen_string(GUEST(const int8_t, g_ecx), g_edx, (int32_t)guest_arg(0));
    guest_return(4);
}

/* The terminator's index widen_string will reach, for the write ranges. */
static int32_t widen_count(uint32_t src, int32_t max)
{
    int32_t i = 0;
    if (*GUEST(uint8_t, src)) {
        while (i < max) {
            uint8_t next = *GUEST(uint8_t, src + (uint32_t)i + 1u);
            i++;
            if (!next)
                break;
        }
    }
    return i == max ? i - 1 : i;
}

int memory_writes_widen_string(GuestRange *out, int max_r)
{
    int32_t end = widen_count(g_ecx, (int32_t)guest_arg(0));
    if (end < 0)
        return add_write_range(out, max_r, 0, g_edx + 2u * (uint32_t)end, 2);
    if (end > 6 * 256)
        return -1;
    return add_write_range(out, max_r, 0, g_edx, ((uint32_t)end + 1u) * 2u);
}

/* 0x000D5480: ASCII lowercase, sign-extended. */
static int32_t ascii_lower(int8_t c) { return c >= 'A' && c <= 'Z' ? c + 0x20 : c; }

void memory_glue_ascii_lower(void) { g_eax = (uint32_t)ascii_lower((int8_t)(g_ecx & 0xFFu)); guest_return(0); }

/* 0x000B9AA0: strcmp: 0, or -1 / 1 by the first differing byte compared
 * unsigned. */
static int32_t strcmp_b9aa0(const uint8_t *a, const uint8_t *b)
{
    while (*a == *b && *a) {
        a++;
        b++;
    }
    return *a == *b ? 0 : *a < *b ? -1 : 1;
}

void memory_glue_strcmp_b9aa0(void)
{
    g_eax = (uint32_t)strcmp_b9aa0(GUEST(const uint8_t, guest_arg(0)), GUEST(const uint8_t, guest_arg(1)));
    guest_return(0);
}

/* 0x000DA800: the usable size of a heap block from its user pointer: skip
 * back over the -1 padding dwords before it to the header's end, and take
 * the size stored two dwords before that, less the padding. 0 for null.
 * *pad = the padding dwords skipped. */
#define HEAP_PAD 0xFFFFFFFFu

static uint32_t block_usable_size(uint32_t p, uint32_t *pad)
{
    const uint32_t *w = GUEST(const uint32_t, p);
    uint32_t k = 0;
    if (!p)
        return 0;
    if (w[-1] == HEAP_PAD) {
        k = 1;
        while (w[-1 - (int32_t)k] == HEAP_PAD)
            k++;
    }
    *pad = k;
    return w[-2 - (int32_t)k] - 4u * k;
}

void memory_glue_block_usable_size(void)
{
    uint32_t p = guest_arg(0), pad = 0;
    g_eax = block_usable_size(p, &pad);
    g_edx = p;                           /* residue: p, the header's end */
    if (p)
        g_ecx = p - 4u * pad;
    guest_return(4);
}

/* 0x000D99E0: grow a span by a freed block adjacent to it: the bottom
 * moves down when the block ends at it, then the top moves up when the
 * block starts at it. Nothing for a null block or size 0. */
static void span_absorb(Span8 *s, uint32_t p, uint32_t n)
{
    if (!p || !n)
        return;
    if (p == s->lo - n)
        s->lo -= n;
    if (p == s->hi)
        s->hi += n;
}

void memory_glue_span_absorb(void)
{
    Span8 *s = GUEST(Span8, g_ecx);
    uint32_t p = guest_arg(0), n = guest_arg(1);
    span_absorb(s, p, n);
    g_edx = p;                           /* residue: p; the top */
    if (p && n)
        g_eax = s->hi;
    guest_return(8);
}

/* 0x000D9A10: a span's bottom or top. */
static uint32_t span_edge(const Span8 *s, bool bottom) { return bottom ? s->lo : s->hi; }

void memory_glue_pick_8_or_c(void) { g_eax = span_edge(GUEST(Span8, g_ecx), *GUEST(uint8_t, g_esp + 4u) != 0); guest_return(4); }

/* 0x000B9B90: strlen. */
static uint32_t strlen_b9b90(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}

void memory_glue_strlen_b9b90(void)
{
    uint32_t p = guest_arg(0);
    g_eax = strlen_b9b90(GUEST(const char, p));
    g_ecx &= ~0xFFu;                     /* residue: cl = 0, edx = p + 1 */
    g_edx = p + 1u;
    guest_return(0);
}
/* 0x000B9BF0: memset. Returns c replicated into all four bytes (not dst). */
static uint32_t memset_b9bf0(uint8_t *dst, uint8_t c, uint32_t n)
{
    memset(dst, c, n);
    return c * 0x01010101u;
}

void memory_glue_memset_b9bf0(void)
{
    uint32_t n = guest_arg(2);
    g_eax = memset_b9bf0(GUEST(uint8_t, guest_arg(0)), *GUEST(uint8_t, g_esp + 8u), n);
    g_ecx = 0;                           /* residue */
    g_edx = n;
    guest_return(0);
}

int memory_writes_memset_b9bf0(GuestRange *out, int max)
{
    uint32_t n = guest_arg(2);
    if (n > 7u * 512u)
        return -1;
    return n ? add_write_range(out, max, 0, guest_arg(0), n) : 0;
}
/* 0x000B9C20: is the C string a prefix of this shared string? Lengths are
 * compared signed; an empty prefix matches. */
static bool string_starts_with(uint32_t data, const uint8_t *prefix)
{
    const uint8_t *s = GUEST(const uint8_t, data);
    int32_t len = shared_string_header(data)->length;
    if (!prefix[0])
        return true;
    for (int32_t i = 0;; ) {
        if (i >= len || s[i] != prefix[i])
            return false;
        i++;
        if (!prefix[i])
            return true;
    }
}

void memory_glue_string_starts_with(void)
{
    uint32_t out = guest_arg(0);
    const uint8_t *prefix = GUEST(const uint8_t, guest_arg(1));
    *GUEST(uint8_t, out) = prefix[0] ? string_starts_with(GUEST_U32(g_ecx), prefix) : true;
    g_eax = out;
    guest_return(8);
}

/* ------------------------------------------------------------- the heap free */

/* The header of the block that owns user pointer `p`. Filler dwords of -1 sit
 * immediately below the user pointer when the header was pushed further back,
 * so walk over them; the dword the walk stops on is the owning heap, which is
 * where the header's heap field lands once the walk has settled. */
static uint32_t heap_block_of(uint32_t p)
{
    uint32_t blk_va = p - HEAP_BLOCK_USER;
    while (GUEST_U32(blk_va + (uint32_t)offsetof(HeapBlock, heap)) == (uint32_t)-1)
        blk_va -= (uint32_t)sizeof(uint32_t);
    return blk_va;
}

/* The link slot a bucket_unlink of `node` from class `cls` writes: the head
 * slot when the node is first, the predecessor's next_free otherwise. The
 * walk follows the list as the entry state has it, which is what the unlink
 * will follow. */
static int heap_unlink_writes(GuestRange *out, int max, int n, uint32_t heap_va,
                              uint32_t node, uint32_t cls)
{
    uint32_t link_va = heap_va + (uint32_t)offsetof(Heap, bucket_head) + 4u * cls;
    for (uint32_t m = GUEST_U32(link_va); m; ) {
        if (m == node)
            break;
        uint32_t nxt = GUEST(const HeapBlock, m)->next_free;
        link_va = m + (uint32_t)offsetof(HeapBlock, next_free);
        m = nxt;
    }
    return add_write_range(out, max, n, link_va, 4);
}

/* 0x000DA220. Fold the free block `upper` into the free block `lower` just
 * below it: lower grows by upper's size plus one header, the block after
 * them points back at lower, and the heap's last block moves down if it was
 * upper. With `refile` set, lower is moved to the list of its new size class
 * when that changed; without it, upper is taken off its list (lower stays on
 * the list of its old size: kept, it is how the game does it).
 * Returns what the free-byte bookkeeping returned: the new free total, the
 * growth, or bucket_unlink's result.
 * Two argument slots are scratch (kept: the harness compares them): the
 * first ends up holding the merged size, the third (with `refile`) lower's
 * old size class. */
static uint32_t heap_merge(Heap *heap, uint32_t lower_va, uint32_t upper_va,
                           uint32_t *merged_slot, uint32_t *refile_slot)
{
    HeapBlock *lower = GUEST(HeapBlock, lower_va);
    const HeapBlock *upper = GUEST(HeapBlock, upper_va);
    uint32_t upper_size = upper->size_flags & ~HEAP_FREE_BIT;
    uint32_t lower_size = lower->size_flags & ~HEAP_FREE_BIT;
    uint32_t merged = upper_size + lower_size + HEAP_BLOCK_USER;
    bool refile = (*refile_slot & 0xFFu) != 0;

    *merged_slot = merged;
    lower->size_flags = merged | HEAP_FREE_BIT;
    if (heap->last_block == upper_va)
        heap->last_block = lower_va;
    uint32_t after = upper_va + upper_size + HEAP_BLOCK_USER;
    if (after < heap->end)
        GUEST(HeapBlock, after)->prev = lower_va;

    if (!refile)
        return bucket_unlink(heap, upper_va, upper_size, highest_bit(upper_size));

    uint32_t old_class = highest_bit(lower_size), new_class = highest_bit(merged);
    *refile_slot = old_class;
    if (old_class == new_class) {
        heap->free_bytes += merged - lower_size;
        return merged - lower_size;
    }
    bucket_unlink(heap, lower_va, lower_size, old_class);
    lower->next_free = heap->bucket_head[new_class];
    heap->bucket_head[new_class] = lower_va;
    heap->free_bytes += merged;
    return heap->free_bytes;
}

/* 0x000DA2E0. Set a heap up over the region [start, end): all of it one free
 * block, on the free list of its size class. Returns false for an empty
 * region (nothing touched), and also when the region is too small to hold a
 * block header (kept: the heap's fields and bucket are still set, from a
 * usable size that has wrapped below zero). */
static bool heap_init(Heap *heap, uint32_t heap_va, uint32_t start, uint32_t end)
{
    uint32_t size = end - start;
    if (size == 0)
        return false;

    uint32_t usable = (size - HEAP_BLOCK_USER) & ~3u;
    heap->first_block = start;
    heap->end = start + usable + HEAP_BLOCK_USER;
    heap->last_block = start;
    heap->free_bytes = usable;
    memset(heap->bucket_head, 0, sizeof heap->bucket_head);
    heap->bucket_head[highest_bit(usable)] = start;
    if (size < sizeof(HeapBlock))
        return false;

    HeapBlock *block = GUEST(HeapBlock, start);
    block->size_flags = usable | HEAP_FREE_BIT;
    block->heap = heap_va;
    block->prev = 0;
    block->next_free = 0;
    return true;
}

/* Put a free block on the list of its size class and count its bytes free. */
static void heap_list_block(Heap *heap, uint32_t block_va, uint32_t size)
{
    uint32_t cls = highest_bit(size);
    GUEST(HeapBlock, block_va)->next_free = heap->bucket_head[cls];
    heap->bucket_head[cls] = block_va;
    heap->free_bytes += size;
}

/* 0x000DA3A0. Give a heap more memory: the region [start, end). An empty heap
 * is simply set up over it. Otherwise the region must sit directly above the
 * heap's last block or directly below its first, and hold more than a block
 * header; it becomes one free block, folded into a free neighbour. Returns
 * whether the region was taken. `merge_result` gets heap_merge's result when
 * the region was folded into the block below it (0 otherwise). */
static bool heap_grow(Heap *heap, uint32_t heap_va, uint32_t start, uint32_t end, uint32_t *merge_result)
{
    uint32_t size = end - start;
    *merge_result = 0;
    if (heap->first_block == 0)
        return heap_init(heap, heap_va, start, end);

    HeapBlock *block = GUEST(HeapBlock, start);
    if (heap->end == start) {                          /* above the heap */
        if (size < sizeof(HeapBlock))
            return false;
        size -= HEAP_BLOCK_USER;
        heap->end = start + size + HEAP_BLOCK_USER;
        uint32_t below = heap->last_block;
        heap->last_block = start;
        block->prev = below;
        block->heap = heap_va;
        block->size_flags = size | HEAP_FREE_BIT;
        block->next_free = 0;
        if (below && (GUEST(HeapBlock, below)->size_flags & HEAP_FREE_BIT)) {
            uint32_t merged_slot = below, refile_slot = 1;
            *merge_result = heap_merge(heap, below, start, &merged_slot, &refile_slot);
            return true;
        }
        heap_list_block(heap, start, size);
        return true;
    }

    if (end == heap->first_block) {                    /* below the heap */
        if (size < sizeof(HeapBlock))
            return false;
        size -= HEAP_BLOCK_USER;
        heap->first_block = start;
        GUEST(HeapBlock, end)->prev = start;
        block->size_flags = size | HEAP_FREE_BIT;
        block->heap = heap_va;
        block->prev = 0;
        block->next_free = 0;
        uint32_t above = start + size + HEAP_BLOCK_USER;
        if (above < heap->end && (GUEST(HeapBlock, above)->size_flags & HEAP_FREE_BIT)) {
            uint32_t merged_slot = start, refile_slot = 0;
            heap_merge(heap, start, above, &merged_slot, &refile_slot);
            size = block->size_flags & ~HEAP_FREE_BIT;
        }
        heap_list_block(heap, start, size);
        return true;
    }
    return false;
}

/* 0x000DA760. Hand p back to the heap that owns it: mark its block free, fold
 * it into a free neighbour if it has one (0x000DA220, which keeps the lower
 * address), and otherwise push it on the free list for its size class and
 * count the bytes as available.
 *
 * The two folds are not exclusive: a block free on both sides folds forward
 * first, re-reads its now-larger size, then folds backward, so the previous
 * block ends up owning the whole run. Returns 1 with *result_out set when the
 * block went on a list -- that total is what the original hands back. On the
 * other paths it leaves whatever the caller or the merge routine left. */
static int heap_free(uint32_t p, uint32_t *result_out)
{
    if (p == 0)
        return 0;
    uint32_t blk_va = heap_block_of(p);
    HeapBlock *blk = GUEST(HeapBlock, blk_va);
    uint32_t heap_va = blk->heap;
    Heap *heap = GUEST(Heap, heap_va);

    uint32_t size = blk->size_flags;
    blk->size_flags = size | HEAP_FREE_BIT;

    uint32_t next = blk_va + size + HEAP_BLOCK_USER;
    if (next < heap->end && (GUEST(HeapBlock, next)->size_flags & HEAP_FREE_BIT)) {
        uint32_t args[3] = { blk_va, next, 0 };
        guest_call(HEAP_MERGE_VA, heap_va, 0, 3, args);
        size = blk->size_flags & ~HEAP_FREE_BIT;
    }
    uint32_t prev = blk->prev;
    if (prev != 0 && (GUEST(HeapBlock, prev)->size_flags & HEAP_FREE_BIT)) {
        uint32_t args[3] = { prev, blk_va, 1 };
        guest_call(HEAP_MERGE_VA, heap_va, 0, 3, args);
        return 0;
    }

    uint32_t bucket = highest_bit(size);
    blk->next_free = heap->bucket_head[bucket];
    heap->bucket_head[bucket] = blk_va;
    heap->free_bytes += size;
    *result_out = heap->free_bytes;
    return 1;
}

void memory_glue_heap_free(void)
{
    uint32_t result = 0;
    if (heap_free(guest_arg(0), &result))
        g_eax = result;
    guest_return(4);
}

int memory_heap_free_writes_at(GuestRange *out, int max, int n0, uint32_t p);
int memory_heap_free_writes(GuestRange *out, int max, uint32_t p)
{
    return memory_heap_free_writes_at(out, max, 0, p);
}

int memory_writes_heap_free(GuestRange *out, int max)
{
    return memory_heap_free_writes(out, max, guest_arg(0));
}

/* The write set of a free of `p`, split out so 0x0006B710 -- which reaches this
 * routine through a vtable slot -- can declare the same thing once it has
 * checked that the slot really points here.
 *
 * The fold paths are modelled, not declined: heap_merge touches the lower
 * header, the block after the merged run (its back-pointer), one bucket link
 * and the heap header -- all nameable from the entry state. The heap header is
 * declared whole because bucket heads, the byte counters and last_block each
 * move on some path. */
int memory_heap_free_writes_at(GuestRange *out, int max, int n0, uint32_t p)
{
    if (p == 0)
        return n0;                      /* frees nothing, writes nothing */
    uint32_t blk_va = heap_block_of(p);
    const HeapBlock *blk = GUEST(const HeapBlock, blk_va);
    uint32_t heap_va = blk->heap;
    const Heap *heap = GUEST(const Heap, heap_va);

    int n = add_write_range(out, max, n0, blk_va, 0x10);
    if (n < 0) return -1;
    n = add_write_range(out, max, n, heap_va, (uint32_t)sizeof(Heap));
    if (n < 0) return -1;

    uint32_t size = blk->size_flags;
    uint32_t next = blk_va + size + HEAP_BLOCK_USER;
    if (next < heap->end && (GUEST(const HeapBlock, next)->size_flags & HEAP_FREE_BIT)) {
        /* fold forward: blk absorbs next; next leaves its bucket, the block
         * after the run points back at blk, and blk's header takes the
         * merged size */
        uint32_t next_size = GUEST(const HeapBlock, next)->size_flags & ~HEAP_FREE_BIT;
        uint32_t after = next + next_size + HEAP_BLOCK_USER;
        if (after < heap->end) {
            n = add_write_range(out, max, n, after, 4);
            if (n < 0) return -1;
        }
        n = heap_unlink_writes(out, max, n, heap_va, next, highest_bit(next_size));
        if (n < 0) return -1;
        size = size + next_size + HEAP_BLOCK_USER;
    }

    uint32_t prev = blk->prev;
    if (prev != 0 && (GUEST(const HeapBlock, prev)->size_flags & HEAP_FREE_BIT)) {
        /* fold backward: prev absorbs blk (with blk's possibly merged size);
         * prev's header takes the merged size and, when the size class
         * changed, prev moves to the new class' list */
        n = add_write_range(out, max, n, prev, 0x10);
        if (n < 0) return -1;
        uint32_t after = blk_va + size + HEAP_BLOCK_USER;
        if (after < heap->end) {
            n = add_write_range(out, max, n, after, 4);
            if (n < 0) return -1;
        }
        uint32_t prev_size = GUEST(const HeapBlock, prev)->size_flags & ~HEAP_FREE_BIT;
        uint32_t merged = size + prev_size + HEAP_BLOCK_USER;
        uint32_t oldc = highest_bit(prev_size), newc = highest_bit(merged);
        if (oldc != newc) {
            n = heap_unlink_writes(out, max, n, heap_va, prev, oldc);
            if (n < 0) return -1;
        }
        return n;
    }
    /* no backward fold: the block goes on its class' list -- its next_free is
     * in the header already declared, the head slot and byte counters in the
     * heap header already declared */
    return n;
}

/* 0x0006B710. The game's free(): ask the current allocator context which
 * routine owns deallocation, and call it with p. The whole of this routine is
 * that choice, so what it writes is whatever the chosen routine writes -- here
 * that is heap_free, and anything else is declined rather than guessed at.
 *
 * The context is read the same way 0x000D8110 reads it, rather than by calling
 * that routine: the writes function runs before either version does, and it
 * should not be executing guest code to work out what to snapshot. */
static uint32_t heap_dealloc_target(void)
{
    uint32_t ctx = context_stack()->current;
    if (ctx == 0)
        return 0;
    return GUEST_U32(GUEST_U32(ctx) + HEAP_FREE_SLOT);
}

void memory_glue_heap_dealloc(void)
{
    uint32_t ctx = context_stack()->current;
    /* context_current's result is left in the result register and stays there
     * unless the deallocator overwrites it -- free(0) returns at once, so a
     * null free hands back the context pointer. */
    g_eax = ctx;
    /* the deallocator's own result passes straight through */
    g_eax = guest_call(heap_dealloc_target(), ctx, 0, 1,
                       &(uint32_t){ guest_arg(0) });
    guest_return(0);
}

int memory_writes_heap_dealloc(GuestRange *out, int max)
{
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;                      /* some other deallocator: unknown */
    return memory_heap_free_writes(out, max, guest_arg(0));
}


void memory_glue_heap_init(void)
{
    uint32_t start = guest_arg(0), end = guest_arg(1);
    bool ok = heap_init(GUEST(Heap, g_ecx), g_ecx, start, end);
    /* residue: the empty-region exit clears only al; otherwise eax held the
     * size class (below 32) when al was set */
    g_eax = end == start ? (g_eax & ~0xFFu) : (uint32_t)ok;
    guest_return(8);
}

int memory_writes_heap_init(GuestRange *out, int max)
{
    uint32_t start = guest_arg(0), end = guest_arg(1);
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Heap));
    if (end - start >= sizeof(HeapBlock))
        n = add_write_range(out, max, n, start, (uint32_t)sizeof(HeapBlock));
    return n;
}

void memory_glue_heap_merge(void)
{
    g_eax = heap_merge(GUEST(Heap, g_ecx), guest_arg(0), guest_arg(1),
                       GUEST(uint32_t, g_esp + 4u), GUEST(uint32_t, g_esp + 12u));
    guest_return(12);
}

/* The heap header, both block headers, the next block's back-link, the list
 * links bucket_unlink may touch, and the argument slots. */
int memory_writes_heap_merge(GuestRange *out, int max)
{
    uint32_t heap = g_ecx, lower = guest_arg(0), upper = guest_arg(1);
    uint32_t upper_size = GUEST(HeapBlock, upper)->size_flags & ~HEAP_FREE_BIT;
    uint32_t after = upper + upper_size + HEAP_BLOCK_USER;
    int n = add_write_range(out, max, 0, heap, (uint32_t)sizeof(Heap));
    n = add_write_range(out, max, n, lower, (uint32_t)sizeof(HeapBlock));
    n = add_write_range(out, max, n, after, 4u);
    n = add_write_range(out, max, n, g_esp + 4u, 12u);
    /* bucket_unlink rewrites the link that pointed at the block it removes:
     * a list head (inside the Heap, declared) or a previous block's next_free */
    for (int k = 0; k < 2 && n >= 0; k++) {
        uint32_t node = k ? lower : upper;
        uint32_t size = GUEST(HeapBlock, node)->size_flags & ~HEAP_FREE_BIT;
        uint32_t prev = 0, b = GUEST(Heap, heap)->bucket_head[highest_bit(size)];
        for (; b && b != node; b = GUEST(HeapBlock, b)->next_free) prev = b;
        if (b && prev) n = add_write_range(out, max, n, prev + (uint32_t)offsetof(HeapBlock, next_free), 4u);
    }
    return n;
}

void memory_glue_heap_grow(void)
{
    uint32_t heap_va = g_ecx, start = guest_arg(0), end = guest_arg(1), merged;
    Heap *heap = GUEST(Heap, heap_va);
    bool was_empty = heap->first_block == 0, above = !was_empty && heap->end == start;
    uint32_t eax_in = g_eax & ~0xFFu;
    bool ok = heap_grow(heap, heap_va, start, end, &merged);
    /* residue: al is the result; the bits above it are what eax held last --
     * the caller's (al cleared) on a refusal or an empty region, heap_merge's
     * result when the region was folded into the block below it, else 0 */
    if (!ok)
        g_eax = was_empty && end != start ? 0u : eax_in;
    else if (above && merged)
        g_eax = (merged & ~0xFFu) | 1u;
    else
        g_eax = 1u;
    guest_return(8);
}

/* The heap header, the new block, the neighbours it is linked to or merged
 * with, and the list links heap_merge may rewrite. */
int memory_heap_grow_writes(GuestRange *out, int max, int n, uint32_t heap,
                            uint32_t start, uint32_t end);
int memory_writes_heap_grow(GuestRange *out, int max);
int memory_writes_heap_grow(GuestRange *out, int max)
{
    return memory_heap_grow_writes(out, max, 0, g_ecx, guest_arg(0), guest_arg(1));
}

int memory_heap_grow_writes(GuestRange *out, int max, int n, uint32_t heap,
                            uint32_t start, uint32_t end)
{
    const Heap *h = GUEST(Heap, heap);
    n = add_write_range(out, max, n, heap, (uint32_t)sizeof(Heap));
    n = add_write_range(out, max, n, start, (uint32_t)sizeof(HeapBlock));
    if (h->first_block && h->end == start && h->last_block)
        n = add_write_range(out, max, n, h->last_block, (uint32_t)sizeof(HeapBlock));
    if (h->first_block && end == h->first_block)
        n = add_write_range(out, max, n, end, (uint32_t)sizeof(HeapBlock));
    /* a merged neighbour leaves its list: the link before it may be another block's */
    uint32_t nb = h->first_block && h->end == start ? h->last_block : (h->first_block && end == h->first_block ? end : 0);
    if (nb && n >= 0) {
        uint32_t size = GUEST(HeapBlock, nb)->size_flags & ~HEAP_FREE_BIT, prev = 0;
        uint32_t b = h->bucket_head[highest_bit(size)];
        for (; b && b != nb; b = GUEST(HeapBlock, b)->next_free) prev = b;
        if (b && prev) n = add_write_range(out, max, n, prev + (uint32_t)offsetof(HeapBlock, next_free), 4u);
    }
    return n;
}

/* ---------------------------------------------------------------- heap_alloc */

/* The size a request really takes: at least 1 byte, room to slide the user
 * pointer to the alignment, rounded up to a dword. */
static uint32_t heap_request_size(uint32_t size, uint32_t align)
{
    if (size == 0)
        size = 1;
    if (align > 1)
        size += align - 1;
    return (size + 3u) & ~3u;
}

/* First fit: the first free block big enough, searching the request's own
 * size class first and then every larger one, each list from its head. */
static bool heap_find_fit(const Heap *h, uint32_t size, uint32_t *bucket, uint32_t *block)
{
    for (uint32_t b = highest_bit(size); b < HEAP_BUCKETS; b++)
        for (uint32_t n = h->bucket_head[b]; n; n = GUEST(const HeapBlock, n)->next_free)
            if ((GUEST(const HeapBlock, n)->size_flags & ~HEAP_FREE_BIT) >= size) {
                *bucket = b;
                *block = n;
                return true;
            }
    return false;
}

/* A remainder too small for a header and a minimum block stays inside the
 * allocation. */
#define HEAP_MIN_SPLIT 0x10u

/* Write the header of a new free block `rest_va` of `rest` bytes that sits
 * right after `below`, and point the block after it back at it. */
static void heap_new_free_block(Heap *h, uint32_t heap_va, uint32_t below, uint32_t rest_va, uint32_t rest)
{
    HeapBlock *r = GUEST(HeapBlock, rest_va);
    r->size_flags = rest | HEAP_FREE_BIT;
    r->heap = heap_va;
    r->prev = below;
    uint32_t next = rest_va + rest + HEAP_BLOCK_USER;
    if (next < h->end)
        GUEST(HeapBlock, next)->prev = rest_va;
}

/* 0x000DA4D0. Allocate `*size_slot` bytes aligned to `align` from the
 * bucketed heap; 0 when nothing fits (or the heap has no region). The
 * rounded size is written back over the caller's argument, as the original
 * does. When the fit leaves at least HEAP_MIN_SPLIT spare, the block splits:
 * `low_end` hands out its bottom and files the top as a new free block;
 * otherwise the free remainder stays at the bottom (re-filed only when its
 * size class changed) and the allocation is carved from the top. The user
 * pointer is then slid up to the alignment, each skipped dword set to
 * 0xFFFFFFFF. */
static uint32_t heap_alloc(uint32_t heap_va, uint32_t *size_slot, uint32_t align, bool low_end)
{
    Heap *h = GUEST(Heap, heap_va);
    uint32_t size = heap_request_size(*size_slot, align);
    if (!h->first_block)
        return 0;
    *size_slot = size;

    uint32_t b, block;
    if (!heap_find_fit(h, size, &b, &block))
        return 0;
    HeapBlock *blk = GUEST(HeapBlock, block);
    uint32_t have = blk->size_flags & ~HEAP_FREE_BIT;
    uint32_t user;

    if (have - size < HEAP_MIN_SPLIT) {                 /* take it whole */
        bucket_unlink(h, block, have, b);
        blk->size_flags = have;
        user = block + HEAP_BLOCK_USER;
    } else {
        uint32_t rest = have - size - HEAP_BLOCK_USER;
        uint32_t rb = highest_bit(rest);
        if (low_end) {
            bucket_unlink(h, block, have, b);
            uint32_t rest_va = block + size + HEAP_BLOCK_USER;
            blk->size_flags = size;
            heap_new_free_block(h, heap_va, block, rest_va, rest);
            if (h->last_block == block)
                h->last_block = rest_va;
            GUEST(HeapBlock, rest_va)->next_free = h->bucket_head[rb];
            h->bucket_head[rb] = rest_va;
            h->free_bytes += rest;
            user = block + HEAP_BLOCK_USER;
        } else {
            uint32_t top = block + rest + HEAP_BLOCK_USER;
            blk->size_flags = rest | HEAP_FREE_BIT;
            HeapBlock *t = GUEST(HeapBlock, top);
            t->size_flags = size;
            t->heap = heap_va;
            t->prev = block;
            uint32_t next = top + size + HEAP_BLOCK_USER;
            if (next < h->end)
                GUEST(HeapBlock, next)->prev = top;
            if (h->last_block == block)
                h->last_block = top;
            if (rb == b) {
                h->free_bytes += rest - have;           /* same list, smaller block */
            } else {
                bucket_unlink(h, block, have, b);
                blk->next_free = h->bucket_head[rb];
                h->bucket_head[rb] = block;
                h->free_bytes += rest;
            }
            user = top + HEAP_BLOCK_USER;
        }
    }
    if (align > 1)
        while (user & (align - 1)) {
            GUEST_U32(user) = 0xFFFFFFFFu;
            user += 4;
        }
    return user;
}

void memory_glue_heap_alloc(void)
{
    uint32_t align = guest_arg(1);
    bool low_end = (guest_arg(2) & 0xFFu) != 0;
    g_eax = heap_alloc(g_ecx, GUEST(uint32_t, g_esp + 4u), align, low_end);
    guest_return(12);
}

#define ADD(va, len) do { n = add_write_range(out, max, n, (va), (len)); if (n < 0) return -1; } while (0)

/* The write set of a heap_alloc of `size_arg` at `align`, split out so
 * 0x000D97F0 -- which reaches heap_alloc as its own first step -- and
 * 0x0006B6F0 -- which reaches it through the context vtable -- can declare
 * the same thing from their own argument slots. */
static int memory_heap_alloc_writes(GuestRange *out, int max, int n,
                                    uint32_t heap, uint32_t size_arg,
                                    uint32_t align, uint32_t low_end)
{
    const Heap *h = GUEST(const Heap, heap);
    uint32_t size = heap_request_size(size_arg, align);
    uint32_t b, block;
    if (!h->first_block || !heap_find_fit(h, size, &b, &block))
        return n;
    ADD(heap, (uint32_t)sizeof(Heap));
    ADD(block, 0x10);
    uint32_t pred = 0;
    for (uint32_t m = h->bucket_head[b]; m && m != block; m = GUEST(const HeapBlock, m)->next_free)
        pred = m;
    if (pred)
        ADD(pred + (uint32_t)offsetof(HeapBlock, next_free), 4);

    uint32_t have = GUEST(const HeapBlock, block)->size_flags & ~HEAP_FREE_BIT;
    uint32_t user = block + HEAP_BLOCK_USER;
    if (have - size >= HEAP_MIN_SPLIT) {
        uint32_t rest = have - size - HEAP_BLOCK_USER;
        bool low = (low_end & 0xFFu) != 0;
        uint32_t hdr = low ? block + size + HEAP_BLOCK_USER : block + rest + HEAP_BLOCK_USER;
        uint32_t next = hdr + (low ? rest : size) + HEAP_BLOCK_USER;
        ADD(hdr, 0x10);
        if (next < h->end)
            ADD(next, 4);
        if (!low)
            user = hdr + HEAP_BLOCK_USER;
    }
    if (align > 1) {
        uint32_t end = user;
        while (end & (align - 1))
            end += 4;
        for (uint32_t va = user; va < end; ) {
            uint32_t len = end - va < 512 ? end - va : 512;
            ADD(va, len);
            va += len;
        }
    }
    return n;
}

int memory_writes_heap_alloc(GuestRange *out, int max)
{
    return memory_heap_alloc_writes(out, max, 0, g_ecx, guest_arg(0),
                                    guest_arg(1), guest_arg(2) & 0xFFu);
}
#undef ADD

/* 0x000D97F0. The allocator context's alloc slot: take `size` at `align`
 * from this heap, and when first-fit comes up empty grow the heap from the
 * global span and retry -- until the heap asks for nothing, the span cannot
 * cover the ask, the take fails, the grow is refused, or an allocation
 * succeeds. thiscall ecx = heap, args size/align, ret 8. */
static uint32_t heap_alloc_or_grow(uint32_t heap, uint32_t size, uint32_t align)
{
    Heap *h = GUEST(Heap, heap);
    uint32_t p = guest_thiscall(HEAP_ALLOC_VA, heap, 3,
                                (const uint32_t[]){ size, align, h->low_end_0x94 });
    while (p == 0) {
        uint32_t span = h->grow_span_0x98;
        if (span == 0 || span > guest_call(SPAN_AVAIL_VA, 0, 0, 0, NULL))
            break;
        uint32_t base = guest_call(SPAN_TAKE_VA, span, h->low_end_0x94, 0, NULL);
        if (base == 0)
            break;
        if ((guest_thiscall(HEAP_GROW_VA, heap, 2,
                            (const uint32_t[]){ base, base + span }) & 0xFFu) == 0)
            break;
        p = guest_thiscall(HEAP_ALLOC_VA, heap, 3,
                           (const uint32_t[]){ size, align, h->low_end_0x94 });
    }
    return p;
}

void memory_glue_heap_alloc_or_grow(void)
{
    uint32_t heap = g_ecx, size = guest_arg(0), align = guest_arg(1);
    g_eax = heap_alloc_or_grow(heap, size, align);
    guest_return(8);
}

/* Everything the routine can write that the entry state can name: the heap
 * header (both its bookkeeping words at +0x94/+0x98 and everything
 * heap_grow folds in) and the global span's two words. When first-fit
 * already succeeds that is the whole story plus the alloc itself. When it
 * fails, the only way out is the grow path -- and since no old block fits,
 * the retry after a grow can only land in the region taken from the span,
 * whose address span_take computes from the entry state. So the grow
 * writes are named exactly too: the take, the merge, and the new region. */
static int memory_alloc_or_grow_writes(GuestRange *out, int max, int n0, uint32_t heap,
                                       uint32_t size_arg, uint32_t align)
{
    const Heap *h = GUEST(const Heap, heap);
    int n = add_write_range(out, max, n0, heap, (uint32_t)sizeof(Heap));
    if (n < 0)
        return -1;
    n = add_write_range(out, max, n,
                        context_owner() + (uint32_t)offsetof(ContextStack, range_start), 8u);
    if (n < 0)
        return -1;
    uint32_t b, block;
    if (h->first_block && heap_find_fit(h, heap_request_size(size_arg, align), &b, &block))
        return memory_heap_alloc_writes(out, max, n, heap, size_arg, align,
                                        h->low_end_0x94);
    uint32_t span = h->grow_span_0x98;
    const Span8 *sp = GUEST(const Span8,
                            context_owner() + (uint32_t)offsetof(ContextStack, span_start));
    if (span == 0 || span > sp->hi - sp->lo)
        return n;                       /* the take fails: nothing else is written */
    /* A grow onto an existing heap merges with the neighbour block, and the
     * retry alloc then splits inside the merged block -- which reaches into
     * the old arena at a place no entry-state prediction can name. Decline
     * rather than under-declare: the harness runs the original alone. */
    if (h->first_block)
        return -1;
    /* The loop takes `span` at a time and retries until the request fits, so
     * it takes ceil(request / span) -- each take contiguous with the last,
     * from the bottom or the top of the span. */
    uint32_t need = heap_request_size(size_arg, align) + 0x2000u;
    uint32_t takes = (need + span - 1u) / span;
    uint32_t avail = (sp->hi - sp->lo) / span;
    if (takes > avail)
        takes = avail;
    if (takes > 400u * 512u / span)     /* the range budget: decline a huge grow */
        return -1;
    uint32_t first = (h->low_end_0x94 & 0xFFu) ? sp->lo : sp->hi - takes * span;
    n = memory_heap_grow_writes(out, max, n, heap, first, first + span);
    if (n < 0)
        return -1;
    uint32_t hi_g = first + takes * span;
    for (uint32_t va = first; va < hi_g; ) {
        uint32_t len = hi_g - va < 512 ? hi_g - va : 512;
        n = add_write_range(out, max, n, va, len);
        if (n < 0)
            return -1;
        va += len;
    }
    return n;
}

int memory_writes_heap_alloc_or_grow(GuestRange *out, int max)
{
    return memory_alloc_or_grow_writes(out, max, 0, g_ecx, guest_arg(0), guest_arg(1));
}

/* 0x000D98A0: construct a heap of the class with the vtable at 0x002338D8 on its base
 * (0x000DA360, which empties it): which end of the global span it takes memory from, how
 * much it takes each time it grows, and a first region of `size` bytes, taken from the span
 * straight away when the span has that much left. A size of 0 leaves the heap empty. */
#define HEAP_BASE_CONSTRUCT_VA 0x000DA360u
#define VTABLE_2338D8 0x002338D8u

static void heap_construct_with_region(uint32_t self, uint32_t size, uint8_t low_end, uint32_t grow_span)
{
    Heap *heap = GUEST(Heap, self);

    guest_thiscall(HEAP_BASE_CONSTRUCT_VA, self, 0, NULL);
    heap->unknown_0x00 = VTABLE_2338D8;
    heap->low_end_0x94 = low_end;
    heap->grow_span_0x98 = grow_span;
    if (size == 0 || size > guest_thiscall(SPAN_AVAIL_VA, grow_span, 0, NULL))
        return;
    const uint32_t start = guest_call(SPAN_TAKE_VA, size, low_end, 0, NULL);
    if (start) {
        const uint32_t region[2] = { start, start + size };
        guest_thiscall(HEAP_GROW_VA, self, 2, region);
    }
}

/* thiscall, three arguments (first size, low-end byte, bytes per growth); ret 12; eax = this */
void memory_glue_heap_construct_with_region(void)
{
    const uint32_t self = g_ecx;
    heap_construct_with_region(self, guest_arg(0), (uint8_t)guest_arg(1), guest_arg(2));
    g_eax = self;
    guest_return(12);
}

/* The heap, and when the span can serve the first region: the span's two words and the
 * header of the one free block the region becomes (the heap is empty at that point, so
 * growing it only sets it up; a region too small for a header gets none). */
int memory_writes_heap_construct_with_region(GuestRange *out, int max)
{
    const ContextStack *c = context_stack();
    const uint32_t size = guest_arg(0);
    const bool low_end = (guest_arg(1) & 0xFFu) != 0;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Heap));

    if (size == 0 || size > c->range_end - c->range_start)
        return n;
    const uint32_t start = low_end ? c->range_start : c->range_end - size;
    n = add_write_range(out, max, n, context_owner() + (uint32_t)offsetof(ContextStack, range_start), 2u * sizeof(uint32_t));
    if (start && size >= sizeof(HeapBlock))
        n = add_write_range(out, max, n, start, sizeof(HeapBlock));
    return n;
}

/* 0x0006B6F0. The game's aligned allocation: ask the current allocator
 * context which routine owns allocation and call it with the caller's size
 * and a fixed 16-byte alignment. Like the free() beside it, the whole of
 * this routine is that choice, and anything but the known allocator is
 * declined rather than guessed at. */
static uint32_t heap_alloc_target(void)
{
    uint32_t ctx = context_stack()->current;
    if (ctx == 0)
        return 0;
    return GUEST_U32(GUEST_U32(ctx) + HEAP_ALLOC_SLOT);
}

void memory_glue_heap_alloc_16(void)
{
    uint32_t ctx = context_stack()->current;
    uint32_t size = guest_arg(0);
    g_eax = guest_call(heap_alloc_target(), ctx, g_edx, 2,
                       (const uint32_t[]){ size, 0x10u });
    guest_return(0);
}

int memory_writes_heap_alloc_16(GuestRange *out, int max)
{
    if (heap_alloc_target() != HEAP_ALLOC_GROW_VA)
        return -1;                      /* some other allocator: unknown */
    return memory_alloc_or_grow_writes(out, max, 0, context_stack()->current,
                                       guest_arg(0), 0x10u);
}

/* ------------------------------------------------------------------ */

/* The vector manager singleton: [0x00270A80] is the allocator-facing
 * interface object, its first word the vtable. Slot +0x10 allocates a
 * block (the 0x00181520 wrapper around the aligned allocator) and slot
 * +0x14 releases one (the 0x00181540 wrapper around free). Anything else
 * in those slots is declined rather than guessed at. */
#define VECTOR_MGR_VA       0x00270A80u
#define VECTOR_ALLOC_VA     0x00181520u
#define VECTOR_FREE_VA      0x00181540u
#define VECTOR_COPY_VA      0x000B9BC0u
#define VECTOR_TAG          0x12u

/* Grow the {block, count, capacity} vector at `vec` to `new_cap` elements
 * of `elem` bytes each: take a fresh block through the manager's alloc
 * slot, copy the old contents across with the title's own memmove, hand
 * the old block back through the free slot when its capacity word is not
 * the external-memory mark, and store the new block and capacity. The
 * count word is left alone -- the caller owns it. The result register is
 * the free wrapper's answer, or the untouched capacity word when no free
 * happens. */
static uint32_t heap_vector_reserve(uint32_t vec, uint32_t new_cap, uint32_t elem)
{
    uint32_t mgr = GUEST_U32(VECTOR_MGR_VA);
    uint32_t vt = GUEST_U32(mgr);
    uint32_t alloc_at = vt + 0x10u;
    uint32_t free_at = vt + 0x14u;
    uint32_t count_at = vec + 4u;
    uint32_t cap_at = vec + 8u;
    uint32_t old = GUEST_U32(vec);
    uint32_t old_count = GUEST_U32(count_at);
    uint32_t old_cap = GUEST_U32(cap_at);
    uint32_t newbytes = new_cap * elem;
    uint32_t oldbytes = old_count * elem;

    uint32_t blk = guest_call(GUEST_U32(alloc_at), mgr, newbytes, 2,
                              (const uint32_t[]){ newbytes, VECTOR_TAG });
    guest_call(VECTOR_COPY_VA, old, newbytes, 3,
               (const uint32_t[]){ blk, old, oldbytes });

    uint32_t res = old_cap;
    if ((int32_t)old_cap >= 0) {
        uint32_t freebytes = (old_cap & 0x7FFFFFFFu) * elem;
        res = guest_call(GUEST_U32(free_at), mgr, vt, 3,
                         (const uint32_t[]){ old, freebytes, VECTOR_TAG });
    }

    *GUEST(volatile uint32_t, vec) = blk;
    *GUEST(volatile uint32_t, cap_at) = new_cap;
    return res;
}

/* The write set: whatever the free of the old block writes, whatever the
 * allocation writes (first-fit only -- a heap grow moves the arena and the
 * retry lands where no entry-state prediction can name the block), the
 * copied-into span of the new block, and the two vector words. */
static int memory_reserve_writes(GuestRange *out, int max, uint32_t vec,
                                 uint32_t new_cap, uint32_t elem)
{
    const char *probe = getenv("DAH_RESERVE_PROBE");
    uint32_t mgr = GUEST_U32(VECTOR_MGR_VA);
    uint32_t vt = GUEST_U32(mgr);
    uint32_t alloc_at = vt + 0x10u;
    uint32_t free_at = vt + 0x14u;
    if (GUEST_U32(alloc_at) != VECTOR_ALLOC_VA || GUEST_U32(free_at) != VECTOR_FREE_VA) {
        if (probe) fprintf(stderr, "[RESERVE] decline vtable %08X\n", vt);
        return -1;                      /* some other interface: unknown */
    }
    if (heap_alloc_target() != HEAP_ALLOC_GROW_VA || heap_dealloc_target() != HEAP_FREE_VA) {
        if (probe) fprintf(stderr, "[RESERVE] decline target\n");
        return -1;
    }
    uint32_t heap = context_stack()->current;
    if (heap == 0) {
        if (probe) fprintf(stderr, "[RESERVE] decline no heap\n");
        return -1;
    }
    const Heap *h = GUEST(const Heap, heap);
    uint32_t count_at = vec + 4u;
    uint32_t cap_at = vec + 8u;
    uint32_t old = GUEST_U32(vec);
    uint32_t old_count = GUEST_U32(count_at);
    int32_t old_cap = (int32_t)GUEST_U32(cap_at);
    uint32_t newbytes = new_cap * elem;
    uint32_t oldbytes = old_count * elem;

    int n = 0;
    if (old_cap >= 0) {
        n = memory_heap_free_writes(out, max, old);
        if (n < 0) {
            if (probe) fprintf(stderr, "[RESERVE] decline free old=%08X\n", old);
            return -1;
        }
    }

    uint32_t size = heap_request_size(newbytes + 0x10u, 0x10u);
    uint32_t b, block;
    if (!h->first_block || !heap_find_fit(h, size, &b, &block)) {
        if (probe) fprintf(stderr, "[RESERVE] decline grow first=%08X size=%X\n",
                           h->first_block, size);
        return -1;                      /* the grow path: block unnamed */
    }
    n = memory_heap_alloc_writes(out, max, n, heap, newbytes + 0x10u, 0x10u,
                                 h->low_end_0x94);
    if (n < 0)
        return -1;

    /* where the returned user pointer lands, so the copy's destination span
     * can be named: the same block the fit found, carved the same way, slid
     * up to the alignment the same way. */
    uint32_t have = GUEST(const HeapBlock, block)->size_flags & ~HEAP_FREE_BIT;
    uint32_t user = block + HEAP_BLOCK_USER;
    if (have - size >= HEAP_MIN_SPLIT && !(h->low_end_0x94 & 0xFFu))
        user = block + (have - size - HEAP_BLOCK_USER) + 2u * HEAP_BLOCK_USER;
    while (user & 0xFu)
        user += 4u;
    for (uint32_t va = user; va < user + oldbytes; ) {
        uint32_t len = user + oldbytes - va < 512u ? user + oldbytes - va : 512u;
        n = add_write_range(out, max, n, va, len);
        if (n < 0)
            return -1;
        va += len;
    }

    n = add_write_range(out, max, n, vec, 4u);
    if (n < 0)
        return -1;
    return add_write_range(out, max, n, cap_at, 4u);
}

/* 0x000B9F30. Reserve an explicit new capacity: vector at arg0, capacity
 * at arg1, element size at arg2. */
void memory_glue_vector_reserve(void)
{
    uint32_t entry_esp = g_esp;
    uint32_t vec = guest_arg(0), new_cap = guest_arg(1), elem = guest_arg(2);
    g_esp = entry_esp - 0x40u;
    g_eax = heap_vector_reserve(vec, new_cap, elem);
    g_esp = entry_esp;
    guest_return(0);
}

int memory_writes_vector_reserve(GuestRange *out, int max)
{
    return memory_reserve_writes(out, max, guest_arg(0), guest_arg(1), guest_arg(2));
}

/* 0x000B9FA0. Double the capacity, or start at one element when the
 * vector has none. Element size is the first stack argument after the
 * vector; the one after it is not read. */
void memory_glue_vector_reserve_double(void)
{
    uint32_t entry_esp = g_esp;
    uint32_t vec = guest_arg(0), elem = guest_arg(1);
    uint32_t count_at = vec + 4u;
    uint32_t old_count = GUEST_U32(count_at);
    uint32_t new_cap = old_count ? old_count + old_count : 1u;
    g_esp = entry_esp - 0x40u;
    g_eax = heap_vector_reserve(vec, new_cap, elem);
    g_esp = entry_esp;
    guest_return(0);
}

int memory_writes_vector_reserve_double(GuestRange *out, int max)
{
    uint32_t vec = guest_arg(0);
    uint32_t count_at = vec + 4u;
    uint32_t old_count = GUEST_U32(count_at);
    uint32_t new_cap = old_count ? old_count + old_count : 1u;
    return memory_reserve_writes(out, max, vec, new_cap, guest_arg(1));
}

/* 0x000BC370. Push arg0 onto the dword vector inline at this->+0x114
 * ({block, count, capacity} at +0x114/+0x118/+0x11C): when count == capacity
 * (masked) double the vector through 0x000B9FA0 (vector_reserve_double,
 * element size 4), then store arg0 at block[count], bump the count and return
 * it. The word at arg0->+6 is incremented on every call, before the reserve
 * check. thiscall (ecx = owner); (arg0); ret 4; eax = the new count.
 * Reached by tail jump from the search-and-clear pair 0x000BB000/0x000BB050
 * and from 0x000BB0A0, which pass (ecx = this->+8, arg0 slot = this). */
#define VECTOR_RESERVE_DOUBLE_VA 0x000B9FA0u
#define VECTOR_PUSH_VEC_OFF      0x114u
#define VECTOR_PUSH_FLAG_OFF     6u

int vector_push_writes(GuestRange *out, int max, int n, uint32_t obj, uint32_t arg0)
{
    uint32_t vec = obj + VECTOR_PUSH_VEC_OFF;
    uint32_t count = GUEST_U32(vec + 4u);
    uint32_t cap = GUEST_U32(vec + 8u);
    if (count == (cap & 0x7FFFFFFFu))
        return -1;   /* the reserve path: the post-grow block pointer is not
                      * nameable here (vector_reserve_double declines the same
                      * grow path); the search-and-clear callers skip it too */
    n = add_write_range(out, max, n, arg0 + VECTOR_PUSH_FLAG_OFF, 2u);
    if (n < 0) return -1;
    n = add_write_range(out, max, n, GUEST_U32(vec) + count * 4u, 4u);
    if (n < 0) return -1;
    n = add_write_range(out, max, n, vec + 4u, 4u);   /* the count bump */
    return n;
}

int memory_writes_vector_push(GuestRange *out, int max)
{
    return vector_push_writes(out, max, 0, g_ecx, guest_arg(0));
}

static uint32_t vector_push(uint32_t obj, uint32_t arg0)
{
    uint32_t vec = obj + VECTOR_PUSH_VEC_OFF;
    uint32_t count_at = vec + 4u, cap_at = vec + 8u;
    uint16_t *flag = GUEST(uint16_t, arg0 + VECTOR_PUSH_FLAG_OFF);
    *flag = (uint16_t)(*flag + 1u);
    uint32_t count = GUEST_U32(count_at);
    uint32_t cap = GUEST_U32(cap_at);
    if (count == (cap & 0x7FFFFFFFu)) {
        uint32_t args[2] = { vec, 4u };
        guest_call(VECTOR_RESERVE_DOUBLE_VA, count, 0, 2, args);
    }
    uint32_t block = GUEST_U32(vec);           /* the reserve may have moved it */
    count = GUEST_U32(count_at);
    uint32_t slot = block + count * 4u;
    *GUEST(uint32_t, slot) = arg0;
    count += 1u;
    *GUEST(uint32_t, count_at) = count;
    return count;
}

void memory_glue_vector_push(void)
{
    g_eax = vector_push(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x000BB0A0. Search the dword array at this->+0x7C for arg0 among
 * this->+0x80 entries and clear the found slot (when nothing matches, the
 * slot just before the array: the original's index is -1). Then, when
 * this->+8 is non-zero, store this into the arg0 slot and tail-jump to
 * 0x000BC370 (vector_push) with ecx = this->+8, passing this as its arg0;
 * otherwise return 0. thiscall (ecx = owner); (arg0); ret 4; eax = 0 or the
 * pushed count. Siblings 0x000BB000/0x000BB050 are the same shape on other
 * array/count field pairs. */
#define SEARCH_ARRAY_OFF  0x7Cu
#define SEARCH_COUNT_OFF  0x80u
#define SEARCH_NEXT_OFF   8u
#define SEARCH_PUSH_VA    0x000BC370u

static uint32_t search_clear(uint32_t self, uint32_t arg0)
{
    uint32_t array_at = self + SEARCH_ARRAY_OFF;
    uint32_t count_at = self + SEARCH_COUNT_OFF;
    uint32_t array = GUEST_U32(array_at);
    int32_t count = (int32_t)GUEST_U32(count_at);
    int32_t i = 0;
    while (i < count) {
        uint32_t slot = array + (uint32_t)i * 4u;
        if (GUEST_U32(slot) == arg0)
            break;
        i += 1;
    }
    if (i >= count)
        i = -1;                     /* not found: the original clears array[-1] */
    uint32_t found = array + (uint32_t)i * 4u;
    *GUEST(uint32_t, found) = 0u;
    return GUEST_U32(self + SEARCH_NEXT_OFF);
}

void memory_glue_search_clear_forward(void)
{
    uint32_t self = g_ecx;
    uint32_t next = search_clear(self, guest_arg(0));
    if (!next) {
        g_eax = 0;
        guest_return(4);
        return;
    }
    *GUEST(uint32_t, g_esp + 4u) = self;   /* the arg0 slot: vector_push's arg0 */
    g_ecx = next;
    guest_tail_jump(SEARCH_PUSH_VA, next);
}

int memory_writes_search_clear_forward(GuestRange *out, int max)
{
    uint32_t self = g_ecx, arg0 = guest_arg(0);
    uint32_t array = GUEST_U32(self + SEARCH_ARRAY_OFF);
    int32_t count = (int32_t)GUEST_U32(self + SEARCH_COUNT_OFF);
    int32_t i = 0;
    while (i < count) {
        if (GUEST_U32(array + (uint32_t)i * 4u) == arg0)
            break;
        i += 1;
    }
    if (i >= count)
        i = -1;
    int n = 0;
    n = add_write_range(out, max, n, array + (uint32_t)i * 4u, 4u);
    if (n < 0) return -1;
    uint32_t next = GUEST_U32(self + SEARCH_NEXT_OFF);
    if (!next)
        return n;                       /* returns 0: no further writes */
    n = add_write_range(out, max, n, g_esp + 4u, 4u);   /* the arg0 slot */
    if (n < 0) return -1;
    return vector_push_writes(out, max, n, next, self);
}

/* 0x000BB050 and 0x000BB000: the same search-clear-and-forward shape as
 * 0x000BB0A0, on the array/count field pairs +0x88/+0x8C and +0x94/+0x98
 * (the next pointer stays at +8 and the tail jump target is the same). */
static uint32_t search_clear_off(uint32_t self, uint32_t arg0,
                                 uint32_t array_off, uint32_t count_off)
{
    uint32_t array = GUEST_U32(self + array_off);
    int32_t count = (int32_t)GUEST_U32(self + count_off);
    int32_t i = 0;
    while (i < count) {
        uint32_t slot = array + (uint32_t)i * 4u;
        if (GUEST_U32(slot) == arg0)
            break;
        i += 1;
    }
    if (i >= count)
        i = -1;                     /* not found: the original clears array[-1] */
    uint32_t found = array + (uint32_t)i * 4u;
    *GUEST(uint32_t, found) = 0u;
    return GUEST_U32(self + SEARCH_NEXT_OFF);
}

void memory_glue_search_clear_88(void)   /* 0xBB050: array +0x88, count +0x8C */
{
    uint32_t self = g_ecx;
    uint32_t next = search_clear_off(self, guest_arg(0), 0x88u, 0x8Cu);
    if (!next) {
        g_eax = 0;
        guest_return(4);
        return;
    }
    *GUEST(uint32_t, g_esp + 4u) = self;   /* the arg0 slot for the tail jump */
    g_ecx = next;
    guest_tail_jump(SEARCH_PUSH_VA, next);
}

void memory_glue_search_clear_94(void)   /* 0xBB000: array +0x94, count +0x98 */
{
    uint32_t self = g_ecx;
    uint32_t next = search_clear_off(self, guest_arg(0), 0x94u, 0x98u);
    if (!next) {
        g_eax = 0;
        guest_return(4);
        return;
    }
    *GUEST(uint32_t, g_esp + 4u) = self;
    g_ecx = next;
    guest_tail_jump(SEARCH_PUSH_VA, next);
}

static int search_clear_off_writes(GuestRange *out, int max, uint32_t self,
                                   uint32_t arg0, uint32_t array_off, uint32_t count_off)
{
    uint32_t array = GUEST_U32(self + array_off);
    int32_t count = (int32_t)GUEST_U32(self + count_off);
    int32_t i = 0;
    while (i < count) {
        if (GUEST_U32(array + (uint32_t)i * 4u) == arg0)
            break;
        i += 1;
    }
    if (i >= count)
        i = -1;
    int n = 0;
    n = add_write_range(out, max, n, array + (uint32_t)i * 4u, 4u);
    if (n < 0) return -1;
    uint32_t next = GUEST_U32(self + SEARCH_NEXT_OFF);
    if (!next)
        return n;
    n = add_write_range(out, max, n, g_esp + 4u, 4u);
    if (n < 0) return -1;
    return vector_push_writes(out, max, n, next, self);
}

int memory_writes_search_clear_88(GuestRange *out, int max)
{
    return search_clear_off_writes(out, max, g_ecx, guest_arg(0), 0x88u, 0x8Cu);
}

int memory_writes_search_clear_94(GuestRange *out, int max)
{
    return search_clear_off_writes(out, max, g_ecx, guest_arg(0), 0x94u, 0x98u);
}

/* ------------------------------------------------------------------ */

/* The dword-vector family: {count, capacity, block} at `vec`, elements of
 * four bytes, grown through the game's own allocator and free rather than
 * the manager interface the reserve pair above uses. */
#define VECTOR_GROW_ALLOC_VA 0x0006B6F0u
#define VECTOR_GROW_FREE_VA  0x0006B710u
#define VECTOR_ENSURE_VA     0x00097600u
#define VECTOR_SHIFT_INSERT_VA 0x0005C370u

/* Where a heap_alloc of `size_arg` at `align` will hand out its first byte
 * when first-fit already succeeds: the fitted block carved the way the
 * allocator carves it, slid up to the alignment. False when there is no
 * fit to name (the grow path, or a heap with no region). */
static bool heap_alloc_user_ptr(const Heap *h, uint32_t size_arg, uint32_t align,
                                uint32_t *user_out)
{
    uint32_t size = heap_request_size(size_arg, align);
    uint32_t b, block;
    if (!h->first_block || !heap_find_fit(h, size, &b, &block))
        return false;
    uint32_t have = GUEST(const HeapBlock, block)->size_flags & ~HEAP_FREE_BIT;
    uint32_t user = block + HEAP_BLOCK_USER;
    if (have - size >= HEAP_MIN_SPLIT && !(h->low_end_0x94 & 0xFFu))
        user = block + (have - size - HEAP_BLOCK_USER) + 2u * HEAP_BLOCK_USER;
    while (user & (align - 1u))
        user += 4u;
    *user_out = user;
    return true;
}

/* ------------------------------------------ allocate, then construct */

/* The write set of one call of the game's allocation, for any routine that makes one.
 * Two heap classes can be current: the one that grows from the global span, and the
 * fixed one, whose allocation slot (0x000DA8B0) always carves from the low end.
 * -1 for any other allocator, and where memory_alloc_or_grow_writes declines: a heap
 * that already has a region and must take another. */
int memory_alloc_16_writes(GuestRange *out, int max, int n, uint32_t size)
{
    uint32_t heap = context_stack()->current;
    uint32_t target = heap_alloc_target();
    if (n < 0)
        return -1;
    if (target == HEAP_ALLOC_GROW_VA)
        return memory_alloc_or_grow_writes(out, max, n, heap, size, 0x10u);
    if (target == HEAP_ALLOC_FIXED_VA)
        return memory_heap_alloc_writes(out, max, n, heap, size, 0x10u, 1u);
    return -1;
}

/* The same, and the block handed out: `size` bytes, the request, is what the caller may
 * fill (the allocator reserves the alignment slack on top of it). First fit names the
 * block from the entry state. With no fit there are three cases: the heap's first
 * region, which is declared whole and holds the block; a refusal, which hands out null
 * and constructs nothing; or a second region, already declined above. */
int memory_alloc_16_object_writes(GuestRange *out, int max, int n, uint32_t size)
{
    n = memory_alloc_16_writes(out, max, n, size);
    if (n < 0)
        return -1;
    const Heap *h = GUEST(const Heap, context_stack()->current);
    uint32_t object, bucket, block;
    if (heap_alloc_target() == HEAP_ALLOC_FIXED_VA) {
        if (!h->first_block
            || !heap_find_fit(h, heap_request_size(size, 0x10u), &bucket, &block))
            return n;
        object = (block + HEAP_BLOCK_USER + 0xFu) & ~0xFu;
    } else if (!heap_alloc_user_ptr(h, size, 0x10u, &object)) {
        return n;
    }
    return add_write_range(out, max, n, object, size);
}

/* The same for a caller that names the heap itself and asks its allocation slot, at an
 * alignment of 16, instead of the game's allocation. */
int memory_heap_take_writes(GuestRange *out, int max, int n, uint32_t heap, uint32_t size)
{
    const uint32_t target = GUEST_U32(GUEST_U32(heap) + HEAP_ALLOC_SLOT), align = 0x10u;
    const Heap *h = GUEST(const Heap, heap);
    uint32_t object, bucket, block;
    if (n < 0)
        return -1;
    if (target == HEAP_ALLOC_GROW_VA) {
        n = memory_alloc_or_grow_writes(out, max, n, heap, size, align);
        if (n < 0 || !heap_alloc_user_ptr(h, size, align, &object))
            return n;
    } else if (target == HEAP_ALLOC_FIXED_VA) {
        n = memory_heap_alloc_writes(out, max, n, heap, size, align, 1u);
        if (n < 0 || !h->first_block || !heap_find_fit(h, heap_request_size(size, align), &bucket, &block))
            return n;
        object = (block + HEAP_BLOCK_USER + align - 1u) & ~(align - 1u);
    } else {
        return -1;
    }
    return add_write_range(out, max, n, object, size);
}

/* 0x000DA8B0. The fixed heap's allocation slot (vtable 0x002339C0): first fit, carved
 * from the low end of the free block, and null when nothing fits: this heap never
 * grows. */
static uint32_t heap_alloc_fixed(uint32_t heap, uint32_t size, uint32_t align)
{
    const uint32_t from_low_end = 1u;
    return guest_call(HEAP_ALLOC_VA, heap, size, 3,
                      (const uint32_t[]){ size, align, from_low_end });
}

/* thiscall (size, align); the allocator's answer is the result */
void memory_glue_heap_alloc_fixed(void)
{
    g_eax = heap_alloc_fixed(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int memory_writes_heap_alloc_fixed(GuestRange *out, int max)
{
    return memory_heap_alloc_writes(out, max, 0, g_ecx, guest_arg(0), guest_arg(1), 1u);
}

/* 0x00181520. The vector manager's allocation slot: the game's allocation with 16 bytes
 * of room added to the request. The manager itself is not used, and the second argument
 * (a tag) is ignored. */
enum { VECTOR_BLOCK_EXTRA = 0x10 };

static uint32_t vector_manager_alloc(uint32_t manager, uint32_t size)
{
    const uint32_t padded = size + VECTOR_BLOCK_EXTRA;
    return guest_thiscall(HEAP_ALLOC_16_VA, manager, 1, &padded);
}

/* thiscall (size, tag); the block is the result */
void memory_glue_vector_manager_alloc(void)
{
    g_eax = vector_manager_alloc(g_ecx, guest_arg(0));
    guest_return(8);
}

int memory_writes_vector_manager_alloc(GuestRange *out, int max)
{
    return memory_alloc_16_writes(out, max, 0, guest_arg(0) + VECTOR_BLOCK_EXTRA);
}

/* An empty vector whose storage is taken at construction. */
typedef struct {
    uint32_t count;              /* +0x00 */
    uint32_t capacity;           /* +0x04  elements the block holds */
    uint32_t block;              /* +0x08  the elements; null when the allocation failed */
} StoredVector;
_Static_assert(offsetof(StoredVector, block) == 0x08, "StoredVector layout");
_Static_assert(sizeof(StoredVector) == 0x0C, "StoredVector size");

enum {
    VECTOR_FIRST_CAPACITY = 7,
    VECTOR_DWORD_BYTES = 4,
    VECTOR_TRIPLE_BYTES = 12
};

/* Make the vector empty and give it a block for `capacity` elements. The elements are not
 * cleared, and a failed allocation leaves a null block beside the full capacity (kept).
 * `self` is the object under construction, handed on to the allocation untouched. */
static void stored_vector_init(StoredVector *v, uint32_t self, uint32_t capacity,
                               uint32_t element_bytes)
{
    const uint32_t bytes = capacity * element_bytes;
    v->count = 0;
    v->capacity = capacity;
    v->block = guest_thiscall(HEAP_ALLOC_16_VA, self, 1, &bytes);
}

/* What constructing one writes: the owner's `owner_bytes` and the allocation. */
static int stored_vector_init_writes(GuestRange *out, int max, uint32_t owner,
                                     uint32_t owner_bytes, uint32_t capacity,
                                     uint32_t element_bytes)
{
    int n = add_write_range(out, max, 0, owner, owner_bytes);
    return memory_alloc_16_writes(out, max, n, capacity * element_bytes);
}

/* 0x00038120. Construct an empty vector with room for seven dwords. */
static void dword_vector_init(uint32_t self)
{
    stored_vector_init(GUEST(StoredVector, self), self, VECTOR_FIRST_CAPACITY,
                       VECTOR_DWORD_BYTES);
}

/* thiscall, no arguments; the object is the result. The original saves one register, so
 * the allocation runs one word further down the stack. */
void memory_glue_dword_vector_init(void)
{
    uint32_t self = g_ecx, entry = g_esp;
    g_esp = entry - 4u;
    dword_vector_init(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_dword_vector_init(GuestRange *out, int max)
{
    return stored_vector_init_writes(out, max, g_ecx, (uint32_t)sizeof(StoredVector),
                                     VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
}

/* 0x00095220. Construct an empty vector with room for seven 12-byte elements. */
static void triple_vector_init(uint32_t self)
{
    stored_vector_init(GUEST(StoredVector, self), self, VECTOR_FIRST_CAPACITY,
                       VECTOR_TRIPLE_BYTES);
}

/* thiscall, no arguments; the object is the result; one register saved, as above */
void memory_glue_triple_vector_init(void)
{
    uint32_t self = g_ecx, entry = g_esp;
    g_esp = entry - 4u;
    triple_vector_init(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_triple_vector_init(GuestRange *out, int max)
{
    return stored_vector_init_writes(out, max, g_ecx, (uint32_t)sizeof(StoredVector),
                                     VECTOR_FIRST_CAPACITY, VECTOR_TRIPLE_BYTES);
}

/* 0x0005A200. Construct the table the level's start-up keeps at 0x0025AC58: an empty
 * vector with room for eight 76-byte records, marked as owning its block (its destructor
 * frees the block only then), and a limit of 9999999. */
enum { RECORD_TABLE_CAPACITY = 8, RECORD_TABLE_RECORD_BYTES = 76,
       RECORD_TABLE_LIMIT = 9999999 };

typedef struct {
    uint8_t      block_is_borrowed;  /* +0x00 */
    uint8_t      unknown_0x01[3];
    StoredVector records;            /* +0x04 */
    uint32_t     unknown_0x10;       /* +0x10  0 */
    uint32_t     unknown_0x14;       /* +0x14  9999999 */
} RecordTable76;
_Static_assert(offsetof(RecordTable76, records) == 0x04, "RecordTable76 layout");
_Static_assert(offsetof(RecordTable76, unknown_0x10) == 0x10, "RecordTable76 layout");
_Static_assert(sizeof(RecordTable76) == 0x18, "RecordTable76 size");

static void record_table_init(RecordTable76 *t, uint32_t self)
{
    t->block_is_borrowed = 0;
    stored_vector_init(&t->records, self, RECORD_TABLE_CAPACITY, RECORD_TABLE_RECORD_BYTES);
    t->unknown_0x10 = 0;
    t->unknown_0x14 = RECORD_TABLE_LIMIT;
}

/* thiscall, no arguments; the object is the result; one register saved, as above */
void memory_glue_record_table_init(void)
{
    uint32_t self = g_ecx, entry = g_esp;
    g_esp = entry - 4u;
    record_table_init(GUEST(RecordTable76, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_record_table_init(GuestRange *out, int max)
{
    return stored_vector_init_writes(out, max, g_ecx, (uint32_t)sizeof(RecordTable76),
                                     RECORD_TABLE_CAPACITY, RECORD_TABLE_RECORD_BYTES);
}

/* 0x00039020. Construct a keyed entry: the key copied from the caller's, then a value of
 * the class with the vtable at 0x00228A70, an empty vector with room for seven dwords.
 * The value's base class is constructed first (0x0003A400). */
#define DWORD_VECTOR_VALUE_VTABLE  0x00228A70u
#define KEYED_VALUE_BASE_INIT_VA   0x0003A400u

typedef struct {
    uint32_t     key;            /* +0x00 */
    uint32_t     value_vtable;   /* +0x04 */
    StoredVector value;          /* +0x08 */
} KeyedDwordVector;
_Static_assert(offsetof(KeyedDwordVector, value_vtable) == 0x04, "KeyedDwordVector layout");
_Static_assert(offsetof(KeyedDwordVector, value) == 0x08, "KeyedDwordVector layout");
_Static_assert(sizeof(KeyedDwordVector) == 0x14, "KeyedDwordVector size");

static void keyed_dword_vector_init(uint32_t self, uint32_t key_va)
{
    KeyedDwordVector *entry = GUEST(KeyedDwordVector, self);
    uint32_t value = self + (uint32_t)offsetof(KeyedDwordVector, value_vtable);

    entry->key = *GUEST(const uint32_t, key_va);
    guest_thiscall(KEYED_VALUE_BASE_INIT_VA, value, 0, NULL);
    entry->value_vtable = DWORD_VECTOR_VALUE_VTABLE;
    stored_vector_init(&entry->value, value, VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
}

/* thiscall (pointer to the key); the object is the result; two registers saved */
void memory_glue_keyed_dword_vector_init(void)
{
    uint32_t self = g_ecx, key_va = guest_arg(0), entry = g_esp;
    g_esp = entry - 8u;
    keyed_dword_vector_init(self, key_va);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

int memory_writes_keyed_dword_vector_init(GuestRange *out, int max)
{
    return stored_vector_init_writes(out, max, g_ecx, (uint32_t)sizeof(KeyedDwordVector),
                                     VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
}

/* ------------------------------------------ several allocations in one routine
 *
 * One allocation's write set can be read off the entry state; the next one's cannot, as
 * it meets the free lists the first one left. The preview below plays a run of
 * allocations forward without touching guest memory: the steps of heap_alloc on a host
 * copy of the bucket heads and a short list of the block words changed so far. What it
 * declares is every word those steps store, and the heap header whole. */
enum { HEAP_PREVIEW_WORDS = 96 };        /* an allocation changes at most 7 */

typedef struct { uint32_t va, value; } HeapPreviewWord;

typedef struct {
    GuestRange *out;
    int max, n;                          /* the ranges declared so far; n -1: declined */
    uint32_t heap;
    uint32_t bucket_head[HEAP_BUCKETS];
    HeapPreviewWord changed[HEAP_PREVIEW_WORDS];
    int changed_count;
    bool low_end;                        /* hand out the bottom of a split block */
    bool can_grow;
} HeapPreview;

static uint32_t heap_preview_load(const HeapPreview *p, uint32_t va)
{
    for (int i = 0; i < p->changed_count; i++)
        if (p->changed[i].va == va)
            return p->changed[i].value;
    return GUEST_U32(va);
}

static void heap_preview_store(HeapPreview *p, uint32_t va, uint32_t value)
{
    for (int i = 0; i < p->changed_count; i++)
        if (p->changed[i].va == va) {
            p->changed[i].value = value;
            return;
        }
    if (p->changed_count == HEAP_PREVIEW_WORDS) {
        p->n = -1;
        return;
    }
    p->changed[p->changed_count++] = (HeapPreviewWord){ va, value };
    p->n = add_write_range(p->out, p->max, p->n, va, (uint32_t)sizeof(uint32_t));
}

static uint32_t heap_preview_size(const HeapPreview *p, uint32_t block)
{
    return heap_preview_load(p, block + (uint32_t)offsetof(HeapBlock, size_flags)) & ~HEAP_FREE_BIT;
}

static uint32_t heap_preview_next(const HeapPreview *p, uint32_t block)
{
    return heap_preview_load(p, block + (uint32_t)offsetof(HeapBlock, next_free));
}

/* Start from the entry state, after the `n` ranges the caller already has. */
static HeapPreview heap_preview_begin(GuestRange *out, int max, int n)
{
    HeapPreview p = { .out = out, .max = max, .n = n, .heap = context_stack()->current };
    uint32_t target = heap_alloc_target();
    if (target != HEAP_ALLOC_GROW_VA && target != HEAP_ALLOC_FIXED_VA) {
        p.n = -1;                        /* some other allocator: unknown */
        return p;
    }
    const Heap *h = GUEST(const Heap, p.heap);
    memcpy(p.bucket_head, h->bucket_head, sizeof p.bucket_head);
    p.can_grow = target == HEAP_ALLOC_GROW_VA;
    p.low_end = !p.can_grow || h->low_end_0x94 != 0;
    p.n = add_write_range(out, max, n, p.heap, (uint32_t)sizeof(Heap));
    return p;
}

/* With no fit the growing heap takes a region from the global span. That is declined, as
 * memory_alloc_or_grow_writes declines it for a heap that has a region already; when the
 * span is too short nothing is taken and the allocation is refused. */
static void heap_preview_no_fit(HeapPreview *p)
{
    uint32_t want = GUEST(const Heap, p->heap)->grow_span_0x98;
    const Span8 *span = GUEST(const Span8,
                              context_owner() + (uint32_t)offsetof(ContextStack, span_start));
    if (p->can_grow && want != 0 && want <= span->hi - span->lo)
        p->n = -1;
}

static bool heap_preview_fit(const HeapPreview *p, uint32_t size, uint32_t *bucket,
                             uint32_t *block)
{
    if (!GUEST(const Heap, p->heap)->first_block)
        return false;
    for (uint32_t b = highest_bit(size); b < HEAP_BUCKETS; b++)
        for (uint32_t m = p->bucket_head[b]; m; m = heap_preview_next(p, m))
            if (heap_preview_size(p, m) >= size) {
                *bucket = b;
                *block = m;
                return true;
            }
    return false;
}

static void heap_preview_unlink(HeapPreview *p, uint32_t block, uint32_t bucket)
{
    uint32_t before = 0;
    for (uint32_t m = p->bucket_head[bucket]; m != block; m = heap_preview_next(p, m))
        before = m;
    if (before)
        heap_preview_store(p, before + (uint32_t)offsetof(HeapBlock, next_free),
                           heap_preview_next(p, block));
    else
        p->bucket_head[bucket] = heap_preview_next(p, block);
}

/* Split `block` of `have` bytes for a request of `size`; returns the part handed out. */
static uint32_t heap_preview_split(HeapPreview *p, uint32_t block, uint32_t bucket,
                                   uint32_t have, uint32_t size)
{
    uint32_t rest = have - size - HEAP_BLOCK_USER, rest_bucket = highest_bit(rest);
    uint32_t low_bytes = p->low_end ? size : rest, high_bytes = p->low_end ? rest : size;
    uint32_t high = block + low_bytes + HEAP_BLOCK_USER;
    uint32_t after = high + high_bytes + HEAP_BLOCK_USER;
    uint32_t free_part = p->low_end ? high : block;

    if (p->low_end || rest_bucket != bucket) {
        heap_preview_unlink(p, block, bucket);
        heap_preview_store(p, free_part + (uint32_t)offsetof(HeapBlock, next_free),
                           p->bucket_head[rest_bucket]);
        p->bucket_head[rest_bucket] = free_part;
    }
    heap_preview_store(p, block + (uint32_t)offsetof(HeapBlock, size_flags),
                       low_bytes | (p->low_end ? 0 : HEAP_FREE_BIT));
    heap_preview_store(p, high + (uint32_t)offsetof(HeapBlock, size_flags),
                       high_bytes | (p->low_end ? HEAP_FREE_BIT : 0));
    heap_preview_store(p, high + (uint32_t)offsetof(HeapBlock, heap), p->heap);
    heap_preview_store(p, high + (uint32_t)offsetof(HeapBlock, prev), block);
    if (after < GUEST(const Heap, p->heap)->end)
        heap_preview_store(p, after + (uint32_t)offsetof(HeapBlock, prev), high);
    return p->low_end ? block : high;
}

/* One call of 0x0006B6F0 for `bytes`: the address it will hand out, or 0 when it is
 * refused (or the preview is declined: p->n is -1). */
static uint32_t heap_preview_alloc(HeapPreview *p, uint32_t bytes)
{
    uint32_t size = heap_request_size(bytes, 0x10u), bucket, block, taken;
    if (p->n < 0)
        return 0;
    if (!heap_preview_fit(p, size, &bucket, &block)) {
        heap_preview_no_fit(p);
        return 0;
    }
    uint32_t have = heap_preview_size(p, block);
    if (have - size < HEAP_MIN_SPLIT) {
        heap_preview_unlink(p, block, bucket);
        heap_preview_store(p, block + (uint32_t)offsetof(HeapBlock, size_flags), have);
        taken = block;
    } else {
        taken = heap_preview_split(p, block, bucket, have, size);
    }
    uint32_t start = taken + HEAP_BLOCK_USER, user = (start + 0xFu) & ~0xFu;
    p->n = add_write_range(p->out, p->max, p->n, start, user - start);   /* the filler */
    return p->n < 0 ? 0 : user;
}

/* The same, and the caller fills the block. */
static uint32_t heap_preview_alloc_object(HeapPreview *p, uint32_t bytes)
{
    uint32_t object = heap_preview_alloc(p, bytes);
    if (object)
        p->n = add_write_range(p->out, p->max, p->n, object, bytes);
    return object;
}

/* An allocation that is not the routine's first has no input but the size: the original
 * leaves whatever the previous call did in the register, and the allocation reads none. */
#define NO_PASSING_VALUE 0u

/* Make a vector of seven elements when `pending` equal requests are still on the stack:
 * the original pops the sizes together after the last allocation. */
static void stored_vector_init_pending(StoredVector *v, uint32_t passing,
                                       uint32_t element_bytes, unsigned pending)
{
    const uint32_t bytes = VECTOR_FIRST_CAPACITY * element_bytes;
    const uint32_t sizes[3] = { bytes, bytes, bytes };
    v->count = 0;
    v->capacity = VECTOR_FIRST_CAPACITY;
    v->block = guest_thiscall(HEAP_ALLOC_16_VA, passing, 1 + pending, sizes);
}

/* The two lists of objects in the world (0x00286768) the classes below join, and the
 * routine that adds an object unless it is there already (0x0009E310, containers.c). */
#define WORLD_LIST_ADD_UNIQUE_VA 0x0009E310u
enum { WORLD_LIST_30D8 = 0x30D8, WORLD_LIST_3148 = 0x3148 };

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t first;              /* +0x10  the head node: next, prev, an unused value */
    uint32_t last;               /* +0x14 */
    uint32_t unused_0x18;
    uint32_t count;              /* +0x1C */
    uint8_t  unknown_0x20[0x10];
    uint32_t free_nodes;         /* +0x30 */
    uint32_t live_nodes;         /* +0x34 */
} WorldObjectList;
_Static_assert(offsetof(WorldObjectList, last) == 0x14, "WorldObjectList layout");
_Static_assert(offsetof(WorldObjectList, free_nodes) == 0x30, "WorldObjectList layout");
_Static_assert(sizeof(WorldObjectList) == 0x38, "WorldObjectList size");

static void world_list_join(uint32_t list_offset, uint32_t object)
{
    guest_thiscall(WORLD_LIST_ADD_UNIQUE_VA, world_va() + list_offset, 1, &object);
}

/* The list, the node it takes from its own free nodes and the link of its last node. */
static int world_list_join_writes(GuestRange *out, int max, int n, uint32_t list_offset)
{
    enum { NODE_BYTES = 12, LINK_BYTES = 4 };
    uint32_t list = world_va() + list_offset;
    const WorldObjectList *l = GUEST(const WorldObjectList, list);
    n = add_write_range(out, max, n, list, (uint32_t)sizeof *l);
    if (l->free_nodes)
        n = add_write_range(out, max, n, l->free_nodes, NODE_BYTES);
    if (l->last)
        n = add_write_range(out, max, n, l->last, LINK_BYTES);
    return n;
}

/* 0x000896C0. Construct the object the level's start-up keeps at 0x0025FD00 (vtable
 * 0x0022E94C): two empty dword vectors with room for seven, a -2 between them, and it
 * joins the world's object list at +0x30D8. */
#define VTABLE_22E94C 0x0022E94Cu

typedef struct {
    uint32_t     vtable;         /* +0x00 */
    StoredVector vector_0x04;    /* +0x04 */
    int32_t      field_0x10;     /* +0x10  -2 */
    StoredVector vector_0x14;    /* +0x14 */
} Class22E94C;
_Static_assert(offsetof(Class22E94C, vector_0x14) == 0x14, "Class22E94C layout");
_Static_assert(sizeof(Class22E94C) == 0x20, "Class22E94C size");

static void class_22e94c_init(Class22E94C *o, uint32_t self)
{
    o->vtable = VTABLE_22E94C;
    stored_vector_init_pending(&o->vector_0x04, self, VECTOR_DWORD_BYTES, 0);
    o->field_0x10 = -2;
    stored_vector_init_pending(&o->vector_0x14, NO_PASSING_VALUE, VECTOR_DWORD_BYTES, 1);
    world_list_join(WORLD_LIST_30D8, self);
}

/* thiscall, no arguments; the object is the result; one register saved before the calls */
void memory_glue_class_22e94c_init(void)
{
    uint32_t self = g_ecx, entry = g_esp;
    g_esp = entry - 4u;
    class_22e94c_init(GUEST(Class22E94C, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_class_22e94c_init(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Class22E94C));
    n = world_list_join_writes(out, max, n, WORLD_LIST_30D8);
    HeapPreview p = heap_preview_begin(out, max, n);
    heap_preview_alloc(&p, VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES);
    heap_preview_alloc(&p, VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES);
    return p.n;
}

/* 0x0008DBB0. Construct the object the level's start-up keeps at 0x00265C90 (vtable
 * 0x0022EDDC): three empty dword vectors with room for seven, and it joins both of the
 * world's object lists. */
#define VTABLE_22EDDC 0x0022EDDCu

typedef struct {
    uint32_t     vtable;         /* +0x00 */
    StoredVector vectors[3];     /* +0x04 */
} Class22EDDC;
_Static_assert(offsetof(Class22EDDC, vectors) == 0x04, "Class22EDDC layout");
_Static_assert(sizeof(Class22EDDC) == 0x28, "Class22EDDC size");

static void class_22eddc_init(Class22EDDC *o, uint32_t self)
{
    o->vtable = VTABLE_22EDDC;
    for (unsigned i = 0; i < 3; i++)
        stored_vector_init_pending(&o->vectors[i], i ? NO_PASSING_VALUE : self,
                                   VECTOR_DWORD_BYTES, i);
    world_list_join(WORLD_LIST_30D8, self);
    world_list_join(WORLD_LIST_3148, self);
}

/* thiscall, no arguments; the object is the result; one register saved before the calls */
void memory_glue_class_22eddc_init(void)
{
    uint32_t self = g_ecx, entry = g_esp;
    g_esp = entry - 4u;
    class_22eddc_init(GUEST(Class22EDDC, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_class_22eddc_init(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Class22EDDC));
    n = world_list_join_writes(out, max, n, WORLD_LIST_30D8);
    n = world_list_join_writes(out, max, n, WORLD_LIST_3148);
    HeapPreview p = heap_preview_begin(out, max, n);
    for (unsigned i = 0; i < 3; i++)
        heap_preview_alloc(&p, VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES);
    return p.n;
}

/* 0x00097140. Create the object the level's start-up keeps at 0x00265CB0: a zero and two
 * empty vectors with room for seven 12-byte elements. With no memory for the object the
 * global is set to null. */
#define TRIPLE_VECTOR_PAIR_GLOBAL_VA 0x00265CB0u

typedef struct {
    uint32_t     field_0x00;     /* +0x00  0 */
    StoredVector vectors[2];     /* +0x04 */
} TripleVectorPair;
_Static_assert(offsetof(TripleVectorPair, vectors) == 0x04, "TripleVectorPair layout");
_Static_assert(sizeof(TripleVectorPair) == 0x1C, "TripleVectorPair size");

static void triple_vector_pair_create(uint32_t passing)
{
    const uint32_t bytes = (uint32_t)sizeof(TripleVectorPair);
    uint32_t pair = guest_thiscall(HEAP_ALLOC_16_VA, passing, 1, &bytes);
    if (pair) {
        TripleVectorPair *o = GUEST(TripleVectorPair, pair);
        o->field_0x00 = 0;
        stored_vector_init_pending(&o->vectors[0], NO_PASSING_VALUE, VECTOR_TRIPLE_BYTES, 0);
        stored_vector_init_pending(&o->vectors[1], NO_PASSING_VALUE, VECTOR_TRIPLE_BYTES, 1);
    }
    *GUEST(uint32_t, TRIPLE_VECTOR_PAIR_GLOBAL_VA) = pair;
}

/* no arguments; one register saved before the calls. The result register is left as the
 * last allocation set it, in the original too: the second vector's block, or null. */
void memory_glue_triple_vector_pair_create(void)
{
    uint32_t passing = g_ecx, entry = g_esp;
    g_esp = entry - 4u;
    triple_vector_pair_create(passing);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_triple_vector_pair_create(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, TRIPLE_VECTOR_PAIR_GLOBAL_VA, (uint32_t)sizeof(uint32_t));
    HeapPreview p = heap_preview_begin(out, max, n);
    if (heap_preview_alloc_object(&p, (uint32_t)sizeof(TripleVectorPair)))
        for (unsigned i = 0; i < 2; i++)
            heap_preview_alloc(&p, VECTOR_FIRST_CAPACITY * VECTOR_TRIPLE_BYTES);
    return p.n;
}

/* 0x00097570: take that object down again when the level ends: its two vectors, the object, the global. */
#define TRIPLE_VECTOR_PAIR_DESTROY_VA 0x000971A0u    /* thiscall (): both vectors emptied and freed */

static void triple_vector_pair_release(void)
{
    const uint32_t pair = GUEST_U32(TRIPLE_VECTOR_PAIR_GLOBAL_VA);
    if (pair) {
        guest_thiscall(TRIPLE_VECTOR_PAIR_DESTROY_VA, pair, 0, NULL);
        guest_call(VECTOR_GROW_FREE_VA, 0, 0, 1, &pair);
    }
    GUEST_U32(TRIPLE_VECTOR_PAIR_GLOBAL_VA) = 0;
}

/* no arguments; plain ret; one saved register; its caller reads no result */
void memory_glue_triple_vector_pair_release(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    triple_vector_pair_release();
    g_esp = entry;
    guest_return(0);
}

int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);

/* the global, the object (emptying a vector stores its count and moves nothing), and the three frees */
int memory_writes_triple_vector_pair_release(GuestRange *out, int max)
{
    const uint32_t pair_va = GUEST_U32(TRIPLE_VECTOR_PAIR_GLOBAL_VA);
    int n = add_write_range(out, max, 0, TRIPLE_VECTOR_PAIR_GLOBAL_VA, (uint32_t)sizeof(uint32_t));
    if (!pair_va)
        return n;
    const TripleVectorPair *pair = GUEST(const TripleVectorPair, pair_va);
    const uint32_t blocks[3] = { pair->vectors[1].block, pair->vectors[0].block, pair_va };
    n = add_write_range(out, max, n, pair_va, (uint32_t)sizeof *pair);
    return memory_free_many_writes(out, max, n, blocks, 3);
}

/* 0x000E4770. Set up the global table at 0x0027DEE0 for a level: three new empty dword
 * vectors with room for seven (null where there is no memory for the vector), and before
 * them a zero and a 2. */
#define VECTOR_TABLE_27DEE0_VA 0x0027DEE0u

typedef struct {
    uint32_t field_0x00;         /* +0x00  0 */
    uint32_t field_0x04;         /* +0x04  2 */
    uint32_t vectors[3];         /* +0x08  StoredVector * */
} VectorTable27DEE0;
_Static_assert(offsetof(VectorTable27DEE0, vectors) == 0x08, "VectorTable27DEE0 layout");
_Static_assert(sizeof(VectorTable27DEE0) == 0x14, "VectorTable27DEE0 size");

static void vector_table_init(VectorTable27DEE0 *table, uint32_t passing)
{
    const uint32_t bytes = (uint32_t)sizeof(StoredVector);
    for (unsigned i = 0; i < 3; i++) {
        uint32_t vector = guest_thiscall(HEAP_ALLOC_16_VA, i ? NO_PASSING_VALUE : passing,
                                         1, &bytes);
        if (vector)
            stored_vector_init_pending(GUEST(StoredVector, vector), NO_PASSING_VALUE,
                                       VECTOR_DWORD_BYTES, 0);
        table->vectors[i] = vector;
    }
    table->field_0x00 = 0;
    table->field_0x04 = 2;
}

/* no arguments; two registers saved before the calls. The result register is left as the
 * last allocation set it, in the original too. */
void memory_glue_vector_table_init(void)
{
    uint32_t passing = g_ecx, entry = g_esp;
    g_esp = entry - 8u;
    vector_table_init(GUEST(VectorTable27DEE0, VECTOR_TABLE_27DEE0_VA), passing);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_vector_table_init(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, VECTOR_TABLE_27DEE0_VA,
                            (uint32_t)sizeof(VectorTable27DEE0));
    HeapPreview p = heap_preview_begin(out, max, n);
    for (unsigned i = 0; i < 3; i++)
        if (heap_preview_alloc_object(&p, (uint32_t)sizeof(StoredVector)))
            heap_preview_alloc(&p, VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES);
    return p.n;
}

/* 0x00108F20. Construct an object embedded in larger ones (0x00078AD0, 0x0007F490 and
 * 0x0010AD20 make one): everything it sets is zero but the vector at +0x18, empty with
 * room for four dwords. The 32 bytes at +0x2C are left as they were. */
enum { OBJECT_108F20_CAPACITY = 4 };

typedef struct {
    uint32_t     field_0x00;     /* +0x00 */
    uint8_t      flag_0x04, unknown_0x05[3];
    uint32_t     field_0x08[3];  /* +0x08 */
    uint8_t      flag_0x14, unknown_0x15[3];
    StoredVector vector;         /* +0x18 */
    uint32_t     field_0x24[2];  /* +0x24 */
    uint8_t      unknown_0x2C[0x20];
    uint32_t     field_0x4C[3];  /* +0x4C */
} Object108F20;
_Static_assert(offsetof(Object108F20, vector) == 0x18, "Object108F20 layout");
_Static_assert(offsetof(Object108F20, field_0x4C) == 0x4C, "Object108F20 layout");
_Static_assert(sizeof(Object108F20) == 0x58, "Object108F20 size");

static void object_108f20_init(Object108F20 *o, uint32_t self)
{
    o->field_0x00 = 0;
    o->flag_0x04 = 0;
    memset(o->field_0x08, 0, sizeof o->field_0x08);
    o->flag_0x14 = 0;
    stored_vector_init(&o->vector, self, OBJECT_108F20_CAPACITY, VECTOR_DWORD_BYTES);
    memset(o->field_0x24, 0, sizeof o->field_0x24);
    memset(o->field_0x4C, 0, sizeof o->field_0x4C);
}

/* thiscall, no arguments; the object is the result; two registers saved before the call */
void memory_glue_object_108f20_init(void)
{
    uint32_t self = g_ecx, entry = g_esp;
    g_esp = entry - 8u;
    object_108f20_init(GUEST(Object108F20, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_object_108f20_init(GuestRange *out, int max)
{
    return stored_vector_init_writes(out, max, g_ecx, (uint32_t)sizeof(Object108F20),
                                     OBJECT_108F20_CAPACITY, VECTOR_DWORD_BYTES);
}

/* 0x0001EB70. Construct the base (vtable 0x00227378) of seven classes: the first argument
 * kept at +0x04, an empty vector with room for the second argument's number of 8-byte
 * elements, and four slots, each two zeros and a part that starts at 1 (0x00041730). */
#define VTABLE_227378        0x00227378u
#define SET_FIRST_TO_ONE_VA  0x00041730u
enum { VECTOR_PAIR_BYTES = 8, CLASS_227378_SLOTS = 4 };

typedef struct {
    uint32_t field_0x00;         /* 0 */
    uint32_t field_0x04;         /* 0 */
    uint32_t part;               /* +0x08  1 */
    uint8_t  unknown_0x0C[0x0C];
} Class227378Slot;
_Static_assert(offsetof(Class227378Slot, part) == 0x08, "Class227378Slot layout");
_Static_assert(sizeof(Class227378Slot) == 0x18, "Class227378Slot size");

typedef struct {
    uint32_t        vtable;      /* +0x00 */
    uint32_t        argument;    /* +0x04 */
    uint8_t         flag_0x08, unknown_0x09[3];
    StoredVector    vector;      /* +0x0C */
    Class227378Slot slots[CLASS_227378_SLOTS];   /* +0x18 */
    uint8_t         flag_0x78, unknown_0x79[3];
} Class227378;
_Static_assert(offsetof(Class227378, vector) == 0x0C, "Class227378 layout");
_Static_assert(offsetof(Class227378, slots) == 0x18, "Class227378 layout");
_Static_assert(offsetof(Class227378, flag_0x78) == 0x78, "Class227378 layout");

static void class_227378_init(uint32_t self, uint32_t argument, uint32_t capacity)
{
    Class227378 *o = GUEST(Class227378, self);
    const uint32_t bytes = capacity * VECTOR_PAIR_BYTES;
    o->argument = argument;
    o->vtable = VTABLE_227378;
    o->flag_0x08 = 0;
    stored_vector_init(&o->vector, bytes, capacity, VECTOR_PAIR_BYTES);
    for (uint32_t i = 0; i < CLASS_227378_SLOTS; i++) {
        uint32_t slot = self + (uint32_t)offsetof(Class227378, slots)
                        + i * (uint32_t)sizeof(Class227378Slot);
        o->slots[i].field_0x00 = 0;
        o->slots[i].field_0x04 = 0;
        guest_thiscall(SET_FIRST_TO_ONE_VA, slot + (uint32_t)offsetof(Class227378Slot, part),
                       0, NULL);
    }
    o->flag_0x78 = 0;
}

/* thiscall (kept value, capacity); the object is the result; two registers saved before
 * the calls */
void memory_glue_class_227378_init(void)
{
    uint32_t self = g_ecx, argument = guest_arg(0), capacity = guest_arg(1), entry = g_esp;
    g_esp = entry - 8u;
    class_227378_init(self, argument, capacity);
    g_esp = entry;
    g_eax = self;
    guest_return(8);
}

int memory_writes_class_227378_init(GuestRange *out, int max)
{
    return stored_vector_init_writes(out, max, g_ecx, (uint32_t)sizeof(Class227378),
                                     guest_arg(1), VECTOR_PAIR_BYTES);
}

/* The capacity a grow picks: five times the old one (the magic multiply by
 * 50 then divide by 10, with the lift's rounding for a wrapped product),
 * raised to whatever is needed. */
static uint32_t vector_grown_capacity(uint32_t cap, uint32_t need)
{
    int32_t q = (int32_t)(cap * 50u);
    int64_t wide = (int64_t)q * (int32_t)0x66666667;
    int32_t five = (int32_t)((uint64_t)wide >> 32) >> 2;
    uint32_t grown = (uint32_t)five + ((uint32_t)five >> 31);
    if ((int32_t)grown < (int32_t)need)
        grown = need;
    return grown;
}

/* 0x00097600. Make room for `add` more elements in the dword vector at
 * `vec`: when the capacity already covers count + add the routine writes
 * nothing and hands back the capacity. Otherwise it takes a block of the
 * grown capacity from the aligned allocator, copies the live elements
 * over one by one -- reloading the count and the old block each step, and
 * skipping stores while the destination is null, which is how it survives
 * a failed allocation -- hands the old block to the game's free, and
 * stores the new capacity and block. The result is the free's answer. */
static uint32_t vector_ensure_capacity(uint32_t vec, uint32_t add)
{
    uint32_t count_at = vec;
    uint32_t cap_at = vec + 4u;
    uint32_t data_at = vec + 8u;
    uint32_t count = GUEST_U32(count_at);
    uint32_t cap = GUEST_U32(cap_at);
    uint32_t need = count + add;
    if ((int32_t)cap >= (int32_t)need)
        return cap;
    uint32_t newcap = vector_grown_capacity(cap, need);
    uint32_t old = GUEST_U32(data_at);
    uint32_t blk = guest_call(VECTOR_GROW_ALLOC_VA, need, newcap * 4u, 1,
                              (const uint32_t[]){ newcap * 4u });
    uint32_t i = 0;
    while ((int32_t)GUEST_U32(count_at) > (int32_t)i) {
        uint32_t dst_at = blk + i * 4u;
        if (dst_at != 0u) {
            uint32_t src = GUEST_U32(data_at);
            uint32_t src_at = src + i * 4u;
            *GUEST(volatile uint32_t, dst_at) = GUEST_U32(src_at);
        }
        i++;
    }
    uint32_t res = guest_call(VECTOR_GROW_FREE_VA, blk + i * 4u, 0, 1,
                              &(uint32_t){ old });
    *GUEST(volatile uint32_t, cap_at) = newcap;
    *GUEST(volatile uint32_t, data_at) = blk;
    return res;
}

void memory_glue_vector_ensure_capacity(void)
{
    uint32_t vec = g_ecx, add = guest_arg(0);
    uint32_t entry_esp = g_esp;
    g_esp = entry_esp - 0x20u;
    g_eax = vector_ensure_capacity(vec, add);
    g_esp = entry_esp;
    guest_return(4);
}

/* The write set of the ensure: the free of the old block, the allocation
 * of the new one (first-fit names the block; the fresh-region grow
 * declares the whole region and the copy lands inside it; a merge-grow or
 * a failed take is declined -- the second leaves the copy writing at the
 * bottom of memory), the copied-into span, and the two vector words. */
static int memory_ensure_capacity_writes(GuestRange *out, int max, uint32_t vec,
                                         uint32_t add)
{
    uint32_t count_at = vec;
    uint32_t cap_at = vec + 4u;
    uint32_t data_at = vec + 8u;
    uint32_t count = GUEST_U32(count_at);
    uint32_t cap = GUEST_U32(cap_at);
    uint32_t need = count + add;
    if ((int32_t)cap >= (int32_t)need)
        return 0;                       /* the no-growth path writes nothing */
    if (heap_alloc_target() != HEAP_ALLOC_GROW_VA || heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    uint32_t heap = context_stack()->current;
    if (heap == 0)
        return -1;
    const Heap *h = GUEST(const Heap, heap);
    uint32_t newcap = vector_grown_capacity(cap, need);
    uint32_t old = GUEST_U32(data_at);

    int n = memory_heap_free_writes(out, max, old);
    if (n < 0)
        return -1;
    n = memory_alloc_or_grow_writes(out, max, n, heap, newcap * 4u, 0x10u);
    if (n < 0)
        return -1;

    uint32_t user;
    if (heap_alloc_user_ptr(h, newcap * 4u, 0x10u, &user)) {
        for (uint32_t va = user; va < user + count * 4u; ) {
            uint32_t len = user + count * 4u - va < 512u ? user + count * 4u - va : 512u;
            n = add_write_range(out, max, n, va, len);
            if (n < 0)
                return -1;
            va += len;
        }
    } else if (!h->first_block) {
        /* the grow path: the taken region is declared and covers the copy,
         * but a failed take leaves the copy writing at the bottom of
         * memory, which no entry-state span names */
        uint32_t span = h->grow_span_0x98;
        const Span8 *sp = GUEST(const Span8,
                                context_owner() + (uint32_t)offsetof(ContextStack, span_start));
        if (span == 0 || span > sp->hi - sp->lo)
            return -1;
    } else {
        return -1;                      /* merge-grow: block unnamed */
    }

    n = add_write_range(out, max, n, cap_at, 4u);
    if (n < 0)
        return -1;
    return add_write_range(out, max, n, data_at, 4u);
}

int memory_writes_vector_ensure_capacity(GuestRange *out, int max)
{
    return memory_ensure_capacity_writes(out, max, g_ecx, guest_arg(0));
}

/* 0x000E46F0: the same routine again, for the vectors of owned objects (0x000E47D0 erases from
 * them): room for `add` more. */
static uint32_t owned_vector_ensure_capacity(uint32_t vec, uint32_t add) { return vector_ensure_capacity(vec, add); }

void memory_glue_owned_vector_ensure_capacity(void)
{
    const uint32_t vec = g_ecx, add = guest_arg(0), entry = g_esp;
    g_esp = entry - 0x20u;
    g_eax = owned_vector_ensure_capacity(vec, add);
    g_esp = entry;
    guest_return(4);
}

int memory_writes_owned_vector_ensure_capacity(GuestRange *out, int max)
{
    return memory_ensure_capacity_writes(out, max, g_ecx, guest_arg(0));
}

/* 0x0005C370. Make room inside the dword vector at `vec` for the n elements
 * between `src_begin` and `src_end` (n = their byte distance over four,
 * the shift distance too): ask the ensure step for capacity for n, then
 * slide the elements at and above the insertion point up by n -- the top n
 * of them in one loop with a null-destination guard, the rest in a second
 * loop without one -- and count the new elements in. The value left in the
 * caller's first argument slot is how many elements the second loop moves
 * (the tail past the first n, or zero when the insertion point is not
 * inside the block). The result is the new count. */
static uint32_t vector_shift_insert(uint32_t vec, uint32_t src_begin,
                                    uint32_t src_end, uint32_t slot_at)
{
    uint32_t count_at = vec;
    uint32_t data_at = vec + 8u;
    uint32_t count = GUEST_U32(count_at);
    uint32_t data = GUEST_U32(data_at);
    int32_t tail = (int32_t)(data + count * 4u - src_begin) >> 2;
    uint32_t n = (uint32_t)((int32_t)(src_end - src_begin) >> 2);
    uint32_t slot;
    uint32_t move_top;

    if (tail > 0) {
        slot = (uint32_t)(tail - (int32_t)n);
        move_top = n;
    } else {
        slot = 0;
        move_top = 0;
    }
    *GUEST(volatile uint32_t, slot_at) = slot;

    guest_call(VECTOR_ENSURE_VA, vec, n, 1, (const uint32_t[]){ n });

    uint32_t i = GUEST_U32(count_at) - 1u;
    if ((int32_t)move_top > 0) {
        uint32_t off = (i + n) * 4u;
        uint32_t cnt = move_top;
        while (cnt != 0) {
            uint32_t d = GUEST_U32(data_at);
            uint32_t dst_at = d + off;
            uint32_t src_at = d + i * 4u;
            if (dst_at != 0u)
                *GUEST(volatile uint32_t, dst_at) = GUEST_U32(src_at);
            i--;
            off -= 4u;
            cnt--;
        }
        slot = GUEST_U32(slot_at);
    }
    if ((int32_t)slot > 0) {
        uint32_t src = i * 4u;
        uint32_t dst = (i + n) * 4u;
        uint32_t cnt = slot;
        while (cnt != 0) {
            uint32_t d = GUEST_U32(data_at);
            *GUEST(volatile uint32_t, d + dst) = GUEST_U32(d + src);
            src -= 4u;
            dst -= 4u;
            cnt--;
        }
    }

    uint32_t newcount = GUEST_U32(count_at) + n;
    *GUEST(volatile uint32_t, count_at) = newcount;
    return newcount;
}

void memory_glue_vector_shift_insert(void)
{
    uint32_t entry_esp = g_esp;
    uint32_t vec = g_ecx, src_end = guest_arg(0), src_begin = guest_arg(1);
    uint32_t slot_at = entry_esp + 4u;
    g_esp = entry_esp - 0x40u;
    g_eax = vector_shift_insert(vec, src_begin, src_end, slot_at);
    g_esp = entry_esp;
    guest_return(8);
}

int memory_writes_vector_shift_insert(GuestRange *out, int max)
{
    uint32_t vec = g_ecx;
    uint32_t src_end = guest_arg(0), src_begin = guest_arg(1);
    uint32_t count = GUEST_U32(vec);
    uint32_t cap = GUEST_U32(vec + 4u);
    uint32_t data = GUEST_U32(vec + 8u);
    int32_t tail = (int32_t)(data + count * 4u - src_begin) >> 2;
    uint32_t n = (uint32_t)((int32_t)(src_end - src_begin) >> 2);
    uint32_t need = count + n;

    /* the second loop walks down from the top of the old block by `slot`
     * steps; more steps than there are elements would write below it */
    if (tail > (int32_t)n && tail - (int32_t)n > (int32_t)count)
        return -1;

    int n0 = memory_ensure_capacity_writes(out, max, vec, n);
    if (n0 < 0)
        return -1;
    int k = n0;
    k = add_write_range(out, max, k, g_esp + 4u, 4u);   /* the scratch slot */
    if (k < 0)
        return -1;
    k = add_write_range(out, max, k, vec, 4u);          /* the count */
    if (k < 0)
        return -1;

    /* the span the two shift loops can touch, in whichever block the data
     * ends up in */
    uint32_t lo = data;
    if ((int32_t)cap < (int32_t)need) {
        const Heap *h = GUEST(const Heap, context_stack()->current);
        uint32_t newcap = vector_grown_capacity(cap, need);
        uint32_t user;
        if (heap_alloc_user_ptr(h, newcap * 4u, 0x10u, &user))
            lo = user;
        else
            return k;                   /* the grow region already covers it */
    }
    uint32_t hi = lo + (count + n) * 4u;
    for (uint32_t va = lo; va < hi; ) {
        uint32_t len = hi - va < 512u ? hi - va : 512u;
        k = add_write_range(out, max, k, va, len);
        if (k < 0)
            return -1;
        va += len;
    }
    return k;
}

/* ------------------------------------------ one value into a dword vector
 *
 * The compiler's push_back and insert, one copy per use: make room for one element with
 * the shift step (0x0005C370), then store the value in the opened place, found again from
 * the vector's block because the step may have moved it. */
static uint32_t vector_element(uint32_t vec, int32_t index)
{
    return GUEST(const StoredVector, vec)->block + (uint32_t)index * VECTOR_DWORD_BYTES;
}

/* Open a place past the last element; returns its address. */
static uint32_t vector_open_end(uint32_t vec)
{
    const int32_t index = (int32_t)GUEST(const StoredVector, vec)->count;
    const uint32_t end = vector_element(vec, index);
    const uint32_t args[2] = { end + VECTOR_DWORD_BYTES, end };
    guest_thiscall(VECTOR_SHIFT_INSERT_VA, vec, 2, args);
    return vector_element(vec, index);
}

/* A null place (a vector with no block) is passed over. */
static uint32_t vector_place_value(uint32_t place, uint32_t value)
{
    if (place)
        *GUEST(uint32_t, place) = value;
    return place;
}

/* What opening one place at `pos` and filling it writes: the ensure step (its free of the
 * old block and its allocation are one pair the ensure's own write set covers), the count,
 * and the elements up to the new end in whichever block they are in afterwards. A
 * position outside the elements would shift words that are not the vector's: declined. */
static int vector_place_writes(GuestRange *out, int max, uint32_t vec, uint32_t pos)
{
    const StoredVector *v = GUEST(const StoredVector, vec);
    uint32_t need = v->count + 1u, block = v->block;
    if (pos - v->block > v->count * VECTOR_DWORD_BYTES)
        return -1;
    int n = memory_ensure_capacity_writes(out, max, vec, 1u);
    n = add_write_range(out, max, n, vec, (uint32_t)sizeof *v);
    if ((int32_t)v->capacity < (int32_t)need) {
        const Heap *h = GUEST(const Heap, context_stack()->current);
        uint32_t bytes = vector_grown_capacity(v->capacity, need) * VECTOR_DWORD_BYTES;
        if (n < 0 || !heap_alloc_user_ptr(h, bytes, 0x10u, &block))
            return n;            /* the heap's first region, declared whole, holds them */
    }
    return add_write_range(out, max, n, block, need * VECTOR_DWORD_BYTES);
}

/* 0x00049F60. Append a value to the dword vector an object has at +0x9C. Returns the
 * address of the new element. */
enum { APPEND_VECTOR_9C = 0x9C, APPEND_VECTOR_04 = 0x04 };

static uint32_t vector_append(uint32_t vec, uint32_t value)
{
    return vector_place_value(vector_open_end(vec), value);
}

/* thiscall (value); the element's address is the result; two registers saved before the
 * call */
void memory_glue_vector_9c_append(void)
{
    uint32_t vec = g_ecx + APPEND_VECTOR_9C, value = guest_arg(0), entry = g_esp;
    g_esp = entry - 8u;
    g_eax = vector_append(vec, value);
    g_esp = entry;
    guest_return(4);
}

int memory_writes_vector_9c_append(GuestRange *out, int max)
{
    uint32_t vec = g_ecx + APPEND_VECTOR_9C;
    return vector_place_writes(out, max, vec, vector_element(vec, (int32_t)GUEST_U32(vec)));
}

/* 0x00089640. The same for the vector at +0x04. */
/* thiscall (value); as above */
void memory_glue_vector_04_append(void)
{
    uint32_t vec = g_ecx + APPEND_VECTOR_04, value = guest_arg(0), entry = g_esp;
    g_esp = entry - 8u;
    g_eax = vector_append(vec, value);
    g_esp = entry;
    guest_return(4);
}

int memory_writes_vector_04_append(GuestRange *out, int max)
{
    uint32_t vec = g_ecx + APPEND_VECTOR_04;
    return vector_place_writes(out, max, vec, vector_element(vec, (int32_t)GUEST_U32(vec)));
}

/* 0x00095DC0. Append a value to the dword vector and store where it went in *place_out.
 * Returns place_out. */
static uint32_t vector_append_at(uint32_t vec, uint32_t place_out, uint32_t value)
{
    *GUEST(uint32_t, place_out) = vector_append(vec, value);
    return place_out;
}

/* thiscall (place_out, value); place_out is the result; two registers saved before the
 * call */
void memory_glue_vector_append_at(void)
{
    uint32_t vec = g_ecx, place_out = guest_arg(0), value = guest_arg(1), entry = g_esp;
    g_esp = entry - 8u;
    g_eax = vector_append_at(vec, place_out, value);
    g_esp = entry;
    guest_return(8);
}

/* what appending one word to the vector writes, but for the place reported */
int memory_vector_append_writes(GuestRange *out, int max, uint32_t vec)
{
    return vector_place_writes(out, max, vec, vector_element(vec, (int32_t)GUEST_U32(vec)));
}

/* shared by the two appends that report the place */
int memory_writes_vector_append_at(GuestRange *out, int max)
{
    uint32_t end = vector_element(g_ecx, (int32_t)GUEST_U32(g_ecx));
    int n = vector_place_writes(out, max, g_ecx, end);
    return add_write_range(out, max, n, guest_arg(0), (uint32_t)sizeof(uint32_t));
}

/* 0x0008DB30. Add a character to the characters' group (objects.c, 0x0008D780): to its list
 * at +0x04 always, and before that to the one at +0x10 when 0x00107D10 says so of his
 * instance, or else to the one at +0x1C when his class has bit 0 set. */
#define VECTOR_APPEND_AT_VA   0x00095DC0u   /* thiscall (place_out, value) */
#define INSTANCE_ASK_107D10_VA 0x00107D10u  /* thiscall () -> bool */
enum { GROUP_LIST_ALL = 0x04, GROUP_LIST_ASKED = 0x10, GROUP_LIST_FLAGGED = 0x1C, CLASS_IS_FLAGGED = 1 };
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t type;               /* +0x1C  GroupMemberType * */
    uint8_t  unknown_0x20[8];
    uint32_t instance;           /* +0x28 */
} GroupMember;
_Static_assert(offsetof(GroupMember, instance) == 0x28, "GroupMember layout");
typedef struct { uint8_t unknown_0x000[0x198]; uint8_t flags; } GroupMemberType;
_Static_assert(offsetof(GroupMemberType, flags) == 0x198, "GroupMemberType layout");

static void group_member_add(uint32_t group, uint32_t member_va, uint32_t place_out)
{
    const GroupMember *member = GUEST(const GroupMember, member_va);
    const uint32_t append[2] = { place_out, member_va };
    if ((uint8_t)guest_thiscall(INSTANCE_ASK_107D10_VA, member->instance, 0, NULL))
        guest_thiscall(VECTOR_APPEND_AT_VA, group + GROUP_LIST_ASKED, 2, append);
    else if (GUEST(const GroupMemberType, member->type)->flags & CLASS_IS_FLAGGED)
        guest_thiscall(VECTOR_APPEND_AT_VA, group + GROUP_LIST_FLAGGED, 2, append);
    vector_append(group + GROUP_LIST_ALL, member_va);
}

/* thiscall (character), ret 4; the place of the first append goes into the argument's own
 * slot; three registers saved; no result. Two vectors may grow, and the second allocation's
 * place depends on the first's: checked by its calls (objects_writes_decline). */
void memory_glue_group_member_add(void)
{
    const uint32_t entry = g_esp, member = guest_arg(0);
    g_esp = entry - 12u;
    group_member_add(g_ecx, member, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0002FDD0. The same with the value passed by address, and read only after the vector
 * has made room (kept: it may be an element of the block just freed). */
static uint32_t vector_append_from(uint32_t vec, uint32_t place_out, uint32_t value_va)
{
    uint32_t place = vector_open_end(vec);
    if (place)
        vector_place_value(place, *GUEST(const uint32_t, value_va));
    *GUEST(uint32_t, place_out) = place;
    return place_out;
}

/* thiscall (place_out, value address); as above */
void memory_glue_vector_append_from(void)
{
    uint32_t vec = g_ecx, place_out = guest_arg(0), value_va = guest_arg(1), entry = g_esp;
    g_esp = entry - 8u;
    g_eax = vector_append_from(vec, place_out, value_va);
    g_esp = entry;
    guest_return(8);
}

/* 0x00038A20. Insert a value before the element at address `pos` of the dword vector and
 * store where it went in *place_out. Returns place_out. */
static uint32_t vector_insert_at(uint32_t vec, uint32_t place_out, uint32_t pos, uint32_t value)
{
    const uint32_t block = GUEST(const StoredVector, vec)->block;
    const int32_t index = (int32_t)(pos - block) >> 2;       /* dwords, rounded down */
    const uint32_t args[2] = { pos + VECTOR_DWORD_BYTES, pos };
    guest_call(VECTOR_SHIFT_INSERT_VA, vec, block, 2, args);
    *GUEST(uint32_t, place_out) = vector_place_value(vector_element(vec, index), value);
    return place_out;
}

/* thiscall (place_out, pos, value); place_out is the result; two registers saved before
 * the call */
void memory_glue_vector_insert_at(void)
{
    uint32_t vec = g_ecx, place_out = guest_arg(0), pos = guest_arg(1), value = guest_arg(2);
    uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = vector_insert_at(vec, place_out, pos, value);
    g_esp = entry;
    guest_return(12);
}

int memory_writes_vector_insert_at(GuestRange *out, int max)
{
    int n = vector_place_writes(out, max, g_ecx, guest_arg(1));
    return add_write_range(out, max, n, guest_arg(0), (uint32_t)sizeof(uint32_t));
}

/* 0x0006EA40. Insert the source range [src, src_end) as a block of elements
 * at `ins` inside the dword vector at `vec`: one element at a time, each
 * step asking the shift step to make a slot at the current position, then
 * writing the source element into the slot the vector now has there --
 * recomputed from the vector's own block each step, so a grow mid-loop
 * carries the insertion point to the new block. The position just past
 * the last inserted element goes to `*out_pp`; the result is `out_pp`. */
static uint32_t vector_insert_range(uint32_t vec, uint32_t out_pp, uint32_t ins,
                                    uint32_t src, uint32_t src_end)
{
    uint32_t data_at = vec + 8u;
    uint32_t s = src;
    if (src != src_end) {
        for (;;) {
            uint32_t d = GUEST_U32(data_at);
            uint32_t off = (uint32_t)((int32_t)(ins - d) >> 2) * 4u;
            uint32_t nxt = ins + 4u;
            guest_call(VECTOR_SHIFT_INSERT_VA, vec, d, 2,
                       (const uint32_t[]){ nxt, ins });
            uint32_t d2 = GUEST_U32(data_at);
            uint32_t tgt = d2 + off;
            if (tgt != 0u) {
                uint32_t v = GUEST_U32(s);
                *GUEST(volatile uint32_t, tgt) = v;
            }
            uint32_t tgt2 = GUEST_U32(data_at) + off;
            s += 4u;
            ins = tgt2 + 4u;
            if (s == src_end)
                break;
        }
    }
    *GUEST(volatile uint32_t, out_pp) = ins;
    return out_pp;
}

void memory_glue_vector_insert_range(void)
{
    uint32_t entry_esp = g_esp;
    uint32_t vec = g_ecx;
    uint32_t out_pp = guest_arg(0), ins = guest_arg(1);
    uint32_t src = guest_arg(2), src_end = guest_arg(3);
    g_esp = entry_esp - 0x40u;
    g_eax = vector_insert_range(vec, out_pp, ins, src, src_end);
    g_esp = entry_esp;
    guest_return(16);
}

int memory_writes_vector_insert_range(GuestRange *out, int max)
{
    uint32_t vec = g_ecx;
    uint32_t out_pp = guest_arg(0), ins = guest_arg(1);
    uint32_t src = guest_arg(2), src_end = guest_arg(3);
    int k = 0;
    if ((int32_t)(src_end - src) < 0 || ((src_end - src) & 3u) != 0)
        return -1;                      /* the loop would never stop */
    k = add_write_range(out, max, k, out_pp, 4u);
    if (k < 0)
        return -1;
    if (src_end == src)
        return k;                       /* empty range: only the store */
    uint32_t n = (src_end - src) >> 2;
    uint32_t count = GUEST_U32(vec);
    uint32_t cap = GUEST_U32(vec + 4u);
    uint32_t data = GUEST_U32(vec + 8u);
    /* the insertion point must sit inside the block, and the whole run of
     * shifts must fit without the ensure step ever growing: a growth
     * mid-loop moves every later write to a block the entry state cannot
     * name, so it is declined rather than guessed at */
    if (ins < data || ins > data + count * 4u)
        return -1;
    if ((int32_t)cap < (int32_t)(count + n))
        return -1;
    k = add_write_range(out, max, k, vec, 4u);
    if (k < 0)
        return -1;
    uint32_t hi = data + (count + n) * 4u;
    for (uint32_t va = data; va < hi; ) {
        uint32_t len = hi - va < 512u ? hi - va : 512u;
        k = add_write_range(out, max, k, va, len);
        if (k < 0)
            return -1;
        va += len;
    }
    return k;
}

/* 0x000F8B50. Release a run of linked nodes: starting at `cursor`, walk the
 * prev-links until `stop`, and for each node unlink it from the circular
 * pair-links (both neighbour slots it touches), zero its own two links,
 * and hand it to the game's free. Each node freed steps the counter at
 * `cnt_at` down by one. The last node reached -- `stop`, or `cursor` when
 * the run is empty -- goes to `*out_pp`; the result is `out_pp`. */
static uint32_t node_run_release_at(uint32_t cnt_at, uint32_t out_pp,
                                    uint32_t cursor, uint32_t stop)
{
    uint32_t node = cursor;
    if (node != stop) {
        for (;;) {
            uint32_t prev_at = node;
            uint32_t next_at = node + 4u;
            uint32_t prev = GUEST_U32(prev_at);
            uint32_t next = GUEST_U32(next_at);
            uint32_t w_next = next;          /* the unlink writes *here* */
            uint32_t w_prev = prev + 4u;
            *GUEST(volatile uint32_t, w_next) = prev;
            *GUEST(volatile uint32_t, w_prev) = next;
            *GUEST(volatile uint32_t, prev_at) = 0u;
            *GUEST(volatile uint32_t, next_at) = 0u;
            guest_call(VECTOR_GROW_FREE_VA, node, next, 1, (const uint32_t[]){ node });
            uint32_t c = GUEST_U32(cnt_at) - 1u;
            *GUEST(volatile uint32_t, cnt_at) = c;
            node = prev;
            if (node == stop)
                break;
        }
    }
    *GUEST(volatile uint32_t, out_pp) = node;
    return out_pp;
}

void memory_glue_node_run_release(void)
{
    uint32_t entry_esp = g_esp;
    uint32_t self = g_ecx;
    uint32_t out_pp = guest_arg(0), cursor = guest_arg(1), stop = guest_arg(2);
    uint32_t cnt_at = self + 8u;
    g_esp = entry_esp - 0x20u;
    g_eax = node_run_release_at(cnt_at, out_pp, cursor, stop);
    g_esp = entry_esp;
    guest_return(12);
}

int memory_writes_node_run_release(GuestRange *out, int max)
{
    uint32_t self = g_ecx;
    uint32_t cnt_at = self + 8u;
    uint32_t out_pp = guest_arg(0), cursor = guest_arg(1), stop = guest_arg(2);
    int k = add_write_range(out, max, 0, cnt_at, 4u);
    if (k < 0)
        return -1;
    k = add_write_range(out, max, k, out_pp, 4u);
    if (k < 0)
        return -1;
    uint32_t node = cursor;
    int steps = 0;
    while (node != stop) {
        if (++steps > 64)
            return -1;                  /* a corrupt link would never stop */
        uint32_t prev = GUEST_U32(node);
        uint32_t next = GUEST_U32(node + 4u);
        k = add_write_range(out, max, k, node, 8u);       /* the zeroing */
        if (k < 0)
            return -1;
        k = add_write_range(out, max, k, next, 4u);       /* unlink: prev into next's slot */
        if (k < 0)
            return -1;
        uint32_t w_prev = prev + 4u;
        k = add_write_range(out, max, k, w_prev, 4u);     /* unlink: next into prev's slot */
        if (k < 0)
            return -1;
        k = memory_heap_free_writes_at(out, max, k, node);
        if (k < 0)
            return -1;
        node = prev;
    }
    return k;
}

/* 0x0002EB60. The same node-run release with the counter at self + 0xC. */
void memory_glue_node_run_release_c(void)
{
    uint32_t entry_esp = g_esp;
    uint32_t self = g_ecx;
    uint32_t out_pp = guest_arg(0), cursor = guest_arg(1), stop = guest_arg(2);
    uint32_t cnt_at = self + 0xCu;
    g_esp = entry_esp - 0x20u;
    g_eax = node_run_release_at(cnt_at, out_pp, cursor, stop);
    g_esp = entry_esp;
    guest_return(12);
}

int memory_writes_node_run_release_c(GuestRange *out, int max)
{
    uint32_t self = g_ecx;
    uint32_t cnt_at = self + 0xCu;
    uint32_t out_pp = guest_arg(0), cursor = guest_arg(1), stop = guest_arg(2);
    int k = add_write_range(out, max, 0, cnt_at, 4u);
    if (k < 0)
        return -1;
    k = add_write_range(out, max, k, out_pp, 4u);
    if (k < 0)
        return -1;
    uint32_t node = cursor;
    int steps = 0;
    while (node != stop) {
        if (++steps > 64)
            return -1;
        uint32_t prev = GUEST_U32(node);
        uint32_t next = GUEST_U32(node + 4u);
        k = add_write_range(out, max, k, node, 8u);
        if (k < 0)
            return -1;
        k = add_write_range(out, max, k, next, 4u);
        if (k < 0)
            return -1;
        uint32_t w_prev = prev + 4u;
        k = add_write_range(out, max, k, w_prev, 4u);
        if (k < 0)
            return -1;
        k = memory_heap_free_writes_at(out, max, k, node);
        if (k < 0)
            return -1;
        node = prev;
    }
    return k;
}

/* 0x000FC870 was attempted and reverted: its late-game teardowns free
 * mid-block and double pointers, and the allocator then folds through
 * them in configurations (cascade merges, double releases) that the
 * entry state cannot name. The dense-capture cases 17-30 of the farm
 * route document the shapes. */

/* 0x000E35F0 was attempted and reverted: every release the farm route makes
 * drops the last reference, so the polymorphic finalizer icall through the
 * object's class pointer is on the hot path, and its callee writes are not
 * nameable from the entry state. The refcount-hold path is modelled in the
 * history but never fires on a captured route. */

/* ------------------------------------------------- frees through a vtable */

/* 0x000B9CB0. Release a shared string's block: hand its header, the size it was
 * allocated with (header + capacity + the terminating zero, as 0x000B9CD0 asked
 * for) and the string tag to the memory manager's free slot. The callers do this
 * when the last reference goes. Returns what the manager's free leaves. */
#define SHARED_STRING_TAG 0x11u

typedef struct {
    uint32_t unknown_0x00[5];
    uint32_t release;            /* +0x14  (block, size, tag) */
} MemoryManagerVtable;
_Static_assert(offsetof(MemoryManagerVtable, release) == 0x14, "MemoryManagerVtable layout");

static uint32_t shared_string_free(uint32_t header_va)
{
    const SharedStringHeader *header = GUEST(const SharedStringHeader, header_va);
    uint32_t manager = GUEST_U32(VECTOR_MGR_VA);
    uint32_t vtable = GUEST_U32(manager);
    uint32_t args[3] = { header_va, header->capacity + (uint32_t)sizeof *header + 1u, SHARED_STRING_TAG };
    return guest_call(GUEST(const MemoryManagerVtable, vtable)->release, manager, vtable, 3, args);
}

/* thiscall (the header, not the text pointer); one saved register; plain ret */
void memory_glue_shared_string_free(void)
{
    uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = shared_string_free(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The only manager class (vtable 0x0023D7B8, installed by 0x001827A0) frees with
 * 0x00181540, which is the game's free() of the block and nothing else; the size
 * and the tag are ignored. Every allocator class has heap_free in its slot. The
 * two tests state those facts; neither is expected to fail. */
int memory_writes_shared_string_free(GuestRange *out, int max)
{
    uint32_t vtable = GUEST_U32(GUEST_U32(VECTOR_MGR_VA));
    if (GUEST(const MemoryManagerVtable, vtable)->release != VECTOR_FREE_VA
        || heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    return memory_heap_free_writes(out, max, g_ecx);
}

/* 0x0010D950. Drop a vertex record's data: when the record owns it (the format
 * word's top bit, set by the allocating routine 0x0010D980) and has any, free it
 * through the current allocator and forget the pointer. The format word stays.
 * Returns whether something was freed, with what the free left in *result_out. */
typedef struct {
    int32_t  format;             /* +0x00  vertex format bits; negative: owns the data */
    uint32_t data;               /* +0x04 */
} OwnedVertexData;
_Static_assert(offsetof(OwnedVertexData, data) == 0x04, "OwnedVertexData layout");

static bool vertex_data_release(OwnedVertexData *v, uint32_t *result_out)
{
    if (v->format >= 0 || v->data == 0)
        return false;
    uint32_t allocator = context_stack()->current;
    *result_out = guest_call(heap_dealloc_target(), allocator, GUEST_U32(allocator), 1, &v->data);
    v->data = 0;
    return true;
}

/* thiscall; two saved registers; plain ret. When nothing is freed the result
 * register keeps the caller's value. */
void memory_glue_vertex_data_release(void)
{
    uint32_t entry = g_esp, result;
    g_esp = entry - 8u;
    if (vertex_data_release(GUEST(OwnedVertexData, g_ecx), &result))
        g_eax = result;
    g_esp = entry;
    guest_return(0);
}

/* The record, and what heap_free writes: the vtables of both allocator classes
 * (0x002338D8, 0x002339C0) hold heap_free at +8, which the test restates. */
int memory_writes_vertex_data_release(GuestRange *out, int max)
{
    const OwnedVertexData *v = GUEST(const OwnedVertexData, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof *v);
    if (v->format >= 0 || v->data == 0)
        return n;
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    return memory_heap_free_writes_at(out, max, n, v->data);
}

/* ---------------------------------------------- frees that end a destructor */

/* The tail of a deleting destructor (types/heap.h). */
uint32_t memory_finish_delete(uint32_t self, uint32_t flags)
{
    if (flags & DELETE_FREES_OBJECT)
        game_free(self);
    return self;
}

/* What one free of `block` writes, appended at out[n]. Both allocator classes
 * (0x002338D8, 0x002339C0) free with heap_free, which the test restates. */
int memory_free_writes(GuestRange *out, int max, int n, uint32_t block)
{
    if (n < 0 || heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    return memory_heap_free_writes_at(out, max, n, block);
}

int memory_finish_delete_writes(GuestRange *out, int max, int n, uint32_t self, uint32_t flags)
{
    return flags & DELETE_FREES_OBJECT ? memory_free_writes(out, max, n, self) : n;
}

/* Two frees in a row. The second meets the lists and headers as the first left them, so
 * its writes are found by working both out on a sketch: the few heap words the frees
 * change, held on the host over guest memory that is only read. The steps are those of
 * heap_free, heap_merge and bucket_unlink; every word they store is declared. */
#define HEAP_SKETCH_WORDS 1024   /* one free stores at most 10 different words */

typedef struct { uint32_t va, value; } SketchWord;
typedef struct {
    SketchWord word[HEAP_SKETCH_WORDS];
    int count;                   /* past HEAP_SKETCH_WORDS: did not fit */
} HeapSketch;

static uint32_t sketch_read(const HeapSketch *s, uint32_t va)
{
    for (int i = 0; i < s->count && i < HEAP_SKETCH_WORDS; i++)
        if (s->word[i].va == va)
            return s->word[i].value;
    return GUEST_U32(va);
}

static void sketch_write(HeapSketch *s, uint32_t va, uint32_t value)
{
    int i = 0;
    while (i < s->count && i < HEAP_SKETCH_WORDS && s->word[i].va != va)
        i++;
    if (i < HEAP_SKETCH_WORDS)
        s->word[i] = (SketchWord){ va, value };
    if (i >= s->count)
        s->count = i + 1;
}

#define BLOCK_WORD(block, field) ((block) + (uint32_t)offsetof(HeapBlock, field))
#define HEAP_WORD(heap, field)   ((heap) + (uint32_t)offsetof(Heap, field))

static uint32_t bucket_word(uint32_t heap, uint32_t size)
{
    return HEAP_WORD(heap, bucket_head) + highest_bit(size) * (uint32_t)sizeof(uint32_t);
}

static void sketch_count_free(HeapSketch *s, uint32_t heap, uint32_t change)
{
    uint32_t at = HEAP_WORD(heap, free_bytes);
    sketch_write(s, at, sketch_read(s, at) + change);
}

static void sketch_list(HeapSketch *s, uint32_t heap, uint32_t block, uint32_t size)
{
    uint32_t head = bucket_word(heap, size);
    sketch_write(s, BLOCK_WORD(block, next_free), sketch_read(s, head));
    sketch_write(s, head, block);
    sketch_count_free(s, heap, size);
}

static void sketch_unlink(HeapSketch *s, uint32_t heap, uint32_t block, uint32_t size)
{
    uint32_t link = bucket_word(heap, size);
    uint32_t node = sketch_read(s, link);
    while (node && node != block) {
        link = BLOCK_WORD(node, next_free);
        node = sketch_read(s, link);
    }
    if (node) {
        sketch_write(s, link, sketch_read(s, BLOCK_WORD(node, next_free)));
        sketch_count_free(s, heap, 0u - size);
    }
}

/* heap_merge (0x000DA220) */
static void sketch_merge(HeapSketch *s, uint32_t heap, uint32_t lower, uint32_t upper, bool refile)
{
    uint32_t upper_size = sketch_read(s, BLOCK_WORD(upper, size_flags)) & ~HEAP_FREE_BIT;
    uint32_t lower_size = sketch_read(s, BLOCK_WORD(lower, size_flags)) & ~HEAP_FREE_BIT;
    uint32_t merged = upper_size + lower_size + HEAP_BLOCK_USER;
    uint32_t after = upper + upper_size + HEAP_BLOCK_USER;

    sketch_write(s, BLOCK_WORD(lower, size_flags), merged | HEAP_FREE_BIT);
    if (sketch_read(s, HEAP_WORD(heap, last_block)) == upper)
        sketch_write(s, HEAP_WORD(heap, last_block), lower);
    if (after < sketch_read(s, HEAP_WORD(heap, end)))
        sketch_write(s, BLOCK_WORD(after, prev), lower);

    if (!refile) {
        sketch_unlink(s, heap, upper, upper_size);
    } else if (highest_bit(lower_size) == highest_bit(merged)) {
        sketch_count_free(s, heap, merged - lower_size);
    } else {
        sketch_unlink(s, heap, lower, lower_size);
        sketch_list(s, heap, lower, merged);
    }
}

static bool sketch_is_free(const HeapSketch *s, uint32_t block)
{
    return (sketch_read(s, BLOCK_WORD(block, size_flags)) & HEAP_FREE_BIT) != 0;
}

/* heap_free (0x000DA760) */
static void sketch_free(HeapSketch *s, uint32_t p)
{
    if (p == 0)
        return;
    uint32_t block = p - HEAP_BLOCK_USER;
    while (sketch_read(s, BLOCK_WORD(block, heap)) == (uint32_t)-1)
        block -= (uint32_t)sizeof(uint32_t);
    uint32_t heap = sketch_read(s, BLOCK_WORD(block, heap));
    uint32_t size = sketch_read(s, BLOCK_WORD(block, size_flags));
    uint32_t next = block + size + HEAP_BLOCK_USER;

    sketch_write(s, BLOCK_WORD(block, size_flags), size | HEAP_FREE_BIT);
    if (next < sketch_read(s, HEAP_WORD(heap, end)) && sketch_is_free(s, next)) {
        sketch_merge(s, heap, block, next, false);
        size = sketch_read(s, BLOCK_WORD(block, size_flags)) & ~HEAP_FREE_BIT;
    }
    uint32_t prev = sketch_read(s, BLOCK_WORD(block, prev));
    if (prev && sketch_is_free(s, prev))
        sketch_merge(s, heap, prev, block, true);
    else
        sketch_list(s, heap, block, size);
}

int memory_free_two_writes(GuestRange *out, int max, int n, uint32_t first, uint32_t second)
{
    HeapSketch s = { .count = 0 };
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    sketch_free(&s, first);
    sketch_free(&s, second);
    if (s.count > HEAP_SKETCH_WORDS)
        return -1;
    for (int i = 0; i < s.count; i++)
        n = add_write_range(out, max, n, s.word[i].va, (uint32_t)sizeof(uint32_t));
    return n;
}

/* Any number of frees in a row, null pointers skipped. Each free joins its block to the free
 * blocks touching it, so when all are done every freed block lies in a run: the unbroken
 * stretch of blocks around it that were free on entry or are freed here. What the frees may
 * store, in whatever order they come:
 *   - the heap's own header (list heads, free bytes, last block);
 *   - the headers of a run's blocks, and the back pointer of the block just above the run
 *     (a merge joins two blocks of one run, and stores only in the lower one and in the
 *     block above them);
 *   - taking a block off its free list stores in the link before it. Blocks put on a list
 *     here go in at the front and belong to runs, so that link is in the heap header, in a
 *     run, or in the nearest block before it, on the list as entered, outside every run.
 * All of that is read from the entry state. A block freed twice, or free already, gives -1:
 * its size word no longer says where the next block is. */
#define HEAP_BLOCK_SET_MAX 512

typedef struct { uint32_t va[HEAP_BLOCK_SET_MAX]; int count; } HeapBlockSet;

static bool block_set_has(const HeapBlockSet *set, uint32_t block)
{
    for (int i = 0; i < set->count; i++)
        if (set->va[i] == block)
            return true;
    return false;
}

static bool block_set_add(HeapBlockSet *set, uint32_t block)
{
    if (set->count == HEAP_BLOCK_SET_MAX)
        return false;
    set->va[set->count++] = block;
    return true;
}

static bool block_free_on_entry(uint32_t block)
{
    return (GUEST(const HeapBlock, block)->size_flags & HEAP_FREE_BIT) != 0;
}

static bool block_joins(const HeapBlockSet *freed, uint32_t block)
{
    return block_free_on_entry(block) || block_set_has(freed, block);
}

static uint32_t block_above(uint32_t block)
{
    return block + (GUEST(const HeapBlock, block)->size_flags & ~HEAP_FREE_BIT) + HEAP_BLOCK_USER;
}

/* Add the run around `block` to `runs`, with the ranges that are the run's own. */
static int block_run_writes(GuestRange *out, int max, int n, const HeapBlockSet *freed,
                            HeapBlockSet *runs, uint32_t block)
{
    uint32_t heap = GUEST(const HeapBlock, block)->heap, end = GUEST(const Heap, heap)->end;
    uint32_t below = GUEST(const HeapBlock, block)->prev;
    while (below && block_joins(freed, below)) {
        block = below;
        below = GUEST(const HeapBlock, block)->prev;
    }
    do {
        if (!block_set_add(runs, block))
            return -1;
        n = add_write_range(out, max, n, block, (uint32_t)sizeof(HeapBlock));
        block = block_above(block);
    } while (block < end && block_joins(freed, block));
    return block < end ? add_write_range(out, max, n, BLOCK_WORD(block, prev), (uint32_t)sizeof(uint32_t)) : n;
}

/* The nearest block before `block` on its free list that is in no run; 0 when there is none. */
static uint32_t free_list_link_outside(const HeapBlockSet *runs, uint32_t block)
{
    const HeapBlock *b = GUEST(const HeapBlock, block);
    uint32_t cls = highest_bit(b->size_flags & ~HEAP_FREE_BIT), outside = 0;
    uint32_t node = GUEST(const Heap, b->heap)->bucket_head[cls];
    for (; node && node != block; node = GUEST(const HeapBlock, node)->next_free)
        if (!block_set_has(runs, node))
            outside = node;
    return node ? outside : 0;
}

int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);
int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count)
{
    HeapBlockSet freed = { .count = 0 }, runs = { .count = 0 };
    uint32_t heap_declared = 0;
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    for (int i = 0; i < count; i++) {
        uint32_t block = blocks[i] ? heap_block_of(blocks[i]) : 0;
        if (block && (block_joins(&freed, block) || !block_set_add(&freed, block)))
            return -1;
    }
    for (int i = 0; i < freed.count; i++) {
        uint32_t heap = GUEST(const HeapBlock, freed.va[i])->heap;
        if (heap != heap_declared)
            n = add_write_range(out, max, n, heap, (uint32_t)sizeof(Heap));
        heap_declared = heap;
        if (!block_set_has(&runs, freed.va[i]))
            n = block_run_writes(out, max, n, &freed, &runs, freed.va[i]);
        if (n < 0)
            return -1;
    }
    for (int i = 0; i < runs.count; i++) {
        uint32_t link = block_free_on_entry(runs.va[i]) ? free_list_link_outside(&runs, runs.va[i]) : 0;
        if (link)
            n = add_write_range(out, max, n, BLOCK_WORD(link, next_free), (uint32_t)sizeof(uint32_t));
    }
    return n;
}

/* 0x00181500. The memory manager's one-argument release slots (+0x04 and +0x0C of its
 * vtable 0x0023D7B8): the game's free, skipped for a null block. Returns what the free
 * left, or the null. */
static uint32_t free_unless_null(uint32_t block)
{
    return block ? game_free(block) : 0;
}

static uint32_t manager_release(uint32_t block) { return free_unless_null(block); }

/* thiscall (the manager, unused), one stack argument; ret 4 */
void memory_glue_manager_release(void)
{
    g_eax = manager_release(guest_arg(0));
    guest_return(4);
}

int memory_writes_manager_release(GuestRange *out, int max)
{
    return memory_free_writes(out, max, 0, guest_arg(0));
}

/* 0x00181540. The manager's sized release (+0x14): the block's size and tag are passed
 * and ignored. */
static uint32_t manager_release_sized(uint32_t block) { return free_unless_null(block); }

/* thiscall (the manager, unused), (block, size, tag); ret 0xC */
void memory_glue_manager_release_sized(void)
{
    g_eax = manager_release_sized(guest_arg(0));
    guest_return(12);
}

/* 0x0004EC10, 0x0004ED20, 0x000666E0. The class with the vtable at 0x00229960, and a
 * class built on it that keeps vertex data at +0x4C: the base's deleting destructor, the
 * derived class's destructor (give the vertex data back, become the base) and its
 * deleting form. */
#define VTABLE_229960          0x00229960u
#define VERTEX_DATA_RELEASE_VA 0x0010D950u

typedef struct {
    uint32_t        vtable;
    uint8_t         unknown_0x04[0x48];
    OwnedVertexData vertices;    /* +0x4C */
} VertexObject;
_Static_assert(offsetof(VertexObject, vertices) == 0x4C, "VertexObject layout");

static uint32_t vertex_base_delete(uint32_t self, uint32_t flags)
{
    GUEST(VertexObject, self)->vtable = VTABLE_229960;
    return memory_finish_delete(self, flags);
}

/* Returns what vertex_data_release left. */
static uint32_t vertex_object_destroy(uint32_t self)
{
    uint32_t vertices = self + (uint32_t)offsetof(VertexObject, vertices);
    uint32_t result = guest_thiscall(VERTEX_DATA_RELEASE_VA, vertices, 0, NULL);
    GUEST(VertexObject, self)->vtable = VTABLE_229960;
    return result;
}

static uint32_t vertex_object_delete(uint32_t self, uint32_t flags)
{
    vertex_object_destroy(self);
    return memory_finish_delete(self, flags);
}

/* thiscall, one stack argument (the delete flags); ret 4; the object */
void memory_glue_vertex_base_delete(void)
{
    g_eax = vertex_base_delete(g_ecx, guest_arg(0));
    guest_return(4);
}

int memory_writes_vertex_base_delete(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(uint32_t));
    return memory_finish_delete_writes(out, max, n, g_ecx, guest_arg(0));
}

/* thiscall; plain ret. With no vertex data to free the result register keeps the
 * caller's value, which is what the callee hands back then. */
void memory_glue_vertex_object_destroy(void)
{
    g_eax = vertex_object_destroy(g_ecx);
    guest_return(0);
}

/* The vtable, the vertex record, the data's free and, when `also_free` is set, the
 * free of that block after it. */
static int vertex_object_ranges(GuestRange *out, int max, uint32_t self, uint32_t also_free)
{
    const OwnedVertexData *v = &GUEST(const VertexObject, self)->vertices;
    uint32_t data = v->format < 0 ? v->data : 0;
    int n = add_write_range(out, max, 0, self, (uint32_t)sizeof(uint32_t));
    n = add_write_range(out, max, n, self + (uint32_t)offsetof(VertexObject, vertices),
                        (uint32_t)sizeof *v);
    return memory_free_two_writes(out, max, n, data, also_free);
}

int memory_writes_vertex_object_destroy(GuestRange *out, int max)
{
    return vertex_object_ranges(out, max, g_ecx, 0);
}

void memory_glue_vertex_object_delete(void)
{
    g_eax = vertex_object_delete(g_ecx, guest_arg(0));
    guest_return(4);
}

int memory_writes_vertex_object_delete(GuestRange *out, int max)
{
    return vertex_object_ranges(out, max, g_ecx, guest_arg(0) & DELETE_FREES_OBJECT ? g_ecx : 0);
}

/* 0x000F2990. Free the two blocks an object owns, the second one first. The pointers
 * are left as they are: the callers free the object itself next. Returns what the last
 * free left. */
typedef struct { uint32_t block[2]; } OwnedBlockPair;

static uint32_t block_pair_free(const OwnedBlockPair *pair)
{
    game_free(pair->block[1]);
    return game_free(pair->block[0]);
}

/* thiscall; plain ret */
void memory_glue_block_pair_free(void)
{
    g_eax = block_pair_free(GUEST(const OwnedBlockPair, g_ecx));
    guest_return(0);
}

int memory_writes_block_pair_free(GuestRange *out, int max)
{
    const OwnedBlockPair *pair = GUEST(const OwnedBlockPair, g_ecx);
    return memory_free_two_writes(out, max, 0, pair->block[1], pair->block[0]);
}

/* ---- routines that free a run of blocks ----
 * The frees are worked out one after another on one sketch (above), so each meets the
 * heap as the ones before it left it. A free needs at most 10 words of the sketch; when
 * fewer are left the call is declined (about a hundred scattered blocks). */
static bool sketch_free_next(HeapSketch *s, uint32_t block)
{
    if (s->count > HEAP_SKETCH_WORDS - 10)
        return false;
    sketch_free(s, block);
    return true;
}

static int sketch_word_order(const void *a, const void *b)
{
    const uint32_t x = ((const SketchWord *)a)->va, y = ((const SketchWord *)b)->va;
    return (x > y) - (x < y);
}

/* Declares every word on the sketch, neighbouring words as one range. */
static int sketch_ranges(GuestRange *out, int max, int n, HeapSketch *s)
{
    qsort(s->word, (size_t)s->count, sizeof s->word[0], sketch_word_order);
    for (int i = 0, run; i < s->count; i += run) {
        for (run = 1; i + run < s->count; run++)
            if (s->word[i + run].va != s->word[i].va + (uint32_t)run * (uint32_t)sizeof(uint32_t))
                break;
        n = add_write_range(out, max, n, s->word[i].va, (uint32_t)run * (uint32_t)sizeof(uint32_t));
    }
    return n;
}

/* 0x000E6B90. Give back the loaded blocks of a resource's parts: each part has two or
 * three (the second is optional). A block's second word is where it came from; that
 * goes back into the part's slot with the top bit set, marking it as not loaded. The
 * part list is then dropped. */
#define PART_NOT_LOADED 0x80000000u

typedef struct { uint32_t unknown_0x00; uint32_t home; } LoadedBlock;
typedef struct {
    uint32_t first;              /* +0x00  LoadedBlock * */
    uint32_t optional;           /* +0x04  LoadedBlock * or 0 */
    uint32_t third;              /* +0x08  LoadedBlock * */
    uint32_t unknown_0x0C[5];
} ResourcePart;
_Static_assert(sizeof(ResourcePart) == 0x20, "ResourcePart size");

typedef struct {
    uint8_t  unknown_0x00[0x4C];
    uint32_t parts;              /* +0x4C  ResourcePart[] */
    int32_t  part_count;         /* +0x50 */
} PartedResource;
_Static_assert(offsetof(PartedResource, parts) == 0x4C, "PartedResource layout");
_Static_assert(offsetof(PartedResource, part_count) == 0x50, "PartedResource layout");

static void part_block_unload(uint32_t *slot)
{
    const uint32_t home = GUEST(const LoadedBlock, *slot)->home;
    game_free(*slot);
    *slot = home | PART_NOT_LOADED;
}

static void resource_parts_unload(PartedResource *resource)
{
    for (int32_t i = 0; i < resource->part_count; i++) {
        ResourcePart *part = &GUEST(ResourcePart, resource->parts)[i];
        part_block_unload(&part->first);
        part_block_unload(&part->third);
        if (part->optional)
            part_block_unload(&part->optional);
    }
    resource->parts = 0;
}

/* thiscall; plain ret; no caller reads a result (a count is left in eax) */
void memory_glue_resource_parts_unload(void)
{
    resource_parts_unload(GUEST(PartedResource, g_ecx));
    guest_return(0);
}

int memory_writes_resource_parts_unload(GuestRange *out, int max)
{
    const PartedResource *resource = GUEST(const PartedResource, g_ecx);
    const ResourcePart *parts = GUEST(const ResourcePart, resource->parts);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PartedResource, parts), sizeof(uint32_t));
    HeapSketch s = { .count = 0 };

    if (resource->part_count <= 0)
        return n;
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    for (int32_t i = 0; i < resource->part_count; i++)
        if (!sketch_free_next(&s, parts[i].first) || !sketch_free_next(&s, parts[i].third)
            || !sketch_free_next(&s, parts[i].optional))
            return -1;
    n = add_write_range(out, max, n, resource->parts, (uint32_t)resource->part_count * (uint32_t)sizeof(ResourcePart));
    return sketch_ranges(out, max, n, &s);
}

/* 0x00095C60. Remove the elements [first, last) of an array of owned blocks: free each
 * block, then close the gap and take them off the count. */
typedef struct {
    uint32_t count;              /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t data;               /* +0x08  block pointers */
} OwnedBlockArray;
_Static_assert(offsetof(OwnedBlockArray, data) == 0x08, "OwnedBlockArray layout");

/* Which elements close the gap: `tail` of them (signed) move down to `index`. */
typedef struct { int32_t index, removed, tail; } ArrayGap;

static ArrayGap owned_blocks_gap(const OwnedBlockArray *array, uint32_t first, uint32_t last)
{
    const uint32_t end = array->data + array->count * (uint32_t)sizeof(uint32_t);
    return (ArrayGap){ .index = (int32_t)(first - array->data) >> 2,
                       .removed = (int32_t)(last - first) >> 2,
                       .tail = (int32_t)(end - last) >> 2 };
}

static void owned_blocks_erase(OwnedBlockArray *array, uint32_t first, uint32_t last)
{
    for (uint32_t at = first; at != last; at += (uint32_t)sizeof(uint32_t))
        game_free(*GUEST(const uint32_t, at));

    const ArrayGap gap = owned_blocks_gap(array, first, last);
    for (int32_t i = 0; i < gap.tail; i++) {
        uint32_t *to = &GUEST(uint32_t, array->data)[gap.index + i];
        *to = to[gap.removed];
    }
    array->count -= (uint32_t)gap.removed;
}

/* thiscall, (first, last); ret 8; no caller reads a result */
void memory_glue_owned_blocks_erase(void)
{
    owned_blocks_erase(GUEST(OwnedBlockArray, g_ecx), guest_arg(0), guest_arg(1));
    guest_return(8);
}

int memory_writes_owned_blocks_erase(GuestRange *out, int max)
{
    const OwnedBlockArray *array = GUEST(const OwnedBlockArray, g_ecx);
    const uint32_t first = guest_arg(0), last = guest_arg(1);
    const ArrayGap gap = owned_blocks_gap(array, first, last);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));      /* the count */
    HeapSketch s = { .count = 0 };

    if (first != last && heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    for (uint32_t at = first; at != last; at += (uint32_t)sizeof(uint32_t))
        if (!sketch_free_next(&s, *GUEST(const uint32_t, at)))
            return -1;
    if (gap.tail > 0)
        n = add_write_range(out, max, n, array->data + (uint32_t)gap.index * (uint32_t)sizeof(uint32_t),
                            (uint32_t)gap.tail * (uint32_t)sizeof(uint32_t));
    return sketch_ranges(out, max, n, &s);
}

/* 0x00186FE0. The destructor of a small object that holds a shared string: drop its
 * reference, free the string when that was the last one (the count goes below zero:
 * it counts the other holders), and put the base class's vtable back. */
#define NAMED_OBJECT_BASE_VTABLE   0x00230C9Cu
#define NAMED_OBJECT_HANDLER_VA    0x001AD5F8u
#define SHARED_STRING_FREE_VA      0x000B9CB0u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t unknown_0x04[2];
    uint32_t text;               /* +0x0C  the string's characters, its header before them */
} NamedObject;
_Static_assert(offsetof(NamedObject, text) == 0x0C, "NamedObject layout");

static void named_object_destroy(NamedObject *object)
{
    const uint32_t header_va = object->text - (uint32_t)sizeof(SharedStringHeader);
    SharedStringHeader *header = GUEST(SharedStringHeader, header_va);

    header->refs--;
    if ((int32_t)header->refs < 0)
        guest_thiscall(SHARED_STRING_FREE_VA, header_va, 0, NULL);
    object->vtable = NAMED_OBJECT_BASE_VTABLE;
}

extern __thread uint32_t g_fs_base;   /* the guest thread's block; its first word, fs:[0], is the exception-handler chain */

/* thiscall; plain ret; no caller reads a result. The original registers an exception
 * handler around the work: its record, the saved object and one register lie below the
 * return address, and the chain is as it was on return. */
void memory_glue_named_object_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx, chain = GUEST_U32(g_fs_base);
    GUEST_U32(entry - 0x04u) = 0;                     /* the state: inside the body */
    GUEST_U32(entry - 0x08u) = NAMED_OBJECT_HANDLER_VA;
    GUEST_U32(entry - 0x0Cu) = chain;
    GUEST_U32(entry - 0x10u) = self;
    GUEST_U32(g_fs_base) = entry - 0x0Cu;
    g_esp = entry - 0x14u;
    named_object_destroy(GUEST(NamedObject, self));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

/* The vtable word and the count; on the last reference what 0x000B9CB0 writes, whose
 * two tests (memory_writes_shared_string_free) are made here too. */
int memory_writes_named_object_destroy(GuestRange *out, int max)
{
    const uint32_t header_va = GUEST(const NamedObject, g_ecx)->text - (uint32_t)sizeof(SharedStringHeader);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    n = add_write_range(out, max, n, header_va + (uint32_t)offsetof(SharedStringHeader, refs), sizeof(uint32_t));
    if ((int32_t)(GUEST(const SharedStringHeader, header_va)->refs - 1u) >= 0)
        return n;
    const uint32_t vtable = GUEST_U32(GUEST_U32(VECTOR_MGR_VA));
    if (GUEST(const MemoryManagerVtable, vtable)->release != VECTOR_FREE_VA)
        return -1;
    return memory_free_writes(out, max, n, header_va);
}

/* 0x0006FCB0, 0x000D9A70, 0x000DE820, 0x00181580, 0x00070D80, 0x000D2860, 0x001A2C80.
 * Deleting destructors: run the class's destructor, then free the object if asked. In
 * the last three the class first puts its own vtable back and the destructor is its
 * base's. None of these destructors frees anything, so there is one heap operation. */
static uint32_t destroy_then_delete(uint32_t self, uint32_t destructor_va, uint32_t flags)
{
    guest_thiscall(destructor_va, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

static uint32_t restore_vtable_and_delete(uint32_t self, uint32_t vtable, uint32_t destructor_va,
                                          uint32_t flags)
{
    *GUEST(uint32_t, self) = vtable;
    return destroy_then_delete(self, destructor_va, flags);
}

static uint32_t class_22b894_delete(uint32_t self, uint32_t flags)
{
    return destroy_then_delete(self, 0x0006DC70u, flags);
}

static uint32_t class_23389c_delete(uint32_t self, uint32_t flags)
{
    return destroy_then_delete(self, 0x000D94E0u, flags);
}

static uint32_t six_lists_delete(uint32_t self, uint32_t flags)
{
    return destroy_then_delete(self, 0x000DDF10u, flags);
}

static uint32_t class_23d78c_delete(uint32_t self, uint32_t flags)
{
    return destroy_then_delete(self, 0x00181460u, flags);
}

static uint32_t class_22bb38_delete(uint32_t self, uint32_t flags)
{
    return restore_vtable_and_delete(self, 0x0022BB38u, 0x00111590u, flags);
}

static uint32_t class_233428_delete(uint32_t self, uint32_t flags)
{
    return restore_vtable_and_delete(self, 0x00233428u, 0x000CFE10u, flags);
}

static uint32_t class_2400a4_delete(uint32_t self, uint32_t flags)
{
    return restore_vtable_and_delete(self, 0x002400A4u, 0x001A4250u, flags);
}

/* All seven: thiscall, one stack argument (the delete flags); ret 4; the object. */
void memory_glue_class_22b894_delete(void) { g_eax = class_22b894_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_23389c_delete(void) { g_eax = class_23389c_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_six_lists_delete(void)    { g_eax = six_lists_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_23d78c_delete(void) { g_eax = class_23d78c_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_22bb38_delete(void) { g_eax = class_22bb38_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_233428_delete(void) { g_eax = class_233428_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_2400a4_delete(void) { g_eax = class_2400a4_delete(g_ecx, guest_arg(0)); guest_return(4); }

/* 0x00030220, 0x00044590, 0x00062F10, 0x00065610, 0x00066D90, 0x0006B060, 0x000591C0: seven more deleting
 * destructors, each in its class's vtable (+0x24; +0x08 of 0x00235160, +0x00 of 0x00229FB4). Six more
 * vtables hold the one of 0x00235160. The destructors free blocks and tell the world: memory_writes_decline. */
static uint32_t class_228388_delete(uint32_t self, uint32_t flags) { return destroy_then_delete(self, 0x0002FE20u, flags); }
static uint32_t class_229328_delete(uint32_t self, uint32_t flags) { return destroy_then_delete(self, 0x00043270u, flags); }
static uint32_t class_235160_delete(uint32_t self, uint32_t flags) { return destroy_then_delete(self, 0x000FDDA0u, flags); }
static uint32_t class_22adf4_delete(uint32_t self, uint32_t flags) { return destroy_then_delete(self, 0x000650B0u, flags); }
static uint32_t class_22af4c_delete(uint32_t self, uint32_t flags) { return destroy_then_delete(self, 0x00066C90u, flags); }
static uint32_t class_22b360_delete(uint32_t self, uint32_t flags) { return destroy_then_delete(self, 0x0006B080u, flags); }
static uint32_t class_229fb4_delete(uint32_t self, uint32_t flags)
{
    return restore_vtable_and_delete(self, 0x00229FB4u, 0x00112890u, flags);
}

/* All seven: thiscall, one stack argument (the delete flags); ret 4; eax = the object; one saved register.
 * The destructor reads nothing of its caller's frame, so esp is left where it is. */
void memory_glue_class_228388_delete(void) { g_eax = class_228388_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_229328_delete(void) { g_eax = class_229328_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_235160_delete(void) { g_eax = class_235160_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_22adf4_delete(void) { g_eax = class_22adf4_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_22af4c_delete(void) { g_eax = class_22af4c_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_22b360_delete(void) { g_eax = class_22b360_delete(g_ecx, guest_arg(0)); guest_return(4); }
void memory_glue_class_229fb4_delete(void) { g_eax = class_229fb4_delete(g_ecx, guest_arg(0)); guest_return(4); }

/* The destructor's own ranges (its `this` is this routine's, still in ecx), the vtable
 * word, then the free. A destructor that only stores the vtable adds nothing. */
static int destroy_then_delete_writes(GuestRange *out, int max, int (*destructor_writes)(GuestRange *, int))
{
    int n = destructor_writes ? destructor_writes(out, max) : 0;
    n = add_write_range(out, max, n, g_ecx, (uint32_t)sizeof(uint32_t));
    return memory_finish_delete_writes(out, max, n, g_ecx, guest_arg(0));
}

int lists_writes_teardown_23389c(GuestRange *out, int max);
int containers_writes_erase_six_lists(GuestRange *out, int max);
int containers_writes_slot_object_destroy(GuestRange *out, int max);
int classes_writes_init_cfe10(GuestRange *out, int max);

int memory_writes_class_23389c_delete(GuestRange *out, int max)
{
    return destroy_then_delete_writes(out, max, lists_writes_teardown_23389c);
}

int memory_writes_six_lists_delete(GuestRange *out, int max)
{
    return destroy_then_delete_writes(out, max, containers_writes_erase_six_lists);
}

int memory_writes_class_22bb38_delete(GuestRange *out, int max)
{
    return destroy_then_delete_writes(out, max, containers_writes_slot_object_destroy);
}

int memory_writes_class_233428_delete(GuestRange *out, int max)
{
    return destroy_then_delete_writes(out, max, classes_writes_init_cfe10);
}

int memory_writes_vtable_only_delete(GuestRange *out, int max)
{
    return destroy_then_delete_writes(out, max, NULL);
}

/* 0x000C0E90, 0x000C22C0, 0x000C6B00: deleting destructors of the physics engine's counted objects: put
 * the base class's vtable back (0x00181040, or 0x000C22F0, which jumps to it), then give the object to
 * the memory manager if asked, with the size it carries itself at +0x04. The first two are a body's motion
 * (the second for vtable 0x00231C88 only), the last the objects that hear of contacts. */
#define PHYSICS_OBJECT_TAG   0x29u
#define CONTACT_HANDLER_TAG 0x1Du
typedef struct { uint32_t vtable; uint16_t bytes, uses; } CountedPhysicsObject;
_Static_assert(offsetof(CountedPhysicsObject, bytes) == 0x04, "CountedPhysicsObject layout");

static uint32_t physics_object_delete(uint32_t self, uint32_t destructor_va, uint32_t tag, uint32_t flags)
{
    guest_thiscall(destructor_va, self, 0, NULL);
    if (flags & DELETE_FREES_OBJECT) {
        const uint32_t args[3] = { self, GUEST(const CountedPhysicsObject, self)->bytes, tag };
        const uint32_t manager = GUEST_U32(VECTOR_MGR_VA);
        guest_thiscall(GUEST(const MemoryManagerVtable, GUEST_U32(manager))->release, manager, 3, args);
    }
    return self;
}

static uint32_t motion_delete(uint32_t self, uint32_t flags)
{
    return physics_object_delete(self, 0x00181040u, PHYSICS_OBJECT_TAG, flags);
}

static uint32_t motion_231c88_delete(uint32_t self, uint32_t flags)
{
    return physics_object_delete(self, 0x000C22F0u, PHYSICS_OBJECT_TAG, flags);
}

static uint32_t contact_handler_delete(uint32_t self, uint32_t flags)
{
    return physics_object_delete(self, 0x00181040u, CONTACT_HANDLER_TAG, flags);
}

/* All three stand in slot +0x00 of their classes' vtables: thiscall (flags); ret 4; one saved register;
 * the result is the object, as for every deleting destructor. */
void memory_glue_motion_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = motion_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

void memory_glue_motion_231c88_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = motion_231c88_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

void memory_glue_contact_handler_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = contact_handler_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* the vtable word and the free; -1 for a memory manager other than the only one */
int memory_writes_physics_object_delete(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(uint32_t));
    if (!(guest_arg(0) & DELETE_FREES_OBJECT))
        return n;
    if (GUEST(const MemoryManagerVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)))->release != VECTOR_FREE_VA)
        return -1;
    return memory_free_writes(out, max, n, g_ecx);
}

/* 0x000C13F0: destroy what is left of an engine object, its base class: an object that was given a name
 * (the top bit of its size word) has the name forgotten, and the base class's vtable goes back. The work is
 * in 0x000B6DE0, not readable yet, which this jumps to. */
#define NAMED_OBJECT_DESTROY_VA 0x000B6DE0u      /* thiscall () */
#define OBJECT_HAS_NAME         0x8000u          /* in CountedPhysicsObject.bytes */

static void engine_object_destroy(uint32_t object_va)
{
    guest_thiscall(NAMED_OBJECT_DESTROY_VA, object_va, 0, NULL);
}

/* thiscall, a jump on; plain ret; no caller reads a result */
void memory_glue_engine_object_destroy(void)
{
    engine_object_destroy(g_ecx);
    guest_return(0);
}

/* the vtable word; -1 for a named object, whose name leaves the table of names and is freed */
int memory_writes_engine_object_destroy(GuestRange *out, int max)
{
    if (GUEST(const CountedPhysicsObject, g_ecx)->bytes & OBJECT_HAS_NAME)
        return -1;
    return add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
}

/* 0x00079D40, 0x000373A0, 0x00095250. Destroy a growable array: erase everything from
 * the first element to the end, then free the storage. The first is an array of dwords,
 * the second the same array at +0x04 of its owner, the third an array of 12-byte
 * entries. The data pointer is left as it was (kept). Returns what the free left. */
#define DWORD_ARRAY_ERASE_VA  0x00011C50u   /* thiscall (first, last) */
#define DWORD3_ARRAY_ERASE_VA 0x000950C0u   /* the same for 12-byte entries */

typedef struct {
    uint32_t count;
    uint32_t unknown_0x04;
    uint32_t data;               /* +0x08 */
} GrowableArray;
_Static_assert(offsetof(GrowableArray, data) == 0x08, "GrowableArray layout");

typedef struct { uint32_t unknown_0x00; GrowableArray array; } GrowableArrayOwner;
typedef struct { uint32_t word[3]; } ArrayEntry12;

static uint32_t array_destroy(uint32_t array_va, uint32_t element_size, uint32_t erase_va)
{
    const GrowableArray *a = GUEST(const GrowableArray, array_va);
    uint32_t first_and_last[2] = { a->data, a->data + a->count * element_size };
    guest_thiscall(erase_va, array_va, 2, first_and_last);
    return game_free(a->data);
}

static uint32_t dword_array_destroy(uint32_t array_va)
{
    return array_destroy(array_va, (uint32_t)sizeof(uint32_t), DWORD_ARRAY_ERASE_VA);
}

static uint32_t owned_dword_array_destroy(uint32_t owner_va)
{
    return dword_array_destroy(owner_va + (uint32_t)offsetof(GrowableArrayOwner, array));
}

static uint32_t dword3_array_destroy(uint32_t array_va)
{
    return array_destroy(array_va, (uint32_t)sizeof(ArrayEntry12), DWORD3_ARRAY_ERASE_VA);
}

/* All three: thiscall; plain ret. */
void memory_glue_dword_array_destroy(void)       { g_eax = dword_array_destroy(g_ecx); guest_return(0); }
void memory_glue_owned_dword_array_destroy(void) { g_eax = owned_dword_array_destroy(g_ecx); guest_return(0); }
void memory_glue_dword3_array_destroy(void)      { g_eax = dword3_array_destroy(g_ecx); guest_return(0); }

/* Erasing up to the end moves no element, so the erase stores the count and nothing
 * else; then the free. */
static int array_destroy_ranges(GuestRange *out, int max, uint32_t array_va)
{
    int n = add_write_range(out, max, 0, array_va, (uint32_t)sizeof(GrowableArray));
    return memory_free_writes(out, max, n, GUEST(const GrowableArray, array_va)->data);
}

int memory_writes_array_destroy(GuestRange *out, int max) { return array_destroy_ranges(out, max, g_ecx); }

int memory_writes_owned_dword_array_destroy(GuestRange *out, int max)
{
    return array_destroy_ranges(out, max, g_ecx + (uint32_t)offsetof(GrowableArrayOwner, array));
}

/* 0x0009E610: the same for an array of 20-byte records, whose erase (0x0009E0D0) also puts a mark in the
 * first word of every record it leaves behind. */
#define RECORD20_ARRAY_ERASE_VA 0x0009E0D0u   /* thiscall (first, last) */
typedef struct { uint32_t word[5]; } ArrayEntry20;

/* thiscall; plain ret; one saved register; eax is what the free leaves */
void memory_glue_record20_array_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    const uint32_t left = array_destroy(g_ecx, (uint32_t)sizeof(ArrayEntry20), RECORD20_ARRAY_ERASE_VA);
    g_esp = entry;
    g_eax = left;
    guest_return(0);
}

int memory_writes_record20_array_destroy(GuestRange *out, int max)
{
    const GrowableArray *a = GUEST(const GrowableArray, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof *a);
    if (a->count)
        n = add_write_range(out, max, n, a->data, a->count * (uint32_t)sizeof(ArrayEntry20));
    return memory_free_writes(out, max, n, a->data);
}

/* 0x001A0000, 0x0003A5B0: destructors of two classes that own such a dword array, at +0x1C and
 * at +0x04: put the class's own vtable back and destroy the array. The second then becomes
 * its base class (vtable 0x00228A60). Both return what the array's free left. */
#define VTABLE_23FFA0      0x0023FFA0u
#define VTABLE_228A70      0x00228A70u
#define VTABLE_228A70_BASE 0x00228A60u

typedef struct {
    uint32_t      vtable;
    uint8_t       unknown_0x04[0x18];
    GrowableArray array;         /* +0x1C */
} Class23FFA0;
_Static_assert(offsetof(Class23FFA0, array) == 0x1C, "Class23FFA0 layout");

typedef struct {
    uint32_t      vtable;
    GrowableArray array;         /* +0x04 */
} Class228A70;
_Static_assert(offsetof(Class228A70, array) == 0x04, "Class228A70 layout");

static uint32_t class_23ffa0_destroy(uint32_t self)
{
    GUEST(Class23FFA0, self)->vtable = VTABLE_23FFA0;
    return dword_array_destroy(self + (uint32_t)offsetof(Class23FFA0, array));
}

static uint32_t class_228a70_destroy(uint32_t self)
{
    GUEST(Class228A70, self)->vtable = VTABLE_228A70;
    uint32_t result = dword_array_destroy(self + (uint32_t)offsetof(Class228A70, array));
    GUEST(Class228A70, self)->vtable = VTABLE_228A70_BASE;
    return result;
}

/* Both: thiscall; plain ret. */
void memory_glue_class_23ffa0_destroy(void) { g_eax = class_23ffa0_destroy(g_ecx); guest_return(0); }
void memory_glue_class_228a70_destroy(void) { g_eax = class_228a70_destroy(g_ecx); guest_return(0); }

/* 0x00037180: destroy an object of the class 0x002289FC: its inline array of dwords, then its vectors of
 * 20-byte records, dwords and 40-byte records, each emptied and its block freed. */
#define VTABLE_2289FC             0x002289FCu
#define INLINE_DWORDS_ERASE_VA    0x00133F50u    /* all three: thiscall (first, last) */
#define RECORD20_VECTOR_ERASE_VA  0x000363B0u
#define RECORD40_VECTOR_ERASE_VA  0x000357C0u
#define OWNED_DWORDS_DESTROY_VA   0x000373A0u    /* thiscall () on what is 4 bytes before the vector */
enum { RECORD20_BYTES = 20, RECORD40_BYTES = 40 };
typedef struct {
    uint32_t           vtable;
    GrowableArray      records40;    /* +0x04 */
    GrowableArrayOwner dwords;       /* +0x10 */
    GrowableArray      records20;    /* +0x20 */
    uint32_t           inline_count; /* +0x2C  that many dwords follow */
} Class2289FC;
_Static_assert(offsetof(Class2289FC, records20) == 0x20, "Class2289FC layout");
_Static_assert(offsetof(Class2289FC, inline_count) == 0x2C, "Class2289FC layout");

static void growable_array_erase_all(uint32_t array_va, uint32_t bytes, uint32_t erase_va)
{
    const GrowableArray *array = GUEST(const GrowableArray, array_va);
    const uint32_t range[2] = { array->data, array->data + array->count * bytes };
    guest_thiscall(erase_va, array_va, 2, range);
}

static void class_2289fc_destroy(uint32_t self)
{
    Class2289FC *object = GUEST(Class2289FC, self);
    const uint32_t inline_va = self + (uint32_t)offsetof(Class2289FC, inline_count);
    const uint32_t first = inline_va + (uint32_t)sizeof(uint32_t);
    object->vtable = VTABLE_2289FC;
    const uint32_t range[2] = { first, first + object->inline_count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(INLINE_DWORDS_ERASE_VA, inline_va, 2, range);
    growable_array_erase_all(self + (uint32_t)offsetof(Class2289FC, records20), RECORD20_BYTES, RECORD20_VECTOR_ERASE_VA);
    game_free(object->records20.data);
    guest_thiscall(OWNED_DWORDS_DESTROY_VA, self + (uint32_t)offsetof(Class2289FC, dwords), 0, NULL);
    growable_array_erase_all(self + (uint32_t)offsetof(Class2289FC, records40), RECORD40_BYTES, RECORD40_VECTOR_ERASE_VA);
    game_free(object->records40.data);
}

/* thiscall, plain ret, two saved registers; the one caller reads no result */
void memory_glue_class_2289fc_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    class_2289fc_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the counts and the vtable, and the three frees; erasing everything moves nothing */
int memory_writes_class_2289fc_destroy(GuestRange *out, int max)
{
    const Class2289FC *object = GUEST(const Class2289FC, g_ecx);
    const uint32_t blocks[3] = { object->records20.data, object->dwords.array.data, object->records40.data };
    return memory_free_many_writes(out, max, add_write_range(out, max, 0, g_ecx, sizeof(Class2289FC)), blocks, 3);
}

/* 0x00037030: construct an object of the class 0x002289FC: room for seven records of each kind, the 24 inline words
 * all -1, and a 20-byte record for each entry of the resource named "world", when there is one. */
#define RECORD20_CONSTRUCT_VA     0x00035760u    /* thiscall (number) -> the record: construct_owner_12 */
#define RECORD20_INSERT_VA        0x00036710u    /* thiscall on the vector (place out, place, record *) */
#define RECORD20_DESTROY_VA       0x00029B30u    /* thiscall (): nothing */
#define OWNED_DWORDS_CONSTRUCT_VA 0x00037340u    /* thiscall (): seeded_vector_construct */
#define OWNED_DWORDS_CLEAR_VA     0x00037230u    /* thiscall (): dword_clear_indirect */
#define RESOURCE_MANAGER_GET_VA   0x000DAAF0u    /* () */
#define RESOURCE_KIND_D2E34806    0xD2E34806u
#define NAME_OF_WORLD             0x59CE7BCBu    /* "world", hashed */
enum { CLASS_2289FC_CAPACITY = 7, CLASS_2289FC_INLINE = 24 };
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find; } ResourceFindVtable;        /* +0x10  (kind, name) */
typedef struct { uint8_t unknown_0x00[8]; uint32_t entries; } ResourceWithEntries;       /* +0x08  -> their count first */
_Static_assert(offsetof(ResourceFindVtable, find) == 0x10, "ResourceFindVtable layout");
_Static_assert(offsetof(ResourceWithEntries, entries) == 0x08, "ResourceWithEntries layout");

static void growable_array_make(GrowableArray *array, uint32_t record_bytes)
{
    const uint32_t bytes = CLASS_2289FC_CAPACITY * record_bytes;
    array->count = 0;
    array->unknown_0x04 = CLASS_2289FC_CAPACITY;     /* the capacity */
    array->data = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
}

/* `record_va` and `place_va`: two locals of the frame */
static void records20_fill(uint32_t records_va, uint32_t resource, uint32_t record_va, uint32_t place_va)
{
    const GrowableArray *records = GUEST(const GrowableArray, records_va);
    growable_array_erase_all(records_va, RECORD20_BYTES, RECORD20_VECTOR_ERASE_VA);
    const int32_t count = *GUEST(const int32_t, GUEST(const ResourceWithEntries, resource)->entries);
    for (int32_t i = 0; i < count; i++) {
        const uint32_t number = (uint32_t)i, record = guest_thiscall(RECORD20_CONSTRUCT_VA, record_va, 1, &number);
        const uint32_t insert[3] = { place_va, records->data + records->count * RECORD20_BYTES, record };
        guest_thiscall(RECORD20_INSERT_VA, records_va, 3, insert);
        guest_thiscall(RECORD20_DESTROY_VA, record_va, 0, NULL);
    }
}

static uint32_t class_2289fc_construct(uint32_t self, uint32_t record_va, uint32_t place_va)
{
    static const uint32_t wanted[2] = { RESOURCE_KIND_D2E34806, NAME_OF_WORLD };
    Class2289FC *object = GUEST(Class2289FC, self);
    uint32_t *inline_words = GUEST(uint32_t, self + (uint32_t)sizeof(Class2289FC));
    const uint32_t dwords_va = self + (uint32_t)offsetof(Class2289FC, dwords);
    object->vtable = VTABLE_2289FC;
    growable_array_make(&object->records40, RECORD40_BYTES);
    guest_thiscall(OWNED_DWORDS_CONSTRUCT_VA, dwords_va, 0, NULL);
    growable_array_make(&object->records20, RECORD20_BYTES);
    object->inline_count = 0;
    for (int i = 0; i < CLASS_2289FC_INLINE; i++)
        inline_words[i] = UINT32_MAX;
    const uint32_t manager = guest_thiscall(RESOURCE_MANAGER_GET_VA, 0, 0, NULL);
    const uint32_t resource = guest_thiscall(GUEST(const ResourceFindVtable, GUEST_U32(manager))->find, manager, 2, wanted);
    if (resource) {
        guest_thiscall(OWNED_DWORDS_CLEAR_VA, dwords_va, 0, NULL);
        records20_fill(self + (uint32_t)offsetof(Class2289FC, records20), resource, record_va, place_va);
    }
    return self;
}

/* thiscall, plain ret; eax = the object. A 20-byte record and before it a place in the frame, four saved registers
 * below. Three allocations and more as the vector grows: memory_writes_decline. */
void memory_glue_class_2289fc_construct(void)
{
    const uint32_t entry = g_esp, record_va = entry - 0x14u, place_va = entry - 0x18u;
    g_esp = entry - 0x28u;
    g_eax = class_2289fc_construct(g_ecx, record_va, place_va);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_class_23ffa0_destroy(GuestRange *out, int max)
{
    int n = array_destroy_ranges(out, max, g_ecx + (uint32_t)offsetof(Class23FFA0, array));
    return add_write_range(out, max, n, g_ecx, (uint32_t)sizeof(uint32_t));
}

int memory_writes_class_228a70_destroy(GuestRange *out, int max)
{
    int n = array_destroy_ranges(out, max, g_ecx + (uint32_t)offsetof(Class228A70, array));
    return add_write_range(out, max, n, g_ecx, (uint32_t)sizeof(uint32_t));
}

/* 0x000CC390. Destroy the three growable arrays an object starts with, last one first: one of
 * 16-bit values, one of 18-byte records and one of 8-byte entries. Returns what the last
 * free left. */
#define U16_ARRAY_ERASE_VA    0x000CB880u   /* thiscall (first, last), as the others */
#define RECORD18_ERASE_VA     0x000CB7D0u
#define QWORD_ARRAY_ERASE_VA  0x000EBAD0u

typedef struct { uint8_t  byte[18]; } ArrayEntry18;
typedef struct { uint32_t word[2]; }  ArrayEntry8;
typedef struct {
    GrowableArray entries8;      /* +0x00 */
    GrowableArray records18;     /* +0x0C */
    GrowableArray values16;      /* +0x18 */
} ThreeArrays;
_Static_assert(offsetof(ThreeArrays, records18) == 0x0C, "ThreeArrays layout");
_Static_assert(offsetof(ThreeArrays, values16) == 0x18, "ThreeArrays layout");

static uint32_t three_arrays_destroy(uint32_t self)
{
    array_destroy(self + (uint32_t)offsetof(ThreeArrays, values16), (uint32_t)sizeof(uint16_t), U16_ARRAY_ERASE_VA);
    array_destroy(self + (uint32_t)offsetof(ThreeArrays, records18), (uint32_t)sizeof(ArrayEntry18), RECORD18_ERASE_VA);
    return array_destroy(self + (uint32_t)offsetof(ThreeArrays, entries8), (uint32_t)sizeof(ArrayEntry8), QWORD_ARRAY_ERASE_VA);
}

/* thiscall; plain ret */
void memory_glue_three_arrays_destroy(void) { g_eax = three_arrays_destroy(g_ecx); guest_return(0); }

/* The three counts (no element moves: every erase runs to the end) and the three frees. */
int memory_writes_three_arrays_destroy(GuestRange *out, int max)
{
    const ThreeArrays *a = GUEST(const ThreeArrays, g_ecx);
    const uint32_t blocks[3] = { a->values16.data, a->records18.data, a->entries8.data };
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof *a);
    return memory_free_many_writes(out, max, n, blocks, 3);
}

/* 0x000BB220, 0x000BB1E0, 0x000BB1A0, 0x000BB160 and 0x000C70B0: append a word to one of an
 * object's own vectors ({block, count, capacity} inline): four lists of one class, and one
 * of another. A full vector is doubled first (vector_reserve_double), which gives it a
 * new block. What the lists hold is not known yet; the three at +0x7C, +0x88 and +0x94 are
 * the ones search_clear and its siblings take entries out of. */
#define VECTOR_CAPACITY_MASK 0x7FFFFFFFu   /* the top bit marks a block that is not the vector's own */

typedef struct {
    uint32_t block;              /* +0x00  guest address of uint32_t[capacity] */
    uint32_t count;              /* +0x04 */
    uint32_t capacity;           /* +0x08 */
} WordVector;

typedef struct {
    uint8_t    unknown_0x00[0x60];
    WordVector list_0x60;
    uint8_t    unknown_0x6C[0x10];
    WordVector list_0x7C;
    WordVector list_0x88;
    WordVector list_0x94;
} FourListOwner;
_Static_assert(offsetof(FourListOwner, list_0x60) == 0x60, "FourListOwner layout");
_Static_assert(offsetof(FourListOwner, list_0x7C) == 0x7C, "FourListOwner layout");
_Static_assert(offsetof(FourListOwner, list_0x88) == 0x88, "FourListOwner layout");
_Static_assert(offsetof(FourListOwner, list_0x94) == 0x94, "FourListOwner layout");

typedef struct { uint8_t unknown_0x00[0x3C]; WordVector list_0x3C; } OneListOwner;
_Static_assert(offsetof(OneListOwner, list_0x3C) == 0x3C, "OneListOwner layout");

static bool word_vector_full(const WordVector *v)
{
    return v->count == (v->capacity & VECTOR_CAPACITY_MASK);
}

static void word_vector_append(uint32_t vector_va, uint32_t value)
{
    WordVector *v = GUEST(WordVector, vector_va);
    if (word_vector_full(v)) {
        const uint32_t args[2] = { vector_va, (uint32_t)sizeof(uint32_t) };
        guest_thiscall(VECTOR_RESERVE_DOUBLE_VA, v->count, 2, args);
    }
    GUEST(uint32_t, v->block)[v->count] = value;
    v->count++;
}

/* Where the allocation behind a vector's new block of `bytes` lands: the first fit, its top
 * end when the heap hands out the top, moved up to 16 bytes. Only asked once
 * memory_reserve_writes has found that the first fit exists. */
static uint32_t vector_new_block(uint32_t bytes)
{
    const Heap *h = GUEST(const Heap, context_stack()->current);
    uint32_t size = heap_request_size(bytes + 0x10u, 0x10u);
    uint32_t bucket, block, have, user;

    if (!heap_find_fit(h, size, &bucket, &block))
        return 0;
    have = GUEST(const HeapBlock, block)->size_flags & ~HEAP_FREE_BIT;
    user = block + HEAP_BLOCK_USER;
    if (have - size >= HEAP_MIN_SPLIT && !h->low_end_0x94)
        user = block + have - size + HEAP_BLOCK_USER;
    return (user + 0xFu) & ~0xFu;
}

/* The count, the new element and, for a full vector, what the doubling writes.
 *
 * The doubling allocates and then frees, and both parts are named from the entry state
 * (memory_reserve_writes). They still add up: the allocation changes only the block it
 * fits in, that block's successor and one list link, and declares all of them, so a later
 * fold of the old block with the changed block, or an unlink whose predecessor changed,
 * lands on headers already declared (block, remainder, heap header, link).
 *
 * Its limits are carried over: -1 when the vector manager or the allocator is not the known
 * one, and when no free block fits so the heap itself has to grow. */
static int word_vector_append_ranges(GuestRange *out, int max, uint32_t vector_va)
{
    const WordVector *v = GUEST(const WordVector, vector_va);
    uint32_t block = v->block;
    int n = 0;

    if (word_vector_full(v)) {
        uint32_t capacity = v->count ? 2u * v->count : 1u;
        n = memory_reserve_writes(out, max, vector_va, capacity, (uint32_t)sizeof(uint32_t));
        if (n < 0)
            return -1;
        block = vector_new_block(capacity * (uint32_t)sizeof(uint32_t));
        if (block == 0)
            return -1;
    }
    n = add_write_range(out, max, n, block + v->count * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
    return add_write_range(out, max, n, vector_va + (uint32_t)offsetof(WordVector, count), sizeof(uint32_t));
}

/* 0x000BB220: append to the list at +0x60. */
static void first_list_append(uint32_t self_va, uint32_t value)
{
    word_vector_append(self_va + (uint32_t)offsetof(FourListOwner, list_0x60), value);
}

/* thiscall, (value); eax = the value */
void memory_glue_first_list_append(void)
{
    uint32_t value = guest_arg(0);
    first_list_append(g_ecx, value);
    g_eax = value;
    guest_return(4);
}

int memory_writes_first_list_append(GuestRange *out, int max)
{
    return word_vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(FourListOwner, list_0x60));
}

/* 0x000BB1E0: append to the list at +0x7C. */
static void second_list_append(uint32_t self_va, uint32_t value)
{
    word_vector_append(self_va + (uint32_t)offsetof(FourListOwner, list_0x7C), value);
}

/* thiscall, (value); eax = the value */
void memory_glue_second_list_append(void)
{
    uint32_t value = guest_arg(0);
    second_list_append(g_ecx, value);
    g_eax = value;
    guest_return(4);
}

int memory_writes_second_list_append(GuestRange *out, int max)
{
    return word_vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(FourListOwner, list_0x7C));
}

/* 0x000BB1A0: append to the list at +0x88. */
static void third_list_append(uint32_t self_va, uint32_t value)
{
    word_vector_append(self_va + (uint32_t)offsetof(FourListOwner, list_0x88), value);
}

/* thiscall, (value); eax = the value */
void memory_glue_third_list_append(void)
{
    uint32_t value = guest_arg(0);
    third_list_append(g_ecx, value);
    g_eax = value;
    guest_return(4);
}

int memory_writes_third_list_append(GuestRange *out, int max)
{
    return word_vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(FourListOwner, list_0x88));
}

/* 0x000BBB70: close up the list at +0x88: the places taken out of it (0) are left out, the rest
 * keep their order. The list is grown first when the entries do not fit, which entries that were
 * in it always do (as written: kept). */
#define VECTOR_RESERVE_VA 0x000B9F30u        /* cdecl (vector, capacity, element bytes) */

static void third_list_close_up(uint32_t self_va)
{
    const uint32_t list_va = self_va + (uint32_t)offsetof(FourListOwner, list_0x88);
    WordVector *list = GUEST(WordVector, list_va);
    const int32_t count = (int32_t)list->count;
    int32_t kept = 0;
    while (kept < count && GUEST(const uint32_t, list->block)[kept])
        kept++;
    for (int32_t i = kept + 1; i < count; i++) {
        const uint32_t entry = GUEST(const uint32_t, list->block)[i];
        if (entry)
            GUEST(uint32_t, list->block)[kept++] = entry;
    }
    const int32_t capacity = (int32_t)(list->capacity & VECTOR_CAPACITY_MASK);
    if (capacity < kept) {
        const int32_t twice = (int32_t)(2u * (uint32_t)capacity);
        const uint32_t args[3] = { list_va, (uint32_t)(kept >= twice ? kept : twice), sizeof(uint32_t) };
        guest_call(VECTOR_RESERVE_VA, args[1], list_va, 3, args);
    }
    list->count = (uint32_t)kept;
}

/* thiscall; three saved registers; plain ret; neither caller reads a result */
void memory_glue_third_list_close_up(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    third_list_close_up(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The entries and the count. A list whose count is over its capacity would be grown here after
 * it is closed up; that is a broken list, and declined. */
int memory_writes_third_list_close_up(GuestRange *out, int max)
{
    const WordVector *list = &GUEST(const FourListOwner, g_ecx)->list_0x88;
    const int32_t count = (int32_t)list->count;
    const uint32_t count_at = g_ecx + (uint32_t)(offsetof(FourListOwner, list_0x88) + offsetof(WordVector, count));
    const int n = add_write_range(out, max, 0, count_at, sizeof(uint32_t));
    if (count > (int32_t)(list->capacity & VECTOR_CAPACITY_MASK))
        return -1;
    return count > 0 ? add_write_range(out, max, n, list->block, (uint32_t)count * (uint32_t)sizeof(uint32_t)) : n;
}

/* 0x000BB160: append to the list at +0x94. */
static void fourth_list_append(uint32_t self_va, uint32_t value)
{
    word_vector_append(self_va + (uint32_t)offsetof(FourListOwner, list_0x94), value);
}

/* thiscall, (value); eax = the value */
void memory_glue_fourth_list_append(void)
{
    uint32_t value = guest_arg(0);
    fourth_list_append(g_ecx, value);
    g_eax = value;
    guest_return(4);
}

int memory_writes_fourth_list_append(GuestRange *out, int max)
{
    return word_vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(FourListOwner, list_0x94));
}

/* 0x000C70B0: append to the list at +0x3C. */
static void one_list_append(uint32_t self_va, uint32_t value)
{
    word_vector_append(self_va + (uint32_t)offsetof(OneListOwner, list_0x3C), value);
}

/* thiscall, (value); eax = the value */
void memory_glue_one_list_append(void)
{
    uint32_t value = guest_arg(0);
    one_list_append(g_ecx, value);
    g_eax = value;
    guest_return(4);
}

int memory_writes_one_list_append(GuestRange *out, int max)
{
    return word_vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(OneListOwner, list_0x3C));
}

/* 0x000C7070 and 0x000C7020: put a word into the vector at +0x48 of its owner, and take one out by closing
 * the gap. Taking out a word that is not there still drops the count by one, and moves every word one place
 * down, the first to before the block (kept). */
typedef struct { uint8_t unknown_0x00[0x48]; WordVector words; } WordsAt48Owner;
_Static_assert(offsetof(WordsAt48Owner, words) == 0x48, "WordsAt48Owner layout");
#define WORD_NOT_LISTED (-1)

static void words_48_append(uint32_t owner_va, uint32_t word)
{
    word_vector_append(owner_va + (uint32_t)offsetof(WordsAt48Owner, words), word);
}

static int32_t word_vector_index(const WordVector *v, uint32_t word)
{
    for (int32_t i = 0; i < (int32_t)v->count; i++)
        if (GUEST(const uint32_t, v->block)[i] == word)
            return i;
    return WORD_NOT_LISTED;
}

static void words_48_remove(WordsAt48Owner *owner, uint32_t word)
{
    WordVector *v = &owner->words;
    int32_t i = word_vector_index(v, word);
    v->count--;
    for (; i < (int32_t)v->count; i++) {
        uint32_t *place = GUEST(uint32_t, v->block + (uint32_t)i * (uint32_t)sizeof(uint32_t));
        place[0] = place[1];
    }
}

/* both: thiscall (word); ret 4; no caller reads a result */
void memory_glue_words_48_append(void)
{
    const uint32_t entry = g_esp, word = guest_arg(0);
    g_esp = entry - 4u;                              /* one saved register */
    words_48_append(g_ecx, word);
    g_esp = entry;
    guest_return(4);
}

void memory_glue_words_48_remove(void)
{
    words_48_remove(GUEST(WordsAt48Owner, g_ecx), guest_arg(0));
    guest_return(4);
}

int memory_writes_words_48_append(GuestRange *out, int max)
{
    return word_vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(WordsAt48Owner, words));
}

int memory_writes_words_48_remove(GuestRange *out, int max)
{
    const WordVector *v = &GUEST(const WordsAt48Owner, g_ecx)->words;
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)(offsetof(WordsAt48Owner, words) + offsetof(WordVector, count)),
                                  sizeof(uint32_t));
    const int32_t i = word_vector_index(v, guest_arg(0)), moved = (int32_t)v->count - 1 - i;
    if (moved <= 0)
        return n;
    return add_write_range(out, max, n, v->block + (uint32_t)i * (uint32_t)sizeof(uint32_t), (uint32_t)moved * (uint32_t)sizeof(uint32_t));
}

/* 0x000BCA80, 0x000BCB10. A local array of 8-byte elements, for code that needs the room only
 * until it returns: the constructor takes it off the memory manager's scratch stack, the
 * destructor puts it back. The array proper is a {data, count, capacity} vector whose
 * capacity word has the top bit set while the room is not its own; if it was outgrown in
 * between, the destructor frees the block it moved to. */
#define SCRATCH_HANDLER_VA       0x001AB2C8u
#define SCRATCH_TAKE_CHUNK_VA    0x000B8D40u     /* the only manager's slots +0x24, +0x28 */
#define SCRATCH_DROP_CHUNK_VA    0x000B8DB0u
#define SCRATCH_BORROWED         0x80000000u
enum { SCRATCH_ELEMENT_BYTES = 8, SCRATCH_CHUNK_LEAST = 0x1000, SCRATCH_CHUNK_HEADER = 0x10 };

typedef struct {
    uint32_t data;               /* +0x00 */
    uint32_t count;              /* +0x04 */
    uint32_t capacity;           /* +0x08  SCRATCH_BORROWED: not to be freed */
    uint32_t block;              /* +0x0C  what was taken off the scratch stack */
    uint32_t block_count;        /* +0x10  elements it has room for */
} ScratchArray;
_Static_assert(sizeof(ScratchArray) == 0x14, "ScratchArray layout");

/* The manager's scratch stack: a chunk used from the bottom up. A new chunk's header keeps
 * the four words from `cursor` on as they were. */
typedef struct {
    uint32_t vtable;             /* +0x00  ScratchManagerVtable * */
    uint32_t unknown_0x04;
    uint32_t cursor;             /* +0x08 */
    uint32_t left;               /* +0x0C  bytes */
    uint32_t chunk;              /* +0x10 */
    uint32_t start;              /* +0x14  the first byte handed out from this chunk */
} ScratchManager;
_Static_assert(offsetof(ScratchManager, start) == 0x14, "ScratchManager layout");
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t allocate;           /* +0x10  (size, tag) */
    uint32_t release;            /* +0x14  (block, size, tag) */
    uint8_t  unknown_0x18[0x24 - 0x18];
    uint32_t take_chunk;         /* +0x24  (size) */
    uint32_t drop_chunk;         /* +0x28  (block, size) */
} ScratchManagerVtable;
_Static_assert(offsetof(ScratchManagerVtable, release) == 0x14, "ScratchManagerVtable layout");
_Static_assert(offsetof(ScratchManagerVtable, take_chunk) == 0x24, "ScratchManagerVtable layout");
_Static_assert(offsetof(ScratchManagerVtable, drop_chunk) == 0x28, "ScratchManagerVtable layout");

static uint32_t scratch_bytes(uint32_t count)
{
    return (count * SCRATCH_ELEMENT_BYTES + 15u) & ~15u;
}

/* room for `bytes`: off the current chunk, or from a new one when it does not fit */
static uint32_t scratch_take(uint32_t bytes)
{
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA);
    ScratchManager *manager = GUEST(ScratchManager, manager_va);
    const uint32_t block = manager->cursor;
    if ((int32_t)bytes > (int32_t)manager->left)
        return guest_call(GUEST(const ScratchManagerVtable, manager->vtable)->take_chunk, manager_va,
                          manager->vtable, 1, &bytes);
    manager->cursor = block + bytes;
    manager->left -= bytes;
    return block;
}

static void scratch_array_construct(ScratchArray *array, uint32_t count)
{
    array->data = 0;
    array->count = 0;
    array->capacity = SCRATCH_BORROWED;
    array->data = scratch_take(scratch_bytes(count));
    array->block = array->data;
    array->capacity = count | SCRATCH_BORROWED;
    array->block_count = count;
}

/* The block goes back by moving the cursor down; when it was the first of its chunk the
 * whole chunk is dropped. */
static void scratch_give_back(uint32_t block, uint32_t bytes)
{
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA);
    ScratchManager *manager = GUEST(ScratchManager, manager_va);
    const uint32_t args[2] = { block, bytes };
    if (bytes != 0 && (block == manager->start || manager->start == 0)) {
        guest_call(GUEST(const ScratchManagerVtable, manager->vtable)->drop_chunk, manager_va, block, 2, args);
        return;
    }
    manager->cursor -= bytes;
    manager->left += bytes;
}

static void scratch_array_destroy(const ScratchArray *array)
{
    scratch_give_back(array->block, scratch_bytes(array->block_count));
    const uint32_t capacity = array->capacity;
    if ((int32_t)capacity < 0)
        return;
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA);
    const uint32_t vtable = GUEST(const ScratchManager, manager_va)->vtable;
    const uint32_t args[3] = { array->data, (capacity & ~SCRATCH_BORROWED) * SCRATCH_ELEMENT_BYTES, VECTOR_TAG };
    guest_call(GUEST(const ScratchManagerVtable, vtable)->release, manager_va, vtable, 3, args);
}

/* The exception record both keep around their work: state (0: inside), handler, the chain
 * word and the object, at the original's places. The chain itself is the word at the start
 * of the guest's thread block (fs:[0]). Two saved registers lie below; returns that word as
 * it was. */
static uint32_t glue_scratch_frame_enter(uint32_t entry, uint32_t self)
{
    const uint32_t chain = GUEST_U32(g_fs_base);
    GUEST_U32(entry - 0x04u) = 0;
    GUEST_U32(entry - 0x08u) = SCRATCH_HANDLER_VA;
    GUEST_U32(entry - 0x0Cu) = chain;
    GUEST_U32(entry - 0x10u) = self;
    GUEST_U32(g_fs_base) = entry - 0x0Cu;
    g_esp = entry - 0x18u;
    return chain;
}

/* thiscall, (count); ret 4; eax = the array */
void memory_glue_scratch_array_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, count = guest_arg(0);
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    scratch_array_construct(GUEST(ScratchArray, self), count);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* thiscall; a destructor, no caller reads a result */
void memory_glue_scratch_array_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    scratch_array_destroy(GUEST(const ScratchArray, self));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

/* the manager's four scratch words, which a chunk change saves or restores together */
static int scratch_manager_ranges(GuestRange *out, int max, int n, uint32_t manager_va)
{
    return add_write_range(out, max, n, manager_va + (uint32_t)offsetof(ScratchManager, cursor),
                           (uint32_t)(sizeof(ScratchManager) - offsetof(ScratchManager, cursor)));
}

/* A new chunk (0x000B8D40) is one allocation of at least 0x1000 bytes and its header, asked
 * for through slot +0x10, which adds 0x10 more. */
int memory_writes_scratch_array_construct(GuestRange *out, int max)
{
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA), bytes = scratch_bytes(guest_arg(0));
    const ScratchManager *manager = GUEST(const ScratchManager, manager_va);
    const ScratchManagerVtable *vtable = GUEST(const ScratchManagerVtable, manager->vtable);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(ScratchArray));
    n = scratch_manager_ranges(out, max, n, manager_va);
    if ((int32_t)bytes <= (int32_t)manager->left)
        return n;
    if (vtable->take_chunk != SCRATCH_TAKE_CHUNK_VA || vtable->allocate != VECTOR_ALLOC_VA)
        return -1;
    const uint32_t chunk = (int32_t)bytes > SCRATCH_CHUNK_LEAST ? bytes : SCRATCH_CHUNK_LEAST;
    return memory_alloc_16_object_writes(out, max, n, chunk + SCRATCH_CHUNK_HEADER + VECTOR_BLOCK_EXTRA);
}

/* At most two frees: the chunk (0x000B8DB0, from its header on), then the block the array
 * moved to. */
int memory_writes_scratch_array_destroy(GuestRange *out, int max)
{
    const ScratchArray *array = GUEST(const ScratchArray, g_ecx);
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA);
    const ScratchManager *manager = GUEST(const ScratchManager, manager_va);
    const ScratchManagerVtable *vtable = GUEST(const ScratchManagerVtable, manager->vtable);
    const int n = scratch_manager_ranges(out, max, 0, manager_va);
    const bool drops = scratch_bytes(array->block_count) != 0
                       && (array->block == manager->start || manager->start == 0);
    const uint32_t outgrown = (int32_t)array->capacity >= 0 ? array->data : 0;
    if (!drops && !outgrown)
        return n;
    if (vtable->release != VECTOR_FREE_VA || (drops && vtable->drop_chunk != SCRATCH_DROP_CHUNK_VA)
        || (drops && manager->start == 0))
        return -1;
    const uint32_t chunk = manager->start - SCRATCH_CHUNK_HEADER;
    if (drops && outgrown)
        return memory_free_two_writes(out, max, n, chunk, outgrown);
    return memory_free_writes(out, max, n, drops ? chunk : outgrown);
}

/* 0x000C49E0, 0x000C4A80: the same local array (scratch_array_construct, above) for elements of 48
 * bytes. */
#define SCRATCH48_HANDLER_VA 0x001AB888u
typedef struct { uint8_t unknown_0x00[0x30]; } ScratchElement48;

static uint32_t scratch48_bytes(uint32_t count)
{
    return (count * (uint32_t)sizeof(ScratchElement48) + 15u) & ~15u;
}

static void scratch48_array_construct(ScratchArray *array, uint32_t count)
{
    array->data = 0;
    array->count = 0;
    array->capacity = SCRATCH_BORROWED;
    array->data = scratch_take(scratch48_bytes(count));
    array->block = array->data;
    array->capacity = count | SCRATCH_BORROWED;
    array->block_count = count;
}

static void scratch48_array_destroy(const ScratchArray *array)
{
    scratch_give_back(array->block, scratch48_bytes(array->block_count));
    const uint32_t capacity = array->capacity;
    if ((int32_t)capacity < 0)
        return;
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA);
    const uint32_t vtable = GUEST(const ScratchManager, manager_va)->vtable;
    const uint32_t bytes = (capacity & ~SCRATCH_BORROWED) * (uint32_t)sizeof(ScratchElement48);
    const uint32_t args[3] = { array->data, bytes, VECTOR_TAG };
    guest_call(GUEST(const ScratchManagerVtable, vtable)->release, manager_va, vtable, 3, args);
}

/* The frame is that of the 8-byte pair but for the handler's address. thiscall, (count); ret 4;
 * eax = the array */
void memory_glue_scratch48_array_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, count = guest_arg(0);
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = SCRATCH48_HANDLER_VA;
    scratch48_array_construct(GUEST(ScratchArray, self), count);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* thiscall; a destructor, no caller reads a result */
void memory_glue_scratch48_array_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = SCRATCH48_HANDLER_VA;
    scratch48_array_destroy(GUEST(const ScratchArray, self));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

/* as memory_writes_scratch_array_construct, for the larger elements */
int memory_writes_scratch48_array_construct(GuestRange *out, int max)
{
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA), bytes = scratch48_bytes(guest_arg(0));
    const ScratchManager *manager = GUEST(const ScratchManager, manager_va);
    const ScratchManagerVtable *vtable = GUEST(const ScratchManagerVtable, manager->vtable);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(ScratchArray));
    n = scratch_manager_ranges(out, max, n, manager_va);
    if ((int32_t)bytes <= (int32_t)manager->left)
        return n;
    if (vtable->take_chunk != SCRATCH_TAKE_CHUNK_VA || vtable->allocate != VECTOR_ALLOC_VA)
        return -1;
    const uint32_t chunk = (int32_t)bytes > SCRATCH_CHUNK_LEAST ? bytes : SCRATCH_CHUNK_LEAST;
    return memory_alloc_16_object_writes(out, max, n, chunk + SCRATCH_CHUNK_HEADER + VECTOR_BLOCK_EXTRA);
}

/* as memory_writes_scratch_array_destroy: at most two frees, the chunk and then the block the
 * array moved to */
int memory_writes_scratch48_array_destroy(GuestRange *out, int max)
{
    const ScratchArray *array = GUEST(const ScratchArray, g_ecx);
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA);
    const ScratchManager *manager = GUEST(const ScratchManager, manager_va);
    const ScratchManagerVtable *vtable = GUEST(const ScratchManagerVtable, manager->vtable);
    const int n = scratch_manager_ranges(out, max, 0, manager_va);
    const bool drops = scratch48_bytes(array->block_count) != 0
                       && (array->block == manager->start || manager->start == 0);
    const uint32_t outgrown = (int32_t)array->capacity >= 0 ? array->data : 0;
    if (!drops && !outgrown)
        return n;
    if (vtable->release != VECTOR_FREE_VA || (drops && vtable->drop_chunk != SCRATCH_DROP_CHUNK_VA)
        || (drops && manager->start == 0))
        return -1;
    const uint32_t chunk = manager->start - SCRATCH_CHUNK_HEADER;
    if (drops && outgrown)
        return memory_free_two_writes(out, max, n, chunk, outgrown);
    return memory_free_writes(out, max, n, drops ? chunk : outgrown);
}

/* 0x000CB8E0, 0x000CB970: room for `add` more elements in a {count, capacity, block} vector of
 * 8-byte or 18-byte elements, as vector_ensure_capacity (0x00097600) does for words: five times
 * the capacity or what is needed, a new block, the elements copied, the old block freed. A failed
 * allocation gives block 0, whose first element is then passed over (as written: kept). */
typedef struct {
    int32_t  count;              /* +0x00 */
    int32_t  capacity;           /* +0x04 */
    uint32_t block;              /* +0x08 */
} CountedVector;
_Static_assert(offsetof(CountedVector, block) == 0x08, "CountedVector layout");
typedef struct { uint32_t word[2]; } VectorElement8;
typedef struct { uint16_t half[9]; } VectorElement18;
_Static_assert(sizeof(VectorElement18) == 18, "VectorElement18 size");

static bool counted_vector_grow(CountedVector *v, uint32_t add, uint32_t element)
{
    const uint32_t need = (uint32_t)v->count + add;
    if (v->capacity >= (int32_t)need)
        return false;
    const uint32_t capacity = vector_grown_capacity((uint32_t)v->capacity, need), bytes = capacity * element;
    const uint32_t block = guest_call(VECTOR_GROW_ALLOC_VA, need, bytes, 1, &bytes);
    for (int32_t i = 0; i < v->count; i++) {
        const uint32_t at = (uint32_t)i * element;
        if (block + at)
            memcpy(GUEST(uint8_t, block + at), GUEST(const uint8_t, v->block + at), element);
    }
    const uint32_t old = v->block;
    guest_call(VECTOR_GROW_FREE_VA, 0, 0, 1, &old);   /* cdecl: ecx is not an input */
    v->capacity = (int32_t)capacity;
    v->block = block;
    return true;
}

/* thiscall (add); ret 4; three saved registers; its caller reads no result */
void memory_glue_vector8_ensure_capacity(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    g_esp = entry - 0x0Cu;
    counted_vector_grow(GUEST(CountedVector, g_ecx), add, (uint32_t)sizeof(VectorElement8));
    g_esp = entry;
    guest_return(4);
}

/* The same with a local besides. The original counts the elements it copies in the argument's own
 * slot, which is left holding how many there were. */
void memory_glue_vector18_ensure_capacity(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    const CountedVector *v = GUEST(const CountedVector, g_ecx);
    g_esp = entry - 0x10u;
    const bool grew = counted_vector_grow(GUEST(CountedVector, g_ecx), add, (uint32_t)sizeof(VectorElement18));
    g_esp = entry;
    if (grew)
        GUEST_U32(entry + 4u) = v->count > 0 ? (uint32_t)v->count : 0u;
    guest_return(4);
}

/* The capacity and block words on every path; to grow, the free of the old block, the new one's
 * allocation and the elements copied into it, as memory_ensure_capacity_writes has them for
 * words, and -1 where that has it. */
static int counted_vector_grow_ranges(GuestRange *out, int max, uint32_t vector_va, uint32_t add, uint32_t element)
{
    const CountedVector *v = GUEST(const CountedVector, vector_va);
    const uint32_t need = (uint32_t)v->count + add;
    uint32_t user = 0;
    int n = add_write_range(out, max, 0, vector_va + (uint32_t)offsetof(CountedVector, capacity), 2 * sizeof(uint32_t));
    if (v->capacity >= (int32_t)need)
        return n;
    const uint32_t heap = context_stack()->current;
    if (!heap || heap_alloc_target() != HEAP_ALLOC_GROW_VA || heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    const Heap *h = GUEST(const Heap, heap);
    const uint32_t bytes = vector_grown_capacity((uint32_t)v->capacity, need) * element;
    n = memory_heap_free_writes_at(out, max, n, v->block);
    if (n < 0)
        return -1;
    n = memory_alloc_or_grow_writes(out, max, n, heap, bytes, 0x10u);
    if (n < 0)
        return -1;
    if (heap_alloc_user_ptr(h, bytes, 0x10u, &user))
        return v->count > 0 ? add_write_range(out, max, n, user, (uint32_t)v->count * element) : n;
    if (h->first_block)
        return -1;                       /* a second region: the block has no name yet */
    const Span8 *span = GUEST(const Span8, context_owner() + (uint32_t)offsetof(ContextStack, span_start));
    if (h->grow_span_0x98 == 0 || h->grow_span_0x98 > span->hi - span->lo)
        return -1;                       /* refused: the copy would go to the bottom of memory */
    return n;                            /* the first region is declared whole and holds the block */
}

int memory_writes_vector8_ensure_capacity(GuestRange *out, int max)
{
    return counted_vector_grow_ranges(out, max, g_ecx, guest_arg(0), (uint32_t)sizeof(VectorElement8));
}

int memory_writes_vector18_ensure_capacity(GuestRange *out, int max)
{
    const int n = counted_vector_grow_ranges(out, max, g_ecx, guest_arg(0), (uint32_t)sizeof(VectorElement18));
    return n < 0 ? -1 : add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* 0x0009DD20: the same for a queue of 20-byte messages, which have a vtable: each is constructed anew in the
 * new block and destroyed in the old one, both of which leave the vtable of a message's base. The new
 * block's address is also left in the argument's slot (kept). */
#define MESSAGE_BASE_VTABLE 0x00229C38u
typedef struct { uint32_t vtable, word[4]; } QueuedMessage;
_Static_assert(sizeof(QueuedMessage) == 20, "QueuedMessage size");

static void message_queue_ensure_capacity(CountedVector *v, uint32_t *argument)
{
    const uint32_t need = (uint32_t)v->count + *argument;
    if (v->capacity >= (int32_t)need)
        return;
    const uint32_t capacity = vector_grown_capacity((uint32_t)v->capacity, need);
    const uint32_t bytes = capacity * (uint32_t)sizeof(QueuedMessage);
    const uint32_t block = guest_call(VECTOR_GROW_ALLOC_VA, need, bytes, 1, &bytes);
    *argument = block;
    for (int32_t i = 0; i < v->count; i++) {
        const uint32_t at = (uint32_t)i * (uint32_t)sizeof(QueuedMessage);
        QueuedMessage *old = GUEST(QueuedMessage, v->block + at);
        if (block + at) {
            QueuedMessage *moved = GUEST(QueuedMessage, block + at);
            moved->vtable = MESSAGE_BASE_VTABLE;
            memcpy(moved->word, old->word, sizeof moved->word);
        }
        old->vtable = MESSAGE_BASE_VTABLE;
    }
    const uint32_t replaced = v->block;
    guest_call(VECTOR_GROW_FREE_VA, 0, 0, 1, &replaced);
    v->capacity = (int32_t)capacity;
    v->block = block;
}

/* thiscall (add); ret 4; four saved registers; its caller (0x0009E1A0) reads no result */
void memory_glue_message_queue_ensure_capacity(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    message_queue_ensure_capacity(GUEST(CountedVector, g_ecx), GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

int memory_writes_message_queue_ensure_capacity(GuestRange *out, int max)
{
    const CountedVector *v = GUEST(const CountedVector, g_ecx);
    int n = counted_vector_grow_ranges(out, max, g_ecx, guest_arg(0), (uint32_t)sizeof(QueuedMessage));
    if (v->capacity >= (int32_t)((uint32_t)v->count + guest_arg(0)))
        return n;
    for (int32_t i = 0; n >= 0 && i < v->count; i++)
        n = add_write_range(out, max, n, v->block + (uint32_t)i * (uint32_t)sizeof(QueuedMessage), sizeof(uint32_t));
    return n < 0 ? -1 : add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* 0x001298F0: destroy a collector of hits (vtable 0x00237538): give its array back to the
 * memory manager, unless the capacity's top bit says that the array is not its own, and leave
 * the object as its base class. */
#define HIT_COLLECTOR_VTABLE      0x00237538u
#define HIT_COLLECTOR_BASE_VTABLE 0x002370A0u
#define HIT_ARRAY_TAG             0x12u
#define HIT_CAPACITY_MASK         0x7FFFFFFFu
typedef struct { uint8_t unknown_0x00[0x30]; } CollectedHit;
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint8_t  unknown_0x04[0x0C];
    uint32_t hits;               /* +0x10  CollectedHit * */
    int32_t  count;              /* +0x14 */
    int32_t  capacity;           /* +0x18  negative: the array is not freed */
} HitCollector;
_Static_assert(sizeof(CollectedHit) == 0x30, "CollectedHit size");
_Static_assert(offsetof(HitCollector, hits) == 0x10, "HitCollector layout");
_Static_assert(offsetof(HitCollector, capacity) == 0x18, "HitCollector layout");

static void hit_collector_destroy(HitCollector *c)
{
    c->vtable = HIT_COLLECTOR_VTABLE;
    if (c->capacity >= 0) {
        const uint32_t manager = GUEST_U32(VECTOR_MGR_VA), vtable = GUEST_U32(manager);
        const uint32_t bytes = ((uint32_t)c->capacity & HIT_CAPACITY_MASK) * (uint32_t)sizeof(CollectedHit);
        const uint32_t args[3] = { c->hits, bytes, HIT_ARRAY_TAG };
        guest_call(GUEST(const MemoryManagerVtable, vtable)->release, manager, vtable, 3, args);
    }
    c->vtable = HIT_COLLECTOR_BASE_VTABLE;
}

/* thiscall; one saved register; plain ret; no result (eax is residue no caller reads) */
void memory_glue_hit_collector_destroy(void)
{
    uint32_t entry = g_esp;
    g_esp = entry - 4u;
    hit_collector_destroy(GUEST(HitCollector, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* The class word, and the free of the array when it is made (the manager's method is the
 * game's free, as memory_writes_shared_string_free says). */
int memory_writes_hit_collector_destroy(GuestRange *out, int max)
{
    const HitCollector *c = GUEST(const HitCollector, g_ecx);
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    if (c->capacity < 0)
        return n;
    if (GUEST(const MemoryManagerVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)))->release != VECTOR_FREE_VA)
        return -1;
    return memory_free_writes(out, max, n, c->hits);
}

/* 0x000B4863: join a free block of the system's heap (the Xbox library's, not the game's own
 * above) with the free blocks just before and after it, when the two together stay within the
 * largest size. Sizes are in units of 16 bytes. Each block taken in leaves its free list, whose
 * bit in the heap's map of small sizes goes out when the list is empty, and its size comes off
 * the heap's free total: the caller lists the whole again. `size` has the block's size on entry
 * and the whole's on return; `listed` says that the block itself is on a list too.
 *
 * A block marked as filled also has its filling looked through in the original, by the kernel's
 * RtlCompareMemoryUlong, and the answer is dropped: a read without effect, left out here. */
enum { SYSTEM_BLOCK_UNIT = 16, SYSTEM_SMALL_SIZES = 0x80, SYSTEM_SIZE_MOST = 0xFF00, SYSTEM_SEGMENTS = 64 };
enum { SYSTEM_BLOCK_BUSY = 0x01, SYSTEM_BLOCK_LAST = 0x10 };

typedef struct {
    uint32_t next, previous;     /* guest addresses of links */
} SystemFreeLink;
typedef struct {
    uint16_t       size;         /* +0x00 */
    uint16_t       previous_size;  /* +0x02  of the block before it; 0 for the first */
    uint8_t        segment;      /* +0x04 */
    uint8_t        flags;        /* +0x05 */
    uint8_t        unknown_0x06[2];
    SystemFreeLink link;         /* +0x08 */
} SystemHeapBlock;
_Static_assert(sizeof(SystemHeapBlock) == SYSTEM_BLOCK_UNIT, "SystemHeapBlock size");
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t last; } SystemHeapSegment;           /* +0x40  its last block */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t free_units;         /* +0x30 */
    uint8_t  unknown_0x34[0x2C];
    uint32_t segments[SYSTEM_SEGMENTS];          /* +0x60  SystemHeapSegment * */
    uint8_t  listed_sizes[SYSTEM_SMALL_SIZES / 8];  /* +0x160  a bit for each size with a list in use */
} SystemHeap;
_Static_assert(offsetof(SystemHeapSegment, last) == 0x40, "SystemHeapSegment layout");
_Static_assert(offsetof(SystemHeap, segments) == 0x60, "SystemHeap layout");
_Static_assert(offsetof(SystemHeap, listed_sizes) == 0x160, "SystemHeap layout");

static uint32_t system_block_before(uint32_t block_va)
{
    return block_va - (uint32_t)GUEST(const SystemHeapBlock, block_va)->previous_size * SYSTEM_BLOCK_UNIT;
}

/* Is there a free block at `other_va` that fits onto one of `size`? */
static bool system_block_joins(uint32_t other_va, uint32_t size)
{
    const SystemHeapBlock *other = GUEST(const SystemHeapBlock, other_va);
    return !(other->flags & SYSTEM_BLOCK_BUSY) && other->size + size <= SYSTEM_SIZE_MOST;
}

static void system_block_unlist(SystemHeap *heap, const SystemHeapBlock *block)
{
    const uint32_t next = block->link.next, previous = block->link.previous;
    GUEST(SystemFreeLink, previous)->next = next;
    GUEST(SystemFreeLink, next)->previous = previous;
    if (next == previous && block->size < SYSTEM_SMALL_SIZES)
        heap->listed_sizes[block->size / 8] ^= (uint8_t)(1u << (block->size % 8));
}

/* `first` now ends where the block after it did: the segment's last block, or not. */
static void system_block_take_end(SystemHeap *heap, uint32_t first_va, uint8_t flags)
{
    SystemHeapBlock *first = GUEST(SystemHeapBlock, first_va);
    first->flags = flags & SYSTEM_BLOCK_LAST;
    if (first->flags)
        GUEST(SystemHeapSegment, heap->segments[first->segment])->last = first_va;
}

static void system_block_set_size(uint32_t block_va, uint32_t size)
{
    SystemHeapBlock *block = GUEST(SystemHeapBlock, block_va);
    block->size = (uint16_t)size;
    if (!(block->flags & SYSTEM_BLOCK_LAST))
        GUEST(SystemHeapBlock, block_va + size * SYSTEM_BLOCK_UNIT)->previous_size = (uint16_t)size;
}

static uint32_t system_heap_join(SystemHeap *heap, uint32_t block_va, uint32_t *size, bool listed)
{
    const uint32_t before_va = system_block_before(block_va);
    const SystemHeapBlock *block = GUEST(const SystemHeapBlock, block_va);
    if (before_va != block_va && system_block_joins(before_va, *size)) {
        const SystemHeapBlock *before = GUEST(const SystemHeapBlock, before_va);
        if (listed) {
            system_block_unlist(heap, block);
            heap->free_units -= block->size;
        }
        listed = false;
        system_block_unlist(heap, before);
        system_block_take_end(heap, before_va, block->flags);
        *size += before->size;
        heap->free_units -= before->size;
        system_block_set_size(before_va, *size);
        block_va = before_va;
        block = before;
    }
    const uint32_t after_va = block_va + *size * SYSTEM_BLOCK_UNIT;
    if ((block->flags & SYSTEM_BLOCK_LAST) || !system_block_joins(after_va, *size))
        return block_va;
    const SystemHeapBlock *after = GUEST(const SystemHeapBlock, after_va);
    if (listed) {
        system_block_unlist(heap, block);
        heap->free_units -= block->size;
    }
    system_block_take_end(heap, block_va, after->flags);
    system_block_unlist(heap, after);
    *size += after->size;
    heap->free_units -= after->size;
    system_block_set_size(block_va, *size);
    return block_va;
}

/* stdcall (heap, block, size *, listed: a byte); ret 0x10; eax = the block that has it all. The
 * original clears the last argument's byte once the block is off its list for the one before. */
void memory_glue_system_heap_join(void)
{
    const uint32_t block = guest_arg(1);
    uint8_t *listed = GUEST(uint8_t, g_esp + 16u);
    const bool was_listed = *listed != 0;
    g_eax = system_heap_join(GUEST(SystemHeap, guest_arg(0)), block, GUEST(uint32_t, guest_arg(2)), was_listed);
    if (g_eax != block)
        *listed = 0;
    guest_return(16);
}

/* taking a block off its list: its two neighbours' links and the byte with its size's bit */
static int system_unlist_ranges(GuestRange *out, int max, int n, uint32_t heap_va, uint32_t block_va)
{
    const SystemHeapBlock *block = GUEST(const SystemHeapBlock, block_va);
    n = add_write_range(out, max, n, block->link.previous + (uint32_t)offsetof(SystemFreeLink, next), sizeof(uint32_t));
    n = add_write_range(out, max, n, block->link.next + (uint32_t)offsetof(SystemFreeLink, previous), sizeof(uint32_t));
    if (block->size >= SYSTEM_SMALL_SIZES)
        return n;
    return add_write_range(out, max, n, heap_va + (uint32_t)offsetof(SystemHeap, listed_sizes) + block->size / 8u, 1);
}

/* the joined block's own header, and the end: the block after it or its segment's last block */
static int system_joined_ranges(GuestRange *out, int max, int n, const SystemHeap *heap, uint32_t first_va,
                                uint32_t size, uint8_t end_flags)
{
    const uint32_t links = (uint32_t)offsetof(SystemHeapBlock, link);
    const uint32_t segment = heap->segments[GUEST(const SystemHeapBlock, first_va)->segment];
    n = add_write_range(out, max, n, first_va, links);
    if (end_flags & SYSTEM_BLOCK_LAST)
        return add_write_range(out, max, n, segment + (uint32_t)offsetof(SystemHeapSegment, last), sizeof(uint32_t));
    return add_write_range(out, max, n, first_va + size * SYSTEM_BLOCK_UNIT, links);
}

/* Which blocks join is told from the state on entry, as the routine does. Taking one off a list
 * can make a neighbour of the next one's neighbour, but only among those named here. */
int memory_writes_system_heap_join(GuestRange *out, int max)
{
    const uint32_t heap_va = guest_arg(0), before_va = system_block_before(guest_arg(1));
    const SystemHeap *heap = GUEST(const SystemHeap, heap_va);
    uint32_t block_va = guest_arg(1), size = GUEST_U32(guest_arg(2));
    const uint8_t flags = GUEST(const SystemHeapBlock, block_va)->flags;
    int n = add_write_range(out, max, 0, guest_arg(2), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_esp + 16u, 1);
    n = add_write_range(out, max, n, heap_va + (uint32_t)offsetof(SystemHeap, free_units), sizeof(uint32_t));
    if (*GUEST(const uint8_t, g_esp + 16u))
        n = system_unlist_ranges(out, max, n, heap_va, block_va);
    if (before_va != block_va && system_block_joins(before_va, size)) {
        n = system_unlist_ranges(out, max, n, heap_va, before_va);
        size += GUEST(const SystemHeapBlock, before_va)->size;
        n = system_joined_ranges(out, max, n, heap, before_va, size, flags);
        block_va = before_va;
    }
    const uint32_t after_va = block_va + size * SYSTEM_BLOCK_UNIT;
    if ((flags & SYSTEM_BLOCK_LAST) || !system_block_joins(after_va, size))
        return n;
    const SystemHeapBlock *after = GUEST(const SystemHeapBlock, after_va);
    n = system_unlist_ranges(out, max, n, heap_va, after_va);
    return system_joined_ranges(out, max, n, heap, block_va, size + after->size, after->flags);
}

/* 0x00063B40: make room for `add` more elements in a vector of 12-byte elements, as
 * vector_ensure_capacity (above) does for words: the same growth, the same element by element
 * copy that skips the stores when the allocation failed, and the old block freed at the end.
 * `moved` is left with the number of elements copied when the vector grows (kept). */
typedef struct { uint32_t word[3]; } VectorTriple;
typedef struct { int32_t count, capacity; uint32_t block; } TripleVector;               /* VectorTriple[] */
_Static_assert(sizeof(VectorTriple) == 12, "VectorTriple size");
_Static_assert(offsetof(TripleVector, block) == 8, "TripleVector layout");

static void triple_vector_copy(const TripleVector *v, uint32_t to, int32_t *moved)
{
    *moved = 0;
    for (uint32_t at = to; *moved < v->count; at += (uint32_t)sizeof(VectorTriple)) {
        if (at)
            *GUEST(VectorTriple, at) = GUEST(const VectorTriple, v->block)[*moved];
        ++*moved;
    }
}

static void triple_vector_ensure_capacity(TripleVector *v, uint32_t add, int32_t *moved)
{
    const uint32_t need = (uint32_t)v->count + add;
    if (v->capacity >= (int32_t)need)
        return;
    const uint32_t capacity = vector_grown_capacity((uint32_t)v->capacity, need);
    const uint32_t bytes = capacity * (uint32_t)sizeof(VectorTriple);
    const uint32_t block = guest_call(VECTOR_GROW_ALLOC_VA, need, bytes, 1, &bytes);
    triple_vector_copy(v, block, moved);
    const uint32_t old = v->block;
    guest_call(VECTOR_GROW_FREE_VA, old, (uint32_t)*moved * (uint32_t)sizeof(VectorTriple), 1, &old);
    v->capacity = (int32_t)capacity;
    v->block = block;
}

/* thiscall, one argument, ret 4; a local and three saved registers; the argument's slot counts the
 * elements copied; the one caller (0x00064270) reads no result */
void memory_glue_triple_vector_ensure_capacity(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    g_esp = entry - 0x10u;
    triple_vector_ensure_capacity(GUEST(TripleVector, g_ecx), add, GUEST(int32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* As memory_ensure_capacity_writes for 12-byte elements: the vector and the argument's slot on
 * every path; for a vector that grows the free of the old block, the allocation and the elements
 * copied into it. -1 when the allocator is not the known one, when the block cannot be named
 * from here, or when the heap could not grow (the copy would land at the bottom of memory). */
int memory_writes_triple_vector_ensure_capacity(GuestRange *out, int max)
{
    const TripleVector *v = GUEST(const TripleVector, g_ecx);
    const uint32_t need = (uint32_t)v->count + guest_arg(0), heap = context_stack()->current;
    if (v->capacity >= (int32_t)need) {
        const int n = add_write_range(out, max, 0, g_ecx, sizeof(TripleVector));
        return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    }
    if (heap_alloc_target() != HEAP_ALLOC_GROW_VA || heap_dealloc_target() != HEAP_FREE_VA || heap == 0)
        return -1;
    const Heap *h = GUEST(const Heap, heap);
    const uint32_t bytes = vector_grown_capacity((uint32_t)v->capacity, need) * (uint32_t)sizeof(VectorTriple);
    uint32_t user;
    int n = memory_heap_free_writes(out, max, v->block);
    n = n < 0 ? -1 : memory_alloc_or_grow_writes(out, max, n, heap, bytes, 0x10u);
    if (n < 0)
        return -1;
    if (heap_alloc_user_ptr(h, bytes, 0x10u, &user)) {
        if (v->count > 0)
            n = add_write_range(out, max, n, user, (uint32_t)v->count * (uint32_t)sizeof(VectorTriple));
    } else {
        const Span8 *left = GUEST(const Span8, context_owner() + (uint32_t)offsetof(ContextStack, span_start));
        if (h->first_block || h->grow_span_0x98 == 0 || h->grow_span_0x98 > left->hi - left->lo)
            return -1;
    }
    n = add_write_range(out, max, n, g_ecx, sizeof(TripleVector));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* ---- room in the middle of a vector ----
 * 0x000CBDC0, 0x000CBE80: open a gap at `at` in a vector of 8-byte or 18-byte elements, as wide
 * as `past` is beyond `at`, moving what follows up from the last. The callers fill the gap. When
 * fewer elements follow than the gap is wide, as many are moved as the gap is wide all the same,
 * so some from below `at` too (kept). */
#define VECTOR8_RESERVE_VA  0x000CB8E0u      /* thiscall (add) */
#define VECTOR18_RESERVE_VA 0x000CB970u
typedef struct { uint32_t past, at; } GapSlots;              /* the arguments, reused below */
typedef struct {
    int32_t added;               /* how wide the gap is */
    int32_t outside, inside;     /* how many moved past the old end, and how many more */
} GapSizes;

static GapSizes counted_gap_sizes(const CountedVector *v, uint32_t past, uint32_t at, uint32_t element)
{
    const int32_t each = (int32_t)element;
    const int32_t added = (int32_t)(past - at) / each;
    const int32_t after = (int32_t)((uint32_t)v->count * element - at + v->block) / each;
    const int32_t inside = after > 0 ? after - added : 0;
    return (GapSizes){ added, after > 0 ? after - inside : 0, inside };
}

static GapSizes vector_gap_open(uint32_t vector_va, const GapSlots *slots, uint32_t element, uint32_t reserve_va)
{
    CountedVector *v = GUEST(CountedVector, vector_va);
    const GapSizes gap = counted_gap_sizes(v, slots->past, slots->at, element);
    const uint32_t up = (uint32_t)gap.added * element, added = (uint32_t)gap.added;
    uint32_t from;

    guest_thiscall(reserve_va, vector_va, 1, &added);
    from = (uint32_t)(v->count - 1) * element;
    for (int32_t i = 0; i < gap.outside; i++, from -= element)
        if (v->block + from + up)
            memmove(GUEST(uint8_t, v->block + from + up), GUEST(const uint8_t, v->block + from), element);
    for (int32_t i = 0; i < gap.inside; i++, from -= element)
        memmove(GUEST(uint8_t, v->block + from + up), GUEST(const uint8_t, v->block + from), element);
    v->count += gap.added;
    return gap;
}

/* The original counts in its arguments' slots, and leaves there: how many were moved within the
 * old end, and 0 once any was moved past it. */
static void vector8_gap_open(uint32_t vector_va, GapSlots *slots)
{
    const GapSizes gap = vector_gap_open(vector_va, slots, (uint32_t)sizeof(VectorElement8), VECTOR8_RESERVE_VA);
    slots->past = (uint32_t)gap.inside;
    if (gap.outside > 0)
        slots->at = 0;
}

/* The same, but that the first is counted down to 0 and the second is how far into the block the
 * first of the elements not moved past the end is. */
static void vector18_gap_open(uint32_t vector_va, GapSlots *slots)
{
    const uint32_t last = (uint32_t)GUEST(const CountedVector, vector_va)->count - 1u;
    const GapSizes gap = vector_gap_open(vector_va, slots, (uint32_t)sizeof(VectorElement18), VECTOR18_RESERVE_VA);
    slots->past = gap.inside > 0 ? 0u : (uint32_t)gap.inside;
    if (gap.outside > 0)
        slots->at = (last - (uint32_t)gap.outside) * (uint32_t)sizeof(VectorElement18);
}

/* both: thiscall (past, at); ret 8; their one caller (0x000CC180) uses no result */
void memory_glue_vector8_gap_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    vector8_gap_open(g_ecx, GUEST(GapSlots, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

void memory_glue_vector18_gap_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    vector18_gap_open(g_ecx, GUEST(GapSlots, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

/* What making room writes, the count, the two argument slots, and the elements where they are
 * moved to: in the vector's block, or in the new one, whose place first fit names. */
static int vector_gap_ranges(GuestRange *out, int max, uint32_t element)
{
    const CountedVector *v = GUEST(const CountedVector, g_ecx);
    const GapSizes gap = counted_gap_sizes(v, guest_arg(0), guest_arg(1), element);
    const int32_t moved = (gap.outside > 0 ? gap.outside : 0) + (gap.inside > 0 ? gap.inside : 0);
    const uint32_t need = (uint32_t)(v->count + gap.added);
    uint32_t block = v->block;
    int n = gap.added < 0 ? -1 : counted_vector_grow_ranges(out, max, g_ecx, (uint32_t)gap.added, element);

    if (n < 0)
        return -1;
    n = add_write_range(out, max, n, g_ecx, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(GapSlots));
    if (moved == 0)
        return n;
    if (v->capacity < (int32_t)need
        && !heap_alloc_user_ptr(GUEST(const Heap, context_stack()->current),
                                vector_grown_capacity((uint32_t)v->capacity, need) * element, 0x10u, &block))
        return n;                        /* the heap's first region, declared whole */
    return add_write_range(out, max, n, block + (need - (uint32_t)moved) * element, (uint32_t)moved * element);
}

int memory_writes_vector8_gap_open(GuestRange *out, int max)
{
    return vector_gap_ranges(out, max, (uint32_t)sizeof(VectorElement8));
}

int memory_writes_vector18_gap_open(GuestRange *out, int max)
{
    return vector_gap_ranges(out, max, (uint32_t)sizeof(VectorElement18));
}

/* 0x000CBFB0: the same for 16-bit values. The original halves the distances with shifts, which for its
 * even distances is the division above. It leaves in the first argument's slot how many were moved within
 * the old end; the second is not touched. */
#define VECTOR2_RESERVE_VA  0x000CBA30u      /* thiscall (add) */

static void vector2_gap_open(uint32_t vector_va, GapSlots *slots)
{
    const GapSizes gap = vector_gap_open(vector_va, slots, (uint32_t)sizeof(uint16_t), VECTOR2_RESERVE_VA);
    slots->past = (uint32_t)gap.inside;
}

/* thiscall (past, at); ret 8; four saved registers; the one caller (0x000CC180) uses no result */
void memory_glue_vector2_gap_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    vector2_gap_open(g_ecx, GUEST(GapSlots, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

int memory_writes_vector2_gap_open(GuestRange *out, int max)
{
    return vector_gap_ranges(out, max, (uint32_t)sizeof(uint16_t));
}

/* 0x000CC180 (from 0x000CC780): give a sampler's output block (0x000CBAB0 arms it again before each frame)
 * one entry in each of its three arrays for every one of the three counts of its source: the arrays are
 * emptied, then grow entry by entry, all marks 1 but the fourth of the first kind. */
#define SAMPLER_BLOCK_REARM_VA 0x000CBAB0u    /* thiscall () */
#define SAMPLER_GAP8_VA        0x000CBDC0u    /* thiscall (past, at) */
#define SAMPLER_GAP18_VA       0x000CBE80u
#define SAMPLER_GAP2_VA        0x000CBFB0u
typedef struct {
    uint8_t unknown_0x00[8];
    int32_t entries8;            /* +0x08 */
    uint8_t unknown_0x0C[4];
    int32_t records18;           /* +0x10 */
    uint8_t unknown_0x14[4];
    int32_t values16;            /* +0x18 */
} SamplerCounts;
typedef struct { uint16_t mark[4]; } SamplerEntry8;
typedef struct { uint16_t mark[9]; } SamplerEntry18;
_Static_assert(offsetof(SamplerCounts, values16) == 0x18, "SamplerCounts layout");
_Static_assert(sizeof(SamplerEntry18) == 18, "SamplerEntry18 size");

static void sampler_array_empty(uint32_t array_va, uint32_t element, uint32_t erase_va)
{
    const GrowableArray *a = GUEST(const GrowableArray, array_va);
    const uint32_t first_and_last[2] = { a->data, a->data + a->count * element };
    guest_thiscall(erase_va, array_va, 2, first_and_last);
}

/* one more place at the end; returns its address */
static uint32_t sampler_array_extend(uint32_t array_va, uint32_t element, uint32_t gap_va)
{
    const GrowableArray *a = GUEST(const GrowableArray, array_va);
    const uint32_t number = a->count, at = a->data + number * element;
    const uint32_t past_and_at[2] = { at + element, at };
    guest_thiscall(gap_va, array_va, 2, past_and_at);
    return a->data + number * element;
}

static void sampler_block_resize(uint32_t block_va, const SamplerCounts *counts)
{
    static const SamplerEntry8 k_entry = { { 1, 1, 1, 0 } };
    static const SamplerEntry18 k_record = { { 1, 1, 1, 1, 1, 1, 1, 1, 1 } };
    const uint32_t entries8 = block_va + (uint32_t)offsetof(ThreeArrays, entries8);
    const uint32_t records18 = block_va + (uint32_t)offsetof(ThreeArrays, records18);
    const uint32_t values16 = block_va + (uint32_t)offsetof(ThreeArrays, values16);

    sampler_array_empty(entries8, (uint32_t)sizeof(SamplerEntry8), QWORD_ARRAY_ERASE_VA);
    for (int32_t i = 0; i < counts->entries8; i++) {
        const uint32_t at = sampler_array_extend(entries8, (uint32_t)sizeof(SamplerEntry8), SAMPLER_GAP8_VA);
        if (at)
            *GUEST(SamplerEntry8, at) = k_entry;
    }
    sampler_array_empty(records18, (uint32_t)sizeof(SamplerEntry18), RECORD18_ERASE_VA);
    for (int32_t i = 0; i < counts->records18; i++) {
        const uint32_t at = sampler_array_extend(records18, (uint32_t)sizeof(SamplerEntry18), SAMPLER_GAP18_VA);
        if (at)
            *GUEST(SamplerEntry18, at) = k_record;
    }
    GUEST(GrowableArray, values16)->count = 0;       /* its erase is inline; nothing lies behind to move down */
    for (int32_t i = 0; i < counts->values16; i++) {
        const uint32_t at = sampler_array_extend(values16, (uint32_t)sizeof(uint16_t), SAMPLER_GAP2_VA);
        if (at)
            *GUEST(uint16_t, at) = 1;
    }
    guest_thiscall(SAMPLER_BLOCK_REARM_VA, block_va, 0, NULL);
}

/* thiscall (counts); ret 4; seven words of its own and four saved registers; the caller reads no result */
void memory_glue_sampler_block_resize(void)
{
    const uint32_t entry = g_esp, counts = guest_arg(0);
    g_esp = entry - 0x2Cu;
    sampler_block_resize(g_ecx, GUEST(const SamplerCounts, counts));
    g_esp = entry;
    guest_return(4);
}

/* the arrays may move to new blocks several times over */
int memory_writes_decline_sampler_block_resize(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x0010F960: the same for 48-byte elements. The first argument's slot is left holding how many were moved
 * within the old end, the second how wide the gap is. */
#define VECTOR48_RESERVE_VA 0x0010F5A0u      /* thiscall (add); not readable yet: it grows as the others do */
typedef struct { uint32_t word[12]; } VectorElement48;
_Static_assert(sizeof(VectorElement48) == 0x30, "VectorElement48 size");

static void vector48_gap_open(uint32_t vector_va, GapSlots *slots)
{
    const GapSizes gap = vector_gap_open(vector_va, slots, (uint32_t)sizeof(VectorElement48), VECTOR48_RESERVE_VA);
    slots->past = (uint32_t)gap.inside;
    slots->at = (uint32_t)gap.added;
}

/* thiscall (past, at); ret 8; three locals and four saved registers; no caller uses a result */
void memory_glue_vector48_gap_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x1Cu;
    vector48_gap_open(g_ecx, GUEST(GapSlots, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

int memory_writes_vector48_gap_open(GuestRange *out, int max)
{
    return vector_gap_ranges(out, max, (uint32_t)sizeof(VectorElement48));
}

/* 0x000E6D90 (in the vtable at 0x0023485C): give back everything a resource has loaded: its parts
 * (0x000E6B90), then the pair of blocks it may have besides, each marked as not loaded with where
 * it came from. */
#define PARTS_UNLOAD_VA 0x000E6B90u          /* thiscall () */
typedef struct {
    uint8_t  unknown_0x00[0x4C];
    uint32_t parts;              /* +0x4C */
    int32_t  part_count;         /* +0x50 */
    uint32_t pair;               /* +0x54  uint32_t[2]: LoadedBlock *, or 0 */
} PairedResource;
_Static_assert(offsetof(PairedResource, pair) == 0x54, "PairedResource layout");

static void resource_unload(uint32_t resource_va)
{
    PairedResource *resource = GUEST(PairedResource, resource_va);
    if (resource->parts)
        guest_thiscall(PARTS_UNLOAD_VA, resource_va, 0, NULL);
    if (!resource->pair)
        return;
    part_block_unload(&GUEST(uint32_t, resource->pair)[0]);
    part_block_unload(&GUEST(uint32_t, resource->pair)[1]);
    resource->pair = 0;
}

/* thiscall, no arguments; plain ret; no result (whatever the last free leaves) */
void memory_glue_resource_unload(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    resource_unload(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* every free worked out in turn on one sketch, as memory_writes_resource_parts_unload has it */
int memory_writes_resource_unload(GuestRange *out, int max)
{
    const PairedResource *resource = GUEST(const PairedResource, g_ecx);
    const uint32_t *pair = GUEST(const uint32_t, resource->pair);
    const int32_t part_count = resource->parts && resource->part_count > 0 ? resource->part_count : 0;
    HeapSketch s = { .count = 0 };
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PairedResource, parts), 3 * sizeof(uint32_t));

    if (part_count == 0 && !resource->pair)
        return n;
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    for (int32_t i = 0; i < part_count; i++) {
        const ResourcePart *part = &GUEST(const ResourcePart, resource->parts)[i];
        if (!sketch_free_next(&s, part->first) || !sketch_free_next(&s, part->third)
            || !sketch_free_next(&s, part->optional))
            return -1;
    }
    if (part_count)
        n = add_write_range(out, max, n, resource->parts, (uint32_t)part_count * (uint32_t)sizeof(ResourcePart));
    if (resource->pair) {
        if (!sketch_free_next(&s, pair[0]) || !sketch_free_next(&s, pair[1]))
            return -1;
        n = add_write_range(out, max, n, resource->pair, 2 * sizeof(uint32_t));
    }
    return sketch_ranges(out, max, n, &s);
}

/* 0x000F8250: unpack a run of bytes. The packed data is a bit stream, least bit first: 16 bits, how
 * many bytes come out; then runs, each a bit that says which kind:
 *     1: 5 bits, the length less 4, and 15 bits, how far into a dictionary the bytes are
 *     0: 5 bits, the length less 1, and the bytes themselves
 * Returns how many bytes came out, which may be more than it said (a run is never cut for that,
 * only for the room), or -2 when there is no room for them; -1, too long, cannot happen (kept). */
#define BIT_STREAM_READ_VA       0x000F8110u /* thiscall (bits) */
#define BIT_STREAM_READ_BYTES_VA 0x000F8160u /* thiscall (out, count) */
#define UNPACK_COPY_VA           0x000D5200u /* registers: out, from; (count) */
enum { UNPACK_SIZE_BITS = 16, UNPACK_LENGTH_BITS = 5, UNPACK_PLACE_BITS = 15,
       UNPACK_LEAST_COPY = 4, UNPACK_LEAST_PLAIN = 1, UNPACK_LONGEST = 35 };
typedef struct { uint32_t out; int32_t room; } UnpackSlots;  /* the arguments, moved on as it goes */

static int32_t runs_unpack(uint32_t dictionary, uint32_t stream_va, UnpackSlots *to)
{
    const uint32_t size_bits = UNPACK_SIZE_BITS;
    const int32_t size = (int32_t)guest_thiscall(BIT_STREAM_READ_VA, stream_va, 1, &size_bits);
    BitStream *stream = GUEST(BitStream, stream_va);
    int32_t done = 0;

    if (size > 0xFFFF)
        return -1;
    if (size > to->room)
        return -2;
    while (done < size && to->room > 0) {
        const bool copied = bitstream_read(stream, 1) != 0;
        const int32_t length = (int32_t)bitstream_read(stream, UNPACK_LENGTH_BITS)
            + (copied ? UNPACK_LEAST_COPY : UNPACK_LEAST_PLAIN);
        const uint32_t count = (uint32_t)(length <= to->room ? length : to->room);
        if (copied) {
            guest_call(UNPACK_COPY_VA, to->out, dictionary + bitstream_read(stream, UNPACK_PLACE_BITS), 1, &count);
        } else {
            const uint32_t plain[2] = { to->out, count };
            guest_thiscall(BIT_STREAM_READ_BYTES_VA, stream_va, 2, plain);
        }
        to->out += (uint32_t)length;
        done += length;
        to->room -= length;
    }
    return done;
}

/* registers: the dictionary, the packed bytes; stack (out, room); ret 8. The stream is a local
 * under the return address. */
void memory_glue_runs_unpack(void)
{
    const uint32_t entry = g_esp, stream_va = entry - (uint32_t)sizeof(BitStream);
    *GUEST(BitStream, stream_va) = (BitStream){ .byte = g_edx, .mask = 1 };
    g_esp = entry - 0x24u;
    g_eax = (uint32_t)runs_unpack(g_ecx, stream_va, GUEST(UnpackSlots, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

/* the two arguments, and the bytes: never past the room, nor past the size and one run more */
int memory_writes_runs_unpack(GuestRange *out, int max)
{
    const uint8_t *packed = GUEST(const uint8_t, g_edx);
    const int32_t size = packed[0] | packed[1] << 8, room = (int32_t)guest_arg(1);
    const int32_t most = size + UNPACK_LONGEST - 1;
    const int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(UnpackSlots));
    if (size == 0 || size > room)
        return n;
    return add_write_range(out, max, n, guest_arg(0), (uint32_t)(most < room ? most : room));
}

/* 0x000F83D0: how many bytes the text with this id takes, its end included, in the table of texts now in
 * use, or -1 when there is no such text or table. The table is looked up by name the first time.
 * A text is a count of 16 bits and its characters. When the table also has a dictionary, the texts are
 * packed with it and the count is the first 16 bits of a bit stream (as 0x000F8250 reads it): a count of
 * bytes when the dictionary holds 16-bit characters (the high bytes of its first two are 0), else of characters. */
#define TEXT_TABLE_LOAD_VA   0x000F81E0u     /* () -> whether the table named at 0x00285D18 was found */
#define TEXT_TABLE_NAME_VA   0x00285D18u
#define TEXT_TABLE_GLOBAL_VA 0x00285D1Cu
#define TEXT_TABLE_FIND_VA   0x0019E6E0u     /* thiscall (KeyValuePair * out, key by address) */
#define TEXT_DICTIONARY_KEY_VA 0x00235088u   /* the key the dictionary is under */
#define TEXT_NOT_FOUND       0xA00FA00Fu
enum { TEXT_CHARACTER_BYTES = 2, TEXT_COUNT_BITS = 16 };
typedef struct { uint16_t count; uint8_t packed[]; } StoredText;             /* +0x02 */
typedef struct { uint16_t unknown_0x00; uint8_t bytes[]; } StoredDictionary; /* +0x02 */
typedef struct { uint32_t key; union { uint32_t found; BitStream stream; } scratch; } TextFrame;   /* the original's locals */

static uint32_t text_table_find(uint32_t table, uint32_t key_va, uint32_t frame_va)
{
    const uint32_t args[2] = { frame_va + (uint32_t)offsetof(TextFrame, scratch), key_va };
    guest_thiscall(TEXT_TABLE_FIND_VA, table, 2, args);
    return GUEST(const TextFrame, frame_va)->scratch.found;
}

static int32_t text_stored_bytes(uint32_t text_id, uint32_t frame_va)
{
    TextFrame *f = GUEST(TextFrame, frame_va);
    const uint32_t bits = TEXT_COUNT_BITS, stream_va = frame_va + (uint32_t)offsetof(TextFrame, scratch);
    uint32_t table = GUEST_U32(TEXT_TABLE_GLOBAL_VA);

    f->key = text_id;
    if (!table) {
        if (!GUEST_U32(TEXT_TABLE_NAME_VA) || !(guest_thiscall(TEXT_TABLE_LOAD_VA, text_id, 0, NULL) & 0xFFu))
            return -1;
        table = GUEST_U32(TEXT_TABLE_GLOBAL_VA);
    }
    const uint32_t entry = text_table_find(table, frame_va + (uint32_t)offsetof(TextFrame, key), frame_va);
    if (entry == TEXT_NOT_FOUND)
        return -1;
    const uint32_t dictionary_entry = text_table_find(table, TEXT_DICTIONARY_KEY_VA, frame_va);
    const uint32_t text = GUEST(const KeyValuePair, entry)->value;
    const uint32_t dictionary_va = dictionary_entry == TEXT_NOT_FOUND ? 0
        : GUEST(const KeyValuePair, dictionary_entry)->value + (uint32_t)offsetof(StoredDictionary, bytes);
    if (!dictionary_va)
        return GUEST(const StoredText, text)->count * TEXT_CHARACTER_BYTES + TEXT_CHARACTER_BYTES;

    const uint8_t *dictionary = GUEST(const uint8_t, dictionary_va);
    const bool wide = !dictionary[1] && !dictionary[3];
    f->scratch.stream.byte = text + (uint32_t)offsetof(StoredText, packed);
    f->scratch.stream.mask = 1;
    const int32_t count = (int32_t)guest_thiscall(BIT_STREAM_READ_VA, stream_va, 1, &bits);
    return wide ? count + TEXT_CHARACTER_BYTES : count * TEXT_CHARACTER_BYTES + TEXT_CHARACTER_BYTES;
}

/* the text's id in ecx, no stack arguments; plain ret; the size in bytes */
void memory_glue_text_stored_bytes(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    g_eax = (uint32_t)text_stored_bytes(g_ecx, entry - (uint32_t)sizeof(TextFrame));
    g_esp = entry;
    guest_return(0);
}

/* 0x000F81E0 keeps the table it finds; its finds (0x000DB1E0, 0x000DB500) write only their argument slots */
int memory_writes_text_stored_bytes(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, TEXT_TABLE_GLOBAL_VA, sizeof(uint32_t));
}

/* 0x001013E0: put the text with this id into `out`, at most `room` characters with the 0 at the end, and give
 * its length. Where the text has {1} to {9} the script's value with that number goes in, counted from
 * `first_value` on the front end's stack: a string, or after a '#' the text of that name (0x00101340). A value
 * that is no string leaves nothing, and any other character in braces "[INVALID INDEX]". When the table has no
 * such text, `fallback` is used as it stands. A text that fills all the room loses its last character (kept). */
#define TEXT_STORED_BYTES_VA  0x000F83D0u    /* id in ecx -> bytes with the end, 0, or -1 */
#define TEXT_UNPACK_VA        0x000F84A0u    /* registers: id, out; (bytes) */
#define TEXT_WIDEN_VA         0x00101300u    /* registers: string, out; (room) -> length */
#define TEXT_BY_NAME_VA       0x00101340u    /* the same for the text a name stands for */
#define TEXT_SCRIPT_STATE_VA  0x000FBCB0u    /* () -> the front end's script state */
#define TEXT_VALUE_IS_STRING_VA 0x00139410u  /* thiscall (index) -> al */
#define TEXT_VALUE_STRING_VA  0x00139520u    /* thiscall (index) */
#define TEXT_INVALID_INDEX_VA 0x002354DCu    /* "[INVALID INDEX]" */
enum { TEXT_VALUES = 9, TEXT_PLACE_CHARACTERS = 3 };

static uint32_t text_script_ask(uint32_t va, int32_t index)
{
    const uint32_t state = guest_thiscall(TEXT_SCRIPT_STATE_VA, 0, 0, NULL), argument = (uint32_t)index;
    return guest_thiscall(va, state, 1, &argument);
}
static int32_t text_put(uint32_t va, uint32_t string, uint32_t out_va, int32_t length, int32_t room)
{
    const uint32_t left = (uint32_t)(room - length);
    return (int32_t)guest_call(va, string, out_va + (uint32_t)length * (uint32_t)sizeof(uint16_t), 1, &left);
}
/* what stands for {character}; returns how many characters it put */
static int32_t text_put_value(uint16_t character, int32_t first_value, uint32_t out_va, int32_t length, int32_t room)
{
    const int32_t number = (int32_t)character - '1';
    if (number < 0 || number >= TEXT_VALUES)
        return text_put(TEXT_WIDEN_VA, TEXT_INVALID_INDEX_VA, out_va, length, room);
    if (!(uint8_t)text_script_ask(TEXT_VALUE_IS_STRING_VA, number + first_value))
        return 0;
    const uint32_t string = text_script_ask(TEXT_VALUE_STRING_VA, number + first_value);
    if (*GUEST(const char, string) == '#')
        return text_put(TEXT_BY_NAME_VA, string + 1u, out_va, length, room);
    return text_put(TEXT_WIDEN_VA, string, out_va, length, room);
}

static int32_t text_with_values(uint32_t text_id, int32_t first_value, uint32_t out_va, int32_t room, uint32_t fallback)
{
    uint16_t *out = GUEST(uint16_t, out_va);
    const uint32_t bytes = guest_thiscall(TEXT_STORED_BYTES_VA, text_id, 0, NULL);
    if (!bytes) {
        out[0] = 0;
        return 0;
    }
    if ((int32_t)bytes < 0)
        return text_put(TEXT_WIDEN_VA, fallback, out_va, 0, room);

    const uint32_t text_va = guest_stack_alloc((bytes + 3u) & ~3u);
    guest_call(TEXT_UNPACK_VA, text_id, text_va, 1, &bytes);
    int32_t length = 0;
    for (const uint16_t *c = GUEST(const uint16_t, text_va); *c && length < room;) {
        if (c[0] == '{' && c[1] && c[2] == '}') {
            length += text_put_value(c[1], first_value, out_va, length, room);
            c += TEXT_PLACE_CHARACTERS;
        } else {
            out[length++] = *c++;
        }
    }
    if (length == room)
        length--;
    out[length] = 0;
    return length;
}

/* text id in ecx, first value in edx, stack: out, room, fallback; ret 0xC; the frame pointer, two locals and
 * three saved registers, then the text. The result is the length. A number among the values is made a string
 * by the interpreter, which allocates: memory_writes_decline. */
void memory_glue_text_with_values(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), fallback = guest_arg(2);
    const int32_t room = (int32_t)guest_arg(1);
    g_esp = entry - 0x18u;
    g_eax = (uint32_t)text_with_values(g_ecx, (int32_t)g_edx, out, room, fallback);
    g_esp = entry;
    guest_return(12);
}

/* 0x000F7F60: make an array of `count` 56-byte things, aligned as asked, each with a 0 at +0x30. Without memory
 * the array says it has `count` all the same (kept). */
#define ALLOCATE_ALIGNED_VA  0x0006B6D0u     /* cdecl (bytes, alignment by address) */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t zero; uint32_t unknown_0x34; } Thing56;
_Static_assert(offsetof(Thing56, zero) == 0x30, "Thing56 layout");
_Static_assert(sizeof(Thing56) == 0x38, "Thing56 size");
typedef struct { uint32_t block; int32_t count; } Thing56Array;

static void thing56_array_make(Thing56Array *array, int32_t count, uint32_t passing, uint32_t alignment_va)
{
    const uint32_t args[2] = { (uint32_t)count * (uint32_t)sizeof(Thing56), alignment_va };
    const uint32_t block = guest_thiscall(ALLOCATE_ALIGNED_VA, passing, 2, args);
    if (block)
        for (int32_t i = 0; i < count; i++)
            GUEST(Thing56, block)[i].zero = 0;
    array->count = count;
    array->block = block;
}

/* thiscall (count, alignment); ret 8; two saved registers. The original stores the alignment over itself. No
 * result is read. The allocation gets its second argument's address in ecx too, and does not look. */
void memory_glue_thing56_array_make(void)
{
    const uint32_t entry = g_esp, alignment_va = entry + 8u;
    Thing56Array *array = GUEST(Thing56Array, g_ecx);
    const int32_t count = (int32_t)guest_arg(0);
    g_esp = entry - 8u;
    thing56_array_make(array, count, alignment_va, alignment_va);
    g_esp = entry;
    guest_return(8);
}

/* the array, the alignment's slot, the allocation and the things in it. -1 when the allocator or the place
 * cannot be named from here */
int memory_writes_thing56_array_make(GuestRange *out, int max)
{
    const uint32_t heap = context_stack()->current, bytes = guest_arg(0) * (uint32_t)sizeof(Thing56);
    uint32_t user;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Thing56Array));
    n = add_write_range(out, max, n, g_esp + 8u, sizeof(uint32_t));
    if (n < 0 || heap_alloc_target() != HEAP_ALLOC_GROW_VA)
        return -1;
    if (!heap_alloc_user_ptr(GUEST(const Heap, heap), bytes, guest_arg(1), &user))
        return -1;
    n = memory_alloc_or_grow_writes(out, max, n, heap, bytes, guest_arg(1));
    return n < 0 ? -1 : add_write_range(out, max, n, user, bytes);
}

/* What a run of allocations writes, one after another, each block filled by the caller; the
 * addresses they will hand out go to `made` (0: refused). For routines that make an object and then
 * a record of it. */
int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);
int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made)
{
    HeapPreview p = n < 0 ? (HeapPreview){ .n = -1 } : heap_preview_begin(out, max, n);
    for (int i = 0; i < count; i++)
        made[i] = heap_preview_alloc_object(&p, bytes[i]);
    return p.n;
}

/* 0x00129840: vector_shift_insert (0x0005C370) again, for the vectors of owned objects: it asks their own
 * ensure step for the room. Everything from `from` to the end moves up so that it starts at `to`. */
#define OWNED_VECTOR_ENSURE_VA 0x000E46F0u   /* thiscall (add) */
typedef struct { int32_t gap, constructed, assigned; } VectorGap;

/* The original counts the elements moved past the old end and those moved over old ones apart; a gap
 * wider than the tail makes the second number negative and still moves a whole gap's worth (kept). */
static VectorGap vector_gap_sizes(uint32_t end, uint32_t to, uint32_t from, int32_t element)
{
    const int32_t gap = (int32_t)(to - from) / element, tail = (int32_t)(end - from) / element;
    const int32_t assigned = tail > 0 ? tail - gap : 0;
    return (VectorGap){ gap, tail > 0 ? tail - assigned : 0, assigned };
}

static int32_t vector_gap_moved(VectorGap g) { return g.constructed + (g.assigned > 0 ? g.assigned : 0); }

static VectorGap owned_vector_gap(const StoredVector *v, uint32_t to, uint32_t from)
{
    return vector_gap_sizes(v->block + v->count * (uint32_t)sizeof(uint32_t), to, from, (int32_t)sizeof(uint32_t));
}

static void owned_vector_open_gap(StoredVector *v, uint32_t vector_va, VectorGap gap)
{
    const uint32_t add = (uint32_t)gap.gap;
    guest_thiscall(OWNED_VECTOR_ENSURE_VA, vector_va, 1, &add);
    const int32_t last = (int32_t)v->count - 1;
    for (int32_t i = 0; i < vector_gap_moved(gap); i++) {
        uint32_t *element = GUEST(uint32_t, v->block);
        element[last - i + gap.gap] = element[last - i];
    }
    v->count += add;
}

/* thiscall (to, from); ret 8; four saved registers; its callers read no result. The number of elements
 * moved over old ones is kept in the first argument's slot. The test of each new place for address 0 is
 * left out: a place inside the block is never there. */
void memory_glue_owned_vector_open_gap(void)
{
    const uint32_t entry = g_esp;
    StoredVector *v = GUEST(StoredVector, g_ecx);
    const VectorGap gap = owned_vector_gap(v, guest_arg(0), guest_arg(1));
    GUEST_U32(entry + 4u) = (uint32_t)gap.assigned;
    g_esp = entry - 0x10u;
    owned_vector_open_gap(v, g_ecx, gap);
    g_esp = entry;
    guest_return(8);
}

/* the same arguments, vector and slot as 0x0005C370 */
int memory_writes_owned_vector_open_gap(GuestRange *out, int max) { return memory_writes_vector_shift_insert(out, max); }

/* 0x00064270: the same for 12-byte elements (room from triple_vector_ensure_capacity). */
#define TRIPLE_VECTOR_ENSURE_VA 0x00063B40u  /* thiscall (add) */

static VectorGap triple_vector_gap(const TripleVector *v, uint32_t to, uint32_t from)
{
    return vector_gap_sizes(v->block + (uint32_t)v->count * (uint32_t)sizeof(VectorTriple), to, from, (int32_t)sizeof(VectorTriple));
}

static void triple_vector_open_gap(TripleVector *v, uint32_t vector_va, VectorGap gap)
{
    const uint32_t add = (uint32_t)gap.gap;
    guest_thiscall(TRIPLE_VECTOR_ENSURE_VA, vector_va, 1, &add);
    const int32_t last = v->count - 1;
    for (int32_t i = 0; i < vector_gap_moved(gap); i++) {
        VectorTriple *element = GUEST(VectorTriple, v->block);
        memmove(&element[last - i + gap.gap], &element[last - i], sizeof *element);
    }
    v->count += gap.gap;
}

/* thiscall (to, from); ret 8; a local and four saved registers; the caller reads no result. Left in the
 * argument slots: in the first the turns the second loop still has to make (0 after it ran, else the
 * number it was given), in the second the byte offset the first loop ended at, if it ran. */
void memory_glue_triple_vector_open_gap(void)
{
    const uint32_t entry = g_esp;
    TripleVector *v = GUEST(TripleVector, g_ecx);
    const VectorGap gap = triple_vector_gap(v, guest_arg(0), guest_arg(1));
    const int32_t before_last = v->count - 1 - gap.constructed;
    g_esp = entry - 0x14u;
    triple_vector_open_gap(v, g_ecx, gap);
    g_esp = entry;
    GUEST_U32(entry + 4u) = gap.assigned > 0 ? 0u : (uint32_t)gap.assigned;
    if (gap.constructed > 0)
        GUEST_U32(entry + 8u) = (uint32_t)before_last * (uint32_t)sizeof(VectorTriple);
    guest_return(8);
}

/* The vector, the two slots, what making room writes (counted_vector_grow_ranges has it for any element
 * size, and -1 where the block cannot be named), and the elements moved, in the block they end up in. */
int memory_writes_triple_vector_open_gap(GuestRange *out, int max)
{
    const uint32_t size = (uint32_t)sizeof(VectorTriple);
    const TripleVector *v = GUEST(const TripleVector, g_ecx);
    const VectorGap gap = triple_vector_gap(v, guest_arg(0), guest_arg(1));
    const uint32_t need = (uint32_t)(v->count + gap.gap);
    const int32_t moved = vector_gap_moved(gap);
    uint32_t block = v->block;
    int n = counted_vector_grow_ranges(out, max, g_ecx, (uint32_t)gap.gap, size);
    n = add_write_range(out, max, n, g_ecx, sizeof(TripleVector));
    n = add_write_range(out, max, n, g_esp + 4u, 2 * sizeof(uint32_t));
    if (n < 0 || moved <= 0)
        return n;
    if (v->capacity < (int32_t)need
        && !heap_alloc_user_ptr(GUEST(const Heap, context_stack()->current),
                                vector_grown_capacity((uint32_t)v->capacity, need) * size, 0x10u, &block))
        return n;                        /* the heap's first region, declared whole */
    return add_write_range(out, max, n, block + (uint32_t)(v->count - moved + gap.gap) * size, (uint32_t)moved * size);
}

/* 0x000D8970: the same for a vector of 16-byte elements whose block has the room already (its owner sees
 * to that before). */
typedef struct { uint32_t word[4]; } VectorQuad;
typedef struct { uint32_t unknown_0x00; int32_t count; uint32_t unknown_0x08, block; } QuadVector;      /* +0x04, +0x0C */
_Static_assert(sizeof(VectorQuad) == 16, "VectorQuad size");
_Static_assert(offsetof(QuadVector, block) == 0x0C, "QuadVector layout");

static VectorGap quad_vector_gap(const QuadVector *v, uint32_t to, uint32_t from)
{
    return vector_gap_sizes(v->block + (uint32_t)v->count * (uint32_t)sizeof(VectorQuad), to, from, (int32_t)sizeof(VectorQuad));
}

static void quad_vector_open_gap(QuadVector *v, VectorGap gap)
{
    const int32_t last = v->count - 1;
    VectorQuad *element = GUEST(VectorQuad, v->block);
    for (int32_t i = 0; i < vector_gap_moved(gap); i++)
        memmove(&element[last - i + gap.gap], &element[last - i], sizeof *element);
    v->count += gap.gap;
}

/* thiscall (to, from); ret 8; the caller reads no result. The original keeps the number of elements moved
 * over old ones in the first argument's slot and the gap in the second's. */
void memory_glue_quad_vector_open_gap(void)
{
    QuadVector *v = GUEST(QuadVector, g_ecx);
    const VectorGap gap = quad_vector_gap(v, guest_arg(0), guest_arg(1));
    quad_vector_open_gap(v, gap);
    GUEST_U32(g_esp + 4u) = (uint32_t)gap.assigned;
    GUEST_U32(g_esp + 8u) = (uint32_t)gap.gap;
    guest_return(8);
}

int memory_writes_quad_vector_open_gap(GuestRange *out, int max)
{
    const QuadVector *v = GUEST(const QuadVector, g_ecx);
    const VectorGap gap = quad_vector_gap(v, guest_arg(0), guest_arg(1));
    const int32_t moved = vector_gap_moved(gap);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(QuadVector, count), sizeof(int32_t));
    n = add_write_range(out, max, n, g_esp + 4u, 2 * sizeof(uint32_t));
    return moved > 0 ? add_write_range(out, max, n, v->block + (uint32_t)(v->count - moved + gap.gap) * (uint32_t)sizeof(VectorQuad),
                                       (uint32_t)moved * (uint32_t)sizeof(VectorQuad)) : n;
}

/* 0x000CBA30: room for `add` more 16-bit elements, as counted_vector_grow's other two users. */
static void vector2_ensure_capacity(CountedVector *v, uint32_t add) { counted_vector_grow(v, add, (uint32_t)sizeof(uint16_t)); }

/* thiscall (add); ret 4; three saved registers; no caller reads a result */
void memory_glue_vector2_ensure_capacity(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    g_esp = entry - 0x0Cu;
    vector2_ensure_capacity(GUEST(CountedVector, g_ecx), add);
    g_esp = entry;
    guest_return(4);
}

int memory_writes_vector2_ensure_capacity(GuestRange *out, int max)
{
    return counted_vector_grow_ranges(out, max, g_ecx, guest_arg(0), (uint32_t)sizeof(uint16_t));
}

/* 0x000CC0D0: construct the three arrays three_arrays_destroy (0x000CC390) takes down, each with room for
 * seven elements, and then erase everything in them, which is nothing. A refused allocation leaves a null
 * block beside the full capacity (kept). */
typedef struct { StoredVector entries8, records18, values16; } ThreeNewArrays;       /* +0x00, +0x0C, +0x18 */
_Static_assert(sizeof(ThreeNewArrays) == sizeof(ThreeArrays), "ThreeNewArrays layout");
#define SEVEN_ELEMENTS(type) (VECTOR_FIRST_CAPACITY * (uint32_t)sizeof(type))

/* `bytes`: this array's request, then those of the arrays before it: the original pops the three together */
static void new_array_allocate(StoredVector *v, uint32_t passing, unsigned nargs, const uint32_t *bytes)
{
    v->count = 0;
    v->capacity = VECTOR_FIRST_CAPACITY;
    v->block = guest_thiscall(HEAP_ALLOC_16_VA, passing, nargs, bytes);
}

static void new_array_erase_all(const StoredVector *v, uint32_t vector_va, uint32_t element, uint32_t erase_va)
{
    const uint32_t args[2] = { v->block, v->block + v->count * element };
    guest_thiscall(erase_va, vector_va, 2, args);
}

static uint32_t three_arrays_construct(uint32_t self)
{
    const uint32_t bytes[3] = { SEVEN_ELEMENTS(uint16_t), SEVEN_ELEMENTS(ArrayEntry18), SEVEN_ELEMENTS(ArrayEntry8) };
    ThreeNewArrays *a = GUEST(ThreeNewArrays, self);
    new_array_allocate(&a->entries8, self, 1, bytes + 2);
    new_array_allocate(&a->records18, NO_PASSING_VALUE, 2, bytes + 1);
    new_array_allocate(&a->values16, NO_PASSING_VALUE, 3, bytes);
    new_array_erase_all(&a->entries8, self + (uint32_t)offsetof(ThreeNewArrays, entries8), (uint32_t)sizeof(ArrayEntry8), QWORD_ARRAY_ERASE_VA);
    new_array_erase_all(&a->records18, self + (uint32_t)offsetof(ThreeNewArrays, records18), (uint32_t)sizeof(ArrayEntry18), RECORD18_ERASE_VA);
    new_array_erase_all(&a->values16, self + (uint32_t)offsetof(ThreeNewArrays, values16), (uint32_t)sizeof(uint16_t), U16_ARRAY_ERASE_VA);
    return self;
}

/* thiscall; three saved registers; plain ret; the result is the object */
void memory_glue_three_arrays_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    g_eax = three_arrays_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The object and the three allocations, played forward: nothing is stored into the new blocks. */
int memory_writes_three_arrays_construct(GuestRange *out, int max)
{
    HeapPreview p = heap_preview_begin(out, max, add_write_range(out, max, 0, g_ecx, sizeof(ThreeNewArrays)));
    heap_preview_alloc(&p, SEVEN_ELEMENTS(ArrayEntry8));
    heap_preview_alloc(&p, SEVEN_ELEMENTS(ArrayEntry18));
    heap_preview_alloc(&p, SEVEN_ELEMENTS(uint16_t));
    return p.n;
}

/* 0x000CC700: construct an animator (types/animation.h): four channels that play nothing, each with its
 * three arrays of key cursors, and no skin, owner or callback. */
#define THREE_ARRAYS_CONSTRUCT_VA 0x000CC0D0u    /* thiscall () */
enum { ANIMATOR_CHANNELS = 4, CHANNEL_CLEARED_WORDS = 10 };
typedef struct {
    uint32_t clip;               /* +0x00 */
    uint8_t  unknown_0x04[0x10];
    uint16_t flags;              /* +0x14 */
    uint8_t  unknown_0x16[6];
    uint32_t cleared[CHANNEL_CLEARED_WORDS];                                  /* +0x1C */
    uint8_t  unknown_0x44[8];
    ThreeNewArrays cursors;      /* +0x4C */
} NewClipChannel;
typedef struct {
    NewClipChannel channel[ANIMATOR_CHANNELS];
    uint32_t skin, owner, key_callback, key_callback_context;                 /* +0x1C0 */
} NewAnimator;
_Static_assert(offsetof(NewClipChannel, cleared) == 0x1C, "NewClipChannel layout");
_Static_assert(offsetof(NewClipChannel, cursors) == 0x4C, "NewClipChannel layout");
_Static_assert(sizeof(NewClipChannel) == 0x70, "NewClipChannel layout");
_Static_assert(offsetof(NewAnimator, skin) == 0x1C0, "NewAnimator layout");

static uint32_t animator_construct(uint32_t self)
{
    NewAnimator *animator = GUEST(NewAnimator, self);
    for (int i = 0; i < ANIMATOR_CHANNELS; i++) {
        const uint32_t channel = self + (uint32_t)i * (uint32_t)sizeof(NewClipChannel);
        memset(animator->channel[i].cleared, 0, sizeof animator->channel[i].cleared);
        guest_thiscall(THREE_ARRAYS_CONSTRUCT_VA, channel + (uint32_t)offsetof(NewClipChannel, cursors), 0, NULL);
    }
    animator->skin = animator->owner = 0;
    animator->key_callback = animator->key_callback_context = 0;
    for (int i = 0; i < ANIMATOR_CHANNELS; i++) {
        animator->channel[i].clip = 0;
        animator->channel[i].flags = 0;
    }
    return self;
}

/* thiscall; four saved registers; plain ret; both callers (0x000FAED0, 0x00109030) keep the result */
void memory_glue_animator_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    g_eax = animator_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the animator and its twelve allocations, played forward as for three_arrays_construct */
int memory_writes_animator_construct(GuestRange *out, int max)
{
    HeapPreview p = heap_preview_begin(out, max, add_write_range(out, max, 0, g_ecx, sizeof(NewAnimator)));
    for (int i = 0; i < ANIMATOR_CHANNELS; i++) {
        heap_preview_alloc(&p, SEVEN_ELEMENTS(ArrayEntry8));
        heap_preview_alloc(&p, SEVEN_ELEMENTS(ArrayEntry18));
        heap_preview_alloc(&p, SEVEN_ELEMENTS(uint16_t));
    }
    return p.n;
}

/* ------------------------------------------------ the simulation's lists
 *
 * More {block, count, capacity} vectors (see word_vector_append), of words and of pairs of words. */
typedef struct { uint32_t word[2]; } VectorPair;

static void pair_vector_append(uint32_t vector_va, uint32_t first, uint32_t second)
{
    WordVector *v = GUEST(WordVector, vector_va);
    if (word_vector_full(v)) {
        const uint32_t args[2] = { vector_va, (uint32_t)sizeof(VectorPair) };
        guest_thiscall(VECTOR_RESERVE_DOUBLE_VA, v->count, 2, args);
    }
    GUEST(VectorPair, v->block)[v->count] = (VectorPair){ { first, second } };
    v->count++;
}

/* the new element and the count of a vector that has room, whose block is or will be `block` */
static int vector_append_place_ranges(GuestRange *out, int max, int n, uint32_t vector_va, uint32_t block, uint32_t element)
{
    const WordVector *v = GUEST(const WordVector, vector_va);
    n = add_write_range(out, max, n, block + v->count * element, element);
    return add_write_range(out, max, n, vector_va + (uint32_t)offsetof(WordVector, count), sizeof(uint32_t));
}

/* word_vector_append_ranges for any element size, with its limits */
static int vector_append_ranges(GuestRange *out, int max, uint32_t vector_va, uint32_t element)
{
    const WordVector *v = GUEST(const WordVector, vector_va);
    uint32_t block = v->block;
    int n = 0;
    if (word_vector_full(v)) {
        const uint32_t capacity = v->count ? 2u * v->count : 1u;
        n = memory_reserve_writes(out, max, vector_va, capacity, element);
        block = n < 0 ? 0 : vector_new_block(capacity * element);
        if (!block)
            return -1;
    }
    return vector_append_place_ranges(out, max, n, vector_va, block, element);
}

/* A vector that is doubled without giving a block back, after other allocations: the whole vector, and
 * the old elements copied into the new block. */
static void vector_append_preview(HeapPreview *p, uint32_t vector_va, uint32_t element)
{
    const WordVector *v = GUEST(const WordVector, vector_va);
    const uint32_t bytes = (v->count ? 2u * v->count : 1u) * element;
    const uint32_t block = heap_preview_alloc(p, bytes + VECTOR_BLOCK_EXTRA);
    if (!block)
        p->n = -1;                       /* refused: the elements would go to the bottom of memory */
    p->n = add_write_range(p->out, p->max, p->n, block, (v->count + 1u) * element);
    p->n = add_write_range(p->out, p->max, p->n, vector_va, sizeof(WordVector));
}

/* One append to each of two vectors. When one of them is full, its growth is named from the entry state;
 * when both are, the two allocations are played forward, which works while neither gives a block back
 * (the usual case: two vectors that never had one). Both full with a block of their own: -1. */
static int two_vector_append_ranges(GuestRange *out, int max, uint32_t first_va, uint32_t first_element,
                                    uint32_t second_va, uint32_t second_element)
{
    const WordVector *first = GUEST(const WordVector, first_va), *second = GUEST(const WordVector, second_va);
    if (!word_vector_full(second)) {
        const int n = vector_append_ranges(out, max, first_va, first_element);
        return vector_append_place_ranges(out, max, n, second_va, second->block, second_element);
    }
    if (!word_vector_full(first)) {
        const int n = vector_append_ranges(out, max, second_va, second_element);
        return vector_append_place_ranges(out, max, n, first_va, first->block, first_element);
    }
    const ScratchManagerVtable *manager = GUEST(const ScratchManagerVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)));
    if ((int32_t)first->capacity >= 0 || (int32_t)second->capacity >= 0 || manager->allocate != VECTOR_ALLOC_VA)
        return -1;
    HeapPreview p = heap_preview_begin(out, max, 0);
    vector_append_preview(&p, first_va, first_element);
    vector_append_preview(&p, second_va, second_element);
    return p.n;
}

/* 0x000BBC50: close up three of the four lists of an entity (third_list_close_up, above): the one at +0x7C
 * here, then those at +0x88 (0x000BBB70) and +0x94 (0x000BBBE0, not readable yet). */
#define THIRD_LIST_CLOSE_UP_VA  0x000BBB70u  /* thiscall () */
#define FOURTH_LIST_CLOSE_UP_VA 0x000BBBE0u  /* thiscall () */

static void word_vector_close_up(uint32_t list_va)
{
    WordVector *list = GUEST(WordVector, list_va);
    const int32_t count = (int32_t)list->count;
    int32_t kept = 0;
    while (kept < count && GUEST(const uint32_t, list->block)[kept])
        kept++;
    for (int32_t i = kept + 1; i < count; i++) {
        const uint32_t entry = GUEST(const uint32_t, list->block)[i];
        if (entry)
            GUEST(uint32_t, list->block)[kept++] = entry;
    }
    const int32_t capacity = (int32_t)(list->capacity & VECTOR_CAPACITY_MASK);
    if (capacity < kept) {
        const int32_t twice = (int32_t)(2u * (uint32_t)capacity);
        const uint32_t args[3] = { list_va, (uint32_t)(kept >= twice ? kept : twice), sizeof(uint32_t) };
        guest_call(VECTOR_RESERVE_VA, args[1], list_va, 3, args);
    }
    list->count = (uint32_t)kept;
}

static void second_and_third_list_close_up(uint32_t self_va)
{
    word_vector_close_up(self_va + (uint32_t)offsetof(FourListOwner, list_0x7C));
    guest_thiscall(THIRD_LIST_CLOSE_UP_VA, self_va, 0, NULL);
}

static void fourth_list_close_up(uint32_t self_va) { guest_thiscall(FOURTH_LIST_CLOSE_UP_VA, self_va, 0, NULL); }

/* thiscall; four saved registers, off the stack again before the last list (a tail jump); plain ret; no
 * caller reads a result */
void memory_glue_three_lists_close_up(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 0x10u;
    second_and_third_list_close_up(self);
    g_esp = entry;
    fourth_list_close_up(self);
    guest_return(0);
}

/* as memory_writes_third_list_close_up, for each of the three */
int memory_writes_three_lists_close_up(GuestRange *out, int max)
{
    const FourListOwner *owner = GUEST(const FourListOwner, g_ecx);
    const WordVector *list[3] = { &owner->list_0x7C, &owner->list_0x88, &owner->list_0x94 };
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(FourListOwner, list_0x7C), 3 * sizeof(WordVector));
    for (int i = 0; i < 3; i++) {
        const int32_t count = (int32_t)list[i]->count;
        if (count > (int32_t)(list[i]->capacity & VECTOR_CAPACITY_MASK))
            return -1;
        if (count > 0)
            n = add_write_range(out, max, n, list[i]->block, (uint32_t)count * (uint32_t)sizeof(uint32_t));
    }
    return n;
}

/* 0x00132310: a body's entity (+0x20) takes a listener, also under the address of its second part (+0x04):
 * into the lists at +0x60 and +0x7C. A null listener is appended too (as written: kept). */
#define FIRST_LIST_APPEND_VA  0x000BB220u    /* thiscall (value) */
#define SECOND_LIST_APPEND_VA 0x000BB1E0u    /* thiscall (value) */
#define LISTENER_SECOND_PART  4u
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t entity;             /* +0x20  FourListOwner * */
    uint8_t  unknown_0x24[0x30];
    uint32_t listener;           /* +0x54 */
} ListenedEntityHolder;
_Static_assert(offsetof(ListenedEntityHolder, entity) == 0x20, "ListenedEntityHolder layout");
_Static_assert(offsetof(ListenedEntityHolder, listener) == 0x54, "ListenedEntityHolder layout");

static void entity_holder_take_listener(ListenedEntityHolder *holder, uint32_t listener)
{
    const uint32_t second_part = listener ? listener + LISTENER_SECOND_PART : 0;
    const uint32_t entity = holder->entity;
    holder->listener = listener;
    guest_thiscall(FIRST_LIST_APPEND_VA, entity, 1, &listener);
    guest_thiscall(SECOND_LIST_APPEND_VA, holder->entity, 1, &second_part);
}

/* thiscall (listener); ret 4; two saved registers; the caller reads no result */
void memory_glue_entity_holder_take_listener(void)
{
    const uint32_t entry = g_esp, listener = guest_arg(0);
    g_esp = entry - 8u;
    entity_holder_take_listener(GUEST(ListenedEntityHolder, g_ecx), listener);
    g_esp = entry;
    guest_return(4);
}

int memory_writes_entity_holder_take_listener(GuestRange *out, int max)
{
    const uint32_t entity = GUEST(const ListenedEntityHolder, g_ecx)->entity, word = (uint32_t)sizeof(uint32_t);
    const int n = two_vector_append_ranges(out, max, entity + (uint32_t)offsetof(FourListOwner, list_0x60), word,
                                           entity + (uint32_t)offsetof(FourListOwner, list_0x7C), word);
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ListenedEntityHolder, listener), word);
}

/* 0x000C35C0: note a value under a key, unless the key is there already. */
typedef struct {
    uint8_t    unknown_0x00[0x28];
    uint32_t   unknown_0x28;     /* +0x28 */
    uint32_t   unknown_0x2C;
    WordVector pairs;            /* +0x30  VectorPair[]: key, value */
} KeyedPairOwner;
_Static_assert(offsetof(KeyedPairOwner, pairs) == 0x30, "KeyedPairOwner layout");

static void keyed_pairs_add(uint32_t owner_va, uint32_t key, uint32_t value)
{
    const WordVector *pairs = &GUEST(const KeyedPairOwner, owner_va)->pairs;
    const VectorPair *pair = GUEST(const VectorPair, pairs->block);
    for (int32_t i = 0; i < (int32_t)pairs->count; i++)
        if (pair[i].word[0] == key)
            return;
    pair_vector_append(owner_va + (uint32_t)offsetof(KeyedPairOwner, pairs), key, value);
}

/* thiscall (key, value); ret 8; three saved registers; no caller reads a result */
void memory_glue_keyed_pairs_add(void)
{
    const uint32_t entry = g_esp, key = guest_arg(0), value = guest_arg(1);
    g_esp = entry - 0x0Cu;
    keyed_pairs_add(g_ecx, key, value);
    g_esp = entry;
    guest_return(8);
}

/* as if the key were new: more than is written when it is not */
int memory_writes_keyed_pairs_add(GuestRange *out, int max)
{
    return vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(KeyedPairOwner, pairs), (uint32_t)sizeof(VectorPair));
}

/* 0x000C3550: take over the pairs, and the word at +0x28, from a description of the object. The old pairs
 * are written over; the list only grows. */
typedef struct {
    uint32_t value_0x28;         /* +0x00  for the object's +0x28 */
    uint8_t  unknown_0x04[8];
    uint32_t pairs;              /* +0x0C  VectorPair[] */
    int32_t  pair_count;         /* +0x10 */
} KeyedPairSource;
_Static_assert(offsetof(KeyedPairSource, pairs) == 0x0C, "KeyedPairSource layout");
_Static_assert(offsetof(KeyedPairSource, pair_count) == 0x10, "KeyedPairSource layout");

/* the capacity to ask for, or 0 when there is room */
static int32_t keyed_pairs_new_capacity(const WordVector *pairs, int32_t count)
{
    const int32_t capacity = (int32_t)(pairs->capacity & VECTOR_CAPACITY_MASK);
    const int32_t twice = (int32_t)(2u * (uint32_t)capacity);
    if (capacity >= count)
        return 0;
    return count < twice ? twice : count;
}

static void keyed_pairs_copy(uint32_t owner_va, const KeyedPairSource *source)
{
    KeyedPairOwner *owner = GUEST(KeyedPairOwner, owner_va);
    const uint32_t pairs_va = owner_va + (uint32_t)offsetof(KeyedPairOwner, pairs);
    owner->unknown_0x28 = source->value_0x28;
    const int32_t count = source->pair_count, capacity = keyed_pairs_new_capacity(&owner->pairs, count);
    if (capacity) {
        const uint32_t args[3] = { pairs_va, (uint32_t)capacity, sizeof(VectorPair) };
        guest_thiscall(VECTOR_RESERVE_VA, owner_va, 3, args);
    }
    owner->pairs.count = (uint32_t)count;
    for (int32_t i = 0; i < source->pair_count; i++)
        GUEST(VectorPair, owner->pairs.block)[i] = GUEST(const VectorPair, source->pairs)[i];
}

/* thiscall (source); ret 4; three saved registers; no caller reads a result. The original leaves the word
 * at +0x28 alone when it is the same already. */
void memory_glue_keyed_pairs_copy(void)
{
    const uint32_t entry = g_esp, source = guest_arg(0);
    g_esp = entry - 0x0Cu;
    keyed_pairs_copy(g_ecx, GUEST(const KeyedPairSource, source));
    g_esp = entry;
    guest_return(4);
}

/* The word, the vector and the pairs; to grow, what memory_reserve_writes names, with its limits. */
int memory_writes_keyed_pairs_copy(GuestRange *out, int max)
{
    const WordVector *pairs = &GUEST(const KeyedPairOwner, g_ecx)->pairs;
    const int32_t count = GUEST(const KeyedPairSource, guest_arg(0))->pair_count;
    const int32_t capacity = keyed_pairs_new_capacity(pairs, count);
    const uint32_t pairs_va = g_ecx + (uint32_t)offsetof(KeyedPairOwner, pairs);
    uint32_t block = pairs->block;
    int n = 0;
    if (capacity) {
        n = memory_reserve_writes(out, max, pairs_va, (uint32_t)capacity, (uint32_t)sizeof(VectorPair));
        block = n < 0 ? 0 : vector_new_block((uint32_t)capacity * (uint32_t)sizeof(VectorPair));
        if (!block)
            return -1;
    }
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(KeyedPairOwner, unknown_0x28), sizeof(uint32_t));
    n = add_write_range(out, max, n, pairs_va, sizeof(WordVector));
    return count > 0 ? add_write_range(out, max, n, block, (uint32_t)count * (uint32_t)sizeof(VectorPair)) : n;
}

/* 0x000C4640: put a body in a group of bodies that wake and sleep together (contact.c, SleepGroup): the
 * body remembers the group and its place in it, and what its motion counts for (0x80 in every class of
 * motion, 0x000C2850) is added to the group's size. */
#define MOTION_SIZE_VA    0x000C2850u        /* () -> 0x80 */
#define GROUP_ADD_SIZE_VA 0x000C3A10u        /* thiscall (size): +0x14 grows by it */
typedef struct {
    uint32_t   vtable;           /* +0x00  BodyGroupVtable * */
    uint8_t    unknown_0x04[0x10];
    uint32_t   size;             /* +0x14 */
    uint8_t    unknown_0x18[0x24];
    WordVector bodies;           /* +0x3C  GroupedBody *[] */
} BodyGroup;
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t motion;             /* +0x3C */
    uint32_t left_out;           /* +0x40  the low byte: not 0: its pairs go to no group */
    uint32_t group;              /* +0x44  BodyGroup * */
    uint8_t  unknown_0x48[0x10];
    uint32_t place;              /* +0x58  in the group's list */
} GroupedBody;
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t add_size; } BodyGroupVtable;    /* +0x10  (size) */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t size; } BodyMotionVtable;       /* +0x14  () */
_Static_assert(offsetof(BodyGroup, size) == 0x14, "BodyGroup layout");
_Static_assert(offsetof(BodyGroup, bodies) == 0x3C, "BodyGroup layout");
_Static_assert(offsetof(GroupedBody, group) == 0x44, "GroupedBody layout");
_Static_assert(offsetof(GroupedBody, place) == 0x58, "GroupedBody layout");
_Static_assert(offsetof(BodyGroupVtable, add_size) == 0x10, "BodyGroupVtable layout");
_Static_assert(offsetof(BodyMotionVtable, size) == 0x14, "BodyMotionVtable layout");

static void body_group_add(uint32_t group_va, uint32_t body_va)
{
    const BodyGroup *group = GUEST(const BodyGroup, group_va);
    GroupedBody *body = GUEST(GroupedBody, body_va);
    body->group = group_va;
    word_vector_append(group_va + (uint32_t)offsetof(BodyGroup, bodies), body_va);
    const uint32_t motion = body->motion;
    body->place = group->bodies.count - 1u;
    const BodyGroupVtable *methods = GUEST(const BodyGroupVtable, group->vtable);
    const uint32_t size = guest_thiscall(GUEST(const BodyMotionVtable, GUEST_U32(motion))->size, motion, 0, NULL);
    guest_thiscall(methods->add_size, group_va, 1, &size);
}

/* thiscall (body); ret 4; three saved registers; no caller reads a result */
void memory_glue_body_group_add(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0);
    g_esp = entry - 0x0Cu;
    body_group_add(g_ecx, body);
    g_esp = entry;
    guest_return(4);
}

/* The body's two words, the append and the size; -1 for a class of motion or group whose methods are not
 * the known ones. */
int memory_writes_body_group_add(GuestRange *out, int max)
{
    const uint32_t body = guest_arg(0), motion = GUEST(const GroupedBody, body)->motion;
    if (GUEST(const BodyMotionVtable, GUEST_U32(motion))->size != MOTION_SIZE_VA
        || GUEST(const BodyGroupVtable, GUEST_U32(g_ecx))->add_size != GROUP_ADD_SIZE_VA)
        return -1;
    int n = word_vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(BodyGroup, bodies));
    n = add_write_range(out, max, n, body + (uint32_t)offsetof(GroupedBody, group), sizeof(uint32_t));
    n = add_write_range(out, max, n, body + (uint32_t)offsetof(GroupedBody, place), sizeof(uint32_t));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(BodyGroup, size), sizeof(uint32_t));
}

/* 0x000BCE10 (slot +0x04 of the vtable 0x002316B4): a body's own thing came near another. Its group of
 * bodies is given the pair to deal with, and noted here as one that has pairs waiting, once. */
#define WORLD_LINK_OFFSET 0x10u              /* a pair names a thing by its part at +0x10 */
typedef struct {
    uint32_t   vtable;           /* +0x00 */
    uint32_t   own;              /* +0x04  the thing whose pairs these are */
    WordVector groups;           /* +0x08  WaitingGroup *[] */
} PairGroupCollector;
typedef struct { uint8_t unknown_0x00[0x80]; WordVector pairs; } WaitingGroup;        /* +0x80  VectorPair[] */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t body; } ThingWithBody;          /* +0x20  GroupedBody * */
_Static_assert(offsetof(PairGroupCollector, groups) == 0x08, "PairGroupCollector layout");
_Static_assert(offsetof(WaitingGroup, pairs) == 0x80, "WaitingGroup layout");

/* The body of the pair's other thing. Without one the original reads as if the thing were at address 0
 * (kept). */
static uint32_t collector_other_body(const PairGroupCollector *c, const VectorPair *pair)
{
    const uint32_t own = c->own ? c->own + WORLD_LINK_OFFSET : 0;
    const uint32_t other = pair->word[0] == own ? pair->word[1] : pair->word[0];
    return GUEST(const ThingWithBody, other ? other - WORLD_LINK_OFFSET : 0)->body;
}

static bool word_vector_has(const WordVector *v, uint32_t value)
{
    const uint32_t *entry = GUEST(const uint32_t, v->block);
    for (int32_t i = 0; i < (int32_t)v->count; i++)
        if (entry[i] == value)
            return true;
    return false;
}

static void collector_take_pair(uint32_t collector_va, const VectorPair *pair)
{
    const PairGroupCollector *c = GUEST(const PairGroupCollector, collector_va);
    const GroupedBody *body = GUEST(const GroupedBody, collector_other_body(c, pair));
    if (body->left_out & 0xFFu)
        return;
    const uint32_t group = body->group;
    pair_vector_append(group + (uint32_t)offsetof(WaitingGroup, pairs), pair->word[0], pair->word[1]);
    if (!word_vector_has(&c->groups, group))
        word_vector_append(collector_va + (uint32_t)offsetof(PairGroupCollector, groups), group);
}

/* thiscall (pair); ret 4; four saved registers by the time anything is called. What is left in eax is a
 * piece of the search or an address, not an answer. */
void memory_glue_collector_take_pair(void)
{
    const uint32_t entry = g_esp, pair = guest_arg(0);
    g_esp = entry - 0x10u;
    collector_take_pair(g_ecx, GUEST(const VectorPair, pair));
    g_esp = entry;
    guest_return(4);
}

/* The collector's vector on every path; the pair, and the group when it is new. -1 as
 * two_vector_append_ranges has it. */
int memory_writes_collector_take_pair(GuestRange *out, int max)
{
    const PairGroupCollector *c = GUEST(const PairGroupCollector, g_ecx);
    const GroupedBody *body = GUEST(const GroupedBody, collector_other_body(c, GUEST(const VectorPair, guest_arg(0))));
    const uint32_t groups_va = g_ecx + (uint32_t)offsetof(PairGroupCollector, groups);
    const uint32_t pairs_va = body->group + (uint32_t)offsetof(WaitingGroup, pairs);
    int n = 0;
    if (!(body->left_out & 0xFFu))
        n = word_vector_has(&c->groups, body->group)
            ? vector_append_ranges(out, max, pairs_va, (uint32_t)sizeof(VectorPair))
            : two_vector_append_ranges(out, max, pairs_va, (uint32_t)sizeof(VectorPair), groups_va, (uint32_t)sizeof(uint32_t));
    return add_write_range(out, max, n, groups_va, sizeof(WordVector));
}

/* 0x000BCFC0: destroy such a collector: give its list back to the memory manager, unless the capacity's
 * top bit says the block is not its own, and leave the object as its base class. */
#define PAIR_COLLECTOR_HANDLER_VA  0x001AB328u
#define PAIR_COLLECTOR_BASE_VTABLE 0x00231630u

static void pair_collector_destroy(PairGroupCollector *c)
{
    if ((int32_t)c->groups.capacity >= 0) {
        const uint32_t manager = GUEST_U32(VECTOR_MGR_VA), vtable = GUEST_U32(manager);
        const uint32_t bytes = (c->groups.capacity & VECTOR_CAPACITY_MASK) * (uint32_t)sizeof(uint32_t);
        const uint32_t args[3] = { c->groups.block, bytes, VECTOR_TAG };
        guest_call(GUEST(const MemoryManagerVtable, vtable)->release, manager, vtable, 3, args);
    }
    c->vtable = PAIR_COLLECTOR_BASE_VTABLE;
}

/* thiscall; plain ret; no result. The exception record is laid out as the scratch arrays', with another
 * handler and one saved register below it. */
void memory_glue_pair_collector_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = PAIR_COLLECTOR_HANDLER_VA;
    g_esp = entry - 0x14u;
    pair_collector_destroy(GUEST(PairGroupCollector, self));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

/* as memory_writes_hit_collector_destroy */
int memory_writes_pair_collector_destroy(GuestRange *out, int max)
{
    const PairGroupCollector *c = GUEST(const PairGroupCollector, g_ecx);
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    if ((int32_t)c->groups.capacity < 0)
        return n;
    if (GUEST(const MemoryManagerVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)))->release != VECTOR_FREE_VA)
        return -1;
    return memory_free_writes(out, max, n, c->groups.block);
}

/* ------------------------------------------------ groups of bodies, and constraints */

/* 0x000C01A0: destroy the description a physics object was read from: give back its list of key and value
 * pairs (0x000B07B0, not readable yet: the block at +0x0C, unless the capacity at +0x14 says that it is
 * not the list's own). It stands in four tables of routines, each beside a constructor of a description. */
#define DESCRIPTION_PAIRS_FREE_VA 0x000B07B0u    /* thiscall () */
typedef struct { uint8_t unknown_0x00[0x0C]; WordVector pairs; } PairDescription;    /* +0x0C  VectorPair[] */
_Static_assert(offsetof(PairDescription, pairs) == 0x0C, "PairDescription layout");

static uint32_t pair_description_destroy(uint32_t description_va)
{
    return guest_thiscall(DESCRIPTION_PAIRS_FREE_VA, description_va, 0, NULL);
}

/* cdecl (description), a jump on; plain ret. No caller is known (it is called through the tables), so all
 * of the callee's result is handed up: the capacity, or what the free leaves. */
void memory_glue_pair_description_destroy(void)
{
    g_eax = pair_description_destroy(guest_arg(0));
    guest_return(0);
}

int memory_writes_pair_description_destroy(GuestRange *out, int max)
{
    const WordVector *pairs = &GUEST(const PairDescription, guest_arg(0))->pairs;
    if ((int32_t)pairs->capacity < 0)
        return 0;
    if (GUEST(const MemoryManagerVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)))->release != VECTOR_FREE_VA)
        return -1;
    return memory_free_writes(out, max, 0, pairs->block);
}

/* 0x000C3620: construct what a rigid body and a phantom have in common (vtable 0x002315F0), from a
 * description: the shape, which gains a reference, a small number, and the noted values, which 0x000C3550
 * takes over. The sibling at 0x000C05D0 starts without values. */
#define WORLD_THING_VTABLE     0x002315F0u
#define WORLD_THING_HANDLER_VA 0x001AB873u
#define KEYED_PAIRS_COPY_VA    0x000C3550u   /* thiscall (description) */
#define LIST_NOT_OWN_EMPTY     0x80000000u   /* the capacity of a list that has no block yet */
typedef struct {
    uint32_t   vtable;           /* +0x00 */
    uint16_t   unknown_0x04, uses;
    uint32_t   field_0x08;       /* +0x08  0 */
    uint32_t   shape;            /* +0x0C  a CountedPhysicsObject, or 0 */
    int32_t    field_0x10;       /* +0x10  -1 */
    uint32_t   field_0x14[4];    /* +0x14  0 */
    int32_t    field_0x24;       /* +0x24  a byte of the description */
    uint32_t   field_0x28;       /* +0x28  (KeyedPairOwner.unknown_0x28) */
    uint32_t   self_0x2C;        /* +0x2C  its own address */
    WordVector pairs;            /* +0x30 */
} WorldThing;
typedef struct {
    uint32_t value_0x28;         /* +0x00 */
    uint32_t shape;              /* +0x04 */
    int8_t   value_0x24;         /* +0x08 */
    uint8_t  unknown_0x09[3];
    uint32_t pairs;              /* +0x0C */
    int32_t  pair_count;         /* +0x10 */
} WorldThingDescription;
_Static_assert(offsetof(WorldThing, field_0x24) == 0x24, "WorldThing layout");
_Static_assert(sizeof(WorldThing) == 0x3C, "WorldThing layout");
_Static_assert(offsetof(WorldThingDescription, pair_count) == 0x10, "WorldThingDescription layout");

static void world_thing_construct(uint32_t self, uint32_t description_va)
{
    const WorldThingDescription *from = GUEST(const WorldThingDescription, description_va);
    WorldThing *thing = GUEST(WorldThing, self);
    thing->uses = 1;
    thing->vtable = WORLD_THING_VTABLE;
    thing->field_0x08 = 0;
    thing->shape = from->shape;
    thing->field_0x10 = -1;
    memset(thing->field_0x14, 0, sizeof thing->field_0x14);
    thing->field_0x24 = from->value_0x24;
    thing->field_0x28 = 0;
    thing->pairs = (WordVector){ 0, 0, LIST_NOT_OWN_EMPTY };
    thing->self_0x2C = self;
    if (thing->shape)
        GUEST(CountedPhysicsObject, thing->shape)->uses++;
    guest_thiscall(KEYED_PAIRS_COPY_VA, self, 1, &description_va);
}

/* thiscall (description); ret 4. The frame is the scratch arrays' (an exception record, the object, two
 * saved registers) with another handler. The result is the object; the one caller (0x000BB350, the next
 * class's constructor) does not read it. */
void memory_glue_world_thing_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, description = guest_arg(0);
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x04u) = 1;
    GUEST_U32(entry - 0x08u) = WORLD_THING_HANDLER_VA;
    world_thing_construct(self, description);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(4);
}

/* The object, the shape's count and, when there are values, the allocation of their block (the new list
 * has none to give back) and the values. -1 when the block's place cannot be told (heap_preview_alloc). */
int memory_writes_world_thing_construct(GuestRange *out, int max)
{
    const WorldThingDescription *from = GUEST(const WorldThingDescription, guest_arg(0));
    const uint32_t bytes = (uint32_t)from->pair_count * (uint32_t)sizeof(VectorPair);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(WorldThing));
    if (from->shape)
        n = add_write_range(out, max, n, from->shape + (uint32_t)offsetof(CountedPhysicsObject, uses), sizeof(uint16_t));
    if (from->pair_count <= 0)
        return n;
    if (GUEST(const ScratchManagerVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)))->allocate != VECTOR_ALLOC_VA)
        return -1;
    HeapPreview p = heap_preview_begin(out, max, n);
    const uint32_t block = heap_preview_alloc(&p, bytes + VECTOR_BLOCK_EXTRA);
    return block ? add_write_range(out, max, p.n, block, bytes) : -1;
}

/* 0x000BB350 (from 0x000BA750): construct a rigid body on top of that: friction 0.5 and restitution 0.4 by
 * their values, room for one listener inside the object, no group yet. */
#define RIGID_BODY_VTABLE        0x00231604u
#define WORLD_THING_CONSTRUCT_VA 0x000C3620u  /* thiscall (description) */
#define LISTENER_INSIDE          0x80000001u  /* a capacity: one entry, in a block that is not the list's own */
typedef struct {
    WorldThing thing;
    uint32_t   motion;           /* +0x3C  filled in by the caller */
    uint8_t    fixed;            /* +0x40 */
    uint8_t    unknown_0x41[3];
    uint32_t   island;           /* +0x44 */
    uint8_t    value_0x48;       /* +0x48 */
    uint8_t    unknown_0x49[3];
    float      field_0x4C, field_0x50;        /* +0x4C  0.5, 0.4 */
    uint32_t   field_0x54;       /* +0x54 */
    int32_t    place;            /* +0x58  in the group's list of bodies */
    uint16_t   contact_wait;     /* +0x5C */
    uint8_t    unknown_0x5E[2];
    WordVector contact_listeners;/* +0x60 */
    uint32_t   listener_inside;  /* +0x6C */
    WordVector lists_0x70[4];    /* +0x70 */
} ConstructedBody;
typedef struct { WorldThingDescription thing; uint8_t unknown_0x14[4]; uint8_t value_0x48; uint8_t unknown_0x19; uint16_t contact_wait; } BodyDescription;
_Static_assert(offsetof(ConstructedBody, island) == 0x44, "ConstructedBody layout");
_Static_assert(offsetof(ConstructedBody, contact_listeners) == 0x60, "ConstructedBody layout");
_Static_assert(sizeof(ConstructedBody) == 0xA0, "ConstructedBody layout");
_Static_assert(offsetof(BodyDescription, value_0x48) == 0x18, "BodyDescription layout");
_Static_assert(offsetof(BodyDescription, contact_wait) == 0x1A, "BodyDescription layout");

static void rigid_body_construct(uint32_t self, uint32_t description_va)
{
    ConstructedBody *body = GUEST(ConstructedBody, self);
    const BodyDescription *from = GUEST(const BodyDescription, description_va);
    guest_thiscall(WORLD_THING_CONSTRUCT_VA, self, 1, &description_va);
    body->thing.vtable = RIGID_BODY_VTABLE;
    body->field_0x4C = 0.5f;
    body->field_0x50 = 0.4f;
    body->contact_listeners = (WordVector){ self + (uint32_t)offsetof(ConstructedBody, listener_inside), 0, LISTENER_INSIDE };
    for (int i = 0; i < 4; i++)
        body->lists_0x70[i] = (WordVector){ 0, 0, LIST_NOT_OWN_EMPTY };
    body->thing.self_0x2C = self;
    body->island = 0;
    body->fixed = 0;
    body->value_0x48 = from->value_0x48;
    body->field_0x54 = 0;
    body->contact_wait = from->contact_wait;
    body->place = -1;
}

/* thiscall (description); ret 4; two saved registers; eax = the object */
void memory_glue_rigid_body_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, description = guest_arg(0);
    g_esp = entry - 8u;
    rigid_body_construct(self, description);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* what the inner constructor writes (same object, same argument), and the object */
int memory_writes_rigid_body_construct(GuestRange *out, int max)
{
    const int n = memory_writes_world_thing_construct(out, max);
    return n < 0 ? -1 : add_write_range(out, max, n, g_ecx, sizeof(ConstructedBody));
}

/* 0x000B8F90 (from 0x000B90C0): construct an engine object with an empty table of 16 places, two words each. */
#define PLACE_TABLE_OBJECT_VTABLE  0x00231098u
#define PLACE_TABLE_HANDLER_VA     0x001AAFC8u
#define PLACE_TABLE_CONSTRUCT_VA   0x000B9950u  /* thiscall (): the block, all 0, no entries, the mask of 16 places */
enum { PLACE_TABLE_PLACES = 16 };
typedef struct { uint32_t block, count, mask; } PlaceTable;
typedef struct { CountedPhysicsObject object; PlaceTable table; } PlaceTableObject;         /* +0x08 */
_Static_assert(offsetof(PlaceTableObject, table) == 0x08, "PlaceTableObject layout");

static void place_table_object_construct(uint32_t self)
{
    PlaceTableObject *made = GUEST(PlaceTableObject, self);
    made->object.uses = 1;
    made->object.vtable = PLACE_TABLE_OBJECT_VTABLE;
    guest_thiscall(PLACE_TABLE_CONSTRUCT_VA, self + (uint32_t)offsetof(PlaceTableObject, table), 0, NULL);
}

/* thiscall; plain ret; eax = the object. The frame: an exception record, the object, one saved register. */
void memory_glue_place_table_object_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = PLACE_TABLE_HANDLER_VA;
    g_esp = entry - 0x14u;
    place_table_object_construct(self);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* the object, the allocation of the table's block and the block; -1 when its place cannot be told */
int memory_writes_place_table_object_construct(GuestRange *out, int max)
{
    const uint32_t bytes = PLACE_TABLE_PLACES * (uint32_t)sizeof(VectorPair);
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(PlaceTableObject));
    if (GUEST(const ScratchManagerVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)))->allocate != VECTOR_ALLOC_VA)
        return -1;
    HeapPreview p = heap_preview_begin(out, max, n);
    const uint32_t block = heap_preview_alloc(&p, bytes + VECTOR_BLOCK_EXTRA);
    return block ? add_write_range(out, max, p.n, block, bytes) : -1;
}

/* 0x000C3A30 (from 0x000BC040, a body leaves the world): take a body out of its group, the inverse of
 * body_group_add: the last body takes its place in the list, and what its motion counts for is taken off
 * the group's size. */
static void body_group_remove(uint32_t island_va, uint32_t body_va)
{
    SimulationIsland *island = GUEST(SimulationIsland, island_va);
    GroupedBody *body = GUEST(GroupedBody, body_va);
    uint32_t *bodies = GUEST(uint32_t, island->bodies.block);
    const uint32_t last = bodies[island->bodies.count - 1];
    bodies[body->place] = last;
    GUEST(GroupedBody, last)->place = body->place;
    island->bodies.count--;
    body->group = 0;
    body->place = 0xFFFFFFFFu;
    const uint32_t motion = body->motion;
    const SimulationIslandVtable *methods = GUEST(const SimulationIslandVtable, island->vtable);
    const uint32_t less = 0u - guest_thiscall(GUEST(const BodyMotionVtable, GUEST_U32(motion))->size, motion, 0, NULL);
    guest_thiscall(methods->size_add, island_va, 1, &less);
    island->changed = 1;
}

/* thiscall (body); ret 4; two saved registers; the caller reads no result */
void memory_glue_body_group_remove(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0);
    g_esp = entry - 8u;
    body_group_remove(g_ecx, body);
    g_esp = entry;
    guest_return(4);
}

/* with memory_writes_body_group_add's limits */
int memory_writes_body_group_remove(GuestRange *out, int max)
{
    const uint32_t word = (uint32_t)sizeof(uint32_t), body_va = guest_arg(0);
    const SimulationIsland *island = GUEST(const SimulationIsland, g_ecx);
    const GroupedBody *body = GUEST(const GroupedBody, body_va);
    const uint32_t last = GUEST(const uint32_t, island->bodies.block)[island->bodies.count - 1];
    if (GUEST(const BodyMotionVtable, GUEST_U32(body->motion))->size != MOTION_SIZE_VA
        || GUEST(const SimulationIslandVtable, island->vtable)->size_add != GROUP_ADD_SIZE_VA)
        return -1;
    int n = add_write_range(out, max, 0, island->bodies.block + body->place * word, word);
    n = add_write_range(out, max, n, last + (uint32_t)offsetof(GroupedBody, place), word);
    n = add_write_range(out, max, n, body_va + (uint32_t)offsetof(GroupedBody, place), word);
    n = add_write_range(out, max, n, body_va + (uint32_t)offsetof(GroupedBody, group), word);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(BodyGroup, size), word);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SimulationIsland, changed), 1);
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SimulationIsland, bodies.count), word);
}

/* 0x000C4600 (from 0x000C4750): note a pair of things that came near each other in a group that is not
 * being stepped now, to be taken in later. */
static void island_pair_wait(uint32_t island_va, uint32_t pair_va)
{
    const uint32_t list_va = island_va + (uint32_t)offsetof(SimulationIsland, waiting);
    WordVector *list = GUEST(WordVector, list_va);
    const VectorPair *pair = GUEST(const VectorPair, pair_va);
    if (word_vector_full(list)) {
        const uint32_t args[2] = { list_va, (uint32_t)sizeof(VectorPair) };
        guest_thiscall(VECTOR_RESERVE_DOUBLE_VA, list->count, 2, args);
    }
    VectorPair *place = &GUEST(VectorPair, list->block)[list->count];
    place->word[0] = pair->word[0];
    place->word[1] = pair->word[1];
    list->count++;
}

/* thiscall (pair); ret 4; two saved registers; the caller reads no result */
void memory_glue_island_pair_wait(void)
{
    const uint32_t entry = g_esp, pair = guest_arg(0);
    g_esp = entry - 8u;
    island_pair_wait(g_ecx, pair);
    g_esp = entry;
    guest_return(4);
}

int memory_writes_island_pair_wait(GuestRange *out, int max)
{
    return vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(SimulationIsland, waiting), (uint32_t)sizeof(VectorPair));
}

/* 0x000C4710: put an action (something that acts on bodies at every step) in a group; the action remembers
 * the group. */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t island; } SimulationAction;     /* +0x10 */
_Static_assert(offsetof(SimulationAction, island) == 0x10, "SimulationAction layout");

static void island_action_add(uint32_t island_va, uint32_t action_va)
{
    word_vector_append(island_va + (uint32_t)offsetof(SimulationIsland, actions), action_va);
    GUEST(SimulationAction, action_va)->island = island_va;
}

/* thiscall (action); ret 4; two saved registers; none of the three callers reads a result */
void memory_glue_island_action_add(void)
{
    const uint32_t entry = g_esp, action = guest_arg(0);
    g_esp = entry - 8u;
    island_action_add(g_ecx, action);
    g_esp = entry;
    guest_return(4);
}

int memory_writes_island_action_add(GuestRange *out, int max)
{
    const int n = word_vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(SimulationIsland, actions));
    return add_write_range(out, max, n, guest_arg(0) + (uint32_t)offsetof(SimulationAction, island), sizeof(uint32_t));
}

/* 0x000C46A0: put a constraint in a group: into its list, what it needs of the solver onto the group's
 * sums, and a reference and the group into the constraint. `needs_va`: room for what it needs. */
static void island_constraint_add(uint32_t island_va, uint32_t constraint_va, uint32_t needs_va)
{
    SimulationConstraint *constraint = GUEST(SimulationConstraint, constraint_va);
    word_vector_append(island_va + (uint32_t)offsetof(SimulationIsland, constraints), constraint_va);
    guest_thiscall(GUEST(const SimulationConstraintVtable, constraint->vtable)->get_needs, constraint_va, 1, &needs_va);
    const uint32_t args[2] = { constraint_va, needs_va };
    const uint32_t methods = GUEST(const SimulationIsland, island_va)->vtable;
    guest_thiscall(GUEST(const SimulationIslandVtable, methods)->needs_add, island_va, 2, args);
    constraint->uses++;
    constraint->island = island_va;
}

/* thiscall (constraint); ret 4; four words of its own and three saved registers; the caller (0x000BC780)
 * reads no result */
void memory_glue_island_constraint_add(void)
{
    const uint32_t entry = g_esp, constraint = guest_arg(0);
    g_esp = entry - 0x1Cu;
    island_constraint_add(g_ecx, constraint, entry - 0x10u);
    g_esp = entry;
    guest_return(4);
}

/* Do the constraint's needs come from one of the title's methods for it? Each fills the four words it is
 * given and writes nothing else; the one of vtable 0x0023DB00 (0x00184430) asks another constraint, whose
 * address it has at +0x20. */
#define NEEDS_OF_INNER_VA 0x00184430u
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t inner; } OuterConstraint;       /* +0x20 */

static bool constraint_needs_known(uint32_t constraint_va)
{
    static const uint32_t k_known[] = { 0x000C7970u, 0x00184870u, 0x00185530u, 0x001AA300u, 0x001AA930u, 0x001AAD90u };
    uint32_t method = GUEST(const SimulationConstraintVtable, GUEST_U32(constraint_va))->get_needs;
    if (method == NEEDS_OF_INNER_VA)
        method = GUEST(const SimulationConstraintVtable, GUEST_U32(GUEST(const OuterConstraint, constraint_va)->inner))->get_needs;
    for (unsigned i = 0; i < sizeof k_known / sizeof k_known[0]; i++)
        if (method == k_known[i])
            return true;
    return false;
}

/* the append, the group's sums, the constraint's count and group; -1 for classes that are not known */
int memory_writes_island_constraint_add(GuestRange *out, int max)
{
    const uint32_t constraint = guest_arg(0);
    const SimulationIslandVtable *methods = GUEST(const SimulationIslandVtable, GUEST_U32(g_ecx));
    if (methods->needs_add != ISLAND_NEEDS_ADD_VA || !constraint_needs_known(constraint))
        return -1;
    int n = word_vector_append_ranges(out, max, g_ecx + (uint32_t)offsetof(SimulationIsland, constraints));
    n = add_write_range(out, max, n, g_ecx + ISLAND_SUMS_OFFSET, ISLAND_SUMS_BYTES);
    n = add_write_range(out, max, n, constraint + (uint32_t)offsetof(SimulationConstraint, uses), sizeof(uint16_t));
    return add_write_range(out, max, n, constraint + (uint32_t)offsetof(SimulationConstraint, island), sizeof(uint32_t));
}

/* 0x000C4BE0: destroy a group of bodies: give its seven lists back to the memory manager, last one first,
 * and leave the two parts of the object as their base classes. */
#define ISLAND_VTABLE              0x0023207Cu
#define ISLAND_LISTENER_VTABLE     0x00232070u
#define ISLAND_LISTENER_BASE       0x00231630u
#define ISLAND_BASE_VTABLE         0x00230C9Cu
#define ISLAND_HANDLER_VA          0x001AB914u
typedef struct { uint32_t word[4]; } VectorQuadWords;

static void simulation_list_release(const SimulationList *list, uint32_t element)
{
    if ((int32_t)list->capacity < 0)
        return;
    const uint32_t args[3] = { list->block, (list->capacity & VECTOR_CAPACITY_MASK) * element, VECTOR_TAG };
    const uint32_t manager = GUEST_U32(VECTOR_MGR_VA);
    guest_thiscall(GUEST(const MemoryManagerVtable, GUEST_U32(manager))->release, manager, 3, args);
}

static void island_destroy(SimulationIsland *island)
{
    island->vtable = ISLAND_VTABLE;
    island->pair_listener = ISLAND_LISTENER_VTABLE;
    simulation_list_release(&island->pairs_0x8C, (uint32_t)sizeof(VectorPair));
    simulation_list_release(&island->pairs_0x80, (uint32_t)sizeof(VectorPair));
    simulation_list_release(&island->waiting, (uint32_t)sizeof(VectorPair));
    simulation_list_release(&island->pairs, (uint32_t)sizeof(VectorQuadWords));
    simulation_list_release(&island->constraints, (uint32_t)sizeof(uint32_t));
    simulation_list_release(&island->actions, (uint32_t)sizeof(uint32_t));
    simulation_list_release(&island->bodies, (uint32_t)sizeof(uint32_t));
    island->pair_listener = ISLAND_LISTENER_BASE;
    island->vtable = ISLAND_BASE_VTABLE;
}

/* thiscall; plain ret; the caller (0x000C5780, the deleting destructor) reads no result. The exception
 * record is laid out as the scratch arrays', with another word below it. */
void memory_glue_island_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x04u) = 7;
    GUEST_U32(entry - 0x08u) = ISLAND_HANDLER_VA;
    g_esp = entry - 0x1Cu;
    island_destroy(GUEST(SimulationIsland, self));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

/* the two vtable words and up to seven frees in a row (memory_free_many_writes) */
int memory_writes_island_destroy(GuestRange *out, int max)
{
    const SimulationIsland *island = GUEST(const SimulationIsland, g_ecx);
    const SimulationList *list[7] = { &island->pairs_0x8C, &island->pairs_0x80, &island->waiting, &island->pairs,
                                      &island->constraints, &island->actions, &island->bodies };
    uint32_t block[7];
    int count = 0, n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SimulationIsland, pair_listener), sizeof(uint32_t));
    for (int i = 0; i < 7; i++)
        if ((int32_t)list[i]->capacity >= 0)
            block[count++] = list[i]->block;
    if (count == 0)
        return n;
    if (GUEST(const MemoryManagerVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)))->release != VECTOR_FREE_VA)
        return -1;
    return memory_free_many_writes(out, max, n, block, count);
}

/* 0x000C13C0, 0x000C5780: deleting destructors of two more counted objects: the placement cache of a body
 * (0x000C1400 constructs it) and a group of bodies. */
#define ENGINE_OBJECT_DESTROY_VA 0x000C13F0u
#define ISLAND_DESTROY_VA        0x000C4BE0u
#define PLACEMENT_CACHE_TAG      0x26u
#define ISLAND_TAG               0x2Du

static uint32_t placement_cache_delete(uint32_t self, uint32_t flags)
{
    return physics_object_delete(self, ENGINE_OBJECT_DESTROY_VA, PLACEMENT_CACHE_TAG, flags);
}

static uint32_t island_delete(uint32_t self, uint32_t flags)
{
    return physics_object_delete(self, ISLAND_DESTROY_VA, ISLAND_TAG, flags);
}

/* Both: thiscall (flags); ret 4; one saved register; eax = the object. */
void memory_glue_placement_cache_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    const uint32_t self = placement_cache_delete(g_ecx, flags);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

void memory_glue_island_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    const uint32_t self = island_delete(g_ecx, flags);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* 0x000B8FE0: the deleting destructor (slot +0x00 of the vtable 0x00231098) of a table made of blocks. */
#define BLOCK_TABLE_DESTROY_VA 0x000B9010u       /* thiscall () */
#define BLOCK_TABLE_TAG        0x13u

static uint32_t block_table_object_delete(uint32_t self, uint32_t flags)
{
    return physics_object_delete(self, BLOCK_TABLE_DESTROY_VA, BLOCK_TABLE_TAG, flags);
}

/* thiscall (flags), ret 4, one saved register; the object. How many blocks go back is not bounded:
 * memory_writes_decline. */
void memory_glue_block_table_object_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = block_table_object_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* the vtable word and the free of the object; -1 for one that has a name (memory_writes_engine_object_destroy) */
int memory_writes_placement_cache_delete(GuestRange *out, int max)
{
    if (GUEST(const CountedPhysicsObject, g_ecx)->bytes & OBJECT_HAS_NAME)
        return -1;
    return memory_writes_physics_object_delete(out, max);
}

/* up to eight frees, one after the other: where the later ones write depends on the earlier ones */
int memory_writes_decline_island_delete(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x000C7DE0, 0x000C7E30: set the first or the second body of a constraint: the new one gains a reference
 * and has the constraint in its list at +0x88, the old one gives both up. */
#define BODY_CONSTRAINT_ADD_VA  0x000BB1A0u  /* thiscall (constraint) */
#define BODY_CONSTRAINT_DROP_VA 0x000BB050u  /* thiscall (constraint) */
typedef struct { uint32_t delete_self; } CountedPhysicsVtable;                        /* +0x00  (1: free it) */

static void constraint_set_body(uint32_t constraint_va, int side, uint32_t body_va)
{
    static const uint32_t k_free_it = 1;
    SimulationConstraint *constraint = GUEST(SimulationConstraint, constraint_va);
    if (body_va) {
        GUEST(CountedPhysicsObject, body_va)->uses++;
        guest_thiscall(BODY_CONSTRAINT_ADD_VA, body_va, 1, &constraint_va);
    }
    if (constraint->body[side]) {
        guest_thiscall(BODY_CONSTRAINT_DROP_VA, constraint->body[side], 1, &constraint_va);
        const uint32_t old_va = constraint->body[side];
        CountedPhysicsObject *old = GUEST(CountedPhysicsObject, old_va);
        if (--old->uses == 0)
            guest_thiscall(GUEST(const CountedPhysicsVtable, old->vtable)->delete_self, old_va, 1, &k_free_it);
    }
    constraint->body[side] = body_va;
}

static void constraint_set_first_body(uint32_t constraint_va, uint32_t body_va)  { constraint_set_body(constraint_va, 0, body_va); }
static void constraint_set_second_body(uint32_t constraint_va, uint32_t body_va) { constraint_set_body(constraint_va, 1, body_va); }

/* both: thiscall (body); ret 4; two saved registers; neither caller reads a result */
void memory_glue_constraint_set_first_body(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0);
    g_esp = entry - 8u;
    constraint_set_first_body(g_ecx, body);
    g_esp = entry;
    guest_return(4);
}

void memory_glue_constraint_set_second_body(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0);
    g_esp = entry - 8u;
    constraint_set_second_body(g_ecx, body);
    g_esp = entry;
    guest_return(4);
}

/* what taking on a body writes in the body: its count and its list */
static int body_constraint_add_ranges(GuestRange *out, int max, uint32_t body_va)
{
    const int n = word_vector_append_ranges(out, max, body_va + (uint32_t)offsetof(FourListOwner, list_0x88));
    return add_write_range(out, max, n, body_va + (uint32_t)offsetof(CountedPhysicsObject, uses), sizeof(uint16_t));
}

/* The constraint's word and the new body's. -1 when there is an old body, which may be deleted: both
 * callers (0x000C6C90, 0x00184480) are constructors and have just set the word to 0. */
static int constraint_set_body_ranges(GuestRange *out, int max, int side)
{
    const uint32_t body = guest_arg(0);
    if (GUEST(const SimulationConstraint, g_ecx)->body[side])
        return -1;
    const int n = body ? body_constraint_add_ranges(out, max, body) : 0;
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SimulationConstraint, body) + (uint32_t)side * (uint32_t)sizeof(uint32_t),
                           sizeof(uint32_t));
}

int memory_writes_constraint_set_first_body(GuestRange *out, int max)  { return constraint_set_body_ranges(out, max, 0); }
int memory_writes_constraint_set_second_body(GuestRange *out, int max) { return constraint_set_body_ranges(out, max, 1); }

/* 0x000C7E90: construct a constraint between the two bodies its description names (vtable 0x002328E0). The
 * original has constraint_set_body written out twice. */
#define CONSTRAINT_VTABLE          0x002328E0u
#define CONSTRAINT_LISTENER_VTABLE 0x002328D0u
#define CONSTRAINT_HANDLER_VA      0x001ABB53u
typedef struct { uint32_t body[2], value_0x18; } ConstraintDescription;

static void constraint_construct(uint32_t self, uint32_t description_va)
{
    const ConstraintDescription *from = GUEST(const ConstraintDescription, description_va);
    SimulationConstraint *constraint = GUEST(SimulationConstraint, self);
    constraint->uses = 1;
    constraint->vtable = CONSTRAINT_VTABLE;
    constraint->listener = CONSTRAINT_LISTENER_VTABLE;
    constraint->island = 0;
    constraint->body[0] = constraint->body[1] = 0;
    constraint_set_body(self, 0, from->body[0]);
    constraint_set_body(self, 1, from->body[1]);
    constraint->unknown_0x18 = from->value_0x18;
}

/* thiscall (description); ret 4; the scratch arrays' frame with another handler and two more saved
 * registers. The result is the object; none of the five callers, all constructors of a class built on
 * this one, reads it. */
void memory_glue_constraint_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, description = guest_arg(0);
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x04u) = 1;
    GUEST_U32(entry - 0x08u) = CONSTRAINT_HANDLER_VA;
    g_esp = entry - 0x20u;
    constraint_construct(self, description);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(4);
}

/* The object, and for each body its count and its list. -1 for a constraint of a body with itself, whose
 * list would grow twice, and as two_vector_append_ranges has it. */
int memory_writes_constraint_construct(GuestRange *out, int max)
{
    const ConstraintDescription *from = GUEST(const ConstraintDescription, guest_arg(0));
    const uint32_t a = from->body[0], b = from->body[1], uses = (uint32_t)offsetof(CountedPhysicsObject, uses);
    const uint32_t list = (uint32_t)offsetof(FourListOwner, list_0x88), word = (uint32_t)sizeof(uint32_t);
    int n = 0;
    if (a && b) {
        n = a == b ? -1 : two_vector_append_ranges(out, max, a + list, word, b + list, word);
        n = add_write_range(out, max, n, a + uses, sizeof(uint16_t));
        n = add_write_range(out, max, n, b + uses, sizeof(uint16_t));
    } else if (a || b) {
        n = body_constraint_add_ranges(out, max, a ? a : b);
    }
    return add_write_range(out, max, n, g_ecx, sizeof(SimulationConstraint));
}

/* 0x000C7A00 (from 0x000C7A60, a new contact point): put a byte in the first free place of a list, looking
 * from the end: a place that holds 0xFF is free. Without one the list gets longer. Returns the place. */
#define BYTE_PLACE_FREE 0xFFu

static int32_t byte_list_free_place(const WordVector *list)
{
    const uint8_t *byte = GUEST(const uint8_t, list->block);
    int32_t i = (int32_t)list->count - 1;
    while (i >= 0 && byte[i] != BYTE_PLACE_FREE)
        i--;
    return i;
}

static int32_t byte_list_put(uint32_t list_va, uint8_t value)
{
    WordVector *list = GUEST(WordVector, list_va);
    const int32_t place = byte_list_free_place(list);
    if (place >= 0) {
        GUEST(uint8_t, list->block)[place] = value;
        return place;
    }
    if (word_vector_full(list)) {
        const uint32_t args[2] = { list_va, (uint32_t)sizeof(uint8_t) };
        guest_thiscall(VECTOR_RESERVE_DOUBLE_VA, 0, 2, args);
    }
    GUEST(uint8_t, list->block)[list->count] = value;
    list->count++;
    return (int32_t)list->count - 1;
}

/* thiscall (value: the low byte counts); ret 4; one saved register; the result is the place. The doubling
 * takes no `this`. */
void memory_glue_byte_list_put(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = (uint32_t)byte_list_put(g_ecx, (uint8_t)value);
    g_esp = entry;
    guest_return(4);
}

int memory_writes_byte_list_put(GuestRange *out, int max)
{
    const WordVector *list = GUEST(const WordVector, g_ecx);
    const int32_t place = byte_list_free_place(list);
    return place >= 0 ? add_write_range(out, max, 0, list->block + (uint32_t)place, 1)
                      : vector_append_ranges(out, max, g_ecx, (uint32_t)sizeof(uint8_t));
}

/* 0x000B9C70: a copy of a string in a block of its own from the memory manager. A refused allocation is
 * not looked for: the copy would go to address 0 (kept). */
typedef struct { uint32_t allocate_string; } StringManagerVtable;                    /* +0x00  (size, tag) */

static uint32_t string_duplicate(uint32_t string_va)
{
    const char *string = GUEST(const char, string_va);
    const uint32_t bytes = (uint32_t)strlen(string) + 1u, args[2] = { bytes, SHARED_STRING_TAG };
    const uint32_t manager = GUEST_U32(VECTOR_MGR_VA), vtable = GUEST_U32(manager);
    const uint32_t copy = guest_call(GUEST(const StringManagerVtable, vtable)->allocate_string, manager, vtable, 2, args);
    memcpy(GUEST(char, copy), string, bytes);
    return copy;
}

/* cdecl (string); two saved registers; plain ret; the result is the copy */
void memory_glue_string_duplicate(void)
{
    const uint32_t entry = g_esp, string = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = string_duplicate(string);
    g_esp = entry;
    guest_return(0);
}

/* The allocation and the copy; -1 for another manager and when no free block fits. */
int memory_writes_string_duplicate(GuestRange *out, int max)
{
    const uint32_t bytes = (uint32_t)strlen(GUEST(const char, guest_arg(0))) + 1u + VECTOR_BLOCK_EXTRA;
    const uint32_t heap = context_stack()->current;
    uint32_t bucket, block;
    if (GUEST(const StringManagerVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)))->allocate_string != VECTOR_ALLOC_VA || !heap)
        return -1;
    const Heap *h = GUEST(const Heap, heap);
    if (!h->first_block || !heap_find_fit(h, heap_request_size(bytes, 0x10u), &bucket, &block))
        return -1;
    return memory_alloc_16_object_writes(out, max, 0, bytes);
}

/* 0x00095D50: insert a run of words into a vector before `position`. Each word goes in on its own,
 * and is read before room is made for it; the place is found again from its number each time,
 * for the vector may have moved. *out gets the place after the last one. */
typedef struct { uint32_t count, capacity, data; } InsertVector;           /* +0x08  uint32_t[] */

static void word_vector_insert_run(uint32_t vector_va, uint32_t out, uint32_t position, uint32_t first, uint32_t last)
{
    const uint32_t word = (uint32_t)sizeof(uint32_t);
    const InsertVector *vector = GUEST(const InsertVector, vector_va);
    for (uint32_t from = first; from != last; from += word) {
        const uint32_t offset = (uint32_t)((int32_t)(position - vector->data) >> 2) * word;
        const uint32_t value = GUEST_U32(from), room[2] = { position + word, position };
        guest_thiscall(VECTOR_SHIFT_INSERT_VA, vector_va, 2, room);
        if (vector->data + offset)               /* placement construct: skips address 0 */
            GUEST_U32(vector->data + offset) = value;
        position = vector->data + offset + word;
    }
    GUEST_U32(out) = position;
}

/* thiscall (out, position, first, last), ret 16, four saved registers; the result is `out` */
void memory_glue_word_vector_insert_run(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    const uint32_t position = guest_arg(1), first = guest_arg(2), last = guest_arg(3);
    g_esp = entry - 16u;
    word_vector_insert_run(g_ecx, out, position, first, last);
    g_esp = entry;
    g_eax = out;
    guest_return(16);
}

/* 0x00095EE0: keep a copy of a 24-byte record: a new block holding it is added to the list at
 * +0x08, unless the keeper is closed (+0x14). When there is no memory, 0 is added (kept). */
#define RECORD_ALLOC_VA  0x0006B6F0u   /* cdecl (bytes) -> the block, or 0 */
#define RECORD_APPEND_VA 0x00095DC0u   /* thiscall on the vector: (place out, value): vector_append_at */
typedef struct { uint32_t word[6]; } KeptRecord;
typedef struct {
    uint8_t    unknown_0x00[8];
    InsertVector records;          /* +0x08  KeptRecord *[] */
    uint8_t    is_closed;        /* +0x14 */
} RecordKeeper;
_Static_assert(offsetof(RecordKeeper, records) == 0x08, "RecordKeeper layout");
_Static_assert(offsetof(RecordKeeper, is_closed) == 0x14, "RecordKeeper layout");

/* `argument` is the argument's place, which the append reports the new place into (kept) */
static void record_keeper_add(uint32_t keeper, uint32_t record, uint32_t argument)
{
    const uint32_t bytes = (uint32_t)sizeof(KeptRecord);
    if (GUEST(const RecordKeeper, keeper)->is_closed)
        return;
    const uint32_t copy = guest_call(RECORD_ALLOC_VA, 0, 0, 1, &bytes);
    if (copy)
        *GUEST(KeptRecord, copy) = *GUEST(const KeptRecord, record);
    const uint32_t append[2] = { argument, copy };
    guest_thiscall(RECORD_APPEND_VA, keeper + (uint32_t)offsetof(RecordKeeper, records), 2, append);
}

/* thiscall, one argument, ret 4, one saved register; no result */
void memory_glue_record_keeper_add(void)
{
    const uint32_t entry = g_esp, record = guest_arg(0);
    g_esp = entry - 4u;
    record_keeper_add(g_ecx, record, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0009E360: put a message at a place in a vector of messages kept by value, which may move it: *out gets where it went. */
#define MESSAGES_OPEN_GAP_VA 0x0009E1A0u     /* thiscall (the gap's end, its start): moves the rest up; not readable yet */
#define KEPT_MESSAGE_VTABLE  0x00229C38u
typedef struct { uint32_t vtable, kind, value[3]; } KeptMessage;
_Static_assert(sizeof(KeptMessage) == 0x14, "KeptMessage size");

static void message_vector_insert(uint32_t vector_va, uint32_t out, uint32_t position, uint32_t message_va)
{
    const uint32_t size = (uint32_t)sizeof(KeptMessage);
    const InsertVector *vector = GUEST(const InsertVector, vector_va);
    const uint32_t offset = (uint32_t)((int32_t)(position - vector->data) / (int32_t)size) * size;
    const uint32_t gap[2] = { position + size, position };
    guest_thiscall(MESSAGES_OPEN_GAP_VA, vector_va, 2, gap);
    const uint32_t place = vector->data + offset;
    if (place) {                             /* placement construct: skips address 0 */
        KeptMessage *made = GUEST(KeptMessage, place);
        const KeptMessage *message = GUEST(const KeptMessage, message_va);
        made->vtable = KEPT_MESSAGE_VTABLE;
        made->kind = message->kind;
        for (int i = 0; i < 3; i++)
            made->value[i] = message->value[i];
    }
    GUEST_U32(out) = vector->data + offset;
}

/* thiscall (out, position, message), ret 12, three saved registers; the result is `out`. The vector may move:
 * memory_writes_decline. */
void memory_glue_message_vector_insert(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), position = guest_arg(1), message = guest_arg(2);
    g_esp = entry - 12u;
    message_vector_insert(g_ecx, out, position, message);
    g_esp = entry;
    g_eax = out;
    guest_return(12);
}

/* ------------------------------------------ copies of word vectors, and appends */

/* 0x0003A8C0: append a value to a dword vector, by inserting it at the end (vector_insert_at).
 * Returns place_out, which gets where it went. */
#define VECTOR_INSERT_AT_VA 0x00038A20u      /* thiscall (place out, position, value) */

static uint32_t vector_append_by_insert(uint32_t vec, uint32_t place_out, uint32_t value)
{
    const uint32_t end = vector_element(vec, (int32_t)GUEST(const StoredVector, vec)->count);
    const uint32_t args[3] = { place_out, end, value };
    guest_thiscall(VECTOR_INSERT_AT_VA, vec, 3, args);
    return place_out;
}

/* thiscall (place out, value), ret 8, one saved register; place_out is the result.
 * memory_writes_vector_append_at has the same ranges for the same arguments. */
void memory_glue_vector_append_by_insert(void)
{
    const uint32_t entry = g_esp, place_out = guest_arg(0), value = guest_arg(1);
    g_esp = entry - 4u;
    g_eax = vector_append_by_insert(g_ecx, place_out, value);
    g_esp = entry;
    guest_return(8);
}

/* 0x00037340: construct a small record: a zero, and a dword vector holding one zero. */
typedef struct { uint32_t unknown_0x00; StoredVector words; } SeededVector;                /* +0x04 */
_Static_assert(offsetof(SeededVector, words) == 0x04, "SeededVector layout");

static uint32_t seeded_vector_construct(uint32_t self)
{
    SeededVector *record = GUEST(SeededVector, self);
    record->unknown_0x00 = 0;
    stored_vector_init(&record->words, NO_PASSING_VALUE, VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
    vector_append(self + (uint32_t)offsetof(SeededVector, words), 0);
    return self;
}

/* thiscall, three saved registers, plain ret; the object is the result */
void memory_glue_seeded_vector_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = seeded_vector_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The new block has room for the one value, so it never grows. */
int memory_writes_seeded_vector_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(SeededVector));
    return memory_alloc_16_object_writes(out, max, n, VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES);
}

/* 0x00012360, 0x00039320, 0x0003A5F0: a new dword vector filled with a copy of some words: those of a
 * counted list (its words follow the count); those of another object of the 0x00228A70 class; and those
 * of a vector, for a new object of that class. The insert reports where it ended into the argument's own
 * place, `argument` (kept). */
#define WORDS_INSERT_VA   0x0006EA40u        /* both: thiscall (end out, position, first, last) */
#define WORDS_INSERT_B_VA 0x00095D50u
typedef struct { uint32_t count, word[1]; } CountedWords;
typedef struct { uint32_t vtable; StoredVector words; } WordVectorObject;                  /* +0x04 */
_Static_assert(offsetof(WordVectorObject, words) == offsetof(Class228A70, array), "WordVectorObject layout");

static void word_vector_start(uint32_t vector_va)
{
    stored_vector_init(GUEST(StoredVector, vector_va), NO_PASSING_VALUE, VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
}

static void word_vector_fill(uint32_t vector_va, uint32_t insert_va, uint32_t argument, uint32_t first, uint32_t count)
{
    const uint32_t args[4] = { argument, GUEST(const StoredVector, vector_va)->block, first, first + count * VECTOR_DWORD_BYTES };
    guest_thiscall(insert_va, vector_va, 4, args);
}

static uint32_t vector_of_counted_words(uint32_t vector_va, uint32_t list_va, uint32_t argument)
{
    word_vector_start(vector_va);
    word_vector_fill(vector_va, WORDS_INSERT_VA, argument, list_va + (uint32_t)offsetof(CountedWords, word),
                     GUEST(const CountedWords, list_va)->count);
    return vector_va;
}

static uint32_t word_vector_object_of(uint32_t self, const StoredVector *source, uint32_t argument)
{
    const uint32_t words = self + (uint32_t)offsetof(WordVectorObject, words);
    GUEST(WordVectorObject, self)->vtable = VTABLE_228A70;
    word_vector_start(words);
    word_vector_fill(words, WORDS_INSERT_B_VA, argument, source->block, source->count);
    return self;
}

/* thiscall (list), ret 4, one saved register; the vector is the result. All three fill a vector that grows
 * by itself when there are more than seven words, any number of times: objects_writes_decline. */
void memory_glue_vector_of_counted_words(void)
{
    const uint32_t entry = g_esp, list = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = vector_of_counted_words(g_ecx, list, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* thiscall (the object to copy), ret 4, three saved registers; the new object is the result */
void memory_glue_word_vector_object_copy(void)
{
    const uint32_t entry = g_esp, source = guest_arg(0);
    g_esp = entry - 12u;
    g_eax = word_vector_object_of(g_ecx, &GUEST(const WordVectorObject, source)->words, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* thiscall (the vector to copy); as the last one */
void memory_glue_word_vector_object_from_vector(void)
{
    const uint32_t entry = g_esp, source = guest_arg(0);
    g_esp = entry - 12u;
    g_eax = word_vector_object_of(g_ecx, GUEST(const StoredVector, source), entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* ------------------------------------------ four tables of records by key
 *
 * An object of the 0x00228A60 family keeps four vectors of records {key, value}, a class of value for
 * each (vtables 0x00228A30, 0x00228A40, 0x00228A50 and 0x00228A70: five words, two, one, and a dword
 * vector). */
#define VTABLE_KEYED_FIVE   0x00228A30u
#define VTABLE_KEYED_PAIR   0x00228A40u
#define VTABLE_KEYED_WORD   0x00228A50u
#define KEYED_VALUE_DESTROY_VA  0x0003A510u  /* thiscall (): puts the base vtable back */
#define KEYED_NOTHING_VA        0x00029B30u  /* thiscall (): a destructor that does nothing */
typedef struct { uint32_t key, vtable, value[5]; } KeyedFive;                              /* +0x04 */
typedef struct { uint32_t key, vtable, value[2]; } KeyedPair;
typedef struct { uint32_t key, vtable, value[1]; } KeyedWord;
typedef struct { uint32_t word[4]; uint8_t flag[2]; } FlaggedRecord20;                     /* +0x10 */
_Static_assert(sizeof(KeyedFive) == 0x1C && sizeof(KeyedPair) == 0x10 && sizeof(KeyedWord) == 0x0C, "keyed record sizes");
_Static_assert(sizeof(FlaggedRecord20) == 0x14, "FlaggedRecord20 size");

/* What growing a vector of one kind of record takes: its size, how to copy one into raw memory, and the
 * destructor of the old one's part at `destroyed_part`. */
typedef struct {
    uint32_t bytes;
    void (*copy)(uint32_t to, uint32_t from);
    uint32_t destroy_va, destroyed_part;
} RecordKind;

static void flagged_record20_copy(uint32_t to, uint32_t from)          /* the last two bytes are left alone */
{
    memcpy(GUEST(uint8_t, to), GUEST(const uint8_t, from), offsetof(FlaggedRecord20, flag) + 2);
}

static void keyed_five_copy(uint32_t to_va, uint32_t from_va)          /* the vtable is stored, not copied */
{
    KeyedFive *to = GUEST(KeyedFive, to_va);
    const KeyedFive *from = GUEST(const KeyedFive, from_va);
    to->key = from->key;
    to->vtable = VTABLE_KEYED_FIVE;
    memcpy(to->value, from->value, sizeof to->value);
}

static void keyed_pair_copy(uint32_t to_va, uint32_t from_va)
{
    KeyedPair *to = GUEST(KeyedPair, to_va);
    const KeyedPair *from = GUEST(const KeyedPair, from_va);
    to->key = from->key;
    to->vtable = VTABLE_KEYED_PAIR;
    memcpy(to->value, from->value, sizeof to->value);
}

static void keyed_word_copy(uint32_t to_va, uint32_t from_va)
{
    KeyedWord *to = GUEST(KeyedWord, to_va);
    const KeyedWord *from = GUEST(const KeyedWord, from_va);
    to->key = from->key;
    to->vtable = VTABLE_KEYED_WORD;
    to->value[0] = from->value[0];
}

/* Room for `add` more records, as counted_vector_grow makes it; each old record is destroyed once it is
 * copied. `moved` is the argument's own place, which counts the records (kept). */
static void record_vector_grow(CountedVector *v, uint32_t add, const RecordKind *kind, int32_t *moved)
{
    const uint32_t need = (uint32_t)v->count + add;
    if (v->capacity >= (int32_t)need)
        return;
    const uint32_t capacity = vector_grown_capacity((uint32_t)v->capacity, need), bytes = capacity * kind->bytes;
    const uint32_t block = guest_call(VECTOR_GROW_ALLOC_VA, 0, 0, 1, &bytes);
    for (*moved = 0; *moved < v->count; ++*moved) {
        const uint32_t at = (uint32_t)*moved * kind->bytes;
        if (block + at)
            kind->copy(block + at, v->block + at);
        guest_thiscall(kind->destroy_va, v->block + at + kind->destroyed_part, 0, NULL);
    }
    game_free(v->block);
    v->capacity = (int32_t)capacity;
    v->block = block;
}

/* 0x000361D0, 0x000382E0, 0x000383C0, 0x00038490: room for more 20-byte records, and for more of each of
 * the first three kinds of keyed record. */
static void flagged_vector20_ensure(CountedVector *v, uint32_t add, int32_t *moved)
{
    static const RecordKind kind = { sizeof(FlaggedRecord20), flagged_record20_copy, KEYED_NOTHING_VA, 0 };
    record_vector_grow(v, add, &kind, moved);
}

static void keyed_five_vector_ensure(CountedVector *v, uint32_t add, int32_t *moved)
{
    static const RecordKind kind = { sizeof(KeyedFive), keyed_five_copy, KEYED_VALUE_DESTROY_VA, offsetof(KeyedFive, vtable) };
    record_vector_grow(v, add, &kind, moved);
}

static void keyed_pair_vector_ensure(CountedVector *v, uint32_t add, int32_t *moved)
{
    static const RecordKind kind = { sizeof(KeyedPair), keyed_pair_copy, KEYED_VALUE_DESTROY_VA, offsetof(KeyedPair, vtable) };
    record_vector_grow(v, add, &kind, moved);
}

static void keyed_word_vector_ensure(CountedVector *v, uint32_t add, int32_t *moved)
{
    static const RecordKind kind = { sizeof(KeyedWord), keyed_word_copy, KEYED_VALUE_DESTROY_VA, offsetof(KeyedWord, vtable) };
    record_vector_grow(v, add, &kind, moved);
}

/* All four: thiscall (add), ret 4, a local and two saved registers at the allocation; the one caller of
 * each reads no result */
void memory_glue_flagged_vector20_ensure(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    g_esp = entry - 12u;
    flagged_vector20_ensure(GUEST(CountedVector, g_ecx), add, GUEST(int32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

void memory_glue_keyed_five_vector_ensure(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    g_esp = entry - 12u;
    keyed_five_vector_ensure(GUEST(CountedVector, g_ecx), add, GUEST(int32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

void memory_glue_keyed_pair_vector_ensure(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    g_esp = entry - 12u;
    keyed_pair_vector_ensure(GUEST(CountedVector, g_ecx), add, GUEST(int32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

void memory_glue_keyed_word_vector_ensure(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    g_esp = entry - 16u;
    keyed_word_vector_ensure(GUEST(CountedVector, g_ecx), add, GUEST(int32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* What counted_vector_grow_ranges says (with its -1s), the argument's place, and for a vector that grows
 * the old records, whose vtables the destructor stores before the block is freed. */
static int record_vector_grow_ranges(GuestRange *out, int max, uint32_t record_bytes)
{
    const CountedVector *v = GUEST(const CountedVector, g_ecx);
    int n = counted_vector_grow_ranges(out, max, g_ecx, guest_arg(0), record_bytes);
    n = n < 0 ? -1 : add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    if (v->capacity >= (int32_t)((uint32_t)v->count + guest_arg(0)) || v->count <= 0)
        return n;
    return add_write_range(out, max, n, v->block, (uint32_t)v->count * record_bytes);
}

int memory_writes_flagged_vector20_ensure(GuestRange *out, int max)  { return record_vector_grow_ranges(out, max, sizeof(FlaggedRecord20)); }
int memory_writes_keyed_five_vector_ensure(GuestRange *out, int max) { return record_vector_grow_ranges(out, max, sizeof(KeyedFive)); }
int memory_writes_keyed_pair_vector_ensure(GuestRange *out, int max) { return record_vector_grow_ranges(out, max, sizeof(KeyedPair)); }
int memory_writes_keyed_word_vector_ensure(GuestRange *out, int max) { return record_vector_grow_ranges(out, max, sizeof(KeyedWord)); }

/* 0x00036490, 0x00038A70, 0x00038BF0, 0x00038D30: open a gap in a vector of each of the four kinds: as many
 * records as lie between `position` and `end_of_gap`, at `position`. The records after it move up: the last
 * ones are constructed in the raw memory past the end, the others assigned over their neighbours, and the
 * ones left standing in the gap destroyed. A gap longer than what follows it moves records from before the
 * position too (kept: the callers open one record at a time). */
#define FLAGGED_VECTOR20_ENSURE_VA 0x000361D0u   /* all four: thiscall (add) */
#define KEYED_FIVE_ENSURE_VA       0x000382E0u
#define KEYED_PAIR_ENSURE_VA       0x000383C0u
#define KEYED_WORD_ENSURE_VA       0x00038490u
typedef struct {
    RecordKind record;
    uint32_t   ensure_va;
    bool       keyed;            /* assigning one leaves its vtable alone */
} GapKind;
typedef struct { uint32_t gap, constructed; int32_t assigned; } GapPlan;

/* a whole number of records; the 16-byte ones are counted with a shift, which rounds down */
static int32_t records_in_span(uint32_t from, uint32_t to, uint32_t bytes)
{
    const int32_t span = (int32_t)(to - from);
    return bytes == sizeof(KeyedPair) ? span >> 4 : span / (int32_t)bytes;
}

static GapPlan gap_plan(const CountedVector *v, uint32_t end_of_gap, uint32_t position, uint32_t bytes)
{
    const int32_t gap = records_in_span(position, end_of_gap, bytes);
    const int32_t after = records_in_span(position, v->block + (uint32_t)v->count * bytes, bytes);
    return after > 0 ? (GapPlan){ (uint32_t)gap, (uint32_t)gap, after - gap } : (GapPlan){ (uint32_t)gap, 0, 0 };
}

static void keyed_record_assign(uint32_t to, uint32_t from, uint32_t bytes)
{
    const size_t value = offsetof(KeyedWord, value);
    *GUEST(uint32_t, to) = *GUEST(const uint32_t, from);                       /* the key */
    memcpy(GUEST(uint8_t, to) + value, GUEST(const uint8_t, from) + value, bytes - value);
}

/* `constructed` and `assigned` are the arguments' own places, which hold the two counts; the second counts
 * down to 0 as the records are assigned (kept). */
static void record_vector_open_gap(uint32_t vector_va, const GapKind *kind, const GapPlan *plan,
                                   int32_t *constructed, int32_t *assigned)
{
    CountedVector *v = GUEST(CountedVector, vector_va);
    const uint32_t bytes = kind->record.bytes;

    *constructed = (int32_t)plan->constructed;
    *assigned = plan->assigned;
    guest_thiscall(kind->ensure_va, vector_va, 1, &plan->gap);
    uint32_t from = (uint32_t)v->count - 1u;
    for (int32_t i = 0; i < (int32_t)plan->constructed; i++, from--) {
        const uint32_t to = v->block + (from + plan->gap) * bytes;
        if (to)
            kind->record.copy(to, v->block + from * bytes);
    }
    for (; *assigned > 0; --*assigned, from--) {
        if (kind->keyed)
            keyed_record_assign(v->block + (from + plan->gap) * bytes, v->block + from * bytes, bytes);
        else
            kind->record.copy(v->block + (from + plan->gap) * bytes, v->block + from * bytes);
    }
    v->count += (int32_t)plan->gap;
    for (int32_t i = 0; i < (int32_t)plan->constructed; i++)
        guest_thiscall(kind->record.destroy_va, v->block + (from + 1u + (uint32_t)i) * bytes + kind->record.destroyed_part, 0, NULL);
}

static void flagged_vector20_open_gap(uint32_t vector_va, uint32_t end_of_gap, uint32_t position, int32_t *constructed, int32_t *assigned)
{
    static const GapKind kind = { { sizeof(FlaggedRecord20), flagged_record20_copy, KEYED_NOTHING_VA, 0 }, FLAGGED_VECTOR20_ENSURE_VA, false };
    const GapPlan plan = gap_plan(GUEST(const CountedVector, vector_va), end_of_gap, position, sizeof(FlaggedRecord20));
    record_vector_open_gap(vector_va, &kind, &plan, constructed, assigned);
}

static void keyed_five_vector_open_gap(uint32_t vector_va, uint32_t end_of_gap, uint32_t position, int32_t *constructed, int32_t *assigned)
{
    static const GapKind kind = { { sizeof(KeyedFive), keyed_five_copy, KEYED_VALUE_DESTROY_VA, offsetof(KeyedFive, vtable) }, KEYED_FIVE_ENSURE_VA, true };
    const GapPlan plan = gap_plan(GUEST(const CountedVector, vector_va), end_of_gap, position, sizeof(KeyedFive));
    record_vector_open_gap(vector_va, &kind, &plan, constructed, assigned);
}

static void keyed_pair_vector_open_gap(uint32_t vector_va, uint32_t end_of_gap, uint32_t position, int32_t *constructed, int32_t *assigned)
{
    static const GapKind kind = { { sizeof(KeyedPair), keyed_pair_copy, KEYED_VALUE_DESTROY_VA, offsetof(KeyedPair, vtable) }, KEYED_PAIR_ENSURE_VA, true };
    const GapPlan plan = gap_plan(GUEST(const CountedVector, vector_va), end_of_gap, position, sizeof(KeyedPair));
    record_vector_open_gap(vector_va, &kind, &plan, constructed, assigned);
}

static void keyed_word_vector_open_gap(uint32_t vector_va, uint32_t end_of_gap, uint32_t position, int32_t *constructed, int32_t *assigned)
{
    static const GapKind kind = { { sizeof(KeyedWord), keyed_word_copy, KEYED_VALUE_DESTROY_VA, offsetof(KeyedWord, vtable) }, KEYED_WORD_ENSURE_VA, true };
    const GapPlan plan = gap_plan(GUEST(const CountedVector, vector_va), end_of_gap, position, sizeof(KeyedWord));
    record_vector_open_gap(vector_va, &kind, &plan, constructed, assigned);
}

/* All four: thiscall (end of the gap, position), ret 8; two locals and four saved registers. The one caller
 * of each reads no result. Which argument's place holds which count differs. */
void memory_glue_flagged_vector20_open_gap(void)
{
    const uint32_t entry = g_esp, end_of_gap = guest_arg(0), position = guest_arg(1);
    g_esp = entry - 24u;
    flagged_vector20_open_gap(g_ecx, end_of_gap, position, GUEST(int32_t, entry + 8u), GUEST(int32_t, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

void memory_glue_keyed_five_vector_open_gap(void)
{
    const uint32_t entry = g_esp, end_of_gap = guest_arg(0), position = guest_arg(1);
    g_esp = entry - 24u;
    keyed_five_vector_open_gap(g_ecx, end_of_gap, position, GUEST(int32_t, entry + 4u), GUEST(int32_t, entry + 8u));
    g_esp = entry;
    guest_return(8);
}

void memory_glue_keyed_pair_vector_open_gap(void)
{
    const uint32_t entry = g_esp, end_of_gap = guest_arg(0), position = guest_arg(1);
    g_esp = entry - 24u;
    keyed_pair_vector_open_gap(g_ecx, end_of_gap, position, GUEST(int32_t, entry + 4u), GUEST(int32_t, entry + 8u));
    g_esp = entry;
    guest_return(8);
}

void memory_glue_keyed_word_vector_open_gap(void)
{
    const uint32_t entry = g_esp, end_of_gap = guest_arg(0), position = guest_arg(1);
    g_esp = entry - 24u;
    keyed_word_vector_open_gap(g_ecx, end_of_gap, position, GUEST(int32_t, entry + 8u), GUEST(int32_t, entry + 4u));
    g_esp = entry;
    guest_return(8);
}

/* The two arguments, the count, what making room writes, and the records from the gap (or the first one moved
 * or destroyed, if that is lower) to the new end, in the block they are in by then: the new one when the
 * vector grows, whose old records lose their vtables first. -1 where growing has it. */
static int record_vector_open_gap_ranges(GuestRange *out, int max, uint32_t bytes)
{
    const CountedVector *v = GUEST(const CountedVector, g_ecx);
    const GapPlan plan = gap_plan(v, guest_arg(0), guest_arg(1), bytes);
    const uint32_t count_after = (uint32_t)v->count + plan.gap;
    int n = counted_vector_grow_ranges(out, max, g_ecx, plan.gap, bytes);
    if (n < 0 || (int32_t)count_after < 0)
        return -1;
    n = add_write_range(out, max, n, g_esp + 4u, 2 * sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx, sizeof(uint32_t));
    if (v->capacity < (int32_t)count_after) {
        const uint32_t capacity = vector_grown_capacity((uint32_t)v->capacity, count_after);
        uint32_t block;
        if (v->count > 0)
            n = add_write_range(out, max, n, v->block, (uint32_t)v->count * bytes);
        if (heap_alloc_user_ptr(GUEST(const Heap, context_stack()->current), capacity * bytes, 0x10u, &block))
            n = add_write_range(out, max, n, block, count_after * bytes);
        return n;                /* else the heap's first region, declared whole, holds it */
    }
    if (!plan.constructed)
        return n;
    const int32_t position = records_in_span(v->block, guest_arg(1), bytes), lowest_moved = v->count - (int32_t)plan.gap;
    const int32_t first = lowest_moved < position ? lowest_moved : position;
    if (first < 0)
        return -1;               /* it would write before the block: a gap longer than the vector */
    return add_write_range(out, max, n, v->block + (uint32_t)first * bytes, (count_after - (uint32_t)first) * bytes);
}

int memory_writes_flagged_vector20_open_gap(GuestRange *out, int max) { return record_vector_open_gap_ranges(out, max, sizeof(FlaggedRecord20)); }
int memory_writes_keyed_five_vector_open_gap(GuestRange *out, int max) { return record_vector_open_gap_ranges(out, max, sizeof(KeyedFive)); }
int memory_writes_keyed_pair_vector_open_gap(GuestRange *out, int max) { return record_vector_open_gap_ranges(out, max, sizeof(KeyedPair)); }
int memory_writes_keyed_word_vector_open_gap(GuestRange *out, int max) { return record_vector_open_gap_ranges(out, max, sizeof(KeyedWord)); }

/* 0x000393D0: the same room for the fourth kind of keyed record, whose value is a dword vector: copying one
 * allocates, destroying the old one frees. */
#define KEYED_VECTOR_COPY_VA     0x00039320u     /* thiscall (source): word_vector_object_copy */
#define KEYED_VECTOR_DESTROY_VA  0x0003A5B0u     /* thiscall (): class_228a70_destroy */

static void keyed_dword_vector_copy(uint32_t to_va, uint32_t from_va)
{
    const uint32_t value = (uint32_t)offsetof(KeyedDwordVector, value_vtable), source = from_va + value;
    GUEST(KeyedDwordVector, to_va)->key = GUEST(const KeyedDwordVector, from_va)->key;
    guest_thiscall(KEYED_VECTOR_COPY_VA, to_va + value, 1, &source);
}

static void keyed_vector_vector_ensure(CountedVector *v, uint32_t add, int32_t *moved)
{
    static const RecordKind kind = { sizeof(KeyedDwordVector), keyed_dword_vector_copy, KEYED_VECTOR_DESTROY_VA,
                                     offsetof(KeyedDwordVector, value_vtable) };
    record_vector_grow(v, add, &kind, moved);
}

/* thiscall (add), ret 4; a local and four saved registers; the one caller reads no result. An allocation and
 * a free a record: objects_writes_decline. */
void memory_glue_keyed_vector_vector_ensure(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    g_esp = entry - 20u;
    keyed_vector_vector_ensure(GUEST(CountedVector, g_ecx), add, GUEST(int32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x00039060, 0x000390C0, 0x00039120: put a record into a table of one of the first three kinds, sorted by key, unless
 * one with its key is there already. The record comes by value and its value part is destroyed at the end. */
typedef struct {
    uint32_t record_bytes, find_va;     /* thiscall (place out, the key): lower bound */
    uint32_t insert_va;                 /* thiscall (place out, place, the record) */
} KeyedInsertKind;

static void keyed_record_insert(uint32_t table_va, uint32_t record_va, uint32_t place_va, const KeyedInsertKind *kind)
{
    const StoredVector *table = GUEST(const StoredVector, table_va);
    const uint32_t search[2] = { place_va, record_va };
    guest_thiscall(kind->find_va, table_va, 2, search);
    const uint32_t end = table->block + (uint32_t)table->count * kind->record_bytes, place = GUEST_U32(place_va);
    if (place == end || *GUEST(const int32_t, record_va) < *GUEST(const int32_t, place)) {
        const uint32_t insert[3] = { place_va, place, record_va };
        guest_thiscall(kind->insert_va, table_va, 3, insert);
    }
    guest_thiscall(KEYED_VALUE_DESTROY_VA, record_va + (uint32_t)offsetof(KeyedFive, vtable), 0, NULL);
}

static void keyed_five_add(uint32_t table_va, uint32_t record_va, uint32_t place_va)
{
    static const KeyedInsertKind kind = { sizeof(KeyedFive), 0x00037EA0u, 0x00038E80u };
    keyed_record_insert(table_va, record_va, place_va, &kind);
}

static void keyed_pair_add(uint32_t table_va, uint32_t record_va, uint32_t place_va)
{
    static const KeyedInsertKind kind = { sizeof(KeyedPair), 0x00037F30u, 0x00038F00u };
    keyed_record_insert(table_va, record_va, place_va, &kind);
}

static void keyed_word_add(uint32_t table_va, uint32_t record_va, uint32_t place_va)
{
    static const KeyedInsertKind kind = { sizeof(KeyedWord), 0x00037FC0u, 0x00038F60u };
    keyed_record_insert(table_va, record_va, place_va, &kind);
}

/* All three: thiscall, the whole record on the stack (7, 4 and 3 words, popped); the place is a local, one saved
 * register below it; no caller reads a result. Making room moves a block: memory_writes_decline. */
void memory_glue_keyed_five_add(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    GUEST_U32(entry - 4u) = g_ecx;       /* the original makes the local by pushing ecx */
    keyed_five_add(g_ecx, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(0x1C);
}

void memory_glue_keyed_pair_add(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    GUEST_U32(entry - 4u) = g_ecx;       /* the original makes the local by pushing ecx */
    keyed_pair_add(g_ecx, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(0x10);
}

void memory_glue_keyed_word_add(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    GUEST_U32(entry - 4u) = g_ecx;       /* the original makes the local by pushing ecx */
    keyed_word_add(g_ecx, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(0x0C);
}

/* 0x00039B30: put a copy of a record of the fourth kind into its table at a place: room for one is made there, and
 * the place found again in the block, which may be a new one. */
#define KEYED_VECTOR_OPEN_GAP_VA 0x000398E0u     /* thiscall (the gap's end, its start) */

static void keyed_vector_insert_at(uint32_t table_va, uint32_t place_out, uint32_t place, uint32_t record_va)
{
    const uint32_t record_bytes = (uint32_t)sizeof(KeyedDwordVector);
    const StoredVector *table = GUEST(const StoredVector, table_va);
    const uint32_t gap[2] = { place + record_bytes, place };
    const int32_t index = (int32_t)(place - table->block) / (int32_t)record_bytes;
    guest_thiscall(KEYED_VECTOR_OPEN_GAP_VA, table_va, 2, gap);
    const uint32_t room = table->block + (uint32_t)index * record_bytes;
    if (room)
        keyed_dword_vector_copy(room, record_va);
    GUEST_U32(place_out) = table->block + (uint32_t)index * record_bytes;
}

/* thiscall (place out, place, record *), ret 12; eax = the first argument; three saved registers. Copying a record
 * allocates: memory_writes_decline. */
void memory_glue_keyed_vector_insert_at(void)
{
    const uint32_t entry = g_esp, place_out = guest_arg(0), place = guest_arg(1), record_va = guest_arg(2);
    g_esp = entry - 12u;
    keyed_vector_insert_at(g_ecx, place_out, place, record_va);
    g_esp = entry;
    g_eax = place_out;
    guest_return(12);
}

/* 0x00039180: find the value kept under a key, in whichever of the four tables has it: its address, or
 * 0. The probe each search takes is a whole record with the key in it, made and destroyed around it. */
#define KEYED_FIVE_FIND_VA   0x00037CC0u     /* all four: thiscall (place out, probe) */
#define KEYED_PAIR_FIND_VA   0x00037D40u
#define KEYED_WORD_FIND_VA   0x00037DC0u
#define KEYED_VECTOR_FIND_VA 0x00037E30u
#define KEYED_VECTOR_INIT_VA 0x00039020u     /* thiscall (key): keyed_dword_vector_init */
#define WORD_VECTOR_DESTROY_VA 0x0003A5B0u   /* thiscall (): class_228a70_destroy */
#define KEYED_NO_VALUE       0xFFFFFFFFu
typedef struct {
    uint8_t      unknown_0x00[8];
    StoredVector fives;          /* +0x08  KeyedFive[] */
    StoredVector pairs;          /* +0x14 */
    StoredVector words;          /* +0x20 */
    StoredVector vectors;        /* +0x2C  KeyedDwordVector[] */
} KeyedTables;
_Static_assert(offsetof(KeyedTables, pairs) == 0x14, "KeyedTables layout");
_Static_assert(offsetof(KeyedTables, words) == 0x20, "KeyedTables layout");
_Static_assert(offsetof(KeyedTables, vectors) == 0x2C, "KeyedTables layout");
/* the frame's probe, and the argument's place, which each search is given for its answer (kept) */
typedef struct { uint32_t probe_va, place_va; } KeyedSearch;

/* Search one table with the probe as it stands; 0 when the answer is the table's end. */
static uint32_t keyed_table_search(const KeyedSearch *search, uint32_t table_va, uint32_t find_va, uint32_t record_bytes,
                                   uint32_t destroy_va)
{
    const StoredVector *table = GUEST(const StoredVector, table_va);
    const uint32_t args[2] = { search->place_va, search->probe_va };
    guest_thiscall(find_va, table_va, 2, args);
    guest_thiscall(destroy_va, search->probe_va + (uint32_t)offsetof(KeyedFive, vtable), 0, NULL);
    const uint32_t found = GUEST_U32(search->place_va);
    return found == table->block + table->count * record_bytes ? 0 : found + (uint32_t)offsetof(KeyedFive, vtable);
}

static void keyed_probe_start(uint32_t probe_va, uint32_t key, uint32_t vtable)
{
    KeyedPair *probe = GUEST(KeyedPair, probe_va);
    probe->key = key;
    guest_thiscall(KEYED_VALUE_BASE_INIT_VA, probe_va + (uint32_t)offsetof(KeyedPair, vtable), 0, NULL);
    probe->vtable = vtable;
}

static uint32_t keyed_tables_find(uint32_t tables_va, uint32_t key_va, const KeyedSearch *search)
{
    KeyedPair *probe = GUEST(KeyedPair, search->probe_va);
    uint32_t value;

    keyed_probe_start(search->probe_va, GUEST_U32(key_va), VTABLE_KEYED_FIVE);
    value = keyed_table_search(search, tables_va + (uint32_t)offsetof(KeyedTables, fives), KEYED_FIVE_FIND_VA,
                               sizeof(KeyedFive), KEYED_VALUE_DESTROY_VA);
    if (value)
        return value;
    keyed_probe_start(search->probe_va, GUEST_U32(key_va), VTABLE_KEYED_PAIR);
    probe->value[0] = KEYED_NO_VALUE;
    probe->value[1] = KEYED_NO_VALUE;
    value = keyed_table_search(search, tables_va + (uint32_t)offsetof(KeyedTables, pairs), KEYED_PAIR_FIND_VA,
                               sizeof(KeyedPair), KEYED_VALUE_DESTROY_VA);
    if (value)
        return value;
    keyed_probe_start(search->probe_va, GUEST_U32(key_va), VTABLE_KEYED_WORD);
    probe->value[0] = KEYED_NO_VALUE;
    value = keyed_table_search(search, tables_va + (uint32_t)offsetof(KeyedTables, words), KEYED_WORD_FIND_VA,
                               sizeof(KeyedWord), KEYED_VALUE_DESTROY_VA);
    if (value)
        return value;
    guest_thiscall(KEYED_VECTOR_INIT_VA, search->probe_va, 1, &key_va);
    return keyed_table_search(search, tables_va + (uint32_t)offsetof(KeyedTables, vectors), KEYED_VECTOR_FIND_VA,
                              sizeof(KeyedDwordVector), WORD_VECTOR_DESTROY_VA);
}

/* thiscall (address of the key), ret 4; the probe is the frame (0x1C bytes), three saved registers below
 * it; the value's address is the result */
void memory_glue_keyed_tables_find(void)
{
    const uint32_t entry = g_esp, key = guest_arg(0);
    const KeyedSearch search = { entry - (uint32_t)sizeof(KeyedFive), entry + 4u };
    g_esp = entry - 0x28u;
    g_eax = keyed_tables_find(g_ecx, key, &search);
    g_esp = entry;
    guest_return(4);
}

/* 0x000392D0: look every entry of an object's list of numbers up in its four tables again: an entry points at
 * a node with the key at +0x08 (-1: none), and keeps the address of the value next to it. */
#define KEYED_TABLES_FIND_VA 0x00039180u         /* thiscall (address of the key) -> address or 0 */
#define KEYED_ENTRY_SET_VA   0x00121CB0u         /* thiscall (value): the word at +0x04 */
#define KEYED_NO_KEY         0xFFFFFFFFu
typedef struct { uint8_t unknown_0x00[8]; uint32_t key; } KeyedEntryNode;                  /* +0x08 */
typedef struct { uint32_t node, value; uint8_t unknown_0x08[0x10]; } KeyedTableEntry;
typedef struct { uint8_t unknown_0x00[0x4C]; StoredVector entries; } KeyedTablesOwner;     /* +0x4C  KeyedTableEntry[] */
_Static_assert(offsetof(KeyedEntryNode, key) == 0x08, "KeyedEntryNode layout");
_Static_assert(sizeof(KeyedTableEntry) == 0x18, "KeyedTableEntry layout");
_Static_assert(offsetof(KeyedTablesOwner, entries) == 0x4C, "KeyedTablesOwner layout");

static void keyed_entries_look_up(uint32_t owner_va)
{
    const StoredVector *entries = &GUEST(const KeyedTablesOwner, owner_va)->entries;
    uint32_t at = entries->block;
    while (at != entries->block + entries->count * (uint32_t)sizeof(KeyedTableEntry)) {
        const uint32_t node = GUEST(const KeyedTableEntry, at)->node, key_va = node + (uint32_t)offsetof(KeyedEntryNode, key);
        if (GUEST(const KeyedEntryNode, node)->key != KEYED_NO_KEY) {
            const uint32_t value = guest_thiscall(KEYED_TABLES_FIND_VA, owner_va, 1, &key_va);
            guest_thiscall(KEYED_ENTRY_SET_VA, at, 1, &value);
        }
        at += (uint32_t)sizeof(KeyedTableEntry);
    }
}

/* thiscall, plain ret, two saved registers; the one caller reads no result. Every search allocates and frees:
 * objects_writes_decline. */
void memory_glue_keyed_entries_look_up(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    keyed_entries_look_up(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The argument's place, and what the last probe's own vector (seven dwords) does to the heap: one block
 * allocated and freed again. The free meets only what the allocation just left: the block, the remainder
 * it was cut from, the header after them, the lists' heads and the link before the block fitted, all of
 * which the allocation's ranges hold whole. */
int memory_writes_keyed_tables_find(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    return memory_alloc_16_writes(out, max, n, VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES);
}

/* ------------------------------------------ 0x0002EA20
 *
 * Construct an open-addressing hash table with room for at least `count` entries: a power of two of
 * slots, every one never used. The power is the exponent of the count as a float, one more when the count
 * is not a power of two itself (a count whose float rounds up gets twice what it needs: kept). */
enum { FLOAT_EXPONENT_SHIFT = 23, FLOAT_EXPONENT_BIAS = 127, NEW_SLOT_NEVER_USED = 2 };
typedef struct { uint32_t word[6]; } HashSlot24;
typedef struct {
    int32_t  mask;               /* +0x00  the number of slots less one */
    uint32_t slots;              /* +0x04  HashSlot24[] */
    uint32_t states;             /* +0x08  uint32_t[] */
    uint32_t used;               /* +0x0C */
} HashTable24;
_Static_assert(offsetof(HashTable24, used) == 0x0C, "HashTable24 layout");
_Static_assert(sizeof(HashSlot24) == 24, "HashSlot24 size");

static int32_t hash_table24_mask(uint32_t count)
{
    const float as_float = (float)(int32_t)count;
    uint32_t bits;
    memcpy(&bits, &as_float, sizeof bits);
    uint32_t power = (bits >> FLOAT_EXPONENT_SHIFT & 0xFFu) - FLOAT_EXPONENT_BIAS;
    if (count & (count - 1u))
        power++;
    return (int32_t)((1u << (power & 31u)) - 1u);                      /* a shift by the low five bits */
}

static uint32_t hash_table24_construct(uint32_t table_va, uint32_t count)
{
    HashTable24 *table = GUEST(HashTable24, table_va);
    table->mask = hash_table24_mask(count);
    const uint32_t slot_bytes = ((uint32_t)table->mask + 1u) * (uint32_t)sizeof(HashSlot24);
    table->slots = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1, &slot_bytes);
    /* both requests are popped together: the first is still there behind the second */
    const uint32_t requests[2] = { ((uint32_t)table->mask + 1u) * (uint32_t)sizeof(uint32_t), slot_bytes };
    table->states = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 2, requests);
    table->used = 0;
    for (int32_t i = 0; i <= table->mask; i++)
        GUEST(uint32_t, table->states)[i] = NEW_SLOT_NEVER_USED;
    return table_va;
}

/* thiscall (count), ret 4, a local and one saved register; the table is the result */
void memory_glue_hash_table24_construct(void)
{
    const uint32_t entry = g_esp, count = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = hash_table24_construct(g_ecx, count);
    g_esp = entry;
    guest_return(4);
}

/* The table, both allocations played forward, and the states. -1 when the states are refused: they would
 * be written at the bottom of memory. */
int memory_writes_hash_table24_construct(GuestRange *out, int max)
{
    const uint32_t slots = (uint32_t)hash_table24_mask(guest_arg(0)) + 1u;
    HeapPreview p = heap_preview_begin(out, max, add_write_range(out, max, 0, g_ecx, sizeof(HashTable24)));
    heap_preview_alloc(&p, slots * (uint32_t)sizeof(HashSlot24));
    return heap_preview_alloc_object(&p, slots * (uint32_t)sizeof(uint32_t)) ? p.n : -1;
}

/* ------------------------------------------ 0x0002FFF0
 *
 * Work out again which entries of the loaded catalogue (the resource at 0x0025AB64) are near the camera:
 * their numbers go into the vector at +0x2C. An entry has a path of points; it is near when the first or
 * the last of them is within 10000 (the squared distance is held against 1e8). Skipped are entries with
 * the flag at +0x08, and those whose use count at +0x09 is not positive and has reached the limit at
 * +0x10 (as written: what the count is for is not known). */
#define CATALOGUE_VA          0x0025AB64u
#define NEAR_DISTANCE_SQ_VA   0x002469D0u    /* 1e8f */
#define VECTOR_ERASE_DWORDS_VA 0x00011C50u   /* thiscall (first, last) */
#define DISTANCE_SQ_VA        0x000D4F40u    /* registers: a, b -> st0 */
typedef struct { float x, y, z; } CataloguePoint;
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t point_count; CataloguePoint point[1]; } CataloguePath;    /* +0x20 */
typedef struct {
    uint8_t  unknown_0x00[8];
    uint8_t  is_off;             /* +0x08 */
    int8_t   use_count;          /* +0x09 */
    uint8_t  unknown_0x0A[6];
    uint32_t use_limit;          /* +0x10 */
    uint32_t path;               /* +0x14  CataloguePath * */
} CatalogueEntry;
typedef struct { uint32_t count, entry[1]; } CatalogueList;                /* CatalogueEntry * */
typedef struct { uint32_t unknown_0x00, list; } CatalogueData;             /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x2C]; StoredVector near_entries; } NearEntries;     /* +0x2C */
typedef struct { uint8_t unknown_0x00[0x304C]; uint32_t cameras; } CameraWorld;            /* +0x304C */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t current; } CameraSet;                /* +0x14 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t node; } CameraOfSet;                 /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x20]; CataloguePoint position; } CameraNodePlace;   /* +0x20 */
_Static_assert(offsetof(CataloguePath, point) == 0x20, "CataloguePath layout");
_Static_assert(offsetof(CatalogueEntry, use_limit) == 0x10, "CatalogueEntry layout");
_Static_assert(offsetof(CatalogueEntry, path) == 0x14, "CatalogueEntry layout");

static bool catalogue_point_is_near(uint32_t camera_position, uint32_t point_va)
{
    guest_call(DISTANCE_SQ_VA, camera_position, point_va, 0, NULL);
    return !(guest_pop_st0() > *GUEST(const float, NEAR_DISTANCE_SQ_VA));
}

static bool catalogue_entry_is_near(const CatalogueEntry *entry, uint32_t camera_position)
{
    if (entry->is_off)
        return false;
    if (entry->use_count <= 0 && (int32_t)(entry->use_limit - (uint32_t)(int32_t)entry->use_count) <= 0)
        return false;
    const uint32_t points = entry->path + (uint32_t)offsetof(CataloguePath, point);
    if (catalogue_point_is_near(camera_position, points))
        return true;
    const uint32_t last = GUEST(const CataloguePath, entry->path)->point_count - 1u;
    return catalogue_point_is_near(camera_position, points + last * (uint32_t)sizeof(CataloguePoint));
}

static void near_entries_refresh(uint32_t self)
{
    const uint32_t vector_va = self + (uint32_t)offsetof(NearEntries, near_entries);
    const StoredVector *vector = GUEST(const StoredVector, vector_va);
    const CatalogueData *data = GUEST(const CatalogueData, GUEST_U32(GUEST_U32(CATALOGUE_VA)));
    const uint32_t camera = GUEST(const CameraSet, GUEST(const CameraWorld, world_va())->cameras)->current;
    const uint32_t position = GUEST(const CameraOfSet, camera)->node + (uint32_t)offsetof(CameraNodePlace, position);
    const uint32_t all[2] = { vector->block, vector->block + vector->count * VECTOR_DWORD_BYTES };

    guest_thiscall(VECTOR_ERASE_DWORDS_VA, vector_va, 2, all);
    const int32_t count = (int32_t)GUEST(const CatalogueList, data->list)->count;
    for (int32_t i = 0; i < count; i++) {
        const uint32_t entry = GUEST(const CatalogueList, data->list)->entry[i];
        if (catalogue_entry_is_near(GUEST(const CatalogueEntry, entry), position))
            vector_append(vector_va, (uint32_t)i);
    }
}

/* thiscall, two locals and four saved registers, plain ret; no caller reads a result. The vector may
 * grow more than once: objects_writes_decline. */
void memory_glue_near_entries_refresh(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    near_entries_refresh(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* 0x0005ACF0, 0x00066060: make a hash table with open slots (the kind 0x000909C0 releases a slot of) for
 * records of 20 and of 12 bytes: the capacity rounds up to a power of two, found through the exponent of
 * the number as a float, and every slot starts out never used. */
enum { SLOT_NEVER_USED = 2 };
typedef struct {
    int32_t  last;               /* +0x00  capacity - 1 */
    uint32_t records;            /* +0x04 */
    uint32_t states;             /* +0x08  uint32_t[] */
    uint32_t used;               /* +0x0C */
} HashTable;
_Static_assert(sizeof(HashTable) == 0x10, "HashTable size");

/* A number too large for a float to hold exactly may already be the next power there (kept); 0 gives a
 * capacity of 2 (kept). */
static uint32_t hash_table_log2(uint32_t capacity)
{
    const union { float value; uint32_t bits; } number = { .value = (float)(int32_t)capacity };
    const uint32_t floor_log2 = ((number.bits >> FLOAT_EXPONENT_SHIFT) & 0xFFu) - FLOAT_EXPONENT_BIAS;
    return floor_log2 + ((capacity & (capacity - 1u)) != 0 ? 1u : 0u);
}

static uint32_t hash_table_last(uint32_t log2) { return (1u << (log2 & 31u)) - 1u; }

static void hash_table_init(HashTable *table, uint32_t capacity, uint32_t record_bytes)
{
    const uint32_t log2 = hash_table_log2(capacity), last = hash_table_last(log2);
    table->last = (int32_t)last;
    const uint32_t bytes[2] = { (last + 1u) * (uint32_t)sizeof(uint32_t), (last + 1u) * record_bytes };
    table->records = guest_thiscall(HEAP_ALLOC_16_VA, log2, 1, &bytes[1]);
    table->states = guest_thiscall(HEAP_ALLOC_16_VA, last, 2, bytes);
    table->used = 0;
    for (int32_t slot = 0; slot <= table->last; slot++)
        GUEST(uint32_t, table->states)[slot] = SLOT_NEVER_USED;
}

/* thiscall, one argument, ret 4; a local and one saved register; the table is the result */
void memory_glue_hash_table_init_five_words(void)
{
    const uint32_t entry = g_esp, self = g_ecx, capacity = guest_arg(0);
    g_esp = entry - 8u;
    hash_table_init(GUEST(HashTable, self), capacity, 5 * sizeof(uint32_t));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}
void memory_glue_hash_table_init_three_words(void)
{
    const uint32_t entry = g_esp, self = g_ecx, capacity = guest_arg(0);
    g_esp = entry - 8u;
    hash_table_init(GUEST(HashTable, self), capacity, 3 * sizeof(uint32_t));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* 0x000308C0: construct what 0x00030910 takes down: one Lua reference and three more, all "none", and three
 * hash tables of {key, reference} pairs with room for 32. */
#define LUA_TABLE_INIT_VA     0x000954F0u        /* thiscall (capacity) */
#define LUA_REFERENCE_NONE    0xFFFFFFFEu
enum { LUA_SET_TABLES = 3, LUA_TABLE_CAPACITY = 32 };
typedef struct { uint32_t references[1 + LUA_SET_TABLES]; HashTable tables[LUA_SET_TABLES]; } LuaReferenceSet;
_Static_assert(offsetof(LuaReferenceSet, tables) == 0x10, "LuaReferenceSet layout");

static void lua_reference_set_construct(uint32_t set_va)
{
    const uint32_t capacity = LUA_TABLE_CAPACITY;
    LuaReferenceSet *set = GUEST(LuaReferenceSet, set_va);
    for (int i = 0; i < 1 + LUA_SET_TABLES; i++)
        set->references[i] = LUA_REFERENCE_NONE;
    for (uint32_t i = 0; i < LUA_SET_TABLES; i++)
        guest_thiscall(LUA_TABLE_INIT_VA, set_va + (uint32_t)offsetof(LuaReferenceSet, tables) + i * (uint32_t)sizeof(HashTable),
                       1, &capacity);
}

/* thiscall, plain ret, three saved registers; the object is the result */
void memory_glue_lua_reference_set_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 12u;
    lua_reference_set_construct(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* The object, and for each table its records (left as they come) and its slot states */
int memory_writes_lua_reference_set_construct(GuestRange *out, int max)
{
    const uint32_t slots = hash_table_last(hash_table_log2(LUA_TABLE_CAPACITY)) + 1u;
    HeapPreview p = heap_preview_begin(out, max, add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(LuaReferenceSet)));
    for (int i = 0; i < LUA_SET_TABLES; i++) {
        heap_preview_alloc(&p, slots * 2u * (uint32_t)sizeof(uint32_t));
        heap_preview_alloc_object(&p, slots * (uint32_t)sizeof(uint32_t));
    }
    return p.n;
}

static int hash_table_init_writes(GuestRange *out, int max, uint32_t record_bytes)
{
    const uint32_t capacity = hash_table_last(hash_table_log2(guest_arg(0))) + 1u;
    HeapPreview p = heap_preview_begin(out, max, add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(HashTable)));
    heap_preview_alloc(&p, capacity * record_bytes);
    heap_preview_alloc_object(&p, capacity * (uint32_t)sizeof(uint32_t));
    return p.n;
}
int memory_writes_hash_table_init_five_words(GuestRange *out, int max) { return hash_table_init_writes(out, max, 5 * sizeof(uint32_t)); }
int memory_writes_hash_table_init_three_words(GuestRange *out, int max) { return hash_table_init_writes(out, max, 3 * sizeof(uint32_t)); }

/* Two objects of the level's start-up with hash tables made by twins of the above, for records of 8 bytes
 * (0x000954F0) and of 16 (0x00090A30), each with room for 32. */
#define PAIR_TABLE_INIT_VA    0x000954F0u    /* thiscall (capacity) */
#define QUAD_TABLE_INIT_VA    0x00090A30u    /* thiscall (capacity) */
#define PAIR_TABLE_FREE_ALL_VA 0x000FD190u   /* thiscall (): frees each record's value, empties the table; not readable yet */
#define TABLE_DESTROY_VA      0x000FC870u    /* thiscall (): empties the table and frees its two blocks; not readable yet */
#define NODE_RUN_RELEASE_VA   0x000F8B50u    /* thiscall on the list: (place out, first, stop) */
enum { START_UP_TABLE_CAPACITY = 32, PAIR_RECORD_BYTES = 8, QUAD_RECORD_BYTES = 16 };

static void start_up_table_init(uint32_t table_va, uint32_t init_va)
{
    const uint32_t capacity = START_UP_TABLE_CAPACITY;
    guest_thiscall(init_va, table_va, 1, &capacity);
}

/* what one of them allocates: the records, then the states, all of them filled in */
static void start_up_table_preview(HeapPreview *p, uint32_t record_bytes)
{
    heap_preview_alloc(p, START_UP_TABLE_CAPACITY * record_bytes);
    heap_preview_alloc_object(p, START_UP_TABLE_CAPACITY * (uint32_t)sizeof(uint32_t));
}

/* 0x00096130: construct the keeper of records at 0x00265CAC (record_keeper_add above adds to it): two empty
 * vectors with room for seven words, a table, and it joins the world's object list. */
#define VTABLE_22F110 0x0022F110u
typedef struct {
    uint32_t     vtable;         /* +0x00 */
    uint32_t     field_0x04;     /* +0x04 */
    StoredVector records;        /* +0x08 */
    uint8_t      is_closed, unknown_0x15[3];    /* +0x14 */
    StoredVector vector_0x18;    /* +0x18 */
    HashTable    table;          /* +0x24 */
    uint32_t     field_0x34;     /* +0x34 */
} RecordKeeperObject;
_Static_assert(offsetof(RecordKeeperObject, records) == 0x08, "RecordKeeperObject layout");
_Static_assert(offsetof(RecordKeeperObject, table) == 0x24, "RecordKeeperObject layout");
_Static_assert(sizeof(RecordKeeperObject) == 0x38, "RecordKeeperObject size");

static uint32_t record_keeper_construct(uint32_t keeper_va)
{
    RecordKeeperObject *keeper = GUEST(RecordKeeperObject, keeper_va);
    keeper->vtable = VTABLE_22F110;
    keeper->field_0x04 = 0;
    stored_vector_init_pending(&keeper->records, NO_PASSING_VALUE, VECTOR_DWORD_BYTES, 0);
    keeper->is_closed = 0;
    stored_vector_init_pending(&keeper->vector_0x18, NO_PASSING_VALUE, VECTOR_DWORD_BYTES, 1);
    start_up_table_init(keeper_va + (uint32_t)offsetof(RecordKeeperObject, table), PAIR_TABLE_INIT_VA);
    keeper->field_0x34 = 0;
    world_list_join(WORLD_LIST_30D8, keeper_va);
    return keeper_va;
}

/* thiscall; plain ret; two saved registers; the object is the result */
void memory_glue_record_keeper_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const uint32_t keeper = record_keeper_construct(g_ecx);
    g_esp = entry;
    g_eax = keeper;
    guest_return(0);
}

int memory_writes_record_keeper_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(RecordKeeperObject));
    HeapPreview p = heap_preview_begin(out, max, world_list_join_writes(out, max, n, WORLD_LIST_30D8));
    for (int i = 0; i < 2; i++)
        heap_preview_alloc(&p, VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES);
    start_up_table_preview(&p, PAIR_RECORD_BYTES);
    return p.n;
}

/* 0x00096400: hand what the keeper was given since the last frame to everyone on its other list, and forget it:
 * the records and the names are first moved and copied to vectors of its own, for handing them out may bring new
 * ones. */
#define KEEPER_GIVE_RECORD_VA 0x000962D0u    /* thiscall (record, names): one record to every name */
#define KEEPER_RUN_INSERT_VA  0x00095D50u    /* thiscall (place out, position, first, last): word_vector_insert_run */
#define KEEPER_NAMES_INSERT_VA 0x0006EA40u   /* the same: vector_insert_range */
#define KEEPER_RUN_ERASE_VA   0x00011C50u    /* thiscall (first, last): dword_array_erase_b */
#define KEEPER_BLOCKS_ERASE_VA 0x00095C60u   /* thiscall (first, last): owned_blocks_erase, which frees them */
typedef struct {                             /* the original's locals */
    uint32_t     place;          /* where an insertion ended; not read */
    StoredVector records, names;
} KeeperHandOut;
_Static_assert(sizeof(KeeperHandOut) == 0x1C, "KeeperHandOut size");

static uint32_t word_run_end(const StoredVector *v) { return v->block + v->count * (uint32_t)sizeof(uint32_t); }

static void word_run_erase_all(uint32_t erase_va, uint32_t vector_va)
{
    const StoredVector *v = GUEST(const StoredVector, vector_va);
    const uint32_t all[2] = { v->block, word_run_end(v) };
    guest_thiscall(erase_va, vector_va, 2, all);
}

/* a new vector with room for seven words, and the words of `from` put in it */
static void word_run_copy(uint32_t insert_va, uint32_t vector_va, uint32_t place, const StoredVector *from)
{
    stored_vector_init(GUEST(StoredVector, vector_va), NO_PASSING_VALUE, VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
    const uint32_t copy[4] = { place, GUEST(const StoredVector, vector_va)->block, from->block, word_run_end(from) };
    guest_thiscall(insert_va, vector_va, 4, copy);
}

static void record_keeper_hand_out(uint32_t keeper_va, uint32_t locals)
{
    const RecordKeeperObject *keeper = GUEST(const RecordKeeperObject, keeper_va);
    const uint32_t records_va = locals + (uint32_t)offsetof(KeeperHandOut, records);
    const uint32_t names_va = locals + (uint32_t)offsetof(KeeperHandOut, names);
    word_run_copy(KEEPER_RUN_INSERT_VA, records_va, locals, &keeper->records);
    word_run_erase_all(KEEPER_RUN_ERASE_VA, keeper_va + (uint32_t)offsetof(RecordKeeperObject, records));
    word_run_copy(KEEPER_NAMES_INSERT_VA, names_va, locals, &keeper->vector_0x18);
    const StoredVector *records = GUEST(const StoredVector, records_va);
    const uint32_t end = word_run_end(records);
    for (uint32_t at = records->block; at != end; at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t give[2] = { GUEST_U32(at), names_va };
        guest_thiscall(KEEPER_GIVE_RECORD_VA, keeper_va, 2, give);
    }
    word_run_erase_all(KEEPER_BLOCKS_ERASE_VA, records_va);
    game_free(GUEST(const StoredVector, names_va)->block);
    game_free(records->block);
}

/* thiscall; plain ret; 0x1C bytes of locals and four saved registers; its one caller, the keeper's message handler
 * (0x000967A0), reads no result. The vectors grow and records reach any listener: memory_writes_decline. */
void memory_glue_record_keeper_hand_out(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x2Cu;
    record_keeper_hand_out(g_ecx, entry - 0x1Cu);
    g_esp = entry;
    guest_return(0);
}

/* 0x00096660: what the keeper's `delete` (0x00096780) does before the memory goes: off the world's list, then its
 * records, its table and its two vectors. */
#define KEEPER_LIST_REMOVE_VA 0x0002FB70u    /* thiscall on the list: (object) */
#define KEEPER_TABLE_EMPTY_VA 0x00096570u    /* thiscall on the table (): frees what each entry keeps; not readable yet */
#define KEEPER_TABLE_DESTROY_VA 0x000FC870u  /* thiscall on the table () */

static void record_keeper_destruct(uint32_t keeper_va)
{
    RecordKeeperObject *keeper = GUEST(RecordKeeperObject, keeper_va);
    const uint32_t records_va = keeper_va + (uint32_t)offsetof(RecordKeeperObject, records);
    const uint32_t table_va = keeper_va + (uint32_t)offsetof(RecordKeeperObject, table);
    keeper->vtable = VTABLE_22F110;
    guest_thiscall(KEEPER_LIST_REMOVE_VA, world_va() + WORLD_LIST_30D8, 1, &keeper_va);
    word_run_erase_all(KEEPER_BLOCKS_ERASE_VA, records_va);
    guest_thiscall(KEEPER_TABLE_EMPTY_VA, table_va, 0, NULL);
    guest_thiscall(KEEPER_TABLE_DESTROY_VA, table_va, 0, NULL);
    word_run_erase_all(KEEPER_RUN_ERASE_VA, keeper_va + (uint32_t)offsetof(RecordKeeperObject, vector_0x18));
    game_free(keeper->vector_0x18.block);
    word_run_erase_all(KEEPER_RUN_ERASE_VA, records_va);
    game_free(keeper->records.block);
}

/* thiscall; plain ret; three saved registers; its one caller reads no result. Frees any number of blocks:
 * memory_writes_decline */
void memory_glue_record_keeper_destruct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    record_keeper_destruct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00091870 and 0x000918D0: construct and destroy the inner part of the object at 0x00265CA4 (vtable
 * 0x0022EFF0): three tables and two lists. What they hold is not known; the first table owns blocks. */
typedef struct { uint32_t next, prev, count; } StartUpList;      /* the head: linked to itself when empty */
typedef struct {
    uint32_t    field_0x00[2];   /* +0x00 */
    uint32_t    field_0x08;      /* +0x08  1 */
    uint32_t    field_0x0C;      /* +0x0C */
    HashTable   table_0x10;      /* +0x10  its values are blocks of the heap */
    StartUpList list_0x20;       /* +0x20 */
    HashTable   table_0x2C;      /* +0x2C */
    HashTable   table_0x3C;      /* +0x3C */
    StartUpList list_0x4C;       /* +0x4C */
    uint32_t    field_0x58;      /* +0x58 */
} StartUpTables;
_Static_assert(offsetof(StartUpTables, list_0x20) == 0x20, "StartUpTables layout");
_Static_assert(offsetof(StartUpTables, list_0x4C) == 0x4C, "StartUpTables layout");
_Static_assert(sizeof(StartUpTables) == 0x5C, "StartUpTables size");

static void start_up_list_init(uint32_t list_va)
{
    StartUpList *list = GUEST(StartUpList, list_va);
    list->next = list_va;
    list->prev = list_va;
    list->count = 0;
}

/* `place_va`: where the release reports how far it got, not looked at */
static void start_up_list_release(uint32_t list_va, uint32_t place_va)
{
    const uint32_t all[3] = { place_va, GUEST(const StartUpList, list_va)->next, list_va };
    guest_thiscall(NODE_RUN_RELEASE_VA, list_va, 3, all);
}

static uint32_t start_up_tables_construct(uint32_t tables_va)
{
    StartUpTables *tables = GUEST(StartUpTables, tables_va);
    tables->field_0x00[0] = 0;
    tables->field_0x00[1] = 0;
    tables->field_0x08 = 1;
    tables->field_0x0C = 0;
    start_up_table_init(tables_va + (uint32_t)offsetof(StartUpTables, table_0x10), PAIR_TABLE_INIT_VA);
    start_up_list_init(tables_va + (uint32_t)offsetof(StartUpTables, list_0x20));
    start_up_table_init(tables_va + (uint32_t)offsetof(StartUpTables, table_0x2C), PAIR_TABLE_INIT_VA);
    start_up_table_init(tables_va + (uint32_t)offsetof(StartUpTables, table_0x3C), QUAD_TABLE_INIT_VA);
    start_up_list_init(tables_va + (uint32_t)offsetof(StartUpTables, list_0x4C));
    tables->field_0x58 = 0;
    return tables_va;
}

static void start_up_tables_destroy(uint32_t tables_va, uint32_t place_va)
{
    const uint32_t owning = tables_va + (uint32_t)offsetof(StartUpTables, table_0x10);
    guest_thiscall(PAIR_TABLE_FREE_ALL_VA, owning, 0, NULL);
    start_up_list_release(tables_va + (uint32_t)offsetof(StartUpTables, list_0x4C), place_va);
    guest_thiscall(TABLE_DESTROY_VA, tables_va + (uint32_t)offsetof(StartUpTables, table_0x3C), 0, NULL);
    guest_thiscall(TABLE_DESTROY_VA, tables_va + (uint32_t)offsetof(StartUpTables, table_0x2C), 0, NULL);
    start_up_list_release(tables_va + (uint32_t)offsetof(StartUpTables, list_0x20), place_va);
    guest_thiscall(TABLE_DESTROY_VA, owning, 0, NULL);
}

/* thiscall; plain ret; two saved registers; the object is the result */
void memory_glue_start_up_tables_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const uint32_t tables = start_up_tables_construct(g_ecx);
    g_esp = entry;
    g_eax = tables;
    guest_return(0);
}

int memory_writes_start_up_tables_construct(GuestRange *out, int max)
{
    HeapPreview p = heap_preview_begin(out, max, add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(StartUpTables)));
    start_up_table_preview(&p, PAIR_RECORD_BYTES);
    start_up_table_preview(&p, PAIR_RECORD_BYTES);
    start_up_table_preview(&p, QUAD_RECORD_BYTES);
    return p.n;
}

/* thiscall; plain ret; a local (the place) and two saved registers; its caller reads no result. As many frees
 * as the tables and lists hold: objects_writes_decline. */
void memory_glue_start_up_tables_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    start_up_tables_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x0005C750: an empty vector with room for seven words, and the resource it goes with. Which resource
 * is not known by name. */
#define RESOURCE_MANAGER_VA   0x000DAAF0u    /* () -> the resource manager */
#define VECTOR_RESOURCE_TYPE  0x1D9D48ECu
#define VECTOR_RESOURCE_NAME  0xEBEB1BE9u
typedef struct { StoredVector vector; uint32_t resource; } VectorWithResource;
_Static_assert(offsetof(VectorWithResource, resource) == 0x0C, "VectorWithResource layout");
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find; } VectorResourceVtable;      /* +0x10  (type, name) */
_Static_assert(offsetof(VectorResourceVtable, find) == 0x10, "VectorResourceVtable layout");

static void vector_with_resource_init(VectorWithResource *o, uint32_t self)
{
    static const uint32_t wanted[2] = { VECTOR_RESOURCE_TYPE, VECTOR_RESOURCE_NAME };
    stored_vector_init(&o->vector, self, VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
    o->resource = 0;
    const uint32_t manager = guest_call(RESOURCE_MANAGER_VA, 0, 0, 0, NULL);
    o->resource = guest_thiscall(GUEST(const VectorResourceVtable, GUEST_U32(manager))->find, manager, 2, wanted);
}

/* thiscall, plain ret, one saved register; the object is the result */
void memory_glue_vector_with_resource_init(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    vector_with_resource_init(GUEST(VectorWithResource, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* the object and the allocation; finding a resource writes nothing */
int memory_writes_vector_with_resource_init(GuestRange *out, int max)
{
    return stored_vector_init_writes(out, max, g_ecx, (uint32_t)sizeof(VectorWithResource),
                                     VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
}

/* 0x00064F70: insert one 12-byte element before the one at `at`; where it went goes to *out. */
#define TRIPLE_VECTOR_OPEN_GAP_VA 0x00064270u   /* thiscall (to, from) */

static int32_t triple_vector_index(const TripleVector *v, uint32_t at)
{
    return (int32_t)(at - v->block) / (int32_t)sizeof(VectorTriple);
}

static void triple_vector_insert(uint32_t vector_va, uint32_t *out, uint32_t at, const VectorTriple *element)
{
    const TripleVector *v = GUEST(const TripleVector, vector_va);
    const uint32_t place = (uint32_t)triple_vector_index(v, at) * (uint32_t)sizeof(VectorTriple);
    const uint32_t gap[2] = { at + (uint32_t)sizeof(VectorTriple), at };
    guest_thiscall(TRIPLE_VECTOR_OPEN_GAP_VA, vector_va, 2, gap);
    if (v->block + place != 0)
        *GUEST(VectorTriple, v->block + place) = *element;
    *out = v->block + place;
}

/* thiscall (out, at, element), ret 0xC, three saved registers; the result is `out` */
void memory_glue_triple_vector_insert(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), at = guest_arg(1), element = guest_arg(2);
    g_esp = entry - 12u;
    triple_vector_insert(g_ecx, GUEST(uint32_t, out), at, GUEST(const VectorTriple, element));
    g_esp = entry;
    g_eax = out;
    guest_return(12);
}

/* The vector, what making room writes, *out, and the elements from the new one to the new end in the block
 * they end up in (as 0x00064270's own; its argument slots are in this routine's frame). */
int memory_writes_triple_vector_insert(GuestRange *out, int max)
{
    const uint32_t size = (uint32_t)sizeof(VectorTriple);
    const TripleVector *v = GUEST(const TripleVector, g_ecx);
    const int32_t index = triple_vector_index(v, guest_arg(1));
    const uint32_t need = (uint32_t)v->count + 1u;
    uint32_t block = v->block;
    if (index < 0 || index > v->count)
        return -1;
    int n = counted_vector_grow_ranges(out, max, g_ecx, 1, size);
    n = add_write_range(out, max, n, g_ecx, sizeof(TripleVector));
    n = add_write_range(out, max, n, guest_arg(0), sizeof(uint32_t));
    if (n < 0)
        return -1;
    if (v->capacity < (int32_t)need
        && !heap_alloc_user_ptr(GUEST(const Heap, context_stack()->current),
                                vector_grown_capacity((uint32_t)v->capacity, need) * size, 0x10u, &block))
        return n;                        /* the heap's first region, declared whole */
    return add_write_range(out, max, n, block + (uint32_t)index * size, (need - (uint32_t)index) * size);
}

/* 0x00065630: use a group of a world's (0x00064DA0) by its key at a given size: one in use already gets the
 * new size; else one the world has in store is put at the end of those in use. The group also keeps a word
 * of the world's (+0x20). Is there such a group? */
#define VECTOR_SHIFT_INSERT_VA 0x0005C370u   /* thiscall (to, from) */
typedef struct { uint32_t key, size, world_word; } StoredGroup;
typedef struct { uint32_t unknown_0x00, count, groups[]; } GroupStore;                        /* +0x04, +0x08 */
typedef struct {
    uint8_t      unknown_0x00[0x20];
    uint32_t     word;           /* +0x20 */
    uint8_t      unknown_0x24[0x2C];
    uint32_t     store;          /* +0x50  GroupStore *, or 0 */
    StoredVector in_use;         /* +0x54  StoredGroup *[] */
} GroupWorld;
_Static_assert(offsetof(GroupWorld, word) == 0x20, "GroupWorld layout");
_Static_assert(offsetof(GroupWorld, store) == 0x50, "GroupWorld layout");
_Static_assert(offsetof(GroupWorld, in_use) == 0x54, "GroupWorld layout");

static uint32_t group_with_key(const uint32_t *groups, uint32_t count, uint32_t key)
{
    for (uint32_t i = 0; i != count; i++)
        if (GUEST(const StoredGroup, groups[i])->key == key)
            return groups[i];
    return 0;
}

static uint32_t group_in_use(const GroupWorld *world, uint32_t key)
{
    return group_with_key(GUEST(const uint32_t, world->in_use.block), world->in_use.count, key);
}

static uint32_t group_in_store(const GroupWorld *world, uint32_t key)
{
    if (!world->store)
        return 0;
    const GroupStore *store = GUEST(const GroupStore, world->store);
    return group_with_key(store->groups, store->count, key);
}

static bool group_world_use(uint32_t world_va, uint32_t key, uint32_t size)
{
    const GroupWorld *world = GUEST(const GroupWorld, world_va);
    uint32_t group = group_in_use(world, key);
    if (!group) {
        group = group_in_store(world, key);
        if (!group)
            return false;
        const uint32_t place = world->in_use.count * (uint32_t)sizeof(uint32_t), end = world->in_use.block + place;
        const uint32_t gap[2] = { end + (uint32_t)sizeof(uint32_t), end };
        guest_thiscall(VECTOR_SHIFT_INSERT_VA, world_va + (uint32_t)offsetof(GroupWorld, in_use), 2, gap);
        if (world->in_use.block + place != 0)
            GUEST_U32(world->in_use.block + place) = group;
    }
    GUEST(StoredGroup, group)->size = size;
    GUEST(StoredGroup, group)->world_word = world->word;
    return true;
}

/* thiscall (key *, size), ret 8, four saved registers; the result is a byte, which no caller reads */
void memory_glue_group_world_use(void)
{
    const uint32_t entry = g_esp, key = GUEST_U32(guest_arg(0)), size = guest_arg(1);
    g_esp = entry - 16u;
    const bool used = group_world_use(g_ecx, key, size);
    g_esp = entry;
    g_eax = used;
    guest_return(8);
}

/* The group's two words; for a group from the store the vector, what making room writes, and the new
 * element in the block it ends up in. */
int memory_writes_group_world_use(GuestRange *out, int max)
{
    const GroupWorld *world = GUEST(const GroupWorld, g_ecx);
    const StoredVector *v = &world->in_use;
    const uint32_t vector_va = g_ecx + (uint32_t)offsetof(GroupWorld, in_use), key = GUEST_U32(guest_arg(0));
    uint32_t group = group_in_use(world, key), block = v->block;
    const uint32_t need = v->count + 1u;
    if (group)
        return add_write_range(out, max, 0, group + (uint32_t)offsetof(StoredGroup, size), 2 * sizeof(uint32_t));
    group = group_in_store(world, key);
    if (!group)
        return 0;
    int n = memory_ensure_capacity_writes(out, max, vector_va, 1);
    if (n < 0)
        return -1;
    n = add_write_range(out, max, n, vector_va, sizeof(uint32_t));
    n = add_write_range(out, max, n, group + (uint32_t)offsetof(StoredGroup, size), 2 * sizeof(uint32_t));
    if ((int32_t)v->capacity < (int32_t)need
        && !heap_alloc_user_ptr(GUEST(const Heap, context_stack()->current),
                                vector_grown_capacity(v->capacity, need) * (uint32_t)sizeof(uint32_t), 0x10u, &block))
        return n;                        /* the heap's first region, declared whole */
    return add_write_range(out, max, n, block + v->count * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
}

/* 0x00101950 and 0x001053E0: empty a ring of objects, deleting each: the global one at 0x002585AC, and one whose
 * nodes go back to its own free list. */
#define GLOBAL_OBJECT_RING_VA  0x002585ACu
#define RING_DELETE_OBJECTS_VA 0x00064210u   /* thiscall (first, last): the first of the two below */
#define POOLED_RING_DELETE_VA  0x00105400u   /* the same for the other kind; not readable yet */

static void object_ring_empty(uint32_t ring_va, uint32_t delete_nodes_va)
{
    const uint32_t all[2] = { GUEST_U32(ring_va), ring_va };
    guest_thiscall(delete_nodes_va, ring_va, 2, all);
}

/* no arguments; plain ret; the caller reads no result. The objects are of any class: memory_writes_decline */
void memory_glue_global_object_ring_empty(void)
{
    object_ring_empty(GLOBAL_OBJECT_RING_VA, RING_DELETE_OBJECTS_VA);
    guest_return(0);
}

/* thiscall, no arguments; plain ret; no caller reads a result; declined as above */
void memory_glue_pooled_object_ring_empty(void)
{
    object_ring_empty(g_ecx, POOLED_RING_DELETE_VA);
    guest_return(0);
}

/* 0x00064210, 0x0006C820: take the nodes [first, last) out of a ring, freeing each; what a node holds is
 * deleted by its own destructor (0x00064210) or is a plain block that is freed too (0x0006C820). */
typedef struct { uint32_t next, prev, value; } HolderNode;
typedef struct { uint8_t unknown_0x00[0xC]; int32_t count; } HolderRing;                       /* +0x0C */
_Static_assert(offsetof(HolderRing, count) == 0x0C, "HolderRing layout");
enum { HOLDER_NODES_DECLARED = 32 };

static uint32_t holder_node_unlink(HolderNode *node)
{
    const uint32_t next = node->next;
    GUEST(HolderNode, node->prev)->next = next;
    GUEST(HolderNode, next)->prev = node->prev;
    node->next = 0;
    node->prev = 0;
    return next;
}

static void holder_ring_delete_objects(HolderRing *ring, uint32_t first, uint32_t last)
{
    static const uint32_t with_memory = 1;
    for (uint32_t node = first, next; node != last; node = next) {
        const uint32_t object = GUEST(const HolderNode, node)->value;
        next = holder_node_unlink(GUEST(HolderNode, node));
        game_free(node);
        ring->count--;
        if (object)
            guest_thiscall(GUEST_U32(GUEST_U32(object)), object, 1, &with_memory);
    }
}

static void holder_ring_free_blocks(HolderRing *ring, uint32_t first, uint32_t last)
{
    for (uint32_t node = first, next; node != last; node = next) {
        const uint32_t both[2] = { GUEST(const HolderNode, node)->value, node };
        next = holder_node_unlink(GUEST(HolderNode, node));
        game_free(node);
        ring->count--;
        guest_call(GAME_FREE_VA, 0, 0, 2, both);     /* the first call's argument is still there */
    }
}

/* thiscall (first, last), ret 8, four saved registers; no caller reads a result */
void memory_glue_holder_ring_delete_objects(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    holder_ring_delete_objects(GUEST(HolderRing, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}
void memory_glue_holder_ring_free_blocks(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    holder_ring_free_blocks(GUEST(HolderRing, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}

/* the count, each node's links, the links to it, and all the frees; -1 for a longer run */
int memory_writes_holder_ring_free_blocks(GuestRange *out, int max)
{
    uint32_t blocks[2 * HOLDER_NODES_DECLARED];
    int count = 0;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(HolderRing, count), sizeof(uint32_t));
    for (uint32_t at = guest_arg(0); at != guest_arg(1); at = GUEST(const HolderNode, at)->next) {
        const HolderNode *node = GUEST(const HolderNode, at);
        if (count == 2 * HOLDER_NODES_DECLARED)
            return -1;
        n = add_write_range(out, max, n, at, 2 * sizeof(uint32_t));
        n = add_write_range(out, max, n, node->prev, sizeof(uint32_t));
        n = add_write_range(out, max, n, node->next + (uint32_t)offsetof(HolderNode, prev), sizeof(uint32_t));
        blocks[count++] = at;
        blocks[count++] = node->value;
    }
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}

/* 0x0006C890: the same for a ring whose nodes hold missions (0x00070CF0 takes one down), each a block that
 * is freed after. Here the count goes down before the mission does. */
#define MISSION_DESTROY_VA 0x00070CF0u       /* thiscall () */

static void holder_ring_delete_missions(HolderRing *ring, uint32_t first, uint32_t last)
{
    for (uint32_t node = first, next; node != last; node = next) {
        const uint32_t mission = GUEST(const HolderNode, node)->value;
        next = holder_node_unlink(GUEST(HolderNode, node));
        game_free(node);
        ring->count--;
        if (!mission)
            continue;
        guest_thiscall(MISSION_DESTROY_VA, mission, 0, NULL);
        game_free(mission);
    }
}

/* thiscall (first, last), ret 8, four saved registers; its caller 0x0006C870 reads no result. A mission
 * takes down objects of any class: objects_writes_decline. */
void memory_glue_holder_ring_delete_missions(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    holder_ring_delete_missions(GUEST(HolderRing, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}

/* 0x000668C0: put the nodes [first, last) of a list whose nodes come from a pool back on its free list:
 * unlink each, let go of its vertex data, and give it its base class's vtable. `last` goes to *out. */
#define VERTEX_DATA_RELEASE_VA 0x0010D950u   /* thiscall on the OwnedVertexData */
#define VERTEX_NODE_BASE       0x00229960u   /* vtable */
typedef struct {
    uint32_t        next, prev;
    uint32_t        vtable;      /* +0x08 */
    uint8_t         unknown_0x0C[0x54 - 0x0C];
    OwnedVertexData data;        /* +0x54 */
} VertexNode;
_Static_assert(offsetof(VertexNode, vtable) == 0x08, "VertexNode layout");
_Static_assert(offsetof(VertexNode, data) == 0x54, "VertexNode layout");
typedef struct {
    uint32_t next, prev;
    int32_t  length;             /* +0x08 */
    uint8_t  unknown_0x0C[0x10];
    uint32_t free;               /* +0x1C */
    int32_t  taken;              /* +0x20 */
} VertexNodeList;
_Static_assert(offsetof(VertexNodeList, free) == 0x1C, "VertexNodeList layout");
_Static_assert(offsetof(VertexNodeList, taken) == 0x20, "VertexNodeList layout");

static void vertex_nodes_erase(VertexNodeList *list, uint32_t *out, uint32_t first, uint32_t last)
{
    uint32_t node_va = first;
    while (node_va != last) {
        VertexNode *node = GUEST(VertexNode, node_va);
        const uint32_t next = node->next;
        GUEST(VertexNode, node->prev)->next = next;
        GUEST(VertexNode, next)->prev = node->prev;
        node->next = 0;
        node->prev = 0;
        guest_thiscall(VERTEX_DATA_RELEASE_VA, node_va + (uint32_t)offsetof(VertexNode, data), 0, NULL);
        node->vtable = VERTEX_NODE_BASE;
        list->length--;
        node->next = list->free;
        list->free = node_va;
        list->taken--;
        node_va = next;
    }
    *out = node_va;
}

/* thiscall (out, first, last), ret 0xC, four saved registers; the result is `out` */
void memory_glue_vertex_nodes_erase(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), first = guest_arg(1), last = guest_arg(2);
    g_esp = entry - 16u;
    vertex_nodes_erase(GUEST(VertexNodeList, g_ecx), GUEST(uint32_t, out), first, last);
    g_esp = entry;
    g_eax = out;
    guest_return(12);
}

int memory_writes_vertex_nodes_erase(GuestRange *out, int max)
{
    uint32_t blocks[HOLDER_NODES_DECLARED];
    int count = 0, nodes = 0;
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(VertexNodeList));
    n = add_write_range(out, max, n, guest_arg(0), sizeof(uint32_t));
    for (uint32_t at = guest_arg(1); at != guest_arg(2); at = GUEST(const VertexNode, at)->next) {
        const VertexNode *node = GUEST(const VertexNode, at);
        if (++nodes > HOLDER_NODES_DECLARED)
            return -1;
        n = add_write_range(out, max, n, at, 3 * sizeof(uint32_t));
        n = add_write_range(out, max, n, node->prev, sizeof(uint32_t));
        n = add_write_range(out, max, n, node->next + (uint32_t)offsetof(VertexNode, prev), sizeof(uint32_t));
        if (node->data.format < 0 && node->data.data != 0) {
            n = add_write_range(out, max, n, at + (uint32_t)offsetof(VertexNode, data.data), sizeof(uint32_t));
            blocks[count++] = node->data.data;
        }
    }
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}

/* 0x00065040: give flags to every thing in a ring (null: none) and tell each about it (slot +0x20); one
 * whose first flag is up after that is taken out of its owner's keeping (0x00064DF0). */
#define THING_FORGET_VA 0x00064DF0u          /* thiscall on the owner: (thing) */
enum { THING_DONE = 1 };
typedef struct { uint32_t vtable, unknown_0x04, flags; } FlaggedThing;                         /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t flags_changed; } FlaggedThingVtable;     /* +0x20 */
_Static_assert(offsetof(FlaggedThing, flags) == 0x08, "FlaggedThing layout");
_Static_assert(offsetof(FlaggedThingVtable, flags_changed) == 0x20, "FlaggedThingVtable layout");

static uint32_t holder_ring_value_at(uint32_t ring, int32_t index)
{
    uint32_t node = GUEST(const HolderNode, ring)->next;
    for (int32_t i = 0; i < index; i++)
        node = GUEST(const HolderNode, node)->next;
    return GUEST(const HolderNode, node)->value;
}

/* a thing that goes makes the ring shorter, and the one after it is passed over (kept) */
static void things_give_flags(uint32_t owner, uint32_t ring, uint32_t flags)
{
    if (!ring)
        return;
    for (int32_t i = 0; i < GUEST(const HolderRing, ring)->count; i++) {
        const uint32_t thing_va = holder_ring_value_at(ring, i);
        FlaggedThing *thing = GUEST(FlaggedThing, thing_va);
        const uint32_t vtable = thing->vtable;
        thing->flags |= flags;
        guest_thiscall(GUEST(const FlaggedThingVtable, vtable)->flags_changed, thing_va, 0, NULL);
        if (thing->flags & THING_DONE)
            guest_thiscall(THING_FORGET_VA, owner, 1, &thing_va);
    }
}

/* thiscall (ring, flags), ret 8; a local and four saved registers; no caller reads a result. What a thing
 * does has no bound: objects_writes_decline. */
void memory_glue_things_give_flags(void)
{
    const uint32_t entry = g_esp, ring = guest_arg(0), flags = guest_arg(1);
    g_esp = entry - 20u;
    things_give_flags(g_ecx, ring, flags);
    g_esp = entry;
    guest_return(8);
}

/* 0x00064E50: at the end of a frame, go over a ring of touched things (see 0x00065040). One that is over
 * (slot +0x30) and need not be kept, and one that was told to stop and is not at work any more (slot +0x2C),
 * is taken out of its owner's keeping if it is marked done, leaves the ring and is deleted. */
#define THING_KIND_COUNT_VA 0x00067A30u      /* thiscall on the object at 0x0025B174: (thing): one fewer of its kind */
#define THING_KIND_COUNTS_VA 0x0025B174u
#define THING_KEPT          0x00008000u
#define THING_STOPPED       0x80000000u
#define THING_WHY_STOPPED   0x01E00000u
#define THING_KIND_COUNTED  0x7C000000u
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t is_at_work, is_over; } TouchedThingVtable; /* +0x2C, +0x30  () -> al */
_Static_assert(offsetof(TouchedThingVtable, is_over) == 0x30, "TouchedThingVtable layout");

static bool touched_thing_ask(uint32_t thing, uint32_t method)
{
    return (uint8_t)guest_thiscall(method, thing, 0, NULL) != 0;
}
static const TouchedThingVtable *touched_thing_methods(uint32_t thing)
{
    return GUEST(const TouchedThingVtable, GUEST(const FlaggedThing, thing)->vtable);
}

static bool touched_thing_goes(uint32_t thing)
{
    const FlaggedThing *t = GUEST(const FlaggedThing, thing);
    if (touched_thing_ask(thing, touched_thing_methods(thing)->is_over) && !(t->flags & THING_KEPT))
        return true;
    if (touched_thing_ask(thing, touched_thing_methods(thing)->is_at_work))
        return false;
    if (!(t->flags & THING_STOPPED) || !(t->flags & THING_WHY_STOPPED))
        return false;
    if (t->flags & THING_KIND_COUNTED)
        guest_thiscall(THING_KIND_COUNT_VA, GUEST_U32(THING_KIND_COUNTS_VA), 1, &thing);
    return true;
}

static void touched_things_sweep_out(uint32_t owner, uint32_t ring)
{
    static const uint32_t with_memory = 1;
    for (uint32_t node = GUEST(const HolderNode, ring)->next, next; node != ring; node = next) {
        if (!touched_thing_goes(GUEST(const HolderNode, node)->value)) {
            next = GUEST(const HolderNode, node)->next;
            continue;
        }
        const uint32_t marked = GUEST(const HolderNode, node)->value;
        if (GUEST(const FlaggedThing, marked)->flags & THING_DONE)
            guest_thiscall(THING_FORGET_VA, owner, 1, &marked);
        const uint32_t thing = GUEST(const HolderNode, node)->value;
        next = holder_node_unlink(GUEST(HolderNode, node));
        game_free(node);
        GUEST(HolderRing, ring)->count--;
        if (thing)
            guest_thiscall(GUEST_U32(GUEST_U32(thing)), thing, 1, &with_memory);
    }
}

/* thiscall (ring), ret 4; a local and four saved registers; no result is read. What a thing does has no
 * bound: objects_writes_decline. */
void memory_glue_touched_things_sweep_out(void)
{
    const uint32_t entry = g_esp, ring = guest_arg(0);
    g_esp = entry - 20u;
    touched_things_sweep_out(g_ecx, ring);
    g_esp = entry;
    guest_return(4);
}

/* 0x000650B0: take down the object that tries which things the camera's view touches (vtable 0x0022ADF4;
 * ViewSweep in contact.c): every thing it has is told and deleted, it leaves the world's two lists, and its
 * vector, rings and tables are freed. */
#define VTABLE_22ADF4          0x0022ADF4u
#define PACED_THINGS_FLAGS_VA  0x00064FE0u   /* thiscall (things, flags): as 0x00065040, on an array */
#define THINGS_FLAGS_VA        0x00065040u   /* thiscall (ring, flags) */
#define RING_DELETE_OBJECTS_VA 0x00064210u   /* thiscall on the ring: (first, last) */
#define RING_RELEASE_VA        0x0002EB60u   /* thiscall on the ring: (out, first, last) */
#define WORLD_DELETE_WAITING_VA 0x00105170u  /* thiscall on the world () */
#define TRIPLES_ERASE_VA       0x000950C0u   /* thiscall on the vector: (first, last) */
#define TABLE_RELEASE_SLOT_VA  0x000909C0u   /* thiscall on the table: (slot) */
enum { TRIPLE_BYTES = 12 };
typedef struct { int32_t last; uint32_t entries, slots, unknown_0x0C; } SlotTable;  /* slots: a word each, 0 = in use */
typedef struct {
    uint32_t     vtable;
    uint8_t      unknown_0x04[0x28];
    SlotTable    table[2];       /* +0x2C */
    uint8_t      unknown_0x4C[8];
    StoredVector paced;          /* +0x54  PacedRow *[] */
    uint8_t      unknown_0x60[8];
    HolderRing   things[2];      /* +0x68 */
    StoredVector touched;        /* +0x88  triples */
} ThingSweep;
_Static_assert(offsetof(ThingSweep, table) == 0x2C, "ThingSweep layout");
_Static_assert(offsetof(ThingSweep, paced) == 0x54, "ThingSweep layout");
_Static_assert(offsetof(ThingSweep, things) == 0x68, "ThingSweep layout");
_Static_assert(offsetof(ThingSweep, touched) == 0x88, "ThingSweep layout");
typedef struct { uint8_t unknown_0x00[0xC]; uint32_t things[2]; } PacedRow;                    /* +0x0C */
_Static_assert(offsetof(PacedRow, things) == 0x0C, "PacedRow layout");

static void thing_sweep_tell(uint32_t self, uint32_t routine, uint32_t things)
{
    const uint32_t arguments[2] = { things, 0 };
    guest_thiscall(routine, self, 2, arguments);
}
static uint32_t thing_sweep_ring(uint32_t self, uint32_t i)
{
    return self + (uint32_t)offsetof(ThingSweep, things) + i * (uint32_t)sizeof(HolderRing);
}

/* the world's list, written out here: the object's node goes to the free nodes */
static void world_list_leave(uint32_t list_offset, uint32_t object)
{
    WorldObjectList *list = GUEST(WorldObjectList, world_va() + list_offset);
    const uint32_t head = world_va() + list_offset + (uint32_t)offsetof(WorldObjectList, first);
    uint32_t node = list->first;
    while (node != head && GUEST(const HolderNode, node)->value != object)
        node = GUEST(const HolderNode, node)->next;
    if (node == head)
        return;
    holder_node_unlink(GUEST(HolderNode, node));
    list->count--;
    GUEST(HolderNode, node)->next = list->free_nodes;
    list->free_nodes = node;
    list->live_nodes--;
}

static void slot_table_destroy(uint32_t table_va)
{
    const SlotTable *table = GUEST(const SlotTable, table_va);
    for (int32_t i = 0; i <= table->last; i++) {
        const uint32_t slot = (uint32_t)i;
        if (GUEST(const uint32_t, table->slots)[i] == 0)
            guest_thiscall(TABLE_RELEASE_SLOT_VA, table_va, 1, &slot);
    }
    game_free(table->entries);
    game_free(table->slots);
}

/* `out` is the place for a result nobody reads */
static void thing_sweep_destroy(uint32_t self, uint32_t out)
{
    ThingSweep *sweep = GUEST(ThingSweep, self);
    sweep->vtable = VTABLE_22ADF4;
    for (uint32_t at = sweep->paced.block; at != sweep->paced.block + sweep->paced.count * (uint32_t)sizeof(uint32_t);
         at += (uint32_t)sizeof(uint32_t)) {
        thing_sweep_tell(self, PACED_THINGS_FLAGS_VA, GUEST(const PacedRow, GUEST_U32(at))->things[1]);
        thing_sweep_tell(self, PACED_THINGS_FLAGS_VA, GUEST(const PacedRow, GUEST_U32(at))->things[0]);
    }
    for (uint32_t i = 2; i-- != 0;)
        thing_sweep_tell(self, THINGS_FLAGS_VA, thing_sweep_ring(self, i));
    for (uint32_t i = 2; i-- != 0;) {
        const uint32_t ring = thing_sweep_ring(self, i), all[2] = { GUEST(const HolderNode, ring)->next, ring };
        guest_thiscall(RING_DELETE_OBJECTS_VA, ring, 2, all);
    }
    guest_thiscall(WORLD_DELETE_WAITING_VA, world_va(), 0, NULL);
    world_list_leave(WORLD_LIST_30D8, self);
    world_list_leave(WORLD_LIST_3148, self);
    const uint32_t triples[2] = { sweep->touched.block, sweep->touched.block + sweep->touched.count * TRIPLE_BYTES };
    guest_thiscall(TRIPLES_ERASE_VA, self + (uint32_t)offsetof(ThingSweep, touched), 2, triples);
    game_free(sweep->touched.block);
    for (uint32_t i = 2; i-- != 0;) {
        const uint32_t ring = thing_sweep_ring(self, i), all[3] = { out, GUEST(const HolderNode, ring)->next, ring };
        guest_thiscall(RING_RELEASE_VA, ring, 3, all);
    }
    const uint32_t rows = sweep->paced.block;
    sweep->paced.count = 0;
    game_free(rows);
    for (uint32_t i = 2; i-- != 0;)
        slot_table_destroy(self + (uint32_t)offsetof(ThingSweep, table) + i * (uint32_t)sizeof(SlotTable));
}

/* thiscall, plain ret; a local and four saved registers; the deleting destructor 0x00065610 reads no
 * result. What the things do has no bound: objects_writes_decline. */
void memory_glue_thing_sweep_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    thing_sweep_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x00066930, 0x000669A0: copy-construct an object of the drawable class with the vtable 0x0022AF08: what
 * the base copies (0x00066610), six more words, and how much of it shows (+0x58) asked of the thing it
 * draws, 1 without one. The two differ only in which copy of the thing's address they test. */
#define DRAWABLE_BASE_COPY_VA 0x00066610u    /* thiscall (from) */
#define VTABLE_22AEC0         0x0022AEC0u
#define VTABLE_22AF08_COPY    0x0022AF08u
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x38];
    uint32_t unknown_0x3C;
    uint32_t thing;              /* +0x40  0: none */
    uint32_t words[4];           /* +0x44 */
    uint32_t zero_0x54;          /* +0x54 */
    float    shows;              /* +0x58 */
} DrawableCopy;
_Static_assert(offsetof(DrawableCopy, thing) == 0x40, "DrawableCopy layout");
_Static_assert(offsetof(DrawableCopy, zero_0x54) == 0x54, "DrawableCopy layout");
_Static_assert(sizeof(DrawableCopy) == 0x5C, "DrawableCopy size");
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t shows; } DrawnThingVtable;               /* +0x48  () -> ST0 */
_Static_assert(offsetof(DrawnThingVtable, shows) == 0x48, "DrawnThingVtable layout");

static void drawable_copy_init(uint32_t self, uint32_t from_va)
{
    DrawableCopy *o = GUEST(DrawableCopy, self);
    const DrawableCopy *from = GUEST(const DrawableCopy, from_va);
    guest_thiscall(DRAWABLE_BASE_COPY_VA, self, 1, &from_va);
    o->vtable = VTABLE_22AEC0;
    o->unknown_0x3C = from->unknown_0x3C;
    o->thing = from->thing;
    for (int i = 0; i < 4; i++)
        o->words[i] = from->words[i];
    o->vtable = VTABLE_22AF08_COPY;
    o->zero_0x54 = 0;
    if (!o->thing) {
        o->shows = *GUEST(const float, GAME_FLOAT_1_VA);
        return;
    }
    guest_thiscall(GUEST(const DrawnThingVtable, GUEST_U32(o->thing))->shows, o->thing, 0, NULL);
    o->shows = (float)guest_pop_st0();
}

/* thiscall (from), ret 4; two saved registers; the object is the result. The thing's method has no known
 * bound: objects_writes_decline. */
void memory_glue_drawable_copy_init(void)
{
    const uint32_t entry = g_esp, self = g_ecx, from = guest_arg(0);
    g_esp = entry - 8u;
    drawable_copy_init(self, from);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

void memory_glue_drawable_copy_init_b(void)
{
    const uint32_t entry = g_esp, self = g_ecx, from = guest_arg(0);
    g_esp = entry - 8u;
    drawable_copy_init(self, from);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* 0x00066C90, 0x00066EB0: the object with the vtable 0x0022AF4C keeps two lists of such drawables in nodes
 * from pools. 0x00066C90 takes it down: the things its nodes draw are given to the world to delete, which
 * does so at once, it leaves the world's list, and both lists' nodes and pools go. 0x00066EB0 empties the
 * first list by keeping what it can (0x00066DB0), or both lists by giving their things to the world. */
#define VTABLE_22AF4C          0x0022AF4Cu
#define WORLD_DELETE_LATER_VA  0x00104E90u   /* thiscall on the world: (thing) */
#define WORLD_LIST_TAKE_OFF_VA 0x0002FB70u   /* thiscall on the list: (object) */
#define DRAWN_LIST_KEEP_VA     0x00066DB0u   /* thiscall on the owner: (drawable) */
#define VERTEX_NODES_ERASE_VA  0x000668C0u   /* thiscall on the list: (out, first, last) */
#define POOL_ALLOCATOR_NOW_VA  0x000D8110u   /* () -> the current allocator */
typedef struct { uint32_t next, prev; DrawableCopy drawable; } DrawnNode;
typedef struct {
    uint32_t next, prev, length;
    uint8_t  unknown_0x0C[8];
    uint32_t pool;               /* +0x14 */
    uint8_t  owns_pool;          /* +0x18 */
    uint8_t  unknown_0x19[3];
    uint32_t free, taken;        /* +0x1C */
} DrawnList;                                                                                   /* a VertexNodeList */
_Static_assert(offsetof(DrawnList, pool) == 0x14, "DrawnList layout");
_Static_assert(offsetof(DrawnList, free) == offsetof(VertexNodeList, free), "DrawnList layout");
typedef struct { uint32_t vtable, unknown_0x04; DrawnList list[2]; } DrawnLists;               /* +0x08, +0x2C */
_Static_assert(offsetof(DrawnLists, list) == 0x08 && sizeof(DrawnList) == 0x24, "DrawnLists layout");
typedef struct { uint32_t unknown_0x00[2], release; } PoolAllocatorVtable;                     /* +0x08  (block) */

static uint32_t drawn_list(uint32_t self, uint32_t i)
{
    return self + (uint32_t)offsetof(DrawnLists, list) + i * (uint32_t)sizeof(DrawnList);
}
static void drawn_list_delete_things(uint32_t list)
{
    for (uint32_t at = GUEST(const DrawnList, list)->next; at != list; at = GUEST(const DrawnNode, at)->next)
        guest_thiscall(WORLD_DELETE_LATER_VA, world_va(), 1, &GUEST(const DrawnNode, at)->drawable.thing);
}
static void drawn_list_keep_things(uint32_t self, uint32_t list)
{
    for (uint32_t at = GUEST(const DrawnList, list)->next; at != list; at = GUEST(const DrawnNode, at)->next) {
        const uint32_t drawable = at + (uint32_t)offsetof(DrawnNode, drawable);
        guest_thiscall(DRAWN_LIST_KEEP_VA, self, 1, &drawable);
    }
}
static void drawn_list_empty(uint32_t list, uint32_t out)
{
    const uint32_t arguments[3] = { out, GUEST(const DrawnList, list)->next, list };
    guest_thiscall(VERTEX_NODES_ERASE_VA, list, 3, arguments);
}
static void drawn_list_free_pool(uint32_t list_va)
{
    const DrawnList *list = GUEST(const DrawnList, list_va);
    if (!list->owns_pool)
        return;
    const uint32_t pool = list->pool, allocator = guest_call(POOL_ALLOCATOR_NOW_VA, 0, 0, 0, NULL);
    guest_thiscall(GUEST(const PoolAllocatorVtable, GUEST_U32(allocator))->release, allocator, 1, &pool);
}

static void drawn_lists_destroy(uint32_t self, uint32_t out)
{
    GUEST(DrawnLists, self)->vtable = VTABLE_22AF4C;
    drawn_list_delete_things(drawn_list(self, 0));
    drawn_list_delete_things(drawn_list(self, 1));
    guest_thiscall(WORLD_DELETE_WAITING_VA, world_va(), 0, NULL);
    guest_thiscall(WORLD_LIST_TAKE_OFF_VA, world_va() + WORLD_LIST_30D8, 1, &self);
    for (uint32_t i = 2; i-- != 0;) {
        drawn_list_empty(drawn_list(self, i), out);
        drawn_list_free_pool(drawn_list(self, i));
    }
}

static void drawn_lists_empty(uint32_t self, bool keep, uint32_t out)
{
    if (keep) {
        drawn_list_keep_things(self, drawn_list(self, 0));
        drawn_list_empty(drawn_list(self, 0), out);
        return;
    }
    for (uint32_t i = 0; i < 2; i++) {
        drawn_list_delete_things(drawn_list(self, i));
        drawn_list_empty(drawn_list(self, i), out);
    }
}

/* thiscall, plain ret; a local and four saved registers; the deleting destructor 0x00066D90 reads no
 * result. What is deleted has no bound: objects_writes_decline, for both. */
void memory_glue_drawn_lists_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    drawn_lists_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* thiscall (keep: a byte), ret 4; three saved registers; the argument's slot takes the unread results;
 * its callers read none */
void memory_glue_drawn_lists_empty(void)
{
    const uint32_t entry = g_esp;
    const bool keep = (uint8_t)guest_arg(0) != 0;
    g_esp = entry - 12u;
    drawn_lists_empty(g_ecx, keep, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0006C790: destroy the object with the vtable 0x0022B658 (made by 0x0006C500): it leaves the world's list, and its two
 * rings are emptied: one of plain blocks, then one of missions; what is left of each goes with its nodes. */
#define VTABLE_TWO_RINGS       0x0022B658u
#define BLOCK_RING_CLEAR_VA    0x0006C800u   /* thiscall on the ring: holder_ring_clear */
#define MISSION_RING_CLEAR_VA  0x0006C870u   /* thiscall on the ring */
#define TWO_RINGS_BASE_END_VA  0x00111590u   /* thiscall (): slot_object_destroy */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x0C];
    uint32_t blocks[4];          /* +0x10  a HolderRing */
    uint32_t missions[4];        /* +0x20 */
} TwoRings;
_Static_assert(offsetof(TwoRings, missions) == 0x20, "TwoRings layout");

static void ring_nodes_release(uint32_t ring, uint32_t out)
{
    const uint32_t all[3] = { out, GUEST_U32(ring), ring };
    guest_thiscall(RING_RELEASE_VA, ring, 3, all);
}

static void two_rings_destroy(uint32_t self, uint32_t out)
{
    const uint32_t blocks = self + (uint32_t)offsetof(TwoRings, blocks);
    const uint32_t missions = self + (uint32_t)offsetof(TwoRings, missions);
    GUEST(TwoRings, self)->vtable = VTABLE_TWO_RINGS;
    guest_thiscall(WORLD_LIST_TAKE_OFF_VA, world_va() + WORLD_LIST_30D8, 1, &self);
    guest_thiscall(BLOCK_RING_CLEAR_VA, blocks, 0, NULL);
    guest_thiscall(MISSION_RING_CLEAR_VA, missions, 0, NULL);
    ring_nodes_release(missions, out);
    ring_nodes_release(blocks, out);
    guest_thiscall(TWO_RINGS_BASE_END_VA, self, 0, NULL);
}

/* thiscall, plain ret; a local and three saved registers; no result. The missions go too: memory_writes_decline. */
void memory_glue_two_rings_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    two_rings_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x00067150: have a thing drawn: a drawable is made for it in the frame, marked as asked, and goes into the first list,
 * which keeps the best few, or straight into the second. Nothing for no thing. */
#define DRAWABLE_INIT_VA       0x000AA720u   /* thiscall (): construct_22af08 */
#define DRAWN_FIRST_ADD_VA     0x00067040u   /* both: thiscall on the owner (drawable) */
#define DRAWN_SECOND_ADD_VA    0x00066FF0u
#define DRAWABLE_FLAGS_TAKEN   0x0001000Cu   /* of those asked for */
#define DRAWABLE_FLAGS_ALWAYS  0x000441F0u
#define DRAWABLE_ASKED_1000    0x02000000u   /* asks for the next */
#define DRAWABLE_FLAG_1000     0x00001000u
typedef struct {
    uint32_t        vtable, unknown_0x04;
    uint32_t        flags;       /* +0x08 */
    uint8_t         unknown_0x0C[0x1C];
    uint16_t        unknown_0x28, unknown_0x2A;
    uint32_t        unknown_0x2C, unknown_0x30, unknown_0x34, unknown_0x38, unknown_0x3C;
    uint32_t        thing;       /* +0x40 */
    uint32_t        unknown_0x44[2];
    OwnedVertexData data;        /* +0x4C */
} NewDrawable;
_Static_assert(offsetof(NewDrawable, unknown_0x28) == 0x28, "NewDrawable layout");
_Static_assert(offsetof(NewDrawable, thing) == offsetof(DrawableCopy, thing), "NewDrawable layout");
_Static_assert(offsetof(NewDrawable, data) == 0x4C, "NewDrawable layout");
enum { NEW_DRAWABLE_BYTES = 0x54 };

static uint32_t drawable_flags(uint32_t asked)
{
    const uint32_t flags = (asked & DRAWABLE_FLAGS_TAKEN) | DRAWABLE_FLAGS_ALWAYS;
    return asked & DRAWABLE_ASKED_1000 ? flags | DRAWABLE_FLAG_1000 : flags;
}

static void drawn_lists_add_thing(uint32_t self, uint32_t thing, uint32_t asked, bool second, uint32_t drawable_va)
{
    NewDrawable *drawable = GUEST(NewDrawable, drawable_va);
    if (!thing)
        return;
    guest_thiscall(DRAWABLE_INIT_VA, drawable_va, 0, NULL);
    drawable->thing = thing;
    drawable->flags = drawable_flags(asked);
    drawable->unknown_0x28 = 1;
    drawable->unknown_0x2A = 1;
    drawable->unknown_0x30 = 0;
    drawable->unknown_0x2C = 0;
    drawable->unknown_0x38 = 0;
    guest_thiscall(second ? DRAWN_SECOND_ADD_VA : DRAWN_FIRST_ADD_VA, self, 1, &drawable_va);
    guest_thiscall(VERTEX_DATA_RELEASE_VA, drawable_va + (uint32_t)offsetof(NewDrawable, data), 0, NULL);
}

/* thiscall (thing, flags, a byte), ret 0xC; the drawable is the frame, two saved registers; no caller reads a result:
 * memory_writes_decline */
void memory_glue_drawn_lists_add_thing(void)
{
    const uint32_t entry = g_esp, thing = guest_arg(0), asked = guest_arg(1);
    const bool second = (guest_arg(2) & 0xFFu) != 0;
    g_esp = entry - NEW_DRAWABLE_BYTES - 8u;
    drawn_lists_add_thing(g_ecx, thing, asked, second, entry - NEW_DRAWABLE_BYTES);
    g_esp = entry;
    guest_return(12);
}

/* 0x0006B6D0: allocate from the current allocator at an alignment given by address. */
#define ALLOCATOR_CURRENT_VA 0x000D8110u     /* () -> the current allocator */
typedef struct { uint32_t unknown_0x00, allocate; } AlignedAllocatorVtable;                    /* +0x04  (bytes, alignment) */
_Static_assert(offsetof(AlignedAllocatorVtable, allocate) == HEAP_ALLOC_SLOT, "AlignedAllocatorVtable layout");

static uint32_t allocate_aligned(uint32_t bytes, uint32_t alignment)
{
    const uint32_t arguments[2] = { bytes, alignment };
    const uint32_t allocator = guest_call(ALLOCATOR_CURRENT_VA, 0, 0, 0, NULL);
    return guest_thiscall(GUEST(const AlignedAllocatorVtable, GUEST_U32(allocator))->allocate, allocator, 2, arguments);
}

/* cdecl (bytes, alignment *), one saved register; the result is the block, or 0 */
void memory_glue_allocate_aligned(void)
{
    const uint32_t entry = g_esp, bytes = guest_arg(0), alignment = GUEST_U32(guest_arg(1));
    g_esp = entry - 4u;
    g_eax = allocate_aligned(bytes, alignment);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_allocate_aligned(GuestRange *out, int max)
{
    if (heap_alloc_target() != HEAP_ALLOC_GROW_VA)
        return -1;                       /* some other allocator: unknown */
    return memory_alloc_or_grow_writes(out, max, 0, context_stack()->current, guest_arg(0), GUEST_U32(guest_arg(1)));
}

/* 0x00065FC0: construct an object of the class with the vtable 0x0022AE2C (its destructor is 0x00065F80):
 * it joins a list of the world's and looks up eight things by name in the table at 0x0028677C. */
#define VTABLE_22AE2C        0x0022AE2Cu
#define NAMED_TABLE_GLOBAL   0x0028677Cu
#define NAMED_TABLE_FIND_VA  0x00110570u     /* thiscall (name) */
#define MEMORY_FILL_VA       0x000D51D0u     /* registers: to, value; (bytes) */
enum { EIGHT_NAMES = 8 };
typedef struct {
    uint32_t vtable;
    uint32_t found[EIGHT_NAMES]; /* +0x04 */
    uint32_t field_0x24;
} Class22AE2C;
_Static_assert(offsetof(Class22AE2C, field_0x24) == 0x24, "Class22AE2C layout");

static void class_22ae2c_init(Class22AE2C *o, uint32_t self)
{
    static const uint32_t names[EIGHT_NAMES] = {
        0x99D32BBFu, 0xB5FB44FDu, 0xB8B86224u, 0xBC797F93u, 0xA23E2F96u, 0xA6FF3221u, 0xABBC14F8u, 0xAF7D094Fu
    };
    const uint32_t bytes = (uint32_t)sizeof o->found;
    o->vtable = VTABLE_22AE2C;
    o->field_0x24 = 0;
    world_list_join(WORLD_LIST_30D8, self);
    guest_call(MEMORY_FILL_VA, self + (uint32_t)offsetof(Class22AE2C, found), 0, 1, &bytes);
    for (int i = 0; i < EIGHT_NAMES; i++)
        o->found[i] = guest_thiscall(NAMED_TABLE_FIND_VA, GUEST_U32(NAMED_TABLE_GLOBAL), 1, &names[i]);
}

/* thiscall, plain ret; the names are a local, three saved registers; the object is the result */
void memory_glue_class_22ae2c_init(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 0x2Cu;
    class_22ae2c_init(GUEST(Class22AE2C, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_class_22ae2c_init(GuestRange *out, int max)
{
    return world_list_join_writes(out, max, add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Class22AE2C)),
                                  WORLD_LIST_30D8);
}

/* 0x00068A20, 0x00068220: construct and take down an object of the class with the vtable 0x0022AFA4. It
 * holds fixed arrays of records (six of 56-byte ones, two of 64-byte ones), three vectors of words and two
 * rings, and is in a list of the world's. What it is for is not known. */
#define VTABLE_22AFA4          0x0022AFA4u
#define FIVE_RECORDS_INIT_VA   0x000674F0u   /* thiscall */
#define FIVE_RECORDS_ERASE_VA  0x000678B0u   /* thiscall (first, last) */
#define FIVE_DESCRIPTORS_INIT_VA  0x000677B0u  /* thiscall */
#define FIVE_DESCRIPTORS_ERASE_VA 0x00067480u  /* thiscall (first, last) */
#define WORD_VECTOR_ERASE_VA   0x00011C50u   /* thiscall (first, last) */
#define LINK_RING_RELEASE_VA   0x000F8B50u   /* thiscall on the ring: (out, first, last) */
#define WORLD_LIST_REMOVE_VA   0x0002FB70u   /* thiscall on the list: (object) */
#define ORIGIN_VA              0x00278BECu   /* a vec3 */
enum { RECORD_SETS = 6, WORD_BLOCKS = 2, LINK_RINGS = 2 };
typedef struct { uint32_t count; uint8_t record[5][0x38]; } FiveRecords;
typedef struct { uint32_t count; uint8_t record[5][0x40]; } FiveDescriptors;
typedef struct { uint32_t next, prev, count; } LinkRing;
typedef struct {
    uint32_t        vtable;
    uint8_t         field_0x04, unknown_0x05[3];
    FiveRecords     records[RECORD_SETS];
    FiveDescriptors first;       /* +0x6B0 */
    uint32_t        cleared[5];  /* +0x7F4 */
    FiveDescriptors second;      /* +0x808 */
    uint32_t        field_0x94C, field_0x950;
    StoredVector    words;       /* +0x954 */
    uint32_t        field_0x960;
    LinkRing        ring[LINK_RINGS];                /* +0x964 */
    StoredVector    blocks[WORD_BLOCKS];             /* +0x97C */
    uint32_t        field_0x994;
    VectorTriple    place[2];    /* +0x998 */
} Class22AFA4;
_Static_assert(sizeof(FiveRecords) == 0x11C, "FiveRecords size");
_Static_assert(offsetof(Class22AFA4, first) == 0x6B0, "Class22AFA4 layout");
_Static_assert(offsetof(Class22AFA4, cleared) == 0x7F4, "Class22AFA4 layout");
_Static_assert(offsetof(Class22AFA4, second) == 0x808, "Class22AFA4 layout");
_Static_assert(offsetof(Class22AFA4, words) == 0x954, "Class22AFA4 layout");
_Static_assert(offsetof(Class22AFA4, ring) == 0x964, "Class22AFA4 layout");
_Static_assert(offsetof(Class22AFA4, blocks) == 0x97C, "Class22AFA4 layout");
_Static_assert(offsetof(Class22AFA4, place) == 0x998, "Class22AFA4 layout");
_Static_assert(sizeof(Class22AFA4) == 0x9B0, "Class22AFA4 size");
#define CLASS_22AFA4(self, member) ((self) + (uint32_t)offsetof(Class22AFA4, member))

static uint32_t class_22afa4_records(uint32_t self, uint32_t i)
{
    return CLASS_22AFA4(self, records) + i * (uint32_t)sizeof(FiveRecords);
}
static uint32_t class_22afa4_ring(uint32_t self, uint32_t i)
{
    return CLASS_22AFA4(self, ring) + i * (uint32_t)sizeof(LinkRing);
}

static void class_22afa4_init(Class22AFA4 *o, uint32_t self)
{
    const uint32_t bytes = (uint32_t)sizeof o->cleared;
    o->vtable = VTABLE_22AFA4;
    o->field_0x04 = 1;
    for (uint32_t i = 0; i < RECORD_SETS; i++)
        guest_thiscall(FIVE_RECORDS_INIT_VA, class_22afa4_records(self, i), 0, NULL);
    guest_thiscall(FIVE_DESCRIPTORS_INIT_VA, CLASS_22AFA4(self, first), 0, NULL);
    guest_thiscall(FIVE_DESCRIPTORS_INIT_VA, CLASS_22AFA4(self, second), 0, NULL);
    o->field_0x94C = 0xFFFFFFFFu;
    o->field_0x950 = 0;
    stored_vector_init(&o->words, NO_PASSING_VALUE, VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
    o->field_0x960 = 0;
    for (uint32_t i = 0; i < LINK_RINGS; i++)
        o->ring[i] = (LinkRing){ class_22afa4_ring(self, i), class_22afa4_ring(self, i), 0 };
    for (uint32_t i = 0; i < WORD_BLOCKS; i++)
        stored_vector_init(&o->blocks[i], NO_PASSING_VALUE, VECTOR_FIRST_CAPACITY, VECTOR_DWORD_BYTES);
    o->field_0x994 = 0;
    o->place[0] = *GUEST(const VectorTriple, ORIGIN_VA);
    o->place[1] = *GUEST(const VectorTriple, ORIGIN_VA);
    guest_call(MEMORY_FILL_VA, CLASS_22AFA4(self, cleared), 0, 1, &bytes);
    world_list_join(WORLD_LIST_30D8, self);
}

/* what is left of an array when the records from the first to the last are erased: nothing */
static void inline_records_erase(uint32_t erase_va, uint32_t array_va, uint32_t record_bytes)
{
    const uint32_t first = array_va + (uint32_t)offsetof(FiveRecords, record);
    const uint32_t all[2] = { first, first + GUEST(const FiveRecords, array_va)->count * record_bytes };
    guest_thiscall(erase_va, array_va, 2, all);
}

/* `out_va`: where the ring's release leaves the link it stopped at, which nothing reads */
static void class_22afa4_destroy(Class22AFA4 *o, uint32_t self, uint32_t out_va)
{
    o->vtable = VTABLE_22AFA4;
    guest_thiscall(WORLD_LIST_REMOVE_VA, world_va() + WORLD_LIST_30D8, 1, &self);
    for (uint32_t i = WORD_BLOCKS; i-- > 0; ) {
        o->blocks[i].count = 0;
        game_free(o->blocks[i].block);
    }
    for (uint32_t i = LINK_RINGS; i-- > 0; ) {
        const uint32_t ring = class_22afa4_ring(self, i), all[3] = { out_va, o->ring[i].next, ring };
        guest_thiscall(LINK_RING_RELEASE_VA, ring, 3, all);
    }
    const uint32_t words[2] = { o->words.block, o->words.block + o->words.count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(WORD_VECTOR_ERASE_VA, CLASS_22AFA4(self, words), 2, words);
    game_free(o->words.block);
    inline_records_erase(FIVE_DESCRIPTORS_ERASE_VA, CLASS_22AFA4(self, second), (uint32_t)sizeof o->second.record[0]);
    inline_records_erase(FIVE_DESCRIPTORS_ERASE_VA, CLASS_22AFA4(self, first), (uint32_t)sizeof o->first.record[0]);
    for (uint32_t i = RECORD_SETS; i-- > 0; )
        inline_records_erase(FIVE_RECORDS_ERASE_VA, class_22afa4_records(self, i), (uint32_t)sizeof o->records[0].record[0]);
}

/* thiscall, plain ret, four saved registers; the object is the result */
void memory_glue_class_22afa4_init(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 16u;
    class_22afa4_init(GUEST(Class22AFA4, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_class_22afa4_init(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Class22AFA4));
    n = world_list_join_writes(out, max, n, WORLD_LIST_30D8);
    HeapPreview p = heap_preview_begin(out, max, n);
    for (int i = 0; i < 1 + WORD_BLOCKS; i++)
        heap_preview_alloc(&p, VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES);
    return p.n;
}

/* thiscall, plain ret; two locals and four saved registers; its caller, the deleting destructor
 * 0x00068B50, reads no result. A chain of frees and list changes: objects_writes_decline. */
void memory_glue_class_22afa4_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 24u;
    class_22afa4_destroy(GUEST(Class22AFA4, self), self, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x00068BB0, 0x00068D10, 0x00068DC0: three steps of that object's frame (0x00068EE0). It keeps things of up
 * to five kinds about in the world (`first`: `cleared` counts what there is of each, by size) and has five
 * orders for a number of things that are not renewed (`second`). A step for `first` makes up what is
 * missing of a kind, when the player's state allows the kind (+0x950) and both its times are over; the next
 * one makes what each order still asks for, and an order that is complete is dropped. The third refills,
 * every half second, the rings of places the things are put at (0x00068730). */
#define KEPT_THING_CREATE_VA   0x000683B0u   /* thiscall (order): the thing, or 0 */
#define KEPT_PLACES_MIX_VA     0x00068930u   /* thiscall (ring) */
#define KEPT_PLACES_REFILL_VA  0x00068730u   /* thiscall (ring) */
#define KEPT_CEIL_VA           0x000D41C0u   /* stdcall (float) -> ST0 */
#define KEPT_TO_INTEGER_VA     0x00139AF0u   /* argument on the x87 */
#define KEPT_RANDOM_VA         0x000D4300u   /* thiscall on the generator: (float[2]) -> ST0 */
#define KEPT_GENERATOR_VA      0x00278A58u
#define KEPT_THING_KIND_BIT    0x04000000u   /* of a thing's flags, shifted by the kind's number */
#define KEPT_REFILL_SECONDS    0.5f
#define KEPT_RETRY_SECONDS     0.1f
enum { KEPT_MIXES_PLACES = 2 };
typedef struct {
    uint32_t unknown_0x00[2];
    int32_t  count;              /* +0x08  how many */
    int32_t  size;               /* +0x0C  what each counts for */
    uint8_t  unknown_0x10[8];
    float    wait[2];            /* +0x18  between turns, least and most */
    float    wait_short[2];      /* +0x20  when not all could be made */
    uint32_t flags;              /* +0x28  also the player's states it is for */
    uint32_t ring;               /* +0x2C  which places: 0 or 1 */
    uint8_t  unknown_0x30[8];
    float    until_start;        /* +0x38 */
    float    until_next;         /* +0x3C */
} KeptOrder;
_Static_assert(offsetof(KeptOrder, wait) == 0x18, "KeptOrder layout");
_Static_assert(offsetof(KeptOrder, flags) == 0x28, "KeptOrder layout");
_Static_assert(offsetof(KeptOrder, until_start) == 0x38, "KeptOrder layout");
_Static_assert(sizeof(KeptOrder) == 0x40, "KeptOrder size");
typedef struct { uint32_t next, prev; uint8_t unknown_0x08[0x14]; uint8_t is_used; } PlaceNode;  /* +0x1C */
_Static_assert(offsetof(PlaceNode, is_used) == 0x1C, "PlaceNode layout");

static uint32_t kept_orders(uint32_t orders_va) { return orders_va + (uint32_t)offsetof(FiveDescriptors, record); }
static uint32_t kept_orders_end(uint32_t orders_va)
{
    return kept_orders(orders_va) + GUEST(const FiveDescriptors, orders_va)->count * (uint32_t)sizeof(KeptOrder);
}

/* a time runs down; is it over? (a NaN is not) */
static bool kept_time_over(float *time, float dt)
{
    const double left = x87_sub(*time, dt);
    *time = (float)left;
    return left < *GUEST(const float, GAME_FLOAT_0_VA);
}
static float kept_random(uint32_t range_va)
{
    guest_thiscall(KEPT_RANDOM_VA, KEPT_GENERATOR_VA, 1, &range_va);
    return (float)guest_pop_st0();
}

/* count - ceil(there / size) */
static int32_t kept_missing(const KeptOrder *order, uint32_t there)
{
    const float whole = (float)x87_div((int32_t)there, order->size);
    uint32_t bits;
    memcpy(&bits, &whole, sizeof bits);
    guest_thiscall(KEPT_CEIL_VA, 0, 1, &bits);               /* its result stays on the x87 */
    return (int32_t)((uint32_t)order->count - guest_thiscall(KEPT_TO_INTEGER_VA, 0, 0, NULL));
}

static void kept_kind_fill(uint32_t self, uint32_t order_va, uint32_t *there, uint32_t kind)
{
    KeptOrder *order = GUEST(KeptOrder, order_va);
    const int32_t missing = kept_missing(order, *there);
    int32_t made = 0;
    for (int32_t i = 0; i < missing; i++) {
        const uint32_t thing = guest_thiscall(KEPT_THING_CREATE_VA, self, 1, &order_va);
        if (!thing)
            continue;
        *there += (uint32_t)order->size;
        GUEST(FlaggedThing, thing)->flags |= KEPT_THING_KIND_BIT << (kind & 31u);
        made++;
    }
    if (missing > 0 && made != missing)
        order->until_next = kept_random(order_va + (uint32_t)offsetof(KeptOrder, wait_short));
    if (order->until_next < *GUEST(const float, GAME_FLOAT_0_VA))
        order->until_next = kept_random(order_va + (uint32_t)offsetof(KeptOrder, wait));
}

static void kept_kinds_step(uint32_t self, float dt)
{
    const uint32_t orders = CLASS_22AFA4(self, first);
    uint32_t at = kept_orders(orders);
    for (uint32_t kind = 0; at != kept_orders_end(orders); kind++, at += (uint32_t)sizeof(KeptOrder)) {
        KeptOrder *order = GUEST(KeptOrder, at);
        const uint32_t flags = order->flags;
        if (!(GUEST(const Class22AFA4, self)->field_0x950 & flags))
            continue;
        if (!kept_time_over(&order->until_start, dt) || !kept_time_over(&order->until_next, dt))
            continue;
        if (flags & KEPT_MIXES_PLACES)
            guest_thiscall(KEPT_PLACES_MIX_VA, self, 1, &order->ring);
        kept_kind_fill(self, at, GUEST(uint32_t, CLASS_22AFA4(self, cleared)) + kind, kind);
    }
}

static void kept_order_make(uint32_t self, uint32_t order_va)
{
    KeptOrder *order = GUEST(KeptOrder, order_va);
    int32_t made = 0;
    for (int32_t i = 0; i < order->count; i++) {
        if (guest_thiscall(KEPT_THING_CREATE_VA, self, 1, &order_va))
            made++;
        else
            order->until_start = KEPT_RETRY_SECONDS;
    }
    order->count -= made;
}

static void kept_orders_step(uint32_t self, float dt)
{
    const uint32_t orders = CLASS_22AFA4(self, second);
    for (uint32_t at = kept_orders(orders); at != kept_orders_end(orders);) {
        const uint32_t one[2] = { at, at + (uint32_t)sizeof(KeptOrder) };
        if (kept_time_over(&GUEST(KeptOrder, at)->until_start, dt))
            kept_order_make(self, at);
        if (GUEST(const KeptOrder, at)->count > 0)
            at += (uint32_t)sizeof(KeptOrder);
        else
            guest_thiscall(FIVE_DESCRIPTORS_ERASE_VA, orders, 2, one);
    }
}

/* which of the two rings the orders use */
static void kept_rings_used(uint32_t orders, bool used[LINK_RINGS])
{
    for (uint32_t at = kept_orders(orders); at != kept_orders_end(orders); at += (uint32_t)sizeof(KeptOrder))
        used[GUEST(const KeptOrder, at)->ring != 0] = true;
}

static void kept_places_step(uint32_t self, float dt)
{
    Class22AFA4 *o = GUEST(Class22AFA4, self);
    float *until_next = GUEST(float, CLASS_22AFA4(self, field_0x994));
    bool used[LINK_RINGS] = { false, false };
    if (!kept_time_over(until_next, dt) || (o->first.count == 0 && o->second.count == 0))
        return;
    kept_rings_used(CLASS_22AFA4(self, first), used);
    kept_rings_used(CLASS_22AFA4(self, second), used);
    for (uint32_t i = 0; i < LINK_RINGS; i++)
        if (used[i])
            guest_thiscall(KEPT_PLACES_REFILL_VA, self, 1, &i);
    *until_next = KEPT_REFILL_SECONDS;
    for (uint32_t i = 0; i < LINK_RINGS; i++) {
        const uint32_t ring = class_22afa4_ring(self, i);
        for (uint32_t at = GUEST(const LinkRing, ring)->next; at != ring; at = GUEST(const PlaceNode, at)->next)
            GUEST(PlaceNode, at)->is_used = 0;
    }
}

/* All three: thiscall (dt), ret 4; 0x00068EE0 reads no result. Making a thing has no bound:
 * objects_writes_decline. */
void memory_glue_kept_kinds_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 28u;                     /* three locals, four saved registers */
    kept_kinds_step(g_ecx, *GUEST(const float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

void memory_glue_kept_orders_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;                     /* a local, four saved registers */
    kept_orders_step(g_ecx, *GUEST(const float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

void memory_glue_kept_places_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;                     /* three saved registers, fewer by the second refill */
    kept_places_step(g_ecx, *GUEST(const float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}


/* 0x00122C70, 0x00122C90: where the film decoder gets its memory and gives it back (0x00123180 hands
 * it both): the game's current heap, its own allocate and free methods, on 128-byte boundaries. */
#define CONTEXT_CURRENT_VA 0x000D8110u       /* () -> the current heap */
enum { FILM_MEMORY_ALIGN = 0x80 };
typedef struct {
    uint32_t unknown_0x00;
    uint32_t allocate;           /* +0x04  (size, align) */
    uint32_t release;            /* +0x08  (block) */
} HeapVtable;
_Static_assert(offsetof(HeapVtable, allocate) == HEAP_ALLOC_SLOT, "HeapVtable layout");
_Static_assert(offsetof(HeapVtable, release) == HEAP_FREE_SLOT, "HeapVtable layout");

static uint32_t film_memory_take(uint32_t size)
{
    const uint32_t heap = guest_thiscall(CONTEXT_CURRENT_VA, 0, 0, NULL);
    const uint32_t vtable = GUEST_U32(heap), args[2] = { size, FILM_MEMORY_ALIGN };
    return guest_call(GUEST(const HeapVtable, vtable)->allocate, heap, vtable, 2, args);
}

static uint32_t film_memory_give_back(uint32_t block)
{
    const uint32_t heap = guest_thiscall(CONTEXT_CURRENT_VA, 0, 0, NULL);
    const uint32_t vtable = GUEST_U32(heap);
    return guest_call(GUEST(const HeapVtable, vtable)->release, heap, vtable, 1, &block);
}

/* stdcall (size); ret 4; the block is the result */
void memory_glue_film_memory_take(void)
{
    g_eax = film_memory_take(guest_arg(0));
    guest_return(4);
}

/* stdcall (block); a tail jump into the method, which pops the argument; its result is the result */
void memory_glue_film_memory_give_back(void)
{
    g_eax = film_memory_give_back(guest_arg(0));
    guest_return(4);
}

/* -1 for a heap class other than the two known ones, and where memory_alloc_or_grow_writes declines */
int memory_writes_film_memory_take(GuestRange *out, int max)
{
    const uint32_t heap = context_stack()->current, target = heap_alloc_target();
    if (target == HEAP_ALLOC_GROW_VA)
        return memory_alloc_or_grow_writes(out, max, 0, heap, guest_arg(0), FILM_MEMORY_ALIGN);
    if (target == HEAP_ALLOC_FIXED_VA)
        return memory_heap_alloc_writes(out, max, 0, heap, guest_arg(0), FILM_MEMORY_ALIGN, 1u);
    return -1;
}

int memory_writes_film_memory_give_back(GuestRange *out, int max)
{
    return memory_free_writes(out, max, 0, guest_arg(0));
}

/* 0x0012A640: append a value to a vector of owned objects and store where it went in *place_out:
 * vector_append_at (0x00095DC0) with those vectors' own step for opening a gap. */
#define OWNED_VECTOR_OPEN_GAP_VA 0x00129840u  /* thiscall (to, from) */

static uint32_t owned_vector_append_at(uint32_t vec, uint32_t place_out, uint32_t value)
{
    const int32_t index = (int32_t)GUEST(const StoredVector, vec)->count;
    const uint32_t end = vector_element(vec, index), args[2] = { end + VECTOR_DWORD_BYTES, end };
    guest_thiscall(OWNED_VECTOR_OPEN_GAP_VA, vec, 2, args);
    *GUEST(uint32_t, place_out) = vector_place_value(vector_element(vec, index), value);
    return place_out;
}

/* thiscall (place_out, value); ret 8; place_out is the result; two registers saved before the call.
 * It writes what memory_writes_vector_append_at declares. */
void memory_glue_owned_vector_append_at(void)
{
    const uint32_t vec = g_ecx, place_out = guest_arg(0), value = guest_arg(1), entry = g_esp;
    g_esp = entry - 8u;
    g_eax = owned_vector_append_at(vec, place_out, value);
    g_esp = entry;
    guest_return(8);
}

/* 0x0012AD60 (slot +0x38 of every physics-body vtable): set one of a body's attributes, kept as pairs
 * of key and value by the simulation's object. An old value goes first, so the new pair is the last. */
#define ATTRIBUTE_TAKE_VA 0x000C3430u        /* thiscall (out, key) */
#define ATTRIBUTE_ADD_VA  0x000C35C0u        /* thiscall (key, value): nothing when the key is there */
typedef struct { uint32_t unknown_0x00; uint32_t simulated; } AttributedBody;          /* +0x04  KeyedPairOwner * */
_Static_assert(offsetof(AttributedBody, simulated) == 0x04, "AttributedBody layout");

/* the place of `key`, or -1 */
static int32_t keyed_pairs_find(const WordVector *pairs, uint32_t key)
{
    for (int32_t i = 0; i < (int32_t)pairs->count; i++)
        if (GUEST(const VectorPair, pairs->block)[i].word[0] == key)
            return i;
    return -1;
}

/* `old_value`: room for the value that goes, which is not looked at */
static void body_attribute_set(const AttributedBody *body, uint32_t value, uint32_t key, uint32_t old_value)
{
    const uint32_t take[2] = { old_value, key }, add[2] = { key, value };
    if (keyed_pairs_find(&GUEST(const KeyedPairOwner, body->simulated)->pairs, key) >= 0)
        guest_thiscall(ATTRIBUTE_TAKE_VA, body->simulated, 2, take);
    guest_thiscall(ATTRIBUTE_ADD_VA, body->simulated, 2, add);
}

/* thiscall (value, key); ret 8; the old value is put into the key's own argument slot. No caller
 * reads a result. Two registers are saved, and a third while the old value is taken out. */
void memory_glue_body_attribute_set(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0), key = guest_arg(1);
    g_esp = entry - 8u;
    body_attribute_set(GUEST(const AttributedBody, g_ecx), value, key, entry + 8u);
    g_esp = entry;
    guest_return(8);
}

/* A new key: an append. A known one: the key's slot, the count and the pairs from its place on; the
 * append then has the room that the pair taken out left. */
int memory_writes_body_attribute_set(GuestRange *out, int max)
{
    const uint32_t pairs_va = GUEST(const AttributedBody, g_ecx)->simulated + (uint32_t)offsetof(KeyedPairOwner, pairs);
    const WordVector *pairs = GUEST(const WordVector, pairs_va);
    const int32_t at = keyed_pairs_find(pairs, guest_arg(1));
    const uint32_t size = (uint32_t)sizeof(VectorPair);
    if (at < 0)
        return vector_append_ranges(out, max, pairs_va, size);
    int n = add_write_range(out, max, 0, pairs_va, sizeof(WordVector));
    n = add_write_range(out, max, n, g_esp + 8u, sizeof(uint32_t));
    return add_write_range(out, max, n, pairs->block + (uint32_t)at * size, (pairs->count - (uint32_t)at) * size);
}

/* 0x0012D2B0: give a limb's body (0x002377C8) its listener: noted in the body, and entered in the
 * entity's two lists of listeners (+0x60, and +0x7C under the address of its second part) unless it
 * is in them. Without a listener 0 is entered (kept). entity_holder_take_listener, above, is the
 * other bodies' version, which does not look first. */
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t entity;             /* +0x20  FourListOwner * */
    uint8_t  unknown_0x24[0x24];
    uint32_t listener;           /* +0x48 */
} LimbListenerHolder;
_Static_assert(offsetof(LimbListenerHolder, entity) == 0x20, "LimbListenerHolder layout");
_Static_assert(offsetof(LimbListenerHolder, listener) == 0x48, "LimbListenerHolder layout");

static uint32_t listener_second_part(uint32_t listener) { return listener ? listener + LISTENER_SECOND_PART : 0; }

/* `argument`: where the original keeps the second part's address when it enters it */
static void limb_set_listener(LimbListenerHolder *limb, uint32_t listener, uint32_t *argument)
{
    limb->listener = listener;
    if (!word_vector_has(&GUEST(const FourListOwner, limb->entity)->list_0x60, listener))
        guest_thiscall(FIRST_LIST_APPEND_VA, limb->entity, 1, &listener);
    if (word_vector_has(&GUEST(const FourListOwner, limb->entity)->list_0x7C, listener_second_part(limb->listener)))
        return;
    const uint32_t part = listener_second_part(listener);
    *argument = part;
    guest_thiscall(SECOND_LIST_APPEND_VA, limb->entity, 1, &part);
}

/* thiscall (listener); ret 4; four saved registers during the first call; the second is a tail jump on
 * the caller's argument slot. Neither caller reads a result. */
void memory_glue_limb_set_listener(void)
{
    const uint32_t entry = g_esp, listener = guest_arg(0);
    g_esp = entry - 0x10u;
    limb_set_listener(GUEST(LimbListenerHolder, g_ecx), listener, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

int memory_writes_limb_set_listener(GuestRange *out, int max)
{
    const uint32_t listener = guest_arg(0), word = (uint32_t)sizeof(uint32_t);
    const uint32_t entity = GUEST(const LimbListenerHolder, g_ecx)->entity;
    const uint32_t first = entity + (uint32_t)offsetof(FourListOwner, list_0x60);
    const uint32_t second = entity + (uint32_t)offsetof(FourListOwner, list_0x7C);
    const bool in_first = word_vector_has(GUEST(const WordVector, first), listener);
    const bool in_second = word_vector_has(GUEST(const WordVector, second), listener_second_part(listener));
    int n = 0;
    if (!in_first && !in_second)
        n = two_vector_append_ranges(out, max, first, word, second, word);
    else if (!in_first || !in_second)
        n = word_vector_append_ranges(out, max, in_first ? second : first);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(LimbListenerHolder, listener), word);
    return add_write_range(out, max, n, g_esp + 4u, word);
}

/* 0x00134FE0: add a corner (four floats) to a body that is described by its corners (vtable
 * 0x00237F00), as long as the simulation has no object made from it. */
typedef struct {
    uint8_t    unknown_0x00[0x24];
    uint32_t   simulated;        /* +0x24  0 until the body is made */
    uint8_t    unknown_0x28[0x38];
    WordVector corners;          /* +0x60  CornerPoint[] */
} CornerBody;
_Static_assert(offsetof(CornerBody, simulated) == 0x24, "CornerBody layout");
_Static_assert(offsetof(CornerBody, corners) == 0x60, "CornerBody layout");
typedef struct { uint32_t word[4]; } CornerPoint;              /* x, y, z, w as bits */

static void corner_body_add(uint32_t body_va, const CornerPoint *corner)
{
    CornerBody *body = GUEST(CornerBody, body_va);
    WordVector *corners = &body->corners;
    if (body->simulated)
        return;
    if (word_vector_full(corners)) {
        const uint32_t args[2] = { body_va + (uint32_t)offsetof(CornerBody, corners), sizeof(CornerPoint) };
        guest_thiscall(VECTOR_RESERVE_DOUBLE_VA, corners->count, 2, args);
    }
    GUEST(CornerPoint, corners->block)[corners->count] = *corner;
    corners->count++;
}

/* thiscall (x, y, z, w); ret 0x10; neither caller reads a result. The 16-byte aligned frame is 0x1C
 * bytes and one saved register. */
void memory_glue_corner_body_add(void)
{
    const uint32_t entry = g_esp;
    g_esp = ((entry - 4u) & ~15u) - 0x20u;
    corner_body_add(g_ecx, GUEST(const CornerPoint, entry + 4u));
    g_esp = entry;
    guest_return(0x10);
}

int memory_writes_corner_body_add(GuestRange *out, int max)
{
    const uint32_t corners = g_ecx + (uint32_t)offsetof(CornerBody, corners);
    if (GUEST(const CornerBody, g_ecx)->simulated)               /* nothing: the vector, for the control */
        return add_write_range(out, max, 0, corners, sizeof(WordVector));
    return vector_append_ranges(out, max, corners, (uint32_t)sizeof(CornerPoint));
}

/* 0x001247E0: a character's stand-in (vtables 0x00235CA8, 0x002371E0) makes its body, a block of 0x98
 * bytes constructed by 0x00136C40 (class 0x00238180), unless it has one. */
#define CHARACTER_BODY_CONSTRUCT_VA 0x00136C40u  /* thiscall (flag) -> the body */
enum { CHARACTER_BODY_BYTES = 0x98, CHARACTER_BODY_BLOCK_BYTES = 200 };      /* the block its constructor takes */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t active_body;        /* +0x0C */
    uint8_t  unknown_0x10[8];
    uint32_t body;               /* +0x18 */
    uint8_t  unknown_0x1C[8];
    uint8_t  body_flag;          /* +0x24  for the constructor */
} CharacterStandIn;
_Static_assert(offsetof(CharacterStandIn, active_body) == 0x0C, "CharacterStandIn layout");
_Static_assert(offsetof(CharacterStandIn, body) == 0x18, "CharacterStandIn layout");
_Static_assert(offsetof(CharacterStandIn, body_flag) == 0x24, "CharacterStandIn layout");

static void stand_in_make_body(CharacterStandIn *stand_in)
{
    const uint32_t bytes = CHARACTER_BODY_BYTES;
    if (stand_in->body)
        return;
    uint32_t body = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
    if (body) {
        const uint32_t flag = stand_in->body_flag;
        body = guest_thiscall(CHARACTER_BODY_CONSTRUCT_VA, body, 1, &flag);
    }
    stand_in->body = body;
    stand_in->active_body = body;
}

/* thiscall; plain ret; one saved register; no caller reads a result */
void memory_glue_stand_in_make_body(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    stand_in_make_body(GUEST(CharacterStandIn, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* the two words, and the two allocations one after another with the body filled in */
int memory_writes_stand_in_make_body(GuestRange *out, int max)
{
    const uint32_t bytes[2] = { CHARACTER_BODY_BYTES, CHARACTER_BODY_BLOCK_BYTES };
    uint32_t made[2];
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CharacterStandIn, active_body), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(CharacterStandIn, body), sizeof(uint32_t));
    return GUEST(const CharacterStandIn, g_ecx)->body ? n : memory_alloc_run_writes(out, max, n, bytes, 2, made);
}

/* 0x001256F0, 0x00125800: the keeper of the ragdolls (0x00286880) gets new room for its lists, empty:
 * the script's Ragdoll.SetPoolSizes(a, b) and Ragdoll.SetGenericPoolSizes(a, b). */
#define POOL_LIST_ERASE_VA 0x00111BD0u       /* thiscall (first, last) */
typedef struct {
    uint8_t  is_borrowed;        /* +0x00  the block is not the list's own */
    uint8_t  unknown_0x01[3];
    int32_t  count;              /* +0x04 */
    uint32_t capacity;           /* +0x08 */
    uint32_t block;              /* +0x0C  words */
} RagdollList;
_Static_assert(sizeof(RagdollList) == 0x10, "RagdollList layout");
typedef struct {
    uint32_t unknown_0x00;
    uint32_t lists[2];           /* +0x04  RagdollList * */
    uint32_t generic_lists[2];   /* +0x0C */
    uint32_t sizes[2];           /* +0x14  the capacities of `lists` */
    uint32_t unknown_0x1C;
    uint32_t unknown_0x20;       /* +0x20  0 at first */
} RagdollKeeper;
_Static_assert(offsetof(RagdollKeeper, generic_lists) == 0x0C, "RagdollKeeper layout");
_Static_assert(offsetof(RagdollKeeper, sizes) == 0x14, "RagdollKeeper layout");
_Static_assert(offsetof(RagdollKeeper, unknown_0x20) == 0x20, "RagdollKeeper layout");

static void ragdoll_list_delete(uint32_t list_va)
{
    const RagdollList *list = GUEST(const RagdollList, list_va);
    const uint32_t all[2] = { list->block, list->block + (uint32_t)list->count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(POOL_LIST_ERASE_VA, list_va, 2, all);
    if (!list->is_borrowed)
        game_free(list->block);
    game_free(list_va);
}

/* 0 when there is no memory for the list */
static uint32_t ragdoll_list_make(uint32_t capacity)
{
    const uint32_t bytes = (uint32_t)sizeof(RagdollList), block_bytes = capacity * (uint32_t)sizeof(uint32_t);
    const uint32_t list_va = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
    if (!list_va)
        return 0;
    RagdollList *list = GUEST(RagdollList, list_va);
    list->is_borrowed = 0;
    list->count = 0;
    list->capacity = capacity;
    list->block = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &block_bytes);
    return list_va;
}

/* The second size is compared with the word at +0x20, not with the size kept (kept), so the second list
 * is made again each time unless that word happens to hold the new size. */
static void ragdoll_keeper_resize(RagdollKeeper *keeper, uint32_t first, uint32_t second)
{
    if (first != keeper->sizes[0]) {
        if (keeper->lists[0])
            ragdoll_list_delete(keeper->lists[0]);
        keeper->sizes[0] = first;
        keeper->lists[0] = ragdoll_list_make(first);
    }
    if (second != keeper->unknown_0x20) {
        if (keeper->lists[1])
            ragdoll_list_delete(keeper->lists[1]);
        keeper->sizes[1] = second;
        keeper->lists[1] = ragdoll_list_make(second);
    }
}

/* Only the first of the old generic lists is freed: the second one is lost (kept). */
static void ragdoll_keeper_resize_generic(RagdollKeeper *keeper, uint32_t first, uint32_t second)
{
    if (keeper->generic_lists[0])
        ragdoll_list_delete(keeper->generic_lists[0]);
    keeper->generic_lists[0] = ragdoll_list_make(first);
    keeper->generic_lists[1] = ragdoll_list_make(second);
}

/* thiscall (first size, second size); ret 8; three saved registers; no caller reads a result */
void memory_glue_ragdoll_keeper_resize(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), second = guest_arg(1);
    g_esp = entry - 0x0Cu;
    ragdoll_keeper_resize(GUEST(RagdollKeeper, g_ecx), first, second);
    g_esp = entry;
    guest_return(8);
}

/* the same with two saved registers */
void memory_glue_ragdoll_keeper_resize_generic(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), second = guest_arg(1);
    g_esp = entry - 8u;
    ragdoll_keeper_resize_generic(GUEST(RagdollKeeper, g_ecx), first, second);
    g_esp = entry;
    guest_return(8);
}

/* Up to four frees with four allocations between and after them: no one entry state names them all. */
int memory_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x00125640, 0x00125680, 0x001256C0: find a ragdoll in one of the keeper's lists, ask whether it is there,
 * take the one at a place out. A place is an element's address; the list's end stands for "not there". */
static uint32_t ragdoll_list_end(const RagdollList *list)
{
    return list->block + (uint32_t)list->count * (uint32_t)sizeof(uint32_t);
}

static uint32_t ragdoll_list_find(const RagdollList *list, uint32_t ragdoll)
{
    const uint32_t end = ragdoll_list_end(list);
    uint32_t place = list->block;
    while (place != end && GUEST_U32(place) != ragdoll)
        place += (uint32_t)sizeof(uint32_t);
    return place;
}

static bool ragdoll_list_has(const RagdollList *list, uint32_t ragdoll, uint32_t *place)
{
    *place = ragdoll_list_find(list, ragdoll);
    return *place != ragdoll_list_end(list);
}

static void ragdoll_list_erase_at(uint32_t list_va, uint32_t place_out, uint32_t place)
{
    const uint32_t one[2] = { place, place + (uint32_t)sizeof(uint32_t) };
    guest_thiscall(POOL_LIST_ERASE_VA, list_va, 2, one);
    GUEST_U32(place_out) = place;
}

/* thiscall (place *, ragdoll); ret 8; eax = the first argument */
void memory_glue_ragdoll_list_find(void)
{
    const uint32_t place_out = guest_arg(0);
    GUEST_U32(place_out) = ragdoll_list_find(GUEST(const RagdollList, g_ecx), guest_arg(1));
    g_eax = place_out;
    guest_return(8);
}

int memory_writes_ragdoll_list_find(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* thiscall (ragdoll); ret 4; the answer in al, above it the place where the search stopped */
void memory_glue_ragdoll_list_has(void)
{
    uint32_t place;
    const bool has = ragdoll_list_has(GUEST(const RagdollList, g_ecx), guest_arg(0), &place);
    g_eax = (place & ~0xFFu) | (has ? 1u : 0u);
    guest_return(4);
}

/* thiscall (place *, place); ret 8; eax = the first argument; one saved register */
void memory_glue_ragdoll_list_erase_at(void)
{
    const uint32_t entry = g_esp, place_out = guest_arg(0), place = guest_arg(1);
    g_esp = entry - 4u;
    ragdoll_list_erase_at(g_ecx, place_out, place);
    g_esp = entry;
    g_eax = place_out;
    guest_return(8);
}

/* the place given back, the count, and the elements from the place on, which move down by one: none
 * for the end, which only makes the list shorter (kept) */
int memory_writes_ragdoll_list_erase_at(GuestRange *out, int max)
{
    const RagdollList *list = GUEST(const RagdollList, g_ecx);
    const uint32_t place = guest_arg(1), end = ragdoll_list_end(list);
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(RagdollList, count), sizeof(int32_t));
    if (place < list->block || place > end)
        return -1;                   /* no caller gives a place outside the list */
    return add_write_range(out, max, n, place, end - place);
}

/* 0x00125460, 0x001254C0: is there a ragdoll for this character already? One of its own kind, or a generic
 * one: the character's class name, and for the plainer model the CRC goes on over "_lod". */
#define NAME_CRC_VA           0x000D54A0u    /* registers: string, starting value */
#define LOD_ENDING_VA         0x002372B8u    /* "_lod" */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t kind; } RagdollSubject;          /* +0x1C */
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t name; } RagdollSubjectKind;      /* +0x50  a CRC */
typedef struct {
    uint8_t  unknown_0x00[0x94];
    uint32_t class_name;         /* +0x94 */
    uint8_t  unknown_0x98[0x78];
    uint32_t subject;            /* +0x110 */
} KeptRagdoll;
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t class_name;         /* +0x28 */
    uint32_t unknown_0x2C;
    uint32_t subject;            /* +0x30 */
} KeptGenericRagdoll;
_Static_assert(offsetof(RagdollSubject, kind) == 0x1C, "RagdollSubject layout");
_Static_assert(offsetof(RagdollSubjectKind, name) == 0x50, "RagdollSubjectKind layout");
_Static_assert(offsetof(KeptRagdoll, class_name) == 0x94, "KeptRagdoll layout");
_Static_assert(offsetof(KeptRagdoll, subject) == 0x110, "KeptRagdoll layout");
_Static_assert(offsetof(KeptGenericRagdoll, subject) == 0x30, "KeptGenericRagdoll layout");

static uint32_t ragdoll_subject_name(uint32_t subject)
{
    return GUEST(const RagdollSubjectKind, GUEST(const RagdollSubject, subject)->kind)->name;
}

static uint32_t ragdoll_keeper_find(const RagdollKeeper *keeper, uint32_t subject)
{
    const RagdollList *list = GUEST(const RagdollList, keeper->lists[0]);
    const uint32_t name = ragdoll_subject_name(subject), end = ragdoll_list_end(list);
    for (uint32_t place = list->block; place != end; place += (uint32_t)sizeof(uint32_t)) {
        const KeptRagdoll *ragdoll = GUEST(const KeptRagdoll, GUEST_U32(place));
        if (ragdoll->class_name == name && ragdoll->subject == subject)
            return GUEST_U32(place);
    }
    return 0;
}

static uint32_t ragdoll_keeper_find_generic(const RagdollKeeper *keeper, uint32_t subject, bool plainer)
{
    uint32_t name = ragdoll_subject_name(subject);
    if (plainer)
        name = guest_call(NAME_CRC_VA, LOD_ENDING_VA, name, 0, NULL);
    const RagdollList *list = GUEST(const RagdollList, keeper->generic_lists[0]);
    const uint32_t end = ragdoll_list_end(list);
    for (uint32_t place = list->block; place != end; place += (uint32_t)sizeof(uint32_t)) {
        const KeptGenericRagdoll *ragdoll = GUEST(const KeptGenericRagdoll, GUEST_U32(place));
        if (ragdoll->class_name == name && ragdoll->subject == subject)
            return GUEST_U32(place);
    }
    return 0;
}

/* thiscall (character); ret 4 */
void memory_glue_ragdoll_keeper_find(void)
{
    g_eax = ragdoll_keeper_find(GUEST(const RagdollKeeper, g_ecx), guest_arg(0));
    guest_return(4);
}

/* thiscall (character, a byte: the plainer model); ret 8; three saved registers */
void memory_glue_ragdoll_keeper_find_generic(void)
{
    const uint32_t entry = g_esp, subject = guest_arg(0);
    const bool plainer = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 0x0Cu;
    const uint32_t found = ragdoll_keeper_find_generic(GUEST(const RagdollKeeper, g_ecx), subject, plainer);
    g_esp = entry;
    g_eax = found;
    guest_return(8);
}

/* 0x00125C70, 0x00125A70: make the keeper (0x00286880), with room for ten ragdolls and fifty generic ones in
 * each list, and its end. It hears one of the world's messages in between. */
#define RAGDOLL_KEEPER_VTABLE     0x002372FCu
#define RAGDOLL_WORLD_VA          0x00286768u    /* -> the world */
#define RAGDOLL_WORLD_HEARERS     0x30A0u        /* in the world: those told of some event */
#define HEARER_ADD_VA             0x0009E310u    /* thiscall (hearer) */
#define HEARER_REMOVE_VA          0x0002FB70u    /* thiscall (hearer) */
#define RAGDOLL_LIST_DESTROY_VA   0x0011B640u    /* thiscall (first, last): delete the objects, erase the places */
#define KEEPER_RESIZE_VA          0x001256F0u    /* thiscall (first size, second size) */
#define KEEPER_RESIZE_GENERIC_VA  0x00125800u
enum { RAGDOLLS_KEPT = 10, GENERIC_RAGDOLLS_KEPT = 50 };
typedef struct { uint32_t vtable; } RagdollKeeperHead;

static void ragdoll_keeper_construct(uint32_t keeper_va)
{
    static const uint32_t k_kept[2] = { RAGDOLLS_KEPT, RAGDOLLS_KEPT };
    static const uint32_t k_generic[2] = { GENERIC_RAGDOLLS_KEPT, GENERIC_RAGDOLLS_KEPT };
    RagdollKeeper *keeper = GUEST(RagdollKeeper, keeper_va);
    memset(keeper, 0, sizeof *keeper);
    keeper->sizes[0] = keeper->sizes[1] = UINT32_MAX;        /* no size yet */
    GUEST(RagdollKeeperHead, keeper_va)->vtable = RAGDOLL_KEEPER_VTABLE;
    guest_thiscall(HEARER_ADD_VA, GUEST_U32(RAGDOLL_WORLD_VA) + RAGDOLL_WORLD_HEARERS, 1, &keeper_va);
    guest_thiscall(KEEPER_RESIZE_VA, keeper_va, 2, k_kept);
    guest_thiscall(KEEPER_RESIZE_GENERIC_VA, keeper_va, 2, k_generic);
}

static void ragdoll_list_destroy_all(uint32_t list_va)
{
    const RagdollList *list = GUEST(const RagdollList, list_va);
    const uint32_t all[2] = { list->block, ragdoll_list_end(list) };
    guest_thiscall(RAGDOLL_LIST_DESTROY_VA, list_va, 2, all);
}

static void ragdoll_keeper_destroy(uint32_t keeper_va)
{
    RagdollKeeper *keeper = GUEST(RagdollKeeper, keeper_va);
    GUEST(RagdollKeeperHead, keeper_va)->vtable = RAGDOLL_KEEPER_VTABLE;
    guest_thiscall(HEARER_REMOVE_VA, GUEST_U32(RAGDOLL_WORLD_VA) + RAGDOLL_WORLD_HEARERS, 1, &keeper_va);
    for (int i = 0; i < 2; i++)
        if ((int32_t)keeper->sizes[i] > 0)
            ragdoll_list_destroy_all(keeper->lists[i]);
    for (int i = 0; i < 2; i++)
        if (keeper->generic_lists[i])
            ragdoll_list_destroy_all(keeper->generic_lists[i]);
    for (int i = 0; i < 2; i++)
        if (keeper->lists[i])
            ragdoll_list_delete(keeper->lists[i]);
    for (int i = 0; i < 2; i++)
        if (keeper->generic_lists[i])
            ragdoll_list_delete(keeper->generic_lists[i]);
}

/* thiscall; plain ret; eax = the keeper; one saved register. Eight allocations: memory_writes_decline. */
void memory_glue_ragdoll_keeper_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    ragdoll_keeper_construct(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* thiscall; plain ret; two saved registers; the caller, the deleting destructor 0x00125CD0, reads no result.
 * Eight frees and every ragdoll's own end: memory_writes_decline. */
void memory_glue_ragdoll_keeper_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    ragdoll_keeper_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* 0x000BA9E0, 0x000BAA70; 0x000BCBB0, 0x000BCC40; 0x000BCCE0, 0x000BCD70: the same
 * local array again (scratch_array_construct, above), twice for elements of 4 bytes and once for elements
 * of 16. */
#define SCRATCH4_HANDLER_VA        0x001AB158u
#define SCRATCH4_SECOND_HANDLER_VA 0x001AB2E8u
#define SCRATCH16_HANDLER_VA       0x001AB308u
typedef struct { uint32_t word[4]; } ScratchElement16;

static uint32_t scratch_sized_bytes(uint32_t count, uint32_t element) { return (count * element + 15u) & ~15u; }

static void scratch_sized_construct(ScratchArray *array, uint32_t count, uint32_t element)
{
    array->data = 0;
    array->count = 0;
    array->capacity = SCRATCH_BORROWED;
    array->data = scratch_take(scratch_sized_bytes(count, element));
    array->block = array->data;
    array->capacity = count | SCRATCH_BORROWED;
    array->block_count = count;
}

static void scratch_sized_destroy(const ScratchArray *array, uint32_t element)
{
    scratch_give_back(array->block, scratch_sized_bytes(array->block_count, element));
    const uint32_t capacity = array->capacity;
    if ((int32_t)capacity < 0)
        return;
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA);
    const uint32_t vtable = GUEST(const ScratchManager, manager_va)->vtable;
    const uint32_t args[3] = { array->data, (capacity & ~SCRATCH_BORROWED) * element, VECTOR_TAG };
    guest_call(GUEST(const ScratchManagerVtable, vtable)->release, manager_va, vtable, 3, args);
}

static void scratch4_array_construct(ScratchArray *array, uint32_t count)        { scratch_sized_construct(array, count, (uint32_t)sizeof(uint32_t)); }
static void scratch4_second_array_construct(ScratchArray *array, uint32_t count) { scratch_sized_construct(array, count, (uint32_t)sizeof(uint32_t)); }
static void scratch16_array_construct(ScratchArray *array, uint32_t count)       { scratch_sized_construct(array, count, (uint32_t)sizeof(ScratchElement16)); }
static void scratch4_array_destroy(const ScratchArray *array)        { scratch_sized_destroy(array, (uint32_t)sizeof(uint32_t)); }
static void scratch4_second_array_destroy(const ScratchArray *array) { scratch_sized_destroy(array, (uint32_t)sizeof(uint32_t)); }
static void scratch16_array_destroy(const ScratchArray *array)       { scratch_sized_destroy(array, (uint32_t)sizeof(ScratchElement16)); }

/* The three constructors: thiscall, (count); ret 4; eax = the array. The frame is that of the 8-byte
 * pair but for the handler's address. */
void memory_glue_scratch4_array_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, count = guest_arg(0);
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = SCRATCH4_HANDLER_VA;
    scratch4_array_construct(GUEST(ScratchArray, self), count);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

void memory_glue_scratch4_second_array_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, count = guest_arg(0);
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = SCRATCH4_SECOND_HANDLER_VA;
    scratch4_second_array_construct(GUEST(ScratchArray, self), count);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

void memory_glue_scratch16_array_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, count = guest_arg(0);
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = SCRATCH16_HANDLER_VA;
    scratch16_array_construct(GUEST(ScratchArray, self), count);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* The three destructors: thiscall; plain ret; no caller reads a result. */
void memory_glue_scratch4_array_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = SCRATCH4_HANDLER_VA;
    scratch4_array_destroy(GUEST(const ScratchArray, self));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

void memory_glue_scratch4_second_array_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = SCRATCH4_SECOND_HANDLER_VA;
    scratch4_second_array_destroy(GUEST(const ScratchArray, self));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

void memory_glue_scratch16_array_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = SCRATCH16_HANDLER_VA;
    scratch16_array_destroy(GUEST(const ScratchArray, self));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

/* as memory_writes_scratch_array_construct, for `element` bytes each */
static int scratch_sized_construct_ranges(GuestRange *out, int max, uint32_t element)
{
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA), bytes = scratch_sized_bytes(guest_arg(0), element);
    const ScratchManager *manager = GUEST(const ScratchManager, manager_va);
    const ScratchManagerVtable *vtable = GUEST(const ScratchManagerVtable, manager->vtable);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(ScratchArray));
    n = scratch_manager_ranges(out, max, n, manager_va);
    if ((int32_t)bytes <= (int32_t)manager->left)
        return n;
    if (vtable->take_chunk != SCRATCH_TAKE_CHUNK_VA || vtable->allocate != VECTOR_ALLOC_VA)
        return -1;
    const uint32_t chunk = (int32_t)bytes > SCRATCH_CHUNK_LEAST ? bytes : SCRATCH_CHUNK_LEAST;
    return memory_alloc_16_object_writes(out, max, n, chunk + SCRATCH_CHUNK_HEADER + VECTOR_BLOCK_EXTRA);
}

/* as memory_writes_scratch_array_destroy: at most two frees, the chunk and then the block the array
 * moved to */
static int scratch_sized_destroy_ranges(GuestRange *out, int max, uint32_t element)
{
    const ScratchArray *array = GUEST(const ScratchArray, g_ecx);
    const uint32_t manager_va = GUEST_U32(VECTOR_MGR_VA);
    const ScratchManager *manager = GUEST(const ScratchManager, manager_va);
    const ScratchManagerVtable *vtable = GUEST(const ScratchManagerVtable, manager->vtable);
    const int n = scratch_manager_ranges(out, max, 0, manager_va);
    const bool drops = scratch_sized_bytes(array->block_count, element) != 0
                       && (array->block == manager->start || manager->start == 0);
    const uint32_t outgrown = (int32_t)array->capacity >= 0 ? array->data : 0;
    if (!drops && !outgrown)
        return n;
    if (vtable->release != VECTOR_FREE_VA || (drops && vtable->drop_chunk != SCRATCH_DROP_CHUNK_VA)
        || (drops && manager->start == 0))
        return -1;
    const uint32_t chunk = manager->start - SCRATCH_CHUNK_HEADER;
    if (drops && outgrown)
        return memory_free_two_writes(out, max, n, chunk, outgrown);
    return memory_free_writes(out, max, n, drops ? chunk : outgrown);
}

int memory_writes_scratch4_array_construct(GuestRange *out, int max)  { return scratch_sized_construct_ranges(out, max, (uint32_t)sizeof(uint32_t)); }
int memory_writes_scratch16_array_construct(GuestRange *out, int max) { return scratch_sized_construct_ranges(out, max, (uint32_t)sizeof(ScratchElement16)); }
int memory_writes_scratch4_array_destroy(GuestRange *out, int max)    { return scratch_sized_destroy_ranges(out, max, (uint32_t)sizeof(uint32_t)); }
int memory_writes_scratch16_array_destroy(GuestRange *out, int max)   { return scratch_sized_destroy_ranges(out, max, (uint32_t)sizeof(ScratchElement16)); }

/* The memory manager's two slots that everything below asks for memory and gives it back through. */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t allocate;           /* +0x10  (bytes, tag) */
    uint32_t release;            /* +0x14  (block, bytes, tag) */
} ManagerBlockVtable;
_Static_assert(offsetof(ManagerBlockVtable, allocate) == 0x10, "ManagerBlockVtable layout");
_Static_assert(offsetof(ManagerBlockVtable, release) == 0x14, "ManagerBlockVtable layout");

static const ManagerBlockVtable *manager_block_vtable(void)
{
    return GUEST(const ManagerBlockVtable, GUEST_U32(GUEST_U32(VECTOR_MGR_VA)));
}

/* one block of `bytes` from the manager and what is put into it, by the known allocation slot only */
static int manager_block_ranges(GuestRange *out, int max, int n, uint32_t bytes)
{
    if (manager_block_vtable()->allocate != VECTOR_ALLOC_VA)
        return -1;
    return memory_alloc_16_object_writes(out, max, n, bytes + VECTOR_BLOCK_EXTRA);
}

/* one block given back to the manager, by the known release slot only */
static int manager_release_ranges(GuestRange *out, int max, int n, uint32_t block)
{
    if (manager_block_vtable()->release != VECTOR_FREE_VA)
        return -1;
    return memory_free_writes(out, max, n, block);
}

/* 0x000BB260: destroy a word vector: its block goes back, unless the capacity's top bit says that it is
 * not the vector's own. The vector itself is left as it was. */
static void word_vector_destroy(uint32_t vector_va)
{
    const WordVector *v = GUEST(const WordVector, vector_va);
    if ((int32_t)v->capacity < 0)
        return;
    const uint32_t args[3] = { v->block, (v->capacity & VECTOR_CAPACITY_MASK) * (uint32_t)sizeof(uint32_t), VECTOR_TAG };
    guest_call(manager_block_vtable()->release, GUEST_U32(VECTOR_MGR_VA), vector_va, 3, args);
}

/* thiscall; plain ret; one saved register; no caller reads a result */
void memory_glue_word_vector_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    word_vector_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the free; and the vector, which does not change, so that something is declared on every path */
int memory_writes_word_vector_destroy(GuestRange *out, int max)
{
    const WordVector *v = GUEST(const WordVector, g_ecx);
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(WordVector));
    return (int32_t)v->capacity < 0 ? n : manager_release_ranges(out, max, n, v->block);
}

/* 0x000B9950, 0x000B9990: construct and destroy a probe table of 8-byte entries, all of them free to
 * begin with. The mask is the number of places less one. */
#define PROBE_FILL_VA 0x000B9BF0u            /* cdecl (to, byte, bytes) */
enum { PROBE_FIRST_PLACES = 16 };
typedef struct { uint32_t key, value; } ProbeEntry8;
typedef struct {
    uint32_t entries;            /* +0x00  ProbeEntry8[] */
    uint32_t used;               /* +0x04 */
    uint32_t mask;               /* +0x08 */
} ProbeTable8;
_Static_assert(sizeof(ProbeTable8) == 0x0C, "ProbeTable8 layout");

static void probe_table8_construct(ProbeTable8 *table)
{
    const uint32_t bytes = PROBE_FIRST_PLACES * (uint32_t)sizeof(ProbeEntry8);
    const uint32_t request[2] = { bytes, VECTOR_TAG };
    table->entries = guest_thiscall(manager_block_vtable()->allocate, GUEST_U32(VECTOR_MGR_VA), 2, request);
    const uint32_t fill[3] = { table->entries, 0, bytes };
    guest_thiscall(PROBE_FILL_VA, 0, 3, fill);      /* cdecl: ecx is not an input */
    table->used = 0;
    table->mask = PROBE_FIRST_PLACES - 1;
}

static void probe_table8_destroy(const ProbeTable8 *table)
{
    const uint32_t manager = GUEST_U32(VECTOR_MGR_VA), vtable = GUEST_U32(manager);
    const uint32_t args[3] = { table->entries, (table->mask + 1u) * (uint32_t)sizeof(ProbeEntry8), VECTOR_TAG };
    guest_call(GUEST(const ManagerBlockVtable, vtable)->release, manager, vtable, 3, args);
}

/* thiscall; plain ret; one saved register; eax = the table */
void memory_glue_probe_table8_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    probe_table8_construct(GUEST(ProbeTable8, self));
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* thiscall; plain ret; one saved register; no caller reads a result */
void memory_glue_probe_table8_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    probe_table8_destroy(GUEST(const ProbeTable8, g_ecx));
    g_esp = entry;
    guest_return(0);
}

int memory_writes_probe_table8_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(ProbeTable8));
    return manager_block_ranges(out, max, n, PROBE_FIRST_PLACES * (uint32_t)sizeof(ProbeEntry8));
}

/* the free; and the table, which does not change */
int memory_writes_probe_table8_destroy(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(ProbeTable8));
    return manager_release_ranges(out, max, n, GUEST(const ProbeTable8, g_ecx)->entries);
}

/* 0x000B9CD0: a block for a shared string of so many characters, with room for 51 at the least: its header
 * is filled in, its characters are not. Returns the header. A refused allocation is not looked for (kept). */
enum { SHARED_STRING_LEAST = 0x33 };

static int32_t shared_string_room(int32_t length) { return length >= SHARED_STRING_LEAST ? length : SHARED_STRING_LEAST; }
static uint32_t shared_string_bytes(int32_t room) { return (uint32_t)room + (uint32_t)sizeof(SharedStringHeader) + 1u; }

static uint32_t shared_string_new(int32_t length)
{
    const int32_t room = shared_string_room(length);
    const uint32_t request[2] = { shared_string_bytes(room), SHARED_STRING_TAG };
    const uint32_t block = guest_call(manager_block_vtable()->allocate, GUEST_U32(VECTOR_MGR_VA), request[0], 2, request);
    *GUEST(SharedStringHeader, block) = (SharedStringHeader){ .length = length, .capacity = (uint32_t)room, .refs = 0 };
    return block;
}

/* cdecl (length); plain ret; two saved registers; the result is the block */
void memory_glue_shared_string_new(void)
{
    const uint32_t entry = g_esp;
    const int32_t length = (int32_t)guest_arg(0);
    g_esp = entry - 8u;
    g_eax = shared_string_new(length);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_shared_string_new(GuestRange *out, int max)
{
    return manager_block_ranges(out, max, 0, shared_string_bytes(shared_string_room((int32_t)guest_arg(0))));
}

/* 0x000B8D00: put another memory manager in the place of the one in use, which loses the reference that
 * place held and is deleted when it was the last. */
#define MANAGER_DELETE_VA 0x00181580u        /* the only manager's slot +0x20: class_23d78c_delete, above */
typedef struct { uint32_t vtable, refs; } CountedManager;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t delete_self; } CountedManagerVtable;   /* +0x20  (free it: 1) */
_Static_assert(offsetof(CountedManagerVtable, delete_self) == 0x20, "CountedManagerVtable layout");

static void memory_manager_set(uint32_t manager_va)
{
    const uint32_t old_va = GUEST_U32(VECTOR_MGR_VA), free_it = DELETE_FREES_OBJECT;
    CountedManager *old = GUEST(CountedManager, old_va);
    if (old_va && --old->refs == 0)
        guest_call(GUEST(const CountedManagerVtable, old->vtable)->delete_self, old_va, 0, 1, &free_it);
    GUEST_U32(VECTOR_MGR_VA) = manager_va;
}

/* cdecl (manager); plain ret; neither caller reads a result */
void memory_glue_memory_manager_set(void)
{
    memory_manager_set(guest_arg(0));
    guest_return(0);
}

/* the place, the old manager's count and, for its last reference, its vtable word and its free */
int memory_writes_memory_manager_set(GuestRange *out, int max)
{
    const uint32_t old_va = GUEST_U32(VECTOR_MGR_VA);
    const CountedManager *old = GUEST(const CountedManager, old_va);
    int n = add_write_range(out, max, 0, VECTOR_MGR_VA, sizeof(uint32_t));
    if (!old_va)
        return n;
    n = add_write_range(out, max, n, old_va, sizeof(CountedManager));
    if (old->refs != 1u)
        return n;
    if (GUEST(const CountedManagerVtable, old->vtable)->delete_self != MANAGER_DELETE_VA)
        return -1;
    return memory_free_writes(out, max, n, old_va);
}

/* 0x000BB940, 0x000BBA10, 0x000BBCE0: deleting destructors of the physics classes: the class's destructor,
 * then the object goes back to the manager if asked. Two of them know their size from the object (+0x04),
 * the third is one word. */
#define SIZED_OBJECT_TAG 4u
#define PHYSICS_WORD_TAG   0x1Cu
typedef struct { uint32_t vtable; uint16_t bytes; } SizedObject;                     /* +0x04 */
_Static_assert(offsetof(SizedObject, bytes) == 0x04, "SizedObject layout");

static uint32_t sized_object_delete(uint32_t self, uint32_t destructor_va, uint32_t flags)
{
    guest_thiscall(destructor_va, self, 0, NULL);
    if (flags & DELETE_FREES_OBJECT) {
        const uint32_t args[3] = { self, GUEST(const SizedObject, self)->bytes, SIZED_OBJECT_TAG };
        guest_call(manager_block_vtable()->release, GUEST_U32(VECTOR_MGR_VA), args[1], 3, args);
    }
    return self;
}

static uint32_t physics_base_delete(uint32_t self, uint32_t flags)   { return sized_object_delete(self, 0x00181040u, flags); }
static uint32_t two_part_object_delete(uint32_t self, uint32_t flags) { return sized_object_delete(self, 0x000BBD10u, flags); }

static uint32_t one_word_object_delete(uint32_t self, uint32_t flags)
{
    guest_thiscall(0x000BB5E0u, self, 0, NULL);
    if (flags & DELETE_FREES_OBJECT) {
        const uint32_t args[3] = { self, sizeof(uint32_t), PHYSICS_WORD_TAG };
        guest_thiscall(manager_block_vtable()->release, GUEST_U32(VECTOR_MGR_VA), 3, args);
    }
    return self;
}

/* All three: thiscall (flags); ret 4; one saved register; eax = the object. */
void memory_glue_physics_base_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = physics_base_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

void memory_glue_two_part_object_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = two_part_object_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

void memory_glue_one_word_object_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = one_word_object_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* the vtable word (the second class has another at +0x08), then the free */
static int physics_delete_ranges(GuestRange *out, int max, uint32_t words)
{
    const int n = add_write_range(out, max, 0, g_ecx, words * (uint32_t)sizeof(uint32_t));
    return guest_arg(0) & DELETE_FREES_OBJECT ? manager_release_ranges(out, max, n, g_ecx) : n;
}

int memory_writes_physics_one_word_delete(GuestRange *out, int max) { return physics_delete_ranges(out, max, 1); }
int memory_writes_two_part_object_delete(GuestRange *out, int max)  { return physics_delete_ranges(out, max, 3); }

/* 0x000B8420 (in the class table at 0x00230FD0): make an object of the class 0x00230E90, of 32 bytes, from
 * its description. */
#define CLASS_230E90_CONSTRUCT_VA 0x000B73D0u    /* thiscall (description) -> the object */
#define CLASS_230E90_HANDLER_VA   0x001AAF0Bu
enum { CLASS_230E90_BYTES = 0x20, CLASS_230E90_TAG = 0x22 };

static uint32_t class_230e90_new(uint32_t description, uint32_t *made)
{
    const uint32_t request[2] = { CLASS_230E90_BYTES, CLASS_230E90_TAG };
    *made = guest_thiscall(manager_block_vtable()->allocate, GUEST_U32(VECTOR_MGR_VA), 2, request);
    GUEST(SizedObject, *made)->bytes = CLASS_230E90_BYTES;
    return guest_thiscall(CLASS_230E90_CONSTRUCT_VA, *made, 1, &description);
}

/* cdecl (description); plain ret; the result is the object. The exception record is laid out as the scratch
 * arrays', with no register saved below it; its object is the new block. */
void memory_glue_class_230e90_new(void)
{
    const uint32_t entry = g_esp, description = guest_arg(0);
    const uint32_t chain = glue_scratch_frame_enter(entry, g_ecx);
    GUEST_U32(entry - 0x08u) = CLASS_230E90_HANDLER_VA;
    g_esp = entry - 0x10u;
    g_eax = class_230e90_new(description, GUEST(uint32_t, entry - 0x10u));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

int memory_writes_class_230e90_new(GuestRange *out, int max) { return manager_block_ranges(out, max, 0, CLASS_230E90_BYTES); }

/* ------------------------------------------------- the simulated world's groups
 *
 * The world keeps its groups of bodies (contact.c, SleepGroup) in two lists, those awake and those asleep;
 * a group knows its place in the one it is in. A group leaving a list is replaced by the list's last. */
#define GROUP_CONSTRUCT_VA   0x000C4B20u     /* thiscall (world) -> the group */
#define GROUP_ADD_BODY_VA    0x000C4640u     /* thiscall (body) */
#define GROUP_TELL_WOKE_VA   0x000C5D50u     /* cdecl (world, group) */
#define GROUP_TELL_ASLEEP_VA 0x000C5E30u     /* cdecl (world, group) */
#define GROUP_NEW_HANDLER_VA 0x001AB266u
enum { WORLD_GROUP_BYTES = 0xA8, WORLD_GROUP_TAG = 0x2D };

typedef struct {
    uint32_t   unknown_0x00[2];
    WordVector awake;            /* +0x08  WorldGroup *[] */
    WordVector asleep;           /* +0x14  WorldGroup *[] */
    WordVector joins;            /* +0x20  VectorPair[]: groups that two touching bodies make one of */
    uint32_t   fixed_group;      /* +0x2C  WorldGroup *: of the bodies that never move */
    uint8_t    unknown_0x30[0x20C];
    uint8_t    group_per_body;   /* +0x23C */
} GroupedWorld;
_Static_assert(offsetof(GroupedWorld, awake) == 0x08, "GroupedWorld layout");
_Static_assert(offsetof(GroupedWorld, asleep) == 0x14, "GroupedWorld layout");
_Static_assert(offsetof(GroupedWorld, joins) == 0x20, "GroupedWorld layout");
_Static_assert(offsetof(GroupedWorld, fixed_group) == 0x2C, "GroupedWorld layout");
_Static_assert(offsetof(GroupedWorld, group_per_body) == 0x23C, "GroupedWorld layout");

typedef struct {
    uint32_t vtable;
    uint16_t bytes;              /* +0x04 */
    uint8_t  unknown_0x06[0x1E];
    uint32_t place;              /* +0x24  in the world's list */
    uint8_t  unknown_0x28;
    uint8_t  is_awake;           /* +0x29 */
    uint8_t  unknown_0x2A[6];
    uint8_t  unknown_0x30, unknown_0x31[3];      /* +0x30  cleared when it wakes */
    float    fast_clock, slow_clock;             /* +0x34, +0x38  SleepGroup's */
} WorldGroup;
_Static_assert(offsetof(WorldGroup, bytes) == 0x04, "WorldGroup layout");
_Static_assert(offsetof(WorldGroup, place) == 0x24, "WorldGroup layout");
_Static_assert(offsetof(WorldGroup, is_awake) == 0x29, "WorldGroup layout");
_Static_assert(offsetof(WorldGroup, unknown_0x30) == 0x30, "WorldGroup layout");
_Static_assert(offsetof(WorldGroup, fast_clock) == 0x34, "WorldGroup layout");

/* the list's last group takes the place of `group`, and is told so */
static void group_list_leave(WordVector *list, const WorldGroup *group)
{
    const uint32_t *entry = GUEST(const uint32_t, list->block);
    GUEST(uint32_t, list->block)[group->place] = entry[list->count - 1u];
    const uint32_t place = group->place;
    GUEST(WorldGroup, GUEST(const uint32_t, list->block)[place])->place = place;
    list->count--;
}

/* 0x000BC280: a group goes to sleep; the listeners are told. */
static void world_group_sleep(uint32_t world_va, uint32_t group_va)
{
    GroupedWorld *world = GUEST(GroupedWorld, world_va);
    WorldGroup *group = GUEST(WorldGroup, group_va);
    const uint32_t event[2] = { world_va, group_va };
    word_vector_append(world_va + (uint32_t)offsetof(GroupedWorld, asleep), group_va);
    group_list_leave(&world->awake, group);
    group->place = world->asleep.count - 1u;
    group->is_awake = 0;
    guest_thiscall(GROUP_TELL_ASLEEP_VA, 0, 2, event);      /* cdecl: ecx is not an input */
}

/* 0x000BC2F0: a group wakes up, its clocks start again; the listeners are told. */
static void world_group_wake(uint32_t world_va, uint32_t group_va)
{
    GroupedWorld *world = GUEST(GroupedWorld, world_va);
    WorldGroup *group = GUEST(WorldGroup, group_va);
    const uint32_t event[2] = { world_va, group_va };
    word_vector_append(world_va + (uint32_t)offsetof(GroupedWorld, awake), group_va);
    group_list_leave(&world->asleep, group);
    group->place = world->awake.count - 1u;
    group->is_awake = 1;
    group->fast_clock = 0.0f;
    group->slow_clock = 0.0f;
    guest_thiscall(GROUP_TELL_WOKE_VA, 0, 2, event);
    group->unknown_0x30 = 0;
}

/* thiscall (group); ret 4; two saved registers; neither caller reads a result. The listeners write what
 * they write: objects_writes_decline. */
void memory_glue_world_group_sleep(void)
{
    const uint32_t entry = g_esp, group = guest_arg(0);
    g_esp = entry - 8u;
    world_group_sleep(g_ecx, group);
    g_esp = entry;
    guest_return(4);
}

/* the same with three saved registers */
void memory_glue_world_group_wake(void)
{
    const uint32_t entry = g_esp, group = guest_arg(0);
    g_esp = entry - 0x0Cu;
    world_group_wake(g_ecx, group);
    g_esp = entry;
    guest_return(4);
}

/* 0x000BC730: note two groups that are to become one. */
static void world_join_add(uint32_t world_va, uint32_t first, uint32_t second)
{
    WordVector *joins = &GUEST(GroupedWorld, world_va)->joins;
    const uint32_t count = joins->count + 1u, joins_va = world_va + (uint32_t)offsetof(GroupedWorld, joins);
    const int32_t capacity = keyed_pairs_new_capacity(joins, (int32_t)count);
    if (capacity) {
        const uint32_t args[3] = { joins_va, (uint32_t)capacity, sizeof(VectorPair) };
        guest_thiscall(VECTOR_RESERVE_VA, world_va, 3, args);
    }
    joins->count = count;
    GUEST(VectorPair, joins->block)[count - 1u] = (VectorPair){ { first, second } };
}

/* thiscall (group, group); ret 8; three saved registers; no caller reads a result */
void memory_glue_world_join_add(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), second = guest_arg(1);
    g_esp = entry - 0x0Cu;
    world_join_add(g_ecx, first, second);
    g_esp = entry;
    guest_return(8);
}

/* the new pair and the count; to grow, what memory_reserve_writes names, with its limits */
int memory_writes_world_join_add(GuestRange *out, int max)
{
    const uint32_t joins_va = g_ecx + (uint32_t)offsetof(GroupedWorld, joins), pair = (uint32_t)sizeof(VectorPair);
    const WordVector *joins = GUEST(const WordVector, joins_va);
    const int32_t capacity = keyed_pairs_new_capacity(joins, (int32_t)(joins->count + 1u));
    uint32_t block = joins->block;
    int n = 0;
    if (capacity) {
        n = memory_reserve_writes(out, max, joins_va, (uint32_t)capacity, pair);
        block = n < 0 ? 0 : vector_new_block((uint32_t)capacity * pair);
        if (!block)
            return -1;
    }
    return vector_append_place_ranges(out, max, n, joins_va, block, pair);
}

/* A new group of the world, for the place after its last one awake; it is not in the list yet. */
static uint32_t world_group_new(uint32_t world_va, uint32_t *made)
{
    const uint32_t request[2] = { WORLD_GROUP_BYTES, WORLD_GROUP_TAG };
    *made = guest_thiscall(manager_block_vtable()->allocate, GUEST_U32(VECTOR_MGR_VA), 2, request);
    GUEST(WorldGroup, *made)->bytes = WORLD_GROUP_BYTES;
    const uint32_t group = guest_thiscall(GROUP_CONSTRUCT_VA, *made, 1, &world_va);
    GUEST(WorldGroup, group)->place = GUEST(const GroupedWorld, world_va)->awake.count;
    return group;
}

/* word_vector_append for a caller that has nothing to pass on */
static void word_vector_append_plainly(uint32_t vector_va, uint32_t value)
{
    WordVector *v = GUEST(WordVector, vector_va);
    if (word_vector_full(v)) {
        const uint32_t args[2] = { vector_va, sizeof(uint32_t) };
        guest_thiscall(VECTOR_RESERVE_DOUBLE_VA, 0, 2, args);
    }
    GUEST(uint32_t, v->block)[v->count] = value;
    v->count++;
}

/* 0x000BBEF0: find a body that joins the world a group: the fixed bodies' one, or one of its own, or the
 * first awake one, which is made if there is none. `made` gets the address of a block it takes. */
typedef struct { uint8_t unknown_0x00[8]; uint32_t world; } WorldBody;                       /* +0x08 */
_Static_assert(offsetof(WorldBody, world) == 0x08, "WorldBody layout");

static void world_body_find_group(uint32_t world_va, uint32_t body_va, uint32_t *made)
{
    const GroupedWorld *world = GUEST(const GroupedWorld, world_va);
    const uint32_t awake_va = world_va + (uint32_t)offsetof(GroupedWorld, awake);
    const bool is_fixed = (GUEST(const GroupedBody, body_va)->left_out & 0xFFu) != 0;
    GUEST(WorldBody, body_va)->world = world_va;
    if (is_fixed) {
        guest_thiscall(GROUP_ADD_BODY_VA, world->fixed_group, 1, &body_va);
        return;
    }
    if (world->group_per_body) {
        const uint32_t own = world_group_new(world_va, made);
        guest_thiscall(GROUP_ADD_BODY_VA, own, 1, &body_va);
        word_vector_append_plainly(awake_va, own);
        return;
    }
    if (world->awake.count == 0)
        word_vector_append(awake_va, world_group_new(world_va, made));
    guest_thiscall(GROUP_ADD_BODY_VA, *GUEST(const uint32_t, world->awake.block), 1, &body_va);
}

/* thiscall (body); ret 4; an exception record of three words and four saved registers; no caller reads a
 * result. The new block's address is left in the argument's slot. An allocation, the growth of up to two
 * vectors and a free do not add up from the entry state: objects_writes_decline. */
void memory_glue_world_body_find_group(void)
{
    const uint32_t entry = g_esp, body = guest_arg(0), chain = GUEST_U32(g_fs_base);
    GUEST_U32(entry - 0x04u) = 0xFFFFFFFFu;
    GUEST_U32(entry - 0x08u) = GROUP_NEW_HANDLER_VA;
    GUEST_U32(entry - 0x0Cu) = chain;
    GUEST_U32(g_fs_base) = entry - 0x0Cu;
    g_esp = entry - 0x1Cu;
    world_body_find_group(g_ecx, body, GUEST(uint32_t, entry + 4u));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(4);
}

/* 0x000B93D0, 0x000B9460: list which members of a class (small.c, ClassDescription) are of some type, by
 * their places: the first lists type 0x12, and type 0x13 (an array, it seems) of 0x12; the second type 0x13.
 * *any: whether there is one. */
#define MEMBER_ARRAY_TYPE_VA 0x000BA010u     /* thiscall () -> the type of an array's elements */
enum { MEMBER_TYPE_12 = 0x12, MEMBER_TYPE_13 = 0x13 };
typedef struct { uint32_t unknown_0x00[2]; uint16_t type, element_type; } TypedMember;       /* +0x08, +0x0A */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t member_at, count_members; } MemberListVtable;   /* (i); () */
_Static_assert(offsetof(TypedMember, type) == 0x08, "TypedMember layout");
_Static_assert(offsetof(MemberListVtable, member_at) == 0x20, "MemberListVtable layout");

static bool member_is_type_12(uint32_t member_va)
{
    const uint16_t type = GUEST(const TypedMember, member_va)->type;
    if (type == MEMBER_TYPE_12)
        return true;
    return type == MEMBER_TYPE_13 && guest_thiscall(MEMBER_ARRAY_TYPE_VA, member_va, 0, NULL) == MEMBER_TYPE_12;
}

static bool member_is_type_13(uint32_t member_va) { return GUEST(const TypedMember, member_va)->type == MEMBER_TYPE_13; }

static void class_members_list(uint32_t class_va, uint32_t any_va, uint32_t list_va, bool (*wanted)(uint32_t))
{
    WordVector *list = GUEST(WordVector, list_va);
    list->count = 0;
    const int32_t count = (int32_t)guest_thiscall(GUEST(const MemberListVtable, GUEST_U32(class_va))->count_members, class_va, 0, NULL);
    for (int32_t i = 0; i < count; i++) {
        const uint32_t place = (uint32_t)i;
        if (wanted(guest_thiscall(GUEST(const MemberListVtable, GUEST_U32(class_va))->member_at, class_va, 1, &place)))
            word_vector_append(list_va, place);
    }
    *GUEST(uint8_t, any_va) = (int32_t)list->count > 0;
}

static void class_members_of_type_12(uint32_t class_va, uint32_t any, uint32_t list) { class_members_list(class_va, any, list, member_is_type_12); }
static void class_members_of_type_13(uint32_t class_va, uint32_t any, uint32_t list) { class_members_list(class_va, any, list, member_is_type_13); }

/* Both: thiscall (any, list); ret 8; four saved registers; eax = `any`. The callers' lists start with no
 * room and grow as often as it takes: objects_writes_decline. */
void memory_glue_class_members_of_type_12(void)
{
    const uint32_t entry = g_esp, any = guest_arg(0), list = guest_arg(1);
    g_esp = entry - 0x10u;
    class_members_of_type_12(g_ecx, any, list);
    g_esp = entry;
    g_eax = any;
    guest_return(8);
}

void memory_glue_class_members_of_type_13(void)
{
    const uint32_t entry = g_esp, any = guest_arg(0), list = guest_arg(1);
    g_esp = entry - 0x10u;
    class_members_of_type_13(g_ecx, any, list);
    g_esp = entry;
    g_eax = any;
    guest_return(8);
}

/* 0x00090A30, 0x000954F0: construct an open-addressing table (hashtable.c, HashTable) for `count` keys:
 * places for the next power of two, entries of 16 or of 8 bytes, and every place never used. The power of
 * two is read out of the count's float exponent; a count of 0 gives two places that way (kept). */
#define FREE_PLACE_NEVER_USED 2u
#define FLOAT_EXPONENT_BIAS   127u
typedef struct { int32_t mask; uint32_t entries, states, used; } NewKeyTable;        /* +0x04, +0x08 uint32_t[], +0x0C */
_Static_assert(sizeof(NewKeyTable) == 0x10 && offsetof(NewKeyTable, used) == 0x0C, "NewKeyTable layout");

static uint32_t key_table_places(int32_t count)
{
    const float value = (float)count;
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    const uint32_t power = ((bits >> 23) & 0xFFu) - FLOAT_EXPONENT_BIAS;
    return 1u << ((power + ((count & (count - 1)) ? 1u : 0u)) & 31u);
}

static void key_table_construct(NewKeyTable *t, int32_t count, uint32_t entry_bytes)
{
    const uint32_t places = key_table_places(count);
    t->mask = (int32_t)(places - 1u);
    const uint32_t entries = places * entry_bytes;
    t->entries = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1, &entries);
    const uint32_t states[2] = { ((uint32_t)t->mask + 1u) * (uint32_t)sizeof(uint32_t), entries };   /* the first size is still there */
    t->states = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 2, states);
    t->used = 0;
    for (int32_t i = 0; i <= t->mask; i++)
        GUEST(uint32_t, t->states)[i] = FREE_PLACE_NEVER_USED;
}

static int key_table_construct_ranges(GuestRange *out, int max, uint32_t entry_bytes)
{
    const uint32_t places = key_table_places((int32_t)guest_arg(0));
    const uint32_t bytes[2] = { places * entry_bytes, places * (uint32_t)sizeof(uint32_t) };
    uint32_t made[2];
    int n = add_write_range(out, max, 0, g_ecx, sizeof(NewKeyTable));
    n = memory_alloc_run_writes(out, max, n, bytes, 2, made);
    return made[0] && made[1] ? n : -1;  /* refused: the original writes the states at address 0 */
}

static void key_table16_construct(NewKeyTable *t, int32_t count) { key_table_construct(t, count, 16u); }
static void key_table8_construct(NewKeyTable *t, int32_t count) { key_table_construct(t, count, 8u); }

/* Both: thiscall (count); ret 4; a local and a saved register; eax = this. */
void memory_glue_key_table16_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 8u;
    key_table16_construct(GUEST(NewKeyTable, self), (int32_t)GUEST_U32(entry + 4u));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

void memory_glue_key_table8_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 8u;
    key_table8_construct(GUEST(NewKeyTable, self), (int32_t)GUEST_U32(entry + 4u));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

int memory_writes_key_table16_construct(GuestRange *out, int max) { return key_table_construct_ranges(out, max, 16u); }
int memory_writes_key_table8_construct(GuestRange *out, int max) { return key_table_construct_ranges(out, max, 8u); }

/* 0x000924D0: open a gap as quad_vector_open_gap (0x000D8970) does, in a vector of 12-byte elements that is
 * laid out the same way. */
static VectorGap sized_triples_gap(const QuadVector *v, uint32_t to, uint32_t from)
{
    return vector_gap_sizes(v->block + (uint32_t)v->count * (uint32_t)sizeof(VectorTriple), to, from, (int32_t)sizeof(VectorTriple));
}

static void sized_triples_open_gap(QuadVector *v, VectorGap gap)
{
    const int32_t last = v->count - 1;
    VectorTriple *element = GUEST(VectorTriple, v->block);
    for (int32_t i = 0; i < vector_gap_moved(gap); i++)
        memmove(&element[last - i + gap.gap], &element[last - i], sizeof *element);
    v->count += gap.gap;
}

/* What the original leaves in the second argument's slot. Both its loops work in fours: the second leaves
 * the number it moved that way; without that, the first leaves its number, counted down to 0 when some were
 * left over from the fours. */
static uint32_t gap_loop_leftover(VectorGap gap)
{
    if (gap.assigned >= 4)
        return (uint32_t)gap.assigned & ~3u;
    return gap.constructed > 0 && (gap.constructed & 3) ? 0u : (uint32_t)gap.constructed;
}

/* thiscall (to, from); ret 8; the caller reads no result. The first argument's slot is left with the number
 * of elements moved over old ones. The test of each new place for address 0 is left out, as above. */
void memory_glue_sized_triples_open_gap(void)
{
    QuadVector *v = GUEST(QuadVector, g_ecx);
    const VectorGap gap = sized_triples_gap(v, guest_arg(0), guest_arg(1));
    sized_triples_open_gap(v, gap);
    GUEST_U32(g_esp + 4u) = (uint32_t)gap.assigned;
    GUEST_U32(g_esp + 8u) = gap_loop_leftover(gap);
    guest_return(8);
}

int memory_writes_sized_triples_open_gap(GuestRange *out, int max)
{
    const QuadVector *v = GUEST(const QuadVector, g_ecx);
    const VectorGap gap = sized_triples_gap(v, guest_arg(0), guest_arg(1));
    const int32_t moved = vector_gap_moved(gap);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(QuadVector, count), sizeof(int32_t));
    n = add_write_range(out, max, n, g_esp + 4u, 2 * sizeof(uint32_t));
    return moved > 0 ? add_write_range(out, max, n, v->block + (uint32_t)(v->count - moved + gap.gap) * (uint32_t)sizeof(VectorTriple),
                                       (uint32_t)moved * (uint32_t)sizeof(VectorTriple)) : n;
}

/* 0x00095F50: construct a word vector as a copy of another: room for seven words, then all of them put in at
 * the start, which makes more room as it goes when there are more than seven. */
#define WORDS_INSERT_RUN_VA 0x0006EA40u      /* thiscall (place out, position, first, last): vector_insert_range */

static void word_vector_construct_copy(StoredVector *v, uint32_t vector_va, uint32_t source_va, uint32_t place_out)
{
    stored_vector_init(v, vector_va, VECTOR_FIRST_CAPACITY, (uint32_t)sizeof(uint32_t));
    const StoredVector *source = GUEST(const StoredVector, source_va);
    const uint32_t first = source->block;
    const uint32_t args[4] = { place_out, v->block, first, first + source->count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(WORDS_INSERT_RUN_VA, vector_va, 4, args);
}

/* thiscall (source), ret 4; two saved registers; the insertion puts the place after the last word in the
 * argument's slot; eax = this */
void memory_glue_word_vector_construct_copy(void)
{
    const uint32_t entry = g_esp, self = g_ecx, source = guest_arg(0);
    g_esp = entry - 8u;
    word_vector_construct_copy(GUEST(StoredVector, self), self, source, entry + 4u);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* The vector, the argument's slot and the new block; -1 for more than seven words (the block moves). */
int memory_writes_word_vector_construct_copy(GuestRange *out, int max)
{
    const uint32_t bytes = VECTOR_FIRST_CAPACITY * (uint32_t)sizeof(uint32_t);
    uint32_t made;
    if (GUEST(const StoredVector, guest_arg(0))->count > VECTOR_FIRST_CAPACITY)
        return -1;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(StoredVector));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    n = memory_alloc_run_writes(out, max, n, &bytes, 1, &made);
    return made ? n : -1;
}

/* 0x00093190: construct the state of an animated object: three empty lists that ask the heap for 0 bytes, two
 * points at the origin, a rotation that turns nothing, and zeros. What it leaves untouched is unknown. */
#define ORIGIN_POINT_VA      0x00278BECu
#define IDENTITY_ROTATION_VA 0x002509CCu     /* 0, 0, 0, 1 */
typedef struct { uint32_t word[3]; } StatePoint;
typedef struct { uint8_t flag, unknown_0x01[3]; uint32_t count, capacity, block; } FlaggedList;
typedef struct {
    FlaggedList first;           /* +0x00 */
    uint32_t    zero_0x10[3];
    FlaggedList second;          /* +0x1C */
    FlaggedList third;           /* +0x2C */
    uint8_t     unknown_0x3C[0x38];
    StatePoint  points[2];       /* +0x74 */
    VectorQuad  rotation;        /* +0x8C */
    uint32_t    zero_0x9C[3];
} AnimatedState;
_Static_assert(offsetof(AnimatedState, second) == 0x1C && offsetof(AnimatedState, third) == 0x2C, "AnimatedState layout");
_Static_assert(offsetof(AnimatedState, points) == 0x74 && offsetof(AnimatedState, rotation) == 0x8C, "AnimatedState layout");
_Static_assert(sizeof(AnimatedState) == 0xA8, "AnimatedState size");

static void flagged_list_construct(FlaggedList *l, unsigned pending)
{
    const uint32_t no_bytes[3] = { 0, 0, 0 };
    l->flag = 0;
    l->count = l->capacity = 0;
    l->block = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1 + pending, no_bytes);
}

static void animated_state_construct(AnimatedState *s)
{
    flagged_list_construct(&s->first, 0);
    memset(s->zero_0x10, 0, sizeof s->zero_0x10);
    flagged_list_construct(&s->second, 1);
    flagged_list_construct(&s->third, 2);
    s->points[0] = s->points[1] = *GUEST(const StatePoint, ORIGIN_POINT_VA);
    s->rotation = *GUEST(const VectorQuad, IDENTITY_ROTATION_VA);
    memset(s->zero_0x9C, 0, sizeof s->zero_0x9C);
}

/* thiscall, no arguments; two saved registers; eax = this */
void memory_glue_animated_state_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 8u;
    animated_state_construct(GUEST(AnimatedState, self));
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_animated_state_construct(GuestRange *out, int max)
{
    const uint32_t no_bytes[3] = { 0, 0, 0 };
    uint32_t made[3];
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(AnimatedState));
    return memory_alloc_run_writes(out, max, n, no_bytes, 3, made);
}

/* 0x000971A0: destroy the two lists of the object triple_vector_pair_create (0x00097140) makes, the second first. */
static void triple_vector_pair_destroy(uint32_t pair_va)
{
    const uint32_t lists = pair_va + (uint32_t)offsetof(TripleVectorPair, vectors);
    dword3_array_destroy(lists + (uint32_t)sizeof(StoredVector));
    dword3_array_destroy(lists);
}

/* thiscall, no arguments; two saved registers; the caller frees the object next and reads no result */
void memory_glue_triple_vector_pair_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    triple_vector_pair_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_triple_vector_pair_destroy(GuestRange *out, int max)
{
    const TripleVectorPair *pair = GUEST(const TripleVectorPair, g_ecx);
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(TripleVectorPair));
    return n < 0 ? -1 : memory_free_two_writes(out, max, n, pair->vectors[1].block, pair->vectors[0].block);
}

/* 0x00097800: destroy an array of owned blocks: free them from the last to the first, each taken off the array
 * after it is freed, then the array's own block. */
static void owned_blocks_destroy(uint32_t array_va)
{
    OwnedBlockArray *array = GUEST(OwnedBlockArray, array_va);
    while (array->count) {
        game_free(GUEST(const uint32_t, array->data)[array->count - 1u]);
        array->count--;
    }
    array_destroy(array_va, (uint32_t)sizeof(uint32_t), DWORD_ARRAY_ERASE_VA);
}

/* thiscall, no arguments; four saved registers; the caller frees the object next and reads no result */
void memory_glue_owned_blocks_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    owned_blocks_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the count and the frees; -1 when they store more words than a sketch holds */
int memory_writes_owned_blocks_destroy(GuestRange *out, int max)
{
    const OwnedBlockArray *array = GUEST(const OwnedBlockArray, g_ecx);
    HeapSketch s = { .count = 0 };
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    for (uint32_t i = array->count; i > 0; i--)
        if (!sketch_free_next(&s, GUEST(const uint32_t, array->data)[i - 1u]))
            return -1;
    return sketch_free_next(&s, array->data) ? sketch_ranges(out, max, n, &s) : -1;
}

/* 0x000A71F0: construct what holds an object's aims: whose they are, a point at the origin, three directions along z, and
 * a list with room for sixteen entries of which the first, all zeros, is there from the start and is the current one. */
#define AIM_LIST_MAKE_ROOM_VA 0x000A7130u    /* thiscall (to, from) */
enum { AIM_LIST_CAPACITY = 16 };
typedef struct { uint32_t word[2]; } AimEntry;
typedef struct { float x, y, z; } AimDirection;
typedef struct {
    uint32_t     owner;          /* +0x00 */
    StatePoint   point;          /* +0x04 */
    AimDirection directions[3];  /* +0x10 */
    uint32_t     current;        /* +0x34  AimEntry * */
    FlaggedList  entries;        /* +0x38  AimEntry[] */
} AimHolder;
_Static_assert(offsetof(AimHolder, directions) == 0x10 && offsetof(AimHolder, current) == 0x34, "AimHolder layout");
_Static_assert(offsetof(AimHolder, entries) == 0x38 && sizeof(AimHolder) == 0x48, "AimHolder layout");

static void aim_list_append_zero(FlaggedList *list, uint32_t list_va)
{
    const uint32_t index = list->count, end = list->block + index * (uint32_t)sizeof(AimEntry);
    const uint32_t room[2] = { end + (uint32_t)sizeof(AimEntry), end };
    guest_thiscall(AIM_LIST_MAKE_ROOM_VA, list_va, 2, room);
    const uint32_t entry = list->block + index * (uint32_t)sizeof(AimEntry);
    if (entry)
        *GUEST(AimEntry, entry) = (AimEntry){ { 0, 0 } };
}

static void aim_holder_construct(AimHolder *h, uint32_t self, uint32_t owner)
{
    const uint32_t bytes = AIM_LIST_CAPACITY * (uint32_t)sizeof(AimEntry);
    h->owner = owner;
    h->point = *GUEST(const StatePoint, ORIGIN_POINT_VA);
    for (int i = 0; i < 3; i++)
        h->directions[i] = (AimDirection){ 0.0f, 0.0f, 1.0f };
    h->current = 0;
    h->entries.flag = 0;
    h->entries.count = 0;
    h->entries.capacity = AIM_LIST_CAPACITY;
    h->entries.block = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1, &bytes);
    aim_list_append_zero(&h->entries, self + (uint32_t)offsetof(AimHolder, entries));
    h->current = h->entries.block;
}

/* thiscall (owner), ret 4; four saved registers; eax = this */
void memory_glue_aim_holder_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, owner = guest_arg(0);
    g_esp = entry - 0x10u;
    aim_holder_construct(GUEST(AimHolder, self), self, owner);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

int memory_writes_aim_holder_construct(GuestRange *out, int max)
{
    const uint32_t bytes = AIM_LIST_CAPACITY * (uint32_t)sizeof(AimEntry);
    uint32_t made;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(AimHolder));
    n = memory_alloc_run_writes(out, max, n, &bytes, 1, &made);
    return made ? n : -1;
}

/* 0x000AB340: the deleting destructor of the class 0x000AB2E0 constructs (slot 0 of the vtable 0x00230340): the same
 * steps as 0x000666E0's. One saved register; memory_writes_vertex_object_delete. */
void memory_glue_vertex_object_second_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = vertex_object_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E6E10 (slot +0x04 of the vtable 0x0023484C, the one of the second base such a resource has at +0x1C):
 * resource_parts_unload, called through that base. */
#define RESOURCE_PARTS_UNLOAD_VA 0x000E6B90u /* thiscall () */
typedef struct { uint8_t before[0x1C]; uint32_t second_base; } ResourceSecondBase;       /* +0x1C */

static uint32_t resource_from_second_base(uint32_t base_va)
{
    return base_va - (uint32_t)offsetof(ResourceSecondBase, second_base);
}

/* thiscall; plain ret (a tail jump); no result */
void memory_glue_resource_parts_unload_base(void)
{
    guest_thiscall(RESOURCE_PARTS_UNLOAD_VA, resource_from_second_base(g_ecx), 0, NULL);
    guest_return(0);
}

/* as memory_writes_resource_parts_unload, for that resource */
int memory_writes_resource_parts_unload_base(GuestRange *out, int max)
{
    const uint32_t resource_va = resource_from_second_base(g_ecx);
    const PartedResource *resource = GUEST(const PartedResource, resource_va);
    const ResourcePart *parts = GUEST(const ResourcePart, resource->parts);
    int n = add_write_range(out, max, 0, resource_va + (uint32_t)offsetof(PartedResource, parts), sizeof(uint32_t));
    HeapSketch s = { .count = 0 };

    if (resource->part_count <= 0)
        return n;
    if (heap_dealloc_target() != HEAP_FREE_VA)
        return -1;
    for (int32_t i = 0; i < resource->part_count; i++)
        if (!sketch_free_next(&s, parts[i].first) || !sketch_free_next(&s, parts[i].third)
            || !sketch_free_next(&s, parts[i].optional))
            return -1;
    n = add_write_range(out, max, n, resource->parts, (uint32_t)resource->part_count * (uint32_t)sizeof(ResourcePart));
    return sketch_ranges(out, max, n, &s);
}

/* 0x000E48B0: have an object destroyed two pictures from now: put it at the end of the one of the three
 * vectors that is being filled (arrays.c, doomed_destroy, empties them in turn). */
#define OWNED_VECTOR_OPEN_GAP_VA 0x00129840u /* thiscall (to, from) */

static uint32_t doomed_filling_va(void)
{
    const VectorTable27DEE0 *table = GUEST(const VectorTable27DEE0, VECTOR_TABLE_27DEE0_VA);
    return GUEST(const uint32_t, VECTOR_TABLE_27DEE0_VA + (uint32_t)offsetof(VectorTable27DEE0, vectors))[(int32_t)table->field_0x04];
}

static void object_doom(uint32_t object_va)
{
    const uint32_t vector = doomed_filling_va();
    const int32_t index = (int32_t)GUEST(const StoredVector, vector)->count;
    const uint32_t end = vector_element(vector, index), gap[2] = { end + VECTOR_DWORD_BYTES, end };
    guest_thiscall(OWNED_VECTOR_OPEN_GAP_VA, vector, 2, gap);
    vector_place_value(vector_element(vector, index), object_va);
}

/* the object in ecx; plain ret; three saved registers; its callers (both in 0x00108F70) use no result */
void memory_glue_object_doom(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    object_doom(g_ecx);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_object_doom(GuestRange *out, int max)
{
    const uint32_t vector = doomed_filling_va();
    return vector_place_writes(out, max, vector, vector_element(vector, (int32_t)GUEST(const StoredVector, vector)->count));
}

/* 0x000D9060: make a curve's table ready for n points: a new block for three quads to a point, each the
 * zero vector, and the step from one point to the next, 1 / n. */
#define QUAD_VECTOR_OPEN_GAP_VA 0x000D8970u  /* thiscall (to, from) */
#define ZERO_QUAD_VA            0x00278BF8u  /* four floats, set at run time */
enum { QUADS_PER_POINT = 3 };
typedef struct {
    QuadVector quads;            /* +0x00 */
    int32_t    points;           /* +0x10 */
    float      step;             /* +0x14 */
} CurveTable;
typedef struct { uint32_t unknown_0x00; int32_t count, capacity; uint32_t block; } QuadVectorRoom;       /* +0x08 */
_Static_assert(sizeof(QuadVectorRoom) == sizeof(QuadVector), "QuadVectorRoom is QuadVector");
_Static_assert(offsetof(CurveTable, points) == 0x10, "CurveTable layout");

static uint32_t quad_at(const QuadVector *v, int32_t index) { return v->block + (uint32_t)index * (uint32_t)sizeof(VectorQuad); }

static void quad_vector_append_zero(QuadVector *v, uint32_t vector_va)
{
    const int32_t index = v->count;
    const uint32_t gap[2] = { quad_at(v, index + 1), quad_at(v, index) };
    guest_thiscall(QUAD_VECTOR_OPEN_GAP_VA, vector_va, 2, gap);
    const uint32_t place = quad_at(v, index);
    if (place)
        *GUEST(VectorQuad, place) = *GUEST(const VectorQuad, ZERO_QUAD_VA);
}

static void curve_table_prepare(uint32_t table_va, int32_t points)
{
    CurveTable *table = GUEST(CurveTable, table_va);
    const int32_t quads = points * QUADS_PER_POINT;
    const uint32_t bytes = (uint32_t)quads * (uint32_t)sizeof(VectorQuad);

    table->points = points;
    game_free(table->quads.block);
    GUEST(QuadVectorRoom, table_va)->capacity = quads;
    table->quads.block = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
    for (int32_t i = 0; i < quads; i++)
        quad_vector_append_zero(&table->quads, table_va);
    table->step = *GUEST(const float, GAME_FLOAT_1_VA) / (float)table->points;
}

/* thiscall (points); ret 4; three saved registers; its callers (0x00092EF0, 0x0011A870) use no result.
 * The table comes with a block already (of no bytes, from its constructor), and where the new one goes
 * depends on what freeing that joins together: lod_writes_decline. */
void memory_glue_curve_table_prepare(void)
{
    const uint32_t entry = g_esp;
    const int32_t points = (int32_t)guest_arg(0);
    g_esp = entry - 12u;
    curve_table_prepare(g_ecx, points);
    g_esp = entry;
    guest_return(4);
}

/* 0x0010F5A0: the same as 0x000CB8E0 for 48-byte elements. The original keeps the new block in the
 * argument's slot meanwhile. */
/* thiscall (add); ret 4; its caller reads no result */
void memory_glue_vector48_ensure_capacity(void)
{
    const uint32_t entry = g_esp, add = guest_arg(0);
    const CountedVector *v = GUEST(const CountedVector, g_ecx);
    g_esp = entry - 0x0Cu;
    const bool grew = counted_vector_grow(GUEST(CountedVector, g_ecx), add, (uint32_t)sizeof(VectorElement48));
    g_esp = entry;
    if (grew)
        GUEST_U32(entry + 4u) = v->block;
    guest_return(4);
}

int memory_writes_vector48_ensure_capacity(GuestRange *out, int max)
{
    const int n = counted_vector_grow_ranges(out, max, g_ecx, guest_arg(0), (uint32_t)sizeof(VectorElement48));
    return n < 0 ? -1 : add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* 0x000F0AA0: go one picture back in an array of records whose places each hold a chain of blocks, newest
 * first: the newest block of every chain is freed and the one after it takes its place. The first two
 * chains of a record are never empty (not tested: kept). The array itself is then forgotten, not freed. */
typedef struct { uint32_t unknown_0x00, next; } ChainedBlock;                             /* +0x04 */
typedef struct {
    uint32_t chain[2];           /* +0x00 */
    uint32_t more;               /* +0x08  uint32_t[more_count], places that may be empty */
    int32_t  more_count;         /* +0x0C */
    uint32_t unknown_0x10[4];
} ChainRecord;
_Static_assert(sizeof(ChainRecord) == 0x20, "ChainRecord size");
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t records; int32_t count; } ChainRecordArray;   /* +0x24 */
_Static_assert(offsetof(ChainRecordArray, count) == 0x28, "ChainRecordArray layout");

static void chain_drop_first(uint32_t place_va)
{
    const uint32_t block = GUEST_U32(place_va), next = GUEST(const ChainedBlock, block)->next;
    game_free(block);
    GUEST_U32(place_va) = next;
}

static void chain_records_drop(ChainRecordArray *array)
{
    for (int32_t i = 0; i < array->count; i++) {
        const uint32_t record_va = array->records + (uint32_t)i * (uint32_t)sizeof(ChainRecord);
        const ChainRecord *record = GUEST(const ChainRecord, record_va);
        chain_drop_first(record_va);
        chain_drop_first(record_va + (uint32_t)sizeof(uint32_t));
        for (int32_t j = 0; j < record->more_count; j++) {
            const uint32_t place_va = record->more + (uint32_t)j * (uint32_t)sizeof(uint32_t);
            if (GUEST_U32(place_va))
                chain_drop_first(place_va);
        }
    }
    array->records = 0;
}

/* thiscall, no arguments; plain ret; no caller reads a result */
void memory_glue_chain_records_drop(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 24u;
    chain_records_drop(GUEST(ChainRecordArray, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* The array's address, the two places of every record, the arrays of more places, and all the frees in
 * their order. -1 past 512 of them. */
#define CHAIN_BLOCKS_MAX 512
int memory_writes_chain_records_drop(GuestRange *out, int max)
{
    const ChainRecordArray *array = GUEST(const ChainRecordArray, g_ecx);
    uint32_t blocks[CHAIN_BLOCKS_MAX];
    int count = 0;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ChainRecordArray, records), sizeof(uint32_t));
    for (int32_t i = 0; i < array->count && n >= 0; i++) {
        const uint32_t record_va = array->records + (uint32_t)i * (uint32_t)sizeof(ChainRecord);
        const ChainRecord *record = GUEST(const ChainRecord, record_va);
        if (count + 2 + record->more_count > CHAIN_BLOCKS_MAX)
            return -1;
        n = add_write_range(out, max, n, record_va, (uint32_t)sizeof record->chain);
        blocks[count++] = record->chain[0];
        blocks[count++] = record->chain[1];
        if (record->more_count > 0)
            n = add_write_range(out, max, n, record->more, (uint32_t)record->more_count * (uint32_t)sizeof(uint32_t));
        for (int32_t j = 0; j < record->more_count; j++) {
            const uint32_t block = GUEST(const uint32_t, record->more)[j];
            if (block)
                blocks[count++] = block;
        }
    }
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}


/* 0x00066290: construct the table of pairs of objects that 0x000662B0 takes down: room for 32 to start with. */
#define VTABLE_PAIR_TABLE        0x0022AE64u
#define PAIR_TABLE_OBJECT_INIT_VA 0x00066060u  /* thiscall on the hash table: (capacity) */
enum { PAIR_TABLE_CAPACITY = 32, PAIR_TABLE_RECORD_BYTES = 12 };
typedef struct { uint32_t vtable; HashTable table; } PairTableObject;

static void pair_table_object_init(uint32_t self)
{
    const uint32_t capacity = PAIR_TABLE_CAPACITY;
    GUEST(PairTableObject, self)->vtable = VTABLE_PAIR_TABLE;
    guest_thiscall(PAIR_TABLE_OBJECT_INIT_VA, self + (uint32_t)offsetof(PairTableObject, table), 1, &capacity);
}

/* thiscall, plain ret, one saved register; the object */
void memory_glue_pair_table_object_init(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    pair_table_object_init(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_pair_table_object_init(GuestRange *out, int max)
{
    HeapPreview p = heap_preview_begin(out, max, add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(PairTableObject)));
    heap_preview_alloc(&p, PAIR_TABLE_CAPACITY * PAIR_TABLE_RECORD_BYTES);
    heap_preview_alloc_object(&p, PAIR_TABLE_CAPACITY * (uint32_t)sizeof(uint32_t));
    return p.n;
}

/* 0x0006A090: construct the script functions that 0x0006A0D0 takes down: three references that name no
 * function and three tables with room for 32. */
#define NO_FUNCTION_REFERENCE    0xFFFFFFFEu
#define FUNCTION_TABLE_INIT_VA   0x000954F0u  /* thiscall on the hash table: (capacity); records of two words */
enum { FUNCTION_HOLDERS = 3, FUNCTION_TABLE_CAPACITY = 32, FUNCTION_RECORD_BYTES = 8 };
typedef struct {
    uint32_t  single[FUNCTION_HOLDERS];
    HashTable table[FUNCTION_HOLDERS];       /* +0x0C */
} ScriptFunctionHolders;
_Static_assert(offsetof(ScriptFunctionHolders, table) == 0x0C, "ScriptFunctionHolders layout");

static void script_functions_init(uint32_t self)
{
    const uint32_t capacity = FUNCTION_TABLE_CAPACITY;
    const uint32_t tables = self + (uint32_t)offsetof(ScriptFunctionHolders, table);
    for (int i = 0; i < FUNCTION_HOLDERS; i++)
        GUEST(ScriptFunctionHolders, self)->single[i] = NO_FUNCTION_REFERENCE;
    for (uint32_t i = 0; i < FUNCTION_HOLDERS; i++)
        guest_thiscall(FUNCTION_TABLE_INIT_VA, tables + i * (uint32_t)sizeof(HashTable), 1, &capacity);
}

/* thiscall, plain ret, three saved registers; the object */
void memory_glue_script_functions_init(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 12u;
    script_functions_init(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_script_functions_init(GuestRange *out, int max)
{
    HeapPreview p = heap_preview_begin(out, max, add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(ScriptFunctionHolders)));
    for (int i = 0; i < FUNCTION_HOLDERS; i++) {
        heap_preview_alloc(&p, FUNCTION_TABLE_CAPACITY * FUNCTION_RECORD_BYTES);
        heap_preview_alloc_object(&p, FUNCTION_TABLE_CAPACITY * (uint32_t)sizeof(uint32_t));
    }
    return p.n;
}

/* 0x00066C50: construct the object with two lists of 100-byte nodes that 0x00066AA0 and 0x00066B50 step
 * (vtable 0x0022AF4C), and put it in one of the world's lists. */
#define VTABLE_22AF4C            0x0022AF4Cu
#define NODES100_LIST_INIT_VA    0x00066780u  /* thiscall on the list: (capacity) */
enum { LASTING_NODES = 5, TIMED_NODES = 10, TIMED_NODE_BYTES = 100 };
typedef struct {
    uint32_t       vtable, field_0x04;
    VertexNodeList lasting;      /* +0x08  each is there until it says it is done */
    VertexNodeList timed;        /* +0x2C  each has a time to go */
    uint32_t       place[3];     /* +0x50 */
    uint32_t       other[3];     /* +0x5C */
} TimedNodeLists;
_Static_assert(offsetof(TimedNodeLists, timed) == 0x2C, "TimedNodeLists layout");
_Static_assert(offsetof(TimedNodeLists, place) == 0x50, "TimedNodeLists layout");
_Static_assert(offsetof(TimedNodeLists, other) == 0x5C, "TimedNodeLists layout");

static void timed_node_lists_init(uint32_t self)
{
    static const uint32_t lasting = LASTING_NODES, timed = TIMED_NODES;
    TimedNodeLists *o = GUEST(TimedNodeLists, self);
    o->vtable = VTABLE_22AF4C;
    o->field_0x04 = 0;
    guest_thiscall(NODES100_LIST_INIT_VA, self + (uint32_t)offsetof(TimedNodeLists, lasting), 1, &lasting);
    guest_thiscall(NODES100_LIST_INIT_VA, self + (uint32_t)offsetof(TimedNodeLists, timed), 1, &timed);
    world_list_join(WORLD_LIST_30D8, self);
}

/* thiscall, plain ret, one saved register; the object */
void memory_glue_timed_node_lists_init(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    timed_node_lists_init(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_timed_node_lists_init(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)offsetof(TimedNodeLists, place));
    n = world_list_join_writes(out, max, n, WORLD_LIST_30D8);
    HeapPreview p = heap_preview_begin(out, max, n);
    heap_preview_alloc_object(&p, LASTING_NODES * TIMED_NODE_BYTES);
    heap_preview_alloc_object(&p, TIMED_NODES * TIMED_NODE_BYTES);
    return p.n;
}

/* 0x00066AA0, 0x00066B50: step the two lists of that object. In the first, each node's thing is told the
 * step and asked whether it goes on; in the second, each node's time goes down by the step and its object
 * is told what is left. One that is done is given up to the world and its node goes back to the pool.
 * After that the walk goes on one node too far: the next node is passed over this time, and when the last
 * node goes, the walk starts again at the first (kept). */
#define WORLD_GIVE_UP_VA         0x00104E90u  /* thiscall on the world: (object) */
typedef struct {
    uint32_t        next, prev;
    uint32_t        thing_vtable;            /* +0x08  the thing is a part of the node */
    uint8_t         unknown_0x0C[0x3C];
    uint32_t        object;                  /* +0x48 */
    uint8_t         unknown_0x4C[0x08];
    OwnedVertexData data;                    /* +0x54 */
    uint32_t        unknown_0x5C;
    float           time_left;               /* +0x60 */
} TimedNode;
_Static_assert(offsetof(TimedNode, object) == 0x48, "TimedNode layout");
_Static_assert(offsetof(TimedNode, data) == offsetof(VertexNode, data), "TimedNode layout");
_Static_assert(offsetof(TimedNode, time_left) == 0x60, "TimedNode layout");
_Static_assert(sizeof(TimedNode) == TIMED_NODE_BYTES, "TimedNode size");
typedef struct {
    uint32_t unknown_0x00[3];
    uint32_t goes_on;            /* +0x0C  (place, other, 0) -> bool */
    uint32_t unknown_0x10[2];
    uint32_t step;               /* +0x18  (step) */
} NodeThingVtable;
_Static_assert(offsetof(NodeThingVtable, goes_on) == 0x0C, "NodeThingVtable layout");
_Static_assert(offsetof(NodeThingVtable, step) == 0x18, "NodeThingVtable layout");
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t vtable_0x14; } TimedObject;              /* an interface */
_Static_assert(offsetof(TimedObject, vtable_0x14) == 0x14, "TimedObject layout");
typedef struct { uint32_t unknown_0x00[2], time_left; } TimedObjectVtable;                     /* +0x08 (time) */
_Static_assert(offsetof(TimedObjectVtable, time_left) == 0x08, "TimedObjectVtable layout");

/* returns the node that was next */
static uint32_t timed_node_give_up(VertexNodeList *list, uint32_t node_va)
{
    TimedNode *node = GUEST(TimedNode, node_va);
    const uint32_t object = node->object;
    guest_thiscall(WORLD_GIVE_UP_VA, world_va(), 1, &object);
    const uint32_t next = node->next, prev = node->prev;
    GUEST(TimedNode, prev)->next = next;
    GUEST(TimedNode, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    guest_thiscall(VERTEX_DATA_RELEASE_VA, node_va + (uint32_t)offsetof(TimedNode, data), 0, NULL);
    node->thing_vtable = VERTEX_NODE_BASE;
    list->length--;
    node->next = list->free;
    list->free = node_va;
    list->taken--;
    return next;
}

static bool lasting_node_step(uint32_t self, uint32_t node_va, uint32_t step)
{
    const uint32_t thing = node_va + (uint32_t)offsetof(TimedNode, thing_vtable);
    const uint32_t ask[3] = { self + (uint32_t)offsetof(TimedNodeLists, place),
                              self + (uint32_t)offsetof(TimedNodeLists, other), 0 };
    guest_thiscall(GUEST(const NodeThingVtable, GUEST_U32(thing))->step, thing, 1, &step);
    return (guest_thiscall(GUEST(const NodeThingVtable, GUEST_U32(thing))->goes_on, thing, 3, ask) & 0xFFu) != 0;
}

static void lasting_nodes_step(uint32_t self, uint32_t step)
{
    const uint32_t list_va = self + (uint32_t)offsetof(TimedNodeLists, lasting);
    VertexNodeList *list = GUEST(VertexNodeList, list_va);
    for (uint32_t node = list->next; node != list_va; node = GUEST(const TimedNode, node)->next)
        if (!lasting_node_step(self, node, step))
            node = timed_node_give_up(list, node);
}

static void timed_object_tell(uint32_t object, float time_left)
{
    const uint32_t part = object + (uint32_t)offsetof(TimedObject, vtable_0x14);
    uint32_t bits;
    memcpy(&bits, &time_left, sizeof bits);
    guest_thiscall(GUEST(const TimedObjectVtable, GUEST_U32(part))->time_left, part, 1, &bits);
}

static void timed_nodes_step(uint32_t self, float step)
{
    const uint32_t list_va = self + (uint32_t)offsetof(TimedNodeLists, timed);
    VertexNodeList *list = GUEST(VertexNodeList, list_va);
    for (uint32_t node_va = list->next; node_va != list_va; node_va = GUEST(const TimedNode, node_va)->next) {
        TimedNode *node = GUEST(TimedNode, node_va);
        node->time_left = (float)x87_sub(node->time_left, step);
        if (node->time_left <= *GUEST(const float, GAME_FLOAT_0_VA))
            node_va = timed_node_give_up(list, node_va);
        else
            timed_object_tell(node->object, node->time_left);
    }
}

/* Both: thiscall, one argument (the step), ret 4; two words of locals here and three saved registers, three
 * saved registers below; the caller reads no result. The things' methods: objects_writes_decline. */
void memory_glue_lasting_nodes_step(void)
{
    const uint32_t entry = g_esp, step = guest_arg(0);
    g_esp = entry - 20u;
    lasting_nodes_step(g_ecx, step);
    g_esp = entry;
    guest_return(4);
}
void memory_glue_timed_nodes_step(void)
{
    const uint32_t entry = g_esp, step_bits = guest_arg(0);
    float step;
    memcpy(&step, &step_bits, sizeof step);
    g_esp = entry - 12u;
    timed_nodes_step(g_ecx, step);
    g_esp = entry;
    guest_return(4);
}

/* 0x0006C800: take every node out of a ring whose nodes hold blocks, freeing both. */
#define RING_FREE_BLOCKS_VA      0x0006C820u  /* thiscall on the ring: (first, last) */

static void holder_ring_clear(uint32_t ring)
{
    const uint32_t all[2] = { GUEST(const HolderNode, ring)->next, ring };
    guest_thiscall(RING_FREE_BLOCKS_VA, ring, 2, all);
}

/* thiscall, plain ret, no saved registers (the two arguments are where its one local was); the caller reads
 * no result */
void memory_glue_holder_ring_clear(void)
{
    holder_ring_clear(g_ecx);
    guest_return(0);
}

/* as memory_writes_holder_ring_free_blocks for the whole ring */
int memory_writes_holder_ring_clear(GuestRange *out, int max)
{
    uint32_t blocks[2 * HOLDER_NODES_DECLARED];
    int count = 0;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(HolderRing, count), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx, 2 * sizeof(uint32_t));
    for (uint32_t at = GUEST(const HolderNode, g_ecx)->next; at != g_ecx; at = GUEST(const HolderNode, at)->next) {
        if (count == 2 * HOLDER_NODES_DECLARED)
            return -1;
        n = add_write_range(out, max, n, at, 2 * sizeof(uint32_t));
        blocks[count++] = at;
        blocks[count++] = GUEST(const HolderNode, at)->value;
    }
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}

/* 0x0006C870: the same for the ring whose nodes hold objects that are destroyed first (0x00070CF0). */
#define RING_FREE_OBJECTS_VA     0x0006C890u  /* thiscall on the ring: (first, last) */

static void object_holder_ring_clear(uint32_t ring)
{
    const uint32_t all[2] = { GUEST(const HolderNode, ring)->next, ring };
    guest_thiscall(RING_FREE_OBJECTS_VA, ring, 2, all);
}

/* thiscall, plain ret, no saved registers; the caller reads no result. What the objects let go of is not bounded:
 * memory_writes_decline. */
void memory_glue_object_holder_ring_clear(void)
{
    object_holder_ring_clear(g_ecx);
    guest_return(0);
}

/* 0x0006DBA0: make the marked things' global object (vtable 0x0022B848): a slot object with three empty
 * lists, each with 16 nodes of its own (12, 16 and 20 bytes), in one of the world's lists. Without memory
 * the global is 0. */
#define VTABLE_22B848            0x0022B848u
#define MARKED_OBJECT_GLOBAL_VA  0x0025FC68u
#define SLOT_BASE_CONSTRUCT_VA   0x00111620u  /* thiscall () */
#define NODES12_LIST_INIT_VA     0x00081140u  /* these three: thiscall on the list: (capacity) */
#define NODES16_LIST_INIT_VA     0x000F8C90u
#define NODES20_LIST_INIT_VA     0x0006D4B0u
enum { MARKED_LIST_NODES = 16, MARKED_LISTS = 3 };
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x0C];
    uint8_t  nodes12[0x28];      /* +0x10 */
    uint8_t  nodes16[0x24];      /* +0x38 */
    uint8_t  nodes20[0x24];      /* +0x5C */
} MarkedThings;
_Static_assert(offsetof(MarkedThings, nodes16) == 0x38, "MarkedThings layout");
_Static_assert(offsetof(MarkedThings, nodes20) == 0x5C, "MarkedThings layout");
_Static_assert(sizeof(MarkedThings) == 0x80, "MarkedThings size");
extern int containers_slot_object_slot_writes(GuestRange *out, int max, int n, uint32_t object);

static void marked_things_create(void)
{
    static const uint32_t bytes = sizeof(MarkedThings), nodes = MARKED_LIST_NODES;
    const uint32_t object = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
    if (object) {
        guest_thiscall(SLOT_BASE_CONSTRUCT_VA, object, 0, NULL);
        GUEST(MarkedThings, object)->vtable = VTABLE_22B848;
        guest_thiscall(NODES12_LIST_INIT_VA, object + (uint32_t)offsetof(MarkedThings, nodes12), 1, &nodes);
        guest_thiscall(NODES16_LIST_INIT_VA, object + (uint32_t)offsetof(MarkedThings, nodes16), 1, &nodes);
        guest_thiscall(NODES20_LIST_INIT_VA, object + (uint32_t)offsetof(MarkedThings, nodes20), 1, &nodes);
        world_list_join(WORLD_LIST_30D8, object);
    }
    GUEST_U32(MARKED_OBJECT_GLOBAL_VA) = object;
}

/* no arguments, plain ret, one saved register; the caller reads no result */
void memory_glue_marked_things_create(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    marked_things_create();
    g_esp = entry;
    guest_return(0);
}

int memory_writes_marked_things_create(GuestRange *out, int max)
{
    static const uint32_t node_bytes[MARKED_LISTS] = { 12, 16, 20 };
    int n = add_write_range(out, max, 0, MARKED_OBJECT_GLOBAL_VA, (uint32_t)sizeof(uint32_t));
    n = world_list_join_writes(out, max, n, WORLD_LIST_30D8);
    HeapPreview p = heap_preview_begin(out, max, n);
    const uint32_t object = heap_preview_alloc_object(&p, (uint32_t)sizeof(MarkedThings));
    if (!object)
        return p.n;
    p.n = containers_slot_object_slot_writes(out, max, p.n, object);
    for (int i = 0; i < MARKED_LISTS; i++)
        heap_preview_alloc_object(&p, MARKED_LIST_NODES * node_bytes[i]);
    return p.n;
}


/* ---- small owners of a list and of hash tables, made by 0x0005CB60 when the game starts and taken down
 * by 0x0005D3F0. The tables are the kinds the routines above make: 0x000954F0 (8 bytes to a key) and
 * 0x0005ACF0 (20 bytes). */
#define NEW_KEY_TABLE8_VA       0x000954F0u  /* thiscall (keys) */
#define NEW_KEY_TABLE20_VA      0x0005ACF0u  /* thiscall (keys) */
#define SLOT_TABLE_TAKE_DOWN_VA 0x000FC870u  /* thiscall (): frees every slot in use, then both blocks */
#define KEY_TABLE8_ENTRY        8u
#define KEY_TABLE20_ENTRY       20u
enum { KEYS_AT_FIRST = 32 };

static void key_table8_make(uint32_t table_va, uint32_t keys) { guest_thiscall(NEW_KEY_TABLE8_VA, table_va, 1, &keys); }
static void slot_table_take_down(uint32_t table_va) { guest_thiscall(SLOT_TABLE_TAKE_DOWN_VA, table_va, 0, NULL); }

/* the sizes of the two blocks a table for `keys` takes */
static void key_table_sizes(uint32_t bytes[2], int32_t keys, uint32_t entry_bytes)
{
    const uint32_t places = key_table_places(keys);
    bytes[0] = places * entry_bytes;
    bytes[1] = places * (uint32_t)sizeof(uint32_t);
}

/* an object and the blocks it takes, one after another; -1 when one is refused: the original goes on to
 * write at address 0 */
static int owner_and_blocks_ranges(GuestRange *out, int max, uint32_t owner_bytes, const uint32_t *bytes, int count)
{
    uint32_t made[4];
    int n = add_write_range(out, max, 0, g_ecx, owner_bytes);
    n = memory_alloc_run_writes(out, max, n, bytes, count, made);
    for (int i = 0; i < count; i++)
        if (!made[i])
            return -1;
    return n;
}

/* what taking a table down writes, but for the two frees; the blocks to be freed go to `blocks` */
static int slot_table_down_ranges(GuestRange *out, int max, int n, uint32_t table_va, uint32_t blocks[2])
{
    const NewKeyTable *table = GUEST(const NewKeyTable, table_va);
    blocks[0] = table->entries;
    blocks[1] = table->states;
    n = add_write_range(out, max, n, table_va + (uint32_t)offsetof(NewKeyTable, used), sizeof(uint32_t));
    return table->mask < 0 ? n : add_write_range(out, max, n, table->states, ((uint32_t)table->mask + 1u) * (uint32_t)sizeof(uint32_t));
}

/* 0x001103B0, 0x001103F0: make the table of live objects ([0x00286778], hashtable.c) and take it down: a
 * list with room for 2000 and a table by id for 4000. */
enum { LIVE_OBJECTS_ROOM = 2000, LIVE_OBJECT_IDS = 4000 };
typedef struct {
    RagdollList list;            /* +0x00  the same kind of list as the ragdoll keeper's */
    NewKeyTable by_id;           /* +0x10 */
} LiveObjectTable;
_Static_assert(offsetof(LiveObjectTable, by_id) == 0x10, "LiveObjectTable layout");

static void live_object_table_construct(LiveObjectTable *o, uint32_t self)
{
    const uint32_t bytes = LIVE_OBJECTS_ROOM * (uint32_t)sizeof(uint32_t);
    o->list.is_borrowed = 0;
    o->list.count = 0;
    o->list.capacity = LIVE_OBJECTS_ROOM;
    o->list.block = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1, &bytes);
    key_table8_make(self + (uint32_t)offsetof(LiveObjectTable, by_id), LIVE_OBJECT_IDS);
}

static void live_object_table_destroy(const LiveObjectTable *o, uint32_t self)
{
    slot_table_take_down(self + (uint32_t)offsetof(LiveObjectTable, by_id));
    const uint32_t all[2] = { o->list.block, o->list.block + (uint32_t)o->list.count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(POOL_LIST_ERASE_VA, self, 2, all);
    if (!o->list.is_borrowed)
        game_free(o->list.block);
}

/* thiscall, plain ret, one saved register; eax = this */
void memory_glue_live_object_table_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    live_object_table_construct(GUEST(LiveObjectTable, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* the same; its caller, which frees the object next, reads no result */
void memory_glue_live_object_table_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    live_object_table_destroy(GUEST(const LiveObjectTable, g_ecx), g_ecx);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_live_object_table_construct(GuestRange *out, int max)
{
    uint32_t bytes[3] = { LIVE_OBJECTS_ROOM * (uint32_t)sizeof(uint32_t) };
    key_table_sizes(&bytes[1], LIVE_OBJECT_IDS, KEY_TABLE8_ENTRY);
    return owner_and_blocks_ranges(out, max, (uint32_t)sizeof(LiveObjectTable), bytes, 3);
}

/* the list's count (all of it goes, so nothing moves down), the table's states and the frees */
int memory_writes_live_object_table_destroy(GuestRange *out, int max)
{
    const LiveObjectTable *o = GUEST(const LiveObjectTable, g_ecx);
    uint32_t blocks[3];
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(RagdollList, count), sizeof(int32_t));
    n = slot_table_down_ranges(out, max, n, g_ecx + (uint32_t)offsetof(LiveObjectTable, by_id), blocks);
    blocks[2] = o->list.block;
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, o->list.is_borrowed ? 2 : 3);
}

/* 0x00113930: make the object at [0x0028678C]: a 1, the largest int, a 0 and an empty table. What it counts
 * is not known. */
typedef struct {
    uint32_t    unknown_0x00;    /* 1 */
    int32_t     unknown_0x04;    /* the largest there is */
    uint32_t    unknown_0x08;    /* 0 */
    NewKeyTable table;           /* +0x0C */
} CountingTable113930;
_Static_assert(offsetof(CountingTable113930, table) == 0x0C, "CountingTable113930 layout");

static void counting_table_construct(CountingTable113930 *o, uint32_t self)
{
    o->unknown_0x00 = 1;
    o->unknown_0x04 = INT32_MAX;
    o->unknown_0x08 = 0;
    key_table8_make(self + (uint32_t)offsetof(CountingTable113930, table), KEYS_AT_FIRST);
}

/* thiscall, plain ret, one saved register; eax = this */
void memory_glue_counting_table_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    counting_table_construct(GUEST(CountingTable113930, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_writes_counting_table_construct(GuestRange *out, int max)
{
    uint32_t bytes[2];
    key_table_sizes(bytes, KEYS_AT_FIRST, KEY_TABLE8_ENTRY);
    return owner_and_blocks_ranges(out, max, (uint32_t)sizeof(CountingTable113930), bytes, 2);
}

/* 0x00113A30, 0x00113A50: make the object at [0x00286790], a table of 8-byte entries and one of 20-byte
 * entries, and take it down. */
typedef struct { NewKeyTable small, large; } TwoTables113A30;
_Static_assert(offsetof(TwoTables113A30, large) == 0x10, "TwoTables113A30 layout");

static uint32_t large_table_of(uint32_t self) { return self + (uint32_t)offsetof(TwoTables113A30, large); }

static void two_key_tables_construct(uint32_t self)
{
    static const uint32_t keys = KEYS_AT_FIRST;
    key_table8_make(self, keys);
    guest_thiscall(NEW_KEY_TABLE20_VA, large_table_of(self), 1, &keys);
}

static void two_key_tables_destroy(uint32_t self)
{
    slot_table_take_down(large_table_of(self));
    slot_table_take_down(self);
}

/* thiscall, plain ret, one saved register; eax = this */
void memory_glue_two_key_tables_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    two_key_tables_construct(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* the same, ending in a tail jump to the second call's target; its caller reads no result */
void memory_glue_two_key_tables_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    two_key_tables_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_two_key_tables_construct(GuestRange *out, int max)
{
    uint32_t bytes[4];
    key_table_sizes(&bytes[0], KEYS_AT_FIRST, KEY_TABLE8_ENTRY);
    key_table_sizes(&bytes[2], KEYS_AT_FIRST, KEY_TABLE20_ENTRY);
    return owner_and_blocks_ranges(out, max, (uint32_t)sizeof(TwoTables113A30), bytes, 4);
}

int memory_writes_two_key_tables_destroy(GuestRange *out, int max)
{
    uint32_t blocks[4];
    int n = slot_table_down_ranges(out, max, 0, large_table_of(g_ecx), &blocks[0]);
    n = slot_table_down_ranges(out, max, n, g_ecx, &blocks[2]);
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, 4);
}

/* 0x00113A70, 0x00113AA0: make the object at [0x00286794], an empty vector with room for seven words and a
 * table, and take it down. */
typedef struct {
    StoredVector words;          /* +0x00 */
    NewKeyTable  table;          /* +0x0C */
} WordsAndTable113A70;
_Static_assert(offsetof(WordsAndTable113A70, table) == 0x0C, "WordsAndTable113A70 layout");

static void words_and_table_construct(WordsAndTable113A70 *o, uint32_t self)
{
    static const uint32_t bytes = VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES;
    o->words.count = 0;
    o->words.capacity = VECTOR_FIRST_CAPACITY;
    o->words.block = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1, &bytes);
    key_table8_make(self + (uint32_t)offsetof(WordsAndTable113A70, table), KEYS_AT_FIRST);
}

static void words_and_table_destroy(const WordsAndTable113A70 *o, uint32_t self)
{
    slot_table_take_down(self + (uint32_t)offsetof(WordsAndTable113A70, table));
    const uint32_t all[2] = { o->words.block, o->words.block + o->words.count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(WORD_VECTOR_ERASE_VA, self, 2, all);
    game_free(o->words.block);
}

/* thiscall, plain ret, one saved register; eax = this */
void memory_glue_words_and_table_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    words_and_table_construct(GUEST(WordsAndTable113A70, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* the same; its caller, which frees the object next, reads no result */
void memory_glue_words_and_table_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    words_and_table_destroy(GUEST(const WordsAndTable113A70, g_ecx), g_ecx);
    g_esp = entry;
    guest_return(0);
}

int memory_writes_words_and_table_construct(GuestRange *out, int max)
{
    uint32_t bytes[3] = { VECTOR_FIRST_CAPACITY * VECTOR_DWORD_BYTES };
    key_table_sizes(&bytes[1], KEYS_AT_FIRST, KEY_TABLE8_ENTRY);
    return owner_and_blocks_ranges(out, max, (uint32_t)sizeof(WordsAndTable113A70), bytes, 3);
}

int memory_writes_words_and_table_destroy(GuestRange *out, int max)
{
    uint32_t blocks[3];
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(StoredVector, count), sizeof(uint32_t));
    n = slot_table_down_ranges(out, max, n, g_ecx + (uint32_t)offsetof(WordsAndTable113A70, table), blocks);
    blocks[2] = GUEST(const WordsAndTable113A70, g_ecx)->words.block;
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, 3);
}

/* 0x00115F60: make the two tables of counted records (record_acquire_a and _b, hashtable.c) that are not
 * there yet, each in a block of its own; a table there is no memory for stays 0. */
#define COUNTED_RECORD_TABLES_VA 0x002867B0u /* two addresses of tables */
enum { COUNTED_RECORD_TABLES = 2 };

static uint32_t record_table_make(void)
{
    static const uint32_t bytes = (uint32_t)sizeof(NewKeyTable);
    const uint32_t table = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1, &bytes);
    if (table)
        key_table8_make(table, KEYS_AT_FIRST);
    return table;
}

static void record_tables_open(uint32_t *tables)
{
    for (int i = 0; i < COUNTED_RECORD_TABLES; i++)
        if (!tables[i])
            tables[i] = record_table_make();
}

/* no arguments, plain ret, one saved register; its caller reads no result */
void memory_glue_record_tables_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    record_tables_open(GUEST(uint32_t, COUNTED_RECORD_TABLES_VA));
    g_esp = entry;
    guest_return(0);
}

/* the two words and three allocations for each table; -1 when one is refused */
int memory_writes_record_tables_open(GuestRange *out, int max)
{
    uint32_t bytes[3 * COUNTED_RECORD_TABLES], made[3 * COUNTED_RECORD_TABLES];
    int count = 0;
    int n = add_write_range(out, max, 0, COUNTED_RECORD_TABLES_VA, COUNTED_RECORD_TABLES * (uint32_t)sizeof(uint32_t));
    for (int i = 0; i < COUNTED_RECORD_TABLES; i++)
        if (!GUEST(const uint32_t, COUNTED_RECORD_TABLES_VA)[i]) {
            bytes[count] = (uint32_t)sizeof(NewKeyTable);
            key_table_sizes(&bytes[count + 1], KEYS_AT_FIRST, KEY_TABLE8_ENTRY);
            count += 3;
        }
    if (!count)
        return n;
    n = memory_alloc_run_writes(out, max, n, bytes, count, made);
    for (int i = 0; i < count; i++)
        if (!made[i])
            return -1;
    return n;
}

/* 0x00110030: take down a vector of 48-byte records: empty it and free its block. */
#define VECTOR48_ERASE_VA 0x0010F270u        /* thiscall (first, last) */
typedef struct { uint32_t word[12]; } VectorRecord48;
_Static_assert(sizeof(VectorRecord48) == 48, "VectorRecord48 size");

static void vector48_destroy(const StoredVector *v, uint32_t self)
{
    const uint32_t all[2] = { v->block, v->block + v->count * (uint32_t)sizeof(VectorRecord48) };
    guest_thiscall(VECTOR48_ERASE_VA, self, 2, all);
    game_free(v->block);
}

/* thiscall, plain ret, one saved register; its caller (0x0010B300), which frees the vector next, reads no
 * result */
void memory_glue_vector48_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    vector48_destroy(GUEST(const StoredVector, g_ecx), g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the count (nothing follows the records taken out, so none moves) and the free */
int memory_writes_vector48_destroy(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(StoredVector, count), sizeof(uint32_t));
    return memory_free_writes(out, max, n, GUEST(const StoredVector, g_ecx)->block);
}

/* 0x0010FED0: insert one 48-byte record before the one at `at`, as 0x00064F70 does for 12 bytes; where it went
 * goes to *out. */
#define VECTOR48_OPEN_GAP_VA 0x0010F960u     /* thiscall (to, from) */

static uint32_t vector48_place(const StoredVector *v, uint32_t at)
{
    return (uint32_t)((int32_t)(at - v->block) / (int32_t)sizeof(VectorRecord48)) * (uint32_t)sizeof(VectorRecord48);
}

static void vector48_insert(uint32_t vector_va, uint32_t *out, uint32_t at, const VectorRecord48 *record)
{
    const StoredVector *v = GUEST(const StoredVector, vector_va);
    const uint32_t place = vector48_place(v, at), gap[2] = { at + (uint32_t)sizeof(VectorRecord48), at };
    guest_thiscall(VECTOR48_OPEN_GAP_VA, vector_va, 2, gap);
    if (v->block + place)
        *GUEST(VectorRecord48, v->block + place) = *record;
    *out = v->block + place;
}

/* thiscall (out, at, record), ret 12, three saved registers; the result is `out` */
void memory_glue_vector48_insert(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), at = guest_arg(1), record = guest_arg(2);
    g_esp = entry - 12u;
    vector48_insert(g_ecx, GUEST(uint32_t, out), at, GUEST(const VectorRecord48, record));
    g_esp = entry;
    g_eax = out;
    guest_return(12);
}

/* As memory_writes_triple_vector_insert: the vector, making room, *out, and the records from the new one on in
 * the block they end up in. */
int memory_writes_vector48_insert(GuestRange *out, int max)
{
    const uint32_t size = (uint32_t)sizeof(VectorRecord48);
    const CountedVector *v = GUEST(const CountedVector, g_ecx);
    const uint32_t place = vector48_place(GUEST(const StoredVector, g_ecx), guest_arg(1));
    const uint32_t end = ((uint32_t)v->count + 1u) * size;
    uint32_t block = v->block;
    if (place >= end)
        return -1;
    int n = counted_vector_grow_ranges(out, max, g_ecx, 1, size);
    n = add_write_range(out, max, n, g_ecx, sizeof(CountedVector));
    n = add_write_range(out, max, n, guest_arg(0), sizeof(uint32_t));
    if (n < 0)
        return -1;
    if (v->capacity < v->count + 1
        && !heap_alloc_user_ptr(GUEST(const Heap, context_stack()->current),
                                vector_grown_capacity((uint32_t)v->capacity, (uint32_t)v->count + 1u) * size, 0x10u, &block))
        return n;                        /* the heap's first region, declared whole */
    return add_write_range(out, max, n, block + place, end - place);
}

/* 0x0010FF70: construct a vector of 48-byte records (animation tracks) with `count` of them: every weight 1,
 * nothing played, flags 3. Room for seven to begin with. */
#define VECTOR48_INSERT_VA 0x0010FED0u       /* thiscall (where the place goes, at, record) */
enum { VECTOR48_FIRST_ROOM = 7, TRACK_RECORD_FLAGS = 3 };
typedef struct {
    float    ones[4];
    uint32_t zeros_0x10[3], zeros_0x1C[3];
    uint32_t flags;              /* +0x28 */
    float    position;           /* +0x2C */
} TrackRecord48;
_Static_assert(sizeof(TrackRecord48) == sizeof(VectorRecord48), "TrackRecord48 size");
_Static_assert(offsetof(TrackRecord48, flags) == 0x28, "TrackRecord48 layout");

static uint32_t track_block_alloc(uint32_t bytes) { return guest_thiscall(RECORD_ALLOC_VA, 0, 1, &bytes); }

static void track_vector48_construct(uint32_t self, int32_t count, uint32_t record_va, uint32_t place_slot)
{
    StoredVector *v = GUEST(StoredVector, self);
    v->count = 0;
    v->capacity = VECTOR48_FIRST_ROOM;
    v->block = track_block_alloc(VECTOR48_FIRST_ROOM * (uint32_t)sizeof(VectorRecord48));
    *GUEST(TrackRecord48, record_va) =
        (TrackRecord48){ .ones = { 1.0f, 1.0f, 1.0f, 1.0f }, .flags = TRACK_RECORD_FLAGS, .position = 0.0f };
    for (; count > 0; count--) {
        const uint32_t args[3] = { place_slot, v->block + v->count * (uint32_t)sizeof(VectorRecord48), record_va };
        guest_thiscall(VECTOR48_INSERT_VA, self, 3, args);
    }
}

/* thiscall, (count); ret 4; the record at entry - 0x30 and two saved registers; the insertion puts its place
 * over the argument (kept); the result is the vector. memory_writes_decline: it may grow. */
void memory_glue_track_vector48_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const int32_t count = (int32_t)guest_arg(0);
    g_esp = entry - 0x38u;
    track_vector48_construct(self, count, entry - 0x30u, entry + 4u);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* 0x00110800: the deleting destructor (slot +0x24 of the vtable 0x00235F38) of a texture animation, the
 * class 0x0011DC50 plays; 0x0011DD80 is its destructor. */
#define TEXTURE_ANIMATION_DESTROY_VA 0x0011DD80u     /* thiscall () */

static uint32_t texture_animation_delete(uint32_t self, uint32_t flags)
{
    return destroy_then_delete(self, TEXTURE_ANIMATION_DESTROY_VA, flags);
}

/* thiscall (delete flags), ret 4, one saved register; the object is the result. memory_writes_decline. */
void memory_glue_texture_animation_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = texture_animation_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x00111AB0: the deleting destructor (slot +0x24 of the vtable 0x00236058) of a probe (probe_move,
 * objects.c): deletes its shape, if it has one, then the listener it is. */
#define PROBE_VTABLE      0x00236058u
#define PROBE_BASE_END_VA 0x00111590u        /* thiscall (): slot_object_destroy */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x0C]; uint32_t shape; } ProbeWithShape;  /* +0x10 */
typedef struct { uint32_t unknown_0x00[2]; uint32_t destroy; } ProbeShapeEndVtable;              /* +0x08  (1: free it) */
_Static_assert(offsetof(ProbeWithShape, shape) == 0x10, "ProbeWithShape layout");
_Static_assert(offsetof(ProbeShapeEndVtable, destroy) == 0x08, "ProbeShapeEndVtable layout");

static uint32_t probe_delete(uint32_t self, uint32_t flags)
{
    static const uint32_t with_memory = 1;
    const uint32_t shape = GUEST(const ProbeWithShape, self)->shape;
    GUEST(ProbeWithShape, self)->vtable = PROBE_VTABLE;
    if (shape)
        guest_thiscall(GUEST(const ProbeShapeEndVtable, GUEST_U32(shape))->destroy, shape, 1, &with_memory);
    return destroy_then_delete(self, PROBE_BASE_END_VA, flags);
}

/* thiscall (delete flags), ret 4, one saved register; the object is the result. The shape's own destructor:
 * memory_writes_decline. */
void memory_glue_probe_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = probe_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}


/* 0x00011D50: the deleting destructor of a set of four arrays (0x24 bytes), and, with flag 2, of a counted array
 * of them, as `delete[]` runs it: the last first, its count in the word before it. Each frees its four arrays;
 * the last of them is itself a counted array, of 12-byte things that own a block each (0x000115D0). Flag 1 frees
 * the block: for an array it starts at the count. Returns the block. */
#define FOUR_ARRAYS_DESTROY_VA    0x00011CF0u  /* thiscall (): one set */
#define ARRAY_DESTROY_VA          0x00011590u  /* (array, item bytes, count, destructor); ret 0x10 */
#define BLOCK_OWNER_DESTROY_VA    0x000115D0u  /* thiscall () */
enum { DELETE_IS_ARRAY = 2, BLOCK_OWNER_BYTES = 12, SET_ARRAYS = 3 };
typedef struct { uint32_t items, count; } SetArray;
typedef struct {
    uint32_t unknown_0x00;
    SetArray array[SET_ARRAYS];  /* +0x04 */
    SetArray owners;             /* +0x1C  counted: BLOCK_OWNER_BYTES each */
} FourArrays;
_Static_assert(offsetof(FourArrays, owners) == 0x1C, "FourArrays layout");
_Static_assert(sizeof(FourArrays) == 0x24, "FourArrays size");

static uint32_t counted_array_block(uint32_t items) { return items - (uint32_t)sizeof(uint32_t); }

static void four_arrays_destroy(FourArrays *set)
{
    if (set->owners.items) {
        const uint32_t block = counted_array_block(set->owners.items);
        const uint32_t args[4] = { set->owners.items, BLOCK_OWNER_BYTES, GUEST_U32(block), BLOCK_OWNER_DESTROY_VA };
        guest_thiscall(ARRAY_DESTROY_VA, 0, 4, args);
        game_free(block);
    }
    set->owners = (SetArray){ 0, 0 };
    for (int k = SET_ARRAYS - 1; k >= 0; k--) {
        if (set->array[k].items)
            game_free(set->array[k].items);
        set->array[k] = (SetArray){ 0, 0 };
    }
}

static uint32_t four_arrays_delete(uint32_t sets_va, uint32_t flags)
{
    if (!(flags & DELETE_IS_ARRAY)) {
        guest_thiscall(FOUR_ARRAYS_DESTROY_VA, sets_va, 0, NULL);
        return memory_finish_delete(sets_va, flags);
    }
    const uint32_t block = counted_array_block(sets_va);
    for (int32_t k = (int32_t)GUEST_U32(block) - 1; k >= 0; k--)
        four_arrays_destroy(GUEST(FourArrays, sets_va) + k);
    return memory_finish_delete(block, flags);
}

/* thiscall (flags), ret 4; a local and up to four saved registers. The frees of a whole array of arrays are not
 * worked out: memory_writes_decline. */
void memory_glue_four_arrays_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 20u;
    g_eax = four_arrays_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* ---- one element into a vector, at a place in it ----
 * 0x00036710, 0x00038E80, 0x00038F00, 0x00038F60: room is made before `place` (the block may move), a copy of the
 * element goes there, and its place is written at `out`, which is returned. The first kind is 20 bytes, of which
 * two flags end it; the others are a key and an object of five, two and one words, whose vtable is set anew. */
#define FLAGGED_20_GAP_VA  0x00036490u       /* all four: thiscall on the vector (to, from) */
#define KEYED_FIVE_GAP_VA  0x00038A70u
#define KEYED_PAIR_GAP_VA  0x00038BF0u
#define KEYED_WORD_GAP_VA  0x00038D30u
#define KEYED_FIVE_VTABLE  0x00228A30u
#define KEYED_PAIR_VTABLE  0x00228A40u
#define KEYED_WORD_VTABLE  0x00228A50u
enum { KEYED_FIVE_WORDS = 5, KEYED_PAIR_WORDS = 2, KEYED_WORD_WORDS = 1 };
typedef struct { uint32_t count, capacity, block; } InsertedVector;
typedef struct { uint32_t word[4]; uint8_t flag[2], unused[2]; } FlaggedTwenty;            /* unused: not copied */
_Static_assert(sizeof(FlaggedTwenty) == 20, "FlaggedTwenty size");
typedef struct { uint32_t key, vtable, value[]; } KeyedValues;

/* makes room and returns where the new element goes; 0 when there is no block */
static uint32_t vector_gap(uint32_t vector_va, uint32_t place, uint32_t bytes, uint32_t gap_va)
{
    const InsertedVector *vector = GUEST(const InsertedVector, vector_va);
    const int32_t index = (int32_t)(place - vector->block) / (int32_t)bytes;
    const uint32_t args[2] = { place + bytes, place };
    guest_thiscall(gap_va, vector_va, 2, args);
    return vector->block + (uint32_t)index * bytes;
}

static uint32_t flagged_twenty_insert(uint32_t vector_va, uint32_t out, uint32_t place, uint32_t element)
{
    const uint32_t at = vector_gap(vector_va, place, (uint32_t)sizeof(FlaggedTwenty), FLAGGED_20_GAP_VA);
    if (at) {
        const FlaggedTwenty *from = GUEST(const FlaggedTwenty, element);
        FlaggedTwenty *to = GUEST(FlaggedTwenty, at);
        for (int k = 0; k < 4; k++)
            to->word[k] = from->word[k];
        to->flag[0] = from->flag[0];
        to->flag[1] = from->flag[1];
    }
    GUEST_U32(out) = at;
    return out;
}

typedef struct { uint32_t values, vtable, gap_va; } KeyedKind;

static uint32_t keyed_values_insert(const KeyedKind *kind, uint32_t vector_va, uint32_t out, uint32_t place, uint32_t element)
{
    const uint32_t bytes = (uint32_t)sizeof(KeyedValues) + kind->values * (uint32_t)sizeof(uint32_t);
    const uint32_t at = vector_gap(vector_va, place, bytes, kind->gap_va);
    if (at) {
        const KeyedValues *from = GUEST(const KeyedValues, element);
        KeyedValues *to = GUEST(KeyedValues, at);
        to->key = from->key;
        to->vtable = kind->vtable;
        for (uint32_t k = 0; k < kind->values; k++)
            to->value[k] = from->value[k];
    }
    GUEST_U32(out) = at;
    return out;
}

/* All four: thiscall (out, place, element), ret 0xC, up to three saved registers. The room may be a new block,
 * the old one freed: memory_writes_decline. */
void memory_glue_flagged_twenty_insert(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), place = guest_arg(1), element = guest_arg(2);
    g_esp = entry - 12u;
    g_eax = flagged_twenty_insert(g_ecx, out, place, element);
    g_esp = entry;
    guest_return(12);
}

static void glue_keyed_values_insert(const KeyedKind *kind)
{
    const uint32_t entry = g_esp, out = guest_arg(0), place = guest_arg(1), element = guest_arg(2);
    g_esp = entry - 12u;
    g_eax = keyed_values_insert(kind, g_ecx, out, place, element);
    g_esp = entry;
    guest_return(12);
}

void memory_glue_keyed_five_insert(void)
{
    static const KeyedKind five = { KEYED_FIVE_WORDS, KEYED_FIVE_VTABLE, KEYED_FIVE_GAP_VA };
    glue_keyed_values_insert(&five);
}

void memory_glue_keyed_pair_insert(void)
{
    static const KeyedKind pair = { KEYED_PAIR_WORDS, KEYED_PAIR_VTABLE, KEYED_PAIR_GAP_VA };
    glue_keyed_values_insert(&pair);
}

void memory_glue_keyed_word_insert(void)
{
    static const KeyedKind word = { KEYED_WORD_WORDS, KEYED_WORD_VTABLE, KEYED_WORD_GAP_VA };
    glue_keyed_values_insert(&word);
}

/* 0x000398E0: open a gap of n = (to - from) / 20 before `from` in a vector of 20-byte elements, each a key and an
 * object of the 0x00228A70 class (a vector of words). From the last down, the elements after the gap move: those
 * that land past the old end are made there, the others emptied and filled again; those left in the gap are
 * destroyed. The arguments' slots hold how many of the two there are (kept). */
#define KEYED_LISTS_ENSURE_VA 0x000393D0u    /* thiscall on the vector (more) */
#define LIST_OBJECT_DESTROY_VA 0x0003A5B0u   /* thiscall (): class_228a70_destroy */
typedef struct { uint32_t key; WordVectorObject list; } KeyedList;
_Static_assert(sizeof(KeyedList) == 20, "KeyedList size");
typedef struct { uint32_t to, from; } KeyedGapSlots;

static int32_t keyed_lists_between(uint32_t from, uint32_t to) { return (int32_t)(to - from) / (int32_t)sizeof(KeyedList); }

static uint32_t keyed_list_at(const InsertedVector *vector, int32_t index)
{
    return vector->block + (uint32_t)index * (uint32_t)sizeof(KeyedList);
}

static void keyed_list_words_fill(uint32_t words_va, const StoredVector *from, uint32_t reached_va)
{
    word_vector_fill(words_va, WORDS_INSERT_B_VA, reached_va, from->block, from->count);
}

static void keyed_list_make_from(uint32_t to_va, uint32_t from_va, uint32_t reached_va)
{
    const uint32_t words = to_va + (uint32_t)offsetof(KeyedList, list.words);
    if (!to_va)
        return;
    GUEST(KeyedList, to_va)->key = GUEST(const KeyedList, from_va)->key;
    GUEST(KeyedList, to_va)->list.vtable = VTABLE_228A70;
    word_vector_start(words);
    keyed_list_words_fill(words, &GUEST(const KeyedList, from_va)->list.words, reached_va);
}

static void keyed_list_copy(uint32_t to_va, uint32_t from_va, uint32_t reached_va)
{
    KeyedList *to = GUEST(KeyedList, to_va);
    to->key = GUEST(const KeyedList, from_va)->key;
    to->list.words.count -= (uint32_t)((int32_t)(to->list.words.count * VECTOR_DWORD_BYTES) >> 2);
    keyed_list_words_fill(to_va + (uint32_t)offsetof(KeyedList, list.words),
                          &GUEST(const KeyedList, from_va)->list.words, reached_va);
}

static void keyed_lists_gap(uint32_t vector_va, uint32_t slots_va, uint32_t reached_va)
{
    InsertedVector *vector = GUEST(InsertedVector, vector_va);
    KeyedGapSlots *slots = GUEST(KeyedGapSlots, slots_va);
    const int32_t more = keyed_lists_between(slots->from, slots->to);
    const int32_t after = keyed_lists_between(slots->from, keyed_list_at(vector, (int32_t)vector->count));
    const uint32_t add = (uint32_t)more;
    const int32_t copied = after > 0 ? after - more : 0, made = after > 0 ? more : 0;
    slots->to = (uint32_t)copied;
    slots->from = (uint32_t)made;
    guest_thiscall(KEYED_LISTS_ENSURE_VA, vector_va, 1, &add);
    int32_t last = (int32_t)vector->count - 1;
    for (int32_t k = 0; k < made; k++, last--)
        keyed_list_make_from(keyed_list_at(vector, last + more), keyed_list_at(vector, last), reached_va);
    for (int32_t k = 0; k < copied; k++, last--)       /* the first argument's slot hears where each fill ended */
        keyed_list_copy(keyed_list_at(vector, last + more), keyed_list_at(vector, last), slots_va);
    vector->count += add;
    for (int32_t k = 0; k < made; k++)
        guest_thiscall(LIST_OBJECT_DESTROY_VA, keyed_list_at(vector, last + 1 + k) + (uint32_t)offsetof(KeyedList, list), 0, NULL);
}

/* thiscall (to, from), ret 8; six locals, the top one an address, and four saved registers; no result: the lists
 * come from the heap, memory_writes_decline */
void memory_glue_keyed_lists_gap(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x28u;
    keyed_lists_gap(g_ecx, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(8);
}

/* 0x00039BA0: put a key and a list of words (an object of the 0x00228A70 class, handed over by value) into a vector kept
 * in the order of the keys, unless the key is there already. The copy handed over is destroyed either way. */
#define KEYED_LIST_LOWER_VA  0x00038050u     /* thiscall (place out, key *): keyed_records_lower_bound */
#define KEYED_LIST_INSERT_VA 0x00039B30u     /* thiscall (place out, place, the record) */
enum { KEYED_LIST_BYTES = 20 };

static void keyed_list_put(uint32_t vector_va, uint32_t record_va, uint32_t place_va)
{
    const InsertedVector *vector = GUEST(const InsertedVector, vector_va);
    const uint32_t look[2] = { place_va, record_va };
    guest_thiscall(KEYED_LIST_LOWER_VA, vector_va, 2, look);
    const uint32_t place = GUEST_U32(place_va);
    const bool at_end = place == vector->block + vector->count * KEYED_LIST_BYTES;
    if (at_end || *GUEST(const int32_t, record_va) < *GUEST(const int32_t, place)) {
        const uint32_t insert[3] = { place_va, place, record_va };
        guest_thiscall(KEYED_LIST_INSERT_VA, vector_va, 3, insert);
    }
    guest_thiscall(LIST_OBJECT_DESTROY_VA, record_va + (uint32_t)offsetof(KeyedValues, vtable), 0, NULL);
}

/* thiscall (key, the object: four words), ret 0x14; a local and a saved register; the one caller reads no result. The
 * room may be a new block, the old one freed: memory_writes_decline. */
void memory_glue_keyed_list_put(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    keyed_list_put(g_ecx, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(20);
}


/* ---- the keeper of the spawn tables (vtable 0x0022EFF0, one at 0x00265CA4) ----
 * An array with room for seven 24-byte records and a second object of 0x5C bytes with three key tables and two lists
 * (0x00091870 constructs it, 0x000918D0 empties it). It is on the world's list at +0x30D8 while it lives. */
#define SPAWN_KEEPER_VTABLE     0x0022EFF0u
#define SPAWN_TABLES_CONSTRUCT_VA 0x00091870u /* thiscall () -> itself */
#define SPAWN_TABLES_END_VA     0x000918D0u  /* thiscall () */
#define SPAWN_RECORDS_ERASE_VA  0x00091600u  /* thiscall (first, last) */
#define SPAWN_WORLD_LIST_REMOVE_VA 0x0002FB70u /* thiscall (object) */
enum { SPAWN_RECORDS_ROOM = 7, SPAWN_TABLES_BYTES = 0x5C };
typedef struct { uint32_t word[6]; } SpawnRecord;
typedef struct {
    uint32_t     vtable;         /* +0x00 */
    StoredVector records;        /* +0x04  SpawnRecord */
    uint32_t     tables;         /* +0x10  owned */
} SpawnKeeper;
_Static_assert(sizeof(SpawnRecord) == 24, "SpawnRecord size");
_Static_assert(offsetof(SpawnKeeper, tables) == 0x10, "SpawnKeeper layout");

/* 0x00092000 */
static void spawn_keeper_construct(uint32_t keeper_va)
{
    SpawnKeeper *keeper = GUEST(SpawnKeeper, keeper_va);
    /* the first size is still on the stack at the second request */
    const uint32_t sizes[2] = { SPAWN_TABLES_BYTES, SPAWN_RECORDS_ROOM * (uint32_t)sizeof(SpawnRecord) };
    keeper->vtable = SPAWN_KEEPER_VTABLE;
    keeper->records.count = 0;
    keeper->records.capacity = SPAWN_RECORDS_ROOM;
    keeper->records.block = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1, &sizes[1]);
    const uint32_t tables = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 2, sizes);
    keeper->tables = tables ? guest_thiscall(SPAWN_TABLES_CONSTRUCT_VA, tables, 0, NULL) : 0;
    world_list_join(WORLD_LIST_30D8, keeper_va);
}

/* 0x00092060 */
static void spawn_keeper_destroy(uint32_t keeper_va)
{
    SpawnKeeper *keeper = GUEST(SpawnKeeper, keeper_va);
    const uint32_t tables = keeper->tables;
    keeper->vtable = SPAWN_KEEPER_VTABLE;
    if (tables) {
        guest_thiscall(SPAWN_TABLES_END_VA, tables, 0, NULL);
        game_free(tables);
    }
    guest_thiscall(SPAWN_WORLD_LIST_REMOVE_VA, world_va() + WORLD_LIST_30D8, 1, &keeper_va);
    const uint32_t first = keeper->records.block;
    const uint32_t all[2] = { first, first + keeper->records.count * (uint32_t)sizeof(SpawnRecord) };
    guest_thiscall(SPAWN_RECORDS_ERASE_VA, keeper_va + (uint32_t)offsetof(SpawnKeeper, records), 2, all);
    game_free(keeper->records.block);
}

/* thiscall, one saved register; eax = this. Eight allocations in a row: memory_writes_decline. */
void memory_glue_spawn_keeper_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    spawn_keeper_construct(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* thiscall, two saved registers; its caller (the deleting destructor 0x00092120) reads no result.
 * As many frees as the tables have lists and nodes: memory_writes_decline. */
void memory_glue_spawn_keeper_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    spawn_keeper_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ---- the queue of posted events (one at 0x00265CAC) ----
 * Emitters post records to it (0x00095EE0 above; emitters.c). It keeps a sorted list of who listens, and for each
 * listener a queue of its own, found in a table by the listener's address. An event reaches a listener's queue
 * with a random delay (0x00096000) and is delivered when its time has come (0x00096080). */
#define LISTENER_SORTED_ADD_VA   0x00095E70u /* the list, the listener in registers */
#define LISTENER_SORTED_FIND_VA  0x00095700u /* thiscall (place out, listener *) */
#define LISTENER_QUEUE_PLACE_VA  0x00095640u /* thiscall (place out, listener *): hash_find_address */
#define LISTENER_QUEUE_OF_VA     0x000956B0u /* thiscall (listener *) -> its queue, or 0 */
#define LISTENER_QUEUE_PUT_VA    0x00095A70u /* thiscall (place out, listener *, queue) */
#define LISTENER_QUEUE_DROP_VA   0x000965F0u /* thiscall (place): the queue too */
#define LISTENER_QUEUE_MAKE_VA   0x00095FA0u /* thiscall (listener) -> itself */
#define EVENTS_ERASE_VA          0x00095CD0u /* thiscall (first, last): owned blocks, one that is 0 is not freed */
#define EVENTS_ERASE_B_VA        0x00095C60u /* the same */
#define EVENT_DELAY_AND_PUT_VA   0x00096000u /* thiscall (now, event) */
#define EVENTS_DELIVER_DUE_VA    0x00096080u /* thiscall (now) */
#define LISTENERS_COPY_VA        0x00095F50u /* thiscall (list): construct as a copy */
#define LISTENERS_INSERT_VA      0x0006EA40u /* thiscall (place out, position, first, last) */
#define TABLE_PLACE_RELEASE_VA   0x000909C0u /* thiscall (place) */
#define TABLE_NO_PLACE           0xA00FA00Fu
enum { LISTENER_QUEUE_BYTES = 0x44, LISTENERS_FIRST_ROOM = 7, TABLE_PLACE_IN_USE = 0 };

typedef struct { uint8_t unknown_0x000[0x19C]; uint32_t hears; } ListenerConfig;          /* +0x19C  0: does not listen */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t config; } EventListener;            /* +0x1C */
typedef struct { uint32_t listener, queue; } ListenerQueueEntry;
typedef struct { int32_t mask; uint32_t entries, states, used; } ListenerQueueTable;      /* +0x04, +0x08 */
typedef struct {
    uint32_t           unknown_0x00;
    uint32_t           now;          /* +0x04  a float, copied as bits */
    OwnedBlockArray    records;      /* +0x08 */
    uint8_t            is_closed;    /* +0x14 */
    uint8_t            unknown_0x15[3];
    StoredVector       listeners;    /* +0x18  EventListener *, by address */
    ListenerQueueTable queues;       /* +0x24 */
} EventQueue;
_Static_assert(offsetof(ListenerConfig, hears) == 0x19C, "ListenerConfig layout");
_Static_assert(offsetof(EventQueue, is_closed) == 0x14 && offsetof(EventQueue, listeners) == 0x18, "EventQueue layout");
_Static_assert(offsetof(EventQueue, queues) == 0x24, "EventQueue layout");

static uint32_t event_listeners(uint32_t queue_va) { return queue_va + (uint32_t)offsetof(EventQueue, listeners); }
static uint32_t event_queue_table(uint32_t queue_va) { return queue_va + (uint32_t)offsetof(EventQueue, queues); }

/* 0x000956B0: find a listener in the queue table and return its queue, or 0. */
static uint32_t listener_queue_of(const ListenerQueueTable *table, uint32_t listener_place)
{
    const uint32_t listener = GUEST_U32(listener_place);
    const uint32_t mask = (uint32_t)table->mask;
    uint32_t slot = (listener >> 4) & mask;
    if (table->mask < 0)
        return 0;
    const uint32_t *states = GUEST(const uint32_t, table->states);
    const ListenerQueueEntry *entries = GUEST(const ListenerQueueEntry, table->entries);
    for (int32_t probes = 0; probes <= table->mask; probes++) {
        if (states[slot] == TABLE_PLACE_IN_USE && entries[slot].listener == listener)
            return entries[slot].queue;
        slot = (slot + 1) & mask;
    }
    return 0;
}

/* thiscall (table, listener-place), ret 4; four saved registers; no writes. */
void memory_glue_listener_queue_of(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    g_eax = listener_queue_of(GUEST(const ListenerQueueTable, g_ecx), entry + 4u);
    g_esp = entry;
    guest_return(4);
}

static void owned_events_erase_all(uint32_t events_va, uint32_t erase_va)
{
    const OwnedBlockArray *events = GUEST(const OwnedBlockArray, events_va);
    const uint32_t all[2] = { events->data, events->data + events->count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(erase_va, events_va, 2, all);
}

/* 0x000961A0: have a listener told of events from now on, if its kind listens at all. */
static void event_listener_add(uint32_t queue_va, uint32_t listener, uint32_t listener_place, uint32_t out)
{
    static const uint32_t k_bytes = LISTENER_QUEUE_BYTES;
    if (!GUEST(const ListenerConfig, GUEST(const EventListener, listener)->config)->hears)
        return;
    guest_call(LISTENER_SORTED_ADD_VA, event_listeners(queue_va), listener, 0, NULL);
    const uint32_t block = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1, &k_bytes);
    const uint32_t made = block ? guest_thiscall(LISTENER_QUEUE_MAKE_VA, block, 1, &listener) : 0;
    const uint32_t put[3] = { out, listener_place, made };
    guest_thiscall(LISTENER_QUEUE_PUT_VA, event_queue_table(queue_va), 3, put);
}

/* thiscall (listener), ret 4; one local and two saved registers; its caller reads no result.
 * Two containers may grow: memory_writes_decline. */
void memory_glue_event_listener_add(void)
{
    const uint32_t entry = g_esp, listener = guest_arg(0);
    g_esp = entry - 12u;
    event_listener_add(g_ecx, listener, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x00096700: take a listener off the list, if it is there, and its queue with what is in it out of the table. */
typedef struct { uint32_t wanted, place; } ListenerFindFrame;

static void event_listener_remove(uint32_t queue_va, uint32_t listener, uint32_t listener_place, uint32_t frame_va)
{
    const uint32_t place_va = frame_va + (uint32_t)offsetof(ListenerFindFrame, place);
    const uint32_t *place = GUEST(const uint32_t, place_va);
    const StoredVector *listeners = &GUEST(const EventQueue, queue_va)->listeners;
    GUEST(ListenerFindFrame, frame_va)->wanted = listener;
    const uint32_t find[2] = { place_va, frame_va }, find_queue[2] = { place_va, listener_place };
    guest_thiscall(LISTENER_SORTED_FIND_VA, event_listeners(queue_va), 2, find);
    if (*place != listeners->block + listeners->count * (uint32_t)sizeof(uint32_t)) {
        const uint32_t one[2] = { *place, *place + (uint32_t)sizeof(uint32_t) };
        guest_thiscall(DWORD_ARRAY_ERASE_VA, event_listeners(queue_va), 2, one);
    }
    guest_thiscall(LISTENER_QUEUE_PLACE_VA, event_queue_table(queue_va), 2, find_queue);
    if (*place != TABLE_NO_PLACE)
        guest_thiscall(LISTENER_QUEUE_DROP_VA, event_queue_table(queue_va), 1, place);
}

/* thiscall (listener), ret 4; two locals and two saved registers; its callers read no result. As many frees as
 * the queue has events: memory_writes_decline. */
void memory_glue_event_listener_remove(void)
{
    const uint32_t entry = g_esp, listener = guest_arg(0);
    g_esp = entry - 16u;
    event_listener_remove(g_ecx, listener, entry + 4u, entry - (uint32_t)sizeof(ListenerFindFrame));
    g_esp = entry;
    guest_return(4);
}

/* 0x000962D0: put an event into the queues of the listeners of a list. The original keeps the listener it is at in
 * the slot of its second argument, `listener_place`. A listener without a queue is not looked for (kept). */
static void event_queue_for_listeners(uint32_t queue_va, uint32_t event, uint32_t list_va, uint32_t listener_place)
{
    const StoredVector *list = GUEST(const StoredVector, list_va);
    uint32_t at = list->block;
    while (at != list->block + list->count * (uint32_t)sizeof(uint32_t)) {
        const uint32_t args[2] = { GUEST(const EventQueue, queue_va)->now, event };
        *GUEST(uint32_t, listener_place) = *GUEST(const uint32_t, at);
        const uint32_t queue = guest_thiscall(LISTENER_QUEUE_OF_VA, event_queue_table(queue_va), 1, &listener_place);
        guest_thiscall(EVENT_DELAY_AND_PUT_VA, queue, 2, args);
        at += (uint32_t)sizeof(uint32_t);
    }
}

/* thiscall (event, list of listeners), ret 8; four saved registers; its caller reads no result. A queue may grow:
 * memory_writes_decline. */
void memory_glue_event_queue_for_listeners(void)
{
    const uint32_t entry = g_esp, event = guest_arg(0), list = guest_arg(1);
    g_esp = entry - 16u;
    event_queue_for_listeners(g_ecx, event, list, entry + 8u);
    g_esp = entry;
    guest_return(8);
}

/* 0x00096200: deliver to every listener the events whose time has come. The list is copied first, for a delivery
 * may change it. (The original also empties the copy, which moves nothing.) */
typedef struct { uint32_t place; StoredVector copy; } DeliverFrame;                       /* +0x04 */

static void event_queues_deliver(uint32_t queue_va, uint32_t frame_va)
{
    static const uint32_t k_bytes = LISTENERS_FIRST_ROOM * (uint32_t)sizeof(uint32_t);
    DeliverFrame *frame = GUEST(DeliverFrame, frame_va);
    frame->copy.count = 0;
    frame->copy.capacity = LISTENERS_FIRST_ROOM;
    frame->copy.block = guest_thiscall(HEAP_ALLOC_16_VA, NO_PASSING_VALUE, 1, &k_bytes);
    const EventQueue *events = GUEST(const EventQueue, queue_va);
    const uint32_t listeners = events->listeners.block;
    const uint32_t insert[4] = { frame_va, frame->copy.block, listeners,
                                 listeners + events->listeners.count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(LISTENERS_INSERT_VA, frame_va + (uint32_t)offsetof(DeliverFrame, copy), 4, insert);
    const uint32_t first = frame->copy.block, end = first + frame->copy.count * (uint32_t)sizeof(uint32_t);
    for (uint32_t at = first; at != end; at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t listener = *GUEST(const uint32_t, at), now = events->now;
        frame->place = listener;                       /* the same word again */
        const uint32_t queue = guest_thiscall(LISTENER_QUEUE_OF_VA, event_queue_table(queue_va), 1, &frame_va);
        guest_thiscall(EVENTS_DELIVER_DUE_VA, queue, 1, &now);
    }
    game_free(first);
}

/* thiscall, plain ret; five locals (the lowest only counts) and four saved registers; no result is read. What
 * hears an event does as it likes: memory_writes_decline. */
void memory_glue_event_queues_deliver(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x24u;
    event_queues_deliver(g_ecx, entry - (uint32_t)sizeof(DeliverFrame));
    g_esp = entry;
    guest_return(0);
}

/* 0x00096330: open or close the queue. When it closes, what was posted is dropped and every listener's queue is
 * emptied. The listener it is at is kept in the argument's slot, `listener_place` (kept). */
static void event_queue_set_closed(uint32_t queue_va, uint8_t closed, uint32_t listener_place, uint32_t copy_va)
{
    const StoredVector *copy = GUEST(const StoredVector, copy_va);
    const uint32_t listeners = event_listeners(queue_va);
    GUEST(EventQueue, queue_va)->is_closed = closed;
    if (!closed)
        return;
    owned_events_erase_all(queue_va + (uint32_t)offsetof(EventQueue, records), EVENTS_ERASE_B_VA);
    guest_thiscall(LISTENERS_COPY_VA, copy_va, 1, &listeners);
    const uint32_t all[2] = { copy->block, copy->block + copy->count * (uint32_t)sizeof(uint32_t) };
    for (uint32_t at = all[0]; at != all[1]; at += (uint32_t)sizeof(uint32_t)) {
        *GUEST(uint32_t, listener_place) = *GUEST(const uint32_t, at);
        owned_events_erase_all(guest_thiscall(LISTENER_QUEUE_OF_VA, event_queue_table(queue_va), 1, &listener_place),
                               EVENTS_ERASE_VA);
    }
    guest_thiscall(DWORD_ARRAY_ERASE_VA, copy_va, 2, all);
    game_free(copy->block);
}

/* thiscall (closed: a byte), ret 4; four locals, the upper three the copy, and four saved registers; its two
 * callers read no result. As many frees as there are events: memory_writes_decline. */
void memory_glue_event_queue_set_closed(void)
{
    const uint32_t entry = g_esp, closed = guest_arg(0);
    g_esp = entry - 0x20u;
    event_queue_set_closed(g_ecx, (uint8_t)closed, entry + 4u, entry - (uint32_t)sizeof(StoredVector));
    g_esp = entry;
    guest_return(4);
}

/* 0x00096570: delete every listener's queue with its events, and leave the table with no place in use. */
static void listener_queues_delete(uint32_t table_va)
{
    const ListenerQueueTable *table = GUEST(const ListenerQueueTable, table_va);
    for (uint32_t i = 0; (int32_t)i <= table->mask; i++) {
        if (GUEST(const uint32_t, table->states)[i] != TABLE_PLACE_IN_USE)
            continue;
        const uint32_t queue = GUEST(const ListenerQueueEntry, table->entries)[i].queue;
        if (queue) {
            owned_events_erase_all(queue, EVENTS_ERASE_VA);
            array_destroy(queue, (uint32_t)sizeof(uint32_t), DWORD_ARRAY_ERASE_VA);
            game_free(queue);
        }
        guest_thiscall(TABLE_PLACE_RELEASE_VA, table_va, 1, &i);
    }
}

/* thiscall on the table, plain ret; three saved registers; its caller (0x00096660, the destructor) reads no result.
 * Any number of frees: memory_writes_decline. */
void memory_glue_listener_queues_delete(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    listener_queues_delete(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00097730: every so often one object strikes another (0x0010A0C0: with the damage its class gives), for each
 * pair of a list. A pair with an object gone is taken off the list. The step's length is not used. */
#define PAIR_OBJECT_BY_ID_VA 0x00109F70u     /* the id's address in a register -> the object, or 0 */
#define PAIR_STRIKE_VA       0x0010A0C0u     /* thiscall (what the struck object gives at +0x2C) */
typedef struct {
    uint32_t from, to;           /* +0x00, +0x04  ids */
    uint8_t  every;              /* +0x08  steps between two strikes */
    uint8_t  left;               /* +0x09 */
} StrikePair;
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t strikable; } StrikeTargetVtable;    /* +0x2C () */
_Static_assert(offsetof(StrikePair, left) == 9, "StrikePair layout");

/* false when one of the two is gone, or is not one to strike */
static bool strike_pair_step(uint32_t pair_va)
{
    StrikePair *pair = GUEST(StrikePair, pair_va);
    const uint32_t from = guest_thiscall(PAIR_OBJECT_BY_ID_VA, pair_va, 0, NULL);
    if (!from)
        return false;
    const uint32_t to = guest_thiscall(PAIR_OBJECT_BY_ID_VA, pair_va + (uint32_t)offsetof(StrikePair, to), 0, NULL);
    if (!to)
        return false;
    const uint32_t struck = guest_thiscall(GUEST(const StrikeTargetVtable, GUEST_U32(to))->strikable, to, 0, NULL);
    if (!struck)
        return false;
    if (pair->left == 0) {
        guest_thiscall(PAIR_STRIKE_VA, from, 1, &struck);
        pair->left = pair->every;
    }
    pair->left--;
    return true;
}

static void strike_pairs_step(OwnedBlockArray *pairs)
{
    int32_t i = 0;
    while (i < (int32_t)pairs->count) {
        const uint32_t pair = GUEST(const uint32_t, pairs->data)[i];
        if (strike_pair_step(pair)) {
            i++;
            continue;
        }
        for (int32_t k = i, after = (int32_t)pairs->count - (i + 1); after > 0; k++, after--)
            GUEST(uint32_t, pairs->data)[k] = GUEST(const uint32_t, pairs->data)[k + 1];
        pairs->count--;
        game_free(pair);
    }
}

/* thiscall (the step's length, not used), ret 4; two locals and four saved registers; its caller reads no result.
 * What a struck object does is not bounded: memory_writes_decline. */
void memory_glue_strike_pairs_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    strike_pairs_step(GUEST(OwnedBlockArray, g_ecx));
    g_esp = entry;
    guest_return(4);
}


/* 0x000F84A0: the text with this id, in 16-bit characters with a 0 after them, in the table of texts now
 * in use; its size in bytes, or below 0 when there is none or the room is too small. The texts of a table
 * with a dictionary are packed with it (runs_unpack, above); when the dictionary holds 8-bit characters
 * they are made 16-bit ones in place, from the last to the first. */
#define TEXT_SIZE_VA          0x000F83D0u    /* ecx = id -> bytes with the 0, or -1 */
#define TEXT_DICTIONARY_UNPACK_VA        0x000F8250u    /* registers: dictionary, packed; (out, room) -> bytes, or below 0 */
#define TEXT_PLAIN_COPY_VA    0x000D5200u    /* registers: out, from; (bytes) */
#define TEXT_LOOK_UP_VA       0x0019E6E0u    /* thiscall (where the entry goes, key by address) */
#define TEXTS_IN_USE_VA       0x00285D1Cu    /* -> the table */
#define TEXTS_DICTIONARY_VA   0x00235088u    /* the key the dictionary is under */
#define TEXTS_NO_ENTRY        0xA00FA00Fu
enum { TEXTS_HEADER = 2 };                   /* a text's count, and as much before a dictionary */
typedef struct { uint32_t key, value; } TextEntry;
typedef struct { uint32_t mask; TextEntry entry[]; } TextTable;
typedef struct { uint32_t text, key_or_dictionary; } TextLookup;     /* the original's locals */

static bool dictionary_is_narrow(const uint8_t *dictionary) { return dictionary[1] || dictionary[3]; }

static void text_widen(uint32_t text_va, int32_t characters)
{
    const uint8_t *narrow = GUEST(const uint8_t, text_va);
    uint16_t *wide = GUEST(uint16_t, text_va);
    for (int32_t i = characters - 1; i >= 0; i--)
        wide[i] = narrow[i];
}

static int32_t text_get(uint32_t id, uint32_t out_va, uint32_t room, uint32_t lookup_va)
{
    TextLookup *found = GUEST(TextLookup, lookup_va);
    const uint32_t key_va = lookup_va + (uint32_t)offsetof(TextLookup, key_or_dictionary);
    found->key_or_dictionary = id;
    const int32_t bytes = (int32_t)guest_call(TEXT_SIZE_VA, id, out_va, 0, NULL);
    if (bytes < 0)
        return bytes;
    const uint32_t table = GUEST_U32(TEXTS_IN_USE_VA), size = (uint32_t)bytes;
    const uint32_t find_text[2] = { lookup_va, key_va }, find_dictionary[2] = { key_va, TEXTS_DICTIONARY_VA };
    guest_thiscall(TEXT_LOOK_UP_VA, table, 2, find_text);
    guest_thiscall(TEXT_LOOK_UP_VA, table, 2, find_dictionary);
    const uint32_t dictionary = found->key_or_dictionary == TEXTS_NO_ENTRY ? 0
        : GUEST(const TextEntry, found->key_or_dictionary)->value + TEXTS_HEADER;
    const uint32_t stored = GUEST(const TextEntry, found->text)->value + TEXTS_HEADER;
    if (!dictionary) {
        guest_call(TEXT_PLAIN_COPY_VA, out_va, stored, 1, &size);
        return bytes;
    }
    const uint32_t unpack[2] = { out_va, room };
    const int32_t unpacked = (int32_t)guest_call(TEXT_DICTIONARY_UNPACK_VA, dictionary, stored, 2, unpack);
    if (unpacked < 0)
        return unpacked;
    if (dictionary_is_narrow(GUEST(const uint8_t, dictionary)))
        text_widen(out_va, unpacked);
    GUEST(uint16_t, out_va)[bytes / 2 - 1] = 0;
    return bytes;
}

/* registers: the id, where the text goes; stack (room); ret 4; eax = its bytes, or below 0 */
void memory_glue_text_get(void)
{
    const uint32_t entry = g_esp, room = guest_arg(0);
    g_esp = entry - 16u;
    g_eax = (uint32_t)text_get(g_ecx, g_edx, room, entry - (uint32_t)sizeof(TextLookup));
    g_esp = entry;
    guest_return(4);
}

/* The value under a key, or 0: the table is open-addressed, a 0 key ends the search. */
static uint32_t text_table_peek(const TextTable *table, uint32_t key)
{
    for (uint32_t i = 0, at = table->mask & key; i <= table->mask && table->entry[at].key; i++, at = (at + 1u) & table->mask)
        if (table->entry[at].key == key)
            return table->entry[at].value;
    return 0;
}

/* the text: its size, and as far as the unpacking may run past it but never past the room. The first use
 * loads the table: not followed. */
int memory_writes_text_get(GuestRange *out, int max)
{
    const uint32_t table = GUEST_U32(TEXTS_IN_USE_VA);
    if (!table)
        return -1;
    const uint32_t text = text_table_peek(GUEST(const TextTable, table), g_ecx);
    const uint32_t dictionary = text_table_peek(GUEST(const TextTable, table), GUEST_U32(TEXTS_DICTIONARY_VA));
    if (!text)
        return 0;
    if (!dictionary)
        return add_write_range(out, max, 0, g_edx, *GUEST(const uint16_t, text) * 2u + 2u);
    const uint32_t count = *GUEST(const uint16_t, text + TEXTS_HEADER), room = guest_arg(0);
    const bool narrow = dictionary_is_narrow(GUEST(const uint8_t, dictionary + TEXTS_HEADER));
    if ((int32_t)count > (int32_t)room)
        return 0;
    const uint32_t bytes = (narrow ? count * 2u : count) + 2u, run = count + UNPACK_LONGEST - 1;
    const uint32_t reached = run < room ? run : room;
    return add_write_range(out, max, 0, g_edx, bytes > reached ? bytes : reached);
}

/* 0x000F7FC0: construct a pool of `count` particles, every one free: each knows the next and the one
 * before by number, -1 after the last. */
#define PARTICLE_POOL_VTABLE     0x00234DD0u
#define PARTICLES_ALLOCATE_VA    0x000F7F60u     /* thiscall on the array (count, alignment) */
enum { PARTICLE_ALIGNMENT = 0x40 };
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t unknown_0x30;
    int16_t  next;               /* +0x34  -1: none */
    int16_t  prev;               /* +0x36 */
} PooledParticle;
_Static_assert(sizeof(PooledParticle) == 0x38, "PooledParticle layout");
typedef struct {
    uint32_t vtable;
    uint32_t particles;          /* +0x04  PooledParticle[] */
    int32_t  count;              /* +0x08 */
    uint16_t capacity;           /* +0x0C */
    uint16_t first_free;         /* +0x0E */
} ParticlePool;
_Static_assert(offsetof(ParticlePool, first_free) == 0x0E, "ParticlePool layout");

static void particle_pool_construct(uint32_t pool_va, uint32_t count)
{
    ParticlePool *pool = GUEST(ParticlePool, pool_va);
    const uint32_t allocate[2] = { count, PARTICLE_ALIGNMENT };
    pool->vtable = PARTICLE_POOL_VTABLE;
    pool->particles = 0;
    pool->count = 0;
    pool->capacity = (uint16_t)count;
    pool->first_free = 0;
    guest_thiscall(PARTICLES_ALLOCATE_VA, pool_va + (uint32_t)offsetof(ParticlePool, particles), 2, allocate);
    PooledParticle *particle = GUEST(PooledParticle, pool->particles);
    for (int32_t i = 0; i < pool->count; i++) {
        particle[i].unknown_0x30 = 0;
        particle[i].prev = (int16_t)(i - 1);
        particle[i].next = (int16_t)(i + 1);
    }
    particle[pool->count - 1].next = -1;
}

/* thiscall (count); ret 4; eax = this. The array is new memory of any size: memory_writes_decline. */
void memory_glue_particle_pool_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, count = guest_arg(0);
    g_esp = entry - 12u;
    particle_pool_construct(self, count);
    g_eax = self;
    g_esp = entry;
    guest_return(4);
}


/* 0x00125CD0 (slot +0x24 of the run at 0x002372FC): the deleting destructor of the ragdolls' keeper. */
#define RAGDOLL_KEEPER_DESTROY_VA 0x00125A70u    /* thiscall () */

static uint32_t ragdoll_keeper_delete(uint32_t keeper, uint32_t flags)
{
    guest_thiscall(RAGDOLL_KEEPER_DESTROY_VA, keeper, 0, NULL);
    return memory_finish_delete(keeper, flags);
}

/* thiscall (flags); ret 4; eax = the keeper; one saved register */
void memory_glue_ragdoll_keeper_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    const uint32_t result = ragdoll_keeper_delete(self, flags);
    g_esp = entry;
    g_eax = result;
    guest_return(4);
}

/* 0x001258C0: a character does without its ragdoll again: it stands where the ragdoll was, the ragdoll leaves the
 * world, and goes on the list of those to be used again, or is deleted when there are enough of them. */
#define KEEPER_FIND_VA          0x00125460u      /* thiscall (character) -> KeptRagdoll *, or 0 */
#define RAGDOLL_PUT_OWNER_BACK_VA 0x00126190u    /* thiscall () */
#define RAGDOLL_LIST_FIND_VA    0x00125640u      /* thiscall (place *, ragdoll) */
#define RAGDOLL_LIST_APPEND_VA  0x00110360u      /* thiscall (place *, ragdoll) */
typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t in_use, waiting;    /* +0x04, +0x08  RagdollList * */
    uint8_t  unknown_0x0C[0x0C];
    int32_t  most_waiting;       /* +0x18 */
    int32_t  in_use_count;       /* +0x1C */
    int32_t  waiting_count;      /* +0x20 */
} RagdollKeeperCounts;
_Static_assert(offsetof(RagdollKeeperCounts, most_waiting) == 0x18, "RagdollKeeperCounts layout");
_Static_assert(offsetof(RagdollKeeperCounts, waiting_count) == 0x20, "RagdollKeeperCounts layout");
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t delete_object;      /* +0x08  (free it too) */
    uint8_t  unknown_0x0C[0x34];
    uint32_t set_in_world;       /* +0x40  (yes, not used) */
    uint8_t  unknown_0x44[0x24];
    uint32_t method_0x68;        /* +0x68  (0 when it goes) */
} KeptRagdollVtable;
_Static_assert(offsetof(KeptRagdollVtable, set_in_world) == 0x40, "KeptRagdollVtable layout");
_Static_assert(offsetof(KeptRagdollVtable, method_0x68) == 0x68, "KeptRagdollVtable layout");

static const KeptRagdollVtable *kept_ragdoll_vtable(uint32_t ragdoll) { return GUEST(const KeptRagdollVtable, GUEST_U32(ragdoll)); }

/* `place_va`: a word for a place in a list */
static void keeper_let_ragdoll_go(uint32_t keeper_va, uint32_t character, uint32_t place_va)
{
    static const uint32_t k_no[2] = { 0, 0 }, k_free_it = 1;
    RagdollKeeperCounts *keeper = GUEST(RagdollKeeperCounts, keeper_va);
    const uint32_t ragdoll = guest_thiscall(KEEPER_FIND_VA, keeper_va, 1, &character);
    const uint32_t find[2] = { place_va, ragdoll };
    if (!ragdoll)
        return;
    guest_thiscall(RAGDOLL_PUT_OWNER_BACK_VA, ragdoll, 0, NULL);
    guest_thiscall(kept_ragdoll_vtable(ragdoll)->method_0x68, ragdoll, 1, k_no);
    guest_thiscall(kept_ragdoll_vtable(ragdoll)->set_in_world, ragdoll, 2, k_no);
    guest_thiscall(RAGDOLL_LIST_FIND_VA, keeper->in_use, 2, find);
    const uint32_t place = GUEST_U32(place_va), one[2] = { place, place + (uint32_t)sizeof(uint32_t) };
    guest_thiscall(POOL_LIST_ERASE_VA, keeper->in_use, 2, one);
    keeper->in_use_count--;
    if (keeper->waiting_count >= keeper->most_waiting) {
        guest_thiscall(kept_ragdoll_vtable(ragdoll)->delete_object, ragdoll, 1, &k_free_it);
        return;
    }
    guest_thiscall(RAGDOLL_LIST_APPEND_VA, keeper->waiting, 2, find);
    keeper->waiting_count++;
}

/* thiscall (character); ret 4; no caller reads a result; three saved registers. The places go into the argument's
 * slot. The ragdoll's own methods: memory_writes_decline. */
void memory_glue_keeper_let_ragdoll_go(void)
{
    const uint32_t entry = g_esp, character = guest_arg(0);
    g_esp = entry - 0x0Cu;
    keeper_let_ragdoll_go(g_ecx, character, entry + 4u);
    g_esp = entry;
    guest_return(4);
}


/* 0x000FBA40: destroy four parts of one object, last first, each with five blocks and three growable arrays of its
 * own. Two of the blocks hold objects to destroy, their count in the word before them, and so does the first,
 * which its elements' own routine destroys and frees. */
#define THREE_ARRAYS_DESTROY_VA 0x000CC390u  /* thiscall (): three_arrays_destroy above */
#define BLOCK_OF_36_DELETE_VA  0x00011D50u   /* thiscall on the block (flags) */
#define ELEMENTS_DESTROY_VA    0x00011590u   /* stdcall (block, bytes of each, count, destructor) */
#define ELEMENT_80_DESTROY_VA  0x000CB700u
#define ELEMENT_12_DESTROY_VA  0x000115D0u
enum { DELETE_ALL_AND_FREE = 3, FOUR_PARTS = 4 };
typedef struct { uint32_t block, count; } CountedBlock;
typedef struct {
    CountedBlock elements36;     /* +0x00 */
    CountedBlock elements80;     /* +0x08 */
    CountedBlock elements12;     /* +0x10 */
    CountedBlock plain[2];       /* +0x18 */
    uint8_t      unknown_0x28[8];
    ThreeArrays  arrays;         /* +0x30 */
    uint8_t      unknown_0x54[0x1C];
} FivePartBlocks;
typedef struct { uint8_t unknown_0x00[0x1C]; FivePartBlocks part[FOUR_PARTS]; } FourPartOwner;       /* +0x1C */
_Static_assert(offsetof(FivePartBlocks, arrays) == 0x30, "FivePartBlocks layout");
_Static_assert(sizeof(FivePartBlocks) == 0x70, "FivePartBlocks layout");

static void counted_elements_free(uint32_t block, uint32_t element_size, uint32_t destroy_va)
{
    const uint32_t allocated = block - (uint32_t)sizeof(uint32_t);
    const uint32_t arguments[4] = { block, element_size, GUEST_U32(allocated), destroy_va };
    guest_call(ELEMENTS_DESTROY_VA, 0, 0, 4, arguments);
    game_free(allocated);
}

static void four_parts_destroy(uint32_t self)
{
    static const CountedBlock none = { 0, 0 };
    static const uint32_t flags = DELETE_ALL_AND_FREE;

    for (uint32_t i = FOUR_PARTS; i-- > 0;) {
        FivePartBlocks *p = &GUEST(FourPartOwner, self)->part[i];
        const uint32_t part_va = self + (uint32_t)offsetof(FourPartOwner, part) + i * (uint32_t)sizeof(FivePartBlocks);
        guest_thiscall(THREE_ARRAYS_DESTROY_VA, part_va + (uint32_t)offsetof(FivePartBlocks, arrays), 0, NULL);
        if (p->elements36.block)
            guest_thiscall(BLOCK_OF_36_DELETE_VA, p->elements36.block, 1, &flags);
        p->elements36 = none;
        if (p->elements80.block)
            counted_elements_free(p->elements80.block, 80, ELEMENT_80_DESTROY_VA);
        p->elements80 = none;
        if (p->elements12.block)
            counted_elements_free(p->elements12.block, 12, ELEMENT_12_DESTROY_VA);
        p->elements12 = none;
        for (uint32_t k = 2; k-- > 0;) {
            if (p->plain[k].block)
                game_free(p->plain[k].block);
            p->plain[k] = none;
        }
    }
}

/* thiscall; plain ret; four saved registers; neither caller reads a result. Elements of any number, each with
 * memory of its own: memory_writes_decline. */
void memory_glue_four_parts_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    four_parts_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* ---- the physics engine's bodies and groups: taking apart, changing kind, finding pairs ---- */

#define BODY_TOLD_DESTROYED_VA    0x000C3720u /* cdecl (body): body_tell_destroyed */
#define THING_DESTRUCT_VA         0x000BB290u /* thiscall (): what world_thing_construct made; not readable yet */
#define FITTED_BASE_DESTRUCT_VA   0x000C7D40u /* thiscall (); not readable yet */
#define PHANTOM_VTABLE            0x00231AE8u
#define BODY_DESTRUCT_HANDLER_VA  0x001AB205u
#define LISTS_DESTRUCT_HANDLER_VA 0x001AB9DEu
#define PHANTOM_DESTRUCT_HANDLER_VA 0x001ABA6Eu
typedef struct { uint32_t destroy; } PhysicsObjectVtable;                                /* +0x00  (1: free it too) */
static const uint32_t k_and_free = 1;

/* give a list's block back to the memory manager, unless the capacity's top bit says it is not the list's own */
static void physics_list_release(const WordVector *list, uint32_t element_bytes)
{
    const uint32_t capacity = list->capacity;
    if ((int32_t)capacity < 0)
        return;
    const uint32_t manager = GUEST_U32(VECTOR_MGR_VA), vtable = GUEST_U32(manager);
    const uint32_t args[3] = { list->block, (capacity & VECTOR_CAPACITY_MASK) * element_bytes, VECTOR_TAG };
    guest_call(GUEST(const MemoryManagerVtable, vtable)->release, manager, vtable, 3, args);
}

static void physics_object_end(uint32_t object)
{
    guest_thiscall(GUEST(const PhysicsObjectVtable, GUEST_U32(object))->destroy, object, 1, &k_and_free);
}

/* 0x000BB3F0: destroy a rigid body: whoever listens hears of it, what it shares at +0x54 loses a user, and its five
 * lists go, last to first. */
static void rigid_body_destruct(uint32_t self)
{
    ConstructedBody *body = GUEST(ConstructedBody, self);
    body->thing.vtable = RIGID_BODY_VTABLE;
    guest_call(BODY_TOLD_DESTROYED_VA, 0, 0, 1, &self);
    const uint32_t shared = body->field_0x54;
    if (shared && --GUEST(CountedPhysicsObject, shared)->uses == 0)
        physics_object_end(shared);
    for (int i = 4; i-- != 0;)
        physics_list_release(&body->lists_0x70[i], (uint32_t)sizeof(uint32_t));
    physics_list_release(&body->contact_listeners, (uint32_t)sizeof(uint32_t));
    guest_thiscall(THING_DESTRUCT_VA, self, 0, NULL);
}

/* 0x000C6B60: destroy the object the vtable 0x00230C9C is put back on afterwards (0x000C6C20): its three lists, of 28, 32
 * and 1 bytes an element, and then what it is built on. */
typedef struct {
    uint8_t    unknown_0x00[0x20];
    WordVector bytes;            /* +0x20 */
    uint8_t    unknown_0x2C[8];
    WordVector rows_32;          /* +0x34 */
    uint8_t    unknown_0x40[0x50];
    WordVector rows_28;          /* +0x90 */
} ThreeListObject;
_Static_assert(offsetof(ThreeListObject, rows_32) == 0x34 && offsetof(ThreeListObject, rows_28) == 0x90, "ThreeListObject layout");

static void three_list_object_destruct(uint32_t self)
{
    const ThreeListObject *object = GUEST(const ThreeListObject, self);
    physics_list_release(&object->rows_28, 28);
    physics_list_release(&object->rows_32, 32);
    physics_list_release(&object->bytes, 1);
    guest_thiscall(FITTED_BASE_DESTRUCT_VA, self, 0, NULL);
}

/* 0x000C70F0: destroy a phantom: its listeners hear of it, last to first, and its two lists go. */
typedef struct { uint32_t destroyed; } PhantomListenerVtable;                             /* +0x00  (phantom) */
typedef struct {
    uint32_t   vtable;
    uint8_t    unknown_0x04[0x38];
    WordVector overlaps;         /* +0x3C */
    WordVector listeners;        /* +0x48  some may be 0 */
} DyingPhantom;
_Static_assert(offsetof(DyingPhantom, overlaps) == 0x3C && offsetof(DyingPhantom, listeners) == 0x48, "DyingPhantom layout");

static void phantom_destruct(uint32_t self)
{
    DyingPhantom *phantom = GUEST(DyingPhantom, self);
    phantom->vtable = PHANTOM_VTABLE;
    for (int32_t i = (int32_t)phantom->listeners.count - 1; i >= 0; i--) {
        const uint32_t listener = GUEST(const uint32_t, phantom->listeners.block)[i];
        if (listener)
            guest_thiscall(GUEST(const PhantomListenerVtable, GUEST_U32(listener))->destroyed, listener, 1, &self);
    }
    physics_list_release(&phantom->listeners, (uint32_t)sizeof(uint32_t));
    physics_list_release(&phantom->overlaps, (uint32_t)sizeof(uint32_t));
    guest_thiscall(THING_DESTRUCT_VA, self, 0, NULL);
}

/* All three: thiscall; plain ret; an exception record, the object and two saved registers, as the scratch arrays'; no
 * caller reads a result. Listeners and any number of blocks: memory_writes_decline. */
void memory_glue_rigid_body_destruct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = BODY_DESTRUCT_HANDLER_VA;
    rigid_body_destruct(self);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

void memory_glue_three_list_object_destruct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = LISTS_DESTRUCT_HANDLER_VA;
    three_list_object_destruct(self);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

void memory_glue_phantom_destruct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = PHANTOM_DESTRUCT_HANDLER_VA;
    phantom_destruct(self);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}

/* A body's motion as these see it. Its virtual functions: which kind it is, its inertia, its two velocities, giving its
 * state to another motion, and the motion a held body keeps for when it is let go. */
typedef struct {
    uint32_t destroy;            /* +0x00  (1: free it too) */
    uint8_t  unknown_0x04[0x14];
    uint32_t kind;               /* +0x18  () */
    uint8_t  unknown_0x1C[8];
    uint32_t inertia;            /* +0x24  (matrix out) */
    uint8_t  unknown_0x28[0x28];
    uint32_t set_velocity;       /* +0x50  (vector) */
    uint32_t set_spin;           /* +0x54  (vector) */
    uint8_t  unknown_0x58[0x20];
    uint32_t give_state;         /* +0x78  (motion) */
    uint32_t keep;               /* +0x7C  (motion, or 0) */
} MotionVtable;
_Static_assert(offsetof(MotionVtable, kind) == 0x18 && offsetof(MotionVtable, inertia) == 0x24, "MotionVtable layout");
_Static_assert(offsetof(MotionVtable, set_velocity) == 0x50 && offsetof(MotionVtable, give_state) == 0x78, "MotionVtable layout");
_Static_assert(offsetof(MotionVtable, keep) == 0x7C, "MotionVtable layout");
typedef struct { float lane[4]; } MotionVec4;
typedef struct {
    uint32_t   vtable;           /* +0x00  MotionVtable * */
    uint8_t    unknown_0x04[0x10];
    uint32_t   damping, spin_damping;       /* +0x14, +0x18  floats, moved as they are */
    uint8_t    unknown_0x1C[4];
    MotionVec4 centre_of_mass;   /* +0x20 */
    MotionVec4 rotation;         /* +0x30 */
    uint8_t    unknown_0x40[0x20];
    MotionVec4 transform[5];     /* +0x60 */
    MotionVec4 position;         /* +0xB0 */
    uint32_t   kept;             /* +0xC0  the motion a held body keeps */
} PhysicsMotion;
_Static_assert(offsetof(PhysicsMotion, damping) == 0x14 && offsetof(PhysicsMotion, transform) == 0x60, "PhysicsMotion layout");
_Static_assert(offsetof(PhysicsMotion, position) == 0xB0 && offsetof(PhysicsMotion, kept) == 0xC0, "PhysicsMotion layout");
enum { MOTION_KIND_1 = 1, MOTION_KIND_HELD = 6, MOTION_KIND_FIXED = 7 };
#define MOTION_MAKE_VA        0x000BA4F0u    /* registers ecx rotation, edi position; cdecl (kind, mass, inertia, centre of mass) */
#define MOTION_KEPT_VA        0x000BB700u    /* thiscall () -> the word at +0xC0: field_0xc0 */
#define MOTION_MASS_VA        0x00015590u    /* thiscall () -> ST0: 1 over the word at +0x2C, or 0 */
#define MOTION_FIXED_VA       0x000C21C0u    /* these two: thiscall (position, rotation) */
#define MOTION_HELD_VA        0x000C0CB0u
enum { MOTION_BYTES = 0xD0, NO_ISLAND = 0 };

static const MotionVtable *motion_vtable(uint32_t motion) { return GUEST(const MotionVtable, GUEST_U32(motion)); }

static uint32_t motion_make(uint32_t kind, uint32_t mass, uint32_t inertia_va, uint32_t centre_va, uint32_t position_va, uint32_t rotation_va)
{
    const uint32_t args[4] = { kind, mass, inertia_va, centre_va };
    return guest_call_edi(MOTION_MAKE_VA, rotation_va, position_va, 4, args);
}

/* the motion of a body that nothing moves: a fixed one, or one that is only held */
static uint32_t motion_make_still(uint32_t construct_va, uint32_t position_va, uint32_t rotation_va)
{
    static const uint32_t room[2] = { MOTION_BYTES, PHYSICS_OBJECT_TAG };
    const uint32_t manager = GUEST_U32(VECTOR_MGR_VA), place[2] = { position_va, rotation_va };
    const uint32_t memory = guest_thiscall(GUEST(const ScratchManagerVtable, GUEST_U32(manager))->allocate, manager, 2, room);
    GUEST(CountedPhysicsObject, memory)->bytes = MOTION_BYTES;
    return guest_thiscall(construct_va, memory, 2, place);
}

/* 0x000BA750: construct a rigid body from its full description: its motion, of the kind asked for, velocities, damping,
 * how it is watched for passing through others, friction and restitution. */
#define BODY_MADE_VTABLE       0x002314DCu
#define BODY_MADE_HANDLER_VA   0x001AB143u
#define BODY_CONSTRUCT_VA      0x000BB350u   /* thiscall (description): rigid_body_construct */
#define BODY_AWAKE_VA          0x000BAF50u   /* thiscall (where the byte goes) -> that address: attached_byte_29 */
#define BODY_ACTIVATE_VA       0x000BAF70u   /* thiscall (): body_activate */
#define BODY_QUALITY_VA        0x000BA240u   /* thiscall (quality); not readable yet */
#define BODY_RADIUS_VA         0x000BA340u   /* thiscall (): body_radius_update */
typedef struct {
    uint8_t    unknown_0x00[0x20];
    MotionVec4 position, rotation, velocity, spin;   /* +0x20 */
    MotionVec4 inertia[3];       /* +0x60 */
    MotionVec4 centre_of_mass;   /* +0x90 */
    uint32_t   mass;             /* +0xA0  this and the next: floats, moved as they are */
    uint32_t   damping, spin_damping;       /* +0xA4 */
    uint32_t   friction, restitution;       /* +0xAC */
    int8_t     motion_kind;      /* +0xB4 */
    int8_t     quality;          /* +0xB5 */
} FullBodyDescription;
_Static_assert(offsetof(FullBodyDescription, inertia) == 0x60 && offsetof(FullBodyDescription, mass) == 0xA0, "FullBodyDescription layout");
_Static_assert(offsetof(FullBodyDescription, motion_kind) == 0xB4, "FullBodyDescription layout");
#define DESCRIBED(description_va, field) ((description_va) + (uint32_t)offsetof(FullBodyDescription, field))

/* `awake_va`: where the answer goes */
static void new_body_activate(uint32_t self, uint32_t awake_va)
{
    const uint32_t answer = guest_thiscall(BODY_AWAKE_VA, self, 1, &awake_va);
    if (!*GUEST(const uint8_t, answer) && GUEST(const ConstructedBody, self)->island)
        guest_thiscall(BODY_ACTIVATE_VA, self, 0, NULL);
}

static void new_body_move(uint32_t self, uint32_t description_va, uint32_t awake_va)
{
    ConstructedBody *body = GUEST(ConstructedBody, self);
    const FullBodyDescription *from = GUEST(const FullBodyDescription, description_va);
    const uint32_t velocity = DESCRIBED(description_va, velocity), spin = DESCRIBED(description_va, spin);
    const uint32_t quality = (uint32_t)(int32_t)from->quality;
    body->motion = motion_make((uint32_t)(int32_t)from->motion_kind, from->mass, DESCRIBED(description_va, inertia),
                               DESCRIBED(description_va, centre_of_mass), DESCRIBED(description_va, position),
                               DESCRIBED(description_va, rotation));
    new_body_activate(self, awake_va);
    guest_thiscall(motion_vtable(body->motion)->set_velocity, body->motion, 1, &velocity);
    new_body_activate(self, awake_va);
    guest_thiscall(motion_vtable(body->motion)->set_spin, body->motion, 1, &spin);
    GUEST(PhysicsMotion, body->motion)->damping = from->damping;
    GUEST(PhysicsMotion, body->motion)->spin_damping = from->spin_damping;
    body->thing.field_0x14[0] = body->motion + (uint32_t)offsetof(PhysicsMotion, transform);
    guest_thiscall(BODY_QUALITY_VA, self, 1, &quality);
    if (body->thing.shape)
        guest_thiscall(BODY_RADIUS_VA, self, 0, NULL);
}

static void body_construct_full(uint32_t self, uint32_t description_va, uint32_t slot_va)
{
    ConstructedBody *body = GUEST(ConstructedBody, self);
    const FullBodyDescription *from = GUEST(const FullBodyDescription, description_va);
    guest_thiscall(BODY_CONSTRUCT_VA, self, 1, &description_va);
    body->thing.vtable = BODY_MADE_VTABLE;
    if (from->motion_kind == MOTION_KIND_FIXED) {
        body->fixed = 1;
        body->motion = motion_make_still(MOTION_FIXED_VA, DESCRIBED(description_va, position), DESCRIBED(description_va, rotation));
        GUEST_U32(slot_va) = body->motion;   /* the original parks the block here */
        body->thing.field_0x14[0] = body->motion + (uint32_t)offsetof(PhysicsMotion, transform);
    } else {
        new_body_move(self, description_va, slot_va);
    }
    memcpy(&body->field_0x4C, &from->friction, sizeof body->field_0x4C);
    memcpy(&body->field_0x50, &from->restitution, sizeof body->field_0x50);
}

/* thiscall (description); ret 4; an exception record, the object and three saved registers; the argument's slot is used for
 * other things; eax = the object. Memory, and virtual functions of the motion: memory_writes_decline. */
void memory_glue_body_construct_full(void)
{
    const uint32_t entry = g_esp, self = g_ecx, description = guest_arg(0), chain = glue_scratch_frame_enter(entry, self);
    GUEST_U32(entry - 0x08u) = BODY_MADE_HANDLER_VA;
    g_esp = entry - 0x1Cu;
    body_construct_full(self, description, entry + 4u);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}


/* the exception record of a routine whose locals' addresses matter: state, handler and chain below `top` */
static uint32_t glue_physics_frame_enter(uint32_t top, uint32_t handler, uint32_t frame_bytes)
{
    const uint32_t chain = GUEST_U32(g_fs_base);
    GUEST_U32(top - 0x04u) = 0;
    GUEST_U32(top - 0x08u) = handler;
    GUEST_U32(top - 0x0Cu) = chain;
    GUEST_U32(g_fs_base) = top - 0x0Cu;
    g_esp = top - frame_bytes;
    return chain;
}

/* 0x000BAB10: change what kind of motion a body has. A body that is held or fixed keeps the motion it had for later; one
 * that never moved cannot start to. In a world a body that comes from or goes to the fixed ones changes groups; its
 * constraints wait in a list meanwhile. */
#define BODY_KIND_HANDLER_VA    0x001AB18Eu
#define SCRATCH4_CONSTRUCT_VA   0x000BA9E0u  /* thiscall (room): scratch4_array_construct */
#define SCRATCH4_DESTROY_VA     0x000BAA70u  /* thiscall (): scratch4_array_destroy */
#define WORLD_UNFIX_BEGIN_VA    0x000BED70u  /* these four: thiscall on the world; none is readable yet. (body, list) */
#define WORLD_FIX_BEGIN_VA      0x000BEB90u  /* (body) */
#define WORLD_UNFIX_END_VA      0x000BE5E0u  /* (body, list) */
#define WORLD_FIX_END_VA        0x000BE5A0u  /* (body) */
enum { KIND_WAITING_ROOM = 16 };
typedef struct {                 /* the original's locals from its frame's bottom on */
    uint8_t      registers[0x2C];
    ScratchArray waiting;        /* +0x2C */
    MotionVec4   inertia[3];     /* +0x40 */
} BodyKindFrame;
_Static_assert(offsetof(BodyKindFrame, waiting) == 0x2C && offsetof(BodyKindFrame, inertia) == 0x40, "BodyKindFrame layout");
typedef struct { uint8_t unknown_0x00[8]; uint32_t world; } BodyInWorld;                  /* +0x08 */

static bool motion_kind_moves(uint32_t kind) { return kind != MOTION_KIND_FIXED && kind != MOTION_KIND_HELD; }
static uint32_t motion_kind(uint32_t motion) { return guest_thiscall(motion_vtable(motion)->kind, motion, 0, NULL); }
static uint32_t motion_kept(uint32_t motion) { return guest_thiscall(MOTION_KEPT_VA, motion, 0, NULL); }
static void motion_give_state(uint32_t motion, uint32_t to) { guest_thiscall(motion_vtable(motion)->give_state, motion, 1, &to); }
static void motion_keep(uint32_t motion, uint32_t kept) { guest_thiscall(motion_vtable(motion)->keep, motion, 1, &kept); }

/* a motion of another kind for the same mass, inertia and place */
static uint32_t motion_make_like(uint32_t motion_va, uint32_t kind, uint32_t inertia_va)
{
    guest_thiscall(motion_vtable(motion_va)->inertia, motion_va, 1, &inertia_va);
    guest_thiscall(MOTION_MASS_VA, motion_va, 0, NULL);
    const union { float f; uint32_t bits; } mass = { (float)guest_pop_st0() };
    return motion_make(kind, mass.bits, inertia_va, motion_va + (uint32_t)offsetof(PhysicsMotion, centre_of_mass),
                       motion_va + (uint32_t)offsetof(PhysicsMotion, position), motion_va + (uint32_t)offsetof(PhysicsMotion, rotation));
}

/* the body's motion becomes the new one, with the old one's damping */
static void body_motion_replace(ConstructedBody *body, uint32_t old, uint32_t made)
{
    GUEST(PhysicsMotion, made)->damping = GUEST(const PhysicsMotion, old)->damping;
    GUEST(PhysicsMotion, made)->spin_damping = GUEST(const PhysicsMotion, old)->spin_damping;
    body->motion = made;
    physics_object_end(old);
}

static void body_moves_otherwise(ConstructedBody *body, uint32_t kind, uint32_t inertia_va)
{
    const uint32_t old = body->motion, made = motion_make_like(old, kind, inertia_va);
    motion_give_state(old, made);
    body_motion_replace(body, old, made);
}

/* back to the motion it kept, or to one of the kind asked for made like that */
static void body_starts_to_move(ConstructedBody *body, uint32_t kind, uint32_t inertia_va)
{
    const uint32_t still = body->motion;
    body->motion = motion_kept(still);
    if (motion_kind(body->motion) != kind && kind != MOTION_KIND_1) {
        const uint32_t old = body->motion;
        body_motion_replace(body, old, motion_make_like(old, kind, inertia_va));
    }
    motion_give_state(still, body->motion);
    motion_keep(still, 0);
    physics_object_end(still);
}

static void body_stops_moving(ConstructedBody *body, uint32_t kind, bool moved)
{
    const uint32_t old = body->motion;
    const uint32_t still = motion_make_still(kind == MOTION_KIND_FIXED ? MOTION_FIXED_VA : MOTION_HELD_VA,
                                             old + (uint32_t)offsetof(PhysicsMotion, position),
                                             old + (uint32_t)offsetof(PhysicsMotion, rotation));
    if (moved) {
        motion_keep(still, old);
        body->motion = still;
        return;
    }
    if (motion_kept(old)) {
        motion_give_state(old, motion_kept(old));
        motion_keep(still, motion_kept(old));
    }
    body->motion = still;
    physics_object_end(old);
}

static void body_motion_change(ConstructedBody *body, uint32_t kind, bool moved, uint32_t inertia_va)
{
    if (!motion_kind_moves(kind))
        body_stops_moving(body, kind, moved);
    else if (!moved)
        body_starts_to_move(body, kind, inertia_va);
    else if (kind != MOTION_KIND_1)
        body_moves_otherwise(body, kind, inertia_va);
}

static void body_motion_kind_set(uint32_t self, uint32_t kind, uint32_t frame_va)
{
    static const uint32_t room = KIND_WAITING_ROOM;
    ConstructedBody *body = GUEST(ConstructedBody, self);
    const uint32_t waiting = frame_va + (uint32_t)offsetof(BodyKindFrame, waiting), with_list[2] = { self, waiting };
    const uint32_t before = motion_kind(body->motion);
    const bool moved = motion_kind_moves(before);
    if (before == kind || (motion_kind_moves(kind) && !moved && !motion_kept(body->motion)))
        return;
    const uint32_t world = GUEST(const BodyInWorld, self)->world;
    guest_thiscall(SCRATCH4_CONSTRUCT_VA, waiting, 1, &room);
    if (world && before == MOTION_KIND_FIXED)
        guest_thiscall(WORLD_UNFIX_BEGIN_VA, world, 2, with_list);
    if (world && kind == MOTION_KIND_FIXED)
        guest_thiscall(WORLD_FIX_BEGIN_VA, world, 1, &self);
    body_motion_change(body, kind, moved, frame_va + (uint32_t)offsetof(BodyKindFrame, inertia));
    body->thing.field_0x14[0] = body->motion + (uint32_t)offsetof(PhysicsMotion, transform);
    body->fixed = kind == MOTION_KIND_FIXED;
    if (world && before == MOTION_KIND_FIXED)
        guest_thiscall(WORLD_UNFIX_END_VA, world, 2, with_list);
    if (world && kind == MOTION_KIND_FIXED)
        guest_thiscall(WORLD_FIX_END_VA, world, 1, &self);
    guest_thiscall(SCRATCH4_DESTROY_VA, waiting, 0, NULL);
}

/* thiscall (kind); ret 4; a frame aligned to 16 of 0x80 bytes with an exception record at its top; no caller reads a
 * result. The world's groups change: memory_writes_decline. */
void memory_glue_body_motion_kind_set(void)
{
    const uint32_t entry = g_esp, self = g_ecx, kind = guest_arg(0), top = (entry - 4u) & ~0xFu;
    GUEST_U32(entry - 4u) = g_ebp;
    const uint32_t chain = glue_physics_frame_enter(top, BODY_KIND_HANDLER_VA, 0x80u);
    body_motion_kind_set(self, kind, top - 0x80u);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(4);
}

/* 0x000BD2C0 and 0x000BD480: a body comes into the world's search for what is near what, or leaves it. The pairs that begin
 * or end go to the body's group; those of a fixed body, which has none, go to the groups of the bodies it is paired with,
 * collected by a collector (above) that stands in for the usual hearer of pairs meanwhile. The original then looks whether a
 * list without a capacity is to be given one, which its test never finds (left out). */
#define SEARCH_ENTER_HANDLER_VA   0x001AB380u
#define SEARCH_LEAVE_HANDLER_VA   0x001AB3A0u
#define SCRATCH8_CONSTRUCT_VA     0x000BCA80u /* thiscall (room): scratch_array_construct */
#define SCRATCH8_DESTROY_VA       0x000BCB10u /* thiscall (): scratch_array_destroy */
#define PAIR_COLLECTOR_VTABLE     0x002316B4u
#define PAIR_COLLECTOR_DESTROY_VA 0x000BCFC0u /* thiscall (): pair_collector_destroy */
#define PAIRS_HAND_OUT_VA         0x001436C0u /* thiscall on the hearers (new, count, ended, count, filter); not readable yet */
#define GROUP_TAKE_PAIRS_VA       0x000C4D50u /* thiscall on a group (new, count, ended, count); not readable yet */
#define SEARCH_MARGIN_HALF_VA     0x00225C3Cu /* 0.5f */
enum { COLLECTOR_GROUPS_INSIDE = 4 };
typedef struct { PairGroupCollector collector; uint32_t inside[COLLECTOR_GROUPS_INSIDE]; } LocalPairCollector;
_Static_assert(offsetof(LocalPairCollector, inside) == 0x14, "LocalPairCollector layout");
typedef struct { float min[4], max[4]; } SearchBox;
typedef struct {                 /* the search for what is near what */
    uint32_t unknown_0x00;
    uint32_t enter;              /* +0x04  (handle, box, pairs out) */
    uint32_t unknown_0x08;
    uint32_t leave;              /* +0x0C  (handle, pairs out) */
    uint32_t unknown_0x10;
    uint32_t move_all;           /* +0x14  (handles, boxes, count, new pairs out, ended pairs out) */
} SearchVtable;
_Static_assert(offsetof(SearchVtable, leave) == 0x0C && offsetof(SearchVtable, move_all) == 0x14, "SearchVtable layout");
typedef struct { uint8_t unknown_0x00[8]; float margin; } SearchSettings;                 /* +0x08 */
typedef struct { uint8_t unknown_0x00[8]; uint32_t filter[1]; } PairFilterOwner;          /* +0x08 */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t hearer;             /* +0x24  who hears of the pairs */
    uint8_t  unknown_0x28[0xD8];
    uint32_t usual[1];           /* +0x100  where the usual one starts */
} PairHearers;
_Static_assert(offsetof(PairHearers, usual) == 0x100, "PairHearers layout");
typedef struct {
    uint8_t  unknown_0x000[0xC4];
    uint32_t search;             /* +0x0C4 */
    uint32_t unknown_0x0C8;
    uint32_t settings;           /* +0x0CC  SearchSettings * */
    uint32_t filter_owner;       /* +0x0D0  PairFilterOwner *, or 0 */
    uint8_t  unknown_0x0D4[0x64];
    uint32_t hearers;            /* +0x138  PairHearers * */
    uint8_t  unknown_0x13C[0xF8];
    uint32_t body_pair_room;     /* +0x234 */
    uint32_t group_pair_room;    /* +0x238 */
} SearchedWorld;
_Static_assert(offsetof(SearchedWorld, search) == 0xC4 && offsetof(SearchedWorld, settings) == 0xCC, "SearchedWorld layout");
_Static_assert(offsetof(SearchedWorld, hearers) == 0x138 && offsetof(SearchedWorld, body_pair_room) == 0x234, "SearchedWorld layout");
typedef struct {                 /* the part of a body or phantom at +0x0C, by which the search knows it */
    uint32_t shape;              /* +0x00  or 0 */
    uint32_t unknown_0x04;
    uint32_t transform;          /* +0x08 */
    uint32_t unknown_0x0C;
    uint32_t handle[1];          /* +0x10  where its handle starts */
} SearchedPart;
_Static_assert(offsetof(SearchedPart, transform) == 8 && offsetof(SearchedPart, handle) == WORLD_LINK_OFFSET, "SearchedPart layout");
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t place[1]; } SearchedTransform;     /* +0x20  what a shape's box is asked with */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t box; } SearchedShapeVtable;         /* +0x18  (place, margin, box out) */
_Static_assert(offsetof(SearchedShapeVtable, box) == 0x18, "SearchedShapeVtable layout");
typedef struct { uint8_t unknown_0x00[0x80]; WordVector begun, ended; } PairedGroup;      /* +0x80, +0x8C  the pairs that wait */
_Static_assert(offsetof(PairedGroup, ended) == 0x8C, "PairedGroup layout");
_Static_assert(offsetof(ConstructedBody, thing.shape) == 0x0C, "ConstructedBody's SearchedPart");
typedef struct { uint32_t pairs, box, collector; } SearchRoom;      /* the original's locals */
typedef enum { PAIRS_BEGIN, PAIRS_END } PairNews;

static uint32_t searched_handle(uint32_t part) { return part ? part + (uint32_t)offsetof(SearchedPart, handle) : 0; }

static void searched_box(uint32_t part_va, uint32_t margin_bits, uint32_t box_va)
{
    const SearchedPart *part = GUEST(const SearchedPart, part_va);
    const uint32_t ask[3] = { part->transform + (uint32_t)offsetof(SearchedTransform, place), margin_bits, box_va };
    guest_thiscall(GUEST(const SearchedShapeVtable, GUEST_U32(part->shape))->box, part->shape, 3, ask);
}

static uint32_t search_half_margin(const SearchedWorld *world)
{
    const union { float f; uint32_t bits; } margin = {
        (float)x87_mul(GUEST(const SearchSettings, world->settings)->margin, *GUEST(const float, SEARCH_MARGIN_HALF_VA)) };
    return margin.bits;
}

static void group_take_pairs(uint32_t group, uint32_t pairs, uint32_t count, PairNews news)
{
    const uint32_t begin[4] = { pairs, count, 0, 0 }, end[4] = { 0, 0, pairs, count };
    guest_thiscall(GROUP_TAKE_PAIRS_VA, group, 4, news == PAIRS_BEGIN ? begin : end);
}

static void fixed_body_pairs(const SearchedWorld *world, uint32_t part, const ScratchArray *pairs, uint32_t collector_va, PairNews news)
{
    LocalPairCollector *local = GUEST(LocalPairCollector, collector_va);
    local->collector.vtable = PAIR_COLLECTOR_VTABLE;
    local->collector.own = part;
    local->collector.groups = (WordVector){ collector_va + (uint32_t)offsetof(LocalPairCollector, inside), 0,
                                            SCRATCH_BORROWED | COLLECTOR_GROUPS_INSIDE };
    GUEST(PairHearers, world->hearers)->hearer = collector_va;
    const uint32_t filter = world->filter_owner ? world->filter_owner + (uint32_t)offsetof(PairFilterOwner, filter) : 0;
    const uint32_t begin[5] = { pairs->data, pairs->count, 0, 0, filter }, end[5] = { 0, 0, pairs->data, pairs->count, filter };
    guest_thiscall(PAIRS_HAND_OUT_VA, world->hearers, 5, news == PAIRS_BEGIN ? begin : end);
    GUEST(PairHearers, world->hearers)->hearer = world->hearers + (uint32_t)offsetof(PairHearers, usual);
    for (int32_t i = 0; i < (int32_t)local->collector.groups.count; i++) {
        const uint32_t group = GUEST(const uint32_t, local->collector.groups.block)[i];
        WordVector *waiting = news == PAIRS_BEGIN ? &GUEST(PairedGroup, group)->begun : &GUEST(PairedGroup, group)->ended;
        group_take_pairs(group, waiting->block, waiting->count, news);
        waiting->count = 0;
    }
    guest_thiscall(PAIR_COLLECTOR_DESTROY_VA, collector_va, 0, NULL);
}

static void body_pairs_deal(const SearchedWorld *world, uint32_t body_va, SearchRoom room, PairNews news)
{
    const ConstructedBody *body = GUEST(const ConstructedBody, body_va);
    const ScratchArray *pairs = GUEST(const ScratchArray, room.pairs);
    if ((int32_t)pairs->count <= 0)
        return;
    if (body->fixed)
        fixed_body_pairs(world, body_va + (uint32_t)offsetof(ConstructedBody, thing.shape), pairs, room.collector, news);
    else
        group_take_pairs(body->island, pairs->data, pairs->count, news);
}

static void world_search_enter(const SearchedWorld *world, uint32_t body_va, SearchRoom room)
{
    const uint32_t part = body_va + (uint32_t)offsetof(ConstructedBody, thing.shape);
    const uint32_t enter[3] = { part + (uint32_t)offsetof(SearchedPart, handle), room.box, room.pairs };
    if (!GUEST(const SearchedPart, part)->shape)
        return;
    guest_thiscall(SCRATCH8_CONSTRUCT_VA, room.pairs, 1, &world->body_pair_room);
    searched_box(part, search_half_margin(world), room.box);
    guest_thiscall(GUEST(const SearchVtable, GUEST_U32(world->search))->enter, world->search, 3, enter);
    body_pairs_deal(world, body_va, room, PAIRS_BEGIN);
    guest_thiscall(SCRATCH8_DESTROY_VA, room.pairs, 0, NULL);
}

static void world_search_leave(const SearchedWorld *world, uint32_t body_va, SearchRoom room)
{
    const uint32_t part = body_va + (uint32_t)offsetof(ConstructedBody, thing.shape);
    const uint32_t leave[2] = { part + (uint32_t)offsetof(SearchedPart, handle), room.pairs };
    guest_thiscall(SCRATCH8_CONSTRUCT_VA, room.pairs, 1, &world->body_pair_room);
    if (GUEST(const SearchedPart, part)->shape) {
        guest_thiscall(GUEST(const SearchVtable, GUEST_U32(world->search))->leave, world->search, 2, leave);
        body_pairs_deal(world, body_va, room, PAIRS_END);
    }
    guest_thiscall(SCRATCH8_DESTROY_VA, room.pairs, 0, NULL);
}

/* thiscall (body); ret 4; a frame aligned to 16 of 0x80 bytes with an exception record at its top; no caller reads a result.
 * Both: pairs reach any group: memory_writes_decline. */
void memory_glue_world_search_enter(void)
{
    const uint32_t entry = g_esp, world = g_ecx, body = guest_arg(0), top = (entry - 4u) & ~0xFu, frame = top - 0x80u;
    GUEST_U32(entry - 4u) = g_ebp;
    const uint32_t chain = glue_physics_frame_enter(top, SEARCH_ENTER_HANDLER_VA, 0x80u);
    world_search_enter(GUEST(const SearchedWorld, world), body, (SearchRoom){ frame + 0x0Cu, frame + 0x20u, frame + 0x4Cu });
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(4);
}

/* the same without the alignment, and 0x54 bytes */
void memory_glue_world_search_leave(void)
{
    const uint32_t entry = g_esp, world = g_ecx, body = guest_arg(0), frame = entry - 0x54u;
    const uint32_t chain = glue_physics_frame_enter(entry, SEARCH_LEAVE_HANDLER_VA, 0x54u);
    world_search_leave(GUEST(const SearchedWorld, world), body, (SearchRoom){ frame + 0x10u, 0, frame + 0x24u });
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(4);
}

/* 0x000BE910: the pairs of bodies noted while the world was stepping, whose groups are to become one: do it now. */
#define GROUPS_JOIN_VA 0x000BE260u           /* thiscall on the world (group, group); not readable yet */
typedef struct { uint32_t body[2]; } BodyPair;
typedef struct { uint8_t unknown_0x00[0x20]; WordVector joining; } JoiningWorld;          /* +0x20  BodyPair[] */
_Static_assert(offsetof(JoiningWorld, joining) == 0x20, "JoiningWorld layout");

static void world_groups_join(uint32_t world_va)
{
    JoiningWorld *world = GUEST(JoiningWorld, world_va);
    for (int32_t i = 0; i < (int32_t)world->joining.count; i++) {
        const BodyPair *pair = &GUEST(const BodyPair, world->joining.block)[i];
        const uint32_t groups[2] = { GUEST(const ConstructedBody, pair->body[0])->island,
                                     GUEST(const ConstructedBody, pair->body[1])->island };
        if (groups[0] != groups[1])
            guest_thiscall(GROUPS_JOIN_VA, world_va, 2, groups);
    }
    world->joining.count = 0;
}

/* thiscall; plain ret; two saved registers; no caller reads a result: memory_writes_decline */
void memory_glue_world_groups_join(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    world_groups_join(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000C4430: one step of a group of bodies: its actions act; then its bodies move, by themselves or, when constraints hold
 * them together, through the solver. */
#define GROUP_SOLVE_VA 0x000C74A0u           /* cdecl, nine arguments; not readable yet */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t act; } ActionVtable;               /* +0x14  (step) */
_Static_assert(offsetof(ActionVtable, act) == 0x14, "ActionVtable layout");
typedef struct { uint32_t destroy, move, push; } MotionStepVtable;                        /* +0x04 (step), +0x08 (step, gravity) */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t step[4];            /* +0x10 */
    uint32_t solver[12];         /* +0x20 */
    uint32_t solver_more[1];     /* +0x50 */
} GroupStepInput;
_Static_assert(offsetof(GroupStepInput, solver) == 0x20 && offsetof(GroupStepInput, solver_more) == 0x50, "GroupStepInput layout");
typedef struct { uint8_t unknown_0x00[0xE0]; uint32_t gravity[4]; } GravityWorld;         /* +0xE0 */
_Static_assert(offsetof(GravityWorld, gravity) == 0xE0, "GravityWorld layout");
typedef struct {
    uint8_t    unknown_0x00[0x20];
    uint32_t   world;            /* +0x20 */
    uint8_t    unknown_0x24[0x0C];
    uint8_t    pairs_are_new;    /* +0x30 */
    uint8_t    unknown_0x31[0x0B];
    WordVector bodies;           /* +0x3C  ConstructedBody *[] */
    uint32_t   unknown_0x48;
    WordVector actions;          /* +0x4C */
    WordVector constraints;      /* +0x58 */
    uint8_t    unknown_0x64[0x10];
    WordVector waiting_pairs;    /* +0x74  VectorPair[] */
} SteppedGroup;
_Static_assert(offsetof(SteppedGroup, pairs_are_new) == 0x30 && offsetof(SteppedGroup, bodies) == 0x3C, "SteppedGroup layout");
_Static_assert(offsetof(SteppedGroup, actions) == 0x4C && offsetof(SteppedGroup, constraints) == 0x58, "SteppedGroup layout");
_Static_assert(offsetof(SteppedGroup, waiting_pairs) == 0x74, "SteppedGroup layout");

static void group_step(uint32_t group_va, uint32_t input_va)
{
    const SteppedGroup *group = GUEST(const SteppedGroup, group_va);
    const uint32_t step = input_va + (uint32_t)offsetof(GroupStepInput, step);
    const uint32_t end = group->actions.block + group->actions.count * (uint32_t)sizeof(uint32_t);
    for (uint32_t at = group->actions.block; at != end; at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t action = GUEST_U32(at);
        guest_thiscall(GUEST(const ActionVtable, GUEST_U32(action))->act, action, 1, &step);
    }
    if (group->constraints.count) {
        const uint32_t solve[9] = { step, input_va + (uint32_t)offsetof(GroupStepInput, solver),
                                    input_va + (uint32_t)offsetof(GroupStepInput, solver_more),
                                    group->world + (uint32_t)offsetof(GravityWorld, gravity), group_va, group->bodies.block,
                                    group->bodies.count, group->constraints.block, group->constraints.count };
        guest_call(GROUP_SOLVE_VA, 0, 0, 9, solve);
        return;
    }
    for (int32_t i = (int32_t)group->bodies.count - 1; i >= 0; i--) {
        const uint32_t motion = GUEST(const ConstructedBody, GUEST(const uint32_t, group->bodies.block)[i])->motion;
        const uint32_t push[2] = { step, group->world + (uint32_t)offsetof(GravityWorld, gravity) };
        guest_thiscall(GUEST(const MotionStepVtable, GUEST_U32(motion))->push, motion, 2, push);
        guest_thiscall(GUEST(const MotionStepVtable, GUEST_U32(motion))->move, motion, 1, &step);
    }
}

/* thiscall (input); ret 4; four saved registers; its one caller reads no result: memory_writes_decline */
void memory_glue_group_step(void)
{
    const uint32_t entry = g_esp, input = guest_arg(0);
    g_esp = entry - 0x10u;
    group_step(g_ecx, input);
    g_esp = entry;
    guest_return(4);
}

/* 0x000C4F40: tell the search where all bodies of a group are now, and give the group the pairs that began and ended, with
 * those that had been waiting among the new ones. */
#define GROUP_SEARCH_HANDLER_VA 0x001AB950u
typedef struct {                 /* the original's locals from its frame's bottom on */
    uint8_t      registers[0x28];
    ScratchArray begun, ended;   /* +0x28, +0x3C */
} GroupSearchFrame;
_Static_assert(offsetof(GroupSearchFrame, begun) == 0x28 && offsetof(GroupSearchFrame, ended) == 0x3C, "GroupSearchFrame layout");

static void group_boxes_fill(const SteppedGroup *group, uint32_t handles, uint32_t boxes)
{
    const uint32_t margin = search_half_margin(GUEST(const SearchedWorld, group->world)), bodies = group->bodies.block;
    const int32_t count = (int32_t)group->bodies.count;
    for (int32_t i = 0; i < count; i++) {
        const uint32_t part = GUEST(const uint32_t, bodies)[i] + (uint32_t)offsetof(ConstructedBody, thing.shape);
        GUEST(uint32_t, handles)[i] = searched_handle(part);
        searched_box(part, margin, boxes + (uint32_t)i * (uint32_t)sizeof(SearchBox));
    }
}

/* a list that is too small doubles its room, or gets just enough */
static void group_waiting_pairs_append(SteppedGroup *group, uint32_t begun_va)
{
    ScratchArray *begun = GUEST(ScratchArray, begun_va);
    if ((int32_t)group->waiting_pairs.count <= 0)
        return;
    const uint32_t old_count = begun->count, needed = old_count + group->waiting_pairs.count;
    const int32_t room = (int32_t)(begun->capacity & VECTOR_CAPACITY_MASK);
    if (room < (int32_t)needed) {
        const int32_t doubled = (int32_t)((uint32_t)room * 2u);
        const uint32_t reserve[3] = { begun_va, (int32_t)needed < doubled ? (uint32_t)doubled : needed, (uint32_t)sizeof(VectorPair) };
        guest_call(VECTOR_RESERVE_VA, 0, 0, 3, reserve);
    }
    begun->count = needed;
    for (int32_t i = 0; i < (int32_t)group->waiting_pairs.count; i++)
        GUEST(VectorPair, begun->data)[old_count + (uint32_t)i] = GUEST(const VectorPair, group->waiting_pairs.block)[i];
    group->waiting_pairs.count = 0;
}

static void group_search_move(uint32_t group_va, uint32_t search, uint32_t begun_va, uint32_t ended_va)
{
    SteppedGroup *group = GUEST(SteppedGroup, group_va);
    guest_thiscall(SCRATCH8_CONSTRUCT_VA, begun_va, 1, &GUEST(const SearchedWorld, group->world)->group_pair_room);
    guest_thiscall(SCRATCH8_CONSTRUCT_VA, ended_va, 1, &GUEST(const SearchedWorld, group->world)->group_pair_room);
    const uint32_t count = group->bodies.count;
    const uint32_t box_bytes = scratch_sized_bytes(count, (uint32_t)sizeof(SearchBox));
    const uint32_t handle_bytes = scratch_sized_bytes(count, (uint32_t)sizeof(uint32_t));
    const uint32_t boxes = scratch_take(box_bytes), handles = scratch_take(handle_bytes);
    group_boxes_fill(group, handles, boxes);
    const uint32_t move[5] = { handles, boxes, group->bodies.count, begun_va, ended_va };
    guest_thiscall(GUEST(const SearchVtable, GUEST_U32(search))->move_all, search, 5, move);
    group_waiting_pairs_append(group, begun_va);
    scratch_give_back(handles, handle_bytes);
    scratch_give_back(boxes, box_bytes);
    const ScratchArray *begun = GUEST(const ScratchArray, begun_va), *ended = GUEST(const ScratchArray, ended_va);
    const uint32_t news[4] = { begun->data, begun->count, ended->data, ended->count };
    guest_thiscall(GROUP_TAKE_PAIRS_VA, group_va, 4, news);
    group->pairs_are_new = 1;
    guest_thiscall(SCRATCH8_DESTROY_VA, ended_va, 0, NULL);
    guest_thiscall(SCRATCH8_DESTROY_VA, begun_va, 0, NULL);
}

/* thiscall (the search, not used); ret 8; an exception record, 0x40 bytes of locals and four saved registers; its one caller
 * reads no result. Pairs reach constraints and listeners: memory_writes_decline. */
void memory_glue_group_search_move(void)
{
    const uint32_t entry = g_esp, self = g_ecx, search = guest_arg(0), frame = entry - 0x5Cu;
    const uint32_t chain = glue_physics_frame_enter(entry, GROUP_SEARCH_HANDLER_VA, 0x5Cu);
    group_search_move(self, search, frame + (uint32_t)offsetof(GroupSearchFrame, begun), frame + (uint32_t)offsetof(GroupSearchFrame, ended));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(8);
}
