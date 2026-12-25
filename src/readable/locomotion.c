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

#include <stdbool.h>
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

/* ---- what the locomotion owner's states do with a message ----
 *
 * The owner has a machine of states at +0x30 (containers.c, 0x00074A00). Its table at 0x002476F0 has records of
 * {first id, last id, flags, handler}, and each handler is called with the owner in ecx, the message in edx and the
 * place of the answer. The handlers below are those of the states 0x01, 0x16, 0x18, 0x73, 0xA0, 0xB4, 0xFB and
 * 0xFC. What the numbers stand for is read from what the handlers do, so the words beside them are not the game's. */
#define FN_STATE_ASK          0x00074A00u   /* thiscall on the machine: (owner, state, -2) */
#define FN_STATE_SHARED       0x00055CF0u   /* owner, message; (answer): message_55cf0 */
#define FN_FALL_CHECK         0x00050A80u   /* thiscall on the owner: () -> al: asked for a state of the air */
#define FN_CLIPS_START        0x00057C10u   /* owner, clip 0; (clip 1, second 0, second 1, blends, rate, always) */
#define FN_PAIR_80BF0         0x00080BF0u   /* these: thiscall on the character: (first *, second *) -> al */
#define FN_PAIR_80AE0         0x00080AE0u
#define FN_PAIR_80C90         0x00080C90u
#define FN_PAIR_OF_THING      0x00080D90u   /* the same with (first *, second *, thing) */
#define FN_ABILITIES_STOP     0x0009E510u   /* thiscall on what the character holds: ability_holder_stop */
#define FN_CLIP_ON_CHANNEL    0x00052ED0u   /* thiscall on the character: (channel) -> the clip's name */
#define FN_DRIVE              0x00056DC0u   /* locomotion_drive, above */
#define FN_FIRST_ANSWER_FLAG  0x00052F00u   /* thiscall on the owner: flag_4c_8_bit10 */
#define FN_CLIP_SEEK          0x001083B0u   /* thiscall on the animator: (fraction, channel) */
#define FN_CLIP_TABLE         0x00080E50u   /* thiscall on the character: clip_for_state */
#define FN_RANDOM_BELOW       0x000D4290u   /* thiscall on the generator: (n) */
#define FN_RANDOM_IN_RANGE    0x000D4300u   /* thiscall on the generator: (two floats) -> ST0 */
#define RANDOM_STATE          0x00278A58u
#define GAME_OBJECT           0x00286768u
#define AIR_KEEPS_ABILITIES   0x00249788u   /* byte: 1 in the image */
#define K_BLEND_0             0x00247620u   /* 0.16 */
#define K_BLEND_1             0x00247624u   /* 0.23 */
#define K_BLEND_TURN_1        0x00247628u   /* 0.33 */
#define K_LOW_HEIGHT          0x00247644u   /* 0.3 */
#define K_TURNS_A             0x00229E14u   /* these three: 0.0001 */
#define K_TURNS_B             0x00229E90u
#define K_TURNS_C             0x00229EA0u
#define K_FALLS_FAST          0x00229E88u   /* -0.25 */
#define K_RISES               0x00228ED8u   /* 0.25 */
#define K_FALL_NOTED          0x002262E8u   /* -1.0 */
#define K_PI                  0x00229E18u
#define K_TWO_PI              0x00247A58u
#define K_TURN_LEAST          0x00247AF0u   /* 8 degrees */
#define K_TURN_RATE           0x00247A40u   /* 0.5 */
enum {
    MOVER_STAND = 0x14, MOVER_STAND_17 = 0x17, MOVER_STAND_18 = 0x18, MOVER_MOVE = 0x1E, MOVER_MOVE_1F = 0x1F,
    MOVER_MOVE_22 = 0x22, MOVER_MOVE_23 = 0x23, MOVER_RISE = 0xAA, MOVER_FALL = 0xB4, MOVER_LAND = 0xBE,
    MOVER_ABILITY_FB = 0xFB, MOVER_ABILITY_FC = 0xFC, MOVER_ABILITY_FD = 0xFD
};
enum { MOVER_FROM_NOW = -2 };
#define MESSAGE_ENTER         0x9E7EDF34u
#define MESSAGE_EXIT          0x37EC8C25u
#define MESSAGE_ASK_BOTH      0x768FCBA6u   /* may another state come: yes to both questions */
#define MESSAGE_ASK_FIRST     0x2C4F6A80u
#define MESSAGE_STEP          0xC48CFFA4u
#define MESSAGE_CLIP_PROPERTY 0xCEE59BD2u   /* a property that goes with a clip */
#define MESSAGE_976228F7      0x976228F7u   /* these: what sends them is not known */
#define MESSAGE_C530488B      0xC530488Bu
#define MESSAGE_D3AF99D1      0xD3AF99D1u
#define PROPERTY_CLIP_ENDS    0xB2C53B91u
#define SURFACE_NO_TURN_CLIPS 0xE3A1E4A7u

