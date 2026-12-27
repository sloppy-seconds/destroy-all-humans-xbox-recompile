/*
 * Scalar and 3-vector maths: the small helpers the whole game leans on
 * (each is called from 40-130 places).
 *
 * Two kinds of floating point live side by side here, and a faithful version
 * must keep each one's rounding:
 *   - SSE (movss/addss/mulss): IEEE single precision, every result a float.
 *     Plain C float arithmetic reproduces it exactly (this file is built
 *     without FMA contraction, like the generated code).
 *   - x87 (fld/fmul/faddp): the value lives in an 80-bit register, but the
 *     title runs with the precision control set to single (D3D does that), so
 *     each operation rounds to a 24-bit mantissa. x87_round() does exactly what
 *     the generated code's RECOMP_FP_PC does, so the readable code rounds after
 *     every operation the original performs, in the original's order.
 *
 * Conventions: the vector routines are __fastcall -- ecx and edx carry the
 * first two (pointer) arguments, anything else is on the stack and popped by
 * the callee. The scalar ones are __stdcall. Float results come back in ST0.
 */
#include "readable.h"
#include "types/anim.h"
#include "types/resources.h"

#include <math.h>
#include <stdbool.h>
#include <string.h>

typedef struct { float x, y, z; } Vec3;

/* ---------------------------------------------------------------- scalars */

/* 0x000D4160: sqrt of a float, at the x87's working precision. */
static double scalar_sqrt(float v)
{
    return x87_round(sqrt((double)v));
}

/* 0x000D4170: numerator / sqrt(v) -- in practice 1/sqrt for normalising.
 * v == 0 returns 1048576.0 (2^20) instead of dividing by zero. NaN is not
 * "equal to zero", so it takes the division path, as in the original
 * (ucomiss + lahf + test ah,0x44 + jp: only an ordered equal skips it). */
static double scalar_div_sqrt(float numerator, float v)
{
    if (v == 0.0f)
        return 1048576.0;
    return x87_round((double)numerator / scalar_sqrt(v));
}

/* 0x000D41A0: |v|. fabs is exact, so no rounding step. */
static double scalar_abs(float v)
{
    return fabs((double)v);
}

/* The cosine table: 33 floats, cos(k * pi/64) for k = 0..32 (a quarter
 * wave), in the title's data section. Read in place, never copied, so the
 * readable version sees exactly the table the game filled in. */
#define COS_TABLE_VA 0x00278B60u
#define STEPS_PER_RADIAN 20.3718318939209f     /* 64/pi as stored, 0x41A2F983 */
#define HALF_PI 1.5707963705062866f            /* pi/2 as stored, 0x3FC90FDB */

/* cvttss2si: truncate toward zero; out of range (and NaN) gives INT32_MIN. */
static int32_t truncate_to_int(float v)
{
    if (!(v > -2147483648.0f && v < 2147483648.0f))
        return INT32_MIN;
    return (int32_t)v;
}

/* 0x000D4420: cos(angle) by linear interpolation in a 128-step-per-turn
 * table. The angle is measured in steps of pi/64; bits 0-4 of the step pick
 * the place in a quarter wave, bit 5 says the quarter runs backwards through
 * the table, and the result is negative when bits 5 and 6 differ (the second
 * and third quarters, where cosine is negative). Single precision throughout.
 *
 * The original keeps the result in its own stack argument before loading it
 * onto the x87 stack; *arg_slot receives it the same way. */
static float fast_cos(float angle, float *arg_slot)
{
    const float *table = GUEST(const float, COS_TABLE_VA);
    float steps = angle * STEPS_PER_RADIAN;
    float magnitude = (0.0f > steps) ? 0.0f - steps : steps;
    int32_t step = truncate_to_int(magnitude);
    float frac = magnitude - (float)step;
    float rest = 1.0f - frac;
    uint32_t within = (uint32_t)step & 31u;
    float a, b, value;

    if (step & 32) {                         /* this quarter mirrors the table */
        uint32_t k = 32u - within;           /* 1..32 */
        a = table[k - 1] * frac;
        b = rest * table[k];
    } else {
        a = table[within] * rest;
        b = table[within + 1] * frac;
    }
    value = a + b;
    if (((step >> 1) ^ step) & 32)           /* bit 5 != bit 6 */
        value = 0.0f - value;
    *arg_slot = value;
    return value;
}

/* 0x000D44D0: sin(angle) = cos(angle - pi/2), the subtraction in single
 * precision. */
static float fast_sin(float angle)
{
    float scratch;
    return fast_cos(angle - HALF_PI, &scratch);
}

/* 0x000B40B4: cdecl (out, value), callee pops both stack arguments and
 * returns out. value == 0xFFFFFFFF
 * returns 0 and writes nothing; otherwise stores the negated 64-bit product
 * -(value * 10000) at out (little-endian int64) and returns out. The lifted
 * stores the product twice; the first pair is dead (overwritten with no read
 * in between), so only the final negated pair is kept here. */
static uint32_t scalar_neg_scaled_i64(uint32_t out, uint32_t value)
{
    if (value == 0xFFFFFFFFu)
        return 0;
    uint64_t product = (uint64_t)value * 10000u;
    int64_t neg = -(int64_t)product;
    uint32_t lo = (uint32_t)neg;
    uint32_t hi_at = out + 4u;
    uint32_t hi = (uint32_t)((uint64_t)neg >> 32);
    *GUEST(uint32_t, out) = lo;
    *GUEST(uint32_t, hi_at) = hi;
    return out;
}

/* ---------------------------------------------------------------- vectors */

/* 0x000D4770: out = a + b (SSE). */
static void vec3_add(Vec3 *out, const Vec3 *a, const Vec3 *b)
{
    out->x = a->x + b->x;
    out->y = a->y + b->y;
    out->z = a->z + b->z;
}

/* 0x000D4820: out = a - b (SSE). */
static void vec3_sub(Vec3 *out, const Vec3 *a, const Vec3 *b)
{
    out->x = a->x - b->x;
    out->y = a->y - b->y;
    out->z = a->z - b->z;
}

/* 0x000D4A10: out = v * s (SSE). */
static void vec3_scale(Vec3 *out, const Vec3 *v, float s)
{
    out->x = v->x * s;
    out->y = v->y * s;
    out->z = v->z * s;
}

/* 0x000D4B10: acc += v * s (SSE). All three products are formed before acc
 * is written, so acc == v works as it does in the original. */
static void vec3_add_scaled(Vec3 *acc, const Vec3 *v, float s)
{
    float px = v->x * s, py = v->y * s, pz = v->z * s;
    acc->x = acc->x + px;
    acc->y = acc->y + py;
    acc->z = acc->z + pz;
}

/* SSE x*x + y*y + z*z, summed left to right. */
static float vec3_length_sq_sse(const Vec3 *v)
{
    float xx = v->x * v->x, yy = v->y * v->y, zz = v->z * v->z;
    return (xx + yy) + zz;
}

/* 0x000D4DD0: a . b on the x87, summed z, y, x. */
static double vec3_dot(const Vec3 *a, const Vec3 *b)
{
    double sum = x87_round((double)a->z * b->z);
    sum = x87_round(sum + x87_round((double)a->y * b->y));
    sum = x87_round(sum + x87_round((double)a->x * b->x));
    return sum;
}

/* 0x000D4E40: |v|: the square in SSE, the root on the x87. */
static double vec3_length(const Vec3 *v)
{
    return scalar_sqrt(vec3_length_sq_sse(v));
}

/* 0x000D4EA0: |v|^2 on the x87: (x*x + y*y) + z*z. */
static double vec3_length_sq(const Vec3 *v)
{
    double sum = x87_round(x87_round((double)v->x * v->x) +
                           x87_round((double)v->y * v->y));
    return x87_round(sum + x87_round((double)v->z * v->z));
}

/* 0x000D4F40: |a - b|^2 on the x87, summed dz, dx, dy. */
static double vec3_distance_sq(const Vec3 *a, const Vec3 *b)
{
    double dx = x87_round((double)a->x - b->x);
    double dy = x87_round((double)a->y - b->y);
    double dz = x87_round((double)a->z - b->z);
    double sum = x87_round(x87_mul(dz, dz) + x87_mul(dx, dx));
    return x87_round(sum + x87_mul(dy, dy));
}

/* 0x000D5010: scale v to unit length in place. A zero vector is scaled by
 * 2^20 (see scalar_div_sqrt), i.e. stays zero. Each component is stored as a
 * float as soon as it is done. */
static void vec3_normalize(Vec3 *v)
{
    double k = scalar_div_sqrt(1.0f, vec3_length_sq_sse(v));
    v->x = (float)x87_mul(k, v->x);
    v->y = (float)x87_mul(k, v->y);
    v->z = (float)x87_mul(k, v->z);
}

/* ---------------------------------------------------------------- glue */

void vecmath_glue_neg_scaled_i64(void)
{
    g_eax = scalar_neg_scaled_i64(guest_arg(0), guest_arg(1));
    guest_return(8);
}

#define VEC(va) GUEST(Vec3, (va))
#define STACK_FLOAT(i) (*GUEST(float, g_esp + 4u + 4u * (i)))

void vecmath_glue_sqrt(void)     { double r = scalar_sqrt(STACK_FLOAT(0)); guest_return(4); guest_return_st0(r); }
void vecmath_glue_div_sqrt(void) { double r = scalar_div_sqrt(STACK_FLOAT(0), STACK_FLOAT(1)); guest_return(8); guest_return_st0(r); }
void vecmath_glue_abs(void)      { double r = scalar_abs(STACK_FLOAT(0)); guest_return(4); guest_return_st0(r); }

void vecmath_glue_cos(void)
{
    float r = fast_cos(STACK_FLOAT(0), &STACK_FLOAT(0));
    guest_return(4);
    guest_return_st0((double)r);
}

void vecmath_glue_sin(void)
{
    float r = fast_sin(STACK_FLOAT(0));
    guest_return(4);
    guest_return_st0((double)r);
}

/* The add/sub routines leave eax holding the address of b (they load it
 * from the stack into eax); kept, though no caller is known to use it. */
void vecmath_glue_add(void)
{
    uint32_t b = guest_arg(0);
    vec3_add(VEC(g_ecx), VEC(g_edx), VEC(b));
    g_eax = b;
    guest_return(4);
}

void vecmath_glue_sub(void)
{
    uint32_t b = guest_arg(0);
    vec3_sub(VEC(g_ecx), VEC(g_edx), VEC(b));
    g_eax = b;
    guest_return(4);
}

void vecmath_glue_scale(void)      { vec3_scale(VEC(g_ecx), VEC(g_edx), STACK_FLOAT(0)); guest_return(4); }
void vecmath_glue_add_scaled(void) { vec3_add_scaled(VEC(g_ecx), VEC(g_edx), STACK_FLOAT(0)); guest_return(4); }
void vecmath_glue_dot(void)        { double r = vec3_dot(VEC(g_ecx), VEC(g_edx)); guest_return(0); guest_return_st0(r); }
void vecmath_glue_length(void)     { double r = vec3_length(VEC(g_ecx)); guest_return(0); guest_return_st0(r); }
void vecmath_glue_length_sq(void)  { double r = vec3_length_sq(VEC(g_ecx)); guest_return(0); guest_return_st0(r); }
void vecmath_glue_distance_sq(void){ double r = vec3_distance_sq(VEC(g_ecx), VEC(g_edx)); guest_return(0); guest_return_st0(r); }
void vecmath_glue_normalize(void)  { vec3_normalize(VEC(g_ecx)); guest_return(0); }

/* ---------------------------------------------------------------- writes */

int vecmath_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x000B40B4: the 8-byte int64 at arg0, unless arg1 is 0xFFFFFFFF (then the
 * early return writes nothing). */
int vecmath_writes_neg_scaled_i64(GuestRange *out, int max)
{
    if (guest_arg(1) == 0xFFFFFFFFu)
        return 0;
    return add_write_range(out, max, 0, guest_arg(0), 8u);
}

/* The result vector at ecx. */
int vecmath_writes_ecx_vec(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = g_ecx; out[0].len = sizeof(Vec3);
    return 1;
}

/* ================================================================ batch 2 */

typedef struct { float x, y; } Vec2;
typedef struct { float x, y, z, w; } Vec4;

/* Out-of-place: out = a (op) b, b on the stack, eax left = b (see above). */
static void vec2_add(Vec2 *o, const Vec2 *a, const Vec2 *b) { o->x = a->x + b->x; o->y = a->y + b->y; }
static void vec4_sub(Vec4 *o, const Vec4 *a, const Vec4 *b)
{
    o->x = a->x - b->x; o->y = a->y - b->y; o->z = a->z - b->z; o->w = a->w - b->w;
}

/* In place: acc (op)= v. Component by component, in memory order, as the
 * original loads and stores them. */
static void vec3_add_to(Vec3 *acc, const Vec3 *v) { acc->x = acc->x + v->x; acc->y = v->y + acc->y; acc->z = v->z + acc->z; }
static void vec4_add_to(Vec4 *acc, const Vec4 *v)
{
    acc->x = acc->x + v->x; acc->y = v->y + acc->y; acc->z = v->z + acc->z; acc->w = v->w + acc->w;
}
static void vec2_sub_from(Vec2 *acc, const Vec2 *v) { acc->x = acc->x - v->x; acc->y = acc->y - v->y; }
static void vec3_sub_from(Vec3 *acc, const Vec3 *v)
{
    acc->x = acc->x - v->x; acc->y = acc->y - v->y; acc->z = acc->z - v->z;
}

/* Scaling by a float on the stack. */
static void vec2_scale(Vec2 *o, const Vec2 *v, float s) { o->x = v->x * s; o->y = v->y * s; }
static void vec4_scale(Vec4 *o, const Vec4 *v, float s)
{
    o->x = v->x * s; o->y = v->y * s; o->z = v->z * s; o->w = v->w * s;
}
static void vec3_scale_by(Vec3 *v, float s) { v->x = v->x * s; v->y = v->y * s; v->z = v->z * s; }
static void vec4_scale_by(Vec4 *v, float s)
{
    v->x = v->x * s; v->y = v->y * s; v->z = v->z * s; v->w = v->w * s;
}

/* 0x000D4080 / 0x000D4110: float to int with an explicit rounding mode --
 * truncation (the C cast) and round-to-nearest-even. Both save the control
 * word in the global scratch word at 0x00278A54, switch the rounding bits,
 * store the integer into their own stack argument, and restore the control
 * word, so the scratch word ends up holding the unchanged control word. */
#define CONTROL_WORD_SCRATCH_VA 0x00278A54u

static int32_t float_to_int(float v, uint16_t rounding, int32_t *arg_slot)
{
    uint16_t control = x87_control_word();
    int32_t r = x87_store_int32((double)v,
                                (uint16_t)((control & ~X87_RC_MASK) | rounding));
    *arg_slot = r;
    *GUEST(uint16_t, CONTROL_WORD_SCRATCH_VA) = control;
    return r;
}

/* 0x000D4150: cos on the x87 (fcos: the hardware's reduction, no rounding to
 * the precision control -- transcendentals always deliver full precision). */
static double x87_cos_of_float(float v) { return x87_fcos((double)v); }

#define VEC2(va) GUEST(Vec2, (va))
#define VEC4(va) GUEST(Vec4, (va))

void vecmath_glue_vec2_add(void) { uint32_t b = guest_arg(0); vec2_add(VEC2(g_ecx), VEC2(g_edx), VEC2(b)); g_eax = b; guest_return(4); }
void vecmath_glue_vec4_sub(void) { uint32_t b = guest_arg(0); vec4_sub(VEC4(g_ecx), VEC4(g_edx), VEC4(b)); g_eax = b; guest_return(4); }
void vecmath_glue_vec3_add_to(void)   { vec3_add_to(VEC(g_ecx), VEC(g_edx)); guest_return(0); }
void vecmath_glue_vec4_add_to(void)   { vec4_add_to(VEC4(g_ecx), VEC4(g_edx)); guest_return(0); }
void vecmath_glue_vec2_sub_from(void) { vec2_sub_from(VEC2(g_ecx), VEC2(g_edx)); guest_return(0); }
void vecmath_glue_vec3_sub_from(void) { vec3_sub_from(VEC(g_ecx), VEC(g_edx)); guest_return(0); }
void vecmath_glue_vec2_scale(void)    { vec2_scale(VEC2(g_ecx), VEC2(g_edx), STACK_FLOAT(0)); guest_return(4); }
void vecmath_glue_vec4_scale(void)    { vec4_scale(VEC4(g_ecx), VEC4(g_edx), STACK_FLOAT(0)); guest_return(4); }
void vecmath_glue_vec3_scale_by(void) { vec3_scale_by(VEC(g_ecx), STACK_FLOAT(0)); guest_return(4); }
void vecmath_glue_vec4_scale_by(void) { vec4_scale_by(VEC4(g_ecx), STACK_FLOAT(0)); guest_return(4); }

void vecmath_glue_float_to_int_chop(void)
{
    g_eax = (uint32_t)float_to_int(STACK_FLOAT(0), X87_RC_CHOP, GUEST(int32_t, g_esp + 4));
    guest_return(4);
}

void vecmath_glue_float_to_int_nearest(void)
{
    g_eax = (uint32_t)float_to_int(STACK_FLOAT(0), X87_RC_NEAREST, GUEST(int32_t, g_esp + 4));
    guest_return(4);
}

void vecmath_glue_fcos(void) { double r = x87_cos_of_float(STACK_FLOAT(0)); guest_return(4); guest_return_st0(r); }

int vecmath_writes_ecx_vec2(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 8; return 1; }
int vecmath_writes_ecx_vec4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 16; return 1; }
int vecmath_writes_control_scratch(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = CONTROL_WORD_SCRATCH_VA; out[0].len = 2;
    return 1;
}

/* ================================================================ batch 3 */

/* 0x000D4B60: acc += v * s, four components, one at a time. */
static void vec4_add_scaled(Vec4 *acc, const Vec4 *v, float s)
{
    acc->x = v->x * s + acc->x;
    acc->y = v->y * s + acc->y;
    acc->z = v->z * s + acc->z;
    acc->w = v->w * s + acc->w;
}

/* 0x000D4BC0 / 0x000D4C10 / 0x000D4C70: out = a + (b - a) * t.
 * Every difference is formed before out is written, except the 4-component
 * version reads a.w only after writing out.x..z (harmless even when out == a:
 * different fields). eax is left = b. */
static void vec2_lerp(Vec2 *out, const Vec2 *a, const Vec2 *b, float t)
{
    float dx = (b->x - a->x) * t, dy = (b->y - a->y) * t;
    out->x = a->x + dx;
    out->y = a->y + dy;
}

static void vec3_lerp(Vec3 *out, const Vec3 *a, const Vec3 *b, float t)
{
    float dx = (b->x - a->x) * t, dy = (b->y - a->y) * t, dz = (b->z - a->z) * t;
    out->x = a->x + dx;
    out->y = a->y + dy;
    out->z = a->z + dz;
}

static void vec4_lerp(Vec4 *out, const Vec4 *a, const Vec4 *b, float t)
{
    float dx = (b->x - a->x) * t, dy = (b->y - a->y) * t;
    float dz = (b->z - a->z) * t, dw = (b->w - a->w) * t;
    out->x = a->x + dx;
    out->y = a->y + dy;
    out->z = a->z + dz;
    out->w = dw + a->w;
}

/* 0x000D4E80: x*x + y*y on the x87. */
static double vec2_length_sq(const Vec2 *v)
{
    return x87_round(x87_round((double)v->x * v->x) + x87_round((double)v->y * v->y));
}

/* 0x000D5070: out = a x b. Each component is stored before the next one's
 * inputs are read, so out == a or out == b gives the original's (partially
 * overwritten) result, not a textbook cross product. eax is left = b. */
static void vec3_cross(Vec3 *out, const Vec3 *a, const Vec3 *b)
{
    out->x = b->z * a->y - a->z * b->y;
    out->y = a->z * b->x - b->z * a->x;
    out->z = a->x * b->y - b->x * a->y;
}

/* 0x000D50D0 / 0x000D5120: component-wise min and max. With a NaN in either
 * input the comparison is false and the component from a is taken. */
static float pick_min(float a, float b) { return (a > b) ? b : a; }
static float pick_max(float a, float b) { return (b > a) ? b : a; }

static void vec3_min(Vec3 *out, const Vec3 *a, const Vec3 *b)
{
    out->x = pick_min(a->x, b->x);
    out->y = pick_min(a->y, b->y);
    out->z = pick_min(a->z, b->z);
}

static void vec3_max(Vec3 *out, const Vec3 *a, const Vec3 *b)
{
    out->x = pick_max(a->x, b->x);
    out->y = pick_max(a->y, b->y);
    out->z = pick_max(a->z, b->z);
}

/* 0x000D5170: clamp each component of v into [low, high], in place. Raised to
 * low first (a NaN becomes low), then lowered to high. */
static float clamp_component(float v, float low, float high)
{
    v = (v > low) ? v : low;
    return (v > high) ? high : v;
}

static void vec3_clamp(Vec3 *v, float low, float high)
{
    v->x = clamp_component(v->x, low, high);
    v->y = clamp_component(v->y, low, high);
    v->z = clamp_component(v->z, low, high);
}

/* ---- 4x4 matrices: 16 floats, row by row ---- */
typedef struct { float m[4][4]; } Mat4;

/* 0x000D60A0: m = identity. */
static void mat4_set_identity(Mat4 *m)
{
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            m->m[r][c] = (r == c) ? 1.0f : 0.0f;
}

void vecmath_glue_vec4_add_scaled(void) { vec4_add_scaled(VEC4(g_ecx), VEC4(g_edx), STACK_FLOAT(0)); guest_return(4); }
void vecmath_glue_vec2_lerp(void) { uint32_t b = guest_arg(0); vec2_lerp(VEC2(g_ecx), VEC2(g_edx), VEC2(b), STACK_FLOAT(1)); g_eax = b; guest_return(8); }
void vecmath_glue_vec3_lerp(void) { uint32_t b = guest_arg(0); vec3_lerp(VEC(g_ecx), VEC(g_edx), VEC(b), STACK_FLOAT(1)); g_eax = b; guest_return(8); }
void vecmath_glue_vec4_lerp(void) { uint32_t b = guest_arg(0); vec4_lerp(VEC4(g_ecx), VEC4(g_edx), VEC4(b), STACK_FLOAT(1)); g_eax = b; guest_return(8); }
void vecmath_glue_vec2_length_sq(void) { double r = vec2_length_sq(VEC2(g_ecx)); guest_return(0); guest_return_st0(r); }
void vecmath_glue_vec3_cross(void) { uint32_t b = guest_arg(0); vec3_cross(VEC(g_ecx), VEC(g_edx), VEC(b)); g_eax = b; guest_return(4); }
void vecmath_glue_vec3_min(void)   { uint32_t b = guest_arg(0); vec3_min(VEC(g_ecx), VEC(g_edx), VEC(b)); g_eax = b; guest_return(4); }
void vecmath_glue_vec3_max(void)   { uint32_t b = guest_arg(0); vec3_max(VEC(g_ecx), VEC(g_edx), VEC(b)); g_eax = b; guest_return(4); }
void vecmath_glue_vec3_clamp(void) { vec3_clamp(VEC(g_ecx), STACK_FLOAT(0), STACK_FLOAT(1)); guest_return(8); }
void vecmath_glue_mat4_set_identity(void) { mat4_set_identity(GUEST(Mat4, g_ecx)); guest_return(0); }

int vecmath_writes_ecx_mat4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 64; return 1; }

/* ================================================================ batch 5 */

#define PI_F 3.1415927410125732f                 /* pi as stored, 0x40490FDB */
#define ACOS_TABLE_VA 0x00278A60u                /* 64 floats, filled in by the game */

