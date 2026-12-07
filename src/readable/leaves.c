/*
 * Leaf routines: no calls, no jumps out, a few dozen instructions at most.
 * Accessors, flag tests, small record and array helpers, short vector math,
 * grouped in batches in the order they were done. A routine moves to a topic
 * file once its topic is known well enough to have one.
 */
#include "readable.h"
#include "types/globals.h"
#include "types/nodes.h"
#include "types/objects.h"
#include <float.h>
#include <stdbool.h>
#include <string.h>

/* Declare [va, va + len) in ranges of at most 512 bytes. Returns the new
 * count, or -1 when that would take more than `max` ranges. */
static int leaves_add_range(GuestRange *out, int max, int n, uint32_t va, uint32_t len)
{
    while (len) {
        uint32_t part = len > 512 ? 512 : len;
        if (n < 0 || n >= max)
            return -1;
        out[n].va = va;
        out[n].len = part;
        n++;
        va += part;
        len -= part;
    }
    return n;
}

/* ------------------------------------------------------------ batch 1 */

/* 0x000D78C0: set the 3x3 rotation part of a 3x4 matrix (rows of four
 * floats, 16 bytes apart) to the identity. The 1.0 is the float constant at
 * 0x00225C28, copied as it is; the fourth column is left alone. eax is
 * untouched. */
#define CONST_ONE_VA 0x00225C28u

typedef struct { uint32_t m[3][4]; } Mat34Bits;      /* floats, handled as bits */

static void mat34_set_rotation_identity(Mat34Bits *m)
{
    uint32_t one = GUEST_U32(CONST_ONE_VA);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            m->m[r][c] = r == c ? one : 0u;
}

void leaves_glue_mat34_set_rotation_identity(void)
{
    mat34_set_rotation_identity(GUEST(Mat34Bits, g_ecx));
    guest_return(0);
}

int leaves_writes_ecx_30(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x30); }

/* 0x00117320: bit 4 of the flags at +0xA8, as 0 or 1. */
typedef struct { uint8_t unknown_0x00[0xA8]; uint32_t flags; } FlagsA8;           /* +0xA8 */
_Static_assert(offsetof(FlagsA8, flags) == 0xA8, "FlagsA8 layout");

static uint32_t flags_a8_bit4(const FlagsA8 *o) { return (o->flags >> 4) & 1u; }

void leaves_glue_flags_a8_bit4(void) { g_eax = flags_a8_bit4(GUEST(FlagsA8, g_ecx)); guest_return(0); }

int leaves_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x0011EFF0: true when the byte at +0x12D is set, or the flags at +0x11C
 * have bit 30 or bit 31 set. */
typedef struct {
    uint8_t  unknown_0x00[0x11C];
    uint32_t flags;              /* +0x11C */
    uint8_t  unknown_0x120[0x0D];
    uint8_t  flag_0x12D;         /* +0x12D */
} Flags11C;
_Static_assert(offsetof(Flags11C, flags) == 0x11C, "Flags11C layout");
_Static_assert(offsetof(Flags11C, flag_0x12D) == 0x12D, "Flags11C layout");

static bool flag_12d_or_flags_11c(const Flags11C *o)
{
    return o->flag_0x12D || (o->flags & 0x40000000u) || (o->flags & 0x80000000u);
}

void leaves_glue_flag_12d_or_flags_11c(void)
{
    g_eax = flag_12d_or_flags_11c(GUEST(Flags11C, g_ecx)) ? 1u : 0u;
    guest_return(0);
}

/* The table of 0x248-byte records that *0x00258544 points to. Routines read
 * the record's tail (from +0x14C) three ways: as 12-byte entries with a
 * float first, as a dword at +0x17C, and as floats from +0x1F8 with a dirty
 * byte at +0x246. Until the layout is known the three views are kept as a
 * union. */
#define RECORD_248_TABLE 0x00258544u

typedef struct { float value; uint32_t unknown_0x04[2]; } Record248Entry;
typedef struct {
    uint32_t unknown_0x000[2];
    uint32_t field_0x08;                             /* +0x08 */
    uint8_t  unknown_0x00C[0x14C - 0x0C];
    union {                                          /* +0x14C */
        Record248Entry entry[21];
        struct { uint8_t pad[0x17C - 0x14C]; uint32_t field_0x17C; } at_17c;
        struct {
            uint8_t pad[0x1F8 - 0x14C];
            float   value[19];                       /* +0x1F8 */
            uint8_t pad2[2];
            uint8_t dirty;                           /* +0x246 */
            uint8_t pad3;
        } at_1f8;
    } tail;
} Record248;
_Static_assert(sizeof(Record248) == 0x248, "Record248 size");
_Static_assert(offsetof(Record248, field_0x08) == 0x08, "Record248 layout");
_Static_assert(offsetof(Record248, tail.entry) == 0x14C, "Record248 layout");
_Static_assert(offsetof(Record248, tail.at_17c.field_0x17C) == 0x17C, "Record248 layout");
_Static_assert(offsetof(Record248, tail.at_1f8.value) == 0x1F8, "Record248 layout");
_Static_assert(offsetof(Record248, tail.at_1f8.dirty) == 0x246, "Record248 layout");

static uint32_t record_248_table(void) { return GUEST_U32(RECORD_248_TABLE); }

/* 0x000FF250: the address of record `index` (ecx). */
static uint32_t record_248_address(uint32_t index)
{
    return record_248_table() + index * (uint32_t)sizeof(Record248);
}

void leaves_glue_record_248_at(void)
{
    g_eax = record_248_address(g_ecx);
    g_ecx = record_248_table();          /* residue: ecx is left holding the table */
    guest_return(0);
}

/* 0x001347D0: mirror a frame: swap the two words of each of two pairs, and
 * replace the three floats by 0 - value (a subtraction, so +0.0 stays +0.0:
 * not a sign flip). Returns the old first word of the second pair (the
 * original's last load). */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    float    v[3];               /* +0x0C */
    uint32_t unknown_0x18;
    uint32_t pair_1c[2];         /* +0x1C */
    uint32_t unknown_0x24;
    uint32_t pair_28[2];         /* +0x28 */
} MirrorFrame;
_Static_assert(offsetof(MirrorFrame, v) == 0x0C, "MirrorFrame layout");
_Static_assert(offsetof(MirrorFrame, pair_1c) == 0x1C, "MirrorFrame layout");
_Static_assert(offsetof(MirrorFrame, pair_28) == 0x28, "MirrorFrame layout");

static uint32_t frame_mirror(MirrorFrame *f)
{
    uint32_t a = f->pair_1c[0], b = f->pair_1c[1];
    float zero = 0.0f;
    f->pair_1c[0] = b;
    f->pair_1c[1] = a;
    for (int i = 0; i < 3; i++)
        f->v[i] = zero - f->v[i];
    a = f->pair_28[0];
    b = f->pair_28[1];
    f->pair_28[0] = b;
    f->pair_28[1] = a;
    return a;
}

void leaves_glue_frame_mirror(void) { g_eax = frame_mirror(GUEST(MirrorFrame, g_ecx)); guest_return(0); }

int leaves_writes_ecx_c_24(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x0Cu, 0x24); }

/* 0x00043610: true when the value at +0x58 is <= the constant at 0x00225C20
 * (an x87 compare: false for NaN), or the object at +0x18 exists and its
 * id is 0xE4A4EAC2. */
#define CONST_225C20 0x00225C20u
#define ID_E4A4EAC2  0xE4A4EAC2u

typedef struct { uint32_t id; } IdObject;
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t other;              /* +0x18  IdObject *, may be 0 */
    uint8_t  unknown_0x1C[0x3C];
    float    value;              /* +0x58 */
} Value58;
_Static_assert(offsetof(Value58, other) == 0x18, "Value58 layout");
_Static_assert(offsetof(Value58, value) == 0x58, "Value58 layout");

static bool value_58_low_or_kind(const Value58 *o)
{
    if ((double)o->value <= (double)*GUEST(float, CONST_225C20))
        return true;
    return o->other && GUEST(const IdObject, o->other)->id == ID_E4A4EAC2;
}

void leaves_glue_value_58_low_or_kind(void) { g_eax = value_58_low_or_kind(GUEST(Value58, g_ecx)); guest_return(0); }

/* 0x0009A230: is the id (argument) one of five? The answer is written to al
 * only (`mov al, 1` / `sete al`), so the rest of eax is the id's. */
static int is_one_of_five_ids(uint32_t id)
{
    return id == 0x71C8DF8Fu || id == 0x9D4EA2E9u || id == 0x1DE7E3DAu
        || id == 0x3BE6820Cu || id == 0xA75FFAEBu;
}

void leaves_glue_is_one_of_five_ids(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | (uint32_t)is_one_of_five_ids(id);
    guest_return(4);
}

/* 0x000E8640: append a four-dword command {0xA73B0E2E, a, b, c} to the
 * command array, then advance the write index by 4. Every store reloads the
 * index and the array (kept). Returns the index before the advance. No
 * bounds check. */
#define CMD_A73B0E2E 0xA73B0E2Eu

typedef struct {
    uint8_t  unknown_0x00[0xC4];
    uint32_t write_index;        /* +0xC4 */
    uint32_t commands;           /* +0xC8  uint32_t[] */
    uint8_t  unknown_0xCC[0x18];
    uint32_t sequence;           /* +0xE4 */
} CommandList;
_Static_assert(offsetof(CommandList, sequence) == 0xE4, "CommandList layout");
_Static_assert(offsetof(CommandList, write_index) == 0xC4, "CommandList layout");
_Static_assert(offsetof(CommandList, commands) == 0xC8, "CommandList layout");

static uint32_t command_push4(CommandList *list, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t v[4] = { CMD_A73B0E2E, a, b, c }, idx = 0;
    for (uint32_t i = 0; i < 4; i++) {
        idx = list->write_index;
        GUEST(uint32_t, list->commands)[idx + i] = v[i];
    }
    list->write_index = idx + 4u;
    return idx;
}

void leaves_glue_command_push4(void)
{
    g_eax = command_push4(GUEST(CommandList, g_ecx), guest_arg(0), guest_arg(1), guest_arg(2));
    guest_return(12);
}

int leaves_writes_command_push4(GuestRange *out, int max)
{
    uint32_t idx = GUEST_U32(g_ecx + 0xC4u);
    int n = leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0xC8u) + idx * 4u, 16);
    return leaves_add_range(out, max, n, g_ecx + 0xC4u, 4);
}

/* 0x000F88F0: 1 when point p (argument 0) moved by d (argument 1) stays at
 * or above 0 on both axes and p is below the limits at 0x00285D50 (x) and
 * 0x00285D54 (y); else 0. SSE compares: anything unordered gives 0. */
#define LIMIT_X_VA 0x00285D50u
#define LIMIT_Y_VA 0x00285D54u

static int point_in_limits(const float *p, const float *d)
{
    float lx = *GUEST(float, LIMIT_X_VA), ly = *GUEST(float, LIMIT_Y_VA);
    float sx = p[0] + d[0], sy;
    if (!(sx >= 0.0f) || !(lx > p[0]))
        return 0;
    sy = d[1] + p[1];
    return (sy >= 0.0f) && (ly > p[1]);
}

void leaves_glue_point_in_limits(void)
{
    g_eax = (uint32_t)point_in_limits(GUEST(float, guest_arg(0)), GUEST(float, guest_arg(1)));
    guest_return(8);
}

/* 0x000E65A0: is the handle's object in use (a nonzero +0x1C)? The handle
 * is the 16-bit cx (handle table: types/globals.h). */
static bool handle_in_use(int16_t h) { return handle_object(h)->field_0x1C != 0; }

void leaves_glue_handle_in_use(void)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    if (handle_is_reserved(h))
        g_eax = (g_eax & ~0xFFu) | 1u;   /* answers 1 at once, in al only */
    else
        g_eax = handle_in_use(h);
    guest_return(0);
}

/* 0x00172640: the address of element i (argument) of an array of 48-byte
 * records at this. */
enum { RECORD48_SIZE = 48 };

static uint32_t record48_address(uint32_t array, uint32_t i) { return array + i * RECORD48_SIZE; }

void leaves_glue_record48_at(void) { g_eax = record48_address(g_ecx, guest_arg(0)); guest_return(4); }

/* Owners of DirtyValues (types/objects.h): one at +0x10, one at +0x28. */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t values_10;          /* +0x10  DirtyValues * */
    uint8_t  unknown_0x14[0x14];
    uint32_t values_28;          /* +0x28  DirtyValues * */
} DirtyOwner;
_Static_assert(offsetof(DirtyOwner, values_10) == 0x10, "DirtyOwner layout");
_Static_assert(offsetof(DirtyOwner, values_28) == 0x28, "DirtyOwner layout");

/* 0x00011630: set the 3-float value of the DirtyValues at +0x10 and mark it
 * dirty. The second argument is unused. Returns the DirtyValues. */
static uint32_t child_10_set_2c(const DirtyOwner *o, const uint32_t *src)
{
    DirtyValues *d = GUEST(DirtyValues, o->values_10);
    for (int i = 0; i < 3; i++)
        d->value_2c[i] = src[i];
    d->dirty |= DIRTY_VALUE_2C;
    return o->values_10;
}

void leaves_glue_child_10_set_2c(void)
{
    g_eax = child_10_set_2c(GUEST(DirtyOwner, g_ecx), GUEST(uint32_t, guest_arg(0)));
    guest_return(8);
}

int leaves_writes_child_10_set_2c(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0x10u) + 0x2Cu, 0x24);
}

/* 0x00011F40: set the single-word value of the DirtyValues at +0x28 and
 * mark it dirty. Returns the DirtyValues. */
static uint32_t child_28_set_48(const DirtyOwner *o, uint32_t value)
{
    DirtyValues *d = GUEST(DirtyValues, o->values_28);
    d->value_48 = value;
    d->dirty |= DIRTY_VALUE_48;
    return o->values_28;
}

void leaves_glue_child_28_set_48(void)
{
    g_eax = child_28_set_48(GUEST(DirtyOwner, g_ecx), guest_arg(0));
    guest_return(4);
}

int leaves_writes_child_28_set_48(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0x28u) + 0x48u, 8);
}

/* 0x000C6FE0: remove the null entries of a dword array, keeping the order.
 * Walks from the end; each removal decrements the count, then moves the
 * rest down one, reloading data and count at every step (kept). The array
 * comes in eax (a register argument), and eax is unchanged. */
static void ptr_array_compact(DwordArray *a)
{
    for (int32_t i = a->count - 1; i >= 0; i--) {
        if (GUEST(uint32_t, a->data)[i] != 0)
            continue;
        a->count--;
        for (int32_t j = i; j < a->count; j++)
            GUEST(uint32_t, a->data)[j] = GUEST(uint32_t, a->data)[j + 1];
    }
}

void leaves_glue_ptr_array_compact(void)
{
    ptr_array_compact(GUEST(DwordArray, g_eax));
    guest_return(0);
}

int leaves_writes_ptr_array_compact(GuestRange *out, int max)
{
    int32_t count = (int32_t)GUEST_U32(g_eax + 4u);
    int n = leaves_add_range(out, max, 0, g_eax + 4u, 4);
    if (count > 0)
        n = leaves_add_range(out, max, n, GUEST_U32(g_eax), (uint32_t)count * 4u);
    return n;
}

/* 0x00123760: does the {key, value} table at +0x30 (signed count +0x34)
 * have an entry with this key (argument 1)? The answer goes to the byte
 * argument 0 points to; eax = that pointer. */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t entries;            /* +0x30  KeyValuePair[count] */
    int32_t  count;              /* +0x34 */
} KeyTable30;
_Static_assert(offsetof(KeyTable30, entries) == 0x30, "KeyTable30 layout");

static bool record8_contains(const KeyTable30 *t, uint32_t key)
{
    const KeyValuePair *e = GUEST(const KeyValuePair, t->entries);
    for (int32_t i = 0; i < t->count; i++)
        if (e[i].key == key)
            return true;
    return false;
}

void leaves_glue_record8_contains(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = (uint8_t)record8_contains(GUEST(KeyTable30, g_ecx), guest_arg(1));
    g_eax = out;
    guest_return(8);
}

int leaves_writes_arg0_byte(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 1); }

/* 0x000B8C00: out (this) = the 3x4 matrix m (argument 0, three rows of four
 * floats, 16-byte aligned) applied to v (argument 1): lane i = (m[i][0] v.x +
 * m[i][1] v.y) + m[i][2] v.z, in SSE single precision; lane 3 repeats row 2.
 * eax is left = v. */
static void mat34_rotate_vec(float *out, const float *m, const float *v)
{
    float r[4];
    for (int i = 0; i < 4; i++) {
        const float *row = m + 4 * (i < 3 ? i : 2);
        r[i] = (row[0] * v[0] + row[1] * v[1]) + row[2] * v[2];
    }
    memcpy(out, r, sizeof r);
}

void leaves_glue_mat34_rotate_vec(void)
{
    uint32_t v = guest_arg(1);
    mat34_rotate_vec(GUEST(float, g_ecx), GUEST(const float, guest_arg(0)), GUEST(const float, v));
    g_eax = v;
    guest_return(8);
}

int leaves_writes_ecx_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 16); }

/* ------------------------------------------------------------ batch 2 */

/* A doubly linked list of nodes holding 20-byte values, with a free list of
 * nodes. The list's head is a sentinel node: its next (+0x00) and prev
 * (+0x04, the tail). */
typedef struct {
    uint32_t next, prev;          /* +0x00, +0x04 */
    uint32_t value[5];            /* +0x08 .. +0x1B */
} ListNode20;

typedef struct {
    uint32_t next, tail;          /* +0x00, +0x04: the sentinel */
    uint32_t length;              /* +0x08  nodes in the list */
    uint8_t  unknown_0x0C[0x10];
    uint32_t free_list;           /* +0x1C */
    uint32_t count;               /* +0x20  nodes taken from the free list */
} List20;
_Static_assert(offsetof(List20, free_list) == 0x1C, "List20 layout");
_Static_assert(offsetof(List20, count) == 0x20, "List20 layout");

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

void leaves_glue_list20_append(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = list20_append(g_ecx, GUEST(uint32_t, guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

int leaves_writes_list20_append(GuestRange *out, int max)
{
    uint32_t node = GUEST_U32(g_ecx + 0x1Cu);
    int n = leaves_add_range(out, max, 0, g_ecx, 0x24);
    n = leaves_add_range(out, max, n, node, sizeof(ListNode20));
    n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 4u), 4);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x00123640: set a direction and a scalar: the vector (aligned 16 bytes)
 * is stored with its length sqrt(z^2 + (y^2 + x^2)) (SSE single), and the
 * scalar (copied as bits). */
static float vec3_length_sse(const float *v)
{
    float x2 = v[0] * v[0], y2 = v[1] * v[1], z2 = v[2] * v[2];
    return __builtin_sqrtf(z2 + (y2 + x2));
}

typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t scalar;             /* +0x08  float bits */
    uint32_t unknown_0x0C;
    uint32_t direction[4];       /* +0x10 */
    uint32_t unknown_0x20;
    float    length;             /* +0x24 */
} DirectionScalar;
_Static_assert(offsetof(DirectionScalar, direction) == 0x10, "DirectionScalar layout");
_Static_assert(offsetof(DirectionScalar, length) == 0x24, "DirectionScalar layout");

static void set_direction_and_scalar(DirectionScalar *o, const uint32_t *dir, uint32_t scalar)
{
    for (int i = 0; i < 4; i++)
        o->direction[i] = dir[i];
    o->length = vec3_length_sse((const float *)dir);
    o->scalar = scalar;
}

void leaves_glue_set_direction_and_scalar(void)
{
    set_direction_and_scalar(GUEST(DirectionScalar, g_ecx), GUEST(uint32_t, guest_arg(0)), guest_arg(1));
    /* residue: the original computes the length in a realigned stack frame
     * and leaves eax pointing into it */
    g_eax = ((g_esp - 4u) & ~15u) - 0x20u + 0x0Cu;
    guest_return(8);
}

int leaves_writes_ecx_8_20(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 8u, 0x20); }

/* 0x000B75D0: pick one end of a segment by a direction n: with
 * d = (b - a) * n lane by lane and s = d.z + (d.y + d.x) (SSE single), out =
 * a with w = 0.5 when s is below the constant at 0x00225C20 (an x87
 * compare); otherwise -- NaN included -- out = b with w = 0x3F000010, a
 * float just above 0.5 (the original ORs 0x10 in; kept). Returns w. */
typedef struct {
    uint8_t unknown_0x00[0x10];
    float   a[4];                /* +0x10 */
    float   b[4];                /* +0x20 */
} Segment;
_Static_assert(offsetof(Segment, a) == 0x10, "Segment layout");
_Static_assert(offsetof(Segment, b) == 0x20, "Segment layout");

static uint32_t segment_pick_end(const Segment *seg, const float *n, uint32_t *out)
{
    float dx = (seg->b[0] - seg->a[0]) * n[0], dy = (seg->b[1] - seg->a[1]) * n[1];
    float dz = (seg->b[2] - seg->a[2]) * n[2];
    float s = dz + (dy + dx);
    const float *from;
    uint32_t w;
    /* a when exactly C0 of {C0, C2} is set: s < c, ordered */
    if ((x87_compare(s, *GUEST(float, CONST_225C20)) & (X87_C0 | X87_C2)) == X87_C0)
        from = seg->a, w = 0x3F000000u;
    else
        from = seg->b, w = 0x3F000010u;
    memcpy(out, from, 12);
    out[3] = w;
    return w;
}

void leaves_glue_segment_pick_end(void)
{
    g_eax = segment_pick_end(GUEST(Segment, g_ecx), GUEST(const float, guest_arg(0)), GUEST(uint32_t, guest_arg(1)));
    guest_return(8);
}

int leaves_writes_arg1_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(1), 16); }

/* Objects whose kind is the id of the object at +0xD8. */
typedef struct { uint8_t unknown_0x00[0xD8]; uint32_t kind; } KindD8;     /* +0xD8: IdObject * */
_Static_assert(offsetof(KindD8, kind) == 0xD8, "KindD8 layout");

static uint32_t kind_d8(const KindD8 *o) { return GUEST(const IdObject, o->kind)->id; }

/* 0x0004F710: is the kind 0x279E961B or 0x65E86346? */
static bool kind_d8_is_one_of_two(const KindD8 *o)
{
    uint32_t id = kind_d8(o);
    return id == 0x279E961Bu || id == 0x65E86346u;
}

void leaves_glue_kind_d8_is_one_of_two(void) { g_eax = kind_d8_is_one_of_two(GUEST(KindD8, g_ecx)); guest_return(0); }

/* 0x0004F6F0: is the kind anything but 0xF1BE7E52? */
static bool kind_d8_is_not_f1be7e52(const KindD8 *o) { return kind_d8(o) != 0xF1BE7E52u; }

void leaves_glue_kind_d8_is_not_f1be7e52(void)
{
    const KindD8 *o = GUEST(KindD8, g_ecx);
    bool ne = kind_d8_is_not_f1be7e52(o);
    g_eax = (o->kind & ~0xFFu) | ne;     /* answer in al over the object pointer */
    g_ecx = ne;                          /* residue */
    guest_return(0);
}

/* 0x0018A4E0: copy a 16-byte value (aligned) to +0x10. eax = the source. */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t value[4]; } Vec4At10;     /* +0x10 */
_Static_assert(offsetof(Vec4At10, value) == 0x10, "Vec4At10 layout");

static void set_vec4_10(Vec4At10 *o, const uint32_t *src)
{
    for (int i = 0; i < 4; i++)
        o->value[i] = src[i];
}

void leaves_glue_set_vec4_10(void)
{
    uint32_t src = guest_arg(0);
    set_vec4_10(GUEST(Vec4At10, g_ecx), GUEST(uint32_t, src));
    g_eax = src;
    guest_return(4);
}

int leaves_writes_ecx_10_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x10u, 16); }

/* 0x00172630: the address of element i of an array of 32-byte records. */
enum { RECORD32_SIZE = 32 };

static uint32_t record32_address(uint32_t array, uint32_t i) { return array + i * RECORD32_SIZE; }

void leaves_glue_record32_at(void) { g_eax = record32_address(g_ecx, guest_arg(0)); guest_return(4); }

/* 0x000FF180: entry i's value in the Record248 whose index this holds (its
 * first dword). x87 result. */
static float record_248_entry_value(uint32_t index, uint32_t i)
{
    return GUEST(const Record248, record_248_address(index))->tail.entry[i].value;
}

void leaves_glue_record_248_float_14c(void)
{
    uint32_t i = guest_arg(0), index = GUEST_U32(g_ecx);
    double v = record_248_entry_value(index, i);
    g_eax = i;
    g_ecx = record_248_address(index);   /* residue: the record, and i * 3 */
    g_edx = i * 3u;
    guest_return(4);
    guest_return_st0(v);
}

/* 0x000B8B80: out = rows 0-2 of the 4x4 matrix m applied to p - row 3: a
 * point into the frame of a rigid transform whose rotation rows are
 * orthonormal. Lane i = (m[i][0] d.x + m[i][1] d.y) + m[i][2] d.z, SSE
 * single; lane 3 repeats row 2. */
typedef struct { float m[4][4]; } Mat4F;

static void mat4_point_to_local(float *out, const Mat4F *m, const float *p)
{
    float d[4] = { p[0] - m->m[3][0], p[1] - m->m[3][1], p[2] - m->m[3][2], p[3] - m->m[3][3] };
    mat34_rotate_vec(out, &m->m[0][0], d);
}

void leaves_glue_mat4_point_to_local(void)
{
    uint32_t m = guest_arg(0), p = guest_arg(1);
    mat4_point_to_local(GUEST(float, g_ecx), GUEST(const Mat4F, m), GUEST(const float, p));
    g_eax = m;
    g_edx = p;                           /* residue */
    guest_return(8);
}

/* 0x0006DC80: a cooldown: when the world clock has moved on by at least the
 * interval since the last trigger, restart it and return true. x87: the
 * difference is rounded to the precision control, and a NaN difference
 * counts as "not yet". *status = the x87 status word of the compare, taken
 * with the clock still on the x87 stack (the glue puts it in eax). */
typedef struct {
    uint8_t unknown_0x00[0x54];
    float   interval;            /* +0x54 */
    float   last;                /* +0x58 */
} Cooldown;
_Static_assert(offsetof(Cooldown, interval) == 0x54, "Cooldown layout");
_Static_assert(offsetof(Cooldown, last) == 0x58, "Cooldown layout");

static bool cooldown_elapsed(Cooldown *c, uint16_t *status)
{
    double now = world()->now;
    double diff = x87_round(now - (double)c->last);
    uint16_t cc;
    guest_push_st0(now);
    cc = x87_compare(diff, c->interval);
    *status = x87_status_word();
    guest_pop_st0();
    if (cc & X87_C0)
        return false;
    c->last = (float)now;
    return true;
}

void leaves_glue_cooldown_elapsed(void)
{
    uint16_t sw;
    bool elapsed = cooldown_elapsed(GUEST(Cooldown, g_ecx), &sw);
    /* eax: the world pointer's upper half, the status word's high byte, the
     * answer in al */
    g_eax = (world_va() & 0xFFFF0000u) | (sw & 0xFF00u) | elapsed;
    guest_return(0);
}

int leaves_writes_ecx_58_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x58u, 4); }

/* ------------------------------------------------------------ batch 3 */

#define CONST_225C28_F (*GUEST(float, CONST_ONE_VA))     /* 1.0 */
#define CONST_225C20_F (*GUEST(float, CONST_225C20))     /* 0.0 */

/* 0x0005BC30: blend toward a target. k = clamp(rate * scale, lo, 1), lo the
 * constant at 0x00225C20 and 1 the one at 0x00225C28: a product at or below
 * lo, or NaN, gives lo. Then
 *     value = (1 - k) value + k target
 * x87, every step rounded to the precision control. The product is stored
 * over the rate's own argument slot (kept). Returns the x87 status word the
 * original leaves in ax: from the first compare when k is lo, else from the
 * second (taken with the product still pushed). */
typedef struct {
    float value;                 /* +0x00 */
    float k;                     /* +0x04 */
    float scale;                 /* +0x08 */
} Blend;

static uint16_t blend_toward(Blend *b, float target, float *rate_slot)
{
    float t = (float)x87_round((double)*rate_slot * b->scale);
    double k;
    uint16_t cc, sw;
    *rate_slot = t;
    cc = x87_compare(CONST_225C20_F, t);
    sw = x87_status_word();
    if ((cc & (X87_C0 | X87_C2)) != X87_C0) {            /* lo >= t, or NaN */
        k = CONST_225C20_F;
    } else {
        guest_push_st0(t);
        cc = x87_compare(t, CONST_225C28_F);
        sw = x87_status_word();
        guest_pop_st0();
        k = (cc & (X87_C0 | X87_C3)) ? (double)t : (double)CONST_225C28_F;
    }
    b->k = (float)k;
    {
        double keep = x87_round(x87_round(1.0 - k) * b->value);
        double take = x87_round(k * target);
        b->value = (float)x87_round(keep + take);
    }
    return sw;
}

void leaves_glue_blend_toward(void)
{
    uint16_t sw = blend_toward(GUEST(Blend, g_ecx), *GUEST(float, g_esp + 4u), GUEST(float, g_esp + 8u));
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(8);
}

int leaves_writes_ecx_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 8); }

/* 0x00017ED0: a timer that, once run out, drives a value. While the timer
 * is not below lo (0x00225C20) it counts down by dt. Once below (or NaN):
 *     value = clamp(dt * rate + value, lo, max)
 * at or below lo, or NaN, gives lo; above max gives max (a NaN against max
 * keeps the value). x87, rounded to the precision control. Returns the
 * status word the original leaves in ax (taken with the value still pushed
 * on the driving path); *drove says which path ran. */
typedef struct {
    float    value;              /* +0x00 */
    uint32_t max;                /* +0x04  float bits */
    float    timer;              /* +0x08 */
    float    rate;               /* +0x0C */
} TimerDrive;

static uint16_t timer_then_drive(TimerDrive *o, double dt, bool *drove)
{
    uint16_t cc = x87_compare(o->timer, CONST_225C20_F), sw;
    float max;
    double v;
    *drove = (cc & X87_C0) != 0;
    if (!*drove) {
        o->timer = (float)x87_round((double)o->timer - dt);
        return x87_status_word();
    }
    memcpy(&max, &o->max, 4);
    v = x87_round(x87_round(dt * o->rate) + o->value);
    cc = x87_compare(CONST_225C20_F, v);
    if ((cc & (X87_C0 | X87_C2)) != X87_C0)              /* lo >= v, or NaN */
        v = CONST_225C20_F;
    guest_push_st0(v);
    cc = x87_compare(v, max);
    sw = x87_status_word();
    guest_pop_st0();
    if (!(cc & (X87_C0 | X87_C3)))                       /* v > max */
        v = max;
    o->value = (float)v;
    return sw;
}

void leaves_glue_timer_then_drive(void)
{
    TimerDrive *o = GUEST(TimerDrive, g_ecx);
    uint32_t max_bits = o->max;
    bool drove;
    uint16_t sw = timer_then_drive(o, *GUEST(float, g_esp + 4u), &drove);
    /* the status word over the caller's upper half (countdown) or over
     * max's (driving) */
    g_eax = ((drove ? max_bits : g_eax) & 0xFFFF0000u) | sw;
    guest_return(4);
}

int leaves_writes_ecx_12(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 12); }

/* 0x0001A8A0: does slot i of a 0x70-byte slot array hold an object whose
 * +0x20 is set? The array hangs at +0x08 of the object at +0x0C; false when
 * the array or the slot is empty. */
typedef struct { uint32_t object; uint8_t unknown_0x04[0x6C]; } Slot70;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t field_0x20; } SlotObject;
typedef struct { uint8_t unknown_0x00[8]; uint32_t slots; } SlotArrayHolder;      /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t holder; } HasSlotArray;     /* +0x0C */
_Static_assert(sizeof(Slot70) == 0x70, "Slot70 size");
_Static_assert(offsetof(SlotObject, field_0x20) == 0x20, "SlotObject layout");
_Static_assert(offsetof(HasSlotArray, holder) == 0x0C, "HasSlotArray layout");

static bool slot_70_has_20(const HasSlotArray *o, uint32_t i)
{
    uint32_t slots = GUEST(const SlotArrayHolder, o->holder)->slots, obj;
    if (!slots)
        return false;
    obj = GUEST(const Slot70, slots)[i].object;
    return obj && GUEST(const SlotObject, obj)->field_0x20;
}

void leaves_glue_slot_70_has_20(void) { g_eax = slot_70_has_20(GUEST(HasSlotArray, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x000E6410: count one more use of the handle in cx (bit 14 ignored); a
 * negative handle does nothing. */
static void handle_add_use(int16_t h)
{
    if (h >= 0)
        GUEST(HandleEntry, HANDLE_TABLE_VA)[(int32_t)h & ~0x4000].use_count++;
}

void leaves_glue_handle_add_use(void)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    handle_add_use(h);
    g_eax = (g_eax & 0xFFFF0000u) | (g_ecx & 0xFFFFu);   /* ax = the handle */
    if (h >= 0)
        g_edx = (uint32_t)((int32_t)h & ~0x4000) * 5u;   /* residue */
    guest_return(0);
}

int leaves_writes_handle_add_use(GuestRange *out, int max)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    if (h < 0)
        return 0;
    return leaves_add_range(out, max, 0, HANDLE_TABLE_VA + 20u * (uint32_t)((int32_t)h & ~0x4000), 4);
}

/* 0x000F4670: where segment a-b crosses the height h: with d0 = h - a.z and
 * d1 = b.z - a.z (SSE single), no crossing when 0 > d0 or d0 > d1;
 * otherwise f = d0 * (1 / d1) is kept and out = (a.xy + (b.xy - a.xy) f,
 * h). The second lane rereads the stored f (kept). */
/* A class whose methods sit around 0x000F3000-0x000F5000: a height it is
 * measured against, a rate, an accumulator and a crossing fraction. */
typedef struct {
    uint8_t  unknown_0x00[0x34];
    float    height;             /* +0x34 */
    float    rate;               /* +0x38 */
    uint8_t  unknown_0x3C[0x858 - 0x3C];
    float    accumulated;        /* +0x858 */
    uint8_t  unknown_0x85C[0x884 - 0x85C];
    float    fraction;           /* +0x884 */
} HeightCrossing;
_Static_assert(offsetof(HeightCrossing, height) == 0x34, "HeightCrossing layout");
_Static_assert(offsetof(HeightCrossing, rate) == 0x38, "HeightCrossing layout");
_Static_assert(offsetof(HeightCrossing, accumulated) == 0x858, "HeightCrossing layout");
_Static_assert(offsetof(HeightCrossing, fraction) == 0x884, "HeightCrossing layout");

static bool segment_cross_height(HeightCrossing *o, float *out, const float *a, const float *b)
{
    float d0 = o->height - a[2], d1 = b[2] - a[2], f;
    if (0.0f > d0 || d0 > d1)
        return false;
    f = d0 * (CONST_225C28_F / d1);
    o->fraction = f;
    out[0] = (b[0] - a[0]) * f + a[0];
    out[1] = (b[1] - a[1]) * o->fraction + a[1];
    memcpy(&out[2], &o->height, 4);
    return true;
}

void leaves_glue_segment_cross_height(void)
{
    HeightCrossing *o = GUEST(HeightCrossing, g_ecx);
    uint32_t a = guest_arg(1), h_bits;
    bool crosses = segment_cross_height(o, GUEST(float, guest_arg(0)), GUEST(const float, a),
                                        GUEST(const float, guest_arg(2)));
    memcpy(&h_bits, &o->height, 4);
    /* al = the answer, over h's bits or a's address */
    g_eax = crosses ? (h_bits & ~0xFFu) | 1u : a & ~0xFFu;
    guest_return(12);
}

int leaves_writes_segment_cross_height(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x884u, 4);
    return leaves_add_range(out, max, n, guest_arg(0), 12);
}

/* 0x000B0D20: lerp(a, b, t) = (1 - t) a + b t, x87, each step rounded to
 * the precision control. Arguments a, b, t; ret 12; result in ST0. */
static double lerp_x87(double a, double b, double t)
{
    return x87_round(x87_round(x87_round(CONST_225C28_F - t) * a) + x87_round(b * t));
}

void leaves_glue_lerp(void)
{
    double r = lerp_x87(*GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u), *GUEST(float, g_esp + 12u));
    guest_return(12);
    guest_return_st0(r);
}

/* 0x00132900: the position (4 words) of this: from the transform of the
 * attached object when there is one (its +0x3C, the transform's +0x30), else
 * the copy kept at +0x34. */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t position[4]; } PosTransform;    /* +0x30 */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t transform; } PosAttached;       /* +0x3C */
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t attached;           /* +0x20  PosAttached *, may be 0 */
    uint8_t  unknown_0x24[0x10];
    uint32_t position[4];        /* +0x34 */
} Positioned;
_Static_assert(offsetof(PosTransform, position) == 0x30, "PosTransform layout");
_Static_assert(offsetof(PosAttached, transform) == 0x3C, "PosAttached layout");
_Static_assert(offsetof(Positioned, attached) == 0x20, "Positioned layout");
_Static_assert(offsetof(Positioned, position) == 0x34, "Positioned layout");

static void position_from_attached(const Positioned *o, uint32_t *out)
{
    const uint32_t *src = o->attached
        ? GUEST(const PosTransform, GUEST(const PosAttached, o->attached)->transform)->position
        : o->position;
    for (int i = 0; i < 4; i++)
        out[i] = src[i];
}

void leaves_glue_position_from_attached(void)
{
    const Positioned *o = GUEST(Positioned, g_ecx);
    uint32_t out = guest_arg(0);
    position_from_attached(o, GUEST(uint32_t, out));
    if (!o->attached) {                  /* residue: the last two words loaded */
        g_edx = o->position[2];
        g_ecx = o->position[3];
    }
    g_eax = out;
    guest_return(4);
}

int leaves_writes_arg0_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 16); }

/* 0x00012A70: one of the two global flag words (0x00235C80 when +0xF4 is
 * set, else 0x00235C84) with bits 0x11104 added. small.c has the same with
 * 0x10F02. */
typedef struct { uint8_t unknown_0x00[0xF4]; uint32_t field_0xF4; } FlagsByF4;
_Static_assert(offsetof(FlagsByF4, field_0xF4) == 0xF4, "FlagsByF4 layout");

static uint32_t flags_by_f4(const FlagsByF4 *o)
{
    return GUEST_U32(o->field_0xF4 ? 0x00235C80u : 0x00235C84u) | 0x11104u;
}

void leaves_glue_flags_by_f4(void) { g_eax = flags_by_f4(GUEST(FlagsByF4, g_ecx)); guest_return(0); }

/* ------------------------------------------------------------ batch 4 */

/* 0x000E2B90: clamp a + b to [0, count - 1] (signed; the lower clamp is a
 * mask: v <= 0 gives 0). */
typedef struct { uint8_t unknown_0x00[0x38]; int32_t count; } Count38;     /* +0x38 */
_Static_assert(offsetof(Count38, count) == 0x38, "Count38 layout");

static int32_t clamp_to_count(const Count38 *o, int32_t v)
{
    int32_t last = o->count - 1;
    if (v <= 0)
        v = 0;
    return v > last ? last : v;
}

void leaves_glue_clamp_sum_to_count(void)
{
    int32_t v = (int32_t)(guest_arg(0) + guest_arg(1));
    uint32_t mask = v <= 0 ? 0u : 0xFFFFFFFFu;
    g_eax = (uint32_t)clamp_to_count(GUEST(Count38, g_ecx), v);
    g_ecx = (uint32_t)v & mask;          /* residue: the masked sum, the mask */
    g_edx = mask;
    guest_return(8);
}

/* 0x000E6720: interleave the low bits of x (ecx) and y (edx): na bits of x
 * and nb bits of y (arguments), alternating x, y while both last, then the
 * rest of the longer one. Each bit is taken by an arithmetic shift right;
 * shift counts past 31 wrap, as x86 shifts do. A Morton-style code. ret 8. */
static uint32_t bits_interleave(int32_t x, int32_t y, int32_t na, int32_t nb)
{
    uint32_t r = 0, pos = 0;
    while (na > 0 || nb > 0) {
        if (na > 0) {
            r |= ((uint32_t)x & 1u) << (pos++ & 31u);
            x >>= 1;
            na--;
        }
        if (nb > 0) {
            r |= ((uint32_t)y & 1u) << (pos++ & 31u);
            y >>= 1;
            nb--;
        }
    }
    return r;
}

void leaves_glue_bits_interleave(void)
{
    g_eax = bits_interleave((int32_t)g_ecx, (int32_t)g_edx, (int32_t)guest_arg(0), (int32_t)guest_arg(1));
    guest_return(8);
}

/* 0x000D3020: is +0x0C nonzero? */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t field_0x0C; } Field0C;
_Static_assert(offsetof(Field0C, field_0x0C) == 0x0C, "Field0C layout");

static bool nonzero_0c(const Field0C *o) { return o->field_0x0C != 0; }

void leaves_glue_nonzero_0c(void)
{
    const Field0C *o = GUEST(Field0C, g_ecx);
    g_eax = nonzero_0c(o);
    g_edx = o->field_0x0C;               /* residue */
    guest_return(0);
}

/* 0x000F8C10: find the pair (a = ecx, b = edx) in the global pair set
 * (*0x00285D48, see containers.c: a circular list of {next, prev, a, b}
 * through a sentinel). Returns the pair's address (node + 8), or 0. */
#define PAIR_SET_HOLDER_VA 0x00285D48u

typedef struct { uint32_t next, prev, a, b; } PairNode;

static uint32_t pair_set_find(uint32_t a, uint32_t b)
{
    uint32_t head = GUEST_U32(PAIR_SET_HOLDER_VA);
    for (uint32_t n = GUEST(PairNode, head)->next; n != head; n = GUEST(PairNode, n)->next) {
        const PairNode *p = GUEST(const PairNode, n);
        if (p->a == a && p->b == b)
            return n + (uint32_t)offsetof(PairNode, a);
    }
    return 0;
}

void leaves_glue_pair_set_find(void) { g_eax = pair_set_find(g_ecx, g_edx); guest_return(0); }

/* Tagged points: a point (16 bytes) taken from an object at a 16-bit byte
 * offset, with its w replaced by offset | 0x3F000000 -- a float in
 * [0.5, 0.5039) whose low bits carry the offset. */
#define W_TAG 0x3F000000u

typedef struct { uint32_t v[4]; } Vec4Bits;
typedef struct { float v[4]; } Vec4F;
typedef struct { uint8_t unknown_0x00[0x10]; uint8_t points[]; } PointSource;     /* +0x10 */
_Static_assert(offsetof(PointSource, points) == 0x10, "PointSource layout");

/* 0x000B7650: gather count points by their offsets. Returns the number
 * gathered (0 for count <= 0). */
static int32_t gather_tagged_points(uint32_t src, const uint16_t *offset, int32_t count, Vec4Bits *out)
{
    int32_t i;
    for (i = 0; i < count; i++) {
        const Vec4Bits *p = GUEST(const Vec4Bits, src + (uint32_t)offsetof(PointSource, points) + offset[i]);
        out[i] = *p;
        out[i].v[3] = offset[i] | W_TAG;
    }
    return i;
}

void leaves_glue_gather_tagged_points(void)
{
    uint32_t idx = guest_arg(0), out = guest_arg(2);
    int32_t count = (int32_t)guest_arg(1);
    int32_t n = gather_tagged_points(g_ecx, GUEST(uint16_t, idx), count, GUEST(Vec4Bits, out));
    if (count - 1 < 0) {
        g_eax = (uint32_t)(count - 1);
    } else {                             /* residue: the ends of out and of the offsets */
        g_eax = out + 16u * (uint32_t)n;
        g_edx = idx + 2u * (uint32_t)n;
    }
    guest_return(12);
}

int leaves_writes_tagged_points(GuestRange *out, int max)
{
    int32_t count = (int32_t)guest_arg(1);
    if (count <= 0)
        return 0;
    if (count > 7 * 32)
        return -1;
    return leaves_add_range(out, max, 0, guest_arg(2), (uint32_t)count * 16u);
}

/* 0x000A7050: copy 20 bytes into this. */
static void copy_20(uint32_t *dst, const uint32_t *src)
{
    for (int i = 0; i < 5; i++)
        dst[i] = src[i];
}

void leaves_glue_copy_20(void)
{
    uint32_t *src = GUEST(uint32_t, guest_arg(0));
    copy_20(GUEST(uint32_t, g_ecx), src);
    g_eax = g_ecx;
    g_ecx = src[4];                      /* residue: the last word */
    guest_return(4);
}

int leaves_writes_ecx_20(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 20); }

/* 0x000B7120: like gather_tagged_points, but each output is the point at
 * +0x10 scaled lane by lane by entry `index` of the table at 0x00230D30
 * (SSE single), w then replaced by index | 0x3F000000. */
#define SCALE_TABLE_VA 0x00230D30u

typedef struct { uint8_t unknown_0x00[0x10]; Vec4F point; } ScaledSource;         /* +0x10 */
_Static_assert(offsetof(ScaledSource, point) == 0x10, "ScaledSource layout");

static int32_t scaled_tagged_points(const ScaledSource *src, const uint16_t *index, int32_t count, uint32_t out_va)
{
    int32_t i;
    for (i = 0; i < count; i++) {
        const Vec4F *v = &src->point, *s = &GUEST(const Vec4F, SCALE_TABLE_VA)[index[i]];
        float r[4] = { v->v[0] * s->v[0], v->v[1] * s->v[1], v->v[2] * s->v[2], v->v[3] * s->v[3] };
        Vec4Bits *o = &GUEST(Vec4Bits, out_va)[i];
        memcpy(o, r, sizeof r);
        o->v[3] = index[i] | W_TAG;
    }
    return i;
}

void leaves_glue_scaled_tagged_points(void)
{
    uint32_t idx = guest_arg(0), out = guest_arg(2);
    int32_t count = (int32_t)guest_arg(1);
    int32_t n = scaled_tagged_points(GUEST(ScaledSource, g_ecx), GUEST(uint16_t, idx), count, out);
    if (count - 1 < 0) {
        g_eax = (uint32_t)(count - 1);
    } else {
        g_eax = out + 16u * (uint32_t)n;
        g_edx = idx + 2u * (uint32_t)n;
    }
    guest_return(12);
}

/* 0x000B8C70: out = m times v as a combination of rows: (m0 v.x + m1 v.y)
 * + m2 v.z, all four lanes, SSE single. eax = m. */
typedef struct { float m[3][4]; } Mat34F;

static void mat3_combine_rows(float *out, const Mat34F *m, const float *v)
{
    float r[4];
    for (int i = 0; i < 4; i++)
        r[i] = (m->m[0][i] * v[0] + m->m[1][i] * v[1]) + m->m[2][i] * v[2];
    memcpy(out, r, sizeof r);
}

void leaves_glue_mat3_combine_rows(void)
{
    uint32_t m = guest_arg(0);
    mat3_combine_rows(GUEST(float, g_ecx), GUEST(const Mat34F, m), GUEST(const float, guest_arg(1)));
    g_eax = m;
    guest_return(8);
}

/* ------------------------------------------------------------ batch 5 */

/* Copy n dwords between guest addresses (word by word, in order). */
static void copy_dwords(uint32_t dst, uint32_t src, uint32_t n)
{
    uint32_t *d = GUEST(uint32_t, dst);
    const uint32_t *s = GUEST(const uint32_t, src);
    for (uint32_t i = 0; i < n; i++)
        d[i] = s[i];
}

/* 0x000B7690: out := the segment's second end (Segment, batch 2). */
static void segment_end_b(const Segment *seg, uint32_t *out) { memcpy(out, seg->b, 16); }

void leaves_glue_get_vec4_20(void)
{
    uint32_t out = guest_arg(0);
    segment_end_b(GUEST(Segment, g_ecx), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(4);
}

/* 0x00165710: out := the 16-byte value at +0x10. */
static void get_vec4_10(const Vec4At10 *o, uint32_t *out) { memcpy(out, o->value, 16); }

void leaves_glue_get_vec4_10(void)
{
    uint32_t out = guest_arg(0);
    get_vec4_10(GUEST(Vec4At10, g_ecx), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(4);
}

/* 0x000C0A50: the angular velocity of a rigid body (+0x50, matrix.c's
 * RigidBody) := the argument. */
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t value[4]; } Vec4At50;       /* +0x50 */
_Static_assert(offsetof(Vec4At50, value) == 0x50, "Vec4At50 layout");

static void set_vec4_50(Vec4At50 *o, const uint32_t *src) { memcpy(o->value, src, 16); }

void leaves_glue_set_vec4_50(void)
{
    uint32_t src = guest_arg(0);
    set_vec4_50(GUEST(Vec4At50, g_ecx), GUEST(uint32_t, src));
    g_eax = src;
    guest_return(4);
}

int leaves_writes_ecx_50_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x50u, 16); }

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

void leaves_glue_handle_10_set_2c(void)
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

int leaves_writes_handle_10_set_2c(GuestRange *out, int max)
{
    uint32_t h = GUEST_U32(g_ecx + 0x10u);
    if (!h)
        return 0;
    return leaves_add_range(out, max, 0, GUEST_U32(GUEST_U32(h) + 0x1Cu) + 0x2Cu, 4);
}

/* 0x000F8DC0: the top of a global stack of dwords at 0x00285D60 whose count
 * is its own slot 0: slot[count], or 0 when empty. */
#define DWORD_STACK_VA 0x00285D60u

static uint32_t dword_stack_top(void)
{
    const uint32_t *slot = GUEST(const uint32_t, DWORD_STACK_VA);
    return slot[0] ? slot[slot[0]] : 0u;
}

void leaves_glue_dword_stack_top(void) { g_eax = dword_stack_top(); guest_return(0); }

/* 0x00013D30: is the id one of six? Answer in al only; the rest of eax is
 * the id's. */
static bool is_one_of_six_ids(uint32_t id)
{
    return id == 0x5A5313A0u || id == 0x1975BCEDu || id == 0xB405C7B6u
        || id == 0x883240FCu || id == 0x38082939u || id == 0xA75FFAEBu;
}

void leaves_glue_is_one_of_six_ids(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | is_one_of_six_ids(id);
    guest_return(4);
}

/* 0x000A7080: copy 12 bytes into this. */
static void copy_12(uint32_t *dst, const uint32_t *src)
{
    for (int i = 0; i < 3; i++)
        dst[i] = src[i];
}

void leaves_glue_copy_12(void)
{
    const uint32_t *src = GUEST(const uint32_t, guest_arg(0));
    copy_12(GUEST(uint32_t, g_ecx), src);
    g_edx = src[1];                      /* residue: the last two words loaded */
    g_eax = src[2];
    guest_return(4);
}

int leaves_writes_ecx_12b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 12); }

/* 0x000B9700: *out (byte) := value <= +0x08, signed. */
typedef struct { uint32_t unknown_0x00[2]; int32_t limit; } Limit8;               /* +0x08 */

static bool le_field_8(const Limit8 *o, int32_t value) { return value <= o->limit; }

void leaves_glue_le_field_8(void)
{
    const Limit8 *o = GUEST(Limit8, g_ecx);
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = le_field_8(o, (int32_t)guest_arg(1));
    g_edx = (uint32_t)o->limit;          /* residue */
    g_eax = out;
    guest_return(8);
}

/* 0x000B97A0: look a key up in an open-addressing set of nonzero dwords.
 * Home slot ((key >> 4) * 0x9E3779B1) & mask (a Fibonacci hash), linear
 * probing to the first empty slot. Returns the slot index, or mask + 1 when
 * absent. */
typedef struct {
    uint32_t slots;              /* +0x00  uint32_t[mask + 1] */
    uint32_t unknown_0x04;
    uint32_t mask;               /* +0x08  size - 1 */
} PtrSet;

static uint32_t ptr_set_find(const PtrSet *set, uint32_t key)
{
    const uint32_t *slot = GUEST(const uint32_t, set->slots);
    uint32_t i = ((key >> 4) * 0x9E3779B1u) & set->mask;
    while (slot[i] != 0) {
        if (slot[i] == key)
            return i;
        i = (i + 1u) & set->mask;
    }
    return set->mask + 1u;
}

void leaves_glue_ptr_set_find(void) { g_eax = ptr_set_find(GUEST(PtrSet, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x000C80F0: d := the transpose of the 3x3 part of a 3x4 matrix s, w lanes
 * zeroed. The diagonal goes first, then the w lanes, then the off-diagonal
 * pairs one store at a time -- an in-place call (d == s) therefore mixes,
 * kept. Returns the last value moved; *fifth = the one before it (both are
 * left in registers). */
static uint32_t mat34_transpose3(Mat34Bits *d, const Mat34Bits *s, uint32_t *fifth)
{
    d->m[0][0] = s->m[0][0];
    d->m[1][1] = s->m[1][1];
    d->m[2][2] = s->m[2][2];
    d->m[0][3] = 0;
    d->m[1][3] = 0;
    d->m[2][3] = 0;
    d->m[0][1] = s->m[1][0];
    d->m[1][0] = s->m[0][1];
    d->m[0][2] = s->m[2][0];
    d->m[2][0] = s->m[0][2];
    *fifth = d->m[1][2] = s->m[2][1];
    return d->m[2][1] = s->m[1][2];
}

void leaves_glue_mat34_transpose3(void)
{
    uint32_t fifth;
    g_eax = mat34_transpose3(GUEST(Mat34Bits, g_ecx), GUEST(const Mat34Bits, guest_arg(0)), &fifth);
    g_edx = fifth;
    guest_return(4);
}

/* ------------------------------------------------------------ batch 6 */

/* 0x000F1800: flip a two-state phase and restart its timer. Returns the
 * new phase. */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t phase;              /* +0x30  0 or 1 */
    uint32_t timer;              /* +0x34 */
} Phase30;
_Static_assert(offsetof(Phase30, phase) == 0x30, "Phase30 layout");

static uint32_t phase_flip(Phase30 *o)
{
    o->phase = (o->phase - 1u) & 1u;
    o->timer = 0;
    return o->phase;
}

void leaves_glue_phase_flip(void) { g_eax = phase_flip(GUEST(Phase30, g_ecx)); guest_return(0); }

int leaves_writes_ecx_30_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x30u, 8); }

/* 0x00122CF0: is the signed 16-bit global at 0x002591AC >= 0? */
#define GLOBAL_2591AC_VA 0x002591ACu

static bool global_2591ac_nonneg(void) { return *GUEST(int16_t, GLOBAL_2591AC_VA) >= 0; }

void leaves_glue_global_2591ac_nonneg(void) { g_eax = global_2591ac_nonneg(); guest_return(0); }

/* 0x000CCE70 / 0x000CCEC0: dequantize three signed 16-bit components into
 * floats, times the scale at 0x00226178 (SSE single). Two sets per record:
 * at +0x02 and at +0x08. */
#define DEQUANT_SCALE_VA 0x00226178u

typedef struct {
    uint16_t unknown_0x00;
    int16_t  a[3];               /* +0x02 */
    int16_t  b[3];               /* +0x08 */
} QuantPair;
_Static_assert(offsetof(QuantPair, b) == 0x08, "QuantPair layout");

static void dequant_s16x3(const int16_t *q, float *out)
{
    float k = *GUEST(float, DEQUANT_SCALE_VA);
    for (int i = 0; i < 3; i++)
        out[i] = (float)q[i] * k;
}

static void glue_dequant(const int16_t *q)
{
    uint32_t out = guest_arg(0);
    dequant_s16x3(q, GUEST(float, out));
    g_edx = (uint32_t)(int32_t)q[1];     /* residue: the last two components */
    g_ecx = (uint32_t)(int32_t)q[2];
    g_eax = out;
    guest_return(4);
}

void leaves_glue_dequant_s16x3_at_2(void) { glue_dequant(GUEST(QuantPair, g_ecx)->a); }
void leaves_glue_dequant_s16x3_at_8(void) { glue_dequant(GUEST(QuantPair, g_ecx)->b); }

int leaves_writes_arg0_12(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 12); }

/* 0x000D7900: out = the 3x3 part of m transposed, times v:
 *     out[j] = (m[2][j] v.z + m[1][j] v.y) + v.x m[0][j]     (SSE single)
 * v is re-read for each component after the previous one is stored, so
 * out == v mixes -- kept. */
static void mat3_transpose_mul(float *out, const Mat34F *m, const float *v)
{
    for (int j = 0; j < 3; j++)
        out[j] = (m->m[2][j] * v[2] + m->m[1][j] * v[1]) + v[0] * m->m[0][j];
}

void leaves_glue_mat3_transpose_mul(void)
{
    uint32_t m = guest_arg(0);
    mat3_transpose_mul(GUEST(float, g_ecx), GUEST(const Mat34F, m), GUEST(const float, g_edx));
    g_eax = m;
    guest_return(4);
}

/* 0x000A6F70: initialise a 20-byte record: the three default words at
 * 0x00278BEC (runtime data, copied as bits), then 0 and -1. */
#define DEFAULTS_278BEC_VA 0x00278BECu

typedef struct {
    uint32_t defaults[3];
    uint32_t zero;               /* +0x0C */
    int32_t  index;              /* +0x10  -1 */
} Record278BEC;

static void init_from_278bec(Record278BEC *r)
{
    const uint32_t *d = GUEST(const uint32_t, DEFAULTS_278BEC_VA);
    for (int i = 0; i < 3; i++)
        r->defaults[i] = d[i];
    r->zero = 0;
    r->index = -1;
}

void leaves_glue_init_from_278bec(void)
{
    const uint32_t *defaults = GUEST(const uint32_t, DEFAULTS_278BEC_VA);
    init_from_278bec(GUEST(Record278BEC, g_ecx));
    g_eax = g_ecx;
    g_ecx = defaults[2];                 /* residue */
    g_edx = defaults[1];
    guest_return(0);
}

/* 0x000C0D40: write a 0x80-byte transform record from a rigid body: kind 2,
 * the body's linear velocity, angular velocity and centre, a zero vector,
 * and an identity rotation; then the byte at +0x0C := 1. Bytes 1-11 are
 * not touched. The first two arguments are unused. Returns the next record
 * (out + 0x80). */
typedef struct {
    uint8_t  kind;               /* +0x00 */
    uint8_t  unknown_0x01[11];
    uint8_t  flag_0x0C;          /* +0x0C */
    uint8_t  unknown_0x0D[3];
    uint32_t linear_velocity[4];  /* +0x10 */
    uint32_t angular_velocity[4]; /* +0x20 */
    uint32_t zero[4];             /* +0x30 */
    uint32_t centre[4];           /* +0x40 */
    float    rotation[3][4];      /* +0x50 */
} TransformRecord;
_Static_assert(sizeof(TransformRecord) == 0x80, "TransformRecord size");
_Static_assert(offsetof(TransformRecord, rotation) == 0x50, "TransformRecord layout");

static uint32_t write_transform_record(const RigidBody *body, uint32_t out_va)
{
    TransformRecord *r = GUEST(TransformRecord, out_va);
    r->kind = 2;
    memset(r->zero, 0, sizeof r->zero);
    memcpy(r->centre, body->centre, 16);
    memcpy(r->angular_velocity, body->angular_velocity, 16);
    memcpy(r->linear_velocity, body->linear_velocity, 16);
    memset(r->rotation, 0, sizeof r->rotation);
    r->rotation[0][0] = 1.0f;
    r->rotation[1][1] = 1.0f;
    r->rotation[2][2] = 1.0f;
    r->flag_0x0C = 1;
    return out_va + (uint32_t)sizeof(TransformRecord);
}

void leaves_glue_write_transform_record(void)
{
    g_eax = write_transform_record(GUEST(RigidBody, g_ecx), guest_arg(2));
    g_ecx = 0x3F800000u;                 /* residue: 1.0f's bits */
    guest_return(12);
}

int leaves_writes_arg2_80(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(2), 0x80); }

/* 0x00052010: is the id 0xF149B6B8 or 0x55546BF7? al only. */
static bool is_one_of_two_ids(uint32_t id) { return id == 0xF149B6B8u || id == 0x55546BF7u; }

void leaves_glue_is_one_of_two_ids(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | is_one_of_two_ids(id);
    guest_return(4);
}

/* ------------------------------------------------------------ batch 7 */

/* A float moved through the x87 (fld then fstp): bit-exact, except that a
 * signalling NaN comes out quiet. The volatile keeps the compiler from
 * folding the round trip away. */
static float x87_float_copy(float f)
{
    volatile double d = f;
    return (float)d;
}

/* 0x000B0BF0: ramp a value by dt: up toward 1.0 (0x00225C28) while rising,
 * down toward 0.0 (0x00225C20) otherwise, clamped at that end. x87, rounded
 * to the precision control; NaN is stored as it is. Returns the status
 * word the original leaves in ax (taken with the value pushed). */
typedef struct {
    uint8_t unknown_0x00[0x28];
    float   value;               /* +0x28 */
    uint8_t rising;              /* +0x2C */
} Ramp;
_Static_assert(offsetof(Ramp, value) == 0x28, "Ramp layout");
_Static_assert(offsetof(Ramp, rising) == 0x2C, "Ramp layout");

static uint16_t ramp_28(Ramp *r, double dt)
{
    bool up = r->rising != 0;
    double v = up ? x87_round(dt + r->value) : x87_round((double)r->value - dt);
    uint16_t cc, sw;
    guest_push_st0(v);
    cc = x87_compare(v, up ? CONST_225C28_F : CONST_225C20_F);
    sw = x87_status_word();
    guest_pop_st0();
    if (up && !(cc & (X87_C0 | X87_C3)))                    /* v > 1 */
        v = CONST_225C28_F;
    else if (!up && (cc & (X87_C0 | X87_C2)) == X87_C0)     /* v < 0 */
        v = CONST_225C20_F;
    r->value = (float)v;
    return sw;
}

void leaves_glue_ramp_28(void)
{
    uint16_t sw = ramp_28(GUEST(Ramp, g_ecx), *GUEST(float, g_esp + 4u));
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(4);
}

int leaves_writes_ecx_28_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x28u, 4); }

/* 0x000B0D40: out = lerp(a, b, t) on three floats: (1 - t) a + t b per
 * component, x87 rounded at every step. All reads come before the stores;
 * z is stored first. Returns z (its bits are left in ecx). */
static float vec3_lerp(float *out, const float *a, const float *b, double t)
{
    double u = x87_round(CONST_225C28_F - t), r[3];
    for (int i = 0; i < 3; i++)
        r[i] = x87_round(x87_round(u * a[i]) + x87_round(t * b[i]));
    out[2] = (float)r[2];
    out[0] = (float)r[0];
    out[1] = (float)r[1];
    return (float)r[2];
}

void leaves_glue_vec3_lerp(void)
{
    uint32_t out = g_ecx;
    float z = vec3_lerp(GUEST(float, out), GUEST(const float, g_edx), GUEST(const float, guest_arg(0)),
                        *GUEST(float, g_esp + 8u));
    g_eax = out;
    memcpy(&g_ecx, &z, 4);
    guest_return(8);
}

/* 0x0009D4B0: set a point, and derive
 *     placed = (x, y, z, 0) * scale + origin      (all four lanes, SSE)
 * y and z reach `placed` through the x87 (see x87_float_copy). */
typedef struct {
    uint8_t  unknown_0x00[0x40];
    float    origin[4];          /* +0x40 */
    float    placed[4];          /* +0x50 */
    uint8_t  unknown_0x60[0x50];
    float    point[3];           /* +0xB0 */
    float    scale;              /* +0xBC */
} ScaledPoint;
_Static_assert(offsetof(ScaledPoint, origin) == 0x40, "ScaledPoint layout");
_Static_assert(offsetof(ScaledPoint, placed) == 0x50, "ScaledPoint layout");
_Static_assert(offsetof(ScaledPoint, point) == 0xB0, "ScaledPoint layout");
_Static_assert(offsetof(ScaledPoint, scale) == 0xBC, "ScaledPoint layout");

static void set_point_scaled(ScaledPoint *o, const uint32_t *src)
{
    float v[4], s;
    memcpy(o->point, src, 12);
    memcpy(&o->placed[0], &o->point[0], 4);
    o->placed[1] = x87_float_copy(o->point[1]);
    o->placed[2] = x87_float_copy(o->point[2]);
    memset(&o->placed[3], 0, 4);
    s = o->scale;
    memcpy(v, o->placed, sizeof v);
    for (int i = 0; i < 4; i++)
        v[i] = v[i] * s;
    memcpy(o->placed, v, sizeof v);
    for (int i = 0; i < 4; i++)
        v[i] = v[i] + o->origin[i];
    memcpy(o->placed, v, sizeof v);
}

void leaves_glue_set_point_scaled(void)
{
    ScaledPoint *o = GUEST(ScaledPoint, g_ecx);
    set_point_scaled(o, GUEST(uint32_t, guest_arg(0)));
    memcpy(&g_eax, &o->scale, 4);        /* residue: scale's and x's bits */
    memcpy(&g_edx, &o->point[0], 4);
    guest_return(4);
}

int leaves_writes_set_point_scaled(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x50u, 16);
    return leaves_add_range(out, max, n, g_ecx + 0xB0u, 12);
}

/* 0x0012B840: bit 1 of the byte at +0xB3, in al only. */
typedef struct { uint8_t unknown_0x00[0xB3]; uint8_t flags; } FlagsB3;             /* +0xB3 */
_Static_assert(offsetof(FlagsB3, flags) == 0xB3, "FlagsB3 layout");

static uint32_t flag_b3_bit1(const FlagsB3 *o) { return (o->flags >> 1) & 1u; }

void leaves_glue_flag_b3_bit1(void) { g_eax = (g_eax & ~0xFFu) | flag_b3_bit1(GUEST(FlagsB3, g_ecx)); guest_return(0); }

/* 0x0004F4E0: is the id 0x38082939 or 0xA75FFAEB? al only. */
static bool is_38082939_or_a75ffaeb(uint32_t id) { return id == 0x38082939u || id == 0xA75FFAEBu; }

void leaves_glue_is_38082939_or_a75ffaeb(void)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | is_38082939_or_a75ffaeb(id);
    guest_return(4);
}

/* 0x0007E450: 1.0 when +0x240 is set, else 0.0 (the constants at 0x00225C28
 * and 0x00225C20), in ST0. eax = +0x240. */
typedef struct { uint8_t unknown_0x00[0x240]; uint32_t field_0x240; } Flag240;
_Static_assert(offsetof(Flag240, field_0x240) == 0x240, "Flag240 layout");

static float flag_240_as_float(const Flag240 *o) { return o->field_0x240 ? CONST_225C28_F : CONST_225C20_F; }

void leaves_glue_flag_240_as_float(void)
{
    const Flag240 *o = GUEST(Flag240, g_ecx);
    double r = flag_240_as_float(o);
    g_eax = o->field_0x240;
    guest_return(0);
    guest_return_st0(r);
}

/* 0x000F0940: apply an update record: when enabled and flag bit 6 is set,
 * the object's child gets the position and the vector, and bit 10 of the
 * object's flags is set; otherwise that bit is cleared. Returns the
 * object. */
typedef struct {
    uint32_t object;             /* +0x00  UpdateTarget * */
    uint32_t enabled;            /* +0x04 */
    uint8_t  flags;              /* +0x08 */
    uint8_t  unknown_0x09[3];
    uint32_t position[3];        /* +0x0C */
    uint32_t vector[3];          /* +0x18 */
} UpdateRecord;
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t position[3];        /* +0x14 */
    uint8_t  unknown_0x20[0x10];
    uint32_t vector[3];          /* +0x30 */
} UpdateChild;
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t attached;           /* +0x18  AttachedObject *, may be 0 */
    uint32_t child;              /* +0x1C  UpdateChild * */
    uint8_t  unknown_0x20[0x0C];
    uint32_t flags;              /* +0x2C */
} UpdateTarget;
_Static_assert(offsetof(UpdateRecord, vector) == 0x18, "UpdateRecord layout");
_Static_assert(offsetof(UpdateChild, vector) == 0x30, "UpdateChild layout");
_Static_assert(offsetof(UpdateTarget, flags) == 0x2C, "UpdateTarget layout");
enum { UPDATE_APPLY = 0x40, TARGET_UPDATED = 0x400 };

static bool update_applies(const UpdateRecord *r) { return r->enabled && (r->flags & UPDATE_APPLY); }

static uint32_t apply_update_record(const UpdateRecord *r)
{
    UpdateTarget *t = GUEST(UpdateTarget, r->object);
    if (update_applies(r)) {
        UpdateChild *c = GUEST(UpdateChild, t->child);
        memcpy(c->position, r->position, 12);
        memcpy(c->vector, r->vector, 12);
        t->flags |= TARGET_UPDATED;
    } else {
        t->flags &= ~TARGET_UPDATED;
    }
    return r->object;
}

void leaves_glue_apply_update_record(void)
{
    const UpdateRecord *r = GUEST(UpdateRecord, guest_arg(0));
    bool applied = update_applies(r);
    g_eax = apply_update_record(r);
    if (applied) {                       /* residue: the child, the last word */
        g_ecx = GUEST(const UpdateTarget, r->object)->child;
        g_edx = r->vector[2];
    } else {
        g_ecx = r->enabled;
    }
    guest_return(4);
}

int leaves_writes_apply_update_record(GuestRange *out, int max)
{
    uint32_t r = guest_arg(0), obj = GUEST_U32(r);
    int n = leaves_add_range(out, max, 0, obj + 0x2Cu, 4);
    if (GUEST_U32(r + 4u) && (*GUEST(uint8_t, r + 8u) & 0x40u)) {
        uint32_t c = GUEST_U32(obj + 0x1Cu);
        n = leaves_add_range(out, max, n, c + 0x14u, 12);
        n = leaves_add_range(out, max, n, c + 0x30u, 12);
    }
    return n;
}

/* 0x000F3EC0: accumulated += rate * dt, SSE single. */
static void accumulate_858(HeightCrossing *o, float dt) { o->accumulated = o->rate * dt + o->accumulated; }

void leaves_glue_accumulate_858(void) { accumulate_858(GUEST(HeightCrossing, g_ecx), *GUEST(float, g_esp + 4u)); guest_return(4); }

int leaves_writes_ecx_858_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x858u, 4); }

/* ------------------------------------------------------------ batch 8 */

/* The "is this id one of these" routines (a chain of cmp/je ending in
 * sete al): the answer goes to al only, the rest of eax is the id's. */
static bool id_in_set(uint32_t id, const uint32_t *ids, unsigned n)
{
    for (unsigned i = 0; i < n; i++)
        if (id == ids[i])
            return true;
    return false;
}

static void glue_id_in_set(const uint32_t *ids, unsigned n)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | id_in_set(id, ids, n);
    guest_return(4);
}

/* 0x000A7420 */
void leaves_glue_is_53cdbfe2_or_a75ffaeb(void)
{
    static const uint32_t ids[] = { 0x53CDBFE2u, 0xA75FFAEBu };
    glue_id_in_set(ids, 2);
}

/* 0x000621E0 */
void leaves_glue_is_one_of_four_ids(void)
{
    static const uint32_t ids[] = { 0x92102CE7u, 0xB9AEDEAAu, 0x9537E8AFu, 0x1851F9D7u };
    glue_id_in_set(ids, 4);
}

/* 0x000154D0 */
void leaves_glue_is_one_of_six_ids_b(void)
{
    static const uint32_t ids[] = { 0xF300C189u, 0x1975BCEDu, 0xB405C7B6u, 0x883240FCu,
                                    0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 6);
}

/* 0x000AB640: set a target point when the weight is above the constant
 * 0x00225C20 (x87; NaN is not above): the target is on or off by that
 * test, and when on it takes the point with its z raised by the constant at
 * 0x002303EC (x87, rounded). The middle argument is unused. */
#define TARGET_Z_OFFSET_VA 0x002303ECu

typedef struct {
    uint8_t unknown_0x00[0x44];
    float   point[3];            /* +0x44 */
    uint8_t on;                  /* +0x50 */
} WeightedTarget;
_Static_assert(offsetof(WeightedTarget, point) == 0x44, "WeightedTarget layout");
_Static_assert(offsetof(WeightedTarget, on) == 0x50, "WeightedTarget layout");

static bool set_target_if_weighted(WeightedTarget *t, const uint32_t *p, float weight)
{
    uint16_t cc = x87_compare(weight, CONST_225C20_F);
    bool on = !(cc & (X87_C0 | X87_C3));
    t->on = on;
    if (on) {
        memcpy(t->point, p, 12);
        t->point[2] = (float)x87_round((double)t->point[2] + *GUEST(float, TARGET_Z_OFFSET_VA));
    }
    return on;
}

void leaves_glue_set_target_if_weighted(void)
{
    const uint32_t *p = GUEST(const uint32_t, guest_arg(0));
    g_eax = 0;
    if (set_target_if_weighted(GUEST(WeightedTarget, g_ecx), p, *GUEST(float, g_esp + 12u))) {
        g_edx = p[1];                    /* residue: the point's y and z bits */
        g_eax = p[2];
    }
    guest_return(12);
}

int leaves_writes_ecx_44_13(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x44u, 13); }

/* 0x0009D6B0: is anything active? True when either of two objects exists
 * with its active byte set, or one of the 20-byte records has the id
 * 0xBBB07510, 0xB89D2457 or 0x92389A8B. *last = the last dword the search
 * loaded (an object pointer or a record id: the glue leaves it in eax under
 * the answer). */
typedef struct { uint8_t unknown_0x00[0x34]; uint8_t active; } ActiveObject;       /* +0x34 */
typedef struct { uint32_t unknown_0x00[2]; uint32_t id; uint32_t unknown_0x0C[2]; } ActiveRecord;
typedef struct {
    uint8_t  unknown_0x00[0x4C];
    uint32_t object[2];          /* +0x4C  ActiveObject *, may be 0 */
    uint8_t  unknown_0x54[0x1D4 - 0x54];
    int32_t  count;              /* +0x1D4 */
    uint32_t unknown_0x1D8;
    uint32_t records;            /* +0x1DC  ActiveRecord[count] */
} ActiveSet;
_Static_assert(sizeof(ActiveRecord) == 20, "ActiveRecord size");
_Static_assert(offsetof(ActiveObject, active) == 0x34, "ActiveObject layout");
_Static_assert(offsetof(ActiveSet, object) == 0x4C, "ActiveSet layout");
_Static_assert(offsetof(ActiveSet, count) == 0x1D4, "ActiveSet layout");
_Static_assert(offsetof(ActiveSet, records) == 0x1DC, "ActiveSet layout");

static bool any_active(const ActiveSet *s, uint32_t *last)
{
    for (int i = 0; i < 2; i++) {
        *last = s->object[i];
        if (s->object[i] && GUEST(const ActiveObject, s->object[i])->active)
            return true;
    }
    for (int32_t j = 0; j < s->count; j++) {
        uint32_t id = GUEST(const ActiveRecord, s->records)[j].id;
        *last = id;
        if (id == 0xBBB07510u || id == 0xB89D2457u || id == 0x92389A8Bu)
            return true;
    }
    return false;
}

void leaves_glue_any_active(void)
{
    uint32_t last = 0;
    bool r = any_active(GUEST(ActiveSet, g_ecx), &last);
    g_eax = (last & ~0xFFu) | r;
    guest_return(0);
}

/* 0x00082560: true when +0x30 equals +0x38 (neg/sbb/inc). */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t field_0x30, unknown_0x34, field_0x38; } Pair30_38;
_Static_assert(offsetof(Pair30_38, field_0x38) == 0x38, "Pair30_38 layout");

static bool field_30_eq_38(const Pair30_38 *o) { return o->field_0x30 == o->field_0x38; }

void leaves_glue_field_30_eq_38(void) { g_eax = field_30_eq_38(GUEST(Pair30_38, g_ecx)); guest_return(0); }

/* 0x000C2580: out := the scale matrix back: diag(1/ix, 1/iy, 1/iz) of the
 * inverse scale, the rest zero;
 * x87 divisions, rounded to the precision control. Returns 1/sz. */
/* An object keeping the inverse of a matrix's scale (+0xE0, written by
 * inverse_scale, batch 20) next to two values set together (+0x2C, +0xEC). */
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t field_0x2C;         /* +0x2C */
    uint8_t  unknown_0x30[0xE0 - 0x30];
    float    inverse_scale[3];   /* +0xE0 */
    uint32_t field_0xEC;         /* +0xEC */
} Scaled;
_Static_assert(offsetof(Scaled, field_0x2C) == 0x2C, "Scaled layout");
_Static_assert(offsetof(Scaled, inverse_scale) == 0xE0, "Scaled layout");
_Static_assert(offsetof(Scaled, field_0xEC) == 0xEC, "Scaled layout");

static float inverse_scale_matrix(const Scaled *o, Mat34F *out)
{
    double ix = x87_round(CONST_225C28_F / (double)o->inverse_scale[0]);
    double iy = x87_round(CONST_225C28_F / (double)o->inverse_scale[1]);
    double iz = x87_round(CONST_225C28_F / (double)o->inverse_scale[2]);
    memset(out, 0, sizeof *out);
    out->m[0][0] = (float)ix;
    out->m[1][1] = (float)iy;
    out->m[2][2] = (float)iz;
    return (float)iz;
}

void leaves_glue_inverse_scale_matrix(void)
{
    uint32_t out = guest_arg(0);
    float z = inverse_scale_matrix(GUEST(Scaled, g_ecx), GUEST(Mat34F, out));
    memcpy(&g_ecx, &z, 4);               /* residue */
    g_eax = out;
    guest_return(4);
}

int leaves_writes_arg0_30(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 0x30); }

/* A handle on a Record248: the record's index, and whether it is live. */
typedef struct {
    uint32_t index;              /* +0x00 */
    uint8_t  live;               /* +0x04 */
} Record248Handle;

/* 0x000FF1E0: when live, set float i of the record to v (copied as bits)
 * and mark the record dirty. Returns whether it was live. */
static bool record_248_set_float(const Record248Handle *h, uint32_t i, uint32_t v)
{
    Record248 *r;
    if (!h->live)
        return false;
    r = GUEST(Record248, record_248_address(h->index));
    memcpy(&r->tail.at_1f8.value[i], &v, 4);
    r->tail.at_1f8.dirty = 1;
    return true;
}

void leaves_glue_record_248_set_float(void)
{
    const Record248Handle *h = GUEST(Record248Handle, g_ecx);
    uint32_t i = guest_arg(0);
    if (!record_248_set_float(h, i, guest_arg(1))) {
        g_eax = g_eax & ~0xFFu;          /* al = 0 */
    } else {                             /* residue: word index, record offset, table */
        g_edx = h->index * 0x92u + i;
        g_ecx = h->index * (uint32_t)sizeof(Record248);
        g_eax = record_248_table();
    }
    guest_return(8);
}

int leaves_writes_record_248_set_float(GuestRange *out, int max)
{
    uint32_t table = GUEST_U32(RECORD_248_TABLE), idx = GUEST_U32(g_ecx);
    int n;
    if (!*GUEST(uint8_t, g_ecx + 4u))
        return 0;
    n = leaves_add_range(out, max, 0, table + (idx * 0x92u + guest_arg(0)) * 4u + 0x1F8u, 4);
    return leaves_add_range(out, max, n, table + idx * 0x248u + 0x246u, 1);
}

/* ------------------------------------------------------------ batch 9 */

/* 0x000144C0: max(a, b) of two floats, x87: b when a < b, else a (so a NaN
 * in either position gives a). *status = the compare's status word (left in
 * ax). */
static float float_max(float a, float b, uint16_t *status)
{
    uint16_t cc = x87_compare(a, b);
    *status = x87_status_word();
    return (cc & (X87_C0 | X87_C2)) == X87_C0 ? b : a;
}

void leaves_glue_float_max(void)
{
    uint16_t sw;
    double r = float_max(*GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u), &sw);
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(8);
    guest_return_st0(r);
}

/* 0x000606D0: copy a 0x3C-byte record into this. */
static void copy_3c(uint32_t *dst, const uint32_t *src)
{
    for (int i = 0; i < 15; i++)
        dst[i] = src[i];
}

void leaves_glue_copy_3c(void)
{
    const uint32_t *src = GUEST(const uint32_t, guest_arg(0));
    copy_3c(GUEST(uint32_t, g_ecx), src);
    g_eax = g_ecx;
    g_edx = src[13];                     /* residue: the last two words */
    g_ecx = src[14];
    guest_return(4);
}

int leaves_writes_ecx_3c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x3C); }

/* 0x0004C990: false when the object at +0x90 exists and has the id
 * 0x48C1B938, else true. */
typedef struct { uint8_t unknown_0x00[0x90]; uint32_t other; } Other90;            /* +0x90: IdObject * */
_Static_assert(offsetof(Other90, other) == 0x90, "Other90 layout");

static bool not_kind_90_48c1b938(const Other90 *o)
{
    return !(o->other && GUEST(const IdObject, o->other)->id == 0x48C1B938u);
}

void leaves_glue_not_kind_90_48c1b938(void)
{
    g_eax = g_ecx = not_kind_90_48c1b938(GUEST(Other90, g_ecx));
    guest_return(0);
}

/* 0x000A4EA0: true when either byte +0x37 or +0x34 is set. */
typedef struct { uint8_t unknown_0x00[0x34]; uint8_t flag_34, unknown_0x35[2], flag_37; } Flags34_37;
_Static_assert(offsetof(Flags34_37, flag_37) == 0x37, "Flags34_37 layout");

static bool flag_37_or_34(const Flags34_37 *o) { return o->flag_37 || o->flag_34; }

void leaves_glue_flag_37_or_34(void) { g_eax = flag_37_or_34(GUEST(Flags34_37, g_ecx)) ? 1u : 0u; guest_return(0); }

/* 0x000C2820: the vector at +0x100 += the argument (all four lanes, SSE
 * single), then its w := 1.0. */
typedef struct { uint8_t unknown_0x00[0x100]; float v[4]; } Vec4At100;          /* +0x100 */
_Static_assert(offsetof(Vec4At100, v) == 0x100, "Vec4At100 layout");

static void add_vec4_100(Vec4At100 *o, const float *s)
{
    float r[4];
    for (int i = 0; i < 4; i++)
        r[i] = o->v[i] + s[i];
    memcpy(o->v, r, sizeof r);
    o->v[3] = 1.0f;
}

void leaves_glue_add_vec4_100(void)
{
    uint32_t src = guest_arg(0);
    add_vec4_100(GUEST(Vec4At100, g_ecx), GUEST(const float, src));
    g_eax = src;
    guest_return(4);
}

int leaves_writes_ecx_100_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x100u, 16); }

/* 0x0012D8A0: is +0x08 > 0 (signed)? al only, over +0x08's other bytes. */
typedef struct { uint32_t unknown_0x00[2]; int32_t value; } Value8;                 /* +0x08 */

static bool field_8_positive(const Value8 *o) { return o->value > 0; }

void leaves_glue_field_8_positive(void)
{
    const Value8 *o = GUEST(Value8, g_ecx);
    g_eax = ((uint32_t)o->value & ~0xFFu) | field_8_positive(o);
    guest_return(0);
}

/* 0x000FF1A0: the dword at +0x17C of this one's Record248 (index at +0). */
static uint32_t record_248_field_17c(uint32_t index)
{
    return GUEST(const Record248, record_248_address(index))->tail.at_17c.field_0x17C;
}

void leaves_glue_record_248_field_17c(void)
{
    g_eax = record_248_field_17c(GUEST_U32(g_ecx));
    g_ecx = record_248_table();          /* residue */
    guest_return(0);
}

/* 0x000E7080: append a six-dword command {0x593D6ED4, a, v.x, v.y, v.z,
 * sequence} to the command list, then advance the index by 6 and the
 * sequence by 1. Every store reloads index and array, and each source dword
 * is read just before its store (kept). Returns the sequence number used. */
#define CMD_593D6ED4 0x593D6ED4u

static void command_store(CommandList *list, uint32_t slot, uint32_t v)
{
    GUEST(uint32_t, list->commands)[list->write_index + slot] = v;
}

static uint32_t command_push6(CommandList *list, uint32_t a, const uint32_t *v)
{
    uint32_t seq;
    command_store(list, 0, CMD_593D6ED4);
    command_store(list, 1, a);
    for (uint32_t i = 0; i < 3; i++)
        command_store(list, 2 + i, v[i]);
    command_store(list, 5, list->sequence);
    seq = list->sequence;
    list->sequence = seq + 1u;
    list->write_index += 6u;
    return seq;
}

void leaves_glue_command_push6(void)
{
    g_eax = command_push6(GUEST(CommandList, g_ecx), guest_arg(0), GUEST(uint32_t, guest_arg(1)));
    g_ecx = g_eax + 1u;                  /* residue: the next sequence number */
    guest_return(8);
}

int leaves_writes_command_push6(GuestRange *out, int max)
{
    uint32_t idx = GUEST_U32(g_ecx + 0xC4u);
    int n = leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0xC8u) + idx * 4u, 24);
    n = leaves_add_range(out, max, n, g_ecx + 0xC4u, 4);
    return leaves_add_range(out, max, n, g_ecx + 0xE4u, 4);
}

/* 0x00016950: set_point_scaled with the point already in place: the new
 * scale is stored, then placed = (point, 0) * scale + origin, y and z
 * through the x87. */
static void rescale_point(ScaledPoint *o, uint32_t scale_bits)
{
    float v[4], s;
    memcpy(&o->scale, &scale_bits, 4);
    memcpy(&o->placed[0], &o->point[0], 4);
    o->placed[1] = x87_float_copy(o->point[1]);
    o->placed[2] = x87_float_copy(o->point[2]);
    memset(&o->placed[3], 0, 4);
    s = o->scale;
    memcpy(v, o->placed, sizeof v);
    for (int i = 0; i < 4; i++)
        v[i] = v[i] * s;
    memcpy(o->placed, v, sizeof v);
    for (int i = 0; i < 4; i++)
        v[i] = v[i] + o->origin[i];
    memcpy(o->placed, v, sizeof v);
}

void leaves_glue_rescale_point(void)
{
    ScaledPoint *o = GUEST(ScaledPoint, g_ecx);
    rescale_point(o, guest_arg(0));
    memcpy(&g_eax, &o->scale, 4);        /* residue: scale's and x's bits */
    memcpy(&g_edx, &o->point[0], 4);
    guest_return(4);
}

int leaves_writes_rescale_point(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x50u, 16);
    return leaves_add_range(out, max, n, g_ecx + 0xBCu, 4);
}

/* ------------------------------------------------------------ batch 10 */

/* 0x000A7460: when a point is set, out := it. Returns whether it was. */
typedef struct {
    uint8_t  unknown_0x00[0x50];
    uint32_t point[3];           /* +0x50  floats, copied as bits */
    uint8_t  unknown_0x5C[0x84 - 0x5C];
    uint32_t has_point;          /* +0x84 */
} OptionalPoint;
_Static_assert(offsetof(OptionalPoint, point) == 0x50, "OptionalPoint layout");
_Static_assert(offsetof(OptionalPoint, has_point) == 0x84, "OptionalPoint layout");

static bool get_point_50_if_84(const OptionalPoint *o, uint32_t *out)
{
    if (!o->has_point)
        return false;
    memcpy(out, o->point, 12);
    return true;
}

void leaves_glue_get_point_50_if_84(void)
{
    const OptionalPoint *o = GUEST(OptionalPoint, g_ecx);
    uint32_t out = guest_arg(0);
    if (get_point_50_if_84(o, GUEST(uint32_t, out))) {
        g_edx = o->point[1];             /* residue: y and z bits; al = 1 over out */
        g_ecx = o->point[2];
        g_eax = (out & ~0xFFu) | 1u;
    } else {
        g_eax = 0;
    }
    guest_return(4);
}

/* 0x000E9060: flip a byte phase ((b - 1) & 1). Returns the new phase. */
typedef struct { uint8_t unknown_0x00[0x450]; uint8_t phase; } Phase450;          /* +0x450 */
_Static_assert(offsetof(Phase450, phase) == 0x450, "Phase450 layout");

static uint8_t phase_flip_450(Phase450 *o)
{
    o->phase = (uint8_t)((o->phase - 1u) & 1u);
    return o->phase;
}

void leaves_glue_phase_flip_450(void) { g_eax = (g_eax & ~0xFFu) | phase_flip_450(GUEST(Phase450, g_ecx)); guest_return(0); }

int leaves_writes_ecx_450_1(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x450u, 1); }

/* Frame timing: the frame time, the step a frame advances by, and a
 * countdown that raises a flag when it runs out. */
#define FRAME_TIME_A_VA    0x002329CCu
#define FRAME_TIME_B_VA    0x00225E24u
#define DT_CAP_VA          0x002262F8u
#define TIMING_SINK_HOLDER 0x002745B4u

typedef struct {
    uint32_t unknown_0x00;
    float    frame_time;         /* +0x04 */
    uint32_t unknown_0x08[2];
    float    step;               /* +0x10 */
    uint8_t  unknown_0x14[0x303C - 0x14];
    uint8_t  expired;            /* +0x303C */
    uint8_t  use_dt;             /* +0x303D  step by the measured dt */
    uint8_t  unknown_0x303E[2];
    uint32_t countdown;          /* +0x3040 */
} FrameTiming;
_Static_assert(offsetof(FrameTiming, step) == 0x10, "FrameTiming layout");
_Static_assert(offsetof(FrameTiming, expired) == 0x303C, "FrameTiming layout");
_Static_assert(offsetof(FrameTiming, countdown) == 0x3040, "FrameTiming layout");

/* The object *0x002745B4: a counter at +0x2C00 is reset every frame. */
typedef struct { uint8_t unknown_0x0000[0x2C00]; uint32_t counter; } TimingSink;
_Static_assert(offsetof(TimingSink, counter) == 0x2C00, "TimingSink layout");

/* 0x001049F0: set up frame timing. The frame time is one of two constants,
 * picked by the settings. The step is then min(dt, cap) when stepping by
 * dt (x87: cap unless cap > dt; NaN gives cap), otherwise 1 / frame time,
 * times the settings' multiplier when that is above 1 -- the multiplier is
 * stored over dt's stack slot first (kept). Finally the timing sink's
 * counter is reset. */
static void frame_timing_setup(FrameTiming *t, uint32_t *dt_slot)
{
    float f = *GUEST(float, lod_globals()->alternate_frame_time ? FRAME_TIME_A_VA : FRAME_TIME_B_VA);
    double step;
    t->frame_time = f;
    if (t->use_dt) {
        float cap = *GUEST(float, DT_CAP_VA), dt;
        memcpy(&dt, dt_slot, 4);
        step = (x87_compare(cap, dt) & (X87_C0 | X87_C3)) ? cap : dt;
    } else {
        int32_t n = lod_globals()->frame_multiplier;
        step = x87_round(CONST_225C28_F / (double)f);
        *dt_slot = (uint32_t)n;
        if (n > 1)
            step = x87_round(step * (double)n);
    }
    t->step = (float)step;
    GUEST(TimingSink, GUEST_U32(TIMING_SINK_HOLDER))->counter = 0;
}

void leaves_glue_frame_timing_setup(void)
{
    FrameTiming *t = GUEST(FrameTiming, g_ecx);
    bool use_dt = t->use_dt;
    frame_timing_setup(t, GUEST(uint32_t, g_esp + 4u));
    if (!use_dt)
        g_edx = GUEST_U32(LOD_GLOBALS_VA);   /* residue: the settings */
    g_eax = GUEST_U32(TIMING_SINK_HOLDER);
    guest_return(4);
}

int leaves_writes_frame_timing_setup(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 4u, 0x10);
    return leaves_add_range(out, max, n, GUEST_U32(TIMING_SINK_HOLDER) + 0x2C00u, 4);
}

/* 0x00104C00: count down when running; reaching 0 sets the expired flag.
 * The argument is unused. Returns the counter as left. */
static uint32_t countdown_3040(FrameTiming *t)
{
    if (t->countdown) {
        t->countdown--;
        if (!t->countdown)
            t->expired = 1;
    }
    return t->countdown;
}

void leaves_glue_countdown_3040(void) { g_eax = countdown_3040(GUEST(FrameTiming, g_ecx)); guest_return(4); }

int leaves_writes_ecx_303c_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x303Cu, 8); }

/* 0x00122CE0: is the global at 0x00286804 > 0 (signed)? */
#define GLOBAL_286804_VA 0x00286804u

static bool global_286804_positive(void) { return (int32_t)GUEST_U32(GLOBAL_286804_VA) > 0; }

void leaves_glue_global_286804_positive(void)
{
    g_eax = global_286804_positive();
    g_ecx = GUEST_U32(GLOBAL_286804_VA);     /* residue */
    guest_return(0);
}

/* 0x000F4810: extrapolate two segments past their ends: for x and y of
 * each, to := (to - from) t + to (SSE single). */
typedef struct {
    float a_from[4];             /* +0x00 */
    float a_to[4];               /* +0x10 */
    float b_from[4];             /* +0x20 */
    float b_to[4];               /* +0x30 */
} SegmentPair;

static void extrapolate_pairs(SegmentPair *r, float t)
{
    for (int i = 0; i < 2; i++)
        r->a_to[i] = (r->a_to[i] - r->a_from[i]) * t + r->a_to[i];
    for (int i = 0; i < 2; i++)
        r->b_to[i] = (r->b_to[i] - r->b_from[i]) * t + r->b_to[i];
}

void leaves_glue_extrapolate_pairs(void)
{
    uint32_t r = guest_arg(0);
    extrapolate_pairs(GUEST(SegmentPair, r), *GUEST(float, g_esp + 8u));
    g_eax = r;
    guest_return(8);
}

int leaves_writes_extrapolate_pairs(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, guest_arg(0) + 0x10u, 8);
    return leaves_add_range(out, max, n, guest_arg(0) + 0x30u, 8);
}

/* 0x00022230: count the three global timers at 0x00245660 down by dt (x87,
 * rounded). */
#define GLOBAL_TIMERS_VA 0x00245660u

static void global_timers_sub(double dt)
{
    float *timer = GUEST(float, GLOBAL_TIMERS_VA);
    for (int i = 0; i < 3; i++)
        timer[i] = (float)x87_round((double)timer[i] - dt);
}

void leaves_glue_global_timers_sub(void) { global_timers_sub(*GUEST(float, g_esp + 4u)); guest_return(4); }

int leaves_writes_global_timers(GuestRange *out, int max) { return leaves_add_range(out, max, 0, GLOBAL_TIMERS_VA, 12); }

/* 0x00037C60: value += the argument (x87, rounded). */
typedef struct { uint32_t unknown_0x00; float value; } Float4;                    /* +0x04 */

static void add_float_4(Float4 *o, double v) { o->value = (float)x87_round(v + o->value); }

void leaves_glue_add_float_4(void) { add_float_4(GUEST(Float4, g_ecx), *GUEST(float, g_esp + 4u)); guest_return(4); }

int leaves_writes_ecx_4_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 4u, 4); }

/* Bits of the flags of an object reached through +0x130: that block's
 * +0x30 record holds the object at its +0x1C (block +0x4C). */
typedef struct { uint32_t unknown_0x00[2]; uint32_t flags; } Flags8;              /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t object; } Block130;         /* +0x4C: Flags8 *, may be 0 */
typedef struct { uint8_t unknown_0x00[0x130]; uint32_t block; } Has130;           /* +0x130: Block130 * */
_Static_assert(offsetof(Block130, object) == 0x30 + 0x1C, "Block130 layout");
_Static_assert(offsetof(Has130, block) == 0x130, "Has130 layout");

static uint32_t flags_via_130(const Has130 *o, uint32_t *flags)
{
    uint32_t q = GUEST(const Block130, o->block)->object;
    if (q)
        *flags = GUEST(const Flags8, q)->flags;
    return q;
}

/* 0x0007E620: bit 2, or 0 when there is no object. */
static uint32_t flag_130_bit2(const Has130 *o)
{
    uint32_t flags = 0;
    return flags_via_130(o, &flags) ? (flags >> 2) & 1u : 0u;
}

void leaves_glue_flag_130_bit2(void) { g_eax = flag_130_bit2(GUEST(Has130, g_ecx)); guest_return(0); }

/* ------------------------------------------------------------ batch 11 */

/* 0x0007E650: bit 0 of the flags reached through +0x130 (batch 10), or 0
 * when there is no object. */
static uint32_t flag_130_bit0(const Has130 *o)
{
    uint32_t flags = 0;
    return flags_via_130(o, &flags) ? flags & 1u : 0u;
}

void leaves_glue_flag_130_bit0(void) { g_eax = flag_130_bit0(GUEST(Has130, g_ecx)); guest_return(0); }

/* 0x00086D60: mark a node and its children dirty: unless the owner is
 * already dirty, mark it and set this node's own dirty bit; then mark every
 * child (the count is reloaded each step) and clear the pending byte.
 * Owner and children carry the same +0x2C flag word as UpdateTarget.
 * Returns the children counted. */
enum { TARGET_DIRTY = 0x20, NODE_DIRTY = 0x08 };

typedef struct {
    uint32_t owner;              /* +0x00  UpdateTarget * */
    uint8_t  unknown_0x04[0x14];
    int32_t  child_count;        /* +0x18 */
    uint32_t unknown_0x1C;
    uint32_t children;           /* +0x20  UpdateTarget *[child_count] */
    uint8_t  unknown_0x24[0x28];
    uint32_t flags;              /* +0x4C */
    uint8_t  unknown_0x50[0x14];
    uint8_t  pending;            /* +0x64 */
} DirtyNode;
_Static_assert(offsetof(DirtyNode, child_count) == 0x18, "DirtyNode layout");
_Static_assert(offsetof(DirtyNode, children) == 0x20, "DirtyNode layout");
_Static_assert(offsetof(DirtyNode, flags) == 0x4C, "DirtyNode layout");
_Static_assert(offsetof(DirtyNode, pending) == 0x64, "DirtyNode layout");

static int32_t mark_dirty_tree(DirtyNode *node)
{
    UpdateTarget *owner = GUEST(UpdateTarget, node->owner);
    int32_t i;
    if (!(owner->flags & TARGET_DIRTY)) {
        owner->flags |= TARGET_DIRTY;
        node->flags |= NODE_DIRTY;
    }
    for (i = 0; i < node->child_count; i++)
        GUEST(UpdateTarget, GUEST(const uint32_t, node->children)[i])->flags |= TARGET_DIRTY;
    node->pending = 0;
    return i;
}

void leaves_glue_mark_dirty_tree(void)
{
    DirtyNode *node = GUEST(DirtyNode, g_ecx);
    g_eax = (uint32_t)mark_dirty_tree(node);
    g_edx = (uint32_t)node->child_count;     /* residue */
    guest_return(0);
}

int leaves_writes_mark_dirty_tree(GuestRange *out, int max)
{
    int32_t n = (int32_t)GUEST_U32(g_ecx + 0x18u);
    int k;
    if (n > 3)
        return -1;
    k = leaves_add_range(out, max, 0, GUEST_U32(g_ecx) + 0x2Cu, 4);
    k = leaves_add_range(out, max, k, g_ecx + 0x4Cu, 0x19);          /* +0x4C .. +0x64 */
    for (int32_t i = 0; i < n; i++)
        k = leaves_add_range(out, max, k, GUEST_U32(GUEST_U32(g_ecx + 0x20u) + 4u * (uint32_t)i) + 0x2Cu, 4);
    return k;
}

/* 0x0009D320: grow a value toward its limit while it is below it and not
 * held: value := clamp(dt * rate + value, 0.0, limit) (0.0 is the constant
 * 0x00225C20; at or below it, or NaN, gives it; above the limit gives the
 * limit). The limit is stored over dt's stack slot first (kept). x87,
 * rounded. "Below" is an x87 compare, so NaN counts.
 *
 * The result says which way it went; *status is the status word the
 * original leaves in ax (the first compare's at the limit, the last one's,
 * taken with the value pushed, after growing). */
typedef struct {
    uint32_t unknown_0x00;
    float    rate;               /* +0x04 */
    float    value;              /* +0x08 */
    float    limit;              /* +0x0C */
    uint32_t hold;               /* +0x10 */
} Grower;

typedef enum { GROW_AT_LIMIT, GROW_HELD, GROW_GREW } GrowResult;

static GrowResult grow_to_limit(Grower *g, uint32_t *dt_slot, uint16_t *status)
{
    uint16_t cc = x87_compare(g->value, g->limit);
    float dt;
    double v;
    *status = x87_status_word();
    if (!(cc & X87_C0))
        return GROW_AT_LIMIT;
    if (g->hold)
        return GROW_HELD;
    memcpy(&dt, dt_slot, 4);
    v = x87_round(x87_round((double)dt * g->rate) + g->value);
    memcpy(dt_slot, &g->limit, 4);
    if ((x87_compare(CONST_225C20_F, v) & (X87_C0 | X87_C2)) != X87_C0)
        v = CONST_225C20_F;
    guest_push_st0(v);
    cc = x87_compare(v, g->limit);
    *status = x87_status_word();
    guest_pop_st0();
    if (!(cc & (X87_C0 | X87_C3)))
        v = g->limit;
    g->value = (float)v;
    return GROW_GREW;
}

void leaves_glue_grow_to_limit(void)
{
    Grower *g = GUEST(Grower, g_ecx);
    uint16_t sw;
    uint32_t limit_bits;
    switch (grow_to_limit(g, GUEST(uint32_t, g_esp + 4u), &sw)) {
    case GROW_AT_LIMIT:
        g_eax = (g_eax & 0xFFFF0000u) | sw;
        break;
    case GROW_HELD:
        g_eax = g->hold;
        break;
    case GROW_GREW:
        memcpy(&limit_bits, &g->limit, 4);
        g_eax = (limit_bits & 0xFFFF0000u) | sw;
        break;
    }
    guest_return(4);
}

int leaves_writes_ecx_8_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 8u, 4); }

/* 0x000D3CC0: clear a pending flag: when it is set, clear it, and tell the
 * target (if any): its state loses bit 8 and gains bit 2. Returns whether
 * the flag was set. */
enum { PENDING_FLAG = 0x02, TARGET_STATE_CLEAR = 0x0100, TARGET_STATE_SET = 0x0004 };

typedef struct { uint8_t unknown_0x00[0x46]; uint16_t state; } PendingTarget;     /* +0x46 */
/* The class with the vtable at 0x0023360C (constructed by construct_23360c,
 * batch 20). */
typedef struct {
    uint32_t vtable;
    uint32_t target;             /* +0x04  PendingTarget *, may be 0 */
    uint8_t  unknown_0x08[0x18];
    uint32_t field_0x20;         /* +0x20 */
    uint32_t field_0x24;         /* +0x24 */
    uint32_t field_0x28;         /* +0x28 */
    uint32_t field_0x2C;         /* +0x2C */
    uint32_t field_0x30;         /* +0x30 */
    uint8_t  unknown_0x34[0x4C];
    uint8_t  flags;              /* +0x80 */
} Pending;
_Static_assert(offsetof(Pending, field_0x30) == 0x30, "Pending layout");
_Static_assert(offsetof(PendingTarget, state) == 0x46, "PendingTarget layout");
_Static_assert(offsetof(Pending, flags) == 0x80, "Pending layout");

static bool clear_pending_80(Pending *p)
{
    if (!(p->flags & PENDING_FLAG))
        return false;
    p->flags &= (uint8_t)~PENDING_FLAG;
    if (p->target) {
        PendingTarget *t = GUEST(PendingTarget, p->target);
        t->state = (uint16_t)((t->state & ~TARGET_STATE_CLEAR) | TARGET_STATE_SET);
    }
    return true;
}

void leaves_glue_clear_pending_80(void)
{
    Pending *p = GUEST(Pending, g_ecx);
    bool was = clear_pending_80(p);
    g_eax = (g_eax & ~0xFFu) | p->flags;     /* residue: the flags, the target, its state */
    if (was) {
        g_ecx = p->target;
        if (p->target)
            g_eax = GUEST(const PendingTarget, p->target)->state;
    }
    guest_return(0);
}

int leaves_writes_clear_pending_80(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x80u, 1);
    if (GUEST_U32(g_ecx + 4u))
        n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 4u) + 0x46u, 2);
    return n;
}

/* 0x001115C0: a checked downcast: the object itself if its type id is
 * 0xF4934FF7, else 0 (also 0 for null). */
#define TYPE_F4934FF7 0xF4934FF7u

typedef struct { uint32_t vtable; uint32_t type_id; } TypedObject;                 /* +0x04 */

static uint32_t as_type_f4934ff7(uint32_t obj)
{
    return obj && GUEST(const TypedObject, obj)->type_id == TYPE_F4934FF7 ? obj : 0u;
}

void leaves_glue_as_type_f4934ff7(void) { g_eax = as_type_f4934ff7(g_ecx); guest_return(0); }

/* 0x0009DDF0: find the entry with the key in a list of entries (circular,
 * through a sentinel). Returns the entry or 0. */
typedef struct { uint32_t next, prev, entry; } EntryNode;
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

void leaves_glue_list_10_find_3c(void)
{
    uint32_t self = g_ecx;
    g_eax = list_10_find_3c(self, guest_arg(0));
    g_edx = self + (uint32_t)offsetof(EntryList, next);     /* residue: the sentinel */
    guest_return(4);
}

/* 0x0004C3F0 / 0x0004C450: for objects of certain kinds, set one of two
 * values of the target to k * v (x87, rounded), k = the constant at
 * 0x002262E8 when the matching flag of the owner's settings block is set,
 * else 1.0. Returns whether the kind matched. */
#define SCALE_ALT_VA 0x002262E8u

typedef struct { uint8_t unknown_0x00[0x50]; uint8_t alt_10, alt_0c; } ScaleSettings;   /* +0x50, +0x51 */
typedef struct { uint8_t unknown_0x00[0x12C]; uint32_t settings; } ScaleOwner;          /* +0x12C */
typedef struct { uint8_t unknown_0x00[0x0C]; float value_0c, value_10; } ScaleTarget;   /* +0x0C, +0x10 */
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t owner;              /* +0x3C  ScaleOwner * */
    uint8_t  unknown_0x40[0x50];
    uint32_t kind;               /* +0x90  IdObject * */
    uint8_t  unknown_0x94[0x260 - 0x94];
    uint32_t target;             /* +0x260 ScaleTarget * */
} KindScaled;
_Static_assert(offsetof(ScaleSettings, alt_0c) == 0x51, "ScaleSettings layout");
_Static_assert(offsetof(ScaleOwner, settings) == 0x12C, "ScaleOwner layout");
_Static_assert(offsetof(ScaleTarget, value_10) == 0x10, "ScaleTarget layout");
_Static_assert(offsetof(KindScaled, kind) == 0x90, "KindScaled layout");
_Static_assert(offsetof(KindScaled, target) == 0x260, "KindScaled layout");

typedef enum { SCALE_VALUE_10, SCALE_VALUE_0C } ScaleSlot;

static uint32_t kind_id(const KindScaled *o) { return GUEST(const IdObject, o->kind)->id; }

static bool scale_by_kind(const KindScaled *o, const uint32_t *ids, unsigned n, ScaleSlot slot, double v)
{
    const ScaleSettings *s;
    ScaleTarget *t;
    float k;
    if (!id_in_set(kind_id(o), ids, n))
        return false;
    s = GUEST(const ScaleSettings, GUEST(const ScaleOwner, o->owner)->settings);
    t = GUEST(ScaleTarget, o->target);
    k = (slot == SCALE_VALUE_10 ? s->alt_10 : s->alt_0c) ? *GUEST(float, SCALE_ALT_VA) : CONST_225C28_F;
    *(slot == SCALE_VALUE_10 ? &t->value_10 : &t->value_0c) = (float)x87_round((double)k * v);
    return true;
}

static void glue_scale_by_kind(const uint32_t *ids, unsigned n, ScaleSlot slot)
{
    const KindScaled *o = GUEST(KindScaled, g_ecx);
    if (scale_by_kind(o, ids, n, slot, *GUEST(float, g_esp + 4u))) {
        g_ecx = o->target;                   /* residue: the target, the settings block */
        g_eax = GUEST(const ScaleOwner, o->owner)->settings;
    } else {
        g_eax = kind_id(o);
    }
    guest_return(4);
}

void leaves_glue_scale_by_kind_10(void)
{
    static const uint32_t ids[] = { 0x40FA971Au, 0xD752CEF6u };
    glue_scale_by_kind(ids, 2, SCALE_VALUE_10);
}

void leaves_glue_scale_by_kind_0c(void)
{
    static const uint32_t ids[] = { 0x40FA971Au, 0x3CF925FCu, 0xD752CEF6u };
    glue_scale_by_kind(ids, 3, SCALE_VALUE_0C);
}

int leaves_writes_scale_by_kind(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(g_ecx + 0x260u) + 0x0Cu, 8);
}

/* 0x0005A600: the value of the entry after the current one, in a table of
 * 24-byte entries that starts at the object *0x00248090 itself (its current
 * index at +0x4D8 overlaps the table's later entries). ST0. */
#define TABLE_248090_HOLDER 0x00248090u

typedef struct { float value; uint32_t unknown_0x04[5]; } Entry24;
typedef struct { uint8_t unknown_0x000[0x4D8]; uint32_t current; } Table248090;  /* +0x4D8 */
_Static_assert(sizeof(Entry24) == 24, "Entry24 size");
_Static_assert(offsetof(Table248090, current) == 0x4D8, "Table248090 layout");

static float table_248090_next_float(uint32_t table_va)
{
    uint32_t next = GUEST(const Table248090, table_va)->current + 1u;
    return GUEST(const Entry24, table_va)[next].value;
}

void leaves_glue_table_248090_next_float(void)
{
    uint32_t table = GUEST_U32(TABLE_248090_HOLDER);
    double r = table_248090_next_float(table);
    g_ecx = table;                           /* residue: the table, the next index * 3 */
    g_eax = (GUEST(const Table248090, table)->current + 1u) * 3u;
    guest_return(0);
    guest_return_st0(r);
}

/* ------------------------------------------------------------ batch 12 */

/* 0x0006BD30: the object *0x0024883C watches, when that object's child has
 * its active byte set; else 0. */
#define WATCHER_HOLDER 0x0024883Cu

typedef struct { uint8_t unknown_0x00[0xC8]; uint8_t active; } WatchedChild;      /* +0xC8 */
typedef struct { uint32_t unknown_0x00; uint32_t child; } WatchedObject;          /* +0x04: WatchedChild * */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t watched; } Watcher;         /* +0x3C: WatchedObject *, may be 0 */
_Static_assert(offsetof(WatchedChild, active) == 0xC8, "WatchedChild layout");
_Static_assert(offsetof(Watcher, watched) == 0x3C, "Watcher layout");

static const Watcher *watcher(void) { return GUEST(const Watcher, GUEST_U32(WATCHER_HOLDER)); }

static uint32_t active_object_3c(void)
{
    uint32_t o = watcher()->watched;
    if (o && !GUEST(const WatchedChild, GUEST(const WatchedObject, o)->child)->active)
        return 0;
    return o;
}

void leaves_glue_active_object_3c(void)
{
    uint32_t o = watcher()->watched;
    g_eax = active_object_3c();
    if (o)
        g_ecx = GUEST(const WatchedObject, o)->child;     /* residue */
    guest_return(0);
}

/* 0x000817D0: the id of the object reached through +0x130 (batch 10). No
 * null check. */
static uint32_t block_130_4c_first(const Has130 *o)
{
    return GUEST(const IdObject, GUEST(const Block130, o->block)->object)->id;
}

void leaves_glue_block_130_4c_first(void)
{
    const Has130 *o = GUEST(Has130, g_ecx);
    g_eax = block_130_4c_first(o);
    g_ecx = GUEST(const Block130, o->block)->object;      /* residue */
    guest_return(0);
}

/* The head of a Record248 seen as rows: 20-byte rows from +0x10, a float
 * first. Another view of the same record. */
typedef struct { float value; uint32_t unknown_0x04[4]; } Record248Row;
typedef struct { uint8_t unknown_0x00[0x10]; Record248Row row[28]; } Record248Rows;
_Static_assert(sizeof(Record248Row) == 20, "Record248Row size");
_Static_assert(sizeof(Record248Rows) <= sizeof(Record248), "Record248Rows fits");

/* 0x000FF160: the value of row i of this one's record. ST0. */
static float record_248_float_10(uint32_t index, uint32_t i)
{
    return GUEST(const Record248Rows, record_248_address(index))->row[i].value;
}

void leaves_glue_record_248_float_10(void)
{
    uint32_t i = guest_arg(0), index = GUEST_U32(g_ecx);
    double r = record_248_float_10(index, i);
    g_eax = i;                           /* residue: i, i * 5, the record */
    g_edx = i * 5u;
    g_ecx = record_248_address(index);
    guest_return(4);
    guest_return_st0(r);
}

/* 0x00012060: the address of the object embedded at +0xBC, or 0 for null. */
#define EMBEDDED_BC_OFFSET 0xBCu

static uint32_t addr_bc_or_null(uint32_t obj) { return obj ? obj + EMBEDDED_BC_OFFSET : 0u; }

void leaves_glue_addr_bc_or_null(void) { g_eax = addr_bc_or_null(g_ecx); guest_return(0); }

/* 0x0001A840: the id of the object at +0x20, or 0 when there is none. */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t object; } Object20;          /* +0x20: IdObject *, may be 0 */
_Static_assert(offsetof(Object20, object) == 0x20, "Object20 layout");

static uint32_t field_20_first(const Object20 *o) { return o->object ? GUEST(const IdObject, o->object)->id : 0u; }

void leaves_glue_field_20_first(void) { g_eax = field_20_first(GUEST(Object20, g_ecx)); guest_return(0); }

/* The world's two bump arenas (types/globals.h). */
static uint32_t arena_a_va(void) { return world_va() + (uint32_t)offsetof(World, arena_a); }
static uint32_t arena_b_va(void) { return world_va() + (uint32_t)offsetof(World, arena_b); }

/* 0x00111460: the offset of a pointer within the first arena. */
static uint32_t arena_offset(uint32_t p) { return p - arena_a_va(); }

void leaves_glue_arena_offset(void) { g_eax = arena_offset(g_ecx); guest_return(0); }

/* Allocate size bytes: the size goes in a dword at the fill level, the
 * level moves past it and the space, and the space is returned. */
static uint32_t arena_alloc(uint32_t data_va, uint32_t *level, uint32_t size)
{
    uint32_t header = data_va + *level;
    GUEST_U32(header) = size;
    *level += size + 4u;
    return header + 4u;
}

static void glue_arena_alloc(uint32_t data_va, uint32_t *level)
{
    uint32_t size = g_ecx;
    g_eax = arena_alloc(data_va, level, size);
    g_ecx = size + 4u;                   /* residue: the step, the header */
    g_edx = g_eax - 4u;
    guest_return(0);
}

/* 0x00111470 / 0x001114D0: allocate ecx bytes from the first / second
 * arena. */
void leaves_glue_arena_alloc_a(void) { glue_arena_alloc(arena_a_va(), &world()->arena_a.level); }
void leaves_glue_arena_alloc_b(void) { glue_arena_alloc(arena_b_va(), &world()->arena_b.level); }

static int writes_arena_alloc(GuestRange *out, int max, uint32_t data_va, uint32_t level_va)
{
    int n = leaves_add_range(out, max, 0, data_va + GUEST_U32(level_va), 4);
    return leaves_add_range(out, max, n, level_va, 4);
}

int leaves_writes_arena_alloc_a(GuestRange *out, int max)
{
    return writes_arena_alloc(out, max, arena_a_va(), arena_a_va() + 0x2000u);
}

int leaves_writes_arena_alloc_b(GuestRange *out, int max)
{
    return writes_arena_alloc(out, max, arena_b_va(), arena_b_va() + 0x1000u);
}

/* Something with an extent of its own, or one taken from its owner when
 * bit 0 of its flags says so. */
enum { EXTENT_FROM_OWNER = 0x01 };

typedef struct {
    uint8_t  unknown_0x00[0x68];
    uint32_t extent[2];          /* +0x68  floats, copied as bits */
    uint8_t  unknown_0x70[8];
    uint32_t extent_78[2];       /* +0x78 */
} ExtentOwner;
typedef struct {
    uint32_t unknown_0x00[2];
    uint32_t owner;              /* +0x08  ExtentOwner *, may be 0 */
    uint8_t  unknown_0x0C[0x50];
    uint8_t  flags;              /* +0x5C */
} HasExtent;
_Static_assert(offsetof(ExtentOwner, extent_78) == 0x78, "ExtentOwner layout");
_Static_assert(offsetof(HasExtent, flags) == 0x5C, "HasExtent layout");

static const ExtentOwner *extent_owner(const HasExtent *o)
{
    return (o->flags & EXTENT_FROM_OWNER) && o->owner ? GUEST(const ExtentOwner, o->owner) : NULL;
}

/* 0x000F8870: out := the owner's extent, else the global limits at
 * 0x00285D50/54. Returns whether the owner's was used. */
static bool get_extent(const HasExtent *o, uint32_t *out)
{
    const ExtentOwner *owner = extent_owner(o);
    if (owner) {
        out[0] = owner->extent[0];
        out[1] = owner->extent[1];
        return true;
    }
    out[0] = GUEST_U32(LIMIT_X_VA);
    out[1] = GUEST_U32(LIMIT_Y_VA);
    return false;
}

/* The glue of both: eax = the second dword (edx the first, ecx = out) when
 * the owner's was used, else out. */
static void glue_extent_result(bool from_owner, uint32_t out)
{
    if (from_owner) {
        g_edx = GUEST_U32(out);
        g_eax = GUEST_U32(out + 4u);
        g_ecx = out;
    } else {
        g_eax = out;
    }
    guest_return(4);
}

void leaves_glue_get_extent(void)
{
    uint32_t out = guest_arg(0);
    glue_extent_result(get_extent(GUEST(HasExtent, g_ecx), GUEST(uint32_t, out)), out);
}

int leaves_writes_arg0_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 8); }

/* ------------------------------------------------------------ batch 13 */

/* 0x000F88B0: out := the owner's second extent, else (0.0, 0.0). Returns
 * whether the owner's was used. */
static bool get_extent_78(const HasExtent *o, uint32_t *out)
{
    const ExtentOwner *owner = extent_owner(o);
    out[0] = owner ? owner->extent_78[0] : 0u;
    out[1] = owner ? owner->extent_78[1] : 0u;
    return owner != NULL;
}

void leaves_glue_get_extent_78(void)
{
    uint32_t out = guest_arg(0);
    glue_extent_result(get_extent_78(GUEST(HasExtent, g_ecx), GUEST(uint32_t, out)), out);
}

/* 0x000E5A40: set a 2D scale in the upper two rows of a 3x4 matrix: (sx,
 * sy) from the argument when the flag says so, otherwise both 1.0. The z
 * column (+0x28, +0x38) is not touched. Returns whether the argument was
 * used. */
enum { SCALE_FROM_ARGUMENT = 0x800000 };

typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t row[2][4];          /* +0x20  floats, as bits */
    uint8_t  unknown_0x40[0x3C];
    uint32_t flags;              /* +0x7C */
} Scale2D;
_Static_assert(offsetof(Scale2D, row) == 0x20, "Scale2D layout");
_Static_assert(offsetof(Scale2D, flags) == 0x7C, "Scale2D layout");

static bool set_scale_2d(Scale2D *m, const uint32_t *scale)
{
    bool from_arg = (m->flags & SCALE_FROM_ARGUMENT) != 0;
    uint32_t sx = from_arg ? scale[0] : GUEST_U32(CONST_ONE_VA);
    uint32_t sy = from_arg ? scale[1] : GUEST_U32(CONST_ONE_VA);
    m->row[0][0] = sx;
    m->row[0][1] = 0;
    m->row[0][3] = 0;
    m->row[1][0] = 0;
    m->row[1][1] = sy;
    m->row[1][3] = 0;
    return from_arg;
}

void leaves_glue_set_scale_2d(void)
{
    const uint32_t *scale = GUEST(const uint32_t, guest_arg(0));
    if (set_scale_2d(GUEST(Scale2D, g_ecx), scale)) {
        g_edx = scale[0];                /* residue: sx, sy */
        g_eax = scale[1];
    }
    guest_return(4);
}

int leaves_writes_ecx_20_20(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x20u, 0x20); }

/* An open-addressing map of {key, value} pairs with a parallel array of
 * slot flags (nonzero = free). */
typedef struct {
    uint32_t mask;               /* +0x00  size - 1 */
    uint32_t entries;            /* +0x04  KeyValuePair[mask + 1] */
    uint32_t free;               /* +0x08  uint32_t[mask + 1] */
    uint32_t count;              /* +0x0C */
} OpenMap;

/* The first free slot from key & mask, probing linearly (no full check). */
static uint32_t map_probe_free(const OpenMap *map, uint32_t key)
{
    const uint32_t *free = GUEST(const uint32_t, map->free);
    uint32_t h = key & map->mask;
    while (free[h] == 0)
        h = (h + 1u) & map->mask;
    return h;
}

/* 0x00110270: insert: take the free slot, count it, and fill the entry --
 * unless the entry's address is null. Returns the entry's address. */
static uint32_t map_insert(OpenMap *map, uint32_t key, uint32_t value)
{
    uint32_t h = map_probe_free(map, key), e;
    map->count++;
    GUEST(uint32_t, map->free)[h] = 0;
    e = map->entries + h * (uint32_t)sizeof(KeyValuePair);
    if (e) {
        GUEST(KeyValuePair, e)->value = value;
        GUEST(KeyValuePair, e)->key = key;
    }
    return e;
}

void leaves_glue_map_insert(void)
{
    uint32_t out = guest_arg(0), key = GUEST_U32(guest_arg(1));
    uint32_t e = map_insert(GUEST(OpenMap, g_ecx), key, guest_arg(2));
    GUEST_U32(out) = e;
    if (e)
        g_edx = key;                     /* residue */
    g_ecx = e;
    g_eax = out;
    guest_return(12);
}

int leaves_writes_map_insert(GuestRange *out, int max)
{
    const OpenMap *map = GUEST(const OpenMap, g_ecx);
    uint32_t h = map_probe_free(map, GUEST_U32(guest_arg(1)));
    int n = leaves_add_range(out, max, 0, g_ecx + 0x0Cu, 4);
    n = leaves_add_range(out, max, n, map->free + h * 4u, 4);
    n = leaves_add_range(out, max, n, map->entries + h * 8u, 8);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x000DB950: is the value among the four in the list, a -1 ending it
 * early? *last = the last one read (left in eax under the answer). */
typedef struct { uint8_t unknown_0x000[0xBE8]; uint32_t list[4]; } List4BE8;     /* +0xBE8 */
_Static_assert(offsetof(List4BE8, list) == 0xBE8, "List4BE8 layout");

static bool in_list4_be8(const List4BE8 *o, uint32_t key, uint32_t *last)
{
    for (int i = 0; i < 4; i++) {
        *last = o->list[i];
        if (o->list[i] == key)
            return true;
        if (o->list[i] == 0xFFFFFFFFu)
            return false;
    }
    return false;
}

void leaves_glue_in_list4_be8(void)
{
    uint32_t last = g_eax;
    bool hit = in_list4_be8(GUEST(List4BE8, g_ecx), guest_arg(0), &last);
    g_eax = (last & ~0xFFu) | hit;
    guest_return(4);
}

/* 0x000B9BC0: memcpy, cdecl: n / 4 dwords forward, then the n % 4 bytes.
 * Returns n. */
static uint32_t memcpy_cdecl(uint32_t dst, uint32_t src, uint32_t n)
{
    uint32_t *d = GUEST(uint32_t, dst);
    const uint32_t *s = GUEST(const uint32_t, src);
    uint32_t words = n / 4u;
    for (uint32_t i = 0; i < words; i++)
        d[i] = s[i];
    uint8_t *db = (uint8_t *)(d + words);
    const uint8_t *sb = (const uint8_t *)(s + words);
    for (uint32_t i = 0; i < (n & 3u); i++)
        db[i] = sb[i];
    return n;
}

void leaves_glue_memcpy_cdecl(void)
{
    g_eax = memcpy_cdecl(guest_arg(0), guest_arg(1), guest_arg(2));
    g_ecx = 0;                           /* residue: rep movsd's count */
    guest_return(0);
}

int leaves_writes_memcpy_cdecl(GuestRange *out, int max)
{
    uint32_t n = guest_arg(2);
    if (n > 7u * 512u)
        return -1;
    return leaves_add_range(out, max, 0, guest_arg(0), n);
}

/* 0x000D2A00: is +0x08 nonzero? */
static bool nonzero_08(const Value8 *o) { return o->value != 0; }

void leaves_glue_nonzero_08(void)
{
    const Value8 *o = GUEST(Value8, g_ecx);
    g_eax = nonzero_08(o);
    g_edx = (uint32_t)o->value;          /* residue */
    guest_return(0);
}

/* 0x000D99A0: take n bytes from a span [lo, hi): from the bottom (returns
 * the old lo) or from the top (returns the new hi); 0 when n exceeds what
 * is left. */
typedef struct { uint32_t unknown_0x00[2]; uint32_t lo, hi; } Span8;              /* +0x08, +0x0C */

static uint32_t span_take(Span8 *s, uint32_t n, bool from_bottom)
{
    uint32_t r;
    if (n > s->hi - s->lo)
        return 0;
    if (from_bottom) {
        r = s->lo;
        s->lo += n;
    } else {
        s->hi -= n;
        r = s->hi;
    }
    return r;
}

void leaves_glue_span_take(void)
{
    Span8 *s = GUEST(Span8, g_ecx);
    uint32_t n = guest_arg(0), lo = s->lo, hi = s->hi;
    bool from_bottom = *GUEST(uint8_t, g_esp + 8u) != 0;
    g_eax = span_take(s, n, from_bottom);
    g_edx = (n <= hi - lo && from_bottom) ? lo + n : hi;     /* residue */
    guest_return(8);
}

/* 0x000D81A0: the length of the context owner's range (types/globals.h). */
static uint32_t global_250a9c_span(void)
{
    const ContextStack *c = context_stack();
    return c->range_end - c->range_start;
}

void leaves_glue_global_250a9c_span(void)
{
    g_eax = global_250a9c_span();
    g_ecx = context_owner();             /* residue */
    guest_return(0);
}

/* 0x00016890: this := (x, 0, 0, 0), x copied as bits. */
static void set_x_only(Vec4Bits *v, uint32_t x)
{
    v->v[0] = x;
    v->v[1] = 0;
    v->v[2] = 0;
    v->v[3] = 0;
}

void leaves_glue_set_x_only(void)
{
    uint32_t x = guest_arg(0);
    set_x_only(GUEST(Vec4Bits, g_ecx), x);
    g_eax = g_ecx;
    g_ecx = x;                           /* residue */
    guest_return(4);
}

int leaves_writes_ecx_8_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 8u, 8); }

/* ------------------------------------------------------------ batch 14 */

/* 0x00181250: *out (byte) := current != previous + 1, i.e. "the index did
 * not just advance by one". */
typedef struct { uint32_t unknown_0x00[3]; uint32_t current, previous; } IndexPair;   /* +0x0C, +0x10 */

static bool not_next_index(const IndexPair *o) { return o->current != o->previous + 1u; }

void leaves_glue_not_next_index(void)
{
    const IndexPair *o = GUEST(IndexPair, g_ecx);
    uint32_t out = guest_arg(0);
    bool r = not_next_index(o);
    *GUEST(uint8_t, out) = r;
    g_edx = o->current;                  /* residue: current; the answer in cl */
    g_ecx = (g_ecx & ~0xFFu) | r;
    g_eax = out;
    guest_return(4);
}

/* 0x000667E0 */
void leaves_glue_is_one_of_three_ids(void)
{
    static const uint32_t ids[] = { 0xDB41E9CFu, 0x87995035u, 0x3DE32CEDu };
    glue_id_in_set(ids, 3);
}

/* A counted stack of dwords whose count is its own slot 0: the top is
 * slot[count], or 0 when empty. */
static uint32_t counted_stack_top(const uint32_t *slot) { return slot[0] ? slot[slot[0]] : 0u; }

/* 0x000FD780: the top of the counted stack at 0x00285DD0. */
#define DWORD_STACK_DD0_VA 0x00285DD0u

void leaves_glue_dword_stack_dd0_top(void)
{
    g_eax = counted_stack_top(GUEST(const uint32_t, DWORD_STACK_DD0_VA));
    guest_return(0);
}

/* 0x000F8110: read n bits from a bit stream, least significant first. A
 * zero mask means "next byte": the pointer advances and the mask restarts
 * at 1. Returns them as an integer, the first bit lowest. */
typedef struct {
    uint32_t byte;               /* +0x00  uint8_t * */
    uint8_t  mask;               /* +0x04  the next bit to read */
} BitStream;

static uint32_t bitstream_read(BitStream *s, uint32_t n)
{
    uint32_t r = 0, w = 1;
    for (; n; n--, w <<= 1) {
        uint8_t m;
        if (!s->mask) {
            s->byte++;
            s->mask = 1;
        }
        m = s->mask;
        s->mask = (uint8_t)(m << 1);
        if (*GUEST(uint8_t, s->byte) & m)
            r |= w;
    }
    return r;
}

void leaves_glue_bitstream_read(void) { g_eax = bitstream_read(GUEST(BitStream, g_ecx), guest_arg(0)); guest_return(4); }

int leaves_writes_ecx_5(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 5); }

/* 0x000B8080 / 0x000B80D0: zero a 16-byte vector. */
static void zero16(Vec4Bits *v) { memset(v, 0, sizeof *v); }

/* 0x000B8080: argument 0 is unused. */
void leaves_glue_zero16_arg1(void)
{
    uint32_t p = guest_arg(1);
    zero16(GUEST(Vec4Bits, p));
    g_eax = p;
    guest_return(8);
}

int leaves_writes_arg1_16b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(1), 16); }

/* 0x000B80A0: zero count 16-byte vectors: the first by a store, the rest by
 * a dword copy from 16 bytes behind (rep movsd of (count - 1) * 4 dwords,
 * the count masked to 28 bits as the original shifts it). Argument 0 is
 * unused. */
static void zero_vectors(uint32_t *d, int32_t count)
{
    uint32_t n;
    if (count - 1 < 0)
        return;
    n = ((uint32_t)(count - 1) & 0x0FFFFFFFu) << 2;
    memset(d, 0, 16);
    for (uint32_t i = 0; i < n; i++)
        d[4 + i] = d[i];
}

void leaves_glue_zero_vectors(void)
{
    int32_t count = (int32_t)guest_arg(1);
    zero_vectors(GUEST(uint32_t, guest_arg(2)), count);
    g_ecx = count - 1 < 0 ? (uint32_t)(count - 1) : 0u;     /* residue: rep's count */
    guest_return(12);
}

int leaves_writes_zero_vectors(GuestRange *out, int max)
{
    int32_t c = (int32_t)guest_arg(1);
    if (c <= 0)
        return 0;
    if (c > 7 * 32)
        return -1;
    return leaves_add_range(out, max, 0, guest_arg(2), (uint32_t)c * 16u);
}

void leaves_glue_zero16(void)
{
    uint32_t p = guest_arg(0);
    zero16(GUEST(Vec4Bits, p));
    g_eax = p;
    guest_return(4);
}

int leaves_writes_arg0_16b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 16); }

/* An intrusive doubly linked list through a sentinel: each item carries a
 * link {next, prev, item} at the list's link offset. */
typedef struct {
    uint32_t next, prev;         /* +0x00, +0x04: the sentinel (prev = tail) */
    uint32_t unknown_0x08;
    uint32_t link_offset;        /* +0x0C */
    uint32_t count;              /* +0x10 */
} IntrusiveList;
typedef struct { uint32_t next, prev, item; } IntrusiveLink;

/* Link an item at the tail. The link's own fields are skipped when its
 * address is 0. Returns the old tail. */
static uint32_t intrusive_append(uint32_t list_va, uint32_t item)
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

/* 0x000DE520: activate a node. A node waiting (state 0) is linked into the
 * active list and becomes active (state 2); waiting and active nodes are
 * then stamped with the activator's stamp. Other states are left alone.
 * Returns the state the node was in. */
enum { NODE_STATE_SHIFT = 1, NODE_STATE_MASK = 0x1F, NODE_WAITING = 0, NODE_ACTIVE = 2 };

typedef struct {
    uint8_t  unknown_0x00[0x12];
    uint16_t state_word;         /* +0x12  state in bits 1-5 */
    uint8_t  unknown_0x14[4];
    uint32_t stamp;              /* +0x18 */
} ActivatedNode;
typedef struct {
    uint8_t       unknown_0x00[0x28];
    uint32_t      stamp;         /* +0x28 */
    uint8_t       unknown_0x2C[0x2C];
    IntrusiveList active;        /* +0x58 */
} Activator;
_Static_assert(offsetof(ActivatedNode, stamp) == 0x18, "ActivatedNode layout");
_Static_assert(offsetof(Activator, active) == 0x58, "Activator layout");
_Static_assert(offsetof(Activator, active.count) == 0x68, "Activator layout");

static uint32_t node_state(const ActivatedNode *n) { return ((uint32_t)n->state_word >> NODE_STATE_SHIFT) & NODE_STATE_MASK; }

static uint32_t node_activate(Activator *a, uint32_t a_va, uint32_t node_va)
{
    ActivatedNode *node = GUEST(ActivatedNode, node_va);
    uint32_t state = node_state(node);
    if (state == NODE_WAITING) {
        intrusive_append(a_va + (uint32_t)offsetof(Activator, active), node_va);
        node->state_word = (uint16_t)((node->state_word & ~(NODE_STATE_MASK << NODE_STATE_SHIFT))
                                      | (NODE_ACTIVE << NODE_STATE_SHIFT));
    }
    if (state == NODE_WAITING || state == NODE_ACTIVE)
        node->stamp = a->stamp;
    return state;
}

void leaves_glue_node_activate(void)
{
    uint32_t self = g_ecx, node = guest_arg(0);
    Activator *a = GUEST(Activator, self);
    uint32_t state = node_activate(a, self, node);
    switch (state) {                     /* residue */
    case NODE_WAITING:
        g_eax = GUEST(const ActivatedNode, node)->state_word;
        g_edx = self + (uint32_t)offsetof(Activator, active);
        g_ecx = a->stamp;
        break;
    case NODE_ACTIVE:
        g_eax = 0;
        g_ecx = a->stamp;
        break;
    default:
        g_eax = state - 2u;
        break;
    }
    guest_return(4);
}

int leaves_writes_node_activate(GuestRange *out, int max)
{
    uint32_t node = guest_arg(0), k = ((uint32_t)*GUEST(uint8_t, node + 0x12u) >> 1) & 0x1Fu;
    int n;
    if (k != 0 && k != 2)
        return 0;
    n = leaves_add_range(out, max, 0, node + 0x12u, 10);         /* +0x12 .. +0x1B */
    if (k == 0) {
        uint32_t e = GUEST_U32(g_ecx + 0x64u) + node;
        if (e)
            n = leaves_add_range(out, max, n, e, 12);
        n = leaves_add_range(out, max, n, g_ecx + 0x5Cu, 0x10);  /* +0x5C .. +0x6B */
        n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 0x5Cu), 4);
    }
    return n;
}

/* ------------------------------------------------------------ batch 15 */

/* 0x000CB880: erase [first, last) (element addresses) from an array of
 * 16-bit values: move the tail down one value at a time (data reloaded
 * every step), count -= removed. Element counts come from byte differences
 * shifted right arithmetically, as the original computes them. Returns the
 * new count. */
typedef struct {
    uint32_t count;              /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t data;               /* +0x08  uint16_t[count] */
} U16Array;

static uint32_t u16_array_erase(U16Array *a, uint32_t first, uint32_t last)
{
    int32_t n = (int32_t)(a->count * 2u - last + a->data) >> 1;
    int32_t removed = (int32_t)(last - first) >> 1;
    int32_t at = (int32_t)(first - a->data) >> 1;
    for (int32_t i = 0; i < n; i++) {
        uint16_t *data = GUEST(uint16_t, a->data);
        data[at + i] = data[at + removed + i];
    }
    a->count -= (uint32_t)removed;
    return a->count;
}

void leaves_glue_u16_array_erase(void) { g_eax = u16_array_erase(GUEST(U16Array, g_ecx), guest_arg(0), guest_arg(1)); guest_return(8); }

int leaves_writes_u16_array_erase(GuestRange *out, int max)
{
    uint32_t self = g_ecx, data = GUEST_U32(self + 8u), first = guest_arg(0), last = guest_arg(1);
    int32_t n = (int32_t)(GUEST_U32(self) * 2u - last + data) >> 1;
    int32_t idx = (int32_t)(first - data) >> 1;
    int k = leaves_add_range(out, max, 0, self, 4);
    if (n > 0) {
        if (n > 6 * 256)
            return -1;
        k = leaves_add_range(out, max, k, data + (uint32_t)idx * 2u, (uint32_t)n * 2u);
    }
    return k;
}

/* 0x00021490: set bit 0 of the flags when the dword the argument points to
 * is 0. The second argument is unused. */
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t flags; } Flags4C;           /* +0x4C */
_Static_assert(offsetof(Flags4C, flags) == 0x4C, "Flags4C layout");

static void flag_4c_if_zero(Flags4C *o, const uint32_t *p)
{
    if (*p == 0)
        o->flags |= 1u;
}

void leaves_glue_flag_4c_if_zero(void)
{
    uint32_t p = guest_arg(0);
    flag_4c_if_zero(GUEST(Flags4C, g_ecx), GUEST(const uint32_t, p));
    g_eax = p;
    guest_return(8);
}

int leaves_writes_ecx_4c_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x4Cu, 4); }

/* 0x00113FA0: classify an id: 0xE39A0696 -> 0; 0x069F112B, 0xFCDBD17E -> 2;
 * 0x777CAF31 -> 3; anything else -> 1. */
static uint32_t classify_id(uint32_t id)
{
    switch (id) {
    case 0xE39A0696u: return 0;
    case 0x069F112Bu:
    case 0xFCDBD17Eu: return 2;
    case 0x777CAF31u: return 3;
    default:          return 1;
    }
}

void leaves_glue_classify_id(void) { g_eax = classify_id(guest_arg(0)); guest_return(8); }

/* 0x00171F20: clear the flag of every 0x50-byte record and the value of
 * every 0x20-byte record; counts reloaded every step. Returns the second
 * count reached. */
typedef struct { uint8_t unknown_0x00[0x44]; uint8_t flag; uint8_t unknown_0x45[0x0B]; } Record50;
typedef struct { uint32_t unknown_0x00[4]; uint32_t value; uint32_t unknown_0x14[3]; } Record20;
typedef struct {
    uint8_t  unknown_0x0000[0x1B0];
    uint32_t records_50;         /* +0x1B0  Record50[count_50] */
    int32_t  count_50;           /* +0x1B4 */
    uint8_t  unknown_0x1B8[0x2100 - 0x1B8];
    uint32_t records_20;         /* +0x2100 Record20[count_20] */
    int32_t  count_20;           /* +0x2104 */
} RecordFlagOwner;
_Static_assert(sizeof(Record50) == 0x50, "Record50 size");
_Static_assert(sizeof(Record20) == 0x20, "Record20 size");
_Static_assert(offsetof(RecordFlagOwner, count_50) == 0x1B4, "RecordFlagOwner layout");
_Static_assert(offsetof(RecordFlagOwner, count_20) == 0x2104, "RecordFlagOwner layout");

static int32_t reset_record_flags(RecordFlagOwner *o)
{
    int32_t i;
    for (i = 0; i < o->count_50; i++)
        GUEST(Record50, o->records_50)[i].flag = 0;
    for (i = 0; i < o->count_20; i++)
        GUEST(Record20, o->records_20)[i].value = 0;
    return i;
}

void leaves_glue_reset_record_flags(void) { g_eax = (uint32_t)reset_record_flags(GUEST(RecordFlagOwner, g_ecx)); guest_return(0); }

int leaves_writes_reset_record_flags(GuestRange *out, int max)
{
    int32_t a = (int32_t)GUEST_U32(g_ecx + 0x1B4u), b = (int32_t)GUEST_U32(g_ecx + 0x2104u);
    int n = 0;
    if (a > 0)
        n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 0x1B0u) + 0x44u, (uint32_t)(a - 1) * 0x50u + 1u);
    if (b > 0 && n >= 0)
        n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 0x2100u) + 0x10u, (uint32_t)(b - 1) * 0x20u + 4u);
    return n;
}

/* The class with the vtable at 0x00234E24 (base 0x0023407C): an id, three
 * values that default to 0.0, four that default to 1.0, and a flag. */
#define VTABLE_23407C 0x0023407Cu
#define VTABLE_234E24 0x00234E24u

typedef struct {
    uint32_t vtable;
    uint32_t id;                 /* +0x04 */
    uint32_t zeros[3];           /* +0x08  floats, as bits */
    uint32_t unknown_0x14[3];
    uint32_t ones[4];            /* +0x20 */
    uint32_t unknown_0x30[3];
    uint8_t  flag;               /* +0x3C */
} Class234E24;
_Static_assert(offsetof(Class234E24, ones) == 0x20, "Class234E24 layout");
_Static_assert(offsetof(Class234E24, flag) == 0x3C, "Class234E24 layout");

/* 0x000F2630: copy constructor: the base vtable is stored, then the class's
 * own; then id, flag, the ones and the zeros are copied. */
static void copy_construct_234e24(Class234E24 *d, const Class234E24 *s)
{
    d->vtable = VTABLE_23407C;
    d->id = s->id;
    d->vtable = VTABLE_234E24;
    d->flag = s->flag;
    memcpy(d->ones, s->ones, sizeof d->ones);
    memcpy(d->zeros, s->zeros, sizeof d->zeros);
}

void leaves_glue_copy_construct_234e24(void)
{
    const Class234E24 *s = GUEST(Class234E24, guest_arg(0));
    copy_construct_234e24(GUEST(Class234E24, g_ecx), s);
    g_eax = g_ecx;
    g_ecx = s->zeros[2];                 /* residue */
    guest_return(4);
}

int leaves_writes_ecx_3d(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x3D); }

/* 0x000E2470: construct the class with the vtable at 0x00234308 from a
 * descriptor. */
#define VTABLE_234308 0x00234308u

typedef struct {
    uint32_t unknown_0x00;
    uint32_t id;                 /* +0x04 */
    uint32_t unknown_0x08[3];
    uint32_t vector[3];          /* +0x14 */
    uint32_t extent[4];          /* +0x20 */
    uint32_t unknown_0x30;       /* +0x30 */
    uint32_t flags;              /* +0x34 */
} Descriptor234308;
typedef struct {
    uint32_t vtable;
    uint32_t id;                 /* +0x04 */
    uint32_t zero_08[4];         /* +0x08 .. +0x14 */
    uint32_t unknown_0x18[2];
    uint32_t vector[3];          /* +0x20 */
    uint32_t flags;              /* +0x2C */
    uint32_t field_0x30;         /* +0x30 */
    uint32_t unknown_0x34[2];
    int32_t  index;              /* +0x3C  -1 */
    uint32_t extent[4];          /* +0x40 */
    uint8_t  unknown_0x50[0x84];
    uint16_t slot;               /* +0xD4  0xFFFF */
    uint8_t  unknown_0xD6[6];
    uint32_t field_0xDC;         /* +0xDC */
    uint32_t field_0xE0;         /* +0xE0 */
} Class234308;
_Static_assert(offsetof(Descriptor234308, flags) == 0x34, "Descriptor234308 layout");
_Static_assert(offsetof(Class234308, flags) == 0x2C, "Class234308 layout");
_Static_assert(offsetof(Class234308, index) == 0x3C, "Class234308 layout");
_Static_assert(offsetof(Class234308, extent) == 0x40, "Class234308 layout");
_Static_assert(offsetof(Class234308, slot) == 0xD4, "Class234308 layout");
_Static_assert(offsetof(Class234308, field_0xE0) == 0xE0, "Class234308 layout");
enum { CLASS_234308_CONSTRUCTED = 0x02 };

static void construct_234308(Class234308 *d, const Descriptor234308 *s)
{
    d->vtable = VTABLE_234308;
    d->index = -1;
    d->id = 0;
    memset(d->zero_08, 0, sizeof d->zero_08);
    d->slot = 0xFFFF;
    d->id = s->id;
    d->flags = s->flags | CLASS_234308_CONSTRUCTED;
    d->field_0x30 = s->unknown_0x30;
    memcpy(d->vector, s->vector, sizeof d->vector);
    memcpy(d->extent, s->extent, sizeof d->extent);
    d->field_0xDC = 0;
    d->field_0xE0 = 0;
}

void leaves_glue_construct_234308(void)
{
    const Descriptor234308 *s = GUEST(Descriptor234308, guest_arg(0));
    construct_234308(GUEST(Class234308, g_ecx), s);
    g_eax = g_ecx;
    g_edx = 0;                           /* residue */
    g_ecx = s->extent[3];
    guest_return(4);
}

int leaves_writes_ecx_e4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0xE4); }

/* 0x000F25F0: default constructor of Class234E24. */
static void construct_234e24(Class234E24 *d)
{
    uint32_t one = GUEST_U32(CONST_ONE_VA);
    d->vtable = VTABLE_234E24;
    d->id = 0;
    memset(d->zeros, 0, sizeof d->zeros);
    for (int i = 0; i < 4; i++)
        d->ones[i] = one;
    d->flag = 0;
}

void leaves_glue_construct_234e24(void)
{
    construct_234e24(GUEST(Class234E24, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

/* 0x000C3A10: total += the argument. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t total; } Total14;           /* +0x14 */
_Static_assert(offsetof(Total14, total) == 0x14, "Total14 layout");

static uint32_t add_14(Total14 *o, uint32_t v) { return o->total += v; }

void leaves_glue_add_14(void)
{
    g_eax = guest_arg(0);
    g_edx = add_14(GUEST(Total14, g_ecx), g_eax);     /* residue: the new total */
    guest_return(4);
}

int leaves_writes_ecx_14_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x14u, 4); }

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

void leaves_glue_list_move_to_tail(void)
{
    uint32_t list = g_ecx + (uint32_t)offsetof(HasList44, list);
    g_edx = list_move_to_tail(list, guest_arg(0));
    g_ecx = GUEST(const IntrusiveList, list)->count;  /* residue: count, old tail */
    g_eax = list;
    guest_return(4);
}

int leaves_writes_list_move_to_tail(GuestRange *out, int max)
{
    uint32_t list = g_ecx + 0x44u, item = guest_arg(0);
    uint32_t e = GUEST_U32(list + 0x0Cu) + item, e2 = e, next, prev, tail;
    int n;
    if (GUEST_U32(e + 8u) == 0)
        e = list;
    next = GUEST_U32(e);
    prev = GUEST_U32(e + 4u);
    tail = next == list ? prev : GUEST_U32(list + 4u);
    n = leaves_add_range(out, max, 0, e, 12);
    n = leaves_add_range(out, max, n, prev, 4);
    n = leaves_add_range(out, max, n, next + 4u, 4);
    n = leaves_add_range(out, max, n, list, 0x14);
    n = leaves_add_range(out, max, n, e2, 12);
    return leaves_add_range(out, max, n, tail, 4);
}

/* ------------------------------------------------------------ batch 16 */

/* 0x000F8160: read bytes of 8 bits each from the bit stream into dst. The
 * count is kept in its own argument slot and counted down to 0 there
 * (kept). Returns 0, or the count when it was not positive. */
static int32_t bitstream_read_bytes(BitStream *s, uint8_t *dst, uint32_t *count_slot)
{
    int32_t n = (int32_t)*count_slot;
    if (n <= 0)
        return n;
    for (; n > 0; n--) {
        *dst++ = (uint8_t)bitstream_read(s, 8);
        *count_slot = (uint32_t)(n - 1);
    }
    return 0;
}

void leaves_glue_bitstream_read_bytes(void)
{
    g_eax = (uint32_t)bitstream_read_bytes(GUEST(BitStream, g_ecx), GUEST(uint8_t, guest_arg(0)),
                                           GUEST(uint32_t, g_esp + 8u));
    guest_return(8);
}

int leaves_writes_bitstream_read_bytes(GuestRange *out, int max)
{
    int32_t n = (int32_t)guest_arg(1);
    int k = leaves_add_range(out, max, 0, g_ecx, 5);
    if (n > 0) {
        if (n > 6 * 512)
            return -1;
        k = leaves_add_range(out, max, k, guest_arg(0), (uint32_t)n);
    }
    return k;
}

/* 0x0006B7E0 */
void leaves_glue_is_e60ee861_or_4bc2f208(void)
{
    static const uint32_t ids[] = { 0xE60EE861u, 0x4BC2F208u };
    glue_id_in_set(ids, 2);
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

void leaves_glue_list_18_find(void)
{
    uint32_t self = g_ecx;
    g_eax = list_18_find(self, guest_arg(0));
    g_edx = self + (uint32_t)offsetof(EntryList18, next);  /* residue: the sentinel */
    guest_return(4);
}

/* 0x000417A0: do the flags share a bit with the mask? */
static bool flags_any(const uint32_t *flags, uint32_t mask) { return (*flags & mask) != 0; }

void leaves_glue_flags_any(void) { g_eax = flags_any(GUEST(const uint32_t, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x00105C20: are both this one's flag and its object's flag set? */
typedef struct { uint8_t unknown_0x000[0x189]; uint8_t flag; } Flag189;           /* +0x189 */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t object;             /* +0x1C  Flag189 * */
    uint8_t  unknown_0x20[0xA6];
    uint8_t  flag;               /* +0xC6 */
} FlagC6;
_Static_assert(offsetof(Flag189, flag) == 0x189, "Flag189 layout");
_Static_assert(offsetof(FlagC6, flag) == 0xC6, "FlagC6 layout");

static bool flag_c6_and_189(const FlagC6 *o) { return o->flag && GUEST(const Flag189, o->object)->flag; }

void leaves_glue_flag_c6_and_189(void) { g_eax = flag_c6_and_189(GUEST(FlagC6, g_ecx)) ? 1u : 0u; guest_return(0); }

/* 0x0001E280: copy a tagged 16-byte value: the tag first, then the rest.
 * The original re-reads the tag only to choose between two code paths that
 * copy the same three dwords. */
typedef struct { uint32_t tag; uint32_t value[3]; } Tagged16;

static void copy_tagged16(Tagged16 *d, const Tagged16 *s)
{
    d->tag = s->tag;
    memcpy(d->value, s->value, sizeof d->value);
}

void leaves_glue_copy_tagged16(void)
{
    uint32_t d = g_ecx;
    const Tagged16 *s = GUEST(Tagged16, guest_arg(0));
    copy_tagged16(GUEST(Tagged16, d), s);
    g_edx = s->value[1];                 /* residue: the last two words; the value's address */
    g_eax = s->value[2];
    if (s->tag != 2u)
        g_ecx = d + (uint32_t)offsetof(Tagged16, value);
    guest_return(4);
}

int leaves_writes_ecx_16b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 16); }

/* 0x00066840: the object's value when there is an object, else our own. */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t value; } Value24;           /* +0x24 */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t value;              /* +0x04 */
    uint8_t  unknown_0x08[0x38];
    uint32_t object;             /* +0x40  Value24 *, may be 0 */
} ValueOrObject;
_Static_assert(offsetof(Value24, value) == 0x24, "Value24 layout");
_Static_assert(offsetof(ValueOrObject, object) == 0x40, "ValueOrObject layout");

static uint32_t field_40_24_or_4(const ValueOrObject *o)
{
    return o->object ? GUEST(const Value24, o->object)->value : o->value;
}

void leaves_glue_field_40_24_or_4(void) { g_eax = field_40_24_or_4(GUEST(ValueOrObject, g_ecx)); guest_return(0); }

/* 0x00108000: set or clear bit 7 of the owner's flags. Setting is refused
 * when the attached object -- or, for a proxy (kind 7), the object it
 * stands for -- is locked. */
enum { TARGET_FLAG_80 = 0x80, ATTACHED_PROXY = 7, ATTACHED_LOCKED = 0x10 };

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t kind;               /* +0x10 */
    uint32_t unknown_0x14;
    uint8_t  flags;              /* +0x18 */
    uint8_t  unknown_0x19[7];
    uint32_t target;             /* +0x20  for a proxy: AttachedObject * */
    uint32_t material;           /* +0x24  embedded; its address is used */
} AttachedObject;
_Static_assert(offsetof(AttachedObject, flags) == 0x18, "AttachedObject layout");
_Static_assert(offsetof(AttachedObject, target) == 0x20, "AttachedObject layout");

/* The object whose lock decides: the attached object, or a proxy's target.
 * May be 0. */
static uint32_t flag_80_decider(const UpdateTarget *owner)
{
    uint32_t p = owner->attached;
    if (p && GUEST(const AttachedObject, p)->kind == ATTACHED_PROXY)
        p = GUEST(const AttachedObject, p)->target;
    return p;
}

static void set_flag_80(UpdateTarget *owner, bool on)
{
    uint32_t p;
    if (!on) {
        owner->flags &= ~TARGET_FLAG_80;
        return;
    }
    p = flag_80_decider(owner);
    if (p && (GUEST(const AttachedObject, p)->flags & ATTACHED_LOCKED))
        return;
    owner->flags |= TARGET_FLAG_80;
}

void leaves_glue_set_flag_80(void)
{
    uint32_t owner = GUEST_U32(g_ecx);
    bool on = *GUEST(uint8_t, g_esp + 4u) != 0;
    set_flag_80(GUEST(UpdateTarget, owner), on);
    g_ecx = owner;                       /* residue: the owner; al = the flag, or the decider */
    g_eax = on ? flag_80_decider(GUEST(const UpdateTarget, owner)) : (g_eax & ~0xFFu);
    guest_return(4);
}

int leaves_writes_owner_2c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, GUEST_U32(g_ecx) + 0x2Cu, 4); }

/* 0x000F3360: the distance covered by detail level n of the lod_index
 * scheme (small.c): s * 2^n, s = min(scale * size + bias, cap) as there
 * (SSE single; a NaN s is kept). 2^n is stored over the argument slot as an
 * integer first (1 << (n & 31); kept), then multiplied on the x87 and
 * rounded. Not biased by DAH_LOD_BIAS. */
static double lod_level_distance(const LodModel *m, uint32_t *level_slot)
{
    const LodGlobals *g = lod_globals();
    float s = g->size_scale * m->size + g->size_bias;
    float local = s > m->cap ? m->cap : s;
    uint32_t p = 1u << (*level_slot & 31u);
    *level_slot = p;
    return x87_round((double)(int32_t)p * local);
}

void leaves_glue_lod_level_distance(void)
{
    uint32_t n = guest_arg(0);
    double r = lod_level_distance(GUEST(LodModel, g_ecx), GUEST(uint32_t, g_esp + 4u));
    g_eax = 1u << (n & 31u);             /* residue: 2^n, n */
    g_ecx = n;
    guest_return(4);
    guest_return_st0(r);
}

/* ------------------------------------------------------------ batch 17 */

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

void leaves_glue_pool_thread_free_list(void)
{
    Pool *p = GUEST(Pool, g_ecx);
    g_edx = (uint32_t)pool_thread_free_list(p);
    g_eax = (uint32_t)(p->count - 1);    /* residue: count - 1 */
    guest_return(0);
}

int leaves_writes_pool_thread_free_list(GuestRange *out, int max)
{
    int32_t n = (int32_t)GUEST_U32(g_ecx + 4u) - 1;
    uint32_t size = GUEST_U32(g_ecx + 8u), span;
    int k = leaves_add_range(out, max, 0, g_ecx + 0x14u, 4);
    if (n <= 0)
        return k;
    span = (uint32_t)(n - 1) * size + 4u;
    if (span > 6u * 512u || size < 4u)
        return -1;
    return leaves_add_range(out, max, k, GUEST_U32(g_ecx + 0x0Cu), span);
}

/* 0x0008C370 */
void leaves_glue_is_one_of_four_ids_b(void)
{
    static const uint32_t ids[] = { 0x6E347C52u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 4);
}

/* 0x001161B0: reset five fields. */
typedef struct {
    uint8_t  unknown_0x000[0x114];
    uint32_t field_0x114;        /* +0x114 */
    uint32_t field_0x118;        /* +0x118 */
    uint8_t  unknown_0x11C[0x10];
    uint8_t  flag_0x12C;         /* +0x12C */
    uint8_t  flag_0x12D;         /* +0x12D */
    uint8_t  unknown_0x12E[2];
    uint32_t field_0x130;        /* +0x130 */
} Reset114;
_Static_assert(offsetof(Reset114, flag_0x12C) == 0x12C, "Reset114 layout");
_Static_assert(offsetof(Reset114, field_0x130) == 0x130, "Reset114 layout");

static void reset_114(Reset114 *o)
{
    o->flag_0x12D = 0;
    o->flag_0x12C = 0;
    o->field_0x114 = 0;
    o->field_0x118 = 0;
    o->field_0x130 = 0;
}

void leaves_glue_reset_114(void) { reset_114(GUEST(Reset114, g_ecx)); g_eax = 0; guest_return(0); }

int leaves_writes_ecx_114_20(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x114u, 0x20); }

/* 0x000FBC60: switch on or off; switching off clears the value at +0x58. */
typedef struct {
    uint32_t unknown_0x00;
    uint8_t  on;                 /* +0x04 */
    uint8_t  unknown_0x05[0x53];
    uint32_t value;              /* +0x58 */
} Switch4;
_Static_assert(offsetof(Switch4, value) == 0x58, "Switch4 layout");

static void set_flag_4(Switch4 *o, uint8_t on)
{
    uint8_t was = o->on;
    o->on = on;
    if (was && !on)
        o->value = 0;
}

void leaves_glue_set_flag_4(void)
{
    uint8_t on = *GUEST(uint8_t, g_esp + 4u);
    set_flag_4(GUEST(Switch4, g_ecx), on);
    g_eax = (g_eax & ~0xFFu) | on;
    guest_return(4);
}

int leaves_writes_set_flag_4(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 4u, 1);
    return leaves_add_range(out, max, n, g_ecx + 0x58u, 4);
}

/* 0x000C0A40: a rigid body's linear velocity := the argument. */
static void set_linear_velocity(RigidBody *b, const uint32_t *v) { memcpy(b->linear_velocity, v, 16); }

void leaves_glue_set_vec4_40(void)
{
    uint32_t src = guest_arg(0);
    set_linear_velocity(GUEST(RigidBody, g_ecx), GUEST(const uint32_t, src));
    g_eax = src;
    guest_return(4);
}

int leaves_writes_ecx_40_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x40u, 16); }

/* 0x00089870: the address of entry i of the table of 16-byte entries at
 * *0x00249AE0. */
#define TABLE_249AE0_HOLDER 0x00249AE0u

static uint32_t table_249ae0_at(uint32_t i) { return GUEST_U32(TABLE_249AE0_HOLDER) + i * (uint32_t)sizeof(Vec4Bits); }

void leaves_glue_table_249ae0_at(void)
{
    g_eax = table_249ae0_at(g_ecx);
    g_ecx = GUEST_U32(TABLE_249AE0_HOLDER);  /* residue */
    guest_return(0);
}

/* 0x00089850: is the index in [0, 3)? */
static bool index_below_3(int32_t i) { return i >= 0 && i < 3; }

void leaves_glue_index_below_3(void) { g_eax = index_below_3((int32_t)g_ecx); guest_return(0); }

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

void leaves_glue_construct_two_lists(void)
{
    uint32_t d = g_ecx;
    construct_two_lists(GUEST(TwoLists, d), d, guest_arg(0));
    g_eax = d;
    g_ecx = 0;                           /* residue */
    g_edx = d + (uint32_t)offsetof(TwoLists, second);
    guest_return(4);
}

int leaves_writes_ecx_30b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x30); }

/* 0x0010E150: constructor of the class with the vtable at 0x00235DC8: an
 * empty list, a value from the argument, and two flags (1, 0). */
#define VTABLE_235DC8 0x00235DC8u

typedef struct { uint32_t next, prev, count; } SmallList;
typedef struct {
    uint32_t  vtable;
    uint32_t  field_0x04;        /* +0x04 */
    SmallList list;              /* +0x08 */
    uint32_t  value;             /* +0x14 */
    uint8_t   flag_0x18;         /* +0x18 */
    uint8_t   flag_0x19;         /* +0x19 */
} Class235DC8;
_Static_assert(offsetof(Class235DC8, value) == 0x14, "Class235DC8 layout");
_Static_assert(offsetof(Class235DC8, flag_0x19) == 0x19, "Class235DC8 layout");

static void construct_235dc8(Class235DC8 *d, uint32_t d_va, uint32_t value)
{
    uint32_t list = d_va + (uint32_t)offsetof(Class235DC8, list);
    d->field_0x04 = 0;
    d->vtable = VTABLE_235DC8;
    d->list.next = list;
    d->list.prev = list;
    d->list.count = 0;
    d->value = value;
    d->flag_0x18 = 1;
    d->flag_0x19 = 0;
}

void leaves_glue_construct_235dc8(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);
    construct_235dc8(GUEST(Class235DC8, d), d, g_ecx);
    g_eax = d;
    g_edx = 0;                           /* residue */
    guest_return(4);
}

int leaves_writes_ecx_1a(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x1A); }

/* ------------------------------------------------------------ batch 18 */

/* 0x000C36D0: initialise: everything zero except a "lowest" marker
 * (0x80000000, INT32_MIN) and a flag set to 1. */
typedef struct {
    uint32_t field_0x00;         /* +0x00 */
    uint32_t field_0x04;         /* +0x04 */
    uint8_t  flag;               /* +0x08 */
    uint8_t  unknown_0x09[3];
    uint32_t field_0x0C;         /* +0x0C */
    uint32_t field_0x10;         /* +0x10 */
    int32_t  lowest;             /* +0x14  INT32_MIN */
} InitC36D0;
_Static_assert(offsetof(InitC36D0, lowest) == 0x14, "InitC36D0 layout");

static void init_c36d0(InitC36D0 *o)
{
    o->field_0x0C = 0;
    o->field_0x10 = 0;
    o->lowest = INT32_MIN;
    o->field_0x00 = 0;
    o->field_0x04 = 0;
    o->flag = 1;
}

void leaves_glue_init_c36d0(void)
{
    init_c36d0(GUEST(InitC36D0, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

int leaves_writes_ecx_18(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x18); }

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

void leaves_glue_construct_23a35c(void)
{
    uint32_t self = g_ecx;
    transform_node_init(GUEST(TransformNode, self), guest_arg(0));
    g_eax = self;
    g_ecx = GUEST(const TransformNode, self)->base.parent;  /* residue */
    guest_return(4);
}

int leaves_writes_construct_23a35c(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 0x50);
    return leaves_add_range(out, max, n, guest_arg(0) + 6u, 2);
}

/* 0x00101300: widen a string into 16-bit chars, sign-extended, at most max
 * of them, then a 0 terminator. When the copy reaches max the terminator
 * overwrites the last char -- and with max <= 0 and a non-empty string it
 * lands one slot before the buffer (kept). Returns the terminator's index. */
static int32_t widen_string(const int8_t *src, uint32_t dst_va, int32_t max)
{
    int32_t i = 0;
    if (src[0]) {
        while (i < max) {
            GUEST(int16_t, dst_va)[i] = src[i];
            i++;
            if (!src[i])
                break;
        }
    }
    if (i == max)
        i--;
    GUEST(int16_t, dst_va)[i] = 0;
    return i;
}

void leaves_glue_widen_string(void)
{
    g_eax = (uint32_t)widen_string(GUEST(const int8_t, g_ecx), g_edx, (int32_t)guest_arg(0));
    guest_return(4);
}

/* The terminator's index widen_string will reach, for the write ranges. */
static int32_t widen_count(uint32_t src, int32_t max)
{
    int32_t i = 0;
    if (*GUEST(uint8_t, src)) {
        while (i < max) {
            uint8_t next = *GUEST(uint8_t, src + (uint32_t)i + 1u);
            i++;
            if (!next)
                break;
        }
    }
    return i == max ? i - 1 : i;
}

int leaves_writes_widen_string(GuestRange *out, int max_r)
{
    int32_t end = widen_count(g_ecx, (int32_t)guest_arg(0));
    if (end < 0)
        return leaves_add_range(out, max_r, 0, g_edx + 2u * (uint32_t)end, 2);
    if (end > 6 * 256)
        return -1;
    return leaves_add_range(out, max_r, 0, g_edx, ((uint32_t)end + 1u) * 2u);
}

/* 0x000D5480: ASCII lowercase, sign-extended. */
static int32_t ascii_lower(int8_t c) { return c >= 'A' && c <= 'Z' ? c + 0x20 : c; }

void leaves_glue_ascii_lower(void) { g_eax = (uint32_t)ascii_lower((int8_t)(g_ecx & 0xFFu)); guest_return(0); }

/* 0x000C8260: out[k] := m times v[k] for three vectors, each a combination
 * of m's rows as in mat3_combine_rows (all four lanes, SSE single), one
 * vector at a time. */
static void mat3_transform3(float *out, const Mat34F *m, const float *v)
{
    for (int k = 0; k < 3; k++)
        mat3_combine_rows(out + 4 * k, m, v + 4 * k);
}

void leaves_glue_mat3_transform3(void)
{
    uint32_t out = g_ecx, src = guest_arg(1), m = guest_arg(0);
    mat3_transform3(GUEST(float, out), GUEST(const Mat34F, m), GUEST(const float, src));
    g_ecx = out - src;                   /* residue: out - src, m, past the source */
    g_edx = m;
    g_eax = src + 48u;
    guest_return(8);
}

int leaves_writes_ecx_48(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 48); }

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

void leaves_glue_handle_position(void)
{
    int16_t h = (int16_t)(g_ecx & 0xFFFFu);
    g_eax = handle_position(h, GUEST(uint32_t, g_edx));
    if (h >= 0)
        g_ecx = GUEST(const HandlePositioned, g_eax)->z;    /* residue */
    guest_return(0);
}

int leaves_writes_edx_12(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_edx, 12); }

/* 0x000F35B0: append an item to the intrusive list this is (batch 14). */
void leaves_glue_list_append(void)
{
    uint32_t list = g_ecx, item = guest_arg(0);
    g_edx = intrusive_append(list, item);
    g_eax = GUEST(const IntrusiveList, list)->link_offset + item;    /* residue: the link */
    guest_return(4);
}

int leaves_writes_list_append(GuestRange *out, int max)
{
    uint32_t e = GUEST_U32(g_ecx + 0x0Cu) + guest_arg(0);
    int n = leaves_add_range(out, max, 0, g_ecx, 0x14);
    if (e)
        n = leaves_add_range(out, max, n, e, 12);
    return leaves_add_range(out, max, n, GUEST_U32(g_ecx + 4u), 4);
}

/* 0x000E8600: constructor of the class with vtables 0x00234ABC (at +0x00)
 * and 0x00234AB4 (a second base at +0x1C, whose own base vtable 0x00234938
 * is stored there first): three zeros, a 13, and an empty list. */
#define VTABLE_234ABC 0x00234ABCu
#define VTABLE_234AB4 0x00234AB4u
#define VTABLE_234938 0x00234938u

typedef struct {
    uint32_t  vtable;
    uint32_t  zero[3];           /* +0x04 */
    uint32_t  field_0x10;        /* +0x10  13 */
    uint32_t  unknown_0x14;
    uint16_t  field_0x18;        /* +0x18 */
    uint16_t  unknown_0x1A;
    uint32_t  vtable_1c;         /* +0x1C  the second base */
    SmallList list;              /* +0x20 */
} Class234ABC;
_Static_assert(offsetof(Class234ABC, vtable_1c) == 0x1C, "Class234ABC layout");
_Static_assert(offsetof(Class234ABC, list) == 0x20, "Class234ABC layout");

static void construct_234abc(Class234ABC *d, uint32_t d_va)
{
    uint32_t list = d_va + (uint32_t)offsetof(Class234ABC, list);
    memset(d->zero, 0, sizeof d->zero);
    d->field_0x10 = 13u;
    d->field_0x18 = 0;
    d->vtable_1c = VTABLE_234938;
    d->list.next = list;
    d->list.prev = list;
    d->list.count = 0;
    d->vtable = VTABLE_234ABC;
    d->vtable_1c = VTABLE_234AB4;
}

void leaves_glue_construct_234abc(void)
{
    uint32_t d = g_ecx;
    construct_234abc(GUEST(Class234ABC, d), d);
    g_eax = d;
    g_edx = 0;                           /* residue: the list */
    g_ecx = d + (uint32_t)offsetof(Class234ABC, list);
    guest_return(0);
}

int leaves_writes_ecx_2c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x2C); }

/* ------------------------------------------------------------ batch 19 */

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

void leaves_glue_construct_owner_list8(void)
{
    uint32_t d = g_ecx;
    construct_owner_list8(GUEST(OwnerList8, d), d, guest_arg(0));
    g_eax = d;
    g_ecx = 0;                           /* residue: the list */
    g_edx = d + (uint32_t)offsetof(OwnerList8, list);
    guest_return(4);
}

/* 0x00035760: constructor: the owner, then zeros and two cleared flags. */
typedef struct {
    uint32_t owner;              /* +0x00 */
    uint32_t zero[3];            /* +0x04 */
    uint8_t  flag_0x10, flag_0x11;
} Owner12;
_Static_assert(offsetof(Owner12, flag_0x11) == 0x11, "Owner12 layout");

static void construct_owner_12(Owner12 *d, uint32_t owner)
{
    d->owner = owner;
    memset(d->zero, 0, sizeof d->zero);
    d->flag_0x10 = 0;
    d->flag_0x11 = 0;
}

void leaves_glue_construct_owner_12(void)
{
    construct_owner_12(GUEST(Owner12, g_ecx), guest_arg(0));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(4);
}

int leaves_writes_ecx_12x(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x12); }

/* 0x0004F6B0: select the 16-byte entry with the key (its first dword).
 * Returns whether it was found; *reached = the index the search reached. */
typedef struct {
    uint32_t data;               /* +0x00  Vec4Bits[count], key first */
    uint32_t count;              /* +0x04 */
    uint32_t unknown_0x08[2];
    uint32_t selected;           /* +0x10 */
} KeyedArray16;
_Static_assert(offsetof(KeyedArray16, selected) == 0x10, "KeyedArray16 layout");

static bool select_keyed16(KeyedArray16 *a, uint32_t key, uint32_t *reached)
{
    uint32_t i = 0;
    if (a->count) {
        do {
            if (GUEST(const Vec4Bits, a->data)[i].v[0] == key) {
                a->selected = a->data + i * (uint32_t)sizeof(Vec4Bits);
                *reached = i;
                return true;
            }
            i++;
        } while (i < a->count);
    }
    *reached = i;
    return false;
}

void leaves_glue_select_keyed16(void)
{
    KeyedArray16 *a = GUEST(KeyedArray16, g_ecx);
    uint32_t i, count = a->count;
    bool found = select_keyed16(a, guest_arg(0), &i);
    g_edx = count ? a->data + i * 16u : 0u;                 /* residue */
    g_eax = found ? (a->selected & ~0xFFu) | 1u : i & ~0xFFu;
    guest_return(4);
}

int leaves_writes_ecx_10_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x10u, 4); }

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

void leaves_glue_slot_2789b0_from_handle(void)
{
    uint32_t h = g_ecx;
    g_eax = slot_2789b0_from_handle(h);
    if (h & SLOT_HANDLE_VALID)           /* residue */
        g_edx = GUEST(const HandleSlot, SLOT_TABLE_2789B0)[h & SLOT_HANDLE_INDEX].live;
    guest_return(0);
}

/* 0x00107960: the address of the material for an item. The owner names a
 * source and a fallback. A proxy source (kind 7) stands for its target.
 * Kind 0 means the fallback's material -- for a proxy, the material of the
 * fallback the fallback's material field points at; kind 12 the source's
 * own; anything else, or no source, the default holder's. */
enum { SOURCE_FALLBACK = 0, SOURCE_OWN = 12 };

typedef struct { uint8_t unknown_0x00[0x40]; uint32_t material; } MaterialFallback;   /* +0x40 */
typedef struct { uint8_t unknown_0x00[0x84]; uint32_t material; } MaterialHolder;     /* +0x84 */
typedef struct {
    uint32_t owner;              /* +0x00  UpdateTarget *: attached = source, child = fallback */
    uint8_t  unknown_0x04[0x24];
    uint32_t default_holder;     /* +0x28  MaterialHolder * */
} MaterialItem;
_Static_assert(offsetof(MaterialFallback, material) == 0x40, "MaterialFallback layout");
_Static_assert(offsetof(MaterialHolder, material) == 0x84, "MaterialHolder layout");
_Static_assert(offsetof(MaterialItem, default_holder) == 0x28, "MaterialItem layout");

static uint32_t material_of_fallback(uint32_t fb) { return fb + (uint32_t)offsetof(MaterialFallback, material); }

static uint32_t material_block(const MaterialItem *it)
{
    const UpdateTarget *owner = GUEST(const UpdateTarget, it->owner);
    uint32_t src = owner->attached, fb = owner->child, kind;
    uint32_t fallback_default = it->default_holder + (uint32_t)offsetof(MaterialHolder, material);
    if (!src)
        return fallback_default;
    kind = GUEST(const AttachedObject, src)->kind;
    if (kind == ATTACHED_PROXY) {
        src = GUEST(const AttachedObject, src)->target;
        kind = GUEST(const AttachedObject, src)->kind;
        if (kind == SOURCE_FALLBACK)
            return material_of_fallback(GUEST(const MaterialFallback, fb)->material);
    } else if (kind == SOURCE_FALLBACK) {
        return material_of_fallback(fb);
    }
    return kind == SOURCE_OWN ? src + (uint32_t)offsetof(AttachedObject, material) : fallback_default;
}

void leaves_glue_material_block(void)
{
    const MaterialItem *it = GUEST(MaterialItem, g_ecx);
    g_eax = material_block(it);
    g_edx = GUEST(const UpdateTarget, it->owner)->child;    /* residue: the fallback */
    guest_return(0);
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

void leaves_glue_construct_23a2d8(void)
{
    uint32_t d = g_ecx, a = guest_arg(0);
    construct_23a2d8(GUEST(Node23A2D8, d), d, a);
    g_eax = d;
    g_edx = 0;                           /* residue */
    g_ecx = a;
    guest_return(4);
}

int leaves_writes_ecx_64(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x64); }

/* 0x000CE5C0: store a value in the first free (-1) of 256 slots -- or, when
 * none is free, in the dword just past them (kept). Returns the index. */
typedef struct {
    uint8_t  unknown_0x0000[0x2C04];
    uint32_t slot[256 + 1];      /* +0x2C04  [256]: the dword past them */
} FreeSlots;
_Static_assert(offsetof(FreeSlots, slot) == 0x2C04, "FreeSlots layout");

static uint32_t free_slot_2c04(const FreeSlots *o)
{
    uint32_t i = 0;
    while (i < 256u && o->slot[i] != 0xFFFFFFFFu)
        i++;
    return i;
}

static uint32_t store_in_free_slot(FreeSlots *o, uint32_t value)
{
    uint32_t i = free_slot_2c04(o);
    o->slot[i] = value;
    return i;
}

void leaves_glue_store_in_free_slot(void)
{
    g_edx = guest_arg(0);                /* residue */
    g_eax = store_in_free_slot(GUEST(FreeSlots, g_ecx), g_edx);
    guest_return(4);
}

int leaves_writes_store_in_free_slot(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, g_ecx + 0x2C04u + 4u * free_slot_2c04(GUEST(FreeSlots, g_ecx)), 4);
}

/* 0x000B9AA0: strcmp: 0, or -1 / 1 by the first differing byte compared
 * unsigned. */
static int32_t strcmp_b9aa0(const uint8_t *a, const uint8_t *b)
{
    while (*a == *b && *a) {
        a++;
        b++;
    }
    return *a == *b ? 0 : *a < *b ? -1 : 1;
}

void leaves_glue_strcmp_b9aa0(void)
{
    g_eax = (uint32_t)strcmp_b9aa0(GUEST(const uint8_t, guest_arg(0)), GUEST(const uint8_t, guest_arg(1)));
    guest_return(0);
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

void leaves_glue_list_erase_range(void)
{
    uint32_t out = guest_arg(0);
    uint32_t end = list_erase_range(GUEST(List20, g_ecx), guest_arg(1), guest_arg(2));
    GUEST_U32(out) = end;
    g_edx = end;                         /* residue */
    g_eax = out;
    guest_return(12);
}

int leaves_writes_list_erase_range(GuestRange *out, int max)
{
    uint32_t n = guest_arg(1), last = guest_arg(2);
    int k = leaves_add_range(out, max, 0, guest_arg(0), 4);
    if (n == last)
        return k;
    k = leaves_add_range(out, max, k, g_ecx + 8u, 0x1C);
    k = leaves_add_range(out, max, k, GUEST_U32(n + 4u), 4);
    k = leaves_add_range(out, max, k, last + 4u, 4);
    for (int i = 0; n != last; n = GUEST_U32(n), i++) {
        if (i >= 3)
            return -1;
        k = leaves_add_range(out, max, k, n, 8);
    }
    return k;
}

/* ------------------------------------------------------------ batch 20 */

/* 0x000B9690: element (offset + i) of a dword array viewed through an
 * offset. The array object keeps its data after a one-dword header. */
typedef struct { uint32_t header; uint32_t data[]; } DwordBlock;
typedef struct {
    uint32_t array;              /* +0x00  DwordBlock * */
    uint32_t unknown_0x04;
    uint32_t offset;             /* +0x08 */
} OffsetView;

static uint32_t array_at_offset(const OffsetView *v, uint32_t i)
{
    return GUEST(const DwordBlock, v->array)->data[v->offset + i];
}

void leaves_glue_array_at_offset(void)
{
    const OffsetView *v = GUEST(OffsetView, g_ecx);
    uint32_t i = guest_arg(0);
    g_eax = array_at_offset(v, i);
    g_edx = i;                           /* residue */
    g_ecx = v->array;
    guest_return(4);
}

/* 0x000C0330: out := the 32 bytes at +0x60 (two vectors). */
typedef struct { uint8_t unknown_0x00[0x60]; uint32_t pair[8]; } Pair60;          /* +0x60 */
_Static_assert(offsetof(Pair60, pair) == 0x60, "Pair60 layout");

static void get_pair_60(const Pair60 *o, uint32_t *out) { memcpy(out, o->pair, sizeof o->pair); }

void leaves_glue_get_pair_60(void)
{
    uint32_t out = guest_arg(0);
    get_pair_60(GUEST(Pair60, g_ecx), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(4);
}

int leaves_writes_arg0_32(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 32); }

/* 0x00093C90: constructor: the owner, a scale of 1.0 between zeros, and a
 * flag. */
typedef struct {
    uint32_t owner;              /* +0x00 */
    uint32_t field_0x04;         /* +0x04 */
    float    scale;              /* +0x08  1.0 */
    uint32_t field_0x0C;         /* +0x0C */
    uint8_t  flag;               /* +0x10 */
} OwnerScale;
_Static_assert(offsetof(OwnerScale, flag) == 0x10, "OwnerScale layout");

static void construct_owner_scale(OwnerScale *d, uint32_t owner, uint8_t flag)
{
    d->owner = owner;
    d->field_0x04 = 0;
    d->scale = 1.0f;
    d->field_0x0C = 0;
    d->flag = flag;
}

void leaves_glue_construct_owner_scale(void)
{
    uint8_t flag = *GUEST(uint8_t, g_esp + 8u);
    construct_owner_scale(GUEST(OwnerScale, g_ecx), guest_arg(0), flag);
    g_edx = (g_edx & ~0xFFu) | flag;     /* residue */
    g_eax = g_ecx;
    g_ecx = 0;
    guest_return(8);
}

int leaves_writes_ecx_11(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x11); }

/* 0x000CFE90: retarget a value to x over time t. Given time (t above the
 * epsilon at 0x00232A1C) it eases: rate := (x - start) / t, and the
 * "heading for zero" bit is set when the flag is set and x is below the
 * epsilon. Otherwise (a NaN t included) it jumps: start := x, rate := 0.
 * Either way the target is x. SSE single. Returns whether it eases. */
#define RETARGET_EPSILON_VA 0x00232A1Cu
enum { RETARGET_TO_ZERO = 0x20 };

typedef struct {
    uint8_t unknown_0x00[0x20];
    float   start;               /* +0x20 */
    float   target;              /* +0x24 */
    float   rate;                /* +0x28 */
    uint8_t unknown_0x2C[0x1A];
    uint8_t flags;               /* +0x46 */
} Retarget;
_Static_assert(offsetof(Retarget, rate) == 0x28, "Retarget layout");
_Static_assert(offsetof(Retarget, flags) == 0x46, "Retarget layout");

static bool retarget(Retarget *r, float x, float t, bool to_zero)
{
    float eps = *GUEST(float, RETARGET_EPSILON_VA);
    bool eases = t > eps;
    if (eases) {
        r->rate = (x - r->start) / t;
        if (to_zero && eps > x)
            r->flags |= RETARGET_TO_ZERO;
        else
            r->flags &= (uint8_t)~RETARGET_TO_ZERO;
    } else {
        r->start = x;
        memset(&r->rate, 0, 4);
    }
    r->target = x;
    return eases;
}

void leaves_glue_retarget(void)
{
    uint8_t flag = *GUEST(uint8_t, g_esp + 12u);
    if (retarget(GUEST(Retarget, g_ecx), *GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u), flag != 0))
        g_eax = (g_eax & ~0xFFu) | flag; /* residue: al = the flag */
    guest_return(12);
}

int leaves_writes_retarget(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x20u, 12);
    return leaves_add_range(out, max, n, g_ecx + 0x46u, 1);
}

/* 0x000C39E0: subtract a delta of three values. The first argument is
 * unused. Returns the new third value. */
typedef struct { uint32_t unknown_0x00; uint32_t d[3]; } Delta3;
typedef struct {
    uint32_t unknown_0x00[3];
    uint32_t a;                  /* +0x0C */
    uint32_t b;                  /* +0x10 */
    uint32_t unknown_0x14;
    uint32_t c;                  /* +0x18 */
} Sum3;
_Static_assert(offsetof(Sum3, c) == 0x18, "Sum3 layout");

static uint32_t sub_delta(Sum3 *s, const Delta3 *d)
{
    s->a -= d->d[0];
    s->b -= d->d[1];
    return s->c -= d->d[2];
}

void leaves_glue_sub_delta(void)
{
    const Delta3 *d = GUEST(Delta3, guest_arg(1));
    g_edx = sub_delta(GUEST(Sum3, g_ecx), d);
    g_eax = d->d[2];                     /* residue */
    guest_return(8);
}

int leaves_writes_ecx_c_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x0Cu, 16); }

/* 0x000D3C80: constructor of Pending (the class with the vtable at
 * 0x0023360C, batch 11): two defaults from runtime data (copied as bits),
 * zeros, and no pending flags. */
#define VTABLE_23360C   0x0023360Cu
#define DEFAULT_28_VA   0x00225C3Cu
#define DEFAULT_2C_VA   0x002269F0u

static void construct_23360c(Pending *d)
{
    d->field_0x28 = GUEST_U32(DEFAULT_28_VA);
    d->field_0x2C = GUEST_U32(DEFAULT_2C_VA);
    d->vtable = VTABLE_23360C;
    d->target = 0;
    d->field_0x20 = 0;
    d->field_0x24 = 0;
    d->field_0x30 = 0;
    d->flags = 0;
}

void leaves_glue_construct_23360c(void)
{
    construct_23360c(GUEST(Pending, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

int leaves_writes_ecx_81(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x81); }

/* 0x000B9170: *out (byte) := whether this node is the given node or one of
 * its ancestors (the NodeBase parent chain). */
static bool on_parent_chain(uint32_t self, uint32_t node)
{
    for (; node; node = GUEST(const NodeBase, node)->parent)
        if (node == self)
            return true;
    return false;
}

void leaves_glue_on_chain_c(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = on_parent_chain(g_ecx, guest_arg(1));
    g_eax = out;
    guest_return(8);
}

/* 0x000C2750: set the two values kept together. */
static void set_2c_ec(Scaled *o, uint32_t v)
{
    o->field_0x2C = v;
    o->field_0xEC = v;
}

void leaves_glue_set_2c_ec(void)
{
    g_eax = g_edx = guest_arg(0);
    set_2c_ec(GUEST(Scaled, g_ecx), g_eax);
    guest_return(4);
}

int leaves_writes_set_2c_ec(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x2Cu, 4);
    return leaves_add_range(out, max, n, g_ecx + 0xECu, 4);
}

/* 0x000C28D0: the inverse scale := the reciprocals of the matrix's
 * diagonal, x87. The argument slot is overwritten by field_0xEC, which is
 * stored back unchanged (kept). */
static void inverse_scale(Scaled *o, const Mat34F *m, uint32_t *arg_slot)
{
    double one = (double)CONST_225C28_F;
    float y = (float)x87_round(one / (double)m->m[1][1]);
    float z = (float)x87_round(one / (double)m->m[2][2]);
    float x = (float)x87_round(one / (double)m->m[0][0]);
    uint32_t keep = o->field_0xEC;
    *arg_slot = keep;
    o->inverse_scale[0] = x;
    o->inverse_scale[1] = y;
    o->inverse_scale[2] = z;
    o->field_0xEC = keep;
}

void leaves_glue_inverse_scale(void)
{
    Scaled *o = GUEST(Scaled, g_ecx);
    inverse_scale(o, GUEST(const Mat34F, guest_arg(0)), GUEST(uint32_t, g_esp + 4u));
    g_eax = g_edx = o->field_0xEC;       /* residue */
    guest_return(4);
}

int leaves_writes_ecx_e0_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0xE0u, 16); }

/* ------------------------------------------------------------ batch 21 */

/* 0x000C8680 (cdecl): scale a block's value and its 3x3 matrix by s, on
 * the x87, column by column. Returns the block. */
typedef struct {
    uint32_t unknown_0x00;
    float    value;              /* +0x04 */
    uint8_t  unknown_0x08[0x18];
    float    m[3][4];            /* +0x20  rows 16 bytes apart */
} ScaleBlock;
_Static_assert(offsetof(ScaleBlock, m) == 0x20, "ScaleBlock layout");

static void scale_block_c8680(ScaleBlock *b, double s)
{
    b->value = (float)x87_round(s * b->value);
    for (int col = 0; col < 3; col++)
        for (int row = 0; row < 3; row++)
            b->m[row][col] = (float)x87_round(s * b->m[row][col]);
}

void leaves_glue_scale_block_c8680(void)
{
    uint32_t b = guest_arg(1);
    scale_block_c8680(GUEST(ScaleBlock, b), *GUEST(float, g_esp + 4u));
    g_eax = b;
    guest_return(0);
}

int leaves_writes_scale_block_c8680(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, guest_arg(1) + 4u, 4);
    return leaves_add_range(out, max, n, guest_arg(1) + 0x20u, 0x2C);
}

/* Unlink an item from an intrusive list (batch 14) and clear its link. If
 * the link has no item the list's sentinel itself is unlinked instead (no
 * check; kept). */
static void intrusive_unlink(uint32_t list_va, uint32_t item)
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
static uint32_t intrusive_prepend(uint32_t list_va, uint32_t item)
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

/* 0x000FBF90: move an item to the head of the list at +0x44 -- the
 * counterpart of list_move_to_tail, same quirks. Returns the old first. */
static uint32_t list_move_to_head(uint32_t list_va, uint32_t item)
{
    intrusive_unlink(list_va, item);
    return intrusive_prepend(list_va, item);
}

void leaves_glue_list_move_to_head(void)
{
    uint32_t list = g_ecx + (uint32_t)offsetof(HasList44, list);
    g_edx = list_move_to_head(list, guest_arg(0));
    g_ecx = GUEST(const IntrusiveList, list)->count;  /* residue: count, old first */
    g_eax = list;
    guest_return(4);
}

int leaves_writes_list_move_to_head(GuestRange *out, int max)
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
    n = leaves_add_range(out, max, 0, e, 12);
    n = leaves_add_range(out, max, n, prev, 4);
    n = leaves_add_range(out, max, n, next + 4u, 4);
    n = leaves_add_range(out, max, n, list, 0x14);
    n = leaves_add_range(out, max, n, e2, 12);
    n = leaves_add_range(out, max, n, first + 4u, 4);
    return leaves_add_range(out, max, n, before, 4);
}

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

void leaves_glue_construct_23109c(void)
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

int leaves_writes_ecx_28b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x28); }

/* 0x000BB0F0: zero the slot holding a value in the dword array at +0x60;
 * when absent, the dword just before the array is zeroed (kept). Returns
 * the index or -1. */
typedef struct { uint8_t unknown_0x00[0x60]; DwordArray values; } HasValues60;    /* +0x60 */
_Static_assert(offsetof(HasValues60, values) == 0x60, "HasValues60 layout");

static int32_t find_dword(const DwordArray *a, uint32_t v)
{
    const uint32_t *data = GUEST(const uint32_t, a->data);
    for (int32_t i = 0; i < a->count; i++)
        if (data[i] == v)
            return i;
    return -1;
}

static int32_t clear_dword_60(DwordArray *a, uint32_t v)
{
    int32_t i = find_dword(a, v);
    GUEST(uint32_t, a->data)[i] = 0;
    return i;
}

void leaves_glue_clear_dword_60(void)
{
    DwordArray *a = &GUEST(HasValues60, g_ecx)->values;
    int32_t i = clear_dword_60(a, guest_arg(0));
    if (i >= 0)                          /* residue: the data, in ecx or edx */
        g_ecx = a->data;
    else
        g_edx = a->data;
    g_eax = (uint32_t)i;
    guest_return(4);
}

int leaves_writes_clear_dword_60(GuestRange *out, int max)
{
    const DwordArray *a = &GUEST(HasValues60, g_ecx)->values;
    return leaves_add_range(out, max, 0, a->data + 4u * (uint32_t)find_dword(a, guest_arg(0)), 4);
}

/* 0x000DA800: the usable size of a heap block from its user pointer: skip
 * back over the -1 padding dwords before it to the header's end, and take
 * the size stored two dwords before that, less the padding. 0 for null.
 * *pad = the padding dwords skipped. */
#define HEAP_PAD 0xFFFFFFFFu

static uint32_t block_usable_size(uint32_t p, uint32_t *pad)
{
    const uint32_t *w = GUEST(const uint32_t, p);
    uint32_t k = 0;
    if (!p)
        return 0;
    if (w[-1] == HEAP_PAD) {
        k = 1;
        while (w[-1 - (int32_t)k] == HEAP_PAD)
            k++;
    }
    *pad = k;
    return w[-2 - (int32_t)k] - 4u * k;
}

void leaves_glue_block_usable_size(void)
{
    uint32_t p = guest_arg(0), pad = 0;
    g_eax = block_usable_size(p, &pad);
    g_edx = p;                           /* residue: p, the header's end */
    if (p)
        g_ecx = p - 4u * pad;
    guest_return(4);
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

void leaves_glue_handle_alloc(void)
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

int leaves_writes_handle_alloc(GuestRange *out, int max)
{
    uint32_t n = GUEST_U32(HANDLE_FREE_COUNT_VA);
    int k = leaves_add_range(out, max, 0, HANDLE_FREE_COUNT_VA, 4);
    if (n) {
        int32_t idx = *GUEST(int16_t, HANDLE_FREE_STACK_VA + 2u * (n - 1u));
        k = leaves_add_range(out, max, k, HANDLE_TABLE_VA + 20u * (uint32_t)idx, 16);
    }
    return k;
}

/* 0x0010EDC0: the shorter way round between two angles, K the period at
 * 0x0022897C:
 *     d = hi - lo,  r = (K - hi) + lo,  result = d < r ? d : r     (x87)
 * hi/lo are the larger/smaller (lo = a when a <= b or unordered). d is
 * stored over the second argument's slot as a float (kept). *status = the
 * last compare's status word (taken with r pushed). */
#define ANGLE_PERIOD_VA 0x0022897Cu

static double angle_gap(double a, double b, float *b_slot, uint16_t *status)
{
    bool a_low = (x87_compare(a, b) & (X87_C0 | X87_C3)) != 0;
    double hi = a_low ? b : a, lo = a_low ? a : b, r;
    float d = (float)x87_round(hi - lo);
    uint16_t cc;
    *b_slot = d;
    r = x87_round(x87_round((double)*GUEST(float, ANGLE_PERIOD_VA) - hi) + lo);
    guest_push_st0(r);
    cc = x87_compare((double)d, r);
    *status = x87_status_word();
    guest_pop_st0();
    return (cc & (X87_C0 | X87_C2)) == X87_C0 ? (double)d : r;
}

void leaves_glue_angle_gap(void)
{
    uint16_t sw;
    double r = angle_gap(*GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u), GUEST(float, g_esp + 8u), &sw);
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(8);
    guest_return_st0(r);
}

/* 0x000D99E0: grow a span by a freed block adjacent to it: the bottom
 * moves down when the block ends at it, then the top moves up when the
 * block starts at it. Nothing for a null block or size 0. */
static void span_absorb(Span8 *s, uint32_t p, uint32_t n)
{
    if (!p || !n)
        return;
    if (p == s->lo - n)
        s->lo -= n;
    if (p == s->hi)
        s->hi += n;
}

void leaves_glue_span_absorb(void)
{
    Span8 *s = GUEST(Span8, g_ecx);
    uint32_t p = guest_arg(0), n = guest_arg(1);
    span_absorb(s, p, n);
    g_edx = p;                           /* residue: p; the top */
    if (p && n)
        g_eax = s->hi;
    guest_return(8);
}

/* 0x000C8210: scale the three rows by the vector's x, all four lanes, SSE
 * single; x is re-read per row. */
static void scale_rows_by_x(Mat34F *m, const float *v)
{
    for (int k = 0; k < 3; k++) {
        float s = v[0], r[4];
        for (int i = 0; i < 4; i++)
            r[i] = s * m->m[k][i];
        memcpy(m->m[k], r, sizeof r);
    }
}

void leaves_glue_scale_rows_by_x(void)
{
    uint32_t v = guest_arg(0);
    scale_rows_by_x(GUEST(Mat34F, g_ecx), GUEST(const float, v));
    g_eax = v;
    guest_return(4);
}

/* ------------------------------------------------------------ batch 22 */

/* 0x0011D260: default constructor of the class with the vtable at
 * 0x00236B94: zeros (+0x0C..+0x18 untouched) and an enabled flag. */
#define VTABLE_236B94 0x00236B94u

typedef struct {
    uint32_t vtable;
    uint32_t field_0x04;         /* +0x04 */
    uint32_t field_0x08;         /* +0x08 */
    uint32_t unknown_0x0C[4];
    uint32_t zero[9];            /* +0x1C .. +0x3C */
    uint8_t  enabled;            /* +0x40 */
} Class236B94;
_Static_assert(offsetof(Class236B94, zero) == 0x1C, "Class236B94 layout");
_Static_assert(offsetof(Class236B94, enabled) == 0x40, "Class236B94 layout");

static void construct_236b94(Class236B94 *d)
{
    d->vtable = VTABLE_236B94;
    d->field_0x04 = 0;
    d->field_0x08 = 0;
    memset(d->zero, 0, sizeof d->zero);
    d->enabled = 1;
}

void leaves_glue_construct_236b94(void)
{
    construct_236b94(GUEST(Class236B94, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

int leaves_writes_ecx_41(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x41); }

/* 0x000D9A10: a span's bottom or top. */
static uint32_t span_edge(const Span8 *s, bool bottom) { return bottom ? s->lo : s->hi; }

void leaves_glue_pick_8_or_c(void) { g_eax = span_edge(GUEST(Span8, g_ecx), *GUEST(uint8_t, g_esp + 4u) != 0); guest_return(4); }

/* 0x000FA450: constructor with an owner: an empty list head, zeros, a block
 * of ten floats in a fixed pattern of ones and zeros, and more zeros. */
typedef struct {
    SmallList list;              /* +0x00 */
    uint32_t  owner;             /* +0x0C */
    uint32_t  zero_10[6];        /* +0x10 .. +0x24 */
    uint32_t  pattern[10];       /* +0x28 .. +0x4C  floats, as bits */
    uint32_t  zero_50[8];        /* +0x50 .. +0x6C */
} ClassFA450;
_Static_assert(offsetof(ClassFA450, owner) == 0x0C, "ClassFA450 layout");
_Static_assert(offsetof(ClassFA450, pattern) == 0x28, "ClassFA450 layout");
_Static_assert(sizeof(ClassFA450) == 0x70, "ClassFA450 size");

static void construct_fa450(ClassFA450 *d, uint32_t d_va, uint32_t owner)
{
    static const bool is_one[10] = { 1, 0, 0, 1, 0, 1, 0, 1, 0, 1 };
    uint32_t one = GUEST_U32(CONST_ONE_VA);
    d->owner = owner;
    d->list.next = d_va;
    d->list.prev = d_va;
    d->list.count = 0;
    memset(d->zero_10, 0, sizeof d->zero_10);
    for (int i = 0; i < 10; i++)
        d->pattern[i] = is_one[i] ? one : 0u;
    memset(d->zero_50, 0, sizeof d->zero_50);
}

void leaves_glue_construct_fa450(void)
{
    uint32_t d = g_ecx;
    construct_fa450(GUEST(ClassFA450, d), d, guest_arg(0));
    g_eax = d;
    g_ecx = d + 0x48u;                   /* residue: pattern[8]'s address */
    g_edx = 0;
    guest_return(4);
}

int leaves_writes_ecx_70(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x70); }

/* 0x000B9B90: strlen. */
static uint32_t strlen_b9b90(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}

void leaves_glue_strlen_b9b90(void)
{
    uint32_t p = guest_arg(0);
    g_eax = strlen_b9b90(GUEST(const char, p));
    g_ecx &= ~0xFFu;                     /* residue: cl = 0, edx = p + 1 */
    g_edx = p + 1u;
    guest_return(0);
}

/* 0x00117FD0: append an item to the intrusive list this is (batch 14);
 * *out := the link. */
static uint32_t list_append_out(uint32_t list_va, uint32_t item, uint32_t *out)
{
    intrusive_append(list_va, item);
    *out = GUEST(const IntrusiveList, list_va)->link_offset + item;
    return *out;
}

void leaves_glue_list_append_out(void)
{
    uint32_t out = guest_arg(0);
    g_edx = list_append_out(g_ecx, guest_arg(1), GUEST(uint32_t, out));   /* residue: the link */
    g_eax = out;
    guest_return(8);
}

int leaves_writes_list_append_out(GuestRange *out, int max)
{
    uint32_t e = GUEST_U32(g_ecx + 0x0Cu) + guest_arg(1);
    int n = leaves_add_range(out, max, 0, g_ecx, 0x14);
    if (e)
        n = leaves_add_range(out, max, n, e, 12);
    n = leaves_add_range(out, max, n, GUEST_U32(g_ecx + 4u), 4);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x000C2280: attach a source; when there is one, take its value at +0x0C
 * and three of its vectors (the first with w cleared). */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t field_0x0C;         /* +0x0C */
    uint8_t  unknown_0x10[0x10];
    uint32_t vector_20[4];       /* +0x20 */
    uint8_t  unknown_0x30[0x30];
    uint32_t vector_60[4];       /* +0x60 */
    uint32_t vector_70[4];       /* +0x70 */
    uint8_t  unknown_0x80[0x40];
    uint32_t source;             /* +0xC0  SourcedC0 *, may be 0 */
} SourcedC0;
_Static_assert(offsetof(SourcedC0, vector_20) == 0x20, "SourcedC0 layout");
_Static_assert(offsetof(SourcedC0, vector_60) == 0x60, "SourcedC0 layout");
_Static_assert(offsetof(SourcedC0, source) == 0xC0, "SourcedC0 layout");

static void attach_source_c0(SourcedC0 *d, uint32_t source)
{
    const SourcedC0 *s;
    d->source = source;
    if (!source)
        return;
    s = GUEST(const SourcedC0, source);
    d->field_0x0C = s->field_0x0C;
    memcpy(d->vector_20, s->vector_20, 16);
    d->vector_20[3] = 0;
    memcpy(d->vector_70, s->vector_70, 16);
    memcpy(d->vector_60, s->vector_60, 16);
}

void leaves_glue_attach_source_c0(void)
{
    uint32_t s = guest_arg(0);
    attach_source_c0(GUEST(SourcedC0, g_ecx), s);
    if (s)
        g_edx = GUEST(const SourcedC0, s)->field_0x0C;   /* residue */
    g_eax = s;
    guest_return(4);
}

int leaves_writes_attach_source_c0(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0xC0u, 4);
    n = leaves_add_range(out, max, n, g_ecx + 0x0Cu, 4);
    n = leaves_add_range(out, max, n, g_ecx + 0x20u, 16);
    return leaves_add_range(out, max, n, g_ecx + 0x60u, 32);
}

/* 0x000AB300 */
void leaves_glue_is_one_of_four_ids_c(void)
{
    static const uint32_t ids[] = { 0x0634F863u, 0xDB41E9CFu, 0x87995035u, 0x3DE32CEDu };
    glue_id_in_set(ids, 4);
}

/* 0x000C7970: fill a layout descriptor for n entries: sizes n * 48 + 0x80
 * and (n + 2) * 48, n * 4 + 0x2C, and n + 2 -- the last three one step
 * larger for n >= 2. The descriptor is cleared (with 0x18 in its third
 * word) before it is filled (kept). */
typedef struct { uint32_t a, b, c, d; } LayoutDesc;
typedef struct { uint8_t unknown_0x00[0x94]; int32_t count; } LayoutOwner;        /* +0x94 */
_Static_assert(offsetof(LayoutOwner, count) == 0x94, "LayoutOwner layout");

static void layout_desc(const LayoutOwner *o, LayoutDesc *out)
{
    uint32_t n = (uint32_t)o->count;
    uint32_t b = (n + 2u) * 48u, c = n * 4u + 0x2Cu, d = n + 2u;
    out->a = 0;
    out->b = 0;
    out->d = 0;
    out->c = 0x18u;
    out->a = n * 48u + 0x80u;
    if (o->count >= 2) {
        b += 0x20u;
        c += 4u;
        d += 1u;
    }
    out->b = b;
    out->c = c;
    out->d = d;
}

void leaves_glue_layout_desc(void)
{
    const LayoutOwner *o = GUEST(LayoutOwner, g_ecx);
    uint32_t out = guest_arg(0);
    layout_desc(o, GUEST(LayoutDesc, out));
    g_ecx = (uint32_t)o->count;          /* residue */
    g_edx = GUEST(const LayoutDesc, out)->d;
    g_eax = out;
    guest_return(4);
}

/* 0x00121C70: default constructor of the class with the vtable at
 * 0x00236FA8. */
#define VTABLE_236FA8 0x00236FA8u

typedef struct { uint32_t vtable; uint32_t field_0x04; } Class236FA8;

static void construct_236fa8(Class236FA8 *d)
{
    d->vtable = VTABLE_236FA8;
    d->field_0x04 = 0;
}

void leaves_glue_construct_236fa8(void) { construct_236fa8(GUEST(Class236FA8, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* ------------------------------------------------------------ batch 23 */

/* 0x000B9BF0: memset. Returns c replicated into all four bytes (not dst). */
static uint32_t memset_b9bf0(uint8_t *dst, uint8_t c, uint32_t n)
{
    memset(dst, c, n);
    return c * 0x01010101u;
}

void leaves_glue_memset_b9bf0(void)
{
    uint32_t n = guest_arg(2);
    g_eax = memset_b9bf0(GUEST(uint8_t, guest_arg(0)), *GUEST(uint8_t, g_esp + 8u), n);
    g_ecx = 0;                           /* residue */
    g_edx = n;
    guest_return(0);
}

int leaves_writes_memset_b9bf0(GuestRange *out, int max)
{
    uint32_t n = guest_arg(2);
    if (n > 7u * 512u)
        return -1;
    return n ? leaves_add_range(out, max, 0, guest_arg(0), n) : 0;
}

/* 0x0007DED0: set the value of one 0x70-byte record, in this object's
 * record set and -- when mirrored -- in the mirror's too (the mirror's
 * first). Each value goes through an x87 load/store. */
typedef struct { uint8_t unknown_0x00[0x10]; float value; uint8_t unknown_0x14[0x5C]; } Rec70;
typedef struct { uint32_t unknown_0x00[2]; uint32_t records; } Rec70Set;           /* +0x08: Rec70[], may be 0 */
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t set; } Rec70Holder;          /* +0x28: Rec70Set * */
typedef struct {
    uint8_t  unknown_0x000[0x28];
    uint32_t set;                /* +0x28  Rec70Set * */
    uint8_t  unknown_0x02C[0x2EC - 0x2C];
    uint32_t mirror;             /* +0x2EC Rec70Holder * */
    uint8_t  unknown_0x2F0[0x0C];
    uint32_t mirrored;           /* +0x2FC */
} Rec70Owner;
_Static_assert(sizeof(Rec70) == 0x70, "Rec70 size");
_Static_assert(offsetof(Rec70Owner, mirror) == 0x2EC, "Rec70Owner layout");
_Static_assert(offsetof(Rec70Owner, mirrored) == 0x2FC, "Rec70Owner layout");

static uint32_t rec70_mirror_records(const Rec70Owner *o)
{
    if (!o->mirrored)
        return 0;
    return GUEST(const Rec70Set, GUEST(const Rec70Holder, o->mirror)->set)->records;
}

static uint32_t rec70_records(const Rec70Owner *o) { return GUEST(const Rec70Set, o->set)->records; }

static void set_rec70_10(const Rec70Owner *o, uint32_t idx, float v)
{
    uint32_t mirror = rec70_mirror_records(o), own;
    if (mirror)
        GUEST(Rec70, mirror)[idx].value = x87_float_copy(v);
    own = rec70_records(o);
    if (own)
        GUEST(Rec70, own)[idx].value = x87_float_copy(v);
}

void leaves_glue_set_rec70_10(void)
{
    const Rec70Owner *o = GUEST(Rec70Owner, g_ecx);
    uint32_t idx = guest_arg(1);
    set_rec70_10(o, idx, *GUEST(float, g_esp + 4u));
    g_ecx = o->set;                      /* residue: the set, its records, the offset */
    g_eax = rec70_records(o);
    g_edx = g_eax ? idx * (uint32_t)sizeof(Rec70) : idx;
    guest_return(8);
}

int leaves_writes_set_rec70_10(GuestRange *out, int max)
{
    const Rec70Owner *o = GUEST(Rec70Owner, g_ecx);
    uint32_t idx = guest_arg(1), a = rec70_mirror_records(o), b = rec70_records(o);
    int n = 0;
    if (a)
        n = leaves_add_range(out, max, n, idx * 0x70u + a + 0x10u, 4);
    if (b)
        n = leaves_add_range(out, max, n, idx * 0x70u + b + 0x10u, 4);
    return n;
}

/* 0x0003A4B0 / 0x0003A4F0: constructors of two small classes (vtables
 * 0x00228A40 and 0x00228A50) taking their values by reference. */
#define VTABLE_228A40 0x00228A40u
#define VTABLE_228A50 0x00228A50u

typedef struct { uint32_t vtable; uint32_t a, b; } Class228A40;
typedef struct { uint32_t vtable; uint32_t a; } Class228A50;

static void construct_228a40(Class228A40 *d, const uint32_t *a, const uint32_t *b)
{
    d->vtable = VTABLE_228A40;
    d->a = *a;
    d->b = *b;
}

void leaves_glue_construct_228a40(void)
{
    uint32_t b = guest_arg(1);
    construct_228a40(GUEST(Class228A40, g_ecx), GUEST(const uint32_t, guest_arg(0)), GUEST(const uint32_t, b));
    g_eax = g_ecx;
    g_ecx = b;                           /* residue */
    g_edx = GUEST(const Class228A40, g_eax)->b;
    guest_return(8);
}

int leaves_writes_ecx_12c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 12); }

static void construct_228a50(Class228A50 *d, const uint32_t *a)
{
    d->vtable = VTABLE_228A50;
    d->a = *a;
}

void leaves_glue_construct_228a50(void)
{
    uint32_t a = guest_arg(0);
    construct_228a50(GUEST(Class228A50, g_ecx), GUEST(const uint32_t, a));
    g_eax = g_ecx;
    g_ecx = a;                           /* residue */
    g_edx = GUEST(const Class228A50, g_eax)->a;
    guest_return(4);
}

/* 0x0003A320: default constructor of the class with the vtable at
 * 0x00226F44: zeros and a cleared flag. */
#define VTABLE_226F44 0x00226F44u

typedef struct { uint32_t vtable; uint32_t field_0x04, field_0x08, field_0x0C; uint8_t flag; } Class226F44;
_Static_assert(offsetof(Class226F44, flag) == 0x10, "Class226F44 layout");

static void construct_226f44(Class226F44 *d)
{
    d->vtable = VTABLE_226F44;
    d->field_0x04 = 0;
    d->field_0x08 = 0;
    d->flag = 0;
    d->field_0x0C = 0;
}

void leaves_glue_construct_226f44(void)
{
    construct_226f44(GUEST(Class226F44, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

/* 0x00087F30 */
void leaves_glue_is_one_of_five_ids_b(void)
{
    static const uint32_t ids[] = { 0x684CEB37u, 0xF6A6AE70u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 5);
}

/* Two node classes (vtables 0x002315F0 and 0x00231B10) share a head after
 * NodeBase: an index (-1 = none), zeros, two values, a pointer to the node
 * itself, and a triple ending in a "lowest" marker (INT32_MIN). */
typedef struct { uint32_t field_0x00, field_0x04; int32_t lowest; } MarkedTriple;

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

void leaves_glue_construct_231b10(void)
{
    uint32_t d = g_ecx;
    const Descriptor231B10 *s = GUEST(Descriptor231B10, guest_arg(0));
    construct_231b10(GUEST(Node231B10, d), d, s);
    g_ecx = s->first;                    /* residue */
    g_edx = 0x80000000u;
    g_eax = d;
    guest_return(4);
}

int leaves_writes_ecx_8c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x8C); }

/* 0x0004B120: set a vector: into the dirty values (marking it dirty) when
 * the mode object says so, else into the other object's vector. Returns
 * the destination: the dirty values, or the other vector's address. */
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t v[4]; } Vec4At40;           /* +0x40 */
typedef struct { uint32_t unknown_0x00; uint32_t to_values; } VecMode;            /* +0x04 */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t mode;               /* +0x0C  VecMode * */
    uint32_t values;             /* +0x10  DirtyValues * */
    uint8_t  unknown_0x14[0x28];
    uint32_t other;              /* +0x3C  Vec4At40 * */
} VecSetter;
_Static_assert(offsetof(Vec4At40, v) == 0x40, "Vec4At40 layout");
_Static_assert(offsetof(VecSetter, values) == 0x10, "VecSetter layout");
_Static_assert(offsetof(VecSetter, other) == 0x3C, "VecSetter layout");

static uint32_t set_vec_4b120(const VecSetter *s, const uint32_t *v)
{
    if (GUEST(const VecMode, s->mode)->to_values) {
        DirtyValues *d = GUEST(DirtyValues, s->values);
        memcpy(d->value_38, v, 16);
        d->dirty |= DIRTY_VALUE_38;
        return s->values;
    }
    memcpy(GUEST(Vec4At40, s->other)->v, v, 16);
    return s->other + (uint32_t)offsetof(Vec4At40, v);
}

void leaves_glue_set_vec_4b120(void)
{
    const uint32_t *v = GUEST(const uint32_t, guest_arg(0));
    g_eax = set_vec_4b120(GUEST(VecSetter, g_ecx), v);
    g_edx = v[2];                        /* residue: the last two words */
    g_ecx = v[3];
    guest_return(4);
}

int leaves_writes_set_vec_4b120(GuestRange *out, int max)
{
    uint32_t s = g_ecx;
    if (GUEST_U32(GUEST_U32(s + 0x0Cu) + 4u))
        return leaves_add_range(out, max, 0, GUEST_U32(s + 0x10u) + 0x38u, 0x18);
    return leaves_add_range(out, max, 0, GUEST_U32(s + 0x3Cu) + 0x40u, 16);
}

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

void leaves_glue_construct_2315f0(void)
{
    uint32_t d = g_ecx, parent = guest_arg(0);
    construct_2315f0(GUEST(IndexedNode, d), d, parent, guest_arg(1));
    g_eax = d;
    g_ecx = 0;                           /* residue */
    g_edx = parent;
    guest_return(8);
}

int leaves_writes_construct_2315f0(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 0x3C);
    if (guest_arg(0))
        n = leaves_add_range(out, max, n, guest_arg(0) + 6u, 2);
    return n;
}

/* ------------------------------------------------------------ batch 24 */

/* 0x0011EEA0: reset_114 without field_0x130. */
static void reset_114b(Reset114 *o)
{
    o->flag_0x12D = 0;
    o->flag_0x12C = 0;
    o->field_0x114 = 0;
    o->field_0x118 = 0;
}

void leaves_glue_reset_114b(void) { reset_114b(GUEST(Reset114, g_ecx)); g_eax = 0; guest_return(0); }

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

void leaves_glue_list_60_find(void)
{
    g_eax = list_60_find(g_ecx, guest_arg(0), *GUEST(uint8_t, g_esp + 8u) != 0);
    guest_return(8);
}

/* 0x000D7CB0: a cubic in t = x * scale:
 *     ((c0 t + c1) t + c2) t + c3          (x87, rounded each step)
 * ST0. */
typedef struct {
    float c[4];                  /* +0x00 */
    float scale;                 /* +0x10  1 / duration */
    float duration;              /* +0x14 */
} Cubic;
_Static_assert(offsetof(Cubic, duration) == 0x14, "Cubic layout");

static double cubic_d7cb0(const Cubic *k, double x)
{
    double t = x87_round(x * k->scale);
    double r = x87_round(x87_round(t * k->c[0]) + k->c[1]);
    r = x87_round(x87_round(r * t) + k->c[2]);
    return x87_round(x87_round(r * t) + k->c[3]);
}

void leaves_glue_cubic_d7cb0(void)
{
    double r = cubic_d7cb0(GUEST(Cubic, g_ecx), *GUEST(float, g_esp + 4u));
    guest_return(4);
    guest_return_st0(r);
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

void leaves_glue_list_44_find_2c(void)
{
    g_eax = list_44_find_2c(g_ecx + (uint32_t)offsetof(HasList44, list), guest_arg(0));
    guest_return(4);
}

/* 0x00021380: wrap x against a bound K by a period P (0x002276E0 and
 * 0x00245208): while x < K add P, then while x > K subtract P (a NaN
 * passes through). x87, rounded each step. *status = the last compare's
 * status word, taken with x pushed. */
#define WRAP_BOUND_VA  0x002276E0u
#define WRAP_PERIOD_VA 0x00245208u

static double wrap_21380(double x, uint16_t *status)
{
    double k = *GUEST(float, WRAP_BOUND_VA), p = *GUEST(float, WRAP_PERIOD_VA);
    while ((x87_compare(x, k) & (X87_C0 | X87_C2)) == X87_C0)
        x = x87_round(x + p);
    while (!(x87_compare(x, k) & (X87_C0 | X87_C3)))
        x = x87_round(x - p);
    guest_push_st0(x);
    x87_compare(x, k);
    *status = x87_status_word();
    guest_pop_st0();
    return x;
}

void leaves_glue_wrap_21380(void)
{
    uint16_t sw;
    double x = wrap_21380(*GUEST(float, g_esp + 4u), &sw);
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(4);
    guest_return_st0(x);
}

/* 0x000E33D0: insert into an OpenMap (batch 13), key and value passed by
 * reference: take the first free slot from key & mask, count it, and fill
 * the entry -- unless its address is null. Returns the entry's address. */
static uint32_t hash_insert(OpenMap *map, const uint32_t *key, const uint32_t *value)
{
    uint32_t i = map_probe_free(map, *key), e;
    map->count++;
    GUEST(uint32_t, map->free)[i] = 0;
    e = map->entries + i * (uint32_t)sizeof(KeyValuePair);
    if (e) {
        GUEST(KeyValuePair, e)->key = *key;
        GUEST(KeyValuePair, e)->value = *value;
    }
    return e;
}

void leaves_glue_hash_insert(void)
{
    uint32_t out = guest_arg(0), vp = guest_arg(2);
    uint32_t e = hash_insert(GUEST(OpenMap, g_ecx), GUEST(const uint32_t, guest_arg(1)), GUEST(const uint32_t, vp));
    GUEST_U32(out) = e;
    if (e)
        g_edx = GUEST_U32(vp);           /* residue */
    g_ecx = e;
    g_eax = out;
    guest_return(12);
}

int leaves_writes_hash_insert(GuestRange *out, int max)
{
    const OpenMap *map = GUEST(const OpenMap, g_ecx);
    uint32_t i = map_probe_free(map, GUEST_U32(guest_arg(1)));
    uint32_t e = map->entries + i * 8u;
    int n = leaves_add_range(out, max, 0, g_ecx + 0x0Cu, 4);
    n = leaves_add_range(out, max, n, map->free + 4u * i, 4);
    if (e)
        n = leaves_add_range(out, max, n, e, 8);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x000DB5E0: in mode 0x16, raise bit 1 of the flags and install the two
 * mode handlers (guest functions 0x000DB450 and 0x000DB150). */
#define MODE_16_HANDLER_A 0x000DB450u
#define MODE_16_HANDLER_B 0x000DB150u
enum { MODE_16 = 0x16, MODE_16_FLAG = 0x02 };

typedef struct {
    uint8_t  unknown_0x0000[0x1C];
    uint32_t handler_a;          /* +0x1C */
    uint32_t handler_b;          /* +0x20 */
    uint8_t  unknown_0x0024[0x1A28 - 0x24];
    uint32_t mode;               /* +0x1A28 */
    uint8_t  unknown_0x1A2C[0x4A30 - 0x1A2C];
    uint32_t flags;              /* +0x4A30 */
} ModeHandlers;
_Static_assert(offsetof(ModeHandlers, mode) == 0x1A28, "ModeHandlers layout");
_Static_assert(offsetof(ModeHandlers, flags) == 0x4A30, "ModeHandlers layout");

static void mode16_handlers(ModeHandlers *o)
{
    if (o->mode != MODE_16)
        return;
    o->flags |= MODE_16_FLAG;
    o->handler_a = MODE_16_HANDLER_A;
    o->handler_b = MODE_16_HANDLER_B;
}

void leaves_glue_mode16_handlers(void) { mode16_handlers(GUEST(ModeHandlers, g_ecx)); guest_return(4); }

int leaves_writes_mode16_handlers(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x4A30u, 4);
    return leaves_add_range(out, max, n, g_ecx + 0x1Cu, 8);
}

/* 0x0011D740: three counters back to 1, a fourth to 0, and bit 2 of the
 * flags cleared. */
typedef struct {
    uint8_t  unknown_0x00[0xC4];
    uint16_t counter[4];         /* +0xC4 */
    uint32_t unknown_0xCC;
    uint32_t flags;              /* +0xD0 */
} CountersC4;
_Static_assert(offsetof(CountersC4, counter) == 0xC4, "CountersC4 layout");
_Static_assert(offsetof(CountersC4, flags) == 0xD0, "CountersC4 layout");

static void reset_c4(CountersC4 *o)
{
    o->counter[2] = 1;
    o->counter[1] = 1;
    o->counter[0] = 1;
    o->counter[3] = 0;
    o->flags &= ~4u;
}

void leaves_glue_reset_c4(void) { reset_c4(GUEST(CountersC4, g_ecx)); g_eax = 1; guest_return(0); }

int leaves_writes_ecx_c4_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0xC4u, 16); }

/* A shared string: the data pointer is what objects hold; a 12-byte header
 * before it carries the length (data - 0x0C) and a reference count (data -
 * 4). */
typedef struct { int32_t length; uint32_t unknown_0x04; uint32_t refs; } SharedStringHeader;

static SharedStringHeader *shared_string_header(uint32_t data)
{
    return GUEST(SharedStringHeader, data - (uint32_t)sizeof(SharedStringHeader));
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

void leaves_glue_construct_23e03c(void)
{
    uint32_t parent = guest_arg(1);
    construct_23e03c(GUEST(NamedNode, g_ecx), GUEST_U32(guest_arg(0)), parent);
    g_eax = g_ecx;
    g_ecx = parent;                      /* residue */
    g_edx = 0;
    guest_return(8);
}

int leaves_writes_construct_23e03c(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 0x24);
    n = leaves_add_range(out, max, n, GUEST_U32(guest_arg(0)) - 4u, 4);
    n = leaves_add_range(out, max, n, NAMED_NODE_LIVE_VA, 4);
    if (guest_arg(1))
        n = leaves_add_range(out, max, n, guest_arg(1) + 6u, 2);
    return n;
}

/* ------------------------------------------------------------ batch 25 */

/* 0x000B9C20: is the C string a prefix of this shared string? Lengths are
 * compared signed; an empty prefix matches. */
static bool string_starts_with(uint32_t data, const uint8_t *prefix)
{
    const uint8_t *s = GUEST(const uint8_t, data);
    int32_t len = shared_string_header(data)->length;
    if (!prefix[0])
        return true;
    for (int32_t i = 0;; ) {
        if (i >= len || s[i] != prefix[i])
            return false;
        i++;
        if (!prefix[i])
            return true;
    }
}

void leaves_glue_string_starts_with(void)
{
    uint32_t out = guest_arg(0);
    const uint8_t *prefix = GUEST(const uint8_t, guest_arg(1));
    *GUEST(uint8_t, out) = prefix[0] ? string_starts_with(GUEST_U32(g_ecx), prefix) : true;
    g_eax = out;
    guest_return(8);
}

/* 0x000D7870: copy the 3x3 part of a 3x4 matrix (w lanes untouched). */
static void copy_rows3x3(Mat34Bits *d, const Mat34Bits *s)
{
    for (int r = 0; r < 3; r++)
        memcpy(d->m[r], s->m[r], 12);
}

void leaves_glue_copy_rows3x3(void)
{
    const Mat34Bits *s = GUEST(Mat34Bits, guest_arg(0));
    copy_rows3x3(GUEST(Mat34Bits, g_ecx), s);
    g_edx = s->m[2][1];                  /* residue: the last two words */
    g_eax = g_ecx;
    g_ecx = s->m[2][2];
    guest_return(4);
}

/* 0x0011D500: constructor of the class with the vtable at 0x00236BCC. */
#define VTABLE_236BCC 0x00236BCCu

typedef struct { uint32_t vtable; uint32_t value; } Class236BCC;

static void construct_236bcc(Class236BCC *d, uint32_t value)
{
    d->vtable = VTABLE_236BCC;
    d->value = value;
}

void leaves_glue_construct_236bcc(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);                /* residue */
    construct_236bcc(GUEST(Class236BCC, d), g_ecx);
    g_eax = d;
    guest_return(4);
}

/* A pool of objects chained through +0xC0: a live list and a free list,
 * and a count of objects released. */
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t next; } PooledObject;       /* +0xC0 */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t live;               /* +0x04  PooledObject * */
    uint32_t free;               /* +0x08 */
    uint32_t unknown_0x0C;
    uint32_t released;           /* +0x10 */
} ObjectPool;
_Static_assert(offsetof(PooledObject, next) == 0xC0, "PooledObject layout");

/* The object before obj on the live list (0 when obj is first). */
static uint32_t live_list_prev(const ObjectPool *pool, uint32_t obj, bool *found)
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

void leaves_glue_release_to_free_list(void)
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

int leaves_writes_release_to_free_list(GuestRange *out, int max)
{
    uint32_t obj = guest_arg(0), prev;
    bool found;
    int n;
    if (!obj)
        return 0;
    prev = live_list_prev(GUEST(const ObjectPool, g_ecx), obj, &found);
    if (!found)
        return 0;
    n = leaves_add_range(out, max, 0, g_ecx + 4u, 0x10);
    n = leaves_add_range(out, max, n, obj + 0xC0u, 4);
    if (prev)
        n = leaves_add_range(out, max, n, prev + 0xC0u, 4);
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

void leaves_glue_list_unlink_out(void)
{
    uint32_t out = guest_arg(0);
    uint32_t next = list_unlink_out(GUEST(IntrusiveList, g_ecx), guest_arg(1));
    GUEST_U32(out) = next;
    g_edx = next;                        /* residue */
    g_eax = out;
    guest_return(8);
}

int leaves_writes_list_unlink_out(GuestRange *out, int max)
{
    uint32_t node = guest_arg(1);
    int n = leaves_add_range(out, max, 0, node, 12);
    n = leaves_add_range(out, max, n, GUEST_U32(node + 4u), 4);
    n = leaves_add_range(out, max, n, GUEST_U32(node) + 4u, 4);
    n = leaves_add_range(out, max, n, g_ecx + 0x10u, 4);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x000E7AC0: default constructor of the class with the vtable at
 * 0x002348F0: zeros, a 3, and more zeros. */
#define VTABLE_2348F0 0x002348F0u

typedef struct {
    uint32_t vtable;
    uint32_t zero[3];            /* +0x04 */
    uint32_t field_0x10;         /* +0x10  3 */
    uint32_t unknown_0x14;
    uint16_t field_0x18;         /* +0x18 */
    uint16_t unknown_0x1A;
    uint32_t unknown_0x1C;
    uint32_t field_0x20;         /* +0x20 */
    uint32_t field_0x24;         /* +0x24 */
} Class2348F0;
_Static_assert(offsetof(Class2348F0, field_0x24) == 0x24, "Class2348F0 layout");

static void construct_2348f0(Class2348F0 *d)
{
    memset(d->zero, 0, sizeof d->zero);
    d->field_0x10 = 3;
    d->field_0x18 = 0;
    d->vtable = VTABLE_2348F0;
    d->field_0x20 = 0;
    d->field_0x24 = 0;
}

void leaves_glue_construct_2348f0(void)
{
    construct_2348f0(GUEST(Class2348F0, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

/* 0x00146070: an empty marked triple (batch 23): {0, 0, INT32_MIN}. */
static void init_empty_sentinel(MarkedTriple *t)
{
    t->field_0x00 = 0;
    t->field_0x04 = 0;
    t->lowest = INT32_MIN;
}

void leaves_glue_init_empty_sentinel(void) { init_empty_sentinel(GUEST(MarkedTriple, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* 0x000FF340: push {owner, value} onto a ten-deep stack of 12-byte records.
 * Returns the record's address, or 0 when full. */
typedef struct { uint32_t owner, value, unknown_0x08; } Rec12;
typedef struct {
    uint32_t owner;              /* +0x00 */
    uint8_t  unknown_0x04[0x178];
    uint32_t count;              /* +0x17C */
    Rec12    stack[10];          /* +0x180 */
} Rec12Stack;
_Static_assert(offsetof(Rec12Stack, count) == 0x17C, "Rec12Stack layout");
_Static_assert(offsetof(Rec12Stack, stack) == 0x180, "Rec12Stack layout");

static uint32_t push_rec12(Rec12Stack *s, uint32_t s_va, uint32_t value)
{
    uint32_t n = s->count;
    if (n >= 10u)
        return 0;
    s->stack[n].owner = s->owner;
    s->stack[n].value = value;
    s->count = n + 1u;
    return s_va + (uint32_t)offsetof(Rec12Stack, stack) + n * (uint32_t)sizeof(Rec12);
}

void leaves_glue_push_rec12(void)
{
    Rec12Stack *s = GUEST(Rec12Stack, g_ecx);
    g_eax = push_rec12(s, g_ecx, guest_arg(0));
    if (g_eax)
        g_edx = s->count;                /* residue */
    guest_return(4);
}

int leaves_writes_push_rec12(GuestRange *out, int max)
{
    uint32_t n = GUEST_U32(g_ecx + 0x17Cu);
    if (n >= 10u)
        return 0;
    return leaves_add_range(out, max, 0, g_ecx + 0x17Cu, 4u + n * 12u + 8u);
}

/* 0x0002E9D0 */
void leaves_glue_is_one_of_eight_ids(void)
{
    static const uint32_t ids[] = { 0x6B967D94u, 0x23E82F44u, 0x020AE7D2u, 0x09768C99u,
                                    0x3EAB94DEu, 0x7DAC3C5Au, 0x9F0255D3u, 0xF74BA7A2u };
    glue_id_in_set(ids, 8);
}

/* ------------------------------------------------------------ batch 26 */

/* 0x0007DCD0: the bit for an id: 1 << i for the id at index i of the
 * eight-entry table at 0x0022C85C. Returns i, or 8 when it is not listed. */
#define ID_BIT_TABLE_VA 0x0022C85Cu

static uint32_t id_bit_index(uint32_t id)
{
    const uint32_t *table = GUEST(const uint32_t, ID_BIT_TABLE_VA);
    uint32_t i = 0;
    while (i < 8 && table[i] != id)
        i++;
    return i;
}

void leaves_glue_id_bit_22c85c(void)
{
    uint32_t id = g_ecx, i = id_bit_index(id);
    g_ecx = i;
    g_eax = i < 8 ? 1u << i : id & ~0xFFu;   /* not listed: al = 0 over the id */
    guest_return(0);
}

/* 0x000B8830: a quaternion from an axis and an angle:
 *     a = angle * k  (k at 0x00225C3C, x87);  q = axis * sin a;  q.w = cos a
 * the multiply in SSE single, sin and cos rounded to float. */
#define HALF_ANGLE_VA 0x00225C3Cu

static void quat_from_axis_angle(float *q, const float *axis, double angle)
{
    double a = x87_round(angle * *GUEST(float, HALF_ANGLE_VA));
    float s = (float)x87_fsin(a), r[4];
    for (int i = 0; i < 4; i++)
        r[i] = s * axis[i];
    memcpy(q, r, sizeof r);
    q[3] = (float)x87_fcos(a);
}

void leaves_glue_quat_from_axis_angle(void)
{
    uint32_t axis = guest_arg(0);
    quat_from_axis_angle(GUEST(float, g_ecx), GUEST(const float, axis), *GUEST(float, g_esp + 8u));
    g_eax = axis;
    guest_return(8);
}

/* 0x000D9F90: is +0x04 nonzero? */
typedef struct { uint32_t unknown_0x00; uint32_t value; } Word4;                   /* +0x04 */

static bool nonzero_04(const Word4 *o) { return o->value != 0; }

void leaves_glue_nonzero_04(void)
{
    const Word4 *o = GUEST(Word4, g_ecx);
    g_eax = nonzero_04(o);
    g_edx = o->value;                    /* residue */
    guest_return(0);
}

/* 0x000DA4A0: take a held pair into *a, *b and clear it. Returns false
 * when nothing is held (first == 0). The third argument is unused. */
typedef struct { uint32_t unknown_0x00; uint32_t first, second; } HeldPair;        /* +0x04, +0x08 */

static bool take_pair_4(HeldPair *p, uint32_t *a, uint32_t *b)
{
    if (!p->first)
        return false;
    *a = p->first;
    *b = p->second;
    p->first = 0;
    p->second = 0;
    return true;
}

void leaves_glue_take_pair_4(void)
{
    uint32_t b = guest_arg(1);
    g_edx = 0;                           /* residue: al = 1 over the second */
    g_eax = take_pair_4(GUEST(HeldPair, g_ecx), GUEST(uint32_t, guest_arg(0)), GUEST(uint32_t, b))
          ? (GUEST_U32(b) & ~0xFFu) | 1u : 0u;
    guest_return(12);
}

int leaves_writes_take_pair_4(GuestRange *out, int max)
{
    int n;
    if (!GUEST_U32(g_ecx + 4u))
        return 0;
    n = leaves_add_range(out, max, 0, guest_arg(0), 4);
    n = leaves_add_range(out, max, n, guest_arg(1), 4);
    return leaves_add_range(out, max, n, g_ecx + 4u, 8);
}

/* 0x000DED30: find the entry with the key in the first list and mark it;
 * then mark every unmarked entry of the second list that refers to the
 * key. Both lists are circular through a sentinel. Returns the entry, or
 * 0. */
enum { KEY_MARK = 4 };

typedef struct { uint32_t unknown_0x00; uint32_t mark; uint8_t unknown_0x08[0x118]; uint32_t key; } KeyedMain;   /* +0x04, +0x120 */
typedef struct { uint32_t mark; uint32_t key; } KeyedRef;
typedef struct {
    uint8_t  unknown_0x0000[0x13AC];
    uint32_t main_next, main_prev;       /* +0x13AC  sentinel: KeyedMain entries */
    uint8_t  unknown_0x13B4[0x19D8 - 0x13B4];
    uint32_t refs_next, refs_prev;       /* +0x19D8  sentinel: KeyedRef entries */
} KeyedLists;
_Static_assert(offsetof(KeyedMain, key) == 0x120, "KeyedMain layout");
_Static_assert(offsetof(KeyedLists, main_next) == 0x13AC, "KeyedLists layout");
_Static_assert(offsetof(KeyedLists, refs_next) == 0x19D8, "KeyedLists layout");

static uint32_t list_13ac_find(uint32_t lists_va, uint32_t key)
{
    uint32_t head = lists_va + (uint32_t)offsetof(KeyedLists, main_next);
    for (uint32_t n = GUEST(const KeyedLists, lists_va)->main_next; n != head; n = GUEST(const EntryNode, n)->next) {
        uint32_t e = GUEST(const EntryNode, n)->entry;
        if (GUEST(const KeyedMain, e)->key == key)
            return e;
    }
    return 0;
}

static uint32_t mark_by_key_13ac(uint32_t lists_va, uint32_t key)
{
    uint32_t head = lists_va + (uint32_t)offsetof(KeyedLists, refs_next);
    uint32_t p = list_13ac_find(lists_va, key);
    if (!p)
        return 0;
    GUEST(KeyedMain, p)->mark = KEY_MARK;
    for (uint32_t n = GUEST(const KeyedLists, lists_va)->refs_next; n != head; n = GUEST(const EntryNode, n)->next) {
        KeyedRef *q = GUEST(KeyedRef, GUEST(const EntryNode, n)->entry);
        if (q->key == key && q->mark == 0)
            q->mark = KEY_MARK;
    }
    return p;
}

void leaves_glue_mark_by_key_13ac(void) { g_eax = mark_by_key_13ac(g_ecx, guest_arg(0)); guest_return(4); }

int leaves_writes_mark_by_key_13ac(GuestRange *out, int max)
{
    uint32_t s = g_ecx, key = guest_arg(0), p = list_13ac_find(s, key), head = s + 0x19D8u;
    int n;
    if (!p)
        return 0;
    n = leaves_add_range(out, max, 0, p + 4u, 4);
    for (uint32_t e = GUEST_U32(head); e != head; e = GUEST_U32(e)) {
        uint32_t q = GUEST_U32(e + 8u);
        if (GUEST_U32(q + 4u) == key && GUEST_U32(q) == 0) {
            n = leaves_add_range(out, max, n, q, 4);
            if (n < 0)
                return -1;
        }
    }
    return n;
}

/* Yet another view of a Record248: 12-byte entries from +0x180. */
typedef struct { uint8_t unknown_0x000[0x180]; Record248Entry entry[16]; } Record248Entries180;
_Static_assert(sizeof(Record248Entries180) <= sizeof(Record248), "Record248Entries180 fits");

/* 0x000FF1C0: the address of entry i of this one's record. */
static uint32_t record_248_entry12(uint32_t index, uint32_t i)
{
    return record_248_address(index) + (uint32_t)offsetof(Record248Entries180, entry) + i * (uint32_t)sizeof(Record248Entry);
}

void leaves_glue_record_248_entry12(void)
{
    uint32_t index = GUEST_U32(g_ecx);
    g_eax = record_248_entry12(index, guest_arg(0));
    g_edx = record_248_table();          /* residue: the table, the record */
    g_ecx = record_248_address(index);
    guest_return(4);
}

/* 0x001105C0: the object takes its value from one of the owner's two
 * sources: the alternate when its descriptor says so. */
enum { DESCRIPTOR_USE_ALTERNATE = 0x04 };

typedef struct { uint8_t unknown_0x00[0x18]; uint32_t value; } Source18;          /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x18]; uint8_t flags; } Descriptor18;       /* +0x18 */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t descriptor;         /* +0x18  Descriptor18 * */
    uint8_t  unknown_0x1C[0xC0];
    uint32_t value;              /* +0xDC */
} PickTarget;
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t source;             /* +0x24  Source18 * */
    uint32_t alternate;          /* +0x28  Source18 * */
} PickOwner;
_Static_assert(offsetof(PickTarget, value) == 0xDC, "PickTarget layout");
_Static_assert(offsetof(PickOwner, alternate) == 0x28, "PickOwner layout");

static uint32_t pick_dc_source_of(const PickOwner *owner, const PickTarget *obj)
{
    bool alt = (GUEST(const Descriptor18, obj->descriptor)->flags & DESCRIPTOR_USE_ALTERNATE) != 0;
    return alt ? owner->alternate : owner->source;
}

static void pick_dc_source(const PickOwner *owner, PickTarget *obj)
{
    obj->value = GUEST(const Source18, pick_dc_source_of(owner, obj))->value;
}

void leaves_glue_pick_dc_source(void)
{
    uint32_t obj = guest_arg(0);
    const PickOwner *owner = GUEST(PickOwner, GUEST_U32(g_ecx));
    pick_dc_source(owner, GUEST(PickTarget, obj));
    g_edx = pick_dc_source_of(owner, GUEST(const PickTarget, obj));   /* residue */
    g_ecx = GUEST(const PickTarget, obj)->value;
    g_eax = obj;
    guest_return(4);
}

int leaves_writes_arg0_dc_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0) + 0xDCu, 4); }

/* 0x00128B30: refresh the position from the source's point (a ScaledPoint,
 * batch 7) when there is a source. Returns the position's address. */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t source;             /* +0x24  ScaledPoint *, may be 0 */
    uint32_t unknown_0x28;
    uint32_t position[3];        /* +0x2C */
} PositionFollower;
_Static_assert(offsetof(PositionFollower, position) == 0x2C, "PositionFollower layout");

static void refresh_pos_2c(PositionFollower *o)
{
    if (o->source)
        memcpy(o->position, GUEST(const ScaledPoint, o->source)->point, 12);
}

void leaves_glue_refresh_pos_2c(void)
{
    refresh_pos_2c(GUEST(PositionFollower, g_ecx));
    g_eax = g_ecx + (uint32_t)offsetof(PositionFollower, position);
    guest_return(0);
}

int leaves_writes_ecx_2c_12(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x2Cu, 12); }

/* 0x0010D940: {INT32_MIN, 0}: a "lowest" marker and a zero. */
typedef struct { int32_t lowest; uint32_t value; } MarkedPair;

static void init_sentinel_pair(MarkedPair *p)
{
    p->lowest = INT32_MIN;
    p->value = 0;
}

void leaves_glue_init_sentinel_pair(void) { init_sentinel_pair(GUEST(MarkedPair, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* ------------------------------------------------------------ batch 27 */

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

void leaves_glue_event_queue_push(void)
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
        g_edx = guest_arg(0);
        g_eax = (uint32_t)n;
    }
    guest_return(16);
}

int leaves_writes_event_queue_push(GuestRange *out, int max)
{
    uint32_t n = GUEST_U32(g_ecx + 0x20u);
    int k;
    if ((int32_t)n >= 32)
        return 0;
    k = leaves_add_range(out, max, 0, g_ecx + 0x20u, 4);
    return leaves_add_range(out, max, k, (n << 4) + g_ecx + 0x24u, 16);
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
    n = leaves_add_range(out, max, 0, g_ecx + 4u, 0x10);
    n = leaves_add_range(out, max, n, obj + next_offset, 4);
    if (prev)
        n = leaves_add_range(out, max, n, prev + next_offset, 4);
    return n;
}

/* 0x001165F0 / 0x00116710 / 0x00116530: next pointer at +0x140, +0x08,
 * +0x44. */
void leaves_glue_release_to_free_list_140(void) { glue_release_at(0x140u); }
int leaves_writes_release_140(GuestRange *out, int max) { return release_writes_at(out, max, 0x140u); }

void leaves_glue_release_to_free_list_08(void) { glue_release_at(0x08u); }
int leaves_writes_release_08(GuestRange *out, int max) { return release_writes_at(out, max, 0x08u); }

void leaves_glue_release_to_free_list_44(void) { glue_release_at(0x44u); }
int leaves_writes_release_44(GuestRange *out, int max) { return release_writes_at(out, max, 0x44u); }

/* 0x0008DC70 */
void leaves_glue_is_ee6c29ec_or_55546bf7(void)
{
    static const uint32_t ids[] = { 0xEE6C29ECu, 0x55546BF7u };
    glue_id_in_set(ids, 2);
}

/* 0x000D1D80: set value i to v for each bit i of the byte mask. The loop
 * runs over 16 bits but a byte reaches only the first 8. */
/* A set of sixteen channels: a value each, and a current value easing
 * toward a target at a rate (retarget_masked, batch 32). */
typedef struct {
    uint8_t  unknown_0x000[0x8DC];
    uint32_t value[16];          /* +0x8DC */
    float    current[16];        /* +0x91C */
    float    target[16];         /* +0x95C */
    float    rate[16];           /* +0x99C */
} MaskedValues;
_Static_assert(offsetof(MaskedValues, value) == 0x8DC, "MaskedValues layout");
_Static_assert(offsetof(MaskedValues, rate) == 0x99C, "MaskedValues layout");

static void set_masked_floats(MaskedValues *o, uint8_t mask, uint32_t v)
{
    for (int i = 0; i < 8; i++)
        if (mask & (1u << i))
            o->value[i] = v;
}

void leaves_glue_set_masked_floats(void)
{
    set_masked_floats(GUEST(MaskedValues, g_ecx), *GUEST(uint8_t, g_esp + 4u), GUEST_U32(g_esp + 8u));
    g_edx = g_ecx + (uint32_t)offsetof(MaskedValues, value) + 64u;   /* residue: the loop's end state */
    g_ecx = 15;
    g_eax = 16;
    guest_return(8);
}

int leaves_writes_ecx_8dc_32(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x8DCu, 32); }

/* 0x001024F0: rewind a reader: state 1, counters cleared, both cursors
 * back to their starts. Returns the first start. */
typedef struct {
    uint32_t state;              /* +0x00 */
    uint16_t counter_a;          /* +0x04 */
    uint16_t counter_b;          /* +0x06 */
    uint32_t position;           /* +0x08 */
    uint32_t cursor;             /* +0x0C */
    uint32_t start;              /* +0x10 */
    uint32_t unknown_0x14[3];
    uint32_t cursor_2;           /* +0x20 */
    uint32_t start_2;            /* +0x24 */
} Reader;
_Static_assert(offsetof(Reader, start_2) == 0x24, "Reader layout");

static uint32_t rewind_1024f0(Reader *r)
{
    uint32_t start_2 = r->start_2;
    r->position = 0;
    r->counter_a = 0;
    r->counter_b = 0;
    r->state = 1;
    r->cursor = r->start;
    r->cursor_2 = start_2;
    return r->start;
}

void leaves_glue_rewind_1024f0(void)
{
    Reader *r = GUEST(Reader, g_ecx);
    g_eax = rewind_1024f0(r);
    g_edx = r->start_2;                  /* residue */
    guest_return(0);
}

int leaves_writes_ecx_24(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x24); }

/* 0x000605F0: constructor from seven arguments, the first six by
 * reference: four 8-byte values, two 12-byte values, and a word. */
typedef struct {
    uint32_t pair[4][2];         /* +0x00 */
    uint32_t a[3];               /* +0x20 */
    uint32_t b[3];               /* +0x2C */
    uint32_t value;              /* +0x38 */
} From7;
_Static_assert(offsetof(From7, value) == 0x38, "From7 layout");

static void construct_from7(From7 *d, const uint32_t *const pairs[4], const uint32_t *a, const uint32_t *b, uint32_t value)
{
    for (int i = 0; i < 4; i++)
        memcpy(d->pair[i], pairs[i], 8);
    memcpy(d->a, a, 12);
    memcpy(d->b, b, 12);
    d->value = value;
}

void leaves_glue_construct_from7(void)
{
    const uint32_t *pairs[4];
    const uint32_t *b = GUEST(const uint32_t, guest_arg(5));
    for (uint32_t i = 0; i < 4; i++)
        pairs[i] = GUEST(const uint32_t, guest_arg(i));
    construct_from7(GUEST(From7, g_ecx), pairs, GUEST(const uint32_t, guest_arg(4)), b, guest_arg(6));
    g_edx = guest_arg(6);                /* residue */
    g_eax = g_ecx;
    g_ecx = b[2];
    guest_return(28);
}

/* 0x000FA2F0: two messages switch the dirty bit of their target: 0x55B18329
 * clears it, 0x2769C38A sets it. Returns whether the message was one of
 * them. */
#define MSG_CLEAR_DIRTY 0x55B18329u
#define MSG_SET_DIRTY   0x2769C38Au

typedef struct { uint32_t id; uint8_t unknown_0x04[0x18]; uint32_t target; } TargetMessage;   /* +0x1C: UpdateTarget * */
_Static_assert(offsetof(TargetMessage, target) == 0x1C, "TargetMessage layout");

static bool msg_flag_20(const TargetMessage *m)
{
    if (m->id == MSG_CLEAR_DIRTY)
        GUEST(UpdateTarget, m->target)->flags &= ~TARGET_DIRTY;
    else if (m->id == MSG_SET_DIRTY)
        GUEST(UpdateTarget, m->target)->flags |= TARGET_DIRTY;
    else
        return false;
    return true;
}

void leaves_glue_msg_flag_20(void)
{
    uint32_t m = guest_arg(0);
    const TargetMessage *msg = GUEST(TargetMessage, m);
    g_eax = msg_flag_20(msg) ? msg->target : msg->id;
    g_ecx = m;                           /* residue */
    guest_return(4);
}

int leaves_writes_msg_flag_20(GuestRange *out, int max)
{
    uint32_t m = guest_arg(0), id = GUEST_U32(m);
    if (id != 0x55B18329u && id != 0x2769C38Au)
        return 0;
    return leaves_add_range(out, max, 0, GUEST_U32(m + 0x1Cu) + 0x2Cu, 4);
}

/* ------------------------------------------------------------ batch 28 */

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

void leaves_glue_list_find_node(void)
{
    uint32_t out = guest_arg(0), n = list_find_node(g_ecx, guest_arg(1));
    GUEST_U32(out) = n;
    g_edx = n;                           /* residue */
    g_eax = out;
    guest_return(8);
}

int leaves_writes_arg0_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0), 4); }

/* 0x0012C060: default constructor of the class with the vtable at
 * 0x002377C8 (base 0x002370A8): an 8, zeros, a 10, two vectors from the
 * defaults at 0x00278BEC and four floats from 0x002509CC (runtime data,
 * copied as bits). */
#define VTABLE_2370A8      0x002370A8u
#define VTABLE_2377C8      0x002377C8u
#define DEFAULTS_2509CC_VA 0x002509CCu

typedef struct {
    uint32_t vtable;
    uint32_t field_0x04;         /* +0x04 */
    uint32_t field_0x08;         /* +0x08  8 */
    uint32_t field_0x0C;         /* +0x0C */
    uint8_t  flag;               /* +0x10 */
    uint8_t  unknown_0x11[3];
    uint32_t vector_a[3];        /* +0x14 */
    uint32_t field_0x20;         /* +0x20 */
    uint16_t field_0x24;         /* +0x24  10 */
    uint16_t unknown_0x26;
    float    field_0x28;         /* +0x28 */
    uint32_t vector_b[3];        /* +0x2C */
    uint32_t values[4];          /* +0x38 */
    uint32_t field_0x48;         /* +0x48 */
} Class2377C8;
_Static_assert(offsetof(Class2377C8, vector_a) == 0x14, "Class2377C8 layout");
_Static_assert(offsetof(Class2377C8, vector_b) == 0x2C, "Class2377C8 layout");
_Static_assert(offsetof(Class2377C8, field_0x48) == 0x48, "Class2377C8 layout");

static void construct_2377c8(Class2377C8 *d)
{
    const uint32_t *defaults = GUEST(const uint32_t, DEFAULTS_278BEC_VA);
    d->vtable = VTABLE_2370A8;
    d->field_0x08 = 8;
    d->field_0x04 = 0;
    d->field_0x0C = 0;
    d->flag = 0;
    memcpy(d->vector_a, defaults, 12);
    d->vtable = VTABLE_2377C8;
    d->field_0x20 = 0;
    d->field_0x24 = 10;
    memset(&d->field_0x28, 0, 4);
    memcpy(d->vector_b, defaults, 12);
    memcpy(d->values, GUEST(const uint32_t, DEFAULTS_2509CC_VA), 16);
    d->field_0x48 = 0;
}

void leaves_glue_construct_2377c8(void)
{
    construct_2377c8(GUEST(Class2377C8, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

int leaves_writes_ecx_4c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x4C); }

/* 0x00018FB0: set or clear bit n (mod 32) of the bits at +0xD0. */
typedef struct { uint8_t unknown_0x00[0xD0]; uint32_t bits; } BitsD0;             /* +0xD0 */
_Static_assert(offsetof(BitsD0, bits) == 0xD0, "BitsD0 layout");

static void set_bit_d0(BitsD0 *o, uint32_t n, bool on)
{
    uint32_t m = 1u << (n & 31u);
    if (on)
        o->bits |= m;
    else
        o->bits &= ~m;
}

void leaves_glue_set_bit_d0(void)
{
    BitsD0 *o = GUEST(BitsD0, g_ecx);
    uint32_t n = guest_arg(0), m = 1u << (n & 31u);
    bool on = *GUEST(uint8_t, g_esp + 8u) != 0;
    g_eax = g_ecx;
    set_bit_d0(o, n, on);
    g_ecx = on ? n : o->bits;            /* residue: n and the mask, or the bits and ~mask */
    g_edx = on ? m : ~m;
    guest_return(8);
}

int leaves_writes_ecx_d0_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0xD0u, 4); }

/* 0x0006B730: recognise an id and fill in its handling: some ids set a
 * byte flag (one also stores a data address), two store a handler address
 * in the same place instead, and one only answers yes. Returns whether the
 * id was recognised. */
#define RECOGNISED_DATA_22B508   0x0022B508u
#define RECOGNISED_HANDLER_119500 0x00119500u
#define RECOGNISED_DATA_22B4FC   0x0022B4FCu

typedef struct {
    uint32_t id;
    union { uint8_t flag; uint32_t handler; } how;   /* +0x04 */
    uint32_t data;               /* +0x08 */
} Recognised;
_Static_assert(offsetof(Recognised, data) == 0x08, "Recognised layout");

static bool recognise_id_6b730(Recognised *r)
{
    switch (r->id) {
    case 0x9856C1D2u:
    case 0x17539B2Au:
    case 0x984D8FD9u:
        r->how.flag = 1;
        return true;
    case 0x3146F268u:
        r->how.flag = 1;
        r->data = RECOGNISED_DATA_22B508;
        return true;
    case 0xD35A7FDCu:
        return true;
    case 0xE6696813u:
        r->how.handler = RECOGNISED_HANDLER_119500;
        return true;
    case 0xF41C19CDu:
        r->how.handler = RECOGNISED_DATA_22B4FC;
        return true;
    default:
        return false;
    }
}

void leaves_glue_recognise_id_6b730(void)
{
    Recognised *r = GUEST(Recognised, g_ecx);
    bool hit = recognise_id_6b730(r);
    g_eax = (r->id & ~0xFFu) | hit;
    guest_return(0);
}

int leaves_writes_ecx_4_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 4u, 8); }

/* 0x00043370 */
void leaves_glue_is_one_of_three_ids_b(void)
{
    static const uint32_t ids[] = { 0xAB958B2Cu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 3);
}

/* 0x00067450: initialise: zeros, then 0.1 and 0.5 (+0x28 untouched). */
typedef struct {
    uint32_t zero[8];            /* +0x00 */
    float    tenth;              /* +0x20  0.1 */
    float    half;               /* +0x24  0.5 */
    uint32_t unknown_0x28;
    uint32_t field_0x2C;         /* +0x2C */
    uint32_t field_0x30;         /* +0x30 */
} Init67450;
_Static_assert(offsetof(Init67450, field_0x30) == 0x30, "Init67450 layout");

static void init_67450(Init67450 *d)
{
    memset(d->zero, 0, sizeof d->zero);
    d->tenth = 0.1f;
    d->half = 0.5f;
    d->field_0x2C = 0;
    d->field_0x30 = 0;
}

void leaves_glue_init_67450(void)
{
    init_67450(GUEST(Init67450, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

int leaves_writes_ecx_34(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x34); }

/* A vertex format: flag bits saying which parts a vertex has, and a base.
 * The parts' sizes in order: 4, 16, 4, 16, then four of 20, then two of 4
 * bytes. */
typedef struct { uint32_t flags; uint32_t base; } VertexFormat;

static uint32_t vertex_parts_size(uint32_t flags, int parts)
{
    static const uint32_t size[10] = { 4, 0x10, 4, 0x10, 0x14, 0x14, 0x14, 0x14, 4, 4 };
    uint32_t sz = 0;
    for (int i = 0; i < parts; i++)
        if (flags & (1u << i))
            sz += size[i];
    return sz;
}

/* 0x0010DB90: the end of the fixed part of a vertex (base + the first five
 * parts' sizes), or 0 unless the format has part 5. */
static uint32_t vertex_part_end(const VertexFormat *f)
{
    return (f->flags & 0x20u) ? f->base + vertex_parts_size(f->flags, 5) : 0u;
}

void leaves_glue_vertex_part_end(void)
{
    const VertexFormat *f = GUEST(VertexFormat, g_ecx);
    g_eax = vertex_part_end(f);
    if (f->flags & 0x20u)
        g_edx = vertex_parts_size(f->flags, 5);     /* residue */
    guest_return(0);
}

/* 0x00131540: set a value, mirrored into the linked target when there is a
 * link. */
typedef struct { uint32_t unknown_0x00[3]; uint32_t value; } Mirror0C;             /* +0x0C */
typedef struct { uint32_t unknown_0x00[3]; uint32_t target; } MirrorLink;         /* +0x0C: Mirror0C * */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t link;               /* +0x24  MirrorLink *, may be 0 */
    uint8_t  unknown_0x28[0x34];
    uint32_t value;              /* +0x5C */
} Mirrored5C;
_Static_assert(offsetof(Mirrored5C, value) == 0x5C, "Mirrored5C layout");

static void set_5c_mirror(Mirrored5C *o, uint32_t v)
{
    o->value = v;
    if (o->link)
        GUEST(Mirror0C, GUEST(const MirrorLink, o->link)->target)->value = v;
}

void leaves_glue_set_5c_mirror(void)
{
    Mirrored5C *o = GUEST(Mirrored5C, g_ecx);
    set_5c_mirror(o, GUEST_U32(g_esp + 4u));
    g_ecx = o->link;                     /* residue: the link, its target */
    if (o->link)
        g_eax = GUEST(const MirrorLink, o->link)->target;
    guest_return(4);
}

int leaves_writes_set_5c_mirror(GuestRange *out, int max)
{
    uint32_t p = GUEST_U32(g_ecx + 0x24u);
    int n = leaves_add_range(out, max, 0, g_ecx + 0x5Cu, 4);
    if (p)
        n = leaves_add_range(out, max, n, GUEST_U32(p + 0x0Cu) + 0x0Cu, 4);
    return n;
}

/* 0x0018CB80: initialise: zeros, three scales of 1.0, a rate of 0.05, a 4
 * and a cleared flag (+0x28, +0x2C untouched). */
typedef struct {
    uint32_t zero[8];            /* +0x00 */
    float    scale_20;           /* +0x20  1.0 */
    uint32_t field_0x24;         /* +0x24 */
    uint32_t unknown_0x28[2];
    uint32_t field_0x30;         /* +0x30 */
    float    scale_34;           /* +0x34  1.0 */
    uint32_t zero_38[5];         /* +0x38 .. +0x48 */
    float    rate;               /* +0x4C  0.05 */
    float    scale_50;           /* +0x50  1.0 */
    uint32_t field_0x54;         /* +0x54  4 */
    uint8_t  flag;               /* +0x58 */
} Init18CB80;
_Static_assert(offsetof(Init18CB80, zero_38) == 0x38, "Init18CB80 layout");
_Static_assert(offsetof(Init18CB80, flag) == 0x58, "Init18CB80 layout");

static void init_18cb80(Init18CB80 *d)
{
    memset(d->zero, 0, sizeof d->zero);
    d->scale_20 = 1.0f;
    d->field_0x24 = 0;
    d->field_0x30 = 0;
    d->scale_34 = 1.0f;
    memset(d->zero_38, 0, sizeof d->zero_38);
    d->rate = 0.05f;
    d->scale_50 = 1.0f;
    d->field_0x54 = 4;
    d->flag = 0;
}

void leaves_glue_init_18cb80(void)
{
    init_18cb80(GUEST(Init18CB80, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue: 1.0f's bits */
    g_edx = 0x3F800000u;
    guest_return(0);
}

int leaves_writes_ecx_59(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x59); }

/* ------------------------------------------------------------ batch 29 */

/* 0x0001A790: constructor from four values; the rest zero (+0x17 and
 * +0x3D..+0x3F untouched). */
typedef struct {
    uint32_t value[4];           /* +0x00 */
    uint32_t field_0x10;         /* +0x10 */
    uint8_t  flag[3];            /* +0x14 */
    uint8_t  unknown_0x17;
    uint32_t zero[9];            /* +0x18 .. +0x38 */
    uint8_t  flag_0x3C;          /* +0x3C */
    uint8_t  unknown_0x3D[3];
    uint32_t field_0x40;         /* +0x40 */
} From4;
_Static_assert(offsetof(From4, zero) == 0x18, "From4 layout");
_Static_assert(offsetof(From4, field_0x40) == 0x40, "From4 layout");

static void construct_from4(From4 *d, const uint32_t *values)
{
    memcpy(d->value, values, sizeof d->value);
    d->field_0x10 = 0;
    memset(d->flag, 0, sizeof d->flag);
    memset(d->zero, 0, sizeof d->zero);
    d->flag_0x3C = 0;
    d->field_0x40 = 0;
}

void leaves_glue_construct_from4(void)
{
    uint32_t values[4];
    for (uint32_t i = 0; i < 4; i++)
        values[i] = guest_arg(i);
    construct_from4(GUEST(From4, g_ecx), values);
    g_edx = values[3];                   /* residue */
    g_eax = g_ecx;
    g_ecx = 0;
    guest_return(16);
}

int leaves_writes_ecx_44(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x44); }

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

void leaves_glue_list_push_pooled(void)
{
    uint32_t out = guest_arg(0), n = list_push_pooled(GUEST(PooledList, g_ecx), g_ecx, guest_arg(1));
    GUEST_U32(out) = n;
    g_edx = n;                           /* residue */
    g_eax = out;
    guest_return(8);
}

int leaves_writes_list_push_pooled(GuestRange *out, int max)
{
    uint32_t l = g_ecx;
    int n = leaves_add_range(out, max, 0, l + 4u, 0x24);
    n = leaves_add_range(out, max, n, GUEST_U32(l + 0x20u), 12);
    n = leaves_add_range(out, max, n, GUEST_U32(l + 4u), 4);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x0010DBD0: vertex_part_end one part further: gated on part 6, and part 5
 * counts. */
static uint32_t vertex_part_end2(const VertexFormat *f)
{
    return (f->flags & 0x40u) ? f->base + vertex_parts_size(f->flags, 6) : 0u;
}

void leaves_glue_vertex_part_end2(void)
{
    const VertexFormat *f = GUEST(VertexFormat, g_ecx);
    g_eax = vertex_part_end2(f);
    if (f->flags & 0x40u)
        g_edx = vertex_parts_size(f->flags, 6);     /* residue */
    guest_return(0);
}

/* 0x00112E90: set the value at +0x14, storing only when it changes. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t value; } Value14;           /* +0x14 */
_Static_assert(offsetof(Value14, value) == 0x14, "Value14 layout");

static void set_14_if_changed(Value14 *o, uint32_t v)
{
    if (o->value != v)
        o->value = v;
}

void leaves_glue_set_14_if_changed(void)
{
    g_eax = guest_arg(0);
    set_14_if_changed(GUEST(Value14, g_ecx), g_eax);
    guest_return(4);
}

/* 0x0004C060: follow *0x0025FCEC -> +0x38 -> +0x30 to a value at +0x134; 0
 * when either of the first two links is null. */
#define CHAIN_25FCEC_HOLDER 0x0025FCECu

typedef struct { uint8_t unknown_0x000[0x134]; uint32_t value; } ChainEnd;        /* +0x134 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t end; } ChainMid;            /* +0x30: ChainEnd * */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t mid; } ChainStart;          /* +0x38: ChainMid *, may be 0 */
_Static_assert(offsetof(ChainEnd, value) == 0x134, "ChainEnd layout");
_Static_assert(offsetof(ChainMid, end) == 0x30, "ChainMid layout");
_Static_assert(offsetof(ChainStart, mid) == 0x38, "ChainStart layout");

static uint32_t global_25fcec_chain(void)
{
    uint32_t start = GUEST_U32(CHAIN_25FCEC_HOLDER), mid;
    if (!start || !(mid = GUEST(const ChainStart, start)->mid))
        return 0;
    return GUEST(const ChainEnd, GUEST(const ChainMid, mid)->end)->value;
}

void leaves_glue_global_25fcec_chain(void) { g_eax = global_25fcec_chain(); guest_return(0); }

/* 0x000C0B00: copy the block +0x30..+0xBF into the same place of another
 * object of the class. */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t block[0x24]; } Block30;      /* +0x30 .. +0xBF */
_Static_assert(offsetof(Block30, block) == 0x30, "Block30 layout");

static void copy_30_c0(Block30 *d, const Block30 *s) { memcpy(d->block, s->block, sizeof d->block); }

void leaves_glue_copy_30_c0(void)
{
    uint32_t d = guest_arg(0);
    copy_30_c0(GUEST(Block30, d), GUEST(const Block30, g_ecx));
    g_eax = d;
    guest_return(4);
}

int leaves_writes_arg0_30_90(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(0) + 0x30u, 0x90); }

/* 0x000C6AE0: constructor of the node class with the vtable at 0x002320D8:
 * one reference and a value in NodeBase's field_0x08. */
#define VTABLE_2320D8 0x002320D8u

static void construct_2320d8(NodeBase *d, uint32_t value)
{
    d->ref_count = 1;
    d->vtable = VTABLE_2320D8;
    d->field_0x08 = value;
}

void leaves_glue_construct_2320d8(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);                /* residue */
    construct_2320d8(GUEST(NodeBase, d), g_ecx);
    g_eax = d;
    guest_return(4);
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

void leaves_glue_slot_2789b0_claim(void)
{
    uint32_t index;
    g_eax = slot_2789b0_claim(GUEST(uint32_t, g_ecx), &index);
    g_edx = index;                       /* residue */
    guest_return(0);
}

int leaves_writes_slot_2789b0_claim(GuestRange *out, int max)
{
    int n;
    if (slot_2789b0_free() >= 8)
        return 0;
    n = leaves_add_range(out, max, 0, g_ecx, 4);
    return leaves_add_range(out, max, n, SLOT_GENERATION_VA, 4);
}

/* 0x000D7F40: set up the cubic (batch 24) of a segment from p0..p3 and a
 * duration, SSE single, k and k2 the constants at 0x00226190 and
 * 0x002289F8:
 *     c0 = ((k p1 - p0) - k p2) + p3     c1 = (k p0 - k2 p1) + k p2
 *     c2 = k p1 - k p0                   c3 = p0
 *     scale = 1 / duration */
#define CUBIC_K_VA  0x00226190u
#define CUBIC_K2_VA 0x002289F8u

static void cubic_segment_setup(Cubic *c, const float p[4], float duration)
{
    float k = *GUEST(float, CUBIC_K_VA), k2 = *GUEST(float, CUBIC_K2_VA);
    float kp1 = p[1] * k, k2p1 = p[1] * k2, kp2 = p[2] * k, kp0 = p[0] * k;
    c->duration = duration;
    c->scale = CONST_225C28_F / duration;
    c->c[0] = ((kp1 - p[0]) - kp2) + p[3];
    c->c[1] = (kp0 - k2p1) + kp2;
    c->c[2] = kp1 - kp0;
    c->c[3] = p[0];
}

void leaves_glue_cubic_segment_setup(void)
{
    float p[4];
    memcpy(p, GUEST(float, g_esp + 4u), sizeof p);
    cubic_segment_setup(GUEST(Cubic, g_ecx), p, *GUEST(float, g_esp + 20u));
    guest_return(20);
}

int leaves_writes_ecx_18b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x18); }

/* ------------------------------------------------------------ batch 30 */

/* 0x0011C080: start (or restart) a timed state. A positive duration (above
 * the constant 0.0 at 0x00225C20, x87) arms it: the elapsed time is kept as
 * the previous one, the state is 1 and the restart flag clear. Then an idle
 * state (0) becomes 2 with the elapsed time reset; any other raises the
 * restart flag. Returns whether it was armed; *status = the test's status
 * word. */
enum { TIMED_IDLE = 0, TIMED_ARMED = 1, TIMED_RUNNING = 2 };

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t state;              /* +0x10 */
    uint32_t unknown_0x14;
    uint32_t elapsed;            /* +0x18 */
    uint32_t previous;           /* +0x1C */
    uint32_t duration;           /* +0x20  float, as bits */
    uint8_t  restart;            /* +0x24 */
} TimedState;
_Static_assert(offsetof(TimedState, state) == 0x10, "TimedState layout");
_Static_assert(offsetof(TimedState, restart) == 0x24, "TimedState layout");

static bool timed_state_start(TimedState *s, uint32_t duration_bits, uint16_t *status)
{
    float duration;
    bool armed;
    memcpy(&duration, &duration_bits, 4);
    armed = !(x87_compare(duration, CONST_225C20_F) & (X87_C0 | X87_C3));
    *status = x87_status_word();
    if (armed) {
        s->previous = s->elapsed;
        s->state = TIMED_ARMED;
        s->duration = duration_bits;
        s->restart = 0;
    }
    if (s->state == TIMED_IDLE) {
        s->state = TIMED_RUNNING;
        s->elapsed = 0;
    } else {
        s->restart = 1;
    }
    return armed;
}

void leaves_glue_timed_state_start(void)
{
    uint32_t t = GUEST_U32(g_esp + 4u);
    uint16_t sw;
    bool armed = timed_state_start(GUEST(TimedState, g_ecx), t, &sw);
    g_eax = armed ? t : (g_eax & 0xFFFF0000u) | sw;     /* residue */
    g_edx = 0;
    guest_return(4);
}

int leaves_writes_ecx_10_15(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x10u, 0x15); }

/* 0x0012C120 */
void leaves_glue_is_b56127fa_or_ffee9e41(void)
{
    static const uint32_t ids[] = { 0xB56127FAu, 0xFFEE9E41u };
    glue_id_in_set(ids, 2);
}

/* 0x00133220: refresh a vector from the linked object's source, when
 * there is a link. Returns the vector's address. */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t vector[4]; } Source30;      /* +0x30 */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t source; } Link3C;           /* +0x3C: Source30 * */
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t link;               /* +0x20  Link3C *, may be 0 */
    uint8_t  unknown_0x24[0x10];
    uint32_t vector[4];          /* +0x34 */
} Refresh34;
_Static_assert(offsetof(Source30, vector) == 0x30, "Source30 layout");
_Static_assert(offsetof(Link3C, source) == 0x3C, "Link3C layout");
_Static_assert(offsetof(Refresh34, vector) == 0x34, "Refresh34 layout");

static void refresh_34(Refresh34 *o)
{
    if (o->link)
        memcpy(o->vector, GUEST(const Source30, GUEST(const Link3C, o->link)->source)->vector, 16);
}

void leaves_glue_refresh_34(void)
{
    refresh_34(GUEST(Refresh34, g_ecx));
    g_eax = g_ecx + (uint32_t)offsetof(Refresh34, vector);
    guest_return(0);
}

int leaves_writes_ecx_34_16(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x34u, 16); }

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

void leaves_glue_construct_23d758(void)
{
    uint32_t node = guest_arg(0);
    construct_23d758(GUEST(Class23D758, g_ecx), node);
    g_eax = g_ecx;
    g_ecx = node;                        /* residue */
    guest_return(4);
}

int leaves_writes_construct_23d758(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 12);
    return leaves_add_range(out, max, n, guest_arg(0) + 6u, 2);
}

/* 0x0010DAC0: the size of a vertex: all ten parts its format has. */
static uint32_t vertex_size(const VertexFormat *f) { return vertex_parts_size(f->flags, 10); }

void leaves_glue_vertex_size(void)
{
    const VertexFormat *f = GUEST(VertexFormat, g_ecx);
    g_eax = vertex_size(f);
    g_ecx = f->flags;                    /* residue */
    guest_return(0);
}

/* 0x00122720: is bit 0 of the flag byte at 0x002867F4 clear? */
#define FLAG_2867F4_VA 0x002867F4u

static bool flag_2867f4_clear(void) { return !(*GUEST(uint8_t, FLAG_2867F4_VA) & 1u); }

void leaves_glue_flag_2867f4_clear(void) { g_eax = flag_2867f4_clear(); guest_return(0); }

/* 0x00139960: attach a child and give it a callback (the guest function at
 * 0x001398F0) with this as its context. */
#define CHILD_CALLBACK_1398F0 0x001398F0u

typedef struct { uint8_t unknown_0x00[0x60]; uint32_t callback, context; } CallbackChild;   /* +0x60, +0x64 */
typedef struct { uint8_t unknown_0x000[0x244]; uint32_t child; } HasChild244;             /* +0x244 */
_Static_assert(offsetof(CallbackChild, context) == 0x64, "CallbackChild layout");
_Static_assert(offsetof(HasChild244, child) == 0x244, "HasChild244 layout");

static void attach_child_244(HasChild244 *o, uint32_t o_va, uint32_t child)
{
    CallbackChild *c = GUEST(CallbackChild, child);
    o->child = child;
    c->callback = CHILD_CALLBACK_1398F0;
    c->context = o_va;
}

void leaves_glue_attach_child_244(void)
{
    uint32_t c = guest_arg(0);
    attach_child_244(GUEST(HasChild244, g_ecx), g_ecx, c);
    g_eax = c;
    guest_return(4);
}

int leaves_writes_attach_child_244(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx + 0x244u, 4);
    return leaves_add_range(out, max, n, guest_arg(0) + 0x60u, 8);
}

/* 0x00042B70: the sum of the records' values, x87, in record order (the
 * original unrolls by four), from 0.0 (0x00225C20). The count is reached
 * through the counter object's pointer. ST0. */
typedef struct { uint8_t unknown_0x00[0x14]; float value; uint8_t unknown_0x18[0x90]; } RecordA8;
typedef struct { uint8_t unknown_0x00[0x7C]; uint32_t count; } CountHolder;        /* +0x7C: int32_t * */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t counter;            /* +0x24  CountHolder * */
    uint32_t unknown_0x28;
    uint32_t records;            /* +0x2C  RecordA8[] */
} RecordsA8;
_Static_assert(sizeof(RecordA8) == 0xA8, "RecordA8 size");
_Static_assert(offsetof(CountHolder, count) == 0x7C, "CountHolder layout");
_Static_assert(offsetof(RecordsA8, records) == 0x2C, "RecordsA8 layout");

static double sum_records_a8(const RecordsA8 *o)
{
    int32_t n = *GUEST(const int32_t, GUEST(const CountHolder, o->counter)->count);
    const RecordA8 *r = GUEST(const RecordA8, o->records);
    double sum = CONST_225C20_F;
    for (int32_t i = 0; i < n; i++)
        sum = x87_round(sum + r[i].value);
    return sum;
}

void leaves_glue_sum_records_a8(void)
{
    double sum = sum_records_a8(GUEST(RecordsA8, g_ecx));
    guest_return(0);
    guest_return_st0(sum);
}

/* 0x000889F0 */
void leaves_glue_is_one_of_five_ids_c(void)
{
    static const uint32_t ids[] = { 0xCDEF6718u, 0x6E347C52u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
    glue_id_in_set(ids, 5);
}

/* ------------------------------------------------------------ batch 31 */

/* 0x00097B30: attach a source with the address of its embedded object
 * (+0xBC, batch 12), or none; and set a flag. */
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t source;             /* +0x2C */
    uint32_t embedded;           /* +0x30  source + 0xBC, or 0 */
    uint8_t  unknown_0x34[2];
    uint8_t  flag;               /* +0x36 */
} Source2C;
_Static_assert(offsetof(Source2C, flag) == 0x36, "Source2C layout");

static void attach_source_2c(Source2C *o, uint32_t source, uint8_t flag)
{
    o->source = source;
    o->embedded = addr_bc_or_null(source);
    o->flag = flag;
}

void leaves_glue_attach_source_2c(void)
{
    uint32_t p = guest_arg(0);
    uint8_t b = *GUEST(uint8_t, g_esp + 8u);
    attach_source_2c(GUEST(Source2C, g_ecx), p, b);
    if (p) {                             /* residue: the flag in al or dl */
        g_eax = (addr_bc_or_null(p) & ~0xFFu) | b;
    } else {
        g_edx = (g_edx & ~0xFFu) | b;
        g_eax = 0;
    }
    guest_return(8);
}

int leaves_writes_ecx_2c_11(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x2Cu, 11); }

/* 0x000CE870: how many entries of table i are in use. A table is {last
 * index, then 8-byte entries whose first dword is nonzero when used}. */
typedef struct { uint32_t used; uint32_t value; } UseEntry;
typedef struct { int32_t last; UseEntry entry[]; } UseTable;
typedef struct { uint8_t unknown_0x0000[0x3404]; uint32_t table[]; } UseTables;     /* +0x3404: UseTable *, may be 0 */
_Static_assert(offsetof(UseTables, table) == 0x3404, "UseTables layout");

static uint32_t count_used_3404(const UseTables *o, uint32_t i)
{
    const UseTable *t;
    uint32_t r = 0;
    if (!o->table[i])
        return 0;
    t = GUEST(const UseTable, o->table[i]);
    for (int32_t k = 0; k < (int32_t)((uint32_t)t->last + 1u); k++)
        if (t->entry[k].used)
            r++;
    return r;
}

void leaves_glue_count_used_3404(void)
{
    const UseTables *o = GUEST(UseTables, g_ecx);
    uint32_t i = guest_arg(0);
    g_eax = count_used_3404(o, i);
    g_edx = o->table[i];                 /* residue */
    guest_return(4);
}

/* 0x000E0BB0: project x through two linear maps a = sa x + ba and
 * b = sb x + bb: out := {a / b computed as (1/b) a, 1/b}. SSE single. */
typedef struct {
    uint8_t unknown_0x00[0x38];
    float   scale_a, scale_b;    /* +0x38, +0x3C */
    uint8_t unknown_0x40[8];
    float   bias_a, bias_b;      /* +0x48, +0x4C */
} LinearPair;
_Static_assert(offsetof(LinearPair, bias_b) == 0x4C, "LinearPair layout");

static void project_linear(const LinearPair *l, float x, float *out)
{
    float a = l->scale_a * x + l->bias_a;
    float b = l->scale_b * x + l->bias_b;
    float inv = CONST_225C28_F / b;
    out[1] = inv;
    out[0] = inv * a;
}

void leaves_glue_project_linear(void)
{
    uint32_t out = guest_arg(1);
    project_linear(GUEST(LinearPair, g_ecx), *GUEST(float, g_esp + 4u), GUEST(float, out));
    g_eax = out;
    guest_return(8);
}

int leaves_writes_arg1_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, guest_arg(1), 8); }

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

void leaves_glue_list_drop_last(void)
{
    g_eax = list_drop_last(GUEST(PooledList, g_ecx));
    g_edx = GUEST(const EntryNode, g_eax)->next;     /* residue: the old free head */
    guest_return(0);
}

int leaves_writes_list_drop_last(GuestRange *out, int max)
{
    uint32_t l = g_ecx, node = GUEST_U32(l + 4u);
    int n = leaves_add_range(out, max, 0, node, 8);
    n = leaves_add_range(out, max, n, GUEST_U32(node + 4u), 4);
    n = leaves_add_range(out, max, n, GUEST_U32(node) + 4u, 4);
    n = leaves_add_range(out, max, n, l + 0x0Cu, 4);
    return leaves_add_range(out, max, n, l + 0x20u, 8);
}

/* 0x000FF3C0: switch a Record248 handle on or off. Switching a live handle
 * off zeroes the record's first two floats and marks it dirty. */
static void set_flag_4_record(Record248Handle *h, uint8_t on)
{
    if (!on && h->live) {
        Record248 *r = GUEST(Record248, record_248_address(h->index));
        memset(&r->tail.at_1f8.value[0], 0, 8);
        r->tail.at_1f8.dirty = 1;
    }
    h->live = on;
}

void leaves_glue_set_flag_4_record(void)
{
    uint8_t on = *GUEST(uint8_t, g_esp + 4u);
    set_flag_4_record(GUEST(Record248Handle, g_ecx), on);
    if (!on)
        g_eax = record_248_table();      /* residue */
    guest_return(4);
}

int leaves_writes_set_flag_4_record(GuestRange *out, int max)
{
    uint32_t s = g_ecx, r;
    int n = leaves_add_range(out, max, 0, s + 4u, 1);
    if (*GUEST(uint8_t, g_esp + 4u) || !*GUEST(uint8_t, s + 4u))
        return n;
    r = GUEST_U32(s) * 0x248u + GUEST_U32(RECORD_248_TABLE);
    n = leaves_add_range(out, max, n, r + 0x1F8u, 8);
    return leaves_add_range(out, max, n, r + 0x246u, 1);
}

/* 0x001046D0: the object's value at +0xA0, or 0 without an object. */
typedef struct { uint8_t unknown_0x00[0xA0]; uint32_t value; } ValueA0;           /* +0xA0 */
_Static_assert(offsetof(ValueA0, value) == 0xA0, "ValueA0 layout");

static uint32_t field_0_a0(const uint32_t *object) { return *object ? GUEST(const ValueA0, *object)->value : 0u; }

void leaves_glue_field_0_a0(void) { g_eax = field_0_a0(GUEST(const uint32_t, g_ecx)); guest_return(0); }

/* 0x0003C350: default constructor of the class with the vtable at
 * 0x00228B88: an empty intrusive list (batch 14) with link offset 0. */
#define VTABLE_228B88 0x00228B88u

typedef struct { uint32_t vtable; IntrusiveList list; } Class228B88;             /* +0x04 */

static void construct_228b88(Class228B88 *d, uint32_t d_va)
{
    d->vtable = VTABLE_228B88;
    intrusive_init(&d->list, d_va + (uint32_t)offsetof(Class228B88, list), 0);
}

void leaves_glue_construct_228b88(void)
{
    uint32_t d = g_ecx;
    construct_228b88(GUEST(Class228B88, d), d);
    g_eax = d;
    g_ecx = 0;                           /* residue: the list */
    g_edx = d + (uint32_t)offsetof(Class228B88, list);
    guest_return(0);
}

/* 0x0005AC90: initialise: a zero, then six {6, 5.0} pairs. */
typedef struct { uint32_t count; float value; } CountValue;
typedef struct { uint32_t field_0x00; CountValue pair[6]; } SixPairs;

static void init_six_pairs(SixPairs *d)
{
    d->field_0x00 = 0;
    for (int k = 0; k < 6; k++) {
        d->pair[k].count = 6;
        d->pair[k].value = 5.0f;
    }
}

void leaves_glue_init_six_pairs(void)
{
    uint32_t d = g_ecx;
    init_six_pairs(GUEST(SixPairs, d));
    g_eax = d;
    g_ecx = 0x40A00000u;                 /* residue: 5.0f's bits, the last pair */
    g_edx = d + (uint32_t)offsetof(SixPairs, pair[5]);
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

void leaves_glue_construct_slots32(void)
{
    uint32_t d = g_ecx;
    construct_slots32(GUEST(EventQueue, d), guest_arg(0));
    g_eax = d;
    g_ecx = d + (uint32_t)offsetof(EventQueue, event) + (uint32_t)sizeof(((EventQueue *)0)->event);   /* residue */
    g_edx = 0;
    guest_return(4);
}

int leaves_writes_ecx_218(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x218); }

/* ------------------------------------------------------------ batch 32 */

/* 0x000A9E60: default constructor of the class with the vtable at
 * 0x002302D0: no index, two limits of 0x1FE, unit scales and counts. */
#define VTABLE_2302D0 0x002302D0u

typedef struct {
    uint32_t vtable;
    int32_t  index;              /* +0x04  -1 */
    uint32_t limit_a, limit_b;   /* +0x08, +0x0C  0x1FE */
    uint8_t  unknown_0x10[0x14];
    float    scale;              /* +0x24  1.0 */
    uint16_t count_a, count_b;   /* +0x28, +0x2A  1 */
    float    scales[3];          /* +0x2C  1.0 */
    uint32_t field_0x38;         /* +0x38 */
} Class2302D0;
_Static_assert(offsetof(Class2302D0, scale) == 0x24, "Class2302D0 layout");
_Static_assert(offsetof(Class2302D0, field_0x38) == 0x38, "Class2302D0 layout");

static void construct_2302d0(Class2302D0 *d)
{
    d->limit_a = 0x1FEu;
    d->limit_b = 0x1FEu;
    d->index = -1;
    d->scale = 1.0f;
    d->count_a = 1;
    d->count_b = 1;
    for (int i = 0; i < 3; i++)
        d->scales[i] = 1.0f;
    d->field_0x38 = 0;
    d->vtable = VTABLE_2302D0;
}

void leaves_glue_construct_2302d0(void)
{
    construct_2302d0(GUEST(Class2302D0, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0x3F800000u;                 /* residue: 1.0f's bits, 1 */
    g_edx = 1;
    guest_return(0);
}

int leaves_writes_ecx_3c_b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x3C); }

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

void leaves_glue_construct_230e90(void)
{
    construct_230e90(GUEST(ExtentNode, g_ecx), GUEST(const ExtentDesc, guest_arg(0)));
    g_eax = g_ecx;
    guest_return(4);
}

int leaves_writes_ecx_20b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x20); }

/* 0x000B8CE0: set the pair at +0x08. */
typedef struct { uint32_t unknown_0x00[2]; uint32_t a, b; } Pair8;               /* +0x08, +0x0C */

static void set_8_c(Pair8 *o, uint32_t a, uint32_t b)
{
    o->a = a;
    o->b = b;
}

void leaves_glue_set_8_c(void)
{
    g_eax = guest_arg(0);
    g_edx = guest_arg(1);                /* residue */
    set_8_c(GUEST(Pair8, g_ecx), g_eax, g_edx);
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

void leaves_glue_construct_2320c8(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);                /* residue */
    construct_2320c8(GUEST(NodeBase, d), g_ecx);
    g_eax = d;
    guest_return(4);
}

/* 0x000D1DC0: retarget the channels of the mask (batch 27's MaskedValues):
 * with time (t above the epsilon at 0x0023332C) a channel eases,
 *     rate = (v - current) * (1 / t)       (SSE single)
 * otherwise it jumps (current = v); either way its target is v. */
#define CHANNEL_EPSILON_VA 0x0023332Cu

static void retarget_masked(MaskedValues *o, uint8_t mask, float v, float t)
{
    float inv = CONST_225C28_F / t, eps = *GUEST(float, CHANNEL_EPSILON_VA);
    for (int i = 0; i < 8; i++) {
        if (!(mask & (1u << i)))
            continue;
        if (t > eps)
            o->rate[i] = (v - o->current[i]) * inv;
        else
            o->current[i] = v;
        o->target[i] = v;
    }
}

void leaves_glue_retarget_masked(void)
{
    retarget_masked(GUEST(MaskedValues, g_ecx), *GUEST(uint8_t, g_esp + 4u),
                    *GUEST(float, g_esp + 8u), *GUEST(float, g_esp + 12u));
    g_edx = g_ecx + (uint32_t)offsetof(MaskedValues, current) + 64u;   /* residue: the loop's end state */
    g_ecx = 15;
    g_eax = 16;
    guest_return(12);
}

int leaves_writes_ecx_91c_a0(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x91Cu, 0xA0); }

/* 0x000D9C00: entry i (1..9) of the table at 0x00250B28; any other index
 * gives entry 1. */
#define TABLE_250B28_VA 0x00250B28u

static uint32_t table_250b28_at(uint32_t i)
{
    return GUEST(const uint32_t, TABLE_250B28_VA)[i >= 1u && i <= 9u ? i : 1u];
}

void leaves_glue_table_250b28_at(void) { g_eax = table_250b28_at(g_ecx); guest_return(0); }

/* 0x000DABA0: exchange the value at +0x18. Returns the old one. */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t value; } Value18;           /* +0x18 */
_Static_assert(offsetof(Value18, value) == 0x18, "Value18 layout");

static uint32_t exchange_18(Value18 *o, uint32_t v)
{
    uint32_t old = o->value;
    o->value = v;
    return old;
}

void leaves_glue_exchange_18(void)
{
    g_edx = guest_arg(0);                /* residue */
    g_eax = exchange_18(GUEST(Value18, g_ecx), g_edx);
    guest_return(4);
}

int leaves_writes_ecx_18_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x18u, 4); }

/* 0x0010BC50: a 3x4 matrix (translation in the fourth column) as a 4x4
 * with the translation moved to the bottom row: {r0, 0}, {r1, 0}, {r2, 0},
 * {t, 1.0}. */
typedef struct { uint32_t m[4][4]; } Mat44Bits;

static void mat34_to_mat44(Mat44Bits *d, const Mat34Bits *s)
{
    const float one = 1.0f;
    for (int r = 0; r < 3; r++) {
        memcpy(d->m[r], s->m[r], 12);
        d->m[r][3] = 0;
    }
    for (int c = 0; c < 3; c++)
        d->m[3][c] = s->m[c][3];
    memcpy(&d->m[3][3], &one, 4);
}

void leaves_glue_mat34_to_mat44(void)
{
    const Mat34Bits *s = GUEST(Mat34Bits, g_edx);
    mat34_to_mat44(GUEST(Mat44Bits, g_ecx), s);
    g_eax = s->m[1][3];                  /* residue */
    g_edx = s->m[2][3];
    guest_return(0);
}

int leaves_writes_ecx_40(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x40); }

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

void leaves_glue_pool_ccc_take(void)
{
    uint32_t out = guest_arg(1);
    PoolCCC *p = GUEST(PoolCCC, g_ecx);
    g_eax = pool_ccc_take(p, GUEST(uint32_t, guest_arg(0)), GUEST(uint32_t, out));
    g_edx = p->free;                     /* residue */
    g_ecx = out;
    guest_return(8);
}

int leaves_writes_pool_ccc_take(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, guest_arg(0), 4);
    n = leaves_add_range(out, max, n, guest_arg(1), 4);
    n = leaves_add_range(out, max, n, g_ecx + 0xCB8u, 4);
    return leaves_add_range(out, max, n, g_ecx + 0xCCCu, 4);
}

/* 0x00113920: set a pair. */
static void set_pair_0(KeyValuePair *p, uint32_t a, uint32_t b)
{
    p->key = a;
    p->value = b;
}

void leaves_glue_set_pair_0(void)
{
    g_eax = guest_arg(0);
    g_edx = guest_arg(1);                /* residue */
    set_pair_0(GUEST(KeyValuePair, g_ecx), g_eax, g_edx);
    guest_return(8);
}

/* 0x00114530: {-2, -2}. */
typedef struct { int32_t a, b; } IntPair;

static void init_minus2_pair(IntPair *p)
{
    p->a = -2;
    p->b = -2;
}

void leaves_glue_init_minus2_pair(void) { init_minus2_pair(GUEST(IntPair, g_ecx)); g_eax = g_ecx; guest_return(0); }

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

void leaves_glue_list_erase_pooled(void)
{
    uint32_t out = guest_arg(0), next = list_erase_pooled(GUEST(PooledList, g_ecx), guest_arg(1));
    GUEST_U32(out) = next;
    g_edx = next;                        /* residue */
    g_eax = out;
    guest_return(8);
}

int leaves_writes_list_erase_pooled(GuestRange *out, int max)
{
    uint32_t l = g_ecx, node = guest_arg(1);
    int n = leaves_add_range(out, max, 0, node, 8);
    n = leaves_add_range(out, max, n, GUEST_U32(node + 4u), 4);
    n = leaves_add_range(out, max, n, GUEST_U32(node) + 4u, 4);
    n = leaves_add_range(out, max, n, l + 0x0Cu, 4);
    n = leaves_add_range(out, max, n, l + 0x20u, 8);
    return leaves_add_range(out, max, n, guest_arg(0), 4);
}

/* 0x0012FB20: the value paired with a key: the key's index among the keys
 * selects from the values. 0 when absent. */
typedef struct {
    uint8_t    unknown_0x00[0x48];
    DwordArray keys;             /* +0x48 */
    uint8_t    unknown_0x50[0x38];
    uint32_t   values;           /* +0x88  uint32_t[] */
} PairedArrays;
_Static_assert(offsetof(PairedArrays, keys) == 0x48, "PairedArrays layout");
_Static_assert(offsetof(PairedArrays, values) == 0x88, "PairedArrays layout");

static uint32_t lookup_paired_48(const PairedArrays *o, uint32_t key)
{
    int32_t i = find_dword(&o->keys, key);
    return i < 0 ? 0u : GUEST(const uint32_t, o->values)[i];
}

void leaves_glue_lookup_paired_48(void)
{
    const PairedArrays *o = GUEST(PairedArrays, g_ecx);
    uint32_t key = guest_arg(0);
    g_eax = lookup_paired_48(o, key);
    if (find_dword(&o->keys, key) >= 0)
        g_ecx = o->values;               /* residue */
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

void leaves_glue_copy_construct_23a35c(void)
{
    copy_construct_23a35c(GUEST(TransformNode, g_ecx), GUEST(const TransformNodeDesc, guest_arg(0)));
    g_edx = GUEST(const TransformNodeDesc, guest_arg(0))->field_0x08;   /* residue */
    g_eax = g_ecx;
    g_ecx = GUEST(const TransformNode, g_eax)->base.parent;
    guest_return(4);
}

int leaves_writes_copy_construct_23a35c(GuestRange *out, int max)
{
    int n = leaves_add_range(out, max, 0, g_ecx, 0x50);
    return leaves_add_range(out, max, n, GUEST_U32(guest_arg(0) + 4u) + 6u, 2);
}

/* 0x0016AEB0: reset eight 16-bit counters (6 bytes apart), two values and
 * a flag. */
typedef struct { uint16_t value; uint8_t unknown_0x02[4]; } Counter6;
typedef struct {
    uint8_t  unknown_0x00[0x24];
    Counter6 counter[7];         /* +0x24 */
    uint16_t counter_7;          /* +0x4E  the eighth; its tail is field_0x50 */
    uint32_t field_0x50;         /* +0x50 */
    uint32_t field_0x54;         /* +0x54 */
    uint8_t  flag;               /* +0x58 */
} Counters24;
_Static_assert(offsetof(Counters24, counter_7) == 0x4E, "Counters24 layout");
_Static_assert(offsetof(Counters24, flag) == 0x58, "Counters24 layout");

static void reset_16aeb0(Counters24 *o)
{
    for (int i = 0; i < 7; i++)
        o->counter[i].value = 0;
    o->counter_7 = 0;
    o->field_0x54 = 0;
    o->field_0x50 = 0;
    o->flag = 0;
}

void leaves_glue_reset_16aeb0(void)
{
    uint32_t d = g_ecx;
    reset_16aeb0(GUEST(Counters24, d));
    g_eax = d;
    g_ecx = 0;                           /* residue */
    g_edx = d + 0x44u;
    guest_return(0);
}

int leaves_writes_ecx_24_35(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x24u, 0x35); }

/* The class with the vtable at 0x00228A30: five values. */
#define VTABLE_228A30 0x00228A30u

typedef struct { uint32_t vtable; uint32_t value[5]; } Class228A30;
typedef struct { uint32_t first; Class228A30 inner; } Wrapped228A30;            /* +0x04 */

/* 0x000381C0: construct a wrapper: a first value, and a copy of another
 * Class228A30's values. */
static void construct_228a30_copy(Wrapped228A30 *d, const uint32_t *first, const Class228A30 *src)
{
    d->first = *first;
    d->inner.vtable = VTABLE_228A30;
    memcpy(d->inner.value, src->value, sizeof d->inner.value);
}

void leaves_glue_construct_228a30_copy(void)
{
    const Class228A30 *b = GUEST(Class228A30, guest_arg(1));
    construct_228a30_copy(GUEST(Wrapped228A30, g_ecx), GUEST(const uint32_t, guest_arg(0)), b);
    g_edx = b->value[3];                 /* residue */
    g_eax = g_ecx;
    g_ecx = b->value[4];
    guest_return(8);
}

int leaves_writes_ecx_1c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x1C); }

/* 0x0003A410: construct from five values. */
static void construct_228a30(Class228A30 *d, const uint32_t *values)
{
    memcpy(d->value, values, sizeof d->value);
    d->vtable = VTABLE_228A30;
}

void leaves_glue_construct_228a30(void)
{
    uint32_t values[5];
    for (uint32_t i = 0; i < 5; i++)
        values[i] = guest_arg(i);
    construct_228a30(GUEST(Class228A30, g_ecx), values);
    g_edx = values[3];                   /* residue */
    g_eax = g_ecx;
    g_ecx = values[4];
    guest_return(20);
}

/* ------------------------------------------------------------ batch 33 */

/* 0x00052F00: bit 10 of the linked object's flags, or 0 without a link. */
typedef struct { uint32_t unknown_0x00[2]; uint32_t flags; } Flags08;              /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t link; } Link4C;             /* +0x4C: Flags08 *, may be 0 */
_Static_assert(offsetof(Link4C, link) == 0x4C, "Link4C layout");

static bool flag_4c_8_bit10(const Link4C *o)
{
    return o->link && (GUEST(const Flags08, o->link)->flags & (1u << 10));
}

void leaves_glue_flag_4c_8_bit10(void) { g_eax = flag_4c_8_bit10(GUEST(Link4C, g_ecx)); guest_return(0); }

/* 0x00059530: set or clear the bits of a mask in the flags at +0x10. */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t flags; } Flags10;            /* +0x10 */
_Static_assert(offsetof(Flags10, flags) == 0x10, "Flags10 layout");

static void flags_10_update(Flags10 *o, bool set, uint32_t mask)
{
    if (set)
        o->flags |= mask;
    else
        o->flags &= ~mask;
}

void leaves_glue_flags_10_update(void)
{
    Flags10 *o = GUEST(Flags10, g_ecx);
    uint32_t mask = guest_arg(1);
    bool set = *GUEST(uint8_t, g_esp + 4u) != 0;
    flags_10_update(o, set, mask);
    g_edx = set ? o->flags : ~mask;      /* residue */
    g_eax = set ? mask : o->flags;
    guest_return(8);
}

int leaves_writes_ecx_10_4b(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x10u, 4); }

/* 0x0005AEA0: erase [first, last) -- element addresses -- from an inline
 * array of 8-byte elements: the tail moves down. Counts come from byte
 * differences shifted right arithmetically (as in u16_array_erase).
 * Returns the new count. */
typedef struct { uint32_t a, b; } Element8;
typedef struct { uint32_t count; Element8 element[]; } InlineArray8;

static uint32_t array8_erase(InlineArray8 *a, uint32_t a_va, uint32_t first, uint32_t last)
{
    uint32_t elements = a_va + (uint32_t)offsetof(InlineArray8, element);
    int32_t after = (int32_t)(a->count * 8u + elements - last) >> 3;
    int32_t removed = (int32_t)(last - first) >> 3;
    int32_t at = (int32_t)(first - elements) >> 3;
    for (int32_t k = 0; k < after; k++)
        a->element[at + k] = a->element[at + removed + k];
    a->count -= (uint32_t)removed;
    return a->count;
}

void leaves_glue_array8_erase(void)
{
    g_eax = array8_erase(GUEST(InlineArray8, g_ecx), g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int leaves_writes_array8_erase(GuestRange *out, int max)
{
    uint32_t a = g_ecx, first = guest_arg(0), last = guest_arg(1);
    int32_t n = (int32_t)(GUEST_U32(a) * 8u - last + a + 4u) >> 3;
    int32_t idx = (int32_t)(first - a - 4u) >> 3;
    int k = leaves_add_range(out, max, 0, a, 4);
    if (n > 0) {
        if (n > 6 * 64)
            return -1;
        k = leaves_add_range(out, max, k, a + (uint32_t)idx * 8u + 4u, (uint32_t)n * 8u);
    }
    return k;
}

/* 0x000824D0: constructor of the class with the vtable at 0x0022D5E8, from
 * an owner and three values: two maxima starting at -FLT_MAX, two indices
 * at -2 (none), an empty list, the rest zero. */
#define VTABLE_22D5E8 0x0022D5E8u

typedef struct { uint8_t unknown_0x000[0x12C]; uint32_t field_0x12C; } Owner12C;  /* +0x12C */
typedef struct {
    uint32_t  vtable;
    uint32_t  field_0x04;        /* +0x04  the owner's field_0x12C */
    uint32_t  owner;             /* +0x08  Owner12C * */
    uint32_t  field_0x0C[6];     /* +0x0C .. +0x20 */
    float     max_a, max_b;      /* +0x24, +0x28 */
    uint8_t   flag_0x2C, flag_0x2D;
    uint8_t   unknown_0x2E[2];
    uint32_t  value_a, value_b;  /* +0x30, +0x34 */
    uint32_t  field_0x38, field_0x3C;
    uint8_t   flag_0x40;         /* +0x40 */
    uint8_t   unknown_0x41[3];
    int32_t   index_a;           /* +0x44  -2 */
    uint32_t  field_0x48, field_0x4C;
    uint8_t   flag_0x50;         /* +0x50 */
    uint8_t   unknown_0x51[3];
    int32_t   index_b;           /* +0x54  -2 */
    SmallList list;              /* +0x58 */
    uint32_t  field_0x64;        /* +0x64 */
    uint32_t  value_c;           /* +0x68 */
} Class22D5E8;
_Static_assert(offsetof(Owner12C, field_0x12C) == 0x12C, "Owner12C layout");
_Static_assert(offsetof(Class22D5E8, max_a) == 0x24, "Class22D5E8 layout");
_Static_assert(offsetof(Class22D5E8, index_a) == 0x44, "Class22D5E8 layout");
_Static_assert(offsetof(Class22D5E8, list) == 0x58, "Class22D5E8 layout");
_Static_assert(offsetof(Class22D5E8, value_c) == 0x68, "Class22D5E8 layout");

static void construct_22d5e8(Class22D5E8 *d, uint32_t d_va, uint32_t owner, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t list = d_va + (uint32_t)offsetof(Class22D5E8, list);
    d->vtable = VTABLE_22D5E8;
    d->field_0x04 = GUEST(const Owner12C, owner)->field_0x12C;
    d->owner = owner;
    memset(d->field_0x0C, 0, sizeof d->field_0x0C);
    d->flag_0x2C = 0;
    d->flag_0x2D = 0;
    d->max_a = -FLT_MAX;
    d->max_b = -FLT_MAX;
    d->value_a = a;
    d->value_b = b;
    d->field_0x38 = 0;
    d->field_0x3C = 0;
    d->flag_0x40 = 0;
    d->index_a = -2;
    d->index_b = -2;
    d->field_0x48 = 0;
    d->field_0x4C = 0;
    d->flag_0x50 = 0;
    d->list.next = list;
    d->list.prev = list;
    d->list.count = 0;
    d->field_0x64 = 0;
    d->value_c = c;
}

void leaves_glue_construct_22d5e8(void)
{
    uint32_t d = g_ecx;
    construct_22d5e8(GUEST(Class22D5E8, d), d, guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3));
    g_ecx = guest_arg(3);                /* residue: c, the list */
    g_edx = d + (uint32_t)offsetof(Class22D5E8, list);
    g_eax = d;
    guest_return(16);
}

int leaves_writes_ecx_6c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x6C); }

/* 0x00088590: flag the queued event (batch 27) with an id. Returns whether
 * it was found; *index = its index, or where the search stopped. */
static int32_t event_queue_find(const EventQueue *q, uint32_t id)
{
    for (int32_t i = 0; i < q->count; i++)
        if (q->event[i].id == id)
            return i;
    return -1;
}

static bool rec16_24_flag(EventQueue *q, uint32_t id)
{
    int32_t i = event_queue_find(q, id);
    if (i < 0)
        return false;
    q->event[i].flag_byte[0] = 1;
    return true;
}

void leaves_glue_rec16_24_flag(void)
{
    EventQueue *q = GUEST(EventQueue, g_ecx);
    int32_t i = event_queue_find(q, guest_arg(0));
    rec16_24_flag(q, guest_arg(0));
    if (i >= 0)                          /* residue: the byte offset, or the count reached */
        g_eax = (uint32_t)i * (uint32_t)sizeof(QueuedEvent);
    else
        g_eax = q->count > 0 ? (uint32_t)q->count : 0u;
    guest_return(4);
}

int leaves_writes_rec16_24_flag(GuestRange *out, int max)
{
    int32_t i = event_queue_find(GUEST(EventQueue, g_ecx), guest_arg(0));
    return i < 0 ? 0 : leaves_add_range(out, max, 0, g_ecx + 0x28u + 16u * (uint32_t)i, 1);
}

/* 0x0008B3A0: set up four fixed-size pools carved out of this object:
 * 0x400 entries at +0, 0x180 at +0x2000, 0x80 at +0x3200 and 8 at +0x3800,
 * each live and empty. */
typedef struct { uint8_t live; uint8_t unknown_0x01[3]; uint32_t used, size, base; } FixedPool;
typedef struct {
    uint8_t   unknown_0x0000[0x3A40];
    uint32_t  field_0x3A40[3];   /* +0x3A40 */
    FixedPool pool[4];           /* +0x3A4C */
} Pools3A40;
_Static_assert(sizeof(FixedPool) == 16, "FixedPool size");
_Static_assert(offsetof(Pools3A40, pool) == 0x3A4C, "Pools3A40 layout");

static void pools_3a40_init(Pools3A40 *d, uint32_t d_va)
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

void leaves_glue_pools_3a40_init(void)
{
    uint32_t d = g_ecx;
    pools_3a40_init(GUEST(Pools3A40, d), d);
    g_edx = (g_edx & ~0xFFu) | 1u;       /* residue: the flag, the last base */
    g_ecx = d + 0x3800u;
    g_eax = d;
    guest_return(0);
}

int leaves_writes_ecx_3a40_4c(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x3A40u, 0x4C); }

/* 0x00096930: binary search of a sorted inline array of dwords, unsigned.
 * Returns the element's address, or the end. */
typedef struct { int32_t count; uint32_t value[]; } InlineDwords;

static uint32_t bsearch_u32(const InlineDwords *a, uint32_t a_va, uint32_t key)
{
    int32_t lo = 0, hi = a->count - 1, found = a->count;
    while (lo <= hi) {
        int32_t mid = (lo + hi) / 2;
        if (a->value[mid] > key) {
            hi = mid - 1;
        } else if (a->value[mid] < key) {
            lo = mid + 1;
        } else {
            found = mid;
            break;
        }
    }
    return a_va + (uint32_t)offsetof(InlineDwords, value) + 4u * (uint32_t)found;
}

void leaves_glue_bsearch_u32(void)
{
    uint32_t out = guest_arg(0);
    GUEST_U32(out) = bsearch_u32(GUEST(InlineDwords, g_ecx), g_ecx, GUEST_U32(guest_arg(1)));
    g_eax = out;
    guest_return(8);
}

/* 0x00097C00: clear two flags. */
typedef struct { uint8_t unknown_0x00[0x34]; uint8_t flag_0x34, unknown_0x35[2], flag_0x37; } Flags34;
_Static_assert(offsetof(Flags34, flag_0x37) == 0x37, "Flags34 layout");

static void clear_34_37(Flags34 *o)
{
    o->flag_0x34 = 0;
    o->flag_0x37 = 0;
}

void leaves_glue_clear_34_37(void)
{
    clear_34_37(GUEST(Flags34, g_ecx));
    g_eax &= ~0xFFu;                     /* residue */
    guest_return(0);
}

int leaves_writes_ecx_34_4(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x34u, 4); }

/* 0x000B9660: the index of the first nonzero entry, or last + 1 when all
 * are zero (0 when the array is empty: last < 0). */
typedef struct { uint32_t data; uint32_t unknown_0x04; int32_t last; } LastIndexed;   /* data: uint32_t[] */

static int32_t first_nonzero_index(const LastIndexed *a)
{
    const uint32_t *data = GUEST(const uint32_t, a->data);
    int32_t i;
    for (i = 0; i <= a->last; i++)
        if (data[i] != 0)
            break;
    return a->last < 0 ? 0 : i;
}

void leaves_glue_first_nonzero_index(void)
{
    const LastIndexed *a = GUEST(LastIndexed, g_ecx);
    int32_t i = first_nonzero_index(a);
    g_edx = (uint32_t)a->last;           /* residue */
    if (a->last >= 0)
        g_ecx = a->data + 4u * (uint32_t)i;
    g_eax = (uint32_t)i;
    guest_return(0);
}

/* 0x000BB6E0: set the vector at +0xE0. */
typedef struct { uint8_t unknown_0x00[0xE0]; uint32_t vector[4]; } VectorE0;      /* +0xE0 */
_Static_assert(offsetof(VectorE0, vector) == 0xE0, "VectorE0 layout");

static void set_vec4_e0(VectorE0 *o, const uint32_t *v) { memcpy(o->vector, v, sizeof o->vector); }

void leaves_glue_set_vec4_e0(void)
{
    uint32_t src = guest_arg(0);
    set_vec4_e0(GUEST(VectorE0, g_ecx), GUEST(const uint32_t, src));
    g_eax = src;
    guest_return(4);
}

/* 0x000D7610: exchange the value at +0x44 of the object *0x00250A5C.
 * Returns the old one. */
#define HOLDER_250A5C_VA 0x00250A5Cu

typedef struct { uint8_t unknown_0x00[0x44]; uint32_t value; } Value44;           /* +0x44 */
_Static_assert(offsetof(Value44, value) == 0x44, "Value44 layout");

static uint32_t exchange_250a5c_44(uint32_t v)
{
    Value44 *o = GUEST(Value44, GUEST_U32(HOLDER_250A5C_VA));
    uint32_t old = o->value;
    o->value = v;
    return old;
}

void leaves_glue_exchange_250a5c_44(void)
{
    g_eax = exchange_250a5c_44(g_ecx);
    g_edx = GUEST_U32(HOLDER_250A5C_VA); /* residue */
    guest_return(0);
}

int leaves_writes_exchange_250a5c_44(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(HOLDER_250A5C_VA) + 0x44u, 4);
}

/* 0x000D81F0: the start or the end of the context stack's span (the end
 * is computed as (end - start) + start). */
static uint32_t global_250a9c_edge(bool start)
{
    const ContextStack *c = context_stack();
    return start ? c->span_start : (c->span_end - c->span_start) + c->span_start;
}

void leaves_glue_global_250a9c_edge(void)
{
    bool start = (g_ecx & 0xFFu) != 0;
    g_eax = global_250a9c_edge(start);
    if (!start) {                        /* residue */
        g_ecx = context_owner();
        g_edx = context_stack()->span_start;
    }
    guest_return(0);
}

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

void leaves_glue_teardown_23389c(void)
{
    g_eax = teardown_23389c(GUEST(Class23389C, g_ecx));
    g_edx = 0;                           /* residue */
    guest_return(0);
}

int leaves_writes_teardown_23389c(GuestRange *out, int max)
{
    uint32_t e = GUEST_U32(GLOBAL_LIST_250AE8);
    int n = leaves_add_range(out, max, 0, g_ecx, 5);
    n = leaves_add_range(out, max, n, e, 12);
    n = leaves_add_range(out, max, n, GUEST_U32(e + 4u), 4);
    n = leaves_add_range(out, max, n, GUEST_U32(e) + 4u, 4);
    return leaves_add_range(out, max, n, GLOBAL_LIST_250AE8 + 0x0Cu, 4);
}

/* 0x000E7810: default constructor of the class with the vtable at
 * 0x0023417C. */
#define VTABLE_23417C 0x0023417Cu

typedef struct {
    uint32_t vtable;
    uint32_t field_0x04, field_0x08, field_0x0C;
    uint32_t unknown_0x10[2];
    uint16_t field_0x18;         /* +0x18 */
} Class23417C;
_Static_assert(offsetof(Class23417C, field_0x18) == 0x18, "Class23417C layout");

static void construct_23417c(Class23417C *d)
{
    d->field_0x04 = 0;
    d->vtable = VTABLE_23417C;
    d->field_0x08 = 0;
    d->field_0x0C = 0;
    d->field_0x18 = 0;
}

void leaves_glue_construct_23417c(void)
{
    construct_23417c(GUEST(Class23417C, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

/* 0x000FF110: does this handle's Record248 have a nonzero field_0x08? */
static bool record_248_has_8(const Record248Handle *h)
{
    return GUEST(const Record248, record_248_address(h->index))->field_0x08 != 0;
}

void leaves_glue_record_248_has_8(void)
{
    const Record248Handle *h = GUEST(Record248Handle, g_ecx);
    bool has = record_248_has_8(h);
    g_edx = record_248_table();          /* residue: al only, over index * 0x248 */
    g_eax = ((h->index * (uint32_t)sizeof(Record248)) & ~0xFFu) | has;
    g_ecx = has;
    guest_return(0);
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

void leaves_glue_construct_23a1f8(void)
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

int leaves_writes_construct_23a1f8(GuestRange *out, int max)
{
    int32_t n = (int32_t)GUEST_U32(guest_arg(0) + 8u);
    if (n > 200)
        return -1;
    return leaves_add_range(out, max, 0, g_ecx, 0x10u + (n > 0 ? (uint32_t)n * 16u : 0u));
}

/* ------------------------------------------------------------ batch 34 */

/* 0x0017BEC0 (object in eax, n in edx, table in esi): record the size and,
 * for n > 1, fill a twiddle table of n floats, x87 throughout. With
 * h = n / 2, the step s = (float)(K / h) and D the gain:
 *     table[0] = cos(h s)            table[h] = table[0] * half
 *     table[i] = cos(i s) * D        table[n - i] = sin(i s) * D   (0 < i < h)
 * K, half and D are the constants at 0x00225C8C, 0x00225C3C, 0x00238F40.
 * Returns the last loop count; *step = s. Never called on the farm route,
 * so the shadow harness has not checked it. */
#define TWIDDLE_ANGLE_VA 0x00225C8Cu
#define TWIDDLE_HALF_VA  0x00225C3Cu
#define TWIDDLE_GAIN_VA  0x00238F40u

typedef struct { uint32_t unknown_0x00; int32_t size; } TwiddleOwner;            /* +0x04 */

static int32_t twiddle_table(TwiddleOwner *o, float *table, int32_t n, float *step)
{
    int32_t h = n >> 1, i;
    double hd = (double)h, first, gain;
    float s;
    o->size = n;
    if (n <= 1)
        return 0;
    s = (float)x87_round(*GUEST(float, TWIDDLE_ANGLE_VA) / hd);
    first = x87_fcos(x87_round(hd * s));
    gain = *GUEST(double, TWIDDLE_GAIN_VA);
    table[0] = (float)first;
    table[h] = (float)x87_round(first * *GUEST(float, TWIDDLE_HALF_VA));
    for (i = 1; i < h; i++) {
        double a = x87_round((double)i * s);
        table[i] = (float)x87_round(x87_fcos(a) * gain);
        table[n - i] = (float)x87_round(x87_fsin(a) * gain);
    }
    *step = s;
    return i;
}

void leaves_glue_twiddle_table(void)
{
    int32_t n = (int32_t)g_edx, h = n >> 1, last;
    float s;
    last = twiddle_table(GUEST(TwiddleOwner, g_eax), GUEST(float, g_esi), n, &s);
    if (n > 1) {                         /* residue: loop registers and the stack temps */
        g_ecx = (uint32_t)h;
        if (h > 1)
            g_edx = g_esi + 4u * (uint32_t)(n - h) - 4u;
        g_eax = (uint32_t)last;
        GUEST_U32(g_esp - 4u) = (uint32_t)last;
        *GUEST(float, g_esp - 8u) = s;
    }
    guest_return(0);
}

int leaves_writes_twiddle_table(GuestRange *out, int max)
{
    int32_t n = (int32_t)g_edx;
    int k = leaves_add_range(out, max, 0, g_eax + 4u, 4);
    if (n <= 1)
        return k;
    if (n > 6 * 128)
        return -1;
    return leaves_add_range(out, max, k, g_esi, (uint32_t)n * 4u);
}

/* 0x00017EA0: clamp x to [lo, hi] by x87 compares: max(x, lo) (x when
 * unordered), then hi when above it. *status = the second compare's status
 * word. */
static double clamp_17ea0(float x, float lo, float hi, uint16_t *status)
{
    double m = ((x87_compare(x, lo) & (X87_C0 | X87_C2)) == X87_C0) ? (double)lo : (double)x;
    if (!(x87_compare_pushed(m, m, hi, status) & (X87_C0 | X87_C3)))
        m = hi;
    return m;
}

void leaves_glue_clamp_17ea0(void)
{
    uint16_t sw;
    double m = clamp_17ea0(*GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u),
                           *GUEST(float, g_esp + 12u), &sw);
    g_eax = (g_eax & 0xFFFF0000u) | sw;  /* residue */
    guest_return(12);
    guest_return_st0(m);
}

/* 0x0001E7E0: clear bit 2 of the flags of every object in the array of
 * {object, -} entries (count and base re-read every step); null objects are
 * skipped. Returns where the walk ended. */
typedef struct { uint32_t object; uint32_t unknown_0x04; } PointerEntry8;
typedef struct { uint32_t unknown_0x00[3]; uint32_t flags; } Flags0C;             /* +0x0C */
typedef struct {
    uint32_t unknown_0x00[3];
    uint32_t count;              /* +0x0C */
    uint32_t unknown_0x10;
    uint32_t entries;            /* +0x14  PointerEntry8[] */
} ObjectEntries;
_Static_assert(offsetof(ObjectEntries, entries) == 0x14, "ObjectEntries layout");

static uint32_t clear_bit2_entries(const ObjectEntries *a)
{
    uint32_t e;
    for (e = a->entries; e != a->entries + a->count * (uint32_t)sizeof(PointerEntry8); e += sizeof(PointerEntry8)) {
        uint32_t o = GUEST(const PointerEntry8, e)->object;
        if (o)
            GUEST(Flags0C, o)->flags &= ~4u;
    }
    return e;
}

void leaves_glue_clear_bit2_entries(void)
{
    g_eax = clear_bit2_entries(GUEST(ObjectEntries, g_ecx));
    g_edx = g_eax;                       /* residue */
    guest_return(0);
}

int leaves_writes_clear_bit2_entries(GuestRange *out, int max)
{
    uint32_t s = g_ecx, e = GUEST_U32(s + 0x14u), end = e + GUEST_U32(s + 0x0Cu) * 8u;
    int n = 0;
    for (; e != end; e += 8u) {
        uint32_t o = GUEST_U32(e);
        if (o) {
            n = leaves_add_range(out, max, n, o + 0x0Cu, 4);
            if (n < 0)
                return -1;
        }
    }
    return n;
}

/* 0x0004C0B0: constructor: a vector from the defaults at 0x00278BEC, then
 * three rows {value, 0, 0, 0, 0, 1.0}. */
typedef struct { uint32_t value; uint32_t zero[4]; float one; } ValueRow;
typedef struct { uint32_t vector[3]; ValueRow row[3]; } Rows4C0B0;               /* +0x0C */
_Static_assert(sizeof(Rows4C0B0) == 0x54, "Rows4C0B0 size");

static void construct_4c0b0(Rows4C0B0 *d, uint32_t value)
{
    memcpy(d->vector, GUEST(const uint32_t, DEFAULTS_278BEC_VA), sizeof d->vector);
    for (int r = 0; r < 3; r++) {
        d->row[r].value = value;
        memset(d->row[r].zero, 0, sizeof d->row[r].zero);
        d->row[r].one = 1.0f;
    }
}

void leaves_glue_construct_4c0b0(void)
{
    uint32_t a = guest_arg(0);
    construct_4c0b0(GUEST(Rows4C0B0, g_ecx), a);
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    g_edx = a;
    guest_return(4);
}

int leaves_writes_ecx_54(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x54); }

/* 0x0004EC30: constructor: an owner, zeros and a cleared flag. */
typedef struct { uint32_t owner; uint32_t field_0x04[6]; uint8_t flag; } Owned1D;   /* +0x1C */
_Static_assert(offsetof(Owned1D, flag) == 0x1C, "Owned1D layout");

static void construct_owner_1d(Owned1D *d, uint32_t owner)
{
    d->owner = owner;
    memset(d->field_0x04, 0, sizeof d->field_0x04);
    d->flag = 0;
}

void leaves_glue_construct_owner_1d(void)
{
    construct_owner_1d(GUEST(Owned1D, g_ecx), guest_arg(0));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(4);
}

int leaves_writes_ecx_1d(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x1D); }

/* 0x0004F590: the linked object's value, or the default at 0x00229A48
 * without a link. */
#define DEFAULT_229A48_VA 0x00229A48u

typedef struct { uint8_t unknown_0x00[0x34]; float value; } Value34;              /* +0x34 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t link; } Link30;             /* +0x30: Value34 *, may be 0 */
_Static_assert(offsetof(Value34, value) == 0x34, "Value34 layout");
_Static_assert(offsetof(Link30, link) == 0x30, "Link30 layout");

static float float_30_34_or_default(const Link30 *o)
{
    return o->link ? GUEST(const Value34, o->link)->value : *GUEST(float, DEFAULT_229A48_VA);
}

void leaves_glue_float_30_34_or_default(void)
{
    const Link30 *o = GUEST(Link30, g_ecx);
    float v = float_30_34_or_default(o);
    g_eax = o->link;                     /* residue */
    guest_return(0);
    guest_return_st0(v);
}

/* 0x000508B0, 0x00050920: bits 0 and 2 of the linked object's flags
 * (batch 33's Link4C), or 0 without a link. */
static bool flag_4c_8_bit(const Link4C *o, unsigned bit)
{
    return o->link && (GUEST(const Flags08, o->link)->flags & (1u << bit));
}

void leaves_glue_flag_4c_8_bit0(void) { g_eax = flag_4c_8_bit(GUEST(Link4C, g_ecx), 0); guest_return(0); }
void leaves_glue_flag_4c_8_bit2(void) { g_eax = flag_4c_8_bit(GUEST(Link4C, g_ecx), 2); guest_return(0); }

/* 0x0005AC50: progress as done / total on the x87, or 0.0 (0x00225C20)
 * when the two markers agree. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t marker_a;           /* +0x04 */
    uint32_t unknown_0x08[2];
    uint32_t marker_b;           /* +0x10 */
    uint8_t  unknown_0x14[0x44];
    int32_t  total;              /* +0x58 */
    uint32_t unknown_0x5C;
    int32_t  done;               /* +0x60 */
} Progress;
_Static_assert(offsetof(Progress, marker_b) == 0x10, "Progress layout");
_Static_assert(offsetof(Progress, total) == 0x58, "Progress layout");
_Static_assert(offsetof(Progress, done) == 0x60, "Progress layout");

static double progress_60_58(const Progress *p)
{
    if (p->marker_a == p->marker_b)
        return CONST_225C20_F;
    return x87_round((double)p->done / (double)p->total);
}

void leaves_glue_progress_60_58(void)
{
    const Progress *p = GUEST(Progress, g_ecx);
    double r = progress_60_58(p);
    g_eax = p->marker_a;                 /* residue */
    guest_return(0);
    guest_return_st0(r);
}

/* ------------------------------------------------------------ batch 35 */

/* 0x0005AC70, 0x0005AC80: set a value into both halves of a pair. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t pair_14[2], pair_1c[2]; } Pairs14;   /* +0x14, +0x1C */
_Static_assert(offsetof(Pairs14, pair_1c) == 0x1C, "Pairs14 layout");

static void set_both(uint32_t pair[2], uint32_t v)
{
    pair[0] = v;
    pair[1] = v;
}

void leaves_glue_set_14_18(void)
{
    g_eax = g_edx = guest_arg(0);        /* residue */
    set_both(GUEST(Pairs14, g_ecx)->pair_14, g_eax);
    guest_return(4);
}

void leaves_glue_set_1c_20(void)
{
    g_eax = g_edx = guest_arg(0);        /* residue */
    set_both(GUEST(Pairs14, g_ecx)->pair_1c, g_eax);
    guest_return(4);
}

int leaves_writes_ecx_1c_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x1Cu, 8); }
int leaves_writes_ecx_14_8(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x14u, 8); }

/* 0x00063D90: hand a value and this one's own setting to every child, and
 * keep both. The array and the setting are re-read every step. */
typedef struct { uint32_t unknown_0x00; uint32_t value, setting; } BroadcastChild;   /* +0x04, +0x08 */
typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t setting;            /* +0x20 */
    uint8_t  unknown_0x24[0x30];
    uint32_t child_count;        /* +0x54 */
    uint32_t unknown_0x58;
    uint32_t children;           /* +0x5C  BroadcastChild *[] */
    uint32_t value, kept_setting;   /* +0x60, +0x64 */
} Broadcaster;
_Static_assert(offsetof(Broadcaster, child_count) == 0x54, "Broadcaster layout");
_Static_assert(offsetof(Broadcaster, kept_setting) == 0x64, "Broadcaster layout");

static void broadcast_to_children(Broadcaster *b, uint32_t v)
{
    for (uint32_t e = b->children; e != b->children + b->child_count * 4u; e += 4u) {
        BroadcastChild *c = GUEST(BroadcastChild, GUEST_U32(e));
        c->value = v;
        c->setting = b->setting;
    }
    b->value = v;
    b->kept_setting = b->setting;
}

void leaves_glue_broadcast_to_children(void)
{
    Broadcaster *b = GUEST(Broadcaster, g_ecx);
    uint32_t v = guest_arg(0);
    broadcast_to_children(b, v);
    g_edx = b->setting;                  /* residue */
    g_eax = v;
    guest_return(4);
}

int leaves_writes_broadcast_to_children(GuestRange *out, int max)
{
    uint32_t s = g_ecx, e = GUEST_U32(s + 0x5Cu), end = e + GUEST_U32(s + 0x54u) * 4u;
    int n = leaves_add_range(out, max, 0, s + 0x60u, 8);
    for (; e != end; e += 4u) {
        n = leaves_add_range(out, max, n, GUEST_U32(e) + 4u, 8);
        if (n < 0)
            return -1;
    }
    return n;
}

/* 0x0006ACC0: the object *0x002487A8 links at +0x44, when that one is
 * active; else 0. */
#define HOLDER_2487A8_VA 0x002487A8u

typedef struct { uint8_t unknown_0x00[0xC8]; uint8_t active; } ActiveC8;          /* +0xC8 */
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t link; } Link44;             /* +0x44: ActiveC8 *, may be 0 */
_Static_assert(offsetof(ActiveC8, active) == 0xC8, "ActiveC8 layout");
_Static_assert(offsetof(Link44, link) == 0x44, "Link44 layout");

static uint32_t active_44_of_2487a8(void)
{
    uint32_t p = GUEST(const Link44, GUEST_U32(HOLDER_2487A8_VA))->link;
    return p && GUEST(const ActiveC8, p)->active ? p : 0u;
}

void leaves_glue_active_44_of_2487a8(void)
{
    uint32_t p = GUEST(const Link44, GUEST_U32(HOLDER_2487A8_VA))->link;
    g_eax = active_44_of_2487a8();
    if (p)                               /* residue: the flag in cl */
        g_ecx = (g_ecx & ~0xFFu) | GUEST(const ActiveC8, p)->active;
    guest_return(0);
}

/* 0x000899E0: default constructor of the class with the vtable at
 * 0x0022E980. */
#define VTABLE_22E980 0x0022E980u

typedef struct { uint32_t vtable; uint32_t field_0x04; } Class22E980;

static void construct_22e980(Class22E980 *d)
{
    d->vtable = VTABLE_22E980;
    d->field_0x04 = 0;
}

void leaves_glue_construct_22e980(void) { construct_22e980(GUEST(Class22E980, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* 0x0009D2B0: {0, 0, 0, 1.0, 0}; the argument is unused. */
typedef struct { uint32_t field_0x00[3]; float one; uint32_t field_0x10; } Init9D2B0;

static void init_9d2b0(Init9D2B0 *d)
{
    memset(d->field_0x00, 0, sizeof d->field_0x00);
    d->one = 1.0f;
    d->field_0x10 = 0;
}

void leaves_glue_init_9d2b0(void)
{
    init_9d2b0(GUEST(Init9D2B0, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(4);
}

int leaves_writes_ecx_14(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x14); }

/* 0x000A6FA0: constructor: a vector, a zero, and no tag (-1). */
typedef struct { uint32_t vector[3]; uint32_t field_0x0C; int32_t tag; } TaggedVec3;

static void construct_vec3_tag(TaggedVec3 *d, const uint32_t *v)
{
    memcpy(d->vector, v, sizeof d->vector);
    d->field_0x0C = 0;
    d->tag = -1;
}

void leaves_glue_construct_vec3_tag(void)
{
    const uint32_t *v = GUEST(const uint32_t, guest_arg(0));
    construct_vec3_tag(GUEST(TaggedVec3, g_ecx), v);
    g_edx = v[1];                        /* residue */
    g_eax = g_ecx;
    g_ecx = v[2];
    guest_return(4);
}

/* 0x000C0BE0: default constructor of the node class with the vtable at
 * 0x00231B98: one reference. */
#define VTABLE_231B98 0x00231B98u

static void construct_231b98(NodeBase *d)
{
    d->ref_count = 1;
    d->vtable = VTABLE_231B98;
}

void leaves_glue_construct_231b98(void) { construct_231b98(GUEST(NodeBase, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* 0x000D8380: {0, -1, 0, 0, 0, 0}. */
typedef struct { uint32_t field_0x00; int32_t index; uint32_t field_0x08[4]; } InitD8380;

static void init_d8380(InitD8380 *d)
{
    d->index = -1;
    d->field_0x00 = 0;
    memset(d->field_0x08, 0, sizeof d->field_0x08);
}

void leaves_glue_init_d8380(void) { init_d8380(GUEST(InitD8380, g_ecx)); g_eax = 0; guest_return(0); }

/* The object *0x00250B00: flags and a byte setting. */
#define HOLDER_250B00_VA 0x00250B00u

typedef struct { uint8_t unknown_0x00[0x30]; uint32_t flags; uint8_t setting; } Settings250B00;   /* +0x30, +0x34 */
_Static_assert(offsetof(Settings250B00, setting) == 0x34, "Settings250B00 layout");

static Settings250B00 *settings_250b00(void) { return GUEST(Settings250B00, GUEST_U32(HOLDER_250B00_VA)); }

/* Set bit n of its flags to on. Returns the old flags. */
static uint32_t settings_250b00_set_bit(unsigned n, bool on)
{
    Settings250B00 *s = settings_250b00();
    uint32_t old = s->flags;
    s->flags = (old & ~(1u << n)) | ((uint32_t)on << n);
    return old;
}

/* 0x000D9B30: bit 0 := bit 0 of ecx. al = the old bit. */
void leaves_glue_global_250b00_bit0(void)
{
    uint32_t old = settings_250b00_set_bit(0, g_ecx & 1u);
    g_ecx = (g_ecx ^ old) & 1u;          /* residue: the xor trick's registers */
    g_edx = GUEST_U32(HOLDER_250B00_VA);
    g_eax = (g_eax & ~0xFFu) | (old & 1u);
    guest_return(0);
}

int leaves_writes_global_250b00_30(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(HOLDER_250B00_VA) + 0x30u, 4);
}

/* 0x000D9B50: bit 1 := bit 0 of cl. eax = old >> 1, al reduced to its
 * bit 0 (the old bit). */
void leaves_glue_global_250b00_bit1(void)
{
    uint32_t old = settings_250b00_set_bit(1, g_ecx & 1u);
    g_ecx = settings_250b00()->flags;    /* residue */
    g_edx = old;
    g_eax = ((old >> 1) & ~0xFFu) | ((old >> 1) & 1u);
    guest_return(0);
}

/* 0x000D9BD0: exchange the byte setting. Returns the old one. */
static uint8_t global_250b00_byte34(uint8_t v)
{
    Settings250B00 *s = settings_250b00();
    uint8_t old = s->setting;
    s->setting = v;
    return old;
}

void leaves_glue_global_250b00_byte34(void)
{
    g_eax = (g_eax & ~0xFFu) | global_250b00_byte34((uint8_t)g_ecx);
    g_edx = GUEST_U32(HOLDER_250B00_VA); /* residue */
    guest_return(0);
}

int leaves_writes_global_250b00_34(GuestRange *out, int max)
{
    return leaves_add_range(out, max, 0, GUEST_U32(HOLDER_250B00_VA) + 0x34u, 1);
}

/* 0x000DAB00: reset to the class with the vtable at 0x00233A40: zeros and
 * bit 0 of the flags cleared. */
#define VTABLE_233A40 0x00233A40u

typedef struct {
    uint32_t vtable;
    float    field_0x04;         /* +0x04  0.0 */
    uint32_t field_0x08[3];      /* +0x08 .. +0x10 */
    uint32_t flags;              /* +0x14 */
    uint32_t field_0x18;         /* +0x18 */
} Class233A40;
_Static_assert(offsetof(Class233A40, field_0x18) == 0x18, "Class233A40 layout");

static void reset_233a40(Class233A40 *d)
{
    uint32_t flags = d->flags & ~1u;
    d->vtable = VTABLE_233A40;
    d->field_0x04 = 0.0f;
    memset(d->field_0x08, 0, sizeof d->field_0x08);
    d->flags = flags;
    d->field_0x18 = 0;
}

void leaves_glue_reset_233a40(void)
{
    reset_233a40(GUEST(Class233A40, g_ecx));
    g_edx = GUEST(const Class233A40, g_ecx)->flags;   /* residue */
    g_eax = g_ecx;
    g_ecx = 0;
    guest_return(0);
}

/* 0x000F8230: select a value, resetting its companion when it changes. */
#define SELECTED_285D18_VA 0x00285D18u

typedef struct { uint32_t selected, companion; } Selection;

static void select_285d18(uint32_t v)
{
    Selection *s = GUEST(Selection, SELECTED_285D18_VA);
    if (s->selected != v) {
        s->selected = v;
        s->companion = 0;
    }
}

void leaves_glue_select_285d18(void) { select_285d18(g_ecx); guest_return(0); }

int leaves_writes_select_285d18(GuestRange *out, int max) { return leaves_add_range(out, max, 0, SELECTED_285D18_VA, 8); }

/* 0x0010DA70: vertex_size (batch 30) without part 9. */
static uint32_t vertex_size_9(const VertexFormat *f) { return vertex_parts_size(f->flags, 9); }

void leaves_glue_vertex_size_9(void)
{
    const VertexFormat *f = GUEST(VertexFormat, g_ecx);
    g_eax = vertex_size_9(f);
    g_ecx = f->flags;                    /* residue */
    guest_return(0);
}

/* 0x00113EC0: the larger of another object's value a and this one's b by
 * an x87 compare (b when equal or unordered). */
typedef struct { uint32_t unknown_0x00; float value; } Float04;                    /* +0x04 */
typedef struct { uint32_t unknown_0x00[2]; float value; } Float08;                 /* +0x08 */

static double max_4_8(double a, float b, uint16_t *status)
{
    return ((x87_compare_pushed(a, b, a, status) & (X87_C0 | X87_C2)) == X87_C0) ? a : (double)b;
}

void leaves_glue_max_4_8(void)
{
    double a = GUEST(const Float04, guest_arg(0))->value;
    float b = x87_float_copy(GUEST(const Float08, g_ecx)->value);
    uint16_t sw;
    double m;
    *GUEST(float, g_esp + 4u) = b;       /* b goes over the argument slot first */
    m = max_4_8(a, b, &sw);
    g_eax = (g_eax & 0xFFFF0000u) | sw;  /* residue */
    guest_return(4);
    guest_return_st0(m);
}

/* 0x00135E80: step the counter 1..63, wrapping from 63 to 1. Returns the
 * old value. */
typedef struct { uint8_t unknown_0x00[0x28]; uint8_t counter; } Counter28;        /* +0x28 */
_Static_assert(offsetof(Counter28, counter) == 0x28, "Counter28 layout");

static uint8_t counter_28_next(Counter28 *o)
{
    uint8_t old = o->counter, next = (uint8_t)(old + 1u);
    o->counter = next < 0x40u ? next : 1u;
    return old;
}

void leaves_glue_counter_28_next(void)
{
    uint8_t old = counter_28_next(GUEST(Counter28, g_ecx));
    g_edx = (g_edx & ~0xFFu) | (uint8_t)(old + 1u);   /* residue */
    g_eax = old;
    guest_return(0);
}

int leaves_writes_ecx_28_1(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx + 0x28u, 1); }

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

void leaves_glue_construct_238094(void)
{
    uint32_t o = guest_arg(0);
    construct_238094(GUEST(Class238094, g_ecx), o);
    g_edx = GUEST(const Owner210, o)->setting[2];     /* residue */
    g_eax = g_ecx;
    g_ecx = o;
    guest_return(4);
}

int leaves_writes_ecx_29(GuestRange *out, int max) { return leaves_add_range(out, max, 0, g_ecx, 0x29); }

