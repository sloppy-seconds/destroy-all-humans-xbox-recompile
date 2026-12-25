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
#include "types/global_objects.h"
#include "types/classes.h"

/* ------------------------------------------------------------ batch 1 */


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

/* 0x00043610: true when the value at +0x58 is <= the constant at 0x00225C20
 * (an x87 compare: false for NaN), or the object at +0x18 exists and its
 * id is 0xE4A4EAC2. */
#define ID_E4A4EAC2  0xE4A4EAC2u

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
    int n = add_write_range(out, max, 0, GUEST_U32(g_ecx + 0xC8u) + idx * 4u, 16);
    return add_write_range(out, max, n, g_ecx + 0xC4u, 4);
}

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
    return add_write_range(out, max, 0, GUEST_U32(g_ecx + 0x10u) + 0x2Cu, 0x24);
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
    return add_write_range(out, max, 0, GUEST_U32(g_ecx + 0x28u) + 0x48u, 8);
}

/* ------------------------------------------------------------ batch 2 */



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

int leaves_writes_ecx_8_20(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 8u, 0x20); }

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

int leaves_writes_ecx_10_16(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x10u, 16); }

/* ------------------------------------------------------------ batch 3 */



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

int leaves_writes_arg0_16(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 16); }

/* ------------------------------------------------------------ batch 4 */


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

/* Tagged points: a point (16 bytes) taken from an object at a 16-bit byte
 * offset, with its w replaced by offset | 0x3F000000 -- a float in
 * [0.5, 0.5039) whose low bits carry the offset. */
#define W_TAG 0x3F000000u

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
    return add_write_range(out, max, 0, guest_arg(2), (uint32_t)count * 16u);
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

int leaves_writes_ecx_20(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 20); }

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

/* ------------------------------------------------------------ batch 5 */

/* Copy n dwords between guest addresses (word by word, in order). */
static void copy_dwords(uint32_t dst, uint32_t src, uint32_t n)
{
    uint32_t *d = GUEST(uint32_t, dst);
    const uint32_t *s = GUEST(const uint32_t, src);
    for (uint32_t i = 0; i < n; i++)
        d[i] = s[i];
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

int leaves_writes_ecx_50_16(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x50u, 16); }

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

int leaves_writes_ecx_12b(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 12); }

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

/* ------------------------------------------------------------ batch 6 */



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

int leaves_writes_arg0_12(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 12); }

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

int leaves_writes_arg2_80(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(2), 0x80); }

/* ------------------------------------------------------------ batch 7 */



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
    int n = add_write_range(out, max, 0, g_ecx + 0x50u, 16);
    return add_write_range(out, max, n, g_ecx + 0xB0u, 12);
}

/* 0x0012B840: bit 1 of the byte at +0xB3, in al only. */
typedef struct { uint8_t unknown_0x00[0xB3]; uint8_t flags; } FlagsB3;             /* +0xB3 */
_Static_assert(offsetof(FlagsB3, flags) == 0xB3, "FlagsB3 layout");

static uint32_t flag_b3_bit1(const FlagsB3 *o) { return (o->flags >> 1) & 1u; }

void leaves_glue_flag_b3_bit1(void) { g_eax = (g_eax & ~0xFFu) | flag_b3_bit1(GUEST(FlagsB3, g_ecx)); guest_return(0); }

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
    int n = add_write_range(out, max, 0, obj + 0x2Cu, 4);
    if (GUEST_U32(r + 4u) && (*GUEST(uint8_t, r + 8u) & 0x40u)) {
        uint32_t c = GUEST_U32(obj + 0x1Cu);
        n = add_write_range(out, max, n, c + 0x14u, 12);
        n = add_write_range(out, max, n, c + 0x30u, 12);
    }
    return n;
}

/* ------------------------------------------------------------ batch 8 */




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

int leaves_writes_ecx_44_13(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x44u, 13); }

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

/* ------------------------------------------------------------ batch 9 */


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
    guest_return(4);
}

int leaves_writes_ecx_3c(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x3C); }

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

int leaves_writes_ecx_100_16(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x100u, 16); }

/* 0x0012D8A0: is +0x08 > 0 (signed)? al only, over +0x08's other bytes. */
typedef struct { uint32_t unknown_0x00[2]; int32_t value; } Value8;                 /* +0x08 */

