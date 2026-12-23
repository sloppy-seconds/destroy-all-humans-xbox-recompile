/*
 * The view: visibility tests against the camera's frustum. First found under
 * the zap gun's arc (each piece of the arc is tested before it is drawn).
 */
#include "readable.h"
#include "types/camera.h"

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

/* ------------------------------------------------ 3D windows in the interface */

/* A 3D window: a rectangle of the interface that shows a small 3D scene of its own. While it is
 * drawn the shared camera is borrowed: 0x001A02D0 puts the camera's view and projection aside
 * here and its own in place, 0x001A0160 puts them back. */
#define DRAW_QUEUE_GLOBAL_VA    0x00251D6Cu
#define COMMAND_VALUE_VA        0x00233620u    /* 1048576.0f, the depth range of the picture */
#define COMMAND_TAG_END         0x342BF109u
#define ENTRY_POOL_ADD_VA       0x000E7000u    /* thiscall, six arguments */
#define MAT4_COPY_VA            0x000D6100u    /* (out, matrix) in registers */
#define MAT4_IDENTITY_VA        0x000D60A0u    /* (matrix) in a register */
#define DRAW_ENTRY_CAPACITY     0x800u
#define DRAW_ENTRY_SIZE         0x4Cu          /* sizeof PoolEntry (objects.c) */

typedef struct {
    uint8_t  unknown_0x00[0x48];
    uint32_t program;            /* +0x48  the commands new entries are drawn with */
    uint8_t  unknown_0x4C[0x14];
    uint32_t entries;            /* +0x60 */
    uint8_t  unknown_0x64[0x1E];
    uint16_t entry_count;        /* +0x82 */
    uint8_t  unknown_0x84[0x0E];
    uint8_t  view_serial;        /* +0x92  copied into each entry */
} DrawQueue;                     /* its command buffer is a CommandBuffer at the same address */
_Static_assert(offsetof(DrawQueue, program) == 0x48, "DrawQueue layout");
_Static_assert(offsetof(DrawQueue, entries) == 0x60, "DrawQueue layout");
_Static_assert(offsetof(DrawQueue, entry_count) == 0x82, "DrawQueue layout");
_Static_assert(offsetof(DrawQueue, view_serial) == 0x92, "DrawQueue layout");

/* D3DVIEWPORT8 */
typedef struct { int32_t x, y, width, height; float min_z, max_z; } ScreenViewport;
typedef struct { int32_t left, top, right, bottom; } ScreenRect;
typedef struct { float x, y, z, w; } ShaderConstant;

typedef struct {
    uint32_t vtable;
    float    left, top;                  /* +0x04  fractions of the screen */
    float    width, height;              /* +0x0C */
    float    scale_x, scale_y;           /* +0x14 */
    uint8_t  unknown_0x1C[0x130 - 0x1C];
    ScreenViewport screen_viewport;      /* +0x130  what was set before */
    ScreenViewport viewport;             /* +0x148  the window's own */
    ScreenRect     scissor;              /* +0x160 */
    ShaderConstant viewport_scale;       /* +0x170  the vertex programs' constants for it */
    ShaderConstant viewport_offset;      /* +0x180 */
    ViewMat4       saved_view;           /* +0x190  the shared camera's */
    ViewMat4       saved_projection;     /* +0x1D0 */
} DrawView;
_Static_assert(offsetof(DrawView, scale_y) == 0x18, "DrawView layout");
_Static_assert(offsetof(DrawView, screen_viewport) == 0x130, "DrawView layout");
_Static_assert(offsetof(DrawView, viewport) == 0x148, "DrawView layout");
_Static_assert(offsetof(DrawView, scissor) == 0x160, "DrawView layout");
_Static_assert(offsetof(DrawView, viewport_scale) == 0x170, "DrawView layout");
_Static_assert(offsetof(DrawView, saved_view) == 0x190, "DrawView layout");
_Static_assert(offsetof(DrawView, saved_projection) == 0x1D0, "DrawView layout");
_Static_assert(sizeof(DrawView) == 0x210, "DrawView layout");

