/*
 * Locomotion: how the character's walk / jog / run clips are picked and paced.
 *
 * The character's type record (the disc entry of type 0x1D9D48EC named after the
 * skin, loaded as-is: the farm's Crypto is 0xADAE0249) carries two speed-band
 * tables, at +0x2E8 and +0x350. Each band names a clip pair -- channel 0 and
 * channel 1, the bone-disjoint halves of the skeleton -- an alternate pair, the
 * speed the clips were authored at, and the lowest speed the band covers:
 *
 *     +0x2E8 (Crypto, farm)   clip pair            natural   lower
 *       band 0   6D385600 / F17934D0              0.63      0.05
 *       band 1   1BA0A70D / 87E1C5DD              1.00      0.80
 *       band 2   E05C78D3 / 7C1D1A03              2.20      2.50
 *       band 3   95FC5302 / 09BD31D2              6.70      4.30
 *       margin 0.05, count 4
 *
 * speed_band_select (0x000883A0) picks a band for a speed, keeping the current
 * one while the speed stays inside it (with the margin above as hysteresis).
 * locomotion_drive (0x00056DC0) is what the locomotion animation states run: it
 * picks the band from the smoothed horizontal speed (owner+0x2A0, the Blend that
 * message_simulate in movement_owner.c drives toward horiz_speed), asserts the
 * band's pair on channels 0 and 1, and sets channel 0's playback rate to
 * speed / natural speed -- so the feet keep pace with the ground. Channel 1
 * follows channel 0's rate while the two clips' phases agree to within 0.1, and
 * runs up to twice as fast to catch up when they do not. On a band change the
 * new clip starts at the old one's phase fraction, so the stride does not jump.
 */
#include "readable.h"

#include <string.h>

static float fbits(uint32_t u) { float f; memcpy(&f, &u, 4); return f; }
static uint32_t bitsf(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }

/* ---- types ---- */

typedef struct {
    uint32_t clip_ch0;          /* +0x00 channel 0 clip name */
    uint32_t clip_ch1;          /* +0x04 channel 1 clip name */
    uint32_t alt_clip_ch0;      /* +0x08 used when locomotion_uses_alt() */
    uint32_t alt_clip_ch1;      /* +0x0C */
    float    natural_speed;     /* +0x10 the speed the clips play at rate 1 */
    float    lower_speed;       /* +0x14 the band covers [lower, next lower + margin] */
} SpeedBand;
_Static_assert(sizeof(SpeedBand) == 0x18, "SpeedBand size");

typedef struct {
    SpeedBand band[4];          /* +0x00 */
    float     margin;           /* +0x60 hysteresis above the next band's lower */
    int32_t   count;            /* +0x64 */
} SpeedBandTable;
_Static_assert(sizeof(SpeedBandTable) == 0x68, "SpeedBandTable size");

/* the character type record's two tables (+0x2E8, +0x350 = +0x2E8 + 0x68) */
#define RECORD_BANDS          0x2E8u
#define RECORD_BANDS_ALT_SET  0x350u
/* the owner's own copies, used when the animator has a secondary (rider) animator */
#define OWNER_BANDS           0xC8u
#define OWNER_BANDS_ALT_SET   0x130u

/* owner (the locomotion animation state machine's object) */
#define OWNER_USE_ALT_SET     0x2Cu     /* byte: pick the +0x350 / +0x130 table */
#define OWNER_ANIMATED        0x6Cu     /* the animated character */
#define OWNER_BAND            0x1BCu    /* the band last driven; 1000 = none yet */
#define OWNER_BAND_SET        0x290u    /* byte: the USE_ALT_SET it was driven with */
#define OWNER_SPEED           0x2A0u    /* the smoothed horizontal speed */
#define BAND_NONE             1000

/* the animated character */
#define CHAR_RECORD           0x1Cu
#define CHAR_ANIMATOR         0x28u
#define CHAR_SECONDARY        0x2ECu
#define CHAR_HAS_SECONDARY    0x2FCu
#define CHAR_STATE            0x138u

