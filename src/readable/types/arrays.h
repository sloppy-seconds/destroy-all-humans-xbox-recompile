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


#endif
