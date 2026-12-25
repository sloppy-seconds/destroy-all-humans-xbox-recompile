/*
 * Health: changing a character's health pool, with the clamps the game applies.
 * Damage (a fall, a hit) passes a negative amount, regeneration a positive one.
 */
#include "types/health.h"
#include <math.h>
#include <stdbool.h>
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

/* ---------------------------------------------------------------- is it still alive */

/* The damage component as its own methods reach it: they read the health through the
 * vtable and the character's type record from in front of the component. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t type_bit_1;         /* +0x04  0x0008C3B0 in the classes that have the method */
    uint32_t health_value;       /* +0x08  0x00012070, the pool's value */
    uint8_t  unknown_0x0C[0x48 - 0x0C];
    uint32_t is_empty;           /* +0x48  0x000120B0 */
} DamageComponentVtable;
_Static_assert(offsetof(DamageComponentVtable, health_value) == 0x08, "DamageComponentVtable layout");
_Static_assert(offsetof(DamageComponentVtable, is_empty) == 0x48, "DamageComponentVtable layout");

typedef struct {
    uint8_t         unknown_0x00[0x1C];
    uint32_t        type_record; /* +0x1C  CharacterTypeRecord * */
    uint8_t         unknown_0x20[0xBC - 0x20];
    DamageComponent damage;      /* +0xBC */
} DamagedCharacter;
_Static_assert(offsetof(DamagedCharacter, type_record) == 0x1C, "DamagedCharacter layout");
_Static_assert(offsetof(DamagedCharacter, damage) == offsetof(Character, damage), "DamagedCharacter layout");

/* the word just before the health pool: nonzero stops 0x0008C160 at once */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t field_0x18; } DamageComponentHead;
_Static_assert(offsetof(DamageComponentHead, field_0x18) == 0x18, "DamageComponentHead layout");

typedef struct { uint8_t unknown_0x000[0x198]; uint32_t flags; } CharacterTypeRecord;
_Static_assert(offsetof(CharacterTypeRecord, flags) == 0x198, "CharacterTypeRecord layout");
enum { CHARACTER_TYPE_BIT_0 = 1u << 0, CHARACTER_TYPE_BIT_1 = 1u << 1 };

#define SCALAR_ABS_VA 0x000D41A0u    /* (float), result on the x87 */

static const DamageComponentVtable *damage_vtable(const DamagedCharacter *ch)
{
    return GUEST(const DamageComponentVtable, ch->damage.vtable);
}

/* 0x000120B0 (slot +0x48 of the 14 damage-component vtables): is the health pool empty?
 * |value| < 0.0001, the value rounded to a float; not a number counts as not empty. */
static bool damage_health_is_empty(const DamageComponent *component, uint32_t component_va)
{
    const DamageComponentVtable *vtable = GUEST(const DamageComponentVtable, component->vtable);
    guest_thiscall(vtable->health_value, component_va, 0, NULL);
    const float value = (float)guest_pop_st0();
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    guest_thiscall(SCALAR_ABS_VA, bits, 1, &bits);
    return guest_pop_st0() < *GUEST(const float, SMALL_FLOAT_VA);
}

/* 0x0008C3B0 (slot +4 of the damage-component vtables 0x0022E770 and 0x0022EC78): bit 1 of
 * the character's type flags, as long as the health pool is not empty. */
static bool damage_type_flag_while_alive(const DamagedCharacter *ch, uint32_t component_va)
{
    const bool empty = (uint8_t)guest_thiscall(damage_vtable(ch)->is_empty, component_va, 0, NULL) != 0;
    const uint32_t flags = GUEST(const CharacterTypeRecord, ch->type_record)->flags;
    return (flags & CHARACTER_TYPE_BIT_1) && !empty;
}

/* 0x0008C160 (slot +0x40 of the same two vtables): unless the component's word at +0x18 is set, does
 * its slot +4 (above) say yes, or do the character's type flags have bit 0? */
static bool damage_type_exempts(const DamagedCharacter *ch, uint32_t component_va)
{
    if (GUEST(const DamageComponentHead, component_va)->field_0x18)
        return false;
    if ((uint8_t)guest_thiscall(damage_vtable(ch)->type_bit_1, component_va, 0, NULL))
        return true;
    return (GUEST(const CharacterTypeRecord, ch->type_record)->flags & CHARACTER_TYPE_BIT_0) != 0;
}

static const DamagedCharacter *character_of_component(uint32_t component_va)
{
    return GUEST(const DamagedCharacter, component_va - (uint32_t)offsetof(DamagedCharacter, damage));
}

/* Three thiscalls without arguments; the whole of eax is the answer, 0 or 1. Each calls out
 * with one word (the rounded value, or esi) pushed below the return address. */
void health_glue_damage_health_is_empty(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    g_eax = damage_health_is_empty(GUEST(const DamageComponent, self), self);
    g_esp = entry;
    guest_return(0);
}

void health_glue_damage_type_flag_while_alive(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    g_eax = damage_type_flag_while_alive(character_of_component(self), self);
    g_esp = entry;
    guest_return(0);
}

void health_glue_damage_type_exempts(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    g_eax = damage_type_exempts(character_of_component(self), self);
    g_esp = entry;
    guest_return(0);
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

/* 0x00085750: a state that lasts until its object's health has fallen to 1 (slot +0x08 of the
 * vtable 0x0022DF20): then the state wanted next takes over, unless it is the current one. */
typedef struct {
    uint32_t object;             /* +0x00  Character * */
    uint8_t  unknown_0x04[0x0C];
    uint32_t current;            /* +0x10  a HealthState */
    uint32_t unknown_0x14;
    uint32_t next;               /* +0x18 */
} HealthStates;
typedef struct { uint32_t vtable, states; } HealthState;                                 /* +0x04  HealthStates * */
typedef struct { uint32_t enter, leave; } HealthStateVtable;                             /* +0x00, +0x04: () */
typedef struct { uint8_t unknown_0x00[8]; uint32_t value; } HealthValueVtable;           /* +0x08: () -> float */
_Static_assert(offsetof(HealthStates, current) == 0x10, "HealthStates layout");
_Static_assert(offsetof(HealthStates, next) == 0x18, "HealthStates layout");

static bool health_is_spent(uint32_t object)
{
    const uint32_t part = object + (uint32_t)offsetof(Character, damage);
    guest_thiscall(GUEST(const HealthValueVtable, GUEST_U32(part))->value, part, 0, NULL);
    return guest_pop_st0() <= *GUEST(const float, GAME_FLOAT_1_VA);
}

/* returns the state to enter, or 0 */
static uint32_t health_state_leave(const HealthState *state)
{
    if (!health_is_spent(GUEST(const HealthStates, state->states)->object))
        return 0;
    HealthStates *states = GUEST(HealthStates, state->states);
    const uint32_t next = states->next, current = states->current;
    if (current == next)
        return 0;
    guest_thiscall(GUEST(const HealthStateVtable, GUEST_U32(current))->leave, current, 0, NULL);
    states->current = next;
    return next;
}

static void health_state_enter(uint32_t state)
{
    guest_thiscall(GUEST(const HealthStateVtable, GUEST_U32(state))->enter, state, 0, NULL);
}

/* thiscall, plain ret; one saved register, a second for leaving the state, none for entering the
 * next (a tail jump); no result */
void health_glue_state_until_spent(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const uint32_t next = health_state_leave(GUEST(const HealthState, g_ecx));
    g_esp = entry;
    if (next)
        health_state_enter(next);
    guest_return(0);
}

/* The states' methods are other objects' code: checked with DAH_READABLE=trace, never by running
 * them twice. */
int health_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x00085710: hand a message to the current one of an object's health states. */
typedef struct { uint32_t unknown_0x00[3]; uint32_t hear; } HealthStateHearing;          /* +0x0C: (message) */

static void health_states_message(const HealthStates *states, uint32_t message)
{
    guest_thiscall(GUEST(const HealthStateHearing, GUEST_U32(states->current))->hear, states->current, 1, &message);
}

/* thiscall, one argument popped by the target of a tail jump: ret 4; no result */
void health_glue_states_message(void)
{
    health_states_message(GUEST(const HealthStates, g_ecx), guest_arg(0));
    guest_return(4);
}

/* The states of the class with the vtable at 0x0022DF40: here the object may be hurt, and mends. */

/* 0x00085E90 and 0x00085FE0: its leave and its enter; the states' owner does the work (0x00085E30 and
 * 0x00085F30, not readable yet). */
#define HEALTH_MENDING_LEAVE_VA 0x00085E30u   /* thiscall () */
#define HEALTH_MENDING_ENTER_VA 0x00085F30u   /* thiscall () */

static void health_mending_leave(const HealthState *state) { guest_thiscall(HEALTH_MENDING_LEAVE_VA, state->states, 0, NULL); }
static void health_mending_enter(const HealthState *state) { guest_thiscall(HEALTH_MENDING_ENTER_VA, state->states, 0, NULL); }

void health_glue_mending_leave(void) { health_mending_leave(GUEST(const HealthState, g_ecx)); guest_return(0); }
void health_glue_mending_enter(void) { health_mending_enter(GUEST(const HealthState, g_ecx)); guest_return(0); }

/* 0x000857F0: its update: once the object's health is within 0.1 of the most it can have, go back to the
 * state it started from (the one at +0x14), unless that is the current one. */
#define HEALTH_FULL_WITHIN_VA 0x002262F8u     /* 0.1 */
typedef struct { uint8_t unknown_0x00[8]; uint32_t value, most; } HealthRangeVtable;     /* +0x08, +0x0C: () -> float */
_Static_assert(offsetof(HealthRangeVtable, most) == 0x0C, "HealthRangeVtable layout");
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t resting; } HealthRestingState;     /* +0x14  of HealthStates */
_Static_assert(offsetof(HealthRestingState, resting) == 0x14, "HealthRestingState layout");

static bool health_is_full(const HealthStates *states)
{
    uint32_t part = states->object + (uint32_t)offsetof(Character, damage);
    guest_thiscall(GUEST(const HealthRangeVtable, GUEST_U32(part))->value, part, 0, NULL);
    const float value = (float)guest_pop_st0();
    part = states->object + (uint32_t)offsetof(Character, damage);
    guest_thiscall(GUEST(const HealthRangeVtable, GUEST_U32(part))->most, part, 0, NULL);
    return x87_sub(guest_pop_st0(), value) < *GUEST(const float, HEALTH_FULL_WITHIN_VA);
}

/* returns the state to enter, or 0 */
static uint32_t health_mended(const HealthState *state)
{
    if (!health_is_full(GUEST(const HealthStates, state->states)))
        return 0;
    HealthStates *states = GUEST(HealthStates, state->states);
    const uint32_t resting = GUEST(const HealthRestingState, state->states)->resting, current = states->current;
    if (current == resting)
        return 0;
    guest_thiscall(GUEST(const HealthStateVtable, GUEST_U32(current))->leave, current, 0, NULL);
    states->current = resting;
    return resting;
}

/* thiscall, plain ret; a local and two saved registers, all gone before the next state is entered (a
 * tail jump); no result */
void health_glue_mending_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    const uint32_t next = health_mended(GUEST(const HealthState, g_ecx));
    g_esp = entry;
    if (next)
        health_state_enter(next);
    guest_return(0);
}

