/*
 * Matrices, segments, interpolation, curves and clamps.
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
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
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

/* 0x000D78C0: set the 3x3 rotation part of a 3x4 matrix (rows of four
 * floats, 16 bytes apart) to the identity. The 1.0 is the float constant at
 * 0x00225C28, copied as it is; the fourth column is left alone. eax is
 * untouched. */

typedef struct { uint32_t m[3][4]; } Mat34Bits;      /* floats, handled as bits */

static void mat34_set_rotation_identity(Mat34Bits *m)
{
    uint32_t one = GUEST_U32(CONST_ONE_VA);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            m->m[r][c] = r == c ? one : 0u;
}

void geometry_glue_mat34_set_rotation_identity(void)
{
    mat34_set_rotation_identity(GUEST(Mat34Bits, g_ecx));
    guest_return(0);
}

int geometry_writes_ecx_30(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x30); }

/* 0x000F79E0: smooth noise at a point: the lattice noise (0x000F7700) at the four whole points around it,
 *     fx = x - floor x,   fy = y - floor y
 *     low  = (n(x1, y0) fx + n(x0, y0) (1 - fx)) (1 - fy)
 *     high = (n(x0, y1) (1 - fx) + n(x1, y1) fx) fy
 *     noise = low + high
 * The noise routines are called by a convention of the compiler's own, with floats in the SSE registers: the
 * lattice noise takes y in xmm3 and x in xmm6, and both leave their result in xmm0. The original's argument
 * slots are scratch: the first ends holding the third product, the second 1 - fx (kept). */
#define NOISE_LATTICE_VA 0x000F7700u         /* registers, see above; not readable yet */
#define NOISE_FLOOR_VA   0x000D41E0u         /* (float); result on the x87 */
#ifndef RECOMP_XMM_DEFINED
#define RECOMP_XMM_DEFINED
typedef union RecompXmm { float f[4]; double d[2]; uint32_t u[4]; int32_t i[4]; uint64_t q[2]; } RecompXmm;
#endif
extern __thread RecompXmm g_xmm0, g_xmm3, g_xmm6;

static float noise_lattice(float x, float y)
{
    g_xmm3 = (RecompXmm){ .f = { y } };
    g_xmm6 = (RecompXmm){ .f = { x } };
    guest_thiscall(NOISE_LATTICE_VA, 0, 0, NULL);
    return g_xmm0.f[0];
}

static float noise_floor(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    guest_thiscall(NOISE_FLOOR_VA, 0, 1, &bits);
    return (float)guest_pop_st0();
}

typedef struct { float x, y; } NoiseSlots;   /* the arguments */

static float noise_smooth(NoiseSlots *slots)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float x0 = noise_floor(slots->x), fx = slots->x - x0;
    const float y0 = noise_floor(slots->y), fy = (float)x87_sub((double)slots->y, (double)y0);
    const float x1 = x0 + one, y1 = y0 + one, past_fx = one - fx;

    const float right_low = noise_lattice(x1, y0) * fx;
    const float left_low = noise_lattice(x0, y0) * past_fx;
    const float low = (right_low + left_low) * (one - fy);
    const float left_high = noise_lattice(x0, y1) * past_fx;
    const float right_high = noise_lattice(x1, y1) * fx;
    slots->x = left_high;
    slots->y = past_fx;
    return low + (left_high + right_high) * fy;
}

/* (x, y), floats; ret 8; five words of locals. The result is in xmm0 (low + high), which no harness compares:
 * the two argument slots are. The caller reads no other register. */
void geometry_glue_noise_smooth(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    const float noise = noise_smooth(GUEST(NoiseSlots, entry + 4u));
    g_xmm0 = (RecompXmm){ .f = { noise } };
    g_esp = entry;
    guest_return(8);
}

int geometry_writes_noise_smooth(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(NoiseSlots));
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

void geometry_glue_frame_mirror(void) { g_eax = frame_mirror(GUEST(MirrorFrame, g_ecx)); guest_return(0); }

int geometry_writes_ecx_c_24(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x0Cu, 0x24); }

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

void geometry_glue_point_in_limits(void)
{
    g_eax = (uint32_t)point_in_limits(GUEST(float, guest_arg(0)), GUEST(float, guest_arg(1)));
    guest_return(8);
}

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

void geometry_glue_mat34_rotate_vec(void)
{
    uint32_t v = guest_arg(1);
    mat34_rotate_vec(GUEST(float, g_ecx), GUEST(const float, guest_arg(0)), GUEST(const float, v));
    g_eax = v;
    guest_return(8);
}

int leaves_writes_ecx_16(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 16); }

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

void geometry_glue_segment_pick_end(void)
{
    g_eax = segment_pick_end(GUEST(Segment, g_ecx), GUEST(const float, guest_arg(0)), GUEST(uint32_t, guest_arg(1)));
    guest_return(8);
}

int geometry_writes_arg1_16(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(1), 16); }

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

void geometry_glue_mat4_point_to_local(void)
{
    uint32_t m = guest_arg(0), p = guest_arg(1);
    mat4_point_to_local(GUEST(float, g_ecx), GUEST(const Mat4F, m), GUEST(const float, p));
    g_eax = m;
    g_edx = p;                           /* residue */
    guest_return(8);
}

/* 0x000F4670: where segment a-b crosses the height h: with d0 = h - a.z and
 * d1 = b.z - a.z (SSE single), no crossing when 0 > d0 or d0 > d1;
 * otherwise f = d0 * (1 / d1) is kept and out = (a.xy + (b.xy - a.xy) f,
 * h). The second lane rereads the stored f (kept). */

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

void geometry_glue_segment_cross_height(void)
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

int geometry_writes_segment_cross_height(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + 0x884u, 4);
    return add_write_range(out, max, n, guest_arg(0), 12);
}

/* 0x000B0D20: lerp(a, b, t) = (1 - t) a + b t, x87, each step rounded to
 * the precision control. Arguments a, b, t; ret 12; result in ST0. */
static double lerp_x87(double a, double b, double t)
{
    return x87_round(x87_round(x87_sub(CONST_225C28_F, t) * a) + x87_mul(b, t));
}

void geometry_glue_lerp(void)
{
    double r = lerp_x87(*GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u), *GUEST(float, g_esp + 12u));
    guest_return(12);
    guest_return_st0(r);
}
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

void geometry_glue_clamp_sum_to_count(void)
{
    int32_t v = (int32_t)(guest_arg(0) + guest_arg(1));
    g_eax = (uint32_t)clamp_to_count(GUEST(Count38, g_ecx), v);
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

void geometry_glue_bits_interleave(void)
{
    g_eax = bits_interleave((int32_t)g_ecx, (int32_t)g_edx, (int32_t)guest_arg(0), (int32_t)guest_arg(1));
    guest_return(8);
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

void geometry_glue_mat3_combine_rows(void)
{
    uint32_t m = guest_arg(0);
    mat3_combine_rows(GUEST(float, g_ecx), GUEST(const Mat34F, m), GUEST(const float, guest_arg(1)));
    g_eax = m;
    guest_return(8);
}
/* 0x000B7690: out := the segment's second end (Segment, batch 2). */
static void segment_end_b(const Segment *seg, uint32_t *out) { memcpy(out, seg->b, 16); }

void geometry_glue_get_vec4_20(void)
{
    uint32_t out = guest_arg(0);
    segment_end_b(GUEST(Segment, g_ecx), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(4);
}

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

void geometry_glue_mat34_transpose3(void)
{
    uint32_t fifth;
    g_eax = mat34_transpose3(GUEST(Mat34Bits, g_ecx), GUEST(const Mat34Bits, guest_arg(0)), &fifth);
    g_edx = fifth;
    guest_return(4);
}

/* 0x000D7900: out = the 3x3 part of m transposed, times v:
 *     out[j] = (m[2][j] v.z + m[1][j] v.y) + v.x m[0][j]     (SSE single)
 * v is re-read for each component after the previous one is stored, so
 * out == v mixes -- kept. */
static void mat3_transpose_mul(float *out, const Mat34F *m, const float *v)
{
    for (int j = 0; j < 3; j++)
        out[j] = (m->m[2][j] * v[2] + m->m[1][j] * v[1]) + v[0] * m->m[0][j];
}

void geometry_glue_mat3_transpose_mul(void)
{
    uint32_t m = guest_arg(0);
    mat3_transpose_mul(GUEST(float, g_ecx), GUEST(const Mat34F, m), GUEST(const float, g_edx));
    g_eax = m;
    guest_return(4);
}

/* 0x000B0D40: out = lerp(a, b, t) on three floats: (1 - t) a + t b per
 * component, x87 rounded at every step. All reads come before the stores;
 * z is stored first. Returns z (its bits are left in ecx). */
static float vec3_lerp(float *out, const float *a, const float *b, double t)
{
    double u = x87_sub(CONST_225C28_F, t), r[3];
    for (int i = 0; i < 3; i++)
        r[i] = x87_round(x87_mul(u, a[i]) + x87_mul(t, b[i]));
    out[2] = (float)r[2];
    out[0] = (float)r[0];
    out[1] = (float)r[1];
    return (float)r[2];
}

void geometry_glue_vec3_lerp(void)
{
    uint32_t out = g_ecx;
    float z = vec3_lerp(GUEST(float, out), GUEST(const float, g_edx), GUEST(const float, guest_arg(0)),
                        *GUEST(float, g_esp + 8u));
    g_eax = out;
    memcpy(&g_ecx, &z, 4);
    guest_return(8);
}

/* 0x000C2580: out := the scale matrix back: diag(1/ix, 1/iy, 1/iz) of the
 * inverse scale, the rest zero;
 * x87 divisions, rounded to the precision control. Returns 1/sz. */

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

void geometry_glue_inverse_scale_matrix(void)
{
    uint32_t out = guest_arg(0);
    float z = inverse_scale_matrix(GUEST(Scaled, g_ecx), GUEST(Mat34F, out));
    memcpy(&g_ecx, &z, 4);               /* residue */
    g_eax = out;
    guest_return(4);
}

int geometry_writes_arg0_30(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 0x30); }
/* 0x000144C0: max(a, b) of two floats, x87: b when a < b, else a (so a NaN
 * in either position gives a). *status = the compare's status word (left in
 * ax). */
static float float_max(float a, float b, uint16_t *status)
{
    uint16_t cc = x87_compare(a, b);
    *status = x87_status_word();
    return (cc & (X87_C0 | X87_C2)) == X87_C0 ? b : a;
}

void geometry_glue_float_max(void)
{
    uint16_t sw;
    double r = float_max(*GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u), &sw);
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(8);
    guest_return_st0(r);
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

void geometry_glue_extrapolate_pairs(void)
{
    uint32_t r = guest_arg(0);
    extrapolate_pairs(GUEST(SegmentPair, r), *GUEST(float, g_esp + 8u));
    g_eax = r;
    guest_return(8);
}

int geometry_writes_extrapolate_pairs(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0) + 0x10u, 8);
    return add_write_range(out, max, n, guest_arg(0) + 0x30u, 8);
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

void geometry_glue_get_extent(void)
{
    uint32_t out = guest_arg(0);
    glue_extent_result(get_extent(GUEST(HasExtent, g_ecx), GUEST(uint32_t, out)), out);
}

int geometry_writes_arg0_8(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), 8); }
/* 0x000F88B0: out := the owner's second extent, else (0.0, 0.0). Returns
 * whether the owner's was used. */
static bool get_extent_78(const HasExtent *o, uint32_t *out)
{
    const ExtentOwner *owner = extent_owner(o);
    out[0] = owner ? owner->extent_78[0] : 0u;
    out[1] = owner ? owner->extent_78[1] : 0u;
    return owner != NULL;
}

void geometry_glue_get_extent_78(void)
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

void geometry_glue_set_scale_2d(void)
{
    const uint32_t *scale = GUEST(const uint32_t, guest_arg(0));
    if (set_scale_2d(GUEST(Scale2D, g_ecx), scale)) {
        g_edx = scale[0];                /* residue: sx, sy */
        g_eax = scale[1];
    }
    guest_return(4);
}

int geometry_writes_ecx_20_20(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x20u, 0x20); }

/* 0x000E52C0: set the 2D scale of every render element this object draws.
 * Its list holder (+0x08, first node at +0x0C of that) chains nodes through
 * +0x10; each node's attached record (+0x18) is either one element array
 * (kind 0xC) or a group of element arrays (kind 7, gated on the first group
 * being kind 0xC — only the first is checked, kept). Every element gets
 * set_scale_2d with the caller's scale pair. Returns 0. */
typedef struct { uint8_t unknown_0x00[8]; uint32_t holder; } Scale2dOwner;       /* +0x08 */
typedef struct { uint8_t unknown_0x00[0xC]; uint32_t first; } Scale2dListHead;   /* +0x0C */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t next;               /* +0x10 */
    uint8_t  unknown_0x14[4];
    uint32_t attached;           /* +0x18  Scale2dAttached * */
} Scale2dNode;
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t kind;               /* +0x10  7 = groups, 0xC = one element array */
    uint8_t  unknown_0x14[0xC];
    uint32_t groups;             /* +0x20  kind 7: inline Scale2dGroup *[group_count] array */
    uint32_t elements;           /* +0x24  kind 0xC: Scale2D *[count] */
    uint32_t count;              /* +0x28  kind 0xC */
    uint8_t  unknown_0x2C[0xC];
    uint32_t group_count;        /* +0x38  kind 7 */
} Scale2dAttached;
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t kind;               /* +0x10 */
    uint8_t  unknown_0x14[0x10];
    uint32_t elements;           /* +0x24  Scale2D *[count] */
    uint32_t count;              /* +0x28 */
} Scale2dGroup;
_Static_assert(offsetof(Scale2dNode, attached) == 0x18, "Scale2dNode layout");
_Static_assert(offsetof(Scale2dAttached, group_count) == 0x38, "Scale2dAttached layout");
_Static_assert(offsetof(Scale2dGroup, elements) == 0x24, "Scale2dGroup layout");

static void scale_2d_walk(uint32_t self_va, uint32_t scale_va,
                          void (*each)(uint32_t element_va, const uint32_t *scale))
{
    const uint32_t *scale = GUEST(const uint32_t, scale_va);
    uint32_t node_va = GUEST(const Scale2dListHead,
                             GUEST(const Scale2dOwner, self_va)->holder)->first;
    while (node_va) {
        const Scale2dNode *node = GUEST(const Scale2dNode, node_va);
        const uint32_t att_va = node->attached;
        if (att_va) {
            const Scale2dAttached *a = GUEST(const Scale2dAttached, att_va);
            if (a->kind == 7u) {
                const uint32_t *group_vas = GUEST(const uint32_t, att_va + (uint32_t)offsetof(Scale2dAttached, groups));
                if (GUEST(const Scale2dGroup, group_vas[0])->kind == 0xCu) {
                    for (uint32_t i = 0; i < a->group_count; i++) {
                        const Scale2dGroup *g = GUEST(const Scale2dGroup, group_vas[i]);
                        const uint32_t *els = GUEST(const uint32_t, g->elements);
                        for (uint32_t j = 0; j < g->count; j++)
                            each(els[j], scale);
                    }
                }
            } else if (a->kind == 0xCu) {
                const uint32_t *els = GUEST(const uint32_t, a->elements);
                for (uint32_t j = 0; j < a->count; j++)
                    each(els[j], scale);
            }
        }
        node_va = node->next;
    }
}

static void scale_2d_set_each(uint32_t element_va, const uint32_t *scale)
{
    set_scale_2d(GUEST(Scale2D, element_va), scale);
}

void geometry_glue_scale_2d_apply(void)
{
    const uint32_t self = g_ecx;
    scale_2d_walk(self, guest_arg(0), scale_2d_set_each);
    g_eax = 0;                    /* both exits leave the result zero */
    guest_return(4);
}

int geometry_writes_scale_2d_apply(GuestRange *out, int max)
{
    /* every byte written is the 0x20 bytes at +0x20 of an element reached
     * from the entry state; the walk is the routine's own */
    int n = 0;
    const uint32_t head_va = GUEST(const Scale2dOwner, g_ecx)->holder;
    uint32_t node_va = GUEST(const Scale2dListHead, head_va)->first;
    while (node_va) {
        const Scale2dNode *node = GUEST(const Scale2dNode, node_va);
        const uint32_t att_va = node->attached;
        if (att_va) {
            const Scale2dAttached *a = GUEST(const Scale2dAttached, att_va);
            if (a->kind == 7u) {
                const uint32_t *group_vas = GUEST(const uint32_t, att_va + (uint32_t)offsetof(Scale2dAttached, groups));
                if (GUEST(const Scale2dGroup, group_vas[0])->kind == 0xCu) {
                    for (uint32_t i = 0; i < a->group_count && n >= 0; i++) {
                        const Scale2dGroup *g = GUEST(const Scale2dGroup, group_vas[i]);
                        const uint32_t *els = GUEST(const uint32_t, g->elements);
                        for (uint32_t j = 0; j < g->count && n >= 0; j++)
                            n = add_write_range(out, max, n, els[j] + 0x20u, 0x20);
                    }
                }
            } else if (a->kind == 0xCu) {
                const uint32_t *els = GUEST(const uint32_t, a->elements);
                for (uint32_t j = 0; j < a->count && n >= 0; j++)
                    n = add_write_range(out, max, n, els[j] + 0x20u, 0x20);
            }
        }
        node_va = node->next;
    }
    if (getenv("DAH_DEBUG_SCALER"))
        fprintf(stderr, "[SCALER] writes: ranges=%d (~%u bytes)\n", n, (unsigned)n * 32u);
    return n;
}

/* 0x000C8260: out[k] := m times v[k] for three vectors, each a combination
 * of m's rows as in mat3_combine_rows (all four lanes, SSE single), one
 * vector at a time. */
static void mat3_transform3(float *out, const Mat34F *m, const float *v)
{
    for (int k = 0; k < 3; k++)
        mat3_combine_rows(out + 4 * k, m, v + 4 * k);
}

void geometry_glue_mat3_transform3(void)
{
    uint32_t out = g_ecx, src = guest_arg(1), m = guest_arg(0);
    mat3_transform3(GUEST(float, out), GUEST(const Mat34F, m), GUEST(const float, src));
    g_ecx = out - src;                   /* residue: out - src, m, past the source */
    g_edx = m;
    g_eax = src + 48u;
    guest_return(8);
}

int geometry_writes_ecx_48(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 48); }

/* 0x000C82D0: mat3_transform3 of the TRANSPOSE of the source's 3x3 part (its
 * fourth lane, w, stays). The three source rows are copied to a local frame;
 * the three pairs across the diagonal are swapped, the ones read back through
 * the x87 (bit-exact, but a signalling NaN comes out quiet). */
typedef struct { float row[3][4]; } Mat3Rows;

static void mat3_transform3_transposed(float *out, const Mat34F *m, const Mat3Rows *src)
{
    Mat3Rows t = *src;
    float first;

    first = t.row[0][1];  t.row[0][1] = x87_float_copy(t.row[1][0]);  t.row[1][0] = first;
    first = t.row[0][2];  t.row[0][2] = x87_float_copy(t.row[2][0]);  t.row[2][0] = first;
    first = t.row[1][2];  t.row[1][2] = x87_float_copy(t.row[2][1]);  t.row[2][1] = first;
    mat3_transform3(out, m, &t.row[0][0]);
}

/* out in ecx; arguments m, then the source (callee pops both). The original
 * returns what mat3_transform3 leaves in eax (an address in its own frame):
 * callers do not read it, so eax is left alone and the row is RET_VOID. */
void geometry_glue_mat3_transform3_transposed(void)
{
    mat3_transform3_transposed(GUEST(float, g_ecx), GUEST(const Mat34F, guest_arg(0)),
                               GUEST(const Mat3Rows, guest_arg(1)));
    guest_return(8);
}

/* 0x000C8380: turn a 3x3 matrix (an inertia, say) into another frame: self := the rows of
 * (rotation transposed) put through self, put through the rotation:
 *   tmp  = mat3_transform3_transposed(self, rotation)
 *   self = mat3_transform3(rotation, tmp)
 * The working matrix is a local; all four lanes are carried as those two do. */
static void mat3_change_frame(Mat34F *self, const Mat34F *rotation)
{
    Mat3Rows tmp, basis;
    memcpy(&basis, rotation, sizeof basis);
    mat3_transform3_transposed(&tmp.row[0][0], self, &basis);
    mat3_transform3(&self->m[0][0], rotation, &tmp.row[0][0]);
}

/* thiscall, one argument (the rotation); ret 4. One caller hands eax on, so it is kept: the
 * end of the working matrix, which is the original's 16-byte aligned frame address. */
void geometry_glue_mat3_change_frame(void)
{
    mat3_change_frame(GUEST(Mat34F, g_ecx), GUEST(const Mat34F, guest_arg(0)));
    g_eax = (g_esp - 4u) & ~15u;
    guest_return(4);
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

void geometry_glue_inverse_scale(void)
{
    Scaled *o = GUEST(Scaled, g_ecx);
    inverse_scale(o, GUEST(const Mat34F, guest_arg(0)), GUEST(uint32_t, g_esp + 4u));
    g_eax = g_edx = o->field_0xEC;       /* residue */
    guest_return(4);
}

int leaves_writes_ecx_e0_16(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0xE0u, 16); }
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
    b->value = (float)x87_mul(s, b->value);
    for (int col = 0; col < 3; col++)
        for (int row = 0; row < 3; row++)
            b->m[row][col] = (float)x87_mul(s, b->m[row][col]);
}

void geometry_glue_scale_block_c8680(void)
{
    uint32_t b = guest_arg(1);
    scale_block_c8680(GUEST(ScaleBlock, b), *GUEST(float, g_esp + 4u));
    g_eax = b;
    guest_return(0);
}

int geometry_writes_scale_block_c8680(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(1) + 4u, 4);
    return add_write_range(out, max, n, guest_arg(1) + 0x20u, 0x2C);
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
    float d = (float)x87_sub(hi, lo);
    uint16_t cc;
    *b_slot = d;
    r = x87_round(x87_round((double)*GUEST(float, ANGLE_PERIOD_VA) - hi) + lo);
    guest_push_st0(r);
    cc = x87_compare((double)d, r);
    *status = x87_status_word();
    guest_pop_st0();
    return (cc & (X87_C0 | X87_C2)) == X87_C0 ? (double)d : r;
}

void geometry_glue_angle_gap(void)
{
    uint16_t sw;
    double r = angle_gap(*GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u), GUEST(float, g_esp + 8u), &sw);
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(8);
    guest_return_st0(r);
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

void geometry_glue_scale_rows_by_x(void)
{
    uint32_t v = guest_arg(0);
    scale_rows_by_x(GUEST(Mat34F, g_ecx), GUEST(const float, v));
    g_eax = v;
    guest_return(4);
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
    double t = x87_mul(x, k->scale);
    double r = x87_round(x87_mul(t, k->c[0]) + k->c[1]);
    r = x87_round(x87_mul(r, t) + k->c[2]);
    return x87_round(x87_mul(r, t) + k->c[3]);
}

void geometry_glue_cubic_d7cb0(void)
{
    double r = cubic_d7cb0(GUEST(Cubic, g_ecx), *GUEST(float, g_esp + 4u));
    guest_return(4);
    guest_return_st0(r);
}

/* 0x0005BE40: advance a tween by one step, and set its value from the eased
 * progress.
 *     progress = step * rate + progress                  (x87, rounded each step)
 * While progress < 1 (a NaN counts as short of 1, as the x87 compare has it):
 *     value = (1 - e) * from + e * to,  e = the cubic ease at progress
 * Once progress reaches 1 the tween has ended: progress = 1 and value = from =
 * to. Returns the new progress, which the glue leaves in the step's slot. */
typedef struct {
    uint32_t ease_va;       /* +0x00 the Cubic that eases the progress (0xD7CB0's object) */
    float from;             /* +0x04 the value at progress 0; set to `to` when the tween ends */
    float value;            /* +0x08 the value the tween produces */
    float to;               /* +0x0C the value at progress 1 */
    float progress;         /* +0x10 0 to 1; the raw sum is stored here before the end test */
    float rate;             /* +0x14 progress per unit of step */
} Tween;
_Static_assert(offsetof(Tween, rate) == 0x14, "Tween layout");

static float tween_advance(Tween *t, float step)
{
    float progress = (float)x87_add(x87_mul(step, t->rate), t->progress);
    t->progress = progress;
    if (!(progress >= CONST_225C28_F)) {
        double e = cubic_d7cb0(GUEST(Cubic, t->ease_va), progress);
        double a = x87_mul(x87_sub(CONST_225C28_F, e), t->from);
        double b = x87_mul(e, t->to);
        t->value = (float)x87_add(a, b);
    } else {
        t->progress = CONST_225C28_F;
        t->value = t->to;
        t->from = t->to;
    }
    return progress;
}

/* The glue keeps two residues the lifted code leaves: the step's argument slot
 * holds the new progress, and eax holds that float's bits in its high half and
 * the status word of the compare with 1.0 in the low half. Nothing returns in
 * ST0 or eax, and the callers reload what they need. */
void geometry_glue_tween_advance(void)
{
    uint32_t bits;
    float progress = tween_advance(GUEST(Tween, g_ecx), *GUEST(float, g_esp + 4u));
    memcpy(&bits, &progress, sizeof bits);
    *GUEST(float, g_esp + 4u) = progress;
    x87_compare(progress, CONST_225C28_F);
    g_eax = (bits & 0xFFFF0000u) | x87_status_word();
    guest_return(4);
}

int geometry_writes_tween_advance(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Tween));
    return add_write_range(out, max, n, g_esp + 4u, 4);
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
        x = x87_add(x, p);
    while (!(x87_compare(x, k) & (X87_C0 | X87_C3)))
        x = x87_sub(x, p);
    guest_push_st0(x);
    x87_compare(x, k);
    *status = x87_status_word();
    guest_pop_st0();
    return x;
}

void geometry_glue_wrap_21380(void)
{
    uint16_t sw;
    double x = wrap_21380(*GUEST(float, g_esp + 4u), &sw);
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(4);
    guest_return_st0(x);
}
/* 0x000D7870: copy the 3x3 part of a 3x4 matrix (w lanes untouched). */
static void copy_rows3x3(Mat34Bits *d, const Mat34Bits *s)
{
    for (int r = 0; r < 3; r++)
        memcpy(d->m[r], s->m[r], 12);
}

