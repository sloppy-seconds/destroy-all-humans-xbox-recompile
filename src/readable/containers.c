/*
 * The title's small container types, as their methods use them.
 *
 * ValueList: a circular doubly linked list of nodes {next, prev, value}
 *   with a sentinel head, nodes taken from and returned to a free list.
 * PairArray: an array of 8-byte {key, value} entries with a count and a
 *   "last found" pointer.
 * DwordArray: a growable array of dwords; two classes embed one at
 *   different offsets.
 * SlotPool: the process-wide slot allocator behind the global at 0x0028676C.
 * Names are ours.
 */
#include "readable.h"
#include "types/slot_pool.h"
#include "types/resources.h"
#include "types/globals.h"
#include <stdbool.h>
#include <string.h>

/* ---------------------------------------------------------------- ValueList */

typedef struct ListNode {
    uint32_t next;               /* ListNode* */
    uint32_t prev;               /* ListNode* */
    uint32_t value;
} ListNode;

typedef struct {
    ListNode sentinel;           /* +0x00: next/prev; value unused */
    uint32_t count;              /* +0x0C */
    uint8_t  unknown_0x10[0x10];
    uint32_t free_list;          /* +0x20: ListNode*, linked through next */
    uint32_t live_nodes;         /* +0x24: moves with count here */
} ValueList;

typedef struct {
    ListNode node;
    uint32_t following;
} ListNodeWithFollowing;
_Static_assert(sizeof(ListNode) == 12, "ListNode size");
_Static_assert(offsetof(ListNodeWithFollowing, following) == 12, "ListNodeWithFollowing layout");

/* Initialize a node and return the word immediately following it. Keep the
 * original value/next/prev write order. */
static uint32_t list_node_init(uint32_t node_address, uint32_t value)
{
    ListNodeWithFollowing *node = GUEST(ListNodeWithFollowing, node_address);
    const uint32_t following = node_address +
        (uint32_t)offsetof(ListNodeWithFollowing, following);
    node->node.value = value;
    node->node.next = following;
    node->node.prev = 0;
    return following;
}

void containers_glue_list_node_init(void)
{
    g_eax = list_node_init(g_edx, g_ecx);
    guest_return(0);
}

int containers_writes_list_node_init(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_edx, (uint32_t)sizeof(ListNode));
}

#define LIST_OFFSET 0x10u        /* where both owning classes keep the list */

static uint32_t list_find(uint32_t head, uint32_t value)
{
    uint32_t n = GUEST(ValueList, head)->sentinel.next;
    while (n != head && GUEST(ListNode, n)->value != value)
        n = GUEST(ListNode, n)->next;
    return n;                    /* head when absent */
}

/* 0x0009E310: append `value` unless it is already in the list. The node
 * comes from the free list (an empty free list would crash, as in the
 * original). Returns the list. */
static uint32_t list_add_unique(uint32_t head, uint32_t value)
{
    ValueList *l = GUEST(ValueList, head);
    if (list_find(head, value) == head) {
        uint32_t tail = l->sentinel.prev;
        uint32_t node = l->free_list;
        ListNode *n = GUEST(ListNode, node);
        l->count++;
        l->free_list = n->next;
        n->next = head;
        n->prev = tail;
        n->value = value;
        l->sentinel.prev = node;
        GUEST(ListNode, tail)->next = node;
        l->live_nodes++;
    }
    return head;
}

/* 0x0002FB70: remove `value` if present; the node is cleared and pushed on
 * the free list. Returns the list. */
static uint32_t list_remove(uint32_t head, uint32_t value)
{
    ValueList *l = GUEST(ValueList, head);
    uint32_t node = list_find(head, value);
    if (node != head) {
        ListNode *n = GUEST(ListNode, node);
        uint32_t next = n->next, prev = n->prev;
        GUEST(ListNode, prev)->next = next;
        GUEST(ListNode, next)->prev = prev;
        n->next = 0;
        n->prev = 0;
        l->count--;
        n->next = l->free_list;
        l->free_list = node;
        l->live_nodes--;
    }
    return head;
}

void containers_glue_list_add_unique(void)
{
    g_eax = list_add_unique(g_ecx + LIST_OFFSET, guest_arg(0));
    guest_return(4);
}

void containers_glue_list_remove(void)
{
    g_eax = list_remove(g_ecx + LIST_OFFSET, guest_arg(0));
    guest_return(4);
}

int containers_writes_list_add(GuestRange *out, int max)
{
    uint32_t head = g_ecx + LIST_OFFSET;
    ValueList *l = GUEST(ValueList, head);
    int n = 0;
    if (max < 3) return 0;
    out[n].va = head; out[n].len = sizeof(ValueList); n++;
    if (l->free_list) { out[n].va = l->free_list; out[n].len = sizeof(ListNode); n++; }
    if (l->sentinel.prev) { out[n].va = l->sentinel.prev; out[n].len = 4; n++; }
    return n;
}

int containers_writes_list_remove(GuestRange *out, int max)
{
    uint32_t head = g_ecx + LIST_OFFSET;
    uint32_t node = list_find(head, guest_arg(0));
    int n = 0;
    if (max < 4) return 0;
    out[n].va = head; out[n].len = sizeof(ValueList); n++;
    if (node != head) {
        ListNode *nd = GUEST(ListNode, node);
        out[n].va = node; out[n].len = 8; n++;
        out[n].va = nd->prev; out[n].len = 4; n++;
        out[n].va = nd->next + 4; out[n].len = 4; n++;
    }
    return n;
}

/* ---------------------------------------------------------------- PairArray */

/* A {key, value} pair of dwords: the entry of several tables below. */
typedef struct { uint32_t key, value; } KeyValue;

typedef struct {
    uint32_t entries;            /* +0x00: KeyValue[count] */
    uint32_t count;              /* +0x04 */
    uint8_t  unknown_0x08[8];
    uint32_t last_found;         /* +0x10: entry pointer */
} PairArray;

/* 0x000836E0: find the entry whose key is `key`; on success remember it in
 * last_found and return true. eax is a bool in al only: the upper bytes are
 * those of the entry address (found) or of the scan index (not found). */
static uint32_t pair_array_find(PairArray *p, uint32_t key)
{
    const KeyValue *e = GUEST(KeyValue, p->entries);
    uint32_t i;
    for (i = 0; i < p->count; i++) {
        if (e[i].key == key) {
            uint32_t entry = p->entries + i * (uint32_t)sizeof(KeyValue);
            p->last_found = entry;
            return (entry & ~0xFFu) | 1u;
        }
    }
    return i & ~0xFFu;
}

void containers_glue_pair_array_find(void)
{
    g_eax = pair_array_find(GUEST(PairArray, g_ecx), guest_arg(0));
    guest_return(4);
}

int containers_writes_pair_array(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = g_ecx + 0x10; out[0].len = 4;
    return 1;
}

/* ---------------------------------------------------------------- DwordArray */

/* 0x00111BD0 (count at +4, data at +0x0C) and 0x00011C50 (count at +0,
 * data at +8): erase the elements [first, last) by moving the tail down,
 * one dword at a time, re-reading the data pointer for every element as
 * the original does. 0x00133F50 is the same with the elements stored inline
 * after the count. The counts are computed with signed shifts from byte
 * differences. Returns the new count. */
/* data_off == DATA_INLINE: the elements follow the count directly (+4). */
#define DATA_INLINE 0xFFFFFFFFu

static uint32_t array_data(uint32_t self, uint32_t data_off)
{
    return data_off == DATA_INLINE ? self + 4u : GUEST_U32(self + data_off);
}

static uint32_t dword_array_erase(uint32_t self, uint32_t count_off, uint32_t data_off,
                                  uint32_t first, uint32_t last)
{
    uint32_t data = array_data(self, data_off);
    int32_t tail = (int32_t)((GUEST_U32(self + count_off) << 2) - last + data) >> 2;
    int32_t removed = (int32_t)(last - first) >> 2;
    int32_t index = (int32_t)(first - data) >> 2;
    uint32_t dst = (uint32_t)index * 4u;
    uint32_t src = (uint32_t)(index + removed) * 4u;

    for (; tail > 0; tail--, dst += 4, src += 4) {
        uint32_t d = array_data(self, data_off);
        GUEST_U32(d + dst) = GUEST_U32(d + src);
    }
    GUEST_U32(self + count_off) -= (uint32_t)removed;
    return GUEST_U32(self + count_off);
}

static int dword_array_erase_writes(GuestRange *out, int max, uint32_t count_off, uint32_t data_off)
{
    uint32_t data = array_data(g_ecx, data_off);
    uint32_t first = guest_arg(0), last = guest_arg(1);
    int32_t tail = (int32_t)((GUEST_U32(g_ecx + count_off) << 2) - last + data) >> 2;
    uint32_t va = first, bytes = tail > 0 ? (uint32_t)tail * 4u : 0;
    int n = 0;

    out[n].va = g_ecx + count_off; out[n].len = 4; n++;
    while (bytes) {
        uint32_t len = bytes < 512 ? bytes : 512;
        if (n >= max) return -1;             /* too big to snapshot */
        out[n].va = va; out[n].len = len; n++;
        va += len; bytes -= len;
    }
    return n;
}

void containers_glue_erase_111bd0(void)
{
    g_eax = dword_array_erase(g_ecx, 4, 0x0C, guest_arg(0), guest_arg(1));
    guest_return(8);
}
void containers_glue_erase_11c50(void)
{
    g_eax = dword_array_erase(g_ecx, 0, 8, guest_arg(0), guest_arg(1));
    guest_return(8);
}
int containers_writes_erase_111bd0(GuestRange *out, int max) { return dword_array_erase_writes(out, max, 4, 0x0C); }
int containers_writes_erase_11c50(GuestRange *out, int max)  { return dword_array_erase_writes(out, max, 0, 8); }

/* ---------------------------------------------------------------- helpers */

/* Append [va, va+len) to a writes list in snapshot-sized pieces; -1 when it
 * does not fit (the harness then runs the original only). */
static int add_range(GuestRange *out, int *n, int max, uint32_t va, uint32_t len)
{
    while (len) {
        uint32_t piece = len < 512 ? len : 512;
        if (*n >= max) return -1;
        out[*n].va = va; out[*n].len = piece; (*n)++;
        va += piece; len -= piece;
    }
    return 0;
}

/* ---------------------------------------------------------------- SlotTable */

/* An open-addressing table's slot states (a power-of-two ring of dwords):
 * 2 = never used, 1 = deleted, others = in use. */
enum { SLOT_DELETED = 1, SLOT_EMPTY = 2 };

typedef struct {
    uint32_t mask;               /* +0x00: capacity - 1 */
    uint32_t unknown_0x04;
    uint32_t states;             /* +0x08: uint32_t[capacity] */
    uint32_t used;               /* +0x0C */
} SlotTable;

/* 0x000909C0: release slot `index`. If the next slot was never used, this
 * one can be "never used" too, and so can the run of deleted slots before
 * it (walking backwards, wrapping); otherwise it becomes "deleted" so
 * probe chains through it still work. eax is left = index on the first
 * path, or the index where the backward walk stopped. */
static uint32_t slot_table_release(SlotTable *t, uint32_t index)
{
    uint32_t *state = GUEST(uint32_t, t->states);
    uint32_t j;
    t->used--;
    if (state[(index + 1) & t->mask] != SLOT_EMPTY) {
        state[index] = SLOT_DELETED;
        return index;
    }
    state[index] = SLOT_EMPTY;
    j = (index - 1) & t->mask;
    while (state[j] == SLOT_DELETED) {
        state[j] = SLOT_EMPTY;
        j = (j - 1) & t->mask;
    }
    return j;
}

void containers_glue_slot_table_release(void)
{
    g_eax = slot_table_release(GUEST(SlotTable, g_ecx), guest_arg(0));
    guest_return(4);
}

int containers_writes_slot_table_at(GuestRange *out, int max, int n0, uint32_t ecx,
                                    uint32_t index)
{
    SlotTable *t = GUEST(SlotTable, ecx);
    uint32_t run = 0, start;
    int n = n0;
    if (add_range(out, &n, max, ecx + 0x0C, 4)) return -1;
    if (index > t->mask) return -1;              /* not a valid call: don't compare */
    /* the deleted run before index (all of the ring at most) */
    while (run < t->mask && GUEST_U32(t->states + 4u * ((index - run - 1) & t->mask)) == SLOT_DELETED)
        run++;
    start = (index - run) & t->mask;
    if (start <= index) {
        if (add_range(out, &n, max, t->states + 4u * start, 4u * (run + 1))) return -1;
    } else {                                     /* wraps past slot 0 */
        if (add_range(out, &n, max, t->states, 4u * (index + 1))) return -1;
        if (add_range(out, &n, max, t->states + 4u * start, 4u * (t->mask + 1 - start))) return -1;
    }
    return n;
}

int containers_writes_slot_table(GuestRange *out, int max)
{
    return containers_writes_slot_table_at(out, max, 0, g_ecx, guest_arg(0));
}

void containers_glue_erase_133f50(void)
{
    g_eax = dword_array_erase(g_ecx, 0, DATA_INLINE, guest_arg(0), guest_arg(1));
    guest_return(8);
}
int containers_writes_erase_133f50(GuestRange *out, int max) { return dword_array_erase_writes(out, max, 0, DATA_INLINE); }

/* ---------------------------------------------------------------- ProbeTable */

/* 0x0019E6E0: find `*key` in an open-addressing table of 8-byte entries
 * {key, value} that follows its mask, probing linearly from key & mask; key
 * 0 marks an empty slot. *out = the entry, or the marker 0xA00FA00F when
 * absent. Returns out. */

typedef struct {
    int32_t  mask;               /* capacity - 1 */
    KeyValue entry[];            /* +0x04 */
} ProbeTable;
_Static_assert(offsetof(ProbeTable, entry) == 4, "ProbeTable layout");

uint32_t probe_table_find(uint32_t table_va, uint32_t key)
{
    const ProbeTable *t = GUEST(ProbeTable, table_va);
    int32_t mask = t->mask;
    uint32_t i = (uint32_t)mask & key;
    int32_t probes = 0;
    if (mask < 0)
        return PROBE_NOT_FOUND;
    do {
        uint32_t k = t->entry[i].key;
        if (k == 0)
            break;
        if (k == key)
            return table_va + (uint32_t)offsetof(ProbeTable, entry) + i * (uint32_t)sizeof(KeyValue);
        i = (i + 1) & (uint32_t)mask;
        probes++;
    } while (probes <= mask);
    return PROBE_NOT_FOUND;
}

void containers_glue_probe_table_find(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = probe_table_find(g_ecx, GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

/* The explicit-slot form, so a caller whose call site pushes its own argument
 * can compose it (0x00108EA0 calls 0x000CE830 with its result in a slot of
 * its own frame). */
int probe_table_writes(GuestRange *out, int max, int n, uint32_t arg0_slot_va)
{
    return add_write_range(out, max, n, arg0_slot_va, 4u);
}

int containers_writes_arg0_dword(GuestRange *out, int max)
{
    if (max < 1) return 0;
    return probe_table_writes(out, max, 0, guest_arg(0));
}

/* 0x000CE830: the value stored under `key` in the probe table number `slot` of
 * this object; 0 when that slot has no table or the key is absent. The
 * original lets the lookup write its answer over the slot argument (kept: the
 * slot's stack cell is left holding the found entry or the not-found marker). */
typedef struct {
    uint8_t  unknown_0x00[0x3404];
    uint32_t tables[];           /* +0x3404 guest addresses of ProbeTable */
} TableHolder;
_Static_assert(offsetof(TableHolder, tables) == 0x3404, "TableHolder layout");

static uint32_t probe_table_value(const TableHolder *h, uint32_t slot, uint32_t key, uint32_t *slot_cell)
{
    uint32_t table = h->tables[slot];
    if (table == 0)
        return 0;
    *slot_cell = probe_table_find(table, key);
    if (*slot_cell == PROBE_NOT_FOUND)
        return 0;
    return GUEST(const KeyValue, *slot_cell)->value;
}

void containers_glue_probe_table_value(void)
{
    g_eax = probe_table_value(GUEST(const TableHolder, g_ecx), guest_arg(0), guest_arg(1),
                              GUEST(uint32_t, g_esp + 4u));
    guest_return(8);
}

/* 0x001361F0: the value stored under `key` in the owner's probe table (+0x20); 0 when the key
 * is absent. */
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t table;              /* +0x20  ProbeTable */
} ProbeTableOwner;
_Static_assert(offsetof(ProbeTableOwner, table) == 0x20, "ProbeTableOwner layout");

static uint32_t owner_probe_value(const ProbeTableOwner *owner, uint32_t key)
{
    uint32_t entry = probe_table_find(owner->table, key);
    return entry == PROBE_NOT_FOUND ? 0 : GUEST(const KeyValue, entry)->value;
}

/* thiscall, (key); ret 4. The original's lookup answers into a local, so no guest memory changes. */
void containers_glue_owner_probe_value(void)
{
    g_eax = owner_probe_value(GUEST(const ProbeTableOwner, g_ecx), guest_arg(0));
    guest_return(4);
}


/* 0x00107D10: does the probe table the manager keeps for this object's kind hold any entries?
 * False when the object has no +0x28 target, or the manager (the object the global holds) has
 * no table for the kind: its slot is found by the kind's key (0x000CE640, -1 when absent) and the
 * entries counted by 0x000CE870 (a count above zero is a yes). The key is 0 when the
 * object's class has no kind record. */
#define TABLE_MANAGER_GLOBAL_VA 0x002745B4u     /* holds the guest address of the TableHolder */
#define MANAGER_FIND_SLOT_VA    0x000CE640u     /* thiscall (key): the slot, or -1 */
#define MANAGER_COUNT_ENTRIES_VA 0x000CE870u    /* thiscall (slot): the entries of its table */

typedef struct { uint32_t unknown_0x00; uint32_t key; } KindRecord;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t kind_record; } ClassInfo;      /* +0x18 KindRecord * */
typedef struct {
    uint32_t class_info;         /* +0x00 */
    uint8_t  unknown_0x04[0x24];
    uint32_t target;             /* +0x28 */
} TargetedObject;
_Static_assert(offsetof(ClassInfo, kind_record) == 0x18, "ClassInfo layout");
_Static_assert(offsetof(TargetedObject, target) == 0x28, "TargetedObject layout");

static bool kind_has_table_entries(const TargetedObject *object)
{
    const ClassInfo *class_info;
    uint32_t manager = GUEST_U32(TABLE_MANAGER_GLOBAL_VA), key = 0, slot, entries;

    if (object->target == 0)
        return false;
    class_info = GUEST(const ClassInfo, object->class_info);
    if (class_info->kind_record != 0)
        key = GUEST(const KindRecord, class_info->kind_record)->key;
    slot = guest_thiscall(MANAGER_FIND_SLOT_VA, manager, 1, &key);
    if (slot == 0xFFFFFFFFu)
        return false;
    manager = GUEST_U32(TABLE_MANAGER_GLOBAL_VA);
    entries = guest_thiscall(MANAGER_COUNT_ENTRIES_VA, manager, 1, &slot);
    return (int32_t)entries > 0;
}

/* thiscall, no arguments; the caller reads al only */
void containers_glue_kind_has_table_entries(void)
{
    bool yes = kind_has_table_entries(GUEST(const TargetedObject, g_ecx));
    g_eax = (g_eax & ~0xFFu) | (yes ? 1u : 0u);
    guest_return(0);
}


/* ---------------------------------------------------------------- RecordTable */

/* 0x001A1690: find the record whose key is `*key` in an open-addressing table
 * of 16-byte records, probing linearly from key & mask. Key 0 marks an empty
 * record, so the search stops there, and key 0 itself is never found (kept).
 * *out = the address of the matching record's key field (record + 4), or the
 * marker 0xA00FA00F when absent. Returns out. A negative mask means the table
 * has no storage. The mask is the table's first word, so record 0's first word
 * is the mask, not a field of its own (kept). */
typedef struct {
    uint32_t unknown_0x00;       /* record 0 only: the table's mask (see above) */
    uint32_t key;                /* +0x04; 0 = empty */
    uint32_t unknown_0x08;
    uint32_t unknown_0x0C;
} RecordSlot;
_Static_assert(sizeof(RecordSlot) == 16 && offsetof(RecordSlot, key) == 4, "RecordSlot layout");

static uint32_t record_table_find(uint32_t table_va, uint32_t key)
{
    int32_t mask = *GUEST(int32_t, table_va);
    const RecordSlot *slots = GUEST(const RecordSlot, table_va);
    uint32_t i = key & (uint32_t)mask;
    int32_t probes = 0;
    if (mask < 0)
        return PROBE_NOT_FOUND;
    do {
        if (slots[i].key == 0)
            break;
        if (slots[i].key == key)
            return table_va + i * (uint32_t)sizeof(RecordSlot) + (uint32_t)offsetof(RecordSlot, key);
        i = (i + 1) & (uint32_t)mask;
        probes++;
    } while (probes <= mask);
    return PROBE_NOT_FOUND;
}

void containers_glue_record_table_find(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = record_table_find(g_ecx, GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

/* The tables of keyed spans: the record found for a key holds, after its key,
 * two 16-bit values whose difference is the span (second - first), as a signed
 * number. The table is at +0x10 of an object that the owner keeps at +4. */
typedef struct {
    uint32_t key;                /* +0x00: the record's key field (record + 4) */
    int16_t  first;              /* +0x04 */
    int16_t  unknown_0x06;
    int16_t  second;             /* +0x08 */
} KeyedSpan;
_Static_assert(offsetof(KeyedSpan, first) == 4 && offsetof(KeyedSpan, second) == 8, "KeyedSpan layout");

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint8_t  table[1];           /* +0x10: the RecordTable (mask, then 16-byte records) */
} SpanStore;
_Static_assert(offsetof(SpanStore, table) == 0x10, "SpanStore layout");

typedef struct {
    uint32_t unknown_0x00;
    uint32_t store;              /* +0x04: guest address of the SpanStore */
} SpanOwner;
_Static_assert(offsetof(SpanOwner, store) == 4, "SpanOwner layout");

/* The span of the record with `key`; false (span 0) when there is none. */
static bool keyed_span(const SpanOwner *owner, uint16_t key, int32_t *span)
{
    uint32_t table_va = owner->store + (uint32_t)offsetof(SpanStore, table);
    uint32_t found = record_table_find(table_va, key);
    *span = 0;
    if (found == PROBE_NOT_FOUND)
        return false;
    const KeyedSpan *record = GUEST(const KeyedSpan, found);
    *span = (int32_t)record->second - (int32_t)record->first;
    return true;
}

/* 0x001A16F0: the span of the record for the 16-bit key, as a float (0.0 when
 * absent). The original uses its argument slot as scratch: the key widened to
 * 32 bits, then (when found) the span (the glue writes that). */
static float keyed_span_float(const SpanOwner *owner, uint16_t key, int32_t *left_in_slot)
{
    int32_t span;
    bool found = keyed_span(owner, key, &span);
    *left_in_slot = found ? span : (int32_t)key;
    return (float)span;
}

void containers_glue_keyed_span(void)
{
    uint32_t slot = g_esp + 4u;
    int32_t left;
    double r = keyed_span_float(GUEST(const SpanOwner, g_ecx), (uint16_t)guest_arg(0), &left);
    *GUEST(int32_t, slot) = left;
    guest_return(4);
    guest_return_st0(r);
}

/* 0x001A1790: the spans of a list of keys added up (in single precision, in
 * order) and scaled. The list: 16-bit keys at +0x10, their count at +0x14, the
 * scale at +0x08. The argument slot is left holding the last key widened
 * (when there is one). */
typedef struct {
    uint8_t  unknown_0x00[8];
    float    scale;              /* +0x08 */
    uint32_t unknown_0x0C;
    uint32_t keys;               /* +0x10: guest address of uint16_t[count] */
    int32_t  count;              /* +0x14 */
} KeyList;
_Static_assert(offsetof(KeyList, scale) == 8 && offsetof(KeyList, keys) == 0x10
               && offsetof(KeyList, count) == 0x14, "KeyList layout");

static double key_list_span(const SpanOwner *owner, const KeyList *list, uint32_t *last_key)
{
    const uint16_t *keys = GUEST(const uint16_t, list->keys);
    float sum = 0.0f;
    for (int32_t i = 0; i < list->count; i++) {
        int32_t span;
        *last_key = keys[i];
        keyed_span(owner, keys[i], &span);
        sum = (float)span + sum;
    }
    return x87_mul(sum, list->scale);
}

void containers_glue_key_list_span(void)
{
    const KeyList *list = GUEST(const KeyList, guest_arg(0));
    uint32_t slot = g_esp + 4u, last_key = guest_arg(0);
    double r = key_list_span(GUEST(const SpanOwner, g_ecx), list, &last_key);
    GUEST_U32(slot) = last_key;
    guest_return(4);
    guest_return_st0(r);
}

int containers_writes_arg0_slot(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* 0x00101530: place a line of text in its box. The text starts at the box's origin; its
 * width is the span of its characters (0x001A1790) and its height the font's line height
 * times the vertical scale. It is centred vertically,
 *   y = (box_height - height) 0.5 + y
 * and horizontally by the alignment: 1 centred, x = (box_width - width) 0.5 + x;
 * 2 to the right, x = (box_width - width) + x; anything else stays at the left.
 * Nothing happens while the label is off or has no font. */
#define KEY_LIST_SPAN_VA 0x001A1790u

typedef struct {
    float    x, y;               /* +0x00, +0x04 */
    float    scale_x, scale_y;   /* +0x08, +0x0C */
    uint32_t keys;               /* +0x10  the characters: a KeyList begins at x */
    int32_t  count;              /* +0x14 */
} TextRun;

typedef struct { uint8_t unknown_0x00[0x0C]; int16_t line_height; } FontMetrics;
typedef struct { uint32_t unknown_0x00; uint32_t metrics; } TextFont;

typedef struct {
    uint8_t  unknown_0x000[0x04];
    uint8_t  active;             /* +0x004 */
    uint8_t  unknown_0x005[0x63];
    float    box_width;          /* +0x068 */
    float    box_height;         /* +0x06C */
    uint8_t  unknown_0x070[0x08];
    float    origin_x;           /* +0x078 */
    float    origin_y;           /* +0x07C */
    uint8_t  unknown_0x080[0x30];
    uint32_t font;               /* +0x0B0  TextFont * */
    uint8_t  unknown_0x0B4[0x100];
    TextRun  run;                /* +0x1B4 */
    uint8_t  unknown_0x1CC[0x1C];
    float    text_width;         /* +0x1E8 */
    float    text_height;        /* +0x1EC */
    uint32_t alignment;          /* +0x1F0 */
} TextLabel;
_Static_assert(offsetof(FontMetrics, line_height) == 0x0C, "FontMetrics layout");
_Static_assert(offsetof(TextLabel, box_width) == 0x68, "TextLabel layout");
_Static_assert(offsetof(TextLabel, origin_x) == 0x78, "TextLabel layout");
_Static_assert(offsetof(TextLabel, font) == 0xB0, "TextLabel layout");
_Static_assert(offsetof(TextLabel, run) == 0x1B4, "TextLabel layout");
_Static_assert(offsetof(TextLabel, text_width) == 0x1E8, "TextLabel layout");
_Static_assert(offsetof(TextLabel, alignment) == 0x1F0, "TextLabel layout");

enum { ALIGN_CENTRE = 1, ALIGN_RIGHT = 2 };

static void text_label_place(uint32_t label_va)
{
    TextLabel *label = GUEST(TextLabel, label_va);
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);
    const uint32_t run_va = label_va + (uint32_t)offsetof(TextLabel, run);

    if (!label->active || !label->font)
        return;
    label->run.x = label->origin_x;
    label->run.y = label->origin_y;
    guest_thiscall(KEY_LIST_SPAN_VA, label->font, 1, &run_va);
    label->text_width = (float)guest_pop_st0();

    const TextFont *font = GUEST(const TextFont, label->font);
    const float height = (float)GUEST(const FontMetrics, font->metrics)->line_height * label->run.scale_y;
    label->text_height = height;
    label->run.y = (label->box_height - height) * half + label->run.y;

    if (label->alignment == ALIGN_CENTRE)
        label->run.x = (label->box_width - label->text_width) * half + label->run.x;
    else if (label->alignment == ALIGN_RIGHT)
        label->run.x = (label->box_width - label->text_width) + label->run.x;
}

/* thiscall; plain ret; no caller reads a result (what is left depends on the path) */
void containers_glue_text_label_place(void)
{
    text_label_place(g_ecx);
    guest_return(0);
}

/* the position in the run, the width and the height (the span writes only its own
 * argument slot); declared on the early return too, which writes nothing */
int containers_writes_text_label_place(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(TextLabel, run), sizeof(TextRun));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(TextLabel, text_width), 2u * sizeof(float));
}

/* 0x00103130: lay a text out in lines in its box. The lines of the last time are given back first. Each line
 * is as wide as the interval 0x00102FE0 leaves free of other objects at its height, and takes the
 * characters 0x00102510 says fit; its left end is then moved by the alignment,
 *   centred: x = (width - line width) 0.5 + x,   right: x = (width - line width) + x
 * and it is centred in the line's height, y = (pitch - character height) 0.5 + y. It stops at the end of the
 * text, when no more lines may be made, or, unless `past_box`, when the next would not fit the box. The
 * lines are then moved down as a whole when the text is to be in the middle or at the bottom of the box.
 * Returns how many characters were left out (0 when the text ended).
 * `slots` is the original's own scratch: the pitch replaces the text (kept). */
#define LINES_ERASE_VA       0x000F8CF0u     /* thiscall on the list: (where the end goes, first, last) */
#define CHARACTER_SPAN_VA    0x001A1740u     /* thiscall on the font: (character), result on the x87 */
#define FREE_INTERVAL_VA     0x00102FE0u     /* thiscall (low, high, left out, right out) */
#define LINE_BREAK_VA        0x00102510u     /* thiscall (text, width, count out) -> the rest, or 0; not readable yet */
#define POINT_SUB_FROM_VA    0x000D48A0u     /* registers: v, a: v -= a */
#define FLOW_SPACE           0x20u
enum { FLOW_MIDDLE = 1, FLOW_BOTTOM = 2 };

typedef struct {
    uint32_t next, prev;
    uint32_t text;               /* +0x08  uint16_t * */
    int32_t  count;              /* +0x0C  characters */
    float    x, y;               /* +0x10  from the box's origin */
    float    width, height;      /* +0x18 */
} TextLine;
_Static_assert(sizeof(TextLine) == 0x20, "TextLine size");
typedef struct {
    uint32_t next, prev;         /* +0x00  the list's ends */
    uint32_t count, most;        /* +0x08 */
    uint32_t line_bytes;         /* +0x10 */
    uint32_t block;              /* +0x14  TextLine[most] */
    uint8_t  own_block;          /* +0x18 */
    uint8_t  unknown_0x19[3];
    uint32_t free;               /* +0x1C */
    uint32_t in_use;             /* +0x20 */
} TextLineList;
_Static_assert(offsetof(TextLineList, free) == 0x1C, "TextLineList layout");
_Static_assert(sizeof(TextLineList) == 0x24, "TextLineList size");
typedef struct {
    uint8_t      unknown_0x000[0x6C];
    float        box_height;     /* +0x06C */
    uint8_t      unknown_0x070[8];
    float        origin_x, origin_y;                                          /* +0x078 */
    uint8_t      unknown_0x080[0x38];
    TextLineList lines;          /* +0x0B8 */
    float        pitch;          /* +0x0DC  from line to line, or 0 or less: the character height */
    float        first_y;        /* +0x0E0 */
    uint8_t      unknown_0x0E4[8];
    TextRun      run;            /* +0x0EC  the line being measured */
    uint8_t      unknown_0x104[0x1C];
    uint32_t     font;           /* +0x120  TextFont * */
    int32_t      alignment;      /* +0x124  ALIGN_... */
    int32_t      placing;        /* +0x128  FLOW_... */
} FlowingText;
_Static_assert(offsetof(FlowingText, origin_x) == 0x78, "FlowingText layout");
_Static_assert(offsetof(FlowingText, lines) == 0xB8, "FlowingText layout");
_Static_assert(offsetof(FlowingText, pitch) == 0xDC, "FlowingText layout");
_Static_assert(offsetof(FlowingText, run.scale_y) == 0xF8, "FlowingText layout");
_Static_assert(offsetof(FlowingText, run.keys) == 0xFC, "FlowingText layout");
_Static_assert(offsetof(FlowingText, font) == 0x120, "FlowingText layout");
_Static_assert(offsetof(FlowingText, placing) == 0x128, "FlowingText layout");

typedef struct { union { uint32_t text; float pitch; } first; uint32_t past_box; } FlowSlots;      /* the arguments */
typedef struct {                 /* the original's locals */
    uint8_t  unknown_0x00[0x20];
    float    left;               /* +0x20 */
    uint8_t  unknown_0x24[8];
    float    right;              /* +0x2C */
    int32_t  count;              /* +0x30 */
    uint32_t erased_to;          /* +0x34 */
    float    x, y;               /* +0x38 */
} FlowFrame;
_Static_assert(sizeof(FlowFrame) == 0x40, "FlowFrame size");

static uint32_t flow_bits(float value) { uint32_t bits; memcpy(&bits, &value, sizeof bits); return bits; }

static void flow_line_append(uint32_t list_va, uint32_t text, const FlowFrame *f, float width, float height)
{
    TextLineList *list = GUEST(TextLineList, list_va);
    const uint32_t line_va = list->free, last = list->prev;
    TextLine *line = GUEST(TextLine, line_va);

    list->count++;
    list->free = line->next;
    line->next = list_va;
    line->prev = last;
    line->text = text;
    line->count = f->count;
    line->x = f->x;
    line->y = f->y;
    line->width = width;
    line->height = height;
    list->prev = line_va;
    GUEST(TextLine, last)->next = line_va;
    list->in_use++;
}

/* One line at height `top` from `text` on; returns where the next begins, or 0. A line of no characters is
 * not kept. */
static uint32_t flow_one_line(uint32_t self, uint32_t text, float top, float character_height, float pitch, uint32_t frame_va)
{
    FlowingText *t = GUEST(FlowingText, self);
    FlowFrame *f = GUEST(FlowFrame, frame_va);
    const uint32_t point_va = frame_va + (uint32_t)offsetof(FlowFrame, x), run_va = self + (uint32_t)offsetof(FlowingText, run);
    const uint32_t interval[4] = { flow_bits(top), flow_bits(top + pitch), frame_va + (uint32_t)offsetof(FlowFrame, left),
                                   frame_va + (uint32_t)offsetof(FlowFrame, right) };

    guest_thiscall(FREE_INTERVAL_VA, self, 4, interval);
    const float width = (float)x87_sub((double)f->right, (double)f->left), half = *GUEST(const float, GAME_FLOAT_HALF_VA);
    const uint32_t line[3] = { text, flow_bits(width), frame_va + (uint32_t)offsetof(FlowFrame, count) };
    const uint32_t rest = guest_thiscall(LINE_BREAK_VA, self, 3, line);
    if (f->count <= 0)
        return rest;

    f->x = f->left;
    f->y = top;
    t->run.keys = text;
    t->run.count = f->count;
    guest_thiscall(KEY_LIST_SPAN_VA, t->font, 1, &run_va);
    const float line_width = (float)guest_pop_st0();
    f->y = (pitch - character_height) * half + f->y;
    if (t->alignment == ALIGN_CENTRE)
        f->x = (width - line_width) * half + f->x;
    else if (t->alignment == ALIGN_RIGHT)
        f->x = width - line_width + f->x;
    guest_call(POINT_SUB_FROM_VA, point_va, self + (uint32_t)offsetof(FlowingText, origin_x), 0, NULL);
    flow_line_append(self + (uint32_t)offsetof(FlowingText, lines), text, f, line_width, character_height);
    return rest;
}

static void flow_lines_move_down(uint32_t list_va, float by)
{
    for (uint32_t at = GUEST(const TextLineList, list_va)->next; at != list_va; at = GUEST(const TextLine, at)->next)
        GUEST(TextLine, at)->y = by + GUEST(const TextLine, at)->y;
}

static int32_t text_flow(uint32_t self, FlowSlots *slots, uint32_t frame_va)
{
    const FlowingText *t = GUEST(const FlowingText, self);
    const uint32_t list_va = self + (uint32_t)offsetof(FlowingText, lines), space = FLOW_SPACE;
    const uint32_t erase[3] = { frame_va + (uint32_t)offsetof(FlowFrame, erased_to), t->lines.next, list_va };
    uint32_t text;
    int32_t left_out = 0;

    guest_thiscall(LINES_ERASE_VA, list_va, 3, erase);
    text = slots->first.text;
    if (!text)
        return 0;
    float y = t->first_y;
    guest_thiscall(CHARACTER_SPAN_VA, t->font, 1, &space);
    const float height = (float)x87_mul(guest_pop_st0(), (double)t->run.scale_y);
    slots->first.pitch = t->pitch > 0.0f ? t->pitch : height;

    while (text) {
        const float pitch = slots->first.pitch, top = y + t->origin_y;
        if (t->lines.count == t->lines.most
            || (!(slots->past_box & 0xFFu) && !(t->box_height + t->origin_y >= top + pitch))) {
            while (GUEST(const uint16_t, text)[left_out])
                left_out++;
            break;
        }
        text = flow_one_line(self, text, top, height, pitch, frame_va);
        y = slots->first.pitch + y;
    }
    if (t->placing == FLOW_MIDDLE)
        flow_lines_move_down(list_va, (t->box_height - y) * *GUEST(const float, GAME_FLOAT_HALF_VA));
    else if (t->placing == FLOW_BOTTOM)
        flow_lines_move_down(list_va, t->box_height - y);
    return left_out;
}

/* thiscall (text or 0, bool in the low byte); ret 8; how many characters were left out */
void containers_glue_text_flow(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - (uint32_t)sizeof(FlowFrame);
    g_eax = (uint32_t)text_flow(g_ecx, GUEST(FlowSlots, entry + 4u), entry - (uint32_t)sizeof(FlowFrame));
    g_esp = entry;
    guest_return(8);
}

/* the list and its ends, the run, the first argument, and the lines: all are in the list's one block */
int containers_writes_text_flow(GuestRange *out, int max)
{
    const TextLineList *list = &GUEST(const FlowingText, g_ecx)->lines;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(FlowingText, lines), sizeof(TextLineList));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(FlowingText, run), sizeof(TextRun));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    return add_write_range(out, max, n, list->block, list->most * (uint32_t)sizeof(TextLine));
}

/* 0x001A1740: keyed_span's twin for the tables whose records hold the two
 * 16-bit values two bytes further on: the span of the record for the 16-bit
 * key, as a float (0.0 when absent). The argument slot is left holding the key
 * widened, or the span when found, as keyed_span does. */
typedef struct {
    uint32_t key;                /* +0x00: the record's key field (record + 4) */
    int16_t  unknown_0x04;
    int16_t  first;              /* +0x06 */
    int16_t  unknown_0x08;
    int16_t  second;             /* +0x0A */
} WideKeyedSpan;
_Static_assert(offsetof(WideKeyedSpan, first) == 6 && offsetof(WideKeyedSpan, second) == 0x0A, "WideKeyedSpan layout");

static float wide_keyed_span_float(const SpanOwner *owner, uint16_t key, int32_t *left_in_slot)
{
    uint32_t table_va = owner->store + (uint32_t)offsetof(SpanStore, table);
    uint32_t found = record_table_find(table_va, key);
    int32_t span = 0;
    *left_in_slot = (int32_t)key;
    if (found != PROBE_NOT_FOUND) {
        const WideKeyedSpan *record = GUEST(const WideKeyedSpan, found);
        span = (int32_t)record->second - (int32_t)record->first;
        *left_in_slot = span;
    }
    return (float)span;
}

void containers_glue_wide_keyed_span(void)
{
    uint32_t slot = g_esp + 4u;
    int32_t left;
    double r = wide_keyed_span_float(GUEST(const SpanOwner, g_ecx), (uint16_t)guest_arg(0), &left);
    *GUEST(int32_t, slot) = left;
    guest_return(4);
    guest_return_st0(r);
}

/* ------------------------------------------------------------ Dword3Array */

/* 0x000950C0: erase the elements [first, last) of an array of 12-byte elements
 * and close the gap by moving the tail down. The array's count is at +0 and
 * its data (a guest address) at +8. Returns the new count.
 *
 * The timed lists use it (0x000951B0 drops every entry whose time has run out).
 * Quirks kept: the element count comes from signed division, so last < first
 * raises the count; a tail is moved only when it is above zero; and the
 * original keeps its move counter in the last-argument stack slot, which reads
 * 0 after a move (the glue writes that). */
#define DWORD3_SIZE 12u

typedef struct {
    uint32_t unknown_0x00;
    uint32_t unknown_0x04;
    uint32_t unknown_0x08;
} Dword3;
_Static_assert(sizeof(Dword3) == DWORD3_SIZE, "Dword3 size");

typedef struct {
    uint32_t count;              /* +0x00 elements in use */
    uint32_t unknown_0x04;
    uint32_t data;               /* +0x08 guest address of Dword3[capacity] */
} Dword3Array;
_Static_assert(offsetof(Dword3Array, data) == 8, "Dword3Array layout");

typedef struct {
    int32_t  removed;            /* (last - first) / 12 */
    int32_t  tail;               /* elements from last to the end */
    uint32_t dst;                /* where the tail moves to: first's index */
    uint32_t src;                /* where the tail is now: index first + removed */
} Dword3ErasePlan;

static int32_t dword3_div12(uint32_t diff) { return (int32_t)diff / (int32_t)DWORD3_SIZE; }

static Dword3ErasePlan dword3_erase_plan(const Dword3Array *arr, uint32_t first, uint32_t last)
{
    uint32_t base = arr->data;
    uint32_t end = base + arr->count * DWORD3_SIZE;
    int32_t first_index = dword3_div12(first - base);
    Dword3ErasePlan p;
    p.removed = dword3_div12(last - first);
    p.tail = dword3_div12(end - last);
    p.dst = base + (uint32_t)first_index * DWORD3_SIZE;
    p.src = base + (uint32_t)(first_index + p.removed) * DWORD3_SIZE;
    return p;
}

static uint32_t dword3_array_erase(Dword3Array *arr, uint32_t first, uint32_t last, bool *tail_moved)
{
    Dword3ErasePlan p = dword3_erase_plan(arr, first, last);
    *tail_moved = p.tail > 0;
    for (int32_t k = 0; k < p.tail; k++) {
        uint32_t off = (uint32_t)k * DWORD3_SIZE;
        Dword3 *to = GUEST(Dword3, p.dst + off);
        const Dword3 *from = GUEST(const Dword3, p.src + off);
        to->unknown_0x00 = from->unknown_0x00;
        to->unknown_0x04 = from->unknown_0x04;
        to->unknown_0x08 = from->unknown_0x08;
    }
    arr->count -= (uint32_t)p.removed;
    return arr->count;
}

void containers_glue_dword3_array_erase(void)
{
    bool tail_moved;
    g_eax = dword3_array_erase(GUEST(Dword3Array, g_ecx), guest_arg(0), guest_arg(1), &tail_moved);
    /* residue: the original's move counter is the last argument's slot (entry
     * esp + 8), left at 0 by the move; a call with nothing to move leaves it. */
    if (tail_moved)
        GUEST_U32(g_esp + 8u) = 0;
    guest_return(8);
}

int containers_writes_dword3_array_erase(GuestRange *out, int max)
{
    Dword3ErasePlan p = dword3_erase_plan(GUEST(Dword3Array, g_ecx), guest_arg(0), guest_arg(1));
    int n = add_write_range(out, max, 0, g_ecx, 4);             /* count */
    n = add_write_range(out, max, n, g_esp + 8u, 4);            /* move counter slot */
    if (n >= 0 && p.tail > 0)
        n = add_write_range(out, max, n, p.dst, (uint32_t)p.tail * DWORD3_SIZE);
    return n;
}

/* 0x000951B0: age a list of timed entries by `dt` and drop the ones that have
 * run out. Each entry's time left (+4, a float) goes down by dt (x87, stored
 * as a float); an entry at zero or below is erased with dword3_array_erase and
 * the entry that moved into its place is looked at next. A NaN time stays. */
typedef struct {
    uint32_t unknown_0x00;
    float    time_left;          /* +0x04 */
    uint32_t unknown_0x08;
} TimedEntry;
_Static_assert(sizeof(TimedEntry) == DWORD3_SIZE && offsetof(TimedEntry, time_left) == 4, "TimedEntry layout");

static void timed_list_age(Dword3Array *list, float dt)
{
    if (list->count == 0)
        return;
    uint32_t it = list->data;
    uint32_t end = it + list->count * (uint32_t)sizeof(TimedEntry);
    if (it == end)
        return;
    do {
        TimedEntry *e = GUEST(TimedEntry, it);
        bool tail_moved;
        e->time_left = (float)x87_sub(e->time_left, dt);
        if (e->time_left <= 0.0f)
            dword3_array_erase(list, it, it + (uint32_t)sizeof(TimedEntry), &tail_moved);
        else
            it += (uint32_t)sizeof(TimedEntry);
        end = list->data + list->count * (uint32_t)sizeof(TimedEntry);
    } while (it != end);
}

/* the list is in ecx, dt the argument (callee pops it); eax is residue of
 * the last compare: the row is RET_VOID */
void containers_glue_timed_list_age(void)
{
    float dt;
    uint32_t bits = guest_arg(0);
    memcpy(&dt, &bits, sizeof dt);
    timed_list_age(GUEST(Dword3Array, g_ecx), dt);
    guest_return(4);
}

int containers_writes_timed_list_age(GuestRange *out, int max)
{
    const Dword3Array *list = GUEST(const Dword3Array, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Dword3Array));
    return add_write_range(out, max, n, list->data, list->count * (uint32_t)sizeof(TimedEntry));
}

/* 0x000EBAD0: erase [first, last) of an array of 8-byte elements: the tail after
 * `last` moves down to `first`, and the count drops by the number removed.
 * Returns the new count. */
#define QWORD_SIZE 8u
typedef struct { uint32_t a, b; } Qword;
_Static_assert(sizeof(Qword) == QWORD_SIZE, "Qword size");
typedef struct {
    uint32_t count;              /* +0x00 elements in use */
    uint32_t unknown_0x04;
    uint32_t data;               /* +0x08 guest address of Qword[capacity] */
} QwordArray;
_Static_assert(offsetof(QwordArray, data) == 8, "QwordArray layout");

typedef struct { int32_t removed, tail, first_index; } QwordErasePlan;

static QwordErasePlan qword_erase_plan(const QwordArray *arr, uint32_t first, uint32_t last)
{
    uint32_t end = arr->data + arr->count * QWORD_SIZE;
    QwordErasePlan p;
    p.removed = (int32_t)(last - first) / (int32_t)QWORD_SIZE;       /* arithmetic shift in the original */
    p.tail = (int32_t)(end - last) / (int32_t)QWORD_SIZE;
    p.first_index = (int32_t)(first - arr->data) / (int32_t)QWORD_SIZE;
    return p;
}

static uint32_t qword_array_erase(QwordArray *arr, uint32_t first, uint32_t last)
{
    QwordErasePlan p = qword_erase_plan(arr, first, last);
    Qword *items = GUEST(Qword, arr->data);
    for (int32_t k = 0; k < p.tail; k++)
        items[p.first_index + k] = items[p.first_index + p.removed + k];
    arr->count -= (uint32_t)p.removed;
    return arr->count;
}

void containers_glue_qword_array_erase(void)
{
    g_eax = qword_array_erase(GUEST(QwordArray, g_ecx), guest_arg(0), guest_arg(1));
    guest_return(8);
}

int containers_writes_qword_array_erase(GuestRange *out, int max)
{
    QwordErasePlan p = qword_erase_plan(GUEST(QwordArray, g_ecx), guest_arg(0), guest_arg(1));
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));      /* count */
    if (n >= 0 && p.tail > 0)
        n = add_write_range(out, max, n, GUEST(QwordArray, g_ecx)->data + (uint32_t)p.first_index * QWORD_SIZE,
                            (uint32_t)p.tail * QWORD_SIZE);
    return n;
}

/* ---------------------------------------------------------------- NodeList */

/* 0x000FACE0: erase the nodes [first, last) of a doubly linked list of
 * 12-byte nodes {next, prev, value}, clearing each erased node; the count
 * at +0x10 drops by one per node. *out = last. Returns out. */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t count;              /* +0x10 */
} NodeList;
_Static_assert(offsetof(NodeList, count) == 0x10, "NodeList layout");

static uint32_t node_list_erase(NodeList *list, uint32_t first, uint32_t last)
{
    uint32_t node = first;
    while (node != last) {
        ListNode *n = GUEST(ListNode, node);
        uint32_t next = n->next, prev = n->prev;
        GUEST(ListNode, prev)->next = next;
        GUEST(ListNode, next)->prev = prev;
        n->next = 0;
        n->prev = 0;
        n->value = 0;
        list->count--;
        node = next;
    }
    return node;
}

void containers_glue_node_list_erase(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = node_list_erase(GUEST(NodeList, g_ecx), guest_arg(1), guest_arg(2));
    g_eax = out;
    guest_return(12);
}

int containers_writes_node_list_erase(GuestRange *out, int max)
{
    uint32_t first = guest_arg(1), last = guest_arg(2), node = first;
    int n = 0, steps = 0;
    if (add_range(out, &n, max, guest_arg(0), 4)) return -1;
    if (first == last) return n;
    if (add_range(out, &n, max, g_ecx + 0x10, 4)) return -1;
    if (add_range(out, &n, max, GUEST(ListNode, first)->prev, 4)) return -1;
    if (add_range(out, &n, max, last + 4, 4)) return -1;
    while (node != last) {
        if (++steps > 64 || add_range(out, &n, max, node, sizeof(ListNode))) return -1;
        node = GUEST(ListNode, node)->next;
    }
    return n;
}

/* 0x0006D510: erase the nodes [first, last) of a ValueList (this = the
 * list itself, not its owner). Each node is unlinked, its links cleared and
 * pushed onto the free list (its value stays); count and live_nodes drop by
 * one per node. *out = last. Returns out. */
static uint32_t value_list_erase_range(uint32_t head, uint32_t first, uint32_t last)
{
    ValueList *l = GUEST(ValueList, head);
    uint32_t node = first;
    while (node != last) {
        ListNode *n = GUEST(ListNode, node);
        uint32_t next = n->next, prev = n->prev;
        GUEST(ListNode, prev)->next = next;
        GUEST(ListNode, next)->prev = prev;
        n->next = 0;
        n->prev = 0;
        l->count--;
        n->next = l->free_list;
        l->free_list = node;
        l->live_nodes--;
        node = next;
    }
    return node;
}

void containers_glue_value_list_erase_range(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = value_list_erase_range(g_ecx, guest_arg(1), guest_arg(2));
    g_eax = out;
    guest_return(12);
}

int containers_writes_value_list_erase_range(GuestRange *out, int max)
{
    uint32_t first = guest_arg(1), last = guest_arg(2), node = first;
    int n = 0, steps = 0;
    if (add_range(out, &n, max, guest_arg(0), 4)) return -1;
    if (first == last) return n;
    if (add_range(out, &n, max, g_ecx, sizeof(ValueList))) return -1;
    if (add_range(out, &n, max, GUEST(ListNode, first)->prev, 4)) return -1;
    if (add_range(out, &n, max, last + 4, 4)) return -1;
    while (node != last) {
        if (++steps > 64 || add_range(out, &n, max, node, sizeof(ListNode))) return -1;
        node = GUEST(ListNode, node)->next;
    }
    return n;
}

/* ---------------------------------------------------- DwordArray: make room */

/* 0x00040890: open a gap of n = (end - pos) / 4 elements at pos in a dword
 * array (count at +0x04, data at +0x0C) by moving the tail [pos, count) up
 * by n, then count += n; returns the new count. The caller fills the gap.
 * Signed element arithmetic as in the original, and the data pointer is
 * reloaded for every element. The first loop moves the last min(n, tail)
 * elements into fresh slots, skipping a destination that is address 0 (a
 * placement-construct check); the second moves the rest. The tail - n count
 * of the second loop is kept in the end argument's stack slot, as scratch.
 * With n > tail the first loop still runs n times and reads below pos --
 * the original's behaviour, kept. */
typedef struct {
    uint32_t unknown_0x00;
    int32_t  count;              /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t data;               /* +0x0C: uint32_t[] */
} DwordArrayC;

static uint32_t dword_array_make_room(uint32_t self, uint32_t end, uint32_t pos, uint32_t *end_slot)
{
    DwordArrayC *a = GUEST(DwordArrayC, self);
    int32_t idx = a->count;
    int32_t tail = (int32_t)((uint32_t)idx * 4u - pos + a->data) >> 2;
    int32_t n = (int32_t)(end - pos) >> 2;
    int32_t rest, fresh;

    if (tail > 0) { rest = tail - n; *end_slot = (uint32_t)rest; }
    else          { *end_slot = 0; rest = 0; }
    fresh = tail > 0 ? tail - rest : 0;
    idx--;
    for (; fresh > 0; fresh--, idx--) {
        uint32_t dst = a->data + (uint32_t)(idx + n) * (uint32_t)sizeof(uint32_t);
        if (dst != 0)                   /* placement construct: skips address 0 */
            *GUEST(uint32_t, dst) = GUEST(uint32_t, a->data)[idx];
    }
    for (; rest > 0; rest--, idx--)
        GUEST(uint32_t, a->data)[idx + n] = GUEST(uint32_t, a->data)[idx];
    a->count += n;
    return (uint32_t)a->count;
}

void containers_glue_make_room(void)
{
    g_eax = dword_array_make_room(g_ecx, guest_arg(0), guest_arg(1), GUEST(uint32_t, g_esp + 4));
    guest_return(8);
}

int containers_writes_make_room(GuestRange *out, int max)
{
    DwordArrayC *a = GUEST(DwordArrayC, g_ecx);
    uint32_t end = guest_arg(0), pos = guest_arg(1);
    int32_t tail = (int32_t)((uint32_t)a->count * 4u - pos + a->data) >> 2;
    int32_t n = (int32_t)(end - pos) >> 2, moves;
    int k = 0;
    if (add_range(out, &k, max, g_ecx + 4, 4)) return -1;
    moves = 0;
    if (tail > 0) {                     /* fresh + rest, as the loops count them */
        int32_t rest = tail - n, fresh = tail - rest;
        moves = (fresh > 0 ? fresh : 0) + (rest > 0 ? rest : 0);
    }
    if (moves > 0) {
        if (add_range(out, &k, max, a->data + (uint32_t)(a->count + n - moves) * 4u,
                      (uint32_t)moves * 4u)) return -1;
    }
    return k;
}

/* 0x00109FA0 and 0x0010A260: take a dword out of, or put one at the end of, the list an object keeps at
 * +0xAC. The first takes out the first match only; the second looks at neither room nor doubles. */
#define LIST_AC_ERASE_VA     0x00111BD0u     /* thiscall (first, last) */
#define LIST_AC_MAKE_ROOM_VA 0x00040890u     /* thiscall (end of the gap, place) */
typedef struct { uint8_t unknown_0x00[0xAC]; DwordArrayC list; } ListOwnerAC;
_Static_assert(offsetof(ListOwnerAC, list) == 0xAC, "ListOwnerAC layout");
_Static_assert(offsetof(ListOwnerAC, list.data) == 0xB8, "ListOwnerAC layout");

static void list_ac_remove(uint32_t owner_va, uint32_t value)
{
    const uint32_t list_va = owner_va + (uint32_t)offsetof(ListOwnerAC, list);
    const DwordArrayC *list = GUEST(const DwordArrayC, list_va);
    const uint32_t end = list->data + (uint32_t)list->count * (uint32_t)sizeof(uint32_t);
    uint32_t at = list->data;

    while (at != end && GUEST_U32(at) != value)
        at += (uint32_t)sizeof(uint32_t);
    if (at == end)
        return;
    const uint32_t gone[2] = { at, at + (uint32_t)sizeof(uint32_t) };
    guest_thiscall(LIST_AC_ERASE_VA, list_va, 2, gone);
}

static void list_ac_append(uint32_t owner_va, uint32_t value)
{
    const uint32_t list_va = owner_va + (uint32_t)offsetof(ListOwnerAC, list);
    const DwordArrayC *list = GUEST(const DwordArrayC, list_va);
    const uint32_t end = list->data + (uint32_t)list->count * (uint32_t)sizeof(uint32_t);
    const int32_t place = (int32_t)(end - list->data) >> 2;
    const uint32_t gap[2] = { end + (uint32_t)sizeof(uint32_t), end };

    guest_thiscall(LIST_AC_MAKE_ROOM_VA, list_va, 2, gap);
    const uint32_t slot = list->data + (uint32_t)place * (uint32_t)sizeof(uint32_t);
    if (slot)                            /* placement construct: skips address 0 */
        GUEST_U32(slot) = value;
}

/* both: thiscall (value), ret 4, two saved registers; no caller reads a result */
void containers_glue_list_ac_remove(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 8u;
    list_ac_remove(g_ecx, value);
    g_esp = entry;
    guest_return(4);
}

void containers_glue_list_ac_append(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 8u;
    list_ac_append(g_ecx, value);
    g_esp = entry;
    guest_return(4);
}

/* the count and the elements; the append's own is one past them */
int containers_writes_list_ac_remove(GuestRange *out, int max)
{
    const DwordArrayC *list = &GUEST(const ListOwnerAC, g_ecx)->list;
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ListOwnerAC, list.count), sizeof(int32_t));
    return add_write_range(out, max, n, list->data, list->count > 0 ? (uint32_t)list->count * (uint32_t)sizeof(uint32_t) : 0);
}

int containers_writes_list_ac_append(GuestRange *out, int max)
{
    const DwordArrayC *list = &GUEST(const ListOwnerAC, g_ecx)->list;
    const uint32_t slot = list->data + (uint32_t)list->count * (uint32_t)sizeof(uint32_t);
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ListOwnerAC, list.count), sizeof(int32_t));
    return slot ? add_write_range(out, max, n, slot, sizeof(uint32_t)) : n;
}

/* 0x0010C650: insert a 28-byte element in an array of them before `at`; there must be room (kept: not
 * looked at). Says where it went, through its first argument and as the result. */
#define ARRAY28_MAKE_ROOM_VA 0x0010C340u     /* thiscall (end of the gap, place); not readable yet */
typedef struct { uint32_t word[7]; } Element28;
_Static_assert(sizeof(Element28) == 0x1C, "Element28 size");

static uint32_t array28_insert(uint32_t array_va, uint32_t place_va, uint32_t at, uint32_t value_va)
{
    const DwordArrayC *array = GUEST(const DwordArrayC, array_va);
    const int32_t index = (int32_t)(at - array->data) / (int32_t)sizeof(Element28);
    const uint32_t offset = (uint32_t)index * (uint32_t)sizeof(Element28);
    const uint32_t gap[2] = { at + (uint32_t)sizeof(Element28), at };

    guest_thiscall(ARRAY28_MAKE_ROOM_VA, array_va, 2, gap);
    const uint32_t slot = array->data + offset;
    if (slot)                            /* placement construct: skips address 0 */
        for (int i = 0; i < 7; i++)
            GUEST(Element28, slot)->word[i] = GUEST(const Element28, value_va)->word[i];
    GUEST_U32(place_va) = array->data + offset;
    return place_va;
}

/* thiscall (where to say the place, place, value by address); ret 0xC; three saved registers */
void containers_glue_array28_insert(void)
{
    const uint32_t entry = g_esp, place = guest_arg(0), at = guest_arg(1), value = guest_arg(2);
    g_esp = entry - 12u;
    g_eax = array28_insert(g_ecx, place, at, value);
    g_esp = entry;
    guest_return(12);
}

/* the count, the answer, and the elements from the place on, with the one more there now is */
int containers_writes_array28_insert(GuestRange *out, int max)
{
    const DwordArrayC *array = GUEST(const DwordArrayC, g_ecx);
    const uint32_t at = guest_arg(1), end = array->data + (uint32_t)(array->count + 1) * (uint32_t)sizeof(Element28);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(DwordArrayC, count), sizeof(int32_t));
    n = add_write_range(out, max, n, guest_arg(0), sizeof(uint32_t));
    if (at < array->data || at >= end)
        return -1;                       /* a place outside the array: the shift is not worked out */
    return add_write_range(out, max, n, at, end - at);
}

/* 0x00110360: append one dword to a DwordArray. The array grows by one element
 * at its end (dword_array_make_room, a gap of one element at the old end), and
 * the new last slot takes `value`. A slot whose address is 0 is skipped -- the
 * placement-construct check, kept. Returns the address of the new slot.
 * The make_room "rest" count goes to a host local: it is scratch in the original,
 * a stack slot nothing reads after the call. */
static uint32_t dword_array_append(uint32_t self, uint32_t value)
{
    DwordArrayC *a = GUEST(DwordArrayC, self);
    uint32_t old_count = (uint32_t)a->count;
    uint32_t end = a->data + old_count * (uint32_t)sizeof(uint32_t);
    uint32_t slot, rest;

    /* the gap is end + 4 - end = one element */
    dword_array_make_room(self, end + (uint32_t)sizeof(uint32_t), end, &rest);
    slot = a->data + old_count * (uint32_t)sizeof(uint32_t);
    if (slot != 0)
        *GUEST(uint32_t, slot) = value;
    return slot;
}

/* Thiscall, ret 8: ecx = the array; stack arg 0 = the address to store the new
 * slot's address into, arg 1 = the value. eax on return is arg 0 (the original's
 * last load before its pops), kept. */
void containers_glue_dword_array_append(void)
{
    uint32_t out = guest_arg(0);
    uint32_t slot = dword_array_append(g_ecx, guest_arg(1));
    GUEST_U32(out) = slot;
    g_eax = out;
    guest_return(8);
}

/* The make_room gap is always empty (its tail move is zero: the position is the
 * old end), so the writes are the count, the new slot, and the out address. */
int containers_writes_dword_array_append(GuestRange *out, int max)
{
    DwordArrayC *a = GUEST(DwordArrayC, g_ecx);
    uint32_t slot = a->data + (uint32_t)a->count * (uint32_t)sizeof(uint32_t);
    int n = add_write_range(out, max, 0, g_ecx + 4, 4);
    n = add_write_range(out, max, n, guest_arg(0), 4);
    if (slot != 0)
        n = add_write_range(out, max, n, slot, 4);
    return n;
}

/* ------------------------------------------------- batch 14: lookups */

/* An attribute table: {key, value} entries at +0x30, count at +0x34. */
typedef KeyValue Attribute;

typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t entries;            /* +0x30  Attribute[count] */
    int32_t  count;              /* +0x34 */
} AttributeTable;
_Static_assert(offsetof(AttributeTable, entries) == 0x30, "AttributeTable layout");

/* 0x0012ACD0: *out = the value stored under key, or 0. Returns out. */
static uint32_t attribute_lookup(const AttributeTable *table, uint32_t key)
{
    int32_t count = table->count;
    const Attribute *a = GUEST(Attribute, table->entries);
    for (int32_t i = 0; i < count; i++)
        if (a[i].key == key)
            return a[i].value;
    return 0;
}

void containers_glue_attribute_lookup(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = attribute_lookup(GUEST(AttributeTable, g_ecx), guest_arg(1));
    g_eax = out;
    guest_return(8);
}

/* 0x0012D350: attribute 4 of a node's deepest first descendant (follow
 * +0x0C while it is set). Only nodes of kind (+0x18) 1 or 2 have one; their
 * attribute table hangs at +0x20. 0 when there is none. The original checks
 * the key is present before calling attribute_lookup, which looks it up
 * again; the result is the same, written into its own local. */
enum { NODE_ATTRIBUTE_4 = 4 };

typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t first_child;        /* +0x0C  AttrNode * */
    uint8_t  unknown_0x10[8];
    uint32_t kind;               /* +0x18 */
    uint32_t unknown_0x1C;
    uint32_t attributes;         /* +0x20  AttributeTable *, kinds 1 and 2 */
} AttrNode;
_Static_assert(offsetof(AttrNode, first_child) == 0x0C, "AttrNode layout");
_Static_assert(offsetof(AttrNode, kind) == 0x18, "AttrNode layout");
_Static_assert(offsetof(AttrNode, attributes) == 0x20, "AttrNode layout");

static const AttrNode *deepest_first_child(const AttrNode *node)
{
    while (node->first_child)
        node = GUEST(AttrNode, node->first_child);
    return node;
}

static uint32_t node_attribute_4(const AttrNode *self)
{
    const AttrNode *node = deepest_first_child(self);
    const AttributeTable *table;
    if (node->kind != 1 && node->kind != 2)
        return 0;
    if (!node->attributes)
        return 0;
    table = GUEST(AttributeTable, node->attributes);
    {
        const Attribute *a = GUEST(Attribute, table->entries);
        for (int32_t i = 0; i < table->count; i++)
            if (a[i].key == NODE_ATTRIBUTE_4)
                return attribute_lookup(table, NODE_ATTRIBUTE_4);
    }
    return 0;
}

void containers_glue_node_attribute_4(void)
{
    g_eax = node_attribute_4(GUEST(AttrNode, g_ecx));
    guest_return(0);
}

/* 0x00111650: a message handler: message 0x0657F7CA adds this object to a
 * global list (owner *0x00286768 + 0x30D8), message 0xE92EB4E5 removes it;
 * other messages are ignored (eax = the message id). Both are tail calls
 * into list_add_unique / list_remove with this stored over the message
 * argument, so that slot is left holding this; they return the list. */
#define MSG_LIST_ADD    0x0657F7CAu
#define MSG_LIST_REMOVE 0xE92EB4E5u
#define LIST_OWNER_HOLDER 0x00286768u
#define LIST_OWNER_FIELD  0x30D8u

void containers_glue_list_message(void)
{
    uint32_t msg = guest_arg(0), id = GUEST_U32(msg + 4);
    if (id == MSG_LIST_ADD || id == MSG_LIST_REMOVE) {
        uint32_t head = GUEST_U32(LIST_OWNER_HOLDER) + LIST_OWNER_FIELD + LIST_OFFSET;
        GUEST_U32(g_esp + 4) = g_ecx;
        g_eax = id == MSG_LIST_ADD ? list_add_unique(head, g_ecx) : list_remove(head, g_ecx);
    } else {
        g_eax = id;
    }
    guest_return(4);
}

int containers_writes_list_message(GuestRange *out, int max)
{
    uint32_t id = GUEST_U32(guest_arg(0) + 4), saved = g_ecx, value_slot = g_esp + 4;
    uint32_t saved_arg = GUEST_U32(value_slot);
    int n;
    if (id != MSG_LIST_ADD && id != MSG_LIST_REMOVE)
        return 0;
    /* the list routines' own write sets, for (list owner, this) */
    g_ecx = GUEST_U32(LIST_OWNER_HOLDER) + LIST_OWNER_FIELD;
    GUEST_U32(value_slot) = saved;
    n = id == MSG_LIST_ADD ? containers_writes_list_add(out, max) : containers_writes_list_remove(out, max);
    GUEST_U32(value_slot) = saved_arg;
    g_ecx = saved;
    return n;
}

/* 0x00065F80: deleting destructor of a class (vtable 0x0022AE2C) whose objects are kept
 * in that global list: put the vtable back, leave the list, and free the object if
 * asked. Returns the object. */
#define VTABLE_22AE2C  0x0022AE2Cu
#define LIST_REMOVE_VA 0x0002FB70u

/* memory.c; types/heap.h declares them, but its Heap is not this file's Heap */
uint32_t memory_finish_delete(uint32_t self, uint32_t flags);
int memory_finish_delete_writes(GuestRange *out, int max, int n, uint32_t self, uint32_t flags);

static uint32_t listed_object_delete(uint32_t self, uint32_t flags)
{
    *GUEST(uint32_t, self) = VTABLE_22AE2C;
    guest_thiscall(LIST_REMOVE_VA, world_va() + LIST_OWNER_FIELD, 1, &self);
    return memory_finish_delete(self, flags);
}

/* thiscall, one stack argument (the delete flags); ret 4; the object */
void containers_glue_listed_object_delete(void)
{
    g_eax = listed_object_delete(g_ecx, guest_arg(0));
    guest_return(4);
}

/* The vtable, what list_remove writes for this object, then the free. */
int containers_writes_listed_object_delete(GuestRange *out, int max)
{
    uint32_t head = world_va() + LIST_OWNER_FIELD + LIST_OFFSET;
    uint32_t node = list_find(head, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(uint32_t));
    n = add_write_range(out, max, n, head, (uint32_t)sizeof(ValueList));
    if (node != head) {
        const ListNode *found = GUEST(const ListNode, node);
        n = add_write_range(out, max, n, node, (uint32_t)sizeof(ListNode));
        n = add_write_range(out, max, n, found->prev, (uint32_t)sizeof(ListNode));
        n = add_write_range(out, max, n, found->next, (uint32_t)sizeof(ListNode));
    }
    return memory_finish_delete_writes(out, max, n, g_ecx, guest_arg(0));
}

/* ------------------------------------------------- batch 15: a pair set */

/* A global set of (a, b) pairs (*0x00285D48): a circular doubly linked list
 * of 16-byte nodes {next, prev, a, b} through a sentinel that also carries
 * the bookkeeping, nodes taken from a free list. The largest count ever
 * reached is kept in 0x00285D4C. */
#define PAIR_SET_HOLDER 0x00285D48u
#define PAIR_SET_PEAK   0x00285D4Cu

typedef struct {
    uint32_t next, prev;         /* +0x00, +0x04 */
    uint32_t a, b;               /* +0x08, +0x0C */
} PairNode;

typedef struct {
    uint32_t next, prev;         /* +0x00, +0x04: the sentinel's links */
    uint32_t used;               /* +0x08: nodes handed out */
    uint32_t capacity;           /* +0x0C */
    uint8_t  unknown_0x10[0x0C];
    uint32_t free_list;          /* +0x1C: PairNode*, linked through next */
    int32_t  count;              /* +0x20 */
} PairSet;

/* 0x000F9270: add the pair (a = this, b) to the set. With `check` set, an
 * existing pair is found first and the address of its {a, b} returned.
 * When every node is in use nothing is added and `used` is returned;
 * otherwise the new node goes at the tail and the new count is returned. */
static uint32_t pair_set_add(uint32_t a, uint32_t b, uint8_t check)
{
    uint32_t head = GUEST_U32(PAIR_SET_HOLDER);
    PairSet *set = GUEST(PairSet, head);
    if (check) {
        for (uint32_t n = set->next; n != head; n = GUEST(PairNode, n)->next)
            if (GUEST(PairNode, n)->a == a && GUEST(PairNode, n)->b == b) {
                if (n + 8 != 0)
                    return n + 8;
                break;
            }
    }
    if (set->used == set->capacity)
        return set->used;
    {
        uint32_t tail = set->prev, node = set->free_list;
        PairNode *nd = GUEST(PairNode, node);
        set->used++;
        set->free_list = nd->next;
        nd->a = a;
        nd->next = head;
        nd->prev = tail;
        nd->b = b;
        set->prev = node;
        GUEST(PairNode, tail)->next = node;
        set->count++;
    }
    set = GUEST(PairSet, GUEST_U32(PAIR_SET_HOLDER));
    if (set->count > (int32_t)GUEST_U32(PAIR_SET_PEAK))
        GUEST_U32(PAIR_SET_PEAK) = (uint32_t)set->count;
    return (uint32_t)set->count;
}

void containers_glue_pair_set_add(void)
{
    g_eax = pair_set_add(g_ecx, guest_arg(0), (uint8_t)guest_arg(1));
    guest_return(8);
}

int containers_writes_pair_set_add(GuestRange *out, int max)
{
    uint32_t head = GUEST_U32(PAIR_SET_HOLDER);
    PairSet *set = GUEST(PairSet, head);
    int n = 0;
    if (max < 4) return -1;
    out[n].va = head; out[n].len = sizeof(PairSet); n++;
    out[n].va = PAIR_SET_PEAK; out[n].len = 4; n++;
    if (set->free_list) { out[n].va = set->free_list; out[n].len = sizeof(PairNode); n++; }
    if (set->prev) { out[n].va = set->prev; out[n].len = 4; n++; }
    return n;
}

/* 0x000F9350: keep the global pair set in step with a direction. For each of two
 * pairs (this, key) the set is touched when the matching state says so:
 *   up:   add key 3 when the signed byte is not negative or key 4 is in the set;
 *         add key 1 when the flag is clear or key 2 is in the set.
 *   down: add key 4 when the signed byte is negative or key 3 is in the set;
 *         add key 2 when the flag is set or key 1 is in the set.
 * (adds are unchecked: a pair already present is added again; kept.) */
#define PAIR_SET_FIND_VA 0x000F8C10u

enum { PAIR_KEY_UP_FLAG = 1, PAIR_KEY_DOWN_FLAG, PAIR_KEY_UP_SIGN, PAIR_KEY_DOWN_SIGN };

typedef struct {
    uint8_t unknown_0x00[4];
    uint8_t flag;                /* +0x04 */
    uint8_t unknown_0x05[0x5C - 0x05];
    int8_t  sign;                /* +0x5C */
} PairOwner;
_Static_assert(offsetof(PairOwner, flag) == 0x04, "PairOwner layout");
_Static_assert(offsetof(PairOwner, sign) == 0x5C, "PairOwner layout");

static bool pair_set_has(uint32_t owner, uint32_t key)
{
    return guest_call(PAIR_SET_FIND_VA, owner, key, 0, NULL) != 0;
}

static void pair_set_sync_direction(uint32_t owner_va, bool up)
{
    const PairOwner *o = GUEST(const PairOwner, owner_va);
    if (up) {
        if (o->sign >= 0 || pair_set_has(owner_va, PAIR_KEY_DOWN_SIGN))
            pair_set_add(owner_va, PAIR_KEY_UP_SIGN, 0);
        if (o->flag == 0 || pair_set_has(owner_va, PAIR_KEY_DOWN_FLAG))
            pair_set_add(owner_va, PAIR_KEY_UP_FLAG, 0);
    } else {
        if (o->sign < 0 || pair_set_has(owner_va, PAIR_KEY_UP_SIGN))
            pair_set_add(owner_va, PAIR_KEY_DOWN_SIGN, 0);
        if (o->flag != 0 || pair_set_has(owner_va, PAIR_KEY_UP_FLAG))
            pair_set_add(owner_va, PAIR_KEY_DOWN_FLAG, 0);
    }
}

/* returns nothing: eax is whatever the last call left */
void containers_glue_pair_set_sync_direction(void)
{
    pair_set_sync_direction(g_ecx, (uint8_t)guest_arg(0) != 0);
    guest_return(4);
}

/* up to two nodes come off the free list, so declare both */
int containers_writes_pair_set_sync_direction(GuestRange *out, int max)
{
    uint32_t head = GUEST_U32(PAIR_SET_HOLDER);
    const PairSet *set = GUEST(const PairSet, head);
    int n = add_write_range(out, max, 0, head, sizeof(PairSet));
    n = add_write_range(out, max, n, PAIR_SET_PEAK, sizeof(uint32_t));
    n = add_write_range(out, max, n, set->prev, sizeof(PairNode));
    if (set->free_list) {
        n = add_write_range(out, max, n, set->free_list, sizeof(PairNode));
        uint32_t second = GUEST(const PairNode, set->free_list)->next;
        if (second)
            n = add_write_range(out, max, n, second, sizeof(PairNode));
    }
    return n;
}

/* 0x00061E10: the handler of one state of an object's state machine (state 0 of the table
 * at 0x00248340). Leaving the state brings the object's pairs in step with "up", entering
 * it with "down" (pair_set_sync_direction); every other message is ignored. */
#define PAIR_SET_SYNC_DIRECTION_VA 0x000F9350u
#define MSG_STATE_ENTER 0x9E7EDF34u
#define MSG_STATE_EXIT  0x37EC8C25u

static void state_sync_pairs(uint32_t self, uint32_t message)
{
    if (message != MSG_STATE_ENTER && message != MSG_STATE_EXIT)
        return;
    const uint32_t up = message == MSG_STATE_EXIT;
    guest_thiscall(PAIR_SET_SYNC_DIRECTION_VA, self, 1, &up);
}

/* thiscall, two arguments (the message, and one never read); ret 8. No result: the state
 * machine's tick (0x0004C920) overwrites eax after both messages handled here. */
void containers_glue_state_sync_pairs(void)
{
    state_sync_pairs(g_ecx, guest_arg(0));
    guest_return(8);
}


/* 0x000FC120: one step of an object easing a value toward its target and
 * handing the matching blend to the pair set. Per call (SSE single):
 *   progress = (target - progress) * rate + progress
 * and the edge value chosen by the mode (modes 0 and 1: edge[0]; 2 and 3:
 * edge[1]; other modes do nothing more) is moved to progress -- when it is
 * more than 0.01 away (scalar_abs, called out), else nothing more happens. Then
 * the four blend values are reset to the four source values and the one the
 * mode names is overwritten by interpolating its source pair with progress:
 *   mode 0: blend[0] = (source[2] - source[0]) * (1 - progress) + source[0]
 *   mode 1: blend[2] = (source[2] - source[0]) * progress + source[0]
 *   mode 2: blend[1] = (source[3] - source[1]) * (1 - progress) + source[1]
 *   mode 3: blend[3] = (source[3] - source[1]) * progress + source[1]
 * and the pair (this, 7) is added to the pair set, checking for it first. */
#define SCALAR_ABS_VA        0x000D41A0u
#define EASE_THRESHOLD_VA    0x00226E38u     /* 0.01f */
#define PAIR_KEY_BLEND_STEP  7u

typedef struct {
    uint8_t  unknown_0x00[0x80];
    float    edge[2];            /* +0x80 */
    uint8_t  unknown_0x88[0xC0 - 0x88];
    float    blend[4];           /* +0xC0 */
    uint8_t  unknown_0xD0[0xFC - 0xD0];
    float    source[4];          /* +0xFC */
    uint8_t  unknown_0x10C[0x14C - 0x10C];
    uint32_t mode;               /* +0x14C */
    float    progress;           /* +0x150 */
    float    target;             /* +0x154 */
    float    rate;               /* +0x158 */
} EaseBlend;
_Static_assert(offsetof(EaseBlend, edge) == 0x80 && offsetof(EaseBlend, blend) == 0xC0
               && offsetof(EaseBlend, source) == 0xFC && offsetof(EaseBlend, mode) == 0x14C
               && offsetof(EaseBlend, rate) == 0x158, "EaseBlend layout");

static void ease_blend_step(uint32_t self_va)
{
    EaseBlend *o = GUEST(EaseBlend, self_va);
    float t = (o->target - o->progress) * o->rate + o->progress;
    o->progress = t;
    if (o->mode > 3)
        return;
    float *edge = &o->edge[o->mode / 2];             /* modes 0, 1 and 2, 3 */
    float gap = *edge - t, *src = o->source;
    uint32_t gap_bits;
    memcpy(&gap_bits, &gap, sizeof gap_bits);
    guest_thiscall(SCALAR_ABS_VA, self_va, 1, &gap_bits);
    if (!(guest_pop_st0() > *GUEST(const float, EASE_THRESHOLD_VA)))
        return;
    *edge = t;
    memcpy(o->blend, o->source, sizeof o->blend);
    switch (o->mode) {
    case 0: o->blend[0] = (src[2] - src[0]) * (1.0f - t) + src[0]; break;
    case 1: o->blend[2] = (src[2] - src[0]) * t + src[0]; break;
    case 2: o->blend[1] = (src[3] - src[1]) * (1.0f - t) + src[1]; break;
    case 3: o->blend[3] = (src[3] - src[1]) * t + src[1]; break;
    }
    pair_set_add(self_va, PAIR_KEY_BLEND_STEP, 1);
}

void containers_glue_ease_blend_step(void)
{
    ease_blend_step(g_ecx);
    guest_return(0);
}

int containers_writes_ease_blend_step(GuestRange *out, int max)
{
    int n = containers_writes_pair_set_add(out, max);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(EaseBlend, edge), sizeof(float[2]));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(EaseBlend, blend), sizeof(float[4]));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(EaseBlend, progress), sizeof(float));
}


/* 0x0012ADC0: attribute `key` of the parent (+0x04), or 0. Like
 * node_attribute_4, it checks the key is present and then calls
 * attribute_lookup -- with the key's own stack slot as the out pointer, so
 * that slot is left holding the value. */
void containers_glue_parent_attribute(void)
{
    uint32_t table = GUEST_U32(g_ecx + 4), key = guest_arg(0);
    int32_t count = (int32_t)GUEST_U32(table + 0x34);
    const Attribute *a = GUEST(Attribute, GUEST_U32(table + 0x30));
    g_eax = 0;
    for (int32_t i = 0; i < count; i++)
        if (a[i].key == key) {
            GUEST_U32(g_esp + 4) = attribute_lookup(GUEST(AttributeTable, table), key);
            g_eax = GUEST_U32(g_esp + 4);
            break;
        }
    guest_return(4);
}

/* ------------------------------------------------- a priority queue */

/* A binary max-heap of 8-byte {float key, value} entries, 1-based: count at
 * +0x00, entries at +0x08 (entry 0 unused, or a sentinel). Its compares are
 * x87 fcomp + fnstsw, and they leave the x87 condition codes (and here and
 * there eax) as the original does. */
typedef struct { float key; uint32_t value; } HeapEntry;

typedef struct {
    uint32_t count;              /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t entries;            /* +0x08  HeapEntry[], 1-based */
} Heap;
_Static_assert(offsetof(Heap, entries) == 8, "Heap layout");

static HeapEntry *heap_at(const Heap *h, int32_t i) { return &GUEST(HeapEntry, h->entries)[i]; }

/* 0x000AC230: put {key, *value} at index i, moving it up past every parent
 * whose key is smaller (an equal or unordered parent stops it). The key is
 * stored through the x87 (loaded and stored as float). Returns the entry
 * array. */
static void heap_sift_up(Heap *self, int32_t i, const uint32_t *value, float key)
{
    int32_t parent = i >> 1;
    while (x87_compare(heap_at(self, parent)->key, key) == X87_C0) {   /* parent < key */
        *heap_at(self, i) = *heap_at(self, parent);
        i = parent;
        parent >>= 1;
    }
    heap_at(self, i)->key = (float)(double)key;
    heap_at(self, i)->value = *value;
}

void containers_glue_heap_sift_up(void)
{
    Heap *h = GUEST(Heap, g_ecx);
    heap_sift_up(h, (int32_t)guest_arg(0), GUEST(uint32_t, guest_arg(1)), *GUEST(float, g_esp + 12));
    g_eax = h->entries;
    guest_return(12);
}

int containers_writes_heap_sift_up(GuestRange *out, int max)
{
    int32_t i = (int32_t)guest_arg(0), parent = i >> 1;
    float key = *GUEST(float, g_esp + 12);
    int n = 0, steps = 0;
    if (add_range(out, &n, max, GUEST_U32(g_ecx + 8) + 8u * (uint32_t)i, 8)) return -1;
    while (heap_at(GUEST(Heap, g_ecx), parent)->key < key && steps++ < 32) {   /* the path it moves along */
        if (add_range(out, &n, max, GUEST_U32(g_ecx + 8) + 8u * (uint32_t)parent, 8)) return -1;
        parent >>= 1;
    }
    return steps >= 32 ? -1 : n;
}

/* 0x000AC190: remove the top entry: the last entry moves to the top, the
 * count drops, and it sinks below each larger child (the right child is
 * taken when the left one's key is smaller). eax is left as the original
 * leaves it: count & ~1 when nothing sinks, count >> 1 when the loop runs
 * out, otherwise the x87 status word of the compare that stopped it over
 * the upper half of whatever eax held. */
static uint32_t heap_pop(Heap *self)
{
    uint32_t *count = &self->count;
    HeapEntry last = *heap_at(self, (int32_t)*count), saved;
    int32_t i = 1, child;
    uint32_t eax;
    *heap_at(self, 1) = last;
    *count -= 1;
    saved = *heap_at(self, 1);
    eax = *count & ~1u;
    if ((int32_t)eax >= 2) {
        for (;;) {
            child = 2 * i;
            eax = *count;
            if (child < (int32_t)*count) {
                eax = self->entries + (uint32_t)child * (uint32_t)sizeof(HeapEntry);
                if (x87_compare(heap_at(self, child)->key, heap_at(self, child + 1)->key) == X87_C0)
                    child++;                         /* left < right: take the right */
            }
            if (!(x87_compare(saved.key, heap_at(self, child)->key) & X87_C0)) {
                eax = (eax & 0xFFFF0000u) | x87_status_word();
                break;                               /* saved >= child: it stays here */
            }
            *heap_at(self, i) = *heap_at(self, child);
            eax = (uint32_t)((int32_t)*count >> 1);
            i = child;
            if (child > (int32_t)eax)
                break;
        }
    }
    *heap_at(self, i) = saved;
    return eax;
}

void containers_glue_heap_pop(void)
{
    g_eax = heap_pop(GUEST(Heap, g_ecx));
    guest_return(0);
}

int containers_writes_heap_pop(GuestRange *out, int max)
{
    /* the count, then the entries along the path down from the top: replay
     * the path read-only */
    int32_t count = (int32_t)GUEST_U32(g_ecx) - 1, i = 1, child;
    float key = heap_at(GUEST(Heap, g_ecx), count + 1)->key;
    int n = 0;
    if (add_range(out, &n, max, g_ecx, 4)) return -1;
    if (add_range(out, &n, max, GUEST_U32(g_ecx + 8) + 8, 8)) return -1;
    if ((count & ~1) >= 2) {
        for (int steps = 0; steps < 32; steps++) {
            child = 2 * i;
            if (child < count && heap_at(GUEST(Heap, g_ecx), child)->key < heap_at(GUEST(Heap, g_ecx), child + 1)->key)
                child++;
            if (!(key < heap_at(GUEST(Heap, g_ecx), child)->key || key != key || heap_at(GUEST(Heap, g_ecx), child)->key != heap_at(GUEST(Heap, g_ecx), child)->key))
                return n;
            if (add_range(out, &n, max, GUEST_U32(g_ecx + 8) + 8u * (uint32_t)child, 8)) return -1;
            i = child;
            if (child > count >> 1) return n;
        }
        return -1;
    }
    return n;
}

/* ---------------------------------------------------------------- SlotPool */

/* The process-wide slot allocator, reached through one global pointer rather
 * than an argument; the layouts are in types/slot_pool.h. 0x000D87A0 takes a
 * slot, 0x000D8850 stamps one on an object, and 0x000D8660 returns one. */

static uint32_t slot_pool_va(void) { return GUEST_U32(SLOT_POOL_VA); }
static SlotPool *slot_pool(void) { return GUEST(SlotPool, slot_pool_va()); }

/* 0x000D8660. Return the slot `link` points on to, and drop the object's own
 * links: the named slot is zeroed (a free slot reads as 0) and pushed on the
 * free stack, the object's two link slots go to 0, and the live count falls
 * by one.
 *
 * Kept: when the free stack is already full the slot is still zeroed but not
 * recorded, so it is lost until the pool next rebuilds its stack by scanning
 * the blocks (0x000D87A0). */
static void slot_pool_release(SlotPool *pool, SlotLink *link)
{
    uint32_t slot = link->next_slot;
    *GUEST(uint32_t, slot) = 0;
    if (pool->free_count < pool->free_capacity)
        GUEST(uint32_t, pool->free_slots)[pool->free_count++] = slot;
    link->serial = 0;
    link->next_slot = 0;
    pool->live--;
}

void containers_glue_slot_pool_release(void)
{
    uint32_t link_va = guest_arg(0);
    slot_pool_release(slot_pool(), GUEST(SlotLink, link_va));
    g_eax = link_va;               /* eax still holds the argument */
    guest_return(4);
}

int containers_writes_slot_pool_release(GuestRange *out, int max)
{
    uint32_t link_va = guest_arg(0);
    uint32_t pool_va = slot_pool_va();
    SlotPool *pool = GUEST(SlotPool, pool_va);
    uint32_t slot = GUEST(const SlotLink, link_va)->next_slot;
    int n = 0;
    if (add_range(out, &n, max, link_va, 8)) return -1;
    if (add_range(out, &n, max, slot, 4)) return -1;
    if (pool->free_count < pool->free_capacity)
        if (add_range(out, &n, max, pool->free_slots + 4u * pool->free_count, 4))
            return -1;
    if (add_range(out, &n, max, pool_va + 0x44u, 8)) return -1;
    return n;
}

/* ---------------------------------------------------------------- take side */

#define SLOT_POOL_GROW_VA     0x000D8700u  /* allocates a block and stacks its slots */
#define SLOT_POOL_SPARE_MIN   0x20u        /* spare slots below which a block is bought */

static uint32_t slot_pool_pop(SlotPool *pool)
{
    pool->free_count--;
    return GUEST(uint32_t, pool->free_slots)[pool->free_count];
}

/* Slots that exist but are not on the free stack and not handed out. Unsigned
 * on purpose, because the original compares it unsigned: a block_count or
 * slots_per_block that had gone negative comes out as an enormous spare and
 * takes the rebuild branch rather than the buy-a-block one. */
static uint32_t slot_pool_spare(const SlotPool *pool)
{
    return pool->block_count * pool->slots_per_block - pool->live;
}

/* Refill the free stack by walking every block and pushing the address of each
 * slot that reads 0. Stops early once the stack is exactly full: the scan
 * would be pointless after that, and `full` is only ever tested for equality,
 * so a stack that somehow overflows would be scanned forever. */
static void slot_pool_rebuild(SlotPool *pool, uint32_t pool_va)
{
    /* the list is threaded through the pool's own field, so that field's
     * address is both head and tail sentinel */
    const uint32_t sentinel = pool_va + (uint32_t)offsetof(SlotPool, block_list);
    uint32_t *stack = GUEST(uint32_t, pool->free_slots);
    uint32_t node = pool->block_list;
    int full = 0;

    pool->rebuild_scans++;
    while (node != sentinel) {
        const SlotBlock *blk = GUEST(SlotBlock, node);
        if (full)
            break;
        for (int32_t i = 0; i < (int32_t)pool->slots_per_block && !full; i++) {
            uint32_t slot_va = GUEST_U32(blk->chunk + SLOT_CHUNK_SLOTS) + 4u * (uint32_t)i;
            if (GUEST_U32(slot_va) != 0)
                continue;
            if (pool->free_count < pool->free_capacity)
                stack[pool->free_count++] = slot_va;
            full = pool->free_count == pool->free_capacity;
        }
        node = blk->next;
    }
}

/* 0x000D87A0. Hand out one slot, returning its address.
 *
 * The ordinary case is a pop from the free stack. With the stack empty the
 * pool picks between two recoveries: if fewer than SLOT_POOL_SPARE_MIN slots
 * are unaccounted for it buys another block (0x000D8700, which stacks the new
 * slots as it links them); otherwise the slots are all there but untracked,
 * and it rebuilds the stack by scanning the blocks. Both roads end in the
 * same pop. */
static uint32_t slot_pool_take(SlotPool *pool, uint32_t pool_va)
{
    if (pool->free_count != 0) {
        pool->takes_from_stack++;
        return slot_pool_pop(pool);
    }
    if (slot_pool_spare(pool) < SLOT_POOL_SPARE_MIN) {
        guest_call(SLOT_POOL_GROW_VA, pool_va, 0, 0, NULL);
    } else {
        slot_pool_rebuild(pool, pool_va);
    }
    return slot_pool_pop(pool);
}

void containers_glue_slot_pool_take(void)
{
    uint32_t pool_va = g_ecx;
    g_eax = slot_pool_take(GUEST(SlotPool, pool_va), pool_va);
    guest_return(0);
}

int containers_writes_slot_pool_take(GuestRange *out, int max)
{
    uint32_t pool_va = g_ecx;
    SlotPool *pool = GUEST(SlotPool, pool_va);
    int n = 0;
    /* free_count, live, live_peak and the two counters, declared as one block */
    if (add_range(out, &n, max, pool_va + 0x44u, 0x14)) return -1;
    if (pool->free_count != 0)
        return n;                       /* the pop only touches the stack top */
    if (slot_pool_spare(pool) >= SLOT_POOL_SPARE_MIN) {
        /* the rebuild rewrites the whole stack; add_range fails the call over
         * rather than let it run twice over more than `max` ranges */
        if (add_range(out, &n, max, pool->free_slots, 4u * pool->free_capacity))
            return -1;
        return n;
    }
    return -1;                          /* growing writes a whole new block */
}

/* 0x000D88A0 (from 0x00104880), 0x000D8920 (from 0x00104980): construct and destroy the slot pool. A new one
 * has a name, an empty list of blocks, a stack of `capacity` free slots (one block's worth when 0) and buys its
 * first block at once. */
#define SLOT_POOL_NAME_COPY_VA    0x000D52A0u   /* registers: to, from; (bytes) */
#define SLOT_POOL_ALLOC_VA        0x0006B6F0u   /* cdecl (bytes) */
#define SLOT_POOL_FREE_VA         0x0006B710u   /* cdecl (block) */
#define SLOT_POOL_BLOCKS_FREE_VA  0x000D86A0u   /* thiscall (first, end): takes them off the list and frees them */
#define SLOT_POOL_LIST_ERASE_VA   0x000FACE0u   /* thiscall (where the end goes, first, end) */
enum { SLOT_POOL_NAME_BYTES = 0x20 };
typedef struct {
    uint32_t next, prev;         /* +0x00  the list itself when empty */
    uint32_t unknown_0x08;       /* +0x08 */
    uint32_t link_offset;        /* +0x0C  where in a block its links are */
    uint32_t count;              /* +0x10  SlotPool.block_count */
} SlotBlockList;
_Static_assert(offsetof(SlotPool, block_list) + offsetof(SlotBlockList, count) == offsetof(SlotPool, block_count),
               "SlotBlockList layout");

static void slot_pool_construct(uint32_t pool_va, uint32_t name, uint32_t slots_per_block, uint32_t capacity)
{
    static const uint32_t k_name_bytes = SLOT_POOL_NAME_BYTES;
    SlotPool *pool = GUEST(SlotPool, pool_va);
    const uint32_t list_va = pool_va + (uint32_t)offsetof(SlotPool, block_list);
    *GUEST(uint8_t, pool_va) = 0;
    *GUEST(SlotBlockList, list_va) = (SlotBlockList){ list_va, list_va, 0, 0, 0 };
    pool->rebuild_scans = 0;
    pool->takes_from_stack = 0;
    pool->live_peak = 0;
    pool->live = 0;
    guest_call(SLOT_POOL_NAME_COPY_VA, pool_va, name, 1, &k_name_bytes);
    pool->slots_per_block = slots_per_block;
    pool->free_capacity = capacity ? capacity : slots_per_block;
    const uint32_t bytes = pool->free_capacity * (uint32_t)sizeof(uint32_t);
    pool->free_slots = guest_call(SLOT_POOL_ALLOC_VA, 0, 0, 1, &bytes);
    pool->next_serial = 1;
    pool->free_count = 0;
    guest_thiscall(SLOT_POOL_GROW_VA, pool_va, 0, NULL);
}

/* (Before all else the original walks round the list and uses nothing of it.) `end_va`: room for the end the
 * erase gives back, which is not looked at. */
static void slot_pool_destroy(uint32_t pool_va, uint32_t end_va)
{
    const uint32_t list_va = pool_va + (uint32_t)offsetof(SlotPool, block_list);
    const SlotBlockList *list = GUEST(const SlotBlockList, list_va);
    const uint32_t blocks[2] = { list->next, list_va };
    guest_thiscall(SLOT_POOL_BLOCKS_FREE_VA, list_va, 2, blocks);
    guest_call(SLOT_POOL_FREE_VA, 0, 0, 1, &GUEST(const SlotPool, pool_va)->free_slots);
    const uint32_t rest[3] = { end_va, list->next, list_va };
    guest_thiscall(SLOT_POOL_LIST_ERASE_VA, list_va, 3, rest);
}

/* thiscall (name, slots per block, capacity); ret 0xC; two saved registers; eax = the pool */
void containers_glue_slot_pool_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, name = guest_arg(0), slots = guest_arg(1), capacity = guest_arg(2);
    g_esp = entry - 8u;
    slot_pool_construct(self, name, slots, capacity);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}

/* thiscall; plain ret; a word of its own and two saved registers; the caller reads no result */
void containers_glue_slot_pool_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    slot_pool_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* three allocations in a row, or two frees for every block and one more */
int containers_writes_decline_slot_pool_life(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x000D8850. Give `link`'s object a slot of its own: take one, stamp it with
 * the pool's next serial, and record the pair on the object. The serial is
 * what makes a slot read as owned -- a free slot is one that still reads 0 --
 * and the counter steps over 0 by wrapping -1 back to 1.
 *
 * Kept: the original re-reads the serial it has just stored and compares it
 * with the counter it took that serial from, which are the same value unless
 * the slot aliased the pool. Reading it back rather than reusing the local is
 * what keeps that case honest. */
static void slot_pool_acquire(SlotPool *pool, uint32_t pool_va, SlotLink *link)
{
    uint32_t serial = pool->next_serial;
    uint32_t slot = slot_pool_take(pool, pool_va);

    link->serial = serial;
    link->next_slot = slot;
    *GUEST(uint32_t, slot) = serial;
    pool->live++;

    uint32_t stamped = link->serial;
    pool->next_serial = stamped == (uint32_t)-1 ? 1u : stamped + 1u;
    if (pool->live > pool->live_peak)
        pool->live_peak = pool->live;
}

void containers_glue_slot_pool_acquire(void)
{
    uint32_t pool_va = g_ecx;
    SlotPool *pool = GUEST(SlotPool, pool_va);
    slot_pool_acquire(pool, pool_va, GUEST(SlotLink, guest_arg(0)));
    g_eax = pool->live;
    guest_return(4);
}

/* Everything an acquire writes, given the pool it runs on and the link it
 * stamps: the link pair, the serial counter, the live/peak/counters block, and
 * the slot take lands on. Returns -1 when take would land on a slot that
 * cannot be predicted without running it -- a rebuild or a new block. */
static int slot_pool_acquire_writes(GuestRange *out, int max, uint32_t pool_va,
                                    uint32_t link_va, int n)
{
    SlotPool *pool = GUEST(SlotPool, pool_va);
    if (add_range(out, &n, max, link_va, 8)) return -1;
    if (add_range(out, &n, max, pool_va + 0x28u, 4)) return -1;
    if (add_range(out, &n, max, pool_va + 0x44u, 0x14)) return -1;
    if (pool->free_count == 0)
        return -1;
    if (add_range(out, &n, max,
                  GUEST_U32(pool->free_slots + 4u * (pool->free_count - 1u)), 4))
        return -1;
    return n;
}

int containers_writes_slot_pool_acquire(GuestRange *out, int max)
{
    return slot_pool_acquire_writes(out, max, g_ecx, guest_arg(0), 0);
}
/* 0x00111590. The destructor: hand the object's slot back to the pool, then
 * poison the state word so anything still holding the object reads
 * 0xDEADBEEF. Restoring the vtable first is what the compiler emits in every
 * destructor, so a base's destructor cannot be reached through a half-
 * destroyed object. */
static void slot_object_destroy(SlotObject *obj)
{
    obj->vtable = SLOT_OBJECT_VTABLE;
    slot_pool_release(slot_pool(), &obj->link);
    obj->state = SLOT_OBJECT_DEAD;
}

void containers_glue_slot_object_destroy(void)
{
    slot_object_destroy(GUEST(SlotObject, g_ecx));
    g_eax = g_ecx + 8u;            /* eax holds &obj->link, as the callee left it */
    guest_return(0);
}

/* 0x00111620. The constructor: mark the object alive, clear its link pair, and
 * let the pool stamp a serial on it. The zeroes are not redundant -- acquire
 * overwrites both fields, but they are what the object holds if acquire's
 * take ever hands back without writing. */
static void slot_object_construct(SlotObject *obj, uint32_t pool_va)
{
    obj->vtable = SLOT_OBJECT_VTABLE;
    obj->state = SLOT_OBJECT_ALIVE;
    obj->link.serial = 0;
    obj->link.next_slot = 0;
    slot_pool_acquire(slot_pool(), pool_va, &obj->link);
}

void containers_glue_slot_object_construct(void)
{
    uint32_t obj_va = g_ecx;
    slot_object_construct(GUEST(SlotObject, obj_va), slot_pool_va());
    g_eax = obj_va;                      /* the original hands back the object */
    guest_return(0);
}

int containers_writes_slot_object_construct(GuestRange *out, int max)
{
    int n = 0;
    /* vtable, state word and the link pair, in one range */
    if (add_range(out, &n, max, g_ecx, 16)) return -1;
    return slot_pool_acquire_writes(out, max, slot_pool_va(),
                                    g_ecx + (uint32_t)offsetof(SlotObject, link), n);
}

/* 0x0005A780: construct an object of the class 0x0022A438 (the game's is at 0x00248090): a slot object with ten
 * empty records and two parts of its own class, which joins a list of the world's. The last word of each
 * record is made from a byte and three bytes nobody set, as they come off the stack (kept). */
#define VTABLE_22A438           0x0022A438u
#define PART_2302A0_INIT_VA     0x000A95B0u    /* both: thiscall () */
#define PART_2302B4_INIT_VA     0x000A9C30u
#define SLOT_OBJECT_INIT_VA     0x00111620u
enum { TIMED_RECORDS = 10 };
typedef struct { uint32_t words[5], last; } TimedRecord;
typedef struct {
    SlotObject  base;
    TimedRecord record[TIMED_RECORDS];         /* +0x10 */
    uint8_t     part_a[0xAC];                  /* +0x100 */
    uint8_t     part_b[0x32C];                 /* +0x1AC */
    uint32_t    zero_0x4D8[2];
} TimedTable;
typedef struct { uint8_t unknown_0x0000[0x30E8]; ValueList objects; } TimedTableWorld;     /* +0x30E8 */
_Static_assert(offsetof(TimedTable, record) == 0x10, "TimedTable layout");
_Static_assert(offsetof(TimedTable, part_b) == 0x1AC, "TimedTable layout");
_Static_assert(sizeof(TimedTable) == 0x4E0, "TimedTable size");
_Static_assert(offsetof(TimedTableWorld, objects) == 0x30E8, "TimedTableWorld layout");

static uint32_t timed_table_world_list(void) { return world_va() + (uint32_t)offsetof(TimedTableWorld, objects); }

static void timed_table_construct(uint32_t self, uint32_t unset_bytes)
{
    TimedTable *table = GUEST(TimedTable, self);
    const TimedRecord empty = { { 0 }, unset_bytes & ~0xFFu };
    guest_thiscall(SLOT_OBJECT_INIT_VA, self, 0, NULL);
    table->base.vtable = VTABLE_22A438;
    guest_thiscall(PART_2302A0_INIT_VA, self + (uint32_t)offsetof(TimedTable, part_a), 0, NULL);
    guest_thiscall(PART_2302B4_INIT_VA, self + (uint32_t)offsetof(TimedTable, part_b), 0, NULL);
    table->zero_0x4D8[0] = 0;
    table->zero_0x4D8[1] = 0;
    for (int i = 0; i < TIMED_RECORDS; i++)
        table->record[i] = empty;
    list_add_unique(timed_table_world_list(), self);
}

/* thiscall, plain ret; six words of locals (the unset one is the highest) and three saved registers; the
 * object is the result */
void containers_glue_timed_table_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, unset_bytes = GUEST_U32(entry - 4u);
    g_esp = entry - 36u;
    timed_table_construct(self, unset_bytes);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* what constructing the slot object writes, the object, the list and the link it takes */
int containers_writes_timed_table_construct(GuestRange *out, int max)
{
    const uint32_t head = timed_table_world_list();
    const ValueList *list = GUEST(const ValueList, head);
    int n = containers_writes_slot_object_construct(out, max);
    if (n < 0)
        return -1;
    n = add_write_range(out, max, n, g_ecx, sizeof(TimedTable));
    n = add_write_range(out, max, n, head, sizeof(ValueList));
    n = add_write_range(out, max, n, list->free_list, sizeof(ListNode));
    return add_write_range(out, max, n, list->sentinel.prev, sizeof(uint32_t));
}

/* The slot object's constructor above, called by the classes built on it. */
#define SLOT_OBJECT_CONSTRUCT_VA 0x00111620u

/* What constructing a slot object of `size` bytes writes: the object, and what giving it
 * its slot changes in the pool (-1 when the pool's free stack is empty, as there). */
static int slot_object_construct_ranges(GuestRange *out, int max, uint32_t self, uint32_t size)
{
    int n = add_write_range(out, max, 0, self, size);
    if (n < 0)
        return -1;
    return slot_pool_acquire_writes(out, max, slot_pool_va(), self + (uint32_t)offsetof(SlotObject, link), n);
}

/* 0x00070DB0: construct the game's one object of the class with the vtable at 0x0022BB38,
 * in the storage the pointer at 0x00248A10 names: a slot object with its own vtable.
 * Nothing when the pointer is 0. Returns the object. */
#define OBJECT_248A10_HOLDER_VA 0x00248A10u
#define VTABLE_22BB38 0x0022BB38u

static uint32_t construct_object_248a10(void)
{
    uint32_t object = GUEST_U32(OBJECT_248A10_HOLDER_VA);
    if (object) {
        guest_thiscall(SLOT_OBJECT_CONSTRUCT_VA, object, 0, NULL);
        GUEST(SlotObject, object)->vtable = VTABLE_22BB38;
    }
    return object;
}

/* no arguments; one saved register below the call. eax ends as the object (the
 * constructor's result), and is the caller's own when there is none. */
void containers_glue_construct_object_248a10(void)
{
    uint32_t entry = g_esp, eax = g_eax, object;
    g_esp = entry - 4u;
    object = construct_object_248a10();
    g_eax = object ? object : eax;
    g_esp = entry;
    guest_return(0);
}

int containers_writes_construct_object_248a10(GuestRange *out, int max)
{
    uint32_t object = GUEST_U32(OBJECT_248A10_HOLDER_VA);
    return object ? slot_object_construct_ranges(out, max, object, sizeof(SlotObject)) : 0;
}

/* 0x00070DD0: destroy that object again, leaving its storage. The method is its class's:
 * objects_writes_decline. */
#define DESTROY_ONLY 0u              /* 1 would free the storage too */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t destroy; } SlotObjectClass;    /* +0x24: (how) */
_Static_assert(offsetof(SlotObjectClass, destroy) == 0x24, "SlotObjectClass layout");

static void destroy_object_248a10(void)
{
    const uint32_t object = GUEST_U32(OBJECT_248A10_HOLDER_VA), how = DESTROY_ONLY;
    guest_thiscall(GUEST(const SlotObjectClass, GUEST(const SlotObject, object)->vtable)->destroy, object, 1, &how);
}

void containers_glue_destroy_object_248a10(void)   /* no arguments, plain ret; no result */
{
    destroy_object_248a10();
    guest_return(0);
}

/* 0x00114AD0: construct an object of the class with the vtable at 0x002363D0: a slot
 * object, then the argument, a zero and a 1. Returns the object. */
#define VTABLE_2363D0 0x002363D0u

typedef struct {
    SlotObject base;             /* +0x00 */
    uint32_t   argument;         /* +0x10 */
    uint32_t   zero_0x14;        /* +0x14 */
    float      one_0x18;         /* +0x18 */
} SlotObject2363D0;
_Static_assert(offsetof(SlotObject2363D0, argument) == 0x10, "SlotObject2363D0 layout");
_Static_assert(sizeof(SlotObject2363D0) == 0x1C, "SlotObject2363D0 layout");

static uint32_t construct_2363d0(uint32_t self, uint32_t argument)
{
    SlotObject2363D0 *o = GUEST(SlotObject2363D0, self);
    guest_thiscall(SLOT_OBJECT_CONSTRUCT_VA, self, 0, NULL);
    o->argument = argument;
    o->base.vtable = VTABLE_2363D0;
    o->zero_0x14 = 0;
    o->one_0x18 = 1.0f;
    return self;
}

/* thiscall, one argument; ret 4; one saved register below the call; eax = the object */
void containers_glue_construct_2363d0(void)
{
    uint32_t entry = g_esp, argument = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = construct_2363d0(g_ecx, argument);
    g_esp = entry;
    guest_return(4);
}

int containers_writes_construct_2363d0(GuestRange *out, int max)
{
    return slot_object_construct_ranges(out, max, g_ecx, sizeof(SlotObject2363D0));
}

/* 0x0006C500: construct the slot-owning object with the vtable at 0x0022B658: two empty
 * rings (each its own sentinel) and four cleared fields, then add it to the world's object
 * list (list_add_unique). Returns the object. */
#define VTABLE_22B658 0x0022B658u

typedef struct {
    ListNode sentinel;           /* +0x00  next and prev lead back to the ring itself */
    uint32_t count;              /* +0x0C */
} NodeRing;

typedef struct {
    SlotObject base;             /* +0x00 */
    NodeRing ring_a;             /* +0x10 */
    NodeRing ring_b;             /* +0x20 */
    uint32_t unknown_0x30;
    uint32_t unknown_0x34;
    uint8_t  flag_0x38;
    uint32_t unknown_0x3C;
} SlotObject22B658;
_Static_assert(offsetof(SlotObject22B658, ring_a) == 0x10, "SlotObject22B658 layout");
_Static_assert(offsetof(SlotObject22B658, ring_b) == 0x20, "SlotObject22B658 layout");
_Static_assert(offsetof(SlotObject22B658, flag_0x38) == 0x38, "SlotObject22B658 layout");
_Static_assert(offsetof(SlotObject22B658, unknown_0x3C) == 0x3C, "SlotObject22B658 layout");

typedef struct { uint8_t unknown_0x0000[0x30E8]; ValueList objects; } WorldObjectList;   /* +0x30E8 */
_Static_assert(offsetof(WorldObjectList, objects) == 0x30D8 + LIST_OFFSET, "WorldObjectList layout");

static uint32_t world_object_list(void) { return world_va() + (uint32_t)offsetof(WorldObjectList, objects); }

static void node_ring_init(NodeRing *ring, uint32_t ring_va)
{
    ring->sentinel.value = 0;
    ring->sentinel.next = ring_va;
    ring->sentinel.prev = ring_va;
    ring->count = 0;
}

static void construct_22b658(SlotObject22B658 *o, uint32_t self)
{
    slot_object_construct(&o->base, slot_pool_va());
    o->base.vtable = VTABLE_22B658;
    node_ring_init(&o->ring_a, self + (uint32_t)offsetof(SlotObject22B658, ring_a));
    node_ring_init(&o->ring_b, self + (uint32_t)offsetof(SlotObject22B658, ring_b));
    o->unknown_0x30 = 0;
    o->unknown_0x34 = 0;
    o->flag_0x38 = 0;
    o->unknown_0x3C = 0;
    list_add_unique(world_object_list(), self);
}

/* thiscall, no arguments; eax = this */
void containers_glue_construct_22b658(void)
{
    const uint32_t self = g_ecx;
    construct_22b658(GUEST(SlotObject22B658, self), self);
    g_eax = self;
    guest_return(0);
}

/* the base constructor's ranges (-1 when the slot pool has to grow), the rest of the object,
 * and the list with the node it takes and its old last node */
int containers_writes_construct_22b658(GuestRange *out, int max)
{
    const uint32_t list_va = world_object_list();
    const ValueList *list = GUEST(const ValueList, list_va);
    int n = containers_writes_slot_object_construct(out, max);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SlotObject22B658, ring_a),
                        (uint32_t)(sizeof(SlotObject22B658) - offsetof(SlotObject22B658, ring_a)));
    n = add_write_range(out, max, n, list_va, sizeof(ValueList));
    if (list->free_list)
        n = add_write_range(out, max, n, list->free_list, sizeof(ListNode));
    return add_write_range(out, max, n, list->sentinel.prev, sizeof(uint32_t));
}

int containers_writes_slot_object_destroy(GuestRange *out, int max)
{
    uint32_t obj_va = g_ecx;
    uint32_t pool_va = slot_pool_va();
    SlotPool *pool = GUEST(SlotPool, pool_va);
    uint32_t slot = GUEST(const SlotObject, obj_va)->link.next_slot;
    int n = 0;
    /* the vtable, the state word and both link slots, in one range */
    if (add_range(out, &n, max, obj_va, 16)) return -1;
    /* and everything slot_pool_release writes through the link */
    if (add_range(out, &n, max, slot, 4)) return -1;
    if (pool->free_count < pool->free_capacity)
        if (add_range(out, &n, max, pool->free_slots + 4u * pool->free_count, 4))
            return -1;
    if (add_range(out, &n, max, pool_va + 0x44u, 8)) return -1;
    return n;
}

/* ---------------------------------------------------------------- sorted id arrays */

/* A growable array of ids kept in ascending order (count +0, data +8), as
 * dword_array_erase_b (0x00011C50) treats it. Found under the alien weapon's
 * damage tick. */

/* 0x0006E7D0: where `key` is or would go: a binary search, then one step
 * past a smaller neighbour. *out = that element's address (the data pointer
 * itself for an empty array). Returns `out` (eax). */
static void sorted_ids_lower_bound(uint32_t self, uint32_t out, int32_t key)
{
    int32_t count = (int32_t)GUEST_U32(self);
    uint32_t data = GUEST_U32(self + 8u);
    if (count == 0) {
        GUEST_U32(out) = data;
        return;
    }
    int32_t lo = 0, hi = count - 1, mid = 0;
    while (lo <= hi) {
        mid = (lo + hi) / 2;
        int32_t v = (int32_t)GUEST_U32(data + (uint32_t)mid * 4u);
        if (v > key)
            hi = mid - 1;
        else if (v < key)
            lo = mid + 1;
        else {
            GUEST_U32(out) = data + (uint32_t)mid * 4u;
            return;
        }
    }
    if ((int32_t)GUEST_U32(data + (uint32_t)mid * 4u) < key)
        mid++;
    GUEST_U32(out) = data + (uint32_t)mid * 4u;
}

void containers_glue_sorted_ids_lower_bound(void)
{
    uint32_t out = guest_arg(0);
    sorted_ids_lower_bound(g_ecx, out, (int32_t)GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

int containers_writes_arg0_word(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 4); }

/* 0x0006E970: remove from this array every id that is also in `other`
 * (fastcall: ecx = this, edx = other), walking both in step; each match is
 * erased with dword_array_erase_b, whose end the walk re-reads. */
static void sorted_ids_subtract(uint32_t self, uint32_t other)
{
    uint32_t a = GUEST_U32(self + 8u);
    uint32_t b = GUEST_U32(other + 8u);
    while (a != GUEST_U32(self + 8u) + GUEST_U32(self) * 4u &&
           b != GUEST_U32(other + 8u) + GUEST_U32(other) * 4u) {
        int32_t x = (int32_t)GUEST_U32(a), y = (int32_t)GUEST_U32(b);
        if (y > x)
            a += 4;
        else if (y < x)
            b += 4;
        else {
            dword_array_erase(self, 0, 8, a, a + 4u);
            b += 4;
        }
    }
}

void containers_glue_sorted_ids_subtract(void)
{
    sorted_ids_subtract(g_ecx, g_edx);
    guest_return(0);
}

int containers_writes_sorted_ids_subtract(GuestRange *out, int max)
{
    uint32_t bytes = GUEST_U32(g_ecx) * 4u, va = GUEST_U32(g_ecx + 8u);
    int n = add_write_range(out, max, 0, g_ecx, 4);
    if (bytes > 64u * 1024u)
        return -1;
    while (bytes) {
        uint32_t len = bytes < 512 ? bytes : 512;
        if (n >= max) return -1;
        n = add_write_range(out, max, n, va, len);
        va += len; bytes -= len;
    }
    return n;
}

/* 0x001342B0: the same shift as dword_array_make_room (0x00040890), for an
 * array whose elements follow the count inline (count +0, items from +4).
 * Moves the tail [pos, end) so it starts at `end_pos` instead (this + 4 +
 * count * 4 is the end), then count += (end_pos - pos) / 4. Returns the new
 * count. The first loop fills the new slots (skipping a destination of
 * address 0, kept); the second moves the rest. The tail - n count of the
 * second loop is left in the first argument's stack slot, as scratch. */
typedef struct {
    int32_t  count;              /* +0x00 */
    uint32_t items[1];           /* +0x04: uint32_t[count] */
} InlineDwordArray;
_Static_assert(offsetof(InlineDwordArray, items) == 4, "InlineDwordArray layout");

static uint32_t inline_dword_array_make_room(uint32_t self, uint32_t end_pos, uint32_t pos, uint32_t *end_slot)
{
    InlineDwordArray *a = GUEST(InlineDwordArray, self);
    int32_t idx = a->count;
    int32_t tail = (int32_t)((uint32_t)idx * 4u + 4u - pos + self) >> 2;
    int32_t n = (int32_t)(end_pos - pos) >> 2;
    int32_t rest, fresh;

    if (tail > 0) { rest = tail - n; *end_slot = (uint32_t)rest; }
    else          { *end_slot = 0; rest = 0; }
    fresh = tail > 0 ? tail - rest : 0;
    idx--;
    for (; fresh > 0; fresh--, idx--) {
        uint32_t dst = self + 4u + (uint32_t)(idx + n) * (uint32_t)sizeof(uint32_t);
        if (dst != 0)                   /* placement construct: skips address 0 */
            *GUEST(uint32_t, dst) = a->items[idx];
    }
    for (; rest > 0; rest--, idx--)
        a->items[idx + n] = a->items[idx];
    a->count += n;
    return (uint32_t)a->count;
}

void containers_glue_inline_make_room(void)
{
    g_eax = inline_dword_array_make_room(g_ecx, guest_arg(0), guest_arg(1), GUEST(uint32_t, g_esp + 4));
    guest_return(8);
}

int containers_writes_inline_make_room(GuestRange *out, int max)
{
    InlineDwordArray *a = GUEST(InlineDwordArray, g_ecx);
    uint32_t end_pos = guest_arg(0), pos = guest_arg(1);
    int32_t tail = (int32_t)((uint32_t)a->count * 4u + 4u - pos + g_ecx) >> 2;
    int32_t n = (int32_t)(end_pos - pos) >> 2, moves;
    int k = 0;
    if (add_range(out, &k, max, g_ecx, 4)) return -1;
    if (add_range(out, &k, max, g_esp + 4u, 4)) return -1;
    moves = 0;
    if (tail > 0) {                     /* fresh + rest, as the loops count them */
        int32_t rest = tail - n, fresh = tail - rest;
        moves = (fresh > 0 ? fresh : 0) + (rest > 0 ? rest : 0);
    }
    if (moves > 0) {
        if (add_range(out, &k, max, g_ecx + 4u + (uint32_t)(a->count + n - moves) * 4u,
                      (uint32_t)moves * 4u)) return -1;
    }
    return k;
}

/* 0x000F8DE0: append a value to an inline dword array (count +0, items from +4): room
 * for one more is made at the end (inline_dword_array_make_room, which then only adds 1
 * to the count) and the value stored in it, unless that address is 0 (kept). The new
 * element's address goes to the output pointer. */
static uint32_t inline_dword_array_append(uint32_t self, uint32_t value)
{
    uint32_t end = self + (uint32_t)offsetof(InlineDwordArray, items) +
                   GUEST(const InlineDwordArray, self)->count * (uint32_t)sizeof(uint32_t);
    uint32_t scratch;                   /* make_room's scratch slot */

    inline_dword_array_make_room(self, end + (uint32_t)sizeof(uint32_t), end, &scratch);
    if (end != 0)
        *GUEST(uint32_t, end) = value;
    return end;
}

/* thiscall, (output pointer, value); eax = the output pointer, which receives the new
 * element's address */
void containers_glue_inline_dword_array_append(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint32_t, out) = inline_dword_array_append(g_ecx, guest_arg(1));
    g_eax = out;
    guest_return(8);
}

int containers_writes_inline_dword_array_append(GuestRange *out, int max)
{
    uint32_t end = g_ecx + (uint32_t)offsetof(InlineDwordArray, items) +
                   GUEST(const InlineDwordArray, g_ecx)->count * (uint32_t)sizeof(uint32_t);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(int32_t));
    n = add_write_range(out, max, n, end, sizeof(uint32_t));
    return add_write_range(out, max, n, guest_arg(0), sizeof(uint32_t));
}

/* 0x00134340: append a value to an inline dword array like inline_dword_array_append, but
 * the value is read through a pointer, after the room is made. The new element's address
 * goes to the output pointer. (thiscall, (output pointer, value pointer); returns the output pointer) */
static uint32_t inline_dword_array_append_from(uint32_t self, uint32_t value_ptr)
{
    uint32_t end = self + (uint32_t)offsetof(InlineDwordArray, items) +
                   GUEST(const InlineDwordArray, self)->count * (uint32_t)sizeof(uint32_t);
    uint32_t scratch;                   /* make_room's scratch slot */

    inline_dword_array_make_room(self, end + (uint32_t)sizeof(uint32_t), end, &scratch);
    if (end != 0)                       /* placement construct: skips address 0 */
        *GUEST(uint32_t, end) = *GUEST(const uint32_t, value_ptr);
    return end;
}

void containers_glue_inline_dword_array_append_from(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint32_t, out) = inline_dword_array_append_from(g_ecx, guest_arg(1));
    g_eax = out;
    guest_return(8);
}

/* 0x00134450: the address of a value in the inline dword array at +0x3A78 of the object,
 * appending it first when it is not there. */
typedef struct {
    uint8_t unknown_0x00[0x3A78];
    InlineDwordArray ids;        /* +0x3A78 */
} InlineIdsOwner;
_Static_assert(offsetof(InlineIdsOwner, ids) == 0x3A78, "InlineIdsOwner layout");

static uint32_t inline_ids_find_or_append(uint32_t owner, uint32_t value)
{
    uint32_t array = owner + (uint32_t)offsetof(InlineIdsOwner, ids);
    uint32_t p = array + (uint32_t)offsetof(InlineDwordArray, items);
    uint32_t end = p + GUEST(const InlineDwordArray, array)->count * (uint32_t)sizeof(uint32_t);

    for (; p != end; p += (uint32_t)sizeof(uint32_t))
        if (*GUEST(const uint32_t, p) == value)
            return p;
    return inline_dword_array_append(array, value);
}

void containers_glue_inline_ids_find_or_append(void)
{
    g_eax = inline_ids_find_or_append(g_ecx, guest_arg(0));
    guest_return(4);
}

int containers_writes_inline_ids_find_or_append(GuestRange *out, int max)
{
    uint32_t array = g_ecx + (uint32_t)offsetof(InlineIdsOwner, ids);
    uint32_t end = array + (uint32_t)offsetof(InlineDwordArray, items) +
                   GUEST(const InlineDwordArray, array)->count * (uint32_t)sizeof(uint32_t);
    int n = add_write_range(out, max, 0, array, sizeof(int32_t));
    return add_write_range(out, max, n, end, sizeof(uint32_t));
}

/* 0x001344C0: take a value out of the inline dword array at +0x3A78 of the object, closing
 * the gap (the erase of 0x00133F50). Returns the new count, or, when the value is not there,
 * the address past the last item (kept). */
static uint32_t inline_ids_position(uint32_t array, uint32_t value, uint32_t *end_out)
{
    uint32_t p = array + (uint32_t)offsetof(InlineDwordArray, items);
    const uint32_t end = p + (uint32_t)GUEST(const InlineDwordArray, array)->count * (uint32_t)sizeof(uint32_t);

    while (p != end && *GUEST(const uint32_t, p) != value)
        p += (uint32_t)sizeof(uint32_t);
    *end_out = end;
    return p;
}

static uint32_t inline_ids_erase_value(uint32_t owner, uint32_t value)
{
    const uint32_t array = owner + (uint32_t)offsetof(InlineIdsOwner, ids);
    uint32_t end;
    const uint32_t p = inline_ids_position(array, value, &end);

    if (p == end)
        return end;
    return dword_array_erase(array, 0, DATA_INLINE, p, p + (uint32_t)sizeof(uint32_t));
}

/* thiscall, one argument (the value); ret 4 */
void containers_glue_inline_ids_erase_value(void)
{
    g_eax = inline_ids_erase_value(g_ecx, guest_arg(0));
    guest_return(4);
}

int containers_writes_inline_ids_erase_value(GuestRange *out, int max)
{
    const uint32_t array = g_ecx + (uint32_t)offsetof(InlineIdsOwner, ids);
    uint32_t end;
    const uint32_t p = inline_ids_position(array, guest_arg(0), &end);
    const int n = add_write_range(out, max, 0, array, sizeof(int32_t));
    return p == end ? n : add_write_range(out, max, n, p, end - p);   /* the items that move down */
}

/* ---- make room in arrays of 8- and 12-byte elements ---- */

/* 0x000A7130 / 0x000923C0: dword_array_make_room (0x00040890) for arrays of 8-byte and of
 * 12-byte elements (count +0x04, data +0x0C). A gap of n = (end - pos) / size elements is
 * opened at pos by moving the tail up by n; count += n; the new count is returned. The
 * first loop moves the last n elements to fresh slots (skipping a destination at address
 * 0), the second the rest. The original keeps its loop state in its own argument slots:
 *   - the end slot ends holding "tail - n" (0 when there is no tail); the 12-byte
 *     routine also counts its second loop down in it, so it ends 0 when that loop ran;
 *   - the 8-byte routine counts its first loop down in the position's slot (ends 0);
 *     the 12-byte one keeps its source offset there, ending (index after the loop) * 12.
 * With n > tail the first loop still runs n times and reads below pos (kept). */
#define PAIR8_SHIFT 3

typedef struct { uint32_t first, second; } Element8;
typedef struct { uint32_t first, second, third; } Element12;
typedef struct {
    uint32_t unknown_0x00;
    int32_t  count;              /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t data;               /* +0x0C  Element8[] or Element12[] */
} SizedArray;
_Static_assert(offsetof(SizedArray, count) == 4 && offsetof(SizedArray, data) == 0x0C, "SizedArray layout");

static uint32_t element8_array_make_room(uint32_t self, uint32_t end, uint32_t pos,
                                         uint32_t *end_slot, uint32_t *pos_slot)
{
    SizedArray *a = GUEST(SizedArray, self);
    int32_t idx = a->count;
    int32_t tail = (int32_t)((uint32_t)idx * (uint32_t)sizeof(Element8) - pos + a->data) >> PAIR8_SHIFT;
    int32_t n = (int32_t)(end - pos) >> PAIR8_SHIFT;
    int32_t rest = tail > 0 ? tail - n : 0;
    int32_t fresh = tail > 0 ? tail - rest : 0;

    *end_slot = (uint32_t)rest;
    idx--;
    if (fresh > 0)
        *pos_slot = 0;
    for (; fresh > 0; fresh--, idx--) {
        uint32_t dst = a->data + (uint32_t)(idx + n) * (uint32_t)sizeof(Element8);
        if (dst != 0)                   /* placement construct: skips address 0 */
            *GUEST(Element8, dst) = GUEST(Element8, a->data)[idx];
    }
    for (; rest > 0; rest--, idx--)
        GUEST(Element8, a->data)[idx + n] = GUEST(Element8, a->data)[idx];
    a->count += n;
    return (uint32_t)a->count;
}

static uint32_t element12_array_make_room(uint32_t self, uint32_t end, uint32_t pos,
                                          uint32_t *end_slot, uint32_t *pos_slot)
{
    SizedArray *a = GUEST(SizedArray, self);
    int32_t idx = a->count;
    int32_t tail = (int32_t)((uint32_t)idx * (uint32_t)sizeof(Element12) - pos + a->data) / (int32_t)sizeof(Element12);
    int32_t n = (int32_t)(end - pos) / (int32_t)sizeof(Element12);
    int32_t rest = tail > 0 ? tail - n : 0;
    int32_t fresh = tail > 0 ? tail - rest : 0;

    *end_slot = (uint32_t)rest;
    idx--;
    for (; fresh > 0; fresh--, idx--) {
        uint32_t dst = a->data + (uint32_t)(idx + n) * (uint32_t)sizeof(Element12);
        if (dst != 0)                   /* placement construct: skips address 0 */
            *GUEST(Element12, dst) = GUEST(Element12, a->data)[idx];
        *pos_slot = (uint32_t)(idx - 1) * (uint32_t)sizeof(Element12);
    }
    if (rest > 0)
        *end_slot = 0;
    for (; rest > 0; rest--, idx--)
        GUEST(Element12, a->data)[idx + n] = GUEST(Element12, a->data)[idx];
    a->count += n;
    return (uint32_t)a->count;
}

/* thiscall, (end, pos); eax = the new count; both argument slots are scratch (above) */
void containers_glue_element8_make_room(void)
{
    g_eax = element8_array_make_room(g_ecx, guest_arg(0), guest_arg(1),
                                     GUEST(uint32_t, g_esp + 4u), GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

void containers_glue_element12_make_room(void)
{
    g_eax = element12_array_make_room(g_ecx, guest_arg(0), guest_arg(1),
                                      GUEST(uint32_t, g_esp + 4u), GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

/* the count, both argument slots, and the elements moved: a block of `tail` elements
 * ending n elements above the old end (fresh + rest of them) */
static int make_room_ranges(GuestRange *out, int max, uint32_t self, int32_t tail, int32_t n,
                            uint32_t element_size)
{
    const SizedArray *a = GUEST(const SizedArray, self);
    int32_t rest = tail > 0 ? tail - n : 0, fresh = tail > 0 ? tail - rest : 0;
    int32_t moves = (fresh > 0 ? fresh : 0) + (rest > 0 ? rest : 0);
    int k = add_write_range(out, max, 0, self + (uint32_t)offsetof(SizedArray, count), sizeof(int32_t));

    k = add_write_range(out, max, k, g_esp + 4u, 2 * sizeof(uint32_t));
    if (moves > 0)
        k = add_write_range(out, max, k, a->data + (uint32_t)(a->count + n - moves) * element_size,
                            (uint32_t)moves * element_size);
    return k;
}

int containers_writes_element8_make_room(GuestRange *out, int max)
{
    const SizedArray *a = GUEST(const SizedArray, g_ecx);
    uint32_t end = guest_arg(0), pos = guest_arg(1);
    int32_t tail = (int32_t)((uint32_t)a->count * (uint32_t)sizeof(Element8) - pos + a->data) >> PAIR8_SHIFT;
    return make_room_ranges(out, max, g_ecx, tail, (int32_t)(end - pos) >> PAIR8_SHIFT, sizeof(Element8));
}

int containers_writes_element12_make_room(GuestRange *out, int max)
{
    const SizedArray *a = GUEST(const SizedArray, g_ecx);
    uint32_t end = guest_arg(0), pos = guest_arg(1);
    int32_t tail = (int32_t)((uint32_t)a->count * (uint32_t)sizeof(Element12) - pos + a->data) / (int32_t)sizeof(Element12);
    return make_room_ranges(out, max, g_ecx, tail, (int32_t)(end - pos) / (int32_t)sizeof(Element12), sizeof(Element12));
}

/* 0x0008AE80: insert a 12-byte element into a sized array (count +4, data +0xC) at the
 * address `pos` inside it: make room for one element there (0x000923C0), then copy the
 * element from the argument in (unless its address is 0, which the placement skips) and
 * store the new element's address through the result slot. */
static uint32_t element12_insert(uint32_t self, uint32_t pos, uint32_t value_va)
{
    const SizedArray *a = GUEST(const SizedArray, self);
    int32_t index = (int32_t)(pos - a->data) / (int32_t)sizeof(Element12);
    uint32_t end_slot, pos_slot;
    uint32_t element;

    element12_array_make_room(self, pos + (uint32_t)sizeof(Element12), pos, &end_slot, &pos_slot);
    element = a->data + (uint32_t)index * (uint32_t)sizeof(Element12);
    if (element != 0) {
        const Element12 *value = GUEST(const Element12, value_va);
        Element12 *slot = GUEST(Element12, element);
        slot->first = value->first;
        slot->second = value->second;
        slot->third = value->third;
    }
    return a->data + (uint32_t)index * (uint32_t)sizeof(Element12);
}

/* thiscall, (result slot, position, element by pointer); ret 12; eax = the result slot */
void containers_glue_element12_insert(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = element12_insert(g_ecx, guest_arg(1), guest_arg(2));
    g_eax = out;
    guest_return(12);
}

/* the result slot, the count, and the elements from the new one to the end (they move up) */
int containers_writes_element12_insert(GuestRange *out, int max)
{
    const SizedArray *a = GUEST(const SizedArray, g_ecx);
    int32_t index = (int32_t)(guest_arg(1) - a->data) / (int32_t)sizeof(Element12);
    uint32_t start = a->data + (uint32_t)index * (uint32_t)sizeof(Element12);
    uint32_t elements_after = index < a->count ? (uint32_t)(a->count - index) : 0;
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));

    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SizedArray, count), sizeof(int32_t));
    return add_write_range(out, max, n, start, (elements_after + 1) * (uint32_t)sizeof(Element12));
}

/* ---------------------------------------------------------------- sorted pair table */

/* A table of {key, value} pairs sorted by key, with a count (+4) and the entries (+0xC);
 * owned by an object at +0x3A4C. The binary search is 0x0008A540 (not readable yet). */
typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t count;             /* +0x04 */
    uint8_t  unknown_0x08[4];
    uint32_t entries;           /* +0x0C: KeyValue[count] */
} SortedPairTable;
_Static_assert(offsetof(SortedPairTable, count) == 0x04, "SortedPairTable layout");
_Static_assert(offsetof(SortedPairTable, entries) == 0x0C, "SortedPairTable layout");

typedef struct {
    uint8_t  unknown_0x00[0x3A4C];
    SortedPairTable table;      /* +0x3A4C */
} OwnerOfPairTable;
_Static_assert(offsetof(OwnerOfPairTable, table) == 0x3A4C, "OwnerOfPairTable layout");

#define SORTED_PAIR_SEARCH_VA 0x0008A540u

/* 0x0008AD10: the table entry for a key, or 0 when there is none. The search leaves
 * the address of the entry (or of the end) in the argument's own slot (kept), and takes
 * the key by pointer, from a local the original keeps beside it. */
static uint32_t sorted_pair_table_find(uint32_t table_va, uint32_t key, uint32_t key_local, uint32_t result_slot)
{
    const SortedPairTable *table = GUEST(const SortedPairTable, table_va);
    uint32_t args[2] = { result_slot, key_local };
    uint32_t found, end;
    *GUEST(uint32_t, key_local) = key;
    guest_thiscall(SORTED_PAIR_SEARCH_VA, table_va, 2, args);
    found = *GUEST(uint32_t, result_slot);
    end = table->entries + table->count * (uint32_t)sizeof(KeyValue);
    return found == end ? 0 : found;
}

/* thiscall, one argument (the key); eax = the entry's address or 0. The argument's slot
 * ends up holding the search's result, and the key's local lies below the pushes. */
void containers_glue_sorted_pair_table_find(void)
{
    uint32_t entry = g_esp, owner = g_ecx, key = guest_arg(0);
    g_esp = entry - 0xCu;
    g_eax = sorted_pair_table_find(owner + (uint32_t)offsetof(OwnerOfPairTable, table), key,
                                   entry - 8u, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

int containers_writes_sorted_pair_table_find(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* ---------------------------------------------------------------- inline 24-byte array */

/* A count followed by that many 24-byte elements, stored inline. Its erase of a range of
 * elements is 0x000945D0 (not readable yet) and its insert is 0x00094750 (the same). */
typedef struct { uint32_t words[6]; } Element24;
typedef struct {
    uint32_t count;             /* +0x00 */
    Element24 elements[1];      /* +0x04 (count of them) */
} InlineArray24;
_Static_assert(offsetof(InlineArray24, elements) == 0x04, "InlineArray24 layout");

#define INLINE_ARRAY24_ERASE_VA 0x000945D0u

/* the address of element i (i == count is the end) */
static uint32_t inline_array24_at(uint32_t self, uint32_t i)
{
    return self + (uint32_t)offsetof(InlineArray24, elements) + i * (uint32_t)sizeof(Element24);
}

/* 0x00094D00: empty the array: erase every element, then once more over whatever
 * count that left (kept). The result is the count the last erase returned. */
static uint32_t inline_array24_clear(uint32_t self)
{
    uint32_t range[2];
    uint32_t result;
    range[0] = inline_array24_at(self, 0);
    range[1] = inline_array24_at(self, GUEST(const InlineArray24, self)->count);
    guest_thiscall(INLINE_ARRAY24_ERASE_VA, self, 2, range);
    range[1] = inline_array24_at(self, GUEST(const InlineArray24, self)->count);
    result = guest_thiscall(INLINE_ARRAY24_ERASE_VA, self, 2, range);
    return result;
}

/* thiscall, no arguments; eax ends as the count the second erase returned */
void containers_glue_inline_array24_clear(void)
{
    g_eax = inline_array24_clear(g_ecx);
    guest_return(0);
}

int containers_writes_inline_array24_clear(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
}

/* 0x0001AF40: the destructor of a class that keeps an inline array of 24-byte elements at
 * +0x24: put the class's own vtable back and empty the array. The result is the clear's. */
#define VTABLE_226E60 0x00226E60u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint8_t  unknown_0x04[0x20];
    InlineArray24 array;         /* +0x24 */
} ArrayOwner226E60;
_Static_assert(offsetof(ArrayOwner226E60, array) == 0x24, "ArrayOwner226E60 layout");

static uint32_t destroy_226e60(uint32_t self)
{
    GUEST(ArrayOwner226E60, self)->vtable = VTABLE_226E60;
    return inline_array24_clear(self + (uint32_t)offsetof(ArrayOwner226E60, array));
}

/* thiscall, no arguments; the clear is a tail jump, so it runs on this frame */
void containers_glue_destroy_226e60(void)
{
    g_eax = destroy_226e60(g_ecx);
    guest_return(0);
}

/* the vtable, and the array's count (erasing every element moves none) */
int containers_writes_destroy_226e60(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ArrayOwner226E60, array.count), sizeof(uint32_t));
}

/* 0x000299B0: the destructor of the class with the vtable at 0x0022803C, which adds nothing
 * to the 0x00226E60 class: put its own vtable back, then run the base's destructor. The
 * result is the base's. */
#define VTABLE_22803C     0x0022803Cu
#define DESTROY_226E60_VA 0x0001AF40u

static uint32_t array_owner_derived_delete(uint32_t self)
{
    GUEST(ArrayOwner226E60, self)->vtable = VTABLE_22803C;
    return guest_thiscall(DESTROY_226E60_VA, self, 0, NULL);
}

/* thiscall, no arguments; the base's destructor is a tail jump */
void containers_glue_array_owner_derived_delete(void)
{
    g_eax = array_owner_derived_delete(g_ecx);
    guest_return(0);
}

/* 0x0001C630, 0x0001C260, 0x00029480: deleting destructors of the state classes built on the
 * 0x00226E60 class. The first serves the 37 classes with nothing of their own to destroy. The
 * other two are for states with a 0x00226F44 object inside at +0x48, which is destroyed
 * first (all that does is put its vtable back). All run the base's destructor, free the
 * state if asked, and return it. */
#define VTABLE_226F44 0x00226F44u
#define VTABLE_227FE8 0x00227FE8u
#define VTABLE_227FDC 0x00227FDCu

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint8_t  unknown_0x04[0x44];
    uint32_t part_vtable;        /* +0x48  the inner object's first word */
} StateWithPart;
_Static_assert(offsetof(StateWithPart, part_vtable) == 0x48, "StateWithPart layout");

static uint32_t state_delete(uint32_t self, uint32_t flags)
{
    guest_thiscall(DESTROY_226E60_VA, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* The inner object's address, null for a null state: the store then goes to address 0
 * (kept: the compiler's cast to a second base class tests the pointer, the store does not). */
static uint32_t state_part_of(uint32_t self)
{
    return self ? self + (uint32_t)offsetof(StateWithPart, part_vtable) : 0;
}

static uint32_t state_with_part_delete(uint32_t self, uint32_t flags)
{
    *GUEST(uint32_t, state_part_of(self)) = VTABLE_226F44;
    return state_delete(self, flags);
}

static uint32_t state_with_part_vtables_delete(uint32_t self, uint32_t flags)
{
    StateWithPart *state = GUEST(StateWithPart, self);
    state->vtable = VTABLE_227FE8;
    state->part_vtable = VTABLE_227FDC;
    state->part_vtable = VTABLE_226F44;
    return state_delete(self, flags);
}

/* All three: thiscall, one stack argument (the delete flags); ret 4; the object. */
void containers_glue_state_delete(void)           { g_eax = state_delete(g_ecx, guest_arg(0)); guest_return(4); }
void containers_glue_state_with_part_delete(void) { g_eax = state_with_part_delete(g_ecx, guest_arg(0)); guest_return(4); }
void containers_glue_state_with_part_vtables_delete(void)    { g_eax = state_with_part_vtables_delete(g_ecx, guest_arg(0)); guest_return(4); }

/* What the base's destructor writes (its object is this one, still in ecx), then the one
 * free: the destructor itself frees nothing. */
int containers_writes_state_delete(GuestRange *out, int max)
{
    return memory_finish_delete_writes(out, max, containers_writes_destroy_226e60(out, max), g_ecx, guest_arg(0));
}

int containers_writes_state_with_part_delete(GuestRange *out, int max)
{
    int n = containers_writes_destroy_226e60(out, max);
    n = add_write_range(out, max, n, state_part_of(g_ecx), sizeof(uint32_t));
    return memory_finish_delete_writes(out, max, n, g_ecx, guest_arg(0));
}

/* An entry of a table sorted by its second word (signed), with a count (+4) and the entries
 * (+0x0C): the layout of SortedPairTable, entries as {value, key}. The search for where
 * a key belongs is 0x0001ED30 and the make-room-for-one shift is 0x000A7130 (neither
 * readable yet). */
typedef struct { uint32_t value; int32_t key; } ValueKey;

#define SORTED_LOWER_BOUND_VA 0x0001ED30u
#define SORTED_MAKE_ROOM_VA   0x000A7130u

/* 0x0001EDB0: add the entry (value, key) given by value, unless the table already has
 * that key. Where it goes is found by the lower-bound search (the first entry whose
 * key is not below this one); an entry is made room for there and filled in.
 * Returns the address of the entry holding the key. */
static uint32_t sorted_value_key_insert(uint32_t table_va, uint32_t pair_va, uint32_t found_slot)
{
    const SortedPairTable *table = GUEST(const SortedPairTable, table_va);
    const ValueKey *pair = GUEST(const ValueKey, pair_va);
    uint32_t search[2] = { found_slot, pair_va };
    uint32_t found, end, room[2], slot;
    int32_t key = pair->key, index;

    guest_thiscall(SORTED_LOWER_BOUND_VA, table_va, 2, search);
    found = *GUEST(uint32_t, found_slot);
    end = table->entries + table->count * (uint32_t)sizeof(ValueKey);
    if (found != end && key >= GUEST(const ValueKey, found)->key)
        return found;
    index = (int32_t)(found - table->entries) >> 3;     /* entries are 8 bytes: shift is the stride */
    room[0] = found + (uint32_t)sizeof(ValueKey);
    room[1] = found;
    guest_thiscall(SORTED_MAKE_ROOM_VA, table_va, 2, room);
    slot = table->entries + (uint32_t)index * (uint32_t)sizeof(ValueKey);
    if (slot) {
        GUEST(ValueKey, slot)->value = pair->value;
        GUEST(ValueKey, slot)->key = key;
    }
    return slot;
}

/* thiscall, one entry passed by value (two dwords: value, key); eax = the entry's address.
 * The search result lives in a local below the pushes. */
void containers_glue_sorted_value_key_insert(void)
{
    uint32_t entry = g_esp, table = g_ecx;
    g_esp = entry - 0x10u;
    g_eax = sorted_value_key_insert(table, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(8);
}

int containers_writes_sorted_value_key_insert(GuestRange *out, int max)
{
    const SortedPairTable *table = GUEST(const SortedPairTable, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SortedPairTable, count), sizeof(uint32_t));
    return add_write_range(out, max, n, table->entries, (table->count + 1u) * (uint32_t)sizeof(ValueKey));
}

/* 0x0008A7D0: where a key belongs in a sorted {key, value} table (unsigned keys), found by
 * binary search (middle = (low + high) / 2, rounding toward zero): the entry with that key,
 * else the first entry with a larger key, or the end of the entries. The probe holds the key
 * in its first word. Where the search fails, the entry it last looked at is stepped over
 * when its key is below the probe's (a negative count looks at entry 0: kept). An empty
 * table gives the start of its entries. The address is stored through the result slot; returns the slot. */
static uint32_t sorted_key_lower_bound(const SortedPairTable *table, const KeyValue *probe)
{
    int32_t low = 0, high = (int32_t)table->count - 1, middle = 0;

    if (table->count == 0)
        return table->entries;
    while (low <= high) {
        middle = (low + high) / 2;
        uint32_t entry_key = GUEST(const KeyValue, table->entries)[middle].key;

        if (entry_key > probe->key)
            high = middle - 1;
        else if (entry_key < probe->key)
            low = middle + 1;
        else
            return table->entries + (uint32_t)middle * (uint32_t)sizeof(KeyValue);
    }
    if (GUEST(const KeyValue, table->entries)[middle].key < probe->key)
        middle++;
    return table->entries + (uint32_t)middle * (uint32_t)sizeof(KeyValue);
}

/* thiscall, (result slot, probe); ret 8; the slot gets the entry's address, eax = the slot */
void containers_glue_sorted_key_lower_bound(void)
{
    uint32_t slot = guest_arg(0);
    GUEST_U32(slot) = sorted_key_lower_bound(GUEST(const SortedPairTable, g_ecx), GUEST(const KeyValue, guest_arg(1)));
    g_eax = slot;
    guest_return(8);
}

int containers_writes_sorted_key_lower_bound(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

#define SORTED_KEY_LOWER_BOUND_VA 0x0008A7D0u

/* 0x0008B120: add the pair (key, value), keys unsigned, unless the table already has that
 * key. The twin of sorted_value_key_insert with the key first: the lower-bound search
 * (0x0008A7D0, not readable yet) finds where the key belongs; when it is past the end or
 * below the entry found, room for one entry is made there (0x000A7130) and the pair stored.
 * Returns the address of the entry holding the key. */
static uint32_t sorted_key_value_insert(uint32_t table_va, uint32_t pair_va, uint32_t found_slot)
{
    const SortedPairTable *table = GUEST(const SortedPairTable, table_va);
    const KeyValue *pair = GUEST(const KeyValue, pair_va);
    uint32_t search[2] = { found_slot, pair_va };
    uint32_t found, end, room[2], slot;
    uint32_t key = pair->key, value = pair->value;
    int32_t index;

    guest_thiscall(SORTED_KEY_LOWER_BOUND_VA, table_va, 2, search);
    found = *GUEST(uint32_t, found_slot);
    end = table->entries + table->count * (uint32_t)sizeof(KeyValue);
    if (found != end && !(key < GUEST(const KeyValue, found)->key))
        return found;
    index = (int32_t)(found - table->entries) >> 3;     /* entries are 8 bytes: shift is the stride */
    room[0] = found + (uint32_t)sizeof(KeyValue);
    room[1] = found;
    guest_thiscall(SORTED_MAKE_ROOM_VA, table_va, 2, room);
    slot = table->entries + (uint32_t)index * (uint32_t)sizeof(KeyValue);
    if (slot) {
        GUEST(KeyValue, slot)->key = key;
        GUEST(KeyValue, slot)->value = value;
    }
    return slot;
}

/* thiscall, one pair passed by value (two dwords: key, value); eax = the entry's address.
 * The search result lives in a local below the pushes. */
void containers_glue_sorted_key_value_insert(void)
{
    uint32_t entry = g_esp, table = g_ecx;
    g_esp = entry - 0x10u;
    g_eax = sorted_key_value_insert(table, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(8);
}

/* 0x0008B230: insert the pair at arg (key first) into the owner's table at +0x3A4C,
 * unless the table's count equals its +8 field, which marks it empty: then nothing
 * is inserted. The result is the inserted entry's address with its low byte forced
 * to 1 (the callee's own low byte is dropped), or 0 when the table was empty. */
static uint32_t sorted_pair_insert_unless_empty(uint32_t self, uint32_t pair_at, uint32_t found_slot)
{
    const uint32_t table_at = self + (uint32_t)offsetof(OwnerOfPairTable, table);
    const uint32_t count_at = table_at + (uint32_t)offsetof(SortedPairTable, count);
    const uint32_t mark_at = table_at + 0x08u;
    uint32_t slot;

    if (GUEST_U32(count_at) == GUEST_U32(mark_at))
        return 0u;
    slot = sorted_key_value_insert(table_at, pair_at, found_slot);
    return (slot & 0xFFFFFF00u) | 1u;
}

/* thiscall, one argument (the pair's address); the search result lives in a local
 * below the entry's slot. */
void containers_glue_sorted_pair_insert_unless_empty(void)
{
    const uint32_t entry = g_esp, self = g_ecx, pair = guest_arg(0);
    g_esp = entry - 0x10u;
    g_eax = sorted_pair_insert_unless_empty(self, pair, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

int containers_writes_sorted_pair_insert_unless_empty(GuestRange *out, int max)
{
    const uint32_t table_at = g_ecx + (uint32_t)offsetof(OwnerOfPairTable, table);
    const uint32_t count_at = table_at + (uint32_t)offsetof(SortedPairTable, count);
    const SortedPairTable *table;
    int n;

    if (GUEST_U32(count_at) == GUEST_U32(table_at + 0x08u))
        return 0;
    table = GUEST(const SortedPairTable, table_at);
    n = add_write_range(out, max, 0, count_at, sizeof(uint32_t));
    return add_write_range(out, max, n, table->entries,
                           (table->count + 1u) * (uint32_t)sizeof(KeyValue));
}

/* 0x0008AD60 finds the 12-byte record whose first dword is the key in the
 * owner's table at +0x3A5C, answering with the record's address or 0; it
 * writes only frame slots. 0x0008B190 inserts a record (three stack dwords,
 * ret 12), making room through 0x0008AE80. Both are called lifted. */
#define RECORD12_FIND_VA   0x0008AD60u
#define RECORD12_INSERT_VA 0x0008B190u

/* 0x0008B260: overwrite or insert the 12-byte record at arg in the owner's
 * table at +0x3A5C, whose records are sorted by their first dword. When the
 * key is already present the record is copied over the old one in place;
 * otherwise room is made and the record is inserted, unless the table's count
 * equals its +8 field, which marks it empty: then nothing happens. The result
 * is the callee's address with its low byte forced to 1 (the callee's own low
 * byte is dropped), or 0 when the table was empty. */
static uint32_t sorted_record12_upsert(uint32_t self, uint32_t rec_at)
{
    const uint32_t table_at = self + 0x3A5Cu;
    const uint32_t count_at = table_at + 4u, mark_at = table_at + 8u;
    const uint32_t key = GUEST_U32(rec_at);
    const uint32_t rec_b = rec_at + 4u, rec_c = rec_at + 8u;
    uint32_t slot = guest_call_raw(RECORD12_FIND_VA, self, 0u, 1u, &key);

    if (slot) {
        const uint32_t slot_b = slot + 4u, slot_c = slot + 8u;
        *GUEST(uint32_t, slot) = GUEST_U32(rec_at);
        *GUEST(uint32_t, slot_b) = GUEST_U32(rec_b);
        *GUEST(uint32_t, slot_c) = GUEST_U32(rec_c);
        return (slot & 0xFFFFFF00u) | 1u;
    }
    if (GUEST_U32(count_at) == GUEST_U32(mark_at))
        return 0u;
    {
        const uint32_t rec[3] = { GUEST_U32(rec_at), GUEST_U32(rec_b),
                                  GUEST_U32(rec_c) };
        const uint32_t ins =
            guest_call_raw(RECORD12_INSERT_VA, table_at, 0u, 3u, rec);
        return (ins & 0xFFFFFF00u) | 1u;
    }
}

/* thiscall, one argument (the record's address); ret 4. */
void containers_glue_sorted_record12_upsert(void)
{
    const uint32_t entry = g_esp, self = g_ecx, rec = guest_arg(0);
    g_esp = entry - 0x10u;
    g_eax = sorted_record12_upsert(self, rec);
    g_esp = entry;
    guest_return(4);
}

int containers_writes_sorted_record12_upsert(GuestRange *out, int max)
{
    const uint32_t table_at = g_ecx + 0x3A5Cu;
    const uint32_t count_at = table_at + 4u, mark_at = table_at + 8u;
    const uint32_t entries_at = table_at + 0x0Cu;
    const uint32_t count = GUEST_U32(count_at);
    const uint32_t entries = GUEST_U32(entries_at);
    int n = 0;

    if (count != GUEST_U32(mark_at)) {
        n = add_write_range(out, max, n, count_at, 4u);
        return add_write_range(out, max, n, entries, (count + 1u) * 12u);
    }
    if (count != 0u)
        return add_write_range(out, max, n, entries, count * 12u);
    return 0;
}

/* 0x00097DE0 handles the tagged command packet through two vtable slots; its
 * writes cannot be bounded, so the predictor declines that path. 0x00111650 is
 * the readable list_message. Both are reached by call. */
#define TAGGED_COMMAND_RUN_VA 0x00097DE0u
#define LIST_MESSAGE_VA       0x00111650u
#define TAGGED_COMMAND_A      0x1E8B523Cu
#define TAGGED_COMMAND_B      0x7A79A6EAu

/* 0x000980E0: if the packet carries the tagged-command header (two magic
 * dwords at +4/+8) run the command handler 0x00097DE0 on the object, then
 * always deliver the packet to the object's message lists (0x00111650);
 * the result is the list delivery's. */
static uint32_t tagged_message_dispatch(uint32_t self, uint32_t packet)
{
    const uint32_t tag_a_at = packet + 4u, tag_b_at = packet + 8u;
    if (GUEST_U32(tag_a_at) == TAGGED_COMMAND_A &&
        GUEST_U32(tag_b_at) == TAGGED_COMMAND_B)
        guest_call_raw(TAGGED_COMMAND_RUN_VA, self, 0u, 0u, NULL);
    return guest_call_raw(LIST_MESSAGE_VA, self, 0u, 1u, &packet);
}

/* thiscall, one argument (the packet's address); ret 4. */
void containers_glue_tagged_message_dispatch(void)
{
    const uint32_t entry = g_esp, self = g_ecx, packet = guest_arg(0);
    g_esp = entry - 0x40u;
    g_eax = tagged_message_dispatch(self, packet);
    g_esp = entry;
    guest_return(4);
}

int containers_writes_tagged_message_dispatch(GuestRange *out, int max)
{
    const uint32_t packet = guest_arg(0);
    const uint32_t tag_a_at = packet + 4u, tag_b_at = packet + 8u;

    if (GUEST_U32(tag_a_at) == TAGGED_COMMAND_A &&
        GUEST_U32(tag_b_at) == TAGGED_COMMAND_B)
        return -1;                       /* 0x00097DE0 dispatches through vtables */
    return containers_writes_list_message(out, max);
}

#define INLINE_ARRAY24_MAKE_ROOM_VA 0x00094750u

/* 0x00094B20: insert a copy of an element at a position (an address inside the array):
 * room for one element is made there (0x00094750, not readable yet), then the element
 * is copied in and its address stored through the result pointer. The position is turned
 * into an index and back, and the source is read after the room was made (so a source
 * inside the array has moved: kept). Returns the slot (0 is stored when there is none). */
static uint32_t inline_array24_insert(uint32_t self, uint32_t position, uint32_t source)
{
    int32_t index = (int32_t)(position - inline_array24_at(self, 0)) / (int32_t)sizeof(Element24);
    uint32_t room[2] = { position + (uint32_t)sizeof(Element24), position };
    uint32_t slot;
    guest_thiscall(INLINE_ARRAY24_MAKE_ROOM_VA, self, 2, room);
    slot = inline_array24_at(self, (uint32_t)index);
    if (slot)
        *GUEST(Element24, slot) = *GUEST(const Element24, source);
    return slot;
}

/* thiscall, arguments (result pointer, position, element); eax ends as the result pointer */
void containers_glue_inline_array24_insert(void)
{
    uint32_t result = guest_arg(0);
    *GUEST(uint32_t, result) = inline_array24_insert(g_ecx, guest_arg(1), guest_arg(2));
    g_eax = result;
    guest_return(12);
}

int containers_writes_inline_array24_insert(GuestRange *out, int max)
{
    const InlineArray24 *a = GUEST(const InlineArray24, g_ecx);
    uint32_t position = guest_arg(1);
    int32_t index = (int32_t)(position - inline_array24_at(g_ecx, 0)) / (int32_t)sizeof(Element24);
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx, sizeof(uint32_t));
    if (index >= 0 && (uint32_t)index <= a->count)
        n = add_write_range(out, max, n, inline_array24_at(g_ecx, (uint32_t)index),
                            (a->count - (uint32_t)index + 1u) * (uint32_t)sizeof(Element24));
    return n;
}

/* 0x00094BA0: make the array hold one entry for an object, or nothing when there is no
 * object: every element is erased, then a new one is inserted at the end. The element is
 * the object, the caller's value, three zeros and the object's word at +0x10. */
#define INLINE_ARRAY24_INSERT_VA 0x00094B20u

typedef struct { uint8_t unknown_0x00[0x10]; uint32_t field_0x10; } ArrayEntrySource;
typedef struct { uint32_t object, value, zero[3], object_field_0x10; } ObjectElement24;
_Static_assert(offsetof(ArrayEntrySource, field_0x10) == 0x10, "ArrayEntrySource layout");
_Static_assert(sizeof(ObjectElement24) == sizeof(Element24), "ObjectElement24 size");

/* element_va is the original's local the element is built in, slot_va where the insert
 * stores the new element's address. Returns the insert's result, 0 without an object. */
static uint32_t inline_array24_set_only(uint32_t self, uint32_t object, uint32_t value,
                                        uint32_t element_va, uint32_t slot_va)
{
    ObjectElement24 *element = GUEST(ObjectElement24, element_va);
    uint32_t range[2] = { inline_array24_at(self, 0),
                          inline_array24_at(self, GUEST(const InlineArray24, self)->count) };
    guest_thiscall(INLINE_ARRAY24_ERASE_VA, self, 2, range);
    if (!object)
        return 0;
    element->object = object;
    element->value = value;
    element->zero[0] = element->zero[1] = element->zero[2] = 0;
    element->object_field_0x10 = GUEST(const ArrayEntrySource, object)->field_0x10;
    uint32_t insert_args[3] = { slot_va, inline_array24_at(self, GUEST(const InlineArray24, self)->count),
                                element_va };
    return guest_thiscall(INLINE_ARRAY24_INSERT_VA, self, 3, insert_args);
}

/* thiscall, (object, value); ret 8. The element is the original's local, 0x18 below the
 * entry esp; the insert's result slot is the object's own argument slot. */
void containers_glue_inline_array24_set_only(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0), value = guest_arg(1);
    g_esp = entry - 0x1Cu;
    g_eax = inline_array24_set_only(g_ecx, object, value, entry - 0x18u, entry + 4u);
    g_esp = entry;
    guest_return(8);
}

/* erasing everything moves nothing, so: the count, the one element, the argument slot */
int containers_writes_inline_array24_set_only(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(InlineArray24));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* ---------------------------------------------------------------- inline 56-byte array */

/* The same container with 56-byte elements: a count, then the elements inline from +4.
 * Making room is 0x0007D660 and copy-constructing an element is 0x00047260 (neither
 * readable yet). */
typedef struct { uint32_t words[14]; } Element56;
typedef struct {
    uint32_t count;             /* +0x00 */
    Element56 elements[1];      /* +0x04 (count of them) */
} InlineArray56;
_Static_assert(offsetof(InlineArray56, elements) == 0x04, "InlineArray56 layout");

#define INLINE_ARRAY56_MAKE_ROOM_VA 0x0007D660u
#define ELEMENT56_COPY_VA           0x00047260u

static uint32_t inline_array56_at(uint32_t self, uint32_t i)
{
    return self + (uint32_t)offsetof(InlineArray56, elements) + i * (uint32_t)sizeof(Element56);
}

/* 0x0007D600: insert a copy of an element at a position, as 0x00094B20 does for the
 * 24-byte array: room first, then the element copy-constructed into the slot (the
 * source is read after the room was made). Returns the slot. */
static uint32_t inline_array56_insert(uint32_t self, uint32_t position, uint32_t source)
{
    int32_t index = (int32_t)(position - inline_array56_at(self, 0)) / (int32_t)sizeof(Element56);
    uint32_t room[2] = { position + (uint32_t)sizeof(Element56), position };
    uint32_t slot;
    guest_thiscall(INLINE_ARRAY56_MAKE_ROOM_VA, self, 2, room);
    slot = inline_array56_at(self, (uint32_t)index);
    if (slot)
        guest_thiscall(ELEMENT56_COPY_VA, slot, 1, &source);
    return slot;
}

/* thiscall, arguments (result pointer, position, element); eax ends as the result pointer */
void containers_glue_inline_array56_insert(void)
{
    uint32_t result = guest_arg(0);
    *GUEST(uint32_t, result) = inline_array56_insert(g_ecx, guest_arg(1), guest_arg(2));
    g_eax = result;
    guest_return(12);
}

int containers_writes_inline_array56_insert(GuestRange *out, int max)
{
    const InlineArray56 *a = GUEST(const InlineArray56, g_ecx);
    uint32_t position = guest_arg(1);
    int32_t index = (int32_t)(position - inline_array56_at(g_ecx, 0)) / (int32_t)sizeof(Element56);
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx, sizeof(uint32_t));
    if (index >= 0 && (uint32_t)index <= a->count)
        n = add_write_range(out, max, n, inline_array56_at(g_ecx, (uint32_t)index),
                            (a->count - (uint32_t)index + 1u) * (uint32_t)sizeof(Element56));
    return n;
}

/* 0x000678B0: erase the elements from `first` up to (not including) `last` of the 56-byte inline
 * array: the elements after `last` move down to where `first` was, and the count drops by the
 * number erased. The element indexes are the byte distances divided by 56, rounded toward zero
 * (kept). `*moved` says whether any element was copied. Returns the new count. */
typedef struct {
    int32_t erased;              /* elements between first and last */
    int32_t index;               /* element index of first */
    int32_t tail;                /* elements from last to the end */
} Erase56Plan;

static Erase56Plan inline_array56_erase_plan(uint32_t self, uint32_t first, uint32_t last)
{
    Erase56Plan plan;
    uint32_t end = inline_array56_at(self, GUEST(const InlineArray56, self)->count);
    plan.erased = (int32_t)(last - first) / (int32_t)sizeof(Element56);
    plan.tail = (int32_t)(end - last) / (int32_t)sizeof(Element56);
    plan.index = (int32_t)(first - inline_array56_at(self, 0)) / (int32_t)sizeof(Element56);
    return plan;
}

static uint32_t inline_array56_erase(uint32_t self, uint32_t first, uint32_t last, bool *moved)
{
    InlineArray56 *a = GUEST(InlineArray56, self);
    Erase56Plan plan = inline_array56_erase_plan(self, first, last);

    *moved = plan.tail > 0;
    for (int32_t k = 0; k < plan.tail; k++)
        a->elements[plan.index + k] = a->elements[plan.index + plan.erased + k];
    a->count = a->count - (uint32_t)plan.erased;
    return a->count;
}

/* thiscall, (first, last); ret 8; the result register ends the new count. The original counts
 * the elements to move down in its own copy of the second argument slot, which ends zero when
 * any moved (kept). */
void containers_glue_inline_array56_erase(void)
{
    bool moved;
    g_eax = inline_array56_erase(g_ecx, guest_arg(0), guest_arg(1), &moved);
    if (moved)
        GUEST_U32(g_esp + 8u) = 0;
    guest_return(8);
}

int containers_writes_inline_array56_erase(GuestRange *out, int max)
{
    Erase56Plan plan = inline_array56_erase_plan(g_ecx, guest_arg(0), guest_arg(1));
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_esp + 8u, sizeof(uint32_t));
    if (plan.tail > 0)
        n = add_write_range(out, max, n, inline_array56_at(g_ecx, (uint32_t)plan.index),
                            (uint32_t)plan.tail * (uint32_t)sizeof(Element56));
    return n;
}

#define ELEMENT56_RANGE_ERASE_VA 0x00133FB0u

/* An object whose 56-byte inline array (count, then the elements) starts at +0x14. */
typedef struct {
    uint8_t      unknown_0x00[0x14];
    InlineArray56 elements;      /* +0x14 */
} HoldsInlineArray56;
_Static_assert(offsetof(HoldsInlineArray56, elements) == 0x14, "HoldsInlineArray56 layout");

/* 0x00134620: append a copy of an element to the object's 56-byte inline array, by inserting
 * it at the end (0x0007D600). An array holding exactly 256 elements is full and is left alone
 * (an equality test: kept). `slot_at` is where the insert leaves the new element's address.
 * Returns the insert's result, or the count when the array was full. */
#define INLINE_ARRAY56_INSERT_VA 0x0007D600u
#define INLINE_ARRAY56_CAPACITY  0x100u

static uint32_t inline_array56_append(uint32_t self, uint32_t source, uint32_t slot_at)
{
    uint32_t array = self + (uint32_t)offsetof(HoldsInlineArray56, elements);
    uint32_t count = GUEST(const InlineArray56, array)->count;
    uint32_t end = inline_array56_at(array, count);
    uint32_t args[3] = { slot_at, end, source };

    if (count == INLINE_ARRAY56_CAPACITY)
        return count;
    return guest_call(INLINE_ARRAY56_INSERT_VA, array, end, 3, args);
}

/* thiscall, (element); ret 4; eax = the argument's own slot, which receives the new element's
 * address, or 256 when the array was full */
void containers_glue_inline_array56_append(void)
{
    g_eax = inline_array56_append(g_ecx, guest_arg(0), g_esp + 4u);
    guest_return(4);
}

/* the argument slot, the count, and the one element past the end */
int containers_writes_inline_array56_append(GuestRange *out, int max)
{
    uint32_t array = g_ecx + (uint32_t)offsetof(HoldsInlineArray56, elements);
    uint32_t count = GUEST(const InlineArray56, array)->count;
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
    if (count == INLINE_ARRAY56_CAPACITY)
        return n;
    n = add_write_range(out, max, n, array, sizeof(uint32_t));
    return add_write_range(out, max, n, inline_array56_at(array, count), sizeof(Element56));
}

/* 0x001345F0: empty the object's 56-byte inline array: erase from the first element up to
 * the end (0x00133FB0, a copy of the 0x000678B0 erase; not readable yet). Returns the new
 * count, 0. */
static uint32_t inline_array56_clear(uint32_t self)
{
    uint32_t array = self + (uint32_t)offsetof(HoldsInlineArray56, elements);
    uint32_t range[2];

    range[0] = inline_array56_at(array, 0);
    range[1] = inline_array56_at(array, GUEST(const InlineArray56, array)->count);
    return guest_thiscall(ELEMENT56_RANGE_ERASE_VA, array, 2, range);
}

/* thiscall, no arguments; the result register ends the new count (the callee's). */
void containers_glue_inline_array56_clear(void)
{
    g_eax = inline_array56_clear(g_ecx);
    guest_return(0);
}

int containers_writes_inline_array56_clear(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(HoldsInlineArray56, elements),
                           sizeof(uint32_t));
}

/* ---------------------------------------------------------------- character class mask */

/* 0x00136220: a bit mask for a string. Each character, lowercased, is looked up
 * in the owner's character table (a ProbeTable keyed by the signed character
 * value); the table's value says which bit that character sets. A character
 * the table does not hold sets bit 0. mask |= 1 << (value & 31). */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t char_table;         /* +0x1C  ProbeTable of character -> bit number */
} CharClassOwner;
_Static_assert(offsetof(CharClassOwner, char_table) == 0x1C, "CharClassOwner.char_table");

static uint32_t string_class_mask(const CharClassOwner *owner, uint32_t string_va)
{
    const char *s = GUEST(const char, string_va);
    uint32_t mask = 0;
    uint32_t length = guest_thiscall(0x000D5220u, string_va, 0, NULL);

    for (uint32_t i = 0; i < length; i++) {
        uint32_t lower = guest_thiscall(0x000D5480u, (uint8_t)s[i], 0, NULL);
        uint32_t entry = probe_table_find(owner->char_table, lower);
        uint32_t bit = 0;
        if (entry != PROBE_NOT_FOUND)
            bit = GUEST(const KeyValue, entry)->value;
        mask |= 1u << (bit & 31);
    }
    return mask;
}

/* thiscall, one argument (the string); eax = the mask */
void containers_glue_string_class_mask(void)
{
    g_eax = string_class_mask(GUEST(const CharClassOwner, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x00132060: string_class_mask with the character table owner taken from the object
 * the global at 0x00286884 points to (its +0x0C); the string is this routine's own
 * `this`. Returns the mask. */
static uint32_t holder_string_class_mask(uint32_t string_va)
{
    const LayerOwner *holder = GUEST(const LayerOwner, GUEST_U32(LAYER_OWNER_VA));
    return string_class_mask(GUEST(const CharClassOwner, holder->field_0x0C), string_va);
}

/* thiscall-like: ecx = the string, no stack arguments; plain ret; eax = the mask */
void containers_glue_holder_string_class_mask(void)
{
    uint32_t string_va = g_ecx;
    g_eax = holder_string_class_mask(string_va);
    guest_return(0);
}

/* 0x00133E80: node_attribute_4 on this node (a forward). */
static uint32_t wrapped_node_attribute_4(const AttrNode *self)
{
    return node_attribute_4(self);
}

void containers_glue_wrapped_node_attribute_4(void)
{
    uint32_t self = g_ecx;
    g_eax = wrapped_node_attribute_4(GUEST(AttrNode, self));
    guest_return(0);
}

/* ---------------------------------------------------------------- keyed value lookup */

/* 0x000809D0: look `key` up for this object's current record. The record's
 * +0x3C selects one entry of the 0x14-byte entries the world object (+0x1C)
 * holds at +0x3B8 (counted by their first word); that entry's table maps
 * keys to values. Returns the value, or, when the object has no record, the
 * entry is not found or the key is absent, `key` itself if `flag` (a byte)
 * is non-zero and 0 otherwise. What the records and the world object are is
 * not known yet. */
typedef struct {
    uint32_t record_id;          /* +0x00  matched against the record's +0x3C */
    uint8_t  unknown_0x04[0x08];
    uint32_t table;              /* +0x0C  ProbeTable key -> value */
    uint8_t  unknown_0x10[0x04];
} RecordTableEntry;
_Static_assert(sizeof(RecordTableEntry) == 0x14, "RecordTableEntry size");
_Static_assert(offsetof(RecordTableEntry, table) == 0x0C, "RecordTableEntry.table");

typedef struct {
    int32_t count;
    RecordTableEntry entry[];    /* +0x04 */
} RecordTableList;

typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t id; } LookupRecord;
_Static_assert(offsetof(LookupRecord, id) == 0x3C, "LookupRecord.id");
typedef struct { uint8_t unknown_0x00[0x58]; uint32_t record; } LookupHolder;
_Static_assert(offsetof(LookupHolder, record) == 0x58, "LookupHolder.record");
typedef struct { uint8_t unknown_0x00[0x3B8]; uint32_t table_list; } LookupWorld;
_Static_assert(offsetof(LookupWorld, table_list) == 0x3B8, "LookupWorld.table_list");
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t world;              /* +0x1C */
    uint8_t  unknown_0x20[0x118];
    uint32_t holder;             /* +0x138 */
} LookupOwner;
_Static_assert(offsetof(LookupOwner, world) == 0x1C, "LookupOwner.world");
_Static_assert(offsetof(LookupOwner, holder) == 0x138, "LookupOwner.holder");

static uint32_t record_table_value(const LookupOwner *self, uint32_t key, uint8_t flag)
{
    uint32_t fallback = flag ? key : 0;
    const LookupHolder *holder = GUEST(const LookupHolder, self->holder);
    const RecordTableList *list;
    const LookupRecord *record;

    if (holder->record == 0)
        return fallback;
    list = GUEST(const RecordTableList, GUEST(const LookupWorld, self->world)->table_list);
    record = GUEST(const LookupRecord, holder->record);
    for (int32_t i = 0; i < list->count; i++) {
        if (list->entry[i].record_id == record->id) {
            uint32_t found = probe_table_find(list->entry[i].table, key);
            return found == PROBE_NOT_FOUND ? fallback : GUEST(const KeyValue, found)->value;
        }
    }
    return fallback;
}

/* thiscall, (key, flag byte); eax = the value; no writes */
void containers_glue_record_table_value(void)
{
    g_eax = record_table_value(GUEST(const LookupOwner, g_ecx), guest_arg(0), (uint8_t)guest_arg(1));
    guest_return(8);
}

/* ---------------------------------------------------------------- keyed take */

/* 0x000C3430: take the entry with `key` out of the object's pair array (pairs at
 * +0x30, signed count at +0x34): the later pairs move down one place, the count
 * drops by one, and its value is stored at *out. A key that is not there stores 0. */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t pairs;              /* +0x30  KeyValue[count] */
    int32_t  count;              /* +0x34 */
} PairHolder;
_Static_assert(offsetof(PairHolder, pairs) == 0x30, "PairHolder layout");
_Static_assert(offsetof(PairHolder, count) == 0x34, "PairHolder layout");

static int32_t pair_holder_find(const PairHolder *h, uint32_t key)
{
    const KeyValue *pairs = GUEST(const KeyValue, h->pairs);
    for (int32_t i = 0; i < h->count; i++)
        if (pairs[i].key == key)
            return i;
    return -1;
}

static void pair_holder_take(PairHolder *h, uint32_t key, uint32_t *out)
{
    int32_t index = pair_holder_find(h, key);
    uint32_t value;

    if (index < 0) {
        *out = 0;
        return;
    }
    value = GUEST(const KeyValue, h->pairs)[index].value;
    h->count--;
    for (int32_t i = index; i < h->count; i++)
        GUEST(KeyValue, h->pairs)[i] = GUEST(const KeyValue, h->pairs)[i + 1];
    *out = value;
}

/* thiscall, (out, key); eax = out */
void containers_glue_pair_holder_take(void)
{
    uint32_t out = guest_arg(0);
    pair_holder_take(GUEST(PairHolder, g_ecx), guest_arg(1), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(8);
}

/* the out word, the count, and the pairs from the one taken to the last */
int containers_writes_pair_holder_take(GuestRange *out, int max)
{
    const PairHolder *h = GUEST(const PairHolder, g_ecx);
    int32_t index = pair_holder_find(h, guest_arg(1));
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));

    if (index < 0)
        return n;
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PairHolder, count), sizeof(int32_t));
    return add_write_range(out, max, n, h->pairs + (uint32_t)index * (uint32_t)sizeof(KeyValue),
                           (uint32_t)(h->count - index) * (uint32_t)sizeof(KeyValue));
}

/* ---------------------------------------------------------------- packed code */

/* 0x00136330: pack three numbers into one code. The low 5 bits are the value the
 * owner's table (+0x20, a ProbeTable) holds for `key` (0 when absent), above them
 * come the low 6 bits of `third`, and above those `second` (shifted in unmasked):
 *   code = ((second << 6 | third & 0x3F) << 5) | (value & 0x1F). */
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t table;              /* +0x20  ProbeTable key -> value */
} CodeOwner;
_Static_assert(offsetof(CodeOwner, table) == 0x20, "CodeOwner.table");

static uint32_t packed_code(const CodeOwner *owner, uint32_t key, uint32_t second, uint32_t third)
{
    uint32_t entry = probe_table_find(owner->table, key);
    uint32_t value = entry == PROBE_NOT_FOUND ? 0 : GUEST(const KeyValue, entry)->value;

    return (((third & 0x3Fu) | (second << 6)) << 5) | (value & 0x1Fu);
}

/* thiscall, (key, second, third); eax = the code; the key's argument slot is stored
 * back unchanged by the original */
void containers_glue_packed_code(void)
{
    g_eax = packed_code(GUEST(const CodeOwner, g_ecx), guest_arg(0), guest_arg(1), guest_arg(2));
    guest_return(12);
}

/* 0x001362D0: the same code for a body's collision filter: the layer by the crc of its name, the group, and
 * above them the mask of the classes it hits, given as a string with a letter for each (0x00136220). */
#define PROBE_TABLE_FIND_VA  0x0019E6E0u         /* thiscall (entry *, key *) */
#define CLASS_LETTER_MASK_VA 0x00136220u         /* thiscall (string) -> mask */
typedef struct { uint32_t layer_name, letters, group; } FilterParts;

/* `name_va`: where the layer's name is; `entry_va`: room for the entry found */
static uint32_t collision_filter_code(uint32_t owner_va, const FilterParts *parts, uint32_t name_va, uint32_t entry_va)
{
    const uint32_t find[2] = { entry_va, name_va };
    guest_thiscall(PROBE_TABLE_FIND_VA, GUEST(const CodeOwner, owner_va)->table, 2, find);
    const uint32_t entry = GUEST_U32(entry_va);
    const uint32_t layer = entry == PROBE_NOT_FOUND ? 0 : GUEST(const KeyValue, entry)->value;
    const uint32_t mask = guest_thiscall(CLASS_LETTER_MASK_VA, owner_va, 1, &parts->letters);
    return (((mask << 6) | (parts->group & 0x3Fu)) << 5) | (layer & 0x1Fu);
}

/* thiscall (layer name, letters, group); ret 0xC; a local, the entry, and two saved registers. The name's slot
 * is stored back unchanged by the original. */
void containers_glue_collision_filter_code(void)
{
    const uint32_t entry = g_esp;
    const FilterParts parts = { guest_arg(0), guest_arg(1), guest_arg(2) };
    g_esp = entry - 0x0Cu;
    const uint32_t code = collision_filter_code(g_ecx, &parts, entry + 4u, entry - 4u);
    g_esp = entry;
    g_eax = code;
    guest_return(0x0C);
}

/* ---------------------------------------------------------------- erase by key */

/* 0x00064DF0: erase the first element whose first dword is `key` from the object's
 * 12-byte element list (the Dword3Array at +0x88). Returns the new count when one
 * was erased; otherwise the end of the elements (their start when the list is empty,
 * which is the same address). */
typedef struct {
    uint8_t     unknown_0x00[0x88];
    Dword3Array list;            /* +0x88 */
} ListHolder;
_Static_assert(offsetof(ListHolder, list) == 0x88, "ListHolder layout");

/* The element to erase, or 0 when `key` is not in the list. */
static uint32_t dword3_find_first(const Dword3Array *list, uint32_t key)
{
    uint32_t end = list->data + list->count * DWORD3_SIZE;

    for (uint32_t it = list->data; it != end; it += DWORD3_SIZE)
        if (GUEST(const Dword3, it)->unknown_0x00 == key)
            return it;
    return 0;
}

static uint32_t list_erase_by_key(Dword3Array *list, uint32_t key)
{
    uint32_t found = dword3_find_first(list, key);
    bool tail_moved;

    if (found == 0)
        return list->data + list->count * DWORD3_SIZE;
    return dword3_array_erase(list, found, found + DWORD3_SIZE, &tail_moved);
}

/* thiscall, (key); eax as described above */
void containers_glue_list_erase_by_key(void)
{
    g_eax = list_erase_by_key(&GUEST(ListHolder, g_ecx)->list, guest_arg(0));
    guest_return(4);
}

int containers_writes_list_erase_by_key(GuestRange *out, int max)
{
    const Dword3Array *list = &GUEST(const ListHolder, g_ecx)->list;
    uint32_t found = dword3_find_first(list, guest_arg(0));
    Dword3ErasePlan plan;
    int n;

    if (found == 0)
        return 0;
    plan = dword3_erase_plan(list, found, found + DWORD3_SIZE);
    n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ListHolder, list), sizeof(uint32_t));
    if (n >= 0 && plan.tail > 0)
        n = add_write_range(out, max, n, plan.dst, (uint32_t)plan.tail * DWORD3_SIZE);
    return n;
}

/* 0x000F9300: add the pair (this, b) to the global pair set (pair_set_add) for an object and,
 * one level after another, for every object in its list of children (the list head is at
 * +0x44; each link holds its object at +0x08). With `only_flagged` set an object whose flag
 * byte (+0x04) is clear is skipped, children and all. `check` goes to pair_set_add. */
typedef struct {
    uint32_t next;               /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t object;             /* +0x08  PairTreeObject * */
} ChildLink;
_Static_assert(offsetof(ChildLink, object) == 0x08, "ChildLink layout");

typedef struct {
    uint8_t  unknown_0x00[4];
    uint8_t  flag;               /* +0x04 */
    uint8_t  unknown_0x05[0x44 - 0x05];
    uint32_t children_next;      /* +0x44  the first link of the children list (a circular list) */
} PairTreeObject;
_Static_assert(offsetof(PairTreeObject, flag) == 0x04, "PairTreeObject layout");
_Static_assert(offsetof(PairTreeObject, children_next) == 0x44, "PairTreeObject layout");

static void pair_set_add_subtree(uint32_t self, uint32_t b, uint8_t check, uint8_t only_flagged)
{
    const PairTreeObject *o = GUEST(const PairTreeObject, self);
    uint32_t head = self + (uint32_t)offsetof(PairTreeObject, children_next);

    if (only_flagged && !o->flag)
        return;
    pair_set_add(self, b, check);
    for (uint32_t link = o->children_next; link != head; link = GUEST(const ChildLink, link)->next)
        pair_set_add_subtree(GUEST(const ChildLink, link)->object, b, check, only_flagged);
}

/* thiscall, (b, check byte, only_flagged byte); ret 12. The original leaves the result
 * register as pair_set_add's last call (or the flag byte) left it: callers ignore it, so the
 * row is not compared and the glue leaves it alone. */
void containers_glue_pair_set_add_subtree(void)
{
    pair_set_add_subtree(g_ecx, guest_arg(0), (uint8_t)guest_arg(1), (uint8_t)guest_arg(2));
    guest_return(12);
}

/* how many objects of the subtree get a pair added (at most `limit` + 1 counted) */
static int pair_subtree_visits(uint32_t self, uint8_t only_flagged, int limit)
{
    const PairTreeObject *o = GUEST(const PairTreeObject, self);
    uint32_t head = self + (uint32_t)offsetof(PairTreeObject, children_next);
    int count = 1;

    if (only_flagged && !o->flag)
        return 0;
    for (uint32_t link = o->children_next; link != head && count <= limit; link = GUEST(const ChildLink, link)->next)
        count += pair_subtree_visits(GUEST(const ChildLink, link)->object, only_flagged, limit - count);
    return count;
}

/* the set's own words and its peak, then the free nodes the additions take, one per object */
int containers_writes_pair_set_add_subtree(GuestRange *out, int max)
{
    uint32_t head = GUEST_U32(PAIR_SET_HOLDER);
    const PairSet *set = GUEST(const PairSet, head);
    int visits = pair_subtree_visits(g_ecx, (uint8_t)guest_arg(2), max);
    int n = add_write_range(out, max, 0, head, sizeof(PairSet));
    n = add_write_range(out, max, n, PAIR_SET_PEAK, sizeof(uint32_t));
    n = add_write_range(out, max, n, set->prev, sizeof(uint32_t));       /* the old tail's link */
    for (uint32_t node = set->free_list; visits-- > 0 && node != 0 && n >= 0;
         node = GUEST(const PairNode, node)->next)
        n = add_write_range(out, max, n, node, sizeof(PairNode));
    return n;
}

/* 0x0012AD10: attribute 1 of a node (of kind 1 or 2, with an attribute table at +0x20), or 0
 * when it has none. As node_attribute_4, but on the node itself and for key 1. */
enum { NODE_ATTRIBUTE_FIRST = 1 };

static uint32_t node_first_attribute(const AttrNode *node)
{
    const AttributeTable *table;
    if (node->kind != 1 && node->kind != 2)
        return 0;
    if (!node->attributes)
        return 0;
    table = GUEST(AttributeTable, node->attributes);
    {
        const Attribute *a = GUEST(Attribute, table->entries);
        for (int32_t i = 0; i < table->count; i++)
            if (a[i].key == NODE_ATTRIBUTE_FIRST)
                return attribute_lookup(table, NODE_ATTRIBUTE_FIRST);
    }
    return 0;
}

void containers_glue_node_first_attribute(void)
{
    g_eax = node_first_attribute(GUEST(AttrNode, g_ecx));
    guest_return(0);
}

/* 0x00129A90: a node has gone: take the id in its first attribute (0x0012AD10) out of the
 * holder's array of ids, if it is there, and count one node less either way (kept). A node
 * without the attribute gives id 0, which is looked for like any other. The result
 * register is the erase's new count, or the end of the array when nothing was erased. */
#define NODE_FIRST_ATTRIBUTE_VA 0x0012AD10u
#define DWORD_ARRAY_ERASE_VA    0x00011C50u

typedef struct { uint32_t unknown_0x00; uint32_t node; } NodeEvent;      /* node: AttrNode * */
typedef struct { uint32_t count, unknown_0x04, data; } IdArray;          /* data: uint32_t[count] */
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    IdArray  ids;                /* +0x2C */
    uint32_t live_nodes;         /* +0x38 */
} NodeIdHolder;
_Static_assert(offsetof(NodeEvent, node) == 4, "NodeEvent layout");
_Static_assert(offsetof(IdArray, data) == 8, "IdArray layout");
_Static_assert(offsetof(NodeIdHolder, ids) == 0x2C, "NodeIdHolder layout");
_Static_assert(offsetof(NodeIdHolder, live_nodes) == 0x38, "NodeIdHolder layout");

/* the index of the id, or the count when it is not in the array */
static uint32_t id_array_find(const IdArray *ids, uint32_t id)
{
    const uint32_t *data = GUEST(const uint32_t, ids->data);
    uint32_t i = 0;
    while (i != ids->count && data[i] != id)
        i++;
    return i;
}

static uint32_t node_id_remove(uint32_t self, const NodeEvent *event)
{
    NodeIdHolder *holder = GUEST(NodeIdHolder, self);
    const uint32_t id = guest_thiscall(NODE_FIRST_ATTRIBUTE_VA, event->node, 0, NULL);
    const uint32_t index = id_array_find(&holder->ids, id);
    const uint32_t entry = holder->ids.data + index * (uint32_t)sizeof(uint32_t);
    uint32_t result = entry;

    if (index != holder->ids.count) {
        const uint32_t range[2] = { entry, entry + (uint32_t)sizeof(uint32_t) };
        result = guest_thiscall(DWORD_ARRAY_ERASE_VA, self + (uint32_t)offsetof(NodeIdHolder, ids), 2, range);
    }
    holder->live_nodes--;
    return result;
}

/* thiscall, (event); ret 4; reached through a vtable only, so all of eax is kept */
void containers_glue_node_id_remove(void)
{
    g_eax = node_id_remove(g_ecx, GUEST(const NodeEvent, guest_arg(0)));
    guest_return(4);
}

/* the count of nodes, the array's count, and the ids from the removed one to the last but one */
int containers_writes_node_id_remove(GuestRange *out, int max)
{
    const IdArray *ids = &GUEST(const NodeIdHolder, g_ecx)->ids;
    const uint32_t id = node_first_attribute(GUEST(const AttrNode, GUEST(const NodeEvent, guest_arg(0))->node));
    const uint32_t index = id_array_find(ids, id);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(NodeIdHolder, live_nodes), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(NodeIdHolder, ids), sizeof(uint32_t));
    if (index != ids->count)
        n = add_write_range(out, max, n, ids->data + index * (uint32_t)sizeof(uint32_t),
                            (ids->count - index - 1u) * (uint32_t)sizeof(uint32_t));
    return n;
}

/* 0x0012A790: a node has come: its id goes into the array unless it is there already, and one node more is
 * counted either way. Returns the count. */
#define ID_ARRAY_APPEND_VA 0x0012A640u           /* thiscall (place *, id) */
int memory_vector_append_writes(GuestRange *out, int max, uint32_t vec);

/* `place_out`: a word the new id's place is put in, which nothing looks at */
static uint32_t node_id_add(uint32_t self, const NodeEvent *event, uint32_t place_out)
{
    NodeIdHolder *holder = GUEST(NodeIdHolder, self);
    const uint32_t id = guest_thiscall(NODE_FIRST_ATTRIBUTE_VA, event->node, 0, NULL);
    if (id_array_find(&holder->ids, id) == holder->ids.count) {
        const uint32_t args[2] = { place_out, id };
        guest_thiscall(ID_ARRAY_APPEND_VA, self + (uint32_t)offsetof(NodeIdHolder, ids), 2, args);
    }
    return ++holder->live_nodes;
}

/* thiscall (event); ret 4; three saved registers; the argument's slot is the place's word. Reached through a
 * vtable only, so all of eax is kept. */
void containers_glue_node_id_add(void)
{
    const uint32_t entry = g_esp, event = guest_arg(0);
    g_esp = entry - 0x0Cu;
    const uint32_t count = node_id_add(g_ecx, GUEST(const NodeEvent, event), entry + 4u);
    g_esp = entry;
    g_eax = count;
    guest_return(4);
}

/* the count of nodes, and for a new id the argument's slot and an append to the array */
int containers_writes_node_id_add(GuestRange *out, int max)
{
    const IdArray *ids = &GUEST(const NodeIdHolder, g_ecx)->ids;
    const uint32_t id = node_first_attribute(GUEST(const AttrNode, GUEST(const NodeEvent, guest_arg(0))->node));
    int n = 0;
    if (id_array_find(ids, id) == ids->count) {
        n = memory_vector_append_writes(out, max, g_ecx + (uint32_t)offsetof(NodeIdHolder, ids));
        n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    }
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(NodeIdHolder, live_nodes), sizeof(uint32_t));
}

/* 0x000EBCC0: reset a group of slot members to "nothing selected": every member's slot word
 * (+0x88) becomes -1, the group's counters, selection and flags go back to their start values,
 * and the group's array of 8-byte entries (+0x20) is emptied through qword_array_erase.
 * Returns that erase's result: the new count, 0. */
#define SLOT_NONE_16   0xFFFFu
#define SLOT_NONE_8    0xFFu
#define SLOT_DEFAULT_MODE 0x200u

typedef struct {
    uint8_t  unknown_0x00[0x88];
    uint16_t slot;               /* +0x88 */
} SlotMember;
_Static_assert(offsetof(SlotMember, slot) == 0x88, "SlotMember layout");

typedef struct {
    uint8_t    unknown_0x00[0x18];
    uint32_t   members;          /* +0x18  SlotMember *[member_count] */
    uint8_t    flag;             /* +0x1C */
    uint8_t    unknown_0x1D[3];
    QwordArray entries;          /* +0x20 */
    uint16_t   counters[6];      /* +0x2C */
    uint16_t   member_count;     /* +0x38 */
    uint8_t    selected_byte;    /* +0x3A */
    uint8_t    state_byte;       /* +0x3B */
    uint8_t    unknown_0x3C[4];
    uint16_t   selected_a;       /* +0x40 */
    uint16_t   selected_b;       /* +0x42 */
    uint16_t   mode;             /* +0x44 */
    uint8_t    last_byte;        /* +0x46 */
} SlotGroup;
_Static_assert(offsetof(SlotGroup, members) == 0x18, "SlotGroup layout");
_Static_assert(offsetof(SlotGroup, entries) == 0x20, "SlotGroup layout");
_Static_assert(offsetof(SlotGroup, member_count) == 0x38, "SlotGroup layout");
_Static_assert(offsetof(SlotGroup, selected_byte) == 0x3A, "SlotGroup layout");
_Static_assert(offsetof(SlotGroup, selected_a) == 0x40, "SlotGroup layout");
_Static_assert(offsetof(SlotGroup, last_byte) == 0x46, "SlotGroup layout");

static uint32_t slot_group_reset(uint32_t self)
{
    SlotGroup *g = GUEST(SlotGroup, self);
    for (uint32_t i = 0; i < g->member_count; i++)
        GUEST(SlotMember, GUEST(const uint32_t, g->members)[i])->slot = SLOT_NONE_16;
    g->selected_b = SLOT_NONE_16;
    g->selected_a = SLOT_NONE_16;
    memset(g->counters, 0, sizeof g->counters);
    g->member_count = 0;
    g->last_byte = 0;
    g->state_byte = 0;
    g->selected_byte = SLOT_NONE_8;
    g->flag = 0;
    g->mode = SLOT_DEFAULT_MODE;
    return qword_array_erase(&g->entries, g->entries.data, g->entries.data + g->entries.count * QWORD_SIZE);
}

/* thiscall, no arguments; eax = the erase's result */
void containers_glue_slot_group_reset(void)
{
    g_eax = slot_group_reset(g_ecx);
    guest_return(0);
}

int containers_writes_slot_group_reset(GuestRange *out, int max)
{
    const SlotGroup *g = GUEST(const SlotGroup, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SlotGroup, flag),
                            (uint32_t)(sizeof(SlotGroup) - offsetof(SlotGroup, flag)));
    for (uint32_t i = 0; i < g->member_count && n >= 0; i++)
        n = add_write_range(out, max, n, GUEST(const uint32_t, g->members)[i] + (uint32_t)offsetof(SlotMember, slot),
                            sizeof(uint16_t));
    return n;
}

/* 0x000EBD40: put the renderer's draw state back to its start: the slot group at +0x4C is
 * reset (0x000EBCC0), the counters are zeroed, every "current" index becomes "none", and
 * the offset at +0xE4 flips between the two halves of a double buffer: 0 when it was at
 * or past 0x800 (signed), 0x800 otherwise. Returns that new offset. */
#define SLOT_GROUP_RESET_VA 0x000EBCC0u
#define DRAW_BUFFER_HALF    0x800

typedef struct {
    uint32_t  unknown_0x00;
    uint32_t  zero_0x04;
    uint8_t   unknown_0x08[0x14];
    uint8_t   flag_0x1C;
    uint8_t   unknown_0x1D[3];
    uint32_t  zero_0x20[7];          /* +0x20 .. +0x3B */
    uint16_t  none_0x3C[2];
    uint32_t  unknown_0x40;
    uint32_t  zero_0x44[2];
    SlotGroup slots;                 /* +0x4C */
    uint16_t  none_0x94;
    uint8_t   unknown_0x96[2];
    uint32_t  zero_0x98[2];
    uint16_t  none_0xA0;
    uint8_t   unknown_0xA2[2];
    uint16_t  none_0xA4;
    uint8_t   unknown_0xA6[2];
    uint16_t  none_0xA8[2];
    uint16_t  zero_0xAC;
    uint8_t   unknown_0xAE[2];
    uint32_t  none_0xB0;             /* all 32 bits set */
    uint32_t  none_0xB4[2];          /* 0xFFFF in a dword */
    uint16_t  none_0xBC;
    uint8_t   flag_0xBE;
    uint8_t   unknown_0xBF;
    uint32_t  zero_0xC0[2];
    uint8_t   unknown_0xC8[0x1C];
    int32_t   buffer_offset;         /* +0xE4 */
} DrawSlotState;
_Static_assert(offsetof(DrawSlotState, flag_0x1C) == 0x1C, "DrawSlotState layout");
_Static_assert(offsetof(DrawSlotState, none_0x3C) == 0x3C, "DrawSlotState layout");
_Static_assert(offsetof(DrawSlotState, slots) == 0x4C, "DrawSlotState layout");
_Static_assert(offsetof(DrawSlotState, none_0x94) == 0x94, "DrawSlotState layout");
_Static_assert(offsetof(DrawSlotState, none_0xA8) == 0xA8, "DrawSlotState layout");
_Static_assert(offsetof(DrawSlotState, none_0xB4) == 0xB4, "DrawSlotState layout");
_Static_assert(offsetof(DrawSlotState, zero_0xC0) == 0xC0, "DrawSlotState layout");
_Static_assert(offsetof(DrawSlotState, buffer_offset) == 0xE4, "DrawSlotState layout");

static int32_t draw_slot_state_reset(uint32_t self)
{
    DrawSlotState *s = GUEST(DrawSlotState, self);

    guest_thiscall(SLOT_GROUP_RESET_VA, self + (uint32_t)offsetof(DrawSlotState, slots), 0, NULL);
    memset(s->zero_0x44, 0, sizeof s->zero_0x44);
    memset(s->zero_0x20, 0, sizeof s->zero_0x20);
    s->zero_0x04 = 0;
    s->flag_0x1C = 0;
    s->none_0x3C[0] = s->none_0x3C[1] = SLOT_NONE_16;
    s->none_0x94 = SLOT_NONE_16;
    s->none_0xB4[0] = s->none_0xB4[1] = SLOT_NONE_16;
    s->none_0xBC = SLOT_NONE_16;
    memset(s->zero_0x98, 0, sizeof s->zero_0x98);
    s->zero_0xAC = 0;
    memset(s->zero_0xC0, 0, sizeof s->zero_0xC0);
    s->flag_0xBE = 0;
    s->none_0xA8[0] = s->none_0xA8[1] = SLOT_NONE_16;
    s->none_0xA4 = SLOT_NONE_16;
    s->none_0xA0 = SLOT_NONE_16;
    s->none_0xB0 = UINT32_MAX;
    s->buffer_offset = s->buffer_offset >= DRAW_BUFFER_HALF ? 0 : DRAW_BUFFER_HALF;
    return s->buffer_offset;
}

/* thiscall, no arguments; eax = the new offset */
void containers_glue_draw_slot_state_reset(void)
{
    g_eax = (uint32_t)draw_slot_state_reset(g_ecx);
    guest_return(0);
}

/* the object, and what the group's reset writes outside it: each member's slot word (its
 * entries array is erased whole, which moves nothing) */
int containers_writes_draw_slot_state_reset(GuestRange *out, int max)
{
    const SlotGroup *g = &GUEST(const DrawSlotState, g_ecx)->slots;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(DrawSlotState));
    for (uint32_t i = 0; i < g->member_count && n >= 0; i++)
        n = add_write_range(out, max, n, GUEST(const uint32_t, g->members)[i] + (uint32_t)offsetof(SlotMember, slot),
                            sizeof(uint16_t));
    return n;
}

/* 0x000F8E30: remove the last element of a counted array of dwords stored inline after the
 * count (erase of the range holding just that element, 0x00133F50's), and return the new
 * count. An empty array goes to a count of -1 (kept). */
static uint32_t inline_array_pop_back(uint32_t self)
{
    uint32_t last_item = self + (uint32_t)offsetof(InlineDwordArray, items)
                         + ((uint32_t)GUEST(const InlineDwordArray, self)->count - 1u) * (uint32_t)sizeof(uint32_t);
    return dword_array_erase(self, 0, DATA_INLINE, last_item, last_item + (uint32_t)sizeof(uint32_t));
}

void containers_glue_inline_array_pop_back(void)
{
    g_eax = inline_array_pop_back(g_ecx);
    guest_return(0);
}

int containers_writes_inline_array_pop_back(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
}

/* ---------------------------------------------------------------- binary search in a table of pairs */

/* 0x000740F0: the entry of a state table whose id range [first, last] (unsigned, both ends
 * included) covers an id, or 0 when none does. The first match wins. */
typedef struct {
    uint32_t first_id, last_id;
    uint32_t unknown_0x08;
    uint32_t handler;            /* +0x0C  called to run the state */
} StateRange;
typedef struct {
    uint32_t entries;            /* +0x00  StateRange[count] */
    uint32_t count;              /* +0x04 */
} StateRangeTable;
_Static_assert(sizeof(StateRange) == 0x10, "StateRange layout");

static uint32_t state_range_find(const StateRangeTable *table, uint32_t id)
{
    const StateRange *entries = GUEST(const StateRange, table->entries);
    for (uint32_t i = 0; i < table->count; i++)
        if (id >= entries[i].first_id && id <= entries[i].last_id)
            return table->entries + i * (uint32_t)sizeof(StateRange);
    return 0;
}

/* thiscall, one argument (the id); ret 4; eax = the entry */
void containers_glue_state_range_find(void)
{
    g_eax = state_range_find(GUEST(const StateRangeTable, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x0010BCB0: binary search of a table (a count, then 8-byte entries) sorted by an unsigned
 * key held at `key_offset` inside each entry. The entry found is reported by its address
 * (the entry's start, without the key offset: kept); when the key is not there the address
 * past the last entry is reported. The middle is (low + high) / 2, rounding toward zero. */
typedef struct { uint32_t first, second; } SearchEntry;
typedef struct {
    uint32_t    count;
    SearchEntry entries[1];      /* count of them */
} SearchTable;
_Static_assert(offsetof(SearchTable, entries) == 4, "SearchTable layout");

static uint32_t search_table_find(uint32_t table_va, uint32_t key, uint32_t key_offset)
{
    const SearchTable *table = GUEST(const SearchTable, table_va);
    uint32_t entries = table_va + (uint32_t)offsetof(SearchTable, entries);
    int32_t low = 0, high = (int32_t)(table->count - 1u);

    while (low <= high) {
        int32_t middle = (int32_t)((uint32_t)low + (uint32_t)high) / 2;
        uint32_t entry = entries + (uint32_t)middle * (uint32_t)sizeof(SearchEntry);
        uint32_t entry_key = GUEST_U32(entry + key_offset);
        if (entry_key > key)
            high = middle - 1;
        else if (entry_key < key)
            low = middle + 1;
        else
            return entry;
    }
    return entries + table->count * (uint32_t)sizeof(SearchEntry);
}

/* thiscall, (result slot, key by pointer, key offset); ret 12; the result slot gets the
 * address, eax = the result slot */
void containers_glue_search_table_find(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = search_table_find(g_ecx, GUEST_U32(guest_arg(1)), guest_arg(2));
    g_eax = out;
    guest_return(12);
}

/* ---------------------------------------------------------------- binary search in 20-byte records */

/* 0x00037E30 and 0x00038050: binary search of a table of 20-byte records sorted by a signed
 * key in their first dword (a count, the records' address at +8). The pointer to the record
 * is stored through the result slot. 0x00037E30 gives the record holding the key, or the
 * address past the last record. 0x00038050 gives the record holding the key, or the first
 * one with a larger key (the address past the last when none is). The middle is
 * (low + high) / 2, rounding toward zero. */
typedef struct { int32_t key; uint32_t unknown_0x04[4]; } KeyedRecord20;
typedef struct {
    int32_t  count;              /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t records;            /* +0x08  KeyedRecord20[count] */
} KeyedRecordTable;
_Static_assert(sizeof(KeyedRecord20) == 20, "KeyedRecord20 size");
_Static_assert(offsetof(KeyedRecordTable, records) == 8, "KeyedRecordTable layout");

/* True when a record holds the key; `last` is the index of the last record looked at
 * (0 when none was). */
static bool keyed_records_search(const KeyedRecordTable *table, int32_t key, int32_t *last)
{
    const KeyedRecord20 *records = GUEST(const KeyedRecord20, table->records);
    int32_t low = 0, high = table->count - 1;

    *last = 0;
    while (low <= high) {
        int32_t middle = (low + high) / 2;
        *last = middle;
        if (records[middle].key > key)
            high = middle - 1;
        else if (records[middle].key < key)
            low = middle + 1;
        else
            return true;
    }
    return false;
}

static uint32_t keyed_record_address(const KeyedRecordTable *table, uint32_t index)
{
    return table->records + index * (uint32_t)sizeof(KeyedRecord20);
}

static uint32_t keyed_records_find(const KeyedRecordTable *table, int32_t key)
{
    int32_t middle;

    if (keyed_records_search(table, key, &middle))
        return keyed_record_address(table, (uint32_t)middle);
    return keyed_record_address(table, (uint32_t)table->count);
}

static uint32_t keyed_records_lower_bound(const KeyedRecordTable *table, int32_t key)
{
    int32_t middle;

    if (table->count == 0)
        return table->records;
    if (!keyed_records_search(table, key, &middle) && GUEST(const KeyedRecord20, table->records)[middle].key < key)
        middle++;
    return keyed_record_address(table, (uint32_t)middle);
}

/* thiscall, (result slot, key by pointer); ret 8; eax = the result slot */
void containers_glue_keyed_records_find(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = keyed_records_find(GUEST(const KeyedRecordTable, g_ecx), (int32_t)GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

void containers_glue_keyed_records_lower_bound(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = keyed_records_lower_bound(GUEST(const KeyedRecordTable, g_ecx), (int32_t)GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

/* both store the result slot only */
int containers_writes_keyed_records(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* ---------------------------------------------------------------- unique id lists */

/* 0x00134390: add a value to the inline array of ids at +0x38E4 of the object, unless it
 * is already there. Returns the address of the element holding the value. */
typedef struct {
    uint8_t          unknown_0x0000[0x38E4];
    InlineDwordArray ids;        /* +0x38E4 */
} HasInlineIds;
_Static_assert(offsetof(HasInlineIds, ids) == 0x38E4, "HasInlineIds layout");

/* The index of the first element equal to the value; the count when there is none. */
static uint32_t inline_dword_array_index_of(const InlineDwordArray *a, uint32_t value)
{
    uint32_t i = 0;
    while (i != (uint32_t)a->count && a->items[i] != value)
        i++;
    return i;
}

static uint32_t inline_dword_array_add_unique(uint32_t self, uint32_t value)
{
    uint32_t i = inline_dword_array_index_of(GUEST(const InlineDwordArray, self), value);

    if (i != (uint32_t)GUEST(const InlineDwordArray, self)->count)
        return self + (uint32_t)offsetof(InlineDwordArray, items) + i * (uint32_t)sizeof(uint32_t);
    return inline_dword_array_append(self, value);
}

/* thiscall, (value); ret 4; eax = the element's address */
void containers_glue_inline_ids_add(void)
{
    g_eax = inline_dword_array_add_unique(g_ecx + (uint32_t)offsetof(HasInlineIds, ids), guest_arg(0));
    guest_return(4);
}

/* the count and the element after the last, which an append would fill */
int containers_writes_inline_ids_add(GuestRange *out, int max)
{
    uint32_t array = g_ecx + (uint32_t)offsetof(HasInlineIds, ids);
    uint32_t count = (uint32_t)GUEST(const InlineDwordArray, array)->count;
    int n = add_write_range(out, max, 0, array, sizeof(uint32_t));
    return add_write_range(out, max, n, array + (uint32_t)offsetof(InlineDwordArray, items) + count * (uint32_t)sizeof(uint32_t),
                           sizeof(uint32_t));
}

/* 0x00134400: take a value out of the inline array of ids at +0x38E4 of the object: the
 * first element equal to it is erased (the ones after it move down). Returns the new count
 * when something was erased, otherwise the address just past the last element. */
static uint32_t inline_ids_remove(uint32_t self, uint32_t value)
{
    uint32_t array = self + (uint32_t)offsetof(HasInlineIds, ids);
    const InlineDwordArray *a = GUEST(const InlineDwordArray, array);
    uint32_t index = inline_dword_array_index_of(a, value);
    uint32_t element = array + (uint32_t)offsetof(InlineDwordArray, items) + index * (uint32_t)sizeof(uint32_t);

    if (index == (uint32_t)a->count)
        return element;
    return dword_array_erase(array, 0, DATA_INLINE, element, element + (uint32_t)sizeof(uint32_t));
}

/* thiscall, (value); ret 4 */
void containers_glue_inline_ids_remove(void)
{
    g_eax = inline_ids_remove(g_ecx, guest_arg(0));
    guest_return(4);
}

/* the count, and the elements from the one erased on (they move down) */
int containers_writes_inline_ids_remove(GuestRange *out, int max)
{
    uint32_t array = g_ecx + (uint32_t)offsetof(HasInlineIds, ids);
    const InlineDwordArray *a = GUEST(const InlineDwordArray, array);
    uint32_t index = inline_dword_array_index_of(a, guest_arg(0));
    int n = add_write_range(out, max, 0, array, sizeof(uint32_t));

    if (index == (uint32_t)a->count)
        return n;
    return add_write_range(out, max, n,
                           array + (uint32_t)offsetof(InlineDwordArray, items) + index * (uint32_t)sizeof(uint32_t),
                           ((uint32_t)a->count - index) * (uint32_t)sizeof(uint32_t));
}

/* 0x00123700: a nonzero request adds this object's id when the flag at +0xC0
 * is clear; a zero request removes it when the flag is set. The callee receives
 * the global inline-id owner and this object as its value. */
#define INLINE_IDS_OWNER_VA 0x00286888u
#define INLINE_IDS_ADD_VA   0x00134390u
#define INLINE_IDS_REMOVE_VA 0x00134400u

typedef struct {
    uint8_t unknown_0x00[0xC0];
    uint8_t flag_0xC0;
} InlineStateOwner;
_Static_assert(offsetof(InlineStateOwner, flag_0xC0) == 0xC0, "InlineStateOwner layout");

typedef enum {
    INLINE_STATE_NONE,
    INLINE_STATE_ADD,
    INLINE_STATE_REMOVE
} InlineStateOperation;

static InlineStateOperation inline_state_operation(uint32_t self, uint32_t requested)
{
    const uint8_t current = GUEST(const InlineStateOwner, self)->flag_0xC0;
    if (requested != 0 && current == 0)
        return INLINE_STATE_ADD;
    if (requested == 0 && current == 1)
        return INLINE_STATE_REMOVE;
    return INLINE_STATE_NONE;
}

static uint32_t inline_state_result(uint32_t self, uint32_t entry_eax)
{
    return (entry_eax & 0xFFFFFF00u) | GUEST(const InlineStateOwner, self)->flag_0xC0;
}

void containers_glue_inline_ids_state_update(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t entry_esi = g_esi, entry_eax = g_eax;
    const uint32_t requested = *GUEST(uint8_t, entry + 4u);
    const InlineStateOperation op = inline_state_operation(self, requested);
    g_eax = inline_state_result(self, entry_eax);

    if (op != INLINE_STATE_NONE) {
        const uint32_t owner = GUEST_U32(INLINE_IDS_OWNER_VA);
        g_esi = self;
        g_esp = entry - 4u;                 /* the saved esi slot */
        if (op == INLINE_STATE_ADD)
            g_eax = guest_thiscall(INLINE_IDS_ADD_VA, owner, 1, &self);
        else
            g_eax = guest_thiscall(INLINE_IDS_REMOVE_VA, owner, 1, &self);
        g_esp = entry;
        g_esi = entry_esi;
        GUEST(InlineStateOwner, self)->flag_0xC0 = op == INLINE_STATE_ADD ? 1 : 0;
    }
    guest_return(8);
}

int containers_writes_inline_ids_state_update(GuestRange *out, int max)
{
    const uint32_t self = g_ecx;
    const uint32_t requested = *GUEST(uint8_t, g_esp + 4u);
    const InlineStateOperation op = inline_state_operation(self, requested);
    uint32_t owner, array;
    const InlineDwordArray *ids;
    int n;

    if (op == INLINE_STATE_NONE)
        return 0;
    owner = GUEST_U32(INLINE_IDS_OWNER_VA);
    array = owner + (uint32_t)offsetof(HasInlineIds, ids);
    ids = GUEST(const InlineDwordArray, array);
    n = add_write_range(out, max, 0, array, sizeof ids->count);
    if (op == INLINE_STATE_ADD) {
        n = add_write_range(out, max, n,
                            array + (uint32_t)offsetof(InlineDwordArray, items) +
                                (uint32_t)ids->count * (uint32_t)sizeof(uint32_t),
                            sizeof(uint32_t));
    } else {
        const uint32_t index = inline_dword_array_index_of(ids, self);
        if (index != (uint32_t)ids->count) {
            n = add_write_range(out, max, n,
                                array + (uint32_t)offsetof(InlineDwordArray, items) +
                                    index * (uint32_t)sizeof(uint32_t),
                                ((uint32_t)ids->count - index) * (uint32_t)sizeof(uint32_t));
        }
    }
    return add_write_range(out, max, n,
                           self + (uint32_t)offsetof(InlineStateOwner, flag_0xC0),
                           sizeof(uint8_t));
}

/* 0x0008DA50: take a value out of an object's three dword lists: out of the first of the
 * second and third lists that holds it, and then out of the first list, which is always
 * erased at the position found -- the end when absent, which still lowers its count by one
 * (kept). Returns the first list's count. */
typedef struct { uint32_t count; uint32_t unknown_0x04; uint32_t data; } DwordList;   /* data: uint32_t[count] */
typedef struct {
    uint32_t unknown_0x00;
    DwordList list[3];           /* +0x04 */
} HasDwordLists;
_Static_assert(offsetof(DwordList, data) == 8 && sizeof(DwordList) == 12, "DwordList layout");
_Static_assert(offsetof(HasDwordLists, list) == 4, "HasDwordLists layout");

static uint32_t dword_list_end(uint32_t list)
{
    const DwordList *l = GUEST(const DwordList, list);
    return l->data + l->count * (uint32_t)sizeof(uint32_t);
}

/* The address of the first element equal to the value; the end when there is none. */
static uint32_t dword_list_find(uint32_t list, uint32_t value)
{
    uint32_t item = GUEST(const DwordList, list)->data, end = dword_list_end(list);
    while (item != end && GUEST_U32(item) != value)
        item += (uint32_t)sizeof(uint32_t);
    return item;
}

static uint32_t dword_list_erase_at(uint32_t list, uint32_t item)
{
    return dword_array_erase(list, offsetof(DwordList, count), offsetof(DwordList, data),
                             item, item + (uint32_t)sizeof(uint32_t));
}

static uint32_t dword_lists_remove(uint32_t self, uint32_t value)
{
    uint32_t first = self + (uint32_t)offsetof(HasDwordLists, list);
    uint32_t second = first + (uint32_t)sizeof(DwordList), third = second + (uint32_t)sizeof(DwordList);
    uint32_t item = dword_list_find(second, value);

    if (item != dword_list_end(second))
        dword_list_erase_at(second, item);
    else {
        item = dword_list_find(third, value);
        if (item != dword_list_end(third))
            dword_list_erase_at(third, item);
    }
    return dword_list_erase_at(first, dword_list_find(first, value));
}

/* thiscall, (value); ret 4; eax = the first list's new count */
void containers_glue_dword_lists_remove(void)
{
    g_eax = dword_lists_remove(g_ecx, guest_arg(0));
    guest_return(4);
}

/* what erasing the element at `item` of the list writes: its count, and the tail moved down */
static int dword_list_erase_ranges(GuestRange *out, int max, int n, uint32_t list, uint32_t item)
{
    const DwordList *l = GUEST(const DwordList, list);
    int32_t tail = (int32_t)((l->count << 2) - (item + (uint32_t)sizeof(uint32_t)) + l->data) >> 2;

    n = add_write_range(out, max, n, list + (uint32_t)offsetof(DwordList, count), sizeof(uint32_t));
    if (tail > 0) {
        uint32_t bytes = (uint32_t)tail * (uint32_t)sizeof(uint32_t);
        if (bytes > 16u * 1024u)
            return -1;
        n = add_write_range(out, max, n, item, bytes);
    }
    return n;
}

int containers_writes_dword_lists_remove(GuestRange *out, int max)
{
    uint32_t first = g_ecx + (uint32_t)offsetof(HasDwordLists, list);
    uint32_t second = first + (uint32_t)sizeof(DwordList), third = second + (uint32_t)sizeof(DwordList);
    uint32_t value = guest_arg(0);
    uint32_t item = dword_list_find(second, value);
    int n = 0;

    if (item != dword_list_end(second))
        n = dword_list_erase_ranges(out, max, n, second, item);
    else {
        item = dword_list_find(third, value);
        if (item != dword_list_end(third))
            n = dword_list_erase_ranges(out, max, n, third, item);
    }
    if (n < 0)
        return -1;
    return dword_list_erase_ranges(out, max, n, first, dword_list_find(first, value));
}

/* ---- classes of indices merged by size (a disjoint-set forest) ---- */

/* A vector of int32 indices: data pointer, count, capacity (top bit a flag). */
typedef struct {
    uint32_t data;               /* int32_t[count] */
    int32_t  count;
    uint32_t capacity;
} IndexVector;

/* The merger: the forest (parents[i] >= 0 is the parent of i; a negative entry marks a
 * root and holds minus the size of its class) and a vector of class indices to resolve. */
typedef struct {
    uint32_t parents;            /* IndexVector */
    uint32_t members;            /* IndexVector */
} ClassMerger;

static int32_t *index_vector_items(uint32_t vector)
{
    return GUEST(int32_t, GUEST(const IndexVector, vector)->data);
}

/* The root of index i's class; every index on the path is re-pointed straight at it. */
static int32_t class_root_compress(int32_t *parents, int32_t i)
{
    int32_t root = i, at = i;
    if (parents[i] >= 0) {
        int32_t next = parents[i];
        do {
            root = next;
            next = parents[root];
        } while (next >= 0);
        do {
            int32_t parent = parents[at];
            parents[at] = root;
            at = parent;
        } while (parents[at] >= 0);
    }
    return root;
}

/* 0x00180A30: merge the classes of indices a and b, the one with the lower root keeping
 * it (the sizes add), and return that root. b's parent, read after a's path has been
 * compressed, is left in the first argument's slot (scratch of the original). */
static int32_t class_merge(const ClassMerger *m, int32_t a, int32_t b, uint32_t *b_parent_slot)
{
    int32_t *parents = index_vector_items(m->parents);
    int32_t root_a = class_root_compress(parents, a);
    int32_t root_b;

    *b_parent_slot = (uint32_t)parents[b];
    root_b = class_root_compress(parents, b);
    if (root_a == root_b)
        return root_b;
    if (root_a < root_b) {
        parents[root_a] += parents[root_b];
        parents[root_b] = root_a;
        return root_a;
    }
    parents[root_b] += parents[root_a];
    parents[root_a] = root_b;
    return root_b;
}

/* thiscall, (a, b); ret 8; eax = the merged class's root */
void containers_glue_class_merge(void)
{
    g_eax = (uint32_t)class_merge(GUEST(const ClassMerger, g_ecx), (int32_t)guest_arg(0),
                                  (int32_t)guest_arg(1), GUEST(uint32_t, g_esp + 4));
    guest_return(8);
}

int containers_writes_class_merge(GuestRange *out, int max)
{
    const ClassMerger *m = GUEST(const ClassMerger, g_ecx);
    const IndexVector *parents = GUEST(const IndexVector, m->parents);
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
    return add_write_range(out, max, n, parents->data, (uint32_t)parents->count * (uint32_t)sizeof(int32_t));
}

/* 0x00180AF0: replace every member index by the root of its class (the forest read as it
 * is, nothing compressed beyond the members themselves): first the forest's own entries
 * that point at a non-root, then the members. Returns the end of the member data (what
 * the original leaves in its result register). */
/* Point entry `at` straight at its class's root, one step at a time. */
static void class_entry_resolve(const int32_t *parents, int32_t *at)
{
    while (parents[*at] >= 0)
        *at = parents[*at];
}

static uint32_t class_resolve_all(const ClassMerger *m)
{
    const IndexVector *forest = GUEST(const IndexVector, m->parents);
    const IndexVector *members = GUEST(const IndexVector, m->members);
    int32_t *parents = index_vector_items(m->parents);
    uint32_t at, end;

    end = forest->data + (uint32_t)forest->count * (uint32_t)sizeof(int32_t);
    for (at = forest->data; at != end; at += (uint32_t)sizeof(int32_t)) {
        int32_t *entry = GUEST(int32_t, at);
        if (*entry >= 0)
            class_entry_resolve(parents, entry);
    }
    end = members->data + (uint32_t)members->count * (uint32_t)sizeof(int32_t);
    for (at = members->data; at != end; at += (uint32_t)sizeof(int32_t))
        class_entry_resolve(parents, GUEST(int32_t, at));
    return end;
}

/* thiscall, no arguments; eax = the end of the member data */
void containers_glue_class_resolve_all(void)
{
    g_eax = class_resolve_all(GUEST(const ClassMerger, g_ecx));
    guest_return(0);
}

int containers_writes_class_resolve_all(GuestRange *out, int max)
{
    const ClassMerger *m = GUEST(const ClassMerger, g_ecx);
    const IndexVector *forest = GUEST(const IndexVector, m->parents);
    const IndexVector *members = GUEST(const IndexVector, m->members);
    int n = add_write_range(out, max, 0, forest->data, (uint32_t)forest->count * (uint32_t)sizeof(int32_t));
    return add_write_range(out, max, n, members->data, (uint32_t)members->count * (uint32_t)sizeof(int32_t));
}

/* 0x0001E770: erase [first, last) of an array of 8-byte elements (count +0x04, data +0x0C):
 * the tail after `last` moves down to `first` and the count drops by the number removed
 * (as qword_array_erase, for a layout with the count and data further in). Returns the new
 * count. */
static QwordErasePlan sized_qword_erase_plan(const SizedArray *arr, uint32_t first, uint32_t last)
{
    uint32_t end = arr->data + (uint32_t)arr->count * QWORD_SIZE;
    QwordErasePlan p;
    p.removed = (int32_t)(last - first) / (int32_t)QWORD_SIZE;       /* arithmetic shift in the original */
    p.tail = (int32_t)(end - last) / (int32_t)QWORD_SIZE;
    p.first_index = (int32_t)(first - arr->data) / (int32_t)QWORD_SIZE;
    return p;
}

static uint32_t sized_qword_array_erase(SizedArray *arr, uint32_t first, uint32_t last)
{
    QwordErasePlan p = sized_qword_erase_plan(arr, first, last);
    for (int32_t k = 0; k < p.tail; k++) {
        Qword *items = GUEST(Qword, arr->data);
        items[p.first_index + k] = items[p.first_index + p.removed + k];
    }
    arr->count -= p.removed;
    return (uint32_t)arr->count;
}

void containers_glue_sized_qword_array_erase(void)
{
    g_eax = sized_qword_array_erase(GUEST(SizedArray, g_ecx), guest_arg(0), guest_arg(1));
    guest_return(8);
}

int containers_writes_sized_qword_array_erase(GuestRange *out, int max)
{
    const SizedArray *arr = GUEST(const SizedArray, g_ecx);
    QwordErasePlan p = sized_qword_erase_plan(arr, guest_arg(0), guest_arg(1));
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SizedArray, count), sizeof(int32_t));
    if (n >= 0 && p.tail > 0)
        n = add_write_range(out, max, n, arr->data + (uint32_t)p.first_index * QWORD_SIZE,
                            (uint32_t)p.tail * QWORD_SIZE);
    return n;
}

/* 0x0008AF50: remove the entry for a key from the owner's sorted pair table (at +0x3A4C).
 * Look the key up as 0x0008AD10 does; when it is there, erase that one 8-byte entry (the
 * tail moves down, the count drops by one). Returns whether an entry was removed, and the
 * new count then. The search leaves the entry's address in the argument's own slot (kept). */
static bool sorted_pair_table_erase(uint32_t table_va, uint32_t key, uint32_t key_local,
                                    uint32_t result_slot, uint32_t *remaining)
{
    uint32_t entry = sorted_pair_table_find(table_va, key, key_local, result_slot);
    if (entry == 0)
        return false;
    *remaining = sized_qword_array_erase(GUEST(SizedArray, table_va), entry, entry + (uint32_t)sizeof(KeyValue));
    return true;
}

/* thiscall, one argument (the key); ret 4. eax is the new count when an entry went, else
 * what the search left in the argument's slot (the end of the entries). The search's key
 * local and the callees' frames sit where the original's did. */
void containers_glue_sorted_pair_table_erase(void)
{
    uint32_t entry = g_esp, owner = g_ecx, key = guest_arg(0), remaining = 0;
    bool erased;
    g_esp = entry - 0x14u;
    erased = sorted_pair_table_erase(owner + (uint32_t)offsetof(OwnerOfPairTable, table), key,
                                     entry - 0x10u, entry + 4u, &remaining);
    g_esp = entry;
    g_eax = erased ? remaining : GUEST_U32(entry + 4u);
    guest_return(4);
}

/* the argument's slot, the count, and every entry (the tail that moves is part of them) */
int containers_writes_sorted_pair_table_erase(GuestRange *out, int max)
{
    uint32_t table_va = g_ecx + (uint32_t)offsetof(OwnerOfPairTable, table);
    const SortedPairTable *table = GUEST(const SortedPairTable, table_va);
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
    n = add_write_range(out, max, n, table_va + (uint32_t)offsetof(SortedPairTable, count), sizeof(uint32_t));
    return add_write_range(out, max, n, table->entries, table->count * (uint32_t)sizeof(KeyValue));
}

/* ------------------------------------------------- easy batch (issue: easy 13) */

/* 0x000660E0, 0x0002EAA0: look a key up in an open-addressed table. The table
 * holds a mask (+0x00, also the probe bound), a record array (+0x04) and a
 * parallel state array (+0x08). Starting at key & mask it probes forward
 * (wrapping on the mask) while the state is 0 and the record's key differs;
 * a state of 2 or an exhausted probe means absent. *out is set to the record's
 * address, or the sentinel 0xA00FA00F when absent. The two routines differ only
 * in the record size (12 vs 24 bytes). */
#define BUCKET_NONE 0xA00FA00Fu

typedef struct {
    uint32_t mask;               /* +0x00  also the probe bound (signed) */
    uint32_t records;            /* +0x04  BucketRec12 / BucketRec24[count] */
    uint32_t states;             /* +0x08  uint32_t[count] */
} BucketTable;

typedef struct { uint32_t key; uint32_t unknown_0x04, unknown_0x08; } BucketRec12;
typedef struct {
    uint32_t key;
    uint32_t unknown_0x04[5];
} BucketRec24;
_Static_assert(sizeof(BucketRec12) == 12, "BucketRec12 size");
_Static_assert(sizeof(BucketRec24) == 24, "BucketRec24 size");

static void bucket_find(const BucketTable *t, uint32_t keyptr, uint32_t *out)
{
    int32_t mask = (int32_t)t->mask;
    const uint32_t *states;
    const BucketRec12 *recs;
    uint32_t i, probes;
    if (mask < 0) { *out = BUCKET_NONE; return; }
    states = GUEST(const uint32_t, t->states);
    recs = GUEST(const BucketRec12, t->records);
    i = t->mask & *GUEST(const uint32_t, keyptr);
    for (probes = 0; probes <= (uint32_t)mask; probes++) {
        if (states[i] == 2) { *out = BUCKET_NONE; return; }
        if (states[i] == 0 && recs[i].key == *GUEST(const uint32_t, keyptr)) {
            *out = t->records + i * (uint32_t)sizeof(BucketRec12);
            return;
        }
        i = (i + 1) & t->mask;
    }
    *out = BUCKET_NONE;
}

static void bucket_find24(const BucketTable *t, uint32_t keyptr, uint32_t *out)
{
    int32_t mask = (int32_t)t->mask;
    const uint32_t *states;
    const BucketRec24 *recs;
    uint32_t i, probes;
    if (mask < 0) { *out = BUCKET_NONE; return; }
    states = GUEST(const uint32_t, t->states);
    recs = GUEST(const BucketRec24, t->records);
    i = t->mask & *GUEST(const uint32_t, keyptr);
    for (probes = 0; probes <= (uint32_t)mask; probes++) {
        if (states[i] == 2) { *out = BUCKET_NONE; return; }
        if (states[i] == 0 && recs[i].key == *GUEST(const uint32_t, keyptr)) {
            *out = t->records + i * (uint32_t)sizeof(BucketRec24);
            return;
        }
        i = (i + 1) & t->mask;
    }
    *out = BUCKET_NONE;
}

void containers_glue_bucket_find(void)   /* 0x000660E0 */
{
    bucket_find(GUEST(const BucketTable, g_ecx), guest_arg(1), GUEST(uint32_t, guest_arg(0)));
    guest_return(8);
}

void containers_glue_bucket_find24(void) /* 0x0002EAA0 */
{
    bucket_find24(GUEST(const BucketTable, g_ecx), guest_arg(1), GUEST(uint32_t, guest_arg(0)));
    guest_return(8);
}

int containers_writes_bucket_find(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* 0x00069170: set or clear flag bits on a record from the name crc (0x000D54A0)
 * of a string: each known name turns one option on or off in the flags word at
 * arg1; an unknown name leaves it alone. */
#define STRING_CRC_VA 0x000D54A0u   /* fastcall: ecx = the string, edx = the seed */

static void name_flags_apply(uint32_t name, uint32_t *flags)
{
    uint32_t crc = guest_call(STRING_CRC_VA, name, 0, 0, NULL);
    switch (crc) {
    case 0x6C4DCDEAu: *flags |= 0x1u;    break;
    case 0xB8586215u: *flags |= 0x2u;    break;
    case 0x02A2482Au: *flags |= 0x4u;    break;
    case 0xF6AF716Cu: *flags |= 0x8u;    break;
    case 0x0A744BC3u: *flags &= ~0x40u;  break;
    case 0x48A807EFu: *flags &= ~0x20u;  break;
    case 0x607805E6u: *flags &= ~0x10u;  break;
    case 0x09E49F3Au: *flags &= ~0x1000u; break;
    case 0x76E67B07u: *flags = (*flags & ~0x600u) | 0x100u; break;
    case 0xB0C6B911u: *flags = (*flags & ~0x500u) | 0x200u; break;
    case 0x4F640035u: *flags = (*flags & ~0x300u) | 0x400u; break;
    case 0x74789EF6u: *flags |= 0x800u;  break;
    case 0xED18AA75u: *flags &= ~0x80u;  break;
    default: break;
    }
}

void containers_glue_name_flags_apply(void)
{
    name_flags_apply(guest_arg(0), GUEST(uint32_t, guest_arg(1)));
    guest_return(8);
}

int containers_writes_name_flags(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(1), sizeof(uint32_t));
}


/* 0x00093BF0: erase the node range [self->first, self) from the list at self:
 * node_list_erase(self, [self], self) with the result parked in a frame slot
 * nobody reads. The original builds that frame word for word and passes its
 * address as `out`; the slot is below esp, invisible to the caller.
 * ecx = list; ret 4; eax = the frame slot address. */
#define NODE_LIST_ERASE_93BF0_VA 0x000FACE0u

static uint32_t node_list_erase_self(uint32_t list, uint32_t out_slot)
{
    const uint32_t first = GUEST_U32(list);
    const uint32_t args[3] = { out_slot, first, list };
    GUEST_U32(out_slot) = list;
    guest_call(NODE_LIST_ERASE_93BF0_VA, list, first, 3, args);
    return out_slot;
}

void containers_glue_node_list_erase_self(void)
{
    g_eax = node_list_erase_self(g_ecx, g_esp - 4u);
    guest_return(0);
}

int containers_writes_node_list_erase_self(GuestRange *out, int max)
{
    uint32_t first = GUEST_U32(g_ecx), last = g_ecx, node = first;
    int n = 0, steps = 0;
    if (first == last)
        return 0;                       /* callee writes only the frame slot */
    if (add_range(out, &n, max, g_ecx + 0x10u, 4u)) return -1;
    if (add_range(out, &n, max, GUEST(ListNode, first)->prev, 4u)) return -1;
    if (add_range(out, &n, max, last + 4u, 4u)) return -1;
    while (node != last) {
        if (++steps > 64 || add_range(out, &n, max, node, sizeof(ListNode))) return -1;
        node = GUEST(ListNode, node)->next;
    }
    return n;
}

/* 0x000DDF10: destructor of the class 0x234014: set the class word, then
 * erase the node list at each of six list heads inside self
 * (offsets 0xA8, 0x94, 0x80, 0x6C, 0x58, 0x44), each call shaped
 * node_list_erase(head, [head], head) with the result parked in a scratch
 * slot below the frame. thiscall, no stack args; ret. */
static void erase_six_lists_impl(uint32_t self, uint32_t scratch)
{
    static const uint32_t k_offs[6] = { 0xA8u, 0x94u, 0x80u, 0x6Cu, 0x58u, 0x44u };
    GUEST_U32(self) = 0x00234014u;
    for (int i = 0; i < 6; i++) {
        const uint32_t head = self + k_offs[i];
        const uint32_t args[3] = { scratch, GUEST_U32(head), head };
        guest_call_raw(0x000FACE0u, head, 0u, 3u, args);
    }
}

void containers_glue_erase_six_lists(void)
{
    erase_six_lists_impl(g_ecx, g_esp - 4u);
    guest_return(0);
}

int containers_writes_erase_six_lists(GuestRange *out, int max)
{
    static const uint32_t k_offs[6] = { 0xA8u, 0x94u, 0x80u, 0x6Cu, 0x58u, 0x44u };
    int n = 0, steps = 0;
    if (add_range(out, &n, max, g_ecx, 4u)) return -1;
    for (int i = 0; i < 6; i++) {
        const uint32_t head = g_ecx + k_offs[i];
        const uint32_t first = GUEST_U32(head), last = head;
        uint32_t node = first;
        if (first == last) {
            if (add_range(out, &n, max, head, 4u)) return -1;
            continue;
        }
        if (add_range(out, &n, max, head + 0x10u, 4u)) return -1;
        if (add_range(out, &n, max, GUEST(const ListNode, first)->prev, 4u)) return -1;
        if (add_range(out, &n, max, last + 4u, 4u)) return -1;
        while (node != last) {
            if (++steps > 64) return -1;
            if (add_range(out, &n, max, node, sizeof(ListNode))) return -1;
            node = GUEST(const ListNode, node)->next;
        }
    }
    return n;
}

/* 0x000CE8A0: indexed table lookup: table = self's pointer table at
 * +0x3404[arg0]; when nonzero, probe it for key [arg1]; the found entry
 * (or the not-found marker) lands back in the caller's arg0 slot and the
 * return is 1 when found, 0 when the table was null or the key absent. */
typedef struct {
    uint8_t  unknown_0x00[0x3404];
    uint32_t tables_0x3404[];
} TablesCE8A0;

static uint32_t lookup_flag(uint32_t self, uint32_t idx, uint32_t out_slot)
{
    const TablesCE8A0 *t = GUEST(const TablesCE8A0, self);
    const uint32_t table = t->tables_0x3404[idx];
    uint32_t args[2];
    if (!table)
        return idx & ~0xFFu;             /* only al is cleared (kept) */
    args[0] = out_slot;
    args[1] = out_slot + 4u;
    guest_call_raw(0x0019E6E0u, table, 0u, 2u, args);
    return GUEST_U32(out_slot) != PROBE_NOT_FOUND ? 1u : 0u;
}
void containers_glue_lookup_flag(void)
{
    g_eax = lookup_flag(g_ecx, guest_arg(0), g_esp + 4u);
    guest_return(8);
}
int containers_writes_lookup_flag(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, 4u);
}

/* 0x000F9020: empty the global pair set, first pair first: each is taken out and its node given back
 * before its a is told (slot +0x10 of a's vtable, with the pair), so what that adds is met too. */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t pair_event; } PairOwnerClass;          /* +0x10  (pair) */
_Static_assert(offsetof(PairOwnerClass, pair_event) == 0x10, "PairOwnerClass layout");
typedef struct { uint32_t a, b; } PairTaken;

static void pair_set_take_first(PairSet *set, PairTaken *pair)
{
    const uint32_t node_va = set->next;
    PairNode *node = GUEST(PairNode, node_va);

    pair->a = node->a;
    pair->b = node->b;
    GUEST(PairNode, node->prev)->next = node->next;
    GUEST(PairNode, node->next)->prev = node->prev;
    node->prev = 0;
    set->used--;
    node->next = set->free_list;
    set->free_list = node_va;
    set->count--;
}

static void pair_set_drain(uint32_t pair_va)
{
    const PairTaken *pair = GUEST(const PairTaken, pair_va);
    while (GUEST(const PairSet, GUEST_U32(PAIR_SET_HOLDER))->count != 0) {
        pair_set_take_first(GUEST(PairSet, GUEST_U32(PAIR_SET_HOLDER)), GUEST(PairTaken, pair_va));
        guest_thiscall(GUEST(const PairOwnerClass, GUEST_U32(pair->a))->pair_event, pair->a, 1, &pair_va);
    }
}

/* no arguments, not even ecx; plain ret; no caller reads a result. The pair is a local under the
 * return address. What the owners write is not known: small_writes_decline. */
void containers_glue_pair_set_drain(void)
{
    const uint32_t entry = g_esp, pair = entry - (uint32_t)sizeof(PairTaken);
    g_esp = entry - 12u;
    pair_set_drain(pair);
    g_esp = entry;
    guest_return(0);
}

/* 0x00136E70: give a compound object one more part: its shape at the end of the list at +0x88, and a word
 * that goes with it at the end of an array made with the first one. Returns the number of parts. */
#define COMPOUND_ALLOC_VA     0x0006B6F0u            /* cdecl (bytes) */
#define INLINE_ARRAY_ROOM_VA  0x001342B0u            /* thiscall (to, from): inline_dword_array_make_room */
enum { COMPOUND_PARTS_MOST = 50 };
typedef struct { int32_t count; uint32_t word[COMPOUND_PARTS_MOST]; } CompoundWords;          /* +0x04 */
typedef struct {
    uint8_t  unknown_0x00[0x88];
    uint32_t shapes;             /* +0x88  addresses */
    uint32_t count;              /* +0x8C */
    uint32_t words;              /* +0x90  CompoundWords *, 0 until the first part */
} CompoundParts;
_Static_assert(sizeof(CompoundWords) == 0xCC, "CompoundWords size");
_Static_assert(offsetof(CompoundParts, shapes) == 0x88, "CompoundParts layout");
_Static_assert(offsetof(CompoundParts, words) == 0x90, "CompoundParts layout");

/* what an allocation and a free write (memory.c, types/heap.h) */
int memory_alloc_16_writes(GuestRange *out, int max, int n, uint32_t size);
int memory_alloc_16_object_writes(GuestRange *out, int max, int n, uint32_t size);
int memory_free_writes(GuestRange *out, int max, int n, uint32_t block);

static uint32_t compound_words_create(uint32_t passing)
{
    const uint32_t bytes = (uint32_t)sizeof(CompoundWords);
    const uint32_t words = guest_thiscall(COMPOUND_ALLOC_VA, passing, 1, &bytes);
    if (words)
        GUEST(CompoundWords, words)->count = 0;
    return words;
}

static uint32_t compound_words_at(uint32_t words_va, int32_t index)
{
    return words_va + (uint32_t)offsetof(CompoundWords, word) + (uint32_t)index * (uint32_t)sizeof(uint32_t);
}

static uint32_t compound_add_part(CompoundParts *c, uint32_t shape, uint32_t word)
{
    GUEST(uint32_t, c->shapes)[c->count] = shape;
    c->count++;
    if (!c->words)
        c->words = compound_words_create(c->count);
    const uint32_t words = c->words;
    const int32_t index = GUEST(const CompoundWords, words)->count;
    const uint32_t room[2] = { compound_words_at(words, index + 1), compound_words_at(words, index) };
    guest_thiscall(INLINE_ARRAY_ROOM_VA, words, 2, room);
    const uint32_t place = compound_words_at(words, index);
    if (place)
        *GUEST(uint32_t, place) = word;
    return c->count;
}

/* thiscall (shape, word); ret 8; three saved registers */
void containers_glue_compound_add_part(void)
{
    const uint32_t entry = g_esp, shape = guest_arg(0), word = guest_arg(1);
    g_esp = entry - 0x0Cu;
    g_eax = compound_add_part(GUEST(CompoundParts, g_ecx), shape, word);
    g_esp = entry;
    guest_return(8);
}

/* The shape's place, the count and the array's address, and the array's count and new word; for the first
 * part the allocation, whose block holds the array. -1 when no free block fits: the original would go on
 * with an array at address 0. */
int containers_writes_compound_add_part(GuestRange *out, int max)
{
    const CompoundParts *c = GUEST(const CompoundParts, g_ecx);
    int n = add_write_range(out, max, 0, c->shapes + c->count * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(CompoundParts, count), 2 * sizeof(uint32_t));
    if (c->words) {
        n = add_write_range(out, max, n, c->words, sizeof(int32_t));
        return add_write_range(out, max, n, compound_words_at(c->words, GUEST(const CompoundWords, c->words)->count),
                               sizeof(uint32_t));
    }
    const int allocated = memory_alloc_16_writes(out, max, n, (uint32_t)sizeof(CompoundWords));
    n = memory_alloc_16_object_writes(out, max, n, (uint32_t)sizeof(CompoundWords));
    return allocated < 0 || n == allocated ? -1 : n;         /* the block is one range more when there is one */
}

/* 0x00094D40: make the array hold one entry for each name of a list that names a resource which is there
 * (inline_array24_set_only's entries, above), and free the list. A name of 0 ends it at once: the list is
 * emptied first then. */
#define NAMED_RESOURCE_FIND_VA 0x000954D0u           /* thiscall (name) -> resource, or 0 */
#define NAME_LIST_ERASE_VA     0x00011C50u           /* thiscall (first, last) */
#define NAME_LIST_FREE_VA      0x0006B710u           /* cdecl (block) */
typedef struct { uint32_t count, capacity, names; } NameList;                                  /* checksums */
_Static_assert(offsetof(NameList, names) == 8, "NameList layout");

static void inline_array24_append_resource(uint32_t self, uint32_t resource, uint32_t value, uint32_t element_va,
                                           uint32_t result_va)
{
    ObjectElement24 *element = GUEST(ObjectElement24, element_va);
    element->object = resource;
    element->value = value;
    element->zero[0] = element->zero[1] = element->zero[2] = 0;
    element->object_field_0x10 = GUEST(const ArrayEntrySource, resource)->field_0x10;
    const uint32_t args[3] = { result_va, inline_array24_at(self, GUEST(const InlineArray24, self)->count), element_va };
    guest_thiscall(INLINE_ARRAY24_INSERT_VA, self, 3, args);
}

/* `list_va`: the caller's list, passed by value; `element_va` and `result_va`: room for an entry and for the
 * address it is put at */
static void inline_array24_set_named(uint32_t self, uint32_t list_va, uint32_t value, uint32_t element_va, uint32_t result_va)
{
    const NameList *list = GUEST(const NameList, list_va);
    const uint32_t all[2] = { inline_array24_at(self, 0), inline_array24_at(self, GUEST(const InlineArray24, self)->count) };
    guest_thiscall(INLINE_ARRAY24_ERASE_VA, self, 2, all);
    const uint32_t names[2] = { list->names, list->names + list->count * (uint32_t)sizeof(uint32_t) };
    for (uint32_t at = names[0]; at != names[1]; at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t name = GUEST_U32(at);
        if (!name) {
            guest_thiscall(NAME_LIST_ERASE_VA, list_va, 2, names);
            break;
        }
        const uint32_t resource = guest_thiscall(NAMED_RESOURCE_FIND_VA, name, 0, NULL);
        if (resource)
            inline_array24_append_resource(self, resource, value, element_va, result_va);
    }
    guest_thiscall(NAME_LIST_FREE_VA, 0, 1, &list->names);
}

/* thiscall (count, capacity, block, value), ret 0x10: the list by value, then what each entry is given.
 * Eight words of locals, among them where the insert puts an entry's address and then the entry itself, and
 * four saved registers. After the walk the original also closes an empty gap in the list, which does nothing. No
 * caller reads a result. */
void containers_glue_inline_array24_set_named(void)
{
    const uint32_t entry = g_esp, value = guest_arg(3);
    g_esp = entry - 0x30u;
    inline_array24_set_named(g_ecx, entry + 4u, value, entry - 0x18u, entry - 0x1Cu);
    g_esp = entry;
    guest_return(16);
}

/* The array with an entry for every name (more than is written when some are not there), the list's count,
 * and the free of its block. */
int containers_writes_inline_array24_set_named(GuestRange *out, int max)
{
    const uint32_t count = guest_arg(0);
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)offsetof(InlineArray24, elements) + count * (uint32_t)sizeof(Element24));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    return n < 0 ? -1 : memory_free_writes(out, max, n, guest_arg(2));
}

/* 0x0001A1F0: take the elements first .. last (not included) out of an array of objects it owns:
 * delete each one (its vtable +0x08; a null one is passed over), then close the gap. */
#define DELETE_AND_FREE 1u
typedef struct { uint32_t count, capacity, block; } OwnedObjectArray;      /* +0x08  object pointers */
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t delete_object; } OwnedObjectVtable; /* +0x08: (free it too) */
_Static_assert(offsetof(OwnedObjectArray, block) == 0x08, "OwnedObjectArray layout");
_Static_assert(offsetof(OwnedObjectVtable, delete_object) == 0x08, "OwnedObjectVtable layout");

static void owned_objects_erase(OwnedObjectArray *array, uint32_t first, uint32_t last)
{
    const uint32_t word = (uint32_t)sizeof(uint32_t), flags = DELETE_AND_FREE;
    for (uint32_t place = first; place != last; place += word) {
        const uint32_t object = GUEST_U32(place);
        if (object)
            guest_thiscall(GUEST(const OwnedObjectVtable, GUEST_U32(object))->delete_object, object, 1, &flags);
    }
    const uint32_t end = array->block + array->count * word;
    const int32_t tail = (int32_t)(end - last) >> 2, removed = (int32_t)(last - first) >> 2;
    const int32_t index = (int32_t)(first - array->block) >> 2;                 /* in words, rounded down */
    for (int32_t i = 0; i < tail; i++)
        GUEST(uint32_t, array->block)[index + i] = GUEST(const uint32_t, array->block)[index + removed + i];
    array->count -= (uint32_t)removed;
}

/* thiscall (first, last), ret 8, four saved registers; no caller reads a result. The deletes may write
 * anywhere: objects_writes_decline. */
void containers_glue_owned_objects_erase(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    owned_objects_erase(GUEST(OwnedObjectArray, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}

/* 0x0001A320: a character's own objects (the array at +0x1B0; its vtable +0x108): delete them all. */
#define OWNED_OBJECTS_ERASE_VA 0x0001A1F0u          /* thiscall (first, last) */
typedef struct { uint8_t unknown_0x000[0x1B0]; OwnedObjectArray owned; } ObjectsOwner1B0;
_Static_assert(offsetof(ObjectsOwner1B0, owned) == 0x1B0, "ObjectsOwner1B0 layout");

static void character_owned_objects_clear(uint32_t character)
{
    const OwnedObjectArray *owned = &GUEST(const ObjectsOwner1B0, character)->owned;
    const uint32_t range[2] = { owned->block, owned->block + owned->count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(OWNED_OBJECTS_ERASE_VA, character + (uint32_t)offsetof(ObjectsOwner1B0, owned), 2, range);
}

/* thiscall, plain ret, one saved register; no caller reads a result. Declined as the erase. */
void containers_glue_character_owned_objects_clear(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    character_owned_objects_clear(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00028560: the deleting destructor of the classes that add nothing to the 0x0022803C one
 * (array_owner_derived_delete, above); four vtables hold it. */
#define DESTROY_22803C_VA 0x000299B0u

static uint32_t state_22803c_delete(uint32_t self, uint32_t flags)
{
    guest_thiscall(DESTROY_22803C_VA, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* thiscall (delete flags), ret 4, one saved register; the object is the result */
void containers_glue_state_22803c_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = state_22803c_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x000357C0: take the 40-byte records first .. last (not included) out of a vector of them.
 * Returns how many are left. */
enum { RECORD_40_COPIED_AT_ONCE = 4 };
typedef struct { uint32_t word[10]; } Record40;
typedef struct { uint32_t count, capacity, block; } Record40Vector;        /* +0x08  Record40[] */
typedef struct { uint32_t first, last; } Record40Slots;                    /* the arguments, reused below */
_Static_assert(sizeof(Record40) == 40, "Record40 size");

static int32_t record40_span(uint32_t from, uint32_t to) { return (int32_t)(to - from) / (int32_t)sizeof(Record40); }

/* The original copies four records at a time and then the rest; when there are four or more, it
 * leaves the number copied that way in the first argument's place and 0 in the second's (kept). */
static uint32_t record40_vector_erase(Record40Vector *vector, Record40Slots *slots)
{
    const uint32_t first = slots->first, last = slots->last;
    const int32_t removed = record40_span(first, last), index = record40_span(vector->block, first);
    const int32_t tail = record40_span(last, vector->block + vector->count * (uint32_t)sizeof(Record40));
    Record40 *to = GUEST(Record40, vector->block) + index;
    for (int32_t i = 0; i < tail; i++)
        to[i] = to[i + removed];
    if (tail >= RECORD_40_COPIED_AT_ONCE)
        *slots = (Record40Slots){ (uint32_t)(tail / RECORD_40_COPIED_AT_ONCE * RECORD_40_COPIED_AT_ONCE), 0 };
    vector->count -= (uint32_t)removed;
    return vector->count;
}

/* thiscall (first, last), ret 8; what is left is the result */
void containers_glue_record40_vector_erase(void)
{
    g_eax = record40_vector_erase(GUEST(Record40Vector, g_ecx), GUEST(Record40Slots, g_esp + 4u));
    guest_return(8);
}

int containers_writes_record40_vector_erase(GuestRange *out, int max)
{
    const Record40Vector *vector = GUEST(const Record40Vector, g_ecx);
    const uint32_t last = guest_arg(1);
    const int32_t tail = record40_span(last, vector->block + vector->count * (uint32_t)sizeof(Record40));
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(Record40Slots));
    if (tail <= 0)
        return n;
    const uint32_t to = vector->block + (uint32_t)record40_span(vector->block, guest_arg(0)) * (uint32_t)sizeof(Record40);
    return add_write_range(out, max, n, to, (uint32_t)tail * (uint32_t)sizeof(Record40));
}

/* 0x000306D0: let go of every Lua value an object keeps in the registry: the values of its three
 * hash tables, which are emptied, and one reference beside each table, which becomes "none" (-2). */
#define LUA_UNREF_CHECKED_VA  0x00139270u    /* thiscall on the Lua state: (reference) */
#define LUA_TABLE_SLOT_RELEASE_VA       0x000909C0u    /* thiscall on the table: (index): slot_table_release */
#define LUA_NO_REFERENCE      0xFFFFFFFEu
enum { LUA_REFERENCE_TABLES = 3, SLOT_IN_USE = 0 };
typedef struct { uint32_t key, reference; } LuaReferenceEntry;
typedef struct { uint8_t unknown_0x00[0x3048]; uint32_t lua; } LuaWorld;                  /* +0x3048 */
typedef struct {
    uint32_t  unknown_0x00;
    uint32_t  reference[LUA_REFERENCE_TABLES];      /* +0x04 */
    SlotTable table[LUA_REFERENCE_TABLES];          /* +0x10  its word +0x04: LuaReferenceEntry[] */
} LuaReferenceOwner;
_Static_assert(offsetof(LuaWorld, lua) == 0x3048, "LuaWorld layout");
_Static_assert(offsetof(LuaReferenceOwner, table) == 0x10, "LuaReferenceOwner layout");
_Static_assert(sizeof(SlotTable) == 0x10, "SlotTable size");

static void lua_reference_drop(uint32_t reference)
{
    guest_thiscall(LUA_UNREF_CHECKED_VA, GUEST(const LuaWorld, world_va())->lua, 1, &reference);
}

static void lua_reference_table_clear(const SlotTable *table, uint32_t table_va)
{
    for (int32_t i = 0; i < (int32_t)(table->mask + 1u); i++)
        if (GUEST(const uint32_t, table->states)[i] == SLOT_IN_USE)
            lua_reference_drop(GUEST(const LuaReferenceEntry, table->unknown_0x04)[i].reference);
    for (uint32_t i = 0; (int32_t)i <= (int32_t)table->mask; i++)
        if (GUEST(const uint32_t, table->states)[i] == SLOT_IN_USE)
            guest_thiscall(LUA_TABLE_SLOT_RELEASE_VA, table_va, 1, &i);
}

static void lua_references_drop_all(uint32_t owner_va)
{
    LuaReferenceOwner *owner = GUEST(LuaReferenceOwner, owner_va);
    const uint32_t tables_va = owner_va + (uint32_t)offsetof(LuaReferenceOwner, table);
    for (uint32_t i = 0; i < LUA_REFERENCE_TABLES; i++) {
        lua_reference_table_clear(&owner->table[i], tables_va + i * (uint32_t)sizeof(SlotTable));
        lua_reference_drop(owner->reference[i]);
        owner->reference[i] = LUA_NO_REFERENCE;
    }
}

/* thiscall, no arguments, four saved registers, plain ret; no caller reads a result */
void containers_glue_lua_references_drop_all(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    lua_references_drop_all(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The object; every table's states; and for each reference that is one (not negative) its entry's link in
 * the registry's free chain, and that chain's head (as objects_writes_lua_unref has them). */
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t references; uint32_t unknown_0x54, free_head; } LuaRegistryState;
typedef struct { uint32_t word[2], next_free; } LuaRegistryEntry;
_Static_assert(offsetof(LuaRegistryState, references) == 0x50, "LuaRegistryState layout");
_Static_assert(offsetof(LuaRegistryState, free_head) == 0x58, "LuaRegistryState layout");
_Static_assert(sizeof(LuaRegistryEntry) == 12, "LuaRegistryEntry size");

static int lua_reference_ranges(GuestRange *out, int max, int n, uint32_t reference)
{
    if ((int32_t)reference < 0)
        return n;
    const uint32_t registry = GUEST(const LuaRegistryState, GUEST(const LuaWorld, world_va())->lua)->references;
    return add_write_range(out, max, n, registry + reference * (uint32_t)sizeof(LuaRegistryEntry)
                                        + (uint32_t)offsetof(LuaRegistryEntry, next_free), sizeof(uint32_t));
}

int containers_writes_lua_references_drop_all(GuestRange *out, int max)
{
    const LuaReferenceOwner *owner = GUEST(const LuaReferenceOwner, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, sizeof *owner);
    n = add_write_range(out, max, n, GUEST(const LuaWorld, world_va())->lua + (uint32_t)offsetof(LuaRegistryState, free_head),
                        sizeof(uint32_t));
    for (uint32_t k = 0; k < LUA_REFERENCE_TABLES; k++) {
        const SlotTable *table = &owner->table[k];
        n = add_write_range(out, max, n, table->states, (table->mask + 1u) * (uint32_t)sizeof(uint32_t));
        for (uint32_t i = 0; n >= 0 && i <= table->mask && table->mask + 1u; i++)
            if (GUEST(const uint32_t, table->states)[i] == SLOT_IN_USE)
                n = lua_reference_ranges(out, max, n, GUEST(const LuaReferenceEntry, table->unknown_0x04)[i].reference);
        n = lua_reference_ranges(out, max, n, owner->reference[k]);
    }
    return n;
}

/* 0x00030910: destroy the object those references are in: let go of the first one, then of the rest, empty
 * its three tables (last first) and free their blocks. */
#define LUA_REFERENCES_DROP_ALL_VA 0x000306D0u    /* thiscall () */
#define LUA_TABLE_FREE_VA          0x0006B710u    /* cdecl (block) */

static void lua_table_destroy(uint32_t table_va)
{
    const SlotTable *table = GUEST(const SlotTable, table_va);
    for (uint32_t i = 0; (int32_t)i <= (int32_t)table->mask; i++)
        if (GUEST(const uint32_t, table->states)[i] == SLOT_IN_USE)
            guest_thiscall(LUA_TABLE_SLOT_RELEASE_VA, table_va, 1, &i);
    guest_thiscall(LUA_TABLE_FREE_VA, 0, 1, &table->unknown_0x04);
    guest_thiscall(LUA_TABLE_FREE_VA, 0, 1, &table->states);
}

static void lua_reference_set_destroy(uint32_t owner_va)
{
    const uint32_t tables_va = owner_va + (uint32_t)offsetof(LuaReferenceOwner, table);
    lua_reference_drop(GUEST(const LuaReferenceOwner, owner_va)->unknown_0x00);
    guest_thiscall(LUA_REFERENCES_DROP_ALL_VA, owner_va, 0, NULL);
    for (uint32_t i = LUA_REFERENCE_TABLES; i-- > 0;)
        lua_table_destroy(tables_va + i * (uint32_t)sizeof(SlotTable));
}

/* thiscall, plain ret, three saved registers; no caller reads a result */
void containers_glue_lua_reference_set_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    lua_reference_set_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* What dropping them all writes (the same object, still in ecx: the tables are empty after it), the first
 * reference's place in the registry, and the six frees. */
int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);  /* memory.c */
int containers_writes_lua_reference_set_destroy(GuestRange *out, int max)
{
    const LuaReferenceOwner *owner = GUEST(const LuaReferenceOwner, g_ecx);
    uint32_t blocks[2 * LUA_REFERENCE_TABLES];
    int n = containers_writes_lua_references_drop_all(out, max);
    if (n < 0)
        return -1;
    n = lua_reference_ranges(out, max, n, owner->unknown_0x00);
    for (int i = 0; i < LUA_REFERENCE_TABLES; i++) {
        blocks[2 * i] = owner->table[i].unknown_0x04;
        blocks[2 * i + 1] = owner->table[i].states;
    }
    return memory_free_many_writes(out, max, n, blocks, 2 * LUA_REFERENCE_TABLES);
}


/* 0x00061F50: ask the state machine of an object (at +0x3FC) for a state and change to it at once. When
 * the machine has no such state, it is stepped all the same (kept). The search is pair_array_find's. */
#define MACHINE_STEP_VA 0x0004C920u          /* thiscall on the machine: (owner, dt) */
typedef struct { uint8_t unknown_0x000[0x3FC]; PairArray states; } OwnerOfStates;              /* +0x3FC */
_Static_assert(offsetof(OwnerOfStates, states) == 0x3FC, "OwnerOfStates layout");

static void owner_state_set(uint32_t owner_va, uint32_t state)
{
    const uint32_t step[2] = { owner_va, 0 };
    PairArray *states = &GUEST(OwnerOfStates, owner_va)->states;
    const KeyValue *entry = GUEST(const KeyValue, states->entries);
    for (uint32_t i = 0; i < states->count; i++)
        if (entry[i].key == state) {
            states->last_found = states->entries + i * (uint32_t)sizeof(KeyValue);
            break;
        }
    guest_thiscall(MACHINE_STEP_VA, owner_va + (uint32_t)offsetof(OwnerOfStates, states), 2, step);
}

/* thiscall, one argument, ret 4, one saved register; no caller reads a result. The states' handlers:
 * objects_writes_decline. */
void containers_glue_owner_state_set(void)
{
    const uint32_t entry = g_esp, state = guest_arg(0);
    g_esp = entry - 4u;
    owner_state_set(g_ecx, state);
    g_esp = entry;
    guest_return(4);
}

/* 0x00069EA0: forget the script functions kept in three slot tables, and the one kept beside each: give
 * every reference back to the script engine and free its slot. */
#define SCRIPT_UNREF_VA       0x00139270u    /* thiscall on the engine: (reference) */
#define SLOT_RELEASE_VA       0x000909C0u    /* thiscall on the table: (slot) */
#define SCRIPT_WORLD_VA       0x00286768u
#define NO_SCRIPT_FUNCTION    0xFFFFFFFEu
enum { FUNCTION_TABLES = 3 };
typedef struct { uint8_t unknown_0x0000[0x3048]; uint32_t engine; } ScriptWorld;               /* +0x3048 */
_Static_assert(offsetof(ScriptWorld, engine) == 0x3048, "ScriptWorld layout");
typedef struct {
    int32_t  mask;               /* +0x00  capacity - 1, or below 0: no slots */
    uint32_t records;            /* +0x04  KeyValue[]: the value is the reference */
    uint32_t states;             /* +0x08  uint32_t[] */
    uint32_t used;
} FunctionTable;
_Static_assert(sizeof(FunctionTable) == sizeof(SlotTable), "FunctionTable layout");
typedef struct {
    uint32_t      single[FUNCTION_TABLES];
    FunctionTable table[FUNCTION_TABLES];    /* +0x0C */
} ScriptFunctions;
_Static_assert(offsetof(ScriptFunctions, table) == 0x0C, "ScriptFunctions layout");

static void script_function_forget(uint32_t reference)
{
    guest_thiscall(SCRIPT_UNREF_VA, GUEST(const ScriptWorld, GUEST_U32(SCRIPT_WORLD_VA))->engine, 1, &reference);
}

static bool function_slot_used(const FunctionTable *table, uint32_t slot)
{
    return GUEST(const uint32_t, table->states)[slot] == SLOT_IN_USE;
}

/* the capacity is read again at every slot */
static void function_table_empty(uint32_t table_va)
{
    const FunctionTable *table = GUEST(const FunctionTable, table_va);
    for (uint32_t slot = 0; (int32_t)slot <= table->mask; slot++)
        if (function_slot_used(table, slot))
            script_function_forget(GUEST(const KeyValue, table->records)[slot].value);
    for (uint32_t slot = 0; (int32_t)slot <= table->mask; slot++)
        if (function_slot_used(table, slot))
            guest_thiscall(SLOT_RELEASE_VA, table_va, 1, &slot);
}

static void script_functions_forget(uint32_t self)
{
    ScriptFunctions *functions = GUEST(ScriptFunctions, self);
    for (uint32_t i = 0; i < FUNCTION_TABLES; i++) {
        function_table_empty(self + (uint32_t)offsetof(ScriptFunctions, table) + i * (uint32_t)sizeof(FunctionTable));
        script_function_forget(functions->single[i]);
        functions->single[i] = NO_SCRIPT_FUNCTION;
    }
}

/* thiscall, plain ret, four saved registers; no caller reads a result. One free chain in the engine takes
 * every reference in turn: objects_writes_decline. */
void containers_glue_script_functions_forget(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    script_functions_forget(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000662B0: take down a hash table of pairs of objects (vtable 0x0022AE64): delete both objects of every
 * slot in use (slot +0x08, with 1), free the slots, and then the two blocks. */
#define VTABLE_22AE64      0x0022AE64u
#define TABLE_FREE_VA      0x0006B710u       /* cdecl (block) */
typedef struct { uint32_t key, object[2]; } ObjectPairSlot;
typedef struct { uint32_t vtable; FunctionTable table; } ObjectPairTable;                      /* +0x04; ObjectPairSlot[] */
_Static_assert(offsetof(ObjectPairTable, table) == 0x04, "ObjectPairTable layout");
typedef struct { uint32_t unknown_0x00[2], destroy; } PairedObjectVtable;                      /* +0x08  (1) */
_Static_assert(offsetof(PairedObjectVtable, destroy) == 0x08, "PairedObjectVtable layout");

static void object_pair_delete(ObjectPairSlot *slot)
{
    static const uint32_t with_memory = 1;
    for (int i = 0; i < 2; i++) {
        const uint32_t object = slot->object[i];
        if (object)
            guest_thiscall(GUEST(const PairedObjectVtable, GUEST_U32(object))->destroy, object, 1, &with_memory);
    }
    slot->object[0] = 0;
    slot->object[1] = 0;
}

static void object_pair_table_destroy(uint32_t self)
{
    ObjectPairTable *o = GUEST(ObjectPairTable, self);
    const FunctionTable *table = &o->table;
    o->vtable = VTABLE_22AE64;
    for (uint32_t slot = 0; (int32_t)slot <= table->mask; slot++)
        if (function_slot_used(table, slot))
            object_pair_delete(&GUEST(ObjectPairSlot, table->records)[slot]);
    for (uint32_t slot = 0; (int32_t)slot <= table->mask; slot++)
        if (function_slot_used(table, slot))
            guest_thiscall(SLOT_RELEASE_VA, self + (uint32_t)offsetof(ObjectPairTable, table), 1, &slot);
    const uint32_t records = table->records;
    guest_call(TABLE_FREE_VA, 0, 0, 1, &records);
    const uint32_t both[2] = { table->states, records };
    guest_call(TABLE_FREE_VA, 0, 0, 2, both);        /* the first call's argument is still there */
}

/* thiscall, plain ret; a local and four saved registers; its caller, the deleting destructor 0x000665F0,
 * reads no result. The objects' destructors: objects_writes_decline. */
void containers_glue_object_pair_table_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    object_pair_table_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* 0x00094750: open a gap in the inline array of 24-byte elements: the elements from `from` on move up so that
 * they start at `to`, the last one first. The caller sees to it that there is room. */
typedef struct { int32_t gap, fresh, over_old; } Gap24;

/* The original counts the elements that land past the old end and those that land on old ones apart; a gap
 * wider than the tail makes the second number negative and still moves a whole gap's worth (kept). */
static Gap24 inline_array24_gap(uint32_t self, uint32_t to, uint32_t from)
{
    const int32_t size = (int32_t)sizeof(Element24);
    const int32_t tail = (int32_t)(inline_array24_at(self, GUEST(const InlineArray24, self)->count) - from) / size;
    const int32_t gap = (int32_t)(to - from) / size, over_old = tail > 0 ? tail - gap : 0;
    return (Gap24){ gap, tail > 0 ? tail - over_old : 0, over_old };
}

static int32_t gap24_moved(Gap24 g) { return g.fresh + (g.over_old > 0 ? g.over_old : 0); }

static void inline_array24_open_gap(uint32_t self, Gap24 gap)
{
    const uint32_t last = GUEST(const InlineArray24, self)->count - 1u;
    for (int32_t i = 0; i < gap24_moved(gap); i++) {
        const uint32_t from = last - (uint32_t)i;
        memmove(GUEST(Element24, inline_array24_at(self, from + (uint32_t)gap.gap)),
                GUEST(const Element24, inline_array24_at(self, from)), sizeof(Element24));
    }
    GUEST(InlineArray24, self)->count += (uint32_t)gap.gap;
}

/* Both loops of the original work in fours; the last that did leaves here how many it moved that way. */
static uint32_t gap24_moved_in_fours(Gap24 gap)
{
    const int32_t of = gap.over_old >= 4 ? gap.over_old : gap.fresh >= 4 ? gap.fresh : 0;
    return (uint32_t)of & ~3u;
}

/* thiscall (to, from); ret 8; the caller reads no result. Left in the argument slots: the number moved onto
 * old elements, and the one above. The test of each new place for address 0 is left out: it never is. */
void containers_glue_inline_array24_open_gap(void)
{
    const Gap24 gap = inline_array24_gap(g_ecx, guest_arg(0), guest_arg(1));
    inline_array24_open_gap(g_ecx, gap);
    GUEST_U32(g_esp + 4u) = (uint32_t)gap.over_old;
    GUEST_U32(g_esp + 8u) = gap24_moved_in_fours(gap);
    guest_return(8);
}

int containers_writes_inline_array24_open_gap(GuestRange *out, int max)
{
    const Gap24 gap = inline_array24_gap(g_ecx, guest_arg(0), guest_arg(1));
    const int32_t moved = gap24_moved(gap);
    const uint32_t end = GUEST(const InlineArray24, g_ecx)->count + (uint32_t)gap.gap;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_esp + 4u, 2 * sizeof(uint32_t));
    return moved > 0 ? add_write_range(out, max, n, inline_array24_at(g_ecx, end - (uint32_t)moved),
                                       (uint32_t)moved * (uint32_t)sizeof(Element24)) : n;
}

/* 0x00094F80: construct an array with an entry for each name of a list (inline_array24_set_named, above). The
 * list comes by value: a copy of it goes on to that routine, which frees the copy, and then this one is
 * emptied and freed too. Only the count and the first entry are cleared before. */
#define NAME_LIST_ALLOC_VA      0x0006B6F0u  /* cdecl (bytes) */
#define NAME_LIST_INSERT_VA     0x0006EA40u  /* thiscall (place out, position, first, last) */
#define INLINE_ARRAY24_NAMED_VA 0x00094D40u  /* thiscall (count, capacity, names, value) */
enum { NAME_LIST_FIRST_CAPACITY = 7 };

static void name_list_copy(uint32_t copy_va, uint32_t first, uint32_t last, uint32_t place_out)
{
    const uint32_t bytes = NAME_LIST_FIRST_CAPACITY * (uint32_t)sizeof(uint32_t);
    NameList *copy = GUEST(NameList, copy_va);
    copy->count = 0;
    copy->capacity = NAME_LIST_FIRST_CAPACITY;
    copy->names = guest_thiscall(NAME_LIST_ALLOC_VA, 0, 1, &bytes);
    const uint32_t args[4] = { place_out, copy->names, first, last };
    guest_thiscall(NAME_LIST_INSERT_VA, copy_va, 4, args);
}

/* `value_va`: the last argument, whose slot then takes the place the copying ends at; `copy_va`: room for the copy */
static void inline_array24_construct_named(uint32_t self, uint32_t list_va, uint32_t value_va, uint32_t copy_va)
{
    const NameList *list = GUEST(const NameList, list_va), *copy = GUEST(const NameList, copy_va);
    InlineArray24 *array = GUEST(InlineArray24, self);
    const uint32_t value = GUEST_U32(value_va);
    const uint32_t names[2] = { list->names, list->names + list->count * (uint32_t)sizeof(uint32_t) };

    array->count = 0;
    memset(&array->elements[0], 0, sizeof array->elements[0]);
    name_list_copy(copy_va, names[0], names[1], value_va);
    const uint32_t args[4] = { copy->count, copy->capacity, copy->names, value };
    guest_thiscall(INLINE_ARRAY24_NAMED_VA, self, 4, args);
    guest_thiscall(NAME_LIST_ERASE_VA, list_va, 2, names);
    guest_thiscall(NAME_LIST_FREE_VA, 0, 1, &list->names);
}

/* thiscall (count, capacity, names, value), ret 0x10; eax = this. Four saved registers, then the copy. An
 * allocation, any number of inserts and two frees: containers_writes_name_lists_decline. */
void containers_glue_inline_array24_construct_named(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 0x20u;
    inline_array24_construct_named(self, entry + 4u, entry + 0x10u, entry - 0x20u);
    g_esp = entry;
    g_eax = self;
    guest_return(16);
}

int containers_writes_name_lists_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* What 0x0008B230 writes, for a routine that calls it: the count and the table, with room for one more. */
int containers_pair_table_ranges(GuestRange *out, int max, int n, uint32_t owner);
int containers_pair_table_ranges(GuestRange *out, int max, int n, uint32_t owner)
{
    const uint32_t table_va = owner + (uint32_t)offsetof(OwnerOfPairTable, table);
    const SortedPairTable *table = GUEST(const SortedPairTable, table_va);
    n = add_write_range(out, max, n, table_va + (uint32_t)offsetof(SortedPairTable, count), sizeof(uint32_t));
    return add_write_range(out, max, n, table->entries, (table->count + 1u) * (uint32_t)sizeof(KeyValue));
}


/* ---- the slot pool's blocks: one more, and freeing them ---- */

int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);  /* memory.c */
int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);
#define POOL_BLOCK_ALLOCATE_VA 0x0006B6F0u   /* (bytes) */
#define POOL_BLOCK_FREE_VA     0x0006B710u   /* (block) */
#define POOL_BLOCKS_MOST       64            /* that the writes function follows */

typedef struct { uint32_t next, prev, block; } PoolBlockLink;            /* the list's own first two likewise */
typedef struct {
    PoolBlockLink link;
    uint32_t slots;              /* +0x0C  uint32_t[]: a slot reads 0 when it is free */
} PoolBlock;
typedef struct {
    uint32_t first, last;        /* +0x00  PoolBlockLink *, or the list itself */
    uint32_t unknown_0x08;
    uint32_t link_offset;        /* +0x0C  where in a block its link is */
    uint32_t count;              /* +0x10 */
} PoolBlockList;                 /* at SlotPool.block_list */
_Static_assert(offsetof(SlotPool, block_list) + offsetof(PoolBlockList, count) == offsetof(SlotPool, block_count),
               "PoolBlockList is the pool's list");

static uint32_t pool_block_make(uint32_t slots)
{
    const uint32_t bytes = sizeof(PoolBlock), slot_bytes = slots * (uint32_t)sizeof(uint32_t);
    const uint32_t block_va = guest_thiscall(POOL_BLOCK_ALLOCATE_VA, 0, 1, &bytes);
    if (block_va) {
        PoolBlock *block = GUEST(PoolBlock, block_va);
        block->link = (PoolBlockLink){ block_va, block_va, 0 };
        block->slots = guest_thiscall(POOL_BLOCK_ALLOCATE_VA, 0, 1, &slot_bytes);
    }
    return block_va;
}

static void pool_block_append(PoolBlockList *list, uint32_t list_va, uint32_t block_va)
{
    const uint32_t link = block_va + list->link_offset, last = list->last;
    if (link)
        *GUEST(PoolBlockLink, link) = (PoolBlockLink){ list_va, last, block_va };
    list->last = link;
    GUEST(PoolBlockLink, last)->next = link;
    list->count++;
}

/* 0x000D8700: one more block for the slot pool: every slot in it free, and as many of them on the stack
 * of free ones as that has room for. A failed allocation is not looked at (kept). */
static void slot_pool_grow(SlotPool *pool, uint32_t pool_va)
{
    const uint32_t list_va = pool_va + (uint32_t)offsetof(SlotPool, block_list);
    const uint32_t block_va = pool_block_make(pool->slots_per_block);
    bool full = false;

    pool_block_append(GUEST(PoolBlockList, list_va), list_va, block_va);
    for (uint32_t i = 0; i < pool->slots_per_block; i++) {
        const uint32_t slot = GUEST(const PoolBlock, block_va)->slots + i * (uint32_t)sizeof(uint32_t);
        GUEST_U32(slot) = 0;
        if (full)
            continue;
        if (pool->free_count < pool->free_capacity)
            GUEST(uint32_t, pool->free_slots)[pool->free_count++] = slot;
        full = pool->free_count == pool->free_capacity;
    }
}

/* thiscall; plain ret; three saved registers; its callers (0x000D87A0, 0x000D88A0) use no result */
void containers_glue_slot_pool_grow(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    slot_pool_grow(GUEST(SlotPool, g_ecx), g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The block and its slots, the list and the link that was last, the stack's count and its new places. */
int containers_writes_slot_pool_grow(GuestRange *out, int max)
{
    const SlotPool *pool = GUEST(const SlotPool, g_ecx);
    const uint32_t list_va = g_ecx + (uint32_t)offsetof(SlotPool, block_list);
    const uint32_t bytes[2] = { sizeof(PoolBlock), pool->slots_per_block * (uint32_t)sizeof(uint32_t) };
    uint32_t made[2], places = 0;
    int n = add_write_range(out, max, 0, list_va, sizeof(PoolBlockList));

    n = add_write_range(out, max, n, GUEST(const PoolBlockList, list_va)->last, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SlotPool, free_count), sizeof(uint32_t));
    if (pool->free_count < pool->free_capacity)
        places = pool->free_capacity - pool->free_count;
    if (places > pool->slots_per_block)
        places = pool->slots_per_block;
    n = add_write_range(out, max, n, pool->free_slots + pool->free_count * (uint32_t)sizeof(uint32_t),
                        places * (uint32_t)sizeof(uint32_t));
    return n < 0 ? -1 : memory_alloc_run_writes(out, max, n, bytes, 2, made);
}

/* 0x000D86A0: take the blocks from the link `first` up to `last` off the list and free each, slots
 * first. */
static void pool_blocks_free(PoolBlockList *list, uint32_t first, uint32_t last)
{
    for (uint32_t at = first; at != last; ) {
        PoolBlockLink *link = GUEST(PoolBlockLink, at);
        const PoolBlockLink old = *link;

        GUEST(PoolBlockLink, old.prev)->next = old.next;
        GUEST(PoolBlockLink, old.next)->prev = old.prev;
        *link = (PoolBlockLink){ 0, 0, 0 };
        list->count--;
        if (old.block) {
            guest_thiscall(POOL_BLOCK_FREE_VA, 0, 1, &GUEST(const PoolBlock, old.block)->slots);
            guest_thiscall(POOL_BLOCK_FREE_VA, 0, 1, &old.block);
        }
        at = old.next;
    }
}

/* thiscall on the list (first, last); ret 8; four saved registers; its one caller (0x000D8920) uses no
 * result */
void containers_glue_pool_blocks_free(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    pool_blocks_free(GUEST(PoolBlockList, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}

int containers_writes_pool_blocks_free(GuestRange *out, int max)
{
    const uint32_t first = guest_arg(0), last = guest_arg(1);
    uint32_t blocks[2 * POOL_BLOCKS_MOST];
    int count = 0, n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PoolBlockList, count), sizeof(uint32_t));

    if (first == last)
        return n;
    n = add_write_range(out, max, n, GUEST(const PoolBlockLink, first)->prev, sizeof(uint32_t));
    n = add_write_range(out, max, n, last + (uint32_t)offsetof(PoolBlockLink, prev), sizeof(uint32_t));
    for (uint32_t at = first; at != last; at = GUEST(const PoolBlockLink, at)->next) {
        const uint32_t block = GUEST(const PoolBlockLink, at)->block;
        if (count == 2 * POOL_BLOCKS_MOST)
            return -1;
        n = add_write_range(out, max, n, at, sizeof(PoolBlockLink));
        blocks[count++] = block ? GUEST(const PoolBlock, block)->slots : 0;
        blocks[count++] = block;
    }
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}


/* ---------------------------------------------------- hash tables: making one, and emptying one
 *
 * The hash tables hash_find (hashtable.c) looks things up in: a ring of {key, value} pairs and a ring of
 * their states. */
enum { KEYED_SLOT_IN_USE = 0 };                  /* SLOT_DELETED and SLOT_EMPTY are the other two */
#define KEYED_SLOT_RELEASE_VA 0x000909C0u        /* thiscall (slot): slot_table_release */
#define KEYED_TABLE_ALLOC_VA  0x0006B6F0u        /* cdecl (bytes) */
#define TABLE_BLOCK_FREE_VA   0x0006B710u        /* cdecl (block) */
typedef struct { uint32_t key, value; } KeyedSlot;
typedef struct {
    int32_t  mask;               /* +0x00  slots - 1 */
    uint32_t slots;              /* +0x04  KeyedSlot[] */
    uint32_t states;             /* +0x08  uint32_t[] */
    uint32_t used;               /* +0x0C */
} KeyedSlotTable;
_Static_assert(sizeof(KeyedSlotTable) == 0x10, "KeyedSlotTable size");
typedef struct { uint32_t text; } NamedValue;    /* a value that owns a block, named by its first word */

static void table_block_free(uint32_t block) { guest_thiscall(TABLE_BLOCK_FREE_VA, 0, 1, &block); }

/* Make every slot in use free again, after `let_go` (unless 0) has given back what its value owns. */
static void keyed_table_empty(uint32_t table_va, void (*let_go)(uint32_t value))
{
    const KeyedSlotTable *table = GUEST(const KeyedSlotTable, table_va);
    for (uint32_t i = 0; (int32_t)i <= table->mask; i++) {
        if (GUEST(const uint32_t, table->states)[i] != KEYED_SLOT_IN_USE)
            continue;
        if (let_go)
            let_go(GUEST(const KeyedSlot, table->slots)[i].value);
        guest_thiscall(KEYED_SLOT_RELEASE_VA, table_va, 1, &i);
    }
}

static void free_named_value(uint32_t value)
{
    if (!value)
        return;
    table_block_free(GUEST(const NamedValue, value)->text);
    table_block_free(value);
}

/* 0x000FC870: empty a table and give its two rings back. Their addresses stay in the table. */
static void keyed_table_destroy(uint32_t table_va)
{
    const KeyedSlotTable *table = GUEST(const KeyedSlotTable, table_va);
    keyed_table_empty(table_va, NULL);
    table_block_free(table->slots);
    table_block_free(table->states);
}

/* 0x000FD190: empty a table whose values are blocks of its own, freeing them (a null one too: the free
 * ignores it). */
static void keyed_table_free_values(uint32_t table_va) { keyed_table_empty(table_va, table_block_free); }

/* 0x000FC8B0: the same for values that own one more block, their first word. */
static void keyed_table_free_named_values(uint32_t table_va) { keyed_table_empty(table_va, free_named_value); }

/* all three: thiscall (); plain ret; no caller reads a result */
void containers_glue_keyed_table_destroy(void)
{
    keyed_table_destroy(g_ecx);
    guest_return(0);
}

void containers_glue_keyed_table_free_values(void)
{
    keyed_table_free_values(g_ecx);
    guest_return(0);
}

void containers_glue_keyed_table_free_named_values(void)
{
    keyed_table_free_named_values(g_ecx);
    guest_return(0);
}

/* What emptying a table stores in the table itself: the number in use, and the states. A release changes
 * only the slot's own state and those of deleted slots, so never one that is empty already; the states of
 * a small table are declared whole, those of a large one run by run. */
enum { KEYED_STATES_WHOLE = 0x1000 };
static int keyed_table_empty_ranges(GuestRange *out, int max, int n, uint32_t table_va)
{
    const KeyedSlotTable *table = GUEST(const KeyedSlotTable, table_va);
    const uint32_t *states = GUEST(const uint32_t, table->states), word = sizeof(uint32_t);
    int32_t start = 0;
    n = add_write_range(out, max, n, table_va + (uint32_t)offsetof(KeyedSlotTable, used), word);
    if (table->mask < KEYED_STATES_WHOLE)
        return table->mask < 0 ? n : add_write_range(out, max, n, table->states, ((uint32_t)table->mask + 1u) * word);
    for (int32_t i = 0; i <= table->mask && n >= 0; i++) {
        if (states[i] != SLOT_EMPTY)
            continue;
        n = add_write_range(out, max, n, table->states + (uint32_t)start * word, (uint32_t)(i - start) * word);
        start = i + 1;
    }
    return add_write_range(out, max, n, table->states + (uint32_t)start * word, (uint32_t)(table->mask + 1 - start) * word);
}

int memory_free_two_writes(GuestRange *out, int max, int n, uint32_t first, uint32_t second);
int containers_writes_keyed_table_destroy(GuestRange *out, int max)
{
    const KeyedSlotTable *table = GUEST(const KeyedSlotTable, g_ecx);
    return memory_free_two_writes(out, max, keyed_table_empty_ranges(out, max, 0, g_ecx), table->slots, table->states);
}

/* the blocks of every value in use; -1 past KEYED_BLOCKS_MAX of them */
int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);
enum { KEYED_BLOCKS_MAX = 512 };
static int keyed_table_values_ranges(GuestRange *out, int max, bool named)
{
    const KeyedSlotTable *table = GUEST(const KeyedSlotTable, g_ecx);
    uint32_t blocks[KEYED_BLOCKS_MAX];
    int count = 0;
    const int n = keyed_table_empty_ranges(out, max, 0, g_ecx);
    for (int32_t i = 0; i <= table->mask; i++) {
        const uint32_t value = GUEST(const KeyedSlot, table->slots)[i].value;
        if (GUEST(const uint32_t, table->states)[i] != KEYED_SLOT_IN_USE || !value)
            continue;
        if (count + 2 > KEYED_BLOCKS_MAX)
            return -1;
        if (named)
            blocks[count++] = GUEST(const NamedValue, value)->text;
        blocks[count++] = value;
    }
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}

int containers_writes_keyed_table_free_values(GuestRange *out, int max)
{
    return keyed_table_values_ranges(out, max, false);
}

int containers_writes_keyed_table_free_named_values(GuestRange *out, int max)
{
    return keyed_table_values_ranges(out, max, true);
}

/* 0x000FD110: make a table with room for at least `wanted` keys: that many slots rounded up to a power of
 * two, all of them empty. The power is read off the exponent of `wanted` as a float (0 gives 2 slots,
 * kept); that float is left in the argument's slot (*as_float). */
enum { FLOAT_EXPONENT_SHIFT = 23, FLOAT_EXPONENT_MASK = 0xFF, FLOAT_EXPONENT_BIAS = 127, SHIFT_COUNT_MASK = 31 };
static int32_t keyed_table_mask_for(int32_t wanted, float *as_float)
{
    uint32_t bits;
    *as_float = (float)wanted;
    memcpy(&bits, as_float, sizeof bits);
    int32_t power = (int32_t)(bits >> FLOAT_EXPONENT_SHIFT & FLOAT_EXPONENT_MASK) - FLOAT_EXPONENT_BIAS;
    if (wanted & (int32_t)((uint32_t)wanted - 1u))
        power++;
    return (int32_t)((1u << (power & SHIFT_COUNT_MASK)) - 1u);
}

static void keyed_table_construct(uint32_t table_va, int32_t mask)
{
    KeyedSlotTable *table = GUEST(KeyedSlotTable, table_va);
    const uint32_t count = (uint32_t)mask + 1u;
    const uint32_t slot_bytes = count * (uint32_t)sizeof(KeyedSlot), state_bytes = count * (uint32_t)sizeof(uint32_t);
    table->mask = mask;
    table->slots = guest_thiscall(KEYED_TABLE_ALLOC_VA, 0, 1, &slot_bytes);
    table->states = guest_thiscall(KEYED_TABLE_ALLOC_VA, 0, 1, &state_bytes);
    table->used = 0;
    for (int32_t i = 0; i <= table->mask; i++)
        GUEST(uint32_t, table->states)[i] = SLOT_EMPTY;
}

/* thiscall (keys wanted); ret 4; eax = the table */
void containers_glue_keyed_table_construct(void)
{
    const uint32_t entry = g_esp, table = g_ecx;
    const int32_t mask = keyed_table_mask_for((int32_t)guest_arg(0), GUEST(float, entry + 4u));
    keyed_table_construct(table, mask);
    g_eax = table;
    guest_return(4);
}

/* The argument, the table, and both rings (only the states are filled). -1 when the allocator refuses.
 * The two tables asked to hold 20000 keys have 32768 slots: more than the harness holds. */
int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);
int containers_writes_keyed_table_construct(GuestRange *out, int max)
{
    float unused;
    const uint32_t count = (uint32_t)keyed_table_mask_for((int32_t)guest_arg(0), &unused) + 1u;
    const uint32_t bytes[2] = { count * (uint32_t)sizeof(KeyedSlot), count * (uint32_t)sizeof(uint32_t) };
    uint32_t made[2] = { 0, 0 };
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx, sizeof(KeyedSlotTable));
    n = memory_alloc_run_writes(out, max, n, bytes, 2, made);
    return made[0] && made[1] ? n : -1;
}

/* ---------------------------------------------------- lists with a store of their own: destroying them */

#define STORE_CONTEXT_VA   0x000D8110u           /* () -> the allocator in force */
#define PAIR_LIST_ERASE_VA 0x000F8CF0u           /* thiscall (end out, first, last) */
#define VALUE_LIST_ERASE_VA 0x0006D510u          /* the same, for a ValueList */
typedef struct { uint32_t unknown_0x00[2], release; } StoreAllocatorClass;               /* +0x08  (block) */
typedef struct {
    uint32_t next;               /* +0x00 */
    uint8_t  unknown_0x04[8];
    uint32_t capacity;           /* +0x0C */
    uint32_t node_bytes;         /* +0x10 */
    uint32_t nodes;              /* +0x14 */
    uint8_t  owned;              /* +0x18 */
    uint8_t  unknown_0x19[0x0B];
} PairSetStore;
_Static_assert(offsetof(PairSetStore, owned) == 0x18, "PairSetStore layout");
_Static_assert(sizeof(PairSetStore) == sizeof(PairSet), "PairSetStore size");
typedef struct {
    uint32_t next;               /* +0x00 */
    uint8_t  unknown_0x04[0x0C];
    uint32_t capacity;           /* +0x10 */
    uint32_t node_bytes;         /* +0x14 */
    uint32_t nodes;              /* +0x18 */
    uint8_t  owned;              /* +0x1C */
    uint8_t  unknown_0x1D[0x0B];
} ValueListStore;
_Static_assert(offsetof(ValueListStore, owned) == 0x1C, "ValueListStore layout");
_Static_assert(sizeof(ValueListStore) == sizeof(ValueList), "ValueListStore size");

/* Take every node off a list; the erase leaves where it ended in *end, which nobody reads. */
static void stored_nodes_erase(uint32_t erase_va, uint32_t list_va, uint32_t end_va)
{
    const uint32_t args[3] = { end_va, GUEST_U32(list_va), list_va };
    guest_thiscall(erase_va, list_va, 3, args);
}

static void node_store_release(uint32_t nodes)
{
    const uint32_t context = guest_thiscall(STORE_CONTEXT_VA, 0, 0, NULL);
    guest_thiscall(GUEST(const StoreAllocatorClass, GUEST_U32(context))->release, context, 1, &nodes);
}

/* 0x000F9FF0: destroy the global pair set, when there is one: empty it, give back its nodes and itself, and
 * forget it and its largest count. */
static void pair_set_destroy(uint32_t end_va)
{
    const uint32_t set_va = GUEST_U32(PAIR_SET_HOLDER);
    const PairSetStore *set = GUEST(const PairSetStore, set_va);
    if (set_va) {
        stored_nodes_erase(PAIR_LIST_ERASE_VA, set_va, end_va);
        if (set->owned)
            node_store_release(set->nodes);
        table_block_free(set_va);
    }
    GUEST_U32(PAIR_SET_HOLDER) = 0;
    GUEST_U32(PAIR_SET_PEAK) = 0;
}

/* no arguments, not even ecx; plain ret; no result. A local and three saved registers. */
void containers_glue_pair_set_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    pair_set_destroy(entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* The two globals, the set, the nodes (all of them in its own store) and the frees of both blocks. */
int containers_writes_pair_set_destroy(GuestRange *out, int max)
{
    const uint32_t set_va = GUEST_U32(PAIR_SET_HOLDER);
    const PairSetStore *set = GUEST(const PairSetStore, set_va);
    int n = add_write_range(out, max, 0, PAIR_SET_HOLDER, sizeof(uint32_t));
    n = add_write_range(out, max, n, PAIR_SET_PEAK, sizeof(uint32_t));
    if (!set_va)
        return n;
    n = add_write_range(out, max, n, set_va, sizeof(PairSetStore));
    n = add_write_range(out, max, n, set->nodes, set->capacity * set->node_bytes);
    return memory_free_two_writes(out, max, n, set->owned ? set->nodes : 0, set_va);
}

/* 0x00104EE0: destroy an object of the slot pool that keeps a list of values: empty the list, give back
 * its nodes, and take the object out of the pool (0x00111590). */
#define SLOT_OBJECT_DESTROY_VA 0x00111590u       /* thiscall () */
typedef struct { SlotObject object; ValueListStore list; } ListedSlotObject;             /* +0x10 */
_Static_assert(offsetof(ListedSlotObject, list) == LIST_OFFSET, "ListedSlotObject layout");

static void listed_slot_object_destroy(uint32_t object_va, uint32_t end_va)
{
    const ValueListStore *list = &GUEST(const ListedSlotObject, object_va)->list;
    stored_nodes_erase(VALUE_LIST_ERASE_VA, object_va + (uint32_t)offsetof(ListedSlotObject, list), end_va);
    if (list->owned)
        node_store_release(list->nodes);
    guest_thiscall(SLOT_OBJECT_DESTROY_VA, object_va, 0, NULL);
}

/* thiscall (); plain ret; no caller reads a result. A local and two saved registers. */
void containers_glue_listed_slot_object_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    listed_slot_object_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

int containers_writes_listed_slot_object_destroy(GuestRange *out, int max)
{
    const uint32_t list_va = g_ecx + (uint32_t)offsetof(ListedSlotObject, list);
    const ValueListStore *list = &GUEST(const ListedSlotObject, g_ecx)->list;
    int n = containers_writes_slot_object_destroy(out, max);     /* the same ecx */
    n = add_write_range(out, max, n, list_va, sizeof(ValueListStore));
    n = add_write_range(out, max, n, list->nodes, list->capacity * list->node_bytes);
    return list->owned ? memory_free_writes(out, max, n, list->nodes) : n;
}

/* 0x000FEE80: tell the object the global at 0x00258470 leads to, when there is one, that it has pair 1 with
 * itself: add the pair to the global set, then deliver the whole set. */
#define PAIR_SUBJECT_HOLDER_VA 0x00258470u
#define PAIR_SET_ADD_VA        0x000F9270u       /* thiscall (b, check) */
#define PAIR_SET_DRAIN_VA      0x000F9020u       /* () */

static void pair_subject_tell(void)
{
    const uint32_t subject = GUEST_U32(GUEST_U32(PAIR_SUBJECT_HOLDER_VA)), pair[2] = { PAIR_KEY_UP_FLAG, 0 };
    if (!subject)
        return;
    guest_thiscall(PAIR_SET_ADD_VA, subject, 2, pair);
    guest_thiscall(PAIR_SET_DRAIN_VA, 0, 0, NULL);
}

/* no arguments; plain ret, or a tail jump to a routine without arguments; the caller reads no result. What
 * the owners of the pairs write is not known: small_writes_decline. */
void containers_glue_pair_subject_tell(void)
{
    pair_subject_tell();
    guest_return(0);
}

/* 0x00102510: how much of a 16-bit string goes on one line of a text: up to a line break, or to the last
 * space before the width is reached (0 letters when there is none). Stores how many letters that is and
 * returns where the next line starts, or 0 when the string ends first. */
#define TEXT_GLYPH_WIDTH_VA 0x001A16F0u          /* thiscall (letter), of the font: keyed_span; ST0 */
enum { TEXT_LINE_BREAK = 0x0A, TEXT_SPACE = 0x20 };
typedef struct {
    uint8_t  unknown_0x000[0xF4];
    float    scale;              /* +0xF4 */
    uint8_t  unknown_0x0F8[0x28];
    uint32_t font;               /* +0x120 */
} LineBrokenText;
_Static_assert(offsetof(LineBrokenText, scale) == 0xF4, "LineBrokenText layout");
_Static_assert(offsetof(LineBrokenText, font) == 0x120, "LineBrokenText layout");

/* where the line has to end: at this letter, a space or the string's first; or its end */
static uint32_t text_line_reach(const LineBrokenText *text, uint32_t string, float limit)
{
    float width = 0.0f;
    uint32_t at = string;
    for (; *GUEST(const uint16_t, at); at += (uint32_t)sizeof(uint16_t)) {
        const uint32_t letter = *GUEST(const uint16_t, at);
        if (letter == TEXT_LINE_BREAK)
            return at;
        guest_thiscall(TEXT_GLYPH_WIDTH_VA, text->font, 1, &letter);
        width = (float)x87_add(x87_mul(guest_pop_st0(), text->scale), width);
        if (width >= limit)
            break;
    }
    if (!*GUEST(const uint16_t, at))
        return at;
    while (*GUEST(const uint16_t, at) != TEXT_SPACE && at != string)
        at -= (uint32_t)sizeof(uint16_t);
    return at;
}

static uint32_t text_line_break(const LineBrokenText *text, uint32_t string, float limit, int32_t *letters)
{
    const uint32_t at = text_line_reach(text, string, limit);
    const uint32_t end = *GUEST(const uint16_t, at);
    *letters = (int32_t)(at - string) >> 1;
    if (!end)
        return 0;
    if (end != TEXT_SPACE && end != TEXT_LINE_BREAK)
        return string;           /* one word wider than the line */
    return at + (uint32_t)sizeof(uint16_t);
}

/* thiscall (string, width, letters out); ret 0xC; the result is the next line's start or 0. A local and
 * three saved registers. */
void containers_glue_text_line_break(void)
{
    const uint32_t entry = g_esp, string = guest_arg(0), letters = guest_arg(2);
    const float limit = *GUEST(const float, entry + 8u);
    g_esp = entry - 16u;
    g_eax = text_line_break(GUEST(const LineBrokenText, g_ecx), string, limit, GUEST(int32_t, letters));
    g_esp = entry;
    guest_return(12);
}

int containers_writes_text_line_break(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(2), sizeof(int32_t));
}


/* ---- taking out what a container owns, and deleting it. What the objects' destructors change is theirs,
 * so all four are declined: small_writes_decline. */

#define OWNED_NODE_FREE_VA 0x0006B710u        /* cdecl (block) */
typedef struct { uint32_t next, prev, object; } OwningNode;
typedef struct { uint8_t unknown_0x00[0x0C]; int32_t count; } OwningListC;                /* +0x0C */
typedef struct { uint8_t unknown_0x00[0x10]; int32_t count; } OwningList10;               /* +0x10 */
_Static_assert(offsetof(OwningListC, count) == 0x0C, "OwningListC layout");
_Static_assert(offsetof(OwningList10, count) == 0x10, "OwningList10 layout");
/* An owned object's "delete yourself", the first method, at +0x08 or at +0x24, by its class. */
typedef struct { uint32_t delete_at_0, unknown_0x04, delete_at_8, unknown_0x0C[6], delete_at_24; } OwnedVtable;
_Static_assert(offsetof(OwnedVtable, delete_at_8) == 0x08, "OwnedVtable layout");
_Static_assert(offsetof(OwnedVtable, delete_at_24) == 0x24, "OwnedVtable layout");
static const uint32_t k_owned_free_too = 1;

static uint32_t owning_node_unlink(uint32_t node_va)
{
    OwningNode *node = GUEST(OwningNode, node_va);
    const uint32_t next = node->next, prev = node->prev;
    GUEST(OwningNode, prev)->next = next;
    GUEST(OwningNode, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    return next;
}

/* 0x00110AC0: take the nodes [first, last) out of a list: each is freed, and what it held deleted. */
static void owning_node_list_erase(OwningListC *list, uint32_t first, uint32_t last)
{
    for (uint32_t node = first, next; node != last; node = next) {
        const uint32_t object = GUEST(const OwningNode, node)->object;
        next = owning_node_unlink(node);
        guest_thiscall(OWNED_NODE_FREE_VA, 0, 1, &node);
        list->count--;
        if (object)
            guest_thiscall(GUEST(const OwnedVtable, GUEST_U32(object))->delete_at_24, object, 1, &k_owned_free_too);
    }
}

/* 0x00112B90: the same for a list whose nodes lie in the objects themselves: nothing else to free. */
static void owning_intrusive_list_erase(OwningList10 *list, uint32_t first, uint32_t last)
{
    for (uint32_t node = first, next; node != last; node = next) {
        const uint32_t object = GUEST(const OwningNode, node)->object;
        next = owning_node_unlink(node);
        GUEST(OwningNode, node)->object = 0;
        list->count--;
        if (object)
            guest_thiscall(GUEST(const OwnedVtable, GUEST_U32(object))->delete_at_0, object, 1, &k_owned_free_too);
    }
}

/* 0x00110C70: delete the objects of the places [first, last) of an array, and close the gap. */
typedef struct { int32_t count; uint32_t unknown_0x04, data; } OwningArray8;
_Static_assert(offsetof(OwningArray8, data) == 0x08, "OwningArray8 layout");

static void owning_short_array_erase(uint32_t self, uint32_t first, uint32_t last)
{
    for (uint32_t place = first; place != last; place += (uint32_t)sizeof(uint32_t)) {
        const uint32_t object = GUEST_U32(place);
        if (object)
            guest_thiscall(GUEST(const OwnedVtable, GUEST_U32(object))->delete_at_24, object, 1, &k_owned_free_too);
    }
    dword_array_erase(self, offsetof(OwningArray8, count), offsetof(OwningArray8, data), first, last);
}

/* 0x0011B640: the same for an array with its count at +0x04, whose gap 0x00111BD0 closes. */
#define OWNED_ARRAY_ERASE_VA 0x00111BD0u     /* thiscall (first, last) */
static void owning_array_erase(uint32_t self, uint32_t first, uint32_t last)
{
    const uint32_t run[2] = { first, last };
    for (uint32_t place = first; place != last; place += (uint32_t)sizeof(uint32_t)) {
        const uint32_t object = GUEST_U32(place);
        if (object)
            guest_thiscall(GUEST(const OwnedVtable, GUEST_U32(object))->delete_at_8, object, 1, &k_owned_free_too);
    }
    guest_thiscall(OWNED_ARRAY_ERASE_VA, self, 2, run);
}

/* all four: thiscall, (first, last); ret 8; four saved registers; no caller uses a result */
void containers_glue_owning_node_list_erase(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    owning_node_list_erase(GUEST(OwningListC, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}

void containers_glue_owning_intrusive_list_erase(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    owning_intrusive_list_erase(GUEST(OwningList10, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}

void containers_glue_owning_short_array_erase(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    owning_short_array_erase(g_ecx, first, last);
    g_esp = entry;
    guest_return(8);
}

void containers_glue_owning_array_erase(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    owning_array_erase(g_ecx, first, last);
    g_esp = entry;
    guest_return(8);
}

/* 0x00111230: construct the holder whose arrays and list the routines above empty (0x001112C0 destroys it):
 * three empty arrays with room for seven objects each, four empty things of three words, an empty list and
 * a base object. No memory for an array leaves it at address 0 (kept). */
#define OWNED_ARRAY_ALLOC_VA     0x0006B6F0u  /* cdecl (bytes) */
#define HOLDER_BASE_CONSTRUCT_VA 0x000CFB50u  /* thiscall () */
enum { OWNED_ARRAY_FIRST_ROOM = 7 };
typedef struct { uint32_t next, prev, unknown_0x08; int32_t count; } OwnedNodeList;
typedef struct {
    uint32_t      unknown_0x00;
    OwningArray8  array_0x04, array_0x10;
    uint32_t      zero_0x1C[12];
    OwningArray8  array_0x4C;
    uint32_t      unknown_0x58;
    OwnedNodeList list;          /* +0x5C */
    uint32_t      base[2];       /* +0x6C */
} OwningHolder;
_Static_assert(offsetof(OwnedNodeList, count) == offsetof(OwningListC, count), "OwnedNodeList layout");
_Static_assert(offsetof(OwningHolder, array_0x10) == 0x10, "OwningHolder layout");
_Static_assert(offsetof(OwningHolder, array_0x4C) == 0x4C, "OwningHolder layout");
_Static_assert(offsetof(OwningHolder, list) == 0x5C, "OwningHolder layout");
_Static_assert(offsetof(OwningHolder, base) == 0x6C, "OwningHolder layout");

static void owning_array_construct(OwningArray8 *array)
{
    const uint32_t bytes = OWNED_ARRAY_FIRST_ROOM * (uint32_t)sizeof(uint32_t);
    array->count = 0;
    array->unknown_0x04 = OWNED_ARRAY_FIRST_ROOM;
    array->data = guest_thiscall(OWNED_ARRAY_ALLOC_VA, 0, 1, &bytes);
}

static void owning_holder_construct(uint32_t holder_va)
{
    OwningHolder *holder = GUEST(OwningHolder, holder_va);
    const uint32_t list = holder_va + (uint32_t)offsetof(OwningHolder, list);
    owning_array_construct(&holder->array_0x04);
    owning_array_construct(&holder->array_0x10);
    memset(holder->zero_0x1C, 0, sizeof holder->zero_0x1C);
    owning_array_construct(&holder->array_0x4C);
    holder->list = (OwnedNodeList){ list, list, 0, 0 };
    guest_thiscall(HOLDER_BASE_CONSTRUCT_VA, holder_va + (uint32_t)offsetof(OwningHolder, base), 0, NULL);
    holder->unknown_0x00 = 0;
    holder->unknown_0x58 = 0;
}

/* thiscall, no arguments; two saved registers; the result is the holder. Three allocations in a row are
 * not predicted: small_writes_decline. */
void containers_glue_owning_holder_construct(void)
{
    const uint32_t entry = g_esp, holder = g_ecx;
    g_esp = entry - 8u;
    owning_holder_construct(holder);
    g_esp = entry;
    g_eax = holder;
    guest_return(0);
}

/* 0x001112C0: destroy the holder: delete what the list and the three arrays own and empty the tree and the
 * base; then empty each container again, as its own destructor does, and free the arrays. */
#define OWNING_NODES_ERASE_VA    0x00110AC0u  /* thiscall (first, last) */
#define OWNING_SHORTS_ERASE_VA   0x00110C70u  /* thiscall (first, last) */
#define HOLDER_TREE_ERASE_VA     0x00110CF0u  /* thiscall (where the next goes, first, end) */
#define HOLDER_WORDS_ERASE_VA    0x00011C50u  /* thiscall (first, last) */
#define HOLDER_BASE_DESTROY_VA   0x000CFB60u  /* thiscall () */
#define HOLDER_LIST_RELEASE_VA   0x0002EB60u  /* thiscall (where the next goes, first, last) */
typedef struct { uint32_t root, unknown_0x04[2], first, unknown_0x10[2], end; } HolderTree;  /* zero_0x1C */
_Static_assert(offsetof(HolderTree, first) == 0x0C, "HolderTree layout");
_Static_assert(offsetof(HolderTree, end) == 0x18, "HolderTree layout");

static void holder_array_erase(uint32_t array_va, uint32_t erase_va)
{
    const OwningArray8 *array = GUEST(const OwningArray8, array_va);
    const uint32_t all[2] = { array->data, array->data + (uint32_t)array->count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(erase_va, array_va, 2, all);
}

static void holder_array_destroy(uint32_t array_va)
{
    holder_array_erase(array_va, HOLDER_WORDS_ERASE_VA);
    table_block_free(GUEST(const OwningArray8, array_va)->data);
}

static void holder_tree_erase(uint32_t tree_va, uint32_t slot)
{
    const HolderTree *tree = GUEST(const HolderTree, tree_va);
    const uint32_t end = tree_va + (uint32_t)offsetof(HolderTree, end);
    const uint32_t first = tree->root ? tree->first : end;
    const uint32_t args[3] = { slot, first, end };
    GUEST_U32(slot) = first;
    guest_thiscall(HOLDER_TREE_ERASE_VA, tree_va, 3, args);
}

/* `slots`: three words of the original's: a tree place; the list, or a place; the first array */
static void owning_holder_destroy(uint32_t holder_va, uint32_t slots)
{
    const uint32_t list_va = holder_va + (uint32_t)offsetof(OwningHolder, list);
    const uint32_t tree_va = holder_va + (uint32_t)offsetof(OwningHolder, zero_0x1C);
    const uint32_t array_04 = holder_va + (uint32_t)offsetof(OwningHolder, array_0x04);
    const uint32_t array_10 = holder_va + (uint32_t)offsetof(OwningHolder, array_0x10);
    const uint32_t array_4c = holder_va + (uint32_t)offsetof(OwningHolder, array_0x4C);
    const uint32_t slot_tree = slots, slot_place = slots + 4u, slot_array = slots + 8u;
    const OwnedNodeList *list = GUEST(const OwnedNodeList, list_va);

    const uint32_t owned[2] = { list->next, list_va };
    GUEST_U32(slot_place) = list_va;
    guest_thiscall(OWNING_NODES_ERASE_VA, list_va, 2, owned);
    GUEST_U32(slot_array) = array_04;
    holder_array_erase(array_04, OWNING_SHORTS_ERASE_VA);
    holder_tree_erase(tree_va, slot_tree);
    holder_array_erase(array_4c, HOLDER_WORDS_ERASE_VA);
    holder_array_erase(array_10, OWNING_SHORTS_ERASE_VA);
    guest_thiscall(HOLDER_BASE_DESTROY_VA, holder_va + (uint32_t)offsetof(OwningHolder, base), 0, NULL);

    const uint32_t nodes[3] = { slot_place, list->next, list_va };
    guest_thiscall(HOLDER_LIST_RELEASE_VA, list_va, 3, nodes);
    holder_array_destroy(array_4c);
    holder_tree_erase(tree_va, slot_place);
    holder_array_destroy(array_10);
    holder_array_destroy(array_04);
}

/* thiscall, no arguments; plain ret; three locals and four saved registers; the callers free the holder next
 * and read no result. What the things owned do when deleted: small_writes_decline. */
void containers_glue_owning_holder_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x1Cu;
    owning_holder_destroy(g_ecx, entry - 12u);
    g_esp = entry;
    guest_return(0);
}


/* 0x00061FB0, 0x00061FE0, 0x00062020, 0x00062030, 0x00062240: ask the same kind of object for a state, by
 * what happened to it and the state it is in; what the numbers stand for is not known. 0x00061F30 hands
 * one message on to that state. */
#define OWNER_STATE_SET_VA   0x00061F50u      /* thiscall (state) */
#define OWNER_MODE_B50FDF9F  0xB50FDF9Fu
#define STATE_MESSAGE_PASSED 0x6273E4D4u
typedef struct {
    uint8_t  unknown_0x000[0x3F8];
    uint32_t mode;               /* +0x3F8  a name's crc */
    uint8_t  unknown_0x3FC[0x0C];
    uint32_t current;            /* +0x408  KeyValue * (a state and its handler), 0 before the first */
} OwnerInState;
_Static_assert(offsetof(OwnerInState, mode) == 0x3F8, "OwnerInState layout");
_Static_assert(offsetof(OwnerInState, current) == 0x408, "OwnerInState layout");

static bool owner_in_state(uint32_t owner_va, uint32_t state)
{
    const uint32_t current = GUEST(const OwnerInState, owner_va)->current;
    return current && GUEST(const KeyValue, current)->key == state;
}

static void owner_ask_state(uint32_t owner_va, uint32_t state)
{
    guest_thiscall(OWNER_STATE_SET_VA, owner_va, 1, &state);
}

/* what the state's handler leaves, or the message itself when it is another one */
static uint32_t owner_state_message(uint32_t owner_va, uint32_t message)
{
    const uint32_t arguments[2] = { message, 0 };
    if (message != STATE_MESSAGE_PASSED)
        return message;
    const uint32_t current = GUEST(const OwnerInState, owner_va)->current;
    return guest_call(GUEST(const KeyValue, current)->value, owner_va, current, 2, arguments);
}

static void owner_state_ask_4(uint32_t owner_va)
{
    if (!owner_in_state(owner_va, 6) && !owner_in_state(owner_va, 4))
        owner_ask_state(owner_va, 4);
}

static void owner_state_ask_1_or_5(uint32_t owner_va)
{
    if (owner_in_state(owner_va, 3) || owner_in_state(owner_va, 1))
        return;
    owner_ask_state(owner_va, owner_in_state(owner_va, 6) || owner_in_state(owner_va, 4) ? 5 : 1);
}

static void owner_state_ask_1(uint32_t owner_va) { owner_ask_state(owner_va, 1); }

/* only an object that is in a state other than 0 and 2 */
static void owner_state_ask_2_from_others(uint32_t owner_va)
{
    if (GUEST(const OwnerInState, owner_va)->current && !owner_in_state(owner_va, 2) && !owner_in_state(owner_va, 0))
        owner_ask_state(owner_va, 2);
}

static void owner_state_ask_2_or_0(uint32_t owner_va)
{
    if (GUEST(const OwnerInState, owner_va)->mode == OWNER_MODE_B50FDF9F)
        owner_state_ask_2_from_others(owner_va);
    else
        owner_ask_state(owner_va, 0);
}

static void owner_state_ask_2(uint32_t owner_va)
{
    if (GUEST(const OwnerInState, owner_va)->mode == OWNER_MODE_B50FDF9F)
        owner_state_ask_2_from_others(owner_va);
}

/* thiscall, one argument (the message's address), ret 4, no saved registers. A vtable's method (the word at
 * 0x0022AAAC), so what a caller reads is not known: all of eax is given. */
void containers_glue_owner_state_message(void)
{
    g_eax = owner_state_message(g_ecx, GUEST_U32(guest_arg(0)));
    guest_return(4);
}

/* All five: thiscall, plain ret, no saved registers; no caller reads a result. The states' handlers:
 * objects_writes_decline. */
void containers_glue_owner_state_ask_4(void)
{
    owner_state_ask_4(g_ecx);
    guest_return(0);
}
void containers_glue_owner_state_ask_1_or_5(void)
{
    owner_state_ask_1_or_5(g_ecx);
    guest_return(0);
}
void containers_glue_owner_state_ask_1(void)
{
    owner_state_ask_1(g_ecx);
    guest_return(0);
}
void containers_glue_owner_state_ask_2_or_0(void)
{
    owner_state_ask_2_or_0(g_ecx);
    guest_return(0);
}
void containers_glue_owner_state_ask_2(void)
{
    owner_state_ask_2(g_ecx);
    guest_return(0);
}

/* 0x00063AF0: the address of the value kept under a key (given by address) in a table with open slots, or
 * 0. Only a slot in use can match, and a slot never used does not end the search (kept). */
static uint32_t slot_table_value_of(const FunctionTable *table, uint32_t key)
{
    uint32_t slot = (uint32_t)table->mask & key;
    for (int32_t probes = 0; probes <= table->mask; probes++) {
        if (function_slot_used(table, slot) && GUEST(const KeyValue, table->records)[slot].key == key)
            return table->records + slot * (uint32_t)sizeof(KeyValue) + (uint32_t)offsetof(KeyValue, value);
        slot = (slot + 1u) & (uint32_t)table->mask;
    }
    return 0;
}

/* thiscall, one argument, ret 4; eax. Writes nothing: small_writes_none. */
void containers_glue_slot_table_value_of(void)
{
    g_eax = slot_table_value_of(GUEST(const FunctionTable, g_ecx), GUEST_U32(guest_arg(0)));
    guest_return(4);
}

/* 0x00064840: change the flags of the thing with a name, kept in a hash table, as a word from the script
 * says. False when there is no such thing or word. The words are crcs of names that are not known. */
#define NAMED_THING_FIND_VA   0x0010E290u     /* thiscall on the table: (where the entry goes, the name's address) */
#define NAMED_THING_NONE      0xA00FA00Fu
#define THING_WORD_ACE41BB4   0xACE41BB4u     /* these two clear both of 0x200 and 0x400, and tell the thing */
#define THING_WORD_FFEC93F6   0xFFEC93F6u
#define THING_BITS_600        0x00000600u
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t named[3];           /* +0x2C  HashTable: a name -> its thing */
} NamedThings;
_Static_assert(offsetof(NamedThings, named) == 0x2C, "NamedThings layout");
typedef struct {
    uint32_t vtable;
    uint32_t unknown_0x04;
    uint32_t flags;              /* +0x08 */
    uint8_t  unknown_0x0C[0x1C];
    uint16_t field_0x28;
} FlaggedThing;
_Static_assert(offsetof(FlaggedThing, flags) == 0x08, "FlaggedThing layout");
_Static_assert(offsetof(FlaggedThing, field_0x28) == 0x28, "FlaggedThing layout");
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t method_0x28; } FlaggedThingVtable;       /* +0x28 () */
_Static_assert(offsetof(FlaggedThingVtable, method_0x28) == 0x28, "FlaggedThingVtable layout");
typedef struct { uint32_t word, clear, set; } ThingFlagWord;

static const ThingFlagWord k_thing_flag_words[] = {
    { 0x0E4C7BD2u, 0, 0x00000004u },          { 0x48A807EFu, 0x00000004u, 0 },
    { 0x6E7886A9u, 0, 0x00000008u },          { 0x607805E6u, 0x00000008u, 0 },
    { 0x2F672901u, 0, 0x00000010u },          { 0xCE9E85F3u, 0x00000010u, 0 },
    { 0x22240FD8u, 0, 0x00000020u },          { 0xC3DDA32Au, 0x00000020u, 0 },
    { 0x26E5126Fu, 0, 0x00000040u },          { 0xC71CBE9Du, 0x00000040u, 0 },
    { 0x38A2426Au, 0, 0x00000080u },          { 0xD95BEE98u, 0x00000080u, 0 },
    { 0x3C635FDDu, 0, 0x00000100u },          { 0xD0D9D5F6u, 0x00000100u, 0 },
    { 0x31207904u, 0, 0x00000100u },          { 0xDD9AF32Fu, 0x00000100u, 0 },
    { 0xA50E8ACCu, 0, 0x000001F0u },          { 0x93FDC4E4u, 0x000001F0u, 0 },
    { 0xC2169BD4u, 0x00000400u, 0x00000200u }, { 0xA52F4DC7u, 0x00000200u, 0x00000400u },
    { 0x74789EF6u, 0, 0x00001000u },          { 0x95813204u, 0x00001000u, 0 },
    { 0xBAD3A60Au, 0, 0x00002000u },          { 0x8729AE28u, 0x00002000u, 0 },
    { 0x312056F4u, 0, 0x00004000u },          { 0x09E49F3Au, 0x00004000u, 0 },
    { 0x76E67B07u, 0x00180000u, 0x00040000u },  /* one of three */
    { 0xB0C6B911u, 0x00140000u, 0x00080000u },
    { 0x4F640035u, 0x000C0000u, 0x00100000u },
    { 0xA7CD508Eu, 0, 0x02000000u },          { 0xB83A99CDu, 0, 0x02000000u },
};
enum { THING_FLAG_WORDS = sizeof k_thing_flag_words / sizeof k_thing_flag_words[0] };

static void thing_drop_bits_600(uint32_t thing_va)
{
    FlaggedThing *thing = GUEST(FlaggedThing, thing_va);
    const uint16_t kept = thing->field_0x28;
    if (kept) {
        guest_thiscall(GUEST(const FlaggedThingVtable, thing->vtable)->method_0x28, thing_va, 0, NULL);
        thing->field_0x28 = kept;
    }
    thing->flags &= ~THING_BITS_600;
}

/* `slot_va`: where the search leaves what it found: the original's own first argument */
static bool named_thing_set_flags(uint32_t self, uint32_t name_va, uint32_t word, uint32_t slot_va)
{
    const uint32_t find[2] = { slot_va, name_va };
    guest_thiscall(NAMED_THING_FIND_VA, self + (uint32_t)offsetof(NamedThings, named), 2, find);
    const uint32_t entry = GUEST_U32(slot_va);
    if (entry == NAMED_THING_NONE)
        return false;
    const uint32_t thing_va = GUEST(const KeyValue, entry)->value;
    if (!thing_va)
        return false;
    if (word == THING_WORD_ACE41BB4 || word == THING_WORD_FFEC93F6) {
        thing_drop_bits_600(thing_va);
        return true;
    }
    for (int i = 0; i < THING_FLAG_WORDS; i++)
        if (k_thing_flag_words[i].word == word) {
            FlaggedThing *thing = GUEST(FlaggedThing, thing_va);
            thing->flags = (thing->flags & ~k_thing_flag_words[i].clear) | k_thing_flag_words[i].set;
            return true;
        }
    return false;
}

/* thiscall, two arguments, ret 8, one saved register; al, handed up. The first argument's slot is left with
 * the entry found. Two of the words call a method of the thing: objects_writes_decline. */
void containers_glue_named_thing_set_flags(void)
{
    const uint32_t entry = g_esp, name_va = guest_arg(0), word = guest_arg(1);
    g_esp = entry - 4u;
    const bool known = named_thing_set_flags(g_ecx, name_va, word, entry + 4u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (known ? 1u : 0u);
    guest_return(8);
}

/* 0x00065470, 0x00065540: offer a sweep the things of a list (an array, and a ring with a count): each
 * whose bits the sweep asks for is taken off the sweep's own list, told the first word, and asked whether
 * it is touched; then it goes on the list again with the second word, or is told that it is not. */
#define SWEEP_LIST_ERASE_VA  0x00064DF0u      /* thiscall on the sweep: (thing) */
#define SWEEP_LIST_INSERT_VA 0x00064F70u      /* thiscall on the list: (where the place goes, before, entry) */
typedef struct {
    uint8_t     unknown_0x00[4];
    uint32_t    place[3];        /* +0x04 */
    uint32_t    other[3];        /* +0x10 */
    uint8_t     unknown_0x1C[8];
    uint32_t    asked_bits;      /* +0x24 */
    uint32_t    wanted_bits;     /* +0x28 */
    uint8_t     unknown_0x2C[0x5C];
    Dword3Array touched;         /* +0x88  SweptThing[] */
} ThingSweep;
_Static_assert(offsetof(ThingSweep, asked_bits) == 0x24, "ThingSweep layout");
_Static_assert(offsetof(ThingSweep, touched) == offsetof(ListHolder, list), "ThingSweep layout");
typedef struct { uint32_t thing, unknown_0x04, given; } SweptThing;
_Static_assert(sizeof(SweptThing) == DWORD3_SIZE, "SweptThing size");
typedef struct { uint32_t vtable, bits; } SweepableThing;
typedef struct {
    uint32_t unknown_0x00[3];
    uint32_t is_touched;         /* +0x0C  (place, other, word) -> bool */
    uint32_t unknown_0x10;
    uint32_t start;              /* +0x14  (word) */
    uint32_t unknown_0x18[2];
    uint32_t not_touched;        /* +0x20  () */
} SweepableVtable;
_Static_assert(offsetof(SweepableVtable, is_touched) == 0x0C, "SweepableVtable layout");
_Static_assert(offsetof(SweepableVtable, start) == 0x14, "SweepableVtable layout");
_Static_assert(offsetof(SweepableVtable, not_touched) == 0x20, "SweepableVtable layout");
typedef struct { int32_t count; uint32_t thing[]; } ThingArray;
typedef struct { uint32_t next, prev, thing; } ThingLink;
typedef struct { uint32_t first, last, unknown_0x08; int32_t count; } ThingRing;               /* +0x0C */
_Static_assert(offsetof(ThingRing, count) == 0x0C, "ThingRing layout");
/* what is given to each, and the caller's memory for the entry and for its place */
typedef struct { uint32_t start_word, given_word, entry_va, place_va; } SweepOffer;

static const SweepableVtable *sweepable_vtable(uint32_t thing)
{
    return GUEST(const SweepableVtable, GUEST(const SweepableThing, thing)->vtable);
}

static void sweep_list_append(uint32_t sweep_va, uint32_t thing, const SweepOffer *offer)
{
    const Dword3Array *touched = &GUEST(const ThingSweep, sweep_va)->touched;
    const uint32_t end = touched->data + touched->count * (uint32_t)sizeof(SweptThing);
    const uint32_t insert[3] = { offer->place_va, end, offer->entry_va };
    *GUEST(SweptThing, offer->entry_va) = (SweptThing){ thing, 0, offer->given_word };
    guest_thiscall(SWEEP_LIST_INSERT_VA, sweep_va + (uint32_t)offsetof(ThingSweep, touched), 3, insert);
}

static void sweep_offer_thing(uint32_t sweep_va, uint32_t thing, const SweepOffer *offer)
{
    const ThingSweep *sweep = GUEST(const ThingSweep, sweep_va);
    const uint32_t ask[3] = { sweep_va + (uint32_t)offsetof(ThingSweep, place),
                              sweep_va + (uint32_t)offsetof(ThingSweep, other), offer->given_word };
    if ((GUEST(const SweepableThing, thing)->bits & sweep->asked_bits) != sweep->wanted_bits)
        return;
    guest_thiscall(SWEEP_LIST_ERASE_VA, sweep_va, 1, &thing);
    guest_thiscall(sweepable_vtable(thing)->start, thing, 1, &offer->start_word);
    if (guest_thiscall(sweepable_vtable(thing)->is_touched, thing, 3, ask) & 0xFFu)
        sweep_list_append(sweep_va, thing, offer);
    else
        guest_thiscall(sweepable_vtable(thing)->not_touched, thing, 0, NULL);
}

/* both counts are read again after each thing */
static void sweep_offer_array(uint32_t sweep_va, uint32_t array_va, const SweepOffer *offer)
{
    if (!array_va)
        return;
    const ThingArray *array = GUEST(const ThingArray, array_va);
    for (int32_t i = 0; i < array->count; i++)
        sweep_offer_thing(sweep_va, array->thing[i], offer);
}

/* each thing is found by walking from the head again */
static void sweep_offer_ring(uint32_t sweep_va, uint32_t ring_va, const SweepOffer *offer)
{
    if (!ring_va)
        return;
    const ThingRing *ring = GUEST(const ThingRing, ring_va);
    for (int32_t i = 0; i < ring->count; i++) {
        uint32_t link = ring->first;
        for (int32_t k = i; k != 0; k--)
            link = GUEST(const ThingLink, link)->next;
        sweep_offer_thing(sweep_va, GUEST(const ThingLink, link)->thing, offer);
    }
}

/* thiscall, three arguments (the array, the two words), ret 12; four words of locals (the place, the entry)
 * and four saved registers; the caller reads no result. The things' methods: objects_writes_decline. */
void containers_glue_sweep_offer_array(void)
{
    const uint32_t entry = g_esp, array = guest_arg(0);
    const SweepOffer offer = { guest_arg(1), guest_arg(2), entry - 12u, entry - 16u };
    g_esp = entry - 32u;
    sweep_offer_array(g_ecx, array, &offer);
    g_esp = entry;
    guest_return(12);
}

/* The same with a ring; the place goes to the first argument's slot. */
void containers_glue_sweep_offer_ring(void)
{
    const uint32_t entry = g_esp, ring = guest_arg(0);
    const SweepOffer offer = { guest_arg(1), guest_arg(2), entry - 12u, entry + 4u };
    g_esp = entry - 28u;
    sweep_offer_ring(g_ecx, ring, &offer);
    g_esp = entry;
    guest_return(12);
}

/* 0x0006A0D0: take down the script functions of 0x00069EA0: forget them, and from the last table to the
 * first release the slots still in use and free the two blocks. */
#define SCRIPT_FUNCTIONS_FORGET_VA 0x00069EA0u     /* thiscall */

static void script_functions_destroy(uint32_t self)
{
    guest_thiscall(SCRIPT_FUNCTIONS_FORGET_VA, self, 0, NULL);
    for (uint32_t i = FUNCTION_TABLES; i-- > 0; ) {
        const uint32_t table_va = self + (uint32_t)offsetof(ScriptFunctions, table) + i * (uint32_t)sizeof(FunctionTable);
        const FunctionTable *table = GUEST(const FunctionTable, table_va);
        for (uint32_t slot = 0; (int32_t)slot <= table->mask; slot++)
            if (function_slot_used(table, slot))
                guest_thiscall(SLOT_RELEASE_VA, table_va, 1, &slot);
        const uint32_t records = table->records;
        guest_call(TABLE_FREE_VA, 0, 0, 1, &records);
        const uint32_t both[2] = { table->states, records };
        guest_call(TABLE_FREE_VA, 0, 0, 2, both);    /* the first call's argument is still there */
    }
}

/* thiscall, plain ret, three saved registers; the caller reads no result. Six frees in a row, and the
 * script engine's own lists: objects_writes_decline. */
void containers_glue_script_functions_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    script_functions_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0007E810: where a number belongs in a sorted list of numbers kept inside the object: the place of the
 * first that is not below it. */
typedef struct { int32_t count; uint32_t number[]; } SortedNumbers;

static uint32_t sorted_numbers_place(const SortedNumbers *list, uint32_t number)
{
    int32_t low = 0, high = list->count - 1, middle = 0;
    if (list->count == 0)
        return 0;
    while (low <= high) {
        middle = (high + low) / 2;
        if (list->number[middle] == number)
            return (uint32_t)middle;
        if (list->number[middle] > number)
            high = middle - 1;
        else
            low = middle + 1;
    }
    return (uint32_t)middle + (list->number[middle] < number ? 1u : 0u);
}

/* thiscall, two arguments (where the place goes, the number's address), ret 8; eax = the first argument */
void containers_glue_sorted_numbers_place(void)
{
    const uint32_t out = guest_arg(0), first = g_ecx + (uint32_t)offsetof(SortedNumbers, number);
    const uint32_t place = sorted_numbers_place(GUEST(const SortedNumbers, g_ecx), GUEST_U32(guest_arg(1)));
    GUEST_U32(out) = first + place * (uint32_t)sizeof(uint32_t);
    g_eax = out;
    guest_return(8);
}

int containers_writes_sorted_numbers_place(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), (uint32_t)sizeof(uint32_t));
}

/* 0x00081280: note a thing under a key in a sorted map (unless the key is there, or is 0) and in a vector
 * (unless it is there). */
#define KEYED_FIND_VA    0x000810F0u    /* thiscall on the map: (where the node goes, the key's address) */
#define KEYED_INSERT_VA  0x000811A0u    /* thiscall on the map: (where the node goes, the key's address, thing) */
#define NOTED_APPEND_VA  0x00095DC0u    /* thiscall on the vector: (where the place goes, thing) */
typedef struct { uint32_t root, first_marker[5], end_marker[5], count; } KeyedThings;
_Static_assert(offsetof(KeyedThings, end_marker) == 0x18, "KeyedThings layout");
typedef struct {
    uint8_t     unknown_0x00[0x1C];
    KeyedThings keyed;           /* +0x1C */
    uint32_t    count;           /* +0x4C  a vector of words */
    uint32_t    capacity;
    uint32_t    things;          /* +0x54 */
} NotedThings;
_Static_assert(offsetof(NotedThings, count) == 0x4C, "NotedThings layout");
_Static_assert(offsetof(NotedThings, things) == 0x54, "NotedThings layout");

/* `key_va`, `out_va`: the two arguments' own slots, which the original hands to the three calls */
static void thing_note_keyed(uint32_t self, uint32_t thing, uint32_t key_va, uint32_t out_va)
{
    const uint32_t map = self + (uint32_t)offsetof(NotedThings, keyed);
    const uint32_t find[2] = { out_va, key_va }, insert[3] = { out_va, key_va, thing };
    const uint32_t found = guest_thiscall(KEYED_FIND_VA, map, 2, find);
    if (GUEST_U32(found) == map + (uint32_t)offsetof(KeyedThings, end_marker))
        guest_thiscall(KEYED_INSERT_VA, map, 3, insert);
}

static void thing_note(uint32_t self, uint32_t thing, uint32_t key_va, uint32_t out_va)
{
    const uint32_t append[2] = { key_va, thing };
    if (GUEST_U32(key_va))
        thing_note_keyed(self, thing, key_va, out_va);
    const NotedThings *noted = GUEST(const NotedThings, self);
    for (uint32_t i = 0; i != noted->count; i++)
        if (GUEST(const uint32_t, noted->things)[i] == thing)
            return;
    guest_thiscall(NOTED_APPEND_VA, self + (uint32_t)offsetof(NotedThings, count), 2, append);
}

/* thiscall, two arguments (the key, the thing), ret 8, three saved registers; no caller reads a result.
 * Both argument slots are written: a node goes to the second, the place in the vector to the first. The
 * map and the vector can both allocate: objects_writes_decline. */
void containers_glue_thing_note(void)
{
    const uint32_t entry = g_esp, thing = guest_arg(1);
    g_esp = entry - 12u;
    thing_note(g_ecx, thing, entry + 4u, entry + 8u);
    g_esp = entry;
    guest_return(8);
}

/* What giving a slot object its slot writes, for a routine elsewhere that constructs one: appended at
 * out[n]; -1 as slot_pool_acquire_writes. */
int containers_slot_object_slot_writes(GuestRange *out, int max, int n, uint32_t object)
{
    if (n < 0)
        return -1;
    return slot_pool_acquire_writes(out, max, slot_pool_va(), object + (uint32_t)offsetof(SlotObject, link), n);
}

/* 0x00074A00: ask a machine of states for a state by id. The state asked for is told of the change, and may
 * refuse it or name another; then the state now current (the one last asked for, when some wait) is asked in
 * the same way. What is left is put at the end of the changes that wait. True when it was. */
#define STATE_RANGE_FIND_VA    0x000740F0u   /* thiscall on the machine: (id) -> StateRange * or 0 */
#define STATE_MESSAGE_INIT_VA  0x00111440u   /* thiscall on the message: (crc) */
#define STATE_LEAVE_INIT_VA    0x000740B0u   /* thiscall on the message: (from id, from, to id, to) -> it */
#define STATE_CHANGE_INSERT_VA 0x000748F0u   /* thiscall on the list: (where the node goes, before, value) */
#define STATE_MESSAGE_ENTERING 0x2C4F6A80u
#define STATE_MESSAGE_VTABLE   0x00229C38u
typedef struct { uint32_t id, range; } StateChoice;                      /* StateRange * */
typedef struct {
    uint32_t next, prev;
    StateChoice to;              /* +0x08 */
    uint32_t unknown_0x10[2];
} WaitingChange;
typedef struct {
    StateRangeTable states;
    uint8_t         unknown_0x08[0x10];
    StateChoice     current;     /* +0x18 */
    uint8_t         unknown_0x20[8];
    uint32_t        waiting_first, waiting_last, waiting_count;          /* +0x28  WaitingChange */
} StateMachineQueue;
_Static_assert(offsetof(StateMachineQueue, current) == 0x18, "StateMachineQueue layout");
_Static_assert(offsetof(StateMachineQueue, waiting_first) == 0x28, "StateMachineQueue layout");
/* The original's locals, in its own places: handlers are given their addresses, and three bytes beside a
 * flag end up in the list as the message left them (kept). */
typedef struct {
    uint32_t unknown_0x00;
    struct {
        uint8_t     accepted, at_once, unknown_0x02[2];
        StateChoice to;
    } answer;                    /* +0x04 */
    union {
        struct { uint32_t vtable, crc, from_id, to_id, from, to; } message;
        struct { StateChoice to; uint8_t at_once, unknown_0x09[3]; uint32_t word; } change;
    };                           /* +0x10 */
} StateAskFrame;
_Static_assert(offsetof(StateAskFrame, answer) == 0x04, "StateAskFrame layout");
_Static_assert(offsetof(StateAskFrame, message) == 0x10, "StateAskFrame layout");
_Static_assert(offsetof(StateAskFrame, change.at_once) == 0x18, "StateAskFrame layout");
_Static_assert(sizeof(StateAskFrame) == 0x28, "StateAskFrame size");
typedef struct { uint32_t machine, owner, frame_va; StateAskFrame *f; } StateAsk;

/* send the message to a state's handler; false when it refuses, or names a state that there is not */
static bool state_ask_handler(const StateAsk *ask, uint32_t range, uint32_t message_va)
{
    const uint32_t asked = ask->f->answer.to.id;
    const uint32_t answer_va = ask->frame_va + (uint32_t)offsetof(StateAskFrame, answer);
    guest_call(GUEST(const StateRange, range)->handler, ask->owner, message_va, 1, &answer_va);
    if (!ask->f->answer.accepted)
        return false;
    const uint32_t named = ask->f->answer.to.id;
    if (named == asked)
        return true;
    ask->f->answer.to.range = guest_thiscall(STATE_RANGE_FIND_VA, ask->machine, 1, &named);
    return ask->f->answer.to.range != 0;
}

static bool state_ask_entering(const StateAsk *ask, StateChoice from, StateChoice to)
{
    static const uint32_t crc = STATE_MESSAGE_ENTERING;
    const uint32_t message_va = ask->frame_va + (uint32_t)offsetof(StateAskFrame, message);
    StateAskFrame *f = ask->f;
    f->answer.accepted = 0;
    f->answer.at_once = 0;
    f->answer.to = to;
    guest_thiscall(STATE_MESSAGE_INIT_VA, message_va, 1, &crc);
    f->message.vtable = STATE_MESSAGE_VTABLE;
    f->message.from_id = from.id;
    f->message.to_id = to.id;
    f->message.from = from.range;
    f->message.to = to.range;
    return state_ask_handler(ask, to.range, message_va);
}

static bool state_ask_leaving(const StateAsk *ask, StateChoice from)
{
    const StateChoice to = ask->f->answer.to;
    const uint32_t payload[4] = { from.id, from.range, to.id, to.range };
    if (from.range == to.range && from.id == to.id)
        return false;
    ask->f->answer.accepted = 0;
    const uint32_t message = guest_thiscall(STATE_LEAVE_INIT_VA,
                                            ask->frame_va + (uint32_t)offsetof(StateAskFrame, message), 4, payload);
    return state_ask_handler(ask, from.range, message);
}

/* the first entry whose range covers the id */
static uint32_t machine_state_range(const StateRangeTable *states, uint32_t id)
{
    const StateRange *entry = GUEST(const StateRange, states->entries);
    for (uint32_t i = 0; i < states->count; i++)
        if (id >= entry[i].first_id && id <= entry[i].last_id)
            return states->entries + i * (uint32_t)sizeof(StateRange);
    return 0;
}

/* `node_va`: where the new node's address goes: the original's own first argument */
static bool state_machine_ask(const StateAsk *ask, uint32_t id, uint32_t word, uint32_t node_va)
{
    const StateMachineQueue *machine = GUEST(const StateMachineQueue, ask->machine);
    const uint32_t list = ask->machine + (uint32_t)offsetof(StateMachineQueue, waiting_first);
    const uint32_t insert[3] = { node_va, list, ask->frame_va + (uint32_t)offsetof(StateAskFrame, change) };
    const StateChoice to = { id, machine_state_range(&machine->states, id) };
    StateAskFrame *f = ask->f;
    if (!to.range)
        return false;
    const StateChoice from = machine->waiting_count ? GUEST(const WaitingChange, machine->waiting_last)->to
                                                    : machine->current;
    if (!state_ask_entering(ask, from, to))
        return false;
    if (!from.range)
        f->answer.at_once = 1;
    else if (!state_ask_leaving(ask, from))
        return false;
    f->change.word = word;
    f->change.to = f->answer.to;
    f->change.at_once = f->answer.at_once;
    guest_thiscall(STATE_CHANGE_INSERT_VA, list, 3, insert);
    return true;
}

/* thiscall, three arguments (the owner, the state's id, a word kept with the change), ret 12; 0x28 bytes of
 * locals and four saved registers; al (some callers hand it up, none reads more). The owner's slot is
 * scratch. The states' handlers: objects_writes_decline. */
void containers_glue_state_machine_ask(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(StateAskFrame);
    const uint32_t id = guest_arg(1), word = guest_arg(2);
    const StateAsk ask = { g_ecx, guest_arg(0), frame, GUEST(StateAskFrame, frame) };
    g_esp = frame - 16u;
    const bool waits = state_machine_ask(&ask, id, word, entry + 4u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (waits ? 1u : 0u);
    guest_return(12);
}

/* 0x00074290, 0x00074530: carry out the changes of state that wait in a machine: the first, and with it all that
 * may be made at once. When the state asked for has the handler of the current one, that hears two messages (not
 * reversed); else the current state's hears "exit" and the new one's "enter". Each may put another state in its
 * answer, which is then the current one, though no other handler is asked. The machine keeps the state it left,
 * and tells its owner of the change. */
#define STATE_TELL_VA            0x00074130u   /* thiscall on the state's entry: (owner, message, answer, script function) */
#define STATE_FUNCTION_FORGET_VA 0x00139270u   /* thiscall on the script state: (reference) */
#define STATE_CHANGE_FREE_VA     0x0006B710u   /* cdecl (block) */
#define STATE_WORLD_VA           0x00286768u
#define STATE_MESSAGE_ENTER      0x9E7EDF34u   /* "enter" */
#define STATE_MESSAGE_EXIT       0x37EC8C25u   /* "exit" */
#define STATE_MESSAGE_F470790E   0xF470790Eu
#define STATE_MESSAGE_52424274   0x52424274u
#define STATE_FUNCTION_NONE      (-2)
typedef struct {
    StateChoice to;
    uint8_t     at_once, unknown_0x09[3];
    int32_t     function;        /* +0x0C  the script's, a reference; none when negative */
} StateHeld;
typedef struct { uint32_t next, prev; StateHeld change; } WaitingStateHeld;
typedef struct {
    StateRangeTable states;
    StateHeld       previous, current;                                   /* +0x08, +0x18 */
    uint32_t        waiting_first, waiting_last, waiting_count;          /* +0x28 */
    uint32_t        changed_at;  /* +0x34  the world's clock, a float */
    uint32_t        on_change;   /* +0x38  registers: owner, the id left; (the id now) */
} RunningStates;
_Static_assert(offsetof(RunningStates, current) == 0x18, "RunningStates layout");
_Static_assert(offsetof(RunningStates, waiting_first) == 0x28, "RunningStates layout");
_Static_assert(offsetof(RunningStates, on_change) == 0x38, "RunningStates layout");
typedef struct {
    uint8_t  unknown_0x0000[0x0C];
    uint32_t now;                /* +0x0C */
    uint8_t  unknown_0x0010[0x3038];
    uint32_t script;             /* +0x3048 */
} StateWorld;
_Static_assert(offsetof(StateWorld, script) == 0x3048, "StateWorld layout");
typedef struct { uint8_t accepted, at_once, unknown_0x02[2]; StateChoice to; } StateAnswer;
typedef struct { uint32_t vtable, crc, word[4]; } StateNote;

/* where a routine's own stack holds a message and the answer to it, from its lowest local on */
typedef struct { uint32_t note, answer; } StateTalk;
typedef struct { uint32_t frame; StateTalk again, again_second, exit, enter; } StateTalkFrame;
static const StateTalkFrame k_state_talk_74290 = { 0x5Cu, { 0x20u, 0x14u }, { 0x20u, 0x14u }, { 0x44u, 0x14u }, { 0x44u, 0x20u } };
static const StateTalkFrame k_state_talk_74530 = { 0xA0u, { 0x5Cu, 0x14u }, { 0x48u, 0x14u }, { 0x70u, 0x20u }, { 0x88u, 0x2Cu } };
typedef struct { uint32_t machine, owner, frame_va; const StateTalkFrame *at; } StateStep;

static StateAnswer *state_answer_begin(const StateStep *step, StateTalk at, StateChoice to)
{
    StateAnswer *answer = GUEST(StateAnswer, step->frame_va + at.answer);
    answer->accepted = 0;
    answer->at_once = 0;
    answer->to = to;
    return answer;
}

/* tell the current state's handler, and the script function `function` */
static void state_step_tell(const StateStep *step, StateTalk at, uint32_t crc, const uint32_t *words, unsigned count, int32_t function)
{
    const uint32_t note_va = step->frame_va + at.note;
    StateNote *note = GUEST(StateNote, note_va);
    guest_thiscall(STATE_MESSAGE_INIT_VA, note_va, 1, &crc);
    note->vtable = STATE_MESSAGE_VTABLE;
    memcpy(note->word, words, count * sizeof words[0]);
    const uint32_t arguments[4] = { step->owner, note_va, step->frame_va + at.answer, (uint32_t)function };
    guest_thiscall(STATE_TELL_VA, GUEST(const RunningStates, step->machine)->current.to.range, 4, arguments);
}

static void state_function_forget(RunningStates *machine)
{
    const uint32_t reference = (uint32_t)machine->current.function;
    if (machine->current.function < 0)
        return;
    guest_thiscall(STATE_FUNCTION_FORGET_VA, GUEST(const StateWorld, GUEST_U32(STATE_WORLD_VA))->script, 1, &reference);
    machine->current.function = STATE_FUNCTION_NONE;
}

/* all but the three bytes beside the flag, which stay as they are */
static void state_held_copy(StateHeld *to, const StateHeld *from)
{
    to->to = from->to;
    to->at_once = from->at_once;
    to->function = from->function;
}

/* the state asked for has the current one's handler: the answer after two messages */
static StateChoice state_step_again(const StateStep *step, const StateHeld *change)
{
    const RunningStates *machine = GUEST(const RunningStates, step->machine);
    const StateAnswer *answer = state_answer_begin(step, step->at->again, change->to);
    const uint32_t first[3] = { machine->current.to.id, change->to.id, change->to.range };
    state_step_tell(step, step->at->again, STATE_MESSAGE_F470790E, first, 3, machine->current.function);
    const uint32_t second[3] = { machine->current.to.id, change->to.id, machine->current.to.range };
    state_step_tell(step, step->at->again_second, STATE_MESSAGE_52424274, second, 3, change->function);
    return answer->to;
}

static void state_step_change(const StateStep *step, StateHeld *change)
{
    RunningStates *machine = GUEST(RunningStates, step->machine);
    if (machine->current.to.range) {
        const StateAnswer *answer = state_answer_begin(step, step->at->exit, change->to);
        const uint32_t leaving[4] = { machine->current.to.id, change->to.id, machine->current.to.range, change->to.range };
        state_step_tell(step, step->at->exit, STATE_MESSAGE_EXIT, leaving, 4, machine->current.function);
        change->to = answer->to;
    }
    state_function_forget(machine);
    state_held_copy(&machine->previous, &machine->current);
    state_held_copy(&machine->current, change);
    const StateAnswer *answer = state_answer_begin(step, step->at->enter, change->to);
    const uint32_t entering[4] = { machine->previous.to.id, machine->previous.to.range, change->to.id, change->to.range };
    state_step_tell(step, step->at->enter, STATE_MESSAGE_ENTER, entering, 4, machine->current.function);
    machine->current.to = answer->to;
}

/* take the first change off the list */
static StateHeld waiting_change_take(RunningStates *machine)
{
    const uint32_t node_va = machine->waiting_first;
    WaitingStateHeld *node = GUEST(WaitingStateHeld, node_va);
    const StateHeld change = node->change;
    const uint32_t next = node->next, prev = node->prev;
    GUEST(WaitingStateHeld, prev)->next = next;
    GUEST(WaitingStateHeld, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    guest_thiscall(STATE_CHANGE_FREE_VA, 0, 1, &node_va);
    machine->waiting_count--;
    return change;
}

static void state_change_announce(const StateStep *step)
{
    RunningStates *machine = GUEST(RunningStates, step->machine);
    const uint32_t now = machine->current.to.id;
    guest_call(machine->on_change, step->owner, machine->previous.to.id, 1, &now);
    machine->changed_at = GUEST(const StateWorld, GUEST_U32(STATE_WORLD_VA))->now;
}

/* 0x00074290: one change: the first that waits, or to the machine's first state when none does. When the
 * handler stays the same the flag of the change is dropped and its script function never forgotten (kept). */
static void waiting_state_step(const StateStep *step)
{
    RunningStates *machine = GUEST(RunningStates, step->machine);
    const uint32_t first_state = machine->states.entries;
    StateHeld change = { { GUEST(const StateRange, first_state)->first_id, first_state }, 0, { 0 }, STATE_FUNCTION_NONE };
    if (machine->waiting_first != step->machine + (uint32_t)offsetof(RunningStates, waiting_first))
        change = waiting_change_take(machine);
    if (machine->current.to.range && machine->current.to.range == change.to.range) {
        machine->current.to = state_step_again(step, &change);
        state_function_forget(machine);
        state_held_copy(&machine->previous, &machine->current);
    } else {
        state_step_change(step, &change);
    }
    state_change_announce(step);
}

/* 0x00074530: every change that waits, up to the first that is not to be made at once */
static void waiting_states_step_at_once(const StateStep *step)
{
    RunningStates *machine = GUEST(RunningStates, step->machine);
    const uint32_t end = step->machine + (uint32_t)offsetof(RunningStates, waiting_first);
    while (machine->waiting_first != end && GUEST(const WaitingStateHeld, machine->waiting_first)->change.at_once) {
        StateHeld change = waiting_change_take(machine);
        if (machine->current.to.range && machine->current.to.range == change.to.range) {
            change.to = state_step_again(step, &change);
            state_function_forget(machine);
            state_held_copy(&machine->current, &change);
            state_held_copy(&machine->previous, &machine->current);
        } else {
            state_step_change(step, &change);
        }
        state_change_announce(step);
    }
}

/* both: thiscall (owner), ret 4; four saved registers below the locals; no caller reads a result. The states'
 * handlers and the scripts may do anything: containers_writes_waiting_state_step declines. */
void containers_glue_waiting_state_step(void)
{
    const uint32_t entry = g_esp;
    const StateStep step = { g_ecx, guest_arg(0), entry - k_state_talk_74290.frame, &k_state_talk_74290 };
    g_esp = step.frame_va;
    waiting_state_step(&step);
    g_esp = entry;
    guest_return(4);
}
void containers_glue_waiting_states_step_at_once(void)
{
    const uint32_t entry = g_esp;
    const StateStep step = { g_ecx, guest_arg(0), entry - k_state_talk_74530.frame, &k_state_talk_74530 };
    g_esp = step.frame_va;
    waiting_states_step_at_once(&step);
    g_esp = entry;
    guest_return(4);
}
int containers_writes_waiting_state_step(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x00080A40, 0x00080BF0, 0x00080AE0, 0x00080C90, 0x00080D90: the character's values for a pair of names (a
 * lower and an upper part, it seems), looked up in the record of what he holds (0x000809D0). True when
 * either is not 0. Each name has two forms: one for when he holds a gun, and one for when he does not. */
#define RECORD_VALUE_VA        0x000809D0u   /* thiscall (name, itself when there is none) -> value */
#define NAME_APPEND_CRC_VA     0x000D54A0u   /* fastcall (text, the crc so far) */
#define TEXT_GUN_LOWER_VA      0x0022D2E4u   /* "_gun_lower" */
#define TEXT_NOGUN_LOWER_VA    0x0022D2D4u   /* "_nogun_lower" */
#define TEXT_GUN_UPPER_VA      0x0022D2C8u   /* "_gun_upper" */
#define TEXT_NOGUN_UPPER_VA    0x0022D2B8u   /* "_nogun_upper" */
#define TEXT_UPPER_VA          0x0022D2F8u   /* "_upper" */
#define TEXT_LOWER_VA          0x0022D2F0u   /* "_lower" */
enum { NAME_NO_GUN = 0, NAME_GUN = 1 };
typedef struct { uint32_t lower[2], upper[2]; } PartNames;               /* by NAME_NO_GUN, NAME_GUN */
static const PartNames k_part_names_80a40 = { { 0xB7F3519Du, 0xBAE9652Bu }, { 0x2BB2334Du, 0x26A807FBu } };
static const PartNames k_part_names_80bf0 = { { 0x1DCF1FF1u, 0x982D01C8u }, { 0x818E7D21u, 0x046C6318u } };
static const PartNames k_part_names_80ae0 = { { 0xDB9CD51Du, 0xC2ADD53Au }, { 0x47DDB7CDu, 0x5EECB7EAu } };
static const PartNames k_part_names_80c90 = { { 0x00E4A737u, 0x324B2255u }, { 0x9CA5C5E7u, 0xAE0A4085u } };
typedef struct {
    uint8_t  unknown_0x000[0x138];
    uint32_t held;               /* +0x138  HeldByCharacter * */
    uint8_t  unknown_0x13C[0x1C0];
    uint32_t field_0x2FC;        /* not 0: his gun does not count */
    uint8_t  unknown_0x300[0x5C];
    uint32_t base_name;          /* +0x35C  a crc, or 0 */
} NamedCharacter;
_Static_assert(offsetof(NamedCharacter, held) == offsetof(LookupOwner, holder), "NamedCharacter layout");
_Static_assert(offsetof(NamedCharacter, field_0x2FC) == 0x2FC, "NamedCharacter layout");
_Static_assert(offsetof(NamedCharacter, base_name) == 0x35C, "NamedCharacter layout");
typedef struct {
    uint8_t  unknown_0x00[0x4C];
    uint32_t gun;                /* +0x4C */
    uint8_t  unknown_0x50[8];
    uint32_t thing;              /* +0x58 */
} HeldByCharacter;
_Static_assert(offsetof(HeldByCharacter, gun) == 0x4C, "HeldByCharacter layout");
_Static_assert(offsetof(HeldByCharacter, thing) == offsetof(LookupHolder, record), "HeldByCharacter layout");
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t field_0x2C; } HeldGun;                /* +0x2C  not 0: it counts */
_Static_assert(offsetof(HeldGun, field_0x2C) == 0x2C, "HeldGun layout");
typedef struct { uint8_t unknown_0x00[0x7C]; uint32_t base_name; } HeldThingVtable;         /* +0x7C () -> a crc or 0 */
_Static_assert(offsetof(HeldThingVtable, base_name) == 0x7C, "HeldThingVtable layout");

static int character_name_form(uint32_t self)
{
    const NamedCharacter *character = GUEST(const NamedCharacter, self);
    const uint32_t gun = GUEST(const HeldByCharacter, character->held)->gun;
    if (character->field_0x2FC || !gun)
        return NAME_NO_GUN;
    return GUEST(const HeldGun, gun)->field_0x2C ? NAME_GUN : NAME_NO_GUN;
}

static uint32_t record_value_of(uint32_t self, uint32_t name, bool or_itself)
{
    const uint32_t arguments[2] = { name, or_itself ? 1u : 0u };
    return guest_thiscall(RECORD_VALUE_VA, self, 2, arguments);
}

/* the gun is looked at again before the second */
static bool part_values_of(uint32_t self, const PartNames *names, bool or_itself, uint32_t *lower, uint32_t *upper)
{
    *lower = record_value_of(self, names->lower[character_name_form(self)], or_itself);
    const uint32_t second = record_value_of(self, names->upper[character_name_form(self)], or_itself);
    *upper = second;
    return *lower != 0 || second != 0;
}

static uint32_t name_append_crc(uint32_t text_va, uint32_t base)
{
    return guest_call(NAME_APPEND_CRC_VA, text_va, base, 0, NULL);
}

static bool part_values_80ae0(uint32_t self, uint32_t *lower, uint32_t *upper)
{
    const uint32_t thing = GUEST(const HeldByCharacter, GUEST(const NamedCharacter, self)->held)->thing;
    const uint32_t base = thing ? guest_thiscall(GUEST(const HeldThingVtable, GUEST_U32(thing))->base_name, thing, 0, NULL) : 0;
    PartNames names = k_part_names_80ae0;
    if (base) {
        names.lower[NAME_GUN] = name_append_crc(TEXT_GUN_LOWER_VA, base);
        names.lower[NAME_NO_GUN] = name_append_crc(TEXT_NOGUN_LOWER_VA, base);
        names.upper[NAME_GUN] = name_append_crc(TEXT_GUN_UPPER_VA, base);
        names.upper[NAME_NO_GUN] = name_append_crc(TEXT_NOGUN_UPPER_VA, base);
    }
    return part_values_of(self, &names, true, lower, upper);
}

static bool part_values_80c90(uint32_t self, uint32_t *lower, uint32_t *upper)
{
    const uint32_t base = GUEST(const NamedCharacter, self)->base_name;
    PartNames names = k_part_names_80c90;
    if (base) {
        names.lower[NAME_GUN] = name_append_crc(TEXT_GUN_LOWER_VA, base);
        names.lower[NAME_NO_GUN] = name_append_crc(TEXT_NOGUN_LOWER_VA, base);
        names.upper[NAME_GUN] = name_append_crc(TEXT_GUN_UPPER_VA, base);
        names.upper[NAME_NO_GUN] = name_append_crc(TEXT_NOGUN_UPPER_VA, base);
    }
    return part_values_of(self, &names, true, lower, upper);
}

/* All four: thiscall, two arguments (where the lower and the upper value go), ret 8; eax = 0 or 1. Two
 * saved registers in the first two; two words of locals and four in the third; one and four in the last. */
void containers_glue_part_values_80a40(void)
{
    const uint32_t entry = g_esp, lower = guest_arg(0), upper = guest_arg(1);
    g_esp = entry - 8u;
    g_eax = part_values_of(g_ecx, &k_part_names_80a40, false, GUEST(uint32_t, lower), GUEST(uint32_t, upper));
    g_esp = entry;
    guest_return(8);
}
void containers_glue_part_values_80bf0(void)
{
    const uint32_t entry = g_esp, lower = guest_arg(0), upper = guest_arg(1);
    g_esp = entry - 8u;
    g_eax = part_values_of(g_ecx, &k_part_names_80bf0, false, GUEST(uint32_t, lower), GUEST(uint32_t, upper));
    g_esp = entry;
    guest_return(8);
}
/* it asks the thing held for its name, a method of many classes: objects_writes_decline */
void containers_glue_part_values_80ae0(void)
{
    const uint32_t entry = g_esp, lower = guest_arg(0), upper = guest_arg(1);
    g_esp = entry - 24u;
    g_eax = part_values_80ae0(g_ecx, GUEST(uint32_t, lower), GUEST(uint32_t, upper));
    g_esp = entry;
    guest_return(8);
}
void containers_glue_part_values_80c90(void)
{
    const uint32_t entry = g_esp, lower = guest_arg(0), upper = guest_arg(1);
    g_esp = entry - 20u;
    g_eax = part_values_80c90(g_ecx, GUEST(uint32_t, lower), GUEST(uint32_t, upper));
    g_esp = entry;
    guest_return(8);
}

/* the two values; the look-ups write nothing (0x00080A40, 0x00080BF0, 0x00080C90 and 0x00080D90) */
int containers_writes_part_values(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(0), (uint32_t)sizeof(uint32_t));
    return add_write_range(out, max, n, guest_arg(1), (uint32_t)sizeof(uint32_t));
}

/* The last takes its names from a thing's record, the upper one first. */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t record; } ThingWithRecord;            /* +0x10 */
_Static_assert(offsetof(ThingWithRecord, record) == 0x10, "ThingWithRecord layout");
typedef struct { uint8_t unknown_0x000[0x1D0]; uint32_t base_name; } ThingNameRecord;       /* +0x1D0 */
_Static_assert(offsetof(ThingNameRecord, base_name) == 0x1D0, "ThingNameRecord layout");

static bool part_values_of_thing(uint32_t self, uint32_t *lower, uint32_t *upper, uint32_t thing)
{
    if (!thing)
        return false;
    const uint32_t base = GUEST(const ThingNameRecord, GUEST(const ThingWithRecord, thing)->record)->base_name;
    const uint32_t upper_name = name_append_crc(TEXT_UPPER_VA, base), lower_name = name_append_crc(TEXT_LOWER_VA, base);
    *upper = record_value_of(self, upper_name, true);
    const uint32_t second = record_value_of(self, lower_name, true);
    *lower = second;
    return second != 0 || *upper != 0;
}

/* thiscall, three arguments (as above, and the thing), ret 12, three saved registers; al is all a caller reads */
void containers_glue_part_values_of_thing(void)
{
    const uint32_t entry = g_esp, lower = guest_arg(0), upper = guest_arg(1), thing = guest_arg(2);
    g_esp = entry - 12u;
    const bool any = part_values_of_thing(g_ecx, GUEST(uint32_t, lower), GUEST(uint32_t, upper), thing);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (any ? 1u : 0u);
    guest_return(12);
}

/* 0x00080E10: a byte of the entry that the record of what the character holds has in the world object's
 * list (the search of 0x000809D0), or 0. */
static uint8_t held_record_byte_0x10(const LookupOwner *self)
{
    const uint32_t record = GUEST(const LookupHolder, self->holder)->record;
    if (!record)
        return 0;
    const RecordTableList *list = GUEST(const RecordTableList, GUEST(const LookupWorld, self->world)->table_list);
    for (int32_t i = 0; i < list->count; i++)
        if (list->entry[i].record_id == GUEST(const LookupRecord, record)->id)
            return list->entry[i].unknown_0x10[0];
    return 0;
}

/* thiscall, plain ret; al (its caller reads no more). Writes nothing: small_writes_none. */
void containers_glue_held_record_byte_0x10(void)
{
    g_eax = (g_eax & ~0xFFu) | held_record_byte_0x10(GUEST(const LookupOwner, g_ecx));
    guest_return(0);
}


/* 0x00116030: take down the two tables of counted records (record_acquire_a and _b, hashtable.c; opened by
 * record_tables_open, memory.c): let go of every record once, which deletes those nobody else uses, and then
 * free the table. */
#define RECORD_TABLES_VA       0x002867B0u   /* two addresses of FunctionTable: the value is the record */
#define TABLE_TAKE_DOWN_VA     0x000FC870u   /* thiscall (): free every slot in use, then both blocks */
typedef struct { uint32_t vtable; uint16_t unknown_0x04, use_count; } CountedObject;           /* +0x06 */
typedef struct { uint32_t destroy; } CountedObjectVtable;                                      /* +0x00  (1: free it) */
_Static_assert(offsetof(CountedObject, use_count) == 6, "CountedObject layout");

static void counted_object_drop(uint32_t object)
{
    static const uint32_t with_memory = 1;
    CountedObject *o = GUEST(CountedObject, object);
    o->use_count--;
    if (o->use_count == 0)
        guest_thiscall(GUEST(const CountedObjectVtable, o->vtable)->destroy, object, 1, &with_memory);
}

/* The table's address is read again after every record: deleting one runs other code. */
static void table_records_drop(const uint32_t *table_place)
{
    const FunctionTable *table = GUEST(const FunctionTable, *table_place);
    for (uint32_t slot = 0; (int32_t)slot < (int32_t)((uint32_t)table->mask + 1u); slot++)
        if (function_slot_used(table, slot)) {
            counted_object_drop(GUEST(const KeyValue, table->records)[slot].value);
            table = GUEST(const FunctionTable, *table_place);
        }
}

static void table_slots_free(uint32_t table_va)
{
    const FunctionTable *table = GUEST(const FunctionTable, table_va);
    for (uint32_t slot = 0; (int32_t)slot <= table->mask; slot++)
        if (function_slot_used(table, slot))
            guest_thiscall(SLOT_RELEASE_VA, table_va, 1, &slot);
}

/* what 0x000FC870 does, which the original has written out for the second table */
static void table_take_down(uint32_t table_va)
{
    const FunctionTable *table = GUEST(const FunctionTable, table_va);
    table_slots_free(table_va);
    guest_call(TABLE_FREE_VA, 0, 0, 1, &table->records);
    guest_call(TABLE_FREE_VA, 0, 0, 1, &table->states);
}

static void record_tables_close(uint32_t *tables)
{
    for (int i = 0; i < 2; i++) {
        table_records_drop(&tables[i]);
        table_slots_free(tables[i]);
        const uint32_t table_va = tables[i];
        if (table_va) {
            if (i == 0)
                guest_thiscall(TABLE_TAKE_DOWN_VA, table_va, 0, NULL);
            else
                table_take_down(table_va);
            guest_call(TABLE_FREE_VA, 0, 0, 1, &table_va);
        }
        tables[i] = 0;
    }
}

/* no arguments, plain ret, three saved registers; its caller reads no result. (The original leaves the first
 * call's argument on the stack for the second table's three frees.) The records' destructors:
 * objects_writes_decline. */
void containers_glue_record_tables_close(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    record_tables_close(GUEST(uint32_t, RECORD_TABLES_VA));
    g_esp = entry;
    guest_return(0);
}

/* 0x00112C40: destroy the script library "cin" (vtable 0x0023611C, [0x00286784]; 0x00112D80 makes it): delete
 * everything on its list, and close the list up, which is empty by then. */
#define CIN_LIBRARY_VTABLE     0x0023611Cu
#define CIN_LIBRARY_GLOBAL_VA  0x00286784u
#define LINKED_ITEMS_DELETE_VA 0x00112B90u   /* thiscall (first, end) */
#define LINKED_NODES_ERASE_VA  0x000FACE0u   /* thiscall (place out, first, end): node_list_erase */
typedef struct {
    uint32_t vtable;
    uint32_t lua;                /* +0x04 */
    uint32_t first;              /* +0x08  the list's head, which ends the walk: next, previous, ... */
    uint8_t  unknown_0x0C[0x10];
} CinLibrary;
_Static_assert(offsetof(CinLibrary, first) == 0x08, "CinLibrary layout");

static void cin_library_destroy(uint32_t self, uint32_t place_out)
{
    CinLibrary *library = GUEST(CinLibrary, self);
    const uint32_t list_va = self + (uint32_t)offsetof(CinLibrary, first);
    library->vtable = CIN_LIBRARY_VTABLE;
    const uint32_t items[2] = { library->first, list_va };
    guest_thiscall(LINKED_ITEMS_DELETE_VA, list_va, 2, items);
    GUEST_U32(CIN_LIBRARY_GLOBAL_VA) = 0;
    const uint32_t nodes[3] = { place_out, library->first, list_va };
    guest_thiscall(LINKED_NODES_ERASE_VA, list_va, 3, nodes);
}

/* thiscall, plain ret; a local, which takes the place the closing up ends at, and one saved register; its
 * caller (0x0005C8F0) reads no result. The items' destructors: objects_writes_decline. */
void containers_glue_cin_library_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    cin_library_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x0011B900: destroy an effect group (vtable 0x002369D4): delete every effect on its list (+0xC4), empty the
 * list, and free the list's block unless it is borrowed. */
#define EFFECT_GROUP_VTABLE    0x002369D4u
#define LISTED_OBJECTS_DELETE_VA 0x0011B640u /* thiscall (first, end): deletes them and closes the gap */
#define FLAGGED_LIST_ERASE_VA  0x00111BD0u   /* thiscall (first, end): dword_array_erase_a */
typedef struct {
    uint8_t  is_borrowed;        /* +0x00  the block is not the list's own */
    uint8_t  unknown_0x01[3];
    uint32_t count, capacity;
    uint32_t block;              /* +0x0C  words */
} FlaggedWordList;
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0xC0]; FlaggedWordList effects; } EffectGroupObject;     /* +0xC4 */
_Static_assert(offsetof(FlaggedWordList, block) == 0x0C, "FlaggedWordList layout");
_Static_assert(offsetof(EffectGroupObject, effects) == 0xC4, "EffectGroupObject layout");

static void flagged_list_all_to(uint32_t function_va, uint32_t list_va)
{
    const FlaggedWordList *list = GUEST(const FlaggedWordList, list_va);
    const uint32_t all[2] = { list->block, list->block + list->count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(function_va, list_va, 2, all);
}

static void effect_group_destroy(uint32_t self)
{
    EffectGroupObject *group = GUEST(EffectGroupObject, self);
    const uint32_t list_va = self + (uint32_t)offsetof(EffectGroupObject, effects);
    group->vtable = EFFECT_GROUP_VTABLE;
    flagged_list_all_to(LISTED_OBJECTS_DELETE_VA, list_va);
    flagged_list_all_to(FLAGGED_LIST_ERASE_VA, list_va);
    if (!group->effects.is_borrowed)
        guest_call(TABLE_FREE_VA, 0, 0, 1, &group->effects.block);
}

/* thiscall, plain ret, one saved register; neither caller (0x00117760, 0x0011B960) reads a result. The
 * effects' destructors: objects_writes_decline. */
void containers_glue_effect_group_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    effect_group_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0011A230: construct the listener with the vtable 0x00236910 ([0x002867EC], and the effect manager's
 * +0x58): two empty tables, five zeros and a 3.0, then add it to the world's object list. */
#define VTABLE_236910          0x00236910u
#define EMPTY_KEY_TABLE8_VA    0x000954F0u   /* thiscall (keys): key_table8_construct */
#define WORLD_LISTENER_ADD_VA  0x0009E310u   /* thiscall (listener): list_add_unique */
enum { LISTENER_236910_KEYS = 32 };
typedef struct {
    SlotObject base;             /* +0x00 */
    uint32_t   zero_0x10;
    SlotTable  tables[2];        /* +0x14 */
    uint32_t   zero_0x34[4];
    float      unknown_0x44;     /* +0x44  3.0 */
} Listener236910;
_Static_assert(offsetof(Listener236910, tables) == 0x14, "Listener236910 layout");
_Static_assert(offsetof(Listener236910, unknown_0x44) == 0x44, "Listener236910 layout");

static void construct_236910(Listener236910 *o, uint32_t self)
{
    static const uint32_t keys = LISTENER_236910_KEYS;
    guest_thiscall(SLOT_OBJECT_CONSTRUCT_VA, self, 0, NULL);
    o->base.vtable = VTABLE_236910;
    for (uint32_t i = 0; i < 2; i++)
        guest_thiscall(EMPTY_KEY_TABLE8_VA, self + (uint32_t)offsetof(Listener236910, tables) + i * (uint32_t)sizeof(SlotTable), 1, &keys);
    o->zero_0x10 = 0;
    memset(o->zero_0x34, 0, sizeof o->zero_0x34);
    o->unknown_0x44 = 3.0f;
    guest_thiscall(WORLD_LISTENER_ADD_VA, world_object_list() - LIST_OFFSET, 1, &self);
}

/* thiscall, plain ret, one saved register; eax = this */
void containers_glue_construct_236910(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    construct_236910(GUEST(Listener236910, self), self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);

/* the object and its slot (-1 when the slot pool has to grow), the two tables' blocks (-1 when one is
 * refused), and the list with the node it takes and its old last node */
int containers_writes_construct_236910(GuestRange *out, int max)
{
    const uint32_t entries = LISTENER_236910_KEYS * (uint32_t)sizeof(KeyValue), states = LISTENER_236910_KEYS * (uint32_t)sizeof(uint32_t);
    const uint32_t bytes[4] = { entries, states, entries, states };
    const uint32_t list_va = world_object_list();
    const ValueList *list = GUEST(const ValueList, list_va);
    uint32_t made[4];
    int n = slot_object_construct_ranges(out, max, g_ecx, sizeof(Listener236910));
    n = add_write_range(out, max, n, list_va, sizeof(ValueList));
    if (list->free_list)
        n = add_write_range(out, max, n, list->free_list, sizeof(ListNode));
    n = add_write_range(out, max, n, list->sentinel.prev, sizeof(uint32_t));
    n = memory_alloc_run_writes(out, max, n, bytes, 4, made);
    return made[0] && made[1] && made[2] && made[3] ? n : -1;
}

/* 0x00110B20: take a node out of a sorted tree and delete it; the one that came after it goes to *out. The
 * tree's two ends are nodes of their own inside it, hung under its lowest and its highest node so that a walk
 * from either stops there; they are unhooked while the node is taken out and hooked on again after. */
#define HOOKED_TREE_REMOVE_VA 0x00110820u    /* thiscall (node): unlinks it, counts it off and frees it */
typedef struct { uint32_t left, right, parent; } HookedNode;
typedef struct {
    uint32_t   root;             /* +0x00  HookedNode *, 0 when the tree is empty */
    HookedNode before_first;     /* +0x04  parent: the lowest node */
    uint8_t    unknown_0x10[8];
    HookedNode after_last;       /* +0x18  parent: the highest node */
    uint8_t    unknown_0x24[8];
    uint32_t   count;            /* +0x2C */
} HookedTree;
_Static_assert(offsetof(HookedTree, before_first) == 0x04, "HookedTree layout");
_Static_assert(offsetof(HookedTree, after_last) == 0x18, "HookedTree layout");
_Static_assert(offsetof(HookedTree, count) == 0x2C, "HookedTree layout");

static uint32_t hooked_lowest(uint32_t node)
{
    while (GUEST(const HookedNode, node)->left)
        node = GUEST(const HookedNode, node)->left;
    return node;
}

static uint32_t hooked_highest(uint32_t node)
{
    while (GUEST(const HookedNode, node)->right)
        node = GUEST(const HookedNode, node)->right;
    return node;
}

static uint32_t hooked_next(uint32_t node)
{
    const uint32_t right = GUEST(const HookedNode, node)->right;
    if (right)
        return hooked_lowest(right);
    uint32_t parent = GUEST(const HookedNode, node)->parent;
    while (GUEST(const HookedNode, parent)->right == node) {
        node = parent;
        parent = GUEST(const HookedNode, node)->parent;
    }
    return parent;
}

static void hooked_ends_off(HookedTree *tree)
{
    if (!tree->root)
        return;
    GUEST(HookedNode, tree->before_first.parent)->left = 0;
    const uint32_t highest = tree->after_last.parent;
    tree->before_first.parent = 0;
    GUEST(HookedNode, highest)->right = 0;
    tree->after_last.parent = 0;
}

static void hooked_ends_on(HookedTree *tree, uint32_t self)
{
    if (!tree->root)
        return;
    const uint32_t lowest = hooked_lowest(tree->root);
    GUEST(HookedNode, lowest)->left = self + (uint32_t)offsetof(HookedTree, before_first);
    tree->before_first.parent = lowest;
    const uint32_t highest = hooked_highest(tree->root);
    GUEST(HookedNode, highest)->right = self + (uint32_t)offsetof(HookedTree, after_last);
    tree->after_last.parent = highest;
}

static void hooked_tree_erase(uint32_t self, uint32_t out, uint32_t node)
{
    HookedTree *tree = GUEST(HookedTree, self);
    const uint32_t next = hooked_next(node);
    hooked_ends_off(tree);
    guest_thiscall(HOOKED_TREE_REMOVE_VA, self, 1, &node);
    hooked_ends_on(tree, self);
    GUEST_U32(out) = next;
}

/* thiscall (place out, node); ret 8; two saved registers; eax = the place out */
void containers_glue_hooked_tree_erase(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), node = guest_arg(1);
    g_esp = entry - 8u;
    hooked_tree_erase(g_ecx, out, node);
    g_esp = entry;
    g_eax = out;
    guest_return(8);
}

static int hooked_node_range(GuestRange *out, int max, int n, uint32_t node)
{
    return node ? add_write_range(out, max, n, node, sizeof(HookedNode)) : n;
}

/* The place out, the tree, and the links of: the node, its parent and children; the ends as they are, and
 * the neighbours that may become the ends; the node that takes its place when it has two children (the next
 * one), with that one's parent and right child. Then the free. When the right child is the one that takes the
 * place and has no right child itself, 0x00110820 also stores in the parent word of address 0 (kept). */
int containers_writes_hooked_tree_erase(GuestRange *out, int max)
{
    const HookedTree *tree = GUEST(const HookedTree, g_ecx);
    const uint32_t node = guest_arg(1);
    const uint32_t first = tree->before_first.parent, last = tree->after_last.parent;
    const HookedNode *links = GUEST(const HookedNode, node);
    const uint32_t left = node == first ? 0 : links->left, right = node == last ? 0 : links->right;
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx, sizeof(HookedTree));
    const uint32_t parent = node == tree->root ? 0 : links->parent;                  /* not written for the root */
    const uint32_t touched[6] = { node, parent, left, right, first, last };
    for (int i = 0; i < 6; i++)
        n = hooked_node_range(out, max, n, touched[i]);
    if (left)
        n = hooked_node_range(out, max, n, hooked_highest(left));
    if (right) {
        const uint32_t next = hooked_lowest(right);
        const uint32_t child = next == last ? 0 : GUEST(const HookedNode, next)->right;
        n = hooked_node_range(out, max, n, next);
        n = hooked_node_range(out, max, n, GUEST(const HookedNode, next)->parent);
        n = hooked_node_range(out, max, n, child);
        if (left && next == right && !child)
            n = add_write_range(out, max, n, (uint32_t)offsetof(HookedNode, parent), sizeof(uint32_t));
    }
    return n < 0 ? -1 : memory_free_writes(out, max, n, node);
}


/* ---- what the traffic tells the scripts ([0x0025AB58], a LuaReferenceOwner) ----
 * Lua functions the scripts gave, kept as references: one for everything, and three with a table each, which may
 * hold another for an object by its placement. The Lua state is the world's; all are its thiscall methods. */
#define LUA_PUSH_REFERENCE_VA  0x001391E0u   /* (reference) */
#define LUA_PUSH_STRING_VA     0x00139130u   /* (string) */
#define LUA_PUSH_INTEGER_VA     0x00139100u   /* (integer) */
#define LUA_PUSH_NOTHING_VA    0x001390F0u   /* () */
#define LUA_PUSH_PLACEMENT_VA  0x00139140u   /* (placement): nil for 0 */
#define LUA_CALL_VA            0x00139210u   /* (arguments, results) */
#define LUA_KEEP_VALUE_VA      0x00139530u   /* (index) -> reference */
#define LUA_REGISTER_LIST_VA   0x001393B0u   /* (table's name, entries, count) */
#define REFERENCE_FIND_VA      0x0010E290u   /* thiscall on a table (entry ** out, &key): hash_find */
#define REFERENCE_NOT_FOUND    0xA00FA00Fu
enum { EVENT_ARGUMENTS = 3, EVENT_ONE = 0, EVENT_TWO = 1 };
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t placement; } EventSubject;          /* +0x24 */

static uint32_t event_lua(void) { return GUEST(const LuaWorld, world_va())->lua; }

static void event_push(uint32_t lua, uint32_t push_va, uint32_t value) { guest_thiscall(push_va, lua, 1, &value); }

static void event_call(uint32_t lua)
{
    const uint32_t args[2] = { EVENT_ARGUMENTS, 0 };
    guest_thiscall(LUA_CALL_VA, lua, 2, args);
}

/* 0x00030390: call the function for everything, if there is one, with two strings and an object (nil for none) */
static void event_tell(const LuaReferenceOwner *owner, uint32_t first, uint32_t second, uint32_t subject)
{
    const uint32_t lua = event_lua(), reference = owner->unknown_0x00;
    if ((int32_t)reference < 0)
        return;
    event_push(lua, LUA_PUSH_REFERENCE_VA, reference);
    event_push(lua, LUA_PUSH_STRING_VA, first);
    event_push(lua, LUA_PUSH_STRING_VA, second);
    if (subject)
        event_push(lua, LUA_PUSH_PLACEMENT_VA, GUEST(const EventSubject, subject)->placement);
    else
        guest_thiscall(LUA_PUSH_NOTHING_VA, lua, 0, NULL);
    event_call(lua);
}

/* 0x00030400: keep the function at a place on the script's stack as the one for everything; the old one is let go. */
static void event_keep_function(LuaReferenceOwner *owner, uint32_t index)
{
    const uint32_t lua = event_lua(), before = owner->unknown_0x00;
    guest_thiscall(LUA_UNREF_CHECKED_VA, lua, 1, &before);
    owner->unknown_0x00 = guest_thiscall(LUA_KEEP_VALUE_VA, lua, 1, &index);
}

/* 0x00030450, 0x000304D0: call the function of one of the tables for an object, or the one beside the table, with a
 * string, a value (a number for the first table, a string for the second) and the object. */
static void event_tell_of(uint32_t owner_va, uint32_t which, uint32_t placement_va, uint32_t name, uint32_t push_va,
                          uint32_t value, uint32_t found_va)
{
    const LuaReferenceOwner *owner = GUEST(const LuaReferenceOwner, owner_va);
    const uint32_t lua = event_lua(), args[2] = { found_va, placement_va };
    const uint32_t table = owner_va + (uint32_t)offsetof(LuaReferenceOwner, table) + which * (uint32_t)sizeof(SlotTable);
    guest_thiscall(REFERENCE_FIND_VA, table, 2, args);
    const uint32_t entry = GUEST_U32(found_va);
    const uint32_t reference = entry == REFERENCE_NOT_FOUND ? owner->reference[which]
                                                            : GUEST(const LuaReferenceEntry, entry)->reference;
    if (reference == LUA_NO_REFERENCE)
        return;
    event_push(lua, LUA_PUSH_REFERENCE_VA, reference);
    event_push(lua, LUA_PUSH_STRING_VA, name);
    event_push(lua, push_va, value);
    event_push(lua, LUA_PUSH_PLACEMENT_VA, GUEST_U32(placement_va));
    event_call(lua);
}

/* The four: thiscall; no result. They run scripts: objects_writes_decline.
 * (string, string, object or 0), ret 0xC, one saved register */
void containers_glue_event_tell(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), second = guest_arg(1), subject = guest_arg(2);
    g_esp = entry - 4u;
    event_tell(GUEST(const LuaReferenceOwner, g_ecx), first, second, subject);
    g_esp = entry;
    guest_return(12);
}

/* (index), ret 4, two saved registers */
void containers_glue_event_keep_function(void)
{
    const uint32_t entry = g_esp, index = guest_arg(0);
    g_esp = entry - 8u;
    event_keep_function(GUEST(LuaReferenceOwner, g_ecx), index);
    g_esp = entry;
    guest_return(4);
}

/* both: (placement, string, value), ret 0xC; the entry found is a local, below it two saved registers; the
 * placement is looked for by the address of its argument slot */
static void glue_event_tell_of(uint32_t which, uint32_t push_va)
{
    const uint32_t entry = g_esp, name = guest_arg(1), value = guest_arg(2);
    g_esp = entry - 12u;
    event_tell_of(g_ecx, which, entry + 4u, name, push_va, value, entry - 4u);
    g_esp = entry;
    guest_return(12);
}

void containers_glue_event_tell_number(void) { glue_event_tell_of(EVENT_ONE, LUA_PUSH_INTEGER_VA); }
void containers_glue_event_tell_string(void) { glue_event_tell_of(EVENT_TWO, LUA_PUSH_STRING_VA); }

/* 0x00031330, 0x00049B60, 0x00052940: give the scripts the functions of "traffic" (Enable, SetEventFunc, ...),
 * "building" (IsBuilding, GetHealth, ...) and "playerCharacter" (GetHeading, GetMoveState, ...): a list of
 * {name, C function, the name's CRC} for each. */
#define TRAFFIC_FUNCTIONS_VA  0x00228598u
#define BUILDING_FUNCTIONS_VA 0x00229650u
#define PLAYER_FUNCTIONS_VA   0x00229D70u
enum { TRAFFIC_FUNCTIONS = 21, BUILDING_FUNCTIONS = 23, PLAYER_FUNCTIONS = 12 };

static void script_functions_register(uint32_t lua, uint32_t table_name, uint32_t entries_va, uint32_t count)
{
    const uint32_t args[3] = { table_name, entries_va, count };
    guest_thiscall(LUA_REGISTER_LIST_VA, lua, 3, args);
}

/* The first takes both in its arguments, ret 8, though it is called with an object in ecx; the others in ecx and
 * edx, plain ret. No result; Lua's tables grow: objects_writes_decline. */
void containers_glue_traffic_functions_register(void)
{
    const uint32_t lua = guest_arg(0), table_name = guest_arg(1);
    script_functions_register(lua, table_name, TRAFFIC_FUNCTIONS_VA, TRAFFIC_FUNCTIONS);
    guest_return(8);
}

void containers_glue_building_functions_register(void)
{
    script_functions_register(g_ecx, g_edx, BUILDING_FUNCTIONS_VA, BUILDING_FUNCTIONS);
    guest_return(0);
}

void containers_glue_player_functions_register(void)
{
    script_functions_register(g_ecx, g_edx, PLAYER_FUNCTIONS_VA, PLAYER_FUNCTIONS);
    guest_return(0);
}


/* 0x0009E1A0: element12_array_make_room for a vector whose elements are tagged values (0x00229C38 at +0, set when one is constructed) and whose head is
 * (count, capacity, data). Room for n = (end - pos) / 20 elements is made at pos, the vector growing first when it has to (0x0009DD20). The last n
 * elements move to fresh slots, each with its tag; the rest move over elements that have one already; last the elements in the gap get theirs. Its
 * argument slots are its counters: `end` is left with how many moved to fresh slots, `pos` with 0, or tail - n when no element was moved
 * over another. With n > tail the first loop still runs n times and reads below pos (kept). */
#define TAGGED20_GROW_VA 0x0009DD20u         /* thiscall (more) */
#define TAGGED20_TAG     0x00229C38u
typedef struct { uint32_t tag, value[4]; } Tagged20;
_Static_assert(sizeof(Tagged20) == 20, "Tagged20 size");
typedef struct { int32_t count, capacity; uint32_t data; } Tagged20Vector;
_Static_assert(offsetof(Tagged20Vector, data) == 8, "Tagged20Vector layout");
typedef struct { int32_t gap, fresh, rest; } Tagged20Moves;

static Tagged20Moves tagged20_moves(const Tagged20Vector *v, uint32_t end, uint32_t pos)
{
    const int32_t size = (int32_t)sizeof(Tagged20);
    const int32_t gap = (int32_t)(end - pos) / size;
    const int32_t tail = (int32_t)((uint32_t)v->count * (uint32_t)size - pos + v->data) / size;
    const int32_t rest = tail > 0 ? tail - gap : 0;
    return (Tagged20Moves){ gap, tail > 0 ? tail - rest : 0, rest };
}

static void tagged20_make_room(uint32_t self, uint32_t *end_slot, uint32_t *pos_slot)
{
    Tagged20Vector *v = GUEST(Tagged20Vector, self);
    const Tagged20Moves m = tagged20_moves(v, *end_slot, *pos_slot);
    const uint32_t more = (uint32_t)m.gap;
    *end_slot = (uint32_t)m.fresh;
    *pos_slot = (uint32_t)(m.rest > 0 ? 0 : m.rest);
    guest_thiscall(TAGGED20_GROW_VA, self, 1, &more);

    int32_t i = v->count - 1;
    for (int32_t left = m.fresh; left > 0; left--, i--) {
        const uint32_t to = v->data + (uint32_t)(i + m.gap) * (uint32_t)sizeof(Tagged20);
        if (!to)                        /* placement construct: skips address 0 */
            continue;
        GUEST(Tagged20, to)->tag = TAGGED20_TAG;
        for (int k = 0; k < 4; k++)
            GUEST(Tagged20, to)->value[k] = GUEST(const Tagged20, v->data)[i].value[k];
    }
    for (int32_t left = m.rest; left > 0; left--, i--)
        for (int k = 0; k < 4; k++)
            GUEST(Tagged20, v->data)[i + m.gap].value[k] = GUEST(const Tagged20, v->data)[i].value[k];
    v->count += m.gap;
    for (int32_t left = m.fresh; left > 0; left--)
        GUEST(Tagged20, v->data)[++i].tag = TAGGED20_TAG;
}

/* thiscall (end, pos), ret 8, both argument slots written (above); two locals and four saved registers; its one caller reads no result */
void containers_glue_tagged20_make_room(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    tagged20_make_room(g_ecx, GUEST(uint32_t, entry + 4u), GUEST(uint32_t, entry + 8u));
    g_esp = entry;
    guest_return(8);
}

/* Growing frees and allocates: skipped then. Otherwise the count, the argument slots, and the elements from the lower of the gap and the last ones moved
 * to the new end. */
int containers_writes_tagged20_make_room(GuestRange *out, int max)
{
    const Tagged20Vector *v = GUEST(const Tagged20Vector, g_ecx);
    const Tagged20Moves m = tagged20_moves(v, guest_arg(0), guest_arg(1));
    const int32_t moved = (m.fresh > 0 ? m.fresh : 0) + (m.rest > 0 ? m.rest : 0);
    if (v->count + m.gap > v->capacity)
        return -1;
    int n = add_write_range(out, max, 0, g_ecx, sizeof v->count);
    n = add_write_range(out, max, n, g_esp + 4u, 2u * (uint32_t)sizeof(uint32_t));
    if (moved > 0) {
        const uint32_t size = (uint32_t)sizeof(Tagged20), first = v->data + (uint32_t)(v->count - moved) * size;
        n = add_write_range(out, max, n, first, (uint32_t)(moved + (m.gap > 0 ? m.gap : 0)) * size);
    }
    return n;
}


/* 0x00104880: make the game's pool of object slots (slot_pool_construct, above). */
#define GAME_SLOT_POOL_NAME_VA  0x0023577Cu
#define GAME_SLOT_POOL_MAKE_VA  0x000D88A0u      /* thiscall (name, slots, capacity) -> the pool */
#define GAME_SLOT_POOL_END_VA   0x000D8920u      /* thiscall () */
#define GAME_SLOT_POOL_ALLOC_VA 0x0006B6F0u      /* cdecl (bytes) */
#define GAME_SLOT_POOL_FREE_VA  0x0006B710u      /* cdecl (block) */
enum { GAME_SLOT_POOL_BYTES = 0x58, GAME_SLOT_POOL_SLOTS = 0x1000 };

static void game_slot_pool_make(void)
{
    static const uint32_t k_pool[3] = { GAME_SLOT_POOL_NAME_VA, GAME_SLOT_POOL_SLOTS, 0 };
    const uint32_t bytes = GAME_SLOT_POOL_BYTES;
    const uint32_t pool = guest_call(GAME_SLOT_POOL_ALLOC_VA, 0, 0, 1, &bytes);
    GUEST_U32(SLOT_POOL_VA) = pool ? guest_thiscall(GAME_SLOT_POOL_MAKE_VA, pool, 3, k_pool) : 0;
}

/* 0x00104980: and end it. */
static void game_slot_pool_delete(void)
{
    const uint32_t pool = GUEST_U32(SLOT_POOL_VA);
    if (pool) {
        guest_thiscall(GAME_SLOT_POOL_END_VA, pool, 0, NULL);
        guest_call(GAME_SLOT_POOL_FREE_VA, 0, 0, 1, &pool);
    }
    GUEST_U32(SLOT_POOL_VA) = 0;
}

/* both: no arguments; plain ret; no result */
void containers_glue_game_slot_pool_make(void)
{
    game_slot_pool_make();
    guest_return(0);
}

void containers_glue_game_slot_pool_delete(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    game_slot_pool_delete();
    g_esp = entry;
    guest_return(0);
}


/* 0x00110CF0: take the nodes first .. end (not included) out of a hooked tree, one after the other; where that
 * stopped, the end, goes to *out. The argument's slot follows along. */
#define HOOKED_TREE_ERASE_VA 0x00110B20u     /* thiscall (place out, node) -> the place */

static void hooked_tree_erase_range(uint32_t tree, uint32_t out, uint32_t first_slot, uint32_t end)
{
    uint32_t node = GUEST_U32(first_slot);
    while (node != end) {
        const uint32_t arguments[2] = { first_slot, node };
        node = GUEST_U32(guest_thiscall(HOOKED_TREE_ERASE_VA, tree, 2, arguments));
    }
    GUEST_U32(out) = node;
}

/* thiscall (place out, first, end); ret 12; two saved registers; eax = the place out. Any number of nodes and
 * frees: objects_writes_decline. */
void containers_glue_hooked_tree_erase_range(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), end = guest_arg(2);
    g_esp = entry - 8u;
    hooked_tree_erase_range(g_ecx, out, entry + 8u, end);
    g_esp = entry;
    g_eax = out;
    guest_return(12);
}

/* 0x0011A060: destroy the listener with the vtable 0x00236910: it leaves the world's list; the objects of its
 * second table are deleted, the first table's free places marked again; the requests still on its chain go,
 * each deleting what it holds; then both tables. */
#define WORLD_LISTENER_REMOVE_VA 0x0002FB70u /* thiscall (listener): list_remove */
#define TABLE_OBJECTS_DELETE_VA  0x00119AC0u /* thiscall (): counted_table_delete_objects */
#define TABLE_PLACE_RELEASE_VA   0x000909C0u /* thiscall (place): slot_table_release */
#define LISTENER_CHAIN_DELETE_VA 0x001197F0u /* thiscall (1): deletes the rest of a chain, then the link */
typedef struct { uint8_t unknown_0x00[8]; uint32_t delete_self; } ChainedObjectClass;      /* +0x08  (1) */
typedef struct { uint32_t next, object; } ListenerChainLink;

static void listener_free_places_release(uint32_t table_va)
{
    const SlotTable *table = GUEST(const SlotTable, table_va);
    for (uint32_t i = 0; (int32_t)i <= (int32_t)table->mask; i++)
        if (GUEST(const uint32_t, table->states)[i] == SLOT_IN_USE)
            guest_thiscall(TABLE_PLACE_RELEASE_VA, table_va, 1, &i);
}

static void listener_chain_delete(uint32_t *first)
{
    static const uint32_t k_free_too = 1;
    while (*first) {
        const uint32_t link_va = *first;
        ListenerChainLink *link = GUEST(ListenerChainLink, link_va);
        *first = link->next;
        const uint32_t object = link->object;
        link->next = 0;
        if (object)
            guest_thiscall(GUEST(const ChainedObjectClass, GUEST_U32(object))->delete_self, object, 1, &k_free_too);
        if (link->next)
            guest_thiscall(LISTENER_CHAIN_DELETE_VA, link->next, 1, &k_free_too);
        guest_thiscall(TABLE_FREE_VA, 0, 1, &link_va);
    }
}

static void destroy_236910(uint32_t self)
{
    Listener236910 *listener = GUEST(Listener236910, self);
    const uint32_t first = self + (uint32_t)offsetof(Listener236910, tables), second = first + (uint32_t)sizeof(SlotTable);
    listener->base.vtable = VTABLE_236910;
    guest_thiscall(WORLD_LISTENER_REMOVE_VA, world_object_list() - LIST_OFFSET, 1, &self);
    guest_thiscall(TABLE_OBJECTS_DELETE_VA, second, 0, NULL);
    listener_free_places_release(first);
    listener_chain_delete(&listener->zero_0x10);
    guest_thiscall(TABLE_TAKE_DOWN_VA, second, 0, NULL);
    guest_thiscall(TABLE_TAKE_DOWN_VA, first, 0, NULL);
}

/* thiscall; four saved registers; ends in a tail jump to the base class's destructor, plain ret; the caller, a
 * deleting destructor, reads no result: objects_writes_decline */
void containers_glue_destroy_236910(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 16u;
    destroy_236910(self);
    g_esp = entry;
    guest_thiscall(SLOT_OBJECT_DESTROY_VA, self, 0, NULL);
    guest_return(0);
}

/* 0x001198D0: the same listener gives an object that has none a body of its own: made for its instance, its
 * size added up, and told whose it is, its layer and that it is on. */
#define OBJECT_BODY_MAKE_VA     0x00108260u  /* thiscall on the instance (second): prop_body_make */
#define OBJECT_BODY_SET_VA      0x00119860u  /* thiscall on the object (body) */
#define OBJECT_BODY_LAYER       0x9805A0A6u
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t instance; uint8_t unknown_0x2C[0x94]; uint32_t body; } BodyLessObject;
typedef struct { uint8_t unknown_0x00[0xA0]; uint32_t size; } SizedBody;                   /* +0xA0 */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t sizes; } BodyListener;               /* +0x38 */
typedef struct {
    uint8_t  unknown_0x00[0x38];
    uint32_t set_owner;          /* +0x38  (owner, 1) */
    uint8_t  unknown_0x3C[0x10];
    uint32_t set_switch;         /* +0x4C  (1, 0) */
    uint8_t  unknown_0x50[0x18];
    uint32_t set_layer;          /* +0x68  (layer) */
} ObjectBodyClass;
_Static_assert(offsetof(BodyLessObject, body) == 0xC0, "BodyLessObject layout");
_Static_assert(offsetof(SizedBody, size) == 0xA0, "SizedBody layout");
_Static_assert(offsetof(ObjectBodyClass, set_switch) == 0x4C, "ObjectBodyClass layout");
_Static_assert(offsetof(ObjectBodyClass, set_layer) == 0x68, "ObjectBodyClass layout");

static void listener_give_body(uint32_t listener, uint32_t object_va, uint32_t second)
{
    static const uint32_t k_layer = OBJECT_BODY_LAYER, k_on[2] = { 1, 0 };
    const BodyLessObject *object = GUEST(const BodyLessObject, object_va);
    if (object->body)
        return;
    const uint32_t body = guest_thiscall(OBJECT_BODY_MAKE_VA, object->instance, 1, &second), owner[2] = { listener, 1 };
    if (!body)
        return;
    GUEST(BodyListener, listener)->sizes += GUEST(const SizedBody, body)->size;
    guest_thiscall(OBJECT_BODY_SET_VA, object_va, 1, &body);
    guest_thiscall(GUEST(const ObjectBodyClass, GUEST_U32(body))->set_owner, body, 2, owner);
    guest_thiscall(GUEST(const ObjectBodyClass, GUEST_U32(body))->set_layer, body, 1, &k_layer);
    guest_thiscall(GUEST(const ObjectBodyClass, GUEST_U32(body))->set_switch, body, 2, k_on);
}

/* thiscall (object, second); ret 8; three saved registers; its caller (0x00119E00) reads no result. A body is
 * made: objects_writes_decline. */
void containers_glue_listener_give_body(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0), second = guest_arg(1);
    g_esp = entry - 12u;
    listener_give_body(g_ecx, object, second);
    g_esp = entry;
    guest_return(8);
}
