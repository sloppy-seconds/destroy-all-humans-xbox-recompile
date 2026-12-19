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
