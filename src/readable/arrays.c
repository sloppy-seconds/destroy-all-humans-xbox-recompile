/*
 * Arrays, stacks, open-addressing tables and slot tables.
 *
 * Readable versions of retail routines, shadow-verified against the lifted
 * code (see docs/readable-c-plan.md). Each routine: a readable function on
 * typed structs, a glue that moves arguments and register residue, and the
 * list of guest memory it may write.
 */
#include "readable.h"
#include "types/globals.h"
#include "types/nodes.h"
#include "types/objects.h"
#include <float.h>
#include <stdbool.h>
#include <string.h>
#include "types/lists.h"
#include "types/arrays.h"
#include "types/resources.h"
#include "types/heap.h"


/* 0x00172640: the address of element i (argument) of an array of 48-byte
 * records at this. */
enum { RECORD48_SIZE = 48 };

static uint32_t record48_address(uint32_t array, uint32_t i) { return array + i * RECORD48_SIZE; }

void arrays_glue_record48_at(void) { g_eax = record48_address(g_ecx, guest_arg(0)); guest_return(4); }

/* 0x000C6FE0: remove the null entries of a dword array, keeping the order.
 * Walks from the end; each removal decrements the count, then moves the
 * rest down one, reloading data and count at every step (kept). The array
 * comes in eax (a register argument), and eax is unchanged. */
static void ptr_array_compact(DwordArray *a)
{
    for (int32_t i = a->count - 1; i >= 0; i--) {
        if (GUEST(uint32_t, a->data)[i] != 0)
            continue;
        a->count--;
        for (int32_t j = i; j < a->count; j++)
            GUEST(uint32_t, a->data)[j] = GUEST(uint32_t, a->data)[j + 1];
    }
}

void arrays_glue_ptr_array_compact(void)
{
    ptr_array_compact(GUEST(DwordArray, g_eax));
    guest_return(0);
}

int arrays_writes_ptr_array_compact(GuestRange *out, int max)
{
    int32_t count = (int32_t)GUEST_U32(g_eax + 4u);
    int n = add_write_range(out, max, 0, g_eax + 4u, 4);
    if (count > 0)
        n = add_write_range(out, max, n, GUEST_U32(g_eax), (uint32_t)count * 4u);
    return n;
}

/* 0x00123760: does the {key, value} table at +0x30 (signed count +0x34)
 * have an entry with this key (argument 1)? The answer goes to the byte
 * argument 0 points to; eax = that pointer. */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t entries;            /* +0x30  KeyValuePair[count] */
    int32_t  count;              /* +0x34 */
} KeyTable30;
_Static_assert(offsetof(KeyTable30, entries) == 0x30, "KeyTable30 layout");

static bool record8_contains(const KeyTable30 *t, uint32_t key)
{
    const KeyValuePair *e = GUEST(const KeyValuePair, t->entries);
    for (int32_t i = 0; i < t->count; i++)
        if (e[i].key == key)
            return true;
    return false;
}

void arrays_glue_record8_contains(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = (uint8_t)record8_contains(GUEST(KeyTable30, g_ecx), guest_arg(1));
    g_eax = out;
    guest_return(8);
}

int leaves_writes_arg0_byte(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 1); }

/* 0x00172630: the address of element i of an array of 32-byte records. */
enum { RECORD32_SIZE = 32 };

static uint32_t record32_address(uint32_t array, uint32_t i) { return array + i * RECORD32_SIZE; }

void arrays_glue_record32_at(void) { g_eax = record32_address(g_ecx, guest_arg(0)); guest_return(4); }

/* 0x0001A8A0: does slot i of a 0x70-byte slot array hold an object whose
 * +0x20 is set? The array hangs at +0x08 of the object at +0x0C; false when
 * the array or the slot is empty. */
typedef struct { uint32_t object; uint8_t unknown_0x04[0x6C]; } Slot70;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t field_0x20; } SlotObject;
typedef struct { uint8_t unknown_0x00[8]; uint32_t slots; } SlotArrayHolder;      /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t holder; } HasSlotArray;     /* +0x0C */
_Static_assert(sizeof(Slot70) == 0x70, "Slot70 size");
_Static_assert(offsetof(SlotObject, field_0x20) == 0x20, "SlotObject layout");
_Static_assert(offsetof(HasSlotArray, holder) == 0x0C, "HasSlotArray layout");

static bool slot_70_has_20(const HasSlotArray *o, uint32_t i)
{
    uint32_t slots = GUEST(const SlotArrayHolder, o->holder)->slots, obj;
    if (!slots)
        return false;
    obj = GUEST(const Slot70, slots)[i].object;
    return obj && GUEST(const SlotObject, obj)->field_0x20;
}

void arrays_glue_slot_70_has_20(void) { g_eax = slot_70_has_20(GUEST(HasSlotArray, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x00018A70: does the first slot of the slot array embedded in this object hold an object
 * whose +0x20 is set? (0x0001A8A0 asked of slot 0.) */
typedef struct { uint8_t unknown_0x00[0x230]; HasSlotArray slots; } HasEmbeddedSlotArray;   /* +0x230 */
_Static_assert(offsetof(HasEmbeddedSlotArray, slots) == 0x230, "HasEmbeddedSlotArray layout");

static bool first_slot_flagged(const HasEmbeddedSlotArray *o) { return slot_70_has_20(&o->slots, 0); }

void arrays_glue_first_slot_flagged(void) { g_eax = first_slot_flagged(GUEST(const HasEmbeddedSlotArray, g_ecx)); guest_return(0); }

/* 0x000F8C10: find the pair (a = ecx, b = edx) in the global pair set
 * (*0x00285D48, see containers.c: a circular list of {next, prev, a, b}
 * through a sentinel). Returns the pair's address (node + 8), or 0. */
#define PAIR_SET_HOLDER_VA 0x00285D48u

typedef struct { uint32_t next, prev, a, b; } PairNode;

static uint32_t pair_set_find(uint32_t a, uint32_t b)
{
    uint32_t head = GUEST_U32(PAIR_SET_HOLDER_VA);
    for (uint32_t n = GUEST(PairNode, head)->next; n != head; n = GUEST(PairNode, n)->next) {
        const PairNode *p = GUEST(const PairNode, n);
        if (p->a == a && p->b == b)
            return n + (uint32_t)offsetof(PairNode, a);
    }
    return 0;
}

void arrays_glue_pair_set_find(void) { g_eax = pair_set_find(g_ecx, g_edx); guest_return(0); }

/* 0x000F8DC0: the top of a global stack of dwords at 0x00285D60 whose count
 * is its own slot 0: slot[count], or 0 when empty. */
#define DWORD_STACK_VA 0x00285D60u

static uint32_t dword_stack_top(void)
{
    const uint32_t *slot = GUEST(const uint32_t, DWORD_STACK_VA);
    return slot[0] ? slot[slot[0]] : 0u;
}

void arrays_glue_dword_stack_top(void) { g_eax = dword_stack_top(); guest_return(0); }

/* 0x000B97A0: look a key up in an open-addressing set of nonzero dwords.
 * Home slot ((key >> 4) * 0x9E3779B1) & mask (a Fibonacci hash), linear
 * probing to the first empty slot. Returns the slot index, or mask + 1 when
 * absent. */
typedef struct {
    uint32_t slots;              /* +0x00  uint32_t[mask + 1] */
    uint32_t unknown_0x04;
    uint32_t mask;               /* +0x08  size - 1 */
} PtrSet;

static uint32_t ptr_set_find(const PtrSet *set, uint32_t key)
{
    const uint32_t *slot = GUEST(const uint32_t, set->slots);
    uint32_t i = ((key >> 4) * 0x9E3779B1u) & set->mask;
    while (slot[i] != 0) {
        if (slot[i] == key)
            return i;
        i = (i + 1u) & set->mask;
    }
    return set->mask + 1u;
}

void arrays_glue_ptr_set_find(void) { g_eax = ptr_set_find(GUEST(PtrSet, g_ecx), guest_arg(0)); guest_return(4); }

/* An open-addressing map of {key, value} pairs with a parallel array of
 * slot flags (nonzero = free). */
typedef struct {
    uint32_t mask;               /* +0x00  size - 1 */
    uint32_t entries;            /* +0x04  KeyValuePair[mask + 1] */
    uint32_t free;               /* +0x08  uint32_t[mask + 1] */
    uint32_t count;              /* +0x0C */
} OpenMap;

/* The first free slot from key & mask, probing linearly (no full check). */
static uint32_t map_probe_free(const OpenMap *map, uint32_t key)
{
    const uint32_t *free = GUEST(const uint32_t, map->free);
    uint32_t h = key & map->mask;
    while (free[h] == 0)
        h = (h + 1u) & map->mask;
    return h;
}

/* 0x00110270: insert: take the free slot, count it, and fill the entry --
 * unless the entry's address is null. Returns the entry's address. */
static uint32_t map_insert(OpenMap *map, uint32_t key, uint32_t value)
{
    uint32_t h = map_probe_free(map, key), e;
    map->count++;
    GUEST(uint32_t, map->free)[h] = 0;
    e = map->entries + h * (uint32_t)sizeof(KeyValuePair);
    if (e) {
        GUEST(KeyValuePair, e)->value = value;
        GUEST(KeyValuePair, e)->key = key;
    }
    return e;
}

void arrays_glue_map_insert(void)
{
    uint32_t out = guest_arg(0), key = GUEST_U32(guest_arg(1));
    uint32_t e = map_insert(GUEST(OpenMap, g_ecx), key, guest_arg(2));
    GUEST_U32(out) = e;
    if (e)
        g_edx = key;                     /* residue */
    g_ecx = e;
    g_eax = out;
    guest_return(12);
}

int arrays_writes_map_insert(GuestRange *out, int max)
{
    const OpenMap *map = GUEST(const OpenMap, g_ecx);
    uint32_t h = map_probe_free(map, GUEST_U32(guest_arg(1)));
    int n = add_write_range(out, max, 0, g_ecx + 0x0Cu, 4);
    n = add_write_range(out, max, n, map->free + h * 4u, 4);
    n = add_write_range(out, max, n, map->entries + h * 8u, 8);
    return add_write_range(out, max, n, guest_arg(0), 4);
}

/* 0x000DB950: is the value among the four in the list, a -1 ending it
 * early? *last = the last one read (left in eax under the answer). */
_Static_assert(offsetof(List4BE8, list) == 0xBE8, "List4BE8 layout");     /* types/resources.h */

bool in_list4_be8(const List4BE8 *o, uint32_t key, uint32_t *last)
{
    for (int i = 0; i < 4; i++) {
        *last = o->list[i];
        if (o->list[i] == key)
            return true;
        if (o->list[i] == 0xFFFFFFFFu)
            return false;
    }
    return false;
}

void arrays_glue_in_list4_be8(void)
{
    uint32_t last = g_eax;
    bool hit = in_list4_be8(GUEST(List4BE8, g_ecx), guest_arg(0), &last);
    g_eax = (last & ~0xFFu) | hit;
    guest_return(4);
}

/* 0x000DB160: is the key one of the current level's loaded blocks (the four in
 * its list). With no current level the answer is false and the list is not read. */
static bool resource_level_has_block(uint32_t manager, uint32_t key, uint32_t *last)
{
    uint32_t level = GUEST(const ResourceManager, manager)->level_va;
    if (!level)
        return false;
    return in_list4_be8(GUEST(List4BE8, level), key, last);
}

/* Stdcall, ret 4: ecx = the manager; one stack argument, the key. The answer is
 * al; the rest of eax is what the list read left, or the caller's when there is
 * no level (the original tail-jumps to in_list4_be8) -- kept. */
void arrays_glue_resource_level_has_block(void)
{
    uint32_t last = g_eax;
    bool hit = resource_level_has_block(g_ecx, guest_arg(0), &last);
    g_eax = (last & ~0xFFu) | hit;
    guest_return(4);
}

/* A counted stack of dwords whose count is its own slot 0: the top is
 * slot[count], or 0 when empty. */
static uint32_t counted_stack_top(const uint32_t *slot) { return slot[0] ? slot[slot[0]] : 0u; }

/* 0x000FD780: the top of the counted stack at 0x00285DD0. */
#define DWORD_STACK_DD0_VA 0x00285DD0u

void arrays_glue_dword_stack_dd0_top(void)
{
    g_eax = counted_stack_top(GUEST(const uint32_t, DWORD_STACK_DD0_VA));
    guest_return(0);
}
/* 0x000CB880: erase [first, last) (element addresses) from an array of
 * 16-bit values: move the tail down one value at a time (data reloaded
 * every step), count -= removed. Element counts come from byte differences
 * shifted right arithmetically, as the original computes them. Returns the
 * new count. */
typedef struct {
    uint32_t count;              /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t data;               /* +0x08  uint16_t[count] */
} U16Array;

static uint32_t u16_array_erase(U16Array *a, uint32_t first, uint32_t last)
{
    int32_t n = (int32_t)(a->count * 2u - last + a->data) >> 1;
    int32_t removed = (int32_t)(last - first) >> 1;
    int32_t at = (int32_t)(first - a->data) >> 1;
    for (int32_t i = 0; i < n; i++) {
        uint16_t *data = GUEST(uint16_t, a->data);
        data[at + i] = data[at + removed + i];
    }
    a->count -= (uint32_t)removed;
    return a->count;
}

void arrays_glue_u16_array_erase(void) { g_eax = u16_array_erase(GUEST(U16Array, g_ecx), guest_arg(0), guest_arg(1)); guest_return(8); }

int arrays_writes_u16_array_erase(GuestRange *out, int max)
{
    uint32_t self = g_ecx, data = GUEST_U32(self + 8u), first = guest_arg(0), last = guest_arg(1);
    int32_t n = (int32_t)(GUEST_U32(self) * 2u - last + data) >> 1;
    int32_t idx = (int32_t)(first - data) >> 1;
    int k = add_write_range(out, max, 0, self, 4);
    if (n > 0) {
        if (n > 6 * 256)
            return -1;
        k = add_write_range(out, max, k, data + (uint32_t)idx * 2u, (uint32_t)n * 2u);
    }
    return k;
}

/* 0x000CB7D0: the same erase for a vector of 18-byte records (count at +0x00,
 * data at +0x08). The records after `last` move down one at a time, the copy
 * forward and the data reloaded at each step, as the original does (kept:
 * with a negative count of removed records the copy runs the other way and
 * repeats values). Returns the new count. */
typedef struct { uint8_t bytes[18]; } Record18;
typedef struct {
    uint32_t count;              /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t data;               /* +0x08  Record18[count] */
} Record18Vector;
_Static_assert(sizeof(Record18) == 18, "Record18 size");
_Static_assert(offsetof(Record18Vector, data) == 0x08, "Record18Vector layout");

static uint32_t record18_erase(Record18Vector *v, uint32_t first, uint32_t last)
{
    const int32_t size = (int32_t)sizeof(Record18);
    int32_t n = (int32_t)(v->count * (uint32_t)size - last + v->data) / size;
    int32_t removed = (int32_t)(last - first) / size;
    int32_t at = (int32_t)(first - v->data) / size;
    for (int32_t i = 0; i < n; i++) {
        Record18 *recs = GUEST(Record18, v->data);
        recs[at + i] = recs[at + removed + i];
    }
    v->count -= (uint32_t)removed;
    return v->count;
}

void arrays_glue_record18_erase(void)
{
    g_eax = record18_erase(GUEST(Record18Vector, g_ecx), guest_arg(0), guest_arg(1));
    guest_return(8);
}

int arrays_writes_record18_erase(GuestRange *out, int max)
{
    const Record18Vector *v = GUEST(const Record18Vector, g_ecx);
    const int32_t size = (int32_t)sizeof(Record18);
    int32_t n = (int32_t)(v->count * (uint32_t)size - guest_arg(1) + v->data) / size;
    int32_t idx = (int32_t)(guest_arg(0) - v->data) / size;
    int k = add_write_range(out, max, 0, g_ecx, 4);
    if (n > 0)
        k = add_write_range(out, max, k, v->data + (uint32_t)idx * (uint32_t)size,
                            (uint32_t)n * (uint32_t)size);
    return k;
}

/* 0x00067480: erase the record range [first, last) from a vector of 64-byte
 * records held inline at +0x04: the records after `last` move down to `first`
 * one record at a time, forward, and the count drops by the number removed.
 * Returns the vector itself (the callers all ignore it). */
typedef struct { uint8_t bytes[64]; } Record64;
typedef struct {
    uint32_t count;              /* +0x00 */
    Record64 records[];          /* +0x04  inline, count of them */
} Record64Vector;
_Static_assert(sizeof(Record64) == 64, "Record64 size");
_Static_assert(offsetof(Record64Vector, records) == 4, "Record64Vector layout");

static uint32_t record64_erase(uint32_t self_va, uint32_t first, uint32_t last, uint32_t dst_slot)
{
    Record64Vector *v = GUEST(Record64Vector, self_va);
    const uint32_t base = self_va + (uint32_t)offsetof(Record64Vector, records);
    const int32_t size = (int32_t)sizeof(Record64);
    /* record counts from byte differences, arithmetic-shifted as the original does */
    int32_t n = (int32_t)(v->count * (uint32_t)size - last + base) >> 6;
    int32_t removed = (int32_t)(last - first) >> 6;
    int32_t at = (int32_t)(first - base) >> 6;
    for (int32_t i = 0; i < n; i++)
        v->records[at + i] = v->records[at + removed + i];
    if (n > 0)                   /* the destination pointer lives in the argument's slot */
        GUEST_U32(dst_slot) = base + (uint32_t)(at + n) * (uint32_t)size;
    v->count -= (uint32_t)removed;
    return self_va;
}

void arrays_glue_record64_erase(void)
{
    g_eax = record64_erase(g_ecx, guest_arg(0), guest_arg(1), g_esp + 8u);
    guest_return(8);
}

int arrays_writes_record64_erase(GuestRange *out, int max)
{
    const Record64Vector *v = GUEST(const Record64Vector, g_ecx);
    const uint32_t base = g_ecx + (uint32_t)offsetof(Record64Vector, records);
    const int32_t size = (int32_t)sizeof(Record64);
    int32_t n = (int32_t)(v->count * (uint32_t)size - guest_arg(1) + base) >> 6;
    int32_t at = (int32_t)(guest_arg(0) - base) >> 6;
    int k = add_write_range(out, max, 0, g_ecx, 4);
    if (n > 0) {
        k = add_write_range(out, max, k, g_esp + 8u, 4);
        k = add_write_range(out, max, k, base + (uint32_t)at * size, (uint32_t)n * size);
    }
    return k;
}

/* 0x00089870: the address of entry i of the table of 16-byte entries at
 * *0x00249AE0. */
#define TABLE_249AE0_HOLDER 0x00249AE0u

static uint32_t table_249ae0_at(uint32_t i) { return GUEST_U32(TABLE_249AE0_HOLDER) + i * (uint32_t)sizeof(Vec4Bits); }

void arrays_glue_table_249ae0_at(void)
{
    g_eax = table_249ae0_at(g_ecx);
    g_ecx = GUEST_U32(TABLE_249AE0_HOLDER);  /* residue */
    guest_return(0);
}

/* 0x00089850: is the index in [0, 3)? */
static bool index_below_3(int32_t i) { return i >= 0 && i < 3; }

void arrays_glue_index_below_3(void) { g_eax = index_below_3((int32_t)g_ecx); guest_return(0); }

/* 0x0004F6B0: select the 16-byte entry with the key (its first dword).
 * Returns whether it was found; *reached = the index the search reached. */
typedef struct {
    uint32_t data;               /* +0x00  Vec4Bits[count], key first */
    uint32_t count;              /* +0x04 */
    uint32_t unknown_0x08[2];
    uint32_t selected;           /* +0x10 */
} KeyedArray16;
_Static_assert(offsetof(KeyedArray16, selected) == 0x10, "KeyedArray16 layout");

static bool select_keyed16(KeyedArray16 *a, uint32_t key, uint32_t *reached)
{
    uint32_t i = 0;
    if (a->count) {
        do {
            if (GUEST(const Vec4Bits, a->data)[i].v[0] == key) {
                a->selected = a->data + i * (uint32_t)sizeof(Vec4Bits);
                *reached = i;
                return true;
            }
            i++;
        } while (i < a->count);
    }
    *reached = i;
    return false;
}

void arrays_glue_select_keyed16(void)
{
    KeyedArray16 *a = GUEST(KeyedArray16, g_ecx);
    uint32_t i, count = a->count;
    bool found = select_keyed16(a, guest_arg(0), &i);
    g_edx = count ? a->data + i * 16u : 0u;                 /* residue */
    g_eax = found ? (a->selected & ~0xFFu) | 1u : i & ~0xFFu;
    guest_return(4);
}

int arrays_writes_ecx_10_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x10u, 4); }

/* 0x000CE5C0: store a value in the first free (-1) of 256 slots -- or, when
 * none is free, in the dword just past them (kept). Returns the index. */
typedef struct {
    uint8_t  unknown_0x0000[0x2C04];
    uint32_t slot[256 + 1];      /* +0x2C04  [256]: the dword past them */
} FreeSlots;
_Static_assert(offsetof(FreeSlots, slot) == 0x2C04, "FreeSlots layout");

static uint32_t free_slot_2c04(const FreeSlots *o)
{
    uint32_t i = 0;
    while (i < 256u && o->slot[i] != 0xFFFFFFFFu)
        i++;
    return i;
}

static uint32_t store_in_free_slot(FreeSlots *o, uint32_t value)
{
    uint32_t i = free_slot_2c04(o);
    o->slot[i] = value;
    return i;
}

void arrays_glue_store_in_free_slot(void)
{
    g_edx = guest_arg(0);                /* residue */
    g_eax = store_in_free_slot(GUEST(FreeSlots, g_ecx), g_edx);
    guest_return(4);
}

int arrays_writes_store_in_free_slot(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x2C04u + 4u * free_slot_2c04(GUEST(FreeSlots, g_ecx)), 4);
}
/* 0x000B9690: element (offset + i) of a dword array viewed through an
 * offset. The array object keeps its data after a one-dword header. */
typedef struct { uint32_t header; uint32_t data[]; } DwordBlock;
typedef struct {
    uint32_t array;              /* +0x00  DwordBlock * */
    uint32_t unknown_0x04;
    uint32_t offset;             /* +0x08 */
} OffsetView;

static uint32_t array_at_offset(const OffsetView *v, uint32_t i)
{
    return GUEST(const DwordBlock, v->array)->data[v->offset + i];
}

void arrays_glue_array_at_offset(void)
{
    const OffsetView *v = GUEST(OffsetView, g_ecx);
    uint32_t i = guest_arg(0);
    g_eax = array_at_offset(v, i);
    g_ecx = v->array;                    /* residue */
    guest_return(4);
}

/* 0x000BB0F0: zero the slot holding a value in the dword array at +0x60;
 * when absent, the dword just before the array is zeroed (kept). Returns
 * the index or -1. */
typedef struct { uint8_t unknown_0x00[0x60]; DwordArray values; } HasValues60;    /* +0x60 */
_Static_assert(offsetof(HasValues60, values) == 0x60, "HasValues60 layout");

static int32_t find_dword(const DwordArray *a, uint32_t v)
{
    const uint32_t *data = GUEST(const uint32_t, a->data);
    for (int32_t i = 0; i < a->count; i++)
        if (data[i] == v)
            return i;
    return -1;
}

static int32_t clear_dword_60(DwordArray *a, uint32_t v)
{
    int32_t i = find_dword(a, v);
    GUEST(uint32_t, a->data)[i] = 0;
    return i;
}

void arrays_glue_clear_dword_60(void)
{
    DwordArray *a = &GUEST(HasValues60, g_ecx)->values;
    int32_t i = clear_dword_60(a, guest_arg(0));
    if (i < 0)
        g_edx = a->data;                 /* residue */
    g_eax = (uint32_t)i;
    guest_return(4);
}

int arrays_writes_clear_dword_60(GuestRange *out, int max)
{
    const DwordArray *a = &GUEST(HasValues60, g_ecx)->values;
    return add_write_range(out, max, 0, a->data + 4u * (uint32_t)find_dword(a, guest_arg(0)), 4);
}

/* 0x0007DED0: set the value of one 0x70-byte record, in this object's
 * record set and -- when mirrored -- in the mirror's too (the mirror's
 * first). Each value goes through an x87 load/store. */
typedef struct { uint8_t unknown_0x00[0x10]; float value; uint8_t unknown_0x14[0x5C]; } Rec70;
typedef struct { uint32_t unknown_0x00[2]; uint32_t records; } Rec70Set;           /* +0x08: Rec70[], may be 0 */
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t set; } Rec70Holder;          /* +0x28: Rec70Set * */
typedef struct {
    uint8_t  unknown_0x000[0x28];
    uint32_t set;                /* +0x28  Rec70Set * */
    uint8_t  unknown_0x02C[0x2EC - 0x2C];
    uint32_t mirror;             /* +0x2EC Rec70Holder * */
    uint8_t  unknown_0x2F0[0x0C];
    uint32_t mirrored;           /* +0x2FC */
} Rec70Owner;
_Static_assert(sizeof(Rec70) == 0x70, "Rec70 size");
_Static_assert(offsetof(Rec70Owner, mirror) == 0x2EC, "Rec70Owner layout");
_Static_assert(offsetof(Rec70Owner, mirrored) == 0x2FC, "Rec70Owner layout");

static uint32_t rec70_mirror_records(const Rec70Owner *o)
{
    if (!o->mirrored)
        return 0;
    return GUEST(const Rec70Set, GUEST(const Rec70Holder, o->mirror)->set)->records;
}

static uint32_t rec70_records(const Rec70Owner *o) { return GUEST(const Rec70Set, o->set)->records; }

static void set_rec70_10(const Rec70Owner *o, uint32_t idx, float v)
{
    uint32_t mirror = rec70_mirror_records(o), own;
    if (mirror)
        GUEST(Rec70, mirror)[idx].value = x87_float_copy(v);
    own = rec70_records(o);
    if (own)
        GUEST(Rec70, own)[idx].value = x87_float_copy(v);
}

void arrays_glue_set_rec70_10(void)
{
    const Rec70Owner *o = GUEST(Rec70Owner, g_ecx);
    uint32_t idx = guest_arg(1);
    set_rec70_10(o, idx, *GUEST(float, g_esp + 4u));
    g_ecx = o->set;                      /* residue: the set, its records, the offset */
    g_eax = rec70_records(o);
    g_edx = g_eax ? idx * (uint32_t)sizeof(Rec70) : idx;
    guest_return(8);
}

int arrays_writes_set_rec70_10(GuestRange *out, int max)
{
    const Rec70Owner *o = GUEST(Rec70Owner, g_ecx);
    uint32_t idx = guest_arg(1), a = rec70_mirror_records(o), b = rec70_records(o);
    int n = 0;
    if (a)
        n = add_write_range(out, max, n, idx * 0x70u + a + 0x10u, 4);
    if (b)
        n = add_write_range(out, max, n, idx * 0x70u + b + 0x10u, 4);
    return n;
}

/* 0x000E33D0: insert into an OpenMap (batch 13), key and value passed by
 * reference: take the first free slot from key & mask, count it, and fill
 * the entry -- unless its address is null. Returns the entry's address. */
static uint32_t hash_insert(OpenMap *map, const uint32_t *key, const uint32_t *value)
{
    uint32_t i = map_probe_free(map, *key), e;
    map->count++;
    GUEST(uint32_t, map->free)[i] = 0;
    e = map->entries + i * (uint32_t)sizeof(KeyValuePair);
    if (e) {
        GUEST(KeyValuePair, e)->key = *key;
        GUEST(KeyValuePair, e)->value = *value;
    }
    return e;
}

void arrays_glue_hash_insert(void)
{
    uint32_t out = guest_arg(0), vp = guest_arg(2);
    uint32_t e = hash_insert(GUEST(OpenMap, g_ecx), GUEST(const uint32_t, guest_arg(1)), GUEST(const uint32_t, vp));
    GUEST_U32(out) = e;
    if (e)
        g_edx = GUEST_U32(vp);           /* residue */
    g_ecx = e;
    g_eax = out;
    guest_return(12);
}

int arrays_writes_hash_insert(GuestRange *out, int max)
{
    const OpenMap *map = GUEST(const OpenMap, g_ecx);
    uint32_t i = map_probe_free(map, GUEST_U32(guest_arg(1)));
    uint32_t e = map->entries + i * 8u;
    int n = add_write_range(out, max, 0, g_ecx + 0x0Cu, 4);
    n = add_write_range(out, max, n, map->free + 4u * i, 4);
    if (e)
        n = add_write_range(out, max, n, e, 8);
    return add_write_range(out, max, n, guest_arg(0), 4);
}

/* 0x000FF340: push {owner, value} onto a ten-deep stack of 12-byte records.
 * Returns the record's address, or 0 when full. */
typedef struct { uint32_t owner, value, unknown_0x08; } Rec12;
typedef struct {
    uint32_t owner;              /* +0x00 */
    uint8_t  unknown_0x04[0x178];
    uint32_t count;              /* +0x17C */
    Rec12    stack[10];          /* +0x180 */
} Rec12Stack;
_Static_assert(offsetof(Rec12Stack, count) == 0x17C, "Rec12Stack layout");
_Static_assert(offsetof(Rec12Stack, stack) == 0x180, "Rec12Stack layout");

static uint32_t push_rec12(Rec12Stack *s, uint32_t s_va, uint32_t value)
{
    uint32_t n = s->count;
    if (n >= 10u)
        return 0;
    s->stack[n].owner = s->owner;
    s->stack[n].value = value;
    s->count = n + 1u;
    return s_va + (uint32_t)offsetof(Rec12Stack, stack) + n * (uint32_t)sizeof(Rec12);
}

void arrays_glue_push_rec12(void)
{
    Rec12Stack *s = GUEST(Rec12Stack, g_ecx);
    g_eax = push_rec12(s, g_ecx, guest_arg(0));
    if (g_eax)
        g_edx = s->count;                /* residue */
    guest_return(4);
}

int arrays_writes_push_rec12(GuestRange *out, int max)
{
    uint32_t n = GUEST_U32(g_ecx + 0x17Cu);
    if (n >= 10u)
        return 0;
    return add_write_range(out, max, 0, g_ecx + 0x17Cu, 4u + n * 12u + 8u);
}

/* 0x000CE870: how many entries of table i are in use. A table is {last
 * index, then 8-byte entries whose first dword is nonzero when used}. */
