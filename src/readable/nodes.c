/*
 * Reference-counted node classes.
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
#include "types/memory.h"
#include "types/vertex.h"
#include "types/ids.h"
#include "types/geometry.h"
#include "types/timing.h"
#include "types/node_classes.h"


/* A transform node: the reference-counted node base, a rotation and a
 * translation. */
#define TRANSFORM_NODE_VTABLE 0x0023A35Cu

typedef struct {
    NodeBase base;
    float    rotation[3][4];     /* +0x10  rows 16 bytes apart */
    float    translation[4];     /* +0x40 */
} TransformNode;
_Static_assert(offsetof(TransformNode, rotation) == 0x10, "TransformNode layout");
_Static_assert(offsetof(TransformNode, translation) == 0x40, "TransformNode layout");

/* 0x00165160: a new node starts with one reference (its creator's), an
 * identity rotation and no translation, and holds a reference on its
 * parent. */
static void transform_node_init(TransformNode *node, uint32_t parent)
{
    node->base.parent = parent;
    node->base.ref_count = 1;
    node->base.field_0x08 = 0;
    node->base.vtable = TRANSFORM_NODE_VTABLE;
    memset(node->rotation, 0, sizeof node->rotation);
    node->rotation[0][0] = 1.0f;
    node->rotation[1][1] = 1.0f;
    node->rotation[2][2] = 1.0f;
    memset(node->translation, 0, sizeof node->translation);
    GUEST(NodeBase, node->base.parent)->ref_count++;
}

void nodes_glue_construct_23a35c(void)
{
    uint32_t self = g_ecx;
    transform_node_init(GUEST(TransformNode, self), guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int nodes_writes_construct_23a35c(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 0x50);
    return add_write_range(out, max, n, guest_arg(0) + 6u, 2);
}

/* 0x00164B50: constructor of the node class with the vtable at 0x0023A2D8:
 * one reference, four scales of 1.0, a rate of 0.05, the argument, and an
 * embedded block at +0x34 that +0x28 points at. */
#define VTABLE_23A2D8 0x0023A2D8u

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t field_0x1C, field_0x20, field_0x24, field_0x28;   /* +0x1C .. +0x28 */
    uint32_t field_0x2C;         /* +0x2C  1 */
} Embedded23A2D8;
typedef struct {
    NodeBase       base;
    float          scale[4];     /* +0x10 */
    float          rate;         /* +0x20  0.05 */
    uint32_t       argument;     /* +0x24 */
    uint32_t       block;        /* +0x28  -> embedded */
    uint32_t       field_0x2C;   /* +0x2C */
    uint32_t       field_0x30;   /* +0x30  0x80000001 */
    Embedded23A2D8 embedded;     /* +0x34 */
} Node23A2D8;
_Static_assert(offsetof(Node23A2D8, rate) == 0x20, "Node23A2D8 layout");
_Static_assert(offsetof(Node23A2D8, embedded) == 0x34, "Node23A2D8 layout");
_Static_assert(sizeof(Node23A2D8) == 0x64, "Node23A2D8 size");

static void construct_23a2d8(Node23A2D8 *d, uint32_t d_va, uint32_t argument)
{
    d->base.ref_count = 1;
    d->base.field_0x08 = 0;
    d->base.vtable = VTABLE_23A2D8;
    d->block = d_va + (uint32_t)offsetof(Node23A2D8, embedded);
    d->field_0x2C = 0;
    d->field_0x30 = 0x80000001u;
    d->embedded.field_0x20 = 0;
    d->embedded.field_0x28 = 0;
    d->embedded.field_0x2C = 1;
    d->embedded.field_0x24 = 0;
    d->embedded.field_0x1C = 0;
    for (int i = 0; i < 4; i++)
        d->scale[i] = 1.0f;
    d->rate = 0.05f;
    d->argument = argument;
}

void nodes_glue_construct_23a2d8(void)
{
    uint32_t d = g_ecx, a = guest_arg(0);
    construct_23a2d8(GUEST(Node23A2D8, d), d, a);
    g_eax = d;
    g_edx = 0;                           /* residue */
    g_ecx = a;
    guest_return(4);
}