/* callees */
#define FN_SPEED_BAND_SELECT  0x000883A0u   /* this file */
#define FN_USES_ALT           0x00080740u   /* al: the character's alternate set */
#define FN_RESOLVE_CLIP       0x000809D0u   /* (name, 1): the name, or a remapped one */
#define FN_CARRY_OVERRIDE     0x0009D6B0u   /* al: an upper-body override is active */
#define FN_CHANNEL_PHASE      0x00028220u   /* (idx) -> ST0 time / duration */
#define FN_ASSERT_CLIP        0x0007DDE0u   /* (name, name2, idx, f1, f2, force, target) */
#define FN_SET_RATE           0x0007DED0u   /* (rate, idx) */
#define FN_SET_PHASE          0x0007DF20u   /* (phase, idx): time = phase * duration */
#define FN_FABS               0x000D41A0u
#define FN_MIN                0x000144A0u   /* (a, b) -> a if a <= b (or NaN) else b */

/* constants the original reads from .rdata / .data */
#define K(va) (*GUEST(const float, (va)))
#define K_ZERO          0x00225C20u     /* 0.0 */
#define K_ONE           0x00225C28u     /* 1.0 */
#define K_FLT_MAX       0x00225C2Cu
#define K_HALF          0x00225C3Cu     /* 0.5 */
#define K_CATCHUP_GAIN  0x00247D50u     /* 15 */
#define K_CATCHUP_MAX   0x00247D54u     /* 2 */
#define K_PHASE_SLACK   0x00247D58u     /* 0.1 */
#define K_F1_SECONDARY  0x00247618u     /* 0.09 */
#define K_F1_SET_CHANGE 0x0024761Cu     /* 0.1 */
#define K_F1_OVERRIDE   0x0024762Cu     /* 0.09 */
#define K_F1_CH1_OVR    0x00247630u     /* 0.08 */
#define K_F1_DEFAULT    0x00247634u     /* 0.1 */
#define K_F1_CH1        0x00247638u     /* 0.1 */

/* the two override clips FN_CARRY_OVERRIDE puts on channel 1 */
#define CLIP_CARRY       0x47DDB7CDu
#define CLIP_CARRY_ALT   0x5EECB7EAu    /* = CLIP_CARRY + 0x170F001D */

/* band i of the table at `table` (i may be -1: the original reads below the table
 * for band -1 and then discards what it read) */
static const SpeedBand *band_at(uint32_t table, int32_t i)
{
    return GUEST(const SpeedBand, table + (uint32_t)i * (uint32_t)sizeof(SpeedBand));
}

/* ---- 0x000883A0: speed_band_select ---- */

/* thiscall (ecx = the table); (current band, speed); ret 8; eax = the band.
 * Keeps `current` while lower[current] < speed <= lower[current+1] + margin
 * (the last band has no top); otherwise the highest band whose lower is at or
 * below the speed, which is -1 below band 0. NaN keeps the current band.
 * The original parks lower[current]'s bits over its own `current` argument. */
static int32_t speed_band_select(const SpeedBandTable *t, int32_t current, float speed,
                                 uint32_t *current_slot)
{
    float lower = t->band[current].lower_speed;
    double upper = K(K_FLT_MAX);
    *current_slot = bitsf(lower);
    if (current + 1 < t->count)
        upper = x87_add(t->band[current + 1].lower_speed, t->margin);

    uint16_t cc = x87_compare(speed, lower);
    int at_or_below = ((cc & (X87_C0 | X87_C3)) == X87_C0) || ((cc & (X87_C0 | X87_C3)) == X87_C3);
    if (!at_or_below) {
        cc = x87_compare(speed, upper);
        if (cc & (X87_C0 | X87_C3))        /* speed <= upper, or NaN */
            return current;
    }
    for (int32_t i = 0; i < t->count; i++) {
        cc = x87_compare(speed, t->band[i].lower_speed);
        if ((cc & (X87_C0 | X87_C2)) == X87_C0)   /* speed < lower[i] */
            return i - 1;
    }
    return t->count - 1;
}

