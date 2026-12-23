/*
 * The view: visibility tests against the camera's frustum. First found under
 * the zap gun's arc (each piece of the arc is tested before it is drawn).
 */
#include "readable.h"

#include <stdbool.h>
#include <string.h>

typedef struct { float x, y, z, radius; } Sphere;

/* The view's frustum, as far as the sphere test reads it: near and far
 * distances along view z, and four side planes stored by axis (the x
 * coefficients of all four, then the y ones, then the z ones). */
typedef struct {
    uint8_t unknown_0x000[0x108];
    float   near_z;              /* +0x108 */
    float   far_z;               /* +0x10C */
    uint8_t unknown_0x110[0x7C];
    float   planes_x[4];         /* +0x18C */
    float   planes_y[4];         /* +0x19C */
    float   planes_z[4];         /* +0x1AC */
} ViewFrustum;
_Static_assert(offsetof(ViewFrustum, near_z) == 0x108, "ViewFrustum.near_z");
_Static_assert(offsetof(ViewFrustum, planes_x) == 0x18C, "ViewFrustum.planes_x");
_Static_assert(offsetof(ViewFrustum, planes_z) == 0x1AC, "ViewFrustum.planes_z");

enum {
    SPHERE_CROSSES_NEAR = 1,     /* reaches past the near distance */
    SPHERE_PARTLY_OUT   = 2,     /* crosses a side plane or the far distance */
};

#define SCALAR_SQRT_VA        0x000D4160u
#define VEC3_TRANSFORM_POINT_VA 0x000D68C0u
#define VEC4_SCALE_VA         0x000D4A50u
#define VEC4_ADD_SCALED_VA    0x000D4B60u

/* 0x000DFED0: put a sphere into view space and test it. The radius is
 * scaled by the length of the matrix's first row. Returns 0 when the sphere
 * is wholly outside (past near or far, or behind a side plane); otherwise 1,
 * with `flags` saying how it straddles. `out` gets the view-space sphere.
 * The original leaves far - z and near - z in its first two argument slots;
 * `frame` is its esp after the prologue (where its calls go out from). */
static int frustum_sphere_test(const ViewFrustum *v, uint32_t v_va, uint32_t sphere_va,
                               uint32_t matrix_va, Sphere *out, uint32_t *flags, uint32_t entry)
{
    uint32_t frame = entry - 0x2Cu;
    uint32_t local = entry - 0x10u, planes = entry - 0x20u;
    const float *row0 = GUEST(const float, matrix_va);

    /* scale = |row 0|, squared in SSE */
    float sq = (row0[0] * row0[0] + row0[1] * row0[1]) + row0[2] * row0[2];
    uint32_t bits;
    memcpy(&bits, &sq, 4);
    g_esp = frame;
    guest_call(SCALAR_SQRT_VA, g_ecx, g_edx, 1, &bits);
    float radius = (float)x87_mul(guest_pop_st0(), *GUEST(const float, sphere_va + 12u));
    *GUEST(float, entry - 4u) = radius;
    g_esp = frame;
    guest_call(VEC3_TRANSFORM_POINT_VA, local, sphere_va, 1, &matrix_va);

    const Sphere *s = GUEST(const Sphere, local);        /* x, y, z, then the radius just stored */
    *out = *s;
    g_eax = GUEST_U32(entry - 4u);       /* the original loads the radius through eax */
    *flags = 0;
    float to_near = v->near_z - out->z, to_far = v->far_z - out->z;
    *GUEST(float, entry + 8u) = to_near;
    *GUEST(float, entry + 4u) = to_far;
    if (to_near > out->radius)
        return 0;
    if (0.0f - out->radius > to_far)
        return 0;

    /* the signed distance to each side plane, all four at once */
    uint32_t xyz[3];
    memcpy(xyz, out, 12);
    g_esp = frame;
    guest_call(VEC4_SCALE_VA, planes, v_va + (uint32_t)offsetof(ViewFrustum, planes_x), 1, &xyz[0]);
    g_esp = frame;
    guest_call(VEC4_ADD_SCALED_VA, planes, v_va + (uint32_t)offsetof(ViewFrustum, planes_y), 1, &xyz[1]);
    g_esp = frame;
    guest_call(VEC4_ADD_SCALED_VA, planes, v_va + (uint32_t)offsetof(ViewFrustum, planes_z), 1, &xyz[2]);
    const float *d = GUEST(const float, planes);

    float neg_r = 0.0f - out->radius;
    for (int i = 0; i < 4; i++)
        if (neg_r > d[i])
            return 0;
    for (int i = 0; i < 4; i++)
        if (out->radius > d[i]) {
            *flags |= SPHERE_PARTLY_OUT;
            break;
        }
    if (to_near > 0.0f - out->radius)
        *flags |= SPHERE_CROSSES_NEAR;
    if (to_far > 0.0f - out->radius)
        *flags |= SPHERE_PARTLY_OUT;
    return 1;
}

