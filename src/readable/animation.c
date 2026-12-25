/*
 * Animator clip composition: the routines that turn a playing clip and a time
 * into the list of keys the frame samples.
 *
 * The animator owns four channels of 0x70 bytes (clip ptr +0x00, time float
 * +0x08, flags +0x14). Each frame the tick advances each channel's time and,
 * for every track entry of the clip, collects the keys whose times lie in the
 * range the time just crossed into a global scratch list; the sampler then
 * interpolates inside that list. This file starts at the leaf, the collector.
 *
 * The scratch list lives in the big sink object whose handle is stored at
 * 0x002745B4 (see timing.c): 256 entries of 0x2C bytes at the object base,
 * with the append counter just past them at +0x2C00 (256 * 0x2C = 0x2C00),
 * reset every frame.
 */
#include "readable.h"
#include "types/animation.h"
#include "types/camera.h"
#include "types/anim.h"   /* tick_time, SECONDS_PER_TICK_VA */

#include <stdbool.h>
#include <string.h>

_Static_assert(sizeof(ClipKey) == 0x0C, "ClipKey size");
_Static_assert(sizeof(ClipKeyList) == 0x08, "ClipKeyList size");
_Static_assert(CLIP_COLLECT_ENTRY_SIZE == 0x2C, "collected entry size");
_Static_assert(CLIP_COLLECT_CAPACITY == 256, "collected list capacity");

static float fbits(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static uint32_t bitsf(float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

/*
 * 0x000CED40 - collect the keys bracketing a time range.
 *
 * `kl` is a track's key list (found at track + 0x1C): `count` keys of 12 bytes,
 * each a tick (1/60 s), a pointer to `payload_count` expanded keys of 20 bytes,
 * and that count. The range is [t_from, t_to], the times the channel's clock
 * just moved through; keys with tick_time in the range are appended to the
 * scratch list as {the 20-byte key, its time in seconds}.
 *
 * Two special cases:
 *  - t_from > t_to means the clip looped between the two samples: the part
 *    from t_from to the end is collected first (the original recurses with
 *    t_to = t_duration, which triggers the next case), then the clock is set
 *    to 0 and the main path collects from the start to t_to.
 *  - t_to == t_duration means "to the last key": the upper index is count-1
 *    without a search.
 *
 * The lower index is the first key with time >= t_from; the upper is the last
 * key with time < t_to. A NaN time makes every comparison false, so nothing
 * is collected and -1 is returned. Returns the upper index (-1 if none).
 *
 * The indices are also written back over the caller's argument slots (kept):
 * the original uses the first three argument slots as its own scratch — the
 * running hi in the t_from slot, the running lo (then the inner byte offset)
 * in the t_to slot, the outer loop counter in the t_duration slot. What the
 * caller's argument area comes back holding is part of the observable result;
 * `res` reports the final slot values (NULL to ignore).
 *
 * `count_only` runs the identical walk without touching memory, for the
 * shadow harness's write declaration.
 */
typedef struct {
    int32_t  hi, lo;          /* final values of the t_from / t_to slots */
    int      collected;       /* the collection loop ran */
    uint32_t a1_final;        /* the t_to slot after the loop: last inner offset */
} ClipRangeResult;

static int32_t clip_key_range(const ClipKeyList *kl, float t_from, float t_to,
                              float t_duration, uint32_t scratch,
                              uint32_t counter_va, int count_only,
                              uint32_t *appended, ClipRangeResult *res)
{
    const ClipKey *keys = GUEST(const ClipKey, kl->keys_va);
    int32_t count = kl->count;
    uint32_t n_app = 0;
    int32_t hi = -1, lo = -1;

    if (t_from > t_to) {
        /* wrapped past the end: [t_from, last] first, then [first, t_to]. */
        ClipRangeResult r;
        clip_key_range(kl, t_from, t_duration, t_duration,
                       scratch, counter_va, count_only, &n_app, &r);
        t_from = 0.0f;
        while (0.0f > t_to)   /* the original recurses again; the game never does */
            clip_key_range(kl, 0.0f, t_duration, t_duration,
                           scratch, counter_va, count_only, &n_app, &r);
        /* fall through with t_from = 0 to collect [first, t_to] */
    }

    for (int32_t i = 0; i < count; i++)
        if (tick_time(keys[i].tick) >= t_from) { lo = i; break; }

    if (t_to == t_duration) {
        hi = count - 1;
    } else {
        for (int32_t i = count - 1; i >= 0; i--)
            if (t_to > tick_time(keys[i].tick)) { hi = i; break; }
    }

    if (res) { res->hi = hi; res->lo = lo; res->collected = 0; res->a1_final = 0; }

    if (hi < 0 || lo < 0 || lo > hi) {
        if (appended) *appended += n_app;
        return hi;
    }

    /* the outer loop counts down in the t_duration slot, to 0; each non-empty
     * descriptor runs its payloads from byte offset 0 in the t_to slot. */
    uint32_t a1_final = (uint32_t)lo;
    for (int32_t d = lo; d <= hi; d++) {
        const ClipKey *k = &keys[d];
        if (k->payload_count <= 0)
            continue;
        uint32_t j_slot = 0;
        for (int32_t j = 0; j < k->payload_count; j++) {
            if (!count_only) {
                uint32_t slot = GUEST_U32(counter_va);
                ClipCollectEntry *dst = GUEST(ClipCollectEntry,
                                               scratch + slot * CLIP_COLLECT_ENTRY_SIZE);
                memcpy(dst->payload, GUEST(const uint8_t, k->payload_va + j_slot), 20u);
                dst->tick_seconds = tick_time(k->tick);
                GUEST_U32(counter_va) = slot + 1u;
            }
            j_slot += 0x14u;
            n_app++;
        }
        a1_final = j_slot;
    }
    if (res) { res->collected = 1; res->a1_final = a1_final; }
    if (appended) *appended += n_app;
    return hi;
}

int32_t animation_clip_key_range(uint32_t kl_va, float t_from, float t_to,
                                 float t_duration, uint32_t scratch,
                                 uint32_t counter_va)
{
    return clip_key_range(GUEST(const ClipKeyList, kl_va), t_from, t_to,
                          t_duration, scratch, counter_va, 0, NULL, NULL);
}

void animation_glue_clip_key_range(void)
{
    ClipRangeResult r;
    int32_t hi = clip_key_range(
        GUEST(const ClipKeyList, g_ecx),
        fbits(guest_arg(0)), fbits(guest_arg(1)), fbits(guest_arg(2)),
        guest_arg(3), guest_arg(4), 0, NULL, &r);
    /* the original's scratch: the caller's own argument area */
    GUEST_U32(g_esp + 4u)  = (uint32_t)r.hi;
    GUEST_U32(g_esp + 8u)  = r.collected ? r.a1_final : (uint32_t)r.lo;
    if (r.collected)
        GUEST_U32(g_esp + 12u) = 0u;
    g_eax = (uint32_t)hi;
    guest_return(0x18);
}

/*
 * 0x000D5B00 - interpolate one quaternion towards another.
 *
 * out = A blended towards B by u (both unit quaternions, four floats).
 * dot is the x87 dot product (single precision throughout, as the title runs
 * the FPU); if dot is below the flip constant the shortest arc goes through
 * -B, so B and dot are negated (kept: the constant is a double in the image,
 * read from there). Then:
 *   1 - dot <= eps:  plain lerp, out = A*(1-u) + B*u.
 *   otherwise:       slerp, out = A*sin((1-u)*t)/sin(t) + B*sin(u*t)/sin(t)
 *                    with t = acos(dot), using the title's own acosf/sinf.
 * The x87 keeps single precision (PC=24) per operation; the trig comes from
 * the title (0x000D4520, 0x000D44D0) so the bits match.
 *
 * Like its neighbours in this subsystem it reuses the caller's argument slots
 * as scratch, and those stores are part of the observable result: the dot
 * (negated on the flip path) lands in the a0 slot, the angle replaces it on
 * the slerp path, and the B coefficient lands in the a1 slot.
 */
#define QUAT_FLIP_CONST_VA 0x00233658u   /* double */
#define QUAT_LERP_EPS_VA   0x002294C8u   /* float  */
#define ACOSF_VA           0x000D4520u
#define SINF_VA            0x000D44D0u

static double guest_f_st0(uint32_t va, float arg)
{
    uint32_t bits;
    memcpy(&bits, &arg, 4);
    guest_call(va, 0, 0, 1, &bits);
    return guest_pop_st0();   /* raw ST0: extended precision, rounded only on store */
}

static void quat_interp(const float *A, const float *B, float u,
                        float *O, uint32_t slot_a0, uint32_t slot_a1)
{
    float bneg[4];
    double dot;
    float dotf, t, inv, ca, cb;
    double s;
    int i, flip;

    /* The lifted order: p0 + p2 + p1 + p3, each x87 op rounded per the
     * control word (RECOMP_FP_PC). Addition order is observable. */
    dot = x87_round((double)A[0] * B[0]);
    dot = x87_round(dot + x87_round((double)A[2] * B[2]));
    dot = x87_round(dot + x87_round((double)A[1] * B[1]));
    dot = x87_round(dot + x87_round((double)A[3] * B[3]));
    dotf = (float)dot;

    flip = *GUEST(const double, QUAT_FLIP_CONST_VA) > (double)dotf;  /* NaN: no flip, as the fcomi/jbe */
    if (flip) {
        for (i = 0; i < 4; i++) bneg[i] = -B[i];
        dotf = -dotf;
        B = bneg;
    }
    if (slot_a0) *GUEST(float, slot_a0) = dotf;           /* D5B29 / D5B61 */

    if (!(1.0f - dotf > *GUEST(const float, QUAT_LERP_EPS_VA))) {
        ca = 1.0f - u, cb = u;                    /* the lerp path */
    } else {
        t = (float)guest_f_st0(ACOSF_VA, dotf);      /* fstp: stored as float */
        if (slot_a0) *GUEST(float, slot_a0) = t;          /* D5BE0 */
        s = guest_f_st0(SINF_VA, t);                  /* raw ST0 */
        inv = (float)x87_round(1.0 / s);
        ca = (float)x87_round(guest_f_st0(SINF_VA,
                 (float)x87_round(x87_round(1.0 - (double)u) * t)) * (double)inv);
        cb = (float)x87_round(guest_f_st0(SINF_VA,
                 (float)x87_round((double)u * t)) * (double)inv);
        if (slot_a1) *GUEST(float, slot_a1) = cb;         /* D5C44 */
    }

    {
        for (i = 0; i < 4; i++)
            O[i] = A[i] * ca + B[i] * cb;
    }
}

void animation_glue_quat_interp(void)
{
    /* ecx first: quat_interp calls acosf/sinf through guest_call, which sets ecx */
    const uint32_t out = g_ecx;
    float A[4], B[4], O[4];
    memcpy(A, GUEST(const float, g_edx), 16);
    memcpy(B, GUEST(const float, guest_arg(0)), 16);
    quat_interp(A, B, fbits(guest_arg(1)), O, g_esp + 4u, g_esp + 8u);
    memcpy(GUEST(float, out), O, 16);
    guest_return(8);
}

int animation_writes_quat_interp(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 16u);
    n = add_write_range(out, max, n, g_esp + 4u, 4u);
    return add_write_range(out, max, n, g_esp + 8u, 4u);
}

/* vecmath.c: the 48-bit quaternion unpacker (0x000CCFF0). */
int32_t unpack_quat48(const uint8_t *packed, float out[4]);

/*
 * 0x000CDDA0 - sample a quaternion track at a time.
 *
 * ecx = track {+0x00 keys, +0x04 count}, a0 = t, a1 = out (4 floats),
 * a2 = start hint. Keys are 8 bytes: int16 tick at +0, a 48-bit quaternion
 * at +2. Scan from the hint for the first pair with time[i-1] <= t < time[i]
 * (the lifted loop unrolls four pairs per iteration; the pair order, and so
 * the result, is the same). Then:
 *   i == count:  out = the last key, unpacked (t at or past the end).
 *   else:        out = quat_interp(key[i-1], key[i], (t-t0)/(t1-t0)).
 * Returns i. The scan reads key[start-1] even when start is 0 - the game
 * does, so the bytes before the array are read on both sides.
 */
static int32_t quat_track_sample(const KeyTrack *track, float t, float out[4], int32_t start)
{
    uint32_t keys_va = track->keys_va;
    uint32_t count = (uint32_t)track->count;
    const uint8_t *K = GUEST(const uint8_t, keys_va);
    int32_t i = start;

    for (; i < (int32_t)count; i++) {
        float ta = tick_time(*(const int16_t *)(K + (int32_t)(i - 1) * 8));
        float tb = tick_time(*(const int16_t *)(K + i * 8));
        if (!(t < ta) && tb > t) break;
    }

    if ((uint32_t)i == count) {
        unpack_quat48(K + (int32_t)(count - 1) * 8, out);
        return i;
    }

    {
        float q0[4], q1[4];
        float t0 = tick_time(*(const int16_t *)(K + (int32_t)(i - 1) * 8));
        float t1 = tick_time(*(const int16_t *)(K + i * 8));
        float u;
        unpack_quat48(K + (int32_t)(i - 1) * 8, q0);
        unpack_quat48(K + i * 8, q1);
        u = (t - t0) / (t1 - t0);                     /* SSE subss/divss */
        quat_interp(q0, q1, u, out, 0, 0);
    }
    return i;
}

void animation_glue_quat_track_sample(void)
{
    float out[4];
    g_eax = (uint32_t)quat_track_sample(GUEST(const KeyTrack, g_ecx),
                                        fbits(guest_arg(0)), out, (int32_t)guest_arg(2));
    memcpy(GUEST(float, guest_arg(1)), out, 16);
    guest_return(0xC);
}

int animation_writes_quat_track_sample(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = guest_arg(1);
    out[0].len = 16u;
    return 1;
}

/* The declared writes: the append counter, and exactly the entries appended. */
int animation_writes_clip_key_range(GuestRange *out, int max)
{
    uint32_t scratch = guest_arg(3);
    uint32_t counter_va = guest_arg(4);
    uint32_t old = GUEST_U32(counter_va);
    uint32_t appended = 0;
    clip_key_range(GUEST(const ClipKeyList, g_ecx),
                   fbits(guest_arg(0)), fbits(guest_arg(1)), fbits(guest_arg(2)),
                   scratch, counter_va, 1, &appended, NULL);
    int n = add_write_range(out, max, 0, counter_va, 4);
    if (appended)
        n = add_write_range(out, max, n,
                            scratch + old * CLIP_COLLECT_ENTRY_SIZE,
                            appended * CLIP_COLLECT_ENTRY_SIZE);
    return n;
}

/*
 * 0x000CF050 - sample the curve track stored inside a collected key block.
 *
 * `block` holds a KeyTrack at +0x04 (count at +0x08); when it has keys, the
 * curve is sampled at t and the value lands at out + 0x04, with the search
 * starting at the second key. A thin wrapper: it exists so the sampler takes
 * one block pointer instead of picking the track out.
 */
void animation_glue_block_curve_sample(void)
{
    if (GUEST_U32(g_ecx + 8u) != 0u) {
        uint32_t t = guest_arg(1), out = guest_arg(3);
        uint32_t args[3] = { t, out + 4u, 1u };
        guest_thiscall(0x000CDF40u, g_ecx + 4u, 3, args);
    }
    guest_return(0x10);
}

int animation_writes_block_curve_sample(GuestRange *out, int max)
{
    if (GUEST_U32(g_ecx + 8u) == 0u)
        return 0;
    return add_write_range(out, max, 0, guest_arg(3) + 4u, 4u);
}

/*
 * 0x000CBAB0 - re-arm every entry of a sampler output block.
 *
 * The block (found at skin record + 0x4C) holds three entry arrays: `count_a`
 * 8-byte entries at +0x08 (three u16 marks set, the fourth cleared),
 * `count_b` 0x12-byte entries at +0x14 (all nine u16 marks set) and
 * `count_c` u16 marks at +0x20 (set). The per-frame resample runs this first
 * so the sampler can tell, per entry, what it touched this frame.
 */
void animation_glue_sampler_block_rearm(void)
{
    uint32_t *blk = GUEST(uint32_t, g_ecx);
    int32_t i;
    for (i = 0; i < (int32_t)blk[0]; i++) {
        uint16_t *e = GUEST(uint16_t, blk[2] + (uint32_t)i * 8u);
        e[0] = 1; e[1] = 1; e[2] = 1; e[3] = 0;
    }
    for (i = 0; i < (int32_t)blk[3]; i++) {
        uint16_t *e = GUEST(uint16_t, blk[5] + (uint32_t)i * 0x12u);
        for (int k = 0; k < 9; k++) e[k] = 1;
    }
    for (i = 0; i < (int32_t)blk[6]; i++)
        *GUEST(uint16_t, blk[8] + (uint32_t)i * 2u) = 1;
    guest_return(0);
}

int animation_writes_sampler_block_rearm(GuestRange *out, int max)
{
    uint32_t *blk = GUEST(uint32_t, g_ecx);
    int n = 0;
    if ((int32_t)blk[0] > 0)
        n = add_write_range(out, max, n, blk[2], (uint32_t)blk[0] * 8u);
    if ((int32_t)blk[3] > 0)
        n = add_write_range(out, max, n, blk[5], (uint32_t)blk[3] * 0x12u);
    if ((int32_t)blk[6] > 0)
        n = add_write_range(out, max, n, blk[8], (uint32_t)blk[6] * 2u);
    return n;
}


/* vecmath.c / anim.c samplers, called directly (both verified). */
typedef struct { float x, y, z; } AnimVec3;
int32_t vec3_track_sample(const KeyTrack *tr, float *t_slot, AnimVec3 *out, int32_t start);
int32_t curve_track_sample(const KeyTrack *tr, float t, float *out, int32_t start);

/*
 * 0x000CF390 - sample one track entry of a clip at a time, from its first key.
 *
 * Each kind of track the entry has keys for (one is enough) is sampled at
 * `t_bits` into the record at `out`: position, rotation, and the curve value.
 * The curve value also stays in the caller's slot at `curve_slot_va`: the
 * original has the sampler write it there and copies it into the record.
 * Then, when a scratch list is given and the entry has collectable keys, the
 * keys between `t_from_bits` and `t_bits` are appended to it. The times are
 * passed as their stored bits.
 */
static void track_entry_sample(uint32_t block, uint32_t t_from_bits, uint32_t t_bits,
                               uint32_t duration_bits, uint32_t out, uint32_t scratch,
                               uint32_t counter_va, uint32_t curve_slot_va)
{
    const TrackEntry *entry = GUEST(const TrackEntry, block);
    TrackEntryOutput *result = GUEST(TrackEntryOutput, out);
    const float t = fbits(t_bits);

    if (entry->vec3.count) {
        AnimVec3 position;
        float time = t;                  /* the sampler leaves its fraction here */
        vec3_track_sample(&entry->vec3, &time, &position, 1);
        result->vec3[0] = position.x;
        result->vec3[1] = position.y;
        result->vec3[2] = position.z;
    }
    if (entry->quat.count) {
        float rotation[4];
        quat_track_sample(&entry->quat, t, rotation, 1);
        memcpy(result->quat, rotation, sizeof result->quat);
    }
    if (entry->curve.count) {
        float value;
        curve_track_sample(&entry->curve, t, &value, 1);
        *GUEST(float, curve_slot_va) = value;
        result->curve = value;
    }
    if (scratch && entry->collect.count)
        clip_key_range(&entry->collect, fbits(t_from_bits), t, fbits(duration_bits),
                       scratch, counter_va, 0, NULL, NULL);
}

/* ecx = the track entry, (t_from, t, duration, out, scratch, counter); pops
 * 0x18. The curve sampler's output is the `out` argument's own slot. */
void animation_glue_track_entry(void)
{
    track_entry_sample(g_ecx, guest_arg(0), guest_arg(1), guest_arg(2),
                       guest_arg(3), guest_arg(4), guest_arg(5), g_esp + 0x10u);
    guest_return(0x18);
}

int animation_writes_track_entry(GuestRange *out, int max)
{
    uint32_t block = g_ecx, a1 = guest_arg(1), a3 = guest_arg(3), a4 = guest_arg(4);
    int n = add_write_range(out, max, 0, a3, 0x50u);            /* the record */
    if (*GUEST(const uint32_t, block + 0x18))
        n = add_write_range(out, max, n, g_esp + 0x10u, 4u);    /* the a3 slot */
    if (a4 && *GUEST(const uint32_t, block + 0x20)) {
        uint32_t old = GUEST_U32(guest_arg(5)), appended = 0;
        clip_key_range(GUEST(const ClipKeyList, block + 0x1C),
                       fbits(a1), fbits(a1), fbits(guest_arg(2)),
                       a4, guest_arg(5), 1, &appended, NULL);
        n = add_write_range(out, max, n, guest_arg(5), 4u);
        if (appended)
            n = add_write_range(out, max, n,
                                a4 + old * CLIP_COLLECT_ENTRY_SIZE,
                                appended * CLIP_COLLECT_ENTRY_SIZE);
    }
    return n;
}

/* ---- 0x000CB330: sample one animator channel's clip ----
 *
 * For each of the channel clip's 0x24-byte track descriptors: look the
 * descriptor's bone key up in the skin record (E17E0, stride 0xF0 records);
 * if the bone exists, collect the keys between the previous and current
 * sample times into the frame scratch list (CED40), then initialize every
 * appended scratch entry with the bone's sampler entry and the frame's
 * context, and hand it to the animator's entry callback (+0x1C8, never
 * installed by the shipped code, so in practice never called).
 *
 * ecx = animator, (channel index, t_now, t_prev, flag); ret 0x10.
 * The caller only invokes it while t_now < duration, so t_prev > t_now reads
 * as a wrapped range in CED40 (the clip looped between samples). */

typedef struct {
    uint8_t  unknown_0x00[0x48];
    uint16_t count;              /* +0x48 */
    uint16_t unknown_0x4A;
    uint32_t records;            /* +0x4C  RecordF0[count] */
} RecordF0Table;

int32_t find_record_f0(const RecordF0Table *t, uint32_t key);   /* small.c, verified */

static void clip_sample(uint32_t animator, uint32_t idx, uint32_t a1,
                        uint32_t a2, uint32_t a3)
{
    uint32_t chan = animator + idx * 0x70u;
    uint32_t clip = GUEST_U32(chan);
    uint32_t skin = GUEST_U32(animator + 0x1C0u);
    int32_t count = (int32_t)GUEST_U32(clip + 8u);
    float t_now = fbits(a1), t_prev = fbits(a2);
    float dur = *GUEST(const float, clip + 0x30u);
    uint32_t sink = GUEST_U32(0x002745B4u);
    uint32_t bones = GUEST_U32(skin + 0x4Cu);

    for (int32_t i = 0; i < count; i++) {
        uint32_t desc = GUEST_U32(clip + 4u) + (uint32_t)i * 0x24u;
        int32_t bone = find_record_f0(GUEST(const RecordF0Table, skin),
                                      GUEST_U32(desc));
        if (bone < 0)
            continue;
        uint32_t entry = bones + (uint32_t)bone * 0xF0u;
        if (entry == 0)
            continue;
        uint32_t old = GUEST_U32(sink + 0x2C00u);
        clip_key_range(GUEST(const ClipKeyList, desc + 0x1Cu),
                       t_now, t_prev, dur, sink, sink + 0x2C00u, 0, NULL, NULL);
        uint32_t now = GUEST_U32(sink + 0x2C00u);
        for (uint32_t e = sink + old * CLIP_COLLECT_ENTRY_SIZE;
             old < now; old++, e += CLIP_COLLECT_ENTRY_SIZE) {
            *GUEST(float, e + 0x14u) = t_now;
            *GUEST(uint32_t, e + 0x18u) = skin;
            *GUEST(uint32_t, e + 0x1Cu) = entry;   /* the lifted [esp+0x24] local */
            *GUEST(uint32_t, e + 0x20u) = GUEST_U32(animator + 0x1C4u);
            *GUEST(uint16_t, e + 0x24u) = (uint16_t)idx;
            *GUEST(uint16_t, e + 0x26u) = (uint16_t)a3;
            *GUEST(uint32_t, e + 0x28u) = GUEST_U32(chan + 4u);
            uint32_t cb = GUEST_U32(animator + 0x1C8u);
            if (cb)
                guest_call(cb, e, GUEST_U32(animator + 0x1CCu), 0, NULL);
        }
    }
}

void animation_glue_clip_sample(void)
{
    clip_sample(g_ecx, guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3));
    guest_return(0x10);
}

