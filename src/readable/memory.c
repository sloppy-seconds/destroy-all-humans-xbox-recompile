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
#include <string.h>
#include "types/lists.h"
#include "types/arrays.h"
#include "types/records.h"
#include "types/handles.h"
#include "types/memory.h"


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

/* Would freeing this block fold it into a neighbour? Read-only, so the writes
 * function can ask before the call happens: 0x000DA220 does surgery on two
 * blocks, two buckets and the byte counters, which is more than this routine
 * can honestly name. */
static int heap_free_folds(uint32_t blk_va, uint32_t size)
{
    HeapBlock *blk = GUEST(HeapBlock, blk_va);
    Heap *heap = GUEST(Heap, blk->heap);
    uint32_t next = blk_va + size + HEAP_BLOCK_USER;
    if (next < heap->end && (GUEST(HeapBlock, next)->size_flags & HEAP_FREE_BIT))
        return 1;
    uint32_t prev = blk->prev;
    return prev != 0 && (GUEST(HeapBlock, prev)->size_flags & HEAP_FREE_BIT);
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

int memory_heap_free_writes(GuestRange *out, int max, uint32_t p);

int memory_writes_heap_free(GuestRange *out, int max)
{
    return memory_heap_free_writes(out, max, guest_arg(0));
}

/* The write set of a free of `p`, split out so 0x0006B710 -- which reaches this
 * routine through a vtable slot -- can declare the same thing once it has
 * checked that the slot really points here. */
int memory_heap_free_writes(GuestRange *out, int max, uint32_t p)
{
    if (p == 0)
        return 0;                       /* frees nothing, writes nothing */
    uint32_t blk_va = heap_block_of(p);
    HeapBlock *blk = GUEST(HeapBlock, blk_va);
    if (heap_free_folds(blk_va, blk->size_flags))
        return -1;
    uint32_t heap_va = blk->heap;
    uint32_t bucket = highest_bit(blk->size_flags);
    /* the whole header, not just the two fields that change */
    int n = add_write_range(out, max, 0, blk_va, 0x10);
    if (n < 0) return -1;
    n = add_write_range(out, max, n, heap_va + (uint32_t)offsetof(Heap, bucket_head)
                                           + 4u * bucket, 4);
    if (n < 0) return -1;
    return add_write_range(out, max, n, heap_va + (uint32_t)offsetof(Heap, free_bytes), 4);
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
int memory_writes_heap_grow(GuestRange *out, int max)
{
    uint32_t heap = g_ecx, start = guest_arg(0), end = guest_arg(1);
    const Heap *h = GUEST(Heap, heap);
    int n = add_write_range(out, max, 0, heap, (uint32_t)sizeof(Heap));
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

int memory_writes_heap_alloc(GuestRange *out, int max)
{
    const Heap *h = GUEST(const Heap, g_ecx);
    uint32_t align = guest_arg(1);
    uint32_t size = heap_request_size(guest_arg(0), align);
    uint32_t b, block;
    int n = 0;
    if (!h->first_block || !heap_find_fit(h, size, &b, &block))
        return 0;
    ADD(g_ecx, (uint32_t)sizeof(Heap));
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
        bool low_end = (guest_arg(2) & 0xFFu) != 0;
        uint32_t hdr = low_end ? block + size + HEAP_BLOCK_USER : block + rest + HEAP_BLOCK_USER;
        uint32_t next = hdr + (low_end ? rest : size) + HEAP_BLOCK_USER;
        ADD(hdr, 0x10);
        if (next < h->end)
            ADD(next, 4);
        if (!low_end)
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
#undef ADD