typedef struct { uint32_t used; uint32_t value; } UseEntry;
typedef struct { int32_t last; UseEntry entry[]; } UseTable;
typedef struct { uint8_t unknown_0x0000[0x3404]; uint32_t table[]; } UseTables;     /* +0x3404: UseTable *, may be 0 */
_Static_assert(offsetof(UseTables, table) == 0x3404, "UseTables layout");

static uint32_t count_used_3404(const UseTables *o, uint32_t i)
{
    const UseTable *t;
    uint32_t r = 0;
    if (!o->table[i])
        return 0;
    t = GUEST(const UseTable, o->table[i]);
    for (int32_t k = 0; k < (int32_t)((uint32_t)t->last + 1u); k++)
        if (t->entry[k].used)
            r++;
    return r;
}

void arrays_glue_count_used_3404(void)
{
    const UseTables *o = GUEST(UseTables, g_ecx);
    uint32_t i = guest_arg(0);
    g_eax = count_used_3404(o, i);
    g_edx = o->table[i];                 /* residue */
    guest_return(4);
}

/* 0x000D9C00: entry i (1..9) of the table at 0x00250B28; any other index
 * gives entry 1. */
#define TABLE_250B28_VA 0x00250B28u

static uint32_t table_250b28_at(uint32_t i)
{
    return GUEST(const uint32_t, TABLE_250B28_VA)[i >= 1u && i <= 9u ? i : 1u];
}

void arrays_glue_table_250b28_at(void) { g_eax = table_250b28_at(g_ecx); guest_return(0); }

/* 0x0012FB20: the value paired with a key: the key's index among the keys
 * selects from the values. 0 when absent. */
typedef struct {
    uint8_t    unknown_0x00[0x48];
    DwordArray keys;             /* +0x48 */
    uint8_t    unknown_0x50[0x38];
    uint32_t   values;           /* +0x88  uint32_t[] */
} PairedArrays;
_Static_assert(offsetof(PairedArrays, keys) == 0x48, "PairedArrays layout");
_Static_assert(offsetof(PairedArrays, values) == 0x88, "PairedArrays layout");

static uint32_t lookup_paired_48(const PairedArrays *o, uint32_t key)
{
    int32_t i = find_dword(&o->keys, key);
    return i < 0 ? 0u : GUEST(const uint32_t, o->values)[i];
}

void arrays_glue_lookup_paired_48(void)
{
    const PairedArrays *o = GUEST(PairedArrays, g_ecx);
    uint32_t key = guest_arg(0);
    g_eax = lookup_paired_48(o, key);
    guest_return(4);
}

/* 0x0005AEA0: erase [first, last) -- element addresses -- from an inline
 * array of 8-byte elements: the tail moves down. Counts come from byte
 * differences shifted right arithmetically (as in u16_array_erase).
 * Returns the new count. */
typedef struct { uint32_t a, b; } Element8;
typedef struct { uint32_t count; Element8 element[]; } InlineArray8;

static uint32_t array8_erase(InlineArray8 *a, uint32_t a_va, uint32_t first, uint32_t last)
{
    uint32_t elements = a_va + (uint32_t)offsetof(InlineArray8, element);
    int32_t after = (int32_t)(a->count * 8u + elements - last) >> 3;
    int32_t removed = (int32_t)(last - first) >> 3;
    int32_t at = (int32_t)(first - elements) >> 3;
    for (int32_t k = 0; k < after; k++)
        a->element[at + k] = a->element[at + removed + k];
    a->count -= (uint32_t)removed;
    return a->count;
}

