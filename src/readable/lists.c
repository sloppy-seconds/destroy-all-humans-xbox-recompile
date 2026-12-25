/*
 * Linked lists, free-list pools and the event queue.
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
#include "types/heap.h"
#include "types/resources.h"

/* 0x000FDB40: append a 20-byte value. The node comes off the free list
 * unchecked (an empty free list faults in the original too). Both counters
 * go up. Returns the node. */
static uint32_t list20_append(uint32_t list_va, const uint32_t *value)
{
    List20 *list = GUEST(List20, list_va);
    uint32_t tail = list->tail, node;
    ListNode20 *n;
    list->length++;
    node = list->free_list;
    list->free_list = GUEST(ListNode20, node)->next;
    n = GUEST(ListNode20, node);
    n->prev = tail;
    n->next = list_va;
    for (int i = 0; i < 5; i++)
        n->value[i] = value[i];
    list->tail = node;
    GUEST(ListNode20, tail)->next = node;   /* the old tail's (the sentinel's, if empty) */
    list->count++;
    return node;
}

void lists_glue_list20_append(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = list20_append(g_ecx, GUEST(uint32_t, guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

int lists_writes_list20_append(GuestRange *out, int max)
{
    uint32_t node = GUEST_U32(g_ecx + 0x1Cu);
    int n = add_write_range(out, max, 0, g_ecx, 0x24);
    n = add_write_range(out, max, n, node, sizeof(ListNode20));
    n = add_write_range(out, max, n, GUEST_U32(g_ecx + 4u), 4);
    return add_write_range(out, max, n, guest_arg(0), 4);
}

/* 0x000FDE20: add a 20-byte record (its address is in the caller's ecx) to the
 * global queue unless the queue is full (length == limit), and keep the highest
 * node count the queue has reached in the second global. */
#define QUEUE_VA      0x00285DC8u    /* holds the guest address of the queue */
#define QUEUE_PEAK_VA 0x00285DCCu
typedef struct { uint8_t unknown_0x00[8]; uint32_t length; uint32_t limit; } BoundedList;
_Static_assert(offsetof(BoundedList, limit) == 0x0C, "BoundedList layout");

static void queue_push_tracked(uint32_t record_va)
{
    uint32_t queue_va = GUEST_U32(QUEUE_VA);
    int32_t *peak = GUEST(int32_t, QUEUE_PEAK_VA);
    const BoundedList *q = GUEST(const BoundedList, queue_va);
    if (q->length == q->limit)
        return;
    list20_append(queue_va, GUEST(const uint32_t, record_va));
    queue_va = GUEST_U32(QUEUE_VA);
    if ((int32_t)GUEST(const List20, queue_va)->count > *peak)
        *peak = (int32_t)GUEST(const List20, queue_va)->count;
}

/* returns nothing: the record's address arrives in ecx and eax is scratch */
void lists_glue_queue_push_tracked(void)
{
    queue_push_tracked(g_ecx);
    guest_return(0);
}

int lists_writes_queue_push_tracked(GuestRange *out, int max)
{
    const List20 *q = GUEST(const List20, GUEST_U32(QUEUE_VA));
    int n = add_write_range(out, max, 0, GUEST_U32(QUEUE_VA), sizeof(List20));
    n = add_write_range(out, max, n, q->free_list, sizeof(ListNode20));
    n = add_write_range(out, max, n, q->tail, sizeof(uint32_t));
    return add_write_range(out, max, n, QUEUE_PEAK_VA, sizeof(uint32_t));
}


/* 0x000FDF40: queue a message of kind 11 on the same global queue as 0x000FDE20 (unless it
 * is full): the record is the owner, the kind, a flag word, the dword at +0x2C of the
 * source (0 when there is none) and a 0. The flag word is a local of the original of which
 * only the low byte is set (0): the three bytes above it are stack residue and are copied
 * into the record (kept). Returns the queue's length when it was full, otherwise the count
 * of nodes taken. */
#define QUEUE_MESSAGE_KIND 11u
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t field_0x2C; } MessageSource;
typedef struct { uint8_t flag; uint8_t unknown_0x01[3]; } FlagWord;
_Static_assert(offsetof(MessageSource, field_0x2C) == 0x2C, "MessageSource layout");

static uint32_t queue_push_message(uint32_t owner, uint32_t source_va, uint32_t flag_word_va)
{
    GUEST(FlagWord, flag_word_va)->flag = 0;
    uint32_t source_field = source_va ? GUEST(const MessageSource, source_va)->field_0x2C : 0;
    uint32_t queue_va = GUEST_U32(QUEUE_VA);
    int32_t *peak = GUEST(int32_t, QUEUE_PEAK_VA);
    const BoundedList *q = GUEST(const BoundedList, queue_va);

    if (q->length == q->limit)
        return q->length;
    uint32_t record[5] = { owner, QUEUE_MESSAGE_KIND, GUEST_U32(flag_word_va), source_field, 0 };
    list20_append(queue_va, record);
    queue_va = GUEST_U32(QUEUE_VA);
    if ((int32_t)GUEST(const List20, queue_va)->count > *peak)
        *peak = (int32_t)GUEST(const List20, queue_va)->count;
    return GUEST(const List20, queue_va)->count;
}

/* thiscall, (source); ret 4. The flag word is the original's local, 12 bytes below the
 * entry esp. */
void lists_glue_queue_push_message(void)
{
    uint32_t entry = g_esp;
    g_eax = queue_push_message(g_ecx, guest_arg(0), entry - 0xCu);
    guest_return(4);
}

int lists_writes_queue_push_message(GuestRange *out, int max)
{
    return lists_writes_queue_push_tracked(out, max);
}

/* 0x000FDEC0: change what an object is attached to (+0x5C), and say so on the global queue
 * while the object is announcing (+0x04): message 10 names the thing it leaves, message 9
 * the thing it joins (0x000FDE20 each). Nothing happens when it is the same thing. As in
 * 0x000FDF40, only the low byte of the message's flag word is set (kept). */
#define QUEUE_PUSH_TRACKED_VA 0x000FDE20u
enum { QUEUE_KIND_JOINED = 9, QUEUE_KIND_LEFT = 10 };

typedef struct { uint32_t subject, kind; FlagWord flag; uint32_t zero_0x0C, zero_0x10; } QueueMessage;
_Static_assert(sizeof(QueueMessage) == 0x14, "QueueMessage size");
typedef struct {
    uint32_t unknown_0x00;
    uint8_t  announcing;         /* +0x04 */
    uint8_t  unknown_0x05[0x57];
    uint32_t attached;           /* +0x5C */
} AttachedObject;
_Static_assert(offsetof(AttachedObject, announcing) == 0x04, "AttachedObject layout");
_Static_assert(offsetof(AttachedObject, attached) == 0x5C, "AttachedObject layout");

static void queue_attachment_message(uint32_t message_va, uint32_t subject, uint32_t kind)
{
    QueueMessage *m = GUEST(QueueMessage, message_va);
    m->subject = subject;
    m->kind = kind;
    m->flag.flag = 0;
    m->zero_0x0C = 0;
    m->zero_0x10 = 0;
    guest_thiscall(QUEUE_PUSH_TRACKED_VA, message_va, 0, NULL);
}

static void attached_object_change(AttachedObject *o, uint32_t to, uint32_t message_va)
{
    const uint32_t from = o->attached;
    if (from == to)
        return;
    if (from && o->announcing)
        queue_attachment_message(message_va, from, QUEUE_KIND_LEFT);
    o->attached = to;
    if (to && o->announcing)
        queue_attachment_message(message_va, to, QUEUE_KIND_JOINED);
}

/* thiscall, (new); ret 4; eax is residue and the callers ignore it. The message is the
 * original's local, 0x14 below the entry esp, under which it had pushed three registers. */
void lists_glue_attached_object_change(void)
{
    const uint32_t entry = g_esp, to = guest_arg(0);
    g_esp = entry - 0x20u;
    attached_object_change(GUEST(AttachedObject, g_ecx), to, entry - 0x14u);
    g_esp = entry;
    guest_return(4);
}

/* The field, and for each message queued: the free node it takes (the second message takes
 * the one after the first's), the queue, the old tail's link and the peak. A full queue
 * takes no node. */
int lists_writes_attached_object_change(GuestRange *out, int max)
{
    const AttachedObject *o = GUEST(const AttachedObject, g_ecx);
    const uint32_t to = guest_arg(0), queue_va = GUEST_U32(QUEUE_VA);
    const List20 *q = GUEST(const List20, queue_va);
    const uint32_t limit = GUEST(const BoundedList, queue_va)->limit;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(AttachedObject, attached), sizeof(uint32_t));
    uint32_t messages = (o->attached ? 1u : 0u) + (to ? 1u : 0u), node;

    if (o->attached == to || !o->announcing)
        return n;
    n = add_write_range(out, max, n, queue_va, sizeof(List20));
    n = add_write_range(out, max, n, q->tail, sizeof(uint32_t));
    n = add_write_range(out, max, n, QUEUE_PEAK_VA, sizeof(uint32_t));
    node = q->free_list;
    for (uint32_t k = 0; k < messages && q->length + k != limit; k++) {
        n = add_write_range(out, max, n, node, sizeof(ListNode20));
        node = GUEST(const ListNode20, node)->next;
    }
    return n;
}

/* 0x000FEF00: look a key up in the global list at 0x00258474 (a circular list of
 * {next, prev, key, index} through a sentinel) and give back the record of that
 * index in the global array of 0x248-byte records (0x000FF250); 0 when the key
 * is not in the list. */
#define KEY_INDEX_LIST_VA 0x00258474u    /* holds the guest address of the sentinel */
#define RECORD_BY_INDEX_VA 0x000FF250u

typedef struct { uint32_t next, prev, key, index; } KeyIndexNode;

static uint32_t record_by_key(uint32_t key)
{
    uint32_t head = GUEST_U32(KEY_INDEX_LIST_VA);
    for (uint32_t n = GUEST(const KeyIndexNode, head)->next; n != head; n = GUEST(const KeyIndexNode, n)->next)
        if (GUEST(const KeyIndexNode, n)->key == key) {
            if (n + (uint32_t)offsetof(KeyIndexNode, key) == 0)
                return 0;
            return guest_thiscall(RECORD_BY_INDEX_VA, GUEST(const KeyIndexNode, n)->index, 0, NULL);
        }
    return 0;
}

void lists_glue_record_by_key(void)
{
    g_eax = record_by_key(g_ecx);
    guest_return(0);
}


/* 0x0009DDF0: find the entry with the key in a list of entries (circular,
 * through a sentinel). Returns the entry or 0. */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t key; } KeyedEntry;          /* +0x3C */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t next, prev; } EntryList;   /* +0x10: sentinel */
_Static_assert(offsetof(KeyedEntry, key) == 0x3C, "KeyedEntry layout");
_Static_assert(offsetof(EntryList, next) == 0x10, "EntryList layout");

static uint32_t list_10_find_3c(uint32_t list_va, uint32_t key)
{
    uint32_t head = list_va + (uint32_t)offsetof(EntryList, next);
    for (uint32_t n = GUEST(const EntryList, list_va)->next; n != head; n = GUEST(const EntryNode, n)->next) {
        uint32_t e = GUEST(const EntryNode, n)->entry;
        if (GUEST(const KeyedEntry, e)->key == key)
            return e;
    }
    return 0;
}

void lists_glue_list_10_find_3c(void)
{
    uint32_t self = g_ecx;
    g_eax = list_10_find_3c(self, guest_arg(0));
    g_edx = self + (uint32_t)offsetof(EntryList, next);     /* residue: the sentinel */
    guest_return(4);
}

/* 0x000FBFF0: move an item to the tail of the intrusive list at +0x44. If
 * the item's link has no item the original unlinks the list's sentinel
 * itself instead (no check; kept). Unlink, clear the link, count - 1; then
 * append. Returns the old tail. */
typedef struct { uint8_t unknown_0x00[0x44]; IntrusiveList list; } HasList44;     /* +0x44 */
_Static_assert(offsetof(HasList44, list) == 0x44, "HasList44 layout");

static uint32_t list_move_to_tail(uint32_t list_va, uint32_t item)
{
    IntrusiveList *l = GUEST(IntrusiveList, list_va);
    uint32_t e = l->link_offset + item;
    IntrusiveLink *link;
    uint32_t next, prev;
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
    return intrusive_append(list_va, item);
}

void lists_glue_list_move_to_tail(void)
{
    uint32_t list = g_ecx + (uint32_t)offsetof(HasList44, list);
    list_move_to_tail(list, guest_arg(0));
    g_eax = list;
    guest_return(4);
}

int lists_writes_list_move_to_tail(GuestRange *out, int max)
{
    uint32_t list = g_ecx + 0x44u, item = guest_arg(0);
    uint32_t e = GUEST_U32(list + 0x0Cu) + item, e2 = e, next, prev, tail;
    int n;
    if (GUEST_U32(e + 8u) == 0)
        e = list;
    next = GUEST_U32(e);
    prev = GUEST_U32(e + 4u);
    tail = next == list ? prev : GUEST_U32(list + 4u);
    n = add_write_range(out, max, 0, e, 12);
    n = add_write_range(out, max, n, prev, 4);
    n = add_write_range(out, max, n, next + 4u, 4);
    n = add_write_range(out, max, n, list, 0x14);
    n = add_write_range(out, max, n, e2, 12);
    return add_write_range(out, max, n, tail, 4);
}

/* 0x001131D0: find the entry whose object has the key, in a list of
 * entries (circular, through a sentinel at +0x18). Returns the entry or 0. */
typedef struct { uint32_t unknown_0x00; uint32_t key; } KeyAt4;                    /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t object; } ObjectEntry;      /* +0x10: KeyAt4 * */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t next, prev; } EntryList18; /* +0x18: sentinel */
_Static_assert(offsetof(ObjectEntry, object) == 0x10, "ObjectEntry layout");
_Static_assert(offsetof(EntryList18, next) == 0x18, "EntryList18 layout");

static uint32_t list_18_find(uint32_t list_va, uint32_t key)
{
    uint32_t head = list_va + (uint32_t)offsetof(EntryList18, next);
    for (uint32_t n = GUEST(const EntryList18, list_va)->next; n != head; n = GUEST(const EntryNode, n)->next) {
        uint32_t e = GUEST(const EntryNode, n)->entry;
        if (GUEST(const KeyAt4, GUEST(const ObjectEntry, e)->object)->key == key)
            return e;
    }
    return 0;
}

void lists_glue_list_18_find(void)
{
    uint32_t self = g_ecx;
    g_eax = list_18_find(self, guest_arg(0));
    g_edx = self + (uint32_t)offsetof(EntryList18, next);  /* residue: the sentinel */
    guest_return(4);
}

/* 0x000507B0: thread a pool's free list: the free head is the first element
 * and each of the first count - 1 elements points at the next. Fields are
 * reloaded every step. Returns the elements threaded. */
typedef struct {
    uint32_t unknown_0x00;
    int32_t  count;              /* +0x04 */
    uint32_t element_size;       /* +0x08 */
    uint32_t base;               /* +0x0C */
    uint32_t unknown_0x10;
    uint32_t free;               /* +0x14 */
} Pool;

static int32_t pool_thread_free_list(Pool *p)
{
    int32_t i = 0;
    p->free = p->base;
    if (p->count - 1 > 0) {
        do {
            GUEST_U32(p->base + p->element_size * (uint32_t)i) = p->base + p->element_size * (uint32_t)(i + 1);
            i++;
        } while (i < p->count - 1);
    }
    return i;
}

void lists_glue_pool_thread_free_list(void)
{
    Pool *p = GUEST(Pool, g_ecx);
    g_edx = (uint32_t)pool_thread_free_list(p);
    g_eax = (uint32_t)(p->count - 1);    /* residue: count - 1 */
    guest_return(0);
}

int lists_writes_pool_thread_free_list(GuestRange *out, int max)
{
    int32_t n = (int32_t)GUEST_U32(g_ecx + 4u) - 1;
    uint32_t size = GUEST_U32(g_ecx + 8u), span;
    int k = add_write_range(out, max, 0, g_ecx + 0x14u, 4);
    if (n <= 0)
        return k;
    span = (uint32_t)(n - 1) * size + 4u;
    if (span > READABLE_SNAP_BYTES || size < 4u)
        return -1;
    return add_write_range(out, max, k, GUEST_U32(g_ecx + 0x0Cu), span);
}

/* 0x0010C4D0: constructor: the owner, two empty intrusive lists whose items
 * link at +0x6C, and a capacity of 10. */
typedef struct {
    uint32_t      owner;         /* +0x00 */
    IntrusiveList first;         /* +0x04 */
    IntrusiveList second;        /* +0x18 */
    uint32_t      capacity;      /* +0x2C */
} TwoLists;
_Static_assert(offsetof(TwoLists, second) == 0x18, "TwoLists layout");
_Static_assert(offsetof(TwoLists, capacity) == 0x2C, "TwoLists layout");

/* An empty list: the sentinel points at itself. */
static void intrusive_init(IntrusiveList *l, uint32_t l_va, uint32_t link_offset)
{
    l->next = l_va;
    l->prev = l_va;
    l->unknown_0x08 = 0;
    l->link_offset = link_offset;
    l->count = 0;
}

static void construct_two_lists(TwoLists *d, uint32_t d_va, uint32_t owner)
{
    d->owner = owner;
    intrusive_init(&d->first, d_va + (uint32_t)offsetof(TwoLists, first), 0x6Cu);
    intrusive_init(&d->second, d_va + (uint32_t)offsetof(TwoLists, second), 0x6Cu);
    d->capacity = 10u;
}

void lists_glue_construct_two_lists(void)
{
    uint32_t d = g_ecx;
    construct_two_lists(GUEST(TwoLists, d), d, guest_arg(0));
    g_eax = d;
    guest_return(4);
}

int lists_writes_ecx_30b(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x30); }

/* 0x000F35B0: append an item to the intrusive list this is (batch 14). */
void lists_glue_list_append(void)
{
    uint32_t list = g_ecx, item = guest_arg(0);
    g_edx = intrusive_append(list, item);
    g_eax = GUEST(const IntrusiveList, list)->link_offset + item;    /* residue: the link */
    guest_return(4);
}

int lists_writes_list_append(GuestRange *out, int max)
{
    uint32_t e = GUEST_U32(g_ecx + 0x0Cu) + guest_arg(0);
    int n = add_write_range(out, max, 0, g_ecx, 0x14);
    if (e)
        n = add_write_range(out, max, n, e, 12);
    return add_write_range(out, max, n, GUEST_U32(g_ecx + 4u), 4);
}

/* 0x00031BF0: constructor: the owner, a zero, and an empty list. */
typedef struct { uint32_t next, prev, field_0x08, field_0x0C; } SmallList4;
typedef struct {
    uint32_t   owner;            /* +0x00 */
    uint32_t   field_0x04;       /* +0x04 */
    SmallList4 list;             /* +0x08 */
} OwnerList8;
_Static_assert(offsetof(OwnerList8, list) == 0x08, "OwnerList8 layout");

static void construct_owner_list8(OwnerList8 *d, uint32_t d_va, uint32_t owner)
{
    uint32_t list = d_va + (uint32_t)offsetof(OwnerList8, list);
    d->owner = owner;
    d->field_0x04 = 0;
    d->list.next = list;
    d->list.prev = list;
    d->list.field_0x08 = 0;
    d->list.field_0x0C = 0;
}

void lists_glue_construct_owner_list8(void)
{
    uint32_t d = g_ecx;
    construct_owner_list8(GUEST(OwnerList8, d), d, guest_arg(0));
    g_eax = d;
    guest_return(4);
}

/* 0x000F8CF0: erase the nodes [first, last) from a List20 (batch 2): each
 * is unlinked, cleared, and pushed on the free list. Returns last. */
static uint32_t list_erase_range(List20 *list, uint32_t n, uint32_t last)
{
    while (n != last) {
        ListNode20 *node = GUEST(ListNode20, n);
        uint32_t next = node->next, prev = node->prev;
        GUEST(ListNode20, prev)->next = next;
        GUEST(ListNode20, next)->prev = prev;
        node->next = 0;
        node->prev = 0;
        list->length--;
        node->next = list->free_list;
        list->free_list = n;
        list->count--;
        n = next;
    }
    return n;
}

void lists_glue_list_erase_range(void)
{
    uint32_t out = guest_arg(0);
    uint32_t end = list_erase_range(GUEST(List20, g_ecx), guest_arg(1), guest_arg(2));
    GUEST_U32(out) = end;
    g_edx = end;                         /* residue */
    g_eax = out;
    guest_return(12);
}

int lists_writes_list_erase_range(GuestRange *out, int max)
{
    uint32_t n = guest_arg(1), last = guest_arg(2);
    int k = add_write_range(out, max, 0, guest_arg(0), 4);
    if (n == last)
        return k;
    k = add_write_range(out, max, k, g_ecx + 8u, 0x1C);
    k = add_write_range(out, max, k, GUEST_U32(n + 4u), 4);
    k = add_write_range(out, max, k, last + 4u, 4);
    for (int i = 0; n != last; n = GUEST_U32(n), i++) {
        if (i >= 3)
            return -1;
        k = add_write_range(out, max, k, n, 8);
    }
    return k;
}

/* 0x000B9170: *out (byte) := whether this node is the given node or one of
 * its ancestors (the NodeBase parent chain). */
static bool on_parent_chain(uint32_t self, uint32_t node)
{
    for (; node; node = GUEST(const NodeBase, node)->parent)
        if (node == self)
            return true;
    return false;
}

void lists_glue_on_chain_c(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = on_parent_chain(g_ecx, guest_arg(1));
    g_eax = out;
    guest_return(8);
}

/* 0x000FBF90: move an item to the head of the list at +0x44 -- the
 * counterpart of list_move_to_tail, same quirks. Returns the old first. */
static uint32_t list_move_to_head(uint32_t list_va, uint32_t item)
{
    intrusive_unlink(list_va, item);
    return intrusive_prepend(list_va, item);
}

void lists_glue_list_move_to_head(void)
{
    uint32_t list = g_ecx + (uint32_t)offsetof(HasList44, list);
    list_move_to_head(list, guest_arg(0));
    g_eax = list;
    guest_return(4);
}

int lists_writes_list_move_to_head(GuestRange *out, int max)
{
    uint32_t list = g_ecx + 0x44u, item = guest_arg(0);
    uint32_t e = GUEST_U32(list + 0x0Cu) + item, e2 = e, next, prev, first, before;
    int n;
    if (GUEST_U32(e + 8u) == 0)
        e = list;
    next = GUEST_U32(e);
    prev = GUEST_U32(e + 4u);
    first = prev == list ? next : GUEST_U32(list);
    before = first == next ? prev : GUEST_U32(first + 4u);
    n = add_write_range(out, max, 0, e, 12);
    n = add_write_range(out, max, n, prev, 4);
    n = add_write_range(out, max, n, next + 4u, 4);
    n = add_write_range(out, max, n, list, 0x14);
    n = add_write_range(out, max, n, e2, 12);
    n = add_write_range(out, max, n, first + 4u, 4);
    return add_write_range(out, max, n, before, 4);
}

/* 0x00117FD0: append an item to the intrusive list this is (batch 14);
 * *out := the link. */
static uint32_t list_append_out(uint32_t list_va, uint32_t item, uint32_t *out)
{
    intrusive_append(list_va, item);
    *out = GUEST(const IntrusiveList, list_va)->link_offset + item;
    return *out;
}

void lists_glue_list_append_out(void)
{
    uint32_t out = guest_arg(0);
    g_edx = list_append_out(g_ecx, guest_arg(1), GUEST(uint32_t, out));   /* residue: the link */
    g_eax = out;
    guest_return(8);
}

int lists_writes_list_append_out(GuestRange *out, int max)
{
    uint32_t e = GUEST_U32(g_ecx + 0x0Cu) + guest_arg(1);
    int n = add_write_range(out, max, 0, g_ecx, 0x14);
    if (e)
        n = add_write_range(out, max, n, e, 12);
    n = add_write_range(out, max, n, GUEST_U32(g_ecx + 4u), 4);
    return add_write_range(out, max, n, guest_arg(0), 4);
}

/* 0x00070840: find the first entry whose key matches the key object's,
 * in the list at +0x60 (circular, through a sentinel). When `need_one` is
 * set, that entry counts only if its state is 1 -- otherwise the search
 * ends with 0 (it does not go on). */
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t key; } KeySource40;           /* +0x40 */
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t key, state; } KeyedState44;    /* +0x44, +0x48 */
typedef struct { uint8_t unknown_0x00[0x60]; uint32_t next, prev; } EntryList60;     /* +0x60: sentinel */
_Static_assert(offsetof(KeySource40, key) == 0x40, "KeySource40 layout");
_Static_assert(offsetof(KeyedState44, state) == 0x48, "KeyedState44 layout");
_Static_assert(offsetof(EntryList60, next) == 0x60, "EntryList60 layout");

static uint32_t list_60_find(uint32_t list_va, uint32_t key_source, bool need_one)
{
    uint32_t head = list_va + (uint32_t)offsetof(EntryList60, next), key;
    uint32_t n = GUEST(const EntryList60, list_va)->next;
    if (n == head)
        return 0;
    key = GUEST(const KeySource40, key_source)->key;
    for (; n != head; n = GUEST(const EntryNode, n)->next) {
        uint32_t e = GUEST(const EntryNode, n)->entry;
        const KeyedState44 *p = GUEST(const KeyedState44, e);
        if (p->key == key)
            return !need_one || p->state == 1u ? e : 0u;
    }
    return 0;
}

void lists_glue_list_60_find(void)
{
    g_eax = list_60_find(g_ecx, guest_arg(0), *GUEST(uint8_t, g_esp + 8u) != 0);
    guest_return(8);
}

/* 0x000FBD60: the entry whose key (+0x2C) matches, in the intrusive list
 * at +0x44, or 0. */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t key; } Keyed2C;             /* +0x2C */
_Static_assert(offsetof(Keyed2C, key) == 0x2C, "Keyed2C layout");

static uint32_t list_44_find_2c(uint32_t list_va, uint32_t key)
{
    for (uint32_t n = GUEST(const IntrusiveList, list_va)->next; n != list_va; n = GUEST(const IntrusiveLink, n)->next) {
        uint32_t e = GUEST(const IntrusiveLink, n)->item;
        if (GUEST(const Keyed2C, e)->key == key)
            return e;
    }
    return 0;
}

void lists_glue_list_44_find_2c(void)
{
    g_eax = list_44_find_2c(g_ecx + (uint32_t)offsetof(HasList44, list), guest_arg(0));
    guest_return(4);
}

/* 0x000FD630: the same lookup under another entry point (it jumps straight to
 * 0x000FBD60): the entry of the list at +0x44 whose key matches, or 0. */
static uint32_t list_44_find_2c_by_owner(uint32_t owner_va, uint32_t key)
{
    return list_44_find_2c(owner_va + (uint32_t)offsetof(HasList44, list), key);
}

void lists_glue_list_44_find_2c_alias(void)
{
    g_eax = list_44_find_2c_by_owner(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x00062E30: keep the object's "current" (+0x98) in step with the one the global
 * session (0x0025FCEC, its focus at +0x38) names at +0x30, and post an event for it
 * (0x000FDF40) when it changes. Disabled: post none and clear the current. Enabled, with
 * a focus whose current differs from the object's: remember it, and post the entry of the
 * object's list (+0x44) keyed by 0x0E4C7BD2 when it is the focus's first (+0x34), by
 * 0x6E7886A9 when its second (+0x38), none otherwise. No focus, or no change: nothing. */
#define SESSION_VA          0x0025FCECu     /* holds the guest address of the session */
#define EVENT_POST_VA       0x000FDF40u     /* thiscall (entry): queue an event for the object */
#define FOCUS_KEY_FIRST     0x0E4C7BD2u
#define FOCUS_KEY_SECOND    0x6E7886A9u

typedef struct { uint8_t unknown_0x00[0x38]; uint32_t focus; } Session;           /* +0x38 */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t current;                 /* +0x30 */
    uint32_t first;                   /* +0x34 */
    uint32_t second;                  /* +0x38 */
} Focus;
typedef struct { uint8_t unknown_0x00[0x98]; uint32_t current; } HasCurrent98;      /* +0x98 */
_Static_assert(offsetof(Session, focus) == 0x38, "Session layout");
_Static_assert(offsetof(Focus, current) == 0x30, "Focus layout");
_Static_assert(offsetof(Focus, second) == 0x38, "Focus layout");
_Static_assert(offsetof(HasCurrent98, current) == 0x98, "HasCurrent98 layout");

static void post_event(uint32_t self, uint32_t entry)
{
    guest_thiscall(EVENT_POST_VA, self, 1, &entry);
}

static void follow_focus(uint32_t self, bool enabled)
{
    HasCurrent98 *o = GUEST(HasCurrent98, self);
    const Focus *focus;
    uint32_t focus_va = GUEST(const Session, GUEST_U32(SESSION_VA))->focus;

    if (!enabled) {
        post_event(self, 0);
        o->current = 0;
        return;
    }
    if (focus_va == 0)
        return;
    focus = GUEST(const Focus, focus_va);
    if (focus->current == o->current)
        return;
    o->current = focus->current;
    if (focus->current == 0)
        post_event(self, 0);
    else if (focus->current == focus->first)
        post_event(self, list_44_find_2c_by_owner(self, FOCUS_KEY_FIRST));
    else if (focus->current == focus->second)
        post_event(self, list_44_find_2c_by_owner(self, FOCUS_KEY_SECOND));
    else
        post_event(self, 0);
}

/* thiscall, (enabled: the low byte); ret 4; the result register is left as the callees
 * leave it (callers ignore it), so the row is RET_VOID. */
void lists_glue_follow_focus(void)
{
    uint32_t entry = g_esp;
    bool enabled = (guest_arg(0) & 0xFFu) != 0;
    /* the original keeps esi on the stack; the event post reads a local it never set, so
     * its frame has to sit where the original's did */
    g_esp = entry - 4u;
    follow_focus(g_ecx, enabled);
    g_esp = entry;
    guest_return(4);
}

/* the current (+0x98), and what posting an event writes (the queue, as queue_push_tracked) */
int lists_writes_follow_focus(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(HasCurrent98, current), sizeof(uint32_t));
    int m = lists_writes_queue_push_tracked(out + n, max - n);
    return m < 0 ? -1 : n + m;
}

/* 0x001163B0: release an object: unlink it from the live list and push it
 * on the free list. */
typedef enum { RELEASE_NULL, RELEASE_NOT_FOUND, RELEASE_DONE } ReleaseResult;

static ReleaseResult release_to_free_list(ObjectPool *pool, uint32_t obj, uint32_t *prev_out)
{
    PooledObject *o;
    bool found;
    if (!obj)
        return RELEASE_NULL;
    *prev_out = live_list_prev(pool, obj, &found);
    if (!found)
        return RELEASE_NOT_FOUND;
    o = GUEST(PooledObject, obj);
    if (*prev_out)
        GUEST(PooledObject, *prev_out)->next = o->next;
    else
        pool->live = o->next;
    o->next = pool->free;
    pool->free = obj;
    pool->released++;
    return RELEASE_DONE;
}

void lists_glue_release_to_free_list(void)
{
    uint32_t obj = guest_arg(0), prev = 0;
    switch (release_to_free_list(GUEST(ObjectPool, g_ecx), obj, &prev)) {
    case RELEASE_NULL:
        break;
    case RELEASE_NOT_FOUND:
        g_eax = 0;
        g_edx = prev;                    /* residue: the last object looked at */
        break;
    case RELEASE_DONE:
        g_edx = GUEST(const PooledObject, obj)->next;      /* residue: the old free head */
        g_eax = obj;
        break;
    }
    guest_return(4);
}

int lists_writes_release_to_free_list(GuestRange *out, int max)
{
    uint32_t obj = guest_arg(0), prev;
    bool found;
    int n;
    if (!obj)
        return 0;
    prev = live_list_prev(GUEST(const ObjectPool, g_ecx), obj, &found);
    if (!found)
        return 0;
    n = add_write_range(out, max, 0, g_ecx + 4u, 0x10);
    n = add_write_range(out, max, n, obj + 0xC0u, 4);
    if (prev)
        n = add_write_range(out, max, n, prev + 0xC0u, 4);
    return n;
}

/* 0x00116B50: unlink a link from this intrusive list (batch 14) and clear
 * it. Returns its old next. */
static uint32_t list_unlink_out(IntrusiveList *list, uint32_t link_va)
{
    IntrusiveLink *link = GUEST(IntrusiveLink, link_va);
    uint32_t next = link->next, prev = link->prev;
    GUEST(IntrusiveLink, prev)->next = next;
    GUEST(IntrusiveLink, next)->prev = prev;
    link->next = 0;
    link->prev = 0;
    link->item = 0;
    list->count--;
    return next;
}

void lists_glue_list_unlink_out(void)
{
    uint32_t out = guest_arg(0);
    uint32_t next = list_unlink_out(GUEST(IntrusiveList, g_ecx), guest_arg(1));
    GUEST_U32(out) = next;
    g_edx = next;                        /* residue */
    g_eax = out;
    guest_return(8);
}

int lists_writes_list_unlink_out(GuestRange *out, int max)
{
    uint32_t node = guest_arg(1);
    int n = add_write_range(out, max, 0, node, 12);
    n = add_write_range(out, max, n, GUEST_U32(node + 4u), 4);
    n = add_write_range(out, max, n, GUEST_U32(node) + 4u, 4);
    n = add_write_range(out, max, n, g_ecx + 0x10u, 4);
    return add_write_range(out, max, n, guest_arg(0), 4);
}

/* 0x00088470: queue an event {id, flags, value, time} in a 32-entry queue;
 * dropped when full. The flags dword holds the bytes {0, b1, b3, stale}:
 * its top byte is never set -- it is whatever the stack held there (kept:
 * the glue reads the same slot). Returns the record's address, or 0. */
typedef struct {
    uint32_t id;
    union { uint32_t flags; uint8_t flag_byte[4]; };   /* +0x04 */
    uint32_t value;
    uint32_t time;
} QueuedEvent;
typedef struct {
    uint32_t    owner;           /* +0x00 */
    uint32_t    field_0x04[5];   /* +0x04 .. +0x14 */
    uint32_t    unknown_0x18[2];
    int32_t     count;           /* +0x20 */
    QueuedEvent event[32];       /* +0x24 */
} EventQueue;
_Static_assert(offsetof(EventQueue, event) == 0x24, "EventQueue layout");

static uint32_t event_queue_push(EventQueue *q, uint32_t q_va, uint32_t id, uint32_t flags, uint32_t value)
{
    uint32_t time;
    QueuedEvent *e;
    memcpy(&time, &world()->now, 4);
    if (q->count >= 32)
        return 0;
    e = &q->event[q->count];
    e->id = id;
    e->flags = flags;
    e->value = value;
    e->time = time;
    q->count++;
    return q_va + (uint32_t)offsetof(EventQueue, event) + (uint32_t)(q->count - 1) * (uint32_t)sizeof(QueuedEvent);
}

void lists_glue_event_queue_push(void)
{
    EventQueue *q = GUEST(EventQueue, g_ecx);
    uint8_t b1 = *GUEST(uint8_t, g_esp + 8u), b3 = *GUEST(uint8_t, g_esp + 16u);
    uint8_t stale = *GUEST(uint8_t, g_esp - 9u);   /* the local's byte 7 */
    uint32_t flags = (uint32_t)b1 << 8 | (uint32_t)b3 << 16 | (uint32_t)stale << 24;
    int32_t n = q->count;
    uint32_t r = event_queue_push(q, g_ecx, guest_arg(0), flags, guest_arg(2));
    if (r) {                             /* residue: the time, or id and count */
        g_edx = GUEST(const QueuedEvent, r)->time;
        g_eax = r;
    } else {
        g_eax = (uint32_t)n;
    }
    guest_return(16);
}

int lists_writes_event_queue_push(GuestRange *out, int max)
{
    uint32_t n = GUEST_U32(g_ecx + 0x20u);
    int k;
    if ((int32_t)n >= 32)
        return 0;
    k = add_write_range(out, max, 0, g_ecx + 0x20u, 4);
    return add_write_range(out, max, k, (n << 4) + g_ecx + 0x24u, 16);
}

/* release_to_free_list (batch 25) for pools whose objects chain through
 * other offsets: the same code, with the next pointer's offset a
 * parameter. */
static uint32_t *chain_next(uint32_t obj, uint32_t next_offset) { return GUEST(uint32_t, obj + next_offset); }

static uint32_t live_list_prev_at(const ObjectPool *pool, uint32_t obj, uint32_t next_offset, bool *found)
{
    uint32_t prev = 0;
    *found = false;
    for (uint32_t p = pool->live; p; prev = p, p = *chain_next(p, next_offset))
        if (p == obj) {
            *found = true;
            break;
        }
    return prev;
}

static ReleaseResult release_to_free_list_at(ObjectPool *pool, uint32_t obj, uint32_t next_offset, uint32_t *prev_out)
{
    bool found;
    if (!obj)
        return RELEASE_NULL;
    *prev_out = live_list_prev_at(pool, obj, next_offset, &found);
    if (!found)
        return RELEASE_NOT_FOUND;
    if (*prev_out)
        *chain_next(*prev_out, next_offset) = *chain_next(obj, next_offset);
    else
        pool->live = *chain_next(obj, next_offset);
    *chain_next(obj, next_offset) = pool->free;
    pool->free = obj;
    pool->released++;
    return RELEASE_DONE;
}

static void glue_release_at(uint32_t next_offset)
{
    uint32_t obj = guest_arg(0), prev = 0;
    switch (release_to_free_list_at(GUEST(ObjectPool, g_ecx), obj, next_offset, &prev)) {
    case RELEASE_NULL:
        break;
    case RELEASE_NOT_FOUND:
        g_eax = 0;
        g_edx = prev;                    /* residue: the last object looked at */
        break;
    case RELEASE_DONE:
        g_edx = *chain_next(obj, next_offset);   /* residue: the old free head */
        g_eax = obj;
        break;
    }
    guest_return(4);
}

static int release_writes_at(GuestRange *out, int max, uint32_t next_offset)
{
    uint32_t obj = guest_arg(0), prev;
    bool found;
    int n;
    if (!obj)
        return 0;
    prev = live_list_prev_at(GUEST(const ObjectPool, g_ecx), obj, next_offset, &found);
    if (!found)
        return 0;
    n = add_write_range(out, max, 0, g_ecx + 4u, 0x10);
    n = add_write_range(out, max, n, obj + next_offset, 4);
    if (prev)
        n = add_write_range(out, max, n, prev + next_offset, 4);
    return n;
}

/* 0x001165F0 / 0x00116710 / 0x00116530: next pointer at +0x140, +0x08,
 * +0x44. */
void lists_glue_release_to_free_list_140(void) { glue_release_at(0x140u); }
int lists_writes_release_140(GuestRange *out, int max) { return release_writes_at(out, max, 0x140u); }

void lists_glue_release_to_free_list_08(void) { glue_release_at(0x08u); }
int lists_writes_release_08(GuestRange *out, int max) { return release_writes_at(out, max, 0x08u); }

void lists_glue_release_to_free_list_44(void) { glue_release_at(0x44u); }
int lists_writes_release_44(GuestRange *out, int max) { return release_writes_at(out, max, 0x44u); }

/* 0x00116410: the same for objects whose next pointer is at +0x120. */
typedef struct { uint8_t unknown_0x000[0x120]; uint32_t pool_next; } PooledObject120;   /* +0x120 */
_Static_assert(offsetof(PooledObject120, pool_next) == 0x120, "PooledObject120 layout");

static ReleaseResult release_to_free_list_120(ObjectPool *pool, uint32_t obj)
{
    uint32_t prev;
    return release_to_free_list_at(pool, obj, offsetof(PooledObject120, pool_next), &prev);
}

/* thiscall, one argument; ret 4; eax = the object once released, 0 when it is not in the
 * live list, the caller's value for a null argument */
void lists_glue_release_to_free_list_120(void)
{
    const uint32_t obj = guest_arg(0);
    const ReleaseResult result = release_to_free_list_120(GUEST(ObjectPool, g_ecx), obj);
    if (result != RELEASE_NULL)
        g_eax = result == RELEASE_DONE ? obj : 0;
    guest_return(4);
}

int lists_writes_release_120(GuestRange *out, int max)
{
    return release_writes_at(out, max, (uint32_t)offsetof(PooledObject120, pool_next));
}

/* 0x00118000: the node of this circular list (its own sentinel) holding a
 * value, or the sentinel. */
static uint32_t list_find_node(uint32_t head, uint32_t value)
{
    uint32_t n;
    for (n = GUEST(const EntryNode, head)->next; n != head; n = GUEST(const EntryNode, n)->next)
        if (GUEST(const EntryNode, n)->entry == value)
            break;
    return n;
}

void lists_glue_list_find_node(void)
{
    uint32_t out = guest_arg(0), n = list_find_node(g_ecx, guest_arg(1));
    GUEST_U32(out) = n;
    g_eax = out;
    guest_return(8);
}

int leaves_writes_arg0_4(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 4); }

/* 0x0006AD10: append a value to this list (its own sentinel) in a node
 * taken from the free list. Returns the node. */
typedef struct {
    uint32_t next, prev;         /* +0x00: the sentinel */
    uint32_t unknown_0x08;
    uint32_t length;             /* +0x0C */
    uint8_t  unknown_0x10[0x10];
    uint32_t free;               /* +0x20  EntryNode * */
    uint32_t in_use;             /* +0x24 */
} PooledList;
_Static_assert(offsetof(PooledList, length) == 0x0C, "PooledList layout");
_Static_assert(offsetof(PooledList, in_use) == 0x24, "PooledList layout");

static uint32_t list_push_pooled(PooledList *l, uint32_t l_va, uint32_t value)
{
    uint32_t tail = l->prev, n;
    EntryNode *node;
    l->length++;
    n = l->free;
    node = GUEST(EntryNode, n);
    l->free = node->next;
    node->prev = tail;
    node->entry = value;
    node->next = l_va;
    l->prev = n;
    GUEST(EntryNode, tail)->next = n;
    l->in_use++;
    return n;
}

void lists_glue_list_push_pooled(void)
{
    uint32_t out = guest_arg(0), n = list_push_pooled(GUEST(PooledList, g_ecx), g_ecx, guest_arg(1));
    GUEST_U32(out) = n;
    g_edx = n;                           /* residue */
    g_eax = out;
    guest_return(8);
}

int lists_writes_list_push_pooled(GuestRange *out, int max)
{
    uint32_t l = g_ecx;
    int n = add_write_range(out, max, 0, l + 4u, 0x24);
    n = add_write_range(out, max, n, GUEST_U32(l + 0x20u), 12);
    n = add_write_range(out, max, n, GUEST_U32(l + 4u), 4);
    return add_write_range(out, max, n, guest_arg(0), 4);
}

/* 0x000FD7A0: drop the last node of a PooledList (batch 29): unlink it,
 * clear its link, and return it to the free list. Returns the node. */
static uint32_t list_drop_last(PooledList *l)
{
    uint32_t n = l->prev;
    EntryNode *node = GUEST(EntryNode, n);
    uint32_t next = node->next, prev = node->prev;
    GUEST(EntryNode, prev)->next = next;
    GUEST(EntryNode, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    l->length--;
    node->next = l->free;
    l->free = n;
    l->in_use--;
    return n;
}

void lists_glue_list_drop_last(void)
{
    g_eax = list_drop_last(GUEST(PooledList, g_ecx));
    g_edx = GUEST(const EntryNode, g_eax)->next;     /* residue: the old free head */
    guest_return(0);
}

int lists_writes_list_drop_last(GuestRange *out, int max)
{
    uint32_t l = g_ecx, node = GUEST_U32(l + 4u);
    int n = add_write_range(out, max, 0, node, 8);
    n = add_write_range(out, max, n, GUEST_U32(node + 4u), 4);
    n = add_write_range(out, max, n, GUEST_U32(node) + 4u, 4);
    n = add_write_range(out, max, n, l + 0x0Cu, 4);
    return add_write_range(out, max, n, l + 0x20u, 8);
}

/* 0x0003C350: default constructor of the class with the vtable at
 * 0x00228B88: an empty intrusive list (batch 14) with link offset 0. */
#define VTABLE_228B88 0x00228B88u

typedef struct { uint32_t vtable; IntrusiveList list; } Class228B88;             /* +0x04 */

static void construct_228b88(Class228B88 *d, uint32_t d_va)
{
    d->vtable = VTABLE_228B88;
    intrusive_init(&d->list, d_va + (uint32_t)offsetof(Class228B88, list), 0);
}

void lists_glue_construct_228b88(void)
{
    uint32_t d = g_ecx;
    construct_228b88(GUEST(Class228B88, d), d);
    g_eax = d;
    guest_return(0);
}

/* 0x00088430: constructor of an EventQueue (batch 27): the owner, zeros,
 * an empty queue, and each slot's id cleared. */
static void construct_slots32(EventQueue *q, uint32_t owner)
{
    q->owner = owner;
    memset(q->field_0x04, 0, sizeof q->field_0x04);
    q->count = 0;
    for (int k = 0; k < 32; k++)
        q->event[k].id = 0;
}

void lists_glue_construct_slots32(void)
{
    uint32_t d = g_ecx;
    construct_slots32(GUEST(EventQueue, d), guest_arg(0));
    g_eax = d;
    g_ecx = d + (uint32_t)offsetof(EventQueue, event) + (uint32_t)sizeof(((EventQueue *)0)->event);   /* residue */
    g_edx = 0;
    guest_return(4);
}

int lists_writes_ecx_218(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x218); }

/* 0x0010E490: take a node from the free list at +0xCCC, counting it; the
 * kind is 10. Returns the node. */
typedef struct {
    uint8_t  unknown_0x000[0xCB8];
    uint32_t taken;              /* +0xCB8 */
    uint8_t  unknown_0xCBC[0x10];
    uint32_t free;               /* +0xCCC  next pointer at +0 */
} PoolCCC;
_Static_assert(offsetof(PoolCCC, taken) == 0xCB8, "PoolCCC layout");
_Static_assert(offsetof(PoolCCC, free) == 0xCCC, "PoolCCC layout");

static uint32_t pool_ccc_take(PoolCCC *p, uint32_t *kind, uint32_t *out)
{
    uint32_t node;
    *kind = 10;
    p->taken++;
    node = p->free;
    p->free = GUEST_U32(node);
    *out = node;
    return node;
}

void lists_glue_pool_ccc_take(void)
{
    uint32_t out = guest_arg(1);
    PoolCCC *p = GUEST(PoolCCC, g_ecx);
    g_eax = pool_ccc_take(p, GUEST(uint32_t, guest_arg(0)), GUEST(uint32_t, out));
    g_edx = p->free;                     /* residue */
    g_ecx = out;
    guest_return(8);
}

int lists_writes_pool_ccc_take(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), 4);
    n = add_write_range(out, max, n, guest_arg(1), 4);
    n = add_write_range(out, max, n, g_ecx + 0xCB8u, 4);
    return add_write_range(out, max, n, g_ecx + 0xCCCu, 4);
}

/* 0x00117420: erase a node of a PooledList (batch 29): unlink it, clear
 * its link, and return it to the free list. Returns its old next. */
static uint32_t list_erase_pooled(PooledList *l, uint32_t n)
{
    EntryNode *node = GUEST(EntryNode, n);
    uint32_t next = node->next, prev = node->prev;
    GUEST(EntryNode, prev)->next = next;
    GUEST(EntryNode, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    l->length--;
    node->next = l->free;
    l->free = n;
    l->in_use--;
    return next;
}

void lists_glue_list_erase_pooled(void)
{
    uint32_t out = guest_arg(0), next = list_erase_pooled(GUEST(PooledList, g_ecx), guest_arg(1));
    GUEST_U32(out) = next;
    g_eax = out;
    guest_return(8);
}

int lists_writes_list_erase_pooled(GuestRange *out, int max)
{
    uint32_t l = g_ecx, node = guest_arg(1);
    int n = add_write_range(out, max, 0, node, 8);
    n = add_write_range(out, max, n, GUEST_U32(node + 4u), 4);
    n = add_write_range(out, max, n, GUEST_U32(node) + 4u, 4);
    n = add_write_range(out, max, n, l + 0x0Cu, 4);
    n = add_write_range(out, max, n, l + 0x20u, 8);
    return add_write_range(out, max, n, guest_arg(0), 4);
}

/* 0x00088590: flag the queued event (batch 27) with an id. Returns whether
 * it was found; *index = its index, or where the search stopped. */
static int32_t event_queue_find(const EventQueue *q, uint32_t id)
{
    for (int32_t i = 0; i < q->count; i++)
        if (q->event[i].id == id)
            return i;
    return -1;
}

static bool event_queue_mark(EventQueue *q, uint32_t id)
{
    int32_t i = event_queue_find(q, id);
    if (i < 0)
        return false;
    q->event[i].flag_byte[0] = 1;
    return true;
}

void lists_glue_event_queue_mark(void)
{
    EventQueue *q = GUEST(EventQueue, g_ecx);
    int32_t i = event_queue_find(q, guest_arg(0));
    event_queue_mark(q, guest_arg(0));
    if (i >= 0)                          /* residue: the byte offset, or the count reached */
        g_eax = (uint32_t)i * (uint32_t)sizeof(QueuedEvent);
    else
        g_eax = q->count > 0 ? (uint32_t)q->count : 0u;
    guest_return(4);
}

int lists_writes_event_queue_mark(GuestRange *out, int max)
{
    int32_t i = event_queue_find(GUEST(EventQueue, g_ecx), guest_arg(0));
    return i < 0 ? 0 : add_write_range(out, max, 0, g_ecx + 0x28u + 16u * (uint32_t)i, 1);
}

/* 0x0008B3A0: set up four fixed-size pools carved out of this object:
 * 0x400 entries at +0, 0x180 at +0x2000, 0x80 at +0x3200 and 8 at +0x3800,
 * each live and empty. */
typedef struct { uint8_t live; uint8_t unknown_0x01[3]; uint32_t used, size, base; } FixedPool;
typedef struct {
    uint8_t   unknown_0x0000[0x3A40];
    uint32_t  field_0x3A40[3];   /* +0x3A40 */
    FixedPool pool[4];           /* +0x3A4C */
} FixedPools;
_Static_assert(sizeof(FixedPool) == 16, "FixedPool size");
_Static_assert(offsetof(FixedPools, pool) == 0x3A4C, "FixedPools layout");

static void fixed_pools_init(FixedPools *d, uint32_t d_va)
{
    static const struct { uint32_t size, offset; } layout[4] = {
        { 0x400, 0x0000 }, { 0x180, 0x2000 }, { 0x80, 0x3200 }, { 8, 0x3800 },
    };
    memset(d->field_0x3A40, 0, sizeof d->field_0x3A40);
    for (int i = 0; i < 4; i++) {
        d->pool[i].live = 1;
        d->pool[i].used = 0;
        d->pool[i].size = layout[i].size;
        d->pool[i].base = d_va + layout[i].offset;
    }
}

void lists_glue_fixed_pools_init(void)
{
    uint32_t d = g_ecx;
    fixed_pools_init(GUEST(FixedPools, d), d);
    g_edx = (g_edx & ~0xFFu) | 1u;       /* residue: the flag, the last base */
    g_ecx = d + 0x3800u;
    g_eax = d;
    guest_return(0);
}

int lists_writes_ecx_3a40_4c(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x3A40u, 0x4C); }

/* 0x000D94E0: tear down the class with the vtable at 0x0023389C: unlink
 * the first entry of the global list at 0x00250AE8 (clearing its link) and
 * clear the flag. Returns the entry. */
#define VTABLE_23389C      0x0023389Cu
#define GLOBAL_LIST_250AE8 0x00250AE8u

typedef struct { uint32_t next, prev, unknown_0x08; uint32_t count; } CountedList;   /* +0x0C */
typedef struct { uint32_t vtable; uint8_t flag; } Class23389C;                   /* +0x04 */
_Static_assert(offsetof(CountedList, count) == 0x0C, "CountedList layout");

static uint32_t teardown_23389c(Class23389C *d)
{
    CountedList *l = GUEST(CountedList, GLOBAL_LIST_250AE8);
    uint32_t e;
    IntrusiveLink *link;
    d->vtable = VTABLE_23389C;
    e = l->next;
    link = GUEST(IntrusiveLink, e);
    GUEST(IntrusiveLink, link->prev)->next = link->next;
    GUEST(IntrusiveLink, link->next)->prev = link->prev;
    link->next = 0;
    link->prev = 0;
    link->item = 0;
    l->count--;
    d->flag = 0;
    return e;
}

void lists_glue_teardown_23389c(void)
{
    g_eax = teardown_23389c(GUEST(Class23389C, g_ecx));
    g_edx = 0;                           /* residue */
    guest_return(0);
}

int lists_writes_teardown_23389c(GuestRange *out, int max)
{
    uint32_t e = GUEST_U32(GLOBAL_LIST_250AE8);
    int n = add_write_range(out, max, 0, g_ecx, 5);
    n = add_write_range(out, max, n, e, 12);
    n = add_write_range(out, max, n, GUEST_U32(e + 4u), 4);
    n = add_write_range(out, max, n, GUEST_U32(e) + 4u, 4);
    return add_write_range(out, max, n, GLOBAL_LIST_250AE8 + 0x0Cu, 4);
}

/* ---------------------------------------------- an index list of 0x38 slots */

/* A slot of 0x38 bytes in a list's array, chained by index: `older` is the slot
 * linked before it and `newer` the one after; -1 ends the chain. */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t unknown_0x30;       /* cleared when the slot is linked */
    int16_t  older;              /* +0x34 */
    int16_t  newer;              /* +0x36 */
} IndexSlot;
_Static_assert(sizeof(IndexSlot) == 0x38, "IndexSlot size");
_Static_assert(offsetof(IndexSlot, older) == 0x34, "IndexSlot layout");
_Static_assert(offsetof(IndexSlot, newer) == 0x36, "IndexSlot layout");

/* The list: the slot array at +0x04, the number of links at +0x0C, and the newest
 * linked slot at +0x0E (-1 when there is none). */
typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t slots;              /* +0x04  IndexSlot[] */
    uint8_t  unknown_0x08[4];
    uint16_t count;              /* +0x0C */
    int16_t  newest;             /* +0x0E */
} IndexSlotList;
_Static_assert(offsetof(IndexSlotList, slots) == 0x04, "IndexSlotList layout");
_Static_assert(offsetof(IndexSlotList, count) == 0x0C, "IndexSlotList layout");
_Static_assert(offsetof(IndexSlotList, newest) == 0x0E, "IndexSlotList layout");

static uint32_t index_slot_va(uint32_t slots_va, int16_t index)
{
    return slots_va + (uint32_t)((int32_t)index * (int32_t)sizeof(IndexSlot));
}

/* 0x0011E4D0: link slot `index` as the newest. Its neighbours close the gap it
 * leaves, and the two cursors (caller's words) that held it step to its older
 * and newer neighbours. The count grows by one even when the slot was already
 * linked (the original does not check -- kept). */
static void index_slot_list_link_newest(IndexSlotList *list, int16_t index,
                                        int16_t *older_cursor, int16_t *newer_cursor)
{
    IndexSlot *slots = GUEST(IndexSlot, list->slots);
    IndexSlot *s = &slots[index];

    if (s->newer >= 0)
        slots[s->newer].older = s->older;
    if (s->older >= 0)
        slots[s->older].newer = s->newer;
    if (*older_cursor == index)
        *older_cursor = s->older;
    if (*newer_cursor == index)
        *newer_cursor = s->newer;

    if (list->newest >= 0)
        slots[list->newest].newer = index;
    s->older = list->newest;
    s->newer = -1;
    s->unknown_0x30 = 0;
    list->count++;
    list->newest = index;
}

/* Thiscall, ret 12: ecx = the list; stack args: the index (its low word), the
 * older cursor, the newer cursor. eax on return is index * 0x38, the slot's byte
 * offset, which the original leaves there as scratch -- kept. */
void lists_glue_index_slot_link_newest(void)
{
    int16_t index = (int16_t)guest_arg(0);
    index_slot_list_link_newest(GUEST(IndexSlotList, g_ecx), index,
                                GUEST(int16_t, guest_arg(1)), GUEST(int16_t, guest_arg(2)));
    g_eax = (uint32_t)((int32_t)index * (int32_t)sizeof(IndexSlot));
    guest_return(12);
}

int lists_writes_index_slot_link_newest(GuestRange *out, int max)
{
    IndexSlotList *list = GUEST(IndexSlotList, g_ecx);
    uint32_t slots = list->slots;
    int16_t index = (int16_t)guest_arg(0);
    const IndexSlot *s = GUEST(const IndexSlot, index_slot_va(slots, index));
    int n = add_write_range(out, max, 0, g_ecx + offsetof(IndexSlotList, count), 4);
    n = add_write_range(out, max, n, guest_arg(1), 2);
    n = add_write_range(out, max, n, guest_arg(2), 2);
    n = add_write_range(out, max, n, index_slot_va(slots, index), sizeof(IndexSlot));
    if (s->newer >= 0)
        n = add_write_range(out, max, n, index_slot_va(slots, s->newer), sizeof(IndexSlot));
    if (s->older >= 0)
        n = add_write_range(out, max, n, index_slot_va(slots, s->older), sizeof(IndexSlot));
    if (list->newest >= 0)
        n = add_write_range(out, max, n, index_slot_va(slots, list->newest), sizeof(IndexSlot));
    return n;
}

/* ------------------------------------------- a pool of links with bucket tails */

#define LINK_NONE 0xFFFFu

/* One link: its neighbours in its bucket's list (prev, next), the next link of a
 * chain being released, and the bucket it is in (signed; the bucket's tail word
 * is in the pool's bucket table). */
typedef struct {
    uint16_t prev;               /* +0x00 */
    uint16_t next;               /* +0x02 */
    uint16_t chain;              /* +0x04 */
    int16_t  bucket;             /* +0x06 */
    uint32_t unknown_0x08;       /* cleared when released */
} LinkEntry;
_Static_assert(sizeof(LinkEntry) == 12, "LinkEntry size");
_Static_assert(offsetof(LinkEntry, chain) == 0x04, "LinkEntry layout");
_Static_assert(offsetof(LinkEntry, bucket) == 0x06, "LinkEntry layout");

typedef struct {
    uint32_t links;              /* +0x00  LinkEntry[] */
    uint32_t bucket_tails;       /* +0x04  uint16_t[]: the last link of each bucket */
    uint8_t  unknown_0x08[8];
    uint16_t free_head;          /* +0x10 */
} LinkPool;
_Static_assert(offsetof(LinkPool, bucket_tails) == 0x04, "LinkPool layout");
_Static_assert(offsetof(LinkPool, free_head) == 0x10, "LinkPool layout");

/* 0x000F29B0: release the chain of links that starts at *head. Each link is taken
 * out of its bucket's list (its prev's next and its next's prev; when it was the
 * last, the bucket's tail becomes its prev), cleared, and pushed onto the pool's
 * free list. *head becomes -1. */
static void link_pool_release_chain(LinkPool *pool, uint16_t *head)
{
    LinkEntry *links = GUEST(LinkEntry, pool->links);
    uint16_t *tails = GUEST(uint16_t, pool->bucket_tails);
    uint16_t idx = *head;

    while (idx != LINK_NONE) {
        LinkEntry *e = &links[idx];
        uint16_t chain;
        if (e->prev != LINK_NONE)
            links[e->prev].next = e->next;
        if (e->next != LINK_NONE)
            links[e->next].prev = e->prev;
        else
            tails[e->bucket] = e->prev;
        chain = e->chain;
        e->unknown_0x08 = 0;
        e->chain = pool->free_head;
        pool->free_head = idx;
        idx = chain;
    }
    *head = LINK_NONE;
}

/* The writes depend on the links the release itself changes (two links of one
 * chain can be neighbours), so they are found by running the same steps on host
 * copies of the links it touches. More than LINK_SHADOW_MAX links, or more ranges
 * than the harness holds, and the call is not compared. */
#define LINK_SHADOW_MAX 20

typedef struct {
    uint16_t idx[LINK_SHADOW_MAX];
    LinkEntry e[LINK_SHADOW_MAX + 1];    /* [LINK_SHADOW_MAX] is scratch once full */
    int n;
    int full;
    uint16_t free_head;
    uint16_t buckets[LINK_SHADOW_MAX];
    int nbuckets;
} LinkShadow;

static LinkEntry *link_shadow_entry(LinkShadow *s, const LinkPool *pool, uint16_t idx)
{
    const LinkEntry *links = GUEST(const LinkEntry, pool->links);
    for (int i = 0; i < s->n; i++)
        if (s->idx[i] == idx)
            return &s->e[i];
    if (s->n >= LINK_SHADOW_MAX) {
        s->full = 1;
        return &s->e[LINK_SHADOW_MAX];
    }
    s->idx[s->n] = idx;
    s->e[s->n] = links[idx];
    return &s->e[s->n++];
}

static void link_shadow_bucket(LinkShadow *s, int16_t bucket)
{
    for (int i = 0; i < s->nbuckets; i++)
        if (s->buckets[i] == (uint16_t)bucket)
            return;
    if (s->nbuckets >= LINK_SHADOW_MAX) {
        s->full = 1;
        return;
    }
    s->buckets[s->nbuckets++] = (uint16_t)bucket;
}

static int link_pool_release_chain_ranges(GuestRange *out, int max, uint32_t pool_va,
                                          uint32_t head_va);

int lists_writes_link_pool_release_chain(GuestRange *out, int max)
{
    return link_pool_release_chain_ranges(out, max, g_ecx, guest_arg(0));
}

/* what releasing the chain at head_va to the pool at pool_va writes */
static int link_pool_release_chain_ranges(GuestRange *out, int max, uint32_t pool_va,
                                          uint32_t head_va)
{
    const LinkPool *pool = GUEST(const LinkPool, pool_va);
    LinkShadow s;
    uint16_t cur = *GUEST(uint16_t, head_va);
    int n;

    memset(&s, 0, sizeof s);
    s.free_head = pool->free_head;
    while (cur != LINK_NONE && !s.full) {
        LinkEntry *e = link_shadow_entry(&s, pool, cur);
        uint16_t chain;
        if (e->prev != LINK_NONE)
            link_shadow_entry(&s, pool, e->prev)->next = e->next;
        if (e->next != LINK_NONE)
            link_shadow_entry(&s, pool, e->next)->prev = e->prev;
        else
            link_shadow_bucket(&s, e->bucket);
        chain = e->chain;
        e->chain = s.free_head;
        s.free_head = cur;
        cur = chain;
    }
    if (s.full)
        return -1;

    n = add_write_range(out, max, 0, head_va, 2);
    n = add_write_range(out, max, n, pool_va + offsetof(LinkPool, free_head), 2);
    {
        uint32_t links = pool->links, tails = pool->bucket_tails;
        for (int i = 0; i < s.n && n >= 0; i++)
            n = add_write_range(out, max, n, links + (uint32_t)s.idx[i] * sizeof(LinkEntry), sizeof(LinkEntry));
        for (int i = 0; i < s.nbuckets && n >= 0; i++)
            n = add_write_range(out, max, n, tails + (uint32_t)(int32_t)(int16_t)s.buckets[i] * 2u, 2);
    }
    return n;
}

/* Stdcall-like, ret 4 with the pool in ecx; one stack argument, the head word's
 * address. eax on return is that address, as the original leaves it. */
void lists_glue_link_pool_release_chain(void)
{
    uint32_t head = guest_arg(0);
    link_pool_release_chain(GUEST(LinkPool, g_ecx), GUEST(uint16_t, head));
    g_eax = head;
    guest_return(4);
}

/* A map of square cells: the pool above with a bucket for each cell, row by row. */
typedef struct {
    LinkPool pool;               /* +0x00  the unknown words at +0x08 are columns and rows */
    uint8_t  unknown_0x14[4];
    float    cells_per_unit;     /* +0x18 */
    float    origin_x, origin_y; /* +0x1C */
} CellMap;
typedef struct { uint8_t unknown_0x00[8]; int32_t columns, rows; } CellMapSize;
_Static_assert(offsetof(CellMap, cells_per_unit) == 0x18, "CellMap layout");
_Static_assert(offsetof(CellMap, origin_x) == 0x1C, "CellMap layout");
_Static_assert(offsetof(CellMapSize, columns) == 0x08, "CellMapSize layout");

typedef struct { float x, y, z, radius; } PlacedSphere;

/* what an object keeps of its place in a map: its chain of links and the cells they cover */
typedef struct {
    uint16_t first;              /* +0x00  LINK_NONE when it is in no cell */
    uint8_t  low_column, low_row;    /* +0x02 */
    uint8_t  end_column, end_row;    /* +0x04  one past the last */
} CellSpan;
_Static_assert(sizeof(CellSpan) == 6, "CellSpan layout");

typedef struct { int32_t low_column, low_row, end_column, end_row; } CellRect;

#define LINK_POOL_RELEASE_VA 0x000F29B0u /* thiscall (head of a chain) */
#define CELL_FLOOR_VA      0x000D41E0u
#define CELL_CEIL_VA       0x000D41C0u
#define CELL_TO_INTEGER_VA 0x00139AF0u   /* argument on the x87 */

/* how many cells in from the map's edge a coordinate is */
static int32_t cell_line(float cells, uint32_t rounding_va)
{
    uint32_t bits;
    memcpy(&bits, &cells, sizeof bits);
    guest_thiscall(rounding_va, 0, 1, &bits);                /* its result stays on the x87 */
    return (int32_t)guest_thiscall(CELL_TO_INTEGER_VA, 0, 0, NULL);
}

static int32_t cell_clamp(int32_t line, int32_t most)
{
    const int32_t at_least_0 = line <= 0 ? 0 : line;
    return at_least_0 > most ? most : at_least_0;
}

static CellRect cell_rect_clamp(const CellRect *r, const CellMapSize *size)
{
    return (CellRect){ cell_clamp(r->low_column, size->columns), cell_clamp(r->low_row, size->rows),
                       cell_clamp(r->end_column, size->columns), cell_clamp(r->end_row, size->rows) };
}

static bool cell_span_is(const CellSpan *span, const CellRect *r)
{
    return span->first != LINK_NONE && span->low_column == r->low_column && span->end_column == r->end_column
        && span->low_row == r->low_row && span->end_row == r->end_row;
}

/* a cell's bucket number: 16 bits, signed (kept) */
static int16_t cell_bucket(const CellMapSize *size, int32_t column, int32_t row)
{
    return (int16_t)(uint16_t)((uint32_t)size->columns * (uint32_t)row + (uint32_t)column);
}

/* Take a free link, put the object in it and the link at the end of a cell's list. The free
 * list is not checked for being empty (kept). Returns the link's number. */
static uint16_t cell_link_add(LinkPool *pool, int16_t bucket, uint32_t object, uint16_t chain)
{
    LinkEntry *links = GUEST(LinkEntry, pool->links);
    uint16_t *tails = GUEST(uint16_t, pool->bucket_tails);
    const uint16_t number = pool->free_head, last = tails[bucket];
    LinkEntry *link = &links[number];

    pool->free_head = link->chain;
    link->bucket = bucket;
    link->chain = chain;
    link->prev = last;
    link->next = LINK_NONE;
    link->unknown_0x08 = object;
    tails[bucket] = number;
    if (last != LINK_NONE)
        links[last].next = number;
    return number;
}

/* 0x000F2CE0: put an object in every cell of a map that its bounding sphere's square touches,
 * or move it there: nothing to do when the cells are the ones it is already in. The scene's
 * nodes and lamps are kept in two such maps, and the drawing pass looks only at the cells the
 * camera can see (0x000F2C30).
 *   low = floor((centre - radius - origin) x cells_per_unit),  end = ceil((centre + radius - ...)) */
static int32_t cell_map_place(uint32_t map_va, const PlacedSphere *s, uint32_t object, uint32_t span_va)
{
    CellMap *map = GUEST(CellMap, map_va);
    const CellMapSize *size = GUEST(const CellMapSize, map_va);
    CellSpan *span = GUEST(CellSpan, span_va);
    uint16_t chain = LINK_NONE;
    CellRect r;

    r.low_column = cell_line(((s->x - s->radius) - map->origin_x) * map->cells_per_unit, CELL_FLOOR_VA);
    r.low_row = cell_line(((s->y - s->radius) - map->origin_y) * map->cells_per_unit, CELL_FLOOR_VA);
    r.end_column = cell_line(((s->x + s->radius) - map->origin_x) * map->cells_per_unit, CELL_CEIL_VA);
    r.end_row = cell_line(((s->radius + s->y) - map->origin_y) * map->cells_per_unit, CELL_CEIL_VA);
    r = cell_rect_clamp(&r, size);
    if (cell_span_is(span, &r))
        return r.end_column;

    guest_thiscall(LINK_POOL_RELEASE_VA, map_va, 1, &span_va);
    for (int32_t row = r.low_row; row < r.end_row; row++)
        for (int32_t column = r.low_column; column < r.end_column; column++)
            chain = cell_link_add(&map->pool, cell_bucket(size, column, row), object, chain);
    *span = (CellSpan){ chain, (uint8_t)r.low_column, (uint8_t)r.low_row, (uint8_t)r.end_column, (uint8_t)r.end_row };
    return r.end_column;
}

/* thiscall (sphere, object, span); no result. The original keeps the end column in its first
 * argument (kept). */
void lists_glue_cell_map_place(void)
{
    const uint32_t entry = g_esp, sphere = guest_arg(0), object = guest_arg(1), span = guest_arg(2);
    int32_t end_column;
    g_esp = entry - 0x24u;
    end_column = cell_map_place(g_ecx, GUEST(const PlacedSphere, sphere), object, span);
    g_esp = entry;
    GUEST_U32(entry + 4u) = (uint32_t)end_column;
    guest_return(12);
}

/* the runtime's float to integer: the low half of a 64-bit answer */
static int32_t cell_integer(double line)
{
    return fabs(line) < 9.0e18 ? (int32_t)(uint32_t)(uint64_t)(int64_t)line : 0;
}

/* What is written besides the span: the links of the old chain with their neighbours and
 * buckets, then as many free links as there are new cells (the old chain's come first, the old
 * free list after them), the cells' buckets, and the last link of each. An old last link that
 * is itself released gives its place to its neighbour, which is already declared. */
static int cell_map_place_ranges(GuestRange *out, int max, int n, const CellMap *map, const CellMapSize *size,
                                 uint16_t old_chain, const CellRect *r)
{
    const LinkEntry *links = GUEST(const LinkEntry, map->pool.links);
    const uint16_t *tails = GUEST(const uint16_t, map->pool.bucket_tails);
    const uint32_t tails_va = map->pool.bucket_tails, links_va = map->pool.links, size_of_link = sizeof(LinkEntry);
    int32_t needed = (r->end_row > r->low_row && r->end_column > r->low_column)
        ? (r->end_row - r->low_row) * (r->end_column - r->low_column) : 0;

    for (uint16_t i = old_chain; i != LINK_NONE && n >= 0; i = links[i].chain, needed--) {
        n = add_write_range(out, max, n, links_va + i * size_of_link, size_of_link);
        n = add_write_range(out, max, n, tails_va + (uint32_t)(links[i].bucket * 2), 2);
        if (links[i].prev != LINK_NONE)
            n = add_write_range(out, max, n, links_va + links[i].prev * size_of_link, size_of_link);
        if (links[i].next != LINK_NONE)
            n = add_write_range(out, max, n, links_va + links[i].next * size_of_link, size_of_link);
    }
    for (uint16_t i = map->pool.free_head; needed > 0 && n >= 0; i = links[i].chain, needed--) {
        if (i == LINK_NONE)
            return -1;                  /* out of links: the original writes past the pool */
        n = add_write_range(out, max, n, links_va + i * size_of_link, size_of_link);
    }
    for (int32_t row = r->low_row; row < r->end_row && n >= 0; row++)
        for (int32_t column = r->low_column; column < r->end_column && n >= 0; column++) {
            const int16_t bucket = cell_bucket(size, column, row);
            n = add_write_range(out, max, n, tails_va + (uint32_t)(bucket * 2), 2);
            if (tails[bucket] != LINK_NONE)
                n = add_write_range(out, max, n, links_va + tails[bucket] * size_of_link, size_of_link);
        }
    return n;
}

int lists_writes_cell_map_place(GuestRange *out, int max)
{
    const CellMap *map = GUEST(const CellMap, g_ecx);
    const CellMapSize *size = GUEST(const CellMapSize, g_ecx);
    const PlacedSphere *s = GUEST(const PlacedSphere, guest_arg(0));
    const CellSpan *span = GUEST(const CellSpan, guest_arg(2));
    const float scale = map->cells_per_unit;
    CellRect r = {
        cell_integer(floor((double)(((s->x - s->radius) - map->origin_x) * scale))),
        cell_integer(floor((double)(((s->y - s->radius) - map->origin_y) * scale))),
        cell_integer(ceil((double)(((s->x + s->radius) - map->origin_x) * scale))),
        cell_integer(ceil((double)(((s->radius + s->y) - map->origin_y) * scale))),
    };
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));      /* its first argument */

    r = cell_rect_clamp(&r, size);
    if (cell_span_is(span, &r))
        return n;
    n = add_write_range(out, max, n, guest_arg(2), sizeof(CellSpan));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(CellMap, pool.free_head), 2);
    return cell_map_place_ranges(out, max, n, map, size, span->first, &r);
}

/* 0x00121CF0: sort a circular list of entries by the float at +0xB0 of each
 * entry's object, ascending (an insertion sort: the smallest of the rest is
 * moved in front of the first unsorted node). Strictly smaller wins, so ties
 * and NaNs keep their order. The list runs through a sentinel at its start and
 * has the node count at +0x10. */
typedef struct { uint8_t unknown_0x00[0xB0]; float sort_key; } SortKeyed;      /* +0xB0 */
typedef struct { uint32_t next, prev; uint8_t unknown_0x08[8]; uint32_t count; } SortList;   /* +0x10 */
_Static_assert(offsetof(SortKeyed, sort_key) == 0xB0, "SortKeyed layout");
_Static_assert(offsetof(SortList, count) == 0x10, "SortList layout");

static float entry_sort_key(uint32_t node)
{
    return GUEST(const SortKeyed, GUEST(const EntryNode, node)->entry)->sort_key;
}

static void entry_list_sort_ascending(uint32_t list_va)
{
    SortList *list = GUEST(SortList, list_va);
    uint32_t first_unsorted = list->next;
    for (uint32_t done = 1; (int32_t)(list->count - done) > 1; done++) {
        uint32_t smallest = first_unsorted;
        for (uint32_t n = GUEST(const EntryNode, first_unsorted)->next; n != list_va;
             n = GUEST(const EntryNode, n)->next)
            if (entry_sort_key(n) < entry_sort_key(smallest))
                smallest = n;
        if (smallest != first_unsorted) {
            EntryNode *s = GUEST(EntryNode, smallest);
            EntryNode *f = GUEST(EntryNode, first_unsorted);
            GUEST(EntryNode, s->next)->prev = s->prev;          /* unlink */
            GUEST(EntryNode, s->prev)->next = s->next;
            s->prev = f->prev;                                   /* link before first_unsorted */
            s->next = first_unsorted;
            GUEST(EntryNode, f->prev)->next = smallest;
            f->prev = smallest;
        }
        first_unsorted = GUEST(const EntryNode, smallest)->next;
    }
}

/* Takes one stack argument it never reads. eax is left as residue of the
 * last compare or link (callers ignore it): the row is RET_VOID. */
void lists_glue_entry_list_sort_ascending(void)
{
    entry_list_sort_ascending(g_ecx);
    guest_return(4);
}

/* The sentinel and every node's links: the sort only rewrites next/prev. */
int lists_writes_entry_list_sort_ascending(GuestRange *out, int max)
{
    uint32_t list = g_ecx;
    int n = add_write_range(out, max, 0, list, sizeof(uint32_t) * 2);
    uint32_t limit = GUEST_U32(list + (uint32_t)offsetof(SortList, count));
    uint32_t node = GUEST_U32(list);
    for (uint32_t i = 0; i < limit + 2 && node != list && n >= 0; i++) {
        n = add_write_range(out, max, n, node, sizeof(uint32_t) * 2);
        node = GUEST_U32(node);
    }
    return n;
}

/* 0x000E2800: give the object's link chain (its head word at +0xD4) back to the
 * renderer's pool for its kind. The object's descriptor (+0x18) says which: flag 8
 * in its +0x18 uses the pool at +0x44 of the global's (0x250E60) +0xF0 object, kind 6
 * (its +0x10) the pool at +0x48; anything else, or no descriptor or no +0xF0
 * object, does nothing. The result is whatever is left in the result register:
 * the release's, or the descriptor / global pointer on the paths that skip it. */
#define SETTINGS_GLOBAL_VA 0x00250E60u
#define DESCRIPTOR_HAS_POOL_FLAG 8u
#define DESCRIPTOR_KIND_OTHER_POOL 6u

typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t pool_flagged;       /* +0x44  LinkPool * */
    uint32_t pool_kind6;         /* +0x48  LinkPool * */
} PoolSet;
typedef struct { uint8_t unknown_0x00[0xF0]; uint32_t pools; } PoolSettings;   /* +0xF0 */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    int32_t  kind;               /* +0x10 */
    uint8_t  unknown_0x14[4];
    uint8_t  flags;              /* +0x18 */
} PoolDescriptor;
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t descriptor;         /* +0x18 */
    uint8_t  unknown_0x1C[0xD4 - 0x1C];
    uint16_t link_head;          /* +0xD4  first link of the object's chain */
} PoolOwner;
_Static_assert(offsetof(PoolSet, pool_flagged) == 0x44, "PoolSet layout");
_Static_assert(offsetof(PoolSet, pool_kind6) == 0x48, "PoolSet layout");
_Static_assert(offsetof(PoolSettings, pools) == 0xF0, "PoolSettings layout");
_Static_assert(offsetof(PoolDescriptor, kind) == 0x10, "PoolDescriptor layout");
_Static_assert(offsetof(PoolDescriptor, flags) == 0x18, "PoolDescriptor layout");
_Static_assert(offsetof(PoolOwner, descriptor) == 0x18, "PoolOwner layout");
_Static_assert(offsetof(PoolOwner, link_head) == 0xD4, "PoolOwner layout");

/* Which pool the owner's descriptor selects; false when it selects none. */
static bool owner_pool_for(const PoolOwner *self, uint32_t pools_va, uint32_t *pool)
{
    const PoolSet *pools = GUEST(const PoolSet, pools_va);
    const PoolDescriptor *d = GUEST(const PoolDescriptor, self->descriptor);

    if (d->flags & DESCRIPTOR_HAS_POOL_FLAG) {
        *pool = pools->pool_flagged;
        return true;
    }
    if (d->kind == (int32_t)DESCRIPTOR_KIND_OTHER_POOL) {
        *pool = pools->pool_kind6;
        return true;
    }
    return false;
}

static uint32_t owner_release_links(uint32_t self_va)
{
    const PoolOwner *self = GUEST(const PoolOwner, self_va);
    uint32_t settings = GUEST_U32(SETTINGS_GLOBAL_VA);
    uint32_t pools_va = GUEST(const PoolSettings, settings)->pools;
    uint32_t head_va = self_va + (uint32_t)offsetof(PoolOwner, link_head);
    uint32_t pool;

    if (pools_va == 0)
        return settings;
    if (self->descriptor == 0)
        return 0;
    if (!owner_pool_for(self, pools_va, &pool))
        return self->descriptor;
    return guest_thiscall(0x000F29B0u, pool, 1, &head_va);
}

/* thiscall, no arguments; eax as described above */
void lists_glue_owner_release_links(void)
{
    g_eax = owner_release_links(g_ecx);
    guest_return(0);
}

/* the release's own ranges, for this owner's pool and chain head */
static int release_links_ranges_for(GuestRange *out, int max, uint32_t self_va)
{
    const PoolOwner *self = GUEST(const PoolOwner, self_va);
    uint32_t settings = GUEST_U32(SETTINGS_GLOBAL_VA);
    uint32_t pools_va = GUEST(const PoolSettings, settings)->pools;
    if (pools_va == 0 || self->descriptor == 0)
        return 0;
    uint32_t pool;

    if (!owner_pool_for(self, pools_va, &pool))
        return 0;
    return link_pool_release_chain_ranges(out, max, pool,
                                          self_va + (uint32_t)offsetof(PoolOwner, link_head));
}

int lists_writes_owner_release_links(GuestRange *out, int max)
{
    return release_links_ranges_for(out, max, g_ecx);
}

/* 0x0011A390: give every node of the owner's chain back to its pool and forget the
 * chain. The nodes are linked through +0x28 from the head; each is released (unlinked
 * from the pool's live list, pushed on its free list, as release_to_free_list does
 * for next pointers at +0x2C) and a node the pool does not hold is skipped. The
 * owner's head, current node and pool end up 0. */
#define CHAIN_POOL_NEXT_OFFSET 0x2Cu

typedef struct {
    uint32_t head;               /* +0x00  ChainNode * */
    uint32_t current;            /* +0x04  the node being released */
    uint32_t pool;               /* +0x08  ObjectPool * */
} ChainOwner;

typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t chain_next;         /* +0x28 */
    uint32_t pool_next;          /* +0x2C  the pool's live/free list link */
} ChainNode;
_Static_assert(offsetof(ChainNode, chain_next) == 0x28, "ChainNode layout");
_Static_assert(offsetof(ChainNode, pool_next) == CHAIN_POOL_NEXT_OFFSET, "ChainNode layout");

static void chain_release_all(ChainOwner *o)
{
    o->current = o->head;
    for (uint32_t node = o->head; node != 0; node = o->current) {
        uint32_t next = GUEST(const ChainNode, node)->chain_next;
        uint32_t prev;

        release_to_free_list_at(GUEST(ObjectPool, o->pool), node, CHAIN_POOL_NEXT_OFFSET, &prev);
        o->current = next;
    }
    o->head = 0;
    o->pool = 0;
}

/* thiscall, no arguments; the result register ends 0 */
void lists_glue_chain_release_all(void)
{
    chain_release_all(GUEST(ChainOwner, g_ecx));
    g_eax = 0;
    guest_return(0);
}

/* The owner's three words, the pool's list words, each chain node's link, and the
 * link of the nearest earlier node of the pool's list that is not in the chain (the
 * one a release re-points). */
#define CHAIN_WRITES_MAX 24

int lists_writes_chain_release_all(GuestRange *out, int max)
{
    const ChainOwner *o = GUEST(const ChainOwner, g_ecx);
    uint32_t nodes[CHAIN_WRITES_MAX];
    int count = 0, n;
    uint32_t last_kept = 0, last_declared = 0;

    n = add_write_range(out, max, 0, g_ecx, sizeof(ChainOwner));
    if (o->head == 0)
        return n;
    for (uint32_t node = o->head; node != 0; node = GUEST(const ChainNode, node)->chain_next) {
        if (count == CHAIN_WRITES_MAX)
            return -1;
        nodes[count++] = node;
    }
    n = add_write_range(out, max, n, o->pool + (uint32_t)offsetof(ObjectPool, live), 0x10);
    for (uint32_t p = GUEST(const ObjectPool, o->pool)->live; p != 0 && n >= 0; p = GUEST(const ChainNode, p)->pool_next) {
        bool in_chain = false;
        for (int i = 0; i < count; i++)
            in_chain = in_chain || nodes[i] == p;
        if (!in_chain) {
            last_kept = p;
        } else if (last_kept != 0 && last_kept != last_declared) {
            n = add_write_range(out, max, n, last_kept + CHAIN_POOL_NEXT_OFFSET, sizeof(uint32_t));
            last_declared = last_kept;
        }
    }
    for (int i = 0; i < count && n >= 0; i++)
        n = add_write_range(out, max, n, nodes[i] + CHAIN_POOL_NEXT_OFFSET, sizeof(uint32_t));
    return n;
}

/* 0x0011D100: the same as chain_release_all for owners whose nodes chain through +0x04 and
 * sit in the pool's lists through +0x08: give every node of the chain back to the pool
 * (a node the pool does not hold is skipped) and forget the chain. The owner's head,
 * current node and pool end up 0. */
typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t chain_next;         /* +0x04 */
    uint32_t pool_next;          /* +0x08  the pool's live/free list link */
} ChainNode04;
_Static_assert(offsetof(ChainNode04, chain_next) == 0x04, "ChainNode04 layout");
_Static_assert(offsetof(ChainNode04, pool_next) == 0x08, "ChainNode04 layout");

static void chain_release_to_pool(ChainOwner *o)
{
    o->current = o->head;
    for (uint32_t node = o->head; node != 0; node = o->current) {
        uint32_t next = GUEST(const ChainNode04, node)->chain_next;
        uint32_t prev;

        release_to_free_list_at(GUEST(ObjectPool, o->pool), node, offsetof(ChainNode04, pool_next), &prev);
        o->current = next;
    }
    o->head = 0;
    o->pool = 0;
}

/* thiscall, no arguments; the result register ends 0 */
void lists_glue_chain_release_to_pool(void)
{
    chain_release_to_pool(GUEST(ChainOwner, g_ecx));
    g_eax = 0;
    guest_return(0);
}

/* As chain_release_all: the owner's three words, the pool's list words, each chain node's
 * link, and the link of the nearest earlier live node that is not in the chain. */
int lists_writes_chain_release_to_pool(GuestRange *out, int max)
{
    const ChainOwner *o = GUEST(const ChainOwner, g_ecx);
    uint32_t nodes[CHAIN_WRITES_MAX];
    int count = 0, n;
    uint32_t last_kept = 0, last_declared = 0;

    n = add_write_range(out, max, 0, g_ecx, sizeof(ChainOwner));
    if (o->head == 0)
        return n;
    for (uint32_t node = o->head; node != 0; node = GUEST(const ChainNode04, node)->chain_next) {
        if (count == CHAIN_WRITES_MAX)
            return -1;
        nodes[count++] = node;
    }
    n = add_write_range(out, max, n, o->pool + (uint32_t)offsetof(ObjectPool, live),
                        (uint32_t)(sizeof(ObjectPool) - offsetof(ObjectPool, live)));
    for (uint32_t p = GUEST(const ObjectPool, o->pool)->live; p != 0 && n >= 0;
         p = GUEST(const ChainNode04, p)->pool_next) {
        bool in_chain = false;
        for (int i = 0; i < count; i++)
            in_chain = in_chain || nodes[i] == p;
        if (!in_chain) {
            last_kept = p;
        } else if (last_kept != 0 && last_kept != last_declared) {
            n = add_write_range(out, max, n, last_kept + (uint32_t)offsetof(ChainNode04, pool_next), sizeof(uint32_t));
            last_declared = last_kept;
        }
    }
    for (int i = 0; i < count && n >= 0; i++)
        n = add_write_range(out, max, n, nodes[i] + (uint32_t)offsetof(ChainNode04, pool_next), sizeof(uint32_t));
    return n;
}

/* 0x000E2680: set the links of a tree of nodes, a node's first child (+0x0C) and the chain
 * of siblings (+0x10) after it, all the way down. Each child gets the node as its parent
 * (+0x08); each sibling gets the node's own parent, and the node as its head (+0x14, kept:
 * every sibling points at the first, not at the one before it). */
typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint32_t parent;            /* +0x08 */
    uint32_t first_child;       /* +0x0C */
    uint32_t next_sibling;      /* +0x10 */
    uint32_t chain_head;        /* +0x14 */
} LinkTreeNode;
_Static_assert(offsetof(LinkTreeNode, parent) == 0x08, "LinkTreeNode layout");
_Static_assert(offsetof(LinkTreeNode, chain_head) == 0x14, "LinkTreeNode layout");

static void link_tree_fix(uint32_t node_va)
{
    LinkTreeNode *node = GUEST(LinkTreeNode, node_va);
    if (node->first_child != 0) {
        GUEST(LinkTreeNode, node->first_child)->parent = node_va;
        link_tree_fix(node->first_child);
    }
    for (uint32_t sib_va = node->next_sibling; sib_va != 0; sib_va = GUEST(LinkTreeNode, sib_va)->next_sibling) {
        LinkTreeNode *sib = GUEST(LinkTreeNode, sib_va);
        sib->parent = node->parent;
        sib->chain_head = node_va;
        if (sib->first_child != 0) {
            GUEST(LinkTreeNode, sib->first_child)->parent = sib_va;
            link_tree_fix(sib->first_child);
        }
    }
}

/* thiscall, no arguments. The result register ends 0 on every path (the last thing it
 * holds is a null child, or the result of the recursion). */
void lists_glue_link_tree_fix(void)
{
    link_tree_fix(g_ecx);
    g_eax = 0;
    guest_return(0);
}

/* the links of every node in the tree: the node's own link words, down the whole tree */
static int link_tree_ranges(GuestRange *out, int max, int n, uint32_t node_va)
{
    const LinkTreeNode *node = GUEST(const LinkTreeNode, node_va);
    n = add_write_range(out, max, n, node_va + (uint32_t)offsetof(LinkTreeNode, parent),
                        (uint32_t)(sizeof(LinkTreeNode) - offsetof(LinkTreeNode, parent)));
    if (n >= 0 && node->first_child != 0)
        n = link_tree_ranges(out, max, n, node->first_child);
    for (uint32_t sib = node->next_sibling; sib != 0 && n >= 0; sib = GUEST(const LinkTreeNode, sib)->next_sibling) {
        n = add_write_range(out, max, n, sib + (uint32_t)offsetof(LinkTreeNode, parent),
                            (uint32_t)(sizeof(LinkTreeNode) - offsetof(LinkTreeNode, parent)));
        if (n >= 0 && GUEST(const LinkTreeNode, sib)->first_child != 0)
            n = link_tree_ranges(out, max, n, GUEST(const LinkTreeNode, sib)->first_child);
    }
    return n;
}

int lists_writes_link_tree_fix(GuestRange *out, int max)
{
    return link_tree_ranges(out, max, 0, g_ecx);
}

/* 0x000E7A30: take a chain of entries (linked by 16-bit indices through each entry's +0x34,
 * ending at a negative index; the chain's first index is read through the first argument)
 * and push them one by one on the front of the owner's own doubly linked list (head index
 * at +0x0E, count at +0x0C). Each entry's payload (+0x30) is cleared, its previous link
 * (+0x36) set to none, its next link to the old head, and the old head's previous to it.
 * The first argument ends up holding the chain's end; the second is set to -1. Returns
 * whether there was anything to move. */
#define ENTRY_NONE  (-1)

typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t payload;            /* +0x30 */
    int16_t  next;               /* +0x34 */
    int16_t  previous;           /* +0x36 */
} IndexedEntry;
_Static_assert(sizeof(IndexedEntry) == 0x38, "IndexedEntry layout");
_Static_assert(offsetof(IndexedEntry, next) == 0x34, "IndexedEntry layout");

typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t entries;            /* +0x04  IndexedEntry[] */
    uint8_t  unknown_0x08[4];
    uint16_t count;              /* +0x0C */
    int16_t  head;               /* +0x0E */
} IndexedEntryList;
_Static_assert(offsetof(IndexedEntryList, entries) == 0x04, "IndexedEntryList layout");
_Static_assert(offsetof(IndexedEntryList, count) == 0x0C, "IndexedEntryList layout");
_Static_assert(offsetof(IndexedEntryList, head) == 0x0E, "IndexedEntryList layout");

static bool entry_list_take_chain(IndexedEntryList *list, int16_t *chain, int16_t *end_marker)
{
    IndexedEntry *entries = GUEST(IndexedEntry, list->entries);
    bool moved = *chain >= 0;

    while (*chain >= 0) {
        int16_t index = *chain;
        entries = GUEST(IndexedEntry, list->entries);
        int16_t next_in_chain = entries[index].next;
        int16_t old_head = list->head;
        if (old_head >= 0)
            entries[old_head].previous = index;
        entries = GUEST(IndexedEntry, list->entries);
        entries[index].next = old_head;
        entries[index].previous = ENTRY_NONE;
        entries[index].payload = 0;
        list->head = *chain;
        *chain = next_in_chain;
        list->count++;
    }
    if (moved)
        *end_marker = ENTRY_NONE;
    return moved;
}

/* thiscall, (pointer to the chain's first index, pointer to the end marker); ret 8; eax is the
 * second pointer when anything moved, the first when not */
void lists_glue_entry_list_take_chain(void)
{
    uint32_t chain_va = guest_arg(0), end_va = guest_arg(1);
    bool moved = entry_list_take_chain(GUEST(IndexedEntryList, g_ecx), GUEST(int16_t, chain_va), GUEST(int16_t, end_va));
    g_eax = moved ? end_va : chain_va;
    guest_return(8);
}

int lists_writes_entry_list_take_chain(GuestRange *out, int max)
{
    const IndexedEntryList *list = GUEST(const IndexedEntryList, g_ecx);
    const IndexedEntry *entries = GUEST(const IndexedEntry, list->entries);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(IndexedEntryList, count), 2 * sizeof(uint16_t));
    n = add_write_range(out, max, n, guest_arg(0), sizeof(int16_t));
    n = add_write_range(out, max, n, guest_arg(1), sizeof(int16_t));
    if (list->head >= 0)
        n = add_write_range(out, max, n, list->entries + (uint32_t)list->head * (uint32_t)sizeof(IndexedEntry)
                                         + (uint32_t)offsetof(IndexedEntry, previous), sizeof(int16_t));
    for (int16_t i = *GUEST(const int16_t, guest_arg(0)); i >= 0 && n >= 0; i = entries[i].next)
        n = add_write_range(out, max, n, list->entries + (uint32_t)i * (uint32_t)sizeof(IndexedEntry)
                                         + (uint32_t)offsetof(IndexedEntry, payload),
                            (uint32_t)(sizeof(IndexedEntry) - offsetof(IndexedEntry, payload)));
    return n;
}

/* 0x000E7B80: empty a placeable target: its point and scale become 0 and its placed matrix is
 * set from them (0x000D6B40), then its chain of entries goes back to the list that owns them
 * (0x000E7A30) and its entry count becomes 0. Returns what the last call returns. */
#define PLACED_MATRIX_SET_VA 0x000D6B40u
#define TAKE_CHAIN_VA        0x000E7A30u

typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t list;               /* +0x40  IndexedEntryList * */
    uint32_t point[4];           /* +0x44  position, scale (float bits) */
    uint32_t matrix[15];         /* +0x54  the placed matrix: rows of four, then three scales */
    uint8_t  unknown_0x90[8];
    int16_t  chain_first;        /* +0x98 */
    int16_t  chain_end;          /* +0x9A */
    uint16_t entry_count;        /* +0x9C */
} ChainHolder;
_Static_assert(offsetof(ChainHolder, point) == 0x44, "ChainHolder layout");
_Static_assert(offsetof(ChainHolder, matrix) == 0x54, "ChainHolder layout");
_Static_assert(offsetof(ChainHolder, chain_first) == 0x98, "ChainHolder layout");
_Static_assert(offsetof(ChainHolder, entry_count) == 0x9C, "ChainHolder layout");

static uint32_t chain_holder_empty(uint32_t self)
{
    ChainHolder *h = GUEST(ChainHolder, self);
    uint32_t point_va = self + (uint32_t)offsetof(ChainHolder, point);
    uint32_t chain[2] = { self + (uint32_t)offsetof(ChainHolder, chain_first),
                          self + (uint32_t)offsetof(ChainHolder, chain_end) };
    uint32_t result;

    for (int i = 0; i < 4; i++)
        h->point[i] = 0;
    guest_thiscall(PLACED_MATRIX_SET_VA, self + (uint32_t)offsetof(ChainHolder, matrix), 1, &point_va);
    result = guest_thiscall(TAKE_CHAIN_VA, h->list, 2, chain);
    h->entry_count = 0;
    return result;
}

/* thiscall, no arguments; plain ret; eax = the last call's. One saved register sits below the
 * entry esp when the calls are made. */
void lists_glue_chain_holder_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = chain_holder_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The holder from its point to its matrix's end and its three chain words; then what
 * 0x000E7A30 writes for this list and chain: the list's count and head, the old head's
 * previous link, and the payload and links of every entry of the chain (its own links,
 * walked from the entry state; a chain longer than the harness holds gives -1). */
int lists_writes_chain_holder_empty(GuestRange *out, int max)
{
    const ChainHolder *h = GUEST(const ChainHolder, g_ecx);
    const IndexedEntryList *list = GUEST(const IndexedEntryList, h->list);
    const IndexedEntry *entries = GUEST(const IndexedEntry, list->entries);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ChainHolder, point),
                            sizeof h->point + sizeof h->matrix);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ChainHolder, chain_first), 3 * sizeof(uint16_t));
    if (h->chain_first < 0)
        return n;                        /* an empty chain: the list is not touched */
    n = add_write_range(out, max, n, h->list + (uint32_t)offsetof(IndexedEntryList, count), 2 * sizeof(uint16_t));
    if (list->head >= 0)
        n = add_write_range(out, max, n, list->entries + (uint32_t)list->head * (uint32_t)sizeof(IndexedEntry)
                                         + (uint32_t)offsetof(IndexedEntry, previous), sizeof(int16_t));
    for (int16_t i = h->chain_first; i >= 0 && n >= 0; i = entries[i].next)
        n = add_write_range(out, max, n, list->entries + (uint32_t)i * (uint32_t)sizeof(IndexedEntry)
                                         + (uint32_t)offsetof(IndexedEntry, payload),
                            (uint32_t)(sizeof(IndexedEntry) - offsetof(IndexedEntry, payload)));
    return n;
}

/* 0x000E7B30: destructor of the class with the vtable at 0x00234F9C: hand the entries it
 * still holds back to the list it took them from (0x000E7A30), free its own block, if any,
 * and become the base class (vtable 0x0023407C). Returns what the free left, or the null
 * pointer. */
#define VTABLE_234F9C            0x00234F9Cu
#define VTABLE_234F9C_BASE       0x0023407Cu
#define ENTRY_LIST_TAKE_CHAIN_VA 0x000E7A30u

typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x3C];
    uint32_t entry_list;         /* +0x40  IndexedEntryList */
    uint8_t  unknown_0x44[0x4C];
    uint32_t block;              /* +0x90  owned */
    uint32_t zero_0x94;          /* +0x94  cleared with it: a count or a size, not known */
    int16_t  chain;              /* +0x98  first entry held, -1 for none */
    int16_t  chain_end;          /* +0x9A */
} EntryChainOwner;
_Static_assert(offsetof(EntryChainOwner, entry_list) == 0x40, "EntryChainOwner layout");
_Static_assert(offsetof(EntryChainOwner, block) == 0x90, "EntryChainOwner layout");
_Static_assert(offsetof(EntryChainOwner, chain_end) == 0x9A, "EntryChainOwner layout");

static uint32_t entry_chain_owner_destroy(uint32_t self)
{
    EntryChainOwner *o = GUEST(EntryChainOwner, self);
    uint32_t chain_and_end[2] = { self + (uint32_t)offsetof(EntryChainOwner, chain),
                                  self + (uint32_t)offsetof(EntryChainOwner, chain_end) };
    uint32_t result = 0;
    o->vtable = VTABLE_234F9C;
    guest_thiscall(ENTRY_LIST_TAKE_CHAIN_VA, o->entry_list, 2, chain_and_end);
    if (o->block)
        result = game_free(o->block);
    o->block = 0;
    o->zero_0x94 = 0;
    o->vtable = VTABLE_234F9C_BASE;
    return result;
}

/* thiscall; plain ret */
void lists_glue_entry_chain_owner_destroy(void)
{
    g_eax = entry_chain_owner_destroy(g_ecx);
    guest_return(0);
}

/* The object's own words, the list and every entry handed back (the chain is walked as
 * the entry state has it, which is what the move follows), then the free. */
int lists_writes_entry_chain_owner_destroy(GuestRange *out, int max)
{
    const EntryChainOwner *o = GUEST(const EntryChainOwner, g_ecx);
    const IndexedEntryList *list = GUEST(const IndexedEntryList, o->entry_list);
    const uint32_t entry_size = (uint32_t)sizeof(IndexedEntry);
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(EntryChainOwner, block),
                        (uint32_t)(sizeof *o - offsetof(EntryChainOwner, block)));
    if (o->chain >= 0) {
        n = add_write_range(out, max, n, o->entry_list, (uint32_t)sizeof *list);
        if (list->head >= 0)
            n = add_write_range(out, max, n, list->entries + (uint32_t)list->head * entry_size, entry_size);
    }
    for (int16_t i = o->chain; i >= 0 && n >= 0; i = GUEST(const IndexedEntry, list->entries)[i].next)
        n = add_write_range(out, max, n, list->entries + (uint32_t)i * entry_size, entry_size);
    return memory_free_writes(out, max, n, o->block);
}

/* 0x000F5B70: the deleting destructor of that class: destroy it, then free the object if
 * asked. Returns the object. */
#define ENTRY_CHAIN_OWNER_DESTROY_VA 0x000E7B30u

static uint32_t entry_chain_owner_delete(uint32_t self, uint32_t flags)
{
    guest_thiscall(ENTRY_CHAIN_OWNER_DESTROY_VA, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* thiscall, one stack argument (the delete flags); ret 4; the object */
void lists_glue_entry_chain_owner_delete(void)
{
    g_eax = entry_chain_owner_delete(g_ecx, guest_arg(0));
    guest_return(4);
}

/* What the destructor writes (its object is this one, still in ecx), then its block's free
 * and the object's worked out together. */
int lists_writes_entry_chain_owner_delete(GuestRange *out, int max)
{
    uint32_t object = guest_arg(0) & DELETE_FREES_OBJECT ? g_ecx : 0;
    int n = lists_writes_entry_chain_owner_destroy(out, max);
    return memory_free_two_writes(out, max, n, GUEST(const EntryChainOwner, g_ecx)->block, object);
}

/* 0x0003C2F0: once a frame, take the frame time off every entry of a list of remembered ids
 * (time_left -= dt) and drop the entries that have run out: unlink, count down, free. An
 * entry is made by 0x0003C370, which adds an id with a random lifetime or counts a
 * second sight of one already there. Only a time below zero drops an entry; exactly zero
 * and NaN stay. */
typedef struct {
    uint32_t next;               /* +0x00  IdTimerLink * */
    uint32_t prev;               /* +0x04 */
    uint32_t entry;              /* +0x08  IdTimer *, the entry this link sits in */
} IdTimerLink;

typedef struct {
    IdTimerLink link;
    uint32_t unknown_0x0C[2];
    uint32_t id;                 /* +0x14 */
    float    time_left;          /* +0x18 */
    uint32_t seen;               /* +0x1C  times added */
} IdTimer;
_Static_assert(offsetof(IdTimer, time_left) == 0x18, "IdTimer layout");

typedef struct {
    IdTimerLink ends;            /* +0x00  first and last; the ring closes here */
    uint32_t link_offset;        /* +0x0C  where the link sits in an entry */
    uint32_t count;              /* +0x10 */
} IdTimerRing;

typedef struct {
    uint32_t    vtable;          /* 0x00228B88 */
    IdTimerRing ring;            /* +0x04 */
} IdTimerList;
_Static_assert(offsetof(IdTimerList, ring) == 0x04, "IdTimerList layout");
_Static_assert(offsetof(IdTimerRing, count) == 0x10, "IdTimerRing layout");

/* time_left - dt, as the x87 holds it: not yet rounded to a stored float. */
static double id_timer_after(uint32_t entry_va, float dt)
{
    return x87_sub(GUEST(const IdTimer, entry_va)->time_left, dt);
}

static bool id_timer_ran_out(double left)
{
    return left < *GUEST(const float, GAME_FLOAT_0_VA);
}

static void id_timer_list_age(uint32_t list_va, float dt)
{
    uint32_t ring_va = list_va + (uint32_t)offsetof(IdTimerList, ring);
    IdTimerRing *ring = GUEST(IdTimerRing, ring_va);
    uint32_t link_va = ring->ends.next;
    while (link_va != ring_va) {
        IdTimerLink *link = GUEST(IdTimerLink, link_va);
        uint32_t entry_va = link->entry;
        double left = id_timer_after(entry_va, dt);
        GUEST(IdTimer, entry_va)->time_left = (float)left;
        uint32_t next = link->next;
        if (id_timer_ran_out(left)) {
            uint32_t entry = link->entry, prev = link->prev;
            GUEST(IdTimerLink, prev)->next = next;
            GUEST(IdTimerLink, next)->prev = prev;
            link->next = 0;
            link->prev = 0;
            link->entry = 0;
            ring->count--;
            game_free(entry);
        }
        link_va = next;
    }
}

/* thiscall, one argument (a float, passed as its bits); ret 4. The only caller loads the
 * result register again at once: what the last compare or free left there is residue. */
void lists_glue_id_timer_list_age(void)
{
    uint32_t bits = guest_arg(0);
    float dt;
    memcpy(&dt, &bits, sizeof dt);
    id_timer_list_age(g_ecx, dt);
    guest_return(4);
}

/* The list's head, every entry's link and time, and the frees of the entries whose time is
 * below zero after this frame, worked out together (memory_free_many_writes). A list
 * longer than ID_TIMERS_MAX gives -1. */
#define ID_TIMERS_MAX 128
int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);

int lists_writes_id_timer_list_age(GuestRange *out, int max)
{
    uint32_t ring_va = g_ecx + (uint32_t)offsetof(IdTimerList, ring), bits = guest_arg(0);
    uint32_t dropped[ID_TIMERS_MAX];
    int n = add_write_range(out, max, 0, ring_va, (uint32_t)sizeof(IdTimerRing)), entries = 0, drops = 0;
    float dt;
    memcpy(&dt, &bits, sizeof dt);
    for (uint32_t va = GUEST(const IdTimerRing, ring_va)->ends.next; va != ring_va;
         va = GUEST(const IdTimerLink, va)->next) {
        uint32_t entry_va = GUEST(const IdTimerLink, va)->entry;
        if (++entries > ID_TIMERS_MAX)
            return -1;
        n = add_write_range(out, max, n, va, (uint32_t)sizeof(IdTimerLink));
        n = add_write_range(out, max, n, entry_va + (uint32_t)offsetof(IdTimer, time_left), (uint32_t)sizeof(float));
        if (id_timer_ran_out(id_timer_after(entry_va, dt)))
            dropped[drops++] = entry_va;
    }
    return drops ? memory_free_many_writes(out, max, n, dropped, drops) : n;
}

/* 0x000D9120: sort a chain of 8-byte records by their first `passes` key bytes. The records
 * are linked by the 16-bit index at +0x06 (0xFFFF ends a chain) and the chain starts at
 * record 0. It is a stable radix sort, one byte per pass, byte 0 first (so the last byte
 * ends up the most significant): each pass deals the records into 256 buckets by that byte
 * (appending to the bucket's tail) and joins the buckets, highest byte last in the chain
 * from the back, into one chain again. Only the link words change. Returns the first record
 * of the sorted chain (0xFFFF for an empty one). */
#define RECORD_CHAIN_END   0xFFFFu
#define RADIX_BUCKETS      256

typedef struct {
    uint8_t  key[6];             /* the key bytes (a pass past byte 5 reads into the next record: kept) */
    uint16_t next;               /* +0x06 */
} ChainRecord;
_Static_assert(sizeof(ChainRecord) == 8, "ChainRecord size");
_Static_assert(offsetof(ChainRecord, next) == 6, "ChainRecord layout");

static uint16_t chain_radix_sort(uint32_t records_va, uint32_t passes)
{
    ChainRecord *records = GUEST(ChainRecord, records_va);
    const uint8_t *bytes = GUEST(const uint8_t, records_va);
    uint16_t head[RADIX_BUCKETS], tail[RADIX_BUCKETS];
    uint16_t first = 0;

    for (uint32_t pass = 0; pass < passes; pass++) {
        memset(head, 0xFF, sizeof head);
        for (uint16_t i = first; i != RECORD_CHAIN_END; ) {
            uint8_t key = bytes[(uint32_t)i * (uint32_t)sizeof(ChainRecord) + pass];
            if (head[key] == RECORD_CHAIN_END)
                head[key] = i;
            else
                records[tail[key]].next = i;
            tail[key] = i;
            i = records[i].next;
        }
        first = RECORD_CHAIN_END;
        for (int key = RADIX_BUCKETS - 1; key >= 0; key--)
            if (head[key] != RECORD_CHAIN_END) {
                records[tail[key]].next = first;
                first = head[key];
                head[key] = RECORD_CHAIN_END;
            }
    }
    return first;
}

/* thiscall with the pass count in dl (the compiler's own convention); no stack arguments.
 * The result is the low half of eax; the high half is all ones (the original's leftover). */
void lists_glue_chain_radix_sort(void)
{
    g_eax = 0xFFFF0000u | chain_radix_sort(g_ecx, g_edx & 0xFFu);
    guest_return(0);
}

/* only the link words change, and only of the records on the chain from record 0: declare the
 * records up to the highest index on it */
int lists_writes_chain_radix_sort(GuestRange *out, int max)
{
    const ChainRecord *records = GUEST(const ChainRecord, g_ecx);
    uint32_t highest = 0, steps = 0;
    for (uint16_t i = 0; i != RECORD_CHAIN_END && steps < 0x10000u; i = records[i].next, steps++)
        if (i > highest)
            highest = i;
    if (steps >= 0x10000u)
        return -1;
    return add_write_range(out, max, 0, g_ecx, (highest + 1u) * (uint32_t)sizeof(ChainRecord));
}

/* ---------------------------------------------------------------- a pool of nodes on a live list */

/* A node of the owner's pool: seven values the caller gives, a cleared word and an empty
 * list of its own (a sentinel pointing at itself). Only the layout the routine writes is known. */
typedef struct {
    uint32_t free_next;          /* +0x00  the next free node while free; 0 once taken */
    uint32_t value[5];           /* +0x04 */
    uint32_t cleared_0x18;       /* +0x18 */
    uint32_t value_5, value_6;   /* +0x1C, +0x20 */
    uint32_t own_list_next, own_list_prev, own_list_unknown;   /* +0x24 */
} PoolNode;
_Static_assert(offsetof(PoolNode, own_list_next) == 0x24, "PoolNode layout");
_Static_assert(sizeof(PoolNode) == 0x30, "PoolNode layout");

typedef struct {
    uint8_t  unknown_0x0000[0x13C0];
    int32_t  taken;              /* +0x13C0  nodes taken */
    int32_t  capacity;           /* +0x13C4 */
    uint8_t  unknown_0x13C8[0x0C];
    uint32_t free_nodes;         /* +0x13D4  PoolNode *, chained through free_next */
    uint8_t  unknown_0x13D8[0x19D8 - 0x13D8];
    IntrusiveList live;          /* +0x19D8  the taken nodes, linked at the list's link offset */
} NodePoolOwner;
_Static_assert(offsetof(NodePoolOwner, taken) == 0x13C0, "NodePoolOwner layout");
_Static_assert(offsetof(NodePoolOwner, free_nodes) == 0x13D4, "NodePoolOwner layout");
_Static_assert(offsetof(NodePoolOwner, live) == 0x19D8, "NodePoolOwner layout");

/* 0x000DF010: take a node from the pool's free chain, fill it with the seven values, and link
 * it at the tail of the live list. Returns the node, or 0 when the pool is used up. */
static uint32_t pool_take_node(uint32_t owner_va, const uint32_t *value)
{
    NodePoolOwner *owner = GUEST(NodePoolOwner, owner_va);
    uint32_t node_va;
    PoolNode *node;

    if (owner->taken == owner->capacity)
        return 0;
    owner->taken++;
    node_va = owner->free_nodes;
    node = GUEST(PoolNode, node_va);
    owner->free_nodes = node->free_next;
    for (int i = 0; i < 5; i++)
        node->value[i] = value[i];
    node->value_5 = value[5];
    node->value_6 = value[6];
    node->free_next = 0;
    node->cleared_0x18 = 0;
    node->own_list_next = node_va + (uint32_t)offsetof(PoolNode, own_list_next);
    node->own_list_prev = node->own_list_next;
    node->own_list_unknown = 0;
    intrusive_append(owner_va + (uint32_t)offsetof(NodePoolOwner, live), node_va);
    return node_va;
}

/* thiscall, seven values; ret 28 */
void lists_glue_pool_take_node(void)
{
    uint32_t value[7];
    uint32_t owner = g_ecx;
    for (unsigned i = 0; i < 7; i++)
        value[i] = guest_arg(i);
    g_eax = pool_take_node(owner, value);
    guest_return(28);
}

/* The node (whole), the owner's two fields, the live list's tail link and the node's link
 * (wherever the list's link offset puts it). Nothing when the pool is used up. */
int lists_writes_pool_take_node(GuestRange *out, int max)
{
    const NodePoolOwner *owner = GUEST(const NodePoolOwner, g_ecx);
    int n;

    if (owner->taken == owner->capacity)
        return 0;
    n = add_write_range(out, max, 0, owner->free_nodes, sizeof(PoolNode));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(NodePoolOwner, taken), sizeof(int32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(NodePoolOwner, free_nodes), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(NodePoolOwner, live), sizeof(IntrusiveList));
    n = add_write_range(out, max, n, owner->live.prev, sizeof(IntrusiveLink));
    return add_write_range(out, max, n, owner->free_nodes + owner->live.link_offset, sizeof(IntrusiveLink));
}

/* ---------------------------------------------------------------- the flag of a listed kind */

/* The record an object's kind reference leads to; only its key is known. */
typedef struct { uint32_t unknown_0x00; uint32_t key; } ObjectKind;
typedef struct { uint32_t kind; } ObjectKindRef;      /* the pointer the object's +0x28 holds leads here */
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t kind_ref;           /* +0x28  ObjectKindRef * */
    uint8_t  unknown_0x2C[0xD0 - 0x2C];
    uint32_t flags;              /* +0xD0 */
} ListedObject;
_Static_assert(offsetof(ListedObject, kind_ref) == 0x28, "ListedObject layout");
_Static_assert(offsetof(ListedObject, flags) == 0xD0, "ListedObject layout");

typedef struct {
    uint32_t unknown_0x00;
    int32_t  count;              /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t objects;            /* +0x0C  ListedObject *[count] */
} ListedObjects;
_Static_assert(offsetof(ListedObjects, objects) == 0x0C, "ListedObjects layout");

#define LISTED_OBJECT_FLAG_BIT 2

/* 0x00110A70: the flag bit (bit 2 of +0xD0) of the first listed object whose kind has the key;
 * true as well when no listed object has that kind. */
static bool listed_kind_flag_or_absent(const ListedObjects *list, uint32_t key)
{
    for (int32_t i = 0; i < list->count; i++) {
        const ListedObject *object = GUEST(const ListedObject, GUEST(const uint32_t, list->objects)[i]);
        const ObjectKindRef *ref = GUEST(const ObjectKindRef, object->kind_ref);
        if (GUEST(const ObjectKind, ref->kind)->key == key)
            return (object->flags >> LISTED_OBJECT_FLAG_BIT) & 1;
    }
    return true;
}

/* thiscall, (key); ret 4; the callers read al only */
void lists_glue_listed_kind_flag_or_absent(void)
{
    bool v = listed_kind_flag_or_absent(GUEST(const ListedObjects, g_ecx), guest_arg(0));
    g_eax = (g_eax & ~0xFFu) | (v ? 1u : 0u);
    guest_return(4);
}

/* 0x0011AAA0: set the four-dword tint (a colour, copied bit for bit) of a group and of every
 * element its members list: the group keeps it at +0xEC and sets the low two bits of its flags;
 * each member (an array of pointers at +0xD0, member_count of them) holds a list of links, each
 * pointing at an element whose tint is at +0x60. The member's cursor (+0x20) follows the walk
 * and ends at 0. Returns the member count. */
typedef struct { uint32_t value[4]; } Tint4;
typedef struct { uint32_t element; uint32_t next; } ElementLink;
typedef struct { uint8_t unknown_0x00[0x60]; Tint4 tint; } TintedElement;      /* +0x60 */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t first_link;         /* +0x1C  ElementLink * */
    uint32_t cursor;             /* +0x20  ElementLink * */
} TintMember;
typedef struct {
    uint8_t  unknown_0x00[0xC8];
    int32_t  member_count;       /* +0xC8 */
    uint32_t unknown_0xCC;
    uint32_t members;            /* +0xD0  guest addresses of TintMember[member_count] */
    uint8_t  unknown_0xD4[0xEC - 0xD4];
    Tint4    tint;               /* +0xEC */
    uint8_t  unknown_0xFC[0x110 - 0xFC];
    uint32_t flags;              /* +0x110 */
} TintGroup;
_Static_assert(offsetof(TintedElement, tint) == 0x60, "TintedElement layout");
_Static_assert(offsetof(TintMember, cursor) == 0x20, "TintMember layout");
_Static_assert(offsetof(TintGroup, member_count) == 0xC8, "TintGroup layout");
_Static_assert(offsetof(TintGroup, members) == 0xD0, "TintGroup layout");
_Static_assert(offsetof(TintGroup, tint) == 0xEC, "TintGroup layout");
_Static_assert(offsetof(TintGroup, flags) == 0x110, "TintGroup layout");
#define TINT_FLAGS_SET 3u

static int32_t tint_group_set(TintGroup *group, uint32_t tint_va)
{
    const Tint4 *tint = GUEST(const Tint4, tint_va);

    group->tint = *tint;
    group->flags |= TINT_FLAGS_SET;
    for (int32_t i = 0; i < group->member_count; i++) {
        TintMember *member = GUEST(TintMember, GUEST(const uint32_t, group->members)[i]);
        member->cursor = member->first_link;
        while (member->cursor) {
            uint32_t element = GUEST(const ElementLink, member->cursor)->element;
            if (element)
                GUEST(TintedElement, element)->tint = *tint;
            member->cursor = GUEST(const ElementLink, member->cursor)->next;
        }
    }
    return group->member_count;
}

/* thiscall, (tint by pointer); ret 4; eax = the member count */
void lists_glue_tint_group_set(void)
{
    g_eax = (uint32_t)tint_group_set(GUEST(TintGroup, g_ecx), guest_arg(0));
    guest_return(4);
}

/* the group's tint and flags, and for each member its cursor and the tint of each element on
 * its list (walked from the entry state); -1 when that is more than the harness holds */
int lists_writes_tint_group_set(GuestRange *out, int max)
{
    const TintGroup *group = GUEST(const TintGroup, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(TintGroup, tint), sizeof(Tint4));

    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(TintGroup, flags), sizeof(uint32_t));
    for (int32_t i = 0; i < group->member_count && n >= 0; i++) {
        uint32_t member_va = GUEST_U32(group->members + (uint32_t)i * (uint32_t)sizeof(uint32_t));
        const TintMember *member = GUEST(const TintMember, member_va);

        n = add_write_range(out, max, n, member_va + (uint32_t)offsetof(TintMember, cursor), sizeof(uint32_t));
        for (uint32_t link = member->first_link; link && n >= 0; link = GUEST(const ElementLink, link)->next)
            if (GUEST(const ElementLink, link)->element)
                n = add_write_range(out, max, n,
                                    GUEST(const ElementLink, link)->element + (uint32_t)offsetof(TintedElement, tint),
                                    sizeof(Tint4));
    }
    return n;
}

/* 0x00093C10: set an object to its starting state (its first two words point at itself, a
 * 1.0 in four floats, nine halves of 1, the rest zero) and add it at the tail of the
 * intrusive list the global at 0x00265CA8 points to. Returns the object. */
#define OBJECT_LIST_GLOBAL_VA 0x00265CA8u

typedef struct {
    uint32_t self_next, self_prev;   /* +0x00, +0x04  both the object's own address */
    uint32_t zero_0x08, zero_0x0C, zero_0x10;
    float    one[4];                 /* +0x14 .. +0x20 */
    uint32_t zero_0x24;
    uint16_t halves_of_one[9];       /* +0x28 .. +0x38 */
    uint8_t  unknown_0x3A[2];
    uint32_t zero_0x3C;
    uint8_t  zero_0x40;
} TrackedObject;
_Static_assert(offsetof(TrackedObject, one) == 0x14, "TrackedObject layout");
_Static_assert(offsetof(TrackedObject, halves_of_one) == 0x28, "TrackedObject layout");
_Static_assert(offsetof(TrackedObject, zero_0x40) == 0x40, "TrackedObject layout");

static void tracked_object_init(uint32_t self)
{
    TrackedObject *o = GUEST(TrackedObject, self);
    o->self_next = self;
    o->self_prev = self;
    o->zero_0x08 = o->zero_0x0C = o->zero_0x10 = 0;
    for (unsigned i = 0; i < 4; i++)
        o->one[i] = 1.0f;
    o->zero_0x24 = 0;
    for (unsigned i = 0; i < 9; i++)
        o->halves_of_one[i] = 1;
    o->zero_0x3C = 0;
    o->zero_0x40 = 0;
    intrusive_append(GUEST_U32(OBJECT_LIST_GLOBAL_VA), self);
}

/* thiscall, no arguments; eax = the object */
void lists_glue_tracked_object_init(void)
{
    uint32_t self = g_ecx;
    tracked_object_init(self);
    g_eax = self;
    guest_return(0);
}

/* the object, the list's head, the object's link in it, and the old tail's next */
int lists_writes_tracked_object_init(GuestRange *out, int max)
{
    uint32_t list = GUEST_U32(OBJECT_LIST_GLOBAL_VA);
    const IntrusiveList *l = GUEST(const IntrusiveList, list);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(TrackedObject));
    n = add_write_range(out, max, n, list, sizeof(IntrusiveList));
    if (l->link_offset + g_ecx != 0)
        n = add_write_range(out, max, n, l->link_offset + g_ecx, sizeof(IntrusiveLink));
    return add_write_range(out, max, n, l->prev, sizeof(uint32_t));
}

/* 0x00093B30: go through the same list and draw (0x00093480) the ones whose byte at +0x40 is set; it is read here and
 * again there. What the objects show is not known. */
#define TRACKED_OBJECT_DRAW_VA 0x00093480u   /* thiscall on the object (); not readable yet */
typedef struct { uint32_t next, prev, object; } TrackedNode;        /* the list itself is the first two */

static void tracked_objects_draw(uint32_t list)
{
    for (uint32_t at = GUEST(const TrackedNode, list)->next; at != list; at = GUEST(const TrackedNode, at)->next) {
        const uint32_t object = GUEST(const TrackedNode, at)->object;
        if (GUEST(const TrackedObject, object)->zero_0x40)
            guest_thiscall(TRACKED_OBJECT_DRAW_VA, object, 0, NULL);
    }
}

/* thiscall on the list; plain ret; two saved registers; no result. Drawing writes what cannot be told beforehand:
 * lists_writes_decline */
void lists_glue_tracked_objects_draw(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    tracked_objects_draw(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00116AF0: give an object back to the pool the game's manager keeps for a
 * kind of object. The kind arrives as a name hash; a hash the manager has no
 * pool for releases nothing. */
#define MANAGER_GLOBAL_VA 0x002867E8u
#define POOL_KEY_A 0x4B7FF973u           /* the pool chained through +0x08 at +0x260 */
#define POOL_KEY_B 0x9E3BE033u           /* the pool chained through +0x08 at +0x278 */
#define POOL_KEY_C 0xFA102823u           /* the pool chained through +0x14 at +0x248 */
#define RELEASE_CHAIN_14_VA 0x001166B0u  /* release_to_free_list_at with next at +0x14 (not readable yet) */
#define RELEASE_CHAIN_08_VA 0x00116710u

typedef struct { ObjectPool pool; uint32_t unknown_0x14; } ManagedPool;
/* The manager's pools, one after another from +0x170, 0x18 bytes each. */
#define POOL_COUNT 12
typedef struct {
    uint8_t unknown_0x00[0x170];
    ManagedPool pool[POOL_COUNT];
} PoolManager;
_Static_assert(offsetof(PoolManager, pool) == 0x170 && sizeof(ManagedPool) == 0x18, "PoolManager layout");
_Static_assert(offsetof(PoolManager, pool[9]) == 0x248 && offsetof(PoolManager, pool[11]) == 0x278, "PoolManager layout");
#define POOL_AT(index) ((uint32_t)offsetof(PoolManager, pool[index]))

/* The pool for a kind, its chain offset and the routine that releases into
 * it; 0 when the manager has no pool for the kind. */
static uint32_t managed_pool_for_key(uint32_t key, uint32_t *release_va, uint32_t *next_offset)
{
    uint32_t mgr = GUEST_U32(MANAGER_GLOBAL_VA);
    switch (key) {
    case POOL_KEY_A:
        *release_va = RELEASE_CHAIN_08_VA; *next_offset = 0x08u;
        return mgr + POOL_AT(10);
    case POOL_KEY_B:
        *release_va = RELEASE_CHAIN_08_VA; *next_offset = 0x08u;
        return mgr + POOL_AT(11);
    case POOL_KEY_C:
        *release_va = RELEASE_CHAIN_14_VA; *next_offset = 0x14u;
        return mgr + POOL_AT(9);
    }
    return 0;
}

static void release_object_by_kind(uint32_t key, uint32_t obj)
{
    uint32_t release_va, next_offset, pool = managed_pool_for_key(key, &release_va, &next_offset);
    if (pool)
        guest_thiscall(release_va, pool, 1, &obj);
}

/* ecx = the kind's hash, edx = the object; the release routine leaves eax and edx. */
void lists_glue_release_object_by_kind(void)
{
    release_object_by_kind(g_ecx, g_edx);
    guest_return(0);
}

/* what release_to_free_list_at changes, for plain arguments */
static int release_ranges(GuestRange *out, int max, uint32_t pool_va, uint32_t obj, uint32_t next_offset)
{
    bool found;
    uint32_t prev;
    int n;
    if (!obj)
        return 0;
    prev = live_list_prev_at(GUEST(const ObjectPool, pool_va), obj, next_offset, &found);
    if (!found)
        return 0;
    n = add_write_range(out, max, 0, pool_va + (uint32_t)offsetof(ObjectPool, live), sizeof(ObjectPool) - offsetof(ObjectPool, live));
    n = add_write_range(out, max, n, obj + next_offset, 4);
    if (prev)
        n = add_write_range(out, max, n, prev + next_offset, 4);
    return n;
}

int lists_writes_release_object_by_kind(GuestRange *out, int max)
{
    uint32_t release_va, next_offset, pool = managed_pool_for_key(g_ecx, &release_va, &next_offset);
    if (!pool)
        return 0;
    return release_ranges(out, max, pool, g_edx, next_offset);
}

/* 0x00116A90: release_object_by_kind for the manager's other three pools. */
#define POOL_KEY_D 0x722B0F02u           /* the pool chained through +0x140 at +0x200 */
#define POOL_KEY_E 0x9805A0A6u           /* the pool chained through +0x140 at +0x218 */
#define POOL_KEY_F 0x753E7CD7u           /* the pool chained through +0x150 at +0x230 */
#define RELEASE_CHAIN_140_VA 0x001165F0u
#define RELEASE_CHAIN_150_VA 0x00116650u /* release_to_free_list_at with next at +0x150 (not readable yet) */

static uint32_t managed_pool_for_hash(uint32_t key, uint32_t *release_va, uint32_t *next_offset)
{
    uint32_t mgr = GUEST_U32(MANAGER_GLOBAL_VA);
    switch (key) {
    case POOL_KEY_D:
        *release_va = RELEASE_CHAIN_140_VA; *next_offset = 0x140u;
        return mgr + POOL_AT(6);
    case POOL_KEY_E:
        *release_va = RELEASE_CHAIN_140_VA; *next_offset = 0x140u;
        return mgr + POOL_AT(7);
    case POOL_KEY_F:
        *release_va = RELEASE_CHAIN_150_VA; *next_offset = 0x150u;
        return mgr + POOL_AT(8);
    }
    return 0;
}

static void release_object_by_hash(uint32_t key, uint32_t obj)
{
    uint32_t release_va, next_offset, pool = managed_pool_for_hash(key, &release_va, &next_offset);
    if (pool)
        guest_thiscall(release_va, pool, 1, &obj);
}

/* ecx = the kind's hash, edx = the object; the release routine leaves eax and edx. */
void lists_glue_release_object_by_hash(void)
{
    release_object_by_hash(g_ecx, g_edx);
    guest_return(0);
}

int lists_writes_release_object_by_hash(GuestRange *out, int max)
{
    uint32_t release_va, next_offset, pool = managed_pool_for_hash(g_ecx, &release_va, &next_offset);
    if (!pool)
        return 0;
    return release_ranges(out, max, pool, g_edx, next_offset);
}

/* 0x001169E0: release_object_by_kind for the manager's first six pools,
 * which chain through four different offsets. */
#define POOL_KEY_G 0x5FE84C61u           /* pool 5, chained through +0x44 */
#define POOL_KEY_H 0x29DB78F2u           /* pool 1, chained through +0x200 */
#define POOL_KEY_I 0x1CCAFDCCu           /* pool 0, chained through +0x5C */
#define POOL_KEY_J 0x83B41B3Bu           /* pool 2, chained through +0x44 */
#define POOL_KEY_K 0xE33D5641u           /* pool 3, chained through +0xC8 */
#define POOL_KEY_L 0xB6B5B8C9u           /* pool 4, chained through +0x44 */
#define RELEASE_CHAIN_44_VA  0x00116530u
#define RELEASE_CHAIN_200_VA 0x001164D0u /* release_to_free_list_at with next at +0x200 (not readable yet) */
#define RELEASE_CHAIN_5C_VA  0x00116470u /* ... at +0x5C (not readable yet) */
#define RELEASE_CHAIN_C8_VA  0x00116590u /* ... at +0xC8 (not readable yet) */

static uint32_t managed_pool_for_name(uint32_t key, uint32_t *release_va, uint32_t *next_offset)
{
    uint32_t mgr = GUEST_U32(MANAGER_GLOBAL_VA);
    switch (key) {
    case POOL_KEY_G:
        *release_va = RELEASE_CHAIN_44_VA; *next_offset = 0x44u;
        return mgr + POOL_AT(5);
    case POOL_KEY_H:
        *release_va = RELEASE_CHAIN_200_VA; *next_offset = 0x200u;
        return mgr + POOL_AT(1);
    case POOL_KEY_I:
        *release_va = RELEASE_CHAIN_5C_VA; *next_offset = 0x5Cu;
        return mgr + POOL_AT(0);
    case POOL_KEY_J:
        *release_va = RELEASE_CHAIN_44_VA; *next_offset = 0x44u;
        return mgr + POOL_AT(2);
    case POOL_KEY_K:
        *release_va = RELEASE_CHAIN_C8_VA; *next_offset = 0xC8u;
        return mgr + POOL_AT(3);
    case POOL_KEY_L:
        *release_va = RELEASE_CHAIN_44_VA; *next_offset = 0x44u;
        return mgr + POOL_AT(4);
    }
    return 0;
}

static void release_object_by_name(uint32_t key, uint32_t obj)
{
    uint32_t release_va, next_offset, pool = managed_pool_for_name(key, &release_va, &next_offset);
    if (pool)
        guest_thiscall(release_va, pool, 1, &obj);
}

/* ecx = the kind's hash, edx = the object; the release routine leaves eax and edx. */
void lists_glue_release_object_by_name(void)
{
    release_object_by_name(g_ecx, g_edx);
    guest_return(0);
}

int lists_writes_release_object_by_name(GuestRange *out, int max)
{
    uint32_t release_va, next_offset, pool = managed_pool_for_name(g_ecx, &release_va, &next_offset);
    if (!pool)
        return 0;
    return release_ranges(out, max, pool, g_edx, next_offset);
}

/* ---------------------------------------------------------------- named pool: add an entry */

/* 0x000DF0B0 (forwarding to 0x000DEF90): a pool of named entries, with a free list of
 * slots and a ring of links in use. Adding takes the next free slot, builds the entry in
 * it from (name, two values) and links it at the end of the ring. Returns the entry, or 0
 * when the pool is full. */
#define NAMED_ENTRY_CONSTRUCT_VA 0x000DEC80u
#define CRT_STRICMP_FOR_POOL_VA  0x0013A829u

typedef struct {
    uint32_t next;               /* +0x00 */
    uint32_t prev;               /* +0x04 */
    uint32_t entry;              /* +0x08  the NamedEntry this link belongs to */
} PoolLink;

typedef struct {
    uint32_t first;              /* +0x00  PoolLink *, or the ring itself when empty */
    uint32_t last;               /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t link_offset;        /* +0x0C  where a link sits inside an entry */
    uint32_t count;              /* +0x10 */
} PoolRing;

typedef struct {
    uint32_t vtable;             /* +0x000 */
    uint32_t unknown_0x04;
    char     name[0x104];        /* +0x008 */
    uint32_t value_a;            /* +0x10C */
    uint32_t value_b;            /* +0x110 */
    uint8_t  unknown_0x114[0x24];/* +0x114  a sub-object, a -1, a zero, the entry's own ring head */
} NamedEntry;
_Static_assert(sizeof(NamedEntry) == 0x138, "NamedEntry layout (the constructor's extent)");

typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t used;               /* +0x14 */
    uint32_t capacity;           /* +0x18 */
    uint8_t  unknown_0x1C[0x0C];
    uint32_t free_slot;          /* +0x28  first free slot; a free slot's first word links to the next */
    uint8_t  unknown_0x2C[0x1380];
    PoolRing ring;               /* +0x13AC */
} NamedPool;
_Static_assert(offsetof(NamedPool, free_slot) == 0x28, "NamedPool layout");
_Static_assert(offsetof(NamedPool, ring) == 0x13AC, "NamedPool layout");

static uint32_t named_pool_add(uint32_t self, uint32_t name, uint32_t value_a, uint32_t value_b)
{
    NamedPool *pool = GUEST(NamedPool, self);
    uint32_t ring_va = self + (uint32_t)offsetof(NamedPool, ring);
    uint32_t slot, entry, link_va, last;

    /* a lookup of the name against every entry whose result is not used (kept) */
    for (uint32_t link = pool->ring.first; link != ring_va; link = GUEST(PoolLink, link)->next) {
        uint32_t args[2] = { name, GUEST(PoolLink, link)->entry + (uint32_t)offsetof(NamedEntry, name) };
        guest_thiscall(CRT_STRICMP_FOR_POOL_VA, name, 2, args);
    }
    if (pool->used == pool->capacity)
        return 0;
    slot = pool->free_slot;
    pool->used++;
    pool->free_slot = GUEST(const uint32_t, slot)[0];
    {
        uint32_t args[3] = { name, value_a, value_b };
        entry = guest_thiscall(NAMED_ENTRY_CONSTRUCT_VA, slot, 3, args);
    }
    link_va = pool->ring.link_offset + entry;      /* may be 0: then the link is not filled in (kept) */
    last = pool->ring.last;
    if (link_va) {
        PoolLink *link = GUEST(PoolLink, link_va);
        link->next = ring_va;
        link->prev = last;
        link->entry = entry;
    }
    pool->ring.last = link_va;
    GUEST(PoolLink, last)->next = link_va;
    pool->ring.count++;
    return entry;
}

/* thiscall, three arguments (name, two values); ret 12; eax = the entry or 0 */
void lists_glue_named_pool_add(void)
{
    uint32_t self = g_ecx;
    g_eax = named_pool_add(self, guest_arg(0), guest_arg(1), guest_arg(2));
    guest_return(12);
}

int lists_writes_named_pool_add(GuestRange *out, int max)
{
    const NamedPool *pool = GUEST(const NamedPool, g_ecx);
    uint32_t slot = pool->free_slot;
    uint32_t link_va = pool->ring.link_offset + slot;
    int n;
    if (pool->used == pool->capacity)
        return 0;
    n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(NamedPool, used), sizeof pool->used);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(NamedPool, free_slot), sizeof pool->free_slot);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(NamedPool, ring), sizeof pool->ring);
    n = add_write_range(out, max, n, slot, sizeof(NamedEntry));
    n = add_write_range(out, max, n, link_va, sizeof(PoolLink));
    return add_write_range(out, max, n, pool->ring.last, sizeof(uint32_t));
}

/* 0x000DEDA0: the index (+0x120) of the first entry in use with this name, ignoring case
 * (0x000D5270), or -1 when the pool has none. */
#define COMPARE_NAMES_VA 0x000D5270u   /* fastcall: zero when equal */

typedef struct {
    uint8_t unknown_0x000[0x120];
    int32_t index;               /* +0x120  inside NamedEntry's unknown_0x114 */
} NamedEntryIndex;
_Static_assert(offsetof(NamedEntryIndex, index) == 0x120, "NamedEntryIndex layout");

static int32_t named_pool_index_of(uint32_t self, uint32_t name)
{
    const uint32_t ring = self + (uint32_t)offsetof(NamedPool, ring);
    uint32_t link = GUEST(const NamedPool, self)->ring.first;

    for (; link != ring; link = GUEST(const PoolLink, link)->next) {
        const uint32_t entry = GUEST(const PoolLink, link)->entry;
        const uint32_t entry_name = entry + (uint32_t)offsetof(NamedEntry, name);
        if (guest_call(COMPARE_NAMES_VA, name, entry_name, 0, NULL) == 0)
            return GUEST(const NamedEntryIndex, entry)->index;
    }
    return -1;
}

/* thiscall, one argument (the name); ret 4; eax = the index */
void lists_glue_named_pool_index_of(void)
{
    g_eax = (uint32_t)named_pool_index_of(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x0011D650: take a node from the pool given as the stack argument:
 * stamp self with the vtable and the pool pointer, zero the kind and out
 * slots, pool_ccc_take (called with ecx = the pool) fills kind=10 and the
 * node, then the node's first word is cleared.
 * thiscall, 1 stack arg (pool); ret 4; eax = self. */
#define POOL_CCC_TAKE_D650_VA 0x0010E490u

typedef struct { uint32_t vtable_0x00; uint32_t pool_0x04; uint32_t kind_0x08; uint32_t node_0x0C; } PoolTake;
_Static_assert(offsetof(PoolTake, node_0x0C) == 0xC, "PoolTake");

static uint32_t pool_take_clear(uint32_t self, uint32_t pool)
{
    PoolTake *t = GUEST(PoolTake, self);
    const uint32_t args[2] = { self + 8u, self + 0xCu };
    t->vtable_0x00 = 0x00236BE0u;
    t->pool_0x04 = pool;
    t->kind_0x08 = 0u;
    t->node_0x0C = 0u;
    guest_call(POOL_CCC_TAKE_D650_VA, pool, 0, 2, args);
    *GUEST(uint32_t, t->node_0x0C) = 0u;
    return self;
}

void lists_glue_pool_take_clear(void)
{
    g_eax = pool_take_clear(g_ecx, guest_arg(0));
    guest_return(4);
}

int lists_writes_pool_take_clear(GuestRange *out, int max)
{
    const uint32_t pool = guest_arg(0);
    const uint32_t node = GUEST_U32(pool + 0xCCCu);    /* the pool's free head */
    int n = add_write_range(out, max, 0, g_ecx, 0x10u);
    n = add_write_range(out, max, n, pool + 0xCB8u, 4u);
    n = add_write_range(out, max, n, pool + 0xCCCu, 4u);
    return add_write_range(out, max, n, node, 4u);
}

/* 0x00075470: construct a fixed-size pool object: 0xC8 elements of 0x138 bytes
 * inline right after the header, then thread its free list
 * (pool_thread_free_list). Returns self. */
typedef struct {
    uint32_t field_0x00;
    int32_t  count_0x04;
    uint32_t size_0x08;
    uint32_t base_0x0C;
    uint8_t  flag_0x10;
    uint8_t  unknown_0x11[3];
    uint32_t free_0x14;          /* threaded by the callee */
} Pool75470;                     /* elements start at +0x18 */
_Static_assert(sizeof(Pool75470) == 0x18, "Pool75470 size");

#define POOL_COUNT_75470 0xC8u
#define POOL_SIZE_75470  0x138u

static uint32_t construct_thread_pool(uint32_t self)
{
    Pool75470 *p = GUEST(Pool75470, self);
    p->field_0x00 = 0;
    p->count_0x04 = POOL_COUNT_75470;
    p->size_0x08 = POOL_SIZE_75470;
    p->base_0x0C = self + 0x18u;
    p->flag_0x10 = 0;
    guest_call(0x000507B0u, self, 0u, 0u, NULL);
    return self;
}

void lists_glue_construct_thread_pool(void)
{
    g_eax = construct_thread_pool(g_ecx);
    guest_return(0);
}

int lists_writes_construct_thread_pool(GuestRange *out, int max)
{
    int k = add_write_range(out, max, 0, g_ecx, 0x18u);
    const uint32_t base = g_ecx + 0x18u;
    const uint32_t span = (POOL_COUNT_75470 - 2u) * POOL_SIZE_75470 + 4u;
    return add_write_range(out, max, k, base, span);
}

/* 0x0004B610: mark the object's render subtree. With a populated holder
 * ([holder+4] != 0) the object at +0x10 gets bit 8 in its +0x4C and its
 * sub-object bit 0x20 in +0x2C (both only when that 0x20 is still clear), and
 * every item of its +0x20 array gets +0x2C |= 0x20; eax ends as the object.
 * With an empty holder the link owner at +0x3C gets +0x2C |= 0x20 and the
 * release 0x000E2800 runs as a tail call, whose eax the routine returns. */
#define RELEASE_LINKS_610_VA 0x000E2800u

typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t flags_0x2C; } Flagged_610;
_Static_assert(offsetof(Flagged_610, flags_0x2C) == 0x2C, "flags at +0x2C");

typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t holder_0x0C;        /* +0x0C  [holder+4] counts the subtree */
    uint32_t obj_0x10;           /* +0x10  the render object */
    uint8_t  unknown_0x14[0x28];
    uint32_t owner_0x3C;         /* +0x3C  the link owner */
} Self_4B610;
_Static_assert(offsetof(Self_4B610, holder_0x0C) == 0x0C, "holder at +0xC");
_Static_assert(offsetof(Self_4B610, obj_0x10) == 0x10, "obj at +0x10");
_Static_assert(offsetof(Self_4B610, owner_0x3C) == 0x3C, "owner at +0x3C");

typedef struct {
    uint8_t  unknown_0x00[0x18];
    int32_t  count_0x18;         /* +0x18  items in the array at +0x20 */
    uint8_t  unknown_0x1C[4];
    uint32_t items_0x20;         /* +0x20  Flagged_610 *[] */
    uint8_t  unknown_0x24[0x28];
    uint32_t flags_0x4C;         /* +0x4C  |= 8 with the sub-object */
} Obj_4B610;
_Static_assert(offsetof(Obj_4B610, count_0x18) == 0x18, "count at +0x18");
_Static_assert(offsetof(Obj_4B610, items_0x20) == 0x20, "items at +0x20");
_Static_assert(offsetof(Obj_4B610, flags_0x4C) == 0x4C, "flags at +0x4C");

/* Returns eax for the direct exit; sets *tail_out to the link owner when the
 * original tail-jumps the release instead (then eax is the callee's). */
static uint32_t mark_subtree_flag20(uint32_t self_va, uint32_t *tail_out)
{
    const Self_4B610 *s = GUEST(const Self_4B610, self_va);
    uint32_t holder = s->holder_0x0C;
    uint32_t holder_count_at = holder + 4u;
    if (GUEST_U32(holder_count_at) == 0)
    {
        uint32_t owner = s->owner_0x3C;
        GUEST(Flagged_610, owner)->flags_0x2C |= 0x20u;
        *tail_out = owner;
        return 0;
    }
    uint32_t obj = s->obj_0x10;
    uint32_t sub = GUEST_U32(obj);
    Obj_4B610 *o = GUEST(Obj_4B610, obj);
    if (!(GUEST(const Flagged_610, sub)->flags_0x2C & 0x20u)) {
        GUEST(Flagged_610, sub)->flags_0x2C |= 0x20u;
        o->flags_0x4C |= 8u;
    }
    const uint32_t *items = GUEST(const uint32_t, o->items_0x20);
    for (int32_t i = 0; i < o->count_0x18; i++)
        GUEST(Flagged_610, items[i])->flags_0x2C |= 0x20u;
    return obj;
}

void lists_glue_mark_subtree_flag20(void)
{
    uint32_t tail = 0;
    uint32_t eax = mark_subtree_flag20(g_ecx, &tail);
    if (tail != 0)
    {
        g_edx = 0;                       /* the residue the original carries in */
        guest_tail_jump(RELEASE_LINKS_610_VA, tail);
        return;                          /* the callee's ret pops 0 */
    }
    g_eax = eax;
    guest_return(0);
}

int lists_writes_mark_subtree_flag20(GuestRange *out, int max)
{
    const Self_4B610 *s = GUEST(const Self_4B610, g_ecx);
    uint32_t holder = s->holder_0x0C;
    uint32_t holder_count_at = holder + 4u;
    if (GUEST_U32(holder_count_at) == 0)
    {
        uint32_t owner = s->owner_0x3C;
        uint32_t owner_flags_at = owner + 0x2Cu;
        int n = release_links_ranges_for(out, max, owner);
        return add_write_range(out, max, n, owner_flags_at, 4u);
    }
    uint32_t obj = s->obj_0x10;
    uint32_t sub = GUEST_U32(obj);
    uint32_t sub_flags_at = sub + 0x2Cu;
    uint32_t obj_flags_at = obj + 0x4Cu;
    int n = add_write_range(out, max, 0, sub_flags_at, 4u);
    if (n < 0)
        return -1;
    n = add_write_range(out, max, n, obj_flags_at, 4u);
    if (n < 0)
        return -1;
    const Obj_4B610 *o = GUEST(const Obj_4B610, obj);
    const uint32_t *items = GUEST(const uint32_t, o->items_0x20);
    for (int32_t i = 0; i < o->count_0x18; i++)
    {
        uint32_t item_flags_at = items[i] + 0x2Cu;
        n = add_write_range(out, max, n, item_flags_at, 4u);
        if (n < 0)
            return -1;
    }
    return n;
}

/* Insert or advance a 16-byte list record. The owner keeps a class table,
 * a bitmap for direct slots, and an intrusive list; the remaining delta is
 * consumed in key-sized chunks. Argument slots are scratch in the original. */
typedef union {
    uint32_t word;
    uint8_t bytes[4];
} ListRecordWord;

typedef struct {
    ListRecordWord owner;
    ListRecordWord record;
    ListRecordWord delta;
} ListRecordArguments;
_Static_assert(sizeof(ListRecordArguments) == 12, "ListRecordArguments layout");

typedef struct {
    uint32_t next;
    uint32_t data;
} ListRecordLink;
_Static_assert(sizeof(ListRecordLink) == 8, "ListRecordLink layout");

typedef struct {
    uint16_t key;
    uint8_t unknown_0x02[6];
    ListRecordLink link;
} ListRecordNode;
_Static_assert(offsetof(ListRecordNode, link) == 8, "ListRecordNode layout");

typedef struct {
    uint16_t key;
    uint16_t previous_key;
    uint8_t tag;
    uint8_t flags;
    uint32_t next;
    uint32_t data;
} ListRecord;
_Static_assert(sizeof(ListRecord) == 16, "ListRecord layout");
_Static_assert(offsetof(ListRecord, next) == 8, "ListRecord links");

typedef struct {
    uint8_t unknown_0x00[0x2C];
    uint32_t record_limit;
} ListRecordClass;
_Static_assert(offsetof(ListRecordClass, record_limit) == 0x2C, "ListRecordClass layout");

typedef struct {
    uint8_t unknown_0x00[0x30];
    uint32_t accumulator;
    uint8_t unknown_0x34[0x2C];
    uint32_t class_table;
    uint8_t unknown_0x64[0xFC];
    uint8_t bitmap[0x20];
    ListRecordLink list[128];
} ListRecordOwner;
_Static_assert(offsetof(ListRecordOwner, accumulator) == 0x30, "ListRecordOwner accumulator");
_Static_assert(offsetof(ListRecordOwner, class_table) == 0x60, "ListRecordOwner class table");
_Static_assert(offsetof(ListRecordOwner, bitmap) == 0x160, "ListRecordOwner bitmap");
_Static_assert(offsetof(ListRecordOwner, list) == 0x180, "ListRecordOwner list");
_Static_assert(sizeof(ListRecordOwner) == 0x580, "ListRecordOwner direct links");

#define LIST_RECORD_DIRECT_LIMIT 0x80u
#define LIST_RECORD_KEY_MAX      0xFF00u
#define LIST_RECORD_KEY_SPECIAL  0xFF01u
#define LIST_RECORD_KEY_BIAS     0x10u
#define LIST_RECORD_FLAG_MASK    0xF8u
#define LIST_RECORD_FINAL_FLAG   0x10u

static uint32_t list_record_key(uint32_t remaining, uint8_t saved_flags, uint8_t *flags)
{
    if (remaining <= LIST_RECORD_KEY_MAX) {
        *flags = saved_flags;
        return remaining;
    }
    *flags = 0;
    return remaining == LIST_RECORD_KEY_SPECIAL
        ? LIST_RECORD_KEY_MAX - LIST_RECORD_KEY_BIAS
        : LIST_RECORD_KEY_MAX;
}

static uint32_t list_record_begin(ListRecord *record, uint32_t remaining,
                                  uint8_t saved_flags, uint16_t previous_key, uint8_t tag)
{
    uint8_t flags;
    uint32_t key = list_record_key(remaining, saved_flags, &flags);
    record->flags = flags;
    record->flags &= LIST_RECORD_FLAG_MASK;
    record->previous_key = previous_key;
    record->tag = tag;
    record->key = (uint16_t)key;
    return key;
}

static uint32_t list_record_position(ListRecordOwner *owner, uint32_t owner_va,
                                     uint32_t key, int *empty_direct)
{
    *empty_direct = 0;
    if (key < LIST_RECORD_DIRECT_LIMIT) {
        uint32_t link_va = owner_va + (uint32_t)offsetof(ListRecordOwner, list)
                         + key * (uint32_t)sizeof(ListRecordLink);
        if (owner->list[key].next == link_va)
            *empty_direct = 1;
        return link_va;
    }

    uint32_t sentinel_va = owner_va + (uint32_t)offsetof(ListRecordOwner, list);
    uint32_t link_va = owner->list[0].next;
    while (sentinel_va != link_va) {
        ListRecordNode *node = GUEST(ListRecordNode,
            link_va - (uint32_t)offsetof(ListRecordNode, link));
        if (key <= node->key)
            break;
        link_va = node->link.next;
    }
    return link_va;
}

static void list_record_insert(ListRecord *record, uint32_t record_va,
                               ListRecordLink *position, uint32_t position_va)
{
    uint32_t data_va = position->data;
    uint32_t record_link_va = record_va + (uint32_t)offsetof(ListRecord, next);
    record->next = position_va;
    record->data = data_va;
    *GUEST(uint32_t, data_va) = record_link_va;
    position->data = record_link_va;
}

static void list_record_update_loop(ListRecordOwner *owner, uint32_t owner_va,
                                    ListRecordClass *class, ListRecordArguments *args,
                                    uint32_t current_va, uint32_t remaining,
                                    uint16_t previous_key, uint8_t tag)
{
    for (;;) {
        ListRecord *record = GUEST(ListRecord, current_va);
        uint32_t key = list_record_begin(record, remaining, args->record.bytes[3],
                                         previous_key, tag);
        int empty_direct;
        uint32_t position_va = list_record_position(owner, owner_va, key, &empty_direct);
        if (empty_direct) {
            uint32_t bitmap_va = owner_va + (uint32_t)offsetof(ListRecordOwner, bitmap)
                               + (key >> 3);
            args->owner.word = bitmap_va;
            owner->bitmap[key >> 3] |= (uint8_t)(1u << (key & 7u));
        }
        list_record_insert(record, current_va, GUEST(ListRecordLink, position_va), position_va);
        args->delta.word -= key;
        current_va += key * (uint32_t)sizeof(ListRecord);
        record = GUEST(ListRecord, current_va);
        previous_key = (uint16_t)key;
        if (current_va >= class->record_limit)
            return;
        remaining = args->delta.word;
        if (remaining != 0)
            continue;
        if ((args->record.bytes[3] & LIST_RECORD_FINAL_FLAG) == 0)
            record->previous_key = previous_key;
        return;
    }
}

static void list_record_update(uint32_t owner_va, uint32_t record_va, uint32_t delta,
                               ListRecordArguments *args)
{
    ListRecordOwner *owner = GUEST(ListRecordOwner, owner_va);
    ListRecord *record = GUEST(ListRecord, record_va);
    const uint32_t *classes = GUEST(const uint32_t,
        owner_va + (uint32_t)offsetof(ListRecordOwner, class_table));
    uint8_t tag = record->tag;
    uint16_t previous_key = record->previous_key;
    uint8_t saved_flags = record->flags;
    ListRecordClass *class = GUEST(ListRecordClass, classes[tag]);
    uint32_t remaining = delta;

    args->record.bytes[3] = saved_flags;
    owner->accumulator += remaining;
    if (remaining == 0) {
        if ((args->record.bytes[3] & LIST_RECORD_FINAL_FLAG) == 0)
            record->previous_key = previous_key;
        return;
    }
    list_record_update_loop(owner, owner_va, class, args, record_va,
                            remaining, previous_key, tag);
}

void lists_glue_list_record_update(void)
{
    uint32_t entry = g_esp;
    uint32_t owner = guest_arg(0);
    uint32_t record = guest_arg(1);
    uint32_t delta = guest_arg(2);
    list_record_update(owner, record, delta, GUEST(ListRecordArguments, entry + 4u));
    guest_return(12);
}

static int list_record_range(GuestRange *out, int max, int n, uint32_t va, uint32_t len)
{
    n = add_write_range(out, max, n, va, len);
    if (n >= 0 && guest_ranges_bytes(out, n) > READABLE_SNAP_BYTES)
        return -1;
    return n;
}

static int list_record_declare_list(GuestRange *out, int max, int n,
                                    ListRecordOwner *owner, uint32_t owner_va)
{
    uint32_t sentinel_va = owner_va + (uint32_t)offsetof(ListRecordOwner, list);
    uint32_t data = owner->list[0].data;
    if (data) {
        n = list_record_range(out, max, n, data, sizeof(uint32_t));
        if (n < 0)
            return -1;
    }

    uint32_t link_va = owner->list[0].next;
    while (link_va != sentinel_va) {
        if (!link_va)
            return -1;
        n = list_record_range(out, max, n, link_va, sizeof(ListRecordLink));
        if (n < 0)
            return -1;
        ListRecordLink *link = GUEST(ListRecordLink, link_va);
        data = link->data;
        if (data) {
            n = list_record_range(out, max, n, data, sizeof(uint32_t));
            if (n < 0)
                return -1;
        }
        link_va = link->next;
    }
    return n;
}

static int list_record_update_ranges(GuestRange *out, int max, int n,
                                     uint32_t owner_va, uint32_t record_va, uint32_t delta,
                                     uint32_t args_va)
{
    ListRecordOwner *owner = GUEST(ListRecordOwner, owner_va);
    ListRecordArguments *args = GUEST(ListRecordArguments, args_va);
    const uint32_t *classes = GUEST(const uint32_t,
        owner_va + (uint32_t)offsetof(ListRecordOwner, class_table));
    ListRecordClass *class = GUEST(ListRecordClass, classes[GUEST(ListRecord, record_va)->tag]);
    uint32_t remaining = delta;

    n = list_record_range(out, max, n, owner_va, sizeof(ListRecordOwner));
    if (n < 0)
        return -1;
    n = list_record_range(out, max, n, args_va, sizeof(ListRecordArguments));
    if (n < 0)
        return -1;
    if (remaining == 0)
        return list_record_range(out, max, n, record_va, sizeof(ListRecord));

    n = list_record_declare_list(out, max, n, owner, owner_va);
    if (n < 0)
        return -1;
    uint32_t current_va = record_va;
    for (;;) {
        uint8_t flags;
        uint32_t key;
        n = list_record_range(out, max, n, current_va, sizeof(ListRecord));
        if (n < 0)
            return -1;
        key = list_record_key(remaining, args->record.bytes[3], &flags);
        if (key < LIST_RECORD_DIRECT_LIMIT) {
            uint32_t data = owner->list[key].data;
            if (data) {
                n = list_record_range(out, max, n, data, sizeof(uint32_t));
                if (n < 0)
                    return -1;
            }
        }
        remaining -= key;
        current_va += key * (uint32_t)sizeof(ListRecord);
        if (current_va >= class->record_limit || remaining == 0)
            break;
    }
    return n;
}

int lists_writes_list_record_update(GuestRange *out, int max)
{
    uint32_t entry = g_esp;
    return list_record_update_ranges(out, max, 0, guest_arg(0), guest_arg(1), guest_arg(2),
                                     entry + 4u);
}

/* 0x0006B470: create the list of 20-byte records that 0x0006B4A0 walks, empty, and keep it at 0x0025B1C8:
 * a zero dword, then a list head linked to itself. With no memory the global is set to
 * null. (0x0006B410 adds the 28-byte links; 0x0006B650 tears the list down.) */
#define RECORD_LIST_GLOBAL_VA 0x0025B1C8u

typedef struct {
    uint32_t unknown_0x00;       /* 0 */
    uint32_t next;               /* +0x04  the head: the first link, or the head itself */
    uint32_t prev;               /* +0x08 */
    uint32_t count;              /* +0x0C */
} RecordListOwner;
_Static_assert(offsetof(RecordListOwner, next) == 0x04, "RecordListOwner layout");
_Static_assert(sizeof(RecordListOwner) == 0x10, "RecordListOwner size");

static uint32_t record_list_create(uint32_t passing)
{
    const uint32_t bytes = (uint32_t)sizeof(RecordListOwner);
    uint32_t owner = guest_thiscall(HEAP_ALLOC_16_VA, passing, 1, &bytes);
    if (owner) {
        RecordListOwner *o = GUEST(RecordListOwner, owner);
        uint32_t head = owner + (uint32_t)offsetof(RecordListOwner, next);
        o->unknown_0x00 = 0;
        o->next = head;
        o->prev = head;
        o->count = 0;
    }
    *GUEST(uint32_t, RECORD_LIST_GLOBAL_VA) = owner;
    return owner;
}

/* no arguments; the new list or null is left as the result. The allocator is handed the
 * caller's ecx, which it does not read. */
void lists_glue_record_list_create(void)
{
    g_eax = record_list_create(g_ecx);
    guest_return(0);
}

int lists_writes_record_list_create(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, RECORD_LIST_GLOBAL_VA, (uint32_t)sizeof(uint32_t));
    return memory_alloc_16_object_writes(out, max, n, (uint32_t)sizeof(RecordListOwner));
}

/* 0x000F9F90: append a value to the global list at 0x002583D0. The two callers pass the
 * address of a routine (0x0005E640, 0x000FEA90), so it is a list of callbacks. Returns the
 * new count. The original first walks the list to its end and uses nothing of it. With no
 * memory the links are set to null and the count still goes up (kept). */
#define CALLBACK_LIST_VA 0x002583D0u

typedef struct {
    uint32_t next;               /* +0x00  the first node, or the list itself */
    uint32_t prev;               /* +0x04  the last node, or the list itself */
    uint32_t value;              /* +0x08  the callback; in the list itself, the count */
} CallbackNode;
_Static_assert(offsetof(CallbackNode, value) == 0x08, "CallbackNode layout");
_Static_assert(sizeof(CallbackNode) == 0x0C, "CallbackNode size");

static uint32_t callback_list_append(uint32_t callback)
{
    CallbackNode *list = GUEST(CallbackNode, CALLBACK_LIST_VA);
    const uint32_t bytes = (uint32_t)sizeof(CallbackNode), last = list->prev;
    uint32_t node = guest_thiscall(HEAP_ALLOC_16_VA, callback, 1, &bytes);
    if (node)
        *GUEST(CallbackNode, node) = (CallbackNode){ CALLBACK_LIST_VA, last, callback };
    list->prev = node;
    GUEST(CallbackNode, last)->next = node;
    return ++list->value;
}

/* the callback comes in ecx; the count is the result; two registers saved before the call */
void lists_glue_callback_list_append(void)
{
    uint32_t callback = g_ecx, entry = g_esp;
    g_esp = entry - 8u;
    g_eax = callback_list_append(callback);
    g_esp = entry;
    guest_return(0);
}

int lists_writes_callback_list_append(GuestRange *out, int max)
{
    uint32_t last = GUEST(const CallbackNode, CALLBACK_LIST_VA)->prev;
    int n = add_write_range(out, max, 0, CALLBACK_LIST_VA, (uint32_t)sizeof(CallbackNode));
    n = add_write_range(out, max, n, last, (uint32_t)sizeof(uint32_t));
    return memory_alloc_16_object_writes(out, max, n, (uint32_t)sizeof(CallbackNode));
}

/* 0x000E5220: for every member of a set whose kind is the one asked for, mark it (flag
 * 0x20) and release its links (owner_release_links). The kind is the member's
 * descriptor's; a descriptor of kind 7 stands for another one, whose kind counts instead.
 * Members without a descriptor are passed over. */
#define DESCRIPTOR_KIND_STANDS_FOR 7
#define MEMBER_LINKS_RELEASED 0x20u

typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t first_member; } MemberSet;        /* +0x0C */
typedef struct { uint8_t unknown_0x00[8]; uint32_t set; } MemberSetHolder;               /* +0x08 */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t next;               /* +0x10 */
    uint8_t  unknown_0x14[4];
    uint32_t descriptor;         /* +0x18  PoolDescriptor *, as PoolOwner has it */
    uint8_t  unknown_0x1C[0x10];
    uint32_t flags;              /* +0x2C */
} SetMember;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t stands_for; } StandInDescriptor;   /* +0x20 */
_Static_assert(offsetof(MemberSet, first_member) == 0x0C, "MemberSet layout");
_Static_assert(offsetof(SetMember, descriptor) == 0x18, "SetMember layout");
_Static_assert(offsetof(SetMember, flags) == 0x2C, "SetMember layout");
_Static_assert(offsetof(StandInDescriptor, stands_for) == 0x20, "StandInDescriptor layout");

static bool member_has_kind(const SetMember *m, int32_t kind)
{
    int32_t own;
    if (m->descriptor == 0)
        return false;
    own = GUEST(const PoolDescriptor, m->descriptor)->kind;
    if (own == DESCRIPTOR_KIND_STANDS_FOR)
        own = GUEST(const PoolDescriptor, GUEST(const StandInDescriptor, m->descriptor)->stands_for)->kind;
    return own == kind;
}

/* Returns what the original leaves behind: the last member's descriptor, or what
 * releasing that member returned; the set itself when it is empty. */
static uint32_t set_release_links_of_kind(const MemberSetHolder *holder, int32_t kind)
{
    uint32_t left = holder->set;
    uint32_t member_va = GUEST(const MemberSet, holder->set)->first_member;

    while (member_va) {
        SetMember *m = GUEST(SetMember, member_va);
        left = m->descriptor;
        if (member_has_kind(m, kind)) {
            m->flags |= MEMBER_LINKS_RELEASED;
            left = owner_release_links(member_va);
        }
        member_va = m->next;
    }
    return left;
}

/* thiscall, (kind); eax as described above */
void lists_glue_set_release_links_of_kind(void)
{
    g_eax = set_release_links_of_kind(GUEST(const MemberSetHolder, g_ecx), (int32_t)guest_arg(0));
    guest_return(4);
}

/* Each matching member's flags, and what releasing its links writes. The members' chains
 * may share a pool, so a release can see neighbours an earlier one changed; the ranges
 * from the entry state still cover it: a link's new neighbour is the one an earlier,
 * removed link had, and that link's own removal already declared it (the same goes for the
 * tail of its bucket). A set too large for the harness's ranges gives -1. */
int lists_writes_set_release_links_of_kind(GuestRange *out, int max)
{
    const MemberSetHolder *holder = GUEST(const MemberSetHolder, g_ecx);
    int32_t kind = (int32_t)guest_arg(0);
    uint32_t member_va = GUEST(const MemberSet, holder->set)->first_member;
    int n = 0;

    while (member_va) {
        const SetMember *m = GUEST(const SetMember, member_va);
        if (member_has_kind(m, kind)) {
            int more;
            n = add_write_range(out, max, n, member_va + (uint32_t)offsetof(SetMember, flags), sizeof(uint32_t));
            if (n < 0)
                return -1;
            more = release_links_ranges_for(out + n, max - n, member_va);
            if (more < 0)
                return -1;
            n += more;
        }
        member_va = m->next;
    }
    return n;
}

/* 0x000F3540: pass something on to every member of a circular list of listeners (their second
 * method), or to none when the caller asks to skip them. The next listener is read after the
 * call. */
typedef struct {
    uint32_t next;               /* +0x00  ListenerNode *; the list itself ends the walk */
    uint32_t unknown_0x04;
    uint32_t listener;           /* +0x08 */
} ListenerNode;
typedef struct { uint32_t unknown_0x00, tell; } ListenerClass;                     /* +0x04 */
_Static_assert(offsetof(ListenerNode, listener) == 0x08, "ListenerNode layout");

static void listeners_tell(uint32_t list_va, uint32_t what, bool skip)
{
    if (skip)
        return;
    for (uint32_t at = GUEST(const ListenerNode, list_va)->next; at != list_va; at = GUEST(const ListenerNode, at)->next) {
        const uint32_t listener = GUEST(const ListenerNode, at)->listener;
        guest_thiscall(GUEST(const ListenerClass, GUEST_U32(listener))->tell, listener, 1, &what);
    }
}

/* thiscall (what, skip: a byte); no caller reads a result. The listeners' methods have no bound
 * here: lod_writes_decline. */
void lists_glue_listeners_tell(void)
{
    const uint32_t entry = g_esp, what = guest_arg(0);
    const bool skip = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 12u;
    listeners_tell(g_ecx, what, skip);
    g_esp = entry;
    guest_return(8);
}

/* 0x000FAE50: the record a manager keeps for a key: the one in its list, or a new one appended to
 * it. The list says where in a record its link is. With no memory the links are set all the same
 * and the count goes up (kept): the last node's next is then what lies at that offset from 0. */
#define KEYED_RECORD_INIT_VA 0x000FA450u   /* thiscall (record), (key): 0x70 bytes, the key at +0x0C */
enum { KEYED_RECORD_BYTES = 0x70 };
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t key; } KeyedRecord;               /* +0x0C */
typedef struct { uint32_t next, prev, record; } KeyedRecordLink;
typedef struct {
    uint32_t next, prev;         /* +0x00, +0x04  the first and the last link, or the list itself */
    uint32_t unknown_0x08;
    uint32_t link_offset;        /* +0x0C */
    int32_t  count;              /* +0x10 */
} KeyedRecordList;
typedef struct { uint8_t unknown_0x000[0x3A0]; KeyedRecordList records; } KeyedRecordManager;   /* +0x3A0 */
_Static_assert(offsetof(KeyedRecord, key) == 0x0C, "KeyedRecord layout");
_Static_assert(offsetof(KeyedRecordList, count) == 0x10, "KeyedRecordList layout");
_Static_assert(offsetof(KeyedRecordManager, records) == 0x3A0, "KeyedRecordManager layout");

static uint32_t keyed_record_find(uint32_t list_va, uint32_t key)
{
    for (uint32_t link = GUEST(const KeyedRecordList, list_va)->next; link != list_va;
         link = GUEST(const KeyedRecordLink, link)->next) {
        const uint32_t record = GUEST(const KeyedRecordLink, link)->record;
        if (GUEST(const KeyedRecord, record)->key == key)
            return record;
    }
    return 0;
}

static void keyed_record_append(uint32_t list_va, uint32_t record)
{
    KeyedRecordList *list = GUEST(KeyedRecordList, list_va);
    const uint32_t link = list->link_offset + record, last = list->prev;
    if (link)
        *GUEST(KeyedRecordLink, link) = (KeyedRecordLink){ list_va, last, record };
    list->prev = link;
    GUEST(KeyedRecordLink, last)->next = link;
    list->count++;
}

static uint32_t keyed_record_get(uint32_t manager_va, uint32_t key)
{
    const uint32_t list_va = manager_va + (uint32_t)offsetof(KeyedRecordManager, records), bytes = KEYED_RECORD_BYTES;
    const uint32_t found = keyed_record_find(list_va, key);
    if (found)
        return found;
    uint32_t record = guest_thiscall(HEAP_ALLOC_16_VA, manager_va, 1, &bytes);
    if (record)
        record = guest_thiscall(KEYED_RECORD_INIT_VA, record, 1, &key);
    keyed_record_append(list_va, record);
    return GUEST(const KeyedRecordLink, GUEST(const KeyedRecordList, list_va)->prev)->record;
}

/* thiscall, one argument, ret 4, three saved registers; the result is the record */
void lists_glue_keyed_record_get(void)
{
    const uint32_t entry = g_esp, key = guest_arg(0);
    g_esp = entry - 12u;
    g_eax = keyed_record_get(g_ecx, key);
    g_esp = entry;
    guest_return(4);
}

/* Nothing for a key that is there. Otherwise the list, the last link's next, and a new object of
 * the record's size, which covers its link: -1 when the link would not lie inside it. */
int lists_writes_keyed_record_get(GuestRange *out, int max)
{
    const uint32_t list_va = g_ecx + (uint32_t)offsetof(KeyedRecordManager, records);
    const KeyedRecordList *list = GUEST(const KeyedRecordList, list_va);
    if (keyed_record_find(list_va, guest_arg(0)))
        return 0;
    if (list->link_offset > KEYED_RECORD_BYTES - (uint32_t)sizeof(KeyedRecordLink))
        return -1;
    int n = add_write_range(out, max, 0, list_va, sizeof(KeyedRecordList));
    n = add_write_range(out, max, n, list->prev, sizeof(uint32_t));
    return memory_alloc_16_object_writes(out, max, n, KEYED_RECORD_BYTES);
}

/* ---- a scene node's place in the scene's two maps */

#define NODE_SPHERE_TRANSFORM_VA 0x00093310u /* registers: out, sphere; (matrix) */
#define CELL_MAP_PLACE_VA        0x000F2CE0u /* thiscall (sphere, object, span) */
#define PLACED_CAMERA_GLOBAL_VA  0x00250E60u
typedef struct { uint8_t unknown_0x00[0xF0]; uint32_t scene; } PlacedCamera;             /* +0xF0 */
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t drawn_cells, lamp_cells; } PlacedScene;    /* +0x44  CellMap * */
typedef struct { uint8_t unknown_0x00[0x44]; PlacedSphere sphere; } PlacedBounds;        /* +0x44 */
enum { PLACED_THING_MOVES = 3, PLACED_LAMP = 6 };
enum { PLACED_THING_DRAWN = 0x08 };
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t kind;               /* +0x10  PLACED_... */
    uint32_t bounds;             /* +0x14  PlacedBounds * */
    uint8_t  flags;              /* +0x18 */
} PlacedThing;
enum { PLACED_NODE_IN_NO_MAP = 0x40000 };
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t thing;              /* +0x18  PlacedThing *: what hangs on it, a model or a lamp */
    uint32_t state;              /* +0x1C  the instance's own, with a PlacedBounds' sphere in it */
    uint8_t  unknown_0x20[0x0C];
    uint32_t flags;              /* +0x2C */
    uint8_t  unknown_0x30[0x20];
    float    world[4][4];        /* +0x50 */
    uint8_t  unknown_0x90[0x44];
    CellSpan span;               /* +0xD4 */
} PlacedNode;
_Static_assert(offsetof(PlacedNode, world) == 0x50, "PlacedNode layout");
_Static_assert(offsetof(PlacedNode, span) == 0xD4, "PlacedNode layout");

/* Whether a node belongs in a map, which, and where its sphere is kept. */
static bool node_cell_map(const PlacedNode *node, uint32_t *map_va, uint32_t *sphere_va)
{
    const uint32_t scene_va = GUEST(const PlacedCamera, GUEST_U32(PLACED_CAMERA_GLOBAL_VA))->scene;
    const PlacedThing *thing = GUEST(const PlacedThing, node->thing);
    uint32_t bounds;

    if (node->flags & PLACED_NODE_IN_NO_MAP || !scene_va || !node->thing)
        return false;
    bounds = thing->bounds;
    if (thing->flags & PLACED_THING_DRAWN) {
        if (thing->kind == PLACED_THING_MOVES && node->state)
            bounds = node->state;
    } else if (thing->kind != PLACED_LAMP) {
        return false;
    }
    *sphere_va = bounds + (uint32_t)offsetof(PlacedBounds, sphere);
    *map_va = thing->flags & PLACED_THING_DRAWN ? GUEST(const PlacedScene, scene_va)->drawn_cells
                                                : GUEST(const PlacedScene, scene_va)->lamp_cells;
    return true;
}

/* 0x000E2AB0: put a node that has moved into the cells its sphere touches now: a drawn thing into
 * the map of those, a lamp into the lamps'. Anything else is in neither. */
static void node_cells_place(uint32_t node_va, uint32_t moved_va)
{
    const uint32_t world_va = node_va + (uint32_t)offsetof(PlacedNode, world);
    const uint32_t arguments[3] = { moved_va, node_va, node_va + (uint32_t)offsetof(PlacedNode, span) };
    uint32_t sphere_va, map_va;

    if (!node_cell_map(GUEST(const PlacedNode, node_va), &map_va, &sphere_va))
        return;
    guest_call(NODE_SPHERE_TRANSFORM_VA, moved_va, sphere_va, 1, &world_va);
    guest_thiscall(CELL_MAP_PLACE_VA, map_va, 3, arguments);
}

/* thiscall, no arguments; plain ret; no caller reads a result */
void lists_glue_node_cells_place(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    node_cells_place(g_ecx, entry - (uint32_t)sizeof(PlacedSphere));
    g_esp = entry;
    guest_return(0);
}

/* As 0x00093310 works it out: v x M with the translation, and the radius times the length of M's
 * first row. */
static PlacedSphere node_sphere_moved(const PlacedSphere *s, const float m[4][4])
{
    const double x = m[0][0], y = m[0][1], z = m[0][2];
    const float square = (float)x87_add(x87_add(x87_mul(x, x), x87_mul(y, y)), x87_mul(z, z));
    return (PlacedSphere){ ((m[2][0] * s->z + m[1][0] * s->y) + s->x * m[0][0]) + m[3][0],
                           ((m[2][1] * s->z + m[0][1] * s->x) + m[1][1] * s->y) + m[3][1],
                           ((m[2][2] * s->z + m[0][2] * s->x) + m[1][2] * s->y) + m[3][2],
                           (float)x87_mul(x87_round(sqrt((double)square)), s->radius) };
}

/* The node's own span always; what lists_writes_cell_map_place says, for the sphere it will be
 * handed. */
int lists_writes_node_cells_place(GuestRange *out, int max)
{
    const PlacedNode *node = GUEST(const PlacedNode, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacedNode, span), sizeof(CellSpan));
    uint32_t sphere_va, map_va;

    if (!node_cell_map(node, &map_va, &sphere_va))
        return n;
    const CellMap *map = GUEST(const CellMap, map_va);
    const CellMapSize *size = GUEST(const CellMapSize, map_va);
    const PlacedSphere s = node_sphere_moved(GUEST(const PlacedSphere, sphere_va), node->world);
    const float scale = map->cells_per_unit;
    CellRect r = {
        cell_integer(floor((double)(((s.x - s.radius) - map->origin_x) * scale))),
        cell_integer(floor((double)(((s.y - s.radius) - map->origin_y) * scale))),
        cell_integer(ceil((double)(((s.x + s.radius) - map->origin_x) * scale))),
        cell_integer(ceil((double)(((s.radius + s.y) - map->origin_y) * scale))),
    };
    r = cell_rect_clamp(&r, size);
    if (cell_span_is(&node->span, &r))
        return n;
    n = add_write_range(out, max, n, map_va + (uint32_t)offsetof(CellMap, pool.free_head), 2);
    return cell_map_place_ranges(out, max, n, map, size, node->span.first, &r);
}

/* 0x000E53A0: prepare a scene's two maps of cells (+0x44, +0x48) for a list of nodes. The sphere around everything
 * is worked out first: each node with a thing on it adds the thing's sphere, moved by the node's matrix M:
 *     centre = v M,   radius = |first row of M| r
 * Then both maps get ceil(2 R / 30) cells each way from (x - R, y - R) on: one with cells of 30 for 20000
 * entries, one with cells of 70 for 2000 (the same number of cells, kept). At last every node is put in. */
#define SCENE_SQRT_VA           0x000D4160u  /* (float), result on the x87 */
#define SCENE_POINT_MOVE_VA     0x000D68C0u  /* registers: out, v; (matrix) */
#define SCENE_SPHERE_GROW_VA    0x000D7330u  /* thiscall (sphere): sphere_grow */
#define SCENE_NODE_PLACE_VA     0x000E2AB0u  /* thiscall (): node_cells_place */
#define CELL_MAP_CONSTRUCT_VA   0x000F2B20u  /* thiscall (entries, across, down, cell size, origin); not readable yet */
#define SCENE_CELLS_ALLOCATE_VA 0x0006B6F0u  /* (bytes) */
#define SCENE_FLOAT_2_VA        0x00226194u
#define SCENE_CELLS_PER_UNIT_VA 0x0023476Cu  /* 1 / 30 */
enum { CELL_MAP_BYTES = 0x4C, DRAWN_CELL_ENTRIES = 20000, LAMP_CELL_ENTRIES = 2000 };
typedef struct { int32_t count; uint32_t unknown_0x04; uint32_t nodes; } SceneNodeList;  /* +0x08  PlacedNode ** */
typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t drawn_cells, lamp_cells;                                         /* +0x44 */
    PlacedSphere sphere;         /* +0x4C */
} BoundedScene;
_Static_assert(offsetof(BoundedScene, sphere) == 0x4C, "BoundedScene layout");
typedef struct { uint8_t unknown_0x00[4]; float origin[2]; PlacedSphere moved, copy; } SceneBoundsFrame;  /* locals */
_Static_assert(sizeof(SceneBoundsFrame) == 0x2C, "SceneBoundsFrame size");

static uint32_t scene_float_bits(float value) { uint32_t bits; memcpy(&bits, &value, sizeof bits); return bits; }

/* the thing's sphere in the scene, into the frame, twice (the second is handed on) */
static void scene_node_sphere(const PlacedNode *node, uint32_t node_va, uint32_t frame_va)
{
    SceneBoundsFrame *f = GUEST(SceneBoundsFrame, frame_va);
    const float x = node->world[0][0], y = node->world[0][1], z = node->world[0][2];
    const uint32_t square = scene_float_bits(x * x + y * y + z * z), matrix = node_va + (uint32_t)offsetof(PlacedNode, world);
    const uint32_t sphere_va = GUEST(const PlacedThing, node->thing)->bounds + (uint32_t)offsetof(PlacedBounds, sphere);

    guest_thiscall(SCENE_SQRT_VA, 0, 1, &square);
    f->moved.radius = (float)x87_mul(guest_pop_st0(), (double)GUEST(const PlacedSphere, sphere_va)->radius);
    guest_call(SCENE_POINT_MOVE_VA, frame_va + (uint32_t)offsetof(SceneBoundsFrame, moved), sphere_va, 1, &matrix);
    f->copy = f->moved;
}

static void scene_bounds_work_out(uint32_t scene_va, const SceneNodeList *list, uint32_t frame_va)
{
    const uint32_t copy_va = frame_va + (uint32_t)offsetof(SceneBoundsFrame, copy);
    bool first = true;

    for (int32_t i = 0; i < list->count; i++) {
        const uint32_t node_va = GUEST(const uint32_t, list->nodes)[i];
        const PlacedNode *node = GUEST(const PlacedNode, node_va);
        if (!node->thing)
            continue;
        scene_node_sphere(node, node_va, frame_va);
        if (first)
            GUEST(BoundedScene, scene_va)->sphere = GUEST(const SceneBoundsFrame, frame_va)->moved;
        else
            guest_thiscall(SCENE_SPHERE_GROW_VA, scene_va + (uint32_t)offsetof(BoundedScene, sphere), 1, &copy_va);
        first = false;
    }
}

static uint32_t scene_cells_across(float radius)
{
    const uint32_t cells = scene_float_bits(radius * *GUEST(const float, SCENE_FLOAT_2_VA) * *GUEST(const float, SCENE_CELLS_PER_UNIT_VA));
    guest_thiscall(CELL_CEIL_VA, 0, 1, &cells);
    return guest_thiscall(CELL_TO_INTEGER_VA, 0, 0, NULL);       /* takes the ceiling where it is, on the x87 */
}

static uint32_t scene_cell_map_make(uint32_t entries, uint32_t across, uint32_t down, float cell, uint32_t origin_va)
{
    const uint32_t bytes = CELL_MAP_BYTES, how[5] = { entries, across, down, scene_float_bits(cell), origin_va };
    const uint32_t map = guest_thiscall(SCENE_CELLS_ALLOCATE_VA, 0, 1, &bytes);
    return map ? guest_thiscall(CELL_MAP_CONSTRUCT_VA, map, 5, how) : 0;
}

static void scene_cells_prepare(uint32_t scene_va, const SceneNodeList *list, uint32_t frame_va)
{
    BoundedScene *scene = GUEST(BoundedScene, scene_va);
    float *origin = GUEST(SceneBoundsFrame, frame_va)->origin;
    const uint32_t origin_va = frame_va + (uint32_t)offsetof(SceneBoundsFrame, origin);

    scene_bounds_work_out(scene_va, list, frame_va);
    const uint32_t across = scene_cells_across(scene->sphere.radius), down = scene_cells_across(scene->sphere.radius);
    origin[0] = scene->sphere.x - scene->sphere.radius;
    origin[1] = scene->sphere.y - scene->sphere.radius;
    scene->drawn_cells = scene_cell_map_make(DRAWN_CELL_ENTRIES, across, down, 30.0f, origin_va);
    scene->lamp_cells = scene_cell_map_make(LAMP_CELL_ENTRIES, across, down, 70.0f, origin_va);
    for (int32_t i = 0; i < list->count; i++)
        guest_thiscall(SCENE_NODE_PLACE_VA, GUEST(const uint32_t, list->nodes)[i], 0, NULL);
}

/* thiscall (list); ret 4; 0x2C bytes of locals and four saved registers; the one caller reads no result. The two
 * maps are 240 KB and more: lod_writes_decline. */
void lists_glue_scene_cells_prepare(void)
{
    const uint32_t entry = g_esp, list = guest_arg(0);
    g_esp = entry - 0x3Cu;
    scene_cells_prepare(g_ecx, GUEST(const SceneNodeList, list), entry - (uint32_t)sizeof(SceneBoundsFrame));
    g_esp = entry;
    guest_return(4);
}

/* 0x000FA240: the scene node at a path of names with dots between them, from the node at the owner's +0xC0 down.
 * 0x000FA1B0 finds each under the one before it, and makes it when it is not there. The path is cut to
 * 255 characters. */
#define PATH_COPY_VA        0x000D52A0u      /* registers: to, from; (bytes) */
#define PATH_FIND_CHAR_VA   0x000D52F0u      /* registers: text, character (low byte) -> where, or 0 */
#define CHILD_NODE_GET_VA   0x000FA1B0u      /* thiscall (parent, name); not readable yet */
enum { NODE_PATH_BYTES = 0x100 };
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t root[1]; } NodePathOwner;                       /* +0xC0 */
_Static_assert(offsetof(NodePathOwner, root) == 0xC0, "NodePathOwner layout");

static uint32_t scene_node_at_path(uint32_t owner_va, uint32_t path_va, uint32_t buffer_va)
{
    const uint32_t bytes = NODE_PATH_BYTES;
    uint32_t node = owner_va + (uint32_t)offsetof(NodePathOwner, root), name = buffer_va, dot;

    guest_call(PATH_COPY_VA, buffer_va, path_va, 1, &bytes);
    do {
        dot = guest_call(PATH_FIND_CHAR_VA, name, '.', 0, NULL);
        if (dot)
            *GUEST(char, dot) = '\0';
        const uint32_t child[2] = { node, name };
        node = guest_thiscall(CHILD_NODE_GET_VA, owner_va, 2, child);
        name = dot + 1u;
    } while (dot);
    return node;
}

/* thiscall (path); ret 4; the buffer and four saved registers. A node made is allocated and hung on its parent:
 * lod_writes_decline. */
void lists_glue_scene_node_at_path(void)
{
    const uint32_t entry = g_esp, path = guest_arg(0);
    g_esp = entry - 0x110u;
    g_eax = scene_node_at_path(g_ecx, path, entry - NODE_PATH_BYTES);
    g_esp = entry;
    guest_return(4);
}

/* 0x000FDAC0: deliver every message waiting in the global queue, oldest first. Each is taken out of
 * the queue, and its node given back, before the object it is for (its first word) hears it in slot
 * +0x10; what that queues in turn is delivered too. */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t deliver; } QueueOwnerVtable;       /* +0x10: (record) */
_Static_assert(offsetof(QueueOwnerVtable, deliver) == 0x10, "QueueOwnerVtable layout");
typedef struct { uint32_t value[5]; } QueueRecord;

static void queue_take_first(uint32_t queue_va, QueueRecord *record)
{
    List20 *queue = GUEST(List20, queue_va);
    const uint32_t node_va = queue->next;
    ListNode20 *node = GUEST(ListNode20, node_va);
    memcpy(record, node->value, sizeof *record);
    GUEST(ListNode20, node->prev)->next = node->next;
    GUEST(ListNode20, node->next)->prev = node->prev;
    node->next = 0;
    node->prev = 0;
    queue->length--;
    node->next = queue->free_list;
    queue->free_list = node_va;
    queue->count--;
}

static void queue_deliver_all(uint32_t record_va)
{
    while (GUEST(const List20, GUEST_U32(QUEUE_VA))->count) {
        QueueRecord *record = GUEST(QueueRecord, record_va);
        queue_take_first(GUEST_U32(QUEUE_VA), record);
        const uint32_t owner = record->value[0];
        guest_thiscall(GUEST(const QueueOwnerVtable, GUEST_U32(owner))->deliver, owner, 1, &record_va);
    }
}

/* no arguments, plain ret; no result. The record is the frame, one saved register below it. */
void lists_glue_queue_deliver_all(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 24u;
    queue_deliver_all(entry - 20u);
    g_esp = entry;
    guest_return(0);
}

/* ---- a list with its own pool of nodes: the ring's head, then a Pool75470 and the count of nodes that are
 * out of it ---- */
#define HEAP_CONTEXT_VA    0x000D8110u    /* () -> the allocator in use */
#define POOL_THREAD_FREE_VA 0x000507B0u   /* thiscall (): pool_thread_free_list */
typedef struct {
    uint32_t  next, prev;        /* +0x00  the head is a node */
    uint32_t  unknown_0x08;
    Pool75470 pool;              /* +0x0C  its first word counts the list's nodes */
    uint32_t  nodes_out;         /* +0x24 */
} OwnPoolList;
_Static_assert(offsetof(OwnPoolList, pool) == 0x0C, "OwnPoolList layout");
_Static_assert(offsetof(OwnPoolList, nodes_out) == 0x24, "OwnPoolList layout");
typedef struct { uint32_t unknown_0x00, allocate, free; } HeapClass;     /* +0x04: (bytes, align), +0x08: (block) */
_Static_assert(offsetof(HeapClass, allocate) == HEAP_ALLOC_SLOT, "HeapClass layout");
_Static_assert(offsetof(HeapClass, free) == HEAP_FREE_SLOT, "HeapClass layout");

static uint32_t heap_context(void) { return guest_thiscall(HEAP_CONTEXT_VA, 0, 0, NULL); }
static const HeapClass *heap_class(uint32_t heap) { return GUEST(const HeapClass, GUEST_U32(heap)); }

/* 0x00075430: give back a pool's memory, if it is a block of its own (Pool75470's flag). */
static void pool_release(uint32_t pool_va)
{
    const Pool75470 *pool = GUEST(const Pool75470, pool_va);
    if (!pool->flag_0x10)
        return;
    const uint32_t block = pool->base_0x0C;
    const uint32_t heap = heap_context();
    guest_thiscall(heap_class(heap)->free, heap, 1, &block);
}

/* thiscall, plain ret, one saved register; no result */
void lists_glue_pool_release(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    pool_release(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the pool itself is not written; it is declared so that every path is compared */
int lists_writes_pool_release(GuestRange *out, int max)
{
    const Pool75470 *pool = GUEST(const Pool75470, g_ecx);
    const int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof *pool);
    return pool->flag_0x10 ? memory_free_writes(out, max, n, pool->base_0x0C) : n;
}

/* 0x00081140: construct such a list, empty, with a block of its own for `count` nodes of three words. */
enum { POOLED_NODE_BYTES = 12, POOLED_NODE_ALIGN = 16 };

static uint32_t pooled_list_construct(uint32_t list_va, uint32_t count)
{
    OwnPoolList *list = GUEST(OwnPoolList, list_va);
    const uint32_t block[2] = { count * POOLED_NODE_BYTES, POOLED_NODE_ALIGN };
    list->next = list_va;
    list->prev = list_va;
    list->unknown_0x08 = 0;
    list->pool.field_0x00 = 0;
    list->pool.count_0x04 = (int32_t)count;
    list->pool.size_0x08 = POOLED_NODE_BYTES;
    const uint32_t heap = heap_context();
    list->pool.base_0x0C = guest_thiscall(heap_class(heap)->allocate, heap, 2, block);
    list->pool.flag_0x10 = 1;
    guest_thiscall(POOL_THREAD_FREE_VA, list_va + (uint32_t)offsetof(OwnPoolList, pool), 0, NULL);
    list->nodes_out = 0;
    return list_va;
}

/* thiscall, one argument, ret 4, three saved registers; the list's address */
void lists_glue_pooled_list_construct(void)
{
    const uint32_t entry = g_esp, count = guest_arg(0);
    g_esp = entry - 12u;
    g_eax = pooled_list_construct(g_ecx, count);
    g_esp = entry;
    guest_return(4);
}

int lists_writes_pooled_list_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(OwnPoolList));
    return memory_alloc_16_object_writes(out, max, n, guest_arg(0) * POOLED_NODE_BYTES);
}

/* 0x000748F0: put a value of four words into a list before a node, and store the new node through the first
 * argument. Without memory both neighbours are linked to 0 and the count goes up all the same (kept). */
typedef struct { uint32_t word[4]; } ListValue16;
typedef struct { uint32_t next, prev; ListValue16 value; } ListNode16;
_Static_assert(sizeof(ListNode16) == 0x18, "ListNode16 size");
typedef struct { uint32_t next, prev; int32_t count; } NodeCountList;      /* the head is a node */
_Static_assert(offsetof(NodeCountList, count) == 0x08, "NodeCountList layout");

static uint32_t list_insert_value16(uint32_t list_va, uint32_t before, uint32_t value_va)
{
    const uint32_t bytes = (uint32_t)sizeof(ListNode16);
    const uint32_t after = GUEST(const ListNode16, before)->prev;
    const uint32_t node = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
    if (node)
        *GUEST(ListNode16, node) = (ListNode16){ before, after, *GUEST(const ListValue16, value_va) };
    GUEST(ListNode16, before)->prev = node;
    GUEST(ListNode16, after)->next = node;
    GUEST(NodeCountList, list_va)->count++;
    return node;
}

/* thiscall (where the node goes, the node after it, the value's address), ret 12, three saved registers;
 * eax = where it stored */
void lists_glue_list_insert_value16(void)
{
    const uint32_t entry = g_esp, out_va = guest_arg(0), before = guest_arg(1), value = guest_arg(2);
    g_esp = entry - 12u;
    GUEST_U32(out_va) = list_insert_value16(g_ecx, before, value);
    g_eax = out_va;
    g_esp = entry;
    guest_return(12);
}

int lists_writes_list_insert_value16(GuestRange *out, int max)
{
    const uint32_t before = guest_arg(1), after = GUEST(const ListNode16, before)->prev;
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    n = add_write_range(out, max, n, before + (uint32_t)offsetof(ListNode16, prev), sizeof(uint32_t));
    n = add_write_range(out, max, n, after + (uint32_t)offsetof(ListNode16, next), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(NodeCountList, count), sizeof(int32_t));
    return memory_alloc_16_object_writes(out, max, n, (uint32_t)sizeof(ListNode16));
}

/* 0x000709E0: take the nodes from `first` up to `last` out of a list that owns its members: unlink and free
 * each node, then delete its member. The members' destructors are their own: objects_writes_decline. */
typedef struct { uint32_t next, prev, member; } OwningNode;
typedef struct { uint32_t next, prev, unknown_0x08; int32_t count; } OwningList;         /* +0x0C */
_Static_assert(offsetof(OwningList, count) == 0x0C, "OwningList layout");
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t destroy; } OwnedMemberClass;       /* +0x0C: (1: free it) */
_Static_assert(offsetof(OwnedMemberClass, destroy) == 0x0C, "OwnedMemberClass layout");

static uint32_t owning_node_remove(OwningList *list, uint32_t node_va)
{
    const uint32_t and_free = 1;
    OwningNode *node = GUEST(OwningNode, node_va);
    const uint32_t member = node->member, next = node->next, prev = node->prev;
    GUEST(OwningNode, prev)->next = next;
    GUEST(OwningNode, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    game_free(node_va);
    list->count--;
    if (member)
        guest_thiscall(GUEST(const OwnedMemberClass, GUEST_U32(member))->destroy, member, 1, &and_free);
    return next;
}

static void owning_list_erase(OwningList *list, uint32_t first, uint32_t last)
{
    for (uint32_t node = first; node != last;)
        node = owning_node_remove(list, node);
}

/* thiscall, two arguments, ret 8, four saved registers; no result */
void lists_glue_owning_list_erase(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    owning_list_erase(GUEST(OwningList, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}

/* 0x00081380: destroy the object of the class with the vtable at 0x0022D3A8 (a listener with a OwnPoolList of
 * others and one it owns): take it off the world's three lists, empty its own, delete what it owns, give the
 * pool's memory back, then the listener's own part. The list is emptied a second time, as its destructor
 * does. What it calls is other objects' code: objects_writes_decline. */
#define LISTENER_LIST_VTABLE  0x0022D3A8u
#define LISTENER_WORLD_VA     0x00286768u
#define LISTENER_TAKE_OFF_VA  0x0002FB70u    /* thiscall (listener) */
#define LISTENER_BASE_END_VA  0x00111590u    /* thiscall () */
#define POOLED_LIST_ERASE_VA  0x0006D510u    /* thiscall (where the end goes, from, to) */
static const uint32_t k_listened_lists[3] = { 0x30A0, 0x30D8, 0x3148 };                  /* in the world */
typedef struct {
    uint32_t   vtable;
    uint8_t    unknown_0x04[0x0C];
    OwnPoolList list;             /* +0x10 */
    uint32_t   owned;            /* +0x38  deleted through its slot +0x24 */
} ListenerWithList;
_Static_assert(offsetof(ListenerWithList, list) == 0x10, "ListenerWithList layout");
_Static_assert(offsetof(ListenerWithList, owned) == 0x38, "ListenerWithList layout");
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t destroy; } OwnedListenerClass;     /* +0x24: (1: free it) */
_Static_assert(offsetof(OwnedListenerClass, destroy) == 0x24, "OwnedListenerClass layout");

static void pooled_list_empty(uint32_t list_va, uint32_t end_va)
{
    const uint32_t all[3] = { end_va, GUEST(const OwnPoolList, list_va)->next, list_va };
    guest_thiscall(POOLED_LIST_ERASE_VA, list_va, 3, all);
}

static void listener_with_list_destruct(uint32_t object_va, uint32_t local_va)
{
    ListenerWithList *object = GUEST(ListenerWithList, object_va);
    const uint32_t list_va = object_va + (uint32_t)offsetof(ListenerWithList, list), and_free = 1;
    object->vtable = LISTENER_LIST_VTABLE;
    const uint32_t world = GUEST_U32(LISTENER_WORLD_VA);
    for (int i = 0; i < 3; i++)
        guest_thiscall(LISTENER_TAKE_OFF_VA, world + k_listened_lists[i], 1, &object_va);
    pooled_list_empty(list_va, local_va);
    if (object->owned)
        guest_thiscall(GUEST(const OwnedListenerClass, GUEST_U32(object->owned))->destroy, object->owned, 1, &and_free);
    pooled_list_empty(list_va, local_va);
    pool_release(list_va + (uint32_t)offsetof(OwnPoolList, pool));
    guest_thiscall(LISTENER_BASE_END_VA, object_va, 0, NULL);
}

/* thiscall, plain ret; a word of locals and two saved registers; no result */
void lists_glue_listener_with_list_destruct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    listener_with_list_destruct(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* ---- three keepers of objects that end with the level: each dooms its members, has the world delete what is
 * doomed, leaves the world's lists of listeners and frees its arrays. Taking a node off a list is written out
 * where 0x0002FB70 is called elsewhere. */
#define DOOM_OBJECT_VA       0x00104E90u     /* thiscall on the world (object): world_doom_object, below */
#define DELETE_DOOMED_VA     0x00105170u     /* thiscall on the world (): delete every doomed object now */
#define KEEPER_POOL_END_VA   0x00075430u     /* thiscall on a pool () */
#define KEEPER_LUA_UNREF_VA  0x00139270u     /* thiscall on the Lua state (reference) */
#define SHARED_POOL_PLACE_VA 0x0025FC80u
#define POLLED_SET_CLASS     0x0022C248u
#define POWERUP_KEEPER_CLASS 0x0022E94Cu
#define CHARACTER_GROUP_CLASS 0x0022EDDCu
typedef struct { uint32_t next, prev, listener; } WorldListenerNode;
typedef struct {
    uint8_t     unknown_0x0000[0x3048];
    uint32_t    lua;             /* +0x3048 */
    uint8_t     unknown_0x304C[0x64];
    OwnPoolList listeners_30b0;  /* +0x30B0 */
    uint8_t     unknown_0x30D8[0x10];
    OwnPoolList listeners_30e8;  /* +0x30E8 */
    uint8_t     unknown_0x3110[0x48];
    OwnPoolList listeners_3158;  /* +0x3158 */
} WorldOfListeners;
_Static_assert(sizeof(OwnPoolList) == 0x28, "OwnPoolList size");
_Static_assert(offsetof(WorldOfListeners, lua) == 0x3048, "WorldOfListeners layout");
_Static_assert(offsetof(WorldOfListeners, listeners_30b0) == 0x30B0, "WorldOfListeners layout");
_Static_assert(offsetof(WorldOfListeners, listeners_30e8) == 0x30E8, "WorldOfListeners layout");
_Static_assert(offsetof(WorldOfListeners, listeners_3158) == 0x3158, "WorldOfListeners layout");
typedef struct { uint32_t count, capacity, data; } KeptObjects;            /* data: uint32_t[] of the heap */

static uint32_t listening_world(void) { return GUEST_U32(LISTENER_WORLD_VA); }

static void world_listener_leave(size_t list_offset, uint32_t listener)
{
    const uint32_t list_va = listening_world() + (uint32_t)list_offset;
    OwnPoolList *list = GUEST(OwnPoolList, list_va);
    uint32_t node_va = list->next;
    while (node_va != list_va && GUEST(const WorldListenerNode, node_va)->listener != listener)
        node_va = GUEST(const WorldListenerNode, node_va)->next;
    if (node_va == list_va)
        return;
    WorldListenerNode *node = GUEST(WorldListenerNode, node_va);
    const uint32_t next = node->next, prev = node->prev;
    GUEST(WorldListenerNode, prev)->next = next;
    GUEST(WorldListenerNode, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    list->pool.field_0x00--;
    node->next = list->pool.free_0x14;
    list->pool.free_0x14 = node_va;
    list->nodes_out--;
}

static void doomed_delete(void) { guest_thiscall(DELETE_DOOMED_VA, listening_world(), 0, NULL); }

/* count and array are looked up again after each, as the objects told may change them */
static void kept_objects_doom(const KeptObjects *kept)
{
    for (uint32_t place = kept->data; place != kept->data + kept->count * (uint32_t)sizeof(uint32_t);
         place += (uint32_t)sizeof(uint32_t)) {
        const uint32_t object = GUEST_U32(place);
        guest_thiscall(DOOM_OBJECT_VA, listening_world(), 1, &object);
    }
}

/* erase all of it (nothing is behind the last to move down) and free the array */
static void kept_objects_end(KeptObjects *kept)
{
    kept->count = 0;
    game_free(kept->data);
}

/* 0x00076240: the set of polled objects (0x00076420 constructs it), the pool all share, and its own */
typedef struct {
    uint32_t    vtable;
    uint8_t     unknown_0x04[0x0C];
    KeptObjects members;         /* +0x10 */
    Pool75470   elements;        /* +0x1C  the pool's nodes follow */
} PolledSetKeeper;
_Static_assert(offsetof(PolledSetKeeper, members) == 0x10, "PolledSetKeeper layout");
_Static_assert(offsetof(PolledSetKeeper, elements) == 0x1C, "PolledSetKeeper layout");

static void shared_pool_end(void)
{
    const uint32_t pool = GUEST_U32(SHARED_POOL_PLACE_VA);
    if (pool) {
        guest_thiscall(KEEPER_POOL_END_VA, pool, 0, NULL);
        game_free(pool);
    }
    GUEST_U32(SHARED_POOL_PLACE_VA) = 0;
}

static void polled_set_destruct(uint32_t set_va)
{
    PolledSetKeeper *set = GUEST(PolledSetKeeper, set_va);
    set->vtable = POLLED_SET_CLASS;
    kept_objects_doom(&set->members);
    doomed_delete();
    world_listener_leave(offsetof(WorldOfListeners, listeners_3158), set_va);
    world_listener_leave(offsetof(WorldOfListeners, listeners_30b0), set_va);
    world_listener_leave(offsetof(WorldOfListeners, listeners_30e8), set_va);
    shared_pool_end();
    guest_thiscall(KEEPER_POOL_END_VA, set_va + (uint32_t)offsetof(PolledSetKeeper, elements), 0, NULL);
    kept_objects_end(&set->members);
    guest_thiscall(LISTENER_BASE_END_VA, set_va, 0, NULL);
}

/* 0x000894E0: the powerups' keeper (0x000896C0 constructs it), which has a script function too */
typedef struct {
    uint32_t    vtable;
    KeptObjects members;         /* +0x04 */
    uint32_t    script_function; /* +0x10  a reference, -2 for none */
    KeptObjects others;          /* +0x14 */
} PowerupKeeperObject;
_Static_assert(offsetof(PowerupKeeperObject, others) == 0x14, "PowerupKeeperObject layout");

static void powerup_keeper_destruct(uint32_t keeper_va)
{
    PowerupKeeperObject *keeper = GUEST(PowerupKeeperObject, keeper_va);
    keeper->vtable = POWERUP_KEEPER_CLASS;
    doomed_delete();
    kept_objects_doom(&keeper->members);
    doomed_delete();
    world_listener_leave(offsetof(WorldOfListeners, listeners_30e8), keeper_va);
    const uint32_t reference = keeper->script_function;
    guest_thiscall(KEEPER_LUA_UNREF_VA, GUEST(const WorldOfListeners, listening_world())->lua, 1, &reference);
    kept_objects_end(&keeper->others);
    kept_objects_end(&keeper->members);
}

/* 0x0008D880: the characters' group (0x0008DBB0 constructs it): the list of all, and two of some */
typedef struct {
    uint32_t    vtable;
    KeptObjects lists[3];        /* +0x04  the first has them all */
} CharacterGroupKeeper;
_Static_assert(offsetof(CharacterGroupKeeper, lists) == 0x04, "CharacterGroupKeeper layout");

static void character_group_destruct(uint32_t group_va)
{
    CharacterGroupKeeper *group = GUEST(CharacterGroupKeeper, group_va);
    group->vtable = CHARACTER_GROUP_CLASS;
    kept_objects_doom(&group->lists[0]);
    doomed_delete();
    world_listener_leave(offsetof(WorldOfListeners, listeners_30e8), group_va);
    world_listener_leave(offsetof(WorldOfListeners, listeners_3158), group_va);
    for (int i = 2; i >= 0; i--)
        kept_objects_end(&group->lists[i]);
}

/* thiscall, plain ret (the first ends in a tail jump); four saved registers; the callers, their classes'
 * deleting destructors, read no result. Other objects' destructors run: lists_writes_decline. */
void lists_glue_polled_set_destruct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    polled_set_destruct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_powerup_keeper_destruct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    powerup_keeper_destruct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_character_group_destruct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    character_group_destruct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00081420: construct the object 0x00081380 (above) destroys: the session, kept at *0x0025FCEC. It joins the
 * same three lists of the world, and is put under a name in the table of the world's +0x3050. */
#define LISTENER_BASE_CONSTRUCT_VA 0x00111620u   /* thiscall () */
#define LISTENER_LIST_BASE_VTABLE  0x0022F788u
#define POOLED_LIST_CONSTRUCT_VA   0x00081140u   /* thiscall (nodes): pooled_list_construct */
#define LISTENER_PUT_ON_VA         0x0009E310u   /* thiscall (listener) */
#define NAMED_OBJECT_ADD_VA        0x00081280u   /* thiscall (name's hash, object) */
#define SESSION_NAME               0xF4B454D4u
enum { SESSION_LIST_NODES = 16 };
typedef struct { uint8_t unknown_0x0000[0x3050]; uint32_t named_objects; } WorldNamedObjects;    /* +0x3050 */
_Static_assert(offsetof(WorldNamedObjects, named_objects) == 0x3050, "WorldNamedObjects layout");

static uint32_t listener_with_list_construct(uint32_t object_va)
{
    static const uint32_t k_nodes = SESSION_LIST_NODES;
    ListenerWithList *object = GUEST(ListenerWithList, object_va);
    guest_thiscall(LISTENER_BASE_CONSTRUCT_VA, object_va, 0, NULL);
    object->vtable = LISTENER_LIST_BASE_VTABLE;
    guest_thiscall(POOLED_LIST_CONSTRUCT_VA, object_va + (uint32_t)offsetof(ListenerWithList, list), 1, &k_nodes);
    object->vtable = LISTENER_LIST_VTABLE;
    object->owned = 0;
    const uint32_t world = listening_world();
    for (int i = 0; i < 3; i++)
        guest_thiscall(LISTENER_PUT_ON_VA, world + k_listened_lists[i], 1, &object_va);
    const uint32_t named[2] = { SESSION_NAME, object_va };
    guest_thiscall(NAMED_OBJECT_ADD_VA, GUEST(const WorldNamedObjects, listening_world())->named_objects, 2, named);
    return object_va;
}

/* thiscall, plain ret, two saved registers; the object's address. Memory is taken and the table may grow:
 * lists_writes_decline. */
void lists_glue_listener_with_list_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = listener_with_list_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0006B080: destroy the object that has the level's landing zones (vtable 0x0022B360; its library is in
 * script.c): take it off the world's list, have its zones deleted with the list's nodes, give the pool's
 * memory back, then the listener's own part. */
#define LANDING_ZONES_VTABLE  0x0022B360u
#define HELD_LIST_CLEAR_VA    0x001053E0u    /* thiscall on the list () */

static void landing_zones_destruct(uint32_t object_va, uint32_t local_va)
{
    const uint32_t list_va = object_va + (uint32_t)offsetof(ListenerWithList, list);
    GUEST(ListenerWithList, object_va)->vtable = LANDING_ZONES_VTABLE;
    guest_thiscall(LISTENER_TAKE_OFF_VA, GUEST_U32(LISTENER_WORLD_VA) + k_listened_lists[1], 1, &object_va);
    guest_thiscall(HELD_LIST_CLEAR_VA, list_va, 0, NULL);
    pooled_list_empty(list_va, local_va);
    pool_release(list_va + (uint32_t)offsetof(OwnPoolList, pool));
    guest_thiscall(LISTENER_BASE_END_VA, object_va, 0, NULL);
}

/* thiscall, plain ret; a word of locals and two saved registers; the deleting destructor 0x0006B060 reads no
 * result. The zones are other objects' code: lists_writes_decline. */
void lists_glue_landing_zones_destruct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    landing_zones_destruct(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}


/* 0x0002FAF0: take the first node with a value out of a list and free it. *out gets the node after it.
 * When no node has the value, the list's own head is taken out and freed (as written: kept). */
typedef struct { uint32_t next, prev, value; } ValueNode;                  /* the list's head is a node's first two */
typedef struct { uint32_t next, prev, unknown_0x08; uint32_t count; } ValueList;           /* +0x0C */
_Static_assert(offsetof(ValueList, count) == 0x0C, "ValueList layout");

static uint32_t value_list_find(uint32_t list_va, uint32_t value)
{
    uint32_t node = GUEST(const ValueList, list_va)->next;
    while (node != list_va && GUEST(const ValueNode, node)->value != value)
        node = GUEST(const ValueNode, node)->next;
    return node;
}

static uint32_t value_list_remove(uint32_t list_va, uint32_t out, uint32_t value)
{
    const uint32_t node_va = value_list_find(list_va, value);
    ValueNode *node = GUEST(ValueNode, node_va);
    const uint32_t next = node->next, prev = node->prev;
    GUEST(ValueNode, prev)->next = next;
    GUEST(ValueNode, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    game_free(node_va);
    GUEST(ValueList, list_va)->count--;
    GUEST_U32(out) = next;
    return out;
}

/* thiscall (out, value), ret 8, two saved registers; out is the result */
void lists_glue_value_list_remove(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), value = guest_arg(1);
    g_esp = entry - 8u;
    g_eax = value_list_remove(g_ecx, out, value);
    g_esp = entry;
    guest_return(8);
}

/* The answer, the count, the links around the node, and the node's free. -1 for a value that is not in
 * the list: freeing the head of a list corrupts the heap, and what that writes has no bound. */
int lists_writes_value_list_remove(GuestRange *out, int max)
{
    const uint32_t node_va = value_list_find(g_ecx, guest_arg(1));
    const ValueNode *node = GUEST(const ValueNode, node_va);
    if (node_va == g_ecx)
        return -1;
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx, sizeof(ValueList));
    n = add_write_range(out, max, n, node_va, 2u * (uint32_t)sizeof(uint32_t));
    n = add_write_range(out, max, n, node->prev, sizeof(uint32_t));
    n = add_write_range(out, max, n, node->next + (uint32_t)offsetof(ValueNode, prev), sizeof(uint32_t));
    return memory_free_writes(out, max, n, node_va);
}

/* 0x0002FDB0: take a character off the world's list of them (at +0x1C of the object at *0x0025AB54). */
#define VALUE_LIST_REMOVE_VA 0x0002FAF0u     /* thiscall (out, value) */
typedef struct { uint8_t unknown_0x00[0x1C]; ValueList characters; } CharacterLister;       /* +0x1C */
_Static_assert(offsetof(CharacterLister, characters) == 0x1C, "CharacterLister layout");

/* the node after it is asked for in `answer_va`, the argument's own place, and not used */
static void character_list_remove(uint32_t lister, uint32_t character, uint32_t answer_va)
{
    const uint32_t arguments[2] = { answer_va, character };
    guest_thiscall(VALUE_LIST_REMOVE_VA, lister + (uint32_t)offsetof(CharacterLister, characters), 2, arguments);
}

/* thiscall (character), ret 4; the one caller reads no result */
void lists_glue_character_list_remove(void)
{
    character_list_remove(g_ecx, guest_arg(0), g_esp + 4u);
    guest_return(4);
}

/* As lists_writes_value_list_remove, with its -1 for a character that is not in the list. */
int lists_writes_character_list_remove(GuestRange *out, int max)
{
    const uint32_t list_va = g_ecx + (uint32_t)offsetof(CharacterLister, characters);
    const uint32_t node_va = value_list_find(list_va, guest_arg(0));
    const ValueNode *node = GUEST(const ValueNode, node_va);
    if (node_va == list_va)
        return -1;
    int n = add_write_range(out, max, 0, list_va, sizeof(ValueList));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    n = add_write_range(out, max, n, node_va, sizeof(ValueNode));
    n = add_write_range(out, max, n, node->prev, sizeof(uint32_t));
    n = add_write_range(out, max, n, node->next + (uint32_t)offsetof(ValueNode, prev), sizeof(uint32_t));
    return memory_free_writes(out, max, n, node_va);
}

/* 0x000389A0: copy the nodes first .. last (not included) of another list into this one, before
 * `position`. *out gets the node after the copies: `position` itself. */
int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);

static uint32_t value_node_new(uint32_t next, uint32_t prev, uint32_t value)
{
    const uint32_t bytes = (uint32_t)sizeof(ValueNode);
    const uint32_t node = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
    if (node)
        *GUEST(ValueNode, node) = (ValueNode){ next, prev, value };
    return node;
}

/* No memory gives a null node, which is linked in all the same (kept). */
static void value_list_insert_copies(ValueList *list, uint32_t out, uint32_t position, uint32_t first, uint32_t last)
{
    for (uint32_t from = first; from != last; from = GUEST(const ValueNode, from)->next) {
        const uint32_t value = GUEST(const ValueNode, from)->value, prev = GUEST(const ValueNode, position)->prev;
        const uint32_t node = value_node_new(position, prev, value);
        GUEST(ValueNode, position)->prev = node;
        GUEST(ValueNode, prev)->next = node;
        list->count++;
        position = GUEST(const ValueNode, node)->next;
    }
    GUEST_U32(out) = position;
}

/* thiscall (out, position, first, last), ret 16, a local and four saved registers; out is in eax at the
 * end, and no caller reads it */
void lists_glue_value_list_insert_copies(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), position = guest_arg(1), first = guest_arg(2), last = guest_arg(3);
    g_esp = entry - 0x14u;
    value_list_insert_copies(GUEST(ValueList, g_ecx), out, position, first, last);
    g_esp = entry;
    guest_return(16);
}

/* The answer, the count, the links around the position, and one allocation a copy, played forward.
 * -1 past COPIES_NAMED copies, or where the preview has it (its room for changed words, a heap that
 * must grow). */
enum { COPIES_NAMED = 64 };
int lists_writes_value_list_insert_copies(GuestRange *out, int max)
{
    uint32_t bytes[COPIES_NAMED], made[COPIES_NAMED];
    const uint32_t position = guest_arg(1), last = guest_arg(3);
    int copies = 0;
    for (uint32_t from = guest_arg(2); from != last; from = GUEST(const ValueNode, from)->next) {
        if (copies == COPIES_NAMED)
            return -1;
        bytes[copies++] = (uint32_t)sizeof(ValueNode);
    }
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx, sizeof(ValueList));
    n = add_write_range(out, max, n, position + (uint32_t)offsetof(ValueNode, prev), sizeof(uint32_t));
    n = add_write_range(out, max, n, GUEST(const ValueNode, position)->prev, sizeof(uint32_t));
    return n < 0 || !copies ? n : memory_alloc_run_writes(out, max, n, bytes, copies, made);
}

/* 0x00039590: open a gap in a vector of 24-byte records, each two words and a list of values: as the vectors
 * of keyed records do it (0x00038A70), but the caller has made the room, and a list is moved by copying its
 * nodes into an empty one. */
#define VALUE_RUN_RELEASE_VA  0x0002EB60u    /* thiscall (out, first, last) */
#define VALUE_RUN_COPY_VA     0x000389A0u    /* thiscall (out, position, first, last) */
typedef struct { uint32_t word[2]; ValueList list; } ListRecord24;
typedef struct { uint32_t unknown_0x00, count, capacity, block; } ListRecordVector;
_Static_assert(sizeof(ListRecord24) == 24, "ListRecord24 layout");
_Static_assert(offsetof(ListRecordVector, block) == 0x0C, "ListRecordVector layout");
/* where the callees put the node they end at, which is not used: two words of the frame and one of the
 * argument's places */
typedef struct { uint32_t built_va, assigned_va, destroyed_va; } ListRecordAnswers;

static uint32_t list_in_record(uint32_t record_va) { return record_va + (uint32_t)offsetof(ListRecord24, list); }

static void value_list_copy_all(uint32_t to, uint32_t from, uint32_t answer_va)
{
    const uint32_t run[4] = { answer_va, GUEST(const ValueList, to)->next, GUEST(const ValueList, from)->next, from };
    guest_thiscall(VALUE_RUN_COPY_VA, to, 4, run);
}

static void value_list_release_all(uint32_t list, uint32_t answer_va)
{
    const uint32_t run[3] = { answer_va, GUEST(const ValueList, list)->next, list };
    guest_thiscall(VALUE_RUN_RELEASE_VA, list, 3, run);
}

static void list_record_build(uint32_t to_va, uint32_t from_va, uint32_t answer_va)
{
    ListRecord24 *to = GUEST(ListRecord24, to_va);
    const uint32_t list = list_in_record(to_va);
    memcpy(to->word, GUEST(const ListRecord24, from_va)->word, sizeof to->word);
    to->list = (ValueList){ list, list, 0, 0 };
    value_list_copy_all(list, list_in_record(from_va), answer_va);
}

static void list_record_assign(uint32_t to_va, uint32_t from_va, const ListRecordAnswers *answers)
{
    memcpy(GUEST(ListRecord24, to_va)->word, GUEST(const ListRecord24, from_va)->word, sizeof(uint32_t[2]));
    value_list_release_all(list_in_record(to_va), answers->built_va);
    value_list_copy_all(list_in_record(to_va), list_in_record(from_va), answers->assigned_va);
}

/* `built` and `assigned` are the arguments' own places, which hold the two counts; the second counts down to
 * 0 (kept). */
static void list_record_vector_open_gap(ListRecordVector *v, uint32_t end_of_gap, uint32_t position,
                                        int32_t *built, int32_t *assigned, const ListRecordAnswers *answers)
{
    const uint32_t bytes = (uint32_t)sizeof(ListRecord24);
    const int32_t gap = (int32_t)(end_of_gap - position) / (int32_t)bytes;
    const int32_t after = (int32_t)(v->block + v->count * bytes - position) / (int32_t)bytes;
    const int32_t past_the_end = after > 0 ? gap : 0;
    uint32_t from = v->count - 1u;

    *assigned = after > 0 ? after - gap : 0;
    *built = past_the_end;
    for (int32_t i = 0; i < past_the_end; i++, from--)
        if (v->block + (from + (uint32_t)gap) * bytes)
            list_record_build(v->block + (from + (uint32_t)gap) * bytes, v->block + from * bytes, answers->built_va);
    for (; *assigned > 0; --*assigned, from--)
        list_record_assign(v->block + (from + (uint32_t)gap) * bytes, v->block + from * bytes, answers);
    v->count += (uint32_t)gap;
    for (int32_t i = 0; i < past_the_end; i++)
        value_list_release_all(list_in_record(v->block + (from + 1u + (uint32_t)i) * bytes), answers->destroyed_va);
}

/* thiscall (end of the gap, position), ret 8; five words of locals and four saved registers; the one caller
 * reads no result. The nodes come from the heap and go back to it: objects_writes_decline. */
void lists_glue_list_record_vector_open_gap(void)
{
    const uint32_t entry = g_esp, end_of_gap = guest_arg(0), position = guest_arg(1);
    const ListRecordAnswers answers = { entry - 4u, entry - 16u, entry + 4u };
    g_esp = entry - 36u;
    list_record_vector_open_gap(GUEST(ListRecordVector, g_ecx), end_of_gap, position,
                                GUEST(int32_t, entry + 4u), GUEST(int32_t, entry + 8u), &answers);
    g_esp = entry;
    guest_return(8);
}

/* 0x0003C2A0: empty the part first .. last (not included) of a list of owned blocks: each block's link,
 * which may lie inside it, is taken out and cleared, and the block is freed. */
static void intrusive_run_free(IntrusiveList *list, uint32_t first, uint32_t last)
{
    while (first != last) {
        IntrusiveLink *link = GUEST(IntrusiveLink, first);
        const uint32_t block = link->item, prev = link->prev, next = link->next;
        GUEST(IntrusiveLink, prev)->next = next;
        GUEST(IntrusiveLink, next)->prev = prev;
        *link = (IntrusiveLink){ 0, 0, 0 };
        list->count--;
        game_free(block);
        first = next;
    }
}

/* thiscall (first, last), ret 8, four saved registers; the one caller reads no result */
void lists_glue_intrusive_run_free(void)
{
    const uint32_t entry = g_esp, first = guest_arg(0), last = guest_arg(1);
    g_esp = entry - 16u;
    intrusive_run_free(GUEST(IntrusiveList, g_ecx), first, last);
    g_esp = entry;
    guest_return(8);
}

/* The count, each link, the links on either side of the run, and the frees together. -1 past
 * RUN_BLOCKS_NAMED blocks. */
enum { RUN_BLOCKS_NAMED = 128 };
int lists_writes_intrusive_run_free(GuestRange *out, int max)
{
    uint32_t blocks[RUN_BLOCKS_NAMED];
    const uint32_t first = guest_arg(0), last = guest_arg(1);
    int count = 0, n = add_write_range(out, max, 0, g_ecx, sizeof(IntrusiveList));
    for (uint32_t at = first; at != last; at = GUEST(const IntrusiveLink, at)->next) {
        if (count == RUN_BLOCKS_NAMED)
            return -1;
        n = add_write_range(out, max, n, at, sizeof(IntrusiveLink));
        blocks[count++] = GUEST(const IntrusiveLink, at)->item;
    }
    if (n < 0 || !count)
        return n;
    n = add_write_range(out, max, n, GUEST(const IntrusiveLink, first)->prev, sizeof(uint32_t));
    n = add_write_range(out, max, n, last + (uint32_t)offsetof(IntrusiveLink, prev), sizeof(uint32_t));
    return memory_free_many_writes(out, max, n, blocks, count);
}

/* 0x0003C410: the deleting destructor of the id timers' list (vtable 0x00228B88): free every entry, empty the
 * ring once more (there is nothing left in it), free the list. */
#define INTRUSIVE_RUN_FREE_VA 0x0003C2A0u    /* thiscall (first, last) */
#define NODE_RUN_ERASE_VA     0x000FACE0u    /* thiscall (out, first, last) */

static uint32_t id_timer_list_delete(uint32_t self, uint32_t flags, uint32_t answer_va)
{
    IdTimerList *list = GUEST(IdTimerList, self);
    const uint32_t ring = self + (uint32_t)offsetof(IdTimerList, ring);
    list->vtable = VTABLE_228B88;
    const uint32_t all[2] = { list->ring.ends.next, ring };
    guest_thiscall(INTRUSIVE_RUN_FREE_VA, ring, 2, all);
    const uint32_t rest[3] = { answer_va, list->ring.ends.next, ring };
    guest_thiscall(NODE_RUN_ERASE_VA, ring, 3, rest);
    return memory_finish_delete(self, flags);
}

/* thiscall (delete flags), ret 4; a word of locals for the answer nobody uses, two saved registers; the
 * object is the result */
void lists_glue_id_timer_list_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 12u;
    g_eax = id_timer_list_delete(g_ecx, flags, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* The list, every link, and the frees together (the list's own among them when it is asked for). -1 past
 * RUN_BLOCKS_NAMED entries. */
int lists_writes_id_timer_list_delete(GuestRange *out, int max)
{
    uint32_t blocks[RUN_BLOCKS_NAMED + 1];
    const uint32_t ring = g_ecx + (uint32_t)offsetof(IdTimerList, ring);
    int count = 0, n = add_write_range(out, max, 0, g_ecx, sizeof(IdTimerList));
    for (uint32_t at = GUEST(const IntrusiveLink, ring)->next; at != ring; at = GUEST(const IntrusiveLink, at)->next) {
        if (count == RUN_BLOCKS_NAMED)
            return -1;
        n = add_write_range(out, max, n, at, sizeof(IntrusiveLink));
        blocks[count++] = GUEST(const IntrusiveLink, at)->item;
    }
    if (guest_arg(0) & DELETE_FREES_OBJECT)
        blocks[count++] = g_ecx;
    return n < 0 || !count ? n : memory_free_many_writes(out, max, n, blocks, count);
}


/* 0x0006B410: put a new 28-byte link, with a copy of a 20-byte record, into a ring before the link
 * `before`; the new link goes to *out. With no memory the ring is given a null link (kept). */
typedef struct { uint32_t word[5]; } Record20;
typedef struct { uint32_t next, prev; Record20 record; } RecordLink;
_Static_assert(sizeof(RecordLink) == 0x1C, "RecordLink size");
typedef struct { uint32_t next, prev, count; } RecordRing;

static void record_ring_insert(uint32_t ring_va, uint32_t *out, uint32_t before_va, const Record20 *record)
{
    const uint32_t bytes = (uint32_t)sizeof(RecordLink);
    RecordLink *before = GUEST(RecordLink, before_va);
    const uint32_t prev = before->prev;
    const uint32_t link = guest_thiscall(HEAP_ALLOC_16_VA, ring_va, 1, &bytes);
    if (link)
        *GUEST(RecordLink, link) = (RecordLink){ .next = before_va, .prev = prev, .record = *record };
    before->prev = link;
    GUEST(RecordLink, prev)->next = link;
    GUEST(RecordRing, ring_va)->count++;
    *out = link;
}

/* thiscall (out, before, record), ret 0xC, three saved registers; the result is `out` */
void lists_glue_record_ring_insert(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), before = guest_arg(1), record = guest_arg(2);
    g_esp = entry - 12u;
    record_ring_insert(g_ecx, GUEST(uint32_t, out), before, GUEST(const Record20, record));
    g_esp = entry;
    g_eax = out;
    guest_return(12);
}

int lists_writes_record_ring_insert(GuestRange *out, int max)
{
    const uint32_t before = guest_arg(1);
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    n = add_write_range(out, max, n, before + (uint32_t)offsetof(RecordLink, prev), sizeof(uint32_t));
    n = add_write_range(out, max, n, GUEST(const RecordLink, before)->prev, sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(RecordRing, count), sizeof(uint32_t));
    return memory_alloc_16_object_writes(out, max, n, (uint32_t)sizeof(RecordLink));
}

/* 0x0006B650: take down the list that 0x0006B470 makes: free its links and the list. */
#define LINK_RUN_RELEASE_VA 0x000F8B50u      /* thiscall on the ring: (out, first, last) */
enum { RECORD_LINKS_DECLARED = 64 };

static void record_list_destroy(uint32_t out_va)
{
    const uint32_t owner = GUEST_U32(RECORD_LIST_GLOBAL_VA);
    if (owner) {
        const uint32_t ring = owner + (uint32_t)offsetof(RecordListOwner, next);
        const uint32_t all[3] = { out_va, GUEST(const RecordRing, ring)->next, ring };
        guest_thiscall(LINK_RUN_RELEASE_VA, ring, 3, all);
        game_free(owner);
    }
    GUEST_U32(RECORD_LIST_GLOBAL_VA) = 0;
}

/* no arguments, plain ret; a local and one saved register; the shutdown 0x0005D3F0 reads no result */
void lists_glue_record_list_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    record_list_destroy(entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* the list, every link's two words, and all the frees; -1 for a longer list */
int lists_writes_record_list_destroy(GuestRange *out, int max)
{
    uint32_t blocks[RECORD_LINKS_DECLARED + 1];
    int count = 0;
    const uint32_t owner = GUEST_U32(RECORD_LIST_GLOBAL_VA), ring = owner + (uint32_t)offsetof(RecordListOwner, next);
    int n = add_write_range(out, max, 0, RECORD_LIST_GLOBAL_VA, sizeof(uint32_t));
    if (!owner)
        return n;
    n = add_write_range(out, max, n, ring, (uint32_t)sizeof(RecordRing));
    for (uint32_t link = GUEST(const RecordRing, ring)->next; link != ring; link = GUEST(const RecordLink, link)->next) {
        if (count == RECORD_LINKS_DECLARED)
            return -1;
        n = add_write_range(out, max, n, link, 2 * sizeof(uint32_t));
        blocks[count++] = link;
    }
    blocks[count++] = owner;
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}

/* 0x00061320, 0x00066780, 0x0006D4B0: make an empty list whose nodes (24, 100 and 20 bytes) come from a
 * pool of its own, with room for `capacity` of them. */
#define ALLOCATOR_NOW_VA      0x000D8110u    /* () -> the current allocator */
#define POOL_THREAD_VA        0x000507B0u    /* thiscall on the pool */
#define NODES_ERASE_VA        0x000F8CF0u    /* thiscall on the list: (out, first, last) */
enum { POOL_ALIGNMENT = 0x10 };
typedef struct { uint32_t unknown_0x00, allocate, release; } PoolAllocatorVtable;   /* ; (bytes, alignment); (block) */
_Static_assert(offsetof(PoolAllocatorVtable, release) == 0x08, "PoolAllocatorVtable layout");
typedef struct {
    uint32_t next, prev;         /* the ring's head is the list itself */
    uint32_t length;             /* +0x08 */
    uint32_t capacity, node_bytes;       /* +0x0C, +0x10 */
    uint32_t nodes;              /* +0x14 */
    uint8_t  owns_nodes;         /* +0x18 */
    uint8_t  unknown_0x19[3];
    uint32_t free;               /* +0x1C */
    uint32_t taken;              /* +0x20 */
} NodePoolList;
_Static_assert(offsetof(NodePoolList, length) == offsetof(Pool, unknown_0x00) + 0x08, "NodePoolList layout");
_Static_assert(offsetof(NodePoolList, nodes) == 0x14, "NodePoolList layout");
_Static_assert(offsetof(NodePoolList, owns_nodes) == 0x18, "NodePoolList layout");
_Static_assert(sizeof(NodePoolList) == 0x24, "NodePoolList size");
typedef struct { uint8_t bytes[24]; } PooledNode24;
typedef struct { uint8_t bytes[100]; } PooledNode100;
typedef struct { uint8_t bytes[20]; } PooledNode20;

static const PoolAllocatorVtable *pool_allocator_vtable(uint32_t allocator)
{
    return GUEST(const PoolAllocatorVtable, GUEST_U32(allocator));
}

static void pooled_list_init(uint32_t list_va, uint32_t capacity, uint32_t node_bytes)
{
    NodePoolList *list = GUEST(NodePoolList, list_va);
    const uint32_t request[2] = { capacity * node_bytes, POOL_ALIGNMENT };
    list->next = list_va;
    list->prev = list_va;
    list->length = 0;
    list->capacity = capacity;
    list->node_bytes = node_bytes;
    const uint32_t allocator = guest_call(ALLOCATOR_NOW_VA, 0, 0, 0, NULL);
    list->nodes = guest_thiscall(pool_allocator_vtable(allocator)->allocate, allocator, 2, request);
    list->owns_nodes = 1;
    guest_thiscall(POOL_THREAD_VA, list_va + (uint32_t)offsetof(NodePoolList, length), 0, NULL);
    list->taken = 0;
}

/* 0x000F8D40: at the start, make the list behind the global at 0x00285D48 (550 nodes of 16 bytes, 0x000F8C90) and
 * work out the size of the screen, and 1 / width and 1 / height, as floats from the settings' whole numbers. */
#define LIST16_INIT_VA       0x000F8C90u     /* thiscall (capacity) -> the list; not readable yet */
#define NODE_POOL_ALLOCATE_VA 0x0006B6F0u    /* (bytes) */
#define SCREEN_LIST_GLOBAL_VA 0x00285D48u
#define SCREEN_SIZE_VA       0x00285D50u     /* ScreenSize */
#define SCREEN_SETTINGS_GLOBAL_VA 0x00250E60u
enum { SCREEN_LIST_NODES = 550 };
typedef struct { uint8_t bytes[16]; } PooledNode16;
typedef struct { float width, height, per_width, per_height; } ScreenSize;
typedef struct { uint8_t unknown_0x000[0x228]; int32_t width, height; } ScreenSettings;
_Static_assert(offsetof(ScreenSettings, width) == 0x228, "ScreenSettings layout");

static void screen_list_and_size_make(uint32_t passing)
{
    const uint32_t bytes = sizeof(NodePoolList), nodes = SCREEN_LIST_NODES;
    const uint32_t list = guest_thiscall(NODE_POOL_ALLOCATE_VA, passing, 1, &bytes);
    GUEST_U32(SCREEN_LIST_GLOBAL_VA) = list ? guest_thiscall(LIST16_INIT_VA, list, 1, &nodes) : 0;

    const ScreenSettings *settings = GUEST(const ScreenSettings, GUEST_U32(SCREEN_SETTINGS_GLOBAL_VA));
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float width = (float)settings->width, height = (float)settings->height;
    *GUEST(ScreenSize, SCREEN_SIZE_VA) = (ScreenSize){ width, height, one / width, one / height };
}

/* no arguments; plain ret; no result is read */
void lists_glue_screen_list_and_size_make(void)
{
    screen_list_and_size_make(g_ecx);
    guest_return(0);
}

int lists_writes_screen_list_and_size_make(GuestRange *out, int max)
{
    const uint32_t bytes[2] = { sizeof(NodePoolList), SCREEN_LIST_NODES * (uint32_t)sizeof(PooledNode16) };
    uint32_t made[2];
    int n = add_write_range(out, max, 0, SCREEN_LIST_GLOBAL_VA, sizeof(uint32_t));
    n = add_write_range(out, max, n, SCREEN_SIZE_VA, sizeof(ScreenSize));
    return memory_alloc_run_writes(out, max, n, bytes, 2, made);
}

/* 0x000FD750: at the start, make the message queue behind the global at 0x00285DC8: 100 nodes of 28 bytes. */
#define LIST28_INIT_VA 0x000FD6F0u           /* thiscall (capacity) -> the list; not readable yet */
enum { QUEUE_NODES = 100 };
typedef struct { uint8_t bytes[28]; } PooledNode28;

static void message_queue_make(uint32_t passing)
{
    const uint32_t bytes = sizeof(NodePoolList), nodes = QUEUE_NODES;
    const uint32_t list = guest_thiscall(NODE_POOL_ALLOCATE_VA, passing, 1, &bytes);
    GUEST_U32(QUEUE_VA) = list ? guest_thiscall(LIST28_INIT_VA, list, 1, &nodes) : 0;
}

/* no arguments; plain ret; no result is read */
void lists_glue_message_queue_make(void)
{
    message_queue_make(g_ecx);
    guest_return(0);
}

int lists_writes_message_queue_make(GuestRange *out, int max)
{
    const uint32_t bytes[2] = { sizeof(NodePoolList), QUEUE_NODES * (uint32_t)sizeof(PooledNode28) };
    uint32_t made[2];
    return memory_alloc_run_writes(out, max, add_write_range(out, max, 0, QUEUE_VA, sizeof(uint32_t)), bytes, 2, made);
}

/* 0x000FEFB0: at the start, get the list of players' controllers ready (the global at 0x00258474, 10 nodes of
 * 16 bytes), then their records and what is plugged in (0x000FF4F0, which asks the Xbox library). */
#define CONTROLLER_RECORDS_MAKE_VA 0x000FF4F0u   /* (); not readable yet */
enum { CONTROLLER_LIST_NODES = 10 };

static void controllers_make(void)
{
    const uint32_t list = GUEST_U32(KEY_INDEX_LIST_VA), nodes = CONTROLLER_LIST_NODES;
    if (list)
        guest_thiscall(LIST16_INIT_VA, list, 1, &nodes);
    guest_thiscall(CONTROLLER_RECORDS_MAKE_VA, 0, 0, NULL);
}

/* no arguments; plain ret, by a tail jump; no result is read. The library keeps state of its own:
 * lod_writes_decline. */
void lists_glue_controllers_make(void)
{
    controllers_make();
    guest_return(0);
}

/* 0x000F86C0: a frame's step of the front end: hand the controllers' changes over (0x000FFE50), then keep the
 * tree of its parts up to date (0x000FEEA0). */
#define CONTROLLER_CHANGES_VA 0x000FFE50u    /* (); not readable yet */
#define FRONT_END_PARTS_VA    0x000FEEA0u    /* (); not readable yet */

static void front_end_step(void)
{
    guest_thiscall(CONTROLLER_CHANGES_VA, 0, 0, NULL);
    guest_thiscall(FRONT_END_PARTS_VA, 0, 0, NULL);
}

/* no arguments; plain ret, by a tail jump; no result is read. Scripts run from both: lod_writes_decline. */
void lists_glue_front_end_step(void)
{
    front_end_step();
    guest_return(0);
}

/* 0x000FBF40: destroy a part of the front end that keeps a script's function and a list of members at +0x44:
 * delete the members (0x000FBE50), let the function go, and empty the list. */
#define VTABLE_235104        0x00235104u
#define MEMBERS_DELETE_VA    0x000FBE50u     /* thiscall on the list (first, last); not readable yet */
#define SCRIPT_UNREF_VA      0x00139270u     /* thiscall on the script state (reference) */
#define MEMBERS_ERASE_VA     0x000FACE0u     /* thiscall on the list (where the end goes, first, last) */
#define SCRIPT_STATE_GLOBAL_VA 0x00285DA4u
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x2C];
    uint32_t script_reference;   /* +0x30 */
    uint8_t  unknown_0x34[0x10];
    uint32_t first_member;       /* +0x44  the list */
} ScriptedMembers;
_Static_assert(offsetof(ScriptedMembers, script_reference) == 0x30, "ScriptedMembers layout");
_Static_assert(offsetof(ScriptedMembers, first_member) == 0x44, "ScriptedMembers layout");

static void scripted_members_destroy(uint32_t self, uint32_t end_out_va)
{
    ScriptedMembers *o = GUEST(ScriptedMembers, self);
    const uint32_t list = self + (uint32_t)offsetof(ScriptedMembers, first_member);

    o->vtable = VTABLE_235104;
    const uint32_t members[2] = { o->first_member, list };
    guest_thiscall(MEMBERS_DELETE_VA, list, 2, members);
    const uint32_t reference = o->script_reference;
    guest_thiscall(SCRIPT_UNREF_VA, GUEST_U32(SCRIPT_STATE_GLOBAL_VA), 1, &reference);
    const uint32_t rest[3] = { end_out_va, o->first_member, list };
    guest_thiscall(MEMBERS_ERASE_VA, list, 3, rest);
}

/* thiscall, no arguments; plain ret; one local, two saved registers; no result is read. The members are of
 * any class: lod_writes_decline. */
void lists_glue_scripted_members_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    scripted_members_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* thiscall, one argument, ret 4, three saved registers; the list is the result */
void lists_glue_pooled_list_init_bytes24(void)
{
    const uint32_t entry = g_esp, self = g_ecx, capacity = guest_arg(0);
    g_esp = entry - 12u;
    pooled_list_init(self, capacity, (uint32_t)sizeof(PooledNode24));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}
void lists_glue_pooled_list_init_bytes100(void)
{
    const uint32_t entry = g_esp, self = g_ecx, capacity = guest_arg(0);
    g_esp = entry - 12u;
    pooled_list_init(self, capacity, (uint32_t)sizeof(PooledNode100));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}
void lists_glue_pooled_list_init_bytes20(void)
{
    const uint32_t entry = g_esp, self = g_ecx, capacity = guest_arg(0);
    g_esp = entry - 12u;
    pooled_list_init(self, capacity, (uint32_t)sizeof(PooledNode20));
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* the list and its nodes' block, whole */
static int pooled_list_init_writes(GuestRange *out, int max, uint32_t node_bytes)
{
    const int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(NodePoolList));
    return memory_alloc_16_object_writes(out, max, n, guest_arg(0) * node_bytes);
}
int lists_writes_pooled_list_init_bytes24(GuestRange *out, int max)
{
    return pooled_list_init_writes(out, max, (uint32_t)sizeof(PooledNode24));
}
int lists_writes_pooled_list_init_bytes100(GuestRange *out, int max)
{
    return pooled_list_init_writes(out, max, (uint32_t)sizeof(PooledNode100));
}
int lists_writes_pooled_list_init_bytes20(GuestRange *out, int max)
{
    return pooled_list_init_writes(out, max, (uint32_t)sizeof(PooledNode20));
}

/* 0x00061920: take down three such lists that lie together, from the last to the first: give back every
 * node, and free the nodes' block when it is the list's own. */
enum { LISTS_TOGETHER = 3, POOLED_NODES_DECLARED = 64 };

static void pooled_lists_destroy(uint32_t lists_va, uint32_t out_va)
{
    for (uint32_t i = LISTS_TOGETHER; i-- > 0; ) {
        const uint32_t list_va = lists_va + i * (uint32_t)sizeof(NodePoolList);
        const NodePoolList *list = GUEST(const NodePoolList, list_va);
        const uint32_t all[3] = { out_va, list->next, list_va };
        guest_thiscall(NODES_ERASE_VA, list_va, 3, all);
        if (list->owns_nodes) {
            const uint32_t allocator = guest_call(ALLOCATOR_NOW_VA, 0, 0, 0, NULL);
            guest_thiscall(pool_allocator_vtable(allocator)->release, allocator, 1, &list->nodes);
        }
    }
}

/* thiscall, plain ret; a local and two saved registers; its caller 0x000619C0 reads no result */
void lists_glue_pooled_lists_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    pooled_lists_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* the three lists, the two links of every node in them, and the frees; -1 for longer lists */
int lists_writes_pooled_lists_destroy(GuestRange *out, int max)
{
    uint32_t blocks[LISTS_TOGETHER];
    int count = 0, nodes = 0;
    int n = add_write_range(out, max, 0, g_ecx, LISTS_TOGETHER * (uint32_t)sizeof(NodePoolList));
    for (uint32_t i = 0; i < LISTS_TOGETHER; i++) {
        const uint32_t list_va = g_ecx + i * (uint32_t)sizeof(NodePoolList);
        const NodePoolList *list = GUEST(const NodePoolList, list_va);
        for (uint32_t node = list->next; node != list_va; node = GUEST_U32(node)) {
            if (++nodes > POOLED_NODES_DECLARED)
                return -1;
            n = add_write_range(out, max, n, node, 2 * sizeof(uint32_t));
        }
        if (list->owns_nodes)
            blocks[count++] = list->nodes;
    }
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}

/* 0x0006D560: a list of marked objects (at +0x38 of its owner, each with the hash of its name): the one
 * with this name is not marked any more; its own sub-object is told, and it leaves the list. */
#define MARK_NAME_HASH_VA 0x000D54A0u        /* registers: string, starting value */
typedef struct { uint32_t next, prev, object, name_hash; } MarkNode;                            /* +0x08, +0x0C */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t told_vtable;        /* +0x14  a sub-object */
    uint8_t  unknown_0x18[0xA8];
    uint8_t  marked;             /* +0xC0 */
} MarkedObject;
_Static_assert(offsetof(MarkedObject, told_vtable) == 0x14, "MarkedObject layout");
_Static_assert(offsetof(MarkedObject, marked) == 0xC0, "MarkedObject layout");
typedef struct { uint8_t unknown_0x00[0x38]; NodePoolList marks; } MarksOwner;                   /* +0x38 */
_Static_assert(offsetof(MarksOwner, marks) == 0x38, "MarksOwner layout");

static uint32_t mark_node_find(uint32_t list_va, uint32_t name_hash)
{
    for (uint32_t node = GUEST(const NodePoolList, list_va)->next; node != list_va; node = GUEST(const MarkNode, node)->next)
        if (GUEST(const MarkNode, node)->name_hash == name_hash)
            return node;
    return 0;
}

static void pooled_list_give_back(NodePoolList *list, uint32_t node_va)
{
    MarkNode *node = GUEST(MarkNode, node_va);
    const uint32_t next = node->next, prev = node->prev;
    GUEST(MarkNode, prev)->next = next;
    GUEST(MarkNode, next)->prev = prev;
    node->prev = 0;
    list->length--;
    node->next = list->free;
    list->free = node_va;
    list->taken--;
}

static void marked_object_release(uint32_t owner_va, uint32_t name)
{
    static const uint32_t off = 0;
    const uint32_t list_va = owner_va + (uint32_t)offsetof(MarksOwner, marks);
    const uint32_t node_va = mark_node_find(list_va, guest_call(MARK_NAME_HASH_VA, name, 0, 0, NULL));
    if (!node_va)
        return;
    const MarkNode *node = GUEST(const MarkNode, node_va);
    GUEST(MarkedObject, node->object)->marked = 0;
    const uint32_t told = node->object + (uint32_t)offsetof(MarkedObject, told_vtable);
    guest_thiscall(GUEST_U32(GUEST_U32(told)), told, 1, &off);
    pooled_list_give_back(GUEST(NodePoolList, list_va), node_va);
}

/* thiscall (name), ret 4, two saved registers; its caller reads no result. The sub-object's method:
 * objects_writes_decline. */
void lists_glue_marked_object_release(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 8u;
    marked_object_release(g_ecx, name);
    g_esp = entry;
    guest_return(4);
}


/* 0x000E5270: undo set_release_links_of_kind (0x000E5220) for the members of a kind: take the mark off
 * and put each back into the cells its sphere touches (0x000E2AB0). */
#define NODE_CELLS_PLACE_VA 0x000E2AB0u      /* thiscall () */

static void set_place_kind(const MemberSetHolder *holder, int32_t kind)
{
    uint32_t member_va = GUEST(const MemberSet, holder->set)->first_member;

    while (member_va) {
        SetMember *m = GUEST(SetMember, member_va);
        if (member_has_kind(m, kind)) {
            m->flags &= ~MEMBER_LINKS_RELEASED;
            guest_thiscall(NODE_CELLS_PLACE_VA, member_va, 0, NULL);
        }
        member_va = m->next;
    }
}

/* thiscall (kind); ret 4; two saved registers; its callers use no result. Several members take cells
 * from one pool in turn, which is not worked out here: lod_writes_decline. */
void lists_glue_set_place_kind(void)
{
    const uint32_t entry = g_esp;
    const int32_t kind = (int32_t)guest_arg(0);
    g_esp = entry - 8u;
    set_place_kind(GUEST(const MemberSetHolder, g_ecx), kind);
    g_esp = entry;
    guest_return(4);
}


/* 0x000F8C40: take a callback off the global list at 0x002583D0 that callback_list_append puts it on; a
 * callback that is not on the list is passed over. */
static void callback_list_remove(uint32_t callback)
{
    CallbackNode *list = GUEST(CallbackNode, CALLBACK_LIST_VA);
    uint32_t node_va = list->next;
    while (node_va != CALLBACK_LIST_VA && GUEST(const CallbackNode, node_va)->value != callback)
        node_va = GUEST(const CallbackNode, node_va)->next;
    if (node_va == CALLBACK_LIST_VA)
        return;

    CallbackNode *node = GUEST(CallbackNode, node_va);
    const uint32_t next = node->next, prev = node->prev;
    GUEST(CallbackNode, prev)->next = next;
    GUEST(CallbackNode, next)->prev = prev;
    node->next = 0;
    node->prev = 0;
    game_free(node_va);
    list->value--;
}

/* the callback comes in ecx; plain ret; what eax holds depends on the path and no caller reads it */
void lists_glue_callback_list_remove(void)
{
    callback_list_remove(g_ecx);
    guest_return(0);
}

/* the list, the node, its neighbours' links to it, and the free of the node */
int lists_writes_callback_list_remove(GuestRange *out, int max)
{
    const uint32_t callback = g_ecx;
    int n = add_write_range(out, max, 0, CALLBACK_LIST_VA, (uint32_t)sizeof(CallbackNode));
    uint32_t node = GUEST(const CallbackNode, CALLBACK_LIST_VA)->next;
    while (node != CALLBACK_LIST_VA && GUEST(const CallbackNode, node)->value != callback)
        node = GUEST(const CallbackNode, node)->next;
    if (node == CALLBACK_LIST_VA)
        return n;
    n = add_write_range(out, max, n, node, (uint32_t)sizeof(CallbackNode));
    n = add_write_range(out, max, n, GUEST(const CallbackNode, node)->next, (uint32_t)sizeof(CallbackNode));
    n = add_write_range(out, max, n, GUEST(const CallbackNode, node)->prev, (uint32_t)sizeof(CallbackNode));
    return memory_free_writes(out, max, n, node);
}

/* 0x000F8C90, 0x000FD6F0, 0x001030D0: an empty list with a store of its own for a fixed number of nodes,
 * all of them threaded on the free list. The three differ only in the size of a node: 0x10 for the pair
 * set, 0x1C for the message queue, 0x20 for the pieces of a text. The store comes from the allocator in
 * force (slot +0x04), and the list remembers that it is its own to give back. */
#define NODE_STORE_CONTEXT_VA 0x000D8110u        /* () -> the allocator in force */
#define NODE_STORE_THREAD_VA  0x000507B0u        /* thiscall () */
enum { NODE_STORE_ALIGNMENT = 0x10, PAIR_NODE_BYTES = 0x10, QUEUE_NODE_BYTES = 0x1C, TEXT_PIECE_NODE_BYTES = 0x20 };
typedef struct { uint32_t unknown_0x00, allocate; } NodeStoreAllocator;                  /* +0x04  (bytes, alignment) */
typedef struct {
    uint32_t used;               /* +0x00 */
    uint32_t capacity;           /* +0x04 */
    uint32_t node_bytes;         /* +0x08 */
    uint32_t nodes;              /* +0x0C */
    uint8_t  owned;              /* +0x10 */
    uint8_t  unknown_0x11[3];
    uint32_t free_list;          /* +0x14  set by the threading */
} NodeStore;
typedef struct {
    uint32_t  next, prev;        /* +0x00  itself when it is empty */
    NodeStore store;             /* +0x08 */
    uint32_t  count;             /* +0x20 */
} StoredList;
_Static_assert(offsetof(StoredList, store.owned) == 0x18, "StoredList layout");
_Static_assert(offsetof(StoredList, count) == 0x20, "StoredList layout");
_Static_assert(sizeof(StoredList) == 0x24, "StoredList size");

static uint32_t stored_list_construct(uint32_t list_va, uint32_t capacity, uint32_t node_bytes)
{
    StoredList *list = GUEST(StoredList, list_va);
    const uint32_t request[2] = { capacity * node_bytes, NODE_STORE_ALIGNMENT };
    list->next = list_va;
    list->prev = list_va;
    list->store.capacity = capacity;
    list->store.used = 0;
    list->store.node_bytes = node_bytes;
    const uint32_t context = guest_thiscall(NODE_STORE_CONTEXT_VA, 0, 0, NULL);
    list->store.nodes = guest_thiscall(GUEST(const NodeStoreAllocator, GUEST_U32(context))->allocate, context, 2, request);
    list->store.owned = 1;
    guest_thiscall(NODE_STORE_THREAD_VA, list_va + (uint32_t)offsetof(StoredList, store), 0, NULL);
    list->count = 0;
    return list_va;
}

static uint32_t pair_list_construct(uint32_t list_va, uint32_t capacity)
{
    return stored_list_construct(list_va, capacity, PAIR_NODE_BYTES);
}

static uint32_t queue_list_construct(uint32_t list_va, uint32_t capacity)
{
    return stored_list_construct(list_va, capacity, QUEUE_NODE_BYTES);
}

static uint32_t text_piece_list_construct(uint32_t list_va, uint32_t capacity)
{
    return stored_list_construct(list_va, capacity, TEXT_PIECE_NODE_BYTES);
}

/* all three: thiscall (capacity); ret 4; eax = the list */
void lists_glue_pair_list_construct(void)
{
    g_eax = pair_list_construct(g_ecx, guest_arg(0));
    guest_return(4);
}

void lists_glue_queue_list_construct(void)
{
    g_eax = queue_list_construct(g_ecx, guest_arg(0));
    guest_return(4);
}

void lists_glue_text_piece_list_construct(void)
{
    g_eax = text_piece_list_construct(g_ecx, guest_arg(0));
    guest_return(4);
}

/* The list, the allocation and the nodes. -1 when the allocator would refuse: the threading would then
 * store at the bottom of memory. */
int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);
static int stored_list_ranges(GuestRange *out, int max, uint32_t node_bytes)
{
    const uint32_t bytes = guest_arg(0) * node_bytes;
    uint32_t nodes = 0;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(StoredList));
    n = memory_alloc_run_writes(out, max, n, &bytes, 1, &nodes);
    return nodes ? n : -1;
}

int lists_writes_pair_list_construct(GuestRange *out, int max) { return stored_list_ranges(out, max, PAIR_NODE_BYTES); }
int lists_writes_queue_list_construct(GuestRange *out, int max) { return stored_list_ranges(out, max, QUEUE_NODE_BYTES); }
int lists_writes_text_piece_list_construct(GuestRange *out, int max)
{
    return stored_list_ranges(out, max, TEXT_PIECE_NODE_BYTES);
}

/* 0x000F2B20: make a map of square cells with a pool of links for the objects in them: every link free and
 * chained to the next one, every cell empty. The chain is ended one link early, so the pool's last link is
 * never handed out; and the counters are 16 bits wide, so more than 0x10000 links or cells would never end
 * (both kept). */
typedef struct {
    uint32_t links;              /* +0x00  LinkEntry[] */
    uint32_t bucket_tails;       /* +0x04  uint16_t[columns x rows] */
    int32_t  columns, rows;      /* +0x08 */
    uint16_t free_head;          /* +0x10 */
    uint16_t unknown_0x12;
    float    cell_size;          /* +0x14 */
    float    cells_per_unit;     /* +0x18 */
    float    origin_x, origin_y; /* +0x1C */
    uint32_t last_rect[4];       /* +0x24  no cells yet: -1 each */
} NewCellMap;
_Static_assert(offsetof(NewCellMap, cell_size) == 0x14, "NewCellMap layout");
_Static_assert(offsetof(NewCellMap, last_rect) == 0x24, "NewCellMap layout");
_Static_assert(sizeof(NewCellMap) == 0x34, "NewCellMap size");
typedef struct { int32_t links, columns, rows; float cell_size; uint32_t origin; } CellMapPlan;       /* the arguments */

static uint32_t cell_links_make(int32_t count)
{
    const uint32_t bytes = (uint32_t)count * (uint32_t)sizeof(LinkEntry);
    const uint32_t links_va = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &bytes);
    for (int32_t i = 0; links_va && i < count; i++)
        GUEST(LinkEntry, links_va)[i] = (LinkEntry){ LINK_NONE, LINK_NONE, LINK_NONE, -1, 0 };
    return links_va;
}

static void cell_links_chain(uint32_t links_va, int32_t count)
{
    const int32_t last = count - 1;
    uint16_t link = 0;
    LinkEntry *links = GUEST(LinkEntry, links_va);
    while (link < last) {
        links[link].chain = (uint16_t)(link + 1);
        link++;
    }
    links[(int32_t)link - 1].chain = LINK_NONE;
}

static uint32_t cell_map_construct(uint32_t map_va, const CellMapPlan *plan)
{
    NewCellMap *map = GUEST(NewCellMap, map_va);
    const float *origin = GUEST(const float, plan->origin);
    const int32_t cells = plan->columns * plan->rows;
    const uint32_t tail_bytes = (uint32_t)cells * (uint32_t)sizeof(uint16_t);

    map->links = cell_links_make(plan->links);
    map->bucket_tails = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &tail_bytes);
    map->rows = plan->rows;
    map->columns = plan->columns;
    map->free_head = 0;
    map->cell_size = plan->cell_size;
    map->cells_per_unit = *GUEST(const float, GAME_FLOAT_1_VA) / plan->cell_size;
    map->origin_x = origin[0];
    map->origin_y = origin[1];
    for (int i = 0; i < 4; i++)
        map->last_rect[i] = UINT32_MAX;
    cell_links_chain(map->links, plan->links);
    for (uint16_t cell = 0; cell < cells; cell++)
        GUEST(uint16_t, map->bucket_tails)[cell] = LINK_NONE;
    return map_va;
}

/* thiscall (links, columns, rows, cell size, origin); ret 0x14; eax = the map */
void lists_glue_cell_map_construct(void)
{
    const uint32_t map = g_ecx;
    CellMapPlan plan;
    memcpy(&plan, GUEST(const void, g_esp + 4u), sizeof plan);
    g_eax = cell_map_construct(map, &plan);
    guest_return(sizeof plan);
}

/* The map and both blocks. -1 for a pool of one link or none, whose chain would be ended in front of the
 * block, and when the allocator refuses. A map of 20000 links is 240 KB: more than the harness holds. */
int lists_writes_cell_map_construct(GuestRange *out, int max)
{
    const uint32_t bytes[2] = { guest_arg(0) * (uint32_t)sizeof(LinkEntry),
                                guest_arg(1) * guest_arg(2) * (uint32_t)sizeof(uint16_t) };
    uint32_t made[2] = { 0, 0 };
    int n = add_write_range(out, max, 0, g_ecx, sizeof(NewCellMap));
    if ((int32_t)guest_arg(0) < 2)
        return -1;
    n = memory_alloc_run_writes(out, max, n, bytes, 2, made);
    return made[0] && made[1] ? n : -1;
}

/* 0x00105400: erase the nodes [first, last) of a list whose nodes come from its own store, and have the
 * object each one holds taken care of (slot +0x24, with 1). A node goes back to the store before its
 * object is told; a node without an object is only given back. */
typedef struct {
    uint32_t next, prev, unknown_0x08;               /* +0x00 */
    uint32_t count;              /* +0x0C */
    uint8_t  unknown_0x10[0x10];
    uint32_t free_list;          /* +0x20 */
    uint32_t taken;              /* +0x24 */
} HeldObjectList;
_Static_assert(offsetof(HeldObjectList, free_list) == 0x20, "HeldObjectList layout");
typedef struct { uint32_t unknown_0x00[2], delete_self; } HeldObjectClass;               /* +0x08  (flags) */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t let_go; } HeldPartClass;           /* +0x24  (flags) */
_Static_assert(offsetof(HeldPartClass, let_go) == 0x24, "HeldPartClass layout");

static void held_object_list_erase(uint32_t list_va, uint32_t first, uint32_t last)
{
    HeldObjectList *list = GUEST(HeldObjectList, list_va);
    const uint32_t flags = 1;
    uint32_t node_va = first;
    while (node_va != last) {
        EntryNode *node = GUEST(EntryNode, node_va);
        const uint32_t object = node->entry, next = node->next, prev = node->prev;
        GUEST(EntryNode, prev)->next = next;
        GUEST(EntryNode, next)->prev = prev;
        node->next = 0;
        node->prev = 0;
        list->count--;
        node->next = list->free_list;
        list->free_list = node_va;
        list->taken--;
        if (object)
            guest_thiscall(GUEST(const HeldPartClass, GUEST_U32(object))->let_go, object, 1, &flags);
        node_va = next;
    }
}

/* thiscall (first, last); ret 8; no result: no caller reads one. The objects are of many classes:
 * lists_writes_decline. */
void lists_glue_held_object_list_erase(void)
{
    held_object_list_erase(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

/* 0x000FBE50: erase the links [first, last) of an intrusive list and delete the object each belongs to
 * (slot +0x08). The link is cleared before its object is deleted; an empty link is only taken off. */
static void intrusive_list_delete_range(uint32_t list_va, uint32_t first, uint32_t last)
{
    IntrusiveList *list = GUEST(IntrusiveList, list_va);
    const uint32_t flags = 1;
    uint32_t link_va = first;
    while (link_va != last) {
        IntrusiveLink *link = GUEST(IntrusiveLink, link_va);
        const uint32_t object = link->item, next = link->next, prev = link->prev;
        GUEST(IntrusiveLink, prev)->next = next;
        GUEST(IntrusiveLink, next)->prev = prev;
        link->next = 0;
        link->prev = 0;
        link->item = 0;
        list->count--;
        if (object)
            guest_thiscall(GUEST(const HeldObjectClass, GUEST_U32(object))->delete_self, object, 1, &flags);
        link_va = next;
    }
}

/* thiscall (first, last); ret 8; no result: both callers go on to something else. Whatever the objects'
 * destructors write: lists_writes_decline. */
void lists_glue_intrusive_list_delete_range(void)
{
    intrusive_list_delete_range(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

/* 0x00104E90: put an object on the world's list of objects to be deleted when the step ends (0x00105170
 * empties it), once: the first time, the object is told first (slot +0x04). */
#define LIST_ADD_ONCE_VA 0x0009E310u             /* thiscall (value); the list is at +0x10 of what it is given */
typedef struct { uint32_t unknown_0x00, leaving; } DoomedObjectClass;                    /* +0x04  () */
typedef struct {
    uint8_t   unknown_0x00[0x3064];
    uint8_t   doomed_holder[0x10];                   /* +0x3064 */
    EntryNode doomed;            /* +0x3074  the list's head */
} WorldDoomed;
_Static_assert(offsetof(WorldDoomed, doomed_holder) == 0x3064, "WorldDoomed layout");
_Static_assert(offsetof(WorldDoomed, doomed) == 0x3074, "WorldDoomed layout");

static void world_doom_object(uint32_t world_va, uint32_t object)
{
    const uint32_t head = world_va + (uint32_t)offsetof(WorldDoomed, doomed);
    uint32_t node = GUEST(const EntryNode, head)->next;
    while (node != head && GUEST(const EntryNode, node)->entry != object)
        node = GUEST(const EntryNode, node)->next;
    if (node != head)
        return;
    guest_thiscall(GUEST(const DoomedObjectClass, GUEST_U32(object))->leaving, object, 0, NULL);
    guest_thiscall(LIST_ADD_ONCE_VA, world_va + (uint32_t)offsetof(WorldDoomed, doomed_holder), 1, &object);
}

/* thiscall (object); ret 4; no result. What an object does when it leaves is its own affair:
 * lists_writes_decline. */
void lists_glue_world_doom_object(void)
{
    world_doom_object(g_ecx, guest_arg(0));
    guest_return(4);
}

int lists_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x000FFE50: hand the player's object what his controller holds at the moment, as messages on the
 * global queue, all delivered at the end: one for each entry of the controller's record (or of all
 * four, while no record is the player's), two settings, the numbers 0..3, and a last one. */
#define CONTROL_FOCUS_PTR_VA    0x00258548u  /* -> ControlFocus */
#define CONTROL_RECORD_KEY      0x540EBAEDu
#define CONTROL_RECORD_FIND_VA  0x000FEF00u  /* ecx = key -> the record's handle, or 0 */
#define CONTROL_HANDLE_INDEX_VA 0x000FF100u  /* thiscall (): the record's number */
#define CONTROL_RECORD_VA       0x000FF250u  /* ecx = number -> the record */
#define CONTROL_ENTRY_COUNT_VA  0x000FF1A0u  /* thiscall () */
#define CONTROL_ENTRY_VA        0x000FF1C0u  /* thiscall (i) */
#define CONTROL_SETTING_VA      0x000FF270u  /* ecx = which -> its value */
#define QUEUE_DELIVER_ALL_VA    0x000FDAC0u
enum { CONTROL_RECORDS = 4, CONTROL_NUMBERS = 4 };
enum { CONTROL_ENTRY_ONCE = 2, CONTROL_ENTRY_LAST_VALUED = 4 };
enum { CONTROL_KIND_LAST = 0x0F, CONTROL_KIND_SETTING = 0x10, CONTROL_KIND_NUMBER = 0x11 };
enum { CONTROL_SETTING_FIRST = 8, CONTROL_SETTING_SECOND = 9 };

typedef struct {
    uint32_t object;             /* +0x00  who the messages are for */
    uint8_t  once_is_enough;     /* +0x04 */
} ControlFocus;
typedef struct { uint32_t unknown_0x00; uint8_t listens; } ControlledObject;              /* +0x04 */
typedef struct { uint32_t name, kind, value; } ControlEntry;
typedef struct { uint32_t subject, kind; FlagWord flag; uint32_t value, name; } ControlMessage;
_Static_assert(sizeof(ControlMessage) == sizeof(QueueMessage), "ControlMessage size");

static const ControlFocus *control_focus(void)
{
    return GUEST(const ControlFocus, GUEST_U32(CONTROL_FOCUS_PTR_VA));
}

/* only the low byte of the flag word is set, as in 0x000FDF40 (kept) */
static void control_message_push(uint32_t message_va, uint32_t kind, bool flag, uint32_t value, uint32_t name)
{
    ControlMessage *m = GUEST(ControlMessage, message_va);
    m->subject = control_focus()->object;
    m->kind = kind;
    m->flag.flag = flag;
    m->value = value;
    m->name = name;
    guest_thiscall(QUEUE_PUSH_TRACKED_VA, message_va, 0, NULL);
}

/* An entry of the kind 2 is told only the first time while one is enough. */
static void control_record_tell(uint32_t message_va, uint32_t record_va)
{
    bool told = false;
    for (uint32_t i = 0; i < guest_thiscall(CONTROL_ENTRY_COUNT_VA, record_va, 0, NULL); i++) {
        const ControlEntry *entry = GUEST(const ControlEntry, guest_thiscall(CONTROL_ENTRY_VA, record_va, 1, &i));
        const int32_t kind = (int32_t)entry->kind;
        const bool once = kind == CONTROL_ENTRY_ONCE;
        const uint32_t value = kind >= CONTROL_ENTRY_ONCE && kind <= CONTROL_ENTRY_LAST_VALUED ? entry->value : 0;
        if (told && once)
            continue;
        control_message_push(message_va, (uint32_t)kind, true, value, entry->name);
        if (control_focus()->once_is_enough && once)
            told = true;
    }
}

static void control_state_tell(uint32_t message_va)
{
    const uint32_t object = control_focus()->object;
    if (object && GUEST(const ControlledObject, object)->listens) {
        const uint32_t handle = guest_thiscall(CONTROL_RECORD_FIND_VA, CONTROL_RECORD_KEY, 0, NULL);
        for (uint32_t i = 0; i < CONTROL_RECORDS; i++)
            if (!handle || guest_thiscall(CONTROL_HANDLE_INDEX_VA, handle, 0, NULL) == i)
                control_record_tell(message_va, guest_thiscall(CONTROL_RECORD_VA, i, 0, NULL));
        for (uint32_t which = CONTROL_SETTING_FIRST; which <= CONTROL_SETTING_SECOND; which++)
            control_message_push(message_va, CONTROL_KIND_SETTING, true, guest_thiscall(CONTROL_SETTING_VA, which, 0, NULL), 0);
        for (uint32_t number = 0; number < CONTROL_NUMBERS; number++)
            control_message_push(message_va, CONTROL_KIND_NUMBER, true, number, 0);
        control_message_push(message_va, CONTROL_KIND_LAST, false, 0, 0);
    }
    guest_thiscall(QUEUE_DELIVER_ALL_VA, 0, 0, NULL);
}

/* no arguments, not even ecx; plain ret; no result. The message is the frame's last 0x14 bytes. What
 * the object does on hearing them has no bound: lists_writes_decline. */
void lists_glue_control_state_tell(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x30u;
    control_state_tell(entry - (uint32_t)sizeof(ControlMessage));
    g_esp = entry;
    guest_return(0);
}

/* 0x000FFD90: delete the object the messages above are for, and then the queue. */
#define QUEUE_DESTROY_VA 0x000FE6B0u         /* (): the global queue and its peak */
typedef struct { uint32_t unknown_0x00[2], destroy; } ControlledObjectClass;              /* +0x08  (1: free it too) */

static void control_focus_delete(void)
{
    const uint32_t object = control_focus()->object, free_it = 1;
    if (object) {
        guest_thiscall(GUEST(const ControlledObjectClass, GUEST_U32(object))->destroy, object, 1, &free_it);
        GUEST(ControlFocus, GUEST_U32(CONTROL_FOCUS_PTR_VA))->object = 0;
    }
    guest_thiscall(QUEUE_DESTROY_VA, 0, 0, NULL);      /* leaves whatever is in ecx there: not used */
}

/* no arguments; the original ends by jumping to the queue's, which takes none; no result. An object
 * destroyed has no bound: lists_writes_decline. */
void lists_glue_control_focus_delete(void)
{
    control_focus_delete();
    guest_return(0);
}


/* ------------------------------------------------- pools filled eight objects at a time
 *
 * The parts of the running effects come from pools like ObjectPool. A pool that is out of free
 * objects takes a block of eight from the level's own heap, up to its limit. An object keeps, after
 * its own fields, the next one in the pool and its place in the block it came with (0 to 7), so the
 * block can be found again when the pool is emptied. The pools differ in the object only. */
#define CURRENT_MANAGER_VA   0x000DAAF0u   /* () -> the resource manager */
#define RESOURCE_MANAGER_HOLDER_VA 0x00250B6Cu  /* -> ResourceManagerHolder */
#define CONTEXT_PUSH_VA      0x000D8120u   /* thiscall (): makes this heap the current one */
#define CONTEXT_POP_VA       0x000D8160u   /* () */
#define PUSHING_CONSTRUCT_VA 0x001210B0u   /* thiscall () */
#define PUSHING_DESTROY_VA   0x00121100u   /* thiscall () */
#define PART_CONSTRUCT_A_VA  0x00121810u   /* thiscall () */
#define PART_CONSTRUCT_B_VA  0x00121A70u   /* thiscall () */
#define PLACED_OBJECT_CLASS_VA 0x00236798u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t live;               /* +0x04  the ones in use */
    uint32_t free;               /* +0x08 */
    int32_t  made;               /* +0x0C  objects in all the blocks */
    int32_t  free_count;         /* +0x10 */
    int32_t  limit;              /* +0x14  no more blocks past this many; 0: no limit */
} BlockPool;
_Static_assert(offsetof(BlockPool, live) == offsetof(ObjectPool, live), "BlockPool layout");
_Static_assert(offsetof(BlockPool, free_count) == offsetof(ObjectPool, released), "BlockPool layout");
_Static_assert(sizeof(BlockPool) == 0x18, "BlockPool layout");

enum { POOL_BLOCK_OBJECTS = 8 };
typedef struct { uint32_t next; uint8_t place; uint8_t unknown[3]; } PoolTail;
typedef struct { uint8_t object[0x08]; PoolTail tail; } Pooled10;    /* an EffectPushing (emitters.c), or a small one */
typedef struct { uint8_t object[0x2C]; PoolTail tail; } Pooled34;
typedef struct { uint8_t object[0x44]; PoolTail tail; } Pooled4C;
typedef struct { uint8_t object[0xC0]; PoolTail tail; } PooledC8;
_Static_assert(sizeof(Pooled10) == 0x10 && sizeof(Pooled34) == 0x34, "pooled object sizes");
_Static_assert(sizeof(Pooled4C) == 0x4C && sizeof(PooledC8) == 0xC8, "pooled object sizes");

/* What the pools differ in: the object's size, where its PoolTail is, and what makes a new one. */
typedef struct { uint32_t bytes, tail; void (*construct)(uint32_t object_va); } PooledKind;

/* The object of the pool 0x00118030 (what 0x001047C0 in objects.c places; 0x0011B980 sets the rest): a class,
 * an empty list and an index of -1. */
typedef struct {
    uint32_t vtable;
    uint32_t next, prev;         /* +0x04  the list's sentinel */
    uint32_t field_0x0C;
    uint16_t index;              /* +0x10 */
} PooledPlacedObject;
_Static_assert(offsetof(PooledPlacedObject, index) == 0x10, "PooledPlacedObject layout");

static void pooled_leave_as_is(uint32_t object_va) { (void)object_va; }
static void pushing_construct(uint32_t object_va) { guest_thiscall(PUSHING_CONSTRUCT_VA, object_va, 0, NULL); }
static void part_construct_a(uint32_t object_va)  { guest_thiscall(PART_CONSTRUCT_A_VA, object_va, 0, NULL); }
static void part_construct_b(uint32_t object_va)  { guest_thiscall(PART_CONSTRUCT_B_VA, object_va, 0, NULL); }

static void placed_object_construct(uint32_t object_va)
{
    PooledPlacedObject *o = GUEST(PooledPlacedObject, object_va);
    const uint32_t list_va = object_va + (uint32_t)offsetof(PooledPlacedObject, next);
    o->vtable = PLACED_OBJECT_CLASS_VA;
    o->field_0x0C = 0;
    o->next = list_va;
    o->prev = list_va;
    o->index = 0xFFFFu;
}

static const PooledKind k_pooled_pushing = { sizeof(Pooled10), offsetof(Pooled10, tail), pushing_construct };
static const PooledKind k_pooled_small   = { sizeof(Pooled10), offsetof(Pooled10, tail), pooled_leave_as_is };
static const PooledKind k_pooled_34      = { sizeof(Pooled34), offsetof(Pooled34, tail), pooled_leave_as_is };
static const PooledKind k_pooled_part_a  = { sizeof(Pooled4C), offsetof(Pooled4C, tail), part_construct_a };
static const PooledKind k_pooled_part_b  = { sizeof(Pooled4C), offsetof(Pooled4C, tail), part_construct_b };
static const PooledKind k_pooled_placed  = { sizeof(PooledC8), offsetof(PooledC8, tail), placed_object_construct };

static PoolTail *pool_tail(uint32_t object_va, const PooledKind *kind) { return GUEST(PoolTail, object_va + kind->tail); }

typedef struct { uint8_t unknown_0x000[0x3F0]; uint32_t heap; } LevelWithHeap;             /* +0x3F0 */
typedef struct { uint32_t unknown_0x00, take, give_back; } LevelHeapClass;                 /* +0x04 (bytes, align), (block) */
_Static_assert(offsetof(LevelWithHeap, heap) == 0x3F0, "LevelWithHeap layout");
_Static_assert(offsetof(LevelHeapClass, give_back) == 0x08, "LevelHeapClass layout");

static uint32_t level_heap_of(uint32_t manager_va)
{
    return GUEST(const LevelWithHeap, GUEST(const ResourceManager, manager_va)->level_va)->heap;
}

static uint32_t level_heap_take(uint32_t bytes)
{
    const uint32_t manager = guest_thiscall(CURRENT_MANAGER_VA, 0, 0, NULL), args[2] = { bytes, 0x10u };
    guest_thiscall(CONTEXT_PUSH_VA, level_heap_of(manager), 0, NULL);
    const uint32_t heap = level_heap_of(manager);
    const uint32_t block = guest_thiscall(GUEST(const LevelHeapClass, GUEST_U32(heap))->take, heap, 2, args);
    guest_thiscall(CONTEXT_POP_VA, 0, 0, NULL);
    return block;
}

/* An object for use: a free one, or the last of a new block whose others become free ones. 0 when the
 * pool may not grow, or the heap has no room. */
static uint32_t block_pool_take(BlockPool *pool, const PooledKind *kind)
{
    uint32_t object = pool->free;
    if (object) {
        pool->free = pool_tail(object, kind)->next;
        pool_tail(object, kind)->next = pool->live;
        pool->free_count--;
        pool->live = object;
        return object;
    }
    if (pool->limit && pool->made >= pool->limit)
        return 0;
    object = level_heap_take(POOL_BLOCK_OBJECTS * kind->bytes);
    if (!object)
        return 0;
    for (uint8_t place = 0; place < POOL_BLOCK_OBJECTS - 1; place++, object += kind->bytes) {
        kind->construct(object);
        pool_tail(object, kind)->place = place;
        pool_tail(object, kind)->next = pool->free;
        pool->free = object;
        pool->free_count++;
    }
    kind->construct(object);
    pool_tail(object, kind)->next = pool->live;
    pool_tail(object, kind)->place = POOL_BLOCK_OBJECTS - 1;
    pool->made += POOL_BLOCK_OBJECTS;
    pool->live = object;
    return object;
}

/* 0x001171C0: something that pushes particles about (EffectPushing in emitters.c), for 0x001173B0. */
static uint32_t pushing_pool_take(uint32_t pool_va) { return block_pool_take(GUEST(BlockPool, pool_va), &k_pooled_pushing); }

/* 0x001175E0, 0x001176A0: a part of an effect, of the class 0x00236F48 or 0x00236F78, for 0x00117ED0. */
static uint32_t part_pool_a_take(uint32_t pool_va) { return block_pool_take(GUEST(BlockPool, pool_va), &k_pooled_part_a); }
static uint32_t part_pool_b_take(uint32_t pool_va) { return block_pool_take(GUEST(BlockPool, pool_va), &k_pooled_part_b); }

/* 0x00118030: an object of the class 0x00236798, for 0x001184A0. */
static uint32_t placed_object_pool_take(uint32_t pool_va) { return block_pool_take(GUEST(BlockPool, pool_va), &k_pooled_placed); }

/* 0x0011A420: a particle's place in an emitter (0x34 bytes, Particle in emitters.c), as they come from
 * the heap, for the chains 0x0011A540 makes. */
static uint32_t source_pool_take(uint32_t pool_va) { return block_pool_take(GUEST(BlockPool, pool_va), &k_pooled_34); }

/* 0x0011CCE0: a link of a chain (0x0011D170 makes them), as it comes from the heap. */
static uint32_t chain_link_pool_take(uint32_t pool_va) { return block_pool_take(GUEST(BlockPool, pool_va), &k_pooled_small); }

/* thiscall, no arguments; eax = the object or 0; two or three registers saved before the calls */
void lists_glue_pushing_pool_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = pushing_pool_take(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_part_pool_a_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = part_pool_a_take(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_part_pool_b_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = part_pool_b_take(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_placed_object_pool_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = placed_object_pool_take(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_source_pool_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = source_pool_take(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_chain_link_pool_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = chain_link_pool_take(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The heap every pool here takes from, found as the calls find it. */
static uint32_t level_heap_now(void)
{
    return level_heap_of(GUEST(const ResourceManagerHolder, GUEST_U32(RESOURCE_MANAGER_HOLDER_VA))->manager_va);
}

static int context_stack_ranges(GuestRange *out, int max, int n)
{
    return add_write_range(out, max, n, context_owner() + (uint32_t)offsetof(ContextStack, entries),
                           (uint32_t)(sizeof(ContextStack) - offsetof(ContextStack, entries)));
}

/* The pool, and either the free object's link, or the stack of current heaps, what the heap changes to
 * hand out the block, and the block. -1 only when the heap would have to grow (memory.c). */
static int block_pool_take_ranges(GuestRange *out, int max, const PooledKind *kind)
{
    const BlockPool *pool = GUEST(const BlockPool, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(BlockPool));
    if (pool->free)
        return add_write_range(out, max, n, pool->free + kind->tail, sizeof(uint32_t));
    if (pool->limit && pool->made >= pool->limit)
        return n;
    n = context_stack_ranges(out, max, n);
    return memory_heap_take_writes(out, max, n, level_heap_now(), POOL_BLOCK_OBJECTS * kind->bytes);
}

int lists_writes_pushing_pool_take(GuestRange *out, int max) { return block_pool_take_ranges(out, max, &k_pooled_pushing); }
int lists_writes_part_pool_take(GuestRange *out, int max)    { return block_pool_take_ranges(out, max, &k_pooled_part_a); }
int lists_writes_placed_object_pool_take(GuestRange *out, int max)  { return block_pool_take_ranges(out, max, &k_pooled_placed); }
int lists_writes_source_pool_take(GuestRange *out, int max)  { return block_pool_take_ranges(out, max, &k_pooled_34); }

/* ---- emptying them: every object must have been released */

/* The first object of every block, from the free ones, chained in the order found. `leave`, if any, is
 * called for each free object. */
static uint32_t pool_blocks_collect(const BlockPool *pool, const PooledKind *kind, void (*leave)(uint32_t object_va))
{
    uint32_t first = 0, last = 0, next;
    for (uint32_t object = pool->free; object; object = next) {
        PoolTail *tail = pool_tail(object, kind);
        next = tail->next;
        if (tail->place == 0) {
            if (first)
                pool_tail(last, kind)->next = object;
            else
                first = object;
            last = object;
            tail->next = 0;
        }
        if (leave)
            leave(object);
    }
    return first;
}

static void block_pool_empty(BlockPool *pool, const PooledKind *kind, void (*leave)(uint32_t object_va))
{
    uint32_t block = pool_blocks_collect(pool, kind, leave), next;
    const uint32_t manager = guest_thiscall(CURRENT_MANAGER_VA, 0, 0, NULL);
    guest_thiscall(CONTEXT_PUSH_VA, level_heap_of(manager), 0, NULL);
    for (; block; block = next) {
        const uint32_t heap = level_heap_of(manager);
        next = pool_tail(block, kind)->next;
        guest_thiscall(GUEST(const LevelHeapClass, GUEST_U32(heap))->give_back, heap, 1, &block);
    }
    guest_thiscall(CONTEXT_POP_VA, 0, 0, NULL);
    pool->free = 0;
    pool->made = 0;
    pool->free_count = 0;
}

static void pushing_destroy(uint32_t object_va) { guest_thiscall(PUSHING_DESTROY_VA, object_va, 0, NULL); }

/* 0x00116770, 0x00116820, 0x001168A0, 0x00117D50: give the blocks of a pool back to the level's heap, as
 * the last step of its destruction: the pools of 0x00118030, 0x0011A420, 0x0011CCE0 and 0x001171C0. The
 * last one's objects are destroyed first. */
static void placed_object_pool_empty(uint32_t pool_va)     { block_pool_empty(GUEST(BlockPool, pool_va), &k_pooled_placed, NULL); }
static void source_pool_empty(uint32_t pool_va)     { block_pool_empty(GUEST(BlockPool, pool_va), &k_pooled_34, NULL); }
static void chain_link_pool_empty(uint32_t pool_va) { block_pool_empty(GUEST(BlockPool, pool_va), &k_pooled_small, NULL); }
static void pushing_pool_empty(uint32_t pool_va)    { block_pool_empty(GUEST(BlockPool, pool_va), &k_pooled_pushing, pushing_destroy); }

/* thiscall, no arguments; the callers, destructors, use no result; four registers saved (and one local
 * in the last) */
void lists_glue_placed_object_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    placed_object_pool_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_source_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    source_pool_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_chain_link_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    chain_link_pool_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_pushing_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    pushing_pool_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

int memory_free_many_writes(GuestRange *, int, int, const uint32_t *blocks, int count);     /* memory.c */

/* The pool, the stack of current heaps, the free objects' links and classes that change, and what giving
 * back the blocks changes in the heap. */
static int block_pool_empty_ranges(GuestRange *out, int max, const PooledKind *kind, uint32_t destroyed_bytes)
{
    enum { MOST_BLOCKS = 256 };
    uint32_t blocks[MOST_BLOCKS];
    const uint32_t heap = level_heap_now();
    int count = 0, n = add_write_range(out, max, 0, g_ecx, sizeof(BlockPool));

    if (GUEST(const LevelHeapClass, GUEST_U32(heap))->give_back != HEAP_FREE_VA)
        return -1;                       /* neither of the heap classes there are */
    n = context_stack_ranges(out, max, n);
    for (uint32_t object = GUEST(const BlockPool, g_ecx)->free; object && n >= 0; object = pool_tail(object, kind)->next) {
        n = add_write_range(out, max, n, object, destroyed_bytes);
        if (pool_tail(object, kind)->place != 0)
            continue;
        if (count == MOST_BLOCKS)
            return -1;
        blocks[count++] = object;
        n = add_write_range(out, max, n, object + kind->tail, sizeof(uint32_t));
    }
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}

int lists_writes_placed_object_pool_empty(GuestRange *out, int max)     { return block_pool_empty_ranges(out, max, &k_pooled_placed, 0); }
int lists_writes_source_pool_empty(GuestRange *out, int max)     { return block_pool_empty_ranges(out, max, &k_pooled_34, 0); }
int lists_writes_chain_link_pool_empty(GuestRange *out, int max) { return block_pool_empty_ranges(out, max, &k_pooled_small, 0); }
int lists_writes_pushing_pool_empty(GuestRange *out, int max)    { return block_pool_empty_ranges(out, max, &k_pooled_pushing, sizeof(uint32_t)); }

/* ------------------------------------------------- the 128 records at 0x00286798
 *
 * A Pool (above) of 128-byte records, with how many are in use, and a table entry found once. What
 * 0x0010C790 starts takes a record each. */
#define HEAP_IN_USE_VA        0x000D8110u     /* () -> the current heap */
#define POOL_THREAD_VA        0x000507B0u     /* thiscall () */
#define USED_RECORD_CONSTRUCT_VA 0x00113B50u  /* thiscall () -> the record */
#define SUBJECT_TABLE_VA       0x00278A50u     /* -> the hash table 0x0010E3F0 looks in */
#define TABLE_VALUE_VA        0x0010E3F0u     /* thiscall (key) -> the value, or 0 */
enum { USED_POOL_RECORDS = 0x80, USED_RECORD_BYTES = 0x80 };
typedef struct {
    int32_t  used;               /* +0x00 */
    int32_t  count;              /* +0x04 */
    uint32_t element_size;       /* +0x08 */
    uint32_t base;               /* +0x0C */
    uint8_t  owns_base;          /* +0x10 */
    uint8_t  unknown_0x11[3];
    uint32_t free;               /* +0x14  each free record starts with the next one */
    uint32_t subject_entry;       /* +0x18  the table's value for the key of the world's subject, once looked for and found */
} UsedPool;
_Static_assert(offsetof(UsedPool, count) == offsetof(Pool, count), "UsedPool layout");
_Static_assert(offsetof(UsedPool, base) == offsetof(Pool, base), "UsedPool layout");
_Static_assert(offsetof(UsedPool, free) == offsetof(Pool, free), "UsedPool layout");
_Static_assert(sizeof(UsedPool) == 0x1C, "UsedPool size");

/* 0x00113B10: construct it. A refused allocation is not looked for (kept). */
static void used_pool_construct(uint32_t pool_va)
{
    UsedPool *pool = GUEST(UsedPool, pool_va);
    const uint32_t args[2] = { USED_POOL_RECORDS * USED_RECORD_BYTES, 0x10u };
    pool->used = 0;
    pool->count = USED_POOL_RECORDS;
    pool->element_size = USED_RECORD_BYTES;
    const uint32_t heap = guest_thiscall(HEAP_IN_USE_VA, 0, 0, NULL);
    pool->base = guest_thiscall(GUEST(const LevelHeapClass, GUEST_U32(heap))->take, heap, 2, args);
    pool->owns_base = 1;
    guest_thiscall(POOL_THREAD_VA, pool_va, 0, NULL);
    pool->subject_entry = 0;
}

/* thiscall, no arguments; one saved register; the result is the pool */
void lists_glue_used_pool_construct(void)
{
    const uint32_t entry = g_esp, pool = g_ecx;
    g_esp = entry - 4u;
    used_pool_construct(pool);
    g_esp = entry;
    g_eax = pool;
    guest_return(0);
}

/* the pool, what the allocation changes, and the block; -1 only when the heap would have to grow */
int lists_writes_used_pool_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(UsedPool));
    return memory_alloc_16_object_writes(out, max, n, USED_POOL_RECORDS * USED_RECORD_BYTES);
}

/* 0x00113DA0: a record for use, constructed, or 0 when all are in use. */
static uint32_t used_pool_take(UsedPool *pool)
{
    if (pool->used == pool->count)
        return 0;
    const uint32_t record = pool->free;
    pool->used++;
    pool->free = GUEST_U32(record);
    return guest_thiscall(USED_RECORD_CONSTRUCT_VA, record, 0, NULL);
}

void lists_glue_used_pool_take(void)   /* thiscall, no arguments; the record or 0 */
{
    g_eax = used_pool_take(GUEST(UsedPool, g_ecx));
    guest_return(0);
}

/* the count, the free list's head, and the record: its construction stays in it */
int lists_writes_used_pool_take(GuestRange *out, int max)
{
    const UsedPool *pool = GUEST(const UsedPool, g_ecx);
    if (pool->used == pool->count)
        return 0;
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(UsedPool));
    return add_write_range(out, max, n, pool->free, USED_RECORD_BYTES);
}

/* 0x00113AE0: the table's value for the key that what the world keeps at +0x3050 has, looked for until it is found and then kept. */
typedef struct { uint8_t unknown_0x0000[0x3050]; uint32_t subject; } SubjectWorld;     /* +0x3050  a word: KeyedSubject * */
typedef struct { uint32_t unknown_0x00, key; } KeyedSubject;                          /* +0x04 */
_Static_assert(offsetof(SubjectWorld, subject) == 0x3050, "SubjectWorld layout");

static uint32_t used_pool_subject_entry(UsedPool *pool)
{
    if (!pool->subject_entry) {
        const uint32_t subject = GUEST_U32(GUEST(const SubjectWorld, world_va())->subject);
        const uint32_t key = GUEST(const KeyedSubject, subject)->key;
        pool->subject_entry = guest_thiscall(TABLE_VALUE_VA, GUEST_U32(SUBJECT_TABLE_VA), 1, &key);
    }
    return pool->subject_entry;
}

/* thiscall, no arguments; one saved register; the value or 0 */
void lists_glue_used_pool_subject_entry(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = used_pool_subject_entry(GUEST(UsedPool, g_ecx));
    g_esp = entry;
    guest_return(0);
}

int lists_writes_used_pool_subject_entry(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(UsedPool, subject_entry), sizeof(uint32_t));
}

/* 0x00110820: take a node out of a binary search tree and free it. Where it had two children, the next
 * node in order takes its place. When that next node is the node's own right child and has nothing to
 * its right, the node's right link is empty by then and a parent link is stored at address 8 (kept). */
typedef struct { uint32_t left, right, parent; } OrderedNode;
typedef struct {
    uint32_t root;               /* +0x00 */
    uint8_t  unknown_0x04[0x28];
    int32_t  count;              /* +0x2C */
} OrderedTree;
_Static_assert(offsetof(OrderedNode, parent) == 0x08, "OrderedNode layout");
_Static_assert(offsetof(OrderedTree, count) == 0x2C, "OrderedTree layout");

static OrderedNode *ordered_node(uint32_t node_va) { return GUEST(OrderedNode, node_va); }

static uint32_t ordered_tree_leftmost(uint32_t node)
{
    while (ordered_node(node)->left)
        node = ordered_node(node)->left;
    return node;
}

/* the node's successor, lifted out of its own place and given the node's links */
static uint32_t ordered_tree_lift_next(uint32_t node)
{
    const uint32_t next = ordered_tree_leftmost(ordered_node(node)->right), below = ordered_node(next)->right;
    if (below)
        ordered_node(below)->parent = ordered_node(next)->parent;
    OrderedNode *above = ordered_node(ordered_node(next)->parent);
    if (above->left == next)
        above->left = below;
    else
        above->right = below;
    ordered_node(next)->parent = ordered_node(node)->parent;
    ordered_node(next)->left = ordered_node(node)->left;
    ordered_node(next)->right = ordered_node(node)->right;
    ordered_node(ordered_node(node)->left)->parent = next;
    ordered_node(ordered_node(node)->right)->parent = next;
    return next;
}

static void ordered_tree_remove(OrderedTree *tree, uint32_t node)
{
    const uint32_t left = ordered_node(node)->left, right = ordered_node(node)->right;
    const uint32_t parent = ordered_node(node)->parent;
    uint32_t heir = left ? left : right;
    if (left && right)
        heir = ordered_tree_lift_next(node);
    else if (heir)
        ordered_node(heir)->parent = parent;
    if (node == tree->root)
        tree->root = heir;
    else if (left && right) {               /* both links are asked about here, only the left one below */
        if (ordered_node(parent)->left == node)
            ordered_node(parent)->left = heir;
        if (ordered_node(parent)->right == node)
            ordered_node(parent)->right = heir;
    } else if (ordered_node(parent)->left == node)
        ordered_node(parent)->left = heir;
    else
        ordered_node(parent)->right = heir;
    tree->count--;
    game_free(node);
}

/* thiscall, (node); ret 4; two saved registers; its caller uses no result */
void lists_glue_ordered_tree_remove(void)
{
    const uint32_t entry = g_esp, node = guest_arg(0);
    g_esp = entry - 8u;
    ordered_tree_remove(GUEST(OrderedTree, g_ecx), node);
    g_esp = entry;
    guest_return(4);
}

/* the tree, the node and those next to it, the successor and those next to that, and the free */
int lists_writes_ordered_tree_remove(GuestRange *out, int max)
{
    const uint32_t node = guest_arg(0);
    const OrderedNode *o = ordered_node(node);
    uint32_t touched[6] = { node, o->parent, o->left, o->right, 0, 0 };
    int n = add_write_range(out, max, 0, g_ecx, sizeof(OrderedTree));
    if (o->left && o->right) {
        const uint32_t next = ordered_tree_leftmost(o->right);
        const OrderedNode *lifted = ordered_node(next);
        touched[4] = lifted->right;
        touched[5] = lifted->parent;
        n = add_write_range(out, max, n, next, sizeof(OrderedNode));
        if (next == o->right && !lifted->right)
            n = add_write_range(out, max, n, (uint32_t)offsetof(OrderedNode, parent), sizeof(uint32_t));
    }
    for (int i = 0; i < 6; i++)
        if (touched[i])
            n = add_write_range(out, max, n, touched[i], sizeof(OrderedNode));
    return n < 0 ? -1 : memory_free_writes(out, max, n, node);
}

/* 0x001109F0: tell the first listed object whose kind has the key to finish, with no time given
 * (0x0011D6D0, classes.c). The 0 is left in the argument (kept). Nothing when no listed object has that kind. */
#define LISTED_OBJECT_FINISH_VA 0x0011D6D0u   /* thiscall (seconds) */

static void listed_kind_finish(const ListedObjects *list, uint32_t *argument)
{
    const uint32_t key = *argument;
    for (int32_t i = 0; i < list->count; i++) {
        const uint32_t object = GUEST(const uint32_t, list->objects)[i];
        const ObjectKindRef *ref = GUEST(const ObjectKindRef, GUEST(const ListedObject, object)->kind_ref);
        if (GUEST(const ObjectKind, ref->kind)->key == key) {
            *argument = 0;
            guest_thiscall(LISTED_OBJECT_FINISH_VA, object, 1, argument);
            return;
        }
    }
}

/* thiscall, (key); ret 4: a tail jump on the reused argument slot; no result */
void lists_glue_listed_kind_finish(void)
{
    listed_kind_finish(GUEST(const ListedObjects, g_ecx), GUEST(uint32_t, g_esp + 4u));
    guest_return(4);
}


/* 0x0006D860: the destructor of the marked things (vtable 0x0022B848): off the world's list, the members of
 * the first list deleted, then the three lists emptied from the last to the first, each with its nodes'
 * block given back when it is its own. */
#define MARKED_THINGS_CLASS       0x0022B848u
#define MARKED_WORLD_LIST         0x30D8u
#define MARKED_MEMBERS_DELETE_VA  0x00105400u   /* thiscall on the list: (first, last) */
typedef struct {
    uint32_t     vtable;
    uint8_t      unknown_0x04[0x0C];
    OwnPoolList  members;        /* +0x10 */
    NodePoolList second;         /* +0x38 */
    NodePoolList third;          /* +0x5C */
} MarkedThingLists;
_Static_assert(offsetof(MarkedThingLists, second) == 0x38, "MarkedThingLists layout");
_Static_assert(offsetof(MarkedThingLists, third) == 0x5C, "MarkedThingLists layout");

static void node_pool_list_destroy(uint32_t list_va, uint32_t end_va)
{
    const NodePoolList *list = GUEST(const NodePoolList, list_va);
    const uint32_t all[3] = { end_va, list->next, list_va };
    guest_thiscall(NODES_ERASE_VA, list_va, 3, all);
    if (!list->owns_nodes)
        return;
    const uint32_t nodes = list->nodes, heap = heap_context();
    guest_thiscall(heap_class(heap)->free, heap, 1, &nodes);
}

/* `local_va`: where each emptying leaves the list's end, which nothing reads */
static void marked_things_destroy(uint32_t self, uint32_t local_va)
{
    MarkedThingLists *o = GUEST(MarkedThingLists, self);
    const uint32_t members = self + (uint32_t)offsetof(MarkedThingLists, members);
    o->vtable = MARKED_THINGS_CLASS;
    guest_thiscall(LISTENER_TAKE_OFF_VA, GUEST_U32(LISTENER_WORLD_VA) + MARKED_WORLD_LIST, 1, &self);
    const uint32_t all[2] = { o->members.next, members };
    guest_thiscall(MARKED_MEMBERS_DELETE_VA, members, 2, all);
    node_pool_list_destroy(self + (uint32_t)offsetof(MarkedThingLists, third), local_va);
    node_pool_list_destroy(self + (uint32_t)offsetof(MarkedThingLists, second), local_va);
    pooled_list_empty(members, local_va);
    pool_release(members + (uint32_t)offsetof(OwnPoolList, pool));
    guest_thiscall(LISTENER_BASE_END_VA, self, 0, NULL);
}

/* thiscall, plain ret; a word of locals and three saved registers; its caller, the deleting destructor
 * 0x0006DB80, reads no result. The members' destructors: objects_writes_decline. */
void lists_glue_marked_things_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    marked_things_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x00070CF0: take down an object that owns a list of members and one object more. When a byte says that it
 * is the current one, the global that names the current one is cleared. The list is emptied a second time,
 * as its destructor does. What the class is for is not known. */
#define CURRENT_70CF0_VA          0x0025FC6Cu
#define OWNING_LIST_ERASE_VA      0x000709E0u   /* thiscall on the list: (first, last) */
#define OWNING_LIST_RELEASE_VA    0x0002EB60u   /* thiscall on the list: (where the end goes, first, last) */
typedef struct {
    uint32_t   unknown_0x00;
    uint32_t   owned;            /* +0x04  deleted through its slot +0x24 */
    uint32_t   unknown_0x08;
    uint8_t    is_current;       /* +0x0C */
    uint8_t    unknown_0x0D[0x53];
    OwningList list;             /* +0x60 */
} MemberOwner;
_Static_assert(offsetof(MemberOwner, is_current) == 0x0C, "MemberOwner layout");
_Static_assert(offsetof(MemberOwner, list) == 0x60, "MemberOwner layout");

static void member_owner_destroy(uint32_t self, uint32_t local_va)
{
    static const uint32_t and_free = 1;
    const MemberOwner *o = GUEST(const MemberOwner, self);
    const uint32_t list_va = self + (uint32_t)offsetof(MemberOwner, list);
    if (o->is_current)
        GUEST_U32(CURRENT_70CF0_VA) = 0;
    const uint32_t all[2] = { o->list.next, list_va };
    guest_thiscall(OWNING_LIST_ERASE_VA, list_va, 2, all);
    if (o->owned)
        guest_thiscall(GUEST(const OwnedListenerClass, GUEST_U32(o->owned))->destroy, o->owned, 1, &and_free);
    const uint32_t rest[3] = { local_va, o->list.next, list_va };
    guest_thiscall(OWNING_LIST_RELEASE_VA, list_va, 3, rest);
}

/* thiscall, plain ret; a word of locals and two saved registers; the callers free the object and read no
 * result. The members' destructors: objects_writes_decline. */
void lists_glue_member_owner_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    member_owner_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}


/* ---- pools that grow by eight: the effects' own (0x00118A30's object, [0x002867E8]). Their elements are
 * chained through a link of their own; a block of eight comes from the level's heap, and its first element
 * (index 0) is the block's address, which is how the blocks are found again. */
#define EFFECT_POOL_MANAGER_VA 0x000DAAF0u   /* () -> the object that knows the level */
#define CURRENT_HEAP_PUSH_VA   0x000D8120u   /* registers: heap: context_push */
#define CURRENT_HEAP_POP_VA    0x000D8160u   /* (): context_pop */
enum { POOL_BLOCK_ELEMENTS = 8, POOL_BLOCK_ALIGNMENT = 16 };
typedef struct {
    uint32_t vtable;
    uint32_t live;               /* +0x04 */
    uint32_t free;               /* +0x08 */
    int32_t  made;               /* +0x0C  elements in all blocks */
    uint32_t free_count;         /* +0x10 */
    int32_t  most;               /* +0x14  no more blocks once this many are made; 0: no limit */
} GrowingPool;
_Static_assert(offsetof(GrowingPool, most) == 0x14, "GrowingPool layout");
typedef struct { uint32_t next; uint8_t index; } BlockLink;                 /* index: its place in its block */
typedef struct { uint32_t unknown_0x00, allocate, release; } LevelHeapVtable;                /* (bytes, alignment); (block) */
_Static_assert(offsetof(LevelHeapVtable, release) == 0x08, "LevelHeapVtable layout");

/* What a pool holds: the size of an element, where its link is, and how one is made. */
typedef struct { uint32_t bytes, link_at; void (*construct)(uint32_t element); } PoolElementKind;

static BlockLink *pool_link(uint32_t element, uint32_t link_at) { return GUEST(BlockLink, element + link_at); }

static const LevelHeapVtable *level_heap_vtable(uint32_t heap) { return GUEST(const LevelHeapVtable, GUEST_U32(heap)); }

static uint32_t pool_block_allocate(uint32_t bytes)
{
    const uint32_t manager = guest_thiscall(EFFECT_POOL_MANAGER_VA, 0, 0, NULL);
    const uint32_t args[2] = { bytes, POOL_BLOCK_ALIGNMENT };
    guest_thiscall(CURRENT_HEAP_PUSH_VA, level_heap_of(manager), 0, NULL);
    const uint32_t heap = level_heap_of(manager);
    const uint32_t block = guest_thiscall(level_heap_vtable(heap)->allocate, heap, 2, args);
    guest_thiscall(CURRENT_HEAP_POP_VA, 0, 0, NULL);
    return block;
}

/* Seven of the block's elements go on the free list; the last one is taken. */
static uint32_t pool_block_fill(GrowingPool *pool, const PoolElementKind *kind, uint32_t block)
{
    uint32_t element = block;
    for (uint8_t i = 0; i < POOL_BLOCK_ELEMENTS - 1; i++, element += kind->bytes) {
        kind->construct(element);
        BlockLink *link = pool_link(element, kind->link_at);
        link->index = i;
        link->next = pool->free;
        pool->free = element;
        pool->free_count++;
    }
    kind->construct(element);
    BlockLink *link = pool_link(element, kind->link_at);
    link->next = pool->live;
    link->index = POOL_BLOCK_ELEMENTS - 1;
    pool->made += POOL_BLOCK_ELEMENTS;
    pool->live = element;
    return element;
}

/* Take an element: a free one, or else the last of a new block; 0 at the limit or without memory. A free one
 * comes as it was left. */
static uint32_t pool_take_or_grow(GrowingPool *pool, const PoolElementKind *kind)
{
    const uint32_t element = pool->free;
    if (element) {
        BlockLink *link = pool_link(element, kind->link_at);
        pool->free = link->next;
        link->next = pool->live;
        pool->live = element;
        pool->free_count--;
        return element;
    }
    if (pool->most && pool->made >= pool->most)
        return 0;
    const uint32_t block = pool_block_allocate(POOL_BLOCK_ELEMENTS * kind->bytes);
    return block ? pool_block_fill(pool, kind, block) : 0;
}

/* 0x00116B80: take an effect group (vtable 0x002369D4). */
#define EFFECT_GROUP_MAKE_VA 0x0011B7A0u     /* thiscall (): its constructor */
typedef struct { uint8_t object[0x120]; BlockLink link; uint8_t unknown_0x128[8]; } PooledEffectGroup;
_Static_assert(sizeof(PooledEffectGroup) == 0x130, "PooledEffectGroup size");

static void effect_group_make(uint32_t element) { guest_thiscall(EFFECT_GROUP_MAKE_VA, element, 0, NULL); }

static uint32_t effect_group_take(GrowingPool *pool)
{
    static const PoolElementKind kind = { sizeof(PooledEffectGroup), offsetof(PooledEffectGroup, link), effect_group_make };
    return pool_take_or_grow(pool, &kind);
}

/* 0x00116E20, 0x00116F20: take a stream of particles, of those drawn as squares (vtable 0x00236740) and of
 * those drawn as solid models (0x00236724). */
#define PARTICLE_STREAM_MAKE_VA 0x0011EDC0u  /* thiscall (): the constructor both share */
#define QUAD_STREAM_VTABLE      0x00236740u
#define SOLID_STREAM_VTABLE     0x00236724u
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x004[0x12C];
    uint32_t source_number;      /* +0x130  which of the emitter's places comes next */
    uint8_t  unknown_0x134[0x0C];
    BlockLink link;               /* +0x140 */
    uint8_t  unknown_0x148[8];
} PooledStream;
_Static_assert(offsetof(PooledStream, source_number) == 0x130, "PooledStream layout");
_Static_assert(offsetof(PooledStream, link) == 0x140, "PooledStream layout");
_Static_assert(sizeof(PooledStream) == 0x150, "PooledStream size");

static void particle_stream_make(uint32_t element, uint32_t vtable)
{
    guest_thiscall(PARTICLE_STREAM_MAKE_VA, element, 0, NULL);
    GUEST(PooledStream, element)->vtable = vtable;
    GUEST(PooledStream, element)->source_number = 0;
}

static void quad_stream_make(uint32_t element) { particle_stream_make(element, QUAD_STREAM_VTABLE); }
static void solid_stream_make(uint32_t element) { particle_stream_make(element, SOLID_STREAM_VTABLE); }

static uint32_t quad_stream_take(GrowingPool *pool)
{
    static const PoolElementKind kind = { sizeof(PooledStream), offsetof(PooledStream, link), quad_stream_make };
    return pool_take_or_grow(pool, &kind);
}

static uint32_t solid_stream_take(GrowingPool *pool)
{
    static const PoolElementKind kind = { sizeof(PooledStream), offsetof(PooledStream, link), solid_stream_make };
    return pool_take_or_grow(pool, &kind);
}

/* All three: thiscall, plain ret; eax = the element or 0. Two saved registers, and a third while the first
 * seven are made (one word less here). A new block is an allocation and eight constructors:
 * objects_writes_decline. The original's test of each new element for address 0 is left out: the block is
 * not at 0. */
void lists_glue_effect_group_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = effect_group_take(GUEST(GrowingPool, g_ecx));
    g_esp = entry;
    guest_return(0);
}

void lists_glue_quad_stream_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = quad_stream_take(GUEST(GrowingPool, g_ecx));
    g_esp = entry;
    guest_return(0);
}

void lists_glue_solid_stream_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = solid_stream_take(GUEST(GrowingPool, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x00117810, 0x00117A00: empty a pool of emitters: destroy every one on its free list (when this runs all of
 * them are there), and give the blocks back to the level's heap. The live list's head is not touched (kept).
 * The first is for the longer emitters (link at +0x5C: vtable 0x00236EE8), the second for those with it at +0x44. */
#define EMITTER_END_VA 0x0011D2C0u           /* thiscall (): the destructor of all emitters */

/* Destroys the elements and chains the firsts of the blocks to one another, through the same links. */
static uint32_t pool_elements_destroy(const GrowingPool *pool, uint32_t link_at)
{
    uint32_t blocks = 0, last = 0, next;
    for (uint32_t element = pool->free; element; element = next) {
        BlockLink *link = pool_link(element, link_at);
        next = link->next;
        if (link->index == 0) {
            if (blocks)
                pool_link(last, link_at)->next = element;
            else
                blocks = element;
            last = element;
            link->next = 0;
        }
        guest_thiscall(EMITTER_END_VA, element, 0, NULL);
    }
    return blocks;
}

static void pool_blocks_release(uint32_t blocks, uint32_t link_at)
{
    const uint32_t manager = guest_thiscall(EFFECT_POOL_MANAGER_VA, 0, 0, NULL);
    uint32_t next;
    guest_thiscall(CURRENT_HEAP_PUSH_VA, level_heap_of(manager), 0, NULL);
    for (uint32_t block = blocks; block; block = next) {
        const uint32_t heap = level_heap_of(manager);
        next = pool_link(block, link_at)->next;
        guest_thiscall(level_heap_vtable(heap)->release, heap, 1, &block);
    }
    guest_thiscall(CURRENT_HEAP_POP_VA, 0, 0, NULL);
}

static void emitter_pool_empty(GrowingPool *pool, uint32_t link_at)
{
    pool_blocks_release(pool_elements_destroy(pool, link_at), link_at);
    pool->free = 0;
    pool->made = 0;
    pool->free_count = 0;
}

typedef struct { uint8_t emitter[0x5C]; BlockLink link; } PooledEmitter5C;
typedef struct { uint8_t emitter[0x44]; BlockLink link; } PooledEmitter44;

static void long_emitter_pool_empty(GrowingPool *pool) { emitter_pool_empty(pool, offsetof(PooledEmitter5C, link)); }
static void short_emitter_pool_empty(GrowingPool *pool) { emitter_pool_empty(pool, offsetof(PooledEmitter44, link)); }

/* Both: thiscall, plain ret, a local and four saved registers; no caller reads a result. The emitters'
 * destructors: objects_writes_decline. */
void lists_glue_long_emitter_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    long_emitter_pool_empty(GUEST(GrowingPool, g_ecx));
    g_esp = entry;
    guest_return(0);
}

void lists_glue_short_emitter_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    short_emitter_pool_empty(GUEST(GrowingPool, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x00117760, 0x001178A0, 0x00117950, 0x00117C10, 0x00117CC0: empty five more of the effect manager's pools:
 * every free element is destroyed, each in its class's own way, and the blocks go back to the level's heap. */
#define FIGURE_EMITTER_END_VA   0x0011A7D0u  /* thiscall (): the emitter with the vtable 0x00236970 */
#define BONE_EMITTER_END_VA     0x00120170u  /* thiscall (): the emitter that sits on a model's bones */
#define TURNED_STREAM_END_VA    0x00120520u  /* thiscall (): the stream with the vtable 0x00236E88 */
#define PUSHING_AT_END_VA       0x00120FA0u  /* thiscall (): what has the vtable 0x00236EB0 */
#define EFFECT_GROUP_END_VA     0x0011B900u  /* thiscall (): effect_group_destroy */
#define BONE_EMITTER_CONSTRUCT_VA 0x00120120u /* thiscall () */
typedef struct { uint8_t object[0x200]; PoolTail tail; } PooledFigureEmitter;
typedef struct { uint8_t object[0xC8]; PoolTail tail; } PooledBoneEmitter;
typedef struct { uint8_t object[0x150]; PoolTail tail; uint8_t unknown_0x158[8]; } PooledTurnedStream;
typedef struct { uint8_t object[0x14]; PoolTail tail; } PooledPushingAt;
_Static_assert(sizeof(PooledFigureEmitter) == 0x208 && sizeof(PooledBoneEmitter) == 0xD0, "pooled effect sizes");
_Static_assert(sizeof(PooledTurnedStream) == 0x160 && sizeof(PooledPushingAt) == 0x1C, "pooled effect sizes");

static void pooled_group_end(uint32_t element)          { guest_thiscall(EFFECT_GROUP_END_VA, element, 0, NULL); }
static void pooled_figure_emitter_end(uint32_t element) { guest_thiscall(FIGURE_EMITTER_END_VA, element, 0, NULL); }
static void pooled_bone_emitter_end(uint32_t element)   { guest_thiscall(BONE_EMITTER_END_VA, element, 0, NULL); }
static void pooled_turned_stream_end(uint32_t element)  { guest_thiscall(TURNED_STREAM_END_VA, element, 0, NULL); }
static void pooled_pushing_at_end(uint32_t element)     { guest_thiscall(PUSHING_AT_END_VA, element, 0, NULL); }
static void bone_emitter_make(uint32_t element)         { guest_thiscall(BONE_EMITTER_CONSTRUCT_VA, element, 0, NULL); }

static const PooledKind k_pooled_group          = { sizeof(PooledEffectGroup), offsetof(PooledEffectGroup, link), effect_group_make };
static const PooledKind k_pooled_figure_emitter = { sizeof(PooledFigureEmitter), offsetof(PooledFigureEmitter, tail), NULL };
static const PooledKind k_pooled_bone_emitter   = { sizeof(PooledBoneEmitter), offsetof(PooledBoneEmitter, tail), bone_emitter_make };
static const PooledKind k_pooled_turned_stream  = { sizeof(PooledTurnedStream), offsetof(PooledTurnedStream, tail), NULL };
static const PooledKind k_pooled_pushing_at     = { sizeof(PooledPushingAt), offsetof(PooledPushingAt, tail), NULL };

static void effect_group_pool_empty(uint32_t pool_va)
{
    block_pool_empty(GUEST(BlockPool, pool_va), &k_pooled_group, pooled_group_end);
}

static void figure_emitter_pool_empty(uint32_t pool_va)
{
    block_pool_empty(GUEST(BlockPool, pool_va), &k_pooled_figure_emitter, pooled_figure_emitter_end);
}

static void bone_emitter_pool_empty(uint32_t pool_va)
{
    block_pool_empty(GUEST(BlockPool, pool_va), &k_pooled_bone_emitter, pooled_bone_emitter_end);
}

static void turned_stream_pool_empty(uint32_t pool_va)
{
    block_pool_empty(GUEST(BlockPool, pool_va), &k_pooled_turned_stream, pooled_turned_stream_end);
}

static void pushing_at_pool_empty(uint32_t pool_va)
{
    block_pool_empty(GUEST(BlockPool, pool_va), &k_pooled_pushing_at, pooled_pushing_at_end);
}

/* All five: thiscall, plain ret, a local and four saved registers; the callers, destructors, read no result.
 * What the elements' destructors change has no bound here: lists_writes_decline. */
void lists_glue_effect_group_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    effect_group_pool_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_figure_emitter_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    figure_emitter_pool_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_bone_emitter_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    bone_emitter_pool_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_turned_stream_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    turned_stream_pool_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void lists_glue_pushing_at_pool_empty(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    pushing_at_pool_empty(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00116D40: take an emitter that sits on a model's bones from its pool. */
static uint32_t bone_emitter_pool_take(uint32_t pool_va) { return block_pool_take(GUEST(BlockPool, pool_va), &k_pooled_bone_emitter); }

/* thiscall, plain ret; eax = the emitter or 0; two saved registers, and a third while the first seven are made */
void lists_glue_bone_emitter_pool_take(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = bone_emitter_pool_take(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the constructor writes inside the element only (emitters_writes_bone_emitter_construct) */
int lists_writes_bone_emitter_pool_take(GuestRange *out, int max) { return block_pool_take_ranges(out, max, &k_pooled_bone_emitter); }

/* 0x00117330: a new stream of particles of a kind, taken from the manager's pool for it and started for an
 * emitter with the stream's definition; 0 when there is no such kind or its pool gives none. */
#define QUAD_STREAM_TAKE_VA    0x00116E20u   /* all three: thiscall on the pool () -> stream, or 0 */
#define SOLID_STREAM_TAKE_VA   0x00116F20u
#define TURNED_STREAM_TAKE_VA  0x00117020u
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t start; } PooledStreamClass;         /* +0x10  (emitter, definition) */
_Static_assert(offsetof(PooledStreamClass, start) == 0x10, "PooledStreamClass layout");

static uint32_t effect_stream_take(uint32_t kind)
{
    switch (kind) {
    case POOL_KEY_D: return guest_thiscall(QUAD_STREAM_TAKE_VA, GUEST_U32(MANAGER_GLOBAL_VA) + POOL_AT(6), 0, NULL);
    case POOL_KEY_E: return guest_thiscall(SOLID_STREAM_TAKE_VA, GUEST_U32(MANAGER_GLOBAL_VA) + POOL_AT(7), 0, NULL);
    case POOL_KEY_F: return guest_thiscall(TURNED_STREAM_TAKE_VA, GUEST_U32(MANAGER_GLOBAL_VA) + POOL_AT(8), 0, NULL);
    default:         return 0;
    }
}

static uint32_t effect_stream_of_kind(uint32_t kind, uint32_t emitter, uint32_t definition)
{
    const uint32_t stream = effect_stream_take(kind), args[2] = { emitter, definition };
    if (stream)
        guest_thiscall(GUEST(const PooledStreamClass, GUEST_U32(stream))->start, stream, 2, args);
    return stream;
}

/* ecx = the kind, edx = the emitter, (definition); ret 4; two saved registers; eax = the stream or 0. Starting
 * one hangs it in the scene and finds its model: lists_writes_decline. */
void lists_glue_effect_stream_of_kind(void)
{
    const uint32_t entry = g_esp, definition = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = effect_stream_of_kind(g_ecx, g_edx, definition);
    g_esp = entry;
    guest_return(4);
}

/* 0x001173B0: the same for what changes an effect's particles as they fly: taken from the pool for its kind and
 * given its definition. */
#define PUSHING_AT_TAKE_VA     0x00117100u   /* both: thiscall on the pool () -> object, or 0 */
#define PUSHING_TAKE_VA        0x001171C0u
#define EFFECT_DEFINITION_SET_VA 0x00121CB0u /* thiscall (definition) */

static uint32_t effect_pushing_take(uint32_t kind)
{
    switch (kind) {
    case POOL_KEY_A: return guest_thiscall(PUSHING_TAKE_VA, GUEST_U32(MANAGER_GLOBAL_VA) + POOL_AT(10), 0, NULL);
    case POOL_KEY_B: return guest_thiscall(PUSHING_TAKE_VA, GUEST_U32(MANAGER_GLOBAL_VA) + POOL_AT(11), 0, NULL);
    case POOL_KEY_C: return guest_thiscall(PUSHING_AT_TAKE_VA, GUEST_U32(MANAGER_GLOBAL_VA) + POOL_AT(9), 0, NULL);
    default:         return 0;
    }
}

static uint32_t effect_pushing_make(uint32_t kind, uint32_t definition)
{
    const uint32_t pushing = effect_pushing_take(kind);
    if (pushing)
        guest_thiscall(EFFECT_DEFINITION_SET_VA, pushing, 1, &definition);
    return pushing;
}

/* ecx = the kind, edx = the definition; plain ret; two saved registers; eax = the object or 0. A pool may take a
 * new block and construct eight: lists_writes_decline. */
void lists_glue_effect_pushing_make(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = effect_pushing_make(g_ecx, g_edx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00116270: make the effect manager's grid ([0x002867E8] +0x10) over the level: square cells of the size the
 * manager asks for, enough to cover the scene's bounding sphere seen from above, from its low corner.
 *   across = down = ceil(2 x radius / cell size),  corner = centre - radius */
#define EFFECT_GRID_CONSTRUCT_VA 0x0019F9E0u /* thiscall (places, columns, rows, cell size, corner *) */
#define EFFECT_GRID_DESTROY_VA   0x0019FB50u /* thiscall () */
#define EFFECT_GRID_ALLOC_VA     0x0006B6F0u /* cdecl (bytes) */
#define EFFECT_GRID_FREE_VA      0x0006B710u /* cdecl (block) */
#define GRID_CAMERA_GLOBAL_VA    0x00250E60u /* -> the shared camera (types/camera.h) */
enum { EFFECT_GRID_BYTES = 0x58 };
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x004[0x0C];
    uint32_t grid;               /* +0x010 */
    float    cell_size;          /* +0x014 */
    uint32_t grid_places;        /* +0x018 */
    uint8_t  unknown_0x01C[0x2A4];
    uint32_t resource_manager;   /* +0x2C0 */
    uint8_t  unknown_0x2C4[0x14];
    uint32_t unknown_0x2D8;      /* +0x2D8 */
} EffectManager;
typedef struct { uint8_t unknown_0x00[0xF0]; uint32_t scene; } GridCamera;                 /* +0xF0 */
typedef struct { uint8_t unknown_0x00[0x4C]; float centre[3], radius; } GridScene;         /* +0x4C */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t delete_self; } EffectManagerClass;   /* +0x24  (1) */
_Static_assert(offsetof(EffectManager, grid) == 0x10, "EffectManager layout");
_Static_assert(offsetof(EffectManager, resource_manager) == 0x2C0, "EffectManager layout");
_Static_assert(offsetof(EffectManager, unknown_0x2D8) == 0x2D8, "EffectManager layout");
_Static_assert(offsetof(GridScene, radius) == 0x58, "GridScene layout");

static uint32_t effect_grid_cells_across(const EffectManager *manager, const GridScene *scene)
{
    const double across = x87_div(x87_add(scene->radius, scene->radius), manager->cell_size);
    return (uint32_t)cell_line((float)across, CELL_CEIL_VA);
}

static void effect_grid_make(EffectManager *manager, uint32_t corner_va)
{
    const uint32_t bytes = EFFECT_GRID_BYTES;
    guest_thiscall(CURRENT_HEAP_PUSH_VA, level_heap_of(manager->resource_manager), 0, NULL);
    const GridScene *scene = GUEST(const GridScene, GUEST(const GridCamera, GUEST_U32(GRID_CAMERA_GLOBAL_VA))->scene);
    const uint32_t columns = effect_grid_cells_across(manager, scene);
    const uint32_t rows = effect_grid_cells_across(manager, scene);
    float *corner = GUEST(float, corner_va);
    corner[0] = (float)x87_sub(scene->centre[0], scene->radius);
    corner[1] = (float)x87_sub(scene->centre[1], scene->radius);
    const uint32_t grid = guest_thiscall(EFFECT_GRID_ALLOC_VA, 0, 1, &bytes);
    if (grid) {
        uint32_t args[5] = { manager->grid_places, columns, rows, 0, corner_va };
        memcpy(&args[3], &manager->cell_size, sizeof(float));
        guest_thiscall(EFFECT_GRID_CONSTRUCT_VA, grid, 5, args);
    }
    manager->grid = grid;
    guest_thiscall(CURRENT_HEAP_POP_VA, 0, 0, NULL);
}

/* thiscall, plain ret; the corner is a local under the return address, four saved registers below it; its one
 * caller (0x00122600) reads no result. Three allocations: lists_writes_decline. */
void lists_glue_effect_grid_make(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    effect_grid_make(GUEST(EffectManager, g_ecx), entry - 8u);
    g_esp = entry;
    guest_return(0);
}

/* 0x00116920: close the effect manager down: its grid freed, then itself deleted, on the level's heap. */
static EffectManager *effect_manager(void) { return GUEST(EffectManager, GUEST_U32(MANAGER_GLOBAL_VA)); }

static void effect_manager_close(void)
{
    static const uint32_t k_free_too = 1;
    guest_thiscall(CURRENT_HEAP_PUSH_VA, level_heap_of(effect_manager()->resource_manager), 0, NULL);
    if (effect_manager()->unknown_0x2D8)
        effect_manager()->unknown_0x2D8 = 0;
    const uint32_t grid = effect_manager()->grid;
    if (grid) {
        guest_thiscall(EFFECT_GRID_DESTROY_VA, grid, 0, NULL);
        guest_thiscall(EFFECT_GRID_FREE_VA, 0, 1, &grid);
        effect_manager()->grid = 0;
    }
    const uint32_t manager = GUEST_U32(MANAGER_GLOBAL_VA);
    guest_thiscall(GUEST(const EffectManagerClass, GUEST_U32(manager))->delete_self, manager, 1, &k_free_too);
    GUEST_U32(MANAGER_GLOBAL_VA) = 0;
}

/* no arguments; one saved register from the second step on; ends in a tail jump that makes the last heap current
 * again (plain ret); its caller reads no result. The manager's destructor: lists_writes_decline. */
void lists_glue_effect_manager_close(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    effect_manager_close();
    g_esp = entry;
    guest_thiscall(CURRENT_HEAP_POP_VA, 0, 0, NULL);
    guest_return(0);
}

/* 0x0011A540, 0x0011D170: fill an owner's chain (chain_release_all and chain_release_to_pool undo it) with
 * `count` nodes from a pool: the places an emitter sends its particles from, and an effect's parts. False when
 * the pool gives out first; the nodes taken so far stay on the chain. A count of 0 takes all there are (kept). */
#define EMITTER_PLACE_TAKE_VA 0x0011A420u    /* thiscall on the pool: () -> node, or 0 */
#define EFFECT_PART_TAKE_VA   0x0011CCE0u    /* the same */

static bool chain_fill(ChainOwner *owner, uint32_t pool, uint32_t count, uint32_t take_va, uint32_t next_at)
{
    owner->pool = pool;
    uint32_t node = guest_thiscall(take_va, pool, 0, NULL);
    if (!node)
        return false;
    owner->head = node;
    owner->current = node;
    while (--count) {
        node = guest_thiscall(take_va, owner->pool, 0, NULL);
        *chain_next(owner->current, next_at) = node;
        if (!node)
            return false;
        owner->current = node;
    }
    *chain_next(owner->current, next_at) = 0;
    return true;
}

static bool emitter_places_take(ChainOwner *owner, uint32_t pool, uint32_t count)
{
    return chain_fill(owner, pool, count, EMITTER_PLACE_TAKE_VA, offsetof(ChainNode, chain_next));
}

static bool effect_parts_take(ChainOwner *owner, uint32_t pool, uint32_t count)
{
    return chain_fill(owner, pool, count, EFFECT_PART_TAKE_VA, offsetof(ChainNode04, chain_next));
}

/* Both: thiscall (pool, count), ret 8; the callers read al or nothing. Two saved registers (one at the first
 * call). The pool may take a new block: objects_writes_decline. */
void lists_glue_emitter_places_take(void)
{
    const uint32_t entry = g_esp, pool = guest_arg(0), count = guest_arg(1);
    g_esp = entry - 8u;
    const bool filled = emitter_places_take(GUEST(ChainOwner, g_ecx), pool, count);
    g_eax = (g_eax & ~0xFFu) | (filled ? 1u : 0u);
    g_esp = entry;
    guest_return(8);
}

void lists_glue_effect_parts_take(void)
{
    const uint32_t entry = g_esp, pool = guest_arg(0), count = guest_arg(1);
    g_esp = entry - 8u;
    const bool filled = effect_parts_take(GUEST(ChainOwner, g_ecx), pool, count);
    g_eax = (g_eax & ~0xFFu) | (filled ? 1u : 0u);
    g_esp = entry;
    guest_return(8);
}

/* 0x00110960: start the first listed animation whose kind has the key (ListedObjects, above) at the time its
 * marks give for a name, or at its beginning when it has no such mark. */
#define MARK_TIME_VA           0x000CEEE0u   /* thiscall on the marks: (name, from) -> seconds or -1: scale_lookup */
#define LISTED_START_AT_VA     0x0011D6D0u   /* thiscall (seconds) */
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t data; } ListedAnimation;                /* +0xC0 */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t marks[2]; } ListedAnimationData;        /* +0x1C */
_Static_assert(offsetof(ListedAnimation, data) == 0xC0, "ListedAnimation layout");
_Static_assert(offsetof(ListedAnimationData, marks) == 0x1C, "ListedAnimationData layout");

static uint32_t listed_object_with_key(const ListedObjects *list, uint32_t key)
{
    for (int32_t i = 0; i < list->count; i++) {
        const uint32_t object = GUEST(const uint32_t, list->objects)[i];
        const uint32_t kind = GUEST(const ObjectKindRef, GUEST(const ListedObject, object)->kind_ref)->kind;
        if (GUEST(const ObjectKind, kind)->key == key)
            return object;
    }
    return 0;
}

/* `*slot`: the key; the start time is worked out in its place */
static void listed_animation_start_at_mark(const ListedObjects *list, uint32_t *slot, uint32_t name)
{
    const uint32_t object = listed_object_with_key(list, *slot);
    const uint32_t from_the_start[2] = { name, 0 };
    if (!object)
        return;
    guest_thiscall(MARK_TIME_VA, GUEST(const ListedAnimation, object)->data + (uint32_t)offsetof(ListedAnimationData, marks),
                   2, from_the_start);
    const double mark = guest_pop_st0();
    const float start = mark < 0.0 ? 0.0f : (float)mark;
    memcpy(slot, &start, sizeof start);
    guest_thiscall(LISTED_START_AT_VA, object, 1, slot);
}

/* thiscall (key, name), ret 8, three saved registers; its caller reads no result. Starting it tells its
 * listeners: objects_writes_decline. */
void lists_glue_listed_animation_start_at_mark(void)
{
    const uint32_t entry = g_esp, name = guest_arg(1);
    g_esp = entry - 12u;
    listed_animation_start_at_mark(GUEST(const ListedObjects, g_ecx), GUEST(uint32_t, entry + 4u), name);
    g_esp = entry;
    guest_return(8);
}


/* ---- the queue of a file reader: files being opened and pieces being read ----
 *
 * The object NamedPool and NodePoolOwner describe: one reader with two pools, the open files (+0x08 to
 * +0x13BF) and the reads (from +0x13C0). A thread of its own serves it, so every method takes its lock. */
#define READER_LOCK_VA      0x0019F210u      /* thiscall on a local: (critical section): enter */
#define READER_UNLOCK_VA    0x0019F230u      /* thiscall on that local: leave */
#define READER_WAKE_VA      0x000DA910u      /* thiscall on the event */
#define READER_FILE_ADD_VA  0x000DF0B0u      /* thiscall (name, who asked, a value of theirs) */
#define READER_READ_ADD_VA  0x000DF010u      /* thiscall, seven values */
#define READER_FILE_DROP_VA 0x000DED30u      /* thiscall (file number) */
#define READER_NOTHING_VA   0x00029B30u
#define READER_EVENT        0x08u
#define READER_LOCK         0x19ECu

static void reader_lock(uint32_t reader_va, uint32_t lock_va)
{
    const uint32_t section = reader_va + READER_LOCK;
    guest_thiscall(READER_LOCK_VA, lock_va, 1, &section);
}

/* A request put in one of the pools, if there is room; then the reader's thread is woken. */
static bool reader_request_add(uint32_t reader_va, uint32_t routine, unsigned nargs, const uint32_t *args, uint32_t lock_va)
{
    reader_lock(reader_va, lock_va);
    const bool added = guest_thiscall(routine, reader_va, nargs, args) != 0;
    if (added)
        guest_thiscall(READER_WAKE_VA, reader_va + READER_EVENT, 0, NULL);
    guest_thiscall(READER_UNLOCK_VA, lock_va, 0, NULL);
    return added;
}

/* 0x000DD4A0: ask for a file to be opened. Says whether there was room for one more. */
static bool reader_open_file(uint32_t reader_va, const uint32_t *args, uint32_t lock_va)
{
    return reader_request_add(reader_va, READER_FILE_ADD_VA, 3, args, lock_va);
}

/* 0x000DD540: ask for a piece of an open file. Says whether there was room for one more. */
static bool reader_read(uint32_t reader_va, const uint32_t *args, uint32_t lock_va)
{
    return reader_request_add(reader_va, READER_READ_ADD_VA, 7, args, lock_va);
}

/* 0x000DD500: a file is no longer wanted: it and what is still to be read of it are marked. Says whether it
 * was open. */
static bool reader_drop_file(uint32_t reader_va, uint32_t file, uint32_t lock_va)
{
    reader_lock(reader_va, lock_va);
    const bool found = guest_thiscall(READER_FILE_DROP_VA, reader_va, 1, &file) != 0;
    guest_thiscall(READER_UNLOCK_VA, lock_va, 0, NULL);
    return found;
}

/* These three: thiscall; the first local holds the lock; al. The lock and the event are the kernel's objects:
 * lists_writes_decline. This one: three arguments, ret 0xC, one saved register. */
void lists_glue_reader_open_file(void)
{
    const uint32_t entry = g_esp;
    const uint32_t args[3] = { guest_arg(0), guest_arg(1), guest_arg(2) };
    g_esp = entry - 8u;
    const bool added = reader_open_file(g_ecx, args, entry - 4u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (added ? 1u : 0u);
    guest_return(12);
}

/* seven arguments, ret 0x1C, one saved register */
void lists_glue_reader_read(void)
{
    const uint32_t entry = g_esp;
    uint32_t args[7];
    for (unsigned i = 0; i < 7; i++)
        args[i] = guest_arg(i);
    g_esp = entry - 8u;
    const bool added = reader_read(g_ecx, args, entry - 4u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (added ? 1u : 0u);
    guest_return(28);
}

/* one argument, ret 4, two saved registers */
void lists_glue_reader_drop_file(void)
{
    const uint32_t entry = g_esp, file = guest_arg(0);
    g_esp = entry - 12u;
    const bool found = reader_drop_file(g_ecx, file, entry - 4u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (found ? 1u : 0u);
    guest_return(4);
}

/* 0x000DEDF0: tell those who asked what the reader's thread has finished, and give the finished requests back
 * to their pools. Anything still to be done wakes the thread again. */
enum { READER_FILE_ASKED = 0, READER_FILE_FAILED = 1, READER_FILE_OPENED = 2, READER_FILE_OPEN = 3,
       READER_FILE_DROPPED = 4, READER_FILE_CLOSED = 5 };
enum { READER_READ_DONE = 2, READER_READ_FAILED = 3, READER_READ_DROPPED = 4 };
#define READER_NO_RESULT 0xFFFFFFFFu
typedef struct {
    uint32_t next_free;          /* +0x000  the class word while in use */
    uint32_t state;              /* +0x004  READER_FILE_... */
    char     name[0x104];        /* +0x008 */
    uint32_t user;               /* +0x10C  who asked: told through its first method; 0 once told */
    uint32_t user_value;         /* +0x110 */
    uint8_t  unknown_0x114[0x0C];
    uint32_t number;             /* +0x120 */
    uint32_t bytes;              /* +0x124  not certain: the second thing the user is told */
} ReaderFile;
_Static_assert(offsetof(ReaderFile, user) == 0x10C, "ReaderFile layout");
_Static_assert(offsetof(ReaderFile, number) == 0x120, "ReaderFile layout");
typedef struct {
    uint32_t state;              /* +0x00  READER_READ_...; the next free one while it is free */
    uint32_t file, value_0x08;   /* +0x04 */
    uint32_t unknown_0x0C[3];
    uint32_t result;             /* +0x18 */
    uint32_t user, user_value;   /* +0x1C */
} ReaderRead;
_Static_assert(offsetof(ReaderRead, result) == offsetof(PoolNode, cleared_0x18), "ReaderRead layout");
_Static_assert(offsetof(ReaderRead, user) == offsetof(PoolNode, value_5), "ReaderRead layout");
typedef struct { uint32_t tell; } ReaderUserVtable;                                        /* +0x00  four arguments */

static void reader_user_tell(uint32_t user, uint32_t first, uint32_t second, uint32_t third, uint32_t value)
{
    const uint32_t args[4] = { first, second, third, value };
    guest_thiscall(GUEST(const ReaderUserVtable, GUEST_U32(user))->tell, user, 4, args);
}

/* Take the finished request at `link_va` off its list; returns the link after it. The first word of a free
 * request names the next one. */
static uint32_t reader_request_free(uint32_t *in_use, uint32_t *free_one, uint32_t request_va, uint32_t *count, uint32_t link_va)
{
    IntrusiveLink *link = GUEST(IntrusiveLink, link_va);
    --*in_use;
    GUEST_U32(request_va) = *free_one;
    *free_one = request_va;
    const uint32_t before = link->prev, after = link->next;
    GUEST(IntrusiveLink, before)->next = after;
    GUEST(IntrusiveLink, after)->prev = before;
    link->next = 0;
    link->prev = 0;
    link->item = 0;
    --*count;
    return after;
}

/* Returns whether some file is still to be opened, or closed. */
static bool reader_files_report(uint32_t reader_va)
{
    NamedPool *files = GUEST(NamedPool, reader_va);
    const uint32_t head = reader_va + (uint32_t)offsetof(NamedPool, ring);
    bool more = false;

    for (uint32_t link = files->ring.first; link != head;) {
        const uint32_t file_va = GUEST(const IntrusiveLink, link)->item, name = file_va + (uint32_t)offsetof(ReaderFile, name);
        ReaderFile *file = GUEST(ReaderFile, file_va);
        const uint32_t state = file->state;
        if (state == READER_FILE_FAILED)
            reader_user_tell(file->user, name, READER_NO_RESULT, 0, file->user_value);
        if (state == READER_FILE_FAILED || state == READER_FILE_CLOSED) {
            link = reader_request_free(&files->used, &files->free_slot, file_va, &files->ring.count, link);
            continue;
        }
        if (state == READER_FILE_OPENED) {
            reader_user_tell(file->user, name, file->number, file->bytes, file->user_value);
            file->user = 0;
            file->state = READER_FILE_OPEN;
        } else if (state == READER_FILE_ASKED || state == READER_FILE_DROPPED) {
            more = true;
        }
        link = GUEST(const IntrusiveLink, link)->next;
    }
    return more;
}

/* The same for the reads. */
static bool reader_reads_report(uint32_t reader_va)
{
    NodePoolOwner *reads = GUEST(NodePoolOwner, reader_va);
    const uint32_t head = reader_va + (uint32_t)offsetof(NodePoolOwner, live);
    bool more = false;

    for (uint32_t link = reads->live.next; link != head;) {
        const uint32_t read_va = GUEST(const IntrusiveLink, link)->item;
        const ReaderRead *read = GUEST(const ReaderRead, read_va);
        const uint32_t state = read->state;
        if (state != READER_READ_DONE && state != READER_READ_FAILED && state != READER_READ_DROPPED) {
            link = GUEST(const IntrusiveLink, link)->next;
            more = true;
            continue;
        }
        if (state != READER_READ_DROPPED)
            reader_user_tell(read->user, read->file, read->value_0x08,
                             state == READER_READ_DONE ? read->result : READER_NO_RESULT, read->user_value);
        link = reader_request_free(GUEST(uint32_t, reader_va + (uint32_t)offsetof(NodePoolOwner, taken)), &reads->free_nodes,
                                   read_va, &reads->live.count, link);
    }
    return more;
}

static void reader_report(uint32_t reader_va, uint32_t lock_va)
{
    reader_lock(reader_va, lock_va);
    guest_thiscall(READER_NOTHING_VA, reader_va, 0, NULL);
    const bool files = reader_files_report(reader_va), reads = reader_reads_report(reader_va);
    if (files || reads)
        guest_thiscall(READER_WAKE_VA, reader_va + READER_EVENT, 0, NULL);
    guest_thiscall(READER_UNLOCK_VA, lock_va, 0, NULL);
}

/* thiscall, plain ret; two locals, the lock the upper one, and four saved registers; its caller reads no
 * result. Those who are told may do anything: lists_writes_decline. */
void lists_glue_reader_report(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x18u;
    reader_report(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}


/* 0x000FBD90: the part of the front end at a path from another: names with dots between them, each looked for among
 * the parts of the one before. A path that starts with | is from the outermost part, and each < then goes one
 * outwards. 0 when there is none. */
#define PART_PATH_COPY_VA    0x000D52A0u     /* registers: to, from; (bytes) */
#define PART_PATH_WORD_VA    0x000D53D0u     /* registers: the string, or 0 to go on; what divides it -> word or 0 */
#define PART_PATH_DOT_VA     0x00235100u     /* "." */
#define PART_NAME_HASH_VA    0x000D54A0u     /* registers: string, seed */
enum { PART_PATH_BYTES = 0x100 };
typedef struct { uint8_t unknown_0x00[8]; uint32_t parent; } PathPart;                                /* +0x08 */

static uint32_t part_parent(uint32_t part) { return GUEST(const PathPart, part)->parent; }

static uint32_t part_at_path(uint32_t part, uint32_t path_va, uint32_t buffer_va)
{
    static const uint32_t bytes = PART_PATH_BYTES;
    uint32_t text = buffer_va;

    guest_call(PART_PATH_COPY_VA, buffer_va, path_va, 1, &bytes);
    if (*GUEST(const char, text) == '|') {
        for (uint32_t parent = part_parent(part); parent; parent = part_parent(part))
            part = parent;
        text++;
    }
    for (; *GUEST(const char, text) == '<'; text++) {
        part = part_parent(part);
        if (!part)
            return 0;
    }
    for (uint32_t word = guest_call(PART_PATH_WORD_VA, text, PART_PATH_DOT_VA, 0, NULL); word;
         word = guest_call(PART_PATH_WORD_VA, 0, PART_PATH_DOT_VA, 0, NULL)) {
        part = list_44_find_2c_by_owner(part, guest_call(PART_NAME_HASH_VA, word, 0, 0, NULL));
        if (!part)
            return 0;
    }
    return part;
}

/* thiscall (path); ret 4; the buffer and one saved register. The C library keeps its place in the string:
 * lod_writes_decline. */
void lists_glue_part_at_path(void)
{
    const uint32_t entry = g_esp, path = guest_arg(0), buffer = entry - PART_PATH_BYTES;
    g_esp = buffer - 4u;
    g_eax = part_at_path(g_ecx, path, buffer);
    g_esp = entry;
    guest_return(4);
}