int nodes_writes_ecx_64(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x64); }
/* 0x000B9350: constructor of the node class with the vtable at 0x0023109C:
 * eight values from the arguments (the first two land on NodeBase's
 * field_0x08 and parent), one reference. */
#define VTABLE_23109C 0x0023109Cu

typedef struct {
    uint32_t vtable;
    uint16_t unknown_0x04;
    uint16_t ref_count;          /* +0x06  as NodeBase */
    uint32_t value[8];           /* +0x08  value[1] is NodeBase.parent */
} Node23109C;
_Static_assert(offsetof(Node23109C, ref_count) == offsetof(NodeBase, ref_count), "Node23109C layout");
_Static_assert(offsetof(Node23109C, value[1]) == offsetof(NodeBase, parent), "Node23109C layout");

static void construct_23109c(Node23109C *d, const uint32_t *values)
{
    for (int i = 0; i < 8; i++)
        d->value[i] = values[i];
    d->ref_count = 1;
    d->vtable = VTABLE_23109C;
}

void nodes_glue_construct_23109c(void)
{
    uint32_t values[8];
    for (uint32_t i = 0; i < 8; i++)
        values[i] = guest_arg(i);
    construct_23109c(GUEST(Node23109C, g_ecx), values);
    g_eax = g_ecx;
    g_ecx = values[6];                   /* residue */
    g_edx = values[7];
    guest_return(32);
}

int leaves_writes_ecx_28b(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x28); }


typedef struct {
    NodeBase     base;
    int32_t      index;          /* +0x10  -1 */
    uint32_t     zero_14[4];     /* +0x14 .. +0x20 */
    uint32_t     field_0x24;     /* +0x24 */
    uint32_t     field_0x28;     /* +0x28 */
    uint32_t     self;           /* +0x2C  the node's own address */
    MarkedTriple first;          /* +0x30 */
} IndexedNode;
_Static_assert(offsetof(IndexedNode, index) == 0x10, "IndexedNode layout");
_Static_assert(offsetof(IndexedNode, self) == 0x2C, "IndexedNode layout");
_Static_assert(sizeof(IndexedNode) == 0x3C, "IndexedNode size");

/* 0x000C0660: constructor of the 0x00231B10 class from a descriptor: one
 * reference, the head above with 2 and the descriptor's first word, two
 * more marked triples, the descriptor's 32-byte block, and a fourth
 * triple. */
#define VTABLE_231B10 0x00231B10u

typedef struct {
    IndexedNode  head;
    MarkedTriple more[2];        /* +0x3C */
    uint8_t      unknown_0x54[0x0C];
    uint32_t     block[8];       /* +0x60 */
    MarkedTriple last;           /* +0x80 */
} Node231B10;
typedef struct { uint32_t first; uint32_t unknown_0x04[7]; uint32_t block[8]; } Descriptor231B10;   /* +0x20 */
_Static_assert(offsetof(Node231B10, block) == 0x60, "Node231B10 layout");
_Static_assert(offsetof(Node231B10, last) == 0x80, "Node231B10 layout");
_Static_assert(offsetof(Descriptor231B10, block) == 0x20, "Descriptor231B10 layout");

static void construct_231b10(Node231B10 *d, uint32_t d_va, const Descriptor231B10 *s)
{
    d->head.base.ref_count = 1;
    memset(&d->head.base.field_0x08, 0,
           offsetof(Node231B10, unknown_0x54) - offsetof(Node231B10, head.base.field_0x08));
    d->head.index = -1;
    d->head.field_0x24 = 2;
    d->head.first.lowest = INT32_MIN;
    d->more[0].lowest = INT32_MIN;
    d->more[1].lowest = INT32_MIN;
    d->head.self = d_va;
    d->head.base.vtable = VTABLE_231B10;
    d->last.field_0x00 = 0;
    d->last.field_0x04 = 0;
    d->last.lowest = INT32_MIN;
    memcpy(d->block, s->block, sizeof d->block);
    d->head.field_0x28 = s->first;
}

