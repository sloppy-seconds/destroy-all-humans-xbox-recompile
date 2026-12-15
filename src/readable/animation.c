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
 * 0x002745B4 (see timing.c): 512 entries of 0x2C bytes at the object base,
 * with the append counter just past them at +0x2C00 (512 * 0x2C = 0x2C00),
 * reset every frame.
 */
#include "readable.h"
#include "types/animation.h"
#include "types/anim.h"   /* tick_time, SECONDS_PER_TICK_VA */

#include <string.h>

_Static_assert(sizeof(ClipKey) == 0x0C, "ClipKey size");
_Static_assert(sizeof(ClipKeyList) == 0x08, "ClipKeyList size");
_Static_assert(CLIP_COLLECT_ENTRY_SIZE == 0x2C, "collected entry size");
_Static_assert(CLIP_COLLECT_CAPACITY == 512, "collected list capacity");

static float fbits(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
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
                uint8_t *dst = GUEST(uint8_t, scratch + slot * CLIP_COLLECT_ENTRY_SIZE);
                memcpy(dst, GUEST(const uint8_t, k->payload_va + j_slot), 20u);
                *GUEST(float, scratch + slot * CLIP_COLLECT_ENTRY_SIZE + 0x14u) =
                    tick_time(k->tick);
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

