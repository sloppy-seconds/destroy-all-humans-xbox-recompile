/*
 * 4x4 matrices and quaternions (all SSE single precision).
 *
 * Matrices are 16 floats, row-major: m[row][col] at byte 16*row + 4*col.
 * Points are transformed as row vectors (p' = p * M), so row 3 holds the
 * translation. Quaternions are {x, y, z, w}.
 *
 * Every routine here stores its results one float at a time while still
 * reading its inputs through pointers, so when the output overlaps an input
 * the original's result depends on that order. The readable versions read and
 * write in the same order rather than computing into temporaries, which is
 * what makes them match for in-place calls too.
 */
#include "readable.h"
#include "types/objects.h"
#include "types/arrays.h"
#include <stdbool.h>
#include <string.h>

typedef struct { float x, y, z; } Vec3;
typedef struct { float x, y, z, w; } Quat;
typedef struct { float m[4][4]; } Mat4;

/* 0x000D6830: out = v * M, rotation/scale part only (rows 0-2). The terms
 * are summed in a different order for x than for y and z -- kept. */
static void vec3_transform_direction(Vec3 *out, const Vec3 *v, const Mat4 *M)
{
    out->x = (M->m[2][0] * v->z + M->m[1][0] * v->y) + v->x * M->m[0][0];
    out->y = (M->m[2][1] * v->z + M->m[0][1] * v->x) + M->m[1][1] * v->y;
    out->z = (M->m[2][2] * v->z + M->m[0][2] * v->x) + M->m[1][2] * v->y;
}

/* 0x000D68C0: out = v * M including the translation row. */
static void vec3_transform_point(Vec3 *out, const Vec3 *v, const Mat4 *M)
{
    out->x = ((M->m[2][0] * v->z + M->m[1][0] * v->y) + v->x * M->m[0][0]) + M->m[3][0];
    out->y = ((M->m[2][1] * v->z + M->m[0][1] * v->x) + M->m[1][1] * v->y) + M->m[3][1];
    out->z = ((M->m[2][2] * v->z + M->m[0][2] * v->x) + M->m[1][2] * v->y) + M->m[3][2];
}

/* 0x000D58C0: the rotation matrix of unit quaternion q (translation zero,
 * m[3][3] = 1). Doubled products first (x2 = 2x and so on), as the original
 * forms them; every input is read before the first output is written. */
static void quat_to_mat4(Mat4 *out, const Quat *q)
{
    float x2 = q->x * 2.0f, y2 = q->y * 2.0f, z2 = q->z * 2.0f;
    float xx = x2 * q->x, yy = y2 * q->y, zz = z2 * q->z;
    float xy = y2 * q->x, xz = z2 * q->x, yz = z2 * q->y;
    float wx = x2 * q->w, wy = y2 * q->w, wz = z2 * q->w;

    out->m[0][0] = 1.0f - (zz + yy);
    out->m[0][1] = xy + wz;
    out->m[0][2] = xz - wy;
    out->m[0][3] = 0.0f;
    out->m[1][0] = xy - wz;
    out->m[1][1] = 1.0f - (zz + xx);
    out->m[1][2] = yz + wx;
    out->m[1][3] = 0.0f;
    out->m[2][0] = xz + wy;
    out->m[2][1] = yz - wx;
    out->m[2][2] = 1.0f - (yy + xx);
    out->m[2][3] = 0.0f;
    out->m[3][0] = 0.0f;
    out->m[3][1] = 0.0f;
    out->m[3][2] = 0.0f;
    out->m[3][3] = 1.0f;
}

/* 0x000D5D30: rotate v by unit quaternion q (q * v * q^-1), in two steps:
 * t = q^-1 * v as a quaternion, then the vector part of t * q. The first step
 * parks t.x and t.y in out (the original's spare storage) and reads them back;
 * v and q are fully read before that, so in-place calls are safe. The q
 * argument's stack slot is scratch too and is left holding t.x -- the shadow
 * harness compares argument slots, and caught this on the first run. */
static void vec3_rotate_by_quat(Vec3 *out, const Vec3 *v, const Quat *qp, float *arg_slot)
{
    const Quat q_copy = *qp, *q = &q_copy;   /* held in registers throughout */
    float vx = v->x, vy = v->y, vz = v->z;
    float tw = ((0.0f - vx * q->x) - vy * q->y) - vz * q->z;
    float tx = (vz * q->y + vx * q->w) - vy * q->z;
    float ty = (vx * q->z + vy * q->w) - vz * q->x;
    float tz = (vy * q->x + vz * q->w) - vx * q->y;

    out->x = tx;                 /* parked, then read back below */
    out->y = ty;
    tx = out->x;
    ty = out->y;
    *arg_slot = tx;              /* the original reuses its q argument as scratch */
    out->x = ((tx * q->w - tw * q->x) - ty * q->z) + tz * q->y;
    out->y = ((ty * q->w - tw * q->y) - tz * q->x) + tx * q->z;
    out->z = ((tz * q->w - tw * q->z) - tx * q->y) + ty * q->x;
}

/* 0x000D64A0: out = transpose(a x b). Each output element is a 4-term dot
 * product of a row of a and a column of b; the original writes the elements
 * column by column of out and sums each one's terms in its own order. Both
 * orders are in this table, read from the disassembly by a script and checked
 * against the row/column structure (docs/routines: matrix multiply). */
static const struct { uint8_t out; uint8_t k[4]; } k_mul_order[16] = {
    {  0, { 0, 3, 2, 1 } }, {  4, { 1, 2, 0, 3 } }, {  8, { 3, 2, 0, 1 } }, { 12, { 2, 0, 3, 1 } },
    {  1, { 0, 2, 1, 3 } }, {  5, { 2, 0, 1, 3 } }, {  9, { 2, 1, 0, 3 } }, { 13, { 1, 3, 2, 0 } },
    {  2, { 0, 2, 1, 3 } }, {  6, { 2, 0, 1, 3 } }, { 10, { 2, 1, 0, 3 } }, { 14, { 1, 3, 2, 0 } },
    {  3, { 3, 0, 2, 1 } }, {  7, { 3, 2, 0, 1 } }, { 11, { 2, 1, 0, 3 } }, { 15, { 3, 1, 2, 0 } },
};

static void mat4_multiply_transposed(float *out, const float *a, const float *b)
{
    for (int e = 0; e < 16; e++) {
        int o = k_mul_order[e].out;
        int row = o % 4, col = o / 4;    /* out element o = 4*i + j holds (a x b)[j][i] */
        float sum = a[4 * row + k_mul_order[e].k[0]] * b[4 * k_mul_order[e].k[0] + col];
        for (int t = 1; t < 4; t++) {
            int k = k_mul_order[e].k[t];
            sum = sum + a[4 * row + k] * b[4 * k + col];
        }
        out[o] = sum;
    }
}

/* ---------------------------------------------------------------- glue */

void matrix_glue_transform_direction(void)
{
    vec3_transform_direction(GUEST(Vec3, g_ecx), GUEST(Vec3, g_edx), GUEST(Mat4, guest_arg(0)));
    g_eax = guest_arg(0);
    guest_return(4);
}

void matrix_glue_transform_point(void)
{
    vec3_transform_point(GUEST(Vec3, g_ecx), GUEST(Vec3, g_edx), GUEST(Mat4, guest_arg(0)));
    g_eax = guest_arg(0);
    guest_return(4);
}

void matrix_glue_quat_to_mat4(void)
{
    quat_to_mat4(GUEST(Mat4, g_ecx), GUEST(Quat, g_edx));
    guest_return(0);
}

void matrix_glue_rotate_by_quat(void)
{
    uint32_t q = guest_arg(0);
    vec3_rotate_by_quat(GUEST(Vec3, g_ecx), GUEST(Vec3, g_edx), GUEST(Quat, q),
                        GUEST(float, g_esp + 4));
    g_eax = q;
    guest_return(4);
}

void matrix_glue_multiply_transposed(void)
{
    mat4_multiply_transposed(GUEST(float, g_ecx), GUEST(float, g_edx), GUEST(float, guest_arg(0)));
    g_eax = guest_arg(0);
    guest_return(4);
}

/* 0x000D5FD0: M = the rotation of q with each row i scaled by scale[i], and the
 * translation row set to pos. quat_to_mat4 first, then the stores one float at a
 * time in the original's order (column 0, then 1, then 2): scale and pos are read
 * through their pointers as it goes, so an overlap with M gives the same result. */
static void mat4_from_quat_scale_pos(Mat4 *M, const Quat *q, const Vec3 *scale, const Vec3 *pos)
{
    quat_to_mat4(M, q);
    M->m[0][0] *= scale->x;
    M->m[1][0] *= scale->y;
    M->m[2][0] *= scale->z;
    M->m[3][0] = pos->x;
    M->m[0][1] *= scale->x;
    M->m[1][1] *= scale->y;
    M->m[2][1] *= scale->z;
    M->m[3][1] = pos->y;
    M->m[0][2] *= scale->x;
    M->m[1][2] *= scale->y;
    M->m[2][2] *= scale->z;
    M->m[3][2] = pos->z;
    M->m[0][3] = 0.0f;
    M->m[1][3] = 0.0f;
    M->m[2][3] = 0.0f;
    M->m[3][3] = 1.0f;
}

/* Thiscall, ret 12: ecx = M; stack args: pos, q, scale. eax on return is the z word
 * of pos, which the original loads on its way to m[3][2] -- kept as residue. */
void matrix_glue_from_quat_scale_pos(void)
{
    uint32_t pos = guest_arg(0);
    mat4_from_quat_scale_pos(GUEST(Mat4, g_ecx), GUEST(Quat, guest_arg(1)),
                             GUEST(Vec3, guest_arg(2)), GUEST(Vec3, pos));
    g_eax = GUEST_U32(pos + offsetof(Vec3, z));
    guest_return(12);
}

int matrix_writes_vec3(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 12; return 1; }
int matrix_writes_mat4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 64; return 1; }

/* 0x0011A920: an object's world matrix. When the object is marked as moved by its own
 * position and rotation, the matrix is rebuilt from them first, at scale 1 (the mark is
 * not cleared here). Returns the matrix's address. */
#define FLAG_OWN_PLACEMENT 2u

typedef struct {
    uint8_t unknown_0x00[0x20];
    Mat4    world;               /* +0x20 */
    uint8_t unknown_0x60[0x80];
    Vec3    position;            /* +0xE0 */
    Quat    rotation;            /* +0xEC */
    uint8_t unknown_0xFC[0x14];
    uint8_t flags;               /* +0x110 */
} WorldPlaced;
_Static_assert(offsetof(WorldPlaced, world) == 0x20, "WorldPlaced layout");
_Static_assert(offsetof(WorldPlaced, position) == 0xE0, "WorldPlaced layout");
_Static_assert(offsetof(WorldPlaced, rotation) == 0xEC, "WorldPlaced layout");
_Static_assert(offsetof(WorldPlaced, flags) == 0x110, "WorldPlaced layout");

static uint32_t world_matrix_refresh(uint32_t self)
{
    static const Vec3 unit_scale = { 1.0f, 1.0f, 1.0f };
    WorldPlaced *o = GUEST(WorldPlaced, self);

    if (o->flags & FLAG_OWN_PLACEMENT)
        mat4_from_quat_scale_pos(&o->world, &o->rotation, &unit_scale, &o->position);
    return self + (uint32_t)offsetof(WorldPlaced, world);
}

/* thiscall, no arguments; eax = the matrix */
void matrix_glue_world_matrix_refresh(void)
{
    g_eax = world_matrix_refresh(g_ecx);
    guest_return(0);
}

int matrix_writes_world_matrix_refresh(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(WorldPlaced, world), sizeof(Mat4));
}

/* 0x000D69B0: the inverse of a rigid transform (orthonormal rotation plus
 * translation): the 3x3 part transposed, the translation -(t . column),
 * the last column (0, 0, 0, 1). Built in an aligned temporary and copied
 * out with mem_copy (0x000D5200), so out may be m; returns out. Each
 * translation term is "0 - sum", which gives +0 for a zero sum, not -0. */
static void mat4_inverse_rigid(Mat4 *out, const Mat4 *m)
{
    Mat4 t;
    const float (*a)[4] = m->m;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++)
            t.m[r][c] = a[c][r];
        t.m[r][3] = 0.0f;
    }
    t.m[3][0] = 0.0f - ((a[0][2] * a[3][2] + a[0][1] * a[3][1]) + a[3][0] * a[0][0]);
    t.m[3][1] = 0.0f - ((a[1][2] * a[3][2] + a[3][0] * a[1][0]) + a[1][1] * a[3][1]);
    t.m[3][2] = 0.0f - ((a[3][1] * a[2][1] + a[3][0] * a[2][0]) + a[3][2] * a[2][2]);
    t.m[3][3] = 1.0f;
    *out = t;
}

void matrix_glue_inverse_rigid(void)
{
    mat4_inverse_rigid(GUEST(Mat4, g_ecx), GUEST(Mat4, g_edx));
    g_eax = g_ecx;
    guest_return(0);
}

/* 0x000B87B0: normalise an aligned 4-vector in place with the SSE
 * reciprocal-square-root estimate and one Newton step:
 *   s = (x^2 + z^2) + (y^2 + w^2), r = rsqrt(s), k = (0.5 r)(3 - (s r) r).
 * rsqrtss is an estimate whose bits depend on the CPU; the toolkit's model
 * is used, as the generated code does. */
static void vec4_normalize_fast(Quat *v)
{
    float s = (v->x * v->x + v->z * v->z) + (v->y * v->y + v->w * v->w);
    float r = sse_rsqrtss(s);
    float k = (0.5f * r) * (3.0f - (s * r) * r);
    v->x = k * v->x;
    v->y = k * v->y;
    v->z = k * v->z;
    v->w = k * v->w;
}

void matrix_glue_vec4_normalize_fast(void) { vec4_normalize_fast(GUEST(Quat, g_ecx)); guest_return(0); }
int matrix_writes_vec4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 16; return 1; }

/* 0x000B8990: turn from one orientation to another, t of the way (0 .. 1), along the shorter arc; nearly
 * equal ones are mixed straight. The result is made a unit quaternion again. (Where the cosine is 1 or more
 * the original takes the angle as 0 or pi; after the choice of the shorter arc that cannot happen.) The
 * second is read again after the first result is stored, so it must not be the output (kept). */
#define SLERP_STRAIGHT_FROM_VA 0x00228748u   /* 0.999f */
#define SLERP_HALF_TURN_VA     0x00231084u   /* pi */
#define SLERP_ACOS_ST0_VA      0x0013ACB4u
#define VEC4_NORMALIZE_VA      0x000B87B0u

static double slerp_angle(float cosine)
{
    if (!(fabsf(cosine) >= 1.0f)) {
        guest_push_st0((double)cosine);
        return guest_call_float(SLERP_ACOS_ST0_VA);
    }
    return cosine > 0.0f ? 0.0 : (double)*GUEST(const float, SLERP_HALF_TURN_VA);
}

/* how much of each goes in; `sign` is -1 when the second is taken the other way round */
static void slerp_weights(float cosine, float sign, float t, float weight[2])
{
    if (!(cosine < *GUEST(const float, SLERP_STRAIGHT_FROM_VA))) {
        weight[0] = (float)x87_sub(1.0, t);
        weight[1] = (float)x87_mul(sign, t);
        return;
    }
    const double angle = slerp_angle(cosine);
    const double sine = x87_round(sqrt(x87_sub(1.0, x87_mul(cosine, cosine))));
    const double over_sine = x87_div(1.0, sine), part = x87_mul(angle, t);
    weight[0] = (float)x87_mul(x87_fsin(x87_sub(angle, part)), over_sine);
    weight[1] = (float)x87_mul(x87_mul(x87_fsin(part), over_sine), sign);
}

static void quat_slerp(uint32_t out_va, const Quat *from, const Quat *to, float t)
{
    Quat *out = GUEST(Quat, out_va);
    const Quat a = *from;
    const float dot = (a.x * to->x + a.z * to->z) + (a.y * to->y + a.w * to->w);
    float weight[2];
    slerp_weights(dot < 0.0f ? -dot : dot, dot < 0.0f ? -1.0f : 1.0f, t, weight);
    *out = (Quat){ a.x * weight[0], a.y * weight[0], a.z * weight[0], a.w * weight[0] };
    const Quat b = *to, half = *out;
    *out = (Quat){ half.x + b.x * weight[1], half.y + b.y * weight[1], half.z + b.z * weight[1], half.w + b.w * weight[1] };
    guest_thiscall(VEC4_NORMALIZE_VA, out_va, 0, NULL);
}

/* thiscall on the output (from, to, t); ret 12; its caller (0x0018EC30) reads no result. The frame lies
 * below a 16-byte boundary, with two saved registers under the locals. */
void matrix_glue_quat_slerp(void)
{
    const uint32_t entry = g_esp, from = guest_arg(0), to = guest_arg(1);
    const float t = *GUEST(const float, entry + 12u);
    g_esp = ((entry - 4u) & ~0xFu) - 0x30u;
    quat_slerp(g_ecx, GUEST(const Quat, from), GUEST(const Quat, to), t);
    g_esp = entry;
    guest_return(12);
}

/* 0x000B8B30: out = (x, y, z, 1) * M with SSE, all aligned: per lane
 *   (row0 x + row1 y) + (row2 z + row3).
 * this = out, arguments M then v. eax is left = M. */
static void vec4_transform_point_sse(Quat *out, const Mat4 *M, const Quat *v)
{
    float vx = v->x, vy = v->y, vz = v->z;
    float r[4];
    for (int c = 0; c < 4; c++)
        r[c] = (M->m[0][c] * vx + M->m[1][c] * vy) + (M->m[2][c] * vz + M->m[3][c]);
    out->x = r[0]; out->y = r[1]; out->z = r[2]; out->w = r[3];
}

void matrix_glue_vec4_transform_point_sse(void)
{
    uint32_t m = guest_arg(0);
    vec4_transform_point_sse(GUEST(Quat, g_ecx), GUEST(Mat4, m), GUEST(Quat, guest_arg(1)));
    g_eax = m;
    guest_return(8);
}

/* 0x000C7F70: out = b * a for affine matrices, with SSE, all aligned.
 * Rows 0-3 of out are each (b.x a0 + b.y a1) + b.z a2 for the matching row
 * of b (b's fourth column is never read), then row 3 gets a's translation row
 * added: out3 += a3. this = out, arguments a then b. Each row of a is
 * reloaded from memory on every row, and each row of out is stored before the
 * next row of b is read, so in-place calls (out == a or out == b) depend on
 * that order -- kept by reading through the pointers inside the loop.
 * eax is left = b + 64 (the loop's walking pointer). */
static void mat4_multiply_affine_sse(Mat4 *out, const Mat4 *a, const Mat4 *b)
{
    for (int r = 0; r < 4; r++) {
        float bx = b->m[r][0], by = b->m[r][1], bz = b->m[r][2];
        float row[4];
        for (int c = 0; c < 4; c++)
            row[c] = (a->m[0][c] * bx + a->m[1][c] * by) + a->m[2][c] * bz;
        for (int c = 0; c < 4; c++)
            out->m[r][c] = row[c];
    }
    {
        float t[4];
        for (int c = 0; c < 4; c++)
            t[c] = out->m[3][c] + a->m[3][c];
        for (int c = 0; c < 4; c++)
            out->m[3][c] = t[c];
    }
}

void matrix_glue_multiply_affine_sse(void)
{
    uint32_t b = guest_arg(1);
    mat4_multiply_affine_sse(GUEST(Mat4, g_ecx), GUEST(Mat4, guest_arg(0)), GUEST(Mat4, b));
    g_eax = b + 64;
    guest_return(8);
}

/* 0x001DF9B0: full 4x4 matrix product, out = a x b.  Each output row is
 * ((a[r][0] * b[0] + a[r][1] * b[1]) + a[r][2] * b[2]) + a[r][3] * b[3],
 * with four separate SSE addition passes.  All rows are formed before any
 * output store, so an overlapping output and input has the same behavior. */
static void mat4_multiply_full(Mat4 *out, const Mat4 *a, const Mat4 *b)
{
    Mat4 result;
    for (int r = 0; r < 4; r++) {
        float term[4][4], sum[4];
        for (int k = 0; k < 4; k++)
            for (int c = 0; c < 4; c++)
                term[k][c] = a->m[r][k] * b->m[k][c];
        for (int c = 0; c < 4; c++)
            sum[c] = term[0][c] + term[1][c];
        for (int c = 0; c < 4; c++)
            sum[c] = sum[c] + term[2][c];
        for (int c = 0; c < 4; c++)
            sum[c] = sum[c] + term[3][c];
        for (int c = 0; c < 4; c++)
            result.m[r][c] = sum[c];
    }
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            out->m[r][c] = result.m[r][c];
}

void matrix_glue_multiply_full(void)
{
    const uint32_t out = guest_arg(0), a = guest_arg(1), b = guest_arg(2);
    mat4_multiply_full(GUEST(Mat4, out), GUEST(const Mat4, a), GUEST(const Mat4, b));
    g_eax = a;
    guest_return(12);
}

int matrix_writes_multiply_full(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(Mat4));
}

/* 0x0014358B: cdecl (out, a, b), with the same four SSE addition passes
 * and row-major stores as the full matrix product. All inputs are read
 * before the first output store, so overlapping matrices keep that order. */
void matrix_glue_multiply_sse_entry(void)
{
    const uint32_t out = guest_arg(0), a = guest_arg(1), b = guest_arg(2);
    mat4_multiply_full(GUEST(Mat4, out), GUEST(const Mat4, a), GUEST(const Mat4, b));
    g_eax = out;
    guest_return(12);
}

int matrix_writes_multiply_sse_entry(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(Mat4));
}

/* 0x000B8690: the 3x4 rotation part of unit quaternion q (x87). The same
 * terms as quat_to_mat4 but computed on the x87: doubled components first,
 * the nine products stored as floats, w products kept on the FPU stack; the
 * fourth column is written as integer zero. The q argument's stack slot is
 * scratch and is left holding 2z (the shadow harness compares it). eax = 0. */
static void quat_to_mat3x4(float *out, const Quat *q, float *arg_slot)
{
    double x2 = x87_round((double)q->x + q->x);
    double y2 = x87_round((double)q->y + q->y);
    double z2;
    float xx, xy, xz, yy, yz, zz, wx;
    double wy, wz;

    *arg_slot = (float)x87_round((double)q->z + q->z);
    z2 = *arg_slot;
    xx = (float)x87_mul(x2, q->x);
    xy = (float)x87_mul(y2, q->x);
    xz = (float)x87_mul(z2, q->x);
    yy = (float)x87_mul(y2, q->y);
    yz = (float)x87_mul(z2, q->y);
    zz = (float)x87_mul(z2, q->z);
    wx = (float)x87_mul(x2, q->w);
    wy = x87_mul(y2, q->w);
    wz = x87_mul(z2, q->w);

    out[0]  = (float)x87_round(1.0 - x87_round((double)zz + yy));
    out[1]  = (float)x87_add(xy, wz);
    out[2]  = (float)x87_sub(xz, wy);
    out[3]  = 0.0f;
    out[4]  = (float)x87_sub(xy, wz);
    out[5]  = (float)x87_round(1.0 - x87_round((double)zz + xx));
    out[6]  = (float)x87_round((double)wx + yz);
    out[7]  = 0.0f;
    out[8]  = (float)x87_add(wy, xz);
    out[9]  = (float)x87_round((double)yz - wx);
    out[10] = (float)x87_round(1.0 - x87_round((double)yy + xx));
    out[11] = 0.0f;
}

void matrix_glue_quat_to_mat3x4(void)
{
    quat_to_mat3x4(GUEST(float, g_ecx), GUEST(Quat, guest_arg(0)), GUEST(float, g_esp + 4));
    g_eax = 0;
    guest_return(4);
}

int matrix_writes_mat3x4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 48; return 1; }

/* Store all four lanes, as a movaps does. */
static void store4(Quat *o, const float v[4]) { o->x = v[0]; o->y = v[1]; o->z = v[2]; o->w = v[3]; }

/* 0x000C0BF0: out = a (x) b, the Hamilton product, aligned SSE plus one x87
 * step for w:
 *   out.xyz = (a x b + a.w b) + b.w a,   out.w = a.w b.w - a.xyz . b.xyz
 * out receives the vector sum after each of its three terms (all four lanes,
 * the w lane holding a scratch value), and every later term re-reads a and b
 * from memory, so in-place calls see the partial results -- kept. this = out,
 * arguments a then b; eax is left = b. */
static void quat_multiply_sse(Quat *out, const Quat *a, const Quat *b)
{
    float v[4], s;
    {
        float av[4] = { a->x, a->y, a->z, a->w }, bv[4] = { b->x, b->y, b->z, b->w };
        /* a.yzxw * b.zxyw - a.zxyw * b.yzxw; lane 3 is a.w b.w - a.w b.w */
        v[0] = av[1] * bv[2] - av[2] * bv[1];
        v[1] = av[2] * bv[0] - av[0] * bv[2];
        v[2] = av[0] * bv[1] - av[1] * bv[0];
        v[3] = av[3] * bv[3] - av[3] * bv[3];
    }
    store4(out, v);
    {
        float bv[4] = { b->x, b->y, b->z, b->w };
        s = a->w;
        for (int i = 0; i < 4; i++) v[i] = v[i] + s * bv[i];
    }
    store4(out, v);
    {
        float av[4];
        s = b->w;
        av[0] = a->x; av[1] = a->y; av[2] = a->z; av[3] = a->w;
        for (int i = 0; i < 4; i++) v[i] = v[i] + s * av[i];
    }
    store4(out, v);
    {
        double ww = x87_round((double)a->w * b->w);
        float bx = b->x, by = b->y, bz = b->z, ax = a->x, ay = a->y, az = a->z;
        float dot = (ay * by + ax * bx) + az * bz;
        out->w = (float)x87_sub(ww, dot);
    }
}

void matrix_glue_quat_multiply_sse(void)
{
    uint32_t b = guest_arg(1);
    quat_multiply_sse(GUEST(Quat, g_ecx), GUEST(Quat, guest_arg(0)), GUEST(Quat, b));
    g_eax = b;
    guest_return(8);
}

/* 0x000C0DB0: rotate v by unit quaternion q, aligned SSE with x87 scalars:
 *   out = (2w^2 - 1) v + 2 (q.v) q + 2w (q x v)
 * all four lanes (out.w = (2w^2 - 1) v.w + 2w * 0). v and q.w are read
 * first; out receives the first term before q is read again, so out == q
 * sees it -- kept. this = out, arguments q then v; eax is left = q. */
static void vec3_rotate_by_quat_sse(Quat *out, const Quat *q, const Quat *vp)
{
    float v[4] = { vp->x, vp->y, vp->z, vp->w };
    double w = q->w;
    float k = (float)x87_round(x87_round(x87_mul(w, w) * 2.0) - 1.0);
    float t[4], qv[4], dot, dot2, w2;

    for (int i = 0; i < 4; i++) t[i] = k * v[i];
    store4(out, t);

    qv[0] = q->x; qv[1] = q->y; qv[2] = q->z; qv[3] = 0.0f;
    dot = (qv[1] * v[1] + qv[0] * v[0]) + qv[2] * v[2];
    dot2 = (float)x87_round((double)dot * 2.0);
    w2 = (float)x87_mul(w, 2.0);
    {
        float c[4];
        /* q.yzxw * v.zxyw - q.zxyw * v.yzxw (q.w lane is 0 here) */
        c[0] = qv[1] * v[2] - qv[2] * v[1];
        c[1] = qv[2] * v[0] - qv[0] * v[2];
        c[2] = qv[0] * v[1] - qv[1] * v[0];
        c[3] = qv[3] * v[3] - qv[3] * v[3];
        for (int i = 0; i < 4; i++)
            t[i] = (t[i] + dot2 * qv[i]) + w2 * c[i];
    }
    store4(out, t);
}

void matrix_glue_rotate_by_quat_sse(void)
{
    uint32_t q = guest_arg(0);
    vec3_rotate_by_quat_sse(GUEST(Quat, g_ecx), GUEST(Quat, q), GUEST(Quat, guest_arg(1)));
    g_eax = q;
    guest_return(8);
}

/* Transform an indexed array of elements.  A selector of -1 copies an element;
 * any other signed selector chooses a second element for the difference and
 * quaternion transform. */
#define INDEXED_SHAPE_XOR_VA 0x00230E30u

typedef struct { Quat first, second; } IndexedShapeElement;
typedef struct {
    uint8_t header[8];
    uint32_t table_owner;
    uint32_t destination;
    int32_t count;
} IndexedShapeDescriptor;
typedef struct { uint32_t elements; } IndexedShapeSource;
typedef struct { uint8_t header[8]; uint32_t table; } IndexedShapeTableOwner;

static void shape_xor_quat(Quat *out, const Quat *a, const Quat *mask)
{
    uint32_t av[4], mv[4], ov[4];
    memcpy(av, a, sizeof av);
    memcpy(mv, mask, sizeof mv);
    for (int i = 0; i < 4; i++) ov[i] = av[i] ^ mv[i];
    memcpy(out, ov, sizeof ov);
}

static void shape_copy_element(IndexedShapeElement *out, const IndexedShapeElement *in)
{
    Quat tmp;
    memcpy(&tmp, &in->first, sizeof tmp);
    memcpy(&out->first, &tmp, sizeof tmp);
    memcpy(&tmp, &in->second, sizeof tmp);
    memcpy(&out->second, &tmp, sizeof tmp);
}

static IndexedShapeElement *shape_element_at(uint32_t source, int32_t index)
{
    return GUEST(IndexedShapeElement,
                 source + (uint32_t)(index * (int32_t)sizeof(IndexedShapeElement)));
}

static void shape_transform_element(IndexedShapeElement *out,
                                    const IndexedShapeElement *in,
                                    const IndexedShapeElement *ref)
{
    Quat current = in->first, indexed = ref->first;
    float difference[4] = {
        current.x - indexed.x, current.y - indexed.y,
        current.z - indexed.z, current.w - indexed.w
    };
    store4(&out->first, difference);

    /* The temporary is made after the difference store.  Its xyz lanes are
     * XORed with the game constant; its w lane keeps the referenced value. */
    Quat q;
    shape_xor_quat(&q, &ref->second, GUEST(Quat, INDEXED_SHAPE_XOR_VA));
    memcpy(&q.w, &ref->second.w, sizeof q.w);
    vec3_rotate_by_quat_sse(&out->first, &q, &out->first);
    quat_multiply_sse(&out->second, &q, &in->second);
}