void geometry_glue_copy_rows3x3(void)
{
    const Mat34Bits *s = GUEST(Mat34Bits, guest_arg(0));
    copy_rows3x3(GUEST(Mat34Bits, g_ecx), s);
    g_eax = g_ecx;
    guest_return(4);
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

void geometry_glue_quat_from_axis_angle(void)
{
    uint32_t axis = guest_arg(0);
    quat_from_axis_angle(GUEST(float, g_ecx), GUEST(const float, axis), *GUEST(float, g_esp + 8u));
    g_eax = axis;
    guest_return(8);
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

void geometry_glue_cubic_segment_setup(void)
{
    float p[4];
    memcpy(p, GUEST(float, g_esp + 4u), sizeof p);
    cubic_segment_setup(GUEST(Cubic, g_ecx), p, *GUEST(float, g_esp + 20u));
    guest_return(20);
}

/* The same cubic for a point in space: a row of four coefficients per axis (0x000D7CD0 sets one up from four
 * points and a duration, 0x000D7E20 looks a time up in it). */
typedef struct {
    float axis[3][4];            /* +0x00 */
    float scale;                 /* +0x30  1 / duration */
    float duration;              /* +0x34 */
} Cubic3;
_Static_assert(offsetof(Cubic3, scale) == 0x30, "Cubic3 layout");
#define CUBIC_TWO_VA 0x00226194u

/* the sums of cubic_segment_setup, axis by axis */
static void cubic3_segment_setup(Cubic3 *c, const float *p0, const float *p1, const float *p2, const float *p3,
                                 float duration)
{
    const float k = *GUEST(const float, CUBIC_K_VA), k2 = *GUEST(const float, CUBIC_K2_VA);
    c->duration = duration;
    c->scale = CONST_225C28_F / duration;
    for (int i = 0; i < 3; i++) {
        const float start = p0[i], kp0 = start * k, kp1 = p1[i] * k, k2p1 = p1[i] * k2, kp2 = p2[i] * k;
        const float cubed = ((kp1 - start) - kp2) + p3[i];
        c->axis[i][0] = cubed;
        c->axis[i][1] = (kp0 - k2p1) + kp2;
        c->axis[i][2] = kp1 - kp0;
        c->axis[i][3] = start;
    }
}

/* thiscall (p0, p1, p2, p3, duration); ret 0x14; the one caller reads no result */
void geometry_glue_cubic3_segment_setup(void)
{
    cubic3_segment_setup(GUEST(Cubic3, g_ecx), GUEST(const float, guest_arg(0)), GUEST(const float, guest_arg(1)),
                         GUEST(const float, guest_arg(2)), GUEST(const float, guest_arg(3)),
                         *GUEST(const float, g_esp + 20u));
    guest_return(20);
}

int geometry_writes_cubic3(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Cubic3)); }

/* With t = time * scale, per axis, single precision:
 *     point   = ((c0 t + c1) t + c2) t + c3
 *     tangent = ((c0 t) 3 + c1 2) t + c2      (only when there is room for it) */
static void cubic3_at(const Cubic3 *c, float *point, float time, float *tangent)
{
    const float three = *GUEST(const float, CUBIC_K_VA), two = *GUEST(const float, CUBIC_TWO_VA);
    const float t = c->scale * time;
    float at[3];
    for (int i = 0; tangent && i < 3; i++)
        tangent[i] = (c->axis[i][0] * t * three + c->axis[i][1] * two) * t + c->axis[i][2];
    for (int i = 0; i < 3; i++)
        at[i] = ((c->axis[i][0] * t + c->axis[i][1]) * t + c->axis[i][2]) * t + c->axis[i][3];
    memcpy(point, at, sizeof at);
}

/* thiscall (point, time, tangent or 0); ret 0xC; the point's address */
void geometry_glue_cubic3_at(void)
{
    const uint32_t point = guest_arg(0), tangent = guest_arg(2);
    cubic3_at(GUEST(const Cubic3, g_ecx), GUEST(float, point), *GUEST(const float, g_esp + 8u),
              tangent ? GUEST(float, tangent) : NULL);
    g_eax = point;
    guest_return(12);
}

int geometry_writes_cubic3_at(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(0), 3u * (uint32_t)sizeof(float));
    return guest_arg(2) ? add_write_range(out, max, n, guest_arg(2), 3u * (uint32_t)sizeof(float)) : n;
}

/* 0x000D8C60: a smooth path along a row of points (a uniform cubic B-spline): the coefficients of every piece,
 * from the four points it lies between. Per axis, sixth = the constant at 0x002337E8, single precision:
 *     c0 = (((3 p1 - p0) - 3 p2) + p3) sixth      c1 = ((3 p2 - 6 p1) + 3 p0) sixth
 *     c2 = (3 p2 - 3 p0) sixth                    c3 = ((4 p1 + p2) + p0) sixth */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t pieces;             /* +0x0C  SplinePiece[] */
    int32_t  piece_count;        /* +0x10 */
} SplinePath;
typedef struct { float axis[3][4]; } SplinePiece;
typedef struct { float axis[3]; } SplinePoint;
_Static_assert(offsetof(SplinePath, piece_count) == 0x10, "SplinePath layout");
#define SPLINE_SIXTH_VA 0x002337E8u
#define SPLINE_FOUR_VA  0x00228850u

static void spline_piece_axis(float c[4], float p0, float p1, float p2, float p3)
{
    const float three = *GUEST(const float, CUBIC_K_VA), six = *GUEST(const float, CUBIC_K2_VA);
    const float sixth = *GUEST(const float, SPLINE_SIXTH_VA), four = *GUEST(const float, SPLINE_FOUR_VA);
    c[0] = (((p1 * three - p0) - p2 * three) + p3) * sixth;
    c[1] = ((p2 * three - p1 * six) + p0 * three) * sixth;
    c[2] = (p2 * three - p0 * three) * sixth;
    c[3] = ((p1 * four + p2) + p0) * sixth;
}

static void spline_path_setup(const SplinePath *path, const SplinePoint *point)
{
    for (int32_t i = 0; i < path->piece_count; i++, point++)
        for (int k = 0; k < 3; k++)
            spline_piece_axis(GUEST(SplinePiece, path->pieces)[i].axis[k],
                              point[0].axis[k], point[1].axis[k], point[2].axis[k], point[3].axis[k]);
}

/* thiscall (points); ret 4; the one caller reads no result */
void geometry_glue_spline_path_setup(void)
{
    spline_path_setup(GUEST(const SplinePath, g_ecx), GUEST(const SplinePoint, guest_arg(0)));
    guest_return(4);
}

/* -1 for a path without a piece: then nothing is written */
int geometry_writes_spline_path(GuestRange *out, int max)
{
    const SplinePath *path = GUEST(const SplinePath, g_ecx);
    if (path->piece_count <= 0)
        return -1;
    return add_write_range(out, max, 0, path->pieces, (uint32_t)path->piece_count * (uint32_t)sizeof(SplinePiece));
}

int leaves_writes_ecx_18b(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x18); }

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

void geometry_glue_project_linear(void)
{
    uint32_t out = guest_arg(1);
    project_linear(GUEST(LinearPair, g_ecx), *GUEST(float, g_esp + 4u), GUEST(float, out));
    g_eax = out;
    guest_return(8);
}

int geometry_writes_arg1_8(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(1), 8); }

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

void geometry_glue_mat34_to_mat44(void)
{
    const Mat34Bits *s = GUEST(Mat34Bits, g_edx);
    mat34_to_mat44(GUEST(Mat44Bits, g_ecx), s);
    g_eax = s->m[1][3];                  /* residue */
    guest_return(0);
}

int geometry_writes_ecx_40(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x40); }
/* 0x0017BEC0 (object in eax, n in edx, table in esi): record the size and,
 * for n > 1, fill a twiddle table of n floats, x87 throughout. With
 * h = n / 2, the step s = (float)(K / h) and D the gain:
 *     table[0] = cos(h s)            table[h] = table[0] * half
 *     table[i] = cos(i s) * D        table[n - i] = sin(i s) * D   (0 < i < h)
 * K, half and D are the constants at 0x00225C8C, 0x00225C3C, 0x00238F40.
 * Returns the last loop count; *step = s. */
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
    first = x87_fcos(x87_mul(hd, s));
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

void geometry_glue_twiddle_table(void)
{
    int32_t n = (int32_t)g_edx, h = n >> 1, last;
    float s;
    last = twiddle_table(GUEST(TwiddleOwner, g_eax), GUEST(float, g_esi), n, &s);
    if (n > 1) {                         /* residue: loop registers and the stack temps */
        if (h > 1)
            g_edx = g_esi + 4u * (uint32_t)(n - h);
        g_eax = (uint32_t)last;
        GUEST_U32(g_esp - 4u) = (uint32_t)last;
        *GUEST(float, g_esp - 8u) = s;
    }
    guest_return(0);
}

int geometry_writes_twiddle_table(GuestRange *out, int max)
{
    int32_t n = (int32_t)g_edx;
    int k = add_write_range(out, max, 0, g_eax + 4u, 4);
    if (n <= 1)
        return k;
    /* The table is n floats at g_esi; the snapshot pool bounds n*4 + 4 bytes. */
    if ((uint32_t)n > (READABLE_SNAP_BYTES - 4u) / 4u)
        return -1;
    return add_write_range(out, max, k, g_esi, (uint32_t)n * 4u);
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

void geometry_glue_clamp_17ea0(void)
{
    uint16_t sw;
    double m = clamp_17ea0(*GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u),
                           *GUEST(float, g_esp + 12u), &sw);
    g_eax = (g_eax & 0xFFFF0000u) | sw;  /* residue */
    guest_return(12);
    guest_return_st0(m);
}

/* 0x00113EC0: the larger of another object's value a and this one's b by
 * an x87 compare (b when equal or unordered). */
typedef struct { uint32_t unknown_0x00; float value; } Float04;                    /* +0x04 */
typedef struct { uint32_t unknown_0x00[2]; float value; } Float08;                 /* +0x08 */

static double max_4_8(double a, float b, uint16_t *status)
{
    return ((x87_compare_pushed(a, b, a, status) & (X87_C0 | X87_C2)) == X87_C0) ? a : (double)b;
}

void geometry_glue_max_4_8(void)
{
    double a = GUEST(const Float04, guest_arg(0))->value;
    float b = x87_float_copy(GUEST(const Float08, g_ecx)->value);
    uint32_t other = guest_arg(0);
    uint16_t sw;
    double m;
    *GUEST(float, g_esp + 4u) = b;       /* b goes over the argument slot first */
    m = max_4_8(a, b, &sw);
    g_eax = (other & 0xFFFF0000u) | sw;  /* residue: the argument was in eax */
    guest_return(4);
    guest_return_st0(m);
}

/* 0x000D6B40: set a placed 3x4 matrix from a point and a scale: identity rotation,
 * the point as the translation column, the point's fourth float as all three of the
 * extra scale floats after the matrix. Returns the point's x (bits). */
typedef struct {
    Mat34Bits rot;               /* +0x00: rows of four, column 3 is the translation */
    uint32_t  scale[3];          /* +0x30 */
} PlacedMatrix;
typedef struct { uint32_t pos[3]; uint32_t scale; } PointScale;

static uint32_t placed_matrix_set(PlacedMatrix *pm, const PointScale *src)
{
    uint32_t s = src->scale;
    for (int i = 0; i < 3; i++)
        pm->scale[i] = s;
    mat34_set_rotation_identity(&pm->rot);
    for (int r = 0; r < 3; r++)
        pm->rot.m[r][3] = src->pos[r];
    return src->pos[0];
}

void geometry_glue_placed_matrix_set(void)
{
    g_eax = placed_matrix_set(GUEST(PlacedMatrix, g_ecx), GUEST(const PointScale, guest_arg(0)));
    guest_return(4);
}

int geometry_writes_placed_matrix(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(PlacedMatrix)); }

/* 0x000E7BD0: work out a body's bounding sphere from its bones' spheres and place the
 * matrix that draws it. The sphere starts as the default (the centre at 0x00278BEC, the
 * radius at 0x002348EC), becomes the first bone's, and grows to hold each further one
 * (0x000D7330); a negative bone number ends the list early. Returns what the matrix
 * step does. The caller's argument is not used. */
#define DEFAULT_SPHERE_CENTER_VA 0x00278BECu
#define DEFAULT_SPHERE_RADIUS_VA 0x002348ECu   /* 0.1f */
#define SPHERE_GROW_VA           0x000D7330u
#define PLACED_MATRIX_SET_VA     0x000D6B40u

typedef struct { float center[3]; float radius; } BoundSphere;
typedef struct {
    BoundSphere sphere;          /* +0x00 */
    int16_t     bone;            /* +0x10  negative: the end of the list */
    uint8_t     unknown_0x12[6];
} BoneSphere;
_Static_assert(sizeof(BoneSphere) == 0x18, "BoneSphere size");

typedef struct {
    uint8_t      unknown_0x00[0x44];
    BoundSphere  bound;          /* +0x44 */
    PlacedMatrix matrix;         /* +0x54 */
    uint32_t     bones;          /* +0x90  BoneSphere[] */
    uint8_t      unknown_0x94[0x0B];
    uint8_t      bone_count;     /* +0x9F */
} BoundedBody;
_Static_assert(offsetof(BoundedBody, matrix) == 0x54, "BoundedBody layout");
_Static_assert(offsetof(BoundedBody, bones) == 0x90, "BoundedBody layout");
_Static_assert(offsetof(BoundedBody, bone_count) == 0x9F, "BoundedBody layout");

static uint32_t bounded_body_update(uint32_t body_va)
{
    BoundedBody *body = GUEST(BoundedBody, body_va);
    const uint32_t bound_va = body_va + (uint32_t)offsetof(BoundedBody, bound);
    const float *center = GUEST(const float, DEFAULT_SPHERE_CENTER_VA);
    const uint32_t count = body->bone_count;

    for (int i = 0; i < 3; i++)
        body->bound.center[i] = center[i];
    body->bound.radius = *GUEST(const float, DEFAULT_SPHERE_RADIUS_VA);

    for (uint32_t i = 0; i < count; i++) {
        const BoneSphere *bone = &GUEST(const BoneSphere, body->bones)[i];
        if (bone->bone < 0)
            break;
        if (i == 0) {
            body->bound = bone->sphere;
        } else {
            const uint32_t bone_va = body->bones + i * (uint32_t)sizeof(BoneSphere);
            guest_thiscall(SPHERE_GROW_VA, bound_va, 1, &bone_va);
        }
    }
    return guest_thiscall(PLACED_MATRIX_SET_VA, body_va + (uint32_t)offsetof(BoundedBody, matrix), 1, &bound_va);
}

/* thiscall, one argument that is not read; ret 4 */
void geometry_glue_bounded_body_update(void)
{
    g_eax = bounded_body_update(g_ecx);
    guest_return(4);
}

int geometry_writes_bounded_body_update(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(BoundedBody, bound),
                           (uint32_t)(sizeof(BoundSphere) + sizeof(PlacedMatrix)));
}

/* 0x0005BDE0: store a new value into a smoothed value. When asked to track change
 * and the new value differs from the old by more than the threshold at 0x0022A628
 * (x87: the difference rounded to a float, then its magnitude; a NaN counts as
 * no change), the old second field becomes the first and the age restarts at 0.
 * The value is stored in every case. */
#define CHANGE_EPSILON_VA 0x0022A628u

typedef struct {
    uint32_t unknown_0x00;
    uint32_t earlier;       /* +0x04 */
    uint32_t latest;        /* +0x08 */
    float    value;         /* +0x0C */
    uint32_t age;           /* +0x10 */
} SmoothedValue;
_Static_assert(offsetof(SmoothedValue, value) == 0x0C, "SmoothedValue layout");
_Static_assert(offsetof(SmoothedValue, age) == 0x10, "SmoothedValue layout");

typedef enum { VALUE_STORED, VALUE_STORED_SMALL_CHANGE, VALUE_STORED_BIG_CHANGE } ValueStore;

static ValueStore smoothed_value_set(SmoothedValue *s, float new_value, bool track_change)
{
    ValueStore result = VALUE_STORED;
    if (track_change) {
        float diff = (float)x87_sub(s->value, new_value);
        if (x87_compare(fabsf(diff), *GUEST(const float, CHANGE_EPSILON_VA)) & (X87_C0 | X87_C3)) {
            result = VALUE_STORED_SMALL_CHANGE;
        } else {
            s->earlier = s->latest;
            s->age = 0;
            result = VALUE_STORED_BIG_CHANGE;
        }
    }
    s->value = new_value;
    return result;
}

void geometry_glue_smoothed_value_set(void)
{
    SmoothedValue *s = GUEST(SmoothedValue, g_ecx);
    uint32_t value_bits = guest_arg(0);
    switch (smoothed_value_set(s, *GUEST(float, g_esp + 4u), (uint8_t)guest_arg(1) != 0)) {
    case VALUE_STORED:              g_eax &= ~0xFFu; break;          /* only al was loaded (0) */
    case VALUE_STORED_SMALL_CHANGE: g_eax = value_bits; break;       /* the last load */
    case VALUE_STORED_BIG_CHANGE:   g_eax = s->latest; break;
    }
    guest_return(8);
}

int geometry_writes_smoothed_value_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SmoothedValue, earlier),
                           (uint32_t)(sizeof(SmoothedValue) - offsetof(SmoothedValue, earlier)));
}

/* 0x000D7430: set up an oriented box from an orientation, a centre and a size. The
 * rotation (the matrix of the orientation, 0x000D7990, not readable yet) fills the
 * first three floats of each of three rows; the centre's components are copied into
 * each row's fourth word, and the half extents are the size times 0.5 (SSE single). */
#define ROTATION_FROM_QUAT_VA 0x000D7990u

typedef struct {
    float    rotation[3];
    uint32_t centre;            /* one component of the centre, as bits */
} OrientedBoxRow;
typedef struct {
    OrientedBoxRow row[3];      /* +0x00 */
    float    half_extent[3];    /* +0x30 */
} OrientedBox;
_Static_assert(offsetof(OrientedBox, half_extent) == 0x30, "OrientedBox layout");

static void oriented_box_set(OrientedBox *box, uint32_t box_va, uint32_t orientation_va,
                             const uint32_t centre[3], const float size[3])
{
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);
    guest_call(ROTATION_FROM_QUAT_VA, box_va, orientation_va, 0, NULL);
    for (int i = 0; i < 3; i++)
        box->half_extent[i] = size[i] * half;
    for (int i = 0; i < 3; i++)
        box->row[i].centre = centre[i];
}

/* thiscall, arguments (orientation, centre, size); eax ends as this */
void geometry_glue_oriented_box_set(void)
{
    uint32_t box = g_ecx;
    oriented_box_set(GUEST(OrientedBox, box), box, guest_arg(0), GUEST(const uint32_t, guest_arg(1)),
                     GUEST(const float, guest_arg(2)));
    g_eax = box;
    guest_return(12);
}

int geometry_writes_oriented_box_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(OrientedBox));
}

/* 0x000D6DA0: an oriented box carried through a matrix that turns, scales and moves it: with
 * s = the length of the matrix's first row (its scale, taken to be the same on every axis),
 *   axes'  = axes x matrix / s,    centre' = centre x matrix,    half extents' = half extents x s
 * Each sum of three products is added up in the original's order, which is not the same for all
 * of them. */
#define VEC3_LENGTH_OP_VA  0x000D4E40u        /* registers: v; its length on the x87 */
#define VEC3_SCALE_OP_VA   0x000D4A10u        /* registers: out, v; (factor) */

typedef struct { float m[4][4]; } BoxMatrix;

/* which product comes first, second and last: [axis][column]; the last row is the centre's */
static const uint8_t k_box_sum_order[4][3][3] = {
    { { 2, 0, 1 }, { 2, 1, 0 }, { 1, 0, 2 } },
    { { 2, 1, 0 }, { 0, 2, 1 }, { 0, 2, 1 } },
    { { 2, 1, 0 }, { 0, 2, 1 }, { 0, 2, 1 } },
    { { 2, 1, 0 }, { 0, 2, 1 }, { 0, 2, 1 } },
};

static float box_sum(const float v[3], const BoxMatrix *by, int column, const uint8_t order[3])
{
    return (v[order[0]] * by->m[order[0]][column] + v[order[1]] * by->m[order[1]][column])
           + v[order[2]] * by->m[order[2]][column];
}

/* The centre's components are written as they are worked out (kept: with the box itself as the
 * output the second and third are worked out from the new ones). */
static void oriented_box_move_centre(OrientedBox *out, const OrientedBox *box, const BoxMatrix *by)
{
    for (int c = 0; c < 3; c++) {
        float centre[3], moved;
        for (int i = 0; i < 3; i++)
            memcpy(&centre[i], &box->row[i].centre, sizeof centre[i]);
        moved = box_sum(centre, by, c, k_box_sum_order[3][c]) + by->m[3][c];
        memcpy(&out->row[c].centre, &moved, sizeof moved);
    }
}

static void oriented_box_transform(uint32_t out_va, uint32_t box_va, uint32_t matrix_va, float *scale, uint32_t row_va)
{
    const uint32_t extent = (uint32_t)offsetof(OrientedBox, half_extent);
    const OrientedBox *box = GUEST(const OrientedBox, box_va);
    const BoxMatrix *by = GUEST(const BoxMatrix, matrix_va);
    OrientedBox *out = GUEST(OrientedBox, out_va);
    uint32_t scale_bits;
    float inverse;

    memcpy(GUEST(float, row_va), by->m[0], 3 * sizeof(float));
    guest_thiscall(VEC3_LENGTH_OP_VA, row_va, 0, NULL);
    *scale = (float)guest_pop_st0();         /* the original keeps it in its own argument */
    inverse = *GUEST(const float, GAME_FLOAT_1_VA) / *scale;
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 3; c++)
            out->row[r].rotation[c] = box_sum(box->row[r].rotation, by, c, k_box_sum_order[r][c]) * inverse;
    memcpy(&scale_bits, scale, sizeof scale_bits);
    oriented_box_move_centre(out, box, by);
    guest_call(VEC3_SCALE_OP_VA, out_va + extent, box_va + extent, 1, &scale_bits);
}

/* registers: out, box; one stack argument, the matrix. The copied row is the original's local,
 * three saved registers above its stack. */
void geometry_glue_oriented_box_transform(void)
{
    const uint32_t entry = g_esp, row = entry - 12u, matrix = guest_arg(0);
    g_esp = row - 12u;
    oriented_box_transform(g_ecx, g_edx, matrix, GUEST(float, entry + 4u), row);
    g_esp = entry;
    guest_return(4);
}

/* 0x0011CDD0: place every item of a list at a point: the holder keeps the point
 * (a float4: position and scale) at +0x0C, and walks its list (head +0x1C, the
 * walk's cursor kept at +0x20 as the original does, re-read after each item, so an
 * item's call may move it). Each node is {item, next}; an item's target (+0x14) is
 * given the point at +0x44 and then has its placed matrix at +0x54 set from it
 * (0x0011EFB0, not readable yet, which goes on to placed_matrix_set). Items that
 * are 0 are skipped. Ends with the cursor 0. */
#define ITEM_PLACE_VA 0x0011EFB0u

typedef struct { uint32_t item_va; uint32_t next_va; } ListNode;
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t point[4];           /* +0x0C  float4 as bits */
    uint32_t list_head_va;       /* +0x1C */
    uint32_t cursor_va;          /* +0x20 */
} PlacementHolder;
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t target_va; } PlaceableItem;
typedef struct { uint8_t unknown_0x00[0x44]; uint32_t point[4]; PlacedMatrix matrix; } PlaceableTarget;
_Static_assert(offsetof(PlacementHolder, list_head_va) == 0x1C, "PlacementHolder layout");
_Static_assert(offsetof(PlaceableItem, target_va) == 0x14, "PlaceableItem layout");
_Static_assert(offsetof(PlaceableTarget, matrix) == 0x54, "PlaceableTarget layout");

static void place_list_items(PlacementHolder *h, const uint32_t point[4], uint32_t point_va)
{
    uint32_t node_va;
    memcpy(h->point, point, sizeof h->point);
    node_va = h->list_head_va;
    h->cursor_va = node_va;
    while (node_va) {
        uint32_t item_va = GUEST(const ListNode, node_va)->item_va;
        if (item_va)
            guest_thiscall(ITEM_PLACE_VA, item_va, 1, &point_va);
        node_va = GUEST(const ListNode, h->cursor_va)->next_va;
        h->cursor_va = node_va;
    }
}

void geometry_glue_place_list_items(void)
{
    uint32_t point_va = guest_arg(0);
    place_list_items(GUEST(PlacementHolder, g_ecx), GUEST(const uint32_t, point_va), point_va);
    g_eax = 0;                           /* the last node's next pointer */
    guest_return(4);
}

/* the holder's point and cursor, and each item's target from its point on */
int geometry_writes_place_list_items(GuestRange *out, int max)
{
    const PlacementHolder *h = GUEST(const PlacementHolder, g_ecx);
    uint32_t node_va = h->list_head_va;
    int n = add_write_range(out, max, 0, g_ecx + offsetof(PlacementHolder, point),
                            sizeof(PlacementHolder) - offsetof(PlacementHolder, point));
    for (int steps = 0; node_va && n >= 0 && steps < READABLE_MAX_RANGES; steps++) {
        uint32_t item_va = GUEST(const ListNode, node_va)->item_va;
        if (item_va)
            n = add_write_range(out, max, n,
                                GUEST(const PlaceableItem, item_va)->target_va + offsetof(PlaceableTarget, point),
                                sizeof(PlaceableTarget) - offsetof(PlaceableTarget, point));
        node_va = GUEST(const ListNode, node_va)->next_va;
    }
    return node_va ? -1 : n;
}

/* 0x0011EFB0: place an item at a point (position and scale): its target keeps the point and
 * has its placed matrix set from it. Returns the point's x (bits). */
static uint32_t item_place(const PlaceableItem *item, const uint32_t point[4])
{
    PlaceableTarget *target = GUEST(PlaceableTarget, item->target_va);
    for (int i = 0; i < 4; i++)
        target->point[i] = point[i];
    return placed_matrix_set(&target->matrix, (const PointScale *)point);
}

/* thiscall, (pointer to the point); ret 4 (placed_matrix_set's, reached by a tail jump with
 * the same argument); eax = the point's x */
void geometry_glue_item_place(void)
{
    g_eax = item_place(GUEST(const PlaceableItem, g_ecx), GUEST(const uint32_t, guest_arg(0)));
    guest_return(4);
}

int geometry_writes_item_place(GuestRange *out, int max)
{
    return add_write_range(out, max, 0,
                           GUEST(const PlaceableItem, g_ecx)->target_va + (uint32_t)offsetof(PlaceableTarget, point),
                           sizeof(PlaceableTarget) - offsetof(PlaceableTarget, point));
}

/* 0x000E79F0: start a placeable target: store its byte setting (what it selects is not known)
 * and place it at the origin with scale 2.0 (0x00226194). Returns the point's x (bits), 0. */
#define START_SCALE_VA 0x00226194u   /* 2.0f */

typedef struct {
    PlaceableTarget target;
    uint8_t unknown_0x90[0x0F];
    uint8_t setting;             /* +0x9F */
} PlaceableStart;
_Static_assert(offsetof(PlaceableStart, setting) == 0x9F, "PlaceableStart layout");

static uint32_t placeable_start(PlaceableStart *o, uint8_t setting)
{
    uint32_t *point = o->target.point;
    o->setting = setting;
    point[0] = 0;
    point[1] = 0;
    point[2] = 0;
    point[3] = GUEST_U32(START_SCALE_VA);
    return placed_matrix_set(&o->target.matrix, (const PointScale *)point);
}

/* thiscall, (the setting, a byte); ret 4; eax = 0. The original reuses the argument's slot for
 * the point's address, the argument of its tail jump to placed_matrix_set. */
void geometry_glue_placeable_start(void)
{
    uint32_t self = g_ecx;
    uint8_t setting = (uint8_t)guest_arg(0);
    g_eax = placeable_start(GUEST(PlaceableStart, self), setting);
    GUEST_U32(g_esp + 4u) = self + (uint32_t)offsetof(PlaceableTarget, point);
    guest_return(4);
}