static uint32_t draw_queue_va(void) { return GUEST_U32(DRAW_QUEUE_GLOBAL_VA); }

/* float to integer towards zero, as cvttss2si answers it */
static int32_t pixels_of(float f)
{
    return (f >= -2147483648.0f && f < 2147483648.0f) ? (int32_t)f : INT32_MIN;
}

/* 0x0019FE80: where a window lies on the screen, in pixels, and how large a unit is in it:
 *   scale_x' = width' x scale_x x 8
 *   scale_y' = ((screen width / screen height) x scale_y) x height' x 8
 * Answers whether it reaches past the right or the bottom edge of the screen. */
#define WINDOW_UNIT_SCALE_VA 0x002288F4u      /* 8.0f */

typedef struct { int32_t *left, *top, *width, *height; float *scale_x, *scale_y; } WindowPixels;

static bool window_pixels(const DrawView *window, const WindowPixels *out)
{
    const SharedCamera *screen = GUEST(const SharedCamera, shared_camera_va());
    const float one = *GUEST(const float, GAME_FLOAT_1_VA), unit = *GUEST(const float, WINDOW_UNIT_SCALE_VA);
    const float screen_width = (float)screen->viewport_width, screen_height = (float)screen->viewport_height;
    const bool past_edge = window->left + window->width > one || window->height + window->top > one;

    *out->left = pixels_of(window->left * screen_width);
    *out->top = pixels_of(window->top * screen_height);
    *out->width = pixels_of(screen_width * window->width);
    *out->height = pixels_of(window->height * screen_height);
    *out->scale_x = ((float)*out->width * window->scale_x) * unit;
    *out->scale_y = (((screen_width / screen_height) * window->scale_y) * (float)*out->height) * unit;
    return past_edge;
}

/* thiscall, six out pointers; the answer in al, the rest of eax as it came */
void view_glue_window_pixels(void)
{
    const WindowPixels out = {
        GUEST(int32_t, guest_arg(0)), GUEST(int32_t, guest_arg(1)), GUEST(int32_t, guest_arg(2)),
        GUEST(int32_t, guest_arg(3)), GUEST(float, guest_arg(4)), GUEST(float, guest_arg(5)),
    };
    const bool past_edge = window_pixels(GUEST(const DrawView, g_ecx), &out);
    g_eax = (g_eax & ~0xFFu) | (past_edge ? 1u : 0u);
    guest_return(24);
}

int view_writes_window_pixels(GuestRange *out, int max)
{
    int n = 0;
    for (unsigned i = 0; i < 6; i++)
        n = add_write_range(out, max, n, guest_arg(i), sizeof(uint32_t));
    return n;
}

/* 0x001A02D0: the start of a 3D window: work out its rectangle, and when any of it is on the
 * screen put the shared camera's view and projection aside and the window's in their place, and
 * start the draw queue on a new program: viewport, scissor rectangle and the two viewport
 * constants of the vertex programs. Everything queued until 0x001A0160 belongs to the window
 * (the queue's view_serial tells them apart). */
#define WINDOW_PIXELS_VA        0x0019FE80u
#define D3D_GET_VIEWPORT_VA     0x001DA7F0u    /* (out): copies it from the device object */
#define CAMERA_SET_VIEW_VA      0x001A0090u    /* thiscall (matrix): view and its inverse */
#define COMMAND_VIEWPORT_VA     0x001A0110u    /* thiscall (viewport, depth range) */
#define COMMAND_SCISSOR_VA      0x001A00C0u    /* thiscall (2, rectangle) */
#define COMMAND_CONSTANT_VA     0x000E8640u    /* thiscall (register - 0x60, values, count) */
#define CONSTANT_VIEWPORT_SCALE  0xFFFFFFA2u   /* register 2 */
#define CONSTANT_VIEWPORT_OFFSET 0xFFFFFFA1u   /* register 1 */
#define MINUS_TWO_VA            0x00230638u
#define TWO_VA                  0x00226194u
#define WINDOW_DEPTH_SCALE_VA   0x0023FFD0u    /* 1.010101 */
#define WINDOW_DEPTH_OFFSET_VA  0x0023FFCCu    /* -1.010101 */

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    int32_t  height;                     /* +0x18 */
    uint8_t  unknown_0x1C[0x10];
    int32_t  width;                      /* +0x2C */
    float    scale_x, scale_y;           /* +0x30 */
    int32_t  top, left;                  /* +0x38 */
    ViewMat4 view;                       /* +0x40 */
    ViewMat4 projection;                 /* +0x80 */
} WindowFrame;
_Static_assert(offsetof(WindowFrame, width) == 0x2C, "WindowFrame layout");
_Static_assert(offsetof(WindowFrame, left) == 0x3C, "WindowFrame layout");
_Static_assert(offsetof(WindowFrame, projection) == 0x80, "WindowFrame layout");
_Static_assert(sizeof(WindowFrame) == 0xC0, "WindowFrame layout");

