/*
 * Handles: the handle table and the eight-slot table.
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
#include "types/records.h"
#include "types/handles.h"


/* 0x000E65A0: is the handle's object in use (a nonzero +0x1C)? The handle
 * is the 16-bit cx (handle table: types/globals.h). */
static bool handle_in_use(int16_t h) { return handle_object(h)->field_0x1C != 0; }

void handles_glue_handle_in_use(void)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    if (handle_is_reserved(h))
        g_eax = (g_eax & ~0xFFu) | 1u;   /* answers 1 at once, in al only */
    else
        g_eax = handle_in_use(h);
    guest_return(0);
}

/* 0x000E6020: set the owner's four handles' "all ready" state. The state word
 * holds a 31-bit value and a ready bit on top. When the value is already the one
 * asked for, the answer is the ready bit. Otherwise the value is replaced, and the
 * ready bit is set if every one of the four handles is ready (reserved, or its
 * object in use) and cleared at the first that is not. Answers the new ready bit
 * (kept: after a change, only the low byte of the original's result is defined). */
#define READY_BIT   0x80000000u
#define VALUE_MASK  0x7FFFFFFFu
#define OWNER_HANDLES 4

typedef struct {
    uint8_t  unknown_0x00[0x6C];
    int16_t  handle[OWNER_HANDLES][2];   /* +0x6C: a handle in the low half of each dword */
    uint8_t  unknown_0x7C[0x80 - 0x7C];
    uint32_t state;                      /* +0x80 */
} HandleOwner;
_Static_assert(offsetof(HandleOwner, handle) == 0x6C, "HandleOwner layout");
_Static_assert(offsetof(HandleOwner, state) == 0x80, "HandleOwner layout");

static bool handle_ready(int16_t h) { return handle_is_reserved(h) || handle_in_use(h); }

/* *changed: the value was replaced (the stored state is returned in *state) */
static bool owner_set_ready_value(HandleOwner *o, uint32_t value, bool *changed, uint32_t *state)
{
    if ((o->state & VALUE_MASK) == value) {
        *changed = false;
        return (o->state & READY_BIT) != 0;
    }
    *changed = true;
    o->state = (o->state & READY_BIT) | (value & VALUE_MASK);
    for (int i = 0; i < OWNER_HANDLES; i++)
        if (!handle_ready(o->handle[i][0])) {
            o->state &= VALUE_MASK;
            *state = o->state;
            return false;
        }
    o->state |= READY_BIT;
    *state = o->state;
    return true;
}

void handles_glue_owner_set_ready_value(void)
{
    bool changed;
    uint32_t state = 0;
    bool ready = owner_set_ready_value(GUEST(HandleOwner, g_ecx), guest_arg(0), &changed, &state);
    if (changed)
        g_eax = (state & ~0xFFu) | (ready ? 1u : 0u);    /* al only; the rest is the state word */
    else
        g_eax = ready ? 1u : 0u;
    guest_return(4);
}

int handles_writes_owner_set_ready_value(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(HandleOwner, state), sizeof(uint32_t));
}


/* 0x000E6410: count one more use of the handle in cx (bit 14 ignored); a
 * negative handle does nothing. */
static void handle_add_use(int16_t h)
{
    if (h >= 0)
        GUEST(HandleEntry, HANDLE_TABLE_VA)[(int32_t)h & ~0x4000].use_count++;
}

void handles_glue_handle_add_use(void)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    handle_add_use(h);
    g_eax = (g_eax & 0xFFFF0000u) | (g_ecx & 0xFFFFu);   /* ax = the handle */
    if (h >= 0)
        g_edx = (uint32_t)((int32_t)h & ~0x4000) * 5u;   /* residue */
    guest_return(0);
}

int handles_writes_handle_add_use(GuestRange *out, int max)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    if (h < 0)
        return 0;
    return add_write_range(out, max, 0, HANDLE_TABLE_VA + 20u * (uint32_t)((int32_t)h & ~0x4000), 4);
}