static uint32_t indexed_shape_transform(uint32_t self, uint32_t arg_slot)
{
    IndexedShapeDescriptor *desc = GUEST(IndexedShapeDescriptor, self);
    int32_t count = desc->count;
    if (count <= 0) return (uint32_t)count;

    uint32_t index = 0;
    do {
        /* Reload the descriptor inputs on every pass, as the original does. */
        IndexedShapeSource *source = GUEST(IndexedShapeSource, GUEST_U32(arg_slot));
        uint32_t source_va = source->elements;
        IndexedShapeElement *elements = GUEST(IndexedShapeElement, source_va);
        IndexedShapeTableOwner *owner = GUEST(IndexedShapeTableOwner, desc->table_owner);
        /* The selector table is guest memory, not a C object with a flexible
         * array (which Clang rejects when the struct has no named member). */
        int16_t selector = *GUEST(int16_t,
                                  owner->table + index * (uint32_t)sizeof(int16_t));
        IndexedShapeElement *out = GUEST(IndexedShapeElement, desc->destination);
        out = &out[index];
        if (selector == -1)
            shape_copy_element(out, &elements[index]);
        else
            shape_transform_element(out, &elements[index], shape_element_at(source_va, selector));
        index++;
        count = desc->count;
    } while ((int32_t)index < count);
    return (uint32_t)count;
}

void matrix_glue_indexed_shape_transform(void)
{
    uint32_t result = indexed_shape_transform(g_ecx, g_esp + 4u);
    g_eax = result;
    guest_return(4);
}

int matrix_writes_indexed_shape_transform(GuestRange *out, int max)
{
    IndexedShapeDescriptor *desc = GUEST(IndexedShapeDescriptor, g_ecx);
    if (desc->count <= 0) return 0;
    return add_write_range(out, max, 0, desc->destination,
                           (uint32_t)desc->count * sizeof(IndexedShapeElement));
}

/* Copy the fields of a shape record into the destination's permuted layout.
 * The field meanings are not yet known; the layout is kept exactly as the game
 * uses it. */
typedef struct {
    uint8_t unknown_0x00[0x10];
    Quat first, second, third, fourth, fifth, sixth;
    uint32_t tail[6];
} ShapeCopySource;
typedef struct {
    uint8_t unknown_0x00[0x20];
    Quat first, second, third, fourth, fifth, sixth;
    uint32_t tail[6];
} ShapeCopyDestination;

static void shape_copy_vector(Quat *dst, const Quat *src)
{
    uint32_t lanes[4];
    memcpy(lanes, src, sizeof lanes);
    memcpy(dst, lanes, sizeof lanes);
}

static uint32_t copy_shape_fields(uint32_t self, uint32_t source_va)
{
    ShapeCopyDestination *dst = GUEST(ShapeCopyDestination, self);
    const ShapeCopySource *src = GUEST(const ShapeCopySource, source_va);
    shape_copy_vector(&dst->first, &src->first);
    shape_copy_vector(&dst->fourth, &src->second);
    shape_copy_vector(&dst->third, &src->fifth);
    shape_copy_vector(&dst->sixth, &src->sixth);
    shape_copy_vector(&dst->second, &src->third);
    shape_copy_vector(&dst->fifth, &src->fourth);
    volatile uint32_t *dst_tail = dst->tail;
    const volatile uint32_t *src_tail = src->tail;
    for (int i = 0; i < 5; i++) dst_tail[i] = src_tail[i];
    uint32_t result = src_tail[5];
    dst_tail[5] = result;
    return result;
}

void matrix_glue_copy_shape_fields(void)
{
    uint32_t result = copy_shape_fields(g_ecx, guest_arg(0));
    g_eax = result;
    guest_return(4);
}

int matrix_writes_copy_shape_fields(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + offsetof(ShapeCopyDestination, first),
                           sizeof(ShapeCopyDestination) - offsetof(ShapeCopyDestination, first));
}

/* 0x000C7FF0: out = b * inverse(a) for a rigid a (orthonormal 3x3 plus a
 * translation row), aligned SSE. The 3x3 part of a is transposed into
 * registers first, as columns C0..C2 whose fourth lane repeats row 2
 * (C_c = {a0[c], a1[c], a2[c], a2[c]}); every row of out is then
 * (C0 b.x + C1 b.y) + C2 b.z for the matching row of b. Afterwards a is read
 * AGAIN from memory -- out == a sees the new rows -- and row 3 of out has the
 * translation rotated the same way subtracted. this = out, arguments a then
 * b; eax is left = b + 64. */
static void columns3(float c[3][4], const Mat4 *a)
{
    for (int k = 0; k < 3; k++) {
        c[k][0] = a->m[0][k];
        c[k][1] = a->m[1][k];
        c[k][2] = a->m[2][k];
        c[k][3] = a->m[2][k];
    }
}

static void mat4_multiply_inverse_rigid_sse(Mat4 *out, const Mat4 *a, const Mat4 *b)
{
    float col[3][4], row[4], t[3];
    columns3(col, a);
    for (int r = 0; r < 4; r++) {
        float bx = b->m[r][0], by = b->m[r][1], bz = b->m[r][2];
        for (int c = 0; c < 4; c++)
            row[c] = (col[0][c] * bx + col[1][c] * by) + col[2][c] * bz;
        for (int c = 0; c < 4; c++)
            out->m[r][c] = row[c];
    }
    columns3(col, a);                    /* reloaded */
    t[0] = a->m[3][0]; t[1] = a->m[3][1]; t[2] = a->m[3][2];
    for (int c = 0; c < 4; c++)
        row[c] = out->m[3][c] - ((col[0][c] * t[0] + col[1][c] * t[1]) + col[2][c] * t[2]);
    for (int c = 0; c < 4; c++)
        out->m[3][c] = row[c];
}

void matrix_glue_multiply_inverse_rigid_sse(void)
{
    uint32_t b = guest_arg(1);
    mat4_multiply_inverse_rigid_sse(GUEST(Mat4, g_ecx), GUEST(Mat4, guest_arg(0)), GUEST(Mat4, b));
    g_eax = b + 64;
    guest_return(8);
}

/* 0x000C0A60: the velocity of a point on a rigid body, aligned SSE:
 *   out = v + w x (p - c)
 * (centre c at +0x70, angular velocity w at +0x50, linear velocity v at
 * +0x40; all four lanes). out receives w x d first, then the sum; v is read
 * after that first store. Arguments p then out; returns out. */
static void point_velocity(const RigidBody *body, const Quat *p, Quat *out)
{
    const Quat *c = (const Quat *)body->centre, *w = (const Quat *)body->angular_velocity, *v;
    float d[4] = { p->x - c->x, p->y - c->y, p->z - c->z, p->w - c->w };
    float wv[4] = { w->x, w->y, w->z, w->w }, r[4];
    r[0] = wv[1] * d[2] - wv[2] * d[1];
    r[1] = wv[2] * d[0] - wv[0] * d[2];
    r[2] = wv[0] * d[1] - wv[1] * d[0];
    r[3] = wv[3] * d[3] - wv[3] * d[3];
    store4(out, r);
    v = (const Quat *)body->linear_velocity;
    r[0] = r[0] + v->x; r[1] = r[1] + v->y; r[2] = r[2] + v->z; r[3] = r[3] + v->w;
    store4(out, r);
}

void matrix_glue_point_velocity(void)
{
    uint32_t out = guest_arg(1);
    point_velocity(GUEST(RigidBody, g_ecx), GUEST(Quat, guest_arg(0)), GUEST(Quat, out));
    g_eax = out;
    guest_return(8);
}

int matrix_writes_arg1_vec4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(1); out[0].len = 16; return 1; }

/* 0x000B7870: the point of segment [a, b] closest to p, aligned SSE with x87
 * compares:  t = (p - a).(b - a), clamped: t <= 0 gives a, t >= |b - a|^2
 * gives b, otherwise a + (t / |b - a|^2)(b - a) (all four lanes). A NaN t
 * takes the interpolating path. Arguments p, a, b, out (stdcall).
 *
 * eax is what the original leaves: out when the result is b, otherwise the
 * x87 status word (fnstsw ax) over the upper half of a stack address; the
 * x87 condition codes are left as its last compare set them. */
static uint32_t closest_point_on_segment(const Quat *pp, const Quat *ap, const Quat *bp,
                                         uint32_t out_va, uint32_t frame_hi)
{
    Quat *out = GUEST(Quat, out_va);
    float p[4] = { pp->x, pp->y, pp->z, pp->w }, a[4] = { ap->x, ap->y, ap->z, ap->w };
    float b[4] = { bp->x, bp->y, bp->z, bp->w }, d[4], e[4], r[4], neg_t, len2;
    for (int i = 0; i < 4; i++) { d[i] = b[i] - a[i]; e[i] = a[i] - p[i]; }
    neg_t = -((d[1] * e[1] + d[0] * e[0]) + d[2] * e[2]);   /* -(a - p).d = (p - a).d */
    len2 = (d[1] * d[1] + d[0] * d[0]) + d[2] * d[2];

    {
        uint16_t cc = x87_compare(neg_t, 0.0);
        if ((cc & (X87_C0 | X87_C3)) && !(cc & X87_C2)) {   /* less or equal: not past a */
            store4(out, a);
            return frame_hi | x87_status_word();
        }
    }
    if (!(x87_compare(neg_t, len2) & X87_C0)) {  /* t >= |d|^2 */
        store4(out, b);
        return out_va;
    }
    {
        float s = (float)x87_round((double)neg_t / len2);
        for (int i = 0; i < 4; i++) r[i] = a[i] + s * d[i];
        store4(out, r);
        return frame_hi | x87_status_word();
    }
}

void matrix_glue_closest_point_on_segment(void)
{
    /* push ebp; and esp, -16; sub esp, 16; lea eax, [esp + 8] */
    uint32_t frame = (((g_esp - 4) & ~15u) - 16 + 8) & 0xFFFF0000u;
    g_eax = closest_point_on_segment(GUEST(Quat, guest_arg(0)), GUEST(Quat, guest_arg(1)),
                                     GUEST(Quat, guest_arg(2)), guest_arg(3), frame);
    guest_return(16);
}

int matrix_writes_arg3_vec4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(3); out[0].len = 16; return 1; }

/* SSE maxps / minps per lane: the first operand when the comparison holds,
 * else the second (so a NaN in either gives the second). */
static float sse_max(float a, float b) { return a > b ? a : b; }
static float sse_min(float a, float b) { return a < b ? a : b; }

/* 0x000B79A0: the world-space box around a capsule: its two end points
 * (+0x10, +0x20) through matrix M, each lane (row0 x + row1 y) + (row2 z +
 * row3); then min - r and max + r with r = extra + radius (+0x0C, one x87
 * add). out = {min, max}; max is stored, then min, then max is read back and
 * widened. Arguments M, extra, out; returns out. */
typedef struct {
    uint8_t unknown_0x00[0x0C];
    float   radius;              /* +0x0C */
    Quat    end[2];              /* +0x10, +0x20 */
} Capsule;
_Static_assert(offsetof(Capsule, radius) == 0x0C, "Capsule layout");
_Static_assert(offsetof(Capsule, end) == 0x10, "Capsule layout");

typedef struct { Quat min, max; } Bounds4;

static void capsule_world_bounds(const Capsule *cap, const Mat4 *M, float extra, Bounds4 *bounds)
{
    float r = (float)x87_round((double)extra + cap->radius);
    float pt[2][4], lo[4], hi[4];
    Quat *out = &bounds->min, *out_hi = &bounds->max;
    for (int k = 0; k < 2; k++) {
        const Quat *e = &cap->end[k];
        float x = e->x, y = e->y, z = e->z;
        for (int c = 0; c < 4; c++)
            pt[k][c] = (M->m[0][c] * x + M->m[1][c] * y) + (M->m[2][c] * z + M->m[3][c]);
    }
    for (int c = 0; c < 4; c++) {
        hi[c] = sse_max(pt[0][c], pt[1][c]);
        lo[c] = sse_min(pt[0][c], pt[1][c]) - r;
    }
    store4(out_hi, hi);
    store4(out, lo);
    hi[0] = out_hi->x + r; hi[1] = out_hi->y + r; hi[2] = out_hi->z + r; hi[3] = out_hi->w + r;
    store4(out_hi, hi);
}

void matrix_glue_capsule_world_bounds(void)
{
    uint32_t out = guest_arg(2);
    capsule_world_bounds(GUEST(Capsule, g_ecx), GUEST(Mat4, guest_arg(0)), *GUEST(float, g_esp + 8),
                         GUEST(Bounds4, out));
    g_eax = out;
    guest_return(12);
}

/* 0x001A65D0: the same capsule's world bounds, by the variant helper
 * 0x001A6380 (not readable yet): it gets the matrix, the two end points and
 * the margin and fills the 32-byte result. Arguments M, extra, out; returns
 * what the helper returns.
 *   margin = extra + cap->radius   (x87 add, stored as a float) */
static uint32_t capsule_world_bounds_variant(uint32_t cap_va, uint32_t matrix_va, float extra,
                                             uint32_t out_va)
{
    const Capsule *cap = GUEST(const Capsule, cap_va);
    float margin = (float)x87_add(extra, cap->radius);
    uint32_t margin_bits;
    uint32_t args[5];
    memcpy(&margin_bits, &margin, sizeof margin_bits);
    args[0] = matrix_va;
    args[1] = cap_va + offsetof(Capsule, end[0]);
    args[2] = cap_va + offsetof(Capsule, end[1]);
    args[3] = margin_bits;
    args[4] = out_va;
    return guest_call(0x001A6380u, args[1], args[2], 5, args);
}

void matrix_glue_capsule_world_bounds_variant(void)
{
    uint32_t extra_bits = guest_arg(1);
    float extra;
    memcpy(&extra, &extra_bits, sizeof extra);
    g_eax = capsule_world_bounds_variant(g_ecx, guest_arg(0), extra, guest_arg(2));
    guest_return(12);
}

int matrix_writes_arg2_box(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(2); out[0].len = 32; return 1; }

/* 0x000B70E0: a box's support vertex in direction v: the half extents
 * (+0x10) with the sign of each of v's lanes (sign bits xor-ed in), and the
 * fourth word replaced by the vertex index -- the resulting sign bits of
 * x, y, z -- or-ed with 0x3F000000. out first receives the plain half
 * extents. Arguments v, out; returns out. */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    float    margin;             /* +0x0C  added to the bounds' radius */
    uint32_t half_extents[4];    /* +0x10  floats, handled as bits here */
} Box;
_Static_assert(offsetof(Box, margin) == 0x0C, "Box layout");
_Static_assert(offsetof(Box, half_extents) == 0x10, "Box layout");

static void box_support_vertex(const Box *box, const uint32_t *v, uint32_t *out)
{
    const uint32_t *h = box->half_extents;
    uint32_t r[4], mask = 0;
    for (int i = 0; i < 4; i++) out[i] = h[i];
    for (int i = 0; i < 4; i++) {
        r[i] = out[i] ^ (v[i] & 0x80000000u);   /* andps with the sign mask, xorps */
        mask |= (r[i] >> 31) << i;               /* movmskps */
    }
    r[3] = (mask & 7) | 0x3F000000u;
    for (int i = 0; i < 4; i++) out[i] = r[i];
}

void matrix_glue_box_support_vertex(void)
{
    uint32_t out = guest_arg(1);
    box_support_vertex(GUEST(Box, g_ecx), GUEST(uint32_t, guest_arg(0)), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(8);
}

/* 0x000B6FF0: oriented-box bounds from one extents vector and four matrix
 * rows.  Each product has its sign bit cleared; the margin is added to the
 * third product.  The first result half is sign-flipped and stored before
 * the translation row is added to both halves.  The later loads are
 * deliberate: an output overlapping an input observes those stores. */
typedef struct { float v[4]; } BoundsVector;
typedef struct { BoundsVector row[4]; } BoundsMatrix;
typedef struct { BoundsVector low, high; } BoundsOutput;
_Static_assert(offsetof(BoundsMatrix, row[2]) == 0x20, "BoundsMatrix layout");
_Static_assert(offsetof(BoundsOutput, high) == 0x10, "BoundsOutput layout");
#define BOUNDS_ABS_MASK_VA 0x00230E40u
#define BOUNDS_SIGN_MASK_VA 0x00230E30u

static void bounds_mul_abs(BoundsVector *out, float scalar,
                           const BoundsVector *value, const Vec4Bits *mask)
{
    for (int i = 0; i < 4; i++) {
        float product = scalar * value->v[i];
        uint32_t bits;
        memcpy(&bits, &product, sizeof bits);
        bits &= mask->v[i];
        memcpy(&out->v[i], &bits, sizeof bits);
    }
}

static void bounds_add_scalar(BoundsVector *v, float value)
{
    for (int i = 0; i < 4; i++) v->v[i] = v->v[i] + value;
}

static void bounds_sum(BoundsVector *out, const BoundsVector *x,
                       const BoundsVector *y, const BoundsVector *z)
{
    for (int i = 0; i < 4; i++) out->v[i] = (x->v[i] + y->v[i]) + z->v[i];
}

static void bounds_add(BoundsVector *out, const BoundsVector *a,
                       const BoundsVector *b)
{
    BoundsVector result;
    for (int i = 0; i < 4; i++) result.v[i] = a->v[i] + b->v[i];
    *out = result;
}

static void box_bounds_vectors(BoundsOutput *out, const BoundsMatrix *matrix,
                               const BoundsVector *extents, float margin)
{
    BoundsVector a = *extents, x, y, z, sum;
    const Vec4Bits *abs_mask = GUEST(const Vec4Bits, BOUNDS_ABS_MASK_VA);
    bounds_mul_abs(&z, a.v[2], &matrix->row[2], abs_mask);
    bounds_add_scalar(&z, margin);
    bounds_mul_abs(&y, a.v[1], &matrix->row[1], abs_mask);
    bounds_mul_abs(&x, a.v[0], &matrix->row[0], abs_mask);
    bounds_sum(&sum, &x, &y, &z);

    memcpy(&out->high, &sum, sizeof sum);
    const Vec4Bits *sign_mask = GUEST(const Vec4Bits, BOUNDS_SIGN_MASK_VA);
    Vec4Bits bits;
    memcpy(&bits, &sum, sizeof bits);
    for (int i = 0; i < 4; i++) bits.v[i] ^= sign_mask->v[i];
    memcpy(&out->low, &bits, sizeof bits);

    BoundsVector d = matrix->row[3];
    bounds_add(&sum, &out->high, &d);
    memcpy(&out->high, &sum, sizeof sum);
    d = matrix->row[3];
    bounds_add(&sum, &out->low, &d);
    memcpy(&out->low, &sum, sizeof sum);
}

void matrix_glue_box_bounds_vectors(void)
{
    uint32_t matrix = guest_arg(0), vectors = guest_arg(1);
    uint32_t margin_bits = guest_arg(2), out = guest_arg(3);
    float margin;
    memcpy(&margin, &margin_bits, sizeof margin);
    box_bounds_vectors(GUEST(BoundsOutput, out), GUEST(const BoundsMatrix, matrix),
                       GUEST(const BoundsVector, vectors), margin);
    g_eax = out;
    guest_return(0);
}

int matrix_writes_box_bounds_vectors(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(3), sizeof(BoundsOutput));
}

/* 0x000B70B0: a box's bounds in world space for the transform `matrix`: the
 * box's half extents and a margin (the caller's extra + the box's own margin)
 * go to the oriented-box bounds routine 0x000B6FF0, which fills the 32-byte
 * result `out`. Arguments matrix, extra, out; returns out (from the callee).
 *   margin = extra + box->margin   (x87 add, stored as a float) */
static uint32_t box_world_bounds(uint32_t box_va, uint32_t matrix_va, float extra, uint32_t out_va)
{
    const Box *box = GUEST(const Box, box_va);
    float margin = (float)x87_add(extra, box->margin);
    uint32_t margin_bits;
    uint32_t args[4];
    memcpy(&margin_bits, &margin, sizeof margin_bits);
    args[0] = matrix_va;
    args[1] = box_va + offsetof(Box, half_extents);
    args[2] = margin_bits;
    args[3] = out_va;
    return guest_thiscall(0x000B6FF0u, matrix_va, 4, args);
}

void matrix_glue_box_world_bounds(void)
{
    uint32_t extra_bits = guest_arg(1);
    float extra;
    memcpy(&extra, &extra_bits, sizeof extra);
    g_eax = box_world_bounds(g_ecx, guest_arg(0), extra, guest_arg(2));
    guest_return(12);
}

/* 0x00093310: a bounding sphere {centre, radius} through matrix M: the
 * centre with vec3_transform_point, the radius times the length of M's
 * first row, sqrt((m00^2 + m01^2) + m02^2) on the x87 (the scale of a
 * uniformly scaled rotation). Built in a temporary and copied to out
 * (ecx); sphere in edx, M as the argument; returns out. */
static void sphere_transform(float *out, const float *sphere, const Mat4 *M)
{
    double x = M->m[0][0], y = M->m[0][1], z = M->m[0][2];
    float len2 = (float)x87_round(x87_round(x87_mul(x, x) + x87_mul(y, y)) + x87_mul(z, z));
    double s = x87_round(sqrt((double)len2));                 /* scalar_sqrt */
    Vec3 c;
    float r = (float)x87_mul(s, sphere[3]);
    vec3_transform_point(&c, (const Vec3 *)sphere, M);
    out[0] = c.x; out[3] = r; out[1] = c.y; out[2] = c.z;
}

void matrix_glue_sphere_transform(void)
{
    sphere_transform(GUEST(float, g_ecx), GUEST(float, g_edx), GUEST(Mat4, guest_arg(0)));
    g_eax = g_ecx;
    guest_return(4);
}

/* 0x00167EA0: a 4x4 transform from a triangle and a vector (SSE, four lanes at a
 * time; lane 3 is carried along too). With the corners P0, P1, P2:
 *   e0 = P2 - P1, e1 = P0 - P2, e2 = P1 - P0
 *   n  = scale * (e0 x e1)                               stored to `normal_out`
 *   rows 0..2 of the result = (b.x * e0) x n, (b.y * e1) x n, (b.z * e2) x n,
 *   the 3x3 block then transposed, the translation column set from n.xyz, row 3 zero,
 *   and m[3][0] = -(b.k * b.x) (x87, rounded) -- the rest of row 3 stays zero.
 * (a x b)[i] = a[i+1] b[i+2] - a[i+2] b[i+1], the lane 3 term a.w b.w - a.w b.w.
 * The original reads the vector again after it has stored n (kept). Returns the
 * matrix. */
typedef struct { float v[4]; } Lanes4;
typedef struct { Lanes4 corner[3]; } TriangleCorners;
typedef struct { float dir[3]; float scale; float k; } TriangleVector;
typedef struct { Lanes4 row[4]; } Lanes4x4;

static Lanes4 lanes4_sub(Lanes4 a, Lanes4 b)
{
    Lanes4 r;
    for (int i = 0; i < 4; i++)
        r.v[i] = a.v[i] - b.v[i];
    return r;
}

static Lanes4 lanes4_scale(float s, Lanes4 a)
{
    Lanes4 r;
    for (int i = 0; i < 4; i++)
        r.v[i] = s * a.v[i];
    return r;
}

static Lanes4 lanes4_cross(Lanes4 a, Lanes4 b)
{
    Lanes4 r;
    for (int i = 0; i < 3; i++)
        r.v[i] = a.v[(i + 1) % 3] * b.v[(i + 2) % 3] - a.v[(i + 2) % 3] * b.v[(i + 1) % 3];
    r.v[3] = a.v[3] * b.v[3] - a.v[3] * b.v[3];
    return r;
}

static void triangle_basis_matrix(const TriangleCorners *tri, const TriangleVector *b,
                                  Lanes4x4 *m, Lanes4 *normal_out)
{
    Lanes4 e[3], t[3], n;
    float scale = b->scale;
    e[0] = lanes4_sub(tri->corner[2], tri->corner[1]);
    e[1] = lanes4_sub(tri->corner[0], tri->corner[2]);
    e[2] = lanes4_sub(tri->corner[1], tri->corner[0]);
    n = lanes4_scale(scale, lanes4_cross(e[0], e[1]));
    *normal_out = n;
    for (int i = 0; i < 3; i++) {
        t[i] = lanes4_scale(b->dir[i], e[i]);
        m->row[i] = lanes4_cross(t[i], n);
    }
    for (int r = 0; r < 3; r++)            /* transpose the 3x3 block through the x87 (exact) */
        for (int c = r + 1; c < 3; c++) {
            float upper = m->row[r].v[c], lower = m->row[c].v[r];
            m->row[r].v[c] = x87_float_copy(lower);
            m->row[c].v[r] = upper;
        }
    for (int r = 0; r < 3; r++)
        m->row[r].v[3] = normal_out->v[r];
    for (int i = 0; i < 4; i++)
        m->row[3].v[i] = 0.0f;
    m->row[3].v[0] = (float)-x87_mul(b->k, b->dir[0]);
}

void matrix_glue_triangle_basis_matrix(void)
{
    uint32_t out = guest_arg(2);
    triangle_basis_matrix(GUEST(const TriangleCorners, guest_arg(0)), GUEST(const TriangleVector, guest_arg(1)),
                          GUEST(Lanes4x4, out), GUEST(Lanes4, guest_arg(3)));
    g_eax = out;
    guest_return(0);
}

int matrix_writes_triangle_basis_matrix(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(2), sizeof(Lanes4x4));
    return add_write_range(out, max, n, guest_arg(3), sizeof(Lanes4));
}

/* 0x00167AB0: the closest point to p on the segment from q to r (SSE, four lanes;
 * the x87 does the compares and the division). With d = r - q:
 *   a = -(d . (q - p)),  b = d . d,   dot = d.z e.z + (d.y e.y + d.x e.x)
 * a at or below the threshold at 0x00225C20 (ordered): the point is q, answer 8;
 * else a >= b (not a < b, and not unordered): the point is q + d, answer 4;
 * else q + (a / b) * d, answer 0. */
#define SEGMENT_START_THRESHOLD_VA 0x00225C20u
enum { SEGMENT_AT_INTERIOR = 0, SEGMENT_AT_END = 4, SEGMENT_AT_START = 8 };

static float lanes4_dot3(Lanes4 a, Lanes4 b)
{
    float p[3];
    for (int i = 0; i < 3; i++)
        p[i] = a.v[i] * b.v[i];
    return p[2] + (p[1] + p[0]);
}

static int segment_closest_point(const Lanes4 *p, const Lanes4 *q, const Lanes4 *r, Lanes4 *out)
{
    Lanes4 d = lanes4_sub(*r, *q), e = lanes4_sub(*q, *p), result;
    float a = -lanes4_dot3(d, e), b = lanes4_dot3(d, d);
    uint16_t cc = x87_compare(a, *GUEST(const float, SEGMENT_START_THRESHOLD_VA));
    int where = SEGMENT_AT_INTERIOR;

    if (((cc & X87_C0) != 0) != ((cc & X87_C3) != 0)) {         /* a <= threshold, ordered */
        *out = *q;
        return SEGMENT_AT_START;
    }
    if (!(x87_compare(a, b) & X87_C0)) {                         /* a >= b */
        for (int i = 0; i < 4; i++)
            result.v[i] = q->v[i] + d.v[i];
        where = SEGMENT_AT_END;
    } else {
        Lanes4 along = lanes4_scale((float)x87_div(a, b), d);
        for (int i = 0; i < 4; i++)
            result.v[i] = q->v[i] + along.v[i];
    }
    *out = result;
    return where;
}

void matrix_glue_segment_closest_point(void)
{
    g_eax = (uint32_t)segment_closest_point(GUEST(const Lanes4, guest_arg(0)), GUEST(const Lanes4, guest_arg(1)),
                                            GUEST(const Lanes4, guest_arg(2)), GUEST(Lanes4, guest_arg(3)));
    guest_return(0);
}

int matrix_writes_segment_closest_point(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(3), sizeof(Lanes4));
}

/* 0x00171E80: narrow a parameter interval [lo, hi] by a plane. d = the plane's
 * direction . (V - origin), summed z, y, x in SSE. The checks are x87 compares:
 *   d <= lo, or unordered: lo = d + epsilon (0x0023A998) when that is above lo; code 2
 *   otherwise:             hi = d when d is below hi;                          code 1
 * Returns 4 when the interval has closed (not lo < hi), else the code. */
#define PLANE_EPSILON_VA 0x0023A998u
enum { INTERVAL_HI_CUT = 1, INTERVAL_LO_RAISED = 2, INTERVAL_CLOSED = 4 };

typedef struct {
    Lanes4   direction;          /* +0x00 */
    uint8_t  unknown_0x10[4];
    uint32_t origin;             /* +0x14 guest address of a Lanes4 */
} IntervalPlane;
_Static_assert(offsetof(IntervalPlane, origin) == 0x14, "IntervalPlane layout");

static int plane_narrow_interval(const IntervalPlane *pl, const Lanes4 *v, float *lo, float *hi)
{
    float d = lanes4_dot3(pl->direction, lanes4_sub(*v, *GUEST(const Lanes4, pl->origin)));
    int code;

    if (x87_compare(d, *lo) & (X87_C0 | X87_C3)) {
        double raised = x87_add(d, *GUEST(const float, PLANE_EPSILON_VA));
        if (!(x87_compare(raised, *lo) & (X87_C0 | X87_C3)))
            *lo = (float)raised;
        code = INTERVAL_LO_RAISED;
    } else {
        if ((x87_compare(d, *hi) & (X87_C0 | X87_C2)) == X87_C0)
            *hi = d;
        code = INTERVAL_HI_CUT;
    }
    return (x87_compare(*lo, *hi) & X87_C0) ? code : INTERVAL_CLOSED;
}

void matrix_glue_plane_narrow_interval(void)
{
    g_eax = (uint32_t)plane_narrow_interval(GUEST(const IntervalPlane, g_ecx), GUEST(const Lanes4, guest_arg(0)),
                                            GUEST(float, guest_arg(1)), GUEST(float, guest_arg(2)));
    guest_return(12);
}

int matrix_writes_plane_narrow_interval(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(1), sizeof(float));
    return add_write_range(out, max, n, guest_arg(2), sizeof(float));
}

/* 0x001A8760: is a point behind a plane? Sets the flag byte to 1 when
 * normal . (V - point) (summed z, y, x in SSE) is below the threshold at
 * 0x00240458, or is a NaN; else 0. The plane (normal, point on it) arrives in eax
 * and V on the stack; the flag byte is in ecx. Returns the flag's address. */
#define BEHIND_PLANE_LIMIT_VA 0x00240458u

typedef struct { Lanes4 normal; Lanes4 point; } PlanePoint;

static void point_behind_plane(uint8_t *flag, const PlanePoint *plane, const Lanes4 *v)
{
    float d = lanes4_dot3(lanes4_sub(*v, plane->point), plane->normal);
    *flag = (x87_compare(d, *GUEST(const float, BEHIND_PLANE_LIMIT_VA)) & X87_C0) ? 1 : 0;
}

void matrix_glue_point_behind_plane(void)
{
    point_behind_plane(GUEST(uint8_t, g_ecx), GUEST(const PlanePoint, g_eax), GUEST(const Lanes4, guest_arg(0)));
    g_eax = g_ecx;
    guest_return(0);
}

int matrix_writes_point_behind_plane(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 1); }

/* 0x000B8870 (x87, single precision): the unit quaternion of a rotation matrix.
 * Positive trace: s = sqrt(trace + 1), r = 0.5 / s, w = s * 0.5 and the vector
 * part is the antisymmetric differences times r. Otherwise the largest diagonal
 * element i is picked (j, k the next two, cyclic):
 *   s = sqrt(m[i][i] - (m[k][k] + m[j][j]) + 1), r = 0.5 / s
 *   q[i] = s * 0.5, w = (m[j][k] - m[k][j]) * r,
 *   q[j] = (m[j][i] + m[i][j]) * r, q[k] = (m[k][i] + m[i][k]) * r
 * Every x87 operation is rounded to single precision. */
