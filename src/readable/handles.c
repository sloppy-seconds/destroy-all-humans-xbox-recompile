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

/* ---- the same "all ready" question asked of everything a drawable uses ----
 * Each of the three routines below puts the value to a set of handle owners through
 * owner_set_ready_value (0x000E6020) and stops at the first that is not ready. They differ
 * in where the owners are found. */
#define OWNER_SET_READY_VALUE_VA 0x000E6020u

/* one owner's answer; *result is the whole result register the routine left */
static bool owner_ready(uint32_t owner, uint32_t value, uint32_t *result)
{
    *result = guest_thiscall(OWNER_SET_READY_VALUE_VA, owner, 1, &value);
    return (uint8_t)*result != 0;
}

/* Declare an owner's state word, once however often the owner is used. An entry with no
 * owner is left out: the original would fault on reaching it. */
static int owner_state_range(GuestRange *out, int max, int n, uint32_t owner)
{
    const uint32_t va = owner + (uint32_t)offsetof(HandleOwner, state);
    if (!owner)
        return n;
    for (int k = 0; k < n; k++)
        if (out[k].va == va)
            return n;
    return add_write_range(out, max, n, va, sizeof(uint32_t));
}

/* 0x000F0580: the owners are a list the object keeps, and the object has a state word of
 * its own that works like an owner's: the value asked for in the low 31 bits, the answer
 * in the top bit, and the owners are only asked when the value has changed. */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t owners;             /* +0x24  HandleOwner *[owner_count] */
    int32_t  owner_count;        /* +0x28 */
    uint8_t  unknown_0x2C[4];
    uint32_t state;              /* +0x30 */
} OwnerList;
_Static_assert(offsetof(OwnerList, owners) == 0x24, "OwnerList layout");
_Static_assert(offsetof(OwnerList, state) == 0x30, "OwnerList layout");

/* *changed: the value was replaced and the owners were asked */
static bool owner_list_set_ready_value(OwnerList *list, uint32_t value, bool *changed)
{
    uint32_t unused;

    *changed = (list->state & VALUE_MASK) != value;
    if (!*changed)
        return (list->state & READY_BIT) != 0;
    list->state = (list->state & READY_BIT) | (value & VALUE_MASK);
    for (int32_t i = 0; i < list->owner_count; i++)
        if (!owner_ready(GUEST(const uint32_t, list->owners)[i], value, &unused)) {
            list->state &= VALUE_MASK;
            return false;
        }
    list->state |= READY_BIT;
    return true;
}

/* thiscall, two arguments, the first unused; ret 8. After a change only al is the answer:
 * the rest of eax is the state word. */
void handles_glue_owner_list_set_ready_value(void)
{
    const OwnerList *list = GUEST(const OwnerList, g_ecx);
    bool changed;
    const bool ready = owner_list_set_ready_value(GUEST(OwnerList, g_ecx), guest_arg(1), &changed);
    g_eax = (changed ? list->state & ~0xFFu : 0u) | (ready ? 1u : 0u);
    guest_return(8);
}

int handles_writes_owner_list_set_ready_value(GuestRange *out, int max)
{
    const OwnerList *list = GUEST(const OwnerList, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(OwnerList, state), sizeof(uint32_t));
    if ((list->state & VALUE_MASK) == guest_arg(1))
        return n;
    for (int32_t i = 0; i < list->owner_count && n >= 0; i++)
        n = owner_state_range(out, max, n, GUEST(const uint32_t, list->owners)[i]);
    return n;
}

/* 0x000F0660 (a method of the vtable at 0x0023420C): the question above, for something that may
 * not have anything to draw yet (+0x38 is 0): then it is not ready, and nothing is asked. */
typedef struct {
    OwnerList list;
    uint8_t   unknown_0x34[4];
    uint32_t  content;           /* +0x38 */
} OptionalOwnerList;
_Static_assert(offsetof(OptionalOwnerList, content) == 0x38, "OptionalOwnerList layout");
#define OWNER_LIST_SET_READY_VA 0x000F0580u

static bool optional_owner_list_set_ready_value(uint32_t self, const uint32_t arguments[2])
{
    return GUEST(const OptionalOwnerList, self)->content != 0
        && (guest_thiscall(OWNER_LIST_SET_READY_VA, self, 2, arguments) & 0xFFu) != 0;
}

/* thiscall (unused, value); all of eax is the answer */
void handles_glue_optional_owner_list_set_ready_value(void)
{
    const uint32_t arguments[2] = { guest_arg(0), guest_arg(1) };
    g_eax = optional_owner_list_set_ready_value(g_ecx, arguments) ? 1u : 0u;
    guest_return(8);
}

int handles_writes_optional_owner_list_set_ready_value(GuestRange *out, int max)
{
    return GUEST(const OptionalOwnerList, g_ecx)->content ? handles_writes_owner_list_set_ready_value(out, max) : 0;
}

/* 0x000F0D10: the owners are those of the 0x8E-byte blocks in every part of a mesh: each
 * block names its owner by index into the table of the object the first argument points
 * to. No parts at all answers no; parts without blocks answer yes. The original keeps the
 * running byte offset of the part in the first argument's slot (kept). */
#pragma pack(push, 2)
typedef struct {
    uint8_t unknown_0x00[0x8C];
    int16_t owner_index;         /* +0x8C */
} MeshBlock;
#pragma pack(pop)
typedef struct {
    uint8_t  unknown_0x00[0x1A];
    int16_t  block_count;        /* +0x1A */
    uint32_t blocks;             /* +0x1C  MeshBlock[block_count] */
} MeshPart;
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t parts;              /* +0x24  MeshPart[part_count] */
    int32_t  part_count;         /* +0x28 */
} BlockMesh;
typedef struct { uint8_t unknown_0x00[0x84]; uint32_t owners; } MeshSkin;   /* +0x84  HandleOwner *[] */
_Static_assert(sizeof(MeshBlock) == 0x8E, "MeshBlock size");
_Static_assert(sizeof(MeshPart) == 0x20, "MeshPart size");
_Static_assert(offsetof(MeshPart, block_count) == 0x1A, "MeshPart layout");
_Static_assert(offsetof(BlockMesh, parts) == 0x24, "BlockMesh layout");
_Static_assert(offsetof(MeshSkin, owners) == 0x84, "MeshSkin layout");