static uint32_t float_bits(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static float bits_float(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }

/* One Newton step on an approximate 1/sqrt(w): r * (1 + (1 - r*r*w) / 2). */
static float refine_rsqrt(float r, float w)
{
    return ((1.0f - (r * r) * w) * 0.5f + 1.0f) * r;
}

/* 0x000D4520: arccos, in single precision.
 *   - The input is clamped to [-1, 1] (a NaN becomes -1), and the clamped
 *     value is written back into the routine's own stack argument.
 *   - With m = |v| and u = 1 - m, it evaluates acos(m) as a correction on
 *     sqrt-like terms: w = 2u - u^2 (= 1 - m^2) and an approximate 1/sqrt(w).
 *     For tiny u (below 2^-15) the 1/sqrt gets one Newton step and the
 *     interpolation runs from 0; otherwise a 64-entry table indexed by u's
 *     exponent and top mantissa bits supplies the base value and the point
 *     the step is measured from.
 *   - Negative inputs use acos(-m) = pi - acos(m). */
static float fast_acos(float x, float *arg_slot)
{
    const float *table = GUEST(const float, ACOS_TABLE_VA);
    float v, m, u, w, r, g, base, from, result;
    uint32_t ubits;

    if (x > -1.0f)
        v = (x > 1.0f) ? 1.0f : x;
    else
        v = -1.0f;
    *arg_slot = v;

    m = (0.0f > v) ? 0.0f - v : v;
    u = 1.0f - m;
    w = u * 2.0f - u * u;
    r = (float)scalar_div_sqrt(1.0f, w);

    ubits = float_bits(u) & 0x7FFFFFFFu;
    if (ubits < 0x38000000u) {                   /* |u| < 2^-15 */
        g = refine_rsqrt(r, w);
        base = 0.0f;
        from = 0.0f;
    } else {
        uint32_t index = (ubits >> 21) & 0x3Fu;
        g = r;
        base = table[index];
        from = bits_float((index | 0x1C0u) << 21);
    }
    result = (u - from) * g + base;
    if (0.0f > v)
        result = PI_F - result;
    return result;
}

/* 0x000D4660: arcsin(x) = acos(-x) - pi/2, the subtraction on the x87. */
static double fast_asin(float x)
{
    float scratch;
    return x87_round((double)fast_acos(0.0f - x, &scratch) - (double)HALF_PI);
}

/* 0x000D4680: the angle of the vector (x, y), in (-pi, pi]: acos of x over
 * the length (the 1/length refined by one Newton step), negated when y is
 * negative. Like fast_acos, it leaves its result in its first stack argument. */
static float vec2_angle(float x, float y, float *arg_slot)
{
    float q = x * x + y * y;
    float g = refine_rsqrt((float)scalar_div_sqrt(1.0f, q), q);
    float scratch;
    float angle = fast_acos(g * x, &scratch);
    if (0.0f > g * y)
        angle = 0.0f - angle;
    *arg_slot = angle;
    return angle;
}

/* 0x000D44F0: tan(x) = sin(x) / cos(x) from the table cosine, divided on the
 * x87. */
static double fast_tan(float x)
{
    float scratch;
    float s = fast_cos(x - HALF_PI, &scratch);
    float c = fast_cos(x, &scratch);
    return x87_round((double)s / (double)c);
}

/* 0x000D4E10: |v| of a 2-vector. */
static double vec2_length(const Vec2 *v)
{
    return scalar_sqrt(v->x * v->x + v->y * v->y);
}

/* 0x000D4EF0: |a - b|, summed dz, dx, dy (SSE), root on the x87. */
static double vec3_distance(const Vec3 *a, const Vec3 *b)
{
    float dz = a->z - b->z, dx = a->x - b->x, dy = a->y - b->y;
    return scalar_sqrt((dz * dz + dx * dx) + dy * dy);
}

/* 0x000D4FD0: normalise a 2-vector in place (see vec3_normalize). */
static void vec2_normalize(Vec2 *v)
{
    double k = scalar_div_sqrt(1.0f, v->x * v->x + v->y * v->y);
    v->x = (float)x87_mul(k, v->x);
    v->y = (float)x87_mul(k, v->y);
}

/* 0x000D5CC0: normalise a quaternion in place. The factor is stored as a
 * float first; x, y, z go through vec3_scale_by (0x000D4A90, SSE) and w is
 * scaled on the x87. */
static void quat_normalize(Vec4 *q)
{
    float lensq = ((q->x * q->x + q->y * q->y) + q->z * q->z) + q->w * q->w;
    float k = (float)scalar_div_sqrt(1.0f, lensq);
    vec3_scale_by((Vec3 *)q, k);
    q->w = (float)x87_round((double)k * q->w);
}

/* 0x000D6960: out = transpose(m), through a temporary, so out == m works.
 * Returns out (the copy routine's result). */
static uint32_t mat4_transpose(uint32_t out_va, const Mat4 *m)
{
    Mat4 t;
    Mat4 *out = GUEST(Mat4, out_va);
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            t.m[c][r] = m->m[r][c];
    *out = t;
    return out_va;
}

void vecmath_glue_acos(void)
{
    float r = fast_acos(STACK_FLOAT(0), &STACK_FLOAT(0));
    guest_return(4);
    guest_return_st0((double)r);
}

void vecmath_glue_asin(void)  { double r = fast_asin(STACK_FLOAT(0)); guest_return(4); guest_return_st0(r); }

/* 0x0007B770: the angle of the thing the object holds at +0x10: the arcsine of that
 * one's float at +0x68, or 0 when the object holds nothing. (0x0004C280 takes a base
 * angle off it.) */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t held; } AngleHolder;      /* +0x10: may be 0 */
typedef struct { uint8_t unknown_0x00[0x68]; float sine; } AngleSource;         /* +0x68 */
_Static_assert(offsetof(AngleHolder, held) == 0x10, "AngleHolder layout");
_Static_assert(offsetof(AngleSource, sine) == 0x68, "AngleSource layout");

static double held_angle(const AngleHolder *o)
{
    if (!o->held)
        return *GUEST(const float, GAME_FLOAT_0_VA);
    return fast_asin(GUEST(const AngleSource, o->held)->sine);
}

/* thiscall, no arguments; the result is on the x87 stack */
void vecmath_glue_held_angle(void)
{
    double r = held_angle(GUEST(const AngleHolder, g_ecx));
    guest_return(0);
    guest_return_st0(r);
}
void vecmath_glue_tan(void)   { double r = fast_tan(STACK_FLOAT(0)); guest_return(4); guest_return_st0(r); }

void vecmath_glue_vec2_angle(void)
{
    float r = vec2_angle(STACK_FLOAT(0), STACK_FLOAT(1), &STACK_FLOAT(0));
    guest_return(8);
    guest_return_st0((double)r);
}

void vecmath_glue_vec2_length(void)   { double r = vec2_length(VEC2(g_ecx)); guest_return(0); guest_return_st0(r); }
void vecmath_glue_vec3_distance(void) { double r = vec3_distance(VEC(g_ecx), VEC(g_edx)); guest_return(0); guest_return_st0(r); }
void vecmath_glue_vec2_normalize(void){ vec2_normalize(VEC2(g_ecx)); guest_return(0); }
void vecmath_glue_quat_normalize(void){ quat_normalize(VEC4(g_ecx)); guest_return(0); }
void vecmath_glue_mat4_transpose(void){ g_eax = mat4_transpose(g_ecx, GUEST(Mat4, g_edx)); guest_return(0); }

/* ================================================================ batch 6 */

/* 0x000D41C0 / 0x000D41E0: ceil and floor of a float, through the C
 * runtime's double versions. Both results are integers, exact in any
 * correct implementation, so the host's ceil/floor give the same doubles. */
static double float_ceil(float v)  { return ceil((double)v); }
static double float_floor(float v) { return floor((double)v); }

/* 0x000D4210: acos(v) by the C runtime, for v clamped to [-1, 1] (a NaN
 * becomes -1); the clamped value is written back into the stack argument.
 * The runtime's acos is called through the normal dispatch, argument and
 * result in ST0, so the result is the shipped runtime's to the last bit
 * (the host libm's acos need not be). */
#define CRT_ACOS_ST0_VA 0x0013ACB4u

static double crt_acos(double v)
{
    guest_push_st0(v);
    return guest_call_float(CRT_ACOS_ST0_VA);
}

static double acos_clamped(float x, float *arg_slot)
{
    float v;
    if (x > -1.0f)
        v = (x > 1.0f) ? 1.0f : x;
    else
        v = -1.0f;
    *arg_slot = v;
    return crt_acos((double)v);
}

/* 0x000D4390: fill the two lookup tables the fast trig routines read.
 *   cosine table (0x00278B60): cos(k * pi/64), k = 0..32. The angle is built
 *     as (pi/2 * 1/32) * k on the x87 and rounded to a float, and the cosine
 *     is the x87's fcos (0x000D4150).
 *   arccos table (0x00278A60): for k = 0..63, acos(1 - f) where f is the float
 *     with bits ((k | 0x1C0) << 21) -- 2^-15 up to just under 1, eight steps
 *     per octave -- via 0x000D4210. fast_acos uses entry k for the same f. */
static void build_trig_tables(void)
{
    float *cos_table = GUEST(float, COS_TABLE_VA);
    float *acos_table = GUEST(float, ACOS_TABLE_VA);
    double step = x87_round((double)HALF_PI * 0.03125);

    for (int k = 0; k <= 32; k++) {
        float angle = (float)x87_round(step * (double)k);
        cos_table[k] = (float)x87_fcos((double)angle);
    }
    for (uint32_t k = 0; k < 64; k++) {
        float scratch;
        float x = 1.0f - bits_float((k | 0x1C0u) << 21);
        acos_table[k] = (float)acos_clamped(x, &scratch);
    }
}

void vecmath_glue_ceil(void)  { double r = float_ceil(STACK_FLOAT(0)); guest_return(4); guest_return_st0(r); }
void vecmath_glue_floor(void) { double r = float_floor(STACK_FLOAT(0)); guest_return(4); guest_return_st0(r); }

void vecmath_glue_acos_clamped(void)
{
    double r = acos_clamped(STACK_FLOAT(0), &STACK_FLOAT(0));
    guest_return(4);
    guest_return_st0(r);
}

void vecmath_glue_build_trig_tables(void) { build_trig_tables(); guest_return(0); }

int vecmath_writes_trig_tables(GuestRange *out, int max)
{
    if (max < 2) return 0;
    out[0].va = COS_TABLE_VA;  out[0].len = 33 * 4;
    out[1].va = ACOS_TABLE_VA; out[1].len = 64 * 4;
    return 2;
}

/* ================================================================ batch 8 */

/* 0x00013F60: the difference a - b brought into (-pi, pi], on the x87. The
 * loops are the original's: below pi it adds 2 pi until it is not below pi
 * any more, then subtracts 2 pi while above pi. So a difference already in
 * range is moved up and back down, and each step rounds -- the result is
 * not always bit-equal to a - b even when no wrap was needed. A NaN passes
 * through. */
#define TWO_PI_F 6.2831854820251465f              /* as stored, 0x40C90FDB */

static double angle_difference(float a, float b)
{
    double d = x87_round((double)a - (double)b);
    if (d < (double)PI_F) {
        do
            d = x87_round(d + (double)TWO_PI_F);
        while (d < (double)PI_F);
    }
    while (d > (double)PI_F)
        d = x87_round(d - (double)TWO_PI_F);
    return d;
}

/* 0x000D41B0: fmod(a, b) by the C runtime (the two-argument x87 intrinsic
 * dispatcher, its table names "fmod"), a in ST1 and b in ST0. Called
 * through the guest so its special cases are the shipped runtime's. */
#define CRT_FMOD_ST_VA 0x0013B596u

static double float_fmod(float a, float b)
{
    guest_push_st0((double)a);
    guest_push_st0((double)b);
    return guest_call_float(CRT_FMOD_ST_VA);
}

/* 0x000D5A00: quaternion product, out = b (x) a in Hamilton's convention:
 *   w = a.w b.w - a.v . b.v
 *   v = b.v a.w + a.v b.w + b.v x a.v
 * built with the vector routines above, into temporaries, so out may be a
 * or b. The product a.w * b.w is stored into the b argument's stack slot
 * (the original's scratch) -- the slot holds a float, not the pointer, on
 * return. */
static void quat_multiply(Vec4 *out, const Vec4 *a, const Vec4 *b, float *arg_slot)
{
    Vec3 sum, cross;
    float ww = (float)x87_round((double)b->w * (double)a->w);
    float w;

    *arg_slot = ww;
    w = (float)x87_round((double)ww - vec3_dot((const Vec3 *)a, (const Vec3 *)b));
    vec3_scale(&sum, (const Vec3 *)b, a->w);
    vec3_add_scaled(&sum, (const Vec3 *)a, b->w);
    vec3_cross(&cross, (const Vec3 *)b, (const Vec3 *)a);
    vec3_add_to(&sum, &cross);
    out->x = sum.x;
    out->y = sum.y;
    out->z = sum.z;
    out->w = w;
}

void vecmath_glue_angle_difference(void)
{
    double r = angle_difference(STACK_FLOAT(0), STACK_FLOAT(1));
    guest_return(8);
    guest_return_st0(r);
}

void vecmath_glue_fmod(void)
{
    double r = float_fmod(STACK_FLOAT(0), STACK_FLOAT(1));
    guest_return(8);
    guest_return_st0(r);
}

/* 0x000D4200: base to the power of exponent: the C runtime's pow, called like fmod above. */
#define CRT_POW_ST_VA 0x0013B5B4u

static double float_pow(float base, float exponent)
{
    guest_push_st0((double)base);
    guest_push_st0((double)exponent);
    return guest_call_float(CRT_POW_ST_VA);
}

/* stdcall (base, exponent); ret 8; st0 */
void vecmath_glue_pow(void)
{
    const double power = float_pow(STACK_FLOAT(0), STACK_FLOAT(1));
    guest_return(8);
    guest_return_st0(power);
}

void vecmath_glue_quat_multiply(void)
{
    quat_multiply(VEC4(g_ecx), VEC4(g_edx), VEC4(guest_arg(0)), &STACK_FLOAT(0));
    guest_return(4);
}

/* 0x000D5710: the unit quaternion {x, y, z, w} of a rotation matrix (rows
 * 16 bytes apart; only the 3x3 part is read), the classic trace method:
 * a positive trace takes w from sqrt(trace + 1) / 2; otherwise the largest
 * diagonal element i picks the component computed by sqrt, with j and k
 * following it cyclically (table 0x002509A8 = {1, 2, 0}). Single-precision
 * SSE arithmetic around one x87 sqrt and one x87 halving. A zero root in the
 * second case is used as is instead of being inverted (ordered compare, so a
 * NaN root is inverted). eax is left alone in the first case and = k + 4i in
 * the second (an index the original computes last). */
static const int k_next_axis[3] = { 1, 2, 0 };

static int mat3_to_quat(float out[4], const float *m)
{
#define M(r, c) m[4 * (r) + (c)]
    float trace = (M(1, 1) + M(0, 0)) + M(2, 2);
    if (trace > 0.0f) {
        double s = scalar_sqrt(trace + 1.0f);
        float sf = (float)s;
        float w = (float)x87_mul(s, 0.5);
        float r = 0.5f / sf;
        out[0] = (M(1, 2) - M(2, 1)) * r;
        out[1] = (M(2, 0) - M(0, 2)) * r;
        out[2] = (M(0, 1) - M(1, 0)) * r;
        out[3] = w;
        return -1;                      /* eax untouched */
    } else {
        int i = 0, j, k;
        float q[3], sf, r, w;
        double s;
        if (M(1, 1) > M(0, 0)) i = 1;
        if (M(2, 2) > M(i, i)) i = 2;
        j = k_next_axis[i];
        k = k_next_axis[j];
        s = scalar_sqrt(((M(i, i) - M(j, j)) - M(k, k)) + 1.0f);
        sf = (float)s;
        q[i] = (float)x87_mul(s, 0.5);
        r = (sf == 0.0f) ? sf : 0.5f / sf;
        w    = M(j, k) - M(k, j);
        q[j] = (M(j, i) + M(i, j)) * r;
        q[k] = (M(k, i) + M(i, k)) * r;
        out[0] = q[0]; out[1] = q[1]; out[2] = q[2];
        out[3] = w * r;
        return k + 4 * i;
    }
#undef M
}

void vecmath_glue_mat3_to_quat(void)
{
    int eax = mat3_to_quat(GUEST(float, g_ecx), GUEST(float, g_edx));
    if (eax >= 0) g_eax = (uint32_t)eax;
    guest_return(0);
}

/* 0x000CCFF0: unpack a quaternion stored as four signed 12-bit fields in
 * the six bytes at +2: x, z and w are the low 12 bits of the 16-bit words at
 * +2, +4 and +6; y is put together from the three top nibbles left over
 * (+7's high nibble, +5's high nibble, +3's high nibble, from high to low).
 * Each is scaled by 0.0005 (0x00230288). The original builds y with a dance
 * of partial registers that also mixes in bits of the out pointer and of
 * the caller's eax; those cancel out. eax is left = w's raw field, sign
 * extended. */
static int32_t sext12(uint32_t v) { return (int32_t)(int16_t)(uint16_t)(v << 4) >> 4; }

int32_t unpack_quat48(const uint8_t *packed, float out[4])
{
    uint16_t w2, w4, w6;
    float scale = bits_float(0x3A03126Fu);       /* 0.0005f */
    memcpy(&w2, packed + 2, 2);
    memcpy(&w4, packed + 4, 2);
    memcpy(&w6, packed + 6, 2);
    out[0] = (float)sext12(w2) * scale;
    out[1] = (float)sext12((uint32_t)(w6 >> 12) << 8 | (packed[5] & 0xF0u) | (w2 >> 12)) * scale;
    out[2] = (float)sext12(w4) * scale;
    out[3] = (float)sext12(w6) * scale;
    return sext12(w6);
}

void vecmath_glue_unpack_quat48(void)
{
    g_eax = (uint32_t)unpack_quat48(GUEST(uint8_t, g_ecx), GUEST(float, guest_arg(0)));
    guest_return(4);
}

int vecmath_writes_arg0_vec4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(0); out[0].len = 16; return 1; }

/* 0x000B8B00: *out = 1 when none of the three floats is a NaN, else 0
 * (each is compared with itself: fucompp + fnstsw, an unordered result
 * stops). The x87 condition codes are left from the last compare. Returns
 * out. */
static int vec3_no_nan(const float *v)
{
    for (int i = 0; i < 3; i++)
        if ((x87_compare(v[i], v[i]) & (X87_C3 | X87_C2)) == (X87_C3 | X87_C2))
            return 0;
    return 1;
}

void vecmath_glue_vec3_no_nan(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = (uint8_t)vec3_no_nan(GUEST(float, g_ecx));
    g_eax = out;
    guest_return(4);
}

int vecmath_writes_arg0_byte(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(0); out[0].len = 1; return 1; }

/* ================================================================ batch 3: the zap gun's maths */

/* 0x000D49A0: a *= b, component by component (SSE). */
static void vec4_mul_in_place(Vec4 *a, const Vec4 *b)
{
    a->x = a->x * b->x; a->y = b->y * a->y; a->z = b->z * a->z; a->w = b->w * a->w;
}

void vecmath_glue_vec4_mul_in_place(void)
{
    vec4_mul_in_place(GUEST(Vec4, g_ecx), GUEST(const Vec4, g_edx));
    guest_return(0);
}


/* 0x000D4DF0: the 4-component dot product, summed from w down to x (x87). */
static double vec4_dot_wzyx(const Vec4 *a, const Vec4 *b)
{
    /* ((aw bw + az bz) + ay by) + ax bx */
    double s = x87_add(x87_mul(a->w, b->w), x87_mul(a->z, b->z));
    s = x87_add(s, x87_mul(a->y, b->y));
    return x87_add(s, x87_mul(a->x, b->x));
}

void vecmath_glue_vec4_dot_wzyx(void)
{
    double r = vec4_dot_wzyx(GUEST(const Vec4, g_ecx), GUEST(const Vec4, g_edx));
    guest_return(0);
    guest_return_st0(r);
}

/* A matrix whose third and fourth rows (16 bytes apart, from +0x20) map a 2D
 * point: x' = r2.x x + r2.y y + r2.w, y' = r3.x x + r3.y y + r3.w. */
typedef struct {
    uint8_t unknown_0x00[0x20];
    Vec4    row2;                /* +0x20 */
    Vec4    row3;                /* +0x30 */
} Mat4Rows23;
_Static_assert(offsetof(Mat4Rows23, row2) == 0x20, "Mat4Rows23.row2");
_Static_assert(offsetof(Mat4Rows23, row3) == 0x30, "Mat4Rows23.row3");

/* 0x000E5B00: map a 2D point through the matrix (SSE). */
static Vec2 mat_map_point2(const Mat4Rows23 *m, const Vec2 *v)
{
    Vec2 r;
    r.x = m->row2.y * v->y + m->row2.x * v->x + m->row2.w;
    r.y = m->row3.y * v->y + m->row3.x * v->x + m->row3.w;
    return r;
}

void vecmath_glue_mat_map_point2(void)
{
    uint32_t out = guest_arg(0), v = guest_arg(1);
    *GUEST(Vec2, out) = mat_map_point2(GUEST(const Mat4Rows23, g_ecx), GUEST(const Vec2, v));
    g_eax = v;                           /* residue: the point's address */
    g_edx = out;
    guest_return(8);
}

int vecmath_writes_arg0_vec2(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), sizeof(Vec2)); }

/* 0x00093290: map a point in place through the matrix, if there is one. */
static void mat_map_point2_in_place(const Mat4Rows23 *m, Vec2 *p)
{
    if (m)
        *p = mat_map_point2(m, p);
}

void vecmath_glue_mat_map_point2_in_place(void)
{
    uint32_t m = g_ecx, p = g_edx;
    mat_map_point2_in_place(m ? GUEST(const Mat4Rows23, m) : NULL, GUEST(Vec2, p));
    if (m) {
        g_eax = p;                       /* residue of the mapping call */
        g_ecx = GUEST_U32(p);
        g_edx = GUEST_U32(p + 4u);
    }
    guest_return(0);
}

int vecmath_writes_edx_vec2(GuestRange *out, int max) { return add_write_range(out, max, 0, g_edx, sizeof(Vec2)); }

/* ================================================================ batch 4: splines (the zap gun's arc) */

/* A piecewise cubic curve: `segments` pieces over u in [0, 1], each
 * `segment_span` (= 1/segments) long. Piece i has three coefficient rows
 * (x, y, z), each (a, b, c, d) for t^3, t^2, t, 1. Placed in the world by
 * a rotation and an origin; time maps to u by u = time x u_rate + u_offset. */
typedef struct { Vec4 x, y, z; } SplineSegment;

typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t segments_va;        /* +0x0C SplineSegment[] */
    int32_t  segments;           /* +0x10 */
    float    segment_span;       /* +0x14 */
    uint32_t present;            /* +0x18 0: no curve */
    uint8_t  unknown_0x1C[0x58];
    Vec3     origin;             /* +0x74 */
    uint8_t  unknown_0x80[0x0C];
    Vec4     rotation;           /* +0x8C unit quaternion */
    uint32_t unknown_0x9C;
    float    u_offset;           /* +0xA0 */
    float    u_rate;             /* +0xA4 */
} SplinePath;
_Static_assert(sizeof(SplineSegment) == 0x30, "SplineSegment size");
_Static_assert(offsetof(SplinePath, segment_span) == 0x14, "SplinePath.segment_span");
_Static_assert(offsetof(SplinePath, origin) == 0x74, "SplinePath.origin");
_Static_assert(offsetof(SplinePath, rotation) == 0x8C, "SplinePath.rotation");
_Static_assert(offsetof(SplinePath, u_rate) == 0xA4, "SplinePath.u_rate");

#define SPLINE_THREE_VA     0x00226190u   /* 3.0 */
#define SPLINE_TWO_VA       0x00226194u   /* 2.0 */
#define SPLINE_MIN_LENGTH_VA 0x002337E0u  /* 0.0001 */
#define ONE_VA              0x00225C28u   /* 1.0 */
#define FLOAT_TO_INT_CHOP_VA 0x000D4080u
#define VEC3_ROTATE_BY_QUAT_VA 0x000D5D30u
#define VEC3_ADD_VA         0x000D4770u

/* 0x000D8E80: the point at t in piece `segment`; with `tangent`, also the
 * direction there (the derivative 3a t^2 + 2b t + c, normalised unless
 * shorter than 0.0001). Returns the tangent's length (the original leaves it
 * in its own argument slot), or t when no tangent is asked for. */
static float spline_eval(const SplinePath *s, int32_t segment, float t, Vec3 *pos, Vec3 *tangent)
{
    const SplineSegment *seg = &GUEST(const SplineSegment, s->segments_va)[segment];
    float t2 = t * t;
    Vec4 powers = { t2 * t, t2, t, *GUEST(const float, ONE_VA) };
    pos->x = (float)vec4_dot_wzyx(&powers, &seg->x);
    pos->y = (float)vec4_dot_wzyx(&powers, &seg->y);
    pos->z = (float)vec4_dot_wzyx(&powers, &seg->z);
    if (!tangent)
        return t;

    float k3 = t2 * *GUEST(const float, SPLINE_THREE_VA);         /* 3 t^2 */
    float k2 = t * *GUEST(const float, SPLINE_TWO_VA);            /* 2 t */
    tangent->x = (seg->x.y * k2 + seg->x.x * k3) + seg->x.z;
    tangent->y = (seg->y.y * k2 + seg->y.x * k3) + seg->y.z;
    tangent->z = (seg->z.x * k3 + seg->z.y * k2) + seg->z.z;
    float length = (float)vec3_length(tangent);
    if (length > *GUEST(const float, SPLINE_MIN_LENGTH_VA))
        vec3_scale(tangent, tangent, *GUEST(const float, ONE_VA) / length);
    return length;
}

void vecmath_glue_spline_eval(void)
{
    uint32_t entry = g_esp;
    uint32_t tangent = guest_arg(3);
    float t = *GUEST(float, entry + 8u);
    float r = spline_eval(GUEST(const SplinePath, g_ecx), (int32_t)guest_arg(0), t,
                          GUEST(Vec3, guest_arg(2)), tangent ? GUEST(Vec3, tangent) : NULL);
    if (tangent)
        *GUEST(float, entry + 8u) = r;   /* the length, over the t argument */
    guest_return(16);
}

