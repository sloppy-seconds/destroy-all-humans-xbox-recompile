/*
 * The bucketed heap: the arena header, a block inside it, and the free lists.
 * Reached through a vtable slot rather than by name -- 0x0006B710 is the game's
 * `free`, and it dispatches to 0x000DA760 through the current allocator
 * context. 0x000DA760 frees, 0x000DA220 merges neighbours, 0x000DA1C0 unlinks
 * from a bucket and 0x000DA190 picks the bucket.
 *
 * Partial layouts: unknown_0xNN is padding; every named field has an offsetof
 * assert so a wrong guess fails the build, not the harness.
 */
#ifndef DAH_READABLE_TYPES_HEAP_H
#define DAH_READABLE_TYPES_HEAP_H

#include "../readable.h"
#include <stddef.h>

/* A block's user pointer is the address just past its header, so a bare
 * malloc'd pointer p has its header at p - HEAP_BLOCK_USER. */
#define HEAP_BLOCK_USER 0x0cu
/* Bit 0 of size_flags: the block is on a free list. Sizes are dword-aligned,
 * which is what frees the bit. */
#define HEAP_FREE_BIT   1u

typedef struct {
    uint32_t prev;             /* +0x00  previous block, or 0 for the first */
    uint32_t size_flags;       /* +0x04  size | HEAP_FREE_BIT when free */
    uint32_t heap;             /* +0x08  the Heap that owns this block */
    uint32_t next_free;        /* +0x0c  free-list link; also the user pointer */
} HeapBlock;
_Static_assert(offsetof(HeapBlock, heap) == 0x08, "HeapBlock layout");
_Static_assert(offsetof(HeapBlock, next_free) == 0x0c, "HeapBlock layout");

/* One free list per size class, the class being the index of the highest set
 * bit of the size (0x000DA190), so 32 of them covers a 32-bit size. */
#define HEAP_BUCKETS 32

typedef struct {
    uint32_t unknown_0x00;
    uint32_t first_block;      /* +0x04  the region's start: its lowest block */
    uint32_t end;              /* +0x08  first address past the last block */
    uint32_t last_block;       /* +0x0c  the highest block, when it is free */
    uint32_t free_bytes;       /* +0x10  bytes currently on the free lists */
    uint32_t bucket_head[HEAP_BUCKETS]; /* +0x14  one list head per size class */
    uint8_t  low_end_0x94;     /* +0x94  the low_end flag alloc-or-grow hands heap_alloc */
    uint8_t  unknown_0x95[3];
    uint32_t grow_span_0x98;   /* +0x98  bytes alloc-or-grow takes from the global span */
} Heap;
_Static_assert(offsetof(Heap, first_block) == 0x04, "Heap layout");
_Static_assert(offsetof(Heap, end) == 0x08, "Heap layout");
_Static_assert(offsetof(Heap, last_block) == 0x0c, "Heap layout");
_Static_assert(offsetof(Heap, free_bytes) == 0x10, "Heap layout");
_Static_assert(offsetof(Heap, bucket_head) == 0x14, "Heap layout");
_Static_assert(offsetof(Heap, low_end_0x94) == 0x94, "Heap layout");
_Static_assert(offsetof(Heap, grow_span_0x98) == 0x98, "Heap layout");

uint32_t bucket_unlink(Heap *heap, uint32_t block, uint32_t size, uint32_t bucket);   /* small.c, 0x000DA1C0 */

/* 0x000DA220: fold two adjacent free blocks into one, keeping the lower one's
 * address. `dir` says which side the absorbed block came from: 0 when `b` is
 * the next block and 1 when `b` is the previous one. */
#define HEAP_MERGE_VA 0x000DA220u

/* The deallocator the game's free() dispatches to, and the vtable slot it
 * lives in: 0x0006B710 reads the current allocator context, takes its vtable,
 * and calls slot 2 with the pointer. */
#define HEAP_FREE_VA  0x000DA760u
#define HEAP_FREE_SLOT 0x08u

/* The allocator side of the same vtable: 0x0006B6F0 is the game's 16-byte
 * allocation, dispatching to slot 1 -- 0x000D97F0, which allocates from the
 * heap and grows it from the global span when first-fit fails. */
#define HEAP_ALLOC_VA      0x000DA4D0u
#define HEAP_ALLOC_GROW_VA 0x000D97F0u
#define HEAP_ALLOC_SLOT    0x04u
#define HEAP_GROW_VA       0x000DA3A0u
#define SPAN_AVAIL_VA      0x000D81A0u
#define SPAN_TAKE_VA       0x000D81B0u

/* 0x0006B6F0, the game's 16-byte aligned allocation, and what a call of it writes, for
 * the writes function of a routine that allocates (memory.c). They read the entry state
 * only and return the new range count, or -1 when that state cannot name the writes. */
#define HEAP_ALLOC_16_VA   0x0006B6F0u
/* the allocation's own bookkeeping, not the block handed out */
int memory_alloc_16_writes(GuestRange *out, int max, int n, uint32_t size);
/* the same and the `size` bytes handed out, which the caller goes on to fill */
int memory_alloc_16_object_writes(GuestRange *out, int max, int n, uint32_t size);
/* the same for a take of `size` bytes, 16-byte aligned, straight from the heap at `heap` */
int memory_heap_take_writes(GuestRange *out, int max, int n, uint32_t heap, uint32_t size);
/* 0x000DA8B0: the allocation slot of the fixed heap (vtable 0x002339C0) */
#define HEAP_ALLOC_FIXED_VA 0x000DA8B0u

/* ---- giving memory back (memory.c) ----
 * game_free is the game's free(). memory_finish_delete is the tail every deleting
 * destructor shares: free the object when bit 0 of the caller's flags asks for it,
 * and hand its address back either way.
 *
 * The _writes twins append what the free writes to out[n...] (n may be -1 already) and
 * name one free exactly, from the entry state. They do not add up over two frees in one
 * routine: the first can merge blocks the second then meets. Use memory_free_two_writes
 * for that. */
#define GAME_FREE_VA 0x0006B710u
static inline uint32_t game_free(uint32_t block)
{
    return guest_thiscall(GAME_FREE_VA, 0, 1, &block);   /* takes no `this` */
}
#define DELETE_FREES_OBJECT 1u
uint32_t memory_finish_delete(uint32_t self, uint32_t flags);
int memory_free_writes(GuestRange *out, int max, int n, uint32_t block);
int memory_finish_delete_writes(GuestRange *out, int max, int n, uint32_t self, uint32_t flags);
int memory_free_two_writes(GuestRange *out, int max, int n, uint32_t first, uint32_t second);

#endif /* DAH_READABLE_TYPES_HEAP_H */