int animation_writes_clip_sample(GuestRange *out, int max)
{
    uint32_t animator = g_ecx;
    uint32_t clip = GUEST_U32(animator + guest_arg(0) * 0x70u);
    uint32_t skin = GUEST_U32(animator + 0x1C0u);
    int32_t count = (int32_t)GUEST_U32(clip + 8u);
    float t_now = fbits(guest_arg(1)), t_prev = fbits(guest_arg(2));
    float dur = *GUEST(const float, clip + 0x30u);
    uint32_t sink = GUEST_U32(0x002745B4u);
    uint32_t bones = GUEST_U32(skin + 0x4Cu);
    uint32_t old0 = GUEST_U32(sink + 0x2C00u), appended = 0;
    int n = 0;

    for (int32_t i = 0; i < count; i++) {
        uint32_t desc = GUEST_U32(clip + 4u) + (uint32_t)i * 0x24u;
        int32_t bone = find_record_f0(GUEST(const RecordF0Table, skin),
                                      GUEST_U32(desc));
        if (bone < 0 || bones + (uint32_t)bone * 0xF0u == 0)
            continue;
        uint32_t app = 0;
        clip_key_range(GUEST(const ClipKeyList, desc + 0x1Cu),
                       t_now, t_prev, dur, sink, sink + 0x2C00u, 1, &app, NULL);
        appended += app;
    }
    if (appended) {
        n = add_write_range(out, max, n, sink + 0x2C00u, 4u);
        n = add_write_range(out, max, n,
                            sink + old0 * CLIP_COLLECT_ENTRY_SIZE,
                            appended * CLIP_COLLECT_ENTRY_SIZE);
    }
    return n;
}

/*
 * 0x000CB630 - pose a skin with a clip at one time.
 *
 * Every track of the clip whose bone the skin has is sampled straight into the bone's
 * record (track_entry_sample, 0x000CF390). The sampler also collects the keys passed since
 * `t_from`; here they go to a list of 64 entries on the stack, emptied for each track,
 * which nobody reads. The times are passed on as their stored bits.
 */
#define FIND_BONE_VA        0x000E17E0u
#define TRACK_ENTRY_VA      0x000CF390u
#define POSE_LIST_CAPACITY  64

typedef struct { TrackEntryOutput output; uint8_t unknown_0x50[0xA0]; } PosedBone;
_Static_assert(sizeof(PosedBone) == 0xF0, "PosedBone size");
typedef struct {                         /* the original's locals */
    uint32_t         collected;
    ClipCollectEntry entries[POSE_LIST_CAPACITY];
} PoseLocals;
_Static_assert(offsetof(PoseLocals, entries) == 4, "PoseLocals layout");

static void pose_locals_clear(PoseLocals *locals)
{
    for (int i = 0; i < POSE_LIST_CAPACITY; i++) {
        ClipCollectEntry *entry = &locals->entries[i];
        memset(entry->payload, 0, sizeof entry->payload);
        memset(entry->payload, 0xFF, sizeof(uint32_t));       /* the key's id: none */
        entry->channel = 0;
        entry->reason = 0;
    }
}

static void clip_pose_skin(const AnimClip *clip, uint32_t skin_va, uint32_t t_from, uint32_t t,
                           uint32_t duration, uint32_t locals_va)
{
    PoseLocals *locals = GUEST(PoseLocals, locals_va);
    const RecordF0Table *skin = GUEST(const RecordF0Table, skin_va);
    const int32_t count = clip->track_count;

    pose_locals_clear(locals);
    for (int32_t i = 0; i < count; i++) {
        const uint32_t track_va = clip->tracks + (uint32_t)i * (uint32_t)sizeof(TrackEntry);
        const uint32_t key = GUEST(const TrackEntry, track_va)->bone_key;
        const int32_t bone = (int32_t)guest_thiscall(FIND_BONE_VA, skin_va, 1, &key);
        if (bone < 0 || bone >= skin->count)
            continue;
        const uint32_t bone_va = skin->records + (uint32_t)bone * (uint32_t)sizeof(PosedBone);
        if (!bone_va)
            continue;
        locals->collected = 0;
        const uint32_t args[6] = { t_from, t, duration, bone_va,
                                   locals_va + (uint32_t)offsetof(PoseLocals, entries),
                                   locals_va + (uint32_t)offsetof(PoseLocals, collected) };
        guest_thiscall(TRACK_ENTRY_VA, track_va, 6, args);
    }
}

/* ecx = the clip, edx = the skin, (t_from, t, duration); ret 0xC; eax is residue the caller
 * ignores. The list ends at the entry esp, its count is just below it, and the original's
 * frame is 0xB1C bytes. */
void animation_glue_clip_pose_skin(void)
{
    const uint32_t entry = g_esp, t_from = guest_arg(0), t = guest_arg(1), duration = guest_arg(2);
    g_esp = entry - 0xB1Cu;
    clip_pose_skin(GUEST(const AnimClip, g_ecx), g_edx, t_from, t, duration,
                   entry - (uint32_t)sizeof(PoseLocals));
    g_esp = entry;
    guest_return(12);
}

/* The sampled record of each bone a track names. The clip's track count is declared too,
 * though it is only read, so that a clip that matches no bone still declares something. The
 * collected keys are the routine's own locals (more than 64 for one track would run over
 * its return address, so that cannot occur in a call that returns). */
int animation_writes_clip_pose_skin(GuestRange *out, int max)
{
    const AnimClip *clip = GUEST(const AnimClip, g_ecx);
    const RecordF0Table *skin = GUEST(const RecordF0Table, g_edx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(AnimClip, track_count), sizeof(int32_t));
    for (int32_t i = 0; i < clip->track_count && n >= 0; i++) {
        int32_t bone = find_record_f0(skin, GUEST(const TrackEntry, clip->tracks)[i].bone_key);
        if (bone >= 0)
            n = add_write_range(out, max, n, skin->records + (uint32_t)bone * (uint32_t)sizeof(PosedBone),
                                sizeof(TrackEntryOutput));
    }
    return n;
}

/*
 * 0x000CC970 - resample one animator channel for one frame.
 *
 * thiscall ecx = animator, (float dt, uint32 idx); ret 0x8. The per-frame
 * driver for channel `idx`:
 *
 *   t_old = chan.t; chan.flags &= ~1
 *   chan.t = chan.rate * dt + t_old                       (chan = animator + idx*0x70)
 *
 * If flags bit 3 (0x8) is set the channel is in "clamped sample" mode (set at
 * clip start): sample every track once at min(t, chan+0x48) — CF390 writes the
 * record, CED40 collects the crossed keys into the frame scratch list, each
 * appended entry is initialized and handed to the entry callback — then clear
 * bit 3 and fold the time back by (chan+0x48) - chan+0xC. If t never passed
 * the clamp the routine samples and returns without touching time again.
 *
 * Otherwise (and after the clamped sample) the clip end is handled:
 *   t <= dur or flags bit 1:  still playing (or held) - just resample.
 *   clip flag +0x2C bit 1:    wrap: t -= dur until t <= dur, set flags 0x100,
 *                             append a 0x82A742DC scratch entry, re-arm the
 *                             sampler block at chan+0x4C.
 *   else:                     one-shot finish: t = dur, append a 0x6273E4D4
 *                             entry, and release the channel (clip ptr and
 *                             +4 cleared, flags = (flags & ~0x88) | 1, and
 *                             bits 1/3/4 cleared in all four channel flag
 *                             words of the animator).
 * Every path ends with CBB30(animator, chan, idx, t_slot, chan.t, a1-slot) -
 * the sampler that actually composes bone transforms - and a CBAB0 re-arm if
 * chan+0x15 bit 0 was set.
 *
 * The lifted body uses the caller's dt slot (esp+4) and idx slot (esp+8) as
 * scratch (t_eff / dur2 land there and stay there); reproduced, because the
 * caller's own reads of those slots after the call see them.
 */