typedef struct {
    uint32_t vtable;                /* +0x000  MoverVtable * */
    uint8_t  unknown_0x004[0x10];
    float    turning;               /* +0x014 */
    uint8_t  unknown_0x018[8];
    float    height;                /* +0x020  above the ground, it seems */
    uint8_t  unknown_0x024[9];
    uint8_t  is_entered;            /* +0x02D */
    uint8_t  unknown_0x02E[2];
    uint8_t  states[0x3C];          /* +0x030  the machine */
    uint32_t character;             /* +0x06C  MovedOne * */
    uint8_t  unknown_0x070[0x18];
    uint32_t movement;              /* +0x088  asked in slot +0x94 */
    uint8_t  unknown_0x08C[0x12C];
    float    next_idle;             /* +0x1B8  when a standing clip may change */
    uint8_t  unknown_0x1BC[8];
    float    fall_speed, fall_speed_before;          /* +0x1C4, +0x1C8 */
    uint8_t  unknown_0x1CC[0x78];
    float    turn_angle;            /* +0x244 */
    uint8_t  unknown_0x248[0x46];
    uint8_t  one_standing_clip;     /* +0x28E */
    uint8_t  holds_still;           /* +0x28F */
    uint8_t  unknown_0x290[8];
    uint32_t thing;                 /* +0x298  whose clips the state 0x73 plays */
    uint32_t unknown_0x29C;
    float    speed;                 /* +0x2A0 */
} Mover;
_Static_assert(offsetof(Mover, turning) == 0x14 && offsetof(Mover, height) == 0x20, "Mover layout");
_Static_assert(offsetof(Mover, is_entered) == 0x2D && offsetof(Mover, states) == 0x30, "Mover layout");
_Static_assert(offsetof(Mover, character) == OWNER_ANIMATED && offsetof(Mover, movement) == 0x88, "Mover layout");
_Static_assert(offsetof(Mover, next_idle) == 0x1B8 && offsetof(Mover, fall_speed) == 0x1C4, "Mover layout");
_Static_assert(offsetof(Mover, turn_angle) == 0x244 && offsetof(Mover, holds_still) == 0x28F, "Mover layout");
_Static_assert(offsetof(Mover, thing) == 0x298 && offsetof(Mover, speed) == OWNER_SPEED, "Mover layout");
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t velocity; } MoverVtable;             /* +0x1C: (vec3 out) */
typedef struct { uint8_t unknown_0x00[0x94]; uint32_t is_used; } MovementUseVtable;        /* +0x94: () -> al */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t on_ground; } MovedBodyVtable;        /* +0x38: (1, 1) */
_Static_assert(offsetof(MoverVtable, velocity) == 0x1C, "MoverVtable layout");
_Static_assert(offsetof(MovementUseVtable, is_used) == 0x94, "MovementUseVtable layout");
_Static_assert(offsetof(MovedBodyVtable, on_ground) == 0x38, "MovedBodyVtable layout");
typedef struct {
    uint8_t  unknown_0x000[0x1C];
    uint32_t type;                  /* +0x01C  MovedType * */
    uint8_t  unknown_0x020[8];
    uint32_t animator;              /* +0x028 */
    uint8_t  unknown_0x02C[0x94];
    uint32_t body;                  /* +0x0C0  an interface: its vtable */
    uint8_t  unknown_0x0C4[0x70];
    uint32_t surface;               /* +0x134  TurnSurface * */
    uint32_t holds;                 /* +0x138  HeldThings * */
    uint8_t  unknown_0x13C[5];
    uint8_t  flag_0x141;            /* +0x141 */
    uint8_t  unknown_0x142[0x1AA];
    uint32_t rider;                 /* +0x2EC  another MovedOne */
    uint8_t  unknown_0x2F0[0x0C];
    uint32_t has_rider;             /* +0x2FC */
} MovedOne;
_Static_assert(offsetof(MovedOne, type) == CHAR_RECORD && offsetof(MovedOne, animator) == CHAR_ANIMATOR, "MovedOne layout");
_Static_assert(offsetof(MovedOne, body) == 0xC0 && offsetof(MovedOne, surface) == 0x134, "MovedOne layout");
_Static_assert(offsetof(MovedOne, holds) == CHAR_STATE && offsetof(MovedOne, flag_0x141) == 0x141, "MovedOne layout");
_Static_assert(offsetof(MovedOne, rider) == CHAR_SECONDARY && offsetof(MovedOne, has_rider) == CHAR_HAS_SECONDARY, "MovedOne layout");
typedef struct {
    uint8_t unknown_0x000[0x228];
    float   landing_height;         /* +0x228 */
    uint8_t unknown_0x22C[0x74];
    float   hard_landing_speed;     /* +0x2A0 */
    uint8_t unknown_0x2A4[0x3C];
    float   idle_seconds[2];        /* +0x2E0  the least and the most between two standing clips */
    uint8_t unknown_0x2E8[0x14];
    float   moving_speed;           /* +0x2FC */
    uint8_t unknown_0x300[0x48];
    float   moving_margin;          /* +0x348 */
} MovedType;
_Static_assert(offsetof(MovedType, landing_height) == 0x228 && offsetof(MovedType, hard_landing_speed) == 0x2A0, "MovedType layout");
_Static_assert(offsetof(MovedType, idle_seconds) == 0x2E0 && offsetof(MovedType, moving_speed) == 0x2FC, "MovedType layout");
_Static_assert(offsetof(MovedType, moving_margin) == RECORD_BANDS + offsetof(SpeedBandTable, margin), "MovedType layout");
typedef struct { uint8_t unknown_0x00[0x58]; uint32_t in_hand; } HeldThings;               /* +0x58 */
typedef struct { uint8_t unknown_0x00[0x90]; uint32_t kind; } TurnSurface;                 /* +0x90 -> an id */
typedef struct { int32_t count; struct { uint32_t first, second; } pairs[1]; } StandingClips;
typedef struct { uint8_t unknown_0x00[0x0C]; float seconds; } GameTimes;                   /* +0x0C */
_Static_assert(offsetof(HeldThings, in_hand) == 0x58, "HeldThings layout");
_Static_assert(offsetof(TurnSurface, kind) == 0x90, "TurnSurface layout");
typedef struct {
    uint32_t vtable, id;
    union { uint32_t from; uint8_t is_on; };         /* +0x08  leaving and entering; of D3AF99D1 a byte */
    union { uint32_t to; uint32_t what; };           /* +0x0C */
    uint32_t property;              /* +0x10  from here on of MESSAGE_CLIP_PROPERTY only */
    uint32_t unknown_0x14[2];
    uint32_t channel;               /* +0x1C */
    uint32_t unknown_0x20[3];
    uint32_t animator;              /* +0x2C */
} MoverMessage;
_Static_assert(offsetof(MoverMessage, channel) == 0x1C && offsetof(MoverMessage, animator) == 0x2C, "MoverMessage layout");
typedef struct { uint8_t first, second; } MoverAnswer;