void nodes_glue_construct_231b10(void)
{
    uint32_t d = g_ecx;
    const Descriptor231B10 *s = GUEST(Descriptor231B10, guest_arg(0));
    construct_231b10(GUEST(Node231B10, d), d, s);
    g_edx = 0x80000000u;                 /* residue */
    g_eax = d;
    guest_return(4);
}

int nodes_writes_ecx_8c(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x8C); }

/* 0x000C05D0: constructor of the 0x002315F0 class: one reference, a parent
 * (whose count goes up when there is one), and the head above with the
 * argument. */
#define VTABLE_2315F0 0x002315F0u

static void construct_2315f0(IndexedNode *d, uint32_t d_va, uint32_t parent, uint32_t arg)
{
    d->base.ref_count = 1;
    d->base.vtable = VTABLE_2315F0;
    memset(&d->base.field_0x08, 0, offsetof(IndexedNode, first.lowest) - offsetof(IndexedNode, base.field_0x08));
    d->base.parent = parent;
    d->index = -1;
    d->field_0x24 = arg;
    d->first.lowest = INT32_MIN;
    d->self = d_va;
    if (parent)
        GUEST(NodeBase, parent)->ref_count++;
}

void nodes_glue_construct_2315f0(void)
{
    uint32_t d = g_ecx, parent = guest_arg(0);
    construct_2315f0(GUEST(IndexedNode, d), d, parent, guest_arg(1));
    g_eax = d;
    guest_return(8);
}

int nodes_writes_construct_2315f0(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 0x3C);
    if (guest_arg(0))
        n = add_write_range(out, max, n, guest_arg(0) + 6u, 2);
    return n;
}



/* 0x00188840: constructor of a named node (vtable 0x0023E03C, base
 * 0x0023DFE4): one reference, kind 2, a reference on the shared name, the
 * live-object counter at 0x00270ABC raised and the class record after it
 * (0x00270AC0) stored, a parent (its count up when there is one), and a
 * marked triple. */
#define VTABLE_23DFE4      0x0023DFE4u
#define VTABLE_23E03C      0x0023E03Cu
#define NAMED_NODE_LIVE_VA 0x00270ABCu
#define NAMED_NODE_CLASS   0x00270AC0u

typedef struct {
    uint32_t     vtable;
    uint16_t     unknown_0x04;
    uint16_t     ref_count;      /* +0x06  as NodeBase */
    uint32_t     kind;           /* +0x08  2 */
    uint32_t     name;           /* +0x0C  shared string data */
    uint32_t     class_record;   /* +0x10 */
    uint32_t     parent;         /* +0x14  NodeBase *, may be 0 */
    MarkedTriple triple;         /* +0x18 */
} NamedNode;
_Static_assert(offsetof(NamedNode, ref_count) == offsetof(NodeBase, ref_count), "NamedNode layout");
_Static_assert(offsetof(NamedNode, triple) == 0x18, "NamedNode layout");

static void construct_23e03c(NamedNode *d, uint32_t name, uint32_t parent)
{
    d->vtable = VTABLE_23DFE4;
    d->ref_count = 1;
    d->kind = 2;
    shared_string_header(name)->refs++;
    d->name = name;
    d->vtable = VTABLE_23E03C;
    GUEST_U32(NAMED_NODE_LIVE_VA)++;
    d->class_record = NAMED_NODE_CLASS;
    d->parent = parent;
    d->triple.field_0x00 = 0;
    d->triple.field_0x04 = 0;
    d->triple.lowest = INT32_MIN;
    if (parent)
        GUEST(NodeBase, parent)->ref_count++;
}

void nodes_glue_construct_23e03c(void)
{
    uint32_t parent = guest_arg(1);
    construct_23e03c(GUEST(NamedNode, g_ecx), GUEST_U32(guest_arg(0)), parent);
    g_eax = g_ecx;
    guest_return(8);
}

