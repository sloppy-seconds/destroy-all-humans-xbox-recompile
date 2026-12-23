/*
 * Keyframe tracks: a value over time, stored as keys at 1/60 s ticks. Found
 * under the zap gun's arc (its texture animation), but general.
 *
 * Both lookups take a starting index (the last result, so a track played
 * forwards finds its place at once) and return the index i of the first key
 * later than t whose predecessor is not: key i-1 holds at t.
 */
#include "readable.h"
#include <stdbool.h>
#include "types/anim.h"

#include <string.h>

/* A key that holds a value until the next. */
typedef struct {
    int16_t  tick;               /* +0x00 time in 1/60 s */
    uint16_t pad;
    uint32_t value;              /* +0x04 */
} StepKey;

/* A key on a curve: the value there and the slopes into and out of it. */
typedef struct {
    int16_t  tick;               /* +0x00 */
    uint16_t pad;
    float    value;              /* +0x04 */
    float    slope_in;           /* +0x08 */
    float    slope_out;          /* +0x0C */
} CurveKey;
_Static_assert(sizeof(StepKey) == 8, "StepKey size");
_Static_assert(sizeof(CurveKey) == 16, "CurveKey size");

#define TWO_VA              0x00226194u
#define THREE_VA            0x00226190u

/* 0x000CE410: the held value at t. Returns the index found (count when t is
 * past the last key, whose value then holds). Comparisons are false for a
 * NaN t, so it runs to the end. The original's loop is unrolled by four:
 * the same keys, tested in the same order. */
static int32_t step_track_sample(const KeyTrack *tr, float t, uint32_t *out, int32_t start)
{
    const StepKey *k = GUEST(const StepKey, tr->keys_va);
    int32_t i;
    for (i = start; i < tr->count; i++)
        if (t >= tick_time(k[i - 1].tick) && tick_time(k[i].tick) > t)
            break;
    *out = k[i - 1].value;
    return i;
}

void anim_glue_step_track_sample(void)
{
    uint32_t out = guest_arg(1);
    g_eax = (uint32_t)step_track_sample(GUEST(const KeyTrack, g_ecx), *GUEST(float, g_esp + 4u),
                                        GUEST(uint32_t, out), (int32_t)guest_arg(2));
    guest_return(12);
}

/* 0x000CDF40: the curve's value at t: a cubic Hermite between key i-1 and
 * key i, u = (t - t0) / (t1 - t0), with key i-1's out slope and key i's in
 * slope. Past the last key, its value. Returns the index found. */
int32_t curve_track_sample(const KeyTrack *tr, float t, float *out, int32_t start)
{
    const CurveKey *k = GUEST(const CurveKey, tr->keys_va);
    int32_t i;
    for (i = start; i < tr->count; i++)
        if (t >= tick_time(k[i - 1].tick) && tick_time(k[i].tick) > t)
            break;
    if (i == tr->count) {
        *out = k[tr->count - 1].value;
        return i;
    }
    const CurveKey *a = &k[i - 1], *b = &k[i];
    float t0 = tick_time(a->tick);
    float u = (t - t0) / (tick_time(b->tick) - t0);
    const float two = *GUEST(const float, TWO_VA), three = *GUEST(const float, THREE_VA);
    float p0 = a->value, m0 = a->slope_out, p1 = b->value, m1 = b->slope_in;
    /* p(u) = c3 u^3 + c2 u^2 + m0 u + p0 */
    float c3 = ((p0 * two - p1 * two) + m1) + m0;
    float c2 = ((p1 * three - p0 * three) - m0 * two) - m1;
    *out = ((c3 * u + c2) * u + m0) * u + p0;
    return i;
}

void anim_glue_curve_track_sample(void)
{
    uint32_t out = guest_arg(1);
    g_eax = (uint32_t)curve_track_sample(GUEST(const KeyTrack, g_ecx), *GUEST(float, g_esp + 4u),
                                         GUEST(float, out), (int32_t)guest_arg(2));
    guest_return(12);
}

int anim_writes_arg1_word(GuestRange *out, int max) { return add_write_range(out, max, 0, guest_arg(1), 4); }

/* ---------------------------------------------------------------- texture animation */