int vecmath_writes_spline_eval(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(2), sizeof(Vec3));
    if (guest_arg(3))
        n = add_write_range(out, max, n, guest_arg(3), sizeof(Vec3));
    return n;
}

/* 0x000D8FF0: the point (and direction) at u in [0, 1] along the whole
 * curve: the piece is floor(u x segments), clamped to the curve, and t runs
 * 0..1 across it. `frame` is where the original's frame sits (its calls are
 * made from there). */
static void spline_eval_at(const SplinePath *s, uint32_t s_va, float u, uint32_t pos, uint32_t tangent, uint32_t frame)
{
    int32_t n = s->segments;
    float x = (float)n * u;
    uint32_t xbits;
    memcpy(&xbits, &x, 4);
    g_esp = frame;
    int32_t seg = (int32_t)guest_call(FLOAT_TO_INT_CHOP_VA, g_ecx, g_edx, 1, &xbits);
    if (seg <= 0)
        seg = 0;
    if (seg > n - 1)
        seg = n - 1;
    float t = (u - (float)seg * s->segment_span) * (float)n;
    spline_eval(s, seg, t, GUEST(Vec3, pos), tangent ? GUEST(Vec3, tangent) : NULL);
    (void)s_va;
}

void vecmath_glue_spline_eval_at(void)
{
    uint32_t entry = g_esp;
    spline_eval_at(GUEST(const SplinePath, g_ecx), g_ecx, *GUEST(float, entry + 4u),
                   guest_arg(1), guest_arg(2), entry - 8u);   /* esi, edi saved */
    g_esp = entry;
    guest_return(12);
}

int vecmath_writes_spline_eval_at(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(1), sizeof(Vec3));
    if (guest_arg(2))
        n = add_write_range(out, max, n, guest_arg(2), sizeof(Vec3));
    return add_write_range(out, max, n, CONTROL_WORD_SCRATCH_VA, 2);
}

/* 0x00092330: the world point (and direction) of the path at `time`:
 * u = time x u_rate + u_offset, then the curve point rotated and moved to
 * the origin, the direction rotated. Nothing without a curve. u is left in
 * the time argument's slot, as the original does. */
static void spline_path_point(const SplinePath *s, uint32_t s_va, uint32_t time_slot, uint32_t pos, uint32_t tangent, uint32_t frame)
{
    float u = (float)x87_add(x87_mul(*GUEST(float, time_slot), s->u_rate), s->u_offset);
    *GUEST(float, time_slot) = u;
    /* the original's locals: the curve point at frame+0x08, the direction at +0x14 */
    uint32_t local_pos = frame + 0x08u, local_tangent = tangent ? frame + 0x14u : 0;
    uint32_t sp = frame - 0x08u;                                  /* ebx, ebp saved */
    uint32_t args[3] = { 0, local_pos, local_tangent };
    memcpy(&args[0], &u, 4);
    g_esp = sp;
    guest_call(0x000D8FF0u, s_va, g_edx, 3, args);
    uint32_t rot = s_va + (uint32_t)offsetof(SplinePath, rotation);
    uint32_t org = s_va + (uint32_t)offsetof(SplinePath, origin);
    g_esp = sp;
    guest_call(VEC3_ROTATE_BY_QUAT_VA, pos, local_pos, 1, &rot);
    g_esp = sp;
    guest_call(VEC3_ADD_VA, pos, pos, 1, &org);
    if (tangent) {
        g_esp = sp;
        guest_call(VEC3_ROTATE_BY_QUAT_VA, tangent, local_tangent, 1, &rot);
    }
}

void vecmath_glue_spline_path_point(void)
{
    uint32_t entry = g_esp;
    const SplinePath *s = GUEST(const SplinePath, g_ecx);
    if (s->present) {
        /* frame: esp after sub 0x18 and esi, edi pushed */
        spline_path_point(s, g_ecx, entry + 4u, guest_arg(1), guest_arg(2), entry - 0x20u);
        g_esp = entry;
    } else {
        g_eax = 0;
    }
    guest_return(12);
}

int vecmath_writes_spline_path_point(GuestRange *out, int max)
{
    if (!GUEST(const SplinePath, g_ecx)->present)
        return 0;
    int n = add_write_range(out, max, 0, guest_arg(1), sizeof(Vec3));
    if (guest_arg(2))
        n = add_write_range(out, max, n, guest_arg(2), sizeof(Vec3));
    return add_write_range(out, max, n, CONTROL_WORD_SCRATCH_VA, 2);
}

/* 0x00092EF0: give such a curve its description and make room for its points: the curve gets points + 2
 * pieces, the time from 0 to 1 is laid over all but the first and the last of them, a list of points - 1
 * steps starts as (0, 0, 1) each, a list of points + 5 control points and its first three again as the
 * constant at 0x00278BEC, and the steps are then drawn at random (spread_list_fill). The lists' counts are
 * not set back (kept): they are 0 for a new curve. */
#define SPLINE_PIECES_RESIZE_VA 0x000D9060u  /* thiscall (pieces); not readable yet */
#define SPLINE_STEPS_GAP_VA     0x000923C0u  /* thiscall on the list: (to, from): element12_make_room */
#define SPLINE_POINTS_GAP_VA    0x000924D0u  /* the same for the other list; not readable yet */
#define SPLINE_STEPS_SPREAD_VA  0x00092A40u  /* thiscall (): spread_list_fill */
#define SPLINE_ALLOCATE_VA      0x0006B6F0u  /* cdecl (bytes) */
#define SPLINE_FREE_VA          0x0006B710u  /* cdecl (block) */
#define SPLINE_POINT_START_VA   0x00278BECu
enum { SPLINE_EXTRA_PIECES = 2, SPLINE_EXTRA_POINTS = 5, SPLINE_FIRST_POINTS = 3 };
typedef struct { uint32_t word[3]; } SplineVec3Bits;
typedef struct { int32_t points; } SplineDescription;
typedef struct { uint32_t unknown_0x00; int32_t count, capacity; uint32_t data; } SplineVec3List;
typedef struct {
    uint8_t        unknown_0x00[0x18];
    uint32_t       description;  /* +0x18  SplineDescription * */
    SplineVec3List steps;        /* +0x1C */
    SplineVec3List points;       /* +0x2C */
} SplinePathLists;               /* the same object as SplinePath */
_Static_assert(offsetof(SplinePathLists, description) == offsetof(SplinePath, present), "SplinePathLists layout");
_Static_assert(offsetof(SplinePathLists, steps) == 0x1C, "SplinePathLists layout");
_Static_assert(offsetof(SplinePathLists, points) == 0x2C, "SplinePathLists layout");

static void spline_list_reserve(SplineVec3List *list, int32_t capacity)
{
    const uint32_t old = list->data, bytes = (uint32_t)capacity * (uint32_t)sizeof(SplineVec3Bits);
    guest_call(SPLINE_FREE_VA, 0, 0, 1, &old);
    list->capacity = capacity;
    list->data = guest_call(SPLINE_ALLOCATE_VA, 0, 0, 1, &bytes);
}

static void spline_list_append(uint32_t list_va, uint32_t gap_va, const SplineVec3Bits *value)
{
    const SplineVec3List *list = GUEST(const SplineVec3List, list_va);
    const uint32_t at = (uint32_t)list->count * (uint32_t)sizeof(SplineVec3Bits), end = list->data + at;
    const uint32_t gap[2] = { end + (uint32_t)sizeof(SplineVec3Bits), end };
    guest_thiscall(gap_va, list_va, 2, gap);
    if (list->data + at)
        *GUEST(SplineVec3Bits, list->data + at) = *value;
}

/* `argument`: the argument's place, reused for the number of pieces (kept) */
static void spline_path_describe(uint32_t path_va, uint32_t *argument)
{
    static const SplineVec3Bits k_step = { { 0, 0, 0x3F800000u } };          /* (0, 0, 1) */
    SplinePathLists *path = GUEST(SplinePathLists, path_va);
    const uint32_t steps_va = path_va + (uint32_t)offsetof(SplinePathLists, steps);
    const uint32_t points_va = path_va + (uint32_t)offsetof(SplinePathLists, points);
    const SplineDescription *description = GUEST(const SplineDescription, *argument);
    const SplineVec3Bits *start = GUEST(const SplineVec3Bits, SPLINE_POINT_START_VA);

    path->description = *argument;
    const uint32_t pieces = (uint32_t)description->points + SPLINE_EXTRA_PIECES;
    *argument = pieces;
    const double one = *GUEST(const float, ONE_VA), span = x87_div(one, (int32_t)pieces);
    GUEST(SplinePath, path_va)->u_offset = (float)span;
    GUEST(SplinePath, path_va)->u_rate = (float)x87_sub(one, x87_add(span, span));
    guest_thiscall(SPLINE_PIECES_RESIZE_VA, path_va, 1, &pieces);

    spline_list_reserve(&path->steps, description->points - 1);
    for (int32_t i = 0; i < description->points - 1; i++)
        spline_list_append(steps_va, SPLINE_STEPS_GAP_VA, &k_step);
    spline_list_reserve(&path->points, description->points + SPLINE_EXTRA_POINTS);
    for (int32_t i = 0; i < description->points + SPLINE_EXTRA_POINTS; i++)
        spline_list_append(points_va, SPLINE_POINTS_GAP_VA, start);
    for (int i = 0; i < SPLINE_FIRST_POINTS; i++)
        GUEST(SplineVec3Bits, path->points.data)[i] = *start;
    guest_thiscall(SPLINE_STEPS_SPREAD_VA, path_va, 0, NULL);
}

/* thiscall (description); ret 4; three locals and four saved registers; none of the four callers reads a
 * result. Six calls of the allocator: objects_writes_decline. */
void vecmath_glue_spline_path_describe(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x1Cu;
    spline_path_describe(g_ecx, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* ================================================================ batch 5: texture transforms */

/* A 2D texture transform: offset, scale and rotation, and the matrix rows
 * built from them (read by mat_map_point2, 0xE5B00). */
typedef struct {
    uint8_t unknown_0x00[0x08];
    float   offset_u;            /* +0x08 */
    float   offset_v;            /* +0x0C */
    float   scale_u;             /* +0x10 */
    float   scale_v;             /* +0x14 */
    float   angle;               /* +0x18 radians */
    uint32_t unknown_0x1C;
    Vec4    row2;                /* +0x20 x, y, (z kept), w */
    Vec4    row3;                /* +0x30 */
} UvTransform;
_Static_assert(offsetof(UvTransform, angle) == 0x18, "UvTransform.angle");
_Static_assert(offsetof(UvTransform, row2) == 0x20, "UvTransform.row2");
_Static_assert(offsetof(UvTransform, row3) == 0x30, "UvTransform.row3");

#define HALF_VA 0x00225C3Cu      /* 0.5 */

/* 0x000E5970: build the rows: scale, rotate by the angle, and translate so
 * that the rotation turns about (0.5, 0.5) shifted by the offset. */
static void uv_transform_build(UvTransform *t)
{
    float scratch;
    float c = fast_cos(t->angle, &scratch);
    float s = fast_sin(t->angle);
    const float half = *GUEST(const float, HALF_VA);
    float pu = t->offset_u + half, pv = t->offset_v + half;

    t->row2.y = t->scale_v * s;
    t->row2.x = t->scale_u * c;
    t->row2.w = 0.0f - ((t->row2.y * pv + t->row2.x * pu) - half);
    t->row3.x = 0.0f - t->scale_u * s;
    t->row3.y = t->scale_v * c;
    t->row3.w = 0.0f - ((t->row3.y * pv + t->row3.x * pu) - half);
}

void vecmath_glue_uv_transform_build(void)
{
    uv_transform_build(GUEST(UvTransform, g_ecx));
    guest_return(0);
}

int vecmath_writes_uv_transform(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + 0x20u, 8);
    n = add_write_range(out, max, n, g_ecx + 0x2Cu, 12);
    return add_write_range(out, max, n, g_ecx + 0x3Cu, 4);
}

/* ================================================================ batch 6: vec3 keyframe tracks */

/* A key of a vec3 curve: value, slope in and slope out, each three 16-bit
 * integers in thousandths. */
typedef struct {
    int16_t tick;                /* +0x00 time in 1/60 s */
    int16_t value[3];            /* +0x02 */
    int16_t slope_in[3];         /* +0x08 */
    int16_t slope_out[3];        /* +0x0E */
} Vec3Key;
_Static_assert(sizeof(Vec3Key) == 20, "Vec3Key size");

#define VEC3_KEY_UNIT_VA 0x00226178u   /* 0.001 */

static Vec3 vec3_key_unpack(const int16_t v[3])
{
    const float unit = *GUEST(const float, VEC3_KEY_UNIT_VA);
    Vec3 r = { (float)v[0] * unit, (float)v[1] * unit, (float)v[2] * unit };
    return r;
}

/* 0x000CD0B0: a vec3 curve's value at t: the same search as the scalar
 * curve (curve_track_sample, from a start index), then a cubic Hermite
 * between key i-1 (its value p0, out slope m0) and key i (value p1, in
 * slope m1), built from the vector helpers in the original's order:
 *   c3 = (m0 + m1) - 2 p1 + 2 p0,  c2 = -m1 - 2 m0 + 3 p1 - 3 p0,
 *   out = ((c3 u + c2) u + m0) u + p0.
 * Past the last key, its value. Returns the index; u is left in the time
 * argument's slot (`t_slot`), as the original does (CD3E8 stores the divss
 * result back over the t it was passed). */
int32_t vec3_track_sample(const KeyTrack *tr, float *t_slot, Vec3 *out, int32_t start)
{
    const Vec3Key *k = GUEST(const Vec3Key, tr->keys_va);
    float t = *t_slot;
    int32_t i;
    for (i = start; i < tr->count; i++)
        if (t >= tick_time(k[i - 1].tick) && tick_time(k[i].tick) > t)
            break;
    if (i == tr->count) {
        *out = vec3_key_unpack(k[tr->count - 1].value);
        return i;
    }
    const Vec3Key *a = &k[i - 1], *b = &k[i];
    Vec3 p0 = vec3_key_unpack(a->value), m0 = vec3_key_unpack(a->slope_out);
    Vec3 p1 = vec3_key_unpack(b->value), m1 = vec3_key_unpack(b->slope_in);
    Vec3 c3, c2;
    vec3_add(&c3, &m0, &m1);
    vec3_add_scaled(&c3, &p1, -2.0f);
    vec3_add_scaled(&c3, &p0, 2.0f);
    vec3_scale(&c2, &m1, -1.0f);
    vec3_add_scaled(&c2, &m0, -2.0f);
    vec3_add_scaled(&c2, &p1, 3.0f);
    vec3_add_scaled(&c2, &p0, -3.0f);

    float t0 = tick_time(a->tick);
    float u = (t - t0) / (tick_time(b->tick) - t0);
    *t_slot = u;
    vec3_scale(out, &c3, u);
    vec3_add(out, out, &c2);
    vec3_scale_by(out, u);
    vec3_add_to(out, &m0);
    vec3_scale_by(out, u);
    vec3_add_to(out, &p0);
    return i;
}

void vecmath_glue_vec3_track_sample(void)
{
    g_eax = (uint32_t)vec3_track_sample(GUEST(const KeyTrack, g_ecx),
                                        GUEST(float, g_esp + 4u),
                                        GUEST(Vec3, guest_arg(1)), (int32_t)guest_arg(2));
    guest_return(12);
}

int vecmath_writes_arg1_vec3(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(1), sizeof(Vec3)); }

/* 0x000CD850: vec3_track_sample for keys of plain floats: the same search, curve and results, with
 * u left in the time argument's slot. One case is different: a start index equal to the count
 * gives the last key's value without a look at the time (the search would end there too). */
typedef struct {
    int16_t  tick;               /* +0x00 time in 1/60 s */
    uint16_t unknown_0x02;
    Vec3     value;              /* +0x04 */
    Vec3     slope_in;           /* +0x10 */
    Vec3     slope_out;          /* +0x1C */
} FloatVec3Key;
_Static_assert(sizeof(FloatVec3Key) == 40, "FloatVec3Key size");
_Static_assert(offsetof(FloatVec3Key, slope_out) == 0x1C, "FloatVec3Key layout");

static int32_t float_vec3_track_sample(const KeyTrack *track, float *t_slot, Vec3 *out, int32_t start)
{
    const FloatVec3Key *k = GUEST(const FloatVec3Key, track->keys_va);
    const float t = *t_slot;
    int32_t i;
    for (i = start; i < track->count; i++)
        if (t >= tick_time(k[i - 1].tick) && tick_time(k[i].tick) > t)
            break;
    if (i == track->count) {
        *out = k[track->count - 1].value;
        return i;
    }
    const Vec3 p0 = k[i - 1].value, m0 = k[i - 1].slope_out, p1 = k[i].value, m1 = k[i].slope_in;
    Vec3 c3, c2;
    vec3_add(&c3, &m0, &m1);
    vec3_add_scaled(&c3, &p1, -2.0f);
    vec3_add_scaled(&c3, &p0, 2.0f);
    vec3_scale(&c2, &m1, -1.0f);
    vec3_add_scaled(&c2, &m0, -2.0f);
    vec3_add_scaled(&c2, &p1, 3.0f);
    vec3_add_scaled(&c2, &p0, -3.0f);

    const float t0 = tick_time(k[i - 1].tick);
    const float u = (t - t0) / (tick_time(k[i].tick) - t0);
    *t_slot = u;
    vec3_scale(out, &c3, u);
    vec3_add(out, out, &c2);
    vec3_scale_by(out, u);
    vec3_add_to(out, &m0);
    vec3_scale_by(out, u);
    vec3_add_to(out, &p0);
    return i;
}

/* thiscall (t, out, start index); ret 0xC; eax = the index found */
void vecmath_glue_float_vec3_track_sample(void)
{
    g_eax = (uint32_t)float_vec3_track_sample(GUEST(const KeyTrack, g_ecx), GUEST(float, g_esp + 4u),
                                              GUEST(Vec3, guest_arg(1)), (int32_t)guest_arg(2));
    guest_return(12);
}

/* the value, and the time's slot (only when the time is within the keys) */
int vecmath_writes_float_vec3_track_sample(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(1), sizeof(Vec3));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(float));
}

/* 0x000CCDC0: the inverse of vec3_key_unpack. The three vec3s (arguments 0-2)
 * become the key's value, slope in and slope out, each component multiplied by
 * 1000 (the float at 0x00230330; the key unit is 0.001) as a single-precision
 * product, then truncated toward zero. The tick is not touched. Returns the
 * last truncation (the slope-out z). */
#define VEC3_KEY_SCALE_VA 0x00230330u   /* 1000.0f */

static int32_t vec3_pack_part(int16_t out[3], const float v[3], float scale)
{
    int32_t last = 0;
    for (int i = 0; i < 3; i++) {
        last = truncate_to_int(v[i] * scale);
        out[i] = (int16_t)(uint16_t)last;   /* the low 16 bits */
    }
    return last;
}

static int32_t vec3_key_pack(Vec3Key *k, const float *value, const float *slope_in,
                             const float *slope_out)
{
    const float scale = *GUEST(const float, VEC3_KEY_SCALE_VA);
    vec3_pack_part(k->value, value, scale);
    vec3_pack_part(k->slope_in, slope_in, scale);
    return vec3_pack_part(k->slope_out, slope_out, scale);
}

void vecmath_glue_vec3_key_pack(void)
{
    /* eax ends up holding the last truncation, as the original leaves it. */
    g_eax = (uint32_t)vec3_key_pack(GUEST(Vec3Key, g_ecx),
                                    GUEST(const float, guest_arg(0)),
                                    GUEST(const float, guest_arg(1)),
                                    GUEST(const float, guest_arg(2)));
    guest_return(12);
}

int vecmath_writes_vec3_key(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(Vec3Key)); }

/* 0x000162A0: out = a 4-vector scaled by the reciprocal of its own squared
 * length (x87, rounded at each step), with the xyz part negated:
 *   n = (x.x + y.y + z.z) + w.w       inv = 1 / n, or 1 when |n| < the threshold at
 *                                     0x0022684C (a NaN gives 1 / n)
 *   out.xyz = in.xyz * -inv,   out.w = inv * in.w
 * The reciprocal's conjugate of a quaternion-like value. */
#define SQUARED_LENGTH_FLOOR_VA 0x0022684Cu
#define ONE_VA 0x00225C28u

typedef struct { Vec3 xyz; float w; } Vec4Parts;

static void vec4_conjugate_over_length_sq(Vec4Parts *out, const Vec4Parts *in)
{
    float n = (float)x87_add(vec3_dot(&in->xyz, &in->xyz), x87_mul(in->w, in->w));
    float inv;
    uint16_t cc = x87_compare(scalar_abs(n), *GUEST(const float, SQUARED_LENGTH_FLOOR_VA));
    if ((cc & (X87_C0 | X87_C2)) == X87_C0)
        inv = 1.0f;                                          /* |n| < the floor */
    else
        inv = (float)x87_div(*GUEST(const float, ONE_VA), n);
    vec3_scale(&out->xyz, &in->xyz, (float)-(double)inv);
    out->w = (float)x87_mul(inv, in->w);
}

/* returns nothing; ecx = out, edx = in */
void vecmath_glue_vec4_conjugate_over_length_sq(void)
{
    vec4_conjugate_over_length_sq(GUEST(Vec4Parts, g_ecx), GUEST(const Vec4Parts, g_edx));
    guest_return(0);
}

int vecmath_writes_vec4_parts(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(Vec4Parts)); }

/* ------------------------------------------------------------ fast atan2 */

#define ATAN_EPS_VA      0x0023ABCCu   /* a float in the image, about 1.19e-7 */
#define ATAN_C2_VA       0x0023ABD8u   /* the polynomial's first coefficient */
#define ATAN_C4_VA       0x0023ABD4u   /* the polynomial's second coefficient */
#define ATAN_PI_VA       0x0023ABD0u   /* pi */
#define ATAN_HALF_PI_VA  0x00229E30u   /* pi / 2 */
#define ATAN_ZERO_VA     0x00225C20u   /* 0.0 */

/* 0x0017BAA0: atan2(y, x) in radians, the x87 way. With the smaller of |y|, |x|
 * over the larger plus eps, t = min / (max + eps); q = t*t, c = C2*q, and the
 * angle of t is w = (t - c) - C4*(q*t). w is taken from pi/2 when |y| > |x| (the
 * ratio was |x|/|y|), then from pi when x < 0, then negated when y < 0. Every
 * operation rounds to 24 bits (x87_*). The branches compare |y| with |x|, and x
 * and y with 0. */
static double fast_atan2(float y, float x)
{
    const double eps = *GUEST(const float, ATAN_EPS_VA);
    const double c2 = *GUEST(const float, ATAN_C2_VA);
    const double c4 = *GUEST(const float, ATAN_C4_VA);
    const double zero = *GUEST(const float, ATAN_ZERO_VA);
    const double ay = fabs(y), ax = fabs(x);
    uint16_t cc = x87_compare(ay, ax);
    const int y_not_greater = ((cc & X87_C0) != 0) != ((cc & X87_C3) != 0);
    double t, q, c, w;

    t = x87_div(y_not_greater ? ay : ax, x87_add(y_not_greater ? ax : ay, eps));
    q = x87_mul(t, t);
    c = x87_mul(c2, q);
    w = x87_sub(x87_sub(t, c), x87_mul(x87_mul(q, t), c4));
    if (!y_not_greater)
        w = x87_sub(*GUEST(const float, ATAN_HALF_PI_VA), w);
    cc = x87_compare(x, zero);
    if (((cc & X87_C0) != 0) != ((cc & X87_C2) != 0))      /* x < 0 */
        w = x87_sub(*GUEST(const float, ATAN_PI_VA), w);
    cc = x87_compare(y, zero);
    if (((cc & X87_C0) != 0) != ((cc & X87_C2) != 0))      /* y < 0 */
        w = -w;
    return w;
}

void vecmath_glue_fast_atan2(void)
{
    float y = STACK_FLOAT(0), x = STACK_FLOAT(1);
    double r = fast_atan2(y, x);
    uint16_t status;
    /* eax: the original's last fnstsw leaves the status word of the y-against-0
     * compare in ax (the result already on the stack); the upper half is kept. */
    x87_compare_pushed(r, y, *GUEST(const float, ATAN_ZERO_VA), &status);
    g_eax = (g_eax & 0xFFFF0000u) | status;
    guest_return(0);
    guest_return_st0(r);
}

/* ---------------------------------------------------------------- spheres */

#define SPHERE_COINCIDENT_VA 0x002276E8u   /* a float in the image: the squared distance taken as zero */
#define SPHERE_HALF_VA       0x00225C3Cu   /* 0.5 */

