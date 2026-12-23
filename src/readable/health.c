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

/* 0x000122F0. Set the pool to `value`, kept within [0, max]: a NaN or negative
 * value gives 0, anything left smaller than the small-float constant (0.0001,
 * the same number HEALTH_EPSILON holds, read from its other home in the
 * image) becomes exactly 0. Returns the stored value (also written over its
 * argument slot, kept). */
#define SMALL_FLOAT_VA 0x00225C10u

static float health_set_clamped(HealthPool *pool, float value)
{
    double h = value;
    if ((x87_compare(0.0, h) & (X87_C0 | X87_C2)) != X87_C0)    /* not 0 < value */
        h = 0.0;
    if (!(x87_compare(h, pool->max) & (X87_C0 | X87_C3)))        /* h > max */
        h = pool->max;
    pool->value = (float)h;

    if ((x87_compare(fabsf((float)h), *GUEST(const float, SMALL_FLOAT_VA)) & (X87_C0 | X87_C2)) == X87_C0)
        pool->value = 0.0f;
    return (float)h;
}

/* 0x000122E0 (a character's vtable). Set the character's health to `value`: its
 * pool, clamped as health_set_clamped does. Returns the stored value. */
static float character_set_health(Character *ch, float value)
{
    return health_set_clamped(&ch->damage.health, value);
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

void health_glue_set_clamped(void)
{
    HealthPool *pool = GUEST(HealthPool, g_ecx);
    uint32_t max_bits = *GUEST(uint32_t, g_ecx + 4u);
    float stored = health_set_clamped(pool, *GUEST(float, g_esp + 4u));
    *GUEST(float, g_esp + 4u) = stored;                        /* over the argument slot */
    g_eax = (max_bits & 0xFFFF0000u) | x87_status_word();      /* residue, as health_glue_change */
    guest_return(4);
}

/* A tail jump into 0x000122F0 with ecx moved on to the pool: the same stack, argument
 * slot and residue as health_glue_set_clamped. */
void health_glue_character_set_health(void)
{
    Character *ch = GUEST(Character, g_ecx);
    uint32_t max_bits = GUEST_U32(g_ecx + (uint32_t)offsetof(Character, damage.health.max));
    float stored = character_set_health(ch, *GUEST(float, g_esp + 4u));
    *GUEST(float, g_esp + 4u) = stored;                        /* over the argument slot */
    g_eax = (max_bits & 0xFFFF0000u) | x87_status_word();      /* residue, as health_glue_change */
    guest_return(4);
}

int health_writes_character_set_health(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Character, damage.health), sizeof(HealthPool));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(float));
}

/* ---- writes ---- */

int health_writes_pool(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(HealthPool));
}

/* the pool, and the argument slot the stored value goes over */
int health_writes_pool_and_arg(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(HealthPool));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(float));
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

/* ---------------------------------------------------------------- set up from a type */

/* 0x0010E9E0. Fill a pool from a type record's {base, spread} pair: both the value
 * and the maximum become base + unit * spread, the unit drawn from the shared
 * generator (0x000D42C0 on 0x00278A58). The character's base constructor
 * (0x00107480) calls it with the pool at +0xD8 and its type record's +0x70, which
 * is where a character's health comes from (the player's: the record 0xADAE0249,
 * looked up by 0x00083910). x87 order: unit * spread, then + base, each rounded. */
#define SHARED_RNG_VA 0x00278A58u
#define RNG_UNIT_VA   0x000D42C0u

static void pool_from_range(HealthPool *pool, const float range[2])
{
    double unit, v;
    guest_call(RNG_UNIT_VA, SHARED_RNG_VA, g_edx, 0, NULL);
    unit = guest_pop_st0();
    v = x87_add(x87_mul(unit, range[1]), range[0]);
    pool->value = (float)v;
    pool->max = (float)v;
}

void health_glue_pool_from_range(void)
{
    uint32_t pool = g_ecx, range = guest_arg(0), E = g_esp;
    g_esp = E - 0x10u;
    pool_from_range(GUEST(HealthPool, pool), GUEST(const float, range));
    g_esp = E;
    g_eax = pool;
    guest_return(4);
}

int health_writes_pool_from_range(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 8);
    return add_write_range(out, max, n, SHARED_RNG_VA, 4);
}