/* The states' owner is the player's health: it mends by itself once nothing has hit him for a while. */
#define HEALTH_WORLD_VA         0x00286768u
#define MENDING_WAIT_VA         0x0022DD54u   /* 7.0 seconds */
#define MENDING_FRACTION_VA     GAME_FLOAT_HALF_VA /* of the most he can have, a second */
#define PLAYER_TELL_HIT_VA      0x000825A0u   /* thiscall on the script's player (text) */
#define PLAYER_TELL_BAR_VA      0x00082620u   /* the same */
#define TEXT_HIT_VA             0x0022DF1Cu   /* "hit" */
#define TEXT_NOFLASH_VA         0x0022DF50u   /* "noflash" */
#define EFFECT_LOW_HEALTH       0x6442A9DCu   /* what is ended when the bar stops flashing; its name is not known */
typedef struct { uint8_t unknown_0x00[0x0C]; float now; } HealthWorld;                   /* +0x0C */
typedef struct {
    HealthStates base;
    uint32_t     mending;        /* +0x1C  the state while health comes back */
    float        hit_at;         /* +0x20  the world's clock */
} PlayerHealthStates;
_Static_assert(offsetof(PlayerHealthStates, mending) == 0x1C, "PlayerHealthStates layout");
_Static_assert(offsetof(PlayerHealthStates, hit_at) == 0x20, "PlayerHealthStates layout");
typedef struct {
    uint8_t         unknown_0x00[0xBC];
    DamageComponent damage;      /* +0xBC */
    uint8_t         unknown_0xE0[0x4C];
    uint32_t        script;      /* +0x12C  the script's player */
    uint8_t         unknown_0x130[0x28];
    float           health_most; /* +0x158 */
} HealthPlayer;
_Static_assert(offsetof(HealthPlayer, script) == 0x12C, "HealthPlayer layout");
_Static_assert(offsetof(HealthPlayer, health_most) == 0x158, "HealthPlayer layout");
typedef struct { uint8_t unknown_0x00[0x6C]; uint32_t effect; } HealthPlayerVtable;      /* +0x6C  (six words) */
_Static_assert(offsetof(HealthPlayerVtable, effect) == 0x6C, "HealthPlayerVtable layout");

static float health_clock(void) { return GUEST(const HealthWorld, GUEST_U32(HEALTH_WORLD_VA))->now; }

/* 0x00085720 (slot +0x0C of the vtable 0x0022DF20, whatever the message): the player was hit: tell the script,
 * and wait again before his health comes back. */
static void player_health_hit(const HealthState *state)
{
    static const uint32_t k_word = TEXT_HIT_VA;
    const uint32_t player = GUEST(const HealthStates, state->states)->object;
    guest_thiscall(PLAYER_TELL_HIT_VA, GUEST(const HealthPlayer, player)->script, 1, &k_word);
    const float now = health_clock();
    GUEST(PlayerHealthStates, state->states)->hit_at = now;
}

/* thiscall (message, not read), ret 4, one saved register; its slot has no result. A script runs:
 * health_writes_decline. */
void health_glue_player_health_hit(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    player_health_hit(GUEST(const HealthState, g_ecx));
    g_esp = entry;
    guest_return(4);
}

static uint32_t player_damage_component(const PlayerHealthStates *states)
{
    return states->base.object + (uint32_t)offsetof(Character, damage);
}
static double player_health_most(uint32_t component)
{
    guest_thiscall(GUEST(const HealthRangeVtable, GUEST_U32(component))->most, component, 0, NULL);
    return guest_pop_st0();
}
static bool player_health_may_mend(const PlayerHealthStates *states)
{
    const float most = (float)player_health_most(player_damage_component(states));
    const uint32_t component = player_damage_component(states);
    guest_thiscall(GUEST(const HealthRangeVtable, GUEST_U32(component))->value, component, 0, NULL);
    if (!(guest_pop_st0() < most))
        return false;
    return x87_sub(health_clock(), states->hit_at) > *GUEST(const float, MENDING_WAIT_VA);
}

/* 0x00085A60: mend the player's health for a frame: when it is not full and the wait is over, go into the
 * mending state, and give back (most * dt) * 0.5 as damage below zero. */
static void player_health_mend(PlayerHealthStates *states, float dt, uint32_t record_va)
{
    if (!player_health_may_mend(states))
        return;
    const uint32_t mending = states->mending, current = states->base.current;
    if (current != mending) {
        guest_thiscall(GUEST(const HealthStateVtable, GUEST_U32(current))->leave, current, 0, NULL);
        states->base.current = mending;
        guest_thiscall(GUEST(const HealthStateVtable, GUEST_U32(mending))->enter, mending, 0, NULL);
    }
    const double most = player_health_most(player_damage_component(states));
    const float amount = (float)-x87_mul(x87_mul(most, dt), *GUEST(const float, MENDING_FRACTION_VA));
    uint32_t record[5] = { 0, 0, 0, 0xFFFFFFFFu, 0 };     /* amount, source, handle, kind, flag */
    memcpy(&record[0], &amount, sizeof record[0]);
    guest_thiscall(DAMAGE_RECORD_INIT_VA, record_va, 5, record);
    const uint32_t component = player_damage_component(states);
    guest_thiscall(GUEST_U32(GUEST_U32(component)), component, 1, &record_va);     /* its first slot: take the record */
}

/* thiscall (seconds), ret 4; the record is the highest local, with a float and two saved registers below; the
 * caller reads no result. The states' methods and the damage component's: health_writes_decline. */
void health_glue_player_health_mend(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 0x5Cu;
    player_health_mend(GUEST(PlayerHealthStates, g_ecx), dt, entry - 0x50u);
    g_esp = entry;
    guest_return(4);
}

/* 0x00086250: the player's health bar does not flash any more: end the effect that goes with it, tell the
 * script, and note the most health he can have. */
static void player_health_bar_reset(uint32_t player)
{
    static const uint32_t k_effect[6] = { EFFECT_LOW_HEALTH, 0, 0, 0, 1, 0 };
    static const uint32_t k_word = TEXT_NOFLASH_VA;
    guest_thiscall(GUEST(const HealthPlayerVtable, GUEST_U32(player))->effect, player, 6, k_effect);
    guest_thiscall(PLAYER_TELL_BAR_VA, GUEST(const HealthPlayer, player)->script, 1, &k_word);
    const float most = (float)player_health_most(player + (uint32_t)offsetof(HealthPlayer, damage));
    GUEST(HealthPlayer, player)->health_most = most;
}