/* What a handler is called with: the owner, the message, where the answer goes. The place on the stack of that last
 * one is where the handlers also have the second name of a pair of clips put. */
typedef struct { uint32_t owner, message, answer_slot; } MoverCall;

static Mover *mover_of(const MoverCall *call) { return GUEST(Mover, call->owner); }
static const MoverMessage *mover_message(const MoverCall *call) { return GUEST(const MoverMessage, call->message); }
static const MovedOne *moved_one(uint32_t owner) { return GUEST(const MovedOne, GUEST(const Mover, owner)->character); }
static const MovedType *moved_type(uint32_t owner) { return GUEST(const MovedType, moved_one(owner)->type); }

static void mover_answer_both(const MoverCall *call)
{
    MoverAnswer *answer = GUEST(MoverAnswer, GUEST_U32(call->answer_slot));
    answer->first = 1;
    answer->second = 1;
}

static void mover_shared(const MoverCall *call)
{
    const uint32_t answer = GUEST_U32(call->answer_slot);
    guest_call(FN_STATE_SHARED, call->owner, call->message, 1, &answer);
}

static void mover_ask(uint32_t owner, uint32_t state)
{
    const uint32_t arguments[3] = { owner, state, (uint32_t)MOVER_FROM_NOW };
    guest_thiscall(FN_STATE_ASK, owner + (uint32_t)offsetof(Mover, states), 3, arguments);
}

typedef struct { uint32_t first, second; } ClipPair;

/* one clip on each channel; the rate is set on them if a clip was started or `always` is given */
static uint32_t mover_clips_start_at(uint32_t owner, ClipPair clips, uint32_t blend_0, uint32_t blend_1, float rate, uint32_t always)
{
    const uint32_t arguments[7] = { clips.second, clips.first, clips.second, blend_0, blend_1, bitsf(rate), always };
    return guest_call(FN_CLIPS_START, owner, clips.first, 7, arguments);
}

static void mover_clips_start(uint32_t owner, ClipPair clips, uint32_t blend_0, uint32_t blend_1)
{
    mover_clips_start_at(owner, clips, blend_0, blend_1, 1.0f, 0);
}

static void mover_clips_start_usual(uint32_t owner, ClipPair clips)
{
    mover_clips_start(owner, clips, GUEST_U32(K_BLEND_0), GUEST_U32(K_BLEND_1));
}

/* have the character name a pair of clips, in two places on the stack; false when it has neither */
static bool mover_pair(uint32_t owner, uint32_t routine, uint32_t first_va, uint32_t second_va)
{
    const uint32_t places[2] = { first_va, second_va };
    return (guest_thiscall(routine, GUEST(const Mover, owner)->character, 2, places) & 0xFFu) != 0;
}

static ClipPair mover_named_pair(uint32_t first_va, uint32_t second_va)
{
    return (ClipPair){ GUEST_U32(first_va), GUEST_U32(second_va) };
}

static bool mover_pair_of_thing(uint32_t owner, uint32_t first_va, uint32_t second_va)
{
    const uint32_t arguments[3] = { first_va, second_va, GUEST(const Mover, owner)->thing };
    return (guest_thiscall(FN_PAIR_OF_THING, GUEST(const Mover, owner)->character, 3, arguments) & 0xFFu) != 0;
}

static uint32_t mover_clip_on(uint32_t owner, uint32_t channel)
{
    return guest_thiscall(FN_CLIP_ON_CHANNEL, GUEST(const Mover, owner)->character, 1, &channel);
}

static double mover_turning(uint32_t owner)
{
    const uint32_t turning = bitsf(GUEST(const Mover, owner)->turning);
    guest_call(FN_FABS, 0, 0, 1, &turning);             /* reads neither register */
    return guest_pop_st0();
}

