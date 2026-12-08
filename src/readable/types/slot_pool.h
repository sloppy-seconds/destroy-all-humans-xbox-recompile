/*
 * The slot pool behind the one global pointer at 0x0028676C: the pool itself, a
 * block on its list, the link pair an object carries where it is hooked in, and
 * an object that owns a slot. Shared by 0x000D8660 (release), 0x000D87A0 (take),
 * 0x000D8850 (acquire) and 0x00111590 (the object's destructor).
 *
 * Partial layouts: unknown_0xNN is padding; every named field has an offsetof
 * assert so a wrong guess fails the build, not the harness.
 */
#ifndef DAH_READABLE_TYPES_SLOT_POOL_H
#define DAH_READABLE_TYPES_SLOT_POOL_H

#include "../readable.h"
#include <stddef.h>

/* The pool is reached through this global rather than passed as an argument. */
#define SLOT_POOL_VA 0x0028676Cu

/* Objects are carved out of blocks. A slot is a dword that reads 0 when free;
 * while it is owned it holds the serial of whoever holds it, and the free
 * slots are stacked in `free_slots` as the addresses of the slots themselves. */
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t slots_per_block;  /* +0x20  dwords in one block's slot array */
    uint32_t free_capacity;    /* +0x24  entries the free stack can hold */
    uint32_t next_serial;      /* +0x28  serial the next acquire hands out */
    uint32_t block_list;       /* +0x2c  head of the circular block list */
    uint8_t  unknown_0x30[0x0c];
    uint32_t block_count;      /* +0x3c  blocks on the list */
    uint32_t free_slots;       /* +0x40  uint32_t[free_capacity]: slot addresses */
    uint32_t free_count;       /* +0x44 */
    uint32_t live;             /* +0x48  slots handed out and not yet returned */
    uint32_t live_peak;        /* +0x4c  high-water mark of `live` */
    uint32_t takes_from_stack; /* +0x50  pops served from the free stack */
    uint32_t rebuild_scans;    /* +0x54  times the free stack was rebuilt */
} SlotPool;
_Static_assert(offsetof(SlotPool, slots_per_block) == 0x20, "SlotPool layout");
_Static_assert(offsetof(SlotPool, free_capacity) == 0x24, "SlotPool layout");
_Static_assert(offsetof(SlotPool, next_serial) == 0x28, "SlotPool layout");
_Static_assert(offsetof(SlotPool, block_list) == 0x2c, "SlotPool layout");
_Static_assert(offsetof(SlotPool, block_count) == 0x3c, "SlotPool layout");
_Static_assert(offsetof(SlotPool, free_slots) == 0x40, "SlotPool layout");
_Static_assert(offsetof(SlotPool, free_count) == 0x44, "SlotPool layout");
_Static_assert(offsetof(SlotPool, live) == 0x48, "SlotPool layout");
_Static_assert(offsetof(SlotPool, live_peak) == 0x4c, "SlotPool layout");
_Static_assert(offsetof(SlotPool, takes_from_stack) == 0x50, "SlotPool layout");
_Static_assert(offsetof(SlotPool, rebuild_scans) == 0x54, "SlotPool layout");

/* One entry of the block list. The list is circular and threaded through the
 * pool itself, so `block_list` is both head and tail sentinel. */
typedef struct {
    uint32_t next;             /* +0x00 */
    uint8_t  unknown_0x04[0x04];
    uint32_t chunk;            /* +0x08  SlotChunk */
} SlotBlock;
_Static_assert(offsetof(SlotBlock, chunk) == 0x08, "SlotBlock layout");

/* A block's storage: the slots begin at +0x0c, one dword each. Whatever the
 * pool keeps in the first three dwords is not touched by these routines. */
#define SLOT_CHUNK_SLOTS 0x0cu

/* The pair an object carries where it is hooked into the pool: the serial the
 * pool stamped it with, and the address of the slot that holds that serial. */
typedef struct {
    uint32_t serial;           /* +0x00  pool-generated, never 0 */
    uint32_t next_slot;        /* +0x04  address of the slot, or 0 */
} SlotLink;
_Static_assert(sizeof(SlotLink) == 8, "SlotLink size");

/* An object that holds a slot: its vtable, a state word poisoned on
 * destruction, and the link pair. */
#define SLOT_OBJECT_VTABLE   0x00235FB0u
#define SLOT_OBJECT_ALIVE    0xF4934FF7u  /* set by the constructor, 0x00111620 */
#define SLOT_OBJECT_DEAD     0xDEADBEEFu

typedef struct {
    uint32_t vtable;           /* +0x00 */
    uint32_t state;            /* +0x04  SLOT_OBJECT_ALIVE or _DEAD */
    SlotLink link;             /* +0x08 */
} SlotObject;
_Static_assert(offsetof(SlotObject, link) == 0x08, "SlotObject layout");

#endif /* DAH_READABLE_TYPES_SLOT_POOL_H */