int geometry_writes_placeable_start(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlaceableTarget, point),
                            sizeof(PlaceableTarget) - offsetof(PlaceableTarget, point));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(PlaceableStart, setting), sizeof(uint8_t));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* 0x000B7950: construct a bounds object (vtable 0x00230EE0): two 16-byte vectors
 * copied from the first two arguments, and the third argument stored at +0x0C and
 * over the fourth lane of both vectors (the copy comes first, so it wins). Returns
 * the object. */
#define BOUNDS_VTABLE_VA 0x00230EE0u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint8_t  unknown_0x04[2];
    uint16_t field_0x06;         /* set to 1 */
    uint32_t field_0x08;         /* cleared */
    uint32_t extra;              /* +0x0C  the third argument */
    Vec4Bits first;              /* +0x10  lane 3 = the third argument */
    Vec4Bits second;             /* +0x20  lane 3 = the third argument */
} BoundsObject;
_Static_assert(offsetof(BoundsObject, extra) == 0x0C, "BoundsObject layout");
_Static_assert(offsetof(BoundsObject, first) == 0x10, "BoundsObject layout");
_Static_assert(offsetof(BoundsObject, second) == 0x20, "BoundsObject layout");
_Static_assert(sizeof(BoundsObject) == 0x30, "BoundsObject size");

static void bounds_object_init(BoundsObject *o, const Vec4Bits *first, const Vec4Bits *second, uint32_t extra)
{
    o->extra = extra;
    o->field_0x06 = 1;
    o->field_0x08 = 0;
    o->vtable = BOUNDS_VTABLE_VA;
    o->first = *first;
    o->second = *second;
    o->first.v[3] = extra;
    o->second.v[3] = extra;
}

/* thiscall, (&first, &second, extra); eax = this */
void geometry_glue_bounds_object_init(void)
{
    bounds_object_init(GUEST(BoundsObject, g_ecx), GUEST(const Vec4Bits, guest_arg(0)),
                       GUEST(const Vec4Bits, guest_arg(1)), guest_arg(2));
    g_eax = g_ecx;
    guest_return(12);
}

int geometry_writes_bounds_object_init(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(BoundsObject));
}

/* 0x000D6BC0: the eight corners of an oriented box (the box oriented_box_set builds, seen
 * here with its matrix as floats). The object is a 3x4 matrix (rotation
 * and the centre in the fourth column) followed by the half extents (+0x30): corner i is
 *     out[i] = M^T (sx hx, sy hy, sz hz) + centre
 * with the signs in the order below (a negated extent is 0 - h, so a zero stays +0). The
 * centre is read once at the start, the extents again for every corner (kept). */
#define BOX_CORNERS 8

typedef struct {
    Mat34F matrix;               /* +0x00  rotation; column 3 is the centre */
    float  half_extent[3];       /* +0x30 */
} BoxWithMatrix;
_Static_assert(offsetof(BoxWithMatrix, half_extent) == 0x30, "BoxWithMatrix layout");

typedef struct { float v[3]; } BoxCorner;

static void oriented_box_corners(const BoxWithMatrix *box, BoxCorner *out)
{
    static const int8_t signs[BOX_CORNERS][3] = {
        {  1,  1,  1 }, {  1,  1, -1 }, { -1,  1, -1 }, { -1,  1,  1 },
        {  1, -1,  1 }, {  1, -1, -1 }, { -1, -1, -1 }, { -1, -1,  1 },
    };
    const float centre[3] = { box->matrix.m[0][3], box->matrix.m[1][3], box->matrix.m[2][3] };

    for (int i = 0; i < BOX_CORNERS; i++) {
        float extent[3];
        for (int k = 0; k < 3; k++)
            extent[k] = signs[i][k] > 0 ? box->half_extent[k] : 0.0f - box->half_extent[k];
        mat3_transpose_mul(out[i].v, &box->matrix, extent);
    }
    for (int i = 0; i < BOX_CORNERS; i++) {          /* vec3_add_to(corner, centre) */
        out[i].v[0] = out[i].v[0] + centre[0];
        out[i].v[1] = centre[1] + out[i].v[1];
        out[i].v[2] = centre[2] + out[i].v[2];
    }
}

/* thiscall, one argument (the 8 corners, 3 floats each); the result register is the box */
void geometry_glue_oriented_box_corners(void)
{
    uint32_t self = g_ecx;
    oriented_box_corners(GUEST(const BoxWithMatrix, self), GUEST(BoxCorner, guest_arg(0)));
    g_eax = self;
    guest_return(4);
}

int geometry_writes_oriented_box_corners(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), BOX_CORNERS * sizeof(BoxCorner));
}

/* 0x000F8040: pick the spheres of a source list that touch a region and keep the first three
 * in `found`. Each source record is a sphere (centre, radius) and 8 more bytes; a record is
 * kept when it is within reach of the query sphere --
 *   reach = query.radius + record.radius (as a float, written to the caller's second
 *           argument slot every time (kept))
 *   |record.centre - query.centre|^2 < reach * reach      (x87, single precision)
 * and its centre passes the region test (0x000D7040, on the region the caller passes).
 * A kept record goes to the next free slot of `found`; once three are held each new one
 * replaces the third. */
#define SPHERE_REGION_TEST_VA 0x000D7040u    /* ecx = sphere, edx = region: al */
#define VEC3_SUB_OP_VA        0x000D4820u    /* ecx = out, edx = a, (b): out = a - b */
#define VEC3_LENGTH_SQ_OP_VA  0x000D4EA0u    /* ecx = vector: |v|^2 in ST0 */
#define SPHERE_SOURCE_MAX 64

typedef struct {
    float    centre[3];          /* +0x00 */
    float    radius;             /* +0x0C */
    uint32_t unknown_0x10, unknown_0x14;
} SphereRecord;
typedef struct {
    SphereRecord records[SPHERE_SOURCE_MAX];
    int32_t      count;          /* +0x600 */
} SphereSource;
typedef struct {
    SphereRecord records[3];
    int32_t      count;          /* +0x48 */
} SphereFound;
_Static_assert(sizeof(SphereRecord) == 0x18, "SphereRecord layout");
_Static_assert(offsetof(SphereSource, count) == 0x600, "SphereSource layout");
_Static_assert(offsetof(SphereFound, count) == 0x48, "SphereFound layout");

static void spheres_touching_region(uint32_t query_va, uint32_t region_va, uint32_t source_va,
                                    SphereFound *found, uint32_t reach_slot_va, uint32_t offset_va)
{
    const SphereSource *source = GUEST(const SphereSource, source_va);
    const float query_radius = GUEST(const SphereRecord, query_va)->radius;
    uint32_t *reach_slot = GUEST(uint32_t, reach_slot_va);

    for (int32_t i = 0; i < source->count; i++) {
        uint32_t record_va = source_va + (uint32_t)i * (uint32_t)sizeof(SphereRecord);
        const SphereRecord *record = &source->records[i];
        float reach = (float)x87_add(query_radius, record->radius);
        double distance_sq, reach_sq;
        uint32_t arg = query_va;

        memcpy(reach_slot, &reach, sizeof reach);
        guest_call(VEC3_SUB_OP_VA, offset_va, record_va, 1, &arg);           /* record.centre - query.centre */
        guest_call(VEC3_LENGTH_SQ_OP_VA, offset_va, record_va, 0, NULL);
        distance_sq = guest_pop_st0();
        memcpy(&reach, reach_slot, sizeof reach);
        reach_sq = x87_mul(reach, reach);
        if (!(reach_sq > distance_sq))
            continue;
        if ((guest_call(SPHERE_REGION_TEST_VA, record_va, region_va, 0, NULL) & 0xFFu) == 0)
            continue;
        if (found->count < 3)                    /* signed compare: the slot after the last held... */
            found->records[found->count++] = *record;
        else
            found->records[found->count - 1] = *record;     /* ...else the last one (the third, at 3) */
    }
}

/* custom convention: ecx = the query sphere, edx = the region, stack (source list, found);
 * ret 8. The original's result register is residue (callers ignore it): left alone.
 * The offset vector is a local of the original's frame, and its frame sits 0x24 below the
 * entry stack pointer when it calls out. */
void geometry_glue_spheres_touching_region(void)
{
    uint32_t entry = g_esp, query = g_ecx, region = g_edx;
    uint32_t source = guest_arg(0), found = guest_arg(1);

    g_esp = entry - 0x24u;
    spheres_touching_region(query, region, source, GUEST(SphereFound, found), entry + 8u, entry - 0xCu);
    g_esp = entry;
    guest_return(8);
}

int geometry_writes_spheres_touching_region(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_esp + 8u, sizeof(uint32_t));
    return add_write_range(out, max, n, guest_arg(1), sizeof(SphereFound));
}

/* 0x00108430: describe solid number `index` of a model for the physics: the model has three lists of them,
 * numbered through: balls, boxes and capsules. What is filled in depends on the kind:
 *   ball:     place, no turn (0, 0, 0, 1), radius
 *   box:      place = the matrix's last column + (its z axis) x height 0.5, the matrix's turn, the three sides
 *   capsule:  place = its start + direction x length 0.5, the turn from the z axis to it, radius, length */
#define SOLID_MATRIX_TO_QUAT_VA   0x000D6B80u    /* registers: matrix; (quaternion out) */
#define SOLID_QUAT_TO_MATRIX_VA   0x000D58C0u    /* registers: matrix out, quaternion */
#define SOLID_TURN_DIRECTION_VA   0x000D6830u    /* registers: out, v; (matrix) */
#define SOLID_ADD_SCALED_VA       0x000D4B10u    /* registers: v, a; (s): v += a s */
#define SOLID_AIM_QUAT_VA         0x000D7150u    /* registers: capsule axis; (quaternion out); not readable yet */
enum { SOLID_BALL = 0, SOLID_BOX = 1, SOLID_CAPSULE = 2 };

typedef struct { uint32_t name; uint16_t word_0x04; int16_t bone; } SolidHead;
typedef struct { SolidHead head; float centre[3]; float radius; } SolidBall;
typedef struct { SolidHead head; float matrix[3][4]; float side[3]; } SolidBox;                   /* +0x38 */
typedef struct { SolidHead head; float start[3], direction[3]; float length, radius; } SolidCapsule;
_Static_assert(sizeof(SolidBall) == 0x18, "SolidBall size");
_Static_assert(offsetof(SolidBox, side) == 0x38, "SolidBox layout");
_Static_assert(sizeof(SolidBox) == 0x44, "SolidBox size");
_Static_assert(offsetof(SolidCapsule, direction) == 0x14, "SolidCapsule layout");
_Static_assert(sizeof(SolidCapsule) == 0x28, "SolidCapsule size");
typedef struct { uint32_t items; int32_t count; } SolidList;

typedef struct {
    uint32_t name;               /* +0x00 */
    int32_t  bone;               /* +0x04 */
    uint16_t word_0x08;
    uint16_t unknown_0x0A;       /* +0x0A  left as it was */
    uint32_t kind;               /* +0x0C */
    float    place[3];           /* +0x10 */
    float    turn[4];            /* +0x1C */
    float    size[3];            /* +0x2C  as many as the kind has */
} SolidPlacement;
_Static_assert(offsetof(SolidPlacement, turn) == 0x1C, "SolidPlacement layout");
_Static_assert(sizeof(SolidPlacement) == 0x38, "SolidPlacement size");

/* The original's locals, in a frame aligned to 16. */
typedef struct { uint8_t unknown_0x00[0x18]; float up[3], axis[3]; float matrix[4][4]; } SolidFrame;
_Static_assert(offsetof(SolidFrame, axis) == 0x24, "SolidFrame layout");
_Static_assert(offsetof(SolidFrame, matrix) == 0x30, "SolidFrame layout");

static void solid_head_copy(SolidPlacement *out, const SolidHead *head, uint32_t kind)
{
    out->name = head->name;
    out->bone = head->bone;
    out->word_0x08 = head->word_0x04;
    out->kind = kind;
}

static void solid_ball_place(SolidPlacement *out, const SolidBall *ball)
{
    solid_head_copy(out, &ball->head, SOLID_BALL);
    memcpy(out->place, ball->centre, sizeof out->place);
    out->turn[0] = out->turn[1] = out->turn[2] = 0.0f;
    out->turn[3] = 1.0f;
    out->size[0] = ball->radius;
}

static void solid_move_half(uint32_t place_va, uint32_t axis_va, float length)
{
    const float half = (float)x87_mul((double)length, (double)*GUEST(const float, GAME_FLOAT_HALF_VA));
    uint32_t bits;
    memcpy(&bits, &half, sizeof bits);
    guest_call(SOLID_ADD_SCALED_VA, place_va, axis_va, 1, &bits);
}

static void solid_box_place(uint32_t out_va, uint32_t box_va, uint32_t frame_va)
{
    SolidPlacement *out = GUEST(SolidPlacement, out_va);
    const SolidBox *box = GUEST(const SolidBox, box_va);
    SolidFrame *f = GUEST(SolidFrame, frame_va);
    const uint32_t turn_va = out_va + (uint32_t)offsetof(SolidPlacement, turn);
    const uint32_t matrix_va = frame_va + (uint32_t)offsetof(SolidFrame, matrix), axis_va = frame_va + (uint32_t)offsetof(SolidFrame, axis);

    solid_head_copy(out, &box->head, SOLID_BOX);
    guest_thiscall(SOLID_MATRIX_TO_QUAT_VA, box_va + (uint32_t)offsetof(SolidBox, matrix), 1, &turn_va);
    guest_call(SOLID_QUAT_TO_MATRIX_VA, matrix_va, turn_va, 0, NULL);
    f->up[0] = f->up[1] = 0.0f;
    f->up[2] = 1.0f;
    guest_call(SOLID_TURN_DIRECTION_VA, axis_va, frame_va + (uint32_t)offsetof(SolidFrame, up), 1, &matrix_va);
    for (int i = 0; i < 3; i++)
        out->place[i] = box->matrix[i][3];
    solid_move_half(out_va + (uint32_t)offsetof(SolidPlacement, place), axis_va, box->side[2]);
    memcpy(out->size, box->side, sizeof out->size);
}

static void solid_capsule_place(uint32_t out_va, uint32_t capsule_va)
{
    SolidPlacement *out = GUEST(SolidPlacement, out_va);
    const SolidCapsule *capsule = GUEST(const SolidCapsule, capsule_va);
    const uint32_t turn_va = out_va + (uint32_t)offsetof(SolidPlacement, turn);

    solid_head_copy(out, &capsule->head, SOLID_CAPSULE);
    memcpy(out->place, capsule->start, sizeof out->place);
    solid_move_half(out_va + (uint32_t)offsetof(SolidPlacement, place), capsule_va + (uint32_t)offsetof(SolidCapsule, direction),
                    capsule->length);
    guest_thiscall(SOLID_AIM_QUAT_VA, capsule_va + (uint32_t)offsetof(SolidCapsule, start), 1, &turn_va);
    out->size[0] = capsule->radius;
    out->size[1] = capsule->length;
}

/* An index past the last capsule is not looked for (kept). */
static void model_solid_describe(uint32_t out_va, int32_t index, const SolidList *balls, const SolidList *boxes,
                                 const SolidList *capsules, uint32_t frame_va)
{
    const int32_t box = index - balls->count;
    if (index < balls->count)
        solid_ball_place(GUEST(SolidPlacement, out_va), &GUEST(const SolidBall, balls->items)[index]);
    else if (box < boxes->count)
        solid_box_place(out_va, boxes->items + (uint32_t)box * (uint32_t)sizeof(SolidBox), frame_va);
    else
        solid_capsule_place(out_va, capsules->items + (uint32_t)(box - boxes->count) * (uint32_t)sizeof(SolidCapsule));
}

/* registers: where to, the index; stack (balls, boxes, capsules), ret 0xC; the callers read no result */
void geometry_glue_model_solid_describe(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x70u;
    const SolidList *balls = GUEST(const SolidList, guest_arg(0)), *boxes = GUEST(const SolidList, guest_arg(1));
    const SolidList *capsules = GUEST(const SolidList, guest_arg(2));
    g_esp = frame;
    model_solid_describe(g_ecx, (int32_t)g_edx, balls, boxes, capsules, frame);
    g_esp = entry;
    guest_return(12);
}

int geometry_writes_model_solid_describe(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(SolidPlacement));
}

/* 0x00108670 and 0x001087A0: the upright box around one of a model's two oriented boxes: the
 * smallest and largest x, y and z of its eight corners, returned as
 *     size = max - min,   centre = min + size * 0.5
 * The two differ only in which of the shape's boxes they take. */
#define BOX_CORNERS_VA       0x000D6BC0u    /* ecx = box, (corners): the eight corners */
#define VEC3_ADD_SCALED_OP_VA 0x000D4B10u   /* ecx = v, edx = a, (s): v += a * s */

typedef struct {
    uint8_t       unknown_0x00[8];
    BoxWithMatrix first;         /* +0x08 */
    uint8_t       unknown_0x44[0x54 - 0x44];
    BoxWithMatrix second;        /* +0x54 */
} ModelShape;
_Static_assert(offsetof(ModelShape, first) == 0x08, "ModelShape layout");
_Static_assert(offsetof(ModelShape, second) == 0x54, "ModelShape layout");
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t shape; } ModelInfo;       /* +0x14  ModelShape * */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t info; } ModelNode;        /* +0x18  ModelInfo * */
typedef struct { uint32_t node; } ModelHolder;                                 /* ModelNode * */

typedef struct { BoxCorner min, max; BoxCorner corner[BOX_CORNERS]; } CornerBoundsFrame;   /* the original's locals */

static void corner_bounds(CornerBoundsFrame *f)
{
    f->min = f->max = f->corner[0];
    for (int i = 1; i < BOX_CORNERS; i++)
        for (int k = 0; k < 3; k++) {
            const float c = f->corner[i].v[k];
            if (f->min.v[k] > c)
                f->min.v[k] = c;
            if (f->max.v[k] < c)
                f->max.v[k] = c;
        }
}

static void model_box_bounds(const ModelHolder *holder, bool second, uint32_t size_va,
                             uint32_t centre_va, uint32_t frame_va)
{
    const uint32_t info = GUEST(const ModelNode, holder->node)->info;
    const uint32_t shape = GUEST(const ModelInfo, info)->shape;
    const uint32_t box = shape + (uint32_t)(second ? offsetof(ModelShape, second) : offsetof(ModelShape, first));
    const uint32_t corners = frame_va + (uint32_t)offsetof(CornerBoundsFrame, corner);
    const float half = 0.5f;
    uint32_t half_bits;
    CornerBoundsFrame *f = GUEST(CornerBoundsFrame, frame_va);

    memcpy(&half_bits, &half, sizeof half_bits);
    guest_call(BOX_CORNERS_VA, box, info, 1, &corners);
    corner_bounds(f);
    guest_call(VEC3_SUB_OP_VA, size_va, frame_va + (uint32_t)offsetof(CornerBoundsFrame, max), 1, &frame_va);
    *GUEST(BoxCorner, centre_va) = f->min;
    guest_call(VEC3_ADD_SCALED_OP_VA, centre_va, size_va, 1, &half_bits);
}

static void model_first_box_bounds(const ModelHolder *holder, uint32_t size_va, uint32_t centre_va, uint32_t frame_va)
{
    model_box_bounds(holder, false, size_va, centre_va, frame_va);
}

static void model_second_box_bounds(const ModelHolder *holder, uint32_t size_va, uint32_t centre_va, uint32_t frame_va)
{
    model_box_bounds(holder, true, size_va, centre_va, frame_va);
}

/* thiscall, two arguments (the size, the centre: 3 floats each); ret 8; no result. The locals
 * are the 0x78 bytes below the entry stack pointer; the original calls out from 0x7C (the
 * corners) and 0x80 below it, here 0x80 for all three. */
void geometry_glue_model_second_box_bounds(void)
{
    const uint32_t entry = g_esp, size = guest_arg(0), centre = guest_arg(1);
    g_esp = entry - 0x80u;
    model_second_box_bounds(GUEST(const ModelHolder, g_ecx), size, centre, entry - (uint32_t)sizeof(CornerBoundsFrame));
    g_esp = entry;
    guest_return(8);
}

/* as above, for the first box */
void geometry_glue_model_first_box_bounds(void)
{
    const uint32_t entry = g_esp, size = guest_arg(0), centre = guest_arg(1);
    g_esp = entry - 0x80u;
    model_first_box_bounds(GUEST(const ModelHolder, g_ecx), size, centre, entry - (uint32_t)sizeof(CornerBoundsFrame));
    g_esp = entry;
    guest_return(8);
}

/* both: the size and the centre */
int geometry_writes_model_box_bounds(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(BoxCorner));
    return add_write_range(out, max, n, guest_arg(1), sizeof(BoxCorner));
}

/* 0x000D7040: does a sphere touch an oriented box (the box of oriented_box_set)? The sphere's
 * centre, relative to the box centre, is taken onto the box's three axes (row k of the
 * rotation dotted with it, summed z, then y, then x); on each axis the part of that distance
 * beyond the half extent, if any, is squared and added up, and the sphere touches when the
 * total never exceeds radius * radius (checked after every axis, so it stops at the first
 * axis that goes over). All single precision. Returns true or false (al). */
typedef struct { float centre[3]; float radius; } QuerySphere;

enum { BOX_AXES = 3 };

static float bits_as_float(uint32_t bits)
{
    float f;
    memcpy(&f, &bits, sizeof f);
    return f;
}

static bool sphere_touches_oriented_box(const QuerySphere *sphere, const OrientedBox *box)
{
    float rel[BOX_AXES], local[BOX_AXES];
    float radius_sq = sphere->radius * sphere->radius;
    float excess_sq = 0.0f;

    for (int i = 0; i < BOX_AXES; i++)
        rel[i] = sphere->centre[i] - bits_as_float(box->row[i].centre);
    for (int k = 0; k < BOX_AXES; k++)
        local[k] = (box->row[k].rotation[2] * rel[2] + box->row[k].rotation[1] * rel[1])
                   + box->row[k].rotation[0] * rel[0];
    for (int k = 0; k < BOX_AXES; k++) {
        float extent = box->half_extent[k];
        if ((0.0f - extent) > local[k])
            excess_sq = (local[k] + extent) * (local[k] + extent) + excess_sq;
        else if (local[k] > extent)
            excess_sq = (local[k] - extent) * (local[k] - extent) + excess_sq;
        if (excess_sq > radius_sq)
            return false;
    }
    return true;
}

/* custom convention: ecx = the sphere, edx = the box; ret; the result is in al (the rest of
 * eax is the original's residue, not read by the caller) */
void geometry_glue_sphere_touches_oriented_box(void)
{
    bool touches = sphere_touches_oriented_box(GUEST(const QuerySphere, g_ecx), GUEST(const OrientedBox, g_edx));
    g_eax = (g_eax & ~0xFFu) | (touches ? 1u : 0u);
    guest_return(0);
}

/* 0x000F4700: spread the two diagonals of a four-cornered shape (corners 0-2 and 1-3, x and y
 * only) about their midpoints. With h = 0.5, t = argument + 1.0 and k = the constant at
 * 0x002279D0 (single precision throughout):
 *   first diagonal   d = (corner2 - corner0) * h,  m = corner0 + d
 *     corner0 = (m.x - d.x * t - d.y * k,  m.y - d.y * t + d.x * k)
 *     corner2 = (m.x + d.x * t - d.y * k,  d.x * k + m.y + d.y * t)
 *   second diagonal  e = (corner3 - corner1) * h,  n = corner1 + e
 *     corner1 = n - e * t,   corner3 = n + e * t
 * Returns the shape (the pointer argument). */
#define SPREAD_SPIN_VA 0x002279D0u

typedef struct { float x, y, z, w; } SpreadCorner;
typedef struct { SpreadCorner corner[4]; } SpreadShape;

static void spread_diagonals(SpreadShape *shape, float t_arg)
{
    const float h = *GUEST(const float, GAME_FLOAT_HALF_VA);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float k = *GUEST(const float, SPREAD_SPIN_VA);
    const float t = t_arg + one;
    SpreadCorner *c = shape->corner;

    float dx = (c[2].x - c[0].x) * h, dy = (c[2].y - c[0].y) * h;
    float mx = c[0].x + dx, my = c[0].y + dy;
    float dx_k = dx * k, dx_t = dx * t, dy_k = dy * k;
    float dy_t = dy * t;
    float ex = (c[3].x - c[1].x) * h, ey = (c[3].y - c[1].y) * h;
    float nx = c[1].x + ex, ny = c[1].y + ey;
    float ex_t = ex * t, ey_t = ey * t;

    c[0].x = (mx - dx_t) - dy_k;
    c[0].y = (my - dy_t) + dx_k;
    c[2].x = (mx + dx_t) - dy_k;
    c[2].y = (dx_k + my) + dy_t;
    c[1].x = nx - ex_t;
    c[3].x = nx + ex_t;
    c[1].y = ny - ey_t;
    c[3].y = ny + ey_t;
}

/* stdcall, (shape, t as a float by value); ret 8; eax = the shape */
void geometry_glue_spread_diagonals(void)
{
    uint32_t shape = guest_arg(0), t_bits = guest_arg(1);
    float t;
    memcpy(&t, &t_bits, sizeof t);
    spread_diagonals(GUEST(SpreadShape, shape), t);
    g_eax = shape;
    guest_return(8);
}

int geometry_writes_spread_diagonals(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(SpreadShape));
}

/* ---- the pivot: a control with a body that is swung to match its angle ---- */

/* 0x001317E0: store the new angle and lay out the body's four-lane frame at +0x20 from it.
 * With w = (0.01 * old angle) * 0.5 (the old angle, read before the store) and a = the new
 * angle, by the kind byte:
 *     kind 1:   (-w,  a * 0.5, -w)
 *     kind 2:   (a * 0.5, -w, -w)
 *     else:     (-w, -w, a)
 * where -w is 0 - w. The fourth lane is the body's word at +0x0C, copied as it is. The
 * original first stores another layout (w with a * -0.5, or w and 0) and overwrites it at
 * once; only the last is written here. Returns the body (0 when there is no pivot body). */
#define PIVOT_SPAN_SCALE_VA  0x002594F4u   /* 0.01f (a game global) */
enum { PIVOT_KIND_1 = 1, PIVOT_KIND_2 = 2 };

typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t word_0x0C;          /* +0x0C */
    uint8_t  unknown_0x10[0x10];
    float    frame[3];           /* +0x20 */
    uint32_t frame_word;         /* +0x2C  a copy of word_0x0C */
} PivotBody;
_Static_assert(offsetof(PivotBody, frame) == 0x20 && offsetof(PivotBody, frame_word) == 0x2C, "PivotBody layout");
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t body; } PivotLink;   /* +0x0C */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t link;               /* +0x24  a PivotLink, or 0 */
    uint8_t  unknown_0x28[0x34];
    float    body_angle;         /* +0x5C  (set by 0x00131540) */
    float    angle;              /* +0x60 */
    uint8_t  kind;               /* +0x64 */
} Pivot;
_Static_assert(offsetof(Pivot, link) == 0x24 && offsetof(Pivot, body_angle) == 0x5C && offsetof(Pivot, angle) == 0x60 && offsetof(Pivot, kind) == 0x64,
               "Pivot layout");

