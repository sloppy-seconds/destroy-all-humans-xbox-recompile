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

/* 0x000AA7B0 (slot +0x14 of the drawable classes 0x0022AF08 and 0x00230340): a drawable's
 * step of dt. Its timer runs down; one of the kinds 0x1E00000 with flag 0x400 whose format
 * has not been taken over yet takes it over (0x000AA590) once the timer is below -120, and the
 * timer restarts at 0. While flag 0x10000 is set, the object it is attached to fades in: its
 * opacity (method +0x48) goes up by dt, 1.0 at most, and the flag is dropped at 1.0. */
#define FORMAT_TAKE_OVER_VA    0x000AA590u
#define FORMAT_TAKE_AT_VA      0x00230328u       /* -120.0f */
#define DRAWABLE_KINDS_TAKING  0x01E00000u
#define DRAWABLE_MAY_TAKE      0x00000400u
#define DRAWABLE_FADING_IN     0x00010000u

typedef struct {
    uint8_t  unknown_0x00[0x08];
    uint32_t flags;              /* +0x08 */
    uint8_t  unknown_0x0C[0x2C];
    float    timer;              /* +0x38 */
    uint32_t unknown_0x3C;
    uint32_t object;             /* +0x40  FadedObject *, may be 0 */
} SteppedDrawable;
_Static_assert(offsetof(SteppedDrawable, timer) == 0x38, "SteppedDrawable layout");
_Static_assert(offsetof(SteppedDrawable, object) == 0x40, "SteppedDrawable layout");
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x10]; uint32_t looks_vtable; } FadedObject;   /* +0x14 */
_Static_assert(offsetof(FadedObject, looks_vtable) == 0x14, "FadedObject layout");
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t opacity; } FadedObjectVtable;      /* +0x48  () on the x87 */
_Static_assert(offsetof(FadedObjectVtable, opacity) == 0x48, "FadedObjectVtable layout");
typedef struct { uint8_t unknown_0x00[8]; uint32_t set_opacity; } LooksVtable;           /* +0x08  (opacity) */
_Static_assert(offsetof(LooksVtable, set_opacity) == 8, "LooksVtable layout");

static void drawable_fade_in(SteppedDrawable *d, float *opacity)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float dt = *opacity;
    guest_thiscall(GUEST(const FadedObjectVtable, GUEST(const FadedObject, d->object)->vtable)->opacity,
                   d->object, 0, NULL);
    const double raised = x87_add(guest_pop_st0(), dt);
    *opacity = one > raised ? (float)raised : 1.0f;

    const uint32_t looks = d->object + (uint32_t)offsetof(FadedObject, looks_vtable);
    uint32_t bits;
    memcpy(&bits, opacity, sizeof bits);
    guest_thiscall(GUEST(const LooksVtable, GUEST(const FadedObject, d->object)->looks_vtable)->set_opacity,
                   looks, 1, &bits);
    if (*opacity == one)
        d->flags &= ~DRAWABLE_FADING_IN;
}

/* `dt` is the argument's own slot: the raised opacity is left there */
static void drawable_step(SteppedDrawable *d, uint32_t self, float *dt)
{
    d->timer = (float)x87_sub(d->timer, *dt);
    if (!(d->flags & OBJECT_FORMAT_TAKEN) && (d->flags & DRAWABLE_KINDS_TAKING) && (d->flags & DRAWABLE_MAY_TAKE)
        && d->timer < *GUEST(const float, FORMAT_TAKE_AT_VA)) {
        guest_thiscall(FORMAT_TAKE_OVER_VA, self, 0, NULL);
        d->timer = 0.0f;
    }
    if (d->object && (d->flags & DRAWABLE_FADING_IN))
        drawable_fade_in(d, dt);
}

/* thiscall, (dt); ret 4; what eax holds is no result (the object, the flags or a status word,
 * by the path). A local and one saved register lie below the return address. */