int nodes_writes_construct_23e03c(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 0x24);
    n = add_write_range(out, max, n, GUEST_U32(guest_arg(0)) - 4u, 4);
    n = add_write_range(out, max, n, NAMED_NODE_LIVE_VA, 4);
    if (guest_arg(1))
        n = add_write_range(out, max, n, guest_arg(1) + 6u, 2);
    return n;
}

/* 0x000C6AE0: constructor of the node class with the vtable at 0x002320D8:
 * one reference and a value in NodeBase's field_0x08. */
#define VTABLE_2320D8 0x002320D8u

static void construct_2320d8(NodeBase *d, uint32_t value)
{
    d->ref_count = 1;
    d->vtable = VTABLE_2320D8;
    d->field_0x08 = value;
}

void nodes_glue_construct_2320d8(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);                /* residue */
    construct_2320d8(GUEST(NodeBase, d), g_ecx);
    g_eax = d;
    guest_return(4);
}

/* 0x00181050: constructor of the class with the vtable at 0x0023D758: it
 * holds a reference on a node. */
#define VTABLE_23D758 0x0023D758u

typedef struct { uint32_t vtable; uint32_t unknown_0x04; uint32_t node; } Class23D758;   /* +0x08: NodeBase * */

static void construct_23d758(Class23D758 *d, uint32_t node)
{
    d->vtable = VTABLE_23D758;
    d->node = node;
    GUEST(NodeBase, node)->ref_count++;
}

void nodes_glue_construct_23d758(void)
{
    uint32_t node = guest_arg(0);
    construct_23d758(GUEST(Class23D758, g_ecx), node);
    g_eax = g_ecx;
    guest_return(4);
}

int nodes_writes_construct_23d758(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 12);
    return add_write_range(out, max, n, guest_arg(0) + 6u, 2);
}

/* The vtable every node class stores first, before its own (the node
 * base). */
#define NODE_BASE_VTABLE 0x00230CB4u

/* 0x000B73D0: constructor of the node class with the vtable at 0x00230E90
 * (via 0x00230E50) from a descriptor: two values, three extents, and the
 * smallest extent -- the smaller of a pair by an x87 compare (the second
 * when unordered), stored through the x87 at each step. */
#define VTABLE_230E50 0x00230E50u
#define VTABLE_230E90 0x00230E90u

typedef struct {
    uint32_t vtable;
    uint16_t unknown_0x04;
    uint16_t ref_count;          /* +0x06  as NodeBase */
    uint32_t a, b;               /* +0x08, +0x0C */
    float    extent[3];          /* +0x10 */
    float    smallest;           /* +0x1C */
} ExtentNode;
typedef struct { uint32_t a, b; uint32_t unknown_0x08[2]; uint32_t extent[4]; } ExtentDesc;   /* +0x10 */
_Static_assert(offsetof(ExtentNode, smallest) == 0x1C, "ExtentNode layout");
_Static_assert(offsetof(ExtentDesc, extent) == 0x10, "ExtentDesc layout");

static void construct_230e90(ExtentNode *d, const ExtentDesc *s)
{
    float m;
    d->vtable = NODE_BASE_VTABLE;
    d->ref_count = 1;
    d->vtable = VTABLE_230E50;
    d->a = s->a;
    d->b = s->b;
    d->vtable = VTABLE_230E90;
    memcpy(d->extent, s->extent, 16);
    m = ((x87_compare(d->extent[0], d->extent[1]) & (X87_C0 | X87_C2)) == X87_C0) ? d->extent[0] : d->extent[1];
    d->smallest = x87_float_copy(m);
    if (!(x87_compare(m, d->extent[2]) & (X87_C0 | X87_C3)))
        m = d->extent[2];
    d->smallest = x87_float_copy(m);
}

void nodes_glue_construct_230e90(void)
{
    construct_230e90(GUEST(ExtentNode, g_ecx), GUEST(const ExtentDesc, guest_arg(0)));
    g_eax = g_ecx;
    guest_return(4);
}

int nodes_writes_ecx_20b(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x20); }