static uint32_t pivot_set_angle(Pivot *p, float angle)
{
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);
    float w = (*GUEST(const float, PIVOT_SPAN_SCALE_VA) * p->angle) * half;
    float neg_w = 0.0f - w;
    PivotBody *body;

    p->angle = angle;
    if (!p->link)
        return 0;
    body = GUEST(PivotBody, GUEST(const PivotLink, p->link)->body);
    if (p->kind == PIVOT_KIND_1) {
        body->frame[0] = neg_w;  body->frame[1] = p->angle * half;  body->frame[2] = neg_w;
    } else if (p->kind == PIVOT_KIND_2) {
        body->frame[0] = p->angle * half;  body->frame[1] = neg_w;  body->frame[2] = neg_w;
    } else {
        body->frame[0] = neg_w;  body->frame[1] = neg_w;  body->frame[2] = p->angle;
    }
    body->frame_word = body->word_0x0C;
    return GUEST(const PivotLink, p->link)->body;
}

/* thiscall, (angle as a float by value); ret 4; eax = the body, or 0 */
void geometry_glue_pivot_set_angle(void)
{
    uint32_t bits = guest_arg(0);
    float angle;
    memcpy(&angle, &bits, sizeof angle);
    g_eax = pivot_set_angle(GUEST(Pivot, g_ecx), angle);
    guest_return(4);
}

static int pivot_ranges(GuestRange *out, int max, int n, uint32_t pivot, uint32_t body_from, uint32_t body_len)
{
    const Pivot *p = GUEST(const Pivot, pivot);
    n = add_write_range(out, max, n, pivot + (uint32_t)offsetof(Pivot, angle), sizeof(float));
    if (p->link)
        n = add_write_range(out, max, n, GUEST(const PivotLink, p->link)->body + body_from, body_len);
    return n;
}

int geometry_writes_pivot_set_angle(GuestRange *out, int max)
{
    return pivot_ranges(out, max, 0, g_ecx, (uint32_t)offsetof(PivotBody, frame), 16);
}

/* 0x0012B280: set a controller's targets: the angle at +0x70 and the pivot's body angle
 * at +0x5C (0x00131540, not readable yet: it also copies it to the body's word at +0x0C),
 * the pivot's swing (pivot_set_angle), and five more values, one each at +0x6C, +0x40,
 * +0x44, +0x60 and +0x64. (The first angle is stored before the pivot is called.) */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t pivot;              /* +0x18  a Pivot */
    uint8_t  unknown_0x1C[0x24];
    float    value_0x40;         /* +0x40 */
    float    value_0x44;         /* +0x44 */
    uint8_t  unknown_0x48[0x18];
    float    value_0x60;         /* +0x60 */
    float    value_0x64;         /* +0x64 */
    uint8_t  unknown_0x68[4];
    float    value_0x6C;         /* +0x6C */
    float    angle;              /* +0x70 */
} PivotController;
_Static_assert(offsetof(PivotController, value_0x40) == 0x40 && offsetof(PivotController, value_0x44) == 0x44,
               "PivotController layout");
_Static_assert(offsetof(PivotController, value_0x60) == 0x60 && offsetof(PivotController, value_0x64) == 0x64,
               "PivotController layout");
_Static_assert(offsetof(PivotController, value_0x6C) == 0x6C && offsetof(PivotController, angle) == 0x70,
               "PivotController layout");

#define PIVOT_SET_BODY_ANGLE_VA 0x00131540u

static uint32_t pivot_controller_set(PivotController *c, const float v[7])
{
    uint32_t ret;
    uint32_t angle_bits;
    memcpy(&angle_bits, &v[0], sizeof angle_bits);
    c->angle = v[0];
    guest_thiscall(PIVOT_SET_BODY_ANGLE_VA, c->pivot, 1, &angle_bits);
    ret = pivot_set_angle(GUEST(Pivot, c->pivot), v[1]);
    c->value_0x6C = v[2];
    c->value_0x40 = v[3];
    c->value_0x44 = v[4];
    c->value_0x60 = v[5];
    c->value_0x64 = v[6];
    return ret;
}

/* thiscall, seven floats by value; ret 0x1c; eax = what pivot_set_angle returns */
void geometry_glue_pivot_controller_set(void)
{
    float v[7];
    PivotController *c = GUEST(PivotController, g_ecx);
    for (unsigned i = 0; i < 7; i++) {
        uint32_t bits = guest_arg(i);
        memcpy(&v[i], &bits, sizeof v[i]);
    }
    g_eax = pivot_controller_set(c, v);
    guest_return(28);
}

int geometry_writes_pivot_controller_set(GuestRange *out, int max)
{
    const PivotController *c = GUEST(const PivotController, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PivotController, value_0x40),
                            (uint32_t)(offsetof(PivotController, angle) + sizeof(float) - offsetof(PivotController, value_0x40)));
    n = add_write_range(out, max, n, c->pivot + (uint32_t)offsetof(Pivot, body_angle), 2 * sizeof(float));
    if (GUEST(const Pivot, c->pivot)->link)
        n = add_write_range(out, max, n, GUEST(const PivotLink, GUEST(const Pivot, c->pivot)->link)->body
                                          + (uint32_t)offsetof(PivotBody, word_0x0C), sizeof(uint32_t));
    return pivot_ranges(out, max, n, c->pivot, (uint32_t)offsetof(PivotBody, frame), 16);
}

/* 0x0005BC90: move an angle toward a target by a step. The step times the rate is the
 * progress, clamped to 0..1 (stored; NaN counts as 0). At 1 the value is the target as
 * given. Otherwise value and target are brought into [0, 2 pi) (fmod, a negative remainder
 * gets 2 pi added), the two arcs between them are measured -- forward (up from the value
 * to the target, through 2 pi if need be) and back (the rest of the turn) -- and, going
 * back by default or forward when `shortest` is set and back is not the shorter, the new
 * value is the value moved along that arc by the progress:
 *     forward:  value + forward * progress
 *     back:     (1 - progress) * back + target     (the same point, kept as written)
 * normalised into [0, 2 pi) again. The argument slots are the original's scratch (kept):
 * the target ends holding the forward arc, the step the old value's bits and `shortest` the
 * point before the last normalisation. */
#define ANGLE_FMOD_VA 0x000D41B0u   /* stdcall (x, m): ST0 = x mod m */

typedef struct { float value; float progress; float rate; } AngleTween;
typedef struct { float target; float step; uint32_t shortest; } AngleTweenArgs;
_Static_assert(offsetof(AngleTween, rate) == 8, "AngleTween layout");

static uint32_t angle_bits(float f) { uint32_t u; memcpy(&u, &f, sizeof u); return u; }

/* x mod 2 pi, a negative remainder brought up by 2 pi; *before = the remainder as fmod gave it */
static double angle_wrap(uint32_t x_bits, uint32_t ecx, uint32_t edx, double *before)
{
    const uint32_t args[2] = { x_bits, angle_bits(*GUEST(const float, ANGLE_PERIOD_VA)) };
    double r;
    guest_call(ANGLE_FMOD_VA, ecx, edx, 2, args);
    r = guest_pop_st0();
    *before = r;
    if ((x87_compare(r, (double)*GUEST(const float, CONST_225C20)) & (X87_C0 | X87_C2)) == X87_C0)
        r = x87_add(r, (double)*GUEST(const float, ANGLE_PERIOD_VA));
    return r;
}

/* The arcs from the value to the target: *forward (stored as a float) and the returned back. */
static double angle_arcs(double target, float value, float *forward)
{
    const double period = (double)*GUEST(const float, ANGLE_PERIOD_VA);
    if (target > (double)value) {
        *forward = (float)x87_sub(target, value);
        return x87_add(x87_sub(period, target), value);
    }
    *forward = (float)x87_add(x87_sub(period, value), target);
    return x87_sub(value, target);
}

/* Returns true when the tween has arrived (progress 1); otherwise *status is the status
 * word of the last compare. */
static bool angle_tween_step(AngleTween *t, AngleTweenArgs *a, uint16_t *status)
{
    const float one = CONST_225C28_F;
    float progress = (float)x87_mul(a->step, t->rate);
    double target, back, remainder, moved;
    float forward;
    uint32_t old_bits, ecx, edx;

    a->step = progress;
    if (!(progress > *GUEST(const float, CONST_225C20)))
        progress = *GUEST(const float, CONST_225C20);
    else if (progress > one)
        progress = one;
    t->progress = progress;
    if (progress == one) {
        t->value = a->target;
        return true;
    }

    old_bits = angle_bits(t->value);
    a->step = t->value;
    ecx = edx = old_bits;
    t->value = (float)angle_wrap(old_bits, ecx, edx, &remainder);
    target = angle_wrap(angle_bits(a->target), ecx, edx, &remainder);
    back = angle_arcs(target, t->value, &forward);
    a->target = forward;
    if (a->shortest && back >= (double)forward) {
        a->shortest = angle_bits((float)x87_add(x87_mul(forward, t->progress), t->value));
        ecx = a->shortest;
    } else {
        a->shortest = angle_bits((float)x87_add(x87_mul(x87_sub(one, t->progress), back), target));
        edx = a->shortest;
    }
    moved = angle_wrap(a->shortest, ecx, edx, &remainder);
    x87_compare_pushed(remainder, remainder, (double)*GUEST(const float, CONST_225C20), status);
    t->value = (float)moved;
    return false;
}

void geometry_glue_angle_tween_step(void)
{
    uint16_t status = 0;
    AngleTweenArgs *args = GUEST(AngleTweenArgs, g_esp + 4u);
    if (angle_tween_step(GUEST(AngleTween, g_ecx), args, &status))
        g_eax = angle_bits(args->target);
    else
        g_eax = (g_eax & 0xFFFF0000u) | status;
    guest_return(12);
}

int geometry_writes_angle_tween_step(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 2u * sizeof(float));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(AngleTweenArgs));
}

/* 0x0005BF00: one step of a spring that turns an angle towards its target. Both are first
 * brought into [0, 2 pi); the pull is taken along one of the two arcs between them (see
 * angle_arcs), and then, with dt the step (x87, single precision, in this order):
 *     pull = forward * stiffness  or  -(back * stiffness);  0 when the spring does not pull
 *     acceleration = pull - damping * velocity
 *     velocity     = acceleration * dt + velocity
 *     angle        = (dt * acceleration * 0.5 + velocity) * dt + angle,  into [0, 2 pi) again
 * The arc is the shorter one when `shorter` is set, else the longer one; a tie goes forward
 * and a NaN back. The third argument's slot ends holding the angle before it is brought into
 * range (kept). */
typedef struct {
    float angle;                 /* +0x00 */
    float target;                /* +0x04 */
    float velocity;              /* +0x08 */
    float acceleration;          /* +0x0C  holds the pull on the way */
    float stiffness;             /* +0x10 */
    float damping;               /* +0x14 */
} AngleSpring;
_Static_assert(offsetof(AngleSpring, damping) == 0x14, "AngleSpring layout");

static float angle_spring_pull(const AngleSpring *spring, double target, bool shorter)
{
    float forward;
    const double back = angle_arcs(target, spring->angle, &forward);
    const bool go_forward = shorter ? back >= (double)forward : (double)forward >= back;
    if (go_forward)
        return (float)x87_mul(forward, spring->stiffness);
    return (float)-x87_mul(back, spring->stiffness);
}

static void angle_spring_step(AngleSpring *spring, float dt, bool shorter, bool pulls,
                              uint32_t *angle_slot, uint32_t passing)
{
    const uint32_t angle = angle_bits(spring->angle), target_in = angle_bits(spring->target);
    double target, remainder, acceleration, velocity, drift;
    float moved;

    spring->angle = (float)angle_wrap(angle, angle, passing, &remainder);
    target = angle_wrap(target_in, angle, target_in, &remainder);
    spring->target = (float)target;
    spring->acceleration = pulls ? angle_spring_pull(spring, target, shorter) : 0.0f;

    acceleration = x87_sub(spring->acceleration, x87_mul(spring->damping, spring->velocity));
    spring->acceleration = (float)acceleration;
    velocity = x87_add(x87_mul(acceleration, dt), spring->velocity);
    spring->velocity = (float)velocity;
    drift = x87_mul(x87_mul(dt, spring->acceleration), *GUEST(const float, GAME_FLOAT_HALF_VA));
    moved = (float)x87_add(x87_mul(x87_add(velocity, drift), dt), spring->angle);
    spring->angle = moved;
    *angle_slot = angle_bits(moved);
    spring->angle = (float)angle_wrap(*angle_slot, *angle_slot, target_in, &remainder);
}

/* thiscall, three arguments (the step as a float by value, two flags read as bytes); ret 0xC;
 * no result (no caller reads eax). The original calls out with its frame 8 bytes below the
 * entry stack pointer; edx is passed on as it came. */
void geometry_glue_angle_spring_step(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    const uint8_t shorter = (uint8_t)guest_arg(1), pulls = (uint8_t)guest_arg(2);
    g_esp = entry - 8u;
    angle_spring_step(GUEST(AngleSpring, g_ecx), dt, shorter != 0, pulls != 0,
                      GUEST(uint32_t, entry + 12u), g_edx);
    g_esp = entry;
    guest_return(12);
}

/* the angle, target, velocity and acceleration, and the third argument's slot */
int geometry_writes_angle_spring_step(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, offsetof(AngleSpring, stiffness));
    return add_write_range(out, max, n, g_esp + 12u, sizeof(uint32_t));
}

/* 0x0004E280: stretch a stick's round range onto a square, in place. With r = min(|(x, y)|, 1)
 * (0 when the length is 0 or a NaN) and a = the angle of (x, y):
 *     x = cos(a) * r * 1.41421354,   y = sin(a) * r * 1.41421354,   each kept in [-r, r]
 * (a NaN becomes -r). The two argument slots are the original's scratch (kept): the first
 * ends holding -r, the second r. */
#define STICK_SQRT_VA     0x000D4160u   /* stack (x); ST0 */
#define STICK_ANGLE_VA    0x000D4680u   /* stack (x, y); ST0 */
#define STICK_COS_VA      0x000D4420u   /* stack (x); ST0 */
#define STICK_SIN_VA      0x000D44D0u   /* stack (x); ST0 */
#define STICK_STRETCH_VA  0x0022992Cu   /* sqrt(2), as stored */

typedef struct { uint32_t x_slot, y_slot; } StickArgs;     /* pointers on entry, floats after */

static double geometry_call_st0(uint32_t va, uint32_t ecx, unsigned nargs, const uint32_t *args)
{
    guest_thiscall(va, ecx, nargs, args);
    return guest_pop_st0();
}

static float stick_coordinate(double direction, float r)
{
    double v = x87_mul(x87_mul(direction, r), *GUEST(const float, STICK_STRETCH_VA));
    if (!(v > (double)-r))
        v = -r;
    if (v > (double)r)
        v = r;
    return (float)v;
}

static void stick_to_square(StickArgs *args, uint32_t ecx)
{
    float *x = GUEST(float, args->x_slot), *y = GUEST(float, args->y_slot);
    uint32_t arg = angle_bits((float)x87_add(x87_mul(*x, *x), x87_mul(*y, *y)));
    uint32_t pair[2];
    float r = (float)geometry_call_st0(STICK_SQRT_VA, ecx, 1, &arg);

    if (!(*GUEST(const float, GAME_FLOAT_0_VA) < r))
        r = *GUEST(const float, GAME_FLOAT_0_VA);
    else if (r > *GUEST(const float, GAME_FLOAT_1_VA))
        r = 1.0f;
    args->y_slot = angle_bits(r);

    pair[0] = angle_bits(*x);
    pair[1] = angle_bits(*y);
    arg = angle_bits((float)geometry_call_st0(STICK_ANGLE_VA, pair[0], 2, pair));
    *x = stick_coordinate(geometry_call_st0(STICK_COS_VA, pair[0], 1, &arg), r);
    args->x_slot = angle_bits(-r);
    *y = stick_coordinate(geometry_call_st0(STICK_SIN_VA, pair[0], 1, &arg), r);
}

/* stdcall, two arguments (the addresses of x and of y); ret 8; no result. The original's frame
 * is 0x10 below the entry stack pointer; ecx is passed on to the first call as it came. */
void geometry_glue_stick_to_square(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    stick_to_square(GUEST(StickArgs, entry + 4u), g_ecx);
    g_esp = entry;
    guest_return(8);
}

int geometry_writes_stick_to_square(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(float));
    n = add_write_range(out, max, n, guest_arg(1), sizeof(float));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(StickArgs));
}

/* 0x000F4880: the height of a rippling surface at a point, minus 1. The surface repeats a 16 by
 * 16 grid of heights; the axes are mirrored at 0 (kept):
 *     u = |x| * scale * 16,   v = |y| * scale * 16,   the cell = their whole parts mod 16
 *     near = (h(row, col+1) - h(row, col)) * fu + h(row, col)                      (SSE)
 *     far  = (h(row+1, col+1) - h(row+1, col)) * fu + h(row+1, col)                (x87)
 *     result = (far - near) * fv + near - 1
 * with fu, fv the fractions of u, v and col, row wrapping round. The argument slots end holding
 * fu and near (kept). */
#define RIPPLE_ABS_VA   0x000D41A0u   /* stack (x); ST0 */
#define RIPPLE_CELLS_VA 0x0022918Cu   /* 16.0f */
enum { RIPPLE_SIZE = 16, RIPPLE_FRAMES = 2 };

typedef struct {
    uint8_t  unknown_0x00[0x70];
    float    height[RIPPLE_FRAMES][RIPPLE_SIZE][RIPPLE_SIZE];   /* +0x70  [frame][row][column] */
    uint32_t step;               /* +0x870  which layer comes in, mod 8 */
    float    into_step;          /* +0x874  how far, 0 to 1; its owner adds the time */
    uint8_t  unknown_0x878[8];
    float    scale;              /* +0x880  repeats per unit of distance */
    uint8_t  unknown_0x884[4];
    uint32_t frame;              /* +0x888  the grid in use */
} RippleSurface;
_Static_assert(offsetof(RippleSurface, scale) == 0x880, "RippleSurface layout");
_Static_assert(offsetof(RippleSurface, frame) == 0x888, "RippleSurface layout");

typedef struct { float x, y; } RipplePoint;

static double ripple_height(const RippleSurface *s, uint32_t surface_va, RipplePoint *p)
{
    const float cells = *GUEST(const float, RIPPLE_CELLS_VA);
    const uint32_t x = angle_bits(p->x), y = angle_bits(p->y);
    uint32_t whole[2] = { 0, angle_bits(1.0f) };
    uint32_t col, row, next_col, next_row;
    const float (*grid)[RIPPLE_SIZE];
    double fv, far_edge;

    p->x = (float)x87_mul(geometry_call_st0(RIPPLE_ABS_VA, surface_va, 1, &x), s->scale);
    p->y = (float)x87_mul(geometry_call_st0(RIPPLE_ABS_VA, y, 1, &y), s->scale);
    p->x = p->x * cells;
    p->y = p->y * cells;
    col = (uint32_t)x87_store_int32(p->x, X87_RC_CHOP) % RIPPLE_SIZE;
    row = (uint32_t)x87_store_int32(p->y, X87_RC_CHOP) % RIPPLE_SIZE;
    next_col = (col + 1) % RIPPLE_SIZE;
    next_row = (row + 1) % RIPPLE_SIZE;

    whole[0] = angle_bits(p->x);
    guest_call(ANGLE_FMOD_VA, y, whole[0], 2, whole);
    p->x = (float)guest_pop_st0();
    whole[0] = angle_bits(p->y);
    fv = geometry_call_st0(ANGLE_FMOD_VA, y, 2, whole);

    grid = s->height[s->frame];
    p->y = (grid[row][next_col] - grid[row][col]) * p->x + grid[row][col];
    far_edge = x87_mul(x87_sub(grid[next_row][next_col], grid[next_row][col]), p->x);
    far_edge = x87_add(far_edge, grid[next_row][col]);
    return x87_sub(x87_add(x87_mul(fv, x87_sub(far_edge, p->y)), p->y),
                   *GUEST(const float, GAME_FLOAT_1_VA));
}

/* thiscall, two arguments (x, y as floats by value); ret 8; the height is in ST0. The
 * original's frame is 0x10 below the entry stack pointer. */
void geometry_glue_ripple_height(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    double height;
    g_esp = entry - 0x10u;
    height = ripple_height(GUEST(const RippleSurface, self), self, GUEST(RipplePoint, entry + 4u));
    g_esp = entry;
    guest_return(8);
    guest_return_st0(height);
}

int geometry_writes_ripple_height(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(RipplePoint));
}

/* ---- a stalk that leans and springs back ----
 * One of the up to 24 pieces kept by the owner whose frame update is 0x000ADC80; what they are
 * in game is not known, "stalk" is a guess from how they move. It stands at a base and leans along a unit direction; its tip is
 *     tip = direction * length + base
 * and only the x and y of its velocity are used. */
#define STALK_SCALE_VA     0x000D4A10u   /* ecx = out, edx = v, (s): out = v * s */
#define STALK_ADD_VA       0x000D4770u   /* ecx = out, edx = a, (b): out = a + b */
#define STALK_SUB_VA       0x000D4820u   /* ecx = out, edx = a, (b): out = a - b */
#define STALK_LENGTH_SQ_VA 0x000D4EA0u   /* ecx = v; ST0 */
#define STALK_LENGTH_VA    0x000D4E40u   /* ecx = v; ST0 */
#define STALK_UNIT_VA      0x000D5010u   /* ecx = v, in place */
#define STALK_PUSH_VA      0x002279D4u   /* 0.4f */
#define STALK_MIN_UP_VA    0x00228B00u   /* 0.2f */
#define STALK_PULL_VA      0x0024AFB0u   /* 20.0f, in writable data */
#define STALK_DAMPING      0.91f         /* 0x3F68F5C3 */

typedef struct {
    float    rest[2];            /* +0x00  where the tip is drawn back to, x and y */
    float    velocity[3];        /* +0x08 */
    float    base[3];            /* +0x14 */
    float    direction[3];       /* +0x20  z is up */
    uint8_t  unknown_0x2C[0x38 - 0x2C];
    float    sway[2];            /* +0x38 */
    uint8_t  unknown_0x40[4];
    uint32_t length;             /* +0x44  a float, passed on as it is */
    uint8_t  unknown_0x48[0x58 - 0x48];
    float    grown;              /* +0x58  up to 1 */
} Stalk;
_Static_assert(offsetof(Stalk, velocity) == 0x08, "Stalk layout");
_Static_assert(offsetof(Stalk, base) == 0x14, "Stalk layout");
_Static_assert(offsetof(Stalk, direction) == 0x20, "Stalk layout");
_Static_assert(offsetof(Stalk, sway) == 0x38, "Stalk layout");
_Static_assert(offsetof(Stalk, length) == 0x44, "Stalk layout");
_Static_assert(offsetof(Stalk, grown) == 0x58, "Stalk layout");

typedef struct {
    uint8_t unknown_0x00[0x94];
    float   sway[2];             /* +0x94  the owner's slow swing this frame */
} StalkOwner;
_Static_assert(offsetof(StalkOwner, sway) == 0x94, "StalkOwner layout");

/* the tip, into the caller's scratch vector */
static void stalk_tip(uint32_t stalk_va, uint32_t tip_va)
{
    const Stalk *stalk = GUEST(const Stalk, stalk_va);
    const uint32_t base = stalk_va + (uint32_t)offsetof(Stalk, base);
    memcpy(GUEST(float, tip_va), stalk->direction, sizeof stalk->direction);
    guest_call(STALK_SCALE_VA, tip_va, tip_va, 1, &stalk->length);
    guest_call(STALK_ADD_VA, tip_va, tip_va, 1, &base);
}

/* 0x000AD970: push a stalk away from a point. When the tip is within `radius` of the point
 * (not farther; a NaN counts as within):
 *     gap = tip - point,   d = |gap|,   away = (radius - d) * 0.4
 *     direction.xy = gap.xy / d * away + direction.xy,   direction.z kept at 0.2 or more
 * the direction is made unit length again and the x and y velocity stop. The point's argument
 * slot ends holding d (kept). */
typedef struct { float gap[3]; float tip[3]; } StalkPushFrame;     /* the original's locals */

static void stalk_push_from(uint32_t stalk_va, uint32_t *point_slot, float radius, uint32_t frame_va)
{
    Stalk *stalk = GUEST(Stalk, stalk_va);
    StalkPushFrame *f = GUEST(StalkPushFrame, frame_va);
    const float least = *GUEST(const float, STALK_MIN_UP_VA);
    float distance;
    double distance_sq, away;
    uint32_t inverse;

    stalk_tip(stalk_va, frame_va + (uint32_t)offsetof(StalkPushFrame, tip));
    memcpy(f->gap, f->tip, sizeof f->gap);
    guest_call(STALK_SUB_VA, frame_va, frame_va, 1, point_slot);
    distance_sq = geometry_call_st0(STALK_LENGTH_SQ_VA, frame_va, 0, NULL);
    if (x87_mul(radius, radius) < distance_sq)
        return;

    distance = (float)geometry_call_st0(STALK_LENGTH_VA, frame_va, 0, NULL);
    *point_slot = angle_bits(distance);
    inverse = angle_bits((float)x87_div(*GUEST(const float, GAME_FLOAT_1_VA), distance));
    guest_call(STALK_SCALE_VA, frame_va, frame_va, 1, &inverse);
    away = x87_mul(x87_sub(radius, distance), *GUEST(const float, STALK_PUSH_VA));
    for (int i = 0; i < 2; i++)
        stalk->direction[i] = (float)x87_add(x87_mul(f->gap[i], away), stalk->direction[i]);
    if (stalk->direction[2] < least)
        stalk->direction[2] = least;
    guest_thiscall(STALK_UNIT_VA, stalk_va + (uint32_t)offsetof(Stalk, direction), 0, NULL);
    stalk->velocity[0] = 0.0f;
    stalk->velocity[1] = 0.0f;
}

/* thiscall, two arguments (the point, the radius as a float by value); ret 8; no result. The
 * original's frame is 0x20 below the entry stack pointer, its two vectors at the top of it. */
void geometry_glue_stalk_push_from(void)
{
    const uint32_t entry = g_esp;
    const float radius = *GUEST(const float, entry + 8u);
    g_esp = entry - 0x20u;
    stalk_push_from(g_ecx, GUEST(uint32_t, entry + 4u), radius, entry - (uint32_t)sizeof(StalkPushFrame));
    g_esp = entry;
    guest_return(8);
}

int geometry_writes_stalk_push_from(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Stalk, velocity), 2u * sizeof(float));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Stalk, direction), 3u * sizeof(float));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* 0x000ADA70: one frame of a stalk (x87, single precision, in this order):
 *     grown       = min(dt * 0.5 + grown, 1)
 *     velocity.xy = (rest.xy - tip.xy) * 20 * dt + velocity.xy
 *     velocity    = velocity * 0.91                            (all three lanes)
 *     direction.xy = dt * velocity.xy + direction.xy
 *     velocity.x  = (sway.x * owner.x + sway.y * owner.y) + velocity.x
 *     velocity.y  = (sway.y * owner.x - owner.y * sway.x) + velocity.y
 * and the direction is made unit length again. */