void view_glue_frustum_sphere_test(void)
{
    uint32_t entry = g_esp;
    uint32_t sphere = guest_arg(0), matrix = guest_arg(1), out = guest_arg(2), flags = guest_arg(3);
    int r = frustum_sphere_test(GUEST(const ViewFrustum, g_ecx), g_ecx, sphere, matrix,
                                GUEST(Sphere, out), GUEST(uint32_t, flags), entry);
    g_esp = entry;
    g_eax = (g_eax & 0xFFFFFF00u) | (uint32_t)r;
    guest_return(16);
}

int view_writes_frustum_sphere_test(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(2), sizeof(Sphere));
    return add_write_range(out, max, n, guest_arg(3), 4);
}

/* 0x001A7480: append one 0x18-byte record, kind 0x11801, to a draw list.
 * The record holds the list's previous head, two values taken from a pair
 * (`pair`), and two caller values. The list's head is pointed at the new
 * record's start slot and its write position moves past the record. Returns
 * the new write position (eax). No bounds check (kept): the caller sized the
 * list. What the record is for is not yet known -- name its fields when it is. */
#define DRAW_RECORD_11801 0x11801u

typedef struct {
    uint32_t kind;               /* +0x00 */
    uint32_t previous_head;      /* +0x04  the list's head before this record */
    uint32_t arg_a;              /* +0x08 */
    uint32_t pair_first;         /* +0x0C */
    uint32_t pair_second;        /* +0x10 */
    uint32_t arg_b;              /* +0x14 */
} DrawRecord11801;
_Static_assert(sizeof(DrawRecord11801) == 0x18, "DrawRecord11801 layout");

typedef struct {
    uint32_t head;               /* +0x00 */
    uint32_t write_position;     /* +0x04  where the next record goes */
} DrawList;

static uint32_t draw_list_append_11801(DrawList *list, const uint32_t pair[2], uint32_t arg_a, uint32_t arg_b)
{
    uint32_t head = list->head;
    uint32_t first = pair[0], second = pair[1];
    DrawRecord11801 *rec = GUEST(DrawRecord11801, list->write_position);

    rec->pair_first = first;
    rec->arg_a = arg_a;
    rec->pair_second = second;
    rec->arg_b = arg_b;
    rec->kind = DRAW_RECORD_11801;
    rec->previous_head = head;
    list->write_position += (uint32_t)sizeof(DrawRecord11801);
    return list->write_position;
}

void view_glue_draw_list_append_11801(void)
{
    /* arguments: pair, list, arg_a, arg_b (cdecl) */
    g_eax = draw_list_append_11801(GUEST(DrawList, guest_arg(1)), GUEST(const uint32_t, guest_arg(0)),
                                   guest_arg(2), guest_arg(3));
    guest_return(0);
}

int view_writes_draw_list_append_11801(GuestRange *out, int max)
{
    uint32_t list = guest_arg(1);
    int n = add_write_range(out, max, 0, list, (uint32_t)sizeof(DrawList));
    return add_write_range(out, max, n, GUEST_U32(list + 4u), (uint32_t)sizeof(DrawRecord11801));
}

/* 0x000E1660: project a world point onto the screen. The point goes through the
 * view's matrix; when it is in front of the near distance the answer is true and
 * the screen position is
 *   ndc_x = (-1 / scale_x) * x / z        ndc_y = y / z * (-1 / scale_y)
 *   screen_x = (width / 2) * (ndc_x + 1)  screen_y = (ndc_y + 1) * (height / 2)
 * (SSE single precision, widths halved as signed integers); otherwise the screen
 * position is (0, 0) and the answer false. */
#define NEG_ONE_VA 0x002262E8u