static bool field_8_positive(const Value8 *o) { return o->value > 0; }

void leaves_glue_field_8_positive(void)
{
    const Value8 *o = GUEST(Value8, g_ecx);
    g_eax = ((uint32_t)o->value & ~0xFFu) | field_8_positive(o);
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
    guest_return(8);
}

int leaves_writes_command_push6(GuestRange *out, int max)
{
    uint32_t idx = GUEST_U32(g_ecx + 0xC4u);
    int n = add_write_range(out, max, 0, GUEST_U32(g_ecx + 0xC8u) + idx * 4u, 24);
    n = add_write_range(out, max, n, g_ecx + 0xC4u, 4);
    return add_write_range(out, max, n, g_ecx + 0xE4u, 4);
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
    int n = add_write_range(out, max, 0, g_ecx + 0x50u, 16);
    return add_write_range(out, max, n, g_ecx + 0xBCu, 4);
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
        g_eax = (out & ~0xFFu) | 1u;
    } else {
        g_eax = 0;
    }
    guest_return(4);
}

/* 0x00037C60: value += the argument (x87, rounded). */
typedef struct { uint32_t unknown_0x00; float value; } Float4;                    /* +0x04 */

static void add_float_4(Float4 *o, double v) { o->value = (float)x87_add(v, o->value); }

void leaves_glue_add_float_4(void) { add_float_4(GUEST(Float4, g_ecx), *GUEST(float, g_esp + 4u)); guest_return(4); }

int leaves_writes_ecx_4_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 4u, 4); }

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
    k = add_write_range(out, max, 0, GUEST_U32(g_ecx) + 0x2Cu, 4);
    k = add_write_range(out, max, k, g_ecx + 0x4Cu, 0x19);          /* +0x4C .. +0x64 */
    for (int32_t i = 0; i < n; i++)
        k = add_write_range(out, max, k, GUEST_U32(GUEST_U32(g_ecx + 0x20u) + 4u * (uint32_t)i) + 0x2Cu, 4);
    return k;
}

/* 0x000D3CC0: clear a pending flag: when it is set, clear it, and tell the
 * target (if any): its state loses bit 8 and gains bit 2. Returns whether
 * the flag was set. */
enum { PENDING_FLAG = 0x02, TARGET_STATE_CLEAR = 0x0100, TARGET_STATE_SET = 0x0004 };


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
    int n = add_write_range(out, max, 0, g_ecx + 0x80u, 1);
    if (GUEST_U32(g_ecx + 4u))
        n = add_write_range(out, max, n, GUEST_U32(g_ecx + 4u) + 0x46u, 2);
    return n;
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
    return add_write_range(out, max, 0, GUEST_U32(g_ecx + 0x260u) + 0x0Cu, 8);
}

/* ------------------------------------------------------------ batch 12 */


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

/* 0x00012060: the address of the object embedded at +0xBC, or 0 for null. */
#define EMBEDDED_BC_OFFSET 0xBCu

static uint32_t addr_bc_or_null(uint32_t obj) { return obj ? obj + EMBEDDED_BC_OFFSET : 0u; }

void leaves_glue_addr_bc_or_null(void) { g_eax = addr_bc_or_null(g_ecx); guest_return(0); }

/* 0x0001A840: the id of the object at +0x20, or 0 when there is none. */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t object; } Object20;          /* +0x20: IdObject *, may be 0 */
_Static_assert(offsetof(Object20, object) == 0x20, "Object20 layout");

static uint32_t field_20_first(const Object20 *o) { return o->object ? GUEST(const IdObject, o->object)->id : 0u; }

void leaves_glue_field_20_first(void) { g_eax = field_20_first(GUEST(Object20, g_ecx)); guest_return(0); }

/* ------------------------------------------------------------ batch 13 */


/* 0x000D2A00: is +0x08 nonzero? */
static bool nonzero_08(const Value8 *o) { return o->value != 0; }

void leaves_glue_nonzero_08(void)
{
    const Value8 *o = GUEST(Value8, g_ecx);
    g_eax = nonzero_08(o);
    g_edx = (uint32_t)o->value;          /* residue */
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
    guest_return(4);
}

