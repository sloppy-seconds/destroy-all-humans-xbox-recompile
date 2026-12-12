/*
 * Health: changing a character's health pool, with the clamps the game applies.
 * Damage (a fall, a hit) passes a negative amount, regeneration a positive one.
 */
#include "types/health.h"
#include <math.h>
#include <string.h>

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

/* 0x00106A00. Change a character's health by `amount`. A gain goes straight
 * onto the pool; a loss is sent as a damage record of -amount through the
 * damage component, the same way a hit or a fall arrives (so it counts as
 * damage: regeneration waits after it). Zero, or NaN, does nothing.
 * `record_va` is room for the record (the original's stack frame). */
static void character_change_health(Character *ch, uint32_t ch_va, float amount, uint32_t record_va)
{
    if (!(x87_compare(amount, 0.0) & (X87_C0 | X87_C3))) {        /* amount > 0 */
        health_change(&ch->damage.health, amount);
        return;
    }
    if ((x87_compare(amount, 0.0) & (X87_C0 | X87_C2)) != X87_C0)  /* not amount < 0 */
        return;
    float damage = (float)-amount;
    uint32_t init_args[5];
    memcpy(&init_args[0], &damage, 4);
    init_args[1] = 0; init_args[2] = 0; init_args[3] = 0xFFFFFFFFu; init_args[4] = 1;
    guest_call(DAMAGE_RECORD_INIT_VA, record_va, 0, 5, init_args);
    uint32_t component_va = ch_va + (uint32_t)offsetof(Character, damage);
    uint32_t take_damage = GUEST_U32(ch->damage.vtable);
    guest_call(take_damage, component_va, 0, 1, &record_va);
}

/* 0x00106A80 (the character's vtable +0x58; what the scripts' SetHealth
 * calls). Set health to a fraction of the maximum, clamped to [0, 1]: a NaN
 * fraction counts as 0. Goes through character_change_health, so lowering it
 * is damage. */
static float character_health_target(const Character *ch, float fraction)
{
    const HealthPool *pool = &ch->damage.health;
    double f;
    if ((x87_compare(0.0, fraction) & (X87_C0 | X87_C2)) != X87_C0)  /* not 0 < fraction */
        f = 0.0;
    else
        f = (x87_compare(fraction, 1.0f) & (X87_C0 | X87_C3)) ? fraction : 1.0;
    /* change = f max - value */
    return (float)x87_sub(x87_mul(f, pool->max), pool->value);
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

/* The original keeps the damage record in its own frame, 0x54 bytes below the
 * return address with esi saved under it; calls out are made from there. */
static void glue_change_health(uint32_t ch_va, float amount)
{
    uint32_t entry_esp = g_esp;
    g_esp = entry_esp - 0x54u;
    character_change_health(GUEST(Character, ch_va), ch_va, amount, entry_esp - 0x50u);
    g_esp = entry_esp;
}

void health_glue_character_change(void)
{
    uint32_t ch = g_ecx;
    glue_change_health(ch, *GUEST(float, g_esp + 4u));
    guest_return(4);
}

void health_glue_character_set_fraction(void)
{
    uint32_t ch = g_ecx, entry_esp = g_esp;
    float change = character_health_target(GUEST(Character, ch), *GUEST(float, g_esp + 4u));
    /* the original pushes the change and calls 0x106A00 from there */
    *GUEST(float, entry_esp - 4u) = change;
    GUEST_U32(entry_esp - 8u) = GUEST_CALL_RETURN_MARK;
    g_esp = entry_esp - 8u;
    glue_change_health(ch, change);
    g_esp = entry_esp;
    guest_return(4);
}

/* ---- writes ---- */

int health_writes_pool(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(HealthPool));
}

/* A gain writes the pool only; a loss runs the take-damage chain, whose writes
 * are not known until 0x0007E8B0 is readable: run the original only. */
static int change_writes(GuestRange *out, int max, uint32_t ch, float amount)
{
    if (!(amount > 0.0f))
        return amount < 0.0f ? -1 : 0;
    return add_write_range(out, max, 0, ch + (uint32_t)offsetof(Character, damage.health), sizeof(HealthPool));
}

int health_writes_character_change(GuestRange *out, int max)
{
    return change_writes(out, max, g_ecx, *GUEST(float, g_esp + 4u));
}

int health_writes_character_set_fraction(GuestRange *out, int max)
{
    float change = character_health_target(GUEST(Character, g_ecx), *GUEST(float, g_esp + 4u));
    return change_writes(out, max, g_ecx, change);
}
