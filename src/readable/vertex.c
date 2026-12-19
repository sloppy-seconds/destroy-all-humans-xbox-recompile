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

/* 0x0010DB60: the end of the first four parts of a vertex (base + their sizes), or 0 unless
 * the format has part 4. */
static uint32_t vertex_first_parts_end(const VertexFormat *f)
{
    return (f->flags & 0x10u) ? f->base + vertex_parts_size(f->flags, 4) : 0u;
}

void vertex_glue_vertex_first_parts_end(void)
{
    g_eax = vertex_first_parts_end(GUEST(VertexFormat, g_ecx));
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

/* 0x000AA590: take over what a vertex format block (+0x4C of the object) holds. The block
 * is a flags word and a pointer to its data; the data's fields sit at offsets the flags
 * choose, and the routines that find them (0x0010DB60, 0x0010DC10, 0x0010DCC0, 0x0010DD70)
 * are not readable yet.
 *   flag 0x10 set: the first field (three words) becomes the object's +0x10, and the
 *                  next 8 bytes are copied to +0x1C (0x000D5200);
 *   flag 0x04 set: a field is set to 1.0;
 *   flag 0x80 set: the field found by 0x0010DC10 is written back through 0x0010DD70.
 * The flags are read again before each step (a step may change them). Finally the
 * object's +0x08 flags gain 0x800 and are returned. */
#define FORMAT_FIND_FIRST_VA   0x0010DB60u
#define FORMAT_SET_ONE_VA      0x0010DCC0u
#define FORMAT_FIND_LAST_VA    0x0010DC10u
#define FORMAT_WRITE_LAST_VA   0x0010DD70u
#define MEMORY_COPY_VA         0x000D5200u
#define FORMAT_HAS_FIRST       0x10u
#define FORMAT_HAS_ONE         0x04u
#define FORMAT_HAS_LAST        0x80u
#define OBJECT_FORMAT_TAKEN    0x800u
#define FORMAT_COPY_BYTES      8u

typedef struct { uint32_t flags; uint32_t data; } FormatBlock;
typedef struct {
    uint8_t     unknown_0x00[0x08];
    uint32_t    flags;          /* +0x08 */
    uint8_t     unknown_0x0C[0x04];
    uint32_t    first[3];       /* +0x10 */
    uint8_t     unknown_0x1C[0x08]; /* +0x1C: copied from the format's data */
    uint8_t     unknown_0x24[0x28];
    FormatBlock format;         /* +0x4C */
} FormatOwner;
_Static_assert(offsetof(FormatOwner, flags) == 0x08, "FormatOwner layout");
_Static_assert(offsetof(FormatOwner, first) == 0x10, "FormatOwner layout");
_Static_assert(offsetof(FormatOwner, format) == 0x4C, "FormatOwner layout");

/* the first field of a format's data: three words, then 8 bytes */
typedef struct { uint32_t words[3]; uint8_t tail[FORMAT_COPY_BYTES]; } FormatFirstField;

/* `one_local` is the guest address of a local the original keeps below its pushes */
static uint32_t format_take_over(FormatOwner *o, uint32_t self, uint32_t one_local)
{
    uint32_t block = self + (uint32_t)offsetof(FormatOwner, format);
    if (o->format.flags & FORMAT_HAS_FIRST) {
        uint32_t first_va = guest_thiscall(FORMAT_FIND_FIRST_VA, block, 0, NULL);
        const FormatFirstField *first = GUEST(const FormatFirstField, first_va);
        const uint32_t copy_length = FORMAT_COPY_BYTES;
        o->first[0] = first->words[0];
        o->first[1] = first->words[1];
        o->first[2] = first->words[2];
        guest_call(MEMORY_COPY_VA, self + (uint32_t)offsetof(FormatOwner, unknown_0x1C),
                   first_va + (uint32_t)offsetof(FormatFirstField, tail), 1, &copy_length);
    }
    if (o->format.flags & FORMAT_HAS_ONE) {
        const float one = 1.0f;
        memcpy(GUEST(float, one_local), &one, sizeof one);
        guest_thiscall(FORMAT_SET_ONE_VA, block, 1, &one_local);
    }
    if (o->format.flags & FORMAT_HAS_LAST) {
        uint32_t last = guest_thiscall(FORMAT_FIND_LAST_VA, block, 0, NULL);
        guest_thiscall(FORMAT_WRITE_LAST_VA, block, 1, &last);
    }
    o->flags |= OBJECT_FORMAT_TAKEN;
    return o->flags;
}

/* thiscall, no arguments; eax ends as the object's new flags. The local holding 1.0 is
 * below the pushes. */
void vertex_glue_format_take_over(void)
{
    uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 0xCu;
    g_eax = format_take_over(GUEST(FormatOwner, self), self, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

int vertex_writes_format_take_over(GuestRange *out, int max)
{
    const FormatOwner *o = GUEST(const FormatOwner, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(FormatOwner, flags), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(FormatOwner, first), sizeof(uint32_t) * 3 + FORMAT_COPY_BYTES);
    if (o->format.flags & (FORMAT_HAS_ONE | FORMAT_HAS_LAST))
        n = add_write_range(out, max, n, o->format.data, 0x80);   /* the fields the format's flags choose, at most this far in */
    return n;
}

/* 0x0010DB30: the end of the first two parts of a vertex (base + their sizes), or 0
 * unless the format has part 2. */
static uint32_t vertex_part2_end(const VertexFormat *f)
{
    return (f->flags & 0x04u) ? f->base + vertex_parts_size(f->flags, 2) : 0u;
}

void vertex_glue_vertex_part2_end(void)
{
    g_eax = vertex_part2_end(GUEST(VertexFormat, g_ecx));
    guest_return(0);
}

/* 0x0010DCC0: store the dword at `value_va` into a format's data (the "one" field: it sits after the
 * format's first two parts, which the flags say are there) when the format has the
 * field. Returns whether it stored. */
static bool format_set_one(const FormatBlock *b, uint32_t value_va)
{
    if (!(b->flags & FORMAT_HAS_ONE))
        return false;
    *GUEST(uint32_t, b->data + vertex_parts_size(b->flags, 2)) = *GUEST(const uint32_t, value_va);   /* part sizes: 4 and 16 */
    return true;
}

/* thiscall, one argument (pointer to the dword to store); ret 4. eax is left as the
 * original has it: the data pointer when it stored, the flags word when not. */
void vertex_glue_format_set_one(void)
{
    const FormatBlock *b = GUEST(const FormatBlock, g_ecx);
    bool stored = format_set_one(b, guest_arg(0));
    g_eax = stored ? b->data : b->flags;
    guest_return(4);
}

int vertex_writes_format_set_one(GuestRange *out, int max)
{
    const FormatBlock *b = GUEST(const FormatBlock, g_ecx);
    /* the field is at most 4 + 16 bytes into the data, and a dword wide */
    return add_write_range(out, max, 0, b->data, 0x20);
}