int leaves_writes_ecx_8_8(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 8u, 8); }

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

int leaves_writes_arg1_16b(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(1), 16); }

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
    return add_write_range(out, max, 0, guest_arg(2), (uint32_t)c * 16u);
}

void leaves_glue_zero16(void)
{
    uint32_t p = guest_arg(0);
    zero16(GUEST(Vec4Bits, p));
    g_eax = p;
    guest_return(4);
}

int leaves_writes_arg0_16b(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 16); }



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
        g_ecx = a->stamp;
        break;
    case NODE_ACTIVE:
        g_eax = 0;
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
    n = add_write_range(out, max, 0, node + 0x12u, 10);         /* +0x12 .. +0x1B */
    if (k == 0) {
        uint32_t e = GUEST_U32(g_ecx + 0x64u) + node;
        if (e)
            n = add_write_range(out, max, n, e, 12);
        n = add_write_range(out, max, n, g_ecx + 0x5Cu, 0x10);  /* +0x5C .. +0x6B */
        n = add_write_range(out, max, n, GUEST_U32(g_ecx + 0x5Cu), 4);
    }
    return n;
}

/* ------------------------------------------------------------ batch 15 */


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

int leaves_writes_ecx_4c_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x4Cu, 4); }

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
        n = add_write_range(out, max, n, GUEST_U32(g_ecx + 0x1B0u) + 0x44u, (uint32_t)(a - 1) * 0x50u + 1u);
    if (b > 0 && n >= 0)
        n = add_write_range(out, max, n, GUEST_U32(g_ecx + 0x2100u) + 0x10u, (uint32_t)(b - 1) * 0x20u + 4u);
    return n;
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

int leaves_writes_ecx_14_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x14u, 4); }

/* ------------------------------------------------------------ batch 16 */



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

int leaves_writes_ecx_16b(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 16); }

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

/* 0x00066850 (slot +0x38 of the drawable classes 0x0022AF08 and 0x00230340): the address of
 * the drawable's position. One attached to an object asks the object's placement part
 * (+0x18, its first method); a free one has its own at +0x10. */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    float    position[3];        /* +0x10 */
    uint8_t  unknown_0x1C[0x24];
    uint32_t object;             /* +0x40  PlacementOwner *, may be 0 */
} FreeOrAttachedDrawable;
_Static_assert(offsetof(FreeOrAttachedDrawable, object) == 0x40, "FreeOrAttachedDrawable layout");
typedef struct { uint32_t position; } PlacementVtable;                 /* +0x00 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t placement; } PlacementOwner;   /* +0x18 */
_Static_assert(offsetof(PlacementOwner, placement) == 0x18, "PlacementOwner layout");

static uint32_t drawable_position(uint32_t drawable_va)
{
    const uint32_t object = GUEST(const FreeOrAttachedDrawable, drawable_va)->object;
    if (!object)
        return drawable_va + (uint32_t)offsetof(FreeOrAttachedDrawable, position);
    const uint32_t vtable = GUEST(const PlacementOwner, object)->placement;
    return guest_thiscall(GUEST(const PlacementVtable, vtable)->position,
                          object + (uint32_t)offsetof(PlacementOwner, placement), 0, NULL);
}

/* The original jumps to the object's method; that one only returns an address, so a call
 * with one more word on the stack is the same. */
void leaves_glue_drawable_position(void) { g_eax = drawable_position(g_ecx); guest_return(0); }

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

int leaves_writes_owner_2c(GuestRange *out, int max) { return add_write_range(out, max, 0, GUEST_U32(g_ecx) + 0x2Cu, 4); }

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
    int n = add_write_range(out, max, 0, g_ecx + 4u, 1);
    return add_write_range(out, max, n, g_ecx + 0x58u, 4);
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

int leaves_writes_ecx_40_16(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x40u, 16); }

/* ------------------------------------------------------------ batch 18 */


/* ------------------------------------------------------------ batch 19 */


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

/* ------------------------------------------------------------ batch 20 */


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

int leaves_writes_arg0_32(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 32); }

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