static void channel_resample(uint32_t animator, uint32_t dt_bits, uint32_t idx)
{
    uint32_t chan = animator + idx * 0x70u;
    uint32_t skin = GUEST_U32(animator + 0x1C0u);
    uint32_t sink = GUEST_U32(0x002745B4u);
    uint32_t cb = GUEST_U32(animator + 0x1C8u);
    uint32_t cbx = GUEST_U32(animator + 0x1CCu);
    uint32_t a1s = g_esp + 4u, a2s = g_esp + 8u;
    uint32_t bones = GUEST_U32(skin + 0x4Cu);
    float t_old = *GUEST(const float, chan + 8u);
    float t_slot = t_old, t_eff;
    uint16_t flags;

    *GUEST(uint8_t, chan + 0x14u) &= (uint8_t)0xFEu;
    t_eff = *GUEST(const float, chan + 0x10u) * fbits(dt_bits) + t_old;
    *GUEST(float, chan + 8u) = t_eff;
    flags = *GUEST(const uint16_t, chan + 0x14u);
    if (flags & 8u) {
        uint32_t clip = GUEST_U32(chan);
        float clamp = *GUEST(const float, chan + 0x48u);
        int32_t count = (int32_t)GUEST_U32(clip + 8u);
        uint32_t tdesc = GUEST_U32(chan + 0x1Cu);
        uint32_t cdesc = GUEST_U32(clip + 4u);

        *GUEST(float, a1s) = t_eff;
        if (t_eff > clamp) {
            flags &= (uint16_t)~8u;
            *GUEST(uint16_t, chan + 0x14u) = flags;
            *GUEST(float, a1s) = clamp;
        }
        t_eff = *GUEST(const float, a1s);

        for (int32_t i = 0; i < count; i++) {
            uint32_t desc = GUEST_U32(tdesc + (uint32_t)i * 0x24u);
            int32_t bone = find_record_f0(GUEST(const RecordF0Table, skin), desc);
            if (bone < 0 || bone >= (int32_t)*GUEST(const uint16_t, skin + 0x48u))
                continue;
            uint32_t rec = bones + (uint32_t)bone * 0xF0u;
            if (rec == 0)
                continue;
            /* The lifted reads t_to from the caller's dt slot (it parked
             * t_eff/clamp there at CC9B9/CC9C5) and the counter from the
             * slot at [esp+0x20]; the shadow caught both. */
            /* block = the descriptor entry ADDRESS (tdesc + i*0x24), not the
             * value stored in it; the shadow caught this. */
            track_entry_sample(tdesc + (uint32_t)i * 0x24u, bitsf(t_old),
                               GUEST_U32(g_esp), GUEST_U32(chan + 0x48u),
                               rec, 0u, GUEST_U32(g_esp - 4u), g_esp - 0x30u);
            uint32_t old = GUEST_U32(sink + 0x2C00u);
            clip_key_range(GUEST(const ClipKeyList, cdesc + (uint32_t)i * 0x24u + 0x1Cu),
                           t_old, t_eff, *GUEST(const float, clip + 0x30u),
                           sink, sink + 0x2C00u, 0, NULL, NULL);
            uint32_t now = GUEST_U32(sink + 0x2C00u);
            for (uint32_t e = sink + old * CLIP_COLLECT_ENTRY_SIZE;
                 old < now; old++, e += CLIP_COLLECT_ENTRY_SIZE) {
                *GUEST(uint32_t, e + 0x28u) = GUEST_U32(chan + 4u);
                *GUEST(uint32_t, e + 0x18u) = skin;
                *GUEST(uint32_t, e + 0x1Cu) = rec;
                *GUEST(uint32_t, e + 0x20u) = GUEST_U32(animator + 0x1C4u);
                *GUEST(uint16_t, e + 0x24u) = (uint16_t)idx;
                *GUEST(float, e + 0x14u) = t_old;
                *GUEST(uint16_t, e + 0x26u) = 0u;
                if (cb)
                    guest_call(cb, e, cbx, 0, NULL);
            }
        }

        int32_t n2 = (int32_t)GUEST_U32(GUEST_U32(chan) + 0x18u);
        uint32_t b2 = GUEST_U32(chan + 0x2Cu);
        for (int32_t j = 0; j < n2; j++, b2 += 0xCu) {
            uint32_t key = GUEST_U32(b2);
            uint32_t k = guest_call(0x000E1810u, skin, 0, 1, &key);
            if ((int32_t)k < 0 || (int32_t)k >= (int32_t)*GUEST(const int16_t, skin + 0x60u))
                continue;
            uint32_t ptr = GUEST_U32(skin + 0x64u) + k * 8u;
            if (ptr == 0)
                continue;
            uint32_t args[4] = { bitsf(t_old), bitsf(t_eff),
                                 GUEST_U32(chan + 0x48u), ptr };
            guest_call(0x000CF050u, b2, 0, 4, args);
        }

        flags = *GUEST(const uint16_t, chan + 0x14u);
        if (flags & 8u)
            return;                       /* clamped at the end time: done */
        t_slot = *GUEST(const float, chan + 0xCu);
        *GUEST(float, chan + 8u) = *GUEST(const float, chan + 8u)
                                 - clamp + t_slot;
    }

    flags = *GUEST(const uint16_t, chan + 0x14u);
    if (flags & 8u)
        return;                           /* unreachable in practice */

    {
        uint32_t clip = GUEST_U32(chan);
        float dur = *GUEST(const float, clip + 0x30u);
        float zero = *GUEST(const float, 0x00225C20u);
        float t = *GUEST(const float, chan + 8u);

        *GUEST(float, a1s) = dur;         /* the lifted parks dur in the dt slot */
        if (dur == zero || dur != dur)
            return;

        if (!(t > dur) || (flags & 2u)) {
            /* still playing or held at the end: just resample */
        } else if (*GUEST(const uint8_t, clip + 0x2Cu) & 2u) {
            do { t -= dur; } while (t > dur);
            *GUEST(uint16_t, chan + 0x14u) = (uint16_t)(flags | 0x100u);
            *GUEST(float, chan + 8u) = t;
            uint32_t n = GUEST_U32(sink + 0x2C00u);
            uint32_t e = sink + n * CLIP_COLLECT_ENTRY_SIZE;
            *GUEST(uint32_t, sink + 0x2C00u) = n + 1u;
            *GUEST(uint32_t, e + 0x28u) = GUEST_U32(chan + 4u);
            *GUEST(uint32_t, e) = 0x82A742DCu;
            *GUEST(uint32_t, e + 0x18u) = skin;
            *GUEST(uint32_t, e + 0x1Cu) = GUEST_U32(animator + 0x1C4u);
            *GUEST(uint32_t, e + 0x20u) = 0u;
            *GUEST(uint16_t, e + 0x24u) = (uint16_t)idx;
            *GUEST(uint32_t, e + 0x14u) = GUEST_U32(chan + 8u);
            *GUEST(uint16_t, e + 0x26u) = 0u;
            if (cb)
                guest_call(cb, e, cbx, 0, NULL);
            guest_call(0x000CBAB0u, chan + 0x4Cu, 0, 0, NULL);
        } else {
            /* one-shot finish */
            uint32_t a1v = GUEST_U32(a1s);
            uint32_t args[5] = { chan, idx, bitsf(t_slot), a1v, a1v };
            *GUEST(float, chan + 8u) = dur;
            guest_call(0x000CBB30u, animator, 0, 5, args);
            uint32_t n = GUEST_U32(sink + 0x2C00u);
            uint32_t e = sink + n * CLIP_COLLECT_ENTRY_SIZE;
            *GUEST(uint32_t, sink + 0x2C00u) = n + 1u;
            *GUEST(uint32_t, e + 0x28u) = GUEST_U32(chan + 4u);
            *GUEST(uint32_t, e) = 0x6273E4D4u;
            *GUEST(uint32_t, e + 0x18u) = skin;
            *GUEST(uint32_t, e + 0x1Cu) = GUEST_U32(animator + 0x1C4u);
            *GUEST(uint32_t, e + 0x20u) = 0u;
            *GUEST(uint16_t, e + 0x24u) = (uint16_t)idx;
            *GUEST(uint32_t, e + 0x14u) = GUEST_U32(chan + 8u);
            *GUEST(uint16_t, e + 0x26u) = 0u;
            if (cb)
                guest_call(cb, e, cbx, 0, NULL);
            flags = *GUEST(const uint16_t, chan + 0x14u);
            if (!(flags & 0x81u)) {
                uint32_t clip2 = GUEST_U32(chan);
                if (clip2) {
                    float dur2 = *GUEST(const float, clip2 + 0x30u);
                    *GUEST(float, a2s) = dur2;
                    if (*GUEST(const float, chan + 8u) < dur2) {
                        uint32_t cargs[4] = { idx, GUEST_U32(chan + 8u),
                                              bitsf(dur2), 2u };
                        guest_call(0x000CB330u, animator, 0, 4, cargs);
                    }
                }
            }
            *GUEST(uint16_t, chan + 0x14u) =
                (uint16_t)((*GUEST(const uint16_t, chan + 0x14u) & 0xFF77u) | 1u);
            *GUEST(uint16_t, animator + 0x14u)  &= 0xFFE9u;
            *GUEST(uint16_t, animator + 0x84u)  &= 0xFFE9u;
            *GUEST(uint16_t, animator + 0xF4u)  &= 0xFFE9u;
            *GUEST(uint16_t, animator + 0x164u) &= 0xFFE9u;
            *GUEST(uint32_t, chan) = 0u;
            *GUEST(uint32_t, chan + 4u) = 0u;
            return;
        }

        {
            uint32_t args[5] = { chan, idx, bitsf(t_slot),
                                 GUEST_U32(chan + 8u), GUEST_U32(a1s) };
            uint32_t c0 = GUEST_U32(sink + 0x2C00u);
            guest_call(0x000CBB30u, animator, 0, 5, args);
            (void)c0;
        }
    }

    if (*GUEST(const uint8_t, chan + 0x15u) & 1u)
        guest_call(0x000CBAB0u, chan + 0x4Cu, 0, 0, NULL);
    *GUEST(uint8_t, chan + 0x15u) &= (uint8_t)0xFEu;
}

void animation_glue_channel_resample(void)
{
    uint32_t mark = g_esp - 4u, saved = GUEST_U32(mark);
    channel_resample(g_ecx, guest_arg(0), guest_arg(1));
    GUEST_U32(mark) = saved;
    guest_return(8);
}

#define chan_of(animator, idx) ((animator) + (idx) * 0x70u)

/* Declare the writes channel_resample will make for one channel. Shared
 * with the animator_tick predictor, which unions it over the four channels;
 * `espbase` is the entry esp whose +4/+8 slots are the dt/idx argument
 * pushes (for CC970's own shadow that is g_esp; for CCD90 it is its frame
 * push area). */
static int writes_chan_resample(GuestRange *out, int max, int n,
                                uint32_t animator, uint32_t dt_bits,
                                uint32_t idx, uint32_t espbase)
{
    uint32_t skin = GUEST_U32(animator + 0x1C0u);
    uint32_t sink = GUEST_U32(0x002745B4u);
    uint32_t bones = GUEST_U32(skin + 0x4Cu);
    uint16_t flags = *GUEST(const uint16_t, chan_of(animator, idx) + 0x14u);
    float t_old = *GUEST(const float, chan_of(animator, idx) + 8u);
    float t = *GUEST(const float, chan_of(animator, idx) + 0x10u) * fbits(dt_bits) + t_old;
    uint32_t old0 = GUEST_U32(sink + 0x2C00u), appended = 0;

    n = add_write_range(out, max, n, chan_of(animator, idx), 0x18u);
    if (espbase) {    /* 0 = called from animator_tick: the callee's argument
                       * slots are guest_call's stack, not ours to declare */
        n = add_write_range(out, max, n, espbase + 4u, 4u);
        n = add_write_range(out, max, n, espbase + 8u, 4u);
    }
    n = add_write_range(out, max, n, sink + 0x2C00u, 4u);

    if (flags & 8u) {
        uint32_t clip = GUEST_U32(chan_of(animator, idx));
        float clamp = *GUEST(const float, chan_of(animator, idx) + 0x48u);
        float t_eff = (t > clamp) ? clamp : t;
        int32_t count = (int32_t)GUEST_U32(clip + 8u);
        uint32_t tdesc = GUEST_U32(chan_of(animator, idx) + 0x1Cu), cdesc = GUEST_U32(clip + 4u);
        if (t > clamp)
            flags &= (uint16_t)~8u;
        for (int32_t i = 0; i < count; i++) {
            uint32_t desc = GUEST_U32(tdesc + (uint32_t)i * 0x24u);
            int32_t bone = find_record_f0(GUEST(const RecordF0Table, skin), desc);
            if (bone < 0 || bone >= (int32_t)*GUEST(const uint16_t, skin + 0x48u))
                continue;
            uint32_t rec = bones + (uint32_t)bone * 0xF0u;
            if (rec == 0)
                continue;
            n = add_write_range(out, max, n, rec, 0xF0u);   /* full record:
                                                            * the entry callback
                                                            * writes beyond +0x4C */
            uint32_t app = 0;
            clip_key_range(GUEST(const ClipKeyList, cdesc + (uint32_t)i * 0x24u + 0x1Cu),
                           t_old, t_eff, *GUEST(const float, clip + 0x30u),
                           sink, sink + 0x2C00u, 1, &app, NULL);
            appended += app;
        }
        {
            int32_t n2 = (int32_t)GUEST_U32(GUEST_U32(chan_of(animator, idx)) + 0x18u);
            uint32_t b2 = GUEST_U32(chan_of(animator, idx) + 0x2Cu);
            int16_t cnt60 = *GUEST(const int16_t, skin + 0x60u);
            uint32_t ent64 = GUEST_U32(skin + 0x64u);
            for (int32_t j = 0; j < n2; j++) {
                uint32_t key = GUEST_U32(b2 + (uint32_t)j * 0xCu);
                int32_t k = -1;
                for (int32_t m = 0; m < cnt60; m++)
                    if (GUEST_U32(ent64 + (uint32_t)m * 8u) == key) { k = m; break; }
                if (k < 0 || ent64 + (uint32_t)k * 8u == 0)
                    continue;
                n = add_write_range(out, max, n, ent64 + (uint32_t)k * 8u + 4u, 4u);
            }
        }
        if (flags & 8u)
            return n;                     /* clamped sample, early return */
        t = t - clamp + *GUEST(const float, chan_of(animator, idx) + 0xCu);
    }

    {
        uint32_t clip = GUEST_U32(chan_of(animator, idx));
        float dur = *GUEST(const float, clip + 0x30u);
        float zero = *GUEST(const float, 0x00225C20u);
        if (dur != zero && dur == dur && t > dur && !(flags & 2u)) {
            appended += 1;
            if (!(*GUEST(const uint8_t, clip + 0x2Cu) & 2u)) {
                n = add_write_range(out, max, n, animator + 0x14u, 2u);
                n = add_write_range(out, max, n, animator + 0x84u, 2u);
                n = add_write_range(out, max, n, animator + 0xF4u, 2u);
                n = add_write_range(out, max, n, animator + 0x164u, 2u);
            }
        }
    }
    if (appended)
        n = add_write_range(out, max, n, sink + old0 * CLIP_COLLECT_ENTRY_SIZE,
                            appended * CLIP_COLLECT_ENTRY_SIZE);
    return n;
}

int animation_writes_channel_resample(GuestRange *out, int max)
{
    return writes_chan_resample(out, max, 0, g_ecx, guest_arg(0),
                                guest_arg(1), g_esp);
}

/* ---- 0x000CF080: sample one of a clip's named curves with a key cursor ----
 *
 * Writes the curve's value at `t` into the target of that name, and leaves
 * the key the search stopped at in `cursor` for the next frame. A curve
 * without keys leaves both alone. */
static void curve_block_sample(const ClipCurveTrack *track, float t, int16_t *cursor,
                               CurveTarget *target)
{
    float value;

    if (track->curve.count == 0)
        return;
    const int32_t key = curve_track_sample(&track->curve, t, &value, *cursor);
    target->value = value;
    *cursor = (int16_t)key;
}

/* ecx = the curve track, (t_slot, t, duration, cursor, target); pops 0x14. */
void animation_glue_curve_block_sample(void)
{
    curve_block_sample(GUEST(const ClipCurveTrack, g_ecx), fbits(guest_arg(1)),
                       GUEST(int16_t, guest_arg(3)), GUEST(CurveTarget, guest_arg(4)));
    guest_return(0x14);
}

int animation_writes_curve_block_sample(GuestRange *out, int max)
{
    /* an empty curve writes neither, but both are declared so the control can fire */
    int n = add_write_range(out, max, 0, guest_arg(4) + 4u, 4u);
    return add_write_range(out, max, n, guest_arg(3), 2u);
}

/* ---- 0x000CF470: sample one track entry with per-track key cursors ----
 *
 * ecx = block (the 0x24-byte descriptor entry), (t_slot, t, dur, keyidx,
 * out, sink, sink+0x2C00); ret 0x20. Each track type present with more than
 * one key is sampled at t using an int16 cursor into the key list stored at
 * keyidx (+0 vec3, +2 quat, +4 curve, +6 collect start); the advanced
 * cursors are written back. The vec3 and quaternion results land at
 * out+0x20..+0x28 and out+0x40..+0x4C. The curve sampler is handed the
 * address of arg4's stack slot, not out: it writes the sample there, and the
 * caller copies that slot to out+0x30. It never writes out+0. The collector
 * receives the same six arguments as CED40 and appends crossed keys to the
 * frame scratch list. */

static void track_entry_cursor(uint32_t block, uint32_t E, uint32_t L,
                               uint32_t arg4_slot, uint32_t edx0)
{
    const TrackEntryCall *call = GUEST(const TrackEntryCall, E);
    const uint32_t t_slot_bits = call->t_slot;
    const uint32_t t_bits = call->t;
    const uint32_t dur_bits = call->duration;
    const uint32_t keyidx = call->keyidx;
    const uint32_t out = call->out;
    const uint32_t sink = call->sink;
    const uint32_t counter_va = call->counter;
    const TrackEntry *entry = GUEST(const TrackEntry, block);
    TrackCursors *cursors = GUEST(TrackCursors, keyidx);
    TrackEntryOutput *result = GUEST(TrackEntryOutput, out);

    if (entry->vec3.count > 1) {
        const uint32_t a[3] = { t_bits, L, (uint32_t)(int32_t)cursors->vec3 };
        int32_t ni = (int32_t)guest_call(0x000CD0B0u, block + 4u, edx0, 3, a);
        cursors->vec3 = (int16_t)ni;
        memcpy(result->vec3, GUEST(const uint8_t, L), sizeof result->vec3);
    }
    if (entry->quat.count > 1) {
        const uint32_t a[3] = { t_bits, L, (uint32_t)(int32_t)cursors->quat };
        int32_t ni = (int32_t)guest_call(0x000CDDA0u, block + 0xCu,
                                        (uint32_t)(int32_t)cursors->quat, 3, a);
        cursors->quat = (int16_t)ni;
        memcpy(result->quat, GUEST(const uint8_t, L), sizeof result->quat);
    }
    if (entry->curve.count > 1) {
        const uint32_t a[3] = { t_bits, arg4_slot, (uint32_t)(int32_t)cursors->curve };
        int32_t ni = (int32_t)guest_call(0x000CDF40u, block + 0x14u,
                                        arg4_slot, 3, a);
        cursors->curve = (int16_t)ni;
        result->curve = *GUEST(const float, arg4_slot);
    }
    if (entry->collect.count) {
        const uint32_t a[6] = { t_slot_bits, t_bits, dur_bits, sink, counter_va,
                                (uint32_t)(int32_t)cursors->collect };
        int32_t ni = (int32_t)guest_call(0x000CED40u, block + 0x1Cu, sink, 6, a);
        cursors->collect = (int16_t)ni;
    }
}

void animation_glue_track_entry_cursor(void)
{
    const uint32_t E = g_esp;
    const uint32_t edx0 = g_edx;
    g_esp = E - 0x20u;                   /* locals, then ebx ebp esi edi */
    track_entry_cursor(g_ecx, E, E - 0x10u, E + 0x14u, edx0);
    g_esp = E;
    guest_return(0x1C);   /* seven arguments */
}

int animation_writes_track_entry_cursor(GuestRange *out, int max)
{
    uint32_t block = g_ecx, keyidx = guest_arg(3), outw = guest_arg(4);
    int n = add_write_range(out, max, 0, keyidx, 8u);
    if (GUEST_U32(block + 8u) > 1u) {
        n = add_write_range(out, max, n, outw + 0x20u, 0xCu);
    }
    if (GUEST_U32(block + 0x10u) > 1u) {
        n = add_write_range(out, max, n, outw + 0x40u, 0x10u);
    }
    if (GUEST_U32(block + 0x18u) > 1u) {
        n = add_write_range(out, max, n, outw + 0x30u, 4u);
    }
    if (GUEST_U32(block + 0x20u)) {
        uint32_t old = GUEST_U32(guest_arg(6)), app = 0;
        clip_key_range(GUEST(const ClipKeyList, block + 0x1Cu),
                       fbits(guest_arg(0)), fbits(guest_arg(1)),
                       fbits(guest_arg(2)), guest_arg(5), guest_arg(6),
                       1 /* count only */, &app, NULL);
        n = add_write_range(out, max, n, guest_arg(6), 4u);
        if (app)
            n = add_write_range(out, max, n,
                                guest_arg(5) + old * CLIP_COLLECT_ENTRY_SIZE,
                                app * CLIP_COLLECT_ENTRY_SIZE);
    }
    return n;
}

/* ---- 0x000CBB30: resample a channel's clip into the skin's bone records ----
 *
 * Three passes over the clip's tables, each entry looked up by key in the skin
 * and skipped when the skin has nothing of that key: bone tracks, texture
 * animations, named curves. */
#define COLLECT_SINK_PTR_VA    0x002745B4u   /* -> CollectSink */
#define TRACK_ENTRY_CURSOR_VA  0x000CF470u   /* track_entry_cursor */
#define MATERIAL_INDEX_VA      0x000E1B10u   /* skin (key): its index, or -1 */
#define MATERIAL_ACQUIRE_VA    0x000E1B50u   /* skin (index, own copy): the material */
#define TEXTURE_ANIM_EVAL_VA   0x000CE9E0u   /* texture_anim_eval (anim.c) */
#define CURVE_TARGET_INDEX_VA  0x000E1810u   /* skin (key): its index, or -1 */

/* Complete the keys a bone's track just appended to the scratch list (those
 * from index `first` on): the channel's time and clip, the bone, the skin. Each
 * is then handed to the animator's key callback, if it has one. */
static void collected_keys_complete(const Animator *animator, const ClipChannel *channel,
                                    uint16_t channel_index, uint32_t bone_va,
                                    uint32_t sink_va, int32_t first)
{
    const int32_t end = (int32_t)GUEST(const CollectSink, GUEST_U32(COLLECT_SINK_PTR_VA))->count;

    for (int32_t i = first; i < end; i++) {
        const uint32_t key_va = sink_va + (uint32_t)i * (uint32_t)sizeof(ClipCollectEntry);
        ClipCollectEntry *key = GUEST(ClipCollectEntry, key_va);
        key->clip_name = channel->clip_name;
        key->skin = animator->skin;
        key->bone = bone_va;
        key->owner = animator->owner;
        key->channel = channel_index;
        key->tick_seconds = channel->time;   /* replaces the key's own time */
        key->reason = 0;
        const uint32_t callback = animator->key_callback;
        if (callback)
            guest_call(callback, key_va, animator->key_callback_context, 0, NULL);
    }
}