void arrays_glue_array8_erase(void)
{
    g_eax = array8_erase(GUEST(InlineArray8, g_ecx), g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int arrays_writes_array8_erase(GuestRange *out, int max)
{
    uint32_t a = g_ecx, first = guest_arg(0), last = guest_arg(1);
    int32_t n = (int32_t)(GUEST_U32(a) * 8u - last + a + 4u) >> 3;
    int32_t idx = (int32_t)(first - a - 4u) >> 3;
    int k = add_write_range(out, max, 0, a, 4);
    if (n > 0) {
        if (n > 6 * 64)
            return -1;
        k = add_write_range(out, max, k, a + (uint32_t)idx * 8u + 4u, (uint32_t)n * 8u);
    }
    return k;
}

/* 0x00096930: binary search of a sorted inline array of dwords, unsigned.
 * Returns the element's address, or the end. */
typedef struct { int32_t count; uint32_t value[]; } InlineDwords;

static uint32_t bsearch_u32(const InlineDwords *a, uint32_t a_va, uint32_t key)
{
    int32_t lo = 0, hi = a->count - 1, found = a->count;
    while (lo <= hi) {
        int32_t mid = (lo + hi) / 2;
        if (a->value[mid] > key) {
            hi = mid - 1;
        } else if (a->value[mid] < key) {
            lo = mid + 1;
        } else {
            found = mid;
            break;
        }
    }
    return a_va + (uint32_t)offsetof(InlineDwords, value) + 4u * (uint32_t)found;
}

void arrays_glue_bsearch_u32(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = bsearch_u32(GUEST(InlineDwords, g_ecx), g_ecx, GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

/* 0x0008A5B0: binary search of a sorted array of 12-byte entries keyed by their
 * first dword, unsigned. Returns the entry's address, or the end of the array. */
typedef struct { uint32_t key; uint32_t unknown_0x04[2]; } KeyedEntry12;
typedef struct {
    uint32_t unknown_0x00;
    int32_t  count;              /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t data;               /* +0x0C guest address of KeyedEntry12[count] */
} KeyedEntry12Array;
_Static_assert(offsetof(KeyedEntry12Array, data) == 0x0C, "KeyedEntry12Array layout");

static uint32_t keyed_entry12_find(const KeyedEntry12Array *a, uint32_t key)
{
    const KeyedEntry12 *e = GUEST(const KeyedEntry12, a->data);
    int32_t lo = 0, hi = a->count - 1, found = a->count;
    while (lo <= hi) {
        int32_t mid = (lo + hi) / 2;
        if (e[mid].key > key) {
            hi = mid - 1;
        } else if (e[mid].key < key) {
            lo = mid + 1;
        } else {
            found = mid;
            break;
        }
    }
    return a->data + (uint32_t)found * (uint32_t)sizeof(KeyedEntry12);
}

void arrays_glue_keyed_entry12_find(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = keyed_entry12_find(GUEST(const KeyedEntry12Array, g_ecx), GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

/* 0x0008A850: where a key belongs in the same sorted array: the entry holding it, or the
 * first entry with a larger key (the address past the last when there is none). An empty
 * array gives the data address. */
static uint32_t keyed_entry12_lower_bound(const KeyedEntry12Array *a, uint32_t key)
{
    const KeyedEntry12 *e = GUEST(const KeyedEntry12, a->data);
    int32_t lo = 0, hi = a->count - 1, mid = 0;

    if (a->count == 0)
        return a->data;
    while (lo <= hi) {
        mid = (lo + hi) / 2;
        if (e[mid].key > key)
            hi = mid - 1;
        else if (e[mid].key < key)
            lo = mid + 1;
        else
            return a->data + (uint32_t)mid * (uint32_t)sizeof(KeyedEntry12);
    }
    if (e[mid].key < key)
        mid++;
    return a->data + (uint32_t)mid * (uint32_t)sizeof(KeyedEntry12);
}

/* thiscall, (result slot, key by pointer); ret 8; eax = the result slot */
void arrays_glue_keyed_entry12_lower_bound(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = keyed_entry12_lower_bound(GUEST(const KeyedEntry12Array, g_ecx), GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

int arrays_writes_keyed_entry12_lower_bound(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* 0x0008AD60: the entry with the key in the sorted 12-byte entries of the object at
 * +0x3A5C (their count and data pointer are at +4 and +0xC of that), or 0. The
 * original leaves the entry (or the end of the array) in its argument slot, which it
 * used for the search's result; the entry is returned and that value is *found. */
#define ENTRY12_ARRAY_OFFSET 0x3A5Cu

static uint32_t keyed_entry12_lookup(uint32_t self_va, uint32_t key, uint32_t *found)
{
    const KeyedEntry12Array *a = GUEST(const KeyedEntry12Array, self_va + ENTRY12_ARRAY_OFFSET);
    uint32_t end = a->data + (uint32_t)a->count * (uint32_t)sizeof(KeyedEntry12);

    *found = keyed_entry12_find(a, key);
    return *found == end ? 0 : *found;
}

/* thiscall, (key); eax = the entry or 0; the argument slot is left holding the entry
 * or the end pointer (scratch) */
void arrays_glue_keyed_entry12_lookup(void)
{
    uint32_t found;
    g_eax = keyed_entry12_lookup(g_ecx, guest_arg(0), &found);
    GUEST_U32(g_esp + 4u) = found;
    guest_return(4);
}

int arrays_writes_keyed_entry12_lookup(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}


/* 0x0008ADC0: the same lookup as keyed_entry12_lookup in the object's second array of
 * sorted 12-byte entries (+0x3A6C); the argument slot ends holding the entry or the end
 * pointer, as there. */
#define ENTRY12_SECOND_ARRAY_OFFSET 0x3A6Cu

static uint32_t keyed_entry12_lookup_second(uint32_t self_va, uint32_t key, uint32_t *found)
{
    const KeyedEntry12Array *a = GUEST(const KeyedEntry12Array, self_va + ENTRY12_SECOND_ARRAY_OFFSET);
    uint32_t end = a->data + (uint32_t)a->count * (uint32_t)sizeof(KeyedEntry12);

    *found = keyed_entry12_find(a, key);
    return *found == end ? 0 : *found;
}

/* thiscall, (key); eax = the entry or 0; the argument slot is left holding the entry
 * or the end pointer (scratch) */
void arrays_glue_keyed_entry12_lookup_second(void)
{
    uint32_t found;
    g_eax = keyed_entry12_lookup_second(g_ecx, guest_arg(0), &found);
    GUEST_U32(g_esp + 4u) = found;
    guest_return(4);
}

/* 0x0007B180: look up the three values a name has in the global table: "<name>.1",
 * "<name>.2" and "<name>.count". The name comes as its hash, which the suffixes are hashed
 * on to (0x000D54A0 with the hash as the seed). The first two values go to the pair (0
 * when the entry is missing); the count is returned (-1 when it is missing). */
#define NAME_HASH_APPEND_VA  0x000D54A0u    /* fastcall: ecx = the text, edx = the hash so far */
#define VALUE_TABLE_GET_VA   0x00089840u    /* the table's address; reads no register */
#define VALUE_TABLE_FIND_VA  0x0008ADC0u    /* keyed_entry12_lookup_second */
#define SUFFIX_FIRST_VA      0x0022C624u    /* ".1" */
#define SUFFIX_SECOND_VA     0x0022C620u    /* ".2" */
#define SUFFIX_COUNT_VA      0x0022C618u    /* ".count" */

typedef struct { uint32_t key, unknown_0x04, value; } KeyedValueEntry;
_Static_assert(sizeof(KeyedValueEntry) == sizeof(KeyedEntry12), "KeyedValueEntry size");
typedef struct { uint32_t first, second; } NamedPair;

static const KeyedValueEntry *value_table_entry(uint32_t key, bool *found)
{
    const uint32_t table = guest_thiscall(VALUE_TABLE_GET_VA, 0, 0, NULL);
    const uint32_t entry = guest_thiscall(VALUE_TABLE_FIND_VA, table, 1, &key);
    *found = entry != 0;
    return GUEST(const KeyedValueEntry, entry);
}

static uint32_t named_pair_lookup(uint32_t name_hash, NamedPair *pair)
{
    const uint32_t first_key = guest_call(NAME_HASH_APPEND_VA, SUFFIX_FIRST_VA, name_hash, 0, NULL);
    const uint32_t second_key = guest_call(NAME_HASH_APPEND_VA, SUFFIX_SECOND_VA, name_hash, 0, NULL);
    const uint32_t count_key = guest_call(NAME_HASH_APPEND_VA, SUFFIX_COUNT_VA, name_hash, 0, NULL);
    bool has_first, has_second, has_count;
    const KeyedValueEntry *first = value_table_entry(first_key, &has_first);
    const KeyedValueEntry *second = value_table_entry(second_key, &has_second);
    const KeyedValueEntry *count = value_table_entry(count_key, &has_count);

    pair->first = has_first ? first->value : 0;
    pair->second = has_second ? second->value : 0;
    return has_count ? count->value : UINT32_MAX;
}

/* fastcall, (hash, pair); eax = the count */
void arrays_glue_named_pair_lookup(void)
{
    g_eax = named_pair_lookup(g_ecx, GUEST(NamedPair, g_edx));
    guest_return(0);
}

int arrays_writes_named_pair_lookup(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_edx, sizeof(NamedPair));
}


/* 0x000B9660: the index of the first nonzero entry, or last + 1 when all
 * are zero (0 when the array is empty: last < 0). */
typedef struct { uint32_t data; uint32_t unknown_0x04; int32_t last; } LastIndexed;   /* data: uint32_t[] */

static int32_t first_nonzero_index(const LastIndexed *a)
{
    const uint32_t *data = GUEST(const uint32_t, a->data);
    int32_t i;
    for (i = 0; i <= a->last; i++)
        if (data[i] != 0)
            break;
    return a->last < 0 ? 0 : i;
}

void arrays_glue_first_nonzero_index(void)
{
    const LastIndexed *a = GUEST(LastIndexed, g_ecx);
    int32_t i = first_nonzero_index(a);
    g_eax = (uint32_t)i;
    guest_return(0);
}

/* 0x0001E820: the value stored under a key in a sorted table of {value, key}
 * pairs (the table sits 8 bytes into the object): the search routine at
 * 0x0001E700 (not readable yet) finds the entry, handing its address back
 * through a pointer; the answer is that entry's value, or 0 when the key is
 * absent (the search then returns the end of the array). The search is
 * given the address of the key's slot in the caller's argument area for its
 * answer, and a two-dword probe holding the key, both of the original's
 * stack; the glue lays them out. The entry's address is left in the key's
 * argument slot (kept). */
#define SORTED_TABLE_FIND_VA 0x0001E700u

typedef struct { uint32_t value; int32_t key; } ValueKeyEntry;
typedef struct { uint32_t unknown_0x00; int32_t key; } KeyProbe;
typedef struct {
    uint32_t unknown_0x00;
    int32_t  count;              /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t entries_va;         /* +0x0C  ValueKeyEntry[count] */
} ValueKeyTable;
typedef struct {
    uint8_t       unknown_0x00[8];
    ValueKeyTable table;         /* +0x08 */
} ValueKeyTableOwner;
_Static_assert(offsetof(ValueKeyTableOwner, table) == 8, "ValueKeyTableOwner layout");
_Static_assert(offsetof(ValueKeyTable, entries_va) == 0x0C, "ValueKeyTable layout");

static uint32_t value_key_table_lookup(uint32_t owner_va, uint32_t key_slot_va, uint32_t probe_va, int32_t key)
{
    uint32_t table_va = owner_va + offsetof(ValueKeyTableOwner, table);
    const ValueKeyTable *table = GUEST(const ValueKeyTable, table_va);
    uint32_t args[2], found_va, end_va;
    GUEST(KeyProbe, probe_va)->key = key;
    args[0] = key_slot_va;
    args[1] = probe_va;
    guest_call(SORTED_TABLE_FIND_VA, table_va, key_slot_va, 2, args);
    found_va = GUEST_U32(key_slot_va);
    end_va = table->entries_va + (uint32_t)table->count * (uint32_t)sizeof(ValueKeyEntry);
    return found_va == end_va ? 0 : GUEST(const ValueKeyEntry, found_va)->value;
}

void arrays_glue_value_key_table_lookup(void)
{
    uint32_t entry = g_esp, key_slot = entry + 4u;
    int32_t key = (int32_t)guest_arg(0);
    g_esp = entry - sizeof(KeyProbe);     /* the probe is a local of the original */
    g_eax = value_key_table_lookup(g_ecx, key_slot, g_esp, key);
    g_esp = entry;
    guest_return(4);
}

int arrays_writes_value_key_table_lookup(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* 0x0001E700: binary search of the sorted {value, key} table for the probe's key (signed
 * compare). The entry's address is stored through the result slot; when the key is absent
 * the address stored is the end of the entries (entries + count entries). The middle is
 * (low + high) / 2, rounding toward zero. Returns the result slot. */
static uint32_t value_key_table_find(const ValueKeyTable *table, const KeyProbe *probe)
{
    int32_t low = 0, high = table->count - 1;

    while (low <= high) {
        int32_t middle = (low + high) / 2;
        uint32_t entry = table->entries_va + (uint32_t)middle * (uint32_t)sizeof(ValueKeyEntry);
        int32_t entry_key = GUEST(const ValueKeyEntry, entry)->key;

        if (entry_key > probe->key)
            high = middle - 1;
        else if (entry_key < probe->key)
            low = middle + 1;
        else
            return entry;
    }
    return table->entries_va + (uint32_t)table->count * (uint32_t)sizeof(ValueKeyEntry);
}

/* thiscall, (result slot, probe); ret 8; the slot gets the entry's address, eax = the slot */
void arrays_glue_value_key_table_find(void)
{
    const ValueKeyTable *table = GUEST(const ValueKeyTable, g_ecx);
    uint32_t slot = guest_arg(0);
    GUEST_U32(slot) = value_key_table_find(table, GUEST(const KeyProbe, guest_arg(1)));
    g_eax = slot;
    guest_return(8);
}

int arrays_writes_value_key_table_find(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* 0x0001ED30: where a probe's key belongs in the sorted {value, key} table (signed compare):
 * the entry with that key, else the first entry with a larger key (the end of the entries
 * when none is larger), stored through the result slot. An empty table gives the start of its
 * entries. The search is the one above, and where it fails the entry it last looked at is
 * stepped over when its key is below the probe's (a negative count looks at entry 0: kept).
 * Returns the result slot. */
static uint32_t value_key_table_lower_bound(const ValueKeyTable *table, const KeyProbe *probe)
{
    int32_t low = 0, high = table->count - 1, middle = 0;

    if (table->count == 0)
        return table->entries_va;
    while (low <= high) {
        middle = (low + high) / 2;
        int32_t entry_key = GUEST(const ValueKeyEntry, table->entries_va + (uint32_t)middle * (uint32_t)sizeof(ValueKeyEntry))->key;

        if (entry_key > probe->key)
            high = middle - 1;
        else if (entry_key < probe->key)
            low = middle + 1;
        else
            return table->entries_va + (uint32_t)middle * (uint32_t)sizeof(ValueKeyEntry);
    }
    if (GUEST(const ValueKeyEntry, table->entries_va + (uint32_t)middle * (uint32_t)sizeof(ValueKeyEntry))->key < probe->key)
        middle++;
    return table->entries_va + (uint32_t)middle * (uint32_t)sizeof(ValueKeyEntry);
}

/* thiscall, (result slot, probe); ret 8; the slot gets the entry's address, eax = the slot */
void arrays_glue_value_key_table_lower_bound(void)
{
    const ValueKeyTable *table = GUEST(const ValueKeyTable, g_ecx);
    uint32_t slot = guest_arg(0);
    GUEST_U32(slot) = value_key_table_lower_bound(table, GUEST(const KeyProbe, guest_arg(1)));
    g_eax = slot;
    guest_return(8);
}

/* 0x00042BF0: the total of a float (+0x4C) over the objects a table of 0xA8-byte
 * entries points to (each entry's pointer at +0x0C): the table is the owner's
 * (+0x2C) and the entry count is the int a pointer in its helper (+0x24, +0x7C)
 * names. The sum starts at 0 and adds in entry order, each add rounded by the
 * x87; no entries (or a negative count) gives 0. Returned in ST0. What the
 * entries and the float are is not known. */
typedef struct { uint8_t unknown_0x00[0x4C]; float amount; } EntryTarget;
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t target_va; uint8_t unknown_0x10[0xA8 - 0x10]; } TotalEntry;
typedef struct { uint8_t unknown_0x00[0x7C]; uint32_t count_va; } TotalHelper;      /* +0x7C -> int32_t */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t helper_va;          /* +0x24 */
    uint8_t  unknown_0x28[4];
    uint32_t entries_va;         /* +0x2C  TotalEntry[count] */
} EntryOwner;
_Static_assert(sizeof(TotalEntry) == 0xA8, "TotalEntry size");
_Static_assert(offsetof(EntryTarget, amount) == 0x4C, "EntryTarget layout");
_Static_assert(offsetof(TotalHelper, count_va) == 0x7C, "TotalHelper layout");
_Static_assert(offsetof(EntryOwner, entries_va) == 0x2C, "EntryOwner layout");

static double entries_amount_total(const EntryOwner *owner)
{
    int32_t count = *GUEST(const int32_t, GUEST(const TotalHelper, owner->helper_va)->count_va);
    const TotalEntry *entries = GUEST(const TotalEntry, owner->entries_va);
    double total = 0.0;
    for (int32_t i = 0; i < count; i++)
        total = x87_add(total, GUEST(const EntryTarget, entries[i].target_va)->amount);
    return total;
}

void arrays_glue_entries_amount_total(void)
{
    double total = entries_amount_total(GUEST(const EntryOwner, g_ecx));
    guest_return(0);
    guest_return_st0(total);
}

/* 0x0001AAD0: a random pick for a key. The object's table (+0x08: a count and that many
 * {key, list} pairs, inline) is searched for the first pair with the key; its list (a
 * count and that many dwords, inline) gives one element, chosen with the shared
 * generator (0x000D4290 on 0x00278A58, below the list's count). 0 when there is no
 * table or no pair for the key. */
#define SHARED_RNG_VA   0x00278A58u
#define RNG_BELOW_VA    0x000D4290u     /* thiscall (n): an integer in [0, n) */

typedef struct { uint32_t key; uint32_t list; } KeyedList;                    /* list: PickList * */
typedef struct { uint32_t count; KeyedList pairs[]; } KeyedListTable;
typedef struct { uint32_t count; uint32_t items[]; } PickList;
typedef struct { uint8_t unknown_0x00[8]; uint32_t table; } ObjectWithPickTable;   /* +0x08 */
_Static_assert(offsetof(ObjectWithPickTable, table) == 8, "ObjectWithPickTable layout");

static uint32_t random_pick_for_key(const ObjectWithPickTable *o, uint32_t key)
{
    const KeyedListTable *table;
    const PickList *list;
    uint32_t i, draw;

    if (!o->table)
        return 0;
    table = GUEST(const KeyedListTable, o->table);
    for (i = 0; i < table->count && table->pairs[i].key != key; i++)
        ;
    if (i == table->count)
        return 0;
    list = GUEST(const PickList, table->pairs[i].list);
    draw = guest_thiscall(RNG_BELOW_VA, SHARED_RNG_VA, 1, &list->count);
    return list->items[draw];
}

/* thiscall, (key); eax = the element or 0 */
void arrays_glue_random_pick_for_key(void)
{
    g_eax = random_pick_for_key(GUEST(const ObjectWithPickTable, g_ecx), guest_arg(0));
    guest_return(4);
}

/* the shared generator's state, drawn from on the path that finds a list */
int arrays_writes_random_pick_for_key(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, SHARED_RNG_VA, sizeof(uint32_t));
}

/* 0x000D3910: add (key -> value) to the open map, unless the value is 0. The entry's
 * address is stored over the value's own argument slot (the original passes that slot
 * to the insert as its output; kept). Returns whether it inserted. */
static bool map_insert_nonzero(OpenMap *map, uint32_t key, uint32_t value, uint32_t *entry_out)
{
    if (!value)
        return false;
    *entry_out = map_insert(map, key, value);
    return true;
}

/* thiscall, (key, value); eax = the address of the value's argument slot when it
 * inserted, else the value (0) */
void arrays_glue_map_insert_nonzero(void)
{
    uint32_t value_slot = g_esp + 8u;
    bool inserted = map_insert_nonzero(GUEST(OpenMap, g_ecx), guest_arg(0), guest_arg(1),
                                       GUEST(uint32_t, value_slot));
    g_eax = inserted ? value_slot : 0u;
    guest_return(8);
}

/* the value's argument slot, and (when it inserts) what map_insert writes */
int arrays_writes_map_insert_nonzero(GuestRange *out, int max)
{
    const OpenMap *map = GUEST(const OpenMap, g_ecx);
    int n = add_write_range(out, max, 0, g_esp + 8u, sizeof(uint32_t));
    uint32_t h;

    if (!guest_arg(1))
        return n;
    h = map_probe_free(map, guest_arg(0));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(OpenMap, count), sizeof(uint32_t));
    n = add_write_range(out, max, n, map->free + h * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
    return add_write_range(out, max, n, map->entries + h * (uint32_t)sizeof(KeyValuePair),
                           sizeof(KeyValuePair));
}

/* 0x000810F0: find a key in a sorted tree map: walk down from the root, left for a smaller
 * key (unsigned compares) and right for a bigger, until a node with the key is found. The
 * answer is the node, or the map's end marker when the walk reaches the end of a branch or
 * either of the two marker nodes inside the map (+0x04 and +0x18) -- or the root is empty.
 * The answer is stored through the first argument. */
typedef struct {
    uint32_t left;              /* +0x00 */
    uint32_t right;             /* +0x04 */
    uint8_t  unknown_0x08[4];
    uint32_t key;               /* +0x0C */
} SortedMapNode;
_Static_assert(offsetof(SortedMapNode, key) == 0x0C, "SortedMapNode layout");

typedef struct {
    uint32_t root;              /* +0x00 */
    uint32_t nil_marker;        /* +0x04  the first word of a marker node */
    uint8_t  unknown_0x08[0x10];
    uint32_t end_marker;        /* +0x18  the first word of the end node */
} SortedMap;
_Static_assert(offsetof(SortedMap, nil_marker) == 0x04, "SortedMap layout");
_Static_assert(offsetof(SortedMap, end_marker) == 0x18, "SortedMap layout");

static uint32_t sorted_map_find(uint32_t map_va, uint32_t key)
{
    const SortedMap *map = GUEST(const SortedMap, map_va);
    uint32_t end = map_va + (uint32_t)offsetof(SortedMap, end_marker);
    uint32_t nil = map_va + (uint32_t)offsetof(SortedMap, nil_marker);
    uint32_t node = map->root;

    while (node != 0 && node != end && node != nil) {
        const SortedMapNode *n = GUEST(const SortedMapNode, node);
        if (n->key > key)
            node = n->left;
        else if (n->key < key)
            node = n->right;
        else
            return node;
    }
    return end;
}

/* thiscall, (where to store the node, pointer to the key); ret 8; eax = where it stored */
void arrays_glue_sorted_map_find(void)
{
    uint32_t out_va = guest_arg(0);
    GUEST_U32(out_va) = sorted_map_find(g_ecx, GUEST_U32(guest_arg(1)));
    g_eax = out_va;
    guest_return(8);
}

int arrays_writes_sorted_map_find(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* 0x0008A540: binary search of a sorted array of 8-byte {key, value} entries (count at +0x04,
 * entries at +0x0C) for a key (unsigned compares, the key read through the second argument).
 * The entry's address, or the address just past the last entry when the key is absent, is
 * stored through the first argument. */
typedef struct { uint32_t key; uint32_t value; } SortedPair;

typedef struct {
    uint8_t  unknown_0x00[4];
    int32_t  count;              /* +0x04 */
    uint8_t  unknown_0x08[4];
    uint32_t pairs;              /* +0x0C  SortedPair[count] */
} SortedPairArray;
_Static_assert(offsetof(SortedPairArray, count) == 0x04, "SortedPairArray layout");
_Static_assert(offsetof(SortedPairArray, pairs) == 0x0C, "SortedPairArray layout");

static uint32_t sorted_pairs_find(const SortedPairArray *a, uint32_t key)
{
    const SortedPair *pairs = GUEST(const SortedPair, a->pairs);
    int32_t low = 0, high = a->count - 1;

    while (low <= high) {
        int32_t mid = (low + high) / 2;          /* truncates toward zero, as the original does */
        if (pairs[mid].key > key)
            high = mid - 1;
        else if (pairs[mid].key < key)
            low = mid + 1;
        else
            return a->pairs + (uint32_t)mid * (uint32_t)sizeof(SortedPair);
    }
    return a->pairs + (uint32_t)a->count * (uint32_t)sizeof(SortedPair);
}

/* thiscall, (where to store the entry's address, pointer to the key); ret 8; eax = where it stored */
void arrays_glue_sorted_pairs_find(void)
{
    uint32_t out_va = guest_arg(0);
    GUEST_U32(out_va) = sorted_pairs_find(GUEST(const SortedPairArray, g_ecx), GUEST_U32(guest_arg(1)));
    g_eax = out_va;
    guest_return(8);
}

/* 0x0015F530: quicksort of a dword array between two indices (inclusive), unsigned, the middle
 * element as the pivot; recurses on the left part and loops on the right. The fourth argument
 * is only passed along (never used). Returns the last right-hand index reached (the result
 * register's leftover), and leaves the left bound it last worked from in `*left_bound`
 * (the original keeps it in its own argument slot, kept). */
static int32_t dword_quicksort(uint32_t *a, int32_t left, int32_t right, int32_t *left_bound)
{
    int32_t result;

    for (;;) {
        int32_t i = left;
        int32_t j = right;
        uint32_t pivot = a[(left + right) >> 1];

        do {
            while (a[i] < pivot)
                i++;
            while (pivot < a[j])
                j--;
            if (i > j)
                break;
            if (i != j) {
                uint32_t t = a[i];
                a[i] = a[j];
                a[j] = t;
            }
            j--;
            i++;
        } while (i <= j);
        result = j;
        if (left < j) {
            int32_t unused;
            result = dword_quicksort(a, left, j, &unused);
        }
        if (i >= right)
            break;
        left = i;
        *left_bound = left;
    }
    return result;
}

/* cdecl, (array, left, right, unused); the caller pops; the result register ends the index
 * returned above, and the left-bound argument slot ends holding the last left bound. */
void arrays_glue_dword_quicksort(void)
{
    uint32_t array = guest_arg(0);
    int32_t left_bound = (int32_t)guest_arg(1);
    g_eax = (uint32_t)dword_quicksort(GUEST(uint32_t, array), (int32_t)guest_arg(1),
                                      (int32_t)guest_arg(2), &left_bound);
    GUEST_U32(g_esp + 8u) = (uint32_t)left_bound;
    guest_return(0);
}

int arrays_writes_dword_quicksort(GuestRange *out, int max)
{
    int32_t left = (int32_t)guest_arg(1);
    int32_t right = (int32_t)guest_arg(2);
    int n = add_write_range(out, max, 0, g_esp + 8u, sizeof(uint32_t));
    if (right < left)
        return n;
    return add_write_range(out, max, n, guest_arg(0) + (uint32_t)left * (uint32_t)sizeof(uint32_t),
                           (uint32_t)(right - left + 1) * (uint32_t)sizeof(uint32_t));
}

/* 0x00038750: empty a growable dword array (a count, then a pointer to the dwords at +8): erase the
 * whole range from the first element to the end with 0x00011C50 (not readable yet; it moves the
 * elements after the range down, none here, and lowers the count by the number erased).
 * Returns what that returns (the new count). */
#define DWORD_ARRAY_ERASE_VA 0x00011C50u

typedef struct {
    uint32_t count;              /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t data;               /* +0x08  guest address of the dwords */
} GrowableDwords;
_Static_assert(offsetof(GrowableDwords, data) == 0x08, "GrowableDwords layout");

static uint32_t dword_array_clear(uint32_t self)
{
    const GrowableDwords *a = GUEST(const GrowableDwords, self);
    uint32_t range[2] = { a->data, a->data + a->count * (uint32_t)sizeof(uint32_t) };
    return guest_thiscall(DWORD_ARRAY_ERASE_VA, self, 2, range);
}

/* thiscall, no arguments; the result register is the callee's. */
void arrays_glue_dword_array_clear(void)
{
    g_eax = dword_array_clear(g_ecx);
    guest_return(0);
}

/* the callee moves the elements after the erased range down: none here, so only the count
 * changes. */
int arrays_writes_dword_array_clear(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
}

int arrays_writes_value_key_table_lower_bound(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* ---------------------------------------------------------------- tables sorted by a signed first word */

/* A table of fixed-size entries sorted by a signed key in each entry's first word: a count, then
 * the address of the entries at +8. */
typedef struct {
    int32_t  count;              /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t entries;            /* +0x08 */
} SignedKeyTable;
_Static_assert(offsetof(SignedKeyTable, entries) == 0x08, "SignedKeyTable layout");

/* Binary search of the table for a key: the middle is (low + high) / 2, rounding toward zero.
 * Returns the address of the entry holding the key, else the end of the entries. */
static uint32_t signed_key_table_find(const SignedKeyTable *table, int32_t key, uint32_t entry_size)
{
    int32_t low = 0, high = table->count - 1;

    while (low <= high) {
        int32_t middle = (low + high) / 2;
        uint32_t entry = table->entries + (uint32_t)middle * entry_size;
        int32_t entry_key = *GUEST(const int32_t, entry);

        if (entry_key > key)
            high = middle - 1;
        else if (entry_key < key)
            low = middle + 1;
        else
            return entry;
    }
    return table->entries + (uint32_t)table->count * entry_size;
}

/* 0x00037CC0: the search over a table of 0x1C-byte entries; 0x00037D40: over 16-byte entries
 * (the key's holder is the probe's first word). The address is stored through the result slot. */
typedef struct { int32_t key; uint8_t unknown_0x04[0x18]; } SignedKeyEntry1C;
typedef struct { int32_t key; uint8_t unknown_0x04[0x0C]; } SignedKeyEntry10;
_Static_assert(sizeof(SignedKeyEntry1C) == 0x1C && sizeof(SignedKeyEntry10) == 0x10, "SignedKeyEntry sizes");

/* thiscall, (result slot, probe); ret 8; eax = the slot */
void arrays_glue_signed_key_table_find_28(void)
{
    const SignedKeyTable *table = GUEST(const SignedKeyTable, g_ecx);
    uint32_t slot = guest_arg(0);
    GUEST_U32(slot) = signed_key_table_find(table, *GUEST(const int32_t, guest_arg(1)), sizeof(SignedKeyEntry1C));
    g_eax = slot;
    guest_return(8);
}

void arrays_glue_signed_key_table_find_16(void)
{
    const SignedKeyTable *table = GUEST(const SignedKeyTable, g_ecx);
    uint32_t slot = guest_arg(0);
    GUEST_U32(slot) = signed_key_table_find(table, *GUEST(const int32_t, guest_arg(1)), sizeof(SignedKeyEntry10));
    g_eax = slot;
    guest_return(8);
}

int arrays_writes_signed_key_table_find(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* 0x00037DC0: the same search over 12-byte entries. */
typedef struct { int32_t key; uint8_t unknown_0x04[0x08]; } SignedKeyEntry0C;
_Static_assert(sizeof(SignedKeyEntry0C) == 0x0C, "SignedKeyEntry0C size");

/* thiscall, (result slot, probe); ret 8; eax = the slot */
void arrays_glue_signed_key_table_find_12(void)
{
    const SignedKeyTable *table = GUEST(const SignedKeyTable, g_ecx);
    uint32_t slot = guest_arg(0);
    GUEST_U32(slot) = signed_key_table_find(table, *GUEST(const int32_t, guest_arg(1)), sizeof(SignedKeyEntry0C));
    g_eax = slot;
    guest_return(8);
}

/* 0x00037FC0 (12-byte entries) and 0x00037F30 (16-byte entries): where a key is or would
 * go in a table sorted by a signed first word. An empty table gives the entries' start.
 * Otherwise the same binary search; when the key is absent, the entry the search ended on
 * (one step on if its key is smaller). The address is stored through the result slot. */
static uint32_t signed_key_table_lower_bound(const SignedKeyTable *table, int32_t key, uint32_t entry_size)
{
    int32_t low = 0, high = table->count - 1, middle = 0;

    if (table->count == 0)
        return table->entries;
    while (low <= high) {
        int32_t entry_key;
        middle = (low + high) / 2;
        entry_key = *GUEST(const int32_t, table->entries + (uint32_t)middle * entry_size);
        if (entry_key > key)
            high = middle - 1;
        else if (entry_key < key)
            low = middle + 1;
        else
            return table->entries + (uint32_t)middle * entry_size;
    }
    if (*GUEST(const int32_t, table->entries + (uint32_t)middle * entry_size) < key)
        middle++;
    return table->entries + (uint32_t)middle * entry_size;
}

void arrays_glue_signed_key_table_lower_bound_12(void)
{
    const SignedKeyTable *table = GUEST(const SignedKeyTable, g_ecx);
    uint32_t slot = guest_arg(0);
    GUEST_U32(slot) = signed_key_table_lower_bound(table, *GUEST(const int32_t, guest_arg(1)), sizeof(SignedKeyEntry0C));
    g_eax = slot;
    guest_return(8);
}

void arrays_glue_signed_key_table_lower_bound_16(void)
{
    const SignedKeyTable *table = GUEST(const SignedKeyTable, g_ecx);
    uint32_t slot = guest_arg(0);
    GUEST_U32(slot) = signed_key_table_lower_bound(table, *GUEST(const int32_t, guest_arg(1)), sizeof(SignedKeyEntry10));
    g_eax = slot;
    guest_return(8);
}

/* 0x000CE680: map a key to a value in a pair of 256-entry tables: the key goes in the
 * first table at the slot already holding it, else in a free slot (store_in_free_slot);
 * the value goes in the second table at the same index. Returns the index. The second
 * table follows the first, so a key stored past the end (kept) lands on value[0]. */
enum { KEYED_SLOT_COUNT = 256 };

typedef struct {
    uint8_t  unknown_0x0000[0x2C04];
    uint32_t key[KEYED_SLOT_COUNT];        /* +0x2C04 */
    uint32_t value[KEYED_SLOT_COUNT + 1];  /* +0x3004 */
} KeyedSlots;
_Static_assert(offsetof(KeyedSlots, key) == 0x2C04, "KeyedSlots layout");
_Static_assert(offsetof(KeyedSlots, value) == 0x3004, "KeyedSlots layout");

static uint32_t keyed_slot_index(const KeyedSlots *o, uint32_t key)
{
    uint32_t i = 0;
    while (i < KEYED_SLOT_COUNT && o->key[i] != key)
        i++;
    return i;
}

static uint32_t keyed_slot_set(uint32_t self, uint32_t key, uint32_t value)
{
    KeyedSlots *o = GUEST(KeyedSlots, self);
    uint32_t i = keyed_slot_index(o, key);

    if (i == KEYED_SLOT_COUNT)
        i = store_in_free_slot(GUEST(FreeSlots, self), key);
    o->value[i] = value;
    return i;
}

/* thiscall, (key, value); ret 8; eax = the index */
void arrays_glue_keyed_slot_set(void)
{
    g_eax = keyed_slot_set(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int arrays_writes_keyed_slot_set(GuestRange *out, int max)
{
    const KeyedSlots *o = GUEST(const KeyedSlots, g_ecx);
    uint32_t i = keyed_slot_index(o, guest_arg(0));
    int n = 0;

    if (i == KEYED_SLOT_COUNT) {           /* the key is stored in the first free slot */
        i = free_slot_2c04(GUEST(const FreeSlots, g_ecx));
        n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(KeyedSlots, key) + i * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
    }
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(KeyedSlots, value) + i * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
}

/* 0x000AB690: pick, from a random start, the first slot (cyclically) of a ring of
 * dwords that equals the key, and return it. 0 when the ring holds fewer than 2.
 * The start is drawn with the shared generator below the ring's count. A ring with
 * no slot equal to the key never ends (kept). */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t slot[]; } RingSlots;           /* +0x30 */
typedef struct { uint8_t unknown_0x00[0x3C]; int32_t count; } RingCount;             /* +0x3C */
_Static_assert(offsetof(RingSlots, slot) == 0x30, "RingSlots layout");
_Static_assert(offsetof(RingCount, count) == 0x3C, "RingCount layout");

static uint32_t ring_slot_equal_to(uint32_t self, uint32_t key)
{
    const RingSlots *ring = GUEST(const RingSlots, self);
    int32_t count = GUEST(const RingCount, self)->count;
    uint32_t bound = (uint32_t)count;
    int32_t i;

    if (count < 2)
        return 0;
    i = (int32_t)guest_thiscall(RNG_BELOW_VA, SHARED_RNG_VA, 1, &bound);
    while (ring->slot[i] != key)
        i = (i + 1) % count;
    return ring->slot[i];
}

/* thiscall, (key); ret 4; eax = the slot's value or 0 */
void arrays_glue_ring_slot_equal_to(void)
{
    g_eax = ring_slot_equal_to(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x00069480: open a gap of (arg0 - arg1)/56 records at arg1, an address, in the
 * inline vector of 56-byte records at self (count at +0, records at +4): the
 * records from arg1 up move that many places higher, the last ones first, and the
 * count grows by it. Two loops, head then tail records; the argument slots serve
 * as the tail count and the source pointer. eax = the new count. */
#define REC56 56u

typedef struct { int32_t gap, head, tail; } Gap56;

static Gap56 gap56_split(uint32_t self_va, uint32_t arg0, uint32_t arg1)
{
    const int32_t gap = (int32_t)(arg0 - arg1) / (int32_t)REC56;
    const int32_t n = (int32_t)(GUEST_U32(self_va) * REC56 - arg1 + self_va + 4u) / (int32_t)REC56;
    return (Gap56){ gap, n > 0 ? gap : 0, n > 0 ? n - gap : 0 };
}

static uint32_t vector56_open_gap(uint32_t self_va, Gap56 p)
{
    const int32_t count = (int32_t)GUEST_U32(self_va);
    const int32_t moved = (p.head > 0 ? p.head : 0) + (p.tail > 0 ? p.tail : 0);
    for (int32_t k = 0; k < moved; k++) {
        const uint32_t src = self_va + 4u + (uint32_t)(count - 1 - k) * REC56;
        const uint32_t dst = src + (uint32_t)p.gap * REC56;
        if (k < p.head && dst == 0u)         /* only the first loop tests it */
            continue;
        for (uint32_t w = 0; w < REC56; w += 4u) {
            const uint32_t v = GUEST_U32(src + w);
            GUEST_U32(dst + w) = v;
        }
    }
    GUEST_U32(self_va) = (uint32_t)(count + p.gap);
    return (uint32_t)(count + p.gap);
}

/* thiscall, (arg0, arg1) as addresses; ret 8 */
void arrays_glue_vector56_open_gap(void)
{
    const Gap56 p = gap56_split(g_ecx, guest_arg(0), guest_arg(1));
    const uint32_t count = GUEST_U32(g_ecx);
    g_eax = vector56_open_gap(g_ecx, p);
    *GUEST(int32_t, g_esp + 4u) = p.tail > 0 ? 0 : p.tail;
    if (p.head > 0)                          /* the source pointer after the head loop */
        GUEST_U32(g_esp + 8u) = g_ecx + 4u + (count - 1u - (uint32_t)p.head) * REC56;
    guest_return(8);
}

int arrays_writes_vector56_open_gap(GuestRange *out, int max)
{
    const Gap56 p = gap56_split(g_ecx, guest_arg(0), guest_arg(1));
    const int32_t moved = (p.head > 0 ? p.head : 0) + (p.tail > 0 ? p.tail : 0);
    int n = add_write_range(out, max, 0, g_ecx, 4u);
    n = add_write_range(out, max, n, g_esp + 4u, 8u);
    if (moved > 0)
        n = add_write_range(out, max, n, g_ecx + 4u
                            + (uint32_t)((int32_t)GUEST_U32(g_ecx) + p.gap - moved) * REC56, (uint32_t)moved * REC56);
    return n;
}

/* 0x0008A620: binary-search this sorted vector of 72-byte records (count at
 * +4, data at +0xC) for the key the caller points at. The output pointer gets
 * the matching record's address, or the vector's end when none matches; eax
 * returns that output pointer. */
typedef struct { uint32_t key; uint8_t unknown_0x04[68]; } Record72;
typedef struct { uint8_t unknown_0x00[4]; uint32_t count; uint8_t unknown_0x08[4]; uint32_t data; } Vector72;
_Static_assert(sizeof(Record72) == 72, "Record72 size");

static uint32_t record72_find(uint32_t self_va, uint32_t key_va, uint32_t out_va)
{
    const Vector72 *v = GUEST(const Vector72, self_va);
    const Record72 *recs = GUEST(const Record72, v->data);
    const uint32_t target = *GUEST(const uint32_t, key_va);
    int32_t lo = 0, hi = (int32_t)v->count - 1;
    uint32_t found = v->data + v->count * (uint32_t)sizeof(Record72);
    while (lo <= hi) {
        const int32_t mid = (lo + hi) / 2;
        if (recs[mid].key > target)
            hi = mid - 1;
        else if (recs[mid].key < target)
            lo = mid + 1;
        else {
            found = v->data + (uint32_t)mid * (uint32_t)sizeof(Record72);
            break;
        }
    }
    *GUEST(uint32_t, out_va) = found;
    return out_va;
}

/* thiscall, (out *, key *); ret 8; eax = the output pointer */
void arrays_glue_record72_find(void)
{
    g_eax = record72_find(g_ecx, guest_arg(1), guest_arg(0));
    guest_return(8);
}

int arrays_writes_record72_find(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 4);
}

/* 0x0008A690: erase the record range [arg0, arg1) — absolute addresses into
 * the data — from this vector of 12-byte records: the records past the range
 * slide down and the count drops by the number of records removed. eax
 * returns the new count. */
typedef struct { uint8_t bytes[12]; } Record12;
typedef struct { uint8_t unknown_0x00[4]; uint32_t count; uint8_t unknown_0x08[4]; uint32_t data; } Vector12;
_Static_assert(sizeof(Record12) == 12, "Record12 size");

static uint32_t record12_erase(uint32_t self_va, uint32_t from, uint32_t to, uint32_t ctr_slot)
{
    Vector12 *v = GUEST(Vector12, self_va);
    Record12 *recs = GUEST(Record12, v->data);
    const int32_t size = (int32_t)sizeof(Record12);
    const int32_t n = (int32_t)(to - from) / size;
    const int32_t at = (int32_t)(from - v->data) / size;
    const int32_t tail = (int32_t)(v->count * (uint32_t)size + v->data - to) / size;
    for (int32_t i = 0; i < tail; i++)
        recs[at + i] = recs[at + n + i];
    if (tail > 0)
        GUEST_U32(ctr_slot) = 0;             /* the loop counts down in the argument's slot */
    v->count = (uint32_t)((int32_t)v->count - n);
    return v->count;
}

/* thiscall, (from, to) as data addresses; ret 8; eax = the new count */
void arrays_glue_record12_erase(void)
{
    g_eax = record12_erase(g_ecx, guest_arg(0), guest_arg(1), g_esp + 8u);
    guest_return(8);
}

int arrays_writes_record12_erase(GuestRange *out, int max)
{
    const Vector12 *v = GUEST(const Vector12, g_ecx);
    const int32_t at = (int32_t)(guest_arg(0) - v->data) / 12;
    const int32_t tail = (int32_t)(v->data + v->count * 12u - guest_arg(1)) / 12;
    int n = add_write_range(out, max, 0, g_ecx + 4u, 4);
    if (tail > 0) {
        n = add_write_range(out, max, n, g_esp + 8u, 4u);
        n = add_write_range(out, max, n, v->data + (uint32_t)at * 12u, (uint32_t)tail * 12u);
    }
    return n;
}

/* 0x00069660: append one 56-byte record to the vector whose data starts at
 * self+4: the element argument is the insertion position (the callers pass the
 * end), where the gap call (0x00069480) opens one slot; the source record is copied
 * into the new slot, its address is written to the out pointer (arg 0), and
 * that pointer is the result. */
#define VECTOR56_OPEN_GAP_VA 0x00069480u

typedef struct { uint32_t count; uint8_t data[]; } Vector56;   /* +0x04 inline */
_Static_assert(offsetof(Vector56, data) == 4, "Vector56 layout");

static uint32_t vector56_append(uint32_t self_va, uint32_t src_va, uint32_t elem_va,
                                uint32_t out_va)
{
    const int32_t at = ((int32_t)elem_va - (int32_t)self_va
                        - (int32_t)offsetof(Vector56, data)) / (int32_t)REC56;
    const uint32_t gap_args[2] = { elem_va + REC56, elem_va };
    guest_thiscall(VECTOR56_OPEN_GAP_VA, self_va, 2, gap_args);
    const uint32_t slot = self_va + (uint32_t)offsetof(Vector56, data) + (uint32_t)at * REC56;
    if (slot)
        memcpy(GUEST(void, slot), GUEST(const void, src_va), REC56);
    *GUEST(uint32_t, out_va) = slot;
    return out_va;
}

/* thiscall, (out *, element *, source record *); ret 12; eax = the out pointer */
void arrays_glue_vector56_append(void)
{
    g_eax = vector56_append(g_ecx, guest_arg(2), guest_arg(1), guest_arg(0));
    guest_return(12);
}

int arrays_writes_vector56_append(GuestRange *out, int max)
{
    const uint32_t end = g_ecx + 4u + GUEST_U32(g_ecx) * REC56, elem = guest_arg(1);
    int n = add_write_range(out, max, 0, g_ecx, 4);              /* the gap call's count */
    n = add_write_range(out, max, n, elem, (elem < end ? end - elem : 0u) + REC56);  /* the new slot and what moves up */
    return add_write_range(out, max, n, guest_arg(0), 4);        /* the write-back */
}

/* 0x00059E50: append one 76-byte record to the vector whose data is at
 * [self+0x0C]: the element argument is the insertion position (the callers pass
 * the end), the gap call (0x00059B40) opens one slot there, the source record is copied into
 * the new slot and its address is written to the out pointer (arg 0), which
 * is also the result. */
#define VECTOR76_OPEN_GAP_VA 0x00059B40u
#define REC76 76u

typedef struct { uint8_t unknown_0x00[0xC]; uint32_t data_0x0C; } Vector76;   /* +0x0C */
_Static_assert(offsetof(Vector76, data_0x0C) == 0xC, "Vector76 layout");

static uint32_t vector76_append(uint32_t self_va, uint32_t src_va, uint32_t elem_va,
                                uint32_t out_va)
{
    const Vector76 *v = GUEST(const Vector76, self_va);
    const int32_t at = ((int32_t)elem_va - (int32_t)v->data_0x0C) / (int32_t)REC76;
    const uint32_t gap_args[2] = { elem_va + REC76, elem_va };
    guest_thiscall(VECTOR76_OPEN_GAP_VA, self_va, 2, gap_args);
    const uint32_t slot = v->data_0x0C + (uint32_t)at * REC76;
    if (slot)
        memcpy(GUEST(void, slot), GUEST(const void, src_va), REC76);
    *GUEST(uint32_t, out_va) = slot;
    return out_va;
}

/* thiscall, (out *, element *, source record *); ret 12; eax = the out pointer */
void arrays_glue_vector76_append(void)
{
    g_eax = vector76_append(g_ecx, guest_arg(2), guest_arg(1), guest_arg(0));
    guest_return(12);
}

int arrays_writes_vector76_append(GuestRange *out, int max)
{
    const uint32_t count = GUEST_U32(g_ecx + 4u), elem = guest_arg(1);
    const uint32_t end = GUEST(const Vector76, g_ecx)->data_0x0C + count * REC76;
    int n = add_write_range(out, max, 0, g_ecx + 4u, 4);         /* the gap call's count */
    n = add_write_range(out, max, n, elem, (elem < end ? end - elem : 0u) + REC76);  /* the new slot and what moves up */
    return add_write_range(out, max, n, guest_arg(0), 4);        /* the write-back */
}

/* 0x0011D560: insert a dword into the sorted array at [self+0x0C], where
 * [data] is the count and [self+0x08] the capacity. The value arrives as
 * [[esp+0x04]]. The reserve call (0x0010E520) reads the caller's saved
 * registers off the frame the original built, so the readable version
 * rebuilds that frame word for word and tail-jumps into the callee. */
#define GROW_10E520_VA 0x0010E520u

typedef struct { uint8_t unknown_0x00[4]; uint32_t arena_0x04; uint32_t capacity_0x08;
                 uint32_t data_0x0C; } SortedArr;   /* +0x04, +0x08, +0x0C */
_Static_assert(offsetof(SortedArr, arena_0x04) == 4, "SortedArr arena");
_Static_assert(offsetof(SortedArr, capacity_0x08) == 8, "SortedArr capacity");
_Static_assert(offsetof(SortedArr, data_0x0C) == 0xC, "SortedArr data");

typedef struct { uint32_t count; uint32_t elements[]; } SortedData;   /* +0x00 count */
_Static_assert(offsetof(SortedData, elements) == 4, "SortedData elements");

static uint32_t sorted_dword_insert(uint32_t self_va, uint32_t value_pp)
{
    SortedArr *a = GUEST(SortedArr, self_va);
    SortedData *d = GUEST(SortedData, a->data_0x0C);
    const uint32_t count = d->count;
    if ((int32_t)count >= (int32_t)a->capacity_0x08)
        return 0;                                /* full */
    const uint32_t value = GUEST_U32(value_pp);
    uint32_t at = 0;
    if ((int32_t)count > 0) {
        while ((int32_t)d->elements[at] < (int32_t)value) {
            at++;
            if ((int32_t)at >= (int32_t)count)
                break;
        }
    }
    if ((int32_t)count > (int32_t)at) {
        if (d->elements[at] == value)
            return 0;                            /* already present */
        for (uint32_t i = count; (int32_t)i > (int32_t)at; i--)
            d->elements[i] = d->elements[i - 1u];
    }
    d->elements[at] = value;
    d->count = count + 1u;
    return 1;
}

/* thiscall, value * at [[esp+0x04]]; ret 4; eax = 1 when inserted.
 * The glue rebuilds the frame the original built at the reserve call — three
 * register pushes and three argument pushes, return-address slot at E-0x1C —
 * and tail-jumps into the callee, which reads those saved-register slots. */
void arrays_glue_sorted_dword_insert(void)
{
    const uint32_t e = g_esp, self = g_ecx, value_pp = guest_arg(0);
    SortedArr *a = GUEST(SortedArr, g_ecx);
    uint32_t *f = GUEST(uint32_t, e - 0x1Cu);
    f[0] = GUEST_CALL_RETURN_MARK;                       /* E-0x1C */
    f[1] = g_ecx + offsetof(SortedArr, capacity_0x08);   /* E-0x18 arg0 */
    f[2] = g_ecx + offsetof(SortedArr, data_0x0C);       /* E-0x14 arg1 */
    f[3] = GUEST(const SortedData, a->data_0x0C)->count + 1u;  /* E-0x10 arg2 */
    f[4] = g_edi;                                        /* E-0x0C saved edi */
    f[5] = g_esi;                                        /* E-0x08 saved esi */
    f[6] = g_ebx;                                        /* E-0x04 saved ebx */
    g_esp = e - 0x1Cu;
    g_edx = f[3];          /* the callee sees edx = count+1, as the original left it */
    guest_tail_jump(GROW_10E520_VA, GUEST_U32(g_ecx + offsetof(SortedArr, arena_0x04)));
    g_esp = e + 8u;        /* the original's ret 4 leaves esp here */
    g_eax = sorted_dword_insert(self, value_pp);   /* the callee clobbers ecx */
}

int arrays_writes_sorted_dword_insert(GuestRange *out, int max)
{
    const SortedArr *a = GUEST(const SortedArr, g_ecx);
    const uint32_t count = GUEST(const SortedData, a->data_0x0C)->count;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(SortedArr));
    return add_write_range(out, max, n, a->data_0x0C, (count + 2u) * 4u);
}

/* 0x0010E720: insert `value` (edx) into the vector at [self+0x0C] before the
 * position `hint` ([esp+8]), where [self+0x04] is a dword offset and the
 * compared end is [self+0x0C] + [self+0x04]*4. A finder call (0x0010E370)
 * prepares the vector, a gap call (0x00040890) opens the slot at the index
 * (hint - base) >> 2, and the value lands at the possibly reallocated base +
 * index*4. Both callees read the frame the original builds, so the glue
 * rebuilds it word for word and tail-jumps into each. The epilogue pops also
 * read those scratch slots, faithfully. */
#define FIND_10E370_VA 0x0010E370u
#define GAP_40890_VA   0x00040890u

typedef struct { uint8_t unknown_0x00[4]; uint32_t offset_0x04; uint32_t capacity_0x08;
                 uint32_t base_0x0C; } DwordVec;   /* +0x04, +0x08, +0x0C */
_Static_assert(offsetof(DwordVec, offset_0x04) == 4, "DwordVec offset");
_Static_assert(offsetof(DwordVec, capacity_0x08) == 8, "DwordVec capacity");
_Static_assert(offsetof(DwordVec, base_0x0C) == 0xC, "DwordVec base");

/* 1 when a gap must be opened, 0 when the found pointer is returned untouched */
static int vector_insert_decide(uint32_t self_va, uint32_t value, uint32_t found,
                                uint32_t *index)
{
    const DwordVec *v = GUEST(const DwordVec, self_va);
    const uint32_t base = v->base_0x0C;
    if (found != base + v->offset_0x04 * 4u && value >= GUEST_U32(found))
        return 0;
    *index = (uint32_t)((int32_t)(found - base) >> 2);
    return 1;
}

static uint32_t vector_insert_slot(uint32_t self_va, uint32_t value, uint32_t index)
{
    const uint32_t slot = GUEST(const DwordVec, self_va)->base_0x0C + index * 4u;
    if (slot)
        GUEST_U32(slot) = value;
    return slot;
}

/* thiscall ecx=vector, edx=value; ret; eax = slot written */
void arrays_glue_dword_vector_insert(void)
{
    const uint32_t e = g_esp, self = g_ecx, value = g_edx;
    uint32_t *f = GUEST(uint32_t, e - 0x20u);
    f[0] = GUEST_CALL_RETURN_MARK;   /* E-0x20 return-address slot */
    f[1] = e - 4u;                   /* E-0x1C finder arg0: &[E-4] */
    f[2] = e - 8u;                   /* E-0x18 finder arg1: &[E-8] */
    f[3] = g_edi;                    /* E-0x14 saved edi */
    f[4] = g_esi;                    /* E-0x10 saved esi */
    f[5] = g_ebx;                    /* E-0x0C saved ebx */
    f[6] = value;                    /* E-0x08 scratch: the finder's input */
    g_esp = e - 0x20u;
    g_edx = value;
    guest_tail_jump(FIND_10E370_VA, self);          /* ret 8 -> esp = E-14 */
    const uint32_t found = GUEST_U32(e - 4u);       /* the finder's answer */
    uint32_t index = 0;
    uint32_t result = found;
    if (vector_insert_decide(self, value, found, &index)) {
        const DwordVec *v = GUEST(const DwordVec, self);
        f[1] = found + 4u;           /* E-0x1C gap arg0 slot: found+4 scratch */
        f[2] = found;                /* E-0x18 gap arg1 slot: found scratch */
        g_esp = e - 0x20u;
        g_edx = v->base_0x0C + v->offset_0x04 * 4u;
        g_esi = index;
        guest_tail_jump(GAP_40890_VA, self);        /* ret 8 -> esp = E-14 */
        result = vector_insert_slot(self, value, index);
    }
    g_edi = GUEST_U32(e - 0x14u);    /* the epilogue pops restore from the frame */
    g_esi = GUEST_U32(e - 0x10u);
    g_ebx = GUEST_U32(e - 0x0Cu);
    g_eax = result;
    g_esp = e + 4u;
}

int arrays_writes_dword_vector_insert(GuestRange *out, int max)
{
    const DwordVec *v = GUEST(const DwordVec, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(DwordVec));
    n = add_write_range(out, max, n, v->base_0x0C, 0x4000u);   /* finder + gap work */
    return add_write_range(out, max, n, 0x0020A000u, 0x1000u); /* the counter page */
}

/* 0x000CEEE0: look up a scaled int16 table. [self] is the base of count=[self+4]
 * 0xC-byte entries: an int16 value at +0, a key-list pointer at +4 and its count
 * at +8 (list items stride 0x14, key at +0). Scan the values four at a time
 * while probe > value * scale (scale at 0x232960), then one at a time to the
 * first entry that is not above; from that entry on, search each key list for
 * key. Found: the original stores the entry's int16 into the float argument
 * slot (slot_va) and filds it, so ST0 = (double)value * scale and eax = the
 * table base; the key-search prologue first parks the base in that slot, so a
 * search that runs out leaves the base there. Not found without entering the
 * search: ST0 = the constant at 0x2262E8 and eax = the scan index, slot kept. */
#define SCALE_232960_VA 0x00232960u
#define SCALE_CONST_VA  0x002262E8u

typedef struct { uint32_t base_0x00; uint32_t count_0x04; } ScaleTable;   /* +0x00, +0x04 */
_Static_assert(offsetof(ScaleTable, base_0x00) == 0, "ScaleTable base");
_Static_assert(offsetof(ScaleTable, count_0x04) == 4, "ScaleTable count");

typedef struct { int16_t value_0x00; uint8_t unknown_0x02[2];
                 uint32_t keys_0x04; uint32_t keys_count_0x08; } ScaleEntry;  /* +0x00, +0x04, +0x08 */
_Static_assert(offsetof(ScaleEntry, value_0x00) == 0, "ScaleEntry value");
_Static_assert(offsetof(ScaleEntry, keys_0x04) == 4, "ScaleEntry keys");
_Static_assert(offsetof(ScaleEntry, keys_count_0x08) == 8, "ScaleEntry keys_count");

typedef struct { uint32_t key_0x00; uint8_t unknown_0x04[0x10]; } ScaleKeyItem;  /* +0x00 key */
_Static_assert(offsetof(ScaleKeyItem, key_0x00) == 0, "ScaleKeyItem key");
_Static_assert(sizeof(ScaleKeyItem) == 0x14, "ScaleKeyItem size");
_Static_assert(sizeof(ScaleEntry) == 0xC, "ScaleEntry size");

/* 1 while probe > value(i) * scale; NaN counts as not above, as the original's
 * float compare-and-below-or-equal does */
static int scale_above(uint32_t base, uint32_t i, float probe, float scale)
{
    const int16_t v = GUEST(const ScaleEntry, base + i * sizeof(ScaleEntry))->value_0x00;
    return probe > (float)(int32_t)v * scale;
}

/* 1 if entry i's key list holds key (empty lists skip) */
static int scale_entry_has_key(uint32_t base, uint32_t i, uint32_t key)
{
    const ScaleEntry *e = GUEST(const ScaleEntry, base + i * sizeof(ScaleEntry));
    if ((int32_t)e->keys_count_0x08 <= 0)
        return 0;
    for (uint32_t j = 0; (int32_t)j < (int32_t)e->keys_count_0x08; j++)
        if (GUEST_U32(e->keys_0x04 + j * sizeof(ScaleKeyItem)) == key)
            return 1;
    return 0;
}

static double scale_lookup(uint32_t self_va, uint32_t key, float probe,
                           uint32_t slot_va, uint32_t *eax_out)
{
    const ScaleTable *t = GUEST(const ScaleTable, self_va);
    const uint32_t base = t->base_0x00;
    const uint32_t count = t->count_0x04;
    const float scale = *GUEST(const float, SCALE_232960_VA);
    uint32_t i = 0;
    if ((int32_t)count >= 4) {
        for (;;) {
            if (!scale_above(base, i, probe, scale))
                break;
            if (!scale_above(base, i + 1u, probe, scale)) { i++; break; }
            if (!scale_above(base, i + 2u, probe, scale)) { i += 2u; break; }
            if (!scale_above(base, i + 3u, probe, scale)) { i += 3u; break; }
            i += 4u;
            if (!((int32_t)i < (int32_t)count - 3))
                break;
        }
    }
    if ((int32_t)i < (int32_t)count) {
        while ((int32_t)i < (int32_t)count) {
            if (!scale_above(base, i, probe, scale))
                break;                    /* this index is the found one */
            i++;
        }
    }
    if ((int32_t)i < (int32_t)count)
        GUEST_U32(slot_va) = base;        /* the search parks the base here */
    for (; (int32_t)i < (int32_t)count; i++) {
        if (scale_entry_has_key(base, i, key)) {
            const int16_t v = GUEST(const ScaleEntry, base + i * sizeof(ScaleEntry))->value_0x00;
            GUEST_U32(slot_va) = (uint32_t)(int32_t)v;
            *eax_out = base;
            return x87_mul((double)(int32_t)v, (double)scale);
        }
    }
    *eax_out = i;
    return *GUEST(const float, SCALE_CONST_VA);
}

/* thiscall ecx=table, key at [esp+4], probe float at [esp+8]; ret 8; ST0 */
void arrays_glue_scale_lookup(void)
{
    const uint32_t key = GUEST_U32(g_esp + 4u);
    const float probe = *GUEST(const float, g_esp + 8u);
    uint32_t out_eax = 0;
    const double r = scale_lookup(g_ecx, key, probe, g_esp + 8u, &out_eax);
    g_eax = out_eax;
    guest_return(8);
    guest_return_st0(r);
}

int arrays_writes_scale_lookup(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 8u, 4u);  /* the frame scratch slot */
}

/* 0x0009E0D0: drop the records between two interior pointers of a record
 * array. count = [self], data = [self+8], records 0x14 bytes. n1 = (dst-src)/20
 * records are removed: the records from dst+src-delta onward shift down over
 * src, the count drops by n1, and the vacated n1 records get the free marker
 * 0x229C38 in their first dword. eax = new count when nothing was removed,
 * count*20 after the marker loop. The /20 is the compiler's magic-number
 * signed division, reproduced exactly. */
#define REC_FREE_MARK_VA 0x00229C38u
#define REC_STRIDE       20u

typedef struct { uint32_t count_0x00; uint8_t unknown_0x04[4];
                 uint32_t data_0x08; } RecArr;   /* +0x00, +0x08 */
typedef struct { uint32_t mark_0x00; uint32_t w_0x04; uint32_t w_0x08;
                 uint32_t w_0x0C; uint32_t w_0x10; } Record20;
_Static_assert(offsetof(RecArr, count_0x00) == 0, "RecArr count");
_Static_assert(offsetof(RecArr, data_0x08) == 8, "RecArr data");
_Static_assert(sizeof(Record20) == 0x14, "Record20 size");

/* the compiler's signed /20: imul.hi by 0x66666667, sar 3, sign correction */
static int32_t rec_div20(int32_t n)
{
    const int32_t hi = (int32_t)(((int64_t)0x66666667 * (int64_t)n) >> 32);
    return (hi >> 3) + (int32_t)((uint32_t)(hi >> 3) >> 31);
}

static uint32_t records_drop_between(uint32_t self_va, uint32_t src, uint32_t dst)
{
    RecArr *a = GUEST(RecArr, self_va);
    const uint32_t data = a->data_0x08;
    const int32_t n1 = rec_div20((int32_t)(dst - src));
    const int32_t ncopy = rec_div20((int32_t)(a->count_0x00 * REC_STRIDE + data - dst));
    const int32_t sidx = rec_div20((int32_t)(src - data));
    int32_t count;
    if (ncopy > 0) {
        Record20 *d = GUEST(Record20, data + (uint32_t)sidx * REC_STRIDE);
        Record20 *s = GUEST(Record20, data + (uint32_t)(sidx + n1) * REC_STRIDE);
        for (int32_t i = 0; i < ncopy; i++, d++, s++) {
            d->w_0x04 = s->w_0x04;
            d->w_0x08 = s->w_0x08;
            d->w_0x0C = s->w_0x0C;
            d->w_0x10 = s->w_0x10;
        }
    }
    count = (int32_t)a->count_0x00 - n1;
    a->count_0x00 = (uint32_t)count;
    if (n1 <= 0)
        return (uint32_t)count;
    {
        Record20 *p = GUEST(Record20, data + (uint32_t)count * REC_STRIDE);
        for (int32_t i = 0; i < n1; i++, p++)
            p->mark_0x00 = REC_FREE_MARK_VA;
    }
    return (uint32_t)count * REC_STRIDE + (uint32_t)n1 * REC_STRIDE;
}

void arrays_glue_records_drop_between(void)
{
    const uint32_t src = guest_arg(0);
    const uint32_t dst = guest_arg(1);
    g_eax = records_drop_between(g_ecx, src, dst);
    guest_return(8);
}

int arrays_writes_records_drop_between(GuestRange *out, int max)
{
    const RecArr *a = GUEST(const RecArr, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(RecArr));
    n = add_write_range(out, max, n, a->data_0x08, 0x4000u);
    return add_write_range(out, max, n, REC_FREE_MARK_VA, 4u);  /* the marker page */
}

/* 0x00049BD0: erase the first element equal to the caller's value from the
 * dword array at self + 0x9C (count *4 words at [self+0xA4]); when the value
 * is absent (or the array empty) the slot just past the end is erased
 * instead — the original's own fallthrough. thiscall, 1 stack arg; ret 4. */
#define ARRAY_ERASE_49BD0_VA 0x00011C50u

typedef struct { uint8_t unknown_0x00[0x9C]; uint32_t count_0x9C; uint8_t unknown_0xA0[4]; uint32_t base_0xA4; } Array9C;
_Static_assert(offsetof(Array9C, count_0x9C) == 0x9C, "Array9C");
_Static_assert(offsetof(Array9C, base_0xA4) == 0xA4, "Array9C");

static void array_erase_value(uint32_t self, uint32_t value)
{
    const Array9C *a = GUEST(const Array9C, self);
    const uint32_t span = a->count_0x9C << 2;
    uint32_t p = a->base_0xA4;
    const uint32_t end = p + span;
    if (p != end) {
        for (;;) {
            if (GUEST_U32(p) == value)
                break;
            p += 4u;
            if (p == end) { p = end; break; }
        }
    } else {
        p = end;
    }
    const uint32_t args[2] = { p, p + 4u };
    guest_call(ARRAY_ERASE_49BD0_VA, self + (uint32_t)offsetof(Array9C, count_0x9C), 0, 2, args);
}

void arrays_glue_array_erase_value(void)
{
    array_erase_value(g_ecx, guest_arg(0));
    guest_return(4);
}

int arrays_writes_array_erase_value(GuestRange *out, int max)
{
    const Array9C *a = GUEST(const Array9C, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + 0x9Cu, 8u);
    n = add_write_range(out, max, n, g_ecx + 0xA4u, 4u);
    return add_write_range(out, max, n, a->base_0xA4, (a->count_0x9C << 2) + 8u);
}

/* 0x00089440: the same erase-by-value search as 0x00049BD0 for the dword
 * array at self + 4 (count at +4, data at [self+0xC]).
 * thiscall, 1 stack arg; ret 4. */
#define ARRAY_ERASE_89440_VA 0x00011C50u

typedef struct { uint8_t unknown_0x00[4]; uint32_t count_0x04; uint8_t unknown_0x08[4]; uint32_t base_0x0C; } Array4;
_Static_assert(offsetof(Array4, count_0x04) == 4, "Array4");
_Static_assert(offsetof(Array4, base_0x0C) == 0xC, "Array4");

static void array4_erase_value(uint32_t self, uint32_t value)
{
    const Array4 *a = GUEST(const Array4, self);
    const uint32_t span = a->count_0x04 << 2;
    uint32_t p = a->base_0x0C;
    const uint32_t end = p + span;
    if (p != end) {
        for (;;) {
            if (GUEST_U32(p) == value)
                break;
            p += 4u;
            if (p == end) { p = end; break; }
        }
    } else {
        p = end;
    }
    const uint32_t args[2] = { p, p + 4u };
    guest_call(ARRAY_ERASE_89440_VA, self + (uint32_t)offsetof(Array4, count_0x04), 0, 2, args);
}

void arrays_glue_array4_erase_value(void)
{
    array4_erase_value(g_ecx, guest_arg(0));
    guest_return(4);
}

int arrays_writes_array4_erase_value(GuestRange *out, int max)
{
    const Array4 *a = GUEST(const Array4, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + 4u, 4u);
    return add_write_range(out, max, n, a->base_0x0C, (a->count_0x04 << 2) + 8u);
}

/* 0x00091600: shift a run of 24-byte records inside self's array (count at
 * +0, data at +8): the byte arguments are turned into record counts by the
 * signed /24 magic, the run of t2 records is copied from offset (t3+t1)*24
 * down to t3*24, and the count always loses t1 records. The loop counts down in the
 * second argument's slot, so a copy leaves 0 there.
 * thiscall, 2 stack args; ret 8; eax = new count. */
typedef struct { int32_t count_0x00; uint8_t unknown_0x04[4]; uint32_t data_0x08; } Array24_91600;
_Static_assert(offsetof(Array24_91600, data_0x08) == 8, "Array24_91600");

static uint32_t shift_records_91600(uint32_t self, int32_t from, int32_t to, uint32_t ctr_slot)
{
    Array24_91600 *a = GUEST(Array24_91600, self);
    const int32_t count = a->count_0x00;
    const uint32_t base = a->data_0x08;
    const int32_t t1 = (to - from) / 24;
    const int32_t t2 = (count * 24 - to + (int32_t)base) / 24;
    const int32_t t3 = (from - (int32_t)base) / 24;
    if (t2 > 0) {
        uint32_t dst = (uint32_t)(t3 * 24) + base;
        uint32_t src = (uint32_t)((t3 + t1) * 24) + base;
        for (int32_t i = 0; i < t2; i++) {
            const uint32_t *s = GUEST(const uint32_t, src);
            uint32_t *d = GUEST(uint32_t, dst);
            for (uint32_t w = 0; w < 6u; w++)
                d[w] = s[w];
            dst += 24u;
            src += 24u;
        }
        *GUEST(int32_t, ctr_slot) = 0;
    }
    a->count_0x00 = (int32_t)(count - t1);
    return (uint32_t)(count - t1);
}

void arrays_glue_shift_records(void)
{
    g_eax = shift_records_91600(g_ecx, (int32_t)guest_arg(0), (int32_t)guest_arg(1), g_esp + 8u);
    guest_return(8);
}

int arrays_writes_shift_records(GuestRange *out, int max)
{
    const Array24_91600 *a = GUEST(const Array24_91600, g_ecx);
    const int32_t count = a->count_0x00;
    const uint32_t base = a->data_0x08;
    const int32_t t2 = (count * 24 - (int32_t)guest_arg(1) + (int32_t)base) / 24;
    const int32_t t3 = ((int32_t)guest_arg(0) - (int32_t)base) / 24;
    int n = add_write_range(out, max, 0, g_ecx, 4u);
    if (t2 <= 0)
        return n;
    n = add_write_range(out, max, n, g_esp + 8u, 4u);
    return add_write_range(out, max, n, (uint32_t)(t3 * 24) + base, (uint32_t)t2 * 24u);
}

/* 0x0005AE00: open a gap of g = (arg0 - arg1)/8 records at arg1 in the inline
 * array of 8-byte records at self (count at +0, records at +4): the n records
 * from arg1 up move g places higher, the last ones first, and the count gains g.
 * The original does it in two loops, m then s records, and leaves s in the first
 * argument's slot. (Its first loop also tests the destination for null, which an
 * address inside the array never is.) thiscall, 2 stack args; ret 8; eax = new count. */
typedef struct { uint32_t word[2]; } Record8;
typedef struct {
    int32_t count;               /* +0x00 */
    Record8 records[];           /* +0x04  inline, count of them */
} Record8Vector;
_Static_assert(sizeof(Record8) == 8, "Record8 size");
_Static_assert(offsetof(Record8Vector, records) == 4, "Record8Vector layout");

typedef struct {
    int32_t gap;                 /* places to open */
    int32_t head;                /* records the first loop moves */
    int32_t tail;                /* records the second loop moves */
} GapSplit8;

static GapSplit8 gap8_split(uint32_t self, uint32_t new_end, uint32_t at)
{
    const Record8Vector *v = GUEST(const Record8Vector, self);
    const uint32_t first = self + (uint32_t)offsetof(Record8Vector, records);
    const uint32_t end = first + (uint32_t)v->count * (uint32_t)sizeof(Record8);
    const int32_t gap = (int32_t)(new_end - at) >> 3;      /* byte differences, shifted as the original does */
    const int32_t above = (int32_t)(end - at) >> 3;
    if (above <= 0)
        return (GapSplit8){ gap, 0, 0 };
    return (GapSplit8){ gap, gap, above - gap };
}

static int32_t gap8_moved(GapSplit8 split)
{
    return (split.head > 0 ? split.head : 0) + (split.tail > 0 ? split.tail : 0);
}

static uint32_t gap_shift_records(uint32_t self, GapSplit8 split)
{
    Record8Vector *v = GUEST(Record8Vector, self);
    const int32_t moved = gap8_moved(split);
    int32_t from = v->count - 1;
    for (int32_t k = 0; k < moved; k++, from--)
        v->records[from + split.gap] = v->records[from];
    v->count += split.gap;
    return (uint32_t)v->count;
}

void arrays_glue_gap_shift_records(void)
{
    const GapSplit8 split = gap8_split(g_ecx, guest_arg(0), guest_arg(1));
    g_eax = gap_shift_records(g_ecx, split);
    *GUEST(int32_t, g_esp + 4u) = split.tail;
    guest_return(8);
}

int arrays_writes_gap_shift_records(GuestRange *out, int max)
{
    const GapSplit8 split = gap8_split(g_ecx, guest_arg(0), guest_arg(1));
    const int32_t moved = gap8_moved(split);
    const int32_t lowest = GUEST(const Record8Vector, g_ecx)->count + split.gap - moved;
    int n = add_write_range(out, max, 0, g_ecx, 4u);
    n = add_write_range(out, max, n, g_esp + 4u, 4u);
    if (moved > 0)
        n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Record8Vector, records)
                            + (uint32_t)lowest * (uint32_t)sizeof(Record8), (uint32_t)moved * (uint32_t)sizeof(Record8));
    return n;
}

/* 0x00037EA0: binary-search self's sorted array of 0x1C-byte records (count
 * at +0, data at +8, key dword at +0 of each record) for the value behind
 * the caller's key pointer; store into the caller's out pointer the exact
 * record, or the insertion slot when absent, or the bare base when the
 * array is empty. thiscall, 2 stack args (out, key*); ret 8; eax = out. */
typedef struct { int32_t key_0x00; uint8_t unknown_0x04[0x18]; } Rec28_37EA0;
_Static_assert(sizeof(Rec28_37EA0) == 0x1C, "Rec28_37EA0");
typedef struct { int32_t count_0x00; uint8_t unknown_0x04[4]; uint32_t data_0x08; } ArrayHdr37EA0;
_Static_assert(offsetof(ArrayHdr37EA0, data_0x08) == 8, "ArrayHdr37EA0");

static uint32_t search_record_37ea0(uint32_t self, uint32_t out, uint32_t key_va)
{
    const ArrayHdr37EA0 *hdr = GUEST(const ArrayHdr37EA0, self);
    const int32_t count = hdr->count_0x00;
    const uint32_t base = hdr->data_0x08;
    if (count == 0) {
        *GUEST(uint32_t, out) = base;
        return out;
    }
    {
        const Rec28_37EA0 *recs = GUEST(const Rec28_37EA0, base);
        const int32_t key = GUEST(const int32_t, key_va)[0];
        int32_t lo = 0, hi = count - 1, idx = 0;
        if (hi >= 0) {
            for (;;) {
                const int32_t v = recs[idx = (lo + hi) / 2].key_0x00;
                if (v <= key) {
                    if (v >= key) {
                        *GUEST(uint32_t, out) = base + (uint32_t)(idx * 0x1C);
                        return out;
                    }
                    lo = idx + 1;
                } else {
                    hi = idx - 1;
                }
                if (lo > hi)
                    break;
            }
        }
        if (recs[idx].key_0x00 < key)
            idx++;
        *GUEST(uint32_t, out) = base + (uint32_t)(idx * 0x1C);
        return out;
    }
}

void arrays_glue_search_record(void)
{
    g_eax = search_record_37ea0(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int arrays_writes_search_record(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 4u);
}

/* 0x0008A730: shift a run of 72-byte records down inside self's array
 * (count at +4, data at +0xC): the byte arguments become record counts by
 * the signed /72 magic, n records copy from (a+b)*72 down to a*72, the
 * count loses b, and the loop counts down in the second argument's slot, so a
 * copy leaves 0 there. thiscall, 2 stack args; ret 8; eax = new count. */
typedef struct { uint8_t unknown_0x00[4]; int32_t count_0x04; uint8_t unknown_0x08[4]; uint32_t data_0x0C; } Array72_8A730;
_Static_assert(offsetof(Array72_8A730, count_0x04) == 4, "Array72_8A730");
_Static_assert(offsetof(Array72_8A730, data_0x0C) == 0xC, "Array72_8A730");

static uint32_t shift_records_72(uint32_t self, int32_t a0, int32_t a1, uint32_t ctr_slot)
{
    Array72_8A730 *a = GUEST(Array72_8A730, self);
    const int32_t count = a->count_0x04;
    const uint32_t base = a->data_0x0C;
    const int32_t b = (a1 - a0) / 72;
    const int32_t n = (count * 72 - a1 + (int32_t)base) / 72;
    const int32_t idx = (a0 - (int32_t)base) / 72;
    if (n > 0) {
        uint32_t dst = (uint32_t)(idx * 72) + base;
        uint32_t src = (uint32_t)((idx + b) * 72) + base;
        for (int32_t i = 0; i < n; i++) {
            const uint32_t *s = GUEST(const uint32_t, src);
            uint32_t *d = GUEST(uint32_t, dst);
            for (uint32_t w = 0; w < 18u; w++)
                d[w] = s[w];
            dst += 72u;
            src += 72u;
        }
        *GUEST(int32_t, ctr_slot) = 0;
    }
    a->count_0x04 = count - b;
    return (uint32_t)(count - b);
}

void arrays_glue_shift_records_72(void)
{
    g_eax = shift_records_72(g_ecx, (int32_t)guest_arg(0), (int32_t)guest_arg(1), g_esp + 8u);
    guest_return(8);
}

int arrays_writes_shift_records_72(GuestRange *out, int max)
{
    const Array72_8A730 *a = GUEST(const Array72_8A730, g_ecx);
    const int32_t count = a->count_0x04;
    const uint32_t base = a->data_0x0C;
    const int32_t n = (count * 72 - (int32_t)guest_arg(1) + (int32_t)base) / 72;
    const int32_t idx = ((int32_t)guest_arg(0) - (int32_t)base) / 72;
    int k = add_write_range(out, max, 0, g_ecx + 4u, 4u);
    if (n > 0) {
        k = add_write_range(out, max, k, g_esp + 8u, 4u);
        k = add_write_range(out, max, k, (uint32_t)(idx * 72) + base, (uint32_t)n * 72u);
    }
    return k;
}

/* 0x0005FE50: look up key (ecx) in the slot table of the context edx: the
 * table is the one behind +0x1C when [[edx+0x18]+0x10] is 0xA or 1, else a
 * null context; slots are 0x44 bytes with the key at +0 and an i16 record
 * index at +6. Stores the slot into *arg1 and, for a nonnegative index,
 * [edx+0x4C] + index*0xF0 into *arg0. thiscall, 2 stack args (out0, out1);
 * ret 8; al = found. */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t mode_ref_0x18;
    uint32_t tbl_0x1C;
    uint8_t  unknown_0x20[0x2C];
    uint32_t base_0x4C;
    uint8_t  unknown_0x50[0x20];
    uint32_t slots_0x70;
    int32_t  count_0x74;
} Ctx5FE50;
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t mode_0x10; } ModeObj5FE50;
typedef struct { uint32_t key_0x00; uint8_t unknown_0x04[2]; int16_t idx_0x06; } Slot5FE50;
_Static_assert(offsetof(Ctx5FE50, mode_ref_0x18) == 0x18, "Ctx5FE50");
_Static_assert(offsetof(Ctx5FE50, tbl_0x1C) == 0x1C, "Ctx5FE50");
_Static_assert(offsetof(Ctx5FE50, base_0x4C) == 0x4C, "Ctx5FE50");
_Static_assert(offsetof(Ctx5FE50, slots_0x70) == 0x70, "Ctx5FE50");
_Static_assert(offsetof(Ctx5FE50, count_0x74) == 0x74, "Ctx5FE50");
_Static_assert(offsetof(ModeObj5FE50, mode_0x10) == 0x10, "ModeObj5FE50");
_Static_assert(offsetof(Slot5FE50, idx_0x06) == 6, "Slot5FE50");

static bool find_slot_5fe50(uint32_t key, uint32_t ctx, uint32_t out0, uint32_t out1)
{
    const Ctx5FE50 *c = GUEST(const Ctx5FE50, ctx);
    const uint32_t mode = GUEST(const ModeObj5FE50, c->mode_ref_0x18)->mode_0x10;
    const uint32_t tbl = (mode == 0xAu || mode == 1u) ? c->tbl_0x1C : 0u;
    const int32_t count = GUEST(const Ctx5FE50, tbl)->count_0x74;
    int32_t i = 0;
    *GUEST(uint32_t, out0) = 0u;
    *GUEST(uint32_t, out1) = 0u;
    if (count <= 0)
        return false;
    for (;;) {
        const uint32_t slot = GUEST(const Ctx5FE50, tbl)->slots_0x70 + (uint32_t)(i * 0x44);
        if (GUEST(const Slot5FE50, slot)->key_0x00 == key) {
            const int32_t idx = GUEST(const Slot5FE50, slot)->idx_0x06;
            *GUEST(uint32_t, out1) = slot;
            if (idx >= 0 && tbl != 0u)
                *GUEST(uint32_t, out0) = GUEST(const Ctx5FE50, tbl)->base_0x4C
                                       + (uint32_t)(idx * 0xF0);
            return true;
        }
        i++;
        if (i >= count)
            return false;
    }
}

void arrays_glue_find_slot(void)
{
    const bool found = find_slot_5fe50(g_ecx, g_edx, guest_arg(0), guest_arg(1));
    g_eax = (g_eax & ~0xFFu) | (found ? 1u : 0u);
    guest_return(8);
}

int arrays_writes_find_slot(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), 4u);
    return add_write_range(out, max, n, guest_arg(1), 4u);
}

/* 0x000E36C0: insert into the open map at self+0x20: key and value come
 * through pointers to the caller's own arg slots; the entry address
 * lands in a local slot that also becomes the return ecx. eax = that
 * local slot. */
static uint32_t map_insert_via_slots(uint32_t self, uint32_t slot, uint32_t key_slot)
{
    uint32_t args[3];
    *GUEST(uint32_t, slot) = self;
    args[0] = slot;
    args[1] = key_slot;
    args[2] = key_slot + 4u;
    guest_call_raw(0x000E33D0u, self + 0x20u, 0u, 3u, args);
    return GUEST_U32(slot);           /* the popped ecx */
}
void arrays_glue_map_insert_via_slots(void)
{
    const uint32_t slot = g_esp - 4u;
    g_ecx = map_insert_via_slots(g_ecx, slot, g_esp + 4u);
    g_eax = slot;
    guest_return(8);
}
int arrays_writes_map_insert_via_slots(GuestRange *out, int max)
{
    const OpenMap *map = GUEST(const OpenMap, g_ecx + 0x20u);
    uint32_t i = map_probe_free(map, GUEST_U32(g_esp + 4u));
    uint32_t e = map->entries + i * 8u;
    int n = add_write_range(out, max, 0, g_ecx + 0x20u + 0x0Cu, 4u);
    n = add_write_range(out, max, n, map->free + 4u * i, 4u);
    if (e)
        n = add_write_range(out, max, n, e, 8u);
    return n;
}

/* 0x0008A8E0: binary search self's 72-byte record array (count at +4,
 * data at +0xC) for the key at [key_slot]. An exact hit stores the record
 * address into *out_slot; otherwise the array is re-probed at the last
 * midpoint and, if that record is below the key, the next one is chosen
 * (upper-bound insertion point). An empty array just publishes its data
 * pointer through out_slot and returns. thiscall, 2 stack args
 * (out pointer, key pointer); ret 8; eax = the out pointer. */
static uint32_t find_record_slot(uint32_t self, uint32_t out_slot, uint32_t key_slot)
{
    const Array72_8A730 *a = GUEST(const Array72_8A730, self);
    const uint32_t out = GUEST_U32(out_slot);
    const uint32_t count = (uint32_t)a->count_0x04;
    uint32_t idx = 0u;
    int32_t hi, lo = 0;
    if (count == 0u) {
        *GUEST(uint32_t, out) = a->data_0x0C;
        return out;
    }
    hi = (int32_t)(count - 1u);
    if (hi >= 0) {
        const uint32_t arr = a->data_0x0C;
        const uint32_t key = GUEST_U32(GUEST_U32(key_slot));
        for (;;) {
            const int32_t sum = hi + lo;
            const int32_t mid = (sum - (sum < 0 ? -1 : 0)) >> 1;
            const uint32_t rec_addr = arr + (uint32_t)mid * 72u;
            const uint32_t rec = GUEST_U32(rec_addr);
            idx = (uint32_t)mid;
            if (rec > key) {
                hi = mid - 1;
            } else if (rec == key) {
                *GUEST(uint32_t, out) = rec_addr;
                return out;
            } else {
                lo = mid + 1;
            }
            if (!(lo <= hi))
                break;
        }
    }
    {
        const uint32_t arr = a->data_0x0C;
        const uint32_t key = GUEST_U32(GUEST_U32(key_slot));
        const uint32_t probe_addr = arr + idx * 72u;
        if (GUEST_U32(probe_addr) < key) {
            const uint32_t next_addr = probe_addr + 72u;
            *GUEST(uint32_t, out) = next_addr;
        } else {
            *GUEST(uint32_t, out) = probe_addr;
        }
    }
    return out;
}
void arrays_glue_find_record_slot(void)
{
    g_eax = find_record_slot(g_ecx, g_esp + 4u, g_esp + 8u);
    guest_return(8);
}
int arrays_writes_find_record_slot(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(g_esp + 4u), 4u);
}

/* 0x0008A970: open a gap of n1 = (arg0 - arg1)/72 records at record
 * index count - q2, where q2 = (base + count*72 - arg1)/72 — i.e. arg1
 * is the insertion pointer and arg0 = arg1 + n1*72 its end. The two
 * backward rep-movsd loops together shift records [count-q2 .. count-1]
 * up by n1; the loop counters are parked in the caller's arg slots.
 * thiscall, 2 stack args; ret 8; eax = new count. */
static int32_t div72_magic(int32_t d)
{
    const int64_t p = (int64_t)(int32_t)0x38E38E39 * (int64_t)d;
    const int32_t hi = (int32_t)((uint64_t)p >> 32);
    const int32_t q = hi >> 4;
    return q + (int32_t)((uint32_t)q >> 31);
}
static void copy72(uint32_t dst, uint32_t src)
{
    const uint32_t *s = GUEST(const uint32_t, src);
    uint32_t *d = GUEST(uint32_t, dst);
    uint32_t w;
    for (w = 0; w < 18u; w++)
        d[w] = s[w];
}
static uint32_t insert_record_gap(uint32_t self, uint32_t slot4, uint32_t slot8)
{
    Array72_8A730 *a = GUEST(Array72_8A730, self);
    const uint32_t arg0 = GUEST_U32(slot4);
    const uint32_t arg1 = GUEST_U32(slot8);
    const int32_t count = a->count_0x04;
    const uint32_t base = a->data_0x0C;
    const int32_t n1 = div72_magic((int32_t)(arg0 - arg1));
    const int32_t q2 = div72_magic((int32_t)(base + (uint32_t)count * 72u - arg1));
    int32_t ctr, shift_n;
    if (q2 > 0) {
        ctr = q2 - n1;
        shift_n = n1;
        *GUEST(int32_t, slot4) = ctr;
    } else {
        ctr = 0;
        shift_n = 0;
        *GUEST(int32_t, slot4) = 0;
    }
    if (shift_n > 0) {
        uint32_t src = base + (uint32_t)(count - 1) * 72u;
        uint32_t dst = base + (uint32_t)(count - 1 + n1) * 72u;
        int32_t j;
        *GUEST(int32_t, slot8) = (count - 1) * 72;
        for (j = shift_n; j != 0; j--) {
            if (dst != 0u)
                copy72(dst, src);
            dst -= 72u;
            src -= 72u;
            *GUEST(int32_t, slot8) = (int32_t)((count - 1) * 72 - (shift_n - j + 1) * 72);
        }
    }
    if (ctr > 0) {
        uint32_t src = base + (uint32_t)(count - 1 - n1) * 72u;
        uint32_t dst = base + (uint32_t)(count - 1) * 72u;
        int32_t j;
        *GUEST(int32_t, slot4) = ctr;
        for (j = ctr; j != 0; j--) {
            copy72(dst, src);
            dst -= 72u;
            src -= 72u;
            *GUEST(int32_t, slot4) = j - 1;
        }
    }
    a->count_0x04 = count + n1;
    return (uint32_t)(count + n1);
}
void arrays_glue_insert_record_gap(void)
{
    const uint32_t self = g_ecx;
    g_eax = insert_record_gap(self, g_esp + 4u, g_esp + 8u);
    g_ecx = self;
    guest_return(8);
}
int arrays_writes_insert_record_gap(GuestRange *out, int max)
{
    const Array72_8A730 *a = GUEST(const Array72_8A730, g_ecx);
    const uint32_t arg0 = guest_arg(0);
    const uint32_t arg1 = guest_arg(1);
    const int32_t count = a->count_0x04;
    const uint32_t base = a->data_0x0C;
    const int32_t n1 = div72_magic((int32_t)(arg0 - arg1));
    const int32_t q2 = div72_magic((int32_t)(base + (uint32_t)count * 72u - arg1));
    int k = add_write_range(out, max, 0, g_ecx + 4u, 4u);
    k = add_write_range(out, max, k, g_esp + 4u, 4u);
    if (n1 > 0)
        k = add_write_range(out, max, k, g_esp + 8u, 4u);
    if (q2 > 0 && q2 + n1 > 0)
        k = add_write_range(out, max, k, base + (uint32_t)(count - q2) * 72u,
                            (uint32_t)(q2 + n1) * 72u);
    return k;
}

/* 0x000363B0: close a gap of n1 = (arg1 - arg0)/20 records in self's
 * 20-byte record array (count at +0, data at +8): arg1 is the gap-end
 * pointer, q2 = (data + count*20 - arg1)/20 records below it, and the
 * gap starts at record idx = (arg0 - data)/20. The copy loop shifts
 * records [idx+n1 .. idx+n1+q2-1] down by n1 (18 of the 20 bytes each),
 * the count loses n1, and each of the n1 orphaned tail records gets a
 * call to the (empty) destructor 0x29B30. thiscall, 2 stack args;
 * ret 8; eax = new count. */
typedef struct { int32_t count_0x00; uint8_t unknown_0x04[4]; uint32_t data_0x08; } Array20_363B0;
_Static_assert(offsetof(Array20_363B0, count_0x00) == 0, "Array20_363B0");
_Static_assert(offsetof(Array20_363B0, data_0x08) == 8, "Array20_363B0");
typedef struct {
    uint32_t w_0x00[4];
    uint8_t b_0x10[2];
    uint8_t unknown_0x12[2];
} Rec20_363B0;
_Static_assert(sizeof(Rec20_363B0) == 20, "Rec20_363B0");
static int32_t div20_magic(int32_t d)
{
    const int64_t p = (int64_t)(int32_t)0x66666667 * (int64_t)d;
    const int32_t hi = (int32_t)((uint64_t)p >> 32);
    const int32_t q = hi >> 3;
    return q + (int32_t)((uint32_t)q >> 31);
}
static void copy18(uint32_t dst, uint32_t src)
{
    const Rec20_363B0 *s = GUEST(const Rec20_363B0, src);
    Rec20_363B0 *d = GUEST(Rec20_363B0, dst);
    d->w_0x00[0] = s->w_0x00[0];
    d->w_0x00[1] = s->w_0x00[1];
    d->w_0x00[2] = s->w_0x00[2];
    d->w_0x00[3] = s->w_0x00[3];
    d->b_0x10[0] = s->b_0x10[0];
    d->b_0x10[1] = s->b_0x10[1];
}
static uint32_t erase_record_gap(uint32_t self, uint32_t slot4, uint32_t slot8)
{
    Array20_363B0 *a = GUEST(Array20_363B0, self);
    const uint32_t arg0 = GUEST_U32(slot4);
    const uint32_t arg1 = GUEST_U32(slot8);
    int32_t count = a->count_0x00;
    const uint32_t data = a->data_0x08;
    const int32_t n1 = div20_magic((int32_t)(arg1 - arg0));
    const int32_t q2 = div20_magic((int32_t)(data + (uint32_t)count * 20u - arg1));
    const int32_t idx = div20_magic((int32_t)(arg0 - data));
    if (q2 > 0) {
        uint32_t src = data + (uint32_t)(idx + n1) * 20u;
        uint32_t dst = data + (uint32_t)idx * 20u;
        int32_t j;
        for (j = q2; j != 0; j--) {
            copy18(dst, src);
            src += 20u;
            dst += 20u;
        }
    }
    count -= n1;
    a->count_0x00 = count;
    if (n1 > 0) {
        uint32_t off = (uint32_t)count * 20u;
        int32_t j;
        for (j = n1; j != 0; j--) {
            const uint32_t rec = data + off;
            guest_call_raw(0x00029B30u, rec, 0u, 0u, NULL);
            off += 20u;
        }
    }
    return (uint32_t)count;
}
void arrays_glue_erase_record_gap(void)
{
    g_eax = erase_record_gap(g_ecx, g_esp + 4u, g_esp + 8u);
    guest_return(8);
}
int arrays_writes_erase_record_gap(GuestRange *out, int max)
{
    const Array20_363B0 *a = GUEST(const Array20_363B0, g_ecx);
    const uint32_t arg0 = guest_arg(0);
    const uint32_t arg1 = guest_arg(1);
    const int32_t count = a->count_0x00;
    const uint32_t data = a->data_0x08;
    const int32_t q2 = div20_magic((int32_t)(data + (uint32_t)count * 20u - arg1));
    const int32_t idx = div20_magic((int32_t)(arg0 - data));
    int k = add_write_range(out, max, 0, g_ecx, 4u);
    if (q2 > 0)
        k = add_write_range(out, max, k, data + (uint32_t)idx * 20u,
                            (uint32_t)q2 * 20u);
    return k;
}

/* 0x000675D0: open a gap of n1 = (arg0 - arg1)/64 records in self's
 * inline 64-byte record array (count at +0, records from self+4):
 * arg1 is the insertion pointer, q = (data + count*64 - arg1)/64 records
 * below the end, so records [count-q .. count-1] shift up by n1. The
 * original splits the backward copy into a 4-times-unrolled loop over
 * floor(n1/4) groups, a remainder loop for n1 mod 4 records, and a final
 * loop for the remaining q-n1 records; the two arg slots are parked with
 * q-n1 and n1. thiscall, 2 stack args; ret 8; eax = self when the final loop
 * runs (q > 0 and q > n1), else the new count. */
typedef struct { uint32_t w_0x00[16]; } Rec64_675D0;
static void shift_gap64(uint32_t data, int32_t src_idx, int32_t gap,
                        int32_t n, int check_null)
{
    uint32_t src = data + (uint32_t)src_idx * 64u;
    uint32_t dst = data + (uint32_t)(src_idx + gap) * 64u;
    int32_t i;
    for (i = 0; i < n; i++) {
        if (!check_null || dst != 0u) {
            const Rec64_675D0 *s = GUEST(const Rec64_675D0, src);
            Rec64_675D0 *d = GUEST(Rec64_675D0, dst);
            int w;
            for (w = 0; w < 16; w++)
                d->w_0x00[w] = s->w_0x00[w];
        }
        src -= 64u;
        dst -= 64u;
    }
}
static uint32_t insert_record_gap64(uint32_t self, uint32_t slot4, uint32_t slot8)
{
    int32_t count = (int32_t)GUEST_U32(self);
    const uint32_t data = self + 4u;
    const uint32_t arg0 = GUEST_U32(slot4);
    const uint32_t arg1 = GUEST_U32(slot8);
    const int32_t n1 = (int32_t)(arg0 - arg1) >> 6;
    const int32_t q = (int32_t)(data + (uint32_t)count * 64u - arg1) >> 6;
    int32_t tail, groups = 0, idx;
    if (q > 0) {
        *GUEST(int32_t, slot4) = q - n1;
        *GUEST(int32_t, slot8) = n1;
        tail = n1;
    } else {
        *GUEST(int32_t, slot4) = 0;
        *GUEST(int32_t, slot8) = 0;
        tail = 0;
    }
    idx = count - 1;
    if (tail >= 4) {
        groups = ((tail - 4) >> 2) + 1;
        shift_gap64(data, idx, n1, groups * 4, 1);
        idx -= groups * 4;
    }
    if (tail - groups * 4 > 0) {
        shift_gap64(data, idx, n1, tail - groups * 4, 1);
        idx -= tail - groups * 4;
    }
    count += n1;
    *GUEST(int32_t, self) = count;
    if (q <= 0 || q - n1 <= 0)
        return (uint32_t)count;
    shift_gap64(data, idx, n1, q - n1, 0);
    return self;
}
void arrays_glue_insert_record_gap64(void)
{
    g_eax = insert_record_gap64(g_ecx, g_esp + 4u, g_esp + 8u);
    guest_return(8);
}
int arrays_writes_insert_record_gap64(GuestRange *out, int max)
{
    const int32_t count = (int32_t)GUEST_U32(g_ecx);
    const uint32_t data = g_ecx + 4u;
    const uint32_t arg0 = guest_arg(0);
    const uint32_t arg1 = guest_arg(1);
    const int32_t n1 = (int32_t)(arg0 - arg1) >> 6;
    const int32_t q = (int32_t)(data + (uint32_t)count * 64u - arg1) >> 6;
    int k = add_write_range(out, max, 0, g_ecx, 4u);
    k = add_write_range(out, max, k, g_esp + 4u, 4u);
    k = add_write_range(out, max, k, g_esp + 8u, 4u);
    if (q > 0 && q + n1 > 0)
        k = add_write_range(out, max, k, data + (uint32_t)(count - q) * 64u,
                            (uint32_t)(q + n1) * 64u);
    return k;
}

/* 0x000680E0: rebuild the directed-spawn record vector at self+0x6B0 from the
 * sub-records of one 0x11C-byte record of the array at self.
 *
 * The record is the last one (searching down from count-1) whose sub-array
 * count at +8 is non-zero; if none, index 0. The 64-byte vector is cleared
 * (record64_erase over [base, end)), then each 56-byte sub-record at rec+0xC
 * is copied to scratch, a float is drawn from the global generator over the
 * float pair at sub+0x10 (rng_in_range_float), one record is appended to the
 * vector (insert_record_gap64 at the end), and the scratch lands in the new
 * slot with the float at +0x38 and zero at +0x3C; the sub-array end is re-read
 * from the record each round, as the original does. Finally self+0x960 and
 * self+0x994 are zeroed. Returns the sub-array start when the sub-array is
 * empty, self otherwise. */
#define SPAWN_RNG_GEN_680E0 0x00278A58u

typedef struct {
    uint8_t unknown_0x00[8];
    uint32_t sub_count_0x08;         /* number of 56-byte sub-records */
    uint8_t sub_data_0x0C[];         /* the sub-records, inline */
} Rec11C_680E0;

typedef struct {
    uint8_t copied_0x00[0x38];       /* the 56 bytes copied from the sub-record */
    uint32_t rand_0x38;              /* the drawn float, as bits */
    uint32_t zero_0x3C;
} Spawn64_680E0;
_Static_assert(sizeof(Spawn64_680E0) == 0x40, "Spawn64_680E0 size");

typedef struct {
    uint8_t records_0x00[0x6B0];     /* 0x11C-byte records start here */
    uint32_t vec_count_0x6B0;        /* 64-byte spawn vector: count ... */
    uint8_t vec_records_0x6B4[0x298]; /* ... and records, up to 0x94C */
    uint32_t rec_count_0x94C;        /* number of 0x11C-byte records */
    uint8_t unknown_0x950[0x10];
    uint32_t zero_0x960;
    uint8_t unknown_0x964[0x30];
    uint32_t zero_0x994;
} Self680E0;
_Static_assert(offsetof(Self680E0, vec_count_0x6B0) == 0x6B0, "vec at 6B0");
_Static_assert(offsetof(Self680E0, rec_count_0x94C) == 0x94C, "count at 94C");
_Static_assert(offsetof(Self680E0, zero_0x960) == 0x960, "zero at 960");
_Static_assert(offsetof(Self680E0, zero_0x994) == 0x994, "zero at 994");

/* the record index the downward search lands on: last with a non-empty
 * sub-array, else 0 */
static uint32_t spawn_found_index_680E0(uint32_t self)
{
    const Self680E0 *s = GUEST(const Self680E0, self);
    uint32_t found = 0;
    for (int32_t i = (int32_t)s->rec_count_0x94C - 1; i >= 0; i--) {
        const uint32_t rec_va = self + (uint32_t)i * 0x11Cu;
        const uint32_t sub_cnt_va = rec_va + 8u;
        if (GUEST_U32(sub_cnt_va) != 0) {
            found = (uint32_t)i;
            break;
        }
    }
    return found;
}

static uint32_t rebuild_spawn_vector(uint32_t self)
{
    Self680E0 *s = GUEST(Self680E0, self);
    const uint32_t rec_va = self + spawn_found_index_680E0(self) * 0x11Cu;
    const uint32_t sub_cnt_va = rec_va + 8u;
    const uint32_t sub_start = rec_va + 0xCu;

    const uint32_t vec = self + (uint32_t)offsetof(Self680E0, vec_count_0x6B0);
    const uint32_t base = vec + 4u;
    const uint32_t erase_args[2] = { base, base + s->vec_count_0x6B0 * 64u };
    guest_call(0x00067480u, vec, 0u, 2, erase_args);

    uint32_t sub = sub_start;
    uint32_t sub_end = sub_start + GUEST_U32(sub_cnt_va) * 0x38u;
    while (sub != sub_end) {
        uint32_t scratch[14];
        memcpy(scratch, GUEST(void, sub), sizeof scratch);
        const uint32_t range_va = sub + 0x10u;
        guest_call(0x000D4300u, SPAWN_RNG_GEN_680E0, range_va, 1, &range_va);
        const float drawn = (float)guest_pop_st0();

        const uint32_t old_count = GUEST_U32(vec);
        const uint32_t end = base + old_count * 64u;
        const uint32_t append_args[2] = { end + 0x40u, end };
        guest_call(0x000675D0u, vec, 0u, 2, append_args);

        const uint32_t slot = end;
        if (slot != 0) {
            Spawn64_680E0 *out = GUEST(Spawn64_680E0, slot);
            memcpy(out->copied_0x00, scratch, sizeof scratch);
            uint32_t bits;
            memcpy(&bits, &drawn, sizeof bits);
            out->rand_0x38 = bits;
            out->zero_0x3C = 0;
        }
        sub += 0x38u;
        sub_end = sub_start + GUEST_U32(sub_cnt_va) * 0x38u;
    }

    s->zero_0x960 = 0;
    s->zero_0x994 = 0;
    return sub == sub_start ? sub_start : self;
}

void arrays_glue_rebuild_spawn_vector(void)
{
    g_eax = rebuild_spawn_vector(g_ecx);
    guest_return(0);
}

int arrays_writes_rebuild_spawn_vector(GuestRange *out, int max)
{
    const uint32_t self = g_ecx;
    const uint32_t rec_va = self + spawn_found_index_680E0(self) * 0x11Cu;
    const uint32_t sub_cnt_va = rec_va + 8u;
    const uint32_t sub_count = GUEST_U32(sub_cnt_va);
    const uint32_t vec = self + (uint32_t)offsetof(Self680E0, vec_count_0x6B0);
    int k = add_write_range(out, max, 0, vec, 4u + sub_count * 64u);   /* emptied, then refilled */
    k = add_write_range(out, max, k, self + 0x960u, 4u);
    k = add_write_range(out, max, k, self + 0x994u, 4u);
    return add_write_range(out, max, k, SPAWN_RNG_GEN_680E0, 4u);
}

/* ---------------------------------------------------------------------
 * Batch 42: the std::vector range operations for the two element sizes
 * the title uses (0x4C and 0x1C bytes). The magic constants in the
 * originals are the compiler's signed division by the element size;
 * the differences are always exact multiples, so plain C division is
 * faithful.
 * ------------------------------------------------------------------- */

static void copy_dwords_n(uint32_t dst, uint32_t src, uint32_t n)
{
    uint32_t *d = GUEST(uint32_t, dst);
    const uint32_t *s = GUEST(const uint32_t, src);
    uint32_t i;
    for (i = 0; i < n; i++)
        d[i] = s[i];
}

typedef struct {
    uint8_t pad_0x00[4];
    uint32_t count_0x04;
    uint8_t pad_0x08[4];
    uint32_t data_0x0C;
} VecHdr;
_Static_assert(offsetof(VecHdr, count_0x04) == 4u, "vec count offset");
_Static_assert(offsetof(VecHdr, data_0x0C) == 0xCu, "vec data offset");

/* 0x00059C40: erase [first, last) from the 0x4C-stride vector at self:
 * shift the elements above the gap down over it and shrink the count.
 * The result is the new count. */
static uint32_t erase_range_76(uint32_t self, uint32_t first, uint32_t last, uint32_t ctr_slot)
{
    const VecHdr *v = GUEST(const VecHdr, self);
    const uint32_t count = v->count_0x04;
    const uint32_t data = v->data_0x0C;
    const uint32_t n_removed = (uint32_t)((int32_t)(last - first) / 76);
    const int32_t n_after = (int32_t)(data + count * 76u - last) / 76;
    const uint32_t first_idx = (uint32_t)((int32_t)(first - data) / 76);
    int32_t i;
    for (i = 0; i < n_after; i++) {
        const uint32_t dst = data + (first_idx + (uint32_t)i) * 76u;
        const uint32_t src = data + (first_idx + n_removed + (uint32_t)i) * 76u;
        copy_dwords_n(dst, src, 19u);
    }
    if (n_after > 0)
        *GUEST(uint32_t, ctr_slot) = 0;  /* the loop counts down in the argument slot */
    const uint32_t new_count = count - n_removed;
    VecHdr *w = GUEST(VecHdr, self);
    w->count_0x04 = new_count;
    return new_count;
}
void arrays_glue_erase_range_76(void)
{
    g_eax = erase_range_76(g_ecx, guest_arg(0), guest_arg(1), g_esp + 8u);
    guest_return(8);
}
int arrays_writes_erase_range_76(GuestRange *out, int max)
{
    const VecHdr *v = GUEST(const VecHdr, g_ecx);
    const uint32_t count = v->count_0x04;
    const uint32_t data = v->data_0x0C;
    const uint32_t first = guest_arg(0), last = guest_arg(1);
    const uint32_t n_after = (uint32_t)((int32_t)(data + count * 76u - last) / 76);
    const uint32_t first_idx = (uint32_t)((int32_t)(first - data) / 76);
    int n = add_write_range(out, max, 0, g_ecx + 4u, 4u);
    if ((int32_t)n_after <= 0)
        return n;
    n = add_write_range(out, max, n, g_esp + 8u, 4u);
    return add_write_range(out, max, n, data + first_idx * 76u, n_after * 76u);
}

/* 0x0005CA70: erase [first, last) from the 0x1C-stride vector: shift the
 * tail down, shrink the count, and run the (empty) element destructor
 * over each erased element. */
#define ELEM_DTOR_5CA70_VA 0x00029B30u
static void erase_range_28(uint32_t self, uint32_t first, uint32_t last, uint32_t ctr_slot)
{
    const VecHdr *v = GUEST(const VecHdr, self);
    const uint32_t count = v->count_0x04;
    const uint32_t data = v->data_0x0C;
    const uint32_t n_removed = (uint32_t)((int32_t)(last - first) / 28);
    const int32_t n_after = (int32_t)(data + count * 28u - last) / 28;
    const uint32_t first_idx = (uint32_t)((int32_t)(first - data) / 28);
    int32_t i;
    for (i = 0; i < n_after; i++) {
        const uint32_t dst = data + (first_idx + (uint32_t)i) * 28u;
        const uint32_t src = data + (first_idx + n_removed + (uint32_t)i) * 28u;
        copy_dwords_n(dst, src, 7u);
    }
    if (n_after > 0)
        *GUEST(uint32_t, ctr_slot) = 0;  /* the loop counts down in the argument slot */
    const uint32_t new_count = count - n_removed;
    VecHdr *w = GUEST(VecHdr, self);
    w->count_0x04 = new_count;
    for (i = 0; i < (int32_t)n_removed; i++) {
        const uint32_t elem = data + (new_count + (uint32_t)i) * 28u;
        guest_call(ELEM_DTOR_5CA70_VA, elem, 0u, 0u, 0);
    }
}
void arrays_glue_erase_range_28(void)
{
    erase_range_28(g_ecx, guest_arg(0), guest_arg(1), g_esp + 8u);
    guest_return(8);
}
int arrays_writes_erase_range_28(GuestRange *out, int max)
{
    const VecHdr *v = GUEST(const VecHdr, g_ecx);
    const uint32_t count = v->count_0x04;
    const uint32_t data = v->data_0x0C;
    const uint32_t first = guest_arg(0), last = guest_arg(1);
    const uint32_t n_after = (uint32_t)((int32_t)(data + count * 28u - last) / 28);
    const uint32_t first_idx = (uint32_t)((int32_t)(first - data) / 28);
    int n = add_write_range(out, max, 0, g_ecx + 4u, 4u);
    if ((int32_t)n_after <= 0)
        return n;
    n = add_write_range(out, max, n, g_esp + 8u, 4u);
    return add_write_range(out, max, n, data + first_idx * 28u, n_after * 28u);
}

/* 0x00059B40: open a gap of n_ins = (arg0 - arg1)/76 elements at arg1 in
 * the 0x4C-stride vector at self, shifting the elements above arg1 up by
 * n_ins (backwards, so the copies cannot overlap). The gap itself is
 * left for the caller to fill; the result is the new count. */
typedef struct { int32_t gap, head, tail; } Gap76_59B40;

static Gap76_59B40 gap76_split(uint32_t self, uint32_t arg0, uint32_t arg1)
{
    const VecHdr *v = GUEST(const VecHdr, self);
    const int32_t gap = (int32_t)(arg0 - arg1) / 76;
    const int32_t n = (int32_t)(v->data_0x0C + v->count_0x04 * 76u - arg1) / 76;
    return (Gap76_59B40){ gap, n > 0 ? gap : 0, n > 0 ? n - gap : 0 };
}

/* the original's two loops, head then tail records, the last record first */
static uint32_t insert_range_76(uint32_t self, Gap76_59B40 p)
{
    VecHdr *v = GUEST(VecHdr, self);
    const uint32_t data = v->data_0x0C;
    const int32_t count = (int32_t)v->count_0x04;
    const int32_t moved = (p.head > 0 ? p.head : 0) + (p.tail > 0 ? p.tail : 0);
    for (int32_t k = 0; k < moved; k++) {
        const uint32_t src = data + (uint32_t)(count - 1 - k) * 76u;
        const uint32_t dst = src + (uint32_t)p.gap * 76u;
        if (k >= p.head || dst != 0u)        /* only the first loop tests it */
            copy_dwords_n(dst, src, 19u);
    }
    v->count_0x04 = (uint32_t)(count + p.gap);
    return (uint32_t)(count + p.gap);
}
void arrays_glue_insert_range_76(void)
{
    const Gap76_59B40 p = gap76_split(g_ecx, guest_arg(0), guest_arg(1));
    g_eax = insert_range_76(g_ecx, p);
    /* the argument slots are the loop counters: 0 after a loop that ran */
    *GUEST(int32_t, g_esp + 4u) = p.tail > 0 ? 0 : p.tail;
    if (p.head > 0)
        GUEST_U32(g_esp + 8u) = 0u;
    guest_return(8);
}
int arrays_writes_insert_range_76(GuestRange *out, int max)
{
    const VecHdr *v = GUEST(const VecHdr, g_ecx);
    const Gap76_59B40 p = gap76_split(g_ecx, guest_arg(0), guest_arg(1));
    const int32_t moved = (p.head > 0 ? p.head : 0) + (p.tail > 0 ? p.tail : 0);
    int n = add_write_range(out, max, 0, g_ecx + 4u, 4u);
    n = add_write_range(out, max, n, g_esp + 4u, 8u);
    if (moved > 0)
        n = add_write_range(out, max, n, v->data_0x0C
                            + (uint32_t)((int32_t)v->count_0x04 + p.gap - moved) * 76u, (uint32_t)moved * 76u);
    return n;
}

/* 0x0010E370: binary search the sorted dword vector at self for *arg1;
 * arg0 receives a pointer to the match, or to the insertion point when
 * there is none. The result is arg0, or 0 when the vector is empty. */
static uint32_t find_sorted(uint32_t self, uint32_t out_pp, uint32_t val_p)
{
    const VecHdr *v = GUEST(const VecHdr, self);
    const uint32_t count = v->count_0x04;
    const uint32_t data = v->data_0x0C;
    uint32_t *out = GUEST(uint32_t, out_pp);
    if (count == 0u) {
        *out = data;
        return out_pp;
    }
    const uint32_t value = *GUEST(const uint32_t, val_p);
    const uint32_t *arr = GUEST(const uint32_t, data);
    uint32_t lo = 0u, hi = count - 1u, mid = 0u;
    while ((int32_t)lo <= (int32_t)hi) {
        uint32_t v2;
        mid = (lo + hi) >> 1;
        v2 = arr[mid];
        if (v2 > value) {
            hi = mid - 1u;
        } else if (v2 == value) {
            *out = data + mid * 4u;
            return out_pp;
        } else {
            lo = mid + 1u;
        }
    }
    /* not found: the original probes the last mid once more and steps
     * past it when the value is above it */
    if (arr[mid] < value)
        mid = mid + 1u;
    *out = data + mid * 4u;
    return out_pp;
}
void arrays_glue_find_sorted(void)
{
    g_eax = find_sorted(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}
int arrays_writes_find_sorted(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 4u);
}

/* 0x0010E520: grow a 10-entry sorted arena block. When the caller's
 * capacity word still says 10 and the arena has a free block, take the
 * free block, copy the old block's 8-byte entries into it, hand it back
 * through the caller's slots (capacity 0x64), retire the old block onto
 * the arena's scratch list and bump the arena counters. The result is
 * the arena's previous scratch head, or the unchanged capacity when
 * nothing was done. */
static uint32_t grow_arena(uint32_t self, uint32_t cap_p, uint32_t block_pp,
                           uint32_t needed)
{
    const uint32_t cap = *GUEST(const uint32_t, cap_p);
    const uint32_t used_slot = self + 0x2F30u;
    const uint32_t used_end_slot = self + 0x2F34u;
    const uint32_t free_slot = self + 0x2F44u;
    const uint32_t live_slot = self + 0xCB8u;
    const uint32_t ccc_slot = self + 0xCCCu;
    uint32_t free_head, old_block, n, k, old_ccc;
    if ((int32_t)needed <= (int32_t)cap)
        return cap;
    if (cap != 0xAu)
        return cap;
    if (*GUEST(const uint32_t, used_slot) == *GUEST(const uint32_t, used_end_slot))
        return cap;
    old_block = *GUEST(const uint32_t, block_pp);
    *GUEST(uint32_t, used_slot) = *GUEST(const uint32_t, used_slot) + 1u;
    free_head = *GUEST(const uint32_t, free_slot);
    *GUEST(uint32_t, free_slot) = *GUEST(const uint32_t, free_head);
    n = *GUEST(const uint32_t, old_block);
    if ((int32_t)n > 0) {
        const uint32_t *src = GUEST(const uint32_t, old_block);
        uint32_t *dst = GUEST(uint32_t, free_head);
        for (k = 0; k < n; k++) {
            dst[k * 2u] = src[k * 2u];
            dst[k * 2u + 1u] = src[k * 2u + 1u];
        }
    }
    *GUEST(uint32_t, free_head) = n;
    *GUEST(uint32_t, cap_p) = 0x64u;
    *GUEST(uint32_t, block_pp) = free_head;
    *GUEST(uint32_t, live_slot) = *GUEST(const uint32_t, live_slot) - 1u;
    old_ccc = *GUEST(const uint32_t, ccc_slot);
    *GUEST(uint32_t, old_block) = old_ccc;
    *GUEST(uint32_t, ccc_slot) = old_block;
    return old_ccc;
}
void arrays_glue_grow_arena(void)
{
    g_eax = grow_arena(g_ecx, guest_arg(0), guest_arg(1), guest_arg(2));
    guest_return(12);
}
int arrays_writes_grow_arena(GuestRange *out, int max)
{
    const uint32_t free_slot = g_ecx + 0x2F44u;
    int n = add_write_range(out, max, 0, g_ecx + 0x2F30u, 4u);
    n = add_write_range(out, max, n, free_slot, 4u);
    n = add_write_range(out, max, n, g_ecx + 0xCB8u, 4u);
    n = add_write_range(out, max, n, g_ecx + 0xCCCu, 4u);
    n = add_write_range(out, max, n, guest_arg(0), 4u);
    {
        const uint32_t old_block = *GUEST(const uint32_t, guest_arg(1));
        const uint32_t free_head = *GUEST(const uint32_t, free_slot);
        const uint32_t cnt = *GUEST(const uint32_t, old_block);
        n = add_write_range(out, max, n, guest_arg(1), 4u);
        n = add_write_range(out, max, n, old_block, 4u);
        if (cnt <= 0x1000u)
            n = add_write_range(out, max, n, free_head, cnt * 8u + 4u);
    }
    return n;
}

/* 0x0010E790: insert the key argument into the open-addressing map at self
 * when it is absent, the count has not passed the mask word, and the free-slot
 * cursor (+0x20) has not reached its end (+0x24). The insert opens a slot in the
 * dword vector at +0x10 (0x0010E720), pops the free list at +0x34 (bumping
 * +0x20), stamps the pool node (0x0011D650, pool = self), and fills the map
 * entry (0x00110270: key = the key, value = self, entry address parked in
 * the caller's own arg slot). The callees take pointers to the caller's
 * frame slots, so the glue rebuilds the frame. eax = self when inserted, 0
 * otherwise; ecx exits as the finder's answer (popped from the out slot). */
#define HASHFIND_790_VA   0x0010E290u
#define VECINSERT_790_VA  0x0010E720u
#define POOLTAKE_790_VA   0x0011D650u
#define MAPINSERT_790_VA  0x00110270u
#define NOT_FOUND_790     0xA00FA00Fu
#define SLOT_NEVER_790    2u
#define SLOT_INUSE_790    0u
#define MAP_STAMP_790     0x00236BE0u   /* the vtable pool_take_clear stamps on the node */
#define POOL_COUNT_790    3256u
#define POOL_HEAD_790     3276u

typedef struct {
    int32_t  mask_0x00;          /* +0x00  the probe mask (the node gets the stamp) */
    uint32_t entries_0x04;       /* +0x04 */
    uint32_t states_0x08;        /* +0x08  the free/state array */
    uint32_t count_0x0C;         /* +0x0C */
    uint8_t  vec_0x10[0x10];     /* +0x10  dword vector: offset +0x14, base +0x1C */
    uint32_t free_pos_0x20;      /* +0x20 */
    uint32_t free_end_0x24;      /* +0x24 */
    uint8_t  unknown_0x28[0xC];
    uint32_t free_head_0x34;     /* +0x34  free-list head */
} Map790;
_Static_assert(offsetof(Map790, free_pos_0x20) == 0x20, "free pos at +0x20");
_Static_assert(offsetof(Map790, free_head_0x34) == 0x34, "free head at +0x34");

/* the finder's answer, recomputed from the entry state exactly as 0x10E290 */
static uint32_t map790_find(const Map790 *m, uint32_t key)
{
    const uint32_t *states = GUEST(const uint32_t, m->states_0x08);
    const uint32_t *entries = GUEST(const uint32_t, m->entries_0x04);
    uint32_t slot = key & (uint32_t)m->mask_0x00;
    for (int32_t probes = 0; probes <= m->mask_0x00; probes++)
    {
        if (states[slot] == SLOT_NEVER_790)
            break;
        if (states[slot] == SLOT_INUSE_790 && entries[slot * 2u] == key)
            return m->entries_0x04 + slot * 8u;
        slot = (slot + 1u) & (uint32_t)m->mask_0x00;
    }
    return NOT_FOUND_790;
}

static int map_insert_if_absent_decide(const Map790 *m, uint32_t found)
{
    if (found != NOT_FOUND_790)
        return 0;
    if ((int32_t)m->count_0x0C > m->mask_0x00)
        return 0;
    return m->free_pos_0x20 != m->free_end_0x24;
}

void arrays_glue_map_insert_if_absent(void)
{
    const uint32_t e = g_esp, self = g_ecx, esi0 = g_esi, edi0 = g_edi, edx0 = g_edx;
    uint32_t *f = GUEST(uint32_t, e - 0x1Cu);
    f[0] = self;                    /* E-4:  the finder's out slot, then found */
    f[1] = self;                    /* E-8:  the saved source index */
    f[2] = e + 4u;                  /* E-0xC: &key slot, then the saved edi */
    f[3] = e - 4u;                  /* E-0x10: &out slot, then value slots */
    g_esp = e - 8u;
    const uint32_t outp = guest_call_raw(HASHFIND_790_VA, self, edx0, 2,
                                         (const uint32_t[]){ e - 4u, e + 4u });
    const uint32_t found = GUEST_U32(outp);
    g_esi = self;
    if (!map_insert_if_absent_decide(GUEST(const Map790, self), found))
    {
        const uint32_t count_at = self + 0xCu;
        g_eax = 0;
        g_esi = esi0;
        g_ecx = found;
        g_edx = (found != NOT_FOUND_790) ? edx0 : GUEST_U32(count_at);
        g_esp = e + 8u;
        return;
    }
    f[2] = edi0;                    /* E-0xC: the saved edi */
    g_esp = e - 0xCu;
    guest_call_raw(VECINSERT_790_VA, self + 0x10u, GUEST_U32(e + 4u), 0, NULL);
    Map790 *m = GUEST(Map790, self);
    m->free_pos_0x20 = m->free_pos_0x20 + 1u;
    const uint32_t node = m->free_head_0x34;      /* the popped free node */
    const uint32_t next = GUEST_U32(node);
    m->free_head_0x34 = next;
    g_esp = e - 0xCu;
    guest_call_raw(POOLTAKE_790_VA, node, next, 1, (const uint32_t[]){ self });
    g_esp = e - 0xCu;
    guest_call_raw(MAPINSERT_790_VA, self, g_edx, 3,
                   (const uint32_t[]){ e - 4u, e + 4u, node });
    g_eax = node;                   /* the pool take returns the node; eax = edi */
    g_ecx = found;
    g_esi = esi0;
    g_edi = edi0;
    g_esp = e + 8u;
}

/* The skipping paths write only the frame (the finder's out slot). The
 * inserting path: the vector insert's base block and counter page, the free
 * list and pool heads inside the self span, the stamped node, the node the
 * pool take hands back, and map_insert's count / free slot / entry — the
 * probe runs on the stamped mask word, deterministic from the entry state. */
int arrays_writes_map_insert_if_absent(GuestRange *out, int max)
{
    const uint32_t self = g_ecx, key = guest_arg(0);
    const Map790 *m = GUEST(const Map790, self);
    const uint32_t found = map790_find(m, key);
    if (!map_insert_if_absent_decide(m, found))
        return 0;
    const uint32_t node = m->free_head_0x34;
    const uint32_t node2 = GUEST_U32(self + POOL_HEAD_790);
    int n = add_write_range(out, max, 0, self, 0x38u);
    if (node)
        n = add_write_range(out, max, n, node, 0x10u);
    n = add_write_range(out, max, n, self + POOL_COUNT_790, 4u);
    n = add_write_range(out, max, n, self + POOL_HEAD_790, 4u);
    if (node2)
        n = add_write_range(out, max, n, node2, 4u);
    /* map_insert probes with the map's own mask: pool_take_clear stamps the
     * node it pops, not the map header. */
    const uint32_t mask = (uint32_t)m->mask_0x00;
    const uint32_t *free_arr = GUEST(const uint32_t, m->states_0x08);
    uint32_t h = key & mask, probes = 0;
    while (probes <= mask && free_arr[h] == 0u)
    {
        h = (h + 1u) & mask;
        probes++;
    }
    const uint32_t free_at = m->states_0x08 + h * 4u;
    n = add_write_range(out, max, n, free_at, 4u);
    const uint32_t entry_at = m->entries_0x04 + h * 8u;
    n = add_write_range(out, max, n, entry_at, 8u);
    const uint32_t base = GUEST_U32(self + 0x1Cu);
    if (base)                    /* the vector with the new element in its place */
        n = add_write_range(out, max, n, base, (GUEST_U32(self + 0x14u) + 1u) * 4u);
    return n;
}

/* 0x000945D0 — erase elements from a vector of 24-byte items and hand back the
 * new count. The caller names the range as start/end byte pointers; the three
 * lifted imul 0x2AAAAAAB / sar 2 pairs divide by 24, the element size, so
 * q1 is the erased element count, q3 the index of the first one and q2 the
 * number of items still after the range, computed as
 * (self + 4 + 24 * [self] - end) / 24. Those q2 items move down from
 * self + 4 + 24*(q3 + q1) to self + 4 + 24*q3, in 96-byte block iterations
 * (four elements each, only when q2 is at least 4) followed by 24-byte tail
 * iterations for whatever the blocks did not cover. thiscall 2p; ret 8;
 * eax = [self] - q1, also stored back at [self]. */
static uint32_t vector_erase_shift_tail(uint32_t self, uint32_t start, uint32_t end)
{
    uint32_t *count = GUEST(uint32_t, self);
    const uint32_t c = *count;
    const int32_t q1 = (int32_t)(end - start) / 24;
    const int32_t q3 = (int32_t)(start - self - 4u) / 24;
    const int32_t q2 = (int32_t)(self + 4u + 24u * c - end) / 24;
    const uint32_t dst = self + 24u * (uint32_t)q3 + 4u;
    const uint32_t src = self + 24u * (uint32_t)(q3 + q1) + 4u;
    int32_t nb = 0;
    if (q2 >= 4)
        nb = ((q2 - 4) >> 2) + 1;
    for (int32_t i = 0; i < nb; i++) {
        const uint32_t s_at = src + (uint32_t)(96 * i);
        const uint32_t d_at = dst + (uint32_t)(96 * i);
        const uint32_t *sp = GUEST(const uint32_t, s_at);
        uint32_t *dp = GUEST(uint32_t, d_at);
        for (int w = 0; w < 24; w++)
            dp[w] = sp[w];
    }
    const int32_t ntail = q2 - 4 * nb;
    for (int32_t i = 0; i < ntail; i++) {
        const uint32_t s_at = src + (uint32_t)(96 * nb) + (uint32_t)(24 * i);
        const uint32_t d_at = dst + (uint32_t)(96 * nb) + (uint32_t)(24 * i);
        const uint32_t *sp = GUEST(const uint32_t, s_at);
        uint32_t *dp = GUEST(uint32_t, d_at);
        for (int w = 0; w < 6; w++)
            dp[w] = sp[w];
    }
    *count = c - (uint32_t)q1;
    return c - (uint32_t)q1;
}

void arrays_glue_vector_erase_shift_tail(void)
{
    const uint32_t ebx = g_ebx, esi = g_esi, edi = g_edi, ebp = g_ebp;
    const uint32_t start = guest_arg(0), end = guest_arg(1);
    g_eax = vector_erase_shift_tail(g_ecx, start, end);
    g_ebx = ebx; g_esi = esi; g_edi = edi; g_ebp = ebp;
    guest_return(8);
}

int arrays_writes_vector_erase_shift_tail(GuestRange *out, int max)
{
    const uint32_t self = g_ecx;
    const uint32_t start = guest_arg(0), end = guest_arg(1);
    const uint32_t c = GUEST_U32(self);
    const int32_t q3 = (int32_t)(start - self - 4u) / 24;
    const int32_t q2 = (int32_t)(self + 4u + 24u * c - end) / 24;
    const uint32_t dst = self + 24u * (uint32_t)q3 + 4u;
    int n = add_write_range(out, max, 0, self, 4u);
    if (q2 > 0)
        n = add_write_range(out, max, n, dst, (uint32_t)(24 * q2));
    return n;
}

/* ------------------------------------------ allocate an array and mark its elements
 *
 * Four constructors of a {block, count} array: take a block for `count` elements, set each
 * one's few constructed fields and leave the rest as the block had it. With no memory the
 * block is null and the count is stored all the same (kept). */
typedef struct {
    uint32_t block;              /* +0x00 */
    int32_t  count;              /* +0x04 */
} AllocatedArray;
_Static_assert(offsetof(AllocatedArray, count) == 0x04, "AllocatedArray layout");

/* `self` is handed on to the allocation, which does not read it. */
static uint32_t array_block_allocate(uint32_t self, int32_t count, uint32_t element_bytes)
{
    const uint32_t bytes = (uint32_t)count * element_bytes;
    return guest_thiscall(HEAP_ALLOC_16_VA, self, 1, &bytes);
}

static int array_allocate_writes(GuestRange *out, int max, uint32_t element_bytes)
{
    int32_t count = (int32_t)guest_arg(0);
    if (count > 0 && (uint32_t)count > READABLE_SNAP_BYTES / element_bytes)
        return -1;                       /* more than the harness holds */
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(AllocatedArray));
    return memory_alloc_16_object_writes(out, max, n, (uint32_t)count * element_bytes);
}

/* 0x000CF340 (quaternion keys), 0x000CF000 (curve keys) and 0x000CF2F0 (vec3 keys):
 * room for `count` animation keys, the tick each starts with set to 0. The callers
 * (0x000CF670, 0x000CF0F0) make tracks of two, one of each kind. Returns the block. */
enum { QUAT_KEY_BYTES = 8, CURVE_KEY_BYTES = 16, VEC3_KEY_BYTES = 20 };

static uint32_t key_array_allocate(uint32_t self, int32_t count, uint32_t key_bytes)
{
    AllocatedArray *a = GUEST(AllocatedArray, self);
    uint32_t block = array_block_allocate(self, count, key_bytes);
    for (int32_t i = 0; block && i < count; i++)
        *GUEST(uint16_t, block + (uint32_t)i * key_bytes) = 0;
    a->count = count;
    a->block = block;
    return block;
}

/* thiscall (count); the block is the result; two registers saved before the call */
void arrays_glue_quat_keys_allocate(void)
{
    uint32_t self = g_ecx, count = guest_arg(0), entry = g_esp;
    g_esp = entry - 8u;
    g_eax = key_array_allocate(self, (int32_t)count, QUAT_KEY_BYTES);
    g_esp = entry;
    guest_return(4);
}

int arrays_writes_quat_keys_allocate(GuestRange *out, int max)
{
    return array_allocate_writes(out, max, QUAT_KEY_BYTES);
}

/* thiscall (count); as above */
void arrays_glue_curve_keys_allocate(void)
{
    uint32_t self = g_ecx, count = guest_arg(0), entry = g_esp;
    g_esp = entry - 8u;
    g_eax = key_array_allocate(self, (int32_t)count, CURVE_KEY_BYTES);
    g_esp = entry;
    guest_return(4);
}

int arrays_writes_curve_keys_allocate(GuestRange *out, int max)
{
    return array_allocate_writes(out, max, CURVE_KEY_BYTES);
}

/* thiscall (count); as above */
void arrays_glue_vec3_keys_allocate(void)
{
    uint32_t self = g_ecx, count = guest_arg(0), entry = g_esp;
    g_esp = entry - 8u;
    g_eax = key_array_allocate(self, (int32_t)count, VEC3_KEY_BYTES);
    g_esp = entry;
    guest_return(4);
}

int arrays_writes_vec3_keys_allocate(GuestRange *out, int max)
{
    return array_allocate_writes(out, max, VEC3_KEY_BYTES);
}

/* 0x000CC060 (from 0x000CC410): room for the entries of a clip's track, which nothing plays yet: every
 * word but an entry's first is set to 0. The block starts with the count, the entries follow it. */
enum { TRACK_ENTRY_CLEARED = 8 };
typedef struct { uint32_t unknown_0x00; uint32_t cleared[TRACK_ENTRY_CLEARED]; } NewTrackEntry;
typedef struct { int32_t count; NewTrackEntry entry[]; } NewTrackEntries;
_Static_assert(sizeof(NewTrackEntry) == 0x24, "NewTrackEntry layout");
_Static_assert(offsetof(NewTrackEntries, entry) == 0x04, "NewTrackEntries layout");

static void track_entries_allocate(uint32_t self, int32_t count)
{
    AllocatedArray *a = GUEST(AllocatedArray, self);
    const uint32_t bytes = (uint32_t)count * (uint32_t)sizeof(NewTrackEntry) + (uint32_t)sizeof(NewTrackEntries);
    const uint32_t block = guest_thiscall(HEAP_ALLOC_16_VA, bytes, 1, &bytes);
    if (block) {
        NewTrackEntries *entries = GUEST(NewTrackEntries, block);
        entries->count = count;
        for (int32_t i = 0; i < count; i++)
            memset(entries->entry[i].cleared, 0, sizeof entries->entry[i].cleared);
    }
    a->block = block ? block + (uint32_t)offsetof(NewTrackEntries, entry) : 0;
    a->count = count;
}

/* thiscall (count); ret 4; two saved registers; the one caller reads no result */
void arrays_glue_track_entries_allocate(void)
{
    const uint32_t entry = g_esp, count = guest_arg(0);
    g_esp = entry - 8u;
    track_entries_allocate(g_ecx, (int32_t)count);
    g_esp = entry;
    guest_return(4);
}

int arrays_writes_track_entries_allocate(GuestRange *out, int max)
{
    const int32_t count = (int32_t)guest_arg(0);
    if (count < 0 || (uint32_t)count > READABLE_SNAP_BYTES / sizeof(NewTrackEntry))
        return -1;                       /* more than the harness holds */
    const int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(AllocatedArray));
    return memory_alloc_16_object_writes(out, max, n, (uint32_t)count * (uint32_t)sizeof(NewTrackEntry) + (uint32_t)sizeof(NewTrackEntries));
}

/* 0x000E7C90: the same for 24-byte entries that start out linked to nothing: two indices
 * of -1 and a zero. The caller (0x000E7CF0) makes eight. Returns the block. */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    int16_t  index_0x10;         /* +0x10  -1 */
    int16_t  index_0x12;         /* +0x12  -1 */
    uint16_t field_0x14;         /* +0x14  0 */
    uint16_t unknown_0x16;
} IndexedEntry24;
_Static_assert(offsetof(IndexedEntry24, index_0x10) == 0x10, "IndexedEntry24 layout");
_Static_assert(sizeof(IndexedEntry24) == 0x18, "IndexedEntry24 size");