/* A texture animation: nine tracks over time. Two vec3 curves (colours, as
 * far as the uses show), six scalar curves for a value and the 2D texture
 * transform, and a step track that picks the texture frame. */
typedef struct {
    uint32_t unknown_0x00;
    KeyTrack colour_a;           /* +0x04 vec3 -> target +0x50 */
    KeyTrack colour_b;           /* +0x0C vec3 -> target +0x5C */
    KeyTrack value_68;           /* +0x14 -> target +0x68 */
    KeyTrack offset_u;           /* +0x1C -> target +0x08 */
    KeyTrack offset_v;           /* +0x24 -> target +0x0C */
    KeyTrack scale_u;            /* +0x2C -> target +0x10 */
    KeyTrack scale_v;            /* +0x34 -> target +0x14 */
    KeyTrack angle;              /* +0x3C -> target +0x18 */
    KeyTrack frame;              /* +0x44 step: texture frame */
} TextureAnim;
_Static_assert(offsetof(TextureAnim, frame) == 0x44, "TextureAnim.frame");

/* Where each track's search resumes: nine 16-bit indices, all 1 at the start
 * (weapons.c anim_cursors_reset). */
enum { CUR_COLOUR_A, CUR_COLOUR_B, CUR_VALUE_68, CUR_OFFSET_U, CUR_OFFSET_V,
       CUR_SCALE_U, CUR_SCALE_V, CUR_ANGLE, CUR_FRAME, CURSORS };

#define VEC3_TRACK_SAMPLE_VA  0x000CD0B0u
#define CURVE_TRACK_SAMPLE_VA 0x000CDF40u
#define STEP_TRACK_SAMPLE_VA  0x000CE410u
#define SET_TEXTURE_FRAME_VA  0x000E5FF0u
#define UV_TRANSFORM_BUILD_VA 0x000E5970u

/* Sample one track through its routine; `out` is a guest address. */
static void sample(uint32_t fn, uint32_t track, uint32_t t_bits, uint32_t out, uint16_t *cursor, uint32_t frame)
{
    uint32_t args[3] = { t_bits, out, (uint32_t)(int32_t)(int16_t)*cursor };
    g_esp = frame;
    *cursor = (uint16_t)guest_call(fn, track, g_edx, 3, args);
}

/* 0x000CE9E0: evaluate the animation at time t into `target` (a material:
 * colours at +0x50/+0x5C, a value at +0x68, the UvTransform at +0x08, the
 * texture frame), then rebuild the texture transform. Tracks without keys
 * are left alone. The original uses its own argument slots as scratch: the
 * scalar outputs for +0x68 and the angle go through the target pointer's
 * slot (`slot_target`), the frame through the cursors pointer's
 * (`slot_cursors`), and the vec3s through a local (`local`). */
static void texture_anim_eval(const TextureAnim *a, uint32_t a_va, uint32_t t_bits, uint16_t *cur,
                              uint32_t target, uint32_t slot_target, uint32_t slot_cursors,
                              uint32_t local, uint32_t frame)
{
#define TRACK(field) (a_va + (uint32_t)offsetof(TextureAnim, field))
    if (a->colour_a.count) {
        sample(VEC3_TRACK_SAMPLE_VA, TRACK(colour_a), t_bits, local, &cur[CUR_COLOUR_A], frame);
        memcpy(GUEST(uint8_t, target + 0x50u), GUEST(uint8_t, local), 12);
    }
    if (a->colour_b.count) {
        sample(VEC3_TRACK_SAMPLE_VA, TRACK(colour_b), t_bits, local, &cur[CUR_COLOUR_B], frame);
        memcpy(GUEST(uint8_t, target + 0x5Cu), GUEST(uint8_t, local), 12);
    }
    if (a->value_68.count) {
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(value_68), t_bits, slot_target, &cur[CUR_VALUE_68], frame);
        GUEST_U32(target + 0x68u) = GUEST_U32(slot_target);
    }
    if (a->offset_u.count)
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(offset_u), t_bits, target + 0x08u, &cur[CUR_OFFSET_U], frame);
    if (a->offset_v.count)
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(offset_v), t_bits, target + 0x0Cu, &cur[CUR_OFFSET_V], frame);
    if (a->angle.count) {
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(angle), t_bits, slot_target, &cur[CUR_ANGLE], frame);
        GUEST_U32(target + 0x18u) = GUEST_U32(slot_target);
    }
    if (a->scale_u.count)
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(scale_u), t_bits, target + 0x10u, &cur[CUR_SCALE_U], frame);
    if (a->scale_v.count)
        sample(CURVE_TRACK_SAMPLE_VA, TRACK(scale_v), t_bits, target + 0x14u, &cur[CUR_SCALE_V], frame);
    if (a->frame.count) {
        sample(STEP_TRACK_SAMPLE_VA, TRACK(frame), t_bits, slot_cursors, &cur[CUR_FRAME], frame);
        uint32_t args[2] = { 0, GUEST_U32(slot_cursors) };
        g_esp = frame;
        guest_call(SET_TEXTURE_FRAME_VA, target, g_edx, 2, args);
    }
    g_esp = frame;
    guest_call(UV_TRANSFORM_BUILD_VA, target, g_edx, 0, NULL);