#define QUAT_ZERO_VA 0x00225C20u     /* 0.0f */
#define QUAT_ONE_VA  0x00225C28u     /* 1.0f */
#define QUAT_HALF_VA 0x00225C3Cu     /* 0.5f */

static void quat_from_rotation_matrix(float q[4], const Mat4 *M)
{
    const float (*m)[4] = M->m;
    const double one = *GUEST(const float, QUAT_ONE_VA), half = *GUEST(const float, QUAT_HALF_VA);
    double trace = x87_add(x87_add(m[1][1], m[0][0]), m[2][2]);

    if (trace > *GUEST(const float, QUAT_ZERO_VA)) {
        double s = x87_round(sqrt(x87_add(trace, one)));
        double r = x87_div(half, s);
        q[0] = (float)x87_mul(x87_sub(m[1][2], m[2][1]), r);
        q[1] = (float)x87_mul(x87_sub(m[2][0], m[0][2]), r);
        q[2] = (float)x87_mul(x87_sub(m[0][1], m[1][0]), r);
        q[3] = (float)x87_mul(s, half);
        return;
    }
    static const int next_axis[3] = { 1, 2, 0 };
    int i = 0;
    if (m[1][1] > m[0][0]) i = 1;
    if (m[2][2] > m[i][i]) i = 2;
    int j = next_axis[i], k = next_axis[j];
    double s = x87_round(sqrt(x87_add(x87_sub(m[i][i], x87_add(m[k][k], m[j][j])), one)));
    double r = x87_div(half, s);
    q[i] = (float)x87_mul(s, half);
    q[3] = (float)x87_mul(x87_sub(m[j][k], m[k][j]), r);
    q[j] = (float)x87_mul(x87_add(m[j][i], m[i][j]), r);
    q[k] = (float)x87_mul(x87_add(m[k][i], m[i][k]), r);
}

/* the quaternion goes to ecx, the matrix is the argument (callee pops it) */
void matrix_glue_quat_from_rotation_matrix(void)
{
    quat_from_rotation_matrix(GUEST(float, g_ecx), GUEST(const Mat4, guest_arg(0)));
    guest_return(4);
}

int matrix_writes_quat_from_rotation_matrix(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Quat));
}

/* 0x00119470: is the point, put through the matrix, inside the cube from -1 to
 * +1 on every axis? Returns 1 when all three coordinates are within it (the
 * bounds included), 0 when one is outside or a NaN. */
#define CUBE_MIN_VA 0x002262E8u      /* -1.0f */
#define CUBE_MAX_VA 0x00225C28u      /*  1.0f */

static bool point_in_matrix_cube(const Mat4 *M, const Vec3 *point)
{
    Vec3 p;
    const float lo = *GUEST(const float, CUBE_MIN_VA), hi = *GUEST(const float, CUBE_MAX_VA);
    vec3_transform_point(&p, point, M);
    return p.x >= lo && p.x <= hi && p.y >= lo && p.y <= hi && p.z >= lo && p.z <= hi;
}

/* the matrix is in ecx, the point is the argument (callee pops it) */
void matrix_glue_point_in_matrix_cube(void)
{
    g_eax = point_in_matrix_cube(GUEST(const Mat4, g_ecx), GUEST(const Vec3, guest_arg(0)));
    guest_return(4);
}

/* 0x00065E70: is a point outside all of up to eight box volumes? Each volume is a matrix
 * that takes the box to the cube from -1 to +1 (point_in_matrix_cube); the list ends at the
 * first null pointer. An empty list leaves every point outside. */
enum { VOLUME_LIST_MAX = 8 };

typedef struct {
    uint32_t unknown_0x00;
    uint32_t volumes[VOLUME_LIST_MAX];   /* +0x04  Mat4 *, ended by a 0 */
} VolumeList;
_Static_assert(offsetof(VolumeList, volumes) == 4, "VolumeList layout");

static bool point_outside_volumes(const VolumeList *list, const Vec3 *point)
{
    for (int i = 0; i < VOLUME_LIST_MAX && list->volumes[i]; i++)
        if (point_in_matrix_cube(GUEST(const Mat4, list->volumes[i]), point))
            return false;
    return true;
}

/* thiscall, one argument (the point); ret 4; the caller reads al only */
void matrix_glue_point_outside_volumes(void)
{
    const bool outside = point_outside_volumes(GUEST(const VolumeList, g_ecx), GUEST(const Vec3, guest_arg(0)));
    g_eax = (g_eax & ~0xFFu) | (outside ? 1u : 0u);
    guest_return(4);
}

/* 0x0006F690: does a point pass an area filter? The filter has up to eight box volumes (as
 * in 0x00065E70, the list ends at the first null pointer) and a mode: 0 accepts what is
 * inside one of them, 1 accepts what is outside them all. With any other mode every volume
 * is tried and the answer is no (kept). */
#define POINT_IN_MATRIX_CUBE_VA 0x00119470u
enum { FILTER_INSIDE = 0, FILTER_OUTSIDE = 1 };

typedef struct {
    uint8_t  unknown_0x00[0x64];
    uint32_t mode;                       /* +0x64 */
    uint32_t volumes[VOLUME_LIST_MAX];   /* +0x68  Mat4 *, ended by a 0 */
} AreaFilter;
_Static_assert(offsetof(AreaFilter, mode) == 0x64, "AreaFilter layout");
_Static_assert(offsetof(AreaFilter, volumes) == 0x68, "AreaFilter layout");

static bool area_filter_accepts(const AreaFilter *filter, uint32_t point)
{
    for (int i = 0; i < VOLUME_LIST_MAX && filter->volumes[i]; i++) {
        if (!(uint8_t)guest_thiscall(POINT_IN_MATRIX_CUBE_VA, filter->volumes[i], 1, &point))
            continue;
        if (filter->mode == FILTER_OUTSIDE)
            return false;
        if (filter->mode == FILTER_INSIDE)
            return true;
    }
    return filter->mode == FILTER_OUTSIDE;
}

/* thiscall, one argument (the point); ret 4; the caller reads al only */
void matrix_glue_area_filter_accepts(void)
{
    const bool accepted = area_filter_accepts(GUEST(const AreaFilter, g_ecx), guest_arg(0));
    g_eax = (g_eax & ~0xFFu) | (accepted ? 1u : 0u);
    guest_return(4);
}

/* 0x0018D070: scale a 4-vector by the reciprocal length of its x, y, z part
 * (w is not in the length; SSE, the rsqrtss estimate and one Newton step):
 *   s = z^2 + (y^2 + x^2), r = rsqrt(s), k = (0.5 r)(3 - (s r) r)
 * and negate all four lanes when the original's w is below zero (a NaN w
 * leaves it). The sign flips by xor with the mask at 0x00230E30. */
#define QUAT_SIGN_MASK_VA 0x00230E30u

static void quat_scale_to_unit_xyz(Quat *out, const Quat *q)
{
    float s = q->z * q->z + (q->y * q->y + q->x * q->x);
    float r = sse_rsqrtss(s);
    float k = (0.5f * r) * (3.0f - (s * r) * r);
    out->x = k * q->x;
    out->y = k * q->y;
    out->z = k * q->z;
    out->w = k * q->w;
    if (q->w < *GUEST(const float, QUAT_ZERO_VA)) {      /* read after the stores (kept) */
        const uint32_t *mask = GUEST(const uint32_t, QUAT_SIGN_MASK_VA);
        uint32_t bits[4];
        memcpy(bits, out, sizeof bits);
        for (int i = 0; i < 4; i++)
            bits[i] ^= mask[i];
        memcpy(out, bits, sizeof bits);
    }
}

/* the source is in ecx, the destination the argument (callee pops it); the
 * original leaves the x87 compare's status in eax (not compared: RET_VOID) */
void matrix_glue_quat_scale_to_unit_xyz(void)
{
    quat_scale_to_unit_xyz(GUEST(Quat, guest_arg(0)), GUEST(const Quat, g_ecx));
    guest_return(4);
}

int matrix_writes_arg0_vec4(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(Quat));
}

/* 0x000C85E0: add the inertia tensor of a point mass at v (mass t) into the 3x3
 * part of m, which is accumulated across the body's points:
 *   m[0][0] += (y*y + z*z) * t     m[0][1] -= t*x*y   (also written to m[1][0])
 *   m[1][1] += (x*x + z*z) * t     m[1][2] -= t*z*y   (also written to m[2][1])
 *   m[2][2] += (x*x + y*y) * t     m[2][0] -= t*x*z   (also written to m[0][2])
 * Every product and sum is rounded to float by the x87 as it goes. */
static void inertia_add_point_mass(const Vec3 *v, float mass, Mat4 *m)
{
    double x = v->x, y = v->y, z = v->z, t = mass;
    m->m[0][0] = (float)x87_add(x87_mul(x87_add(x87_mul(y, y), x87_mul(z, z)), t), m->m[0][0]);
    m->m[1][1] = (float)x87_add(x87_mul(x87_add(x87_mul(x, x), x87_mul(z, z)), t), m->m[1][1]);
    m->m[2][2] = (float)x87_add(x87_mul(x87_add(x87_mul(x, x), x87_mul(y, y)), t), m->m[2][2]);
    m->m[0][1] = m->m[1][0] = (float)x87_sub(m->m[0][1], x87_mul(x87_mul(t, x), y));
    m->m[1][2] = m->m[2][1] = (float)x87_sub(m->m[1][2], x87_mul(x87_mul(t, z), y));
    m->m[2][0] = m->m[0][2] = (float)x87_sub(m->m[2][0], x87_mul(x87_mul(t, x), z));
}

/* cdecl (v, mass, m); the caller pops. eax ends as m. */
void matrix_glue_inertia_add_point_mass(void)
{
    uint32_t m = guest_arg(2);
    uint32_t mass_bits = guest_arg(1);
    float mass;
    memcpy(&mass, &mass_bits, sizeof mass);
    inertia_add_point_mass(GUEST(const Vec3, guest_arg(0)), mass, GUEST(Mat4, m));
    g_eax = m;
    guest_return(0);
}

int matrix_writes_inertia_add_point_mass(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(2), sizeof(Mat4));
}

/* 0x000C85E0's inverse, 0x000C8540: take a point mass t at v back out of the
 * inertia tensor in the 3x3 part of m (the parallel-axis shift undone):
 *   m[0][0] -= (y*y + z*z) * t     m[0][1] += t*x*y   (also written to m[1][0])
 *   m[1][1] -= (x*x + z*z) * t     m[1][2] += t*z*y   (also written to m[2][1])
 *   m[2][2] -= (x*x + y*y) * t     m[2][0] += t*x*z   (also written to m[0][2])
 * Every product and sum is rounded by the x87 as it goes; v is read at each
 * use, in the original's order (kept: it matters when v lies inside m). */
static void inertia_remove_point_mass(const Vec3 *v, float mass, Mat4 *m)
{
    double t = mass;
    m->m[0][0] = (float)x87_sub(m->m[0][0], x87_mul(x87_add(x87_mul(v->y, v->y), x87_mul(v->z, v->z)), t));
    m->m[1][1] = (float)x87_sub(m->m[1][1], x87_mul(x87_add(x87_mul(v->x, v->x), x87_mul(v->z, v->z)), t));
    m->m[2][2] = (float)x87_sub(m->m[2][2], x87_mul(x87_add(x87_mul(v->x, v->x), x87_mul(v->y, v->y)), t));
    m->m[0][1] = m->m[1][0] = (float)x87_add(x87_mul(x87_mul(t, v->x), v->y), m->m[0][1]);
    m->m[1][2] = m->m[2][1] = (float)x87_add(x87_mul(x87_mul(t, v->z), v->y), m->m[1][2]);
    m->m[2][0] = m->m[0][2] = (float)x87_add(x87_mul(x87_mul(t, v->x), v->z), m->m[2][0]);
}

/* cdecl (v, mass, m); the caller pops. eax ends as m. */
void matrix_glue_inertia_remove_point_mass(void)
{
    uint32_t m = guest_arg(2);
    uint32_t mass_bits = guest_arg(1);
    float mass;
    memcpy(&mass, &mass_bits, sizeof mass);
    inertia_remove_point_mass(GUEST(const Vec3, guest_arg(0)), mass, GUEST(Mat4, m));
    g_eax = m;
    guest_return(0);
}

/* 0x000C81D0: add another 3x4 block of floats (an inertia tensor: three rows 16 bytes apart)
 * into this one, component by component, all four lanes of each row. */
typedef struct { float row[3][4]; } InertiaRows;

static void inertia_rows_add(InertiaRows *sum, const InertiaRows *other)
{
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++)
            sum->row[r][c] += other->row[r][c];
}

/* thiscall, (the block to add); ret 4; eax ends as that block's address */
void matrix_glue_inertia_rows_add(void)
{
    inertia_rows_add(GUEST(InertiaRows, g_ecx), GUEST(const InertiaRows, guest_arg(0)));
    g_eax = guest_arg(0);
    guest_return(4);
}

int matrix_writes_inertia_rows_add(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(InertiaRows));
}

/* 0x000C8400: mass properties of a solid sphere of radius r and mass m:
 *   volume = r r r (4 pi / 3)       inertia = m r r 0.4 on the diagonal
 * written to `out` (zero centre of mass and off-diagonal terms). Returns
 * true, writing nothing, when the radius or the mass is not above zero (a NaN
 * is accepted and goes through). */
#define SPHERE_INERTIA_FACTOR_VA 0x002279D4u   /* 0.4f */
#define SPHERE_VOLUME_FACTOR_VA  0x00232954u   /* 4 pi / 3 */

typedef struct {
    float volume;                /* +0x00 */
    float mass;                  /* +0x04 */
    uint32_t unknown_0x08[2];    /* not written */
    float centre_of_mass[4];     /* +0x10  zero */
    float inertia[3][4];         /* +0x20  rows 16 bytes apart */
} SolidProperties;
_Static_assert(offsetof(SolidProperties, centre_of_mass) == 0x10, "SolidProperties layout");
_Static_assert(offsetof(SolidProperties, inertia) == 0x20, "SolidProperties layout");
_Static_assert(sizeof(SolidProperties) == 0x50, "SolidProperties layout");

static bool sphere_mass_properties(float radius, float mass, SolidProperties *out)
{
    double r2, inertia;
    if (mass <= 0.0f || radius <= 0.0f)      /* false for a NaN: it goes through (kept) */
        return true;
    r2 = x87_mul(radius, radius);
    inertia = x87_mul(x87_mul(mass, r2), *GUEST(const float, SPHERE_INERTIA_FACTOR_VA));
    memset(out->centre_of_mass, 0, sizeof out->centre_of_mass);
    memset(out->inertia, 0, sizeof out->inertia);
    out->inertia[0][0] = out->inertia[1][1] = out->inertia[2][2] = (float)inertia;
    out->mass = mass;
    out->volume = (float)x87_mul(x87_mul(r2, radius), *GUEST(const float, SPHERE_VOLUME_FACTOR_VA));
    return false;
}

/* cdecl (radius, mass, out); the caller pops. eax = 1 when refused, else 0. */
void matrix_glue_sphere_mass_properties(void)
{
    uint32_t radius_bits = guest_arg(0), mass_bits = guest_arg(1);
    float radius, mass;
    memcpy(&radius, &radius_bits, sizeof radius);
    memcpy(&mass, &mass_bits, sizeof mass);
    g_eax = sphere_mass_properties(radius, mass, GUEST(SolidProperties, guest_arg(2))) ? 1u : 0u;
    guest_return(0);
}

int matrix_writes_sphere_mass_properties(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(2), sizeof(SolidProperties));
}

/* 0x000D7AA0: the unit quaternion of a rotation matrix, the SSE sibling of
 * quat_from_rotation_matrix: the matrix arithmetic is single precision, only the
 * square root and the half of it go through the x87.
 * Positive trace: s = sqrt(trace + 1), k = 0.5 / s, w = s * 0.5, and the vector
 * part is the antisymmetric differences times k. Otherwise the largest diagonal
 * element i is picked, with j and k the next two axes from the game's table:
 *   s = sqrt(m[i][i] - m[j][j] - m[k][k] + 1), k = 0.5 / s (0 when s is 0)
 *   q[i] = s * 0.5, w = (m[j][k] - m[k][j]) * k,
 *   q[j] = (m[j][i] + m[i][j]) * k, q[k] = (m[k][i] + m[i][k]) * k */
#define QUAT_NEXT_AXIS_VA 0x00250A60u   /* uint32_t[3]: 1, 2, 0 */

static void quat_from_rotation_matrix_sse(float q[4], const Mat4 *M)
{
    const float (*m)[4] = M->m;
    const float zero = *GUEST(const float, QUAT_ZERO_VA), one = *GUEST(const float, QUAT_ONE_VA);
    const float half = *GUEST(const float, QUAT_HALF_VA);
    const uint32_t *next_axis = GUEST(const uint32_t, QUAT_NEXT_AXIS_VA);
    float trace = (m[1][1] + m[0][0]) + m[2][2];
    double root;
    float root_f, k;

    if (trace > zero) {
        root = x87_round(sqrt((double)(trace + one)));
        root_f = (float)root;
        k = half / root_f;
        q[0] = (m[1][2] - m[2][1]) * k;
        q[1] = (m[2][0] - m[0][2]) * k;
        q[2] = (m[0][1] - m[1][0]) * k;
        q[3] = (float)x87_mul(root, half);
        return;
    }
    uint32_t i = 0;
    if (m[1][1] > m[0][0]) i = 1;
    if (m[2][2] > m[i][i]) i = 2;
    uint32_t j = next_axis[i], a = next_axis[j];
    root = x87_round(sqrt((double)(((m[i][i] - m[j][j]) - m[a][a]) + one)));
    root_f = (float)root;
    q[i] = (float)x87_mul(root, half);
    k = (root_f == zero) ? root_f : half / root_f;
    q[j] = (m[j][i] + m[i][j]) * k;
    q[a] = (m[a][i] + m[i][a]) * k;
    q[3] = (m[j][a] - m[a][j]) * k;
}

/* the quaternion goes to ecx, the matrix is in edx; eax is whatever the
 * original's index arithmetic left (callers ignore it: RET_VOID) */
void matrix_glue_quat_from_rotation_matrix_sse(void)
{
    quat_from_rotation_matrix_sse(GUEST(float, g_ecx), GUEST(const Mat4, g_edx));
    guest_return(0);
}

/* 0x000D6B80: the unit quaternion of this rotation matrix, written to the destination
 * the one argument names. */
static void rotation_matrix_to_quat(const Mat4 *matrix, uint32_t out)
{
    quat_from_rotation_matrix_sse(GUEST(float, out), matrix);
}

/* thiscall, one argument (the destination quaternion), pops 4; eax is the conversion's
 * residue, which callers overwrite (RET_VOID) */
void matrix_glue_rotation_matrix_to_quat(void)
{
    rotation_matrix_to_quat(GUEST(const Mat4, g_ecx), guest_arg(0));
    guest_return(4);
}

int matrix_writes_rotation_matrix_to_quat(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(Quat));
}

/* 0x000B80F0: the box around a sphere (this: radius at +0xC; the centre is the
 * vec4 at +0x30 of an object): r = margin + radius (x87, rounded to single),
 * bounds.min = centre - r and bounds.max = centre + r in all four lanes. The
 * centre is read again for the max, after min is written (kept: bounds may
 * alias the object). */
typedef struct { uint8_t unknown_0x00[0x0C]; float radius; } SphereRadius;       /* +0x0C */
typedef struct { uint8_t unknown_0x00[0x30]; Quat position; } PositionedObject;  /* +0x30 */
_Static_assert(offsetof(SphereRadius, radius) == 0x0C, "SphereRadius layout");
_Static_assert(offsetof(PositionedObject, position) == 0x30, "PositionedObject layout");

static void sphere_bounds(const SphereRadius *sphere, const PositionedObject *object, float margin,
                          Bounds4 *bounds)
{
    float r = (float)x87_add(margin, sphere->radius);
    const Quat *p = &object->position;
    bounds->min = (Quat){ p->x - r, p->y - r, p->z - r, p->w - r };
    bounds->max = (Quat){ p->x + r, p->y + r, p->z + r, p->w + r };
}

/* thiscall, three arguments (object, margin, bounds); eax ends as the object */
void matrix_glue_sphere_bounds(void)
{
    uint32_t object = guest_arg(0);
    uint32_t margin_bits = guest_arg(1);
    float margin;
    memcpy(&margin, &margin_bits, sizeof margin);
    sphere_bounds(GUEST(const SphereRadius, g_ecx), GUEST(const PositionedObject, object), margin,
                  GUEST(Bounds4, guest_arg(2)));
    g_eax = object;
    guest_return(12);
}

int matrix_writes_sphere_bounds(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(2), sizeof(Bounds4));
}

/* A body's placement block: its position (+0x20), orientation quaternion (+0x30),
 * a measure of how far it moved (+0x6C), the position carried through the orientation
 * matrix (+0x70) and that matrix, a 3x4 rotation with a translation row (+0x80).
 * The rest of the object is not understood yet. */
typedef struct {
    uint8_t unknown_0x00[0x0C];
    float   radius;             /* +0x0C */
    uint8_t unknown_0x10[0x10];
    Quat    position;           /* +0x20 */
    Quat    orientation;        /* +0x30 */
    Quat    velocity;           /* +0x40 */
    Quat    angular_velocity;   /* +0x50 */
    float   previous_carried[3]; /* +0x60  the carried position before the last step */
    float   motion;             /* +0x6C  how far the body moved last step; a placement change adds 1,000,000 */
    Quat    carried_position;   /* +0x70 */
    Mat4    matrix;             /* +0x80 */
} PlacedBody;
_Static_assert(offsetof(PlacedBody, position) == 0x20, "PlacedBody layout");
_Static_assert(offsetof(PlacedBody, orientation) == 0x30, "PlacedBody layout");
_Static_assert(offsetof(PlacedBody, motion) == 0x6C, "PlacedBody layout");
_Static_assert(offsetof(PlacedBody, carried_position) == 0x70, "PlacedBody layout");
_Static_assert(offsetof(PlacedBody, matrix) == 0x80, "PlacedBody layout");

#define BODY_MOTION_JUMP_VA 0x00231B90u   /* 1000000.0f */

static void body_bump_motion(PlacedBody *body)
{
    body->motion = (float)x87_add(body->motion, *GUEST(const float, BODY_MOTION_JUMP_VA));
}

/* 0x000C0900: move the body to a new position: motion jumped, position set (x, y, z; the
 * fourth lane keeps its old value) and the carried position (+0x70) recomputed through
 * the matrix. The carried position's fourth lane keeps its old value too (the transform
 * writes it, the original puts it back; kept), and the original holds that old value in
 * its own argument slot. */
static void body_set_position(PlacedBody *body, const Quat *position, uint32_t *slot)
{
    Quat position_in = *position;
    float old_lane = body->carried_position.w, old_position_w = body->position.w;
    body_bump_motion(body);
    body->position = position_in;
    body->position.w = old_position_w;      /* the fourth lane is not taken (kept) */
    memcpy(slot, &old_lane, sizeof old_lane);
    vec4_transform_point_sse(&body->carried_position, &body->matrix, &body->position);
    body->carried_position.w = old_lane;
}

/* thiscall, one argument (the position); eax ends as the matrix's address */
void matrix_glue_body_set_position(void)
{
    uint32_t body = g_ecx;
    body_set_position(GUEST(PlacedBody, body), GUEST(const Quat, guest_arg(0)), GUEST(uint32_t, g_esp + 4u));
    g_eax = body + (uint32_t)offsetof(PlacedBody, matrix);
    guest_return(4);
}

int matrix_writes_body_set_position(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacedBody, position), sizeof(Quat));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacedBody, motion), sizeof(float));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacedBody, carried_position), sizeof(Quat));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* 0x000C09A0: turn the body to a new orientation: motion jumped, quaternion set, the
 * matrix rebuilt from it (the fourth column zeroed, the translation row left),
 * and the carried position recomputed through the new matrix with its fourth lane
 * set to zero. */
static void body_set_orientation(PlacedBody *body, const Quat *orientation)
{
    Quat orientation_in = *orientation;
    float scratch;
    body_bump_motion(body);
    body->orientation = orientation_in;
    quat_to_mat3x4(&body->matrix.m[0][0], &body->orientation, &scratch);
    vec4_transform_point_sse(&body->carried_position, &body->matrix, &body->position);
    body->carried_position.w = 0.0f;
}

/* thiscall, one argument (the orientation); eax ends as the matrix's address */
void matrix_glue_body_set_orientation(void)
{
    uint32_t body = g_ecx;
    body_set_orientation(GUEST(PlacedBody, body), GUEST(const Quat, guest_arg(0)));
    g_eax = body + (uint32_t)offsetof(PlacedBody, matrix);
    guest_return(4);
}

int matrix_writes_body_set_orientation(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacedBody, orientation), sizeof(Quat));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacedBody, motion), sizeof(float));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacedBody, carried_position), sizeof(Quat));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacedBody, matrix), sizeof(Mat4));
}

/* 0x000C0950: move the body's frame: the matrix's translation row is set, the carried
 * position is recomputed through the matrix, and the old carried position (with the old
 * lane that follows it) becomes the "previous" one. Motion jumped on top of that lane
 * (the lane is the fourth one of the old carried position, not the old motion; kept),
 * and the carried position's fourth lane is zeroed. */
static void body_set_translation(PlacedBody *body, const Quat *translation)
{
    Quat row = *translation;
    memcpy(body->matrix.m[3], &row, sizeof row);
    vec4_transform_point_sse(&body->carried_position, &body->matrix, &body->position);
    body->previous_carried[0] = body->carried_position.x;
    body->previous_carried[1] = body->carried_position.y;
    body->previous_carried[2] = body->carried_position.z;
    body->motion = body->carried_position.w;
    body_bump_motion(body);
    body->carried_position.w = 0.0f;
}

/* thiscall, one argument (the translation row); eax ends as the matrix's address */
void matrix_glue_body_set_translation(void)
{
    uint32_t body = g_ecx;
    body_set_translation(GUEST(PlacedBody, body), GUEST(const Quat, guest_arg(0)));
    g_eax = body + (uint32_t)offsetof(PlacedBody, matrix);
    guest_return(4);
}

int matrix_writes_body_set_translation(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacedBody, previous_carried),
                            offsetof(PlacedBody, carried_position) + sizeof(Quat) - offsetof(PlacedBody, previous_carried));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacedBody, matrix) + offsetof(Mat4, m[3]), sizeof(Quat));
}

/* 0x00165B50: the corner of a triangle furthest along a direction (a support
 * point). The triangle's three corners are the vec4s at +0x10, +0x20 and +0x30;
 * each corner's projection is (x*dx + y*dy) + z*dz in single precision. The corner
 * with the largest projection wins; a later corner has to beat the best so far
 * strictly (the third beats the second, the first beats both), and a NaN never wins.
 * The corner is copied to out, with its fourth lane replaced by the float whose bits
 * are 0x3F000000 | (16 * index), which tells the caller which corner it was. */
#define SUPPORT_TAG_BITS 0x3F000000u
typedef struct { uint8_t unknown_0x00[0x10]; Quat corner[3]; } SupportTriangle;   /* +0x10 */
_Static_assert(offsetof(SupportTriangle, corner) == 0x10, "SupportTriangle layout");

static void triangle_support_point(const SupportTriangle *tri, const Quat *direction, Quat *out)
{
    float along[3];
    unsigned best = 1;
    uint32_t tag;
    Quat corner;
    for (int i = 0; i < 3; i++)
        along[i] = (tri->corner[i].x * direction->x + tri->corner[i].y * direction->y) +
                   tri->corner[i].z * direction->z;
    if (along[2] > along[1])
        best = 2;
    if (along[0] > along[best])
        best = 0;
    corner = tri->corner[best];
    tag = SUPPORT_TAG_BITS | (uint32_t)(best * sizeof(Quat));
    memcpy(&corner.w, &tag, sizeof tag);
    *out = corner;
}

/* thiscall, arguments (direction, out); eax ends as out */
void matrix_glue_triangle_support_point(void)
{
    uint32_t out = guest_arg(1);
    triangle_support_point(GUEST(const SupportTriangle, g_ecx), GUEST(const Quat, guest_arg(0)), GUEST(Quat, out));
    g_eax = out;
    guest_return(8);
}

int matrix_writes_triangle_support_point(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(1), sizeof(Quat));
}

/* Two cached placements of a body (position, orientation), each with a radius for the
 * position and a radius for the orientation, kept to tell when the body has moved
 * enough to need work. The cache for a body is compared against the body's current
 * translation (the matrix's fourth row, +0xB0) and orientation (+0x30). */
typedef struct {
    uint8_t unknown_0x00[0x08];
    float   tolerance;          /* +0x08 */
    uint8_t unknown_0x0C[0x04];
    Quat    cached[4];          /* +0x10: position, orientation, position, orientation */
    float   radius[4];          /* +0x50: the radius of each cached value */
} PlacementCache;
_Static_assert(offsetof(PlacementCache, tolerance) == 0x08, "PlacementCache layout");
_Static_assert(offsetof(PlacementCache, cached) == 0x10, "PlacementCache layout");
_Static_assert(offsetof(PlacementCache, radius) == 0x50, "PlacementCache layout");

typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t body; } HasPlacedBody;     /* +0x3C */
_Static_assert(offsetof(HasPlacedBody, body) == 0x3C, "HasPlacedBody layout");

/* 0x000C1190 and 0x000C1260: is the cached placement (first = 0: the pair at +0x10 and
 * +0x20; first = 2: the pair at +0x30 and +0x40) still good for the body?
 *   position:    d2 = (z-diff)^2 + ((y-diff)^2 + (x-diff)^2) in single precision,
 *                good while d2 < position radius^2
 *   orientation: q2 = ((x^2 + z^2) + (y^2 + w^2)) of the four-lane difference,
 *                good while orientation radius^2 > q2 * tolerance
 * The radii are squared on the x87 (rounded to single). When either test fails the
 * cache takes the body's current orientation and translation. Returns whether the
 * cache was kept. */
static bool placement_cache_check(PlacementCache *cache, unsigned first, const PlacedBody *body)
{
    Quat *cached_position = &cache->cached[first], *cached_orientation = &cache->cached[first + 1];
    const Quat *translation = (const Quat *)body->matrix.m[3];
    float dx = cached_position->x - translation->x, dy = cached_position->y - translation->y;
    float dz = cached_position->z - translation->z;
    float d2 = (dz * dz) + ((dy * dy) + (dx * dx));
    double position_limit = x87_mul(cache->radius[first], cache->radius[first]);
    float ox = cached_orientation->x - body->orientation.x, oy = cached_orientation->y - body->orientation.y;
    float oz = cached_orientation->z - body->orientation.z, ow = cached_orientation->w - body->orientation.w;
    float q2 = ((ox * ox + oz * oz) + (oy * oy + ow * ow));
    double orientation_limit = x87_mul(cache->radius[first + 1], cache->radius[first + 1]);

    if ((double)d2 < position_limit && orientation_limit > x87_mul(q2, cache->tolerance))
        return true;
    *cached_orientation = body->orientation;
    *cached_position = *translation;
    return false;
}

