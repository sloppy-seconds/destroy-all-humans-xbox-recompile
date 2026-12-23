/*
 * How big something measures for level-of-detail decisions: the global settings
 * (0x00250E60) hold a scale and a bias per axis; the size of an object's extents is
 * measured against them.
 */
#include "readable.h"
#include <stdbool.h>
#include <stdint.h>

#define MEASURE_GLOBALS_VA   0x00250E60u
#define MEASURE_DOUBLE_VA    0x00226194u   /* 2.0f */
#define MEASURE_REDUCED_VA   0x0022ADECu   /* 0.75f */
#define OBJECT_AS_CLASS_VA   0x00111540u   /* ecx -> the object itself, or the one it wraps (not readable yet) */

/* the global settings: a (scale, bias) pair for the first and third extents, then another
 * for the second */
typedef struct {
    uint8_t unknown_0x00[0x280];
    float   scale_first;        /* +0x280 */
    float   bias_first;         /* +0x284 */
    float   scale_second;       /* +0x288 */
    float   bias_second;        /* +0x28C */
} MeasureGlobals;
_Static_assert(offsetof(MeasureGlobals, scale_first) == 0x280, "MeasureGlobals layout");
_Static_assert(offsetof(MeasureGlobals, bias_second) == 0x28C, "MeasureGlobals layout");

typedef struct {
    uint8_t unknown_0x00[0x90];
    float   first;              /* +0x90 */
    float   second;             /* +0x94 */
    float   third;              /* +0x98 */
} MeasuredExtents;
_Static_assert(offsetof(MeasuredExtents, third) == 0x98, "MeasuredExtents layout");

/* the chains that lead from the measured object to its extents */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t extents; } ExtentsOwner;      /* +0x14 */
typedef struct { uint8_t unknown_0x00[0x04]; uint32_t extents; } ExtentsOwnerAt4;   /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t owner; } ExtentsHolder;       /* +0x18 */
typedef struct { uint32_t holder; } Indirection;
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t indirection; } HasIndirection; /* +0x28 */
_Static_assert(offsetof(ExtentsOwner, extents) == 0x14, "ExtentsOwner layout");
_Static_assert(offsetof(ExtentsOwnerAt4, extents) == 0x04, "ExtentsOwnerAt4 layout");
_Static_assert(offsetof(ExtentsHolder, owner) == 0x18, "ExtentsHolder layout");
_Static_assert(offsetof(HasIndirection, indirection) == 0x28, "HasIndirection layout");

enum { MEASURE_REDUCED = 0x01 };

typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint8_t  flags;             /* +0x08 */
    uint8_t  unknown_0x09[0x33];
    uint32_t wrapped;           /* +0x3C */
    uint32_t direct;            /* +0x40 */
    uint32_t fallback;          /* +0x44 */
} Measured;
_Static_assert(offsetof(Measured, flags) == 0x08, "Measured layout");
_Static_assert(offsetof(Measured, wrapped) == 0x3C, "Measured layout");
_Static_assert(offsetof(Measured, fallback) == 0x44, "Measured layout");

/* the extents to measure: through the direct object's chain, else the fallback's own,
 * else the wrapped object's (resolved by 0x00111540) */
static const MeasuredExtents *measured_extents(const Measured *m)
{
    uint32_t extents;
    if (m->direct) {
        uint32_t holder = GUEST(const Indirection, GUEST(const HasIndirection, m->direct)->indirection)->holder;
        extents = GUEST(const ExtentsOwner, GUEST(const ExtentsHolder, holder)->owner)->extents;
    } else if (m->fallback) {
        extents = m->fallback;
    } else {
        uint32_t object = guest_thiscall(OBJECT_AS_CLASS_VA, m->wrapped, 0, NULL);
        extents = GUEST(const ExtentsOwnerAt4, GUEST(const ExtentsHolder, object)->owner)->extents;
    }
    return GUEST(const MeasuredExtents, extents);
}

/* 0x000AADB0: the squared size measure of an object, x87 rounded at every step:
 *   a = (scale_first * first + bias_first) + third
 *   b = third + (scale_second * second + bias_second)
 *   measure = min(a, b)   (a when b is above it; a is stored as a float first)
 *   when the object's reduced flag is set: measure *= 2.0 - 0.75
 *   result = measure * measure */
static double lod_measure_squared(const Measured *m)
{
    const MeasureGlobals *g = GUEST(const MeasureGlobals, GUEST_U32(MEASURE_GLOBALS_VA));
    const MeasuredExtents *e = measured_extents(m);
    float a = (float)x87_add(x87_add(x87_mul(g->scale_first, e->first), g->bias_first), e->third);
    double b = x87_add(e->third, x87_add(x87_mul(g->scale_second, e->second), g->bias_second));
    double measure = (b > a) ? (double)a : b;
    if (m->flags & MEASURE_REDUCED)
        measure = x87_mul(measure, x87_sub(*GUEST(const float, MEASURE_DOUBLE_VA), *GUEST(const float, MEASURE_REDUCED_VA)));
    return x87_mul(measure, measure);
}

/* thiscall, two arguments the routine ignores; the result is on the x87 stack */
void lod_glue_measure_squared(void)
{
    guest_return_st0(lod_measure_squared(GUEST(const Measured, g_ecx)));
    guest_return(8);
}

int lod_writes_measure_squared(GuestRange *out, int max)
{
    (void)out;
    (void)max;
    return 0;
}