typedef struct {
    Vec3  center;                /* +0x00 */
    float radius;                /* +0x0C */
} Sphere4;
_Static_assert(sizeof(Sphere4) == 0x10, "Sphere4 layout");

/* 0x000D7330: grow sphere `self` to hold `other`. d is the distance between the
 * centres, d2 its square (x87). If d2 is not above the coincidence constant the
 * radius becomes the larger of the two and the centre stays. Else, when self
 * already holds other (r_self >= d + r_other, in x87) it is unchanged; when other
 * holds self (r_other > r_self + d, in SSE) self becomes other; otherwise the
 * radius is R = ((r_other + r_self) + d) * 0.5 and the centre moves
 * (R - r_self) / d of the way towards other. The argument slot the original
 * uses as scratch ends holding d2, d or R, whichever was stored last. Each
 * comparison branches as the original's (NaN takes the same branch). */
static void sphere_grow(Sphere4 *self, const Sphere4 *other, float *slot)
{
    const double coincident = *GUEST(const float, SPHERE_COINCIDENT_VA);
    const double half = *GUEST(const float, SPHERE_HALF_VA);
    Vec3 diff;
    float d2, d, big, sum_sse, grown;

    vec3_sub(&diff, &other->center, &self->center);
    d2 = (float)vec3_length_sq(&diff);
    *slot = d2;
    if (!((double)d2 > coincident)) {
        big = (self->radius > other->radius) ? self->radius : other->radius;
        self->radius = big;
        return;
    }
    d = (float)scalar_sqrt(d2);
    *slot = d;
    if (self->radius > x87_add(d, other->radius))
        return;
    sum_sse = self->radius + d;
    if (other->radius > sum_sse) {
        *self = *other;
        return;
    }
    grown = (float)((other->radius + self->radius + d) * (float)half);
    *slot = grown;
    vec3_add_scaled(&self->center, &diff, (grown - self->radius) / d);
    self->radius = grown;
}

/* Thiscall, ret 4: ecx = self; stack arg = the other sphere. eax on return is
 * self (the original's `mov eax, esi`). The argument slot is written last, as the
 * original's scratch store is. */
void vecmath_glue_sphere_grow(void)
{
    uint32_t other = guest_arg(0);
    float slot;
    sphere_grow(GUEST(Sphere4, g_ecx), GUEST(const Sphere4, other), &slot);
    *GUEST(float, g_esp + 4u) = slot;
    g_eax = g_ecx;
    guest_return(4);
}

int vecmath_writes_sphere_grow(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Sphere4));
    return add_write_range(out, max, n, g_esp + 4u, 4);
}

/* 0x000D71B0: out = the smallest sphere that holds both `self` and `other`, as
 * sphere_grow works it out (same tests, same arithmetic) but written to a third
 * sphere. Where sphere_grow leaves self alone, out is a copy of self; where
 * self becomes other, out is a copy of other. The argument slot the original
 * uses as scratch (other's) ends holding d2 or d. */
static void sphere_merge(Sphere4 *out, const Sphere4 *self, const Sphere4 *other, float *slot)
{
    const double coincident = *GUEST(const float, SPHERE_COINCIDENT_VA);
    const double half = *GUEST(const float, SPHERE_HALF_VA);
    Vec3 diff, center;
    float d2, d, sum_sse, grown;

    vec3_sub(&diff, &other->center, &self->center);
    d2 = (float)vec3_length_sq(&diff);
    *slot = d2;
    if (!((double)d2 > coincident)) {
        out->center = self->center;
        out->radius = (self->radius > other->radius) ? self->radius : other->radius;
        return;
    }
    d = (float)scalar_sqrt(d2);
    *slot = d;
    if (self->radius > x87_add(d, other->radius)) {
        *out = *self;
        return;
    }
    sum_sse = self->radius + d;
    if (other->radius > sum_sse) {
        *out = *other;
        return;
    }
    grown = (float)((other->radius + self->radius + d) * (float)half);
    center = self->center;
    vec3_add_scaled(&center, &diff, (grown - self->radius) / d);
    out->center = center;
    out->radius = grown;
}

/* Thiscall, ret 8: ecx = self; arguments: out, other. eax on return is out. */
void vecmath_glue_sphere_merge(void)
{
    uint32_t out = guest_arg(0);
    float slot;
    sphere_merge(GUEST(Sphere4, out), GUEST(const Sphere4, g_ecx), GUEST(const Sphere4, guest_arg(1)), &slot);
    *GUEST(float, g_esp + 8u) = slot;
    g_eax = out;
    guest_return(8);
}

int vecmath_writes_sphere_merge(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(Sphere4));
    return add_write_range(out, max, n, g_esp + 8u, 4);
}

/* ---------------------------------------------------------- follow a node */

#define FOLLOW_ENGINE_VA   0x00286768u  /* the engine singleton: +0x303C freezes */
#define FOLLOW_FROZEN_OFF  0x303Cu
#define FOLLOW_MSG_ID      0xFAEBB4DCu  /* the message this step acts on */
#define FOLLOW_ONE_VA      0x00225C28u  /* 1.0f */

typedef struct {
    uint8_t  unknown_0x00[0x20];
    Vec3     position;           /* +0x20 */
} FollowNode;
_Static_assert(offsetof(FollowNode, position) == 0x20, "FollowNode layout");

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t node;               /* +0x10  FollowNode *: the followed node */
    uint8_t  unknown_0x14[0x40 - 0x14];
    Vec3     velocity;           /* +0x40  (position - prev) / dt */
    Vec3     prev;               /* +0x4C  the position at the last step */
} FollowStep;
_Static_assert(offsetof(FollowStep, velocity) == 0x40, "FollowStep layout");
_Static_assert(offsetof(FollowStep, prev) == 0x4C, "FollowStep layout");

typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t id;                 /* +4 */
    float    dt;                 /* +8 */
} FollowMsg;
_Static_assert(offsetof(FollowMsg, id) == 4 && offsetof(FollowMsg, dt) == 8, "FollowMsg layout");

/* 0x0007B880: on the message FOLLOW_MSG_ID, while the engine is not frozen, the
 * step's velocity becomes (node.position - prev) * (1 / dt) and prev takes the
 * node's position. The original then calls 0x000C7E80, a bare return that
 * takes one argument and does nothing, so there is nothing to call here. Returns the node's position, or NULL when the step
 * did not run. */
static const Vec3 *follow_step(FollowStep *s, const FollowMsg *m)
{
    const uint8_t frozen = *GUEST(const uint8_t, GUEST_U32(FOLLOW_ENGINE_VA) + FOLLOW_FROZEN_OFF);
    if (frozen || m->id != FOLLOW_MSG_ID)
        return NULL;
    const Vec3 *pos = &GUEST(const FollowNode, s->node)->position;
    const float inv = (float)x87_div(*GUEST(const float, FOLLOW_ONE_VA), (double)m->dt);
    vec3_sub(&s->velocity, pos, &s->prev);
    vec3_scale(&s->velocity, &s->velocity, inv);
    s->prev = *pos;
    return pos;
}

/* Thiscall, ret 4: ecx = the step, stack arg = the message. When the step runs,
 * eax, ecx and edx end as the node's z, x and y bits (the original's residue);
 * otherwise eax is the engine pointer and ecx the step, edx is kept. The
 * argument is popped by the return (the 4). */
void vecmath_glue_follow_step(void)
{
    const uint32_t self = g_ecx;
    const Vec3 *pos = follow_step(GUEST(FollowStep, self), GUEST(const FollowMsg, guest_arg(0)));
    if (pos) {
        g_eax = float_bits(pos->z);
        g_ecx = float_bits(pos->x);
        g_edx = float_bits(pos->y);
    } else {
        g_eax = GUEST_U32(FOLLOW_ENGINE_VA);
        g_ecx = self;
    }
    guest_return(4);
}

int vecmath_writes_follow_step(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x40u, 0x18);
}

/* ------------------------------------------------------------- ease toward */

#define EASE_EPS_VA 0x00229E24u      /* 1e-4f: the "close enough" band */

/* The branch tests read the condition codes through ah, as the original does:
 * C0 is bit 0, C2 bit 2 and C3 bit 6 of ah. */
#define AH_C0 0x01u
#define AH_C2 0x04u
#define AH_C3 0x40u

/* 0x00053FF0 (stdcall, four float args: v, target, rate, dt). If v is within
 * the band of target, the answer is target. Otherwise the step s = rate * dt is
 * taken towards target: when target <= v, the answer is v - s unless that is
 * still at or above target, then target; when target > v, the answer is v + s
 * unless target is above it, then target. Every compare follows the x87's
 * condition codes, unordered included. The x87 stack is left as it was. */
static double ease_toward(float v, float target, float rate, float dt)
{
    const double eps = *GUEST(const float, EASE_EPS_VA);
    const double d = scalar_abs((float)x87_sub((double)v, (double)target));
    const uint16_t band = x87_compare(d, eps) >> 8;
    /* jp: the compare was greater or unordered */
    const uint32_t f = band & (AH_C0 | AH_C3);
    const int jp = (f == 0 || f == (AH_C0 | AH_C3));
    if (!jp)
        return target;

    const double s = x87_mul((double)rate, (double)dt);
    const uint16_t c1 = x87_compare((double)target, (double)v) >> 8;
    if (c1 & (AH_C0 | AH_C3)) {
        /* target <= v, or unordered: the answer is v - s, unless target is below it */
        const double t = x87_sub((double)v, s);
        const uint16_t c2 = x87_compare((double)target, t) >> 8;
        const uint32_t g = c2 & (AH_C0 | AH_C2);
        const int jnp = (g == AH_C0 || g == AH_C2);   /* exactly one of C0, C2 */
        return jnp ? t : target;
    }
    /* target > v: the answer is v + s, unless target is above it */
    const double t = x87_add(s, (double)v);
    const uint16_t c2 = x87_compare((double)target, t) >> 8;
    return ((c2 & (AH_C0 | AH_C3)) == 0) ? t : target;
}

/* Stdcall, ret 0x10: the answer in ST0. The original's eax residue (the status
 * word of its last compare) is not reproduced here. */
void vecmath_glue_ease_toward(void)
{
    const float v = *GUEST(const float, g_esp + 4u);
    const float target = *GUEST(const float, g_esp + 8u);
    const float rate = *GUEST(const float, g_esp + 0xCu);
    const float dt = *GUEST(const float, g_esp + 0x10u);
    guest_return(0x10);
    guest_return_st0(ease_toward(v, target, rate, dt));
}

/* ------------------------------------------------- a cross-and-dot pair */

/* 0x0018CFB0 (stdcall, two Vec4 args a, b; the callee pops both). The original reads and
 * writes through the pointers in a fixed order, so out may alias either input:
 *   out.xyz = cross(b, a)                          (stored first)
 *   out.xyz += (-a.w) * b.xyz                       (a.w, b read again)
 *   out.xyz += b.w * a.xyz                          (b.w, a read again)
 *   out.w   = ((p0 + p2) + (p1 + p3)), p = a * b    (a, b read again)
 * Every operation is single precision. */
static float quat_pair_dot(const Vec4 *a, const Vec4 *b)
{
    const Vec4 a2 = *a, b2 = *b;
    const float p0 = a2.x * b2.x, p1 = a2.y * b2.y, p2 = a2.z * b2.z, p3 = a2.w * b2.w;
    const float s0 = p0 + p2, s1 = p1 + p3;
    return s0 + s1;
}

static void quat_cross_dot(Vec4 *out, const Vec4 *a, const Vec4 *b)
{
    const Vec4 a0 = *a, b0 = *b;
    out->x = (b0.y * a0.z) - (b0.z * a0.y);
    out->y = (b0.z * a0.x) - (b0.x * a0.z);
    out->z = (b0.x * a0.y) - (b0.y * a0.x);
    out->w = (b0.w * a0.w) - (b0.w * a0.w);

    const float s = -a->w;
    const Vec4 bb = *b;
    out->x = out->x + (s * bb.x);
    out->y = out->y + (s * bb.y);
    out->z = out->z + (s * bb.z);

    const Vec4 aa = *a;
    const float bw = b->w;
    out->x = out->x + (bw * aa.x);
    out->y = out->y + (bw * aa.y);
    out->z = out->z + (bw * aa.z);

    out->w = quat_pair_dot(a, b);
}

/* Stdcall, ret 8. The residue is the original's: the first register holds out, the
 * next the bits of out.w, the one after that the address of the local slot. */
void vecmath_glue_quat_cross_dot(void)
{
    const uint32_t out = g_ecx;
    const uint32_t a = guest_arg(0), b = guest_arg(1);
    quat_cross_dot(GUEST(Vec4, out), GUEST(const Vec4, a), GUEST(const Vec4, b));
    /* the local slot: ((entry esp - 4) & ~15) - 4 */
    const uint32_t slot = ((g_esp - 4u) & ~0xFu) - 4u;
    g_edx = GUEST_U32(out + 0xCu);
    g_eax = slot;
    guest_return(8);
}

int vecmath_writes_quat_cross_dot(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Vec4));   /* not the local below esp: dead once it returns */
}

/* 0x000D4D50: are two points within `tolerance` of each other on every axis?
 * Each |a - b| (the difference in SSE single, then scalar_abs) is compared with
 * the tolerance by the x87; one beyond it, or a NaN, answers false at once. */
static bool points_within_tolerance(const Vec3 *a, const Vec3 *b, float tolerance)
{
    const float da[3] = { a->x - b->x, a->y - b->y, a->z - b->z };
    for (int i = 0; i < 3; i++)
        if (!((double)tolerance >= scalar_abs(da[i])))
            return false;
    return true;
}

/* a in ecx, b in edx, the tolerance on the stack (callee pops it) */
void vecmath_glue_points_within_tolerance(void)
{
    g_eax = points_within_tolerance(GUEST(const Vec3, g_ecx), GUEST(const Vec3, g_edx), STACK_FLOAT(0));
    guest_return(4);
}

/* 0x000D4CF0: points_within_tolerance for two 2D points. */
static bool vec2_within_tolerance(const Vec2 *a, const Vec2 *b, float tolerance)
{
    const float da[2] = { a->x - b->x, a->y - b->y };
    for (int i = 0; i < 2; i++)
        if (!((double)tolerance >= scalar_abs(da[i])))
            return false;
    return true;
}

/* a in ecx, b in edx, the tolerance on the stack (callee pops it) */
void vecmath_glue_vec2_within_tolerance(void)
{
    g_eax = vec2_within_tolerance(GUEST(const Vec2, g_ecx), GUEST(const Vec2, g_edx), STACK_FLOAT(0));
    guest_return(4);
}

/* 0x000C8490: the mass properties of a solid box from its half-extents and a
 * mass: its volume, the mass, a centre of mass at the origin and the diagonal
 * inertia. A mass that is not above zero (NaN is) builds nothing.
 *   inertia_x = (y*y + z*z) * (mass * 1/3), and likewise for y and z
 *   volume    = z * y * x * 8 */
#define BOX_ONE_THIRD_VA 0x00232958u    /* 1/3 */
#define BOX_EIGHT_VA     0x002288F4u    /* 8.0 */

typedef struct {
    float volume;                /* +0x00 */
    float mass;                  /* +0x04 */
    float unknown_0x08[2];
    float centre_of_mass[4];     /* +0x10: left at zero */
    float inertia[3][4];         /* +0x20: rows of the diagonal inertia tensor */
} BoxMassProperties;
_Static_assert(offsetof(BoxMassProperties, inertia) == 0x20 && sizeof(BoxMassProperties) == 0x50, "BoxMassProperties layout");

static bool box_mass_properties(const Vec3 *half, float mass, BoxMassProperties *out)
{
    const float third = *GUEST(const float, BOX_ONE_THIRD_VA);
    double scaled, xx, yy, zz;
    float xx_stored, yy_stored;
    if (mass <= 0.0f)
        return false;
    scaled = x87_mul(mass, third);
    zz = x87_mul(half->z, half->z);
    yy = x87_mul(half->y, half->y);
    yy_stored = (float)yy;
    xx = x87_mul(half->x, half->x);
    xx_stored = (float)xx;
    memset(out->centre_of_mass, 0, sizeof out->centre_of_mass);
    memset(out->inertia, 0, sizeof out->inertia);
    out->inertia[0][0] = (float)x87_mul(x87_add(yy, zz), scaled);
    out->inertia[1][1] = (float)x87_mul(x87_add(xx, zz), scaled);
    out->inertia[2][2] = (float)x87_mul(x87_add(xx_stored, yy_stored), scaled);
    out->mass = mass;
    out->volume = (float)x87_mul(x87_mul(x87_mul(half->z, half->y), half->x), *GUEST(const float, BOX_EIGHT_VA));
    return true;
}

/* cdecl: (half-extents, mass, out); the result is 0 when it built the box, else 1 */
void vecmath_glue_box_mass_properties(void)
{
    float mass;
    uint32_t bits = guest_arg(1);
    memcpy(&mass, &bits, sizeof mass);
    g_eax = box_mass_properties(GUEST(const Vec3, guest_arg(0)), mass, GUEST(BoxMassProperties, guest_arg(2))) ? 0u : 1u;
    guest_return(0);
}

int vecmath_writes_box_mass_properties(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(2), sizeof(BoxMassProperties));
}

/* 0x000CCF10: pack four floats into three 16-bit words as 12-bit fixed point
 * (each float * 2000, truncated, low 12 bits kept). Words 1, 2 and 3 take the
 * first, third and fourth value in their low 12 bits; the second value is
 * split in three nibbles that fill the top 4 bits of words 1, 2 and 3. Word 0
 * is not touched.
 * The original builds the second value in its own argument slot (the low 12
 * bits of the slot are replaced, the rest keep the pointer; kept). */
#define PACK12_SCALE_VA 0x00232998u   /* 2000.0f */

typedef struct { uint16_t word[4]; } Packed12;

static void pack_four_12bit(Packed12 *out, const float v[4], uint32_t *second_slot)
{
    const float scale = *GUEST(const float, PACK12_SCALE_VA);
    uint32_t q[4];
    for (int i = 0; i < 4; i++)
        q[i] = (uint32_t)truncate_to_int(v[i] * scale) & 0xFFFu;
    *second_slot = (*second_slot & ~0xFFFu) | q[1];
    out->word[1] = (uint16_t)(q[0] | ((q[1] & 0xFu) << 12));
    out->word[2] = (uint16_t)(q[2] | (((q[1] >> 4) & 0xFu) << 12));
    out->word[3] = (uint16_t)(q[3] | (((q[1] >> 8) & 0xFu) << 12));
}

void vecmath_glue_pack_four_12bit(void)
{
    Packed12 *out = GUEST(Packed12, g_ecx);
    uint32_t *slot = GUEST(uint32_t, g_esp + 4u);
    pack_four_12bit(out, GUEST(const float, guest_arg(0)), slot);
    /* residue: eax is left holding the slot's nibbles around the first value */
    g_eax = (out->word[1] & 0xF00u) | (*slot << 12) | (*slot & 0xFFu);
    guest_return(4);
}

int vecmath_writes_pack_four_12bit(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Packed12));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* 0x000B0C40: a 0..200 closeness score of the object's position (+4) to a probe:
 * the object's offset from `origin` is tested against two directions.
 *   along   = dot(offset, axis_a); behind the probe (negative) it is multiplied by -3
 *   along   = along - margin; below zero it counts as 0 (kept in the scratch slot)
 *   beyond 200 along the first direction: returns -1.
 *   across  = max(|dot(offset, axis_b)| - margin, 0) * 1.5
 *   score   = across + along; above 200: -1, else 200 - score.
 * Every step is rounded as the x87 does. The original keeps `along` in its own first
 * argument slot (`scratch`, which held origin's address; kept). */
#define SCORE_BEHIND_FACTOR_VA 0x00230674u   /* -3.0f */
#define SCORE_LIMIT_VA         0x00230650u   /* 200.0f */
#define SCORE_ACROSS_WEIGHT_VA 0x00226304u   /* 1.5f */

typedef struct {
    uint32_t unknown_0x00;
    Vec3 position;              /* +0x04 */
    uint8_t unknown_0x10[0x0C];
    float margin;               /* +0x1C */
} ScoredObject;
_Static_assert(offsetof(ScoredObject, position) == 4, "ScoredObject layout");
_Static_assert(offsetof(ScoredObject, margin) == 0x1C, "ScoredObject layout");

static double probe_closeness_score(const ScoredObject *obj, const Vec3 *origin, const Vec3 *axis_a,
                                    const Vec3 *axis_b, float *scratch)
{
    const double behind = *GUEST(const float, SCORE_BEHIND_FACTOR_VA);
    const double limit = *GUEST(const float, SCORE_LIMIT_VA);
    const double weight = *GUEST(const float, SCORE_ACROSS_WEIGHT_VA);
    Vec3 offset;
    double along, across;
    vec3_sub(&offset, &obj->position, origin);
    along = vec3_dot(&offset, axis_a);
    if (along < 0.0)
        along = x87_mul(along, behind);
    along = x87_sub(along, obj->margin);
    if (along < 0.0) {
        *scratch = 0.0f;
    } else {
        *scratch = (float)along;
        if (along > limit)
            return -1.0;
    }
    across = x87_sub(scalar_abs((float)vec3_dot(&offset, axis_b)), obj->margin);
    if (across < 0.0)
        across = 0.0;
    across = x87_add(x87_mul(across, weight), *scratch);
    if (across > limit)
        return -1.0;
    return x87_sub(limit, across);
}

void vecmath_glue_probe_closeness_score(void)
{
    double score = probe_closeness_score(GUEST(const ScoredObject, g_ecx), GUEST(const Vec3, guest_arg(0)),
                                         GUEST(const Vec3, guest_arg(1)), GUEST(const Vec3, guest_arg(2)),
                                         GUEST(float, g_esp + 4u));
    guest_return(12);
    guest_return_st0(score);
}

int vecmath_writes_probe_closeness_score(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* ---------------------------------------------------------------- colour ramp */

/* 0x001A3400: fill entries [first, last] of a colour ramp (a header dword,
 * then packed 32-bit colours) with a straight blend from colour `from` to
 * colour `to`, both float vectors {x, y, z, w} in 0..1:
 *   step = (to - from) * (1 / (last - first));  colour_i = from + i step
 * Each entry packs the four channels as bytes, w in the top byte down to x in
 * the low byte, each byte the low byte of (channel * 255) converted by the C
 * runtime's float-to-int (0x00139AF0, on the x87). An empty range (first >
 * last, signed) writes nothing. The two working colours are the routine's own
 * locals, at the guest address the glue passes (the helpers take them by
 * address). Arguments first, last, from, to; callers ignore the result. */
#define CRT_FTOL_VA          0x00139AF0u
#define COLOUR_CHANNEL_MAX_VA 0x002342B8u   /* 255.0f */
#define VEC4_SUB_VA          0x000D4860u
#define VEC4_SCALE_BY_VA     0x000D4AD0u
#define VEC4_ADD_TO_VA       0x000D47E0u

typedef struct { uint32_t unknown_0x00; uint32_t colours[1]; } ColourRamp;   /* entries from +0x04 */
_Static_assert(offsetof(ColourRamp, colours) == 4, "ColourRamp layout");

typedef struct { Vec4 colour, step; } RampWorking;

/* the low byte of the runtime's float-to-int of (channel * 255) */
static uint32_t colour_channel_byte(float channel)
{
    guest_push_st0(x87_mul((double)channel, (double)*GUEST(float, COLOUR_CHANNEL_MAX_VA)));
    return guest_call(CRT_FTOL_VA, 0, 0, 0, NULL) & 0xFFu;
}

static void colour_ramp_fill(ColourRamp *ramp, int32_t first, int32_t last, uint32_t from_va,
                             uint32_t to_va, uint32_t working_va)
{
    RampWorking *w = GUEST(RampWorking, working_va);
    uint32_t colour_va = working_va + offsetof(RampWorking, colour);
    uint32_t step_va = working_va + offsetof(RampWorking, step);
    float inv_span = *GUEST(float, GAME_FLOAT_1_VA) / ((float)last - (float)first);
    uint32_t inv_span_bits;
    uint32_t arg;
    memcpy(&inv_span_bits, &inv_span, sizeof inv_span_bits);
    arg = from_va;
    guest_call(VEC4_SUB_VA, step_va, to_va, 1, &arg);               /* step = to - from */
    guest_call(VEC4_SCALE_BY_VA, step_va, to_va, 1, &inv_span_bits);
    w->colour = *GUEST(const Vec4, from_va);
    if (first > last)
        return;
    for (uint32_t i = 0, n = (uint32_t)(last - first) + 1u; i < n; i++) {
        uint32_t packed = colour_channel_byte(w->colour.w) << 24;
        packed |= colour_channel_byte(w->colour.z) << 16;
        packed |= colour_channel_byte(w->colour.y) << 8;
        packed |= colour_channel_byte(w->colour.x);
        ramp->colours[first + i] = packed;
        guest_call(VEC4_ADD_TO_VA, colour_va, step_va, 0, NULL);
    }
}

void vecmath_glue_colour_ramp_fill(void)
{
    uint32_t entry = g_esp;
    int32_t first = (int32_t)guest_arg(0), last = (int32_t)guest_arg(1);
    uint32_t from_va = guest_arg(2), to_va = guest_arg(3);
    /* the two working colours are 0x20 bytes of locals below the return address */
    g_esp = entry - sizeof(RampWorking);
    colour_ramp_fill(GUEST(ColourRamp, g_ecx), first, last, from_va, to_va, g_esp);
    g_esp = entry;
    guest_return(16);   /* eax left as it is: the original's is residue of the last callee, callers ignore it */
}

int vecmath_writes_colour_ramp_fill(GuestRange *out, int max)
{
    int32_t first = (int32_t)guest_arg(0), last = (int32_t)guest_arg(1);
    if (first > last)
        return 0;
    if ((uint32_t)(last - first) >= 8192u)
        return -1;   /* more entries than the harness can hold */
    return add_write_range(out, max, 0, g_ecx + offsetof(ColourRamp, colours) + 4u * (uint32_t)first,
                           4u * ((uint32_t)(last - first) + 1u));
}

/* 0x001A3500: construct a colour ramp object (vtable 0x002400B8, where colour_ramp_fill has
 * its header dword) and fill its 256 entries with a blend from opaque black to opaque white.
 * The two end colours are the original's own locals, at `ends_va`. */
#define VTABLE_2400B8        0x002400B8u
#define COLOUR_RAMP_FILL_VA  0x001A3400u
enum { COLOUR_RAMP_LAST = 0xFF };

typedef struct { Vec4 white, black; } RampEnds;

static void colour_ramp_construct(uint32_t self, uint32_t ends_va)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    RampEnds *ends = GUEST(RampEnds, ends_va);
    const uint32_t args[4] = { 0, COLOUR_RAMP_LAST,
                               ends_va + (uint32_t)offsetof(RampEnds, black),
                               ends_va + (uint32_t)offsetof(RampEnds, white) };

    GUEST(ColourRamp, self)->unknown_0x00 = VTABLE_2400B8;
    ends->white = (Vec4){ one, one, one, one };
    ends->black = (Vec4){ 0.0f, 0.0f, 0.0f, one };
    guest_thiscall(COLOUR_RAMP_FILL_VA, self, 4, args);
}

/* thiscall, no arguments; eax = this. The end colours are the 0x20 bytes below the return
 * address, with one saved register under them at the call. */
void vecmath_glue_colour_ramp_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const uint32_t ends = entry - (uint32_t)sizeof(RampEnds);
    g_esp = ends - 4u;
    colour_ramp_construct(self, ends);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

int vecmath_writes_colour_ramp_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx,
                           (uint32_t)offsetof(ColourRamp, colours) + (COLOUR_RAMP_LAST + 1u) * (uint32_t)sizeof(uint32_t));
}