/* The part of the window on the screen. A window past the left or top edge is moved in but
 * keeps its full size (kept): only the right and bottom edges cut it. */
static bool window_on_screen(const WindowFrame *f, ScreenViewport *part)
{
    const SharedCamera *screen = GUEST(const SharedCamera, shared_camera_va());

    if (f->left + f->width <= 0 || f->left >= screen->viewport_width
        || f->height + f->top <= 0 || f->top >= screen->viewport_height)
        return false;
    part->x = f->left < 0 ? 0 : f->left;
    part->y = f->top < 0 ? 0 : f->top;
    part->width = f->left + f->width > screen->viewport_width ? screen->viewport_width - f->left : f->width;
    part->height = f->top + f->height > screen->viewport_height ? screen->viewport_height - f->top : f->height;
    return true;
}

/* A point p of the window's own space (y towards the viewer, z up) has clip position
 *   x = -2 scale_x / width p.x,  y = 2 scale_y / height p.z,
 *   z = -1.0101 p.y - 1.0101,  w = 1 - p.y */
static void window_camera_set(uint32_t frame_va)
{
    const uint32_t view_va = frame_va + (uint32_t)offsetof(WindowFrame, view);
    const uint32_t projection_va = frame_va + (uint32_t)offsetof(WindowFrame, projection);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    WindowFrame *f = GUEST(WindowFrame, frame_va);

    guest_thiscall(MAT4_IDENTITY_VA, view_va, 0, NULL);
    f->view.m[1][1] = 0.0f;
    f->view.m[2][2] = 0.0f;
    f->view.m[0][0] = one;
    f->view.m[2][1] = one;
    f->view.m[1][2] = *GUEST(const float, GAME_FLOAT_MINUS_1_VA);
    guest_thiscall(CAMERA_SET_VIEW_VA, shared_camera_va(), 1, &view_va);
    guest_thiscall(MAT4_IDENTITY_VA, projection_va, 0, NULL);
    f->projection.m[0][0] = (f->scale_x * *GUEST(const float, MINUS_TWO_VA)) / (float)f->width;
    f->projection.m[1][1] = (f->scale_y * *GUEST(const float, TWO_VA)) / (float)f->height;
    f->projection.m[2][2] = *GUEST(const float, WINDOW_DEPTH_SCALE_VA);
    f->projection.m[3][2] = *GUEST(const float, WINDOW_DEPTH_OFFSET_VA);
    f->projection.m[2][3] = one;
    guest_call(MAT4_COPY_VA, GUEST_U32(CAMERA_GLOBAL_COPY_VA) + (uint32_t)offsetof(SharedCamera, projection),
               projection_va, 0, NULL);
}