typedef struct {
    uint8_t  unknown_0x00[0x50];
    float    world_to_view[16];  /* +0x50 */
    uint8_t  unknown_0x90[0x100 - 0x90];
    float    scale_x;            /* +0x100 */
    float    scale_y;            /* +0x104 */
    float    near_z;             /* +0x108 */
    uint8_t  unknown_0x10C[0x228 - 0x10C];
    int32_t  viewport_width;     /* +0x228 */
    int32_t  viewport_height;    /* +0x22C */
} ProjectingView;
_Static_assert(offsetof(ProjectingView, world_to_view) == 0x50, "ProjectingView layout");
_Static_assert(offsetof(ProjectingView, scale_x) == 0x100, "ProjectingView layout");
_Static_assert(offsetof(ProjectingView, near_z) == 0x108, "ProjectingView layout");
_Static_assert(offsetof(ProjectingView, viewport_width) == 0x228, "ProjectingView layout");

static bool view_project_point(const ProjectingView *v, uint32_t v_va, uint32_t point_va,
                               float screen[2], uint32_t local)
{
    uint32_t matrix_va = v_va + (uint32_t)offsetof(ProjectingView, world_to_view);
    const float *p = GUEST(const float, local);
    float neg_one = *GUEST(const float, NEG_ONE_VA);
    float inv_z, ndc_x, ndc_y;

    guest_call(VEC3_TRANSFORM_POINT_VA, local, point_va, 1, &matrix_va);
    if (!(p[2] > v->near_z)) {
        screen[0] = 0.0f;
        screen[1] = 0.0f;
        return false;
    }
    inv_z = 1.0f / p[2];
    ndc_x = ((neg_one / v->scale_x) * p[0]) * inv_z;
    ndc_y = (p[1] * inv_z) * (neg_one / v->scale_y);
    screen[0] = (float)(v->viewport_width >> 1) * (ndc_x + 1.0f);
    screen[1] = (ndc_y + 1.0f) * (float)(v->viewport_height >> 1);
    return true;
}

void view_glue_project_point(void)
{
    uint32_t entry = g_esp, out = guest_arg(0), point = guest_arg(1);
    /* the view-space copy of the point is a local of the original, below its pushes */
    g_esp = entry - 0x10u;
    bool in_front = view_project_point(GUEST(const ProjectingView, g_ecx), g_ecx, point,
                                       GUEST(float, out), entry - 0xCu);
    g_esp = entry;
    g_eax = (out & ~0xFFu) | (in_front ? 1u : 0u);
    guest_return(8);
}

int view_writes_project_point(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 2 * sizeof(float));
}

/* 0x001A7800: build the two-body direction record of a pair of bodies for a
 * direction L (the frame's third row). Into `out` (two four-lane rows):
 *   first  = L turned by body 1's axes, or L itself when body 1's flag is set
 *   second = -L turned by body 2's axes, or -L itself when body 2's flag is set
 *   (turned: (axis0 L.x + axis1 L.y) + axis2 L.z, lane by lane, SSE)
 * then the weight of the pair in lane 3 of each row (x87, rounded each step):
 *   first.w  = 1 / (sum(first^2 body1.s + second^2 body2.s) + epsilon)
 *   second.w = -((((f1.z f0.z) + (f1.y f0.y)) + f1.x f0.x) * pair weight)
 * with f0, f1 the frame's first two rows. The draw list gets the one-dword
 * record 0x4040C and its head moves to the end of `out`. Returns out. */
#define ONE_VA            0x00225C28u
#define PAIR_EPSILON_VA   0x00240448u
#define SIGN_MASK_VA      0x00230E30u
#define DRAW_RECORD_4040C 0x0004040Cu

typedef struct { float v[4]; } VecLanes;
typedef struct { VecLanes row[3]; } FrameRows;            /* row 2 is the direction */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint8_t  keep_direction;     /* +0x0C */
    uint8_t  unknown_0x0D[0x30 - 0x0D];
    VecLanes inverse_mass;       /* +0x30 */
    uint8_t  unknown_0x40[0x50 - 0x40];
    VecLanes axis[3];            /* +0x50 */
} PairBody;
_Static_assert(offsetof(PairBody, keep_direction) == 0x0C, "PairBody layout");
_Static_assert(offsetof(PairBody, inverse_mass) == 0x30, "PairBody layout");
_Static_assert(offsetof(PairBody, axis) == 0x50, "PairBody layout");
typedef struct { uint32_t body[2]; uint32_t unknown_0x08; float weight; } PairBodies;
_Static_assert(offsetof(PairBodies, weight) == 0x0C, "PairBodies layout");
typedef struct { VecLanes row[2]; } PairRecord;