void locomotion_glue_speed_band_select(void)
{
    uint32_t *slot = GUEST(uint32_t, g_esp + 4u);
    g_eax = (uint32_t)speed_band_select(GUEST(const SpeedBandTable, g_ecx),
                                        (int32_t)guest_arg(0), fbits(guest_arg(1)), slot);
    guest_return(8);
}

int locomotion_writes_speed_band_select(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, 4u);
}

/* ---- 0x00056DC0: locomotion_drive ---- */

static int call_al(uint32_t fn, uint32_t ecx)
{
    return (guest_thiscall(fn, ecx, 0, NULL) & 0xFFu) != 0;
}

static uint32_t resolve_clip(uint32_t ch, uint32_t name)
{
    const uint32_t a[2] = { name, 1 };
    return guest_thiscall(FN_RESOLVE_CLIP, ch, 2, a);
}

static float channel_phase(uint32_t ch_or_secondary, uint32_t idx)
{
    guest_thiscall(FN_CHANNEL_PHASE, ch_or_secondary, 1, &idx);
    return (float)guest_pop_st0();
}

static uint8_t assert_clip(uint32_t ch, uint32_t name, uint32_t name2, uint32_t idx,
                           float f1, float f2, uint32_t force, uint32_t target)
{
    const uint32_t a[7] = { name, name2, idx, bitsf(f1), bitsf(f2), force, target };
    return (uint8_t)guest_thiscall(FN_ASSERT_CLIP, ch, 7, a);
}

static void set_rate(uint32_t ch, uint32_t rate_bits, uint32_t idx)
{
    const uint32_t a[2] = { rate_bits, idx };
    guest_thiscall(FN_SET_RATE, ch, 2, a);
}

/* thiscall (ecx = owner, edx = force channel 0's restart); (channel-1 override
 * clip, drive channel 1); ret 8. */
