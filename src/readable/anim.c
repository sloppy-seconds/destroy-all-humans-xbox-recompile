/*
 * Keyframe tracks: a value over time, stored as keys at 1/60 s ticks. Found
 * under the zap gun's arc (its texture animation), but general.
 *
 * Both lookups take a starting index (the last result, so a track played
 * forwards finds its place at once) and return the index i of the first key
 * later than t whose predecessor is not: key i-1 holds at t.
 */
#include "readable.h"

typedef struct {
    uint32_t keys_va;            /* +0x00 */
    int32_t  count;              /* +0x04 */
} KeyTrack;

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

#define SECONDS_PER_TICK_VA 0x00232960u      /* 1/60 */
#define TWO_VA              0x00226194u
#define THREE_VA            0x00226190u

static float tick_time(int16_t tick) { return (float)tick * *GUEST(const float, SECONDS_PER_TICK_VA); }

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
static int32_t curve_track_sample(const KeyTrack *tr, float t, float *out, int32_t start)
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