static VecLanes lanes_negate(VecLanes a)
{
    const uint32_t *mask = GUEST(const uint32_t, SIGN_MASK_VA);
    uint32_t bits[4];
    for (int i = 0; i < 4; i++) {
        memcpy(&bits[i], &a.v[i], sizeof bits[i]);
        bits[i] ^= mask[i];
    }
    memcpy(&a, bits, sizeof a);
    return a;
}

static VecLanes lanes_turn(const PairBody *b, VecLanes d)
{
    VecLanes r;
    for (int i = 0; i < 4; i++)
        r.v[i] = (b->axis[0].v[i] * d.v[0] + b->axis[1].v[i] * d.v[1]) + b->axis[2].v[i] * d.v[2];
    return r;
}

static uint32_t pair_record_build(const FrameRows *f, const PairBodies *pb, DrawList *list, uint32_t out_va)
{
    const PairBody *b0 = GUEST(const PairBody, pb->body[0]), *b1 = GUEST(const PairBody, pb->body[1]);
    PairRecord *out = GUEST(PairRecord, out_va);
    VecLanes dir = f->row[2], sum;
    float s, w;

    out->row[0] = b0->keep_direction ? dir : lanes_turn(b0, dir);
    out->row[1] = b1->keep_direction ? lanes_negate(dir) : lanes_turn(b1, lanes_negate(dir));
    for (int i = 0; i < 4; i++)
        sum.v[i] = out->row[0].v[i] * out->row[0].v[i] * b0->inverse_mass.v[i]
                 + out->row[1].v[i] * out->row[1].v[i] * b1->inverse_mass.v[i];
    s = sum.v[2] + (sum.v[1] + sum.v[0]);
    out->row[0].v[3] = (float)x87_div(*GUEST(const float, ONE_VA), x87_add(s, *GUEST(const float, PAIR_EPSILON_VA)));
    w = (float)x87_add(x87_add(x87_mul(f->row[1].v[2], f->row[0].v[2]), x87_mul(f->row[1].v[1], f->row[0].v[1])),
                       x87_mul(f->row[1].v[0], f->row[0].v[0]));
    out->row[1].v[3] = (float)-x87_mul(w, pb->weight);
    *GUEST(uint32_t, list->write_position) = DRAW_RECORD_4040C;
    list->head = out_va + (uint32_t)sizeof(PairRecord);
    list->write_position += sizeof(uint32_t);
    return out_va;
}

void view_glue_pair_record_build(void)
{
    uint32_t list = guest_arg(2);
    g_eax = pair_record_build(GUEST(const FrameRows, guest_arg(0)), GUEST(const PairBodies, guest_arg(1)),
                              GUEST(DrawList, list), GUEST_U32(list));
    guest_return(0);
}

int view_writes_pair_record_build(GuestRange *out, int max)
{
    uint32_t list = guest_arg(2);
    int n = add_write_range(out, max, 0, list, sizeof(DrawList));
    n = add_write_range(out, max, n, GUEST_U32(list), sizeof(PairRecord));
    return add_write_range(out, max, n, GUEST_U32(list + (uint32_t)offsetof(DrawList, write_position)), sizeof(uint32_t));
}

/* ------------------------------------------------- a vector mixed by mode */

/* The source of the mix (ecx): two mode words (1 selects a case), a vector for
 * case A, a base vector for case B, and the fallback vector for the rest. */
typedef struct {
    uint32_t mode_a;             /* +0x00 */
    uint32_t mode_b;             /* +0x04 */
    uint8_t  unknown_0x08[0x18];
    VecLanes case_a;             /* +0x20 */
    uint8_t  unknown_0x30[0xA0 - 0x30];
    VecLanes base;               /* +0xA0 */
    uint8_t  unknown_0xB0[0x130 - 0xB0];
    VecLanes fallback;           /* +0x130 */
} MixSource;
_Static_assert(offsetof(MixSource, case_a) == 0x20, "MixSource layout");
_Static_assert(offsetof(MixSource, base) == 0xA0, "MixSource layout");
_Static_assert(offsetof(MixSource, fallback) == 0x130, "MixSource layout");

