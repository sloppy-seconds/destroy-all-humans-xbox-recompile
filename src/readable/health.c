/*
 * Health: changing a character's health pool, with the clamps the game applies.
 * Damage (a fall, a hit) passes a negative amount, regeneration a positive one.
 */
#include "types/health.h"
#include <math.h>

/* 0x00106280. Adds `amount` to the pool and keeps the result within [0, max];
 * anything left smaller than HEALTH_EPSILON becomes exactly 0, so "dead" is a
 * clean zero. A NaN total also lands on 0 (the lower clamp lets only a total
 * above 0 through). Returns the stored value: the original also writes it over
 * its own argument (kept: the harness compares argument slots). */
static float health_change(HealthPool *pool, float amount)
{
    /* h = clamp(value + amount, 0, max) */
    double h = x87_add(amount, pool->value);
    if ((x87_compare(0.0, h) & (X87_C0 | X87_C2)) != X87_C0)    /* not 0 < h */
        h = 0.0;
    if (!(x87_compare(h, pool->max) & (X87_C0 | X87_C3)))        /* h > max */
        h = pool->max;
    pool->value = (float)h;

    if ((x87_compare(fabsf((float)h), HEALTH_EPSILON) & (X87_C0 | X87_C2)) == X87_C0)
        pool->value = 0.0f;
    return (float)h;
}

/* ---- glue ---- */

void health_glue_change(void)
{
    HealthPool *pool = GUEST(HealthPool, g_ecx);
    uint32_t max_bits = *GUEST(uint32_t, g_ecx + 4u);
    float stored = health_change(pool, *GUEST(float, g_esp + 4u));
    *GUEST(float, g_esp + 4u) = stored;                        /* over the argument slot */
    g_eax = (max_bits & 0xFFFF0000u) | x87_status_word();      /* residue: the maximum's high half under the last fnstsw */
    guest_return(4);
}

/* ---- writes ---- */

int health_writes_pool(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(HealthPool));
}
