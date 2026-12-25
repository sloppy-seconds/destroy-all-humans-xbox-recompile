/*
 * Constructors and initialisers of small classes.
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
#include "types/ids.h"
#include "types/geometry.h"
#include "types/timing.h"
#include "types/node_classes.h"
#include "types/global_objects.h"
#include "types/classes.h"
#include "types/heap.h"


/* 0x000A6F70: initialise a 20-byte record: the three default words at
 * 0x00278BEC (runtime data, copied as bits), then 0 and -1. */
#define DEFAULTS_278BEC_VA 0x00278BECu

typedef struct {
    uint32_t defaults[3];
    uint32_t zero;               /* +0x0C */
    int32_t  index;              /* +0x10  -1 */
} Record278BEC;

static void init_from_278bec(Record278BEC *r)
{
    const uint32_t *d = GUEST(const uint32_t, DEFAULTS_278BEC_VA);
    for (int i = 0; i < 3; i++)
        r->defaults[i] = d[i];
    r->zero = 0;
    r->index = -1;
}

void classes_glue_init_from_278bec(void)
{
    const uint32_t *defaults = GUEST(const uint32_t, DEFAULTS_278BEC_VA);
    init_from_278bec(GUEST(Record278BEC, g_ecx));
    g_eax = g_ecx;
    g_edx = defaults[1];                 /* residue */
    guest_return(0);
}

/* The class with the vtable at 0x00234E24 (base 0x0023407C): an id, three
 * values that default to 0.0, four that default to 1.0, and a flag. */
#define VTABLE_23407C 0x0023407Cu
#define VTABLE_234E24 0x00234E24u

typedef struct {
    uint32_t vtable;
    uint32_t id;                 /* +0x04 */
    uint32_t zeros[3];           /* +0x08  floats, as bits */
    uint32_t unknown_0x14[3];
    uint32_t ones[4];            /* +0x20 */
    uint32_t unknown_0x30[3];
    uint8_t  flag;               /* +0x3C */
} Class234E24;
_Static_assert(offsetof(Class234E24, ones) == 0x20, "Class234E24 layout");
_Static_assert(offsetof(Class234E24, flag) == 0x3C, "Class234E24 layout");

/* 0x000F2630: copy constructor: the base vtable is stored, then the class's
 * own; then id, flag, the ones and the zeros are copied. */
static void copy_construct_234e24(Class234E24 *d, const Class234E24 *s)
{
    d->vtable = VTABLE_23407C;
    d->id = s->id;
    d->vtable = VTABLE_234E24;
    d->flag = s->flag;
    memcpy(d->ones, s->ones, sizeof d->ones);
    memcpy(d->zeros, s->zeros, sizeof d->zeros);
}

void classes_glue_copy_construct_234e24(void)
{
    const Class234E24 *s = GUEST(Class234E24, guest_arg(0));
    copy_construct_234e24(GUEST(Class234E24, g_ecx), s);
    g_eax = g_ecx;
    guest_return(4);
}

int classes_writes_ecx_3d(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x3D); }

/* 0x000E2470: construct the class with the vtable at 0x00234308 from a
 * descriptor. */
#define VTABLE_234308 0x00234308u

typedef struct {
    uint32_t unknown_0x00;
    uint32_t id;                 /* +0x04 */
    uint32_t unknown_0x08[3];
    uint32_t vector[3];          /* +0x14 */
    uint32_t extent[4];          /* +0x20 */
    uint32_t unknown_0x30;       /* +0x30 */
    uint32_t flags;              /* +0x34 */
} Descriptor234308;
typedef struct {
    uint32_t vtable;
    uint32_t id;                 /* +0x04 */
    uint32_t zero_08[4];         /* +0x08 .. +0x14 */
    uint32_t unknown_0x18[2];
    uint32_t vector[3];          /* +0x20 */
    uint32_t flags;              /* +0x2C */
    uint32_t field_0x30;         /* +0x30 */
    uint32_t unknown_0x34[2];
    int32_t  index;              /* +0x3C  -1 */
    uint32_t extent[4];          /* +0x40 */
    uint8_t  unknown_0x50[0x84];
    uint16_t slot;               /* +0xD4  0xFFFF */
    uint8_t  unknown_0xD6[6];
    uint32_t field_0xDC;         /* +0xDC */
    uint32_t field_0xE0;         /* +0xE0 */
} Class234308;
_Static_assert(offsetof(Descriptor234308, flags) == 0x34, "Descriptor234308 layout");
_Static_assert(offsetof(Class234308, flags) == 0x2C, "Class234308 layout");
_Static_assert(offsetof(Class234308, index) == 0x3C, "Class234308 layout");
_Static_assert(offsetof(Class234308, extent) == 0x40, "Class234308 layout");
_Static_assert(offsetof(Class234308, slot) == 0xD4, "Class234308 layout");
_Static_assert(offsetof(Class234308, field_0xE0) == 0xE0, "Class234308 layout");
enum { CLASS_234308_CONSTRUCTED = 0x02 };

static void construct_234308(Class234308 *d, const Descriptor234308 *s)
{
    d->vtable = VTABLE_234308;
    d->index = -1;
    d->id = 0;
    memset(d->zero_08, 0, sizeof d->zero_08);
    d->slot = 0xFFFF;
    d->id = s->id;
    d->flags = s->flags | CLASS_234308_CONSTRUCTED;
    d->field_0x30 = s->unknown_0x30;
    memcpy(d->vector, s->vector, sizeof d->vector);
    memcpy(d->extent, s->extent, sizeof d->extent);
    d->field_0xDC = 0;
    d->field_0xE0 = 0;
}

void classes_glue_construct_234308(void)
{
    const Descriptor234308 *s = GUEST(Descriptor234308, guest_arg(0));
    construct_234308(GUEST(Class234308, g_ecx), s);
    g_eax = g_ecx;
    g_edx = 0;                           /* residue */
    guest_return(4);
}

int classes_writes_ecx_e4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0xE4); }

/* 0x000F25F0: default constructor of Class234E24. */
static void construct_234e24(Class234E24 *d)
{
    uint32_t one = GUEST_U32(CONST_ONE_VA);
    d->vtable = VTABLE_234E24;
    d->id = 0;
    memset(d->zeros, 0, sizeof d->zeros);
    for (int i = 0; i < 4; i++)
        d->ones[i] = one;
    d->flag = 0;
}

void classes_glue_construct_234e24(void)
{
    construct_234e24(GUEST(Class234E24, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}
/* 0x001161B0: reset five fields. */
typedef struct {
    uint8_t  unknown_0x000[0x114];
    uint32_t field_0x114;        /* +0x114 */
    uint32_t field_0x118;        /* +0x118 */
    uint8_t  unknown_0x11C[0x10];
    uint8_t  flag_0x12C;         /* +0x12C */
    uint8_t  flag_0x12D;         /* +0x12D */
    uint8_t  unknown_0x12E[2];
    uint32_t field_0x130;        /* +0x130 */
} Reset114;
_Static_assert(offsetof(Reset114, flag_0x12C) == 0x12C, "Reset114 layout");
_Static_assert(offsetof(Reset114, field_0x130) == 0x130, "Reset114 layout");

static void reset_114(Reset114 *o)
{
    o->flag_0x12D = 0;
    o->flag_0x12C = 0;
    o->field_0x114 = 0;
    o->field_0x118 = 0;
    o->field_0x130 = 0;
}

void classes_glue_reset_114(void) { reset_114(GUEST(Reset114, g_ecx)); g_eax = 0; guest_return(0); }

int classes_writes_ecx_114_20(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x114u, 0x20); }

/* 0x0010E150: constructor of the class with the vtable at 0x00235DC8: an
 * empty list, a value from the argument, and two flags (1, 0). */
#define VTABLE_235DC8 0x00235DC8u

typedef struct { uint32_t next, prev, count; } SmallList;
typedef struct {
    uint32_t  vtable;
    uint32_t  field_0x04;        /* +0x04 */
    SmallList list;              /* +0x08 */
    uint32_t  value;             /* +0x14 */
    uint8_t   flag_0x18;         /* +0x18 */
    uint8_t   flag_0x19;         /* +0x19 */
} Class235DC8;
_Static_assert(offsetof(Class235DC8, value) == 0x14, "Class235DC8 layout");
_Static_assert(offsetof(Class235DC8, flag_0x19) == 0x19, "Class235DC8 layout");

static void construct_235dc8(Class235DC8 *d, uint32_t d_va, uint32_t value)
{
    uint32_t list = d_va + (uint32_t)offsetof(Class235DC8, list);
    d->field_0x04 = 0;
    d->vtable = VTABLE_235DC8;
    d->list.next = list;
    d->list.prev = list;
    d->list.count = 0;
    d->value = value;
    d->flag_0x18 = 1;
    d->flag_0x19 = 0;
}

void classes_glue_construct_235dc8(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);
    construct_235dc8(GUEST(Class235DC8, d), d, g_ecx);
    g_eax = d;
    guest_return(4);
}

int classes_writes_ecx_1a(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x1A); }
/* 0x000C36D0: initialise: everything zero except a "lowest" marker
 * (0x80000000, INT32_MIN) and a flag set to 1. */
typedef struct {
    uint32_t field_0x00;         /* +0x00 */
    uint32_t field_0x04;         /* +0x04 */
    uint8_t  flag;               /* +0x08 */
    uint8_t  unknown_0x09[3];
    uint32_t field_0x0C;         /* +0x0C */
    uint32_t field_0x10;         /* +0x10 */
    int32_t  lowest;             /* +0x14  INT32_MIN */
} InitC36D0;
_Static_assert(offsetof(InitC36D0, lowest) == 0x14, "InitC36D0 layout");

static void init_c36d0(InitC36D0 *o)
{
    o->field_0x0C = 0;
    o->field_0x10 = 0;
    o->lowest = INT32_MIN;
    o->field_0x00 = 0;
    o->field_0x04 = 0;
    o->flag = 1;
}

void classes_glue_init_c36d0(void)
{
    init_c36d0(GUEST(InitC36D0, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

int leaves_writes_ecx_18(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x18); }

/* 0x000E8600: constructor of the class with vtables 0x00234ABC (at +0x00)
 * and 0x00234AB4 (a second base at +0x1C, whose own base vtable 0x00234938
 * is stored there first): three zeros, a 13, and an empty list. */
#define VTABLE_234ABC 0x00234ABCu
#define VTABLE_234AB4 0x00234AB4u
#define VTABLE_234938 0x00234938u

typedef struct {
    uint32_t  vtable;
    uint32_t  zero[3];           /* +0x04 */
    uint32_t  field_0x10;        /* +0x10  13 */
    uint32_t  unknown_0x14;
    uint16_t  field_0x18;        /* +0x18 */
    uint16_t  unknown_0x1A;
    uint32_t  vtable_1c;         /* +0x1C  the second base */
    SmallList list;              /* +0x20 */
} Class234ABC;
_Static_assert(offsetof(Class234ABC, vtable_1c) == 0x1C, "Class234ABC layout");
_Static_assert(offsetof(Class234ABC, list) == 0x20, "Class234ABC layout");

static void construct_234abc(Class234ABC *d, uint32_t d_va)
{
    uint32_t list = d_va + (uint32_t)offsetof(Class234ABC, list);
    memset(d->zero, 0, sizeof d->zero);
    d->field_0x10 = 13u;
    d->field_0x18 = 0;
    d->vtable_1c = VTABLE_234938;
    d->list.next = list;
    d->list.prev = list;
    d->list.count = 0;
    d->vtable = VTABLE_234ABC;
    d->vtable_1c = VTABLE_234AB4;
}

void classes_glue_construct_234abc(void)
{
    uint32_t d = g_ecx;
    construct_234abc(GUEST(Class234ABC, d), d);
    g_eax = d;
    g_edx = 0;                           /* residue: the list */
    g_ecx = d + (uint32_t)offsetof(Class234ABC, list);
    guest_return(0);
}

int leaves_writes_ecx_2c(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x2C); }
/* 0x00035760: constructor: the owner, then zeros and two cleared flags. */
typedef struct {
    uint32_t owner;              /* +0x00 */
    uint32_t zero[3];            /* +0x04 */
    uint8_t  flag_0x10, flag_0x11;
} Owner12;
_Static_assert(offsetof(Owner12, flag_0x11) == 0x11, "Owner12 layout");

static void construct_owner_12(Owner12 *d, uint32_t owner)
{
    d->owner = owner;
    memset(d->zero, 0, sizeof d->zero);
    d->flag_0x10 = 0;
    d->flag_0x11 = 0;
}

void classes_glue_construct_owner_12(void)
{
    construct_owner_12(GUEST(Owner12, g_ecx), guest_arg(0));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(4);
}

int classes_writes_ecx_12x(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x12); }

/* 0x00093C90: constructor: the owner, a scale of 1.0 between zeros, and a
 * flag. */
typedef struct {
    uint32_t owner;              /* +0x00 */
    uint32_t field_0x04;         /* +0x04 */
    float    scale;              /* +0x08  1.0 */
    uint32_t field_0x0C;         /* +0x0C */
    uint8_t  flag;               /* +0x10 */
} OwnerScale;
_Static_assert(offsetof(OwnerScale, flag) == 0x10, "OwnerScale layout");

static void construct_owner_scale(OwnerScale *d, uint32_t owner, uint8_t flag)
{
    d->owner = owner;
    d->field_0x04 = 0;
    d->scale = 1.0f;
    d->field_0x0C = 0;
    d->flag = flag;
}

void classes_glue_construct_owner_scale(void)
{
    uint8_t flag = *GUEST(uint8_t, g_esp + 8u);
    construct_owner_scale(GUEST(OwnerScale, g_ecx), guest_arg(0), flag);
    g_eax = g_ecx;
    guest_return(8);
}

int classes_writes_ecx_11(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x11); }

/* 0x000D3C80: constructor of Pending (the class with the vtable at
 * 0x0023360C, batch 11): two defaults from runtime data (copied as bits),
 * zeros, and no pending flags. */
#define VTABLE_23360C   0x0023360Cu
#define DEFAULT_28_VA   0x00225C3Cu
#define DEFAULT_2C_VA   0x002269F0u

static void construct_23360c(Pending *d)
{
    d->field_0x28 = GUEST_U32(DEFAULT_28_VA);
    d->field_0x2C = GUEST_U32(DEFAULT_2C_VA);
    d->vtable = VTABLE_23360C;
    d->target = 0;
    d->field_0x20 = 0;
    d->field_0x24 = 0;
    d->field_0x30 = 0;
    d->flags = 0;
}