/* What the mix writes: the negated input, the mixed vector, the input's lane 3
 * (the weight), and a float that says which case was taken. */
typedef struct {
    VecLanes negated;            /* +0x00 */
    VecLanes result;             /* +0x10 */
    float    weight;             /* +0x20 */
    float    unknown_0x24;       /* +0x24: 1.0 (case A), 0.0 (case B), 0.5 (other) */
} MixResult;
_Static_assert(sizeof(MixResult) == 0x28, "MixResult layout");

/* 0x0016B350: the mix: out.negated = -v and
 * out.weight = v's lane 3; then case A (mode_a == 1) gives the source's case_a;
 * case B (mode_b == 1) gives base + w * (-v), lane by lane, w = v's lane 3; the
 * other case gives the fallback. Reads and writes in the original's order. */
static void mode_mix_vector(MixResult *out, const MixSource *s, const VecLanes *v)
{
    VecLanes neg;
    out->weight = v->v[3];
    neg = lanes_negate(*v);
    out->negated = neg;
    if (s->mode_a == 1) {
        out->result = s->case_a;
        out->unknown_0x24 = 1.0f;
    } else if (s->mode_b == 1) {
        float w = v->v[3];
        for (int i = 0; i < 4; i++)
            out->result.v[i] = s->base.v[i] + w * neg.v[i];
        out->unknown_0x24 = 0.0f;
    } else {
        out->result = s->fallback;
        out->unknown_0x24 = 0.5f;
    }
}

/* Thiscall-like (ecx = the source), ret 12: stack arg 0 unused; arg 1 = the input
 * vector; arg 2 = the result. eax on return is the result pointer. */
void view_glue_mode_mix_vector(void)
{
    uint32_t out = guest_arg(2);
    mode_mix_vector(GUEST(MixResult, out), GUEST(const MixSource, g_ecx),
                    GUEST(const VecLanes, guest_arg(1)));
    g_eax = out;
    guest_return(12);
}

int view_writes_mode_mix_vector(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(2), sizeof(MixResult));
}

/* ---------------------------------------- a pair record that pushes 3 floats */

#define HALF_CONST_225C3C_VA 0x00225C3Cu   /* a float in the image, the k of the lane-3 scale */
#define DRAW_RECORD_4100A    0x0004100Au

typedef struct {
    uint32_t kind;               /* +0x00 */
    float    x;                  /* +0x04 */
    float    y;                  /* +0x08 */
    float    half;               /* +0x0C: 0.5 */
} DrawRecord4100A;
_Static_assert(sizeof(DrawRecord4100A) == 0x10, "DrawRecord4100A layout");

/* 0x001A8050: the pair's direction records for frame f, a variant of
 * pair_record_build. out.row[0] = f.row[0] kept or turned by body 0; out.row[1] =
 * -f.row[0] kept or turned by body 1 (as there); lane 3 of row 0 is (1 / (sum +
 * epsilon)) * k, with the same sum; then the draw list gets the record
 * {0x4100A, -w f.row1.x, -w f.row1.y, 0.5} and its head moves to the end of out;
 * lane 3 of row 1 is -w f.row1.z. w = -weight (the x87 chs). Products and
 * quotients are x87 single precision, rounded to float as stored (kept). */
