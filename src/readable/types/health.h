/*
 * Health: the pool a character's damage component keeps (current and maximum),
 * shared by the routines in health.c. Partial layouts: unknown_0xNN is padding;
 * every named field has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_HEALTH_H
#define DAH_READABLE_TYPES_HEALTH_H

#include "../readable.h"
#include <stddef.h>

/* Current and maximum health, side by side. Changes go through health_change. */
typedef struct {
    float value;                 /* +0x00 */
    float max;                   /* +0x04 */
} HealthPool;
_Static_assert(offsetof(HealthPool, value) == 0x00, "HealthPool.value");
_Static_assert(offsetof(HealthPool, max) == 0x04, "HealthPool.max");

/* A character's damage component (the character's +0xBC). Its vtable reads the
 * pool's value (+8) and maximum (+0xC). */
typedef struct {
    uint32_t   vtable;           /* +0x00 */
    uint8_t    unknown_0x04[0x18];
    HealthPool health;           /* +0x1C */
} DamageComponent;
_Static_assert(offsetof(DamageComponent, health) == 0x1C, "DamageComponent.health");

/* A character, as far as health goes: its damage component. */
typedef struct {
    uint32_t        vtable;      /* +0x00 */
    uint8_t         unknown_0x04[0xB8];
    DamageComponent damage;      /* +0xBC  (so the health pool is at +0xD8) */
} Character;
_Static_assert(offsetof(Character, damage) == 0xBC, "Character.damage");
_Static_assert(offsetof(Character, damage.health) == 0xD8, "Character health pool");

/* The damage component's vtable +0x00: take a damage record (0x0007E8B0 for a
 * character). The record is built by DAMAGE_RECORD_INIT_VA. */
#define DAMAGE_RECORD_INIT_VA 0x00015820u
#define DAMAGE_RECORD_BYTES   0x4Cu        /* the room the original gives it */

/* Below this, health counts as none (0.0001 in the title's constants). */
#define HEALTH_EPSILON_VA 0x002357DCu
#define HEALTH_EPSILON    (*GUEST(const float, HEALTH_EPSILON_VA))

#endif