/* 0x000FC600 / 0x000FC620: out = a + (b - a) * t for two (four) components, and return out
 * (the plain versions at 0x000D4BC0 / 0x000D4C70 return b). */
static Vec2 *vec2_lerp_to(Vec2 *out, const Vec2 *a, const Vec2 *b, float t)
{
    vec2_lerp(out, a, b, t);
    return out;
}

static Vec4 *vec4_lerp_to(Vec4 *out, const Vec4 *a, const Vec4 *b, float t)
{
    vec4_lerp(out, a, b, t);
    return out;
}

/* (out, a, b, t); ret 0x10; the result is out. */
void vecmath_glue_vec2_lerp_to(void)
{
    (void)vec2_lerp_to(VEC2(guest_arg(0)), VEC2(guest_arg(1)), VEC2(guest_arg(2)), STACK_FLOAT(3));
    g_eax = guest_arg(0);
    guest_return(16);
}

void vecmath_glue_vec4_lerp_to(void)
{
    (void)vec4_lerp_to(VEC4(guest_arg(0)), VEC4(guest_arg(1)), VEC4(guest_arg(2)), STACK_FLOAT(3));
    g_eax = guest_arg(0);
    guest_return(16);
}

/* 0x000FA330 / 0x00060740: the value of a keyed track of 4-component (2-component) vectors
 * at a time t. Each key holds its time, the reciprocal of the time since the key before it
 * (its rate) and its value. Between two keys the value is
 *   previous + (key - previous) * ((t - previous.time) * key.rate)
 * A t at or before the first key (or a NaN, or a track of one key) gives the first key's
 * value; a t after the last key gives the last key's. The two differ in the arithmetic of
 * the fraction: SSE for four components, x87 for two. */
#define VEC4_LERP_TO_VA 0x000FC620u
#define VEC2_LERP_TO_VA 0x000FC600u

typedef struct { float time, rate; Vec4 value; } Vec4Key;
typedef struct { float time, rate; Vec2 value; } Vec2Key;
typedef struct { uint32_t keys, unknown_0x04, count; } VectorKeyTrack;   /* keys: Vec4Key[] or Vec2Key[] */
_Static_assert(sizeof(Vec4Key) == 0x18, "Vec4Key size");
_Static_assert(sizeof(Vec2Key) == 0x10, "Vec2Key size");
_Static_assert(offsetof(VectorKeyTrack, count) == 8, "VectorKeyTrack layout");

/* Where t falls. True: between key *index and the next. False: *index is the key whose
 * value is the answer. Both key types start with their time. */
static bool vector_track_find(const VectorKeyTrack *track, uint32_t key_size, float t, uint32_t *index)
{
    *index = 0;
    if (!(t > *GUEST(const float, track->keys)))
        return false;
    for (uint32_t i = 1; i < track->count; i++) {
        if (*GUEST(const float, track->keys + i * key_size) >= t)
            return true;
        *index = i;
    }
    return false;
}

static void vector_track_lerp(uint32_t lerp_va, uint32_t track_va, uint32_t out, uint32_t from,
                              uint32_t to, float fraction)
{
    uint32_t args[4] = { out, from, to, 0 };
    memcpy(&args[3], &fraction, sizeof fraction);
    guest_thiscall(lerp_va, track_va, 4, args);
}

static void vec4_track_value(uint32_t track_va, uint32_t out, float t)
{
    const VectorKeyTrack *track = GUEST(const VectorKeyTrack, track_va);
    uint32_t i;
    const bool between = vector_track_find(track, sizeof(Vec4Key), t, &i);
    const uint32_t key_va = track->keys + i * (uint32_t)sizeof(Vec4Key);
    const Vec4Key *key = GUEST(const Vec4Key, key_va);

    if (between)
        vector_track_lerp(VEC4_LERP_TO_VA, track_va, out, key_va + (uint32_t)offsetof(Vec4Key, value),
                          key_va + (uint32_t)(sizeof(Vec4Key) + offsetof(Vec4Key, value)),
                          (t - key[0].time) * key[1].rate);
    else
        *GUEST(Vec4, out) = key->value;
}

static void vec2_track_value(uint32_t track_va, uint32_t out, float t)
{
    const VectorKeyTrack *track = GUEST(const VectorKeyTrack, track_va);
    uint32_t i;
    const bool between = vector_track_find(track, sizeof(Vec2Key), t, &i);
    const uint32_t key_va = track->keys + i * (uint32_t)sizeof(Vec2Key);
    const Vec2Key *key = GUEST(const Vec2Key, key_va);

    if (between)
        vector_track_lerp(VEC2_LERP_TO_VA, track_va, out, key_va + (uint32_t)offsetof(Vec2Key, value),
                          key_va + (uint32_t)(sizeof(Vec2Key) + offsetof(Vec2Key, value)),
                          (float)x87_mul(x87_sub(t, key[0].time), key[1].rate));
    else
        *GUEST(Vec2, out) = key->value;
}

/* thiscall, (out, t); ret 8; eax = out on every path (the interpolation returns it too) */
void vecmath_glue_vec4_track_value(void)
{
    const uint32_t out = guest_arg(0);
    vec4_track_value(g_ecx, out, STACK_FLOAT(1));
    g_eax = out;
    guest_return(8);
}

void vecmath_glue_vec2_track_value(void)
{
    const uint32_t out = guest_arg(0);
    vec2_track_value(g_ecx, out, STACK_FLOAT(1));
    g_eax = out;
    guest_return(8);
}

/* 0x00060C10: play a 2-vector track forwards and back. The phase moves by dt * rate; past
 * either end of [0, 1] it stops at the end and the rate turns round, or becomes 0 when one
 * bounce was left; a count of 0 bounces for ever. The value at the new phase goes to *out
 * (0x00060740). Returns false, writing nothing, when the rate is 0. */
#define VEC2_TRACK_VALUE_VA 0x00060740u          /* thiscall (track), (out, t) */
typedef struct {
    uint32_t track;              /* +0x00  VectorKeyTrack * */
    float    rate;               /* +0x04  phase a second */
    float    phase;              /* +0x08 */
    int32_t  bounces;            /* +0x0C  left before it stops; 0: no limit */
} BouncingTrack;
_Static_assert(offsetof(BouncingTrack, bounces) == 0x0C, "BouncingTrack layout");

static bool bouncing_track_step(BouncingTrack *player, uint32_t out, float dt)
{
    const float zero = *GUEST(const float, GAME_FLOAT_0_VA), one = *GUEST(const float, GAME_FLOAT_1_VA);
    if (player->rate == zero)
        return false;
    const double phase = x87_add(x87_mul(dt, player->rate), player->phase);
    const bool past_end = phase > one, before_start = phase < zero;
    player->phase = past_end ? 1.0f : before_start ? 0.0f : (float)phase;
    if (past_end || before_start) {
        player->rate = player->bounces == 1 ? zero : -player->rate;
        if (player->bounces)
            player->bounces--;
    }
    uint32_t args[2] = { out, 0 };
    memcpy(&args[1], &player->phase, sizeof player->phase);
    guest_call(VEC2_TRACK_VALUE_VA, player->track, out, 2, args);
    return true;
}

/* thiscall, (out, dt); ret 8; the answer is al only */
void vecmath_glue_bouncing_track_step(void)
{
    const bool moved = bouncing_track_step(GUEST(BouncingTrack, g_ecx), guest_arg(0), STACK_FLOAT(1));
    g_eax = (g_eax & ~0xFFu) | (uint32_t)moved;
    guest_return(8);
}

int vecmath_writes_bouncing_track_step(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(BouncingTrack, rate),
                            (uint32_t)(sizeof(BouncingTrack) - offsetof(BouncingTrack, rate)));
    return add_write_range(out, max, n, guest_arg(0), sizeof(Vec2));
}

/* ---------------------------------------------------------------- appending a timed key */

/* A key of a time-ordered track of 4-vectors: its time, the reciprocal of the step from the key
 * before it (0 for the first), and the value. */
typedef struct { float time; float inverse_step; uint32_t value[4]; } TimedKey;
_Static_assert(sizeof(TimedKey) == 0x18, "TimedKey layout");

typedef struct { uint32_t keys; uint32_t capacity; uint32_t count; } TimedTrack;     /* keys: TimedKey[capacity] */
_Static_assert(offsetof(TimedTrack, count) == 8, "TimedTrack layout");

/* 0x000FC640: append a key with the given time and value to the track. Refused (false) when the
 * track is full or the time is not after the last key's; the key's inverse step is
 * 1 / (time - the last key's time), or 0 for the first key. */
static bool timed_track_append(TimedTrack *track, float time, uint32_t value_va)
{
    TimedKey *keys = GUEST(TimedKey, track->keys);
    TimedKey *key;

    if (track->count >= track->capacity)
        return false;
    if (track->count != 0 && !(time > keys[track->count - 1].time))
        return false;
    key = &keys[track->count];
    key->time = time;
    key->inverse_step = track->count != 0 ? *GUEST(const float, GAME_FLOAT_1_VA) / (time - keys[track->count - 1].time) : 0.0f;
    memcpy(key->value, GUEST(const uint32_t, value_va), sizeof key->value);
    track->count++;
    return true;
}

/* thiscall, (time as a float, the 4-vector's address); ret 8; the callers read al only */
void vecmath_glue_timed_track_append(void)
{
    bool appended = timed_track_append(GUEST(TimedTrack, g_ecx), STACK_FLOAT(0), guest_arg(1));
    g_eax = (g_eax & ~0xFFu) | (appended ? 1u : 0u);
    guest_return(8);
}

/* the count, and the new key when it can be appended */
int vecmath_writes_timed_track_append(GuestRange *out, int max)
{
    const TimedTrack *track = GUEST(const TimedTrack, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(TimedTrack, count), sizeof(uint32_t));

    if (track->count >= track->capacity)
        return n;
    return add_write_range(out, max, n, track->keys + track->count * (uint32_t)sizeof(TimedKey), sizeof(TimedKey));
}

/* 0x000D5EF0: the unit quaternion of a rotation given by three angles: they make a 4x4
 * rotation matrix (0x000D6370) in a scratch block of the frame, which the matrix-to-
 * quaternion conversion (0x000D5710) turns into the quaternion at the destination. */
#define EULER_TO_MATRIX_VA 0x000D6370u   /* ecx = the matrix to fill, edx = the angles */
#define MATRIX_TO_QUAT_VA  0x000D5710u   /* ecx = the quaternion, edx = the matrix */

static void quat_from_euler(uint32_t quat, uint32_t angles, uint32_t scratch)
{
    guest_call(EULER_TO_MATRIX_VA, scratch, angles, 0, NULL);
    guest_call(MATRIX_TO_QUAT_VA, quat, scratch, 0, NULL);
}

/* thiscall, one argument (the angles); ret 4. The original aligns its frame to 16 bytes
 * (the scratch matrix is 0x40 of it) and calls from 0x50 below that; eax is what the
 * conversion leaves. */
void vecmath_glue_quat_from_euler(void)
{
    const uint32_t quat = g_ecx, angles = guest_arg(0), entry_esp = g_esp;
    const uint32_t frame = (entry_esp - 4u) & ~15u;
    g_esp = frame - 0x50u;
    quat_from_euler(quat, angles, frame - 0x40u);
    g_esp = entry_esp;
    guest_return(4);
}

int vecmath_writes_quat_from_euler(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 4u * sizeof(float));
}

/* 0x00111870: the rotation that faces an object's target: the unit vector from the anchor's
 * position to the target's,
 *   d = (target.position - anchor.position) / |target.position - anchor.position|
 * given to quat_from_euler (0x000D5EF0) as its three angles (kept: that is what the
 * original does with it). The vector is the original's own local, at `direction_va`. */
#define QUAT_FROM_EULER_VA 0x000D5EF0u

typedef struct {
    uint8_t  unknown_0x00[0x1C];
    Vec3     position;           /* +0x1C */
} FacingTarget;
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t target;             /* +0x18  FacingTarget * */
    uint8_t  unknown_0x1C[4];
    Vec3     position;           /* +0x20 */
} FacingAnchor;
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t anchor;             /* +0x10  FacingAnchor * */
} FacingObject;
_Static_assert(offsetof(FacingTarget, position) == 0x1C, "FacingTarget layout");
_Static_assert(offsetof(FacingAnchor, target) == 0x18, "FacingAnchor layout");
_Static_assert(offsetof(FacingAnchor, position) == 0x20, "FacingAnchor layout");
_Static_assert(offsetof(FacingObject, anchor) == 0x10, "FacingObject layout");

static void facing_rotation(const FacingObject *object, uint32_t quat, uint32_t direction_va)
{
    const FacingAnchor *anchor = GUEST(const FacingAnchor, object->anchor);
    const FacingTarget *target = GUEST(const FacingTarget, anchor->target);
    Vec3 *direction = GUEST(Vec3, direction_va);

    vec3_sub(direction, &target->position, &anchor->position);
    vec3_normalize(direction);
    guest_thiscall(QUAT_FROM_EULER_VA, quat, 1, &direction_va);
}

/* thiscall, one argument (the quaternion to fill); ret 4; the callers ignore eax. The
 * direction is the 0xC bytes of locals below the return address. */
void vecmath_glue_facing_rotation(void)
{
    const uint32_t entry = g_esp, self = g_ecx, quat = guest_arg(0);
    g_esp = entry - (uint32_t)sizeof(Vec3);
    facing_rotation(GUEST(const FacingObject, self), quat, g_esp);
    g_esp = entry;
    guest_return(4);
}

int vecmath_writes_facing_rotation(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 4u * sizeof(float));
}

/* 0x000D3D20: can a sound slot be heard? A slot without a place in the world (flag bit 0
 * clear) always can; one with a place can unless it is further from the listener (kept by
 * the manager *0x0024B87C) than its range:
 *   |listener - position| <= range          (a NaN counts as in range) */
#define SOUND_MANAGER_HOLDER_VA 0x0024B87Cu
enum { SOUND_SLOT_HAS_PLACE = 0x01 };

typedef struct { uint32_t vtable; Vec3 listener; } SoundManagerHead;   /* +0x04 */
typedef struct {
    uint8_t unknown_0x00[0x2C];
    float   range;               /* +0x2C */
    uint8_t unknown_0x30[4];
    Vec3    position;            /* +0x34 */
    uint8_t unknown_0x40[0x40];
    uint8_t flags;               /* +0x80 */
} PlacedSoundSlot;
_Static_assert(offsetof(SoundManagerHead, listener) == 0x04, "SoundManagerHead layout");
_Static_assert(offsetof(PlacedSoundSlot, range) == 0x2C, "PlacedSoundSlot layout");
_Static_assert(offsetof(PlacedSoundSlot, position) == 0x34, "PlacedSoundSlot layout");
_Static_assert(offsetof(PlacedSoundSlot, flags) == 0x80, "PlacedSoundSlot layout");

static bool sound_slot_in_range(const PlacedSoundSlot *slot)
{
    Vec3 offset;
    if (!(slot->flags & SOUND_SLOT_HAS_PLACE))
        return true;
    vec3_sub(&offset, &GUEST(const SoundManagerHead, GUEST_U32(SOUND_MANAGER_HOLDER_VA))->listener,
             &slot->position);
    return !(vec3_length(&offset) > (double)slot->range);
}

/* thiscall, no arguments; plain ret; the caller reads al only */
void vecmath_glue_sound_slot_in_range(void)
{
    const bool heard = sound_slot_in_range(GUEST(const PlacedSoundSlot, g_ecx));
    g_eax = (g_eax & ~0xFFu) | (heard ? 1u : 0u);
    guest_return(0);
}

/* 0x0010EF50: the point at distance `radius` from the origin in the direction given by two
 * angles, written to `out`:
 *   out = ( cos(azimuth) * sin(-polar) * radius,
 *           sin(azimuth) * sin(-polar) * radius,
 *           cos(-polar)               * radius )
 * with the table sine/cosine (0x000D44D0, 0x000D4420). The original leaves -polar in its
 * second argument's stack slot (kept: the glue stores it there). */
static float spherical_to_vec3(Vec3 *out, float polar, float azimuth, float radius)
{
    float scratch;
    float cos_azimuth = fast_cos(azimuth, &scratch);
    float sin_azimuth = fast_sin(azimuth);
    float negated_polar = -polar;
    double sin_polar = fast_sin(negated_polar);   /* kept on the x87 stack */

    out->x = (float)x87_mul(x87_mul((double)cos_azimuth, sin_polar), radius);
    out->y = (float)x87_mul(x87_mul(sin_polar, sin_azimuth), radius);
    out->z = (float)x87_mul(fast_cos(negated_polar, &scratch), radius);
    return negated_polar;
}

void vecmath_glue_spherical_to_vec3(void)
{
    Vec3 *out = VEC(g_ecx);
    float negated = spherical_to_vec3(out, STACK_FLOAT(0), STACK_FLOAT(1), STACK_FLOAT(2));
    STACK_FLOAT(1) = negated;
    guest_return(12);
}

int vecmath_writes_spherical_to_vec3(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Vec3));
    return add_write_range(out, max, n, g_esp + 8u, sizeof(float));   /* the second argument's slot */
}

/* 0x0010EFB0: move a value towards a target by at most `step`, without passing it:
 *   current > target:  max(current - step, target)
 *   otherwise:         min(current + step, target)
 * A step that is not above 0 (or a NaN one) gives the target at once (kept). x87, the
 * moved value rounded once. */
static double step_towards(float current, float target, float step)
{
    double moved;
    if (!(step > *GUEST(const float, GAME_FLOAT_0_VA)))
        return target;
    if (current > target) {
        moved = x87_sub(current, step);
        return moved < target ? target : moved;
    }
    moved = x87_add(current, step);
    return moved > target ? target : moved;
}

/* stdcall, three floats; ret 12; the result is ST0 */
void vecmath_glue_step_towards(void)
{
    const double r = step_towards(STACK_FLOAT(0), STACK_FLOAT(1), STACK_FLOAT(2));
    guest_return(12);
    guest_return_st0(r);
}

/* 0x00168690: lane by lane, replace the lanes of a vector whose limit is above x:
 *   dst[i] = x < limits[i] ? value : dst[i]
 * x and value are the first lanes of their vectors; a NaN on either side leaves the lane.
 * The lanes are moved as bits. */
static void vec4_replace_below(uint32_t *dst, const uint32_t *value, const float *limits, const float *x)
{
    const float bound = x[0];
    const uint32_t replacement = value[0];
    bool below[4];

    for (int i = 0; i < 4; i++)
        below[i] = bound < limits[i];
    for (int i = 0; i < 4; i++)
        if (below[i])
            dst[i] = replacement;
}

/* cdecl, four vector pointers (dst, value, limits, x); eax = dst */
void vecmath_glue_vec4_replace_below(void)
{
    const uint32_t dst = guest_arg(0);
    vec4_replace_below(GUEST(uint32_t, dst), GUEST(const uint32_t, guest_arg(1)),
                       GUEST(const float, guest_arg(2)), GUEST(const float, guest_arg(3)));
    g_eax = dst;
    guest_return(0);
}

int vecmath_writes_vec4_replace_below(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 4u * sizeof(uint32_t));
}

/* 0x0010EE10: the signed turn between two angles, in radians: both are first brought into
 * [0, 2 pi) with fmod (a negative remainder gets 2 pi added), then the shorter way round is
 * taken: positive when the first is below the second, negative otherwise (kept: the
 * original compares against the other arc, so equal arcs give the negative one). The
 * argument slots are the original's scratch: the first ends holding the other arc, the
 * second the normalised second angle (kept). */
#define TWO_PI_VA 0x0022897Cu   /* 2 pi, as stored */

static float angle_in_turn(float angle)
{
    const float two_pi = *GUEST(const float, TWO_PI_VA);
    double r = float_fmod(angle, TWO_PI_F);
    float turned = (float)r;
    if (r < (double)*GUEST(const float, GAME_FLOAT_0_VA))
        turned = (float)x87_add((double)turned, (double)two_pi);
    return turned;
}

static double angle_turn_between(float *first_slot, float *second_slot)
{
    const double two_pi = (double)*GUEST(const float, TWO_PI_VA);
    float first, second, other_arc;
    double arc;

    first = angle_in_turn(*first_slot);
    *first_slot = first;
    second = angle_in_turn(*second_slot);
    *second_slot = second;

    if (first < second) {
        arc = x87_sub((double)second, (double)first);
        other_arc = (float)x87_add(x87_sub(two_pi, (double)second), (double)first);
    } else {
        arc = x87_add(x87_sub(two_pi, (double)first), (double)second);
        other_arc = (float)x87_sub((double)first, (double)second);
    }
    *first_slot = other_arc;
    return (arc < (double)other_arc) ? arc : -(double)other_arc;
}

void vecmath_glue_angle_turn_between(void)
{
    double r = angle_turn_between(&STACK_FLOAT(0), &STACK_FLOAT(1));
    guest_return(8);
    guest_return_st0(r);
}

int vecmath_writes_angle_turn_between(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, 2u * sizeof(float));
}

/* 0x0010ECE0: turn an angle (radians) towards another by at most `step`, the shorter way round. Both are
 * first brought into [0, 2 pi). Going up takes `ahead`, going down takes `back`; when the shorter of
 * the two is no longer than the step the answer is the target itself, otherwise from + step or from - step.
 * The answer is not brought back into the range. */
#define FMOD_ROUTINE_VA 0x000D41B0u          /* (float, float); result on the x87 */

static double angle_remainder(float angle)
{
    const float values[2] = { angle, *GUEST(const float, TWO_PI_VA) };
    uint32_t bits[2];
    memcpy(bits, values, sizeof bits);
    guest_thiscall(FMOD_ROUTINE_VA, 0, 2, bits);
    return guest_pop_st0();
}

/* The two angles' argument slots are the original's scratch: the first ends holding the first angle in range,
 * the second `back` (kept). */
static double angle_turn_towards(float *from, float *to, float step)
{
    const double two_pi = (double)*GUEST(const float, TWO_PI_VA), zero = (double)*GUEST(const float, GAME_FLOAT_0_VA);
    double turn = angle_remainder(*from), target, ahead;

    *from = (float)turn;
    if (turn < zero)
        *from = (float)x87_add((double)*from, two_pi);
    target = angle_remainder(*to);
    if (target < zero)
        target = x87_add(target, two_pi);

    if ((double)*from < target) {
        ahead = x87_sub(target, (double)*from);
        *to = (float)x87_add(x87_sub(two_pi, target), (double)*from);
    } else {
        ahead = x87_add(x87_sub(two_pi, (double)*from), target);
        *to = (float)x87_sub((double)*from, target);
    }
    const float back = *to;
    if ((double)back >= ahead && (double)step < ahead)
        return x87_add((double)*from, (double)step);
    if ((double)back < ahead && step < back)
        return x87_sub((double)*from, (double)step);
    return target;
}