static uint32_t pair_record_weighted(const FrameRows *f, const PairBodies *pb, DrawList *list, uint32_t out_va)
{
    const PairBody *b0 = GUEST(const PairBody, pb->body[0]), *b1 = GUEST(const PairBody, pb->body[1]);
    PairRecord *out = GUEST(PairRecord, out_va);
    VecLanes dir = f->row[0], sum;
    float s, w, rec_x, rec_y;

    out->row[0] = b0->keep_direction ? dir : lanes_turn(b0, dir);
    out->row[1] = b1->keep_direction ? lanes_negate(dir) : lanes_turn(b1, lanes_negate(dir));
    for (int i = 0; i < 4; i++)
        sum.v[i] = out->row[0].v[i] * out->row[0].v[i] * b0->inverse_mass.v[i]
                 + out->row[1].v[i] * out->row[1].v[i] * b1->inverse_mass.v[i];
    s = sum.v[2] + (sum.v[1] + sum.v[0]);
    out->row[0].v[3] = (float)x87_div(*GUEST(const float, ONE_VA), x87_add(s, *GUEST(const float, PAIR_EPSILON_VA)));

    w = -pb->weight;
    rec_x = (float)x87_mul(w, f->row[1].v[0]);
    rec_y = (float)x87_mul(w, f->row[1].v[1]);
    *GUEST(DrawRecord4100A, list->write_position) = (DrawRecord4100A){ DRAW_RECORD_4100A, rec_x, rec_y, 0.5f };
    list->write_position += (uint32_t)sizeof(DrawRecord4100A);
    list->head = out_va + (uint32_t)sizeof(PairRecord);
    out->row[1].v[3] = (float)x87_mul(w, f->row[1].v[2]);
    out->row[0].v[3] = (float)x87_mul(out->row[0].v[3], *GUEST(const float, HALF_CONST_225C3C_VA));
    return out_va;
}

/* Cdecl, 3 stack arguments, no pops (the original's plain ret); eax = out. */
void view_glue_pair_record_weighted(void)
{
    uint32_t list = guest_arg(2);
    uint32_t out_va = GUEST_U32(list);      /* the list's head: where the record goes */
    g_eax = pair_record_weighted(GUEST(const FrameRows, guest_arg(0)), GUEST(const PairBodies, guest_arg(1)),
                                 GUEST(DrawList, list), out_va);
    guest_return(0);
}

int view_writes_pair_record_weighted(GuestRange *out, int max)
{
    uint32_t list = guest_arg(2);
    const DrawList *l = GUEST(const DrawList, list);
    int n = add_write_range(out, max, 0, list, sizeof(DrawList));
    n = add_write_range(out, max, n, l->head, sizeof(PairRecord));
    return add_write_range(out, max, n, l->write_position, sizeof(DrawRecord4100A));
}

/* 0x001A00C0 / 0x001A0110: append a three-word record (a fixed tag, then two caller values)
 * to a command buffer: the buffer keeps the words in an array (+0xC8) and how many are used
 * (+0xC4); the used count moves on by three. Returns the used count from before. No bounds
 * check (kept). The two routines differ only in the tag. What the commands are for is not
 * yet known. */
#define COMMAND_TAG_C9FCFE2A 0xC9FCFE2Au
#define COMMAND_TAG_571FF221 0x571FF221u

typedef struct { uint32_t tag, value_a, value_b; } CommandRecord;

typedef struct {
    uint8_t  unknown_0x00[0xC4];
    uint32_t used;               /* +0xC4  words used */
    uint32_t words;              /* +0xC8  -> the word array */
} CommandBuffer;
_Static_assert(offsetof(CommandBuffer, used) == 0xC4, "CommandBuffer layout");
_Static_assert(offsetof(CommandBuffer, words) == 0xC8, "CommandBuffer layout");

static uint32_t command_append(CommandBuffer *buffer, uint32_t tag, uint32_t value_a, uint32_t value_b)
{
    uint32_t used = buffer->used;
    CommandRecord *record = GUEST(CommandRecord, buffer->words + used * (uint32_t)sizeof(uint32_t));

    record->tag = tag;
    record->value_a = value_a;
    record->value_b = value_b;
    buffer->used = used + (uint32_t)(sizeof(CommandRecord) / sizeof(uint32_t));
    return used;
}

/* thiscall, (value_a, value_b); ret 8; eax = the used count before */
void view_glue_command_append_c9fcfe2a(void)
{
    g_eax = command_append(GUEST(CommandBuffer, g_ecx), COMMAND_TAG_C9FCFE2A, guest_arg(0), guest_arg(1));
    guest_return(8);
}

void view_glue_command_append_571ff221(void)
{
    g_eax = command_append(GUEST(CommandBuffer, g_ecx), COMMAND_TAG_571FF221, guest_arg(0), guest_arg(1));
    guest_return(8);
}

int view_writes_command_append(GuestRange *out, int max)
{
    const CommandBuffer *buffer = GUEST(const CommandBuffer, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CommandBuffer, used), sizeof(uint32_t));
    return add_write_range(out, max, n, buffer->words + buffer->used * (uint32_t)sizeof(uint32_t),
                           sizeof(CommandRecord));
}