static uint32_t indexed_entries_allocate(uint32_t self, int32_t count)
{
    AllocatedArray *a = GUEST(AllocatedArray, self);
    uint32_t block = array_block_allocate(self, count, (uint32_t)sizeof(IndexedEntry24));
    IndexedEntry24 *entries = GUEST(IndexedEntry24, block);
    for (int32_t i = 0; block && i < count; i++) {
        entries[i].index_0x10 = -1;
        entries[i].index_0x12 = -1;
        entries[i].field_0x14 = 0;
    }
    a->count = count;
    a->block = block;
    return block;
}

/* thiscall (count); as above */
void arrays_glue_indexed_entries_allocate(void)
{
    uint32_t self = g_ecx, count = guest_arg(0), entry = g_esp;
    g_esp = entry - 8u;
    g_eax = indexed_entries_allocate(self, (int32_t)count);
    g_esp = entry;
    guest_return(4);
}

int arrays_writes_indexed_entries_allocate(GuestRange *out, int max)
{
    return array_allocate_writes(out, max, (uint32_t)sizeof(IndexedEntry24));
}

/* 0x0008AE20: look up a record by its key in the sorted 72-byte records (Vector72) an
 * object keeps at +0x3A7C. Returns the record's address, or 0. (The original first builds
 * a whole default record around the key to search with; only its key is read.) */
