/*
 * Vertex formats.
 *
 * Readable versions of retail routines, shadow-verified against the lifted
 * code (see docs/readable-c-plan.md). Each routine: a readable function on
 * typed structs, a glue that moves arguments and register residue, and the
 * list of guest memory it may write.
 */
#include "readable.h"
#include "types/globals.h"
#include "types/nodes.h"
#include "types/objects.h"
#include <float.h>
#include <stdbool.h>
#include <string.h>
#include "types/lists.h"
#include "types/arrays.h"
#include "types/records.h"
#include "types/handles.h"
#include "types/memory.h"
#include "types/vertex.h"


/* A vertex format: flag bits saying which parts a vertex has, and a base.
 * The parts' sizes in order: 4, 16, 4, 16, then four of 20, then two of 4
 * bytes. */
typedef struct { uint32_t flags; uint32_t base; } VertexFormat;

static uint32_t vertex_parts_size(uint32_t flags, int parts)
{
    static const uint32_t size[10] = { 4, 0x10, 4, 0x10, 0x14, 0x14, 0x14, 0x14, 4, 4 };
    uint32_t sz = 0;
    for (int i = 0; i < parts; i++)
        if (flags & (1u << i))
            sz += size[i];
    return sz;
}

/* 0x0010DB90: the end of the fixed part of a vertex (base + the first five
 * parts' sizes), or 0 unless the format has part 5. */
static uint32_t vertex_part_end(const VertexFormat *f)
{
    return (f->flags & 0x20u) ? f->base + vertex_parts_size(f->flags, 5) : 0u;
}

void vertex_glue_vertex_part_end(void)
{
    const VertexFormat *f = GUEST(VertexFormat, g_ecx);
    g_eax = vertex_part_end(f);
    guest_return(0);
}

/* 0x0010DBD0: vertex_part_end one part further: gated on part 6, and part 5
 * counts. */
static uint32_t vertex_part_end2(const VertexFormat *f)
{
    return (f->flags & 0x40u) ? f->base + vertex_parts_size(f->flags, 6) : 0u;
}

void vertex_glue_vertex_part_end2(void)
{
    const VertexFormat *f = GUEST(VertexFormat, g_ecx);
    g_eax = vertex_part_end2(f);
    guest_return(0);
}

/* 0x0010DAC0: the size of a vertex: all ten parts its format has. */
static uint32_t vertex_size(const VertexFormat *f) { return vertex_parts_size(f->flags, 10); }

void vertex_glue_vertex_size(void)
{
    const VertexFormat *f = GUEST(VertexFormat, g_ecx);
    g_eax = vertex_size(f);
    g_ecx = f->flags;                    /* residue */
    guest_return(0);
}

/* 0x0010DA70: vertex_size (batch 30) without part 9. */
static uint32_t vertex_size_9(const VertexFormat *f) { return vertex_parts_size(f->flags, 9); }

void vertex_glue_vertex_size_9(void)
{
    const VertexFormat *f = GUEST(VertexFormat, g_ecx);
    g_eax = vertex_size_9(f);
    g_ecx = f->flags;                    /* residue */
    guest_return(0);
}