static void window_commands_queue(uint32_t window_va)
{
    static const uint32_t no_arguments[6] = { 0 };
    const uint32_t viewport_va = window_va + (uint32_t)offsetof(DrawView, viewport);
    const uint32_t scissor_va = window_va + (uint32_t)offsetof(DrawView, scissor);
    const uint32_t scale_va = window_va + (uint32_t)offsetof(DrawView, viewport_scale);
    const uint32_t offset_va = window_va + (uint32_t)offsetof(DrawView, viewport_offset);
    const ScreenViewport *part = GUEST(const ScreenViewport, viewport_va);
    CommandBuffer *commands = GUEST(CommandBuffer, draw_queue_va());
    const uint32_t program = commands->words + commands->used * (uint32_t)sizeof(uint32_t);
    const uint32_t viewport[2] = { viewport_va, 0x49800000u };       /* 1048576.0f */
    const uint32_t scissor[2] = { 2, scissor_va };
    const uint32_t scale[3] = { CONSTANT_VIEWPORT_SCALE, scale_va, 1 };
    const uint32_t offset[3] = { CONSTANT_VIEWPORT_OFFSET, offset_va, 1 };

    guest_thiscall(COMMAND_VIEWPORT_VA, draw_queue_va(), 2, viewport);
    *GUEST(ScreenRect, scissor_va) = (ScreenRect){ part->x, part->y, part->width + part->x, part->height + part->y };
    guest_thiscall(COMMAND_SCISSOR_VA, draw_queue_va(), 2, scissor);
    guest_thiscall(COMMAND_CONSTANT_VA, draw_queue_va(), 3, scale);
    guest_thiscall(COMMAND_CONSTANT_VA, draw_queue_va(), 3, offset);
    commands = GUEST(CommandBuffer, draw_queue_va());
    GUEST(uint32_t, commands->words)[commands->used] = COMMAND_TAG_END;
    commands->used++;
    GUEST(DrawQueue, draw_queue_va())->view_serial++;
    GUEST(DrawQueue, draw_queue_va())->program = program;
    guest_thiscall(ENTRY_POOL_ADD_VA, draw_queue_va(), 6, no_arguments);
}

static void window_view_begin(uint32_t window_va, uint32_t frame_va)
{
    const uint32_t saved_va = window_va + (uint32_t)offsetof(DrawView, screen_viewport);
    const uint32_t outs[6] = {
        frame_va + (uint32_t)offsetof(WindowFrame, left), frame_va + (uint32_t)offsetof(WindowFrame, top),
        frame_va + (uint32_t)offsetof(WindowFrame, width), frame_va + (uint32_t)offsetof(WindowFrame, height),
        frame_va + (uint32_t)offsetof(WindowFrame, scale_x), frame_va + (uint32_t)offsetof(WindowFrame, scale_y),
    };
    const WindowFrame *f = GUEST(const WindowFrame, frame_va);
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);
    DrawView *window = GUEST(DrawView, window_va);
    float half_width, half_height;
    ScreenViewport part;

    guest_thiscall(D3D_GET_VIEWPORT_VA, saved_va, 1, &saved_va);
    guest_thiscall(WINDOW_PIXELS_VA, window_va, 6, outs);
    if (!window_on_screen(f, &part))
        return;
    half_width = (float)f->width * half;
    half_height = (float)f->height * half;
    window->viewport_scale = (ShaderConstant){ half_width, 0.0f - half_height, *GUEST(const float, COMMAND_VALUE_VA), 0.0f };
    window->viewport_offset = (ShaderConstant){ ((float)f->left + half_width) + half,
                                                ((float)f->top + half_height) + half, 0.0f, 0.0f };
    guest_call(MAT4_COPY_VA, window_va + (uint32_t)offsetof(DrawView, saved_view),
               shared_camera_va() + (uint32_t)offsetof(SharedCamera, view), 0, NULL);
    guest_call(MAT4_COPY_VA, window_va + (uint32_t)offsetof(DrawView, saved_projection),
               shared_camera_va() + (uint32_t)offsetof(SharedCamera, projection), 0, NULL);
    window_camera_set(frame_va);
    part.min_z = 0.0f;
    part.max_z = *GUEST(const float, GAME_FLOAT_1_VA);
    window->viewport = part;
    window_commands_queue(window_va);
}

