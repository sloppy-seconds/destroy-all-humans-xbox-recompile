/*
 * 0x0010E290 -- find a key in one of the title's open-addressing hash tables
 * (32-bit keys, 32-bit values, the key itself used as the hash).
 *
 * Layout (all guest addresses as u32):
 *   +0  mask     capacity - 1 (capacity is a power of two); negative = no storage
 *   +4  entries  array of { key, value } pairs, `capacity` long
 *   +8  states   array of u32 per slot: 0 = in use, 1 = deleted, 2 = never used
 *
 * Linear probing from `key & mask`: a never-used slot ends the search (the key
 * would have been placed there), a deleted slot is stepped over, and at most
 * capacity slots are visited.
 *
 * Convention: thiscall (ecx = table), and the result -- an iterator, one pointer
 * wide -- is returned through a hidden pointer, the first stack argument; the
 * key is passed by reference as the second. eax returns the hidden pointer, as
 * MSVC does for a struct returned this way. "Not found" is the iterator value
 * 0xA00FA00F, the table's end marker.
 *
 * Evidence: src/recomp/gen/recomp_0026.c, sub_0010E290.
 */
#include "readable.h"
#include "types/heap.h"
#include <stdbool.h>
#include <string.h>

enum { SLOT_IN_USE = 0, SLOT_DELETED = 1, SLOT_NEVER_USED = 2 };
#define HASH_NOT_FOUND 0xA00FA00Fu

typedef struct {
    int32_t  mask;
    uint32_t entries;           /* -> HashEntry[mask + 1] */
    uint32_t states;            /* -> uint32_t[mask + 1] */
} HashTable;

typedef struct {
    uint32_t key;
    uint32_t value;
} HashEntry;

/* Returns the guest address of the matching entry, or HASH_NOT_FOUND. */
static uint32_t hash_find(const HashTable *table, uint32_t key)
{
    const uint32_t *states = GUEST(const uint32_t, table->states);
    const HashEntry *entries = GUEST(const HashEntry, table->entries);
    uint32_t slot = key & (uint32_t)table->mask;
    int32_t probes;

    for (probes = 0; probes <= table->mask; probes++) {
        if (states[slot] == SLOT_NEVER_USED)
            break;
        if (states[slot] == SLOT_IN_USE && entries[slot].key == key)
            return table->entries + slot * (uint32_t)sizeof(HashEntry);
        slot = (slot + 1) & (uint32_t)table->mask;
    }
    return HASH_NOT_FOUND;
}

void hash_find_glue(void)
{
    uint32_t result_ptr = guest_arg(0);
    uint32_t key = GUEST_U32(guest_arg(1));

    GUEST_U32(result_ptr) = hash_find(GUEST(const HashTable, g_ecx), key);
    g_eax = result_ptr;
    guest_return(8);
}

/* Writes the iterator, and nothing else. */
int hash_find_writes(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = guest_arg(0); out[0].len = 4;
    return 1;
}

/* The value stored under `key`, or 0 when there is none -- the usual way the
 * game reads one of these tables (0 doubles as "absent", so a stored 0 and a
 * missing key look the same to the caller). */
static uint32_t hash_get_value(const HashTable *table, uint32_t key)
{
    uint32_t entry = hash_find(table, key);
    if (entry == HASH_NOT_FOUND)
        return 0;
    return GUEST(const HashEntry, entry)->value;
}