void classes_glue_construct_23360c(void)
{
    construct_23360c(GUEST(Pending, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int classes_writes_ecx_81(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x81); }
/* 0x0011D260: default constructor of the class with the vtable at
 * 0x00236B94: zeros (+0x0C..+0x18 untouched) and an enabled flag. */
#define VTABLE_236B94 0x00236B94u

typedef struct {
    uint32_t vtable;
    uint32_t field_0x04;         /* +0x04 */
    uint32_t field_0x08;         /* +0x08 */
    uint32_t unknown_0x0C[4];
    uint32_t zero[9];            /* +0x1C .. +0x3C */
    uint8_t  enabled;            /* +0x40 */
} Class236B94;
_Static_assert(offsetof(Class236B94, zero) == 0x1C, "Class236B94 layout");
_Static_assert(offsetof(Class236B94, enabled) == 0x40, "Class236B94 layout");

static void construct_236b94(Class236B94 *d)
{
    d->vtable = VTABLE_236B94;
    d->field_0x04 = 0;
    d->field_0x08 = 0;
    memset(d->zero, 0, sizeof d->zero);
    d->enabled = 1;
}

void classes_glue_construct_236b94(void)
{
    construct_236b94(GUEST(Class236B94, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

int classes_writes_ecx_41(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x41); }

/* 0x000FA450: constructor with an owner: an empty list head, zeros, a block
 * of ten floats in a fixed pattern of ones and zeros, and more zeros. */
typedef struct {
    SmallList list;              /* +0x00 */
    uint32_t  owner;             /* +0x0C */
    uint32_t  zero_10[6];        /* +0x10 .. +0x24 */
    uint32_t  pattern[10];       /* +0x28 .. +0x4C  floats, as bits */
    uint32_t  zero_50[8];        /* +0x50 .. +0x6C */
} ClassFA450;
_Static_assert(offsetof(ClassFA450, owner) == 0x0C, "ClassFA450 layout");
_Static_assert(offsetof(ClassFA450, pattern) == 0x28, "ClassFA450 layout");
_Static_assert(sizeof(ClassFA450) == 0x70, "ClassFA450 size");

static void construct_fa450(ClassFA450 *d, uint32_t d_va, uint32_t owner)
{
    static const bool is_one[10] = { 1, 0, 0, 1, 0, 1, 0, 1, 0, 1 };
    uint32_t one = GUEST_U32(CONST_ONE_VA);
    d->owner = owner;
    d->list.next = d_va;
    d->list.prev = d_va;
    d->list.count = 0;
    memset(d->zero_10, 0, sizeof d->zero_10);
    for (int i = 0; i < 10; i++)
        d->pattern[i] = is_one[i] ? one : 0u;
    memset(d->zero_50, 0, sizeof d->zero_50);
}

void classes_glue_construct_fa450(void)
{
    uint32_t d = g_ecx;
    construct_fa450(GUEST(ClassFA450, d), d, guest_arg(0));
    g_eax = d;
    guest_return(4);
}

int classes_writes_ecx_70(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x70); }

/* 0x00121C70: default constructor of the class with the vtable at
 * 0x00236FA8. */
#define VTABLE_236FA8 0x00236FA8u

typedef struct { uint32_t vtable; uint32_t field_0x04; } Class236FA8;

static void construct_236fa8(Class236FA8 *d)
{
    d->vtable = VTABLE_236FA8;
    d->field_0x04 = 0;
}

void classes_glue_construct_236fa8(void) { construct_236fa8(GUEST(Class236FA8, g_ecx)); g_eax = g_ecx; guest_return(0); }
/* 0x0003A4B0 / 0x0003A4F0: constructors of two small classes (vtables
 * 0x00228A40 and 0x00228A50) taking their values by reference. */
#define VTABLE_228A40 0x00228A40u
#define VTABLE_228A50 0x00228A50u

typedef struct { uint32_t vtable; uint32_t a, b; } Class228A40;
typedef struct { uint32_t vtable; uint32_t a; } Class228A50;

static void construct_228a40(Class228A40 *d, const uint32_t *a, const uint32_t *b)
{
    d->vtable = VTABLE_228A40;
    d->a = *a;
    d->b = *b;
}

void classes_glue_construct_228a40(void)
{
    uint32_t b = guest_arg(1);
    construct_228a40(GUEST(Class228A40, g_ecx), GUEST(const uint32_t, guest_arg(0)), GUEST(const uint32_t, b));
    g_eax = g_ecx;
    guest_return(8);
}

int leaves_writes_ecx_12c(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 12); }

static void construct_228a50(Class228A50 *d, const uint32_t *a)
{
    d->vtable = VTABLE_228A50;
    d->a = *a;
}

void classes_glue_construct_228a50(void)
{
    uint32_t a = guest_arg(0);
    construct_228a50(GUEST(Class228A50, g_ecx), GUEST(const uint32_t, a));
    g_eax = g_ecx;
    guest_return(4);
}

/* 0x0003A320: default constructor of the class with the vtable at
 * 0x00226F44: zeros and a cleared flag. */
#define VTABLE_226F44 0x00226F44u

typedef struct { uint32_t vtable; uint32_t field_0x04, field_0x08, field_0x0C; uint8_t flag; } Class226F44;
_Static_assert(offsetof(Class226F44, flag) == 0x10, "Class226F44 layout");

static void construct_226f44(Class226F44 *d)
{
    d->vtable = VTABLE_226F44;
    d->field_0x04 = 0;
    d->field_0x08 = 0;
    d->flag = 0;
    d->field_0x0C = 0;
}

void classes_glue_construct_226f44(void)
{
    construct_226f44(GUEST(Class226F44, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}
/* 0x0011EEA0: reset_114 without field_0x130. */
static void reset_114b(Reset114 *o)
{
    o->flag_0x12D = 0;
    o->flag_0x12C = 0;
    o->field_0x114 = 0;
    o->field_0x118 = 0;
}

void classes_glue_reset_114b(void) { reset_114b(GUEST(Reset114, g_ecx)); g_eax = 0; guest_return(0); }

/* 0x0011D740: three counters back to 1, a fourth to 0, and bit 2 of the
 * flags cleared. */
typedef struct {
    uint8_t  unknown_0x00[0xC4];
    uint16_t counter[4];         /* +0xC4 */
    uint32_t unknown_0xCC;
    uint32_t flags;              /* +0xD0 */
} CountersC4;
_Static_assert(offsetof(CountersC4, counter) == 0xC4, "CountersC4 layout");
_Static_assert(offsetof(CountersC4, flags) == 0xD0, "CountersC4 layout");

static void reset_c4(CountersC4 *o)
{
    o->counter[2] = 1;
    o->counter[1] = 1;
    o->counter[0] = 1;
    o->counter[3] = 0;
    o->flags &= ~4u;
}

void classes_glue_reset_c4(void) { reset_c4(GUEST(CountersC4, g_ecx)); g_eax = 1; guest_return(0); }

int classes_writes_ecx_c4_16(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0xC4u, 16); }
/* 0x0011D500: constructor of the class with the vtable at 0x00236BCC. */
#define VTABLE_236BCC 0x00236BCCu

typedef struct { uint32_t vtable; uint32_t value; } Class236BCC;

static void construct_236bcc(Class236BCC *d, uint32_t value)
{
    d->vtable = VTABLE_236BCC;
    d->value = value;
}

void classes_glue_construct_236bcc(void)
{
    uint32_t d = g_ecx;
    g_ecx = guest_arg(0);                /* residue */
    construct_236bcc(GUEST(Class236BCC, d), g_ecx);
    g_eax = d;
    guest_return(4);
}


/* 0x000E7AC0: default constructor of the class with the vtable at
 * 0x002348F0: zeros, a 3, and more zeros. */
#define VTABLE_2348F0 0x002348F0u

typedef struct {
    uint32_t vtable;
    uint32_t zero[3];            /* +0x04 */
    uint32_t field_0x10;         /* +0x10  3 */
    uint32_t unknown_0x14;
    uint16_t field_0x18;         /* +0x18 */
    uint16_t unknown_0x1A;
    uint32_t unknown_0x1C;
    uint32_t field_0x20;         /* +0x20 */
    uint32_t field_0x24;         /* +0x24 */
} Class2348F0;
_Static_assert(offsetof(Class2348F0, field_0x24) == 0x24, "Class2348F0 layout");

static void construct_2348f0(Class2348F0 *d)
{
    memset(d->zero, 0, sizeof d->zero);
    d->field_0x10 = 3;
    d->field_0x18 = 0;
    d->vtable = VTABLE_2348F0;
    d->field_0x20 = 0;
    d->field_0x24 = 0;
}

void classes_glue_construct_2348f0(void)
{
    construct_2348f0(GUEST(Class2348F0, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

/* 0x00146070: an empty marked triple (batch 23): {0, 0, INT32_MIN}. */
static void init_empty_sentinel(MarkedTriple *t)
{
    t->field_0x00 = 0;
    t->field_0x04 = 0;
    t->lowest = INT32_MIN;
}

void classes_glue_init_empty_sentinel(void) { init_empty_sentinel(GUEST(MarkedTriple, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* 0x0010D940: {INT32_MIN, 0}: a "lowest" marker and a zero. */
typedef struct { int32_t lowest; uint32_t value; } MarkedPair;

static void init_sentinel_pair(MarkedPair *p)
{
    p->lowest = INT32_MIN;
    p->value = 0;
}

void classes_glue_init_sentinel_pair(void) { init_sentinel_pair(GUEST(MarkedPair, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* 0x000605F0: constructor from seven arguments, the first six by
 * reference: four 8-byte values, two 12-byte values, and a word. */
typedef struct {
    uint32_t pair[4][2];         /* +0x00 */
    uint32_t a[3];               /* +0x20 */
    uint32_t b[3];               /* +0x2C */
    uint32_t value;              /* +0x38 */
} From7;
_Static_assert(offsetof(From7, value) == 0x38, "From7 layout");

static void construct_from7(From7 *d, const uint32_t *const pairs[4], const uint32_t *a, const uint32_t *b, uint32_t value)
{
    for (int i = 0; i < 4; i++)
        memcpy(d->pair[i], pairs[i], 8);
    memcpy(d->a, a, 12);
    memcpy(d->b, b, 12);
    d->value = value;
}

void classes_glue_construct_from7(void)
{
    const uint32_t *pairs[4];
    const uint32_t *b = GUEST(const uint32_t, guest_arg(5));
    for (uint32_t i = 0; i < 4; i++)
        pairs[i] = GUEST(const uint32_t, guest_arg(i));
    construct_from7(GUEST(From7, g_ecx), pairs, GUEST(const uint32_t, guest_arg(4)), b, guest_arg(6));
    g_eax = g_ecx;
    guest_return(28);
}
/* 0x0012C060: default constructor of the class with the vtable at
 * 0x002377C8 (base 0x002370A8): an 8, zeros, a 10, two vectors from the
 * defaults at 0x00278BEC and four floats from 0x002509CC (runtime data,
 * copied as bits). */
#define VTABLE_2370A8      0x002370A8u
#define VTABLE_2377C8      0x002377C8u
#define DEFAULTS_2509CC_VA 0x002509CCu

typedef struct {
    uint32_t vtable;
    uint32_t field_0x04;         /* +0x04 */
    uint32_t field_0x08;         /* +0x08  8 */
    uint32_t field_0x0C;         /* +0x0C */
    uint8_t  flag;               /* +0x10 */
    uint8_t  unknown_0x11[3];
    uint32_t vector_a[3];        /* +0x14 */
    uint32_t field_0x20;         /* +0x20 */
    uint16_t field_0x24;         /* +0x24  10 */
    uint16_t unknown_0x26;
    float    field_0x28;         /* +0x28 */
    uint32_t vector_b[3];        /* +0x2C */
    uint32_t values[4];          /* +0x38 */
    uint32_t field_0x48;         /* +0x48 */
} Class2377C8;
_Static_assert(offsetof(Class2377C8, vector_a) == 0x14, "Class2377C8 layout");
_Static_assert(offsetof(Class2377C8, vector_b) == 0x2C, "Class2377C8 layout");
_Static_assert(offsetof(Class2377C8, field_0x48) == 0x48, "Class2377C8 layout");

static void construct_2377c8(Class2377C8 *d)
{
    const uint32_t *defaults = GUEST(const uint32_t, DEFAULTS_278BEC_VA);
    d->vtable = VTABLE_2370A8;
    d->field_0x08 = 8;
    d->field_0x04 = 0;
    d->field_0x0C = 0;
    d->flag = 0;
    memcpy(d->vector_a, defaults, 12);
    d->vtable = VTABLE_2377C8;
    d->field_0x20 = 0;
    d->field_0x24 = 10;
    memset(&d->field_0x28, 0, 4);
    memcpy(d->vector_b, defaults, 12);
    memcpy(d->values, GUEST(const uint32_t, DEFAULTS_2509CC_VA), 16);
    d->field_0x48 = 0;
}

void classes_glue_construct_2377c8(void)
{
    construct_2377c8(GUEST(Class2377C8, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int classes_writes_ecx_4c(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x4C); }

/* 0x00067450: initialise: zeros, then 0.1 and 0.5 (+0x28 untouched). */
typedef struct {
    uint32_t zero[8];            /* +0x00 */
    float    tenth;              /* +0x20  0.1 */
    float    half;               /* +0x24  0.5 */
    uint32_t unknown_0x28;
    uint32_t field_0x2C;         /* +0x2C */
    uint32_t field_0x30;         /* +0x30 */
} Init67450;
_Static_assert(offsetof(Init67450, field_0x30) == 0x30, "Init67450 layout");

static void init_67450(Init67450 *d)
{
    memset(d->zero, 0, sizeof d->zero);
    d->tenth = 0.1f;
    d->half = 0.5f;
    d->field_0x2C = 0;
    d->field_0x30 = 0;
}

void classes_glue_init_67450(void)
{
    init_67450(GUEST(Init67450, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int classes_writes_ecx_34(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x34); }

/* 0x000674F0: initialise an object of a leading dword (cleared) and five 0x38-byte records,
 * each one set up as 0x00067450 does (its last dword is left alone). What the object is is
 * not known yet. */
typedef struct {
    Init67450 initialised;       /* +0x00 */
    uint32_t  unknown_0x34;
} Record67450;
typedef struct {
    uint32_t    first;           /* +0x00 */
    Record67450 records[5];      /* +0x04 */
} Init674F0;
_Static_assert(sizeof(Record67450) == 0x38, "Record67450 size");
_Static_assert(sizeof(Init674F0) == 0x11C, "Init674F0 size");

static void init_674f0(Init674F0 *o)
{
    o->first = 0;
    for (int i = 0; i < 5; i++)
        init_67450(&o->records[i].initialised);
}

/* thiscall, no arguments; eax = this */
void classes_glue_init_674f0(void)
{
    uint32_t self = g_ecx;
    init_674f0(GUEST(Init674F0, self));
    g_eax = self;
    guest_return(0);
}

int classes_writes_init_674f0(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Init674F0));
}

/* 0x0018CB80: initialise: zeros, three scales of 1.0, a rate of 0.05, a 4
 * and a cleared flag (+0x28, +0x2C untouched). */
typedef struct {
    uint32_t zero[8];            /* +0x00 */
    float    scale_20;           /* +0x20  1.0 */
    uint32_t field_0x24;         /* +0x24 */
    uint32_t unknown_0x28[2];
    uint32_t field_0x30;         /* +0x30 */
    float    scale_34;           /* +0x34  1.0 */
    uint32_t zero_38[5];         /* +0x38 .. +0x48 */
    float    rate;               /* +0x4C  0.05 */
    float    scale_50;           /* +0x50  1.0 */
    uint32_t field_0x54;         /* +0x54  4 */
    uint8_t  flag;               /* +0x58 */
} Init18CB80;
_Static_assert(offsetof(Init18CB80, zero_38) == 0x38, "Init18CB80 layout");
_Static_assert(offsetof(Init18CB80, flag) == 0x58, "Init18CB80 layout");

static void init_18cb80(Init18CB80 *d)
{
    memset(d->zero, 0, sizeof d->zero);
    d->scale_20 = 1.0f;
    d->field_0x24 = 0;
    d->field_0x30 = 0;
    d->scale_34 = 1.0f;
    memset(d->zero_38, 0, sizeof d->zero_38);
    d->rate = 0.05f;
    d->scale_50 = 1.0f;
    d->field_0x54 = 4;
    d->flag = 0;
}

void classes_glue_init_18cb80(void)
{
    init_18cb80(GUEST(Init18CB80, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

int classes_writes_ecx_59(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x59); }
/* 0x0001A790: constructor from four values; the rest zero (+0x17 and
 * +0x3D..+0x3F untouched). */
typedef struct {
    uint32_t value[4];           /* +0x00 */
    uint32_t field_0x10;         /* +0x10 */
    uint8_t  flag[3];            /* +0x14 */
    uint8_t  unknown_0x17;
    uint32_t zero[9];            /* +0x18 .. +0x38 */
    uint8_t  flag_0x3C;          /* +0x3C */
    uint8_t  unknown_0x3D[3];
    uint32_t field_0x40;         /* +0x40 */
} From4;
_Static_assert(offsetof(From4, zero) == 0x18, "From4 layout");
_Static_assert(offsetof(From4, field_0x40) == 0x40, "From4 layout");

static void construct_from4(From4 *d, const uint32_t *values)
{
    memcpy(d->value, values, sizeof d->value);
    d->field_0x10 = 0;
    memset(d->flag, 0, sizeof d->flag);
    memset(d->zero, 0, sizeof d->zero);
    d->flag_0x3C = 0;
    d->field_0x40 = 0;
}

void classes_glue_construct_from4(void)
{
    uint32_t values[4];
    for (uint32_t i = 0; i < 4; i++)
        values[i] = guest_arg(i);
    construct_from4(GUEST(From4, g_ecx), values);
    g_edx = values[3];                   /* residue */
    g_eax = g_ecx;
    guest_return(16);
}

int classes_writes_ecx_44(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x44); }

/* 0x0005AC90: initialise: a zero, then six {6, 5.0} pairs. */
typedef struct { uint32_t count; float value; } CountValue;
typedef struct { uint32_t field_0x00; CountValue pair[6]; } SixPairs;

static void init_six_pairs(SixPairs *d)
{
    d->field_0x00 = 0;
    for (int k = 0; k < 6; k++) {
        d->pair[k].count = 6;
        d->pair[k].value = 5.0f;
    }
}

void classes_glue_init_six_pairs(void)
{
    uint32_t d = g_ecx;
    init_six_pairs(GUEST(SixPairs, d));
    g_eax = d;
    guest_return(0);
}
/* 0x000A9E60: default constructor of the class with the vtable at
 * 0x002302D0: no index, two limits of 0x1FE, unit scales and counts. */
#define VTABLE_2302D0 0x002302D0u

typedef struct {
    uint32_t vtable;
    int32_t  index;              /* +0x04  -1 */
    uint32_t limit_a, limit_b;   /* +0x08, +0x0C  0x1FE */
    uint8_t  unknown_0x10[0x14];
    float    scale;              /* +0x24  1.0 */
    uint16_t count_a, count_b;   /* +0x28, +0x2A  1 */
    float    scales[3];          /* +0x2C  1.0 */
    uint32_t field_0x38;         /* +0x38 */
} Class2302D0;
_Static_assert(offsetof(Class2302D0, scale) == 0x24, "Class2302D0 layout");
_Static_assert(offsetof(Class2302D0, field_0x38) == 0x38, "Class2302D0 layout");

static void construct_2302d0(Class2302D0 *d)
{
    d->limit_a = 0x1FEu;
    d->limit_b = 0x1FEu;
    d->index = -1;
    d->scale = 1.0f;
    d->count_a = 1;
    d->count_b = 1;
    for (int i = 0; i < 3; i++)
        d->scales[i] = 1.0f;
    d->field_0x38 = 0;
    d->vtable = VTABLE_2302D0;
}

void classes_glue_construct_2302d0(void)
{
    construct_2302d0(GUEST(Class2302D0, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int classes_writes_ecx_3c_b(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x3C); }

/* 0x00114530: {-2, -2}. */
typedef struct { int32_t a, b; } IntPair;

static void init_minus2_pair(IntPair *p)
{
    p->a = -2;
    p->b = -2;
}

void classes_glue_init_minus2_pair(void) { init_minus2_pair(GUEST(IntPair, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* 0x0016AEB0: reset eight 16-bit counters (6 bytes apart), two values and
 * a flag. */
typedef struct { uint16_t value; uint8_t unknown_0x02[4]; } Counter6;
typedef struct {
    uint8_t  unknown_0x00[0x24];
    Counter6 counter[7];         /* +0x24 */
    uint16_t counter_7;          /* +0x4E  the eighth; its tail is field_0x50 */
    uint32_t field_0x50;         /* +0x50 */
    uint32_t field_0x54;         /* +0x54 */
    uint8_t  flag;               /* +0x58 */
} Counters24;
_Static_assert(offsetof(Counters24, counter_7) == 0x4E, "Counters24 layout");
_Static_assert(offsetof(Counters24, flag) == 0x58, "Counters24 layout");

static void reset_16aeb0(Counters24 *o)
{
    for (int i = 0; i < 7; i++)
        o->counter[i].value = 0;
    o->counter_7 = 0;
    o->field_0x54 = 0;
    o->field_0x50 = 0;
    o->flag = 0;
}

void classes_glue_reset_16aeb0(void)
{
    uint32_t d = g_ecx;
    reset_16aeb0(GUEST(Counters24, d));
    g_eax = d;
    g_edx = d + 0x44u;                   /* residue */
    guest_return(0);
}

int classes_writes_ecx_24_35(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x24u, 0x35); }

/* The class with the vtable at 0x00228A30: five values. */
#define VTABLE_228A30 0x00228A30u

typedef struct { uint32_t vtable; uint32_t value[5]; } Class228A30;
typedef struct { uint32_t first; Class228A30 inner; } Wrapped228A30;            /* +0x04 */

/* 0x000381C0: construct a wrapper: a first value, and a copy of another
 * Class228A30's values. */
static void construct_228a30_copy(Wrapped228A30 *d, const uint32_t *first, const Class228A30 *src)
{
    d->first = *first;
    d->inner.vtable = VTABLE_228A30;
    memcpy(d->inner.value, src->value, sizeof d->inner.value);
}

void classes_glue_construct_228a30_copy(void)
{
    const Class228A30 *b = GUEST(Class228A30, guest_arg(1));
    construct_228a30_copy(GUEST(Wrapped228A30, g_ecx), GUEST(const uint32_t, guest_arg(0)), b);
    g_eax = g_ecx;
    guest_return(8);
}

int classes_writes_ecx_1c(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x1C); }

/* 0x0003A410: construct from five values. */
static void construct_228a30(Class228A30 *d, const uint32_t *values)
{
    memcpy(d->value, values, sizeof d->value);
    d->vtable = VTABLE_228A30;
}

void classes_glue_construct_228a30(void)
{
    uint32_t values[5];
    for (uint32_t i = 0; i < 5; i++)
        values[i] = guest_arg(i);
    construct_228a30(GUEST(Class228A30, g_ecx), values);
    g_eax = g_ecx;
    guest_return(20);
}

/* 0x000824D0: constructor of the class with the vtable at 0x0022D5E8, from
 * an owner and three values: two maxima starting at -FLT_MAX, two indices
 * at -2 (none), an empty list, the rest zero. */
#define VTABLE_22D5E8 0x0022D5E8u

typedef struct { uint8_t unknown_0x000[0x12C]; uint32_t field_0x12C; } Owner12C;  /* +0x12C */
typedef struct {
    uint32_t  vtable;
    uint32_t  field_0x04;        /* +0x04  the owner's field_0x12C */
    uint32_t  owner;             /* +0x08  Owner12C * */
    uint32_t  field_0x0C[6];     /* +0x0C .. +0x20 */
    float     max_a, max_b;      /* +0x24, +0x28 */
    uint8_t   flag_0x2C, flag_0x2D;
    uint8_t   unknown_0x2E[2];
    uint32_t  value_a, value_b;  /* +0x30, +0x34 */
    uint32_t  field_0x38, field_0x3C;
    uint8_t   flag_0x40;         /* +0x40 */
    uint8_t   unknown_0x41[3];
    int32_t   index_a;           /* +0x44  -2 */
    uint32_t  field_0x48, field_0x4C;
    uint8_t   flag_0x50;         /* +0x50 */
    uint8_t   unknown_0x51[3];
    int32_t   index_b;           /* +0x54  -2 */
    SmallList list;              /* +0x58 */
    uint32_t  field_0x64;        /* +0x64 */
    uint32_t  value_c;           /* +0x68 */
} Class22D5E8;
_Static_assert(offsetof(Owner12C, field_0x12C) == 0x12C, "Owner12C layout");
_Static_assert(offsetof(Class22D5E8, max_a) == 0x24, "Class22D5E8 layout");
_Static_assert(offsetof(Class22D5E8, index_a) == 0x44, "Class22D5E8 layout");
_Static_assert(offsetof(Class22D5E8, list) == 0x58, "Class22D5E8 layout");
_Static_assert(offsetof(Class22D5E8, value_c) == 0x68, "Class22D5E8 layout");

static void construct_22d5e8(Class22D5E8 *d, uint32_t d_va, uint32_t owner, uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t list = d_va + (uint32_t)offsetof(Class22D5E8, list);
    d->vtable = VTABLE_22D5E8;
    d->field_0x04 = GUEST(const Owner12C, owner)->field_0x12C;
    d->owner = owner;
    memset(d->field_0x0C, 0, sizeof d->field_0x0C);
    d->flag_0x2C = 0;
    d->flag_0x2D = 0;
    d->max_a = -FLT_MAX;
    d->max_b = -FLT_MAX;
    d->value_a = a;
    d->value_b = b;
    d->field_0x38 = 0;
    d->field_0x3C = 0;
    d->flag_0x40 = 0;
    d->index_a = -2;
    d->index_b = -2;
    d->field_0x48 = 0;
    d->field_0x4C = 0;
    d->flag_0x50 = 0;
    d->list.next = list;
    d->list.prev = list;
    d->list.count = 0;
    d->field_0x64 = 0;
    d->value_c = c;
}

void classes_glue_construct_22d5e8(void)
{
    uint32_t d = g_ecx;
    construct_22d5e8(GUEST(Class22D5E8, d), d, guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3));
    g_eax = d;
    guest_return(16);
}

int classes_writes_ecx_6c(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x6C); }

/* 0x000E7810: default constructor of the class with the vtable at
 * 0x0023417C. */
#define VTABLE_23417C 0x0023417Cu

typedef struct {
    uint32_t vtable;
    uint32_t field_0x04, field_0x08, field_0x0C;
    uint32_t unknown_0x10[2];
    uint16_t field_0x18;         /* +0x18 */
} Class23417C;
_Static_assert(offsetof(Class23417C, field_0x18) == 0x18, "Class23417C layout");

static void construct_23417c(Class23417C *d)
{
    d->field_0x04 = 0;
    d->vtable = VTABLE_23417C;
    d->field_0x08 = 0;
    d->field_0x0C = 0;
    d->field_0x18 = 0;
}

void classes_glue_construct_23417c(void)
{
    construct_23417c(GUEST(Class23417C, g_ecx));
    g_eax = g_ecx;
    g_ecx = 0;                           /* residue */
    guest_return(0);
}

/* 0x000E7830: its destructor: free the block it owns, if any, forget it, and become the
 * base class (vtable 0x0023407C). Returns what the free left, or the null pointer. */
static uint32_t destroy_23417c(Class23417C *d)
{
    uint32_t block = d->field_0x08, result = 0;
    d->vtable = VTABLE_23417C;
    if (block)
        result = game_free(block);
    d->field_0x08 = 0;
    d->field_0x0C = 0;
    d->vtable = VTABLE_23407C;
    return result;
}

/* thiscall; plain ret */
void classes_glue_destroy_23417c(void)
{
    g_eax = destroy_23417c(GUEST(Class23417C, g_ecx));
    guest_return(0);
}

int classes_writes_destroy_23417c(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)offsetof(Class23417C, unknown_0x10));
    return memory_free_writes(out, max, n, GUEST(const Class23417C, g_ecx)->field_0x08);
}

/* 0x000E50D0: the deleting destructor of that class and of the eight others that add
 * nothing to destroy: destroy it, then free the object if asked. Returns the object. */
#define DESTROY_23417C_VA 0x000E7830u

static uint32_t delete_23417c(uint32_t self, uint32_t flags)
{
    guest_thiscall(DESTROY_23417C_VA, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* thiscall, one stack argument (the delete flags); ret 4; the object */
void classes_glue_delete_23417c(void)
{
    g_eax = delete_23417c(g_ecx, guest_arg(0));
    guest_return(4);
}

/* The object's own words, then two frees: the block it owns and the object. */
int classes_writes_delete_23417c(GuestRange *out, int max)
{
    uint32_t object = guest_arg(0) & DELETE_FREES_OBJECT ? g_ecx : 0;
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)offsetof(Class23417C, unknown_0x10));
    return memory_free_two_writes(out, max, n, GUEST(const Class23417C, g_ecx)->field_0x08, object);
}

/* 0x0004C0B0: constructor: a vector from the defaults at 0x00278BEC, then
 * three rows {value, 0, 0, 0, 0, 1.0}. */
typedef struct { uint32_t value; uint32_t zero[4]; float one; } ValueRow;
typedef struct { uint32_t vector[3]; ValueRow row[3]; } Rows4C0B0;               /* +0x0C */
_Static_assert(sizeof(Rows4C0B0) == 0x54, "Rows4C0B0 size");

static void construct_4c0b0(Rows4C0B0 *d, uint32_t value)
{
    memcpy(d->vector, GUEST(const uint32_t, DEFAULTS_278BEC_VA), sizeof d->vector);
    for (int r = 0; r < 3; r++) {
        d->row[r].value = value;
        memset(d->row[r].zero, 0, sizeof d->row[r].zero);
        d->row[r].one = 1.0f;
    }
}

void classes_glue_construct_4c0b0(void)
{
    uint32_t a = guest_arg(0);
    construct_4c0b0(GUEST(Rows4C0B0, g_ecx), a);
    g_eax = g_ecx;
    guest_return(4);
}

int classes_writes_ecx_54(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x54); }

/* 0x0004EC30: constructor: an owner, zeros and a cleared flag. */
typedef struct { uint32_t owner; uint32_t field_0x04[6]; uint8_t flag; } Owned1D;   /* +0x1C */
_Static_assert(offsetof(Owned1D, flag) == 0x1C, "Owned1D layout");

static void construct_owner_1d(Owned1D *d, uint32_t owner)
{
    d->owner = owner;
    memset(d->field_0x04, 0, sizeof d->field_0x04);
    d->flag = 0;
}

void classes_glue_construct_owner_1d(void)
{
    construct_owner_1d(GUEST(Owned1D, g_ecx), guest_arg(0));
    g_eax = g_ecx;
    guest_return(4);
}

int classes_writes_ecx_1d(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x1D); }

/* 0x000899E0: default constructor of the class with the vtable at
 * 0x0022E980. */
#define VTABLE_22E980 0x0022E980u

typedef struct { uint32_t vtable; uint32_t field_0x04; } Class22E980;

static void construct_22e980(Class22E980 *d)
{
    d->vtable = VTABLE_22E980;
    d->field_0x04 = 0;
}

void classes_glue_construct_22e980(void) { construct_22e980(GUEST(Class22E980, g_ecx)); g_eax = g_ecx; guest_return(0); }

/* 0x0009D2B0: {0, 0, 0, 1.0, 0}; the argument is unused. */
typedef struct { uint32_t field_0x00[3]; float one; uint32_t field_0x10; } Init9D2B0;

static void init_9d2b0(Init9D2B0 *d)
{
    memset(d->field_0x00, 0, sizeof d->field_0x00);
    d->one = 1.0f;
    d->field_0x10 = 0;
}

void classes_glue_init_9d2b0(void)
{
    init_9d2b0(GUEST(Init9D2B0, g_ecx));
    g_eax = g_ecx;
    guest_return(4);
}

int classes_writes_ecx_14(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x14); }

/* 0x000A6FA0: constructor: a vector, a zero, and no tag (-1). */
typedef struct { uint32_t vector[3]; uint32_t field_0x0C; int32_t tag; } TaggedVec3;

static void construct_vec3_tag(TaggedVec3 *d, const uint32_t *v)
{
    memcpy(d->vector, v, sizeof d->vector);
    d->field_0x0C = 0;
    d->tag = -1;
}

void classes_glue_construct_vec3_tag(void)
{
    const uint32_t *v = GUEST(const uint32_t, guest_arg(0));
    construct_vec3_tag(GUEST(TaggedVec3, g_ecx), v);
    g_edx = v[1];                        /* residue */
    g_eax = g_ecx;
    g_ecx = v[2];
    guest_return(4);
}

/* 0x000D8380: {0, -1, 0, 0, 0, 0}. */
typedef struct { uint32_t field_0x00; int32_t index; uint32_t field_0x08[4]; } InitD8380;

static void init_d8380(InitD8380 *d)
{
    d->index = -1;
    d->field_0x00 = 0;
    memset(d->field_0x08, 0, sizeof d->field_0x08);
}

void classes_glue_init_d8380(void) { init_d8380(GUEST(InitD8380, g_ecx)); g_eax = 0; guest_return(0); }

/* 0x000DAB00: reset to the class with the vtable at 0x00233A40: zeros and
 * bit 0 of the flags cleared. */
#define VTABLE_233A40 0x00233A40u

typedef struct {
    uint32_t vtable;
    float    field_0x04;         /* +0x04  0.0 */
    uint32_t field_0x08[3];      /* +0x08 .. +0x10 */
    uint32_t flags;              /* +0x14 */
    uint32_t field_0x18;         /* +0x18 */
} Class233A40;
_Static_assert(offsetof(Class233A40, field_0x18) == 0x18, "Class233A40 layout");

static void reset_233a40(Class233A40 *d)
{
    uint32_t flags = d->flags & ~1u;
    d->vtable = VTABLE_233A40;
    d->field_0x04 = 0.0f;
    memset(d->field_0x08, 0, sizeof d->field_0x08);
    d->flags = flags;
    d->field_0x18 = 0;
}

void classes_glue_reset_233a40(void)
{
    reset_233a40(GUEST(Class233A40, g_ecx));
    g_edx = GUEST(const Class233A40, g_ecx)->flags;   /* residue */
    g_eax = g_ecx;
    guest_return(0);
}

/* 0x0011E430: take the first record off a pool's list and append it to another
 * list, given as pointers to that list's head and tail indices. Records are 0x38
 * bytes, linked by 16-bit indices (-1 = none) in an array; the pool keeps a count
 * and its first record's index. The record gets `value`. Returns the record's
 * index, or -1 when the pool's count is not above zero (nothing changes). */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t value;              /* +0x30 */
    int16_t  next;               /* +0x34 */
    int16_t  prev;               /* +0x36 */
} LinkedRecord;
_Static_assert(sizeof(LinkedRecord) == 0x38, "LinkedRecord size");
_Static_assert(offsetof(LinkedRecord, value) == 0x30, "LinkedRecord layout");
_Static_assert(offsetof(LinkedRecord, next) == 0x34, "LinkedRecord layout");

typedef struct {
    uint32_t unknown_0x00;
    uint32_t records;            /* +0x04 guest address of LinkedRecord[] */
    uint32_t unknown_0x08;
    int16_t  count;              /* +0x0C */
    int16_t  first;              /* +0x0E */
} RecordPool;
_Static_assert(offsetof(RecordPool, records) == 0x04, "RecordPool layout");
_Static_assert(offsetof(RecordPool, count) == 0x0C, "RecordPool layout");

static int32_t pool_move_first(RecordPool *p, uint32_t value, int16_t *head, int16_t *tail)
{
    int16_t index, next, last;
    if (p->count <= 0)
        return -1;
    index = p->first;
    next = GUEST(LinkedRecord, p->records)[index].next;
    p->first = next;
    if (next >= 0)
        GUEST(LinkedRecord, p->records)[next].prev = -1;
    GUEST(LinkedRecord, p->records)[index].next = -1;
    last = *tail;
    if (last < 0) {                         /* the other list is empty: the record is both ends */
        GUEST(LinkedRecord, p->records)[index].prev = -1;
        *tail = index;
        *head = index;
    } else {
        GUEST(LinkedRecord, p->records)[last].next = index;
        GUEST(LinkedRecord, p->records)[index].prev = *tail;
        *tail = index;
    }
    GUEST(LinkedRecord, p->records)[index].value = value;
    p->count--;
    return index;
}

void classes_glue_pool_move_first(void)
{
    g_eax = (uint32_t)pool_move_first(GUEST(RecordPool, g_ecx), guest_arg(0),
                                      GUEST(int16_t, guest_arg(1)), GUEST(int16_t, guest_arg(2)));
    guest_return(12);
}

int classes_writes_pool_move_first(GuestRange *out, int max)
{
    const RecordPool *p = GUEST(const RecordPool, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(RecordPool, count), 2 * sizeof(int16_t));
    n = add_write_range(out, max, n, guest_arg(1), sizeof(int16_t));
    n = add_write_range(out, max, n, guest_arg(2), sizeof(int16_t));
    if (p->count > 0) {
        const LinkedRecord *recs = GUEST(const LinkedRecord, p->records);
        int16_t first = p->first, last = *GUEST(const int16_t, guest_arg(2));
        n = add_write_range(out, max, n, p->records + (uint32_t)first * (uint32_t)sizeof(LinkedRecord), sizeof(LinkedRecord));
        if (recs[first].next >= 0)
            n = add_write_range(out, max, n, p->records + (uint32_t)recs[first].next * (uint32_t)sizeof(LinkedRecord), sizeof(LinkedRecord));
        if (last >= 0)
            n = add_write_range(out, max, n, p->records + (uint32_t)last * (uint32_t)sizeof(LinkedRecord), sizeof(LinkedRecord));
    }
    return n;
}

/* 0x0001AFD0: construct the class with the vtable at 0x00226E60: its owner stored, a
 * count of 4, a flag set, a constant seed (0x76E67B07), a 24-byte array of zeros
 * (cleared by the routine at 0x00094CB0, not readable yet) and five more flags set. */
#define VTABLE_226E60 0x00226E60u
#define ZEROED_ARRAY_CLEAR_VA 0x00094CB0u
#define CLASS_226E60_SEED 0x76E67B07u

typedef struct {
    uint32_t vtable;            /* +0x00 */
    uint32_t owner;             /* +0x04 */
    uint32_t unknown_0x08;      /* +0x08 */
    uint32_t count;             /* +0x0C */
    uint8_t  flag_0x10;         /* +0x10 */
    uint8_t  unknown_0x11[3];
    uint32_t unknown_0x14;      /* +0x14 */
    uint32_t seed;              /* +0x18 */
    uint32_t unknown_0x1C;      /* +0x1C */
    uint32_t unknown_0x20;      /* +0x20 */
    uint32_t zeroed[6];         /* +0x24 */
    uint8_t  unknown_0x3C[4];
    uint8_t  flags[5];          /* +0x40 */
} Class226E60;
_Static_assert(offsetof(Class226E60, zeroed) == 0x24, "Class226E60 layout");
_Static_assert(offsetof(Class226E60, flags) == 0x40, "Class226E60 layout");

static void construct_226e60(Class226E60 *d, uint32_t self, uint32_t owner)
{
    d->owner = owner;
    d->vtable = VTABLE_226E60;
    d->unknown_0x08 = 0;
    d->count = 4;
    d->flag_0x10 = 1;
    d->unknown_0x14 = 0;
    d->seed = CLASS_226E60_SEED;
    d->unknown_0x1C = 0;
    d->unknown_0x20 = 0;
    guest_thiscall(ZEROED_ARRAY_CLEAR_VA, self + (uint32_t)offsetof(Class226E60, zeroed), 0, NULL);
    for (int i = 0; i < 5; i++)
        d->flags[i] = 1;
}

/* thiscall, one argument (the owner); eax ends as this */
void classes_glue_construct_226e60(void)
{
    uint32_t self = g_ecx;
    construct_226e60(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int classes_writes_construct_226e60(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Class226E60));
}

/* An object that keeps time in a state: elapsed seconds (+0x08), the last step (+0x0C),
 * the state (+0x10) and flags (+0x14). The routine at 0x000329F0 (not readable yet) calls
 * the virtual method for the state, which may write anywhere in the object. */
typedef struct {
    uint32_t vtable;            /* +0x00 */
    uint32_t unknown_0x04;      /* +0x04 */
    float    elapsed;           /* +0x08 */
    float    last_step;         /* +0x0C */
    uint32_t state;             /* +0x10 */
    uint32_t flags;             /* +0x14 */
    uint8_t  unknown_0x18[0xE8];  /* the state methods of the subclasses write here too (up to +0x90 seen); declared generously */
} TimedStateObject;
_Static_assert(offsetof(TimedStateObject, elapsed) == 0x08, "TimedStateObject layout");
_Static_assert(offsetof(TimedStateObject, flags) == 0x14, "TimedStateObject layout");

#define TIMED_STATE_UPDATE_VA 0x000329F0u
#define TIMED_STATE_ACTIVE 0x01u

/* 0x00032B90: advance the time by a step: the step is remembered, added to the elapsed
 * time (x87 single precision), and the state's update runs. While the active flag is set
 * and the elapsed time is above one half, the flag is cleared. */
static void timed_state_advance(TimedStateObject *o, uint32_t self, float step)
{
    o->last_step = step;
    o->elapsed = (float)x87_add(step, o->elapsed);
    guest_thiscall(TIMED_STATE_UPDATE_VA, self, 0, NULL);
    if ((o->flags & TIMED_STATE_ACTIVE) && o->elapsed > *GUEST(const float, GAME_FLOAT_HALF_VA))
        o->flags &= ~TIMED_STATE_ACTIVE;
}

/* thiscall, one argument (the step, a float); the original's eax is leftover state (the
 * compare's status word on one path), which callers ignore, so eax is left as the update
 * routine left it */
void classes_glue_timed_state_advance(void)
{
    uint32_t self = g_ecx;
    uint32_t bits = guest_arg(0);
    float step;
    memcpy(&step, &bits, sizeof step);
    timed_state_advance(GUEST(TimedStateObject, self), self, step);
    guest_return(4);
}

int classes_writes_timed_state_advance(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(TimedStateObject));
}

/* 0x001363C0: construct the class with the vtable at 0x002380C0, a derived class whose
 * base (0x00132350, not readable yet, given the number 5) fills the first part. The seven
 * arguments are stored into the derived part, beside some constants (12 and 6 and a
 * flag set); the fourth is a 16-bit value, sign-extended. Most fields are not understood. */
#define VTABLE_2380C0 0x002380C0u
#define CLASS_2380C0_BASE_CONSTRUCT_VA 0x00132350u
#define CLASS_2380C0_BASE_ARGUMENT 5u

typedef struct {
    uint8_t  base_part[0x88];   /* written by the base constructor (vtable at +0 replaced) */
    uint32_t arg0;              /* +0x88 */
    uint32_t constant_12;       /* +0x8C */
    uint32_t arg1;              /* +0x90 */
    uint32_t arg2;              /* +0x94 */
    uint8_t  flag_0x98;         /* +0x98 */
    uint8_t  unknown_0x99[3];
    uint32_t constant_6;        /* +0x9C */
    int32_t  arg3;              /* +0xA0 */
    uint32_t unknown_0xA4;      /* +0xA4 */
    uint32_t unknown_0xA8;      /* +0xA8 */
    uint32_t unknown_0xAC;      /* +0xAC */
    uint32_t unknown_0xB0;      /* +0xB0 */
    uint32_t unknown_0xB4;      /* +0xB4 */
    uint32_t arg5;              /* +0xB8 */
    uint32_t arg6;              /* +0xBC */
    uint32_t arg4;              /* +0xC0 */
    uint32_t unknown_0xC4;      /* +0xC4 */
} Class2380C0;
_Static_assert(offsetof(Class2380C0, arg0) == 0x88, "Class2380C0 layout");
_Static_assert(offsetof(Class2380C0, arg4) == 0xC0, "Class2380C0 layout");

static void construct_2380c0(Class2380C0 *d, uint32_t self, const uint32_t arg[7])
{
    const uint32_t base_argument = CLASS_2380C0_BASE_ARGUMENT;
    guest_thiscall(CLASS_2380C0_BASE_CONSTRUCT_VA, self, 1, &base_argument);
    *(uint32_t *)d = VTABLE_2380C0;
    d->unknown_0xA8 = 0;
    d->unknown_0xB0 = 0;
    d->unknown_0xAC = 0;
    d->unknown_0xA4 = 0;
    d->unknown_0xB4 = 1;
    d->unknown_0xC4 = 0;
    d->arg0 = arg[0];
    d->arg1 = arg[1];
    d->arg2 = arg[2];
    d->arg3 = (int16_t)arg[3];
    d->flag_0x98 = 1;
    d->arg4 = arg[4];
    d->constant_12 = 12;
    d->constant_6 = 6;
    d->arg5 = arg[5];
    d->arg6 = arg[6];
}

/* thiscall, seven arguments (the fourth a 16-bit value); eax ends as this */
void classes_glue_construct_2380c0(void)
{
    uint32_t self = g_ecx;
    uint32_t arg[7];
    for (unsigned i = 0; i < 7; i++)
        arg[i] = guest_arg(i);
    construct_2380c0(GUEST(Class2380C0, self), self, arg);
    g_eax = self;
    guest_return(28);
}

int classes_writes_construct_2380c0(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Class2380C0));
}

/* 0x00121100: start of the class with the vtable at 0x00236ECC (a destructor or
 * reset: the class's vtable is stored, then control goes on to its base's
 * routine 0x00121CC0, not readable yet, which stores the base's vtable
 * 0x00236FA8 and returns). The original tail-jumps there; the base's store is the
 * one that stays. */
#define VTABLE_236ECC 0x00236ECCu
#define BASE_RESET_236FA8_VA 0x00121CC0u

typedef struct { uint32_t vtable; } Class236ECC;

static void class_236ecc_reset(uint32_t self_va)
{
    GUEST(Class236ECC, self_va)->vtable = VTABLE_236ECC;
    guest_thiscall(BASE_RESET_236FA8_VA, self_va, 0, NULL);
}

/* thiscall, no arguments; eax is left as the caller had it (the original never touches it) */
void classes_glue_class_236ecc_reset(void)
{
    class_236ecc_reset(g_ecx);
    guest_return(0);
}

int classes_writes_ecx_vtable(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(uint32_t)); }

/* 0x000DA9E0: constructor of the class with the vtable at 0x002339F8: the base's
 * constructor 0x000DAA10 (not readable yet) stores the base vtable 0x00233A08,
 * then the class's own replaces it. Returns this. */
#define VTABLE_2339F8 0x002339F8u
#define BASE_CONSTRUCT_233A08_VA 0x000DAA10u

typedef struct { uint32_t vtable; } Class2339F8;

static void construct_2339f8(uint32_t self_va)
{
    guest_thiscall(BASE_CONSTRUCT_233A08_VA, self_va, 0, NULL);
    GUEST(Class2339F8, self_va)->vtable = VTABLE_2339F8;
}

void classes_glue_construct_2339f8(void)
{
    uint32_t self = g_ecx;
    construct_2339f8(self);
    g_eax = self;
    guest_return(0);
}

/* 0x00132350: construct a 0x88-byte object of the class with the vtable at 0x00237B20
 * (the base's 0x002370A8 is stored first and overwritten). The one argument goes to
 * +0x08; everything else is a default: zeros, the three words at 0x00278BEC (run-time
 * data) five times, four words from 0x002509CC (0, 0, 0, 1.0), 0.5, the float at
 * 0x002279D4, 1.0 and -1.0. Floats are copied as bits. Returns the object. */
#define VTABLE_2370A8 0x002370A8u
#define VTABLE_237B20 0x00237B20u
#define DEFAULT_VEC3_VA   0x00278BECu
#define DEFAULT_QUAD_VA   0x002509CCu
#define FLOAT_0_4_VA      0x002279D4u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t zero_0x04;
    uint32_t argument;           /* +0x08 */
    uint32_t zero_0x0C;
    uint8_t  zero_0x10;
    uint8_t  unknown_0x11[3];
    uint32_t vec_a[3];           /* +0x14 */
    uint32_t zero_0x20;
    uint16_t zero_0x24;
    uint8_t  unknown_0x26[2];
    uint32_t vec_b[3];           /* +0x28 */
    uint32_t quad[4];            /* +0x34 */
    uint32_t half;               /* +0x44 */
    uint32_t float_0x48;
    uint32_t zero_0x4C;
    uint32_t zero_0x50;
    uint32_t zero_0x54;
    uint8_t  unknown_0x58[4];
    uint32_t one;                /* +0x5C */
    uint32_t vec_c[3];           /* +0x60 */
    uint32_t vec_d[3];           /* +0x6C */
    uint32_t vec_e[3];           /* +0x78 */
    uint32_t minus_one;          /* +0x84 */
} Object237B20;
_Static_assert(offsetof(Object237B20, vec_a) == 0x14, "Object237B20 layout");
_Static_assert(offsetof(Object237B20, vec_b) == 0x28, "Object237B20 layout");
_Static_assert(offsetof(Object237B20, quad) == 0x34, "Object237B20 layout");
_Static_assert(offsetof(Object237B20, half) == 0x44, "Object237B20 layout");
_Static_assert(offsetof(Object237B20, one) == 0x5C, "Object237B20 layout");
_Static_assert(offsetof(Object237B20, vec_c) == 0x60, "Object237B20 layout");
_Static_assert(offsetof(Object237B20, vec_e) == 0x78, "Object237B20 layout");
_Static_assert(offsetof(Object237B20, minus_one) == 0x84, "Object237B20 layout");
_Static_assert(sizeof(Object237B20) == 0x88, "Object237B20 size");

static void construct_237b20(Object237B20 *o, uint32_t argument)
{
    const uint32_t *vec = GUEST(const uint32_t, DEFAULT_VEC3_VA);
    const uint32_t *quad = GUEST(const uint32_t, DEFAULT_QUAD_VA);

    o->vtable = VTABLE_2370A8;
    o->argument = argument;
    o->zero_0x04 = 0;
    o->zero_0x0C = 0;
    o->zero_0x10 = 0;
    memcpy(o->vec_a, vec, sizeof o->vec_a);
    o->vtable = VTABLE_237B20;
    o->zero_0x20 = 0;
    o->zero_0x24 = 0;
    memcpy(o->vec_b, vec, sizeof o->vec_b);
    memcpy(o->quad, quad, sizeof o->quad);
    o->half = GUEST_U32(GAME_FLOAT_HALF_VA);
    o->float_0x48 = GUEST_U32(FLOAT_0_4_VA);
    o->zero_0x4C = 0;
    o->zero_0x50 = 0;
    o->one = GUEST_U32(GAME_FLOAT_1_VA);
    o->zero_0x54 = 0;
    memcpy(o->vec_c, vec, sizeof o->vec_c);
    memcpy(o->vec_d, vec, sizeof o->vec_d);
    memcpy(o->vec_e, vec, sizeof o->vec_e);
    o->minus_one = GUEST_U32(GAME_FLOAT_MINUS_1_VA);
}

/* thiscall, (argument); eax = this */
void classes_glue_construct_237b20(void)
{
    construct_237b20(GUEST(Object237B20, g_ecx), guest_arg(0));
    g_eax = g_ecx;
    guest_return(4);
}

int classes_writes_construct_237b20(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Object237B20));
}

/* 0x00136C40: construct the class with the vtable at 0x00238180, derived from the one above
 * (0x00132350, given the number 6): a block of 200 bytes, its use count zeroed, and a flag
 * from the argument. The block is not cleared, and is null when the allocation fails. */
#define VTABLE_238180 0x00238180u
#define CLASS_237B20_CONSTRUCT_VA 0x00132350u
enum { CLASS_238180_BASE_ARGUMENT = 6, CLASS_238180_BLOCK_BYTES = 200 };

typedef struct {
    Object237B20 base;
    uint32_t block;              /* +0x88  owned: the destructor frees it */
    uint32_t used;               /* +0x8C  entries in use */
    uint32_t unknown_0x90;       /* +0x90  0 */
    uint8_t  flag_0x94;          /* +0x94 */
    uint8_t  unknown_0x95[3];
} Class238180;
_Static_assert(offsetof(Class238180, block) == 0x88, "Class238180 layout");
_Static_assert(offsetof(Class238180, flag_0x94) == 0x94, "Class238180 layout");
_Static_assert(sizeof(Class238180) == 0x98, "Class238180 size");

static void construct_238180(uint32_t self, uint8_t flag)
{
    Class238180 *o = GUEST(Class238180, self);
    const uint32_t base_argument = CLASS_238180_BASE_ARGUMENT;
    const uint32_t block_bytes = CLASS_238180_BLOCK_BYTES;

    guest_thiscall(CLASS_237B20_CONSTRUCT_VA, self, 1, &base_argument);
    o->base.vtable = VTABLE_238180;
    o->unknown_0x90 = 0;
    o->flag_0x94 = flag;
    /* the base constructor leaves zero where `this` goes; the allocator does not read it */
    o->block = guest_thiscall(HEAP_ALLOC_16_VA, 0, 1, &block_bytes);
    o->used = 0;
}

/* thiscall, one argument (its low byte is the flag); the object is the result; the original
 * saves one register, so its calls run one word further down the stack */
void classes_glue_construct_238180(void)
{
    uint32_t self = g_ecx, entry = g_esp;
    uint8_t flag = (uint8_t)guest_arg(0);
    g_esp = entry - 4u;
    construct_238180(self, flag);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

int classes_writes_construct_238180(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Class238180));
    return memory_alloc_16_writes(out, max, n, CLASS_238180_BLOCK_BYTES);
}

/* 0x000C6FD0: the same initialisation as 0x000C36D0, returning the object. */
void classes_glue_init_c36d0_returning_self(void)
{
    uint32_t self = g_ecx;
    init_c36d0(GUEST(InitC36D0, self));
    g_eax = self;
    guest_return(0);
}

/* 0x00185290: the same initialisation, then the object's transform at +0x20 set to the
 * identity: three rows of four with ones on the diagonal, and a zero translation row. */
typedef struct {
    InitC36D0 base;              /* +0x00 */
    uint8_t   unknown_0x18[8];
    float     rows[4][4];        /* +0x20  rows 0-2 the rotation, row 3 the translation */
} InitWithTransform;
_Static_assert(offsetof(InitWithTransform, rows) == 0x20, "InitWithTransform layout");
_Static_assert(sizeof(InitWithTransform) == 0x60, "InitWithTransform layout");

static void init_with_transform(InitWithTransform *o)
{
    init_c36d0(&o->base);
    for (int row = 0; row < 4; row++)
        for (int col = 0; col < 4; col++)
            o->rows[row][col] = (row == col && row < 3) ? 1.0f : 0.0f;
}

/* thiscall, no arguments; eax = this */
void classes_glue_init_with_transform(void)
{
    uint32_t self = g_ecx;
    init_with_transform(GUEST(InitWithTransform, self));
    g_eax = self;
    guest_return(0);
}

int classes_writes_init_with_transform(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(InitWithTransform));
}

/* 0x000E4F90: constructor of a record with a name hash and two limits: the id is -1 (none), the name
 * hash is the title's hash of the default name "DefaultConstructorName" (0x00234064), two
 * limits come from the image (+0x90 from 0x002302C4, +0x94 from 0x00226DE8), the scale
 * (+0x98) is 1.0, the mode (+0x9C) is 2 and the rest is zero. Returns the record. */
#define STRING_CRC_VA            0x000D54A0u   /* fastcall: ecx = string, edx = seed */
#define DEFAULT_NAME_VA 0x00234064u
#define LIMIT_A_VA      0x002302C4u
#define LIMIT_B_VA      0x00226DE8u
#define MODE_DEFAULT    2u

typedef struct {
    int32_t  id;                 /* +0x00  -1 */
    uint32_t name_hash;          /* +0x04 */
    uint8_t  unknown_0x08[0x88];
    float    limit_a;            /* +0x90 */
    float    limit_b;            /* +0x94 */
    float    scale;              /* +0x98 */
    uint16_t mode;               /* +0x9C */
    uint16_t unknown_0x9E;
    uint32_t zero[5];            /* +0xA0 .. +0xB0 */
} NamedRecord;
_Static_assert(offsetof(NamedRecord, limit_a) == 0x90, "NamedRecord layout");
_Static_assert(offsetof(NamedRecord, mode) == 0x9C, "NamedRecord layout");
_Static_assert(sizeof(NamedRecord) == 0xB4, "NamedRecord layout");

static void named_record_construct(NamedRecord *r)
{
    r->id = -1;
    r->name_hash = guest_call(STRING_CRC_VA, DEFAULT_NAME_VA, 0, 0, NULL);
    r->limit_a = *GUEST(const float, LIMIT_A_VA);
    r->limit_b = *GUEST(const float, LIMIT_B_VA);
    r->scale = *GUEST(const float, GAME_FLOAT_1_VA);
    r->mode = MODE_DEFAULT;
    memset(r->zero, 0, sizeof r->zero);
}

/* thiscall, no arguments; the result register is the record */
void classes_glue_named_record_construct(void)
{
    uint32_t self = g_ecx;
    named_record_construct(GUEST(NamedRecord, self));
    g_eax = self;
    guest_return(0);
}

int classes_writes_named_record_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(NamedRecord));
}

