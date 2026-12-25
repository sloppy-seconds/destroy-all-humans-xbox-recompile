/*
 * Small methods on game objects: accessors, constructors, flag updates.
 * Struct layouts below are partial -- only the fields these routines touch,
 * named for what they do here; unknown neighbours are padding. Names are ours.
 */
#include "readable.h"
#include "types/globals.h"
#include "types/nodes.h"
#include "types/heap.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------------------------------------------------------- a stack of
 * "current" values, ten deep (ContextStack, types/globals.h). */

/* 0x000D8110: the current value. */
static uint32_t context_current(void) { return context_stack()->current; }

void objects_glue_context_current(void) { g_eax = context_current(); guest_return(0); }

/* 0x000D8120: push `value` (ecx). When the stack is full the value replaces
 * nothing but still becomes current. Returns (eax) the owner object. */
static uint32_t context_push(uint32_t value)
{
    ContextStack *s = GUEST(ContextStack, context_owner());
    if (s->top < 9) {
        s->top++;
        s->entries[s->top] = value;
    }
    s->current = value;
    return context_owner();
}

/* 0x000D8160: pop; current becomes the new top, or 0 when the stack empties.
 * Popping an empty stack does nothing. Returns (eax) the owner object. */
static uint32_t context_pop(void)
{
    ContextStack *s = GUEST(ContextStack, context_owner());
    if (s->top >= 0) {
        s->top--;
        s->current = (s->top < 0) ? 0 : s->entries[s->top];
    }
    return context_owner();
}

void objects_glue_context_push(void) { g_eax = context_push(g_ecx); guest_return(0); }
void objects_glue_context_pop(void)  { g_eax = context_pop(); guest_return(0); }

int objects_writes_context(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = context_owner() + 0xD0; out[0].len = 0x30;
    return 1;
}

/* ---------------------------------------------------------------- globals */

/* 0x00089840 / 0x00132020 / 0x00132050: values reached through globals;
 * what they are is not yet known. */
#define GLOBAL_249AE4_VA 0x00249AE4u

static uint32_t global_249ae4(void)         { return GUEST_U32(GLOBAL_249AE4_VA); }
static uint32_t global_286884_field_0(void) { return layer_owner()->field_0x00; }
static uint32_t global_286884_field_c(void) { return layer_owner()->field_0x0C; }

/* 0x000D8330: the game clock in milliseconds. */
static uint32_t clock_milliseconds(void) { return game_clock()->milliseconds; }

void objects_glue_global_249ae4(void)         { g_eax = global_249ae4(); guest_return(0); }
void objects_glue_global_286884_field_0(void) { g_eax = global_286884_field_0(); guest_return(0); }
void objects_glue_global_286884_field_c(void) { g_eax = global_286884_field_c(); guest_return(0); }
void objects_glue_clock_milliseconds(void)    { g_eax = clock_milliseconds(); guest_return(0); }

/* ---------------------------------------------------------------- accessors */

/* 0x000BAF50: copy the byte at +0x29 of the attached object (+0x44) into
 * *out, or 0 when nothing is attached. Returns out. */
typedef struct { uint8_t unknown_0x00[0x29]; uint8_t field_0x29; } Attachment;
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t attached; } HasAttachment;   /* +0x44 */
_Static_assert(offsetof(Attachment, field_0x29) == 0x29, "Attachment layout");
_Static_assert(offsetof(HasAttachment, attached) == 0x44, "HasAttachment layout");

static uint8_t attached_byte_29(const HasAttachment *o)
{
    return o->attached ? GUEST(const Attachment, o->attached)->field_0x29 : 0;
}

void objects_glue_attached_byte_29(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = attached_byte_29(GUEST(HasAttachment, g_ecx));
    g_eax = out;
    guest_return(4);
}

int objects_writes_arg0_byte(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = guest_arg(0); out[0].len = 1;
    return 1;
}

/* 0x0012CFE0: the vector of the source at this+0x20, copied to *out: the source's
 * holder vector (holder +0x3C, vector at its +0x40) when the source's attachment
 * flag is set, else the default vector at 0x00278BEC (three floats in the image). */
#define DEFAULT_VEC3_VA 0x00278BECu

typedef struct { float x, y, z; } Vec3;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t source; } VectorUser;      /* +0x20 */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t holder; uint8_t unknown_0x40[4]; uint32_t attached; } VectorSource;
typedef struct { uint8_t unknown_0x00[0x40]; Vec3 vec; } VectorHolder;          /* +0x40 */
_Static_assert(offsetof(VectorUser, source) == 0x20, "VectorUser layout");
_Static_assert(offsetof(VectorSource, holder) == 0x3C, "VectorSource layout");
_Static_assert(offsetof(VectorSource, attached) == 0x44, "VectorSource layout");
_Static_assert(offsetof(VectorHolder, vec) == 0x40, "VectorHolder layout");

static void source_vector_or_default(uint32_t self, Vec3 *out)
{
    uint32_t source = GUEST(const VectorUser, self)->source;
    if (attached_byte_29(GUEST(const HasAttachment, source))) {
        const Vec3 *v = &GUEST(const VectorHolder, GUEST(const VectorSource, source)->holder)->vec;
        *out = *v;
    } else {
        const float *d = GUEST(const float, DEFAULT_VEC3_VA);
        out->x = d[0];
        out->y = d[1];
        out->z = d[2];
    }
}

/* Thiscall, ret 4: ecx = the user; one stack argument, the output vector. eax on
 * return is that output pointer. */
void objects_glue_source_vector_or_default(void)
{
    uint32_t out = guest_arg(0);
    source_vector_or_default(g_ecx, GUEST(Vec3, out));
    g_eax = out;
    guest_return(4);
}

int objects_writes_vec3_arg0(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(Vec3));
}

/* 0x000817C0: field +0x48 of the object at +0x130. */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t field_0x48; } Linked130;
typedef struct { uint8_t unknown_0x00[0x130]; uint32_t linked; } HasLinked130;      /* +0x130 */
_Static_assert(offsetof(Linked130, field_0x48) == 0x48, "Linked130 layout");
_Static_assert(offsetof(HasLinked130, linked) == 0x130, "HasLinked130 layout");

static uint32_t field_130_48(const HasLinked130 *o) { return GUEST(const Linked130, o->linked)->field_0x48; }

void objects_glue_field_130_48(void) { g_eax = field_130_48(GUEST(HasLinked130, g_ecx)); guest_return(0); }

/* 0x000804A0: when bit 1 of the flags word of the info block hanging off the
 * object's body (+0x130, then +0x4C) is clear, ask the class check at
 * 0x00081C80 (not readable yet) and answer what it says; when the bit is set
 * the answer is false and the check is not asked. A missing info block counts
 * as flags 0. `flags` returns the word read, for the glue's residue. */
typedef struct { uint8_t unknown_0x00[8]; uint32_t flags; } InfoBlock;
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t info_va; } ObjectBody;   /* +0x30 + 0x1C */
typedef struct {
    uint8_t  unknown_0x00[0x130];
    uint32_t body_va;            /* +0x130  ObjectBody * */
} ObjectWithBody;
_Static_assert(offsetof(InfoBlock, flags) == 8, "InfoBlock layout");
_Static_assert(offsetof(ObjectBody, info_va) == 0x4C, "ObjectBody layout");
_Static_assert(offsetof(ObjectWithBody, body_va) == 0x130, "ObjectWithBody layout");
#define OBJECT_FLAG_SKIP_CLASS_CHECK 2u    /* bit 1 of InfoBlock.flags */
#define OBJECT_CLASS_CHECK_VA 0x00081C80u

static bool object_class_check_unless_flagged(uint32_t self, uint32_t *flags, uint32_t *check_result)
{
    uint32_t info_va = GUEST(const ObjectBody, GUEST(const ObjectWithBody, self)->body_va)->info_va;
    *flags = info_va ? GUEST(const InfoBlock, info_va)->flags : 0;
    if (*flags & OBJECT_FLAG_SKIP_CLASS_CHECK)
        return false;
    *check_result = guest_thiscall(OBJECT_CLASS_CHECK_VA, self, 0, NULL);
    return true;
}

void objects_glue_object_class_check_unless_flagged(void)
{
    uint32_t flags, check_result = 0;
    if (object_class_check_unless_flagged(g_ecx, &flags, &check_result))
        g_eax = check_result;
    else
        g_eax = (flags >> 1) & ~0xFFu;   /* xor al, al over flags >> 1: al = false (kept) */
    guest_return(0);
}

/* 0x00082550: true when the dwords at +0x30 and +0x34 are equal. */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t field_0x30, field_0x34; } Pair30;
_Static_assert(offsetof(Pair30, field_0x34) == 0x34, "Pair30 layout");

static bool fields_30_34_equal(const Pair30 *o) { return o->field_0x30 == o->field_0x34; }

void objects_glue_fields_30_34_equal(void) { g_eax = fields_30_34_equal(GUEST(Pair30, g_ecx)); guest_return(0); }

/* 0x000CE640: index of `value` among the 256 dwords at +0x2C04, or -1. */
typedef struct { uint8_t unknown_0x00[0x2C04]; uint32_t table[256]; } Table2C04;
_Static_assert(offsetof(Table2C04, table) == 0x2C04, "Table2C04 layout");

static int32_t find_in_table_2c04(const Table2C04 *o, uint32_t value)
{
    for (int32_t i = 0; i < 256; i++)
        if (o->table[i] == value)
            return i;
    return -1;
}

void objects_glue_find_in_table_2c04(void)
{
    g_eax = (uint32_t)find_in_table_2c04(GUEST(Table2C04, g_ecx), guest_arg(0));
    guest_return(4);
}

/* ---------------------------------------------------------------- setters */

/* 0x00035020: store two values at +0x74 and +0x78. eax is left = the first. */
typedef struct { uint8_t unknown_0x00[0x74]; uint32_t field_0x74, field_0x78; } Pair74;
_Static_assert(offsetof(Pair74, field_0x78) == 0x78, "Pair74 layout");

static void set_74_78(Pair74 *o, uint32_t a, uint32_t b)
{
    o->field_0x74 = a;
    o->field_0x78 = b;
}

void objects_glue_set_74_78(void)
{
    uint32_t a = guest_arg(0);
    set_74_78(GUEST(Pair74, g_ecx), a, guest_arg(1));
    g_eax = a;
    guest_return(8);
}
int objects_writes_74_78(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0x74; out[0].len = 8; return 1; }

/* The object +4 of a small handle class points to: a 3-word vector at +4,
 * a 16-bit kind at +0x44 and 16-bit flags at +0x46. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t vector[3];          /* +0x04 */
    uint8_t  unknown_0x10[0x34];
    uint16_t kind;               /* +0x44 */
    uint16_t flags;              /* +0x46 */
} HandleTarget;
typedef struct { uint32_t unknown_0x00; uint32_t target; } Handle4;                 /* +0x04 */
_Static_assert(offsetof(HandleTarget, vector) == 0x04, "HandleTarget layout");
_Static_assert(offsetof(HandleTarget, kind) == 0x44, "HandleTarget layout");
_Static_assert(offsetof(HandleTarget, flags) == 0x46, "HandleTarget layout");

/* 0x000CFCE0: on the target: clear flag bit 8, set bit 2. Returns the target. */
static uint32_t flags_46_update(const Handle4 *h)
{
    HandleTarget *t = GUEST(HandleTarget, h->target);
    t->flags = (uint16_t)((t->flags & 0xFEFFu) | 4u);
    return h->target;
}

void objects_glue_flags_46_update(void) { g_eax = flags_46_update(GUEST(Handle4, g_ecx)); guest_return(0); }
int objects_writes_flags_46(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = GUEST_U32(g_ecx + 4) + 0x46; out[0].len = 2; return 1; }

/* 0x000CFD00: on the object at +4: kind (16 bits at +0x44) = 3, and the
 * 3-float vector at +4 = *v. eax is left pointing at that vector. */
static uint32_t set_kind3_vector(const Handle4 *h, const uint32_t *v)
{
    HandleTarget *t = GUEST(HandleTarget, h->target);
    t->kind = 3;
    t->vector[0] = v[0];
    t->vector[1] = v[1];
    t->vector[2] = v[2];
    return h->target + (uint32_t)offsetof(HandleTarget, vector);
}

void objects_glue_set_kind3_vector(void)
{
    g_eax = set_kind3_vector(GUEST(Handle4, g_ecx), GUEST(const uint32_t, guest_arg(0)));
    guest_return(4);
}
int objects_writes_kind3_vector(GuestRange *out, int max)
{
    uint32_t t = GUEST_U32(g_ecx + 4);
    if (max < 2) return 0;
    out[0].va = t + 4; out[0].len = 12;
    out[1].va = t + 0x44; out[1].len = 2;
    return 2;
}

/* 0x000D0190: remember a position, and hand it to the handle's target when there is one
 * (set_kind3_vector: the target's kind becomes 3). The position is read again for the
 * object's own copy, after the target has been written. Returns the position's x (bits). */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    Handle4  handle;             /* +0x0C  its target (+0x10) may be 0 */
    uint8_t  unknown_0x14[8];
    uint8_t  has_position;       /* +0x1C */
    uint8_t  unknown_0x1D[3];
    uint32_t position[3];        /* +0x20 */
} PositionedHandle;
_Static_assert(offsetof(PositionedHandle, handle) == 0x0C, "PositionedHandle layout");
_Static_assert(offsetof(PositionedHandle, has_position) == 0x1C, "PositionedHandle layout");
_Static_assert(offsetof(PositionedHandle, position) == 0x20, "PositionedHandle layout");

static uint32_t positioned_handle_set(PositionedHandle *o, const uint32_t *position)
{
    uint32_t x;
    if (o->handle.target)
        set_kind3_vector(&o->handle, position);
    x = position[0];
    o->position[0] = x;
    o->position[1] = position[1];
    o->position[2] = position[2];
    o->has_position = 1;
    return x;
}

/* thiscall, (pointer to the position); ret 4; eax = its x */
void objects_glue_positioned_handle_set(void)
{
    g_eax = positioned_handle_set(GUEST(PositionedHandle, g_ecx), GUEST(const uint32_t, guest_arg(0)));
    guest_return(4);
}

int objects_writes_positioned_handle_set(GuestRange *out, int max)
{
    uint32_t target = GUEST(const PositionedHandle, g_ecx)->handle.target;
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PositionedHandle, has_position),
                            sizeof(PositionedHandle) - offsetof(PositionedHandle, has_position));
    if (!target)
        return n;
    n = add_write_range(out, max, n, target + (uint32_t)offsetof(HandleTarget, vector), 3 * sizeof(uint32_t));
    return add_write_range(out, max, n, target + (uint32_t)offsetof(HandleTarget, kind), sizeof(uint16_t));
}

/* 0x000E27D0: OR `mask` into the flags at +0x2C of this node, then walk up
 * the parent links (+8) OR-ing in bit 0, stopping at the root or at the first
 * parent that already has bit 0 -- the usual "mark dirty up to the first
 * already-dirty ancestor". Returns the last value OR-ed in. */
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t parent;             /* +0x08 */
    uint8_t  unknown_0x0c[0x20];
    uint32_t flags;              /* +0x2C */
} TreeNode;

_Static_assert(offsetof(TreeNode, flags) == 0x2C, "TreeNode layout");

static uint32_t mark_up_tree(TreeNode *n, uint32_t mask)
{
    for (;;) {
        n->flags |= mask;
        if (!n->parent || (GUEST(TreeNode, n->parent)->flags & 1u))
            return mask;
        n = GUEST(TreeNode, n->parent);
        mask = 1;
    }
}

void objects_glue_mark_up_tree(void)
{
    g_eax = mark_up_tree(GUEST(TreeNode, g_ecx), guest_arg(0));
    guest_return(4);
}

int objects_writes_mark_up_tree(GuestRange *out, int max)
{
    uint32_t node = g_ecx;
    int n = 0;
    while (node && n < max) {                /* this node and its ancestors */
        out[n].va = node + 0x2C; out[n].len = 4; n++;
        node = GUEST(TreeNode, node)->parent;
    }
    return n;
}

/* 0x0011F020: bring the scene nodes under an object's own up to date: mark it as changed, all the
 * way up (0x000E27D0), then have the marks acted on from it down (0x000E2BC0, not readable yet). */
#define NODE_UPDATE_MARKED_VA 0x000E2BC0u    /* thiscall () */
#define NODE_MARK_UP_VA       0x000E27D0u    /* thiscall (marks) */
enum { NODE_CHANGED = 2 };
typedef struct { uint8_t unknown_0x00[0x20]; TreeNode node; } ObjectWithNode;               /* +0x20 */
_Static_assert(offsetof(ObjectWithNode, node) == 0x20, "ObjectWithNode layout");

static void object_nodes_update(uint32_t object_va)
{
    const uint32_t node = object_va + (uint32_t)offsetof(ObjectWithNode, node), marks = NODE_CHANGED;
    guest_thiscall(NODE_MARK_UP_VA, node, 1, &marks);
    guest_thiscall(NODE_UPDATE_MARKED_VA, node, 0, NULL);
}

/* thiscall; plain ret; no result. One register is saved round the first call. The second is a
 * tail jump in the original, entered with the stack 8 bytes higher than here; it takes no
 * arguments. */
void objects_glue_object_nodes_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    object_nodes_update(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E25B0: step an iterator to the next node of a tree in pre-order, counting the depth.
 * Nodes have a parent (+8), a first child (+0xC) and a next sibling (+0x10); `root` is the
 * node the tree hangs from, the iterator is a slot holding the current node (0 when done).
 * Down to a first child: depth + 1. Otherwise to the next sibling, or up through the parents
 * (depth - 1 per step) to the first one with a next sibling. Stepping off the root's last
 * subtree sets the iterator to 0. */
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t parent;             /* +0x08 */
    uint32_t first_child;        /* +0x0C */
    uint32_t next_sibling;       /* +0x10 */
} ChildTreeNode;
_Static_assert(offsetof(ChildTreeNode, first_child) == 0x0C, "ChildTreeNode layout");
_Static_assert(offsetof(ChildTreeNode, next_sibling) == 0x10, "ChildTreeNode layout");

static void tree_preorder_next(uint32_t root, uint32_t *iterator, int32_t *depth)
{
    const ChildTreeNode *node = GUEST(const ChildTreeNode, *iterator);

    if (node->first_child) {
        *iterator = node->first_child;
        (*depth)++;
        return;
    }
    if (*iterator == root) {
        *iterator = 0;
        return;
    }
    if (node->next_sibling) {
        *iterator = node->next_sibling;
        return;
    }
    if (node->parent != root) {
        do {
            uint32_t parent = GUEST(const ChildTreeNode, *iterator)->parent;
            if (GUEST(const ChildTreeNode, parent)->next_sibling)
                break;
            *iterator = parent;
            (*depth)--;
        } while (GUEST(const ChildTreeNode, *iterator)->parent != root);
    }
    uint32_t parent = GUEST(const ChildTreeNode, *iterator)->parent;
    *iterator = parent == root ? 0 : GUEST(const ChildTreeNode, parent)->next_sibling;
    (*depth)--;
}

/* ecx = root, edx = the iterator slot, one stack argument: the depth counter; ret 4. eax is
 * left as the original leaves it (a node or the counter's address, depending on the path:
 * the callers do not read it). */
void objects_glue_tree_preorder_next(void)
{
    tree_preorder_next(g_ecx, GUEST(uint32_t, g_edx), GUEST(int32_t, guest_arg(0)));
    guest_return(4);
}

/* the iterator slot and the depth counter */
int objects_writes_tree_preorder_next(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_edx, sizeof(uint32_t));
    return add_write_range(out, max, n, guest_arg(0), sizeof(int32_t));
}

/* ---------------------------------------------------------------- constructors */

/* 0x000CFB50: vtable 0x00232A14, field +4 = 0. Returns the object. */
#define OBJECT_232A14_VTABLE 0x00232A14u
typedef struct { uint32_t vtable; uint32_t field_0x04; } Object232A14;

static void construct_232a14(Object232A14 *o)
{
    o->vtable = OBJECT_232A14_VTABLE;
    o->field_0x04 = 0;
}

void objects_glue_construct_232a14(void) { construct_232a14(GUEST(Object232A14, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* 0x001025E0: set an object to its starting state: a counter of 1, three zeroed words and two
 * zeroed halves, the tuning floats at their defaults (the one at +0x10 is also kept at +0x0C
 * and the one at +0x24 at +0x20), and the sub-object at +0x3C constructed (0x000CFB50).
 * Returns the object. */
#define TUNING_A_VA 0x00226E38u   /* 0.01f */
#define TUNING_B_VA 0x002279D4u   /* 0.4f */
#define TUNING_C_VA 0x00228B00u   /* 0.2f */
#define TUNING_D_VA 0x00225C40u   /* 0.3f */

typedef struct {
    uint32_t started;            /* +0x00  1 */
    uint16_t half_0x04, half_0x06;
    uint32_t field_0x08;
    float    tuning_a_copy;      /* +0x0C */
    float    tuning_a;           /* +0x10 */
    float    tuning_b;           /* +0x14 */
    float    tuning_c, tuning_c2;/* +0x18, +0x1C */
    float    tuning_d_copy;      /* +0x20 */
    float    tuning_d;           /* +0x24 */
    float    zero_0x28, zero_0x2C;
    uint32_t zero_0x30, zero_0x34, zero_0x38;
    Object232A14 sub;            /* +0x3C */
} TunedObject;
_Static_assert(offsetof(TunedObject, tuning_a) == 0x10, "TunedObject layout");
_Static_assert(offsetof(TunedObject, tuning_d) == 0x24, "TunedObject layout");
_Static_assert(offsetof(TunedObject, sub) == 0x3C, "TunedObject layout");

static void construct_tuned_object(TunedObject *o)
{
    o->tuning_a = *GUEST(const float, TUNING_A_VA);
    o->tuning_b = *GUEST(const float, TUNING_B_VA);
    o->tuning_c = o->tuning_c2 = *GUEST(const float, TUNING_C_VA);
    o->tuning_d = *GUEST(const float, TUNING_D_VA);
    o->zero_0x28 = o->zero_0x2C = 0.0f;
    o->zero_0x30 = o->zero_0x34 = o->zero_0x38 = 0;
    construct_232a14(&o->sub);
    o->field_0x08 = 0;
    o->half_0x04 = o->half_0x06 = 0;
    o->tuning_a_copy = o->tuning_a;
    o->started = 1;
    o->tuning_d_copy = o->tuning_d;
}

void objects_glue_construct_tuned_object(void)
{
    construct_tuned_object(GUEST(TunedObject, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int objects_writes_construct_tuned_object(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(TunedObject));
}

/* 0x0003A510: set the vtable to 0x00228A60 (the base-class step of a
 * destructor, or a trivial constructor). */
#define OBJECT_228A60_VTABLE 0x00228A60u

static void set_vtable_228a60(uint32_t *vtable) { *vtable = OBJECT_228A60_VTABLE; }

void objects_glue_set_vtable_228a60(void) { set_vtable_228a60(GUEST(uint32_t, g_ecx)); guest_return(0); }

/* 0x000B8320: a node (NodeBase) with one reference and the given parent;
 * unlike the transform node's constructor it does not touch the parent's
 * count. Returns the object. */
#define NODE_230F20_VTABLE 0x00230F20u

static void construct_230f20(NodeBase *n, uint32_t parent)
{
    n->ref_count = 1;
    n->field_0x08 = 0;
    n->parent = parent;
    n->vtable = NODE_230F20_VTABLE;
}

void objects_glue_construct_230f20(void)
{
    construct_230f20(GUEST(NodeBase, g_ecx), guest_arg(0));
    g_eax = g_ecx;
    guest_return(4);
}

/* 0x000C7E80: an empty method taking one stack argument. */
void objects_glue_nothing_1arg(void) { guest_return(4); }

/* 0x00055CF0: a message handler (this = ecx, message = edx, reply = arg):
 * messages 0x2C4F6A80 and 0x768FCBA6 answer by setting the two reply bytes to
 * 1; message 0xC530488B clears the byte at +0x28F; anything else is ignored.
 * eax is left = the message id, or the reply pointer on the first path. */
typedef struct { uint32_t unknown_0x00; uint32_t id; } Message;                   /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x28F]; uint8_t flag_0x28F; } Handler55CF0;
_Static_assert(offsetof(Handler55CF0, flag_0x28F) == 0x28F, "Handler55CF0 layout");
enum { MSG_ASK_A = 0x2C4F6A80u, MSG_ASK_B = 0x768FCBA6u, MSG_CLEAR_28F = 0xC530488Bu };

/* Returns what the original leaves in eax: the reply pointer when it
 * answered, otherwise the message id. */
static uint32_t message_55cf0(Handler55CF0 *self, const Message *msg, uint32_t reply)
{
    if (msg->id == MSG_ASK_A || msg->id == MSG_ASK_B) {
        GUEST(uint8_t, reply)[0] = 1;
        GUEST(uint8_t, reply)[1] = 1;
        return reply;
    }
    if (msg->id == MSG_CLEAR_28F)
        self->flag_0x28F = 0;
    return msg->id;
}

void objects_glue_message_55cf0(void)
{
    g_eax = message_55cf0(GUEST(Handler55CF0, g_ecx), GUEST(Message, g_edx), guest_arg(0));
    guest_return(4);
}

int objects_writes_message_55cf0(GuestRange *out, int max)
{
    uint32_t id = GUEST_U32(g_edx + 4u);
    if (max < 1) return 0;
    if (id == 0xC530488Bu) { out[0].va = g_ecx + 0x28F; out[0].len = 1; return 1; }
    if (id == 0x2C4F6A80u || id == 0x768FCBA6u) { out[0].va = guest_arg(0); out[0].len = 2; return 1; }
    return 0;
}

int objects_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }
int objects_writes_ecx_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 4; return 1; }
int objects_writes_ecx_8(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 8; return 1; }
int objects_writes_ecx_16(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 16; return 1; }

/* 0x00052ED0: in the record array at this->+0x28->+8 (0x70-byte records),
 * field +4 of record `index` when the array exists and the record's first
 * dword is non-zero; else 0. */
typedef struct { uint32_t used; uint32_t field_0x04; uint8_t unknown_0x08[0x68]; } Record70;
typedef struct { uint8_t unknown_0x00[8]; uint32_t records; } Record70Array;         /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t array; } HasRecord70;          /* +0x28 */
_Static_assert(sizeof(Record70) == 0x70, "Record70 size");
_Static_assert(offsetof(HasRecord70, array) == 0x28, "HasRecord70 layout");

static uint32_t record_70_field_4(const HasRecord70 *o, uint32_t index)
{
    uint32_t records = GUEST(const Record70Array, o->array)->records;
    const Record70 *r;
    if (!records)
        return 0;
    r = &GUEST(const Record70, records)[index];
    return r->used ? r->field_0x04 : 0;
}

void objects_glue_record_70_field_4(void) { g_eax = record_70_field_4(GUEST(HasRecord70, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x00080740: true when the dword at +0x2FC is 0 and the object at
 * this->+0x138->+0x4C exists with a non-zero +0x2C. The result is in al;
 * the upper bytes of eax are that object pointer's. */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t field_0x2C; } Linked4C;
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t linked; } Link138;            /* +0x4C */
typedef struct {
    uint8_t  unknown_0x00[0x138];
    uint32_t link;               /* +0x138  Link138 * */
    uint8_t  unknown_0x13C[0x2FC - 0x13C];
    uint32_t field_0x2FC;        /* +0x2FC */
} HasLink138;
_Static_assert(offsetof(Linked4C, field_0x2C) == 0x2C, "Linked4C layout");
_Static_assert(offsetof(Link138, linked) == 0x4C, "Link138 layout");
_Static_assert(offsetof(HasLink138, field_0x2FC) == 0x2FC, "HasLink138 layout");

static uint32_t linked_object(const HasLink138 *o) { return GUEST(const Link138, o->link)->linked; }

static bool linked_flag_2c(const HasLink138 *o)
{
    uint32_t linked = linked_object(o);
    return o->field_0x2FC == 0 && linked && GUEST(const Linked4C, linked)->field_0x2C != 0;
}

void objects_glue_linked_flag_2c(void)
{
    const HasLink138 *o = GUEST(HasLink138, g_ecx);
    /* the answer is in al; the rest of eax keeps the linked pointer's bits */
    g_eax = (linked_object(o) & ~0xFFu) | linked_flag_2c(o);
    guest_return(0);
}

/* ---------------------------------------------------------------- Lua stack
 * Type tests on a Lua 4.0 stack slot, written as functions by the title:
 * each asks the interpreter's type query (0x00190BD0: -1 none, 1 nil, 4
 * table, ... in Lua 4.0's numbering) and compares. this = lua_State,
 * the argument = stack index. */
#define LUA_TYPE_VA      0x00190BD0u
#define LUA_ISSTRING_VA  0x00190C70u
#define LUA_UNREF_VA     0x001913F0u

static int32_t lua_type_of(uint32_t L, int32_t index)
{
    return (int32_t)guest_call(LUA_TYPE_VA, L, (uint32_t)index, 0, NULL);
}

void objects_glue_lua_is_nil(void)   { g_eax = lua_type_of(g_ecx, (int32_t)guest_arg(0)) == 1;  guest_return(4); }
void objects_glue_lua_is_none(void)  { g_eax = lua_type_of(g_ecx, (int32_t)guest_arg(0)) == -1; guest_return(4); }
void objects_glue_lua_is_table(void) { g_eax = lua_type_of(g_ecx, (int32_t)guest_arg(0)) == 4;  guest_return(4); }

/* 0x00139470 and 0x001393F0: the same for userdata (0) and function (5) */
void objects_glue_lua_is_userdata(void) { g_eax = lua_type_of(g_ecx, (int32_t)guest_arg(0)) == 0;  guest_return(4); }
void objects_glue_lua_is_function(void) { g_eax = lua_type_of(g_ecx, (int32_t)guest_arg(0)) == 5;  guest_return(4); }

/* 0x00139410: the interpreter's "is string" test (a string or a number),
 * normalised to 0/1. */
static bool lua_is_string(uint32_t L, int32_t index)
{
    return guest_call(LUA_ISSTRING_VA, L, (uint32_t)index, 0, NULL) != 0;
}

void objects_glue_lua_is_string(void)
{
    g_eax = lua_is_string(g_ecx, (int32_t)guest_arg(0));
    guest_return(4);
}

/* 0x00139270: release reference `ref` when it is not negative (Lua 4.0
 * lua_unref): its slot in the reference array (+0x50, 12-byte entries)
 * joins the free chain whose head is +0x58. eax is unchanged for a
 * negative ref. */
static void lua_unref_checked(uint32_t L, int32_t ref)
{
    if (ref >= 0)
        guest_call(LUA_UNREF_VA, L, (uint32_t)ref, 0, NULL);
}

void objects_glue_lua_unref(void)
{
    lua_unref_checked(g_ecx, (int32_t)guest_arg(0));   /* eax: the callee's, or unchanged */
    guest_return(4);
}

int objects_writes_lua_unref(GuestRange *out, int max)
{
    int32_t ref = (int32_t)guest_arg(0);
    if (max < 2 || ref < 0) return 0;
    out[0].va = g_ecx + 0x58; out[0].len = 4;
    out[1].va = GUEST_U32(g_ecx + 0x50) + 12u * (uint32_t)ref + 8u; out[1].len = 4;
    return 2;
}

/* ---------------------------------------------------------------- Lua stack: pop, number test
 * The interpreter's state keeps the stack top (+0x00), its end (+0x08) and its base
 * (+0x10); a slot is 8 bytes: a type tag and a 4-byte value (a tag of 2 is a number,
 * 3 a string, 1 nil). Indexes count from 1 at the base, or negative from the top. */
#define LUA_SETTOP_VA   0x00190AE0u   /* thiscall (state), edx = the new top: an index */
#define LUA_TONUMBER_VA 0x00190C20u   /* thiscall (state), edx = index: 1 when it is (or converts to) a number */

typedef struct {
    uint32_t top;                /* +0x00 first free slot */
    uint32_t unknown_0x04;
    uint32_t end;                /* +0x08 one past the last slot of the allocation */
    uint32_t unknown_0x0C;
    uint32_t base;               /* +0x10 slot 1 */
} LuaState;
_Static_assert(offsetof(LuaState, base) == 0x10, "LuaState layout");

typedef struct { int32_t tag; uint32_t value; } LuaSlot;

/* The slot an index names, or 0 when it is above the top (negative indexes are not
 * checked, as the interpreter does not). Only the address is worked out here. */
static uint32_t lua_slot_address(const LuaState *L, int32_t index)
{
    if (index < 0)
        return L->top + (uint32_t)index * (uint32_t)sizeof(LuaSlot);
    uint32_t slot = L->base + ((uint32_t)index - 1u) * (uint32_t)sizeof(LuaSlot);
    return slot < L->top ? slot : 0u;
}

/* 0x001392C0: drop the top value of the stack (set the top to index -2). */
static void lua_pop_one(uint32_t L)
{
    guest_call(LUA_SETTOP_VA, L, (uint32_t)-2, 0, NULL);
}

void objects_glue_lua_pop_one(void)
{
    lua_pop_one(g_ecx);          /* eax: what the callee leaves */
    guest_return(0);
}

int objects_writes_lua_pop_one(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + offsetof(LuaState, top), sizeof(uint32_t));
}

/* 0x001392D0: drop the top `count` values (set the top to index -1 - count). */
static void lua_pop(uint32_t L, uint32_t count)
{
    guest_call(LUA_SETTOP_VA, L, ~count, 0, NULL);
}

void objects_glue_lua_pop(void)
{
    lua_pop(g_ecx, guest_arg(0));   /* eax: what the callee leaves */
    guest_return(4);
}

/* A negative count makes the call grow the stack instead (nil-filled slots from the top);
 * that is bounded only while the stack has room, and past it the interpreter reallocates
 * (unbounded): such a call is -1. */
int objects_writes_lua_pop(GuestRange *out, int max)
{
    const LuaState *L = GUEST(const LuaState, g_ecx);
    int32_t count = (int32_t)guest_arg(0);
    int n = add_write_range(out, max, 0, g_ecx + offsetof(LuaState, top), sizeof(uint32_t));
    if (count >= 0)
        return n;
    uint32_t wanted = ~(uint32_t)count;            /* the new depth */
    uint32_t depth = (L->top - L->base) / (uint32_t)sizeof(LuaSlot);
    if (wanted <= depth)
        return n;
    uint32_t grow = wanted - depth;
    if (grow >= (L->end - L->top) / (uint32_t)sizeof(LuaSlot))
        return -1;
    return add_write_range(out, max, n, L->top, grow * (uint32_t)sizeof(LuaSlot));
}

/* 0x00139430: whether the value at `index` is a number, or a string that converts to
 * one (the conversion rewrites the slot as a number). */
static bool lua_is_number(uint32_t L, int32_t index)
{
    return guest_call(LUA_TONUMBER_VA, L, (uint32_t)index, 0, NULL) != 0;
}

void objects_glue_lua_is_number(void)
{
    g_eax = lua_is_number(g_ecx, (int32_t)guest_arg(0)) ? 1u : 0u;
    guest_return(4);
}

int objects_writes_lua_is_number(GuestRange *out, int max)
{
    uint32_t slot = lua_slot_address(GUEST(const LuaState, g_ecx), (int32_t)guest_arg(0));
    return slot ? add_write_range(out, max, 0, slot, sizeof(LuaSlot)) : 0;
}

/* ---------------------------------------------------------------- script numbers
 * Numbers a script hands to the native code, read from the Lua stack. The checked read
 * (0x00139510) is the interpreter's tonumber that raises a script error when the value is
 * not a number; the number comes back on the x87 stack. */
#define LUA_CHECK_NUMBER_VA 0x00139510u   /* thiscall (state), one argument (index): the number, in ST0 */
#define GUI_SCRIPT_STATE_VA 0x00285DA4u   /* the GUI's Lua state (what 0x000FBCB0 returns) */
#define SCRIPT_ANGLE_SCALE_VA 0x002342B4u /* the factor script angles are multiplied by */

static double lua_check_number(uint32_t L, int32_t index)
{
    uint32_t arg = (uint32_t)index;
    guest_thiscall(LUA_CHECK_NUMBER_VA, L, 1, &arg);
    return guest_pop_st0();
}

/* The slots the checked read of `count` consecutive indexes may rewrite (a string that
 * converts is made a number in place). An error raised on a non-number is not covered:
 * it is a script mistake and leaves the title's own write set. */
static int lua_number_slot_ranges(GuestRange *out, int max, int n, uint32_t L, int32_t index, unsigned count)
{
    for (unsigned i = 0; i < count; i++) {
        uint32_t slot = lua_slot_address(GUEST(const LuaState, L), index + (int32_t)i);
        if (slot)
            n = add_write_range(out, max, n, slot, sizeof(LuaSlot));
    }
    return n;
}

/* 0x000F86F0: the number at `index` of the GUI script's stack. */
static double gui_script_number(int32_t index)
{
    return lua_check_number(GUEST_U32(GUI_SCRIPT_STATE_VA), index);
}

/* thiscall-less, one argument (index); ret 4; the number is the result on the x87 stack */
void objects_glue_gui_script_number(void)
{
    guest_return_st0(gui_script_number((int32_t)guest_arg(0)));
    guest_return(4);
}

int objects_writes_gui_script_number(GuestRange *out, int max)
{
    return lua_number_slot_ranges(out, max, 0, GUEST_U32(GUI_SCRIPT_STATE_VA), (int32_t)guest_arg(0), 1);
}

/* 0x000F87A0: three consecutive numbers from `index`, each multiplied by the script angle
 * factor (x87, rounded) and stored as floats to the destination. */
static void gui_script_vector(int32_t index, float out[3])
{
    const double scale = *GUEST(const float, SCRIPT_ANGLE_SCALE_VA);
    for (unsigned i = 0; i < 3; i++)
        out[i] = (float)x87_mul(gui_script_number(index + (int32_t)i), scale);
}

/* two arguments (the destination, index); ret 8 */
void objects_glue_gui_script_vector(void)
{
    gui_script_vector((int32_t)guest_arg(1), GUEST(float, guest_arg(0)));
    guest_return(8);
}

int objects_writes_gui_script_vector(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), 3u * sizeof(float));
    return lua_number_slot_ranges(out, max, n, GUEST_U32(GUI_SCRIPT_STATE_VA), (int32_t)guest_arg(1), 3);
}

/* 0x0006DCB0: set a property from the script: the one name this class knows (0xEF56903C)
 * takes the number at `index` of the object's own script state; any other name is -1,
 * success 0. */
typedef struct {
    uint8_t  unknown_0x00[0x50];
    uint32_t script_state;       /* +0x50 */
    float    number;             /* +0x54 */
} ScriptNumberHolder;
_Static_assert(offsetof(ScriptNumberHolder, number) == 0x54, "ScriptNumberHolder layout");
#define HOLDER_NUMBER_NAME 0xEF56903Cu

static int32_t holder_set_property(uint32_t self, uint32_t name, int32_t index)
{
    if (name != HOLDER_NUMBER_NAME)
        return -1;
    uint32_t state = GUEST(const ScriptNumberHolder, self)->script_state;
    GUEST(ScriptNumberHolder, self)->number = (float)lua_check_number(state, index);
    return 0;
}

/* thiscall, two arguments (name, index); ret 8; eax = -1 or 0 */
void objects_glue_holder_set_property(void)
{
    g_eax = (uint32_t)holder_set_property(g_ecx, guest_arg(0), (int32_t)guest_arg(1));
    guest_return(8);
}

int objects_writes_holder_set_property(GuestRange *out, int max)
{
    const ScriptNumberHolder *h = GUEST(const ScriptNumberHolder, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + offsetof(ScriptNumberHolder, number), sizeof h->number);
    return lua_number_slot_ranges(out, max, n, h->script_state, (int32_t)guest_arg(1), 1);
}

/* ---------------------------------------------------------------- a set of variants
 * An object tagged 0x07066922 holds a table of weighted variants (+0x70); the first time
 * it is asked, a random draw from the shared generator picks one and it is kept (+0x74).
 * Any other object stands for itself. */
#define VARIANT_SET_MAGIC 0x07066922u
#define VARIANT_PICK_VA   0x00119400u   /* thiscall: draws and stores the pick at +0x74 */
#define SHARED_RNG_STATE_VA 0x00278A58u

typedef struct {
    uint32_t magic;              /* +0x00 */
    uint8_t  unknown_0x04[0x6C];
    uint32_t variants;           /* +0x70 */
    uint32_t picked;             /* +0x74 */
} VariantSet;
_Static_assert(offsetof(VariantSet, picked) == 0x74, "VariantSet layout");

static uint32_t variant_set_pick(uint32_t self)
{
    if (GUEST(const VariantSet, self)->magic != VARIANT_SET_MAGIC)
        return self;
    if (GUEST(const VariantSet, self)->picked == 0)
        guest_thiscall(VARIANT_PICK_VA, self, 0, NULL);
    return GUEST(const VariantSet, self)->picked;
}

/* thiscall, plain ret; eax = the pick, or the object itself when it is not a variant set */
void objects_glue_variant_set_pick(void)
{
    g_eax = variant_set_pick(g_ecx);
    guest_return(0);
}

int objects_writes_variant_set_pick(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + offsetof(VariantSet, picked), sizeof(uint32_t));
    return add_write_range(out, max, n, SHARED_RNG_STATE_VA, sizeof(uint32_t));
}

/* ---------------------------------------------------------------- Spring */

/* A damped spring pulling `position` toward `target`. */
typedef struct {
    float position;              /* +0x00 */
    float target;                /* +0x04 */
    float velocity;              /* +0x08 */
    float acceleration;          /* +0x0C */
    float stiffness;             /* +0x10 */
    float damping;               /* +0x14 */
} Spring;

/* 0x0005BEB0: one step of length dt (x87). With `pulling` the spring force
 * is stiffness * (target - position), else none; damping is subtracted.
 * Then velocity += a dt and position += (v + a dt / 2) dt -- where v is the
 * new velocity at x87 precision (the original keeps it in a register),
 * while a is read back as the stored float. */
static void spring_step(Spring *s, float dt, int pulling)
{
    double a, v, p;
    if (pulling)
        s->acceleration = (float)x87_round(x87_round((double)s->target - (double)s->position)
                                           * (double)s->stiffness);
    else
        s->acceleration = 0.0f;
    a = x87_round((double)s->acceleration - x87_round((double)s->damping * (double)s->velocity));
    s->acceleration = (float)a;
    v = x87_round(x87_round(a * (double)dt) + (double)s->velocity);
    s->velocity = (float)v;
    p = x87_round(x87_round((double)dt * (double)s->acceleration) * 0.5);
    p = x87_round(x87_add(p, v) * (double)dt);
    s->position = (float)x87_round(p + (double)s->position);
}

void objects_glue_spring_step(void)
{
    spring_step(GUEST(Spring, g_ecx), *GUEST(float, g_esp + 4), *GUEST(uint8_t, g_esp + 8) != 0);
    guest_return(8);
}

int objects_writes_spring(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 0x10; return 1; }

/* ------------------------------------------------- batch 11: small methods */

/* 0x0004A330: the byte at +0x5C. Only al is loaded; the rest of eax is
 * whatever the caller left there. */
typedef struct { uint8_t unknown_0x00[0x5C]; uint8_t field_0x5C; } Byte5C;
_Static_assert(offsetof(Byte5C, field_0x5C) == 0x5C, "Byte5C layout");

static uint8_t byte_5c(const Byte5C *o) { return o->field_0x5C; }

void objects_glue_byte_5c(void)
{
    g_eax = (g_eax & ~0xFFu) | byte_5c(GUEST(Byte5C, g_ecx));
    guest_return(0);
}

/* 0x00047260: copy a 0x38-byte record field by field. The field at +0x24
 * is a 16-bit value: bytes +0x26/+0x27 (padding) are not copied. Returns
 * this (the destination). */
typedef struct {
    uint32_t words_00[9];        /* +0x00 .. +0x20 */
    uint16_t short_24;           /* +0x24 */
    uint16_t pad_26;             /* +0x26: left alone */
    uint32_t words_28[4];        /* +0x28 .. +0x34 */
} Record38;

static void record38_copy(Record38 *dst, const Record38 *src)
{
    for (int i = 0; i < 9; i++) dst->words_00[i] = src->words_00[i];
    dst->short_24 = src->short_24;
    for (int i = 0; i < 4; i++) dst->words_28[i] = src->words_28[i];
}

void objects_glue_record38_copy(void)
{
    record38_copy(GUEST(Record38, g_ecx), GUEST(Record38, guest_arg(0)));
    g_eax = g_ecx;
    guest_return(4);
}

int objects_writes_ecx_38(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = g_ecx; out[0].len = 0x38;
    return 1;
}

/* 0x000E2300: constructor of a class with vtable 0x00234308. Zeroes the
 * header, copies three floats from globals 0x00278BEC.. (runtime data, so
 * copied as bits, not as constants), sets two scales to 1 and an index to
 * -1. Fields +0x34/+0x38 and +0x50..+0xCF are not touched. Returns this. */
#define CONSTRUCT_E2300_VTABLE 0x00234308u
#define CONSTRUCT_E2300_DEFAULTS 0x00278BECu

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t zero_04[7];         /* +0x04 .. +0x1C */
    uint32_t defaults_20[3];     /* +0x20: from the globals, float bits */
    uint32_t kind_2c;            /* +0x2C: 2 */
    float    scale_30;           /* +0x30: 1.0 */
    uint32_t unknown_0x34[2];
    int32_t  index_3c;           /* +0x3C: -1 */
    float    zero_40, zero_44;   /* +0x40, +0x44 */
    float    scale_48;           /* +0x48: 1.0 */
    float    zero_4c;            /* +0x4C */
    uint8_t  unknown_0x50[0x80];
    float    zero_d0;            /* +0xD0 */
    uint16_t id_d4;              /* +0xD4: 0xFFFF */
    uint8_t  unknown_0xd6[6];
    uint32_t zero_dc, zero_e0;   /* +0xDC, +0xE0 */
} ObjectE2300;

static void construct_e2300(ObjectE2300 *o)
{
    const uint32_t *defaults = GUEST(uint32_t, CONSTRUCT_E2300_DEFAULTS);
    o->zero_04[0] = 0;
    o->vtable = CONSTRUCT_E2300_VTABLE;
    for (int i = 1; i < 7; i++) o->zero_04[i] = 0;
    for (int i = 0; i < 3; i++) o->defaults_20[i] = defaults[i];
    o->kind_2c = 2;
    o->scale_30 = 1.0f;
    o->index_3c = -1;
    o->zero_40 = 0.0f;
    o->zero_44 = 0.0f;
    o->scale_48 = 1.0f;
    o->zero_4c = 0.0f;
    o->zero_d0 = 0.0f;
    o->id_d4 = 0xFFFF;
    o->zero_dc = 0;
    o->zero_e0 = 0;
}

void objects_glue_construct_e2300(void)
{
    construct_e2300(GUEST(ObjectE2300, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;
    guest_return(0);
}

int objects_writes_construct_e2300(GuestRange *out, int max)
{
    if (max < 2) return 0;
    out[0].va = g_ecx;        out[0].len = 0x50;
    out[1].va = g_ecx + 0xD0; out[1].len = 0x14;
    return 2;
}

/* --------------------------------------- batch 12: an entity kind table */

/* Kinds of the objects in the handle table (types/globals.h). */

/* 0x000E62E0 (kind 3) and 0x000E6310 (kind 2): does id name a table entry
 * of that kind? Returned in al; the "not in the table" path clears only al
 * and leaves the rest of eax as the caller had it, so this takes eax and
 * returns the whole register. */
static uint32_t kind_is(uint16_t id, uint32_t kind, uint32_t eax)
{
    if (handle_is_reserved((int16_t)id))
        return eax & ~0xFFu;
    return handle_object((int16_t)id)->kind == kind;
}

void objects_glue_kind_is_3(void) { g_eax = kind_is((uint16_t)g_ecx, 3, g_eax); guest_return(0); }
void objects_glue_kind_is_2(void) { g_eax = kind_is((uint16_t)g_ecx, 2, g_eax); guest_return(0); }

/* 0x000EA010: register `item` with a manager and choose the manager's mode
 * byte (+0x40) from the item's flags. An item not yet registered (slot
 * index 0xFFFF at +0x88) gets the next slot: its pointer goes into the
 * manager's slot table and the slot count grows. The manager remembers the
 * item's slot (+0x3C). Then, by the item's flags (+0x7C):
 *   0x80000            -> mode 8
 *   otherwise the requested mode, unless one of these holds:
 *     the item's id is of kind 3 and flag 0x40000 is clear, or
 *     flag 0x700 is set, or its value at +0x68 is below 1.0;
 *   then 0x800 -> mode 0, 0x700 -> mode 6, an id not of kind 2 -> mode 6,
 *   else the requested mode.
 * eax is left as the original leaves it (see the returns). */
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint16_t current_slot;       /* +0x3C */
    uint8_t  unknown_0x3e[2];
    uint8_t  mode;               /* +0x40 */
    uint8_t  unknown_0x41[0x23];
    uint32_t slots;              /* +0x64: Item*[] */
    uint8_t  unknown_0x68[0x1C];
    uint16_t slot_count;         /* +0x84 */
} ItemManager;

typedef struct {
    uint8_t  unknown_0x00[0x68];
    float    level;              /* +0x68 */
    uint32_t id;                 /* +0x6C: the low 16 bits are the kind-table id */
    uint8_t  unknown_0x70[0x0C];
    uint32_t flags;              /* +0x7C */
    uint8_t  unknown_0x80[8];
    uint16_t slot;               /* +0x88: 0xFFFF until registered */
} Item;

enum { ITEM_FORCE_8 = 0x80000, ITEM_KIND3_OK = 0x40000, ITEM_ZERO = 0x800, ITEM_SIX = 0x700 };

static uint32_t item_register(ItemManager *m, uint32_t item_va, uint8_t requested, uint32_t eax)
{
    Item *item = GUEST(Item, item_va);
    if (item->slot == 0xFFFF) {
        eax = (eax & 0xFFFF0000u) | m->slot_count;
        item->slot = m->slot_count;
        GUEST(uint32_t, m->slots)[m->slot_count] = item_va;
        m->slot_count++;
    }
    eax = (eax & 0xFFFF0000u) | item->slot;
    m->current_slot = item->slot;
    if (item->flags & ITEM_FORCE_8) {
        m->mode = 8;
        return eax;
    }
    eax = kind_is((uint16_t)item->id, 3, eax);
    if ((eax & 0xFF) && !(item->flags & ITEM_KIND3_OK)) {
        eax = item->flags;
    } else {
        eax = item->flags;
        if (!(eax & ITEM_SIX) && !(1.0f > item->level)) {
            m->mode = requested;         /* includes an unordered (NaN) level */
            return eax;
        }
    }
    if (eax & ITEM_ZERO) { m->mode = 0; return eax; }
    if (eax & ITEM_SIX)  { m->mode = 6; return eax; }
    eax = kind_is((uint16_t)item->id, 2, eax);
    m->mode = (eax & 0xFF) ? requested : 6;
    return eax;
}

void objects_glue_item_register(void)
{
    g_eax = item_register(GUEST(ItemManager, g_ecx), guest_arg(0), (uint8_t)guest_arg(1), g_eax);
    guest_return(8);
}

int objects_writes_item_register(GuestRange *out, int max)
{
    uint32_t item = guest_arg(0);
    ItemManager *m = GUEST(ItemManager, g_ecx);
    int n = 0;
    if (max < 3) return -1;
    out[n].va = g_ecx + 0x3C; out[n].len = 0x84 + 2 - 0x3C; n++;
    out[n].va = item + 0x88;  out[n].len = 2; n++;
    if (GUEST(Item, item)->slot == 0xFFFF) {
        out[n].va = m->slots + 4u * m->slot_count; out[n].len = 4; n++;
    }
    return n;
}

/* ------------------------------------------- batch 13: a pool of entries */

/* A 0x4C-byte entry; the pool manager (below) carries the same fields at
 * the same offsets as its "current" template. Field names are positional
 * where the meaning is not known. */
typedef struct {
    uint32_t arg_00, arg_04;     /* +0x00, +0x04 */
    uint16_t word_08[6];         /* +0x08 .. +0x12: from the caller */
    uint16_t word_14, word_16;   /* +0x14, +0x16: template */
    float    level;              /* +0x18: template */
    uint8_t  state;              /* +0x1C: 0 or 2, set from the mode */
    uint8_t  unknown_0x1d[3];
    uint32_t tmpl_20[3];         /* +0x20 .. +0x28 */
    uint32_t tmpl_2c[4];         /* +0x2C .. +0x38 */
    uint16_t word_3c;            /* +0x3C: template */
    uint16_t word_3e;            /* +0x3E: from the caller */
    uint8_t  mode;               /* +0x40: template, 0..9 */
    uint8_t  packed_41;          /* +0x41: (a << 2) + b */
    uint8_t  unknown_0x42[2];
    uint32_t value_44;           /* +0x44: template; cleared for some modes */
    uint32_t tmpl_48;            /* +0x48 */
} PoolEntry;

#define POOL_FLAG_HOLDER 0x00251D6Cu     /* pointer to PoolFlags */

typedef struct { uint8_t unknown_0x00[0x68]; uint8_t keep_template_state; } PoolFlags;   /* +0x68 */
_Static_assert(offsetof(PoolFlags, keep_template_state) == 0x68, "PoolFlags layout");

/* 0x000E9ED0: fill an entry from twelve arguments and a template record.
 * Modes 1 and 4 with a level below 1.0 become mode 6. Then by mode (the
 * table at 0x000EA000/0x000E9FF0): mode 0 -> state 0; 1, 4 -> state 0 and
 * value cleared; 2, 3, 5, 6, 7 -> state 2; 8, 9 -> state 2 and value
 * cleared; other modes (including negative ones, compared unsigned) leave
 * both. Finally, if a global flag is set, the template's state wins.
 * Returns the template, with its state byte in al if that last step ran. */
static uint32_t pool_entry_init(PoolEntry *e, const uint32_t args[12])
{
    uint32_t tmpl_va = args[2];
    const PoolEntry *t = GUEST(PoolEntry, tmpl_va);
    uint32_t eax = tmpl_va;

    e->arg_00 = args[0];
    e->arg_04 = args[1];
    for (int i = 0; i < 6; i++) e->word_08[i] = (uint16_t)args[3 + i];
    e->word_3e = (uint16_t)args[11];
    e->packed_41 = (uint8_t)(((uint8_t)args[9] << 2) + (uint8_t)args[10]);
    e->word_14 = t->word_14;
    e->word_16 = t->word_16;
    for (int i = 0; i < 3; i++) e->tmpl_20[i] = t->tmpl_20[i];
    e->tmpl_48 = t->tmpl_48;
    e->level = t->level;                 /* copied as bits (a dword move) */
    e->word_3c = t->word_3c;
    e->mode = t->mode;
    e->value_44 = t->value_44;
    for (int i = 0; i < 4; i++) e->tmpl_2c[i] = t->tmpl_2c[i];

    if ((e->mode == 1 || e->mode == 4) && 1.0f > e->level)
        e->mode = 6;
    switch ((int8_t)e->mode) {
    case 0:                                  e->state = 0; break;
    case 1: case 4:          e->value_44 = 0; e->state = 0; break;
    case 2: case 3: case 5: case 6: case 7:  e->state = 2; break;
    case 8: case 9:          e->value_44 = 0; e->state = 2; break;
    default: break;
    }
    if (GUEST(const PoolFlags, GUEST_U32(POOL_FLAG_HOLDER))->keep_template_state) {
        eax = (eax & ~0xFFu) | t->state;
        e->state = t->state;
    }
    return eax;
}

void objects_glue_pool_entry_init(void)
{
    uint32_t args[12];
    for (int i = 0; i < 12; i++) args[i] = guest_arg(i);
    g_eax = pool_entry_init(GUEST(PoolEntry, g_ecx), args);
    guest_return(0x30);
}

int objects_writes_pool_entry(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = g_ecx; out[0].len = sizeof(PoolEntry);
    return 1;
}

/* 0x000E7000: append an entry to the manager's pool (0x800 entries of 0x4C
 * bytes at +0x60, count at +0x82) and fill it from the manager's own
 * current fields as the template, plus six arguments. A full pool ignores
 * the call. Returns what pool_entry_init returns, or the manager. */
typedef struct {
    PoolEntry current;           /* +0x00: the template (only some fields used) */
    uint8_t  unknown_0x4c[0x14];
    uint32_t entries;            /* +0x60: PoolEntry[0x800] */
    uint8_t  unknown_0x64[0x1E];
    uint16_t count;              /* +0x82 */
    uint8_t  unknown_0x84[2];
    uint8_t  byte_86;            /* +0x86 */
    uint8_t  unknown_0x87[5];
    uint16_t word_8c, word_8e;   /* +0x8C, +0x8E */
    uint8_t  unknown_0x90[2];
    uint8_t  byte_92;            /* +0x92 */
} EntryPool;

#define POOL_CAPACITY 0x800u

static uint32_t entry_pool_add(uint32_t pool_va, const uint32_t a[6])
{
    EntryPool *p = GUEST(EntryPool, pool_va);
    uint16_t index = p->count;
    uint32_t args[12];
    if (index >= POOL_CAPACITY)
        return pool_va;
    p->count = (uint16_t)(index + 1);
    args[0] = a[0];
    args[1] = a[1];
    args[2] = pool_va;
    args[3] = p->word_8e;
    args[4] = p->word_8c;
    args[5] = a[2]; args[6] = a[3]; args[7] = a[4]; args[8] = a[5];
    args[9] = p->byte_92;
    args[10] = p->byte_86;
    args[11] = p->current.word_3c;
    return pool_entry_init(&GUEST(PoolEntry, p->entries)[index], args);
}

void objects_glue_entry_pool_add(void)
{
    uint32_t a[6];
    for (int i = 0; i < 6; i++) a[i] = guest_arg(i);
    g_eax = entry_pool_add(g_ecx, a);
    guest_return(0x18);
}

int objects_writes_entry_pool_add(GuestRange *out, int max)
{
    EntryPool *p = GUEST(EntryPool, g_ecx);
    if (max < 2) return -1;
    out[0].va = g_ecx + 0x82; out[0].len = 2;
    if (p->count >= POOL_CAPACITY) return 1;
    out[1].va = p->entries + 0x4Cu * p->count; out[1].len = sizeof(PoolEntry);
    return 2;
}
_Static_assert(sizeof(PoolEntry) == 0x4C, "PoolEntry layout");
_Static_assert(offsetof(EntryPool, entries) == 0x60 && offsetof(EntryPool, count) == 0x82
               && offsetof(EntryPool, byte_92) == 0x92, "EntryPool layout");
_Static_assert(offsetof(Item, slot) == 0x88 && offsetof(ItemManager, slot_count) == 0x84, "Item layout");
_Static_assert(offsetof(ObjectE2300, zero_e0) == 0xE0, "ObjectE2300 layout");

/* 0x000E9E40: does an item need the special handling of item_register's
 * second half? 1 if its id is of kind 3 without flag 0x40000, or flag 0x700
 * is set, or its level is below 1.0 (ordered); else 0. */
void objects_glue_item_is_special(void)
{
    Item *item = GUEST(Item, g_ecx);
    uint32_t r = kind_is((uint16_t)item->id, 3, g_eax);
    if ((r & 0xFF) && !(item->flags & ITEM_KIND3_OK))
        g_eax = 1;
    else
        g_eax = ((item->flags & ITEM_SIX) || 1.0f > item->level) ? 1 : 0;
    guest_return(0);
}

/* 0x0005A280: the game clock in seconds: the millisecond counter at
 * (*0x00250AA0)->+0x28 (read through the getter 0x000D8330), converted as
 * unsigned (fild, plus 2^32 when the sign bit is set) and times 0.001, on
 * the x87. Returned in ST0. */
static double clock_seconds(void)
{
    int32_t ms = (int32_t)clock_milliseconds();
    double t = (double)ms;
    if (ms < 0)
        t = x87_add(t, 4294967296.0);
    return x87_round(t * (double)0.001f);
}

void objects_glue_clock_seconds(void)
{
    double t = clock_seconds();
    guest_return(0);
    guest_return_st0(t);
}

/* ------------------------------------------- batch 20: a quad buffer */

/* A global buffer of 40-byte vertices (base *0x00270904, count *0x0027090C)
 * that quads are appended to, four vertices at a time. A vertex holds a
 * position, a texture coordinate, a colour as three words plus a scaled
 * fourth (alpha times *0x0024B070), and a byte flag (1 for the first two
 * vertices of a quad, 0 for the others). Without texture coordinates a
 * static default set is used: {0,0}, {1,0}, {0,1}, {1,1} in the order the
 * table holds them, filled in on first use (guard bit 1 of 0x00270930). */
#define QUAD_BUFFER_BASE   0x00270904u
#define QUAD_BUFFER_COUNT  0x0027090Cu
#define QUAD_DEFAULT_UV    0x00270910u
#define QUAD_DEFAULT_GUARD 0x00270930u
#define QUAD_ALPHA_SCALE   0x0024B070u

typedef struct { uint32_t rgb[3]; float alpha; } QuadColour;
typedef struct { uint32_t u, v; } QuadUV;

typedef struct {
    uint32_t pos[3];             /* +0x00 */
    uint32_t uv[2];              /* +0x0C */
    uint32_t colour[3];          /* +0x14 */
    float    alpha;              /* +0x20: scaled */
    uint8_t  first_pair;         /* +0x24 */
    uint8_t  pad[3];
} QuadVertex;

static const uint32_t k_default_uv[8] = {
    0, 0, 0x3F800000u, 0, 0, 0x3F800000u, 0x3F800000u, 0x3F800000u,
};

/* 0x000B0DD0: append the quad p0..p3 (ecx, edx, then two arguments) with
 * colours c0..c3 and texture coordinates uv (8 floats, or 0 for the
 * default). Returns the first vertex written. */
static uint32_t quad_buffer_add(uint32_t p0, uint32_t p1, uint32_t p2, uint32_t p3,
                                const uint32_t c[4], uint32_t uv)
{
    uint32_t index, first;
    if (!uv) {
        if (!(*GUEST(uint8_t, QUAD_DEFAULT_GUARD) & 1)) {
            GUEST_U32(QUAD_DEFAULT_GUARD) |= 1;
            for (int i = 0; i < 8; i++) GUEST(uint32_t, QUAD_DEFAULT_UV)[i] = k_default_uv[i];
        }
        uv = QUAD_DEFAULT_UV;
    }
    index = GUEST_U32(QUAD_BUFFER_COUNT);
    first = GUEST_U32(QUAD_BUFFER_BASE) + index * (uint32_t)sizeof(QuadVertex);
    {
        const uint32_t pos[4] = { p0, p1, p2, p3 };
        const QuadUV *uvs = GUEST(const QuadUV, uv);
        float scale = *GUEST(float, QUAD_ALPHA_SCALE);
        for (int k = 0; k < 4; k++) {
            QuadVertex *v = &GUEST(QuadVertex, first)[k];
            const QuadColour *col = GUEST(const QuadColour, c[k]);
            const uint32_t *p = GUEST(const uint32_t, pos[k]);
            for (int i = 0; i < 3; i++) v->colour[i] = col->rgb[i];
            v->first_pair = k < 2;
            v->alpha = (float)x87_round((double)scale * col->alpha);
            v->uv[0] = uvs[k].u;
            v->uv[1] = uvs[k].v;
            for (int i = 0; i < 3; i++) v->pos[i] = p[i];
        }
    }
    GUEST_U32(QUAD_BUFFER_COUNT) = index + 4;
    return first;
}

void objects_glue_quad_buffer_add(void)
{
    uint32_t c[4] = { guest_arg(2), guest_arg(3), guest_arg(4), guest_arg(5) };
    g_eax = quad_buffer_add(g_ecx, g_edx, guest_arg(0), guest_arg(1), c, guest_arg(6));
    guest_return(0x1C);
}

int objects_writes_quad_buffer(GuestRange *out, int max)
{
    if (max < 3) return -1;
    out[0].va = GUEST_U32(QUAD_BUFFER_BASE) + 40u * GUEST_U32(QUAD_BUFFER_COUNT); out[0].len = 160;
    out[1].va = QUAD_BUFFER_COUNT; out[1].len = 4;
    out[2].va = QUAD_DEFAULT_UV;   out[2].len = 0x24;     /* the table and its guard */
    return 3;
}

/* 0x000B1020: the same with one colour for all four vertices. Arguments
 * p2, p3, colour, uv. */
void objects_glue_quad_buffer_add_1colour(void)
{
    uint32_t c[4] = { guest_arg(2), guest_arg(2), guest_arg(2), guest_arg(2) };
    g_eax = quad_buffer_add(g_ecx, g_edx, guest_arg(0), guest_arg(1), c, guest_arg(3));
    guest_return(0x10);
}

/* 0x000B0DB0: set the global alpha scale that quad_buffer_add multiplies each
 * vertex alpha by (the float at QUAD_ALPHA_SCALE). */
static void quad_alpha_scale_set(float scale) { *GUEST(float, QUAD_ALPHA_SCALE) = scale; }

/* Stdcall, ret 4: one stack argument, the float's bits. eax on return is that
 * argument (the original's `mov eax, [esp + 4]`), kept. */
void objects_glue_quad_alpha_scale_set(void)
{
    uint32_t bits = guest_arg(0);
    float scale;
    memcpy(&scale, &bits, 4);
    quad_alpha_scale_set(scale);
    g_eax = bits;
    guest_return(4);
}

int objects_writes_quad_alpha_scale(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, QUAD_ALPHA_SCALE, 4);
}

/* ------------------------------------------- batch 20: keyframe curves */

/* A curve: 8-byte keys {int16 time, pad, float value} (+0x00 pointer,
 * +0x04 count). Key times are in ticks of *0x00232960 seconds. */
#define CURVE_TICK 0x00232960u

typedef struct { int16_t time; uint16_t pad; float value; } CurveKey;
typedef struct { uint32_t keys; int32_t count; } Curve;     /* CurveKey[count] */

/* 0x000CE130: the curve's value at time t, searching from key `start`:
 * the first key j >= start with T(j-1) <= t < T(j) (both compares false
 * for a NaN), then linear interpolation between keys j-1 and j:
 *   ((t - T0) / (T1 - T0)) * (v1 - v0) + v0      (single precision)
 * When no key qualifies (j reaches the count), the last key's value is
 * copied as is. The original unrolls the search four keys at a time; it
 * visits the same keys in the same order. *out = the value; eax = j. */
static int32_t curve_sample(const Curve *curve, float t, int32_t start, float *out)
{
    const CurveKey *k = GUEST(CurveKey, curve->keys);
    int32_t n = curve->count, j;
    float tick = *GUEST(float, CURVE_TICK);
    for (j = start; j < n; j++)
        if (t >= (float)k[j - 1].time * tick && (float)k[j].time * tick > t)
            break;
    if (j == n) {
        memcpy(out, &k[n - 1].value, 4);
    } else {
        float v0 = k[j - 1].value, t0 = (float)k[j - 1].time * tick;
        float t1 = (float)k[j].time * tick;
        *out = ((t - t0) / (t1 - t0)) * (k[j].value - v0) + v0;
    }
    return j;
}

void objects_glue_curve_sample(void)
{
    g_eax = (uint32_t)curve_sample(GUEST(Curve, g_ecx), *GUEST(float, g_esp + 4), (int32_t)guest_arg(2),
                                   GUEST(float, guest_arg(1)));
    guest_return(12);
}

int objects_writes_arg1_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(1); out[0].len = 4; return 1; }

/* 0x00121140: integrate a velocity v (argument 2) by dt (argument 1) with
 * the body's acceleration (+0x04 -> +0x10): v += a dt; then, if |v|^2 is
 * above the square of the body's speed cap (+0x0C), damp it: v += v *
 * -(dt * drag) (drag +0x08). Both steps are vec3_add_scaled, the length
 * vec3_length_sq, called the original's way, so eax ends as theirs does,
 * with the x87 status word of the compare and al = 1. Pops four
 * arguments. */
void objects_glue_velocity_step(void)
{
    uint32_t body = GUEST_U32(g_ecx + 4), dt_bits = guest_arg(0), v = guest_arg(1);
    float cap = *GUEST(float, body + 0x0C);
    float cap2 = (float)x87_round((double)cap * cap);
    uint32_t eax;
    double len2;
    uint32_t a1[1] = { dt_bits };
    g_eax = dt_bits;                                          /* mov eax, [esp + 8] */
    guest_call(0x000D4B10u, v, body + 0x10, 1, a1);           /* v += a * dt */
    eax = guest_call(0x000D4EA0u, v, g_edx, 0, NULL);         /* |v|^2 in ST0 */
    len2 = guest_pop_st0();
    x87_compare(len2, cap2);
    eax = (eax & 0xFFFF0000u) | x87_status_word();            /* fnstsw ax */
    g_eax = eax;                                              /* the callee below keeps it */
    if (!(eax & ((X87_C0 | X87_C3)))) {                       /* |v|^2 > cap^2 */
        float dt, drag = *GUEST(float, body + 8), s;
        memcpy(&dt, &dt_bits, 4);
        s = (float)-x87_round((double)dt * drag);
        {
            uint32_t a2[1];
            memcpy(&a2[0], &s, 4);
            eax = guest_call(0x000D4B10u, v, v, 1, a2);
        }
    }
    g_eax = (eax & ~0xFFu) | 1;
    guest_return(16);
}

int objects_writes_arg1_vec3(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(1); out[0].len = 12; return 1; }

/* 0x000CFB60: destructor of the 0x00232A14 class: the vtable is reset, the object is
 * released from the manager (global 0x002789A8; the routine at 0x000D2260, not readable
 * yet, clears the manager's slots that hold it), and the object it points at (+4) is
 * detached: its link (+0x3C) cleared, its flags (+0x46) get 0x0004 set and 0x0100
 * cleared, and this class forgets it. */
#define OBJECT_MANAGER_GLOBAL_VA 0x002789A8u
#define MANAGER_RELEASE_VA 0x000D2260u
#define DETACH_FLAG_SET 0x0004u
#define DETACH_FLAG_CLEARED 0x0100u

typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t link;              /* +0x3C */
    uint8_t  unknown_0x40[6];
    uint16_t flags;             /* +0x46 */
} LinkedObject;
_Static_assert(offsetof(LinkedObject, link) == 0x3C, "LinkedObject layout");
_Static_assert(offsetof(LinkedObject, flags) == 0x46, "LinkedObject layout");

/* returns the object that was linked (0 if none) */
static uint32_t destroy_232a14(Object232A14 *o, uint32_t self)
{
    uint32_t linked;
    o->vtable = OBJECT_232A14_VTABLE;
    guest_thiscall(MANAGER_RELEASE_VA, GUEST_U32(OBJECT_MANAGER_GLOBAL_VA), 1, &self);
    linked = o->field_0x04;
    if (linked) {
        LinkedObject *l = GUEST(LinkedObject, linked);
        l->link = 0;
        l->flags = (uint16_t)((l->flags & ~DETACH_FLAG_CLEARED) | DETACH_FLAG_SET);
        o->field_0x04 = 0;
    }
    return linked;
}

/* thiscall, no arguments; eax ends as the object that was linked (0 if none) */
void objects_glue_destroy_232a14(void)
{
    uint32_t self = g_ecx;
    g_eax = destroy_232a14(GUEST(Object232A14, self), self);
    guest_return(0);
}

int objects_writes_destroy_232a14(GuestRange *out, int max)
{
    uint32_t manager = GUEST_U32(OBJECT_MANAGER_GLOBAL_VA);
    uint32_t linked = GUEST(const Object232A14, g_ecx)->field_0x04;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Object232A14));
    n = add_write_range(out, max, n, manager, 3 * sizeof(uint32_t));
    if (linked)
        n = add_write_range(out, max, n, linked + (uint32_t)offsetof(LinkedObject, link),
                            (uint32_t)(sizeof(LinkedObject) - offsetof(LinkedObject, link)));
    return n;
}

/* 0x00107E80: look up a value held by an object: its own helper (+0x28) says it at +0x80;
 * without a helper the object's first field (an owner) is asked for its sub-object
 * (0x000E2850, not readable yet; asked for 0) and that one's value (+0x38) is used. The
 * value is stored through the argument pointer and the answer is whether it is non-zero;
 * when nothing could be asked, nothing is stored and the answer is false. */
#define OWNER_SUB_OBJECT_VA 0x000E2850u

typedef struct { uint8_t unknown_0x00[0x80]; uint32_t value; } HelperWithValue;        /* +0x80 */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t value; } SubObjectWithValue;     /* +0x38 */
typedef struct {
    uint32_t owner;             /* +0x00 */
    uint8_t  unknown_0x04[0x24];
    uint32_t helper;            /* +0x28 */
} ObjectWithHelper;
_Static_assert(offsetof(HelperWithValue, value) == 0x80, "HelperWithValue layout");
_Static_assert(offsetof(SubObjectWithValue, value) == 0x38, "SubObjectWithValue layout");
_Static_assert(offsetof(ObjectWithHelper, helper) == 0x28, "ObjectWithHelper layout");

/* returns whether a value was found; the value goes to *value_out */
static bool helper_value(const ObjectWithHelper *o, uint32_t *value_out)
{
    if (o->helper) {
        *value_out = GUEST(const HelperWithValue, o->helper)->value;
    } else {
        const uint32_t zero = 0;
        uint32_t sub_object = guest_thiscall(OWNER_SUB_OBJECT_VA, o->owner, 1, &zero);
        if (!sub_object)
            return false;
        *value_out = GUEST(const SubObjectWithValue, sub_object)->value;
    }
    return true;
}

/* thiscall, one argument (where to store the value); eax = the value with its low byte
 * replaced by the answer (non-zero), or 0 when nothing could be asked */
void objects_glue_helper_value(void)
{
    uint32_t out = guest_arg(0), value;
    bool found = helper_value(GUEST(const ObjectWithHelper, g_ecx), &value);
    if (found)
        *GUEST(uint32_t, out) = value;
    g_eax = found ? ((value & ~0xFFu) | (value != 0 ? 1u : 0u)) : 0u;
    guest_return(4);
}

int objects_writes_helper_value(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
}

/* 0x001083F0: a total over three dword fields of the object's helper (+0x28):
 * +0x7C + +0x74 + +0x6C; without a helper, the same kind of total over the
 * sub-object the owner (+0x00) gives (asked for 0, as in helper_value):
 * +0x34 + +0x2C + +0x24; 0 when there is none. Wrapping 32-bit sums, added in
 * that order. What the fields count is not known. */
typedef struct {
    uint8_t  unknown_0x00[0x6C];
    uint32_t term_0x6C;
    uint8_t  unknown_0x70[4];
    uint32_t term_0x74;
    uint8_t  unknown_0x78[4];
    uint32_t term_0x7C;
} HelperTerms;
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t term_0x24;
    uint8_t  unknown_0x28[4];
    uint32_t term_0x2C;
    uint8_t  unknown_0x30[4];
    uint32_t term_0x34;
} SubObjectTerms;
_Static_assert(offsetof(HelperTerms, term_0x7C) == 0x7C, "HelperTerms layout");
_Static_assert(offsetof(SubObjectTerms, term_0x34) == 0x34, "SubObjectTerms layout");

static uint32_t helper_terms_total(const ObjectWithHelper *o)
{
    if (o->helper) {
        const HelperTerms *h = GUEST(const HelperTerms, o->helper);
        return (h->term_0x7C + h->term_0x74) + h->term_0x6C;
    } else {
        const uint32_t zero = 0;
        uint32_t sub_object = guest_thiscall(OWNER_SUB_OBJECT_VA, o->owner, 1, &zero);
        const SubObjectTerms *s = GUEST(const SubObjectTerms, sub_object);
        return sub_object ? (s->term_0x34 + s->term_0x2C) + s->term_0x24 : 0u;
    }
}

void objects_glue_helper_terms_total(void)
{
    g_eax = helper_terms_total(GUEST(const ObjectWithHelper, g_ecx));
    guest_return(0);
}

/* 0x00104760: pass a two-argument call on to the object this one holds (+0x00),
 * if it holds one (0x0011BC60, not readable yet: it sets that object's +0x9C and
 * +0xB4 from the arguments and passes them on to its part at +0xA0, which
 * records them, and on some paths uses the argument slots themselves as
 * scratch). The original tail-jumps, so the glue does too: the callee must work
 * on the caller's own argument slots and pop them. Without a held object it
 * only pops them. */
#define HELD_OBJECT_CALL_VA 0x0011BC60u

typedef struct { uint32_t held_va; } HoldsObject;

static uint32_t held_object(const HoldsObject *o) { return o->held_va; }

void objects_glue_forward_to_held_object(void)
{
    uint32_t held = held_object(GUEST(const HoldsObject, g_ecx));
    if (!held) {
        guest_return(8);
        return;
    }
    /* the callee uses its argument slots as scratch: a real tail jump, its `ret 8` pops */
    guest_tail_jump(HELD_OBJECT_CALL_VA, held);
}

/* What the held object's call (0x0011BC60 and the part routine 0x0011AEC0 it
 * goes on to) may write: the held object's two fields, its part's source
 * pointer and 0x44-byte current entry, one byte in each of the part's items
 * (as many as it counts), and both argument slots. */
typedef struct {
    uint8_t  unknown_0x00[0x9C];
    uint32_t value_0x9C;
    uint32_t part_va;            /* +0xA0 */
    uint8_t  unknown_0xA4[0x10];
    uint32_t value_0xB4;
} HeldObject;
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t source_va;          /* +0x14 */
    uint8_t  unknown_0x18[0x58];
    uint8_t  entry[0x44];        /* +0x70 */
    uint8_t  unknown_0xB4[0x14];
    int32_t  item_count;         /* +0xC8 */
    uint32_t unknown_0xCC;
    uint32_t items_va;           /* +0xD0  uint32_t[item_count], each an object with a flag byte at +0x40 */
} HeldPart;
_Static_assert(offsetof(HeldObject, value_0xB4) == 0xB4, "HeldObject layout");
_Static_assert(offsetof(HeldPart, entry) == 0x70, "HeldPart layout");
_Static_assert(offsetof(HeldPart, items_va) == 0xD0, "HeldPart layout");
#define PART_ITEM_FLAG_OFFSET 0x40u

int objects_writes_forward_to_held_object(GuestRange *out, int max)
{
    uint32_t held = GUEST(const HoldsObject, g_ecx)->held_va, part_va;
    const HeldPart *part;
    int n;
    if (!held)
        return 0;
    n = add_write_range(out, max, 0, held + offsetof(HeldObject, value_0x9C), sizeof(uint32_t));
    n = add_write_range(out, max, n, held + offsetof(HeldObject, value_0xB4), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_esp + 4u, 8);
    part_va = GUEST(const HeldObject, held)->part_va;
    if (!part_va)
        return n;
    part = GUEST(const HeldPart, part_va);
    n = add_write_range(out, max, n, part_va + offsetof(HeldPart, source_va), sizeof(uint32_t));
    n = add_write_range(out, max, n, part_va + offsetof(HeldPart, entry), sizeof(part->entry));
    for (int32_t i = 0; i < part->item_count && n >= 0; i++)
        n = add_write_range(out, max, n, GUEST_U32(part->items_va + 4u * (uint32_t)i) + PART_ITEM_FLAG_OFFSET, 1);
    return n;
}

/* 0x000E2850: an object's part (+0x18) of a given kind: the part itself when its kind
 * is `kind`; when it is a wrapper (kind 7), the part it wraps (+0x20) if that one is of
 * `kind`; otherwise none (0). Called as the "ask the owner for its sub-object" of
 * helper_value and its neighbours. */
#define PART_KIND_WRAPPER 7u

typedef struct { uint8_t unknown_0x00[0x10]; uint32_t kind; uint8_t unknown_0x14[0x0C]; uint32_t wrapped; } KindedPart;   /* +0x10, +0x20 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t part; } ObjectWithPart;                                          /* +0x18 */
_Static_assert(offsetof(KindedPart, wrapped) == 0x20, "KindedPart layout");
_Static_assert(offsetof(ObjectWithPart, part) == 0x18, "ObjectWithPart layout");

static uint32_t part_of_kind(const ObjectWithPart *o, uint32_t kind)
{
    const KindedPart *part;
    if (!o->part)
        return 0;
    part = GUEST(const KindedPart, o->part);
    if (part->kind == kind)
        return o->part;
    if (part->kind != PART_KIND_WRAPPER)
        return 0;
    return GUEST(const KindedPart, part->wrapped)->kind == kind ? part->wrapped : 0;
}

/* thiscall, one argument (the kind); eax = the matching part or 0 */
void objects_glue_part_of_kind(void)
{
    g_eax = part_of_kind(GUEST(const ObjectWithPart, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x00086540: colour the parts of a source's objects from one of its elements. The object's
 * holder (+0x168) has a source (+0x28), a list of elements; the first element tagged
 * ELEMENT_TAG_TINT supplies a position (+0x5C). The position, times 7 and limited to 0..1 per
 * component (SSE, single precision), is written to the colour (+0x1C) of the tint part
 * (kind 6, see part_of_kind) of every object in the source's chain -- except in a part tagged
 * PART_TAG_RAW, which gets the position's own bits. Nothing when no element is tagged. */
#define ELEMENT_COUNT_VA   0x00108070u   /* thiscall: how many elements the source has */
#define ELEMENT_AT_VA      0x001080D0u   /* thiscall (index): the element */
#define ELEMENT_TAG_TINT   0x838035C8u
#define PART_TAG_RAW       0x68B8FF48u
#define PART_KIND_TINT     6u
#define TINT_SCALE         7.0f
#define TINT_MIN           0.0f
#define TINT_MAX           1.0f
#define VEC3_COMPONENTS    3

typedef struct { uint8_t unknown_0x00[0x168]; uint32_t holder; } HasHolder;               /* +0x168 */
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t source; } HasSource;                /* +0x28 */
typedef struct { uint32_t owner; } TintSource;                                             /* +0x00 */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t first; } ChainOwner;                /* +0x0C */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t next; } ChainLink;                  /* +0x10 */
typedef struct { uint8_t unknown_0x00[4]; uint32_t tag; uint8_t unknown_0x08[0x5C - 8]; float position[VEC3_COMPONENTS]; } TintElement;
typedef struct { uint8_t unknown_0x00[4]; uint32_t tag; uint8_t unknown_0x08[0x1C - 8]; uint32_t colour[VEC3_COMPONENTS]; } TintPart;
_Static_assert(offsetof(HasHolder, holder) == 0x168, "HasHolder layout");
_Static_assert(offsetof(HasSource, source) == 0x28, "HasSource layout");
_Static_assert(offsetof(ChainOwner, first) == 0x0C, "ChainOwner layout");
_Static_assert(offsetof(ChainLink, next) == 0x10, "ChainLink layout");
_Static_assert(offsetof(TintElement, position) == 0x5C, "TintElement layout");
_Static_assert(offsetof(TintPart, colour) == 0x1C, "TintPart layout");

static uint32_t tint_chain_first(uint32_t source_va)
{
    return GUEST(const ChainOwner, GUEST(const TintSource, source_va)->owner)->first;
}

static uint32_t tint_source(uint32_t self)
{
    return GUEST(const HasSource, GUEST(const HasHolder, self)->holder)->source;
}

static void tint_parts_from_element(uint32_t self)
{
    uint32_t source = tint_source(self);
    const TintElement *element;
    float tint[VEC3_COMPONENTS];
    int32_t i = 0, count = (int32_t)guest_thiscall(ELEMENT_COUNT_VA, source, 0, NULL);

    if (count <= 0)
        return;
    for (;;) {
        uint32_t index = (uint32_t)i;
        element = GUEST(const TintElement, guest_thiscall(ELEMENT_AT_VA, source, 1, &index));
        if (element->tag == ELEMENT_TAG_TINT)
            break;
        i++;
        count = (int32_t)guest_thiscall(ELEMENT_COUNT_VA, source, 0, NULL);
        if (!(i < count))
            return;
    }
    for (int c = 0; c < VEC3_COMPONENTS; c++) {
        float v = element->position[c] * TINT_SCALE;
        v = v > TINT_MIN ? v : TINT_MIN;
        tint[c] = v > TINT_MAX ? TINT_MAX : v;
    }
    for (uint32_t node = tint_chain_first(source); node; node = GUEST(const ChainLink, node)->next) {
        uint32_t part_va = part_of_kind(GUEST(const ObjectWithPart, node), PART_KIND_TINT);
        TintPart *part = GUEST(TintPart, part_va);
        if (!part_va)
            continue;
        for (int c = 0; c < VEC3_COMPONENTS; c++)
            memcpy(&part->colour[c], part->tag == PART_TAG_RAW ? &element->position[c] : &tint[c],
                   sizeof part->colour[c]);
    }
}

/* thiscall, no arguments; ret. The result register is residue (the caller ignores it): left. */
void objects_glue_tint_parts_from_element(void)
{
    tint_parts_from_element(g_ecx);
    guest_return(0);
}

/* the colour of the tint part of every object in the source's chain (read-only walk) */
int objects_writes_tint_parts_from_element(GuestRange *out, int max)
{
    int n = 0;
    for (uint32_t node = tint_chain_first(tint_source(g_ecx)); node && n >= 0;
         node = GUEST(const ChainLink, node)->next) {
        uint32_t part_va = part_of_kind(GUEST(const ObjectWithPart, node), PART_KIND_TINT);
        if (part_va)
            n = add_write_range(out, max, n, part_va + (uint32_t)offsetof(TintPart, colour), sizeof(((TintPart *)0)->colour));
    }
    return n;
}

/* 0x000D0A90: the object manager (the global at 0x002789A8). */
static uint32_t object_manager(void) { return GUEST_U32(OBJECT_MANAGER_GLOBAL_VA); }

void objects_glue_object_manager(void) { g_eax = object_manager(); guest_return(0); }

/* 0x000CB260: copy a value from the object at +0x1C4 into +0x1C0. That object's part
 * (+0x18, see part_of_kind) decides: for a part of kind 1 or 10 the value is the object's
 * own +0x1C field; for a wrapper (kind 7) whose wrapped part is of kind 1 or 10 it is the
 * +0x40 field of the object that +0x1C field points to; otherwise 0. Always true. */
#define PART_KIND_FIRST   1u
#define PART_KIND_SECOND  10u

typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t part;               /* +0x18  KindedPart * */
    uint32_t link;               /* +0x1C */
} ObjectWithPartAndLink;
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t value; } LinkedValue;   /* +0x40 */
typedef struct {
    uint8_t  unknown_0x00[0x1C0];
    uint32_t value;              /* +0x1C0 */
    uint32_t source;             /* +0x1C4  ObjectWithPartAndLink * */
} ObjectWithSource;
_Static_assert(offsetof(ObjectWithPartAndLink, link) == 0x1C, "ObjectWithPartAndLink layout");
_Static_assert(offsetof(LinkedValue, value) == 0x40, "LinkedValue layout");
_Static_assert(offsetof(ObjectWithSource, source) == 0x1C4, "ObjectWithSource layout");

static bool part_kind_is_handled(uint32_t kind) { return kind == PART_KIND_FIRST || kind == PART_KIND_SECOND; }

static void take_value_from_source(ObjectWithSource *o)
{
    const ObjectWithPartAndLink *src = GUEST(const ObjectWithPartAndLink, o->source);
    const KindedPart *part = GUEST(const KindedPart, src->part);

    if (part->kind == PART_KIND_WRAPPER)
        o->value = part_kind_is_handled(GUEST(const KindedPart, part->wrapped)->kind)
                       ? GUEST(const LinkedValue, src->link)->value : 0;
    else
        o->value = part_kind_is_handled(part->kind) ? src->link : 0;
}

/* thiscall, no arguments; al = 1 (the rest of eax is whatever the original left, unread) */
void objects_glue_take_value_from_source(void)
{
    take_value_from_source(GUEST(ObjectWithSource, g_ecx));
    g_eax = (g_eax & ~0xFFu) | 1u;
    guest_return(0);
}

int objects_writes_take_value_from_source(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ObjectWithSource, value), sizeof(uint32_t));
}

/* 0x00080E50: which of an object's clip names to use (the values are the type record's
 * +0x2D8 and +0x2DC, a plain one and one for when the linked object has its +0x2C set).
 *   - when the object has its +0x2FC set: the plain one;
 *   - otherwise, if its state's entry (+0x58) names a key (+0x3C) that the record's table
 *     (+0x3B8: a count, then 20-byte entries keyed by their first dword) has: that entry's
 *     +0x08 when the linked object is active (linked_flag_2c's two conditions) and +0x08
 *     is set; else, when linked_flag_2c is false, the entry's +0x04 if set;
 *   - otherwise the +0x2DC one when the state's linked object (+0x4C) has +0x2C set, else
 *     the plain one. */
typedef struct { uint32_t key; uint32_t field_0x04; uint32_t field_0x08; uint8_t unknown_0x0C[8]; } ClipEntry;
typedef struct { int32_t count; ClipEntry entry[]; } ClipEntryTable;
typedef struct {
    uint8_t  unknown_0x00[0x2D8];
    uint32_t clip_plain;         /* +0x2D8 */
    uint32_t clip_linked;        /* +0x2DC */
    uint8_t  unknown_0x2E0[0x3B8 - 0x2E0];
    uint32_t entries;            /* +0x3B8  ClipEntryTable * */
} ClipRecord;
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t key; } ClipKeyRef;                       /* +0x3C */
typedef struct {
    uint8_t  unknown_0x00[0x4C];
    uint32_t linked;             /* +0x4C  Linked4C * */
    uint8_t  unknown_0x50[8];
    uint32_t key_ref;            /* +0x58  ClipKeyRef * */
} ClipState;
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t record;             /* +0x1C  ClipRecord * */
    uint8_t  unknown_0x20[0x138 - 0x20];
    uint32_t state;              /* +0x138  ClipState * */
    uint8_t  unknown_0x13C[0x2FC - 0x13C];
    uint32_t field_0x2FC;        /* +0x2FC */
} ClipOwner;
_Static_assert(offsetof(ClipEntry, field_0x08) == 0x08 && sizeof(ClipEntry) == 0x14, "ClipEntry layout");
_Static_assert(offsetof(ClipRecord, entries) == 0x3B8, "ClipRecord layout");
_Static_assert(offsetof(ClipKeyRef, key) == 0x3C, "ClipKeyRef layout");
_Static_assert(offsetof(ClipState, key_ref) == 0x58, "ClipState layout");
_Static_assert(offsetof(ClipOwner, field_0x2FC) == 0x2FC, "ClipOwner layout");

static bool linked_is_active(const ClipState *s)
{
    return s->linked && GUEST(const Linked4C, s->linked)->field_0x2C != 0;
}

static uint32_t clip_for_state(const ClipOwner *o, uint32_t self_va)
{
    const ClipRecord *record = GUEST(const ClipRecord, o->record);
    const ClipState *state = GUEST(const ClipState, o->state);

    if (o->field_0x2FC)
        return record->clip_plain;
    if (state->key_ref) {
        const ClipEntryTable *table = GUEST(const ClipEntryTable, record->entries);
        uint32_t key = GUEST(const ClipKeyRef, state->key_ref)->key;
        for (int32_t i = 0; i < table->count; i++) {
            if (table->entry[i].key != key)
                continue;
            if (linked_is_active(state) && table->entry[i].field_0x08)
                return table->entry[i].field_0x08;
            if (!linked_flag_2c(GUEST(const HasLink138, self_va)) && table->entry[i].field_0x04)
                return table->entry[i].field_0x04;
            break;
        }
    }
    return linked_is_active(state) ? record->clip_linked : record->clip_plain;
}

/* thiscall, no arguments; eax = the clip name */
void objects_glue_clip_for_state(void)
{
    g_eax = clip_for_state(GUEST(const ClipOwner, g_ecx), g_ecx);
    guest_return(0);
}

/* 0x00111AF0: copies the object's optional record (at +0x20) into the caller's, when the
 * object has one (a flag byte at +0x18). Returns whether it copied. */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint8_t  has_record;
    uint8_t  unknown_0x19[7];
    Record38 record;
} OptionalRecordOwner;
_Static_assert(offsetof(OptionalRecordOwner, record) == 0x20, "OptionalRecordOwner layout");

static bool optional_record_copy(const OptionalRecordOwner *o, Record38 *dst)
{
    if (!o->has_record)
        return false;
    record38_copy(dst, &o->record);
    return true;
}

/* thiscall, (destination record); al = whether it copied (callers read al only) */
void objects_glue_optional_record_copy(void)
{
    bool copied = optional_record_copy(GUEST(const OptionalRecordOwner, g_ecx),
                                       GUEST(Record38, guest_arg(0)));
    g_eax = (g_eax & ~0xFFu) | (copied ? 1u : 0u);
    guest_return(4);
}

/* the destination record, when the object has one to copy */
int objects_writes_optional_record_copy(GuestRange *out, int max)
{
    if (!GUEST(const OptionalRecordOwner, g_ecx)->has_record)
        return 0;
    return add_write_range(out, max, 0, guest_arg(0), sizeof(Record38));
}

/* 0x0003BF50: either copies the pending value (+0x18) into the current one (+0x10),
 * when the object is not flagged (bit 0 of the byte at +0x28) and the argument is 0; or
 * clears the byte at +4 and, if the object points at a target (+0x0C), marks the
 * target (clear flag bit 8, set bit 2: flags_46_update). Returns the pending value in
 * the first case, the target (0 for none) in the second. */
typedef struct {
    uint8_t  unknown_0x00[4];
    uint8_t  field_0x04;
    uint8_t  unknown_0x05[3];
    Handle4  target_ref;             /* +0x08, the target at +0x0C */
    uint32_t current;                /* +0x10 */
    uint8_t  unknown_0x14[4];
    uint32_t pending;                /* +0x18 */
    uint8_t  unknown_0x1C[0x0C];
    uint8_t  flags;                  /* +0x28 */
} TargetedValueOwner;
_Static_assert(offsetof(TargetedValueOwner, target_ref) == 0x08, "TargetedValueOwner layout");
_Static_assert(offsetof(TargetedValueOwner, flags) == 0x28, "TargetedValueOwner layout");

static uint32_t value_commit_or_release(TargetedValueOwner *o, bool argument)
{
    if (!(o->flags & 1u) && !argument) {
        o->current = o->pending;
        return o->pending;
    }
    o->field_0x04 = 0;
    if (o->target_ref.target)
        flags_46_update(&o->target_ref);
    return o->target_ref.target;
}

/* thiscall, (flag byte); eax = the value returned above */
void objects_glue_value_commit_or_release(void)
{
    g_eax = value_commit_or_release(GUEST(TargetedValueOwner, g_ecx), (uint8_t)guest_arg(0) != 0);
    guest_return(4);
}

int objects_writes_value_commit_or_release(GuestRange *out, int max)
{
    const TargetedValueOwner *o = GUEST(const TargetedValueOwner, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(TargetedValueOwner));
    if (o->target_ref.target)
        n = add_write_range(out, max, n, o->target_ref.target + (uint32_t)offsetof(HandleTarget, flags),
                            sizeof(uint16_t));
    return n;
}

/* 0x00021E10: a group of nodes: the group's own node takes the 0x20 flag off (when the
 * argument is nonzero and the node has it) or puts it on (when the argument is zero and it
 * does not), noting the change in the group's flags (+0x4C, bit 3). Then, whatever the
 * argument, every member node gets the 0x20 flag (kept). Returns how many members it
 * visited: the member count, or 0 when it is not above zero. */
#define NODE_FLAG_20          0x20u
#define GROUP_FLAG_CHANGED    0x08u

typedef struct {
    uint32_t node;               /* +0x00  TreeNode * */
    uint8_t  unknown_0x04[0x14];
    int32_t  member_count;       /* +0x18 */
    uint8_t  unknown_0x1C[0x04];
    uint32_t members;            /* +0x20  TreeNode *[member_count] */
    uint8_t  unknown_0x24[0x28];
    uint32_t flags;              /* +0x4C */
} NodeGroup;
_Static_assert(offsetof(NodeGroup, member_count) == 0x18, "NodeGroup layout");
_Static_assert(offsetof(NodeGroup, members) == 0x20, "NodeGroup layout");
_Static_assert(offsetof(NodeGroup, flags) == 0x4C, "NodeGroup layout");

static int32_t node_group_set_flag20(NodeGroup *g, bool clear)
{
    TreeNode *node = GUEST(TreeNode, g->node);
    int32_t i;
    if (clear ? (node->flags & NODE_FLAG_20) : !(node->flags & NODE_FLAG_20)) {
        node->flags = clear ? node->flags & ~NODE_FLAG_20 : node->flags | NODE_FLAG_20;
        g->flags |= GROUP_FLAG_CHANGED;
    }
    for (i = 0; i < g->member_count; i++)
        GUEST(TreeNode, GUEST(const uint32_t, g->members)[i])->flags |= NODE_FLAG_20;
    return i;
}

/* thiscall, (byte: nonzero clears the flag); ret 4; eax = members visited */
void objects_glue_node_group_set_flag20(void)
{
    g_eax = (uint32_t)node_group_set_flag20(GUEST(NodeGroup, g_ecx), (guest_arg(0) & 0xFFu) != 0);
    guest_return(4);
}

int objects_writes_node_group_set_flag20(GuestRange *out, int max)
{
    const NodeGroup *g = GUEST(const NodeGroup, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(NodeGroup, flags), sizeof g->flags);
    n = add_write_range(out, max, n, g->node + (uint32_t)offsetof(TreeNode, flags), sizeof(uint32_t));
    for (int32_t i = 0; i < g->member_count && n >= 0; i++)
        n = add_write_range(out, max, n, GUEST(const uint32_t, g->members)[i] + (uint32_t)offsetof(TreeNode, flags),
                            sizeof(uint32_t));
    return n;
}

/* 0x000CB2C0: is the object backed by something in the big sink object (the global at
 * 0x002745B4, see animation.c)? Objects of kind 1 or 10 are looked up by their key (+0x04)
 * among the sink's 256 keys (find_in_table_2c04), and answer whether the sink's slot for
 * that index (the table at +0x3404) is set. A kind 7 object does the same when the object
 * at +0x20 is of kind 1 or 10, but when its key is not found answers from its own +0x58.
 * Any other kind says no. For kinds 1 and 10 a key that is not found is not checked: the
 * slot before the table is read (kept). */
#define SINK_GLOBAL_VA        0x002745B4u
#define KIND_PLAIN_A          1u
#define KIND_PLAIN_B          10u
#define KIND_WRAPPED          7u

typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t key;                /* +0x04 */
    uint8_t  unknown_0x08[8];
    uint32_t kind;               /* +0x10 */
    uint8_t  unknown_0x14[0x0C];
    uint32_t inner;              /* +0x20  KindedObject * */
    uint8_t  unknown_0x24[0x34];
    uint32_t backing;            /* +0x58 */
} KindedObject;
_Static_assert(offsetof(KindedObject, key) == 0x04, "KindedObject layout");
_Static_assert(offsetof(KindedObject, kind) == 0x10, "KindedObject layout");
_Static_assert(offsetof(KindedObject, inner) == 0x20, "KindedObject layout");
_Static_assert(offsetof(KindedObject, backing) == 0x58, "KindedObject layout");

/* the sink's slot table, with the dword before it (reached by an index of -1) */
typedef struct {
    uint8_t  unknown_0x00[0x3400];
    uint32_t slot_with_minus_one[1 + 256];   /* [0] is the dword before slot 0 */
} SinkSlots;
_Static_assert(offsetof(SinkSlots, slot_with_minus_one) == 0x3400, "SinkSlots layout");

static bool kind_is_plain(uint32_t kind) { return kind == KIND_PLAIN_A || kind == KIND_PLAIN_B; }

static bool object_has_sink_slot(const KindedObject *o)
{
    const Table2C04 *sink = GUEST(const Table2C04, GUEST_U32(SINK_GLOBAL_VA));
    bool wrapped = o->kind == KIND_WRAPPED;
    int32_t index;

    if (wrapped ? !kind_is_plain(GUEST(const KindedObject, o->inner)->kind) : !kind_is_plain(o->kind))
        return false;
    index = find_in_table_2c04(sink, o->key);
    if (wrapped && index == -1)
        return o->backing != 0;
    return GUEST(const SinkSlots, GUEST_U32(SINK_GLOBAL_VA))->slot_with_minus_one[index + 1] != 0;
}

/* thiscall, no arguments; al = the answer (callers test al only; the rest of eax is the table
 * index or the kind the original leaves behind) */
void objects_glue_object_has_sink_slot(void)
{
    bool has = object_has_sink_slot(GUEST(const KindedObject, g_ecx));
    g_eax = (g_eax & ~0xFFu) | (has ? 1u : 0u);
    guest_return(0);
}

/* 0x000F2C30: collect the objects in a rectangle of a grid. The grid has a cell array (16-bit
 * indices, row by row, 0xFFFF for an empty cell) and, per cell, a chain of links that hold
 * an object each. The rectangle is [x0, x1) by [y0, y1) (cell coordinates at +0x24..+0x30).
 * Every object met that does not yet carry flag 8 is appended to the output array, up to a
 * capacity, and flagged, so each is collected once. The count is stored through the second
 * argument; the walk stops where the output is full. The original keeps its column counter
 * in that argument's stack slot (kept: the glue leaves the last one there). Returns whether
 * the rectangle had any rows (and so used the counter). */
#define OBJECT_COLLECTED_FLAG  0x08u
#define GRID_CELL_EMPTY        0xFFFFu

typedef struct {
    uint16_t next;               /* +0x00  index of the next link in the cell, or 0xFFFF */
    uint8_t  unknown_0x02[6];
    uint32_t object;             /* +0x08  TreeNode * */
} GridLink;
_Static_assert(sizeof(GridLink) == 12, "GridLink size");
_Static_assert(offsetof(GridLink, object) == 0x08, "GridLink layout");

typedef struct {
    uint32_t links;              /* +0x00  GridLink[] */
    uint32_t cells;              /* +0x04  uint16_t[] */
    int32_t  width;              /* +0x08  cells per row */
    uint8_t  unknown_0x0C[0x18];
    int32_t  x0;                 /* +0x24 */
    int32_t  y0;                 /* +0x28 */
    int32_t  x1;                 /* +0x2C */
    int32_t  y1;                 /* +0x30 */
} ObjectGrid;
_Static_assert(offsetof(ObjectGrid, width) == 0x08, "ObjectGrid layout");
_Static_assert(offsetof(ObjectGrid, x0) == 0x24, "ObjectGrid layout");
_Static_assert(offsetof(ObjectGrid, y1) == 0x30, "ObjectGrid layout");

/* false: the collection stopped because the output was full */
static bool grid_cell_collect(const ObjectGrid *g, uint16_t first, uint32_t *objects, int32_t *count, int32_t capacity)
{
    uint16_t link_index = first;
    do {
        const GridLink *link = GUEST(const GridLink, g->links) + link_index;
        TreeNode *object = GUEST(TreeNode, link->object);
        link_index = link->next;
        if (!(object->flags & OBJECT_COLLECTED_FLAG)) {
            if (*count >= capacity)
                return false;
            objects[*count] = link->object;
            object->flags |= OBJECT_COLLECTED_FLAG;
            ++*count;
        }
    } while (link_index != GRID_CELL_EMPTY);
    return true;
}

static bool grid_collect_objects(const ObjectGrid *g, uint32_t *objects, int32_t *count, int32_t capacity,
                                 int32_t *column)
{
    *count = 0;
    if (!(g->y0 < g->y1))
        return false;
    for (int32_t y = g->y0; y < g->y1; y++) {
        int32_t x = g->x0;
        *column = x;
        while (x < g->x1) {
            uint16_t cell = GUEST(const uint16_t, g->cells)[g->width * y + x];
            if (cell != GRID_CELL_EMPTY && !grid_cell_collect(g, cell, objects, count, capacity))
                return true;
            x++;
            *column = x;
        }
    }
    return true;
}

/* thiscall, (output array, pointer to the count, capacity); ret 12. The result register is
 * whatever the walk leaves in it and no caller reads it: not compared (the row is RET_VOID). */
void objects_glue_grid_collect_objects(void)
{
    int32_t column = 0;
    bool ran = grid_collect_objects(GUEST(const ObjectGrid, g_ecx), GUEST(uint32_t, guest_arg(0)),
                                    GUEST(int32_t, guest_arg(1)), (int32_t)guest_arg(2), &column);
    if (ran)
        GUEST_U32(g_esp + 8u) = (uint32_t)column;
    guest_return(12);
}

int objects_writes_grid_collect_objects(GuestRange *out, int max)
{
    const ObjectGrid *g = GUEST(const ObjectGrid, g_ecx);
    uint32_t seen[READABLE_MAX_RANGES];
    int found = 0, n = add_write_range(out, max, 0, guest_arg(1), sizeof(int32_t));
    n = add_write_range(out, max, n, g_esp + 8u, sizeof(uint32_t));       /* the column counter's slot */
    for (int32_t y = g->y0; y < g->y1 && n >= 0; y++)
        for (int32_t x = g->x0; x < g->x1 && n >= 0; x++) {
            uint16_t link_index = GUEST(const uint16_t, g->cells)[g->width * y + x];
            while (link_index != GRID_CELL_EMPTY && found < (int32_t)guest_arg(2)) {
                const GridLink *link = GUEST(const GridLink, g->links) + link_index;
                bool known = (GUEST(const TreeNode, link->object)->flags & OBJECT_COLLECTED_FLAG) != 0;
                for (int i = 0; i < found; i++)
                    known = known || seen[i] == link->object;
                if (!known) {
                    if (found >= (int)(sizeof seen / sizeof seen[0]))
                        return -1;
                    seen[found++] = link->object;
                }
                link_index = link->next;
            }
        }
    n = add_write_range(out, max, n, guest_arg(0), (uint32_t)found * (uint32_t)sizeof(uint32_t));
    for (int i = 0; i < found && n >= 0; i++)
        n = add_write_range(out, max, n, seen[i] + (uint32_t)offsetof(TreeNode, flags), sizeof(uint32_t));
    return n;
}

/* 0x0012C630: is the flag byte of the object this one's source has attached set? (0x000BAF50's
 * byte for the source at +0x20, tested for non-zero.) */
static bool source_flag_set(const VectorUser *o)
{
    return attached_byte_29(GUEST(const HasAttachment, o->source)) != 0;
}

/* thiscall, no arguments; al = the answer. The original asks 0x000BAF50 to store the byte in a
 * one-byte local of its own frame (the byte just below the return address) and that routine
 * returns the local's address, which the rest of eax keeps: the glue sets it the same way. */
void objects_glue_source_flag_set(void)
{
    uint32_t local_va = g_esp - 1u;
    g_eax = (local_va & ~0xFFu) | (source_flag_set(GUEST(const VectorUser, g_ecx)) ? 1u : 0u);
    guest_return(0);
}

/* 0x00106040: find an id in the two tables of this object's setup record. The first table
 * holds big entries (0xF0 bytes) keyed by id; the second, small entries (0x44 bytes)
 * keyed by id, each naming an entry of the first table by index. Writes the entry found in
 * the first table to *wide_out and the entry found in the second to *narrow_out (both zero
 * first), and says whether the id was found. A null id finds nothing. An id found in the
 * first table leaves *narrow_out zero; one found in the second also gives *wide_out the
 * entry its index names, when the index is not negative and the first table exists. */
typedef struct { uint8_t unknown_0x00[4]; uint32_t id; uint8_t unknown_0x08[0xE8]; } WideEntry;
typedef struct { uint32_t id; uint16_t unknown_0x04; int16_t wide_index; uint8_t unknown_0x08[0x3C]; } NarrowEntry;
typedef struct { uint8_t unknown_0x00[0x48]; uint16_t count; uint8_t unknown_0x4A[2]; uint32_t entries_va; } WideTable;
typedef struct { uint32_t entries_va; int32_t count; } NarrowTable;
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t narrow_table_va; uint32_t wide_table_va; } SetupRecord;
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t setup_va; } HasSetupRecord;
_Static_assert(sizeof(WideEntry) == 0xF0, "WideEntry size");
_Static_assert(sizeof(NarrowEntry) == 0x44, "NarrowEntry size");
_Static_assert(offsetof(WideTable, entries_va) == 0x4C, "WideTable layout");
_Static_assert(offsetof(SetupRecord, wide_table_va) == 0x28, "SetupRecord layout");
_Static_assert(offsetof(HasSetupRecord, setup_va) == 0x28, "HasSetupRecord layout");

static bool setup_find_id(const HasSetupRecord *o, uint32_t id, uint32_t *wide_out, uint32_t *narrow_out)
{
    const SetupRecord *setup = GUEST(const SetupRecord, o->setup_va);
    const WideTable *wide = setup->wide_table_va ? GUEST(const WideTable, setup->wide_table_va) : NULL;
    const NarrowTable *narrow = setup->narrow_table_va ? GUEST(const NarrowTable, setup->narrow_table_va) : NULL;

    *wide_out = 0;
    *narrow_out = 0;
    if (id == 0)
        return false;
    for (int i = 0; wide && i < wide->count; i++) {
        if (GUEST(const WideEntry, wide->entries_va)[i].id == id) {
            *wide_out = wide->entries_va + (uint32_t)i * (uint32_t)sizeof(WideEntry);
            return true;
        }
    }
    for (int i = 0; narrow && i < narrow->count; i++) {
        const NarrowEntry *e = &GUEST(const NarrowEntry, narrow->entries_va)[i];
        if (e->id != id)
            continue;
        *narrow_out = narrow->entries_va + (uint32_t)i * (uint32_t)sizeof(NarrowEntry);
        if (e->wide_index >= 0 && wide)
            *wide_out = wide->entries_va + (uint32_t)(int32_t)e->wide_index * (uint32_t)sizeof(WideEntry);
        return true;
    }
    return false;
}

/* thiscall, (id, wide_out, narrow_out); ret 12; al = found. The caller reads only al, so the
 * result kind is RET_AL (the rest of eax is path-dependent residue of the table walk). */
void objects_glue_setup_find_id(void)
{
    bool found = setup_find_id(GUEST(const HasSetupRecord, g_ecx), guest_arg(0),
                               GUEST(uint32_t, guest_arg(1)), GUEST(uint32_t, guest_arg(2)));
    g_eax = (g_eax & ~0xFFu) | (found ? 1u : 0u);
    guest_return(12);
}

int objects_writes_setup_find_id(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(1), sizeof(uint32_t));
    return add_write_range(out, max, n, guest_arg(2), sizeof(uint32_t));
}

/* ---------------------------------------------------------------- element lists of a source */

/* 0x00108070 / 0x001080D0: how many elements a source has, and element `index` (the same
 * lookup the tint routine above calls). A source (ecx) keeps its owner at +0 and a fallback
 * store at +0x28. The owner has a selector (+0x18) and a store (+0x1C). When the selector
 * (or the one it wraps, kind 7, at +0x20) is of kind 0, the elements are the owner store's:
 * its list, or for a wrapped selector the list of the store it points to (+0x40). The list
 * keeps the element array at +0x40 and the count at +0x44. Otherwise the fallback store's
 * array (+0x84) and count (+0x88) are used; with no fallback the answer is 0. (The original
 * tests the selector's kind a second time; it cannot differ.) */
#define SELECTOR_KIND_WRAPPER 7u

typedef struct { uint32_t owner; uint8_t unknown_0x04[0x24]; uint32_t fallback; } ElementSource;   /* +0x28 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t selector; uint32_t store; } ElementOwner;     /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t kind; uint8_t unknown_0x14[0xC]; uint32_t wrapped; } ElementSelector;
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t elements; uint32_t count; } ElementList;       /* +0x40 */
typedef struct { uint8_t unknown_0x00[0x84]; uint32_t elements; uint32_t count; } FallbackElements;   /* +0x84 */
_Static_assert(offsetof(ElementSource, fallback) == 0x28, "ElementSource layout");
_Static_assert(offsetof(ElementOwner, store) == 0x1C, "ElementOwner layout");
_Static_assert(offsetof(ElementSelector, wrapped) == 0x20, "ElementSelector layout");
_Static_assert(offsetof(ElementList, count) == 0x44, "ElementList layout");
_Static_assert(offsetof(FallbackElements, count) == 0x88, "FallbackElements layout");

/* Where the source's element array pointer and count live, as guest addresses; false when
 * it has none. */
static bool source_element_fields(uint32_t source_va, uint32_t *elements_slot, uint32_t *count_slot)
{
    const ElementSource *source = GUEST(const ElementSource, source_va);
    const ElementOwner *owner = GUEST(const ElementOwner, source->owner);

    if (owner->selector) {
        const ElementSelector *selector = GUEST(const ElementSelector, owner->selector);
        const ElementSelector *inner = selector;
        if (selector->kind == SELECTOR_KIND_WRAPPER)
            inner = GUEST(const ElementSelector, selector->wrapped);
        if (inner && inner->kind == 0) {
            uint32_t list_va = owner->store;
            if (selector->kind == SELECTOR_KIND_WRAPPER)
                list_va = GUEST(const ElementList, owner->store)->elements;
            *elements_slot = list_va + (uint32_t)offsetof(ElementList, elements);
            *count_slot = list_va + (uint32_t)offsetof(ElementList, count);
            return true;
        }
    }
    if (!source->fallback)
        return false;
    *elements_slot = source->fallback + (uint32_t)offsetof(FallbackElements, elements);
    *count_slot = source->fallback + (uint32_t)offsetof(FallbackElements, count);
    return true;
}

static uint32_t source_element_count(uint32_t source_va)
{
    uint32_t elements_slot, count_slot;
    if (!source_element_fields(source_va, &elements_slot, &count_slot))
        return 0;
    return GUEST_U32(count_slot);
}

static uint32_t source_element_at(uint32_t source_va, uint32_t index)
{
    uint32_t elements_slot, count_slot;
    if (!source_element_fields(source_va, &elements_slot, &count_slot))
        return 0;
    return GUEST_U32(GUEST_U32(elements_slot) + index * (uint32_t)sizeof(uint32_t));
}

/* thiscall, no arguments; eax = the count */
void objects_glue_source_element_count(void)
{
    g_eax = source_element_count(g_ecx);
    guest_return(0);
}

/* thiscall, (index); ret 4; eax = the element */
void objects_glue_source_element_at(void)
{
    g_eax = source_element_at(g_ecx, guest_arg(0));
    guest_return(4);
}

/* ---------------------------------------------------------------- moving a group */

/* 0x0011AB50: place a group of objects: store a position (3 words, argument 0) at +0xE0 and
 * an orientation (4 words, argument 1) at +0xEC, mark the group changed (flags +0x110 |= 3),
 * and give the same position (+0x40) and orientation (+0x60) to every object of every list
 * of the group. The group keeps its lists as an array (+0xD0, count at +0xC8); a list keeps
 * the head of its nodes (+0x1C) and a walk cursor (+0x20) that ends at 0. A node is {object,
 * next}; an object that is 0 is skipped. Returns the number of lists. */
typedef struct { float x, y, z, w; } Orientation4;
typedef struct { uint32_t object; uint32_t next; } ObjectNode;

typedef struct {
    uint8_t      unknown_0x00[0x40];
    Vec3         position;       /* +0x40 */
    uint8_t      unknown_0x4C[0x14];
    Orientation4 orientation;    /* +0x60 */
} PlacedObject;
_Static_assert(offsetof(PlacedObject, orientation) == 0x60, "PlacedObject layout");

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t head;               /* +0x1C */
    uint32_t cursor;             /* +0x20 */
} ObjectList;
_Static_assert(offsetof(ObjectList, cursor) == 0x20, "ObjectList layout");

typedef struct {
    uint8_t      unknown_0x00[0xC8];
    int32_t      list_count;     /* +0xC8 */
    uint8_t      unknown_0xCC[4];
    uint32_t     lists;          /* +0xD0  -> uint32_t[list_count], each an ObjectList */
    uint8_t      unknown_0xD4[0xC];
    Vec3         position;       /* +0xE0 */
    Orientation4 orientation;    /* +0xEC */
    uint8_t      unknown_0xFC[0x14];
    uint32_t     flags;          /* +0x110 */
} ObjectGroup;
_Static_assert(offsetof(ObjectGroup, lists) == 0xD0, "ObjectGroup layout");
_Static_assert(offsetof(ObjectGroup, orientation) == 0xEC, "ObjectGroup layout");
_Static_assert(offsetof(ObjectGroup, flags) == 0x110, "ObjectGroup layout");

#define GROUP_PLACED_FLAGS 3u

static uint32_t object_group_place(ObjectGroup *group, const Vec3 *position, const Orientation4 *orientation)
{
    group->position = *position;
    group->orientation = *orientation;
    group->flags |= GROUP_PLACED_FLAGS;
    for (int32_t i = 0; i < group->list_count; i++) {
        ObjectList *list = GUEST(ObjectList, GUEST(const uint32_t, group->lists)[i]);
        list->cursor = list->head;
        while (list->cursor) {
            const ObjectNode *node = GUEST(const ObjectNode, list->cursor);
            if (node->object) {
                PlacedObject *object = GUEST(PlacedObject, node->object);
                object->position = *position;
                object->orientation = *orientation;
            }
            list->cursor = GUEST(const ObjectNode, list->cursor)->next;
        }
    }
    return (uint32_t)group->list_count;
}

/* thiscall, (position, orientation); ret 8; eax = the list count */
void objects_glue_object_group_place(void)
{
    g_eax = object_group_place(GUEST(ObjectGroup, g_ecx), GUEST(const Vec3, guest_arg(0)),
                               GUEST(const Orientation4, guest_arg(1)));
    guest_return(8);
}

int objects_writes_object_group_place(GuestRange *out, int max)
{
    const ObjectGroup *group = GUEST(const ObjectGroup, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ObjectGroup, position),
                            sizeof group->position + sizeof group->orientation);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ObjectGroup, flags), sizeof group->flags);
    for (int32_t i = 0; i < group->list_count && n >= 0; i++) {
        uint32_t list_va = GUEST(const uint32_t, group->lists)[i];
        const ObjectList *list = GUEST(const ObjectList, list_va);
        uint32_t node_va = list->head;
        n = add_write_range(out, max, n, list_va + (uint32_t)offsetof(ObjectList, cursor), sizeof(uint32_t));
        while (node_va && n >= 0) {
            const ObjectNode *node = GUEST(const ObjectNode, node_va);
            if (node->object) {
                n = add_write_range(out, max, n, node->object + (uint32_t)offsetof(PlacedObject, position),
                                    sizeof(Vec3));
                n = add_write_range(out, max, n, node->object + (uint32_t)offsetof(PlacedObject, orientation),
                                    sizeof(Orientation4));
            }
            node_va = node->next;
        }
    }
    return n;
}

/* 0x001047C0: place the object a handle holds (0x0011BDC0, not readable yet): the object
 * keeps the position at +0x68, the orientation at +0x58 and a flag word (the third
 * argument) at +0xB0, marks itself changed (+0xA8 bit 6) and, when it belongs to a group
 * (+0xA0), places the whole group there (object_group_place). A handle holding nothing
 * does nothing. */
#define PLACE_OBJECT_VA 0x0011BDC0u   /* thiscall (position, orientation, flag) */

typedef struct { uint32_t object; } ObjectHandle;
typedef struct {
    uint8_t      unknown_0x00[0x58];
    Orientation4 orientation;    /* +0x58 */
    Vec3         position;       /* +0x68 */
    uint8_t      unknown_0x74[0x2C];
    uint32_t     group;          /* +0xA0 */
    uint32_t     unknown_0xA4;
    uint32_t     flags;          /* +0xA8 */
    uint32_t     unknown_0xAC;
    uint32_t     flag;           /* +0xB0 */
} HandledObject;
_Static_assert(offsetof(HandledObject, orientation) == 0x58, "HandledObject layout");
_Static_assert(offsetof(HandledObject, group) == 0xA0, "HandledObject layout");
_Static_assert(offsetof(HandledObject, flag) == 0xB0, "HandledObject layout");

static void handle_place_object(uint32_t handle, uint32_t position, uint32_t orientation, uint32_t flag)
{
    const uint32_t object = GUEST(const ObjectHandle, handle)->object;
    const uint32_t args[3] = { position, orientation, flag };
    if (object)
        guest_thiscall(PLACE_OBJECT_VA, object, 3, args);
}

/* thiscall, (position, orientation, flag); ret 12; eax is what the callee leaves */
void objects_glue_handle_place_object(void)
{
    handle_place_object(g_ecx, guest_arg(0), guest_arg(1), guest_arg(2));
    guest_return(12);
}

/* what object_group_place changes, as ranges: the group's placement and flags, each list's
 * cursor and every listed object's position and orientation (walked from the entry state) */
static int group_place_ranges(GuestRange *out, int max, int n, uint32_t group_va)
{
    const ObjectGroup *group = GUEST(const ObjectGroup, group_va);
    n = add_write_range(out, max, n, group_va + (uint32_t)offsetof(ObjectGroup, position),
                        sizeof group->position + sizeof group->orientation);
    n = add_write_range(out, max, n, group_va + (uint32_t)offsetof(ObjectGroup, flags), sizeof group->flags);
    for (int32_t i = 0; i < group->list_count && n >= 0; i++) {
        uint32_t list_va = GUEST(const uint32_t, group->lists)[i];
        n = add_write_range(out, max, n, list_va + (uint32_t)offsetof(ObjectList, cursor), sizeof(uint32_t));
        for (uint32_t node_va = GUEST(const ObjectList, list_va)->head; node_va && n >= 0;
             node_va = GUEST(const ObjectNode, node_va)->next) {
            uint32_t object = GUEST(const ObjectNode, node_va)->object;
            if (object) {
                n = add_write_range(out, max, n, object + (uint32_t)offsetof(PlacedObject, position), sizeof(Vec3));
                n = add_write_range(out, max, n, object + (uint32_t)offsetof(PlacedObject, orientation),
                                    sizeof(Orientation4));
            }
        }
    }
    return n;
}

int objects_writes_handle_place_object(GuestRange *out, int max)
{
    const uint32_t object_va = GUEST(const ObjectHandle, g_ecx)->object;
    if (!object_va)
        return 0;
    const HandledObject *object = GUEST(const HandledObject, object_va);
    int n = add_write_range(out, max, 0, object_va + (uint32_t)offsetof(HandledObject, orientation),
                            sizeof object->orientation + sizeof object->position);
    n = add_write_range(out, max, n, object_va + (uint32_t)offsetof(HandledObject, flags), sizeof(uint32_t));
    n = add_write_range(out, max, n, object_va + (uint32_t)offsetof(HandledObject, flag), sizeof(uint32_t));
    return object->group ? group_place_ranges(out, max, n, object->group) : n;
}

/* 0x00102FE0: squeeze an interval against the active objects in a list. The interval
 * starts as [start, start + length) of this object; each active object whose span overlaps
 * the query range (arguments 0 and 1, floats) pulls the end in that faces it: below its
 * midpoint the top edge comes down to the object's start less a margin; otherwise the
 * bottom edge goes up past the object's far end plus a margin. The two edges are written
 * through arguments 2 (bottom) and 3 (top). */
typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t links;              /* +0x44  list head: the first link's address */
    uint8_t  unknown_0x48[0x20];
    float    length;             /* +0x68 */
    uint8_t  unknown_0x6C[0x0C];
    float    start;              /* +0x78 */
    uint8_t  unknown_0x7C[0x68];
    float    margin_low;         /* +0xE4 */
    float    margin_high;        /* +0xE8 */
} IntervalSubject;
typedef struct { uint32_t next; uint32_t unknown_0x04; uint32_t object; } IntervalLink;
typedef struct {
    uint8_t  unknown_0x00[4];
    uint8_t  active;             /* +0x04 */
    uint8_t  unknown_0x05[0x63];
    float    length;             /* +0x68 */
    float    reach;              /* +0x6C */
    uint8_t  unknown_0x70[8];
    float    start;              /* +0x78 */
    float    bound;              /* +0x7C */
} IntervalTarget;
_Static_assert(offsetof(IntervalSubject, links) == 0x44, "IntervalSubject layout");
_Static_assert(offsetof(IntervalSubject, length) == 0x68, "IntervalSubject layout");
_Static_assert(offsetof(IntervalSubject, start) == 0x78, "IntervalSubject layout");
_Static_assert(offsetof(IntervalSubject, margin_low) == 0xE4, "IntervalSubject layout");
_Static_assert(offsetof(IntervalSubject, margin_high) == 0xE8, "IntervalSubject layout");
_Static_assert(offsetof(IntervalTarget, active) == 0x04, "IntervalTarget layout");
_Static_assert(offsetof(IntervalTarget, length) == 0x68, "IntervalTarget layout");
_Static_assert(offsetof(IntervalTarget, start) == 0x78, "IntervalTarget layout");
_Static_assert(offsetof(IntervalTarget, bound) == 0x7C, "IntervalTarget layout");

/* Returns whether the list had any link, and the last link's object in *last_object. */
static bool interval_squeeze(uint32_t self, float range_low, float range_high,
                             float *bottom, float *top, uint32_t *last_object)
{
    const IntervalSubject *s = GUEST(const IntervalSubject, self);
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);
    uint32_t head = self + (uint32_t)offsetof(IntervalSubject, links);
    uint32_t link = GUEST(const IntervalLink, head)->next;
    bool any = false;

    *bottom = s->start;
    *top = s->start + s->length;
    for (; link != head; link = GUEST(const IntervalLink, link)->next) {
        const IntervalTarget *t = GUEST(const IntervalTarget, GUEST(const IntervalLink, link)->object);
        float target_mid, subject_mid;

        *last_object = GUEST(const IntervalLink, link)->object;
        any = true;
        if (!t->active)
            continue;
        if (!(t->reach + s->margin_high + t->bound > range_low))      /* NaN skips */
            continue;
        if (!(range_high > t->bound - s->margin_high))
            continue;
        target_mid = t->length * half + t->start;
        subject_mid = s->length * half + s->start;
        if (target_mid >= subject_mid) {
            if (*top > t->start)
                *top = t->start - s->margin_low;
        } else {
            if (t->length + t->start > *bottom)
                *bottom = s->margin_low + t->length + t->start;
        }
    }
    return any;
}

/* thiscall, (float, float, float *bottom, float *top); ret 16. eax is the last link's
 * object when the list had one, else what the caller had. */
void objects_glue_interval_squeeze(void)
{
    uint32_t last_object = 0;
    float range_low, range_high;
    uint32_t bits_low = guest_arg(0), bits_high = guest_arg(1);

    memcpy(&range_low, &bits_low, sizeof range_low);
    memcpy(&range_high, &bits_high, sizeof range_high);
    if (interval_squeeze(g_ecx, range_low, range_high, GUEST(float, guest_arg(2)),
                         GUEST(float, guest_arg(3)), &last_object))
        g_eax = last_object;
    guest_return(16);
}

int objects_writes_interval_squeeze(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(2), sizeof(float));
    return add_write_range(out, max, n, guest_arg(3), sizeof(float));
}

/* 0x000D03C0: take a free object out of the pool the manager keeps -- the one for
 * messages flagged in bit 1 of the byte at +0x0A of the argument, else the plain one --
 * and construct it (0x000D23E0) over the argument. A pool with nothing in it hands out
 * nothing. Returns the constructed object, or 0. */
#define POOL_PLAIN_MAX   0x200
#define POOL_FLAGGED_MAX 0x20
#define POOL_OBJECT_SIZE 0x64   /* what 0x000D23E0 (and the base constructor under it) writes */
#define POOL_OBJECT_CONSTRUCT_VA 0x000D23E0u

typedef struct { uint8_t unknown_0x00[0x0A]; uint8_t flags; } PoolRequest;
_Static_assert(offsetof(PoolRequest, flags) == 0x0A, "PoolRequest layout");

typedef struct {
    uint8_t  unknown_0x00[0x54];
    uint32_t plain[POOL_PLAIN_MAX];       /* +0x054  free objects, last one on top */
    uint16_t plain_count;                 /* +0x854 */
    uint8_t  unknown_0x856[2];
    uint32_t flagged[POOL_FLAGGED_MAX];   /* +0x858 */
    uint16_t flagged_count;               /* +0x8D8 */
} ObjectPool;
_Static_assert(offsetof(ObjectPool, plain_count) == 0x854, "ObjectPool layout");
_Static_assert(offsetof(ObjectPool, flagged) == 0x858, "ObjectPool layout");
_Static_assert(offsetof(ObjectPool, flagged_count) == 0x8D8, "ObjectPool layout");

/* The free object the pool gives for this request, popping it; 0 when none. The
 * index is read as a signed 16-bit value (kept). */
static uint32_t object_pool_take(ObjectPool *pool, const PoolRequest *request)
{
    uint16_t *count;
    uint32_t *objects;
    if ((request->flags >> 1) & 1) {
        count = &pool->flagged_count;
        objects = pool->flagged;
    } else {
        count = &pool->plain_count;
        objects = pool->plain;
    }
    if (*count == 0)
        return 0;
    (*count)--;
    return objects[(int16_t)*count];
}

void objects_glue_object_pool_construct(void)
{
    uint32_t pool = g_ecx;
    uint32_t request = guest_arg(0);
    uint32_t object = object_pool_take(GUEST(ObjectPool, pool), GUEST(const PoolRequest, request));
    if (object) {
        uint32_t args[1] = { request };
        g_eax = guest_thiscall(POOL_OBJECT_CONSTRUCT_VA, object, 1, args);
    } else {
        g_eax = 0;
    }
    guest_return(4);
}

/* What taking an object from the pool for `request` writes: the pool's count and the
 * object, from n on. */
static int object_pool_construct_ranges(GuestRange *out, int max, int n, uint32_t pool_va,
                                        uint32_t request_va)
{
    const ObjectPool *pool = GUEST(const ObjectPool, pool_va);
    const PoolRequest *request = GUEST(const PoolRequest, request_va);
    bool flagged = (request->flags >> 1) & 1;
    uint16_t count = flagged ? pool->flagged_count : pool->plain_count;
    uint32_t object = flagged ? pool->flagged[(int16_t)(count - 1)] : pool->plain[(int16_t)(count - 1)];

    n = add_write_range(out, max, n, pool_va + (flagged ? offsetof(ObjectPool, flagged_count)
                                                        : offsetof(ObjectPool, plain_count)),
                        sizeof(uint16_t));
    if (count != 0 && object)
        n = add_write_range(out, max, n, object, POOL_OBJECT_SIZE);
    return n;
}

int objects_writes_object_pool_construct(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));   /* the argument slot */
    return object_pool_construct_ranges(out, max, n, g_ecx, guest_arg(0));
}

/* 0x000CFC00: make sure the slot holds an object for `request`, and set it up.
 * A held object is let go first when `replace` is set or the request's key differs from
 * its definition's (a held object already flagged in bit 9 is kept); a let-go object is
 * marked released (flags bit 2, bit 8 cleared) when `replace` is set or its definition
 * says so (bit 0 of the definition's flags). With no object held, one is taken from the
 * pool (0x000D03C0) and starts in mode 1; no object to be had returns false. The object is
 * then given to the slot (0x000CFE50), flagged when the request's bit 3 is set, which
 * also tells the object manager's current object about the request (0x000D2200).
 * Returns whether the slot holds an object. */
#define POOL_CONSTRUCT_VA       0x000D03C0u   /* thiscall (request): see object_pool_construct */
#define OBJECT_POOL_GLOBAL_VA   0x0024B87Cu   /* the global holding the pool manager */
#define SLOT_GIVE_OBJECT_VA     0x000CFE50u   /* thiscall (slot, flagged) */
#define MANAGER_NOTE_REQUEST_VA 0x000D2200u   /* thiscall (request, slot) */
#define HELD_FLAG_PINNED        0x0200u
#define HELD_FLAGS_RELEASED_SET 0x0004u
#define HELD_FLAGS_RELEASED_CLEAR 0x0100u

typedef struct { uint8_t unknown_0x00[0x0A]; uint8_t flags; uint8_t unknown_0x0B[5]; uint32_t key; } SlotRequest;
typedef struct { uint32_t unknown_0x00; uint32_t object; } ActiveSlot;
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    float    unknown_0x1C;       /* +0x1C  a caller-supplied value; meaning unknown */
    uint8_t  unknown_0x20[0x1C];
    uint32_t slot;               /* +0x3C */
    uint32_t definition;         /* +0x40  a SlotRequest-shaped record */
    uint16_t mode;               /* +0x44 */
    uint16_t flags;              /* +0x46 */
} SlotObject;
_Static_assert(offsetof(SlotRequest, key) == 0x10, "SlotRequest layout");
_Static_assert(offsetof(SlotObject, unknown_0x1C) == 0x1C, "SlotObject layout");
_Static_assert(offsetof(SlotObject, slot) == 0x3C, "SlotObject layout");
_Static_assert(offsetof(SlotObject, flags) == 0x46, "SlotObject layout");

#define OBJECT_MANAGER_CALL_VA 0x000D0A90u   /* object_manager: mov eax, [0x2789A8] */

static bool active_slot_claim(uint32_t slot_va, uint32_t request_va, bool replace)
{
    ActiveSlot *slot = GUEST(ActiveSlot, slot_va);
    const SlotRequest *request = GUEST(const SlotRequest, request_va);

    if (slot->object) {
        SlotObject *held = GUEST(SlotObject, slot->object);
        const SlotRequest *definition = GUEST(const SlotRequest, held->definition);
        if (!(held->flags & HELD_FLAG_PINNED) && (replace || request->key != definition->key)) {
            if (replace || (definition->flags & 1))
                held->flags = (held->flags & ~HELD_FLAGS_RELEASED_CLEAR) | HELD_FLAGS_RELEASED_SET;
            held->slot = 0;
            slot->object = 0;
        }
    }
    if (!slot->object) {
        slot->object = guest_thiscall(POOL_CONSTRUCT_VA, GUEST_U32(OBJECT_POOL_GLOBAL_VA), 1, &request_va);
        if (!slot->object)
            return false;
        GUEST(SlotObject, slot->object)->mode = 1;
    }
    const bool flagged = (request->flags >> 3) & 1;
    const uint32_t give[2] = { slot_va, flagged };
    guest_thiscall(SLOT_GIVE_OBJECT_VA, slot->object, 2, give);
    if (flagged) {
        const uint32_t note[2] = { request_va, slot_va };
        /* through the guest, not object_manager(): its eax (the manager) is what the
         * caller sees above al when the note returns without changing eax */
        const uint32_t manager = guest_thiscall(OBJECT_MANAGER_CALL_VA, 0, 0, NULL);   /* reads no ecx */
        guest_thiscall(MANAGER_NOTE_REQUEST_VA, manager, 2, note);
    }
    return true;
}

/* thiscall, two arguments (request, replace byte); ret 8; al = success, the rest of eax
 * as the last call left it */
void objects_glue_active_slot_claim(void)
{
    const uint32_t slot = g_ecx, request = guest_arg(0);
    const bool replace = (guest_arg(1) & 0xFFu) != 0;
    const bool ok = active_slot_claim(slot, request, replace);
    g_eax = (g_eax & ~0xFFu) | (ok ? 1u : 0u);
    guest_return(8);
}

int objects_writes_active_slot_claim(GuestRange *out, int max)
{
    const ActiveSlot *slot = GUEST(const ActiveSlot, g_ecx);
    const SlotRequest *request = GUEST(const SlotRequest, guest_arg(0));
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ActiveSlot, object), sizeof(uint32_t));

    if (slot->object)           /* let go, or kept and given to the slot again */
        n = add_write_range(out, max, n, slot->object + (uint32_t)offsetof(SlotObject, slot),
                            0x18u);
    n = object_pool_construct_ranges(out, max, n, GUEST_U32(OBJECT_POOL_GLOBAL_VA), guest_arg(0));
    if ((request->flags >> 3) & 1) {
        const uint32_t manager = object_manager();
        const uint32_t current = GUEST_U32(manager);
        n = add_write_range(out, max, n, manager, 0x10u);   /* current, +8 slot, +0xC request */
        if (current && GUEST_U32(current + 4u))
            n = add_write_range(out, max, n, GUEST_U32(current + 4u) + (uint32_t)offsetof(SlotObject, flags),
                                sizeof(uint16_t));
    }
    return n;
}

/* What 0x000CFC00 writes for this slot and request, from n on: the same set as
 * objects_writes_active_slot_claim above, for the routines that call it. */
int objects_slot_claim_ranges(GuestRange *out, int max, int n, uint32_t slot_va, uint32_t request_va);
int objects_slot_claim_ranges(GuestRange *out, int max, int n, uint32_t slot_va, uint32_t request_va)
{
    const uint32_t held = GUEST(const ActiveSlot, slot_va)->object;

    n = add_write_range(out, max, n, slot_va + (uint32_t)offsetof(ActiveSlot, object), sizeof(uint32_t));
    if (held)                   /* let go, or kept and given to the slot again */
        n = add_write_range(out, max, n, held + (uint32_t)offsetof(SlotObject, slot), 0x18u);
    n = object_pool_construct_ranges(out, max, n, GUEST_U32(OBJECT_POOL_GLOBAL_VA), request_va);
    if ((GUEST(const SlotRequest, request_va)->flags >> 3) & 1) {
        const uint32_t manager = object_manager();
        const uint32_t current = GUEST_U32(manager);
        n = add_write_range(out, max, n, manager, 0x10u);   /* current, +8 slot, +0xC request */
        if (current && GUEST_U32(current + 4u))
            n = add_write_range(out, max, n, GUEST_U32(current + 4u) + (uint32_t)offsetof(SlotObject, flags),
                                sizeof(uint16_t));
    }
    return n;
}

/* 0x000D02F0: the frame step of a sound that starts after a delay. While waiting, the
 * clock's current reading in seconds is added to `waited`; when `waited` plus that
 * reading once more (kept: the reading counts twice in the test) passes the settings'
 * delay, the sound's slot claims an object for it, replacing any it held, and is given
 * the position when the sound has one. A sound asked to stop (state 2) goes to
 * "finished" once its slot is empty, and its wait starts from zero again. */
#define CLOCK_MILLISECONDS_VA   0x000D8330u
#define ACTIVE_SLOT_CLAIM_VA    0x000CFC00u   /* thiscall (request, replace) */
#define SET_KIND3_VECTOR_VA     0x000CFD00u   /* thiscall (position): in objects.c above */
#define CLOCK_UNIT_VA           0x00226178u   /* 0.001f */

enum { DELAYED_WAITING = 0, DELAYED_STARTED = 1, DELAYED_STOPPING = 2, DELAYED_FINISHED = -1 };

typedef struct { uint8_t unknown_0x00[0x0C]; float delay; } DelayedSoundSettings;
_Static_assert(offsetof(DelayedSoundSettings, delay) == 0x0C, "DelayedSoundSettings layout");

typedef struct {
    uint32_t   settings;         /* +0x00  DelayedSoundSettings * */
    uint32_t   request;          /* +0x04  what the slot claims an object for */
    uint32_t   unknown_0x08;
    ActiveSlot slot;             /* +0x0C */
    int32_t    state;            /* +0x14 */
    float      waited;           /* +0x18  seconds */
    uint8_t    has_position;     /* +0x1C */
    uint8_t    unknown_0x1D[3];
    Vec3       position;         /* +0x20 */
} DelayedSound;
_Static_assert(offsetof(DelayedSound, slot) == 0x0C, "DelayedSound layout");
_Static_assert(offsetof(DelayedSound, state) == 0x14, "DelayedSound layout");
_Static_assert(offsetof(DelayedSound, position) == 0x20, "DelayedSound layout");

/* a millisecond count, unsigned, in seconds (x87 steps, rounded to a float at the end) */
static float milliseconds_to_seconds(uint32_t milliseconds)
{
    double t = (double)(int32_t)milliseconds;
    if ((int32_t)milliseconds < 0)
        t = x87_add(t, 4294967296.0);
    return (float)x87_mul(t, *GUEST(const float, CLOCK_UNIT_VA));
}

static bool delayed_sound_due(const DelayedSound *sound, float waited, float reading)
{
    return waited + reading > GUEST(const DelayedSoundSettings, sound->settings)->delay;
}

static void delayed_sound_step(uint32_t sound_va)
{
    DelayedSound *sound = GUEST(DelayedSound, sound_va);
    const uint32_t slot_va = sound_va + (uint32_t)offsetof(DelayedSound, slot);

    if (sound->state == DELAYED_WAITING) {
        const float reading = milliseconds_to_seconds(guest_thiscall(CLOCK_MILLISECONDS_VA, sound_va, 0, NULL));
        sound->waited = sound->waited + reading;
        if (!delayed_sound_due(sound, sound->waited, reading) || sound->state != DELAYED_WAITING)
            return;
        const uint32_t claim[2] = { sound->request, 1 };
        guest_thiscall(ACTIVE_SLOT_CLAIM_VA, slot_va, 2, claim);
        sound->state = DELAYED_STARTED;
        if (sound->has_position) {
            const uint32_t position_va = sound_va + (uint32_t)offsetof(DelayedSound, position);
            if (sound->slot.object)
                guest_thiscall(SET_KIND3_VECTOR_VA, slot_va, 1, &position_va);
            sound->has_position = 1;    /* the original also copies the position to itself */
        }
    } else if (sound->state == DELAYED_STOPPING) {
        if (!sound->slot.object)
            sound->state = DELAYED_FINISHED;
        sound->waited = 0.0f;
    }
}

/* thiscall; plain ret; no caller reads a result (what is left depends on the path) */
void objects_glue_delayed_sound_step(void)
{
    delayed_sound_step(g_ecx);
    guest_return(0);
}

/* The sound itself, always; when the delay passes in this call, what the claim writes, and
 * the position and mode of an object the slot already held and keeps (a pinned one): a
 * new object is declared whole by the claim. */
int objects_writes_delayed_sound_step(GuestRange *out, int max)
{
    const DelayedSound *sound = GUEST(const DelayedSound, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, sizeof(DelayedSound));
    if (sound->state != DELAYED_WAITING)
        return n;

    const float reading = milliseconds_to_seconds(clock_milliseconds());
    const float waited = sound->waited + reading;
    if (!delayed_sound_due(sound, waited, reading))
        return n;
    n = objects_slot_claim_ranges(out, max, n, g_ecx + (uint32_t)offsetof(DelayedSound, slot), sound->request);
    if (sound->has_position && sound->slot.object) {
        n = add_write_range(out, max, n, sound->slot.object + 4u, sizeof(Vec3));
        n = add_write_range(out, max, n, sound->slot.object + (uint32_t)offsetof(SlotObject, mode), sizeof(uint16_t));
    }
    return n;
}

/* 0x000D3AA0: start the waiting request once its delay is over. While the current slot
 * holds no object and there is a request, the waited time grows by dt; when it reaches the
 * delay the slot claims an object for the request (0x000CFC00, replacing) and the waited
 * time goes back to 0. A NaN never reaches the delay. */
typedef struct {
    uint8_t    unknown_0x000[0x9DC];
    uint32_t   request;          /* +0x9DC  SlotRequest *, may be 0 */
    float      waited;           /* +0x9E0  seconds */
    float      delay;            /* +0x9E4 */
    uint8_t    current;          /* +0x9E8  index of the slot in use */
    uint8_t    unknown_0x9E9[3];
    ActiveSlot slots[];          /* +0x9EC */
} DelayedRequest;
_Static_assert(offsetof(DelayedRequest, request) == 0x9DC, "DelayedRequest layout");
_Static_assert(offsetof(DelayedRequest, current) == 0x9E8, "DelayedRequest layout");
_Static_assert(offsetof(DelayedRequest, slots) == 0x9EC, "DelayedRequest layout");

/* the guest address of the slot in use */
static uint32_t delayed_request_slot(uint32_t self)
{
    return self + (uint32_t)offsetof(DelayedRequest, slots)
           + GUEST(const DelayedRequest, self)->current * (uint32_t)sizeof(ActiveSlot);
}

static void delayed_request_update(uint32_t self, float dt)
{
    DelayedRequest *d = GUEST(DelayedRequest, self);
    const uint32_t slot = delayed_request_slot(self);

    if (GUEST(const ActiveSlot, slot)->object || !d->request)
        return;
    d->waited = d->waited + dt;
    if (!(d->waited >= d->delay))
        return;
    active_slot_claim(slot, d->request, true);
    d->waited = 0.0f;
}

/* thiscall, one argument (a float passed as its bits); ret 4; the caller ignores eax */
void objects_glue_delayed_request_update(void)
{
    delayed_request_update(g_ecx, *GUEST(const float, g_esp + 4u));
    guest_return(4);
}

/* What active_slot_claim writes for a slot that holds no object: the slot, the pool's count
 * and the object taken from it, and for a flagged request the object manager and the flags
 * of its current slot's object. */
static int empty_slot_claim_ranges(GuestRange *out, int max, int n, uint32_t slot, uint32_t request)
{
    n = add_write_range(out, max, n, slot + (uint32_t)offsetof(ActiveSlot, object), sizeof(uint32_t));
    n = object_pool_construct_ranges(out, max, n, GUEST_U32(OBJECT_POOL_GLOBAL_VA), request);
    if ((GUEST(const SlotRequest, request)->flags >> 3) & 1) {
        const uint32_t manager = object_manager();
        const uint32_t current = GUEST_U32(manager);
        const uint32_t object = current ? GUEST(const ActiveSlot, current)->object : 0;
        n = add_write_range(out, max, n, manager, 0x10u);
        if (object)
            n = add_write_range(out, max, n, object + (uint32_t)offsetof(SlotObject, flags), sizeof(uint16_t));
    }
    return n;
}

int objects_writes_delayed_request_update(GuestRange *out, int max)
{
    const DelayedRequest *d = GUEST(const DelayedRequest, g_ecx);
    const uint32_t slot = delayed_request_slot(g_ecx);
    const float dt = *GUEST(const float, g_esp + 4u);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(DelayedRequest, waited), sizeof(float));

    if (!GUEST(const ActiveSlot, slot)->object && d->request && d->waited + dt >= d->delay)
        n = empty_slot_claim_ranges(out, max, n, slot, d->request);
    return n;
}

/* 0x000D2280: let the waiting slot take over when the object manager's current slot has
 * nothing to show. While the current slot holds an object nothing changes. Otherwise the
 * waiting slot (if any) becomes the current one, takes its own object again (0x000CFCD0)
 * when it holds one, and its request becomes the current request. */
#define SLOT_CLAIM_OBJECT_VA 0x000CFCD0u   /* thiscall (request, 1); both arguments unused */

typedef struct {
    uint32_t current;            /* +0x00  ActiveSlot *, may be 0 */
    uint32_t current_request;    /* +0x04 */
    uint32_t waiting;            /* +0x08  ActiveSlot *, may be 0 */
    uint32_t waiting_request;    /* +0x0C */
} SlotHandover;
_Static_assert(sizeof(SlotHandover) == 0x10, "SlotHandover layout");

static void slot_handover_update(SlotHandover *h)
{
    if (h->current && GUEST(const ActiveSlot, h->current)->object)
        return;
    const uint32_t next = h->waiting;
    h->current = next;
    if (!next)
        return;
    if (GUEST(const ActiveSlot, next)->object) {
        const uint32_t args[2] = { h->waiting_request, 1u };
        guest_thiscall(SLOT_CLAIM_OBJECT_VA, next, 2, args);
    }
    h->current_request = h->waiting_request;
    h->waiting = 0;
}

/* thiscall, one argument (not read); ret 4; the caller ignores eax */
void objects_glue_slot_handover_update(void)
{
    slot_handover_update(GUEST(SlotHandover, g_ecx));
    guest_return(4);
}

int objects_writes_slot_handover_update(GuestRange *out, int max)
{
    const SlotHandover *h = GUEST(const SlotHandover, g_ecx);
    const bool busy = h->current && GUEST(const ActiveSlot, h->current)->object;
    const uint32_t object = !busy && h->waiting ? GUEST(const ActiveSlot, h->waiting)->object : 0;
    int n = add_write_range(out, max, 0, g_ecx, sizeof(SlotHandover));
    if (object)                  /* its slot, flags and the float at +0x50 */
        n = add_write_range(out, max, n, object + (uint32_t)offsetof(SlotObject, slot), 0x18u);
    return n;
}

/* 0x000D0A60: one step of the sounds: the object manager's slots change over if they are to
 * (slot_handover_update), then the pool manager updates its objects by dt. */
#define SLOT_HANDOVER_UPDATE_VA 0x000D2280u  /* thiscall (dt) */
typedef struct { uint32_t vtable; } PoolManager;
typedef struct { uint32_t unknown_0x00[2]; uint32_t update; } PoolManagerVtable;            /* +0x08  (dt) */
_Static_assert(offsetof(PoolManagerVtable, update) == 0x08, "PoolManagerVtable layout");

static void sounds_step(uint32_t dt_bits)
{
    guest_thiscall(SLOT_HANDOVER_UPDATE_VA, GUEST_U32(OBJECT_MANAGER_GLOBAL_VA), 1, &dt_bits);
    const uint32_t manager = GUEST_U32(OBJECT_POOL_GLOBAL_VA);
    const uint32_t update = GUEST(const PoolManagerVtable, GUEST(const PoolManager, manager)->vtable)->update;
    guest_thiscall(update, manager, 1, &dt_bits);
}

/* one argument (dt: a float), nothing in registers; ret 4; one saved register; no result */
void objects_glue_sounds_step(void)
{
    const uint32_t entry = g_esp, dt_bits = guest_arg(0);
    g_esp = entry - 4u;
    sounds_step(dt_bits);
    g_esp = entry;
    guest_return(4);
}

/* 0x000D1BA0: call slot +0x10 of every object of the manager's two pools that is in use (its mode
 * is not 0) and has bit 7 of its flags set and bit 8 clear. */
enum { POOL_LARGE = 0x100, POOL_SMALL = 0x10, OBJECT_FLAG_SOUNDING = 0x80, OBJECT_FLAG_HELD = 0x100 };
typedef struct {
    uint8_t  unknown_0x00[0x454];
    uint32_t large[POOL_LARGE];  /* +0x454  SlotObject * */
    uint8_t  unknown_0x854[0x44];
    uint32_t small[POOL_SMALL];  /* +0x898 */
} ObjectPools;
_Static_assert(offsetof(ObjectPools, large) == 0x454, "ObjectPools layout");
_Static_assert(offsetof(ObjectPools, small) == 0x898, "ObjectPools layout");
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t method_0x10; } SlotObjectVtable;      /* +0x10  () */
_Static_assert(offsetof(SlotObjectVtable, method_0x10) == 0x10, "SlotObjectVtable layout");

static void pool_call_sounding(const uint32_t *objects, int count)
{
    for (int i = 0; i < count; i++) {
        const uint32_t object_va = objects[i];
        const SlotObject *object = GUEST(const SlotObject, object_va);
        if (object->mode && (object->flags & OBJECT_FLAG_SOUNDING) && !(object->flags & OBJECT_FLAG_HELD))
            guest_thiscall(GUEST(const SlotObjectVtable, GUEST_U32(object_va))->method_0x10, object_va, 0, NULL);
    }
}

static void pools_call_sounding(const ObjectPools *pools)
{
    pool_call_sounding(pools->large, POOL_LARGE);
    pool_call_sounding(pools->small, POOL_SMALL);
}

/* thiscall; plain ret; three saved registers; its one caller reads no result */
void objects_glue_pools_call_sounding(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    pools_call_sounding(GUEST(const ObjectPools, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x000D19D0: take an object for `request` from the pool and start it up: mode 1,
 * given to no slot and not held (0x000CFE50 with a null slot), flag bit 2 set, and
 * the caller's float kept at +0x1C. The callers all pass the global pool; an empty
 * pool yields no object and nothing else happens. */
static uint32_t pool_object_spawn(uint32_t pool_va, uint32_t request_va, float value)
{
    const uint32_t take[1] = { request_va };
    const uint32_t obj = guest_thiscall(POOL_CONSTRUCT_VA, pool_va, 1, take);
    if (!obj)
        return 0;                       /* the pool's own zero */
    SlotObject *o = GUEST(SlotObject, obj);
    o->mode = 1;
    const uint32_t give[2] = { 0, 0 };
    const uint32_t given = guest_thiscall(SLOT_GIVE_OBJECT_VA, obj, 2, give);
    o->flags = (uint16_t)((o->flags & 0xFF00u) | ((o->flags | 2u) & 0xFFu));  /* byte-wide or (kept) */
    o->unknown_0x1C = value;
    return given;
}

/* thiscall (pool), two stack arguments (request, float by value); ret 8; eax */
void objects_glue_pool_object_spawn(void)
{
    const uint32_t pool = g_ecx;        /* the calls out clobber ecx */
    const uint32_t request = guest_arg(0);
    uint32_t bits = guest_arg(1);
    float value;
    memcpy(&value, &bits, sizeof value);
    g_eax = pool_object_spawn(pool, request, value);
    guest_return(8);
}

int objects_writes_pool_object_spawn(GuestRange *out, int max)
{
    /* the pool's counters and, when one is to be had, the whole new object: every
     * byte this routine and its callees touch sits inside those */
    return object_pool_construct_ranges(out, max, 0, g_ecx, guest_arg(0));
}

/* 0x000DBCE0: constructor of the large system object whose vtable is 0x233BC4
 * (three base vtables at +0x00/+0x04/+0x08; the class is not identified yet).
 * It keeps the constructor's request (+0x0C), option byte (+0x18) and third
 * argument (+0x1C), clears its counters, points four embedded list heads at
 * their own storage, and starts several sentinels at -1 / -2. The flags byte
 * at +0x19 is read from the memory being overwritten: its top five bits
 * survive (kept). The first writes of the original to +0x04/+0x08 are
 * overwritten before anything reads them and are not reproduced. */
typedef struct {
    uint32_t vtable;             /* +0x00 := 0x233BC4 */
    uint32_t base_vtable_0x04;   /* +0x04 := 0x233BC0 */
    uint32_t base_vtable_0x08;   /* +0x08 := 0x233BBC */
    uint32_t request;            /* +0x0C  first argument */
    uint32_t zero_0x10;          /* +0x10 := 0 */
    uint32_t minus1_0x14;        /* +0x14 := -1 */
    uint8_t  option;             /* +0x18  second argument (byte) */
    uint8_t  flags_0x19;         /* +0x19 := (old & 0xF9) | 1 (kept) */
    uint8_t  unknown_0x1A[2];
    uint32_t third;              /* +0x1C  third argument */
    uint32_t zero_0x20[16];      /* +0x20..0x5C := 0 */
    uint32_t minus1_0x60[3];     /* +0x60..0x68 := -1 */
    uint8_t  list_0x6C[0x9C];    /* head storage listed at +0x108 */
    uint32_t list_head_0x108;    /* +0x108 := &list_0x6C */
    uint8_t  list_0x10C[0x248];  /* head storage listed at +0x354 */
    uint32_t list_head_0x354;    /* +0x354 := &list_0x10C */
    uint32_t zero_0x358;         /* +0x358 := 0 */
    uint8_t  list_0x35C[0x94];   /* head storage listed at +0x3F0 */
    uint32_t list_head_0x3F0;    /* +0x3F0 := &list_0x35C */
    uint32_t zero_0x3F4;         /* +0x3F4 := 0 */
    uint8_t  list_0x3F8[0xBC];   /* head storage listed at +0x4B4 */
    uint32_t list_head_0x4B4;    /* +0x4B4 := &list_0x3F8 */
    uint32_t zero_0x4B8[8];      /* +0x4B8..0x4D4 := 0 */
    uint8_t  zero_0x4D8;         /* +0x4D8 := 0 */
    uint8_t  unknown_0x4D9[0x1F];
    uint32_t zero_0x4F8[5];      /* +0x4F8..0x508 := 0 */
    uint8_t  unknown_0x50C[0x690];
    uint32_t zero_0xB9C[3];      /* +0xB9C..0xBA4 := 0 */
    uint32_t minus1_0xBA8[8];    /* +0xBA8..0xBC4 := -1 */
    uint32_t minus1_0xBC8[8];    /* +0xBC8..0xBE4 := -1 */
    uint32_t minus1_0xBE8[4];    /* +0xBE8..0xBF4 := -1 */
    uint32_t zero_0xBF8;         /* +0xBF8 := 0 */
    uint32_t minus2_0xBFC;       /* +0xBFC := -2 */
    uint32_t minus2_0xC00;       /* +0xC00 := -2 */
} Obj233BC4;
_Static_assert(offsetof(Obj233BC4, request) == 0x0C, "Obj233BC4 layout");
_Static_assert(offsetof(Obj233BC4, list_head_0x108) == 0x108, "Obj233BC4 layout");
_Static_assert(offsetof(Obj233BC4, list_head_0x354) == 0x354, "Obj233BC4 layout");
_Static_assert(offsetof(Obj233BC4, list_head_0x3F0) == 0x3F0, "Obj233BC4 layout");
_Static_assert(offsetof(Obj233BC4, list_head_0x4B4) == 0x4B4, "Obj233BC4 layout");
_Static_assert(offsetof(Obj233BC4, minus2_0xC00) == 0xC00, "Obj233BC4 layout");

static uint32_t init_233bc4(uint32_t self_va, uint32_t request, uint8_t option, uint32_t third)
{
    Obj233BC4 *o = GUEST(Obj233BC4, self_va);
    o->vtable = 0x00233BC4u;
    o->base_vtable_0x04 = 0x00233BC0u;
    o->base_vtable_0x08 = 0x00233BBCu;
    o->request = request;
    o->zero_0x10 = 0;
    o->minus1_0x14 = 0xFFFFFFFFu;
    o->option = option;
    o->flags_0x19 = (uint8_t)((o->flags_0x19 & 0xF9u) | 1u);   /* top bits of the old byte survive (kept) */
    o->third = third;
    memset(o->zero_0x20, 0, sizeof o->zero_0x20);
    memset(o->minus1_0x60, 0xFF, sizeof o->minus1_0x60);
    o->list_head_0x108 = self_va + (uint32_t)offsetof(Obj233BC4, list_0x6C);
    o->list_head_0x354 = self_va + (uint32_t)offsetof(Obj233BC4, list_0x10C);
    o->zero_0x358 = 0;
    o->list_head_0x3F0 = self_va + (uint32_t)offsetof(Obj233BC4, list_0x35C);
    o->zero_0x3F4 = 0;
    o->list_head_0x4B4 = self_va + (uint32_t)offsetof(Obj233BC4, list_0x3F8);
    memset(o->zero_0x4B8, 0, sizeof o->zero_0x4B8);
    o->zero_0x4D8 = 0;
    memset(o->zero_0x4F8, 0, sizeof o->zero_0x4F8);
    memset(o->zero_0xB9C, 0, sizeof o->zero_0xB9C);
    memset(o->minus1_0xBA8, 0xFF, sizeof o->minus1_0xBA8);
    memset(o->minus1_0xBC8, 0xFF, sizeof o->minus1_0xBC8);
    memset(o->minus1_0xBE8, 0xFF, sizeof o->minus1_0xBE8);
    o->zero_0xBF8 = 0;
    o->minus2_0xBFC = 0xFFFFFFFEu;
    o->minus2_0xC00 = 0xFFFFFFFEu;
    return self_va;
}

/* thiscall, three stack arguments (request, option byte, third); ret 0xC; eax = the object */
void objects_glue_init_233bc4(void)
{
    const uint32_t self = g_ecx;
    const uint32_t request = guest_arg(0);
    const uint8_t option = (uint8_t)guest_arg(1);
    const uint32_t third = guest_arg(2);
    g_eax = init_233bc4(self, request, option, third);
    guest_return(0xC);
}

int objects_writes_init_233bc4(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Obj233BC4));
}

/* 0x000DBEA0: its deleting destructor: put the three vtables back, clear the word at
 * +0x10, and free the object if asked. Returns the object. */
static uint32_t delete_233bc4(uint32_t self_va, uint32_t flags)
{
    Obj233BC4 *o = GUEST(Obj233BC4, self_va);
    o->vtable = 0x00233BC4u;
    o->base_vtable_0x04 = 0x00233BC0u;
    o->base_vtable_0x08 = 0x00233BBCu;
    o->zero_0x10 = 0;
    return memory_finish_delete(self_va, flags);
}

/* thiscall, one stack argument (the delete flags); ret 4; the object */
void objects_glue_delete_233bc4(void)
{
    g_eax = delete_233bc4(g_ecx, guest_arg(0));
    guest_return(4);
}

int objects_writes_delete_233bc4(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)offsetof(Obj233BC4, minus1_0x14));
    return memory_finish_delete_writes(out, max, n, g_ecx, guest_arg(0));
}

/* 0x000E2970: hang `child` under this node as its first child, and mark this node's
 * ancestors as changed. With `keep_world` the child's own placement is rewritten so that
 * it keeps its world position under the new parent: the child's world matrix times this
 * node's inverse world matrix (refreshed first when this node's flag 0x10 says it is
 * stale) gives its new rotation (as a quaternion scaled by 1 / scale), position (the
 * matrix's translation row) and scale (its world scale times this node's inverse world
 * scale). The child is flagged with bit 1 either way. */
#define MAT4_INVERSE_RIGID_VA  0x000D69B0u   /* ecx = out, edx = source */
#define MAT4_MULTIPLY_VA       0x000D6480u   /* ecx = out, edx = a, (b): out = a x b */
#define MAT3_TO_QUAT_VA        0x000D5710u   /* ecx = the quaternion, edx = the matrix */
#define QUAT_SCALE_BY_VA       0x000D5E90u   /* thiscall (float): every lane times the float */
#define LINKED_NODE_STALE      0x10u
#define LINKED_NODE_CHANGED    0x02u
#define LINKED_NODE_CHILD_CHANGED 0x01u

typedef struct { float m[4][4]; } LinkedMat4;
typedef struct { float x, y, z, w; } LinkedQuat;
typedef struct {
    uint8_t    unknown_0x00[8];
    uint32_t   parent;               /* +0x08 */
    uint32_t   first_child;          /* +0x0C */
    uint32_t   next_sibling;         /* +0x10 */
    uint32_t   previous_sibling;     /* +0x14 */
    uint8_t    unknown_0x18[8];
    float      position[3];          /* +0x20 */
    uint32_t   flags;                /* +0x2C */
    float      scale;                /* +0x30 */
    float      world_scale;          /* +0x34 */
    float      inverse_world_scale;  /* +0x38 */
    uint32_t   unknown_0x3C;
    LinkedQuat orientation;          /* +0x40 */
    LinkedMat4 world;                /* +0x50 */
    LinkedMat4 inverse_world;        /* +0x90 */
} LinkedNode;
_Static_assert(offsetof(LinkedNode, first_child) == 0x0C, "LinkedNode layout");
_Static_assert(offsetof(LinkedNode, flags) == 0x2C, "LinkedNode layout");
_Static_assert(offsetof(LinkedNode, previous_sibling) == 0x14, "LinkedNode layout");
_Static_assert(offsetof(LinkedNode, position) == 0x20, "LinkedNode layout");
_Static_assert(offsetof(LinkedNode, inverse_world_scale) == 0x38, "LinkedNode layout");
_Static_assert(offsetof(LinkedNode, orientation) == 0x40, "LinkedNode layout");
_Static_assert(offsetof(LinkedNode, world) == 0x50, "LinkedNode layout");
_Static_assert(offsetof(LinkedNode, inverse_world) == 0x90, "LinkedNode layout");

/* The original's frame under its aligned stack pointer: what the matrix work is built in. */
typedef struct {
    float      scale;                /* the child's new scale */
    LinkedQuat orientation;
    LinkedMat4 first_product;        /* computed and not used again (kept) */
    LinkedMat4 second_product;
} LinkedNodeFrame;
_Static_assert(sizeof(LinkedNodeFrame) == 0x94, "LinkedNodeFrame size");

static void linked_node_refresh_inverse(uint32_t node_va)
{
    LinkedNode *node = GUEST(LinkedNode, node_va);
    if (node->flags & LINKED_NODE_STALE) {
        guest_call(MAT4_INVERSE_RIGID_VA, node_va + (uint32_t)offsetof(LinkedNode, inverse_world),
                   node_va + (uint32_t)offsetof(LinkedNode, world), 0, NULL);
        node->flags &= ~LINKED_NODE_STALE;
    }
}

static void linked_node_keep_world(uint32_t parent_va, uint32_t child_va, uint32_t frame_va)
{
    LinkedNode *parent = GUEST(LinkedNode, parent_va);
    LinkedNode *child = GUEST(LinkedNode, child_va);
    LinkedNodeFrame *frame = GUEST(LinkedNodeFrame, frame_va);
    const uint32_t inverse = parent_va + (uint32_t)offsetof(LinkedNode, inverse_world);
    const uint32_t child_world = child_va + (uint32_t)offsetof(LinkedNode, world);
    uint32_t scale_bits;
    float inverse_scale;

    linked_node_refresh_inverse(parent_va);
    guest_call(MAT4_MULTIPLY_VA, frame_va + (uint32_t)offsetof(LinkedNodeFrame, first_product),
               child_world, 1, &inverse);
    frame->scale = child->world_scale * parent->inverse_world_scale;
    linked_node_refresh_inverse(parent_va);
    guest_call(MAT4_MULTIPLY_VA, frame_va + (uint32_t)offsetof(LinkedNodeFrame, second_product),
               child_world, 1, &inverse);
    guest_call(MAT3_TO_QUAT_VA, frame_va + (uint32_t)offsetof(LinkedNodeFrame, orientation),
               frame_va + (uint32_t)offsetof(LinkedNodeFrame, second_product), 0, NULL);
    inverse_scale = *GUEST(const float, GAME_FLOAT_1_VA) / frame->scale;
    memcpy(&scale_bits, &inverse_scale, sizeof scale_bits);
    guest_thiscall(QUAT_SCALE_BY_VA, frame_va + (uint32_t)offsetof(LinkedNodeFrame, orientation), 1,
                   &scale_bits);
    child->orientation = frame->orientation;
    child->scale = frame->scale;
    for (int axis = 0; axis < 3; axis++)
        child->position[axis] = frame->second_product.m[3][axis];
}

static void linked_node_attach(uint32_t parent_va, uint32_t child_va, bool keep_world, uint32_t frame_va)
{
    LinkedNode *parent = GUEST(LinkedNode, parent_va);
    LinkedNode *child = GUEST(LinkedNode, child_va);

    child->parent = parent_va;
    child->next_sibling = parent->first_child;
    child->previous_sibling = 0;
    if (parent->first_child)
        GUEST(LinkedNode, parent->first_child)->previous_sibling = child_va;
    parent->first_child = child_va;
    if (keep_world)
        linked_node_keep_world(parent_va, child_va, frame_va);
    child->flags |= LINKED_NODE_CHANGED;
    if (child->parent && !(GUEST(LinkedNode, child->parent)->flags & LINKED_NODE_CHILD_CHANGED))
        mark_up_tree(GUEST(TreeNode, child->parent), LINKED_NODE_CHILD_CHANGED);
}

/* thiscall, two arguments (child, keep_world byte); ret 8. The original aligns its frame to
 * 16 bytes and keeps the matrix work in 0x94 bytes under it; the calls are made from 0xA0
 * below. */
void objects_glue_linked_node_attach(void)
{
    const uint32_t parent = g_ecx, child = guest_arg(0), entry_esp = g_esp;
    const bool keep_world = (guest_arg(1) & 0xFFu) != 0;
    const uint32_t aligned = (entry_esp - 4u) & ~15u;
    g_esp = aligned - 0xA0u;
    linked_node_attach(parent, child, keep_world, aligned - (uint32_t)sizeof(LinkedNodeFrame));
    g_esp = entry_esp;
    guest_return(8);
}

/* the ancestors that get marked: this node up to the first that is already marked */
#define LINKED_NODE_CHAIN_MAX 64

int objects_writes_linked_node_attach(GuestRange *out, int max)
{
    const LinkedNode *parent = GUEST(const LinkedNode, g_ecx);
    const uint32_t child = guest_arg(0);
    int n = add_write_range(out, max, 0, child + (uint32_t)offsetof(LinkedNode, parent),
                            (uint32_t)(offsetof(LinkedNode, inverse_world) - offsetof(LinkedNode, parent)));
    uint32_t node = g_ecx;
    int links = 0;

    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(LinkedNode, first_child), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(LinkedNode, flags), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(LinkedNode, inverse_world), sizeof(LinkedMat4));
    if (parent->first_child)
        n = add_write_range(out, max, n, parent->first_child + (uint32_t)offsetof(LinkedNode, previous_sibling),
                            sizeof(uint32_t));
    while (node && !(GUEST(const LinkedNode, node)->flags & LINKED_NODE_CHILD_CHANGED)) {
        if (++links > LINKED_NODE_CHAIN_MAX)
            return -1;
        n = add_write_range(out, max, n, node + (uint32_t)offsetof(LinkedNode, flags), sizeof(uint32_t));
        node = GUEST(const LinkedNode, node)->parent;
    }
    return n;
}

/* 0x000E2910: find a node of a tree by its key. Walks the tree below `root` in pre-order
 * (the root itself is stepped off first, not compared) and returns the first node whose
 * key (+0x04) is the one asked for, or 0. The walk's iterator and depth are locals. */
typedef struct { uint32_t unknown_0x00; uint32_t key; } KeyedTreeNode;   /* +0x04 */

static uint32_t tree_find_by_key(uint32_t root, uint32_t key)
{
    uint32_t iterator = root;
    int32_t depth = 0;
    tree_preorder_next(root, &iterator, &depth);
    while (iterator != 0) {
        if (GUEST(const KeyedTreeNode, iterator)->key == key)
            return iterator;
        tree_preorder_next(root, &iterator, &depth);
    }
    return 0;
}

/* thiscall, one argument (the key); ret 4; eax = the node or 0. Writes only its own locals. */
void objects_glue_tree_find_by_key(void)
{
    uint32_t root = g_ecx;
    g_eax = tree_find_by_key(root, guest_arg(0));
    guest_return(4);
}

/* 0x000E50F0: the node with this key in the tree the object holds at +0x08. The root
 * itself answers for key 0 and for its own key; any other key is looked for below it
 * (tree_find_by_key), 0 when it is not there. */
typedef struct { uint8_t unknown_0x00[8]; uint32_t root; } TreeHolder08;   /* +0x08: KeyedTreeNode * */
_Static_assert(offsetof(TreeHolder08, root) == 0x08, "TreeHolder08 layout");

static uint32_t tree_find_or_root(const TreeHolder08 *holder, uint32_t key)
{
    if (key == 0 || GUEST(const KeyedTreeNode, holder->root)->key == key)
        return holder->root;
    return tree_find_by_key(holder->root, key);
}

/* thiscall, one argument (the key); ret 4 (the search is a tail jump); eax = the node or 0 */
void objects_glue_tree_find_or_root(void)
{
    g_eax = tree_find_or_root(GUEST(const TreeHolder08, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x0003BF90: construct an object from one argument (its first word); a zero byte at +0x04,
 * a sub-object at +0x08 (0x000CFB50), zeroes in the fields after it except two counters
 * at +0x30 and +0x34 that start at 1. Returns the object. */
typedef struct {
    uint32_t first;              /* +0x00 */
    uint8_t  flag_0x04;
    uint8_t  unknown_0x05[3];
    Object232A14 sub;            /* +0x08 */
    uint32_t zero_0x10[8];       /* +0x10 .. +0x2C */
    uint32_t count_0x30, count_0x34;
    uint32_t zero_0x38[8];       /* +0x38 .. +0x54 */
} CountedObject;
_Static_assert(offsetof(CountedObject, sub) == 0x08, "CountedObject layout");
_Static_assert(offsetof(CountedObject, count_0x30) == 0x30, "CountedObject layout");
_Static_assert(sizeof(CountedObject) == 0x58, "CountedObject layout");

static void construct_counted_object(CountedObject *o, uint32_t first)
{
    o->first = first;
    o->flag_0x04 = 0;
    construct_232a14(&o->sub);
    memset(o->zero_0x10, 0, sizeof o->zero_0x10);
    o->count_0x30 = 1;
    o->count_0x34 = 1;
    memset(o->zero_0x38, 0, sizeof o->zero_0x38);
}

/* thiscall, one argument; ret 4; eax = the object */
void objects_glue_construct_counted_object(void)
{
    uint32_t self = g_ecx;
    construct_counted_object(GUEST(CountedObject, self), guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int objects_writes_construct_counted_object(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(CountedObject));
}

/* 0x0005A4F0: may this object's check go ahead? Only while the 0x002867F4 flag
 * allows it (0x00122720) and the object pool is back at its starting fill (0x100
 * plain objects and 0x10 flagged ones free); then the object itself answers
 * (0x000DB3A0). Otherwise the answer is no. */
#define FLAG_ALLOWS_CHECK_VA 0x00122720u   /* thiscall, no arguments; al = the flag is clear */
#define OBJECT_CHECK_VA      0x000DB3A0u   /* thiscall, no arguments: not readable yet */
#define POOL_STARTING_PLAIN   0x100u
#define POOL_STARTING_FLAGGED 0x10u

typedef enum { CHECK_FLAG_SET, CHECK_POOL_IN_USE, CHECK_ASK_OBJECT } CheckGate;

static CheckGate object_check_gate(uint32_t self, uint32_t *pool_va)
{
    const ObjectPool *pool;
    if ((guest_thiscall(FLAG_ALLOWS_CHECK_VA, self, 0, NULL) & 0xFFu) == 0)
        return CHECK_FLAG_SET;
    *pool_va = GUEST_U32(OBJECT_POOL_GLOBAL_VA);
    pool = GUEST(const ObjectPool, *pool_va);
    if (pool->plain_count != POOL_STARTING_PLAIN || pool->flagged_count != POOL_STARTING_FLAGGED)
        return CHECK_POOL_IN_USE;
    return CHECK_ASK_OBJECT;
}

/* thiscall, no arguments, no static callers (a vtable): all of eax is the result.
 * A "no" leaves the rest of eax as it was (the flag routine's, or the pool's
 * address); the object's answer is returned as it leaves it. */
void objects_glue_object_check_gate(void)
{
    uint32_t self = g_ecx, pool_va = 0;
    switch (object_check_gate(self, &pool_va)) {
    case CHECK_FLAG_SET:
        g_eax &= ~0xFFu;
        break;
    case CHECK_POOL_IN_USE:
        g_eax = pool_va & ~0xFFu;
        break;
    case CHECK_ASK_OBJECT:
        guest_thiscall(OBJECT_CHECK_VA, self, 0, NULL);
        break;
    }
    guest_return(0);
}

/* ---------------------------------------------------------------- tracked position */

/* 0x00135A10 (loads this's +0x18 and jumps to 0x0012D050): the world position of the body
 * an object tracks. When that body has its attached byte set the position is the
 * translation row of its transform; otherwise the zero vector (0x00278BEC, filled in at
 * run time). Written to *out. Returns out. */
#define ZERO_VECTOR_VA 0x00278BECu

typedef struct { float x, y, z; } PositionOut;
typedef struct {
    uint8_t unknown_0x00[0x40];
    PositionOut translation;     /* +0x40 */
} PlacedTransform;
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t transform;          /* +0x3C  PlacedTransform * */
    uint32_t unknown_0x40;
    uint32_t attached;           /* +0x44 */
} TrackedBody;
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t body;               /* +0x20  TrackedBody * */
} BodyTracker;
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t tracker;            /* +0x18  BodyTracker * */
} HasBodyTracker;
_Static_assert(offsetof(TrackedBody, transform) == 0x3C, "TrackedBody layout");
_Static_assert(offsetof(TrackedBody, attached) == 0x44, "TrackedBody layout");
_Static_assert(offsetof(PlacedTransform, translation) == 0x40, "PlacedTransform layout");
_Static_assert(offsetof(BodyTracker, body) == 0x20, "BodyTracker layout");
_Static_assert(offsetof(HasBodyTracker, tracker) == 0x18, "HasBodyTracker layout");

static void tracker_position(const BodyTracker *tracker, PositionOut *out)
{
    const TrackedBody *body = GUEST(const TrackedBody, tracker->body);
    if (attached_byte_29((const HasAttachment *)body))
        *out = GUEST(const PlacedTransform, body->transform)->translation;
    else
        *out = *GUEST(const PositionOut, ZERO_VECTOR_VA);
}

static uint32_t has_tracker_position(const HasBodyTracker *self, uint32_t out)
{
    tracker_position(GUEST(const BodyTracker, self->tracker), GUEST(PositionOut, out));
    return out;
}

/* thiscall, the output vector as the argument; ret 4; eax = out */
void objects_glue_has_tracker_position(void)
{
    uint32_t self = g_ecx;
    g_eax = has_tracker_position(GUEST(const HasBodyTracker, self), guest_arg(0));
    guest_return(4);
}

int objects_writes_arg0_vec3_position(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(PositionOut));
}

/* ------------------------------------------------- easy batch (issue: easy 13) */

#define MEM_COPY_VA          0x000D5200u   /* thiscall(dst), src in edx, n on stack */
#define VARIANT_SET_PICK_VA  0x00111540u   /* thiscall: the set's current pick */
#define CONSTRUCT_232A14_VA  0x000CFB50u   /* thiscall: base sub-object init */

/* 0x000AAD90: a value reached through the object's variant set. When +0x44 is
 * already set it is the answer; otherwise the variant set at +0x3C is asked to
 * pick (0x00111540) and the pick's +0x18 object's +0x04 is returned. */
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t variant_set;        /* +0x3C  VariantSet * */
    uint32_t unknown_0x40;
    uint32_t field_0x44;         /* +0x44 */
} VariantHolder;
_Static_assert(offsetof(VariantHolder, variant_set) == 0x3C, "VariantHolder layout");
_Static_assert(offsetof(VariantHolder, field_0x44) == 0x44, "VariantHolder layout");

typedef struct { uint8_t unknown_0x00[0x18]; uint32_t field_0x18; } Has18;
typedef struct { uint32_t unknown_0x00; uint32_t field_0x04; } Has04;
_Static_assert(offsetof(Has18, field_0x18) == 0x18, "Has18 layout");
_Static_assert(offsetof(Has04, field_0x04) == 0x04, "Has04 layout");

static uint32_t variant_pick_field(const VariantHolder *o)
{
    uint32_t picked, inner;
    if (o->field_0x44)
        return o->field_0x44;
    picked = guest_thiscall(VARIANT_SET_PICK_VA, o->variant_set, 0, NULL);
    inner = GUEST(const Has18, picked)->field_0x18;
    return GUEST(const Has04, inner)->field_0x04;
}

void objects_glue_variant_pick_field(void)
{
    uint32_t self = g_ecx;        /* the pick call clobbers ecx */
    g_eax = variant_pick_field(GUEST(VariantHolder, self));
    guest_return(0);
}

int objects_writes_variant_pick_field(GuestRange *out, int max)
{
    uint32_t inner = GUEST(const VariantHolder, g_ecx)->variant_set;
    int n = add_write_range(out, max, 0, inner + offsetof(VariantSet, picked), sizeof(uint32_t));
    return add_write_range(out, max, n, SHARED_RNG_STATE_VA, sizeof(uint32_t));
}

/* 0x000D39A0: construct an object of class 0x233594: base init (0x000CFB50),
 * then its own vtable and three words. Returns the object. */
typedef struct {
    uint32_t vtable;             /* +0x00 := 0x233594 */
    uint32_t field_0x04;         /* +0x04 := 0 (base init) */
    uint32_t field_0x08;         /* +0x08 := -1 */
    uint32_t field_0x0C;         /* +0x0C := -2 */
    uint32_t field_0x10;         /* +0x10 := 0 */
} Init233594;
_Static_assert(offsetof(Init233594, field_0x10) == 0x10, "Init233594 layout");

static void init_233594(Init233594 *o)
{
    o->vtable     = 0x00233594u;
    o->field_0x04 = 0;
    o->field_0x08 = 0xFFFFFFFFu;
    o->field_0x0C = 0xFFFFFFFEu;
    o->field_0x10 = 0;
}

void objects_glue_init_233594(void)
{
    uint32_t self = g_ecx;
    init_233594(GUEST(Init233594, self));
    g_eax = self;
    guest_return(0);
}

int objects_writes_init_233594(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Init233594));
}

/* 0x000D0160: construct an object whose sub-object (0x000CFB50) sits at +0x0C,
 * with the first three words and a few fields cleared. Returns the object. */
typedef struct {
    uint32_t       zero_0x00, zero_0x04, zero_0x08;   /* +0x00, +0x04, +0x08 := 0 */
    Object232A14   sub;              /* +0x0C  base sub-object */
    uint32_t       field_0x14;       /* +0x14 := -1 */
    float          field_0x18;       /* +0x18 := 0.0f */
    uint8_t        byte_0x1C;        /* +0x1C := 0 */
} InitD0160;
_Static_assert(offsetof(InitD0160, sub) == 0x0C, "InitD0160 layout");
_Static_assert(offsetof(InitD0160, field_0x14) == 0x14, "InitD0160 layout");
_Static_assert(offsetof(InitD0160, field_0x18) == 0x18, "InitD0160 layout");
_Static_assert(offsetof(InitD0160, byte_0x1C) == 0x1C, "InitD0160 layout");

static void init_d0160(InitD0160 *o)
{
    o->zero_0x00 = 0;
    o->zero_0x04 = 0;
    o->zero_0x08 = 0;
    construct_232a14(&o->sub);
    o->field_0x14 = 0xFFFFFFFFu;
    o->field_0x18 = 0.0f;
    o->byte_0x1C = 0;
}

void objects_glue_init_d0160(void)
{
    uint32_t self = g_ecx;
    init_d0160(GUEST(InitD0160, self));
    g_eax = self;
    guest_return(0);
}

int objects_writes_init_d0160(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(InitD0160));
}

/* 0x0008C0D0: append n bytes (read from the pointer arg0) to the object's
 * fixed buffer at +0x10, growing the used count at +0x2240. Refuses (and
 * leaves the count alone) when the buffer would pass its 0x2230 capacity. The
 * result is the usual al flag; the rest of eax is the path's residue (the old
 * count on the refused path, the copy destination on the accepted one). */
#define BUFFER_CAPACITY 0x2230u

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint8_t  buffer[BUFFER_CAPACITY];   /* +0x10 */
    uint32_t used;                      /* +0x2240 */
} Buffer2240;
_Static_assert(offsetof(Buffer2240, buffer) == 0x10, "Buffer2240 layout");
_Static_assert(offsetof(Buffer2240, used) == 0x2240, "Buffer2240 layout");

static uint32_t buffer_grow(uint32_t self, Buffer2240 *o, uint32_t src, uint32_t n)
{
    uint32_t old = o->used, next = old + n, dst;
    uint32_t args[1];
    if (next > BUFFER_CAPACITY)
        return old & ~0xFFu;            /* refused: al cleared, upper bits are the old count */
    dst = self + (uint32_t)offsetof(Buffer2240, buffer) + old;
    args[0] = n;
    guest_call(MEM_COPY_VA, dst, src, 1, args);
    o->used = next;
    return (dst & ~0xFFu) | 1u;         /* accepted: al set, upper bits are the destination */
}

void objects_glue_buffer_grow(void)
{
    uint32_t self = g_ecx;
    g_eax = buffer_grow(self, GUEST(Buffer2240, self), guest_arg(0), guest_arg(1));
    guest_return(8);
}

int objects_writes_buffer_grow(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Buffer2240, buffer), BUFFER_CAPACITY);
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Buffer2240, used), sizeof(uint32_t));
}

/* 0x0008C110: empty the object's fixed buffer: the used count goes back to 0, the bytes
 * stay as they are. */
static void buffer_empty(Buffer2240 *o) { o->used = 0; }

/* thiscall, no arguments, no result (the caller's eax passes through) */
void objects_glue_buffer_empty(void)
{
    buffer_empty(GUEST(Buffer2240, g_ecx));
    guest_return(0);
}

int objects_writes_buffer_empty(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Buffer2240, used), sizeof(uint32_t));
}

/* 0x000D3D70: hand this setup's request to a slot object. The request and the
 * caller's three floats are kept (+0x24..+0x30) and the flags byte gains bit 2;
 * without bit 1 nothing else happens and the answer is false. With it, a held
 * object whose definition key differs from the request's is let go (slot
 * cleared, flags bit 8 cleared and bit 2 set) and a fresh one is taken from
 * the pool (0x000D03C0); no object to be had answers false. The object gets
 * mode 1, or 2/3 by the request's kind when the flags' bit 0 is set, the three
 * dwords at +0x34, the setup as its slot (0x000CFE50), flag bit 1, and the
 * floats at +0x1C/+0x48/+0x4C. al says whether an object was set up. */
typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t object;             /* +0x04  the slot object held */
    uint8_t  unknown_0x08[0x1C];
    uint32_t request;            /* +0x24  the request record */
    float    arg_0x28;           /* +0x28  -> object +0x48 */
    float    arg_0x2C;           /* +0x2C  -> object +0x4C */
    float    arg_0x30;           /* +0x30  -> object +0x1C */
    uint32_t at_0x34;            /* +0x34..0x3C copied to the object's +4..+0xC */
    uint32_t at_0x38;
    uint32_t at_0x3C;
    uint8_t  unknown_0x40[0x40];
    uint8_t  flags;              /* +0x80  bit 1 runs the body, bit 0 selects the mode */
} SlotSetup;
typedef struct {
    uint8_t  unknown_0x00[0x0B];
    int8_t   kind;               /* +0x0B */
    uint8_t  unknown_0x0C[0x10];
    uint32_t holder;             /* +0x1C */
} SetupRequest;
typedef struct { uint8_t unknown_0x00[2]; uint16_t word; } SetupHolderWord;  /* +0x02 of the request's holder */
typedef struct { uint8_t unknown_0x00[4]; uint32_t at_0x04[3]; } SetupObjectHead;   /* object +4..+0xC */
typedef struct { uint8_t unknown_0x00[0x48]; float at_0x48; float at_0x4C; } SetupObjectTail;
_Static_assert(offsetof(SetupRequest, kind) == 0x0B, "SetupRequest layout");
_Static_assert(offsetof(SetupRequest, holder) == 0x1C, "SetupRequest layout");
_Static_assert(offsetof(SlotSetup, flags) == 0x80, "SlotSetup layout");
_Static_assert(offsetof(SlotSetup, request) == 0x24, "SlotSetup layout");

static uint8_t slot_object_setup(uint32_t self_va, uint32_t request_va, float a28, float a2c, float a30)
{
    SlotSetup *s = GUEST(SlotSetup, self_va);
    s->arg_0x30 = a30;
    s->arg_0x28 = a28;
    s->request = request_va;
    s->arg_0x2C = a2c;
    s->flags = (uint8_t)(s->flags | 4u);
    if (!(s->flags & 2u))
        return 0;

    if (s->object) {
        SlotObject *held = GUEST(SlotObject, s->object);
        if (GUEST(const SlotRequest, request_va)->key !=
            GUEST(const SlotRequest, held->definition)->key) {
            held->slot = 0;
            held->flags = (uint16_t)((held->flags & 0xFEFFu) | 4u);   /* word-wide (kept) */
            s->object = 0;
        }
    }
    if (!s->object) {
        const uint32_t take[1] = { request_va };
        s->object = guest_thiscall(POOL_CONSTRUCT_VA, GUEST_U32(OBJECT_POOL_GLOBAL_VA), 1, take);
        if (!s->object)
            return 0;
    }

    SlotObject *o = GUEST(SlotObject, s->object);
    const SetupRequest *rq = GUEST(const SetupRequest, request_va);
    if (s->flags & 1u) {
        if (rq->kind > 1)
            o->mode = 2;
        else if (GUEST(const SetupHolderWord, rq->holder)->word == 1u)
            o->mode = 3;
        else
            o->mode = 2;
    } else {
        o->mode = 1;
    }
    SetupObjectHead *head = GUEST(SetupObjectHead, s->object);
    head->at_0x04[0] = s->at_0x34;
    head->at_0x04[1] = s->at_0x38;
    head->at_0x04[2] = s->at_0x3C;
    const uint32_t give[2] = { self_va, 0 };
    guest_thiscall(SLOT_GIVE_OBJECT_VA, s->object, 2, give);
    o->flags = (uint16_t)((o->flags & 0xFF00u) | ((o->flags | 2u) & 0xFFu));  /* byte-wide or (kept) */
    o->unknown_0x1C = a30;
    SetupObjectTail *tail = GUEST(SetupObjectTail, s->object);
    tail->at_0x48 = a28;
    tail->at_0x4C = a2c;
    return 1;                              /* the original's ebx := 1 on this path */
}

/* thiscall, (request, float, float, float); ret 0x10; al = 1 when an object was set up, else 0 */
void objects_glue_slot_object_setup(void)
{
    const uint32_t self = g_ecx;            /* the pool and slot calls clobber ecx */
    const uint32_t request = guest_arg(0);
    uint32_t b28 = guest_arg(1), b2c = guest_arg(2), b30 = guest_arg(3);
    float a28, a2c, a30;
    memcpy(&a28, &b28, sizeof a28);
    memcpy(&a2c, &b2c, sizeof a2c);
    memcpy(&a30, &b30, sizeof a30);
    const uint8_t result = slot_object_setup(self, request, a28, a2c, a30);
    g_eax = (g_eax & ~0xFFu) | result;
    guest_return(0x10);
}

int objects_writes_slot_object_setup(GuestRange *out, int max)
{
    const uint32_t self = g_ecx;
    const uint8_t flags = *GUEST(const uint8_t, self + 0x80u);
    const uint32_t held = GUEST_U32(self + 4u);
    int n = add_write_range(out, max, 0, self + 4u, 4);
    n = add_write_range(out, max, n, self + 0x24u, 0x10);
    n = add_write_range(out, max, n, self + 0x80u, 1);
    if (!(flags & 2u))
        return n;
    const uint32_t request = guest_arg(0);
    uint32_t obj = held;
    if (obj && GUEST(const SlotRequest, request)->key !=
               GUEST(const SlotRequest, GUEST(const SlotObject, obj)->definition)->key) {
        n = add_write_range(out, max, n, obj + 0x3Cu, 4);
        n = add_write_range(out, max, n, obj + 0x46u, 2);
        obj = 0;
    }
    if (obj) {                             /* the held object survives and is set up */
        n = add_write_range(out, max, n, obj + 4u, 0x48u);
        n = add_write_range(out, max, n, obj + 0x4Cu, 8u);
    } else {
        n = object_pool_construct_ranges(out, max, n, GUEST_U32(OBJECT_POOL_GLOBAL_VA), request);
    }
    return n;
}

/* What 0x000D3D70 writes at most, whichever of these requests (guest addresses) it is handed, from
 * n on. Of a request only the pool it asks for matters, and whether the held object is let go; both
 * are declared. */
int objects_slot_setup_ranges(GuestRange *out, int max, int n, uint32_t setup_va, const uint32_t *requests, uint32_t count);
int objects_slot_setup_ranges(GuestRange *out, int max, int n, uint32_t setup_va, const uint32_t *requests, uint32_t count)
{
    const SlotSetup *setup = GUEST(const SlotSetup, setup_va);
    bool seen[2] = { false, false };

    n = add_write_range(out, max, n, setup_va + (uint32_t)offsetof(SlotSetup, object), sizeof(uint32_t));
    n = add_write_range(out, max, n, setup_va + (uint32_t)offsetof(SlotSetup, request), 4u * sizeof(uint32_t));
    n = add_write_range(out, max, n, setup_va + (uint32_t)offsetof(SlotSetup, flags), sizeof(uint8_t));
    if (!(setup->flags & 2u))
        return n;
    if (setup->object)
        n = add_write_range(out, max, n, setup->object + (uint32_t)offsetof(SetupObjectHead, at_0x04),
                            (uint32_t)(sizeof(SetupObjectTail) - offsetof(SetupObjectHead, at_0x04)));
    for (uint32_t i = 0; i < count; i++) {
        const bool flagged = (GUEST(const PoolRequest, requests[i])->flags >> 1) & 1;
        if (!seen[flagged])
            n = object_pool_construct_ranges(out, max, n, GUEST_U32(OBJECT_POOL_GLOBAL_VA), requests[i]);
        seen[flagged] = true;
    }
    return n;
}

/* 0x0007B9C0: when the global byte at 0x258B48 is set, mark the tree node at
 * +0x10 with the child-changed mask (0x000E27D0) and hand the object to the
 * holder stored at +0x304C of the object the global at 0x286768 points at
 * (0x00112E90 keeps it in the holder's +0x14). */
#define GLOBAL_258B48_VA 0x00258B48u
#define GLOBAL_286768_VA 0x00286768u
#define MARK_UP_TREE_VA 0x000E27D0u
#define SET_14_IF_CHANGED_VA 0x00112E90u
#define TREE_CHILD_CHANGED_MASK 2u

typedef struct { uint8_t unknown_0x00[0x10]; uint32_t tree_node; } NotifySubject;   /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x304C]; uint32_t holder_0x304C; } Global286768; /* +0x304C */
_Static_assert(offsetof(NotifySubject, tree_node) == 0x10, "NotifySubject layout");
_Static_assert(offsetof(Global286768, holder_0x304C) == 0x304C, "Global286768 layout");

static void flagged_tree_notify(uint32_t self_va)
{
    if (*GUEST(const uint8_t, GLOBAL_258B48_VA) == 0)
        return;
    const uint32_t mask[1] = { TREE_CHILD_CHANGED_MASK };
    guest_thiscall(MARK_UP_TREE_VA, GUEST(const NotifySubject, self_va)->tree_node, 1, mask);
    const uint32_t holder =
        GUEST(const Global286768, GUEST_U32(GLOBAL_286768_VA))->holder_0x304C;
    const uint32_t arg[1] = { self_va };
    guest_thiscall(SET_14_IF_CHANGED_VA, holder, 1, arg);
}

void objects_glue_flagged_tree_notify(void)
{
    flagged_tree_notify(g_ecx);
    guest_return(0);
}

int objects_writes_flagged_tree_notify(GuestRange *out, int max)
{
    if (*GUEST(const uint8_t, GLOBAL_258B48_VA) == 0)
        return 0;
    int n = 0;
    uint32_t node = GUEST_U32(g_ecx + 0x10u);
    while (node && n < max) {                /* mark_up_tree, over-declared: the whole chain */
        out[n].va = node + 0x2Cu; out[n].len = 4; n++;
        node = GUEST(TreeNode, node)->parent;
    }
    const uint32_t holder = GUEST_U32(GUEST_U32(GLOBAL_286768_VA) + 0x304Cu);
    return add_write_range(out, max, n, holder + 0x14u, 4);
}

/* 0x0008C0B0: zero the 0x2230-byte block starting at +0x10 with the byte fill
 * (0x000D51D0), then clear the dword just past it at +0x2240. */
#define MEM_FILL_VA 0x000D51D0u
#define BLOCK_ZERO_SIZE 0x2230u

typedef struct { uint8_t unknown_0x00[0x10]; uint8_t block[]; } ZeroBlock;      /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x2240]; uint32_t at_0x2240; } ZeroTail;  /* +0x2240 */
_Static_assert(offsetof(ZeroBlock, block) == 0x10, "ZeroBlock layout");
_Static_assert(offsetof(ZeroTail, at_0x2240) == 0x2240, "ZeroTail layout");

static void block_zero_init(uint32_t self_va)
{
    const uint32_t size[1] = { BLOCK_ZERO_SIZE };
    guest_call(MEM_FILL_VA, self_va + (uint32_t)offsetof(ZeroBlock, block), 0, 1, size);
    *GUEST(uint32_t, self_va + (uint32_t)offsetof(ZeroTail, at_0x2240)) = 0;
}

void objects_glue_block_zero_init(void)
{
    block_zero_init(g_ecx);
    guest_return(0);
}

int objects_writes_block_zero_init(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + 0x10u, BLOCK_ZERO_SIZE);
    return add_write_range(out, max, n, g_ecx + 0x2240u, 4);
}

/* 0x0008C120: read the next `size` bytes of a saved block: copy them from the read position
 * to `dst` (0x000D5200) and move the position past them. Returns false, with nothing read,
 * when that would run past the block's end (an unsigned test: kept). */
#define SAVED_BLOCK_COPY_VA 0x000D5200u   /* thiscall-like (dst; the source; n on the stack) */

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint8_t  data[BLOCK_ZERO_SIZE];   /* +0x10 */
    uint32_t position;                /* +0x2240  bytes read so far */
} SavedBlock;
_Static_assert(offsetof(SavedBlock, data) == 0x10, "SavedBlock layout");
_Static_assert(offsetof(SavedBlock, position) == 0x2240, "SavedBlock layout");

static bool saved_block_read(uint32_t self, uint32_t dst, uint32_t size)
{
    SavedBlock *block = GUEST(SavedBlock, self);
    const uint32_t position = block->position;
    const uint32_t source = self + (uint32_t)offsetof(SavedBlock, data) + position;

    if (position + size > sizeof block->data)
        return false;
    guest_call(SAVED_BLOCK_COPY_VA, dst, source, 1, &size);
    block->position = position + size;
    return true;
}

/* thiscall, two arguments (destination, byte count); ret 8; the callers read al only */
void objects_glue_saved_block_read(void)
{
    const bool ok = saved_block_read(g_ecx, guest_arg(0), guest_arg(1));
    g_eax = (g_eax & ~0xFFu) | (ok ? 1u : 0u);
    guest_return(8);
}

int objects_writes_saved_block_read(GuestRange *out, int max)
{
    const uint32_t position_at = g_ecx + (uint32_t)offsetof(SavedBlock, position);
    const uint32_t size = guest_arg(1);
    int n = add_write_range(out, max, 0, position_at, sizeof(uint32_t));
    if (GUEST_U32(position_at) + size <= BLOCK_ZERO_SIZE)
        n = add_write_range(out, max, n, guest_arg(0), size);
    return n;
}

/* 0x000C79D0: forward a request to the handler at 0x00174850: the fields at
 * +0x34, +0x38 and +0x90, the inline block at +0x50, and the caller's two
 * arguments; the handler's result is the result. */
#define RANGE_HANDLER_VA 0x00174850u

typedef struct {
    uint8_t  unknown_0x00[0x34];
    uint32_t field_0x34;
    uint32_t field_0x38;
    uint8_t  unknown_0x3c[0x14];
    uint8_t  block_0x50[0x3c];
    uint8_t  unknown_0x8c[4];
    uint32_t field_0x90;
} RangeForwarder;
_Static_assert(offsetof(RangeForwarder, field_0x34) == 0x34, "RangeForwarder layout");
_Static_assert(offsetof(RangeForwarder, field_0x38) == 0x38, "RangeForwarder layout");
_Static_assert(offsetof(RangeForwarder, block_0x50) == 0x50, "RangeForwarder layout");
_Static_assert(offsetof(RangeForwarder, field_0x90) == 0x90, "RangeForwarder layout");

static uint32_t forward_range_request(uint32_t self_va, uint32_t a0, uint32_t a1)
{
    const RangeForwarder *s = GUEST(const RangeForwarder, self_va);
    const uint32_t args[6] = { s->field_0x34, s->field_0x38, s->field_0x90,
                               self_va + (uint32_t)offsetof(RangeForwarder, block_0x50), a0, a1 };
    return guest_thiscall(RANGE_HANDLER_VA, s->field_0x34, 6, args);
}

/* thiscall 2p (ret 8); eax = the handler's result */
void objects_glue_forward_range_request(void)
{
    g_eax = forward_range_request(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int objects_writes_forward_range_request(GuestRange *out, int max)
{
    const RangeForwarder *s = GUEST(const RangeForwarder, g_ecx);
    const uint32_t a1 = guest_arg(1);                       /* the caller's request record */
    int n = add_write_range(out, max, 0, g_ecx, 0x400);     /* the handler works on the object */
    n = add_write_range(out, max, n, s->field_0x34, 0x1000u);
    n = add_write_range(out, max, n, a1, 0x40u);            /* the record on the caller's stack */
    n = add_write_range(out, max, n, GUEST_U32(a1 + 4u), 0x1000u);  /* the block it points at */
    n = add_write_range(out, max, n, GUEST_U32(guest_arg(0) + 4u), 0x1000u);  /* a0's block */
    n = add_write_range(out, max, n, 0x00740000u, 0x1000u);
    return add_write_range(out, max, n, 0x0020A000u, 0x1000u);      /* the counter page */
}

/* 0x0005D8F0: run the constructor step at 0x00134650 on the object, then
 * install its three vtables and return the object. */
#define CONSTRUCT_134650_VA 0x00134650u
#define VTABLE_22A814 0x0022A814u
#define VTABLE_22A804 0x0022A804u
#define VTABLE_22A7D4 0x0022A7D4u

typedef struct { uint32_t vtable_0x00; uint32_t vtable_0x04; uint32_t vtable_0x08; } TripleVtableHead;

static uint32_t construct_vtables_22a7d4(uint32_t self_va)
{
    guest_thiscall(CONSTRUCT_134650_VA, self_va, 0, NULL);
    TripleVtableHead *o = GUEST(TripleVtableHead, self_va);
    o->vtable_0x00 = VTABLE_22A814;
    o->vtable_0x04 = VTABLE_22A804;
    o->vtable_0x08 = VTABLE_22A7D4;
    return self_va;
}

void objects_glue_construct_vtables_22a7d4(void)
{
    g_eax = construct_vtables_22a7d4(g_ecx);
    guest_return(0);
}

int objects_writes_construct_vtables_22a7d4(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x4000);   /* the callee works on the object */
}

/* 0x000D9400: register the object against the record address 0x000D91F0
 * (0x000B3EE2), then store 0x000D9370 as the value at +0x44 of the object
 * *0x00250A5C (0x000D7610) and return the object. */
#define REGISTER_B3EE2_VA 0x000B3EE2u
#define REGISTER_RECORD_D91F0 0x000D91F0u
#define HOLDER_250A5C_VA 0x00250A5Cu
#define EXCHANGE_D7610_VA 0x000D7610u
#define VALUE_D9370 0x000D9370u

static uint32_t register_object_d91f0(uint32_t self_va)
{
    const uint32_t arg[1] = { REGISTER_RECORD_D91F0 };
    guest_thiscall(REGISTER_B3EE2_VA, self_va, 1, arg);
    guest_thiscall(EXCHANGE_D7610_VA, VALUE_D9370, 0, NULL);
    return self_va;
}

void objects_glue_register_object_d91f0(void)
{
    g_eax = register_object_d91f0(g_ecx);
    guest_return(0);
}

int objects_writes_register_object_d91f0(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, GUEST_U32(HOLDER_250A5C_VA) + 0x44u, 4);
    return add_write_range(out, max, n, 0x00287998u, 4);   /* the callee's registry word */
}

/* 0x000D3250: walk the 64 slots of 0x90 bytes and, for each slot in use --
 * flag bit 4 at +0x80 set, or a non-null object at +4 -- run 0x000D3CC0 and
 * 0x000D3EA0 on it. */
#define SLOT_ARRAY_COUNT 0x40u
#define SLOT_ARRAY_STRIDE 0x90u
#define SLOT_UPDATE_D3CC0_VA 0x000D3CC0u
#define SLOT_UPDATE_D3EA0_VA 0x000D3EA0u

typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t object_0x04;
    uint8_t  unknown_0x08[0x78];
    uint8_t  flags_0x80;
} UpdateSlot;
_Static_assert(offsetof(UpdateSlot, object_0x04) == 4, "UpdateSlot layout");
_Static_assert(offsetof(UpdateSlot, flags_0x80) == 0x80, "UpdateSlot layout");

static void update_used_slots(uint32_t self_va)
{
    for (unsigned i = 0; i < SLOT_ARRAY_COUNT; i++) {
        const uint32_t slot = self_va + i * SLOT_ARRAY_STRIDE;
        const UpdateSlot *s = GUEST(const UpdateSlot, slot);
        if (!(s->flags_0x80 & 4u) && !s->object_0x04)
            continue;
        guest_thiscall(SLOT_UPDATE_D3CC0_VA, slot, 0, NULL);
        guest_thiscall(SLOT_UPDATE_D3EA0_VA, slot, 0, NULL);
    }
}

void objects_glue_update_used_slots(void)
{
    update_used_slots(g_ecx);
    guest_return(0);
}

int objects_writes_update_used_slots(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, SLOT_ARRAY_COUNT * SLOT_ARRAY_STRIDE);
    for (uint32_t i = 0; i < SLOT_ARRAY_COUNT && n >= 0; i++) {
        const uint32_t obj = GUEST_U32(g_ecx + i * SLOT_ARRAY_STRIDE + 4u);
        if (obj != 0u)                       /* both callees update its word at +0x46 */
            n = add_write_range(out, max, n, obj + 0x46u, 2u);
    }
    return n;
}

/* 0x0005FF10: refresh the selection cache of a big object. cfg = [self+0xB0],
 * mode = [cfg+0x28]; the flag [mode+0x18] is copied to self+0x56C and, when
 * set, is a kind object: 0x5FE50 (this=0xEA3461B, edx=mode, out pointers
 * self+0x500/+0x504) returns a byte stored at self+0x534. The kind
 * [[mode+0x18]+0x10] picks the list: [mode+0x1C] when it is 10 or 1, null
 * otherwise. 0xE1B10 (this=list, edx=[self+0x568], one stack arg) returns an
 * index; negative leaves self+0x570 zero, otherwise it gets [list+0x84][index]. */
#define SELECTOR_5FE50_VA 0x0005FE50u
#define SELECTOR_E1B10_VA 0x000E1B10u
#define SELECTOR_THIS_EA3461B 0x0EA3461Bu

typedef struct { uint8_t unknown_0x00[0x28]; uint32_t mode_0x28; } SelConfig;      /* +0x28 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t flag_0x18;
                 uint32_t list_0x1C; } SelMode;                                    /* +0x18, +0x1C */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t kind_0x10; } SelKind;        /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x84]; uint32_t items_0x84; } SelList;       /* +0x84 */
typedef struct { uint32_t item_0x00[]; } SelItems;                                 /* the array at +0x84 */

typedef struct { uint8_t unknown_0x00[0xB0];
                 uint32_t config_0x0B0;
                 uint8_t unknown_0x0B4[0x500 - 0xB4];
                 uint32_t out_0x500;
                 uint32_t out_0x504;
                 uint8_t unknown_0x508[0x534 - 0x508];
                 uint8_t byte_0x534;
                 uint8_t unknown_0x535[0x568 - 0x535];
                 uint32_t arg_0x568;
                 uint32_t flag_0x56C;
                 uint32_t sel_0x570; } SelObject;
_Static_assert(offsetof(SelConfig, mode_0x28) == 0x28, "SelConfig mode");
_Static_assert(offsetof(SelMode, flag_0x18) == 0x18, "SelMode flag");
_Static_assert(offsetof(SelMode, list_0x1C) == 0x1C, "SelMode list");
_Static_assert(offsetof(SelKind, kind_0x10) == 0x10, "SelKind kind");
_Static_assert(offsetof(SelList, items_0x84) == 0x84, "SelList items");
_Static_assert(offsetof(SelObject, config_0x0B0) == 0xB0, "SelObject config");
_Static_assert(offsetof(SelObject, out_0x500) == 0x500, "SelObject out_0x500");
_Static_assert(offsetof(SelObject, byte_0x534) == 0x534, "SelObject byte_0x534");
_Static_assert(offsetof(SelObject, arg_0x568) == 0x568, "SelObject arg_0x568");
_Static_assert(offsetof(SelObject, flag_0x56C) == 0x56C, "SelObject flag_0x56C");
_Static_assert(offsetof(SelObject, sel_0x570) == 0x570, "SelObject sel_0x570");

static uint32_t refresh_selection(uint32_t self_va)
{
    SelObject *o = GUEST(SelObject, self_va);
    const uint32_t mode = GUEST(const SelConfig, o->config_0x0B0)->mode_0x28;
    const uint32_t flag = GUEST(const SelMode, mode)->flag_0x18;
    uint32_t list, probe;
    int32_t index;
    o->flag_0x56C = flag;
    if (flag == 0)
        return flag;
    {
        uint32_t outs[2] = { self_va + offsetof(SelObject, out_0x500),
                             self_va + offsetof(SelObject, out_0x504) };
        o->byte_0x534 = (uint8_t)guest_call_raw(SELECTOR_5FE50_VA, SELECTOR_THIS_EA3461B,
                                                mode, 2, outs);
    }
    {
        const uint32_t kind = GUEST(const SelKind, flag)->kind_0x10;
        list = (kind == 10u || kind == 1u) ? GUEST(const SelMode, mode)->list_0x1C : 0u;
    }
    probe = o->arg_0x568;
    index = (int32_t)guest_call_raw(SELECTOR_E1B10_VA, list, probe, 1, &probe);
    if (index < 0) {
        o->sel_0x570 = 0u;
        return 0u;
    }
    o->sel_0x570 = GUEST(const SelItems, GUEST(const SelList, list)->items_0x84)
                   ->item_0x00[(uint32_t)index];
    return o->sel_0x570;
}

void objects_glue_refresh_selection(void)
{
    g_eax = refresh_selection(g_ecx);
    guest_return(0);
}

int objects_writes_refresh_selection(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SelObject, out_0x500), 8u);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SelObject, byte_0x534), 1u);
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SelObject, flag_0x56C), 8u);
}


/* 0x0009BF40: record the caller's byte at self + 0x117 and, when there is a group at
 * [self + 0x10], tail-jump node_group_set_flag20 on it. The byte passed on, in the
 * argument slot, is 1 only when the caller's byte and the one at +0x116 are both set.
 * The callee's ret 4 pops the slot; without a group the routine returns self itself. */
#define NODE_GROUP_SET_9BF40_VA 0x00021E10u

typedef struct { uint8_t unknown_0x00[0x116]; uint8_t gate_0x116, flag_byte_0x117; } ObjectFlag117;
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t group_0x10; } ObjectGroup10;
_Static_assert(offsetof(ObjectFlag117, flag_byte_0x117) == 0x117, "ObjectFlag117");
_Static_assert(offsetof(ObjectGroup10, group_0x10) == 0x10, "ObjectGroup10");

/* `slot` is the caller's argument byte; false when there is no group to pass it to. */
static bool forward_flag(uint32_t self, uint8_t *slot)
{
    ObjectFlag117 *o = GUEST(ObjectFlag117, self);
    const uint32_t group = GUEST(const ObjectGroup10, self)->group_0x10;
    o->flag_byte_0x117 = *slot;
    if (!group)
        return false;
    *slot = *slot && o->gate_0x116;
    guest_tail_jump(NODE_GROUP_SET_9BF40_VA, group);
    return true;
}

void objects_glue_forward_flag(void)
{
    const uint32_t self = g_ecx;
    if (!forward_flag(self, GUEST(uint8_t, g_esp + 4u))) {
        g_eax = self;
        guest_return(4);
    }
}

int objects_writes_forward_flag(GuestRange *out, int max)
{
    const uint32_t grp = GUEST(const ObjectGroup10, g_ecx)->group_0x10;
    const NodeGroup *g = GUEST(const NodeGroup, grp);
    int n = add_write_range(out, max, 0, g_ecx + 0x117u, 1u);
    if (!grp)
        return n;
    n = add_write_range(out, max, n, grp + (uint32_t)offsetof(NodeGroup, flags), sizeof g->flags);
    n = add_write_range(out, max, n, g->node + (uint32_t)offsetof(TreeNode, flags), sizeof(uint32_t));
    for (int32_t i = 0; i < g->member_count && n >= 0; i++)
        n = add_write_range(out, max, n, GUEST(const uint32_t, g->members)[i] + (uint32_t)offsetof(TreeNode, flags),
                            sizeof(uint32_t));
    return n;
}

/* 0x00125040: read a float triple out of the object attached at self + 0x18.
 * With the attachment's word at +4 zero, write nothing and return 0. Else ask
 * attached_byte_29 (result parked in a frame byte nobody reads): with that
 * byte zero the triple comes from the globals 0x278BEC..0x278BF4; else from
 * the object at [[self+0x18]+0x20]'s +0x3C entry, floats +0x50..0x58.
 * thiscall, 1 stack arg (out triple); ret 4; eax = out, or 0. */
#define ATTACHED_BYTE_125040_VA 0x000BAF50u

typedef struct { uint8_t unknown_0x00[0x18]; uint32_t attachment_0x18; } SelfAttach18;
typedef struct { uint32_t unknown_0x00; uint32_t ready_0x04; uint8_t unknown_0x08[0x18]; uint32_t object_0x20; } AttachHolder;
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t entry_0x3C; } ObjectEntry3C;
typedef struct { uint8_t unknown_0x00[0x50]; float vec_0x50[3]; } EntryVec3;
_Static_assert(offsetof(SelfAttach18, attachment_0x18) == 0x18, "SelfAttach18");
_Static_assert(offsetof(AttachHolder, ready_0x04) == 4, "AttachHolder");
_Static_assert(offsetof(AttachHolder, object_0x20) == 0x20, "AttachHolder");
_Static_assert(offsetof(ObjectEntry3C, entry_0x3C) == 0x3C, "ObjectEntry3C");
_Static_assert(offsetof(EntryVec3, vec_0x50) == 0x50, "EntryVec3");

static void copy_float_triple(uint32_t dst, const float *src)
{
    float *d = GUEST(float, dst);
    d[0] = src[0];
    d[1] = src[1];
    d[2] = src[2];
}

static uint32_t attachment_vec3(uint32_t self, uint32_t out, uint32_t byte_slot)
{
    const uint32_t att = GUEST(const SelfAttach18, self)->attachment_0x18;
    if (GUEST(const AttachHolder, att)->ready_0x04 == 0u)
        return 0u;
    const uint32_t obj = GUEST(const AttachHolder, att)->object_0x20;
    const uint32_t args[1] = { byte_slot };
    guest_call(ATTACHED_BYTE_125040_VA, obj, 0, 1, args);
    if (*GUEST(const uint8_t, byte_slot) == 0u)
        copy_float_triple(out, GUEST(const float, 0x00278BECu));
    else
        copy_float_triple(out, GUEST(const EntryVec3,
            GUEST(const ObjectEntry3C, obj)->entry_0x3C)->vec_0x50);
    return out;
}

void objects_glue_attachment_vec3(void)
{
    g_eax = attachment_vec3(g_ecx, guest_arg(0), g_esp - 4u);
    guest_return(4);
}

int objects_writes_attachment_vec3(GuestRange *out, int max)
{
    const uint32_t att = GUEST(const SelfAttach18, g_ecx)->attachment_0x18;
    if (GUEST(const AttachHolder, att)->ready_0x04 == 0u)
        return 0;
    return add_write_range(out, max, 0, guest_arg(0), 12u);
}

/* 0x000D1C80: walk the two object tables of self (256 slots at +0x454,
 * 16 at +0x898); for every object whose u16 state at +0x44 is nonzero and
 * whose mode byte at [[obj+0x40]+9] selects a bit present in the caller's
 * mask byte, set bit 0x10 of its flag byte at +0x46.
 * thiscall, 1 stack arg; ret 4. */
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t mode_0x40; } ObjMode40;
typedef struct { uint8_t unknown_0x00[0x44]; uint16_t state_0x44; uint8_t flag_0x46; } ObjFlag46;
typedef struct { uint8_t unknown_0x00[9]; uint8_t shift_0x09; } ModeShift09;
_Static_assert(offsetof(ObjMode40, mode_0x40) == 0x40, "ObjMode40");
_Static_assert(offsetof(ObjFlag46, state_0x44) == 0x44, "ObjFlag46");
_Static_assert(offsetof(ObjFlag46, flag_0x46) == 0x46, "ObjFlag46");
_Static_assert(offsetof(ModeShift09, shift_0x09) == 9, "ModeShift09");

#define FLAG_TABLE1_454 0x454u
#define FLAG_TABLE2_898 0x898u

static void flag_objects_table(uint32_t table, uint32_t count, uint32_t mask)
{
    const uint32_t *slots = GUEST(const uint32_t, table);
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t obj = slots[i];      /* no null test in the original either */
        if (GUEST(const ObjFlag46, obj)->state_0x44 == 0u)
            continue;
        const uint32_t mode = GUEST(const ObjMode40, obj)->mode_0x40;
        const uint32_t shift = GUEST(const ModeShift09, mode)->shift_0x09 & 31u;
        if (((mask & 0xFFu) & ((1u << shift) & 0xFFu)) != 0u) {
            ObjFlag46 *o = GUEST(ObjFlag46, obj);
            o->flag_0x46 = (uint8_t)(o->flag_0x46 | 0x10u);
        }
    }
}

static void flag_objects(uint32_t self, uint32_t mask)
{
    flag_objects_table(self + FLAG_TABLE1_454, 0x100u, mask);
    flag_objects_table(self + FLAG_TABLE2_898, 0x10u, mask);
}

void objects_glue_flag_objects(void)
{
    flag_objects(g_ecx, guest_arg(0));
    guest_return(4);
}

int objects_writes_flag_objects(GuestRange *out, int max)
{
    int n = 0;
    for (uint32_t t = 0; t < 2u; t++) {
        const uint32_t table = g_ecx + (t == 0u ? FLAG_TABLE1_454 : FLAG_TABLE2_898);
        const uint32_t count = t == 0u ? 0x100u : 0x10u;
        const uint32_t *slots = GUEST(const uint32_t, table);
        for (uint32_t i = 0; i < count; i++) {
            n = add_write_range(out, max, n, slots[i] + 0x46u, 1u);
            if (n < 0) return n;
        }
    }
    return n;
}

/* 0x00050F30: after a no-op call, copy self's float at +0x18 into five
 * slots (+0x1E0..+0x200), zero a run of dwords, and stamp two float bit
 * patterns at +0x78/+0x7C. thiscall, no stack args; ret; eax = 0. */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    float    src_0x18;
    uint8_t  unknown_0x1C[0x5C];
    uint32_t magic_0x78;
    uint32_t magic_0x7C;
    uint8_t  unknown_0x80[0x160];
    float    a_1E0;
    float    b_1E4;
    float    c_1E8;
    uint32_t zero_1EC;
    uint8_t  unknown_1F0[0xC];
    float    d_1FC;
    float    e_200;
    uint32_t zero_204;
    uint8_t  unknown_208[0xC];
    uint32_t zero_214;
    uint32_t zero_218;
    uint32_t zero_21C;
    uint8_t  unknown_220[0xC];
    uint32_t zero_22C;
    uint32_t zero_230;
    uint32_t zero_234;
    uint8_t  unknown_238[0xC];
    uint32_t zero_244;
    uint32_t zero_248;
    uint32_t zero_24C;
} Obj50F30;
_Static_assert(offsetof(Obj50F30, src_0x18) == 0x18, "Obj50F30");
_Static_assert(offsetof(Obj50F30, magic_0x78) == 0x78, "Obj50F30");
_Static_assert(offsetof(Obj50F30, a_1E0) == 0x1E0, "Obj50F30");
_Static_assert(offsetof(Obj50F30, zero_204) == 0x204, "Obj50F30");
_Static_assert(offsetof(Obj50F30, zero_24C) == 0x24C, "Obj50F30");

static void reset_state_50f30(uint32_t self)
{
    Obj50F30 *o = GUEST(Obj50F30, self);
    guest_call_raw(0x00029B30u, self, 0u, 0u, NULL);
    const float v = o->src_0x18;
    o->a_1E0 = v;
    o->c_1E8 = v;
    o->zero_1EC = 0u;
    o->b_1E4 = v;
    o->zero_204 = 0u;
    o->e_200 = v;
    o->d_1FC = v;
    o->zero_214 = o->zero_218 = o->zero_21C = 0u;
    o->zero_22C = o->zero_230 = o->zero_234 = 0u;
    o->zero_244 = o->zero_248 = o->zero_24C = 0u;
    o->magic_0x78 = 0x7F7FFFFFu;
    o->magic_0x7C = 0x9A3F1252u;
}

void objects_glue_reset_state(void)
{
    reset_state_50f30(g_ecx);
    g_eax = 0u;
    guest_return(0);
}

int objects_writes_reset_state(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + 0x78u, 8u);
    n = add_write_range(out, max, n, g_ecx + 0x1E0u, 0x10u);
    n = add_write_range(out, max, n, g_ecx + 0x1FCu, 0xCu);
    n = add_write_range(out, max, n, g_ecx + 0x214u, 0xCu);
    n = add_write_range(out, max, n, g_ecx + 0x22Cu, 0xCu);
    return add_write_range(out, max, n, g_ecx + 0x244u, 0xCu);
}

/* 0x0007B9F0: scatter-copy from self into the object three links away
 * (dst = [[[self+0x54]+0x34]+0x134]): float pairs and dword pairs from
 * self's 0x1DC..0x25C window land in dst's 0x8C..0x10C window. thiscall,
 * no stack args; ret; eax = dst. */
typedef struct {
    uint8_t  unknown_0x00[0x34];
    uint32_t link_0x34;
} Link7B9F0;

typedef struct {
    uint8_t  unknown_0x00[0x134];
    uint32_t dst_0x134;
} Mid7B9F0;
_Static_assert(offsetof(Mid7B9F0, dst_0x134) == 0x134, "Mid7B9F0");

typedef struct {
    uint8_t  unknown_0x00[0x54];
    uint32_t ref_0x54;
    uint8_t  unknown_0x58[0x184];
    float    f_1DC;
    uint8_t  unknown_1E0[4];
    float    f_1E4;
    uint8_t  unknown_1E8[0xC];
    float    f_1F4;
    uint8_t  unknown_1F8[4];
    float    f_1FC;
    uint8_t  unknown_200[0xC];
    uint32_t d_20C;
    uint8_t  unknown_210[4];
    uint32_t d_214;
    uint8_t  unknown_218[0xC];
    float    f_224;
    uint8_t  unknown_228[4];
    float    f_22C;
    uint8_t  unknown_230[0xC];
    float    f_23C;
    uint8_t  unknown_240[4];
    float    f_244;
    uint8_t  unknown_248[0xC];
    uint32_t d_254;
    uint8_t  unknown_258[4];
    uint32_t d_25C;
} Self7B9F0;
_Static_assert(offsetof(Self7B9F0, ref_0x54) == 0x54, "Self7B9F0");
_Static_assert(offsetof(Self7B9F0, f_1DC) == 0x1DC, "Self7B9F0");
_Static_assert(offsetof(Self7B9F0, d_20C) == 0x20C, "Self7B9F0");
_Static_assert(offsetof(Self7B9F0, d_214) == 0x214, "Self7B9F0");
_Static_assert(offsetof(Self7B9F0, f_224) == 0x224, "Self7B9F0");
_Static_assert(offsetof(Self7B9F0, f_22C) == 0x22C, "Self7B9F0");
_Static_assert(offsetof(Self7B9F0, f_23C) == 0x23C, "Self7B9F0");
_Static_assert(offsetof(Self7B9F0, f_244) == 0x244, "Self7B9F0");
_Static_assert(offsetof(Self7B9F0, d_254) == 0x254, "Self7B9F0");
_Static_assert(offsetof(Self7B9F0, d_25C) == 0x25C, "Self7B9F0");

typedef struct {
    uint8_t  unknown_0x00[0x8C];
    float    a_8C;
    float    b_90;
    float    c_94;
    uint8_t  unknown_98[0xC];
    float    d_A4;
    float    e_A8;
    float    f_AC;
    uint8_t  unknown_B0[0xC];
    uint32_t g_BC;
    uint32_t h_C0;
    uint32_t i_C4;
    uint8_t  unknown_C8[0xC];
    float    j_D4;
    float    k_D8;
    float    l_DC;
    uint8_t  unknown_E0[0xC];
    float    m_EC;
    float    n_F0;
    float    o_F4;
    uint8_t  unknown_F8[0xC];
    uint32_t p_104;
    uint32_t q_108;
    uint32_t r_10C;
} Dst7B9F0;
_Static_assert(offsetof(Dst7B9F0, a_8C) == 0x8C, "Dst7B9F0");
_Static_assert(offsetof(Dst7B9F0, r_10C) == 0x10C, "Dst7B9F0");

static uint32_t scatter_copy_7b9f0(uint32_t self)
{
    const Self7B9F0 *s = GUEST(const Self7B9F0, self);
    const uint32_t mid = GUEST(const Link7B9F0, s->ref_0x54)->link_0x34;
    const uint32_t dst = GUEST(const Mid7B9F0, mid)->dst_0x134;
    Dst7B9F0 *d = GUEST(Dst7B9F0, dst);
    d->a_8C = d->b_90 = x87_float_copy(s->f_1DC);
    d->c_94 = x87_float_copy(s->f_1E4);
    d->d_A4 = d->e_A8 = x87_float_copy(s->f_1F4);
    d->f_AC = x87_float_copy(s->f_1FC);
    d->g_BC = d->h_C0 = s->d_20C;
    d->i_C4 = s->d_214;
    d->j_D4 = d->k_D8 = x87_float_copy(s->f_224);
    d->l_DC = x87_float_copy(s->f_22C);
    d->m_EC = d->n_F0 = x87_float_copy(s->f_23C);
    d->o_F4 = x87_float_copy(s->f_244);
    d->p_104 = d->q_108 = s->d_254;
    d->r_10C = s->d_25C;
    return dst;
}

void objects_glue_scatter_copy(void)
{
    g_eax = scatter_copy_7b9f0(g_ecx);
    guest_return(0);
}

int objects_writes_scatter_copy(GuestRange *out, int max)
{
    const Self7B9F0 *s = GUEST(const Self7B9F0, g_ecx);
    const uint32_t mid = GUEST(const Link7B9F0, s->ref_0x54)->link_0x34;
    const uint32_t dst = GUEST(const Mid7B9F0, mid)->dst_0x134;
    int n = add_write_range(out, max, 0, dst + 0x8Cu, 0xCu);
    n = add_write_range(out, max, n, dst + 0xA4u, 0xCu);
    n = add_write_range(out, max, n, dst + 0xBCu, 0xCu);
    n = add_write_range(out, max, n, dst + 0xD4u, 0xCu);
    n = add_write_range(out, max, n, dst + 0xECu, 0xCu);
    return add_write_range(out, max, n, dst + 0x104u, 0xCu);
}

/* 0x00089A20: construct a 0x3C-byte object: the base constructor runs
 * first, then the class word 0x22EB5C overwrites +0, the fields at
 * +8..+0x18 clear, and the embedded block at +0x1C gets its back-pointer
 * (+0x38 := &block) and a count of 1 with six zero dwords. */
typedef struct {
    uint32_t class_0x00;
    uint32_t link_0x04;
    uint32_t z_0x08;
    uint32_t z_0x0C;
    uint32_t z_0x10;
    uint8_t  b_0x14;
    uint8_t  pad_0x15[3];
    uint32_t z_0x18;
    uint32_t blk_0x1C[7];
    uint32_t back_0x38;
} Obj89A20;
_Static_assert(offsetof(Obj89A20, blk_0x1C) == 0x1C, "Obj89A20");
_Static_assert(offsetof(Obj89A20, back_0x38) == 0x38, "Obj89A20");

static void construct_record_object(uint32_t self)
{
    Obj89A20 *p = GUEST(Obj89A20, self);
    int i;
    p->class_0x00 = 0x0022EB5Cu;
    p->z_0x08 = 0u;
    p->z_0x0C = 0u;
    p->z_0x10 = 0u;
    p->b_0x14 = 0u;
    p->z_0x18 = 0u;
    p->back_0x38 = self + offsetof(Obj89A20, blk_0x1C);
    p->blk_0x1C[0] = 1u;
    for (i = 1; i <= 6; i++)
        p->blk_0x1C[i] = 0u;
}
void objects_glue_construct_record_object(void)
{
    const uint32_t self = g_ecx;   /* the callee may clobber ecx */
    guest_call_raw(0x000899E0u, self, 0u, 0u, 0);
    construct_record_object(self);
    g_eax = self;
    guest_return(0);
}
int objects_writes_construct_record_object(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x3Cu);
}

/* 0x000D36C0: build a 64-entry array: run the pending constructor on each
 * 0x90-byte slot, then the stride-0x50 fill (fill float before each zero
 * dword from +0x2440), then -1 marks at +0x3804/+0x3808 and a zero byte
 * at +0x3800. eax = self. */
typedef struct {
    float    fill_0x00;
    uint32_t zero_0x04;
    uint8_t  unknown_0x08[0x48];
} SlotD36C0;
_Static_assert(sizeof(SlotD36C0) == 0x50, "SlotD36C0");

typedef struct {
    uint8_t   unknown_0x00[0x2440];
    SlotD36C0 slots_0x2440[64];
} BodyD36C0;
_Static_assert(offsetof(BodyD36C0, slots_0x2440) == 0x2440, "BodyD36C0");

typedef struct {
    uint8_t  unknown_0x00[0x3800];
    uint8_t  flag_0x3800;
    uint8_t  unknown_3801[3];
    uint32_t mark_0x3804;
    uint32_t mark_0x3808;
} TailD36C0;
_Static_assert(offsetof(TailD36C0, mark_0x3804) == 0x3804, "TailD36C0");

static void fill_pending_array_tail(uint32_t self)
{
    const float fill = *GUEST(const float, 0x002262E8u);
    BodyD36C0 *b = GUEST(BodyD36C0, self);
    TailD36C0 *t = GUEST(TailD36C0, self);
    int i;
    for (i = 0; i < 0x40; i++) {
        b->slots_0x2440[i].fill_0x00 = fill;
        b->slots_0x2440[i].zero_0x04 = 0u;
    }
    t->flag_0x3800 = 0u;
    t->mark_0x3804 = 0xFFFFFFFFu;
    t->mark_0x3808 = 0xFFFFFFFFu;
}
void objects_glue_construct_pending_array(void)
{
    const uint32_t self = g_ecx;
    int i;
    for (i = 0; i < 0x40; i++)
        guest_call_raw(0x000D3C80u, self + (uint32_t)i * 0x90u, 0u, 0u, 0);
    fill_pending_array_tail(self);
    g_eax = self;
    guest_return(0);
}
int objects_writes_construct_pending_array(GuestRange *out, int max)
{
    int n = 0;
    int i;
    for (i = 0; i < 0x40; i++)
        n = add_write_range(out, max, n, g_ecx + (uint32_t)i * 0x90u, 0x81u);
    n = add_write_range(out, max, n, g_ecx + 0x2440u, 0x1404u);
    return add_write_range(out, max, n, g_ecx + 0x3800u, 1u);
}

/* 0x000E9DD0: construct a 0x27C-byte object: class word 0x234BF0, a
 * zeroed field set, the sub-block at +0x200 handed to the range
 * initialiser, and two floats from the global block. eax = self. */
typedef struct {
    uint8_t  unknown_0x00[0xD4];
    uint32_t z_0xD4;
    uint8_t  b_0xD8;
    uint8_t  b_0xD9;
    uint8_t  unknown_0xDA[0x12];
    uint32_t z_0xEC;
    uint32_t z_0xF0;
    uint8_t  unknown_0xF4[0xF8];
    float    f_0x1EC;
    float    f_0x1F0;
    uint32_t z_0x1F4;
    uint8_t  unknown_0x1F8[0x28];
    uint8_t  b_0x220;
    uint8_t  unknown_0x221[0x57];
    uint32_t z_0x278;
} TailE9DD0;
_Static_assert(offsetof(TailE9DD0, z_0x278) == 0x278, "TailE9DD0");

static void construct_range_object_tail(uint32_t self)
{
    const float k = *GUEST(const float, 0x00229940u);
    TailE9DD0 *t = GUEST(TailE9DD0, self);
    t->b_0x220 = 0u;
    t->z_0x278 = 0u;
    t->z_0xD4 = 0u;
    t->z_0x1F4 = 0u;
    t->z_0xF0 = 0u;
    t->z_0xEC = 0u;
    t->b_0xD8 = 0u;
    t->b_0xD9 = 0u;
    t->f_0x1EC = k;
    t->f_0x1F0 = k;
}
void objects_glue_construct_range_object(void)
{
    const uint32_t self = g_ecx;
    *GUEST(uint32_t, self) = 0x00234BF0u;
    *GUEST(uint32_t, self + 0xD0u) = 0u;
    guest_call_raw(0x000D8380u, self + 0x200u, 0u, 0u, 0);
    construct_range_object_tail(self);
    g_eax = self;
    guest_return(0);
}
int objects_writes_construct_range_object(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 4u);
    n = add_write_range(out, max, n, g_ecx + 0xD0u, 0xAu);
    n = add_write_range(out, max, n, g_ecx + 0xECu, 8u);
    n = add_write_range(out, max, n, g_ecx + 0x1ECu, 0xCu);
    n = add_write_range(out, max, n, g_ecx + 0x200u, 0x18u);
    n = add_write_range(out, max, n, g_ecx + 0x220u, 1u);
    return add_write_range(out, max, n, g_ecx + 0x278u, 4u);
}

/* 0x000AF5B0: build a 40-entry array of 0x110-byte elements from +0x10:
 * run the constructor on each, then write each element's address into
 * the pointer table at +0x2A80, and 0x28 at +0x2B20. Returns self. */
typedef struct {
    uint8_t  unknown_0x00[0x2A80];
    uint32_t tbl_0x2A80[40];
    uint32_t count_0x2B20;
} TableAF5B0;
_Static_assert(offsetof(TableAF5B0, count_0x2B20) == 0x2B20, "TableAF5B0");

static void fill_ptr_table(uint32_t self)
{
    TableAF5B0 *t = GUEST(TableAF5B0, self);
    int i;
    for (i = 0; i < 0x28; i++)
        t->tbl_0x2A80[i] = self + (uint32_t)i * 0x110u;
    t->count_0x2B20 = 0x28u;
}
void objects_glue_construct_ptr_array_af5b0(void)
{
    const uint32_t self = g_ecx;
    int i;
    for (i = 0; i < 0x28; i++)
        guest_call_raw(0x000E2300u, self + 0x10u + (uint32_t)i * 0x110u, 0u, 0u, 0);
    fill_ptr_table(self);
    g_eax = self;
    guest_return(0);
}
int objects_writes_construct_ptr_array_af5b0(GuestRange *out, int max)
{
    int n = 0;
    int i;
    for (i = 0; i < 0x28; i++) {
        n = add_write_range(out, max, n, g_ecx + 0x10u + (uint32_t)i * 0x110u, 0x50u);
        n = add_write_range(out, max, n, g_ecx + 0xE0u + (uint32_t)i * 0x110u, 0x14u);
    }
    n = add_write_range(out, max, n, g_ecx + 0x2A80u, 0xA0u);
    return add_write_range(out, max, n, g_ecx + 0x2B20u, 4u);
}

/* 0x000D2200: hand a slot over to a new owner, or release it.

 * self holds a node at +0x00, the current owner at +0x08 and a tag at +0x0C.
 * The node's object (node+0x04) carries a record at +0x40 whose unsigned byte at
 * +8 is the slot's priority.

 * With a priority, and the slot's own priority not above the record's, the
 * owner is released (flags_46_update) unless the slot already belongs to the
 * new owner, in which case the slot is emptied instead. Either way the new
 * owner and the tag land in the slot. Without a priority the slot is simply
 * taken over.

 * The return value is the low byte written over whatever the last load or
 * callee left in the return register, so three of the five paths return
 * register residue: the entry
 * value on the no-node path, the released object on the release paths, and the
 * record pointer on the emptying path. */
typedef struct {
    uint8_t unknown_0x00[4];
    uint32_t object_0x04;            /* +0x04 the object carrying the record */
} NodeD2200;
typedef struct {
    uint8_t unknown_0x00[0x40];
    uint32_t record_0x40;            /* +0x40 */
} ObjectD2200;
typedef struct {
    uint8_t unknown_0x00[8];
    uint8_t priority_0x08;           /* +0x08 */
} RecordD2200;
typedef struct {
    uint32_t node_0x00;              /* +0x00 */
    uint8_t unknown_0x04[4];
    uint32_t owner_0x08;             /* +0x08 */
    uint32_t tag_0x0C;               /* +0x0C */
} SlotD2200;
_Static_assert(offsetof(NodeD2200, object_0x04) == 0x04, "NodeD2200 layout");
_Static_assert(offsetof(ObjectD2200, record_0x40) == 0x40, "ObjectD2200 layout");
_Static_assert(offsetof(RecordD2200, priority_0x08) == 0x08, "RecordD2200 layout");
_Static_assert(offsetof(SlotD2200, owner_0x08) == 0x08, "SlotD2200 layout");
_Static_assert(offsetof(SlotD2200, tag_0x0C) == 0x0C, "SlotD2200 layout");

/* the record the priority is read from lives at object+0x40 of the node's
 * object; the two null guards and their return-register consequences live at
 * the call site, since the original zeroes the register only on the second
 * one */

static uint32_t slot_take_or_release(uint32_t self, uint32_t want_rec, uint32_t owner,
                                     uint32_t entry_return)
{
    SlotD2200 *slot = GUEST(SlotD2200, self);
    const uint32_t node = slot->node_0x00;
    if (node == 0) {
        /* no node at all: the return register is still the caller's */
        slot->owner_0x08 = owner;
        slot->tag_0x0C = want_rec;
        return (entry_return & ~0xFFu) | 1u;
    }
    const uint32_t object_va = GUEST(const NodeD2200, node)->object_0x04;
    if (object_va == 0) {
        /* the load of the object zeroed the return register before the branch */
        slot->owner_0x08 = owner;
        slot->tag_0x0C = want_rec;
        return 1u;
    }
    const uint32_t record = GUEST(const ObjectD2200, object_va)->record_0x40;
    const uint32_t rec_va = record;
    const uint8_t want = GUEST(const RecordD2200, want_rec)->priority_0x08;
    const uint8_t have = GUEST(const RecordD2200, rec_va)->priority_0x08;
    if (want > have) {
        /* the would-be owner is released and the slot left alone */
        const uint32_t released = guest_call(0x000CFCE0u, owner, 0u, 0u, NULL);
        return released & ~0xFFu;
    }
    if (node != owner) {
        const uint32_t released = guest_call(0x000CFCE0u, node, 0u, 0u, NULL);
        slot->owner_0x08 = owner;
        slot->tag_0x0C = want_rec;
        return (released & ~0xFFu) | 1u;
    }
    /* already ours: empty the slot, and the return register keeps the record pointer */
    slot->owner_0x08 = owner;
    slot->tag_0x0C = want_rec;
    slot->node_0x00 = 0;
    return (record & ~0xFFu) | 1u;
}

void objects_glue_slot_take_or_release(void)
{
    const uint32_t eax_in = g_eax;
    g_eax = slot_take_or_release(g_ecx, guest_arg(0), guest_arg(1), eax_in);
    guest_return(8);
}

int objects_writes_slot_take_or_release(GuestRange *out, int max)
{
    const uint32_t self = g_ecx;
    const uint32_t want_rec = guest_arg(0);
    const uint32_t owner = guest_arg(1);
    const uint32_t node = GUEST_U32(self);
    int n = add_write_range(out, max, 0, self + 0x08u, 4u);
    n = add_write_range(out, max, n, self + 0x0Cu, 4u);
    n = add_write_range(out, max, n, self, 4u);
    /* flags_46_update on whichever handle is released */
    const uint32_t own_obj = GUEST_U32(owner + 4u);
    n = add_write_range(out, max, n, own_obj + 0x46u, 2u);
    if (node != 0) {
        const uint32_t node_obj = GUEST_U32(node + 4u);
        n = add_write_range(out, max, n, node_obj + 0x46u, 2u);
    }
    (void)want_rec;
    return n;
}

/* 0x00181490: construct a buffered object.

 * Registers an SEH frame (handler 0x001AD1F8) around the construction, sets
 * state to 1, zeroes the buffer pair and the field at +0x14, stores the
 * vtable, and hands the inline buffer — self aligned up past +0x2F — with its
 * size 0x4000 to set_8_c, which lands them at +0x08/+0x0C. The SEH frame
 * lives entirely in the frame below entry esp and restores the chain before
 * returning, so its only visible trace is the chain value passing through.
 * Returns self. */
typedef struct {
    uint32_t vtable_0x00;
    uint32_t state_0x04;
    uint32_t buf_0x08;
    uint32_t size_0x0C;
    uint32_t field_0x10;
    int32_t field_0x14;
} Buffered181490;
_Static_assert(sizeof(Buffered181490) == 0x18, "Buffered181490 size");

#define BUFFERED_VTABLE_181490 0x0023D7B8u
#define BUFFERED_HANDLER_181490 0x001AD1F8u
#define BUFFERED_SIZE_181490 0x4000u

static uint32_t construct_buffered_object(uint32_t self)
{
    Buffered181490 *o = GUEST(Buffered181490, self);
    o->state_0x04 = 1;
    o->buf_0x08 = 0;
    o->size_0x0C = 0;
    o->field_0x10 = 0;
    o->field_0x14 = -1;
    const uint32_t buf = (self + 0x2Fu) & ~0xFu;
    o->vtable_0x00 = BUFFERED_VTABLE_181490;
    const uint32_t args[2] = { buf, BUFFERED_SIZE_181490 };
    guest_call(0x000B8CE0u, self, 0u, 2, args);
    return self;
}

extern __thread uint32_t g_fs_base;   /* the guest thread's block; its first word, fs:[0], heads the SEH chain */

void objects_glue_construct_buffered_object(void)
{
    const uint32_t esp0 = g_esp;
    const uint32_t self = g_ecx;
    /* the SEH registration, slot for slot, exactly where the original put it */
    GUEST_U32(esp0 - 0x04u) = 0xFFFFFFFFu;
    GUEST_U32(esp0 - 0x08u) = BUFFERED_HANDLER_181490;
    GUEST_U32(esp0 - 0x0Cu) = GUEST_U32(g_fs_base);
    GUEST_U32(g_fs_base) = esp0 - 0x0Cu;
    GUEST_U32(esp0 - 0x10u) = self;
    GUEST_U32(esp0 - 0x14u) = self;
    GUEST_U32(esp0 - 0x04u) = 0u;

    /* the callee's args go below the SEH frame, as the original's pushes put
     * them: guest_call_raw writes at g_esp, and at entry esp it would land on
     * the saved chain slot */
    g_esp = esp0 - 0x18u;
    g_eax = construct_buffered_object(self);
    g_esp = esp0;

    /* the callee's ret 8 leaves the saved chain at [esp+8] of the epilogue */
    GUEST_U32(g_fs_base) = GUEST_U32(esp0 - 0x0Cu);
    guest_return(0);
}

int objects_writes_construct_buffered_object(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = g_ecx;
    out[0].len = 0x18;
    return 1;
}

/* ---------------------------------------------------------------------
 * Batch 42: the boot-time subsystem constructors reached from the title
 * init chain. Each is a thiscall `ret` whose only result is self.
 * ------------------------------------------------------------------- */

/* 0x000CE570: construct the 0x3004-byte record table at self: 0x100
 * entries of 0x2C bytes { -1, 0, 0, 0, 0, 0 } at the head, a zero word
 * at +0x2C00 and a -1-filled block of 0x100 dwords at +0x2C04. */
typedef struct {
    uint32_t mark_0x00;
    uint32_t zero_0x04[4];
    uint8_t unknown_0x14[0x10];
    uint16_t half_0x24;
    uint16_t half_0x26;
    uint8_t unknown_0x28[4];
} Rec2C_570;
_Static_assert(sizeof(Rec2C_570) == 0x2Cu, "record size");
static uint32_t construct_record_table(uint32_t self)
{
    Rec2C_570 *recs = GUEST(Rec2C_570, self);
    const uint32_t fill_addr = self + 0x2C04u;
    uint32_t *fill = GUEST(uint32_t, fill_addr);
    const uint32_t mark = self + 0x2C00u;
    uint32_t i, j;
    for (i = 0; i < 0x100u; i++) {
        recs[i].mark_0x00 = 0xFFFFFFFFu;
        for (j = 0; j < 4u; j++)
            recs[i].zero_0x04[j] = 0u;
        recs[i].half_0x24 = 0u;
        recs[i].half_0x26 = 0u;
    }
    for (i = 0; i < 0x100u; i++)
        fill[i] = 0xFFFFFFFFu;
    *GUEST(uint32_t, mark) = 0u;
    return self;
}
void objects_glue_construct_record_table(void)
{
    g_eax = construct_record_table(g_ecx);
    guest_return(0);
}
int objects_writes_construct_record_table(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 0x2C04u);
    return add_write_range(out, max, n, g_ecx + 0x2C04u, 0x400u);
}

/* 0x00134650: construct the 0x3A7C-byte system object at self: vtable
 * words in the header, 0x100 zeroed 0x38-byte slots from +0x30 and
 * three zero words further in. */
typedef struct {
    uint32_t vtable_0x00;
    uint32_t vtable_0x04;
    uint32_t vtable_0x08;
    uint8_t unknown_0x0C[2];
    uint16_t flag_0x0E;
    uint32_t zero_0x10;
    uint32_t unknown_0x14;
} SysHdr_650;
_Static_assert(offsetof(SysHdr_650, flag_0x0E) == 0xEu, "sys hdr flag");
_Static_assert(sizeof(SysHdr_650) == 0x18u, "sys hdr size");
typedef struct {
    float f_0x00;
    uint32_t w_0x04;
    uint32_t w_0x08;
    uint16_t h_0x0C;
    uint16_t pad_0x0E;
    uint32_t w_0x10;
    uint32_t w_0x14;
    float f_0x18;
    float f_0x1C;
    uint8_t unknown_0x20[0x18u];
} Slot38_650;
_Static_assert(sizeof(Slot38_650) == 0x38u, "slot size");
static uint32_t construct_system_object(uint32_t self)
{
    SysHdr_650 *h = GUEST(SysHdr_650, self);
    const uint32_t slots_addr = self + 0x30u;
    Slot38_650 *slots = GUEST(Slot38_650, slots_addr);
    const uint32_t w3818 = self + 0x3818u;
    const uint32_t w38E4 = self + 0x38E4u;
    const uint32_t w3A78 = self + 0x3A78u;
    uint32_t i;
    h->vtable_0x04 = 0x00230588u;
    h->flag_0x0E = 1u;
    h->zero_0x10 = 0u;
    h->vtable_0x08 = 0x00230CDCu;
    h->vtable_0x00 = 0x00237D4Cu;
    h->vtable_0x04 = 0x00237D3Cu;
    h->vtable_0x08 = 0x00237D0Cu;
    h->unknown_0x14 = 0u;
    for (i = 0; i < 0x100u; i++) {
        slots[i].f_0x00 = 0.0f;
        slots[i].w_0x04 = 0u;
        slots[i].w_0x08 = 0u;
        slots[i].h_0x0C = 0u;
        slots[i].w_0x10 = 0u;
        slots[i].w_0x14 = 0u;
        slots[i].f_0x18 = 0.0f;
        slots[i].f_0x1C = 0.0f;
    }
    *GUEST(uint32_t, w3818) = 0u;
    *GUEST(uint32_t, w38E4) = 0u;
    *GUEST(uint32_t, w3A78) = 0u;
    return self;
}
void objects_glue_construct_system_object(void)
{
    g_eax = construct_system_object(g_ecx);
    guest_return(0);
}
int objects_writes_construct_system_object(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 0x18u);
    n = add_write_range(out, max, n, g_ecx + 0x30u, 0x3800u);
    n = add_write_range(out, max, n, g_ecx + 0x38E4u, 4u);
    return add_write_range(out, max, n, g_ecx + 0x3A78u, 4u);
}

/* 0x000DB2D0: construct the 0x4A3C-byte manager at self: reset the head
 * object, store the vtable and the two buffer pointers, init four
 * embedded 0xC04-byte system objects, then clear the tail flags block. */
#define SYS_OBJ_INIT_DB2D0_VA 0x000DBCE0u
#define HEAD_RESET_DB2D0_VA 0x000DAB00u
static const uint32_t k_sys_args_db2d0[3] = { 0x00000000u, 1u, 0x1000u };
static uint32_t construct_manager(uint32_t self)
{
    const uint32_t vt_slot = self;
    const uint32_t f1c = self + 0x1Cu;
    const uint32_t f20 = self + 0x20u;
    const uint32_t buf = self + 0x24u;
    const uint32_t bufptr_slot = self + 0x1A14u;
    const uint32_t obj0 = self + 0x1A18u;
    const uint32_t obj1 = self + 0x261Cu;
    const uint32_t obj2 = self + 0x3220u;
    const uint32_t obj3 = self + 0x3E24u;
    const uint32_t flags_slot = self + 0x4A30u;
    uint32_t a0;
    guest_call(HEAD_RESET_DB2D0_VA, self, 0u, 0u, 0);
    *GUEST(uint32_t, vt_slot) = 0x00233B18u;
    *GUEST(uint32_t, f1c) = 0u;
    *GUEST(uint32_t, f20) = 0u;
    *GUEST(uint32_t, bufptr_slot) = buf;
    a0 = buf;
    guest_call(SYS_OBJ_INIT_DB2D0_VA, obj0, 0u, 3u, (const uint32_t[]){ a0, 1u, 0x1000u });
    a0 = *GUEST(const uint32_t, bufptr_slot);
    guest_call(SYS_OBJ_INIT_DB2D0_VA, obj1, 0u, 3u, (const uint32_t[]){ a0, 1u, 0x1000u });
    a0 = *GUEST(const uint32_t, bufptr_slot);
    guest_call(SYS_OBJ_INIT_DB2D0_VA, obj2, 0u, 3u, (const uint32_t[]){ a0, 1u, 0x1000u });
    a0 = *GUEST(const uint32_t, bufptr_slot);
    guest_call(SYS_OBJ_INIT_DB2D0_VA, obj3, 0u, 3u, (const uint32_t[]){ a0, 1u, 0x1000u });
    {
        const uint32_t cleared = (*GUEST(const uint32_t, flags_slot) & 0xFFFFFFC9u) | 1u;
        const uint32_t f28 = self + 0x4A28u, f2c = self + 0x4A2Cu;
        const uint32_t f34 = self + 0x4A34u, f38 = self + 0x4A38u;
        *GUEST(uint32_t, f28) = 0u;
        *GUEST(uint32_t, f2c) = 0u;
        *GUEST(uint32_t, flags_slot) = cleared;
        *GUEST(uint32_t, f34) = 0u;
        *GUEST(uint8_t, f38) = 0u;
    }
    return self;
}
void objects_glue_construct_manager(void)
{
    g_eax = construct_manager(g_ecx);
    guest_return(0);
}
int objects_writes_construct_manager(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 0x24u);
    n = add_write_range(out, max, n, g_ecx + 0x1A14u, 4u);
    n = add_write_range(out, max, n, g_ecx + 0x1A18u, 0xC04u);
    n = add_write_range(out, max, n, g_ecx + 0x261Cu, 0xC04u);
    n = add_write_range(out, max, n, g_ecx + 0x3220u, 0xC04u);
    n = add_write_range(out, max, n, g_ecx + 0x3E24u, 0xC04u);
    return add_write_range(out, max, n, g_ecx + 0x4A28u, 0x14u);
}

/* 0x00097950: construct the 0x104-byte tuning block at self: a table of
 * small integer constants, a memset-filled tail and three magic words
 * over the filled part. */
#define TAIL_FILL_97950_VA 0x000D51D0u
static const uint32_t k_tune_97950[50] = {
    0x104u, 0xCu, 0x1Au, 0x42u, 0x93u, 7u, 9u, 5u, 6u, 0x30u,
    4u, 0x18u, 0x79u, 0u, 0x54u, 0x40u, 0x54u, 0x5Cu, 8u, 0x70u,
    0x190u, 0x4D8u, 0x280u, 0x48Cu, 0xC0u, 0x48u, 0x4Cu, 0x60u, 0x64u, 0xCu,
    0x14u, 0x1A0u, 0x1E8u, 0x490u, 0x67Cu, 0x7Cu, 0xC8u, 0x11Cu, 0xB8u, 0x1E0u,
    0x20u, 0x124u, 0x124u, 0x150u, 0x150u, 8u, 0x1Cu, 0x50u, 0x50u, 0x54u
};
static uint32_t construct_tuning_block(uint32_t self)
{
    uint32_t *w = GUEST(uint32_t, self);
    const uint32_t tail = self + 0xC8u;
    uint32_t i;
    for (i = 0; i < 50u; i++)
        w[i] = k_tune_97950[i];
    {
        const uint32_t args[1] = { 0x3Cu };
        const uint32_t t4 = tail + 4u, t38 = tail + 0x38u;
        guest_call(TAIL_FILL_97950_VA, tail, 0u, 1u, args);
        *GUEST(uint32_t, tail) = 0x3A921669u;
        *GUEST(uint32_t, t4) = 0x88B2EE0Au;
        *GUEST(uint32_t, t38) = 0xA141094Du;
    }
    return self;
}
void objects_glue_construct_tuning_block(void)
{
    g_eax = construct_tuning_block(g_ecx);
    guest_return(0);
}
int objects_writes_construct_tuning_block(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 0xC8u);
    return add_write_range(out, max, n, g_ecx + 0xC8u, 0x3Cu);
}

/* 0x000D1E30: construct the 0xA34-byte camera-like controller at self:
 * vtable, zeroed float fields, two embedded sub-objects at +0x9EC, a
 * block of float constants and sentinels at +0xA00, three runs of
 * 1.0f/0.0f floats around +0x900, and a final field-0x50 setup call. */
#define SUBOBJ_CTOR_D1E30_VA 0x000CFB50u
#define FIELD50_SETUP_D1E30_VA 0x000D0430u
#define FLT_ONE_D1E30 0x00225C28u
#define FLT_A_D1E30 0x00225C3Cu
#define FLT_B_D1E30 0x00229F90u
#define FLT_C_D1E30 0x00233368u
#define FLT_D_D1E30 0x00229C44u
#define FLT_E_D1E30 0x00225C84u
typedef struct {
    uint32_t w_0x00;
    uint32_t w_0x04;
    float f_0x08;
    float f_0x0C;
    float f_0x10;
    uint32_t w_0x14;
    float f_0x18;
    uint32_t w_0x1C;
    float f_0x20;
    float f_0x24;
    float f_0x28;
    float f_0x2C;
    uint32_t w_0x30;
} CtrlBlk_1E30;
_Static_assert(sizeof(CtrlBlk_1E30) == 0x34u, "ctrl block");
static uint32_t construct_controller(uint32_t self)
{
    const uint32_t vt_slot = self;
    const uint32_t f4 = self + 4u;
    const uint32_t f40 = self + 0x40u;
    const uint32_t f9dc = self + 0x9DCu;
    const uint32_t b9e8 = self + 0x9E8u, b9e9 = self + 0x9E9u;
    const uint32_t sub0 = self + 0x9ECu, sub1 = self + 0x9ECu + 8u;
    const uint32_t blk_addr = self + 0xA00u;
    const uint32_t h854 = self + 0x854u, h8d8 = self + 0x8D8u;
    const uint32_t runs_addr = self + 0x8DCu;
    float *runs = GUEST(float, runs_addr);
    const float one = *GUEST(const float, FLT_ONE_D1E30);
    float *hf = GUEST(float, f4);
    CtrlBlk_1E30 *blk = GUEST(CtrlBlk_1E30, blk_addr);
    uint32_t i;
    *GUEST(uint32_t, vt_slot) = 0x00233370u;
    for (i = 0; i < 7u; i++)
        hf[i] = 0.0f;
    { float *f40f = GUEST(float, f40);
      f40f[0] = 0.0f; f40f[1] = one; f40f[2] = 0.0f; f40f[3] = one; }
    *GUEST(uint32_t, f9dc) = 0u;
    *GUEST(uint8_t, b9e8) = 0u;
    *GUEST(uint8_t, b9e9) = 0u;
    guest_call(SUBOBJ_CTOR_D1E30_VA, sub0, 0u, 0u, 0);
    guest_call(SUBOBJ_CTOR_D1E30_VA, sub1, 0u, 0u, 0);
    blk->f_0x10 = *GUEST(const float, FLT_A_D1E30);
    blk->f_0x18 = *GUEST(const float, FLT_B_D1E30);
    blk->f_0x20 = *GUEST(const float, FLT_C_D1E30);
    blk->f_0x24 = *GUEST(const float, FLT_D_D1E30);
    blk->f_0x28 = *GUEST(const float, FLT_D_D1E30);
    blk->f_0x2C = *GUEST(const float, FLT_E_D1E30);
    blk->w_0x00 = 0xFFFFD8F0u;
    blk->w_0x14 = 0xFFFFD8F0u;
    blk->w_0x1C = 0xFFFFD8F0u;
    blk->w_0x04 = 0u;
    blk->f_0x08 = 0.0f;
    blk->f_0x0C = one;
    blk->w_0x30 = 0xFFFFFFFFu;
    *GUEST(uint16_t, h854) = 0x100u;
    *GUEST(uint16_t, h8d8) = 0x10u;
    for (i = 0; i < 48u; i++)
        runs[i] = one;
    for (i = 48u; i < 64u; i++)
        runs[i] = 0.0f;
    {
        const uint32_t args[1] = { 1u };
        guest_call(FIELD50_SETUP_D1E30_VA, self, 0u, 1u, args);
    }
    return self;
}
void objects_glue_construct_controller(void)
{
    g_eax = construct_controller(g_ecx);
    guest_return(0);
}
int objects_writes_construct_controller(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 0x20u);
    n = add_write_range(out, max, n, g_ecx + 0x40u, 0x10u);
    n = add_write_range(out, max, n, g_ecx + 0x9DCu, 0x10u);
    n = add_write_range(out, max, n, g_ecx + 0x9ECu, 0x10u);
    n = add_write_range(out, max, n, g_ecx + 0xA00u, 0x34u);
    n = add_write_range(out, max, n, g_ecx + 0x854u, 2u);
    n = add_write_range(out, max, n, g_ecx + 0x8D8u, 2u);
    n = add_write_range(out, max, n, g_ecx + 0x8DCu, 0x100u);
    return add_write_range(out, max, n, g_ecx, 0x54u);
}

/* 0x000677B0: construct the 0x144-byte physics descriptor at self: a
 * zeroed header and a lattice of 0x40-byte cells, each cell zero except
 * for a 0.1f and a 0.5f next to each other (+0x24 / +0x28 in the first),
 * with the cells' outer holes left untouched. */
static uint32_t construct_physics_descriptor(uint32_t self)
{
    static const uint32_t zero_offs[61] = {
        0x00u, 0x04u, 0x08u, 0x0Cu, 0x10u, 0x14u, 0x18u, 0x1Cu, 0x20u,
        0x30u, 0x34u, 0x3Cu, 0x40u, 0x44u, 0x48u, 0x4Cu, 0x50u, 0x54u,
        0x58u, 0x5Cu, 0x60u, 0x70u, 0x74u, 0x7Cu, 0x80u, 0x84u, 0x88u,
        0x8Cu, 0x90u, 0x94u, 0x98u, 0x9Cu, 0xA0u, 0xB0u, 0xB4u, 0xBCu,
        0xC0u, 0xC4u, 0xC8u, 0xCCu, 0xD0u, 0xD4u, 0xD8u, 0xDCu, 0xE0u,
        0xF0u, 0xF4u, 0xFCu, 0x100u, 0x104u, 0x108u, 0x10Cu, 0x110u,
        0x114u, 0x118u, 0x11Cu, 0x120u, 0x130u, 0x134u, 0x13Cu, 0x140u
    };
    static const uint32_t half_offs[5] = { 0x28u, 0x68u, 0xA8u, 0xE8u, 0x128u };
    static const uint32_t tenth_offs[5] = { 0x24u, 0x64u, 0xA4u, 0xE4u, 0x124u };
    uint32_t i;
    for (i = 0; i < 61u; i++) {
        const uint32_t slot = self + zero_offs[i];
        *GUEST(uint32_t, slot) = 0u;
    }
    for (i = 0; i < 5u; i++) {
        const uint32_t slot = self + half_offs[i];
        *GUEST(float, slot) = 0.5f;
    }
    for (i = 0; i < 5u; i++) {
        const uint32_t slot = self + tenth_offs[i];
        *GUEST(float, slot) = 0.1f;
    }
    return self;
}
void objects_glue_construct_physics_descriptor(void)
{
    g_eax = construct_physics_descriptor(g_ecx);
    guest_return(0);
}
int objects_writes_construct_physics_descriptor(GuestRange *out, int max)
{
    static const uint32_t starts[8] = {
        0x00u, 0x30u, 0x70u, 0x7Cu, 0xB0u, 0xBCu, 0xF0u, 0xFCu
    };
    static const uint32_t lens[8] = {
        0x2Cu, 0x3Cu, 8u, 0x30u, 8u, 0x30u, 8u, 0x48u
    };
    int i, n = 0;
    for (i = 0; i < 8; i++)
        n = add_write_range(out, max, n, g_ecx + starts[i], lens[i]);
    return n;
}
/* 0x00114AD0 constructs the base part of the object (and through it the handle
 * slot allocation); it stays lifted. */
#define HANDLE_OBJECT_BASE_CTOR_VA  0x00114AD0u
#define HANDLE_OBJECT_MGR_GLOBAL_VA 0x0028676Cu

/* 0x00097F40: construct a handle-registered object. The base constructor
 * 0x00114AD0 (lifted) reserves a slot in the global handle manager and fills
 * the first 0x1C bytes with its own argument; this routine then installs the
 * two vtable words, copies the source link at arg1+0x12C, zeroes the state
 * bytes and stores the remaining arguments. Returns self. */
static uint32_t handle_object_construct(uint32_t self, uint32_t ctor_arg,
                                        uint32_t arg1, uint32_t arg2,
                                        uint32_t arg3)
{
    const uint32_t a00 = self;
    const uint32_t a1c = self + 0x1Cu, a20 = self + 0x20u, a24 = self + 0x24u;
    const uint32_t a28 = self + 0x28u, a2c = self + 0x2Cu, a30 = self + 0x30u;
    const uint32_t a34 = self + 0x34u, a35 = self + 0x35u, a36 = self + 0x36u;
    const uint32_t a37 = self + 0x37u, a38 = self + 0x38u, a3c = self + 0x3Cu;
    const uint32_t a40 = self + 0x40u;
    const uint32_t src_at = arg1 + 0x12Cu;
    uint32_t pushed = ctor_arg;
    uint32_t link;
    guest_call_raw(HANDLE_OBJECT_BASE_CTOR_VA, self, 0u, 1u, &pushed);
    *GUEST(uint32_t, a1c) = 0x002297B8u;
    *GUEST(uint32_t, a20) = arg1;
    *GUEST(uint32_t, a00) = 0x0022F1D0u;
    *GUEST(uint32_t, a1c) = 0x0022FDF8u;
    link = GUEST_U32(src_at);
    *GUEST(uint8_t, a28) = 0u;
    *GUEST(uint32_t, a2c) = 0u;
    *GUEST(uint32_t, a30) = 0u;
    *GUEST(uint8_t, a34) = 0u;
    *GUEST(uint8_t, a35) = 0u;
    *GUEST(uint8_t, a36) = 0u;
    *GUEST(uint8_t, a37) = 0u;
    *GUEST(uint32_t, a40) = arg3;
    *GUEST(uint32_t, a24) = link;
    *GUEST(uint32_t, a38) = 0xFFFFFFFFu;
    *GUEST(uint32_t, a3c) = arg2;
    return self;
}

/* thiscall, three stack arguments; ret 16. */
void objects_glue_handle_object_construct(void)
{
    const uint32_t entry = g_esp;
    const uint32_t self = g_ecx;
    const uint32_t a0 = guest_arg(0), a1 = guest_arg(1);
    const uint32_t a2 = guest_arg(2), a3 = guest_arg(3);
    g_esp = entry - 0x10u;
    g_eax = handle_object_construct(self, a0, a1, a2, a3);
    g_esp = entry;
    guest_return(16);
}

/* The base constructor's chain writes self[0..0x44), five manager words and
 * the four bytes of the popped slot object. The two refill paths (free list
 * empty) carve fresh blocks and are declined. */
int objects_writes_handle_object_construct(GuestRange *out, int max)
{
    const uint32_t self = g_ecx;
    const uint32_t mgr = GUEST_U32(HANDLE_OBJECT_MGR_GLOBAL_VA);
    const uint32_t mgr_free_at = mgr + 0x44u;
    uint32_t free_count, slots_at, slot_at;
    int n;
    if (mgr == 0u)
        return -1;
    free_count = GUEST_U32(mgr_free_at);
    if (free_count == 0u)
        return -1;   /* 0x000D8700 / the block scan: unbounded */
    slots_at = GUEST_U32(mgr + 0x40u);
    slot_at = slots_at + (free_count - 1u) * 4u;
    n = add_write_range(out, max, 0, self, 0x44u);
    n = add_write_range(out, max, n, mgr + 0x28u, 4u);
    n = add_write_range(out, max, n, mgr_free_at, 4u);
    n = add_write_range(out, max, n, mgr + 0x48u, 8u);   /* the 0x48 and 0x4C words */
    n = add_write_range(out, max, n, mgr + 0x50u, 4u);
    return add_write_range(out, max, n, GUEST_U32(slot_at), 4u);
}

/* 0x00099040: construct the class with the vtable at 0x0022F328 on top of the
 * handle-registered object (0x00097F40, given the same four arguments): its two vtables,
 * an index of -1 and two rows of four flags cleared. Returns the object. */
#define HANDLE_OBJECT_CONSTRUCT_VA 0x00097F40u
#define VTABLE_22F328 0x0022F328u
#define VTABLE_22FDF8 0x0022FDF8u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint8_t  unknown_0x04[0x18];
    uint32_t second_vtable;      /* +0x1C */
    uint8_t  unknown_0x20[0x24];
    int32_t  index;              /* +0x44  -1: none */
    uint8_t  flags_0x48[4];      /* +0x48 */
    uint8_t  flags_0x4C[4];      /* +0x4C */
} HandleObject22F328;
_Static_assert(offsetof(HandleObject22F328, second_vtable) == 0x1C, "HandleObject22F328 layout");
_Static_assert(offsetof(HandleObject22F328, index) == 0x44, "HandleObject22F328 layout");
_Static_assert(sizeof(HandleObject22F328) == 0x50, "HandleObject22F328 layout");

static void construct_22f328(HandleObject22F328 *o, uint32_t self, const uint32_t base_args[4])
{
    guest_thiscall(HANDLE_OBJECT_CONSTRUCT_VA, self, 4, base_args);
    o->vtable = VTABLE_22F328;
    o->second_vtable = VTABLE_22FDF8;
    o->index = -1;
    for (int i = 0; i < 4; i++) {
        o->flags_0x48[i] = 0;
        o->flags_0x4C[i] = 0;
    }
}

/* thiscall, four arguments; ret 16; eax = this. The original calls the base constructor
 * with one register saved below its return address. */
void objects_glue_construct_22f328(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t args[4] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    g_esp = entry - 4u;
    construct_22f328(GUEST(HandleObject22F328, self), self, args);
    g_esp = entry;
    g_eax = self;
    guest_return(16);
}

/* the base's ranges (-1 when the handle pool has to grow), then this class's own fields */
int objects_writes_construct_22f328(GuestRange *out, int max)
{
    const int n = objects_writes_handle_object_construct(out, max);
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(HandleObject22F328, index),
                           (uint32_t)(sizeof(HandleObject22F328) - offsetof(HandleObject22F328, index)));
}

/* 0x000DA910: signal the event object stored at self+0x00 through the XAPI
 * SetEvent thunk (lifted; it jumps to the kernel bridge). The bridge writes
 * guest memory only for an allowlisted title-built event, where it sets the
 * signal-state word at event+0x04 to 1; every other handle goes through a
 * host shadow and leaves guest memory alone. The thunk always returns
 * success, so the routine returns 1. */
#define SET_EVENT_THUNK_VA 0x000B4143u

static uint32_t object_signal_event(uint32_t ev)
{
    return guest_call_raw(SET_EVENT_THUNK_VA, 0u, 0u, 1u, &ev);
}

/* thiscall, no stack arguments. */
void objects_glue_object_signal_event(void)
{
    const uint32_t ev = GUEST_U32(g_ecx);
    g_eax = object_signal_event(ev);
    guest_return(0);
}

/* The bridge treats a word as a title-built KEVENT when the type byte is 0
 * or 1 and the size byte is 4, in RAM or the contiguous window. Declaring
 * the signal word for every such object over-declares the host-shadow cases
 * (a KeInitializeEvent shadow or an NtCreateEvent handle writes nothing),
 * which is safe; a token-shaped handle is rejected before any read. */
int objects_writes_object_signal_event(GuestRange *out, int max)
{
    const uint32_t ev = GUEST_U32(g_ecx);
    if (ev >= 0x10000u && (ev & 3u) == 0u &&
        (ev < 0x04000000u || (ev >= 0x80000000u && ev < 0x84000000u))) {
        const uint32_t hdr = GUEST_U32(ev);
        if ((hdr & 0xFFu) <= 1u && ((hdr >> 16) & 0xFFu) == 4u)
            return add_write_range(out, max, 0, ev + 4u, 4u);
    }
    return 0;
}

/* ---------------------------------------------------------------- 0x0020C8F0
 * Conditional state update on an object (in the return register) with a
 * value (in the argument register). When field_28C is nonzero the object is
 * updated: field_28C is cleared, and depending on unsigned comparisons
 * among (value - field_28C), field_290 and field_298, either fields 290/
 * 294/298/29C are rewritten as a block or just 298/29C. Returns the object.
 * Plain return, no stack args. */
static uint32_t state_update(uint32_t obj, uint32_t value)
{
    uint32_t d_at = obj + 0x28Cu;
    uint32_t e_at = obj + 0x290u;
    uint32_t f_at = obj + 0x294u;
    uint32_t g_at = obj + 0x298u;
    uint32_t h_at = obj + 0x29Cu;
    uint32_t c_at = obj + 0xCu;
    uint32_t d = GUEST_U32(d_at);
    if (d == 0u)
        return obj;
    uint32_t e = GUEST_U32(e_at);
    uint32_t c = value - d;
    *GUEST(uint32_t, d_at) = 0u;
    if (c > e) {
        uint32_t f = GUEST_U32(f_at);
        uint32_t g = GUEST_U32(c_at);
        *GUEST(uint32_t, g_at) = e;
        *GUEST(uint32_t, e_at) = c;
        *GUEST(uint32_t, f_at) = g;
        *GUEST(uint32_t, h_at) = f;
    } else if (c > GUEST_U32(g_at)) {
        uint32_t g = GUEST_U32(c_at);
        *GUEST(uint32_t, g_at) = c;
        *GUEST(uint32_t, h_at) = g;
    }
    return obj;
}

void objects_glue_state_update(void)
{
    g_eax = state_update(g_eax, g_ecx);
    guest_return(0);
}

int objects_writes_state_update(GuestRange *out, int max)
{
    uint32_t obj = g_eax;
    uint32_t value = g_ecx;
    uint32_t d_at = obj + 0x28Cu;
    uint32_t e_at = obj + 0x290u;
    uint32_t f_at = obj + 0x294u;
    uint32_t g_at = obj + 0x298u;
    uint32_t h_at = obj + 0x29Cu;
    uint32_t c_at = obj + 0xCu;
    uint32_t d = GUEST_U32(d_at);
    int n = 0;
    if (d == 0u)
        return 0;
    n = add_write_range(out, max, n, d_at, 4u);
    if (n < 0)
        return -1;
    if (value - d > GUEST_U32(e_at)) {
        n = add_write_range(out, max, n, g_at, 4u);
        if (n < 0)
            return -1;
        n = add_write_range(out, max, n, e_at, 4u);
        if (n < 0)
            return -1;
        n = add_write_range(out, max, n, f_at, 4u);
        if (n < 0)
            return -1;
        n = add_write_range(out, max, n, h_at, 4u);
        if (n < 0)
            return -1;
    } else if (value - d > GUEST_U32(g_at)) {
        n = add_write_range(out, max, n, g_at, 4u);
        if (n < 0)
            return -1;
        n = add_write_range(out, max, n, h_at, 4u);
        if (n < 0)
            return -1;
    }
    return n;
}

/* ---------------------------------------------------------------- 0x001083B0
 * In the 0x70-byte record array at this->+0x08, record `index` (arg 2): when
 * the record's first dword (an object pointer) is non-zero, store
 * arg1 * *(float*)(that object + 0x30) into the record's +8. Then tick the
 * array's owner (0x000CCD90, animator_tick) with dt 0; when its al is non-zero
 * and this->+0x28 is non-zero, set bit 0x10 in this->+0x4C. eax is left as the
 * last load or the or result -- no meaningful return. */
#define ANIMATOR_TICK_VA 0x000CCD90u

typedef struct {
    uint32_t obj;                /* +0x00 */
    uint8_t  unknown_0x04[4];
    float    field_0x08;         /* +0x08 arg1 * obj->+0x30 */
    uint8_t  unknown_0x0C[0x64];
} ScaleRecord70;
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t records;            /* +0x08 the 0x70-byte record array */
    uint8_t  unknown_0x0C[0x1C];
    uint32_t flag_holder;        /* +0x28 */
    uint8_t  unknown_0x2C[0x20];
    uint32_t flags_0x4C;         /* +0x4C */
} ScaleOwner;
typedef struct {
    uint8_t  unknown_0x00[0x30];
    float    scale;              /* +0x30 the record's object scales arg1 by */
} ScaleSource;
_Static_assert(sizeof(ScaleRecord70) == 0x70, "ScaleRecord70 size");
_Static_assert(offsetof(ScaleOwner, flags_0x4C) == 0x4C, "ScaleOwner layout");
_Static_assert(offsetof(ScaleSource, scale) == 0x30, "ScaleSource layout");

/* animation.c: animator_tick's write predictor with explicit arguments, so
 * this routine can compose it at its own call site. */
int animator_tick_writes(GuestRange *out, int max, uint32_t animator, uint32_t dt);

static void scale_record_tick(ScaleOwner *o, float arg1, uint32_t index)
{
    if (!o->records)
        return;
    ScaleRecord70 *r = &GUEST(ScaleRecord70, o->records)[index];
    if (r->obj) {
        const ScaleSource *src = GUEST(const ScaleSource, r->obj);
        r->field_0x08 = (float)x87_mul(arg1, src->scale);
    }
    uint32_t dt = 0;
    uint32_t ticked = guest_thiscall(ANIMATOR_TICK_VA, o->records, 1, &dt);
    if ((ticked & 0xFFu) && o->flag_holder)
        o->flags_0x4C |= 0x10u;
}

void objects_glue_scale_record_tick(void)
{
    uint32_t arg1_bits = guest_arg(0);
    float arg1;
    memcpy(&arg1, &arg1_bits, 4);
    scale_record_tick(GUEST(ScaleOwner, g_ecx), arg1, guest_arg(1));
    guest_return(8);
}

int objects_writes_scale_record_tick(GuestRange *out, int max)
{
    const ScaleOwner *o = GUEST(const ScaleOwner, g_ecx);
    if (!o->records)
        return 0;                       /* the early return writes nothing */
    int n = 0;
    uint32_t rec_va = o->records + guest_arg(1) * 0x70u;
    if (GUEST_U32(rec_va))
        n = add_write_range(out, max, n, rec_va + 8u, 4u);
    /* The tick runs with dt 0; compose its predictor. The +0x4C write depends
     * on the tick's return, which a predictor cannot know: over-declare it
     * whenever the guard field is non-zero (safe; under-declaring is not). */
    const int ticked = n < 0 ? -1 : animator_tick_writes(out + n, max - n, o->records, 0u);
    if (ticked < 0)
        return -1;
    n += ticked;
    if (o->flag_holder)
        n = add_write_range(out, max, n, g_ecx + 0x4Cu, 4u);
    return n;
}

/* 0x000115F0: advance the owner's animator (0x000CCD90) by dt, if it has one and the animator
 * is switched on; when a clip was playing and the word at +0x28 is set, flag 0x10 of +0x4C
 * is raised, as in the routine above. */
typedef struct { uint8_t unknown_0x000[0x1D0]; uint8_t running; } AnimatorSwitch;        /* +0x1D0 */
_Static_assert(offsetof(AnimatorSwitch, running) == 0x1D0, "AnimatorSwitch layout");
enum { SCALE_OWNER_ANIMATED = 0x10 };

static void owner_animator_tick(ScaleOwner *o, uint32_t dt)
{
    if (!o->records || !GUEST(const AnimatorSwitch, o->records)->running)
        return;
    if ((uint8_t)guest_thiscall(ANIMATOR_TICK_VA, o->records, 1, &dt) && o->flag_holder)
        o->flags_0x4C |= SCALE_OWNER_ANIMATED;
}

/* thiscall, (dt, passed on as it is); ret 4; neither caller reads a result. One saved register. */
void objects_glue_owner_animator_tick(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 4u;
    owner_animator_tick(GUEST(ScaleOwner, g_ecx), dt);
    g_esp = entry;
    guest_return(4);
}

/* the flags word on every path, and the animator's own writes when it runs */
int objects_writes_owner_animator_tick(GuestRange *out, int max)
{
    const ScaleOwner *o = GUEST(const ScaleOwner, g_ecx);
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ScaleOwner, flags_0x4C), sizeof(uint32_t));
    if (n < 0 || !o->records || !GUEST(const AnimatorSwitch, o->records)->running)
        return n;
    const int ticked = animator_tick_writes(out + n, max - n, o->records, guest_arg(0));
    return ticked < 0 ? -1 : n + ticked;
}

/* ---------------------------------------------------------------- 0x00108EA0
 * Registers the sub-object at this->+0x08: arg2 goes to this->+0x0C, the
 * vtable 0x00108B90 to the sub-object's +0x1C8 and `this` to its +0x1CC.
 * Then looks `want` (the dword at [[this]->vtable+0x18]+4) up in the search
 * table at [0x2745B4]+0x2C04 (0x000CE640, read-only), probes the table number
 * [0x2745B4] with that index (0x000CE830), and starts the clip (0x000CC780) on
 * the sub-object with (probed, arg1, arg3, arg4, arg5). Sets bit 0x10 in
 * this->+0x4C when this->+0x28 is non-zero. Returns al = (probed != 0); the
 * rest of eax is the last load or the or result. */
#define PROBE_GLOBAL_VA     0x002745B4u
#define REG_SUB_VTABLE_VAL  0x00108B90u
#define REG_FLAGS_SET       0x10u

typedef struct {
    uint32_t vtable;              /* +0x00 */
    uint8_t  unknown_0x04[4];
    uint32_t child;               /* +0x08 the sub-object */
    uint32_t arg2_slot;           /* +0x0C arg2 is stored here */
    uint8_t  unknown_0x10[0x18];
    uint32_t flag_holder;         /* +0x28 guards the flags write */
    uint8_t  unknown_0x2C[0x20];
    uint32_t flags;               /* +0x4C bit REG_FLAGS_SET is set */
} RegisterOwner;
typedef struct {
    uint8_t  unknown_0x00[0x1C8];
    uint32_t vtable_0x1C8;        /* +0x1C8 = REG_SUB_VTABLE_VAL */
    uint32_t owner_0x1CC;         /* +0x1CC = the owner */
} RegisterSub;
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t link_0x18;           /* +0x18 */
} RegisterVtable;
typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t want_0x04;           /* +0x04 the value looked up */
} RegisterLink;
_Static_assert(offsetof(RegisterOwner, flags) == 0x4C, "RegisterOwner layout");
_Static_assert(offsetof(RegisterSub, owner_0x1CC) == 0x1CC, "RegisterSub layout");

/* animation.c: the explicit-argument write predictor, so this routine can
 * compose its callee at its own call site. */
int clip_start_writes(GuestRange *out, int max, int n, uint32_t animator,
                      uint32_t idx, uint32_t arg_slots_va);

#define FIND_IN_TABLE_2C04_VA 0x000CE640u
#define PROBE_TABLE_VALUE_VA  0x000CE830u
#define CLIP_START_VA         0x000CC780u

static uint32_t register_child_object(uint32_t self_va, uint32_t entry_eax, uint32_t edx,
                                    RegisterOwner *o, uint32_t arg1, uint32_t arg2,
                                    uint32_t arg3, uint32_t arg4, uint32_t arg5)
{
    RegisterSub *s;
    if (!o->child)
        return entry_eax & ~0xFFu;          /* al was cleared at entry */
    s = GUEST(RegisterSub, o->child);
    o->arg2_slot = arg2;
    s->vtable_0x1C8 = REG_SUB_VTABLE_VAL;
    s->owner_0x1CC = self_va;
    {
        const RegisterLink *link =
            GUEST(const RegisterLink, GUEST(const RegisterVtable, o->vtable)->link_0x18);
        uint32_t want = link->want_0x04;
        uint32_t global = GUEST_U32(PROBE_GLOBAL_VA);
        uint32_t found = guest_thiscall(FIND_IN_TABLE_2C04_VA, global, 1, &want);
        uint32_t probe_args[2] = { found, arg1 };
        uint32_t probed = guest_call(PROBE_TABLE_VALUE_VA, global, edx, 2, probe_args);
        uint32_t clip_args[5] = { probed, arg1, arg3, arg4, arg5 };
        uint32_t prev;
        guest_thiscall(CLIP_START_VA, o->child, 5, clip_args);
        if (o->flag_holder) {
            o->flags |= REG_FLAGS_SET;
            prev = o->flags;
        } else {
            prev = 0;
        }
        return (prev & ~0xFFu) | (probed != 0 ? 1u : 0u);
    }
}

void objects_glue_register_child_object(void)
{
    uint32_t self = g_ecx;
    g_eax = register_child_object(self, g_eax, g_edx, GUEST(RegisterOwner, self),
                                guest_arg(0), guest_arg(1), guest_arg(2),
                                guest_arg(3), guest_arg(4));
    guest_return(0x14);
}

int objects_writes_register_child_object(GuestRange *out, int max)
{
    const RegisterOwner *o = GUEST(const RegisterOwner, g_ecx);
    uint32_t E0 = g_esp;
    int n = 0;
    if (!o->child)
        return 0;                       /* the early return writes nothing */
    n = add_write_range(out, max, n, g_ecx + offsetof(RegisterOwner, arg2_slot), 4u);
    n = add_write_range(out, max, n, o->child + offsetof(RegisterSub, vtable_0x1C8), 4u);
    n = add_write_range(out, max, n, o->child + offsetof(RegisterSub, owner_0x1CC), 4u);
    if (n < 0)
        return -1;
    /* 0xCE830's only write is its arg0 slot (0x0019E6E0 stores the found hash
     * entry or the not-found marker through the pointer in that slot), and
     * 0xCC780's arg-slot scratch likewise: both are this routine's own
     * outgoing-argument frame, dead on return — the harness never compares
     * them, so they are not declared. What outlives the call is the channel
     * and the animator fields, composed with the index from arg3. */
    n = clip_start_writes(out, max, n, o->child, GUEST_U32(E0 + offsetof(RegisterOwner, arg2_slot)), 0);
    if (n < 0)
        return -1;
    if (o->flag_holder)                 /* not guarded by a call result */
        n = add_write_range(out, max, n, g_ecx + offsetof(RegisterOwner, flags), 4u);
    return n;
}

/* 0x000D1970: take an object from the pool for a request (0x000D03C0) and start it at a
 * position, with a level it is at right away: kind 3, no mode value (0x000CFE50), flag 2,
 * a float of the caller's at +0x1C, and the level's target set with no time to ease over
 * (0x000CFE90). Does nothing more when the pool is empty. */
#define OBJECT_POOL_CONSTRUCT_VA 0x000D03C0u
#define MODE_OBJECT_SET_VA       0x000CFE50u    /* (value, held) */
#define RETARGET_VA              0x000CFE90u    /* (target, time, heading for zero) */
#define POSITIONED_KIND          3u
#define POSITIONED_FLAG          0x02u

typedef struct {
    uint32_t unknown_0x00;
    uint32_t position[3];        /* +0x04  floats, copied as bits */
    uint8_t  unknown_0x10[0x0C];
    uint32_t value_0x1C;         /* a float, copied as bits */
    uint8_t  unknown_0x20[0x24];
    uint16_t kind;               /* +0x44 */
    uint8_t  flags;              /* +0x46 */
} PositionedObject;
_Static_assert(offsetof(PositionedObject, value_0x1C) == 0x1C, "PositionedObject layout");
_Static_assert(offsetof(PositionedObject, kind) == 0x44, "PositionedObject layout");
_Static_assert(offsetof(PositionedObject, flags) == 0x46, "PositionedObject layout");
_Static_assert(sizeof(PositionedObject) <= POOL_OBJECT_SIZE, "PositionedObject inside the pool object");

/* Returns the object, or 0. `level` and `value` are floats as bits. */
static uint32_t positioned_object_start(uint32_t pool_va, uint32_t request_va, const uint32_t position[3],
                                        uint32_t level, uint32_t value)
{
    const uint32_t no_mode[2] = { 0, 0 };
    const uint32_t at_once[3] = { level, 0, 0 };
    uint32_t object_va = guest_thiscall(OBJECT_POOL_CONSTRUCT_VA, pool_va, 1, &request_va);
    PositionedObject *o = GUEST(PositionedObject, object_va);

    if (object_va == 0)
        return 0;
    o->kind = POSITIONED_KIND;
    guest_thiscall(MODE_OBJECT_SET_VA, object_va, 2, no_mode);
    o->flags |= POSITIONED_FLAG;
    o->value_0x1C = value;
    for (int i = 0; i < 3; i++)
        o->position[i] = position[i];
    guest_thiscall(RETARGET_VA, object_va, 3, at_once);
    return object_va;
}

/* thiscall, (request, position, level, value); ret 16. eax is 0 without an object, else
 * the position's third word: the retarget leaves eax alone when it does not ease, and a
 * time of 0 never does (its threshold is the constant 1e-7). */
void objects_glue_positioned_object_start(void)
{
    const uint32_t *position = GUEST(const uint32_t, guest_arg(1));
    g_eax = positioned_object_start(g_ecx, guest_arg(0), position, guest_arg(2), guest_arg(3))
          ? position[2] : 0;
    guest_return(16);
}

/* the pool's count and the object, which holds every field set afterwards */
int objects_writes_positioned_object_start(GuestRange *out, int max)
{
    return object_pool_construct_ranges(out, max, 0, g_ecx, guest_arg(0));
}

/* 0x00109820 (slot +0x80 of the game-object classes, and called by 0x0004EFF0 and 0x001066F0):
 * count the object's remaining life down by dt. At 0 or below it stops at 0 and the object's
 * method +0x90 is called; an object whose time is 0 to begin with has none and lives on. */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x58]; float life_left; } TimedLife;      /* +0x5C */
_Static_assert(offsetof(TimedLife, life_left) == 0x5C, "TimedLife layout");
typedef struct { uint8_t unknown_0x00[0x90]; uint32_t life_over; } TimedLifeVtable;              /* +0x90 */
_Static_assert(offsetof(TimedLifeVtable, life_over) == 0x90, "TimedLifeVtable layout");

static bool life_runs_out(const TimedLife *object, float dt, double *left)
{
    const float zero = *GUEST(const float, GAME_FLOAT_0_VA);
    *left = x87_sub(object->life_left, dt);
    return object->life_left != zero && *left <= zero;
}

static void object_life_tick(uint32_t self, float dt)
{
    TimedLife *object = GUEST(TimedLife, self);
    double left;
    const bool over = life_runs_out(object, dt, &left);
    if (object->life_left == *GUEST(const float, GAME_FLOAT_0_VA))
        return;
    object->life_left = over ? 0.0f : (float)left;
    if (over)
        guest_thiscall(GUEST(const TimedLifeVtable, object->vtable)->life_over, self, 0, NULL);
}

/* thiscall, (dt); ret 4; no caller reads a result */
void objects_glue_object_life_tick(void)
{
    object_life_tick(g_ecx, *GUEST(const float, g_esp + 4u));
    guest_return(4);
}

/* Method +0x90 does nothing (0x00029B30) except in one class (0x00088B00: tells listeners
 * and removes the object), whose last tick is not compared. */
#define LIFE_OVER_NOTHING_VA 0x00029B30u
int objects_writes_object_life_tick(GuestRange *out, int max)
{
    const TimedLife *object = GUEST(const TimedLife, g_ecx);
    double left;
    if (life_runs_out(object, *GUEST(const float, g_esp + 4u), &left)
        && GUEST(const TimedLifeVtable, object->vtable)->life_over != LIFE_OVER_NOTHING_VA)
        return -1;
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(TimedLife, life_left), sizeof(float));
}

/* 0x000B1140: append a quad given by its centre a and two half sides b and c: the corners are
 * (a - b) - c, (a + b) - c, (a - b) + c and (a + b) + c, all of one colour. Returns the first
 * vertex. The corner sums use the x87's value of a +- b, except where the original goes
 * through a stored float: z of (a + b) - c, and all of (a - b) - c. */
#define QUAD_BUFFER_ADD_VA 0x000B0DD0u   /* registers: p0, p1; (p2, p3, 4 colours, uv) */
typedef struct {
    Vec3 a_minus_b;              /* +0x00 */
    Vec3 plus_plus;              /* +0x0C */
    Vec3 minus_plus;             /* +0x18 */
    Vec3 plus_minus;             /* +0x24 */
    Vec3 minus_minus;            /* +0x30 */
} QuadCorners;
_Static_assert(sizeof(QuadCorners) == 0x3C, "QuadCorners layout");

static void quad_corners(QuadCorners *q, const Vec3 *a, const Vec3 *b, const Vec3 *c, float *sum_z)
{
    const double sx = x87_add(a->x, b->x), sy = x87_add(b->y, a->y), sz = x87_add(a->z, b->z);
    const double dx = x87_sub(a->x, b->x), dy = x87_sub(a->y, b->y), dz = x87_sub(a->z, b->z);
    const Vec3 half = *c;
    q->plus_plus = (Vec3){ (float)x87_add(sx, half.x), (float)x87_add(sy, half.y), (float)x87_add(sz, half.z) };
    q->a_minus_b = (Vec3){ (float)dx, (float)dy, (float)dz };
    q->minus_plus = (Vec3){ (float)x87_add(dx, half.x), (float)x87_add(dy, half.y), (float)x87_add(dz, half.z) };
    *sum_z = (float)sz;
    q->plus_minus = (Vec3){ (float)x87_sub(sx, half.x), (float)x87_sub(sy, half.y),
                            (float)x87_sub(*sum_z, half.z) };
    q->minus_minus = (Vec3){ (float)x87_sub(q->a_minus_b.x, half.x), (float)x87_sub(q->a_minus_b.y, half.y),
                             (float)x87_sub(q->a_minus_b.z, half.z) };
}

static uint32_t quad_buffer_add_centred(uint32_t corners_va, uint32_t colour, uint32_t uv)
{
    const uint32_t args[7] = { corners_va + (uint32_t)offsetof(QuadCorners, minus_plus),
                               corners_va + (uint32_t)offsetof(QuadCorners, plus_plus),
                               colour, colour, colour, colour, uv };
    return guest_call(QUAD_BUFFER_ADD_VA, corners_va + (uint32_t)offsetof(QuadCorners, minus_minus),
                      corners_va + (uint32_t)offsetof(QuadCorners, plus_minus), 7, args);
}

/* Registers: a in ecx, b in edx; (c, colour, uv); ret 0xC; eax is the callee's. The corners are
 * the whole 0x3C-byte frame; z of a + b is left in the first argument's slot. */
void objects_glue_quad_buffer_add_centred(void)
{
    const uint32_t entry = g_esp, corners = entry - (uint32_t)sizeof(QuadCorners);
    const uint32_t c = guest_arg(0), colour = guest_arg(1), uv = guest_arg(2);
    quad_corners(GUEST(QuadCorners, corners), GUEST(const Vec3, g_ecx), GUEST(const Vec3, g_edx),
                 GUEST(const Vec3, c), GUEST(float, entry + 4u));
    g_esp = corners;
    g_eax = quad_buffer_add_centred(corners, colour, uv);
    g_esp = entry;
    guest_return(12);
}

int objects_writes_quad_buffer_add_centred(GuestRange *out, int max)
{
    const int n = objects_writes_quad_buffer(out, max);
    return add_write_range(out, max, n, g_esp + 4u, sizeof(float));
}

/* 0x0010BFB0: move the effects attached to an object along with it. Every entry of the list
 * has a placement of its own; one that hangs on a bone (or on the model's root) is placed at
 * placement * bone. The object the entry's first handle holds is put there, and the target of
 * its second (a sound or a light: not yet known) is given the position. Left alone:
 * entries with flag bit 13, and those without a target whose object answers "not there". */
#define HANDLE_INHERITED_FLAGS_VA 0x00104700u    /* thiscall (handle), (mask) */
#define OBJECT_BONE_MATRIX_VA     0x00107A90u    /* thiscall (model), (out, bone): the matrix's address */
#define MATRIX_COPY_VA            0x000D6100u    /* registers: to, from */
#define MATRIX_MULTIPLY_VA        0x000D6480u    /* registers: out, a; (b) */
#define MATRIX_TO_QUAT_VA         0x000D5710u    /* registers: out, matrix */
#define HANDLE_PLACE_OBJECT_VA    0x001047C0u    /* thiscall (handle), (position, orientation, flag) */
#define TARGET_SET_POSITION_VA    0x000CFD00u    /* thiscall (handle), (position) */
#define ATTACHED_NOT_THERE        0x80000000u
#define ATTACHED_PLACE_WORD       0x42C80000u    /* 100.0f */
enum { ATTACHED_STAYS = 0x2000, ATTACHED_WALK_MAX = 256 };

typedef struct { float row[3][4]; Vec3 position; float w; } AttachMatrix;                /* +0x30 position */
_Static_assert(offsetof(AttachMatrix, position) == 0x30, "AttachMatrix layout");
typedef struct {
    AttachMatrix placement;      /* +0x00 */
    uint32_t     unknown_0x40;
    uint32_t     flags;          /* +0x44 */
    uint8_t      unknown_0x48[0x0C];
    uint32_t     object;         /* +0x54  HandledObject *, may be 0 */
    uint32_t     target_handle;  /* +0x58 */
    uint32_t     target;         /* +0x5C  AttachedTarget *, may be 0 */
    uint32_t     bone;           /* +0x60  0: placed by itself */
} AttachedItem;
_Static_assert(offsetof(AttachedItem, flags) == 0x44, "AttachedItem layout");
_Static_assert(offsetof(AttachedItem, object) == 0x54, "AttachedItem layout");
_Static_assert(offsetof(AttachedItem, target) == 0x5C, "AttachedItem layout");
_Static_assert(offsetof(AttachedItem, bone) == 0x60, "AttachedItem layout");
typedef struct { uint32_t next, unknown_0x04, item; } AttachedNode;
typedef struct { uint8_t unknown_0x00[4]; Vec3 position; uint8_t unknown_0x10[0x34]; int16_t kind; } AttachedTarget;
_Static_assert(offsetof(AttachedTarget, kind) == 0x44, "AttachedTarget layout");
typedef struct { uint32_t owner; } AttachedList;
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t model; } AttachedOwner;            /* +0x28 */
_Static_assert(offsetof(AttachedOwner, model) == 0x28, "AttachedOwner layout");
typedef struct { uint8_t unknown_0x00[0x50]; AttachMatrix world; } ModelRoot;            /* +0x50 */
_Static_assert(offsetof(ModelRoot, world) == 0x50, "ModelRoot layout");

/* the original's stack: the callees are handed pointers into it */
typedef struct {
    uint8_t      unknown_0x00[0x20];
    Vec3         position;       /* +0x20 */
    uint32_t     unknown_0x2C;
    Orientation4 orientation;    /* +0x30 */
    AttachMatrix placed;         /* +0x40 */
    AttachMatrix bone;           /* +0x80 */
    AttachMatrix bone_scratch;   /* +0xC0 */
} AttachFrame;
_Static_assert(offsetof(AttachFrame, position) == 0x20, "AttachFrame layout");
_Static_assert(offsetof(AttachFrame, placed) == 0x40, "AttachFrame layout");
_Static_assert(sizeof(AttachFrame) == 0x100, "AttachFrame layout");
#define ATTACH_AT(frame, field) ((frame) + (uint32_t)offsetof(AttachFrame, field))

/* the item's matrix: its own, or its own times its bone's, worked out in the frame */
static uint32_t attached_item_matrix(const AttachedList *list, uint32_t item_va, uint32_t frame)
{
    const uint32_t bone = GUEST(const AttachedItem, item_va)->bone;
    if (!bone)
        return item_va;
    const uint32_t model = GUEST(const AttachedOwner, list->owner)->model;
    const uint32_t args[2] = { ATTACH_AT(frame, bone_scratch), bone }, copy = ATTACH_AT(frame, bone);
    const uint32_t matrix = *GUEST(const uint32_t, model) == bone
                                ? bone + (uint32_t)offsetof(ModelRoot, world)
                                : guest_thiscall(OBJECT_BONE_MATRIX_VA, model, 2, args);
    guest_call(MATRIX_COPY_VA, copy, matrix, 0, NULL);
    guest_call(MATRIX_MULTIPLY_VA, ATTACH_AT(frame, placed), item_va, 1, &copy);
    return ATTACH_AT(frame, placed);
}

static void attached_item_place(const AttachedList *list, uint32_t item_va, uint32_t frame)
{
    const AttachedItem *item = GUEST(const AttachedItem, item_va);
    const uint32_t handle = item_va + (uint32_t)offsetof(AttachedItem, object), mask = ATTACHED_NOT_THERE;
    const bool there = guest_thiscall(HANDLE_INHERITED_FLAGS_VA, handle, 1, &mask) != ATTACHED_NOT_THERE;
    const bool has_target = item->target != 0;
    if ((item->flags & ATTACHED_STAYS) || (!there && !has_target))
        return;
    const uint32_t matrix = attached_item_matrix(list, item_va, frame);
    const uint32_t place[3] = { ATTACH_AT(frame, position), ATTACH_AT(frame, orientation), ATTACHED_PLACE_WORD };
    GUEST(AttachFrame, frame)->position = GUEST(const AttachMatrix, matrix)->position;
    guest_call(MATRIX_TO_QUAT_VA, ATTACH_AT(frame, orientation), matrix, 0, NULL);
    if (there)
        guest_thiscall(HANDLE_PLACE_OBJECT_VA, handle, 3, place);
    if (has_target)
        guest_thiscall(TARGET_SET_POSITION_VA, item_va + (uint32_t)offsetof(AttachedItem, target_handle), 1, place);
}

static void attached_items_place(const AttachedList *list, uint32_t head, uint32_t frame)
{
    for (uint32_t node = GUEST(const AttachedNode, head)->next; node != head;
         node = GUEST(const AttachedNode, node)->next)
        attached_item_place(list, GUEST(const AttachedNode, node)->item, frame);
}

/* thiscall, (list head); ret 4; the one caller (0x0010C320) reads no result. The frame is
 * 16-byte aligned. */
void objects_glue_attached_items_place(void)
{
    const uint32_t entry = g_esp, head = guest_arg(0);
    const AttachedList *list = GUEST(const AttachedList, g_ecx);
    g_esp = ((entry - 4u) & ~15u) - (uint32_t)sizeof(AttachFrame);
    attached_items_place(list, head, g_esp);
    g_esp = entry;
    guest_return(4);
}

/* one held object: the flags word it caches, then what placing it writes */
static int attached_object_ranges(GuestRange *out, int max, int n, uint32_t object_va, bool placed)
{
    const HandledObject *object = GUEST(const HandledObject, object_va);
    n = add_write_range(out, max, n, object_va + (uint32_t)offsetof(HandledObject, unknown_0xAC), sizeof(uint32_t));
    if (!placed)
        return n;
    n = add_write_range(out, max, n, object_va + (uint32_t)offsetof(HandledObject, orientation),
                        sizeof object->orientation + sizeof object->position);
    n = add_write_range(out, max, n, object_va + (uint32_t)offsetof(HandledObject, flags), sizeof(uint32_t));
    n = add_write_range(out, max, n, object_va + (uint32_t)offsetof(HandledObject, flag), sizeof(uint32_t));
    return object->group ? group_place_ranges(out, max, n, object->group) : n;
}

/* The head word is read only: it gives an empty list a range to compare. An object which
 * turns out to be not there has its placement declared all the same. */
int objects_writes_attached_items_place(GuestRange *out, int max)
{
    const uint32_t head = guest_arg(0);
    int walked = 0, n = add_write_range(out, max, 0, head, sizeof(uint32_t));
    for (uint32_t node = GUEST(const AttachedNode, head)->next; node != head;
         node = GUEST(const AttachedNode, node)->next) {
        const AttachedItem *item = GUEST(const AttachedItem, GUEST(const AttachedNode, node)->item);
        const bool moves = !(item->flags & ATTACHED_STAYS);
        if (++walked > ATTACHED_WALK_MAX)
            return -1;
        if (item->object)
            n = attached_object_ranges(out, max, n, item->object, moves);
        if (item->target && moves) {
            n = add_write_range(out, max, n, item->target + (uint32_t)offsetof(AttachedTarget, position), sizeof(Vec3));
            n = add_write_range(out, max, n, item->target + (uint32_t)offsetof(AttachedTarget, kind), sizeof(int16_t));
        }
    }
    return n;
}

/* ------------------------------------------------ per-frame steps of props and characters */

/* A prop (characters are props too) as these steps use it. */
typedef struct {
    uint32_t vtable;             /* +0x000  PropVtable * */
    uint8_t  unknown_0x004[0x24];
    uint32_t instance;           /* +0x028  PropInstance * */
    uint8_t  unknown_0x02C[0xE0];
    uint32_t animator;           /* +0x10C  its vtable +0x18 is the step, or 0 */
    uint8_t  unknown_0x110[0xA0];
    int32_t  part_count;         /* +0x1B0 */
    uint32_t unknown_0x1B4;
    uint32_t parts;              /* +0x1B8  uint32_t[part_count], objects */
} SteppedProp;
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t changed; } PropInstance;   /* +0x4C: bits, one per setter */
typedef struct {
    uint8_t  unknown_0x00[0xDC];
    uint32_t is_held_back;       /* +0xDC   () -> bool */
    uint8_t  unknown_0xE0[0x34];
    uint32_t body_source;        /* +0x114  () -> PropBodySource * */
} PropVtable;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t step; } AnimatorVtable;    /* +0x18: () */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t step; } PartVtable;        /* +0x3C: (dt) */
_Static_assert(offsetof(SteppedProp, instance) == 0x28, "SteppedProp layout");
_Static_assert(offsetof(SteppedProp, animator) == 0x10C, "SteppedProp layout");
_Static_assert(offsetof(SteppedProp, part_count) == 0x1B0, "SteppedProp layout");
_Static_assert(offsetof(SteppedProp, parts) == 0x1B8, "SteppedProp layout");
_Static_assert(offsetof(PropVtable, is_held_back) == 0xDC, "PropVtable layout");
_Static_assert(offsetof(PropVtable, body_source) == 0x114, "PropVtable layout");

/* These steps hand over to other objects' virtual functions, which write whatever they write:
 * checked with DAH_READABLE=trace, never by running them twice. */
int objects_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x001066B0: the end of a prop's frame: step its animator if it has one, and say whether its
 * nodes must be placed again: when something about the instance had changed before that step, or
 * when there is an animator (asked again after it). Slot +0x98 of five prop classes (vtables
 * 0x00229000, 0x0022C9F8, 0x0022D498, 0x0022E5E0, 0x002358C8). */
#define PROP_PLACE_NODES_VA 0x001064E0u   /* thiscall (); not readable yet */

static bool prop_animator_step(const SteppedProp *prop)
{
    const uint32_t changed = GUEST(const PropInstance, prop->instance)->changed;
    const uint32_t animator = prop->animator;
    if (animator)
        guest_thiscall(GUEST(const AnimatorVtable, GUEST_U32(animator))->step, animator, 0, NULL);
    return changed || prop->animator;
}

/* thiscall, plain ret; two saved registers round the animator's step, none round the placing (a
 * tail jump); no result */
void objects_glue_prop_late_step(void)
{
    const uint32_t entry = g_esp, prop = g_ecx;
    g_esp = entry - 8u;
    const bool place = prop_animator_step(GUEST(const SteppedProp, prop));
    g_esp = entry;
    if (place)
        guest_thiscall(PROP_PLACE_NODES_VA, prop, 0, NULL);
    guest_return(0);
}

/* 0x00019F90: step each of a character's parts by dt. The array and its length are read again
 * after every part. */
static void prop_parts_step(const SteppedProp *prop, uint32_t dt_bits)
{
    for (uint32_t at = prop->parts; at != prop->parts + (uint32_t)prop->part_count * (uint32_t)sizeof(uint32_t);
         at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t part = GUEST_U32(at);
        guest_thiscall(GUEST(const PartVtable, GUEST_U32(part))->step, part, 1, &dt_bits);
    }
}

/* thiscall, one argument, ret 4, three saved registers; the caller (0x00011860) reads no result */
void objects_glue_prop_parts_step(void)
{
    const uint32_t entry = g_esp, dt_bits = guest_arg(0);
    g_esp = entry - 12u;
    prop_parts_step(GUEST(const SteppedProp, g_ecx), dt_bits);
    g_esp = entry;
    guest_return(4);
}

/* 0x00012A60: the step after the physics of three character classes (slot +0x9C of the vtables
 * 0x00226040, 0x00226338, 0x00226C60): only the shared one, 0x00011220, which the other classes
 * have in that slot. */
#define CHARACTER_AFTER_PHYSICS_VA 0x00011220u   /* thiscall (); not readable yet */

static void character_after_physics(uint32_t character)
{
    guest_thiscall(CHARACTER_AFTER_PHYSICS_VA, character, 0, NULL);
}

void objects_glue_character_after_physics(void)   /* thiscall, a tail jump, plain ret; no result */
{
    character_after_physics(g_ecx);
    guest_return(0);
}

/* 0x0001E300: the part of that step that belongs to the character's body: passed on to the
 * object the body wraps (+0x18, its vtable +0x20). */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t inner; } BodyShell;                /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t after_physics; } InnerBodyVtable;  /* +0x20: () */
_Static_assert(offsetof(BodyShell, inner) == 0x18, "BodyShell layout");
_Static_assert(offsetof(InnerBodyVtable, after_physics) == 0x20, "InnerBodyVtable layout");

static void body_after_physics(const BodyShell *body)
{
    guest_thiscall(GUEST(const InnerBodyVtable, GUEST_U32(body->inner))->after_physics, body->inner, 0, NULL);
}

void objects_glue_body_after_physics(void)   /* thiscall, a tail jump, no arguments; no result */
{
    body_after_physics(GUEST(const BodyShell, g_ecx));
    guest_return(0);
}

/* 0x00011380: may a character take part in the ordinary step? Not while it is held back
 * (vtable +0xDC), nor when its body is one of two kinds. The body's source is asked for anew
 * for each kind. */
#define BODY_KIND_EXCLUDED_A 0x53C19FD8u
#define BODY_KIND_EXCLUDED_B 0x4137EF40u
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t body; } PropBodySource;            /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t kind; } PropBody;                  /* +0x08  uint32_t * */
_Static_assert(offsetof(PropBodySource, body) == 0x18, "PropBodySource layout");
_Static_assert(offsetof(PropBody, kind) == 0x08, "PropBody layout");

static bool prop_body_is_kind(uint32_t prop, uint32_t kind)
{
    const uint32_t source = guest_thiscall(GUEST(const PropVtable, GUEST_U32(prop))->body_source, prop, 0, NULL);
    return GUEST_U32(GUEST(const PropBody, GUEST(const PropBodySource, source)->body)->kind) == kind;
}

static bool character_steps_normally(uint32_t character)
{
    if ((uint8_t)guest_thiscall(GUEST(const PropVtable, GUEST_U32(character))->is_held_back, character, 0, NULL))
        return false;
    return !prop_body_is_kind(character, BODY_KIND_EXCLUDED_A) && !prop_body_is_kind(character, BODY_KIND_EXCLUDED_B);
}

/* thiscall, plain ret, one saved register; the answer is in al. It writes nothing: both methods
 * are getters in every character class. */
void objects_glue_character_steps_normally(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    const bool yes = character_steps_normally(g_ecx);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (yes ? 1u : 0u);
    guest_return(0);
}

/* 0x00012240: ask the body something: slot +0x60 of the body-owner interface (object +0xC0;
 * vtables 0x00226648, 0x0022E500) passes one argument on to the body's vtable +0xAC. */
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t body; } BodyOwnerInterface;        /* +0x50 */
typedef struct { uint8_t unknown_0x00[0xAC]; uint32_t test; } OwnedBodyVtable;           /* +0xAC: (x) -> bool */
_Static_assert(offsetof(BodyOwnerInterface, body) == 0x50, "BodyOwnerInterface layout");
_Static_assert(offsetof(OwnedBodyVtable, test) == 0xAC, "OwnedBodyVtable layout");

static uint32_t body_owner_test(const BodyOwnerInterface *owner, uint32_t x)
{
    return guest_thiscall(GUEST(const OwnedBodyVtable, GUEST_U32(owner->body))->test, owner->body, 1, &x);
}

/* thiscall, one argument, popped by the target of a tail jump (ret 4); al, handed up. The tests
 * (0x0010D060, 0x0012FE80) only read. */
void objects_glue_body_owner_test(void)
{
    g_eax = body_owner_test(GUEST(const BodyOwnerInterface, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x000520C0: pass a message on to every member of a ring of objects: slot +0x08 of two group
 * classes (vtables 0x0022F788, 0x00235788). The next link is read after the member has heard. */
typedef struct { uint32_t next, prev, member; } GroupLink;                               /* the head is a link's first two */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t first; } MessageGroup;             /* +0x10: the head */
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t message; } GroupMemberVtable;      /* +0x08: (message) */
_Static_assert(offsetof(MessageGroup, first) == 0x10, "MessageGroup layout");
_Static_assert(offsetof(GroupMemberVtable, message) == 0x08, "GroupMemberVtable layout");

static void group_message(uint32_t group_va, uint32_t message)
{
    const uint32_t head = group_va + (uint32_t)offsetof(MessageGroup, first);
    for (uint32_t link = GUEST(const MessageGroup, group_va)->first; link != head; link = GUEST(const GroupLink, link)->next) {
        const uint32_t member = GUEST(const GroupLink, link)->member;
        guest_thiscall(GUEST(const GroupMemberVtable, GUEST_U32(member))->message, member, 1, &message);
    }
}

/* thiscall, one argument, ret 4, three saved registers; no result */
void objects_glue_group_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 12u;
    group_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* 0x00104710: change the flags of the object this handle holds, if it holds one (0x0011BAD0, not
 * readable yet; it goes on to the object's emitters). The second argument is handed on whole
 * although only its low byte is the setting. */
#define HELD_OBJECT_FLAGS_VA 0x0011BAD0u   /* thiscall (flags, set or clear) */

static void handle_change_flags(const HoldsObject *o, uint32_t flags, uint32_t set)
{
    const uint32_t args[2] = { flags, set };
    if (o->held_va)
        guest_thiscall(HELD_OBJECT_FLAGS_VA, o->held_va, 2, args);
}

/* thiscall, two arguments, ret 8 (the original's tail jump pops them in its target, which does
 * not write their slots); no caller of the 82 reads a result */
void objects_glue_handle_change_flags(void)
{
    handle_change_flags(GUEST(const HoldsObject, g_ecx), guest_arg(0), guest_arg(1));
    guest_return(8);
}

/* ------------------------------------------- stepping what an object holds, and its messages */

/* 0x0010C320: move all the effects attached to an object along with it: the holder keeps two
 * lists of them. Afterwards it sets a word to 10; what reads that word is not known. */
#define ATTACHED_ITEMS_PLACE_VA 0x0010BFB0u   /* thiscall (holder), (list head) */
enum { ATTACHED_PLACED_VALUE = 10 };
typedef struct { AttachedNode head; uint8_t unknown_0x0C[8]; } AttachedListHead;         /* 0x14 bytes */
typedef struct {
    uint32_t         owner;      /* +0x00  AttachedOwner * */
    AttachedListHead list[2];    /* +0x04 */
    uint32_t         unknown_0x2C;
} AttachedHolder;
_Static_assert(offsetof(AttachedHolder, list) == 0x04, "AttachedHolder layout");
_Static_assert(offsetof(AttachedHolder, unknown_0x2C) == 0x2C, "AttachedHolder layout");

static void attached_lists_place(uint32_t holder_va)
{
    for (uint32_t i = 0; i < 2; i++) {
        const uint32_t head = holder_va + (uint32_t)offsetof(AttachedHolder, list) + i * (uint32_t)sizeof(AttachedListHead);
        guest_thiscall(ATTACHED_ITEMS_PLACE_VA, holder_va, 1, &head);
    }
    GUEST(AttachedHolder, holder_va)->unknown_0x2C = ATTACHED_PLACED_VALUE;
}

/* thiscall, plain ret, one saved register; the one caller (0x00109730) reads no result */
void objects_glue_attached_lists_place(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    attached_lists_place(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* what placing one list writes, as objects_writes_attached_items_place has it */
static int attached_list_ranges(GuestRange *out, int max, int n, uint32_t head)
{
    int walked = 0;
    for (uint32_t node = GUEST(const AttachedNode, head)->next; node != head && n >= 0;
         node = GUEST(const AttachedNode, node)->next) {
        const AttachedItem *item = GUEST(const AttachedItem, GUEST(const AttachedNode, node)->item);
        const bool moves = !(item->flags & ATTACHED_STAYS);
        if (++walked > ATTACHED_WALK_MAX)
            return -1;
        if (item->object)
            n = attached_object_ranges(out, max, n, item->object, moves);
        if (item->target && moves) {
            n = add_write_range(out, max, n, item->target + (uint32_t)offsetof(AttachedTarget, position), sizeof(Vec3));
            n = add_write_range(out, max, n, item->target + (uint32_t)offsetof(AttachedTarget, kind), sizeof(int16_t));
        }
    }
    return n;
}

int objects_writes_attached_lists_place(GuestRange *out, int max)
{
    const uint32_t lists = g_ecx + (uint32_t)offsetof(AttachedHolder, list);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(AttachedHolder, unknown_0x2C), sizeof(uint32_t));
    n = attached_list_ranges(out, max, n, lists);
    return n < 0 ? -1 : attached_list_ranges(out, max, n, lists + (uint32_t)sizeof(AttachedListHead));
}

/* The part of an object that keeps its health (+0xBC, types/health.h): the question asked here. */
#define OBJECT_HEALTH_PART_OFFSET 0xBCu
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t is_dead; } HealthPartVtable;       /* +0x48: () -> bool */
_Static_assert(offsetof(HealthPartVtable, is_dead) == 0x48, "HealthPartVtable layout");

static bool object_is_dead(uint32_t object)
{
    const uint32_t part = object + OBJECT_HEALTH_PART_OFFSET;
    return (uint8_t)guest_thiscall(GUEST(const HealthPartVtable, GUEST_U32(part))->is_dead, part, 0, NULL) != 0;
}

/* 0x00011860: step a character's animation by dt and then, unless it is dead, its parts. */
#define PROP_PARTS_STEP_VA 0x00019F90u   /* thiscall (character), (dt) */

static void character_animation_step(uint32_t character, uint32_t dt)
{
    owner_animator_tick(GUEST(ScaleOwner, GUEST(const SteppedProp, character)->instance), dt);
    if (!object_is_dead(character))
        guest_thiscall(PROP_PARTS_STEP_VA, character, 1, &dt);
}

/* thiscall, one argument, ret 4, three saved registers; no result */
void objects_glue_character_animation_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 12u;
    character_animation_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* the animator of an instance, for a step by dt: the flags word on every path, and the
 * animator's own writes when it runs */
static int owner_animator_ranges(GuestRange *out, int max, int n, uint32_t owner_va, uint32_t dt)
{
    const ScaleOwner *o = GUEST(const ScaleOwner, owner_va);
    n = add_write_range(out, max, n, owner_va + (uint32_t)offsetof(ScaleOwner, flags_0x4C), sizeof(uint32_t));
    if (n < 0 || !o->records || !GUEST(const AnimatorSwitch, o->records)->running)
        return n;
    const int ticked = animator_tick_writes(out + n, max - n, o->records, dt);
    return ticked < 0 ? -1 : n + ticked;
}

/* 0x00019410: step the animation of the second model a character may carry, by dt. */
typedef struct { uint8_t unknown_0x000[0x5A0]; uint32_t carried; } CarriesModel;         /* +0x5A0  ScaleOwner *, may be 0 */
_Static_assert(offsetof(CarriesModel, carried) == 0x5A0, "CarriesModel layout");

static void carried_model_step(const CarriesModel *character, uint32_t dt)
{
    if (character->carried)
        owner_animator_tick(GUEST(ScaleOwner, character->carried), dt);
}

/* thiscall, one argument, ret 4, one saved register; no result */
void objects_glue_carried_model_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 4u;
    carried_model_step(GUEST(const CarriesModel, g_ecx), dt);
    g_esp = entry;
    guest_return(4);
}

/* The pointer to the model is only read: it gives the path without one a range to compare. */
int objects_writes_carried_model_step(GuestRange *out, int max)
{
    const uint32_t carried = GUEST(const CarriesModel, g_ecx)->carried;
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CarriesModel, carried), sizeof(uint32_t));
    return carried && n >= 0 ? owner_animator_ranges(out, max, n, carried, guest_arg(0)) : n;
}

/* 0x0004B5B0: step the animation of an effect's model by dt, while the effect's source has
 * something in it (+0x04) and the model's first channel plays a clip. */
typedef struct { uint32_t unknown_0x00, content; } EffectSource;                         /* +0x04 */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t source;             /* +0x0C  EffectSource * */
    uint32_t model;              /* +0x10  ScaleOwner * */
} ModelEffect;
_Static_assert(offsetof(ModelEffect, source) == 0x0C, "ModelEffect layout");
_Static_assert(offsetof(ModelEffect, model) == 0x10, "ModelEffect layout");

static void effect_model_step(const ModelEffect *effect, uint32_t dt)
{
    if (!GUEST(const EffectSource, effect->source)->content)
        return;
    ScaleOwner *model = GUEST(ScaleOwner, effect->model);
    if (model->records && GUEST(const AnimatorSwitch, model->records)->running
        && GUEST(const ScaleRecord70, model->records)->obj)
        owner_animator_tick(model, dt);
}

/* thiscall, one argument, ret 4, one saved register; no result */
void objects_glue_effect_model_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 4u;
    effect_model_step(GUEST(const ModelEffect, g_ecx), dt);
    g_esp = entry;
    guest_return(4);
}

/* The pointer to the model is only read: it gives the paths that do nothing a range to compare. */
int objects_writes_effect_model_step(GuestRange *out, int max)
{
    const ModelEffect *effect = GUEST(const ModelEffect, g_ecx);
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ModelEffect, model), sizeof(uint32_t));
    if (n < 0 || !GUEST(const EffectSource, effect->source)->content)
        return n;
    return owner_animator_ranges(out, max, n, effect->model, guest_arg(0));
}

/* The body a character is wearing now (0x000112D0, small.c), which may be none, and the name of
 * its kind. */
#define CHARACTER_BODY_VA 0x000112D0u   /* thiscall () -> PropBody *, a getter */

static uint32_t character_body(uint32_t character) { return guest_thiscall(CHARACTER_BODY_VA, character, 0, NULL); }
static uint32_t character_body_kind(uint32_t character)
{
    return GUEST_U32(GUEST(const PropBody, character_body(character))->kind);
}

/* 0x00016EA0: is the character's body one of four kinds? The body is asked for anew each time. */
static bool character_body_is_of_four(uint32_t character)
{
    static const uint32_t kinds[4] = { 0x6B967D94u, 0x9F0255D3u, 0x3EAB94DEu, 0x09768C99u };
    if (!character_body(character))
        return false;
    for (unsigned i = 0; i < 4; i++)
        if (character_body_kind(character) == kinds[i])
            return true;
    return false;
}

/* thiscall, plain ret, one saved register; the answer is in al. The getters write nothing. */
void objects_glue_character_body_is_of_four(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    const bool yes = character_body_is_of_four(g_ecx);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (yes ? 1u : 0u);
    guest_return(0);
}

/* 0x00016E80: is the character's body of one other kind? */
#define BODY_KIND_SINGLED_OUT 0xCF25C30Cu

static bool character_body_is_singled_out(uint32_t character)
{
    const uint32_t body = character_body(character);
    return body && GUEST_U32(GUEST(const PropBody, body)->kind) == BODY_KIND_SINGLED_OUT;
}

void objects_glue_character_body_is_singled_out(void)   /* thiscall, plain ret; the answer is in al */
{
    const bool yes = character_body_is_singled_out(g_ecx);
    g_eax = (g_eax & ~0xFFu) | (yes ? 1u : 0u);
    guest_return(0);
}

/* 0x000139B0: the step after the physics of a fourth character class (slot +0x9C of the vtable
 * 0x002261A8): the one three others have, 0x00012A60. */
#define CHARACTER_AFTER_PHYSICS_3_VA 0x00012A60u   /* thiscall () */

static void character_after_physics_4(uint32_t character)
{
    guest_thiscall(CHARACTER_AFTER_PHYSICS_3_VA, character, 0, NULL);
}

void objects_glue_character_after_physics_4(void)   /* thiscall, a tail jump, plain ret; no result */
{
    character_after_physics_4(g_ecx);
    guest_return(0);
}

/* The "simulate" message, sent every frame: how five kinds of object take it. They ignore every
 * other message and take the frame's step from this one. */
#define MESSAGE_SIMULATE 0xD2EB1B81u
typedef struct { uint32_t vtable, id, dt; } SimulateMessage;                             /* +0x04, +0x08 */
_Static_assert(offsetof(SimulateMessage, dt) == 0x08, "SimulateMessage layout");

/* `argument` holds the message on entry and the step afterwards */
static void simulate_message_pass(uint32_t object, uint32_t *argument, uint32_t step_va)
{
    const SimulateMessage *message = GUEST(const SimulateMessage, *argument);
    if (message->id != MESSAGE_SIMULATE)
        return;
    *argument = message->dt;
    guest_thiscall(step_va, object, 1, argument);
}

/* 0x00065E50, 0x00065F60, 0x00066D70, 0x00068FC0, 0x00092140: slot +0x08 of the vtables
 * 0x0022ADF4, 0x0022AE2C, the one after 0x0022AF50, 0x0022AFA4 and 0x0022EFF0. The steps they
 * go on to are not readable yet. */
static void simulate_65e00(uint32_t object, uint32_t *argument) { simulate_message_pass(object, argument, 0x00065E00u); }
static void simulate_65eb0(uint32_t object, uint32_t *argument) { simulate_message_pass(object, argument, 0x00065EB0u); }
static void simulate_66be0(uint32_t object, uint32_t *argument) { simulate_message_pass(object, argument, 0x00066BE0u); }
static void simulate_68ee0(uint32_t object, uint32_t *argument) { simulate_message_pass(object, argument, 0x00068EE0u); }
static void simulate_920d0(uint32_t object, uint32_t *argument) { simulate_message_pass(object, argument, 0x000920D0u); }

/* thiscall, one argument, ret 4, all five; the original reuses the argument's slot for the step
 * and tail-jumps to the routine that takes it; no result */
void objects_glue_simulate_65e00(void) { simulate_65e00(g_ecx, GUEST(uint32_t, g_esp + 4u)); guest_return(4); }
void objects_glue_simulate_65eb0(void) { simulate_65eb0(g_ecx, GUEST(uint32_t, g_esp + 4u)); guest_return(4); }
void objects_glue_simulate_66be0(void) { simulate_66be0(g_ecx, GUEST(uint32_t, g_esp + 4u)); guest_return(4); }
void objects_glue_simulate_68ee0(void) { simulate_68ee0(g_ecx, GUEST(uint32_t, g_esp + 4u)); guest_return(4); }
void objects_glue_simulate_920d0(void) { simulate_920d0(g_ecx, GUEST(uint32_t, g_esp + 4u)); guest_return(4); }

/* 0x000DAA30: hand something to the object's owner as a named event (slot +0x04 of the vtable
 * 0x00233A20). */
#define OWNED_ITEM_EVENT 0x1AE7CEFDu
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t owner; } OwnedItem;                /* +0x24 */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t event; } ItemOwnerVtable;          /* +0x38: (name, argument) */
_Static_assert(offsetof(OwnedItem, owner) == 0x24, "OwnedItem layout");
_Static_assert(offsetof(ItemOwnerVtable, event) == 0x38, "ItemOwnerVtable layout");

static void owned_item_tell_owner(const OwnedItem *item, uint32_t argument)
{
    const uint32_t event[2] = { OWNED_ITEM_EVENT, argument };
    guest_thiscall(GUEST(const ItemOwnerVtable, GUEST_U32(item->owner))->event, item->owner, 2, event);
}

void objects_glue_owned_item_tell_owner(void)   /* thiscall, one argument, ret 4; no result */
{
    owned_item_tell_owner(GUEST(const OwnedItem, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x0004A320: pass a call on to the object held at +0x34 (its vtable +0x64), if there is one. */
typedef struct { uint8_t unknown_0x00[0x34]; uint32_t held; } HoldsObject34;             /* +0x34, may be 0 */
typedef struct { uint8_t unknown_0x00[0x64]; uint32_t method; } HeldObjectVtable64;      /* +0x64: () */
_Static_assert(offsetof(HoldsObject34, held) == 0x34, "HoldsObject34 layout");
_Static_assert(offsetof(HeldObjectVtable64, method) == 0x64, "HeldObjectVtable64 layout");

static void held_object_call(const HoldsObject34 *o)
{
    if (o->held)
        guest_thiscall(GUEST(const HeldObjectVtable64, GUEST_U32(o->held))->method, o->held, 0, NULL);
}

void objects_glue_held_object_call(void)   /* thiscall, a tail jump, plain ret; the caller reads no result */
{
    held_object_call(GUEST(const HoldsObject34, g_ecx));
    guest_return(0);
}

/* 0x0008C240: slot +0xD4 of two classes (vtables 0x0022E7D0, 0x0022ECD8; the others do nothing
 * there): when its configuration says so and it is not dead, have the object do what its vtable
 * +0xB4 does, with two zeros. */
enum { CONFIG_DOES_B4 = 1 };
typedef struct { uint8_t unknown_0x000[0x198]; uint32_t flags; } ObjectConfig198;        /* +0x198 */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t config; } ConfiguredObject;        /* +0x1C */
typedef struct { uint8_t unknown_0x00[0xB4]; uint32_t method; } ObjectVtableB4;          /* +0xB4: (0, 0) */
_Static_assert(offsetof(ObjectConfig198, flags) == 0x198, "ObjectConfig198 layout");
_Static_assert(offsetof(ConfiguredObject, config) == 0x1C, "ConfiguredObject layout");
_Static_assert(offsetof(ObjectVtableB4, method) == 0xB4, "ObjectVtableB4 layout");

static void object_do_b4_while_alive(uint32_t object)
{
    static const uint32_t zeros[2] = { 0, 0 };
    if (!(GUEST(const ObjectConfig198, GUEST(const ConfiguredObject, object)->config)->flags & CONFIG_DOES_B4))
        return;
    if (!object_is_dead(object))
        guest_thiscall(GUEST(const ObjectVtableB4, GUEST_U32(object))->method, object, 2, zeros);
}

/* thiscall, plain ret, one saved register; no result */
void objects_glue_object_do_b4_while_alive(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    object_do_b4_while_alive(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0003A3C0: give a set of behaviours its owner and start it with number 0. */
#define BEHAVIOUR_START_VA 0x0003A340u   /* thiscall (set), (which); not readable yet */
typedef struct { uint32_t unknown_0x00, owner; } BehaviourSet;                           /* +0x04 */

static void behaviours_begin(uint32_t set, uint32_t *argument)
{
    GUEST(BehaviourSet, set)->owner = *argument;
    *argument = 0;
    guest_thiscall(BEHAVIOUR_START_VA, set, 1, argument);
}

/* thiscall, one argument, ret 4: a tail jump on the reused argument slot; no result */
void objects_glue_behaviours_begin(void)
{
    behaviours_begin(g_ecx, GUEST(uint32_t, g_esp + 4u));
    guest_return(4);
}

/* 0x000D9480: give a message to every member of the global list at 0x00250AE4, first to last or
 * last to first. */
#define MESSAGE_LIST_VA 0x00250AE4u
typedef struct { uint32_t next, prev, member; } MessageListNode;    /* the list itself has the first two */
typedef struct { uint32_t unknown_0x00, message; } ListMemberVtable;                     /* +0x04: (message) */

static void list_member_tell(const MessageListNode *node, uint32_t message)
{
    guest_thiscall(GUEST(const ListMemberVtable, GUEST_U32(node->member))->message, node->member, 1, &message);
}

static void message_list_tell(uint32_t message, bool backwards)
{
    const MessageListNode *list = GUEST(const MessageListNode, MESSAGE_LIST_VA);
    if (backwards) {
        for (uint32_t node = list->prev; node != GUEST(const MessageListNode, list->next)->prev;
             node = GUEST(const MessageListNode, node)->prev)
            list_member_tell(GUEST(const MessageListNode, node), message);
    } else {
        for (uint32_t node = list->next; node != MESSAGE_LIST_VA; node = GUEST(const MessageListNode, node)->next)
            list_member_tell(GUEST(const MessageListNode, node), message);
    }
}

/* registers: the message in ecx, the direction in dl; plain ret, two saved registers; no result */
void objects_glue_message_list_tell(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    message_list_tell(g_ecx, (uint8_t)g_edx != 0);
    g_esp = entry;
    guest_return(0);
}

/* 0x00111A80: move a probe: give its shape a new position and forget what it had hit. */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t shape;              /* +0x10 */
    uint32_t unknown_0x14;
    uint8_t  has_hit;            /* +0x18  the contact kept at +0x20 is good */
} Probe;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t set_position; } ProbeShapeVtable;  /* +0x18: (position) */
_Static_assert(offsetof(Probe, shape) == 0x10, "Probe layout");
_Static_assert(offsetof(Probe, has_hit) == 0x18, "Probe layout");
_Static_assert(offsetof(ProbeShapeVtable, set_position) == 0x18, "ProbeShapeVtable layout");

static void probe_move(Probe *probe, uint32_t position)
{
    guest_thiscall(GUEST(const ProbeShapeVtable, GUEST_U32(probe->shape))->set_position, probe->shape, 1, &position);
    probe->has_hit = 0;
}

/* thiscall, one argument, ret 4, one saved register; no result */
void objects_glue_probe_move(void)
{
    const uint32_t entry = g_esp, position = guest_arg(0);
    g_esp = entry - 4u;
    probe_move(GUEST(Probe, g_ecx), position);
    g_esp = entry;
    guest_return(4);
}

/* 0x0009F6C0: a state (the table 0x0024A730 names it 2) that shows as one clip: entering it
 * starts the clip on channel 0; leaving it moves the clip to its end if it still plays on the
 * channel the owner says. The start's last argument is a fraction of the clip's length. */
#define STATE_SHOWN_ENTER 0x9E7EDF34u
#define STATE_SHOWN_EXIT  0x37EC8C25u
#define STATE_SHOWN_CLIP  0x605FDA6Fu
#define STATE_SHOWN_FRACTION  0.9f
#define CLIP_REGISTER_VA     0x00108EA0u   /* thiscall (instance), (clip, for whom, channel, x, fraction) */
#define CLIP_SEEK_VA         0x001083B0u   /* thiscall (instance), (fraction of the length, channel) */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t instance;           /* +0x04  RegisterOwner * */
    uint32_t prop;               /* +0x08  SteppedProp * */
    uint8_t  unknown_0x0C[0x0C];
    uint32_t channel;            /* +0x18 */
} StateShown;
_Static_assert(offsetof(StateShown, instance) == 0x04, "StateShown layout");
_Static_assert(offsetof(StateShown, channel) == 0x18, "StateShown layout");
/* A channel of an animator, as asked which clip it plays (ScaleRecord70 above). */
typedef struct { uint32_t clip, clip_name; uint8_t unknown_0x08[0x68]; } ShownChannel;
_Static_assert(sizeof(ShownChannel) == sizeof(ScaleRecord70), "ShownChannel size");
typedef struct { float fraction; uint32_t channel; } ClipSeekArguments;

static uint32_t shown_float_bits(float f) { uint32_t u; memcpy(&u, &f, sizeof u); return u; }

/* the clip a channel plays, 0 for none; an instance may have no animator */
static uint32_t instance_clip_name(const ScaleOwner *instance, uint32_t channel)
{
    if (!instance->records)
        return 0;
    const ShownChannel *c = &GUEST(const ShownChannel, instance->records)[channel];
    return c->clip ? c->clip_name : 0;
}

/* `arguments` holds the message on entry; leaving the state reuses it for the call it ends in */
static void state_shown(const StateShown *state, uint32_t message, ClipSeekArguments *arguments)
{
    if (message == STATE_SHOWN_ENTER) {
        const uint32_t start[5] = { STATE_SHOWN_CLIP, 0, 0, 0, shown_float_bits(STATE_SHOWN_FRACTION) };
        guest_thiscall(CLIP_REGISTER_VA, state->instance, 5, start);
    } else if (message == STATE_SHOWN_EXIT) {
        const uint32_t instance = GUEST(const SteppedProp, state->prop)->instance, channel = state->channel;
        if (instance_clip_name(GUEST(const ScaleOwner, instance), channel) != STATE_SHOWN_CLIP)
            return;
        *arguments = (ClipSeekArguments){ 1.0f, channel };
        const uint32_t seek[2] = { shown_float_bits(arguments->fraction), channel };
        guest_thiscall(CLIP_SEEK_VA, instance, 2, seek);
    }
}

/* thiscall, (message, unread), ret 8; the calls go out from the entry esp, the second as a tail
 * jump on the reused argument slots; no result */
void objects_glue_state_shown(void)
{
    state_shown(GUEST(const StateShown, g_ecx), guest_arg(0), GUEST(ClipSeekArguments, g_esp + 4u));
    guest_return(8);
}

/* Starting a clip can load it and tell others, which write what they write: objects_writes_decline,
 * checked with DAH_READABLE=trace. */

/* 0x00081B70: turn a placed object: its physics body first, then its instance, which is flagged
 * as turned. Slot +0x0C of the object's placement part (object +0x18; vtables 0x0022C9CC,
 * 0x0022D454, 0x0022E5CC). */
enum { INSTANCE_TURNED = 2 };
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t instance;           /* +0x10  TurnedInstance * */
    uint8_t  unknown_0x14[0x94];
    uint32_t body_owner_vtable;  /* +0xA8  the part that owns the body starts here */
} PlacementPart;
typedef struct {
    uint8_t      unknown_0x00[0x38];
    Orientation4 orientation;    /* +0x38 */
    uint8_t      unknown_0x48[4];
    uint32_t     changed;        /* +0x4C */
} TurnedInstance;
typedef struct { uint8_t unknown_0x00[8]; uint32_t body; } BodyOwnerVtable8;             /* +0x08: () -> body */
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t set_orientation; } BodyVtable50;   /* +0x50: (orientation, how) */
_Static_assert(offsetof(PlacementPart, instance) == 0x10, "PlacementPart layout");
_Static_assert(offsetof(PlacementPart, body_owner_vtable) == 0xA8, "PlacementPart layout");
_Static_assert(offsetof(TurnedInstance, orientation) == 0x38, "TurnedInstance layout");
_Static_assert(offsetof(TurnedInstance, changed) == 0x4C, "TurnedInstance layout");
_Static_assert(offsetof(BodyVtable50, set_orientation) == 0x50, "BodyVtable50 layout");

static void placement_turn(uint32_t part_va, uint32_t orientation, uint32_t how)
{
    const PlacementPart *part = GUEST(const PlacementPart, part_va);
    const uint32_t owner = part_va + (uint32_t)offsetof(PlacementPart, body_owner_vtable);
    const uint32_t body = guest_thiscall(GUEST(const BodyOwnerVtable8, part->body_owner_vtable)->body, owner, 0, NULL);
    const uint32_t arguments[2] = { orientation, how };
    guest_thiscall(GUEST(const BodyVtable50, GUEST_U32(body))->set_orientation, body, 2, arguments);
    TurnedInstance *instance = GUEST(TurnedInstance, part->instance);
    instance->orientation = *GUEST(const Orientation4, orientation);
    instance->changed |= INSTANCE_TURNED;
}

/* thiscall, two arguments, ret 8, two saved registers; no result */
void objects_glue_placement_turn(void)
{
    const uint32_t entry = g_esp, orientation = guest_arg(0), how = guest_arg(1);
    g_esp = entry - 8u;
    placement_turn(g_ecx, orientation, how);
    g_esp = entry;
    guest_return(8);
}

/* The sounds of an object: played by name, and asked whether one still plays. */
typedef struct {
    uint8_t  unknown_0x00[0x6C];
    uint32_t play;               /* +0x6C: (name, 0, 0, 0, 1, 0) */
    uint32_t unknown_0x70;
    uint32_t is_playing;         /* +0x74: (name, 0) -> bool */
} NamedSoundVtable;
_Static_assert(offsetof(NamedSoundVtable, play) == 0x6C, "NamedSoundVtable layout");
_Static_assert(offsetof(NamedSoundVtable, is_playing) == 0x74, "NamedSoundVtable layout");

static void named_sound_play(uint32_t object, uint32_t name)
{
    const uint32_t arguments[6] = { name, 0, 0, 0, 1, 0 };
    guest_thiscall(GUEST(const NamedSoundVtable, GUEST_U32(object))->play, object, 6, arguments);
}

/* 0x0006B280: switch an object on or off, once per change: a clip on its animation channel 3 and
 * a sound go with each. It switches on only when nothing plays on that channel, and off only out
 * of the clip that follows the first; the switch itself is stored either way (kept). */
#define SWITCH_ON_CLIP   0x3B8E7EE1u
#define SWITCH_ON_SOUND  0x29159EF6u
#define SWITCH_HELD_CLIP 0x793360CCu
#define SWITCH_OFF_CLIP  0xFF62DA04u
#define SWITCH_OFF_SOUND 0x713C9B4Du
enum { SWITCH_CHANNEL = 3 };
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t instance;           /* +0x28 */
    uint8_t  unknown_0x2C[0xAC];
    uint8_t  is_on;              /* +0xD8 */
} SwitchedObject;
_Static_assert(offsetof(SwitchedObject, instance) == 0x28, "SwitchedObject layout");
_Static_assert(offsetof(SwitchedObject, is_on) == 0xD8, "SwitchedObject layout");

static void switched_object_set(uint32_t object_va, uint8_t on)
{
    SwitchedObject *object = GUEST(SwitchedObject, object_va);
    if (object->is_on == on)
        return;
    const uint32_t instance = object->instance;
    object->is_on = on;
    const uint32_t playing = instance_clip_name(GUEST(const ScaleOwner, instance), SWITCH_CHANNEL);
    if (on ? playing != 0 : playing != SWITCH_HELD_CLIP)
        return;
    const uint32_t clip[5] = { on ? SWITCH_ON_CLIP : SWITCH_OFF_CLIP, object_va, SWITCH_CHANNEL, 0, 0 };
    guest_thiscall(CLIP_REGISTER_VA, instance, 5, clip);
    named_sound_play(object_va, on ? SWITCH_ON_SOUND : SWITCH_OFF_SOUND);
}

/* thiscall, one byte argument, ret 4, one saved register at the calls; no result */
void objects_glue_switched_object_set(void)
{
    const uint32_t entry = g_esp;
    const uint8_t on = (uint8_t)guest_arg(0);
    g_esp = entry - 4u;
    switched_object_set(g_ecx, on);
    g_esp = entry;
    guest_return(4);
}

/* 0x000884D0: step a speaker who takes turns between two lines (`order` says which entries).
 * Nothing happens while the current line still plays, or when its turn is the one wanted. A wish
 * for the other turn only goes over to it, in silence. With no wish the other line is spoken, or,
 * when its time has not come, the turn goes back. A line marked `always` neither waits nor sets
 * the time of the next one. */
typedef struct { uint32_t sound; uint8_t always, unknown_0x05[3]; float length, ends; } SpokenLine;
typedef struct {
    uint32_t   owner;            /* +0x00  Speaker * */
    float      delay;            /* +0x04  from one line to the next */
    float      next_time;        /* +0x08 */
    uint32_t   unknown_0x0C;
    int32_t    wanted;           /* +0x10  0 or 1, or neither for no wish */
    int32_t    turn;             /* +0x14  0 or 1 */
    int32_t    order[2];         /* +0x18 */
    uint32_t   unknown_0x20;
    SpokenLine lines[];          /* +0x24 */
} TurnTaking;
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t sounds; } Speaker;                 /* +0x30  NamedSoundVtable's */
typedef struct { uint8_t unknown_0x00[0x0C]; float now; } SceneClock;                    /* +0x0C  seconds */
#define SCENE_CLOCK_GLOBAL_VA 0x00286768u
_Static_assert(sizeof(SpokenLine) == 0x10, "SpokenLine size");
_Static_assert(offsetof(TurnTaking, order) == 0x18, "TurnTaking layout");
_Static_assert(offsetof(TurnTaking, lines) == 0x24, "TurnTaking layout");
_Static_assert(offsetof(Speaker, sounds) == 0x30, "Speaker layout");

static int32_t other_turn(int32_t turn) { return (turn - 1) & 1; }
static SpokenLine *current_line(TurnTaking *t) { return &t->lines[t->order[t->turn]]; }

/* whose turn it is, and whether the line may be spoken now; a turn too early is given back */
static bool line_begin(TurnTaking *t)
{
    if (t->wanted != t->turn)
        t->turn = other_turn(t->turn);
    if (t->wanted == t->turn)
        return false;
    SpokenLine *line = current_line(t);
    const float now = GUEST(const SceneClock, GUEST_U32(SCENE_CLOCK_GLOBAL_VA))->now;
    if (!line->always && now < t->next_time) {
        t->turn = other_turn(t->turn);
        return false;
    }
    line->ends = (float)x87_add(now, line->length);
    if (!line->always)
        t->next_time = (float)x87_add(now, t->delay);
    return true;
}

static bool line_still_plays(TurnTaking *t)
{
    const uint32_t arguments[2] = { current_line(t)->sound, 0 }, sounds = GUEST(const Speaker, t->owner)->sounds;
    return (uint8_t)guest_thiscall(GUEST(const NamedSoundVtable, GUEST_U32(sounds))->is_playing, sounds, 2, arguments) != 0;
}

/* is there a line to speak now? */
static bool turn_taking_ready(TurnTaking *t)
{
    return t->wanted != t->turn && !line_still_plays(t) && line_begin(t);
}

static void turn_taking_speak(TurnTaking *t)
{
    named_sound_play(GUEST(const Speaker, t->owner)->sounds, current_line(t)->sound);
}

/* thiscall, one argument it does not read, ret 4; a word of frame and one saved register, one
 * more when the line is played; no result */
void objects_glue_turn_taking_step(void)
{
    const uint32_t entry = g_esp;
    TurnTaking *t = GUEST(TurnTaking, g_ecx);
    g_esp = entry - 8u;
    const bool speak = turn_taking_ready(t);
    g_esp = entry - 12u;
    if (speak)
        turn_taking_speak(t);
    g_esp = entry;
    guest_return(4);
}

/* 0x00104720: move the object this handle holds, if it holds one (0x0011BB80, not readable yet;
 * it goes on to the object's emitters). */
#define HELD_OBJECT_MOVE_VA 0x0011BB80u   /* thiscall (position) */

static void handle_move_object(const HoldsObject *o, uint32_t position)
{
    if (o->held_va)
        guest_thiscall(HELD_OBJECT_MOVE_VA, o->held_va, 1, &position);
}

void objects_glue_handle_move_object(void)   /* thiscall, one argument, ret 4, a tail jump; no result */
{
    handle_move_object(GUEST(const HoldsObject, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x001047D0: one more call passed on to the held object, if there is one (0x0011BE20, not
 * readable yet). */
#define HELD_OBJECT_CALL_11BE20_VA 0x0011BE20u   /* thiscall () */

static void handle_call_11be20(const HoldsObject *o)
{
    if (o->held_va)
        guest_thiscall(HELD_OBJECT_CALL_11BE20_VA, o->held_va, 0, NULL);
}

void objects_glue_handle_call_11be20(void)   /* thiscall, a tail jump, plain ret; the caller reads no result */
{
    handle_call_11be20(GUEST(const HoldsObject, g_ecx));
    guest_return(0);
}

/* 0x0003AEF0: put an effect where its character is, upright, and go on with the rest of its step
 * (0x0003AB90, not readable yet). */
#define UPRIGHT_ORIENTATION_VA  0x002509CCu   /* Orientation4 */
#define CHARACTER_EFFECT_STEP_VA 0x0003AB90u  /* thiscall () */
#define CHARACTER_PLACEMENT_OFFSET 0x18u      /* a character's PlacementPart */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t character;          /* +0x04 */
    uint8_t  unknown_0x08[8];
    uint32_t effect;             /* +0x10  ObjectHandle */
} CharacterEffect;
typedef struct { uint32_t position; } PlacementVtable;                                   /* +0x00: () -> Vec3 * */
_Static_assert(offsetof(CharacterEffect, effect) == 0x10, "CharacterEffect layout");

static void character_effect_place(uint32_t effect_va)
{
    const uint32_t part = GUEST(const CharacterEffect, effect_va)->character + CHARACTER_PLACEMENT_OFFSET;
    const uint32_t position = guest_thiscall(GUEST(const PlacementVtable, GUEST_U32(part))->position, part, 0, NULL);
    const uint32_t place[3] = { position, UPRIGHT_ORIENTATION_VA, ATTACHED_PLACE_WORD };
    guest_thiscall(HANDLE_PLACE_OBJECT_VA, effect_va + (uint32_t)offsetof(CharacterEffect, effect), 3, place);
}

static void character_effect_step(uint32_t effect_va)
{
    guest_thiscall(CHARACTER_EFFECT_STEP_VA, effect_va, 0, NULL);
}

/* thiscall, plain ret; one saved register for the placing, none for the rest (a tail jump). The
 * position is asked for with two arguments of the next call already pushed. No result. */
void objects_glue_character_effect_follow(void)
{
    const uint32_t entry = g_esp, effect = g_ecx;
    g_esp = entry - 4u;
    character_effect_place(effect);
    g_esp = entry;
    character_effect_step(effect);
    guest_return(0);
}

/* 0x000DB0E0: hand the time step to the routine the application keeps at +0x1C (slot +0x3C of the vtables
 * 0x0022B510 and 0x00233B18). */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t routine; } HoldsRoutine;           /* +0x1C: thiscall (dt) */
_Static_assert(offsetof(HoldsRoutine, routine) == 0x1C, "HoldsRoutine layout");

static void kept_routine_call(uint32_t self, uint32_t dt_bits)
{
    guest_thiscall(GUEST(const HoldsRoutine, self)->routine, self, 1, &dt_bits);
}

/* thiscall (dt), a tail jump whose target (0x000DB5E0) pops the argument; the caller reads no result */
void objects_glue_kept_routine_call(void)
{
    kept_routine_call(g_ecx, guest_arg(0));
    guest_return(4);
}

/* An actor's description: its class gives the address of it (+0xF8 and +0xFC, getters that only
 * add an offset). */
#define ACTOR_INTERFACE_OFFSET 0x228u   /* the interface 0x00226BD4 is the vtable of */
typedef struct {
    uint8_t  unknown_0x00[0xF8];
    uint32_t description;        /* +0xF8: () */
    uint32_t description_2;      /* +0xFC: () -> ActorDescription *, the same address in every class */
} ActorVtableF8;
typedef struct { uint8_t unknown_0x00[0x44]; float value; } ActorDescription;            /* +0x44 */
typedef struct { uint32_t unknown_0x00, actor; } ActorBehaviour;                         /* +0x04 */
_Static_assert(offsetof(ActorVtableF8, description) == 0xF8, "ActorVtableF8 layout");
_Static_assert(offsetof(ActorDescription, value) == 0x44, "ActorDescription layout");

/* 0x00017480: a float of the description (+0x44), asked through the actor's interface at +0x228
 * (slot +0x10 of the vtable 0x00226BD4). */
static float actor_description_value(uint32_t interface_va)
{
    const uint32_t actor = interface_va - ACTOR_INTERFACE_OFFSET;
    const uint32_t description = guest_thiscall(GUEST(const ActorVtableF8, GUEST_U32(actor))->description_2, actor, 0, NULL);
    return GUEST(const ActorDescription, description)->value;
}

void objects_glue_actor_description_value(void)   /* thiscall, plain ret; the result is on the x87 stack */
{
    const float value = actor_description_value(g_ecx);
    guest_return_st0(value);
    guest_return(0);
}

/* 0x0001AF80: the description of the actor a behaviour belongs to (slot +0x34 of 59 behaviour
 * vtables). */
static uint32_t behaviour_actor_description(const ActorBehaviour *behaviour)
{
    return guest_thiscall(GUEST(const ActorVtableF8, GUEST_U32(behaviour->actor))->description, behaviour->actor, 0, NULL);
}

void objects_glue_behaviour_actor_description(void)   /* thiscall, a tail jump, plain ret */
{
    g_eax = behaviour_actor_description(GUEST(const ActorBehaviour, g_ecx));
    guest_return(0);
}

/* 0x0011D060: the end of an effect's frame: unless its kind says to leave it alone, start
 * what was put off (slot +0x20), or else, when it has nothing at +0x28, its slot +0x14; then bring
 * the scene nodes of all its parts up to date. What is walked is kept in the effect itself, so a
 * part may be taken out on the way. (The names of the two slots are guesses.) */
#define EFFECT_PART_UPDATE_VA 0x0011F020u    /* thiscall () */
enum { EFFECT_LEFT_ALONE = 0x80000 };
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t flags; } EffectKind;                   /* +0x0C */
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t kind;               /* +0x08  EffectKind * */
    uint8_t  unknown_0x0C[0x10];
    uint32_t parts, walking;     /* +0x1C  EffectPart * */
    uint8_t  unknown_0x24[4];
    uint32_t unknown_0x28;       /* +0x28 */
    uint8_t  unknown_0x2C[0x14];
    uint8_t  put_off;            /* +0x40 */
} SteppedEffect;
_Static_assert(offsetof(SteppedEffect, parts) == 0x1C, "SteppedEffect layout");
_Static_assert(offsetof(SteppedEffect, unknown_0x28) == 0x28, "SteppedEffect layout");
_Static_assert(offsetof(SteppedEffect, put_off) == 0x40, "SteppedEffect layout");
typedef struct { uint32_t object, next; } EffectPart;
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t with_nothing;       /* +0x14  () */
    uint8_t  unknown_0x18[8];
    uint32_t start_put_off;      /* +0x20  () */
} SteppedEffectClass;
_Static_assert(offsetof(SteppedEffectClass, start_put_off) == 0x20, "SteppedEffectClass layout");

static void effect_parts_update(uint32_t effect_va)
{
    SteppedEffect *effect = GUEST(SteppedEffect, effect_va);

    if (!(GUEST(const EffectKind, effect->kind)->flags & EFFECT_LEFT_ALONE)) {
        if (effect->put_off) {
            guest_thiscall(GUEST(const SteppedEffectClass, effect->vtable)->start_put_off, effect_va, 0, NULL);
            effect->put_off = 0;
        } else if (!effect->unknown_0x28) {
            guest_thiscall(GUEST(const SteppedEffectClass, effect->vtable)->with_nothing, effect_va, 0, NULL);
        }
    }
    for (effect->walking = effect->parts; effect->walking; effect->walking = GUEST(const EffectPart, effect->walking)->next) {
        const uint32_t object = GUEST(const EffectPart, effect->walking)->object;
        if (object)
            guest_thiscall(EFFECT_PART_UPDATE_VA, object, 0, NULL);
    }
}

/* thiscall, no arguments; plain ret; its one caller (0x0011B0C9) uses no result. The slots and the
 * nodes' own updates write what they write: objects_writes_decline. */
void objects_glue_effect_parts_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    effect_parts_update(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0010C0F0: go through the effects attached to an object (AttachedNode, above) and have those that are
 * there make one more call of the object they hold (0x001047D0). An entry whose word at +0x50 is negative
 * is passed over unless it hangs on a bone. */
#define HANDLE_CALL_11BE20_VA 0x001047D0u        /* thiscall (handle), () */
typedef struct { uint32_t next; } AttachedHead;  /* the list's own node: the walk ends there */
typedef struct { uint32_t unknown_0x00; AttachedHead head; } AttachedItemsOwner;                  /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x50]; int32_t order; } AttachedItemTail;               /* +0x50 */
_Static_assert(offsetof(AttachedItemTail, order) == 0x50, "AttachedItemTail layout");

static void attached_item_call(uint32_t item_va)
{
    const uint32_t handle = item_va + (uint32_t)offsetof(AttachedItem, object), mask = ATTACHED_NOT_THERE;
    if (guest_thiscall(HANDLE_INHERITED_FLAGS_VA, handle, 1, &mask) == ATTACHED_NOT_THERE)
        return;
    if (GUEST(const AttachedItemTail, item_va)->order >= 0 || GUEST(const AttachedItem, item_va)->bone)
        guest_thiscall(HANDLE_CALL_11BE20_VA, handle, 0, NULL);
}

static void attached_items_call(uint32_t holder_va)
{
    const uint32_t head = holder_va + (uint32_t)offsetof(AttachedItemsOwner, head);
    for (uint32_t node = GUEST_U32(head); node != head; node = GUEST(const AttachedNode, node)->next)
        attached_item_call(GUEST(const AttachedNode, node)->item);
}

/* thiscall; plain ret; four saved registers when the list is not empty; the caller reads no result */
void objects_glue_attached_items_call(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    attached_items_call(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000D2E50: a checked cast to a resource manager: the object itself if its first virtual method, asked
 * with the id the manager classes accept, says yes; else 0. */
#define KIND_RESOURCE_MANAGER 0xE60EE861u
typedef struct { uint32_t is_kind; } ManagerKindVtable;                                       /* +0x00: (id) -> bool */

static uint32_t as_resource_manager(uint32_t object)
{
    const uint32_t kind = KIND_RESOURCE_MANAGER;
    if (!object)
        return 0;
    return (uint8_t)guest_thiscall(GUEST(const ManagerKindVtable, GUEST_U32(object))->is_kind, object, 1, &kind) ? object : 0;
}

/* thiscall, plain ret, one saved register */
void objects_glue_as_resource_manager(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = as_resource_manager(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000D2480: a sound's voice is gone: forget it, and once none of the three voices is left tell the
 * object (its method at +0x04). */
#define NO_VOICE 0xFFFFFFFFu
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x54]; uint32_t voice[3]; } ThreeVoices;       /* +0x58 */
typedef struct { uint32_t unknown_0x00, all_gone; } ThreeVoicesVtable;                        /* +0x04: () */
_Static_assert(offsetof(ThreeVoices, voice) == 0x58, "ThreeVoices layout");

static void voice_forget(uint32_t self, uint32_t gone)
{
    ThreeVoices *v = GUEST(ThreeVoices, self);
    int left = 0;
    for (int i = 0; i < 3; i++) {
        if (v->voice[i] == gone)
            v->voice[i] = NO_VOICE;
        if (v->voice[i] != NO_VOICE)
            left++;
    }
    if (left == 0)
        guest_thiscall(GUEST(const ThreeVoicesVtable, v->vtable)->all_gone, self, 0, NULL);
}

/* thiscall (voice); ret 4; the two saved registers are off the stack again at the call; no result */
void objects_glue_voice_forget(void)
{
    voice_forget(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x000D2410 (slot +0x04 of the vtable 0x00233428): this class's own copy of a routine of its base, which
 * tells the object's owner and gives it back to the pool (0x000CFE20, not readable yet). */
#define SOUND_OBJECT_FINISH_VA 0x000CFE20u       /* thiscall () */
static void sound_object_finish(uint32_t self) { guest_thiscall(SOUND_OBJECT_FINISH_VA, self, 0, NULL); }

void objects_glue_sound_object_finish(void)      /* thiscall, a tail jump, plain ret; no result */
{
    sound_object_finish(g_ecx);
    guest_return(0);
}

/* 0x000DB450 (the routine 0x000DB5E0 puts at +0x1C of the resource manager, called there by
 * kept_routine_call): the manager's step while it changes what is loaded. In the change (flag 2) it is
 * announced once (flag 4) and the database told; when the manager says it is through, that is announced,
 * both flags fall and the routine kept at +0x20 runs, once. Outside a change the database is stepped, and
 * whoever waits at +0x18 is handed the time step. */
#define DATABASE_FLAG_VA    0x000DB940u          /* thiscall () */
#define DATABASE_BUSY_VA    0x000DBA30u          /* thiscall () */
#define DATABASE_STEP_VA    0x000DB9C0u          /* thiscall () */
#define CHANGE_STARTED      0xA4FF6B0Cu
#define CHANGE_DONE         0x4BED1273u
enum { MANAGER_CHANGING = 2, MANAGER_ANNOUNCED = 4 };
typedef struct {
    uint32_t vtable;             /* +0x0000  StepManagerVtable * */
    uint8_t  unknown_0x0004[0x14];
    uint32_t waiting;            /* +0x0018  0 when there is none */
    uint32_t unknown_0x001C;
    uint32_t when_done;          /* +0x0020  thiscall (), or 0 */
    uint8_t  unknown_0x0024[0x4A28 - 0x24];
    uint32_t database;           /* +0x4A28  StepDatabase *, or 0 */
    uint32_t unknown_0x4A2C;
    uint32_t flags;              /* +0x4A30 */
} StepManager;
typedef struct {
    uint8_t  unknown_0x00[0x38];
    uint32_t announce;           /* +0x38  (message, 0) */
    uint8_t  unknown_0x3C[0x24];
    uint32_t is_through;         /* +0x60  () -> bool */
} StepManagerVtable;
typedef struct { uint8_t unknown_0x000[0x4B4]; uint32_t cache; } StepDatabase;                /* +0x4B4 */
typedef struct { uint8_t unknown_0x00[0xA4]; int32_t wanted; } StepDatabaseCache;             /* +0xA4 */
typedef struct { uint32_t unknown_0x00, step; } StepWaitingVtable;                            /* +0x04: (dt) */
_Static_assert(offsetof(StepManager, when_done) == 0x20, "StepManager layout");
_Static_assert(offsetof(StepManager, database) == 0x4A28, "StepManager layout");
_Static_assert(offsetof(StepManager, flags) == 0x4A30, "StepManager layout");
_Static_assert(offsetof(StepManagerVtable, is_through) == 0x60, "StepManagerVtable layout");
_Static_assert(offsetof(StepDatabase, cache) == 0x4B4, "StepDatabase layout");
_Static_assert(offsetof(StepDatabaseCache, wanted) == 0xA4, "StepDatabaseCache layout");

static void manager_announce(uint32_t self, uint32_t message)
{
    const uint32_t args[2] = { message, 0 };
    guest_thiscall(GUEST(const StepManagerVtable, GUEST(const StepManager, self)->vtable)->announce, self, 2, args);
}

static void manager_change_step(uint32_t self)
{
    StepManager *m = GUEST(StepManager, self);
    if (!(m->flags & MANAGER_ANNOUNCED)) {
        m->flags |= MANAGER_ANNOUNCED;
        manager_announce(self, CHANGE_STARTED);
    }
    if (m->database)
        guest_thiscall(DATABASE_FLAG_VA, m->database, 0, NULL);
    if (!(uint8_t)guest_thiscall(GUEST(const StepManagerVtable, m->vtable)->is_through, self, 0, NULL))
        return;
    manager_announce(self, CHANGE_DONE);
    const uint32_t when_done = m->when_done;
    m->flags &= ~(uint32_t)(MANAGER_CHANGING | MANAGER_ANNOUNCED);
    if (when_done) {
        guest_thiscall(when_done, self, 0, NULL);
        m->when_done = 0;
    }
}

static void manager_database_step(const StepManager *m)
{
    const uint32_t database = m->database;
    if (!database)
        return;
    if (GUEST(const StepDatabaseCache, GUEST(const StepDatabase, database)->cache)->wanted > 0)
        guest_thiscall(DATABASE_BUSY_VA, database, 0, NULL);
    guest_thiscall(DATABASE_STEP_VA, m->database, 0, NULL);
}

static void manager_waiting_step(const StepManager *m, uint32_t dt_bits)
{
    const uint32_t waiting = m->waiting;
    if (waiting)
        guest_thiscall(GUEST(const StepWaitingVtable, GUEST_U32(waiting))->step, waiting, 1, &dt_bits);
}

/* thiscall (dt); ret 4; one saved register, off the stack again for the last call, a tail jump that pops
 * the argument; no result (kept_routine_call's caller reads none) */
void objects_glue_manager_step(void)
{
    const uint32_t entry = g_esp, self = g_ecx, dt = guest_arg(0);
    const bool changing = (GUEST(const StepManager, self)->flags & MANAGER_CHANGING) != 0;
    g_esp = entry - 4u;
    if (changing)
        manager_change_step(self);
    else
        manager_database_step(GUEST(const StepManager, self));
    g_esp = entry;
    if (!changing)
        manager_waiting_step(GUEST(const StepManager, self), dt);
    guest_return(4);
}

/* 0x000DAA50, 0x000DAA70: the two routines the game's lua_dofile (0x00192B90) reads its files with
 * (0x000DAA90 hands their addresses to 0x00138D40): open a file by name, through the resource manager's
 * methods at +0x48 and +0x4C, and close it. The second method does nothing in either manager class. */
#define LUA_MANAGER_HOLDER_VA 0x00250B6Cu
#define FILE_CLOSE_NOTHING_VA    0x000C7E80u
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t manager; } LuaManagerHolder;         /* +0x24 */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t open_file, close_file; } LuaFileVtable;  /* +0x48, +0x4C */
_Static_assert(offsetof(LuaManagerHolder, manager) == 0x24, "LuaManagerHolder layout");
_Static_assert(offsetof(LuaFileVtable, close_file) == 0x4C, "LuaFileVtable layout");

static uint32_t lua_file_manager(void) { return GUEST(const LuaManagerHolder, GUEST_U32(LUA_MANAGER_HOLDER_VA))->manager; }

/* the file's contents; its length goes to `length_out` */
static uint32_t lua_file_open(uint32_t name, uint32_t length_out)
{
    const uint32_t manager = lua_file_manager(), args[2] = { name, length_out };
    return guest_thiscall(GUEST(const LuaFileVtable, GUEST_U32(manager))->open_file, manager, 2, args);
}

static uint32_t lua_file_close(uint32_t contents)
{
    const uint32_t manager = lua_file_manager();
    return guest_thiscall(GUEST(const LuaFileVtable, GUEST_U32(manager))->close_file, manager, 1, &contents);
}

/* registers: ecx = the name, edx = where the length goes; one saved register; plain ret */
void objects_glue_lua_file_open(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = lua_file_open(g_ecx, g_edx);
    g_esp = entry;
    guest_return(0);
}

/* register: ecx = the contents; plain ret. eax: the manager's address, which the empty method leaves. */
void objects_glue_lua_file_close(void)
{
    g_eax = lua_file_manager();
    g_eax = lua_file_close(g_ecx);
    guest_return(0);
}

int objects_writes_lua_file_close(GuestRange *out, int max)
{
    (void)out; (void)max;
    return GUEST(const LuaFileVtable, GUEST_U32(lua_file_manager()))->close_file == FILE_CLOSE_NOTHING_VA ? 0 : -1;
}

/* 0x00108260: make the physics body of a prop whose model has a shape of kind 12, directly or inside one of
 * kind 7: with `second` from the shape's second description, else from its first. The body is put where the
 * prop's node is and into the world. Returns it, or 0 when the model has no such shape. */
#define PROP_BODY_BYTES        0xC8u
#define PROP_BODY_ALLOC_VA     0x0006B6F0u       /* cdecl (bytes) */
#define PROP_BODY_CONSTRUCT_VA 0x001363C0u       /* thiscall, seven arguments (construct_2380c0) */
#define PROP_BODY_OWNER_VA     0x00107960u       /* thiscall () */
#define PROP_BODY_LAYER        0x9805A0A6u
#define PROP_BODY_ONE          0x3F800000u       /* 1.0f */
enum { SHAPE_KIND_WRAPPER = 7, SHAPE_KIND_BODY = 12, PROP_BODY_MODE = 2 };
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t kind;               /* +0x10 */
    uint8_t  unknown_0x14[0x0C];
    uint32_t first;              /* +0x20  of a wrapper, the shape inside; else a ShapedBodyDescription * */
    uint8_t  unknown_0x24[8];
    uint32_t second;             /* +0x2C  ShapedBodyDescription * */
} BodyShapeRecord;
typedef struct {
    uint32_t value_0x00;         /* +0x00 */
    uint16_t value_0x04;         /* +0x04 */
    uint16_t unknown_0x06;
    uint32_t value_0x08[3];      /* +0x08 */
    uint32_t unknown_0x14;
    uint32_t value_0x18[2];      /* +0x18 */
    uint32_t value_0x20;         /* +0x20  handed to the body when it is created */
} ShapedBodyDescription;
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t shape;              /* +0x18  BodyShapeRecord *, or 0 */
    uint8_t  unknown_0x1C[4];
    Vec3     position;           /* +0x20 */
    uint8_t  unknown_0x2C[0x14];
    Orientation4 orientation;    /* +0x40 */
} ShapedBodyNode;
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0xC0]; uint32_t owner; } ShapedBody;     /* +0xC4 */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t set_position;       /* +0x18  (position) */
    uint8_t  unknown_0x1C[0x10];
    uint32_t set_orientation;    /* +0x2C  (orientation) */
    uint8_t  unknown_0x30[0x1C];
    uint32_t set_in_world;       /* +0x4C  (yes, 0) */
    uint8_t  unknown_0x50[0x48];
    uint32_t create;             /* +0x98  (mode, layer, x, 1.0, 0) */
} ShapedBodyVtable;
_Static_assert(offsetof(BodyShapeRecord, second) == 0x2C, "BodyShapeRecord layout");
_Static_assert(offsetof(ShapedBodyDescription, value_0x20) == 0x20, "ShapedBodyDescription layout");
_Static_assert(offsetof(ShapedBodyNode, position) == 0x20, "ShapedBodyNode layout");
_Static_assert(offsetof(ShapedBodyNode, orientation) == 0x40, "ShapedBodyNode layout");
_Static_assert(offsetof(ShapedBody, owner) == 0xC4, "ShapedBody layout");
_Static_assert(offsetof(ShapedBodyVtable, set_orientation) == 0x2C, "ShapedBodyVtable layout");
_Static_assert(offsetof(ShapedBodyVtable, set_in_world) == 0x4C, "ShapedBodyVtable layout");
_Static_assert(offsetof(ShapedBodyVtable, create) == 0x98, "ShapedBodyVtable layout");

/* the description to build from, or 0 */
static uint32_t prop_body_description(uint32_t node_va, bool second)
{
    uint32_t shape_va = GUEST(const ShapedBodyNode, node_va)->shape;
    if (shape_va && GUEST(const BodyShapeRecord, shape_va)->kind == SHAPE_KIND_WRAPPER)
        shape_va = GUEST(const BodyShapeRecord, shape_va)->first;
    if (!shape_va || GUEST(const BodyShapeRecord, shape_va)->kind != SHAPE_KIND_BODY)
        return 0;
    return second ? GUEST(const BodyShapeRecord, shape_va)->second : GUEST(const BodyShapeRecord, shape_va)->first;
}

static uint32_t prop_body_allocate(const ShapedBodyDescription *d)
{
    const uint32_t bytes = PROP_BODY_BYTES;
    const uint32_t body = guest_thiscall(PROP_BODY_ALLOC_VA, 0, 1, &bytes);
    if (!body)
        return 0;
    const uint32_t args[7] = { d->value_0x08[0], d->value_0x08[1], d->value_0x08[2], d->value_0x04,
                               d->value_0x00, d->value_0x18[0], d->value_0x18[1] };
    return guest_thiscall(PROP_BODY_CONSTRUCT_VA, body, 7, args);
}

/* `prop_va`: a word with the address of the prop's node. `position_va`: room for a copy of the position. A
 * refused allocation is not looked for: the body would then be at address 0 (kept). */
static uint32_t prop_body_make(uint32_t prop_va, const ShapedBodyDescription *d, uint32_t position_va)
{
    static const uint32_t k_in_world[2] = { 1, 0 };
    const uint32_t body_va = prop_body_allocate(d);
    ShapedBody *body = GUEST(ShapedBody, body_va);
    body->owner = guest_thiscall(PROP_BODY_OWNER_VA, prop_va, 0, NULL);
    *GUEST(Vec3, position_va) = GUEST(const ShapedBodyNode, GUEST_U32(prop_va))->position;
    guest_thiscall(GUEST(const ShapedBodyVtable, body->vtable)->set_position, body_va, 1, &position_va);
    const uint32_t orientation = GUEST_U32(prop_va) + (uint32_t)offsetof(ShapedBodyNode, orientation);
    guest_thiscall(GUEST(const ShapedBodyVtable, body->vtable)->set_orientation, body_va, 1, &orientation);
    const uint32_t create[5] = { PROP_BODY_MODE, PROP_BODY_LAYER, d->value_0x20, PROP_BODY_ONE, 0 };
    guest_thiscall(GUEST(const ShapedBodyVtable, body->vtable)->create, body_va, 5, create);
    guest_thiscall(GUEST(const ShapedBodyVtable, body->vtable)->set_in_world, body_va, 2, k_in_world);
    return body_va;
}

/* thiscall (a dword whose low byte counts); ret 4; three words of locals, the position, and three saved
 * registers */
void objects_glue_prop_body_make(void)
{
    const uint32_t entry = g_esp, prop = g_ecx;
    const uint32_t description = prop_body_description(GUEST_U32(prop), (uint8_t)guest_arg(0) != 0);
    g_esp = entry - 0x18u;
    g_eax = description ? prop_body_make(prop, GUEST(const ShapedBodyDescription, description), entry - 0x0Cu) : 0;
    g_esp = entry;
    guest_return(4);
}

/* 0x000A7790: aim the ray a targeting ability looks along: where it starts, which way it goes and
 * one more vector, which is only kept. The first two are kept as well, and given to the ray's
 * shape. */
#define SHAPE_SET_DIRECTION_VA 0x0009D4B0u   /* thiscall (vec3): set_point_scaled in leaves.c */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t shape;              /* +0x10 */
    uint8_t  unknown_0x14[8];
    uint32_t kept[3];            /* +0x1C  a vector, moved as bits like the other two */
    uint8_t  unknown_0x28[0x40];
    uint32_t start[3];           /* +0x68 */
    uint32_t direction[3];       /* +0x74 */
} AimedRay;
_Static_assert(offsetof(AimedRay, kept) == 0x1C, "AimedRay layout");
_Static_assert(offsetof(AimedRay, start) == 0x68, "AimedRay layout");
_Static_assert(offsetof(AimedRay, direction) == 0x74, "AimedRay layout");

static void ray_vector_copy(uint32_t to[3], uint32_t from_va)
{
    const uint32_t *from = GUEST(const uint32_t, from_va);
    to[0] = from[0];
    to[1] = from[1];
    to[2] = from[2];
}

static void ray_aim(uint32_t ray_va, uint32_t start, uint32_t direction, uint32_t kept)
{
    AimedRay *ray = GUEST(AimedRay, ray_va);
    const uint32_t own_start = ray_va + (uint32_t)offsetof(AimedRay, start);
    const uint32_t own_direction = ray_va + (uint32_t)offsetof(AimedRay, direction);
    ray_vector_copy(ray->start, start);
    ray_vector_copy(ray->direction, direction);
    guest_thiscall(GUEST(const ProbeShapeVtable, GUEST_U32(ray->shape))->set_position, ray->shape, 1, &own_start);
    guest_thiscall(SHAPE_SET_DIRECTION_VA, ray->shape, 1, &own_direction);
    ray_vector_copy(ray->kept, kept);
}

/* thiscall, three arguments, ret 12, two saved registers; no result */
void objects_glue_ray_aim(void)
{
    const uint32_t entry = g_esp, start = guest_arg(0), direction = guest_arg(1), kept = guest_arg(2);
    g_esp = entry - 8u;
    ray_aim(g_ecx, start, direction, kept);
    g_esp = entry;
    guest_return(12);
}

/* 0x0009B7E0: step a weapon's looks by dt, while either of its two flags asks for it: the model at
 * +0x10, and with a third flag the model at +0x0C, the parts that spin and an animated texture. */
#define SPIN_ANGLES_ADVANCE_VA  0x00092C90u   /* thiscall (dt) */
#define TEXTURE_ANIM_UPDATE_VA  0x000933E0u   /* thiscall (dt) */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t effect_model;       /* +0x00C  ScaleOwner *, may be 0 */
    uint32_t model;              /* +0x010  ScaleOwner *, may be 0 */
    uint8_t  unknown_0x14[0x10];
    uint32_t spinning;           /* +0x024  the spinning parts start here */
    uint8_t  unknown_0x28[0xA4];
    uint32_t texture_anim;       /* +0x0CC  the texture animation player starts here */
    uint8_t  unknown_0xD0[0x44];
    uint8_t  is_shown;           /* +0x114 */
    uint8_t  effect_is_on;       /* +0x115 */
    uint8_t  unknown_0x116[0x12];
    uint8_t  keeps_moving;       /* +0x128 */
} WeaponLooks;
_Static_assert(offsetof(WeaponLooks, spinning) == 0x24, "WeaponLooks layout");
_Static_assert(offsetof(WeaponLooks, texture_anim) == 0xCC, "WeaponLooks layout");
_Static_assert(offsetof(WeaponLooks, effect_is_on) == 0x115, "WeaponLooks layout");
_Static_assert(offsetof(WeaponLooks, keeps_moving) == 0x128, "WeaponLooks layout");

static void weapon_looks_step(uint32_t weapon_va, uint32_t dt)
{
    const WeaponLooks *weapon = GUEST(const WeaponLooks, weapon_va);
    if (!weapon->is_shown && !weapon->keeps_moving)
        return;
    if (weapon->model)
        owner_animator_tick(GUEST(ScaleOwner, weapon->model), dt);
    if (!weapon->effect_is_on)
        return;
    if (weapon->effect_model)
        owner_animator_tick(GUEST(ScaleOwner, weapon->effect_model), dt);
    guest_thiscall(SPIN_ANGLES_ADVANCE_VA, weapon_va + (uint32_t)offsetof(WeaponLooks, spinning), 1, &dt);
    guest_thiscall(TEXTURE_ANIM_UPDATE_VA, weapon_va + (uint32_t)offsetof(WeaponLooks, texture_anim), 1, &dt);
}

/* thiscall, one argument, ret 4, three saved registers; no result */
void objects_glue_weapon_looks_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 12u;
    weapon_looks_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* 0x0006AF20: once a frame (message D2EB1B81, "simulate"), which of a set of places in the level
 * are open and which open one is nearest to the player; that one is switched on.
 *
 * A place is open when the set's own condition and the place's hold: each is an id that must be in
 * the table of 0x00089840, or none. Every place is told whether it is open. While the set as a
 * whole is on (+0x40) only the nearest place is switched on; otherwise every one is switched
 * off. The nearest so far starts at the distance of the last nearest (kept), so another must be
 * at least as near to take over; a NaN never is. When no open place is, the nearest is none. */
#define MESSAGE_SIMULATE_PLACES 0xD2EB1B81u
#define PLACES_CONDITION_VA     0x002487A8u   /* the address of the object whose +0x3C is the set's condition */
#define CONDITION_TABLE_VA      0x00089840u   /* () -> the table */
#define CONDITION_FIND_VA       0x0008AD10u   /* thiscall (id) -> the entry, or 0 */
#define PLACE_SWITCH_VA         0x0006B280u   /* thiscall (on): switched_object_set */
#define DISTANCE_NONE           3.40282347e38f
typedef struct { uint32_t vtable, kind, seconds; } FrameMessage;             /* +0x08: a float, moved as bits */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t listener;           /* +0x14: an interface; its first method hears whether it is open */
    uint8_t  unknown_0x18[0xA8];
    uint8_t  is_open;            /* +0xC0 */
    uint8_t  unknown_0xC1[3];
    float    distance;           /* +0xC4  to the player */
    uint8_t  unknown_0xC8[8];
    uint32_t condition;          /* +0xD0 */
} LevelPlace;
_Static_assert(offsetof(LevelPlace, listener) == 0x14, "LevelPlace layout");
_Static_assert(offsetof(LevelPlace, is_open) == 0xC0, "LevelPlace layout");
_Static_assert(offsetof(LevelPlace, distance) == 0xC4, "LevelPlace layout");
_Static_assert(offsetof(LevelPlace, condition) == 0xD0, "LevelPlace layout");
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t first;              /* +0x10: the head of a ring of GroupLink */
    uint8_t  unknown_0x14[0x28];
    uint32_t condition;          /* +0x3C */
    uint8_t  is_on;              /* +0x40 */
    uint8_t  unknown_0x41[3];
    uint32_t nearest;            /* +0x44  LevelPlace *, 0 for none */
} LevelPlaces;
_Static_assert(offsetof(LevelPlaces, first) == 0x10, "LevelPlaces layout");
_Static_assert(offsetof(LevelPlaces, condition) == 0x3C, "LevelPlaces layout");
_Static_assert(offsetof(LevelPlaces, nearest) == 0x44, "LevelPlaces layout");

static bool condition_holds(uint32_t id)
{
    if (!id)
        return true;
    /* the id is already waiting for the search when the table is asked for */
    const uint32_t table = guest_call(CONDITION_TABLE_VA, 0, 0, 1, &id);
    return guest_thiscall(CONDITION_FIND_VA, table, 1, &id) != 0;
}

static void place_tell_open(uint32_t place, uint32_t open)
{
    const uint32_t listener = place + (uint32_t)offsetof(LevelPlace, listener);
    guest_thiscall(GUEST_U32(GUEST_U32(listener)), listener, 1, &open);
}

static void place_switch(uint32_t place, uint32_t on) { guest_thiscall(PLACE_SWITCH_VA, place, 1, &on); }

/* the nearest open place; every place told, and switched off where that is due */
static uint32_t places_open_and_nearest(const LevelPlaces *places, uint32_t head, bool set_holds)
{
    uint32_t nearest = 0;
    float best = places->nearest ? GUEST(const LevelPlace, places->nearest)->distance : DISTANCE_NONE;
    for (uint32_t link = GUEST(const GroupLink, head)->next; link != head; link = GUEST(const GroupLink, link)->next) {
        const uint32_t place_va = GUEST(const GroupLink, link)->member;
        LevelPlace *place = GUEST(LevelPlace, place_va);
        const bool open = set_holds && condition_holds(place->condition);
        place_tell_open(place_va, open);
        if (open && place->distance <= best) {
            best = place->distance;
            nearest = place_va;
        }
        place->is_open = open;
        if (!open || !places->is_on)
            place_switch(place_va, 0);
    }
    return nearest;
}

/* The argument's place holds whether the set's condition holds (its low byte) and, when the
 * nearest is switched on at the end, the 1 for that (kept). */
typedef union { uint32_t message, on; uint8_t set_holds; } PlacesArgument;

static void places_message(uint32_t places_va, PlacesArgument *argument)
{
    LevelPlaces *places = GUEST(LevelPlaces, places_va);
    if (GUEST(const FrameMessage, argument->message)->kind != MESSAGE_SIMULATE_PLACES)
        return;
    argument->set_holds = condition_holds(GUEST(const LevelPlaces, GUEST_U32(PLACES_CONDITION_VA))->condition);
    const uint32_t nearest = places_open_and_nearest(places, places_va + (uint32_t)offsetof(LevelPlaces, first),
                                                     argument->set_holds);
    if (places->nearest != nearest) {
        if (places->nearest && places->is_on)
            place_switch(places->nearest, 1);     /* the old one, on (kept) */
        places->nearest = nearest;
    }
    if (places->nearest && places->is_on) {
        argument->on = 1;
        place_switch(places->nearest, 1);
    }
}

/* thiscall, one argument, ret 4 (the last switch is a tail jump that pops the same); no result.
 * Two locals and four saved registers while it goes through the places. */
void objects_glue_places_message(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 24u;
    places_message(g_ecx, GUEST(PlacesArgument, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x000428F0: step the looks of a prop by dt: its own model's animation, then every effect its
 * description lists, then every separate part that is not turned off. */
#define EFFECT_MODEL_STEP_VA 0x0004B5B0u   /* thiscall (dt): effect_model_step */
#define PART_IS_OFF_VA       0x0004A330u   /* thiscall () -> bool: the byte at +0x5C */
typedef struct { uint8_t unknown_0x00[0xA8]; } PropEffect;                               /* a ModelEffect starts it */
typedef struct { int32_t count; } PropEffectList;
typedef struct {
    uint8_t  unknown_0x00[0x7C];
    uint32_t effects;            /* +0x7C  PropEffectList * */
    uint32_t unknown_0x80;
    uint32_t parts;              /* +0x84  PropEffectList *, may be 0 */
} PropDescription;
_Static_assert(offsetof(PropDescription, effects) == 0x7C, "PropDescription layout");
_Static_assert(offsetof(PropDescription, parts) == 0x84, "PropDescription layout");
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t instance;           /* +0x28  ScaleOwner * */
    uint8_t  unknown_0x2C[0xB4];
    uint32_t description;        /* +0xE0  PropDescription * */
    uint32_t unknown_0xE4;
    uint32_t effects;            /* +0xE8  PropEffect[] */
    uint8_t  unknown_0xEC[0x14];
    uint32_t parts;              /* +0x100  guest addresses of ModelEffects, some 0 */
} PropWithEffects;
_Static_assert(offsetof(PropWithEffects, instance) == 0x28, "PropWithEffects layout");
_Static_assert(offsetof(PropWithEffects, description) == 0xE0, "PropWithEffects layout");
_Static_assert(offsetof(PropWithEffects, effects) == 0xE8, "PropWithEffects layout");
_Static_assert(offsetof(PropWithEffects, parts) == 0x100, "PropWithEffects layout");

static int32_t prop_effect_count(const PropWithEffects *prop)
{
    return GUEST(const PropEffectList, GUEST(const PropDescription, prop->description)->effects)->count;
}

static int32_t prop_part_count(const PropWithEffects *prop)
{
    const uint32_t list = GUEST(const PropDescription, prop->description)->parts;
    return list ? GUEST(const PropEffectList, list)->count : 0;
}

static bool prop_model_plays(const PropWithEffects *prop)
{
    const uint32_t records = GUEST(const ScaleOwner, prop->instance)->records;
    return records && GUEST(const AnimatorSwitch, records)->running && GUEST(const ScaleRecord70, records)->obj;
}

static void prop_looks_step(const PropWithEffects *prop, uint32_t dt)
{
    if (prop_model_plays(prop))
        owner_animator_tick(GUEST(ScaleOwner, prop->instance), dt);
    for (int32_t i = 0; i < prop_effect_count(prop); i++)
        guest_thiscall(EFFECT_MODEL_STEP_VA, prop->effects + (uint32_t)i * (uint32_t)sizeof(PropEffect), 1, &dt);
    for (int32_t i = 0; i < prop_part_count(prop); i++) {
        const uint32_t part = GUEST(const uint32_t, prop->parts)[i];
        if (part && !(uint8_t)guest_thiscall(PART_IS_OFF_VA, part, 0, NULL))
            guest_thiscall(EFFECT_MODEL_STEP_VA, GUEST(const uint32_t, prop->parts)[i], 1, &dt);
    }
}

/* thiscall, one argument, ret 4; no result. Three saved registers (a fourth, not kept apart here,
 * while the effects are stepped). */
void objects_glue_prop_looks_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 12u;
    prop_looks_step(GUEST(const PropWithEffects, g_ecx), dt);
    g_esp = entry;
    guest_return(4);
}

static int effect_model_ranges(GuestRange *out, int max, int n, uint32_t effect_va, uint32_t dt)
{
    const ModelEffect *effect = GUEST(const ModelEffect, effect_va);
    if (n < 0 || !GUEST(const EffectSource, effect->source)->content)
        return n;
    return owner_animator_ranges(out, max, n, effect->model, dt);
}

/* what each model's step writes; the prop's own is declared whether it plays or not */
int objects_writes_prop_looks_step(GuestRange *out, int max)
{
    const PropWithEffects *prop = GUEST(const PropWithEffects, g_ecx);
    const uint32_t dt = guest_arg(0);
    int n = owner_animator_ranges(out, max, 0, prop->instance, dt);
    for (int32_t i = 0; i < prop_effect_count(prop) && n >= 0; i++)
        n = effect_model_ranges(out, max, n, prop->effects + (uint32_t)i * (uint32_t)sizeof(PropEffect), dt);
    for (int32_t i = 0; i < prop_part_count(prop) && n >= 0; i++)
        if (GUEST(const uint32_t, prop->parts)[i])
            n = effect_model_ranges(out, max, n, GUEST(const uint32_t, prop->parts)[i], dt);
    return n;
}

/* 0x000685A0: once a second, which paths of the level have an end within 200 of where this object
 * looks for them (+0x998, only over the ground): the numbers of those that are open are collected.
 * Nothing is done, and the second is not started again, without either of the two things that use
 * the list (+0x6B0, +0x808). A distance that is not a number counts as near for the first end. */
#define LEVEL_PATHS_VA       0x0025AB64u   /* the address of the level's paths, may be 0 */
#define PATH_NEAR_SQUARE_VA  0x0024875Cu   /* 40000.0f */
#define NUMBERS_ERASE_VA     0x00011C50u   /* thiscall on the list: (first, last) */
#define NUMBERS_APPEND_VA    0x0002FDD0u   /* thiscall on the list: (place out, number) */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t point_count; Vec3 points[1]; } PathCourse;   /* +0x20 */
_Static_assert(offsetof(PathCourse, points) == 0x20, "PathCourse layout");
typedef struct {
    uint8_t  unknown_0x00[8];
    uint8_t  is_closed;          /* +0x08 */
    int8_t   users;              /* +0x09  these two names are guesses: what matters is the test below */
    uint8_t  unknown_0x0A[6];
    int32_t  users_wanted;       /* +0x10 */
    uint32_t course;             /* +0x14  PathCourse * */
} LevelPath;
_Static_assert(offsetof(LevelPath, users_wanted) == 0x10, "LevelPath layout");
typedef struct { int32_t count; uint32_t paths[1]; } LevelPathList;                      /* LevelPath * */
typedef struct { uint32_t unknown_0x00, list; } LevelPathHolder;                         /* +0x04 */
typedef struct { uint32_t count, capacity, numbers; } NumberList;                        /* +0x08  uint32_t[] */
typedef struct {
    uint8_t    unknown_0x000[0x6B0];
    uint32_t   user_a;           /* +0x6B0 */
    uint8_t    unknown_0x6B4[0x154];
    uint32_t   user_b;           /* +0x808 */
    uint8_t    unknown_0x80C[0x148];
    NumberList near_paths;       /* +0x954 */
    float      until_next;       /* +0x960  seconds */
    uint8_t    unknown_0x964[0x34];
    float      x, y;             /* +0x998 */
} PathSeeker;
_Static_assert(offsetof(PathSeeker, user_a) == 0x6B0, "PathSeeker layout");
_Static_assert(offsetof(PathSeeker, user_b) == 0x808, "PathSeeker layout");
_Static_assert(offsetof(PathSeeker, near_paths) == 0x954, "PathSeeker layout");
_Static_assert(offsetof(PathSeeker, until_next) == 0x960, "PathSeeker layout");
_Static_assert(offsetof(PathSeeker, x) == 0x998, "PathSeeker layout");

/* (y - p.y)^2 + (x - p.x)^2 */
static double ground_square(const PathSeeker *seeker, const Vec3 *p)
{
    const double dx = x87_sub(seeker->x, p->x), dy = x87_sub(seeker->y, p->y);
    return x87_add(x87_mul(dy, dy), x87_mul(dx, dx));
}

static bool path_end_is_near(const PathSeeker *seeker, uint32_t path_va)
{
    const LevelPath *path = GUEST(const LevelPath, path_va);
    const float limit = *GUEST(const float, PATH_NEAR_SQUARE_VA);
    if (path->is_closed || !(path->users > 0 || path->users_wanted - path->users > 0))
        return false;
    const PathCourse *course = GUEST(const PathCourse, path->course);
    if (!(ground_square(seeker, &course->points[0]) > limit))
        return true;
    return !(ground_square(seeker, course->points + (int32_t)course->point_count - 1) > limit);
}

/* `number` is the argument's place, where the original counts (kept); `place` is a local */
static void near_paths_collect(PathSeeker *seeker, uint32_t list_va, uint32_t number, uint32_t place)
{
    const uint32_t paths = GUEST_U32(LEVEL_PATHS_VA);
    if (!paths)
        return;
    const LevelPathHolder *holder = GUEST(const LevelPathHolder, GUEST_U32(paths));
    const int32_t count = GUEST(const LevelPathList, holder->list)->count;
    const uint32_t append[2] = { place, number };
    int32_t *i = GUEST(int32_t, number);
    for (*i = 0; *i < count; ++*i)
        if (path_end_is_near(seeker, GUEST(const LevelPathList, holder->list)->paths[*i]))
            guest_thiscall(NUMBERS_APPEND_VA, list_va, 2, append);
}

static void near_paths_update(uint32_t seeker_va, uint32_t argument, uint32_t place)
{
    PathSeeker *seeker = GUEST(PathSeeker, seeker_va);
    const uint32_t list_va = seeker_va + (uint32_t)offsetof(PathSeeker, near_paths);
    seeker->until_next = (float)x87_sub(seeker->until_next, *GUEST(const float, argument));
    if (!(seeker->until_next < 0.0f) || (!seeker->user_a && !seeker->user_b))
        return;
    const uint32_t first = seeker->near_paths.numbers;
    const uint32_t all[2] = { first, first + seeker->near_paths.count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(NUMBERS_ERASE_VA, list_va, 2, all);
    near_paths_collect(seeker, list_va, argument, place);
    seeker->until_next = 1.0f;
}

/* thiscall, one float, ret 4; no result. Two locals, then four saved registers. */
void objects_glue_near_paths_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 24u;
    near_paths_update(g_ecx, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0008D650: update a group of characters for a frame. Unless the world is frozen, those of its
 * second list whose node was drawn get message FAA22138 with the frame time; then every member of
 * the first is updated. With the debug switch at the world's +0x3046, each one's body, if it is a
 * character proxy (0947788C), is handed a white colour, for a routine that does nothing in this
 * build (0x0009F2F0). */
#define GAME_WORLD_PLACE_VA     0x00286768u
#define MESSAGE_DRAWN_STEP      0xFAA22138u
#define MESSAGE_CONSTRUCT_VA    0x00111440u   /* thiscall (kind) */
#define MESSAGE_CLASS_VA        0x00229C38u
#define KIND_CHARACTER_PROXY    0x0947788Cu
#define PROXY_DRAW_DEBUG_VA     0x0009F2F0u   /* thiscall (colour, 1): only returns */
typedef struct { uint8_t unknown_0x00[0x303C]; uint8_t frozen; uint8_t unknown_0x303D[9]; uint8_t shows_proxies; } GroupWorld;
_Static_assert(offsetof(GroupWorld, shows_proxies) == 0x3046, "GroupWorld layout");
typedef struct { uint32_t count, capacity, members; } MemberArray;                       /* +0x08  uint32_t[] */
typedef struct {
    uint32_t    unknown_0x00;
    MemberArray updated;         /* +0x04 */
    MemberArray drawn;           /* +0x10 */
} CharacterGroup;
_Static_assert(offsetof(CharacterGroup, drawn) == 0x10, "CharacterGroup layout");
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t hear;               /* +0x08  (message) */
    uint8_t  unknown_0x0C[0x74];
    uint32_t update;             /* +0x80  (dt) */
} GroupedCharacterVtable;
_Static_assert(offsetof(GroupedCharacterVtable, update) == 0x80, "GroupedCharacterVtable layout");
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x24];
    uint32_t instance;           /* +0x28  GroupedInstance * */
    uint8_t  unknown_0x2C[0x94];
    uint32_t body_owner;         /* +0xC0: an interface */
} GroupedCharacter;
_Static_assert(offsetof(GroupedCharacter, instance) == 0x28, "GroupedCharacter layout");
_Static_assert(offsetof(GroupedCharacter, body_owner) == 0xC0, "GroupedCharacter layout");
typedef struct { uint32_t node; } GroupedInstance;
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t flags; } GroupedNode;              /* +0x2C */
enum { GROUPED_NODE_DRAWN = 0x40 };
typedef struct { uint32_t unknown_0x00, proxy; } GroupedBodyVtable;                      /* +0x04: () -> body */
typedef struct { float value[4]; } GroupColour;

/* the array's end is worked out again after each member, as the original does */
static bool member_array_more(const MemberArray *array, uint32_t at)
{
    return at != array->members + array->count * (uint32_t)sizeof(uint32_t);
}

static void group_tell_drawn(const CharacterGroup *group, uint32_t dt, uint32_t message_va)
{
    const uint32_t kind = MESSAGE_DRAWN_STEP;
    guest_thiscall(MESSAGE_CONSTRUCT_VA, message_va, 1, &kind);
    GUEST(FrameMessage, message_va)->seconds = dt;
    GUEST(FrameMessage, message_va)->vtable = MESSAGE_CLASS_VA;
    for (uint32_t at = group->drawn.members; member_array_more(&group->drawn, at); at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t member = GUEST_U32(at);
        const GroupedCharacter *c = GUEST(const GroupedCharacter, member);
        const uint32_t node = GUEST(const GroupedInstance, c->instance)->node;
        if (GUEST(const GroupedNode, node)->flags & GROUPED_NODE_DRAWN)
            guest_thiscall(GUEST(const GroupedCharacterVtable, c->vtable)->hear, member, 1, &message_va);
    }
}

static void member_show_proxy(uint32_t member, uint32_t colour_va)
{
    const uint32_t owner = member + (uint32_t)offsetof(GroupedCharacter, body_owner), kind = KIND_CHARACTER_PROXY;
    const uint32_t show[2] = { colour_va, 1 };
    *GUEST(GroupColour, colour_va) = (GroupColour){ { 1.0f, 1.0f, 1.0f, 1.0f } };
    uint32_t body = guest_thiscall(GUEST(const GroupedBodyVtable, GUEST_U32(owner))->proxy, owner, 0, NULL);
    if (body && !(uint8_t)guest_thiscall(GUEST_U32(GUEST_U32(body)), body, 1, &kind))
        body = 0;
    guest_thiscall(PROXY_DRAW_DEBUG_VA, body, 2, show);
}

/* the message and the colour share one place in the original's frame */
static void character_group_update(const CharacterGroup *group, uint32_t dt, uint32_t local_va)
{
    if (!GUEST(const GroupWorld, GUEST_U32(GAME_WORLD_PLACE_VA))->frozen)
        group_tell_drawn(group, dt, local_va);
    for (uint32_t at = group->updated.members; member_array_more(&group->updated, at); at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t member = GUEST_U32(at);
        guest_thiscall(GUEST(const GroupedCharacterVtable, GUEST_U32(member))->update, member, 1, &dt);
    }
    if (!GUEST(const GroupWorld, GUEST_U32(GAME_WORLD_PLACE_VA))->shows_proxies)
        return;
    for (uint32_t at = group->updated.members; member_array_more(&group->updated, at); at += (uint32_t)sizeof(uint32_t))
        member_show_proxy(GUEST_U32(at), local_va);
}

/* thiscall, one argument, ret 4; no result. Four words of locals, three saved registers. */
void objects_glue_character_group_update(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 28u;
    character_group_update(GUEST(const CharacterGroup, g_ecx), dt, entry - 16u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0008D200: the message handler of a creature (class 6E347C52). All but one kind go to the handler its class is
 * derived from; 12A7C3AB goes to what it holds at +0x13C, if that is there, and otherwise to a
 * routine of its own (0x0008D110). */
#define MESSAGE_FOR_HELD          0x12A7C3ABu
#define CREATURE_BASE_MESSAGE_VA   0x001062F0u   /* thiscall (message) */
#define CREATURE_OWN_MESSAGE_VA    0x0008D110u   /* thiscall (message) */
typedef struct { uint8_t unknown_0x00[0x13C]; uint32_t held; } MessagedCreature;          /* +0x13C */
_Static_assert(offsetof(MessagedCreature, held) == 0x13C, "MessagedCreature layout");

static void creature_message(uint32_t creature, uint32_t message)
{
    const uint32_t held = GUEST(const MessagedCreature, creature)->held;
    if (GUEST(const FrameMessage, message)->kind != MESSAGE_FOR_HELD)
        guest_thiscall(CREATURE_BASE_MESSAGE_VA, creature, 1, &message);
    else if (held)
        guest_thiscall(GUEST(const GroupMemberVtable, GUEST_U32(held))->message, held, 1, &message);
    else
        guest_thiscall(CREATURE_OWN_MESSAGE_VA, creature, 1, &message);
}

/* thiscall, one argument; each way is a tail jump whose target pops it: ret 4; no result */
void objects_glue_creature_message(void)
{
    creature_message(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x0002EBB0, 0x0002EBE0, 0x0002EC20: what a group (a ring of members from +0x1C) does with
 * three of the frame's messages (0x0002F950). After the physics (BEEFED9E), slot +0x98 of each
 * member; with FAA22138, slot +0xEC with the frame time times a rate; with "simulate", slot +0x80
 * with the frame time, after the clock of the level's paths was moved on. The next link is read
 * after the member was called. */
#define FRAME_RATE_SCALE_VA    0x00246A70u   /* 1.0f */
#define LEVEL_CLOCK_ADVANCE_VA 0x00037C60u   /* thiscall (dt): add_float_4, on the level's paths */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t first; } FrameGroup;               /* +0x1C: the head */
_Static_assert(offsetof(FrameGroup, first) == 0x1C, "FrameGroup layout");
typedef struct {
    uint8_t  unknown_0x00[0x80];
    uint32_t update;             /* +0x80  (dt) */
    uint8_t  unknown_0x84[0x14];
    uint32_t after_physics;        /* +0x98  () */
    uint8_t  unknown_0x9C[0x50];
    uint32_t step;               /* +0xEC  (dt) */
} FrameMemberVtable;
_Static_assert(offsetof(FrameMemberVtable, after_physics) == 0x98, "FrameMemberVtable layout");
_Static_assert(offsetof(FrameMemberVtable, step) == 0xEC, "FrameMemberVtable layout");

static uint32_t frame_group_head(uint32_t group) { return group + (uint32_t)offsetof(FrameGroup, first); }
static const FrameMemberVtable *frame_member_vtable(uint32_t link)
{
    return GUEST(const FrameMemberVtable, GUEST_U32(GUEST(const GroupLink, link)->member));
}

static void frame_group_after_physics(uint32_t group)
{
    const uint32_t head = frame_group_head(group);
    for (uint32_t link = GUEST(const GroupLink, head)->next; link != head; link = GUEST(const GroupLink, link)->next)
        guest_thiscall(frame_member_vtable(link)->after_physics, GUEST(const GroupLink, link)->member, 0, NULL);
}

static void frame_group_step(uint32_t group, float dt)
{
    const uint32_t head = frame_group_head(group);
    for (uint32_t link = GUEST(const GroupLink, head)->next; link != head; link = GUEST(const GroupLink, link)->next) {
        const union { float f; uint32_t bits; } scaled = { (float)x87_mul(*GUEST(const float, FRAME_RATE_SCALE_VA), dt) };
        guest_thiscall(frame_member_vtable(link)->step, GUEST(const GroupLink, link)->member, 1, &scaled.bits);
    }
}

static void frame_group_update(uint32_t group, uint32_t dt)
{
    const uint32_t head = frame_group_head(group);
    guest_thiscall(LEVEL_CLOCK_ADVANCE_VA, GUEST_U32(LEVEL_PATHS_VA), 1, &dt);
    for (uint32_t link = GUEST(const GroupLink, head)->next; link != head; link = GUEST(const GroupLink, link)->next)
        guest_thiscall(frame_member_vtable(link)->update, GUEST(const GroupLink, link)->member, 1, &dt);
}

/* thiscall, plain ret, two saved registers; no result */
void objects_glue_frame_group_after_physics(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    frame_group_after_physics(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* thiscall, one float, ret 4, two saved registers; no result */
void objects_glue_frame_group_step(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 8u;
    frame_group_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* thiscall, one argument, ret 4, three saved registers; no result */
void objects_glue_frame_group_update(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 12u;
    frame_group_update(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* 0x000760C0: call slot +0x30 of every object in an array (count at +0x10, data at +0x18; the end
 * is worked out again after each). What the slot does is not known. */
typedef struct { uint8_t unknown_0x00[0x10]; MemberArray objects; } PolledObjects;       /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t poll; } PolledObjectVtable;        /* +0x30: () */
_Static_assert(offsetof(PolledObjectVtable, poll) == 0x30, "PolledObjectVtable layout");

static void polled_objects_poll(const PolledObjects *set)
{
    for (uint32_t at = set->objects.members; member_array_more(&set->objects, at); at += (uint32_t)sizeof(uint32_t)) {
        const uint32_t object = GUEST_U32(at);
        guest_thiscall(GUEST(const PolledObjectVtable, GUEST_U32(object))->poll, object, 0, NULL);
    }
}

/* thiscall, plain ret, two saved registers; no result */
void objects_glue_polled_objects_poll(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    polled_objects_poll(GUEST(const PolledObjects, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x00043C20: note when an object comes into view or goes out of it (the drawn bit of its node
 * against the byte at +0x12D), and tell its present state (97AAB26A). The argument, the frame
 * time, is not used. */
#define MESSAGE_VIEW_CHANGED 0x97AAB26Au
typedef struct { uint32_t name, unknown_0x04, handler, owner_adjust; } AdjustedState;     /* handler: (message, 0) */
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t instance;           /* +0x28  GroupedInstance * */
    uint8_t  unknown_0x2C[0xA8];
    uint32_t state;              /* +0xD4  AdjustedState * */
    uint8_t  unknown_0xD8[0x55];
    uint8_t  was_drawn;          /* +0x12D */
} ViewNotedObject;
_Static_assert(offsetof(ViewNotedObject, state) == 0xD4, "ViewNotedObject layout");
_Static_assert(offsetof(ViewNotedObject, was_drawn) == 0x12D, "ViewNotedObject layout");

static void view_change_note(uint32_t object_va)
{
    ViewNotedObject *object = GUEST(ViewNotedObject, object_va);
    const uint32_t node = GUEST(const GroupedInstance, object->instance)->node;
    const uint8_t drawn = (GUEST(const GroupedNode, node)->flags & GROUPED_NODE_DRAWN) != 0;
    if (drawn == object->was_drawn)
        return;
    const AdjustedState *state = GUEST(const AdjustedState, object->state);
    const uint32_t arguments[2] = { MESSAGE_VIEW_CHANGED, 0 };
    object->was_drawn = drawn;
    guest_thiscall(state->handler, object_va + state->owner_adjust, 2, arguments);
}

/* thiscall, one argument (not read), ret 4; no result */
void objects_glue_view_change_note(void)
{
    view_change_note(g_ecx);
    guest_return(4);
}

/* 0x001095A0: play what an object's class has for an event (slot +0x6C of most classes): false when
 * the class is the empty one or has no such list. The six arguments go on to 0x0010CD40 as they
 * are; the first is the event's id. */
#define EMPTY_CLASS_PLACE_VA  0x002588D0u   /* the address of the class of objects without one */
#define EVENT_EFFECTS_PLAY_VA 0x0010CD40u   /* thiscall (6 arguments) -> bool; not readable yet */
enum { EVENT_ARGUMENTS = 6 };
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t object_class;       /* +0x1C  EventClass * */
    uint8_t  unknown_0x20[0x0C];
    uint32_t effects;            /* +0x2C  what is playing starts here */
} EventObject;
_Static_assert(offsetof(EventObject, object_class) == 0x1C, "EventObject layout");
_Static_assert(offsetof(EventObject, effects) == 0x2C, "EventObject layout");
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t event_effects; } EventClass;       /* +0x38 */

static bool object_event_play(uint32_t object, const uint32_t arguments[EVENT_ARGUMENTS])
{
    const uint32_t object_class = GUEST(const EventObject, object)->object_class;
    if (object_class == GUEST_U32(EMPTY_CLASS_PLACE_VA) || !GUEST(const EventClass, object_class)->event_effects)
        return false;
    return (uint8_t)guest_thiscall(EVENT_EFFECTS_PLAY_VA, object + (uint32_t)offsetof(EventObject, effects),
                                   EVENT_ARGUMENTS, arguments) != 0;
}

/* thiscall, six arguments, ret 24 (popped by the target when it is called: a tail jump); al */
void objects_glue_object_event_play(void)
{
    uint32_t arguments[EVENT_ARGUMENTS];
    for (unsigned i = 0; i < EVENT_ARGUMENTS; i++)
        arguments[i] = guest_arg(i);
    g_eax = object_event_play(g_ecx, arguments) ? 1u : 0u;
    guest_return(24);
}

/* 0x00111520: give an object (its slot +0x08) a value counted from the world's own at +0x2018. What
 * the two stand for is not known. */
typedef struct { uint8_t unknown_0x00[0x2018]; uint32_t base; } BasedWorld;              /* +0x2018 */
typedef struct { uint32_t unknown_0x00, target, offset; } BasedValue;                    /* +0x04, +0x08 */
typedef struct { uint8_t unknown_0x00[8]; uint32_t take; } BasedTargetVtable;            /* +0x08: (value) */

static void based_value_give(const BasedValue *value)
{
    const uint32_t given = GUEST(const BasedWorld, GUEST_U32(GAME_WORLD_PLACE_VA))->base + value->offset;
    guest_thiscall(GUEST(const BasedTargetVtable, GUEST_U32(value->target))->take, value->target, 1, &given);
}

/* thiscall, plain ret, one saved register; no result */
void objects_glue_based_value_give(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    based_value_give(GUEST(const BasedValue, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x00101730: call slot +0x0C of every object on the ring at 0x002585AC. */
#define DEVICE_RING_VA 0x002585ACu
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t tick; } RingObjectVtable;          /* +0x0C: () */

static void ring_objects_tick(void)
{
    for (uint32_t link = GUEST(const GroupLink, DEVICE_RING_VA)->next; link != DEVICE_RING_VA;
         link = GUEST(const GroupLink, link)->next) {
        const uint32_t object = GUEST(const GroupLink, link)->member;
        guest_thiscall(GUEST(const RingObjectVtable, GUEST_U32(object))->tick, object, 0, NULL);
    }
}

/* no arguments, plain ret, one saved register; no result */
void objects_glue_ring_objects_tick(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    ring_objects_tick();
    g_esp = entry;
    guest_return(0);
}

/* 0x001048E0: send the game step (FAEBB4DC, with its seconds): to the world's own listeners unless
 * the world is frozen, and always to the object at +0x304C of the game's world. */
#define MESSAGE_GAME_STEP_SENT 0xFAEBB4DCu
typedef struct {
    uint8_t  unknown_0x0000[0x303C];
    uint8_t  frozen;             /* +0x303C */
    uint8_t  unknown_0x303D[0x0F];
    uint32_t always;             /* +0x304C  an object that hears even when frozen */
    uint8_t  unknown_0x3050[0xC0];
    uint32_t listeners;          /* +0x3110  a message list: this is its vtable */
} SteppedWorld;
_Static_assert(offsetof(SteppedWorld, always) == 0x304C, "SteppedWorld layout");
_Static_assert(offsetof(SteppedWorld, listeners) == 0x3110, "SteppedWorld layout");

static void game_step_send(uint32_t to, uint32_t seconds, uint32_t message_va)
{
    const uint32_t kind = MESSAGE_GAME_STEP_SENT;
    FrameMessage *message = GUEST(FrameMessage, message_va);
    guest_thiscall(MESSAGE_CONSTRUCT_VA, message_va, 1, &kind);
    message->vtable = MESSAGE_CLASS_VA;
    message->seconds = seconds;
    guest_thiscall(GUEST(const GroupMemberVtable, GUEST_U32(to))->message, to, 1, &message_va);
}

static void world_game_step(uint32_t world, uint32_t seconds, uint32_t message_va)
{
    if (!GUEST(const SteppedWorld, world)->frozen)
        game_step_send(world + (uint32_t)offsetof(SteppedWorld, listeners), seconds, message_va);
    game_step_send(GUEST(const SteppedWorld, GUEST_U32(GAME_WORLD_PLACE_VA))->always, seconds, message_va);
}

/* thiscall, one argument, ret 4; no result. The message is the frame, one saved register below. */
void objects_glue_world_game_step(void)
{
    const uint32_t entry = g_esp, seconds = guest_arg(0);
    g_esp = entry - 16u;
    world_game_step(g_ecx, seconds, entry - 12u);
    g_esp = entry;
    guest_return(4);
}

/* ---- a character's clip sequence (+0x230 of a character), and the interface before it (+0x228)
 * through which it asks the character's present behaviour ---- */
typedef struct {
    uint32_t clip;               /* +0x00 */
    float    blend_in;           /* +0x04  seconds */
    float    blend_out;          /* +0x08 */
    float    speed_range[2];     /* +0x0C  the clip's speed is picked at random in it */
} SequenceStep;
_Static_assert(offsetof(SequenceStep, speed_range) == 0x0C, "SequenceStep layout");
typedef struct {
    uint32_t host;               /* +0x00  the interface; its vtable is SequenceHostVtable */
    uint32_t place;              /* +0x04  handed to the animator */
    uint32_t unknown_0x08;
    uint32_t animator;           /* +0x0C  SequenceAnimator * */
    uint32_t name;               /* +0x10  the sequence playing, 0 for none */
    uint8_t  unknown_0x14[0x18];
    uint32_t step;               /* +0x2C  SequenceStep * */
    uint8_t  unknown_0x30[8];
    float    blend_out;          /* +0x38  of the step before, until the next starts */
    uint32_t unknown_0x3C;
    float    duration;           /* +0x40  what the host says: its use is not known */
} ClipSequence;
_Static_assert(offsetof(ClipSequence, name) == 0x10, "ClipSequence layout");
_Static_assert(offsetof(ClipSequence, step) == 0x2C, "ClipSequence layout");
_Static_assert(offsetof(ClipSequence, blend_out) == 0x38, "ClipSequence layout");
_Static_assert(offsetof(ClipSequence, duration) == 0x40, "ClipSequence layout");
typedef struct { uint32_t hear, clip_missing, duration; } SequenceHostVtable;   /* (out, message), (), () -> float */
typedef struct { uint8_t unknown_0x00[8]; uint32_t channel; } SequenceAnimator;          /* +0x08, 0 when idle */
typedef struct { uint8_t unknown_0x00[0x10]; float speed; } SequenceChannel;             /* +0x10 */
#define SEQUENCE_CLIP_START_VA 0x00108EA0u   /* thiscall (clip, place, 0, blend, 0) -> bool */
#define RANDOM_IN_RANGE_VA     0x000D4300u   /* thiscall (float[2]) -> float */
#define GAME_RANDOM_VA         0x00278A58u

static const SequenceHostVtable *sequence_host(const ClipSequence *sequence)
{
    return GUEST(const SequenceHostVtable, GUEST_U32(sequence->host));
}

/* 0x0001AA10: start a step of the sequence: its clip, blended over the longer of its own blend in
 * and the blend out of the step before (which wins over a NaN), then a random speed. `argument` is
 * the argument's place, where the original keeps the blend (kept). */
static void clip_sequence_start_step(ClipSequence *sequence, uint32_t step_va, float *argument)
{
    const SequenceStep *step = GUEST(const SequenceStep, step_va);
    union { float f; uint32_t bits; } blend;
    sequence->step = step_va;
    blend.f = sequence->blend_out < step->blend_in ? step->blend_in : sequence->blend_out;
    *argument = blend.f;
    sequence->blend_out = step->blend_out;
    const uint32_t start[5] = { step->clip, sequence->place, 0, blend.bits, 0 };
    if (!(uint8_t)guest_thiscall(SEQUENCE_CLIP_START_VA, sequence->animator, 5, start))
        guest_thiscall(sequence_host(sequence)->clip_missing, sequence->host, 0, NULL);
    guest_thiscall(sequence_host(sequence)->duration, sequence->host, 0, NULL);
    sequence->duration = (float)guest_pop_st0();

    const uint32_t range = step_va + (uint32_t)offsetof(SequenceStep, speed_range);
    guest_thiscall(RANDOM_IN_RANGE_VA, GAME_RANDOM_VA, 1, &range);
    const float speed = (float)guest_pop_st0();
    const uint32_t channel = GUEST(const SequenceAnimator, sequence->animator)->channel;
    if (channel)
        GUEST(SequenceChannel, channel)->speed = speed;
}

/* thiscall, one argument, ret 4, two saved registers; no result */
void objects_glue_clip_sequence_start_step(void)
{
    const uint32_t entry = g_esp, step = guest_arg(0);
    g_esp = entry - 8u;
    clip_sequence_start_step(GUEST(ClipSequence, g_ecx), step, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x0001A880: forget which sequence plays and hand a message to the host, with a place for its
 * answer that nothing reads. */
static void clip_sequence_message(ClipSequence *sequence, uint32_t message, uint32_t answer)
{
    const uint32_t arguments[2] = { answer, message };
    sequence->name = 0;
    GUEST_U32(answer) = 0;
    guest_thiscall(sequence_host(sequence)->hear, sequence->host, 2, arguments);
}

/* thiscall, one argument, ret 4, the answer's place the only local; no result */
void objects_glue_clip_sequence_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 4u;
    clip_sequence_message(GUEST(ClipSequence, g_ecx), message, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x00018AC0: the host's side of that, in a character: its present behaviour hears the message. */
#define CHARACTER_BEHAVIOUR_VA 0x000112E0u   /* thiscall () -> the behaviour */
typedef struct {
    uint8_t  unknown_0x00[0x228];
    uint32_t sequence_host;      /* +0x228 */
    uint32_t unknown_0x22C;
    uint32_t sequence;           /* +0x230  the ClipSequence starts here */
} SequencedCharacter;
_Static_assert(offsetof(SequencedCharacter, sequence_host) == 0x228, "SequencedCharacter layout");
_Static_assert(offsetof(SequencedCharacter, sequence) == 0x230, "SequencedCharacter layout");

static void sequence_host_hear(uint32_t host, const uint32_t arguments[2])
{
    const uint32_t character = host - (uint32_t)offsetof(SequencedCharacter, sequence_host);
    const uint32_t behaviour = guest_thiscall(CHARACTER_BEHAVIOUR_VA, character, 0, NULL);
    guest_thiscall(GUEST_U32(GUEST_U32(behaviour)), behaviour, 2, arguments);
}

/* thiscall, two arguments, popped by the target of the original's tail jump (every behaviour's
 * first method pops two): ret 8; no result */
void objects_glue_sequence_host_hear(void)
{
    const uint32_t arguments[2] = { guest_arg(0), guest_arg(1) };
    sequence_host_hear(g_ecx, arguments);
    guest_return(8);
}

/* 0x00018A40: play a clip sequence on a character, by name (0x0001ACF0). */
#define CLIP_SEQUENCE_PLAY_VA 0x0001ACF0u   /* thiscall (name) -> bool; not readable yet */

static bool character_play_sequence(uint32_t character, uint32_t name)
{
    return (uint8_t)guest_thiscall(CLIP_SEQUENCE_PLAY_VA, character + (uint32_t)offsetof(SequencedCharacter, sequence),
                                   1, &name) != 0;
}

/* thiscall, one argument, popped by the target of the original's tail jump: ret 4; al */
void objects_glue_character_play_sequence(void)
{
    g_eax = character_play_sequence(g_ecx, guest_arg(0)) ? 1u : 0u;
    guest_return(4);
}

/* 0x0001BFE0: a behaviour made of numbered parts goes on to part 1 when its time is up, and also
 * while its actor's description has bit 0x10 set. Both can ask for it. */
#define BEHAVIOUR_PART_ASK_VA 0x0003A390u   /* thiscall on the parts: (number) */
enum { TIMED_LAST_PART = 1, DESCRIPTION_ENDS_IT = 0x10 };
typedef struct {
    uint32_t vtable;             /* +0x00  TimedBehaviourVtable * */
    uint32_t actor;              /* +0x04 */
    uint8_t  unknown_0x08[0x40];
    struct {
        uint8_t  unknown_0x00[0x0C];
        uint32_t wanted;         /* +0x54 */
        uint8_t  is_asked;       /* +0x58 */
        uint8_t  unknown_0x11[7];
    } parts;                     /* +0x48 */
    float    time_left;          /* +0x60  seconds */
} TimedBehaviour;
_Static_assert(offsetof(TimedBehaviour, parts.wanted) == 0x54, "TimedBehaviour layout");
_Static_assert(offsetof(TimedBehaviour, parts.is_asked) == 0x58, "TimedBehaviour layout");
_Static_assert(offsetof(TimedBehaviour, time_left) == 0x60, "TimedBehaviour layout");
typedef struct { uint8_t unknown_0x00[0x34]; uint32_t description; } TimedBehaviourVtable;   /* +0x34: () */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t flags; } TimedDescription;             /* +0x14 */

static void timed_behaviour_step(uint32_t behaviour_va, float dt)
{
    TimedBehaviour *behaviour = GUEST(TimedBehaviour, behaviour_va);
    const uint32_t parts = behaviour_va + (uint32_t)offsetof(TimedBehaviour, parts), last = TIMED_LAST_PART;
    behaviour->time_left = (float)x87_sub(behaviour->time_left, dt);
    if (behaviour->time_left < 0.0f)
        guest_thiscall(BEHAVIOUR_PART_ASK_VA, parts, 1, &last);
    const uint32_t description = guest_thiscall(GUEST(const TimedBehaviourVtable, behaviour->vtable)->description,
                                                behaviour_va, 0, NULL);
    if (GUEST(const TimedDescription, description)->flags & DESCRIPTION_ENDS_IT)
        guest_thiscall(BEHAVIOUR_PART_ASK_VA, parts, 1, &last);
}

/* thiscall, one float, ret 4, one saved register; no result */
void objects_glue_timed_behaviour_step(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 4u;
    timed_behaviour_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* the time, and the request; the description is only asked for */
int objects_writes_timed_behaviour_step(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(TimedBehaviour, time_left), sizeof(float));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(TimedBehaviour, parts.wanted), sizeof(uint32_t));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(TimedBehaviour, parts.is_asked), sizeof(uint8_t));
}

/* 0x00113CB0: is something that object_event_play started still going on? It depends on what kind
 * of thing it was: a sound, until its voice has ended; a clip, while it is the one on its channel;
 * an object, while there is one; a particle emitter of the object, or a light, while its place
 * in its table is not marked ended or empty; and one more kind, by a bit of its own. Any other
 * kind always is. The names of the kinds are read off the tests, not known. */
#define VOICE_ENDED_VA      0x001046E0u   /* thiscall on a handle -> bool: handle_top_flag_set */
#define CLIP_ON_CHANNEL_VA  0x00052ED0u   /* thiscall on the object: (channel) -> the clip's name */
#define EVENT_LIGHTS_VA     0x002867A4u   /* the address of what holds the lights' table */
enum { STARTED_SOUND = 1, STARTED_CLIP, STARTED_OBJECT, STARTED_EMITTER, STARTED_LIGHT, STARTED_OTHER };
enum { STARTED_KIND_BITS = 0x0F, STARTED_CHANNEL_SHIFT = 10, STARTED_CHANNEL_BITS = 3 };
enum { EMITTER_ENDED = 1, OTHER_ENDED = 4 };
typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t bits;               /* +0x44  the kind, and a clip's channel */
    uint32_t clip;               /* +0x48 */
    uint8_t  unknown_0x4C[8];
    uint32_t voice;              /* +0x54  a handle */
    uint32_t unknown_0x58;
    uint32_t object;             /* +0x5C */
    uint32_t unknown_0x60;
    int16_t  emitter;            /* +0x64  negative for none */
    int16_t  light;              /* +0x66  the same */
    uint32_t other;              /* +0x68  StartedOther * */
} StartedEffect;
_Static_assert(offsetof(StartedEffect, voice) == 0x54, "StartedEffect layout");
_Static_assert(offsetof(StartedEffect, emitter) == 0x64, "StartedEffect layout");
_Static_assert(offsetof(StartedEffect, other) == 0x68, "StartedEffect layout");
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t flags; uint32_t unknown_0x2C; } EmitterEntry;
_Static_assert(sizeof(EmitterEntry) == 0x30, "EmitterEntry size");
typedef struct { uint8_t unknown_0x00[8]; uint32_t entries; } EmitterTable;              /* +0x08  EmitterEntry[] */
typedef struct { uint8_t unknown_0x00[0x98]; uint32_t emitters; } EmitterOwner;          /* +0x98  EmitterTable *, may be 0 */
_Static_assert(offsetof(EmitterOwner, emitters) == 0x98, "EmitterOwner layout");
typedef struct { uint32_t unknown_0x00, in_use; uint8_t unknown_0x08[0x14]; } LightEntry;
_Static_assert(sizeof(LightEntry) == 0x1C, "LightEntry size");
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t entries; } LightTable;             /* +0x0C  LightEntry[] */
typedef struct { uint32_t unknown_0x00, flags; } StartedOther;                           /* +0x04 */

static bool started_emitter_runs(int16_t number, uint32_t owner)
{
    const uint32_t table = number >= 0 ? GUEST(const EmitterOwner, owner)->emitters : 0;
    return table && !(GUEST(const EmitterEntry, GUEST(const EmitterTable, table)->entries)[number].flags & EMITTER_ENDED);
}

static bool started_light_is_on(int16_t number)
{
    if (number < 0)
        return false;
    const LightTable *table = GUEST(const LightTable, GUEST_U32(EVENT_LIGHTS_VA));
    return GUEST(const LightEntry, table->entries)[number].in_use != 0;
}

static bool started_effect_goes_on(uint32_t effect_va, uint32_t owner)
{
    const StartedEffect *effect = GUEST(const StartedEffect, effect_va);
    const uint32_t channel = effect->bits >> STARTED_CHANNEL_SHIFT & STARTED_CHANNEL_BITS;
    switch (effect->bits & STARTED_KIND_BITS) {
    case STARTED_SOUND:
        return !(uint8_t)guest_thiscall(VOICE_ENDED_VA, effect_va + (uint32_t)offsetof(StartedEffect, voice), 0, NULL);
    case STARTED_CLIP:
        return guest_thiscall(CLIP_ON_CHANNEL_VA, owner, 1, &channel) == effect->clip;
    case STARTED_OBJECT:
        return effect->object != 0;
    case STARTED_EMITTER:
        return started_emitter_runs(effect->emitter, owner);
    case STARTED_LIGHT:
        return started_light_is_on(effect->light);
    case STARTED_OTHER:
        return effect->other && !(GUEST(const StartedOther, effect->other)->flags & OTHER_ENDED);
    default:
        return true;
    }
}

/* thiscall, one argument, ret 4, one saved register; al */
void objects_glue_started_effect_goes_on(void)
{
    const uint32_t entry = g_esp, owner = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = started_effect_goes_on(g_ecx, owner) ? 1u : 0u;
    g_esp = entry;
    guest_return(4);
}

/* Asking the voice brings its flags up to date with those of what it belongs to (the word at
 * +0xAC, as small_writes_handle_ac_4 has it); the other kinds only read. */
typedef struct { uint8_t unknown_0x00[0xAC]; uint32_t flags; } StartedVoice;
int objects_writes_started_effect_goes_on(GuestRange *out, int max)
{
    const StartedEffect *effect = GUEST(const StartedEffect, g_ecx);
    if ((effect->bits & STARTED_KIND_BITS) != STARTED_SOUND || !effect->voice)
        return 0;
    return add_write_range(out, max, 0, effect->voice + (uint32_t)offsetof(StartedVoice, flags), sizeof(uint32_t));
}

/* 0x00113E00: the name of a mode, for a message. What the modes are of is not said. */
#define MODE_NAME_SILENT_VA     0x0023625Cu   /* "Silent" */
#define MODE_NAME_DEFAULT_VA    0x00229B74u   /* "Default" */
#define MODE_NAME_STEALTH_VA    0x00236254u   /* "Stealth" */
#define MODE_NAME_ENGAGED_VA    0x0023624Cu   /* "Engaged" */
#define MODE_NAME_OVERRIDDEN_VA 0x00236240u   /* "Overridden" */
#define MODE_NAME_UNKNOWN_VA    0x00236238u   /* "Unknown" */

static uint32_t mode_name(uint32_t mode)
{
    static const uint32_t names[] = { MODE_NAME_SILENT_VA, MODE_NAME_DEFAULT_VA, MODE_NAME_STEALTH_VA,
                                      MODE_NAME_ENGAGED_VA, MODE_NAME_OVERRIDDEN_VA };
    return mode < sizeof names / sizeof names[0] ? names[mode] : MODE_NAME_UNKNOWN_VA;
}

void objects_glue_mode_name(void)   /* one argument, ret 4; the string's address */
{
    g_eax = mode_name(guest_arg(0));
    guest_return(4);
}