/* 0x0010E3F0: thiscall (ecx = table), key by value on the stack, ret 4. */
void hash_get_value_glue(void)
{
    g_eax = hash_get_value(GUEST(const HashTable, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x00109F70: the same lookup in one particular table, the one whose address
 * the global at 0x002867A8 holds. fastcall: ecx points at the key; no stack
 * arguments. */
#define GLOBAL_TABLE_PTR_VA 0x002867A8u

void global_table_get_value_glue(void)
{
    const HashTable *table = GUEST(const HashTable, GUEST_U32(GLOBAL_TABLE_PTR_VA));
    g_eax = hash_get_value(table, GUEST_U32(g_ecx));
    guest_return(0);
}

/* 0x00110230: the value stored under the key, in the hash table that sits at +0x10
 * of an object (its class is not known yet), or 0 when the key is absent. */
typedef struct {
    uint8_t   unknown_0x00[0x10];
    HashTable table;             /* +0x10 */
} TableOwner;
_Static_assert(offsetof(TableOwner, table) == 0x10, "TableOwner layout");

static uint32_t table_owner_get_value(uint32_t self, uint32_t key)
{
    return hash_get_value(&GUEST(const TableOwner, self)->table, key);
}

/* Thiscall, ret 4: ecx = the object; the one stack argument is a pointer to the key.
 * The original reads the key through that pointer and then stores the key over the
 * argument slot itself (its scratch for the key-by-reference call into hash_find):
 * the store is kept here, so the caller's argument area matches. */
void table_owner_glue_get_value(void)
{
    uint32_t key = GUEST_U32(guest_arg(0));
    GUEST_U32(g_esp + 4u) = key;
    g_eax = table_owner_get_value(g_ecx, key);
    guest_return(4);
}

int table_owner_writes_get_value(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, 4);
}

int hash_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x001A99A0: the slot of a string in an open-addressing table keyed by strings. The
 * string's hash is h = h * 31 + c over its signed bytes, kept to 31 bits; the table (the
 * object's first dword) holds, for mask + 1 slots (mask is the third dword), the stored
 * hash of each slot (-1 = empty) followed by a pointer to its string. Probing starts at
 * hash & mask and steps by one, wrapping; a slot matches when its stored hash and its
 * string (strcmp 0x000B9AA0, not readable here) both equal. Returns the slot's index, or
 * mask + 1 when an empty slot is reached first. A full table without a match never ends
 * (kept). */
#define STRCMP_VA        0x000B9AA0u
#define EMPTY_SLOT_HASH  0xFFFFFFFFu
#define HASH_MULTIPLIER  31u
#define HASH_MASK_31     0x7FFFFFFFu

typedef struct {
    uint32_t slots;              /* +0x00  uint32_t hashes[mask + 1], then char *names[mask + 1] */
    uint32_t unknown_0x04;
    uint32_t mask;               /* +0x08 */
} StringKeyedTable;
_Static_assert(offsetof(StringKeyedTable, mask) == 8, "StringKeyedTable layout");

static uint32_t string_hash31(const char *s)
{
    uint32_t h = 0;
    for (; *s; s++)
        h = h * HASH_MULTIPLIER + (uint32_t)(int32_t)*s;
    return h & HASH_MASK_31;
}

static uint32_t string_table_find(const StringKeyedTable *t, uint32_t name_va)
{
    uint32_t hash = string_hash31(GUEST(const char, name_va));
    uint32_t slot = hash & t->mask;

    while (GUEST(const uint32_t, t->slots)[slot] != EMPTY_SLOT_HASH) {
        const uint32_t *hashes = GUEST(const uint32_t, t->slots);
        if (hashes[slot] == hash) {
            uint32_t args[2] = { name_va, hashes[t->mask + slot + 1u] };
            if (guest_call(STRCMP_VA, 0, 0, 2, args) == 0)
                return slot;
        }
        slot = (slot + 1u) & t->mask;
    }
    return t->mask + 1u;
}

/* thiscall, (string pointer); eax = the slot or mask + 1 */
void string_table_glue_find(void)
{
    g_eax = string_table_find(GUEST(const StringKeyedTable, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x001A98A0: the third per-slot array of the string-keyed table (after the hashes and
 * the names; what it holds is unknown), entry `slot`. */
enum { ARRAYS_BEFORE_THIRD = 2 };

static uint32_t string_table_third_array_entry(const StringKeyedTable *t, uint32_t slot)
{
    uint32_t entries_per_array = t->mask + 1u;
    return GUEST(const uint32_t, t->slots)[ARRAYS_BEFORE_THIRD * entries_per_array + slot];
}

/* thiscall, (slot); eax = the entry */
void string_table_glue_third_array_entry(void)
{
    g_eax = string_table_third_array_entry(GUEST(const StringKeyedTable, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x001A98C0: the first slot after `slot` that is in use (its hash is not the empty
 * marker). Returns mask + 1 when there is none; when slot + 1 is already past the mask
 * it is returned as it is (kept). Signed compares, as the original. */
static int32_t string_table_next_used_slot(const StringKeyedTable *t, int32_t slot)
{
    const uint32_t *hashes = GUEST(const uint32_t, t->slots);
    int32_t next = slot + 1;

    while (next <= (int32_t)t->mask) {
        if (hashes[next] != EMPTY_SLOT_HASH)
            break;
        next++;
    }
    return next;
}

/* thiscall, (slot); eax = the slot found */
void string_table_glue_next_used_slot(void)
{
    g_eax = (uint32_t)string_table_next_used_slot(GUEST(const StringKeyedTable, g_ecx),
                                                  (int32_t)guest_arg(0));
    guest_return(4);
}

/* 0x000E31B0: is the key in the hash table (hash_find does not say "not found")?
 * The iterator hash_find returns is kept in the routine's own frame. */
static bool hash_contains(const HashTable *table, uint32_t key)
{
    return hash_find(table, key) != HASH_NOT_FOUND;
}

/* thiscall, (key); al = the answer, the rest of eax is the address of the frame slot the
 * original gave hash_find (compared by al only) */
void hash_glue_contains(void)
{
    bool found = hash_contains(GUEST(const HashTable, g_ecx), guest_arg(0));
    g_eax = (g_eax & ~0xFFu) | (found ? 1u : 0u);
    guest_return(4);
}

/* 0x001139E0: remove a key from the hash table that sits at +0x0C of an object (its class
 * is not known yet): find the key's entry, and release the slot it is in (0x000909C0, in
 * containers.c). The slot is the entry's index, counted in 8-byte entries from the start of
 * the entries array. Returns what the release returns. A key that is absent makes hash_find
 * answer its end marker, and the slot index then comes out of that: not guarded (kept). */
#define SLOT_TABLE_RELEASE_VA 0x000909C0u

typedef struct {
    int32_t  mask;
    uint32_t entries;           /* -> HashEntry[mask + 1] */
    uint32_t states;            /* -> uint32_t[mask + 1] */
    uint32_t used;              /* +0x0C  how many slots are in use */
} CountedHashTable;

typedef struct {
    uint8_t          unknown_0x00[0x0C];
    CountedHashTable table;     /* +0x0C */
} CountedTableOwner;
_Static_assert(offsetof(CountedTableOwner, table) == 0x0C, "CountedTableOwner layout");

static int32_t counted_table_slot_of(const CountedHashTable *t, uint32_t key)
{
    return (int32_t)(hash_find((const HashTable *)t, key) - t->entries) >> 3;   /* signed: sar */
}

static uint32_t counted_table_erase(uint32_t self, uint32_t key)
{
    uint32_t table_va = self + (uint32_t)offsetof(CountedTableOwner, table);
    uint32_t slot = (uint32_t)counted_table_slot_of(GUEST(const CountedHashTable, table_va), key);
    return guest_thiscall(SLOT_TABLE_RELEASE_VA, table_va, 1, &slot);
}

/* thiscall, (key by value); ret 4; eax = the release's result */
void hash_glue_counted_table_erase(void)
{
    g_eax = counted_table_erase(g_ecx, guest_arg(0));
    guest_return(4);
}

int hash_writes_counted_table_erase(GuestRange *out, int max)
{
    const CountedHashTable *t = &GUEST(const CountedTableOwner, g_ecx)->table;
    uint32_t used_va = g_ecx + (uint32_t)(offsetof(CountedTableOwner, table) + offsetof(CountedHashTable, used));
    int32_t slot = counted_table_slot_of(t, guest_arg(0));
    int n = add_write_range(out, max, 0, used_va, sizeof t->used);
    if (slot < 0 || slot > t->mask)
        return -1;                       /* an absent key: the release goes off the table */
    /* the release clears this slot and the deleted run before it: any of the states */
    return add_write_range(out, max, n, t->states, sizeof(uint32_t) * ((uint32_t)t->mask + 1u));
}

/* 0x00115D00: the value stored under a key in a hash table (the same layout as hash_find's),
 * or 0 when there is none. Unlike hash_find it does not stop at a never-used slot: it looks
 * at every slot of the probe run (kept), and only an in-use slot with the key counts. */
static uint32_t hash_value_full_probe(const HashTable *table, uint32_t key)
{
    const uint32_t *states = GUEST(const uint32_t, table->states);
    const HashEntry *entries = GUEST(const HashEntry, table->entries);
    uint32_t slot = key & (uint32_t)table->mask;

    for (int32_t probes = 0; table->mask >= 0 && probes <= table->mask; probes++) {
        if (states[slot] == SLOT_IN_USE && entries[slot].key == key)
            return entries[slot].value;
        slot = (slot + 1) & (uint32_t)table->mask;
    }
    return 0;
}

/* thiscall, (pointer to the key); ret 4; eax = the value or 0 */
void hash_glue_value_full_probe(void)
{
    g_eax = hash_value_full_probe(GUEST(const HashTable, g_ecx), GUEST_U32(guest_arg(0)));
    guest_return(4);
}

/* 0x00113970: hand out the next key in [first, last] that the hash table at +0x0C does not
 * hold, searching from the cursor (+0x08) with wrap-around from last to first. The cursor is
 * first clamped into the range, and is left one past the key handed out. Never returns when
 * every key of the range is taken (kept). */
typedef struct {
    int32_t   first;            /* +0x00 */
    int32_t   last;             /* +0x04 */
    int32_t   cursor;           /* +0x08 */
    HashTable taken;            /* +0x0C */
} KeyAllocator;
_Static_assert(offsetof(KeyAllocator, cursor) == 0x08, "KeyAllocator layout");
_Static_assert(offsetof(KeyAllocator, taken) == 0x0C, "KeyAllocator layout");

static int32_t key_allocator_next(KeyAllocator *a)
{
    const int32_t first = a->first, last = a->last;
    int32_t key = first < a->cursor ? a->cursor : first;
    bool found = false;
    int32_t result = -1;

    if (key > last)
        key = last;
    a->cursor = key;
    while (!found) {
        if (hash_find(&a->taken, (uint32_t)a->cursor) == HASH_NOT_FOUND) {
            result = a->cursor;
            found = true;
        }
        a->cursor = a->cursor == last ? first : a->cursor + 1;
    }
    return result;
}

/* thiscall, no arguments; eax = the key */
void hash_glue_key_allocator_next(void)
{
    g_eax = (uint32_t)key_allocator_next(GUEST(KeyAllocator, g_ecx));
    guest_return(0);
}

int hash_writes_key_allocator_next(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(KeyAllocator, cursor), sizeof(int32_t));
}

/* 0x000FD1D0: the value stored under a key in the hash table that sits at +0xB0 of an object
 * (its class is not known yet), or 0 when the key is absent. */
typedef struct {
    uint8_t   unknown_0x00[0xB0];
    HashTable table;             /* +0xB0 */
} TableOwnerB0;
_Static_assert(offsetof(TableOwnerB0, table) == 0xB0, "TableOwnerB0 layout");

static uint32_t table_owner_b0_get_value(uint32_t self, uint32_t key)
{
    return hash_get_value(&GUEST(const TableOwnerB0, self)->table, key);
}

/* thiscall, (key by value); ret 4. The original passes the key to hash_find by the address
 * of its own argument slot and does not store to it. */
void hash_glue_table_owner_b0_get_value(void)
{
    g_eax = table_owner_b0_get_value(g_ecx, guest_arg(0));
    guest_return(4);
}

/* ---------------------------------------------------------------- counted records by key */

/* A record a hash table holds under its key; only its use count is known. */
typedef struct { uint8_t unknown_0x00[6]; uint16_t use_count; } CountedRecord;
_Static_assert(offsetof(CountedRecord, use_count) == 6, "CountedRecord layout");

#define RECORD_TABLE_A_VA 0x002867B0u   /* each holds the guest address of a HashTable */
#define RECORD_TABLE_B_VA 0x002867B4u

/* 0x00115D50 and 0x00115DB0: look the key up in the hash table a global holds (hash_find says
 * whether it is there); when it is, count one more use of the record stored under it
 * (looked up again, by the full probe) and return that record, looked up a last time with
 * the global read afresh. 0 when the key is absent. The two routines differ in the global. */
static uint32_t record_acquire(uint32_t table_global_va, uint32_t key)
{
    const HashTable *table = GUEST(const HashTable, GUEST_U32(table_global_va));

    if (hash_find(table, key) == HASH_NOT_FOUND)
        return 0;
    GUEST(CountedRecord, hash_value_full_probe(table, key))->use_count++;
    return hash_value_full_probe(GUEST(const HashTable, GUEST_U32(table_global_va)), key);
}

/* the use count of the record, when the key is there */
static int record_acquire_writes(GuestRange *out, int max, uint32_t table_global_va, uint32_t key)
{
    const HashTable *table = GUEST(const HashTable, GUEST_U32(table_global_va));

    if (hash_find(table, key) == HASH_NOT_FOUND)
        return 0;
    return add_write_range(out, max, 0, hash_value_full_probe(table, key) + (uint32_t)offsetof(CountedRecord, use_count),
                           sizeof(uint16_t));
}

/* thiscall with the key in ecx; no stack arguments; eax = the record or 0 */
void hash_glue_record_acquire_a(void)
{
    g_eax = record_acquire(RECORD_TABLE_A_VA, g_ecx);
    guest_return(0);
}

int hash_writes_record_acquire_a(GuestRange *out, int max)
{
    return record_acquire_writes(out, max, RECORD_TABLE_A_VA, g_ecx);
}

void hash_glue_record_acquire_b(void)
{
    g_eax = record_acquire(RECORD_TABLE_B_VA, g_ecx);
    guest_return(0);
}

int hash_writes_record_acquire_b(GuestRange *out, int max)
{
    return record_acquire_writes(out, max, RECORD_TABLE_B_VA, g_ecx);
}

/* ---------------------------------------------------------------- set a value under a key */

/* 0x000E3590: store a value under a key. A key already in the table has its value
 * replaced and the old value is returned; otherwise the pair is inserted (0x000E33D0,
 * arrays.c, which takes key and value by reference: the caller's own argument slots)
 * and 0 is returned. */
#define HASH_INSERT_VA 0x000E33D0u

typedef struct { uint32_t key, value; } KeyValueArgs;

static uint32_t hash_set_value(uint32_t table_va, uint32_t args_va, uint32_t iterator_va)
{
    const KeyValueArgs *args = GUEST(const KeyValueArgs, args_va);
    uint32_t entry = hash_find(GUEST(const HashTable, table_va), args->key);

    if (entry != HASH_NOT_FOUND) {
        HashEntry *found = GUEST(HashEntry, entry);
        uint32_t old = found->value;
        found->value = args->value;
        return old;
    }
    uint32_t insert_args[3] = { iterator_va, args_va + (uint32_t)offsetof(KeyValueArgs, key),
                                args_va + (uint32_t)offsetof(KeyValueArgs, value) };
    guest_thiscall(HASH_INSERT_VA, table_va, 3, insert_args);
    return 0;
}

/* thiscall (key, value by value); ret 8; eax = the old value or 0. The original's one
 * local, the iterator the lookup and the insert write, sits just below the entry esp. */
void hash_glue_set_value(void)
{
    uint32_t entry = g_esp, table = g_ecx;
    g_esp = entry - 8u;                  /* the saved ecx (the iterator's slot) and esi */
    g_eax = hash_set_value(table, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(8);
}

/* the replaced value, or what the insert changes: the count, the slot's state, the entry */
int hash_writes_set_value(GuestRange *out, int max)
{
    const CountedHashTable *table = GUEST(const CountedHashTable, g_ecx);
    uint32_t key = guest_arg(0);
    uint32_t entry = hash_find((const HashTable *)table, key);

    if (entry != HASH_NOT_FOUND)
        return add_write_range(out, max, 0, entry + (uint32_t)offsetof(HashEntry, value), sizeof(uint32_t));
    uint32_t slot = key & (uint32_t)table->mask;
    while (GUEST(const uint32_t, table->states)[slot] == SLOT_IN_USE)
        slot = (slot + 1) & (uint32_t)table->mask;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CountedHashTable, used), sizeof(uint32_t));
    n = add_write_range(out, max, n, table->states + slot * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
    return add_write_range(out, max, n, table->entries + slot * (uint32_t)sizeof(HashEntry), sizeof(HashEntry));
}

/* ---------------------------------------------------------------- a table of tables */

/* 0x000E2FE0: the value stored under a second key in the table that a first key's entry points
 * at (the nested table sits at +0x08 of the object the entry's value points at), or 0 when
 * either key is absent. The original stores the second lookup's iterator over its own first
 * argument slot (scratch), which is kept: `iterator_slot` receives it, and only when the first
 * key was found. */
typedef struct {
    uint8_t   unknown_0x00[8];
    HashTable table;             /* +0x08 */
} NestedTableHolder;
_Static_assert(offsetof(NestedTableHolder, table) == 8, "NestedTableHolder layout");

static uint32_t hash_get_nested_value(const HashTable *outer, uint32_t outer_key, uint32_t inner_key,
                                      uint32_t *iterator_slot)
{
    uint32_t outer_entry = hash_find(outer, outer_key);
    if (outer_entry == HASH_NOT_FOUND)
        return 0;
    const NestedTableHolder *holder = GUEST(const NestedTableHolder, GUEST(const HashEntry, outer_entry)->value);
    uint32_t inner_entry = hash_find(&holder->table, inner_key);
    *iterator_slot = inner_entry;
    if (inner_entry == HASH_NOT_FOUND)
        return 0;
    return GUEST(const HashEntry, inner_entry)->value;
}

/* thiscall (outer key, inner key by value); ret 8; eax = the value or 0. The first key's
 * stack slot is the original's scratch for the second lookup's iterator. */
void hash_glue_get_nested_value(void)
{
    g_eax = hash_get_nested_value(GUEST(const HashTable, g_ecx), guest_arg(0), guest_arg(1),
                                  GUEST(uint32_t, g_esp + 4u));
    guest_return(8);
}

int hash_writes_get_nested_value(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* ---- the object table: handles (TargetRef) to live objects ---- */
#define OBJECT_TABLE_VA 0x00286778u   /* the title's table of live objects, keyed by id */

/* A reference to an object: where it was when taken, and the object's id. */
typedef struct {
    float    x, y, z;
    float    radius;
    uint32_t id;                 /* +0x10 */
} TargetRef;
_Static_assert(offsetof(TargetRef, id) == 0x10, "TargetRef layout");

/* 0x0010BC40: the object that the id at `id_ptr` names in the title's object table,
 * or 0 when it is gone. */
static uint32_t object_by_id(uint32_t id_ptr)
{
    return table_owner_get_value(GUEST_U32(OBJECT_TABLE_VA), GUEST_U32(id_ptr));
}

/* Thiscall, plain ret: ecx = a pointer to the id; eax = the object or 0. */
void hash_glue_object_by_id(void)
{
    g_eax = object_by_id(g_ecx);
    guest_return(0);
}

/* 0x000A6F60: the object a TargetRef names, or 0 when it no longer exists. */
static uint32_t target_ref_resolve(uint32_t ref)
{
    return object_by_id(ref + offsetof(TargetRef, id));
}

/* Thiscall, plain ret: ecx = the TargetRef; eax = the object or 0. */
void hash_glue_target_ref_resolve(void)
{
    g_eax = target_ref_resolve(g_ecx);
    guest_return(0);
}

/* 0x000A6F50: whether a TargetRef still names a live object. */
static bool target_ref_is_live(uint32_t ref)
{
    return target_ref_resolve(ref) != 0;
}

/* Thiscall, plain ret: ecx = the TargetRef; eax = 1 when live, else 0 (all of eax). */
void hash_glue_target_ref_is_live(void)
{
    g_eax = target_ref_is_live(g_ecx) ? 1u : 0u;
    guest_return(0);
}

/* 0x000221A0: the address of whichever of an object's two TargetRefs (at +0x108 and
 * +0x130) to use: the first while it still names a live object, else the second. */
typedef struct {
    uint8_t   unknown_0x00[0x108];
    TargetRef primary;           /* +0x108 */
    uint8_t   unknown_0x11C[0x14];
    TargetRef fallback;          /* +0x130 */
} TwoTargetRefs;
_Static_assert(offsetof(TwoTargetRefs, fallback) == 0x130, "TwoTargetRefs layout");

static uint32_t live_target_ref(uint32_t self)
{
    uint32_t primary = self + offsetof(TwoTargetRefs, primary);
    return target_ref_is_live(primary) ? primary : self + offsetof(TwoTargetRefs, fallback);
}

/* thiscall, plain ret; eax = the address of the chosen ref */
void hash_glue_live_target_ref(void)
{
    g_eax = live_target_ref(g_ecx);
    guest_return(0);
}

/* ---- removing a slot from an open-addressing table that is closed up behind it ----
 *
 * A table of power-of-two capacity (the mask is capacity - 1): a key array, then one value
 * array per kind of value, each capacity long, in one block. An empty slot holds the
 * table's own empty marker. Probing is linear (back to the previous slot). After a slot
 * is emptied, the cluster of entries behind it is walked: each entry whose home slot
 * (hash of its key & mask) does not lie cyclically after the hole moves back into it. */
typedef struct {
    uint32_t slots;              /* +0x00  the key array (the value arrays follow it) */
    int32_t  used;               /* +0x04  entries in use */
    uint32_t mask;               /* +0x08 */
} ProbeTable;
_Static_assert(offsetof(ProbeTable, used) == 0x04, "ProbeTable layout");
_Static_assert(offsetof(ProbeTable, mask) == 0x08, "ProbeTable layout");

#define PROBE_HASH_MULTIPLIER 0x9E3779B1u   /* 2^32 / golden ratio */
#define HASH_KEY_SHIFT  4

/* the first slot of the cluster slot i is in: step back until an empty slot, then forward one */
static uint32_t cluster_start(const uint32_t *keys, uint32_t mask, uint32_t i, uint32_t empty)
{
    uint32_t p = (i + mask) & mask;
    while (keys[p] != empty)
        p = (p + mask) & mask;
    return (p + 1u) & mask;
}

/* does the entry at slot j, with the home slot given, move back into the hole? (the
 * cyclic range test, written as the original compares, unsigned) */
static bool entry_moves_back(uint32_t j, uint32_t hole, uint32_t start, uint32_t home)
{
    if (j >= start && home > hole)
        return false;
    if (j < hole && (home > hole || home <= j))
        return false;
    return home <= hole || home >= start;
}

/* 0x000B9840: empty slot i of a table whose empty marker is 0 and whose home slot is
 * ((key >> 4) * 0x9E3779B1) & mask; one value array. The cluster start is left in the
 * argument's slot (kept). Returns the slot where the walk stopped, an empty one. */
static uint32_t probe_table_remove_shifted(ProbeTable *t, uint32_t i, uint32_t *arg_slot)
{
    uint32_t *keys = GUEST(uint32_t, t->slots);
    uint32_t *values = keys + (t->mask + 1u);
    uint32_t start, hole = i, j;
    t->used--;
    keys[i] = 0;
    start = cluster_start(keys, t->mask, i, 0);
    *arg_slot = start;
    for (j = (i + 1u) & t->mask; keys[j] != 0; j = (j + 1u) & t->mask) {
        uint32_t home = ((keys[j] >> HASH_KEY_SHIFT) * PROBE_HASH_MULTIPLIER) & t->mask;
        if (entry_moves_back(j, hole, start, home)) {
            keys[hole] = keys[j];
            values[hole] = values[j];
            keys[j] = 0;
            hole = j;
        }
    }
    return j;
}

/* thiscall, one argument (the slot; its slot is scratch); ret 4; eax = where the walk stopped */
void hash_glue_probe_table_remove_shifted(void)
{
    uint32_t arg = g_esp + 4u;
    g_eax = probe_table_remove_shifted(GUEST(ProbeTable, g_ecx), guest_arg(0), GUEST(uint32_t, arg));
    guest_return(4);
}

/* the argument's slot, the count, and the key array and the value array */
static int probe_table_ranges(GuestRange *out, int max, uint32_t table_va, uint32_t arrays)
{
    const ProbeTable *t = GUEST(const ProbeTable, table_va);
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
    n = add_write_range(out, max, n, table_va + (uint32_t)offsetof(ProbeTable, used), sizeof t->used);
    return add_write_range(out, max, n, t->slots, arrays * (t->mask + 1u) * (uint32_t)sizeof(uint32_t));
}

int hash_writes_probe_table_remove_shifted(GuestRange *out, int max)
{
    return probe_table_ranges(out, max, g_ecx, 2);
}

/* 0x000B9900: take a key out of the table of probe_table_remove_shifted: find its
 * slot (home slot, then linear probing to the first empty one) and empty it, closing
 * the gap. Returns false when the key is not in the table. The slot is compared
 * as a signed number against the mask, as the original does (kept). */
static uint32_t probe_table_slot_of_key(const ProbeTable *t, uint32_t key)
{
    const uint32_t *keys = GUEST(const uint32_t, t->slots);
    uint32_t i = ((key >> HASH_KEY_SHIFT) * PROBE_HASH_MULTIPLIER) & t->mask;
    while (keys[i] != 0) {
        if (keys[i] == key)
            return i;
        i = (i + 1u) & t->mask;
    }
    return t->mask + 1u;
}

static bool probe_table_erase_key(ProbeTable *t, uint32_t key)
{
    uint32_t slot = probe_table_slot_of_key(t, key), scratch;
    if ((int32_t)slot > (int32_t)t->mask)
        return false;
    probe_table_remove_shifted(t, slot, &scratch);
    return true;
}

/* thiscall, one argument (the key); ret 4; eax = 0 when the key was taken out, else 1 */
void hash_glue_probe_table_erase_key(void)
{
    g_eax = probe_table_erase_key(GUEST(ProbeTable, g_ecx), guest_arg(0)) ? 0u : 1u;
    guest_return(4);
}

/* the count, and the key array and the value array, when the key is in the table */
int hash_writes_probe_table_erase_key(GuestRange *out, int max)
{
    const ProbeTable *t = GUEST(const ProbeTable, g_ecx);
    int n;
    if ((int32_t)probe_table_slot_of_key(t, guest_arg(0)) > (int32_t)t->mask)
        return 0;
    n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ProbeTable, used), sizeof t->used);
    return add_write_range(out, max, n, t->slots, 2u * (t->mask + 1u) * (uint32_t)sizeof(uint32_t));
}

/* 0x001A9A60: the same for a table whose empty marker is 0xFFFFFFFF and whose home slot is
 * the key & mask; two value arrays. */
#define PROBE_EMPTY_ALL_ONES 0xFFFFFFFFu

static uint32_t probe_table_remove_masked(ProbeTable *t, uint32_t i, uint32_t *arg_slot)
{
    uint32_t *keys = GUEST(uint32_t, t->slots);
    uint32_t *values_a = keys + (t->mask + 1u);
    uint32_t *values_b = values_a + (t->mask + 1u);
    uint32_t start, hole = i, j;
    t->used--;
    keys[i] = PROBE_EMPTY_ALL_ONES;
    start = cluster_start(keys, t->mask, i, PROBE_EMPTY_ALL_ONES);
    *arg_slot = start;
    for (j = (i + 1u) & t->mask; keys[j] != PROBE_EMPTY_ALL_ONES; j = (j + 1u) & t->mask) {
        uint32_t home = keys[j] & t->mask;
        if (entry_moves_back(j, hole, start, home)) {
            keys[hole] = keys[j];
            values_a[hole] = values_a[j];
            values_b[hole] = values_b[j];
            keys[j] = PROBE_EMPTY_ALL_ONES;
            hole = j;
        }
    }
    return j;
}

/* thiscall, one argument (the slot; its slot is scratch); ret 4; eax = where the walk stopped */
void hash_glue_probe_table_remove_masked(void)
{
    uint32_t arg = g_esp + 4u;
    g_eax = probe_table_remove_masked(GUEST(ProbeTable, g_ecx), guest_arg(0), GUEST(uint32_t, arg));
    guest_return(4);
}

int hash_writes_probe_table_remove_masked(GuestRange *out, int max)
{
    return probe_table_ranges(out, max, g_ecx, 3);
}

/* 0x001A9A20: look a string up in the string-keyed table: the entry its slot has in the
 * third per-slot array goes to *entry. Returns false, *entry untouched, when the string is
 * not there. The slot is compared with the mask as a signed number (kept). */
static bool string_table_lookup(const StringKeyedTable *t, uint32_t name_va, uint32_t *entry)
{
    uint32_t slot = string_table_find(t, name_va);
    if ((int32_t)slot > (int32_t)t->mask)
        return false;
    *entry = string_table_third_array_entry(t, slot);
    return true;
}

/* thiscall, (string pointer, where the entry goes); ret 8; eax = 0 when found, else 1 */
void string_table_glue_lookup(void)
{
    uint32_t name_va = guest_arg(0), entry_va = guest_arg(1);
    g_eax = string_table_lookup(GUEST(const StringKeyedTable, g_ecx), name_va, GUEST(uint32_t, entry_va)) ? 0u : 1u;
    guest_return(8);
}

int string_table_writes_lookup(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(1), sizeof(uint32_t));
}

/* 0x00188B40: look a name up in the string table an object points at, and hand its entry to
 * the caller with bit 0 cleared (what the bit marks is not known yet). A name that is not
 * there gives 0. Returns what the lookup returns: 0 when
 * the name was found, else 1. */
#define STRING_TABLE_LOOKUP_VA 0x001A9A20u
#define ENTRY_MARK_BIT         1u

typedef struct {
    uint32_t unknown_0x00[2];
    uint32_t table;              /* +0x08  StringKeyedTable * */
} StringTableHolder;
_Static_assert(offsetof(StringTableHolder, table) == 0x08, "StringTableHolder layout");

static uint32_t string_table_holder_lookup(const StringTableHolder *holder, uint32_t name_va,
                                           uint32_t *entry_out, uint32_t found_va)
{
    const uint32_t args[2] = { name_va, found_va };
    uint32_t missing;
    *GUEST(uint32_t, found_va) = 0;
    missing = guest_thiscall(STRING_TABLE_LOOKUP_VA, holder->table, 2, args);
    *entry_out = *GUEST(const uint32_t, found_va) & ~ENTRY_MARK_BIT;
    return missing;
}

/* thiscall, (string pointer, where the entry goes); ret 8. The lookup's answer lands in a
 * local, the word just below the return address. */
void string_table_glue_holder_lookup(void)
{
    const uint32_t entry = g_esp, found_va = entry - 4u;
    const uint32_t name_va = guest_arg(0), entry_out = guest_arg(1);
    g_esp = found_va;
    g_eax = string_table_holder_lookup(GUEST(const StringTableHolder, g_ecx), name_va,
                                       GUEST(uint32_t, entry_out), found_va);
    g_esp = entry;
    guest_return(8);
}

/* 0x001A9B30: take a string out of the string-keyed table: find its slot, empty it and
 * close the gap behind it. Returns false when the string is not there. The string-keyed
 * table and the probe table are the same object (hashes for keys, two value arrays). */
_Static_assert(offsetof(StringKeyedTable, mask) == offsetof(ProbeTable, mask), "one table, two views");

static bool string_table_remove(uint32_t table_va, uint32_t name_va)
{
    ProbeTable *t = GUEST(ProbeTable, table_va);
    uint32_t slot = string_table_find(GUEST(const StringKeyedTable, table_va), name_va), scratch;
    if ((int32_t)slot > (int32_t)t->mask)
        return false;
    probe_table_remove_masked(t, slot, &scratch);
    return true;
}

/* thiscall, (string pointer); ret 4; eax = 0 when the string was taken out, else 1 */
void string_table_glue_remove(void)
{
    g_eax = string_table_remove(g_ecx, guest_arg(0)) ? 0u : 1u;
    guest_return(4);
}

/* The count and all three arrays, whether or not the string is there: finding out would
 * mean calling the guest's string compare from here. */
int string_table_writes_remove(GuestRange *out, int max)
{
    const ProbeTable *t = GUEST(const ProbeTable, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ProbeTable, used), sizeof t->used);
    return add_write_range(out, max, n, t->slots, 3u * (t->mask + 1u) * (uint32_t)sizeof(uint32_t));
}

/* ---------------------------------------------------------------- erase through a (table, key) pair */

/* 0x0011CC90: a small record holds a counted table's owner and a key; erase that key from
 * that table (counted_table_erase). Returns what the erase returns. */
typedef struct {
    uint32_t table_owner;       /* +0x00  CountedTableOwner * */
    uint32_t key;               /* +0x04 */
} TableKeyPair;
_Static_assert(offsetof(TableKeyPair, key) == 0x04, "TableKeyPair layout");

static uint32_t table_key_pair_erase(const TableKeyPair *pair)
{
    return counted_table_erase(pair->table_owner, pair->key);
}

/* thiscall, no arguments; plain ret; eax = the erase's result. The pair is read before
 * anything is called out. */
void hash_glue_table_key_pair_erase(void)
{
    g_eax = table_key_pair_erase(GUEST(const TableKeyPair, g_ecx));
    guest_return(0);
}

/* what counted_table_erase writes (see hash_writes_counted_table_erase), for this pair */
int hash_writes_table_key_pair_erase(GuestRange *out, int max)
{
    const TableKeyPair *pair = GUEST(const TableKeyPair, g_ecx);
    const CountedHashTable *t = &GUEST(const CountedTableOwner, pair->table_owner)->table;
    uint32_t used_va = pair->table_owner
                       + (uint32_t)(offsetof(CountedTableOwner, table) + offsetof(CountedHashTable, used));
    int32_t slot = counted_table_slot_of(t, pair->key);
    int n = add_write_range(out, max, 0, used_va, sizeof t->used);
    if (slot < 0 || slot > t->mask)
        return -1;                       /* an absent key: the release goes off the table */
    return add_write_range(out, max, n, t->states, sizeof(uint32_t) * ((uint32_t)t->mask + 1u));
}

/* ---------------------------------------------------------------- is a keyed object gone */

/* The world's record of the objects it places, keyed by object id. A record speaks for an
 * object that may not be loaded; the class has a "used up" question in its method table. */
typedef struct {
    uint8_t   unknown_0x00[0x2C];
    HashTable placements;        /* +0x2C  id -> PlacementRecord */
} PlacementManager;
_Static_assert(offsetof(PlacementManager, placements) == 0x2C, "PlacementManager layout");

typedef struct {
    uint32_t methods;            /* +0x00  uint32_t[]: the class's method table */
} PlacementRecord;

/* A loaded object, as far as this question needs it: its own class, and the condition
 * (health) part it carries when it is of the destructible family. */
typedef struct {
    uint32_t methods;            /* +0x00 */
    uint8_t  unknown_0x04[0xB8];
    uint32_t condition_methods;  /* +0xBC  the condition part starts with its own table */
} KeyedObject;
_Static_assert(offsetof(KeyedObject, condition_methods) == 0xBC, "KeyedObject layout");

/* 0x00063E30: the placement record of an object id, or 0 when there is none. `*entry`
 * receives what the search of the table found (its "not found" marker included). */
static uint32_t placement_record_of(const PlacementManager *m, uint32_t id, uint32_t *entry)
{
    *entry = hash_find(&m->placements, id);
    if (*entry == HASH_NOT_FOUND)
        return 0;
    return GUEST(const HashEntry, *entry)->value;
}

/* thiscall, (pointer to the id); ret 4; eax = the record. The search result goes over the
 * argument's own slot, as in the original. */
void hash_glue_placement_record_of(void)
{
    uint32_t id = GUEST_U32(guest_arg(0));
    g_eax = placement_record_of(GUEST(const PlacementManager, g_ecx), id, GUEST(uint32_t, g_esp + 4u));
    guest_return(4);
}

int hash_writes_placement_record_of(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

#define PLACEMENT_MANAGER_PTR_VA 0x0025B164u  /* holds the PlacementManager's address */
#define DESTRUCTIBLE_CLASS_ID    0x883240FCu
enum { METHOD_OBJECT_IS_A = 7, METHOD_PLACEMENT_USED_UP = 12, METHOD_CONDITION_EMPTY = 18 };

/* 0x00063E60: is the object with this id gone? Its placement record answers when there is
 * one (used up: no copies left, for a group every member). Otherwise the loaded object
 * does: gone when it is not loaded at all, or when it is destructible and its health is
 * empty (|health| < 0.00001). `*entry` receives what the search of the records found.
 *
 * The key is taken by address because the loaded-object lookup reads it afresh. */
static bool keyed_object_is_gone(uint32_t manager, uint32_t key_va, uint32_t *entry)
{
    *entry = hash_find(&GUEST(const PlacementManager, manager)->placements, GUEST_U32(key_va));
    if (*entry != HASH_NOT_FOUND) {
        uint32_t record = GUEST(const HashEntry, *entry)->value;
        if (record) {
            uint32_t methods = GUEST(const PlacementRecord, record)->methods;
            return (guest_thiscall(GUEST(const uint32_t, methods)[METHOD_PLACEMENT_USED_UP], record, 0, NULL)
                    & 0xFFu) != 0;
        }
    }

    uint32_t object = hash_get_value(GUEST(const HashTable, GUEST_U32(GLOBAL_TABLE_PTR_VA)), GUEST_U32(key_va));
    if (!object)
        return true;
    const KeyedObject *o = GUEST(const KeyedObject, object);
    const uint32_t class_id = DESTRUCTIBLE_CLASS_ID;
    if (!(guest_thiscall(GUEST(const uint32_t, o->methods)[METHOD_OBJECT_IS_A], object, 1, &class_id) & 0xFFu))
        return false;
    return (guest_thiscall(GUEST(const uint32_t, o->condition_methods)[METHOD_CONDITION_EMPTY],
                           object + (uint32_t)offsetof(KeyedObject, condition_methods), 0, NULL) & 0xFFu) != 0;
}

/* thiscall, (pointer to the key); ret 4; al = the answer (every caller tests al only). The
 * original gives hash_find its own argument slot for the result, so the entry's address
 * (or the end marker) replaces the key pointer there. */
void hash_glue_keyed_object_is_gone(void)
{
    uint32_t entry, slot_va = g_esp + 4u;
    bool gone = keyed_object_is_gone(g_ecx, guest_arg(0), &entry);
    GUEST_U32(slot_va) = entry;
    g_eax = (g_eax & ~0xFFu) | (gone ? 1u : 0u);
    guest_return(4);
}

/* The argument slot only: no method that can be reached here stores outside its frame.
 *   used up:         0x00066830 (reads one word) or the group's 0x000AA1C0 (asks each member
 *                    the same question). The records' table 0x00063970 builds has just
 *                    these three classes (0x0022AF08, 0x00230340, 0x002302D0).
 *   is a:            compares the id with constants, in every class of the object family.
 *   condition empty: in every table a constructor stores at +0xBC it is 0x000120B0 (reads
 *                    the health through 0x00012070 or 0x00042B70, both plain reads) or
 *                    0x00043610 (a plain read); the abstract base's has the pure-call trap. */
int hash_writes_keyed_object_is_gone(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* 0x00074000: the loaded object with this id, or 0 when it is gone (see above) or not
 * loaded. The game asks this before it uses an object it remembers by id. */
static uint32_t live_object_by_key(uint32_t key_va)
{
    uint32_t entry;
    if (keyed_object_is_gone(GUEST_U32(PLACEMENT_MANAGER_PTR_VA), key_va, &entry))
        return 0;
    return hash_get_value(GUEST(const HashTable, GUEST_U32(GLOBAL_TABLE_PTR_VA)), GUEST_U32(key_va));
}

/* fastcall: ecx = the key itself; plain ret; eax = the object or 0. The original pushes the
 * key and hands on that local's address: the same place is used here, with the stack
 * pointer lowered over it for the calls. Nothing outside the frame is written. */
void hash_glue_live_object_by_key(void)
{
    uint32_t entry_esp = g_esp, key_va = entry_esp - 4u;
    GUEST_U32(key_va) = g_ecx;
    g_esp = key_va;
    g_eax = live_object_by_key(key_va);
    g_esp = entry_esp;
    guest_return(0);
}

/* 0x00074030: where the object with this id is: the address of its position, or 0 when it is gone. When it is
 * not loaded, its placement record's (0x00063ED0). */
#define KEYED_OBJECT_IS_GONE_VA  0x00063E60u /* thiscall on the placement manager (the key's address); al */
#define KEYED_OBJECT_PLACE_VA    0x00063ED0u /* the same -> its position, or 0 */
#define LOADED_OBJECT_BY_KEY_VA  0x00109F70u /* register: the key's address -> the object, or 0 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t place_methods; } PlacedKeyedObject;                  /* +0x18 */
_Static_assert(offsetof(PlacedKeyedObject, place_methods) == 0x18, "PlacedKeyedObject layout");
typedef struct { uint32_t position; } PlaceMethods;                          /* () -> three floats */

static uint32_t position_by_key(uint32_t key_va)
{
    if (guest_thiscall(KEYED_OBJECT_IS_GONE_VA, GUEST_U32(PLACEMENT_MANAGER_PTR_VA), 1, &key_va) & 0xFFu)
        return 0;
    const uint32_t object = guest_thiscall(LOADED_OBJECT_BY_KEY_VA, key_va, 0, NULL);
    if (!object)
        return guest_thiscall(KEYED_OBJECT_PLACE_VA, GUEST_U32(PLACEMENT_MANAGER_PTR_VA), 1, &key_va);
    const uint32_t place = object + (uint32_t)offsetof(PlacedKeyedObject, place_methods);
    return guest_thiscall(GUEST(const PlaceMethods, GUEST_U32(place))->position, place, 0, NULL);
}

/* fastcall: ecx = the key itself, kept in the one local; plain ret; eax = the position's address or 0. A class's
 * position method may refresh what it answers with: hash_writes_decline. */
void hash_glue_position_by_key(void)
{
    const uint32_t entry = g_esp, key_va = entry - 4u;
    GUEST_U32(key_va) = g_ecx;
    g_esp = key_va;
    g_eax = position_by_key(key_va);
    g_esp = entry;
    guest_return(0);
}

/* The questions about a live object's place that a TargetRef is kept up to date with. */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t position;           /* +0x1C: () -> three floats */
    uint8_t  unknown_0x20[0x0C];
    uint32_t radius;             /* +0x2C: () -> float */
    uint8_t  unknown_0x30[8];
    uint32_t state_bits;         /* +0x38: () -> bits; what 1 stands for is not known */
} TargetPlaceVtable;
enum { TARGET_KEEPS_PLACE = 1 };
_Static_assert(offsetof(TargetPlaceVtable, position) == 0x1C, "TargetPlaceVtable layout");
_Static_assert(offsetof(TargetPlaceVtable, radius) == 0x2C, "TargetPlaceVtable layout");
_Static_assert(offsetof(TargetPlaceVtable, state_bits) == 0x38, "TargetPlaceVtable layout");
typedef struct { float x, y, z; } TargetPlace;

#define OBJECT_BY_ID_VA 0x0010BC40u   /* thiscall (): object_by_id, above */

static uint32_t target_ref_object(uint32_t ref)
{
    return guest_thiscall(OBJECT_BY_ID_VA, ref + (uint32_t)offsetof(TargetRef, id), 0, NULL);
}
static const TargetPlaceVtable *target_place_vtable(uint32_t object)
{
    return GUEST(const TargetPlaceVtable, GUEST_U32(object));
}

/* 0x000A70A0: bring a reference's position up to date with its object's, if the object is still
 * there and does not say otherwise. */
static void target_ref_refresh(uint32_t ref)
{
    const uint32_t object = target_ref_object(ref);
    if (!object || (guest_thiscall(target_place_vtable(object)->state_bits, object, 0, NULL) & TARGET_KEEPS_PLACE))
        return;
    const uint32_t place_va = guest_thiscall(target_place_vtable(object)->position, object, 0, NULL);
    const TargetPlace place = *GUEST(const TargetPlace, place_va);
    TargetRef *r = GUEST(TargetRef, ref);
    r->x = place.x;
    r->y = place.y;
    r->z = place.z;
}

/* thiscall, plain ret, two saved registers; the result is the reference itself */
void hash_glue_target_ref_refresh(void)
{
    const uint32_t entry = g_esp, ref = g_ecx;
    g_esp = entry - 8u;
    target_ref_refresh(ref);
    g_esp = entry;
    g_eax = ref;
    guest_return(0);
}

/* the position; the object is only asked (its methods in this slot family are getters) */
int hash_writes_target_ref_refresh(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(TargetPlace));
}

/* 0x000A70E0: copy a reference. The radius is asked of the object first, if it is still there,
 * and stored in the reference copied from as well (kept). */
static void target_ref_copy(uint32_t to, uint32_t from)
{
    TargetRef *t = GUEST(TargetRef, to), *f = GUEST(TargetRef, from);
    t->x = f->x;
    t->y = f->y;
    t->z = f->z;
    const uint32_t object = target_ref_object(from);
    if (object) {
        guest_thiscall(target_place_vtable(object)->radius, object, 0, NULL);
        f->radius = (float)guest_pop_st0();
    }
    t->radius = f->radius;
    t->id = f->id;
}

/* thiscall, one argument, ret 4, three saved registers; the result is the copy */
void hash_glue_target_ref_copy(void)
{
    const uint32_t entry = g_esp, to = g_ecx, from = guest_arg(0);
    g_esp = entry - 12u;
    target_ref_copy(to, from);
    g_esp = entry;
    g_eax = to;
    guest_return(4);
}

int hash_writes_target_ref_copy(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(TargetRef));
    return add_write_range(out, max, n, guest_arg(0) + (uint32_t)offsetof(TargetRef, radius), sizeof(float));
}

/* 0x000A7490: a reference to what an object is after: the one it keeps while it has a target, else
 * a reference to a mere place. */
#define TARGET_REF_COPY_VA  0x000A70E0u      /* thiscall (from) */
#define TARGET_REF_PLACE_VA 0x000A6FA0u      /* thiscall (position) */
typedef struct {
    uint8_t   unknown_0x00[0x1C];
    float     place[3];          /* +0x1C */
    uint8_t   unknown_0x28[0x14];
    TargetRef target;            /* +0x3C */
    uint8_t   unknown_0x50[0x34];
    uint32_t  targets;           /* +0x84  0: only the place */
} TargetHolder;
_Static_assert(offsetof(TargetHolder, target) == 0x3C, "TargetHolder layout");
_Static_assert(offsetof(TargetHolder, targets) == 0x84, "TargetHolder layout");

static void target_holder_ref(uint32_t holder_va, uint32_t out_va)
{
    const bool has = GUEST(const TargetHolder, holder_va)->targets > 0;
    const uint32_t from = holder_va + (uint32_t)(has ? offsetof(TargetHolder, target) : offsetof(TargetHolder, place));
    guest_thiscall(has ? TARGET_REF_COPY_VA : TARGET_REF_PLACE_VA, out_va, 1, &from);
}

/* thiscall (out); ret 4; the result is out */
void hash_glue_target_holder_ref(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    g_esp = entry - 4u;
    target_holder_ref(g_ecx, out);
    g_esp = entry;
    g_eax = out;
    guest_return(4);
}

/* the copy; and the radius in the one copied from, as hash_writes_target_ref_copy */
int hash_writes_target_holder_ref(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(0), sizeof(TargetRef));
    if (GUEST(const TargetHolder, g_ecx)->targets == 0)
        return n;
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(TargetHolder, target.radius), sizeof(float));
}

/* ---------------------------------------------------------------- making the title's tables
 *
 * 0x000FD110 (and 0x000954F0, the same again) give an open-addressing table room for at least so many
 * pairs: the next power of two, 8 bytes each and a state word each, all "never used". */
#define TABLE_MAKE_ROOM_VA       0x000FD110u /* thiscall (pairs); not readable yet */
#define SLOT_TABLE_MAKE_ROOM_VA  0x000954F0u /* the same */

int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);  /* memory.c */