/* 0x000C3700: the 0x000C36D0 initialisation, then a flag byte set to 1 and a word set to
 * 0xFFFF (none) just past it. Returns the object. */
typedef struct {
    InitC36D0 base;              /* +0x00 */
    uint8_t   flag;              /* +0x18 */
    uint8_t   unknown_0x19;
    uint16_t  index;             /* +0x1A  0xFFFF = none */
} InitC3700;
_Static_assert(offsetof(InitC3700, flag) == 0x18, "InitC3700 layout");
_Static_assert(offsetof(InitC3700, index) == 0x1A, "InitC3700 layout");

static void init_c3700(InitC3700 *o)
{
    init_c36d0(&o->base);
    o->flag = 1;
    o->index = 0xFFFF;
}

void classes_glue_init_c3700(void)
{
    init_c3700(GUEST(InitC3700, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int classes_writes_init_c3700(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(InitC3700));
}

/* 0x000C00D0: the defaults of the description a rigid body is made from: the 0x000C3700
 * initialisation, then vectors of zero, the identity rotation (as a quaternion) and an
 * identity 3x3 matrix, a value of 1.0, and four tuning values (0, 0.05, 0.5, 0.4) whose
 * meaning is not confirmed. Returns the object. */
typedef struct {
    InitC3700 base;              /* +0x00 */
    uint8_t   unknown_0x1C[4];
    float     position[4];       /* +0x20  0 */
    float     rotation[4];       /* +0x30  0, 0, 0, 1 */
    float     vectors_0x40[2][4];/* +0x40  0 */
    float     matrix[3][4];      /* +0x60  identity */
    float     vector_0x90[4];    /* +0x90  0 */
    float     unknown_0xA0;      /* 1.0 */
    float     unknown_0xA4;      /* 0.0 */
    float     unknown_0xA8;      /* 0.05 */
    float     unknown_0xAC;      /* 0.5 */
    float     unknown_0xB0;      /* 0.4 */
    uint8_t   kind_0xB4;         /* 1 */
    uint8_t   kind_0xB5;         /* 2 */
} BodyDescription;
_Static_assert(offsetof(BodyDescription, position) == 0x20, "BodyDescription layout");
_Static_assert(offsetof(BodyDescription, matrix) == 0x60, "BodyDescription layout");
_Static_assert(offsetof(BodyDescription, unknown_0xA0) == 0xA0, "BodyDescription layout");
_Static_assert(offsetof(BodyDescription, kind_0xB5) == 0xB5, "BodyDescription layout");

static void body_description_init(BodyDescription *b)
{
    init_c3700(&b->base);
    memset(b->position, 0, sizeof b->position);
    memset(b->rotation, 0, sizeof b->rotation);
    b->rotation[3] = 1.0f;
    memset(b->vectors_0x40, 0, sizeof b->vectors_0x40);
    memset(b->matrix, 0, sizeof b->matrix);
    for (int i = 0; i < 3; i++)
        b->matrix[i][i] = 1.0f;
    memset(b->vector_0x90, 0, sizeof b->vector_0x90);
    b->unknown_0xA0 = 1.0f;
    b->unknown_0xA4 = 0.0f;
    b->unknown_0xA8 = 0.05f;
    b->unknown_0xAC = 0.5f;
    b->unknown_0xB0 = 0.4f;
    b->kind_0xB4 = 1;
    b->kind_0xB5 = 2;
}

/* thiscall, no arguments; eax = this */
void classes_glue_body_description_init(void)
{
    const uint32_t self = g_ecx;
    body_description_init(GUEST(BodyDescription, self));
    g_eax = self;
    guest_return(0);
}

int classes_writes_body_description_init(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(BodyDescription));
}

/* 0x000CFE10: initialise a small object: its vtable, the word at +0x44 and the dword at +0x3C
 * cleared. Returns zero (not the object). */
enum { VTABLE_CFE10 = 0x00232A6C };

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint8_t  unknown_0x04[0x38];
    uint32_t field_0x3c;         /* +0x3C  0 */
    uint32_t unknown_0x40;
    uint16_t field_0x44;         /* +0x44  0 */
} InitCfe10;
_Static_assert(offsetof(InitCfe10, field_0x3c) == 0x3C, "InitCfe10 layout");
_Static_assert(offsetof(InitCfe10, field_0x44) == 0x44, "InitCfe10 layout");