/* *result is what the original has in the result register, its low byte aside */
static bool mesh_owners_ready(const BlockMesh *mesh, const uint32_t *skin_ref, uint32_t value,
                              uint32_t *part_offset, uint32_t *result)
{
    int32_t visited = 0;

    *result = 0;
    if (!mesh->parts)
        return false;
    const MeshSkin *skin = GUEST(const MeshSkin, *skin_ref);
    for (; visited < mesh->part_count; visited++) {
        const MeshPart *part = &GUEST(const MeshPart, mesh->parts)[visited];
        const MeshBlock *block = GUEST(const MeshBlock, part->blocks);
        *part_offset = (uint32_t)visited * (uint32_t)sizeof(MeshPart);
        for (int32_t b = 0; b < part->block_count; b++, block++)
            if (!owner_ready(GUEST(const uint32_t, skin->owners)[block->owner_index], value, result))
                return false;
        *part_offset += (uint32_t)sizeof(MeshPart);
    }
    *result = (uint32_t)visited;
    return true;
}

/* thiscall, (skin pointer by pointer, value); ret 8; reached through a vtable only, so all
 * of eax is kept */
void handles_glue_mesh_owners_ready(void)
{
    uint32_t result;
    const bool ready = mesh_owners_ready(GUEST(const BlockMesh, g_ecx), GUEST(const uint32_t, guest_arg(0)), guest_arg(1),
                                         GUEST(uint32_t, g_esp + 4u), &result);
    g_eax = (result & ~0xFFu) | (ready ? 1u : 0u);
    guest_return(8);
}

int handles_writes_mesh_owners_ready(GuestRange *out, int max)
{
    const BlockMesh *mesh = GUEST(const BlockMesh, g_ecx);
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
    if (!mesh->parts || mesh->part_count <= 0)
        return n;
    const uint32_t *owners = GUEST(const uint32_t, GUEST(const MeshSkin, GUEST_U32(guest_arg(0)))->owners);
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const MeshPart *part = &GUEST(const MeshPart, mesh->parts)[p];
        for (int32_t b = 0; b < part->block_count && n >= 0; b++)
            n = owner_state_range(out, max, n, owners[GUEST(const MeshBlock, part->blocks)[b].owner_index]);
    }
    return n;
}

/* 0x000E6E20: the same over 12-byte blocks, with the table of owners chosen first: the
 * caller's own table, else that of the model the caller names, else the object's. The
 * original keeps the chosen table in the first argument's slot (kept). */
typedef struct {
    uint8_t unknown_0x00[8];
    int16_t owner_index;         /* +0x08 */
    uint8_t unknown_0x0A[2];
} PatchBlock;
typedef struct {
    uint8_t  unknown_0x00[0x18];
    int16_t  block_count;        /* +0x18 */
    uint8_t  unknown_0x1A[2];
    uint32_t blocks;             /* +0x1C  PatchBlock[block_count] */
} PatchPart;
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t owners;             /* +0x3C  HandleOwner *[] */
    uint8_t  unknown_0x40[0x0C];
    uint32_t parts;              /* +0x4C  PatchPart[part_count] */
    int32_t  part_count;         /* +0x50 */
} PatchMesh;
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t owners; } OwnerModel;  /* +0x40 */
typedef struct { uint32_t model, owners; } OwnerSource;                      /* either may be 0 */
_Static_assert(sizeof(PatchBlock) == 0x0C, "PatchBlock size");
_Static_assert(sizeof(PatchPart) == 0x20, "PatchPart size");
_Static_assert(offsetof(PatchMesh, owners) == 0x3C, "PatchMesh layout");
_Static_assert(offsetof(PatchMesh, parts) == 0x4C, "PatchMesh layout");
_Static_assert(offsetof(OwnerModel, owners) == 0x40, "OwnerModel layout");

static uint32_t patch_owner_table(const PatchMesh *mesh, const OwnerSource *source)
{
    if (source->owners)
        return source->owners;
    return source->model ? GUEST(const OwnerModel, source->model)->owners : mesh->owners;
}

/* *result is what the original has in the result register, its low byte aside */
static bool patch_owners_ready(const PatchMesh *mesh, const OwnerSource *source, uint32_t value,
                               uint32_t *chosen_table, uint32_t *result)
{
    uint32_t parts = mesh->parts;

    *result = parts;
    if (!parts)
        return false;
    *chosen_table = patch_owner_table(mesh, source);
    const uint32_t *owners = GUEST(const uint32_t, *chosen_table);
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const PatchBlock *block = GUEST(const PatchBlock, GUEST(const PatchPart, parts)[p].blocks);
        for (int32_t b = 0; b < GUEST(const PatchPart, parts)[p].block_count; b++, block++) {
            if (!owner_ready(owners[block->owner_index], value, result))
                return false;
            parts = mesh->parts;         /* read again after each owner */
        }
    }
    *result = parts;
    return true;
}

/* thiscall, (source by pointer, value); ret 8; reached through a vtable only, so all of
 * eax is kept */
void handles_glue_patch_owners_ready(void)
{
    uint32_t result;
    const bool ready = patch_owners_ready(GUEST(const PatchMesh, g_ecx), GUEST(const OwnerSource, guest_arg(0)),
                                          guest_arg(1), GUEST(uint32_t, g_esp + 4u), &result);
    g_eax = (result & ~0xFFu) | (ready ? 1u : 0u);
    guest_return(8);
}

int handles_writes_patch_owners_ready(GuestRange *out, int max)
{
    const PatchMesh *mesh = GUEST(const PatchMesh, g_ecx);
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
    if (!mesh->parts || mesh->part_count <= 0)
        return n;
    const uint32_t *owners = GUEST(const uint32_t, patch_owner_table(mesh, GUEST(const OwnerSource, guest_arg(0))));
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const PatchPart *part = &GUEST(const PatchPart, mesh->parts)[p];
        for (int32_t b = 0; b < part->block_count && n >= 0; b++)
            n = owner_state_range(out, max, n, owners[GUEST(const PatchBlock, part->blocks)[b].owner_index]);
    }
    return n;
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

/* 0x000E5F30: make a render state a copy of another. Its four handles are shared, so each
 * gets one more use (0x000E6410) and is stored sign-extended; the copy's flags gain the
 * bit that marks it as one. Returns the copy. The fields' meanings are not known; what
 * follows the flags is the caller's to fill. The argument slot ends 0: the original
 * counts the handles down in it (kept). */
