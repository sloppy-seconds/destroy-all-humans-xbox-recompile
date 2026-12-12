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

/* A texture animation's nine track cursors (anim.c texture_anim_eval): the
 * key index each track's search resumes from; 1 is the start. */
typedef struct { uint16_t value[9]; } AnimCursors;

/* 0x00093260: rewind all nine to the start, last first. */
static void anim_cursors_reset(AnimCursors *c)
{
    for (int i = 8; i >= 0; i--)
        c->value[i] = 1;
}

void weapons_glue_anim_cursors_reset(void)
{
    anim_cursors_reset(GUEST(AnimCursors, g_ecx));
    g_eax = 1;                           /* residue */
    guest_return(0);
}

int weapons_writes_anim_cursors(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(AnimCursors)); }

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

/* ---------------------------------------------------------------- the power meter */

/* The alien weapon's type record (shared by every weapon of that kind). Values
 * seen for the farm's first on-foot weapon: drain 0.25, recharge 0.6,
 * start 1.0, arc speed 5. */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t max_ammo;           /* +0x1C */
    uint8_t  unknown_0x20[0x20];
    float    drain_per_sec;      /* +0x40 power spent per second of firing */
    float    recharge_per_sec;   /* +0x44 power regained per second after it */
    float    power_to_start;     /* +0x48 a burst starts only at this much power */
} WeaponType;
_Static_assert(offsetof(WeaponType, drain_per_sec) == 0x40, "WeaponType.drain_per_sec");
_Static_assert(offsetof(WeaponType, power_to_start) == 0x48, "WeaponType.power_to_start");

enum WeaponState {
    WEAPON_READY      = 0,       /* full: may start a burst */
    WEAPON_FIRING     = 1,
    WEAPON_STOPPED    = 2,       /* the burst ran out while the trigger was held */
    WEAPON_RECHARGING = 3,
};

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t type_va;            /* +0x10 WeaponType */
    uint32_t unknown_0x14;
    float    power;              /* +0x18 0..1 */
    uint8_t  unknown_0x1C[0x10];
    uint32_t owner_va;           /* +0x2C */
    uint8_t  unknown_0x30[0x14];
    uint8_t  sound[0x150];       /* +0x44 the weapon's sound player */
    uint8_t  effect[0x14];       /* +0x194 */
    int32_t  effect_handle;      /* +0x1A8 -1: none */
    uint8_t  unknown_0x1AC[0x14];
    int32_t  state;              /* +0x1C0 enum WeaponState */
    uint8_t  unknown_0x1C4[0x554];
    uint32_t players_va[4];      /* +0x718 more sound players */
} Weapon;
_Static_assert(offsetof(Weapon, power) == 0x18, "Weapon.power");
_Static_assert(offsetof(Weapon, owner_va) == 0x2C, "Weapon.owner_va");
_Static_assert(offsetof(Weapon, sound) == 0x44, "Weapon.sound");
_Static_assert(offsetof(Weapon, effect) == 0x194, "Weapon.effect");
_Static_assert(offsetof(Weapon, effect_handle) == 0x1A8, "Weapon.effect_handle");
_Static_assert(offsetof(Weapon, state) == 0x1C0, "Weapon.state");
_Static_assert(offsetof(Weapon, players_va) == 0x718, "Weapon.players_va");

typedef struct { uint32_t unknown_0x00; uint32_t id; uint32_t arg; } WeaponMessage;

enum {
    MSG_WEAPON_OVERRIDE = 0xBD7A6353u,   /* handed to the weapon's vtable +0x80 */
    MSG_WEAPON_TICK     = 0xCFB61F0Bu,   /* arg = dt (float): recharge step */
    MSG_WEAPON_SYNC     = 0xD2EB1B81u,   /* refresh the effect, publish power to the owner */
    MSG_SOUND_PASS      = 0xFAA22138u,   /* passed on to the sound players */
};

#define WEAPON_SOUND_MESSAGE_VA 0x0009B7E0u
#define WEAPON_BASE_MESSAGE_VA  0x000980E0u
#define EFFECT_REFRESH_VA       0x000D02F0u
#define EFFECT_SET_VA           0x000D0190u