/* Pass 1, bone tracks: sample each into its bone's record, appending the keys
 * the time crossed to the frame's scratch list. A channel flagged to search
 * from the start does so; the others resume from their key cursors. */
static void channel_sample_bones(const Animator *animator, const ClipChannel *channel,
                                 const AnimClip *clip, const ChannelSampleCall *call,
                                 uint32_t curve_slot_va)
{
    const int32_t count = clip->track_count;

    for (int32_t i = 0; i < count; i++) {
        const uint32_t track_va = clip->tracks + (uint32_t)i * (uint32_t)sizeof(TrackEntry);
        const int32_t bone = find_record_f0(GUEST(const RecordF0Table, animator->skin),
                                            GUEST(const TrackEntry, track_va)->bone_key);
        const SkinTables *skin = GUEST(const SkinTables, animator->skin);
        if (bone < 0 || bone >= skin->bone_count)
            continue;
        const uint32_t bone_va = skin->bones + (uint32_t)bone * (uint32_t)sizeof(BoneRecord);
        if (bone_va == 0)
            continue;

        const uint32_t sink_va = GUEST_U32(COLLECT_SINK_PTR_VA);
        const uint32_t counter_va = sink_va + (uint32_t)offsetof(CollectSink, count);
        const int32_t first = (int32_t)GUEST_U32(counter_va);
        if (channel->flags & CHANNEL_SAMPLE_FROM_START) {
            track_entry_sample(track_va, call->t_slot, call->t, call->duration, bone_va,
                               sink_va, counter_va, curve_slot_va);
        } else {
            const uint32_t cursors_va = channel->track_cursors + (uint32_t)i * (uint32_t)sizeof(TrackCursors);
            const uint32_t args[] = { call->t_slot, call->t, call->duration, cursors_va,
                                      bone_va, sink_va, counter_va };
            guest_call(TRACK_ENTRY_CURSOR_VA, track_va, call->t, 7, args);
        }
        collected_keys_complete(animator, channel, (uint16_t)call->index, bone_va, sink_va, first);
    }
}

/* Pass 2, texture animations: evaluate each into the skin's own copy of the
 * material it names. The channel-index argument holds the pass's running byte
 * offset into the table, and is left past the end (kept). */
static void channel_sample_textures(const Animator *animator, const ClipChannel *channel,
                                    const AnimClip *clip, ChannelSampleCall *call)
{
    const int32_t count = clip->texture_track_count;

    if (count > 0)
        call->index = 0;
    for (int32_t i = 0; i < count; i++) {
        const uint32_t track_va = clip->texture_tracks + (uint32_t)i * (uint32_t)sizeof(ClipTextureTrack);
        const uint32_t cursors_va = channel->texture_cursors + (uint32_t)i * (uint32_t)sizeof(TextureCursors);
        const uint32_t name = GUEST(const ClipTextureTrack, track_va)->material_key;
        const int32_t index = (int32_t)guest_call(MATERIAL_INDEX_VA, animator->skin, 0, 1, &name);
        const uint32_t skin_va = animator->skin;

        if (index >= 0 && index < GUEST(const SkinTables, skin_va)->material_count) {
            const uint32_t which[] = { (uint32_t)index, 1u };
            const uint32_t material_va = guest_call(MATERIAL_ACQUIRE_VA, skin_va, 0, 2, which);
            if (material_va) {
                const uint32_t args[] = { call->t_slot, call->t, call->duration, cursors_va, material_va };
                guest_call(TEXTURE_ANIM_EVAL_VA, track_va, 0, 5, args);
            }
        }
        call->index += (uint32_t)sizeof(ClipTextureTrack);
    }
}

/* Pass 3, named curves: sample each into the skin's target of that name. The
 * channel-index argument is reused as in pass 2 (kept). */
static void channel_sample_curves(const Animator *animator, const ClipChannel *channel,
                                  const AnimClip *clip, ChannelSampleCall *call)
{
    const int32_t count = clip->curve_track_count;

    if (count > 0)
        call->index = 0;
    for (int32_t i = 0; i < count; i++) {
        const ClipCurveTrack *track = &GUEST(const ClipCurveTrack, clip->curve_tracks)[i];
        int16_t *cursor = &GUEST(int16_t, channel->curve_cursors)[i];
        const uint32_t name = track->target_key;
        const int32_t index = (int32_t)guest_call(CURVE_TARGET_INDEX_VA, animator->skin, 0, 1, &name);
        const SkinTables *skin = GUEST(const SkinTables, animator->skin);

        if (index >= 0 && index < skin->curve_target_count) {
            const uint32_t target_va = skin->curve_targets + (uint32_t)index * (uint32_t)sizeof(CurveTarget);
            if (target_va)
                curve_block_sample(track, fbits(call->t), cursor, GUEST(CurveTarget, target_va));
        }
        call->index += (uint32_t)sizeof(ClipCurveTrack);
    }
}

/* The three passes in order. `call_va` is the call's own argument area, which
 * the original also works in: the channel argument is replaced by the clip
 * (kept; the caller's arguments come back that way). `curve_slot_va` is where
 * a track sampled from the start leaves its curve value. */
static void channel_sample(uint32_t animator_va, uint32_t call_va, uint32_t curve_slot_va)
{
    const Animator *animator = GUEST(const Animator, animator_va);
    ChannelSampleCall *call = GUEST(ChannelSampleCall, call_va);
    const ClipChannel *channel = GUEST(const ClipChannel, call->channel);
    const uint32_t clip_va = channel->clip;
    const AnimClip *clip = GUEST(const AnimClip, clip_va);

    call->channel = clip_va;
    channel_sample_bones(animator, channel, clip, call, curve_slot_va);
    channel_sample_textures(animator, channel, clip, call);
    channel_sample_curves(animator, channel, clip, call);
}

/* ecx = animator, (channel, index, t_slot, t, duration); pops 0x14. Every call
 * out is made from the original's frame, 0x28 below entry: callees leave
 * uninitialised locals behind in memory, so where their frames sit shows. */
void animation_glue_channel_sample(void)
{
    const uint32_t E = g_esp;
    g_esp = E - 0x28u;                   /* 0x18 of locals, ebx ebp esi edi */
    channel_sample(g_ecx, E, E - 0x34u); /* argument 3 of the call at 0xCBBE3 */
    g_esp = E;
    guest_return(0x14);
}

int animation_writes_channel_sample(GuestRange *out, int max)
{
    uint32_t animator = g_ecx, chan = guest_arg(0);
    uint32_t clip = GUEST_U32(chan);
    uint32_t skin = GUEST_U32(animator + 0x1C0u);
    uint32_t sink = GUEST_U32(0x002745B4u);
    uint32_t bones = GUEST_U32(skin + 0x4Cu);
    int collect = *GUEST(const uint8_t, chan + 0x15u) & 4u;
    int32_t count = (int32_t)GUEST_U32(clip + 8u);
    uint32_t old0 = GUEST_U32(sink + 0x2C00u), appended = 0;
    int n = 0;

    n = add_write_range(out, max, n, sink + 0x2C00u, 4u);
    for (int32_t i = 0; i < count; i++) {
        uint32_t desc = GUEST_U32(clip + 4u) + (uint32_t)i * 0x24u;
        int32_t bone = find_record_f0(GUEST(const RecordF0Table, skin),
                                      GUEST_U32(desc));
        if (bone < 0 || bone >= (int32_t)*GUEST(const uint16_t, skin + 0x48u))
            continue;
        uint32_t rec = bones + (uint32_t)bone * 0xF0u;
        if (rec == 0)
            continue;
        n = add_write_range(out, max, n, rec, 0xF0u);
        if (!collect)
            n = add_write_range(out, max, n,
                                GUEST_U32(chan + 0x54u) + (uint32_t)i * 8u, 8u);
        uint32_t app = 0;
        if (collect)
            clip_key_range(GUEST(const ClipKeyList, desc + 0x1Cu),
                           fbits(guest_arg(2)), fbits(guest_arg(3)),
                           fbits(guest_arg(4)), sink, sink + 0x2C00u, 1,
                           &app, NULL);
        else if (GUEST_U32(desc + 0x20u))
            clip_key_range(GUEST(const ClipKeyList, desc + 0x1Cu),
                           fbits(guest_arg(2)), fbits(guest_arg(3)),
                           fbits(guest_arg(4)), sink, sink + 0x2C00u,
                           1, &app, NULL);
        appended += app;
    }

    {   /* texture anims: material slot + CE9E0 target/cursors */
        int32_t n2 = (int32_t)GUEST_U32(clip + 0x10u);
        uint32_t namebase = GUEST_U32(clip + 0xCu), curbase = GUEST_U32(chan + 0x60u);
        uint32_t mats = GUEST_U32(skin + 0x84u);
        for (int32_t j = 0; j < n2; j++) {
            uint32_t name = namebase + (uint32_t)j * 0x50u;
            uint32_t cur = curbase + (uint32_t)j * 0x12u;
            uint32_t args[1] = { GUEST_U32(name) };
            uint32_t k = guest_call(0x000E1B10u, skin, 0, 1, args);
            if ((int32_t)k < 0 || (int32_t)k >= (int32_t)GUEST_U32(skin + 0x88u))
                continue;
            n = add_write_range(out, max, n, mats + k * 4u, 4u);
            uint32_t ptr = GUEST_U32(mats + k * 4u);
            if (ptr == 0)
                continue;
            if (!(GUEST_U32(ptr + 0x7Cu) & 0x200000u))
                return -1;        /* E1B50 will take the allocator path
                                   * (0xE3650/0xE35F0): not repeatable, so
                                   * the call runs the original alone, as
                                   * for a frame-track texture_anim_eval. */
            n = add_write_range(out, max, n, ptr + 8u, 0x64u);
            n = add_write_range(out, max, n, cur, 20u);
        }
    }

    {   /* curve blocks: entry+4 float + int16 cursor at [chan+0x6C]+2j */
        int32_t n3 = (int32_t)GUEST_U32(clip + 0x18u);
        uint32_t b3base = GUEST_U32(clip + 0x14u);
        uint32_t cur6c = GUEST_U32(chan + 0x6Cu);
        int16_t cnt60 = *GUEST(const int16_t, skin + 0x60u);
        uint32_t ent64 = GUEST_U32(skin + 0x64u);
        for (int32_t j = 0; j < n3; j++) {
            uint32_t b3 = b3base + (uint32_t)j * 0xCu;
            uint32_t args[1] = { GUEST_U32(b3) };
            uint32_t k = guest_call(0x000E1810u, skin, 0, 1, args);
            if ((int32_t)k < 0 || (int32_t)k >= (int32_t)cnt60)
                continue;
            uint32_t ptr = ent64 + k * 8u;
            if (ptr == 0)
                continue;
            n = add_write_range(out, max, n, ptr + 4u, 4u);
            n = add_write_range(out, max, n, cur6c + (uint32_t)j * 2u, 2u);
        }
    }

    if (appended)
        n = add_write_range(out, max, n, sink + old0 * CLIP_COLLECT_ENTRY_SIZE,
                            appended * CLIP_COLLECT_ENTRY_SIZE);
    return n;
}

/* ---- 0x000CCD90: animator tick ----
 *
 * ecx = animator, (float dt); ret 4. For each of the four channels, if a
 * clip is loaded (chan+0x00 non-null) call channel_resample(animator, dt,
 * idx). The whole per-frame animation drive. */

static int animator_tick(uint32_t animator, uint32_t dt_bits)
{
    int ran = 0;
    for (uint32_t idx = 0; idx < 4u; idx++) {
        if (GUEST_U32(chan_of(animator, idx)) == 0u)
            continue;
        uint32_t args[2] = { dt_bits, idx };
        guest_call(0x000CC970u, animator, 0, 2, args);
        ran = 1;
    }
    return ran;
}

void animation_glue_animator_tick(void)
{
    uint32_t mark = g_esp - 4u, saved = GUEST_U32(mark);
    int ran = animator_tick(g_ecx, guest_arg(0));
    /* the result is al only: above it, whatever the last channel_resample left
     * in eax (the entry eax when no channel ran) */
    g_eax = (g_eax & ~0xFFu) | (uint32_t)ran;
    GUEST_U32(mark) = saved;
    guest_return(4);
}

/* The explicit-argument form, so a caller whose call site sets up its own
 * registers can compose it (0x001083B0 ticks the animator with dt 0). */
int animator_tick_writes(GuestRange *out, int max, uint32_t animator, uint32_t dt)
{
    int n = 0;
    /* the lifted pushes (idx, dt) at esp-0x14/esp-0x18 inside its frame;
     * CC970 writes its argument slots, so declare them at that position */
    for (uint32_t idx = 0; idx < 4u; idx++) {
        if (GUEST_U32(chan_of(animator, idx)) == 0u)
            continue;
        n = writes_chan_resample(out, max, n, animator, dt, idx, 0u);
    }
    return n;
}

int animation_writes_animator_tick(GuestRange *out, int max)
{
    return animator_tick_writes(out, max, g_ecx, guest_arg(0));
}

/* ---- 0x000CF570: pose one track entry at a time, every track type ----
 *
 * ecx = the 0x24-byte descriptor entry, (t, out, rest); callee pops 0xC. The
 * clip-start counterpart of 0x000CF470: a track type with ANY keys is sampled
 * at t - position by 0x0CD0B0 into out+0x20..+0x28, rotation by 0x0CDDA0 into
 * out+0x40..+0x4C, the curve by 0x0CDF40 into out+0x30 - and a type with no
 * keys is copied from the same fields of `rest`. 0x0CF470 (every frame) samples
 * only types with MORE than one key, so a one-key track is written here, when
 * its clip starts, and by nothing after: a later channel's one-key tracks do not
 * hold a bone against an earlier channel's moving ones.
 *
 * Frame as the original lays it out (the callees are handed pointers into it):
 * 0x10 bytes of locals below the return address, then ebx ebp esi edi; the
 * vec3 and the quaternion land in the locals, the curve value in the `out`
 * argument slot (read back after the call, `out` itself already loaded). */

static void track_entry_pose(uint32_t block, uint32_t E)
{
    const uint32_t t = GUEST_U32(E + 4u), out = GUEST_U32(E + 8u), rest = GUEST_U32(E + 0xCu);
    const uint32_t L = E - 0x10u;

    if (GUEST_U32(block + 8u)) {
        const uint32_t a[3] = { t, L, 1u };
        guest_thiscall(0x000CD0B0u, block + 4u, 3, a);
        GUEST_U32(out + 0x20u) = GUEST_U32(L);
        GUEST_U32(out + 0x24u) = GUEST_U32(L + 4u);
        GUEST_U32(out + 0x28u) = GUEST_U32(L + 8u);
    } else {
        GUEST_U32(out + 0x20u) = GUEST_U32(rest + 0x20u);
        GUEST_U32(out + 0x24u) = GUEST_U32(rest + 0x24u);
        GUEST_U32(out + 0x28u) = GUEST_U32(rest + 0x28u);
    }
    if (GUEST_U32(block + 0x10u)) {
        const uint32_t a[3] = { t, L, 1u };
        guest_thiscall(0x000CDDA0u, block + 0xCu, 3, a);
        for (uint32_t k = 0; k < 0x10u; k += 4u)
            GUEST_U32(out + 0x40u + k) = GUEST_U32(L + k);
    } else {
        for (uint32_t k = 0; k < 0x10u; k += 4u)
            GUEST_U32(out + 0x40u + k) = GUEST_U32(rest + 0x40u + k);
    }
    if (GUEST_U32(block + 0x18u)) {
        const uint32_t a[3] = { t, E + 8u, 1u };
        guest_thiscall(0x000CDF40u, block + 0x14u, 3, a);
        GUEST_U32(out + 0x30u) = GUEST_U32(E + 8u);
    } else {
        GUEST_U32(out + 0x30u) = GUEST_U32(rest + 0x30u);
    }
}

void animation_glue_track_entry_pose(void)
{
    const uint32_t E = g_esp;
    g_esp = E - 0x20u;                   /* 0x10 of locals, ebx ebp esi edi */
    track_entry_pose(g_ecx, E);
    g_esp = E;
    guest_return(0xC);
}

/* ---- 0x000CB490: pose a channel's clip at its start time ----
 *
 * ecx = animator, (chan, t); ret 8. clip_start's call when the channel does not
 * blend in (0x0CC780, flag bit 3 clear). With skin = animator+0x1C0 and `rest`
 * the skin's entry in a second table ([0x2745B4]+0x3004, indexed by 0x0CE640 on
 * the skin's +4):
 *  1. every bone track ([clip+8] entries of 0x24 B at [clip+4]) whose bone the
 *     skin has (0x0E17E0, 0 <= i < skin+0x48) is posed at t by 0x0CF570 into
 *     the bone record [skin+0x4C]+i*0xF0, missing types from [rest+0x4C]+i*0xF0;
 *  2. every texture anim ([clip+0x10] entries of 0x50 B at [clip+0xC]) whose
 *     name the skin has (0x0E1B10, i < skin+0x88): 0x0E1B50(i, 1) gives the
 *     material, then 0x0CEB80(t, material, [[rest+0x84]+i*4]);
 *  3. every curve block ([clip+0x18] entries of 0xC B at [clip+0x14]) the skin
 *     has (0x0E1810, i < skin+0x60) is posed by 0x0CF0B0(t, [skin+0x64]+i*8,
 *     [rest+0x64]+i*8);
 * then the channel's time (+8) and start (+0xC) are both t. Frame: 8 bytes of
 * locals (+4 rest, +0 unused here... the original keeps rest at esp+0x10 and the
 * texture loop's counter at esp+0x14 after its four pushes), ebx ebp esi edi. */