int leaves_writes_ecx_c_16(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x0Cu, 16); }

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
    int n = add_write_range(out, max, 0, g_ecx + 0x2Cu, 4);
    return add_write_range(out, max, n, g_ecx + 0xECu, 4);
}

/* ------------------------------------------------------------ batch 21 */





/* ------------------------------------------------------------ batch 22 */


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
    int n = add_write_range(out, max, 0, g_ecx + 0xC0u, 4);
    n = add_write_range(out, max, n, g_ecx + 0x0Cu, 4);
    n = add_write_range(out, max, n, g_ecx + 0x20u, 16);
    return add_write_range(out, max, n, g_ecx + 0x60u, 32);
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

/* ------------------------------------------------------------ batch 23 */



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
    guest_return(4);
}

int leaves_writes_set_vec_4b120(GuestRange *out, int max)
{
    uint32_t s = g_ecx;
    if (GUEST_U32(GUEST_U32(s + 0x0Cu) + 4u))
        return add_write_range(out, max, 0, GUEST_U32(s + 0x10u) + 0x38u, 0x18);
    return add_write_range(out, max, 0, GUEST_U32(s + 0x3Cu) + 0x40u, 16);
}

/* ------------------------------------------------------------ batch 24 */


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
    int n = add_write_range(out, max, 0, g_ecx + 0x4A30u, 4);
    return add_write_range(out, max, n, g_ecx + 0x1Cu, 8);
}

/* ------------------------------------------------------------ batch 25 */




/* ------------------------------------------------------------ batch 26 */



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
    n = add_write_range(out, max, 0, guest_arg(0), 4);
    n = add_write_range(out, max, n, guest_arg(1), 4);
    return add_write_range(out, max, n, g_ecx + 4u, 8);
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
    n = add_write_range(out, max, 0, p + 4u, 4);
    for (uint32_t e = GUEST_U32(head); e != head; e = GUEST_U32(e)) {
        uint32_t q = GUEST_U32(e + 8u);
        if (GUEST_U32(q + 4u) == key && GUEST_U32(q) == 0) {
            n = add_write_range(out, max, n, q, 4);
            if (n < 0)
                return -1;
        }
    }
    return n;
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
    g_eax = obj;
    guest_return(4);
}

int leaves_writes_arg0_dc_4(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0) + 0xDCu, 4); }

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

int leaves_writes_ecx_2c_12(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x2Cu, 12); }

/* ------------------------------------------------------------ batch 27 */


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

int leaves_writes_ecx_24(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x24); }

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
    return add_write_range(out, max, 0, GUEST_U32(m + 0x1Cu) + 0x2Cu, 4);
}

/* ------------------------------------------------------------ batch 28 */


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
    uint32_t n = guest_arg(0);
    bool on = *GUEST(uint8_t, g_esp + 8u) != 0;
    g_eax = g_ecx;
    set_bit_d0(o, n, on);
    guest_return(8);
}

int leaves_writes_ecx_d0_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0xD0u, 4); }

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
    if (o->link)
        g_eax = GUEST(const MirrorLink, o->link)->target;
    guest_return(4);
}

int leaves_writes_set_5c_mirror(GuestRange *out, int max)
{
    uint32_t p = GUEST_U32(g_ecx + 0x24u);
    int n = add_write_range(out, max, 0, g_ecx + 0x5Cu, 4);
    if (p)
        n = add_write_range(out, max, n, GUEST_U32(p + 0x0Cu) + 0x0Cu, 4);
    return n;
}

/* ------------------------------------------------------------ batch 29 */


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

int leaves_writes_arg0_30_90(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0) + 0x30u, 0x90); }

/* ------------------------------------------------------------ batch 30 */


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

int leaves_writes_ecx_34_16(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x34u, 16); }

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
    int n = add_write_range(out, max, 0, g_ecx + 0x244u, 4);
    return add_write_range(out, max, n, guest_arg(0) + 0x60u, 8);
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
        sum = x87_add(sum, r[i].value);
    return sum;
}

void leaves_glue_sum_records_a8(void)
{
    double sum = sum_records_a8(GUEST(RecordsA8, g_ecx));
    guest_return(0);
    guest_return_st0(sum);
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

int leaves_writes_ecx_2c_11(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x2Cu, 11); }