/* thiscall, arguments (result byte, the object holding the body); eax ends as the
 * result byte's address. The result byte is 1 when the cache was kept. */
void matrix_glue_placement_cache_first(void)
{
    uint32_t result = guest_arg(0);
    uint32_t body = GUEST(const HasPlacedBody, guest_arg(1))->body;
    *GUEST(uint8_t, result) = placement_cache_check(GUEST(PlacementCache, g_ecx), 0, GUEST(const PlacedBody, body));
    g_eax = result;
    guest_return(8);
}

void matrix_glue_placement_cache_second(void)
{
    uint32_t result = guest_arg(0);
    uint32_t body = GUEST(const HasPlacedBody, guest_arg(1))->body;
    *GUEST(uint8_t, result) = placement_cache_check(GUEST(PlacementCache, g_ecx), 2, GUEST(const PlacedBody, body));
    g_eax = result;
    guest_return(8);
}

static int placement_cache_writes(GuestRange *out, int max, unsigned first)
{
    int n = add_write_range(out, max, 0, guest_arg(0), 1);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacementCache, cached) + first * (uint32_t)sizeof(Quat),
                        2 * (uint32_t)sizeof(Quat));
    return n;
}

int matrix_writes_placement_cache_first(GuestRange *out, int max) { return placement_cache_writes(out, max, 0); }

/* 0x000C1130 and 0x000C1160: read out, or put back, how far a cached placement may be off: the tolerance and
 * the four radii. */
typedef struct { uint32_t tolerance, radius[4]; } PlacementLimits;       /* floats, moved as bits */

static void placement_limits_get(const PlacementCache *cache, PlacementLimits *limits)
{
    memcpy(limits->radius, cache->radius, sizeof limits->radius);
    memcpy(&limits->tolerance, &cache->tolerance, sizeof limits->tolerance);
}

static void placement_limits_set(PlacementCache *cache, const PlacementLimits *limits)
{
    memcpy(cache->radius, limits->radius, sizeof limits->radius);
    memcpy(&cache->tolerance, &limits->tolerance, sizeof limits->tolerance);
}

/* both: thiscall (limits); ret 4; no caller reads a result */
void matrix_glue_placement_limits_get(void)
{
    placement_limits_get(GUEST(const PlacementCache, g_ecx), GUEST(PlacementLimits, guest_arg(0)));
    guest_return(4);
}

void matrix_glue_placement_limits_set(void)
{
    placement_limits_set(GUEST(PlacementCache, g_ecx), GUEST(const PlacementLimits, guest_arg(0)));
    guest_return(4);
}

int matrix_writes_placement_limits_get(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), (uint32_t)sizeof(PlacementLimits));
}

int matrix_writes_placement_limits_set(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacementCache, tolerance), sizeof(float));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacementCache, radius), 4u * (uint32_t)sizeof(float));
}
int matrix_writes_placement_cache_second(GuestRange *out, int max) { return placement_cache_writes(out, max, 2); }

/* 0x000C1330 (from the constructor 0x000C1400): how far a turn can move a body's surface, for the cache's
 * test of the orientation: the squared half diagonal of its shape's box, -1 without a shape. */
#define IDENTITY_MATRIX_VA 0x0024B6B0u
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t bounds; } BoundedShapeVtable;   /* +0x18  (matrix, margin, box *) */
typedef struct { Quat low, high; } ShapeBounds;
_Static_assert(offsetof(BoundedShapeVtable, bounds) == 0x18, "BoundedShapeVtable layout");

static float placement_cache_set_tolerance(PlacementCache *cache, uint32_t shape, uint32_t bounds_va)
{
    if (!shape) {
        cache->tolerance = -1.0f;
        return cache->tolerance;
    }
    const uint32_t args[3] = { IDENTITY_MATRIX_VA, 0, bounds_va };
    guest_thiscall(GUEST(const BoundedShapeVtable, GUEST_U32(shape))->bounds, shape, 3, args);
    const ShapeBounds *box = GUEST(const ShapeBounds, bounds_va);
    const float x = 0.5f * (box->high.x - box->low.x), y = 0.5f * (box->high.y - box->low.y);
    const float z = 0.5f * (box->high.z - box->low.z);
    const float xy = y * y + x * x;
    cache->tolerance = z * z + xy;
    return cache->tolerance;
}

/* thiscall (shape); ret 4; the result on the x87 stack (its one caller drops it). The frame lies below a
 * 16-byte boundary, the box in it. */
void matrix_glue_placement_cache_set_tolerance(void)
{
    const uint32_t entry = g_esp, shape = guest_arg(0), frame = (entry - 4u) & ~0xFu;
    g_esp = frame - 0x30u;
    const float tolerance = placement_cache_set_tolerance(GUEST(PlacementCache, g_ecx), shape, frame - 0x20u);
    g_esp = entry;
    guest_push_st0(tolerance);
    guest_return(4);
}

/* one float: the bounds method of every shape class writes the box it is given and nothing else */
int matrix_writes_placement_cache_set_tolerance(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacementCache, tolerance), sizeof(float));
}

/* 0x000C1400 (from 0x000BA240): construct the cache for a body: placements no body can have (every number the
 * largest float), no turn, and the four radii 0.01, 0.005, 0.1 and 0.2. */
extern __thread uint32_t g_fs_base;
#include <float.h>
#define PLACEMENT_CACHE_VTABLE       0x00231C58u
#define PLACEMENT_CACHE_HANDLER_VA   0x001AB828u
#define PLACEMENT_CACHE_TOLERANCE_VA 0x000C1330u      /* thiscall (shape), a float in ST0 */
typedef struct { uint32_t vtable; uint16_t bytes, uses; } PlacementCacheHead;
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t shape; } PlacementCacheBody;     /* +0x0C */
_Static_assert(sizeof(PlacementCache) == 0x60, "PlacementCache size");
_Static_assert(offsetof(PlacementCacheHead, uses) == 6, "PlacementCacheHead layout");
_Static_assert(offsetof(PlacementCacheBody, shape) == 0x0C, "PlacementCacheBody layout");

static void placement_cache_construct(uint32_t self, const PlacementCacheBody *body)
{
    static const Quat k_no_turn = { 0.0f, 0.0f, 0.0f, 1.0f }, k_nowhere = { FLT_MAX, FLT_MAX, FLT_MAX, FLT_MAX };
    PlacementCacheHead *head = GUEST(PlacementCacheHead, self);
    PlacementCache *cache = GUEST(PlacementCache, self);
    head->uses = 1;
    head->vtable = PLACEMENT_CACHE_VTABLE;
    cache->radius[0] = 0.01f;
    cache->radius[1] = 0.005f;
    cache->radius[2] = 0.1f;
    cache->radius[3] = 0.2f;
    cache->cached[0] = cache->cached[2] = k_nowhere;
    cache->cached[1] = cache->cached[3] = k_no_turn;
    guest_thiscall(PLACEMENT_CACHE_TOLERANCE_VA, self, 1, &body->shape);
    (void)guest_pop_st0();
}

/* thiscall (body); ret 4; eax = the object. The frame lies below a 16-byte boundary: an exception record, four
 * words of its own, one saved register. */
void matrix_glue_placement_cache_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, body = guest_arg(0), chain = GUEST_U32(g_fs_base);
    const uint32_t frame = (entry - 4u) & ~0xFu;
    GUEST_U32(frame - 0x04u) = 0;
    GUEST_U32(frame - 0x08u) = PLACEMENT_CACHE_HANDLER_VA;
    GUEST_U32(frame - 0x0Cu) = chain;
    GUEST_U32(frame - 0x14u) = self;
    GUEST_U32(g_fs_base) = frame - 0x0Cu;
    g_esp = frame - 0x20u;
    placement_cache_construct(self, GUEST(const PlacementCacheBody, body));
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

int matrix_writes_placement_cache_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(PlacementCache));
}

/* 0x000C1000: advance a body by one step of dt seconds.
 *   the carried position (+0x70) is kept as the previous one, then moves by
 *   velocity * dt (all four lanes);
 *   motion = (radius * dt) * |angular velocity| (a length summed z + (y + x));
 *   the orientation turns: q += dt * ((0.5 * angular velocity, w zeroed) (x) q),
 *   and is renormalised (the fast estimate);
 *   the matrix is rebuilt from it, and its translation row is the carried position
 *   minus the body's position rotated by the new orientation;
 *   the carried position's fourth lane is set to 1. */
#define BODY_AXIS_MASK_VA 0x00231BC0u   /* four dwords: all ones for x, y, z; zero for w */

/* the carried position moves by velocity * dt, all four lanes, the old one kept */
static void body_move(PlacedBody *body, float dt)
{
    const Quat *c = &body->carried_position, *v = &body->velocity;
    float moved[4] = { c->x + dt * v->x, c->y + dt * v->y, c->z + dt * v->z, c->w + dt * v->w };
    body->previous_carried[0] = c->x;
    body->previous_carried[1] = c->y;
    body->previous_carried[2] = c->z;
    store4(&body->carried_position, moved);
}

/* the orientation turns by half the angular velocity (w lane masked off) times it */
static void body_turn(PlacedBody *body, float dt)
{
    const uint32_t *mask = GUEST(const uint32_t, BODY_AXIS_MASK_VA);
    const Quat *rate = &body->angular_velocity;
    float half_rate[4] = { 0.5f * rate->x, 0.5f * rate->y, 0.5f * rate->z, 0.5f * rate->w };
    Quat extent, spin;
    float turned[4];
    for (int i = 0; i < 4; i++) {
        uint32_t bits;
        memcpy(&bits, &half_rate[i], sizeof bits);
        bits &= mask[i];
        memcpy(&half_rate[i], &bits, sizeof bits);
    }
    store4(&extent, half_rate);
    quat_multiply_sse(&spin, &extent, &body->orientation);
    turned[0] = body->orientation.x + dt * spin.x;
    turned[1] = body->orientation.y + dt * spin.y;
    turned[2] = body->orientation.z + dt * spin.z;
    turned[3] = body->orientation.w + dt * spin.w;
    store4(&body->orientation, turned);
    vec4_normalize_fast(&body->orientation);
}

static void body_step(PlacedBody *body, float dt)
{
    const Quat *rate = &body->angular_velocity;
    float rate_squares[3] = { rate->x * rate->x, rate->y * rate->y, rate->z * rate->z };
    Quat rotated, *translation = (Quat *)body->matrix.m[3];
    float scratch, lanes[4];

    body_move(body, dt);
    body->motion = (float)x87_mul(x87_mul(body->radius, dt),
                                  sqrtf(rate_squares[2] + (rate_squares[1] + rate_squares[0])));
    body_turn(body, dt);
    quat_to_mat3x4(&body->matrix.m[0][0], &body->orientation, &scratch);
    vec3_rotate_by_quat_sse(&rotated, &body->orientation, &body->position);
    lanes[0] = body->carried_position.x - rotated.x;
    lanes[1] = body->carried_position.y - rotated.y;
    lanes[2] = body->carried_position.z - rotated.z;
    lanes[3] = body->carried_position.w - rotated.w;
    store4(translation, lanes);
    body->carried_position.w = 1.0f;
}

/* thiscall, one argument (dt, by pointer); eax ends as the orientation's address */
void matrix_glue_body_step(void)
{
    uint32_t body = g_ecx;
    body_step(GUEST(PlacedBody, body), *GUEST(const float, guest_arg(0)));
    g_eax = body + (uint32_t)offsetof(PlacedBody, orientation);
    guest_return(4);
}

int matrix_writes_body_step(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacedBody, orientation), sizeof(Quat));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacedBody, previous_carried),
                           (uint32_t)(sizeof(PlacedBody) - offsetof(PlacedBody, previous_carried)));
}

/* 0x000C0EC0: the same step as 0x000C1000 (advance a body by dt seconds), reached through
 * a three-argument entry: the dt pointer, an argument it does not use, and a third whose
 * value plus the matrix offset comes back as the result. */
/* thiscall, three arguments (dt by pointer, unused, a base address); eax ends as that
 * base address plus the matrix's offset in a body */
void matrix_glue_body_step_wide(void)
{
    uint32_t base = guest_arg(2);
    body_step(GUEST(PlacedBody, g_ecx), *GUEST(const float, guest_arg(0)));
    g_eax = base + (uint32_t)offsetof(PlacedBody, matrix);
    guest_return(12);
}

/* 0x0014358B: out = a x b for 4x4 matrices, three arguments, which
 * writes all 64 bytes at out. Its readable entry is below. */
#define MAT4_MULTIPLY_SSE_VA 0x0014358Bu

static uint32_t mat4_multiply_sse(uint32_t out, uint32_t a, uint32_t b)
{
    const uint32_t args[3] = { out, a, b };
    return guest_thiscall(MAT4_MULTIPLY_SSE_VA, out, 3, args);
}

/* 0x000D6480: this = a x b, the matrices being (this, edx, argument) */
/* thiscall, one argument with a second matrix in edx; eax ends as this */
void matrix_glue_multiply_to_this(void)
{
    g_eax = mat4_multiply_sse(g_ecx, g_edx, guest_arg(0));
    guest_return(4);
}

int matrix_writes_mat4_this(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Mat4));
}

/* 0x000F3710: an attached part's world matrix. Its local matrix is the rotation of its
 * quaternion with row 0 scaled by scale.x, row 1 by scale.y and row 2 by
 * extra_scale * scale.z, and its offset as the translation row; the result is that
 * times the parent's world matrix. Returns the address of the part's world matrix. */
#define QUAT_TO_MAT4_VA          0x000D58C0u
#define MAT4_MULTIPLY_TO_THIS_VA 0x000D6480u

typedef struct {
    uint8_t unknown_0x00[0x28];
    Vec3    offset;              /* +0x28 */
    Quat    rotation;            /* +0x34 */
    Vec3    scale;               /* +0x44 */
    Mat4    world;               /* +0x50 */
    float   extra_scale;         /* +0x90 */
} AttachedPart;
_Static_assert(offsetof(AttachedPart, rotation) == 0x34, "AttachedPart layout");
_Static_assert(offsetof(AttachedPart, world) == 0x50, "AttachedPart layout");
_Static_assert(offsetof(AttachedPart, extra_scale) == 0x90, "AttachedPart layout");

static uint32_t attached_part_place(uint32_t part_va, uint32_t parent_va, uint32_t local_va)
{
    const AttachedPart *part = GUEST(const AttachedPart, part_va);
    const uint32_t parent_world = parent_va + (uint32_t)offsetof(AttachedPart, world);
    Mat4 *local = GUEST(Mat4, local_va);

    guest_call(QUAT_TO_MAT4_VA, local_va, part_va + (uint32_t)offsetof(AttachedPart, rotation), 0, NULL);
    const float scale_z = part->extra_scale * part->scale.z;
    for (int c = 0; c < 3; c++) {
        local->m[0][c] = part->scale.x * local->m[0][c];
        local->m[1][c] = part->scale.y * local->m[1][c];
        local->m[2][c] = scale_z * local->m[2][c];
    }
    local->m[3][0] = part->offset.x;
    local->m[3][1] = part->offset.y;
    local->m[3][2] = part->offset.z;
    return guest_call(MAT4_MULTIPLY_TO_THIS_VA, part_va + (uint32_t)offsetof(AttachedPart, world),
                      local_va, 1, &parent_world);
}

/* thiscall, (parent); ret 4. The local matrix is 16-byte aligned in the original's
 * frame: after one push the stack is rounded down to 16, then 0x4C bytes and one saved
 * register, with the matrix 0x10 above. */
void matrix_glue_attached_part_place(void)
{
    const uint32_t entry = g_esp, part = g_ecx, parent = guest_arg(0);
    g_esp = ((entry - 4u) & ~15u) - 0x50u;
    g_eax = attached_part_place(part, parent, g_esp + 0x10u);
    g_esp = entry;
    guest_return(4);
}

int matrix_writes_attached_part_place(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(AttachedPart, world), sizeof(Mat4));
}

/* 0x000D6490: this = this x edx, through the same multiply */
void matrix_glue_multiply_in_place(void)
{
    g_eax = mat4_multiply_sse(g_ecx, g_ecx, g_edx);
    guest_return(0);
}

/* 0x000BA090: constructor of an object that carries an orientation. The first argument is
 * a 4-float vector copied into three places (+0x60, +0x70, +0xB0; the +0x60 copy has its
 * fourth lane zeroed, the +0x70 copy too, after the matrix is built); the second is the
 * orientation quaternion, kept at +0x30, whose rotation matrix (quat_to_mat3x4) goes to
 * +0x80. A 1.0 sits at +0x0C, the rest is zero. Returns the object. */
#define VTABLE_231460 0x00231460u

typedef struct { float lane[4]; } Float4;
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t field_0x08;         /* +0x08  0 */
    float    one;                /* +0x0C */
    uint32_t unknown_0x10;
    uint32_t field_0x14;         /* +0x14  0 */
    uint32_t field_0x18;         /* +0x18  0 */
    uint32_t unknown_0x1C;
    Float4   zero_0x20;
    Quat     orientation;        /* +0x30 */
    Float4   zero_0x40;
    Float4   zero_0x50;
    Float4   vector_0x60;
    Float4   vector_0x70;
    float    rotation[12];       /* +0x80  3x4, quat_to_mat3x4 */
    Float4   vector_0xB0;
} OrientedObject;
_Static_assert(offsetof(OrientedObject, one) == 0x0C, "OrientedObject layout");
_Static_assert(offsetof(OrientedObject, orientation) == 0x30, "OrientedObject layout");
_Static_assert(offsetof(OrientedObject, vector_0x60) == 0x60, "OrientedObject layout");
_Static_assert(offsetof(OrientedObject, rotation) == 0x80, "OrientedObject layout");
_Static_assert(offsetof(OrientedObject, vector_0xB0) == 0xB0, "OrientedObject layout");
_Static_assert(sizeof(OrientedObject) == 0xC0, "OrientedObject layout");

static void oriented_object_construct(OrientedObject *o, const Float4 *vector, const Quat *orientation)
{
    static const Float4 zero;
    float scratch;                       /* quat_to_mat3x4's scratch slot */

    o->field_0x08 = 0;
    o->vtable = VTABLE_231460;
    o->zero_0x40 = zero;
    o->zero_0x50 = zero;
    o->one = 1.0f;
    o->field_0x14 = 0;
    o->field_0x18 = 0;
    o->zero_0x20 = zero;
    o->vector_0x60 = *vector;
    o->vector_0x60.lane[3] = 0.0f;
    o->vector_0x70 = *vector;
    o->vector_0xB0 = *vector;
    o->orientation = *orientation;
    quat_to_mat3x4(o->rotation, orientation, &scratch);
    o->vector_0x70.lane[3] = 0.0f;
}

/* thiscall, (vector, orientation) both by pointer; eax = the object */
void matrix_glue_oriented_object_construct(void)
{
    uint32_t self = g_ecx;
    oriented_object_construct(GUEST(OrientedObject, self), GUEST(const Float4, guest_arg(0)),
                              GUEST(const Quat, guest_arg(1)));
    g_eax = self;
    guest_return(8);
}

int matrix_writes_oriented_object_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(OrientedObject));
}

/* 0x000D7990: the rotation matrix of unit quaternion q (SSE, as quat_to_mat4 but into the
 * first three rows of a 3x4 matrix; the fourth column is left alone). Doubled products
 * first, every input read before the first output is written:
 *     x2 = 2x, y2 = 2y, z2 = 2z; xx = x2 x, yy = y2 y, zz = z2 z, xy = y2 x, xz = z2 x,
 *     yz = z2 y, wx = x2 w, wy = y2 w, wz = z2 w
 *     row 0 = (1 - (zz + yy),  xy + wz,  xz - wy)
 *     row 1 = (xy - wz,  1 - (zz + xx),  yz + wx)
 *     row 2 = (xz + wy,  yz - wx,  1 - (yy + xx)) */
typedef struct { float m[3][4]; } RotationRows;

static void quat_to_rotation_rows(RotationRows *out, const Quat *q)
{
    float x2 = q->x * 2.0f, y2 = q->y * 2.0f, z2 = q->z * 2.0f;
    float xx = x2 * q->x, yy = y2 * q->y, zz = z2 * q->z;
    float xy = y2 * q->x, xz = z2 * q->x, yz = z2 * q->y;
    float wx = x2 * q->w, wy = y2 * q->w, wz = z2 * q->w;

    out->m[0][0] = 1.0f - (zz + yy);
    out->m[0][1] = xy + wz;
    out->m[0][2] = xz - wy;
    out->m[1][0] = xy - wz;
    out->m[1][1] = 1.0f - (zz + xx);
    out->m[1][2] = yz + wx;
    out->m[2][0] = xz + wy;
    out->m[2][1] = yz - wx;
    out->m[2][2] = 1.0f - (yy + xx);
}

/* thiscall-like: ecx = the matrix, edx = the quaternion; the result register is untouched */
void matrix_glue_quat_to_rotation_rows(void)
{
    quat_to_rotation_rows(GUEST(RotationRows, g_ecx), GUEST(const Quat, g_edx));
    guest_return(0);
}

int matrix_writes_quat_to_rotation_rows(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(RotationRows));
}

/* 0x000D6AE0: set up a placement from an orientation, a position and an extent: the
 * orientation's rotation rows (quat_to_rotation_rows), the position stored in the fourth
 * column of the three rows, and half the extent in the three floats after the rows:
 *     half extent = extent * 0.5     (each axis)
 * Returns the position's last dword (what the original leaves in its result register). */
typedef struct {
    RotationRows rotation;       /* +0x00  the fourth column of each row is the position */
    float half_extent[3];        /* +0x30 */
} Placement;
_Static_assert(offsetof(Placement, half_extent) == 0x30, "Placement layout");
_Static_assert(sizeof(Placement) == 0x3C, "Placement size");

static uint32_t placement_set(Placement *p, const Quat *orientation, const uint32_t position[3],
                              const Vec3 *extent)
{
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);
    quat_to_rotation_rows(&p->rotation, orientation);
    p->half_extent[0] = extent->x * half;
    p->half_extent[1] = extent->y * half;
    p->half_extent[2] = extent->z * half;
    memcpy(&p->rotation.m[0][3], &position[0], sizeof(uint32_t));
    memcpy(&p->rotation.m[1][3], &position[1], sizeof(uint32_t));
    memcpy(&p->rotation.m[2][3], &position[2], sizeof(uint32_t));
    return position[2];
}

/* thiscall, (orientation, position, extent) all by pointer; ret 0xC */
void matrix_glue_placement_set(void)
{
    g_eax = placement_set(GUEST(Placement, g_ecx), GUEST(const Quat, guest_arg(0)),
                          GUEST(const uint32_t, guest_arg(1)), GUEST(const Vec3, guest_arg(2)));
    guest_return(12);
}

int matrix_writes_placement_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Placement));
}

/* 0x000C83B0: reset a mass-properties block to "empty": the solid's volume, mass, centre
 * of mass and inertia all zero, and the second 3x3 matrix after it (rows 16 bytes apart,
 * a fourth row of zeros) set to the identity. The two words at +0x08 are not touched. */
typedef struct {
    SolidProperties solid;       /* +0x00 */
    float second_inertia[4][4];  /* +0x50  identity in the top-left 3x3 */
} SolidPropertiesBlock;
_Static_assert(offsetof(SolidPropertiesBlock, second_inertia) == 0x50, "SolidPropertiesBlock layout");
_Static_assert(sizeof(SolidPropertiesBlock) == 0x90, "SolidPropertiesBlock layout");

static void solid_properties_block_reset(SolidPropertiesBlock *b)
{
    b->solid.volume = 0.0f;
    b->solid.mass = 0.0f;
    memset(b->solid.centre_of_mass, 0, sizeof b->solid.centre_of_mass);
    memset(b->solid.inertia, 0, sizeof b->solid.inertia);
    memset(b->second_inertia, 0, sizeof b->second_inertia);
    b->second_inertia[0][0] = b->second_inertia[1][1] = b->second_inertia[2][2] = 1.0f;
}

/* thiscall, no arguments; returns this */
void matrix_glue_solid_properties_block_reset(void)
{
    solid_properties_block_reset(GUEST(SolidPropertiesBlock, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int matrix_writes_solid_properties_block_reset(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(SolidPropertiesBlock));
}

/* 0x000C8E20 (from 0x000C9810 and 0x000CAA20): the mass properties of a body made of several solids, each
 * with its own placement: the masses and volumes summed, the centre of mass, and the inertia about that
 * centre, for which each solid's is turned into the body's frame and moved by the parallel-axis rule.
 * Returns whether it failed: no solids, or no mass (the output is then not written). */
#define POINT_PLACE_VA        0x000B8B30u    /* thiscall (matrix, point) */
#define MAT3_CHANGE_FRAME_VA  0x000C8380u    /* thiscall (matrix) */
#define INERTIA_ADD_POINT_VA  0x000C85E0u    /* cdecl (point, mass, rows) */
#define INERTIA_ROWS_ADD_VA   0x000C81D0u    /* thiscall (rows) */
enum { SOLIDS_NO_MASS = 1 };
typedef struct { uint32_t part; int32_t count; } SolidPartList;                       /* SolidPropertiesBlock[] */
typedef struct {
    Quat  centre;                /* +0x00  a solid's centre of mass in the body's frame */
    float unknown_0x10[4];
    float inertia[3][4];         /* +0x20 */
} SolidPartWork;
_Static_assert(offsetof(SolidPartWork, inertia) == 0x20, "SolidPartWork layout");
_Static_assert(sizeof(SolidPartWork) == 0x50, "SolidPartWork layout");

/* the solid's centre of mass, placed; the solid's address is taken from the list anew each time */
static const SolidPropertiesBlock *solid_centre_place(const SolidPartList *list, int32_t i, uint32_t work_va)
{
    const uint32_t part = list->part + (uint32_t)i * (uint32_t)sizeof(SolidPropertiesBlock);
    const uint32_t args[2] = { part + (uint32_t)offsetof(SolidPropertiesBlock, second_inertia),
                               part + (uint32_t)offsetof(SolidPropertiesBlock, solid.centre_of_mass) };
    guest_thiscall(POINT_PLACE_VA, work_va + (uint32_t)offsetof(SolidPartWork, centre), 2, args);
    return &GUEST(const SolidPropertiesBlock, list->part)[i];
}

/* volume, mass, and the sum of the centres times the masses; the sums are rounded to float each time */
static void solids_sum(const SolidPartList *list, SolidProperties *sum, uint32_t work_va)
{
    const Quat *centre = &GUEST(const SolidPartWork, work_va)->centre;
    memset(sum, 0, sizeof *sum);
    for (int32_t i = 0; i < list->count; i++) {
        const SolidProperties *solid = &solid_centre_place(list, i, work_va)->solid;
        const float mass = solid->mass;
        sum->mass = (float)x87_add(sum->mass, mass);
        sum->volume = (float)x87_add(sum->volume, solid->volume);
        const float placed[4] = { centre->x, centre->y, centre->z, centre->w };
        for (int lane = 0; lane < 4; lane++)
            sum->centre_of_mass[lane] = sum->centre_of_mass[lane] + mass * placed[lane];
    }
}

/* one solid's inertia about the whole body's centre of mass, added to the body's */
static void solid_inertia_add(const SolidPartList *list, int32_t i, const float *whole_centre, uint32_t inertia_va,
                              uint32_t work_va)
{
    SolidPartWork *work = GUEST(SolidPartWork, work_va);
    const uint32_t rows_va = work_va + (uint32_t)offsetof(SolidPartWork, inertia);
    const uint32_t part = list->part + (uint32_t)i * (uint32_t)sizeof(SolidPropertiesBlock);
    const uint32_t frame = part + (uint32_t)offsetof(SolidPropertiesBlock, second_inertia);
    memcpy(work->inertia, GUEST(const SolidPropertiesBlock, part)->solid.inertia, sizeof work->inertia);
    guest_thiscall(MAT3_CHANGE_FRAME_VA, rows_va, 1, &frame);
    const SolidPropertiesBlock *solid = solid_centre_place(list, i, work_va);
    work->centre.x -= whole_centre[0];
    work->centre.y -= whole_centre[1];
    work->centre.z -= whole_centre[2];
    work->centre.w -= whole_centre[3];
    uint32_t mass_bits;
    memcpy(&mass_bits, &solid->solid.mass, sizeof mass_bits);
    const uint32_t point[3] = { work_va + (uint32_t)offsetof(SolidPartWork, centre), mass_bits, rows_va };
    guest_thiscall(INERTIA_ADD_POINT_VA, 0, 3, point);
    guest_thiscall(INERTIA_ROWS_ADD_VA, inertia_va, 1, &rows_va);
}

static uint32_t solids_combine(const SolidPartList *list, uint32_t out_va, uint32_t work_va)
{
    SolidProperties *out = GUEST(SolidProperties, out_va);
    SolidProperties sum;
    solids_sum(list, &sum, work_va);
    if (list->count <= 0 || sum.mass <= 0.0f)
        return SOLIDS_NO_MASS;
    const float per_mass = (float)x87_div(1.0, sum.mass);
    out->mass = sum.mass;
    out->volume = sum.volume;
    for (int lane = 0; lane < 4; lane++)
        out->centre_of_mass[lane] = sum.centre_of_mass[lane] = per_mass * sum.centre_of_mass[lane];
    memset(out->inertia, 0, sizeof out->inertia);
    for (int32_t i = 0; i < list->count; i++)
        solid_inertia_add(list, i, sum.centre_of_mass, out_va + (uint32_t)offsetof(SolidProperties, inertia), work_va);
    return 0;
}

/* cdecl (list, out); plain ret; the frame lies below a 16-byte boundary, the work area in it */
void matrix_glue_solids_combine(void)
{
    const uint32_t entry = g_esp, list = guest_arg(0), out = guest_arg(1), frame = (entry - 4u) & ~0xFu;
    g_esp = frame - 0x80u;
    g_eax = solids_combine(GUEST(const SolidPartList, list), out, frame - 0x50u);
    g_esp = entry;
    guest_return(0);
}

/* the output; the two words in it that are not written are named as well */
int matrix_writes_solids_combine(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(1), sizeof(SolidProperties));
}

/* 0x000C2A70: add to the body's accumulator (a vector) the effect of a vector v through its
 * three rows A, B, C (a 3x4 block of floats) and its per-axis scale D:
 *   t = (A.v, B.v, C.v, C.v)        each dot is (r.x v.x + r.y v.y) + r.z v.z
 *   w = D * t                        lane by lane
 *   accumulator += (A w.x + B w.y) + C w.z       all four lanes
 * All plain float (SSE) arithmetic, in the original's order. */
typedef struct {
    uint8_t unknown_0x00[0x50];
    float   accumulator[4];      /* +0x50 */
    uint8_t unknown_0x60[0x20];
    float   rows[3][4];          /* +0x80  A, B, C */
    uint8_t unknown_0xB0[0x30];
    float   scale[4];            /* +0xE0  D */
} RotatedBody;
_Static_assert(offsetof(RotatedBody, accumulator) == 0x50, "RotatedBody layout");
_Static_assert(offsetof(RotatedBody, rows) == 0x80, "RotatedBody layout");
_Static_assert(offsetof(RotatedBody, scale) == 0xE0, "RotatedBody layout");

static void rotated_body_accumulate(RotatedBody *b, const float v[4])
{
    float t[4], w[4], sum[4];
    for (int lane = 0; lane < 3; lane++)
        t[lane] = (b->rows[lane][0] * v[0] + b->rows[lane][1] * v[1]) + b->rows[lane][2] * v[2];
    t[3] = t[2];
    for (int lane = 0; lane < 4; lane++)
        w[lane] = b->scale[lane] * t[lane];
    for (int lane = 0; lane < 4; lane++) {
        sum[lane] = b->rows[0][lane] * w[0];
        sum[lane] = sum[lane] + b->rows[1][lane] * w[1];
        sum[lane] = sum[lane] + b->rows[2][lane] * w[2];
        b->accumulator[lane] = b->accumulator[lane] + sum[lane];
    }
}

/* thiscall, (pointer to the vector); ret 4; eax = that pointer */
void matrix_glue_rotated_body_accumulate(void)
{
    uint32_t v = guest_arg(0);
    rotated_body_accumulate(GUEST(RotatedBody, g_ecx), GUEST(const float, v));
    g_eax = v;
    guest_return(4);
}

int matrix_writes_rotated_body_accumulate(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(RotatedBody, accumulator),
                           sizeof(((RotatedBody *)0)->accumulator));
}