static void channel_pose_at(uint32_t animator, uint32_t E)
{
    const uint32_t chan = GUEST_U32(E + 4u), t = GUEST_U32(E + 8u);
    const uint32_t clip = GUEST_U32(chan);
    uint32_t skin = GUEST_U32(animator + 0x1C0u);
    const uint32_t key = GUEST_U32(skin + 4u);
    const uint32_t ix = guest_thiscall(0x000CE640u, GUEST_U32(0x002745B4u), 1, &key);
    const uint32_t rest = GUEST_U32(GUEST_U32(0x002745B4u) + ix * 4u + 0x3004u);
    GUEST_U32(E - 8u) = rest;            /* the original's [esp+0x10] */

    for (int32_t i = 0; i < (int32_t)GUEST_U32(clip + 8u); i++) {
        const uint32_t desc = GUEST_U32(clip + 4u) + (uint32_t)i * 0x24u;
        const uint32_t name = GUEST_U32(desc);
        skin = GUEST_U32(animator + 0x1C0u);
        const int32_t b = (int16_t)guest_thiscall(0x000E17E0u, skin, 1, &name);
        if (b < 0) continue;
        skin = GUEST_U32(animator + 0x1C0u);
        if (b >= (int32_t)*GUEST(const uint16_t, skin + 0x48u)) continue;
        const uint32_t a[3] = { t, GUEST_U32(skin + 0x4Cu) + (uint32_t)b * 0xF0u,
                                GUEST_U32(rest + 0x4Cu) + (uint32_t)b * 0xF0u };
        guest_thiscall(0x000CF570u, desc, 3, a);
    }

    GUEST_U32(E - 4u) = 0u;              /* the original's [esp+0x14] counter */
    for (int32_t i = 0; i < (int32_t)GUEST_U32(clip + 0x10u); i++) {
        GUEST_U32(E - 4u) = (uint32_t)i;
        const uint32_t ta = GUEST_U32(clip + 0xCu) + (uint32_t)i * 0x50u;
        const uint32_t name = GUEST_U32(ta);
        skin = GUEST_U32(animator + 0x1C0u);
        const int32_t m = (int16_t)guest_thiscall(0x000E1B10u, skin, 1, &name);
        if (m < 0) continue;
        skin = GUEST_U32(animator + 0x1C0u);
        if (m >= (int32_t)GUEST_U32(skin + 0x88u)) continue;
        const uint32_t a1[2] = { (uint32_t)m, 1u };
        /* ecx is the skin: the original reloads it for the bound check just above */
        const uint32_t mat = guest_thiscall(0x000E1B50u, skin, 2, a1);
        const uint32_t a2[3] = { t, mat, GUEST_U32(GUEST_U32(rest + 0x84u) + (uint32_t)m * 4u) };
        guest_thiscall(0x000CEB80u, ta, 3, a2);
    }
    if ((int32_t)GUEST_U32(clip + 0x10u) > 0)
        GUEST_U32(E - 4u) = GUEST_U32(clip + 0x10u);

    for (int32_t i = 0; i < (int32_t)GUEST_U32(clip + 0x18u); i++) {
        const uint32_t cb = GUEST_U32(clip + 0x14u) + (uint32_t)i * 0xCu;
        const uint32_t name = GUEST_U32(cb);
        skin = GUEST_U32(animator + 0x1C0u);
        const int32_t c = (int16_t)guest_thiscall(0x000E1810u, skin, 1, &name);
        if (c < 0) continue;
        skin = GUEST_U32(animator + 0x1C0u);
        if (c >= (int32_t)*GUEST(const int16_t, skin + 0x60u)) continue;
        const uint32_t a[3] = { t, GUEST_U32(skin + 0x64u) + ((uint32_t)c << 3),
                                GUEST_U32(rest + 0x64u) + ((uint32_t)c << 3) };
        guest_thiscall(0x000CF0B0u, cb, 3, a);
    }

    GUEST_U32(chan + 0xCu) = t;
    GUEST_U32(chan + 8u) = t;
}

void animation_glue_channel_pose_at(void)
{
    const uint32_t E = g_esp;
    g_esp = E - 0x18u;                   /* 8 of locals, ebx ebp esi edi */
    channel_pose_at(g_ecx, E);
    g_esp = E;
    guest_return(8);
}

/* ---- 0x000CC780: start a clip on a channel ----
 *
 * ecx = animator, (clip, name, idx, f1, f2); ret 20. chan = animator +
 * idx*0x70. If the channel is idle (flags & 0x81 == 0) and holds a clip,
 * sample it once at its current time (CB330 flag 2) unless it already
 * ended. Then: clear flag bit 7, set bit 0; if f1 >= [0x232980] set bit 3
 * and (clip non-null) park f1/dur + f2 in the f2 arg slot; else clear bit
 * 3. Clear bit 5 in all four channel flag words. Null clip: clear the
 * channel's clip/name and return. Clip flag bit 2 clears channel bit 3.
 * Unless (bit 9 clear and bit 3 set) run the sampler init CB630(clip,
 * 0, 0, dur) and clear bits 2 and 9. Store clip/name, t = 0, dur scratch
 * in the idx slot; if f2 > 0 park min(f2,1)*dur in the f2 slot and at
 * chan+0xC and sample at 0 (CB330 flag 1); else park 0. If bit 3: clamp
 * the f1 slot to dur and call CC410(clip, chan, f1), then t = 0; else
 * CB490(chan, chan+0xC). chan+0x10 = [0x225C28]; if [0x232980] > dur the
 * clip pointer is cleared; finally CC180(chan+0x4C, clip). */

static void clip_start(uint32_t animator, uint32_t E)
{
    uint32_t clip = GUEST_U32(E + 4u);
    uint32_t name = GUEST_U32(E + 8u);
    uint32_t idx  = GUEST_U32(E + 0xCu);
    uint32_t chan = animator + idx * 0x70u;

    if (!(*GUEST(const uint8_t, chan + 0x14u) & 0x81u)) {
        uint32_t c = GUEST_U32(chan);
        if (c) {
            float dur = *GUEST(const float, c + 0x30u);
            *GUEST(float, E + 0xCu) = dur;
            if (!(*GUEST(const float, chan + 8u) >= dur)) {
                uint32_t args[4] = { idx, GUEST_U32(chan + 8u),
                                     GUEST_U32(c + 0x30u), 2u };
                guest_call(0x000CB330u, animator, 0, 4, args);
            }
        }
    }

    float f1 = *GUEST(const float, E + 0x10u);
    uint32_t eax = *GUEST(const uint16_t, chan + 0x14u);
    eax = (eax & 0xFF7Fu) | 1u;
    if (f1 >= *GUEST(const float, 0x00232980u)) {
        if (clip) {
            float v = f1 / *GUEST(const float, clip + 0x30u);
            v += *GUEST(const float, E + 0x14u);
            *GUEST(float, E + 0x14u) = v;
            eax |= 8u;
        } else {
            eax |= 8u;
        }
    } else {
        eax &= 0xFFF7u;
    }
    *GUEST(uint16_t, chan + 0x14u) = (uint16_t)eax;
    *GUEST(uint16_t, animator + 0x14u)  &= 0xFFE9u;
    *GUEST(uint16_t, animator + 0x84u)  &= 0xFFE9u;
    *GUEST(uint16_t, animator + 0xF4u)  &= 0xFFE9u;
    *GUEST(uint16_t, animator + 0x164u) &= 0xFFE9u;

    if (clip == 0u) {
        GUEST_U32(chan) = 0u;
        GUEST_U32(chan + 4u) = 0u;
        return;
    }

    if (*GUEST(const uint8_t, clip + 0x2Cu) & 4u)
        *GUEST(uint8_t, chan + 0x14u) &= 0xF7u;

    uint16_t flags = *GUEST(const uint16_t, chan + 0x14u);
    if ((flags & 0x200u) || !(flags & 8u)) {
        *GUEST(uint16_t, chan + 0x14u) = (uint16_t)(flags & 0xFDF7u);
        uint32_t args[3] = { 0u, 0u, GUEST_U32(clip + 0x30u) };
        guest_call(0x000CB630u, clip, 0, 3, args);
    }

    float f2 = *GUEST(const float, E + 0x14u);
    GUEST_U32(chan) = clip;
    GUEST_U32(chan + 4u) = name;
    *GUEST(float, chan + 8u) = 0.0f;
    float dur = *GUEST(const float, clip + 0x30u);
    *GUEST(float, E + 0xCu) = dur;
    if (f2 > 0.0f) {
        float m = f2;
        if (m > *GUEST(const float, 0x00225C28u))
            m = *GUEST(const float, 0x00225C28u);
        m = m * dur;
        *GUEST(float, E + 0x14u) = m;
        *GUEST(float, chan + 0xCu) = m;
        if (!(0.0f >= dur)) {
            uint32_t args[4] = { idx, 0u, bitsf(m), 1u };
            guest_call(0x000CB330u, animator, 0, 4, args);
        }
    } else {
        *GUEST(float, E + 0x14u) = 0.0f;
        *GUEST(float, chan + 0xCu) = 0.0f;
    }

    if (*GUEST(const uint8_t, chan + 0x14u) & 8u) {
        float a3 = *GUEST(const float, E + 0x10u);
        if (!(dur > a3))
            *GUEST(float, E + 0x10u) = dur;
        uint32_t args[3] = { clip, chan, GUEST_U32(E + 0x10u) };
        guest_call(0x000CC410u, animator, 0, 3, args);
        *GUEST(float, chan + 8u) = 0.0f;
    } else {
        uint32_t args[2] = { chan, GUEST_U32(chan + 0xCu) };
        guest_call(0x000CB490u, animator, 0, 2, args);
    }

    *GUEST(float, chan + 0x10u) = *GUEST(const float, 0x00225C28u);
    if (*GUEST(const float, 0x00232980u) > *GUEST(const float, E + 0xCu))
        GUEST_U32(chan) = 0u;
    uint32_t args[1] = { clip };
    guest_call(0x000CC180u, chan + 0x4Cu, 0, 1, args);
}

void animation_glue_clip_start(void)
{
    uint32_t mark = g_esp - 4u, saved = GUEST_U32(mark);
    clip_start(g_ecx, g_esp);
    GUEST_U32(mark) = saved;
    guest_return(20);
}

/* The explicit-argument form, so a caller whose call site sets up its own
 * frame can compose it (0x00108EA0 calls 0x000CC780 with five of its own
 * arguments and its arg0 slot in the middle of its frame). */
int clip_start_writes(GuestRange *out, int max, int n, uint32_t animator,
                      uint32_t idx, uint32_t arg_slots_va)
{
    uint32_t chan = animator + idx * 0x70u;
    if (arg_slots_va)    /* 0: the caller's outgoing slots are its own frame,
                          * dead on return — the harness never compares them */
        n = add_write_range(out, max, n, arg_slots_va, 0x18u);   /* arg slots: the
                                                                  * lifted uses a2/a3/a4
                                                                  * as float scratch */
    n = add_write_range(out, max, n, chan, 0x18u);
    n = add_write_range(out, max, n, animator + 0x14u, 2u);
    n = add_write_range(out, max, n, animator + 0x84u, 2u);
    n = add_write_range(out, max, n, animator + 0xF4u, 2u);
    n = add_write_range(out, max, n, animator + 0x164u, 2u);
    return n;
}

int animation_writes_clip_start(GuestRange *out, int max)
{
    return clip_start_writes(out, max, 0, g_ecx, guest_arg(2), g_esp + 4u);
}

/* ---- 0x00107D50: has the animation table an entry for this object's kind? ----
 *
 * The object's class (the table its first word points to) names a record at +0x18, whose
 * +4 is the kind's key (0 when there is no record). The key is looked up among the
 * animation table's kinds (0x000CE640); a kind found is asked (0x000CE8A0) about the
 * argument. An object with nothing at +0x28 never has one. */
#define ANIM_TABLE_PTR_VA 0x002745B4u
#define KIND_INDEX_VA     0x000CE640u   /* thiscall (key): the kind's slot, or -1 */
#define KIND_HAS_VA       0x000CE8A0u   /* thiscall (slot, what): whether the slot's table has it */

typedef struct { uint8_t unknown_0x00[0x18]; uint32_t kind_record; } KindClass;       /* +0x18 */
typedef struct { uint32_t unknown_0x00; uint32_t key; } KindRecord;                    /* +0x04 */
typedef struct { uint32_t kind_class; uint8_t unknown_0x04[0x24]; uint32_t source; } KindObject;  /* +0x28 */
_Static_assert(offsetof(KindObject, source) == 0x28, "KindObject layout");

static bool kind_has_entry(uint32_t self, uint32_t what)
{
    const KindObject *obj = GUEST(const KindObject, self);
    if (obj->source == 0)
        return false;
    const uint32_t record = GUEST(const KindClass, obj->kind_class)->kind_record;
    const uint32_t key = record ? GUEST(const KindRecord, record)->key : 0u;
    const uint32_t table = GUEST_U32(ANIM_TABLE_PTR_VA);
    const uint32_t slot = guest_thiscall(KIND_INDEX_VA, table, 1, &key);
    if (slot == 0xFFFFFFFFu)
        return false;
    const uint32_t args[2] = { slot, what };
    return (guest_thiscall(KIND_HAS_VA, table, 2, args) & 0xFFu) != 0;
}

/* ---- 0x001078C0: the record an object holds for a key ----
 *
 * No key, or the key of the object's own class record: the class record itself. Otherwise
 * the key is looked up among the 0xF0-byte records of the table at +0x28 (0x000E17E0, an
 * index or -1) when it has any; failing that, among the class record's tree of nodes
 * (0x000E2910, a node or 0). Nothing here writes. */
#define RECORD_F0_FIND_VA   0x000E17E0u   /* thiscall (key): index of the record, or -1 */
#define RECORD_TREE_FIND_VA 0x000E2910u   /* thiscall (key): the node with that key, or 0 */
#define RECORD_F0_SIZE      0xF0u

typedef struct { uint32_t unknown_0x00; uint32_t key; } RecordLookupClass;               /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x48]; uint16_t count; uint8_t unknown_0x4A[2]; uint32_t records; } RecordLookupTable;
typedef struct { uint32_t record_class; uint8_t unknown_0x04[0x24]; uint32_t table; } RecordLookupObject;  /* +0x28 */
_Static_assert(offsetof(RecordLookupTable, count) == 0x48, "RecordLookupTable layout");
_Static_assert(offsetof(RecordLookupTable, records) == 0x4C, "RecordLookupTable layout");
_Static_assert(offsetof(RecordLookupObject, table) == 0x28, "RecordLookupObject layout");

static uint32_t object_record_for_key(uint32_t self, uint32_t key)
{
    const RecordLookupObject *obj = GUEST(const RecordLookupObject, self);
    if (key == 0 || key == GUEST(const RecordLookupClass, obj->record_class)->key)
        return obj->record_class;
    if (obj->table && GUEST(const RecordLookupTable, obj->table)->count != 0) {
        int32_t index = (int32_t)guest_thiscall(RECORD_F0_FIND_VA, obj->table, 1, &key);
        if (index >= 0)
            return GUEST(const RecordLookupTable, obj->table)->records + (uint32_t)index * RECORD_F0_SIZE;
    }
    return guest_thiscall(RECORD_TREE_FIND_VA, obj->record_class, 1, &key);
}

/* thiscall, one argument; ret 4; eax = the record */
void animation_glue_object_record_for_key(void)
{
    const uint32_t self = g_ecx;
    g_eax = object_record_for_key(self, guest_arg(0));
    guest_return(4);
}

/* thiscall, one argument; ret 4; the callers read al only */
void animation_glue_kind_has_entry(void)
{
    const bool has = kind_has_entry(g_ecx, guest_arg(0));
    g_eax = (g_eax & ~0xFFu) | (has ? 1u : 0u);
    guest_return(4);
}

/* 0x0010F680: set the position of an animation track that is driven by hand (flag bit 3):
 * the value clamped to 0..1, a NaN giving 0. Any other track is left alone. Returns whether
 * the track takes a position. */
enum { TRACK_DRIVEN_BY_HAND = 0x08 };

typedef struct {
    uint8_t unknown_0x00[0x28];
    uint8_t flags;               /* +0x28 */
    uint8_t unknown_0x29[3];
    float   position;            /* +0x2C */
} DrivenTrack;
_Static_assert(offsetof(DrivenTrack, flags) == 0x28, "DrivenTrack layout");
_Static_assert(offsetof(DrivenTrack, position) == 0x2C, "DrivenTrack layout");

static bool driven_track_set_position(DrivenTrack *track, float value)
{
    const float zero = *GUEST(const float, GAME_FLOAT_0_VA), one = *GUEST(const float, GAME_FLOAT_1_VA);
    if (!(track->flags & TRACK_DRIVEN_BY_HAND))
        return false;
    if (!(value > zero))
        track->position = zero;
    else
        track->position = value > one ? one : value;
    return true;
}

/* The x87 status word of the last compare the original makes: 0 against the value, then, for
 * a value above 0, the value against 1 with the value still pushed. */
static uint16_t clamp_status(float value)
{
    const uint16_t codes = x87_compare(*GUEST(const float, GAME_FLOAT_0_VA), value);
    uint16_t status = x87_status_word();
    if (codes == X87_C0)
        x87_compare_pushed(value, value, *GUEST(const float, GAME_FLOAT_1_VA), &status);
    return status;
}

/* thiscall, one float; ret 4; al = whether it was set. Above al the original leaves the
 * status word's high byte when it was, and one caller hands eax on, so it is kept. */
void animation_glue_driven_track_set_position(void)
{
    const float value = *GUEST(const float, g_esp + 4u);
    if (driven_track_set_position(GUEST(DrivenTrack, g_ecx), value))
        g_eax = (g_eax & 0xFFFF0000u) | (clamp_status(value) & 0xFF00u) | 1u;
    else
        g_eax &= ~0xFFu;
    guest_return(4);
}

int animation_writes_driven_track_set_position(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(DrivenTrack, position), sizeof(float));
}

/* 0x0010F850: step every track of a list. */
#define TRACK_STEP_VA 0x0010F6D0u            /* thiscall (seconds) */
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t flags;              /* +0x28  as DrivenTrack */
    float    position;
} SteppedTrack;
_Static_assert(sizeof(SteppedTrack) == 0x30, "SteppedTrack size");
typedef struct { int32_t count; uint32_t room, tracks; } TrackVector;                      /* +0x08  SteppedTrack * */

static void track_vector_step(const TrackVector *vector, uint32_t seconds)
{
    for (int32_t i = 0; i < vector->count; i++)
        guest_thiscall(TRACK_STEP_VA, vector->tracks + (uint32_t)i * (uint32_t)sizeof(SteppedTrack), 1, &seconds);
}

/* thiscall, (seconds); ret 4; four saved registers (two before the first test); its caller reads no result.
 * A track that ends lets go of its clips: animation_writes_decline. */
void animation_glue_track_vector_step(void)
{
    const uint32_t entry = g_esp, seconds = guest_arg(0);
    g_esp = entry - 16u;
    track_vector_step(GUEST(const TrackVector, g_ecx), seconds);
    g_esp = entry;
    guest_return(4);
}

/* ---- 0x000CF670: a clip that starts out of the pose a body is in ----
 * Two keys for each kind of track: the pose now at time 0, and where the new clip will be when
 * the blend ends, so that the body can go from the one to the other while the clip runs. */