/* (from, to, step), floats; ret 0xC; the angle in ST0 */
void vecmath_glue_angle_turn_towards(void)
{
    const double r = angle_turn_towards(&STACK_FLOAT(0), &STACK_FLOAT(1), STACK_FLOAT(2));
    guest_return(12);
    guest_return_st0(r);
}

/* 0x000D55D0: the unit quaternion of a rotation by `angle` about `axis`, written to `out`:
 *   inv = 1 / sqrt(|axis|^2),  half = angle * 0.5,  s = sin(half) * inv
 *   out = ( s * axis.x, s * axis.y, s * axis.z, cos(half) )
 * An axis whose squared length is not above a tiny threshold (1e-6) gives the identity
 * (0, 0, 0, 1). The half angle is left in the angle's argument slot (kept). */
#define AXIS_MIN_LENGTH_SQ_VA 0x00233648u   /* 1e-6 */

static void quat_from_axis_angle(Vec4 *out, const Vec3 *axis, float *angle_slot)
{
    float length_sq = (float)vec3_length_sq(axis);
    float half, inv_length, scratch, w;
    double s;

    if (!(length_sq > *GUEST(const float, AXIS_MIN_LENGTH_SQ_VA))) {
        out->x = out->y = out->z = 0.0f;
        out->w = *GUEST(const float, GAME_FLOAT_1_VA);
        return;
    }
    half = (float)x87_mul((double)*angle_slot, (double)*GUEST(const float, GAME_FLOAT_HALF_VA));
    *angle_slot = half;
    inv_length = (float)scalar_div_sqrt(1.0f, length_sq);
    s = x87_mul((double)fast_sin(half), (double)inv_length);
    out->x = (float)x87_mul(s, axis->x);
    out->y = (float)x87_mul(s, axis->y);
    out->z = (float)x87_mul(s, axis->z);
    w = fast_cos(half, &scratch);
    out->w = w;
}

void vecmath_glue_quat_from_axis_angle(void)
{
    quat_from_axis_angle(VEC4(g_ecx), VEC(g_edx), &STACK_FLOAT(0));
    guest_return(4);
}

int vecmath_writes_quat_from_axis_angle(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Vec4));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(float));
}

/* 0x000D54E0: the unit quaternion that turns direction a onto direction b (unit vectors):
 *     axis = a x b,   s = min(|axis|, 1)
 *     angle = asin(s) when a . b > 0, else pi - asin(s);   half = angle * 0.5
 *     out = ( axis * (sin(half) / s),  cos(half) )
 * An axis shorter than 1e-6 gives the identity, for opposite directions too (kept). The
 * argument slots are the original's scratch (kept): the second ends holding the factor on the
 * axis (or its length, for the identity) and the first the half angle. */
#define TURN_CROSS_VA  0x000D5070u   /* ecx = out, edx = a, (b): out = a x b */
#define TURN_LENGTH_VA 0x000D4E40u   /* ecx = v; ST0 */
#define TURN_DOT_VA    0x000D4DD0u   /* ecx = a, edx = b; ST0 */
#define TURN_ASIN_VA   0x000D4660u   /* (x); ST0 */
#define TURN_SIN_VA    0x000D44D0u   /* (x); ST0 */
#define TURN_COS_VA    0x000D4420u   /* (x); ST0 */
#define TURN_SCALE_VA  0x000D4A10u   /* ecx = out, edx = v, (s): out = v * s */
#define TURN_PI_VA     0x00233650u   /* pi, as stored */

typedef union { uint32_t vector; uint32_t bits; float value; } TurnSlot;
typedef struct { TurnSlot a, b; } TurnArgs;

static double turn_call(uint32_t va, uint32_t ecx, uint32_t bits)
{
    guest_thiscall(va, ecx, 1, &bits);
    return guest_pop_st0();
}

static void quat_between_directions(uint32_t out_va, TurnArgs *args, uint32_t axis_va)
{
    const uint32_t a = args->a.vector, b = args->b.vector;
    Vec4 *out = VEC4(out_va);
    double length, angle;
    bool same_side;

    guest_call(TURN_CROSS_VA, axis_va, a, 1, &b);
    guest_thiscall(TURN_LENGTH_VA, axis_va, 0, NULL);
    length = guest_pop_st0();
    args->b.value = (float)length;
    if ((double)*GUEST(const float, AXIS_MIN_LENGTH_SQ_VA) > length) {
        out->x = out->y = out->z = 0.0f;
        out->w = *GUEST(const float, GAME_FLOAT_1_VA);
        return;
    }
    if (args->b.value > *GUEST(const float, GAME_FLOAT_1_VA))
        args->b.value = *GUEST(const float, GAME_FLOAT_1_VA);
    guest_call(TURN_DOT_VA, a, b, 0, NULL);
    same_side = guest_pop_st0() > (double)*GUEST(const float, GAME_FLOAT_0_VA);
    angle = turn_call(TURN_ASIN_VA, same_side ? a : args->b.bits, args->b.bits);
    if (!same_side)
        angle = x87_sub(*GUEST(const float, TURN_PI_VA), angle);
    args->a.value = (float)x87_mul(angle, *GUEST(const float, GAME_FLOAT_HALF_VA));
    args->b.value = (float)x87_div(turn_call(TURN_SIN_VA, a, args->a.bits), args->b.value);
    guest_call(TURN_SCALE_VA, out_va, axis_va, 1, &args->b.bits);
    out->w = (float)turn_call(TURN_COS_VA, out_va, args->a.bits);
}

/* thiscall, two arguments (the directions); ret 8; eax = the quaternion. The original's frame
 * is 0x18 below the entry stack pointer, the axis in the 12 bytes at the top of it. */
void vecmath_glue_quat_between_directions(void)
{
    const uint32_t entry = g_esp, out = g_ecx;
    g_esp = entry - 0x18u;
    quat_between_directions(out, GUEST(TurnArgs, entry + 4u), entry - 12u);
    g_esp = entry;
    g_eax = out;
    guest_return(8);
}

int vecmath_writes_quat_between_directions(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(Vec4));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(TurnArgs));
}

/* 0x000D6370: a 4x4 matrix whose rows are the axes of a frame looking along a direction d:
 *     right = unit(d x (0, 0, 1)), or (1, 0, 0) when that is within 0.001 of zero
 *     row 0 = right,  row 1 = d as it came,  row 2 = right x d,  row 3 = (0, 0, 0, 1)
 * Returns d.z's bits (the original's last load). */
#define FRAME_WITHIN_VA    0x000D4D50u   /* ecx = a, edx = b, (tolerance): al = every lane within it */
#define FRAME_UNIT_VA      0x000D5010u   /* ecx = v, in place */
#define FRAME_ZERO_VA      0x00278BECu   /* the zero vector, set at run time */
#define FRAME_NO_RIGHT_LIMIT 0.001f      /* 0x3A83126F */

typedef struct { Vec3 right, up, third; } FrameVectors;                 /* the original's locals */
typedef struct { Vec3 axis; float w; } FrameRow;
typedef struct { FrameRow right, forward, third, origin; } FrameMatrix;
_Static_assert(sizeof(FrameMatrix) == 0x40, "FrameMatrix layout");

static uint32_t matrix_along_direction(FrameMatrix *m, uint32_t direction_va, uint32_t frame_va)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float limit = FRAME_NO_RIGHT_LIMIT;
    const uint32_t up_va = frame_va + (uint32_t)offsetof(FrameVectors, up);
    FrameVectors *f = GUEST(FrameVectors, frame_va);
    const Vec3 *direction = VEC(direction_va);
    uint32_t limit_bits, z_bits;

    memcpy(&limit_bits, &limit, sizeof limit_bits);
    f->up = (Vec3){ 0.0f, 0.0f, one };
    guest_call(TURN_CROSS_VA, frame_va, direction_va, 1, &up_va);
    if (guest_call(FRAME_WITHIN_VA, frame_va, FRAME_ZERO_VA, 1, &limit_bits) & 0xFFu)
        f->right = (Vec3){ one, 0.0f, 0.0f };
    else
        guest_thiscall(FRAME_UNIT_VA, frame_va, 0, NULL);
    guest_call(TURN_CROSS_VA, frame_va + (uint32_t)offsetof(FrameVectors, third), frame_va, 1, &direction_va);

    m->right = (FrameRow){ f->right, 0.0f };
    m->forward = (FrameRow){ *direction, 0.0f };
    m->third = (FrameRow){ f->third, 0.0f };
    m->origin = (FrameRow){ { 0.0f, 0.0f, 0.0f }, one };
    memcpy(&z_bits, &direction->z, sizeof z_bits);
    return z_bits;
}

/* fastcall: ecx = the matrix, edx = the direction; ret; eax = the direction's z. The
 * original's frame is 0x2C below the entry stack pointer, its three vectors at the top of it. */
void vecmath_glue_matrix_along_direction(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x2Cu;
    g_eax = matrix_along_direction(GUEST(FrameMatrix, g_ecx), g_edx, entry - (uint32_t)sizeof(FrameVectors));
    g_esp = entry;
    guest_return(0);
}

/* 0x000D4960: out = a * b, lane by lane (one lane stored before the next is read, so out
 * may be a or b). */
static void vec4_multiply_lanes(Vec4 *out, const Vec4 *a, const Vec4 *b)
{
    out->x = a->x * b->x;
    out->y = a->y * b->y;
    out->z = a->z * b->z;
    out->w = a->w * b->w;
}

/* fastcall (out, a), b on the stack; ret 4; eax = b */
void vecmath_glue_vec4_multiply_lanes(void)
{
    uint32_t b = guest_arg(0);
    vec4_multiply_lanes(VEC4(g_ecx), VEC4(g_edx), VEC4(b));
    g_eax = b;
    guest_return(4);
}

/* 0x00168640: 1 / sqrt(v + 2^-23) for the first three lanes, in place; the fourth becomes 0.
 * The small term (0x0023A860) keeps a zero lane finite. Each step rounds as the x87 does. */
#define SQRT_BIAS_VA 0x0023A860u     /* 2^-23, FLT_EPSILON */

static float biased_inverse_sqrt(float v)
{
    double biased = x87_add(v, *GUEST(const float, SQRT_BIAS_VA));
    return (float)x87_div(*GUEST(const float, GAME_FLOAT_1_VA), x87_round(sqrt(biased)));
}

static void vec4_inverse_sqrt_lanes(Vec4 *v)
{
    v->x = biased_inverse_sqrt(v->x);
    v->y = biased_inverse_sqrt(v->y);
    v->z = biased_inverse_sqrt(v->z);
    v->w = 0.0f;
}

/* cdecl (vector); eax = the vector */
void vecmath_glue_vec4_inverse_sqrt_lanes(void)
{
    uint32_t v = guest_arg(0);
    vec4_inverse_sqrt_lanes(VEC4(v));
    g_eax = v;
    guest_return(0);
}

/* 0x00168600: which of a vector's first three lanes lie above a threshold: bit i is set when
 * threshold < v[i] (a NaN is above nothing). */
static uint32_t lanes_above_threshold(const Vec4 *v, float threshold)
{
    return (threshold < v->x ? 1u : 0u) | (threshold < v->y ? 2u : 0u) | (threshold < v->z ? 4u : 0u);
}

/* cdecl (vector, pointer to the threshold, where the mask goes); eax = the mask */
void vecmath_glue_lanes_above_threshold(void)
{
    uint32_t mask_va = guest_arg(2);
    g_eax = lanes_above_threshold(VEC4(guest_arg(0)), *GUEST(const float, guest_arg(1)));
    GUEST_U32(mask_va) = g_eax;
    guest_return(0);
}

int vecmath_writes_arg2_word(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(2), sizeof(uint32_t));
}

/* 0x000CDB80: a track of points (16-byte keys: a tick in 1/60 s, then a Vec3) sampled at t, searching
 * from key `start`: the first key i with time(i-1) <= t < time(i) (a NaN fails the test).
 * Found: the straight line between the two keys, out = (p(i) - p(i-1)) u + p(i-1) with
 * u = (t - time(i-1)) / (time(i) - time(i-1)), which is left in the start argument's slot
 * (kept). Not found (i reaches the count): the last key's point. A start past the count
 * is not "not found" and interpolates at that index anyway (kept). Returns i. */
typedef struct {
    int16_t tick;                /* +0x00 time in 1/60 s */
    int16_t unknown_0x02;
    Vec3    point;               /* +0x04 */
} PointKey;
_Static_assert(sizeof(PointKey) == 16, "PointKey size");

static int32_t point_track_sample(const KeyTrack *tr, float t, Vec3 *out, int32_t start, float *u_slot)
{
    const PointKey *k = GUEST(const PointKey, tr->keys_va);
    Vec3 from, to;
    float t0, u;
    int32_t i;

    for (i = start; i < tr->count; i++)
        if (t >= tick_time(k[i - 1].tick) && tick_time(k[i].tick) > t)
            break;
    if (i == tr->count) {
        *out = k[tr->count - 1].point;
        return i;
    }
    from = k[i - 1].point;
    to = k[i].point;
    t0 = tick_time(k[i - 1].tick);
    u = (t - t0) / (tick_time(k[i].tick) - t0);
    *u_slot = u;
    vec3_sub(out, &to, &from);
    vec3_scale_by(out, u);
    vec3_add_to(out, &from);
    return i;
}

void vecmath_glue_point_track_sample(void)
{
    g_eax = (uint32_t)point_track_sample(GUEST(const KeyTrack, g_ecx), STACK_FLOAT(0),
                                         GUEST(Vec3, guest_arg(1)), (int32_t)guest_arg(2),
                                         &STACK_FLOAT(2));
    guest_return(12);
}

int vecmath_writes_point_track_sample(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(1), sizeof(Vec3));
    return add_write_range(out, max, n, g_esp + 12u, sizeof(float));
}

/* 0x001147E0: advance a point-track player by `dt` and add where it is to a pair of
 * numbers (only the sampled point's x and y are used). Past the track's last key the
 * player starts over, keeping the overshoot, when it loops (flag 2); otherwise it drops
 * the track and is finished. The key found is remembered as the start of the next
 * search. Returns whether the player is still running. The new time is left in the dt
 * argument's slot (kept). */
#define POINT_TRACK_SAMPLE_VA 0x000CDB80u
#define TRACK_PLAYER_LOOPS 0x02u

typedef struct {
    uint8_t  flags;              /* +0x00 */
    uint8_t  unknown_0x01[3];
    uint32_t track;              /* +0x04  KeyTrack *, 0 when not playing */
    float    time;               /* +0x08  seconds */
    uint32_t key;                /* +0x0C  where the next search starts */
} TrackPlayer;
_Static_assert(offsetof(TrackPlayer, track) == 0x04, "TrackPlayer layout");
_Static_assert(offsetof(TrackPlayer, key) == 0x0C, "TrackPlayer layout");

typedef struct { float x, y; } PairSum;

static bool track_player_advance(TrackPlayer *player, float *dt, PairSum *sum, uint32_t point_va)
{
    if (!player->track)
        return false;
    *dt = (float)x87_add(*dt, player->time);
    player->time = *dt;

    const KeyTrack *track = GUEST(const KeyTrack, player->track);
    const PointKey *keys = GUEST(const PointKey, track->keys_va);
    const float end = (float)x87_mul(keys[track->count - 1].tick, *GUEST(const float, SECONDS_PER_TICK_VA));
    if (*dt > end) {
        if (player->flags & TRACK_PLAYER_LOOPS)
            player->time = (float)x87_sub(*dt, end);
        else
            player->track = 0;
    }
    if (!player->track)
        return false;

    uint32_t args[3] = { 0, point_va, player->key };
    memcpy(&args[0], &player->time, sizeof(float));
    player->key = guest_thiscall(POINT_TRACK_SAMPLE_VA, player->track, 3, args);
    const Vec3 *point = GUEST(const Vec3, point_va);
    sum->x = (float)x87_add(point->x, sum->x);
    sum->y = (float)x87_add(point->y, sum->y);
    return true;
}

/* thiscall, (dt, pair); ret 8; al = still running. The sampled point is a local at
 * entry - 0x0C, inside the 0x10-byte frame below which one register is saved. */
void vecmath_glue_track_player_advance(void)
{
    const uint32_t entry = g_esp, self = g_ecx, sum = guest_arg(1);
    g_esp = entry - 0x14u;
    const bool running = track_player_advance(GUEST(TrackPlayer, self), GUEST(float, entry + 4u),
                                              GUEST(PairSum, sum), entry - 0x0Cu);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (running ? 1u : 0u);
    guest_return(8);
}

int vecmath_writes_track_player_advance(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(TrackPlayer));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(float));
    return add_write_range(out, max, n, guest_arg(1), sizeof(PairSum));
}


/* 0x0017BD70: fill a hierarchical sin/cos table. ecx = entry count n0, eax = a
 * header that receives {n0, 1}, edi = the table as a float array of at least
 * n0 slots. With n = n0 >> 1 the original writes, in order:
 *   n0 <= 2: nothing beyond the header.
 *   scale = C(0x225C8C) / n on the x87; f[0] = 1.0, f[1] = cos0 where
 *     cos0 = cos_PC(n * scale); if n >= 4, f[2] = D(0x238F40) /
 *     cos_PC(2*scale) and f[3] = D / cos_PC(scale * C(0x2289F8)).
 *   if n > 4: a sweep, for k = 4, 8, ... < n, writes {cos a, sin a,
 *     cos(a*C(0x226190)), sin(a*C(0x226190))} with a = k*scale at f[k..k+3].
 *   then a halving loop: while n > 2, with b = counter + n (counter starts 0),
 *   n >>= 1: f[b] = 1.0, f[b+1] = cos0; if n >= 4, f[b+2] = C(0x225C3C) /
 *   f[counter+4] and f[b+3] = C(0x225C3C) / f[counter+6]; if n > 4,
 *   ((n-5)/4 + 1) groups of four floats copy f[ctr+8+8i..+11] to
 *   f[b+4+4i..+7].
 * eax at return is the last cursor the original left there: the header
 * pointer for n0 <= 2, else the bits of cos0, replaced by the sweep or the
 * gather destination once those run. All arithmetic is x87 (precision
 * control + the 66-bit-pi trig); the frame slots the original parks scale and
 * the sweep counter in are plain locals here, and the frame is not observable. */
#define TRIG_C8C_VA   0x00225C8Cu   /* float */
#define TRIG_C3C_VA   0x00225C3Cu   /* float */
#define TRIG_F98_VA   0x002289F8u   /* float */
#define TRIG_K90_VA   0x00226190u   /* float */
#define TRIG_D40_VA   0x00238F40u   /* double */

typedef struct { uint32_t count_0x00; uint32_t flag_0x04; } TrigHeader;   /* +0x00, +0x04 */
_Static_assert(sizeof(TrigHeader) == 8, "TrigHeader size");

static uint32_t sincos_table_fill(uint32_t hdr_va, uint32_t tbl_va, uint32_t n0)
{
    TrigHeader *hdr = GUEST(TrigHeader, hdr_va);
    float *f = GUEST(float, tbl_va);
    const double c8c = (double)*GUEST(const float, TRIG_C8C_VA);
    const double c3c = (double)*GUEST(const float, TRIG_C3C_VA);
    const double f98 = (double)*GUEST(const float, TRIG_F98_VA);
    const double k90 = (double)*GUEST(const float, TRIG_K90_VA);
    const double d40 = *GUEST(const double, TRIG_D40_VA);
    uint32_t ret_val = hdr_va;

    hdr->count_0x00 = n0;
    hdr->flag_0x04 = 1u;
    if ((int32_t)n0 <= 2)
        return ret_val;

    int32_t n = (int32_t)n0 >> 1;
    const double nd = (double)n;
    const float scale = (float)x87_div(c8c, nd);
    const float cos0 = (float)x87_fcos(x87_mul(nd, (double)scale));

    f[0] = 1.0f;
    ret_val = float_bits(cos0);
    f[1] = cos0;

    if (n >= 4) {
        f[2] = (float)x87_div(d40, x87_fcos(x87_add((double)scale, (double)scale)));
        f[3] = (float)x87_div(d40, x87_fcos(x87_mul((double)scale, f98)));
    }

    if (n > 4) {
        uint32_t iters = 0;
        for (uint32_t k = 4;; k += 4u) {
            const double a = x87_mul((double)(int32_t)k, (double)scale);
            const double a2 = x87_mul(a, k90);
            f[k] = (float)x87_fcos(a);
            f[k + 1u] = (float)x87_fsin(a);
            f[k + 2u] = (float)x87_fcos(a2);
            f[k + 3u] = (float)x87_fsin(a2);
            iters++;
            if (!((int32_t)(k + 4u) < n))
                break;
        }
        ret_val = tbl_va + (6u + 4u * iters) * (uint32_t)sizeof(float);
    }

    if (n > 2) {
        uint32_t ctr = 0;
        for (;;) {
            const uint32_t b = ctr + (uint32_t)n;
            n >>= 1;
            f[b] = 1.0f;
            f[b + 1u] = cos0;
            if (n >= 4) {
                f[b + 2u] = (float)x87_div(c3c, (double)f[ctr + 4u]);
                f[b + 3u] = (float)x87_div(c3c, (double)f[ctr + 6u]);
                if (n > 4) {
                    const uint32_t cnt = (uint32_t)(n - 5) / 4u + 1u;
                    for (uint32_t i = 0; i < cnt; i++) {
                        f[b + 4u + 4u * i] = f[ctr + 8u + 8u * i];
                        f[b + 5u + 4u * i] = f[ctr + 9u + 8u * i];
                        f[b + 6u + 4u * i] = f[ctr + 10u + 8u * i];
                        f[b + 7u + 4u * i] = f[ctr + 11u + 8u * i];
                    }
                    ret_val = tbl_va + (b + 4u + 4u * cnt) * (uint32_t)sizeof(float);
                }
            }
            ctr = b;
            if ((int32_t)n <= 2)
                break;
        }
    }
    return ret_val;
}

/* thiscall ecx=count, eax=header, edi=table; ret 0; eax */
void vecmath_glue_sincos_table_fill(void)
{
    g_eax = sincos_table_fill(g_eax, g_edi, g_ecx);
    guest_return(0);
}

int vecmath_writes_sincos_table_fill(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_eax, (uint32_t)sizeof(TrigHeader));
    return add_write_range(out, max, n, g_edi, 4u * g_ecx + 0x40u);
}

/* 0x00092B20: refresh an orientation ring of three vec3 slots. ecx is the
 * object (+0x18 enable, +0x30 ring index, +0x38 slot array, +0x74 target
 * vec3, +0x8C quaternion, +0x9C length); the stack args are a0 = the target
 * vec3, a1 = the euler-angle triple, a2 = a vec3 copied to +0x80. It stores
 * a0 at +0x74 and a2 at +0x80, builds the euler quaternion (0x000D5EF0) at
 * +0x8C, then forms the vec3 {entry ebx bits, (a1 - a0).x, (a1 - a0).y} in
 * frame slots (the original reads the pushed ebx back as the first float),
 * stores its length (0x000D4E40) at +0x9C and compares it with the global at
 * 0x22F074. With the length strictly greater, the quaternion conjugate over
 * its squared length (0x000162A0) rotates that vec3 (0x000D5D30) into slot
 * index edi-3 and copies it down to edi-2 and edi-1; otherwise the global
 * quaternion 0x2509CC is stored at +0x8C and the +0x74 vec3 fills the three
 * slots. Returns the edi-1 slot address, or 0 with the enable clear.
 * thiscall + 3 stack args; ret 12. */
#define ORIENT_VEC3_SUB_VA     0x000D4820u   /* ecx = out, edx = a, stack b */
#define ORIENT_VEC3_LEN_VA     0x000D4E40u   /* ecx = vector; ST0 */
#define ORIENT_VEC3_ROT_VA     0x000D5D30u   /* ecx = dst, edx = v, stack quat */
#define ORIENT_VEC4_CONJ_VA    0x000162A0u   /* ecx = out, edx = in */
#define ORIENT_QUAT_EULER_VA   0x000D5EF0u   /* ecx = quat, stack angles */
#define ORIENT_LEN_LIMIT_VA    0x0022F074u   /* float */
#define ORIENT_FALLBACK_VA     0x002509CCu   /* four floats */