typedef struct { uint8_t unknown_0x00[0x3A7C]; Vector72 records; } RecordTableOwner;
_Static_assert(offsetof(RecordTableOwner, records) == 0x3A7C, "RecordTableOwner layout");

/* `slot_va` holds the key on entry and what the search found (or the end) afterwards. */
static uint32_t owned_record_find(uint32_t self_va, uint32_t slot_va)
{
    const Vector72 *v = &GUEST(const RecordTableOwner, self_va)->records;
    uint32_t found;

    record72_find(self_va + (uint32_t)offsetof(RecordTableOwner, records), slot_va, slot_va);
    found = *GUEST(const uint32_t, slot_va);
    return found == v->data + v->count * (uint32_t)sizeof(Record72) ? 0 : found;
}

/* thiscall, (key); eax = the record or 0. The key's argument slot is where the search
 * leaves its answer. */
void arrays_glue_owned_record_find(void)
{
    g_eax = owned_record_find(g_ecx, g_esp + 4u);
    guest_return(4);
}

int arrays_writes_owned_record_find(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* 0x0008B190 and 0x0008B1E0: add a record, passed by value, to an array kept sorted by the
 * records' first word, unless one with that key is there already. The two differ in the
 * record size only: 12 and 72 bytes. */
typedef struct {
    uint32_t unknown_0x00;
    int32_t  count;              /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t data;               /* +0x0C  guest address of the records */
} SortedRecords;
_Static_assert(offsetof(SortedRecords, count) == 0x04, "SortedRecords layout");
_Static_assert(offsetof(SortedRecords, data) == 0x0C, "SortedRecords layout");

/* Where a key belongs: the record holding it, or the first one with a larger key (the end
 * when there is none). */
static uint32_t sorted_records_lower_bound(const SortedRecords *a, uint32_t record_bytes, uint32_t key)
{
    int32_t lo = 0, hi = a->count - 1, mid = 0;

    if (a->count == 0)
        return a->data;
    while (lo <= hi) {
        uint32_t at;
        mid = (lo + hi) / 2;
        at = *GUEST(const uint32_t, a->data + (uint32_t)mid * record_bytes);
        if (at > key)
            hi = mid - 1;
        else if (at < key)
            lo = mid + 1;
        else
            break;
    }
    if (*GUEST(const uint32_t, a->data + (uint32_t)mid * record_bytes) < key)
        mid++;
    return a->data + (uint32_t)mid * record_bytes;
}

static uint32_t sorted_records_end(const SortedRecords *a, uint32_t record_bytes)
{
    return a->data + (uint32_t)a->count * record_bytes;
}

/* The place a record with this key would be inserted at; false when the key is taken. */
static bool sorted_records_insertion(const SortedRecords *a, uint32_t record_bytes, uint32_t key,
                                     uint32_t *place)
{
    *place = sorted_records_lower_bound(a, record_bytes, key);
    return *place == sorted_records_end(a, record_bytes) || key < *GUEST(const uint32_t, *place);
}

/* Move the records from `place` to the end up by one and copy the new one in. */
static void sorted_records_insert_at(SortedRecords *a, uint32_t record_bytes, uint32_t place,
                                     const uint32_t *record)
{
    memmove(GUEST(uint8_t, place + record_bytes), GUEST(const uint8_t, place),
            sorted_records_end(a, record_bytes) - place);
    if (place != 0)
        memcpy(GUEST(uint8_t, place), record, record_bytes);
    a->count++;
}

/* Returns whether the record went in. A place at address 0 (no storage) is counted but
 * not written, as the original's placement does. */
static bool sorted_records_add(SortedRecords *a, uint32_t record_bytes, const uint32_t *record)
{
    uint32_t place;
    if (!sorted_records_insertion(a, record_bytes, record[0], &place))
        return false;
    sorted_records_insert_at(a, record_bytes, place, record);
    return true;
}

/* The count, and the records from the new one to the end, which move up by one. */
static int sorted_records_add_ranges(GuestRange *out, int max, uint32_t self_va, uint32_t record_bytes,
                                     uint32_t key)
{
    const SortedRecords *a = GUEST(const SortedRecords, self_va);
    uint32_t place;
    int n = add_write_range(out, max, 0, self_va + (uint32_t)offsetof(SortedRecords, count), sizeof(int32_t));
    if (!sorted_records_insertion(a, record_bytes, key, &place))
        return n;
    return add_write_range(out, max, n, place,
                           sorted_records_end(a, record_bytes) - place + record_bytes);
}

/* 0x0008B190: the array of 12-byte records. */
static bool keyed_entry12_add(SortedRecords *a, const uint32_t *record)
{
    return sorted_records_add(a, (uint32_t)sizeof(KeyedEntry12), record);
}

/* thiscall, (the record, 3 words by value); ret 12. eax is the address of the original's
 * local (its first push) when the record went in, else the array's end. */
void arrays_glue_keyed_entry12_add(void)
{
    SortedRecords *a = GUEST(SortedRecords, g_ecx);
    bool added = keyed_entry12_add(a, GUEST(const uint32_t, g_esp + 4u));
    g_eax = added ? g_esp - 4u : sorted_records_end(a, (uint32_t)sizeof(KeyedEntry12));
    guest_return(sizeof(KeyedEntry12));
}

int arrays_writes_keyed_entry12_add(GuestRange *out, int max)
{
    return sorted_records_add_ranges(out, max, g_ecx, (uint32_t)sizeof(KeyedEntry12), guest_arg(0));
}

/* 0x0008B1E0: the array of 72-byte records. */
static bool record72_add(SortedRecords *a, const uint32_t *record)
{
    return sorted_records_add(a, (uint32_t)sizeof(Record72), record);
}

/* thiscall, (the record, 18 words by value); ret 72. eax as for the 12-byte one. */
void arrays_glue_record72_add(void)
{
    SortedRecords *a = GUEST(SortedRecords, g_ecx);
    bool added = record72_add(a, GUEST(const uint32_t, g_esp + 4u));
    g_eax = added ? g_esp - 4u : sorted_records_end(a, (uint32_t)sizeof(Record72));
    guest_return(sizeof(Record72));
}

int arrays_writes_record72_add(GuestRange *out, int max)
{
    return sorted_records_add_ranges(out, max, g_ecx, (uint32_t)sizeof(Record72), guest_arg(0));
}

/* 0x0008AEF0: insert a 72-byte record at a place its caller has found, and store the place
 * through `result_va`. Returns result_va. */
static uint32_t record72_insert(SortedRecords *a, uint32_t result_va, uint32_t place, const uint32_t *record)
{
    sorted_records_insert_at(a, (uint32_t)sizeof(Record72), place, record);
    *GUEST(uint32_t, result_va) = place;
    return result_va;
}

/* thiscall, (result, place, record), all by pointer; ret 12; eax = the result's address */
void arrays_glue_record72_insert(void)
{
    g_eax = record72_insert(GUEST(SortedRecords, g_ecx), guest_arg(0), guest_arg(1),
                            GUEST(const uint32_t, guest_arg(2)));
    guest_return(12);
}

/* the count, the records from the place to the new end, and the result */
int arrays_writes_record72_insert(GuestRange *out, int max)
{
    const uint32_t bytes = (uint32_t)sizeof(Record72), place = guest_arg(1);
    const uint32_t end = sorted_records_end(GUEST(const SortedRecords, g_ecx), bytes);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SortedRecords, count), sizeof(int32_t));
    n = add_write_range(out, max, n, place, end - place + bytes);
    return add_write_range(out, max, n, guest_arg(0), sizeof(uint32_t));
}