#define BLEND_KEYS_VEC3_ALLOCATE_VA  0x000CF2F0u  /* thiscall (count) */
#define BLEND_KEYS_QUAT_ALLOCATE_VA  0x000CF340u
#define BLEND_KEYS_CURVE_ALLOCATE_VA 0x000CF000u
#define VEC3_TRACK_SAMPLE_VA         0x000CD0B0u  /* thiscall (time, out, cursor) */
#define QUAT_TRACK_SAMPLE_VA         0x000CDDA0u
#define CURVE_TRACK_SAMPLE_VA        0x000CDF40u
#define VEC3_KEY_VALUE_VA            0x000CCE70u  /* thiscall (out) */
#define VEC3_KEY_TANGENT_VA          0x000CCEC0u  /* thiscall (out) */
#define VEC3_KEY_PACK_VA             0x000CCDC0u  /* thiscall (value, tangent in, tangent out) */
#define QUAT_KEY_PACK_VA             0x000CCF10u  /* thiscall (value) */
#define BLEND_VEC3_SUB_VA            0x000D4820u  /* registers: out, a; (b): out = a - b */
#define BLEND_VEC3_SCALE_BY_VA       0x000D4A90u  /* thiscall in place; (float) */
#define BLEND_FLOOR_VA               0x000D41E0u  /* (float), on the x87 */
#define BLEND_TO_INTEGER_VA          0x00139AF0u  /* argument on the x87 */
#define VEC3_ZERO_VA                 0x00278BECu
#define TICKS_PER_SECOND_VA          0x002329CCu  /* 60.0f */

typedef struct { int16_t tick; uint16_t packed[9]; } BlendVec3Key;
typedef struct { int16_t tick; uint16_t packed[3]; } BlendQuatKey;
typedef struct { int16_t tick; uint16_t unset; float value, tangent_in, tangent_out; } BlendCurveKey;
_Static_assert(sizeof(BlendVec3Key) == 0x14, "BlendVec3Key size");
_Static_assert(sizeof(BlendQuatKey) == 0x08, "BlendQuatKey size");
_Static_assert(sizeof(BlendCurveKey) == 0x10, "BlendCurveKey size");

/* The original's locals, at its own addresses. The keys are built here and copied: the two bytes
 * a curve key does not set are what an earlier key left in the same place, and get copied too. */
typedef struct {
    uint8_t unknown_0x00[0x10];
    union { float place[3]; BlendQuatKey quat_a; BlendCurveKey curve_b; };        /* +0x10 */
    union { float change[3]; BlendQuatKey quat_b; BlendCurveKey curve_a; };       /* +0x20 */
    union { BlendVec3Key vec3_a; float turn[4]; };                                /* +0x30 */
    BlendVec3Key vec3_b;                                                          /* +0x44 */
} BlendFrame;
_Static_assert(offsetof(BlendFrame, change) == 0x20, "BlendFrame layout");
_Static_assert(offsetof(BlendFrame, vec3_a) == 0x30, "BlendFrame layout");
_Static_assert(offsetof(BlendFrame, vec3_b) == 0x44, "BlendFrame layout");
_Static_assert(sizeof(BlendFrame) == 0x58, "BlendFrame layout");
#define BLEND_LOCAL(frame_va, name) ((frame_va) + (uint32_t)offsetof(BlendFrame, name))
#define POSE_VEC3(pose_va)          ((pose_va) + (uint32_t)offsetof(TrackEntryOutput, vec3))
#define POSE_QUAT(pose_va)          ((pose_va) + (uint32_t)offsetof(TrackEntryOutput, quat))

/* The original's arguments; it works in the first three. */
typedef struct {
    union { uint32_t from; float from_curve; };      /* TrackEntryOutput *: the pose now */
    union { uint32_t to; float reached; };           /* the pose for a track the clip has not got */
    union { uint32_t clip; float tangent; };         /* TrackEntry * of the clip */
    uint32_t time;               /* where in the clip the blend ends, seconds (float) */
    float    length;             /* of the blend, seconds */
} BlendSlots;
typedef struct { uint32_t from, to, clip, time, end; } Blend;   /* end: in ticks and a half (float), not rounded yet */
#define BLEND_START 0x3F000000u   /* tick 0 the same way: 0.5f */

static int16_t blend_tick(uint32_t ticks)
{
    guest_thiscall(BLEND_FLOOR_VA, 0, 1, &ticks);            /* its result stays on the x87 */
    return (int16_t)guest_thiscall(BLEND_TO_INTEGER_VA, 0, 0, NULL);
}

static void vec3_key_make(uint32_t key_va, uint32_t ticks, uint32_t value_va, uint32_t in_va, uint32_t out_va)
{
    const uint32_t arguments[3] = { value_va, in_va, out_va };
    GUEST(BlendVec3Key, key_va)->tick = blend_tick(ticks);
    guest_thiscall(VEC3_KEY_PACK_VA, key_va, 3, arguments);
}

static void quat_key_make(uint32_t key_va, uint32_t ticks, uint32_t value_va)
{
    GUEST(BlendQuatKey, key_va)->tick = blend_tick(ticks);
    guest_thiscall(QUAT_KEY_PACK_VA, key_va, 1, &value_va);
}

static void track_sample(uint32_t sample_va, uint32_t track_va, uint32_t time, uint32_t out_va)
{
    const uint32_t arguments[3] = { time, out_va, 1 };
    guest_thiscall(sample_va, track_va, 3, arguments);
}

/* A key leaves towards the clip's first place, and arrives against the clip's first tangent:
 *   (now, 0, first - now)  and  (clip at `time`, -first tangent, 0) */
static void blend_vec3(KeyTrack *track, const Blend *b, uint32_t frame_va)
{
    const uint32_t clip_track = b->clip + (uint32_t)offsetof(TrackEntry, vec3), now = POSE_VEC3(b->from);
    const uint32_t place = BLEND_LOCAL(frame_va, place), change = BLEND_LOCAL(frame_va, change);
    const uint32_t key_a = BLEND_LOCAL(frame_va, vec3_a), key_b = BLEND_LOCAL(frame_va, vec3_b);
    const uint32_t minus_one = bitsf(-1.0f);

    if (!GUEST(const TrackEntry, b->clip)->vec3.count) {
        vec3_key_make(key_b, BLEND_START, now, VEC3_ZERO_VA, VEC3_ZERO_VA);
        GUEST(BlendVec3Key, track->keys_va)[0] = *GUEST(const BlendVec3Key, key_b);
        vec3_key_make(key_a, b->end, POSE_VEC3(b->to), VEC3_ZERO_VA, VEC3_ZERO_VA);
        GUEST(BlendVec3Key, track->keys_va)[1] = *GUEST(const BlendVec3Key, key_a);
        return;
    }
    guest_thiscall(VEC3_KEY_VALUE_VA, GUEST(const KeyTrack, clip_track)->keys_va, 1, &place);
    guest_call(BLEND_VEC3_SUB_VA, change, place, 1, &now);
    vec3_key_make(key_a, BLEND_START, now, VEC3_ZERO_VA, change);
    GUEST(BlendVec3Key, track->keys_va)[0] = *GUEST(const BlendVec3Key, key_a);
    track_sample(VEC3_TRACK_SAMPLE_VA, clip_track, b->time, place);
    guest_thiscall(VEC3_KEY_TANGENT_VA, GUEST(const KeyTrack, clip_track)->keys_va, 1, &change);
    guest_thiscall(BLEND_VEC3_SCALE_BY_VA, change, 1, &minus_one);
    vec3_key_make(key_b, b->end, place, change, VEC3_ZERO_VA);
    GUEST(BlendVec3Key, track->keys_va)[1] = *GUEST(const BlendVec3Key, key_b);
}

static void blend_quat(KeyTrack *track, const Blend *b, uint32_t frame_va)
{
    const uint32_t key_a = BLEND_LOCAL(frame_va, quat_a), key_b = BLEND_LOCAL(frame_va, quat_b);
    const uint32_t turn = BLEND_LOCAL(frame_va, turn);
    const bool animated = GUEST(const TrackEntry, b->clip)->quat.count != 0;
    const uint32_t first = animated ? key_a : key_b, second = animated ? key_b : key_a;   /* (kept) */

    quat_key_make(first, BLEND_START, POSE_QUAT(b->from));
    GUEST(BlendQuatKey, track->keys_va)[0] = *GUEST(const BlendQuatKey, first);
    if (animated)
        track_sample(QUAT_TRACK_SAMPLE_VA, b->clip + (uint32_t)offsetof(TrackEntry, quat), b->time, turn);
    quat_key_make(second, b->end, animated ? turn : POSE_QUAT(b->to));
    GUEST(BlendQuatKey, track->keys_va)[1] = *GUEST(const BlendQuatKey, second);
}

static void curve_key_make(uint32_t key_va, uint32_t ticks, float value, float in, float out)
{
    BlendCurveKey *key = GUEST(BlendCurveKey, key_va);
    key->tick = blend_tick(ticks);
    key->value = value;
    key->tangent_in = in;
    key->tangent_out = out;
}

/* As the place, with one number. */
static void blend_curve(KeyTrack *track, const Blend *b, BlendSlots *slots, uint32_t reached_va, uint32_t frame_va)
{
    const uint32_t clip_track = b->clip + (uint32_t)offsetof(TrackEntry, curve);
    const uint32_t key_a = BLEND_LOCAL(frame_va, curve_a), key_b = BLEND_LOCAL(frame_va, curve_b);
    const uint32_t clip_keys = GUEST(const KeyTrack, clip_track)->keys_va;
    const float now = GUEST(const TrackEntryOutput, b->from)->curve;

    slots->from_curve = now;
    if (!GUEST(const KeyTrack, clip_track)->count) {
        curve_key_make(key_a, BLEND_START, now, 0.0f, 0.0f);
        GUEST(BlendCurveKey, track->keys_va)[0] = *GUEST(const BlendCurveKey, key_a);
        slots->tangent = GUEST(const TrackEntryOutput, b->to)->curve;
        curve_key_make(key_a, b->end, slots->tangent, 0.0f, 0.0f);
        GUEST(BlendCurveKey, track->keys_va)[1] = *GUEST(const BlendCurveKey, key_a);
        return;
    }
    slots->reached = GUEST(const BlendCurveKey, clip_keys)->value;
    curve_key_make(key_a, BLEND_START, now, 0.0f, slots->reached - now);
    track_sample(CURVE_TRACK_SAMPLE_VA, clip_track, b->time, reached_va);
    slots->tangent = GUEST(const BlendCurveKey, clip_keys)->tangent_in * *GUEST(const float, GAME_FLOAT_MINUS_1_VA);
    curve_key_make(key_b, b->end, slots->reached, slots->tangent, 0.0f);
    GUEST(BlendCurveKey, track->keys_va)[0] = *GUEST(const BlendCurveKey, key_a);
    GUEST(BlendCurveKey, track->keys_va)[1] = *GUEST(const BlendCurveKey, key_b);
}

static void blend_keys_allocate(uint32_t track_va, uint32_t allocate_va)
{
    const uint32_t two = 2;
    if (!GUEST(const KeyTrack, track_va)->count)
        guest_thiscall(allocate_va, track_va, 1, &two);
}

/* `entry` is one bone's tracks in the clip made for the blend (0x000CC410 makes it). */
static void blend_tracks_make(uint32_t entry_va, BlendSlots *slots, uint32_t reached_va, uint32_t frame_va)
{
    TrackEntry *entry = GUEST(TrackEntry, entry_va);
    const float ticks = (float)x87_add(x87_mul(slots->length, *GUEST(const float, TICKS_PER_SECOND_VA)),
                                       *GUEST(const float, GAME_FLOAT_HALF_VA));
    const Blend blend = { slots->from, slots->to, slots->clip, slots->time, bitsf(ticks) };

    blend_keys_allocate(entry_va + (uint32_t)offsetof(TrackEntry, vec3), BLEND_KEYS_VEC3_ALLOCATE_VA);
    blend_keys_allocate(entry_va + (uint32_t)offsetof(TrackEntry, quat), BLEND_KEYS_QUAT_ALLOCATE_VA);
    blend_keys_allocate(entry_va + (uint32_t)offsetof(TrackEntry, curve), BLEND_KEYS_CURVE_ALLOCATE_VA);
    blend_vec3(&entry->vec3, &blend, frame_va);
    blend_quat(&entry->quat, &blend, frame_va);
    blend_curve(&entry->curve, &blend, slots, reached_va, frame_va);
}

/* thiscall (pose now, pose without the clip, clip's tracks, time, length); no caller reads a
 * result. A track without keys gets them from the heap, which has no bound here:
 * lod_writes_decline. */
void animation_glue_blend_tracks_make(void)
{
    const uint32_t entry = g_esp, slots = entry + 4u, frame = entry - (uint32_t)sizeof(BlendFrame);
    g_esp = frame;
    blend_tracks_make(g_ecx, GUEST(BlendSlots, slots), slots + (uint32_t)offsetof(BlendSlots, reached), frame);
    g_esp = entry;
    guest_return(0x14);
}

/* 0x0001A730: how fast the root of the clip on a channel moves now: the clip's position track (+0x24)
 * asked for its speed at the channel's time (0x000CD440), or zero where it has none. */
#define POSITION_TRACK_SPEED_VA 0x000CD440u  /* thiscall on the track: (seconds, out): vec3_track_speed */
typedef struct { uint8_t unknown_0x00[0x24]; KeyTrack root; } RootedClip;                  /* +0x24 */
typedef struct { float x; uint32_t y, z; } SpeedCopy;                      /* y and z are copied as bits */
_Static_assert(offsetof(RootedClip, root) == 0x24, "RootedClip layout");

static void channel_root_speed(uint32_t animator_va, uint32_t out, uint32_t channel_number, uint32_t local)
{
    const ClipChannel *channel = &GUEST(const Animator, animator_va)->channels[channel_number];
    SpeedCopy *speed = GUEST(SpeedCopy, local), *to = GUEST(SpeedCopy, out);
    uint32_t arguments[2] = { 0, local };
    memcpy(&arguments[0], &channel->time, sizeof arguments[0]);
    *speed = (SpeedCopy){ 0.0f, 0, 0 };
    guest_thiscall(POSITION_TRACK_SPEED_VA, channel->clip + (uint32_t)offsetof(RootedClip, root), 2, arguments);
    to->x = x87_float_copy(speed->x);
    to->y = speed->y;
    to->z = speed->z;
}

/* thiscall (out, channel number), ret 8; the vector is the frame; the one caller reads no result */
void animation_glue_channel_root_speed(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), channel = guest_arg(1);
    g_esp = entry - (uint32_t)sizeof(SpeedCopy);
    channel_root_speed(g_ecx, out, channel, entry - (uint32_t)sizeof(SpeedCopy));
    g_esp = entry;
    guest_return(8);
}

int animation_writes_channel_root_speed(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(SpeedCopy));
}


/* ---- 0x000FA080, 0x000FA100: put away what a thing plays, and take it up again ----
 *
 * Four channels: what each plays and where it is are kept beside the thing, and the channel is given no
 * clip (0.1 to blend out). Taking it up looks each clip up by name among those of the thing's kind and
 * sets the channel to the time kept. A channel that played nothing stays as it is. */
#define KEPT_CLIP_START_VA     0x000CC780u   /* thiscall (clip, name, channel, blend, position) */
#define KEPT_CLIP_KIND_VA      0x000CE640u   /* thiscall (key): the kind's number, or -1 */
#define KEPT_CLIP_FIND_VA      0x000CE830u   /* thiscall (number, name): the clip, or 0 */
#define KEPT_CLIP_BLEND_BITS   0x3DCCCCCDu   /* 0.1f */
enum { KEPT_CHANNELS = 4 };
typedef struct {
    uint32_t clip;               /* +0x00 */
    uint32_t name;               /* +0x04 */
    uint8_t  unknown_0x08[8];
    uint32_t time;               /* +0x10  a float, moved as bits */
    uint8_t  unknown_0x14[0x5C];
} KeptChannel;
_Static_assert(offsetof(KeptChannel, time) == 0x10, "KeptChannel layout");
_Static_assert(sizeof(KeptChannel) == 0x70, "KeptChannel size");
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t instance;           /* +0x0C  KeptInstance * */
    uint8_t  unknown_0x10[0x1C];
    uint32_t animator;           /* +0x2C  KeptChannel[4] at its start, or 0 */
    struct { uint32_t name, time; } kept[KEPT_CHANNELS];     /* +0x30 */
} ClipKeeper;
_Static_assert(offsetof(ClipKeeper, animator) == 0x2C, "ClipKeeper layout");
_Static_assert(offsetof(ClipKeeper, kept) == 0x30, "ClipKeeper layout");
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t kind; } KeptInstance;              /* +0x18 */

static void clip_keeper_put_away(ClipKeeper *keeper)
{
    if (!keeper->animator)
        return;
    for (uint32_t i = 0; i < KEPT_CHANNELS; i++) {
        const KeptChannel *channel = &GUEST(const KeptChannel, keeper->animator)[i];
        const uint32_t nothing[5] = { 0, 0, i, KEPT_CLIP_BLEND_BITS, 0 };
        if (channel->clip) {
            keeper->kept[i].name = channel->name;
            keeper->kept[i].time = channel->time;
        } else {
            keeper->kept[i].name = 0;
            keeper->kept[i].time = GUEST_U32(GAME_FLOAT_1_VA);
        }
        guest_thiscall(KEPT_CLIP_START_VA, keeper->animator, 5, nothing);
    }
}

static void clip_keeper_take_up(const ClipKeeper *keeper)
{
    if (!keeper->animator)
        return;
    for (uint32_t i = 0; i < KEPT_CHANNELS; i++) {
        if (!keeper->kept[i].name)
            continue;
        const uint32_t key = GUEST(const KindRecord, GUEST(const KeptInstance, keeper->instance)->kind)->key;
        const uint32_t number = guest_thiscall(KEPT_CLIP_KIND_VA, GUEST_U32(ANIM_TABLE_PTR_VA), 1, &key);
        const uint32_t wanted[2] = { number, keeper->kept[i].name };
        const uint32_t clip = guest_thiscall(KEPT_CLIP_FIND_VA, GUEST_U32(ANIM_TABLE_PTR_VA), 2, wanted);
        if (!clip)
            continue;
        const uint32_t start[5] = { clip, keeper->kept[i].name, i, 0, 0 };
        guest_thiscall(KEPT_CLIP_START_VA, keeper->animator, 5, start);
        GUEST(KeptChannel, keeper->animator)[i].time = keeper->kept[i].time;
    }
}

/* both: thiscall, no arguments; plain ret; no result; four saved registers. Starting a clip writes in
 * too many places to list: animation_writes_decline. */
void animation_glue_clip_keeper_put_away(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    clip_keeper_put_away(GUEST(ClipKeeper, g_ecx));
    g_esp = entry;
    guest_return(0);
}

void animation_glue_clip_keeper_take_up(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    clip_keeper_take_up(GUEST(const ClipKeeper, g_ecx));
    g_esp = entry;
    guest_return(0);
}