/* 0x000B7370: the same node class built from a bare 16-byte extent vector and
 * one value (kept in the second word; the first word is 0). The node's
 * smallest extent is worked out as above. The vector's fourth float is copied
 * and at once overwritten by the smallest. */
static float smallest_of_three(const float extent[3])
{
    float m = ((x87_compare(extent[0], extent[1]) & (X87_C0 | X87_C2)) == X87_C0) ? extent[0] : extent[1];
    if (!(x87_compare(m, extent[2]) & (X87_C0 | X87_C3)))
        m = extent[2];
    return x87_float_copy(m);
}

static void construct_extent_node(ExtentNode *d, const float extent[3], uint32_t value)
{
    d->ref_count = 1;
    d->a = 0;
    d->b = value;
    d->vtable = VTABLE_230E90;
    memcpy(d->extent, extent, sizeof d->extent);
    d->smallest = smallest_of_three(d->extent);
}

void nodes_glue_construct_extent_node(void)
{
    construct_extent_node(GUEST(ExtentNode, g_ecx), GUEST(const float, guest_arg(0)), guest_arg(1));
    g_eax = g_ecx;
    guest_return(8);
}

/* 0x000C6480: construct_2320d8 (batch 29) with the vtable 0x002320C8. */
#define VTABLE_2320C8 0x002320C8u

static void construct_2320c8(NodeBase *d, uint32_t value)
{
    d->ref_count = 1;
    d->vtable = VTABLE_2320C8;
    d->field_0x08 = value;
}

void nodes_glue_construct_2320c8(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);                /* residue */
    construct_2320c8(GUEST(NodeBase, d), g_ecx);
    g_eax = d;
    guest_return(4);
}

/* 0x00165540: copy-construct a transform node (batch 18) from a
 * description: base vtable, one reference, the description's first word,
 * its rotation and translation, and its parent -- whose count goes up. */
typedef struct {
    uint32_t field_0x08;         /* +0x00  becomes the node's field_0x08 */
    uint32_t parent;             /* +0x04 */
    uint32_t unknown_0x08[2];
    float    rotation[3][4];     /* +0x10 */
    float    translation[4];     /* +0x40 */
} TransformNodeDesc;
_Static_assert(offsetof(TransformNodeDesc, rotation) == 0x10, "TransformNodeDesc layout");

static void copy_construct_23a35c(TransformNode *d, const TransformNodeDesc *s)
{
    d->base.vtable = NODE_BASE_VTABLE;
    d->base.ref_count = 1;
    d->base.field_0x08 = s->field_0x08;
    d->base.vtable = TRANSFORM_NODE_VTABLE;
    memcpy(d->rotation, s->rotation, sizeof d->rotation);
    memcpy(d->translation, s->translation, sizeof d->translation);
    d->base.parent = s->parent;
    GUEST(NodeBase, d->base.parent)->ref_count++;
}

void nodes_glue_copy_construct_23a35c(void)
{
    copy_construct_23a35c(GUEST(TransformNode, g_ecx), GUEST(const TransformNodeDesc, guest_arg(0)));
    g_edx = GUEST(const TransformNodeDesc, guest_arg(0))->field_0x08;   /* residue */
    g_eax = g_ecx;
    guest_return(4);
}

int nodes_writes_copy_construct_23a35c(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 0x50);
    return add_write_range(out, max, n, GUEST_U32(guest_arg(0) + 4u) + 6u, 2);
}

/* 0x00163BA0: constructor of the node class with the vtable at 0x0023A1F8
 * from a description {id, vectors, count}: base vtable, one reference, the
 * id, and the vectors (the count re-read from the node each step). */
#define VTABLE_23A1F8 0x0023A1F8u

typedef struct {
    uint32_t vtable;
    uint16_t unknown_0x04;
    uint16_t ref_count;          /* +0x06  as NodeBase */
    uint32_t id;                 /* +0x08 */
    int32_t  count;              /* +0x0C */
    uint32_t vector[][4];        /* +0x10 */
} VectorNode;
typedef struct { uint32_t id; uint32_t vectors; int32_t count; } VectorNodeDesc;   /* vectors: uint32_t[][4] */
_Static_assert(offsetof(VectorNode, vector) == 0x10, "VectorNode layout");