static void init_cfe10(InitCfe10 *o)
{
    o->vtable = VTABLE_CFE10;
    o->field_0x44 = 0;
    o->field_0x3c = 0;
}

/* thiscall, no arguments; the result register ends zero. */
void classes_glue_init_cfe10(void)
{
    init_cfe10(GUEST(InitCfe10, g_ecx));
    g_eax = 0;
    guest_return(0);
}

int classes_writes_init_cfe10(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(InitCfe10));
}

/* 0x0011D260 (not readable yet) sets up the base of two small classes; 0x00121C70 the base of
 * another. 0x001210B0 and 0x00121810 each run one on the object and then give it their own
 * vtable. Each returns the object. */
#define BASE_INIT_121C70_VA 0x00121C70u
#define BASE_INIT_11D260_VA 0x0011D260u
enum { VTABLE_1210B0 = 0x00236ECC, VTABLE_121810 = 0x00236F48 };

typedef struct { uint32_t vtable; uint32_t field_0x04; } SmallBase121C70;

static void init_1210b0(SmallBase121C70 *o, uint32_t self)
{
    guest_thiscall(BASE_INIT_121C70_VA, self, 0, NULL);
    o->vtable = VTABLE_1210B0;
}

void classes_glue_init_1210b0(void)
{
    uint32_t self = g_ecx;   /* the callees clobber ecx */
    init_1210b0(GUEST(SmallBase121C70, self), self);
    g_eax = self;
    guest_return(0);
}

int classes_writes_init_1210b0(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(SmallBase121C70));
}

/* the object 0x0011D260 sets up: its fields run to the flag byte at +0x40 */
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint8_t  unknown_0x04[0x3C];
    uint8_t  flag;               /* +0x40  1 */
} SmallBase11D260;
_Static_assert(offsetof(SmallBase11D260, flag) == 0x40, "SmallBase11D260 layout");

static void init_121810(SmallBase11D260 *o, uint32_t self)
{
    guest_thiscall(BASE_INIT_11D260_VA, self, 0, NULL);
    o->vtable = VTABLE_121810;
}

void classes_glue_init_121810(void)
{
    uint32_t self = g_ecx;   /* the callees clobber ecx */
    init_121810(GUEST(SmallBase11D260, self), self);
    g_eax = self;
    guest_return(0);
}

int classes_writes_init_121810(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(SmallBase11D260));
}

/* 0x00121A70: the same as 0x00121810 with the vtable 0x00236F78: run 0x0011D260 on the
 * object, then give it that vtable. Returns the object. */
enum { VTABLE_121A70 = 0x00236F78 };

static void init_121a70(SmallBase11D260 *o, uint32_t self)
{
    guest_thiscall(BASE_INIT_11D260_VA, self, 0, NULL);
    o->vtable = VTABLE_121A70;
}

void classes_glue_init_121a70(void)
{
    uint32_t self = g_ecx;   /* the callee clobbers ecx */
    init_121a70(GUEST(SmallBase11D260, self), self);
    g_eax = self;
    guest_return(0);
}

/* 0x000DA360: construct the 0x002339C0 class: its vtable, three cleared dwords and a
 * 0x80-byte buffer at +0x14 cleared by the byte fill (0x000D51D0, which takes the byte in
 * edx). The dword at +0x0C is left alone. Returns the object. */
#define MEM_FILL_VA 0x000D51D0u
enum { VTABLE_2339C0 = 0x002339C0, BUFFER_2339C0_SIZE = 0x80 };

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t field_0x04;         /* +0x04 */
    uint32_t field_0x08;         /* +0x08 */
    uint32_t unknown_0x0C;
    uint32_t field_0x10;         /* +0x10 */
    uint8_t  buffer[BUFFER_2339C0_SIZE];   /* +0x14 */
} Class2339C0;
_Static_assert(offsetof(Class2339C0, buffer) == 0x14, "Class2339C0 layout");

static void construct_2339c0(Class2339C0 *o, uint32_t self)
{
    uint32_t fill_args[1] = { BUFFER_2339C0_SIZE };
    o->vtable = VTABLE_2339C0;
    o->field_0x04 = 0;
    o->field_0x08 = 0;
    o->field_0x10 = 0;
    guest_call(MEM_FILL_VA, self + (uint32_t)offsetof(Class2339C0, buffer), 0, 1, fill_args);
}

void classes_glue_construct_2339c0(void)
{
    uint32_t self = g_ecx;   /* the fill clobbers ecx */
    construct_2339c0(GUEST(Class2339C0, self), self);
    g_eax = self;
    guest_return(0);
}

int classes_writes_construct_2339c0(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Class2339C0));
}

/* 0x000E0110: initialise a record the way 0x000E4F90 starts its own: id -1 (none), the name hash
 * of the default name (0x00234064), then a set of floats made of 0, 1 and 0.5 (the title's
 * constants), four more ids of -1, two zero dwords, the count 11 and the word 0xFFFF. Returns the
 * record. */
enum { RECORD_E0110_COUNT = 11, RECORD_E0110_NONE16 = 0xFFFF };

typedef struct {
    int32_t  id;                 /* +0x00  -1 */
    uint32_t name_hash;          /* +0x04 */
    float    field_0x08, field_0x0c;     /* 0, 0 */
    float    field_0x10, field_0x14;     /* 1, 1 */
    float    field_0x18, field_0x1c;     /* 0, 1 */
    uint8_t  unknown_0x20[0x30];
    float    field_0x50, field_0x54, field_0x58;   /* 1, 0, 0 */
    float    field_0x5c;                 /* 0.5 */
    float    field_0x60, field_0x64, field_0x68;   /* 0, 0, 1 */
    int32_t  ids[4];             /* +0x6C  all -1 */
    uint32_t field_0x7c, field_0x80;     /* 0, 0 */
    uint32_t count;              /* +0x84  11 */
    uint16_t index;              /* +0x88  0xFFFF */
} Record0110;
_Static_assert(offsetof(Record0110, field_0x50) == 0x50, "Record0110 layout");
_Static_assert(offsetof(Record0110, ids) == 0x6C, "Record0110 layout");
_Static_assert(offsetof(Record0110, count) == 0x84, "Record0110 layout");
_Static_assert(offsetof(Record0110, index) == 0x88, "Record0110 layout");

static void record_0110_init(Record0110 *r)
{
    const float zero = *GUEST(const float, GAME_FLOAT_0_VA);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA);

    r->id = -1;
    r->name_hash = guest_call(STRING_CRC_VA, DEFAULT_NAME_VA, 0, 0, NULL);
    r->field_0x08 = zero;
    r->field_0x0c = zero;
    r->field_0x10 = one;
    r->field_0x14 = one;
    r->field_0x18 = zero;
    r->field_0x1c = one;
    r->field_0x50 = one;
    r->field_0x54 = zero;
    r->field_0x58 = zero;
    r->field_0x5c = half;
    r->field_0x60 = zero;
    r->field_0x64 = zero;
    r->field_0x68 = one;
    r->field_0x7c = 0;
    r->field_0x80 = 0;
    for (int i = 0; i < 4; i++)
        r->ids[i] = -1;
    r->count = RECORD_E0110_COUNT;
    r->index = RECORD_E0110_NONE16;
}

void classes_glue_record_0110_init(void)
{
    uint32_t self = g_ecx;   /* the callees clobber ecx */
    record_0110_init(GUEST(Record0110, self));
    g_eax = self;
    guest_return(0);
}

int classes_writes_record_0110_init(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Record0110));
}

/* ---------------------------------------- allocate and construct one object
 *
 * Each of these takes a block for one object from the game's allocator and constructs the
 * object in it, or returns null when there is no memory. All but 0x000E5950 are the create
 * functions the title registers under a class's name hash (0x000E3590), which is how an
 * object is made from a name in the data. The allocator does not read `this`; whatever the
 * caller had there is handed on (`passing`). */
static uint32_t object_allocate(uint32_t passing, uint32_t size)
{
    return guest_thiscall(HEAP_ALLOC_16_VA, passing, 1, &size);
}

/* 0x000E5950: a new record in its initial state (0x000E0110). */
#define RECORD_0110_INIT_VA 0x000E0110u

static uint32_t record_0110_create(uint32_t passing)
{
    uint32_t record = object_allocate(passing, (uint32_t)sizeof(Record0110));
    return record ? guest_thiscall(RECORD_0110_INIT_VA, record, 0, NULL) : 0;
}

/* no arguments; the record or null is the result */
void classes_glue_record_0110_create(void)
{
    g_eax = record_0110_create(g_ecx);
    guest_return(0);
}

int classes_writes_record_0110_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, (uint32_t)sizeof(Record0110));
}

/* 0x000E32E0: a new object of the class with the vtable at 0x00234308 (constructor
 * 0x000E2300, objects.c). Its last 12 bytes are left as the block had them. */
#define CLASS_234308_CONSTRUCT_VA 0x000E2300u
enum { CLASS_234308_BYTES = 0xF0 };

static uint32_t class_234308_create(uint32_t passing)
{
    uint32_t object = object_allocate(passing, CLASS_234308_BYTES);
    return object ? guest_thiscall(CLASS_234308_CONSTRUCT_VA, object, 0, NULL) : 0;
}

/* no arguments; the object or null is the result */
void classes_glue_class_234308_create(void)
{
    g_eax = class_234308_create(g_ecx);
    guest_return(0);
}

int classes_writes_class_234308_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, CLASS_234308_BYTES);
}

/* 0x000E0C60: a new object of the class with the vtable at 0x0023408C, which adds
 * nothing to its base (constructor 0x000E7AC0) but the vtable. */
#define VTABLE_23408C 0x0023408Cu
#define CLASS_2348F0_CONSTRUCT_VA 0x000E7AC0u

static uint32_t class_23408c_create(uint32_t passing)
{
    uint32_t object = object_allocate(passing, (uint32_t)sizeof(Class2348F0));
    if (!object)
        return 0;
    guest_thiscall(CLASS_2348F0_CONSTRUCT_VA, object, 0, NULL);
    GUEST(Class2348F0, object)->vtable = VTABLE_23408C;
    return object;
}

/* no arguments; the object or null is the result; one register saved before the calls */
void classes_glue_class_23408c_create(void)
{
    uint32_t passing = g_ecx, entry = g_esp;
    g_esp = entry - 4u;
    g_eax = class_23408c_create(passing);
    g_esp = entry;
    guest_return(0);
}

int classes_writes_class_23408c_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, (uint32_t)sizeof(Class2348F0));
}

/* 0x000E95D0: a new object of the class with the vtable at 0x00234B8C: the same base
 * (0x000E7AC0) and two more zeros. */
#define VTABLE_234B8C 0x00234B8Cu

typedef struct {
    Class2348F0 base;
    uint32_t field_0x28;         /* +0x28 */
    uint32_t field_0x2C;         /* +0x2C */
} Class234B8C;
_Static_assert(offsetof(Class234B8C, field_0x28) == 0x28, "Class234B8C layout");
_Static_assert(sizeof(Class234B8C) == 0x30, "Class234B8C size");

static uint32_t class_234b8c_create(uint32_t passing)
{
    uint32_t object = object_allocate(passing, (uint32_t)sizeof(Class234B8C));
    if (!object)
        return 0;
    Class234B8C *o = GUEST(Class234B8C, object);
    guest_thiscall(CLASS_2348F0_CONSTRUCT_VA, object, 0, NULL);
    o->base.vtable = VTABLE_234B8C;
    o->field_0x28 = 0;
    o->field_0x2C = 0;
    return object;
}

/* no arguments; the object or null is the result; one register saved before the calls */
void classes_glue_class_234b8c_create(void)
{
    uint32_t passing = g_ecx, entry = g_esp;
    g_esp = entry - 4u;
    g_eax = class_234b8c_create(passing);
    g_esp = entry;
    guest_return(0);
}

int classes_writes_class_234b8c_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, (uint32_t)sizeof(Class234B8C));
}

/* 0x000E0CF0: a new object of the class with vtables 0x002340C8 and 0x002340C0 (its
 * second base, at +0x1C), derived from the 0x00234ABC class (constructor 0x000E8600).
 * Everything past the base, 0x4C bytes, is left as the block had it. */
#define VTABLE_2340C8 0x002340C8u
#define VTABLE_2340C0 0x002340C0u
#define CLASS_234ABC_CONSTRUCT_VA 0x000E8600u
enum { CLASS_2340C8_BYTES = 0x78 };

static uint32_t class_2340c8_create(uint32_t passing)
{
    uint32_t object = object_allocate(passing, CLASS_2340C8_BYTES);
    if (!object)
        return 0;
    Class234ABC *o = GUEST(Class234ABC, object);
    guest_thiscall(CLASS_234ABC_CONSTRUCT_VA, object, 0, NULL);
    o->vtable = VTABLE_2340C8;
    o->vtable_1c = VTABLE_2340C0;
    return object;
}