/* The recharge step: power += recharge x dt, clamped to [0, 1] (NaN -> 0);
 * once it reaches 1 the weapon is ready again. Returns the unclamped sum (the
 * original keeps it in its argument slot). */
static float weapon_recharge(Weapon *w, float dt)
{
    const WeaponType *t = GUEST(const WeaponType, w->type_va);
    float p = (float)x87_add(x87_mul(t->recharge_per_sec, dt), w->power);
    float v;
    if ((x87_compare(0.0, p) & (X87_C0 | X87_C2)) != X87_C0)     /* not 0 < p */
        v = 0.0f;
    else
        v = (x87_compare(p, 1.0) & (X87_C0 | X87_C3)) ? p : 1.0f;
    w->power = v;
    if (!(x87_compare(v, 1.0) & X87_C0))                           /* v >= 1 */
        w->state = WEAPON_READY;
    return p;
}

/* 0x000A8260 (the weapon's message handler). `arg_slot` is where the
 * message pointer was passed: the recharge step leaves its sum there. */
static void weapon_message(Weapon *w, uint32_t w_va, const WeaponMessage *m, uint32_t m_va, float *arg_slot)
{
    switch (m->id) {
    case MSG_WEAPON_OVERRIDE: {
        uint32_t arg = m->arg;
        guest_call(GUEST_U32(GUEST_U32(w_va) + 0x80u), w_va, 0, 1, &arg);
        break;
    }
    case MSG_WEAPON_TICK: {
        float dt;
        memcpy(&dt, &m->arg, 4);
        if (w->state == WEAPON_RECHARGING)
            *arg_slot = weapon_recharge(w, dt);
        break;
    }
    case MSG_WEAPON_SYNC:
        if (w->effect_handle != -1) {
            uint32_t effect_va = w_va + (uint32_t)offsetof(Weapon, effect);
            guest_call(EFFECT_REFRESH_VA, effect_va, 0, 0, NULL);
            uint32_t src = GUEST_U32(w_va + 0x20u) + 0x18u;
            uint32_t value = guest_call(GUEST_U32(GUEST_U32(src)), src, 0, 0, NULL);
            guest_call(EFFECT_SET_VA, effect_va, 0, 1, &value);
            memcpy(GUEST(uint8_t, w->owner_va + 0xD8u), &w->power, 4);   /* the owner shows it */
        }
        break;
    }
    for (int i = 0; i < 4; i++) {
        uint32_t player = w->players_va[i];
        if (*GUEST(uint8_t, player + 0x115u) && m->id == MSG_SOUND_PASS) {
            uint32_t arg = m->arg;
            guest_call(WEAPON_SOUND_MESSAGE_VA, player, 0, 1, &arg);
        }
    }
    if (m->id == MSG_SOUND_PASS) {
        uint32_t arg = m->arg;
        guest_call(WEAPON_SOUND_MESSAGE_VA, w_va + (uint32_t)offsetof(Weapon, sound), 0, 1, &arg);
    }
    guest_call(WEAPON_BASE_MESSAGE_VA, w_va, 0, 1, &m_va);
}

void weapons_glue_weapon_message(void)
{
    uint32_t w = g_ecx, m = guest_arg(0), entry_esp = g_esp;
    g_esp = entry_esp - 0x10u;           /* ebx, esi, edi, ebp saved */
    weapon_message(GUEST(Weapon, w), w, GUEST(const WeaponMessage, m), m, GUEST(float, entry_esp + 4u));
    g_esp = entry_esp;
    guest_return(4);
}

/* Known writes for the recharge tick only: the base handler ignores that id
 * (0x980E0 and 0x111650 act on other ids). Others run the original alone. */
int weapons_writes_weapon_message(GuestRange *out, int max)
{
    if (GUEST_U32(guest_arg(0) + 4u) != MSG_WEAPON_TICK)
        return -1;
    return add_write_range(out, max, 0, g_ecx, offsetof(Weapon, state) + 4u);
}