/* ------------------------------------------------ a rigid body's motion through one step */

/* 0x000C2DE0, 0x000C2FA0 (slots of the motion vtables 0x00231D1C and 0x00231D9C): before the
 * contacts of a step are solved the motion takes its forces and gives the solver what it works
 * on; afterwards it takes the solver's velocities and moves by them. Vectors are four floats and
 * worked on as four; matrices are three rows of them. */
#define QUAT_PRODUCT_VA        0x000C0BF0u   /* thiscall (a, b): this = a (x) b */
#define QUAT_NORMALIZE_VA      0x000B87B0u   /* thiscall () */
#define QUAT_TO_ROWS_VA        0x000B8690u   /* thiscall (quaternion) */
#define ROWS_TRANSPOSE_VA      0x000C80F0u   /* thiscall (rows) */
#define MOTION_TURN_IMPULSE_VA 0x000C2A70u   /* thiscall (vector): RotatedBody.accumulator += */
#define MOTION_LANES 4

typedef struct { float seconds; } MotionStep;
typedef struct {
    uint8_t unknown_0x00[0x0C];
    float   reach;                       /* +0x0C  how far its shape goes from its centre */
    uint8_t unknown_0x10[4];
    float   damping, turn_damping;       /* +0x14, +0x18 */
    uint8_t unknown_0x1C[4];
    float   local_centre[MOTION_LANES];  /* +0x20  in the body's frame; its last lane: */
} MotionHead;                            /*        +0x2C  one over the mass */
typedef struct {
    MotionHead head;
    float   turn[MOTION_LANES];          /* +0x30  quaternion */
    float   velocity[MOTION_LANES];      /* +0x40 */
    float   turning[MOTION_LANES];       /* +0x50  angular velocity */
    float   old_centre[MOTION_LANES];    /* +0x60  its last lane: how far the turn swept the shape */
    float   centre[MOTION_LANES];        /* +0x70  of mass */
    float   rows[3][MOTION_LANES];       /* +0x80  the turn as a matrix, */
    float   position[MOTION_LANES];      /* +0xB0  and where the body's origin is */
    float   step_velocity[MOTION_LANES]; /* +0xC0  what the last step moved by */
    float   step_turning[MOTION_LANES];  /* +0xD0 */
    float   inverse_inertia[MOTION_LANES]; /* +0xE0 */
    float   force[MOTION_LANES];         /* +0xF0 */
    float   torque[MOTION_LANES];        /* +0x100  its last lane: 0 when there is none */
} StepMotion;
_Static_assert(offsetof(MotionHead, damping) == 0x14, "MotionHead layout");
_Static_assert(offsetof(StepMotion, turn) == 0x30, "StepMotion layout");
_Static_assert(offsetof(StepMotion, rows) == 0x80, "StepMotion layout");
_Static_assert(offsetof(StepMotion, force) == 0xF0, "StepMotion layout");
_Static_assert(sizeof(StepMotion) == 0x110, "StepMotion layout");

/* What the solver works on for one body, and the same 0x80 bytes when it is done. */
typedef struct {
    uint8_t kind;                        /* +0x00 */
    uint8_t unknown_0x01[0x0B];
    uint8_t field_0x0c;                  /* +0x0C */
    uint8_t unknown_0x0D[3];
    float   velocity[MOTION_LANES];      /* +0x10 */
    float   turning[MOTION_LANES];       /* +0x20  in the body's frame */
    float   inverse_inertia[MOTION_LANES]; /* +0x30 */
    float   centre[MOTION_LANES];        /* +0x40 */
    float   to_body[3][MOTION_LANES];    /* +0x50 */
} SolverBody;
typedef struct {
    uint8_t unknown_0x00[0x10];
    float   velocity[MOTION_LANES];      /* +0x10  to go on with */
    float   turning[MOTION_LANES];       /* +0x20  in the body's frame */
    uint8_t unknown_0x30[0x10];
    float   velocity_sum[MOTION_LANES];  /* +0x40  of every round of the solver */
    float   turning_sum[MOTION_LANES];   /* +0x50 */
} SolvedBody;
_Static_assert(sizeof(SolverBody) == 0x80, "SolverBody size");
_Static_assert(offsetof(SolverBody, field_0x0c) == 0x0C, "SolverBody layout");
_Static_assert(offsetof(SolvedBody, turning_sum) == 0x50, "SolvedBody layout");
enum { SOLVER_BODY_MOVES = 2 };

/* a += s * v, lane by lane */
static void lanes_add_scaled(float *a, float s, const float *v)
{
    for (int i = 0; i < MOTION_LANES; i++)
        a[i] = a[i] + s * v[i];
}

/* out = (row0 v.x + row1 v.y) + row2 v.z, all four lanes; `out` may be v */
static void lanes_through_rows(float *out, float rows[3][MOTION_LANES], const float *v)
{
    const float x = v[0], y = v[1], z = v[2];
    for (int i = 0; i < MOTION_LANES; i++)
        out[i] = (rows[0][i] * x + rows[1][i] * y) + rows[2][i] * z;
}

/* v *= 1 - seconds * damping, or 0 when that is below it (a NaN is not) */
static void lanes_damp(float *v, float seconds, float damping)
{
    double kept = x87_sub(1.0, x87_mul(seconds, damping));
    if (kept < 0.0)
        kept = 0.0;
    for (int i = 0; i < MOTION_LANES; i++)
        v[i] = (float)kept * v[i];
}

/* 0x000C2DE0:
 *     velocity = (velocity + force * (seconds / mass) + gravity * seconds) damped
 *     turning  = (turning + the effect of torque * seconds) damped
 * The forces are used up. The solver gets the centre, the velocities, the inverse inertia and
 * the matrix the other way round. `scratch` is room for a vector. */
static void motion_before_solving(uint32_t motion_va, const MotionStep *step, const float *gravity,
                                  uint32_t solver_va, uint32_t scratch)
{
    StepMotion *m = GUEST(StepMotion, motion_va);
    SolverBody *body = GUEST(SolverBody, solver_va);
    const uint32_t rows = motion_va + (uint32_t)offsetof(StepMotion, rows);
    const float seconds = step->seconds;
    float *impulse = GUEST(float, scratch);

    lanes_add_scaled(m->velocity, (float)x87_mul(seconds, m->head.local_centre[3]), m->force);
    lanes_add_scaled(m->velocity, seconds, gravity);
    lanes_damp(m->velocity, seconds, m->head.damping);
    memset(m->force, 0, sizeof m->force);
    if (m->torque[3] != 0.0f) {
        for (int i = 0; i < MOTION_LANES; i++)
            impulse[i] = seconds * m->torque[i];
        guest_thiscall(MOTION_TURN_IMPULSE_VA, motion_va, 1, &scratch);
        memset(m->torque, 0, sizeof m->torque);
    }
    lanes_damp(m->turning, seconds, m->head.turn_damping);

    guest_thiscall(ROWS_TRANSPOSE_VA, solver_va + (uint32_t)offsetof(SolverBody, to_body), 1, &rows);
    body->kind = SOLVER_BODY_MOVES;
    memcpy(body->inverse_inertia, m->inverse_inertia, sizeof body->inverse_inertia);
    memcpy(body->velocity, m->velocity, sizeof body->velocity);
    memcpy(body->centre, m->centre, sizeof body->centre);
    lanes_through_rows(body->turning, body->to_body, m->turning);
    body->field_0x0c = 0;
}

/* thiscall (step, gravity, solver body); ret 0xC; eax = the solver body after this one. The 16-byte
 * aligned frame is 0x24 bytes and three saved registers, the vector 0x10 bytes into it. */
void matrix_glue_motion_before_solving(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x30u;
    const uint32_t step = guest_arg(0), gravity = guest_arg(1), solver = guest_arg(2);
    g_esp = frame;
    motion_before_solving(g_ecx, GUEST(const MotionStep, step), GUEST(const float, gravity), solver, frame + 0x10u);
    g_esp = entry;
    g_eax = solver + (uint32_t)sizeof(SolverBody);
    guest_return(12);
}

int matrix_writes_motion_before_solving(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(StepMotion, velocity), 2 * sizeof(float) * MOTION_LANES);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(StepMotion, force), 2 * sizeof(float) * MOTION_LANES);
    return add_write_range(out, max, n, guest_arg(2), sizeof(SolverBody));
}

/* The turn after `seconds` of turning, q = normalised (q + (turning / 2) (x) q * seconds), and its
 * matrix. `half_va` and `change_va` are room for a vector and a quaternion. */
static void motion_turn_on(uint32_t motion_va, const MotionStep *step, uint32_t half_va, uint32_t change_va)
{
    StepMotion *m = GUEST(StepMotion, motion_va);
    const uint32_t turn = motion_va + (uint32_t)offsetof(StepMotion, turn);
    const uint32_t args[2] = { half_va, turn };
    float *half = GUEST(float, half_va);
    for (int i = 0; i < 3; i++)
        half[i] = 0.5f * m->turning[i];
    half[3] = 0.0f;
    guest_thiscall(QUAT_PRODUCT_VA, change_va, 2, args);
    lanes_add_scaled(m->turn, step->seconds, GUEST(const float, change_va));
    guest_thiscall(QUAT_NORMALIZE_VA, turn, 0, NULL);
    guest_thiscall(QUAT_TO_ROWS_VA, motion_va + (uint32_t)offsetof(StepMotion, rows), 1, &turn);
}

/* 0x000C2FA0: move by the average of what the solver's rounds gave (sum * share, the turning out of
 * the body's frame), then keep the velocities it ended with:
 *     centre = centre + velocity * seconds,  swept = (reach * seconds) * |turning|
 *     position = centre - matrix * local centre                                        */
static void motion_after_solving(uint32_t motion_va, const MotionStep *step, float share, const SolvedBody *solved,
                                 uint32_t half_va, uint32_t change_va)
{
    StepMotion *m = GUEST(StepMotion, motion_va);
    float offset[MOTION_LANES];
    lanes_through_rows(m->turning, m->rows, solved->turning_sum);
    for (int i = 0; i < MOTION_LANES; i++) {
        m->velocity[i] = share * solved->velocity_sum[i];
        m->turning[i] = share * m->turning[i];
    }
    memcpy(m->step_velocity, m->velocity, sizeof m->step_velocity);
    memcpy(m->step_turning, m->turning, sizeof m->step_turning);
    memcpy(m->old_centre, m->centre, sizeof m->old_centre);
    lanes_add_scaled(m->centre, step->seconds, m->velocity);

    const float *w = m->turning;
    const float speed = sqrtf(w[2] * w[2] + (w[1] * w[1] + w[0] * w[0]));
    m->old_centre[3] = (float)x87_mul(x87_mul(m->head.reach, step->seconds), speed);
    motion_turn_on(motion_va, step, half_va, change_va);

    lanes_through_rows(offset, m->rows, m->head.local_centre);
    for (int i = 0; i < MOTION_LANES; i++)
        m->position[i] = m->centre[i] - offset[i];
    m->centre[3] = 1.0f;
    memcpy(m->velocity, solved->velocity, sizeof(float) * 3);
    lanes_through_rows(m->turning, m->rows, solved->turning);
    m->velocity[3] = m->turning[3] = 0.0f;
}

/* thiscall (step, share: a float, solved body); ret 0xC; eax = the solved body after this one. The
 * frame is as above, with the quaternion 0x20 bytes into it. */
void matrix_glue_motion_after_solving(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x30u;
    const uint32_t step = guest_arg(0), solved = guest_arg(2);
    const float share = *GUEST(const float, entry + 8u);
    g_esp = frame;
    motion_after_solving(g_ecx, GUEST(const MotionStep, step), share, GUEST(const SolvedBody, solved),
                         frame + 0x10u, frame + 0x20u);
    g_esp = entry;
    g_eax = solved + (uint32_t)sizeof(SolverBody);
    guest_return(12);
}

/* from the turn up to the inverse inertia */
int matrix_writes_motion_after_solving(GuestRange *out, int max)
{
    const uint32_t first = (uint32_t)offsetof(StepMotion, turn);
    return add_write_range(out, max, 0, g_ecx + first, (uint32_t)offsetof(StepMotion, inverse_inertia) - first);
}

/* 0x001720E0: the plane through three points A, B, C (aligned 4-vectors the object points to):
 *   a = A - B, b = B - C, n = a x b          (lane 3 is a3 b3 - a3 b3)
 *   s = n.z^2 + (n.y^2 + n.x^2), r = rsqrt(s), k = (0.5 r)(3 - (s r) r)    (estimate + Newton step)
 *   normal = k n (all four lanes),  d = (normal.z A.z) + ((normal.y A.y) + (normal.x A.x))
 * SSE throughout; the rsqrtss estimate is the toolkit's model, as the generated code uses. */
typedef struct {
    float    normal[4];          /* +0x00 */
    float    d;                  /* +0x10 */
    uint32_t point_a;            /* +0x14  Quat * */
    uint8_t  unknown_0x18[0x0C];
    uint32_t point_b;            /* +0x24  Quat * */
    uint8_t  unknown_0x28[0x0C];
    uint32_t point_c;            /* +0x34  Quat * */
} PointPlane;
_Static_assert(offsetof(PointPlane, d) == 0x10, "PointPlane layout");
_Static_assert(offsetof(PointPlane, point_a) == 0x14, "PointPlane layout");
_Static_assert(offsetof(PointPlane, point_b) == 0x24, "PointPlane layout");
_Static_assert(offsetof(PointPlane, point_c) == 0x34, "PointPlane layout");

static void point_plane_from_points(PointPlane *p)
{
    const Quat *pb = GUEST(const Quat, p->point_b), *pa = GUEST(const Quat, p->point_a), *pc = GUEST(const Quat, p->point_c);
    float a[4] = { pa->x - pb->x, pa->y - pb->y, pa->z - pb->z, pa->w - pb->w };
    float b[4] = { pb->x - pc->x, pb->y - pc->y, pb->z - pc->z, pb->w - pc->w };
    float n[4] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0], a[3] * b[3] - a[3] * b[3] };
    float s = n[2] * n[2] + (n[1] * n[1] + n[0] * n[0]);
    float r = sse_rsqrtss(s);
    float k = (0.5f * r) * (3.0f - (s * r) * r);
    float m[4];

    for (int i = 0; i < 4; i++)
        p->normal[i] = k * n[i];
    pa = GUEST(const Quat, p->point_a);          /* read again after the store, as the original does */
    m[0] = p->normal[0] * pa->x;
    m[1] = p->normal[1] * pa->y;
    m[2] = p->normal[2] * pa->z;
    p->d = m[2] + (m[1] + m[0]);
}

/* thiscall, no arguments. The result register is the address of a local, which no caller reads:
 * not compared (the row is RET_VOID) and left alone. */
void matrix_glue_point_plane_from_points(void)
{
    point_plane_from_points(GUEST(PointPlane, g_ecx));
    guest_return(0);
}

int matrix_writes_point_plane_from_points(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, offsetof(PointPlane, point_a));
}

/* 0x00172430: (re)build the four planes of an object from its points. The object keeps an
 * array of four 0x50-byte plane records (+0x1B0) and a points array (+0x2100); its count
 * (+0x1B4) is set to four. Each record is made a ring of three corners (point, next corner,
 * a second reference, the record), the points and references coming from the 12-dword table
 * per corner at 0x0023A9A8 (point = table[0] + points; reference = table[1] + table[2] +
 * records + the corners' offset). The fourth plane is then computed (0x001720E0) and
 *   side = (P0 - P2).normal      (lane products, then z + (y + x), single precision)
 * and when side > 0 (not for 0, negative or NaN) the corner points are re-pointed: P2 for
 * the first corner of planes 0, 1, 2; P0 for the first of plane 3, the second of plane 1
 * and the third of plane 0. Finally all four planes are computed. */
#define PLANE_COUNT       4
#define PLANE_CORNERS     3
#define CORNER_TABLE_VA   0x0023A9A8u

typedef struct { uint32_t point, next, reference, record; } PlaneCorner;
typedef struct {
    float       normal[4];                   /* +0x00 */
    float       d;                           /* +0x10 */
    PlaneCorner corners[PLANE_CORNERS];      /* +0x14 */
    uint8_t     flag;                        /* +0x44 */
    uint8_t     unknown_0x45[0x50 - 0x45];
} PlaneRecord;
typedef struct { uint32_t point_offset, reference_base, reference_extra; } CornerInit;
typedef struct {
    uint8_t  unknown_0x00[0x1B0];
    uint32_t planes;                         /* +0x1B0  PlaneRecord[] */
    uint32_t plane_count;                    /* +0x1B4 */
    uint8_t  unknown_0x1B8[0x2100 - 0x1B8];
    uint32_t points;                         /* +0x2100  Quat[] */
} PlaneSet;
_Static_assert(sizeof(PlaneRecord) == 0x50, "PlaneRecord layout");
_Static_assert(offsetof(PlaneRecord, corners) == 0x14, "PlaneRecord layout");
_Static_assert(offsetof(PlaneRecord, flag) == 0x44, "PlaneRecord layout");
_Static_assert(offsetof(PointPlane, point_a) == offsetof(PlaneRecord, corners[0].point), "corner 0 is point_a");
_Static_assert(offsetof(PointPlane, point_b) == offsetof(PlaneRecord, corners[1].point), "corner 1 is point_b");
_Static_assert(offsetof(PointPlane, point_c) == offsetof(PlaneRecord, corners[2].point), "corner 2 is point_c");
_Static_assert(offsetof(PlaneSet, planes) == 0x1B0 && offsetof(PlaneSet, points) == 0x2100, "PlaneSet layout");

static uint32_t plane_va(uint32_t planes, int i)
{
    return planes + (uint32_t)i * (uint32_t)sizeof(PlaneRecord);
}

enum { LAST_PLANE = PLANE_COUNT - 1 };

/* one record: its corners linked in a ring, each pointing back at it and at its points */
static const CornerInit *plane_init(uint32_t planes, uint32_t points, int k, const CornerInit *init)
{
    uint32_t va = plane_va(planes, k);
    PlaneRecord *r = GUEST(PlaneRecord, va);

    r->corners[0].next = va + (uint32_t)offsetof(PlaneRecord, corners[1]);
    r->corners[1].next = va + (uint32_t)offsetof(PlaneRecord, corners[2]);
    r->flag = 0;
    r->corners[2].next = va + (uint32_t)offsetof(PlaneRecord, corners[0]);
    for (int c = 0; c < PLANE_CORNERS; c++, init++) {
        r->corners[c].record = va;
        r->corners[c].point = init->point_offset + points;
        r->corners[c].reference = init->reference_extra + init->reference_base + planes
                                  + (uint32_t)offsetof(PlaneRecord, corners);
    }
    return init;
}

/* which side of the last plane the first point is on, relative to the third */
static float plane_side(uint32_t planes, const Quat *p)
{
    const PlaneRecord *last = GUEST(const PlaneRecord, plane_va(planes, LAST_PLANE));
    float m[4];

    m[0] = (p[0].x - p[2].x) * last->normal[0];
    m[1] = (p[0].y - p[2].y) * last->normal[1];
    m[2] = (p[0].z - p[2].z) * last->normal[2];
    return m[2] + (m[1] + m[0]);
}

static void plane_reroute(uint32_t planes, uint32_t points)
{
    uint32_t p2 = points + 2u * (uint32_t)sizeof(Quat);

    GUEST(PlaneRecord, plane_va(planes, 0))->corners[0].point = p2;
    GUEST(PlaneRecord, plane_va(planes, 1))->corners[0].point = p2;
    GUEST(PlaneRecord, plane_va(planes, 2))->corners[0].point = p2;
    GUEST(PlaneRecord, plane_va(planes, 3))->corners[0].point = points;
    GUEST(PlaneRecord, plane_va(planes, 1))->corners[1].point = points;
    GUEST(PlaneRecord, plane_va(planes, 0))->corners[2].point = points;
}

static void plane_set_rebuild(PlaneSet *o)
{
    const CornerInit *init = GUEST(const CornerInit, CORNER_TABLE_VA);
    uint32_t planes = o->planes, points = o->points;

    o->plane_count = PLANE_COUNT;
    for (int k = 0; k < PLANE_COUNT; k++)
        init = plane_init(planes, points, k, init);
    point_plane_from_points(GUEST(PointPlane, plane_va(planes, LAST_PLANE)));
    if (plane_side(planes, GUEST(const Quat, points)) > 0.0f)
        plane_reroute(planes, points);
    for (int k = 0; k < PLANE_COUNT; k++)
        point_plane_from_points(GUEST(PointPlane, plane_va(planes, k)));
}

/* thiscall, no arguments; ret. The result register is residue of the last plane (a stack
 * address in the callee's frame) and the caller ignores it: left alone, the row is RET_VOID. */
void matrix_glue_plane_set_rebuild(void)
{
    plane_set_rebuild(GUEST(PlaneSet, g_ecx));
    guest_return(0);
}

int matrix_writes_plane_set_rebuild(GuestRange *out, int max)
{
    const PlaneSet *o = GUEST(const PlaneSet, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlaneSet, plane_count), sizeof(uint32_t));
    return add_write_range(out, max, n, o->planes, PLANE_COUNT * (uint32_t)sizeof(PlaneRecord));
}

/* 0x00171160: constructor of the search hull that plane_set_rebuild (0x00172430) and the
 * hull routines work on, from the four corners of a tetrahedron. It holds three arrays
 * with room inside the object: 100 face pointers, 100 faces and 55 points. Each array is
 * a pointer, a count and a capacity whose top bit says the storage is the object's own.
 * The four corners become the first points, each with a cleared marker, and the four
 * faces are built from them. Returns the object. (The original registers an exception
 * frame and takes it down again.) */
#define PLANE_SET_REBUILD_VA    0x00172430u
#define HULL_FACE_CAPACITY      100
#define HULL_POINT_CAPACITY     55
#define HULL_START_POINTS       4
#define ARRAY_STORAGE_INSIDE    0x80000000u

typedef struct { uint32_t data, count, capacity; } HullArray;
typedef struct {
    Quat     position;                                  /* +0x00 */
    uint32_t marker;                                    /* +0x10 */
    uint8_t  unknown_0x14[0x0C];
} HullPoint;
typedef struct {
    uint8_t     unknown_0x0000[8];
    HullArray   face_list;                              /* +0x0008 */
    uint32_t    face_list_storage[HULL_FACE_CAPACITY];  /* +0x0014 */
    uint8_t     unknown_0x01A4[0x0C];
    HullArray   faces;                                  /* +0x01B0 */
    uint8_t     unknown_0x01BC[4];
    PlaneRecord face_storage[HULL_FACE_CAPACITY];       /* +0x01C0 */
    HullArray   points;                                 /* +0x2100 */
    uint8_t     unknown_0x210C[4];
    HullPoint   point_storage[HULL_POINT_CAPACITY];     /* +0x2110 */
} SearchHull;
_Static_assert(sizeof(HullPoint) == 0x20, "HullPoint layout");
_Static_assert(offsetof(SearchHull, face_list_storage) == 0x14, "SearchHull layout");
_Static_assert(offsetof(SearchHull, faces) == offsetof(PlaneSet, planes), "SearchHull layout");
_Static_assert(offsetof(SearchHull, face_storage) == 0x1C0, "SearchHull layout");
_Static_assert(offsetof(SearchHull, points) == offsetof(PlaneSet, points), "SearchHull layout");
_Static_assert(offsetof(SearchHull, point_storage) == 0x2110, "SearchHull layout");

static void hull_array_start(HullArray *a, uint32_t storage, uint32_t capacity)
{
    a->data = storage;
    a->count = 0;
    a->capacity = ARRAY_STORAGE_INSIDE | capacity;
}

static void search_hull_construct(uint32_t self, const uint32_t corners[HULL_START_POINTS])
{
    SearchHull *hull = GUEST(SearchHull, self);

    hull_array_start(&hull->face_list, self + (uint32_t)offsetof(SearchHull, face_list_storage), HULL_FACE_CAPACITY);
    hull_array_start(&hull->faces, self + (uint32_t)offsetof(SearchHull, face_storage), HULL_FACE_CAPACITY);
    hull_array_start(&hull->points, self + (uint32_t)offsetof(SearchHull, point_storage), HULL_POINT_CAPACITY);
    hull->points.count = HULL_START_POINTS;
    for (int i = 0; i < HULL_START_POINTS; i++) {
        HullPoint *point = &GUEST(HullPoint, hull->points.data)[i];
        point->position = *GUEST(const Quat, corners[i]);
        point->marker = 0;
    }
    guest_thiscall(PLANE_SET_REBUILD_VA, self, 0, NULL);
}

/* thiscall, four corners by pointer; eax = the object; ret 0x10 */
void matrix_glue_search_hull_construct(void)
{
    const uint32_t self = g_ecx;
    const uint32_t corners[HULL_START_POINTS] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    search_hull_construct(self, corners);
    g_eax = self;
    guest_return(16);
}

/* the three array headers, the four points, and the four faces plane_set_rebuild fills:
 * all inside the object, because the constructor has just pointed the arrays there */
int matrix_writes_search_hull_construct(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SearchHull, face_list), sizeof(HullArray));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SearchHull, faces), sizeof(HullArray));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SearchHull, points), sizeof(HullArray));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SearchHull, point_storage),
                        HULL_START_POINTS * (uint32_t)sizeof(HullPoint));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SearchHull, face_storage),
                           PLANE_COUNT * (uint32_t)sizeof(PlaneRecord));
}

/* 0x000E1730: copy a 4x4 matrix, scaling its upper-left 3x3 by a factor (rows 0-2, columns
 * 0-2: dst = src * scale, single precision); every other element is copied as it is. ecx =
 * the destination, edx = the source, one argument: the scale. Returns the last word the
 * routine reads from the source's fourth row before the final one (src[3][2], as bits). */
enum { SCALED_ROWS = 3, SCALED_COLUMNS = 3, MATRIX_SIDE = 4 };

static uint32_t matrix_copy_scaling_3x3(Mat4 *dst, const Mat4 *src, float scale)
{
    uint32_t last_word = 0;
    for (int r = 0; r < MATRIX_SIDE; r++) {
        for (int c = 0; c < MATRIX_SIDE; c++) {
            if (r < SCALED_ROWS && c < SCALED_COLUMNS)
                dst->m[r][c] = src->m[r][c] * scale;
            else
                memcpy(&dst->m[r][c], &src->m[r][c], sizeof(float));
        }
    }
    memcpy(&last_word, &src->m[MATRIX_SIDE - 1][MATRIX_SIDE - 2], sizeof last_word);
    return last_word;
}

/* custom convention: ecx = destination, edx = source, one stack argument (the scale, a float
 * by value); ret 4 */
void matrix_glue_copy_scaling_3x3(void)
{
    uint32_t dst = g_ecx, src = g_edx, scale_bits = guest_arg(0);
    float scale;
    memcpy(&scale, &scale_bits, sizeof scale);
    g_eax = matrix_copy_scaling_3x3(GUEST(Mat4, dst), GUEST(const Mat4, src), scale);
    guest_return(4);
}

int matrix_writes_copy_scaling_3x3(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Mat4));
}

/* 0x001A6380: the world box of a point with an extent. The half size of each lane is
 *   (|row0 * extent.x| + |row1 * extent.y|) + (|row2 * extent.z| + margin)
 * (the rows of the matrix, lane by lane), the centre is the point through the matrix,
 *   (row0 * x + row1 * y) + (row2 * z + row3),
 * and the box is {centre - half, centre + half}. The half size is stored first (min as its
 * negation, max), then the centre is read and added (kept: a point inside the output would
 * see the half size). */
static void world_box_of_extent_and_point(const Mat4 *M, const Quat *extent, const Quat *point,
                                          float margin, Bounds4 *out)
{
    float half[4], neg_half[4], centre[4], lo[4], hi[4];
    for (int c = 0; c < 4; c++) {
        half[c] = (fabsf(M->m[0][c] * extent->x) + fabsf(M->m[1][c] * extent->y))
                  + (fabsf(M->m[2][c] * extent->z) + margin);
        neg_half[c] = -half[c];
    }
    store4(&out->max, half);
    store4(&out->min, neg_half);
    for (int c = 0; c < 4; c++)
        centre[c] = (M->m[0][c] * point->x + M->m[1][c] * point->y) + (M->m[2][c] * point->z + M->m[3][c]);
    hi[0] = out->max.x + centre[0]; hi[1] = out->max.y + centre[1];
    hi[2] = out->max.z + centre[2]; hi[3] = out->max.w + centre[3];
    store4(&out->max, hi);
    lo[0] = out->min.x + centre[0]; lo[1] = out->min.y + centre[1];
    lo[2] = out->min.z + centre[2]; lo[3] = out->min.w + centre[3];
    store4(&out->min, lo);
}

/* cdecl, (matrix, extent, point, margin as a float by value, out); ret. eax is the matrix
 * pointer (the first argument, loaded and never replaced). */
void matrix_glue_world_box_of_extent_and_point(void)
{
    uint32_t margin_bits = guest_arg(3);
    float margin;
    memcpy(&margin, &margin_bits, sizeof margin);
    g_eax = guest_arg(0);
    world_box_of_extent_and_point(GUEST(const Mat4, guest_arg(0)), GUEST(const Quat, guest_arg(1)),
                                  GUEST(const Quat, guest_arg(2)), margin, GUEST(Bounds4, guest_arg(4)));
    guest_return(0);
}

int matrix_writes_world_box_of_extent_and_point(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(4), sizeof(Bounds4));
}

/* 0x000E4D50: the object's local z axis in world space: the unit vector (0, 0, 1)
 * turned by the quaternion argument, stored as the object's direction. The turn is
 * vec3_rotate_by_quat (0x000D5D30), reached by a guest call: it works through guest
 * addresses, so the vectors live in the frame passed in. */