#define COPY48_VA         0x000D78B0u      /* (out, from) in registers */
#define STATE_HANDLES     4
#define STATE_FLAG_COPY   0x00200000u

typedef struct {
    uint32_t words_0x00[8];      /* +0x00 */
    uint32_t matrix[12];         /* +0x20  a 3x4 matrix */
    uint32_t words_0x50[7];      /* +0x50 */
    int32_t  handles[STATE_HANDLES];   /* +0x6C */
    uint32_t flags;              /* +0x7C */
} SharedState;
_Static_assert(offsetof(SharedState, words_0x50) == 0x50, "SharedState layout");
_Static_assert(offsetof(SharedState, handles) == 0x6C, "SharedState layout");
_Static_assert(offsetof(SharedState, flags) == 0x7C, "SharedState layout");

static uint32_t shared_state_copy(uint32_t to_va, uint32_t from_va)
{
    SharedState *to = GUEST(SharedState, to_va);
    const SharedState *from = GUEST(const SharedState, from_va);

    memcpy(to->words_0x00, from->words_0x00, sizeof to->words_0x00);
    memcpy(to->words_0x50, from->words_0x50, sizeof to->words_0x50);
    guest_call(COPY48_VA, to_va + (uint32_t)offsetof(SharedState, matrix),
               from_va + (uint32_t)offsetof(SharedState, matrix), 0, NULL);
    for (int i = 0; i < STATE_HANDLES; i++) {
        const uint32_t handle = (uint32_t)from->handles[i] & 0xFFFFu;
        to->handles[i] = (int16_t)guest_thiscall(HANDLE_ADD_USE_VA, handle, 0, NULL);
    }
    to->flags = from->flags | STATE_FLAG_COPY;
    return to_va;
}

/* thiscall, (from); ret 4; eax = the copy */
void handles_glue_shared_state_copy(void)
{
    const uint32_t to = g_ecx;
    g_eax = shared_state_copy(to, guest_arg(0));
    GUEST_U32(g_esp + 4u) = 0;
    guest_return(4);
}

/* the copy, the argument slot, and the use count of each handle there is */
int handles_writes_shared_state_copy(GuestRange *out, int max)
{
    const SharedState *from = GUEST(const SharedState, guest_arg(0));
    int n = add_write_range(out, max, 0, g_ecx, sizeof(SharedState));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    for (int i = 0; i < STATE_HANDLES; i++) {
        const int32_t handle = (int16_t)from->handles[i];
        if (handle >= 0)
            n = add_write_range(out, max, n, HANDLE_TABLE_VA + 20u * (uint32_t)(handle & ~0x4000), sizeof(uint32_t));
    }
    return n;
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

/* The parts of 0x000E5FF0's writes for a caller that does not know yet which handle it will set:
 * the use taken from the old one with the slot itself, and the use given to one of the new ones. */
int handles_replace_ranges(GuestRange *out, int max, uint32_t slot_at)
{
    const int n = handle_release_use_ranges(out, max, (int16_t)*GUEST(const uint16_t, slot_at));
    return n < 0 ? -1 : add_write_range(out, max, n, slot_at, sizeof(uint32_t));
}

int handles_add_use_ranges(GuestRange *out, int max, int n, int16_t handle)
{
    const uint32_t entry = (uint32_t)((int32_t)handle & ~0x4000);
    if (handle < 0)
        return n;
    return add_write_range(out, max, n, HANDLE_TABLE_VA + entry * (uint32_t)sizeof(HandleEntry), sizeof(uint32_t));
}

int handles_writes_handle_release_use(GuestRange *out, int max)
{
    return handle_release_use_ranges(out, max, (int16_t)(g_ecx & 0xFFFFu));
}

/* ---- a render state shared by count ---- */

#define STATE_RECORD_VTABLE      0x002347A0u
#define STATE_COPY_VTABLE        0x002347C0u
#define STATE_RECORD_BASE_VTABLE 0x002347B8u
#define STATE_ALLOCATE_VA        0x0006B6F0u /* (bytes) */
#define STATE_COPY_VA            0x000E5F30u /* thiscall (from) */
#define STATE_HANDLE_RELEASE_VA  0x000E6430u /* registers: handle */
int memory_alloc_16_object_writes(GuestRange *out, int max, int n, uint32_t size);  /* memory.c */
int memory_free_writes(GuestRange *out, int max, int n, uint32_t block);

typedef struct {
    uint32_t vtable;
    uint32_t state;              /* +0x04  OwnedState * */
    uint16_t uses;               /* +0x08 */
    uint16_t owned;              /* +0x0A  the state is this record's to free */
} StateRecord;
typedef struct {
    SharedState shared;
    uint32_t    unknown_0x80;
    uint32_t    unknown_0x84;    /* +0x84  copied with the rest */
    uint16_t    number;          /* +0x88  none yet: 0xFFFF */
    uint16_t    unknown_0x8A;
} OwnedState;
_Static_assert(offsetof(OwnedState, unknown_0x84) == 0x84, "OwnedState layout");
_Static_assert(sizeof(OwnedState) == 0x8C, "OwnedState size");

/* 0x000E5B70: construct the record of a render state of its own: a copy of another record's, with no
 * use yet. No memory leaves it without one. */
static void state_record_copy_construct(uint32_t record_va, uint32_t from_va)
{
    const uint32_t bytes = sizeof(OwnedState);
    StateRecord *record = GUEST(StateRecord, record_va);
    uint32_t state_va;

    record->uses = 0;
    record->owned = 1;
    record->vtable = STATE_RECORD_VTABLE;
    state_va = guest_thiscall(STATE_ALLOCATE_VA, 0, 1, &bytes);
    if (state_va) {
        const uint32_t from_state = GUEST(const StateRecord, from_va)->state;
        guest_thiscall(STATE_COPY_VA, state_va, 1, &from_state);
        GUEST(OwnedState, state_va)->number = 0xFFFFu;
        GUEST(OwnedState, state_va)->unknown_0x84 = GUEST(const OwnedState, from_state)->unknown_0x84;
    }
    record->state = state_va;
}

/* thiscall (from: a record); ret 4; the result is the record */
void handles_glue_state_record_copy_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, from = guest_arg(0);
    g_esp = entry - 12u;
    state_record_copy_construct(self, from);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* the record, the state allocated, and a use more of each of its handles */
int handles_writes_state_record_copy_construct(GuestRange *out, int max)
{
    const SharedState *from = GUEST(const SharedState, GUEST(const StateRecord, guest_arg(0))->state);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(StateRecord));
    n = memory_alloc_16_object_writes(out, max, n, sizeof(OwnedState));
    for (int i = 0; i < STATE_HANDLES && n >= 0; i++)
        n = handles_add_use_ranges(out, max, n, (int16_t)from->handles[i]);
    return n;
}

