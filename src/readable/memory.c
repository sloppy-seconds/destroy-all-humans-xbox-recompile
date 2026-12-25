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
enum { HEAP_PREVIEW_WORDS = 64 };        /* an allocation changes at most 7 */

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

/* shared by the two appends that report the place */
int memory_writes_vector_append_at(GuestRange *out, int max)
{
    uint32_t end = vector_element(g_ecx, (int32_t)GUEST_U32(g_ecx));
    int n = vector_place_writes(out, max, g_ecx, end);
    return add_write_range(out, max, n, guest_arg(0), (uint32_t)sizeof(uint32_t));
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