/* no arguments; the object or null is the result; one register saved before the calls */
void classes_glue_class_2340c8_create(void)
{
    uint32_t passing = g_ecx, entry = g_esp;
    g_esp = entry - 4u;
    g_eax = class_2340c8_create(passing);
    g_esp = entry;
    guest_return(0);
}

int classes_writes_class_2340c8_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, CLASS_2340C8_BYTES);
}

/* What the three classes below start with, their constructors being inlined: a vtable,
 * three zeros, a number that differs per class and a zero word. */
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t zero[3];            /* +0x04 */
    uint32_t class_number;       /* +0x10 */
    uint32_t unknown_0x14;
    uint16_t field_0x18;         /* +0x18 */
    uint16_t unknown_0x1A;
} NumberedClassBase;
_Static_assert(offsetof(NumberedClassBase, class_number) == 0x10, "NumberedClassBase layout");
_Static_assert(offsetof(NumberedClassBase, field_0x18) == 0x18, "NumberedClassBase layout");
_Static_assert(sizeof(NumberedClassBase) == 0x1C, "NumberedClassBase size");

static void numbered_base_init(NumberedClassBase *b, uint32_t vtable, uint32_t class_number)
{
    b->vtable = vtable;
    memset(b->zero, 0, sizeof b->zero);
    b->class_number = class_number;
    b->field_0x18 = 0;
}

/* 0x000E1240: a new object of the class with vtables 0x002341E4 and 0x002341DC (its
 * second base, at +0x1C): number 12 and two more zeros. */
#define VTABLE_2341E4 0x002341E4u
#define VTABLE_2341DC 0x002341DCu
enum { CLASS_2341E4_NUMBER = 12 };

typedef struct {
    NumberedClassBase base;
    uint32_t second_vtable;      /* +0x1C */
    uint32_t unknown_0x20;
    uint32_t field_0x24;         /* +0x24 */
    uint32_t field_0x28;         /* +0x28 */
    uint8_t  unknown_0x2C[0x10];
} Class2341E4;
_Static_assert(offsetof(Class2341E4, second_vtable) == 0x1C, "Class2341E4 layout");
_Static_assert(offsetof(Class2341E4, field_0x24) == 0x24, "Class2341E4 layout");
_Static_assert(sizeof(Class2341E4) == 0x3C, "Class2341E4 size");

static uint32_t class_2341e4_create(uint32_t passing)
{
    uint32_t object = object_allocate(passing, (uint32_t)sizeof(Class2341E4));
    if (!object)
        return 0;
    Class2341E4 *o = GUEST(Class2341E4, object);
    numbered_base_init(&o->base, VTABLE_2341E4, CLASS_2341E4_NUMBER);
    o->second_vtable = VTABLE_2341DC;
    o->field_0x24 = 0;
    o->field_0x28 = 0;
    return object;
}

/* no arguments; the object or null is the result */
void classes_glue_class_2341e4_create(void)
{
    g_eax = class_2341e4_create(g_ecx);
    guest_return(0);
}

int classes_writes_class_2341e4_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, (uint32_t)sizeof(Class2341E4));
}

/* 0x000E1290: a new object of the class with vtables 0x00234220 and 0x00234218 (its
 * second base, at +0x1C): number 1, and the last 16 bytes left as the block had them. */
#define VTABLE_234220 0x00234220u
#define VTABLE_234218 0x00234218u
enum { CLASS_234220_NUMBER = 1 };

typedef struct {
    NumberedClassBase base;
    uint32_t second_vtable;      /* +0x1C */
    uint8_t  unknown_0x20[0x10];
} Class234220;
_Static_assert(offsetof(Class234220, second_vtable) == 0x1C, "Class234220 layout");
_Static_assert(sizeof(Class234220) == 0x30, "Class234220 size");

static uint32_t class_234220_create(uint32_t passing)
{
    uint32_t object = object_allocate(passing, (uint32_t)sizeof(Class234220));
    if (!object)
        return 0;
    Class234220 *o = GUEST(Class234220, object);
    numbered_base_init(&o->base, VTABLE_234220, CLASS_234220_NUMBER);
    o->second_vtable = VTABLE_234218;
    return object;
}

/* no arguments; the object or null is the result */
void classes_glue_class_234220_create(void)
{
    g_eax = class_234220_create(g_ecx);
    guest_return(0);
}

int classes_writes_class_234220_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, (uint32_t)sizeof(Class234220));
}

/* 0x000E9740: a new object of the class with the vtable at 0x00234CBC: number 10 and
 * two more zeros. */
#define VTABLE_234CBC 0x00234CBCu
enum { CLASS_234CBC_NUMBER = 10 };

typedef struct {
    NumberedClassBase base;
    uint32_t field_0x1C;         /* +0x1C */
    uint32_t field_0x20;         /* +0x20 */
    uint32_t unknown_0x24;
} Class234CBC;
_Static_assert(offsetof(Class234CBC, field_0x1C) == 0x1C, "Class234CBC layout");
_Static_assert(sizeof(Class234CBC) == 0x28, "Class234CBC size");

static uint32_t class_234cbc_create(uint32_t passing)
{
    uint32_t object = object_allocate(passing, (uint32_t)sizeof(Class234CBC));
    if (!object)
        return 0;
    Class234CBC *o = GUEST(Class234CBC, object);
    numbered_base_init(&o->base, VTABLE_234CBC, CLASS_234CBC_NUMBER);
    o->field_0x1C = 0;
    o->field_0x20 = 0;
    return object;
}

/* no arguments; the object or null is the result */
void classes_glue_class_234cbc_create(void)
{
    g_eax = class_234cbc_create(g_ecx);
    guest_return(0);
}

int classes_writes_class_234cbc_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, (uint32_t)sizeof(Class234CBC));
}

/* 0x000E97A0: the destructor of the class with the vtable at 0x00234CBC, the 0x0023417C
 * class with a second block of its own at +0x1C: free that block, if any, forget it, and
 * run the base's destructor. Returns what that returns. */
static uint32_t destroy_234cbc(uint32_t self)
{
    Class234CBC *d = GUEST(Class234CBC, self);
    GUEST(Class23417C, self)->vtable = VTABLE_234CBC;
    if (d->field_0x1C)
        game_free(d->field_0x1C);
    d->field_0x1C = 0;
    d->field_0x20 = 0;
    return guest_thiscall(DESTROY_23417C_VA, self, 0, NULL);
}

/* thiscall; plain ret; the base's destructor is a tail jump */
void classes_glue_destroy_234cbc(void)
{
    g_eax = destroy_234cbc(g_ecx);
    guest_return(0);
}

/* The object, then two frees: its own block and the base's. */
int classes_writes_destroy_234cbc(GuestRange *out, int max)
{
    const Class234CBC *d = GUEST(const Class234CBC, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof *d);
    return memory_free_two_writes(out, max, n, d->field_0x1C, GUEST(const Class23417C, g_ecx)->field_0x08);
}

/* 0x000E96F0: a new object of the class with vtables 0x00234C8C and 0x00234C84 (its
 * second base, at +0x1C): number 7, bit 7 of the word at +0x18 set, and two more zeros.
 * The rest is left as the block had it. */
#define VTABLE_234C8C 0x00234C8Cu
#define VTABLE_234C84 0x00234C84u
enum { CLASS_234C8C_NUMBER = 7, CLASS_234C8C_FLAG = 0x80 };

typedef struct {
    NumberedClassBase base;
    uint32_t second_vtable;      /* +0x1C */
    uint8_t  unknown_0x20[0x18];
    uint32_t field_0x38;         /* +0x38 */
    uint8_t  unknown_0x3C[0x10];
    uint32_t field_0x4C;         /* +0x4C */
    uint8_t  unknown_0x50[0x0C];
} Class234C8C;
_Static_assert(offsetof(Class234C8C, field_0x38) == 0x38, "Class234C8C layout");
_Static_assert(offsetof(Class234C8C, field_0x4C) == 0x4C, "Class234C8C layout");
_Static_assert(sizeof(Class234C8C) == 0x5C, "Class234C8C size");

static uint32_t class_234c8c_create(uint32_t passing)
{
    uint32_t object = object_allocate(passing, (uint32_t)sizeof(Class234C8C));
    if (!object)
        return 0;
    Class234C8C *o = GUEST(Class234C8C, object);
    numbered_base_init(&o->base, VTABLE_234C8C, CLASS_234C8C_NUMBER);
    o->base.field_0x18 |= CLASS_234C8C_FLAG;
    o->second_vtable = VTABLE_234C84;
    o->field_0x38 = 0;
    o->field_0x4C = 0;
    return object;
}

/* no arguments; the object or null is the result */
void classes_glue_class_234c8c_create(void)
{
    g_eax = class_234c8c_create(g_ecx);
    guest_return(0);
}

int classes_writes_class_234c8c_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, (uint32_t)sizeof(Class234C8C));
}

/* 0x001A2C50: a new object of the class with the vtable at 0x002400A4 for this owner: the
 * base constructor (0x001A4210, small.c) keeps the owner and sets four scales, and the
 * class adds nothing but the vtable. */
#define VTABLE_2400A4 0x002400A4u
#define CLASS_240120_CONSTRUCT_VA 0x001A4210u
enum { CLASS_2400A4_BYTES = 0x18 };

static uint32_t class_2400a4_create(uint32_t owner)
{
    uint32_t object = object_allocate(owner, CLASS_2400A4_BYTES);
    if (!object)
        return 0;
    guest_thiscall(CLASS_240120_CONSTRUCT_VA, object, 1, &owner);
    *GUEST(uint32_t, object) = VTABLE_2400A4;
    return object;
}

/* thiscall on the owner, no arguments; the object or null is the result; two registers
 * saved before the calls */
void classes_glue_class_2400a4_create(void)
{
    uint32_t owner = g_ecx, entry = g_esp;
    g_esp = entry - 8u;
    g_eax = class_2400a4_create(owner);
    g_esp = entry;
    guest_return(0);
}

int classes_writes_class_2400a4_create(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, CLASS_2400A4_BYTES);
}

/* 0x000C4B20: initialise an object with one argument (stored at +0x20): its vtables, zeroed and
 * flag fields, and two chains of sentinel entries (0x80000000 / 0x80000001 markers) one of which
 * links to the entry at +0x48 and the other to the one at +0x64. Returns the object. */
enum { VTABLE_C4B20 = 0x0023207C, VTABLE_C4B20_SECOND = 0x00232070,
       MARKER_LOW = 0x80000000u, MARKER_HIGH = 0x80000001u };

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t unknown_0x04;
    uint32_t field_0x08, field_0x0c, field_0x10, field_0x14, field_0x18;   /* 0 */
    uint32_t second_vtable;      /* +0x1C */
    uint32_t argument;           /* +0x20 */
    uint32_t unknown_0x24;
    uint8_t  flag_0x28, flag_0x29, unknown_0x2A[2];     /* 0, 1 */
    uint8_t  flag_0x2c, unknown_0x2D[3];                /* 0 */
    uint8_t  flag_0x30, unknown_0x31[3];                /* 1 */
    uint32_t field_0x34, field_0x38;     /* 0, 0 */
    uint32_t link_0x3c;          /* +0x3C  the address of the entry at +0x48 */
    uint32_t field_0x40;         /* 0 */
    uint32_t marker_0x44;        /* +0x44  0x80000001 */
    uint32_t unknown_0x48;
    uint32_t field_0x4c, field_0x50, marker_0x54;       /* 0, 0, 0x80000000 */
    uint32_t link_0x58;          /* +0x58  the address of the entry at +0x64 */
    uint32_t field_0x5c;         /* 0 */
    uint32_t marker_0x60;        /* +0x60  0x80000001 */
    uint32_t unknown_0x64;
    uint32_t field_0x68, field_0x6c, marker_0x70;       /* 0, 0, 0x80000000 */
    uint32_t field_0x74, field_0x78, marker_0x7c;
    uint32_t field_0x80, field_0x84, marker_0x88;
    uint32_t field_0x8c, field_0x90, marker_0x94;
} InitC4b20;
_Static_assert(offsetof(InitC4b20, argument) == 0x20, "InitC4b20 layout");
_Static_assert(offsetof(InitC4b20, link_0x3c) == 0x3C, "InitC4b20 layout");
_Static_assert(offsetof(InitC4b20, unknown_0x48) == 0x48, "InitC4b20 layout");
_Static_assert(offsetof(InitC4b20, link_0x58) == 0x58, "InitC4b20 layout");
_Static_assert(offsetof(InitC4b20, unknown_0x64) == 0x64, "InitC4b20 layout");
_Static_assert(offsetof(InitC4b20, marker_0x94) == 0x94, "InitC4b20 layout");

static void init_c4b20(InitC4b20 *o, uint32_t self, uint32_t argument)
{
    o->field_0x08 = 0;
    o->field_0x0c = 0;
    o->field_0x10 = 0;
    o->field_0x14 = 0;
    o->field_0x18 = 0;
    o->second_vtable = 0x00231630;   /* replaced below (kept: the original stores both) */
    o->argument = argument;
    o->vtable = VTABLE_C4B20;
    o->second_vtable = VTABLE_C4B20_SECOND;
    o->flag_0x28 = 0;
    o->flag_0x29 = 1;
    o->flag_0x2c = 0;
    o->flag_0x30 = 1;
    o->field_0x34 = 0;
    o->field_0x38 = 0;
    o->field_0x40 = 0;
    o->marker_0x44 = MARKER_HIGH;
    o->link_0x3c = self + (uint32_t)offsetof(InitC4b20, unknown_0x48);
    o->field_0x4c = 0;
    o->field_0x50 = 0;
    o->marker_0x54 = MARKER_LOW;
    o->field_0x5c = 0;
    o->marker_0x60 = MARKER_HIGH;
    o->link_0x58 = self + (uint32_t)offsetof(InitC4b20, unknown_0x64);
    o->field_0x68 = 0;
    o->field_0x6c = 0;
    o->marker_0x70 = MARKER_LOW;
    o->field_0x74 = 0;
    o->field_0x78 = 0;
    o->marker_0x7c = MARKER_LOW;
    o->field_0x80 = 0;
    o->field_0x84 = 0;
    o->marker_0x88 = MARKER_LOW;
    o->field_0x8c = 0;
    o->field_0x90 = 0;
    o->marker_0x94 = MARKER_LOW;
}

void classes_glue_init_c4b20(void)
{
    init_c4b20(GUEST(InitC4b20, g_ecx), g_ecx, guest_arg(0));
    g_eax = g_ecx;
    guest_return(4);
}

int classes_writes_init_c4b20(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(InitC4b20));
}

/* 0x00123CC0: construct an object at a position: vtable chain, a flag and counter, three words
 * copied from the defaults at 0x00278BEC, a position (x, y, z, 0) at +0x40, a scale at +0xBC;
 * then 0x0009D4B0 (not readable yet) places the object (it writes the fields at +0x50 and
 * +0xB0) using the second argument, and a flag at +0xC1 is set when the float at +0xC4 is not
 * zero (it is zero here, kept). Returns the object. */
enum { VTABLE_123CC0 = 0x00237140, VTABLE_123CC0_PART = 0x00237098, COUNT_123CC0 = 4 };
#define PLACE_OBJECT_9D4B0_VA 0x0009D4B0u

typedef struct { float x, y, z; } Position3;

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t field_0x04;         /* 0 */
    uint32_t count;              /* +0x08  4 */
    uint32_t field_0x0c;         /* 0 */
    uint8_t  flag_0x10;          /* 0 */
    uint8_t  unknown_0x11[3];
    float    defaults[3];        /* +0x14  copied from 0x00278BEC */
    uint32_t field_0x20;         /* 0 */
    uint8_t  unknown_0x24[0x1C];
    float    position[4];        /* +0x40  x, y, z, 0 */
    uint8_t  unknown_0x50[0x10];
    uint8_t  flag_0x60;          /* 1 */
    uint8_t  unknown_0x61[0x0F];
    uint32_t part_vtable;        /* +0x70 */
    float    field_0x74;         /* 1.0 */
    uint8_t  unknown_0x78[0x1C];
    float    field_0x94;         /* 1.0 */
    uint8_t  unknown_0x98[8];
    uint32_t field_0xa0;         /* 0 */
    uint8_t  unknown_0xa4[0x18];
    float    scale;              /* +0xBC */
    uint8_t  flag_0xc0;          /* 0 */
    uint8_t  flag_0xc1;          /* 0, or 1 when field_0xc4 is not zero */
    uint8_t  unknown_0xc2[2];
    float    field_0xc4;         /* 0 */
} Object123cc0;
_Static_assert(offsetof(Object123cc0, defaults) == 0x14, "Object123cc0 layout");
_Static_assert(offsetof(Object123cc0, position) == 0x40, "Object123cc0 layout");
_Static_assert(offsetof(Object123cc0, flag_0x60) == 0x60, "Object123cc0 layout");
_Static_assert(offsetof(Object123cc0, part_vtable) == 0x70, "Object123cc0 layout");
_Static_assert(offsetof(Object123cc0, field_0x94) == 0x94, "Object123cc0 layout");
_Static_assert(offsetof(Object123cc0, field_0xa0) == 0xA0, "Object123cc0 layout");
_Static_assert(offsetof(Object123cc0, scale) == 0xBC, "Object123cc0 layout");
_Static_assert(offsetof(Object123cc0, field_0xc4) == 0xC4, "Object123cc0 layout");

static void object_123cc0_init(Object123cc0 *o, uint32_t self, const Position3 *position,
                               uint32_t placement, float scale)
{
    const float *defaults = GUEST(const float, DEFAULTS_278BEC_VA);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);

    o->vtable = VTABLE_123CC0;
    o->field_0x04 = 0;
    o->field_0x0c = 0;
    o->flag_0x10 = 0;
    o->count = COUNT_123CC0;
    for (int i = 0; i < 3; i++)
        o->defaults[i] = defaults[i];
    o->field_0x20 = 0;
    o->flag_0x60 = 0;
    o->part_vtable = VTABLE_123CC0_PART;
    o->field_0x94 = one;
    o->field_0xa0 = 0;
    o->field_0x74 = one;
    o->flag_0xc0 = 0;
    o->flag_0xc1 = 0;
    o->field_0xc4 = 0.0f;
    o->position[0] = position->x;
    o->position[1] = position->y;
    o->position[2] = position->z;
    o->position[3] = 0.0f;
    o->flag_0x60 = 1;
    o->scale = scale;
    guest_thiscall(PLACE_OBJECT_9D4B0_VA, self, 1, &placement);
    if (!(o->field_0xc4 == 0.0f))
        o->flag_0xc1 = 1;
}

void classes_glue_object_123cc0_init(void)
{
    float scale;
    uint32_t scale_bits = guest_arg(2);
    memcpy(&scale, &scale_bits, sizeof scale);
    object_123cc0_init(GUEST(Object123cc0, g_ecx), g_ecx, GUEST(const Position3, guest_arg(0)),
                       guest_arg(1), scale);
    g_eax = g_ecx;
    guest_return(12);
}

int classes_writes_object_123cc0_init(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Object123cc0));
}

/* 0x000C22F0: set the object's vtable to the base class's (0x00181040 stores the vtable
 * 0x00230C9C into the first dword; a tail jump on to it). */
#define BASE_VTABLE_SETTER_VA 0x00181040u

typedef struct { uint32_t vtable; } VtableHolder;

static void base_vtable_set(uint32_t self)
{
    guest_thiscall(BASE_VTABLE_SETTER_VA, self, 0, NULL);
}

/* thiscall, no arguments; the result register is left as it was (the callee does not set it). */
void classes_glue_base_vtable_set(void)
{
    base_vtable_set(g_ecx);
    guest_return(0);
}

int classes_writes_base_vtable_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(VtableHolder));
}

/* 0x00164070: construct a child object (vtable 0x0023A2A0; 0x0023A26C is stored first and
 * overwritten, kept) of a parent: the child starts with a count of 1 in the word at +6 and
 * nothing at +8, remembers the parent (+0x0C) and a second object (+0x10), and the parent's
 * word at +6 (its reference count) goes up by one; the second object's counter at +0x24 is
 * incremented too (0x00163D00). Returns the new object. */
#define VTABLE_23A26C 0x0023A26Cu
#define VTABLE_23A2A0 0x0023A2A0u
#define COUNTER_INCREMENT_VA 0x00163D00u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint16_t unknown_0x04;
    uint16_t count;              /* +0x06 */
    uint32_t unknown_0x08;       /* +0x08 */
    uint32_t parent;             /* +0x0C */
    uint32_t other;              /* +0x10 */
} ChildOfParent;
_Static_assert(offsetof(ChildOfParent, count) == 0x06, "ChildOfParent layout");
_Static_assert(offsetof(ChildOfParent, parent) == 0x0C, "ChildOfParent layout");
_Static_assert(offsetof(ChildOfParent, other) == 0x10, "ChildOfParent layout");

typedef struct { uint8_t unknown_0x00[6]; uint16_t references; } ParentWithReferences;   /* +6 */
_Static_assert(offsetof(ParentWithReferences, references) == 0x06, "ParentWithReferences layout");

typedef struct { uint8_t unknown_0x00[0x24]; uint32_t counter; } HoldsCounter24;      /* +0x24 */
_Static_assert(offsetof(HoldsCounter24, counter) == 0x24, "HoldsCounter24 layout");

static void construct_child_of_parent(ChildOfParent *d, uint32_t parent, uint32_t other)
{
    d->count = 1;
    d->unknown_0x08 = 0;
    d->vtable = VTABLE_23A26C;
    d->parent = parent;
    GUEST(ParentWithReferences, parent)->references++;
    d->vtable = VTABLE_23A2A0;
    d->other = other;
    guest_thiscall(COUNTER_INCREMENT_VA, other, 0, NULL);
}

/* thiscall, (parent, other); ret 8; the result is the new object. */
void classes_glue_construct_child_of_parent(void)
{
    uint32_t self = g_ecx;
    construct_child_of_parent(GUEST(ChildOfParent, self), guest_arg(0), guest_arg(1));
    g_eax = self;
    guest_return(8);
}

int classes_writes_construct_child_of_parent(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(ChildOfParent));
    n = add_write_range(out, max, n, guest_arg(0) + (uint32_t)offsetof(ParentWithReferences, references),
                        sizeof(uint16_t));
    return add_write_range(out, max, n, guest_arg(1) + (uint32_t)offsetof(HoldsCounter24, counter),
                           sizeof(uint32_t));
}