void vertex_glue_drawable_step(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 8u;
    drawable_step(GUEST(SteppedDrawable, self), self, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* What the object's classes do with an opacity (0x0010A060, 0x00016E30, 0x0007E2A0) is not
 * bounded: always declined, checked against a recording instead (DAH_READABLE=trace). */
int vertex_writes_drawable_step(GuestRange *out, int max)
{
    (void)out;
    (void)max;
    return -1;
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

/* 0x000AA610: construct the object with the vtable at 0x0022AE78: its id, a vector, a
 * second dword, four fixed-point values (each of the four floats of a colour-like quad
 * scaled by 32768 and converted to an integer) and the defaults of a placed object
 * (counts 1, scales 1.0). The two flag words at +0x08 and +0x0C are both the last
 * argument or 2. */
#define OBJECT_22AE78_VTABLE   0x0022AE78u
#define FIXED_POINT_SCALE_VA   0x002302C4u   /* 32768.0f */
#define CRT_FTOL_VA            0x00139AF0u   /* the runtime's float-to-int, argument and result on the x87 */

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t id;                 /* +0x04 */
    uint32_t flags_0x08;         /* +0x08 */
    uint32_t flags_0x0C;         /* +0x0C */
    uint32_t vector[3];          /* +0x10 */
    uint16_t fixed[4];           /* +0x1C */
    uint32_t field_0x24;         /* +0x24 */
    uint16_t count_0x28;         /* +0x28 */
    uint16_t count_0x2A;         /* +0x2A */
    float    scale_0x2C;         /* +0x2C */
    float    scale_0x30;         /* +0x30 */
    float    scale_0x34;         /* +0x34 */
    uint32_t zero_0x38;          /* +0x38 */
} Object22AE78;
_Static_assert(offsetof(Object22AE78, vector) == 0x10, "Object22AE78 layout");
_Static_assert(offsetof(Object22AE78, fixed) == 0x1C, "Object22AE78 layout");
_Static_assert(offsetof(Object22AE78, zero_0x38) == 0x38, "Object22AE78 layout");
_Static_assert(sizeof(Object22AE78) == 0x3C, "Object22AE78 size");

/* the runtime's float-to-int of (value * 32768); the objects keep its low half */
static int32_t fixed_point_of(float value)
{
    guest_push_st0(x87_mul((double)value, (double)*GUEST(const float, FIXED_POINT_SCALE_VA)));
    return (int32_t)guest_call(CRT_FTOL_VA, 0, 0, 0, NULL);
}

static void object_22ae78_construct(Object22AE78 *o, uint32_t id, const uint32_t vector[3],
                                    const float quad[4], uint32_t field_0x24, uint32_t flags)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    int i;
    o->id = id;
    o->flags_0x08 = flags | 2;
    o->flags_0x0C = flags | 2;
    o->vtable = OBJECT_22AE78_VTABLE;
    for (i = 0; i < 3; i++)
        o->vector[i] = vector[i];
    o->count_0x28 = 1;
    o->count_0x2A = 1;
    o->field_0x24 = field_0x24;
    o->scale_0x2C = one;
    o->scale_0x30 = one;
    o->scale_0x34 = one;
    o->zero_0x38 = 0;
    for (i = 0; i < 4; i++)
        o->fixed[i] = (uint16_t)fixed_point_of(quad[i]);
}

/* thiscall, (id, vector, quad, field, flags); ret 0x14; returns the object */
void vertex_glue_construct_22ae78(void)
{
    uint32_t self = g_ecx;
    object_22ae78_construct(GUEST(Object22AE78, self), guest_arg(0), GUEST(const uint32_t, guest_arg(1)),
                            GUEST(const float, guest_arg(2)), guest_arg(3), guest_arg(4));
    g_eax = self;
    guest_return(20);
}

int vertex_writes_construct_22ae78(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Object22AE78));
}

/* 0x000A9D80: set the four fixed-point values of the same kind of object (the four floats
 * of a quad, each scaled by 32768 and converted, the low half stored). Returns the last
 * conversion, whole (what the original leaves in its result register). */
static int32_t object_22ae78_set_fixed(Object22AE78 *o, const float quad[4])
{
    int32_t last = 0;
    int i;
    for (i = 0; i < 4; i++) {
        last = fixed_point_of(quad[i]);
        o->fixed[i] = (uint16_t)last;
    }
    return last;
}

/* thiscall, (quad by pointer); ret 4; eax = the last conversion */
void vertex_glue_object_22ae78_set_fixed(void)
{
    g_eax = (uint32_t)object_22ae78_set_fixed(GUEST(Object22AE78, g_ecx), GUEST(const float, guest_arg(0)));
    guest_return(4);
}

int vertex_writes_object_22ae78_set_fixed(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Object22AE78, fixed), sizeof(uint16_t[4]));
}

/* 0x0010DCA0: the address just past this buffer's vertex parts (its base at +4 plus
 * vertex_size, 0x0010DAC0) when the format flag's bit 0x400 is set; else zero. */
#define VERTEX_SIZE_VA 0x0010DAC0u

typedef struct { uint32_t flags; uint32_t extra_0x04; } VertexSized;

static uint32_t vertex_sized_total(uint32_t self_va)
{
    const VertexSized *v = GUEST(const VertexSized, self_va);
    if (!(v->flags & 0x400u))
        return 0;
    return guest_thiscall(VERTEX_SIZE_VA, self_va, 0, NULL) + v->extra_0x04;
}

void vertex_glue_vertex_sized_total(void)
{
    g_eax = vertex_sized_total(g_ecx);
    guest_return(0);
}
