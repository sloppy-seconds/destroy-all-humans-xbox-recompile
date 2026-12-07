/*
 * Arrays, stacks, open-addressing tables and slot tables: types and helpers shared by the routines in arrays.c and the ones
 * still in leaves.c. Partial layouts: unknown_0xNN is padding; every named field
 * has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_ARRAYS_H
#define DAH_READABLE_TYPES_ARRAYS_H

#include "../readable.h"
#include "globals.h"
#include "nodes.h"
#include "objects.h"
#include <float.h>
#include <stdbool.h>
#include <string.h>
#include "lists.h"

typedef struct { uint32_t v[4]; } Vec4Bits;

/* A float moved through the x87 (fld then fstp): bit-exact, except that a
 * signalling NaN comes out quiet. The volatile keeps the compiler from
 * folding the round trip away. */
static inline float x87_float_copy(float f)
{
    volatile double d = f;
    return (float)d;
}

#endif