static void stalk_step(uint32_t stalk_va, float dt, const StalkOwner *owner, uint32_t tip_va)
{
    Stalk *stalk = GUEST(Stalk, stalk_va);
    const float *tip = GUEST(const float, tip_va);
    const uint32_t velocity_va = stalk_va + (uint32_t)offsetof(Stalk, velocity);
    const uint32_t damping = angle_bits(STALK_DAMPING);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    double grown = x87_add(x87_mul(dt, *GUEST(const float, GAME_FLOAT_HALF_VA)), stalk->grown);
    double turned;

    stalk->grown = (float)(grown > (double)one ? (double)one : grown);
    stalk_tip(stalk_va, tip_va);
    for (int i = 0; i < 2; i++) {
        double pull = x87_mul(x87_sub(stalk->rest[i], tip[i]), *GUEST(const float, STALK_PULL_VA));
        stalk->velocity[i] = (float)x87_add(x87_mul(pull, dt), stalk->velocity[i]);
    }
    guest_call(STALK_SCALE_VA, velocity_va, velocity_va, 1, &damping);
    for (int i = 0; i < 2; i++)
        stalk->direction[i] = (float)x87_add(x87_mul(dt, stalk->velocity[i]), stalk->direction[i]);
    turned = x87_add(x87_mul(stalk->sway[0], owner->sway[0]), x87_mul(stalk->sway[1], owner->sway[1]));
    stalk->velocity[0] = (float)x87_add(turned, stalk->velocity[0]);
    turned = x87_sub(x87_mul(stalk->sway[1], owner->sway[0]), x87_mul(owner->sway[1], stalk->sway[0]));
    stalk->velocity[1] = (float)x87_add(turned, stalk->velocity[1]);
    guest_call(STALK_UNIT_VA, stalk_va + (uint32_t)offsetof(Stalk, direction), velocity_va, 0, NULL);
}

/* thiscall, two arguments (dt as a float by value, the owner); ret 8; no result. The original's
 * frame is 0x18 below the entry stack pointer, the tip in the 12 bytes at the top of it. */
void geometry_glue_stalk_step(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    const uint32_t owner = guest_arg(1);
    g_esp = entry - 0x18u;
    stalk_step(g_ecx, dt, GUEST(const StalkOwner, owner), entry - 12u);
    g_esp = entry;
    guest_return(8);
}

int geometry_writes_stalk_step(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Stalk, velocity), 3u * sizeof(float));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Stalk, direction), 3u * sizeof(float));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Stalk, grown), sizeof(float));
}

/* 0x00035010 (a jump to 0x00032990): wrap an angle with wrap_21380 and keep the result
 * as this object's angle. */
#define WRAP_ANGLE_VA 0x00021380u

typedef struct {
    uint8_t unknown_0x00[0x28];
    float   angle;              /* +0x28 */
} AngleOwner;
_Static_assert(offsetof(AngleOwner, angle) == 0x28, "AngleOwner layout");

static void angle_owner_set_wrapped(uint32_t self, uint32_t angle_bits)
{
    guest_thiscall(WRAP_ANGLE_VA, self, 1, &angle_bits);
    GUEST(AngleOwner, self)->angle = (float)guest_pop_st0();
}

/* thiscall, the angle's bits as the argument; ret 4. eax is what the wrap leaves (the
 * argument's high half, the compare's status word below), so it is set to the argument
 * as the original did before the wrap runs. */
void geometry_glue_angle_owner_set_wrapped(void)
{
    uint32_t self = g_ecx, angle_bits = guest_arg(0);
    g_eax = angle_bits;
    angle_owner_set_wrapped(self, angle_bits);
    guest_return(4);
}

int geometry_writes_angle_owner_set_wrapped(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(AngleOwner, angle), sizeof(float));
}

/* 0x0004C280: an angle offset: the value 0x0007B770 gives for this object (zero, or an
 * arcsine-based angle of a value held by the object's +0x10 sub-object) minus the float
 * kept at +0x1D4. x87, rounded. Returns it in ST0. */
#define ANGLE_OF_OBJECT_VA 0x0007B770u

typedef struct {
    uint8_t unknown_0x00[0x1D4];
    float   angle_base;         /* +0x1D4 */
} HasAngleBase;
_Static_assert(offsetof(HasAngleBase, angle_base) == 0x1D4, "HasAngleBase layout");

static double angle_minus_base(uint32_t self)
{
    float base = GUEST(const HasAngleBase, self)->angle_base;
    double angle;
    guest_thiscall(ANGLE_OF_OBJECT_VA, self, 0, NULL);
    angle = guest_pop_st0();
    return x87_sub(angle, base);
}

void geometry_glue_angle_minus_base(void)
{
    uint32_t self = g_ecx;
    double r = angle_minus_base(self);
    guest_return(0);
    guest_return_st0(r);
}

/* 0x001A72F0: accumulate the component-wise min and max of count strided
 * 3-float vectors into a 0x20-byte box: min at +0x00..0x08, max at
 * +0x10..0x18, both zero-padded at +0x0C/+0x1C, both seeded with the first
 * vector. Each component merge is an x87 compare that keeps the vector value
 * when the box value loses or is unordered, and the original fst's the box
 * value into the caller's first argument slot (slot_va) as scratch. The
 * caller's eax keeps the last compare's fnstsw residue. */
typedef struct { float min_0x00; float min_0x04; float min_0x08; uint32_t zero_0x0C;
                 float max_0x10; float max_0x14; float max_0x18; uint32_t zero_0x1C; } MinMaxBox;
_Static_assert(offsetof(MinMaxBox, max_0x10) == 0x10, "MinMaxBox max");
_Static_assert(sizeof(MinMaxBox) == 0x20, "MinMaxBox size");

typedef struct { float x_0x00; float y_0x04; float z_0x08; } Vec3;  /* +0x00, +0x04, +0x08 */
_Static_assert(offsetof(Vec3, y_0x04) == 4, "Vec3 y");
_Static_assert(offsetof(Vec3, z_0x08) == 8, "Vec3 z");

/* max(x, a) by an x87 compare: a when x is below it or unordered */
static double box_maxf(float x, float a, uint16_t *status)
{
    return (x87_compare_pushed(a, x, a, status) & (X87_C0 | X87_C3)) ? (double)a : (double)x;
}

/* min(x, a) by an x87 compare: x only when strictly below, a when equal or unordered */
static double box_minf(float x, float a, uint16_t *status)
{
    return ((x87_compare_pushed(a, x, a, status) & (X87_C0 | X87_C2)) == X87_C0)
               ? (double)x : (double)a;
}

static void vec3_minmax_accum(uint32_t a_va, int32_t count, uint32_t stride,
                              uint32_t dst_va, uint32_t slot_va, uint16_t *status)
{
    MinMaxBox *d = GUEST(MinMaxBox, dst_va);
    uint16_t sw = 0;
    const Vec3 *first = GUEST(const Vec3, a_va);
    d->min_0x00 = first->x_0x00;
    d->min_0x04 = first->y_0x04;
    d->min_0x08 = first->z_0x08;
    d->zero_0x0C = 0;
    d->max_0x10 = d->min_0x00;
    d->max_0x14 = d->min_0x04;
    d->max_0x18 = d->min_0x08;
    d->zero_0x1C = d->zero_0x0C;
    if (count <= 0)
        return;
    for (int32_t i = 0; i < count; i++, a_va += stride) {
        const Vec3 *v = GUEST(const Vec3, a_va);
        const float px = v->x_0x00;
        const float py = v->y_0x04;
        const float pz = v->z_0x08;
        d->max_0x10 = (float)box_maxf(d->max_0x10, px, &sw);
        d->max_0x14 = (float)box_maxf(d->max_0x14, py, &sw);
        d->max_0x18 = (float)box_maxf(d->max_0x18, pz, &sw);
        *GUEST(float, slot_va) = d->min_0x00;
        d->min_0x00 = (float)box_minf(d->min_0x00, px, &sw);
        *GUEST(float, slot_va) = d->min_0x04;
        d->min_0x04 = (float)box_minf(d->min_0x04, py, &sw);
        *GUEST(float, slot_va) = d->min_0x08;
        d->min_0x08 = (float)box_minf(d->min_0x08, pz, &sw);
    }
    *status = sw;
}

void geometry_glue_vec3_minmax_accum(void)
{
    const uint32_t a = GUEST_U32(g_esp + 4u);
    const int32_t count = (int32_t)GUEST_U32(g_esp + 8u);
    const uint32_t stride = GUEST_U32(g_esp + 0xCu);
    const uint32_t dst = GUEST_U32(g_esp + 0x10u);
    uint16_t sw = 0;
    vec3_minmax_accum(a, count, stride, dst, g_esp + 4u, &sw);
    g_eax = count > 0 ? (((uint32_t)count & 0xFFFF0000u) | sw) : (uint32_t)count;
    guest_return(0);
}

int geometry_writes_vec3_minmax(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(3), 0x20u);
    return add_write_range(out, max, n, g_esp + 4u, 4u);  /* the fst scratch slot */
}

/* 0x001AA960: test self's three 3-vectors (floats at +0x30, +0x40 and +0x60): all of
 * unit length, and the first two orthogonal, each strictly within an epsilon (a NaN
 * fails). Store 1 into the caller's byte when they are, else 0. The fourth component of
 * each vector is not summed. thiscall, 1 stack arg (byte out); ret 4; eax = the out pointer. */
#define UO_EPS_VA   0x002287D4u
#define UO_ONE_VA   0x00225C28u

typedef struct {
    uint8_t unknown_0x00[0x30];
    float   a_0x30[4];
    float   b_0x40[4];
    uint8_t unknown_0x50[0x10];
    float   c_0x60[4];
} VecPair1AA960;
_Static_assert(offsetof(VecPair1AA960, a_0x30) == 0x30, "VecPair1AA960");
_Static_assert(offsetof(VecPair1AA960, b_0x40) == 0x40, "VecPair1AA960");
_Static_assert(offsetof(VecPair1AA960, c_0x60) == 0x60, "VecPair1AA960");

static uint32_t unit_orthogonal_check(uint32_t self, uint32_t out)
{
    const VecPair1AA960 *p = GUEST(const VecPair1AA960, self);
    const float eps = *GUEST(const float, UO_EPS_VA);
    const double one = (double)*GUEST(const float, UO_ONE_VA);
    float dot = 0.0f, aa = 0.0f, bb = 0.0f, cc = 0.0f;
    int i;
    for (i = 0; i < 3; i++) {
        const float pa = p->a_0x30[i], pb = p->b_0x40[i], pc = p->c_0x60[i];
        dot = (pa * pb) + dot;
        aa  = (pa * pa) + aa;
        bb  = (pb * pb) + bb;
        cc  = (pc * pc) + cc;
    }
    *GUEST(uint8_t, out) =
        (fabs((double)dot) < (double)eps &&
         fabs(x87_sub((double)aa, one)) < (double)eps &&
         fabs(x87_sub((double)bb, one)) < (double)eps &&
         fabs(x87_sub((double)cc, one)) < (double)eps) ? 1u : 0u;
    return out;
}

void geometry_glue_unit_orthogonal_check(void)
{
    g_eax = unit_orthogonal_check(g_ecx, guest_arg(0));
    guest_return(4);
}

int geometry_writes_unit_orthogonal_check(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 1u);
}

/* 0x0007B900: build a 4x4 float matrix at self by gathering the four
 * rows, each read from its own pointer argument. Returns self. */
static uint32_t matrix_gather_rows(uint32_t self, uint32_t r0, uint32_t r1,
                                   uint32_t r2, uint32_t r3)
{
    const uint32_t rows[4] = { r0, r1, r2, r3 };
    uint32_t i, j;
    for (i = 0; i < 4u; i++) {
        const uint32_t src = rows[i];
        const uint32_t dst = self + i * 0x10u;
        for (j = 0; j < 4u; j++) {
            const uint32_t d = dst + j * 4u, s = src + j * 4u;
            *GUEST(uint32_t, d) = *GUEST(const uint32_t, s);
        }
    }
    return self;
}
void geometry_glue_matrix_gather_rows(void)
{
    g_eax = matrix_gather_rows(g_ecx, guest_arg(0), guest_arg(1),
                               guest_arg(2), guest_arg(3));
    guest_return(16);
}
int geometry_writes_matrix_gather_rows(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x40u);
}

/* 0x00034140: advance the object's facing angle by one tweened step toward a
 * target. ecx is the object (+0x0C speed, +0x30 turn scale, +0x44 angle,
 * +0x48 scale-out, +0x70 -> +0x1C -> +0x4D0 target angle source, +0x90 the
 * angle tween, +0x9C..+0xB0 a per-axis offset table); the stack arg is an
 * angle fed to the first difference call. It negates the absolute value of
 * the target into the caller's arg slot, tweens the +0x90 angle toward it
 * (0x0005BC90) with a rate from the difference of that target and +0x90
 * divided by speed times a constant, then rebuilds the object's three
 * slot vectors from sines and cosines of the old and new angles (0x000D44D0,
 * 0x000D4420), normalizes the third (0x000D5010) and stores the planar angle
 * of its first two components (0x000D4680) back as +0x44, with 1.0 at +0x48.
 * Returns nothing (the lifted exit eax is residue from inside the angle
 * call, and no caller reads it). thiscall + 1 stack arg; pops 4. */
#define TWEEN_ANGLE_DIFF_VA   0x00013F60u   /* stack (a, b); ST0 */
#define TWEEN_ABS_VA          0x000D41A0u   /* stack (x); ST0 */
#define TWEEN_SIN_VA          0x000D44D0u   /* stack (x); ST0 */
#define TWEEN_COS_VA          0x000D4420u   /* stack (x); ST0 */
#define TWEEN_STEP_VA         0x0005BC90u   /* ecx = tween, stack (target, step, shortest) */
#define TWEEN_NORMALIZE_VA    0x000D5010u   /* ecx = vec, in place */
#define TWEEN_ANGLE2_VA       0x000D4680u   /* stack (x, y); ST0 */
#define TWEEN_TWO_PI_VA       0x00225C20u   /* float */
#define TWEEN_RATE1_VA        0x0022885Cu   /* float */
#define TWEEN_RATE2_VA        0x002288F0u   /* float */

static float call_st0_float(uint32_t va, uint32_t ecx, unsigned nargs, const uint32_t *args)
{
    guest_call_raw(va, ecx, 0u, nargs, args);
    return (float)guest_pop_st0();
}

static void orient_tween_update(uint32_t self, uint32_t a0, uint32_t e4_at, uint32_t vec_at)
{
    const uint32_t a44_at = self + 0x44u;
    const uint32_t a48_at = self + 0x48u;
    const uint32_t a0c_at = self + 0x0Cu;
    const uint32_t a30_at = self + 0x30u;
    const uint32_t tw_at = self + 0x90u;
    const uint32_t a9c_at = self + 0x9Cu;
    const uint32_t aa0_at = self + 0xA0u;
    const uint32_t aa4_at = self + 0xA4u;
    const uint32_t aa8_at = self + 0xA8u;
    const uint32_t aac_at = self + 0xACu;
    const uint32_t ab0_at = self + 0xB0u;

    const uint32_t p70_at = self + 0x70u;
    const uint32_t p70 = GUEST_U32(p70_at);
    const uint32_t first_in[2] = { a0, GUEST_U32(a44_at) };
    const double d1 = call_st0_float(TWEEN_ANGLE_DIFF_VA, a0, 2, first_in);

    const uint32_t p1c_at = p70 + 0x1Cu;
    const uint32_t p1c = GUEST_U32(p1c_at);
    const uint32_t v_at = p1c + 0x4D0u;
    const uint32_t v_bits = GUEST_U32(v_at);
    const double v = (double)(float)v_bits;
    const double neg_v = -(double)(float)v_bits;
    /* The original compares -v with d1 on the x87: jnp (exactly one of C0/C2,
     * i.e. strict-less or unordered) keeps d1, otherwise -v; then compares that
     * with v and jne (C0 or C3) stores the survivor into the caller's arg
     * slot, leaving v when the survivor is strictly above v. */
    const bool d1_below = !(neg_v >= d1);   /* less or unordered */
    const double st0 = d1_below ? d1 : neg_v;
    const uint32_t e4_bits = (st0 > v) ? v_bits : angle_bits((float)st0);
    GUEST_U32(e4_at) = e4_bits;

    const uint32_t diff_in[2] = { e4_bits, GUEST_U32(tw_at) };
    const double d2 = call_st0_float(TWEEN_ANGLE_DIFF_VA, tw_at, 2, diff_in);
    const float speed = *GUEST(const volatile float, a0c_at);
    const float rate1 = *GUEST(const volatile float, TWEEN_RATE1_VA);
    const float c0 = *GUEST(const volatile float, TWEEN_TWO_PI_VA);
    const double a0abs = fabs(d2);
    /* jnp after fucompp fires exactly when a0abs equals c0 (C3 alone); the
     * original then pops the difference and runs no tween at all. */
    if (!(a0abs == (double)c0)) {
        const float step = (float)x87_div(x87_mul((double)speed, (double)rate1), a0abs);
        const uint32_t tw_args[3] = { e4_bits, angle_bits(step), 1u };
        guest_call_raw(TWEEN_STEP_VA, tw_at, 0u, 3, tw_args);
    }

    const float angle = *GUEST(const volatile float, a44_at);
    const float scale = *GUEST(const volatile float, a30_at);
    const float two_pi = *GUEST(const volatile float, TWEEN_TWO_PI_VA);
    const float rate2 = *GUEST(const volatile float, TWEEN_RATE2_VA);
    const uint32_t angle_in = GUEST_U32(a44_at);

    const float sin1 = call_st0_float(TWEEN_SIN_VA, 0u, 1, &angle_in);
    GUEST_U32(e4_at) = angle_bits(sin1);
    const float cos1 = call_st0_float(TWEEN_COS_VA, 0u, 1, &angle_in);

    const double p = x87_mul((double)speed, (double)scale);
    const float f28 = (float)x87_mul((double)cos1, p);
    const float f2c = (float)x87_mul((double)sin1, p);
    const float f10 = (float)x87_add((double)f28, *GUEST(const volatile float, aa8_at));
    const float f14 = (float)x87_add((double)f2c, *GUEST(const volatile float, aac_at));
    const float f18 = (float)x87_add(x87_mul(p, (double)two_pi),
                                     *GUEST(const volatile float, ab0_at));

    const float tv = *GUEST(const volatile float, tw_at);
    const uint32_t f38_in = angle_bits((float)x87_add((double)tv, (double)angle));
    const float sin2 = call_st0_float(TWEEN_SIN_VA, 0u, 1, &f38_in);
    GUEST_U32(e4_at) = angle_bits(sin2);
    const float cos2 = call_st0_float(TWEEN_COS_VA, 0u, 1, &f38_in);

    const double q = x87_mul(x87_mul((double)scale, (double)rate2), (double)speed);
    const float g28 = (float)x87_mul((double)cos2, q);
    const float g2c = (float)x87_mul((double)sin2, q);
    const float g30 = (float)x87_add(x87_mul(q, (double)two_pi),
                                     *GUEST(const volatile float, aa4_at));
    const float f1c = (float)x87_sub(x87_add((double)g28,
                                             *GUEST(const volatile float, a9c_at)),
                                     (double)f10);
    const float f20 = (float)x87_sub(x87_add((double)g2c,
                                             *GUEST(const volatile float, aa0_at)),
                                     (double)f14);
    const float f24 = (float)x87_sub((double)g30, (double)f18);

    volatile float *const vec = GUEST(volatile float, vec_at);
    vec[0] = f1c; vec[1] = f20; vec[2] = f24;
    guest_call_raw(TWEEN_NORMALIZE_VA, vec_at, 0u, 0u, NULL);
    const uint32_t ang2_in[2] = { angle_bits(vec[0]), angle_bits(vec[1]) };
    const float new_angle = call_st0_float(TWEEN_ANGLE2_VA, 0u, 2, ang2_in);
    *GUEST(volatile float, a44_at) = new_angle;
    *GUEST(volatile float, a48_at) = 1.0f;
}

void geometry_glue_orient_tween_update(void)
{
    const uint32_t entry_esp = g_esp;
    const uint32_t a0 = guest_arg(0);
    g_esp = entry_esp - 0x40u;
    const uint32_t vec_at = g_esp + 0x20u;
    orient_tween_update(g_ecx, a0, entry_esp + 4u, vec_at);
    g_esp = entry_esp;
    guest_return(4);
}

int geometry_writes_orient_tween_update(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_esp + 4u, 4u);
    n = add_write_range(out, max, n, g_ecx + 0x44u, 8u);
    return add_write_range(out, max, n, g_ecx + 0x90u, 8u);
}

/* 0x00034660: set how strongly the object turns this frame, then turn it (0x00034140).
 * The strength grows with the angle between where the object wants to go (+0x38) and where
 * it faces (its angle, +0x44):
 *   facing = ( cos(angle), sin(angle), 0 )
 *   away   = 1 - (dot(unit(wanted), facing) + 1) * 0.5      (0 when wanted is zero)
 *   turn scale = (away * 5 + 1) * the class's base scale
 * so an object facing away turns six times as fast as one already facing there. */
#define TURN_NOTHING_VA        0x00029B30u    /* an empty method */
#define TURN_LENGTH_SQ_VA      0x000D4EA0u    /* ecx = vector; ST0 */
#define TURN_DOT_VA            0x000D4DD0u    /* ecx = a, edx = b; ST0 */
#define TURN_STEP_VA           0x00034140u    /* orient_tween_update */
#define TURN_AWAY_GAIN_VA      0x0022887Cu    /* 5.0f */

typedef struct { uint8_t unknown_0x00[0x4C0]; float base_turn_scale; } TurnSettings;       /* +0x4C0 */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t settings; } TurnClass;                /* +0x1C */
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t target_angle;       /* +0x28  a float, passed on as its bits */
    uint8_t  unknown_0x2C[8];
    float    turn_scale;         /* +0x34 */
    float    wanted[3];          /* +0x38 */
    uint32_t angle;              /* +0x44  a float, passed on as its bits */
    uint8_t  unknown_0x48[0x28];
    uint32_t turn_class;         /* +0x70  TurnClass * */
} TurningObject;
_Static_assert(offsetof(TurnSettings, base_turn_scale) == 0x4C0, "TurnSettings layout");
_Static_assert(offsetof(TurnClass, settings) == 0x1C, "TurnClass layout");
_Static_assert(offsetof(TurningObject, target_angle) == 0x28, "TurningObject layout");
_Static_assert(offsetof(TurningObject, turn_scale) == 0x34, "TurningObject layout");
_Static_assert(offsetof(TurningObject, wanted) == 0x38, "TurningObject layout");
_Static_assert(offsetof(TurningObject, angle) == 0x44, "TurningObject layout");
_Static_assert(offsetof(TurningObject, turn_class) == 0x70, "TurningObject layout");

typedef struct { float wanted[3], facing[3]; } TurnLocals;    /* the original's two local vectors */

/* how far the object faces away from where it wants to go: 0 (there) to 1 (opposite) */
static double turn_facing_away(const TurningObject *o, uint32_t locals_va)
{
    TurnLocals *locals = GUEST(TurnLocals, locals_va);
    const uint32_t wanted_va = locals_va + (uint32_t)offsetof(TurnLocals, wanted);
    const uint32_t facing_va = locals_va + (uint32_t)offsetof(TurnLocals, facing);
    const uint32_t angle = o->angle;
    const double one = *GUEST(const float, GAME_FLOAT_1_VA);
    double alignment;
    float sine;

    memcpy(locals->wanted, o->wanted, sizeof locals->wanted);
    guest_thiscall(TWEEN_NORMALIZE_VA, wanted_va, 0, NULL);
    guest_thiscall(TWEEN_SIN_VA, 0, 1, &angle);
    sine = (float)guest_pop_st0();
    guest_thiscall(TWEEN_COS_VA, 0, 1, &angle);
    locals->facing[0] = (float)guest_pop_st0();
    locals->facing[1] = sine;
    locals->facing[2] = 0.0f;
    guest_call(TURN_DOT_VA, wanted_va, facing_va, 0, NULL);
    alignment = guest_pop_st0();
    return x87_sub(one, x87_mul(x87_add(alignment, one), *GUEST(const float, GAME_FLOAT_HALF_VA)));
}

static void turning_object_update(uint32_t self, uint32_t locals_va)
{
    TurningObject *o = GUEST(TurningObject, self);
    double away = 0.0, gain;

    guest_thiscall(TURN_NOTHING_VA, self, 0, NULL);
    guest_thiscall(TURN_LENGTH_SQ_VA, self + (uint32_t)offsetof(TurningObject, wanted), 0, NULL);
    if (guest_pop_st0() != *GUEST(const float, GAME_FLOAT_0_VA))
        away = turn_facing_away(o, locals_va);
    gain = x87_add(x87_mul(away, *GUEST(const float, TURN_AWAY_GAIN_VA)), *GUEST(const float, GAME_FLOAT_1_VA));
    const TurnClass *turn_class = GUEST(const TurnClass, o->turn_class);
    const uint32_t target_angle = o->target_angle;
    o->turn_scale = (float)x87_mul(gain, GUEST(const TurnSettings, turn_class->settings)->base_turn_scale);
    guest_thiscall(TURN_STEP_VA, self, 1, &target_angle);
}

/* thiscall, no arguments, no result: eax is what the turn step leaves, which is residue
 * there too (its row is RET_VOID). The two vectors are the original's locals, 0x18 below
 * the entry esp, above one more local word and two pushed registers. */
void geometry_glue_turning_object_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x24u;
    turning_object_update(g_ecx, entry - 0x18u);
    g_esp = entry;
    guest_return(0);
}

/* the turn scale, and what the turn step writes of the object (the argument slot it also
 * writes is in this routine's own frame) */
int geometry_writes_turning_object_update(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(TurningObject, turn_scale), sizeof(float));
    n = add_write_range(out, max, n, g_ecx + 0x44u, 8u);
    return add_write_range(out, max, n, g_ecx + 0x90u, 8u);
}

/* 0x0003B270: swing an object's four hinged parts for a frame. Each moving part has an angle
 * and a speed:
 *   angle = angle + (half pi * speed) * dt, kept within -81 and +81 degrees (1.4137 radians)
 * and the part's node is given the rotation by that angle about the z axis. A part that has
 * reached either limit stops moving. (A NaN angle becomes the lower limit.) */
#define SWING_RATE_VA          0x00246D5Cu    /* 1.5707964f */
#define SWING_LIMIT_VA         0x00246DF0u    /* 1.4137167f */
#define SWING_QUAT_VA          0x000D55D0u    /* ecx = quaternion, edx = axis, stack (angle) */
#define SWING_PART_COUNT 4

typedef struct { uint8_t unknown_0x00[0x40]; uint32_t rotation[4]; } SwingNode;     /* +0x40  as bits */
typedef struct {
    uint8_t  moving;             /* +0x00 */
    uint8_t  unknown_0x01[3];
    uint32_t node;               /* +0x04  SwingNode * */
    float    speed;              /* +0x08 */
    float    angle;              /* +0x0C */
} SwingPart;
typedef struct { uint8_t unknown_0x00[0x3C]; SwingPart parts[SWING_PART_COUNT]; } SwingOwner;   /* +0x3C */
typedef struct { float axis[3]; uint32_t rotation[4]; } SwingLocals;   /* the original's locals */
_Static_assert(offsetof(SwingNode, rotation) == 0x40, "SwingNode layout");
_Static_assert(sizeof(SwingPart) == 0x10, "SwingPart size");
_Static_assert(offsetof(SwingOwner, parts) == 0x3C, "SwingOwner layout");

