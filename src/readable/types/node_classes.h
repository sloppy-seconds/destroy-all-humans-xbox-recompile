/*
 * Reference-counted node classes: types and helpers shared by the routines in nodes.c and the ones
 * still in leaves.c. Partial layouts: unknown_0xNN is padding; every named field
 * has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_NODE_CLASSES_H
#define DAH_READABLE_TYPES_NODE_CLASSES_H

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

/* Two node classes (vtables 0x002315F0 and 0x00231B10) share a head after
 * NodeBase: an index (-1 = none), zeros, two values, a pointer to the node
 * itself, and a triple ending in a "lowest" marker (INT32_MIN). */
typedef struct { uint32_t field_0x00, field_0x04; int32_t lowest; } MarkedTriple;

#endif