typedef struct { uint8_t unknown_0x00[0x28]; Vec3 z_axis; } ZAxisObject;   /* +0x28 */
_Static_assert(offsetof(ZAxisObject, z_axis) == 0x28, "ZAxisObject layout");

typedef struct { Vec3 unit_z; Vec3 turned; } ZAxisFrame;
#define VEC3_ROTATE_BY_QUAT_VA 0x000D5D30u

static void object_set_z_axis(uint32_t self, uint32_t q_va, uint32_t frame_va)
{
    ZAxisFrame *frame = GUEST(ZAxisFrame, frame_va);
    frame->unit_z.x = 0.0f;
    frame->unit_z.y = 0.0f;
    frame->unit_z.z = *GUEST(const float, GAME_FLOAT_1_VA);
    uint32_t args[1] = { q_va };
    guest_call(VEC3_ROTATE_BY_QUAT_VA, frame_va + offsetof(ZAxisFrame, turned),
               frame_va + offsetof(ZAxisFrame, unit_z), 1, args);
    GUEST(ZAxisObject, self)->z_axis = frame->turned;
}

/* thiscall(q); ret 4. eax is the quaternion pointer, as the rotation leaves it. The
 * original's locals sit 0x18 bytes below the entry esp. */
void matrix_glue_object_set_z_axis(void)
{
    uint32_t entry = g_esp, self = g_ecx, q = guest_arg(0);
    uint32_t frame = entry - sizeof(ZAxisFrame);
    g_esp = frame - 4u;
    object_set_z_axis(self, q, frame);
    g_esp = entry;
    g_eax = q;
    guest_return(4);
}

int matrix_writes_object_set_z_axis(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + offsetof(ZAxisObject, z_axis), sizeof(Vec3));
}

/* 0x00107A90: the matrix an object composes with another's. `out` receives the matrix at
 * +0x50 of the object's base (the pointer in its first word); given another object that
 * is not the base itself, it receives that object's matrix times the base's, built in a
 * scratch matrix of the frame first (kept). Returns `out`. */
#define MAT4_MULTIPLY_VA 0x000D6480u   /* ecx = out, edx = a, (b): out = a x b */
#define MAT4_COPY_VA     0x000D6100u   /* ecx = dst, edx = src: 64 bytes */

typedef struct { uint8_t unknown_0x00[0x50]; Mat4 matrix; } MatrixBase;
typedef struct { uint32_t base; } MatrixOwner;
_Static_assert(offsetof(MatrixBase, matrix) == 0x50, "MatrixBase layout");

static void object_composed_matrix(uint32_t self, uint32_t out, uint32_t other, uint32_t scratch)
{
    const uint32_t base = GUEST(const MatrixOwner, self)->base;
    const uint32_t base_matrix = base + (uint32_t)offsetof(MatrixBase, matrix);
    uint32_t source = base_matrix;
    if (other != 0 && other != base) {
        const uint32_t other_matrix = other + (uint32_t)offsetof(MatrixBase, matrix);
        guest_call(MAT4_MULTIPLY_VA, scratch, other_matrix, 1, &base_matrix);
        source = scratch;
    }
    guest_call(MAT4_COPY_VA, out, source, 0, NULL);
}

/* thiscall, two arguments (out, other); ret 8; eax = out. The original aligns its frame to
 * 16 bytes: the scratch matrix is the 0x40 bytes under it, and the calls are made from 0x10
 * below that. */
void matrix_glue_object_composed_matrix(void)
{
    const uint32_t self = g_ecx, out = guest_arg(0), other = guest_arg(1), entry_esp = g_esp;
    const uint32_t frame = (entry_esp - 4u) & ~15u;
    g_esp = frame - 0x50u;
    object_composed_matrix(self, out, other, frame - 0x40u);
    g_esp = entry_esp;
    g_eax = out;
    guest_return(8);
}

int matrix_writes_object_composed_matrix(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(Mat4));
}

/* 0x000F2850: refresh a placed node's world matrix and scale from its own placement: the
 * rotation of its orientation quaternion with each rotation row scaled by the node's
 * scale, then the node's position as the translation row. With a parent the world matrix
 * is that matrix times the parent's (0x000D6480) and the world scale the parent's times
 * its own; without one it is a copy (0x000D6100) and the node's own scale. The inverse
 * of the world scale is stored beside it. The matrix is built in a scratch matrix of the
 * frame. */
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t parent;             /* +0x08  the parent node, or 0 */
    uint8_t  unknown_0x0C[0x14];
    Vec3     position;           /* +0x20 */
    uint32_t unknown_0x2C;
    float    scale;              /* +0x30 */
    float    world_scale;        /* +0x34 */
    float    inverse_world_scale;/* +0x38 */
    uint32_t unknown_0x3C;
    Quat     orientation;        /* +0x40 */
    Mat4     world;              /* +0x50 */
} PlacedNode;
_Static_assert(offsetof(PlacedNode, parent) == 0x08, "PlacedNode layout");
_Static_assert(offsetof(PlacedNode, position) == 0x20, "PlacedNode layout");
_Static_assert(offsetof(PlacedNode, scale) == 0x30, "PlacedNode layout");
_Static_assert(offsetof(PlacedNode, orientation) == 0x40, "PlacedNode layout");
_Static_assert(offsetof(PlacedNode, world) == 0x50, "PlacedNode layout");

static void placed_node_update_world(uint32_t self, uint32_t scratch_va)
{
    PlacedNode *node = GUEST(PlacedNode, self);
    Mat4 *local = GUEST(Mat4, scratch_va);
    const uint32_t world_va = self + (uint32_t)offsetof(PlacedNode, world);
    float scale;

    quat_to_mat4(local, &node->orientation);
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 3; col++)
            local->m[row][col] = node->scale * local->m[row][col];
    local->m[3][0] = node->position.x;
    local->m[3][1] = node->position.y;
    local->m[3][2] = node->position.z;

    if (node->parent) {
        const uint32_t parent_world = node->parent + (uint32_t)offsetof(PlacedNode, world);
        guest_call(MAT4_MULTIPLY_VA, world_va, scratch_va, 1, &parent_world);
        scale = GUEST(const PlacedNode, node->parent)->scale * node->scale;
    } else {
        guest_call(MAT4_COPY_VA, world_va, scratch_va, 0, NULL);
        scale = node->scale;
    }
    node->world_scale = scale;
    node->inverse_world_scale = *GUEST(const float, GAME_FLOAT_1_VA) / scale;
}

/* thiscall, no arguments; plain ret. The original aligns its frame to 16 bytes; the scratch
 * matrix is the 0x40 bytes under it, and the calls are made from 0x10 below that. */
void matrix_glue_placed_node_update_world(void)
{
    const uint32_t self = g_ecx, entry_esp = g_esp;
    const uint32_t frame = (entry_esp - 4u) & ~15u;
    g_esp = frame - 0x50u;
    placed_node_update_world(self, frame - 0x40u);
    g_esp = entry_esp;
    guest_return(0);
}

int matrix_writes_placed_node_update_world(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacedNode, world_scale),
                            2u * sizeof(float));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlacedNode, world), sizeof(Mat4));
}

/* 0x000F55E0: the plane a holder's target faces, in its node's frame, written to `out`.
 * With a target that is active: the node's inverse world matrix is refreshed first when
 * the node's flag 0x10 says it is stale (0x000D69B0, clearing the flag); the target's
 * world matrix times it (0x000D6480) gives a matrix whose third row is the facing; the
 * facing is scaled by 1 / |facing|^2 (kept: not 1 / |facing|) and is the plane's normal,
 * and the plane's offset is minus the dot product of the matrix's translation row with it.
 * `*target_out` receives the target's record address (target + 0x1C), or 0 with no
 * target (then the plane is (0, 0, 0, 1)). */
#define MAT4_INVERSE_RIGID_VA 0x000D69B0u   /* ecx = out, edx = source */
#define VEC3_LENGTH_SQ_VA     0x000D4EA0u   /* ecx = vector; ST0 */
#define VEC3_SCALE_BY_VA      0x000D4A90u   /* ecx = vector, (float) */
#define VEC3_DOT_VA           0x000D4DD0u   /* ecx = a, edx = b; ST0 */
#define NODE_INVERSE_STALE    0x10u

typedef struct {
    uint8_t unknown_0x00[0x2C];
    uint32_t flags;              /* +0x2C */
    uint8_t unknown_0x30[0x20];
    Mat4 world;                  /* +0x50 */
    Mat4 inverse_world;          /* +0x90 */
} FacingNode;
typedef struct {
    uint8_t unknown_0x00[0x1C];
    uint32_t record;             /* +0x1C  the record's first word; its address is handed back */
    uint8_t unknown_0x20[0x30];
    Mat4 world;                  /* +0x50 */
    uint8_t unknown_0x90[4];
    uint8_t active;              /* +0x94 */
} FacingTarget;
typedef struct {
    uint8_t unknown_0x00[0x8C];
    uint32_t node;               /* +0x8C */
    uint32_t unknown_0x90;
    uint32_t target;             /* +0x94 */
} FacingHolder;
_Static_assert(offsetof(FacingNode, flags) == 0x2C, "FacingNode layout");
_Static_assert(offsetof(FacingNode, world) == 0x50, "FacingNode layout");
_Static_assert(offsetof(FacingNode, inverse_world) == 0x90, "FacingNode layout");
_Static_assert(offsetof(FacingTarget, record) == 0x1C, "FacingTarget layout");
_Static_assert(offsetof(FacingTarget, world) == 0x50, "FacingTarget layout");
_Static_assert(offsetof(FacingTarget, active) == 0x94, "FacingTarget layout");
_Static_assert(offsetof(FacingHolder, node) == 0x8C, "FacingHolder layout");
_Static_assert(offsetof(FacingHolder, target) == 0x94, "FacingHolder layout");

/* 0x001A0090: replace a facing node's world matrix with the supplied matrix,
 * then rebuild its rigid inverse beside it. The inverse is the result. */
static uint32_t facing_node_set_world(uint32_t self, uint32_t source)
{
    const uint32_t world = self + (uint32_t)offsetof(FacingNode, world);
    const uint32_t inverse = self + (uint32_t)offsetof(FacingNode, inverse_world);
    guest_call(MAT4_COPY_VA, world, source, 0, NULL);
    return guest_call(MAT4_INVERSE_RIGID_VA, inverse, world, 0, NULL);
}

void matrix_glue_facing_node_set_world(void)
{
    const uint32_t self = g_ecx;
    const uint32_t source = guest_arg(0);
    g_eax = facing_node_set_world(self, source);
    guest_return(4);
}

int matrix_writes_facing_node_set_world(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0,
                            g_ecx + (uint32_t)offsetof(FacingNode, world), sizeof(Mat4));
    return add_write_range(out, max, n,
                           g_ecx + (uint32_t)offsetof(FacingNode, inverse_world), sizeof(Mat4));
}

static void holder_facing_plane(uint32_t holder_va, float plane[4], uint32_t *target_out,
                                uint32_t local_va, uint32_t facing_va)
{
    const FacingHolder *holder = GUEST(const FacingHolder, holder_va);
    FacingNode *node = GUEST(FacingNode, holder->node);
    const Mat4 *local = GUEST(const Mat4, local_va);
    float *facing = GUEST(float, facing_va);
    uint32_t inverse_scale_bits;
    float inverse_scale;

    if (!holder->target || !GUEST(const FacingTarget, holder->target)->active) {
        plane[0] = plane[1] = plane[2] = 0.0f;
        plane[3] = *GUEST(const float, GAME_FLOAT_1_VA);
        *target_out = 0;
        return;
    }
    if (node->flags & NODE_INVERSE_STALE) {
        guest_call(MAT4_INVERSE_RIGID_VA, holder->node + (uint32_t)offsetof(FacingNode, inverse_world),
                   holder->node + (uint32_t)offsetof(FacingNode, world), 0, NULL);
        node->flags &= ~NODE_INVERSE_STALE;
    }
    const uint32_t inverse_world = holder->node + (uint32_t)offsetof(FacingNode, inverse_world);
    guest_call(MAT4_MULTIPLY_VA, local_va, holder->target + (uint32_t)offsetof(FacingTarget, world), 1,
               &inverse_world);
    facing[0] = local->m[2][0];
    facing[1] = local->m[2][1];
    facing[2] = local->m[2][2];
    guest_thiscall(VEC3_LENGTH_SQ_VA, facing_va, 0, NULL);
    inverse_scale = (float)x87_div((double)*GUEST(const float, GAME_FLOAT_1_VA), guest_pop_st0());
    memcpy(&inverse_scale_bits, &inverse_scale, sizeof inverse_scale_bits);
    guest_thiscall(VEC3_SCALE_BY_VA, facing_va, 1, &inverse_scale_bits);
    plane[0] = facing[0];
    plane[1] = facing[1];
    plane[2] = facing[2];
    guest_call(VEC3_DOT_VA, local_va + 3u * (uint32_t)sizeof local->m[0], facing_va, 0, NULL);
    plane[3] = (float)-guest_pop_st0();
    *target_out = holder->target + (uint32_t)offsetof(FacingTarget, record);
}

/* thiscall, one argument (where to put the target's record), edx = the plane; ret 4. The
 * original aligns its frame to 16 bytes: the matrix built is the 0x40 bytes under it, the
 * facing vector 0x0C bytes below that (at 0x4C), and the calls are made from 0x60 below. */
void matrix_glue_holder_facing_plane(void)
{
    const uint32_t holder = g_ecx, plane = g_edx, target_slot = guest_arg(0), entry_esp = g_esp;
    const uint32_t frame = (entry_esp - 4u) & ~15u;
    uint32_t target;
    g_esp = frame - 0x60u;
    holder_facing_plane(holder, GUEST(float, plane), &target, frame - 0x40u, frame - 0x4Cu);
    g_esp = entry_esp;
    GUEST_U32(target_slot) = target;
    guest_return(4);
}

int matrix_writes_holder_facing_plane(GuestRange *out, int max)
{
    const FacingHolder *holder = GUEST(const FacingHolder, g_ecx);
    int n = add_write_range(out, max, 0, g_edx, 4u * sizeof(float));
    n = add_write_range(out, max, n, guest_arg(0), sizeof(uint32_t));
    if (holder->target && GUEST(const FacingTarget, holder->target)->active) {
        n = add_write_range(out, max, n, holder->node + (uint32_t)offsetof(FacingNode, flags), sizeof(uint32_t));
        n = add_write_range(out, max, n, holder->node + (uint32_t)offsetof(FacingNode, inverse_world), sizeof(Mat4));
    }
    return n;
}

/* 0x00167810: the closest points between two lines given as a point and a direction each
 * (P1 + s d1, P2 + t d2; four floats per vector, the fourth lane carried along). With
 *   A1 = d1.d1, A2 = d2.d2, B = d1.d2, C = d1.r, E = d2.r   (r = P2 - P1)
 * s = (A2 C - E B) / |A2 A1 - B^2| is clamped to [0, 1] and t = (B s - E) / A2 follows it,
 * clamped too; a clamped t gives s again, s = (B t + C) / A1, clamped. A (nearly)
 * parallel pair takes s = 1. Writes the two points, their difference and its squared
 * length, and returns which ends were hit: 1 s at 1, 2 s at 0, 4 t at 1, 8 t at 0 (the
 * s bits of the last s computed). The sums are SSE, the products and quotients x87. */
#define CLOSEST_PARALLEL_EPS_VA 0x00230ED8u   /* 2^-20 */
#define CLOSEST_S_AT_ONE  1u
#define CLOSEST_S_AT_ZERO 2u
#define CLOSEST_T_AT_ONE  4u
#define CLOSEST_T_AT_ZERO 8u

typedef struct { Lanes4 on_first; Lanes4 offset; float distance_sq; } LinePairClosest;
_Static_assert(sizeof(LinePairClosest) == 0x24, "LinePairClosest size");

/* x.y over lanes 0-2, summed lane 2 + (lane 1 + lane 0) */
static float lanes_dot(const Lanes4 *a, const Lanes4 *b)
{
    return a->v[2] * b->v[2] + (a->v[1] * b->v[1] + a->v[0] * b->v[0]);
}

/* t for a given s (clamped to [0, 1]); *flags gets the clamp bit */
static float line_pair_t(double s, float b, float a2, float e, uint32_t *flags)
{
    double t_numerator = x87_sub(x87_mul(b, s), e);
    float t = (float)t_numerator;
    if (t_numerator >= (double)a2) {
        *flags = CLOSEST_T_AT_ONE;
        return 1.0f;
    }
    if (t <= 0.0f) {
        *flags = CLOSEST_T_AT_ZERO;
        return 0.0f;
    }
    return (float)x87_div(t, a2);
}

/* s from the numerator and the length of the cross term; *flags gets the clamp bit */
static double line_pair_s(float a1, float a2, float b, float c, float e, uint32_t *flags)
{
    float product_a = (float)x87_mul(a2, a1);
    float product_b = (float)x87_mul(b, b);
    float denom = (float)fabs(x87_sub(product_a, product_b));
    double product = x87_sub(x87_mul(a2, c), x87_mul(e, b));
    float numerator = (float)product;

    if (x87_mul(denom, denom) <= x87_mul(product, denom)) {
        *flags = CLOSEST_S_AT_ONE;                          /* s past the far end */
        return 1.0;
    }
    if (numerator <= 0.0f) {
        *flags = CLOSEST_S_AT_ZERO;
        return 0.0;
    }
    if (!(x87_mul(x87_add(product_b, product_a), *GUEST(const float, CLOSEST_PARALLEL_EPS_VA)) < denom)) {
        *flags = CLOSEST_S_AT_ONE;                          /* parallel: s = 1 (kept) */
        return 1.0;
    }
    return x87_div(numerator, denom);
}

static uint32_t line_pair_closest(LinePairClosest *out, const Lanes4 *p1, const Lanes4 *d1,
                                  const Lanes4 *p2, const Lanes4 *d2)
{
    Lanes4 offset, point1, point2, diff;
    float a1, a2, b, c, e, t;
    double s;
    uint32_t flags = 0;

    for (int i = 0; i < 4; i++)
        offset.v[i] = p2->v[i] - p1->v[i];
    b = lanes_dot(d1, d2);
    c = lanes_dot(d1, &offset);
    e = lanes_dot(d2, &offset);
    a1 = lanes_dot(d1, d1);
    a2 = lanes_dot(d2, d2);
    s = line_pair_s(a1, a2, b, c, e, &flags);
    t = line_pair_t(s, b, a2, e, &flags);
    if (flags & (CLOSEST_T_AT_ONE | CLOSEST_T_AT_ZERO)) {   /* t clamped: s follows it */
        float s_next = (float)x87_add(x87_mul(b, t), c);
        if (s_next <= 0.0f) {
            s = 0.0;
            flags |= CLOSEST_S_AT_ZERO;
        } else if (s_next >= a1) {
            s = 1.0;
            flags |= CLOSEST_S_AT_ONE;
        } else {
            s = x87_div(s_next, a1);
        }
    }
    for (int i = 0; i < 4; i++)
        point1.v[i] = p1->v[i] + (float)s * d1->v[i];
    out->on_first = point1;
    for (int i = 0; i < 4; i++) {
        point2.v[i] = p2->v[i] + t * d2->v[i];
        diff.v[i] = point1.v[i] - point2.v[i];
    }
    out->offset = diff;
    out->distance_sq = lanes_dot(&diff, &diff);
    return flags;
}

/* cdecl, five pointers (P1, d1, P2, d2, out); eax = the flags */
void matrix_glue_line_pair_closest(void)
{
    g_eax = line_pair_closest(GUEST(LinePairClosest, guest_arg(4)), GUEST(const Lanes4, guest_arg(0)),
                              GUEST(const Lanes4, guest_arg(1)), GUEST(const Lanes4, guest_arg(2)),
                              GUEST(const Lanes4, guest_arg(3)));
    guest_return(0);
}

int matrix_writes_line_pair_closest(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(4), sizeof(LinePairClosest));
}

/* 0x00128C80: quaternion from self's rotation matrix (quat_from_rotation_matrix
 * on the matrix at [self + 0x24] + 0x80), stored at self + 0x38..0x44.
 * thiscall; ret 0; eax = self + 0x38. */
#define QUAT_FROM_MATRIX_128C80_VA 0x000B8870u

typedef struct { uint8_t unknown_0x00[0x24]; uint32_t matrix_0x24; } SelfMatrix24;
typedef struct { uint8_t unknown_0x00[0x38]; float quat_0x38[4]; } SelfQuat38;
_Static_assert(offsetof(SelfMatrix24, matrix_0x24) == 0x24, "SelfMatrix24");
_Static_assert(offsetof(SelfQuat38, quat_0x38) == 0x38, "SelfQuat38");

static uint32_t quat_self_from_matrix(uint32_t self, uint32_t quat_slot)
{
    SelfQuat38 *d = GUEST(SelfQuat38, self);
    const uint32_t mat = GUEST(const SelfMatrix24, self)->matrix_0x24;
    if (mat != 0u) {
        const uint32_t args[1] = { mat + 0x80u };
        const float *q = GUEST(const float, quat_slot);
        guest_call(QUAT_FROM_MATRIX_128C80_VA, quat_slot, 0, 1, args);
        for (int i = 0; i < 4; i++)
            d->quat_0x38[i] = q[i];
    }
    return self + (uint32_t)offsetof(SelfQuat38, quat_0x38);
}

void matrix_glue_quat_self_from_matrix(void)
{
    const uint32_t entry = g_esp, quat_slot = ((entry - 4u) & ~0xFu) - 0x10u;
    g_esp = quat_slot - 0x10u;           /* the original's frame: the call goes below it */
    g_eax = quat_self_from_matrix(g_ecx, quat_slot);
    g_esp = entry;
    guest_return(0);
}

int matrix_writes_quat_self_from_matrix(GuestRange *out, int max)
{
    if (GUEST(const SelfMatrix24, g_ecx)->matrix_0x24 == 0u)
        return 0;
    return add_write_range(out, max, 0, g_ecx + 0x38u, 16u);
}

/* 0x000D6110 — invert an affine 4x4 transform. The source is a row-major 3x3
 * block at +0x00..+0x28 with a translation column at +0x30..+0x38; the
 * destination is the same layout. The determinant is scaled by the global at
 * 0x00225C28 before the reciprocal, so a zero determinant yields infinities
 * exactly as the original does. The bottom row is the scale constant and the
 * three skipped columns are zero. The original forms every negative output as
 * a subtraction from a zeroed register, not a negation: 0 - (+0) is +0 while
 * -(+0) is -0, so the readable version keeps the 0.0f - x shape. thiscall;
 * ret 0; eax untouched. */
#define AFFINE_SCALE_6110_VA 0x00225C28u

static void matrix_inverse_affine(uint32_t dst, uint32_t src)
{
    const float *m = GUEST(const float, src);
    float *o = GUEST(float, dst);
    const float a = m[0], b = m[1], c = m[2];
    const float d = m[4], e = m[5], f = m[6];
    const float g = m[8], h = m[9], i = m[10];
    const float s = *GUEST(const float, AFFINE_SCALE_6110_VA);
    float det = h * d * c;
    det += e * i * a;
    det += f * b * g;
    det -= e * c * g;
    det -= b * d * i;
    det -= h * f * a;
    const float inv = s / det;
    o[0] = (e * i - h * f) * inv;
    o[1] = 0.0f - ((b * i - h * c) * inv);
    o[2] = (f * b - e * c) * inv;
    o[4] = 0.0f - ((d * i - f * g) * inv);
    o[5] = (a * i - c * g) * inv;
    o[6] = 0.0f - ((f * a - d * c) * inv);
    o[8] = (h * d - e * g) * inv;
    o[9] = 0.0f - ((h * a - b * g) * inv);
    o[10] = (e * a - d * b) * inv;
    o[12] = 0.0f - (m[12] * o[0] + m[13] * o[4] + m[14] * o[8]);
    o[13] = 0.0f - (m[13] * o[5] + m[12] * o[1] + m[14] * o[9]);
    o[14] = 0.0f - (m[13] * o[6] + m[14] * o[10] + o[2] * m[12]);
    o[3] = 0.0f;
    o[7] = 0.0f;
    o[11] = 0.0f;
    o[15] = s;
}

void matrix_glue_inverse_affine(void)
{
    matrix_inverse_affine(g_ecx, g_edx);
    guest_return(0);
}

int matrix_writes_inverse_affine(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x40u);
}

/* 0x0016B3F0 — Moller-Trumbore sign test of a point against a triangle. The
 * triangle is three vertices at arg1 +0x00/+0x10/+0x20, the point is [arg0].
 * The lifted shufps/mulps dance is the standard cross-product expansion and
 * the 0xEE/0x88/0x44 triple is three dot products against the normal, packed
 * one per lane: lane 0 = u, lane 1 = v, lane 2 = w, lane 3 = 0 (every cross
 * product's lane 3 is x.w*y.w - x.w*y.w = 0). The sign bits of u, v, w are
 * the answer (all set = inside); the packed vector is stored at self + 0x160
 * and the normal at self + 0x120 either way.
 * With the third argument nonzero and the point inside, the routine then
 * tests dot(normal, [self+0xA0] - [self+0x20]) and, when that is not
 * negative, flips the stored normal's sign with the mask at 0x00230E30,
 * swaps the triangle's first two vertices and the two 16-byte fields at
 * arg1 + 0x40/+0x50, and swaps the two floats at self + 0x160/+0x164.
 * thiscall 3p; ret 12; eax = the sign bits. */
#define TRI_SIGN_MASK_3F0_VA 0x00230E30u

static Lanes4 lanes4_mul(Lanes4 a, Lanes4 b)
{
    Lanes4 r;
    for (int i = 0; i < 4; i++)
        r.v[i] = a.v[i] * b.v[i];
    return r;
}

static Lanes4 lanes4_add(Lanes4 a, Lanes4 b)
{
    Lanes4 r;
    for (int i = 0; i < 4; i++)
        r.v[i] = a.v[i] + b.v[i];
    return r;
}

static uint32_t lanes4_sign_bits(Lanes4 a)
{
    uint32_t m = 0;
    for (int i = 0; i < 4; i++) {
        uint32_t u;
        memcpy(&u, &a.v[i], 4);
        m |= ((u >> 31) << i);
    }
    return m;
}

/* The three packed dot products, in the lift's (x + y) + z order. */
static float dot3_xyz(Lanes4 a, Lanes4 b)
{
    return (a.v[0] * b.v[0] + a.v[1] * b.v[1]) + a.v[2] * b.v[2];
}

static int sign_bit_of(float x)
{
    uint32_t u;
    memcpy(&u, &x, 4);
    return (int)(u >> 31);
}

static uint32_t ray_tri_signs(uint32_t self, uint32_t point_at, uint32_t tri_at,
                              uint32_t flag)
{
    const uint32_t vb = tri_at + 0x10u, vc = tri_at + 0x20u;
    const uint32_t out_at = self + 0x160u, normal_at = self + 0x120u;
    const Lanes4 a = *GUEST(const Lanes4, tri_at);
    const Lanes4 b = *GUEST(const Lanes4, vb);
    const Lanes4 c = *GUEST(const Lanes4, vc);
    const Lanes4 p = *GUEST(const Lanes4, point_at);
    const Lanes4 e0 = lanes4_sub(a, c), e1 = lanes4_sub(c, b), e2 = lanes4_sub(b, a);
    const Lanes4 n = lanes4_cross(e1, e0);
    Lanes4 res;
    res.v[0] = dot3_xyz(lanes4_cross(lanes4_sub(p, b), e1), n);
    res.v[1] = dot3_xyz(lanes4_cross(lanes4_sub(p, c), e0), n);
    res.v[2] = dot3_xyz(lanes4_cross(lanes4_sub(p, a), e2), n);
    res.v[3] = res.v[2];   /* the packed dot dance repeats lane 2 in lane 3 */
    const uint32_t signs = lanes4_sign_bits(res) & 7u;
    *GUEST(Lanes4, out_at) = res;
    if (flag == 0u)
        return signs;
    *GUEST(Lanes4, normal_at) = n;
    if ((signs & 7u) != 7u)
        return signs;
    const uint32_t far_at = self + 0xA0u, near_at = self + 0x20u;
    const Lanes4 back = lanes4_sub(*GUEST(const Lanes4, far_at),
                                   *GUEST(const Lanes4, near_at));
    if (!sign_bit_of(dot3_xyz(n, back)))
        return signs;                       /* horizontal dot non-negative: leave as is */
    const Lanes4 flip = *GUEST(const Lanes4, TRI_SIGN_MASK_3F0_VA);
    Lanes4 neg;
    for (int i = 0; i < 4; i++) {
        uint32_t u, k, r;
        memcpy(&u, &n.v[i], 4);
        memcpy(&k, &flip.v[i], 4);
        r = u ^ k;
        memcpy(&neg.v[i], &r, 4);
    }
    *GUEST(Lanes4, normal_at) = neg;
    const uint32_t s40_at = tri_at + 0x40u, s50_at = tri_at + 0x50u;
    const Lanes4 t0 = *GUEST(const Lanes4, tri_at);
    *GUEST(Lanes4, tri_at) = *GUEST(const Lanes4, vb);
    *GUEST(Lanes4, vb) = t0;
    const Lanes4 t40 = *GUEST(const Lanes4, s40_at);
    *GUEST(Lanes4, s40_at) = *GUEST(const Lanes4, s50_at);
    *GUEST(Lanes4, s50_at) = t40;
    float *f0 = GUEST(float, out_at);
    const float keep = f0[0];
    f0[0] = f0[1];
    f0[1] = keep;
    return signs;
}

void matrix_glue_ray_tri_signs(void)
{
    const uint32_t point_at = guest_arg(0), tri_at = guest_arg(1), flag = guest_arg(2);
    g_eax = ray_tri_signs(g_ecx, point_at, tri_at, flag);
    guest_return(12);
}

int matrix_writes_ray_tri_signs(GuestRange *out, int max)
{
    const uint32_t self = g_ecx;
    const uint32_t point_at = guest_arg(0), tri_at = guest_arg(1), flag = guest_arg(2);
    const uint32_t vb = tri_at + 0x10u, vc = tri_at + 0x20u;
    const uint32_t s40_at = tri_at + 0x40u;
    int n = add_write_range(out, max, 0, self + 0x160u, 16u);
    if (flag == 0u)
        return n;
    n = add_write_range(out, max, n, self + 0x120u, 16u);
    const Lanes4 a = *GUEST(const Lanes4, tri_at);
    const Lanes4 b = *GUEST(const Lanes4, vb);
    const Lanes4 c = *GUEST(const Lanes4, vc);
    const Lanes4 p = *GUEST(const Lanes4, point_at);
    const Lanes4 e0 = lanes4_sub(a, c), e1 = lanes4_sub(c, b), e2 = lanes4_sub(b, a);
    const Lanes4 nrm = lanes4_cross(e1, e0);
    Lanes4 res;
    res.v[0] = dot3_xyz(lanes4_cross(lanes4_sub(p, b), e1), nrm);
    res.v[1] = dot3_xyz(lanes4_cross(lanes4_sub(p, c), e0), nrm);
    res.v[2] = dot3_xyz(lanes4_cross(lanes4_sub(p, a), e2), nrm);
    res.v[3] = res.v[2];
    if ((lanes4_sign_bits(res) & 7u) != 7u)
        return n;
    const uint32_t far_at = self + 0xA0u, near_at = self + 0x20u;
    const Lanes4 back = lanes4_sub(*GUEST(const Lanes4, far_at),
                                   *GUEST(const Lanes4, near_at));
    if (!sign_bit_of(dot3_xyz(nrm, back)))
        return n;
    n = add_write_range(out, max, n, tri_at, 32u);
    return add_write_range(out, max, n, s40_at, 32u);
}