/* 0x0009B7A0: through the handle at +0x10 (when set): the handle's object
 * passes the value to its child (+0x1C), at +0x2C. Returns the object, or 0
 * without a handle. */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t value; } HandleChild;          /* +0x2C */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t child; } HandleOwnerObj;       /* +0x1C */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t handle; } HasHandle10;         /* +0x10: -> object */
_Static_assert(offsetof(HandleChild, value) == 0x2C, "HandleChild layout");
_Static_assert(offsetof(HandleOwnerObj, child) == 0x1C, "HandleOwnerObj layout");
_Static_assert(offsetof(HasHandle10, handle) == 0x10, "HasHandle10 layout");

static uint32_t handle_10_set_2c(const HasHandle10 *o, uint32_t value)
{
    uint32_t obj;
    if (!o->handle)
        return 0;
    obj = GUEST_U32(o->handle);
    GUEST(HandleChild, GUEST(const HandleOwnerObj, obj)->child)->value = value;
    return obj;
}

void handles_glue_handle_10_set_2c(void)
{
    const HasHandle10 *o = GUEST(HasHandle10, g_ecx);
    uint32_t value = guest_arg(0);
    g_eax = handle_10_set_2c(o, value);
    if (o->handle) {                     /* residue: the child and the value */
        g_ecx = GUEST(const HandleOwnerObj, g_eax)->child;
        g_edx = value;
    }
    guest_return(4);
}

int handles_writes_handle_10_set_2c(GuestRange *out, int max)
{
    uint32_t h = GUEST_U32(g_ecx + 0x10u);
    if (!h)
        return 0;
    return add_write_range(out, max, 0, GUEST_U32(GUEST_U32(h) + 0x1Cu) + 0x2Cu, 4);
}

/* 0x000E6380: out := the position of a handle's object, or zeros for a
 * negative handle. Returns the object (0 for none). */
typedef struct {
    uint32_t unknown_0x00[2];
    uint32_t x, y;               /* +0x08, +0x0C  floats, as bits */
    uint32_t unknown_0x10[3];
    uint32_t z;                  /* +0x1C */
} HandlePositioned;
_Static_assert(offsetof(HandlePositioned, z) == 0x1C, "HandlePositioned layout");

static uint32_t handle_position(int16_t h, uint32_t *out)
{
    const HandlePositioned *p;
    uint32_t obj;
    if (h < 0) {
        out[0] = out[1] = out[2] = 0;
        return 0;
    }
    obj = GUEST(const HandleEntry, HANDLE_TABLE_VA)[h].object;
    p = GUEST(const HandlePositioned, obj);
    out[0] = p->x;
    out[1] = p->y;
    out[2] = p->z;
    return obj;
}

void handles_glue_handle_position(void)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    g_eax = handle_position(h, GUEST(uint32_t, g_edx));
    guest_return(0);
}

int handles_writes_edx_12(GuestRange *out, int max) { return add_write_range(out, max, 0, g_edx, 12); }

/* 0x000D09B0: the slot a handle names, in the table of eight 20-byte slots
 * at 0x002789B0: valid when its valid bit (19) is set, the slot is live and
 * the slot holds this very handle. Returns the slot or 0. */
#define SLOT_TABLE_2789B0 0x002789B0u
enum { SLOT_HANDLE_VALID = 0x80000, SLOT_HANDLE_INDEX = 7 };

typedef struct { uint32_t unknown_0x00; uint32_t live; uint32_t handle; uint32_t unknown_0x0C[2]; } HandleSlot;
_Static_assert(sizeof(HandleSlot) == 20, "HandleSlot size");

static uint32_t slot_2789b0_from_handle(uint32_t h)
{
    uint32_t slot = SLOT_TABLE_2789B0 + (h & SLOT_HANDLE_INDEX) * (uint32_t)sizeof(HandleSlot);
    const HandleSlot *s = GUEST(const HandleSlot, slot);
    if ((h & SLOT_HANDLE_VALID) && s->live && s->handle == h)
        return slot;
    return 0;
}

void handles_glue_slot_2789b0_from_handle(void)
{
    uint32_t h = g_ecx;
    g_eax = slot_2789b0_from_handle(h);
    if (h & SLOT_HANDLE_VALID)           /* residue */
        g_edx = GUEST(const HandleSlot, SLOT_TABLE_2789B0)[h & SLOT_HANDLE_INDEX].live;
    guest_return(0);
}