static void locomotion_drive(uint32_t owner, uint32_t force_ch0, uint32_t ch1_override,
                             uint32_t *slot_override, uint32_t *slot_drive_ch1)
{
    const uint32_t ch = GUEST_U32(owner + OWNER_ANIMATED);
    const uint32_t rec = GUEST_U32(ch + CHAR_RECORD);
    const int secondary = GUEST_U32(ch + CHAR_HAS_SECONDARY) != 0;
    const uint8_t use_alt_set = *GUEST(const uint8_t, owner + OWNER_USE_ALT_SET);
    int32_t current = (int32_t)GUEST_U32(owner + OWNER_BAND);
    float f1_ch0 = K(K_F1_DEFAULT), f1_ch1, start_phase;
    uint32_t name0, name1, second0 = 0, second1 = 0;

    if (current == BAND_NONE)
        current = 0;

    /* 1. the band, from whichever table this character drives */
    uint32_t table;
    if (secondary) {
        table = owner + (use_alt_set ? OWNER_BANDS_ALT_SET : OWNER_BANDS);
        f1_ch0 = K(K_F1_SECONDARY);
    } else {
        table = rec + (use_alt_set ? RECORD_BANDS_ALT_SET : RECORD_BANDS);
    }
    float speed_arg = *GUEST(const float, owner + OWNER_SPEED);
    uint32_t sel_args[2] = { (uint32_t)current, bitsf(speed_arg) };
    int32_t band = (int32_t)guest_thiscall(FN_SPEED_BAND_SELECT, table, 2, sel_args);
    float natural = band_at(table, band)->natural_speed;

    /* 2. the clip names (read even for band -1, as the original does) */
    const int alt = call_al(FN_USES_ALT, ch);
    if (use_alt_set) {
        const SpeedBand *named = band_at(rec + RECORD_BANDS_ALT_SET, band);
        name0 = alt ? named->alt_clip_ch0 : named->clip_ch0;
        name1 = alt ? named->alt_clip_ch1 : named->clip_ch1;
        if (GUEST_U32(ch + CHAR_HAS_SECONDARY)) {
            second0 = band_at(owner + OWNER_BANDS_ALT_SET, band)->clip_ch0;
            second1 = band_at(owner + OWNER_BANDS_ALT_SET, band)->clip_ch1;
        }
    } else {
        const SpeedBand *named = band_at(rec + RECORD_BANDS, band);
        name0 = resolve_clip(ch, alt ? named->alt_clip_ch0 : named->clip_ch0);
        name1 = resolve_clip(ch, alt ? named->alt_clip_ch1 : named->clip_ch1);
        if (GUEST_U32(ch + CHAR_HAS_SECONDARY)) {
            second0 = band_at(owner + OWNER_BANDS, band)->clip_ch0;
            second1 = band_at(owner + OWNER_BANDS, band)->clip_ch1;
        }
    }

    if (band < 0) {
        /* below band 0: only the channel-1 override, if asked for */
        if ((*slot_drive_ch1 & 0xFFu) && ch1_override)
            assert_clip(ch, ch1_override, ch1_override, 1, K(K_F1_CH1), 0.0f, 0, 0);
        return;
    }

    /* 3. a band change within the same set starts the new clip at the old one's
     *    phase; a change of set blends over K_F1_SET_CHANGE from the top */
    const uint32_t anim_of = GUEST_U32(ch + CHAR_HAS_SECONDARY) ? GUEST_U32(ch + CHAR_SECONDARY) : ch;
    start_phase = 0.0f;
    if (use_alt_set != *GUEST(const uint8_t, owner + OWNER_BAND_SET))
        f1_ch0 = K(K_F1_SET_CHANGE);
    else if ((int32_t)GUEST_U32(owner + OWNER_BAND) != BAND_NONE)
        start_phase = channel_phase(anim_of, 0);
    GUEST_U32(owner + OWNER_BAND) = (uint32_t)band;
    *GUEST(uint8_t, owner + OWNER_BAND_SET) = use_alt_set;
    f1_ch1 = K(K_F1_CH1);

    /* 4. an upper-body override replaces channel 1's clip */
    const int override = call_al(FN_CARRY_OVERRIDE, GUEST_U32(ch + CHAR_STATE));
    if (override) {
        uint32_t n = resolve_clip(ch, call_al(FN_USES_ALT, ch) ? CLIP_CARRY_ALT : CLIP_CARRY);
        if (n) {
            name1 = n;
            f1_ch0 = K(K_F1_OVERRIDE);
            f1_ch1 = K(K_F1_CH1_OVR);
        }
    }

    /* 5. channel 0, then (if asked) channel 1 -- restarted with channel 0 so the
     *    two halves start together */
    uint8_t started0 = assert_clip(ch, name0, second0, 0, f1_ch0, start_phase, force_ch0, 0);
    if (!(*slot_drive_ch1 & 0xFFu))
        return;
    uint8_t restart1;
    if (started0 && !override && ch1_override == 0) {
        restart1 = 1;
    } else {
        restart1 = 0;
        if (ch1_override) {
            start_phase = 0.0f;
            name1 = ch1_override;
            second1 = ch1_override;
        }
    }
    *slot_drive_ch1 = (*slot_drive_ch1 & ~0xFFu) | restart1;   /* the byte only */
    assert_clip(ch, name1, second1, 1, f1_ch1, start_phase, *slot_drive_ch1, 0);

    /* 6. channel 0 plays at speed / natural speed (parked over the drive_ch1 slot) */
    float ratio = (float)x87_div(*GUEST(const float, owner + OWNER_SPEED), natural);
    *slot_drive_ch1 = bitsf(ratio);
    set_rate(ch, *slot_drive_ch1, 0);
    if (ch1_override) {
        set_rate(ch, bitsf(K(K_ONE)), 1);
        return;
    }

    /* 7. channel 1 follows, or catches up when the phases have drifted apart */
    float p0 = channel_phase(anim_of, 0);
    *slot_override = bitsf(p0);                              /* scratch over arg 1 */
    uint32_t one = 1;
    guest_thiscall(FN_CHANNEL_PHASE, anim_of, 1, &one);
    double p1 = guest_pop_st0();                              /* still in ST0: no store */
    float diff = (float)x87_sub(p1, fbits(*slot_override));
    guest_call(FN_FABS, ch, 0, 1, (const uint32_t[1]){ bitsf(diff) });   /* reads neither register */
    double d = guest_pop_st0();
    uint16_t cc = x87_compare(d, K(K_HALF));
    if (!(cc & (X87_C0 | X87_C3)))
        d = x87_sub(K(K_ONE), d);                             /* wrap: the short way */
    cc = x87_compare(d, K(K_PHASE_SLACK));
    if ((cc & (X87_C0 | X87_C2)) == X87_C0) {                 /* d < 0.1: in step */
        set_rate(ch, *slot_drive_ch1, 1);
        return;
    }
    cc = x87_compare(d, K(K_CATCHUP_MAX));
    if ((cc & (X87_C0 | X87_C2)) != X87_C0) {                 /* d >= 2 or NaN: snap */
        const uint32_t snap[2] = { *slot_override, 1 };
        guest_thiscall(FN_SET_PHASE, ch, 2, snap);
        set_rate(ch, *slot_drive_ch1, 1);
        return;
    }
    float twice = (float)x87_add(ratio, ratio);
    float gain = (float)x87_mul(x87_mul(K(K_CATCHUP_GAIN), d), ratio);
    const uint32_t mn[2] = { bitsf(gain), bitsf(twice) };
    guest_call(FN_MIN, ch, 0, 2, mn);           /* reads neither register */
    float rate1 = (float)guest_pop_st0();
    set_rate(ch, bitsf(rate1), 1);
}

