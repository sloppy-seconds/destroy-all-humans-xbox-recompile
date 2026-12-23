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