static bool mover_moves(uint32_t owner, const MovedType *type)
{
    if (x87_add(type->moving_margin, type->moving_speed) < GUEST(const Mover, owner)->speed)
        return true;
    return mover_turning(owner) > K(K_TURNS_A);
}

static bool mover_rests(uint32_t owner, const MovedType *type, uint32_t turns_va)
{
    return GUEST(const Mover, owner)->speed < type->moving_speed && mover_turning(owner) < K(turns_va);
}

static bool mover_falls(uint32_t owner) { return call_al(FN_FALL_CHECK, owner); }
static void mover_abilities_stop(uint32_t holds) { guest_thiscall(FN_ABILITIES_STOP, holds, 0, NULL); }

/* does a clip of the character (of the one it rides with, if there is one) say on channel 0 that it ends? */
static bool mover_clip_ends(const MoverCall *call)
{
    const MoverMessage *message = mover_message(call);
    const MovedOne *one = moved_one(call->owner);
    const uint32_t animator = one->has_rider ? GUEST(const MovedOne, one->rider)->animator : one->animator;
    return message->animator == animator && message->what == 1 && message->channel == 0
        && message->property == PROPERTY_CLIP_ENDS;
}

/* state 0x17 when the character has the pair of clips for it, else 0x18 */
static void mover_ask_stand(uint32_t owner, uint32_t first_va, uint32_t second_va)
{
    mover_ask(owner, mover_pair(owner, FN_PAIR_80BF0, first_va, second_va) ? MOVER_STAND_17 : MOVER_STAND_18);
}

/* 0x00052F20: state 0x16: one pair of clips played once, then on to standing. While it goes on, falling ends it, and
 * so does having nothing in use any more; moving asks for state 0x1F. `locals`: three words of the frame. */
static void mover_once_state_step(const MoverCall *call, uint32_t locals)
{
    const uint32_t owner = call->owner, holds = moved_one(owner)->holds;
    const MovedType *type = moved_type(owner);
    if (mover_falls(owner)) {
        mover_abilities_stop(holds);
        return;
    }
    if (call_al(FN_CARRY_OVERRIDE, moved_one(owner)->holds)) {
        if (mover_moves(owner, type)) {
            mover_ask(owner, MOVER_MOVE_1F);
            return;
        }
        if (mover_clip_on(owner, 0))
            return;
    }
    mover_ask_stand(owner, locals + 8u, call->answer_slot);
}

static void mover_once_state(const MoverCall *call, uint32_t locals)
{
    const uint32_t owner = call->owner;
    switch (mover_message(call)->id) {
    case MESSAGE_976228F7:
        mover_ask_stand(owner, locals, call->answer_slot);
        break;
    case MESSAGE_ASK_BOTH:
        mover_answer_both(call);
        break;
    case MESSAGE_ENTER:
        if (mover_pair(owner, FN_PAIR_80AE0, locals, call->answer_slot))
            mover_clips_start(owner, mover_named_pair(locals, call->answer_slot), GUEST_U32(K_F1_OVERRIDE), GUEST_U32(K_F1_CH1_OVR));
        else
            mover_ask_stand(owner, locals + 8u, locals + 4u);
        break;
    case MESSAGE_CLIP_PROPERTY:
        if (mover_clip_ends(call))
            mover_ask_stand(owner, locals + 8u, call->answer_slot);
        break;
    case MESSAGE_STEP:
        mover_once_state_step(call, locals);
        break;
    default:
        mover_shared(call);
        break;
    }
}

/* All of these handlers: the owner in ecx, the message in edx, one argument (the answer), whose slot takes a clip's
 * name on some paths; ret 4; no result. They start clips and change states: movement_owner_writes_decline.
 * Here three words of locals and three saved registers. */
void locomotion_glue_mover_once_state(void)
{
    const uint32_t entry = g_esp;
    const MoverCall call = { g_ecx, g_edx, entry + 4u };
    g_esp = entry - 24u;
    mover_once_state(&call, entry - 12u);
    g_esp = entry;
    guest_return(4);
}

/* What the states 0x18 and 0x73 do each frame: nothing more when falling; ask for `moving` when he moves, and for
 * standing when channel 1 plays nothing any more. */
static void mover_one_clip_step(uint32_t owner, uint32_t moving)
{
    const MovedType *type = moved_type(owner);
    if (mover_falls(owner))
        return;
    if (mover_moves(owner, type))
        mover_ask(owner, moving);
    else if (!mover_clip_on(owner, 1))
        mover_ask(owner, MOVER_STAND);
}

/* 0x00053160: state 0x18: standing with the clips for what is in his hand (0x00080C90), until they end. It lets
 * another state come only while there is something in his hand. */
static void mover_in_hand_state(const MoverCall *call, uint32_t first_va)
{
    const uint32_t owner = call->owner;
    switch (mover_message(call)->id) {
    case MESSAGE_976228F7:
        mover_ask(owner, MOVER_STAND);
        break;
    case MESSAGE_ASK_FIRST:
        if (GUEST(const HeldThings, moved_one(owner)->holds)->in_hand)
            mover_answer_both(call);
        break;
    case MESSAGE_ASK_BOTH:
        mover_answer_both(call);
        break;
    case MESSAGE_ENTER:
        if (mover_pair(owner, FN_PAIR_80C90, first_va, call->answer_slot))
            mover_clips_start_usual(owner, mover_named_pair(first_va, call->answer_slot));
        else
            mover_ask(owner, MOVER_STAND);
        break;
    case MESSAGE_STEP:
        mover_one_clip_step(owner, MOVER_MOVE_22);
        break;
    case MESSAGE_CLIP_PROPERTY:
        if (mover_clip_ends(call))
            mover_ask(owner, MOVER_STAND);
        break;
    default:
        mover_shared(call);
        break;
    }
}