/* 0x000E63C0: issue a handle for an owner: pop an entry index off the free
 * stack, give the entry to the owner, and clear the rest of it. Returns
 * whether one was free; *index = its index. */
static bool handle_alloc(uint32_t owner, int32_t *index)
{
    uint32_t *free_count = GUEST(uint32_t, HANDLE_FREE_COUNT_VA);
    HandleEntry *e;
    if (!*free_count)
        return false;
    --*free_count;
    *index = GUEST(const int16_t, HANDLE_FREE_STACK_VA)[*free_count];
    e = &GUEST(HandleEntry, HANDLE_TABLE_VA)[*index];
    e->owner = owner;
    e->object = 0;
    e->use_count = 0;
    e->field_0x0C = 0;
    return true;
}

void handles_glue_handle_alloc(void)
{
    int32_t idx;
    if (handle_alloc(g_ecx, &idx)) {
        g_edx = HANDLE_TABLE_VA - 4u + 20u * (uint32_t)idx;  /* residue: the entry, less 4 */
        g_eax = (uint32_t)idx | HANDLE_ISSUED;
    } else {
        g_eax = 0xFFFFu;
    }
    guest_return(0);
}

int handles_writes_handle_alloc(GuestRange *out, int max)
{
    uint32_t n = GUEST_U32(HANDLE_FREE_COUNT_VA);
    int k = add_write_range(out, max, 0, HANDLE_FREE_COUNT_VA, 4);
    if (n) {
        int32_t idx = *GUEST(int16_t, HANDLE_FREE_STACK_VA + 2u * (n - 1u));
        k = add_write_range(out, max, k, HANDLE_TABLE_VA + 20u * (uint32_t)idx, 16);
    }
    return k;
}

/* 0x000D0960: claim a free slot of the eight at 0x002789B0 (batch 19) and
 * issue its handle: the valid bit, a 16-bit generation from the counter at
 * 0x0024B8A0 (which goes up), and the index. Returns the slot's address, or
 * 0 when all are taken; *index = the index (8 when none). */
#define SLOT_GENERATION_VA 0x0024B8A0u

static uint32_t slot_2789b0_free(void)
{
    const HandleSlot *slots = GUEST(const HandleSlot, SLOT_TABLE_2789B0);
    uint32_t i = 0;
    while (i < 8 && slots[i].live != 0)
        i++;
    return i;
}

static uint32_t slot_2789b0_claim(uint32_t *handle, uint32_t *index)
{
    uint32_t *generation = GUEST(uint32_t, SLOT_GENERATION_VA), g;
    *index = slot_2789b0_free();
    if (*index >= 8)
        return 0;
    g = (*generation)++;
    *handle = (((g & 0xFFFFu) | (SLOT_HANDLE_VALID >> 3)) << 3) | *index;
    return SLOT_TABLE_2789B0 + *index * (uint32_t)sizeof(HandleSlot);
}

void handles_glue_slot_2789b0_claim(void)
{
    uint32_t index;
    g_eax = slot_2789b0_claim(GUEST(uint32_t, g_ecx), &index);
    g_edx = index;                       /* residue */
    guest_return(0);
}

int handles_writes_slot_2789b0_claim(GuestRange *out, int max)
{
    int n;
    if (slot_2789b0_free() >= 8)
        return 0;
    n = add_write_range(out, max, 0, g_ecx, 4);
    return add_write_range(out, max, n, SLOT_GENERATION_VA, 4);
}

/* 0x000E6340: the two words (+0x08, +0x0C) of the object a handle names, written to two
 * outputs. A negative handle (kept: only the sign is tested, not the issued bit) names
 * nothing: both outputs are zeroed. Returns whether the handle named an object. */
typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint32_t first;             /* +0x08 */
    uint32_t second;            /* +0x0C */
} HandleSpan;
_Static_assert(offsetof(HandleSpan, first) == 0x08, "HandleSpan layout");
_Static_assert(offsetof(HandleSpan, second) == 0x0C, "HandleSpan layout");