/* thiscall, no arguments; the original aligns its frame to 16 */
void view_glue_window_view_begin(void)
{
    const uint32_t entry = g_esp;
    const uint32_t frame = ((entry - 4u) & ~15u) - (uint32_t)sizeof(WindowFrame);
    g_esp = frame;
    window_view_begin(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

/* The window from its saved viewport on, the camera's three matrices, the queue's fields, the
 * fifteen command words, and the entry 0x000E7000 fills (none when the pool is full). A window
 * off the screen writes the saved viewport only. */
#define WINDOW_COMMAND_WORDS 15u

int view_writes_window_view_begin(GuestRange *out, int max)
{
    const uint32_t queue_va = draw_queue_va();
    const DrawQueue *queue = GUEST(const DrawQueue, queue_va);
    const CommandBuffer *commands = GUEST(const CommandBuffer, queue_va);

    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(DrawView, screen_viewport),
                            (uint32_t)(sizeof(DrawView) - offsetof(DrawView, screen_viewport)));
    n = add_write_range(out, max, n, shared_camera_va() + (uint32_t)offsetof(SharedCamera, projection), 3u * sizeof(ViewMat4));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, view_serial), sizeof(uint8_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, program), sizeof(uint32_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, entry_count), sizeof(uint16_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(CommandBuffer, used), sizeof(uint32_t));
    n = add_write_range(out, max, n, commands->words + commands->used * (uint32_t)sizeof(uint32_t),
                        WINDOW_COMMAND_WORDS * (uint32_t)sizeof(uint32_t));
    if (queue->entry_count < DRAW_ENTRY_CAPACITY)
        n = add_write_range(out, max, n, queue->entries + queue->entry_count * DRAW_ENTRY_SIZE, DRAW_ENTRY_SIZE);
    return n;
}

/* ------------------------------------------- drawables that face the camera */

#define VEC3_CROSS_VA           0x000D5070u  /* registers: out, a; (b): out = a x b */
#define VEC3_NORMALIZE_VA       0x000D5010u  /* thiscall in place */
#define VEC3_SCALE_BY_VA        0x000D4A90u  /* thiscall in place; (float) */
#define FACING_SAVED_REGISTERS  16u          /* the original's four pushes: its whole frame */

/* The flags at +0x18 of a drawable that say which axis of the camera's frame it keeps. With none
 * of them it faces the camera squarely. (0x40, tested by the caller, says that it turns at all.) */
enum {
    FACING_KEEP_X = 0x0080,
    FACING_KEEP_Z_AS_Y = 0x0100,             /* its z axis is the frame's y */
    FACING_KEEP_Y_AS_Z = 0x0200,             /* its y axis is the frame's z */
};

typedef struct FacingDrawable {
    uint8_t unread_0x00[0x18];
    uint16_t facing;             /* +0x18 */
} FacingDrawable;

/* What is being drawn: its matrix from object to view space, and its node. */
typedef struct DrawItem {
    ViewMat4 object_to_view;     /* +0x00: m[3] is its place, seen from the eye */
    uint8_t unread_0x40[0x4C];
    uint32_t node;               /* +0x8C: a node, whose size is at +0x34 */
} DrawItem;

typedef struct SizedNode {
    uint8_t unread_0x00[0x34];
    float size;                  /* +0x34 */
} SizedNode;

_Static_assert(offsetof(FacingDrawable, facing) == 0x18, "facing flags");
_Static_assert(offsetof(DrawItem, node) == 0x8C, "item node");
_Static_assert(offsetof(SizedNode, size) == 0x34, "node size");

static uint32_t facing_float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static void axis_cross(uint32_t out_va, uint32_t a_va, uint32_t b_va)
{
    guest_call(VEC3_CROSS_VA, out_va, a_va, 1, &b_va);
}

static void axis_normalize(uint32_t axis_va)
{
    guest_thiscall(VEC3_NORMALIZE_VA, axis_va, 0, NULL);
}

static void axis_scale(uint32_t axis_va, float factor)
{
    const uint32_t bits = facing_float_bits(factor);
    guest_thiscall(VEC3_SCALE_BY_VA, axis_va, 1, &bits);
}

static void axis_copy(float to[4], const float from[4])
{
    memcpy(to, from, sizeof(ViewVec3));
}

