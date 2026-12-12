/*
 * The alien weapon (the zap gun) and its arc effect: the routines that run only
 * while it fires (found by coverage on tools/routes/farm_zap.txt). What each
 * object is called in the game is not known yet, so the names say what the
 * code does to it.
 */
#include "readable.h"

#include <math.h>
#include <string.h>

/* ---------------------------------------------------------------- spinning angles */

/* An array of angles, each advancing at its own rate (radians per second). */
typedef struct {
    float angle;                 /* +0x00 */
    float rate;                  /* +0x04 */
    float unknown_0x08;
} SpinAngle;
_Static_assert(sizeof(SpinAngle) == 12, "SpinAngle size");

typedef struct {
    uint8_t  unknown_0x00[0x20];
    int32_t  count;              /* +0x20 */
    uint32_t unknown_0x24;
    uint32_t angles_va;          /* +0x28 SpinAngle[] */
} SpinAngles;
_Static_assert(offsetof(SpinAngles, count) == 0x20, "SpinAngles.count");
_Static_assert(offsetof(SpinAngles, angles_va) == 0x28, "SpinAngles.angles_va");

#define FULL_TURN_VA 0x00249E98u     /* 2 pi, as a float */

/* 0x00092C90. Advance every angle by rate x dt, then bring it back by one full
 * turn if it went past +-2 pi (once: a step of more than a turn is not fully
 * wrapped, kept). The count is read again on every pass, as in the original. */
static void spin_angles_advance(const SpinAngles *s, float dt)
{
    const float turn = *GUEST(const float, FULL_TURN_VA);
    for (int32_t i = 0; i < s->count; i++) {
        SpinAngle *a = &GUEST(SpinAngle, s->angles_va)[i];
        /* a' = a + dt rate, wrapped once into [-2 pi, 2 pi] */
        float next = (float)x87_add(x87_mul(dt, a->rate), a->angle);
        a->angle = next;
        if (!(x87_compare(next, turn) & (X87_C0 | X87_C3)))            /* next > turn */
            a->angle = (float)x87_sub(next, turn);
        else if (!(x87_compare(-(double)turn, next) & (X87_C0 | X87_C3))) /* -turn > next */
            a->angle = (float)x87_add(next, turn);
    }
}

void weapons_glue_spin_angles_advance(void)
{
    const SpinAngles *s = GUEST(const SpinAngles, g_ecx);
    spin_angles_advance(s, *GUEST(float, g_esp + 4u));
    g_eax = (uint32_t)s->count;          /* residue: the count, last read */
    guest_return(4);
}

int weapons_writes_spin_angles(GuestRange *out, int max)
{
    const SpinAngles *s = GUEST(const SpinAngles, g_ecx);
    if (s->count <= 0)
        return 0;
    if ((uint32_t)s->count * sizeof(SpinAngle) > 7u * 512u)
        return -1;
    return add_write_range(out, max, 0, s->angles_va, (uint32_t)s->count * (uint32_t)sizeof(SpinAngle));
}

/* ---------------------------------------------------------------- small records */

/* Nine 16-bit fields that start at 1. */
typedef struct { uint16_t value[9]; } NineCounters;

/* 0x00093260: set all nine to 1, last first. */
static void nine_counters_reset(NineCounters *c)
{
    for (int i = 8; i >= 0; i--)
        c->value[i] = 1;
}

void weapons_glue_nine_counters_reset(void)
{
    nine_counters_reset(GUEST(NineCounters, g_ecx));
    g_eax = 1;                           /* residue */
    guest_return(0);
}

int weapons_writes_nine_counters(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(NineCounters)); }

/* A 37-byte record: nine dwords and a byte. */
#define RECORD37_BYTES 0x25u

/* 0x000932C0: copy one record over another; returns the destination. */
static void record37_copy(uint8_t *dst, const uint8_t *src)
{
    memcpy(dst, src, RECORD37_BYTES);
}

void weapons_glue_record37_copy(void)
{
    uint32_t dst = g_ecx, src = guest_arg(0);
    record37_copy(GUEST(uint8_t, dst), GUEST(const uint8_t, src));
    g_eax = dst;
    guest_return(4);
}

int weapons_writes_record37(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, RECORD37_BYTES); }