int animation_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x000FA2E0: the callback a thing with clips gives its animator (0x000FAF48): what happens in a clip is
 * passed to the listener's slot +0x14. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t clip_event; } ClipListenerClass;    /* +0x14  (event) */
_Static_assert(offsetof(ClipListenerClass, clip_event) == 0x14, "ClipListenerClass layout");

static void clip_event_pass(uint32_t event, uint32_t listener)
{
    guest_thiscall(GUEST(const ClipListenerClass, GUEST_U32(listener))->clip_event, listener, 1, &event);
}

/* registers: the event, the listener; plain ret; the animator reads no result. The listener does as it
 * likes: animation_writes_decline. */
void animation_glue_clip_event_pass(void)
{
    clip_event_pass(g_ecx, g_edx);
    guest_return(0);
}


/* 0x0001A920: the same speed in the world: turned about the vertical by the way the owner faces, plus a quarter
 * turn. A clip with something at +0x20 uses the heading kept for it, any other asks the owner. Where the
 * channel plays nothing with a root track, the zero vector. */
#define CHANNEL_ROOT_SPEED_VA     0x0001A730u  /* thiscall on the animator: (out, channel number) */
#define TURN_FROM_AXIS_ANGLE_VA   0x000D55D0u  /* registers: out, axis; (angle) */
#define SPEED_TURN_VA             0x000D5D30u  /* registers: out, v; (quaternion) */
#define QUARTER_TURN_VA           0x00244D2Cu
typedef struct {
    uint32_t owner;
    uint8_t  unknown_0x04[8];
    uint32_t model;              /* +0x0C */
    uint8_t  unknown_0x10[0x30];
    float    heading;            /* +0x40 */
} ClipWalker;
typedef struct { uint8_t unknown_0x00[8]; uint32_t animator; } WalkerModel;                /* +0x08 */
typedef struct { uint8_t unknown_0x00[8]; uint32_t heading; } WalkerOwnerVtable;           /* +0x08: () -> float */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t keeps_heading; } HeadedClip;         /* +0x20 */
typedef struct { SpeedCopy speed; float axis[3], turn[4]; } WorldSpeedFrame;
_Static_assert(offsetof(ClipWalker, heading) == 0x40, "ClipWalker layout");
_Static_assert(offsetof(HeadedClip, keeps_heading) == 0x20, "HeadedClip layout");
_Static_assert(sizeof(WorldSpeedFrame) == 0x28, "WorldSpeedFrame size");

static uint32_t walker_clip(const ClipWalker *walker, uint32_t channel)
{
    const uint32_t animator = GUEST(const WalkerModel, walker->model)->animator;
    return animator ? GUEST(const ClipChannel, animator)[channel].clip : 0;
}

static double walker_heading(const ClipWalker *walker, uint32_t clip)
{
    if (clip && GUEST(const HeadedClip, clip)->keeps_heading)
        return walker->heading;
    guest_thiscall(GUEST(const WalkerOwnerVtable, GUEST_U32(walker->owner))->heading, walker->owner, 0, NULL);
    return guest_pop_st0();
}

static void channel_world_speed(uint32_t walker_va, uint32_t out, uint32_t channel, uint32_t frame_va)
{
    const ClipWalker *walker = GUEST(const ClipWalker, walker_va);
    WorldSpeedFrame *frame = GUEST(WorldSpeedFrame, frame_va);
    const uint32_t axis = frame_va + (uint32_t)offsetof(WorldSpeedFrame, axis);
    const uint32_t turn = frame_va + (uint32_t)offsetof(WorldSpeedFrame, turn);
    const uint32_t arguments[2] = { frame_va, channel }, clip = walker_clip(walker, channel);
    const SpeedCopy *from = GUEST(const SpeedCopy, VEC3_ZERO_VA);
    uint32_t angle_bits;

    if (clip && GUEST(const RootedClip, clip)->root.count) {
        guest_thiscall(CHANNEL_ROOT_SPEED_VA, GUEST(const WalkerModel, walker->model)->animator, 2, arguments);
        const float angle = (float)x87_add(*GUEST(const float, QUARTER_TURN_VA), walker_heading(walker, walker_clip(walker, channel)));
        memcpy(&angle_bits, &angle, sizeof angle_bits);
        frame->axis[0] = 0.0f;
        frame->axis[1] = 0.0f;
        frame->axis[2] = 1.0f;
        guest_call(TURN_FROM_AXIS_ANGLE_VA, turn, axis, 1, &angle_bits);
        guest_call(SPEED_TURN_VA, frame_va, frame_va, 1, &turn);
        from = &frame->speed;
    }
    SpeedCopy *to = GUEST(SpeedCopy, out);
    to->x = x87_float_copy(from->x);
    to->y = from->y;
    to->z = from->z;
}

/* thiscall (out, channel number), ret 8; the speed, the axis and the turn, and two saved registers; the one
 * caller reads no result */
void animation_glue_channel_world_speed(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0), channel = guest_arg(1);
    const uint32_t frame = entry - (uint32_t)sizeof(WorldSpeedFrame);
    g_esp = frame - 8u;
    channel_world_speed(g_ecx, out, channel, frame);
    g_esp = entry;
    guest_return(8);
}

/* The vector. -1 when the owner is asked: its method is not known here. */
int animation_writes_channel_world_speed(GuestRange *out, int max)
{
    const uint32_t clip = walker_clip(GUEST(const ClipWalker, g_ecx), guest_arg(1));
    if (clip && GUEST(const RootedClip, clip)->root.count && !GUEST(const HeadedClip, clip)->keeps_heading)
        return -1;
    return add_write_range(out, max, 0, guest_arg(0), sizeof(SpeedCopy));
}

/* ---- 0x000CC410 (from 0x000CC780): make the clip that leads from what a channel shows now into a new one ----
 *
 * As much room as the new clip has tracks, then for each bone track and each named curve the skin knows a short track from
 * the present value to the clip's (0x000CF670, 0x000CF0F0). Materials that are the body's own go back to what they are at
 * rest at once. */
#define BLEND_TRACKS_DELETE_VA   0x00011D50u /* thiscall (1: the block too, 2: an array); not readable yet */
#define BLEND_TRACKS_ALLOCATE_VA 0x000CC060u /* thiscall (count): track_entries_allocate (arrays.c) */
#define BLEND_TRACKS_MAKE_VA     0x000CF670u /* thiscall (pose, pose at rest, clip's track, time, seconds) */
#define BLEND_CURVE_MAKE_VA      0x000CF0F0u /* the same for a curve */
#define BLEND_SKIN_KIND_VA       0x000CE640u /* thiscall (key): the skin's kind, or -1 */
#define BLEND_BONE_FIND_VA       0x000E17E0u /* thiscall (key): the bone's index in the low half, or -1 */
#define BLEND_FRAME_SET_VA       0x000E5FF0u /* thiscall (0, handle) */
#define BLEND_UV_BUILD_VA        0x000E5970u /* thiscall () */
#define BLEND_HEAP_ALLOC_VA      0x0006B6F0u /* cdecl (bytes) */
#define BLEND_HEAP_FREE_VA       0x0006B710u /* cdecl (block) */
#define MATERIAL_IS_OWN          0x00200000u
enum { DELETE_BLOCK = 1, DELETE_ARRAY = 2 };
typedef struct { uint32_t key; KeyTrack track; } BlendCurveTrack;
typedef struct { int32_t count; BlendCurveTrack curve[]; } BlendCurveBlock;        /* a list's address is that of curve[0] */
typedef struct { float value, unknown_0x04; } BlendCurveTarget;
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t start;              /* +0x0C  seconds (float), handed on as it is */
    uint8_t  unknown_0x10[0x0C];
    uint32_t tracks;             /* +0x1C  TrackEntry[] */
    int32_t  track_count;        /* +0x20 */
    uint8_t  unknown_0x24[8];
    uint32_t curves;             /* +0x2C  BlendCurveTrack[] */
    int32_t  curve_count;        /* +0x30 */
    uint8_t  unknown_0x34[0x14];
    uint32_t seconds;            /* +0x48  how long the blend takes (float) */
} BlendingChannel;
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t offset[2], scale[2], angle;             /* +0x08  of the texture; floats, all copied as they are */
    uint8_t  unknown_0x1C[0x34];
    uint32_t colours[7];         /* +0x50 */
    uint32_t frame;              /* +0x6C  a texture's handle */
    uint8_t  unknown_0x70[0x0C];
    uint32_t flags;              /* +0x7C */
} BlendMaterial;
typedef struct { uint32_t unknown_0x00, key; } KeyedSkin;                                  /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x3004]; uint32_t rest[1]; } SkinsAtRest;            /* +0x3004  SkinTables *[], by kind */
/* The original keeps its counters in the slots of its arguments. */
typedef struct { uint32_t clip, channel, seconds; } BlendArguments;
_Static_assert(sizeof(BlendCurveTrack) == 0x0C && offsetof(BlendCurveBlock, curve) == 4, "BlendCurveTrack layout");
_Static_assert(offsetof(BlendingChannel, tracks) == 0x1C && offsetof(BlendingChannel, curves) == 0x2C, "BlendingChannel layout");
_Static_assert(offsetof(BlendingChannel, seconds) == 0x48, "BlendingChannel layout");
_Static_assert(offsetof(BlendMaterial, colours) == 0x50 && offsetof(BlendMaterial, frame) == 0x6C, "BlendMaterial layout");
_Static_assert(offsetof(BlendMaterial, flags) == 0x7C, "BlendMaterial layout");
_Static_assert(offsetof(SkinsAtRest, rest) == 0x3004, "SkinsAtRest layout");

static void blend_tracks_room(uint32_t channel_va, uint32_t count)
{
    static const uint32_t k_all = DELETE_BLOCK | DELETE_ARRAY;
    BlendingChannel *channel = GUEST(BlendingChannel, channel_va);
    if ((int32_t)count == channel->track_count)
        return;
    if (channel->tracks)
        guest_thiscall(BLEND_TRACKS_DELETE_VA, channel->tracks, 1, &k_all);
    channel->tracks = 0;
    channel->track_count = 0;
    guest_thiscall(BLEND_TRACKS_ALLOCATE_VA, channel_va + (uint32_t)offsetof(BlendingChannel, tracks), 1, &count);
}

/* the curves' keys last to first, then the block they are in */
static void blend_curves_free(uint32_t curves_va, BlendArguments *slots)
{
    const uint32_t block_va = curves_va - (uint32_t)offsetof(BlendCurveBlock, curve);
    BlendCurveBlock *block = GUEST(BlendCurveBlock, block_va);
    const int32_t count = block->count;
    for (int32_t i = count - 1; i >= 0; i--) {
        const uint32_t keys = block->curve[i].track.keys_va;
        if (keys)
            guest_call(BLEND_HEAP_FREE_VA, 0, 0, 1, &keys);
        block->curve[i].track.keys_va = 0;
        block->curve[i].track.count = 0;
        slots->clip = (uint32_t)i;
    }
    slots->channel = block_va;
    guest_call(BLEND_HEAP_FREE_VA, 0, 0, 1, &block_va);
}

static void blend_curves_room(BlendingChannel *channel, int32_t count, BlendArguments *slots)
{
    if (count == channel->curve_count)
        return;
    if (channel->curves)
        blend_curves_free(channel->curves, slots);
    const uint32_t bytes = (uint32_t)count * (uint32_t)sizeof(BlendCurveTrack) + (uint32_t)sizeof(BlendCurveBlock);
    channel->curves = 0;
    channel->curve_count = 0;
    const uint32_t block_va = guest_call(BLEND_HEAP_ALLOC_VA, 0, 0, 1, &bytes);
    if (block_va) {
        BlendCurveBlock *block = GUEST(BlendCurveBlock, block_va);
        block->count = count;
        for (int32_t i = 0; i < count; i++)
            block->curve[i].track = (KeyTrack){ 0, 0 };
    }
    channel->curves = block_va ? block_va + (uint32_t)offsetof(BlendCurveBlock, curve) : 0;
    channel->curve_count = count;
}

static void blend_bone_make(const Animator *animator, const AnimClip *clip, const SkinTables *rest, const BlendingChannel *channel,
                            int32_t i, uint32_t seconds)
{
    const uint32_t at = (uint32_t)i * (uint32_t)sizeof(TrackEntry), key = GUEST(const TrackEntry, clip->tracks + at)->bone_key;
    const int32_t bone = (int16_t)guest_thiscall(BLEND_BONE_FIND_VA, animator->skin, 1, &key);
    GUEST(TrackEntry, channel->tracks + at)->bone_key = GUEST(const TrackEntry, clip->tracks + at)->bone_key;
    const SkinTables *skin = GUEST(const SkinTables, animator->skin);
    if (bone < 0 || bone >= skin->bone_count)
        return;
    const uint32_t pose = (uint32_t)bone * (uint32_t)sizeof(BoneRecord);
    const uint32_t make[5] = { skin->bones + pose, rest->bones + pose, clip->tracks + at, channel->start, seconds };
    guest_thiscall(BLEND_TRACKS_MAKE_VA, channel->tracks + at, 5, make);
}

static void blend_curve_target_make(const Animator *animator, const AnimClip *clip, const SkinTables *rest,
                                    const BlendingChannel *channel, int32_t i, uint32_t seconds)
{
    const uint32_t at = (uint32_t)i * (uint32_t)sizeof(BlendCurveTrack);
    const uint32_t key = GUEST(const BlendCurveTrack, clip->curve_tracks + at)->key;
    const int32_t target = (int16_t)guest_thiscall(CURVE_TARGET_INDEX_VA, animator->skin, 1, &key);
    GUEST(BlendCurveTrack, channel->curves + at)->key = GUEST(const BlendCurveTrack, clip->curve_tracks + at)->key;
    const SkinTables *skin = GUEST(const SkinTables, animator->skin);
    if (target < 0 || target >= skin->curve_target_count)
        return;
    const uint32_t value = (uint32_t)target * (uint32_t)sizeof(BlendCurveTarget);
    const uint32_t make[5] = { skin->curve_targets + value, rest->curve_targets + value, clip->curve_tracks + at, channel->start, seconds };
    guest_thiscall(BLEND_CURVE_MAKE_VA, channel->curves + at, 5, make);
}

static void own_material_rest(uint32_t material_va, const BlendMaterial *rest)
{
    BlendMaterial *material = GUEST(BlendMaterial, material_va);
    if (!(material->flags & MATERIAL_IS_OWN))
        return;
    memcpy(material->colours, rest->colours, sizeof material->colours);
    const uint32_t frame[2] = { 0, rest->frame };
    guest_thiscall(BLEND_FRAME_SET_VA, material_va, 2, frame);
    memcpy(material->scale, rest->scale, sizeof material->scale);
    memcpy(material->offset, rest->offset, sizeof material->offset);
    material->angle = rest->angle;
    guest_thiscall(BLEND_UV_BUILD_VA, material_va, 0, NULL);
}

static void channel_blend_make(const Animator *animator, uint32_t clip_va, uint32_t channel_va, uint32_t seconds, BlendArguments *slots)
{
    const AnimClip *clip = GUEST(const AnimClip, clip_va);
    BlendingChannel *channel = GUEST(BlendingChannel, channel_va);
    const uint32_t kind = guest_thiscall(BLEND_SKIN_KIND_VA, GUEST_U32(COLLECT_SINK_PTR_VA), 1, &GUEST(const KeyedSkin, animator->skin)->key);
    const SkinTables *rest = GUEST(const SkinTables, GUEST(const SkinsAtRest, GUEST_U32(COLLECT_SINK_PTR_VA))->rest[(int32_t)kind]);

    const int32_t tracks = clip->track_count;
    blend_tracks_room(channel_va, (uint32_t)tracks);
    for (int32_t i = 0; i < tracks; i++)
        blend_bone_make(animator, clip, rest, channel, i, seconds);

    const int32_t materials = GUEST(const SkinTables, animator->skin)->material_count;
    slots->channel = (uint32_t)materials;
    for (int32_t i = 0; i < materials; i++) {
        const uint32_t acquire[2] = { (uint32_t)i, 0 };
        const uint32_t material = guest_thiscall(MATERIAL_ACQUIRE_VA, animator->skin, 2, acquire);
        own_material_rest(material, GUEST(const BlendMaterial, GUEST(const uint32_t, rest->materials)[i]));
    }

    const int32_t curves = clip->curve_track_count;
    blend_curves_room(channel, curves, slots);
    for (int32_t i = 0; i < curves; i++) {
        blend_curve_target_make(animator, clip, rest, channel, i, seconds);
        slots->clip = (uint32_t)(curves - 1 - i);
    }
    channel->seconds = seconds;
}

/* thiscall (clip, channel, seconds); ret 12; three words of locals and four saved registers; no result read. Any number of
 * blocks: animation_writes_decline. */
void animation_glue_channel_blend_make(void)
{
    const uint32_t entry = g_esp, clip = guest_arg(0), channel = guest_arg(1), seconds = guest_arg(2);
    g_esp = entry - 0x1Cu;
    channel_blend_make(GUEST(const Animator, g_ecx), clip, channel, seconds, GUEST(BlendArguments, entry + 4u));
    g_esp = entry;
    guest_return(12);
}


/* ---------------------------------------------------------------- the events in an object's clips */

/* 0x00108B90: what the animator calls for an event of a clip that plays on an object (0x00108EA0 sets it as the
 * callback, with the object). The event's kind says what it does:
 *  - nodes of the object are shown or hidden: the one the event names, or all with a key;
 *  - a message is put off for the object: the start or the end of an effect, a plain one, or a switch;
 *  - a sound cue is played, or a voice taken and a cue played from it.
 * Messages come from an arena; without room for the message itself an effect's is written at address 0 (kept). */
#define CLIP_EVENT_NODE_SHOW     0x55B18329u  /* our names, but for Hide */
#define CLIP_EVENT_NODE_HIDE     0x2769C38Au  /* "Hide" */
#define CLIP_EVENT_KEY_SHOW      0x1AC01C35u
#define CLIP_EVENT_KEY_HIDE      0x4851B47Fu
#define CLIP_EVENT_EFFECT        0xCEE59BD2u
#define CLIP_EVENT_EFFECT_ENDS   0x6273E4D4u
#define CLIP_EVENT_EFFECT_OTHER  0x82A742DCu
#define CLIP_EVENT_PLAIN         0x96AE7AC4u
#define CLIP_EVENT_SWITCH        0xCC643636u
#define CLIP_EVENT_VOICE_STOP    0xC7B09AFFu
#define CLIP_EVENT_VOICE_CUE     0xE75AA71Fu
#define CLIP_EVENT_CUE           0xD890A634u
#define CLIP_NAME_END            0xB2C53B91u  /* "End" */
#define CLIP_NAME_OFF            0x3C7B7E9Bu  /* "Off" */
#define CLIP_NAME_DISABLE        0x80FFE965u  /* "Disable" */

