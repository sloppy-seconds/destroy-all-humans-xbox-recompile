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
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include "lists.h"
#include "arrays.h"
#include "records.h"
#include "handles.h"

/* A span [lo, hi) that blocks are taken from, at either end (memory.c). */
typedef struct { uint32_t unknown_0x00[2]; uint32_t lo, hi; } Span8;              /* +0x08, +0x0C */
_Static_assert(offsetof(Span8, lo) == 0x08, "Span8.lo");
_Static_assert(offsetof(Span8, hi) == 0x0C, "Span8.hi");
uint32_t span_take(Span8 *s, uint32_t n, bool from_bottom);    /* 0x000D99A0 */

/* A shared string: the data pointer is what objects hold; a 12-byte header
 * before it carries the length (data - 0x0C), the characters the block has room
 * for (data - 8; 0x000B9CD0 stores it) and a reference count (data - 4). */
typedef struct { int32_t length; uint32_t capacity; uint32_t refs; } SharedStringHeader;

static inline SharedStringHeader *shared_string_header(uint32_t data)
{
    return GUEST(SharedStringHeader, data - (uint32_t)sizeof(SharedStringHeader));
}


#endif