/* 0x0011B980: reset an object to its starting state. Arguments: a value for +0x18 and
 * the flag word, which gets bit 0x40 added. Fills in a vector of four from 0x002509CC and
 * the three-float default at 0x00278BEC (runtime data, copied as bits) in three places,
 * four 1.0 scales, zeros, a 100.0 and a few marker words. Returns the flag word as stored. */
enum { RESET_FLAG_0x40 = 0x40 };

typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t field_0x18;         /* +0x18  the first argument */
    uint8_t  unknown_0x1C[0x58 - 0x1C];
    uint32_t values[4];          /* +0x58  from 0x002509CC */
    uint32_t vector_a[3];        /* +0x68  the default vector */
    uint32_t vector_b[3];        /* +0x74  the default vector */
    float    scale[4];           /* +0x80  1.0 */
    uint32_t vector_c[3];        /* +0x90  the default vector */
    uint32_t field_0x9C;         /* +0x9C  0 */
    uint32_t field_0xA0;         /* +0xA0  0 */
    float    scale_a4;           /* +0xA4  1.0 */
    uint32_t flags;              /* +0xA8  the second argument | 0x40 */
    uint32_t field_0xAC;         /* +0xAC  0x80000001 */
    float    field_0xB0;         /* +0xB0  100.0 */
    int32_t  field_0xB4;         /* +0xB4  -2 */
    uint32_t field_0xB8;         /* +0xB8  0 */
    uint32_t field_0xBC;         /* +0xBC  1 */
} Resettable11B980;
_Static_assert(offsetof(Resettable11B980, values) == 0x58, "Resettable11B980 layout");
_Static_assert(offsetof(Resettable11B980, vector_a) == 0x68, "Resettable11B980 layout");
_Static_assert(offsetof(Resettable11B980, vector_b) == 0x74, "Resettable11B980 layout");
_Static_assert(offsetof(Resettable11B980, scale) == 0x80, "Resettable11B980 layout");
_Static_assert(offsetof(Resettable11B980, vector_c) == 0x90, "Resettable11B980 layout");
_Static_assert(offsetof(Resettable11B980, scale_a4) == 0xA4, "Resettable11B980 layout");
_Static_assert(offsetof(Resettable11B980, flags) == 0xA8, "Resettable11B980 layout");
_Static_assert(offsetof(Resettable11B980, field_0xB0) == 0xB0, "Resettable11B980 layout");
_Static_assert(offsetof(Resettable11B980, field_0xBC) == 0xBC, "Resettable11B980 layout");

static uint32_t reset_11b980(Resettable11B980 *o, uint32_t value, uint32_t flags)
{
    const uint32_t *defaults = GUEST(const uint32_t, DEFAULTS_278BEC_VA);
    int i;

    o->field_0x18 = value;
    memcpy(o->values, GUEST(const uint32_t, DEFAULTS_2509CC_VA), sizeof o->values);
    memcpy(o->vector_a, defaults, sizeof o->vector_a);
    memcpy(o->vector_b, defaults, sizeof o->vector_b);
    for (i = 0; i < 4; i++)
        o->scale[i] = 1.0f;
    memcpy(o->vector_c, defaults, sizeof o->vector_c);
    o->scale_a4 = 1.0f;
    o->field_0x9C = 0;
    o->field_0xA0 = 0;
    o->field_0xB0 = 100.0f;
    o->flags = flags | RESET_FLAG_0x40;
    o->field_0xAC = 0x80000001u;
    o->field_0xB4 = -2;
    o->field_0xB8 = 0;
    o->field_0xBC = 1;
    return o->flags;
}

/* thiscall, (value, flags); ret 8; eax = the stored flag word */
void classes_glue_reset_11b980(void)
{
    g_eax = reset_11b980(GUEST(Resettable11B980, g_ecx), guest_arg(0), guest_arg(1));
    guest_return(8);
}

int classes_writes_reset_11b980(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Resettable11B980, field_0x18), sizeof(uint32_t));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Resettable11B980, values),
                           (uint32_t)(sizeof(Resettable11B980) - offsetof(Resettable11B980, values)));
}

/* 0x000C7BE0: construct the class with the vtable at 0x0023291C: a 1 at +6, two inline
 * arrays (a pointer to their storage and a capacity word) and a unit direction
 * (1, 2, 3) / sqrt(14) in four floats. The word at +8 is stored twice (kept). Returns this. */
#define VTABLE_23291C 0x0023291Cu

typedef struct { uint32_t first; uint32_t second; uint8_t unknown_0x08[0x14]; } Pair1C;
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint16_t unknown_0x04;
    uint16_t field_0x06;         /* +0x06  1 */
    uint32_t field_0x08;         /* +0x08 */
    uint32_t field_0x0C;         /* +0x0C */
    uint32_t field_0x10;         /* +0x10 */
    uint32_t field_0x14;         /* +0x14 */
    uint32_t field_0x18;         /* +0x18 */
    uint32_t unknown_0x1C;
    uint32_t storage_a;          /* +0x20  the address of the storage at +0x2C */
    uint32_t field_0x24;         /* +0x24 */
    uint32_t capacity_a;         /* +0x28  8, with the top bit set */
    uint8_t  unknown_0x2C[8];
    uint32_t field_0x34;         /* +0x34 */
    uint32_t field_0x38;         /* +0x38 */
    uint32_t field_0x3C;         /* +0x3C  0x80000000 */
    uint8_t  unknown_0x40[0x10];
    uint32_t zero[8];            /* +0x50 */
    float    direction[4];       /* +0x70 */
    uint8_t  unknown_0x80[0x10];
    uint32_t storage_b;          /* +0x90  the address of the pairs at +0x9C */
    uint32_t field_0x94;         /* +0x94 */
    uint32_t capacity_b;         /* +0x98  4, with the top bit set */
    Pair1C   pair[4];            /* +0x9C */
} Object23291C;
_Static_assert(offsetof(Object23291C, field_0x06) == 0x06, "Object23291C layout");
_Static_assert(offsetof(Object23291C, storage_a) == 0x20, "Object23291C layout");
_Static_assert(offsetof(Object23291C, field_0x3C) == 0x3C, "Object23291C layout");
_Static_assert(offsetof(Object23291C, zero) == 0x50, "Object23291C layout");
_Static_assert(offsetof(Object23291C, direction) == 0x70, "Object23291C layout");
_Static_assert(offsetof(Object23291C, storage_b) == 0x90, "Object23291C layout");
_Static_assert(offsetof(Object23291C, pair) == 0x9C, "Object23291C layout");
_Static_assert(offsetof(Object23291C, unknown_0x2C) == 0x2C, "Object23291C layout");

static void construct_23291c(Object23291C *o, uint32_t self)
{
    int i;
    o->field_0x06 = 1;
    o->field_0x08 = 0x00230588u;          /* overwritten just below (kept) */
    o->vtable = VTABLE_23291C;
    o->field_0x08 = 0x0023290Cu;
    o->field_0x14 = 0;
    o->field_0x10 = 0;
    o->field_0x0C = 0;
    o->field_0x18 = 0;
    o->field_0x24 = 0;
    o->capacity_a = 0x80000008u;
    o->storage_a = self + (uint32_t)offsetof(Object23291C, unknown_0x2C);
    o->field_0x34 = 0;
    o->field_0x38 = 0;
    o->field_0x3C = 0x80000000u;
    for (i = 0; i < 8; i++)
        o->zero[i] = 0;
    o->direction[0] = 0.267261237f;       /* (1, 2, 3) / sqrt(14), as stored */
    o->direction[1] = 0.534522474f;
    o->direction[2] = 0.801783741f;
    o->direction[3] = 0.801783741f;
    o->field_0x94 = 0;
    o->capacity_b = 0x80000004u;
    o->storage_b = self + (uint32_t)offsetof(Object23291C, pair);
    for (i = 0; i < 4; i++) {
        o->pair[i].first = 0;
        o->pair[i].second = 0;
    }
}

void classes_glue_construct_23291c(void)
{
    uint32_t self = g_ecx;
    construct_23291c(GUEST(Object23291C, self), self);
    g_eax = self;
    guest_return(0);
}

int classes_writes_construct_23291c(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Object23291C));
}

/* ---------------------------------------------------------------- init plus matrix rows */

/* 0x000C0820: the 0x000C36D0 initialisation (through 0x000C6FD0), then two rows of four
 * floats at +0x20 cleared to zero. Returns the object. */
typedef struct {
    InitC36D0 base;              /* +0x00 */
    uint8_t   unknown_0x18[8];
    float     rows[2][4];        /* +0x20 */
} InitWithTwoZeroRows;
_Static_assert(offsetof(InitWithTwoZeroRows, rows) == 0x20, "InitWithTwoZeroRows layout");

static void init_with_two_zero_rows(InitWithTwoZeroRows *o)
{
    init_c36d0(&o->base);
    memset(o->rows, 0, sizeof o->rows);
}

void classes_glue_init_with_two_zero_rows(void)
{
    uint32_t self = g_ecx;
    init_with_two_zero_rows(GUEST(InitWithTwoZeroRows, self));
    g_eax = self;
    guest_return(0);
}

int classes_writes_init_with_two_zero_rows(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(InitWithTwoZeroRows));
}

/* 0x00184260 (through 0x00185290): the same initialisation, then four rows at +0x20: the
 * first three the rows of a 3x3 identity (a 1.0 on the diagonal), the fourth zero.
 * Returns the object. */
typedef struct {
    InitC36D0 base;              /* +0x00 */
    uint8_t   unknown_0x18[8];
    float     rows[4][4];        /* +0x20 */
} InitWithIdentityRows;
_Static_assert(offsetof(InitWithIdentityRows, rows) == 0x20, "InitWithIdentityRows layout");

static void init_with_identity_rows(InitWithIdentityRows *o)
{
    init_c36d0(&o->base);
    memset(o->rows, 0, sizeof o->rows);
    for (int i = 0; i < 3; i++)
        o->rows[i][i] = *GUEST(const float, GAME_FLOAT_1_VA);
}

void classes_glue_init_with_identity_rows(void)
{
    uint32_t self = g_ecx;
    init_with_identity_rows(GUEST(InitWithIdentityRows, self));
    g_eax = self;
    guest_return(0);
}

int classes_writes_init_with_identity_rows(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(InitWithIdentityRows));
}

/* ---------------------------------------------------------------- constructors on the 0x00226E60 base */

/* 0x00020950 and 0x00029990: two classes that build the 0x00226E60 base (construct_226e60)
 * and then replace its vtable: 0x002275FC and 0x0022803C. Both return this. */
#define VTABLE_2275FC 0x002275FCu
#define VTABLE_22803C 0x0022803Cu

static void construct_2275fc(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_226e60(d, self, owner);
    d->vtable = VTABLE_2275FC;
}

