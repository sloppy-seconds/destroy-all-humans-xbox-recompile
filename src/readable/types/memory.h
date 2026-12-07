/*
 * Memory, strings, bit streams, spans and arenas: types and helpers shared by the routines in memory.c and the ones
 * still in leaves.c. Partial layouts: unknown_0xNN is padding; every named field
 * has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_MEMORY_H
#define DAH_READABLE_TYPES_MEMORY_H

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

/* A shared string: the data pointer is what objects hold; a 12-byte header
 * before it carries the length (data - 0x0C) and a reference count (data -
 * 4). */
typedef struct { int32_t length; uint32_t unknown_0x04; uint32_t refs; } SharedStringHeader;

static inline SharedStringHeader *shared_string_header(uint32_t data)
{
    return GUEST(SharedStringHeader, data - (uint32_t)sizeof(SharedStringHeader));
}


#endif