#define CLIP_WORLD_VA            0x00286768u
#define CLIP_MESSAGE_ALLOC_VA    0x00111470u  /* both: bytes in ecx -> the block, or 0 */
#define CLIP_REFERENCE_ALLOC_VA  0x001114D0u
#define CLIP_REFERENCE_MAKE_VA   0x001114A0u  /* thiscall (for whom, message) -> this */
#define CLIP_MESSAGE_POST_VA     0x000C7E80u  /* thiscall on the world (reference): does nothing in this build */
#define CLIP_PLAIN_MAKE_VA       0x00107790u  /* thiscall (name) -> this */
#define CLIP_SWITCH_MAKE_VA      0x001077B0u  /* thiscall (on, name) -> this */
#define CLIP_MESSAGE_MAKE_VA     0x00111440u  /* thiscall (kind) -> this */
#define CLIP_CUE_PLAY_VA         0x00108960u  /* thiscall on the object (cue, level) */
#define CLIP_VOICE_CUE_VA        0x001089F0u  /* thiscall on the object (voice, cue) */
#define CLIP_VOICE_STOP_VA       0x000CFCE0u  /* thiscall on the voice: flags_46_update */
#define CLIP_EFFECT_VTABLE       0x00229C38u
#define CLIP_LEVEL_FULL          0x3F800000u  /* 1.0f */
enum { CLIP_NODE_HIDDEN = 0x20 };

typedef struct {
    uint32_t kind;               /* +0x00  CLIP_EVENT_... */
    uint32_t name;               /* +0x04 */
    uint32_t words[3];           /* +0x08 */
    uint32_t word_0x14;
    uint8_t  unknown_0x18[4];
    uint32_t node;               /* +0x1C  ClipEventNode * */
    uint8_t  unknown_0x20[4];
    int16_t  half_0x24;
    int16_t  half_0x26;          /* +0x26  anything here: no sound */
    uint32_t word_0x28;
} ClipEvent;
_Static_assert(offsetof(ClipEvent, node) == 0x1C, "ClipEvent layout");
_Static_assert(offsetof(ClipEvent, half_0x26) == 0x26, "ClipEvent layout");
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t subject;            /* +0x0C  for whom its messages are */
    uint8_t  unknown_0x10[8];
    int32_t  nodes;              /* +0x18 */
    uint32_t unknown_0x1C;
    uint32_t node;               /* +0x20  ClipEventNode *[nodes] */
} ClipEventObject;
_Static_assert(offsetof(ClipEventObject, nodes) == 0x18, "ClipEventObject layout");
_Static_assert(offsetof(ClipEventObject, node) == 0x20, "ClipEventObject layout");
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t drawn; uint8_t unknown_0x1C[0x10]; uint32_t flags; } ClipEventNode;
_Static_assert(offsetof(ClipEventNode, flags) == 0x2C, "ClipEventNode layout");
typedef struct { uint32_t unknown_0x00, key; } ClipEventDrawn;
typedef struct {
    uint32_t vtable;
    uint32_t base_0x04;
    uint32_t event;              /* +0x08  the event's kind */
    int32_t  half_0x24;          /* +0x0C */
    uint32_t name;               /* +0x10 */
    uint32_t word_0x28, word_0x14;
    int32_t  half_0x26;          /* +0x1C */
    uint32_t words[3];           /* +0x20 */
    uint32_t object;             /* +0x2C */
    uint32_t node;               /* +0x30 */
} ClipEffectMessage;
_Static_assert(sizeof(ClipEffectMessage) == 0x34, "ClipEffectMessage size");
typedef struct { uint8_t unknown_0x0000[0x3050]; uint32_t screen; } ClipWorld;                  /* +0x3050 */
typedef struct { uint8_t unknown_0x00[0x6C]; uint32_t voice[1]; uint32_t voice_sound; } ClipScreen;    /* +0x6C, +0x70 */
_Static_assert(offsetof(ClipWorld, screen) == 0x3050, "ClipWorld layout");
_Static_assert(offsetof(ClipScreen, voice_sound) == 0x70, "ClipScreen layout");
enum { CLIP_REFERENCE_BYTES = 0x0C, CLIP_PLAIN_BYTES = 0x0C, CLIP_SWITCH_BYTES = 0x10 };

static uint32_t clip_event_alloc(uint32_t alloc_va, uint32_t bytes) { return guest_thiscall(alloc_va, bytes, 0, NULL); }

static void clip_message_post(uint32_t subject, uint32_t message)
{
    const uint32_t make[2] = { subject, message };
    uint32_t reference = clip_event_alloc(CLIP_REFERENCE_ALLOC_VA, CLIP_REFERENCE_BYTES);
    if (reference)
        reference = guest_thiscall(CLIP_REFERENCE_MAKE_VA, reference, 2, make);
    guest_thiscall(CLIP_MESSAGE_POST_VA, GUEST_U32(CLIP_WORLD_VA), 1, &reference);
}

static void clip_event_nodes_switch(const ClipEvent *event, const ClipEventObject *object)
{
    const uint32_t key = event->name;
    for (int32_t i = 0; i < object->nodes; i++) {
        ClipEventNode *node = GUEST(ClipEventNode, GUEST(const uint32_t, object->node)[i]);
        if (GUEST(const ClipEventDrawn, node->drawn)->key != key)
            continue;
        if (event->kind == CLIP_EVENT_KEY_SHOW)
            node->flags &= ~(uint32_t)CLIP_NODE_HIDDEN;
        else
            node->flags |= CLIP_NODE_HIDDEN;
    }
}

static void clip_event_effect(const ClipEvent *event, uint32_t object_va, uint32_t name)
{
    static const uint32_t kind = CLIP_EVENT_EFFECT;
    const uint32_t subject = object_va ? GUEST(const ClipEventObject, object_va)->subject : 0;
    if (!subject)
        return;
    const uint32_t message_va = clip_event_alloc(CLIP_MESSAGE_ALLOC_VA, sizeof(ClipEffectMessage));
    ClipEffectMessage *message = GUEST(ClipEffectMessage, message_va);
    if (message_va) {
        guest_thiscall(CLIP_MESSAGE_MAKE_VA, message_va, 1, &kind);
        message->vtable = CLIP_EFFECT_VTABLE;
    }
    message->event = event->kind;
    message->half_0x24 = event->half_0x24;
    message->name = name;
    message->word_0x28 = event->word_0x28;
    message->word_0x14 = event->word_0x14;
    message->half_0x26 = event->half_0x26;
    for (int i = 0; i < 3; i++)
        message->words[i] = event->words[i];
    message->object = object_va;
    message->node = event->node;
    clip_message_post(subject, message_va);
}

static void clip_event_plain(const ClipEvent *event, uint32_t object_va)
{
    const uint32_t subject = object_va ? GUEST(const ClipEventObject, object_va)->subject : 0, name = event->name;
    if (!subject)
        return;
    uint32_t message = clip_event_alloc(CLIP_MESSAGE_ALLOC_VA, CLIP_PLAIN_BYTES);
    if (message)
        message = guest_thiscall(CLIP_PLAIN_MAKE_VA, message, 1, &name);
    clip_message_post(subject, message);
}

/* `event_va` too: the yes or no is handed over as a word whose other bytes are the event's address (kept) */
static void clip_event_switch(uint32_t event_va, uint32_t object_va)
{
    const ClipEvent *event = GUEST(const ClipEvent, event_va);
    const uint32_t subject = object_va ? GUEST(const ClipEventObject, object_va)->subject : 0;
    if (!subject)
        return;
    const bool on = event->name != CLIP_NAME_OFF && event->name != CLIP_NAME_DISABLE && event->name != 0;
    const uint32_t make[2] = { (event_va & ~0xFFu) | (on ? 1u : 0u), event->words[0] };
    uint32_t message = clip_event_alloc(CLIP_MESSAGE_ALLOC_VA, CLIP_SWITCH_BYTES);
    if (message)
        message = guest_thiscall(CLIP_SWITCH_MAKE_VA, message, 2, make);
    clip_message_post(subject, message);
}

/* the one voice for what clips say: stopped, if it has a sound; returns it */
static uint32_t clip_voice_stop(void)
{
    const uint32_t screen = GUEST(const ClipWorld, GUEST_U32(CLIP_WORLD_VA))->screen;
    const uint32_t voice = screen + (uint32_t)offsetof(ClipScreen, voice);
    if (GUEST(const ClipScreen, screen)->voice_sound)
        guest_thiscall(CLIP_VOICE_STOP_VA, voice, 0, NULL);
    return voice;
}

static void clip_event_sound(const ClipEvent *event, uint32_t object_va)
{
    if (event->half_0x26)
        return;
    if (event->kind == CLIP_EVENT_VOICE_CUE) {
        const uint32_t from_voice[2] = { clip_voice_stop(), event->name };
        guest_thiscall(CLIP_VOICE_CUE_VA, object_va, 2, from_voice);
    } else {
        const uint32_t cue[2] = { event->name, CLIP_LEVEL_FULL };
        guest_thiscall(CLIP_CUE_PLAY_VA, object_va, 2, cue);
    }
}

static void clip_event_do(uint32_t event_va, uint32_t object_va)
{
    const ClipEvent *event = GUEST(const ClipEvent, event_va);
    switch (event->kind) {
    case CLIP_EVENT_NODE_SHOW:    GUEST(ClipEventNode, event->node)->flags &= ~(uint32_t)CLIP_NODE_HIDDEN; break;
    case CLIP_EVENT_NODE_HIDE:    GUEST(ClipEventNode, event->node)->flags |= CLIP_NODE_HIDDEN; break;
    case CLIP_EVENT_KEY_SHOW:
    case CLIP_EVENT_KEY_HIDE:     clip_event_nodes_switch(event, GUEST(const ClipEventObject, object_va)); break;
    case CLIP_EVENT_EFFECT:
        if (event->name != CLIP_NAME_END && event->name != 0)
            clip_event_effect(event, object_va, event->name);
        break;
    case CLIP_EVENT_EFFECT_ENDS:  clip_event_effect(event, object_va, CLIP_NAME_END); break;
    case CLIP_EVENT_EFFECT_OTHER: clip_event_effect(event, object_va, CLIP_EVENT_EFFECT_OTHER); break;
    case CLIP_EVENT_PLAIN:        clip_event_plain(event, object_va); break;
    case CLIP_EVENT_SWITCH:       clip_event_switch(event_va, object_va); break;
    case CLIP_EVENT_VOICE_STOP:   clip_voice_stop(); break;
    case CLIP_EVENT_VOICE_CUE:
    case CLIP_EVENT_CUE:          clip_event_sound(event, object_va); break;
    default: break;
    }
}

/* registers: the event in ecx, the object in edx; plain ret; a local and four saved registers; the animator reads
 * no result (the calls of the callback, clip_event_pass among them) */
void animation_glue_clip_event_do(void)
{
    const uint32_t entry = g_esp, object = g_edx;
    g_esp = entry - 0x14u;
    clip_event_do(g_ecx, object);
    g_esp = entry;
    guest_return(0);
}

/* ---- A scripted scene's step (0x00111CE0). It waits until the models it needs are there, then the script says
 * when to play; while it plays, its camera tracks move their cameras and the events passed are given to the
 * scene's own methods. ---- */
#define SCENE_MODELS_READY_VA    0x00111C40u  /* thiscall (); al: every model is loaded, or asked for */
#define SCENE_CAMERAS_VA         0x00286788u  /* -> the camera manager */
#define SCENE_CAMERA_FIND_VA     0x001131D0u  /* thiscall (name) -> the camera */
#define SCENE_CAMERA_TRACK_VA    0x0019E4D0u  /* thiscall (from, to, length, lens) */
#define SCENE_NODE_UPDATE_VA     0x000F2850u  /* thiscall () */
#define SCENE_VEC3_ADD_VA        0x000D47B0u  /* registers: onto, what */
#define SCENE_KEYS_PASSED_VA     0x000CED40u  /* thiscall (from, to, length, out, count, from which) */
#define SCENE_CAMERA_SIZE_SCALE  0.75f
enum { SCENE_LOADING = 0, SCENE_LOADED = 1, SCENE_PLAYING = 2, SCENE_OVER = 3 };
enum { SCENE_EVENTS_MOST = 32 };
typedef struct { uint32_t camera, unknown_0x04[4]; } SceneCameraTrack;
_Static_assert(sizeof(SceneCameraTrack) == 0x14, "SceneCameraTrack size");
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t node; } SceneCamera;                    /* +0x10  CameraNode * */
_Static_assert(offsetof(SceneCamera, node) == 0x10, "SceneCamera layout");
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x44];
    uint32_t tracks;             /* +0x48  SceneCameraTrack * */
    int32_t  track_count;        /* +0x4C */
    uint8_t  unknown_0x50[0x10];
    uint32_t events;             /* +0x60  ClipKeyList * */
    uint32_t unknown_0x64;
    float    length;             /* +0x68  seconds */
    float    time;               /* +0x6C */
    uint32_t unknown_0x70;
    uint32_t state;              /* +0x74  SCENE_... */
} ScriptedScene;
_Static_assert(offsetof(ScriptedScene, tracks) == 0x48, "ScriptedScene layout");
_Static_assert(offsetof(ScriptedScene, events) == 0x60, "ScriptedScene layout");
_Static_assert(offsetof(ScriptedScene, state) == 0x74, "ScriptedScene layout");
typedef struct { uint32_t unknown_0x00[2], over, event; } ScriptedSceneClass;                 /* +0x08 (), +0x0C (event) */
typedef struct { int32_t kind; uint32_t words[4], unknown_0x14[4]; uint16_t halves[2], unknown_0x28[2]; } SceneEvent;
_Static_assert(sizeof(SceneEvent) == CLIP_COLLECT_ENTRY_SIZE, "SceneEvent size");
_Static_assert(offsetof(SceneEvent, halves) == 0x24, "SceneEvent layout");
/* the original's locals, from its lowest */
typedef struct {
    int32_t    event_count;
    uint32_t   unknown_0x04, unknown_0x08;
    ViewVec3   target;           /* +0x0C */
    SceneEvent events[SCENE_EVENTS_MOST];                                                      /* +0x18 */
} SceneLocals;
_Static_assert(sizeof(SceneLocals) == 0x598, "SceneLocals size");

/* A camera looks along its node's second axis. */
static void scene_camera_step(uint32_t track_va, const ScriptedScene *scene, float from, uint32_t target_va)
{
    const uint32_t name = GUEST(const SceneCameraTrack, track_va)->camera;
    const uint32_t camera = guest_thiscall(SCENE_CAMERA_FIND_VA, GUEST_U32(SCENE_CAMERAS_VA), 1, &name);
    CameraLens *lens = GUEST(CameraLens, GUEST(const CameraNode, GUEST(const SceneCamera, camera)->node)->lens);
    lens->size_scale = SCENE_CAMERA_SIZE_SCALE;
    const uint32_t args[4] = { bitsf(from), bitsf(scene->time), bitsf(scene->length),
                               GUEST(const CameraNode, GUEST(const SceneCamera, camera)->node)->lens };
    guest_thiscall(SCENE_CAMERA_TRACK_VA, track_va, 4, args);
    const uint32_t node_va = GUEST(const SceneCamera, camera)->node;
    guest_thiscall(SCENE_NODE_UPDATE_VA, node_va, 0, NULL);
    memcpy(GUEST(ViewVec3, target_va), GUEST(const CameraNode, node_va)->world.m[1], sizeof(ViewVec3));
    guest_call(SCENE_VEC3_ADD_VA, target_va, node_va + (uint32_t)offsetof(CameraNode, world.m[3]), 0, NULL);
    lens->target = *GUEST(const ViewVec3, target_va);
}

static void scene_events_pass(uint32_t scene_va, float from, uint32_t locals_va)
{
    const ScriptedScene *scene = GUEST(const ScriptedScene, scene_va);
    SceneLocals *locals = GUEST(SceneLocals, locals_va);
    const uint32_t events = locals_va + (uint32_t)offsetof(SceneLocals, events);
    for (int i = 0; i < SCENE_EVENTS_MOST; i++) {
        locals->events[i].kind = -1;
        memset(locals->events[i].words, 0, sizeof locals->events[i].words);
        memset(locals->events[i].halves, 0, sizeof locals->events[i].halves);
    }
    locals->event_count = 0;
    const uint32_t args[6] = { bitsf(from), bitsf(scene->time), bitsf(scene->length), events, locals_va, 0 };
    guest_thiscall(SCENE_KEYS_PASSED_VA, scene->events, 6, args);
    for (int32_t i = 0; i < locals->event_count; i++) {
        const uint32_t event = events + (uint32_t)i * (uint32_t)sizeof(SceneEvent);
        guest_thiscall(GUEST(const ScriptedSceneClass, scene->vtable)->event, scene_va, 1, &event);
    }
}

static bool scripted_scene_step(uint32_t scene_va, float seconds, uint32_t locals_va)
{
    ScriptedScene *scene = GUEST(ScriptedScene, scene_va);
    if (scene->state == SCENE_LOADING) {
        if (guest_thiscall(SCENE_MODELS_READY_VA, scene_va, 0, NULL) & 0xFFu)
            scene->state = SCENE_LOADED;
        return true;
    }
    if (scene->state == SCENE_OVER)
        return false;
    if (scene->state != SCENE_PLAYING) {
        guest_thiscall(SCENE_MODELS_READY_VA, scene_va, 0, NULL);
        return true;
    }
    const float from = scene->time;
    const double now = x87_add(seconds, from);
    scene->time = (float)now;
    if (now > (double)scene->length)
        scene->time = scene->length;
    for (int32_t i = 0; i < scene->track_count; i++)
        scene_camera_step(scene->tracks + (uint32_t)i * (uint32_t)sizeof(SceneCameraTrack), scene, from,
                          locals_va + (uint32_t)offsetof(SceneLocals, target));
    scene_events_pass(scene_va, from, locals_va);
    if (scene->length != scene->time)
        return true;
    guest_thiscall(GUEST(const ScriptedSceneClass, scene->vtable)->over, scene_va, 0, NULL);
    return false;
}

/* thiscall, (seconds); ret 4; 0x598 bytes of locals and two saved registers, two more while it plays; its caller
 * reads al: false once the scene is over. Its methods run scripts and start clips: animation_writes_decline. */
void animation_glue_scripted_scene_step(void)
{
    const uint32_t entry = g_esp;
    const float seconds = *GUEST(const float, entry + 4u);
    g_esp = entry - 0x5A8u;
    const bool goes_on = scripted_scene_step(g_ecx, seconds, entry - 0x598u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (goes_on ? 1u : 0u);
    guest_return(4);
}