static uint32_t orient_ring3_update(uint32_t self, uint32_t a0, uint32_t a1, uint32_t a2,
                                    uint32_t scratch_bits, uint32_t v_at)
{
    const uint32_t enable_at = self + 0x18u;
    const uint32_t t74_at = self + 0x74u;
    const uint32_t t80_at = self + 0x80u;
    const uint32_t len9c_at = self + 0x9Cu;
    const uint32_t base_at = self + 0x38u;
    const uint32_t edi_at = self + 0x30u;
    if (GUEST_U32(enable_at) == 0u)
        return 0u;

    volatile float *const t74 = GUEST(volatile float, t74_at);
    const volatile float *const s0 = GUEST(const volatile float, a0);
    t74[0] = s0[0]; t74[1] = s0[1]; t74[2] = s0[2];
    volatile float *const t80 = GUEST(volatile float, t80_at);
    const volatile float *const s2 = GUEST(const volatile float, a2);
    t80[0] = s2[0]; t80[1] = s2[1]; t80[2] = s2[2];

    const uint32_t q8c = self + 0x8Cu;
    guest_call_raw(ORIENT_QUAT_EULER_VA, q8c, 0u, 1, &a1);

    volatile uint32_t *const v = GUEST(volatile uint32_t, v_at);
    v[0] = scratch_bits;
    guest_call_raw(ORIENT_VEC3_SUB_VA, v_at + 4u, a1, 1, &a0);
    guest_call_raw(ORIENT_VEC3_LEN_VA, v_at, 0u, 0u, NULL);
    const double len = guest_pop_st0();
    *GUEST(volatile float, len9c_at) = (float)len;

    const double limit = *GUEST(const volatile float, ORIENT_LEN_LIMIT_VA);
    const uint32_t base = GUEST_U32(base_at);
    const uint32_t edi = GUEST_U32(edi_at);
    const uint32_t ring_at = base + (edi - 3u) * 12u;
    volatile float *const ring = GUEST(volatile float, ring_at);

    if (len > limit) {
        const uint32_t qf = v_at + 0xCu;
        guest_call_raw(ORIENT_VEC4_CONJ_VA, qf, q8c, 0u, NULL);
        guest_call_raw(ORIENT_VEC3_ROT_VA, ring_at, v_at, 1, &qf);
        for (uint32_t d = 1u; d <= 2u; d++) {
            ring[d * 3u + 0u] = ring[0];
            ring[d * 3u + 1u] = ring[1];
            ring[d * 3u + 2u] = ring[2];
        }
    } else {
        volatile uint32_t *const q = GUEST(volatile uint32_t, q8c);
        const volatile uint32_t *const fb = GUEST(const volatile uint32_t, ORIENT_FALLBACK_VA);
        q[0] = fb[0]; q[1] = fb[1]; q[2] = fb[2]; q[3] = fb[3];
        for (uint32_t d = 0u; d <= 2u; d++) {
            ring[d * 3u + 0u] = t74[0];
            ring[d * 3u + 1u] = t74[1];
            ring[d * 3u + 2u] = t74[2];
        }
    }
    return ring_at + 24u;
}

void vecmath_glue_orient_ring3_update(void)
{
    const uint32_t entry_esp = g_esp;
    const uint32_t a0 = guest_arg(0), a1 = guest_arg(1), a2 = guest_arg(2);
    const uint32_t ebx_bits = g_ebx;
    g_esp = entry_esp - 0x40u;
    const uint32_t v_at = g_esp + 0x20u;
    g_eax = orient_ring3_update(g_ecx, a0, a1, a2, ebx_bits, v_at);
    g_esp = entry_esp;
    guest_return(12);
}

int vecmath_writes_orient_ring3_update(GuestRange *out, int max)
{
    const uint32_t self = g_ecx;
    const uint32_t enable_at = self + 0x18u;
    const uint32_t base_at = self + 0x38u;
    const uint32_t edi_at = self + 0x30u;
    if (GUEST_U32(enable_at) == 0u)
        return 0;
    int n = add_write_range(out, max, 0, self + 0x74u, 12u);
    n = add_write_range(out, max, n, self + 0x80u, 12u);
    n = add_write_range(out, max, n, self + 0x8Cu, 16u);
    n = add_write_range(out, max, n, self + 0x9Cu, 4u);
    const uint32_t base = GUEST_U32(base_at);
    const uint32_t edi = GUEST_U32(edi_at);
    return add_write_range(out, max, n, base + (edi - 3u) * 12u, 36u);
}

/* ---------------------------------------------------------------- quaternion rebuild */

#define MATRIX_BUILD_FROM_DIRECTION_VA 0x000D6370u
#define MAT3_TO_QUAT_VA                0x000D5710u

/* 0x000D5EC0: recompute the quaternion at self from the direction vector at src.
 * 0x000D6370 assembles an orientation matrix from the direction (crossing it with
 * the x-axis, normalising, falling back to a fixed axis when degenerate) into a
 * scratch below the frame, then 0x000D5710 converts that matrix into the
 * quaternion at self. The scratch and both callees' frames lie below the entry
 * stack pointer, so the only compared memory touched is the quaternion itself.
 * The integer result is whatever the conversion left in the accumulator. */
static uint32_t quat_rebuild_from_direction(uint32_t self, uint32_t src, uint32_t scratch)
{
    guest_call_raw(MATRIX_BUILD_FROM_DIRECTION_VA, scratch, src, 0u, NULL);
    return guest_call_raw(MAT3_TO_QUAT_VA, self, scratch, 0u, NULL);
}

void vecmath_glue_quat_rebuild(void)
{
    const uint32_t entry_esp = g_esp;
    const uint32_t self = g_ecx, src = g_edx;
    const uint32_t frame = (entry_esp - 0x54u) & ~0xFu;
    g_esp = frame;
    g_eax = quat_rebuild_from_direction(self, src, frame + 0x10u);
    g_esp = entry_esp;
    guest_return(0);
}

/* 0x00032770: the pitch of an orientation: the angle its rotated "down" vector (0, -1, 0)
 * makes, taken from its length in the xy plane and its z:
 *     d = rotate((0, -1, 0), q);  p = normalize((|d.xy|, d.z, 0));  angle_of(p.x, p.y) */
typedef struct {
    Vec3 axis;                   /* the vector to rotate */
    Vec3 rotated;
} RotationFrame;                 /* guest addresses for the rotation's pointers */

static float orientation_pitch(uint32_t orientation_va, uint32_t frame_va)
{
    RotationFrame *f = GUEST(RotationFrame, frame_va);
    Vec3 plane;
    Vec2 flat;
    float scratch;

    f->axis.x = 0.0f;
    f->axis.y = -1.0f;
    f->axis.z = 0.0f;
    guest_call(VEC3_ROTATE_BY_QUAT_VA, frame_va + (uint32_t)offsetof(RotationFrame, rotated),
               frame_va + (uint32_t)offsetof(RotationFrame, axis), 1, &orientation_va);
    flat.x = f->rotated.x;
    flat.y = f->rotated.y;
    plane.x = (float)vec2_length(&flat);
    plane.y = f->rotated.z;
    plane.z = 0.0f;
    vec3_normalize(&plane);
    return vec2_angle(plane.x, plane.y, &scratch);
}

/* The orientation in ecx, no stack arguments; ST0 = the angle. The original's frame is
 * 0x38 bytes, with the two vectors 0x24 and 0x18 below the entry stack pointer. */
void vecmath_glue_orientation_pitch(void)
{
    const uint32_t entry_esp = g_esp;
    float r;
    g_esp = entry_esp - 0x38u;
    r = orientation_pitch(g_ecx, entry_esp - 0x24u);
    g_esp = entry_esp;
    guest_return(0);
    guest_return_st0((double)r);
}

/* 0x0009D620: the direction from an object's target towards the object, tilted: the unit
 * vector (0, 1, 0.147) turned by the orientation that looks along (a - b), where a is the
 * position the carried node's frame gives and b the node's own.
 *     d = normalize(a - b);  q = orientation along d;  out = rotate(normalize(0, 1, 0.147), q)
 * What the links lead to is not known yet. */
#define ORIENTATION_ALONG_VA 0x000D5EF0u       /* ecx = quaternion, (direction) */
#define TILT_Z 0.14700000f                     /* 0x3E16872B */

typedef struct { uint8_t unknown_0x00[0x1C]; Vec3 position; } LookFrom;                 /* +0x1C */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t from;               /* +0x18  LookFrom * */
    uint8_t  unknown_0x1C[4];
    Vec3     position;           /* +0x20 */
} LookNode;
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t node; } LookNodeHolder;           /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x134]; uint32_t node_holder; } LookBody;         /* +0x134 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t body; } LookLink;                 /* +0x30 */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t link; } LookOwner;                /* +0x38 */
_Static_assert(offsetof(LookFrom, position) == 0x1C, "LookFrom layout");
_Static_assert(offsetof(LookNode, position) == 0x20, "LookNode layout");
_Static_assert(offsetof(LookBody, node_holder) == 0x134, "LookBody layout");

/* The original's own frame, in its order: callees take guest pointers into it. */
typedef struct {
    Vec3 axis;                   /* +0x00 */
    Vec3 rotated;                /* +0x0C */
    Vec3 direction;              /* +0x18 */
    Vec4 orientation;            /* +0x24 */
} LookFrame;
_Static_assert(offsetof(LookFrame, orientation) == 0x24, "LookFrame layout");
_Static_assert(sizeof(LookFrame) == 0x34, "LookFrame layout");

static void tilted_look_direction(const LookOwner *self, Vec3 *out, uint32_t frame_va)
{
    const LookBody *body = GUEST(const LookBody, GUEST(const LookLink, self->link)->body);
    const LookNode *node = GUEST(const LookNode, GUEST(const LookNodeHolder, body->node_holder)->node);
    const uint32_t direction_va = frame_va + (uint32_t)offsetof(LookFrame, direction);
    const uint32_t orientation_va = frame_va + (uint32_t)offsetof(LookFrame, orientation);
    LookFrame *f = GUEST(LookFrame, frame_va);

    vec3_sub(&f->direction, &GUEST(const LookFrom, node->from)->position, &node->position);
    vec3_normalize(&f->direction);
    guest_thiscall(ORIENTATION_ALONG_VA, orientation_va, 1, &direction_va);
    f->axis.x = 0.0f;
    f->axis.y = 1.0f;
    f->axis.z = TILT_Z;
    vec3_normalize(&f->axis);
    guest_call(VEC3_ROTATE_BY_QUAT_VA, frame_va + (uint32_t)offsetof(LookFrame, rotated),
               frame_va + (uint32_t)offsetof(LookFrame, axis), 1, &orientation_va);
    *out = f->rotated;
}

/* thiscall, (out); eax = out. The frame is the 0x34 bytes below the entry stack pointer. */
void vecmath_glue_tilted_look_direction(void)
{
    const uint32_t entry_esp = g_esp, out = guest_arg(0);
    g_esp = entry_esp - (uint32_t)sizeof(LookFrame);
    tilted_look_direction(GUEST(const LookOwner, g_ecx), GUEST(Vec3, out), g_esp);
    g_esp = entry_esp;
    g_eax = out;
    guest_return(4);
}

int vecmath_writes_tilted_look_direction(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(Vec3));
}

/* 0x00104820: point an object along a direction: it keeps the direction normalised
 * (+0x40), the orientation that looks along it (+0x20, 0x000D5EC0) and that orientation's
 * inverse (+0x30: the conjugate over the squared length, 0x000162A0). */
#define ORIENTATION_REBUILD_VA 0x000D5EC0u     /* ecx = quaternion, edx = direction */

typedef struct {
    uint8_t   unknown_0x00[0x20];
    Vec4Parts orientation;       /* +0x20 */
    Vec4Parts inverse;           /* +0x30 */
    Vec3      direction;         /* +0x40 */
} DirectedObject;
_Static_assert(offsetof(DirectedObject, inverse) == 0x30, "DirectedObject layout");
_Static_assert(offsetof(DirectedObject, direction) == 0x40, "DirectedObject layout");

static void directed_object_point(uint32_t self_va, const Vec3 *direction)
{
    DirectedObject *o = GUEST(DirectedObject, self_va);

    o->direction = *direction;
    vec3_normalize(&o->direction);
    guest_call(ORIENTATION_REBUILD_VA, self_va + (uint32_t)offsetof(DirectedObject, orientation),
               self_va + (uint32_t)offsetof(DirectedObject, direction), 0, NULL);
    o->inverse = o->orientation;
    vec4_conjugate_over_length_sq(&o->inverse, &o->inverse);
}

/* thiscall, (direction by pointer); three registers saved. eax is a compare's residue the
 * one caller does not read. */
void vecmath_glue_directed_object_point(void)
{
    const uint32_t entry_esp = g_esp;
    const Vec3 *direction = GUEST(const Vec3, guest_arg(0));
    g_esp = entry_esp - 12u;
    directed_object_point(g_ecx, direction);
    g_esp = entry_esp;
    guest_return(4);
}

/* the orientation, its inverse and the direction */
int vecmath_writes_directed_object_point(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(DirectedObject, orientation),
                           sizeof(DirectedObject) - offsetof(DirectedObject, orientation));
}

/* 0x00050EA0: set an object's heading and start everything that follows it from there:
 * the heading is brought into [0, 2 pi) (x mod 2 pi, plus 2 pi when negative), the angle as
 * given goes into the two groups of values that chase it, and their rates start at zero.
 * What the single values are is not known yet. */
#define TWO_PI    6.2831855f

typedef struct {
    uint8_t  unknown_0x000[0x18];
    float    heading;            /* +0x018 */
    uint8_t  unknown_0x01C[0x1E0 - 0x1C];
    uint32_t angle_0x1E0[3];     /* the angle as given, as bits */
    uint32_t zero_0x1EC;
    uint8_t  unknown_0x1F0[0x0C];
    uint32_t angle_0x1FC[2];     /* the angle as given, as bits */
    uint32_t zero_0x204;
    uint8_t  unknown_0x208[0x0C];
    uint32_t zero_0x214[3];
    uint8_t  unknown_0x220[0x0C];
    uint32_t zero_0x22C[3];
} HeadingFollower;
_Static_assert(offsetof(HeadingFollower, angle_0x1E0) == 0x1E0, "HeadingFollower layout");
_Static_assert(offsetof(HeadingFollower, angle_0x1FC) == 0x1FC, "HeadingFollower layout");
_Static_assert(offsetof(HeadingFollower, zero_0x214) == 0x214, "HeadingFollower layout");
_Static_assert(offsetof(HeadingFollower, zero_0x22C) == 0x22C, "HeadingFollower layout");
_Static_assert(sizeof(HeadingFollower) == 0x238, "HeadingFollower layout");

static void heading_set(HeadingFollower *o, uint32_t angle_bits)
{
    float angle;
    double wrapped;

    memcpy(&angle, &angle_bits, sizeof angle);
    wrapped = float_fmod(angle, TWO_PI);
    if (wrapped < *GUEST(const float, GAME_FLOAT_0_VA))      /* a NaN stays as it is */
        wrapped = x87_add(wrapped, *GUEST(const float, TWO_PI_VA));
    o->heading = (float)wrapped;

    for (int i = 0; i < 3; i++)
        o->angle_0x1E0[i] = angle_bits;
    for (int i = 0; i < 2; i++)
        o->angle_0x1FC[i] = angle_bits;
    o->zero_0x1EC = 0;
    o->zero_0x204 = 0;
    memset(o->zero_0x214, 0, sizeof o->zero_0x214);
    memset(o->zero_0x22C, 0, sizeof o->zero_0x22C);
}

/* thiscall, (angle, a float); eax = 0, the last value stored */
void vecmath_glue_heading_set(void)
{
    heading_set(GUEST(HeadingFollower, g_ecx), guest_arg(0));
    g_eax = 0;
    guest_return(4);
}

int vecmath_writes_heading_set(GuestRange *out, int max)
{
    const uint32_t follow = (uint32_t)offsetof(HeadingFollower, angle_0x1E0);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(HeadingFollower, heading), sizeof(float));
    return add_write_range(out, max, n, g_ecx + follow, (uint32_t)sizeof(HeadingFollower) - follow);
}

/* 0x00050800: keep an angle, brought into [0, 2 pi): x mod 2 pi, plus 2 pi when that is negative (a
 * NaN stays). The same heading field heading_set writes, and only that. */
#define FLOAT_FMOD_VA 0x000D41B0u    /* (x, y), floats; result on the x87 */
#define TWO_PI_BITS   0x40C90FDBu    /* 6.2831855f */

static void heading_store(HeadingFollower *o, uint32_t angle_bits)
{
    const uint32_t args[2] = { angle_bits, TWO_PI_BITS };
    guest_thiscall(FLOAT_FMOD_VA, 0, 2, args);
    const double wrapped = guest_pop_st0();
    o->heading = (float)wrapped;
    if (wrapped < *GUEST(const float, GAME_FLOAT_0_VA))
        o->heading = (float)x87_add(wrapped, *GUEST(const float, TWO_PI_VA));
}

/* thiscall, (angle, a float), ret 4, one saved register; its caller (0x00057F90) reads no result */
void vecmath_glue_heading_store(void)
{
    const uint32_t entry = g_esp, angle = guest_arg(0);
    g_esp = entry - 4u;
    heading_store(GUEST(HeadingFollower, g_ecx), angle);
    g_esp = entry;
    guest_return(4);
}

int vecmath_writes_heading_store(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(HeadingFollower, heading), sizeof(float));
}

#ifndef RECOMP_XMM_DEFINED
#define RECOMP_XMM_DEFINED
typedef union RecompXmm { float f[4]; double d[2]; uint32_t u[4]; int32_t i[4]; uint64_t q[2]; } RecompXmm;
#endif
extern __thread RecompXmm g_xmm0;

/* 0x000FA050: keep an angle in [0, 2 pi). The fmod result is stored in the
 * angle's argument slot; the x87 comparison uses the unrounded remainder,
 * while the returned value is the stored float plus 2 pi when it is negative.
 * The comparison's unordered case takes the no-add path, as in the original. */
static float positive_angle_remainder(uint32_t angle_bits, uint32_t ecx, float *argument)
{
    const uint32_t args[2] = { angle_bits, TWO_PI_BITS };
    const double zero = *GUEST(const float, GAME_FLOAT_0_VA);
    guest_thiscall(FLOAT_FMOD_VA, ecx, 2, args);
    const double remainder = guest_pop_st0();
    *argument = (float)remainder;

    /* Keep the same two x87 pops around the comparison as fcompi/fstp. */
    guest_push_st0(remainder);
    guest_push_st0(zero);
    const uint16_t cc = x87_compare(zero, remainder);
    guest_pop_st0();
    guest_pop_st0();

    float result = *argument;
    if (!(cc & (X87_C0 | X87_C3)))
        result += *GUEST(const float, TWO_PI_VA);
    return result;
}

void vecmath_glue_positive_angle_remainder(void)
{
    const uint32_t entry = g_esp, ecx = g_ecx, angle = guest_arg(0);
    const float result = positive_angle_remainder(angle, ecx, GUEST(float, entry + 4u));
    g_xmm0 = (RecompXmm){ .f = { result } };
    guest_return(4);
}

int vecmath_writes_positive_angle_remainder(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(float));
}

/* 0x00139AF0: the C runtime's float to integer: towards zero, whatever rounding the FPU is
 * set to, 64 bits wide. It stores the value rounded the FPU's way, then steps back by one
 * when that went away from zero, which the sign of the remainder tells (a float, kept). What
 * does not fit (or a NaN) gives the lowest integer. */
static int64_t float_to_integer(double value)
{
    const int64_t nearest = x87_store_int64(value, x87_control_word());
    float rest;

    if (nearest == 0 || nearest == INT64_MIN)
        return nearest;
    rest = (float)x87_sub(value, (double)nearest);
    if (signbit((float)value))
        return nearest + (rest > 0.0f ? 1 : 0);
    return nearest - (rest < 0.0f ? 1 : 0);
}

/* the value on the x87 stack, popped; the result in edx:eax (nearly every caller reads only
 * eax, which is what the harness compares) */
void vecmath_glue_float_to_integer(void)
{
    const uint64_t result = (uint64_t)float_to_integer(guest_pop_st0());
    g_eax = (uint32_t)result;
    g_edx = (uint32_t)(result >> 32);
    guest_return(0);
}

/* 0x000FA3D0: advance a track that runs forwards and backwards, and give its value. The place
 * on the track (0 to 1) moves by dt * rate. On passing an end it stops there and turns round;
 * a turn is taken off the count, the last one stops it (rate 0), and a count of 0 turns for
 * ever. A track that stands still gives nothing (false); a NaN rate goes on. */
#define VEC4_TRACK_VALUE_VA 0x000FA330u
typedef struct {
    uint32_t track;             /* +0x00  VectorKeyTrack * */
    float    rate;              /* +0x04  per second; negative on the way back */
    float    place;             /* +0x08 */
    uint32_t turns;             /* +0x0C */
} TurningTrack;
_Static_assert(offsetof(TurningTrack, turns) == 0x0C, "TurningTrack layout");

static bool turning_track_advance(TurningTrack *t, uint32_t out, float dt)
{
    const float end = *GUEST(const float, GAME_FLOAT_1_VA);
    if (t->rate == 0.0f)
        return false;
    const float place = dt * t->rate + t->place;
    const bool past_end = place > end, past_start = 0.0f > place;
    t->place = past_end ? end : past_start ? 0.0f : place;
    if (past_end || past_start) {
        t->rate = t->turns == 1 ? 0.0f : 0.0f - t->rate;
        if (t->turns)
            t->turns--;
    }
    uint32_t args[2] = { out, 0 };
    memcpy(&args[1], &t->place, sizeof(float));
    guest_thiscall(VEC4_TRACK_VALUE_VA, t->track, 2, args);
    return true;
}

/* thiscall (out, dt); ret 8; the answer is in al */
void vecmath_glue_turning_track_advance(void)
{
    const uint32_t out = guest_arg(0), dt_bits = guest_arg(1);
    float dt;
    memcpy(&dt, &dt_bits, sizeof dt);
    const bool moved = turning_track_advance(GUEST(TurningTrack, g_ecx), out, dt);
    g_eax = (g_eax & ~0xFFu) | (moved ? 1u : 0u);
    guest_return(8);
}

/* the rate, the place and the count, and the value (all that 0x000FA330 writes) */
int vecmath_writes_turning_track_advance(GuestRange *out, int max)
{
    const uint32_t from = (uint32_t)offsetof(TurningTrack, rate);
    const int n = add_write_range(out, max, 0, g_ecx + from, (uint32_t)sizeof(TurningTrack) - from);
    return add_write_range(out, max, n, guest_arg(0), sizeof(Vec4));
}

/* 0x0010F100: what a set of tracks gives at time t: an offset, a colour and its fourth part, each
 * from its own track or, without one, from a fixed value. With flag 8 the time asked for is not t
 * but a fixed fraction of each track. */
#define SCALAR_TRACK_SAMPLE_VA 0x000CE130u   /* thiscall (track), (t, out, start) */
enum { TRACKS_AT_FRACTION = 8 };
typedef struct { int16_t tick, unknown_0x02; float value; } ScalarKey;
_Static_assert(sizeof(ScalarKey) == 8, "ScalarKey size");
typedef struct {
    float    colour[4];          /* +0x00  without a colour track */
    Vec3     offset;             /* +0x10  without an offset track */
    uint32_t colour_track;       /* +0x1C  KeyTrack * of PointKey, or 0: the first three parts */
    uint32_t offset_track;       /* +0x20  KeyTrack * of PointKey, or 0 */
    uint32_t alpha_track;        /* +0x24  KeyTrack * of ScalarKey, or 0: the fourth part */
    uint32_t flags;              /* +0x28 */
    float    when;               /* +0x2C  the start time, or the fraction with flag 8 */
} LookTracks;
_Static_assert(sizeof(LookTracks) == 0x30, "LookTracks size");
_Static_assert(offsetof(LookTracks, colour_track) == 0x1C, "LookTracks layout");

typedef struct { float time; int32_t last_tick; } LookScratch;

/* sample one track. `last_key` is its last key, whose first half word is the tick; the tick is
 * left in the scratch when it is used (kept) */
static void look_track_sample(const LookTracks *t, uint32_t track, uint32_t last_key, uint32_t sample_va,
                              uint32_t out, LookScratch *scratch)
{
    uint32_t arguments[3] = { 0, out, 1 };
    float time = scratch->time;
    if (t->flags & TRACKS_AT_FRACTION) {
        scratch->last_tick = *GUEST(const int16_t, last_key);
        time = (float)x87_mul(x87_mul(scratch->last_tick, *GUEST(const float, SECONDS_PER_TICK_VA)), t->when);
    }
    memcpy(&arguments[0], &time, sizeof time);
    guest_thiscall(sample_va, track, 3, arguments);
}

static void look_point_sample(const LookTracks *t, uint32_t track_va, uint32_t out, LookScratch *scratch)
{
    const KeyTrack *track = GUEST(const KeyTrack, track_va);
    look_track_sample(t, track_va, track->keys_va + ((uint32_t)track->count - 1u) * (uint32_t)sizeof(PointKey),
                      POINT_TRACK_SAMPLE_VA, out, scratch);
}

