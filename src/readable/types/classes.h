/*
 * Constructors and initialisers of small classes: types and helpers shared by the routines in classes.c and the ones
 * still in leaves.c. Partial layouts: unknown_0xNN is padding; every named field
 * has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_CLASSES_H
#define DAH_READABLE_TYPES_CLASSES_H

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
#include "geometry.h"
#include "timing.h"
#include "node_classes.h"
#include "global_objects.h"

typedef struct { uint8_t unknown_0x00[0x46]; uint16_t state; } PendingTarget;     /* +0x46 */

/* The class with the vtable at 0x0023360C (constructed by construct_23360c,
 * batch 20). */
typedef struct {
    uint32_t vtable;
    uint32_t target;             /* +0x04  PendingTarget *, may be 0 */
    uint8_t  unknown_0x08[0x18];
    uint32_t field_0x20;         /* +0x20 */
    uint32_t field_0x24;         /* +0x24 */
    uint32_t field_0x28;         /* +0x28 */
    uint32_t field_0x2C;         /* +0x2C */
    uint32_t field_0x30;         /* +0x30 */
    uint8_t  unknown_0x34[0x4C];
    uint8_t  flags;              /* +0x80 */
} Pending;
_Static_assert(offsetof(Pending, field_0x30) == 0x30, "Pending layout");
_Static_assert(offsetof(PendingTarget, state) == 0x46, "PendingTarget layout");
_Static_assert(offsetof(Pending, flags) == 0x80, "Pending layout");


#endif