static void construct_23a1f8(VectorNode *d, const VectorNodeDesc *s)
{
    const uint32_t (*v)[4] = (const uint32_t (*)[4])GUEST(const uint32_t, s->vectors);
    d->vtable = NODE_BASE_VTABLE;
    d->ref_count = 1;
    d->id = s->id;
    d->vtable = VTABLE_23A1F8;
    d->count = s->count;
    for (int32_t i = 0; i < d->count; i++)
        memcpy(d->vector[i], v[i], 16);
}

void nodes_glue_construct_23a1f8(void)
{
    uint32_t d = g_ecx;
    const VectorNodeDesc *s = GUEST(VectorNodeDesc, guest_arg(0));
    construct_23a1f8(GUEST(VectorNode, d), s);
    g_ecx = (uint32_t)s->count;          /* residue: the loop's end state */
    if (s->count > 0) {
        g_ecx = (uint32_t)s->count * 16u;
        g_edx = d + (uint32_t)offsetof(VectorNode, vector) + g_ecx;
    }
    g_eax = d;
    guest_return(4);
}

int nodes_writes_construct_23a1f8(GuestRange *out, int max)
{
    int32_t n = (int32_t)GUEST_U32(guest_arg(0) + 8u);
    if (n > 200)
        return -1;
    return add_write_range(out, max, 0, g_ecx, 0x10u + (n > 0 ? (uint32_t)n * 16u : 0u));
}

/* 0x000C0BE0: default constructor of the node class with the vtable at
 * 0x00231B98: one reference. */
#define VTABLE_231B98 0x00231B98u

static void construct_231b98(NodeBase *d)
{
    d->ref_count = 1;
    d->vtable = VTABLE_231B98;
}

void nodes_glue_construct_231b98(void) { construct_231b98(GUEST(NodeBase, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* 0x00136170: constructor of the node class with the vtable at 0x00238094
 * and four interfaces (base vtables stored first, then the class's own),
 * from an owner: a copy of the owner's three settings, the third's low
 * byte as a flag, and the owner. */
#define VTABLE_238094 0x00238094u

typedef struct { uint8_t unknown_0x000[0x210]; uint32_t setting[3]; } Owner210;   /* +0x210 */
typedef struct {
    uint32_t vtable;
    uint16_t unknown_0x04;
    uint16_t ref_count;          /* +0x06  as NodeBase */
    uint32_t interface[4];       /* +0x08 */
    uint32_t owner;              /* +0x18  Owner210 * */
    uint32_t setting[3];         /* +0x1C */
    uint8_t  flag;               /* +0x28 */
} Class238094;
_Static_assert(offsetof(Owner210, setting) == 0x210, "Owner210 layout");
_Static_assert(offsetof(Class238094, flag) == 0x28, "Class238094 layout");

static void construct_238094(Class238094 *d, uint32_t owner)
{
    static const uint32_t base[4] = { 0x002297B8u, 0x00231620u, 0x00231628u, 0x002297B8u };
    static const uint32_t own[4]  = { 0x00238090u, 0x00238088u, 0x00238080u, 0x0023807Cu };
    const Owner210 *o = GUEST(const Owner210, owner);
    d->ref_count = 1;
    memcpy(d->interface, base, sizeof d->interface);
    d->vtable = VTABLE_238094;
    memcpy(d->interface, own, sizeof d->interface);
    memcpy(d->setting, o->setting, sizeof d->setting);
    d->flag = (uint8_t)o->setting[2];
    d->owner = owner;
}

void nodes_glue_construct_238094(void)
{
    uint32_t o = guest_arg(0);
    construct_238094(GUEST(Class238094, g_ecx), o);
    g_edx = GUEST(const Owner210, o)->setting[2];     /* residue */
    g_eax = g_ecx;
    g_ecx = o;
    guest_return(4);
}

int nodes_writes_ecx_29(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x29); }
