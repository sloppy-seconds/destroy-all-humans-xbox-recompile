/*
 * Matrices, segments, interpolation, curves and clamps: types and helpers shared by the routines in geometry.c and the ones
 * still in leaves.c. Partial layouts: unknown_0xNN is padding; every named field
 * has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_GEOMETRY_H
#define DAH_READABLE_TYPES_GEOMETRY_H

#include "../readable.h"
#include "globals.h"
#include "nodes.h"
#include "objects.h"
#include <float.h>
#include <stdbool.h>
#include <string.h>
#include "lists.h"
#include "arrays.h"
#include "records.h"
#include "handles.h"
#include "memory.h"
#include "vertex.h"
#include "ids.h"

#define CONST_ONE_VA 0x00225C28u

#define CONST_225C20 0x00225C20u

/* A class whose methods sit around 0x000F3000-0x000F5000: a height it is
 * measured against, a rate, an accumulator and a crossing fraction. */
typedef struct {
    uint8_t  unknown_0x00[0x34];
    float    height;             /* +0x34 */
    float    rate;               /* +0x38 */
    uint8_t  unknown_0x3C[0x858 - 0x3C];
    float    accumulated;        /* +0x858 */
    uint8_t  unknown_0x85C[0x884 - 0x85C];
    float    fraction;           /* +0x884 */
} HeightCrossing;
_Static_assert(offsetof(HeightCrossing, height) == 0x34, "HeightCrossing layout");
_Static_assert(offsetof(HeightCrossing, rate) == 0x38, "HeightCrossing layout");
_Static_assert(offsetof(HeightCrossing, accumulated) == 0x858, "HeightCrossing layout");
_Static_assert(offsetof(HeightCrossing, fraction) == 0x884, "HeightCrossing layout");

#define CONST_225C28_F (*GUEST(float, CONST_ONE_VA))     /* 1.0 */

/* An object keeping the inverse of a matrix's scale (+0xE0, written by
 * inverse_scale, batch 20) next to two values set together (+0x2C, +0xEC). */
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t field_0x2C;         /* +0x2C */
    uint8_t  unknown_0x30[0xE0 - 0x30];
    float    inverse_scale[3];   /* +0xE0 */
    uint32_t field_0xEC;         /* +0xEC */
} Scaled;
_Static_assert(offsetof(Scaled, field_0x2C) == 0x2C, "Scaled layout");
_Static_assert(offsetof(Scaled, inverse_scale) == 0xE0, "Scaled layout");
_Static_assert(offsetof(Scaled, field_0xEC) == 0xEC, "Scaled layout");

#endif