/* 0x0017E540 — in-place 32-float butterfly network. The caller at
 * 0x0017F9D0 passes four stride-0x80 buffers and a parameter block; each
 * pass reads all 32 floats, runs radix-2 add/sub stages interleaved with
 * complex-multiply twiddles, and writes all 32 back. The original is 435
 * straight-line x87 instructions with intermediates in its frame slots; the
 * locals below are those slots (f<slot offset>) and its stack results
 * (t<n>), one statement per lifted operation, produced by a symbolic
 * simulation of the x87 stack and checked word-for-word by replay.
 * thiscall, buffer in the register arg; the routine returns nothing. */
static void butterfly32_inplace(uint32_t prm_at, uint32_t mat_at)
{
    const float *prm = GUEST(const float, prm_at);
    float *mat = GUEST(float, mat_at);
    const double p1 = prm[1], p2 = prm[2];
    /* frame slots of the original, as locals */
    double f00, f04, f08, f0c, f10, f14, f18, f1c, f20, f24, f28, f2c, f30, f34, f38, f3c, f40, f44, f48, f4c, f50, f54, f58, f5c, f60, f64, f68, f6c, f70, f74, f78, f7c, f80, f84, f88, f8c;
    /* the 32 input floats; the original reads them all before its first store */
    const double m00 = mat[0];
    const double m04 = mat[1];
    const double m08 = mat[2];
    const double m0c = mat[3];
    const double m10 = mat[4];
    const double m14 = mat[5];
    const double m18 = mat[6];
    const double m1c = mat[7];
    const double m20 = mat[8];
    const double m24 = mat[9];
    const double m28 = mat[10];
    const double m2c = mat[11];
    const double m30 = mat[12];
    const double m34 = mat[13];
    const double m38 = mat[14];
    const double m3c = mat[15];
    const double m40 = mat[16];
    const double m44 = mat[17];
    const double m48 = mat[18];
    const double m4c = mat[19];
    const double m50 = mat[20];
    const double m54 = mat[21];
    const double m58 = mat[22];
    const double m5c = mat[23];
    const double m60 = mat[24];
    const double m64 = mat[25];
    const double m68 = mat[26];
    const double m6c = mat[27];
    const double m70 = mat[28];
    const double m74 = mat[29];
    const double m78 = mat[30];
    const double m7c = mat[31];
    const double t1 = x87_mul(p1, p2);
    const double t2 = x87_add(t1, p2);
    const double t3 = x87_add(m00, m40);
    const double t4 = x87_add(m04, m44);
    f08 = x87_sub(m00, m40);
    f04 = x87_sub(m04, m44);
    const double t7 = x87_add(m60, m20);
    f10 = x87_add(m24, m64);
    f00 = x87_sub(m20, m60);
    f0c = x87_sub(m24, m64);
    f54 = x87_add(t7, t3);
    f64 = x87_add(f10, t4);
    f3c = x87_sub(t3, t7);
    f44 = x87_sub(t4, f10);
    f60 = x87_sub(f08, f0c);
    f78 = x87_add(f00, f04);
    f50 = x87_add(f0c, f08);
    f28 = x87_sub(f04, f00);
    const double t19 = x87_add(m48, m08);
    const double t20 = x87_add(m0c, m4c);
    f08 = x87_sub(m08, m48);
    f04 = x87_sub(m0c, m4c);
    const double t23 = x87_add(m68, m28);
    f10 = x87_add(m2c, m6c);
    f00 = x87_sub(m28, m68);
    f0c = x87_sub(m2c, m6c);
    f74 = x87_add(t23, t19);
    f84 = x87_add(f10, t20);
    f20 = x87_sub(t19, t23);
    f24 = x87_sub(t20, f10);
    const double t31 = x87_sub(f08, f0c);
    const double t32 = x87_add(f00, f04);
    const double t33 = x87_mul(t31, t2);
    const double t35 = x87_sub(t33, x87_mul(t32, t1));
    f68 = t35;
    const double t36 = x87_mul(t32, t2);
    const double t38 = x87_add(t36, x87_mul(t31, t1));
    f88 = t38;
    const double t39 = x87_add(f0c, f08);
    const double t40 = x87_sub(f04, f00);
    const double t41 = x87_mul(t39, t1);
    const double t43 = x87_sub(t41, x87_mul(t40, t2));
    f80 = t43;
    const double t44 = x87_mul(t39, t2);
    const double t46 = x87_add(t44, x87_mul(t40, t1));
    f30 = t46;
    const double t47 = x87_add(m50, m10);
    const double t48 = x87_add(m14, m54);
    f08 = x87_sub(m10, m50);
    f04 = x87_sub(m14, m54);
    const double t51 = x87_add(m70, m30);
    f10 = x87_add(m34, m74);
    f00 = x87_sub(m30, m70);
    f0c = x87_sub(m34, m74);
    f5c = x87_add(t51, t47);
    f6c = x87_add(f10, t48);
    f4c = x87_sub(t47, t51);
    f34 = x87_sub(t48, f10);
    const double t59 = x87_sub(f08, f0c);
    const double t60 = x87_add(f00, f04);
    const double t62 = x87_mul(x87_sub(t59, t60), p1);
    f38 = t62;
    const double t64 = x87_mul(x87_add(t60, t59), p1);
    f40 = t64;
    const double t65 = x87_add(f0c, f08);
    const double t66 = x87_sub(f04, f00);
    const double t68 = x87_mul(x87_add(t66, t65), p1);
    f48 = t68;
    const double t70 = x87_mul(x87_sub(t66, t65), p1);
    f58 = t70;
    const double t71 = x87_add(m18, m58);
    const double t72 = x87_add(m5c, m1c);
    f08 = x87_sub(m18, m58);
    f04 = x87_sub(m1c, m5c);
    const double t75 = x87_add(m38, m78);
    f10 = x87_add(m7c, m3c);
    f00 = x87_sub(m38, m78);
    f0c = x87_sub(m3c, m7c);
    f7c = x87_add(t75, t71);
    f8c = x87_add(f10, t72);
    f2c = x87_sub(t71, t75);
    f70 = x87_sub(t72, f10);
    const double t83 = x87_sub(f08, f0c);
    const double t84 = x87_add(f00, f04);
    const double t85 = x87_mul(t83, t1);
    const double t87 = x87_sub(t85, x87_mul(t84, t2));
    f1c = t87;
    const double t88 = x87_mul(t83, t2);
    const double t90 = x87_add(t88, x87_mul(t84, t1));
    f14 = t90;
    const double t91 = x87_add(f0c, f08);
    const double t92 = x87_sub(f04, f00);
    const double t93 = x87_mul(t91, t2);
    const double t95 = x87_sub(t93, x87_mul(t92, t1));
    f00 = t95;
    const double t96 = x87_mul(t92, t2);
    const double t98 = x87_add(t96, x87_mul(t91, t1));
    const double t99 = x87_sub(f50, f48);
    f18 = x87_sub(f28, f58);
    f08 = x87_add(f48, f50);
    f04 = x87_add(f58, f28);
    const double t103 = x87_sub(f80, f00);
    f10 = x87_sub(f30, t98);
    f00 = x87_add(f00, f80);
    f0c = x87_add(t98, f30);
    mat[24] = (float)(x87_add(t103, t99));
    mat[25] = (float)(x87_add(f10, f18));
    mat[26] = (float)(x87_sub(t99, t103));
    mat[27] = (float)(x87_sub(f18, f10));
    mat[28] = (float)(x87_sub(f08, f0c));
    mat[29] = (float)(x87_add(f00, f04));
    mat[30] = (float)(x87_add(f0c, f08));
    mat[31] = (float)(x87_sub(f04, f00));
    const double t115 = x87_add(f38, f60);
    const double t116 = x87_add(f40, f78);
    f08 = x87_sub(f60, f38);
    f04 = x87_sub(f78, f40);
    const double t119 = x87_add(f1c, f68);
    f10 = x87_add(f14, f88);
    f00 = x87_sub(f68, f1c);
    f0c = x87_sub(f88, f14);
    mat[16] = (float)(x87_add(t119, t115));
    mat[17] = (float)(x87_add(f10, t116));
    mat[18] = (float)(x87_sub(t115, t119));
    mat[19] = (float)(x87_sub(t116, f10));
    mat[20] = (float)(x87_sub(f08, f0c));
    mat[21] = (float)(x87_add(f00, f04));
    mat[22] = (float)(x87_add(f0c, f08));
    mat[23] = (float)(x87_sub(f04, f00));
    const double t131 = x87_sub(f20, f70);
    const double t132 = x87_add(f2c, f24);
    const double t134 = x87_mul(x87_sub(t131, t132), p1);
    f14 = t134;
    const double t136 = x87_mul(x87_add(t131, t132), p1);
    const double t137 = x87_add(f70, f20);
    const double t138 = x87_sub(f24, f2c);
    const double t140 = x87_mul(x87_sub(t137, t138), p1);
    f00 = t140;
    const double t142 = x87_mul(x87_add(t138, t137), p1);
    f0c = t142;
    const double t143 = x87_sub(f3c, f34);
    f18 = x87_add(f4c, f44);
    f08 = x87_add(f34, f3c);
    f04 = x87_sub(f44, f4c);
    mat[8] = (float)(x87_add(f14, t143));
    mat[9] = (float)(x87_add(t136, f18));
    mat[10] = (float)(x87_sub(t143, f14));
    mat[11] = (float)(x87_sub(f18, t136));
    mat[12] = (float)(x87_sub(f08, f0c));
    mat[13] = (float)(x87_add(f00, f04));
    mat[14] = (float)(x87_add(f0c, f08));
    mat[15] = (float)(x87_sub(f04, f00));
    const double t155 = x87_add(f5c, f54);
    const double t156 = x87_add(f6c, f64);
    f08 = x87_sub(f54, f5c);
    f04 = x87_sub(f64, f6c);
    const double t159 = x87_add(f7c, f74);
    f10 = x87_add(f8c, f84);
    f00 = x87_sub(f74, f7c);
    f0c = x87_sub(f84, f8c);
    mat[0] = (float)(x87_add(t159, t155));
    mat[1] = (float)(x87_add(f10, t156));
    mat[2] = (float)(x87_sub(t155, t159));
    mat[3] = (float)(x87_sub(t156, f10));
    mat[4] = (float)(x87_sub(f08, f0c));
    mat[5] = (float)(x87_add(f00, f04));
    mat[6] = (float)(x87_add(f0c, f08));
    mat[7] = (float)(x87_sub(f04, f00));
}

void matrix_glue_butterfly32_inplace(void)
{
    butterfly32_inplace(g_ecx, g_eax);
    guest_return(0);
}

int matrix_writes_butterfly32_inplace(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_eax, 0x80u);
}

/* 0x000F2420: refresh a placed-object group. ecx is the group:
 *   +0x40 ring write index, +0x44 ring capacity, +0x48 item count (u16),
 *   +0x4C source item array, +0x50 root node, +0x54.. ring output-matrix
 *   table (indexed by the ring index), +0x5C table selector.
 * First pass: walk the node hierarchy rooted at [[group+0x50]+0xC] — for
 * every node call 0x000F2850 (update its world matrix), pushing each node's
 * first child and popping back into them when a sibling list ends; the
 * original keeps that pending list in frame slots, here it is a local array.
 * Second pass, only when the ring has capacity: advance the ring index
 * ((idx + 1) & (cap - 1)); take the item block at [0x002745B4][sel].block
 * (+0x3004 + sel*4); for each of the count items at [block+0x4C] + i*0xF0,
 * refresh its inverse world matrix (0x000D69B0, clearing flag 0x10) when
 * stale, then for item i write transpose(item.inverse x source.world)
 * (0x000D64A0) to [group + 0x54 + ring*4] + i*0x40, where source.world is
 * [group+0x4C] + i*0xF0 + 0x50 (the original keeps that i*0x40 in a frame
 * slot it bumps after each call, read back through the pushed esp). Returns
 * 0 with no capacity, the table base with an empty count, else the ring slot
 * address the last multiply wrote. */
#define HIER_NODE_UPDATE_VA   0x000F2850u
#define HIER_MUL_TRANSPOSED_VA 0x000D64A0u
#define HIER_TABLE_VA         0x002745B4u
#define HIER_ITEM_STRIDE      0xF0u
#define HIER_MAX_PENDING      64

/* Collect the nodes the hierarchy walk visits, in visit order. Returns the
 * count, or -1 if the hierarchy is wider than the original's frame stack
 * could hold (the original would have corrupted its own frame there). */
static int hierarchy_nodes(uint32_t group, uint32_t *out, int max)
{
    const uint32_t root_at = group + 0x50u;
    const uint32_t root = GUEST_U32(root_at);
    const uint32_t first_at = root + 0xCu;
    uint32_t cur = GUEST_U32(first_at);
    uint32_t pending[HIER_MAX_PENDING];
    int n = 0, depth = 0;
    while (cur != 0u) {
        if (n >= max)
            return -1;
        out[n++] = cur;
        const uint32_t child_at = cur + 0xCu;
        const uint32_t sib_at = cur + 0x10u;
        const uint32_t child = GUEST_U32(child_at);
        if (child != 0u) {
            if (depth >= HIER_MAX_PENDING)
                return -1;
            pending[depth++] = child;
        }
        cur = GUEST_U32(sib_at);
        if (cur == 0u) {
            if (depth == 0)
                break;
            cur = pending[--depth];
        }
    }
    return n;
}

static uint32_t hierarchy_update_ring(uint32_t group)
{
    uint32_t nodes[HIER_MAX_PENDING];
    const int n = hierarchy_nodes(group, nodes, HIER_MAX_PENDING);
    for (int i = 0; i < n; i++)
        guest_call_raw(HIER_NODE_UPDATE_VA, nodes[i], 0, 0, NULL);

    const uint32_t cap_at = group + 0x44u;
    const uint32_t cap = GUEST_U32(cap_at);
    if (cap == 0u)
        return 0u;

    const uint32_t ring_at = group + 0x40u;
    const uint32_t ring = (GUEST_U32(ring_at) + 1u) & (cap - 1u);
    GUEST_U32(ring_at) = ring;

    const uint32_t table = GUEST_U32(HIER_TABLE_VA);
    const uint32_t sel_at = group + 0x5Cu;
    const uint32_t block_at = table + GUEST_U32(sel_at) * 4u + 0x3004u;
    const uint32_t block = GUEST_U32(block_at);
    const uint32_t count_at = group + 0x48u;
    const uint32_t count = *GUEST(volatile uint16_t, count_at);
    if (count == 0u)
        return table;

    const uint32_t slot_at = group + 0x54u + ring * 4u;
    const uint32_t slot = GUEST_U32(slot_at);
    const uint32_t src_base_at = group + 0x4Cu;
    const uint32_t items_at = block + 0x4Cu;
    uint32_t eax_out = block;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t item = GUEST_U32(items_at) + i * HIER_ITEM_STRIDE;
        const uint32_t flags_at = item + 0x2Cu;
        if (*GUEST(volatile uint8_t, flags_at) & 0x10u) {
            const uint32_t inv_at = item + 0x90u;
            const uint32_t world_at = item + 0x50u;
            guest_call_raw(MAT4_INVERSE_RIGID_VA, inv_at, world_at, 0, NULL);
            GUEST_U32(flags_at) = GUEST_U32(flags_at) & ~0x10u;
        }
        const uint32_t src_at = GUEST_U32(src_base_at) + i * HIER_ITEM_STRIDE + 0x50u;
        const uint32_t out_at = slot + i * 0x40u;
        eax_out = guest_call_raw(HIER_MUL_TRANSPOSED_VA, out_at, item + 0x90u, 1, &src_at);
    }
    return eax_out;
}

void matrix_glue_hierarchy_update_ring(void)
{
    g_eax = hierarchy_update_ring(g_ecx);
    guest_return(0);
}

int matrix_writes_hierarchy_update_ring(GuestRange *out, int max)
{
    const uint32_t group = g_ecx;
    uint32_t nodes[HIER_MAX_PENDING];
    const int n = hierarchy_nodes(group, nodes, HIER_MAX_PENDING);
    if (n < 0)
        return -1;
    int k = 0;
    for (int i = 0; i < n; i++) {
        k = add_write_range(out, max, k, nodes[i] + 0x34u, 8u);
        k = add_write_range(out, max, k, nodes[i] + 0x50u, 64u);
        if (k < 0)
            return -1;
    }
    const uint32_t cap_at = group + 0x44u;
    if (GUEST_U32(cap_at) == 0u)
        return k;
    k = add_write_range(out, max, k, group + 0x40u, 4u);
    if (k < 0)
        return -1;
    const uint32_t table = GUEST_U32(HIER_TABLE_VA);
    const uint32_t sel_at = group + 0x5Cu;
    const uint32_t block_at = table + GUEST_U32(sel_at) * 4u + 0x3004u;
    const uint32_t block = GUEST_U32(block_at);
    const uint32_t count_at = group + 0x48u;
    const uint32_t count = *GUEST(volatile uint16_t, count_at);
    if (count == 0u)
        return k;
    const uint32_t ring_at = group + 0x40u;
    const uint32_t ring = (GUEST_U32(ring_at) + 1u) & (GUEST_U32(cap_at) - 1u);
    const uint32_t slot_at = group + 0x54u + ring * 4u;
    const uint32_t slot = GUEST_U32(slot_at);
    const uint32_t items_at = block + 0x4Cu;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t item = GUEST_U32(items_at) + i * HIER_ITEM_STRIDE;
        const uint32_t flags_at = item + 0x2Cu;
        k = add_write_range(out, max, k, slot + i * 0x40u, 64u);
        if (*GUEST(volatile uint8_t, flags_at) & 0x10u) {
            k = add_write_range(out, max, k, flags_at, 4u);
            k = add_write_range(out, max, k, item + 0x90u, 64u);
        }
        if (k < 0)
            return -1;
    }
    return k;
}

/* 0x000D6DA0 composes a 60-byte block (a 3x4 matrix plus three floats) from
 * the block at src and the position vector at self+0x00; 0x000D78B0 copies 48
 * bytes. Both are called lifted. */
#define BLOCK60_COMPOSE_VA 0x000D6DA0u
#define BLOCK60_COPY48_VA  0x000D78B0u

/* 0x000D7490: build the 60-byte block at dst from the block at src and the
 * position vector at self+0x00. 0x000D6DA0 composes the whole block into a
 * frame scratch, 0x000D78B0 copies the first 48 bytes to dst, and the last
 * three floats are stored one at a time. Returns dst. */
static uint32_t matrix_block_build60(uint32_t self, uint32_t dst,
                                     uint32_t src, uint32_t scratch)
{
    guest_call_raw(BLOCK60_COMPOSE_VA, scratch, self, 1u, &src);
    guest_call_raw(BLOCK60_COPY48_VA, dst, scratch, 0u, NULL);
    const uint32_t src_a = scratch + 0x30u, dst_a = dst + 0x30u;
    const uint32_t src_b = scratch + 0x34u, dst_b = dst + 0x34u;
    const uint32_t src_c = scratch + 0x38u, dst_c = dst + 0x38u;
    *GUEST(volatile float, dst_a) = *GUEST(const volatile float, src_a);
    *GUEST(volatile float, dst_b) = *GUEST(const volatile float, src_b);
    *GUEST(volatile float, dst_c) = *GUEST(const volatile float, src_c);
    return dst;
}

/* thiscall, (dst, src); ret 8; eax = dst */
void matrix_glue_block60_build(void)
{
    const uint32_t entry_esp = g_esp;
    const uint32_t self = g_ecx;
    const uint32_t dst = guest_arg(0), src = guest_arg(1);
    const uint32_t scratch = entry_esp - 0x3Cu;
    g_esp = scratch - 4u;
    g_eax = matrix_block_build60(self, dst, src, scratch);
    g_esp = entry_esp;
    guest_return(8);
}

int matrix_writes_block60_build(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 0x3Cu);
}

/* ------------------------------------------------------------ a placed tree and what hangs on it */

/* A node of the scene tree: a PlacedNode with its links and the two objects hung on it. */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t first_child;        /* +0x0C */
    uint32_t next_sibling;       /* +0x10 */
    uint32_t unknown_0x14;
    uint32_t attachment;         /* +0x18  what is drawn or lit there (a model, a light), or 0 */
    uint32_t instance;           /* +0x1C  the attachment's state for this node, or 0 */
    uint8_t  unknown_0x20[0x14];
    float    world_scale[2];     /* +0x34  the world scale and its inverse */
    uint8_t  unknown_0x3C[0x14];
    Mat4     world;              /* +0x50 */
    Mat4     inverse_world;      /* +0x90 */
} SceneTreeNode;
_Static_assert(offsetof(SceneTreeNode, first_child) == 0x0C, "SceneTreeNode layout");
_Static_assert(offsetof(SceneTreeNode, attachment) == 0x18, "SceneTreeNode layout");
_Static_assert(offsetof(SceneTreeNode, world_scale) == 0x34, "SceneTreeNode layout");
_Static_assert(offsetof(SceneTreeNode, world) == 0x50, "SceneTreeNode layout");
_Static_assert(offsetof(SceneTreeNode, inverse_world) == 0x90, "SceneTreeNode layout");

/* Any object with a method table; both hooks take the node that moved. */
typedef struct { uint32_t methods; } NodeHook;   /* +0x00  uint32_t[] */
enum { METHOD_INSTANCE_NODE_MOVED = 4, METHOD_ATTACHMENT_NODE_MOVED = 7 };
#define PLACED_NODE_UPDATE_VA 0x000F2850u        /* ecx = node (placed_node_update_world) */

static uint32_t node_hook_method(uint32_t hook, int method)
{
    return GUEST(const uint32_t, GUEST(const NodeHook, hook)->methods)[method];
}

/* 0x000E2630: bring a node and everything below it up to date after a move: its world
 * matrix and scale, the inverse of that matrix, then the children (depth first), and last
 * tell the node's attachment and its instance that the node has moved. */
static void placed_tree_update(uint32_t self)
{
    const SceneTreeNode *node = GUEST(const SceneTreeNode, self);

    guest_thiscall(PLACED_NODE_UPDATE_VA, self, 0, NULL);
    guest_call(MAT4_INVERSE_RIGID_VA, self + (uint32_t)offsetof(SceneTreeNode, inverse_world),
               self + (uint32_t)offsetof(SceneTreeNode, world), 0, NULL);
    for (uint32_t child = node->first_child; child; child = GUEST(const SceneTreeNode, child)->next_sibling)
        placed_tree_update(child);
    if (node->attachment)
        guest_thiscall(node_hook_method(node->attachment, METHOD_ATTACHMENT_NODE_MOVED), node->attachment, 1, &self);
    if (node->instance)
        guest_thiscall(node_hook_method(node->instance, METHOD_INSTANCE_NODE_MOVED), node->instance, 1, &self);
}

/* thiscall, no arguments; plain ret; nothing returned (eax is whatever the last call left,
 * and no caller reads it) */
void matrix_glue_placed_tree_update(void)
{
    placed_tree_update(g_ecx);
    guest_return(0);
}

/* The hooks' handlers. These are all there are: the tables of the classes the scene
 * factory can make (registered in 0x000E1300, 0x000E9800 and 0x000E36F0) and of those built
 * directly hold no other address in the two method slots. */
#define HOOK_NOTHING_VA            0x000C7E80u   /* ret 4 */
#define ATTACHMENT_AXIS_VA         0x000E4E50u   /* takes the node's scaled forward axis */
#define ATTACHMENT_OWN_MATRIX_VA   0x000F3710u   /* composes its own matrix with the node's */
#define ATTACHMENT_FACE_TARGET_VA  0x000F5790u   /* turns the node's world matrix to a target */
#define INSTANCE_BOUNDS_VA         0x000E7BD0u   /* rebuilds its bounding sphere and matrix */
#define INSTANCE_PARTS_VA          0x000F32E0u   /* tells each of its parts */

typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t axis[3];            /* +0x28 */
} AxisAttachment;
typedef struct {
    uint8_t unknown_0x00[0x50];
    Mat4    composed;            /* +0x50 */
} OwnMatrixAttachment;
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t target_position[3]; /* +0x1C  copied from the target node */
    uint8_t  unknown_0x28[0x1C];
    uint32_t target;             /* +0x44  SceneTreeNode, or 0 */
} FaceTargetAttachment;
typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t sphere[4];          /* +0x44 */
    uint32_t placed_matrix[15];  /* +0x54  a 3x4 matrix and three scales */
} BoundsInstance;
typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t parts[6];           /* +0x40  other instances; equal neighbours are one */
    int16_t  part_count;         /* +0x58 */
} PartsInstance;
_Static_assert(offsetof(AxisAttachment, axis) == 0x28, "AxisAttachment layout");
_Static_assert(offsetof(OwnMatrixAttachment, composed) == 0x50, "OwnMatrixAttachment layout");
_Static_assert(offsetof(FaceTargetAttachment, target) == 0x44, "FaceTargetAttachment layout");
_Static_assert(offsetof(BoundsInstance, placed_matrix) == 0x54, "BoundsInstance layout");
_Static_assert(offsetof(PartsInstance, part_count) == 0x58, "PartsInstance layout");

/* the two things 0x000F2850 writes in a node */
static int scene_node_world_ranges(GuestRange *out, int max, int n, uint32_t node)
{
    n = add_write_range(out, max, n, node + (uint32_t)offsetof(SceneTreeNode, world_scale), 2u * sizeof(float));
    return add_write_range(out, max, n, node + (uint32_t)offsetof(SceneTreeNode, world), sizeof(Mat4));
}

static int attachment_moved_ranges(GuestRange *out, int max, int n, uint32_t attachment)
{
    switch (node_hook_method(attachment, METHOD_ATTACHMENT_NODE_MOVED)) {
    case HOOK_NOTHING_VA:
        return n;
    case ATTACHMENT_AXIS_VA:
        return add_write_range(out, max, n, attachment + (uint32_t)offsetof(AxisAttachment, axis),
                               sizeof(uint32_t[3]));
    case ATTACHMENT_OWN_MATRIX_VA:
        return add_write_range(out, max, n, attachment + (uint32_t)offsetof(OwnMatrixAttachment, composed),
                               sizeof(Mat4));
    case ATTACHMENT_FACE_TARGET_VA: {   /* and the node's world matrix, declared with the node */
        uint32_t target = GUEST(const FaceTargetAttachment, attachment)->target;
        n = add_write_range(out, max, n, attachment + (uint32_t)offsetof(FaceTargetAttachment, target_position),
                            sizeof(uint32_t[3]));
        return target ? scene_node_world_ranges(out, max, n, target) : n;
    }
    default:
        return -1;                      /* no class of the image has another */
    }
}

static int instance_moved_ranges(GuestRange *out, int max, int n, uint32_t instance)
{
    const PartsInstance *whole = GUEST(const PartsInstance, instance);

    switch (node_hook_method(instance, METHOD_INSTANCE_NODE_MOVED)) {
    case HOOK_NOTHING_VA:
        return n;
    case INSTANCE_BOUNDS_VA:
        return add_write_range(out, max, n, instance + (uint32_t)offsetof(BoundsInstance, sphere),
                               sizeof(BoundsInstance) - (uint32_t)offsetof(BoundsInstance, sphere));
    case INSTANCE_PARTS_VA:
        if (whole->part_count == 0 || whole->parts[0] == 0)
            return n;
        n = instance_moved_ranges(out, max, n, whole->parts[0]);
        for (int i = 1; i < whole->part_count && n >= 0; i++)
            if (whole->parts[i] != whole->parts[i - 1])
                n = instance_moved_ranges(out, max, n, whole->parts[i]);
        return n;
    default:
        return -1;                      /* no class of the image has another */
    }
}

/* Every node of the tree, from the links at entry (nothing here changes a link). More nodes
 * than the harness has ranges for (about 170) gives -1. */
static int placed_tree_ranges(GuestRange *out, int max, int n, uint32_t self)
{
    const SceneTreeNode *node = GUEST(const SceneTreeNode, self);

    n = scene_node_world_ranges(out, max, n, self);
    n = add_write_range(out, max, n, self + (uint32_t)offsetof(SceneTreeNode, inverse_world), sizeof(Mat4));
    for (uint32_t child = node->first_child; child && n >= 0; child = GUEST(const SceneTreeNode, child)->next_sibling)
        n = placed_tree_ranges(out, max, n, child);
    if (node->attachment && n >= 0)
        n = attachment_moved_ranges(out, max, n, node->attachment);
    if (node->instance && n >= 0)
        n = instance_moved_ranges(out, max, n, node->instance);
    return n;
}

int matrix_writes_placed_tree_update(GuestRange *out, int max)
{
    return placed_tree_ranges(out, max, 0, g_ecx);
}

/* 0x000C2860 and 0x000C0CB0: two classes built on the oriented object of 0x000BA090.
 * Each runs that constructor on (vector, orientation), puts its own vtable in place and
 * starts its own fields. What the fields mean is not known yet. */
#define VTABLE_231D90 0x00231D90u
#define VTABLE_231BD0 0x00231BD0u

typedef struct {
    OrientedObject base;         /* +0x000 */
    Float4 zero_0xC0;
    Float4 zero_0xD0;
    Float4 ones_0xE0;
    Float4 zero_0xF0;
    Float4 zero_0x100;
} OrientedObjectWithUnits;
_Static_assert(offsetof(OrientedObjectWithUnits, ones_0xE0) == 0xE0, "OrientedObjectWithUnits layout");
_Static_assert(sizeof(OrientedObjectWithUnits) == 0x110, "OrientedObjectWithUnits layout");

typedef struct {
    OrientedObject base;         /* +0x00 */
    uint32_t zero_0xC0;
} OrientedObjectPlain;
_Static_assert(offsetof(OrientedObjectPlain, zero_0xC0) == 0xC0, "OrientedObjectPlain layout");

/* 0x000C2860: the variant with four unit values, four zero vectors and -1 at +0x10. The
 * game allocates 0x110 bytes for it (0x000BA4F0), which is what is laid out here. */
static void oriented_object_with_units_construct(OrientedObjectWithUnits *o, const Float4 *vector,
                                                 const Quat *orientation)
{
    static const Float4 zero;
    static const Float4 ones = { { 1.0f, 1.0f, 1.0f, 1.0f } };
    const float minus_one = -1.0f;

    oriented_object_construct(&o->base, vector, orientation);
    o->base.vtable = VTABLE_231D90;
    o->ones_0xE0 = ones;
    o->zero_0xF0 = zero;
    o->zero_0x100 = zero;
    o->zero_0xC0 = zero;
    o->zero_0xD0 = zero;
    memcpy(&o->base.unknown_0x10, &minus_one, sizeof minus_one);
}

