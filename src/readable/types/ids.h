/*
 * Id tests and classification: types and helpers shared by the routines in ids.c and the ones
 * still in leaves.c. Partial layouts: unknown_0xNN is padding; every named field
 * has an offsetof assert.
 */
#ifndef DAH_READABLE_TYPES_IDS_H
#define DAH_READABLE_TYPES_IDS_H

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

typedef struct { uint32_t id; } IdObject;

/* The "is this id one of these" routines (a chain of cmp/je ending in
 * sete al): the answer goes to al only, the rest of eax is the id's. */
static inline bool id_in_set(uint32_t id, const uint32_t *ids, unsigned n)
{
    for (unsigned i = 0; i < n; i++)
        if (id == ids[i])
            return true;
    return false;
}

static inline void glue_id_in_set(const uint32_t *ids, unsigned n)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | id_in_set(id, ids, n);
    guest_return(4);
}


#endif
