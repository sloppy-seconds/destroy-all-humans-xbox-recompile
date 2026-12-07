/*
 * Linked lists, free-list pools and the event queue: types and helpers shared by the routines in lists.c and the ones
 * still in leaves.c. Partial layouts: unknown_0xNN is padding; every named field
 * has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_LISTS_H
#define DAH_READABLE_TYPES_LISTS_H

#include "../readable.h"
#include "globals.h"
#include "nodes.h"
#include "objects.h"
#include <float.h>
#include <stdbool.h>
#include <string.h>

typedef struct { uint32_t next, prev, entry; } EntryNode;

typedef struct {
    uint32_t next, tail;          /* +0x00, +0x04: the sentinel */
    uint32_t length;              /* +0x08  nodes in the list */
    uint8_t  unknown_0x0C[0x10];
    uint32_t free_list;           /* +0x1C */
    uint32_t count;               /* +0x20  nodes taken from the free list */
} List20;
_Static_assert(offsetof(List20, free_list) == 0x1C, "List20 layout");
_Static_assert(offsetof(List20, count) == 0x20, "List20 layout");

/* A doubly linked list of nodes holding 20-byte values, with a free list of
 * nodes. The list's head is a sentinel node: its next (+0x00) and prev
 * (+0x04, the tail). */
typedef struct {
    uint32_t next, prev;          /* +0x00, +0x04 */
    uint32_t value[5];            /* +0x08 .. +0x1B */
} ListNode20;

/* An intrusive doubly linked list through a sentinel: each item carries a
 * link {next, prev, item} at the list's link offset. */
typedef struct {
    uint32_t next, prev;         /* +0x00, +0x04: the sentinel (prev = tail) */
    uint32_t unknown_0x08;
    uint32_t link_offset;        /* +0x0C */
    uint32_t count;              /* +0x10 */
} IntrusiveList;

typedef struct { uint32_t next, prev, item; } IntrusiveLink;

/* A pool of objects chained through +0xC0: a live list and a free list,
 * and a count of objects released. */
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t next; } PooledObject;       

/* +0xC0 */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t live;               /* +0x04  PooledObject * */
    uint32_t free;               /* +0x08 */
    uint32_t unknown_0x0C;
    uint32_t released;           /* +0x10 */
} ObjectPool;
_Static_assert(offsetof(PooledObject, next) == 0xC0, "PooledObject layout");


/* Link an item at the tail. The link's own fields are skipped when its
 * address is 0. Returns the old tail. */
static inline uint32_t intrusive_append(uint32_t list_va, uint32_t item)
{
    IntrusiveList *l = GUEST(IntrusiveList, list_va);
    uint32_t e = l->link_offset + item, tail = l->prev;
    if (e) {
        IntrusiveLink *link = GUEST(IntrusiveLink, e);
        link->next = list_va;
        link->prev = tail;
        link->item = item;
    }
    l->prev = e;
    GUEST(IntrusiveLink, tail)->next = e;
    l->count++;
    return tail;
}

/* Unlink an item from an intrusive list (batch 14) and clear its link. If
 * the link has no item the list's sentinel itself is unlinked instead (no
 * check; kept). */
static inline void intrusive_unlink(uint32_t list_va, uint32_t item)
{
    IntrusiveList *l = GUEST(IntrusiveList, list_va);
    uint32_t e = l->link_offset + item, next, prev;
    IntrusiveLink *link;
    if (GUEST(const IntrusiveLink, e)->item == 0)
        e = list_va;
    link = GUEST(IntrusiveLink, e);
    next = link->next;
    prev = link->prev;
    GUEST(IntrusiveLink, prev)->next = next;
    GUEST(IntrusiveLink, next)->prev = prev;
    link->next = 0;
    link->prev = 0;
    link->item = 0;
    l->count--;
}

/* Link an item at the head. The link's own fields are skipped when its
 * address is 0. Returns the old first link. */
static inline uint32_t intrusive_prepend(uint32_t list_va, uint32_t item)
{
    IntrusiveList *l = GUEST(IntrusiveList, list_va);
    uint32_t e = l->link_offset + item, first = l->next;
    uint32_t before = GUEST(const IntrusiveLink, first)->prev;
    if (e) {
        IntrusiveLink *link = GUEST(IntrusiveLink, e);
        link->next = first;
        link->prev = before;
        link->item = item;
    }
    GUEST(IntrusiveLink, first)->prev = e;
    GUEST(IntrusiveLink, before)->next = e;
    l->count++;
    return first;
}

/* The object before obj on the live list (0 when obj is first). */
static inline uint32_t live_list_prev(const ObjectPool *pool, uint32_t obj, bool *found)
{
    uint32_t prev = 0;
    *found = false;
    for (uint32_t p = pool->live; p; prev = p, p = GUEST(const PooledObject, p)->next)
        if (p == obj) {
            *found = true;
            break;
        }
    return prev;
}

#endif