/* The last column and the last row: only the item's place is taken over. */
static void facing_place(ViewMat4 *out, const DrawItem *item)
{
    out->m[2][3] = 0.0f;
    out->m[1][3] = 0.0f;
    out->m[0][3] = 0.0f;
    out->m[3][3] = *GUEST(const float, GAME_FLOAT_1_VA);
    for (int i = 0; i < 3; i++)
        out->m[3][i] = item->object_to_view.m[3][i];
}

/* The unit axis square to the kept one and to the direction from the eye. */
static void face_about(uint32_t place_va, uint32_t kept_va, uint32_t square_va)
{
    axis_cross(square_va, place_va, kept_va);
    axis_normalize(square_va);
}

/* Give both axes the length `size`; `square` is of unit length already. */
static void finish_axes(uint32_t square_va, uint32_t third_va, float size)
{
    axis_scale(square_va, size);
    axis_normalize(third_va);
    axis_scale(third_va, size);
}

/* 0x000EF3B0: the matrix, in the space of `frame` (the caller passes the view matrix, and again
 * the camera node's inverse), that turns a flat drawable towards the eye. The eye is that space's
 * origin, so the item's place in it is also the direction from the eye. One axis is kept from the
 * frame at its own length; the other two are made square to it and to that direction, and are as
 * long as the node's size. */
static void facing_matrix(const FacingDrawable *drawable, const DrawItem *item, uint32_t out_va,
                          const ViewMat4 *frame, uint32_t frame_va, float *size_slot)
{
    const uint32_t x_va = out_va + (uint32_t)offsetof(ViewMat4, m[0]);
    const uint32_t y_va = out_va + (uint32_t)offsetof(ViewMat4, m[1]);
    const uint32_t z_va = out_va + (uint32_t)offsetof(ViewMat4, m[2]);
    const uint32_t place_va = out_va + (uint32_t)offsetof(ViewMat4, m[3]);
    const float size = GUEST(const SizedNode, item->node)->size;
    ViewMat4 *out = GUEST(ViewMat4, out_va);
    uint16_t facing;

    *size_slot = size;                       /* the original keeps it in its own second argument */
    facing_place(out, item);
    facing = drawable->facing;

    if (facing & FACING_KEEP_X) {
        axis_copy(out->m[0], frame->m[0]);
        face_about(place_va, x_va, y_va);
        axis_cross(z_va, x_va, y_va);
        finish_axes(y_va, z_va, size);
    } else if (facing & FACING_KEEP_Z_AS_Y) {
        axis_copy(out->m[2], frame->m[1]);
        face_about(place_va, z_va, x_va);
        axis_cross(y_va, z_va, x_va);
        finish_axes(x_va, y_va, size);
    } else if (facing & FACING_KEEP_Y_AS_Z) {
        axis_copy(out->m[1], frame->m[2]);
        face_about(place_va, y_va, x_va);
        axis_cross(z_va, x_va, y_va);
        finish_axes(x_va, z_va, size);
    } else {
        axis_copy(out->m[2], out->m[3]);
        axis_normalize(z_va);
        axis_scale(z_va, 0.0f - size);
        axis_cross(x_va, frame_va + (uint32_t)offsetof(ViewMat4, m[2]), z_va);
        axis_normalize(x_va);
        axis_cross(y_va, z_va, x_va);
        axis_scale(x_va, size);
    }
}

/* thiscall (item, out, frame); the caller reads no result */
void view_glue_facing_matrix(void)
{
    const uint32_t entry = g_esp;
    const uint32_t item = guest_arg(0), out = guest_arg(1), frame = guest_arg(2);
    float *size_slot = GUEST(float, entry + 8u);
    g_esp = entry - FACING_SAVED_REGISTERS;
    facing_matrix(GUEST(const FacingDrawable, g_ecx), GUEST(const DrawItem, item), out,
                  GUEST(const ViewMat4, frame), frame, size_slot);
    g_esp = entry;
    guest_return(12);
}