/* A vector of owned objects: erasing one destroys it. */
typedef struct {
    int32_t  count;              /* +0x00 */
    int32_t  capacity;           /* +0x04 */
    uint32_t data;               /* +0x08  uint32_t[]: objects, or 0 */
} OwnedVector;
_Static_assert(offsetof(OwnedVector, data) == 0x08, "OwnedVector layout");
typedef struct { uint32_t destroy; } OwnedClass;             /* +0x00  (1: and free it) */

static int32_t dwords_between(uint32_t from, uint32_t to) { return (int32_t)(to - from) >> 2; }

/* 0x000E47D0: erase the elements from `first` up to `last` of a vector of owned objects:
 * destroy each, then move the ones after them down. The vector is read again after the
 * destroying, and its block at every step of the move. */
static void owned_vector_erase(OwnedVector *v, uint32_t first, uint32_t last)
{
    const uint32_t destroy_and_free = 1;
    int32_t erased, at, after;

    for (uint32_t p = first; p != last; p += (uint32_t)sizeof(uint32_t)) {
        const uint32_t object = GUEST_U32(p);
        if (object)
            guest_thiscall(GUEST(const OwnedClass, GUEST_U32(object))->destroy, object, 1, &destroy_and_free);
    }
    erased = dwords_between(first, last);
    at = dwords_between(v->data, first);
    after = dwords_between(last, v->data + (uint32_t)v->count * (uint32_t)sizeof(uint32_t));
    for (int32_t i = 0; i < after; i++) {
        uint32_t *data = GUEST(uint32_t, v->data);
        data[at + i] = data[at + erased + i];
    }
    v->count -= erased;
}

/* thiscall (first, last); no caller reads a result. Destroying has no bound:
 * lod_writes_decline. */