void locomotion_glue_drive(void)
{
    uint32_t *slot1 = GUEST(uint32_t, g_esp + 4u), *slot2 = GUEST(uint32_t, g_esp + 8u);
    locomotion_drive(g_ecx, g_edx, *slot1, slot1, slot2);
    guest_return(8);
}

/* The writes, when no clip starts: the band and set bytes, the two argument
 * slots, and channels 0 and 1's time/rate words. A call that would start a
 * clip (0x7DDE0 -> 0x108EA0 writes the sampler, the bone records and the
 * scratch list) cannot be declared, and runs as the original alone. */
static uint32_t channel_name(uint32_t ch, uint32_t idx)
{
    uint32_t chans = GUEST_U32(GUEST_U32(ch + CHAR_ANIMATOR) + 8u);
    if (!chans)
        return 0;
    uint32_t c = chans + idx * 0x70u;
    return GUEST_U32(c) ? GUEST_U32(c + 4u) : 0;
}

/* 0x000809D0, read in place. With an equipped object at state+0x58 whose key
 * (+0x3C) is in the type record's remap list (+0x3B8: count, then 0x14-byte entries
 * keyed at +0, their name table at +0xC), the name is looked up in that table
 * (0x0019E6E0, probe_table_find: mask at +0, {key, value} pairs from +4, linear
 * probing) and replaced by the value when found. In the walking capture the list
 * matches and the lookup misses, so the names come back unchanged. */
static uint32_t resolve_clip_pure(uint32_t ch, uint32_t name)
{
    uint32_t held = GUEST_U32(GUEST_U32(ch + CHAR_STATE) + 0x58u);
    if (!held)
        return name;
    uint32_t list = GUEST_U32(GUEST_U32(ch + CHAR_RECORD) + 0x3B8u);
    int32_t count = (int32_t)GUEST_U32(list);
    for (int32_t i = 0; i < count; i++) {
        uint32_t e = list + 4u + (uint32_t)i * 0x14u;
        if (GUEST_U32(e) != GUEST_U32(held + 0x3Cu))
            continue;
        uint32_t t = GUEST_U32(e + 0xCu);
        int32_t mask = (int32_t)GUEST_U32(t);
        if (mask < 0)
            return name;
        uint32_t slot = (uint32_t)mask & name;
        for (int32_t probes = 0; probes <= mask; probes++) {
            uint32_t k = GUEST_U32(t + 4u + slot * 8u);
            if (k == 0)
                return name;
            if (k == name)
                return GUEST_U32(t + 8u + slot * 8u);
            slot = (slot + 1u) & (uint32_t)mask;
        }
        return name;
    }
    return name;
}

