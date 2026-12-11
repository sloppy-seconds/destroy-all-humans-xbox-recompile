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

/* Below this, health counts as none (0.0001 in the title's constants). */
#define HEALTH_EPSILON_VA 0x002357DCu
#define HEALTH_EPSILON    (*GUEST(const float, HEALTH_EPSILON_VA))

#endif