void arrays_glue_owned_vector_erase(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    owned_vector_erase(GUEST(OwnedVector, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}

/* Things to destroy later: three such vectors in turn, so that what is put in one is destroyed two
 * pictures after, when nothing being drawn uses it any more. */
#define DOOMED_NUMBER_VA  0x0027DEE0u        /* int32_t: the vector to empty next */
#define DOOMED_FILLING_VA 0x0027DEE4u        /* int32_t: the one being filled, two ahead */
#define DOOMED_VECTORS_VA 0x0027DEE8u        /* OwnedVector *[3] */
#define DOOMED_VECTORS    3
#define OWNED_VECTOR_ERASE_VA 0x000E47D0u    /* thiscall (first, last) */

static void doomed_turn(uint32_t number_va)
{
    int32_t *number = GUEST(int32_t, number_va);
    if (++*number == DOOMED_VECTORS)
        *number = 0;
}

/* 0x000E4850: destroy everything in the oldest of the three, and turn to the next. */
static void doomed_destroy(void)
{
    const uint32_t vector_va = GUEST(const uint32_t, DOOMED_VECTORS_VA)[*GUEST(const int32_t, DOOMED_NUMBER_VA)];
    const OwnedVector *vector = GUEST(const OwnedVector, vector_va);
    const uint32_t span[2] = { vector->data, vector->data + (uint32_t)vector->count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(OWNED_VECTOR_ERASE_VA, vector_va, 2, span);
    doomed_turn(DOOMED_NUMBER_VA);
    doomed_turn(DOOMED_FILLING_VA);
}

/* no arguments, not even ecx; plain ret; its caller (0x000E32C1) uses no result. Destroying has no
 * bound: lod_writes_decline. */
void arrays_glue_doomed_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    doomed_destroy();
    g_esp = entry;
    guest_return(0);
}

/* ---- the saved values' tables: an object (small.c, 0x00089840 gives it) keeps four arrays sorted by
 * key from +0x3A4C on, each of a fixed capacity. ---- */
typedef struct {
    uint8_t  has_fixed_storage;  /* +0x00  the data is not a block of the heap */
    uint8_t  unknown_0x01[3];
    int32_t  count;              /* +0x04  SortedRecords, from here on */
    int32_t  capacity;           /* +0x08 */
    uint32_t data;               /* +0x0C */
} RecordTable;
_Static_assert(offsetof(RecordTable, count) == offsetof(SortedRecords, count), "RecordTable layout");
_Static_assert(offsetof(RecordTable, data) == offsetof(SortedRecords, data), "RecordTable layout");
typedef struct { uint32_t key, flag, value; } TableEntry12;    /* the flag's low byte only is ever set */
_Static_assert(sizeof(TableEntry12) == sizeof(KeyedEntry12), "TableEntry12 size");
enum { RECORD_TEXT_BYTES = 64 };
typedef struct {
    uint32_t key;
    uint8_t  flag, unknown_0x05[3];
    uint8_t  text[RECORD_TEXT_BYTES];
} TextRecord;
_Static_assert(sizeof(TextRecord) == sizeof(Record72), "TextRecord size");
typedef struct {
    uint8_t     unknown_0x0000[0x3A4C];
    RecordTable flags;           /* +0x3A4C  KeyValuePair[]: a key and a flag */
    RecordTable first;           /* +0x3A5C  TableEntry12[] */
    RecordTable second;          /* +0x3A6C  TableEntry12[] */
    RecordTable texts;           /* +0x3A7C  TextRecord[] */
} ValueTables;
_Static_assert(offsetof(ValueTables, first) == ENTRY12_ARRAY_OFFSET, "ValueTables layout");
_Static_assert(offsetof(ValueTables, second) == ENTRY12_SECOND_ARRAY_OFFSET, "ValueTables layout");
_Static_assert(offsetof(ValueTables, texts) == offsetof(RecordTableOwner, records), "ValueTables layout");
#define SECOND_TABLE_FIND_VA  0x0008ADC0u    /* thiscall (key) -> the record or 0; this: the tables' owner */
#define TEXT_TABLE_FIND_VA    0x0008AE20u
#define SECOND_TABLE_ADD_VA   0x0008B190u    /* thiscall (the record by value); this: the table */
#define TEXT_TABLE_ADD_VA     0x0008B1E0u

/* how one table is searched and added to */
typedef struct { uint32_t table, record_bytes, find, add; } RecordTableUse;
static const RecordTableUse k_second_table =
    { (uint32_t)offsetof(ValueTables, second), sizeof(TableEntry12), SECOND_TABLE_FIND_VA, SECOND_TABLE_ADD_VA };
static const RecordTableUse k_text_table =
    { (uint32_t)offsetof(ValueTables, texts), sizeof(TextRecord), TEXT_TABLE_FIND_VA, TEXT_TABLE_ADD_VA };

/* 0x0008B2D0 (the second table) and 0x0008B340 (the texts): store a record: over the one with its key, or
 * as a new one. False when it would be new and the table is full. */
static bool table_record_store(uint32_t owner, const RecordTableUse *use, uint32_t record_va)
{
    const RecordTable *table = GUEST(const RecordTable, owner + use->table);
    uint32_t record[sizeof(TextRecord) / sizeof(uint32_t)];
    const uint32_t key = *GUEST(const uint32_t, record_va);
    const uint32_t there = guest_thiscall(use->find, owner, 1, &key);
    if (!there && table->count == table->capacity)
        return false;
    memcpy(record, GUEST(const uint8_t, record_va), use->record_bytes);
    if (there)
        memcpy(GUEST(uint8_t, there), record, use->record_bytes);
    else
        guest_thiscall(use->add, owner + use->table, use->record_bytes / (uint32_t)sizeof(uint32_t), record);
    return true;
}

/* both: thiscall, one argument (the record's address), ret 4; al; two saved registers here, three below */
void arrays_glue_second_table_store(void)
{
    const uint32_t entry = g_esp, record = guest_arg(0);
    g_esp = entry - 8u;
    const bool stored = table_record_store(g_ecx, &k_second_table, record);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (stored ? 1u : 0u);
    guest_return(4);
}

void arrays_glue_text_table_store(void)
{
    const uint32_t entry = g_esp, record = guest_arg(0);
    g_esp = entry - 12u;
    const bool stored = table_record_store(g_ecx, &k_text_table, record);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (stored ? 1u : 0u);
    guest_return(4);
}

/* the record with the key, or what adding one writes */
static int table_record_store_writes(GuestRange *out, int max, const RecordTableUse *use)
{
    const uint32_t table_va = g_ecx + use->table, key = *GUEST(const uint32_t, guest_arg(0));
    const RecordTable *table = GUEST(const RecordTable, table_va);
    const SortedRecords *records = GUEST(const SortedRecords, table_va);
    uint32_t place;
    if (!sorted_records_insertion(records, use->record_bytes, key, &place))
        return add_write_range(out, max, 0, place, use->record_bytes);
    if (table->count == table->capacity)
        return 0;
    return sorted_records_add_ranges(out, max, table_va, use->record_bytes, key);
}

int arrays_writes_second_table_store(GuestRange *out, int max) { return table_record_store_writes(out, max, &k_second_table); }
int arrays_writes_text_table_store(GuestRange *out, int max)   { return table_record_store_writes(out, max, &k_text_table); }

/* 0x0008B090: take the text with a key out of the tables; nothing when there is none. The original makes a
 * whole default record around the key, and a copy of it, to search with; only the key is read. */
#define TEXT_RECORD_FIND_VA  0x0008A620u     /* thiscall (where the place goes, the key's address) */
#define TEXT_RECORD_ERASE_VA 0x0008A730u     /* thiscall (from, to) */
#define TEXT_COPY_VA         0x000D52A0u     /* registers: to, from; (bytes) */
#define DEFAULT_TEXT_VA      0x00226E4Cu     /* "" */
typedef struct { uint32_t place; TextRecord made, search; } TextEraseFrame;
_Static_assert(sizeof(TextEraseFrame) == 0x94, "TextEraseFrame size");

static void text_record_default(TextRecord *record, uint32_t record_va, uint32_t key)
{
    const uint32_t bytes = RECORD_TEXT_BYTES;
    record->key = key;
    record->flag = 1;
    guest_call(TEXT_COPY_VA, record_va + (uint32_t)offsetof(TextRecord, text), DEFAULT_TEXT_VA, 1, &bytes);
}

static uint32_t text_records_end(const RecordTable *texts)
{
    return texts->data + (uint32_t)texts->count * (uint32_t)sizeof(TextRecord);
}

static void text_table_remove(uint32_t owner, uint32_t key, uint32_t frame_va)
{
    TextEraseFrame *f = GUEST(TextEraseFrame, frame_va);
    const uint32_t texts_va = owner + (uint32_t)offsetof(ValueTables, texts);
    const uint32_t find[2] = { frame_va, frame_va + (uint32_t)offsetof(TextEraseFrame, search) };
    text_record_default(&f->made, frame_va + (uint32_t)offsetof(TextEraseFrame, made), key);
    f->search = f->made;
    guest_thiscall(TEXT_RECORD_FIND_VA, texts_va, 2, find);
    if (f->place != text_records_end(GUEST(const RecordTable, texts_va))) {
        const uint32_t erase[2] = { f->place, f->place + (uint32_t)sizeof(TextRecord) };
        guest_thiscall(TEXT_RECORD_ERASE_VA, texts_va, 2, erase);
    }
}

/* thiscall, one argument, ret 4; the locals, then three saved registers; no result */
void arrays_glue_text_table_remove(void)
{
    const uint32_t entry = g_esp, key = guest_arg(0);
    const uint32_t frame = entry - (uint32_t)sizeof(TextEraseFrame);
    g_esp = frame - 12u;
    text_table_remove(g_ecx, key, frame);
    g_esp = entry;
    guest_return(4);
}

/* the count, and the records after the one that goes, which move down */
int arrays_writes_text_table_remove(GuestRange *out, int max)
{
    const uint32_t texts_va = g_ecx + (uint32_t)offsetof(ValueTables, texts), bytes = (uint32_t)sizeof(TextRecord);
    const SortedRecords *records = GUEST(const SortedRecords, texts_va);
    const uint32_t end = sorted_records_end(records, bytes);
    uint32_t place;
    const int n = add_write_range(out, max, 0, texts_va + (uint32_t)offsetof(RecordTable, count), sizeof(int32_t));
    if (sorted_records_insertion(records, bytes, guest_arg(0), &place))
        return n;
    return add_write_range(out, max, n, place, end - place - bytes);
}

/* 0x0008B440: empty the four tables, the last one first, and give back the storage of those that have a
 * block of their own. */
#define PAIR_TABLE_ERASE_VA    0x0001E770u   /* thiscall (from, to), the next too */
#define ENTRY12_TABLE_ERASE_VA 0x0008A690u
enum { VALUE_TABLES = 4 };
static const struct { uint32_t table, record_bytes, erase; } k_table_erasers[VALUE_TABLES] = {
    { (uint32_t)offsetof(ValueTables, texts),  sizeof(TextRecord),   TEXT_RECORD_ERASE_VA },
    { (uint32_t)offsetof(ValueTables, second), sizeof(TableEntry12), ENTRY12_TABLE_ERASE_VA },
    { (uint32_t)offsetof(ValueTables, first),  sizeof(TableEntry12), ENTRY12_TABLE_ERASE_VA },
    { (uint32_t)offsetof(ValueTables, flags),  sizeof(KeyValuePair), PAIR_TABLE_ERASE_VA },
};

static void value_tables_destroy(uint32_t owner)
{
    for (int i = 0; i < VALUE_TABLES; i++) {
        const uint32_t table_va = owner + k_table_erasers[i].table;
        const RecordTable *table = GUEST(const RecordTable, table_va);
        const uint32_t all[2] = { table->data, table->data + (uint32_t)table->count * k_table_erasers[i].record_bytes };
        guest_thiscall(k_table_erasers[i].erase, table_va, 2, all);
        if (!table->has_fixed_storage)
            game_free(table->data);
    }
}

/* thiscall, plain ret, two saved registers; no result */
void arrays_glue_value_tables_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    value_tables_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the four counts (no record moves: every erase runs to the end) and the frees, worked out together */
int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);
int arrays_writes_value_tables_destroy(GuestRange *out, int max)
{
    uint32_t blocks[VALUE_TABLES];
    int n = 0, count = 0;
    for (int i = 0; i < VALUE_TABLES; i++) {
        const uint32_t table_va = g_ecx + k_table_erasers[i].table;
        n = add_write_range(out, max, n, table_va + (uint32_t)offsetof(RecordTable, count), sizeof(int32_t));
        if (!GUEST(const RecordTable, table_va)->has_fixed_storage)
            blocks[count++] = GUEST(const RecordTable, table_va)->data;
    }
    return count ? memory_free_many_writes(out, max, n, blocks, count) : n;
}

/* 0x0008B530: fill the four tables from a saved game's block. Each part is a count and its records:
 *   the flags: a key; the first table: a key and a value; the second: a key and a value;
 *   the texts: a key, a length in a byte and the text.
 * A record whose key is there already is overwritten (a flag is left); a new one is dropped when the table
 * is full. A record that cannot be read is passed over, and the next is tried. */
#define SAVED_READ_VA            0x0008C120u   /* thiscall (to, bytes) -> bool */
#define FLAG_TABLE_ADD_VA        0x0008B120u   /* thiscall (key, flag) */
#define FIRST_TABLE_STORE_VA     0x0008B260u   /* thiscall (the record's address); this: the owner */
#define ENTRY12_FIND_VA          0x0008A5B0u   /* thiscall (where the place goes, the record) */
#define ENTRY12_LOWER_BOUND_VA   0x0008A850u   /* the same: where it belongs */
#define ENTRY12_INSERT_VA        0x0008AE80u   /* thiscall (where the place goes, place, the record) */
#define TEXT_LOWER_BOUND_VA      0x0008A8E0u   /* as for the entries */
#define TEXT_OPEN_GAP_VA         0x0008A970u   /* thiscall (to, from) */

/* The original's locals, in its own places: the unset bytes beside a flag end up in the tables (kept). */
typedef struct {
    uint8_t      unknown_0x00[0x0C];
    int32_t      count;              /* +0x0C */
    uint8_t      unknown_0x10[3];
    uint8_t      length;             /* +0x13 */
    uint32_t     key;                /* +0x14 */
    uint32_t     place_or_key;       /* +0x18 */
    uint32_t     value_or_place;     /* +0x1C */
    uint32_t     found;              /* +0x20 */
    uint32_t     word;               /* +0x24  the first table's value, the second's key */
    uint32_t     owner;              /* +0x28 */
    TableEntry12 entry;              /* +0x2C */
    uint32_t     inserted;           /* +0x38 */
    uint32_t     flag;               /* +0x3C */
    TableEntry12 search;             /* +0x40 */
    TableEntry12 given;              /* +0x4C  of the second table: only its flag is kept here */
    TextRecord   text;               /* +0x58 */
    TextRecord   text_new;           /* +0xA0 */
    TextRecord   text_search;        /* +0xE8 */
    uint8_t      characters[0x40];   /* +0x130 */
} TableLoadFrame;
_Static_assert(offsetof(TableLoadFrame, count) == 0x0C, "TableLoadFrame layout");
_Static_assert(offsetof(TableLoadFrame, length) == 0x13, "TableLoadFrame layout");
_Static_assert(offsetof(TableLoadFrame, entry) == 0x2C, "TableLoadFrame layout");
_Static_assert(offsetof(TableLoadFrame, search) == 0x40, "TableLoadFrame layout");
_Static_assert(offsetof(TableLoadFrame, text) == 0x58, "TableLoadFrame layout");
_Static_assert(offsetof(TableLoadFrame, text_search) == 0xE8, "TableLoadFrame layout");
_Static_assert(offsetof(TableLoadFrame, characters) == 0x130, "TableLoadFrame layout");
_Static_assert(sizeof(TableLoadFrame) == 0x170, "TableLoadFrame size");
#define FLAG_SET(word) (*(uint8_t *)&(word) = 1)     /* the other three bytes stay as they are */

typedef struct { uint32_t saved, owner, frame_va; TableLoadFrame *f; } TableLoad;

static uint32_t load_local(const TableLoad *l, size_t local) { return l->frame_va + (uint32_t)local; }

static bool load_read(const TableLoad *l, size_t local, uint32_t bytes)
{
    const uint32_t arguments[2] = { load_local(l, local), bytes };
    return (uint8_t)guest_thiscall(SAVED_READ_VA, l->saved, 2, arguments) != 0;
}

/* the call that takes two of the locals by address */
static void load_search(const TableLoad *l, uint32_t routine, uint32_t table, size_t place, size_t record)
{
    const uint32_t arguments[2] = { load_local(l, place), load_local(l, record) };
    guest_thiscall(routine, table, 2, arguments);
}

static void load_flags(const TableLoad *l)
{
    const uint32_t table_va = l->owner + (uint32_t)offsetof(ValueTables, flags);
    const RecordTable *table = GUEST(const RecordTable, table_va);
    if (!load_read(l, offsetof(TableLoadFrame, count), sizeof(int32_t)))
        return;
    for (int32_t i = 0; i < l->f->count; i++) {
        if (!load_read(l, offsetof(TableLoadFrame, key), sizeof(uint32_t)))
            continue;
        FLAG_SET(l->f->flag);
        const uint32_t pair[2] = { l->f->key, l->f->flag };
        if (table->count != table->capacity)
            guest_thiscall(FLAG_TABLE_ADD_VA, table_va, 2, pair);
    }
}

static void load_first_table(const TableLoad *l)
{
    const uint32_t record = load_local(l, offsetof(TableLoadFrame, entry));
    if (!load_read(l, offsetof(TableLoadFrame, count), sizeof(int32_t)))
        return;
    for (int32_t i = 0; i < l->f->count; i++) {
        if (!load_read(l, offsetof(TableLoadFrame, key), sizeof(uint32_t))
            || !load_read(l, offsetof(TableLoadFrame, word), sizeof(uint32_t)))
            continue;
        l->f->entry.value = l->f->word;
        l->f->entry.key = l->f->key;
        FLAG_SET(l->f->entry.flag);
        guest_thiscall(FIRST_TABLE_STORE_VA, l->owner, 1, &record);
    }
}

static uint32_t entries12_end(const RecordTable *t) { return t->data + (uint32_t)t->count * (uint32_t)sizeof(TableEntry12); }

/* put l->f->entry in, unless its key is there */
static void load_entry_insert(const TableLoad *l, uint32_t table_va)
{
    const RecordTable *table = GUEST(const RecordTable, table_va);
    load_search(l, ENTRY12_LOWER_BOUND_VA, table_va, offsetof(TableLoadFrame, place_or_key), offsetof(TableLoadFrame, entry));
    const uint32_t place = l->f->place_or_key;
    if (place != entries12_end(table) && l->f->entry.key >= *GUEST(const uint32_t, place))
        return;
    const uint32_t insert[3] = { load_local(l, offsetof(TableLoadFrame, inserted)), place,
                                 load_local(l, offsetof(TableLoadFrame, entry)) };
    guest_thiscall(ENTRY12_INSERT_VA, table_va, 3, insert);
}

static void load_second_entry(const TableLoad *l)
{
    TableLoadFrame *f = l->f;
    const uint32_t table_va = f->owner + (uint32_t)offsetof(ValueTables, second);
    const RecordTable *table = GUEST(const RecordTable, table_va);
    const uint32_t key = f->word, value = f->value_or_place;
    FLAG_SET(f->given.flag);
    f->search.key = key;
    FLAG_SET(f->search.flag);
    f->search.value = 0;
    load_search(l, ENTRY12_FIND_VA, table_va, offsetof(TableLoadFrame, found), offsetof(TableLoadFrame, search));
    const TableEntry12 entry = { key, f->given.flag, value };
    if (f->found != entries12_end(table) && f->found) {
        *GUEST(TableEntry12, f->found) = entry;
    } else if (table->count != table->capacity) {
        f->entry = entry;
        load_entry_insert(l, table_va);
    }
}

static void load_second_table(const TableLoad *l)
{
    if (!load_read(l, offsetof(TableLoadFrame, key), sizeof(int32_t)))
        return;
    l->f->count = 0;                 /* the two change places here: this one goes up */
    for (; l->f->count < (int32_t)l->f->key; l->f->count++)
        if (load_read(l, offsetof(TableLoadFrame, word), sizeof(uint32_t))
            && load_read(l, offsetof(TableLoadFrame, value_or_place), sizeof(uint32_t)))
            load_second_entry(l);
}

/* put l->f->text_new in, unless its key is there */
static void load_text_insert(const TableLoad *l, uint32_t table_va)
{
    const RecordTable *table = GUEST(const RecordTable, table_va);
    const int32_t bytes = (int32_t)sizeof(TextRecord);
    load_search(l, TEXT_LOWER_BOUND_VA, table_va, offsetof(TableLoadFrame, value_or_place), offsetof(TableLoadFrame, text_new));
    const uint32_t place = l->f->value_or_place;
    if (place != text_records_end(table) && l->f->text_new.key >= *GUEST(const uint32_t, place))
        return;
    const int32_t index = (int32_t)(place - table->data) / bytes;
    const uint32_t gap[2] = { place + (uint32_t)bytes, place };
    guest_thiscall(TEXT_OPEN_GAP_VA, table_va, 2, gap);
    const uint32_t opened = table->data + (uint32_t)index * (uint32_t)bytes;
    if (opened)
        *GUEST(TextRecord, opened) = l->f->text_new;
}

static void load_text(const TableLoad *l)
{
    TableLoadFrame *f = l->f;
    const uint32_t table_va = f->owner + (uint32_t)offsetof(ValueTables, texts), bytes = RECORD_TEXT_BYTES;
    const RecordTable *table = GUEST(const RecordTable, table_va);
    const uint32_t characters = load_local(l, offsetof(TableLoadFrame, characters));
    f->text.key = f->place_or_key;
    *GUEST(uint8_t, characters + f->length) = 0;
    f->text.flag = 1;
    guest_call(TEXT_COPY_VA, load_local(l, offsetof(TableLoadFrame, text) + offsetof(TextRecord, text)), characters, 1, &bytes);
    text_record_default(&f->text_search, load_local(l, offsetof(TableLoadFrame, text_search)), f->text.key);
    load_search(l, TEXT_RECORD_FIND_VA, table_va, offsetof(TableLoadFrame, found), offsetof(TableLoadFrame, text_search));
    if (f->found != text_records_end(table) && f->found) {
        *GUEST(TextRecord, f->found) = f->text;
    } else if (table->count != table->capacity) {
        f->text_new = f->text;
        load_text_insert(l, table_va);
    }
}

static void load_texts(const TableLoad *l)
{
    if (!load_read(l, offsetof(TableLoadFrame, count), sizeof(int32_t)))
        return;
    l->f->key = 0;                   /* counts up */
    for (; (int32_t)l->f->key < l->f->count; l->f->key++)
        if (load_read(l, offsetof(TableLoadFrame, place_or_key), sizeof(uint32_t))
            && load_read(l, offsetof(TableLoadFrame, length), 1)
            && load_read(l, offsetof(TableLoadFrame, characters), l->f->length))
            load_text(l);
}

static void value_tables_load(uint32_t owner, uint32_t saved, uint32_t frame_va)
{
    const TableLoad load = { saved, owner, frame_va, GUEST(TableLoadFrame, frame_va) };
    load.f->owner = owner;
    load_flags(&load);
    load_first_table(&load);
    load_second_table(&load);
    load_texts(&load);
}

/* thiscall, one argument, ret 4; the frame pointer is pushed, then the locals on a multiple of 8, three
 * saved registers (the frame's first 12 bytes here) below them; no result */
void arrays_glue_value_tables_load(void)
{
    const uint32_t entry = g_esp, saved = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~7u) - (uint32_t)sizeof(TableLoadFrame);
    g_esp = frame;
    value_tables_load(g_ecx, saved, frame);
    g_esp = entry;
    guest_return(4);
}

/* how far the block was read, and the four tables: their counts and their storage up to its capacity,
 * past which nothing is added */
int arrays_writes_value_tables_load(GuestRange *out, int max)
{
    typedef struct { uint8_t unknown_0x0000[0x2240]; uint32_t position; } ReadBlock;
    int n = add_write_range(out, max, 0, guest_arg(0) + (uint32_t)offsetof(ReadBlock, position), sizeof(uint32_t));
    for (int i = 0; i < VALUE_TABLES; i++) {
        const uint32_t table_va = g_ecx + k_table_erasers[i].table;
        const RecordTable *table = GUEST(const RecordTable, table_va);
        n = add_write_range(out, max, n, table_va + (uint32_t)offsetof(RecordTable, count), sizeof(int32_t));
        if (table->data && table->capacity > 0)
            n = add_write_range(out, max, n, table->data, (uint32_t)table->capacity * k_table_erasers[i].record_bytes);
    }
    return n;
}

/* ---- a named set of up to 64 flags (the class made by 0x0007B380) ---- */
typedef struct {
    uint32_t names;              /* +0x00  FlagNames *, 0 when it is not loaded */
    uint32_t bits[2];            /* +0x04 */
    uint32_t unknown_0x0C;
    int32_t  count;              /* +0x10  -1 without the names' last word */
} NamedFlags;
_Static_assert(offsetof(NamedFlags, bits) == 0x04, "NamedFlags layout");
_Static_assert(offsetof(NamedFlags, count) == 0x10, "NamedFlags layout");
enum { NAMED_FLAGS = 64 };
typedef struct { int32_t count; uint32_t words[NAMED_FLAGS + 1]; } FlagNames;    /* a resource */
_Static_assert(offsetof(FlagNames, words[NAMED_FLAGS]) == 0x104, "FlagNames layout");

/* 0x0007B380: construct a set: its names are the resource 59CE7BCB of the type 0818FD4A, whose word after the
 * 64 names, when it has one, is the count to begin with. */
#define FLAG_RESOURCES_VA  0x000DAAF0u       /* () -> the resource system */
#define FLAG_NAMES_TYPE    0x0818FD4Au
#define FLAG_NAMES_NAME    0x59CE7BCBu
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find; } ResourceFindVtable;     /* +0x10: (type, name) */
_Static_assert(offsetof(ResourceFindVtable, find) == 0x10, "ResourceFindVtable layout");

static uint32_t named_flags_construct(uint32_t set_va)
{
    const uint32_t which[2] = { FLAG_NAMES_TYPE, FLAG_NAMES_NAME };
    NamedFlags *set = GUEST(NamedFlags, set_va);
    *set = (NamedFlags){ .count = -1 };
    const uint32_t resources = guest_thiscall(FLAG_RESOURCES_VA, 0, 0, NULL);
    set->names = guest_thiscall(GUEST(const ResourceFindVtable, GUEST_U32(resources))->find, resources, 2, which);
    if (set->names && GUEST(const FlagNames, set->names)->count > NAMED_FLAGS)
        set->count = (int32_t)GUEST(const FlagNames, set->names)->words[NAMED_FLAGS];
    return set_va;
}

/* thiscall, plain ret, one saved register; the set's address */
void arrays_glue_named_flags_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = named_flags_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the set; finding a resource writes nothing (resources.c) */
int arrays_writes_named_flags_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(NamedFlags));
}

/* 0x0007B2C0: how many flags are set, stored through the first argument: in the set itself, or, given a
 * name, in the two words saved under it (named_pair_lookup). Returns the count that goes with them. */
#define NAMED_PAIR_LOOKUP_VA 0x0007B180u     /* registers: the name, where the two words go -> their count */

static uint32_t bits_set(uint32_t word)
{
    uint32_t n = 0;
    for (; word; word &= word - 1u)
        n++;
    return n;
}

static uint32_t named_flags_total(uint32_t set_va, uint32_t name, uint32_t *total, uint32_t local_va)
{
    const NamedFlags *set = GUEST(const NamedFlags, set_va);
    const uint32_t *bits = set->bits;
    uint32_t count = (uint32_t)set->count;
    GUEST(uint32_t, local_va)[0] = 0;
    GUEST(uint32_t, local_va)[1] = 0;
    if (name) {
        count = guest_call(NAMED_PAIR_LOOKUP_VA, name, local_va, 0, NULL);
        bits = GUEST(const uint32_t, local_va);
    }
    *total = bits_set(bits[0]) + bits_set(bits[1]);
    return count;
}

/* thiscall, two arguments, ret 8; two words of locals, then four saved registers; eax the count */
void arrays_glue_named_flags_total(void)
{
    const uint32_t entry = g_esp, total = guest_arg(0), name = guest_arg(1);
    g_esp = entry - 24u;
    g_eax = named_flags_total(g_ecx, name, GUEST(uint32_t, total), entry - 8u);
    g_esp = entry;
    guest_return(8);
}

int arrays_writes_named_flags_total(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* 0x000811A0: put a key and a value into the sorted tree map 0x000810F0 searches, unless the key is there:
 * walk down as it does and hang a new node where the walk ends. A new node at either end of the order takes
 * over the link to the marker there, whose third word goes back to it. The node's address, the end
 * marker's when the key was there, or 0 when no memory was left (the count goes up all the same: kept), is
 * stored through the first argument. */
typedef struct { uint32_t left, right, parent, key, value; } SortedMapEntry;
_Static_assert(sizeof(SortedMapEntry) == 0x14, "SortedMapEntry size");
typedef struct {
    uint32_t root;
    uint32_t first_marker[5];    /* +0x04  a node: its parent is the least key's */
    uint32_t last_marker[5];     /* +0x18  the same of the greatest */
    int32_t  count;              /* +0x2C */
} CountedSortedMap;
_Static_assert(offsetof(CountedSortedMap, last_marker) == offsetof(SortedMap, end_marker), "CountedSortedMap layout");
_Static_assert(offsetof(CountedSortedMap, count) == 0x2C, "CountedSortedMap layout");

/* where a new node goes: the link it is put in, and what it takes over */
typedef struct { uint32_t link, left, right, parent; } SortedMapPlace;

static bool sorted_map_place(uint32_t map_va, uint32_t key, SortedMapPlace *at)
{
    const uint32_t first = map_va + (uint32_t)offsetof(CountedSortedMap, first_marker);
    const uint32_t last = map_va + (uint32_t)offsetof(CountedSortedMap, last_marker);
    uint32_t node = GUEST(const CountedSortedMap, map_va)->root;
    *at = (SortedMapPlace){ map_va, first, last, 0 };
    while (node) {
        const SortedMapEntry *n = GUEST(const SortedMapEntry, node);
        const bool goes_left = n->key > key;
        const uint32_t child = goes_left ? n->left : n->right, marker = goes_left ? first : last;
        if (n->key == key)
            return false;
        if (!child || child == marker) {
            *at = (SortedMapPlace){ goes_left ? node : node + (uint32_t)offsetof(SortedMapEntry, right),
                                    goes_left ? child : 0, goes_left ? 0 : child, node };
            return true;
        }
        node = child;
    }
    return true;
}

static uint32_t sorted_map_insert(uint32_t map_va, uint32_t key_va, uint32_t value)
{
    const uint32_t bytes = (uint32_t)sizeof(SortedMapEntry);
    SortedMapPlace at;
    if (!sorted_map_place(map_va, *GUEST(const uint32_t, key_va), &at))
        return map_va + (uint32_t)offsetof(CountedSortedMap, last_marker);
    const uint32_t node = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
    if (node)
        *GUEST(SortedMapEntry, node) =
            (SortedMapEntry){ at.left, at.right, at.parent, *GUEST(const uint32_t, key_va), value };
    GUEST_U32(at.link) = node;
    if (at.left)
        GUEST(SortedMapEntry, at.left)->parent = node;
    if (at.right)
        GUEST(SortedMapEntry, at.right)->parent = node;
    GUEST(CountedSortedMap, map_va)->count++;
    return node;
}

/* thiscall, (where to store the node, pointer to the key, value); ret 12; a local and four saved
 * registers; eax = where it stored */
void arrays_glue_sorted_map_insert(void)
{
    const uint32_t entry = g_esp, out_va = guest_arg(0), key = guest_arg(1), value = guest_arg(2);
    g_esp = entry - 20u;
    GUEST_U32(out_va) = sorted_map_insert(g_ecx, key, value);
    g_eax = out_va;
    g_esp = entry;
    guest_return(12);
}

/* the answer; for a new node also the map with its markers, the link, and the node's memory */
int arrays_writes_sorted_map_insert(GuestRange *out, int max)
{
    SortedMapPlace at;
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    if (!sorted_map_place(g_ecx, *GUEST(const uint32_t, guest_arg(1)), &at))
        return n;
    n = add_write_range(out, max, n, g_ecx, sizeof(CountedSortedMap));
    n = add_write_range(out, max, n, at.link, sizeof(uint32_t));
    return memory_alloc_16_object_writes(out, max, n, (uint32_t)sizeof(SortedMapEntry));
}


/* 0x0005A240, 0x0005D390: let go of a vector of 76-byte records, or of the one vector of 28-byte records
 * kept at 0x002867A4, which goes itself too: take every record out, and free the block unless it is not
 * the vector's own. */
#define ERASE_RANGE_76_VA   0x00059C40u      /* thiscall (first, last) */
#define ERASE_RANGE_28_VA   0x0005CA70u      /* thiscall (first, last) */
#define VECTOR28_GLOBAL_VA  0x002867A4u
typedef struct {
    uint8_t  block_not_owned;    /* +0x00 */
    uint8_t  unknown_0x01[3];
    uint32_t count, capacity;    /* +0x04, +0x08 */
    uint32_t block;              /* +0x0C */
} RecordVector;
_Static_assert(offsetof(RecordVector, count) == 0x04, "RecordVector layout");
_Static_assert(offsetof(RecordVector, block) == 0x0C, "RecordVector layout");

static void record_vector_empty(uint32_t vector_va, uint32_t erase_va, uint32_t record_bytes)
{
    const RecordVector *v = GUEST(const RecordVector, vector_va);
    const uint32_t all[2] = { v->block, v->block + v->count * record_bytes };
    guest_thiscall(erase_va, vector_va, 2, all);
    if (!v->block_not_owned)
        game_free(v->block);
}

static void vector28_kept_destroy(void)
{
    const uint32_t vector_va = GUEST_U32(VECTOR28_GLOBAL_VA);
    if (vector_va) {
        record_vector_empty(vector_va, ERASE_RANGE_28_VA, 28);
        game_free(vector_va);
    }
    GUEST_U32(VECTOR28_GLOBAL_VA) = 0;
}

/* thiscall, plain ret, one saved register; the shutdown 0x0005D3F0 reads no result */
void arrays_glue_vector76_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    record_vector_empty(g_ecx, ERASE_RANGE_76_VA, REC76);
    g_esp = entry;
    guest_return(0);
}