static void table_make_room(uint32_t table_va, uint32_t pairs)
{
    guest_thiscall(TABLE_MAKE_ROOM_VA, table_va, 1, &pairs);
}

/* the sizes of the two blocks a table of `places` places (a power of two) asks for, in order */
static void table_block_sizes(uint32_t bytes[2], uint32_t places)
{
    bytes[0] = places * (uint32_t)sizeof(HashEntry);
    bytes[1] = places * (uint32_t)sizeof(uint32_t);
}

/* 0x000E31E0: at the start, room for 256 pairs in the table the global at 0x00250EC4 points at, if there is one. */
#define TABLE_250EC4_VA 0x00250EC4u
enum { TABLE_250EC4_PAIRS = 0x100 };

static void table_250ec4_make_room(void)
{
    const uint32_t table = GUEST_U32(TABLE_250EC4_VA);
    if (table)
        table_make_room(table, TABLE_250EC4_PAIRS);
}

/* no arguments; plain ret; no result is read */
void hash_glue_table_250ec4_make_room(void)
{
    table_250ec4_make_room();
    guest_return(0);
}

/* the table and its two blocks; without a table the global stands in, unchanged */
int hash_writes_table_250ec4_make_room(GuestRange *out, int max)
{
    const uint32_t table = GUEST_U32(TABLE_250EC4_VA);
    uint32_t bytes[2], made[2];
    if (!table)
        return add_write_range(out, max, 0, TABLE_250EC4_VA, sizeof(uint32_t));
    table_block_sizes(bytes, TABLE_250EC4_PAIRS);
    return memory_alloc_run_writes(out, max, add_write_range(out, max, 0, table, sizeof(CountedHashTable)), bytes, 2, made);
}