static int uses_alt_pure(uint32_t ch)
{
    uint32_t st = GUEST_U32(GUEST_U32(ch + CHAR_STATE) + 0x4Cu);
    return GUEST_U32(ch + CHAR_HAS_SECONDARY) == 0 && st && GUEST_U32(st + 0x2Cu) != 0;
}

int locomotion_writes_drive(GuestRange *out, int max)
{
    const uint32_t owner = g_ecx, ch = GUEST_U32(owner + OWNER_ANIMATED);
    const uint32_t rec = GUEST_U32(ch + CHAR_RECORD), st = GUEST_U32(ch + CHAR_STATE);
    const uint32_t override = guest_arg(0), drive1 = guest_arg(1) & 0xFFu;
    const uint8_t use_alt_set = *GUEST(const uint8_t, owner + OWNER_USE_ALT_SET);
    int32_t current = (int32_t)GUEST_U32(owner + OWNER_BAND);
    int n = 0;

    if (GUEST_U32(ch + CHAR_HAS_SECONDARY) || (g_edx & 0xFFu) || use_alt_set)
        return -1;
    if (current == BAND_NONE)
        current = 0;
    uint32_t scratch;
    const uint32_t table = rec + RECORD_BANDS;
    int32_t band = speed_band_select(GUEST(const SpeedBandTable, table), current,
                                     *GUEST(const float, owner + OWNER_SPEED), &scratch);
    if (band < 0) {
        if (drive1 && override && override != channel_name(ch, 1))
            return -1;
        return 0;
    }
    const int alt = uses_alt_pure(ch);
    const SpeedBand *named = band_at(table, band);
    uint32_t name0 = resolve_clip_pure(ch, alt ? named->alt_clip_ch0 : named->clip_ch0);
    uint32_t name1 = resolve_clip_pure(ch, alt ? named->alt_clip_ch1 : named->clip_ch1);
    {   /* FN_CARRY_OVERRIDE, read in place: any override may change channel 1 */
        for (uint32_t i = 0; i < 2; i++) {
            uint32_t e = GUEST_U32(st + 0x4Cu + 4u * i);
            if (e && *GUEST(const uint8_t, e + 0x34u))
                return -1;
        }
        int32_t cnt = (int32_t)GUEST_U32(st + 0x1D4u);
        uint32_t e = GUEST_U32(st + 0x1DCu) + 8u;
        for (int32_t i = 0; i < cnt; i++, e += 0x14u) {
            uint32_t v = GUEST_U32(e);
            if (v == 0xBBB07510u || v == 0xB89D2457u || v == 0x92389A8Bu)
                return -1;
        }
    }
    if (name0 != channel_name(ch, 0))
        return -1;
    n = add_write_range(out, max, n, owner + OWNER_BAND, 4u);
    n = add_write_range(out, max, n, owner + OWNER_BAND_SET, 1u);
    if (!drive1)
        return n;
    if ((override ? override : name1) != channel_name(ch, 1))
        return -1;
    uint32_t chans = GUEST_U32(GUEST_U32(ch + CHAR_ANIMATOR) + 8u);
    n = add_write_range(out, max, n, g_esp + 4u, 8u);
    if (chans) {
        n = add_write_range(out, max, n, chans + 0x08u, 0xCu);
        n = add_write_range(out, max, n, chans + 0x70u + 0x08u, 0xCu);
    }
    return n;
}