/* no arguments, plain ret, two saved registers; the same caller */
void arrays_glue_vector28_kept_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    vector28_kept_destroy();
    g_esp = entry;
    guest_return(0);
}

/* the count (nothing is moved when all is erased) and the free */
int arrays_writes_vector76_destroy(GuestRange *out, int max)
{
    const RecordVector *v = GUEST(const RecordVector, g_ecx);
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(RecordVector, count), sizeof(uint32_t));
    return v->block_not_owned || !v->block ? n : memory_free_writes(out, max, n, v->block);
}

int arrays_writes_vector28_kept_destroy(GuestRange *out, int max)
{
    const uint32_t vector_va = GUEST_U32(VECTOR28_GLOBAL_VA);
    int n = add_write_range(out, max, 0, VECTOR28_GLOBAL_VA, sizeof(uint32_t));
    if (!vector_va)
        return n;
    const RecordVector *v = GUEST(const RecordVector, vector_va);
    n = add_write_range(out, max, n, vector_va + (uint32_t)offsetof(RecordVector, count), sizeof(uint32_t));
    if (v->block_not_owned || !v->block)
        return memory_free_writes(out, max, n, vector_va);
    return memory_free_two_writes(out, max, n, v->block, vector_va);
}

/* 0x0005C7A0: let go of a vector of objects: tell each from the last to the first to go (slot +0x2C, with
 * 1), taking it out after, and free the block. */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t dismiss; } DismissedVtable;              /* +0x2C  (1) */
_Static_assert(offsetof(DismissedVtable, dismiss) == 0x2C, "DismissedVtable layout");
typedef struct { uint32_t count, capacity, block; } ObjectVector;                              /* uint32_t[] */

/* The original takes the last one out with the general erase, whose move has nothing above it to move:
 * left out. */
static void object_vector_destroy(uint32_t vector_va)
{
    static const uint32_t yes = 1;
    ObjectVector *v = GUEST(ObjectVector, vector_va);
    while (v->count != 0) {
        const uint32_t object = GUEST(const uint32_t, v->block)[v->count - 1u];
        if (object)
            guest_thiscall(GUEST(const DismissedVtable, GUEST_U32(object))->dismiss, object, 1, &yes);
        v->count--;
    }
    const uint32_t all[2] = { v->block, v->block };
    guest_thiscall(DWORD_ARRAY_ERASE_VA, vector_va, 2, all);
    game_free(v->block);
}

/* thiscall, plain ret, four saved registers; its caller 0x0005D3F0 reads no result. What an object does
 * has no bound: objects_writes_decline. */
void arrays_glue_object_vector_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    object_vector_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0005C620: step such a vector of objects: one whose step (0x0005C570) says it is over is told to go (slot
 * +0x2C, with 1) and taken out, as is an entry that is empty. While more than three are left the first is
 * marked as over, and what it holds at +0x14 is told so. */
#define TIMED_OBJECT_STEP_VA 0x0005C570u     /* thiscall (dt) -> al: 0 when it is over */
enum { TIMED_OBJECTS_KEPT = 3 };
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t effect;             /* +0x14 */
    uint8_t  unknown_0x18[0x3C];
    uint8_t  is_over;            /* +0x54 */
} TimedObject;
_Static_assert(offsetof(TimedObject, effect) == 0x14, "TimedObject layout");
_Static_assert(offsetof(TimedObject, is_over) == 0x54, "TimedObject layout");
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t stop; } TimedEffectVtable;               /* +0x4C  (0, 0) */
_Static_assert(offsetof(TimedEffectVtable, stop) == 0x4C, "TimedEffectVtable layout");

/* the entry is read again after each call */
static bool timed_object_stays(uint32_t entry_va, uint32_t dt)
{
    static const uint32_t yes = 1;
    const uint32_t object = GUEST_U32(entry_va);
    if (!object)
        return false;
    if ((uint8_t)guest_thiscall(TIMED_OBJECT_STEP_VA, object, 1, &dt))
        return GUEST_U32(entry_va) != 0;
    const uint32_t over = GUEST_U32(entry_va);
    if (over)
        guest_thiscall(GUEST(const DismissedVtable, GUEST_U32(over))->dismiss, over, 1, &yes);
    GUEST_U32(entry_va) = 0;
    return false;
}

static void timed_objects_step(ObjectVector *v, uint32_t dt)
{
    static const uint32_t none[2] = { 0, 0 };
    for (uint32_t at = v->block; at != v->block + v->count * (uint32_t)sizeof(uint32_t);) {
        if (timed_object_stays(at, dt)) {
            at += (uint32_t)sizeof(uint32_t);
            continue;
        }
        const int32_t index = (int32_t)(at - v->block) >> 2, after = (int32_t)v->count - index - 1;
        for (int32_t i = 0; i < after; i++)
            GUEST(uint32_t, v->block)[index + i] = GUEST(const uint32_t, v->block)[index + 1 + i];
        v->count--;
    }
    if ((int32_t)v->count <= TIMED_OBJECTS_KEPT)
        return;
    TimedObject *oldest = GUEST(TimedObject, GUEST_U32(v->block));
    guest_thiscall(GUEST(const TimedEffectVtable, GUEST_U32(oldest->effect))->stop, oldest->effect, 2, none);
    oldest->is_over = 1;
}

/* thiscall (dt), ret 4; two locals and four saved registers; its caller 0x0005C930 reads no result. What an
 * object does has no bound: objects_writes_decline. */
void arrays_glue_timed_objects_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 24u;
    timed_objects_step(GUEST(ObjectVector, g_ecx), dt);
    g_esp = entry;
    guest_return(4);
}

/* 0x00059EB0: add a named record with a number to a vector of 76-byte records, unless it is full or has the
 * name (by its hash) already. Was it added? */
#define VECTOR76_APPEND_VA   0x00059E50u     /* thiscall (out, position, record) */
#define RECORD_NAME_COPY_VA  0x000D52A0u     /* registers: to, from; (size) */
enum { RECORD_NAME_SIZE = 0x40 };
typedef struct {
    char     name[RECORD_NAME_SIZE];
    uint32_t hash;               /* +0x40  of the name as kept */
    uint32_t number;             /* +0x44 */
    uint32_t unknown_0x48;       /* +0x48  0 */
} NamedRecord76;
_Static_assert(offsetof(NamedRecord76, hash) == 0x40, "NamedRecord76 layout");
_Static_assert(sizeof(NamedRecord76) == REC76, "NamedRecord76 size");
typedef struct { uint32_t name, number; } NamedRecordArguments;

/* the new record is made at `made`; the append tells where it went in the first argument's place (kept) */
static bool named_record_add(uint32_t vector_va, uint32_t arguments_va, uint32_t made)
{
    const RecordVector *v = GUEST(const RecordVector, vector_va);
    const NamedRecordArguments *arguments = GUEST(const NamedRecordArguments, arguments_va);
    const uint32_t name = arguments->name, name_size = RECORD_NAME_SIZE;
    if (v->count == v->capacity)
        return false;
    const uint32_t hash = guest_call(NAME_HASH_APPEND_VA, name, 0, 0, NULL);
    const NamedRecord76 *records = GUEST(const NamedRecord76, v->block);
    for (uint32_t i = 0; i != v->count; i++)
        if (records[i].hash == hash)
            return false;
    NamedRecord76 *record = GUEST(NamedRecord76, made);
    guest_call(RECORD_NAME_COPY_VA, made, name, 1, &name_size);
    record->hash = guest_call(NAME_HASH_APPEND_VA, made, 0, 0, NULL);
    record->number = arguments->number;
    record->unknown_0x48 = 0;
    const uint32_t append[3] = { arguments_va, v->block + v->count * REC76, made };
    guest_thiscall(VECTOR76_APPEND_VA, vector_va, 3, append);
    return true;
}

/* thiscall, two arguments, ret 8; the record is a local, two saved registers; the result is a byte */
void arrays_glue_named_record_add(void)
{
    const uint32_t entry = g_esp, made = entry - (uint32_t)sizeof(NamedRecord76);
    g_esp = made - 8u;
    const bool added = named_record_add(g_ecx, entry + 4u, made);
    g_esp = entry;
    g_eax = added;
    guest_return(8);
}

/* the count, the record after the last, and the first argument's slot */
int arrays_writes_named_record_add(GuestRange *out, int max)
{
    const RecordVector *v = GUEST(const RecordVector, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(RecordVector, count), sizeof(uint32_t));
    n = add_write_range(out, max, n, v->block + v->count * REC76, REC76);
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}


/* 0x00095700: bsearch_u32 (0x00096930) in a sorted vector: the address of the word, or of the end. */
typedef struct { int32_t count, capacity; uint32_t words; } SortedWords;             /* +0x08  uint32_t[] */
_Static_assert(offsetof(SortedWords, words) == 8, "SortedWords layout");

static uint32_t sorted_words_find(const SortedWords *v, uint32_t word)
{
    int32_t low = 0, high = v->count - 1;
    while (low <= high) {
        const int32_t middle = (low + high) / 2;
        const uint32_t at = GUEST(const uint32_t, v->words)[middle];
        if (at == word)
            return v->words + (uint32_t)middle * (uint32_t)sizeof(uint32_t);
        if (at > word)
            high = middle - 1;
        else
            low = middle + 1;
    }
    return v->words + (uint32_t)v->count * (uint32_t)sizeof(uint32_t);
}

/* thiscall (result place, pointer to the word), ret 8; eax = the result place */
void arrays_glue_sorted_words_find(void)
{
    const uint32_t result = guest_arg(0);
    GUEST_U32(result) = sorted_words_find(GUEST(const SortedWords, g_ecx), GUEST_U32(guest_arg(1)));
    g_eax = result;
    guest_return(8);
}


/* 0x000E4900: destroy everything in all three and free them. The pointers stay (kept). */
#define DOOMED_ELEMENTS_ERASE_VA 0x00011C50u /* thiscall (first, last): the elements are plain dwords here */

static void doomed_free_all(void)
{
    const uint32_t *vectors = GUEST(const uint32_t, DOOMED_VECTORS_VA);

    for (int i = 0; i < DOOMED_VECTORS; i++) {
        const OwnedVector *v = GUEST(const OwnedVector, vectors[i]);
        const uint32_t objects[2] = { v->data, v->data + (uint32_t)v->count * (uint32_t)sizeof(uint32_t) };
        guest_thiscall(OWNED_VECTOR_ERASE_VA, vectors[i], 2, objects);
        const uint32_t vector_va = vectors[i];
        if (!vector_va)
            continue;
        v = GUEST(const OwnedVector, vector_va);
        const uint32_t rest[2] = { v->data, v->data + (uint32_t)v->count * (uint32_t)sizeof(uint32_t) };
        guest_thiscall(DOOMED_ELEMENTS_ERASE_VA, vector_va, 2, rest);
        game_free(v->data);
        game_free(vector_va);
    }
}

/* no arguments; plain ret; two saved registers; its one caller (0x0005D3F0) uses no result.
 * lod_writes_decline, as above. */
void arrays_glue_doomed_free_all(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    doomed_free_all();
    g_esp = entry;
    guest_return(0);
}

/* 0x000E32B0: a picture is done: tell the listeners at 0x00258154 (0x000F3540; `skip` tells none), then
 * destroy what was put off two pictures ago. */
#define PICTURE_LISTENERS_VA  0x00258154u    /* -> the list */
#define LISTENERS_TELL_VA     0x000F3540u    /* thiscall (what, skip: a byte) */
#define DOOMED_DESTROY_VA     0x000E4850u    /* () */

static void picture_done(uint32_t what, uint32_t skip)
{
    const uint32_t arguments[2] = { what, skip };
    guest_thiscall(LISTENERS_TELL_VA, GUEST_U32(PICTURE_LISTENERS_VA), 2, arguments);
    guest_call(DOOMED_DESTROY_VA, 0, 0, 0, NULL);
}

/* `skip` in cl, `what` on the stack; ret 4; its one caller (0x00104A70) uses no result. The caller's
 * whole ecx is handed on, as the original does. lod_writes_decline. */
void arrays_glue_picture_done(void)
{
    picture_done(guest_arg(0), g_ecx);
    guest_return(4);
}


/* 0x0010F270: erase the elements [start, end) of an array of 48-byte elements: those after them move
 * down, and the count goes down by as many. The original moves them four at a time and then singly; the
 * argument slots count for it, and are left holding, when four or more moved, how many went in fours and
 * 0. */
typedef struct { uint32_t word[12]; } Element48;
typedef struct { int32_t count, capacity; uint32_t elements; } Array48;
_Static_assert(sizeof(Element48) == 48, "Element48 size");
enum { ELEMENTS48_AT_ONCE = 4 };

typedef struct { int32_t first, erased, after; } Array48Erase;       /* element numbers */
static Array48Erase array48_erase_of(const Array48 *array, uint32_t start, uint32_t end)
{
    const int32_t size = (int32_t)sizeof(Element48);
    return (Array48Erase){
        .first = (int32_t)(start - array->elements) / size,
        .erased = (int32_t)(end - start) / size,
        .after = (int32_t)((uint32_t)array->count * sizeof(Element48) - end + array->elements) / size,
    };
}

static void array48_erase(Array48 *array, uint32_t *start_slot, uint32_t *end_slot)
{
    const Array48Erase e = array48_erase_of(array, *start_slot, *end_slot);
    if (e.after >= ELEMENTS48_AT_ONCE) {
        *start_slot = (uint32_t)e.after & ~(uint32_t)(ELEMENTS48_AT_ONCE - 1);
        *end_slot = 0;
    }
    for (int32_t i = 0; i < e.after; i++) {
        Element48 *elements = GUEST(Element48, array->elements);
        for (unsigned w = 0; w < sizeof(Element48) / sizeof(uint32_t); w++)
            elements[e.first + i].word[w] = elements[e.first + e.erased + i].word[w];
    }
    array->count -= e.erased;
}

/* thiscall (start, end); ret 8; its caller reads no result */
void arrays_glue_array48_erase(void)
{
    array48_erase(GUEST(Array48, g_ecx), GUEST(uint32_t, g_esp + 4u), GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

int arrays_writes_array48_erase(GuestRange *out, int max)
{
    const Array48 *array = GUEST(const Array48, g_ecx);
    const Array48Erase e = array48_erase_of(array, guest_arg(0), guest_arg(1));
    int n = add_write_range(out, max, 0, g_esp + 4u, 2u * (uint32_t)sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Array48, count), sizeof(int32_t));
    if (e.after > 0)
        n = add_write_range(out, max, n, array->elements + (uint32_t)e.first * (uint32_t)sizeof(Element48),
                            (uint32_t)e.after * (uint32_t)sizeof(Element48));
    return n;
}

/* 0x0010C340: open a gap of (end - at) / 28 elements in an array of 28-byte elements, as 0x00040890 does
 * for words: the elements after the gap move up, last first, the count goes up, and those of the gap that
 * lie over old elements are constructed again (0x00029B30: nothing for this class). The capacity is the
 * caller's business (0x0010C650 sees to it first). Of the two moves only the one past the old end tests
 * where it writes (kept). The argument slots count, and are left holding what is left of it. */
#define ELEMENT28_CONSTRUCT_VA 0x00029B30u   /* thiscall () */
typedef struct { uint32_t word[7]; } Element28;
typedef struct { uint32_t unknown_0x00; int32_t count; uint32_t unknown_0x08, elements; } Array28;
_Static_assert(sizeof(Element28) == 28, "Element28 size");
_Static_assert(offsetof(Array28, elements) == 0x0C, "Array28 layout");

typedef struct {
    int32_t gap;                 /* how many to make room for */
    int32_t after;               /* old elements from the place on */
    int32_t onto_old;            /* of those, how many land on old elements (negative: the gap is longer) */
    int32_t past_end;            /* and how many past the old end */
} Array28Gap;

static Array28Gap array28_gap_of(const Array28 *array, uint32_t end, uint32_t at)
{
    const int32_t size = (int32_t)sizeof(Element28);
    Array28Gap g;
    g.gap = (int32_t)(end - at) / size;
    g.after = (int32_t)((uint32_t)array->count * sizeof(Element28) - at + array->elements) / size;
    g.onto_old = g.after > 0 ? g.after - g.gap : 0;
    g.past_end = g.after > 0 ? g.after - g.onto_old : 0;
    return g;
}

static void element28_copy(Element28 *to, const Element28 *from)
{
    for (unsigned w = 0; w < sizeof(Element28) / sizeof(uint32_t); w++)
        to->word[w] = from->word[w];
}

static void array28_make_room(Array28 *array, uint32_t *end_slot, uint32_t *at_slot)
{
    const Array28Gap g = array28_gap_of(array, *end_slot, *at_slot);
    int32_t last = array->count - 1;

    *end_slot = (uint32_t)g.onto_old;
    *at_slot = (uint32_t)g.past_end;
    for (int32_t i = 0; i < g.past_end; i++, last--) {
        const uint32_t to = array->elements + (uint32_t)(last + g.gap) * (uint32_t)sizeof(Element28);
        if (to)
            element28_copy(GUEST(Element28, to), &GUEST(const Element28, array->elements)[last]);
    }
    for (int32_t i = 0; i < g.onto_old; i++, last--)
        element28_copy(&GUEST(Element28, array->elements)[last + g.gap], &GUEST(const Element28, array->elements)[last]);
    if (g.onto_old > 0)
        *end_slot = 0;
    array->count += g.gap;
    for (int32_t i = 0; i < g.past_end; i++)
        guest_thiscall(ELEMENT28_CONSTRUCT_VA,
                       array->elements + (uint32_t)(last + 1 + i) * (uint32_t)sizeof(Element28), 0, NULL);
}

/* thiscall (end, at); ret 8; its caller reads no result */
void arrays_glue_array28_make_room(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    array28_make_room(GUEST(Array28, g_ecx), GUEST(uint32_t, entry + 4u), GUEST(uint32_t, entry + 8u));
    g_esp = entry;
    guest_return(8);
}

int arrays_writes_array28_make_room(GuestRange *out, int max)
{
    const Array28 *array = GUEST(const Array28, g_ecx);
    const Array28Gap g = array28_gap_of(array, guest_arg(0), guest_arg(1));
    int n = add_write_range(out, max, 0, g_esp + 4u, 2u * (uint32_t)sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Array28, count), sizeof(int32_t));
    if (g.after > 0) {           /* a gap longer than what is after it takes elements before it along (kept) */
        const int32_t moved = g.after > g.gap ? g.after : g.gap;
        n = add_write_range(out, max, n,
                            array->elements + (uint32_t)(array->count + g.gap - moved) * (uint32_t)sizeof(Element28),
                            (uint32_t)moved * (uint32_t)sizeof(Element28));
    }
    return n;
}

/* ---- a table of objects made from a list in the data ----
 *
 * The objects come from a pool inside the table and are found by key in the map at its start. */
#define NAMED_POOL_LIST_TYPE   0x7FDB970Fu   /* resource type and name CRCs; the words are not known */
#define NAMED_POOL_LIST_NAME   0x59CE7BCBu
#define NAMED_POOL_MANAGER_VA  0x000DAAF0u   /* () -> the resource manager */
#define NAMED_POOL_ITEM_VA     0x0011D500u   /* thiscall (name): construct_236bcc */
#define NAMED_POOL_INSERT_VA   0x00110270u   /* thiscall (entry out, key *, value): map_insert */
#define NAMED_POOL_RELEASE_VA  0x000909C0u   /* thiscall (place): slot_table_release */
#define NAMED_POOL_ERASE_VA    0x00111BD0u   /* thiscall (first, end), of the array below */
#define NAMED_POOL_CONTEXT_VA  0x000D8110u   /* () -> the allocator in force */

typedef struct { uint32_t key, name; } NamedPoolPair;        /* a pair with the key 0 is passed over */
typedef struct { int32_t last; NamedPoolPair pair[]; } NamedPoolList;        /* the count is last + 1 */
typedef struct { uint32_t nodes; uint8_t owned; uint8_t unknown_0x05[3]; } NamedPoolStore;
typedef struct {
    OpenMap  map;                /* +0x00 */
    uint8_t  array_borrowed;     /* +0x10  an array of words: not its own block */
    uint8_t  unknown_0x11[3];
    uint32_t array_count;        /* +0x14 */
    uint32_t unknown_0x18;
    uint32_t array_words;        /* +0x1C */
    uint32_t used;               /* +0x20  the pool */
    uint32_t capacity;           /* +0x24 */
    uint32_t unknown_0x28;
    NamedPoolStore store;        /* +0x2C */
    uint32_t free_items;         /* +0x34  each points to the next */
    uint8_t  unknown_0x0038[0xC8C];
    NamedPoolStore second_store; /* +0xCC4  of two more pools in here */
    uint8_t  unknown_0x0CCC[0x2270];
    NamedPoolStore third_store;  /* +0x2F3C */
} NamedPool;
_Static_assert(offsetof(NamedPool, array_words) == 0x1C, "NamedPool layout");
_Static_assert(offsetof(NamedPool, free_items) == 0x34, "NamedPool layout");
_Static_assert(offsetof(NamedPool, second_store) == 0xCC4, "NamedPool layout");
_Static_assert(offsetof(NamedPool, third_store) == 0x2F3C, "NamedPool layout");

/* 0x0010E6A0: make an object for every pair of the list, until the pool is empty. */
static void named_pool_fill(uint32_t pool_va, uint32_t key_slot_va, uint32_t entry_slot_va)
{
    NamedPool *pool = GUEST(NamedPool, pool_va);
    const uint32_t manager = guest_thiscall(NAMED_POOL_MANAGER_VA, 0, 0, NULL), vtable = GUEST_U32(manager);
    const uint32_t wanted[2] = { NAMED_POOL_LIST_TYPE, NAMED_POOL_LIST_NAME };
    const uint32_t list_va = guest_call(GUEST(const ResourceManagerVtable, vtable)->find, manager, vtable, 2, wanted);
    const NamedPoolList *list = GUEST(const NamedPoolList, list_va);
    if (!list_va)
        return;
    for (int32_t i = 0; i < list->last + 1; i++) {
        const NamedPoolPair pair = list->pair[i];
        if (!pair.key)
            continue;
        if (pool->used == pool->capacity)
            return;
        const uint32_t item = pool->free_items;
        GUEST_U32(key_slot_va) = pair.key;
        pool->used++;
        pool->free_items = GUEST_U32(item);
        const uint32_t insert[3] = { entry_slot_va, key_slot_va, guest_thiscall(NAMED_POOL_ITEM_VA, item, 1, &pair.name) };
        guest_thiscall(NAMED_POOL_INSERT_VA, pool_va, 3, insert);
    }
}

int arrays_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* thiscall, no arguments; plain ret; no result; two locals. As many inserts as the list has pairs, each
 * where the ones before it leave room: arrays_writes_decline. */
void arrays_glue_named_pool_fill(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    named_pool_fill(g_ecx, entry - 8u, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x0010E620: take the object with a key out of the table, if the object itself agrees: it is destroyed, its
 * memory goes back among the pool's free items, and its key leaves the map and the sorted array of keys. */
#define NAMED_POOL_FIND_VA       0x0010E290u /* thiscall (place out, key *): the marker when there is none */
#define NAMED_POOL_KEY_REMOVE_VA 0x0010E5D0u /* registers: the array of words, the key */
#define NAMED_POOL_NO_ENTRY      0xA00FA00Fu
typedef struct { uint32_t destroy, unknown_0x04, may_go; } NamedPoolItemMethods;             /* (keep the memory: 0), () -> al */
typedef struct { uint32_t key, item; } NamedPoolEntry;

static bool named_pool_remove(uint32_t pool_va, uint32_t key_va, uint32_t found_va)
{
    static const uint32_t k_keep_memory = 0;
    NamedPool *pool = GUEST(NamedPool, pool_va);
    const uint32_t find[2] = { found_va, key_va };
    guest_thiscall(NAMED_POOL_FIND_VA, pool_va, 2, find);
    const uint32_t entry_va = GUEST_U32(found_va);
    if (entry_va == NAMED_POOL_NO_ENTRY)
        return false;
    const NamedPoolEntry *entry = GUEST(const NamedPoolEntry, entry_va);
    const uint32_t item = entry->item;
    if (!(guest_thiscall(GUEST(const NamedPoolItemMethods, GUEST_U32(item))->may_go, item, 0, NULL) & 0xFFu))
        return false;
    guest_thiscall(GUEST(const NamedPoolItemMethods, GUEST_U32(entry->item))->destroy, entry->item, 1, &k_keep_memory);
    const uint32_t freed = entry->item;
    pool->used--;
    GUEST_U32(freed) = pool->free_items;
    pool->free_items = freed;
    const uint32_t place = (uint32_t)((int32_t)(entry_va - pool->map.entries) >> 3);
    guest_thiscall(NAMED_POOL_RELEASE_VA, pool_va, 1, &place);
    guest_call(NAMED_POOL_KEY_REMOVE_VA, pool_va + (uint32_t)offsetof(NamedPool, array_borrowed), GUEST_U32(key_va), 0, NULL);
    return true;
}

/* thiscall (key); ret 4; a local, where the entry is found, and two saved registers; al = it went. The
 * object's own destructor: arrays_writes_decline. */
void arrays_glue_named_pool_remove(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    const bool gone = named_pool_remove(g_ecx, entry + 4u, entry - 4u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (gone ? 1u : 0u);
    guest_return(4);
}

/* 0x0010E8C0: destroy the table: its objects, then its pools, its array and the map. */
typedef struct { uint32_t destroy; } NamedPoolItemClass;     /* +0x00  (0: only take it apart) */
typedef struct { uint32_t unknown_0x00[2], release; } NamedPoolAllocatorClass;           /* +0x08  (block) */

static bool named_pool_taken(const NamedPool *pool, int32_t place)
{
    return GUEST(const uint32_t, pool->map.free)[place] == 0;
}

static void named_pool_items_destroy(NamedPool *pool)
{
    const uint32_t keep = 0;
    for (int32_t i = 0; i < (int32_t)pool->map.mask + 1; i++) {
        if (!named_pool_taken(pool, i))
            continue;
        const uint32_t item = GUEST(const KeyValuePair, pool->map.entries)[i].value;
        guest_thiscall(GUEST(const NamedPoolItemClass, GUEST_U32(item))->destroy, item, 1, &keep);
        pool->used--;
        GUEST_U32(item) = pool->free_items;
        pool->free_items = item;
    }
}

static void named_pool_map_empty(uint32_t pool_va)
{
    const NamedPool *pool = GUEST(const NamedPool, pool_va);
    for (int32_t i = 0; i <= (int32_t)pool->map.mask; i++) {
        const uint32_t place = (uint32_t)i;
        if (named_pool_taken(pool, i))
            guest_thiscall(NAMED_POOL_RELEASE_VA, pool_va, 1, &place);
    }
}

static void named_pool_store_release(const NamedPoolStore *store)
{
    if (!store->owned)
        return;
    const uint32_t nodes = store->nodes, context = guest_thiscall(NAMED_POOL_CONTEXT_VA, 0, 0, NULL);
    guest_thiscall(GUEST(const NamedPoolAllocatorClass, GUEST_U32(context))->release, context, 1, &nodes);
}

static void named_pool_destroy(uint32_t pool_va)
{
    NamedPool *pool = GUEST(NamedPool, pool_va);
    named_pool_items_destroy(pool);
    named_pool_map_empty(pool_va);
    named_pool_store_release(&pool->third_store);
    named_pool_store_release(&pool->second_store);
    named_pool_store_release(&pool->store);
    const uint32_t all[2] = { pool->array_words, pool->array_words + pool->array_count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(NAMED_POOL_ERASE_VA, pool_va + (uint32_t)offsetof(NamedPool, array_borrowed), 2, all);
    if (!pool->array_borrowed)
        game_free(pool->array_words);
    named_pool_map_empty(pool_va);           /* the map's own destructor: nothing is left (kept) */
    game_free(pool->map.entries);
    game_free(pool->map.free);
}

/* thiscall, no arguments; plain ret; no result; three saved registers. Up to six blocks go back to the
 * heap, and the objects are of a class with others derived from it: arrays_writes_decline. */
void arrays_glue_named_pool_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    named_pool_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}
