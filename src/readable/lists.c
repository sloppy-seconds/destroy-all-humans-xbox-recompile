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