#undef TRACK
}

void anim_glue_texture_anim_eval(void)
{
    uint32_t entry = g_esp;
    uint32_t t_bits = guest_arg(1), cursors = guest_arg(3), target = guest_arg(4);
    /* frame: sub 0xC, then ebx, ebp, esi, edi saved */
    texture_anim_eval(GUEST(const TextureAnim, g_ecx), g_ecx, t_bits, GUEST(uint16_t, cursors), target,
                      entry + 0x14u, entry + 0x10u, entry - 0x0Cu, entry - 0x1Cu);
    g_esp = entry;
    guest_return(20);
}

/* The frame switch changes texture reference counts (0xE6430 / 0xE6410):
 * not repeatable, so animations with a frame track run the original alone. */
int anim_writes_texture_anim_eval(GuestRange *out, int max)
{
    const TextureAnim *a = GUEST(const TextureAnim, g_ecx);
    if (a->frame.count)
        return -1;
    int n = add_write_range(out, max, 0, guest_arg(4) + 0x08u, 0x64u);
    return add_write_range(out, max, n, guest_arg(3), CURSORS * 2u);
}

/* ---------------------------------------------------------------- playing it */

/* Plays a texture animation on a material (the zap gun's arc has one). */
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t instance_va;        /* +0x10 -> +0x0C must be set, +0x10 the clip */
    uint8_t  unknown_0x14[0x10];
    uint32_t target_va;          /* +0x24 the material */
    uint16_t cursors[CURSORS];   /* +0x28 */
    uint16_t pad_0x3A;
    float    time;               /* +0x3C seconds into the clip */
    uint8_t  playing;            /* +0x40 */
} TextureAnimPlayer;
_Static_assert(offsetof(TextureAnimPlayer, cursors) == 0x28, "TextureAnimPlayer.cursors");
_Static_assert(offsetof(TextureAnimPlayer, time) == 0x3C, "TextureAnimPlayer.time");
_Static_assert(offsetof(TextureAnimPlayer, playing) == 0x40, "TextureAnimPlayer.playing");

/* The clip: its animation at +0x0C, its length at +0x30. */
#define CLIP_ANIM(clip)   GUEST_U32((clip) + 0x0Cu)
#define CLIP_PERIOD(clip) (*GUEST(const float, (clip) + 0x30u))
#define ANIM_CURSORS_RESET_VA  0x00093260u
#define TEXTURE_ANIM_EVAL_VA   0x000CE9E0u

/* The clip being played, or 0 when there is nothing to play. */
static uint32_t player_clip(const TextureAnimPlayer *p)
{
    if (!p->playing || !p->instance_va || !GUEST_U32(p->instance_va + 0x0Cu))
        return 0;
    uint32_t clip = GUEST_U32(p->instance_va + 0x10u);
    return clip && CLIP_ANIM(clip) ? clip : 0;
}

/* 0x000933E0: advance by dt; past the clip's end, rewind the cursors and
 * bring the time back into (.., period] by whole periods. Then evaluate the
 * animation onto the material, from the previous time to the new. The
 * original leaves the period in the dt argument's slot (`dt_slot`) and
 * keeps the previous time at `prev_slot`. */