static float swing_next_angle(const SwingPart *part, float dt)
{
    const double limit = *GUEST(const float, SWING_LIMIT_VA);
    double step = x87_mul(x87_mul(*GUEST(const float, SWING_RATE_VA), part->speed), dt);
    double angle = x87_add(step, part->angle);

    if (!(-limit < angle))
        angle = -limit;
    if (angle > limit)
        angle = limit;
    return (float)angle;
}

static void swing_parts_update(SwingOwner *owner, float dt, uint32_t locals_va)
{
    SwingLocals *locals = GUEST(SwingLocals, locals_va);
    const uint32_t axis_va = locals_va + (uint32_t)offsetof(SwingLocals, axis);
    const uint32_t rotation_va = locals_va + (uint32_t)offsetof(SwingLocals, rotation);

    for (int i = 0; i < SWING_PART_COUNT; i++) {
        SwingPart *part = &owner->parts[i];
        if (!part->moving)
            continue;
        part->angle = swing_next_angle(part, dt);
        locals->axis[0] = 0.0f;
        locals->axis[1] = 0.0f;
        locals->axis[2] = 1.0f;
        const uint32_t new_angle = angle_bits(part->angle);
        guest_call(SWING_QUAT_VA, rotation_va, axis_va, 1, &new_angle);
        memcpy(GUEST(SwingNode, part->node)->rotation, locals->rotation, sizeof locals->rotation);
        const uint32_t kept_angle = angle_bits(part->angle);
        guest_thiscall(TWEEN_ABS_VA, locals->rotation[2], 1, &kept_angle);   /* ecx: left from the copy */
        if (guest_pop_st0() == *GUEST(const float, SWING_LIMIT_VA))
            part->moving = 0;
    }
}

/* thiscall, (dt); ret 4; eax is residue the caller ignores. The axis and the quaternion are
 * the original's locals, 0x1C below the entry esp, above two pushed registers and a word. */
void geometry_glue_swing_parts_update(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 0x28u;
    swing_parts_update(GUEST(SwingOwner, g_ecx), dt, entry - 0x1Cu);
    g_esp = entry;
    guest_return(4);
}

/* 0x0003B5D0, 0x0003AD20, 0x0003BD00: the rest of the object whose four hinged parts swing: a way of moving a character
 * (its owner). It is started by 0x0003A940; it has sounds of its own, and follows the owner with one of them. */
#define SWINGER_VTABLE         0x00228AECu
#define SWINGER_SOUNDS_STEP_VA 0x0003B490u    /* thiscall (dt) */
#define SWINGER_PARTS_STEP_VA  0x0003B270u    /* thiscall (dt): swing_parts_update */
#define SWINGER_START_VA       0x0003A940u    /* thiscall () */
#define SWINGER_REACH_VA       0x0003BB30u    /* thiscall (bone) -> the x87 */
#define SOUND_SLOT_INIT_VA     0x000CFB50u    /* thiscall (): construct_232a14 */
#define SOUND_SLOT_PLACE_VA    0x000CFD00u    /* thiscall (vec3 *): set_kind3_vector */
#define SWINGER_RNG_VA         0x00278A58u
#define SWINGER_RNG_UNIT_VA    0x000D42C0u    /* thiscall () -> 0 to 1 on the x87 */
#define SWINGER_WAIT_LEAST_VA  0x00228AD8u    /* 2.0 */
#define SWINGER_WAIT_MORE_VA   0x00228ADCu    /* 3.0 */
#define SWINGER_FAST_VA        0x002262F8u    /* 0.1 */
#define SWINGER_FIRST_EFFECT   0x7EFDBA24u
typedef struct { uint32_t unknown_0x00, sound; } SoundSlot;                                /* +0x04  or 0 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t velocity[3]; } FollowingSound;       /* +0x10 */
typedef struct {
    uint32_t  vtable;            /* +0x00  its slot +0x10 is a step of its own: (dt) */
    uint32_t  owner;             /* +0x04  SwingerOwner * */
    uint8_t   flag_0x08, flag_0x09;                                                        /* 0x08: the first effect is due */
    uint8_t   unknown_0x0A[2];
    uint32_t  unknown_0x0C, unknown_0x10;
    uint32_t  unknown_0x14[2][5];
    SwingPart parts[SWING_PART_COUNT];                                                     /* +0x3C, as in SwingOwner */
    SoundSlot sounds[2];         /* +0x7C */
    uint8_t   unknown_0x8C[4];
    float     blend[2];          /* +0x90  the first when it stands, the second when it moves */
    SoundSlot sound_0x98;        /* +0x98 */
    float     wait;              /* +0xA0  2 to 5 seconds */
    SoundSlot following;         /* +0xA4 */
    uint32_t  unknown_0xAC;
} Swinger;
_Static_assert(offsetof(Swinger, unknown_0x14) == 0x14, "Swinger layout");
_Static_assert(offsetof(Swinger, parts) == offsetof(SwingOwner, parts), "Swinger layout");
_Static_assert(offsetof(Swinger, sounds) == 0x7C, "Swinger layout");
_Static_assert(offsetof(Swinger, blend) == 0x90, "Swinger layout");
_Static_assert(offsetof(Swinger, following) == 0xA4, "Swinger layout");
_Static_assert(offsetof(Swinger, unknown_0xAC) == 0xAC, "Swinger layout");
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t step; } SwingerVtable;               /* +0x10  (dt) */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x14]; uint32_t place; uint8_t unknown_0x1C[0x0C]; uint32_t model; } SwingerOwner;
_Static_assert(offsetof(SwingerOwner, model) == 0x28, "SwingerOwner layout");              /* +0x18, +0x28 */
typedef struct {
    uint8_t  unknown_0x00[0x6C];
    uint32_t play;               /* +0x6C  (effect, 0, 0, 0, 1, 0) */
    uint8_t  unknown_0x70[0x88];
    uint32_t mover;              /* +0xF8  () -> SwingerMotion * */
} SwingerOwnerVtable;
_Static_assert(offsetof(SwingerOwnerVtable, mover) == 0xF8, "SwingerOwnerVtable layout");
typedef struct { uint8_t unknown_0x00[0x30]; float speed; uint32_t unknown_0x34; uint32_t velocity[3]; } SwingerMotion;   /* +0x30, +0x38 */
_Static_assert(offsetof(SwingerMotion, velocity) == 0x38, "SwingerMotion layout");

static const SwingerMotion *swinger_owner_motion(uint32_t owner)
{
    const uint32_t mover = GUEST(const SwingerOwnerVtable, GUEST_U32(owner))->mover;
    return GUEST(const SwingerMotion, guest_thiscall(mover, owner, 0, NULL));
}

/* 0x0003B5D0: a step: its sounds, its own, its parts; and the sound that follows the owner is put where he is and given
 * his velocity. */
static void swinger_step(uint32_t self, uint32_t dt_bits)
{
    const Swinger *swinger = GUEST(const Swinger, self);
    guest_thiscall(SWINGER_SOUNDS_STEP_VA, self, 1, &dt_bits);
    guest_thiscall(GUEST(const SwingerVtable, swinger->vtable)->step, self, 1, &dt_bits);
    guest_thiscall(SWINGER_PARTS_STEP_VA, self, 1, &dt_bits);
    if (!swinger->following.sound)
        return;
    const uint32_t place = swinger->owner + (uint32_t)offsetof(SwingerOwner, place);
    const uint32_t position = guest_thiscall(GUEST_U32(GUEST_U32(place)), place, 0, NULL);
    guest_thiscall(SOUND_SLOT_PLACE_VA, self + (uint32_t)offsetof(Swinger, following), 1, &position);
    const SwingerMotion *motion = swinger_owner_motion(swinger->owner);
    FollowingSound *sound = GUEST(FollowingSound, swinger->following.sound);
    for (int i = 0; i < 3; i++)
        sound->velocity[i] = motion->velocity[i];
}

/* thiscall (dt), ret 4, two saved registers; the one caller reads no result: geometry_writes_decline */
void geometry_glue_swinger_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 8u;
    swinger_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

static void swinger_clear(Swinger *swinger, uint32_t owner)
{
    swinger->owner = owner;
    swinger->vtable = SWINGER_VTABLE;
    swinger->flag_0x08 = 1;
    swinger->flag_0x09 = 0;
    swinger->unknown_0x0C = 0;
    swinger->unknown_0x10 = 0;
    memset(swinger->unknown_0x14, 0, sizeof swinger->unknown_0x14);
    for (int i = 0; i < SWING_PART_COUNT; i++) {
        SwingPart *part = &swinger->parts[i];
        part->moving = 0;
        part->node = 0;
        part->speed = 1.0f;
        part->angle = 0.0f;
    }
}

static float swinger_random_wait(void)
{
    guest_thiscall(SWINGER_RNG_UNIT_VA, SWINGER_RNG_VA, 0, NULL);
    return (float)x87_add(x87_mul(guest_pop_st0(), *GUEST(const float, SWINGER_WAIT_MORE_VA)),
                          *GUEST(const float, SWINGER_WAIT_LEAST_VA));
}

/* 0x0003AD20: its constructor: nothing moves; the first effect is played at once; and it starts from how fast its owner
 * is going. */
static void swinger_construct(uint32_t self, uint32_t owner)
{
    Swinger *swinger = GUEST(Swinger, self);
    swinger_clear(swinger, owner);
    for (uint32_t i = 0; i < 2; i++)
        guest_thiscall(SOUND_SLOT_INIT_VA, self + (uint32_t)(offsetof(Swinger, sounds) + i * sizeof(SoundSlot)), 0, NULL);
    guest_thiscall(SOUND_SLOT_INIT_VA, self + (uint32_t)offsetof(Swinger, sound_0x98), 0, NULL);
    swinger->wait = swinger_random_wait();
    guest_thiscall(SOUND_SLOT_INIT_VA, self + (uint32_t)offsetof(Swinger, following), 0, NULL);
    swinger->unknown_0xAC = 0;
    guest_thiscall(SWINGER_START_VA, self, 0, NULL);
    if (swinger->flag_0x08 == 1) {
        const uint32_t play[6] = { SWINGER_FIRST_EFFECT, 0, 0, 0, 1, 0 };
        guest_thiscall(GUEST(const SwingerOwnerVtable, GUEST_U32(swinger->owner))->play, swinger->owner, 6, play);
        swinger->flag_0x08 = 0;
    }
    const bool moves = swinger_owner_motion(owner)->speed > *GUEST(const float, SWINGER_FAST_VA);
    swinger->blend[0] = moves ? 0.0f : 1.0f;
    swinger->blend[1] = moves ? 1.0f : 0.0f;
}

/* thiscall (owner), ret 4, four saved registers; the result is the object: geometry_writes_decline */
void geometry_glue_swinger_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, owner = guest_arg(0);
    g_esp = entry - 16u;
    swinger_construct(self, owner);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* 0x0003BD00: what one with six bones that reach notes when it starts: each bone's record in the owner's model, how it is
 * turned at rest, and how far it reaches; nothing turned and hardly any reach when the model has no such bone. */
#define REACH_BONES_VA         0x00228B40u    /* six names */
#define REACH_BONE_RECORD_VA   0x001078C0u    /* thiscall on the model (name): object_record_for_key */
#define REACH_NOT_TURNED_VA    0x002509CCu    /* the quaternion 0, 0, 0, 1 */
#define REACH_ONE_VA           0x00225C28u    /* 1.0 */
#define REACH_HARDLY_ANY       0x38D1B717u    /* 1e-4 */
enum { REACH_BONES = 6 };
typedef struct { uint32_t word[4]; } ReachTurn;                                            /* a quaternion, as bits */
typedef struct { uint8_t unknown_0x00[0x40]; ReachTurn turn; } ReachBoneRecord;            /* +0x40 */
typedef struct { uint32_t bone, unknown_0x04[3], unknown_0x10; } ReachEntry;
typedef struct {
    uint32_t   vtable, owner;    /* +0x04 */
    uint8_t    unknown_0x08[0xA8];
    uint32_t   record[REACH_BONES];                                                        /* +0xB0 */
    ReachTurn  turn[REACH_BONES];                                                          /* +0xC8 */
    uint32_t   unknown_0x128;
    float      reach[REACH_BONES];                                                         /* +0x12C */
    float      one_over_first;   /* +0x144 */
    ReachEntry entry[REACH_BONES];                                                         /* +0x148 */
} SwingerWithReach;
_Static_assert(offsetof(SwingerWithReach, record) == 0xB0, "SwingerWithReach layout");
_Static_assert(offsetof(SwingerWithReach, turn) == 0xC8, "SwingerWithReach layout");
_Static_assert(offsetof(SwingerWithReach, reach) == 0x12C, "SwingerWithReach layout");
_Static_assert(offsetof(SwingerWithReach, entry) == 0x148, "SwingerWithReach layout");
_Static_assert(sizeof(SwingerWithReach) == 0x1C0, "SwingerWithReach size");

static void swinger_note_bone(uint32_t self, uint32_t model, int i)
{
    SwingerWithReach *swinger = GUEST(SwingerWithReach, self);
    const uint32_t record = guest_thiscall(REACH_BONE_RECORD_VA, model, 1, &GUEST(const uint32_t, REACH_BONES_VA)[i]);
    swinger->record[i] = record;
    if (record) {
        swinger->turn[i] = GUEST(const ReachBoneRecord, record)->turn;
        guest_thiscall(SWINGER_REACH_VA, self, 1, &GUEST(const uint32_t, REACH_BONES_VA)[i]);
        swinger->reach[i] = (float)guest_pop_st0();
    } else {
        const uint32_t hardly_any = REACH_HARDLY_ANY;
        swinger->turn[i] = *GUEST(const ReachTurn, REACH_NOT_TURNED_VA);
        memcpy(&swinger->reach[i], &hardly_any, sizeof hardly_any);
    }
}

static void swinger_note_bones(uint32_t self)
{
    static const uint32_t bones[REACH_BONES] = { 0x16BB51E1u, 0x69743606u, 0x05BF273Du, 0x277BB0FFu, 0x7A7040DAu, 0xE96A618Au };
    SwingerWithReach *swinger = GUEST(SwingerWithReach, self);
    guest_thiscall(SWINGER_START_VA, self, 0, NULL);
    const uint32_t model = GUEST(const SwingerOwner, swinger->owner)->model;
    for (int i = 0; i < REACH_BONES; i++)
        swinger_note_bone(self, model, i);
    swinger->one_over_first = (float)x87_div(*GUEST(const float, REACH_ONE_VA), swinger->reach[0]);
    for (int i = 0; i < REACH_BONES; i++) {
        swinger->entry[i].unknown_0x10 = 0;
        swinger->entry[i].bone = bones[i];
    }
}