/* 0x000FD050: the same for the pair of tables behind the global at 0x00258424, 32 pairs each. */
#define TABLE_PAIR_258424_VA 0x00258424u
enum { TABLE_PAIR_258424_PAIRS = 0x20 };
typedef struct { CountedHashTable table[2]; } HashTablePair;
_Static_assert(offsetof(HashTablePair, table[1]) == 0x10, "HashTablePair layout");

static void table_pair_258424_make_room(void)
{
    const uint32_t pair = GUEST_U32(TABLE_PAIR_258424_VA);
    if (!pair)
        return;
    table_make_room(pair, TABLE_PAIR_258424_PAIRS);
    table_make_room(pair + (uint32_t)offsetof(HashTablePair, table[1]), TABLE_PAIR_258424_PAIRS);
}

/* no arguments; plain ret; one saved register; no result is read */
void hash_glue_table_pair_258424_make_room(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    table_pair_258424_make_room();
    g_esp = entry;
    guest_return(0);
}

int hash_writes_table_pair_258424_make_room(GuestRange *out, int max)
{
    const uint32_t pair = GUEST_U32(TABLE_PAIR_258424_VA);
    uint32_t bytes[4], made[4];
    if (!pair)
        return add_write_range(out, max, 0, TABLE_PAIR_258424_VA, sizeof(uint32_t));
    table_block_sizes(bytes, TABLE_PAIR_258424_PAIRS);
    table_block_sizes(bytes + 2, TABLE_PAIR_258424_PAIRS);
    return memory_alloc_run_writes(out, max, add_write_range(out, max, 0, pair, sizeof(HashTablePair)), bytes, 4, made);
}