/* thiscall, plain ret, one saved register; neither caller reads a result. health_writes_decline */
void health_glue_player_health_bar_reset(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    player_health_bar_reset(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* 0x000433B0 (vtable 0x00229328, slot +0x50): how much of its health something has left, from 0 to 1:
 * its damage component's value over its maximum. */
typedef struct { uint8_t unknown_0x00[8]; uint32_t value, maximum; } HealthRatioVtable;    /* +0x08, +0x0C: () -> float */
_Static_assert(offsetof(HealthRatioVtable, maximum) == 0x0C, "HealthRatioVtable layout");

static double health_ratio(uint32_t character)
{
    const uint32_t part = character + (uint32_t)offsetof(Character, damage);
    guest_thiscall(GUEST(const HealthRatioVtable, GUEST_U32(part))->value, part, 0, NULL);
    const float value = (float)guest_pop_st0();
    guest_thiscall(GUEST(const HealthRatioVtable, GUEST_U32(part))->maximum, part, 0, NULL);
    return x87_div(value, guest_pop_st0());
}

/* thiscall, a local and one saved register, plain ret; the result is on the x87. The two methods
 * (0x00012070, 0x00012080 in every damage component) only read. */
void health_glue_health_ratio(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    const double ratio = health_ratio(g_ecx);
    g_esp = entry;
    guest_return_st0(ratio);
    guest_return(0);
}

/* The parts something is made of (its damage model): how many, from its type, and one health each. */
typedef struct { uint8_t unknown_0x00[0x4C]; float damaged_below; } DamagePartType;        /* +0x4C */
typedef struct {
    uint32_t vtable;             /* +0x00  DamagePartVtable * */
    uint8_t  unknown_0x04[8];
    uint32_t type;               /* +0x0C  DamagePartType * */
    uint32_t unknown_0x10;
    float    health;             /* +0x14 */
    uint8_t  unknown_0x18[0x90];
} DamagePart;
_Static_assert(offsetof(DamagePartType, damaged_below) == 0x4C, "DamagePartType layout");
_Static_assert(offsetof(DamagePart, health) == 0x14, "DamagePart layout");
_Static_assert(sizeof(DamagePart) == 0xA8, "DamagePart size");
typedef struct {
    uint8_t  unknown_0x00[0x7C];
    uint32_t parts;              /* +0x7C  its first word: how many */
    uint32_t unknown_0x80;
    uint32_t effects;            /* +0x84  the same, or 0 */
} DamageModelType;
_Static_assert(offsetof(DamageModelType, effects) == 0x84, "DamageModelType layout");
typedef struct {
    uint8_t  unknown_0x00[0xE0];
    uint32_t type;               /* +0xE0  DamageModelType * */
    uint32_t unknown_0xE4;
    uint32_t parts;              /* +0xE8  DamagePart[] */
    uint32_t unknown_0xEC;
    uint8_t  unknown_0xF0[0x0C];
    uint32_t extra;              /* +0xFC  an object, or 0 */
    uint32_t effects;            /* +0x100  object pointers, any may be 0 */
} DamageModel;
_Static_assert(offsetof(DamageModel, type) == 0xE0, "DamageModel layout");
_Static_assert(offsetof(DamageModel, extra) == 0xFC, "DamageModel layout");
_Static_assert(offsetof(DamageModel, effects) == 0x100, "DamageModel layout");

/* 0x00042C70 (vtable 0x00229328, slot +0x54): the state of every part in one word, two bits each from the
 * lowest up: 1 no health left (below 1e-6), 2 damaged (below its type's own limit), 0 neither. From the 17th
 * part on the shift starts over (the low five bits of it count: kept). */
#define PART_DEAD_BELOW_VA 0x0022910Cu       /* 1e-6f */
enum { PART_WHOLE = 0, PART_DEAD = 1, PART_DAMAGED = 2, PART_STATE_BITS = 2, SHIFT_COUNT_BITS = 31 };

static uint32_t damage_part_state(const DamagePart *part)
{
    if (part->health < *GUEST(const float, PART_DEAD_BELOW_VA))
        return PART_DEAD;
    return part->health < GUEST(const DamagePartType, part->type)->damaged_below ? PART_DAMAGED : PART_WHOLE;
}

static uint32_t damage_model_states(const DamageModel *model)
{
    const int32_t count = (int32_t)GUEST_U32(GUEST(const DamageModelType, model->type)->parts);
    const DamagePart *part = GUEST(const DamagePart, model->parts);
    uint32_t states = 0;
    for (int32_t i = 0; i < count; i++)
        states |= damage_part_state(&part[i]) << ((uint32_t)(i * PART_STATE_BITS) & SHIFT_COUNT_BITS);
    return states;
}

/* thiscall, no arguments, plain ret; the word is the result, and nothing is written */
void health_glue_damage_model_states(void)
{
    g_eax = damage_model_states(GUEST(const DamageModel, g_ecx));
    guest_return(0);
}

int health_writes_only_reads(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x000427D0: take a damage model apart: destroy the parts and free their array, delete the extra object,
 * and delete the effects and free theirs. */
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t destroy; } DamagePartVtable;         /* +0x08: (free it too) */
_Static_assert(offsetof(DamagePartVtable, destroy) == 0x08, "DamagePartVtable layout");
#define DAMAGE_MODEL_FREE_VA 0x0006B710u     /* the game's free(): cdecl (block) */

static void damage_object_destroy(uint32_t object, uint32_t free_it_too)
{
    guest_thiscall(GUEST(const DamagePartVtable, GUEST_U32(object))->destroy, object, 1, &free_it_too);
}

static void damage_model_block_free(uint32_t block) { guest_thiscall(DAMAGE_MODEL_FREE_VA, 0, 1, &block); }

static void damage_model_effects_delete(const DamageModel *model)
{
    if (!GUEST(const DamageModelType, model->type)->effects)
        return;
    for (int32_t i = 0; i < (int32_t)GUEST_U32(GUEST(const DamageModelType, model->type)->effects); i++) {
        const uint32_t effect = GUEST(const uint32_t, model->effects)[i];
        if (effect)
            damage_object_destroy(effect, 1);
    }
}

static void damage_model_dismantle(DamageModel *model)
{
    for (int32_t i = 0; i < (int32_t)GUEST_U32(GUEST(const DamageModelType, model->type)->parts); i++)
        damage_object_destroy(model->parts + (uint32_t)i * (uint32_t)sizeof(DamagePart), 0);
    damage_model_block_free(model->parts);
    const uint32_t extra = model->extra;
    model->parts = 0;
    if (extra)
        damage_object_destroy(extra, 1);
    model->extra = 0;
    damage_model_effects_delete(model);
    damage_model_block_free(model->effects);
    model->effects = 0;
    model->unknown_0xEC = 0;
}

/* thiscall, no arguments, four saved registers at most, plain ret; no caller reads a result. Destructors:
 * health_writes_decline. */
void health_glue_damage_model_dismantle(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    damage_model_dismantle(GUEST(DamageModel, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x00011270 (first slot of ten character vtables): do away with a character: its health to nothing
 * (slot +0xAC), then delete it (slot +0x24). */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t delete_object;      /* +0x24: (free it too) */
    uint8_t  unknown_0x28[0x84];
    uint32_t set_health;         /* +0xAC: (float) */
} CharacterEndVtable;
_Static_assert(offsetof(CharacterEndVtable, delete_object) == 0x24, "CharacterEndVtable layout");
_Static_assert(offsetof(CharacterEndVtable, set_health) == 0xAC, "CharacterEndVtable layout");

static uint32_t character_do_away(uint32_t character)
{
    const uint32_t no_health = 0, free_it_too = 1;
    guest_thiscall(GUEST(const CharacterEndVtable, GUEST_U32(character))->set_health, character, 1, &no_health);
    return guest_thiscall(GUEST(const CharacterEndVtable, GUEST_U32(character))->delete_object, character, 1, &free_it_too);
}

/* thiscall, one saved register, plain ret; what the delete returns is handed up: health_writes_decline */
void health_glue_character_do_away(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = character_do_away(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* ---- buildings: a damage model in the scene (vtable 0x00229328), its parts and its effects ----
 * A building and each of its parts has a present state, a record whose first word is its name. */
#include "types/damage.h"
#define BUILDING_WHOLE         0xEE107A28u   /* states of a building, by what is left of its health */
#define BUILDING_DAMAGED       0x73404694u
#define BUILDING_DESTROYED     0xE4A4EAC2u
#define BUILDING_FALLEN        0x02670AF1u   /* a building's or a part's last */
#define PART_FALLING           0x2BA62D2Fu
#define PART_LOST              0x2E9D5CEDu   /* where a part without health goes when a building is put back */
#define BUILDING_PART_CLASS    0x29FFF983u
#define BUILDING_SOUND_CLASS   0xB56127FAu
#define BUILDING_LARGE         0x858527B6u   /* the type's size: "buildingDestroyedLarge" */
#define BUILDINGS_VA           0x0025AB74u   /* -> BuildingKeeper */
#define LIVE_OBJECTS_VA        0x00286778u
#define BUILDING_WORLD_VA      0x00286768u
#define BUILDINGS_LEAVE_VA     0x00049BD0u   /* thiscall on the keeper (building): array_erase_value */
#define LIVE_OBJECTS_LEAVE_VA  0x001102D0u   /* thiscall on the live objects (its damage component) */
#define BUILDING_HAS_FALLEN_VA 0x00042E70u   /* thiscall (): tells the scripts and shows the ruin */
#define BUILDING_DISMANTLE_VA  0x000427D0u   /* thiscall (): damage_model_dismantle */
#define SCENE_OBJECT_DESTROY_VA 0x0010B300u  /* thiscall (): its base's destructor */
#define PART_STATE_STEP_VA     0x0004C920u   /* thiscall on the machine (owner, step): state_machine_step */
#define BUILDING_STATE_ENTER_VA 0x00043BD0u  /* thiscall (name): object_state_enter */

typedef struct { uint32_t name; } NamedPartState;
typedef struct { uint32_t name, handler; } PartStateEntry;
typedef struct {
    uint32_t states;             /* +0x00  PartStateEntry[] */
    uint32_t count;              /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t current;            /* +0x0C  NamedPartState * */
    uint32_t requested;          /* +0x10 */
} PartStateMachine;
typedef struct { uint8_t unknown_0x00[0x44]; PartStateMachine machine; } BuildingPart;    /* a DamagePart: its rest */
_Static_assert(offsetof(BuildingPart, machine.current) == 0x50, "BuildingPart layout");
typedef struct { uint32_t is_a, unknown_0x04[3], take_damage; } BuildingPartVtable;       /* +0x00  (class) -> bool; +0x10  (record) */
_Static_assert(offsetof(BuildingPartVtable, take_damage) == 0x10, "BuildingPartVtable layout");
typedef struct {
    uint32_t vtable;             /* +0x000 */
    uint8_t  unknown_0x004[0x0C];
    uint32_t vtable_0x10, vtable_0x14, vtable_0x18;                                       /* +0x010 .. */
    uint8_t  unknown_0x01C[0xA0];
    uint32_t vtable_0xBC;        /* +0x0BC  the damage component: HealthRatioVtable */
    uint32_t vtable_0xC0;        /* +0x0C0 */
    uint8_t  unknown_0x0C4[0x10];
    uint32_t state;              /* +0x0D4  NamedPartState *, or 0 */
    uint8_t  unknown_0x0D8[8];
    uint32_t type;               /* +0x0E0  BuildingType * */
    uint8_t  unknown_0x0E4[4];
    uint32_t parts;              /* +0x0E8  DamagePart[] */
    uint8_t  unknown_0x0EC[0x14];
    uint32_t effects;            /* +0x100  BuildingEffect *[], any may be 0 */
    uint32_t sound;              /* +0x104  or 0 */
    uint32_t unknown_0x108;
    uint8_t  unknown_0x10C[8];
    float    health;             /* +0x114 */
    uint8_t  unknown_0x118[0x0C];
    uint32_t effects_playing;    /* +0x124  added up over all: the meaning is a guess */
    uint8_t  unknown_0x128[5];
    uint8_t  busy;               /* +0x12D  stepped every fifth frame, not every tenth, and always looked at */
    uint8_t  tells;              /* +0x12E  its fall is told to the scripts */
} Building;
_Static_assert(offsetof(Building, vtable_0xBC) == 0xBC, "Building layout");
_Static_assert(offsetof(Building, state) == 0xD4, "Building layout");
_Static_assert(offsetof(Building, type) == 0xE0, "Building layout");
_Static_assert(offsetof(Building, effects) == 0x100, "Building layout");
_Static_assert(offsetof(Building, health) == 0x114, "Building layout");
_Static_assert(offsetof(Building, effects_playing) == 0x124, "Building layout");
_Static_assert(offsetof(Building, tells) == 0x12E, "Building layout");
typedef struct { uint8_t unknown_0x00[0x74]; uint32_t size, unknown_0x78, parts, unknown_0x80, effects; } BuildingType;
_Static_assert(offsetof(BuildingType, effects) == 0x84, "BuildingType layout");

static bool is_in_state(uint32_t state, uint32_t name)
{
    return state && GUEST(const NamedPartState, state)->name == name;
}

static int32_t building_part_count(const Building *building)
{
    return (int32_t)GUEST_U32(GUEST(const BuildingType, building->type)->parts);
}

static uint32_t building_part(const Building *building, int32_t index)
{
    return building->parts + (uint32_t)index * (uint32_t)sizeof(DamagePart);
}

/* ask a part for a state it has, by name, and let it change now */
static void part_go_to_state(uint32_t part_va, uint32_t name)
{
    PartStateMachine *machine = &GUEST(BuildingPart, part_va)->machine;
    const uint32_t owner_and_step[2] = { part_va, 0 };
    for (uint32_t k = 0; k < machine->count; k++) {
        const uint32_t state = machine->states + k * (uint32_t)sizeof(PartStateEntry);
        if (GUEST(const PartStateEntry, state)->name == name) {
            machine->requested = state;
            guest_thiscall(PART_STATE_STEP_VA, part_va + (uint32_t)offsetof(BuildingPart, machine), 2, owner_and_step);
            return;
        }
    }
}

/* 0x00043270: destroy a building. One that is down with all its parts down has fallen first. It leaves the keeper
 * of buildings and the live objects, is taken apart, and what its base holds goes last. */
#define BUILDING_VTABLE        0x00229328u
#define BUILDING_VTABLE_0x10   0x00229314u
#define BUILDING_VTABLE_0x14   0x00225C90u
#define BUILDING_VTABLE_0x18   0x0022C8A0u
#define BUILDING_VTABLE_0xBC   0x002292B8u
#define BUILDING_VTABLE_0xC0   0x00229248u

static bool building_parts_are_down(const Building *building)
{
    const uint32_t part_class = BUILDING_PART_CLASS;
    for (int32_t i = 0; i < building_part_count(building); i++) {
        const uint32_t part = building_part(building, i);
        if (part && (uint8_t)guest_thiscall(GUEST(const BuildingPartVtable, GUEST_U32(part))->is_a, part, 1, &part_class)
            && !is_in_state(GUEST(const BuildingPart, part)->machine.current, BUILDING_FALLEN))
            return false;
    }
    return true;
}

static void building_destroy(uint32_t building_va)
{
    Building *building = GUEST(Building, building_va);
    const uint32_t component = building_va + (uint32_t)offsetof(Building, vtable_0xBC);
    building->vtable = BUILDING_VTABLE;
    building->vtable_0x10 = BUILDING_VTABLE_0x10;
    building->vtable_0x14 = BUILDING_VTABLE_0x14;
    building->vtable_0x18 = BUILDING_VTABLE_0x18;
    building->vtable_0xBC = BUILDING_VTABLE_0xBC;
    building->vtable_0xC0 = BUILDING_VTABLE_0xC0;
    if (is_in_state(building->state, BUILDING_FALLEN) && building_parts_are_down(building))
        guest_thiscall(BUILDING_HAS_FALLEN_VA, building_va, 0, NULL);
    guest_thiscall(BUILDINGS_LEAVE_VA, GUEST_U32(BUILDINGS_VA), 1, &building_va);
    guest_thiscall(LIVE_OBJECTS_LEAVE_VA, GUEST_U32(LIVE_OBJECTS_VA), 1, &component);
    guest_thiscall(BUILDING_DISMANTLE_VA, building_va, 0, NULL);
    const uint32_t sound = building->sound;
    if (sound) {
        damage_object_destroy(sound, 1);
        building->sound = 0;
    }
    building->unknown_0x108 = 0;
    guest_thiscall(SCENE_OBJECT_DESTROY_VA, building_va, 0, NULL);
}

/* thiscall, no arguments, plain ret (its last call is a jump in the original); up to four saved registers; no
 * result: health_writes_decline */
void health_glue_building_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    building_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000439A0: go over a building's effects that are not done and whose type asks for a sound: with a sound of the
 * building's own, look among its voices for the one the effect waits for and hand it over; without, start the
 * effect with the second voice of the sound it has itself, when that is of a kind that has voices. */
#define EFFECT_IS_DONE_VA      0x0004A330u   /* thiscall () -> al: byte_5c */
#define EFFECT_START_VA        0x0004A550u   /* thiscall (voice) */
#define VOICE_WITH_NUMBER_VA   0x0012FA90u   /* thiscall on a sound (number) -> voice, or 0 */
#define VOICE_AT_VA            0x0012FAF0u   /* thiscall on a sound (index) -> voice, or 0 */
#define BUILDING_TAKE_VOICE_VA 0x00042FB0u   /* thiscall (voice) */
typedef struct { uint8_t unknown_0x00[0x60]; uint8_t wants_sound; } BuildingEffectType;   /* +0x60 */
typedef struct { uint32_t unknown_0x00, number; } VoiceWanted;                            /* +0x04 */
typedef struct { uint32_t unknown_0x00, kind; uint8_t unknown_0x08[0x50]; uint32_t voice; } VoicedSound;   /* +0x04, +0x58 */
_Static_assert(offsetof(VoicedSound, voice) == 0x58, "VoicedSound layout");
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t type;               /* +0x0C  BuildingEffectType * */
    uint8_t  unknown_0x10[0x24];
    uint32_t sound;              /* +0x34  VoicedSound * */
    uint8_t  unknown_0x38[4];
    uint32_t wanted;             /* +0x3C  VoiceWanted * */
} BuildingEffect;
_Static_assert(offsetof(BuildingEffect, sound) == 0x34, "BuildingEffect layout");
_Static_assert(offsetof(BuildingEffect, wanted) == 0x3C, "BuildingEffect layout");

static bool sound_kind_has_voices(uint32_t kind) { return kind == 5 || kind == 6 || kind == 8; }

static void building_hand_voice(uint32_t building_va, const BuildingEffect *effect)
{
    const Building *building = GUEST(const Building, building_va);
    const uint32_t number = GUEST(const VoiceWanted, effect->wanted)->number, voice_class = BUILDING_SOUND_CLASS;
    const uint32_t voice = guest_thiscall(VOICE_WITH_NUMBER_VA, building->sound, 1, &number);
    if (voice && (uint8_t)guest_thiscall(GUEST(const BuildingPartVtable, GUEST_U32(voice))->is_a, voice, 1, &voice_class))
        guest_thiscall(BUILDING_TAKE_VOICE_VA, building_va, 1, &voice);
    GUEST(VoicedSound, building->sound)->voice = 0;
}

static void building_start_effect(const Building *building, int32_t index)
{
    const uint32_t effect = GUEST(const uint32_t, building->effects)[index];
    const uint32_t sound = GUEST(const BuildingEffect, effect)->sound, second = 1;
    if (!sound_kind_has_voices(GUEST(const VoicedSound, sound)->kind))
        return;
    const uint32_t voice = guest_thiscall(VOICE_AT_VA, sound, 1, &second);
    guest_thiscall(EFFECT_START_VA, GUEST(const uint32_t, building->effects)[index], 1, &voice);
    GUEST(VoicedSound, sound)->voice = 0;
}

static void building_effects_sound(uint32_t building_va)
{
    const Building *building = GUEST(const Building, building_va);
    if (!GUEST(const BuildingType, building->type)->effects)
        return;
    for (int32_t i = 0; i < (int32_t)GUEST_U32(GUEST(const BuildingType, building->type)->effects); i++) {
        const uint32_t asked = GUEST(const uint32_t, building->effects)[i];
        if (!asked || (uint8_t)guest_thiscall(EFFECT_IS_DONE_VA, asked, 0, NULL))
            continue;
        const BuildingEffect *effect = GUEST(const BuildingEffect, GUEST(const uint32_t, building->effects)[i]);
        if (!GUEST(const BuildingEffectType, effect->type)->wants_sound)
            continue;
        if (building->sound)
            building_hand_voice(building_va, effect);
        else
            building_start_effect(building, i);
    }
}

/* thiscall, no arguments, plain ret; four saved registers; no result: health_writes_decline */
void health_glue_building_effects_sound(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    building_effects_sound(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00044A10 (vtable 0x00229328, slot +0x5C): put a building back as it was left: `fraction` of its health, and
 * what 0x00042C70 made of its parts, two bits each. A part marked dead goes to its lost state; the health the
 * others must have lost is shared out over the damaged ones, each a share of what counts as damaged for it:
 *   left = most * fraction - (what the whole parts have);  share = 1 - left / (what the damaged ones may have)
 * Then it tells the scripts of its fall again. */
#define PART_PIECES_VA         0x00045710u   /* thiscall () -> how many pieces a part has in all */
#define PART_PIECE_OFF_VA      0x00046970u   /* thiscall (piece, how) */
#define PART_PIECE_OFF_HOW     0xD72A979Fu
#define BUILDING_ABS_VA        0x000D41A0u   /* (float); ret 4; ST0: scalar_abs */
#define BUILDING_ZERO_VEC_VA   0x00278BECu

/* within 0 and 1; a NaN becomes 0 */
static float health_share(float share)
{
    const float zero = *GUEST(const float, GAME_FLOAT_0_VA), one = *GUEST(const float, GAME_FLOAT_1_VA);
    if (!(zero < share))
        return zero;
    return share > one ? one : share;
}

static uint32_t health_float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static bool part_marked(uint32_t states, int32_t index, uint32_t mark)
{
    return states & (mark << ((uint32_t)(index * PART_STATE_BITS) & SHIFT_COUNT_BITS));
}

static double building_most_health(uint32_t building_va)
{
    const uint32_t component = building_va + (uint32_t)offsetof(Building, vtable_0xBC);
    guest_thiscall(GUEST(const HealthRatioVtable, GUEST_U32(component))->maximum, component, 0, NULL);
    return guest_pop_st0();
}

static float part_damaged_below(uint32_t part)
{
    return GUEST(const DamagePartType, GUEST(const DamagePart, part)->type)->damaged_below;
}

static float building_damage_share(const Building *building, uint32_t states, double left)
{
    double may_have = *GUEST(const float, GAME_FLOAT_0_VA);
    const int32_t count = building_part_count(building);
    for (int32_t i = 0; i < count; i++) {
        if (part_marked(states, i, PART_DEAD))
            continue;
        if (part_marked(states, i, PART_DAMAGED))
            may_have = x87_add(may_have, part_damaged_below(building_part(building, i)));
        else
            left = x87_sub(left, part_damaged_below(building_part(building, i)));
    }
    const float among = (float)may_have, rest = (float)left;
    const uint32_t among_bits = health_float_bits(among);
    guest_thiscall(BUILDING_ABS_VA, 0, 1, &among_bits);
    const bool nothing = guest_pop_st0() <= *GUEST(const float, PART_DEAD_BELOW_VA);
    const double ratio = nothing ? (double)rest : x87_div(rest, among);
    return health_share((float)x87_sub(*GUEST(const float, GAME_FLOAT_1_VA), ratio));
}

/* The bytes between the record's flags and what follows them are left as they were (kept). */
static void building_damage_part(const Building *building, int32_t index, float share, uint32_t record_va)
{
    DamageRecord *record = GUEST(DamageRecord, record_va);
    const uint32_t part = building_part(building, index), how = PART_PIECE_OFF_HOW;
    record->amount = (float)x87_mul(share, part_damaged_below(part));
    record->vec_0x0C = record->vec_0x18 = record->vec_0x28 = record->vec_0x34 = *GUEST(const DamageVec3, BUILDING_ZERO_VEC_VA);
    record->source_va = 0;
    record->kind = -1;
    record->flag_0x24 = record->flag_0x25 = record->flag_0x40 = 0;
    record->handle_0x44 = record->handle_0x48 = record->handle_va = 0;
    guest_thiscall(GUEST(const BuildingPartVtable, GUEST_U32(part))->take_damage, part, 1, &record_va);
    const int32_t pieces = (int32_t)guest_thiscall(PART_PIECES_VA, building_part(building, index), 0, NULL);
    for (int32_t piece = 0; piece < pieces; piece++) {
        const uint32_t args[2] = { (uint32_t)piece, how };
        guest_thiscall(PART_PIECE_OFF_VA, building_part(building, index), 2, args);
    }
}

static void building_enter_state_for(uint32_t building_va, float fraction)
{
    uint32_t name = BUILDING_WHOLE;
    if (fraction == *GUEST(const float, GAME_FLOAT_0_VA))
        name = BUILDING_DESTROYED;
    else if (fraction < *GUEST(const float, GAME_FLOAT_1_VA))
        name = BUILDING_DAMAGED;
    guest_thiscall(BUILDING_STATE_ENTER_VA, building_va, 1, &name);
}

static void building_restore(uint32_t building_va, uint32_t states, float *fraction, uint32_t record_va)
{
    Building *building = GUEST(Building, building_va);
    building->tells = 0;
    *fraction = health_share(*fraction);                        /* the argument's slot is reused (kept) */
    building->health = (float)x87_mul(building_most_health(building_va), *fraction);
    building_enter_state_for(building_va, *fraction);
    if (!is_in_state(building->state, BUILDING_DESTROYED)) {
        const double left = x87_mul(building_most_health(building_va), *fraction);
        const float share = building_damage_share(building, states, left);
        *fraction = share;
        for (int32_t i = 0; i < building_part_count(building); i++) {
            const uint32_t part = building_part(building, i);
            if (part_marked(states, i, PART_DEAD)) {
                if (!is_in_state(GUEST(const BuildingPart, part)->machine.current, PART_LOST))
                    part_go_to_state(part, PART_LOST);
            } else if (part_marked(states, i, PART_DAMAGED)) {
                building_damage_part(building, i, share, record_va);
            }
        }
    }
    building->tells = 1;
}

/* thiscall (states, fraction), ret 8; 0x54 bytes of locals, the record 4 above the lowest, and four saved
 * registers; no result: health_writes_decline */
void health_glue_building_restore(void)
{
    const uint32_t entry = g_esp, states = guest_arg(0);
    g_esp = entry - 0x64u;
    building_restore(g_ecx, states, GUEST(float, entry + 8u), entry - (uint32_t)sizeof(DamageRecord));
    g_esp = entry;
    guest_return(8);
}

/* ---- the keeper of the buildings ([0x0025AB74]) ---- */
typedef struct { uint8_t is_borrowed, unused[3]; uint32_t count, capacity, data; } KeptPointers;
typedef struct { uint32_t damaged, destroyed, looked_at, effects_playing, falling; } BuildingCounts;
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint8_t  flag_0x10;          /* +0x10 */
    uint8_t  unknown_0x11[3];
    int32_t  whole_0x14;         /* +0x14  what the scripts set, by names that are not known */
    float    place_0x18[3];      /* +0x18 */
    float    part_0x24, part_0x28;                        /* +0x24  parts of a whole: given in hundredths */
    float    value_0x2C[3];      /* +0x2C */
    float    part_0x38, part_0x3C;                        /* +0x38 */
    int32_t  whole_0x40;         /* +0x40 */
    float    value_0x44[3];      /* +0x44 */
    int32_t  whole_0x50, whole_0x54;                      /* +0x50 */
    float    value_0x58[8];      /* +0x58 */
    float    part_0x78, part_0x7C;                        /* +0x78 */
    BuildingCounts counts;       /* +0x80  of this step */
    uint32_t function;           /* +0x94  the registry's reference to a Lua function */
    uint32_t unknown_0x98;
    int32_t  building_count;     /* +0x9C */
    uint32_t unknown_0xA0;
    uint32_t buildings;          /* +0xA4  Building *[] */
    KeptPointers falling;        /* +0xA8  parts */
} BuildingKeeper;
_Static_assert(offsetof(BuildingKeeper, part_0x38) == 0x38, "BuildingKeeper layout");
_Static_assert(offsetof(BuildingKeeper, value_0x58) == 0x58, "BuildingKeeper layout");
_Static_assert(offsetof(BuildingKeeper, counts) == 0x80, "BuildingKeeper layout");
_Static_assert(offsetof(BuildingKeeper, function) == 0x94, "BuildingKeeper layout");
_Static_assert(offsetof(BuildingKeeper, building_count) == 0x9C, "BuildingKeeper layout");
_Static_assert(offsetof(BuildingKeeper, falling) == 0xA8, "BuildingKeeper layout");
typedef struct {
    uint8_t  unknown_0x0000[8];
    uint32_t frame;              /* +0x0008  how many so far */
    uint8_t  unknown_0x000C[0x303A];
    uint8_t  steps_all;          /* +0x3046  step them in every state */
    uint8_t  unknown_0x3047;
    uint32_t lua;                /* +0x3048 */
} BuildingWorld;
_Static_assert(offsetof(BuildingWorld, steps_all) == 0x3046, "BuildingWorld layout");
_Static_assert(offsetof(BuildingWorld, lua) == 0x3048, "BuildingWorld layout");

/* 0x00049CE0: step the buildings and count them. Each tells of a changed view every tenth frame, a busy one every
 * fifth, in turn; what a busy one or a fallen one shows is stepped, and so is the building unless it is whole or
 * destroyed. Parts found falling then fall for good, and the large busy damaged ones look after their parts. */
#define COUNTS_CLEAR_VA        0x000D51D0u   /* ecx = where, edx = the byte, (bytes): mem_fill */
#define KEPT_POINTERS_ERASE_VA 0x00111BD0u   /* thiscall (first, stop): dword_array_erase_a */
#define BUILDING_VIEW_NOTE_VA  0x00043C20u   /* both: thiscall (dt) */
#define BUILDING_LOOKS_STEP_VA 0x000428F0u
#define BUILDING_LARGE_STEP_VA 0x000440A0u   /* thiscall () */
enum { BUILDING_TURN = 10, BUILDING_TURN_BUSY = 5 };
typedef struct { uint8_t unknown_0x00[0x80]; uint32_t step; } BuildingVtable;             /* +0x80  (dt) */

static uint32_t kept_building(const BuildingKeeper *keeper, int32_t index)
{
    return GUEST(const uint32_t, keeper->buildings)[index];
}

static const BuildingWorld *building_world(void) { return GUEST(const BuildingWorld, GUEST_U32(BUILDING_WORLD_VA)); }

static void building_step_counted(BuildingKeeper *keeper, int32_t index, uint32_t dt)
{
    uint32_t building_va = kept_building(keeper, index);
    const Building *building = GUEST(const Building, building_va);
    if (!building->busy && !is_in_state(building->state, BUILDING_FALLEN))
        return;
    guest_thiscall(BUILDING_LOOKS_STEP_VA, building_va, 1, &dt);
    keeper->counts.looked_at++;
    building_va = kept_building(keeper, index);
    building = GUEST(const Building, building_va);
    if ((is_in_state(building->state, BUILDING_WHOLE) || is_in_state(building->state, BUILDING_DESTROYED))
        && !building_world()->steps_all)
        return;
    guest_thiscall(GUEST(const BuildingVtable, building->vtable)->step, building_va, 1, &dt);
    building = GUEST(const Building, kept_building(keeper, index));
    keeper->counts.effects_playing += building->effects_playing;
    if (is_in_state(building->state, BUILDING_DAMAGED))
        keeper->counts.damaged++;
    else if (is_in_state(building->state, BUILDING_DESTROYED))
        keeper->counts.destroyed++;
}

static uint32_t kept_pointers_end(const KeptPointers *kept)
{
    return kept->data + kept->count * (uint32_t)sizeof(uint32_t);
}

static void buildings_start_step(uint32_t keeper_va)
{
    const BuildingKeeper *keeper = GUEST(const BuildingKeeper, keeper_va);
    const uint32_t bytes = (uint32_t)sizeof(BuildingCounts);
    guest_call(COUNTS_CLEAR_VA, keeper_va + (uint32_t)offsetof(BuildingKeeper, counts), 0, 1, &bytes);
    const uint32_t all[2] = { keeper->falling.data, kept_pointers_end(&keeper->falling) };
    guest_thiscall(KEPT_POINTERS_ERASE_VA, keeper_va + (uint32_t)offsetof(BuildingKeeper, falling), 2, all);
}

static void falling_parts_fall(BuildingKeeper *keeper)
{
    keeper->counts.falling = keeper->falling.count;
    for (uint32_t at = keeper->falling.data; at != kept_pointers_end(&keeper->falling); at += (uint32_t)sizeof(uint32_t))
        if (is_in_state(GUEST(const BuildingPart, GUEST_U32(at))->machine.current, PART_FALLING))
            part_go_to_state(GUEST_U32(at), BUILDING_FALLEN);
}

static void buildings_step(uint32_t keeper_va, uint32_t dt)
{
    BuildingKeeper *keeper = GUEST(BuildingKeeper, keeper_va);
    buildings_start_step(keeper_va);
    const uint32_t frame = building_world()->frame;
    for (int32_t i = 0; i < keeper->building_count; i++) {
        const uint32_t building = kept_building(keeper, i);
        const uint32_t turn = GUEST(const Building, building)->busy ? BUILDING_TURN_BUSY : BUILDING_TURN;
        if (!frame || frame % turn == (uint32_t)i % turn)
            guest_thiscall(BUILDING_VIEW_NOTE_VA, building, 1, &dt);
        building_step_counted(keeper, i, dt);
    }
    falling_parts_fall(keeper);
    for (int32_t i = 0; i < keeper->building_count; i++) {
        const uint32_t building_va = kept_building(keeper, i);
        const Building *building = GUEST(const Building, building_va);
        if (GUEST(const BuildingType, building->type)->size == BUILDING_LARGE
            && is_in_state(building->state, BUILDING_DAMAGED) && building->busy)
            guest_thiscall(BUILDING_LARGE_STEP_VA, building_va, 0, NULL);
    }
}

/* thiscall (dt), ret 4; a local and four saved registers; no result: health_writes_decline */
void health_glue_buildings_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 20u;
    buildings_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* 0x00049320: keep the Lua function at a place on a script's stack; the one kept before is let go. */
#define FUNCTION_LET_GO_VA     0x00139270u   /* thiscall on the Lua state (reference): lua_unref_checked */
#define FUNCTION_KEEP_VA       0x00139530u   /* thiscall on the Lua state (index) -> reference */

static void buildings_keep_function(BuildingKeeper *keeper, uint32_t index)
{
    const uint32_t lua = building_world()->lua, before = keeper->function;
    guest_thiscall(FUNCTION_LET_GO_VA, lua, 1, &before);
    keeper->function = guest_thiscall(FUNCTION_KEEP_VA, lua, 1, &index);
}

/* thiscall (index), ret 4, two saved registers; no caller reads a result: health_writes_decline */
void health_glue_buildings_keep_function(void)
{
    const uint32_t entry = g_esp, index = guest_arg(0);
    g_esp = entry - 8u;
    buildings_keep_function(GUEST(BuildingKeeper, g_ecx), index);
    g_esp = entry;
    guest_return(4);
}

/* 0x00048FD0: a script sets one of the keeper's values, by the name's CRC, from its second argument on: a number, a
 * number in hundredths (two of them never below 1e-6), a whole number, a yes or no, or a place. One name takes no
 * argument and sets 0.05. Any other name is passed over. */
#define SETTING_NUMBER_VA      0x00139510u   /* all: thiscall on the Lua state (index): the number, in ST0 */
#define SETTING_WHOLE_VA       0x001394F0u   /* the whole number, in eax */
#define SETTING_IS_NIL_VA      0x00139490u   /* lua_is_nil, in al */
#define SETTING_HUNDREDTH_VA   0x00226E38u   /* 0.01 */
#define SETTING_LEAST_VA       0x00229538u   /* 1e-6 */
#define SETTING_FIXED          0.05f
enum { SETTING_ARGUMENT = 2 };
typedef enum { SET_NUMBER, SET_HUNDREDTHS, SET_HUNDREDTHS_ABOVE_0, SET_WHOLE, SET_YES_NO, SET_PLACE, SET_FIXED } SettingKind;
typedef struct { uint32_t name; SettingKind kind; size_t field; } BuildingSetting;
#define SETTING_FIELD(field) offsetof(BuildingKeeper, field)

static const BuildingSetting k_building_settings[] = {
    { 0x375CC234u, SET_YES_NO, SETTING_FIELD(flag_0x10) },      { 0x5E9F1FFCu, SET_WHOLE, SETTING_FIELD(whole_0x14) },
    { 0x0689FC13u, SET_PLACE, SETTING_FIELD(place_0x18) },
    { 0x12AAFA9Bu, SET_HUNDREDTHS_ABOVE_0, SETTING_FIELD(part_0x24) },
    { 0xD94C9009u, SET_HUNDREDTHS_ABOVE_0, SETTING_FIELD(part_0x28) },
    { 0x3ED10F87u, SET_NUMBER, SETTING_FIELD(value_0x2C[0]) },  { 0x4D856F11u, SET_NUMBER, SETTING_FIELD(value_0x2C[1]) },
    { 0x2A263C8Cu, SET_NUMBER, SETTING_FIELD(value_0x2C[2]) },  { 0xD7CB2F73u, SET_HUNDREDTHS, SETTING_FIELD(part_0x38) },
    { 0x695C5053u, SET_HUNDREDTHS, SETTING_FIELD(part_0x3C) },  { 0x690608F3u, SET_WHOLE, SETTING_FIELD(whole_0x40) },
    { 0xEE8F3BDCu, SET_FIXED, SETTING_FIELD(value_0x44[0]) },   { 0x305296CFu, SET_NUMBER, SETTING_FIELD(value_0x44[1]) },
    { 0xE32C6182u, SET_NUMBER, SETTING_FIELD(value_0x44[2]) },  { 0xE6C5FD5Cu, SET_WHOLE, SETTING_FIELD(whole_0x50) },
    { 0x8ADE2B29u, SET_WHOLE, SETTING_FIELD(whole_0x54) },      { 0x9EC38F32u, SET_NUMBER, SETTING_FIELD(value_0x58[0]) },
    { 0xC8976A4Cu, SET_NUMBER, SETTING_FIELD(value_0x58[1]) },  { 0x7B40A5C3u, SET_NUMBER, SETTING_FIELD(value_0x58[2]) },
    { 0x341FBDFAu, SET_NUMBER, SETTING_FIELD(value_0x58[3]) },  { 0xDFA29685u, SET_NUMBER, SETTING_FIELD(value_0x58[4]) },
    { 0xF17EC939u, SET_NUMBER, SETTING_FIELD(value_0x58[5]) },  { 0x56A83AAAu, SET_NUMBER, SETTING_FIELD(value_0x58[6]) },
    { 0x1E5181C0u, SET_NUMBER, SETTING_FIELD(value_0x58[7]) },  { 0x56982AECu, SET_HUNDREDTHS, SETTING_FIELD(part_0x78) },
    { 0xB3F10E21u, SET_HUNDREDTHS, SETTING_FIELD(part_0x7C) },
};

static double setting_number(uint32_t lua, uint32_t index)
{
    guest_thiscall(SETTING_NUMBER_VA, lua, 1, &index);
    return guest_pop_st0();
}

static void building_setting_set(uint32_t field, SettingKind kind, uint32_t lua)
{
    const uint32_t index = SETTING_ARGUMENT;
    if (kind == SET_FIXED) {
        *GUEST(float, field) = SETTING_FIXED;
    } else if (kind == SET_YES_NO) {
        *GUEST(uint8_t, field) = !(uint8_t)guest_thiscall(SETTING_IS_NIL_VA, lua, 1, &index);
    } else if (kind == SET_WHOLE) {
        GUEST_U32(field) = guest_thiscall(SETTING_WHOLE_VA, lua, 1, &index);
    } else if (kind == SET_PLACE) {
        for (uint32_t axis = 0; axis < 3; axis++)
            GUEST(float, field)[axis] = (float)setting_number(lua, SETTING_ARGUMENT + axis);
    } else if (kind == SET_NUMBER) {
        *GUEST(float, field) = (float)setting_number(lua, SETTING_ARGUMENT);
    } else {
        const float least = *GUEST(const float, SETTING_LEAST_VA);
        const double part = x87_mul(setting_number(lua, SETTING_ARGUMENT), *GUEST(const float, SETTING_HUNDREDTH_VA));
        *GUEST(float, field) = kind == SET_HUNDREDTHS_ABOVE_0 && part < least ? least : (float)part;
    }
}

static void buildings_set(uint32_t keeper_va, uint32_t lua, uint32_t name)
{
    for (size_t k = 0; k < sizeof k_building_settings / sizeof *k_building_settings; k++)
        if (k_building_settings[k].name == name)
            building_setting_set(keeper_va + (uint32_t)k_building_settings[k].field, k_building_settings[k].kind, lua);
}

/* thiscall (the Lua state, name), ret 8; up to two saved registers; no result. An argument that is no number is a
 * script error, which has no bound: health_writes_decline. */
void health_glue_buildings_set(void)
{
    const uint32_t entry = g_esp, lua = guest_arg(0), name = guest_arg(1);
    g_esp = entry - 8u;
    buildings_set(g_ecx, lua, name);
    g_esp = entry;
    guest_return(8);
}

/* 0x0004AFE0: let go of what a building's effect is playing: one that goes on and is in its first state is told to
 * end by itself and is still kept; any other is deleted at once. */
#define PLAYED_TARGET_DROP_VA  0x00132240u   /* thiscall () on what its method +0x78 gives */
typedef struct {
    uint32_t unknown_0x00[2];
    uint32_t delete_object;      /* +0x08  (free it too) */
    uint32_t goes_on;            /* +0x0C  () -> bool */
    uint8_t  unknown_0x10[0x30];
    uint32_t end;                /* +0x40  (0, 0) */
    uint32_t state;              /* +0x44  () -> a byte */
    uint8_t  unknown_0x48[0x30];
    uint32_t target;             /* +0x78  (index) -> object */
} PlayedVtable;
_Static_assert(offsetof(PlayedVtable, end) == 0x40, "PlayedVtable layout");
_Static_assert(offsetof(PlayedVtable, target) == 0x78, "PlayedVtable layout");
enum { PLAYED_FIRST_STATE = 1 };

static uint32_t played_ask(uint32_t played, size_t method, unsigned count, const uint32_t *args)
{
    return guest_thiscall(GUEST_U32(GUEST_U32(played) + (uint32_t)method), played, count, args);
}

static void building_effect_release(BuildingEffect *effect)
{
    const uint32_t nothing[2] = { 0, 0 }, free_it_too = 1;
    if (!effect->sound)
        return;
    if ((uint8_t)played_ask(effect->sound, offsetof(PlayedVtable, goes_on), 0, NULL)
        && (uint8_t)played_ask(effect->sound, offsetof(PlayedVtable, state), 0, NULL) == PLAYED_FIRST_STATE) {
        const uint32_t target = played_ask(effect->sound, offsetof(PlayedVtable, target), 1, nothing);
        guest_thiscall(PLAYED_TARGET_DROP_VA, target, 0, NULL);
        played_ask(effect->sound, offsetof(PlayedVtable, end), 2, nothing);
        return;
    }
    if (effect->sound)
        played_ask(effect->sound, offsetof(PlayedVtable, delete_object), 1, &free_it_too);
    effect->sound = 0;
}

/* thiscall, no arguments, one saved register, plain ret; no result: health_writes_decline */
void health_glue_building_effect_release(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    building_effect_release(GUEST(BuildingEffect, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x00043640: give a building the body that others run into, from the resource it is handed: of its own shape (kind 1),
 * or put together from the nodes of its model, its parts and its effects (kind 2). Then the parts' effects that have a
 * piece of that body are told, and the body is put into the world where the building is; last, the world is offered a
 * message about it, which it does nothing with. */
#define BUILDING_BODY_OWN_VA       0x00127D20u   /* registers: building, resource name -> body or 0 */
#define BUILDING_BODY_OF_NODES_VA  0x00130D80u   /* registers: how many nodes, the nodes; (resource name) -> body or 0 */
#define BUILDING_NODES_ALLOC_VA    0x0006B6F0u   /* cdecl (bytes) */
#define BUILDING_NODES_FREE_VA     0x0006B710u   /* cdecl (block) */
#define BUILDING_PIECE_OF_NODE_VA  0x0012FB20u   /* thiscall on the body (node) -> piece, or 0: lookup_paired_48 */
#define BUILDING_PIECE_SHAPE_VA    0x0012C4D0u   /* thiscall on a piece () -> what it has at +0x20 */
#define EFFECT_TAKE_PIECE_VA       0x0004A2B0u   /* thiscall on an effect (piece): object_work_part_set */
#define MESSAGE_ALLOC_A_VA         0x00111470u   /* bytes in ecx: arena_alloc_a */
#define MESSAGE_ALLOC_B_VA         0x001114D0u   /* bytes in ecx: arena_alloc_b */
#define MESSAGE_INIT_VA            0x00111440u   /* thiscall (name) */
#define MESSAGE_REF_INIT_VA        0x001114A0u   /* thiscall (whose, message): arena_ref_init */
#define MESSAGE_VTABLE_VA          0x00229C38u
#define MESSAGE_BUILDING_HAS_BODY  0x78DE52BFu
#define WORLD_OFFERED_VA           0x000C7E80u   /* thiscall on the world (reference): does nothing */
enum { BUILDING_BODY_OWN = 1, BUILDING_BODY_OF_NODES = 2, MESSAGE_BYTES = 8, MESSAGE_REF_BYTES = 0x0C };
typedef struct { uint8_t unknown_0x00[0x4C]; int32_t kind; uint32_t name; } BodyResource; /* +0x4C, +0x50 */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t resource; } BodyResourceHolder;     /* +0x3C */
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t model; uint8_t unknown_0x2C[0xC0]; uint32_t second_model; } BuildingModels;
_Static_assert(offsetof(BuildingModels, second_model) == 0xEC, "BuildingModels layout");  /* +0x28, +0xEC or 0 */
typedef struct { uint32_t node; } BuildingModel;
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t node; } BuildingSecondModel;        /* +0x4C */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t node; uint8_t unknown_0x40[0x68]; } BuildingPartNode;   /* +0x3C */
_Static_assert(sizeof(BuildingPartNode) == 0xA8, "BuildingPartNode size");
typedef struct { uint32_t unknown_0x00, name; } BuildingNode;                             /* +0x04 */
typedef struct { uint32_t unknown_0x00, node_name; uint8_t unknown_0x08[0x5C]; } BuildingEffectSpec;          /* +0x04 */
_Static_assert(sizeof(BuildingEffectSpec) == 0x64, "BuildingEffectSpec size");
typedef struct { int32_t count; BuildingEffectSpec spec[1]; } BuildingEffectSpecs;        /* as many as it counts */
typedef struct { int32_t models, parts, effects; } BuildingNodeCounts;
typedef struct { uint8_t unknown_0x000[0x58]; uint32_t unknown_0x58; uint8_t unknown_0x05C[0xF8]; uint8_t is_own; } BuildingBody;
_Static_assert(offsetof(BuildingBody, is_own) == 0x154, "BuildingBody layout");           /* +0x58, +0x154 */
typedef struct { uint32_t position[3], turn[4]; } BuildingPlaceFrame;                     /* floats, as bits */
typedef struct { uint32_t position, turn; } PlacedByVtable;                               /* () -> vec3 *, () -> quaternion * */
typedef struct { uint8_t unknown_0x00[0x54]; uint32_t group, mask; } BodyGroups;          /* +0x54, +0x58: of a type */
typedef struct {
    uint32_t unknown_0x00[2];
    uint32_t delete_object;      /* +0x08  (free it too) */
    uint32_t unknown_0x0C;
    uint32_t set_groups;         /* +0x10  (group, mask, 0) */
    uint32_t unknown_0x14;
    uint32_t set_owner;          /* +0x18  (owner, group) */
    uint32_t set_letters;        /* +0x1C  (name, 7) */
    uint32_t set_user;           /* +0x20  (whose) */
    uint32_t unknown_0x24[4];
    uint32_t set_mask;           /* +0x34  (mask) */
    uint32_t unknown_0x38[2];
    uint32_t put_in;             /* +0x40  (1, at once) */
    uint32_t unknown_0x44;
    uint32_t set_position;       /* +0x48  (vec3 *, 1) */
    uint32_t unknown_0x4C;
    uint32_t set_turn;           /* +0x50  (quaternion *, 1) */
    uint32_t unknown_0x54;
    uint32_t unknown_0x58;       /* +0x58  () */
    uint32_t unknown_0x5C[3];
    uint32_t unknown_0x68;       /* +0x68  (1) */
    uint32_t unknown_0x6C[0x17];
    uint32_t set_kinds;          /* +0xC8  (2, group, mask) */
    uint32_t set_effect;         /* +0xCC  (2, name, letters) */
} WorldBodyVtable;
_Static_assert(offsetof(WorldBodyVtable, set_mask) == 0x34, "WorldBodyVtable layout");
_Static_assert(offsetof(WorldBodyVtable, set_turn) == 0x50, "WorldBodyVtable layout");
_Static_assert(offsetof(WorldBodyVtable, unknown_0x68) == 0x68, "WorldBodyVtable layout");
_Static_assert(offsetof(WorldBodyVtable, set_kinds) == 0xC8, "WorldBodyVtable layout");

static void world_body_do(uint32_t body, size_t method, unsigned count, const uint32_t *arguments)
{
    guest_thiscall(GUEST_U32(GUEST_U32(body) + (uint32_t)method), body, count, arguments);
}
static void world_body_do_1(uint32_t body, size_t method, uint32_t argument) { world_body_do(body, method, 1, &argument); }
static void world_body_do_2(uint32_t body, size_t method, uint32_t first, uint32_t second)
{
    const uint32_t both[2] = { first, second };
    world_body_do(body, method, 2, both);
}

static BuildingNodeCounts building_node_counts(uint32_t building_va)
{
    const Building *building = GUEST(const Building, building_va);
    BuildingNodeCounts counts = { GUEST(const BuildingModels, building_va)->second_model ? 2 : 1, 0, 0 };
    if (building->parts)
        counts.parts = GUEST(const int32_t, GUEST(const BuildingType, building->type)->parts)[0];
    if (building->effects)
        counts.effects = GUEST(const int32_t, GUEST(const BuildingType, building->type)->effects)[0];
    return counts;
}

/* An effect that is not there leaves its node to another with a node of the wanted name: that one's place in the list
 * stands for it (0 when there is none). */
static uint32_t building_missing_effect_node(const Building *building, int32_t missing, const BuildingNodeCounts *counts)
{
    const BuildingEffectSpecs *specs = GUEST(const BuildingEffectSpecs, GUEST(const BuildingType, building->type)->effects);
    const uint32_t wanted = specs->spec[missing].node_name;
    const uint32_t *effects = GUEST(const uint32_t, building->effects);
    for (int32_t i = 0; i < counts->effects; i++) {
        if (effects[i] && GUEST(const BuildingNode, GUEST(const BuildingEffect, effects[i])->wanted)->name == wanted)
            return (uint32_t)(counts->models + counts->parts + i);
    }
    return 0;
}

static void building_nodes_list(uint32_t building_va, const BuildingNodeCounts *counts, uint32_t *list)
{
    const Building *building = GUEST(const Building, building_va);
    const BuildingModels *models = GUEST(const BuildingModels, building_va);
    *list = GUEST(const BuildingModel, models->model)->node;
    if (models->second_model)
        list[1] = GUEST(const BuildingSecondModel, models->second_model)->node;
    list += counts->models;
    for (int32_t i = 0; i < counts->parts; i++)
        *list++ = GUEST(const BuildingPartNode, building->parts)[i].node;
    for (int32_t i = 0; i < counts->effects; i++) {
        const uint32_t effect = GUEST(const uint32_t, building->effects)[i];
        *list++ = effect ? GUEST(const BuildingEffect, effect)->wanted : building_missing_effect_node(building, i, counts);
    }
}

static uint32_t building_body_of_nodes(uint32_t building_va, uint32_t holder)
{
    const BuildingNodeCounts counts = building_node_counts(building_va);
    const uint32_t total = (uint32_t)(counts.models + counts.parts + counts.effects);
    const uint32_t bytes = total * (uint32_t)sizeof(uint32_t);
    const uint32_t list = guest_thiscall(BUILDING_NODES_ALLOC_VA, 0, 1, &bytes);
    building_nodes_list(building_va, &counts, GUEST(uint32_t, list));
    const uint32_t name = GUEST(const BodyResource, GUEST(const BodyResourceHolder, holder)->resource)->name;
    const uint32_t body = guest_call(BUILDING_BODY_OF_NODES_VA, total, list, 1, &name);
    GUEST(Building, building_va)->sound = body;
    guest_thiscall(BUILDING_NODES_FREE_VA, 0, 1, &list);
    return body;
}

static void building_effect_offer_piece(const Building *building, int32_t i)
{
    static const uint32_t piece_class = BUILDING_SOUND_CLASS;
    const uint32_t effect = GUEST(const uint32_t, building->effects)[i];
    if (!effect)
        return;
    const uint32_t node = GUEST(const BuildingEffect, effect)->wanted;
    const uint32_t piece = guest_thiscall(BUILDING_PIECE_OF_NODE_VA, building->sound, 1, &node);
    if (piece && (guest_thiscall(GUEST(const BuildingPartVtable, GUEST_U32(piece))->is_a, piece, 1, &piece_class) & 0xFFu)
        && guest_thiscall(BUILDING_PIECE_SHAPE_VA, piece, 0, NULL))
        guest_thiscall(EFFECT_TAKE_PIECE_VA, GUEST(const uint32_t, building->effects)[i], 1, &piece);
}

static void building_effects_take_pieces(const Building *building)
{
    if (!GUEST(const BuildingType, building->type)->effects)
        return;
    for (int32_t i = 0; i < GUEST(const int32_t, GUEST(const BuildingType, building->type)->effects)[0]; i++)
        building_effect_offer_piece(building, i);
    GUEST(BuildingBody, building->sound)->unknown_0x58 = 0;
}

static void building_place_ask(uint32_t building_va, BuildingPlaceFrame *frame)
{
    const uint32_t place = building_va + (uint32_t)offsetof(Building, vtable_0x18);
    const uint32_t position = guest_thiscall(GUEST(const PlacedByVtable, GUEST_U32(place))->position, place, 0, NULL);
    memcpy(frame->position, GUEST(const uint32_t, position), sizeof frame->position);
    const uint32_t turn = guest_thiscall(GUEST(const PlacedByVtable, GUEST_U32(place))->turn, place, 0, NULL);
    memcpy(frame->turn, GUEST(const uint32_t, turn), sizeof frame->turn);
}

/* the body's address is read again for every request, as it was */
static void building_body_put_in(uint32_t building_va, uint32_t frame_va)
{
    typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t groups; } GroupedBuilding;      /* +0x1C */
    const Building *building = GUEST(const Building, building_va);
    const uint32_t holder = building_va + (uint32_t)offsetof(Building, vtable_0xC0);
    const uint32_t position = frame_va + (uint32_t)offsetof(BuildingPlaceFrame, position);
    const uint32_t turn = frame_va + (uint32_t)offsetof(BuildingPlaceFrame, turn);
    building_place_ask(building_va, GUEST(BuildingPlaceFrame, frame_va));
    world_body_do_2(building->sound, offsetof(WorldBodyVtable, set_position), position, 1);
    world_body_do_2(building->sound, offsetof(WorldBodyVtable, set_turn), turn, 1);
    const BodyGroups *groups = GUEST(const BodyGroups, GUEST(const GroupedBuilding, building_va)->groups);
    const uint32_t both[3] = { groups->group, groups->mask, 0 };
    world_body_do(building->sound, offsetof(WorldBodyVtable, set_groups), 3, both);
    const uint32_t group = GUEST(const BodyGroups, GUEST(const GroupedBuilding, building_va)->groups)->group;
    world_body_do_2(building->sound, offsetof(WorldBodyVtable, set_owner), building_va, group);
    world_body_do(building->sound, offsetof(WorldBodyVtable, unknown_0x58), 0, NULL);
    world_body_do_1(building->sound, offsetof(WorldBodyVtable, unknown_0x68), 1);
    world_body_do_2(building->sound, offsetof(WorldBodyVtable, put_in), 1, 0);
    const uint32_t body = building->sound;
    guest_thiscall(GUEST_U32(GUEST_U32(holder)), holder, 1, &body);
}

static void building_body_announce(uint32_t building_va)
{
    static const uint32_t name = MESSAGE_BUILDING_HAS_BODY;
    const uint32_t message = guest_thiscall(MESSAGE_ALLOC_A_VA, MESSAGE_BYTES, 0, NULL);
    if (message) {
        guest_thiscall(MESSAGE_INIT_VA, message, 1, &name);
        GUEST_U32(message) = MESSAGE_VTABLE_VA;
    }
    const uint32_t about[2] = { building_va, message };
    uint32_t reference = guest_thiscall(MESSAGE_ALLOC_B_VA, MESSAGE_REF_BYTES, 0, NULL);
    if (reference)
        reference = guest_thiscall(MESSAGE_REF_INIT_VA, reference, 2, about);
    guest_thiscall(WORLD_OFFERED_VA, GUEST_U32(BUILDING_WORLD_VA), 1, &reference);
}

static void building_body_set(uint32_t building_va, uint32_t holder, uint32_t frame_va)
{
    Building *building = GUEST(Building, building_va);
    const BodyResource *resource = GUEST(const BodyResource, GUEST(const BodyResourceHolder, holder)->resource);
    if (resource->kind == BUILDING_BODY_OWN) {
        building->sound = guest_call(BUILDING_BODY_OWN_VA, building_va, resource->name, 0, NULL);
        GUEST(BuildingBody, building->sound)->is_own = 1;
    } else if (resource->kind == BUILDING_BODY_OF_NODES) {
        building_body_of_nodes(building_va, holder);
    }
    if (building->sound) {
        building_effects_take_pieces(building);
        building_body_put_in(building_va, frame_va);
    }
    building_body_announce(building_va);
}

/* thiscall (resource holder), ret 4; the place at the top of a frame of 0x30 bytes, three saved registers (four while the
 * nodes are listed); the one caller reads no result. What the file calls the building's sound (+0x104) is this body: its
 * pieces were taken for voices. health_writes_decline. */
void health_glue_building_body_set(void)
{
    const uint32_t entry = g_esp, holder = guest_arg(0);
    g_esp = entry - 0x3Cu;
    building_body_set(g_ecx, holder, entry - (uint32_t)sizeof(BuildingPlaceFrame));
    g_esp = entry;
    guest_return(4);
}

/* 0x0004ADC0, 0x0004B740: a building's effect (BuildingEffect) makes itself a body in the world: 0x0004ADC0 the one others
 * run into, from its model or one of its bones; 0x0004B740 a second one for the blasts, from the shapes the list it is
 * handed names for an explosion. Both start by deleting the one there was. */
#define EFFECT_BODY_ALLOC_VA       0x0006B6F0u   /* cdecl (bytes) */
#define EFFECT_BODY_FREE_VA        0x0006B710u   /* cdecl (block) */
#define EFFECT_BODY_CONSTRUCT_VA   0x0010D020u   /* thiscall (owner, model, flags) -> this */
#define EFFECT_BODY_SHAPES_VA      0x0010D4D0u   /* thiscall (names, how many, bone, 0, whole) */
#define EFFECT_BODY_COUNT_VA       0x001248F0u   /* thiscall () -> how many it has: counted_total */
#define EFFECT_BONE_NUMBER_VA      0x000428B0u   /* thiscall on the building (index) -> number, or -1 */
#define EFFECT_MATRIX_TO_TURN_VA   0x000D5710u   /* registers: quaternion out, matrix */
#define EFFECT_TURN_BY_VA          0x000D5D30u   /* registers: out, v; (quaternion) */
#define EFFECT_TURN_TURN_VA        0x000D5A00u   /* registers: out, quaternion; (quaternion) */
#define EFFECT_VEC3_ADD_VA         0x000D4770u   /* registers: out, v; (v) */
#define EFFECT_NAMES_ROOM_VA       0x0005C370u   /* thiscall on the vector (to, from): vector_shift_insert */
#define EFFECT_NAMES_ERASE_VA      0x00011C50u   /* thiscall on the vector (first, last): dword_array_erase_b */
#define EFFECT_LETTERS_MASK_VA     0x00132060u   /* the letters in ecx -> bits: holder_string_class_mask */
#define EFFECT_LETTERS_VA          0x00229810u   /* "w" */
#define SHAPES_FOR_EXPLOSION       0x219C4693u   /* "Explosion" */
#define BODY_GROUP_EXPLOSIONS      0x5CA44322u   /* "explosions" */
enum { EFFECT_BODY_BYTES = 0x40, EFFECT_NAMES_ROOM = 7, EFFECT_LETTERS_COUNT = 7 };
typedef struct {
    uint32_t unknown_0x00, bone_name;   /* +0x04  not 0: no bone is looked up */
    int32_t  bone;               /* +0x08 */
    float    offset[3], turn[4]; /* +0x0C, +0x18 */
    uint8_t  unknown_0x28[0x18];
    int32_t  body_kind;          /* +0x40  1 and 2: it is made by a method of the effect's own */
} EffectPlaceType;
_Static_assert(offsetof(EffectPlaceType, turn) == 0x18, "EffectPlaceType layout");
_Static_assert(offsetof(EffectPlaceType, body_kind) == 0x40, "EffectPlaceType layout");
typedef struct {
    uint32_t vtable, owner;      /* +0x04  the building */
    uint32_t node;               /* +0x08  EffectNode * */
    uint32_t type;               /* +0x0C  EffectPlaceType * */
    uint32_t model;              /* +0x10  its first word: its name */
    uint8_t  unknown_0x14[0x20];
    uint32_t body;               /* +0x34  BuildingEffect.sound */
    uint32_t blast_body;         /* +0x38 */
    uint32_t wanted;
    uint8_t  unknown_0x40;
    uint8_t  is_relative;        /* +0x41  its place is given in the building's own terms */
} BodiedEffect;
_Static_assert(offsetof(BodiedEffect, body) == offsetof(BuildingEffect, sound), "BodiedEffect layout");
_Static_assert(offsetof(BodiedEffect, is_relative) == 0x41, "BodiedEffect layout");
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t make_body; } BodiedEffectVtable;    /* +0x0C  () */
typedef struct { uint8_t unknown_0x00[0x50]; float matrix[3][4]; float position[3]; } EffectNode;             /* +0x50, +0x80 */
_Static_assert(offsetof(EffectNode, position) == 0x80, "EffectNode layout");
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t place, type; } EffectOwner;         /* +0x18, +0x1C */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t flags; uint8_t unknown_0x18[0x3C]; uint32_t group, mask; } EffectOwnerType;
_Static_assert(offsetof(EffectOwnerType, group) == 0x54, "EffectOwnerType layout");       /* +0x14, +0x54, +0x58 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t shapes, joints; } EffectBody;       /* +0x30, +0x34 */
typedef struct {                 /* 0x0004ADC0's frame, 0x48 below the return address */
    float position[3], world_position[3], node_turn[4], turn[4], world_turn[4];
} EffectBodyFrame;
_Static_assert(sizeof(EffectBodyFrame) == 0x48, "EffectBodyFrame size");
#define EFFECT_FRAME(frame_va, member) ((frame_va) + (uint32_t)offsetof(EffectBodyFrame, member))

static uint32_t effect_owner_place(uint32_t owner, bool turn)
{
    const uint32_t place = owner + (uint32_t)offsetof(EffectOwner, place);
    const PlacedByVtable *vtable = GUEST(const PlacedByVtable, GUEST_U32(place));
    return guest_thiscall(turn ? vtable->turn : vtable->position, place, 0, NULL);
}
static const EffectOwnerType *effect_owner_type(uint32_t owner)
{
    return GUEST(const EffectOwnerType, GUEST(const EffectOwner, owner)->type);
}
static void effect_body_delete(uint32_t body)
{
    if (body)
        world_body_do_1(body, offsetof(WorldBodyVtable, delete_object), 1);
}

static uint32_t effect_body_new(const BodiedEffect *effect)
{
    const uint32_t bytes = EFFECT_BODY_BYTES, block = guest_thiscall(EFFECT_BODY_ALLOC_VA, 0, 1, &bytes);
    if (!block)
        return 0;
    const uint32_t flags = (effect_owner_type(effect->owner)->flags >> 5) & 0xFFFFFF01u;
    const uint32_t arguments[3] = { effect->owner, effect->model, flags };
    return guest_thiscall(EFFECT_BODY_CONSTRUCT_VA, block, 3, arguments);
}

static void effect_body_place(const BodiedEffect *effect, uint32_t frame_va)
{
    const uint32_t node = effect->node, node_turn = EFFECT_FRAME(frame_va, node_turn);
    const uint32_t node_position = node + (uint32_t)offsetof(EffectNode, position);
    uint32_t position = EFFECT_FRAME(frame_va, position), turn = EFFECT_FRAME(frame_va, turn);
    guest_call(EFFECT_MATRIX_TO_TURN_VA, node_turn, node + (uint32_t)offsetof(EffectNode, matrix), 0, NULL);
    guest_call(EFFECT_TURN_BY_VA, position, effect->type + (uint32_t)offsetof(EffectPlaceType, offset), 1, &node_turn);
    guest_call(EFFECT_VEC3_ADD_VA, position, position, 1, &node_position);
    guest_call(EFFECT_TURN_TURN_VA, turn, effect->type + (uint32_t)offsetof(EffectPlaceType, turn), 1, &node_turn);
    if (effect->is_relative) {
        const uint32_t world_position = EFFECT_FRAME(frame_va, world_position), world_turn = EFFECT_FRAME(frame_va, world_turn);
        const uint32_t owner_turn = effect_owner_place(effect->owner, true);
        guest_call(EFFECT_TURN_BY_VA, world_position, position, 1, &owner_turn);
        const uint32_t owner_position = effect_owner_place(effect->owner, false);
        guest_call(EFFECT_VEC3_ADD_VA, world_position, world_position, 1, &owner_position);
        const uint32_t turn_again = effect_owner_place(effect->owner, true);
        guest_call(EFFECT_TURN_TURN_VA, world_turn, turn, 1, &turn_again);
        position = world_position;
        turn = world_turn;
    }
    world_body_do_2(effect->body, offsetof(WorldBodyVtable, set_position), position, 1);
    world_body_do_2(effect->body, offsetof(WorldBodyVtable, set_turn), turn, 1);
}

static void effect_body_shape(const BodiedEffect *effect, uint32_t body)
{
    const EffectPlaceType *type = GUEST(const EffectPlaceType, effect->type);
    uint32_t shapes[5] = { 0, 0, 0xFFFFFFFFu, 0, 0 };
    if (!type->bone_name && type->bone >= 0) {
        const uint32_t bone = (uint32_t)type->bone;
        shapes[2] = guest_thiscall(EFFECT_BONE_NUMBER_VA, effect->owner, 1, &bone);
    }
    guest_thiscall(EFFECT_BODY_SHAPES_VA, body, 5, shapes);
}

static bool effect_body_is_empty(uint32_t body)
{
    return !guest_thiscall(EFFECT_BODY_COUNT_VA, body, 0, NULL) && !GUEST(const EffectBody, body)->shapes
        && !GUEST(const EffectBody, body)->joints;
}

static void effect_body_put_in(const BodiedEffect *effect, uint32_t effect_va, uint32_t body)
{
    const EffectOwnerType *type = effect_owner_type(effect->owner);
    const uint32_t kinds[3] = { 2, type->group, type->mask };
    world_body_do(body, offsetof(WorldBodyVtable, set_kinds), 3, kinds);
    world_body_do_2(effect->body, offsetof(WorldBodyVtable, set_owner), effect->owner, effect_owner_type(effect->owner)->group);
    world_body_do_2(effect->body, offsetof(WorldBodyVtable, put_in), 1, 0);
    world_body_do_1(effect->body, offsetof(WorldBodyVtable, set_user), effect_va);
    world_body_do_2(effect->body, offsetof(WorldBodyVtable, set_letters), GUEST_U32(effect->model), EFFECT_LETTERS_COUNT);
    world_body_do_1(effect->body, offsetof(WorldBodyVtable, set_mask), effect_owner_type(effect->owner)->mask);
}

/* `keep_empty`: a body with nothing in it stays, though it is not put into the world */
static void effect_body_make(uint32_t effect_va, bool keep_empty, uint32_t frame_va)
{
    BodiedEffect *effect = GUEST(BodiedEffect, effect_va);
    effect_body_delete(effect->body);
    const int32_t kind = GUEST(const EffectPlaceType, effect->type)->body_kind;
    if (kind == 1 || kind == 2) {
        guest_thiscall(GUEST(const BodiedEffectVtable, effect->vtable)->make_body, effect_va, 0, NULL);
        if (effect->body)
            return;
    }
    const uint32_t body = effect_body_new(effect);
    effect->body = body;
    effect_body_place(effect, frame_va);
    effect_body_shape(effect, body);
    if (!effect_body_is_empty(body)) {
        effect_body_put_in(effect, effect_va, body);
    } else if (!keep_empty) {
        effect_body_delete(effect->body);
        effect->body = 0;
    }
}

/* thiscall (a byte), ret 4; the frame above, two saved registers (a third for a while); no caller reads a result:
 * health_writes_decline */
void health_glue_effect_body_make(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(EffectBodyFrame);
    const bool keep_empty = (guest_arg(0) & 0xFFu) != 0;
    g_esp = frame - 12u;
    effect_body_make(g_ecx, keep_empty, frame);
    g_esp = entry;
    guest_return(4);
}

typedef struct { int32_t count; uint32_t name[1]; } ShapeNames;                           /* as many as it counts */
typedef struct { uint32_t purpose, unknown_0x04[3], names; } ShapeUse;                    /* +0x10  ShapeNames *, or 0 */
typedef struct { int32_t count; ShapeUse use[1]; } ShapeUses;
_Static_assert(sizeof(ShapeUse) == 0x14, "ShapeUse size");
typedef struct { uint32_t count, capacity, block; } NameVector;
typedef struct { NameVector names; float position[3], turn[4]; } BlastFrame;             /* ends at the return address */
_Static_assert(sizeof(BlastFrame) == 0x28, "BlastFrame size");

static void name_vector_append(uint32_t vector_va, uint32_t name)
{
    const NameVector *vector = GUEST(const NameVector, vector_va);
    const uint32_t old_block = vector->block, end = old_block + vector->count * (uint32_t)sizeof(uint32_t);
    const uint32_t room[2] = { end + (uint32_t)sizeof(uint32_t), end };
    guest_thiscall(EFFECT_NAMES_ROOM_VA, vector_va, 2, room);
    const uint32_t place = vector->block + (end - old_block);
    if (place)
        GUEST_U32(place) = name;
}

static void explosion_names_collect(uint32_t uses_va, uint32_t vector_va)
{
    const ShapeUses *uses = GUEST(const ShapeUses, uses_va);
    for (int32_t i = 0; i < uses->count; i++) {
        const uint32_t names_va = uses->use[i].purpose == SHAPES_FOR_EXPLOSION ? uses->use[i].names : 0;
        const ShapeNames *names = GUEST(const ShapeNames, names_va);
        if (!names_va)
            continue;
        for (int32_t k = 0; k < names->count; k++)
            name_vector_append(vector_va, names->name[k]);
    }
}

static uint32_t blast_body_new(const BodiedEffect *effect)
{
    const uint32_t bytes = EFFECT_BODY_BYTES, block = guest_thiscall(EFFECT_BODY_ALLOC_VA, 0, 1, &bytes);
    const uint32_t arguments[3] = { effect->owner, effect->model, 0 };
    return block ? guest_thiscall(EFFECT_BODY_CONSTRUCT_VA, block, 3, arguments) : 0;
}

/* `parked` is the argument's place, which holds the owner's position and then the letters' bits (kept) */
static void blast_body_place(const BodiedEffect *effect, uint32_t body, uint32_t frame_va, uint32_t *parked)
{
    const uint32_t position = frame_va + (uint32_t)offsetof(BlastFrame, position);
    const uint32_t turn = frame_va + (uint32_t)offsetof(BlastFrame, turn);
    *parked = effect_owner_place(effect->owner, false);
    const uint32_t owner_turn = effect_owner_place(effect->owner, true);
    guest_call(EFFECT_TURN_BY_VA, position, effect->type + (uint32_t)offsetof(EffectPlaceType, offset), 1, &owner_turn);
    const uint32_t owner_position = *parked;
    guest_call(EFFECT_VEC3_ADD_VA, position, position, 1, &owner_position);
    world_body_do_2(body, offsetof(WorldBodyVtable, set_position), position, 1);
    guest_call(EFFECT_TURN_TURN_VA, turn, effect->type + (uint32_t)offsetof(EffectPlaceType, turn), 1, &owner_turn);
    world_body_do_2(body, offsetof(WorldBodyVtable, set_turn), turn, 1);
}

static void blast_body_set_up(const BodiedEffect *effect, uint32_t effect_va, uint32_t body, const NameVector *names, uint32_t *parked)
{
    static const uint32_t burst[3] = { 2, BODY_GROUP_EXPLOSIONS, EFFECT_LETTERS_VA };
    *parked = guest_thiscall(EFFECT_LETTERS_MASK_VA, EFFECT_LETTERS_VA, 0, NULL);
    const uint32_t bone = (uint32_t)GUEST(const EffectPlaceType, effect->type)->bone;
    const uint32_t shapes[5] = { names->block, names->count, bone, 0, 1 };
    guest_thiscall(EFFECT_BODY_SHAPES_VA, body, 5, shapes);
    world_body_do(body, offsetof(WorldBodyVtable, set_effect), 3, burst);
    world_body_do_2(body, offsetof(WorldBodyVtable, put_in), 1, 0);
    world_body_do_2(body, offsetof(WorldBodyVtable, set_owner), effect->owner, BODY_GROUP_EXPLOSIONS);
    world_body_do_1(body, offsetof(WorldBodyVtable, set_user), effect_va);
    world_body_do_1(body, offsetof(WorldBodyVtable, set_mask), *parked);
}

static void blast_body_make(uint32_t effect_va, uint32_t uses, uint32_t frame_va, uint32_t *parked)
{
    BodiedEffect *effect = GUEST(BodiedEffect, effect_va);
    NameVector *names = &GUEST(BlastFrame, frame_va)->names;
    const uint32_t names_va = frame_va + (uint32_t)offsetof(BlastFrame, names);
    const uint32_t bytes = EFFECT_NAMES_ROOM * (uint32_t)sizeof(uint32_t);

    effect_body_delete(effect->blast_body);
    effect->blast_body = 0;
    if (!uses)
        return;
    names->count = 0;
    names->capacity = EFFECT_NAMES_ROOM;
    names->block = guest_thiscall(EFFECT_BODY_ALLOC_VA, 0, 1, &bytes);
    explosion_names_collect(uses, names_va);
    const NameVector found = *names;
    if (found.count) {
        const uint32_t body = blast_body_new(effect);
        effect->blast_body = body;
        blast_body_place(effect, body, frame_va, parked);
        blast_body_set_up(effect, effect_va, body, &found, parked);
    }
    const uint32_t all[2] = { found.block, found.block + found.count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(EFFECT_NAMES_ERASE_VA, names_va, 2, all);
    const uint32_t block = names->block;
    guest_thiscall(EFFECT_BODY_FREE_VA, 0, 1, &block);
}

/* thiscall (ShapeUses *, or 0), ret 4; a frame of 0x3C bytes, four saved registers; no caller reads a result:
 * health_writes_decline */
void health_glue_blast_body_make(void)
{
    const uint32_t entry = g_esp, uses = guest_arg(0);
    g_esp = entry - 0x4Cu;
    blast_body_make(g_ecx, uses, entry - (uint32_t)sizeof(BlastFrame), GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}