/* 0x000E60E0: destroy such a record: a use less of each of the state's handles, whose slot takes what
 * the release answers, and the state freed if it is the record's own. */
static void state_record_destroy(uint32_t record_va)
{
    StateRecord *record = GUEST(StateRecord, record_va);
    SharedState *state = GUEST(SharedState, record->state);

    record->vtable = STATE_COPY_VTABLE;
    for (int i = 0; i < STATE_HANDLES; i++)
        state->handles[i] = (int32_t)guest_thiscall(STATE_HANDLE_RELEASE_VA, (uint32_t)state->handles[i] & 0xFFFFu, 0, NULL);
    record->vtable = STATE_RECORD_BASE_VTABLE;
    if (record->owned) {
        const uint32_t owned = record->state;
        guest_thiscall(HANDLE_FREE_VA, 0, 1, &owned);
    }
}

/* thiscall; plain ret; its one caller (0x000E5BE0) uses no result */
void handles_glue_state_record_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    state_record_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* What giving up one use of each of the state's handles writes: as handle_release_use_ranges, but the
 * same handle may be there twice, and each last use pushes the next free number. -1 where that has
 * it: a last use that stops a stream or frees a buffer. */
static int state_handles_release_ranges(GuestRange *out, int max, int n, const SharedState *state)
{
    const uint32_t free_count = GUEST_U32(HANDLE_FREE_COUNT_VA);
    uint32_t pushed = 0;

    for (int i = 0; i < STATE_HANDLES; i++) {
        const int32_t handle = (int16_t)state->handles[i];
        const uint32_t entry = HANDLE_TABLE_VA + (uint32_t)(handle & ~0x4000) * (uint32_t)sizeof(HandleEntry);
        uint32_t before = 0;
        if (handle < 0)
            continue;
        for (int j = 0; j < i; j++)
            before += (int16_t)state->handles[j] >= 0
                && (((int16_t)state->handles[j] ^ handle) & ~0x4000) == 0;
        n = add_write_range(out, max, n, entry, sizeof(HandleEntry));
        if (GUEST_U32(entry) != before + 1u)
            continue;
        if (!((uint32_t)handle & HANDLE_ISSUED)) {
            if (GUEST_U32(entry + 8u) != 0)
                return -1;
            n = add_write_range(out, max, n, GUEST_U32(entry + 4u) + 0x14u, sizeof(uint16_t));
        }
        n = add_write_range(out, max, n, HANDLE_FREE_STACK_VA + (free_count + pushed++) * 2u, sizeof(uint16_t));
    }
    return pushed ? add_write_range(out, max, n, HANDLE_FREE_COUNT_VA, sizeof(uint32_t)) : n;
}

int handles_writes_state_record_destroy(GuestRange *out, int max)
{
    const StateRecord *record = GUEST(const StateRecord, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    n = add_write_range(out, max, n, record->state + (uint32_t)offsetof(SharedState, handles),
                        STATE_HANDLES * (uint32_t)sizeof(int32_t));
    n = state_handles_release_ranges(out, max, n, GUEST(const SharedState, record->state));
    return record->owned ? memory_free_writes(out, max, n, record->state) : n;
}

/* 0x000CE9A0: while the owner's entries still hold handles, put in place of each the object it stands for,
 * and give up the use of the handle (0x000E6430 answers with the object; a handle that is none, or one
 * issued elsewhere, gives 0). Done once: the byte at +0x4C says so. */
typedef struct { uint32_t unknown_0x00; uint32_t handle_or_object; } HeldEntry;                /* +0x04 */
typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t entries;            /* +0x44  HeldEntry[] */
    int32_t  count;              /* +0x48 */
    uint8_t  hold_handles;       /* +0x4C */
} HeldEntryOwner;
_Static_assert(offsetof(HeldEntryOwner, entries) == 0x44, "HeldEntryOwner layout");
_Static_assert(offsetof(HeldEntryOwner, hold_handles) == 0x4C, "HeldEntryOwner layout");

/* `passing`: what goes along above the 16 bits of a handle, which the release does not read */
static void held_entries_resolve(HeldEntryOwner *owner, uint32_t passing)
{
    if (!owner->hold_handles)
        return;
    for (int32_t i = 0; i < owner->count; i++) {
        HeldEntry *entry = &GUEST(HeldEntry, owner->entries)[i];
        const uint32_t handle = (passing & ~0xFFFFu) | (entry->handle_or_object & 0xFFFFu);
        entry->handle_or_object = guest_thiscall(HANDLE_SUB_USE_VA, handle, 0, NULL);
    }
    owner->hold_handles = 0;
}

/* thiscall; plain ret; three saved registers; no caller reads a result. The handle is put into the low half
 * of a register that held the owner's address; a release that frees something leaves another upper half
 * there for the next call, which is not reproduced. */
