/*
 * Objects shared by readable routines in more than one file. Layouts are
 * partial (unknown_0xNN is padding); every named field has an offsetof
 * assert.
 */
#ifndef DAH_READABLE_TYPES_OBJECTS_H
#define DAH_READABLE_TYPES_OBJECTS_H

#include "../readable.h"

/* Three values, each with a dirty bit in `dirty`: a 3-float value (bit 1),
 * a 4-word value (bit 2) and a single word (bit 4). Several classes point at
 * one (at +0x10 and at +0x28 among others). What the values are is not known
 * yet. */
enum { DIRTY_VALUE_2C = 1, DIRTY_VALUE_38 = 2, DIRTY_VALUE_48 = 4 };

typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t value_2c[3];        /* +0x2C  floats, copied as bits */
    uint32_t value_38[4];        /* +0x38 */
    uint32_t value_48;           /* +0x48 */
    uint32_t dirty;              /* +0x4C */
} DirtyValues;
_Static_assert(offsetof(DirtyValues, value_2c) == 0x2C, "DirtyValues layout");
_Static_assert(offsetof(DirtyValues, value_38) == 0x38, "DirtyValues layout");
_Static_assert(offsetof(DirtyValues, value_48) == 0x48, "DirtyValues layout");
_Static_assert(offsetof(DirtyValues, dirty) == 0x4C, "DirtyValues layout");

/* A dword array: data pointer and count. */
typedef struct {
    uint32_t data;               /* uint32_t[count] */
    int32_t  count;
} DwordArray;

/* A {key, value} pair of dwords. */
typedef struct { uint32_t key, value; } KeyValuePair;

/* A rigid body's motion state: velocities and centre of mass, four lanes
 * each (w unused). */
typedef struct {
    uint8_t unknown_0x00[0x40];
    float   linear_velocity[4];  /* +0x40 */
    float   angular_velocity[4]; /* +0x50 */
    uint8_t unknown_0x60[0x10];
    float   centre[4];           /* +0x70 */
} RigidBody;
_Static_assert(offsetof(RigidBody, linear_velocity) == 0x40, "RigidBody layout");
_Static_assert(offsetof(RigidBody, angular_velocity) == 0x50, "RigidBody layout");
_Static_assert(offsetof(RigidBody, centre) == 0x70, "RigidBody layout");

/* A model with detail levels: an item at distance d is drawn at level
 * floor(log2(d / s)) + 1, times a factor, clamped to the levels it has,
 * where s = min(scale * size + bias, cap) (scale and bias: LodGlobals). */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint8_t  flags;              /* +0x18  0x40: blend between levels */
    uint8_t  unknown_0x19[0x1F];
    int32_t  levels;             /* +0x38 */
    float    size;               /* +0x3C */
    float    factor;             /* +0x40 */
    uint32_t unknown_0x44;
    float    cap;                /* +0x48 */
} LodModel;
_Static_assert(offsetof(LodModel, flags) == 0x18, "LodModel layout");
_Static_assert(offsetof(LodModel, levels) == 0x38, "LodModel layout");
_Static_assert(offsetof(LodModel, factor) == 0x40, "LodModel layout");
_Static_assert(offsetof(LodModel, cap) == 0x48, "LodModel layout");
enum { LOD_BLEND = 0x40 };

#endif