/* thiscall, plain ret; a local and four saved registers; the one caller reads no result: geometry_writes_decline */
void geometry_glue_swinger_note_bones(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    swinger_note_bones(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* the four parts always, and the rotation of each moving part's node */
int geometry_writes_swing_parts_update(GuestRange *out, int max)
{
    const SwingOwner *owner = GUEST(const SwingOwner, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SwingOwner, parts), sizeof owner->parts);
    for (int i = 0; i < SWING_PART_COUNT; i++)
        if (owner->parts[i].moving)
            n = add_write_range(out, max, n, owner->parts[i].node + (uint32_t)offsetof(SwingNode, rotation),
                                sizeof(uint32_t[4]));
    return n;
}

/* 0x00092D10 builds the current view matrix at self+0x3C from the last element
 * of the array at self+0x38; 0x00092DB0 tweens that array in place; 0x000D8C60
 * writes one 48-byte matrix per element into the block at self+0x0C. All three
 * are called lifted; outside their frames they only touch the three blocks
 * named here. */
#define CAM_MATRIX_BUILD_VA 0x00092D10u
#define CAM_ARRAY_TWEEN_VA  0x00092DB0u
#define CAM_VIEWS_WRITE_VA  0x000D8C60u

/* 0x00092EC0: refresh the camera rig while it is live (self+0x18): build the
 * current matrix (0x00092D10), tween the element array (0x00092DB0), then
 * write one matrix per element (0x000D8C60). The lifted exit leaves the zero
 * of the failed liveness test as the result, or the last callee's result. */
static uint32_t camera_array_update(uint32_t self)
{
    const uint32_t live_at = self + 0x18u;
    if (!GUEST_U32(live_at))
        return 0u;
    guest_call_raw(CAM_MATRIX_BUILD_VA, self, 0u, 0u, NULL);
    guest_call_raw(CAM_ARRAY_TWEEN_VA, self, 0u, 0u, NULL);
    const uint32_t arr_at = self + 0x38u;
    const uint32_t arr = GUEST_U32(arr_at);
    return guest_call_raw(CAM_VIEWS_WRITE_VA, self, 0u, 1u, &arr);
}

/* thiscall, no arguments; ret 0. */
void geometry_glue_camera_array_update(void)
{
    const uint32_t entry_esp = g_esp;
    const uint32_t self = g_ecx;
    g_esp = entry_esp - 0x100u;          /* the three callees' frames */
    g_eax = camera_array_update(self);
    g_esp = entry_esp;
    guest_return(0);
}

int geometry_writes_camera_array_update(GuestRange *out, int max)
{
    const uint32_t self = g_ecx;
    const uint32_t live_at = self + 0x18u, mat_at = self + 0x3Cu;
    const uint32_t tween_gate_at = self + 0x20u, cnt30_at = self + 0x30u;
    const uint32_t arr_at = self + 0x38u, cnt10_at = self + 0x10u, dst_at = self + 0xCu;
    int n;

    if (!GUEST_U32(live_at))
        return 0;
    n = add_write_range(out, max, 0, mat_at, 0x38u);
    if (GUEST_U32(tween_gate_at)) {
        const uint32_t cnt = GUEST_U32(cnt30_at);
        if ((int32_t)(cnt - 3u) > 3) {
            const uint32_t arr = GUEST_U32(arr_at);
            const uint32_t span = 0x24u + (cnt - 3u) * 0xCu;
            if (span > 0xC000u)
                return -1;
            n = add_write_range(out, max, n, arr, span);
        }
    }
    {
        const uint32_t cnt = GUEST_U32(cnt10_at);
        if ((int32_t)cnt > 0) {
            const uint32_t dst = GUEST_U32(dst_at);
            const uint32_t span = cnt * 0x30u;
            if (span > 0xC000u)
                return -1;
            n = add_write_range(out, max, n, dst, span);
        }
    }
    return n;
}

/* 0x0009B740: rotate a local (1, 0, 0) vector, normalize it, then refresh
 * the orientation ring and camera array belonging to the object at self+0x24.
 * The local frame starts 0x18 bytes below the entry stack pointer; the saved
 * register and outgoing argument slots are the original's stack layout. */
typedef struct {
    float source[3];
    float output[3];
} CameraRingLocals;
_Static_assert(offsetof(CameraRingLocals, output) == 0x0Cu, "CameraRingLocals layout");

/* Partial camera/orientation rig.  The two callees use disjoint parts of this
 * layout: the camera matrix ends where the orientation vectors begin. */
typedef struct {
    uint8_t unknown_0x00[0x0C];
    uint32_t destination_0x0C;
    uint32_t count_0x10;
    uint8_t unknown_0x14[0x04];
    uint32_t live_0x18;
    uint8_t unknown_0x1C[0x04];
    uint32_t tween_gate_0x20;
    uint8_t unknown_0x24[0x0C];
    uint32_t count_0x30;
    uint8_t unknown_0x34[0x04];
    uint32_t array_0x38;
    uint8_t matrix_0x3C[0x38];
    float t74[3];
    float t80[3];
    float quat_0x8C[4];
    float length_0x9C;
} CameraRingRig;
_Static_assert(offsetof(CameraRingRig, live_0x18) == 0x18, "CameraRingRig layout");
_Static_assert(offsetof(CameraRingRig, count_0x30) == 0x30, "CameraRingRig layout");
_Static_assert(offsetof(CameraRingRig, array_0x38) == 0x38, "CameraRingRig layout");
_Static_assert(offsetof(CameraRingRig, matrix_0x3C) == 0x3C, "CameraRingRig layout");
_Static_assert(offsetof(CameraRingRig, t74) == 0x74, "CameraRingRig layout");
_Static_assert(offsetof(CameraRingRig, t80) == 0x80, "CameraRingRig layout");
_Static_assert(offsetof(CameraRingRig, quat_0x8C) == 0x8C, "CameraRingRig layout");
_Static_assert(offsetof(CameraRingRig, length_0x9C) == 0x9C, "CameraRingRig layout");

typedef struct {
    uint8_t unknown_0x00[0x24];
    CameraRingRig rig_0x24;
} CameraRingOwner;
_Static_assert(offsetof(CameraRingOwner, rig_0x24) == 0x24, "CameraRingOwner layout");

static uint32_t camera_ring_update(uint32_t self, uint32_t frame,
                                   uint32_t arg0, uint32_t arg1, uint32_t arg2)
{
    CameraRingLocals *local = GUEST(CameraRingLocals, frame);
    local->source[0] = CONST_225C28_F;
    local->source[1] = 0.0f;
    local->source[2] = 0.0f;
    const uint32_t source = frame + offsetof(CameraRingLocals, source);
    const uint32_t output = frame + offsetof(CameraRingLocals, output);
    const uint32_t rig = self + offsetof(CameraRingOwner, rig_0x24);

    (void)guest_call(0x000D5D30u, output, source, 1, &arg2);
    (void)guest_thiscall(0x000D5010u, output, 0, NULL);
    uint32_t args[3] = { arg0, output, arg1 };
    (void)guest_call(0x00092B20u, rig, output, 3, args);
    return guest_thiscall(0x00092EC0u, rig, 0, NULL);
}

void geometry_glue_camera_ring_update(void)
{
    const uint32_t entry = g_esp;
    const uint32_t self = g_ecx;
    const uint32_t arg0 = guest_arg(0), arg1 = guest_arg(1), arg2 = guest_arg(2);
    const uint32_t saved = g_esi;
    const uint32_t frame = entry - 0x18u;
    GUEST_U32(frame - 4u) = saved;
    g_esp = frame - 4u;
    g_eax = camera_ring_update(self, frame, arg0, arg1, arg2);
    g_esp = entry;
    g_esi = saved;
    guest_return(12);
}

/* The orientation callee's external writes, with its object passed explicitly. */
static int camera_ring_orient_writes(GuestRange *out, int max, int n, uint32_t self)
{
    const CameraRingRig *r = GUEST(const CameraRingRig, self);
    if (!r->live_0x18)
        return n;
    n = add_write_range(out, max, n, self + offsetof(CameraRingRig, t74), sizeof(r->t74));
    n = add_write_range(out, max, n, self + offsetof(CameraRingRig, t80), sizeof(r->t80));
    n = add_write_range(out, max, n, self + offsetof(CameraRingRig, quat_0x8C), sizeof(r->quat_0x8C));
    n = add_write_range(out, max, n, self + offsetof(CameraRingRig, length_0x9C), sizeof(r->length_0x9C));
    const uint32_t ring = r->array_0x38 + (r->count_0x30 - 3u) * 12u;
    return add_write_range(out, max, n, ring, 36u);
}

/* The camera callee's external writes, with the same explicit object. */
static int camera_ring_camera_writes(GuestRange *out, int max, int n, uint32_t self)
{
    const CameraRingRig *r = GUEST(const CameraRingRig, self);
    if (!r->live_0x18)
        return n;
    n = add_write_range(out, max, n, self + offsetof(CameraRingRig, matrix_0x3C),
                        sizeof(r->matrix_0x3C));
    if (r->tween_gate_0x20) {
        const uint32_t cnt = r->count_0x30;
        if ((int32_t)(cnt - 3u) > 3) {
            const uint32_t span = 0x24u + (cnt - 3u) * 0xCu;
            if (span > 0xC000u)
                return -1;
            n = add_write_range(out, max, n, r->array_0x38, span);
        }
    }
    if ((int32_t)r->count_0x10 > 0) {
        const uint32_t span = r->count_0x10 * 0x30u;
        if (span > 0xC000u)
            return -1;
        n = add_write_range(out, max, n, r->destination_0x0C, span);
    }
    return n;
}

int geometry_writes_camera_ring_update(GuestRange *out, int max)
{
    const uint32_t rig = g_ecx + offsetof(CameraRingOwner, rig_0x24);
    int n = camera_ring_orient_writes(out, max, 0, rig);
    if (n < 0)
        return -1;
    return camera_ring_camera_writes(out, max, n, rig);
}

/* 0x0008DC30: rotate the two floats at self (the pair at +0x00 and +0x04) by
 * the angle: new_x = c*x - s*r, new_r = s*x + c*r, with c the fast cosine
 * (float-rounded, and also left in the caller's argument slot, kept) and s the
 * fast sine (kept at register width). The callees stay lifted. */
#define ROTATE_COS_VA 0x000D4420u
#define ROTATE_SIN_VA 0x000D44D0u

static void vector2_rotate(uint32_t self, uint32_t angle, uint32_t cos_slot)
{
    const uint32_t x_at = self, r_at = self + 4u;
    float c;
    double s, x, r;
    guest_call_raw(ROTATE_COS_VA, 0u, 0u, 1u, &angle);
    c = (float)guest_pop_st0();
    GUEST_U32(cos_slot) = angle_bits(c);
    guest_call_raw(ROTATE_SIN_VA, 0u, 0u, 1u, &angle);
    s = guest_pop_st0();
    x = (double)*GUEST(const float, x_at);
    r = (double)*GUEST(const float, r_at);
    *GUEST(float, x_at) = (float)x87_sub(x87_mul((double)c, x), x87_mul(s, r));
    *GUEST(float, r_at) = (float)x87_add(x87_mul(s, x), x87_mul((double)c, r));
}

/* thiscall, one stack argument; ret 4. */
void geometry_glue_vector2_rotate(void)
{
    const uint32_t entry = g_esp;
    const uint32_t self = g_ecx;
    const uint32_t angle = guest_arg(0);
    g_esp = entry - 0x10u;
    vector2_rotate(self, angle, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

int geometry_writes_vector2_rotate(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 8u);
    return add_write_range(out, max, n, g_esp + 4u, 4u);   /* the cosine slot */
}

/* 0x0011A9A0: move a group to a point: the group keeps the point (a float4: position and
 * scale) at +0xB4 and passes it on to each holder it has, which places its own items
 * there (place_list_items). The count and the array are re-read for each holder. */
typedef struct {
    uint8_t  unknown_0x00[0xB4];
    uint32_t point[4];           /* +0xB4  float4 as bits */
    uint8_t  unknown_0xC4[4];
    int32_t  holder_count;       /* +0xC8 */
    uint8_t  unknown_0xCC[4];
    uint32_t holders;            /* +0xD0  guest address of PlacementHolder *[holder_count] */
} PlacementGroup;
_Static_assert(offsetof(PlacementGroup, point) == 0xB4, "PlacementGroup layout");
_Static_assert(offsetof(PlacementGroup, holder_count) == 0xC8, "PlacementGroup layout");
_Static_assert(offsetof(PlacementGroup, holders) == 0xD0, "PlacementGroup layout");

/* Returns the number of holders. */
static int32_t placement_group_move(PlacementGroup *g, uint32_t point_va)
{
    const uint32_t *point = GUEST(const uint32_t, point_va);
    for (int i = 0; i < 4; i++)
        g->point[i] = point[i];
    for (int32_t i = 0; i < g->holder_count; i++) {
        uint32_t holder_va = GUEST(const uint32_t, g->holders)[i];
        place_list_items(GUEST(PlacementHolder, holder_va), point, point_va);
    }
    return g->holder_count;
}

/* thiscall, (point by pointer); eax = the holder count */
void geometry_glue_placement_group_move(void)
{
    g_eax = (uint32_t)placement_group_move(GUEST(PlacementGroup, g_ecx), guest_arg(0));
    guest_return(4);
}

/* what placing one holder's items writes: its point and cursor, and each item's target
 * from the target's point on */
static int placement_holder_ranges(GuestRange *out, int max, int n, uint32_t holder_va)
{
    uint32_t node_va = GUEST(const PlacementHolder, holder_va)->list_head_va;
    n = add_write_range(out, max, n, holder_va + (uint32_t)offsetof(PlacementHolder, point),
                        sizeof(PlacementHolder) - offsetof(PlacementHolder, point));
    while (node_va && n >= 0) {
        const ListNode *node = GUEST(const ListNode, node_va);
        if (node->item_va)
            n = add_write_range(out, max, n,
                                GUEST(const PlaceableItem, node->item_va)->target_va
                                    + (uint32_t)offsetof(PlaceableTarget, point),
                                sizeof(PlaceableTarget) - offsetof(PlaceableTarget, point));
        node_va = node->next_va;
    }
    return n;
}

/* the group's point, and every holder's items; -1 past the harness's ranges */
int geometry_writes_placement_group_move(GuestRange *out, int max)
{
    const PlacementGroup *g = GUEST(const PlacementGroup, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(PlacementGroup, point), sizeof g->point);
    for (int32_t i = 0; i < g->holder_count && n >= 0; i++)
        n = placement_holder_ranges(out, max, n, GUEST(const uint32_t, g->holders)[i]);
    return n;
}

/* 0x000ADEF0 (a method of the vtable at 0x002304A8): something passes by: push every stalk of
 * the patch that is within 1 of a point half a unit above it. Returns the number of stalks. */
#define STALK_PUSH_FROM_VA 0x000AD970u   /* thiscall (point, radius) */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t stalks[24];         /* +0x30  Stalk * */
    int32_t  count;              /* +0x90 */
} StalkPatch;
_Static_assert(offsetof(StalkPatch, count) == 0x90, "StalkPatch layout");

static int32_t stalks_push_from(const StalkPatch *patch, const float at[3], uint32_t point_va)
{
    const uint32_t arguments[2] = { point_va, angle_bits(1.0f) };
    float *point = GUEST(float, point_va);

    point[0] = at[0];
    point[1] = at[1];
    point[2] = (float)x87_add(at[2], *GUEST(const float, GAME_FLOAT_HALF_VA));
    for (int32_t i = 0; i < patch->count; i++)
        guest_thiscall(STALK_PUSH_FROM_VA, patch->stalks[i], 2, arguments);
    return patch->count;
}

/* thiscall (point, two unused); the raised point is a local just under the return address */
void geometry_glue_stalks_push_from(void)
{
    const uint32_t entry = g_esp, at = guest_arg(0), point = entry - 3u * (uint32_t)sizeof(float);
    g_esp = point - 12u;
    g_eax = (uint32_t)stalks_push_from(GUEST(const StalkPatch, g_ecx), GUEST(const float, at), point);
    g_esp = entry;
    guest_return(12);
}

int geometry_writes_stalks_push_from(GuestRange *out, int max)
{
    const StalkPatch *patch = GUEST(const StalkPatch, g_ecx);
    int n = 0;
    for (int32_t i = 0; i < patch->count && n >= 0; i++) {
        n = add_write_range(out, max, n, patch->stalks[i] + (uint32_t)offsetof(Stalk, velocity), 2u * sizeof(float));
        n = add_write_range(out, max, n, patch->stalks[i] + (uint32_t)offsetof(Stalk, direction), 3u * sizeof(float));
    }
    return n;
}

/* ---- a swarm of insects ----
 * Up to a few at a time, flying round the place their swarm hovers at; each does one thing until
 * its timer runs out. Drawn by 0x000AB6E0 as two flapping quads; "insect" is a guess from that. */
enum {
    INSECT_WANDERS = 0,          /* to random points about the swarm's place */
    INSECT_FOLLOWS = 1,          /* another insect that wanders */
    INSECT_CIRCLES = 2,          /* what the swarm is drawn to */
    INSECT_COMES   = 3,          /* at the eye the effects are drawn for */
    INSECT_LANDS   = 4,          /* there: it stays on it */
};
typedef struct {
    float    position[3];        /* +0x00 */
    float    heading[3];         /* +0x0C  unit length */
    float    target[3];          /* +0x18 */
    float    timer;              /* +0x24  seconds until it picks something else to do */
    float    speed;              /* +0x28  up to 1; 0 again at every new target */
    uint8_t  unknown_0x2C[0x0C];
    float    grown;              /* +0x38  0 to 1, for its first two seconds */
    uint32_t followed;           /* +0x3C  Insect *, or 0 */
    uint32_t state;              /* +0x40  INSECT_... */
} Insect;
_Static_assert(offsetof(Insect, timer) == 0x24, "Insect layout");
_Static_assert(offsetof(Insect, grown) == 0x38, "Insect layout");
_Static_assert(sizeof(Insect) == 0x44, "Insect layout");

typedef struct {
    uint32_t unknown_0x00;
    float    place[3];           /* +0x04  the middle of the swarm (with a spread after it) */
    uint8_t  unknown_0x10[0x34];
    float    lure[3];            /* +0x44 */
    uint8_t  leave_the_eye;      /* +0x50  not 0: none may come at the eye */
} Swarm;
_Static_assert(offsetof(Swarm, lure) == 0x44, "Swarm layout");
_Static_assert(offsetof(Swarm, leave_the_eye) == 0x50, "Swarm layout");

#define EFFECTS_VIEW_PTR_VA     0x00270900u
typedef struct { uint8_t unknown_0x00[0x2C]; float eye[3]; } EffectsEye;            /* +0x2C */
_Static_assert(offsetof(EffectsEye, eye) == 0x2C, "EffectsEye layout");

#define INSECT_RNG_VA           0x00278A58u
#define INSECT_RNG_UNIT_VA      0x000D42C0u   /* thiscall; 0 to 1 on the x87 */
#define INSECT_RNG_BELOW_VA     0x000D4290u   /* thiscall (bound) */
#define INSECT_NEW_TARGET_VA    0x000AB910u   /* thiscall (swarm): a random target, speed 0 */
#define INSECT_PICK_OTHER_VA    0x000AB690u   /* thiscall on the swarm (this one) */
#define INSECT_LERP_VA          0x000B0D20u   /* (a, b, t), on the x87 */
#define INSECT_LERP3_VA         0x000B0D40u   /* registers: out, a; (b, t); returns out */
#define INSECT_UNIT2_VA         0x000D4FD0u   /* ecx = v, x and y, in place */
#define INSECT_WANDER_SHARE_VA  0x00226300u   /* 0.6 */
#define INSECT_LURE_SQ_VA       0x00230400u   /* 49: 7 units */
#define INSECT_LANDED_SQ_VA     0x002303FCu   /* 0.0025 */
#define INSECT_NEAR_SQ_VA       0x00228ED8u   /* 0.25, also the speed it circles at */
#define INSECT_CIRCLE_VA        0x002289F8u   /* 6 */
#define INSECT_STEP_VA          0x002262F8u   /* 0.1 */
#define INSECT_SHAKE_VA         0x0024AEFCu   /* 0.05, in writable data */
#define INSECT_SHAKE_UP_VA      0x0024AEF8u   /* 0.1, the same */
#define INSECT_TURN             0.01f
#define INSECT_CLIMB            0.001f

/* the original's locals, at its own addresses */
typedef struct { uint8_t unknown_0x00[0x10]; float scratch[3]; float gap[3]; } InsectFrame;
_Static_assert(sizeof(InsectFrame) == 0x28, "InsectFrame layout");
#define INSECT_SCRATCH(frame_va) ((frame_va) + (uint32_t)offsetof(InsectFrame, scratch))
#define INSECT_GAP(frame_va)     ((frame_va) + (uint32_t)offsetof(InsectFrame, gap))

static float insect_tuning(uint32_t va) { return *GUEST(const float, va); }
static double insect_random(void) { return geometry_call_st0(INSECT_RNG_UNIT_VA, INSECT_RNG_VA, 0, NULL); }

/* a - b in the scratch vector at `out`, and its length squared */
static double insect_gap_sq(uint32_t out, const float a[3], uint32_t b_va)
{
    memcpy(GUEST(float, out), a, 3u * sizeof(float));
    guest_call(STALK_SUB_VA, out, out, 1, &b_va);
    return geometry_call_st0(STALK_LENGTH_SQ_VA, out, 0, NULL);
}

/* What to do next: wander, six times in ten; else any of the four, or only the first two while
 * what the swarm is drawn to is 7 or more from its place. */
static uint32_t insect_choose(uint32_t swarm_va, uint32_t frame_va)
{
    const Swarm *swarm = GUEST(const Swarm, swarm_va);
    uint32_t choices;

    if (insect_random() < insect_tuning(INSECT_WANDER_SHARE_VA))
        return INSECT_WANDERS;
    choices = insect_gap_sq(INSECT_SCRATCH(frame_va), swarm->place, swarm_va + (uint32_t)offsetof(Swarm, lure))
        < insect_tuning(INSECT_LURE_SQ_VA) ? 4 : 2;
    return guest_thiscall(INSECT_RNG_BELOW_VA, INSECT_RNG_VA, 1, &choices);
}

/* Start on it, for a random time: 3 to 4 seconds wandering, 5 to 7 following or circling, 6 to 8
 * coming. With nobody to follow it wanders, but keeps the timer that ran out (kept): it chooses
 * again next frame. */
static void insect_begin(uint32_t insect_va, uint32_t swarm_va, uint32_t frame_va)
{
    Insect *insect = GUEST(Insect, insect_va);
    double unit;

    insect->state = insect_choose(swarm_va, frame_va);
    insect->speed = 0.0f;
    if (insect->state == INSECT_WANDERS) {
        guest_thiscall(INSECT_NEW_TARGET_VA, insect_va, 1, &swarm_va);
        insect->timer = (float)x87_add(insect_random(), 3.0);
        return;
    }
    if (insect->state == INSECT_FOLLOWS) {
        insect->followed = guest_thiscall(INSECT_PICK_OTHER_VA, swarm_va, 1, &insect_va);
        if (!insect->followed || GUEST(const Insect, insect->followed)->state != INSECT_WANDERS) {
            insect->state = INSECT_WANDERS;
            return;
        }
    }
    if (insect->state > INSECT_COMES)
        return;
    unit = insect_random();
    insect->timer = (float)x87_add(x87_add(unit, unit), insect->state == INSECT_COMES ? 6.0 : 5.0);
}

/* A wandering insect that gets there takes a new target. One that comes at the eye goes on doing
 * so within 7 of it and while the swarm allows it. */
static void insect_reconsider(uint32_t insect_va, uint32_t swarm_va, float gap_sq)
{
    Insect *insect = GUEST(Insect, insect_va);

    if (insect->state == INSECT_WANDERS && gap_sq < insect_tuning(INSECT_NEAR_SQ_VA))
        guest_thiscall(INSECT_NEW_TARGET_VA, insect_va, 1, &swarm_va);
    if (insect->state != INSECT_COMES && insect->state != INSECT_LANDS)
        return;
    if (!GUEST(const Swarm, swarm_va)->leave_the_eye && !(gap_sq > insect_tuning(INSECT_LURE_SQ_VA))) {
        memcpy(insect->target, GUEST(const EffectsEye, GUEST_U32(EFFECTS_VIEW_PTR_VA))->eye, sizeof insect->target);
    } else {
        insect->state = INSECT_WANDERS;
        insect->timer = 2.0f;
        guest_thiscall(INSECT_NEW_TARGET_VA, insect_va, 1, &swarm_va);
    }
}

/* Where the followed insect is, or for a circling one, 6 to the side of the lure as seen from the
 * insect, at a quarter of the speed: (dx, dy) being the unit vector towards it,
 *     target = lure + (dy, -dx) x 6 */
static void insect_aim(Insect *insect, const Swarm *swarm, uint32_t frame_va)
{
    const uint32_t towards_va = INSECT_SCRATCH(frame_va);
    const float radius = insect_tuning(INSECT_CIRCLE_VA), most = insect_tuning(INSECT_NEAR_SQ_VA);
    float *towards = GUEST(float, towards_va);

    if (insect->state == INSECT_FOLLOWS)
        memcpy(insect->target, GUEST(const Insect, insect->followed)->position, sizeof insect->target);
    if (insect->state != INSECT_CIRCLES)
        return;
    memcpy(insect->target, swarm->lure, sizeof insect->target);
    towards[0] = (float)x87_sub(insect->target[0], insect->position[0]);
    towards[1] = (float)x87_sub(insect->target[1], insect->position[1]);
    guest_thiscall(INSECT_UNIT2_VA, towards_va, 0, NULL);
    insect->target[0] = (float)x87_add(x87_mul(towards[1], radius), insect->target[0]);
    insect->target[1] = (float)x87_sub(insect->target[1], x87_mul(towards[0], radius));
    if (insect->speed > most)
        insect->speed = most;
}

/* A step of speed x 0.1 of the way to the target (whatever the frame's length: kept), then a
 * random shake, unless it is coming and nearly there. The heading turns slowly after it. */
static void insect_move(uint32_t insect_va, uint32_t frame_va, float gap_sq)
{
    Insect *insect = GUEST(Insect, insect_va);
    const uint32_t step[2] = { insect_va + (uint32_t)offsetof(Insect, target),
                               angle_bits((float)x87_mul(insect->speed, insect_tuning(INSECT_STEP_VA))) };
    const uint32_t moved = guest_call(INSECT_LERP3_VA, INSECT_SCRATCH(frame_va), insect_va, 2, step);

    memcpy(insect->position, GUEST(const float, moved), sizeof insect->position);
    if (insect->state != INSECT_COMES || gap_sq > insect_tuning(INSECT_NEAR_SQ_VA))
        for (int i = 0; i < 3; i++) {
            const double shake = x87_sub(insect_random(), insect_tuning(GAME_FLOAT_HALF_VA));
            insect->position[i] = (float)x87_add(
                x87_mul(shake, insect_tuning(i == 2 ? INSECT_SHAKE_UP_VA : INSECT_SHAKE_VA)), insect->position[i]);
        }
    for (int i = 0; i < 2; i++) {
        const uint32_t turn[3] = { angle_bits(insect->heading[i]),
                                   angle_bits((float)x87_sub(insect->target[i], insect->position[i])),
                                   angle_bits(INSECT_TURN) };
        insect->heading[i] = (float)geometry_call_st0(INSECT_LERP_VA, 0, 3, turn);
    }
    insect->heading[2] = INSECT_CLIMB;
    guest_thiscall(STALK_UNIT_VA, insect_va + (uint32_t)offsetof(Insect, heading), 0, NULL);
}

/* 0x000ABA40: one frame of an insect. An insect that has landed just stays at its target, which
 * is the eye; the place it comes to is a single point, so with two eyes it has to be one that
 * both agree on. */
static void insect_update(uint32_t insect_va, float *step_slot, uint32_t swarm_va, uint32_t frame_va)
{
    Insect *insect = GUEST(Insect, insect_va);
    const float step = *step_slot, one = insect_tuning(GAME_FLOAT_1_VA);
    const double grown = x87_add(x87_mul(step, insect_tuning(GAME_FLOAT_HALF_VA)), insect->grown);
    double left, speed;
    float gap_sq;

    insect->grown = grown > one ? one : (float)grown;
    speed = x87_add(step, insect->speed);
    insect->speed = speed > one ? one : (float)speed;
    left = x87_sub(insect->timer, step);
    insect->timer = (float)left;
    if (left < 0.0)
        insect_begin(insect_va, swarm_va, frame_va);

    gap_sq = (float)insect_gap_sq(INSECT_GAP(frame_va), insect->position, insect_va + (uint32_t)offsetof(Insect, target));
    *step_slot = gap_sq;                     /* the original keeps it in its own argument */
    insect_reconsider(insect_va, swarm_va, gap_sq);
    if (insect->state == INSECT_COMES && gap_sq < insect_tuning(INSECT_LANDED_SQ_VA))
        insect->state = INSECT_LANDS;
    insect_aim(insect, GUEST(const Swarm, swarm_va), frame_va);
    if (insect->state == INSECT_LANDS)
        memcpy(insect->position, insect->target, sizeof insect->position);
    else
        insect_move(insect_va, frame_va, gap_sq);
}

/* thiscall (step in seconds, swarm); no result */
void geometry_glue_insect_update(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(InsectFrame), swarm = guest_arg(1);
    g_esp = frame;
    insect_update(g_ecx, GUEST(float, entry + 4u), swarm, frame);
    g_esp = entry;
    guest_return(8);
}

int geometry_writes_insect_update(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Insect));
    n = add_write_range(out, max, n, INSECT_RNG_VA, sizeof(uint32_t));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(float));
}

/* 0x000ABDE0 (slot +0x0C of the vtable 0x002303CC): one frame of a swarm: the wings beat on, a swarm that is
 * not full yet gets one more insect out of the pool of twenty, if there is one, each insect is moved on, and
 * last the swarm's own fading. */
#define INSECT_BEGINS_VA      0x000AB800u    /* thiscall (swarm); not readable yet */
#define INSECT_UPDATE_VA      0x000ABA40u    /* thiscall (step, swarm): insect_update */
#define SWARM_FADE_VA         0x000B0BF0u    /* thiscall (step): ramp_28 */
#define WING_BEAT_RATE_VA     0x0024AF00u    /* 30.0f */
#define INSECT_POOL_VA        0x00266220u
enum { SWARM_INSECTS = 3, INSECT_POOL_SIZE = 20 };
typedef struct { uint32_t insect[INSECT_POOL_SIZE]; uint32_t count; } InsectPool;        /* those not in use */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t insect[SWARM_INSECTS];          /* +0x30  Insect *[] */
    int32_t  count;              /* +0x3C */
    float    wing_beat;          /* +0x40 */
} SwarmMembers;                  /* the same object as Swarm */
_Static_assert(offsetof(SwarmMembers, count) == 0x3C, "SwarmMembers layout");
_Static_assert(offsetof(InsectPool, count) == 0x50, "InsectPool layout");

static uint32_t insect_pool_take(InsectPool *pool)
{
    return pool->count ? pool->insect[--pool->count] : 0;
}

static void swarm_update(uint32_t swarm_va, float step)
{
    SwarmMembers *swarm = GUEST(SwarmMembers, swarm_va);
    const uint32_t args[2] = { angle_bits(step), swarm_va };
    swarm->wing_beat = (float)x87_add(x87_mul(insect_tuning(WING_BEAT_RATE_VA), step), swarm->wing_beat);
    if (swarm->count < SWARM_INSECTS) {
        const uint32_t insect = insect_pool_take(GUEST(InsectPool, INSECT_POOL_VA));
        swarm->insect[swarm->count] = insect;
        if (insect) {
            guest_thiscall(INSECT_BEGINS_VA, insect, 1, &swarm_va);
            swarm->count++;
        }
    }
    for (int32_t i = 0; i < swarm->count; i++)
        guest_thiscall(INSECT_UPDATE_VA, swarm->insect[i], 2, args);
    guest_thiscall(SWARM_FADE_VA, swarm_va, 1, args);
}

/* thiscall (step in seconds); ret 4; three saved registers, a fourth round the loop; no result. Insects that
 * begin and pick what to do next by chance: objects_writes_decline. */
void geometry_glue_swarm_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    swarm_update(g_ecx, *GUEST(const float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x000ADC80 (slot +0x0C of the vtable 0x00230490): one frame of a patch of stalks, built as the swarm above: the slow
 * swing goes on, sin(time) and cos(0.3 time) times 2 dt; a patch that is not full yet gets one more stalk out of the pool
 * of a hundred, if there is one; each is moved on; and last the patch's own fading. */
#define STALK_SIN_VA          0x000D44D0u    /* (angle) -> ST0 */
#define STALK_COS_VA          0x000D4420u    /* the same */
#define STALK_BEGINS_VA       0x000AD790u    /* thiscall (patch); not readable yet */
#define STALK_UPDATE_VA       0x000ADA70u    /* thiscall (step, patch): stalk_step */
#define STALK_SWING_VA        0x0024AFB8u    /* 2.0f, in writable data */
#define STALK_SLOWER_VA       0x00225C40u    /* 0.3f */
#define STALK_POOL_VA         0x0026A2A0u
enum { PATCH_STALKS = 24, STALK_POOL_SIZE = 100 };
typedef struct { uint32_t stalk[STALK_POOL_SIZE]; uint32_t count; } StalkPool;           /* those not in use */
_Static_assert(offsetof(StalkPool, count) == 0x190, "StalkPool layout");
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t stalk[PATCH_STALKS];            /* +0x30  Stalk *[] */
    int32_t  count;              /* +0x90 */
    float    sway[2];            /* +0x94 */
    float    time;               /* +0x9C */
} StalkPatchState;               /* the same object as StalkPatch and StalkOwner */
_Static_assert(offsetof(StalkPatchState, count) == offsetof(StalkPatch, count), "StalkPatchState layout");
_Static_assert(offsetof(StalkPatchState, sway) == offsetof(StalkOwner, sway), "StalkPatchState layout");
_Static_assert(offsetof(StalkPatchState, time) == 0x9C, "StalkPatchState layout");

static float stalk_swing(uint32_t wave_va, float angle, float step)
{
    const uint32_t bits = angle_bits(angle);
    guest_call(wave_va, 0, 0, 1, &bits);
    return (float)x87_mul(x87_mul(guest_pop_st0(), *GUEST(const float, STALK_SWING_VA)), step);
}

static uint32_t stalk_pool_take(StalkPool *pool)
{
    return pool->count ? pool->stalk[--pool->count] : 0;
}

static void stalk_patch_update(uint32_t patch_va, float step)
{
    StalkPatchState *patch = GUEST(StalkPatchState, patch_va);
    const uint32_t args[2] = { angle_bits(step), patch_va };
    patch->time = (float)x87_add(step, patch->time);
    patch->sway[0] = stalk_swing(STALK_SIN_VA, patch->time, step);
    patch->sway[1] = stalk_swing(STALK_COS_VA, (float)x87_mul(patch->time, *GUEST(const float, STALK_SLOWER_VA)), step);
    if (patch->count < PATCH_STALKS) {
        const uint32_t stalk = stalk_pool_take(GUEST(StalkPool, STALK_POOL_VA));
        patch->stalk[patch->count] = stalk;
        if (stalk) {
            guest_thiscall(STALK_BEGINS_VA, stalk, 1, &patch_va);
            patch->count++;
        }
    }
    for (int32_t i = 0; i < patch->count; i++)
        guest_thiscall(STALK_UPDATE_VA, patch->stalk[i], 2, args);
    guest_thiscall(SWARM_FADE_VA, patch_va, 1, args);
}

/* thiscall (step in seconds); ret 4; a local and three saved registers, a fourth round the loop; the slot's caller
 * (0x000AF8C0) reads no result. Stalks that begin draw numbers by chance: objects_writes_decline. */
void geometry_glue_stalk_patch_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    stalk_patch_update(g_ecx, *GUEST(const float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x000F4380: move a rippling surface (ripple_height above) on to now. The heights are a mix of three
 * of eight fixed layers, each coming in and going out in turn: with i = 0, 1, 2
 *     weight(i) = sin((2 - i + into_step) pi/3) ^ 2                               (x87)
 *     height = layer(step) w(0) + layer(step + 1) w(1) + layer(step + 2) w(2)
 * Then each height is to be smoothed with three neighbours, but every result is stored over the
 * very first height, not its own (kept: the surface is not smoothed, and the first height ends as
 * the mean round the last corner). */
#define RIPPLE_SIN_VA    0x000D44D0u         /* (float); on the x87 */
#define RIPPLE_LAYERS_VA 0x00283908u         /* float[8][16][16] */
#define RIPPLE_THIRD_VA  0x00234EFCu         /* pi/3 */
#define RIPPLE_MEAN_VA   0x00228ED8u         /* 0.25f */
enum { RIPPLE_LAYERS = 8, RIPPLE_MIXED = 3, RIPPLE_CELLS = RIPPLE_SIZE * RIPPLE_SIZE };

static float ripple_weight(int age, float into_step)
{
    const float angle = (float)x87_mul(x87_add((double)age, into_step), *GUEST(const float, RIPPLE_THIRD_VA));
    const uint32_t bits = angle_bits(angle);
    const double s = geometry_call_st0(RIPPLE_SIN_VA, bits, 1, &bits);
    return (float)x87_mul(s, s);
}

static void ripple_first_height_smooth(float *height)
{
    const float mean = *GUEST(const float, RIPPLE_MEAN_VA);
    for (int row = 0; row < RIPPLE_SIZE; row++) {
        const float *here = &height[row * RIPPLE_SIZE], *below = &height[(row + 1) % RIPPLE_SIZE * RIPPLE_SIZE];
        for (int col = 0; col < RIPPLE_SIZE; col++) {
            const int next = (col + 1) % RIPPLE_SIZE;
            height[0] = (((here[next] + below[next]) + below[col]) + here[col]) * mean;
        }
    }
}

static void ripple_update(RippleSurface *surface)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float *layer[RIPPLE_MIXED];
    float weight[RIPPLE_MIXED];
    float *height;

    while (surface->into_step > one) {
        surface->step++;
        surface->into_step = surface->into_step - one;
    }
    for (int i = 0; i < RIPPLE_MIXED; i++) {
        weight[i] = ripple_weight(RIPPLE_MIXED - 1 - i, surface->into_step);
        layer[i] = &GUEST(const float, RIPPLE_LAYERS_VA)[(surface->step + (uint32_t)i) % RIPPLE_LAYERS * RIPPLE_CELLS];
    }
    height = &surface->height[surface->frame][0][0];
    for (int i = 0; i < RIPPLE_CELLS; i++)
        height[i] = (layer[0][i] * weight[0] + layer[1][i] * weight[1]) + layer[2][i] * weight[2];
    ripple_first_height_smooth(height);
}

/* thiscall, no arguments; plain ret; neither caller (0x000ECD20, 0x000F4980) uses a result */
void geometry_glue_ripple_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x38u;
    ripple_update(GUEST(RippleSurface, g_ecx));
    g_esp = entry;
    guest_return(0);
}

int geometry_writes_ripple_update(GuestRange *out, int max)
{
    const RippleSurface *surface = GUEST(const RippleSurface, g_ecx);
    const uint32_t grid = (uint32_t)sizeof surface->height[0];
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(RippleSurface, step), 2 * sizeof(uint32_t));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(RippleSurface, height) + surface->frame * grid, grid);
}

/* 0x0005F840: work out a flat screen in the world from the box it is fixed to: the box is carried
 * by its node and by the matrix given, and the screen's place is
 *     box centre + x axis * (half width * -0.5)
 * with the box's x and y axes beside it and its half width and height. Nothing while it is off. */