void handles_glue_held_entries_resolve(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    held_entries_resolve(GUEST(HeldEntryOwner, g_ecx), g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000F30C0 (vtable 0x00234C88, the class's second, whose part starts 0x1C into the object): the slot of the
 * animation store that goes by this skin's name is emptied. A skin without one is not looked for (kept: the
 * slot number is then -1). */
#define ANIMATION_STORE_VA   0x002745B4u
#define SKIN_SLOT_FIND_VA    0x000CE640u     /* thiscall (name): the slot, or -1 */
#define SKIN_SLOT_CLEAR_VA   0x000CE6C0u     /* thiscall (slot): skin_slot_clear, below */
typedef struct { uint32_t vtable, name; uint8_t unknown_0x08[0x14]; uint32_t second_vtable; } SkinOfTwoParts;
_Static_assert(offsetof(SkinOfTwoParts, second_vtable) - offsetof(SkinOfTwoParts, name) == 0x18, "SkinOfTwoParts layout");

static void skin_store_slot_clear(const SkinOfTwoParts *skin)
{
    const uint32_t name = skin->name;
    const uint32_t slot = guest_thiscall(SKIN_SLOT_FIND_VA, GUEST_U32(ANIMATION_STORE_VA), 1, &name);
    guest_thiscall(SKIN_SLOT_CLEAR_VA, GUEST_U32(ANIMATION_STORE_VA), 1, &slot);
}

/* thiscall on the second part, no arguments; plain ret. The result register holds leftovers. Checked with
 * DAH_READABLE=trace, as skin_slot_clear is. */
void handles_glue_skin_store_slot_clear(void)
{
    skin_store_slot_clear(GUEST(const SkinOfTwoParts, g_ecx - (uint32_t)offsetof(SkinOfTwoParts, second_vtable)));
    guest_return(0);
}

/* 0x000CE6C0 (from 0x000F08B0, 0x000F30B0 and 0x000F71A0): empty one of the animation store's slots, which
 * goes by a skin: no name, no rest pose, no table of clips. The clips still in the table have the handles
 * their tracks hold resolved first (0x000CE9A0). */
#define TRACK_RESOLVE_VA 0x000CE9A0u         /* thiscall () */
#define SKIN_SLOT_FREE   0xFFFFFFFFu
enum { SKIN_SLOTS = 256 };
typedef struct { uint32_t name, clip; } SkinClip;                                     /* SkinClipTracks * */
typedef struct { int32_t last; SkinClip clip[]; } SkinClipTable;
typedef struct {
    uint8_t  unknown_0x0000[0x2C04];
    uint32_t name[SKIN_SLOTS];       /* +0x2C04 */
    uint32_t rest_pose[SKIN_SLOTS];  /* +0x3004 */
    uint32_t clips[SKIN_SLOTS];      /* +0x3404  SkinClipTable *, or 0 */
} SkinSlots;
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t tracks;             /* +0x0C  (types/animation.h: AnimClip.texture_tracks)   HeldEntryOwner[] */
    int32_t  track_count;        /* +0x10 */
} SkinClipTracks;
_Static_assert(offsetof(SkinSlots, name) == 0x2C04, "SkinSlots layout");
_Static_assert(offsetof(SkinSlots, rest_pose) == 0x3004, "SkinSlots layout");
_Static_assert(offsetof(SkinSlots, clips) == 0x3404, "SkinSlots layout");
_Static_assert(sizeof(HeldEntryOwner) == 0x50, "HeldEntryOwner layout");
_Static_assert(offsetof(SkinClipTracks, track_count) == 0x10, "SkinClipTracks layout");

static void skin_clip_resolve(const SkinClipTracks *clip)
{
    for (int32_t i = 0; i < clip->track_count; i++)
        guest_thiscall(TRACK_RESOLVE_VA, clip->tracks + (uint32_t)i * (uint32_t)sizeof(HeldEntryOwner), 0, NULL);
}

static void skin_slot_clear(SkinSlots *slots, uint32_t index)
{
    slots->name[index] = SKIN_SLOT_FREE;
    slots->rest_pose[index] = 0;
    if (!slots->clips[index])
        return;
    for (int32_t i = 0; i <= GUEST(const SkinClipTable, slots->clips[index])->last; i++) {
        const SkinClip *entry = &GUEST(const SkinClipTable, slots->clips[index])->clip[i];
        if (entry->name)
            skin_clip_resolve(GUEST(const SkinClipTracks, entry->clip));
    }
    slots->clips[index] = 0;
}

/* thiscall (index); ret 4; a local and four saved registers; no caller reads a result. Checked with
 * DAH_READABLE=trace, as held_entries_resolve is. */
void handles_glue_skin_slot_clear(void)
{
    const uint32_t entry = g_esp, index = guest_arg(0);
    g_esp = entry - 0x14u;
    skin_slot_clear(GUEST(SkinSlots, g_ecx), index);
    g_esp = entry;
    guest_return(4);
}

/* Several handles may reach their last use in one call, and one that owns a buffer or a stream gives it
 * back: checked with DAH_READABLE=trace. */
int handles_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x000E5B50 (slot +0x04 of the vtable 0x002347A0): a copy of a render state's record, with a state of
 * its own: a new record made from this one, or 0 with no memory. */
#define RECORD_COPY_CONSTRUCT_VA 0x000E5B70u /* thiscall (from: a record) */
#define RECORD_DESTROY_VA        0x000E60E0u /* thiscall () */
int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);  /* memory.c */
int memory_free_two_writes(GuestRange *out, int max, int n, uint32_t first, uint32_t second);

static uint32_t state_record_clone(uint32_t record_va)
{
    const uint32_t bytes = sizeof(StateRecord);
    const uint32_t copy = guest_thiscall(STATE_ALLOCATE_VA, 0, 1, &bytes);
    return copy ? guest_thiscall(RECORD_COPY_CONSTRUCT_VA, copy, 1, &record_va) : 0;
}