static void texture_anim_player_update(TextureAnimPlayer *p, uint32_t p_va, uint32_t dt_slot,
                                       uint32_t prev_slot, uint32_t frame)
{
    uint32_t clip = player_clip(p);
    if (!clip)
        return;
    float period = CLIP_PERIOD(clip);
    memcpy(GUEST(uint8_t, prev_slot), &p->time, 4);
    double t = x87_add(*GUEST(float, dt_slot), p->time);
    p->time = (float)t;
    memcpy(GUEST(uint8_t, dt_slot), &period, 4);
    if (!(x87_compare(t, period) & (X87_C0 | X87_C3))) {          /* t > period */
        g_esp = frame;
        guest_call(ANIM_CURSORS_RESET_VA, p_va + (uint32_t)offsetof(TextureAnimPlayer, cursors), g_edx, 0, NULL);
        double w = p->time;
        do
            w = x87_sub(w, period);
        while (!(x87_compare(w, period) & (X87_C0 | X87_C3)));     /* w > period */
        p->time = (float)w;
    }
    uint32_t time_bits, period_bits;
    memcpy(&time_bits, &p->time, 4);
    memcpy(&period_bits, &period, 4);
    uint32_t args[5] = { GUEST_U32(prev_slot), time_bits, period_bits,
                         p_va + (uint32_t)offsetof(TextureAnimPlayer, cursors), p->target_va };
    g_esp = frame;
    guest_call(TEXTURE_ANIM_EVAL_VA, CLIP_ANIM(clip), g_edx, 5, args);
}

void anim_glue_texture_anim_player_update(void)
{
    uint32_t entry = g_esp;
    /* frame: the scratch slot (push ecx) at entry-4, then esi saved */
    texture_anim_player_update(GUEST(TextureAnimPlayer, g_ecx), g_ecx, entry + 4u, entry - 4u, entry - 8u);
    g_esp = entry;
    guest_return(4);
}

/* Writes the cursors and the time, and through texture_anim_eval the
 * material; with a frame track that is not repeatable (see above). */
int anim_writes_texture_anim_player_update(GuestRange *out, int max)
{
    const TextureAnimPlayer *p = GUEST(const TextureAnimPlayer, g_ecx);
    uint32_t clip = player_clip(p);
    if (!clip)
        return 0;
    if (GUEST(const TextureAnim, CLIP_ANIM(clip))->frame.count)
        return -1;
    int n = add_write_range(out, max, 0, g_ecx + 0x28u, 0x18u);
    return add_write_range(out, max, n, p->target_va + 0x08u, 0x64u);
}


/* 0x000CF0B0: the next value of a curve. With samples, bump the out-pointer argument
 * slot by 4, set the start slot to 1, and tail-jump curve_track_sample with the track at
 * self + 4; the callee's ret 0xC pops the three argument slots. Without any (+0x08 is 0),
 * the third argument points at the value to copy instead, at its +4, and is the result. */
#define CURVE_TRACK_SAMPLE_CF0B0_VA 0x000CDF40u

typedef struct { uint8_t unknown_0x00[8]; uint32_t samples; } CurveCF0B0;          /* +0x08 */
typedef struct { uint32_t unknown_0x00; uint32_t value; } CurveValueCF0B0;         /* +0x04 */

/* false when the curve has no samples and the fallback was copied */
static bool curve_sample_next(uint32_t track, uint32_t *out_slot, uint32_t *start_slot)
{
    if (!GUEST(const CurveCF0B0, track)->samples) {
        GUEST(CurveValueCF0B0, *out_slot)->value = GUEST(const CurveValueCF0B0, *start_slot)->value;
        return false;
    }
    *out_slot += 4u;
    *start_slot = 1u;
    guest_tail_jump(CURVE_TRACK_SAMPLE_CF0B0_VA, track + 4u);
    return true;
}

void anim_glue_curve_sample_next(void)
{
    const uint32_t fallback = guest_arg(2);
    if (!curve_sample_next(g_ecx, GUEST(uint32_t, g_esp + 8u), GUEST(uint32_t, g_esp + 0xCu))) {
        g_eax = fallback;
        guest_return(12);
    }
}

int anim_writes_curve_sample_next(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(g_esp + 8u) + 4u, 4u);
}