#define MATRIX_MULTIPLY_VA     0x000D6480u   /* ecx = out, edx = a; (b): mat4_multiply_to_this */
#define BOX_TRANSFORM_VA       0x000D6DA0u   /* ecx = out, edx = box; (matrix): oriented_box_transform */
#define BOX_AXIS_VA            0x000D7900u   /* ecx = out, edx = vector; (box): mat3_transpose_mul */
#define VECTOR_ADD_SCALED_VA   0x000D4B10u   /* ecx = v, edx = a; (s): v += a * s */
#define SCREEN_SHIFT_VA        0x002262FCu   /* -0.5f */
typedef struct { uint32_t x, y, z; } ScreenVector;                       /* three floats, moved as bits */
typedef struct {
    uint32_t     node;           /* +0x00  its matrix is at +0x50 */
    uint32_t     shape;          /* +0x04  its OrientedBox is at +0x08 */
    ScreenVector place;          /* +0x08 */
    ScreenVector axis_x, axis_y; /* +0x14, +0x20 */
    uint32_t     half_width, half_height;   /* +0x2C, +0x30 */
    uint8_t      is_on;          /* +0x34 */
} BoxScreen;
_Static_assert(offsetof(BoxScreen, half_width) == 0x2C, "BoxScreen layout");
_Static_assert(offsetof(BoxScreen, is_on) == 0x34, "BoxScreen layout");
typedef struct { uint8_t unknown_0x00[0x50]; float matrix[16]; } ScreenNode;
typedef struct { uint8_t unknown_0x00[8]; OrientedBox box; } ScreenShape;
_Static_assert(offsetof(ScreenShape, box) == 0x08, "ScreenShape layout");
/* the locals the callees are given; the frame is aligned to 16 bytes */
typedef struct {
    float       axis[3];         /* +0x18 of the original's frame */
    OrientedBox box;             /* +0x24 */
    float       matrix[16];      /* +0x60 */
} BoxScreenFrame;
_Static_assert(offsetof(BoxScreenFrame, box) == 0x0C, "BoxScreenFrame layout");
_Static_assert(offsetof(BoxScreenFrame, matrix) == 0x48, "BoxScreenFrame layout");

static void box_screen_axis(uint32_t frame_va, uint32_t out, float x, float y)
{
    const uint32_t box = frame_va + (uint32_t)offsetof(BoxScreenFrame, box);
    float *axis = GUEST(BoxScreenFrame, frame_va)->axis;
    axis[0] = x;
    axis[1] = y;
    axis[2] = 0.0f;
    guest_call(BOX_AXIS_VA, out, frame_va + (uint32_t)offsetof(BoxScreenFrame, axis), 1, &box);
}

static void box_screen_place(uint32_t screen_va, uint32_t matrix, uint32_t frame_va)
{
    BoxScreen *screen = GUEST(BoxScreen, screen_va);
    const OrientedBox *box = &GUEST(const BoxScreenFrame, frame_va)->box;
    if (!screen->is_on)
        return;
    const uint32_t node_matrix = screen->node + (uint32_t)offsetof(ScreenNode, matrix);
    const uint32_t carried = frame_va + (uint32_t)offsetof(BoxScreenFrame, matrix);
    guest_call(MATRIX_MULTIPLY_VA, carried, matrix, 1, &node_matrix);
    guest_call(BOX_TRANSFORM_VA, frame_va + (uint32_t)offsetof(BoxScreenFrame, box),
               screen->shape + (uint32_t)offsetof(ScreenShape, box), 1, &carried);
    screen->place = (ScreenVector){ box->row[0].centre, box->row[1].centre, box->row[2].centre };

    const uint32_t axis_x = screen_va + (uint32_t)offsetof(BoxScreen, axis_x);
    box_screen_axis(frame_va, axis_x, 1.0f, 0.0f);
    box_screen_axis(frame_va, screen_va + (uint32_t)offsetof(BoxScreen, axis_y), 0.0f, 1.0f);
    const union { float f; uint32_t bits; } shift = {
        (float)x87_mul(box->half_extent[0], *GUEST(const float, SCREEN_SHIFT_VA)) };
    guest_call(VECTOR_ADD_SCALED_VA, screen_va + (uint32_t)offsetof(BoxScreen, place), axis_x, 1, &shift.bits);
    memcpy(&screen->half_width, &box->half_extent[0], sizeof(uint32_t));
    memcpy(&screen->half_height, &box->half_extent[1], sizeof(uint32_t));
}

/* thiscall, one argument, ret 4; no result. The original saves one register, aligns the stack to
 * 16 bytes, and has 0x94 bytes of locals and three more registers below that. */
void geometry_glue_box_screen_place(void)
{
    const uint32_t entry = g_esp, matrix = guest_arg(0);
    const uint32_t bottom = ((entry - 4u) & ~15u) - 0xA0u;
    g_esp = bottom;
    box_screen_place(g_ecx, matrix, bottom + 0x18u);
    g_esp = entry;
    guest_return(4);
}

/* everything from the place to the half height, on the path that does nothing as well */
int geometry_writes_box_screen_place(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(BoxScreen, place),
                           (uint32_t)(offsetof(BoxScreen, is_on) - offsetof(BoxScreen, place)));
}

/* 0x000A95B0, 0x000A9C30: construct two objects of a player's that watch for something in boxes that go with him: no
 * handles yet, a point at the origin, no rotation, a quarter turn, and the boxes, of fixed sizes, at the origin. The first has
 * two handles and a box for each; the second twelve. */
#define WATCH_BOXES_2_VTABLE   0x002302A0u
#define WATCH_BOXES_12_VTABLE  0x002302B4u
#define WATCH_ORIGIN_VA        0x00278BECu
#define WATCH_NO_ROTATION_VA   0x002509CCu   /* 0, 0, 0, 1 */
#define WATCH_BOX_FIRST_VA     0x0024AE64u   /* 15, 40, 2 */
#define WATCH_BOX_SECOND_VA    0x0024AE58u   /* 15, 70, 5 */
#define WATCH_BOX_TWELVE_VA    0x0024AE8Cu   /* 10, 50, 20 */
#define WATCH_BOX_SET_VA       0x000D7430u   /* thiscall (rotation, centre, size) -> the box */
#define WATCH_BOX_COPY_VA      0x000D6B90u   /* thiscall (from) */
#define WATCH_QUARTER_TURN     0x3FC90FDBu   /* pi / 2 */
typedef struct { uint32_t word[3]; } WatchPoint;
typedef struct { uint32_t word[4]; } WatchRotation;
typedef struct {
    WatchPoint    point;
    WatchRotation rotation;
    uint32_t      zero_0x1C;
    uint32_t      angle;         /* a float */
    uint8_t       flag_0x24;
} WatchPlace;
typedef struct { uint32_t vtable, handles[2]; OrientedBox boxes[2]; WatchPlace place; } WatchBoxes2;             /* +0x84 */
typedef struct { uint32_t vtable, handles[12]; OrientedBox boxes[12]; WatchPlace place; } WatchBoxes12;          /* +0x304 */
_Static_assert(offsetof(WatchPlace, flag_0x24) == 0x24, "WatchPlace layout");
_Static_assert(offsetof(WatchBoxes2, boxes) == 0x0C && offsetof(WatchBoxes2, place) == 0x84, "WatchBoxes2 layout");
_Static_assert(offsetof(WatchBoxes12, boxes) == 0x34 && offsetof(WatchBoxes12, place) == 0x304, "WatchBoxes12 layout");

static void watch_place_construct(WatchPlace *p)
{
    p->point = *GUEST(const WatchPoint, WATCH_ORIGIN_VA);
    p->rotation = *GUEST(const WatchRotation, WATCH_NO_ROTATION_VA);
    p->zero_0x1C = 0;
    p->angle = WATCH_QUARTER_TURN;
    p->flag_0x24 = 0;
}

/* built in a local and copied from there */
static void watch_box_construct(uint32_t box_va, uint32_t size_va, uint32_t local_va)
{
    const uint32_t args[3] = { WATCH_NO_ROTATION_VA, WATCH_ORIGIN_VA, size_va };
    const uint32_t built = guest_thiscall(WATCH_BOX_SET_VA, local_va, 3, args);
    guest_thiscall(WATCH_BOX_COPY_VA, box_va, 1, &built);
}

static void watch_boxes2_construct(WatchBoxes2 *w, uint32_t self, uint32_t local_va)
{
    const uint32_t boxes = self + (uint32_t)offsetof(WatchBoxes2, boxes);
    w->vtable = WATCH_BOXES_2_VTABLE;
    memset(w->handles, 0, sizeof w->handles);
    watch_place_construct(&w->place);
    watch_box_construct(boxes, WATCH_BOX_FIRST_VA, local_va);
    watch_box_construct(boxes + (uint32_t)sizeof(OrientedBox), WATCH_BOX_SECOND_VA, local_va);
}

static void watch_boxes12_construct(WatchBoxes12 *w, uint32_t self, uint32_t local_va)
{
    const uint32_t boxes = self + (uint32_t)offsetof(WatchBoxes12, boxes);
    w->vtable = WATCH_BOXES_12_VTABLE;
    memset(w->handles, 0, sizeof w->handles);
    watch_place_construct(&w->place);
    for (uint32_t i = 0; i < 12; i++)
        watch_box_construct(boxes + i * (uint32_t)sizeof(OrientedBox), WATCH_BOX_TWELVE_VA, local_va);
}

/* Both: thiscall, no arguments; the local box, then one saved register or three; eax = this. */
void geometry_glue_watch_boxes2_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 0x40u;
    watch_boxes2_construct(GUEST(WatchBoxes2, self), self, entry - (uint32_t)sizeof(OrientedBox));
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

void geometry_glue_watch_boxes12_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 0x48u;
    watch_boxes12_construct(GUEST(WatchBoxes12, self), self, entry - (uint32_t)sizeof(OrientedBox));
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int geometry_writes_watch_boxes2_construct(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(WatchBoxes2)); }
int geometry_writes_watch_boxes12_construct(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(WatchBoxes12)); }

/* 0x000AF6C0: from a named place of the level (its inverse matrix and its point), where something is to stand and how large
 * it is along each axis: the lengths of the matrix's inverse's rows. A size near 2.5, 2.5, 1 is taken for the given one instead.
 * The place is then raised by the height and 0.03. */
#define PLACE_MATRIX_INVERT_VA 0x000D6110u   /* ecx = out, edx = matrix */
#define PLACE_LENGTH_VA        0x000D4E40u   /* ecx = vector -> float */
#define PLACE_SIZE_MOST_VA     0x002305F0u   /* 2.6 */
#define PLACE_SIZE_LEAST_VA    0x002305ECu   /* 2.4 */
#define PLACE_HEIGHT_MOST_VA   0x002305E8u   /* 1.1 */
#define PLACE_HEIGHT_LEAST_VA  0x0022F250u
#define PLACE_RAISED_VA        0x002305E4u   /* 0.03 */
typedef struct { float x, y, z; } PlaceVec3;
typedef struct { float matrix[4][4]; PlaceVec3 point; } NamedPlace;                  /* +0x40 */
_Static_assert(offsetof(NamedPlace, point) == 0x40, "NamedPlace layout");

static double place_row_length(uint32_t rows_va, uint32_t row)
{
    guest_call(PLACE_LENGTH_VA, rows_va + row * (uint32_t)sizeof(float[4]), 0, 0, NULL);
    return guest_pop_st0();
}

static bool place_between(double v, uint32_t least_va, uint32_t most_va)
{
    return v < *GUEST(const float, most_va) && v > *GUEST(const float, least_va);
}

/* `rows_va`: room for a matrix */
static void place_and_size(uint32_t place_va, PlaceVec3 *at, PlaceVec3 *size, const PlaceVec3 *usual, uint32_t rows_va)
{
    *at = GUEST(const NamedPlace, place_va)->point;
    guest_call(PLACE_MATRIX_INVERT_VA, rows_va, place_va, 0, NULL);
    const float z = (float)place_row_length(rows_va, 2), y = (float)place_row_length(rows_va, 1);
    const double x = place_row_length(rows_va, 0);
    *size = (PlaceVec3){ (float)x, y, z };
    if (place_between(x, PLACE_SIZE_LEAST_VA, PLACE_SIZE_MOST_VA) && place_between(y, PLACE_SIZE_LEAST_VA, PLACE_SIZE_MOST_VA)
        && place_between(z, PLACE_HEIGHT_LEAST_VA, PLACE_HEIGHT_MOST_VA))
        *size = *usual;
    at->z = (float)x87_add(x87_add(at->z, size->z), *GUEST(const float, PLACE_RAISED_VA));
}

/* ecx = the place, edx = where the point goes; (size out, usual size), ret 8. A frame aligned to 16 with the matrix at its top and
 * a saved register below; the callers read no result. */
void geometry_glue_place_and_size(void)
{
    const uint32_t entry = g_esp, aligned = (entry - 4u) & ~0xFu, size = guest_arg(0), usual = guest_arg(1);
    PlaceVec3 *at = GUEST(PlaceVec3, g_edx);
    g_esp = aligned - 0x50u;
    place_and_size(g_ecx, at, GUEST(PlaceVec3, size), GUEST(const PlaceVec3, usual), aligned - 0x40u);
    g_esp = entry;
    guest_return(8);
}

int geometry_writes_place_and_size(GuestRange *out, int max)
{
    return add_write_range(out, max, add_write_range(out, max, 0, g_edx, sizeof(PlaceVec3)), guest_arg(0), sizeof(PlaceVec3));
}

/* 0x000AD790: plant a stalk somewhere in its owner's box. The place is drawn in the box, 5 above its middle, and a ray from there down to below the middle
 * (not to below the drawn place: its lower end is the middle itself, kept) finds the ground, whose point is the base; with none found the base
 * and what is at +0x2C stay as they were. Then the stalk stands upright and still, not grown yet, with a drawn rest point near the base, way
 * to sway, size, length, and one of two looks. */
#define STALK_RNG_VA         0x00278A58u     /* the shared generator */
#define STALK_RNG_UNIT_VA    0x000D42C0u     /* thiscall () -> 0 to 1 on the x87 */
#define STALK_RNG_BELOW_VA   0x000D4290u     /* thiscall (n); al is enough here */
#define STALK_RAY_VA         0x000B1040u     /* registers: from, to; (point out, normal out, filter); al */
#define STALK_HALF_VA        0x00225C3Cu     /* 0.5f */
#define STALK_REST_SPREAD_VA 0x00228DC4u     /* 0.05f */
#define STALK_BELOW_VA       0x002269F0u     /* 10.0f */
#define STALK_SIZE_SPREAD_VA 0x00227A8Cu     /* 0.15f */
#define STALK_SIZE_LEAST_VA  0x00230454u     /* 0.35f */
#define STALK_LENGTH_SPREAD_VA 0x002279D4u   /* 0.4f */
#define STALK_LENGTH_LEAST_VA  0x00225C40u   /* 0.3f */
#define STALK_NO_FILTER      0xFFFFFFFFu
typedef struct { float x, y, z; } StalkVector;
typedef struct { uint32_t unknown_0x00; StalkVector middle; float half_x, half_y, height; } StalkBox;   /* the start of the owner, +0x04 .. +0x1C */
_Static_assert(sizeof(StalkBox) == 0x1C, "StalkBox layout");
typedef struct {                             /* the same object as Stalk */
    StalkVector rest_and_speed_x;            /* +0x00  rest x, rest y, velocity x */
    uint8_t     unknown_0x0C[0x20];
    StalkVector normal;                      /* +0x2C  of the ground */
    StalkVector sway;                        /* +0x38 */
    float       length;                      /* +0x44 */
    uint8_t     look;                        /* +0x48  0 or 1 */
    uint8_t     unknown_0x49[3];
    float       size[3];                     /* +0x4C */
    float       grown;                       /* +0x58 */
} PlantedStalk;
_Static_assert(offsetof(PlantedStalk, normal) == 0x2C && offsetof(PlantedStalk, look) == 0x48, "PlantedStalk layout");
_Static_assert(offsetof(PlantedStalk, grown) == offsetof(Stalk, grown), "PlantedStalk layout");
typedef struct { StalkVector from, offset, to; } StalkPlantFrame;    /* the original's locals */

static double stalk_draw_unit(void) { return geometry_call_st0(STALK_RNG_UNIT_VA, STALK_RNG_VA, 0, NULL); }

/* -0.5 to 0.5 */
static double stalk_draw_centred(void) { return x87_sub(stalk_draw_unit(), *GUEST(const float, STALK_HALF_VA)); }

static double stalk_twice(double v) { return x87_add(v, v); }

static void stalk_ground_find(uint32_t stalk_va, const StalkBox *box, float *y_slot, uint32_t frame_va)
{
    StalkPlantFrame *f = GUEST(StalkPlantFrame, frame_va);
    const uint32_t offset = frame_va + (uint32_t)offsetof(StalkPlantFrame, offset);
    const uint32_t hit[3] = { stalk_va + (uint32_t)offsetof(Stalk, base), stalk_va + (uint32_t)offsetof(PlantedStalk, normal), STALK_NO_FILTER };
    f->from = box->middle;
    *y_slot = (float)stalk_twice(x87_mul(stalk_draw_centred(), box->half_y));
    f->offset.x = (float)stalk_twice(x87_mul(stalk_draw_centred(), box->half_x));
    f->offset.y = *y_slot;
    f->offset.z = 5.0f;
    guest_call(STALK_ADD_VA, frame_va, frame_va, 1, &offset);
    f->to.x = box->middle.x;
    f->to.y = box->middle.y;
    f->to.z = (float)x87_sub(box->middle.z, x87_add(stalk_twice(box->height), *GUEST(const float, STALK_BELOW_VA)));
    guest_call(STALK_RAY_VA, frame_va, frame_va + (uint32_t)offsetof(StalkPlantFrame, to), 3, hit);
}

static void stalk_plant(uint32_t stalk_va, uint32_t box_va, float *y_slot, uint32_t frame_va)
{
    static const uint32_t k_looks = 2;
    Stalk *stalk = GUEST(Stalk, stalk_va);
    PlantedStalk *planted = GUEST(PlantedStalk, stalk_va);
    const float spread = *GUEST(const float, STALK_REST_SPREAD_VA);

    stalk_ground_find(stalk_va, GUEST(const StalkBox, box_va), y_slot, frame_va);
    stalk->rest[0] = (float)x87_add(x87_mul(stalk_draw_centred(), spread), stalk->base[0]);
    stalk->rest[1] = (float)x87_add(x87_mul(stalk_draw_centred(), spread), stalk->base[1]);
    for (int i = 0; i < 3; i++) {
        stalk->direction[i] = i == 2 ? 1.0f : 0.0f;
        stalk->velocity[i] = 0.0f;
    }
    planted->sway.x = (float)stalk_draw_centred();
    planted->sway.y = (float)stalk_draw_centred();
    planted->sway.z = 0.01f;
    guest_call(STALK_UNIT_VA, stalk_va + (uint32_t)offsetof(PlantedStalk, sway), 0, 0, NULL);

    const float size = (float)x87_add(x87_mul(stalk_draw_unit(), *GUEST(const float, STALK_SIZE_SPREAD_VA)), *GUEST(const float, STALK_SIZE_LEAST_VA));
    planted->size[0] = planted->size[1] = planted->size[2] = size;
    planted->grown = 0.0f;
    planted->length = (float)x87_add(x87_mul(stalk_draw_unit(), *GUEST(const float, STALK_LENGTH_SPREAD_VA)), *GUEST(const float, STALK_LENGTH_LEAST_VA));
    planted->look = (uint8_t)guest_thiscall(STALK_RNG_BELOW_VA, STALK_RNG_VA, 1, &k_looks);
}

/* thiscall (owner), ret 4; three vectors in the frame and three saved registers; the owner's argument slot is left with how far along y the place was drawn;
 * its caller reads no result. A ray through the physics world is not bounded: geometry_writes_decline. */
void geometry_glue_stalk_plant(void)
{
    const uint32_t entry = g_esp, box = guest_arg(0), frame = entry - (uint32_t)sizeof(StalkPlantFrame);
    g_esp = frame - 12u;
    stalk_plant(g_ecx, box, GUEST(float, entry + 4u), frame);
    g_esp = entry;
    guest_return(4);
}
int geometry_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* ---- a row of points laid along a curve (the object that camera_array_update, 0x00092EC0, steps) ----
 * The curve starts at the object's origin, goes off along y and comes in to the last point with half of that, all of it in `time` 1. The points 3 .. count - 4
 * are put on it, each moved off it by its own distance, in the direction its own turn about the curve gives. */
#define CURVE_FROM_CONTROLS_VA 0x000D7CD0u   /* thiscall (start, its control, the end's control, end, time): a cubic Bezier's coefficients */
#define CURVE_POINT_VA         0x000D7E20u   /* thiscall (out, time, tangent out or 0) -> out */
#define CURVE_ROTATE_VA        0x000D5D30u   /* ecx = out, edx = v, (quaternion) */
#define CURVE_ORIGIN_VA        0x00278BECu   /* the zero vector */
#define CURVE_REACH_VA         0x00228ED8u   /* 0.25f */
#define CURVE_HALF_VA          0x00225C3Cu   /* 0.5f */
enum { CURVE_FIRST_LAID = 3, CURVE_LAST_KEPT = 3, CURVE_ENDS = 5 };
typedef struct { float x, y, z; } CurveVector;
typedef struct { uint32_t turn; uint32_t unknown_0x04; uint32_t distance; } CurveOffset;       /* floats, passed on as they are */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t is_live;            /* +0x18 */
    uint32_t unknown_0x1C;
    uint32_t has_points;         /* +0x20 */
    uint32_t unknown_0x24;
    uint32_t offsets;            /* +0x28  CurveOffset[], one for each point laid */
    uint32_t unknown_0x2C;
    int32_t  count;              /* +0x30 */
    uint32_t unknown_0x34;
    uint32_t points;             /* +0x38  CurveVector[count] */
    uint32_t curve[14];          /* +0x3C  what 0x000D7CD0 fills */
    uint8_t  unknown_0x74[0x28];
    float    length;             /* +0x9C */
} CurvedRow;
_Static_assert(offsetof(CurvedRow, points) == 0x38 && offsetof(CurvedRow, curve) == 0x3C, "CurvedRow layout");
_Static_assert(offsetof(CurvedRow, length) == 0x9C, "CurvedRow layout");

/* 0x00092D10: the curve */
typedef struct { CurveVector end_control, start_control; } CurveControls;                     /* the original's locals */

static void curved_row_curve_set(uint32_t row_va, uint32_t frame_va)
{
    const uint32_t half = angle_bits(0.5f);
    const CurvedRow *row = GUEST(const CurvedRow, row_va);
    CurveControls *f = GUEST(CurveControls, frame_va);
    if (!row->is_live || !row->has_points)
        return;
    const uint32_t last = row->points + (uint32_t)(row->count - 1) * (uint32_t)sizeof(CurveVector);
    const float reach = (float)x87_mul(row->length, *GUEST(const float, CURVE_REACH_VA));
    f->start_control = (CurveVector){ 0.0f, reach, 0.0f };
    f->end_control = f->start_control;
    guest_call(STALK_ADD_VA, frame_va, frame_va, 1, &last);
    guest_call(STALK_SCALE_VA, frame_va, frame_va, 1, &half);
    const uint32_t bend[5] = { CURVE_ORIGIN_VA, frame_va + (uint32_t)offsetof(CurveControls, start_control), frame_va, last, angle_bits(1.0f) };
    guest_thiscall(CURVE_FROM_CONTROLS_VA, row_va + (uint32_t)offsetof(CurvedRow, curve), 5, bend);
}

/* thiscall, no arguments; two vectors in the frame and two saved registers; no result */
void geometry_glue_curved_row_curve_set(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(CurveControls);
    g_esp = frame - 8u;
    curved_row_curve_set(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}
int geometry_writes_curved_row_curve_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CurvedRow, curve), sizeof(uint32_t[14]));
}

/* 0x00092DB0: the points: all but three at each end. The first is half a step in, a step being 1 / (count - 5). */
typedef struct { CurveVector unit, tangent, side, point; float turn[4]; } CurveLayFrame;      /* the original's locals, from -0x40 */
_Static_assert(sizeof(CurveLayFrame) == 0x40, "CurveLayFrame size");
#define CURVE_LOCAL(frame_va, member) ((frame_va) + (uint32_t)offsetof(CurveLayFrame, member))

static void curved_row_point_lay(const CurvedRow *row, uint32_t row_va, int32_t i, float time, uint32_t frame_va)
{
    CurveLayFrame *f = GUEST(CurveLayFrame, frame_va);
    const CurveOffset *offset = &GUEST(const CurveOffset, row->offsets)[i];
    const uint32_t to = row->points + (uint32_t)(i + CURVE_FIRST_LAID) * (uint32_t)sizeof(CurveVector);
    const uint32_t at[3] = { CURVE_LOCAL(frame_va, point), angle_bits(time), CURVE_LOCAL(frame_va, tangent) }, turn = CURVE_LOCAL(frame_va, turn);
    memcpy(GUEST(uint32_t, to), GUEST(const uint32_t, guest_thiscall(CURVE_POINT_VA, row_va + (uint32_t)offsetof(CurvedRow, curve), 3, at)),
           sizeof(CurveVector));
    guest_call(SWING_QUAT_VA, turn, CURVE_LOCAL(frame_va, tangent), 1, &offset->turn);
    f->unit = (CurveVector){ 1.0f, 0.0f, 0.0f };
    guest_call(CURVE_ROTATE_VA, CURVE_LOCAL(frame_va, side), CURVE_LOCAL(frame_va, unit), 1, &turn);
    guest_call(VECTOR_ADD_SCALED_VA, to, CURVE_LOCAL(frame_va, side), 1, &offset->distance);
}

static void curved_row_points_lay(uint32_t row_va, uint32_t frame_va)
{
    const CurvedRow *row = GUEST(const CurvedRow, row_va);
    if (!row->is_live || !row->has_points)
        return;
    const double exact = x87_div(*GUEST(const float, GAME_FLOAT_1_VA), (double)(row->count - CURVE_ENDS));
    const float step = (float)exact;
    const int32_t laid = row->count - CURVE_FIRST_LAID - CURVE_LAST_KEPT;
    float time = (float)x87_mul(exact, *GUEST(const float, CURVE_HALF_VA));
    for (int32_t i = 0; i < laid; i++) {
        curved_row_point_lay(row, row_va, i, time, frame_va);
        time = (float)x87_add(time, step);
    }
}

/* thiscall, no arguments; 0x4C bytes of locals (the step, the time and the count above the vectors') and four saved registers; no result */
void geometry_glue_curved_row_points_lay(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x5Cu;
    curved_row_points_lay(g_ecx, entry - (uint32_t)sizeof(CurveLayFrame));
    g_esp = entry;
    guest_return(0);
}

/* the points laid; none: the pointer to them, which stays */
int geometry_writes_curved_row_points_lay(GuestRange *out, int max)
{
    const CurvedRow *row = GUEST(const CurvedRow, g_ecx);
    if (!row->is_live || !row->has_points || row->count <= CURVE_FIRST_LAID + CURVE_LAST_KEPT)
        return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(CurvedRow, points), 4u);
    return add_write_range(out, max, 0, row->points + CURVE_FIRST_LAID * (uint32_t)sizeof(CurveVector),
                           (uint32_t)(row->count - CURVE_FIRST_LAID - CURVE_LAST_KEPT) * (uint32_t)sizeof(CurveVector));
}