/* thiscall; plain ret; one saved register; the result is the new record */
void handles_glue_state_record_clone(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = state_record_clone(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the new record and its state, and a use more of each of the state's handles */
int handles_writes_state_record_clone(GuestRange *out, int max)
{
    static const uint32_t bytes[2] = { sizeof(StateRecord), sizeof(OwnedState) };
    const SharedState *state = GUEST(const SharedState, GUEST(const StateRecord, g_ecx)->state);
    uint32_t made[2];
    int n = memory_alloc_run_writes(out, max, 0, bytes, 2, made);
    for (int i = 0; i < STATE_HANDLES && n >= 0; i++)
        n = handles_add_use_ranges(out, max, n, (int16_t)state->handles[i]);
    return n;
}

/* 0x000E5BE0: the deleting destructor of such records: destroy it (0x000E60E0), then free it if asked.
 * Returns the record. */
static uint32_t state_record_delete(uint32_t record_va, uint32_t flags)
{
    guest_thiscall(RECORD_DESTROY_VA, record_va, 0, NULL);
    if (flags & 1u)
        guest_thiscall(HANDLE_FREE_VA, 0, 1, &record_va);
    return record_va;
}

/* thiscall (flags: a byte); ret 4; one saved register */
void handles_glue_state_record_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = state_record_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* As handles_writes_state_record_destroy, with the record's own free after the state's. */
int handles_writes_state_record_delete(GuestRange *out, int max)
{
    const StateRecord *record = GUEST(const StateRecord, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    n = add_write_range(out, max, n, record->state + (uint32_t)offsetof(SharedState, handles),
                        STATE_HANDLES * (uint32_t)sizeof(int32_t));
    n = state_handles_release_ranges(out, max, n, GUEST(const SharedState, record->state));
    if (n < 0)
        return -1;
    return memory_free_two_writes(out, max, n, record->owned ? record->state : 0, guest_arg(0) & 1u ? g_ecx : 0);
}

/* 0x000E65D0: the texture a handle names is about to be drawn: one whose data is not in memory is asked for,
 * with the handle's entry waiting for it, at an importance. Reserved handles name none. */
#define TEXTURE_DATA_ASK_VA        0x0019FDA0u   /* thiscall on the resource handle: (who waits) */
#define TEXTURE_DATA_IMPORTANCE_VA 0x0019FE30u   /* thiscall on the resource handle: (importance) */

/* An entry from the word before it, a class word: as such it is told when the data has come. The entries are
 * 20 bytes apart: that word is the last one of the entry before. */
typedef struct { uint32_t vtable, use_count, object, owner, data; } WaitingEntry;     /* data: the ResourceHandle */
_Static_assert(sizeof(WaitingEntry) == sizeof(HandleEntry), "WaitingEntry layout");
_Static_assert(offsetof(WaitingEntry, data) == 0x10, "WaitingEntry layout");
#define WAITING_ENTRIES_VA         (HANDLE_TABLE_VA - (uint32_t)offsetof(WaitingEntry, use_count))

static void texture_data_ask(int16_t handle, uint32_t importance)
{
    if (handle_is_reserved(handle) || handle_object(handle)->field_0x1C)
        return;
    const uint32_t waiter = WAITING_ENTRIES_VA + (uint32_t)handle * (uint32_t)sizeof(WaitingEntry);
    const WaitingEntry *entry = GUEST(const WaitingEntry, waiter);
    guest_thiscall(TEXTURE_DATA_ASK_VA, entry->data, 1, &waiter);
    guest_thiscall(TEXTURE_DATA_IMPORTANCE_VA, entry->data, 1, &importance);
}

/* registers: cx = the handle, edx = the importance; plain ret; two saved registers; the four callers read no
 * result. The asking queues reads and may tell the entry: handles_writes_decline. */
void handles_glue_texture_data_ask(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    texture_data_ask((int16_t)g_ecx, g_edx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E64F0: make the header the graphics library wants for a texture whose data is loaded: a cube's, or a
 * flat one's by its size. Returns the header; a failed allocation is not tested for (kept). */
#define TEXTURE_FORMATS_VA      0x00251A48u  /* D3DFORMAT[], by the texture's own format number */
#define TEXTURE_HEADER_VA       0x001EB3E5u  /* XGSetTextureHeader, nine arguments */
#define CUBE_TEXTURE_HEADER_VA  0x001EB40Fu  /* the same for a cube, eight arguments */
#define TEXTURE_REGISTER_VA     0x001DD4C0u  /* (header, data): D3DResource_Register */
#define TEXTURE_ALLOCATE_VA     0x0006B6F0u  /* (bytes) */
typedef struct {
    uint32_t format;             /* +0x00  its place in the table */
    uint32_t levels;             /* +0x04  mipmaps */
    uint32_t width, height;      /* +0x08 */
    uint32_t kind;               /* +0x10  as HandleObject */
    uint8_t  unknown_0x14[8];
    uint32_t data;               /* +0x1C */
    uint8_t  is_cube;            /* +0x20 */
} TextureSource;
_Static_assert(offsetof(TextureSource, kind) == offsetof(HandleObject, kind), "TextureSource layout");
_Static_assert(offsetof(TextureSource, data) == offsetof(HandleObject, field_0x1C), "TextureSource layout");
_Static_assert(offsetof(TextureSource, is_cube) == 0x20, "TextureSource layout");
typedef struct { uint32_t common, data, lock, format, size; } TextureHeader;

/* The linear formats, whose last argument (the pitch) is 0; the others are handed 1, which means nothing. */
static bool texture_format_is_linear(uint32_t format)
{
    return format == 0x12 || format == 0x1D || format == 0x10 || format == 0x11 || format == 0x13 || format == 0x20;
}

static uint32_t texture_header_make(const TextureSource *texture)
{
    const uint32_t format = GUEST(const uint32_t, TEXTURE_FORMATS_VA)[texture->format], bytes = (uint32_t)sizeof(TextureHeader);
    const uint32_t header = guest_thiscall(TEXTURE_ALLOCATE_VA, 0, 1, &bytes);

    memset(GUEST(TextureHeader, header), 0, sizeof(TextureHeader));
    if (texture->is_cube) {
        const uint32_t args[8] = { texture->width, texture->levels, 0, format, 0, header, 0, 1 };
        guest_thiscall(CUBE_TEXTURE_HEADER_VA, 0, 8, args);
    } else {
        const uint32_t args[9] = { texture->width, texture->height, texture->levels, 0, format, 0, header, 0,
                                   texture_format_is_linear(format) ? 0u : 1u };
        guest_thiscall(TEXTURE_HEADER_VA, 0, 9, args);
    }
    const uint32_t args[2] = { header, texture->data };
    guest_thiscall(TEXTURE_REGISTER_VA, 0, 2, args);
    return header;
}

/* thiscall, plain ret; three saved registers; eax = the header */
void handles_glue_texture_header_make(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = texture_header_make(GUEST(const TextureSource, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* the header, a new block */
int handles_writes_texture_header_make(GuestRange *out, int max)
{
    const uint32_t bytes = (uint32_t)sizeof(TextureHeader);
    uint32_t made;
    return memory_alloc_run_writes(out, max, 0, &bytes, 1, &made);
}


/* ---- textures: made as their data arrive, and asked for by the things that draw ---- */

#define TEXTURE_MAKE_VA            0x000E64F0u   /* thiscall on the texture () -> what Direct3D draws with */
#define HANDLE_RESOURCE_SYSTEM_VA  0x000DAAF0u   /* () -> the resource manager */
#define TEXTURE_DATA_TYPE          0x3BE99284u   /* type CRC; the word is not known */

/* 0x000E6770 (the only slot of the vtable 0x002347D4): a texture's data have come: note where they are and make
 * the texture. The waiter that is told is a handle's entry itself, seen from the word before it, which has
 * the vtable (the last word of the entry before). */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t name, data; } HandleTexture;       /* +0x18, +0x1C */
typedef struct {
    uint32_t vtable, use_count;
    uint32_t texture;            /* +0x08  HandleTexture * (HandleEntry.object) */
    uint32_t made;               /* +0x0C  (HandleEntry.owner) */
} TextureWaiter;
_Static_assert(offsetof(HandleTexture, data) == offsetof(HandleObject, field_0x1C), "HandleTexture layout");
_Static_assert(offsetof(TextureWaiter, made) == 0x0C, "TextureWaiter layout");

static void texture_data_ready(TextureWaiter *waiter, uint32_t data)
{
    GUEST(HandleTexture, waiter->texture)->data = data;
    waiter->made = guest_thiscall(TEXTURE_MAKE_VA, waiter->texture, 0, NULL);
}

/* thiscall (data); ret 4; one saved register; whoever tells a waiter reads no result (resource_touch). Direct3D
 * writes the new texture: handles_writes_decline. */
void handles_glue_texture_data_ready(void)
{
    const uint32_t entry = g_esp, data = guest_arg(0);
    g_esp = entry - 4u;
    texture_data_ready(GUEST(TextureWaiter, g_ecx), data);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E6790: a handle for a texture: the next free entry of the handle table. When the texture's data are in
 * memory it is made at once; otherwise the entry keeps the resource handle to ask for them with. Returns the
 * index, or -1 when no entry is free. */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t find;               /* +0x10  (name, type) -> the data, or 0 */
    uint32_t unknown_0x14;
    uint32_t find_handle;        /* +0x18  (name, type) */
} TextureDataFinder;
_Static_assert(offsetof(TextureDataFinder, find_handle) == 0x18, "TextureDataFinder layout");

static uint32_t texture_data_find(const HandleTexture *texture, bool handle, uint32_t *manager)
{
    const uint32_t wanted[2] = { texture->name, TEXTURE_DATA_TYPE };
    *manager = guest_call(HANDLE_RESOURCE_SYSTEM_VA, 0, 0, 0, NULL);
    const TextureDataFinder *finder = GUEST(const TextureDataFinder, GUEST_U32(*manager));
    return guest_thiscall(handle ? finder->find_handle : finder->find, *manager, 2, wanted);
}

/* *last: what the last routine called answered */
static int16_t texture_handle_alloc(uint32_t texture_va, uint32_t *last)
{
    uint32_t *free_count = GUEST(uint32_t, HANDLE_FREE_COUNT_VA), manager;
    HandleTexture *texture = GUEST(HandleTexture, texture_va);

    *last = 0;
    if (!*free_count)
        return -1;
    const uint32_t left = *free_count - 1u;
    const int16_t index = GUEST(const int16_t, HANDLE_FREE_STACK_VA)[left];
    HandleEntry *e = &GUEST(HandleEntry, HANDLE_TABLE_VA)[index];
    *free_count = left;
    e->object = texture_va;
    texture->data = texture_data_find(texture, false, &manager);
    if (texture->data) {
        *last = e->owner = guest_thiscall(TEXTURE_MAKE_VA, texture_va, 0, NULL);
        e->field_0x0C = 0;
    } else {
        *last = e->field_0x0C = texture_data_find(texture, true, &manager);
    }
    e->use_count = 0;
    return index;
}

/* registers (texture in ecx); plain ret; three saved registers. The answer is in ax, over the last result.
 * handles_writes_decline, as above. */
void handles_glue_texture_handle_alloc(void)
{
    const uint32_t entry = g_esp;
    uint32_t last;
    g_esp = entry - 12u;
    const int16_t index = texture_handle_alloc(g_ecx, &last);
    g_esp = entry;
    g_eax = (last & 0xFFFF0000u) | (uint16_t)index;
    guest_return(0);
}

/* The next four have the textures of what they are about read from the disc, the sooner the higher the number
 * given: 0x000E65D0 asks for one handle's, if it is not there yet. */
#define HANDLE_ASK_VA              0x000E65D0u   /* registers: handle, priority */
#define RESOURCE_ASK_DATA_VA       0x0019FDA0u   /* thiscall on a resource handle (waiter) -> its data, or 0 */
#define RESOURCE_SET_PRIORITY_VA   0x0019FE30u   /* thiscall on a resource handle (priority) */

/* 0x000E6A90: the four of an owner. */
static void owner_textures_ask(uint32_t owner_va, uint32_t priority)
{
    const HandleOwner *owner = GUEST(const HandleOwner, owner_va);

    for (int i = 0; i < OWNER_HANDLES; i++)
        guest_call(HANDLE_ASK_VA, (uint16_t)owner->handle[i][0], priority, 0, NULL);
}

/* thiscall (priority); ret 4; three saved registers; its caller (0x00104331) reads no result. What is told
 * that its data are in memory may write anything: handles_writes_decline, as for the next three. */
void handles_glue_owner_textures_ask(void)
{
    const uint32_t entry = g_esp, priority = guest_arg(0);
    g_esp = entry - 12u;
    owner_textures_ask(g_ecx, priority);
    g_esp = entry;
    guest_return(4);
}

/* 0x000F0600 (slot +0x2C, after 0x000F0580, of the vtable 0x002341AC): those of every owner in a list, one step less
 * urgent. The original keeps the lower number in the argument's slot, when the list is not empty (kept). */
static void owner_list_textures_ask(const OwnerList *list, uint32_t *priority_slot)
{
    if (list->owner_count > 0)
        *priority_slot -= 1u;
    for (int32_t i = 0; i < list->owner_count; i++)
        owner_textures_ask(GUEST(const uint32_t, list->owners)[i], *priority_slot);
}

/* thiscall (unused, priority); ret 8; four saved registers; no result of its own */
void handles_glue_owner_list_textures_ask(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    owner_list_textures_ask(GUEST(const OwnerList, g_ecx), GUEST(uint32_t, entry + 8u));
    g_esp = entry;
    guest_return(8);
}

/* A mesh asks for its own vertices first: *data is where they are, or 0 until they come. The part of the object
 * at +0x1C is what is told then. */
enum { MESH_AS_WAITER = 0x1C };

static void mesh_data_ask(uint32_t mesh_va, const uint32_t *resource_handle, uint32_t *data, uint32_t priority)
{
    const uint32_t waiter = mesh_va + MESH_AS_WAITER;

    *data = guest_thiscall(RESOURCE_ASK_DATA_VA, *resource_handle, 1, &waiter);
    guest_thiscall(RESOURCE_SET_PRIORITY_VA, *resource_handle, 1, &priority);
}

/* 0x000E6ED0 (slot +0x2C of the vtable 0x00234854): a patch mesh's own data, then, when they are there, the textures
 * of all its blocks, one step less urgent. The table of owners is chosen as patch_owners_ready does, and is
 * kept in the first argument's slot too (kept). */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t handle, parts; } PatchMeshData;    /* +0x48, +0x4C */
_Static_assert(offsetof(PatchMeshData, parts) == offsetof(PatchMesh, parts), "PatchMeshData layout");

static void patch_textures_ask(uint32_t mesh_va, uint32_t *source_slot, uint32_t priority)
{
    const PatchMesh *mesh = GUEST(const PatchMesh, mesh_va);
    PatchMeshData *data = GUEST(PatchMeshData, mesh_va);

    mesh_data_ask(mesh_va, &data->handle, &data->parts, priority);
    if (!mesh->parts)
        return;
    *source_slot = patch_owner_table(mesh, GUEST(const OwnerSource, *source_slot));
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const PatchBlock *block = GUEST(const PatchBlock, GUEST(const PatchPart, mesh->parts)[p].blocks);
        for (int32_t b = 0; b < GUEST(const PatchPart, mesh->parts)[p].block_count; b++, block++)
            owner_textures_ask(GUEST(const uint32_t, *source_slot)[block->owner_index], priority - 1u);
    }
}

/* thiscall (source by pointer, priority); ret 8; three locals and four saved registers; no result of its own */
void handles_glue_patch_textures_ask(void)
{
    const uint32_t entry = g_esp, priority = guest_arg(1);
    g_esp = entry - 0x1Cu;
    patch_textures_ask(g_ecx, GUEST(uint32_t, entry + 4u), priority);
    g_esp = entry;
    guest_return(8);
}

/* 0x000F0DD0 (slot +0x2C of the vtable 0x00234220): the same for a skinned mesh. The original keeps the byte offset of
 * the part in the first argument's slot, once there is a part (kept). */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t handle, parts; } BlockMeshData;    /* +0x20, +0x24 */
_Static_assert(offsetof(BlockMeshData, parts) == offsetof(BlockMesh, parts), "BlockMeshData layout");

static void mesh_textures_ask(uint32_t mesh_va, uint32_t *skin_ref_slot, uint32_t priority)
{
    const BlockMesh *mesh = GUEST(const BlockMesh, mesh_va);
    BlockMeshData *data = GUEST(BlockMeshData, mesh_va);

    mesh_data_ask(mesh_va, &data->handle, &data->parts, priority);
    if (!mesh->parts)
        return;
    const MeshSkin *skin = GUEST(const MeshSkin, GUEST_U32(*skin_ref_slot));
    if (mesh->part_count > 0)
        *skin_ref_slot = 0;
    for (int32_t p = 0; p < mesh->part_count; p++) {
        const MeshPart *part = &GUEST(const MeshPart, mesh->parts)[p];
        const MeshBlock *block = GUEST(const MeshBlock, part->blocks);
        for (int32_t b = 0; b < part->block_count; b++, block++)
            owner_textures_ask(GUEST(const uint32_t, skin->owners)[block->owner_index], priority - 1u);
        *skin_ref_slot += (uint32_t)sizeof(MeshPart);
    }
}

/* thiscall (skin pointer by pointer, priority); ret 8; four locals and four saved registers; no result of its own */
void handles_glue_mesh_textures_ask(void)
{
    const uint32_t entry = g_esp, priority = guest_arg(1);
    g_esp = entry - 0x20u;
    mesh_textures_ask(g_ecx, GUEST(uint32_t, entry + 4u), priority);
    g_esp = entry;
    guest_return(8);
}

/* ---- models let go: their names leave the table of what has arrived (*0x00250EC4) and the animation store ---- */

#define MODEL_NAMES_VA         0x00250EC4u   /* -> the table */
#define MODEL_NAME_REMOVE_VA   0x000E3200u   /* thiscall on the table (name) */
#define NO_SKIN_SLOT           0xFFFFFFFFu
typedef struct { uint32_t vtable, name; } NamedModel;                                     /* +0x04 */

static void model_name_remove(const NamedModel *model)
{
    const uint32_t name = model->name;
    guest_thiscall(MODEL_NAME_REMOVE_VA, GUEST_U32(MODEL_NAMES_VA), 1, &name);
}

/* The slot is looked for twice (kept). */
static void model_store_slot_clear(const NamedModel *model)
{
    const uint32_t name = model->name;
    if (guest_thiscall(SKIN_SLOT_FIND_VA, GUEST_U32(ANIMATION_STORE_VA), 1, &name) == NO_SKIN_SLOT)
        return;
    const uint32_t name_again = model->name;
    const uint32_t slot = guest_thiscall(SKIN_SLOT_FIND_VA, GUEST_U32(ANIMATION_STORE_VA), 1, &name_again);
    guest_thiscall(SKIN_SLOT_CLEAR_VA, GUEST_U32(ANIMATION_STORE_VA), 1, &slot);
}

/* 0x000F08B0 (slot +0x08 of the vtable 0x00234C8C: before it is deleted; also called by 0x000F0C80) */
static void skinned_model_forget(const NamedModel *model)
{
    model_store_slot_clear(model);
    model_name_remove(model);
}

/* 0x000F7180 (the same slot of the vtable 0x00234CBC): the other way round */
static void boned_model_forget(const NamedModel *model)
{
    model_name_remove(model);
    model_store_slot_clear(model);
}

/* both: thiscall, no arguments; plain ret; one saved register; no caller reads a result. Checked with
 * DAH_READABLE=trace, as skin_slot_clear is. */
void handles_glue_skinned_model_forget(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    skinned_model_forget(GUEST(const NamedModel, g_ecx));
    g_esp = entry;
    guest_return(0);
}

void handles_glue_boned_model_forget(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    boned_model_forget(GUEST(const NamedModel, g_ecx));
    g_esp = entry;
    guest_return(0);
}