static bool handle_object_span(int16_t h, uint32_t *first, uint32_t *second)
{
    if (h < 0) {
        *first = 0;
        *second = 0;
        return false;
    }
    const HandleSpan *span = GUEST(const HandleSpan, GUEST(const HandleEntry, HANDLE_TABLE_VA)[h].object);
    *first = span->first;
    *second = span->second;
    return true;
}

/* 16-bit handle in cx, first output (guest address) in edx, second output as the one
 * argument; ret 4. eax: the second word, or the second output's address for a negative handle. */
void handles_glue_handle_object_span(void)
{
    uint32_t second_va = guest_arg(0);
    bool named = handle_object_span((int16_t)(g_ecx & 0xFFFFu), GUEST(uint32_t, g_edx), GUEST(uint32_t, second_va));
    g_eax = named ? *GUEST(uint32_t, second_va) : second_va;
    guest_return(4);
}

int handles_writes_handle_object_span(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_edx, sizeof(uint32_t));
    return add_write_range(out, max, n, guest_arg(0), sizeof(uint32_t));
}

/* 0x000E6430 releases one use of a handle and 0x000E6410 adds one use; both
 * stay lifted (the release path of an issued handle reaches the allocator and
 * the stream stop). */
#define HANDLE_SUB_USE_VA 0x000E6430u
#define HANDLE_ADD_USE_VA 0x000E6410u

/* 0x000E5FF0 points one of the owner's
 * handle slots (the pair array at +0x6C) at a new handle: release one use of
 * the previous one, add one use of the new one, and store it sign-extended
 * (kept). Returns the stored value. */
static uint32_t handle_owner_set_handle(uint32_t self, uint32_t slot,
                                        uint32_t next)
{
    const uint32_t slot_at = self + slot * 4u + 0x6Cu;
    const uint32_t previous = *GUEST(const uint16_t, slot_at);
    const uint32_t stored = (uint32_t)(int32_t)(int16_t)next;
    guest_call_raw(HANDLE_SUB_USE_VA, previous, 0u, 0u, NULL);
    guest_call_raw(HANDLE_ADD_USE_VA, next, 0u, 0u, NULL);
    *GUEST(uint32_t, slot_at) = stored;
    return stored;
}

/* thiscall, two stack arguments; ret 8. */
void handles_glue_handle_owner_set_handle(void)
{
    const uint32_t entry = g_esp;
    const uint32_t self = g_ecx;
    const uint32_t slot = guest_arg(0), next = guest_arg(1);
    g_esp = entry - 0x10u;
    g_eax = handle_owner_set_handle(self, slot, next);
    g_esp = entry;
    guest_return(8);
}

/* The release path is modelled from the table state by handle_release_use_ranges
 * (defined below, shared with 0x000E6430); the add and the slot store are
 * declared here. */
static int handle_release_use_ranges(GuestRange *out, int max, int32_t s);

int handles_writes_handle_owner_set_handle(GuestRange *out, int max)
{
    const uint32_t slot_at = g_ecx + guest_arg(0) * 4u + 0x6Cu;
    const uint32_t next = guest_arg(1);
    const int32_t previous = (int16_t)*GUEST(const uint16_t, slot_at);
    int n = handle_release_use_ranges(out, max, previous);
    if (n < 0)
        return -1;
    if ((int16_t)next >= 0) {
        const uint32_t add_at =
            HANDLE_TABLE_VA + (uint32_t)((int16_t)next & ~0x4000) * 20u;
        n = add_write_range(out, max, n, add_at, 4u);
    }
    return add_write_range(out, max, n, slot_at, 4u);
}

/* 0x000E6430 releases one use of the handle in the low half of cx. An issued
 * handle (bit 14 set) indexes the table with that bit masked out; its last
 * release pushes the free stack and zeroes the entry's object and owner
 * words. An unissued handle's last release also runs the teardown: the owner
 * buffer is given back (0x0006B710) or the stream stopped (0x0019FDF0) when
 * there is one, the object's +0x14 marker is set to -1 and its word zeroed.
 * Answers the object for an unissued handle, zero otherwise (kept). */