int view_writes_facing_matrix(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(1), sizeof(ViewMat4));
}

/* 0x001A0160: the end of a 3D window inside the interface: put the main camera back. The
 * window's start (0x001A02D0) saved the camera's view matrix at +0x190 and projection at
 * +0x1D0. The draw queue gets a two-command program (the full viewport saved at +0x130, with
 * 1048576.0, then an end word) and one entry added while that program is its current one; then
 * the camera takes back its view, the view's inverse is worked out again, and it takes back its
 * projection. Returns the address the last copy went to. */
#define MAT4_INVERSE_RIGID_VA   0x000D69B0u    /* (out, matrix) in registers */

static uint32_t window_view_end(uint32_t view_va)
{
    static const uint32_t no_arguments[6] = { 0 };
    CommandBuffer *commands;
    uint32_t program, camera, to;

    GUEST(DrawQueue, draw_queue_va())->view_serial++;
    commands = GUEST(CommandBuffer, draw_queue_va());
    program = commands->words + commands->used * (uint32_t)sizeof(uint32_t);
    command_append(commands, COMMAND_TAG_571FF221, view_va + (uint32_t)offsetof(DrawView, screen_viewport),
                   GUEST_U32(COMMAND_VALUE_VA));
    commands = GUEST(CommandBuffer, draw_queue_va());
    GUEST(uint32_t, commands->words)[commands->used] = COMMAND_TAG_END;
    commands->used++;

    GUEST(DrawQueue, draw_queue_va())->program = program;
    guest_thiscall(ENTRY_POOL_ADD_VA, draw_queue_va(), 6, no_arguments);
    GUEST(DrawQueue, draw_queue_va())->program = 0;

    camera = GUEST_U32(CAMERA_GLOBAL_VA);
    to = camera + (uint32_t)offsetof(SharedCamera, view);
    guest_call(MAT4_COPY_VA, to, view_va + (uint32_t)offsetof(DrawView, saved_view), 0, NULL);
    guest_call(MAT4_INVERSE_RIGID_VA, camera + (uint32_t)offsetof(SharedCamera, inverse_view), to, 0, NULL);
    camera = GUEST_U32(CAMERA_GLOBAL_VA);
    return guest_call(MAT4_COPY_VA, camera + (uint32_t)offsetof(SharedCamera, projection),
                      view_va + (uint32_t)offsetof(DrawView, saved_projection), 0, NULL);
}

/* thiscall; ends in a jump to the last copy, a plain ret; eax = that copy's result */
void view_glue_window_view_end(void)
{
    g_eax = window_view_end(g_ecx);
    guest_return(0);
}

/* The queue's fields, four command words, the entry 0x000E7000 fills (none when the pool
 * is full: 0x000E9ED0 writes its entry only) and the camera's three matrices. */
int view_writes_window_view_end(GuestRange *out, int max)
{
    const uint32_t queue_va = draw_queue_va(), camera = GUEST_U32(CAMERA_GLOBAL_VA);
    const DrawQueue *queue = GUEST(const DrawQueue, queue_va);
    const CommandBuffer *commands = GUEST(const CommandBuffer, queue_va);

    int n = add_write_range(out, max, 0, queue_va + (uint32_t)offsetof(DrawQueue, view_serial), sizeof(uint8_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, program), sizeof(uint32_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(DrawQueue, entry_count), sizeof(uint16_t));
    n = add_write_range(out, max, n, queue_va + (uint32_t)offsetof(CommandBuffer, used), sizeof(uint32_t));
    n = add_write_range(out, max, n, commands->words + commands->used * (uint32_t)sizeof(uint32_t),
                        sizeof(CommandRecord) + sizeof(uint32_t));
    if (queue->entry_count < DRAW_ENTRY_CAPACITY)
        n = add_write_range(out, max, n, queue->entries + queue->entry_count * DRAW_ENTRY_SIZE, DRAW_ENTRY_SIZE);
    return add_write_range(out, max, n, camera + (uint32_t)offsetof(SharedCamera, projection),
                           3u * sizeof(ViewMat4));
}