/* 0x000E36F0: get the maker of objects from resources (*0x00250EF8, see resources.c) ready: room in its four
 * tables, then the routines that make a scene (0x000E3300) and a scene node (0x000E32E0) under their
 * types. Without a maker the two are stored all the same, through a null pointer (kept). */
#define OBJECT_MAKER_GLOBAL_VA 0x00250EF8u
#define MAKER_FIND_VA          0x0010E290u   /* thiscall (entry out, type by address) */
enum { MAKER_TYPES = 50, MAKER_OBJECTS = 20000 };
typedef struct { CountedHashTable makers, made, table_0x20, copies; } MakerTables;
_Static_assert(offsetof(MakerTables, copies) == 0x30, "MakerTables layout");
typedef struct { uint32_t type, found, inserted; } MakerFrame;        /* the original's locals */

static void maker_register(uint32_t type, uint32_t make_va, uint32_t frame_va)
{
    const uint32_t maker = GUEST_U32(OBJECT_MAKER_GLOBAL_VA);
    const uint32_t type_va = frame_va + (uint32_t)offsetof(MakerFrame, type), found_va = frame_va + (uint32_t)offsetof(MakerFrame, found);
    const uint32_t find[2] = { found_va, type_va };
    const uint32_t insert[3] = { frame_va + (uint32_t)offsetof(MakerFrame, inserted), type_va, found_va };
    MakerFrame *f = GUEST(MakerFrame, frame_va);

    f->type = type;
    guest_thiscall(MAKER_FIND_VA, maker, 2, find);
    if (f->found != HASH_NOT_FOUND) {
        GUEST(HashEntry, f->found)->value = make_va;
        return;
    }
    f->found = make_va;
    guest_thiscall(HASH_INSERT_VA, maker, 3, insert);
}

static void object_maker_prepare(uint32_t frame_va)
{
    const uint32_t maker = GUEST_U32(OBJECT_MAKER_GLOBAL_VA);
    if (maker) {
        table_make_room(maker + (uint32_t)offsetof(MakerTables, makers), MAKER_TYPES);
        table_make_room(maker + (uint32_t)offsetof(MakerTables, made), MAKER_OBJECTS);
        table_make_room(maker + (uint32_t)offsetof(MakerTables, table_0x20), MAKER_TYPES);
        table_make_room(maker + (uint32_t)offsetof(MakerTables, copies), MAKER_OBJECTS);
    }
    maker_register(0x59CE7BCBu, 0x000E3300u, frame_va);
    maker_register(0xE3554C44u, 0x000E32E0u, frame_va);
}

/* no arguments; plain ret; three locals and a saved register; no result is read */
void hash_glue_object_maker_prepare(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    object_maker_prepare(entry - (uint32_t)sizeof(MakerFrame));
    g_esp = entry;
    guest_return(0);
}

/* The two large tables take 32768 places, 384 KB each: more than the harness holds. Checked with
 * DAH_READABLE=trace. */
int hash_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x0010E810: construct the title's object of 0x3F10 bytes with a table for 512 pairs, an array with room for
 * 200 pointers, and three pools of its own memory: 200 of 16 bytes, 200 of 44, 10 of 404. Its table is then
 * filled from a resource (0x0010E6A0). What the object is for is not known here. */
#define TABLE_FILL_FROM_RESOURCE_VA 0x0010E6A0u  /* thiscall (); not readable yet */
#define OWN_POOL_THREAD_VA   0x000507B0u     /* thiscall (): pool_thread_free_list */
#define POINTERS_ALLOCATE_VA 0x0006B6F0u    /* (bytes) */
enum { THREE_POOLS_PAIRS = 400, THREE_POOLS_PLACES = 512, THREE_POOLS_POINTERS = 200 };
typedef struct { uint32_t used, most, each, block; uint8_t own_block; uint8_t unknown_0x11[3]; uint32_t free; } OwnPool;
_Static_assert(sizeof(OwnPool) == 0x18, "OwnPool size");
typedef struct { uint8_t bytes[16]; } PoolItem16;
typedef struct { uint8_t bytes[44]; } PoolItem44;
typedef struct { uint8_t bytes[404]; } PoolItem404;
typedef struct {
    CountedHashTable table;      /* +0x0000 */
    uint8_t     array_in_place;  /* +0x0010 */
    uint8_t     unknown_0x11[3];
    uint32_t    array_count, array_most, array_block;                         /* +0x0014 */
    OwnPool     pool_16;         /* +0x0020 */
    PoolItem16  item_16[200];
    OwnPool     pool_44;         /* +0x0CB8 */
    PoolItem44  item_44[200];
    OwnPool     pool_404;        /* +0x2F30 */
    PoolItem404 item_404[10];
} ThreePools;
_Static_assert(offsetof(ThreePools, pool_44) == 0x0CB8, "ThreePools layout");
_Static_assert(offsetof(ThreePools, pool_404) == 0x2F30, "ThreePools layout");
_Static_assert(sizeof(ThreePools) == 0x3F10, "ThreePools size");

/* the pool's items follow it */
static void own_pool_start(uint32_t pool_va, uint32_t most, uint32_t each)
{
    OwnPool *pool = GUEST(OwnPool, pool_va);
    pool->used = 0;
    pool->most = most;
    pool->each = each;
    pool->block = pool_va + (uint32_t)sizeof(OwnPool);
    pool->own_block = 0;
    guest_thiscall(OWN_POOL_THREAD_VA, pool_va, 0, NULL);
}

static uint32_t three_pools_construct(uint32_t self)
{
    ThreePools *o = GUEST(ThreePools, self);
    const uint32_t pairs = THREE_POOLS_PAIRS, bytes = THREE_POOLS_POINTERS * (uint32_t)sizeof(uint32_t);

    guest_thiscall(SLOT_TABLE_MAKE_ROOM_VA, self, 1, &pairs);
    o->array_in_place = 0;
    o->array_count = 0;
    o->array_most = THREE_POOLS_POINTERS;
    o->array_block = guest_thiscall(POINTERS_ALLOCATE_VA, 0, 1, &bytes);
    own_pool_start(self + (uint32_t)offsetof(ThreePools, pool_16), 200, sizeof(PoolItem16));
    own_pool_start(self + (uint32_t)offsetof(ThreePools, pool_44), 200, sizeof(PoolItem44));
    own_pool_start(self + (uint32_t)offsetof(ThreePools, pool_404), 10, sizeof(PoolItem404));
    guest_thiscall(TABLE_FILL_FROM_RESOURCE_VA, self, 0, NULL);
    return self;
}

/* thiscall, no arguments; plain ret; two saved registers; the object */
void hash_glue_three_pools_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = three_pools_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the object, as large as its one caller allocates it, and the three blocks: what the filling adds goes into
 * the table's blocks and the first pool (the resource manager's find writes nothing) */
int hash_writes_three_pools_construct(GuestRange *out, int max)
{
    uint32_t bytes[3] = { 0, 0, THREE_POOLS_POINTERS * (uint32_t)sizeof(uint32_t) }, made[3];
    table_block_sizes(bytes, THREE_POOLS_PLACES);
    return memory_alloc_run_writes(out, max, add_write_range(out, max, 0, g_ecx, sizeof(ThreePools)), bytes, 3, made);
}

/* 0x000A6FD0, 0x000A7010: make a reference to an object: where it is now, its radius and its id.
 * The second is given the position instead of asking for it. */
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t id; } TargetIdVtable;              /* +0x44: () -> the object's id */
_Static_assert(offsetof(TargetIdVtable, id) == 0x44, "TargetIdVtable layout");

static void target_ref_set_at(uint32_t ref, uint32_t object, uint32_t place_va)
{
    TargetRef *r = GUEST(TargetRef, ref);
    const TargetPlace *place = GUEST(const TargetPlace, place_va);
    r->x = place->x;
    r->y = place->y;
    r->z = place->z;
    guest_thiscall(target_place_vtable(object)->radius, object, 0, NULL);
    r->radius = (float)guest_pop_st0();
    r->id = guest_thiscall(GUEST(const TargetIdVtable, GUEST_U32(object))->id, object, 0, NULL);
}

static void target_ref_set(uint32_t ref, uint32_t object)
{
    target_ref_set_at(ref, object, guest_thiscall(target_place_vtable(object)->position, object, 0, NULL));
}

/* thiscall (object), ret 4, two saved registers; the result is the reference */
void hash_glue_target_ref_set(void)
{
    const uint32_t entry = g_esp, ref = g_ecx, object = guest_arg(0);
    g_esp = entry - 8u;
    target_ref_set(ref, object);
    g_esp = entry;
    g_eax = ref;
    guest_return(4);
}

/* thiscall (object, position), ret 8, two saved registers; the result is the reference */
void hash_glue_target_ref_set_at(void)
{
    const uint32_t entry = g_esp, ref = g_ecx, object = guest_arg(0), place = guest_arg(1);
    g_esp = entry - 8u;
    target_ref_set_at(ref, object, place);
    g_esp = entry;
    g_eax = ref;
    guest_return(8);
}

/* the reference; the object's methods in these slots are getters */
int hash_writes_target_ref_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(TargetRef));
}

/* 0x00095640: hash_find (0x0010E290) in a table whose keys are addresses: the search starts at the place
 * the key gives without its low four bits, which are always 0 in a heap block's address. */
enum { ADDRESS_KEY_SHIFT = 4 };

static uint32_t hash_find_address(const HashTable *table, uint32_t key)
{
    const uint32_t mask = (uint32_t)table->mask;
    uint32_t slot = (key >> ADDRESS_KEY_SHIFT) & mask;
    for (int32_t probes = 0; probes <= table->mask; probes++) {
        const uint32_t state = GUEST(const uint32_t, table->states)[slot];
        if (state == SLOT_NEVER_USED)
            break;
        if (state == SLOT_IN_USE && GUEST(const HashEntry, table->entries)[slot].key == key)
            return table->entries + slot * (uint32_t)sizeof(HashEntry);
        slot = (slot + 1) & mask;
    }
    return HASH_NOT_FOUND;
}

/* thiscall (result place, pointer to the key), ret 8; eax = the result place. hash_find_writes. */
void hash_glue_find_address(void)
{
    const uint32_t result = guest_arg(0);
    GUEST_U32(result) = hash_find_address(GUEST(const HashTable, g_ecx), GUEST_U32(guest_arg(1)));
    g_eax = result;
    guest_return(8);
}

/* 0x000A74D0: offer an object to the place that keeps the nearest one of the current sort: it is taken when nothing is
 * there yet or it is nearer to the place's point than what is. Not the owner itself, nor what cannot be damaged. */
#define TARGET_REF_SET_AT_VA   0x000A7010u   /* thiscall (object, position) -> the reference */
#define TARGET_REF_CLEAR_VA    0x000A6F70u   /* thiscall () -> the reference */
#define NEAREST_REF_COPY_VA    0x000A7050u   /* thiscall (from) */
#define NEAREST_AS_TYPE_VA     0x001115C0u   /* ecx = object; -> it, or 0 */
#define NEAREST_DISTANCE_SQ_VA 0x000D4F40u   /* ecx, edx = points -> float */
typedef struct {
    TargetRef   ref;             /* +0x00 */
    TargetPlace place;           /* +0x14 */
    TargetPlace facing;          /* +0x20  what the offer's last argument gives */
    TargetPlace point;           /* +0x2C  distances are taken from here */
    uint8_t     unknown_0x38[0x0C];
    float       distance_sq;     /* +0x44 */
    uint32_t    taken;           /* +0x48  how many times one was taken */
} NearestTarget;
typedef struct {
    uint8_t       unknown_0x00[0x18];
    uint32_t      owner;         /* +0x18 */
    uint8_t       unknown_0x1C[0x20];
    NearestTarget nearest[3];    /* +0x3C */
    uint32_t      sort;          /* +0x120  which: 1, 2, or the first for all others */
} NearestTargets;
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t damaged, unknown_0x14, reference; } OfferedVtable;     /* +0x10, +0x18 */
_Static_assert(sizeof(TargetPlace) == 12 && offsetof(NearestTarget, distance_sq) == 0x44, "NearestTarget layout");
_Static_assert(sizeof(NearestTarget) == 0x4C, "NearestTarget size");
_Static_assert(offsetof(NearestTargets, nearest) == 0x3C && offsetof(NearestTargets, sort) == 0x120, "NearestTargets layout");
_Static_assert(offsetof(OfferedVtable, reference) == 0x18, "OfferedVtable layout");

static uint32_t nearest_target_current(uint32_t targets_va)
{
    const uint32_t sort = GUEST(const NearestTargets, targets_va)->sort, i = sort == 1 || sort == 2 ? sort : 0;
    return targets_va + (uint32_t)(offsetof(NearestTargets, nearest) + i * sizeof(NearestTarget));
}