static void look_tracks_sample(const LookTracks *t, uint32_t offset_va, uint32_t colour_va, uint32_t point_va,
                               LookScratch *scratch)
{
    Vec4 *colour = GUEST(Vec4, colour_va);
    if (t->offset_track)
        look_point_sample(t, t->offset_track, offset_va, scratch);
    else
        *GUEST(Vec3, offset_va) = t->offset;
    if (t->colour_track) {
        look_point_sample(t, t->colour_track, point_va, scratch);
        const Vec3 *point = GUEST(const Vec3, point_va);
        *colour = (Vec4){ x87_float_copy(point->x), point->y, point->z, 1.0f };
    } else {
        memcpy(colour, t->colour, sizeof *colour);
    }
    if (t->alpha_track) {
        const KeyTrack *track = GUEST(const KeyTrack, t->alpha_track);
        look_track_sample(t, t->alpha_track, track->keys_va + ((uint32_t)track->count - 1u) * (uint32_t)sizeof(ScalarKey),
                          SCALAR_TRACK_SAMPLE_VA, colour_va + (uint32_t)offsetof(Vec4, w), scratch);
    }
}

/* thiscall (t, offset out, colour out), ret 0xC; no result. A sampled point is a local at the top
 * of the 0x0C-byte frame, two saved registers below. The first two argument slots are reused: the
 * time since the start, and the tick of the last key. */
void vecmath_glue_look_tracks_sample(void)
{
    const uint32_t entry = g_esp, offset = guest_arg(1), colour = guest_arg(2);
    const LookTracks *t = GUEST(const LookTracks, g_ecx);
    LookScratch *scratch = GUEST(LookScratch, entry + 4u);
    scratch->time = (float)x87_sub(scratch->time, t->when);
    g_esp = entry - 0x14u;
    look_tracks_sample(t, offset, colour, entry - 0x0Cu, scratch);
    g_esp = entry;
    guest_return(12);
}

/* the two results and the two argument slots; the samplers otherwise write their own arguments */
int vecmath_writes_look_tracks_sample(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(1), sizeof(Vec3));
    n = add_write_range(out, max, n, guest_arg(2), sizeof(Vec4));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(LookScratch));
}

/* 0x0010F880: what several sets of tracks give together at the game's time now: the offsets of the
 * sets that move, averaged, and the colours of the ones that tint, multiplied. */
#define LOOK_TRACKS_SAMPLE_VA 0x0010F100u    /* thiscall (time, offset out, colour out) */
#define LOOK_VEC3_ADD_VA      0x000D4770u    /* registers: out, a; (b) */
#define LOOK_VEC3_SCALE_VA    0x000D4A10u    /* registers: out, v; (float) */
#define LOOK_VEC4_MULTIPLY_VA 0x000D4960u    /* registers: out, a; (b) */
#define LOOK_GAME_GLOBAL_VA   0x00286768u
enum { TRACKS_OFF = 0x01, TRACKS_MOVE = 0x10, TRACKS_TINT = 0x20 };
typedef struct { uint8_t unknown_0x00[0x0C]; float time; } LookGame;         /* +0x0C */
typedef struct {
    int32_t  count;              /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t sets;               /* +0x08  LookTracks[] */
} LookSets;
typedef struct { int32_t moving, number; } LookSetsScratch;

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t unknown_0x00[0x14];
    Vec3    offset;              /* +0x14 */
    Vec4    colour;              /* +0x20 */
} LookSetsFrame;
_Static_assert(sizeof(LookSetsFrame) == 0x30, "LookSetsFrame layout");

static void look_sets_sample(const LookSets *looks, uint32_t offset_va, uint32_t colour_va, LookSetsScratch *scratch,
                             uint32_t frame_va)
{
    const uint32_t one_offset = frame_va + (uint32_t)offsetof(LookSetsFrame, offset);
    const uint32_t one_colour = frame_va + (uint32_t)offsetof(LookSetsFrame, colour);
    uint32_t arguments[3] = { 0, one_offset, one_colour };

    *GUEST(Vec3, offset_va) = (Vec3){ 0.0f, 0.0f, 0.0f };
    *GUEST(Vec4, colour_va) = (Vec4){ 1.0f, 1.0f, 1.0f, 1.0f };
    if (looks->count <= 0)
        return;
    memcpy(&arguments[0], &GUEST(const LookGame, GUEST_U32(LOOK_GAME_GLOBAL_VA))->time, sizeof(float));
    scratch->moving = 0;
    for (scratch->number = 0; scratch->number < looks->count; scratch->number++) {
        const uint32_t set_va = looks->sets + (uint32_t)scratch->number * (uint32_t)sizeof(LookTracks);
        const LookTracks *set = GUEST(const LookTracks, set_va);
        if (set->flags & TRACKS_OFF)
            continue;
        guest_thiscall(LOOK_TRACKS_SAMPLE_VA, set_va, 3, arguments);
        if (set->flags & TRACKS_MOVE) {
            guest_call(LOOK_VEC3_ADD_VA, offset_va, offset_va, 1, &one_offset);
            scratch->moving++;
        }
        if (set->flags & TRACKS_TINT)
            guest_call(LOOK_VEC4_MULTIPLY_VA, colour_va, colour_va, 1, &one_colour);
    }
    if (scratch->moving) {
        const float share = (float)x87_div(1.0, scratch->moving);
        uint32_t bits;
        memcpy(&bits, &share, sizeof bits);
        guest_call(LOOK_VEC3_SCALE_VA, offset_va, offset_va, 1, &bits);
    }
}

/* thiscall (offset out, colour out); ret 8; its one caller (0x00109730) uses no result. The two
 * arguments are reused, when there are sets: how many moved, and the number of the set. */
void vecmath_glue_look_sets_sample(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(LookSetsFrame);
    const uint32_t offset = guest_arg(0), colour = guest_arg(1);
    g_esp = frame;
    look_sets_sample(GUEST(const LookSets, g_ecx), offset, colour, GUEST(LookSetsScratch, entry + 4u), frame);
    g_esp = entry;
    guest_return(8);
}

int vecmath_writes_look_sets_sample(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(Vec3));
    n = add_write_range(out, max, n, guest_arg(1), sizeof(Vec4));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(LookSetsScratch));
}

/* 0x0010F6D0: a set of tracks (0x0010F100 samples it) goes on to the game's time now. A set not started yet
 * starts now. A track that is over goes away, or, in a set that loops, its length is added to the start; a
 * set with no track left is off, and back to its fixed values unless it is to keep the last ones. The
 * lengths are compared with the time as it was at first (kept). */
#define LOOK_TRACKS_RESET_VA 0x0010F240u     /* thiscall; plain ret; eax = 0 */
enum { TRACKS_LOOP = 0x04, TRACKS_KEEP_LAST = 0x40 };
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t tracks[3]; } LookTrackPlaces;        /* +0x1C  colour, offset, alpha */
_Static_assert(offsetof(LookTrackPlaces, tracks) == offsetof(LookTracks, colour_track), "LookTrackPlaces layout");

/* the last key's tick, 0 without a track */
static int16_t point_track_last_tick(uint32_t track_va)
{
    const KeyTrack *track = GUEST(const KeyTrack, track_va);
    return track_va ? GUEST(const PointKey, track->keys_va)[track->count - 1].tick : (int16_t)0;
}

static int16_t scalar_track_last_tick(uint32_t track_va)
{
    const KeyTrack *track = GUEST(const KeyTrack, track_va);
    return track_va ? GUEST(const ScalarKey, track->keys_va)[track->count - 1].tick : (int16_t)0;
}

/* `slot` ends up with the track's length in seconds */
static void look_track_end(LookTracks *t, uint32_t flags, uint32_t *track_va, int16_t last_tick, double elapsed, float *slot)
{
    if (!*track_va)
        return;
    const float length = (float)x87_mul(last_tick, *GUEST(const float, SECONDS_PER_TICK_VA));
    *slot = length;
    if (!(elapsed > length))
        return;
    if (flags & TRACKS_LOOP)
        t->when = (float)x87_sub(t->when, length);
    else
        *track_va = 0;
}

static void look_tracks_step(uint32_t tracks_va, float *slot)
{
    LookTracks *t = GUEST(LookTracks, tracks_va);
    uint32_t *track = GUEST(LookTrackPlaces, tracks_va)->tracks;
    const uint32_t flags = t->flags;
    if (flags & TRACKS_AT_FRACTION)
        return;
    if (t->when <= *GUEST(const float, GAME_FLOAT_0_VA))
        memcpy(&t->when, slot, sizeof t->when);
    const double elapsed = x87_sub(*slot, t->when);
    look_track_end(t, flags, &track[1], point_track_last_tick(track[1]), elapsed, slot);
    look_track_end(t, flags, &track[0], point_track_last_tick(track[0]), elapsed, slot);
    look_track_end(t, flags, &track[2], scalar_track_last_tick(track[2]), elapsed, slot);
    if (track[1] || track[0] || track[2])
        return;
    t->flags |= TRACKS_OFF;
    if (!(t->flags & TRACKS_KEEP_LAST))
        guest_thiscall(LOOK_TRACKS_RESET_VA, tracks_va, 0, NULL);
}

/* thiscall (time: a float, whose slot is used again); ret 4; no saved register at the one call; its caller
 * (0x0010F850) reads no result */
void vecmath_glue_look_tracks_step(void)
{
    look_tracks_step(g_ecx, GUEST(float, g_esp + 4u));
    guest_return(4);
}

int vecmath_writes_look_tracks_step(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(LookTracks));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(float));
}

/* 0x0010F240: restore a track set's fixed colour and offset and switch it off.
 * The track pointers are not cleared (kept): this resets values, not selection. */
static void look_tracks_reset(LookTracks *t)
{
    t->flags |= TRACKS_OFF;
    t->offset.x = 0.0f;
    t->offset.y = 0.0f;
    t->offset.z = 0.0f;
    t->colour[0] = 1.0f;
    t->colour[1] = 1.0f;
    t->colour[2] = 1.0f;
    t->colour[3] = 1.0f;
    t->when = 0.0f;
}

/* thiscall, plain ret; the original leaves eax zero; its caller returns immediately. */
void vecmath_glue_look_tracks_reset(void)
{
    look_tracks_reset(GUEST(LookTracks, g_ecx));
    g_eax = 0;
    guest_return(0);
}

int vecmath_writes_look_tracks_reset(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(LookTracks));
}

/* ---- how fast a vec3 curve moves ---- */

#define CURVE_VEC3_ADD_VA        0x000D4770u /* registers: out, a; (b) */
#define CURVE_VEC3_ADD_SCALED_VA 0x000D4B10u /* registers: to, v; (float) */
#define CURVE_VEC3_SCALE_VA      0x000D4A10u /* registers: out, v; (float) */
#define CURVE_VEC3_SCALE_BY_VA   0x000D4A90u /* thiscall (float) */
#define CURVE_VEC3_ADD_TO_VA     0x000D47B0u /* registers: to, v */

/* the original's locals, at its own addresses */
typedef struct {
    uint8_t unknown_0x00[8];
    float   per_second;          /* +0x08  1 / the time between the two keys */
    Vec3    square;              /* +0x0C  the coefficients of the slope: of u */
    Vec3    slope_out;           /* +0x18  of the key before */
    Vec3    slope_in;            /* +0x24  of the key after */
    Vec3    to, from;            /* +0x30  the two values */
    Vec3    cube;                /* +0x48  of u squared */
} CurveSlopeFrame;
_Static_assert(offsetof(CurveSlopeFrame, square) == 0x0C, "CurveSlopeFrame layout");
_Static_assert(offsetof(CurveSlopeFrame, cube) == 0x48, "CurveSlopeFrame layout");
_Static_assert(sizeof(CurveSlopeFrame) == 0x54, "CurveSlopeFrame layout");

static void curve_add_scaled(uint32_t to_va, uint32_t v_va, float by)
{
    const uint32_t bits = float_bits(by);
    guest_call(CURVE_VEC3_ADD_SCALED_VA, to_va, v_va, 1, &bits);
}

static void curve_scale_by(uint32_t v_va, float by)
{
    const uint32_t bits = float_bits(by);
    guest_thiscall(CURVE_VEC3_SCALE_BY_VA, v_va, 1, &bits);
}

/* cube = 3 ((m0 + m1) - 2 p1 + 2 p0),   square = 2 (-m1 - 2 m0 + 3 p1 - 3 p0) */
static void curve_slope_coefficients(uint32_t frame_va)
{
    const uint32_t cube = frame_va + (uint32_t)offsetof(CurveSlopeFrame, cube);
    const uint32_t square = frame_va + (uint32_t)offsetof(CurveSlopeFrame, square);
    const uint32_t from = frame_va + (uint32_t)offsetof(CurveSlopeFrame, from), to = frame_va + (uint32_t)offsetof(CurveSlopeFrame, to);
    const uint32_t slope_out = frame_va + (uint32_t)offsetof(CurveSlopeFrame, slope_out);
    const uint32_t slope_in = frame_va + (uint32_t)offsetof(CurveSlopeFrame, slope_in);
    const uint32_t minus_one = float_bits(-1.0f);

    guest_call(CURVE_VEC3_ADD_VA, cube, slope_out, 1, &slope_in);
    curve_add_scaled(cube, to, -2.0f);
    curve_add_scaled(cube, from, 2.0f);
    curve_scale_by(cube, 3.0f);
    guest_call(CURVE_VEC3_SCALE_VA, square, slope_in, 1, &minus_one);
    curve_add_scaled(square, slope_out, -2.0f);
    curve_add_scaled(square, to, 3.0f);
    curve_add_scaled(square, from, -3.0f);
    curve_scale_by(square, 2.0f);
}

static int32_t vec3_key_after(const KeyTrack *track, float t)
{
    const Vec3Key *k = GUEST(const Vec3Key, track->keys_va);
    int32_t i;
    for (i = 1; i < track->count; i++)
        if (t >= tick_time(k[i - 1].tick) && tick_time(k[i].tick) > t)
            break;
    return i;
}

/* 0x000CD440: how fast the value of a vec3 curve (vec3_track_sample) changes at t, per second: with
 * u and the two keys as there,
 *     out = ((cube u + square) u + m0) / (time(i) - time(i-1))
 * Past the last key it is that key's slope in, divided by its own time since the start and not by
 * the time since the key before (kept). A track of one key gives that key's value (kept). u is left
 * in the time argument's slot. */
static void vec3_track_speed(const KeyTrack *track, float *t_slot, uint32_t out_va, uint32_t frame_va)
{
    const Vec3Key *k = GUEST(const Vec3Key, track->keys_va);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const uint32_t square_va = frame_va + (uint32_t)offsetof(CurveSlopeFrame, square);
    CurveSlopeFrame *f = GUEST(CurveSlopeFrame, frame_va);

    if (track->count == 1) {
        *GUEST(Vec3, out_va) = vec3_key_unpack(k[0].value);
        return;
    }
    const int32_t i = vec3_key_after(track, *t_slot);
    if (i == track->count) {
        *GUEST(Vec3, out_va) = vec3_key_unpack(k[i - 1].slope_in);
        curve_scale_by(out_va, one / tick_time(k[i - 1].tick));
        return;
    }
    f->from = vec3_key_unpack(k[i - 1].value);
    f->slope_out = vec3_key_unpack(k[i - 1].slope_out);
    f->to = vec3_key_unpack(k[i].value);
    f->slope_in = vec3_key_unpack(k[i].slope_in);
    curve_slope_coefficients(frame_va);

    const float start = tick_time(k[i - 1].tick);
    f->per_second = one / (tick_time(k[i].tick) - start);
    *t_slot = (*t_slot - start) * f->per_second;
    const uint32_t u = float_bits(*t_slot);
    guest_call(CURVE_VEC3_SCALE_VA, out_va, frame_va + (uint32_t)offsetof(CurveSlopeFrame, cube), 1, &u);
    guest_call(CURVE_VEC3_ADD_VA, out_va, out_va, 1, &square_va);
    curve_scale_by(out_va, *t_slot);
    guest_call(CURVE_VEC3_ADD_TO_VA, out_va, frame_va + (uint32_t)offsetof(CurveSlopeFrame, slope_out), 0, NULL);
    curve_scale_by(out_va, f->per_second);
}

/* thiscall (time, out); ret 8; neither caller (0x0001A730, 0x000377F0) uses a result */
void vecmath_glue_vec3_track_speed(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(CurveSlopeFrame), out = guest_arg(1);
    g_esp = frame;
    vec3_track_speed(GUEST(const KeyTrack, g_ecx), GUEST(float, entry + 4u), out, frame);
    g_esp = entry;
    guest_return(8);
}

int vecmath_writes_vec3_track_speed(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(1), sizeof(Vec3));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(float));
}

/* 0x000D7150: the turn that takes the z axis to the direction an object keeps at +0x0C, as a quaternion. */
#define TURN_BETWEEN_VA 0x000D54E0u          /* thiscall (quaternion out), (from, to); the result is out */
typedef struct { uint8_t unknown_0x00[0x0C]; Vec3 direction; } TurnTarget;          /* +0x0C */
_Static_assert(offsetof(TurnTarget, direction) == 0x0C, "TurnTarget layout");
typedef struct { Vec3 z_axis; Vec4 turn; } ZTurnFrame;                  /* the original's locals */
_Static_assert(sizeof(ZTurnFrame) == 0x1C, "ZTurnFrame size");

static void turn_from_z_axis(uint32_t object_va, uint32_t out_va, uint32_t frame_va)
{
    const uint32_t between[2] = { frame_va + (uint32_t)offsetof(ZTurnFrame, z_axis),
                                  object_va + (uint32_t)offsetof(TurnTarget, direction) };
    GUEST(ZTurnFrame, frame_va)->z_axis = (Vec3){ 0.0f, 0.0f, *GUEST(const float, GAME_FLOAT_1_VA) };
    const uint32_t turn = guest_thiscall(TURN_BETWEEN_VA, frame_va + (uint32_t)offsetof(ZTurnFrame, turn), 2, between);
    *VEC4(out_va) = *VEC4(turn);
}

/* thiscall (quaternion out); ret 4; its one caller (0x00108430) uses no result */
void vecmath_glue_turn_from_z_axis(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    g_esp = entry - (uint32_t)sizeof(ZTurnFrame);
    turn_from_z_axis(g_ecx, out, g_esp);
    g_esp = entry;
    guest_return(4);
}

int vecmath_writes_turn_from_z_axis(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(0), sizeof(Vec4)); }


/* 0x00114770: give a point-track player (above) a track by name, from its first key, looping or
 * not. With no name the player is left as it is. Returns whether it has a track. */
#define TRACK_MANAGER_VA     0x000DAAF0u      /* () -> the resource manager */
#define RESOURCE_TYPE_POINT_TRACK 0xA59BEED0u

static bool track_player_start(TrackPlayer *player, uint32_t name, bool loops)
{
    if (name) {
        const uint32_t args[2] = { RESOURCE_TYPE_POINT_TRACK, name };
        player->time = 0.0f;
        player->key = 1;
        const uint32_t manager = guest_thiscall(TRACK_MANAGER_VA, 0, 0, NULL);
        player->track = guest_thiscall(GUEST(const ResourceManagerVtable, GUEST_U32(manager))->find, manager, 2, args);
        player->flags = (uint8_t)(loops ? player->flags | TRACK_PLAYER_LOOPS : player->flags & ~TRACK_PLAYER_LOOPS);
    }
    return player->track != 0;
}

/* thiscall, (name, whether it loops: the byte alone counts); ret 8; two saved registers. The one caller
 * does not look at the result. */
void vecmath_glue_track_player_start(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    const bool loops = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 8u;
    const bool playing = track_player_start(GUEST(TrackPlayer, g_ecx), name, loops);
    g_esp = entry;
    g_eax = playing ? 1u : 0u;
    guest_return(8);
}

/* the player; finding a resource only reads */
int vecmath_writes_track_player_start(GuestRange *out, int max)
{
    return guest_arg(0) ? add_write_range(out, max, 0, g_ecx, sizeof(TrackPlayer)) : 0;
}

/* 0x000B8770: acos(x) by the C runtime while |x| is below 1; from there on what acos gives at the ends: 0, or pi for a negative x. A NaN goes to the
 * runtime. */
#define ACOS_LIMIT_VA     0x00225C28u        /* 1.0f */
#define ACOS_ZERO_VA      0x00225C20u        /* 0.0f */
#define ACOS_AT_MINUS_ONE_VA 0x00231084u     /* 3.1415927f */

static double acos_or_end(float x)
{
    if (!(fabs((double)x) >= *GUEST(const float, ACOS_LIMIT_VA)))
        return crt_acos((double)x);
    return x > *GUEST(const float, ACOS_ZERO_VA) ? *GUEST(const float, ACOS_ZERO_VA) : *GUEST(const float, ACOS_AT_MINUS_ONE_VA);
}

/* cdecl (float), the result in ST0; the argument slot is only read. vecmath_writes_none. */
void vecmath_glue_acos_or_end(void)
{
    const double r = acos_or_end(STACK_FLOAT(0));
    guest_return(0);
    guest_return_st0(r);
}


/* 0x0010C6D0: start a track in the first player of a list that is not in use, or in a new one at its end while
 * the list has room. Returns the player's number, or -1. */
#define LISTED_PLAYER_INIT_VA   0x00114750u  /* thiscall () -> the player: record_114750_init */
#define LISTED_PLAYER_END_VA    0x00029B30u  /* thiscall (): nothing */
#define LISTED_PLAYER_INSERT_VA 0x0010C650u  /* thiscall (place out, place, player) */
#define TRACK_PLAYER_START_VA   0x00114770u  /* thiscall (name, whether it loops) */
enum { LISTED_PLAYER_IN_USE = 1 };
typedef struct { uint32_t flags; uint8_t unknown_0x04[0x18]; } ListedPlayer;               /* a TrackPlayer and more */
_Static_assert(sizeof(ListedPlayer) == 0x1C, "ListedPlayer size");
typedef struct { uint32_t unknown_0x00; int32_t count, capacity; uint32_t players; } TrackPlayerList;       /* ListedPlayer[] */
_Static_assert(offsetof(TrackPlayerList, players) == 0x0C, "TrackPlayerList layout");
typedef struct { uint32_t place; ListedPlayer player; } NewPlayerFrame;      /* the original's locals */
_Static_assert(sizeof(NewPlayerFrame) == 0x20, "NewPlayerFrame size");

static uint32_t listed_player_va(const TrackPlayerList *list, int32_t index)
{
    return list->players + (uint32_t)index * (uint32_t)sizeof(ListedPlayer);
}

/* the number of one not in use, or the count */
static int32_t listed_player_unused(const TrackPlayerList *list)
{
    int32_t i = 0;
    while (i < list->count && (GUEST(const ListedPlayer, listed_player_va(list, i))->flags & LISTED_PLAYER_IN_USE))
        i++;
    return i;
}

static int32_t listed_player_add(uint32_t list_va, uint32_t frame_va)
{
    const TrackPlayerList *list = GUEST(const TrackPlayerList, list_va);
    const uint32_t record = frame_va + (uint32_t)offsetof(NewPlayerFrame, player);
    const uint32_t made = guest_thiscall(LISTED_PLAYER_INIT_VA, record, 0, NULL);
    const uint32_t insert[3] = { frame_va, listed_player_va(list, list->count), made };
    guest_thiscall(LISTED_PLAYER_INSERT_VA, list_va, 3, insert);
    guest_thiscall(LISTED_PLAYER_END_VA, record, 0, NULL);
    return list->count - 1;
}

static int32_t track_player_list_start(uint32_t list_va, const uint32_t arguments[2], uint32_t frame_va)
{
    const TrackPlayerList *list = GUEST(const TrackPlayerList, list_va);
    int32_t index = listed_player_unused(list);
    if (index >= list->count) {
        if (list->count == list->capacity)
            return -1;
        index = listed_player_add(list_va, frame_va);
    }
    const uint32_t player = listed_player_va(list, index);
    GUEST(ListedPlayer, player)->flags |= LISTED_PLAYER_IN_USE;
    guest_thiscall(TRACK_PLAYER_START_VA, player, 2, arguments);
    return index;
}

/* thiscall (name, whether it loops); ret 8; 0x20 bytes of locals and two saved registers; eax = the number */
void vecmath_glue_track_player_list_start(void)
{
    const uint32_t entry = g_esp, arguments[2] = { guest_arg(0), guest_arg(1) };
    g_esp = entry - 0x28u;
    g_eax = (uint32_t)track_player_list_start(g_ecx, arguments, entry - (uint32_t)sizeof(NewPlayerFrame));
    g_esp = entry;
    guest_return(8);
}

/* The player, and the count when it is a new one: it goes at the end of a block that has the room. */
int vecmath_writes_track_player_list_start(GuestRange *out, int max)
{
    const TrackPlayerList *list = GUEST(const TrackPlayerList, g_ecx);
    const int32_t index = listed_player_unused(list);
    if (index >= list->count && list->count == list->capacity)
        return 0;
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(TrackPlayerList, count), sizeof(int32_t));
    return add_write_range(out, max, n, listed_player_va(list, index), sizeof(ListedPlayer));
}