#define HANDLE_FREE_VA 0x0006B710u
#define STREAM_STOP_VA 0x0019FDF0u

static uint32_t handle_release_use(uint32_t id)
{
    const int32_t s = (int16_t)(id & 0xFFFFu);
    uint32_t idx, entry_at, object_at, owner_at, extra_at, object, free_at;
    uint32_t *count, *object_p, *owner_p, *extra_p;
    if (s < 0)
        return 0u;
    idx = ((uint32_t)s & HANDLE_ISSUED) ? ((uint32_t)s & ~0x4000u) : (uint32_t)s;
    entry_at = HANDLE_TABLE_VA + idx * 20u;
    object_at = entry_at + 4u;
    owner_at = entry_at + 8u;
    extra_at = entry_at + 0x0Cu;
    count = GUEST(uint32_t, entry_at);
    object_p = GUEST(uint32_t, object_at);
    owner_p = GUEST(uint32_t, owner_at);
    extra_p = GUEST(uint32_t, extra_at);
    object = *object_p;
    *count = *count - 1u;
    if (*count != 0u)
        return ((uint32_t)s & HANDLE_ISSUED) ? 0u : object;
    free_at = HANDLE_FREE_STACK_VA + *GUEST(const uint32_t, HANDLE_FREE_COUNT_VA) * 2u;
    *GUEST(uint16_t, free_at) = (uint16_t)idx;
    *GUEST(uint32_t, HANDLE_FREE_COUNT_VA) =
        *GUEST(uint32_t, HANDLE_FREE_COUNT_VA) + 1u;
    if ((uint32_t)s & HANDLE_ISSUED) {
        *object_p = 0u;
        *owner_p = 0u;
        return 0u;
    }
    if (*owner_p != 0u) {
        if (*extra_p != 0u) {
            guest_call_raw(STREAM_STOP_VA, *extra_p, 0u, 0u, NULL);
            *extra_p = 0u;
        } else {
            const uint32_t owner = *owner_p;
            guest_call_raw(HANDLE_FREE_VA, 0u, 0u, 1u, &owner);
            *owner_p = 0u;
        }
    }
    {
        const uint32_t marker_at = object + 0x14u;
        *GUEST(uint16_t, marker_at) = 0xFFFFu;
    }
    *object_p = 0u;
    return object;
}

void handles_glue_handle_release_use(void)
{
    g_eax = handle_release_use(g_ecx);
    guest_return(0);
}

/* The release write set, shared with 0x000E5FF0: the counter word always; on
 * the last use the free-stack push and the zeroed words; the unissued-owner
 * teardown (allocator free or stream stop) is declined. */
static int handle_release_use_ranges(GuestRange *out, int max, int32_t s)
{
    int n = 0;
    uint32_t idx, entry_at, object_at, owner_at;
    if (s < 0)
        return 0;
    idx = ((uint32_t)s & HANDLE_ISSUED) ? ((uint32_t)s & ~0x4000u) : (uint32_t)s;
    entry_at = HANDLE_TABLE_VA + idx * 20u;
    object_at = entry_at + 4u;
    owner_at = entry_at + 8u;
    n = add_write_range(out, max, n, entry_at, 4u);
    if (GUEST_U32(entry_at) == 1u) {
        const uint32_t free_count = GUEST_U32(HANDLE_FREE_COUNT_VA);
        n = add_write_range(out, max, n, HANDLE_FREE_COUNT_VA, 4u);
        n = add_write_range(out, max, n, HANDLE_FREE_STACK_VA + free_count * 2u, 2u);
        if ((uint32_t)s & HANDLE_ISSUED) {
            n = add_write_range(out, max, n, object_at, 8u);   /* +4 and +8 */
        } else {
            if (GUEST_U32(owner_at) != 0u)
                return -1;   /* allocator free or stream stop */
            n = add_write_range(out, max, n, GUEST_U32(object_at) + 0x14u, 2u);
            n = add_write_range(out, max, n, object_at, 4u);
        }
    }
    return n;
}

int handles_writes_handle_release_use(GuestRange *out, int max)
{
    return handle_release_use_ranges(out, max, (int16_t)(g_ecx & 0xFFFFu));
}