/* `ref_va`: room for a reference */
static void nearest_target_offer(uint32_t targets_va, uint32_t object, uint32_t place_va, uint32_t facing_va, uint32_t ref_va)
{
    if (object == GUEST(const NearestTargets, targets_va)->owner)
        return;
    const uint32_t nearest_va = nearest_target_current(targets_va);
    NearestTarget *nearest = GUEST(NearestTarget, nearest_va);
    const uint32_t damaged = guest_thiscall(GUEST(const OfferedVtable, GUEST_U32(object))->damaged, object, 0, NULL);
    if (damaged && !guest_thiscall(NEAREST_AS_TYPE_VA, damaged, 0, NULL))
        return;
    guest_call(NEAREST_DISTANCE_SQ_VA, nearest_va + (uint32_t)offsetof(NearestTarget, point), place_va, 0, NULL);
    const double distance_sq = guest_pop_st0();
    if (nearest->taken && !(distance_sq < nearest->distance_sq))
        return;
    nearest->distance_sq = (float)distance_sq;
    nearest->taken++;
    nearest->place = *GUEST(const TargetPlace, place_va);
    nearest->facing = *GUEST(const TargetPlace, facing_va);

    const uint32_t whose = guest_thiscall(GUEST(const OfferedVtable, GUEST_U32(object))->reference, object, 0, NULL);
    const uint32_t at[2] = { whose, nearest_va + (uint32_t)offsetof(NearestTarget, place) };
    const uint32_t made = whose ? guest_thiscall(TARGET_REF_SET_AT_VA, ref_va, 2, at)
                                : guest_thiscall(TARGET_REF_CLEAR_VA, ref_va, 0, NULL);
    guest_thiscall(NEAREST_REF_COPY_VA, nearest_va, 1, &made);
}

/* thiscall (object, its place, a direction), ret 0xC; the reference is the 0x14 bytes of locals, above four saved
 * registers; no caller reads a result */
void hash_glue_nearest_target_offer(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0), place = guest_arg(1), facing = guest_arg(2);
    g_esp = entry - 0x24u;
    nearest_target_offer(g_ecx, object, place, facing, entry - (uint32_t)sizeof(TargetRef));
    g_esp = entry;
    guest_return(12);
}

/* the current place; the object's methods in these slots are getters */
int hash_writes_nearest_target_offer(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, nearest_target_current(g_ecx), sizeof(NearestTarget));
}


/* ---- tables that go away, and the list of objects with a table beside it */

#define COUNTED_TABLE_DESTROY_VA 0x000FC870u  /* thiscall (): release every slot in use, free both arrays */

/* 0x00113960: destroy the table inside an object (CountedTableOwner). */
static void counted_table_owner_destroy_table(uint32_t self)
{
    guest_thiscall(COUNTED_TABLE_DESTROY_VA, self + (uint32_t)offsetof(CountedTableOwner, table), 0, NULL);
}

void hash_glue_counted_table_owner_destroy_table(void)   /* thiscall, no arguments; its caller uses no result */
{
    counted_table_owner_destroy_table(g_ecx);
    guest_return(0);
}

/* the count in use, the slots' states, and what freeing the two arrays changes in the heap */
int hash_writes_counted_table_owner_destroy_table(GuestRange *out, int max)
{
    const CountedHashTable *t = &GUEST(const CountedTableOwner, g_ecx)->table;
    const uint32_t table_va = g_ecx + (uint32_t)offsetof(CountedTableOwner, table);
    int n = add_write_range(out, max, 0, table_va + (uint32_t)offsetof(CountedHashTable, used), sizeof t->used);
    if (t->mask >= 0)
        n = add_write_range(out, max, n, t->states, (uint32_t)sizeof(uint32_t) * ((uint32_t)t->mask + 1u));
    return n < 0 ? -1 : memory_free_two_writes(out, max, n, t->entries, t->states);
}

/* 0x00119AC0: delete every object a table holds, and release its slot. The table's arrays stay. */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t delete_self; } HeldObjectVtable;    /* +0x24: (1) */
_Static_assert(offsetof(HeldObjectVtable, delete_self) == 0x24, "HeldObjectVtable layout");

static void counted_table_delete_objects(uint32_t table_va)
{
    static const uint32_t k_free_too = 1;
    const CountedHashTable *t = GUEST(const CountedHashTable, table_va);
    for (int32_t slot = 0; slot <= t->mask; slot++) {
        const uint32_t index = (uint32_t)slot;
        if (GUEST(const uint32_t, t->states)[slot] != SLOT_IN_USE)
            continue;
        const uint32_t object = GUEST(const HashEntry, t->entries)[slot].value;
        if (object)
            guest_thiscall(GUEST(const HeldObjectVtable, GUEST_U32(object))->delete_self, object, 1, &k_free_too);
        guest_thiscall(SLOT_TABLE_RELEASE_VA, table_va, 1, &index);
    }
}

/* thiscall, no arguments; two saved registers; its caller, a destructor, uses no result */
void hash_glue_counted_table_delete_objects(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    counted_table_delete_objects(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* What a held object's destructor changes is its own business, not known here: checked by trace. */

/* The list at 0x00286778: objects in an array of a fixed size, and the same ones in a table by the key
 * each answers for itself. */
#define WORD_ARRAY_ERASE_VA  0x00111BD0u     /* thiscall (first, last) */
#define WORD_ARRAY_APPEND_VA 0x00110360u     /* thiscall (where its address goes, the word) */
#define COUNTED_TABLE_FIND_VA   0x0010E290u  /* thiscall (where the entry goes, address of the key) */
#define COUNTED_TABLE_INSERT_VA 0x00110270u  /* thiscall (where the entry goes, address of the key, value) */
typedef struct {
    uint32_t         unknown_0x00;
    uint32_t         count;      /* +0x04 */
    uint32_t         capacity;   /* +0x08 */
    uint32_t         objects;    /* +0x0C  guest pointers */
    CountedHashTable by_key;     /* +0x10 */
} KeyedObjects;
_Static_assert(offsetof(KeyedObjects, objects) == 0x0C, "KeyedObjects layout");
_Static_assert(offsetof(KeyedObjects, by_key) == 0x10, "KeyedObjects layout");
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t key; } KeyedObjectVtable;           /* +0x44: () -> its key */
_Static_assert(offsetof(KeyedObjectVtable, key) == 0x44, "KeyedObjectVtable layout");

/* where the object stands in the array, or the array's end */
static uint32_t keyed_objects_place(const KeyedObjects *set, uint32_t object)
{
    uint32_t i = 0;
    while (i < set->count && GUEST(const uint32_t, set->objects)[i] != object)
        i++;
    return set->objects + i * (uint32_t)sizeof(uint32_t);
}

static uint32_t keyed_objects_end(const KeyedObjects *set) { return set->objects + set->count * (uint32_t)sizeof(uint32_t); }

static uint32_t keyed_object_key(uint32_t object)
{
    return guest_thiscall(GUEST(const KeyedObjectVtable, GUEST_U32(object))->key, object, 0, NULL);
}

/* 0x001102D0: take an object out, if it is in. `key_va` and `found_va` are room for its key and its entry.
 * The table is not asked whether it has the key (kept). */
static void keyed_objects_remove(uint32_t set_va, uint32_t object, uint32_t key_va, uint32_t found_va)
{
    KeyedObjects *set = GUEST(KeyedObjects, set_va);
    const uint32_t table = set_va + (uint32_t)offsetof(KeyedObjects, by_key), place = keyed_objects_place(set, object);
    if (place == keyed_objects_end(set))
        return;
    const uint32_t run[2] = { place, place + (uint32_t)sizeof(uint32_t) }, find[2] = { found_va, key_va };
    guest_thiscall(WORD_ARRAY_ERASE_VA, set_va, 2, run);
    GUEST_U32(key_va) = keyed_object_key(object);
    guest_thiscall(COUNTED_TABLE_FIND_VA, table, 2, find);
    const uint32_t slot = (uint32_t)((int32_t)(GUEST_U32(found_va) - set->by_key.entries) >> 3);
    guest_thiscall(SLOT_TABLE_RELEASE_VA, table, 1, &slot);
}

/* 0x00110430: put an object in, unless it is in or the array is full. `word_va` is room for a word (the
 * array's answer, then the key) and `entry_va` for the table's. */
static void keyed_objects_add(uint32_t set_va, uint32_t object, uint32_t word_va, uint32_t entry_va)
{
    KeyedObjects *set = GUEST(KeyedObjects, set_va);
    if (set->count == set->capacity || keyed_objects_place(set, object) != keyed_objects_end(set))
        return;
    const uint32_t append[2] = { word_va, object }, insert[3] = { entry_va, word_va, object };
    guest_thiscall(WORD_ARRAY_APPEND_VA, set_va, 2, append);
    GUEST_U32(word_va) = keyed_object_key(object);
    guest_thiscall(COUNTED_TABLE_INSERT_VA, set_va + (uint32_t)offsetof(KeyedObjects, by_key), 3, insert);
}

/* thiscall, (object); ret 4; one local and two saved registers; the key goes into the argument's own
 * slot; no result */
void hash_glue_keyed_objects_remove(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0);
    g_esp = entry - 12u;
    keyed_objects_remove(g_ecx, object, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

void hash_glue_keyed_objects_add(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0);
    g_esp = entry - 12u;
    keyed_objects_add(g_ecx, object, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* The key methods of the classes there are: all three only read. */
static bool keyed_object_key_only_reads(uint32_t object)
{
    const uint32_t method = GUEST(const KeyedObjectVtable, GUEST_U32(object))->key;
    return method == 0x00012040u || method == 0x00181320u || method == 0x00043600u;
}

static int keyed_objects_table_ranges(GuestRange *out, int max, int n, const CountedHashTable *t)
{
    return add_write_range(out, max, n, t->states, (uint32_t)sizeof(uint32_t) * ((uint32_t)t->mask + 1u));
}

/* the count and the table's count, the objects that move down, the argument slot and the slots' states */
int hash_writes_keyed_objects_remove(GuestRange *out, int max)
{
    const KeyedObjects *set = GUEST(const KeyedObjects, g_ecx);
    const uint32_t object = guest_arg(0), place = keyed_objects_place(set, object), end = keyed_objects_end(set);
    if (place == end)
        return 0;
    if (!keyed_object_key_only_reads(object))
        return -1;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(KeyedObjects));
    n = add_write_range(out, max, n, place, end - place);
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    return keyed_objects_table_ranges(out, max, n, &set->by_key);
}

/* the counts, the new place in the array, the argument slot, and the table: its states and entries */
int hash_writes_keyed_objects_add(GuestRange *out, int max)
{
    const KeyedObjects *set = GUEST(const KeyedObjects, g_ecx);
    const uint32_t object = guest_arg(0), end = keyed_objects_end(set);
    if (set->count == set->capacity || keyed_objects_place(set, object) != end)
        return 0;
    if (!keyed_object_key_only_reads(object))
        return -1;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(KeyedObjects));
    n = add_write_range(out, max, n, end, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    n = keyed_objects_table_ranges(out, max, n, &set->by_key);
    return add_write_range(out, max, n, set->by_key.entries,
                           (uint32_t)sizeof(HashEntry) * ((uint32_t)set->by_key.mask + 1u));
}

/* 0x000A77F0 (from 0x000A0120): may the thing be seen from the place the second of the nearest-target keepers measures from?
 * The ray goes to the thing's place; whatever it hits is offered to that keeper, and unless that leaves something other than
 * the thing there, it is seen. So is a thing right at the place. */
#define SIGHT_VEC3_SUB_VA        0x000D4820u /* ecx = out, edx = a; (b): out = a - b */
#define SIGHT_VEC3_LENGTH_VA     0x000D4E40u /* ecx -> float */
#define SIGHT_VEC3_SCALE_VA      0x000D4A10u /* ecx = out, edx = in; (float) */
#define SIGHT_SET_DIRECTION_VA   0x0009D4B0u /* thiscall (direction): set_point_scaled */
#define SIGHT_SET_LENGTH_VA      0x00016950u /* thiscall (length): rescale_point */
#define SIGHT_CAST_VA            0x001242E0u /* thiscall (hit out) -> hit anything? not readable yet */
#define SIGHT_OFFER_VA           0x000A74D0u /* nearest_target_offer (above) */
#define SIGHT_REF_RESOLVE_VA     0x000A6F60u /* thiscall () -> the object, or 0 */
#define SIGHT_CLOSE_VA           0x00230174u
#define SIGHT_ONE_VA             0x00225C28u /* 1.0f */
enum { SORT_IN_SIGHT = 1 };
typedef struct {
    uint8_t     unknown_0x00[0x14];
    uint32_t    ray;             /* +0x14 */
    uint8_t     unknown_0x18[0x1C];
    uint32_t    filter;          /* +0x34  what the ray goes through, passed on */
    uint8_t     unknown_0x38[4];
    NearestTarget nearest[3];    /* +0x3C */
    uint32_t    sort;            /* +0x120 */
} SightTargets;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t set_position; uint8_t unknown_0x1C[0x44]; uint32_t set_filter; } SightRayVtable;
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t place; uint8_t unknown_0x20[0x28]; uint32_t object; } SeenVtable;
typedef struct {                 /* a cast's result, in the original's locals */
    TargetPlace place, normal;   /* +0x00 */
    float       fraction;        /* +0x18 */
    uint32_t    ray, thing;      /* +0x1C  whose ray; what was hit */
    uint16_t    field_0x24, unknown_0x26;
    uint32_t    field_0x28[4];
} SightHit;
_Static_assert(offsetof(SightTargets, ray) == 0x14 && offsetof(SightTargets, filter) == 0x34, "SightTargets layout");
_Static_assert(offsetof(SightTargets, nearest) == 0x3C && offsetof(SightTargets, sort) == 0x120, "SightTargets layout");
_Static_assert(offsetof(SightRayVtable, set_filter) == 0x60 && offsetof(SeenVtable, object) == 0x48, "sight vtables");
_Static_assert(offsetof(NearestTarget, unknown_0x38) == 0x38, "NearestTarget: the direction");
_Static_assert(offsetof(SightHit, thing) == 0x20 && sizeof(SightHit) == 0x38, "SightHit layout");