/* thiscall, (vector, orientation) both by pointer; eax = the object */
void matrix_glue_oriented_object_with_units_construct(void)
{
    uint32_t self = g_ecx;
    oriented_object_with_units_construct(GUEST(OrientedObjectWithUnits, self),
                                         GUEST(const Float4, guest_arg(0)), GUEST(const Quat, guest_arg(1)));
    g_eax = self;
    guest_return(8);
}

int matrix_writes_oriented_object_with_units_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(OrientedObjectWithUnits));
}

/* 0x000C0CB0: the variant whose own word, the value at +0x10 and the one at +0x2C start
 * at zero, and whose second vector copy has 1.0 in its fourth lane. (The original clears
 * +0x2C through the setter 0x000C08F0, and registers an exception frame it takes down
 * again.) */
static void oriented_object_plain_construct(OrientedObjectPlain *o, const Float4 *vector,
                                            const Quat *orientation)
{
    oriented_object_construct(&o->base, vector, orientation);
    o->base.vtable = VTABLE_231BD0;
    o->zero_0xC0 = 0;
    o->base.unknown_0x10 = 0;
    o->base.zero_0x20.lane[3] = 0.0f;
    o->base.vector_0x70.lane[3] = 1.0f;
}

/* thiscall, (vector, orientation) both by pointer; eax = the object */
void matrix_glue_oriented_object_plain_construct(void)
{
    uint32_t self = g_ecx;
    oriented_object_plain_construct(GUEST(OrientedObjectPlain, self), GUEST(const Float4, guest_arg(0)),
                                    GUEST(const Quat, guest_arg(1)));
    g_eax = self;
    guest_return(8);
}

int matrix_writes_oriented_object_plain_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(OrientedObjectPlain));
}

/* 0x000C21C0: a class derived from the plain variant: the plain constructor, then its own
 * vtable and the same three values again (+0x10 and +0x2C zero, the latter through the
 * setter 0x000C08F0, and the 1.0 at +0x7C). Returns the object. */
#define ORIENTED_OBJECT_PLAIN_VA    0x000C0CB0u
#define ORIENTED_OBJECT_SET_2C_VA   0x000C08F0u
#define VTABLE_231C88               0x00231C88u

static void oriented_object_231c88_construct(uint32_t self, uint32_t vector, uint32_t orientation)
{
    OrientedObject *o = GUEST(OrientedObject, self);
    const uint32_t base_args[2] = { vector, orientation };
    const uint32_t zero = 0;

    guest_thiscall(ORIENTED_OBJECT_PLAIN_VA, self, 2, base_args);
    o->vtable = VTABLE_231C88;
    o->unknown_0x10 = 0;
    guest_thiscall(ORIENTED_OBJECT_SET_2C_VA, self, 1, &zero);
    o->vector_0x70.lane[3] = 1.0f;
}

/* thiscall, (vector, orientation) both by pointer; eax = the object. It writes what the
 * plain constructor does (matrix_writes_oriented_object_plain_construct). */
void matrix_glue_oriented_object_231c88_construct(void)
{
    const uint32_t self = g_ecx;
    oriented_object_231c88_construct(self, guest_arg(0), guest_arg(1));
    g_eax = self;
    guest_return(8);
}

/* 0x000B76A0: the closest points of two lines, each a point and a direction: P + s dP and
 * Q + t dQ. With w = Q - P and three-lane dot products summed z + (y + x):
 *   det = (dP.dP)(dQ.dQ) - (dP.dQ)^2
 *   s = ((dQ.dQ)(dP.w) - (dQ.w)(dP.dQ)) / det, or 0 for (nearly) parallel lines, that is
 *       unless (|(dP.dP)(dQ.dQ)| + (dP.dQ)^2) * 2^-20 < |det| (a NaN gives 0)
 *   t = ((dP.dQ) s - (dQ.w)) / (dQ.dQ)
 * The dot products are SSE, the rest x87 in the order written, with det and the square kept as
 * floats where the original stores them. Then the two points, all four lanes, and the square of
 * the distance between them. s and t are stored, and read back, before the points are formed. */
#define PARALLEL_EPSILON_VA 0x00230ED8u   /* 2^-20 */

typedef struct { uint32_t distance_sq, s, t, point_p, point_q; } ClosestPoints;   /* where the results go */

static float quat_dot3_zyx(const Quat *a, const Quat *b)
{
    return a->z * b->z + (a->y * b->y + a->x * b->x);
}

static float closest_line_fraction(float pp, float qq, float pq, float pw, float qw)
{
    const double product = x87_mul(qq, pp), square = x87_mul(pq, pq);
    const double det = x87_sub(product, square);
    const double limit = x87_mul(x87_add(fabs(product), (float)square), *GUEST(const float, PARALLEL_EPSILON_VA));
    if ((x87_compare(limit, fabs(det)) & (X87_C0 | X87_C2)) != X87_C0)
        return 0.0f;
    return (float)x87_div(x87_sub(x87_mul(qq, pw), x87_mul(qw, pq)), (float)det);
}

static void quat_line_point(Quat *out, const Quat *start, const Quat *direction, float k)
{
    out->x = start->x + k * direction->x;
    out->y = start->y + k * direction->y;
    out->z = start->z + k * direction->z;
    out->w = start->w + k * direction->w;
}

static void closest_points_of_lines(const Quat *P, const Quat *dP, const Quat *Q, const Quat *dQ,
                                    const ClosestPoints *to)
{
    const Quat w = { Q->x - P->x, Q->y - P->y, Q->z - P->z, Q->w - P->w };
    const float pq = quat_dot3_zyx(dP, dQ), pw = quat_dot3_zyx(dP, &w), qw = quat_dot3_zyx(dQ, &w);
    const float pp = quat_dot3_zyx(dP, dP), qq = quat_dot3_zyx(dQ, dQ);
    float *s = GUEST(float, to->s);
    Quat p, q, d;

    *s = closest_line_fraction(pp, qq, pq, pw, qw);
    const float t = (float)x87_div(x87_sub(x87_mul(pq, *s), qw), qq);
    *GUEST(float, to->t) = t;
    quat_line_point(&p, P, dP, *s);
    quat_line_point(&q, Q, dQ, t);
    *GUEST(Quat, to->point_p) = p;
    *GUEST(Quat, to->point_q) = q;
    d = (Quat){ p.x - q.x, p.y - q.y, p.z - q.z, p.w - q.w };
    *GUEST(float, to->distance_sq) = quat_dot3_zyx(&d, &d);
}

/* stdcall: P, dP, Q, dQ, then the five result addresses; ret 36. eax is left holding a stack
 * address, which the one caller (0x000B7A60) does not read. */
void matrix_glue_closest_points_of_lines(void)
{
    const ClosestPoints to = { guest_arg(4), guest_arg(5), guest_arg(6), guest_arg(7), guest_arg(8) };
    closest_points_of_lines(GUEST(const Quat, guest_arg(0)), GUEST(const Quat, guest_arg(1)),
                            GUEST(const Quat, guest_arg(2)), GUEST(const Quat, guest_arg(3)), &to);
    guest_return(36);
}

int matrix_writes_closest_points_of_lines(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(4), sizeof(float));
    n = add_write_range(out, max, n, guest_arg(5), sizeof(float));
    n = add_write_range(out, max, n, guest_arg(6), sizeof(float));
    n = add_write_range(out, max, n, guest_arg(7), sizeof(Quat));
    return add_write_range(out, max, n, guest_arg(8), sizeof(Quat));
}

/* 0x000BA340: a body's radius as its motion sees it: half the diagonal of the shape's box, taken with the body at the
 * origin, plus the distance from the box's middle to the centre of mass. Every length is SSE; the half and the sum
 * are x87. */
#define NO_TRANSFORM_VA 0x0024B6B0u
#define ONE_HALF_VA     0x00225C3Cu
typedef struct { uint8_t unknown_0x00[0x0C]; float radius; uint8_t unknown_0x10[0x10]; Quat centre_of_mass; } BodyMotion;
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t shape; uint8_t unknown_0x10[0x2C]; uint32_t motion; } ShapedBody;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t bounds; } ShapeBoundsVtable;  /* (transform, margin, Bounds4 out) */
_Static_assert(offsetof(BodyMotion, centre_of_mass) == 0x20, "BodyMotion layout");
_Static_assert(offsetof(ShapedBody, motion) == 0x3C, "ShapedBody layout");

/* the squares are added in this order: x and y, then z */
static float length_xyz(float x, float y, float z) { return sqrtf(z * z + (y * y + x * x)); }

static void body_radius_update(const ShapedBody *body, uint32_t bounds_va)
{
    const uint32_t args[3] = { NO_TRANSFORM_VA, 0, bounds_va };
    guest_thiscall(GUEST(const ShapeBoundsVtable, GUEST_U32(body->shape))->bounds, body->shape, 3, args);

    const Quat *min = &GUEST(const Bounds4, bounds_va)->min, *max = &GUEST(const Bounds4, bounds_va)->max;
    BodyMotion *motion = GUEST(BodyMotion, body->motion);
    const Quat *mass = &motion->centre_of_mass;
    const float diagonal = length_xyz(max->x - min->x, max->y - min->y, max->z - min->z);
    const float off_centre = length_xyz(0.5f * (min->x + max->x) - mass->x, 0.5f * (min->y + max->y) - mass->y,
                                        0.5f * (min->z + max->z) - mass->z);
    motion->radius = (float)x87_add(x87_mul(diagonal, *GUEST(const float, ONE_HALF_VA)), off_centre);
}

/* thiscall, no arguments; a frame aligned to 16 whose last 0x20 bytes are the box, with a saved register below it; the
 * caller reads no result. The shape's own method: objects_writes_decline. */
void matrix_glue_body_radius_update(void)
{
    const uint32_t entry = g_esp, aligned = (entry - 4u) & ~0xFu;
    g_esp = aligned - 0x40u;
    body_radius_update(GUEST(const ShapedBody, g_ecx), aligned - 0x20u);
    g_esp = entry;
    guest_return(0);
}

/* 0x000F3630 (slot +0x04 of the vtable 0x00234EA4, before attached_part_place's): load an attached part from
 * its resource. It is drawn as far as ten times its extra scale from its node: that is its bounding sphere,
 * round the origin. */
#define PART_PLACED_LIST_LOAD_VA 0x000E7860u /* thiscall (resource) */
#define ORIGIN_VEC3_VA           0x00278BECu /* a vector set at start */
#define PART_REACH_VA            0x002269F0u /* 10.0f */

typedef struct {
    uint8_t  unknown_0x00[0xB4];
    float    extra_scale;        /* +0xB4 */
    uint32_t offset[3];          /* +0xB8 */
    uint32_t rotation[4];        /* +0xC4 */
    uint32_t scale[3];           /* +0xD4 */
    uint32_t words[3];           /* +0xE0 */
} AttachedPartResource;
_Static_assert(offsetof(AttachedPartResource, words) == 0xE0, "AttachedPartResource layout");
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t bounds;             /* +0x14  AttachedPartBounds * */
    uint8_t  unknown_0x18[4];
    uint32_t words[3];           /* +0x1C */
    uint32_t offset[3];          /* +0x28  and on as AttachedPart */
    uint32_t rotation[4];        /* +0x34 */
    uint32_t scale[3];           /* +0x44 */
    uint8_t  world[0x40];        /* +0x50 */
    uint32_t extra_scale;        /* +0x90 */
    uint8_t  loaded;             /* +0x94 */
} LoadedPart;
_Static_assert(offsetof(LoadedPart, rotation) == offsetof(AttachedPart, rotation), "LoadedPart layout");
_Static_assert(offsetof(LoadedPart, extra_scale) == offsetof(AttachedPart, extra_scale), "LoadedPart layout");
typedef struct { uint8_t unknown_0x00[0x44]; Vec3 centre; float radius; } AttachedPartBounds;
_Static_assert(offsetof(AttachedPartBounds, radius) == 0x50, "AttachedPartBounds layout");

static void attached_part_load(uint32_t part_va, uint32_t resource_va)
{
    LoadedPart *part = GUEST(LoadedPart, part_va);
    const AttachedPartResource *resource = GUEST(const AttachedPartResource, resource_va);

    guest_thiscall(PART_PLACED_LIST_LOAD_VA, part_va, 1, &resource_va);
    memcpy(&part->extra_scale, &resource->extra_scale, sizeof part->extra_scale);
    memcpy(part->words, resource->words, sizeof part->words);
    memcpy(part->rotation, resource->rotation, sizeof part->rotation);
    memcpy(part->offset, resource->offset, sizeof part->offset);
    memcpy(part->scale, resource->scale, sizeof part->scale);
    part->loaded = 1;
    AttachedPartBounds *bounds = GUEST(AttachedPartBounds, part->bounds);
    const float radius = resource->extra_scale * *GUEST(const float, PART_REACH_VA);
    bounds->centre = *GUEST(const Vec3, ORIGIN_VEC3_VA);
    bounds->radius = radius;
}

/* thiscall (resource); ret 4; two saved registers. A class's load slot: its callers (the object maker) read
 * no result. The placed list allocates: matrix_writes_decline. */
void matrix_glue_attached_part_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    attached_part_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}

int matrix_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }


/* 0x000C9810 (from 0x000CAA20 and 0x00134DF0): the mass properties of a solid capsule between two points: a cylinder and two
 * half spheres, each with its own placement along the axis, put together by solids_combine. A half sphere has half the
 * inertia of a sphere, moved from the sphere's middle to its own centre of mass, 3/8 of the radius away. Returns whether it
 * was refused: a radius or mass not above zero (a NaN goes through (kept)). */
#define CAPSULE_ACOS_VA            0x000B8770u /* cdecl (float) -> float */
#define CAPSULE_TURN_VA            0x000B8830u /* thiscall on the quaternion (axis, angle) */
#define CAPSULE_TURN_ROWS_VA       0x000B8690u /* thiscall on the rows (quaternion) */
#define CAPSULE_SOLID_RESET_VA     0x000C83B0u /* thiscall (): solid_properties_block_reset */
#define CAPSULE_ROWS_SCALE_VA      0x000C8210u /* thiscall on the rows (vector whose x scales them) */
#define CAPSULE_ROWS_APPLY_VA      0x000B8C70u /* thiscall on the result (rows, vector) */
#define CAPSULE_SPHERE_VA          0x000C8400u /* cdecl (radius, mass, solid out): sphere_mass_properties */
#define CAPSULE_POINT_REMOVE_VA    0x000C8540u /* cdecl (point, mass, rows): inertia_remove_point_mass */
#define CAPSULE_SOLIDS_COMBINE_VA  0x000C8E20u /* cdecl (list, out): solids_combine */
#define CAPSULE_LIST_GROW_VA       0x000B9FA0u /* cdecl (list, element bytes): vector_reserve_double */
#define CAPSULE_MANAGER_VA         0x00270A80u
#define CAPSULE_HANDLER_VA         0x001ABBBBu
#define CAPSULE_ZERO_VA            0x00225C20u /* 0.0f */
#define CAPSULE_ONE_VA             0x00225C28u /* 1.0f */
#define CAPSULE_HALF_VA            0x00225C3Cu /* 0.5f */
#define CAPSULE_PI_VA              0x00232950u
#define CAPSULE_SPHERE_FACTOR_VA   0x00232954u /* 4 pi / 3 */
#define CAPSULE_ACROSS_FACTOR_VA   0x00228ED8u /* a cylinder's inertia across its axis: this times r r, */
#define CAPSULE_LENGTH_FACTOR_VA   0x00232958u /* and this times that times length length */
#define CAPSULE_ALONG_UP_VA        0x0023297Cu /* a cosine this large: no turning */
#define CAPSULE_UPPER_CENTRE_VA    0x00232978u /* a half sphere's centre of mass, in radii */
#define CAPSULE_LOWER_CENTRE_VA    0x00232974u
#define CAPSULE_LIST_TAG           0x12u
#define CAPSULE_LIST_NOT_OWN       0x80000000u
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t release; } CapsuleManagerVtable;    /* +0x14  (block, bytes, tag) */
_Static_assert(offsetof(CapsuleManagerVtable, release) == 0x14, "CapsuleManagerVtable layout");
typedef struct {                 /* the original's locals from its frame's bottom on */
    uint8_t              registers[0x1C];
    SolidPartList        solids; /* +0x1C */
    uint32_t             capacity;           /* +0x24  of that list */
    uint8_t              unknown_0x28[8];
    float                vector[4];          /* +0x30 */
    uint8_t              unknown_0x40[0x10];
    float                turn[4];            /* +0x50  a quaternion */
    float                rows[3][4];         /* +0x60  turns the up axis (z) into the capsule's */
    float                middle[4];          /* +0x90 */
    float                turn_axis[4];       /* +0xA0 */
    SolidPropertiesBlock cylinder;           /* +0xB0  then the whole sphere */
    float                half[4];            /* +0x140  x: one half */
    SolidPropertiesBlock half_sphere[2];     /* +0x150 */
} CapsuleFrame;
_Static_assert(offsetof(CapsuleFrame, vector) == 0x30 && offsetof(CapsuleFrame, rows) == 0x60, "CapsuleFrame layout");
_Static_assert(offsetof(CapsuleFrame, cylinder) == 0xB0 && offsetof(CapsuleFrame, half) == 0x140, "CapsuleFrame layout");
_Static_assert(offsetof(CapsuleFrame, half_sphere) == 0x150 && sizeof(CapsuleFrame) == 0x270, "CapsuleFrame layout");
#define CAPSULE_LOCAL(frame_va, name) ((frame_va) + (uint32_t)offsetof(CapsuleFrame, name))
typedef struct { uint32_t start, end; float radius, mass; } CapsuleBetween;
typedef struct { float length, cylinder_volume, cylinder_mass, sphere_volume, sphere_mass; } CapsuleSizes;

static float capsule_constant(uint32_t va) { return *GUEST(const float, va); }
static uint32_t capsule_float_bits(float f) { uint32_t bits; memcpy(&bits, &f, sizeof bits); return bits; }

/* one over the root, as the estimate and one Newton step give it */
static float capsule_inverse_root(float s)
{
    const float r = sse_rsqrtss(s);
    return (0.5f * r) * (3.0f - (s * r) * r);
}

static float squares_xyz(const float v[4]) { return v[2] * v[2] + (v[1] * v[1] + v[0] * v[0]); }

static void capsule_rows_plain(float rows[3][4])
{
    memset(rows, 0, 3 * sizeof rows[0]);
    rows[0][0] = rows[1][1] = rows[2][2] = 1.0f;
}

/* the turn that takes the up axis to `axis`; none for one of no length or nearly up or down */
static void capsule_rows_make(const float axis[4], float length, uint32_t frame_va)
{
    static const float k_up[4] = { 0.0f, 0.0f, 1.0f, 0.0f };
    CapsuleFrame *frame = GUEST(CapsuleFrame, frame_va);
    float unit[4], across[4], dot[4];
    if (!(length > capsule_constant(CAPSULE_ZERO_VA))) {
        capsule_rows_plain(frame->rows);
        return;
    }
    const float to_unit = capsule_inverse_root(squares_xyz(axis));
    for (int lane = 0; lane < 4; lane++) {
        unit[lane] = to_unit * axis[lane];
        dot[lane] = unit[lane] * k_up[lane];
    }
    const float cosine = dot[2] + (dot[1] + dot[0]);
    if (!(fabsf(cosine) < capsule_constant(CAPSULE_ALONG_UP_VA))) {
        capsule_rows_plain(frame->rows);
        return;
    }
    across[0] = k_up[1] * unit[2] - k_up[2] * unit[1];
    across[1] = k_up[2] * unit[0] - k_up[0] * unit[2];
    across[2] = k_up[0] * unit[1] - k_up[1] * unit[0];
    across[3] = k_up[3] * unit[3] - k_up[3] * unit[3];
    const float to_unit_across = capsule_inverse_root(squares_xyz(across));
    for (int lane = 0; lane < 4; lane++)
        frame->turn_axis[lane] = to_unit_across * across[lane];
    const uint32_t cosine_bits = capsule_float_bits(cosine), turn = CAPSULE_LOCAL(frame_va, turn);
    guest_call(CAPSULE_ACOS_VA, 0, 0, 1, &cosine_bits);
    const uint32_t axis_angle[2] = { CAPSULE_LOCAL(frame_va, turn_axis), capsule_float_bits((float)guest_pop_st0()) };
    guest_thiscall(CAPSULE_TURN_VA, turn, 2, axis_angle);
    guest_thiscall(CAPSULE_TURN_ROWS_VA, CAPSULE_LOCAL(frame_va, rows), 1, &turn);
}

/* the mass is shared out by volume */
static CapsuleSizes capsule_sizes(const CapsuleBetween *capsule, float length)
{
    const float radius = capsule->radius;
    CapsuleSizes sizes = { .length = length };
    sizes.sphere_volume = (float)x87_mul(x87_mul(x87_mul(radius, radius), radius), capsule_constant(CAPSULE_SPHERE_FACTOR_VA));
    const double cylinder = x87_mul(x87_mul(x87_mul(length, radius), radius), capsule_constant(CAPSULE_PI_VA));
    sizes.cylinder_volume = (float)cylinder;
    const double per_volume = x87_div(capsule_constant(CAPSULE_ONE_VA), x87_add(cylinder, sizes.sphere_volume));
    sizes.sphere_mass = (float)x87_mul(x87_mul(sizes.sphere_volume, per_volume), capsule->mass);
    sizes.cylinder_mass = (float)x87_mul(x87_mul(per_volume, sizes.cylinder_volume), capsule->mass);
    return sizes;
}

/* the two words a solid does not set are not copied */
static void capsule_solid_add(uint32_t list_va, uint32_t *capacity, const SolidPropertiesBlock *solid)
{
    SolidPartList *list = GUEST(SolidPartList, list_va);
    const uint32_t grow[2] = { list_va, (uint32_t)sizeof *solid };
    if (list->count == (int32_t)(*capacity & ~CAPSULE_LIST_NOT_OWN))
        guest_call(CAPSULE_LIST_GROW_VA, 0, 0, 2, grow);
    SolidPropertiesBlock *entry = &GUEST(SolidPropertiesBlock, list->part)[list->count];
    list->count++;
    entry->solid.volume = solid->solid.volume;
    entry->solid.mass = solid->solid.mass;
    memcpy(entry->solid.centre_of_mass, solid->solid.centre_of_mass, sizeof entry->solid.centre_of_mass);
    memcpy(entry->solid.inertia, solid->solid.inertia, sizeof entry->solid.inertia);
    memcpy(entry->second_inertia, solid->second_inertia, sizeof entry->second_inertia);
}

/* the placement: the turn, then where */
static void capsule_solid_place(SolidPropertiesBlock *solid, const CapsuleFrame *frame)
{
    memcpy(solid->second_inertia, frame->rows, sizeof frame->rows);
    memcpy(solid->second_inertia[3], frame->middle, sizeof frame->middle);
}

static void capsule_cylinder_add(uint32_t frame_va, const CapsuleSizes *sizes, float radius)
{
    CapsuleFrame *frame = GUEST(CapsuleFrame, frame_va);
    SolidPropertiesBlock *cylinder = &frame->cylinder;
    const float radius_squared = (float)x87_mul(radius, radius), across_factor = capsule_constant(CAPSULE_ACROSS_FACTOR_VA);
    guest_thiscall(CAPSULE_SOLID_RESET_VA, CAPSULE_LOCAL(frame_va, cylinder), 0, NULL);
    const double by_length = x87_mul(x87_mul(x87_mul(sizes->length, sizes->length), across_factor), capsule_constant(CAPSULE_LENGTH_FACTOR_VA));
    const float across = (float)x87_add(by_length, x87_mul(radius_squared, across_factor));
    capsule_solid_place(cylinder, frame);
    memset(cylinder->solid.inertia, 0, sizeof cylinder->solid.inertia);
    cylinder->solid.inertia[0][0] = across;
    cylinder->solid.inertia[1][1] = across;
    cylinder->solid.inertia[2][2] = (float)x87_mul(radius_squared, capsule_constant(CAPSULE_HALF_VA));
    memset(cylinder->solid.centre_of_mass, 0, sizeof cylinder->solid.centre_of_mass);
    memset(frame->vector, 0, sizeof frame->vector);
    frame->vector[0] = sizes->cylinder_mass;
    const uint32_t scale = CAPSULE_LOCAL(frame_va, vector);
    guest_thiscall(CAPSULE_ROWS_SCALE_VA, CAPSULE_LOCAL(frame_va, cylinder.solid.inertia), 1, &scale);
    cylinder->solid.volume = sizes->cylinder_volume;
    cylinder->solid.mass = sizes->cylinder_mass;
    capsule_solid_add(CAPSULE_LOCAL(frame_va, solids), &frame->capacity, cylinder);
}

/* `along`: how far up the axis the flat side is; `centre`: from there to the centre of mass */
static void capsule_half_sphere_add(uint32_t frame_va, const CapsuleSizes *sizes, float radius, int which, float along, uint32_t centre_va)
{
    CapsuleFrame *frame = GUEST(CapsuleFrame, frame_va);
    const uint32_t solid_va = CAPSULE_LOCAL(frame_va, half_sphere) + (uint32_t)which * (uint32_t)sizeof(SolidPropertiesBlock);
    const uint32_t inertia_va = solid_va + (uint32_t)offsetof(SolidPropertiesBlock, solid.inertia);
    SolidPropertiesBlock *solid = GUEST(SolidPropertiesBlock, solid_va), *sphere = &frame->cylinder;
    const uint32_t half = CAPSULE_LOCAL(frame_va, half);
    guest_thiscall(CAPSULE_SOLID_RESET_VA, solid_va, 0, NULL);
    capsule_solid_place(solid, frame);
    memset(frame->vector, 0, sizeof frame->vector);
    frame->vector[2] = along;
    const uint32_t apply[2] = { CAPSULE_LOCAL(frame_va, rows), CAPSULE_LOCAL(frame_va, vector) };
    guest_thiscall(CAPSULE_ROWS_APPLY_VA, CAPSULE_LOCAL(frame_va, vector), 2, apply);
    for (int lane = 0; lane < 4; lane++) {
        frame->vector[lane] = frame->vector[lane] + solid->second_inertia[3][lane];
        solid->second_inertia[3][lane] = frame->vector[lane];
    }
    memset(solid->solid.centre_of_mass, 0, sizeof solid->solid.centre_of_mass);
    solid->solid.centre_of_mass[2] = (float)x87_mul(radius, capsule_constant(centre_va));

    const uint32_t whole[3] = { capsule_float_bits(radius), capsule_float_bits(sizes->sphere_mass), CAPSULE_LOCAL(frame_va, cylinder) };
    memset(sphere->solid.inertia, 0, sizeof sphere->solid.inertia);
    guest_call(CAPSULE_SPHERE_VA, 0, 0, 3, whole);
    memcpy(solid->solid.inertia, sphere->solid.inertia, sizeof solid->solid.inertia);
    memset(frame->half, 0, sizeof frame->half);
    frame->half[0] = 0.5f;
    guest_thiscall(CAPSULE_ROWS_SCALE_VA, inertia_va, 1, &half);
    const float mass = (float)x87_mul(sizes->sphere_mass, capsule_constant(CAPSULE_HALF_VA));
    const uint32_t point[3] = { solid_va + (uint32_t)offsetof(SolidPropertiesBlock, solid.centre_of_mass), capsule_float_bits(mass), inertia_va };
    guest_call(CAPSULE_POINT_REMOVE_VA, 0, 0, 3, point);
    solid->solid.volume = (float)x87_mul(sizes->sphere_volume, capsule_constant(CAPSULE_HALF_VA));
    solid->solid.mass = mass;
    capsule_solid_add(CAPSULE_LOCAL(frame_va, solids), &frame->capacity, solid);
}

static void capsule_solids_free(const CapsuleFrame *frame)
{
    const uint32_t manager = GUEST_U32(CAPSULE_MANAGER_VA);
    if (frame->capacity & CAPSULE_LIST_NOT_OWN)
        return;
    const uint32_t release[3] = { frame->solids.part, frame->capacity * (uint32_t)sizeof(SolidPropertiesBlock), CAPSULE_LIST_TAG };
    guest_thiscall(GUEST(const CapsuleManagerVtable, GUEST_U32(manager))->release, manager, 3, release);
}

static bool capsule_mass_properties(const CapsuleBetween *capsule, uint32_t out_va, uint32_t frame_va)
{
    CapsuleFrame *frame = GUEST(CapsuleFrame, frame_va);
    const float *start = GUEST(const float, capsule->start), *end = GUEST(const float, capsule->end);
    float axis[4];
    if (capsule->mass <= capsule_constant(CAPSULE_ZERO_VA) || capsule->radius <= capsule_constant(CAPSULE_ZERO_VA))
        return true;
    for (int lane = 0; lane < 4; lane++)
        axis[lane] = end[lane] - start[lane];
    const float length = sqrtf(squares_xyz(axis));
    capsule_rows_make(axis, length, frame_va);
    for (int lane = 0; lane < 4; lane++)
        frame->middle[lane] = 0.5f * (start[lane] + end[lane]);
    frame->solids = (SolidPartList){ 0, 0 };
    frame->capacity = CAPSULE_LIST_NOT_OWN;
    const CapsuleSizes sizes = capsule_sizes(capsule, length);
    const float half_length = (float)x87_mul(length, capsule_constant(CAPSULE_HALF_VA));
    capsule_cylinder_add(frame_va, &sizes, capsule->radius);
    capsule_half_sphere_add(frame_va, &sizes, capsule->radius, 0, half_length, CAPSULE_UPPER_CENTRE_VA);
    capsule_half_sphere_add(frame_va, &sizes, capsule->radius, 1, -half_length, CAPSULE_LOWER_CENTRE_VA);
    const uint32_t combine[2] = { CAPSULE_LOCAL(frame_va, solids), out_va };
    guest_call(CAPSULE_SOLIDS_COMBINE_VA, 0, 0, 2, combine);     /* whether that failed is not looked at (kept) */
    capsule_solids_free(frame);
    return false;
}

/* cdecl (start, end, radius, mass, out); plain ret; a frame aligned to 16 with an exception record at its top; eax = 1 when
 * refused, else 0. The list's blocks come from the memory manager: objects_writes_decline. */
void matrix_glue_capsule_mass_properties(void)
{
    const uint32_t entry = g_esp, out = guest_arg(4), top = (entry - 4u) & ~0xFu, chain = GUEST_U32(g_fs_base);
    const uint32_t radius_bits = guest_arg(2), mass_bits = guest_arg(3);
    CapsuleBetween capsule = { .start = guest_arg(0), .end = guest_arg(1) };
    memcpy(&capsule.radius, &radius_bits, sizeof capsule.radius);
    memcpy(&capsule.mass, &mass_bits, sizeof capsule.mass);
    GUEST_U32(entry - 0x04u) = g_ebp;
    GUEST_U32(top - 0x04u) = 0;
    GUEST_U32(top - 0x08u) = CAPSULE_HANDLER_VA;
    GUEST_U32(top - 0x0Cu) = chain;
    GUEST_U32(g_fs_base) = top - 0x0Cu;
    g_esp = top - 0x280u;
    g_eax = capsule_mass_properties(&capsule, out, top - 0x280u) ? 1u : 0u;
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(0);
}
