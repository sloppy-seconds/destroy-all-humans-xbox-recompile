/*
 * Timers, countdowns, ramps and eased channels: types and helpers shared by the routines in timing.c and the ones
 * still in leaves.c. Partial layouts: unknown_0xNN is padding; every named field
 * has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_TIMING_H
#define DAH_READABLE_TYPES_TIMING_H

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

#define CONST_225C20_F (*GUEST(float, CONST_225C20))     /* 0.0 */

#endif