static bool sight_ray_hits(const SightTargets *targets, uint32_t from_va, uint32_t direction_va, float distance, uint32_t hit_va)
{
    const uint32_t ray = targets->ray;
    const union { float f; uint32_t bits; } length = { distance };
    guest_thiscall(GUEST(const SightRayVtable, GUEST_U32(ray))->set_filter, ray, 1, &targets->filter);
    guest_thiscall(GUEST(const SightRayVtable, GUEST_U32(ray))->set_position, ray, 1, &from_va);
    guest_thiscall(SIGHT_SET_DIRECTION_VA, ray, 1, &direction_va);
    guest_thiscall(SIGHT_SET_LENGTH_VA, ray, 1, &length.bits);
    SightHit *hit = GUEST(SightHit, hit_va);
    hit->fraction = 0.0f;
    hit->ray = 0;
    hit->thing = 0;
    hit->field_0x24 = 0;
    memset(hit->field_0x28, 0, sizeof hit->field_0x28);
    return (guest_thiscall(SIGHT_CAST_VA, ray, 1, &hit_va) & 0xFFu) != 0;
}

static bool target_in_sight(uint32_t targets_va, uint32_t thing, uint32_t hit_va)
{
    SightTargets *targets = GUEST(SightTargets, targets_va);
    const uint32_t keeper_va = targets_va + (uint32_t)(offsetof(SightTargets, nearest) + SORT_IN_SIGHT * sizeof(NearestTarget));
    NearestTarget *keeper = GUEST(NearestTarget, keeper_va);
    const uint32_t from_va = targets_va + (uint32_t)(offsetof(SightTargets, nearest) + offsetof(NearestTarget, point));
    const uint32_t point_va = keeper_va + (uint32_t)offsetof(NearestTarget, point);
    const uint32_t direction_va = keeper_va + (uint32_t)offsetof(NearestTarget, unknown_0x38);
    keeper->point = targets->nearest[0].point;
    const uint32_t place = guest_thiscall(GUEST(const SeenVtable, GUEST_U32(thing))->place, thing, 0, NULL);
    guest_call(SIGHT_VEC3_SUB_VA, direction_va, place, 1, &from_va);
    guest_thiscall(SIGHT_VEC3_LENGTH_VA, direction_va, 0, NULL);
    const double distance = guest_pop_st0();
    if (distance < *GUEST(const float, SIGHT_CLOSE_VA))
        return true;
    const union { float f; uint32_t bits; } unit = { (float)x87_div(*GUEST(const float, SIGHT_ONE_VA), (float)distance) };
    guest_call(SIGHT_VEC3_SCALE_VA, direction_va, direction_va, 1, &unit.bits);
    keeper->taken = 0;
    targets->sort = SORT_IN_SIGHT;
    if (sight_ray_hits(targets, point_va, direction_va, (float)distance, hit_va)) {
        const uint32_t hit_thing = GUEST(const SightHit, hit_va)->thing;
        const uint32_t offer[3] = { guest_thiscall(GUEST(const SeenVtable, GUEST_U32(hit_thing))->object, hit_thing, 0, NULL),
                                    hit_va, hit_va + (uint32_t)offsetof(SightHit, normal) };
        guest_thiscall(SIGHT_OFFER_VA, targets_va, 3, offer);
    }
    const bool seen = !keeper->taken || guest_thiscall(SIGHT_REF_RESOLVE_VA, keeper_va, 0, NULL) == thing;
    targets->sort = 0;
    return seen;
}

/* thiscall (thing); ret 4; al is the result; 0x3C bytes of locals, the hit last, and four saved registers. The ray's own
 * routines keep what they hit: hash_writes_decline. */
void hash_glue_target_in_sight(void)
{
    const uint32_t entry = g_esp, thing = guest_arg(0);
    g_esp = entry - 0x4Cu;
    const bool seen = target_in_sight(g_ecx, thing, entry - (uint32_t)sizeof(SightHit));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (seen ? 1u : 0u);
    guest_return(4);
}

/* 0x0009D710 (from the message handler 0x0009ECF0): work out where a body aims. First what is looked at: a ray from the
 * camera along the look. Then from where and which way to shoot: at the target that is forced, or as the body faces, or by the
 * general rule (0x0009FDC0), or, for an ability that asks for it, at what the holder is after. Both the place aimed at and
 * the place aimed from ease towards what comes out, and the holder's ray is pointed. */
#define AIM_LOOK_VA            0x0009D620u   /* thiscall (direction out): tilted_look_direction */
#define AIM_SOLVE_VA           0x0009FDC0u   /* thiscall (direction and start out, yaw, 0); not readable yet */
#define AIM_YAW_VA             0x00081800u   /* thiscall () -> float */
#define AIM_PITCH_VA           0x00081820u
#define AIM_AS_IT_FACES_VA     0x00081A50u   /* thiscall () -> al: is_of_kind_00679937 */
#define AIM_ON_FOOT_VA         0x00082550u   /* thiscall () -> al: fields_30_34_equal */
#define AIM_NOT_FLAGGED_VA     0x0008C190u   /* thiscall () -> al: type_flag_bit_clear */
#define AIM_HOLDER_REF_VA      0x000A7490u   /* thiscall (out) -> out: target_holder_ref */
#define AIM_HOLDER_POINT_VA    0x000A7460u   /* thiscall (out) -> al: whether it has one */
#define AIM_REF_COPY_VA        0x000A7050u   /* thiscall (from): all 20 bytes */
#define AIM_REF_PLACE_VA       0x000A7080u   /* thiscall (from): the place only */
#define AIM_REF_LIVE_VA        0x000A6F50u   /* thiscall () -> al */
#define AIM_REF_REFRESH_VA     0x000A70A0u   /* thiscall () -> its place, as it is now */
#define AIM_RAY_VA             0x000A7790u   /* thiscall (start, direction, place): ray_aim */
#define AIM_EASE_VA            0x0005BC30u   /* thiscall (target, rate times seconds): blend_toward */
#define AIM_CLOCK_USER_VA      0x000C7E80u   /* thiscall (seconds): does nothing */
#define AIM_VEC3_ADD_VA        0x000D4770u   /* ecx = out, edx = a; (b) */
#define AIM_VEC3_ADD_SCALED_VA 0x000D4B10u   /* ecx = in place, edx = b; (scale) */
#define AIM_VEC3_NORMALIZE_VA  0x000D5010u
#define AIM_SIN_VA             0x000D44D0u
#define AIM_COS_VA             0x000D4420u
#define AIM_CLOCK_PTR_VA       0x00286768u
#define AIM_EASE_RATE_VA       0x0024A658u   /* 6.0f */
#define AIM_EASE_LEAST_VA      0x0022F774u
#define AIM_ZERO_PLACE_VA      0x00250A30u
#define AIM_HALF_VA            0x00225C3Cu
#define KIND_OF_CREATURE       0x6E347C52u
enum { NOTHING_HIT = -1, NODE_KEEPS_FROM = 2 };
typedef struct { uint32_t word[3]; } PlaceBits;                                            /* a place, moved as it is */
typedef struct { PlaceBits place; uint32_t radius, id; } AimRef;                           /* TargetRef */
typedef struct { float value, weight, scale; } AimEased;
typedef struct { uint8_t unknown_0x00[0x20]; PlaceBits place; uint8_t flags, unknown_0x2D[0x33]; PlaceBits forward; } AimNode;
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t node; } AimNodeHolder;               /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t placed[1]; uint8_t unknown_0x1C[0x118]; uint32_t node_holder; } AimBody;
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t body, unknown_0x34, carrier; } AimLink;
typedef struct {
    uint8_t  unknown_0x00[0xC0];
    uint8_t  from_camera;        /* +0xC0 */
    uint8_t  unknown_0xC1[0x47];
    uint32_t reach;              /* +0x108  float */
    float    range;              /* +0x10C */
} AimAbilityKind;
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x0C]; uint32_t kind; uint8_t unknown_0x14[0x20]; uint8_t own_reach; } AimAbility;
typedef struct { uint8_t unknown_0x00[0x40]; PlaceBits start; uint32_t start_w; uint8_t unknown_0x50[0x71]; uint8_t takes_all; } AimLookRay;
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t ray; uint8_t unknown_0x14[0x18]; uint32_t lead; } AimHolder;   /* lead: float */
typedef struct {
    uint8_t   unknown_0x00[0x38];
    uint32_t  link;              /* +0x38  AimLink * */
    uint32_t  body;              /* +0x3C  AimBody * */
    uint32_t  holder;            /* +0x40  AimHolder * */
    uint32_t  look_ray;          /* +0x44  AimLookRay * */
    uint8_t   looks_at_thing;    /* +0x48 */
    uint8_t   unknown_0x49[0x0F];
    uint32_t  ability;           /* +0x58  AimAbility *, or 0 */
    PlaceBits aim;               /* +0x5C */
    PlaceBits from;              /* +0x68 */
    uint8_t   unknown_0x74[8];
    PlaceBits aim_kept;          /* +0x7C */
    AimEased  aim_eased[3];      /* +0x88 */
    uint8_t   unknown_0xAC[0x0C];
    AimEased  from_eased[3];     /* +0xB8 */
    uint8_t   unknown_0xDC[0x2C];
    AimRef    forced;            /* +0x108 */
    AimRef    from_ref;          /* +0x11C */
    AimRef    aimed;             /* +0x130 */
    AimRef    looked_at;         /* +0x144 */
    uint32_t  clock_user[1];     /* +0x158 */
} AimingPart;
_Static_assert(offsetof(AimNode, flags) == 0x2C && offsetof(AimNode, forward) == 0x60, "AimNode layout");
_Static_assert(offsetof(AimBody, node_holder) == 0x134 && offsetof(AimLink, carrier) == 0x38, "AimBody layout");
_Static_assert(offsetof(AimAbilityKind, reach) == 0x108 && offsetof(AimAbility, own_reach) == 0x34, "AimAbility layout");
_Static_assert(offsetof(AimLookRay, takes_all) == 0xC1 && offsetof(AimHolder, lead) == 0x2C, "AimHolder layout");
_Static_assert(offsetof(AimingPart, ability) == 0x58 && offsetof(AimingPart, aim_eased) == 0x88, "AimingPart layout");
_Static_assert(offsetof(AimingPart, from_eased) == 0xB8 && offsetof(AimingPart, forced) == 0x108, "AimingPart layout");
_Static_assert(offsetof(AimingPart, looked_at) == 0x144 && offsetof(AimingPart, clock_user) == 0x158, "AimingPart layout");
/* The virtual functions used here, of a thing hit, of what it is, of the body, of its place, of a carrier, of an ability. */
typedef struct {
    uint32_t place;              /* +0x00  () -> place: of the part of a body at +0x18 */
    uint8_t  unknown_0x04[0x0C];
    uint32_t damaged;            /* +0x10  () -> what can be damaged, or 0 */
    uint32_t unknown_0x14;
    uint32_t reference;          /* +0x18  () */
    uint32_t is_of_kind;         /* +0x1C  (kind) -> al */
    uint8_t  unknown_0x20[0x24];
    uint32_t id;                 /* +0x44  () */
    uint32_t object;             /* +0x48  () */
    uint8_t  unknown_0x4C[0x1C];
    uint32_t carried_place;      /* +0x68  (out) -> place */
    uint8_t  unknown_0x6C[8];
    uint32_t aims_at_holders;    /* +0x74  () -> al */
    uint8_t  unknown_0x78[0xC4];
    uint32_t muzzle;             /* +0x13C  (out) */
} AimVtable;
_Static_assert(offsetof(AimVtable, id) == 0x44 && offsetof(AimVtable, carried_place) == 0x68, "AimVtable layout");
_Static_assert(offsetof(AimVtable, aims_at_holders) == 0x74 && offsetof(AimVtable, muzzle) == 0x13C, "AimVtable layout");
typedef struct {                 /* the original's locals from its frame's bottom on */
    uint8_t   registers[0x14];
    PlaceBits direction;         /* +0x14  these two are also filled by 0x0009FDC0 as one */
    PlaceBits start;             /* +0x20 */
    union { PlaceBits place; AimRef ref; };          /* +0x2C */
    PlaceBits look_start, look;  /* +0x40, +0x4C */
    SightHit  hit;               /* +0x58 */
    PlaceBits holder_point;      /* +0x90 */
} AimFrame;
_Static_assert(offsetof(AimFrame, place) == 0x2C && offsetof(AimFrame, look) == 0x4C, "AimFrame layout");
_Static_assert(offsetof(AimFrame, hit) == 0x58 && sizeof(AimFrame) == 0x9C, "AimFrame layout");
#define AIM_LOCAL(frame_va, name) ((frame_va) + (uint32_t)offsetof(AimFrame, name))
#define AIM_PART(self, name)      ((self) + (uint32_t)offsetof(AimingPart, name))

static const AimVtable *aim_vtable(uint32_t object) { return GUEST(const AimVtable, GUEST_U32(object)); }
static bool aim_asks(uint32_t va, uint32_t object) { return (guest_thiscall(va, object, 0, NULL) & 0xFFu) != 0; }
static uint32_t aim_bits(float f) { const union { float f; uint32_t bits; } u = { f }; return u.bits; }
static float aim_angle(uint32_t va, uint32_t body) { guest_thiscall(va, body, 0, NULL); return (float)guest_pop_st0(); }

static float aim_of_angle(uint32_t va, float angle)
{
    const uint32_t bits = aim_bits(angle);
    guest_call(va, 0, 0, 1, &bits);
    return (float)guest_pop_st0();
}