static void construct_22803c(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_226e60(d, self, owner);
    d->vtable = VTABLE_22803C;
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_2275fc(void)
{
    uint32_t self = g_ecx;
    construct_2275fc(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

void classes_glue_construct_22803c(void)
{
    uint32_t self = g_ecx;
    construct_22803c(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* ---------------------------------------------------------------- the states built on the 0x00226E60 base */

/* The routines at 0x0001F010 and 0x0001FCD0 fill an owner's table of state objects: each
 * allocates one, constructs it with the owner and files it under a 32-bit id. The
 * constructors below are the ones that only fill the object in. All build the
 * 0x00226E60 base (construct_226e60) or the 0x0022803C class on top of it
 * (construct_22803c), then put their own vtable in place and set their own fields. */
static void construct_state_226e60(Class226E60 *d, uint32_t self, uint32_t owner, uint32_t vtable)
{
    construct_226e60(d, self, owner);
    d->vtable = vtable;
}

/* 0x000206E0: the state with the vtable at 0x002274B4; sets no fields of its own. */
#define VTABLE_2274B4 0x002274B4u

static void construct_2274b4(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_2274B4);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_2274b4(void)
{
    uint32_t self = g_ecx;
    construct_2274b4(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x0001CA70: the state with the vtable at 0x00227044; sets no fields of its own. */
#define VTABLE_227044 0x00227044u

static void construct_227044(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227044);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227044(void)
{
    uint32_t self = g_ecx;
    construct_227044(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x0001D180: the state with the vtable at 0x002271C0, on the 0x0022803C class; no fields of its own. */
#define VTABLE_2271C0 0x002271C0u

static void construct_2271c0(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_22803c(d, self, owner);
    d->vtable = VTABLE_2271C0;
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_2271c0(void)
{
    uint32_t self = g_ecx;
    construct_2271c0(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x0001D740: the state with the vtable at 0x00227268; sets no fields of its own. */
#define VTABLE_227268 0x00227268u

static void construct_227268(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227268);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227268(void)
{
    uint32_t self = g_ecx;
    construct_227268(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x000213D0: the state with the vtable at 0x002276EC; sets no fields of its own. */
#define VTABLE_2276EC 0x002276ECu

static void construct_2276ec(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_2276EC);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_2276ec(void)
{
    uint32_t self = g_ecx;
    construct_2276ec(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00021B10: the state with the vtable at 0x00227788; sets no fields of its own. */
#define VTABLE_227788 0x00227788u

static void construct_227788(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227788);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227788(void)
{
    uint32_t self = g_ecx;
    construct_227788(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00021BB0: the state with the vtable at 0x002277D4; sets no fields of its own. */
#define VTABLE_2277D4 0x002277D4u

static void construct_2277d4(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_2277D4);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_2277d4(void)
{
    uint32_t self = g_ecx;
    construct_2277d4(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00021EE0: the state with the vtable at 0x0022786C; sets no fields of its own. */
#define VTABLE_22786C 0x0022786Cu

static void construct_22786c(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_22786C);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_22786c(void)
{
    uint32_t self = g_ecx;
    construct_22786c(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x000260E0: the state with the vtable at 0x00227AF8; sets no fields of its own. */
#define VTABLE_227AF8 0x00227AF8u

static void construct_227af8(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227AF8);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227af8(void)
{
    uint32_t self = g_ecx;
    construct_227af8(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00026920: the state with the vtable at 0x00227BE8; sets no fields of its own. */
#define VTABLE_227BE8 0x00227BE8u

static void construct_227be8(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227BE8);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227be8(void)
{
    uint32_t self = g_ecx;
    construct_227be8(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00026F50: the state with the vtable at 0x00227CE8; sets no fields of its own. */
#define VTABLE_227CE8 0x00227CE8u

static void construct_227ce8(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227CE8);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227ce8(void)
{
    uint32_t self = g_ecx;
    construct_227ce8(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00027A40: the state with the vtable at 0x00227D38; sets no fields of its own. */
#define VTABLE_227D38 0x00227D38u

static void construct_227d38(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227D38);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227d38(void)
{
    uint32_t self = g_ecx;
    construct_227d38(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00028B80: the state with the vtable at 0x00227E98; sets no fields of its own. */
#define VTABLE_227E98 0x00227E98u

static void construct_227e98(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227E98);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227e98(void)
{
    uint32_t self = g_ecx;
    construct_227e98(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00028BF0: the state with the vtable at 0x00227EE8; sets no fields of its own. */
#define VTABLE_227EE8 0x00227EE8u

static void construct_227ee8(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227EE8);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227ee8(void)
{
    uint32_t self = g_ecx;
    construct_227ee8(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00028D30: the state with the vtable at 0x00227F38; sets no fields of its own. */
#define VTABLE_227F38 0x00227F38u

static void construct_227f38(Class226E60 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(d, self, owner, VTABLE_227F38);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227f38(void)
{
    uint32_t self = g_ecx;
    construct_227f38(GUEST(Class226E60, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00020970: the state with the vtable at 0x00227648: the base, and a number from the
 * caller, kept as it is. */
#define VTABLE_227648 0x00227648u

typedef struct {
    Class226E60 base;
    uint8_t  unknown_0x48[0x20];
    float    unknown_0x68;      /* +0x68  the second argument (one caller passes 5.0) */
} State227648;
_Static_assert(offsetof(State227648, unknown_0x68) == 0x68, "State227648 layout");

static void construct_227648(State227648 *d, uint32_t self, uint32_t owner, float value)
{
    construct_state_226e60(&d->base, self, owner, VTABLE_227648);
    d->unknown_0x68 = value;
}

/* thiscall, two arguments (the owner, a float passed as its bits); eax = this */
void classes_glue_construct_227648(void)
{
    uint32_t self = g_ecx;
    uint32_t value_bits = guest_arg(1);
    float value;
    memcpy(&value, &value_bits, sizeof value);
    construct_227648(GUEST(State227648, self), self, guest_arg(0), value);
    g_eax = self;
    guest_return(8);
}

int classes_writes_construct_227648(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(State227648));
}

/* 0x0001D8F0: the state with the vtable at 0x00227308: the base, and two zeros. */
#define VTABLE_227308 0x00227308u

typedef struct {
    Class226E60 base;
    uint32_t unknown_0x48[2];   /* +0x48 */
} State227308;
_Static_assert(offsetof(State227308, unknown_0x48) == 0x48, "State227308 layout");

static void construct_227308(State227308 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(&d->base, self, owner, VTABLE_227308);
    d->unknown_0x48[0] = 0;
    d->unknown_0x48[1] = 0;
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227308(void)
{
    uint32_t self = g_ecx;
    construct_227308(GUEST(State227308, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int classes_writes_construct_227308(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(State227308));
}

/* 0x0001B6F0: the state with the vtable at 0x00226EAC: the base, no index yet (-1), and
 * two zeros. */
#define VTABLE_226EAC 0x00226EACu

typedef struct {
    Class226E60 base;
    uint32_t unknown_0x48;      /* +0x48 */
    int32_t  index;             /* +0x4C  -1: none */
    uint32_t unknown_0x50;      /* +0x50 */
} State226EAC;
_Static_assert(offsetof(State226EAC, unknown_0x50) == 0x50, "State226EAC layout");

static void construct_226eac(State226EAC *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(&d->base, self, owner, VTABLE_226EAC);
    d->unknown_0x48 = 0;
    d->unknown_0x50 = 0;
    d->index = -1;
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_226eac(void)
{
    uint32_t self = g_ecx;
    construct_226eac(GUEST(State226EAC, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int classes_writes_construct_226eac(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(State226EAC));
}

/* 0x00021C50: the state with the vtable at 0x00227820: the base, two flags cleared and a
 * value of 1.0. */
#define VTABLE_227820 0x00227820u

typedef struct {
    Class226E60 base;
    uint8_t  flags_0x48[2];     /* +0x48 */
    uint8_t  unknown_0x4A[2];
    float    scale;             /* +0x4C  1.0; entering the state sets it back to 1.0 */
} StateWithScale;
_Static_assert(offsetof(StateWithScale, scale) == 0x4C, "StateWithScale layout");

static void clear_flags_and_scale(StateWithScale *d)
{
    d->flags_0x48[0] = 0;
    d->flags_0x48[1] = 0;
    d->scale = 1.0f;
}

static void construct_227820(StateWithScale *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(&d->base, self, owner, VTABLE_227820);
    clear_flags_and_scale(d);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227820(void)
{
    uint32_t self = g_ecx;
    construct_227820(GUEST(StateWithScale, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int classes_writes_state_with_scale(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(StateWithScale));
}

/* 0x00026BF0: the state with the vtable at 0x00227C34: the same fields as 0x00227820's. */
#define VTABLE_227C34 0x00227C34u

static void construct_227c34(StateWithScale *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(&d->base, self, owner, VTABLE_227C34);
    clear_flags_and_scale(d);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227c34(void)
{
    uint32_t self = g_ecx;
    construct_227c34(GUEST(StateWithScale, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00029160: the state with the vtable at 0x00227FE8: the base, a 0x00226F44 object
 * inside it that takes the vtable at 0x00227FDC, its flag cleared, and the global flag at
 * 0x0025AB40 cleared too. */
#define VTABLE_227FE8 0x00227FE8u
#define VTABLE_227FDC 0x00227FDCu
#define FLAG_25AB40_VA 0x0025AB40u

typedef struct {
    Class226E60 base;
    Class226F44 part;           /* +0x48 */
    uint8_t  flag_0x5C;         /* +0x5C */
} State227FE8;
_Static_assert(offsetof(State227FE8, flag_0x5C) == 0x5C, "State227FE8 layout");

static void construct_227fe8(State227FE8 *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(&d->base, self, owner, VTABLE_227FE8);
    construct_226f44(&d->part);
    d->part.vtable = VTABLE_227FDC;
    d->flag_0x5C = 0;
    *GUEST(uint8_t, FLAG_25AB40_VA) = 0;
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227fe8(void)
{
    uint32_t self = g_ecx;
    construct_227fe8(GUEST(State227FE8, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int classes_writes_construct_227fe8(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(State227FE8));
    return add_write_range(out, max, n, FLAG_25AB40_VA, sizeof(uint8_t));
}

/* 0x0001C5E0: the state with the vtable at 0x00226FF8: the base, no index yet (-1), the
 * default vector and two zeros. */
#define VTABLE_226FF8 0x00226FF8u

typedef struct {
    Class226E60 base;
    uint32_t unknown_0x48;      /* +0x48 */
    int32_t  index;             /* +0x4C  -1: none */
    uint8_t  unknown_0x50[8];
    uint32_t vector[3];         /* +0x58  the default at 0x00278BEC, copied as bits */
    uint32_t unknown_0x64;      /* +0x64 */
} StateWithVector;
_Static_assert(offsetof(StateWithVector, vector) == 0x58, "StateWithVector layout");

static void set_vector_defaults(StateWithVector *d)
{
    const uint32_t *defaults = GUEST(const uint32_t, DEFAULTS_278BEC_VA);
    d->index = -1;
    d->unknown_0x48 = 0;
    for (int i = 0; i < 3; i++)
        d->vector[i] = defaults[i];
    d->unknown_0x64 = 0;
}

static void construct_226ff8(StateWithVector *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(&d->base, self, owner, VTABLE_226FF8);
    set_vector_defaults(d);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_226ff8(void)
{
    uint32_t self = g_ecx;
    construct_226ff8(GUEST(StateWithVector, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int classes_writes_state_with_vector(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(StateWithVector));
}

/* 0x0002DD90: the state with the vtable at 0x00228314: the same fields as 0x00226FF8's. */
#define VTABLE_228314 0x00228314u

static void construct_228314(StateWithVector *d, uint32_t self, uint32_t owner)
{
    construct_state_226e60(&d->base, self, owner, VTABLE_228314);
    set_vector_defaults(d);
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_228314(void)
{
    uint32_t self = g_ecx;
    construct_228314(GUEST(StateWithVector, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

/* 0x00028260: the state with the vtable at 0x00227E38, on the 0x0022803C class: two flags
 * and three words cleared. */
#define VTABLE_227E38 0x00227E38u

typedef struct {
    Class226E60 base;
    uint8_t  unknown_0x48[4];
    uint8_t  flag_0x4C;         /* +0x4C */
    uint32_t unknown_0x50[3];   /* +0x50 */
    uint8_t  flag_0x5C;         /* +0x5C */
} State227E38;
_Static_assert(offsetof(State227E38, flag_0x5C) == 0x5C, "State227E38 layout");

static void construct_227e38(State227E38 *d, uint32_t self, uint32_t owner)
{
    construct_22803c(&d->base, self, owner);
    d->base.vtable = VTABLE_227E38;
    d->flag_0x4C = 0;
    for (int i = 0; i < 3; i++)
        d->unknown_0x50[i] = 0;
    d->flag_0x5C = 0;
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227e38(void)
{
    uint32_t self = g_ecx;
    construct_227e38(GUEST(State227E38, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int classes_writes_construct_227e38(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(State227E38));
}

/* 0x00026900, 0x00026D70, 0x00027ED0: three states built on another state: construct that
 * one, then their own vtable and fields, all zero. All return the state. */
#define CONSTRUCT_227E38_VA 0x00028260u
#define CONSTRUCT_227308_VA 0x0001D8F0u
#define CONSTRUCT_227648_VA 0x00020970u
#define VTABLE_227B98 0x00227B98u
#define VTABLE_227C90 0x00227C90u
#define VTABLE_227D90 0x00227D90u

typedef struct {
    State227E38 base;
    uint32_t unknown_0x60;      /* +0x60 */
} State227B98;
_Static_assert(offsetof(State227B98, unknown_0x60) == 0x60, "State227B98 layout");

typedef struct {
    State227308 base;
    uint32_t unknown_0x50;      /* +0x50 */
    uint8_t  flag_0x54;         /* +0x54 */
} State227C90;
_Static_assert(offsetof(State227C90, unknown_0x50) == 0x50, "State227C90 layout");
_Static_assert(offsetof(State227C90, flag_0x54) == 0x54, "State227C90 layout");

typedef struct {
    State227648 base;
    uint8_t  unknown_0x6C[8];
    uint32_t unknown_0x74;      /* +0x74 */
    uint8_t  flag_0x78;         /* +0x78 */
} State227D90;
_Static_assert(offsetof(State227D90, unknown_0x74) == 0x74, "State227D90 layout");
_Static_assert(offsetof(State227D90, flag_0x78) == 0x78, "State227D90 layout");

static uint32_t construct_227b98(uint32_t self, uint32_t owner)
{
    State227B98 *d = GUEST(State227B98, self);
    guest_thiscall(CONSTRUCT_227E38_VA, self, 1, &owner);
    d->base.base.vtable = VTABLE_227B98;
    d->unknown_0x60 = 0;
    return self;
}

static uint32_t construct_227c90(uint32_t self, uint32_t owner)
{
    State227C90 *d = GUEST(State227C90, self);
    guest_thiscall(CONSTRUCT_227308_VA, self, 1, &owner);
    d->unknown_0x50 = 0;
    d->flag_0x54 = 0;
    d->base.base.vtable = VTABLE_227C90;
    return self;
}

/* `value_bits` is the float the base state keeps, handed on as it came. */
static uint32_t construct_227d90(uint32_t self, uint32_t owner, uint32_t value_bits)
{
    State227D90 *d = GUEST(State227D90, self);
    const uint32_t args[2] = { owner, value_bits };
    guest_thiscall(CONSTRUCT_227648_VA, self, 2, args);
    d->unknown_0x74 = 0;
    d->flag_0x78 = 0;
    d->base.base.vtable = VTABLE_227D90;
    return self;
}

/* thiscall; the owner (the third: and a float as its bits); callee pops; eax = this */
void classes_glue_construct_227b98(void) { g_eax = construct_227b98(g_ecx, guest_arg(0)); guest_return(4); }
void classes_glue_construct_227c90(void) { g_eax = construct_227c90(g_ecx, guest_arg(0)); guest_return(4); }
void classes_glue_construct_227d90(void) { g_eax = construct_227d90(g_ecx, guest_arg(0), guest_arg(1)); guest_return(8); }

int classes_writes_construct_227b98(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(State227B98)); }
int classes_writes_construct_227c90(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(State227C90)); }
int classes_writes_construct_227d90(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(State227D90)); }

/* 0x000AA6C0: construct self: stamp the vtable, the counts 0x1FE/0x1FE, the
 * 1.0 floats and the two 1 words, the -1 slot at +4, then init_sentinel_pair
 * on the pair at self + 0x4C. thiscall; ret 0; eax = self. */
#define INIT_SENTINEL_AA6C0_VA 0x0010D940u

typedef struct {
    uint32_t vtable_0x00;        /* +0x00: stamped 0x0022AEC0 */
    uint32_t sentinel_0x04;      /* +0x04: -1 */
    uint32_t count_0x08;         /* +0x08: 0x1FE */
    uint32_t count_0x0C;         /* +0x0C: 0x1FE */
    uint8_t  unknown_0x10[0x14];
    float    scale_0x24;         /* +0x24: 1.0 */
    uint16_t one_0x28;           /* +0x28: 1 */
    uint16_t one_0x2A;           /* +0x2A: 1 */
    float    scale_0x2C;         /* +0x2C: 1.0 */
    float    scale_0x30;         /* +0x30: 1.0 */
    float    scale_0x34;         /* +0x34: 1.0 */
    uint32_t zero_0x38;
    uint32_t zero_0x3C;
    uint32_t zero_0x40;
    uint32_t zero_0x44;
    uint32_t zero_0x48;
    uint8_t  pair_0x4C[8];       /* +0x4C: the sentinel pair the callee fills */
} ConstructedAA6C0;
_Static_assert(offsetof(ConstructedAA6C0, pair_0x4C) == 0x4C, "ConstructedAA6C0");

static uint32_t construct_with_sentinel(uint32_t self)
{
    ConstructedAA6C0 *o = GUEST(ConstructedAA6C0, self);
    o->vtable_0x00 = 0x0022AEC0u;
    o->sentinel_0x04 = 0xFFFFFFFFu;
    o->count_0x08 = 0x1FEu;
    o->count_0x0C = 0x1FEu;
    o->scale_0x24 = 1.0f;
    o->scale_0x2C = 1.0f;
    o->scale_0x30 = 1.0f;
    o->scale_0x34 = 1.0f;
    o->one_0x28 = 1u;
    o->one_0x2A = 1u;
    o->zero_0x38 = 0u;
    o->zero_0x3C = 0u;
    o->zero_0x40 = 0u;
    o->zero_0x44 = 0u;
    o->zero_0x48 = 0u;
    guest_thiscall(INIT_SENTINEL_AA6C0_VA,
                   self + (uint32_t)offsetof(ConstructedAA6C0, pair_0x4C), 0, NULL);
    return self;
}

void classes_glue_construct_sentinel(void)
{
    g_eax = construct_with_sentinel(g_ecx);
    guest_return(0);
}

int classes_writes_construct_sentinel(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x54u);
}

/* 0x000AA720: construct an object of the class with the vtable at 0x0022AF08, whose base
 * is the class above: the base's constructor, then the vtable. Returns the object. */
#define CONSTRUCT_SENTINEL_VA 0x000AA6C0u
#define VTABLE_22AF08 0x0022AF08u

static uint32_t construct_22af08(uint32_t self)
{
    guest_thiscall(CONSTRUCT_SENTINEL_VA, self, 0, NULL);
    GUEST(ConstructedAA6C0, self)->vtable_0x00 = VTABLE_22AF08;
    return self;
}

/* thiscall, no arguments; one saved register below the call; eax = the object. Writes
 * what the base's constructor does. */
void classes_glue_construct_22af08(void)
{
    uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = construct_22af08(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00114750: an empty 0x1C-byte record, as it goes into the array 0x0010C6D0 keeps: all
 * zero but the word at +0x0C, which starts at 1. Returns the record. */
typedef struct {
    uint32_t flags;              /* +0x00  bit 0: in use */
    uint32_t zero_0x04[2];
    uint32_t one_0x0C;           /* +0x0C */
    uint32_t zero_0x10[3];
} Record114750;
_Static_assert(offsetof(Record114750, one_0x0C) == 0x0C, "Record114750 layout");
_Static_assert(sizeof(Record114750) == 0x1C, "Record114750 layout");

static void record_114750_init(Record114750 *r)
{
    memset(r, 0, sizeof *r);
    r->one_0x0C = 1;
}

/* thiscall, no arguments; eax = the record */
void classes_glue_record_114750_init(void)
{
    record_114750_init(GUEST(Record114750, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int classes_writes_record_114750_init(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Record114750));
}

/* 0x0001D3D0: the state with the vtable at 0x00227218 on the 0x00226E60 base: a value of
 * 6.25, two copies of the default vector (0x00278BEC) and two zeros. */
#define VTABLE_227218 0x00227218u

typedef struct {
    Class226E60 base;
    uint32_t unknown_0x48;      /* +0x48  0 */
    float    unknown_0x4C;      /* +0x4C  6.25 */
    uint32_t vector_a[3];       /* +0x50  the default, copied as bits */
    uint32_t vector_b[3];       /* +0x5C  the same */
    uint32_t unknown_0x68;      /* +0x68  0 */
} State227218;
_Static_assert(offsetof(State227218, unknown_0x48) == 0x48, "State227218 layout");
_Static_assert(offsetof(State227218, vector_b) == 0x5C, "State227218 layout");
_Static_assert(offsetof(State227218, unknown_0x68) == 0x68, "State227218 layout");

static void construct_227218(State227218 *d, uint32_t self, uint32_t owner)
{
    const uint32_t *defaults = GUEST(const uint32_t, DEFAULTS_278BEC_VA);
    construct_226e60(&d->base, self, owner);
    d->base.vtable = VTABLE_227218;
    d->unknown_0x4C = 6.25f;
    d->unknown_0x48 = 0;
    for (int i = 0; i < 3; i++) {
        d->vector_a[i] = defaults[i];
        d->vector_b[i] = defaults[i];
    }
    d->unknown_0x68 = 0;
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227218(void)
{
    const uint32_t self = g_ecx;
    construct_227218(GUEST(State227218, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int classes_writes_construct_227218(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(State227218));
}

/* 0x00026800: the state with the vtable at 0x00227B4C on the 0x00226E60 base: a 0x00226F44
 * object inside it that takes the vtable at 0x00227B44, a range of 1.0 to 5.0, and a first
 * value drawn at random from that range (the generator at 0x00278A58). */
#define VTABLE_227B4C 0x00227B4Cu
#define VTABLE_227B44 0x00227B44u
#define STATE_227B4C_RNG_VA 0x00278A58u
#define RNG_IN_RANGE_FLOAT_VA 0x000D4300u

typedef struct {
    Class226E60 base;
    Class226F44 part;           /* +0x48 */
    float    range[2];          /* +0x5C  lowest, highest */
    float    drawn;             /* +0x64  low + unit * (high - low) */
} State227B4C;
_Static_assert(offsetof(State227B4C, part) == 0x48, "State227B4C layout");
_Static_assert(offsetof(State227B4C, range) == 0x5C, "State227B4C layout");
_Static_assert(offsetof(State227B4C, drawn) == 0x64, "State227B4C layout");

static void construct_227b4c(State227B4C *d, uint32_t self, uint32_t owner)
{
    const uint32_t range_arg[1] = { self + (uint32_t)offsetof(State227B4C, range) };
    construct_226e60(&d->base, self, owner);
    construct_226f44(&d->part);
    d->base.vtable = VTABLE_227B4C;
    d->part.vtable = VTABLE_227B44;
    d->range[0] = 1.0f;
    d->range[1] = 5.0f;
    guest_thiscall(RNG_IN_RANGE_FLOAT_VA, STATE_227B4C_RNG_VA, 1, range_arg);
    d->drawn = (float)guest_pop_st0();
}

/* thiscall, one argument (the owner); eax = this */
void classes_glue_construct_227b4c(void)
{
    const uint32_t self = g_ecx;
    construct_227b4c(GUEST(State227B4C, self), self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int classes_writes_construct_227b4c(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(State227B4C));
    return add_write_range(out, max, n, STATE_227B4C_RNG_VA, sizeof(uint32_t));   /* the draw */
}

/* 0x000D9F50: construct an object of the class with the vtable at 0x00233980:
 * run the base constructor 0x000DA9E0 (which stores 0x002339F8 and, through
 * its own base, 0x00233A08), then replace the vtable and clear the two words
 * after it. Returns self. */
#define CONSTRUCT_2339F8_VA 0x000DA9E0u
#define VTABLE_233980 0x00233980u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t zero_0x04;
    uint32_t zero_0x08;
} Obj233980;

static uint32_t construct_233980(uint32_t self_va)
{
    guest_thiscall(CONSTRUCT_2339F8_VA, self_va, 0, NULL);
    Obj233980 *o = GUEST(Obj233980, self_va);
    o->vtable = VTABLE_233980;
    o->zero_0x04 = 0;
    o->zero_0x08 = 0;
    return self_va;
}

void classes_glue_construct_233980(void)
{
    g_eax = construct_233980(g_ecx);
    guest_return(0);
}

int classes_writes_construct_233980(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0xCu);
}

/* 0x000D9510: construct a named object of the class with the vtable at
 * 0x0023389C: store the vtable, copy the name argument into +5 (bounded by
 * 0x10, always terminated), self-link the list node at +0x18, mark +4, and
 * append the record at [0x00250AF0]+self to the global list whose sentinel
 * head is 0x00250AE4 and whose tail pointer is 0x00250AE8, bumping the count
 * at 0x00250AF4. Returns self. */
#define VTABLE_23389C 0x0023389Cu
#define NAME_COPY_9510_VA 0x000D52A0u
#define LIST_HEAD_9510_VA 0x00250AE4u
#define LIST_TAIL_9510_VA 0x00250AE8u
#define LIST_BASE_9510_VA 0x00250AF0u
#define LIST_COUNT_9510_VA 0x00250AF4u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint8_t  marked_0x04;        /* +0x04 */
    uint8_t  name_0x05[0x10];    /* +0x05  strncpy(name, arg, 0x10): all 0x10 written */
    uint8_t  unknown_0x15[3];
    uint32_t node_0x18;          /* +0x18  self-linked node: next, prev, object */
    uint32_t node_prev_0x1C;
    uint32_t node_obj_0x20;
} NamedObj_9510;
_Static_assert(offsetof(NamedObj_9510, name_0x05) == 0x05, "name at +5");
_Static_assert(offsetof(NamedObj_9510, node_0x18) == 0x18, "node at +0x18");
_Static_assert(sizeof(NamedObj_9510) == 0x24, "written span");

typedef struct {
    uint32_t back_0x00;          /* +0x00  the list sentinel, 0x00250AE4 */
    uint32_t prev_0x04;          /* +0x04  the old tail */
    uint32_t obj_0x08;           /* +0x08  this object */
} ListRec_9510;

static uint32_t construct_named_object(uint32_t self_va, uint32_t name_va)
{
    NamedObj_9510 *o = GUEST(NamedObj_9510, self_va);
    o->vtable = VTABLE_23389C;
    uint32_t name_at = self_va + (uint32_t)offsetof(NamedObj_9510, name_0x05);
    const uint32_t size_arg = 0x10u;
    guest_call(NAME_COPY_9510_VA, name_at, name_va, 1, &size_arg);
    uint32_t node_at = self_va + (uint32_t)offsetof(NamedObj_9510, node_0x18);
    o->node_0x18 = node_at;
    o->node_prev_0x1C = node_at;
    o->node_obj_0x20 = 0;
    o->marked_0x04 = 1;
    uint32_t rec_va = GUEST_U32(LIST_BASE_9510_VA) + self_va;
    uint32_t tail_va = GUEST_U32(LIST_TAIL_9510_VA);
    if (rec_va != 0)
    {
        ListRec_9510 *rec = GUEST(ListRec_9510, rec_va);
        rec->back_0x00 = LIST_HEAD_9510_VA;
        rec->prev_0x04 = tail_va;
        rec->obj_0x08 = self_va;
    }
    GUEST_U32(LIST_TAIL_9510_VA) = rec_va;
    GUEST_U32(tail_va) = rec_va;
    GUEST_U32(LIST_COUNT_9510_VA) = GUEST_U32(LIST_COUNT_9510_VA) + 1u;
    return self_va;
}

void classes_glue_construct_named_object(void)
{
    g_eax = construct_named_object(g_ecx, guest_arg(0));
    guest_return(4);
}

int classes_writes_construct_named_object(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(NamedObj_9510));
    if (n < 0)
        return -1;
    n = add_write_range(out, max, n, LIST_TAIL_9510_VA, 4u);
    if (n < 0)
        return -1;
    n = add_write_range(out, max, n, LIST_COUNT_9510_VA, 4u);
    if (n < 0)
        return -1;
    uint32_t tail_va = GUEST_U32(LIST_TAIL_9510_VA);
    n = add_write_range(out, max, n, tail_va, 4u);
    if (n < 0)
        return -1;
    uint32_t rec_va = GUEST_U32(LIST_BASE_9510_VA) + g_ecx;
    if (rec_va == 0)
        return n;
    return add_write_range(out, max, n, rec_va, sizeof(ListRec_9510));
}

/* 0x000D9A30: set up the "callstack" object: clear the word at 0x0027D518, then construct
 * the object in the storage the pointer at 0x00250AFC names: a named object
 * (construct_named_object, which also puts it on the global list) with its own vtable.
 * Without storage only the word is cleared. Returns the object. */
#define CALLSTACK_WORD_VA 0x0027D518u
#define CALLSTACK_HOLDER_VA 0x00250AFCu
#define CALLSTACK_NAME_VA 0x00233904u              /* "callstack" */
#define CONSTRUCT_NAMED_OBJECT_VA 0x000D9510u
#define VTABLE_23508C 0x0023508Cu

static uint32_t construct_callstack_object(void)
{
    const uint32_t object = GUEST_U32(CALLSTACK_HOLDER_VA);
    const uint32_t name = CALLSTACK_NAME_VA;
    GUEST_U32(CALLSTACK_WORD_VA) = 0;
    if (object) {
        guest_thiscall(CONSTRUCT_NAMED_OBJECT_VA, object, 1, &name);
        GUEST(NamedObj_9510, object)->vtable = VTABLE_23508C;
    }
    return object;
}

/* no arguments; one saved register below the call. eax ends as the object (the
 * constructor's result), and is the caller's own when there is none. */
void classes_glue_construct_callstack_object(void)
{
    uint32_t entry = g_esp, eax = g_eax, object;
    g_esp = entry - 4u;
    object = construct_callstack_object();
    g_eax = object ? object : eax;
    g_esp = entry;
    guest_return(0);
}

/* the word; the object, and the global list it joins (as construct_named_object declares) */
int classes_writes_construct_callstack_object(GuestRange *out, int max)
{
    const uint32_t object = GUEST_U32(CALLSTACK_HOLDER_VA);
    const uint32_t record = GUEST_U32(LIST_BASE_9510_VA) + object;
    int n = add_write_range(out, max, 0, CALLSTACK_WORD_VA, sizeof(uint32_t));
    if (!object)
        return n;
    n = add_write_range(out, max, n, object, sizeof(NamedObj_9510));
    n = add_write_range(out, max, n, LIST_TAIL_9510_VA, sizeof(uint32_t));
    n = add_write_range(out, max, n, LIST_COUNT_9510_VA, sizeof(uint32_t));
    n = add_write_range(out, max, n, GUEST_U32(LIST_TAIL_9510_VA), sizeof(uint32_t));
    return record ? add_write_range(out, max, n, record, sizeof(ListRec_9510)) : n;
}

/* 0x000D7540: construct the game's one error-handling object in the memory *0x00250A5C
 * points at: a named object ("error", 0x000D9510) with the vtable at 0x00233678, a count
 * of 3 and a cleared 0x14-byte buffer. Its handler (+0x44) is cleared, then set by the
 * registration at 0x000D9400. Does nothing when the pointer is null. Returns the buffer's
 * address, or 0 when there is no object. */
#define ERROR_OBJECT_HOLDER_VA 0x00250A5Cu
#define ERROR_OBJECT_NAME_VA   0x00233680u   /* "error" */
#define VTABLE_233678          0x00233678u
#define CONSTRUCT_NAMED_OBJECT_VA 0x000D9510u
#define ERROR_HANDLER_REGISTER_VA 0x000D9400u
enum { ERROR_BUFFER_SIZE = 0x14 };

typedef struct {
    NamedObj_9510 base;          /* +0x00 */
    uint32_t unknown_0x24;       /* +0x24  0 */
    uint32_t unknown_0x28;       /* +0x28  0 */
    uint32_t count_0x2C;         /* +0x2C  3 */
    uint8_t  buffer[ERROR_BUFFER_SIZE];   /* +0x30 */
    uint32_t handler;            /* +0x44 */
    uint8_t  registration[];     /* +0x48  the object handed to the registration */
} ErrorObject;
_Static_assert(offsetof(ErrorObject, unknown_0x24) == 0x24, "ErrorObject layout");
_Static_assert(offsetof(ErrorObject, buffer) == 0x30, "ErrorObject layout");
_Static_assert(offsetof(ErrorObject, handler) == 0x44, "ErrorObject layout");
_Static_assert(offsetof(ErrorObject, registration) == 0x48, "ErrorObject layout");

static uint32_t error_object_construct(void)
{
    const uint32_t self = GUEST_U32(ERROR_OBJECT_HOLDER_VA);
    const uint32_t name[1] = { ERROR_OBJECT_NAME_VA }, size[1] = { ERROR_BUFFER_SIZE };
    ErrorObject *o = GUEST(ErrorObject, self);

    if (!self)
        return 0;
    guest_thiscall(CONSTRUCT_NAMED_OBJECT_VA, self, 1, name);
    o->base.vtable = VTABLE_233678;
    o->unknown_0x24 = 0;
    o->unknown_0x28 = 0;
    o->count_0x2C = 3;
    o->handler = 0;
    guest_thiscall(ERROR_HANDLER_REGISTER_VA, self + (uint32_t)offsetof(ErrorObject, registration), 0, NULL);
    return guest_call(MEM_FILL_VA, self + (uint32_t)offsetof(ErrorObject, buffer), 0, 1, size);
}

/* no arguments; eax = the buffer's address, or the caller's when there is no object */
void classes_glue_error_object_construct(void)
{
    const uint32_t buffer = error_object_construct();
    if (buffer)
        g_eax = buffer;
    guest_return(0);
}

/* What constructing a named object at `self` writes besides the object itself: the global
 * list's tail and count, the old tail's link, and the object's own list record. */
static int named_object_list_ranges(GuestRange *out, int max, int n, uint32_t self)
{
    const uint32_t record = GUEST_U32(LIST_BASE_9510_VA) + self;
    n = add_write_range(out, max, n, LIST_TAIL_9510_VA, sizeof(uint32_t));
    n = add_write_range(out, max, n, LIST_COUNT_9510_VA, sizeof(uint32_t));
    n = add_write_range(out, max, n, GUEST_U32(LIST_TAIL_9510_VA), sizeof(uint32_t));
    if (record)
        n = add_write_range(out, max, n, record, sizeof(ListRec_9510));
    return n;
}

int classes_writes_error_object_construct(GuestRange *out, int max)
{
    extern int objects_writes_register_object_d91f0(GuestRange *, int);
    const uint32_t self = GUEST_U32(ERROR_OBJECT_HOLDER_VA);
    int n, registered;
    if (!self)
        return 0;                /* nothing written; the result register is compared */
    n = add_write_range(out, max, 0, self, sizeof(ErrorObject));
    n = named_object_list_ranges(out, max, n, self);
    if (n < 0)
        return -1;
    registered = objects_writes_register_object_d91f0(out + n, max - n);
    return registered < 0 ? -1 : n + registered;
}

/* 0x000B0B50: construct an object of the class with the vtable at 0x00230654:
 * copy the two 3-dword argument blocks to +4 and +0x10, store the length of
 * the second triple (0x000D4E40, x87 float) at +0x1C, and clear +0x20..+0x2C.
 * Returns self. */
#define VTABLE_230654 0x00230654u
#define VEC3_LEN_B0B50_VA 0x000D4E40u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t a_0x04[3];          /* +0x04  the first argument block */
    uint32_t b_0x10[3];          /* +0x10  the second argument block */
    float length_0x1C;           /* +0x1C  the second triple's length */
    uint32_t zero_0x20;
    uint32_t zero_0x24;
    uint32_t zero_0x28;
    uint8_t  zero_0x2C;
} Vec3Pair_B0B50;
_Static_assert(offsetof(Vec3Pair_B0B50, b_0x10) == 0x10, "b at +0x10");
_Static_assert(offsetof(Vec3Pair_B0B50, length_0x1C) == 0x1C, "length at +0x1C");
_Static_assert(offsetof(Vec3Pair_B0B50, zero_0x2C) == 0x2C, "tail byte at +0x2C");

static void construct_vec3_pair(uint32_t self_va, uint32_t a, uint32_t b)
{
    Vec3Pair_B0B50 *o = GUEST(Vec3Pair_B0B50, self_va);
    const uint32_t *sa = GUEST(const uint32_t, a);
    const uint32_t *sb = GUEST(const uint32_t, b);
    o->vtable = VTABLE_230654;
    for (unsigned i = 0; i < 3u; i++)
    {
        o->a_0x04[i] = sa[i];
        o->b_0x10[i] = sb[i];
    }
    const uint32_t b_at = self_va + (uint32_t)offsetof(Vec3Pair_B0B50, b_0x10);
    guest_call(VEC3_LEN_B0B50_VA, b_at, 0, 0, NULL);
    o->length_0x1C = (float)guest_pop_st0();
    o->zero_0x20 = 0;
    o->zero_0x24 = 0;
    o->zero_0x28 = 0;
    o->zero_0x2C = 0;
}

void classes_glue_construct_vec3_pair(void)
{
    uint32_t self = g_ecx;
    construct_vec3_pair(self, guest_arg(0), guest_arg(1));
    g_eax = self;
    guest_return(8);
}

int classes_writes_construct_vec3_pair(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x2Du);
}

/* 0x000E5010 and 0x000F58D0: two parameter blocks sharing one head: a vtable, three zero
 * words, a kind, the address of the block's own NamedRecord (0x000E4F90 constructs it
 * at the end of the block) and a zero half-word; between them the class's default values,
 * read from the image. What the values control is not known yet. */
#define VTABLE_2346F0 0x002346F0u
#define VTABLE_234F50 0x00234F50u
#define DEFAULT_FIFTH_VA     0x00228B00u   /* 0.2f */
#define DEFAULT_50_DEGREES_VA 0x00234F80u  /* 0.87266463f, 50 degrees in radians */
#define DEFAULT_THOUSAND_VA  0x00230330u   /* 1000.0f */
#define DEFAULT_THIRTY_VA    0x002305A4u   /* 30.0f */
enum { PARAMETER_KIND_TEN_VALUES = 4, PARAMETER_KIND_ANGLE = 2 };

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t zero_0x04[3];
    uint32_t kind;               /* +0x10 */
    uint32_t record_va;          /* +0x14  NamedRecord *, the one at the end of the block */
    uint16_t zero_0x18;
    uint16_t unknown_0x1A;
} ParameterHead;
_Static_assert(sizeof(ParameterHead) == 0x1C, "ParameterHead layout");

typedef struct {
    ParameterHead head;          /* +0x00 */
    float       values[10];      /* +0x1C .. +0x40 */
    NamedRecord record;          /* +0x44 */
} TenValueParameters;
_Static_assert(offsetof(TenValueParameters, record) == 0x44, "TenValueParameters layout");
_Static_assert(sizeof(TenValueParameters) == 0xF8, "TenValueParameters layout");

typedef struct {
    ParameterHead head;          /* +0x00 */
    float       zero_0x1C[2];
    float       one_0x24;
    float       angle;           /* +0x28  50 degrees */
    float       half_0x2C;
    float       thousand_0x30;
    float       zero_0x34;
    float       thirty_0x38;
    float       one_0x3C;
    float       zero_0x40;
    uint32_t    zero_0x44;
    NamedRecord record;          /* +0x48 */
} AngleParameters;
_Static_assert(offsetof(AngleParameters, angle) == 0x28, "AngleParameters layout");
_Static_assert(offsetof(AngleParameters, zero_0x44) == 0x44, "AngleParameters layout");
_Static_assert(offsetof(AngleParameters, record) == 0x48, "AngleParameters layout");
_Static_assert(sizeof(AngleParameters) == 0xFC, "AngleParameters layout");

static void parameter_head_set(ParameterHead *head, uint32_t vtable, uint32_t kind, uint32_t record_va)
{
    head->vtable = vtable;
    memset(head->zero_0x04, 0, sizeof head->zero_0x04);
    head->kind = kind;
    head->record_va = record_va;
    head->zero_0x18 = 0;
}

/* 0x000E5010: the block of kind 4. Its ten values start as
 * 1, 1, 1, 0, 1, 0, 0.2, 0.2, 0.2, 1. */
static void ten_value_parameters_construct(TenValueParameters *p, uint32_t self_va)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    const float fifth = *GUEST(const float, DEFAULT_FIFTH_VA);
    const float defaults[10] = { one, one, one, 0.0f, one, 0.0f, fifth, fifth, fifth, one };

    parameter_head_set(&p->head, VTABLE_2346F0, PARAMETER_KIND_TEN_VALUES,
                       self_va + (uint32_t)offsetof(TenValueParameters, record));
    memcpy(p->values, defaults, sizeof p->values);
    named_record_construct(&p->record);
}

/* thiscall, no arguments; eax = the block */
void classes_glue_ten_value_parameters_construct(void)
{
    uint32_t self = g_ecx;
    ten_value_parameters_construct(GUEST(TenValueParameters, self), self);
    g_eax = self;
    guest_return(0);
}

int classes_writes_ten_value_parameters_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(TenValueParameters));
}

/* 0x000F58D0: the block of kind 2, whose values include an angle of 50 degrees. */
static void angle_parameters_construct(AngleParameters *p, uint32_t self_va)
{
    parameter_head_set(&p->head, VTABLE_234F50, PARAMETER_KIND_ANGLE,
                       self_va + (uint32_t)offsetof(AngleParameters, record));
    p->zero_0x1C[0] = 0.0f;
    p->zero_0x1C[1] = 0.0f;
    p->one_0x24 = *GUEST(const float, GAME_FLOAT_1_VA);
    p->angle = *GUEST(const float, DEFAULT_50_DEGREES_VA);
    p->half_0x2C = *GUEST(const float, GAME_FLOAT_HALF_VA);
    p->thousand_0x30 = *GUEST(const float, DEFAULT_THOUSAND_VA);
    p->zero_0x34 = 0.0f;
    p->thirty_0x38 = *GUEST(const float, DEFAULT_THIRTY_VA);
    p->one_0x3C = *GUEST(const float, GAME_FLOAT_1_VA);
    p->zero_0x40 = 0.0f;
    p->zero_0x44 = 0;
    named_record_construct(&p->record);
}

/* thiscall, no arguments; eax = the block */
void classes_glue_angle_parameters_construct(void)
{
    uint32_t self = g_ecx;
    angle_parameters_construct(GUEST(AngleParameters, self), self);
    g_eax = self;
    guest_return(0);
}

int classes_writes_angle_parameters_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(AngleParameters));
}

/* 0x000DEC80: constructor of an object opened under a name: it keeps the name (bounded to
 * 0x104 bytes) and two words from the caller, holds an inner object of the class at
 * 0x00233980 with no handle yet (-1), and starts an empty circular list whose links point
 * at the list itself. What the two words are is not known yet. */
#define VTABLE_23402C      0x0023402Cu
#define STR_COPY_BOUNDED_VA 0x000D52A0u    /* ecx = destination, edx = source, (size) */
#define NAMED_OBJECT_NAME_MAX 0x104u

typedef struct {
    uint32_t  vtable;            /* +0x000 */
    uint32_t  zero_0x04;
    char      name[NAMED_OBJECT_NAME_MAX];  /* +0x008 */
    uint32_t  word_0x10C;
    uint32_t  word_0x110;
    Obj233980 inner;             /* +0x114 */
    int32_t   inner_handle;      /* +0x120  -1: none */
    uint32_t  zero_0x124;
    int32_t   handle_0x128;      /* -1: none */
    uint32_t  list_next;         /* +0x12C  the list's own address when empty */
    uint32_t  list_prev;         /* +0x130 */
    uint32_t  list_count;        /* +0x134 */
} NamedListObject;
_Static_assert(offsetof(NamedListObject, word_0x10C) == 0x10C, "NamedListObject layout");
_Static_assert(offsetof(NamedListObject, inner) == 0x114, "NamedListObject layout");
_Static_assert(offsetof(NamedListObject, inner_handle) == 0x120, "NamedListObject layout");
_Static_assert(offsetof(NamedListObject, list_next) == 0x12C, "NamedListObject layout");
_Static_assert(sizeof(NamedListObject) == 0x138, "NamedListObject layout");

static void named_list_object_construct(uint32_t self_va, uint32_t name_va, uint32_t word_10c,
                                        uint32_t word_110)
{
    NamedListObject *o = GUEST(NamedListObject, self_va);
    const uint32_t name_max = NAMED_OBJECT_NAME_MAX;
    const uint32_t list_va = self_va + (uint32_t)offsetof(NamedListObject, list_next);

    o->vtable = VTABLE_23402C;
    o->zero_0x04 = 0;
    guest_call(STR_COPY_BOUNDED_VA, self_va + (uint32_t)offsetof(NamedListObject, name), name_va,
               1, &name_max);
    o->word_0x110 = word_110;
    o->word_0x10C = word_10c;
    construct_233980(self_va + (uint32_t)offsetof(NamedListObject, inner));
    o->inner_handle = -1;
    o->handle_0x128 = -1;
    o->zero_0x124 = 0;
    o->list_next = list_va;
    o->list_prev = list_va;
    o->list_count = 0;
}

/* thiscall, (name, word, word); eax = the object */
void classes_glue_named_list_object_construct(void)
{
    uint32_t self = g_ecx;
    named_list_object_construct(self, guest_arg(0), guest_arg(1), guest_arg(2));
    g_eax = self;
    guest_return(12);
}

int classes_writes_named_list_object_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(NamedListObject));
}

/* 0x000329F0: run the method of the state a timed object is in: one virtual method for each of
 * the seven states, +0x48 .. +0x60. Any other state (the number is unsigned) does nothing. */
#define TIMED_STATES 7u
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t state_method[TIMED_STATES]; } TimedStateVtable;   /* +0x48: () */
_Static_assert(offsetof(TimedStateVtable, state_method) == 0x48, "TimedStateVtable layout");

static void timed_state_update(const TimedStateObject *o, uint32_t self)
{
    if (o->state < TIMED_STATES)
        guest_thiscall(GUEST(const TimedStateVtable, o->vtable)->state_method[o->state], self, 0, NULL);
}

/* thiscall, a tail jump, no arguments, plain ret; no result */
void classes_glue_timed_state_update(void)
{
    timed_state_update(GUEST(const TimedStateObject, g_ecx), g_ecx);
    guest_return(0);
}

/* The state methods move bodies and characters: checked with DAH_READABLE=trace, never by
 * running them twice. */
int classes_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x00035380: the moving object's look at itself before a step (slot +0x14 of the vtable
 * 0x00228980, a timed-state class): has it left the place it started from while close to the
 * place it is going to, and does it move otherwise than intended? Distances are in the ground
 * plane, x87: d = sqrt(dy dy + dx dx), the sum stored as a float for the game's square root;
 * each is held against 0.01. When it does, and its owner is still in the mode it wants, the
 * heading becomes the angle of the velocity. */
#define STEER_CLOSE_VA       0x00246B50u   /* 0.01f */
#define SQRT_VA              0x000D4160u   /* (float) -> st0 */
#define ABS_VA               0x000D41A0u   /* (float) -> st0 */
#define ANGLE_VA             0x000D4680u   /* (x, y) -> st0 */
#define OWNER_MODE_VA        0x0001A840u   /* thiscall () -> the mode */
#define KIND_MOVING_BODY     0x6F07E025u
enum { STEER_OFF_COURSE = 0x08, STEER_ARRIVING = 0x10 };       /* SteeringObject.flags */

typedef struct { float x, y; } GroundPoint;
typedef struct {
    uint8_t     unknown_0x00[0x14];
    uint32_t    flags;           /* +0x14 */
    uint8_t     unknown_0x18[0x10];
    float       heading;         /* +0x28 */
    uint8_t     unknown_0x2C[0x44];
    uint32_t    owner;           /* +0x70  SteeredOwner * */
    uint32_t    unknown_0x74;
    uint32_t    wanted_mode;     /* +0x78 */
    uint32_t    unknown_0x7C;
    GroundPoint start;           /* +0x80 */
    uint32_t    unknown_0x88;
    GroundPoint wanted_velocity; /* +0x8C */
    uint32_t    unknown_0x94;
    GroundPoint goal;            /* +0x98 */
} SteeringObject;
typedef struct {
    uint8_t  unknown_0x000[0xC0];
    uint32_t body_owner;         /* +0x0C0  an interface; its vtable +0x08: () -> body */
    uint8_t  unknown_0x0C4[0x16C];
    uint32_t mode_holder;        /* +0x230  starts here */
} SteeredOwner;
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t body; } SteeredBodyOwnerVtable;
typedef struct {
    uint32_t is_kind;            /* +0x00  (id) -> bool */
    uint8_t  unknown_0x04[0x48];
    uint32_t position;           /* +0x4C  (out vec3) */
    uint8_t  unknown_0x50[0x3C];
    uint32_t velocity;           /* +0x8C  (out vec3) */
} SteeredBodyVtable;
_Static_assert(offsetof(SteeringObject, heading) == 0x28, "SteeringObject layout");
_Static_assert(offsetof(SteeringObject, wanted_mode) == 0x78, "SteeringObject layout");
_Static_assert(offsetof(SteeringObject, wanted_velocity) == 0x8C, "SteeringObject layout");
_Static_assert(offsetof(SteeringObject, goal) == 0x98, "SteeringObject layout");
_Static_assert(offsetof(SteeredOwner, mode_holder) == 0x230, "SteeredOwner layout");
_Static_assert(offsetof(SteeredBodyVtable, position) == 0x4C, "SteeredBodyVtable layout");
_Static_assert(offsetof(SteeredBodyVtable, velocity) == 0x8C, "SteeredBodyVtable layout");

static double steer_float_call(uint32_t va, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    guest_call(va, 0, 0, 1, &bits);
    return guest_pop_st0();
}

static double ground_distance(const GroundPoint *a, const GroundPoint *b)
{
    const double dx = x87_sub(a->x, b->x), dy = x87_sub(a->y, b->y);
    return steer_float_call(SQRT_VA, (float)x87_add(x87_mul(dy, dy), x87_mul(dx, dx)));
}

/* the owner's body, if it is one that moves by itself */
static uint32_t steered_body(const SteeredOwner *owner, uint32_t owner_va)
{
    const uint32_t interface_va = owner_va + (uint32_t)offsetof(SteeredOwner, body_owner), kind = KIND_MOVING_BODY;
    const uint32_t body = guest_thiscall(GUEST(const SteeredBodyOwnerVtable, owner->body_owner)->body, interface_va, 0, NULL);
    if (body && (uint8_t)guest_thiscall(GUEST(const SteeredBodyVtable, GUEST_U32(body))->is_kind, body, 1, &kind))
        return body;
    return 0;
}

static void steering_take_stock(SteeringObject *s, uint32_t position_va, uint32_t velocity_va)
{
    const float close = *GUEST(const float, STEER_CLOSE_VA);
    const GroundPoint *position = GUEST(const GroundPoint, position_va), *velocity = GUEST(const GroundPoint, velocity_va);
    const uint32_t owner_va = s->owner;
    s->flags &= ~(uint32_t)(STEER_OFF_COURSE | STEER_ARRIVING);

    /* without such a body the original goes on with address 0, and so does this */
    const uint32_t body = steered_body(GUEST(const SteeredOwner, owner_va), owner_va);
    guest_thiscall(GUEST(const SteeredBodyVtable, GUEST_U32(body))->velocity, body, 1, &velocity_va);
    guest_thiscall(GUEST(const SteeredBodyVtable, GUEST_U32(body))->position, body, 1, &position_va);

    if (ground_distance(position, &s->start) > close
        && steer_float_call(ABS_VA, (float)ground_distance(&s->goal, position)) < close)
        s->flags |= STEER_ARRIVING;
    if (!(steer_float_call(ABS_VA, (float)ground_distance(&s->wanted_velocity, velocity)) > close))
        return;
    s->flags |= STEER_OFF_COURSE;
    const uint32_t mode_holder = s->owner + (uint32_t)offsetof(SteeredOwner, mode_holder);
    if (guest_thiscall(OWNER_MODE_VA, mode_holder, 0, NULL) == s->wanted_mode) {
        uint32_t direction[2];
        memcpy(direction, velocity, sizeof direction);
        guest_call(ANGLE_VA, 0, 0, 2, direction);
        s->heading = (float)guest_pop_st0();
    }
}

/* thiscall, plain ret; no result. The frame holds the velocity (its last 12 bytes), the
 * position (the 12 before) and one more float, below which are two saved registers. */
void classes_glue_steering_take_stock(void)
{
    const uint32_t entry = g_esp, velocity = entry - 12u, position = entry - 24u;
    g_esp = entry - 0x24u;
    steering_take_stock(GUEST(SteeringObject, g_ecx), position, velocity);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E0090, 0x000E00B0: two of the makers in the table of 0x000E3430, a routine for each type of
 * resource: a new empty state of a drawn object (type 0x716B9B7F, vtable 0x002347E8) and a new
 * empty resource of parts (0x9805A0A6, vtable 0x00234854: what 0x000E6D90 unloads), or 0 with no
 * memory. */
#define DRAWN_STATE_CONSTRUCT_VA 0x000E6890u         /* both: thiscall (); not readable yet */
#define PARTED_MESH_CONSTRUCT_VA 0x000E6C40u
enum { DRAWN_STATE_BYTES = 0x48, PARTED_MESH_BYTES = 0x5C };

static uint32_t class_make(uint32_t passing, uint32_t bytes, uint32_t construct_va)
{
    const uint32_t object = object_allocate(passing, bytes);
    return object ? guest_thiscall(construct_va, object, 0, NULL) : 0;
}

/* both: no arguments; plain ret; the result is the object. The constructors store in the object and
 * nowhere else. */
void classes_glue_drawn_state_make(void)
{
    g_eax = class_make(g_ecx, DRAWN_STATE_BYTES, DRAWN_STATE_CONSTRUCT_VA);
    guest_return(0);
}

int classes_writes_drawn_state_make(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, DRAWN_STATE_BYTES);
}

void classes_glue_parted_mesh_make(void)
{
    g_eax = class_make(g_ecx, PARTED_MESH_BYTES, PARTED_MESH_CONSTRUCT_VA);
    guest_return(0);
}

int classes_writes_parted_mesh_make(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, PARTED_MESH_BYTES);
}

/* 0x000F86E0: destroy an object of the class with the vtable at 0x002350A4, which adds nothing of its
 * own to destroy: its base class's destructor does it all. */
#define VTABLE_2350A4           0x002350A4u
#define CLASS_235104_DESTROY_VA 0x000FBF40u  /* thiscall (); not readable yet */

static void class_2350a4_destroy(uint32_t object_va)
{
    GUEST_U32(object_va) = VTABLE_2350A4;
    guest_thiscall(CLASS_235104_DESTROY_VA, object_va, 0, NULL);
}

/* thiscall; plain ret; no result. The base leaves two containers of any size: classes_writes_decline. */
void classes_glue_class_2350a4_destroy(void)
{
    class_2350a4_destroy(g_ecx);
    guest_return(0);
}