/* as above; one word of locals, two saved registers */
void locomotion_glue_mover_in_hand_state(void)
{
    const uint32_t entry = g_esp;
    const MoverCall call = { g_ecx, g_edx, entry + 4u };
    g_esp = entry - 12u;
    mover_in_hand_state(&call, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000532F0: state 0x73: standing with the clips of a certain thing (+0x298). Between it and its moving fellows
 * 0x23 and 0xFD nothing is started or ended; to any other, what is left of its clip on channel 1 is skipped. */
static bool mover_goes_with_73(uint32_t state) { return state == MOVER_MOVE_23 || state == MOVER_ABILITY_FD; }

static void mover_thing_state_begin(const MoverCall *call, uint32_t first_va)
{
    if (mover_pair_of_thing(call->owner, first_va, call->answer_slot))
        mover_clips_start_usual(call->owner, mover_named_pair(first_va, call->answer_slot));
    else
        mover_ask(call->owner, MOVER_STAND);
}

static void mover_thing_state_end(const MoverCall *call, uint32_t first_va)
{
    const uint32_t to_end[2] = { bitsf(1.0f), 1 };
    if (mover_goes_with_73(mover_message(call)->to))
        return;
    mover_of(call)->holds_still = 0;
    if (mover_pair_of_thing(call->owner, first_va, call->answer_slot)
        && mover_clip_on(call->owner, 1) == GUEST_U32(call->answer_slot))
        guest_thiscall(FN_CLIP_SEEK, moved_one(call->owner)->animator, 2, to_end);
}

static void mover_thing_state(const MoverCall *call, uint32_t first_va)
{
    const uint32_t owner = call->owner;
    switch (mover_message(call)->id) {
    case MESSAGE_EXIT:
        mover_thing_state_end(call, first_va);
        break;
    case MESSAGE_ASK_FIRST: {
        const uint8_t no = call_al(FN_FIRST_ANSWER_FLAG, owner) != 0;
        GUEST(MoverAnswer, GUEST_U32(call->answer_slot))->first = !no;
        break;
    }
    case MESSAGE_ASK_BOTH:
        mover_answer_both(call);
        break;
    case MESSAGE_976228F7:
        mover_ask(owner, MOVER_STAND);
        break;
    case MESSAGE_ENTER:
        if (!mover_goes_with_73(mover_message(call)->from))
            mover_thing_state_begin(call, first_va);
        break;
    case MESSAGE_C530488B:
        mover_thing_state_begin(call, first_va);
        break;
    case MESSAGE_CLIP_PROPERTY:
        if (mover_clip_ends(call)) {
            mover_of(call)->holds_still = 0;
            mover_ask(owner, MOVER_STAND);
        }
        break;
    case MESSAGE_STEP:
        mover_one_clip_step(owner, MOVER_MOVE_23);
        break;
    default:
        mover_shared(call);
        break;
    }
}

/* as above; one word of locals, two saved registers */
void locomotion_glue_mover_thing_state(void)
{
    const uint32_t entry = g_esp;
    const MoverCall call = { g_ecx, g_edx, entry + 4u };
    g_esp = entry - 12u;
    mover_thing_state(&call, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* What the states 0xFB and 0xFC end each frame with: with him at rest the pair of clips just named, otherwise the
 * locomotion clips with the second of the pair on channel 1. */
static void mover_drive_with(uint32_t owner, uint32_t channel_1)
{
    const uint32_t arguments[2] = { channel_1, 1 };
    guest_call(FN_DRIVE, owner, 0, 2, arguments);
}

/* 0x000555D0: state 0xFB: an ability in use, on foot: with the pair 0x00080BF0 names. Falling stops his abilities;
 * D3AF99D1 with its byte set asks for state 0xFC. */
static void mover_ability_state_step(const MoverCall *call, uint32_t first_va)
{
    const uint32_t owner = call->owner, holds = moved_one(owner)->holds;
    const MovedType *type = moved_type(owner);
    if (mover_falls(owner)) {
        mover_abilities_stop(holds);
        return;
    }
    mover_pair(owner, FN_PAIR_80BF0, first_va, call->answer_slot);
    if (mover_rests(owner, type, K_TURNS_B))
        mover_clips_start_usual(owner, mover_named_pair(first_va, call->answer_slot));
    else
        mover_drive_with(owner, GUEST_U32(call->answer_slot));
}

static void mover_ability_state(const MoverCall *call, uint32_t first_va)
{
    switch (mover_message(call)->id) {
    case MESSAGE_ENTER:
    case MESSAGE_EXIT:
        break;
    case MESSAGE_ASK_BOTH:
        mover_answer_both(call);
        break;
    case MESSAGE_976228F7:
    case MESSAGE_STEP:
        mover_ability_state_step(call, first_va);
        break;
    case MESSAGE_D3AF99D1:
        if (mover_message(call)->is_on)
            mover_ask(call->owner, MOVER_ABILITY_FC);
        break;
    default:
        mover_shared(call);
        break;
    }
}

/* as above; one word of locals, three saved registers */
void locomotion_glue_mover_ability_state(void)
{
    const uint32_t entry = g_esp;
    const MoverCall call = { g_ecx, g_edx, entry + 4u };
    g_esp = entry - 16u;
    mover_ability_state(&call, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x00055700: state 0xFC: the same while a thing is active, with the pair 0x00080AE0 names, played once: when it
 * ends, when nothing is active and when channel 0 has no clip it goes back to 0xFB. */
static void mover_ability_once_state_step(const MoverCall *call, uint32_t first_va)
{
    const uint32_t owner = call->owner, holds = moved_one(owner)->holds;
    const MovedType *type = moved_type(owner);
    if (mover_falls(owner)) {
        mover_abilities_stop(holds);
        return;
    }
    mover_pair(owner, FN_PAIR_80AE0, first_va, call->answer_slot);
    if (!call_al(FN_CARRY_OVERRIDE, moved_one(owner)->holds))
        mover_ask(owner, MOVER_ABILITY_FB);
    else if (mover_rests(owner, type, K_TURNS_B))
        mover_clips_start_usual(owner, mover_named_pair(first_va, call->answer_slot));
    else if (!mover_clip_on(owner, 0))
        mover_ask(owner, MOVER_ABILITY_FB);
    else
        mover_drive_with(owner, GUEST_U32(call->answer_slot));
}

static void mover_ability_once_state(const MoverCall *call, uint32_t first_va)
{
    const uint32_t owner = call->owner;
    switch (mover_message(call)->id) {
    case MESSAGE_ASK_BOTH:
        mover_answer_both(call);
        break;
    case MESSAGE_ENTER:
        if (mover_pair(owner, FN_PAIR_80AE0, first_va, call->answer_slot))
            mover_drive_with(owner, GUEST_U32(call->answer_slot));
        else
            mover_ask(owner, MOVER_ABILITY_FB);
        break;
    case MESSAGE_CLIP_PROPERTY:
        if (mover_clip_ends(call))
            mover_ask(owner, MOVER_ABILITY_FB);
        break;
    case MESSAGE_976228F7:
    case MESSAGE_STEP:
        mover_ability_once_state_step(call, first_va);
        break;
    default:
        mover_shared(call);
        break;
    }
}

/* as above; one word of locals, three saved registers */
void locomotion_glue_mover_ability_once_state(void)
{
    const uint32_t entry = g_esp;
    const MoverCall call = { g_ecx, g_edx, entry + 4u };
    g_esp = entry - 16u;
    mover_ability_once_state(&call, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x00055D20: state 0x01, the first: entered, it says so, tells the body and goes on at once: to standing if he is
 * near the ground and at rest, else, unless he falls, to moving. */
static void mover_first_state_enter(uint32_t owner)
{
    static const uint32_t yes[2] = { 1, 1 };
    Mover *mover = GUEST(Mover, owner);
    const MovedType *type = moved_type(owner);
    const uint32_t body = mover->character + (uint32_t)offsetof(MovedOne, body);
    mover->is_entered = 1;
    guest_thiscall(GUEST(const MovedBodyVtable, GUEST_U32(body))->on_ground, body, 2, yes);
    GUEST(MovedOne, mover->character)->flag_0x141 = 1;
    if (mover->height < K(K_LOW_HEIGHT) && mover_rests(owner, type, K_TURNS_C))
        mover_ask(owner, MOVER_STAND);
    else if (!mover_falls(owner))
        mover_ask(owner, MOVER_MOVE);
}

static void mover_first_state(const MoverCall *call)
{
    switch (mover_message(call)->id) {
    case MESSAGE_ENTER:
        mover_first_state_enter(call->owner);
        break;
    case MESSAGE_ASK_FIRST:
    case MESSAGE_ASK_BOTH:
        mover_answer_both(call);
        break;
    case MESSAGE_C530488B:
        mover_of(call)->holds_still = 0;
        break;
    default:
        break;
    }
}

/* as above; two saved registers */
void locomotion_glue_mover_first_state(void)
{
    const uint32_t entry = g_esp;
    const MoverCall call = { g_ecx, g_edx, entry + 4u };
    g_esp = entry - 8u;
    mover_first_state(&call);
    g_esp = entry;
    guest_return(4);
}

/* ---- in the air ---- */

/* the pair for the way he is in the air: [the movement object is in use][the alternate set] */
static ClipPair mover_air_pair(uint32_t owner, const ClipPair used[2], const ClipPair not_used[2])
{
    const uint32_t movement = GUEST(const Mover, owner)->movement;
    const bool in_use = call_al(GUEST(const MovementUseVtable, GUEST_U32(movement))->is_used, movement) != 0;
    const int alternate = call_al(FN_USES_ALT, GUEST(const Mover, owner)->character);
    return (in_use ? used : not_used)[alternate];
}

static const ClipPair k_air_used[2] = { { 0xA653FE1Bu, 0x3A129CCBu }, { 0x5A571652u, 0xC6167482u } };

static void mover_air_enter(uint32_t owner)
{
    if (!*GUEST(const uint8_t, AIR_KEEPS_ABILITIES))
        mover_abilities_stop(moved_one(owner)->holds);
}

/* how fast he goes up, by the owner's own word for its velocity */
static float mover_rising(uint32_t owner, uint32_t velocity_va)
{
    guest_thiscall(GUEST(const MoverVtable, GUEST(const Mover, owner)->vtable)->velocity, owner, 1, &velocity_va);
    return GUEST(const float, velocity_va)[2];
}

/* 0x00054B20: state 0xA0: in the air and neither rising nor falling: faster than a quarter up or down it goes on to
 * that state. The pair is chosen, and the two questions for it asked, whatever the message is (kept). */
static void mover_air_state(const MoverCall *call, uint32_t velocity_va)
{
    static const ClipPair not_used[2] = { { 0xD04C2FFAu, 0x4C0D4D2Au }, { 0xB23D8A43u, 0x2E7CE893u } };
    const uint32_t owner = call->owner, blend = bitsf(0.08f);
    const ClipPair clips = mover_air_pair(owner, k_air_used, not_used);
    switch (mover_message(call)->id) {
    case MESSAGE_ENTER:
        mover_clips_start(owner, clips, blend, blend);
        mover_air_enter(owner);
        break;
    case MESSAGE_STEP: {
        mover_clips_start(owner, clips, blend, blend);
        const float rising = mover_rising(owner, velocity_va);
        if (rising < K(K_FALLS_FAST))
            mover_ask(owner, MOVER_FALL);
        else if (rising < K(K_RISES))
            mover_ask(owner, MOVER_RISE);
        break;
    }
    default:
        mover_shared(call);
        break;
    }
}

/* as above; the velocity is the frame, then two saved registers */
void locomotion_glue_mover_air_state(void)
{
    const uint32_t entry = g_esp;
    const MoverCall call = { g_ecx, g_edx, entry + 4u };
    g_esp = entry - 20u;
    mover_air_state(&call, entry - 12u);
    g_esp = entry;
    guest_return(4);
}

/* 0x00054C60: state 0xB4: falling. The speed is noted while it is above 1, with the one before; close to the ground
 * he lands: below the type's height in any case, below twice that if he falls fast enough. */
static bool mover_lands(const Mover *mover, const MovedType *type)
{
    if (mover->height < type->landing_height)
        return true;
    return x87_add(type->landing_height, type->landing_height) > mover->height
        && -type->hard_landing_speed > mover->fall_speed;
}

static void mover_fall_state(const MoverCall *call, uint32_t velocity_va)
{
    static const ClipPair not_used[2] = { { 0x5411498Cu, 0xC8502B5Cu }, { 0xE3A8BFC8u, 0x7FE9DD18u } };
    const uint32_t owner = call->owner, blend_0 = bitsf(0.04f), blend_1 = bitsf(0.1f);
    const MovedType *type = moved_type(owner);
    Mover *mover = mover_of(call);
    const ClipPair clips = mover_air_pair(owner, k_air_used, not_used);
    switch (mover_message(call)->id) {
    case MESSAGE_ENTER:
        mover_clips_start(owner, clips, blend_0, blend_1);
        mover->fall_speed_before = mover->fall_speed;
        mover->fall_speed = 0.0f;
        mover_air_enter(owner);
        break;
    case MESSAGE_STEP: {
        mover_clips_start(owner, clips, blend_0, blend_1);
        const float rising = mover_rising(owner, velocity_va);
        if (rising < K(K_FALL_NOTED)) {
            mover->fall_speed_before = mover->fall_speed;
            mover->fall_speed = rising;
        }
        if (mover_lands(mover, type))
            mover_ask(owner, MOVER_LAND);
        break;
    }
    default:
        mover_shared(call);
        break;
    }
}

/* as above; the velocity is the frame, then three saved registers */
void locomotion_glue_mover_fall_state(void)
{
    const uint32_t entry = g_esp;
    const MoverCall call = { g_ecx, g_edx, entry + 4u };
    g_esp = entry - 24u;
    mover_fall_state(&call, entry - 12u);
    g_esp = entry;
    guest_return(4);
}

/* ---- standing ---- */

typedef struct { uint8_t unknown_0x00[8]; uint32_t channels; } MovedAnimator;              /* +0x08  PlayedClip * */
typedef struct { uint32_t clip, name; } PlayedClip;                                       /* the start of a channel */
_Static_assert(offsetof(MovedAnimator, channels) == 8, "MovedAnimator layout");

/* the name of the clip on channel 0, or 0 */
static uint32_t mover_playing(uint32_t owner)
{
    const uint32_t channels = GUEST(const MovedAnimator, moved_one(owner)->animator)->channels;
    return channels && GUEST(const PlayedClip, channels)->clip ? GUEST(const PlayedClip, channels)->name : 0;
}

static uint32_t mover_by_set(uint32_t owner, uint32_t usual, uint32_t alternate)
{
    return call_al(FN_USES_ALT, GUEST(const Mover, owner)->character) ? alternate : usual;
}

/* 0x00053540: turn on the spot: when he has more than 8 degrees to turn, and does not stand on the one surface that
 * has none of it, start the clips for that side at a rate that goes with the angle, and return true. Otherwise return
 * false and say whether a turning clip still plays on channel 0. */
static bool mover_turn_clips(uint32_t owner, uint32_t still_turning_va)
{
    const uint32_t left = mover_by_set(owner, 0xBD2C9CD3u, 0x8566B3C2u), left_1 = mover_by_set(owner, 0x216DFE03u, 0x1927D112u);
    const uint32_t right = mover_by_set(owner, 0x60AA5540u, 0xE70D28BDu), right_1 = mover_by_set(owner, 0xFCEB3790u, 0x7B4C4A6Du);
    const uint32_t surface = moved_one(owner)->surface;
    float angle = GUEST(const Mover, owner)->turn_angle;
    if (angle > K(K_PI))
        angle = (float)-x87_sub(K(K_TWO_PI), angle);
    const uint32_t angle_bits = bitsf(angle);
    guest_call(FN_FABS, 0, 0, 1, &angle_bits);          /* reads neither register */
    const double size = guest_pop_st0();
    if (size > K(K_TURN_LEAST) && GUEST_U32(GUEST(const TurnSurface, surface)->kind) != SURFACE_NO_TURN_CLIPS) {
        const ClipPair clips = angle > K(K_ZERO) ? (ClipPair){ left, left_1 } : (ClipPair){ right, right_1 };
        mover_clips_start_at(owner, clips, GUEST_U32(K_BLEND_0), GUEST_U32(K_BLEND_TURN_1),
                             (float)x87_mul(K(K_TURN_RATE), (float)size), 1);
        return true;
    }
    const uint32_t playing = mover_playing(owner);
    *GUEST(uint8_t, still_turning_va) = playing == left || playing == right;
    return false;
}

/* the owner in ecx, where the byte goes in edx, plain ret; al; five words of locals and four saved registers. Clips
 * start: movement_owner_writes_decline, and for the next. */
void locomotion_glue_mover_turn_clips(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 36u;
    g_eax = mover_turn_clips(g_ecx, g_edx) ? 1u : 0u;
    g_esp = entry;
    guest_return(0);
}

/* 0x000536B0: the clips for standing: the first pair of the character's table, or, when others are allowed, its time
 * for a change has come and no clip is given for channel 1, any of the rest; with a new time each time but when it
 * had not come. With `at_once` they do not blend. */
static uint32_t mover_standing_index(uint32_t owner, const StandingClips *table, bool others, uint32_t channel_1,
                                     float now, uint32_t range_va)
{
    Mover *mover = GUEST(Mover, owner);
    const MovedType *type = moved_type(owner);
    uint32_t index = 0;
    if (others && !channel_1) {
        if (!(now > mover->next_idle))
            return 0;
        if (table->count > 1) {
            const uint32_t rest = (uint32_t)table->count - 1u;
            index = guest_thiscall(FN_RANDOM_BELOW, RANDOM_STATE, 1, &rest) + 1u;
        }
    }
    float *range = GUEST(float, range_va);
    range[0] = type->idle_seconds[0];
    range[1] = type->idle_seconds[1];
    guest_thiscall(FN_RANDOM_IN_RANGE, RANDOM_STATE, 1, &range_va);
    mover->next_idle = (float)x87_add(guest_pop_st0(), now);
    return index;
}

static void mover_stand(uint32_t owner, bool others, uint32_t at_once_slot, uint32_t channel_1, uint32_t range_va)
{
    const bool at_once = (GUEST_U32(at_once_slot) & 0xFFu) != 0;
    const uint32_t blend_0 = at_once ? 0 : GUEST_U32(K_BLEND_0), blend_1 = at_once ? 0 : GUEST_U32(K_BLEND_1);
    ClipPair clips = { 0x8506ACDDu, 0x7AE6BAABu };
    if (!GUEST(const Mover, owner)->one_standing_clip) {
        const StandingClips *table = GUEST(const StandingClips, guest_thiscall(FN_CLIP_TABLE, GUEST(const Mover, owner)->character, 0, NULL));
        const float now = GUEST(const GameTimes, GUEST_U32(GAME_OBJECT))->seconds;
        GUEST_U32(at_once_slot) = bitsf(now);           /* the original keeps the time there */
        const uint32_t index = mover_standing_index(owner, table, others, channel_1, now, range_va);
        const uint32_t second = channel_1 ? channel_1 : table->pairs[index].second;
        clips.first = resolve_clip(GUEST(const Mover, owner)->character, table->pairs[index].first);
        clips.second = resolve_clip(GUEST(const Mover, owner)->character, second);
    }
    mover_clips_start(owner, clips, blend_0, blend_1);
}

/* the owner in ecx, whether others are allowed in dl; (at once: a byte, a clip for channel 1 or 0); ret 8; no caller
 * reads a result; five words of locals, the last two the range, and four saved registers */
void locomotion_glue_mover_stand(void)
{
    const uint32_t entry = g_esp, channel_1 = guest_arg(1);
    const bool others = (g_edx & 0xFFu) != 0;
    g_esp = entry - 36u;
    mover_stand(g_ecx, others, entry + 4u, channel_1, entry - 8u);
    g_esp = entry;
    guest_return(8);
}