static void aim_add_scaled(uint32_t place_va, uint32_t by_va, float scale)
{
    const uint32_t bits = aim_bits(scale);
    guest_call(AIM_VEC3_ADD_SCALED_VA, place_va, by_va, 1, &bits);
}

static const AimNode *aim_camera(const AimingPart *part)
{
    const AimBody *body = GUEST(const AimBody, GUEST(const AimLink, part->link)->body);
    return GUEST(const AimNode, GUEST(const AimNodeHolder, body->node_holder)->node);
}

static PlaceBits aim_body_place(const AimingPart *part)
{
    const uint32_t placed = part->body + (uint32_t)offsetof(AimBody, placed);
    return *GUEST(const PlaceBits, guest_thiscall(aim_vtable(placed)->place, placed, 0, NULL));
}

/* point the look's ray from the camera and one unit along the look, and cast it */
static bool aim_look_cast(AimingPart *part, uint32_t self, uint32_t frame_va)
{
    AimFrame *frame = GUEST(AimFrame, frame_va);
    const uint32_t look_start = AIM_LOCAL(frame_va, look_start), place = AIM_LOCAL(frame_va, place);
    const uint32_t look = AIM_LOCAL(frame_va, look), hit = AIM_LOCAL(frame_va, hit);
    uint32_t reach = aim_bits(200.0f);
    if (part->ability && GUEST(const AimAbility, part->ability)->own_reach)
        reach = GUEST(const AimAbilityKind, GUEST(const AimAbility, part->ability)->kind)->reach;
    guest_thiscall(AIM_LOOK_VA, self, 1, &look);
    frame->look_start = aim_camera(part)->place;
    frame->place = frame->look;
    guest_call(AIM_VEC3_ADD_VA, look_start, look_start, 1, &place);
    AimLookRay *ray = GUEST(AimLookRay, part->look_ray);
    ray->start = frame->look_start;
    ray->start_w = 0;
    guest_thiscall(SIGHT_SET_DIRECTION_VA, part->look_ray, 1, &look);
    part->looked_at.id = (uint32_t)NOTHING_HIT;
    guest_thiscall(SIGHT_SET_LENGTH_VA, part->look_ray, 1, &reach);
    frame->hit.fraction = 0.0f;
    frame->hit.ray = 0;
    frame->hit.thing = 0;
    frame->hit.field_0x24 = 0;
    memset(frame->hit.field_0x28, 0, sizeof frame->hit.field_0x28);
    return (guest_thiscall(SIGHT_CAST_VA, part->look_ray, 1, &hit) & 0xFFu) != 0;
}

/* nothing to look at: a place 20 along the look */
static void aim_look_far(AimingPart *part, uint32_t self, uint32_t frame_va)
{
    const uint32_t place = AIM_LOCAL(frame_va, place);
    GUEST(AimFrame, frame_va)->place = aim_camera(part)->place;
    aim_add_scaled(place, AIM_LOCAL(frame_va, look), 20.0f);
    guest_thiscall(AIM_REF_PLACE_VA, AIM_PART(self, looked_at), 1, &place);
    part->looks_at_thing = 0;
}

static void aim_look(AimingPart *part, uint32_t self, uint32_t frame_va)
{
    static const uint32_t k_creature = KIND_OF_CREATURE;
    const uint32_t hit = AIM_LOCAL(frame_va, hit);
    if (!aim_look_cast(part, self, frame_va)) {
        aim_look_far(part, self, frame_va);
        return;
    }
    const uint32_t thing = GUEST(const SightHit, hit)->thing, object = guest_thiscall(aim_vtable(thing)->object, thing, 0, NULL);
    const uint32_t damaged = guest_thiscall(aim_vtable(object)->damaged, object, 0, NULL);
    if (!damaged)
        return;                  /* what was looked at before stays (kept) */
    if ((guest_thiscall(aim_vtable(damaged)->is_of_kind, damaged, 1, &k_creature) & 0xFFu) && !aim_asks(AIM_NOT_FLAGGED_VA, damaged)) {
        aim_look_far(part, self, frame_va);
        return;
    }
    guest_thiscall(AIM_REF_PLACE_VA, AIM_PART(self, looked_at), 1, &hit);
    if (guest_thiscall(aim_vtable(damaged)->reference, damaged, 0, NULL)) {
        const uint32_t reference = guest_thiscall(aim_vtable(damaged)->reference, damaged, 0, NULL);
        part->looked_at.id = guest_thiscall(aim_vtable(reference)->id, reference, 0, NULL);
    }
    part->looks_at_thing = 1;
}

/* what the holder is after, to begin with */
static void aim_at_holders(const AimingPart *part, uint32_t self, uint32_t frame_va)
{
    const uint32_t ref = AIM_LOCAL(frame_va, ref), point = AIM_LOCAL(frame_va, holder_point), aimed = AIM_PART(self, aimed);
    const uint32_t from = guest_thiscall(AIM_HOLDER_REF_VA, part->holder, 1, &ref);
    guest_thiscall(AIM_REF_COPY_VA, aimed, 1, &from);
    if (guest_thiscall(AIM_HOLDER_POINT_VA, part->holder, 1, &point) & 0xFFu)
        guest_thiscall(AIM_REF_PLACE_VA, aimed, 1, &point);
}

/* where a shot starts */
static void aim_start(const AimingPart *part, uint32_t frame_va)
{
    AimFrame *frame = GUEST(AimFrame, frame_va);
    const uint32_t ability = part->ability, place = AIM_LOCAL(frame_va, place), start = AIM_LOCAL(frame_va, start);
    if (ability && GUEST(const AimAbilityKind, GUEST(const AimAbility, ability)->kind)->from_camera) {
        frame->start = aim_camera(part)->place;
    } else if (!aim_asks(AIM_ON_FOOT_VA, part->link)) {
        const uint32_t carrier = GUEST(const AimLink, part->link)->carrier;
        frame->start = *GUEST(const PlaceBits, guest_thiscall(aim_vtable(carrier)->carried_place, carrier, 1, &place));
    } else {
        guest_thiscall(aim_vtable(part->body)->muzzle, part->body, 1, &start);
    }
}

static void aim_at_forced(AimingPart *part, uint32_t self, uint32_t frame_va)
{
    const uint32_t forced = AIM_PART(self, forced), aim = AIM_PART(self, aim);
    const uint32_t start = AIM_LOCAL(frame_va, start), direction = AIM_LOCAL(frame_va, direction), ref = AIM_LOCAL(frame_va, ref);
    part->aim = *GUEST(const PlaceBits, guest_thiscall(AIM_REF_REFRESH_VA, forced, 0, NULL));
    guest_call(SIGHT_VEC3_SUB_VA, direction, aim, 1, &start);
    guest_call(AIM_VEC3_NORMALIZE_VA, direction, 0, 0, NULL);
    const uint32_t holders = guest_thiscall(AIM_HOLDER_REF_VA, part->holder, 1, &ref);
    const uint32_t after = guest_thiscall(SIGHT_REF_RESOLVE_VA, holders, 0, NULL);
    if (after == guest_thiscall(SIGHT_REF_RESOLVE_VA, forced, 0, NULL))
        guest_thiscall(AIM_HOLDER_POINT_VA, part->holder, 1, &aim);
}

/* straight ahead, half the ability's range or 10 */
static void aim_as_it_faces(AimingPart *part, uint32_t self, uint32_t frame_va)
{
    static const uint32_t k_zero_place = AIM_ZERO_PLACE_VA;
    const uint32_t direction = AIM_LOCAL(frame_va, direction);
    guest_thiscall(AIM_REF_PLACE_VA, AIM_PART(self, aimed), 1, &k_zero_place);
    const float yaw = aim_angle(AIM_YAW_VA, part->body), pitch = aim_angle(AIM_PITCH_VA, part->body);
    const float up = aim_of_angle(AIM_SIN_VA, pitch), side = aim_of_angle(AIM_SIN_VA, yaw), ahead = aim_of_angle(AIM_COS_VA, yaw);
    GUEST(AimFrame, frame_va)->direction = (PlaceBits){ { aim_bits(ahead), aim_bits(side), aim_bits(up) } };
    guest_call(AIM_VEC3_NORMALIZE_VA, direction, 0, 0, NULL);
    part->aim = aim_body_place(part);
    float distance = 10.0f;
    if (part->ability)
        distance = (float)x87_mul(GUEST(const AimAbilityKind, GUEST(const AimAbility, part->ability)->kind)->range,
                                  *GUEST(const float, AIM_HALF_VA));
    aim_add_scaled(AIM_PART(self, aim), direction, distance);
}

static void aim_by_rule(AimingPart *part, uint32_t self, uint32_t frame_va, float yaw)
{
    const uint32_t direction = AIM_LOCAL(frame_va, direction), aim = AIM_PART(self, aim);
    const uint32_t solve[3] = { direction, aim_bits(yaw), 0 };
    guest_thiscall(AIM_SOLVE_VA, self, 3, solve);
    part->aim = GUEST(const AimFrame, frame_va)->start;
    guest_call(AIM_VEC3_ADD_SCALED_VA, aim, direction, 1, &GUEST(const AimHolder, part->holder)->lead);
    guest_thiscall(AIM_HOLDER_POINT_VA, part->holder, 1, &aim);
}

static void aim_direction(AimingPart *part, uint32_t self, uint32_t frame_va, float yaw)
{
    const uint32_t ability = part->ability, aim = AIM_PART(self, aim);
    const bool at_holders = ability && aim_asks(aim_vtable(ability)->aims_at_holders, ability);
    GUEST(AimLookRay, GUEST(const AimHolder, part->holder)->ray)->takes_all = at_holders;
    if (at_holders) {
        guest_thiscall(AIM_HOLDER_POINT_VA, part->holder, 1, &aim);
        GUEST(AimFrame, frame_va)->direction = (PlaceBits){ { 0, 0, aim_bits(-1.0f) } };
    } else if (aim_asks(AIM_REF_LIVE_VA, AIM_PART(self, forced))) {
        aim_at_forced(part, self, frame_va);
    } else if (aim_asks(AIM_AS_IT_FACES_VA, part->body)) {
        aim_as_it_faces(part, self, frame_va);
    } else {
        aim_by_rule(part, self, frame_va, yaw);
    }
}

static void aim_ease(uint32_t eased_va, const PlaceBits *to, float amount)
{
    for (uint32_t i = 0; i < 3; i++) {
        const uint32_t ease[2] = { to->word[i], aim_bits(amount) };
        guest_thiscall(AIM_EASE_VA, eased_va + i * (uint32_t)sizeof(AimEased), 2, ease);
    }
}

static void aim_place_ease(AimingPart *part, uint32_t self, float seconds)
{
    const float rate = *GUEST(const float, AIM_EASE_RATE_VA);
    if (rate > *GUEST(const float, AIM_EASE_LEAST_VA)) {
        aim_ease(AIM_PART(self, aim_eased), &part->aim, (float)x87_mul(seconds, rate));
        return;
    }
    part->aim_kept = part->aim;
    for (int i = 0; i < 3; i++) {
        memcpy(&part->aim_eased[i].value, &part->aim.word[i], sizeof(float));
        part->aim_eased[i].weight = 1.0f;
    }
}

static void aim_from_update(AimingPart *part, uint32_t self)
{
    const uint32_t from_ref = AIM_PART(self, from_ref);
    if (aim_asks(AIM_REF_LIVE_VA, from_ref)) {
        part->from = *GUEST(const PlaceBits, guest_thiscall(AIM_REF_REFRESH_VA, from_ref, 0, NULL));
        return;
    }
    if (aim_asks(AIM_REF_LIVE_VA, from_ref))           /* asked twice (kept) */
        return;
    const uint32_t node = GUEST(const AimNodeHolder, GUEST(const AimBody, part->body)->node_holder)->node;
    if (GUEST(const AimNode, node)->flags & NODE_KEEPS_FROM)
        return;
    part->from = aim_body_place(part);
    aim_add_scaled(AIM_PART(self, from), node + (uint32_t)offsetof(AimNode, forward), -10.0f);
}

typedef struct { uint8_t unknown_0x00[0x10]; float seconds; } AimClock;                    /* +0x10 */

static void aim_update(uint32_t self, uint32_t frame_va)
{
    AimingPart *part = GUEST(AimingPart, self);
    const uint32_t aim = AIM_PART(self, aim);
    if (GUEST(const AimLink, part->link)->body != part->body)
        return;
    aim_look(part, self, frame_va);
    aim_at_holders(part, self, frame_va);
    const float yaw = aim_angle(AIM_YAW_VA, part->body);
    aim_start(part, frame_va);
    aim_direction(part, self, frame_va, yaw);
    guest_thiscall(AIM_REF_PLACE_VA, AIM_PART(self, aimed), 1, &aim);

    const float seconds = GUEST(const AimClock, GUEST_U32(AIM_CLOCK_PTR_VA))->seconds;
    aim_place_ease(part, self, seconds);
    aim_from_update(part, self);
    aim_ease(AIM_PART(self, from_eased), &part->from, (float)x87_mul(seconds, *GUEST(const float, AIM_EASE_RATE_VA)));
    const uint32_t seconds_bits = aim_bits(seconds);
    guest_thiscall(AIM_CLOCK_USER_VA, AIM_PART(self, clock_user), 1, &seconds_bits);
    const uint32_t point[3] = { AIM_LOCAL(frame_va, start), AIM_LOCAL(frame_va, direction), aim };
    guest_thiscall(AIM_RAY_VA, part->holder, 3, point);
}

/* thiscall; plain ret; 0x90 bytes of locals and three saved registers; no result read. The rays keep what they hit, and
 * virtual functions of the ability and the body: hash_writes_decline. */
void hash_glue_aim_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - (uint32_t)sizeof(AimFrame);
    aim_update(g_ecx, entry - (uint32_t)sizeof(AimFrame));
    g_esp = entry;
    guest_return(0);
}