/* 0x001046D0: the object's value at +0xA0, or 0 without an object. */
typedef struct { uint8_t unknown_0x00[0xA0]; uint32_t value; } ValueA0;           /* +0xA0 */
_Static_assert(offsetof(ValueA0, value) == 0xA0, "ValueA0 layout");

static uint32_t field_0_a0(const uint32_t *object) { return *object ? GUEST(const ValueA0, *object)->value : 0u; }

void leaves_glue_field_0_a0(void) { g_eax = field_0_a0(GUEST(const uint32_t, g_ecx)); guest_return(0); }

/* ------------------------------------------------------------ batch 32 */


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

int leaves_writes_ecx_18_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x18u, 4); }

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
    g_eax = set ? mask : o->flags;
    guest_return(8);
}

int leaves_writes_ecx_10_4b(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x10u, 4); }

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

int leaves_writes_ecx_34_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x34u, 4); }

/* 0x00097BF0: set the flag clear_34_37 clears at +0x37. Slot +0x58 of the abilities' vtables; its callers
 * (0x0009EF32, 0x0009F107, 0x0009F12C, 0x0009F164) read no result. */
static void set_flag_37(Flags34 *o, uint8_t value) { o->flag_0x37 = value; }

/* thiscall (a byte); ret 4 */
void leaves_glue_set_flag_37(void)
{
    set_flag_37(GUEST(Flags34, g_ecx), (uint8_t)guest_arg(0));
    guest_return(4);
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

/* ------------------------------------------------------------ batch 34 */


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
            n = add_write_range(out, max, n, o + 0x0Cu, 4);
            if (n < 0)
                return -1;
        }
    }
    return n;
}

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
    g_eax = guest_arg(0);
    set_both(GUEST(Pairs14, g_ecx)->pair_14, g_eax);
    guest_return(4);
}

void leaves_glue_set_1c_20(void)
{
    g_eax = g_edx = guest_arg(0);        /* residue */
    set_both(GUEST(Pairs14, g_ecx)->pair_1c, g_eax);
    guest_return(4);
}

int leaves_writes_ecx_1c_8(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x1Cu, 8); }
int leaves_writes_ecx_14_8(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x14u, 8); }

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
    g_eax = v;
    guest_return(4);
}

int leaves_writes_broadcast_to_children(GuestRange *out, int max)
{
    uint32_t s = g_ecx, e = GUEST_U32(s + 0x5Cu), end = e + GUEST_U32(s + 0x54u) * 4u;
    int n = add_write_range(out, max, 0, s + 0x60u, 8);
    for (; e != end; e += 4u) {
        n = add_write_range(out, max, n, GUEST_U32(e) + 4u, 8);
        if (n < 0)
            return -1;
    }
    return n;
}

/* 0x001320B0: send self's float triple plus a zero as a vec4 to the object
 * behind the global at 0x00286884 (set_vec4_e0). The original stages the four
 * floats in its aligned frame, and the call goes below it. thiscall; ret 0; eax = the scratch address. */
#define SET_VEC4_1320B0_VA 0x000BB6E0u
#define VEC4_TARGET_GLOBAL 0x00286884u

static uint32_t vec4_send_zero(uint32_t self, uint32_t scratch)
{
    const float *v = GUEST(const float, self);
    float *s = GUEST(float, scratch);
    const uint32_t args[1] = { scratch };
    s[0] = v[0];
    s[1] = v[1];
    s[2] = v[2];
    s[3] = 0.0f;
    return guest_call(SET_VEC4_1320B0_VA,
                      *GUEST(const uint32_t, *GUEST(const uint32_t, VEC4_TARGET_GLOBAL)),
                      0, 1, args);
}

void leaves_glue_vec4_send_zero(void)
{
    const uint32_t entry = g_esp;
    g_esp = ((entry - 4u) & ~0xFu) - 0x10u;
    g_eax = vec4_send_zero(g_ecx, g_esp);
    g_esp = entry;
    guest_return(0);
}

int leaves_writes_vec4_send_zero(GuestRange *out, int max)
{
    const uint32_t obj = *GUEST(const uint32_t, *GUEST(const uint32_t, VEC4_TARGET_GLOBAL));
    return add_write_range(out, max, 0, obj + 0xE0u, 16u);
}
