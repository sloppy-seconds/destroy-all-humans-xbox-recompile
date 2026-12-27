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

/* 0x000329C0: when the timed object's active bit is set, store a float at
 * +0x30 unless it is the image's -1 sentinel. The result also carries the
 * comparison status for the glue's register residue. */
typedef struct {
    uint8_t unknown_0x00[0x14];
    uint32_t flags;             /* +0x14 */
    uint8_t unknown_0x18[0x18];
    float value_0x30;           /* +0x30 */
    uint8_t unknown_0x34[0xCC];
} TimedStateFloatObject;
_Static_assert(offsetof(TimedStateFloatObject, flags) == 0x14, "TimedStateFloatObject flags");
_Static_assert(offsetof(TimedStateFloatObject, value_0x30) == 0x30, "TimedStateFloatObject value");
_Static_assert(sizeof(TimedStateFloatObject) == 0x100, "TimedStateFloatObject size");

typedef struct {
    uint32_t bits;
    uint16_t status;
    bool compared;
    bool stored;
} TimedStateFloatStoreResult;

static TimedStateFloatStoreResult timed_state_float_store(TimedStateFloatObject *o, float value)
{
    TimedStateFloatStoreResult result = { 0 };
    memcpy(&result.bits, &value, sizeof result.bits);
    result.compared = (o->flags & TIMED_STATE_ACTIVE) != 0;
    if (!result.compared)
        return result;

    const uint16_t cc = x87_compare((double)value,
                                    *GUEST(const float, GAME_FLOAT_MINUS_1_VA));
    result.status = x87_status_word();
    if ((cc & (X87_C0 | X87_C2 | X87_C3)) == X87_C3)
        return result;          /* the sentinel itself is left alone; NaN is stored */

    memcpy(&o->value_0x30, &result.bits, sizeof result.bits);
    result.stored = true;
    return result;
}

void classes_glue_timed_state_float_store(void)
{
    const uint32_t bits = guest_arg(0);
    float value;
    memcpy(&value, &bits, sizeof value);
    const TimedStateFloatStoreResult result =
        timed_state_float_store(GUEST(TimedStateFloatObject, g_ecx), value);
    if (result.stored)
        g_eax = result.bits;
    else if (result.compared)
        g_eax = (g_eax & 0xFFFF0000u) | result.status;
    guest_return(4);
}

int classes_writes_timed_state_float_store(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(TimedStateFloatObject));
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

/* 0x000E7930, 0x000F5AA0 (slots of the vtables whose words are at 0x002340AC and 0x00234BAC): a new object of
 * the class with the vtable at 0x00234F9C, which the constructor (0x000E7CF0) gives eight entries of 24 bytes:
 * from a kind of maker, with what the maker's object says at +0xC0. The two differ in the first argument, a
 * global each. */
#define CLASS_234F9C_CONSTRUCT_VA 0x000E7CF0u    /* thiscall (word, byte) -> the object; not readable yet */
#define SHARED_WORD_283738_VA 0x00283738u
#define SHARED_WORD_285910_VA 0x00285910u
enum { CLASS_234F9C_BYTES = 0xA0, CLASS_234F9C_ENTRIES_BYTES = 8 * 24 };
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t made_from; } Class234F9CMaker;                   /* +0x20 */
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t word_0xC0; } Class234F9CSource;                  /* +0xC0 */
_Static_assert(offsetof(Class234F9CMaker, made_from) == 0x20, "Class234F9CMaker layout");
_Static_assert(offsetof(Class234F9CSource, word_0xC0) == 0xC0, "Class234F9CSource layout");

static uint32_t class_234f9c_create(uint32_t maker_va, uint32_t shared_word_va)
{
    const uint32_t object = object_allocate(maker_va, CLASS_234F9C_BYTES);
    if (!object)
        return 0;
    const uint32_t source = GUEST(const Class234F9CMaker, maker_va)->made_from;
    const uint32_t arguments[2] = { GUEST_U32(shared_word_va), GUEST(const Class234F9CSource, source)->word_0xC0 };
    return guest_thiscall(CLASS_234F9C_CONSTRUCT_VA, object, 2, arguments);
}

/* both: thiscall, no arguments, plain ret, one saved register; the object or null */
void classes_glue_class_234f9c_create_a(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = class_234f9c_create(g_ecx, SHARED_WORD_283738_VA);
    g_esp = entry;
    guest_return(0);
}

void classes_glue_class_234f9c_create_b(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = class_234f9c_create(g_ecx, SHARED_WORD_285910_VA);
    g_esp = entry;
    guest_return(0);
}

int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);  /* memory.c */

/* the object and its entries, two allocations in a row */
int classes_writes_class_234f9c_create(GuestRange *out, int max)
{
    const uint32_t bytes[2] = { CLASS_234F9C_BYTES, CLASS_234F9C_ENTRIES_BYTES };
    uint32_t made[2];
    return memory_alloc_run_writes(out, max, 0, bytes, 2, made);
}

/* 0x0010D710: the destructor of the class with the vtable at 0x00235D8C, and 0x0010D850, its deleting
 * destructor: there is nothing to give back but the object. */
#define VTABLE_235D8C 0x00235D8Cu
typedef struct { uint32_t vtable; } Class235D8C;

static void class_235d8c_destroy(Class235D8C *o) { o->vtable = VTABLE_235D8C; }

static uint32_t class_235d8c_delete(uint32_t self, uint32_t flags)
{
    class_235d8c_destroy(GUEST(Class235D8C, self));
    return memory_finish_delete(self, flags);
}

/* thiscall, no arguments; plain ret; the result register is not touched and no caller reads it */
void classes_glue_class_235d8c_destroy(void)
{
    class_235d8c_destroy(GUEST(Class235D8C, g_ecx));
    guest_return(0);
}

int classes_writes_class_235d8c_destroy(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Class235D8C));
}

/* thiscall (delete flags); ret 4; one saved register; the object */
void classes_glue_class_235d8c_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = class_235d8c_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

int classes_writes_class_235d8c_delete(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(Class235D8C));
    return memory_finish_delete_writes(out, max, n, g_ecx, guest_arg(0));
}

/* 0x000E5830, 0x000F3410, 0x00103ED0: the deleting destructors of a scene with two cell grids (vtable 0x00234770),
 * of the states a model with levels keeps for one drawn object (0x00234E6C), and of a part of the front end
 * with a list of lines (0x002355C4, see text_flow in containers.c): destroy it, then free it if asked. */
#define GRID_SCENE_DESTROY_VA  0x000E5600u   /* all three: thiscall (); not readable yet */
#define LEVEL_STATE_DESTROY_VA 0x000F31A0u
#define FLOWING_TEXT_DESTROY_VA 0x00103E60u

static uint32_t destroy_then_delete(uint32_t self, uint32_t destroy_va, uint32_t flags)
{
    guest_thiscall(destroy_va, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* all three: thiscall (delete flags), ret 4, one saved register; the object. The destructors free blocks and
 * delete members of other classes: classes_writes_decline. */
void classes_glue_grid_scene_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = destroy_then_delete(self, GRID_SCENE_DESTROY_VA, flags);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_level_state_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = destroy_then_delete(self, LEVEL_STATE_DESTROY_VA, flags);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_flowing_text_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = destroy_then_delete(self, FLOWING_TEXT_DESTROY_VA, flags);
    g_esp = entry;
    guest_return(4);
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

/* ---- more states of a character, built on the 0x00226E60 base (construct_226e60), and what they keep ---- */
#define STATE_BASE_CONSTRUCT_VA   0x0001AFD0u    /* all four: thiscall (owner[, value]) -> this */
#define STATE_226EAC_CONSTRUCT_VA 0x0001B6F0u
#define STATE_227308_CONSTRUCT_VA 0x0001D8F0u
#define STATE_227648_CONSTRUCT_VA 0x00020970u
#define VTABLE_226FAC 0x00226FACu
#define VTABLE_2270B8 0x002270B8u
#define VTABLE_227118 0x00227118u
#define STATE_227118_VALUE_BITS   0x40A00000u    /* 5.0f */
typedef struct { State226EAC base; uint32_t unknown_0x54; } State226FAC;                 /* +0x54 */
typedef struct { State227308 base; uint32_t unknown_0x50; } State2270B8;                 /* +0x50 */
typedef struct { State227648 base; uint8_t unknown_0x6C[8]; uint32_t unknown_0x74; } State227118;   /* +0x74 */
_Static_assert(offsetof(State226FAC, unknown_0x54) == 0x54, "State226FAC layout");
_Static_assert(offsetof(State2270B8, unknown_0x50) == 0x50, "State2270B8 layout");
_Static_assert(offsetof(State227118, unknown_0x74) == 0x74, "State227118 layout");

/* 0x0001C2E0, 0x0001CB30, 0x0001CD70: three states that add one word, zero, to the 0x00226EAC,
 * 0x00227308 and 0x00227648 states. */
static uint32_t construct_226fac(uint32_t self, uint32_t owner)
{
    State226FAC *state = GUEST(State226FAC, self);
    guest_thiscall(STATE_226EAC_CONSTRUCT_VA, self, 1, &owner);
    state->base.base.vtable = VTABLE_226FAC;
    state->unknown_0x54 = 0;
    return self;
}

static uint32_t construct_2270b8(uint32_t self, uint32_t owner)
{
    State2270B8 *state = GUEST(State2270B8, self);
    guest_thiscall(STATE_227308_CONSTRUCT_VA, self, 1, &owner);
    state->base.base.vtable = VTABLE_2270B8;
    state->unknown_0x50 = 0;
    return self;
}

static uint32_t construct_227118(uint32_t self, uint32_t owner)
{
    const uint32_t arguments[2] = { owner, STATE_227118_VALUE_BITS };
    State227118 *state = GUEST(State227118, self);
    guest_thiscall(STATE_227648_CONSTRUCT_VA, self, 2, arguments);
    state->base.base.vtable = VTABLE_227118;
    state->unknown_0x74 = 0;
    return self;
}

/* all three: thiscall (owner), ret 4; the object is the result */
void classes_glue_construct_226fac(void) { g_eax = construct_226fac(g_ecx, guest_arg(0)); guest_return(4); }
void classes_glue_construct_2270b8(void) { g_eax = construct_2270b8(g_ecx, guest_arg(0)); guest_return(4); }
void classes_glue_construct_227118(void) { g_eax = construct_227118(g_ecx, guest_arg(0)); guest_return(4); }

int classes_writes_construct_226fac(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(State226FAC)); }
int classes_writes_construct_2270b8(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(State2270B8)); }
int classes_writes_construct_227118(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(State227118)); }

/* Where a character is: the interface at +0x18 of it. */
typedef struct { uint32_t position, orientation; } PlaceVtable;                           /* () -> vec3 *, () -> quaternion * */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t place; } PlacedCharacter;           /* +0x18 */
_Static_assert(offsetof(PlacedCharacter, place) == 0x18, "PlacedCharacter layout");
typedef struct { uint32_t x, y, z; } PlaceBits;                                           /* floats, copied as bits */

static uint32_t character_place_ask(uint32_t character, bool orientation)
{
    const uint32_t place = character + (uint32_t)offsetof(PlacedCharacter, place);
    const PlaceVtable *vtable = GUEST(const PlaceVtable, GUEST_U32(place));
    return guest_thiscall(orientation ? vtable->orientation : vtable->position, place, 0, NULL);
}

/* 0x0001BEF0: a state in numbered parts (0x0001BFE0, 0x0001C030) that wanders around the place its
 * character is at now: the parts (a 0x00226F44 object with a vtable of its own), no time, and that
 * place as both the centre and the goal. It is asked for twice (kept). */
#define PARTS_CONSTRUCT_VA   0x0003A320u
#define VTABLE_226F4C        0x00226F4Cu
#define VTABLE_226F88        0x00226F88u
typedef struct {
    Class226E60 base;
    Class226F44 parts;           /* +0x48 */
    uint32_t    unknown_0x5C;
    uint32_t    time_left;       /* +0x60  a float; 0 */
    PlaceBits   centre;          /* +0x64 */
    PlaceBits   goal;            /* +0x70 */
} WanderState;
_Static_assert(offsetof(WanderState, parts) == 0x48, "WanderState layout");
_Static_assert(offsetof(WanderState, unknown_0x5C) == 0x5C, "WanderState layout");
_Static_assert(offsetof(WanderState, goal) == 0x70, "WanderState layout");

static uint32_t wander_state_construct(uint32_t self, uint32_t owner)
{
    WanderState *state = GUEST(WanderState, self);
    guest_thiscall(STATE_BASE_CONSTRUCT_VA, self, 1, &owner);
    guest_thiscall(PARTS_CONSTRUCT_VA, self + (uint32_t)offsetof(WanderState, parts), 0, NULL);
    state->parts.vtable = VTABLE_226F88;
    state->base.vtable = VTABLE_226F4C;
    state->unknown_0x5C = 0;
    state->time_left = 0;
    state->centre = *GUEST(const PlaceBits, character_place_ask(owner, false));
    state->goal = *GUEST(const PlaceBits, character_place_ask(owner, false));
    return self;
}

/* thiscall (owner), ret 4, three saved registers; the object is the result. What the character's
 * place interface does to answer is not bounded: classes_writes_decline. */
void classes_glue_wander_state_construct(void)
{
    const uint32_t entry = g_esp, owner = guest_arg(0);
    g_esp = entry - 12u;
    g_eax = wander_state_construct(g_ecx, owner);
    g_esp = entry;
    guest_return(4);
}

/* Which way an orientation faces, as an angle in the ground plane: that of (0, -1, 0) turned by it. */
#define VEC3_TURN_BY_VA     0x000D5D30u          /* registers: out, v; (quaternion) */
#define GROUND_ANGLE_VA     0x000D4680u          /* (x, y) -> st0 */
#define ORIENTATION_PITCH_VA 0x00032770u         /* registers: quaternion -> st0 */
#define FLOAT_MINUS_1_BITS  0xBF800000u
typedef struct { PlaceBits forward, turned; } FacingFrame;

static float orientation_heading(uint32_t orientation, uint32_t frame_va)
{
    FacingFrame *frame = GUEST(FacingFrame, frame_va);
    frame->forward = (PlaceBits){ 0, FLOAT_MINUS_1_BITS, 0 };
    guest_call(VEC3_TURN_BY_VA, frame_va + (uint32_t)offsetof(FacingFrame, turned), frame_va, 1, &orientation);
    const uint32_t ground[2] = { frame->turned.x, frame->turned.y };
    guest_call(GROUND_ANGLE_VA, 0, 0, 2, ground);
    return (float)guest_pop_st0();
}

/* 0x00020F90: a state that keeps where its character is, and which way it faces, when it is made. */
#define VTABLE_227698 0x00227698u
typedef struct {
    Class226E60 base;
    uint32_t    unknown_0x48[2]; /* +0x48  0, 0 */
    uint32_t    unknown_0x50;    /* +0x50  1 */
    uint8_t     flags_0x54[2];   /* +0x54  1, 0 */
    uint8_t     unknown_0x56[2];
    PlaceBits   position;        /* +0x58 */
    float       heading;         /* +0x64 */
} StationState;
_Static_assert(offsetof(StationState, flags_0x54) == 0x54, "StationState layout");
_Static_assert(offsetof(StationState, position) == 0x58, "StationState layout");
_Static_assert(offsetof(StationState, heading) == 0x64, "StationState layout");

static uint32_t station_state_construct(uint32_t self, uint32_t owner, uint32_t frame_va)
{
    StationState *state = GUEST(StationState, self);
    guest_thiscall(STATE_BASE_CONSTRUCT_VA, self, 1, &owner);
    state->unknown_0x50 = 1;
    state->flags_0x54[0] = 1;
    state->base.vtable = VTABLE_227698;
    state->unknown_0x48[0] = 0;
    state->unknown_0x48[1] = 0;
    state->flags_0x54[1] = 0;
    state->position = *GUEST(const PlaceBits, character_place_ask(owner, false));
    state->heading = orientation_heading(character_place_ask(owner, true), frame_va);
    return self;
}

/* thiscall (owner), ret 4; the two vectors are the frame, two saved registers below them; the
 * object is the result. Declined as wander_state_construct. */
void classes_glue_station_state_construct(void)
{
    const uint32_t entry = g_esp, owner = guest_arg(0);
    g_esp = entry - 0x20u;
    g_eax = station_state_construct(g_ecx, owner, entry - (uint32_t)sizeof(FacingFrame));
    g_esp = entry;
    guest_return(4);
}

/* 0x0001D010, 0x000280B0: two states on top of the one that keeps its character's place: the first with a
 * word of its own, the second with a word and a byte, all zero. */
#define VTABLE_227170                 0x00227170u
#define VTABLE_227DE8                 0x00227DE8u
#define STATION_STATE_CONSTRUCT_VA    0x00020F90u   /* thiscall (owner) */
typedef struct {
    StationState station;
    uint32_t     unknown_0x68;
    uint8_t      unknown_0x6C;   /* the second class only */
} StationStateMore;
_Static_assert(offsetof(StationStateMore, unknown_0x68) == 0x68, "StationStateMore layout");
_Static_assert(offsetof(StationStateMore, unknown_0x6C) == 0x6C, "StationStateMore layout");

static uint32_t state_227170_construct(uint32_t self, uint32_t owner)
{
    StationStateMore *state = GUEST(StationStateMore, self);
    guest_thiscall(STATION_STATE_CONSTRUCT_VA, self, 1, &owner);
    state->station.base.vtable = VTABLE_227170;
    state->unknown_0x68 = 0;
    return self;
}

static uint32_t state_227de8_construct(uint32_t self, uint32_t owner)
{
    StationStateMore *state = GUEST(StationStateMore, self);
    guest_thiscall(STATION_STATE_CONSTRUCT_VA, self, 1, &owner);
    state->unknown_0x68 = 0;
    state->unknown_0x6C = 0;
    state->station.base.vtable = VTABLE_227DE8;
    return self;
}

/* Both: thiscall (owner), ret 4, one saved register; the object is the result. Declined as their base. */
void classes_glue_state_227170_construct(void)
{
    const uint32_t entry = g_esp, argument = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = state_227170_construct(g_ecx, argument);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_state_227de8_construct(void)
{
    const uint32_t entry = g_esp, argument = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = state_227de8_construct(g_ecx, argument);
    g_esp = entry;
    guest_return(4);
}

/* 0x000327F0: what moves a character: idle, and facing (heading and pitch) as the character does now.
 * Its destructor and those of the classes on top of it end at 0x000328F0. */
#define VTABLE_228770    0x00228770u
#define FLOAT_1_BITS     0x3F800000u
typedef struct {
    uint32_t vtable;
    uint32_t owner;              /* +0x04 */
    uint32_t unknown_0x08[3];
    uint32_t flags;              /* +0x14  1 */
    uint32_t unknown_0x18[4];
    float    heading;            /* +0x28 */
    uint32_t unknown_0x2C[6];
    float    wanted_heading;     /* +0x44 */
    uint32_t unknown_0x48;       /* 1.0 */
    uint32_t unknown_0x4C;       /* 1.0 */
    float    pitch;              /* +0x50 */
    uint32_t unknown_0x54;       /* 1.0 */
    uint32_t unknown_0x58;       /* 1.0 */
    uint32_t unknown_0x5C[5];
} CharacterMotion;
_Static_assert(offsetof(CharacterMotion, flags) == 0x14, "CharacterMotion layout");
_Static_assert(offsetof(CharacterMotion, heading) == 0x28, "CharacterMotion layout");
_Static_assert(offsetof(CharacterMotion, wanted_heading) == 0x44, "CharacterMotion layout");
_Static_assert(offsetof(CharacterMotion, pitch) == 0x50, "CharacterMotion layout");
_Static_assert(sizeof(CharacterMotion) == 0x70, "CharacterMotion layout");

static uint32_t character_motion_construct(uint32_t self, uint32_t owner, uint32_t frame_va)
{
    CharacterMotion *motion = GUEST(CharacterMotion, self);
    motion->vtable = VTABLE_228770;
    motion->owner = owner;
    memset(motion->unknown_0x08, 0, sizeof motion->unknown_0x08);
    motion->flags = 1;
    memset(motion->unknown_0x18, 0, sizeof motion->unknown_0x18);
    motion->heading = orientation_heading(character_place_ask(owner, true), frame_va);
    memset(motion->unknown_0x2C, 0, sizeof motion->unknown_0x2C);
    motion->wanted_heading = motion->heading;
    motion->unknown_0x48 = FLOAT_1_BITS;
    motion->unknown_0x4C = FLOAT_1_BITS;
    motion->pitch = 0.0f;
    motion->unknown_0x54 = 0;
    motion->unknown_0x58 = FLOAT_1_BITS;
    memset(motion->unknown_0x5C, 0, sizeof motion->unknown_0x5C);
    guest_thiscall(ORIENTATION_PITCH_VA, character_place_ask(owner, true), 0, NULL);
    motion->pitch = (float)guest_pop_st0();
    motion->unknown_0x54 = FLOAT_1_BITS;
    return self;
}

/* thiscall (owner), ret 4; the two vectors are the frame, four saved registers below them; the
 * object is the result. Declined as wander_state_construct. */
void classes_glue_character_motion_construct(void)
{
    const uint32_t entry = g_esp, owner = guest_arg(0);
    g_esp = entry - 0x28u;
    g_eax = character_motion_construct(g_ecx, owner, entry - (uint32_t)sizeof(FacingFrame));
    g_esp = entry;
    guest_return(4);
}

/* 0x00033250, 0x00034F60: two kinds of character motion on top of the one above, which know their
 * character once more. The first remembers two places and an orientation, the second a direction. */
#define VTABLE_228980           0x00228980u
#define VTABLE_228888                 0x00228888u
#define CHARACTER_MOTION_CONSTRUCT_VA 0x000327F0u   /* thiscall (owner) */
#define VEC3_ZERO_VA                  0x00278BECu   /* the game's zero vector */
typedef struct {
    CharacterMotion base;
    uint32_t        character;   /* +0x70 */
    PlaceBits       place;       /* +0x74 */
    uint32_t        turn[4];     /* +0x80  0, 0, 0, 1 */
    PlaceBits       up;          /* +0x90  0, 0, 1 */
    PlaceBits       vectors[2];  /* +0x9C */
    uint32_t        unknown_0xB4[2];
} PlacedMotion;
_Static_assert(offsetof(PlacedMotion, place) == 0x74, "PlacedMotion layout");
_Static_assert(offsetof(PlacedMotion, up) == 0x90, "PlacedMotion layout");
_Static_assert(offsetof(PlacedMotion, unknown_0xB4) == 0xB4, "PlacedMotion layout");
typedef struct {
    CharacterMotion base;
    uint32_t        character;   /* +0x70 */
    uint32_t        unknown_0x74[2];
    uint8_t         flag_0x7C;   /* 1 */
    uint8_t         unknown_0x7D[0x33];
    uint32_t        unknown_0xB0;
    PlaceBits       direction;   /* +0xB4  0, 1, 1 */
} DirectedMotion;
_Static_assert(offsetof(DirectedMotion, flag_0x7C) == 0x7C, "DirectedMotion layout");
_Static_assert(offsetof(DirectedMotion, direction) == 0xB4, "DirectedMotion layout");

static uint32_t placed_motion_construct(uint32_t self, uint32_t owner)
{
    PlacedMotion *motion = GUEST(PlacedMotion, self);
    const PlaceBits *zero = GUEST(const PlaceBits, VEC3_ZERO_VA);
    guest_thiscall(CHARACTER_MOTION_CONSTRUCT_VA, self, 1, &owner);
    motion->character = owner;
    motion->base.vtable = VTABLE_228888;
    motion->place = *zero;
    memset(motion->turn, 0, sizeof motion->turn);
    motion->turn[3] = FLOAT_1_BITS;
    motion->up = (PlaceBits){ 0, 0, FLOAT_1_BITS };
    motion->vectors[0] = *zero;
    motion->vectors[1] = *zero;
    memset(motion->unknown_0xB4, 0, sizeof motion->unknown_0xB4);
    return self;
}

static uint32_t directed_motion_construct(uint32_t self, uint32_t owner)
{
    DirectedMotion *motion = GUEST(DirectedMotion, self);
    guest_thiscall(CHARACTER_MOTION_CONSTRUCT_VA, self, 1, &owner);
    motion->character = owner;
    memset(motion->unknown_0x74, 0, sizeof motion->unknown_0x74);
    motion->unknown_0xB0 = 0;
    motion->base.vtable = VTABLE_228980;
    motion->flag_0x7C = 1;
    motion->direction = (PlaceBits){ 0, FLOAT_1_BITS, FLOAT_1_BITS };
    motion->base.pitch = 0.0f;
    motion->base.unknown_0x54 = FLOAT_1_BITS;
    return self;
}

/* Both: thiscall (owner), ret 4, two saved registers; the object is the result. Declined as their base. */
void classes_glue_placed_motion_construct(void)
{
    const uint32_t entry = g_esp, argument = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = placed_motion_construct(g_ecx, argument);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_directed_motion_construct(void)
{
    const uint32_t entry = g_esp, argument = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = directed_motion_construct(g_ecx, argument);
    g_esp = entry;
    guest_return(4);
}

/* 0x000217A0: a state that holds a resource (type 0x1D9D48EC, name 0x8750D303: neither is known by
 * name), found through the resource manager; a listener of its own class sits at +0x48. */
#define STATE_RESOURCE_MANAGER_VA     0x000DAAF0u      /* () -> the resource manager */
#define VTABLE_22773C           0x0022773Cu
#define VTABLE_227738           0x00227738u
#define STATE_RESOURCE_TYPE     0x1D9D48ECu
#define STATE_RESOURCE_NAME     0x8750D303u
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find; } ResourceManagerVtable;      /* +0x10: (type, name) */
_Static_assert(offsetof(ResourceManagerVtable, find) == 0x10, "ResourceManagerVtable layout");
typedef struct {
    Class226E60 base;
    uint32_t    listener_vtable; /* +0x48 */
    uint32_t    resource;        /* +0x4C */
    uint8_t     flag;            /* +0x50 */
} ResourceState;
_Static_assert(offsetof(ResourceState, listener_vtable) == 0x48, "ResourceState layout");
_Static_assert(offsetof(ResourceState, flag) == 0x50, "ResourceState layout");

static uint32_t resource_state_construct(uint32_t self, uint32_t owner)
{
    const uint32_t wanted[2] = { STATE_RESOURCE_TYPE, STATE_RESOURCE_NAME };
    ResourceState *state = GUEST(ResourceState, self);
    guest_thiscall(STATE_BASE_CONSTRUCT_VA, self, 1, &owner);
    state->base.vtable = VTABLE_22773C;
    state->listener_vtable = VTABLE_227738;      /* over its base class's, 0x002297B8 */
    state->resource = 0;
    state->flag = 0;
    const uint32_t manager = guest_thiscall(STATE_RESOURCE_MANAGER_VA, 0, 0, NULL);
    state->resource = guest_thiscall(GUEST(const ResourceManagerVtable, GUEST_U32(manager))->find, manager, 2, wanted);
    return self;
}

/* thiscall (owner), ret 4, one saved register; the object is the result. The manager may do anything
 * to find the resource: classes_writes_decline. */
void classes_glue_resource_state_construct(void)
{
    const uint32_t entry = g_esp, owner = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = resource_state_construct(g_ecx, owner);
    g_esp = entry;
    guest_return(4);
}

/* 0x0001F8F0, 0x0004BF30: destroy an object of the classes with the vtables at 0x0022744C and
 * 0x00229838, which add nothing of their own to destroy; and 0x00034FF0, one of the class 0x00228980
 * on the motion of 0x000327F0, whose destructor only puts the vtable back. */
#define VTABLE_22744C           0x0022744Cu
#define VTABLE_229838           0x00229838u
#define VTABLE_228980           0x00228980u
#define CLASS_227378_DESTROY_VA 0x0001EBF0u      /* all: thiscall () */
#define CLASS_236000_DESTROY_VA 0x001116A0u
#define MOTION_DESTROY_VA       0x000328F0u

static void base_destroy(uint32_t object_va, uint32_t vtable, uint32_t destructor_va)
{
    GUEST_U32(object_va) = vtable;
    guest_thiscall(destructor_va, object_va, 0, NULL);
}

static void class_22744c_destroy(uint32_t object_va) { base_destroy(object_va, VTABLE_22744C, CLASS_227378_DESTROY_VA); }
static void class_229838_destroy(uint32_t object_va) { base_destroy(object_va, VTABLE_229838, CLASS_236000_DESTROY_VA); }
static void class_228980_destroy(uint32_t object_va) { base_destroy(object_va, VTABLE_228980, MOTION_DESTROY_VA); }

/* All three: thiscall, a tail jump, plain ret; no caller reads a result. The first two bases delete what
 * the object holds: classes_writes_decline. The third stores one word. */
void classes_glue_class_22744c_destroy(void) { class_22744c_destroy(g_ecx); guest_return(0); }
void classes_glue_class_229838_destroy(void) { class_229838_destroy(g_ecx); guest_return(0); }
void classes_glue_class_228980_destroy(void) { class_228980_destroy(g_ecx); guest_return(0); }
int classes_writes_class_228980_destroy(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(uint32_t)); }

/* 0x000221C0: destroy a state of the class with the vtable at 0x0022791C: the object it owns, the
 * listener at +0x48, then the 0x00226E60 base. */
#define VTABLE_22791C       0x0022791Cu
#define VTABLE_227914       0x00227914u
#define VTABLE_PARTS_BASE   0x00226F44u
#define STATE_BASE_DESTROY_VA 0x0001AF40u
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t delete_object; } OwnedPartVtable;   /* +0x08: (free it too) */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x44];
    uint32_t listener_vtable;    /* +0x48 */
    uint8_t  unknown_0x4C[0x58];
    uint32_t owned;              /* +0xA4 */
} OwningState;
_Static_assert(offsetof(OwnedPartVtable, delete_object) == 0x08, "OwnedPartVtable layout");
_Static_assert(offsetof(OwningState, listener_vtable) == 0x48, "OwningState layout");
_Static_assert(offsetof(OwningState, owned) == 0xA4, "OwningState layout");

static void class_22791c_destroy(uint32_t state_va)
{
    const uint32_t free_it_too = 1;
    OwningState *state = GUEST(OwningState, state_va);
    const uint32_t owned = state->owned;
    state->vtable = VTABLE_22791C;
    state->listener_vtable = VTABLE_227914;
    if (owned)
        guest_thiscall(GUEST(const OwnedPartVtable, GUEST_U32(owned))->delete_object, owned, 1, &free_it_too);
    state->owned = 0;
    state->listener_vtable = VTABLE_PARTS_BASE;
    guest_thiscall(STATE_BASE_DESTROY_VA, state_va, 0, NULL);
}

/* thiscall, one saved register, plain ret; no caller reads a result: classes_writes_decline */
void classes_glue_class_22791c_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    class_22791c_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00022840: a state in numbered parts with a capsule of its own around the character, a quarter wide and one high, that
 * notes what he runs into; the base of the four states of 0x00023660, 0x00024460, 0x00025270 and 0x00025F00. When the
 * character holds a thing of the class A5B57D20, the bone it is held by is looked up. */
#define CAPSULE_ALLOC_VA         0x0006B6F0u  /* cdecl (bytes) */
#define CAPSULE_CONSTRUCT_VA     0x001314C0u  /* thiscall (radius, height, 1, 0): capsule_body_construct */
#define CAPSULE_COLLIDE_VA       0x0012A9A0u  /* thiscall (group, letters, 0) */
#define CAPSULE_GROUP            0x7C8D0CDCu
#define CAPSULE_LETTERS_VA       0x00227970u  /* "bpmhv" */
#define CAPSULE_RECORD_VA        0x001078C0u  /* thiscall on the model (bone): object_record_for_key */
#define CLASS_HELD_A5B57D20      0xA5B57D20u
enum { CAPSULE_BYTES = 0x68 };
typedef struct {
    Class226E60 base;
    Class226F44 parts;           /* +0x48 */
    uint32_t    unknown_0x5C, unknown_0x60;
    int32_t     unknown_0x64;    /* +0x64  -1: none */
    uint32_t    held_by;         /* +0x68  a bone's record, or 0 */
    uint32_t    unknown_0x6C[4];
    float       unknown_0x7C[4]; /* +0x7C  5, 5, 0, 5 */
    uint32_t    unknown_0x8C, unknown_0x90;
    uint8_t     flag_0x94;
    uint8_t     unknown_0x95[3];
    uint32_t    unknown_0x98;
    uint8_t     flag_0x9C;
    uint8_t     unknown_0x9D[3];
    uint32_t    unknown_0xA0;
    uint32_t    capsule;         /* +0xA4 */
} CapsuleState;
_Static_assert(offsetof(CapsuleState, unknown_0x5C) == 0x5C, "CapsuleState layout");
_Static_assert(offsetof(CapsuleState, unknown_0x7C) == 0x7C, "CapsuleState layout");
_Static_assert(offsetof(CapsuleState, flag_0x94) == 0x94, "CapsuleState layout");
_Static_assert(offsetof(CapsuleState, capsule) == 0xA4, "CapsuleState layout");
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t put_in; uint8_t unknown_0x3C[0x10]; uint32_t set_off; } CapsuleVtable;
_Static_assert(offsetof(CapsuleVtable, set_off) == 0x4C, "CapsuleVtable layout");          /* +0x38 (owner, 1), +0x4C (0, 0) */
typedef struct {
    uint8_t  unknown_0x000[0x28];
    uint32_t model;              /* +0x028 */
    uint8_t  unknown_0x02C[0x184];
    uint32_t held_count;         /* +0x1B0 */
    uint32_t unknown_0x1B4;
    uint32_t held;               /* +0x1B8  things */
} HoldingCharacter;
_Static_assert(offsetof(HoldingCharacter, held_count) == 0x1B0, "HoldingCharacter layout");
_Static_assert(offsetof(HoldingCharacter, held) == 0x1B8, "HoldingCharacter layout");
typedef struct { uint32_t is_a; uint8_t unknown_0x04[0x2C]; uint32_t type; } HeldThingVtable;   /* (class); al, +0x30 () */
_Static_assert(offsetof(HeldThingVtable, type) == 0x30, "HeldThingVtable layout");
typedef struct { uint8_t unknown_0x00[0xBC]; uint32_t bone; } HeldThingByBone;             /* +0xBC */

static uint32_t capsule_make(void)
{
    static const float size[2] = { 0.25f, 1.0f };
    const uint32_t bytes = CAPSULE_BYTES, block = guest_thiscall(CAPSULE_ALLOC_VA, 0, 1, &bytes);
    uint32_t shape[4] = { 0, 0, 1, 0 };
    memcpy(shape, size, sizeof size);
    return block ? guest_thiscall(CAPSULE_CONSTRUCT_VA, block, 4, shape) : 0;
}

static void capsule_state_clear(CapsuleState *state)
{
    state->base.vtable = VTABLE_22791C;
    state->parts.vtable = VTABLE_227914;
    state->unknown_0x5C = 0;
    state->unknown_0x60 = 0;
    state->unknown_0x64 = -1;
    state->held_by = 0;
    memset(state->unknown_0x6C, 0, sizeof state->unknown_0x6C);
    state->unknown_0x7C[0] = 5.0f;
    state->unknown_0x7C[1] = 5.0f;
    state->unknown_0x7C[2] = 0.0f;
    state->unknown_0x7C[3] = 5.0f;
    state->unknown_0x8C = 0;
    state->unknown_0x90 = 0;
    state->flag_0x94 = 0;
    state->unknown_0x98 = 0;
    state->flag_0x9C = 0;
    state->unknown_0xA0 = 0;
}

static void capsule_state_note_holder(CapsuleState *state)
{
    static const uint32_t held_class = CLASS_HELD_A5B57D20;
    const HoldingCharacter *owner = GUEST(const HoldingCharacter, state->base.owner);
    const uint32_t thing = owner->held_count ? GUEST_U32(owner->held) : 0;
    if (!thing || !(guest_thiscall(GUEST(const HeldThingVtable, GUEST_U32(thing))->is_a, thing, 1, &held_class) & 0xFFu))
        return;
    const uint32_t model = GUEST(const HoldingCharacter, state->base.owner)->model;
    const uint32_t type = guest_thiscall(GUEST(const HeldThingVtable, GUEST_U32(thing))->type, thing, 0, NULL);
    state->held_by = guest_thiscall(CAPSULE_RECORD_VA, model, 1, &GUEST(const HeldThingByBone, type)->bone);
}

static void capsule_state_construct(uint32_t self, uint32_t owner)
{
    static const uint32_t collide[3] = { CAPSULE_GROUP, CAPSULE_LETTERS_VA, 0 }, off[2] = { 0, 0 };
    CapsuleState *state = GUEST(CapsuleState, self);
    const uint32_t put_in[2] = { owner, 1 };
    guest_thiscall(STATE_BASE_CONSTRUCT_VA, self, 1, &owner);
    guest_thiscall(PARTS_CONSTRUCT_VA, self + (uint32_t)offsetof(CapsuleState, parts), 0, NULL);
    capsule_state_clear(state);
    state->capsule = capsule_make();
    guest_thiscall(CAPSULE_COLLIDE_VA, state->capsule, 3, collide);
    guest_thiscall(GUEST(const CapsuleVtable, GUEST_U32(state->capsule))->put_in, state->capsule, 2, put_in);
    guest_thiscall(GUEST(const CapsuleVtable, GUEST_U32(state->capsule))->set_off, state->capsule, 2, off);
    capsule_state_note_holder(state);
}

/* thiscall (owner), ret 4, four saved registers; the object is the result. The capsule is allocated:
 * classes_writes_decline. */
void classes_glue_capsule_state_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, owner = guest_arg(0);
    g_esp = entry - 16u;
    capsule_state_construct(self, owner);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* 0x00025D50, 0x00023470: the deleting destructors of two state classes on top of that one. The second owns
 * one more object, and lets that go first. */
#define VTABLE_227AA8               0x00227AA8u
#define VTABLE_227AA0               0x00227AA0u
#define VTABLE_227990               0x00227990u
#define VTABLE_227988               0x00227988u
#define CLASS_22791C_DESTROY_VA     0x000221C0u    /* thiscall () */
typedef struct {
    OwningState state;
    uint8_t     unknown_0xA8[0x20];
    uint32_t    second;          /* +0xC8  another object it owns, or 0 */
} TwiceOwningState;
_Static_assert(offsetof(TwiceOwningState, second) == 0xC8, "TwiceOwningState layout");

static uint32_t state_227aa8_delete(uint32_t state_va, uint32_t flags)
{
    OwningState *state = GUEST(OwningState, state_va);
    state->vtable = VTABLE_227AA8;
    state->listener_vtable = VTABLE_227AA0;
    guest_thiscall(CLASS_22791C_DESTROY_VA, state_va, 0, NULL);
    return memory_finish_delete(state_va, flags);
}

static uint32_t state_227990_delete(uint32_t state_va, uint32_t flags)
{
    const uint32_t free_it_too = 1;
    TwiceOwningState *state = GUEST(TwiceOwningState, state_va);
    const uint32_t second = state->second;
    state->state.vtable = VTABLE_227990;
    state->state.listener_vtable = VTABLE_227988;
    if (second)
        guest_thiscall(GUEST(const OwnedPartVtable, GUEST_U32(second))->delete_object, second, 1, &free_it_too);
    state->second = 0;
    guest_thiscall(CLASS_22791C_DESTROY_VA, state_va, 0, NULL);
    return memory_finish_delete(state_va, flags);
}

/* Both: thiscall (delete flags, only bit 0 read), ret 4, one saved register; the object is the result. What
 * the owned objects do is not bounded: classes_writes_decline. */
void classes_glue_state_227aa8_delete(void)
{
    const uint32_t entry = g_esp, argument = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = state_227aa8_delete(g_ecx, argument);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_state_227990_delete(void)
{
    const uint32_t entry = g_esp, argument = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = state_227990_delete(g_ecx, argument);
    g_esp = entry;
    guest_return(4);
}

/* 0x00028300: a state of the two classes 0x00227B98 and 0x00227E38 ends (their slot +0x14): unless it was told
 * not to, give the character's body the value its type has at +0x58 back, then do what every state does. */
#define STATE_BASE_LEAVE_VA         0x00026990u    /* thiscall () */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t type;               /* +0x1C */
    uint8_t  unknown_0x20[0xA0];
    uint32_t body_interface;     /* +0xC0  the interface starts here, with its vtable */
} BodiedCharacter;
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t body; } CharacterBodyVtable;           /* +0x08: () -> body or 0 */
typedef struct { uint8_t unknown_0x00[0x34]; uint32_t set_value; } LeftBodyVtable;           /* +0x34: (value) */
typedef struct { uint8_t unknown_0x00[0x58]; uint32_t body_value; } LeftCharacterType;       /* +0x58 */
typedef struct {
    uint32_t vtable;
    uint32_t character;          /* +0x04 */
    uint8_t  unknown_0x08[0x44];
    uint8_t  keep_body;          /* +0x4C */
} BodyValueState;
_Static_assert(offsetof(BodiedCharacter, body_interface) == 0xC0, "BodiedCharacter layout");
_Static_assert(offsetof(LeftBodyVtable, set_value) == 0x34, "LeftBodyVtable layout");
_Static_assert(offsetof(BodyValueState, keep_body) == 0x4C, "BodyValueState layout");

static uint32_t character_body_ask(uint32_t character)
{
    const uint32_t interface_va = character + (uint32_t)offsetof(BodiedCharacter, body_interface);
    const uint32_t methods = GUEST(const BodiedCharacter, character)->body_interface;
    return guest_thiscall(GUEST(const CharacterBodyVtable, methods)->body, interface_va, 0, NULL);
}

static void body_value_state_leave(uint32_t state_va)
{
    const BodyValueState *state = GUEST(const BodyValueState, state_va);
    if (!state->keep_body && character_body_ask(state->character)) {
        const uint32_t body = character_body_ask(state->character);
        const uint32_t type = GUEST(const BodiedCharacter, state->character)->type;
        const uint32_t value = GUEST(const LeftCharacterType, type)->body_value;
        guest_thiscall(GUEST(const LeftBodyVtable, GUEST_U32(body))->set_value, body, 1, &value);
    }
    guest_thiscall(STATE_BASE_LEAVE_VA, state_va, 0, NULL);
}

/* thiscall, one saved register, ends in a tail jump with the stack put back; no result. It moves the body
 * and tells the character: classes_writes_decline. */
void classes_glue_body_value_state_leave(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    body_value_state_leave(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000299C0: a state of the class 0x0022803C begins, as its description says (its slot +0x10): what every
 * state does. */
#define STATE_BASE_ENTER_VA         0x0001B580u    /* thiscall (description) */

static void state_22803c_enter(uint32_t state_va, uint32_t description)
{
    guest_thiscall(STATE_BASE_ENTER_VA, state_va, 1, &description);
}

/* thiscall, one argument, popped by the target of a tail jump: ret 4; no result: classes_writes_decline */
void classes_glue_state_22803c_enter(void)
{
    state_22803c_enter(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x00011030: construct an array in place, first element first: `count` calls of the class's
 * constructor, none for a count that is not positive. */
static void array_construct(uint32_t element, uint32_t element_bytes, uint32_t count, uint32_t constructor_va)
{
    if ((int32_t)(count - 1u) < 0)
        return;
    do {
        guest_thiscall(constructor_va, element, 0, NULL);
        element += element_bytes;
    } while (--count);
}

/* stdcall (array, element bytes, count, constructor), ret 16, four saved registers; no caller reads
 * a result. The constructor may be any: classes_writes_decline. */
void classes_glue_array_construct(void)
{
    const uint32_t entry = g_esp, array = guest_arg(0), bytes = guest_arg(1), count = guest_arg(2), constructor = guest_arg(3);
    g_esp = entry - 16u;
    array_construct(array, bytes, count, constructor);
    g_esp = entry;
    guest_return(16);
}


/* 0x000624B0: the deleting destructor of the eleven classes built on that one which add nothing to destroy
 * (vtables 0x0022A90C ... 0x002354EC, slot +0x08): destroy it, then free the object if asked. */
#define DESTROY_2350A4_VA 0x000F86E0u

static uint32_t class_2350a4_delete(uint32_t self, uint32_t flags)
{
    guest_thiscall(DESTROY_2350A4_VA, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* thiscall, one stack argument (the delete flags), ret 4, one saved register; the object. As for the
 * destructor: classes_writes_decline. */
void classes_glue_class_2350a4_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = class_2350a4_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x00101010: the deleting destructor of a front-end item with a block of its own (vtable 0x00235498, slot
 * +0x08): free the block, destroy the picture item it is built on, then free the object if asked. */
#define VTABLE_235498           0x00235498u
#define PICTURE_ITEM_DESTROY_VA 0x00100090u  /* thiscall () */
typedef struct { uint32_t vtable; uint8_t unknown_0x004[0x148]; uint32_t block; } BlockPictureItem;       /* +0x14C */
_Static_assert(offsetof(BlockPictureItem, block) == 0x14C, "BlockPictureItem layout");

static uint32_t block_picture_item_delete(uint32_t self, uint32_t flags)
{
    BlockPictureItem *item = GUEST(BlockPictureItem, self);
    const uint32_t block = item->block;
    item->vtable = VTABLE_235498;
    guest_thiscall(GAME_FREE_VA, 0, 1, &block);
    guest_thiscall(PICTURE_ITEM_DESTROY_VA, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* thiscall, one stack argument (the delete flags), ret 4, one saved register; the object. The base leaves
 * containers of any size: classes_writes_decline. */
void classes_glue_block_picture_item_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = block_picture_item_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x0005C8F0, 0x0006DB80: the deleting destructors of two more classes (vtables 0x0022A6B0, slot +0x08, and
 * 0x0022B848, slot +0x24): destroy it, then free the object if asked. */
#define DESTROY_23611C_VA 0x00112C40u
#define DESTROY_22B848_VA 0x0006D860u

static uint32_t destroy_and_delete(uint32_t destroy, uint32_t self, uint32_t flags)
{
    guest_thiscall(destroy, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* thiscall (flags: a byte), ret 4, one saved register; the object. Both take down lists of objects that
 * are other classes': classes_writes_decline. */
void classes_glue_class_22a6b0_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = destroy_and_delete(DESTROY_23611C_VA, self, flags);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_class_22b848_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = destroy_and_delete(DESTROY_22B848_VA, self, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x0005DCA0: the deleting destructor 0x0005DC60 as reached through the object's third interface, which
 * is at +0x08 (vtable 0x0022A7D4). */
#define SYSTEM_OBJECT_DELETE_VA 0x0005DC60u  /* thiscall (delete flags) -> the object; not readable yet */
typedef struct { uint32_t vtable_0x00, vtable_0x04, vtable_0x08; } ThreeInterfaces;
_Static_assert(offsetof(ThreeInterfaces, vtable_0x08) == 0x08, "ThreeInterfaces layout");

static uint32_t system_object_delete_from_third(uint32_t interface, uint32_t flags)
{
    return guest_thiscall(SYSTEM_OBJECT_DELETE_VA, interface - (uint32_t)offsetof(ThreeInterfaces, vtable_0x08), 1, &flags);
}

/* thiscall, one argument popped by the target of the tail jump: ret 4; the object. The object gives back
 * 0x3B44 bytes and all it owns: classes_writes_decline. */
void classes_glue_system_object_delete_from_third(void)
{
    g_eax = system_object_delete_from_third(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x00059480: a new object of the class with the vtable at 0x00229FB4, a create function as the others
 * here but with the constructor's four arguments (what they are is the constructor's affair). */
#define CLASS_229FB4_CONSTRUCT_VA 0x000590F0u   /* thiscall (4 arguments) -> the object; not readable yet */
enum { CLASS_229FB4_BYTES = 0xD8 };

static uint32_t class_229fb4_create(uint32_t passing, const uint32_t arguments[4])
{
    const uint32_t object = object_allocate(passing, CLASS_229FB4_BYTES);
    return object ? guest_thiscall(CLASS_229FB4_CONSTRUCT_VA, object, 4, arguments) : 0;
}

/* four stack arguments, ecx not read, ret 16 (the constructor's own, by a tail jump); the object or null.
 * The constructor allocates too and runs a script: classes_writes_decline. */
void classes_glue_class_229fb4_create(void)
{
    const uint32_t arguments[4] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    g_eax = class_229fb4_create(g_ecx, arguments);
    guest_return(16);
}

/* 0x00061A80: the script methods of the classes 0x0022AA6C and 0x0022AB14 are those of their base. */
#define SCRIPT_METHOD_BASE_VA 0x000F99F0u    /* thiscall (name, index) -> results; not readable yet */

static uint32_t script_method_of_base(uint32_t self, const uint32_t arguments[2])
{
    return guest_thiscall(SCRIPT_METHOD_BASE_VA, self, 2, arguments);
}

/* thiscall, two arguments, popped by the target of the tail jump: ret 8; the number of results (or -1).
 * The base keeps a byte in its second argument slot, which is scratch. It does what the script asked:
 * classes_writes_decline. */
void classes_glue_script_method_of_base(void)
{
    const uint32_t arguments[2] = { guest_arg(0), guest_arg(1) };
    g_eax = script_method_of_base(g_ecx, arguments);
    guest_return(8);
}

/* 0x0005A5F0, 0x0006ACA0, 0x0006D330: at the end of a game, destroy one of its global objects through the
 * class's deleting destructor (slot +0x24): the first two are static storage and are not freed, the third
 * is freed and forgotten. */
#define TIMED_TABLE_GLOBAL_VA    0x00248090u  /* vtable 0x0022A438 */
#define LEVEL_PLACES_GLOBAL_VA   0x002487A8u
#define MARKED_THINGS_GLOBAL_VA  0x0025FC68u  /* vtable 0x0022B848; 0 when there is none */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t destroy; } GlobalObjectVtable;           /* +0x24  (delete flags) */
_Static_assert(offsetof(GlobalObjectVtable, destroy) == 0x24, "GlobalObjectVtable layout");

static void global_object_destroy(uint32_t object, uint32_t flags)
{
    guest_thiscall(GUEST(const GlobalObjectVtable, GUEST_U32(object))->destroy, object, 1, &flags);
}

static void timed_table_destroy(void) { global_object_destroy(GUEST_U32(TIMED_TABLE_GLOBAL_VA), 0); }
static void level_places_destroy(void) { global_object_destroy(GUEST_U32(LEVEL_PLACES_GLOBAL_VA), 0); }

static void marked_things_delete(void)
{
    const uint32_t object = GUEST_U32(MARKED_THINGS_GLOBAL_VA);
    if (object)
        global_object_destroy(object, DELETE_FREES_OBJECT);
    GUEST_U32(MARKED_THINGS_GLOBAL_VA) = 0;
}

/* no arguments, not even ecx; plain ret; the one caller of each reads no result. classes_writes_decline */
void classes_glue_timed_table_destroy(void) { timed_table_destroy(); guest_return(0); }
void classes_glue_level_places_destroy(void) { level_places_destroy(); guest_return(0); }
void classes_glue_marked_things_delete(void) { marked_things_delete(); guest_return(0); }

/* 0x00062DB0: tell the game's list of create functions (0x00258444) about the one at 0x00062CA0, which
 * makes a script object from the hash of its class's name. */
#define CREATE_LIST_ADD_VA   0x000FDE60u     /* the function in a register; not readable yet */
#define SCRIPT_CREATE_VA     0x00062CA0u
#define CREATE_LIST_VA       0x00258444u     /* a ring: first, last, count */

static void script_create_register(void)
{
    guest_thiscall(CREATE_LIST_ADD_VA, SCRIPT_CREATE_VA, 0, NULL);
}

/* no arguments; plain ret (the call is a tail jump); the caller reads no result. The list takes a node
 * from the heap. */
void classes_glue_script_create_register(void)
{
    script_create_register();
    guest_return(0);
}

/* the list's last link and count, the link of the node that was last, and the new node */
int classes_writes_script_create_register(GuestRange *out, int max)
{
    enum { NODE_BYTES = 12 };
    int n = add_write_range(out, max, 0, CREATE_LIST_VA + 4u, 2 * sizeof(uint32_t));
    n = add_write_range(out, max, n, GUEST_U32(CREATE_LIST_VA + 4u), sizeof(uint32_t));
    return memory_alloc_16_object_writes(out, max, n, NODE_BYTES);
}


/* 0x000AB2E0: construct the class with the vtable at 0x00230340 on top of 0x000AA720's. */
#define CONSTRUCT_22AF08_VA 0x000AA720u
#define VTABLE_230340       0x00230340u

static void construct_230340(uint32_t self)
{
    guest_thiscall(CONSTRUCT_22AF08_VA, self, 0, NULL);
    GUEST(ConstructedAA6C0, self)->vtable_0x00 = VTABLE_230340;
}

/* thiscall, no arguments; one saved register; eax = this. Writes what the base's constructor does. */
void classes_glue_construct_230340(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    construct_230340(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* 0x000AB610, 0x000AD3F0: construct two classes on top of the pair of points (0x000B0B50, given the same two arguments): their
 * vtables and two zeros each. */
#define CONSTRUCT_VEC3_PAIR_VA 0x000B0B50u
#define VTABLE_2303CC 0x002303CCu
#define VTABLE_230490 0x00230490u
typedef struct { Vec3Pair_B0B50 pair; uint8_t unknown_0x30[0x0C]; uint32_t zero_0x3C, zero_0x40; } PairObject2303CC;
typedef struct { Vec3Pair_B0B50 pair; uint8_t unknown_0x30[0x60]; uint32_t zero_0x90, unknown_0x94[2], zero_0x9C; } PairObject230490;
_Static_assert(offsetof(PairObject2303CC, zero_0x3C) == 0x3C, "PairObject2303CC layout");
_Static_assert(offsetof(PairObject230490, zero_0x90) == 0x90 && offsetof(PairObject230490, zero_0x9C) == 0x9C, "PairObject230490 layout");

static void construct_2303cc(PairObject2303CC *o, uint32_t self, const uint32_t points[2])
{
    guest_thiscall(CONSTRUCT_VEC3_PAIR_VA, self, 2, points);
    o->zero_0x3C = o->zero_0x40 = 0;
    o->pair.vtable = VTABLE_2303CC;
}

static void construct_230490(PairObject230490 *o, uint32_t self, const uint32_t points[2])
{
    guest_thiscall(CONSTRUCT_VEC3_PAIR_VA, self, 2, points);
    o->zero_0x90 = o->zero_0x9C = 0;
    o->pair.vtable = VTABLE_230490;
}

/* Both: thiscall (point, point), ret 8; one saved register; eax = this. */
void classes_glue_construct_2303cc(void)
{
    const uint32_t entry = g_esp, self = g_ecx, points[2] = { guest_arg(0), guest_arg(1) };
    g_esp = entry - 4u;
    construct_2303cc(GUEST(PairObject2303CC, self), self, points);
    g_esp = entry;
    g_eax = self;
    guest_return(8);
}

void classes_glue_construct_230490(void)
{
    const uint32_t entry = g_esp, self = g_ecx, points[2] = { guest_arg(0), guest_arg(1) };
    g_esp = entry - 4u;
    construct_230490(GUEST(PairObject230490, self), self, points);
    g_esp = entry;
    g_eax = self;
    guest_return(8);
}

int classes_writes_construct_2303cc(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(PairObject2303CC)); }
int classes_writes_construct_230490(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(PairObject230490)); }


/* More makers in that table, each a block and its constructor: the sky (0x000E00D0, vtable 0x00234890),
 * the state of a skinned mesh (0x000E00F0, 0x002342D8), a lamp (0x000E95B0, 0x00234720) and three blocks
 * of parameters with a named record in them (0x000E9530, 0x000E9550, 0x000E9590). */
#define SKY_CONSTRUCT_VA             0x000E7130u     /* all: thiscall () */
#define SKIN_STATE_CONSTRUCT_VA      0x000E1960u
#define LAMP_CONSTRUCT_VA            0x000E5090u
#define ANGLE_PARAMETERS_CONSTRUCT_VA 0x000F58D0u
#define KIND8_PARAMETERS_CONSTRUCT_VA 0x000F3880u
#define TEN_PARAMETERS_CONSTRUCT_VA  0x000E5010u
enum { SKY_BYTES = 0x34, SKIN_STATE_BYTES = 0x8C, LAMP_BYTES = 0x30, ANGLE_PARAMETERS_BYTES = 0xFC,
       KIND8_PARAMETERS_BYTES = 0x150, TEN_PARAMETERS_BYTES = 0xF8 };

/* all: no arguments; plain ret (the constructor is a tail jump); the result is the object, or 0 with no
 * memory. These constructors store in the object and nowhere else. */
void classes_glue_sky_make(void)
{
    g_eax = class_make(g_ecx, SKY_BYTES, SKY_CONSTRUCT_VA);
    guest_return(0);
}

int classes_writes_sky_make(GuestRange *out, int max) { return memory_alloc_16_object_writes(out, max, 0, SKY_BYTES); }

void classes_glue_skin_state_make(void)
{
    g_eax = class_make(g_ecx, SKIN_STATE_BYTES, SKIN_STATE_CONSTRUCT_VA);
    guest_return(0);
}

int classes_writes_skin_state_make(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, SKIN_STATE_BYTES);
}

void classes_glue_lamp_make(void)
{
    g_eax = class_make(g_ecx, LAMP_BYTES, LAMP_CONSTRUCT_VA);
    guest_return(0);
}

int classes_writes_lamp_make(GuestRange *out, int max) { return memory_alloc_16_object_writes(out, max, 0, LAMP_BYTES); }

void classes_glue_angle_parameters_make(void)
{
    g_eax = class_make(g_ecx, ANGLE_PARAMETERS_BYTES, ANGLE_PARAMETERS_CONSTRUCT_VA);
    guest_return(0);
}

int classes_writes_angle_parameters_make(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, ANGLE_PARAMETERS_BYTES);
}

void classes_glue_kind8_parameters_make(void)
{
    g_eax = class_make(g_ecx, KIND8_PARAMETERS_BYTES, KIND8_PARAMETERS_CONSTRUCT_VA);
    guest_return(0);
}

int classes_writes_kind8_parameters_make(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, KIND8_PARAMETERS_BYTES);
}

void classes_glue_ten_parameters_make(void)
{
    g_eax = class_make(g_ecx, TEN_PARAMETERS_BYTES, TEN_PARAMETERS_CONSTRUCT_VA);
    guest_return(0);
}

int classes_writes_ten_parameters_make(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, 0, TEN_PARAMETERS_BYTES);
}

/* 0x000E01E0: the maker of a surface of 16 by 16 squares with vertex and index buffers of its own
 * (vtable 0x00234948). 0x000EC9F0, not in the table: the object with the quads over the whole screen
 * (vtable 0x00234D1C) that 0x001023B0 keeps at +0xB0. */
#define GRID_SURFACE_CONSTRUCT_VA 0x000E7E50u        /* both: thiscall (); not readable yet */
#define SCREEN_QUADS_CONSTRUCT_VA 0x000EC6B0u
enum { GRID_SURFACE_BYTES = 0x8C0, SCREEN_QUADS_BYTES = 0x180 };

/* both: no arguments; plain ret; the result is the object, or 0 with no memory. Direct3D allocates the
 * buffers and the texture: classes_writes_decline. */
void classes_glue_grid_surface_make(void)
{
    g_eax = class_make(g_ecx, GRID_SURFACE_BYTES, GRID_SURFACE_CONSTRUCT_VA);
    guest_return(0);
}

void classes_glue_screen_quads_make(void)
{
    g_eax = class_make(g_ecx, SCREEN_QUADS_BYTES, SCREEN_QUADS_CONSTRUCT_VA);
    guest_return(0);
}

/* The class with the vtable at 0x00234770: an array of its own, some floats and two pairs of blocks, each
 * pair in a small block itself. What it stands for is not known. */
#define VTABLE_234770                0x00234770u
#define CLASS_234770_CONSTRUCT_VA    0x000E5590u     /* thiscall (); not readable yet */
#define OWNED_PAIR_FREE_VA           0x000F2990u     /* thiscall (): frees both of a pair */
#define FLAGGED_ARRAY_ERASE_VA       0x00111BD0u     /* thiscall (first, end) */
typedef struct { uint32_t block[2]; } OwnedPair234770;
typedef struct {
    uint8_t  is_borrowed;        /* +0x00  the data is not its own to free */
    uint8_t  unknown_0x01[3];
    uint32_t count;              /* +0x04 */
    uint32_t capacity;           /* +0x08 */
    uint32_t data;               /* +0x0C  uint32_t[] */
} FlaggedDwordArray;
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[8];
    FlaggedDwordArray array;     /* +0x0C */
    uint8_t  unknown_0x1C[0x28];
    uint32_t pair[2];            /* +0x44  OwnedPair234770 *, or 0 */
    uint8_t  unknown_0x4C[0x10];
} Class234770;
_Static_assert(offsetof(Class234770, array) == 0x0C, "Class234770 layout");
_Static_assert(offsetof(Class234770, pair) == 0x44, "Class234770 layout");
_Static_assert(sizeof(Class234770) == 0x5C, "Class234770 size");

/* 0x000E3300: make one. */
void classes_glue_class_234770_make(void)            /* as the makers above */
{
    g_eax = class_make(g_ecx, (uint32_t)sizeof(Class234770), CLASS_234770_CONSTRUCT_VA);
    guest_return(0);
}

int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);  /* memory.c */
int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);

/* The object, and the array's first data: a block of no bytes, which its constructor asks for. */
int classes_writes_class_234770_make(GuestRange *out, int max)
{
    static const uint32_t bytes[2] = { sizeof(Class234770), 0 };
    uint32_t made[2];
    return memory_alloc_run_writes(out, max, 0, bytes, 2, made);
}

/* 0x000E5600: its destructor: both pairs, then the array, unless its data is borrowed; it becomes the base
 * class. */
static void class_234770_destroy(uint32_t object_va)
{
    Class234770 *o = GUEST(Class234770, object_va);
    o->vtable = VTABLE_234770;
    for (int i = 0; i < 2; i++) {
        const uint32_t pair = o->pair[i];
        if (!pair)
            continue;
        guest_thiscall(OWNED_PAIR_FREE_VA, pair, 0, NULL);
        game_free(pair);
    }
    const uint32_t all[2] = { o->array.data, o->array.data + o->array.count * (uint32_t)sizeof(uint32_t) };
    guest_thiscall(FLAGGED_ARRAY_ERASE_VA, object_va + (uint32_t)offsetof(Class234770, array), 2, all);
    if (!o->array.is_borrowed)
        game_free(o->array.data);
    o->vtable = VTABLE_23407C;
}

/* thiscall; plain ret; two saved registers; its one caller (0x000E5830) uses no result */
void classes_glue_class_234770_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    class_234770_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* The vtable, the array's count (erasing up to the end moves nothing) and up to seven frees. */
int classes_writes_class_234770_destroy(GuestRange *out, int max)
{
    const Class234770 *o = GUEST(const Class234770, g_ecx);
    uint32_t blocks[7] = { 0 };
    int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));

    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(Class234770, array.count), sizeof(uint32_t));
    for (int i = 0; i < 2; i++) {
        const uint32_t pair = o->pair[i];
        if (!pair)
            continue;
        blocks[3 * i] = GUEST(const OwnedPair234770, pair)->block[1];
        blocks[3 * i + 1] = GUEST(const OwnedPair234770, pair)->block[0];
        blocks[3 * i + 2] = pair;
    }
    if (!o->array.is_borrowed)
        blocks[6] = o->array.data;
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, 7);
}

/* 0x000E9780: the deleting destructor of the class with the vtable at 0x00234CBC: destroy it (0x000E97A0),
 * then free the object if asked. Returns the object. */
#define DESTROY_234CBC_VA 0x000E97A0u

static uint32_t delete_234cbc(uint32_t self, uint32_t flags)
{
    guest_thiscall(DESTROY_234CBC_VA, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* thiscall (flags: a byte); ret 4; one saved register */
void classes_glue_delete_234cbc(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = delete_234cbc(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

int classes_writes_delete_234cbc(GuestRange *out, int max)
{
    const uint32_t blocks[3] = { GUEST(const Class234CBC, g_ecx)->field_0x1C, GUEST(const Class23417C, g_ecx)->field_0x08,
                                 guest_arg(0) & DELETE_FREES_OBJECT ? g_ecx : 0 };
    int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Class234CBC));
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, 3);
}

/* 0x000E7CF0: construct the object that holds a chain of entries taken from a list (lists.c has its
 * destructor, 0x000E7B30): no entries yet, room for eight of its own, a sphere of the default radius at the
 * origin and the matrix that places it. */
#define ENTRY_CHAIN_VTABLE           0x00234F9Cu
#define CONSTRUCT_234E24_VA          0x000F25F0u     /* thiscall () */
#define INDEXED_ENTRIES_ALLOCATE_VA  0x000E7C90u     /* thiscall on {entries, count}: (count) */
#define SPHERE_MATRIX_SET_VA         0x000D6B40u     /* thiscall on the matrix: (sphere) */
#define ENTRY_CHAIN_RADIUS_VA        0x00226194u
enum { ENTRY_CHAIN_OWN = 8, ENTRY_CHAIN_ENTRY_BYTES = 0x18 };
typedef struct {
    Class234E24 base;
    uint32_t entry_list;         /* +0x40  the list the chain's entries come from */
    float    centre[3], radius;  /* +0x44 */
    uint32_t placed[15];         /* +0x54  a 3x4 matrix and three words */
    uint32_t entries;            /* +0x90 */
    uint32_t entry_count;        /* +0x94 */
    int16_t  chain, chain_end;   /* +0x98  first and last entry held, -1 for none */
    uint16_t zero_0x9C;
    uint8_t  zero_0x9E;
    uint8_t  option;             /* +0x9F  the caller's; its meaning is not known */
} EntryChainObject;
_Static_assert(offsetof(EntryChainObject, entry_list) == 0x40, "EntryChainObject layout");
_Static_assert(offsetof(EntryChainObject, placed) == 0x54, "EntryChainObject layout");
_Static_assert(offsetof(EntryChainObject, entries) == 0x90, "EntryChainObject layout");
_Static_assert(offsetof(EntryChainObject, option) == 0x9F, "EntryChainObject layout");

static void entry_chain_construct(uint32_t self, uint32_t entry_list, uint8_t option)
{
    EntryChainObject *o = GUEST(EntryChainObject, self);
    const uint32_t own = ENTRY_CHAIN_OWN, sphere = self + (uint32_t)offsetof(EntryChainObject, centre);

    guest_thiscall(CONSTRUCT_234E24_VA, self, 0, NULL);
    o->base.vtable = ENTRY_CHAIN_VTABLE;
    o->entries = 0;
    o->entry_count = 0;
    o->chain = -1;
    o->chain_end = -1;
    o->zero_0x9C = 0;
    o->zero_0x9E = 0;
    o->option = option;
    o->entry_list = entry_list;
    guest_thiscall(INDEXED_ENTRIES_ALLOCATE_VA, self + (uint32_t)offsetof(EntryChainObject, entries), 1, &own);
    o->centre[0] = 0.0f;
    o->centre[1] = 0.0f;
    o->centre[2] = 0.0f;
    o->radius = *GUEST(const float, ENTRY_CHAIN_RADIUS_VA);
    guest_thiscall(SPHERE_MATRIX_SET_VA, self + (uint32_t)offsetof(EntryChainObject, placed), 1, &sphere);
}

/* thiscall (list, option: a byte); ret 8; one saved register; the result is the object */
void classes_glue_entry_chain_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, list = guest_arg(0);
    const uint8_t option = (uint8_t)guest_arg(1);
    g_esp = entry - 4u;
    entry_chain_construct(self, list, option);
    g_esp = entry;
    g_eax = self;
    guest_return(8);
}

int classes_writes_entry_chain_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(EntryChainObject));
    return memory_alloc_16_object_writes(out, max, n, ENTRY_CHAIN_OWN * ENTRY_CHAIN_ENTRY_BYTES);
}

/* What constructing a named object (0x000D9510) writes: the object, and the global list it joins. */
static int named_object_join_ranges(GuestRange *out, int max, int n, uint32_t object_va)
{
    const uint32_t record_va = GUEST_U32(LIST_BASE_9510_VA) + object_va;
    n = add_write_range(out, max, n, object_va, sizeof(NamedObj_9510));
    n = add_write_range(out, max, n, LIST_TAIL_9510_VA, sizeof(uint32_t));
    n = add_write_range(out, max, n, LIST_COUNT_9510_VA, sizeof(uint32_t));
    n = add_write_range(out, max, n, GUEST_U32(LIST_TAIL_9510_VA), sizeof(uint32_t));
    return record_va ? add_write_range(out, max, n, record_va, sizeof(ListRec_9510)) : n;
}

/* 0x000DAE10: construct the "driver::debug" object in the storage 0x00250B88 names, then the
 * "driver::console" one (0x000DDC40, in that of 0x00250C1C); without storage, nothing. */
#define DEBUG_DRIVER_HOLDER_VA       0x00250B88u
#define DEBUG_DRIVER_NAME_VA         0x00233AFCu
#define VTABLE_233AF4                0x00233AF4u
#define CONSOLE_DRIVER_HOLDER_VA     0x00250C1Cu
#define CONSOLE_DRIVER_CONSTRUCT_VA  0x000DDC40u     /* no arguments; not readable yet */

static void debug_drivers_construct(void)
{
    const uint32_t debug = GUEST_U32(DEBUG_DRIVER_HOLDER_VA), name = DEBUG_DRIVER_NAME_VA;
    if (debug) {
        guest_thiscall(CONSTRUCT_NAMED_OBJECT_VA, debug, 1, &name);
        GUEST(NamedObj_9510, debug)->vtable = VTABLE_233AF4;
    }
    guest_thiscall(CONSOLE_DRIVER_CONSTRUCT_VA, 0, 0, NULL);
}

/* no arguments; plain ret (the second is a tail jump); one saved register for the first; its one caller
 * (0x0005A2F0) uses no result */
void classes_glue_debug_drivers_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    debug_drivers_construct();
    g_esp = entry;
    guest_return(0);
}

/* Both objects; the second one's record goes behind the first one's, which is in the first object. The
 * list's count is there on every path, though without storage nothing changes it. */
int classes_writes_debug_drivers_construct(GuestRange *out, int max)
{
    const uint32_t debug = GUEST_U32(DEBUG_DRIVER_HOLDER_VA), console = GUEST_U32(CONSOLE_DRIVER_HOLDER_VA);
    int n = add_write_range(out, max, 0, LIST_COUNT_9510_VA, sizeof(uint32_t));
    if (debug)
        n = named_object_join_ranges(out, max, n, debug);
    return console ? named_object_join_ranges(out, max, n, console) : n;
}

/* 0x000D9630: construct the "debugsymbol" object in the storage 0x00250AF8 names: it keeps the name it is
 * given (none: an empty one), a file that is not open, and where the program's section ".text" is in
 * memory. The section is asked for, and given back at once, even when there is no storage. */
#define DEBUG_SYMBOL_HOLDER_VA       0x00250AF8u
#define DEBUG_SYMBOL_NAME_VA         0x002338ACu
#define VTABLE_2338A4                0x002338A4u
#define SECTION_LOAD_VA              0x000B449Fu     /* stdcall (name) -> address or 0 */
#define SECTION_FREE_VA              0x000B44BAu     /* stdcall (name) */
#define CODE_SECTION_NAME_VA         0x002338B8u     /* ".text" */
#define EMPTY_NAME_VA                0x00226E4Cu
#define CONSTRUCT_233980_VA          0x000D9F50u
enum { DEBUG_SYMBOL_NAME_BYTES = 0x20 };
typedef struct {
    NamedObj_9510 named;
    char      name[DEBUG_SYMBOL_NAME_BYTES];         /* +0x24 */
    Obj233980 file;                                  /* +0x44 */
    uint32_t  unknown_0x50[2];
    uint32_t  code;                                  /* +0x58 */
} DebugSymbolObject;
_Static_assert(offsetof(DebugSymbolObject, name) == 0x24, "DebugSymbolObject layout");
_Static_assert(offsetof(DebugSymbolObject, file) == 0x44, "DebugSymbolObject layout");
_Static_assert(offsetof(DebugSymbolObject, code) == 0x58, "DebugSymbolObject layout");

static uint32_t code_section_address(void)
{
    static const uint32_t k_name = CODE_SECTION_NAME_VA;
    const uint32_t code = guest_thiscall(SECTION_LOAD_VA, 0, 1, &k_name);
    if (code)
        guest_thiscall(SECTION_FREE_VA, 0, 1, &k_name);
    return code;
}

static void debug_symbol_construct(uint32_t name)
{
    static const uint32_t k_class_name = DEBUG_SYMBOL_NAME_VA, k_name_bytes = DEBUG_SYMBOL_NAME_BYTES;
    const uint32_t code = code_section_address(), self = GUEST_U32(DEBUG_SYMBOL_HOLDER_VA);
    if (!self)
        return;
    guest_thiscall(CONSTRUCT_NAMED_OBJECT_VA, self, 1, &k_class_name);
    GUEST(DebugSymbolObject, self)->named.vtable = VTABLE_2338A4;
    guest_call(NAME_COPY_9510_VA, self + (uint32_t)offsetof(DebugSymbolObject, name), name ? name : EMPTY_NAME_VA, 1, &k_name_bytes);
    guest_thiscall(CONSTRUCT_233980_VA, self + (uint32_t)offsetof(DebugSymbolObject, file), 0, NULL);
    GUEST(DebugSymbolObject, self)->code = code;
}

/* the name in ecx, or 0; plain ret; three saved registers; its caller (0x000D8430) uses no result. The
 * system counts the section's users: small_writes_decline. */
void classes_glue_debug_symbol_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    debug_symbol_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000DAA90: construct the "driver" object, which keeps the title's own object, in the storage 0x00250B6C
 * names, and tell the interpreter which routines open and close script files and which one takes the text
 * scripts print (0x00029B30, which does nothing). Returns the one that took it before. */
#define DRIVER_HOLDER_VA             0x00250B6Cu
#define DRIVER_NAME_VA               0x00233A28u
#define VTABLE_233A20                0x00233A20u
#define SCRIPT_FILES_SET_VA        0x00138D40u     /* registers: two routines, stored below */
#define SCRIPT_FILES_VA            0x00286890u
#define SCRIPT_TEXT_ROUTINE_SET_VA  0x00138D50u     /* register: a routine -> the one before */
#define SCRIPT_TEXT_ROUTINE_VA      0x00259784u
enum { SCRIPT_OPEN_ROUTINE = 0x000DAA50, SCRIPT_CLOSE_ROUTINE = 0x000DAA70, SCRIPT_TEXT_NOWHERE = 0x00029B30 };
typedef struct { NamedObj_9510 named; uint32_t title; } DriverObject;                 /* +0x24 */
_Static_assert(offsetof(DriverObject, title) == 0x24, "DriverObject layout");

static uint32_t driver_construct(uint32_t title)
{
    static const uint32_t k_name = DRIVER_NAME_VA;
    const uint32_t self = GUEST_U32(DRIVER_HOLDER_VA);
    if (self) {
        guest_thiscall(CONSTRUCT_NAMED_OBJECT_VA, self, 1, &k_name);
        GUEST(DriverObject, self)->named.vtable = VTABLE_233A20;
        GUEST(DriverObject, self)->title = title;
    }
    guest_call(SCRIPT_FILES_SET_VA, SCRIPT_OPEN_ROUTINE, SCRIPT_CLOSE_ROUTINE, 0, NULL);
    return guest_call(SCRIPT_TEXT_ROUTINE_SET_VA, SCRIPT_TEXT_NOWHERE, 0, 0, NULL);
}

/* the title's object in ecx; plain ret (the last call is a tail jump); two saved registers, off the stack
 * again for that call, which uses none; the result is its */
void classes_glue_driver_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = driver_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

int classes_writes_driver_construct(GuestRange *out, int max)
{
    const uint32_t self = GUEST_U32(DRIVER_HOLDER_VA);
    int n = add_write_range(out, max, 0, SCRIPT_FILES_VA, 2u * (uint32_t)sizeof(uint32_t));
    n = add_write_range(out, max, n, SCRIPT_TEXT_ROUTINE_VA, sizeof(uint32_t));
    if (!self)
        return n;
    n = add_write_range(out, max, n, self + (uint32_t)offsetof(DriverObject, title), sizeof(uint32_t));
    return named_object_join_ranges(out, max, n, self);
}

/* 0x000D7FD0: construct the object named "memory" (vtable 0x00233794): a heap that takes 0x20000 bytes at a
 * time and has none yet, and a table of ten words with nothing in it. */
#define MEMORY_OBJECT_NAME_VA        0x0023379Cu
#define VTABLE_233794                0x00233794u
#define HEAP_CONSTRUCT_REGION_VA     0x000D98A0u     /* thiscall (first size, low end, bytes per growth) */
#define BYTES_FILL_VA                0x000D51D0u     /* registers: destination, byte; (count) */
typedef struct {
    NamedObj_9510 named;
    uint32_t zero_0x24[4];       /* +0x24 */
    Heap     heap;               /* +0x34 */
    uint32_t table[10];          /* +0xD0 */
    int32_t  minus_one_0xF8;     /* +0xF8 */
    uint32_t zero_0xFC;          /* +0xFC */
} MemoryObject;
_Static_assert(offsetof(MemoryObject, zero_0x24) == 0x24, "MemoryObject layout");
_Static_assert(offsetof(MemoryObject, heap) == 0x34, "MemoryObject layout");
_Static_assert(offsetof(MemoryObject, table) == 0xD0, "MemoryObject layout");
_Static_assert(sizeof(MemoryObject) == 0x100, "MemoryObject size");

static void memory_object_construct(uint32_t self)
{
    static const uint32_t region[3] = { 0, 1, 0x20000 };
    MemoryObject *o = GUEST(MemoryObject, self);
    const uint32_t name = MEMORY_OBJECT_NAME_VA, table_bytes = sizeof o->table;

    guest_thiscall(CONSTRUCT_NAMED_OBJECT_VA, self, 1, &name);
    o->named.vtable = VTABLE_233794;
    memset(o->zero_0x24, 0, sizeof o->zero_0x24);
    guest_thiscall(HEAP_CONSTRUCT_REGION_VA, self + (uint32_t)offsetof(MemoryObject, heap), 3, region);
    o->minus_one_0xF8 = -1;
    o->zero_0xFC = 0;
    guest_call(BYTES_FILL_VA, self + (uint32_t)offsetof(MemoryObject, table), 0, 1, &table_bytes);
}

/* thiscall; plain ret; two saved registers; the result is the object */
void classes_glue_memory_object_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 8u;
    memory_object_construct(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* With a first size of 0 the heap takes nothing from the span. */
int classes_writes_memory_object_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(MemoryObject));
    return named_object_join_ranges(out, max, n, g_ecx);
}

/* 0x000E23C0: construct a scene node (vtable 0x00234308) as a copy of another: its name, what hangs on it,
 * its placement and links; a state of the other's own is copied too (0x000E3320). Without one the word is
 * left as the block had it, and so are the matrices and the index at +0x3C (kept). */
#define NODE_STATE_MAKER_VA  0x00250EF8u     /* -> the object maker */
#define NODE_STATE_COPY_VA   0x000E3320u     /* thiscall (state) */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t thing, state; } Node234308Drawn;    /* +0x18, +0x1C */
_Static_assert(offsetof(Class234308, unknown_0x18) == offsetof(Node234308Drawn, thing), "Node234308Drawn layout");

static void construct_234308_copy(uint32_t self, uint32_t from_va)
{
    Class234308 *o = GUEST(Class234308, self);
    const Class234308 *from = GUEST(const Class234308, from_va);
    const Node234308Drawn *drawn = GUEST(const Node234308Drawn, from_va);

    o->id = 0;
    o->vtable = VTABLE_234308;
    memset(o->zero_08, 0, sizeof o->zero_08);
    o->slot = 0xFFFF;
    o->id = from->id;
    GUEST(Node234308Drawn, self)->thing = drawn->thing;
    if (drawn->state)
        GUEST(Node234308Drawn, self)->state = guest_thiscall(NODE_STATE_COPY_VA, GUEST_U32(NODE_STATE_MAKER_VA), 1, &drawn->state);
    memcpy(o->vector, from->vector, sizeof o->vector);
    o->field_0x30 = from->field_0x30;
    memcpy(o->extent, from->extent, sizeof o->extent);
    o->field_0xDC = from->field_0xDC;
    o->field_0xE0 = from->field_0xE0;
    o->flags = from->flags | CLASS_234308_CONSTRUCTED;
}

/* thiscall (from); ret 4; two saved registers; the result is the object */
void classes_glue_construct_234308_copy(void)
{
    const uint32_t entry = g_esp, self = g_ecx, from = guest_arg(0);
    g_esp = entry - 8u;
    construct_234308_copy(self, from);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* The object; copying a state has no bound and is declined. */
int classes_writes_construct_234308_copy(GuestRange *out, int max)
{
    if (GUEST(const Node234308Drawn, guest_arg(0))->state)
        return -1;
    return add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Class234308));
}

/* 0x000E7DA0 (slot +0x04 of the vtable 0x00234948): the surface of 16 by 16 squares loads its resource;
 * what 0x000F3BA0 does, whole. */
#define GRID_SURFACE_LOAD_VA 0x000F3BA0u     /* thiscall (resource); not readable yet */

static void grid_surface_load(uint32_t surface_va, uint32_t resource_va)
{
    guest_thiscall(GRID_SURFACE_LOAD_VA, surface_va, 1, &resource_va);
}

/* thiscall (resource); ret 4, the target's; the makers that call this slot use no result. It loads
 * textures: classes_writes_decline. */
void classes_glue_grid_surface_load(void)
{
    grid_surface_load(g_ecx, guest_arg(0));
    guest_return(4);
}


/* 0x001012C0, 0x00102370, 0x00104050, 0x00104510 (slot +0x08 of the vtables 0x002354BC, 0x00235550,
 * 0x002355E4, 0x00235628): delete an object of one of four classes on the base 0x002350A4, each with an
 * object of its own at +0xB0. */
#define SCREEN_CLASS_2354BC    0x002354BCu
#define SCREEN_CLASS_235550    0x00235550u
#define SCREEN_CLASS_2355E4    0x002355E4u
#define SCREEN_CLASS_235628    0x00235628u
#define CLASS_2350A4_DESTROY_VA 0x000F86E0u  /* thiscall () */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0xAC];
    uint32_t owned;              /* +0xB0  the object's own, or 0 */
} OwnsOneOnBase;
_Static_assert(offsetof(OwnsOneOnBase, owned) == 0xB0, "OwnsOneOnBase layout");
typedef struct { uint32_t destroy; } OwnedByOneClass;        /* +0x00  (1: free it too) */

static void owns_one_delete(uint32_t object_va, uint32_t vtable, uint32_t flags)
{
    OwnsOneOnBase *object = GUEST(OwnsOneOnBase, object_va);
    const uint32_t owned = object->owned, free_it = DELETE_FREES_OBJECT;
    object->vtable = vtable;
    if (owned)
        guest_thiscall(GUEST(const OwnedByOneClass, GUEST_U32(owned))->destroy, owned, 1, &free_it);
    guest_thiscall(CLASS_2350A4_DESTROY_VA, object_va, 0, NULL);
    if (flags & DELETE_FREES_OBJECT)
        game_free(object_va);
}

/* all four: thiscall (flags); ret 4; the result is the object. What is owned is of any class:
 * classes_writes_decline. */
void classes_glue_class_2354bc_delete(void)
{
    const uint32_t entry = g_esp, object = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    owns_one_delete(object, SCREEN_CLASS_2354BC, flags);
    g_esp = entry;
    g_eax = object;
    guest_return(4);
}

void classes_glue_class_235550_delete(void)
{
    const uint32_t entry = g_esp, object = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    owns_one_delete(object, SCREEN_CLASS_235550, flags);
    g_esp = entry;
    g_eax = object;
    guest_return(4);
}

void classes_glue_class_2355e4_delete(void)
{
    const uint32_t entry = g_esp, object = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    owns_one_delete(object, SCREEN_CLASS_2355E4, flags);
    g_esp = entry;
    g_eax = object;
    guest_return(4);
}

void classes_glue_class_235628_delete(void)
{
    const uint32_t entry = g_esp, object = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    owns_one_delete(object, SCREEN_CLASS_235628, flags);
    g_esp = entry;
    g_eax = object;
    guest_return(4);
}

/* 0x000602B0, 0x000619F0, 0x00062270, 0x000623F0, 0x000624F0, 0x00062910, 0x00062B20: the constructors of seven
 * classes of display object the HUD's scripts make by name (all called by 0x0005E640), on the base 0x002350A4. The
 * base does the work (0x000F9090: it reads the object's table from the HUD's script); each then puts its own words
 * after it to nothing. What the words are is not known. */
#define HUD_DISPLAY_CONSTRUCT_VA 0x000F9090u /* thiscall (three arguments) */
#define HUD_DISPLAY_FLAG_1       1u          /* the base sets it, two of these take it back */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x58];
    uint32_t flags;              /* +0x5C  0xE1 after the base's constructor */
    uint8_t  unknown_0x60[0x50];
} HudDisplayBase;
_Static_assert(offsetof(HudDisplayBase, flags) == 0x5C, "HudDisplayBase layout");
_Static_assert(sizeof(HudDisplayBase) == 0xB0, "HudDisplayBase size");
typedef struct { uint32_t word[3]; } HudDisplayArguments;

static void hud_display_begin(uint32_t self, const HudDisplayArguments *arguments, uint32_t vtable)
{
    guest_thiscall(HUD_DISPLAY_CONSTRUCT_VA, self, 3, arguments->word);
    GUEST(HudDisplayBase, self)->vtable = vtable;
}

typedef struct {
    HudDisplayBase base;
    int32_t  unknown_0xB0, unknown_0xB4;
} HudDisplay22A944;
static void hud_display_22a944_construct(uint32_t self, const HudDisplayArguments *arguments)
{
    HudDisplay22A944 *display = GUEST(HudDisplay22A944, self);
    hud_display_begin(self, arguments, 0x0022A944u);
    display->unknown_0xB0 = -1;
    display->unknown_0xB4 = -1;
}

typedef struct {
    HudDisplayBase base;
    uint32_t unknown_0xB0, unknown_0xB4;
    int32_t  unknown_0xB8, unknown_0xBC;
} HudDisplay22AA6C;
static void hud_display_22aa6c_construct(uint32_t self, const HudDisplayArguments *arguments)
{
    HudDisplay22AA6C *display = GUEST(HudDisplay22AA6C, self);
    hud_display_begin(self, arguments, 0x0022AA6Cu);
    display->unknown_0xB0 = 0;
    display->unknown_0xB4 = 0;
    display->unknown_0xB8 = -1;
    display->unknown_0xBC = -1;
    display->base.flags &= ~HUD_DISPLAY_FLAG_1;
}

typedef struct {
    HudDisplayBase base;
    uint32_t unknown_0xB0;
} HudDisplay22AAC4;
static void hud_display_22aac4_construct(uint32_t self, const HudDisplayArguments *arguments)
{
    HudDisplay22AAC4 *display = GUEST(HudDisplay22AAC4, self);
    hud_display_begin(self, arguments, 0x0022AAC4u);
    display->unknown_0xB0 = 0;
}

typedef struct {
    HudDisplayBase base;
    int32_t  unknown_0xB0;
} HudDisplay22AAF0;
static void hud_display_22aaf0_construct(uint32_t self, const HudDisplayArguments *arguments)
{
    HudDisplay22AAF0 *display = GUEST(HudDisplay22AAF0, self);
    hud_display_begin(self, arguments, 0x0022AAF0u);
    display->unknown_0xB0 = -1;
}

typedef struct {
    HudDisplayBase base;
    uint32_t unknown_0xB0;
} HudDisplay22AB14;
static void hud_display_22ab14_construct(uint32_t self, const HudDisplayArguments *arguments)
{
    HudDisplay22AB14 *display = GUEST(HudDisplay22AB14, self);
    hud_display_begin(self, arguments, 0x0022AB14u);
    display->base.flags &= ~HUD_DISPLAY_FLAG_1;
    display->unknown_0xB0 = 0;
}

typedef struct {
    HudDisplayBase base;
    uint32_t unknown_0xB0, unknown_0xB4;
    uint8_t  unknown_0xB8;
} HudDisplay22ABF8;
static void hud_display_22abf8_construct(uint32_t self, const HudDisplayArguments *arguments)
{
    HudDisplay22ABF8 *display = GUEST(HudDisplay22ABF8, self);
    hud_display_begin(self, arguments, 0x0022ABF8u);
    display->unknown_0xB0 = 0;
    display->unknown_0xB4 = 0;
    display->unknown_0xB8 = 0;
}

typedef struct {
    HudDisplayBase base;
    uint8_t  unknown_0xB0;
} HudDisplay22AC1C;
static void hud_display_22ac1c_construct(uint32_t self, const HudDisplayArguments *arguments)
{
    HudDisplay22AC1C *display = GUEST(HudDisplay22AC1C, self);
    hud_display_begin(self, arguments, 0x0022AC1Cu);
    display->unknown_0xB0 = 0;
}

/* all seven: thiscall, three arguments, ret 0xC, one saved register; the result is the object. The base's constructor
 * runs scripts and allocates: classes_writes_decline. */
static HudDisplayArguments hud_display_arguments(void)
{
    return (HudDisplayArguments){ { guest_arg(0), guest_arg(1), guest_arg(2) } };
}
void classes_glue_hud_display_22a944_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const HudDisplayArguments arguments = hud_display_arguments();
    g_esp = entry - 4u;
    hud_display_22a944_construct(self, &arguments);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}
void classes_glue_hud_display_22aa6c_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const HudDisplayArguments arguments = hud_display_arguments();
    g_esp = entry - 4u;
    hud_display_22aa6c_construct(self, &arguments);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}
void classes_glue_hud_display_22aac4_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const HudDisplayArguments arguments = hud_display_arguments();
    g_esp = entry - 4u;
    hud_display_22aac4_construct(self, &arguments);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}
void classes_glue_hud_display_22aaf0_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const HudDisplayArguments arguments = hud_display_arguments();
    g_esp = entry - 4u;
    hud_display_22aaf0_construct(self, &arguments);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}
void classes_glue_hud_display_22ab14_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const HudDisplayArguments arguments = hud_display_arguments();
    g_esp = entry - 4u;
    hud_display_22ab14_construct(self, &arguments);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}
void classes_glue_hud_display_22abf8_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const HudDisplayArguments arguments = hud_display_arguments();
    g_esp = entry - 4u;
    hud_display_22abf8_construct(self, &arguments);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}
void classes_glue_hud_display_22ac1c_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    const HudDisplayArguments arguments = hud_display_arguments();
    g_esp = entry - 4u;
    hud_display_22ac1c_construct(self, &arguments);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}

/* 0x00103E60: destroy an object of the class 0x002355C4 on the same base: its block at +0xB0 is freed
 * (here that field is a plain block, not an object), what is attached at +0x174 let go, and the list of
 * pairs at +0xB8 emptied and its store given back. */
#define CLASS_2355C4            0x002355C4u
#define ATTACHED_232A14_DESTROY_VA 0x000CFB60u           /* thiscall () */
#define PAIR_NODES_ERASE_VA     0x000F8CF0u  /* thiscall (end out, first, last) */
#define PAIR_STORE_CONTEXT_VA   0x000D8110u  /* () -> the allocator in force */
typedef struct {
    uint32_t next;               /* +0x00 */
    uint8_t  unknown_0x04[0x10];
    uint32_t nodes;              /* +0x14 */
    uint8_t  owned;              /* +0x18 */
    uint8_t  unknown_0x19[3];
} PairsWithStore;
_Static_assert(offsetof(PairsWithStore, owned) == 0x18, "PairsWithStore layout");
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x004[0xAC];
    uint32_t block;              /* +0xB0 */
    uint32_t unknown_0x0B4;
    PairsWithStore pairs;        /* +0xB8 */
    uint8_t  unknown_0x0D4[0xA0];
    uint32_t attached;           /* +0x174  the start of another object */
} Class2355C4;
_Static_assert(offsetof(Class2355C4, pairs) == 0xB8, "Class2355C4 layout");
_Static_assert(offsetof(Class2355C4, attached) == 0x174, "Class2355C4 layout");
typedef struct { uint32_t unknown_0x00[2], release; } PairStoreAllocatorClass;   /* +0x08  (block) */

static void class_2355c4_destroy(uint32_t object_va, uint32_t end_va)
{
    Class2355C4 *object = GUEST(Class2355C4, object_va);
    const uint32_t block = object->block, pairs_va = object_va + (uint32_t)offsetof(Class2355C4, pairs);
    object->vtable = CLASS_2355C4;
    if (block)
        game_free(block);
    guest_thiscall(ATTACHED_232A14_DESTROY_VA, object_va + (uint32_t)offsetof(Class2355C4, attached), 0, NULL);
    const uint32_t erase[3] = { end_va, object->pairs.next, pairs_va };
    guest_thiscall(PAIR_NODES_ERASE_VA, pairs_va, 3, erase);
    if (object->pairs.owned) {
        const uint32_t nodes = object->pairs.nodes;
        const uint32_t context = guest_thiscall(PAIR_STORE_CONTEXT_VA, 0, 0, NULL);
        guest_thiscall(GUEST(const PairStoreAllocatorClass, GUEST_U32(context))->release, context, 1, &nodes);
    }
    guest_thiscall(CLASS_2350A4_DESTROY_VA, object_va, 0, NULL);
}

/* thiscall, no arguments; plain ret; no result. A local under the return address; the base's two
 * containers are of any size: classes_writes_decline. */
void classes_glue_class_2355c4_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    class_2355c4_destroy(g_ecx, entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* 0x0010D410: give an attachment its solid from the shape its owner's description names, if any, and
 * tell the solid what the owner is made of. A refused allocation is not tested before that last store
 * (kept). */
#define OWNER_SHAPE_VA          0x00107E80u  /* thiscall (where it goes); al */
#define OWNER_MATERIAL_VA       0x00107960u  /* thiscall () */
#define SOLID_CONSTRUCT_VA      0x001363C0u  /* thiscall, seven arguments: construct_2380c0 */
typedef struct {
    uint32_t value_0x00;
    uint16_t value_0x04, unknown_0x06;
    uint32_t value_0x08, value_0x0C, value_0x10, unknown_0x14, value_0x18, value_0x1C;
} SolidShape;
_Static_assert(offsetof(SolidShape, value_0x18) == 0x18, "SolidShape layout");
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t solid;              /* +0x1C  Class2380C0 * */
    uint8_t  unknown_0x20[0x0C];
    uint32_t owner;              /* +0x2C */
} SolidAttachment;
_Static_assert(offsetof(SolidAttachment, solid) == 0x1C, "SolidAttachment layout");
_Static_assert(offsetof(SolidAttachment, owner) == 0x2C, "SolidAttachment layout");

static uint32_t solid_make(uint32_t shape_va)
{
    const uint32_t solid = object_allocate(0, sizeof(Class2380C0));
    const SolidShape *shape = GUEST(const SolidShape, shape_va);
    if (!solid)
        return 0;
    const uint32_t args[7] = { shape->value_0x08, shape->value_0x0C, shape->value_0x10, shape->value_0x04,
                               shape->value_0x00, shape->value_0x18, shape->value_0x1C };
    guest_thiscall(SOLID_CONSTRUCT_VA, solid, 7, args);
    return solid;
}

static void attachment_make_solid(SolidAttachment *attachment, uint32_t shape_slot)
{
    GUEST_U32(shape_slot) = 0;
    guest_thiscall(OWNER_SHAPE_VA, attachment->owner, 1, &shape_slot);
    if (!GUEST_U32(shape_slot))
        return;
    const uint32_t solid = solid_make(GUEST_U32(shape_slot));
    const uint32_t owner = attachment->owner;
    attachment->solid = solid;
    const uint32_t material = guest_thiscall(OWNER_MATERIAL_VA, owner, 0, NULL);
    GUEST(Class2380C0, attachment->solid)->unknown_0xC4 = material;
}

/* thiscall, no arguments; plain ret; its caller reads no result. A local under the return address. */
void classes_glue_attachment_make_solid(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    attachment_make_solid(GUEST(SolidAttachment, g_ecx), entry - 4u);
    g_esp = entry;
    guest_return(0);
}

/* the attachment's word, and the solid (a block taken and set up in place) */
int classes_writes_attachment_make_solid(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SolidAttachment, solid), sizeof(uint32_t));
    return memory_alloc_16_object_writes(out, max, n, sizeof(Class2380C0));
}

/* ---- An object's solid parts. A set of them (vtable 0x00235CA8, on the base 0x00124E40 constructs) makes
 * them from the object's description: a ball, a box or a capsule each. */

/* 0x0010D020: construct one. */
#define SOLID_PARTS_CLASS_VA          0x00235CA8u
#define SOLID_PARTS_BASE_CONSTRUCT_VA 0x00124E40u  /* thiscall (fixed) */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x20];
    uint8_t  fixed;              /* +0x24  the base keeps its argument here */
    uint8_t  unknown_0x25[3];
    uint32_t value_0x28;
    uint32_t owner;              /* +0x2C */
    uint32_t record_a, record_b; /* +0x30  what the names tables keep under `key` */
    uint32_t key;                /* +0x38 */
    uint32_t value_0x3C;         /* +0x3C  handed on with a box */
} SolidParts;
_Static_assert(offsetof(SolidParts, fixed) == 0x24, "SolidParts layout");
_Static_assert(offsetof(SolidParts, owner) == offsetof(SolidAttachment, owner), "SolidParts layout");
_Static_assert(offsetof(SolidParts, value_0x3C) == 0x3C, "SolidParts layout");

static void solid_parts_construct(uint32_t parts_va, uint32_t value, uint32_t owner, uint32_t fixed)
{
    guest_thiscall(SOLID_PARTS_BASE_CONSTRUCT_VA, parts_va, 1, &fixed);
    SolidParts *parts = GUEST(SolidParts, parts_va);
    parts->record_a = parts->record_b = parts->key = parts->value_0x3C = 0;
    parts->vtable = SOLID_PARTS_CLASS_VA;
    parts->value_0x28 = value;
    parts->owner = owner;
}

/* thiscall, (value, owner, fixed); ret 0xC; one saved register; the result is the object. The base makes two
 * more objects: classes_writes_decline. */
void classes_glue_solid_parts_construct(void)
{
    const uint32_t entry = g_esp, parts = g_ecx;
    const uint32_t value = guest_arg(0), owner = guest_arg(1), fixed = guest_arg(2);
    g_esp = entry - 4u;
    solid_parts_construct(parts, value, owner, fixed);
    g_esp = entry;
    g_eax = parts;
    guest_return(12);
}

/* 0x0010D4D0: make the parts: those whose numbers are given, or all of them. Unless told to make them anyway,
 * first look whether the tables of names know the object (and its variant) already; then only what the tables
 * do not have is made. */
#define PARTS_NUMBER_TEXT_VA      0x000D5440u  /* registers: number, out; (base) */
#define PARTS_STRING_CRC_VA       0x000D54A0u  /* registers: string, seed */
#define PARTS_RECORD_A_VA         0x00115D50u  /* thiscall on the key */
#define PARTS_RECORD_B_VA         0x00115DB0u
#define PARTS_ATTACHMENT_SOLID_VA 0x0010D410u  /* thiscall () */
#define PARTS_OWNER_COUNT_VA      0x001083F0u  /* thiscall () */
#define PARTS_OWNER_PLACES_VA     0x00108A80u  /* thiscall (out, numbers, room, variant) -> how many */
#define PARTS_FIXED_TO_BONE_VA    0x00107F70u  /* thiscall (owner) */
#define PARTS_ADD_BALL_VA         0x001319A0u  /* registers: solid, place; (turn, radius, flags, name) */
#define PARTS_ADD_BOX_VA          0x0012AFE0u  /* registers: solid, place; (turn, sides, 0, flags, name, value) */
#define PARTS_ADD_CAPSULE_VA      0x00134C70u  /* registers: solid, place; (turn, radius, length, flags, name) */
enum { PART_BALL = 0, PART_BOX = 1, PART_CAPSULE = 2 };
enum { PART_FLAGS_WANTED = 0x260, PARTS_NUMBER_BASE = 10 };

typedef struct { uint8_t unknown_0x00[0x78]; uint32_t solid_get; } SolidPartsVtable;                /* +0x78  (0) */
_Static_assert(offsetof(SolidPartsVtable, solid_get) == 0x78, "SolidPartsVtable layout");
typedef struct { uint32_t unknown_0x00, name; } PartsDescription;
typedef struct { uint32_t description; } PartsOwner;

/* The same entry as SolidPlacement in geometry.c, where they are filled in. */
typedef struct {
    uint32_t name;
    int32_t  bone;
    uint16_t flags;              /* +0x08 */
    uint16_t unknown_0x0A;
    uint32_t kind;               /* +0x0C  PART_... */
    float    place[3];           /* +0x10 */
    float    turn[4];            /* +0x1C */
    float    size[3];            /* +0x2C  a radius, three sides, or a radius and the whole length */
} PartPlacement;
_Static_assert(offsetof(PartPlacement, turn) == 0x1C, "PartPlacement layout");
_Static_assert(sizeof(PartPlacement) == 0x38, "PartPlacement size");

/* The original has the next call's arguments on the stack already when it asks. */
static uint32_t solid_parts_solid(uint32_t parts_va)
{
    static const uint32_t none = 0;
    return guest_thiscall(GUEST(const SolidPartsVtable, GUEST_U32(parts_va))->solid_get, parts_va, 1, &none);
}

static uint32_t part_size_bits(float size) { uint32_t bits; memcpy(&bits, &size, sizeof bits); return bits; }

static void solid_parts_add(uint32_t parts_va, uint32_t entry_va, uint32_t sides_va)
{
    const PartPlacement *entry = GUEST(const PartPlacement, entry_va);
    const uint32_t place = entry_va + (uint32_t)offsetof(PartPlacement, place);
    const uint32_t turn = entry_va + (uint32_t)offsetof(PartPlacement, turn);
    const uint32_t flags = entry->flags, name = entry->name;
    const float radius = entry->size[0], length = entry->size[1];

    if (entry->kind == PART_BOX) {
        memcpy(GUEST(float, sides_va), entry->size, sizeof entry->size);
        const uint32_t box[6] = { turn, sides_va, 0, flags, name, GUEST(const SolidParts, parts_va)->value_0x3C };
        guest_call(PARTS_ADD_BOX_VA, solid_parts_solid(parts_va), place, 6, box);
    } else if (entry->kind == PART_CAPSULE && x87_add(radius, radius) < (double)length) {
        const float between = (float)x87_sub(length, x87_add(radius, radius));
        const uint32_t capsule[5] = { turn, part_size_bits(radius), part_size_bits(between), flags, name };
        guest_call(PARTS_ADD_CAPSULE_VA, solid_parts_solid(parts_va), place, 5, capsule);
    } else if (entry->kind == PART_BALL || entry->kind == PART_CAPSULE) {
        const uint32_t ball[4] = { turn, part_size_bits(radius), flags, name };
        guest_call(PARTS_ADD_BALL_VA, solid_parts_solid(parts_va), place, 4, ball);
    }
}

/* Whether the tables of names have the object. */
static bool solid_parts_known(uint32_t parts_va, int32_t variant, uint32_t text_va)
{
    SolidParts *parts = GUEST(SolidParts, parts_va);
    parts->key = GUEST(const PartsDescription, GUEST(const PartsOwner, parts->owner)->description)->name;
    if (variant >= 0) {
        static const uint32_t base = PARTS_NUMBER_BASE;
        guest_call(PARTS_NUMBER_TEXT_VA, (uint32_t)variant, text_va, 1, &base);
        parts->key = guest_call(PARTS_STRING_CRC_VA, text_va, parts->key, 0, NULL);
    }
    parts->record_a = guest_thiscall(PARTS_RECORD_A_VA, parts->key, 0, NULL);
    parts->record_b = guest_thiscall(PARTS_RECORD_B_VA, parts->key, 0, NULL);
    if (!parts->record_b)
        guest_thiscall(PARTS_ATTACHMENT_SOLID_VA, parts_va, 0, NULL);
    return parts->record_a != 0;
}

/* `slot`: the first argument's own place. It is cleared when there are no numbers, and counts the entries that
 * are left (kept). */
static void solid_parts_make(uint32_t parts_va, uint32_t *slot, int32_t count, uint32_t variant, bool fix_to_bones,
                             bool anyway, uint32_t text_va, uint32_t sides_va)
{
    const SolidParts *parts = GUEST(const SolidParts, parts_va);
    if (!anyway && !parts->fixed && solid_parts_known(parts_va, (int32_t)variant, text_va))
        return;
    if (!*slot || count <= 0) {
        count = (int32_t)guest_thiscall(PARTS_OWNER_COUNT_VA, parts->owner, 0, NULL);
        *slot = 0;
        if (!count)
            return;
    }
    uint32_t entry_va = guest_stack_alloc((uint32_t)count * (uint32_t)sizeof(PartPlacement));
    const uint32_t ask[4] = { entry_va, *slot, (uint32_t)count, variant };
    const int32_t made = (int32_t)guest_thiscall(PARTS_OWNER_PLACES_VA, parts->owner, 4, ask);
    if (made <= 0)
        return;
    for (*slot = (uint32_t)made; *slot; --*slot, entry_va += (uint32_t)sizeof(PartPlacement)) {
        if (!anyway && !(GUEST(const PartPlacement, entry_va)->flags & PART_FLAGS_WANTED))
            continue;
        if (fix_to_bones)
            guest_thiscall(PARTS_FIXED_TO_BONE_VA, entry_va, 1, &parts->owner);
        solid_parts_add(parts_va, entry_va, sides_va);
    }
}

/* thiscall, (numbers, count, variant, byte: fix to bones, byte: anyway); ret 0x14; no result. A frame on ebp
 * with the text at entry - 0x30 and a box's sides at entry - 0x10, three saved registers, then the entries.
 * Solids are allocated: classes_writes_decline. */
void classes_glue_solid_parts_make(void)
{
    const uint32_t entry = g_esp;
    const int32_t count = (int32_t)guest_arg(1);
    const uint32_t variant = guest_arg(2);
    const bool fix_to_bones = (guest_arg(3) & 0xFFu) != 0, anyway = (guest_arg(4) & 0xFFu) != 0;
    g_esp = entry - 0x3Cu;
    solid_parts_make(g_ecx, GUEST(uint32_t, entry + 4u), count, variant, fix_to_bones, anyway, entry - 0x30u, entry - 0x10u);
    g_esp = entry;
    guest_return(20);
}

/* 0x0011A140: the deleting destructor (its own slot of the vtable 0x00236910) of the keeper of resources
 * by name that 0x0011A060 takes down. */
#define NAMED_KEEPER_DESTROY_VA 0x0011A060u  /* thiscall () */

/* thiscall, (flags); ret 4; one saved register; the object's address. All the things kept are deleted:
 * classes_writes_decline. */
void classes_glue_named_keeper_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = destroy_and_delete(NAMED_KEEPER_DESTROY_VA, g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}


/* 0x0011D6D0: set an object of CountersC4's class going the other way: the counters as 0x0011D740 leaves
 * them, bit 2 of the flags set, the value given kept, and the object's own classes told: one method with 0,
 * and its message handler with a message that has nothing but its kind. */
#define MESSAGE_KIND_ONLY_CLASS_VA 0x00229C38u
#define MESSAGE_KIND_ONLY_VA       0x00111440u   /* thiscall (kind): constructor */
#define MESSAGE_COUNTERS_FINISH     0xBEEFED9Eu
enum { COUNTERS_C4_GOING = 4 };
typedef struct { uint32_t vtable, kind; } KindMessage;
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t message;            /* +0x08  (message) */
    uint8_t  unknown_0x0C[0x74];
    uint32_t finish;             /* +0x80  (0) */
} CountersC4Vtable;
_Static_assert(offsetof(CountersC4Vtable, message) == 0x08, "CountersC4Vtable layout");
_Static_assert(offsetof(CountersC4Vtable, finish) == 0x80, "CountersC4Vtable layout");
_Static_assert(offsetof(CountersC4, unknown_0xCC) == 0xCC, "CountersC4 layout");

static void counted_object_finish(uint32_t self, uint32_t value, uint32_t message_va)
{
    static const uint32_t k_zero = 0;
    const uint32_t kind = MESSAGE_COUNTERS_FINISH;
    CountersC4 *o = GUEST(CountersC4, self);
    o->counter[2] = o->counter[1] = o->counter[0] = 1;
    o->counter[3] = 0;
    o->flags |= COUNTERS_C4_GOING;
    o->unknown_0xCC = value;
    guest_thiscall(GUEST(const CountersC4Vtable, GUEST_U32(self))->finish, self, 1, &k_zero);
    guest_thiscall(MESSAGE_KIND_ONLY_VA, message_va, 1, &kind);
    GUEST(KindMessage, message_va)->vtable = MESSAGE_KIND_ONLY_CLASS_VA;
    guest_thiscall(GUEST(const CountersC4Vtable, GUEST_U32(self))->message, self, 1, &message_va);
}

/* thiscall, (a float's bits); ret 4; the message's two words and one saved register. Its callers use no
 * result. What the object's methods change is theirs: classes_writes_decline. */
void classes_glue_counted_object_finish(void)
{
    const uint32_t entry = g_esp, value = guest_arg(0);
    g_esp = entry - 12u;
    counted_object_finish(g_ecx, value, entry - 8u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0011D930 (slot +0x98 of the vtable 0x00236C08): what an event of a clip or a script asks of an object of
 * that class: play a clip, show or hide it, play an effect or a cue, or start its counters again. */
#define PROP_CLIP_PLAY_VA       0x0004F4A0u  /* thiscall, four arguments: character_play_clip */
#define PROP_CUE_PLAY_VA        0x00108960u  /* thiscall on the node (cue, level) */
#define PROP_EVENT_SET_ANIM     0x7879B5B4u  /* "SetAnim" */
#define PROP_EVENT_SHOW         0x55B18329u  /* our names, but for the next and "Stop" */
#define PROP_EVENT_HIDE         0x2769C38Au  /* "Hide" */
#define PROP_EVENT_EFFECT       0x96AE7AC4u
#define PROP_EVENT_CUE          0xD890A634u
#define PROP_EVENT_STOP         0xFF62DA04u  /* "Stop" */
#define PROP_CUE_LEVEL          0x3F800000u  /* 1.0f */
typedef struct { uint32_t kind, words[3]; } PropEvent;
typedef struct { uint8_t unknown_0x00[0x6C]; uint32_t effect_play; } PropVtable;               /* +0x6C, six */
_Static_assert(offsetof(PropVtable, effect_play) == 0x6C, "PropVtable layout");
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t switched;           /* +0x14  a base of its own: its first method is (on) */
    uint8_t  unknown_0x18[0x10];
    uint32_t node;               /* +0x28 */
    uint8_t  unknown_0x2C[0x90];
    float    length;             /* +0xBC */
    uint8_t  unknown_0xC0[4];
    uint16_t counter[4];         /* +0xC4  as CountersC4 */
    float    time;               /* +0xCC */
    uint32_t flags;              /* +0xD0 */
    uint32_t track;              /* +0xD4 */
} CountedProp;
_Static_assert(offsetof(CountedProp, node) == 0x28, "CountedProp layout");
_Static_assert(offsetof(CountedProp, length) == 0xBC, "CountedProp layout");
_Static_assert(offsetof(CountedProp, counter) == offsetof(CountersC4, counter), "CountedProp layout");
_Static_assert(offsetof(CountedProp, flags) == offsetof(CountersC4, flags), "CountedProp layout");

/* `slot`: the argument's own place, which goes on to the method as its argument (kept) */
static void prop_switch(uint32_t prop_va, uint32_t on, uint32_t *slot)
{
    const uint32_t base = prop_va + (uint32_t)offsetof(CountedProp, switched);
    *slot = on;
    guest_thiscall(GUEST_U32(GUEST_U32(base)), base, 1, &on);
}

static void prop_event_do(uint32_t prop_va, uint32_t event_va, uint32_t *slot)
{
    const PropEvent *event = GUEST(const PropEvent, event_va);
    switch (event->kind) {
    case PROP_EVENT_SET_ANIM: {
        const uint32_t args[4] = { event->words[0], event->words[1], event->words[2], 0 };
        guest_thiscall(PROP_CLIP_PLAY_VA, prop_va, 4, args);
        break;
    }
    case PROP_EVENT_SHOW: prop_switch(prop_va, 1, slot); break;
    case PROP_EVENT_HIDE: prop_switch(prop_va, 0, slot); break;
    case PROP_EVENT_EFFECT: {
        const uint32_t args[6] = { event->words[0], 0, 0, 0, 1, 0 };
        guest_thiscall(GUEST(const PropVtable, GUEST_U32(prop_va))->effect_play, prop_va, 6, args);
        break;
    }
    case PROP_EVENT_CUE: {
        const uint32_t args[2] = { event->words[0], PROP_CUE_LEVEL };
        guest_thiscall(PROP_CUE_PLAY_VA, GUEST(const CountedProp, prop_va)->node, 2, args);
        break;
    }
    case PROP_EVENT_STOP: reset_c4(GUEST(CountersC4, prop_va)); break;
    default: break;
    }
}

/* thiscall, (event); ret 4; nothing saved; showing and hiding are tail jumps; its caller (0x0011DA80) reads no
 * result. Clips, effects and sounds start: classes_writes_decline. */
void classes_glue_prop_event_do(void)
{
    const uint32_t entry = g_esp, event = guest_arg(0);
    prop_event_do(g_ecx, event, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x0011DA00 (slot +0x80 of the vtable 0x00236CA8): the step of a thing whose node holds a camera or a light: the
 * step of its base, then, while its counters run, what its track says goes to what the node holds. The track is
 * read at one time only. */
#define PROP_BASE_STEP_VA     0x0011D770u    /* thiscall (seconds) */
#define PROP_CAMERA_TRACK_VA  0x0019E4D0u    /* thiscall on the track (from, to, length, camera) */
#define PROP_OTHER_TRACK_VA   0x0019E640u    /* thiscall on the track, the same four */
enum { PROP_HOLDS_CAMERA = 2, PROP_HOLDS_KIND_6 = 6 };
typedef struct { uint32_t held; } PropNodeHolder;                                              /* a node's list */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t content; } PropNode;                     /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t kind; } PropContent;                     /* +0x10 */
_Static_assert(offsetof(PropNode, content) == 0x18, "PropNode layout");
_Static_assert(offsetof(PropContent, kind) == 0x10, "PropContent layout");

static void prop_track_step(uint32_t prop_va, uint32_t seconds)
{
    const CountedProp *prop = GUEST(const CountedProp, prop_va);
    if (!(prop->flags & COUNTERS_C4_GOING))
        return;
    guest_thiscall(PROP_BASE_STEP_VA, prop_va, 1, &seconds);
    if (!prop->track)
        return;
    const uint32_t content = GUEST(const PropNode, GUEST(const PropNodeHolder, prop->node)->held)->content;
    if (!content)
        return;
    const uint32_t kind = GUEST(const PropContent, content)->kind;
    if (kind != PROP_HOLDS_CAMERA && kind != PROP_HOLDS_KIND_6)
        return;
    uint32_t args[4] = { 0, 0, 0, content };
    memcpy(&args[0], &prop->time, sizeof args[0]);
    memcpy(&args[1], &prop->time, sizeof args[1]);
    memcpy(&args[2], &prop->length, sizeof args[2]);
    guest_thiscall(kind == PROP_HOLDS_CAMERA ? PROP_CAMERA_TRACK_VA : PROP_OTHER_TRACK_VA, prop->track, 4, args);
}

/* thiscall, (seconds); ret 4; one saved register; a step's callers read no result. The base passes events on:
 * classes_writes_decline. */
void classes_glue_prop_track_step(void)
{
    const uint32_t entry = g_esp, seconds = guest_arg(0);
    g_esp = entry - 4u;
    prop_track_step(g_ecx, seconds);
    g_esp = entry;
    guest_return(4);
}

/* 0x0011B7A0: construct a group of parts (PartGroup in objects.c), class 0x002369D4: an empty array with room for
 * 32 parts, a position and an orientation that change nothing, and a box of size 1 at the origin. */
#define PART_GROUP_CLASS_VA      0x002369D4u
#define PART_GROUP_NO_NAME       0x8F651465u  /* the checksum of an empty name */
#define ORIENTED_BOX_MAKE_VA     0x000D7430u  /* thiscall (orientation, centre, size) -> the box */
#define ORIENTED_BOX_COPY_VA     0x000D6B90u  /* thiscall (box) */
#define PART_ARRAY_ALLOC_VA      0x0006B6F0u  /* cdecl (bytes) */
enum { PART_GROUP_ROOM = 32, PART_GROUP_FIRST_SWITCHES = 3, ORIENTED_BOX_BYTES = 0x3C };
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x0C];
    uint32_t description;        /* +0x10 */
    uint32_t unknown_0x14;
    float    scale;              /* +0x18 */
    uint8_t  unknown_0x1C[0x44];
    float    colour_scale[4];    /* +0x60 */
    uint32_t name;               /* +0x70 */
    uint16_t unknown_0x74;
    uint16_t index;              /* +0x76  none: 0xFFFF */
    uint8_t  box[ORIENTED_BOX_BYTES];    /* +0x78 */
    uint8_t  unknown_0xB4[0x10];
    uint8_t  borrowed;           /* +0xC4  the block of parts is not its own */
    uint8_t  unknown_0xC5[3];
    uint32_t part_count, part_room, parts;       /* +0xC8 */
    uint32_t vector_0xD4[3];     /* +0xD4 */
    uint32_t position[3];        /* +0xE0 */
    uint32_t orientation[4];     /* +0xEC */
    uint32_t vector_0xFC[3];     /* +0xFC */
    uint32_t unknown_0x108;
    uint32_t switches;           /* +0x10C */
    uint32_t flags;              /* +0x110 */
} NewPartGroup;
_Static_assert(offsetof(NewPartGroup, colour_scale) == 0x60, "NewPartGroup layout");
_Static_assert(offsetof(NewPartGroup, index) == 0x76, "NewPartGroup layout");
_Static_assert(offsetof(NewPartGroup, box) == 0x78, "NewPartGroup layout");
_Static_assert(offsetof(NewPartGroup, borrowed) == 0xC4, "NewPartGroup layout");
_Static_assert(offsetof(NewPartGroup, parts) == 0xD0, "NewPartGroup layout");
_Static_assert(offsetof(NewPartGroup, position) == 0xE0, "NewPartGroup layout");
_Static_assert(offsetof(NewPartGroup, vector_0xFC) == 0xFC, "NewPartGroup layout");
_Static_assert(sizeof(NewPartGroup) == 0x114, "NewPartGroup size");
typedef struct { uint8_t unused_0x00[8]; float size[3]; uint8_t box[ORIENTED_BOX_BYTES]; } PartGroupFrame;
_Static_assert(offsetof(PartGroupFrame, box) == 0x14 && sizeof(PartGroupFrame) == 0x50, "PartGroupFrame layout");

static void part_group_construct_fields(NewPartGroup *g)
{
    const uint32_t *zero = GUEST(const uint32_t, DEFAULTS_278BEC_VA), bytes = PART_GROUP_ROOM * sizeof(uint32_t);
    g->vtable = PART_GROUP_CLASS_VA;
    g->description = g->unknown_0x14 = 0;
    g->scale = 1.0f;
    for (int i = 0; i < 4; i++)
        g->colour_scale[i] = 1.0f;
    g->borrowed = 0;
    g->part_count = 0;
    g->part_room = PART_GROUP_ROOM;
    g->parts = guest_thiscall(PART_ARRAY_ALLOC_VA, 0, 1, &bytes);
    memcpy(g->vector_0xD4, zero, sizeof g->vector_0xD4);
    memcpy(g->position, zero, sizeof g->position);
    memcpy(g->orientation, GUEST(const uint32_t, DEFAULTS_2509CC_VA), sizeof g->orientation);
    memcpy(g->vector_0xFC, zero, sizeof g->vector_0xFC);
    g->unknown_0x108 = 0;
    g->switches = PART_GROUP_FIRST_SWITCHES;
    g->flags = 0;
    g->name = PART_GROUP_NO_NAME;
    g->unknown_0x74 = 0;
    g->index = 0xFFFFu;
}

static void part_group_construct(uint32_t group_va, uint32_t frame_va)
{
    const uint32_t size_va = frame_va + (uint32_t)offsetof(PartGroupFrame, size);
    const uint32_t box_va = frame_va + (uint32_t)offsetof(PartGroupFrame, box);
    const uint32_t shape[3] = { DEFAULTS_2509CC_VA, DEFAULTS_278BEC_VA, size_va };
    float *size = GUEST(PartGroupFrame, frame_va)->size;
    part_group_construct_fields(GUEST(NewPartGroup, group_va));
    size[0] = size[1] = size[2] = 1.0f;
    const uint32_t box = guest_thiscall(ORIENTED_BOX_MAKE_VA, box_va, 3, shape);
    guest_thiscall(ORIENTED_BOX_COPY_VA, group_va + (uint32_t)offsetof(NewPartGroup, box), 1, &box);
}

/* thiscall, no arguments; 0x48 bytes of locals (the size, then the box) under two saved registers; the
 * result is the group */
void classes_glue_part_group_construct(void)
{
    const uint32_t entry = g_esp, group = g_ecx;
    g_esp = entry - 0x50u;
    part_group_construct(group, entry - 0x50u);
    g_esp = entry;
    g_eax = group;
    guest_return(0);
}

/* the group, what the allocation changes, and the block; -1 only when the heap would have to grow */
int classes_writes_part_group_construct(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(NewPartGroup));
    return memory_alloc_16_object_writes(out, max, n, PART_GROUP_ROOM * (uint32_t)sizeof(uint32_t));
}


/* 0x0005E620, 0x0005EA70: when a Lua state is set up, make the head-up display's classes known: the scripts'
 * (0x00062DB0), the table hud.radar and what makes a display object from its class's name (0x0005EA60); and
 * take back the last two at the end. */
#define SCRIPT_CREATE_REGISTER_VA 0x00062DB0u    /* () */
#define RADAR_REGISTER_VA         0x0005EA60u    /* thiscall on the Lua state: () */
#define HUD_CREATE_VA             0x0005E640u    /* the function that makes a display object */
#define HUD_CREATE_LIST_REMOVE_VA 0x000F8C40u    /* the function in a register */
#define RADAR_DESTROY_VA          0x000619C0u    /* (): the one at 0x0025B160, if there is one */

static void hud_classes_register(uint32_t lua)
{
    guest_thiscall(SCRIPT_CREATE_REGISTER_VA, lua, 0, NULL);
    guest_thiscall(RADAR_REGISTER_VA, lua, 0, NULL);
}

static void hud_classes_unregister(void)
{
    guest_thiscall(HUD_CREATE_LIST_REMOVE_VA, HUD_CREATE_VA, 0, NULL);
    guest_thiscall(RADAR_DESTROY_VA, 0, 0, NULL);
}

/* thiscall and no arguments; both end in a tail jump, plain ret, and have one caller, which reads no result.
 * Lua makes and frees values: classes_writes_decline. */
void classes_glue_hud_classes_register(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    hud_classes_register(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void classes_glue_hud_classes_unregister(void)
{
    hud_classes_unregister();
    guest_return(0);
}

/* 0x0010B660, 0x00114520, 0x001146B0, 0x00114A80, 0x00114C50, 0x0011A040, 0x0011C6E0, 0x0011E400: when a level's
 * Lua state is set up, put the functions scripts may call on a kind of object in the kind's table. Every
 * object's functions go in the tables of the meshes too, and the particles' table gets the groups'. */
#define LUA_REGISTER_TABLE_VA    0x001393B0u /* thiscall (table's name, functions, how many) */
#define OBJECT_FUNCTIONS_REGISTER_VA 0x0010B660u  /* both: registers: the Lua state, the table's name */
#define EFFECT_FUNCTIONS_REGISTER_VA 0x0011B500u
#define SPAWN_SITE_NAME_PLACE_VA 0x00258C94u /* -> "spawnsite" */
#define PARTICLE_NAME_PLACE_VA   0x00258D1Cu /* -> "particle" */
typedef struct { uint32_t name, function, unknown_0x08; } ScriptFunction;
typedef struct { uint32_t functions_va, count; } ScriptFunctionTable;                 /* ScriptFunction[] */
_Static_assert(sizeof(ScriptFunction) == 0x0C, "ScriptFunction size");
static const ScriptFunctionTable k_object_functions   = { 0x00235AF0u, 30 };
static const ScriptFunctionTable k_music_functions    = { 0x002362B0u, 6 };
static const ScriptFunctionTable k_weapon_event_functions = { 0x00236330u, 2 };
static const ScriptFunctionTable k_spawn_site_functions   = { 0x002363A4u, 2 };
static const ScriptFunctionTable k_weapon_functions   = { 0x0023642Cu, 3 };
static const ScriptFunctionTable k_mesh_functions     = { 0x002368E8u, 3 };
static const ScriptFunctionTable k_task_functions     = { 0x00236A60u, 6 };
static const ScriptFunctionTable k_particle_functions = { 0x00236DA0u, 9 };

static void script_functions_register(uint32_t lua, uint32_t table_name, const ScriptFunctionTable *table)
{
    const uint32_t args[3] = { table_name, table->functions_va, table->count };
    guest_thiscall(LUA_REGISTER_TABLE_VA, lua, 3, args);
}

static void object_functions_register(uint32_t lua, uint32_t name)       { script_functions_register(lua, name, &k_object_functions); }
static void music_functions_register(uint32_t lua, uint32_t name)        { script_functions_register(lua, name, &k_music_functions); }
static void weapon_event_functions_register(uint32_t lua, uint32_t name) { script_functions_register(lua, name, &k_weapon_event_functions); }
static void weapon_functions_register(uint32_t lua, uint32_t name)       { script_functions_register(lua, name, &k_weapon_functions); }
static void task_functions_register(uint32_t lua, uint32_t name)         { script_functions_register(lua, name, &k_task_functions); }
static void spawn_site_functions_register(uint32_t lua)
{
    script_functions_register(lua, GUEST_U32(SPAWN_SITE_NAME_PLACE_VA), &k_spawn_site_functions);
}

static void mesh_functions_register(uint32_t lua, uint32_t name)
{
    script_functions_register(lua, name, &k_mesh_functions);
    guest_call(OBJECT_FUNCTIONS_REGISTER_VA, lua, name, 0, NULL);
}

static void particle_functions_register(uint32_t lua)
{
    script_functions_register(lua, GUEST_U32(PARTICLE_NAME_PLACE_VA), &k_particle_functions);
    guest_call(EFFECT_FUNCTIONS_REGISTER_VA, lua, GUEST_U32(PARTICLE_NAME_PLACE_VA), 0, NULL);
}

/* The Lua state and mostly the table's name in registers, plain ret (one has both on the stack, ret 8); two
 * end in a tail jump; no caller reads a result. Lua's tables grow: classes_writes_decline. */
void classes_glue_object_functions_register(void)
{
    object_functions_register(g_ecx, g_edx);
    guest_return(0);
}

void classes_glue_music_functions_register(void)
{
    music_functions_register(g_ecx, g_edx);
    guest_return(0);
}

void classes_glue_weapon_event_functions_register(void)
{
    weapon_event_functions_register(guest_arg(0), guest_arg(1));
    guest_return(8);
}

void classes_glue_spawn_site_functions_register(void)
{
    spawn_site_functions_register(g_ecx);
    guest_return(0);
}

void classes_glue_weapon_functions_register(void)
{
    weapon_functions_register(g_ecx, g_edx);
    guest_return(0);
}

void classes_glue_task_functions_register(void)
{
    task_functions_register(g_ecx, g_edx);
    guest_return(0);
}

void classes_glue_mesh_functions_register(void)
{
    mesh_functions_register(g_ecx, g_edx);
    guest_return(0);
}

void classes_glue_particle_functions_register(void)
{
    particle_functions_register(g_ecx);
    guest_return(0);
}

/* 0x0005C910: the deleting destructor of the class with the vtable 0x002361B8 (and of one that adds nothing to
 * destroy, 0x0022A6C0). */
#define CLASS_2361B8_DESTROY_VA   0x00113620u    /* thiscall () */

static uint32_t class_2361b8_delete(uint32_t self, uint32_t flags)
{
    guest_thiscall(CLASS_2361B8_DESTROY_VA, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

/* thiscall (delete flags), ret 4, one saved register; the object is the result. It deletes an object it
 * owns: classes_writes_decline. */
void classes_glue_class_2361b8_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = class_2361b8_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}


/* 0x000665F0, 0x00068B50, 0x0007BF60, 0x00081490, 0x000838F0: five more deleting destructors: destroy the
 * object, then free it if asked. */
#define OBJECT_PAIR_TABLE_DESTROY_VA 0x000662B0u  /* all five: thiscall () */
#define CLASS_22AFA4_DESTROY_VA      0x00068220u
#define CLASS_229838_DESTROY_VA      0x0004BF30u
#define LISTENER_WITH_LIST_END_VA    0x00081380u
#define OWNER_OF_PARTS_END_VA        0x00083870u
#define VTABLE_22C738                0x0022C738u  /* a class built on 0x00229838, with nothing of its own to destroy */

static uint32_t destroy_and_free(uint32_t destroy_va, uint32_t self, uint32_t flags)
{
    guest_thiscall(destroy_va, self, 0, NULL);
    return memory_finish_delete(self, flags);
}

static uint32_t object_pair_table_delete(uint32_t self, uint32_t flags) { return destroy_and_free(OBJECT_PAIR_TABLE_DESTROY_VA, self, flags); }
static uint32_t class_22afa4_delete(uint32_t self, uint32_t flags) { return destroy_and_free(CLASS_22AFA4_DESTROY_VA, self, flags); }
static uint32_t listener_with_list_delete(uint32_t self, uint32_t flags) { return destroy_and_free(LISTENER_WITH_LIST_END_VA, self, flags); }
static uint32_t owner_of_parts_delete(uint32_t self, uint32_t flags) { return destroy_and_free(OWNER_OF_PARTS_END_VA, self, flags); }
static uint32_t class_22c738_delete(uint32_t self, uint32_t flags)
{
    GUEST_U32(self) = VTABLE_22C738;
    return destroy_and_free(CLASS_229838_DESTROY_VA, self, flags);
}

/* All five: thiscall, one stack argument (the delete flags), ret 4, one saved register; the object. As for
 * the destructors: classes_writes_decline. */
void classes_glue_object_pair_table_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = object_pair_table_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}
void classes_glue_class_22afa4_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = class_22afa4_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}
void classes_glue_class_22c738_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = class_22c738_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x0010D4A0, 0x0011C820: two more deleting destructors: a stand-in for a body (0x00124EE0 destroys it), and
 * what 0x0011C6F0, below, makes. */
#define VTABLE_235CA8              0x00235CA8u
#define VTABLE_236AB8              0x00236AB8u
#define STAND_IN_DESTROY_VA        0x00124EE0u   /* both: thiscall () */
#define CLASS_235D8C_DESTROY_VA    0x0010D710u
#define CLASS_235D8C_CONSTRUCT_VA  0x0010D690u   /* thiscall (owner, how many) */

static uint32_t class_235ca8_delete(uint32_t self, uint32_t flags)
{
    GUEST_U32(self) = VTABLE_235CA8;
    return destroy_and_free(STAND_IN_DESTROY_VA, self, flags);
}

static uint32_t class_236ab8_delete(uint32_t self, uint32_t flags)
{
    GUEST_U32(self) = VTABLE_236AB8;
    return destroy_and_free(CLASS_235D8C_DESTROY_VA, self, flags);
}

/* both: thiscall (delete flags), ret 4, one saved register; the object. The first deletes what it owns:
 * classes_writes_decline. */
void classes_glue_class_235ca8_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = class_235ca8_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_class_236ab8_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = class_236ab8_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* the vtable, and the free when it is asked for */
int classes_writes_class_236ab8_delete(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, g_ecx, sizeof(uint32_t));
    return guest_arg(0) & 1u ? memory_free_writes(out, max, n, g_ecx) : n;
}

/* 0x0011C6F0: construct the class with the vtable 0x00236AB8 on the 0x00235D8C one, for the prop that owns it
 * (0x001061D0: with 0.1 and 8). */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x14]; uint32_t unknown_0x18; } Class236AB8;      /* +0x18  a float */
_Static_assert(sizeof(Class236AB8) == 0x1C, "Class236AB8 layout");

static void class_236ab8_construct(uint32_t self, uint32_t owner, uint32_t value, uint32_t how_many)
{
    const uint32_t base[2] = { owner, how_many };
    guest_thiscall(CLASS_235D8C_CONSTRUCT_VA, self, 2, base);
    GUEST(Class236AB8, self)->vtable = VTABLE_236AB8;
    GUEST(Class236AB8, self)->unknown_0x18 = value;
}

/* thiscall (owner, value, how many); ret 12; one saved register; eax = the object. The base asks the owner
 * something: classes_writes_decline. */
void classes_glue_class_236ab8_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, owner = guest_arg(0), value = guest_arg(1), how_many = guest_arg(2);
    g_esp = entry - 4u;
    class_236ab8_construct(self, owner, value, how_many);
    g_esp = entry;
    g_eax = self;
    guest_return(12);
}
void classes_glue_listener_with_list_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = listener_with_list_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}
void classes_glue_owner_of_parts_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = owner_of_parts_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x000764C0, 0x00089720, 0x0008DB10, 0x00092120: the deleting destructors (slot +0x00) of four of the level's
 * keepers: the polled objects (vtable 0x0022C26C), the power-ups (0x0022E970), the characters (0x0022EE00) and
 * one that keeps records of 24 bytes and an object it owns (0x0022F014; what they are is not known). And
 * 0x0007B150 (slot +0x08 of the vtable 0x0022C5D4): the same for the part a character has while something acts on him. */
#define POLLED_SET_DESTRUCT_VA      0x00076240u  /* all: thiscall () */
#define POWERUP_KEEPER_DESTRUCT_VA  0x000894E0u
#define CHARACTER_GROUP_DESTRUCT_VA 0x0008D880u
#define CLASS_22EFF0_DESTRUCT_VA    0x00092060u  /* not readable yet */
#define ACTING_PART_LEAVE_VA        0x0007A810u  /* acting_part_end */
#define VTABLE_OF_ACTING_PART       0x0022C5D4u
#define CLASS_235D8C_LEAVE_VA       0x0010D710u  /* class_235d8c_destroy: the base class */

static uint32_t polled_set_delete(uint32_t self, uint32_t flags) { return destroy_and_free(POLLED_SET_DESTRUCT_VA, self, flags); }
static uint32_t powerup_keeper_delete(uint32_t self, uint32_t flags) { return destroy_and_free(POWERUP_KEEPER_DESTRUCT_VA, self, flags); }
static uint32_t character_group_delete(uint32_t self, uint32_t flags) { return destroy_and_free(CHARACTER_GROUP_DESTRUCT_VA, self, flags); }
static uint32_t class_22eff0_delete(uint32_t self, uint32_t flags) { return destroy_and_free(CLASS_22EFF0_DESTRUCT_VA, self, flags); }
static uint32_t acting_part_delete(uint32_t self, uint32_t flags)
{
    GUEST_U32(self) = VTABLE_OF_ACTING_PART;
    guest_thiscall(ACTING_PART_LEAVE_VA, self, 0, NULL);
    return destroy_and_free(CLASS_235D8C_LEAVE_VA, self, flags);
}

/* All five: thiscall, one stack argument (the delete flags), ret 4, one saved register; the object. As for
 * the destructors: classes_writes_decline. */
void classes_glue_polled_set_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = polled_set_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}
void classes_glue_powerup_keeper_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = powerup_keeper_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}
void classes_glue_character_group_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = character_group_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}
void classes_glue_class_22eff0_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = class_22eff0_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}
void classes_glue_acting_part_delete(void)
{
    const uint32_t entry = g_esp, self = g_ecx, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = acting_part_delete(self, flags);
    g_esp = entry;
    guest_return(4);
}

/* 0x00063970: learn the vtables of three classes by making an object of each and deleting it. Without
 * memory it reads through address 0 (kept). */
#define SAMPLE_2302D0_CONSTRUCT_VA 0x000A9E60u   /* all three: thiscall () -> the object */
#define SAMPLE_22AF08_CONSTRUCT_VA 0x000AA720u
#define SAMPLE_230340_CONSTRUCT_VA 0x000AB2E0u
enum { SAMPLE_2302D0_BYTES = 0x40, SAMPLE_22AF08_BYTES = 0x54, SAMPLE_230340_BYTES = 0x5C };
typedef struct { uint32_t of_22af08, of_230340, of_2302d0; } SampledVtables;

static void class_vtable_sample(uint32_t *vtable_out, uint32_t bytes, uint32_t construct_va)
{
    const uint32_t and_free = DELETE_FREES_OBJECT;
    uint32_t object = object_allocate(0, bytes);
    if (object)
        object = guest_thiscall(construct_va, object, 0, NULL);
    const uint32_t vtable = GUEST_U32(object);
    *vtable_out = vtable;
    guest_thiscall(GUEST_U32(vtable), object, 1, &and_free);      /* the first slot: the deleting destructor */
}

static void class_vtables_sample(SampledVtables *out)
{
    class_vtable_sample(&out->of_2302d0, SAMPLE_2302D0_BYTES, SAMPLE_2302D0_CONSTRUCT_VA);
    class_vtable_sample(&out->of_22af08, SAMPLE_22AF08_BYTES, SAMPLE_22AF08_CONSTRUCT_VA);
    class_vtable_sample(&out->of_230340, SAMPLE_230340_BYTES, SAMPLE_230340_CONSTRUCT_VA);
}

/* one argument (three words to fill), ret 4 (the last destructor's own, by a tail jump: its flag is left in
 * the argument's slot); one saved register. The caller reads no result. Three objects come and go:
 * classes_writes_decline. */
void classes_glue_class_vtables_sample(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    g_esp = entry - 4u;
    class_vtables_sample(GUEST(SampledVtables, out));
    GUEST_U32(entry + 4u) = DELETE_FREES_OBJECT;
    g_esp = entry;
    guest_return(4);
}

/* 0x00066610: copy an object of the class with the vtable at 0x0022AE78: all but the vtable. */
#define VTABLE_22AE78 0x0022AE78u
typedef struct {
    uint32_t vtable;
    uint32_t field_0x04[9];
    uint16_t field_0x28, field_0x2A;
    uint32_t field_0x2C[4];
} Class22AE78;
_Static_assert(offsetof(Class22AE78, field_0x28) == 0x28, "Class22AE78 layout");
_Static_assert(sizeof(Class22AE78) == 0x3C, "Class22AE78 size");

static void class_22ae78_copy(Class22AE78 *to, const Class22AE78 *from)
{
    *to = *from;
    to->vtable = VTABLE_22AE78;
}

/* thiscall, one argument, ret 4; the object */
void classes_glue_class_22ae78_copy(void)
{
    class_22ae78_copy(GUEST(Class22AE78, g_ecx), GUEST(const Class22AE78, guest_arg(0)));
    g_eax = g_ecx;
    guest_return(4);
}

int classes_writes_class_22ae78_copy(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(Class22AE78));
}

/* 0x0006BCE0: at the end of a game: destroy the object at 0x00248A10 and the marked things, and then the
 * object kept at 0x0024883C, which is static storage and not freed. */
#define END_OBJECT_248A10_VA   0x00070DD0u   /* () */
#define END_MARKED_THINGS_VA   0x0006D330u   /* () */
#define GLOBAL_24883C_VA       0x0024883Cu

static void game_objects_end(void)
{
    guest_thiscall(END_OBJECT_248A10_VA, 0, 0, NULL);
    guest_thiscall(END_MARKED_THINGS_VA, 0, 0, NULL);
    global_object_destroy(GUEST_U32(GLOBAL_24883C_VA), 0);
}

/* no arguments, plain ret, no saved registers; the caller reads no result. classes_writes_decline. */
void classes_glue_game_objects_end(void)
{
    game_objects_end();
    guest_return(0);
}

/* 0x0008C2B0: the destructor of the class with the vtable at 0x0022ECD8 (and four interfaces): take it off
 * a list, give up the four things it holds, and then the part of the class below. */
#define VTABLE_22ECD8            0x0022ECD8u
#define VTABLES_22ECD8_INNER     { 0x0022D480u, 0x00225C90u, 0x0022C8A0u }
#define VTABLE_22EC78            0x0022EC78u
#define VTABLE_226648            0x00226648u
#define LISTED_22ECD8_VA         0x00265C90u   /* -> the two lists of 0x0008DA50 */
#define LISTS_REMOVE_VA          0x0008DA50u   /* thiscall (object) */
#define HELD_10C_RELEASE_VA      0x00105BA0u   /* thiscall () */
#define HELD_ARRAY_CLEAR_VA      0x00094D00u   /* thiscall () on the array */
#define CLASS_2358C8_DESTROY_VA  0x00106B80u   /* thiscall (): the class below */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x0C];
    uint32_t inner[3];           /* +0x10  vtables */
    uint8_t  unknown_0x1C[0xA0];
    uint32_t vtable_0xBC, vtable_0xC0;
    uint8_t  unknown_0xC4[0x48];
    uint32_t held_0x10C;
    uint32_t held_0x110;
    uint8_t  unknown_0x114[0x28];
    uint32_t has_0x144;          /* +0x13C */
    uint8_t  unknown_0x140[4];
    uint32_t held_0x144;
    uint32_t array_0x148;        /* an array of 24-byte elements kept inside, its count first */
} Class22ECD8;
_Static_assert(offsetof(Class22ECD8, vtable_0xBC) == 0xBC, "Class22ECD8 layout");
_Static_assert(offsetof(Class22ECD8, held_0x10C) == 0x10C, "Class22ECD8 layout");
_Static_assert(offsetof(Class22ECD8, has_0x144) == 0x13C, "Class22ECD8 layout");
_Static_assert(offsetof(Class22ECD8, array_0x148) == 0x148, "Class22ECD8 layout");
typedef struct { uint32_t unknown_0x00[2], destroy, unknown_0x0C[13], stop; } HeldThing110Vtable;   /* +0x08 (flags), +0x40 (0, 0) */
_Static_assert(offsetof(HeldThing110Vtable, stop) == 0x40, "HeldThing110Vtable layout");

static void class_22ecd8_drop_0x110(Class22ECD8 *o)
{
    static const uint32_t and_free = DELETE_FREES_OBJECT, zeros[2] = { 0, 0 };
    if (!o->held_0x110)
        return;
    guest_thiscall(GUEST(const HeldThing110Vtable, GUEST_U32(o->held_0x110))->stop, o->held_0x110, 2, zeros);
    if (o->held_0x110)           /* read again: stopping may have let it go */
        guest_thiscall(GUEST(const HeldThing110Vtable, GUEST_U32(o->held_0x110))->destroy, o->held_0x110, 1, &and_free);
    o->held_0x110 = 0;
}

static void class_22ecd8_destroy(Class22ECD8 *o, uint32_t self)
{
    static const uint32_t inner[3] = VTABLES_22ECD8_INNER, and_free = DELETE_FREES_OBJECT;
    o->vtable = VTABLE_22ECD8;
    memcpy(o->inner, inner, sizeof inner);
    o->vtable_0xBC = VTABLE_22EC78;
    o->vtable_0xC0 = VTABLE_226648;
    guest_thiscall(LISTS_REMOVE_VA, GUEST_U32(LISTED_22ECD8_VA), 1, &self);
    if (o->held_0x10C)
        guest_thiscall(HELD_10C_RELEASE_VA, self, 0, NULL);
    class_22ecd8_drop_0x110(o);
    if (o->has_0x144 && o->held_0x144)
        guest_thiscall(GUEST_U32(GUEST_U32(o->held_0x144)), o->held_0x144, 1, &and_free);   /* its first slot */
    o->has_0x144 = 0;
    o->held_0x144 = 0;
    guest_thiscall(HELD_ARRAY_CLEAR_VA, self + (uint32_t)offsetof(Class22ECD8, array_0x148), 0, NULL);
    guest_thiscall(CLASS_2358C8_DESTROY_VA, self, 0, NULL);
}

/* thiscall, plain ret (the last call's, by a tail jump), one saved register; the two deleting destructors
 * that call it read no result. classes_writes_decline. */
void classes_glue_class_22ecd8_destroy(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 4u;
    class_22ecd8_destroy(GUEST(Class22ECD8, self), self);
    g_esp = entry;
    guest_return(0);
}

/* ---- objects that use states of the maker at *0x00250EF8, and the pose of a skinned model ---- */
#define USED_OBJECT_MAKER_VA    0x00250EF8u  /* -> the object maker (resources.c) */
#define USED_OBJECT_ADD_VA      0x000E37E0u  /* thiscall (object) -> the object, with one use more */
#define USED_OBJECT_DROP_VA     0x000E35F0u  /* thiscall (object): one use less, the last destroys it */
#define USED_ALLOCATE_VA        0x0006B6F0u  /* cdecl (bytes) */
#define USED_FREE_VA            0x0006B710u  /* cdecl (block) */
#define COPY_CONSTRUCT_BASE_VA  0x000F2630u  /* thiscall (from): the class Class234E24 */
typedef struct { uint32_t objects; int32_t count; } UsedObjects;

static uint32_t used_allocate(uint32_t bytes) { return guest_thiscall(USED_ALLOCATE_VA, 0, 1, &bytes); }
static void used_free(uint32_t block) { guest_thiscall(USED_FREE_VA, 0, 1, &block); }
static uint32_t used_object_add(uint32_t object)
{
    return guest_thiscall(USED_OBJECT_ADD_VA, GUEST_U32(USED_OBJECT_MAKER_VA), 1, &object);
}
static void used_object_drop(uint32_t object)
{
    guest_thiscall(USED_OBJECT_DROP_VA, GUEST_U32(USED_OBJECT_MAKER_VA), 1, &object);
}

/* A list of its own of the objects another list names, each used once more. `end`: how many to go through, read
 * again after each (the list's own count, or the other's). */
static void used_objects_take(UsedObjects *list, int32_t count, const uint32_t *from_va, const int32_t *end)
{
    list->objects = used_allocate((uint32_t)count * (uint32_t)sizeof(uint32_t));
    list->count = count;
    for (int32_t i = 0; i < *end; i++) {
        uint32_t *place = &GUEST(uint32_t, list->objects)[i];
        *place = used_object_add(GUEST(const uint32_t, *from_va)[i]);
    }
}

/* The end of such a list: every object loses a use, and the list is freed. */
static void used_objects_drop(UsedObjects *list)
{
    for (int32_t i = 0; i < list->count; i++)
        used_object_drop(GUEST(const uint32_t, list->objects)[i]);
    if (list->objects)
        used_free(list->objects);
    list->objects = 0;
    list->count = 0;
}

/* The state of one drawn copy of a mesh of several parts (vtable 0x002347E8): the states its parts are drawn with. */
#define PARTS_STATE_VTABLE 0x002347E8u
typedef struct { Class234E24 base; UsedObjects states; } PartsState;                       /* +0x40 */
_Static_assert(offsetof(PartsState, states) == 0x40, "PartsState layout");
typedef struct { uint8_t unknown_0x00[8]; uint32_t states; uint32_t count; } PartsResource;                /* +0x08 */

/* 0x000E68B0: its copy constructor. */
static void parts_state_construct_copy(uint32_t self, uint32_t from_va)
{
    PartsState *state = GUEST(PartsState, self);
    const PartsState *from = GUEST(const PartsState, from_va);
    guest_thiscall(COPY_CONSTRUCT_BASE_VA, self, 1, &from_va);
    state->base.vtable = PARTS_STATE_VTABLE;
    state->states.objects = 0;
    state->states.count = 0;
    used_objects_take(&state->states, from->states.count, &from->states.objects, &from->states.count);
}

/* thiscall (from); ret 4; four saved registers; eax = the object. The first use of a state makes a record of
 * it, by its own method: classes_writes_decline, as all that follow here. */
void classes_glue_parts_state_construct_copy(void)
{
    const uint32_t entry = g_esp, self = g_ecx, from = guest_arg(0);
    g_esp = entry - 16u;
    parts_state_construct_copy(self, from);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* 0x000E6990 (slot +0x04 of that vtable): load it: the states its resource names. */
static void parts_state_load(PartsState *state, const PartsResource *from)
{
    used_objects_take(&state->states, (int32_t)from->count, &from->states, &state->states.count);
}

/* thiscall (resource); ret 4; four saved registers; those who call the slot (0x000E3500, 0x000E3540) use no
 * result */
void classes_glue_parts_state_load(void)
{
    const uint32_t entry = g_esp, from = guest_arg(0);
    g_esp = entry - 16u;
    parts_state_load(GUEST(PartsState, g_ecx), GUEST(const PartsResource, from));
    g_esp = entry;
    guest_return(4);
}

/* 0x000E6930: its destructor. */
static void parts_state_destroy(PartsState *state)
{
    state->base.vtable = PARTS_STATE_VTABLE;
    used_objects_drop(&state->states);
    state->base.vtable = VTABLE_23407C;
}

/* thiscall, plain ret; two saved registers; the deleting destructor (0x000E6A70) reads no result */
void classes_glue_parts_state_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    parts_state_destroy(GUEST(PartsState, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* The state of one drawn copy of a skinned model (vtable 0x002342D8): its bones as a tree of scene nodes, their
 * matrices, and the states its parts are drawn with. */
#define SKIN_POSE_VTABLE        0x002342D8u
#define NODE_CONSTRUCT_VA       0x000E2300u  /* thiscall () */
#define NODE_CONSTRUCT_COPY_VA  0x000E23C0u  /* thiscall (from) */
#define NODE_CONSTRUCT_FROM_VA  0x000E2470u  /* thiscall (SkinNodeRecord) */
#define NODE_TREE_UPDATE_VA     0x000E2630u  /* thiscall on the root: every node's place in the world */
#define NODE_TREE_LINK_VA       0x000E2680u  /* thiscall on the root */
#define POSE_MATRICES_VA        0x000E1900u  /* thiscall (copies) */
#define POSE_REFRESH_VA         0x000F2420u  /* thiscall () */
#define MODEL_SLOTS_VA          0x002745B4u
#define MODEL_SLOT_SET_VA       0x000CE680u  /* thiscall (name, state): what is known of the model */
#define NODE_NOT_FOUND          (-1)

/* A bone. The four links are to nodes of the same pose. */
typedef struct {
    uint32_t vtable, name;
    uint32_t parent;             /* +0x08 */
    uint32_t link_0x0C, link_0x10, link_0x14;
    uint8_t  unknown_0x18[0xF0 - 0x18];
} SkinNode;
_Static_assert(sizeof(SkinNode) == 0xF0, "SkinNode size");
typedef struct { uint32_t count, unknown_0x04[3]; } SkinNodesHead;                         /* before the nodes */
typedef struct { uint32_t unknown_0x00, name, parent, link_0x0C, link_0x10; uint8_t unknown_0x14[0x24]; } SkinNodeRecord;
_Static_assert(sizeof(SkinNodeRecord) == 0x38, "SkinNodeRecord size");
typedef struct { uint32_t first; uint32_t second; } SkinPair;
typedef struct { uint32_t block, size; } SkinBlock;

typedef struct {
    Class234E24 base;
    uint32_t    turn;            /* +0x40  which copy of the matrices is current */
    int32_t     copies;          /* +0x44 */
    uint16_t    node_count;      /* +0x48 */
    uint16_t    unknown_0x4A;
    uint32_t    nodes;           /* +0x4C  SkinNode[], after a SkinNodesHead */
    uint32_t    root;            /* +0x50  the last node with no parent */
    uint32_t    matrices[2];     /* +0x54 */
    uint32_t    model;           /* +0x5C  what 0x000CE680 answers */
    int16_t     pair_count;      /* +0x60 */
    uint16_t    unknown_0x62;
    uint32_t    pairs;           /* +0x64  SkinPair[]; what they are is not known */
    SkinBlock   block_0x68, block_0x70, block_0x78;
    uint32_t    field_0x80;
    UsedObjects states;          /* +0x84 */
} SkinPose;
_Static_assert(offsetof(SkinPose, node_count) == 0x48, "SkinPose layout");
_Static_assert(offsetof(SkinPose, matrices) == 0x54, "SkinPose layout");
_Static_assert(offsetof(SkinPose, pairs) == 0x64, "SkinPose layout");
_Static_assert(offsetof(SkinPose, states) == 0x84, "SkinPose layout");
_Static_assert(sizeof(SkinPose) == SKIN_STATE_BYTES, "SkinPose size");

typedef struct {
    uint8_t   unknown_0x00[8];
    uint32_t  nodes;             /* +0x08  SkinNodeRecord[] */
    uint16_t  node_count;        /* +0x0C */
    uint16_t  unknown_0x0E;
    SkinBlock block_0x68, block_0x70, block_0x78;                /* +0x10, +0x18, +0x20 */
    uint32_t  pairs;             /* +0x28 */
    int16_t   pair_count;        /* +0x2C */
    uint16_t  unknown_0x2E;
    uint32_t  states;            /* +0x30 */
    int32_t   state_count;       /* +0x34 */
    uint32_t  field_0x80;        /* +0x38 */
} SkinPoseResource;
_Static_assert(offsetof(SkinPoseResource, block_0x78) == 0x20, "SkinPoseResource layout");
_Static_assert(offsetof(SkinPoseResource, field_0x80) == 0x38, "SkinPoseResource layout");

/* So many nodes, constructed empty; 0 when there is no memory. */
static uint32_t skin_nodes_make(uint32_t count)
{
    const uint32_t block = used_allocate(count * (uint32_t)sizeof(SkinNode) + (uint32_t)sizeof(SkinNodesHead));
    if (!block)
        return 0;
    const uint32_t nodes = block + (uint32_t)sizeof(SkinNodesHead);
    GUEST(SkinNodesHead, block)->count = count;
    for (uint32_t i = 0; i < count; i++)
        guest_thiscall(NODE_CONSTRUCT_VA, nodes + i * (uint32_t)sizeof(SkinNode), 0, NULL);
    return nodes;
}

static uint32_t skin_node_va(const SkinPose *pose, int32_t i) { return pose->nodes + (uint32_t)i * (uint32_t)sizeof(SkinNode); }

static int32_t skin_node_find(const SkinPose *pose, uint32_t name)
{
    for (int32_t i = 0; i < pose->node_count; i++)
        if (GUEST(const SkinNode, pose->nodes)[i].name == name)
            return i;
    return NODE_NOT_FOUND;
}

/* One link of a copied node: the node of this pose with the name of the other's. A name that is not there
 * would give the place before the first node (kept). */
static void skin_link_copy(const SkinPose *pose, uint32_t *link, uint32_t other)
{
    if (other)
        *link = skin_node_va(pose, skin_node_find(pose, GUEST(const SkinNode, other)->name));
}

/* One link of a loaded node, by name; a name that is not there leaves it as it was. */
static void skin_link_load(const SkinPose *pose, uint32_t *link, uint32_t name)
{
    const int32_t found = skin_node_find(pose, name);
    if (found != NODE_NOT_FOUND)
        *link = skin_node_va(pose, found);
}

static void skin_nodes_copy(SkinPose *pose, const SkinPose *from)
{
    for (int32_t i = 0; i < pose->node_count; i++) {
        const uint32_t node = skin_node_va(pose, i), other = skin_node_va(from, i);
        if (node)
            guest_thiscall(NODE_CONSTRUCT_COPY_VA, node, 1, &other);
    }
    for (int32_t i = 0; i < pose->node_count; i++) {
        const SkinNode *other = &GUEST(const SkinNode, from->nodes)[i];
        SkinNode *node = GUEST(SkinNode, skin_node_va(pose, i));
        skin_link_copy(pose, &node->parent, other->parent);
        skin_link_copy(pose, &node->link_0x10, other->link_0x10);
        skin_link_copy(pose, &node->link_0x0C, other->link_0x0C);
        skin_link_copy(pose, &node->link_0x14, other->link_0x14);
        if (!node->parent)
            pose->root = skin_node_va(pose, i);
    }
}

static void skin_nodes_load(SkinPose *pose, const SkinPoseResource *from)
{
    for (int32_t i = 0; i < pose->node_count; i++) {
        const uint32_t node = skin_node_va(pose, i), record = from->nodes + (uint32_t)i * (uint32_t)sizeof(SkinNodeRecord);
        if (node)
            guest_thiscall(NODE_CONSTRUCT_FROM_VA, node, 1, &record);
    }
    pose->root = 0;
    for (int32_t i = 0; i < pose->node_count; i++) {
        const SkinNodeRecord *record = &GUEST(const SkinNodeRecord, from->nodes)[i];
        SkinNode *node = GUEST(SkinNode, skin_node_va(pose, i));
        skin_link_load(pose, &node->parent, record->parent);
        skin_link_load(pose, &node->link_0x10, record->link_0x10);
        skin_link_load(pose, &node->link_0x0C, record->link_0x0C);
        if (!node->parent)
            pose->root = skin_node_va(pose, i);
    }
}

/* `with_second`: whether the second word of a pair is taken too, or starts at 0. */
static void skin_pairs_take(SkinPose *pose, uint32_t pairs, int16_t count, bool with_second)
{
    pose->pair_count = count;
    if (!count)
        return;
    pose->pairs = used_allocate((uint32_t)(int32_t)count * (uint32_t)sizeof(SkinPair));
    for (int32_t i = 0; i < pose->pair_count; i++) {
        SkinPair pair = GUEST(const SkinPair, pairs)[i];
        if (!with_second)
            pair.second = 0;
        GUEST(SkinPair, pose->pairs)[i] = pair;
    }
}

/* The block is the other's from now on: nobody copies it. */
static void skin_block_take(SkinBlock *mine, const SkinBlock *other)
{
    if (mine->block)
        used_free(mine->block);
    mine->block = 0;
    mine->size = 0;
    mine->size = other->size;
    mine->block = other->block;
}

static void skin_blocks_take(SkinPose *pose, const SkinBlock *at_0x68, const SkinBlock *at_0x70, const SkinBlock *at_0x78)
{
    skin_block_take(&pose->block_0x68, at_0x68);
    skin_block_take(&pose->block_0x78, at_0x78);
    skin_block_take(&pose->block_0x70, at_0x70);
}

/* 0x000E1C60: its copy constructor. */
static void skin_pose_construct_copy(uint32_t self, uint32_t from_va)
{
    SkinPose *pose = GUEST(SkinPose, self);
    const SkinPose *from = GUEST(const SkinPose, from_va);

    guest_thiscall(COPY_CONSTRUCT_BASE_VA, self, 1, &from_va);
    pose->base.vtable = SKIN_POSE_VTABLE;
    pose->copies = 0;
    pose->root = 0;
    pose->pairs = 0;
    memset(&pose->block_0x68, 0, sizeof(SkinPose) - offsetof(SkinPose, block_0x68));
    pose->node_count = from->node_count;
    pose->nodes = skin_nodes_make(from->node_count);
    skin_nodes_copy(pose, from);
    skin_pairs_take(pose, from->pairs, from->pair_count, true);
    const uint32_t copies = (uint32_t)from->copies;
    guest_thiscall(POSE_MATRICES_VA, self, 1, &copies);
    pose->model = from->model;
    guest_thiscall(NODE_TREE_UPDATE_VA, pose->root, 0, NULL);
    pose->turn = 0;
    guest_thiscall(POSE_REFRESH_VA, self, 0, NULL);
    skin_blocks_take(pose, &from->block_0x68, &from->block_0x70, &from->block_0x78);
    pose->field_0x80 = from->field_0x80;
    used_objects_take(&pose->states, from->states.count, &from->states.objects, &from->states.count);
}

/* thiscall (from); ret 4; three locals and four saved registers; eax = the object */
void classes_glue_skin_pose_construct_copy(void)
{
    const uint32_t entry = g_esp, self = g_ecx, from = guest_arg(0);
    g_esp = entry - 0x1Cu;
    skin_pose_construct_copy(self, from);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* 0x000E1FC0 (slot +0x04 of that vtable): load it from its resource. */
static void skin_pose_load(uint32_t self, const SkinPoseResource *from)
{
    SkinPose *pose = GUEST(SkinPose, self);

    used_objects_take(&pose->states, from->state_count, &from->states, &pose->states.count);
    skin_pairs_take(pose, from->pairs, from->pair_count, false);
    skin_blocks_take(pose, &from->block_0x68, &from->block_0x70, &from->block_0x78);
    const uint32_t known[2] = { pose->base.id, self };
    pose->field_0x80 = from->field_0x80;
    pose->model = guest_thiscall(MODEL_SLOT_SET_VA, GUEST_U32(MODEL_SLOTS_VA), 2, known);
    pose->node_count = from->node_count;
    pose->nodes = skin_nodes_make(from->node_count);
    skin_nodes_load(pose, from);
    guest_thiscall(NODE_TREE_LINK_VA, pose->root, 0, NULL);
    guest_thiscall(NODE_TREE_UPDATE_VA, pose->root, 0, NULL);
    pose->turn = 0;
    guest_thiscall(POSE_REFRESH_VA, self, 0, NULL);
}

/* thiscall (resource); ret 4; four locals and four saved registers; no result, as parts_state_load */
void classes_glue_skin_pose_load(void)
{
    const uint32_t entry = g_esp, from = guest_arg(0);
    g_esp = entry - 0x20u;
    skin_pose_load(g_ecx, GUEST(const SkinPoseResource, from));
    g_esp = entry;
    guest_return(4);
}

/* 0x000E1BD0 (slot +0x14 of that vtable): change every state for the one another list has in its place. There
 * is no test that this list is as long (kept). */
static void skin_pose_change_states(SkinPose *pose, const UsedObjects *others)
{
    for (int32_t i = 0; i < others->count; i++) {
        used_object_drop(GUEST(const uint32_t, pose->states.objects)[i]);
        const uint32_t other = GUEST(const uint32_t, others->objects)[i];
        uint32_t *place = &GUEST(uint32_t, pose->states.objects)[i];
        *place = used_object_add(other);
    }
}

/* thiscall (the other list); ret 4; four saved registers; a virtual method with no result: the base's
 * (0x000C7E80) is only a ret 4 */
void classes_glue_skin_pose_change_states(void)
{
    const uint32_t entry = g_esp, others = guest_arg(0);
    g_esp = entry - 16u;
    skin_pose_change_states(GUEST(SkinPose, g_ecx), GUEST(const UsedObjects, others));
    g_esp = entry;
    guest_return(4);
}

/* 0x000E19C0: its destructor. The nodes go through the first one's own destructor, which destroys them all; a
 * block of no nodes is only freed. */
enum { SKIN_NODES_DELETE_ALL = 3 };
typedef struct { uint32_t destroy; } SkinNodeClass;                                        /* +0x00  (how) */
static void skin_pose_destroy(SkinPose *pose)
{
    static const uint32_t all = SKIN_NODES_DELETE_ALL;
    pose->base.vtable = SKIN_POSE_VTABLE;
    used_objects_drop(&pose->states);
    for (int32_t i = 0; i < pose->copies; i++)
        used_free(pose->matrices[i]);
    const uint32_t nodes = pose->nodes, head = nodes - (uint32_t)sizeof(SkinNodesHead);
    if (nodes && GUEST(const SkinNodesHead, head)->count)
        guest_thiscall(GUEST(const SkinNodeClass, GUEST_U32(nodes))->destroy, nodes, 1, &all);
    else if (nodes)
        used_free(head);
    if (pose->pair_count)
        used_free(pose->pairs);
    pose->base.vtable = VTABLE_23407C;
}

/* thiscall, plain ret; up to three saved registers; the deleting destructor (0x000E1C40) reads no result */
void classes_glue_skin_pose_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    skin_pose_destroy(GUEST(SkinPose, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x000E1B50: the state one part of the model is drawn with. `own`: this pose is about to change it, so a state
 * others use too is first copied and the copy put in its place. A state marked as nobody else's, or none, is
 * answered as it is. */
#define USED_OBJECT_COPY_VA    0x000E3650u   /* thiscall (object) -> a copy, used once */
enum { STATE_NEVER_COPIED = 0x200000 };
typedef struct { uint8_t unknown_0x00[0x7C]; uint32_t flags; } PartStateFlags;             /* +0x7C */
_Static_assert(offsetof(PartStateFlags, flags) == 0x7C, "PartStateFlags layout");

static uint32_t skin_pose_part_state(SkinPose *pose, uint32_t part, bool own)
{
    const uint32_t state = GUEST(const uint32_t, pose->states.objects)[part];
    if (own && state && !(GUEST(const PartStateFlags, state)->flags & STATE_NEVER_COPIED)) {
        const uint32_t copy = guest_thiscall(USED_OBJECT_COPY_VA, GUEST_U32(USED_OBJECT_MAKER_VA), 1, &state);
        used_object_drop(GUEST(const uint32_t, pose->states.objects)[part]);
        GUEST(uint32_t, pose->states.objects)[part] = copy;
    }
    return GUEST(const uint32_t, pose->states.objects)[part];
}

/* thiscall (part, own: a byte); ret 8; up to three saved registers; eax = the state */
void classes_glue_skin_pose_part_state(void)
{
    const uint32_t entry = g_esp, part = guest_arg(0);
    const bool own = (guest_arg(1) & 0xFFu) != 0;
    g_esp = entry - 12u;
    g_eax = skin_pose_part_state(GUEST(SkinPose, g_ecx), part, own);
    g_esp = entry;
    guest_return(8);
}

/* ---- models made from their resources: what each class adds to 0x000E7860, which loads the common part ---- */
#define MODEL_LOAD_BASE_VA    0x000E7860u    /* thiscall (resource): keeps it, and its levels of detail */
#define MODEL_DESTROY_BASE_VA 0x000E7830u    /* thiscall () */
#define PLANTS_LIST_VA        0x00258154u    /* -> a list the plants are on */
#define PLANTS_LIST_ADD_VA    0x000F35B0u    /* thiscall (entry) */
#define SWAY_RNG_VA           0x00278A58u    /* the generator */
#define RNG_UNIT_VA           0x000D42C0u    /* thiscall: 0 to 1, on the x87 */
#define SWAY_ANGLE_RANGE_VA   0x00234AB0u
#define SWAY_SPEED_RANGE_VA   0x00234AECu
#define SWAY_SPEED_LEAST_VA   0x0022993Cu
#define SWAY_SIZE_RANGE_VA    0x002279D4u
#define SWAY_SIZE_LEAST_VA    0x002262F8u
enum { MODEL_HAS_STATE = 0x08, MODEL_STANDS_STILL = 0x40 };

typedef struct {
    uint32_t vtable, name;
    uint8_t  unknown_0x08[0x0C];
    uint32_t resource;           /* +0x14 */
    uint8_t  flags;              /* +0x18 */
    uint8_t  unknown_0x19[3];
} LoadedModel;
_Static_assert(sizeof(LoadedModel) == 0x1C, "LoadedModel layout");

/* The resource, as the simple shapes use it: in front of its bounds the matrix that places them. */
typedef struct {
    uint32_t type, name;
    uint8_t  placed[0x3C];       /* +0x08 */
    float    centre[3], radius;  /* +0x44 */
    uint8_t  unknown_0x54[0x60];
    uint32_t own[1];             /* +0xB4  what the class adds; of any length */
} ModelResource;
_Static_assert(offsetof(ModelResource, centre) == 0x44, "ModelResource layout");
_Static_assert(offsetof(ModelResource, own) == 0xB4, "ModelResource layout");

/* The bounds of a model that has none in its resource, and the matrix that goes with them. */
static void model_bounds_place(uint32_t resource_va)
{
    const uint32_t sphere = resource_va + (uint32_t)offsetof(ModelResource, centre);
    guest_thiscall(SPHERE_MATRIX_SET_VA, resource_va + (uint32_t)offsetof(ModelResource, placed), 1, &sphere);
}

/* 0x000E4DB0 (slot +0x04 of the vtable 0x002346F0): a model described by ten words; its bounds are a unit
 * sphere at the origin. */
typedef struct { LoadedModel base; uint32_t words[10]; } TenWordModel;
static void ten_word_model_load(uint32_t self, uint32_t resource_va)
{
    TenWordModel *model = GUEST(TenWordModel, self);
    guest_thiscall(MODEL_LOAD_BASE_VA, self, 1, &resource_va);
    for (int i = 0; i < 10; i++)
        model->words[i] = GUEST(const ModelResource, resource_va)->own[i];
    ModelResource *kept = GUEST(ModelResource, model->base.resource);
    kept->centre[0] = 0.0f;
    kept->centre[1] = 0.0f;
    kept->centre[2] = 0.0f;
    kept->radius = GUEST(const float, GAME_FLOAT_1_VA)[0];
    model_bounds_place(model->base.resource);
}

/* 0x000E4F00 (slot +0x04 of the vtable 0x00234720): a lamp: five words, of which the last is how far it
 * reaches: that is its bounds, round the default point. */
typedef struct { LoadedModel base; uint32_t words[4]; float reach; } LampModel;             /* +0x2C */
_Static_assert(offsetof(LampModel, reach) == 0x2C, "LampModel layout");
static void lamp_model_load(uint32_t self, uint32_t resource_va)
{
    LampModel *lamp = GUEST(LampModel, self);
    const float *centre = GUEST(const float, DEFAULTS_278BEC_VA);
    guest_thiscall(MODEL_LOAD_BASE_VA, self, 1, &resource_va);
    const uint32_t *own = GUEST(const ModelResource, resource_va)->own;
    for (int i = 0; i < 4; i++)
        lamp->words[i] = own[i];
    memcpy(&lamp->reach, &own[4], sizeof lamp->reach);
    ModelResource *kept = GUEST(ModelResource, lamp->base.resource);
    for (int i = 0; i < 3; i++)
        kept->centre[i] = centre[i];
    kept->radius = lamp->reach;
    model_bounds_place(lamp->base.resource);
}

/* both: thiscall (resource); ret 4; two saved registers; no result, as parts_state_load. The common part
 * allocates and loads: classes_writes_decline. */
void classes_glue_ten_word_model_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    ten_word_model_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_lamp_model_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    lamp_model_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E7990 (slot +0x04 of the vtable 0x0023408C, and called by 0x000F59E0): a model with one state of its
 * own to be drawn with. */
#define ONE_STATE_MODEL_VTABLE 0x002348F0u
typedef struct { LoadedModel base; uint32_t unknown_0x1C, own_resource, state; } OneStateModel;      /* +0x20 */
_Static_assert(offsetof(OneStateModel, own_resource) == 0x20, "OneStateModel layout");
typedef struct { uint32_t type, name; uint8_t unknown_0x08[0x104]; uint32_t state; } OneStateResource;     /* +0x10C */
_Static_assert(offsetof(OneStateResource, state) == 0x10C, "OneStateResource layout");

static void one_state_model_load(uint32_t self, uint32_t resource_va)
{
    OneStateModel *model = GUEST(OneStateModel, self);
    guest_thiscall(MODEL_LOAD_BASE_VA, self, 1, &resource_va);
    model->own_resource = resource_va;
    model->state = used_object_add(GUEST(const OneStateResource, resource_va)->state);
    model->base.flags |= MODEL_HAS_STATE;
    model->base.name = GUEST(const OneStateResource, model->own_resource)->name;
}

/* thiscall (resource); ret 4; two saved registers; neither the slot's callers nor 0x000F59E0 use a result */
void classes_glue_one_state_model_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    one_state_model_load(g_ecx, resource);
    g_esp = entry;
    guest_return(4);
}

/* 0x000E79D0: the destructor of such a model. */
static void one_state_model_destroy(uint32_t self)
{
    OneStateModel *model = GUEST(OneStateModel, self);
    model->base.vtable = ONE_STATE_MODEL_VTABLE;
    used_object_drop(model->state);
    guest_thiscall(MODEL_DESTROY_BASE_VA, self, 0, NULL);
}

/* thiscall, plain ret (the base's, by a tail jump); one saved register; the callers (0x000E0C90, and 0x000F59C0
 * for another destructor) read no result */
void classes_glue_one_state_model_destroy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    one_state_model_destroy(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E8520: what plants of every kind load: a state, how far away they fade, and how they sway: from a random
 * angle on, at a random speed and size, each with a least value; one kind stands still. */
typedef struct {
    LoadedModel base;
    uint32_t    listed_vtable;   /* +0x1C  the base that is on the list */
    uint32_t    unknown_0x20[3];
    uint32_t    state;           /* +0x2C */
    uint32_t    fade_start, fade_end;            /* +0x30  floats, copied as words */
    float       sway_angle, sway_size;           /* +0x38 */
    float       sway_speed;      /* +0x40 */
} SwayingPlants;
_Static_assert(offsetof(SwayingPlants, listed_vtable) == 0x1C, "SwayingPlants layout");
_Static_assert(offsetof(SwayingPlants, state) == 0x2C, "SwayingPlants layout");
_Static_assert(offsetof(SwayingPlants, sway_speed) == 0x40, "SwayingPlants layout");
typedef struct { uint32_t state, fade_start, fade_end; } PlantsOwn;                        /* ModelResource.own */

/* random (0 to 1) * range, as a float */
static float sway_random(uint32_t range_va)
{
    guest_thiscall(RNG_UNIT_VA, SWAY_RNG_VA, 0, NULL);
    return (float)x87_mul(guest_pop_st0(), GUEST(const float, range_va)[0]);
}

/* The same, never under a least value. The random one is left in `slot`, the original's own argument. */
static float sway_random_at_least(uint32_t range_va, uint32_t least_va, float *slot)
{
    const float least = GUEST(const float, least_va)[0];
    *slot = sway_random(range_va);
    return least > *slot ? least : *slot;
}

static void swaying_plants_load(uint32_t self, uint32_t resource_va, float *slot)
{
    SwayingPlants *plants = GUEST(SwayingPlants, self);
    guest_thiscall(MODEL_LOAD_BASE_VA, self, 1, &resource_va);
    const PlantsOwn *own = GUEST(const PlantsOwn, resource_va + (uint32_t)offsetof(ModelResource, own));
    plants->state = used_object_add(own->state);
    plants->fade_start = own->fade_start;
    plants->base.flags |= MODEL_HAS_STATE;
    plants->fade_end = own->fade_end;
    if (!(plants->base.flags & MODEL_STANDS_STILL)) {
        plants->sway_angle = sway_random(SWAY_ANGLE_RANGE_VA);
        plants->sway_speed = sway_random_at_least(SWAY_SPEED_RANGE_VA, SWAY_SPEED_LEAST_VA, slot);
        plants->sway_size = sway_random_at_least(SWAY_SIZE_RANGE_VA, SWAY_SIZE_LEAST_VA, slot);
    } else {
        plants->sway_angle = 0.0f;
        plants->sway_speed = 0.0f;
        plants->sway_size = 0.0f;
    }
    const uint32_t listed = self + (uint32_t)offsetof(SwayingPlants, listed_vtable);
    guest_thiscall(PLANTS_LIST_ADD_VA, GUEST_U32(PLANTS_LIST_VA), 1, &listed);
}

/* thiscall (resource); ret 4; two saved registers; its one caller (0x000E8C40) reads no result. The argument's
 * slot is scratch. */
void classes_glue_swaying_plants_load(void)
{
    const uint32_t entry = g_esp, resource = guest_arg(0);
    g_esp = entry - 8u;
    swaying_plants_load(g_ecx, resource, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}


/* 0x000D82B0: construct the game's clock in the storage *0x00250AA0 names, and read it for the first time.
 * Without storage the time is still written, over address 0x24 (kept). */
#define CLOCK_OBJECT_HOLDER_VA 0x00250AA0u
#define CLOCK_OBJECT_NAME_VA   0x002337A4u
#define SYSTEM_MILLISECONDS_VA 0x000D83E0u           /* (): from the processor's counter */
typedef struct {
    NamedObj_9510 named;
    uint32_t last_read;          /* +0x24  milliseconds */
    uint32_t passed;             /* +0x28 */
} ClockObject;
_Static_assert(offsetof(ClockObject, last_read) == 0x24, "ClockObject layout");
_Static_assert(offsetof(ClockObject, passed) == 0x28, "ClockObject layout");

static void clock_object_construct(void)
{
    const uint32_t object = GUEST_U32(CLOCK_OBJECT_HOLDER_VA), name = CLOCK_OBJECT_NAME_VA;
    if (object) {
        guest_thiscall(CONSTRUCT_NAMED_OBJECT_VA, object, 1, &name);
        GUEST(NamedObj_9510, object)->vtable = VTABLE_23508C;
        GUEST(ClockObject, object)->last_read = 0;
        GUEST(ClockObject, object)->passed = 0;
    }
    const uint32_t now = guest_call(SYSTEM_MILLISECONDS_VA, 0, 0, 0, NULL);
    GUEST(ClockObject, GUEST_U32(CLOCK_OBJECT_HOLDER_VA))->last_read = now;
}

/* no arguments; plain ret; one saved register; 0x000D8470 reads no result. The clock goes on between two
 * runs: classes_writes_decline. */
void classes_glue_clock_object_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    clock_object_construct();
    g_esp = entry;
    guest_return(0);
}

/* ---- states of drawn objects, and what stands for a drawn node: made as copies, and deleted ---- */

/* 0x000E22D0 and 0x000E6A50 (slot +0x0C of the vtables 0x002342D8 and 0x002347E8, which 0x000E3320 calls): a
 * copy of the state of a skinned mesh, or of the plain state, in a new block, or 0 with no memory. */
#define SKIN_STATE_COPY_CONSTRUCT_VA  0x000E1C60u    /* both: thiscall (from) -> the object; not readable yet */
#define DRAWN_STATE_COPY_CONSTRUCT_VA 0x000E68B0u

static uint32_t state_copy(uint32_t from_va, uint32_t bytes, uint32_t construct_va)
{
    const uint32_t object = object_allocate(from_va, bytes);
    return object ? guest_thiscall(construct_va, object, 1, &from_va) : 0;
}

/* both: thiscall, no arguments; plain ret; one saved register; the result is the copy. A state has nodes and
 * objects of its own, as many as it is made with: classes_writes_decline. */
void classes_glue_skin_state_copy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = state_copy(g_ecx, SKIN_STATE_BYTES, SKIN_STATE_COPY_CONSTRUCT_VA);
    g_esp = entry;
    guest_return(0);
}

void classes_glue_drawn_state_copy(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = state_copy(g_ecx, DRAWN_STATE_BYTES, DRAWN_STATE_COPY_CONSTRUCT_VA);
    g_esp = entry;
    guest_return(0);
}

/* 0x000E1C40 and 0x000E6A70 (the first slot of the same two vtables) and 0x000E0C90 (of the class with the
 * vtable 0x002348F0 and the two that add nothing to destroy, 0x0023408C and 0x00234BBC): the deleting
 * destructors. */
#define SKIN_STATE_DESTROY_VA   0x000E19C0u  /* all: thiscall (); not readable yet */
#define DRAWN_STATE_DESTROY_VA  0x000E6930u
#define CLASS_2348F0_DESTROY_VA 0x000E79D0u  /* gives back the object it shares at +0x24 */

/* all three: thiscall (flags); ret 4; one saved register; the result is the object's address. What is given back
 * may be deleted with it: classes_writes_decline. */
void classes_glue_skin_state_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = destroy_and_delete(SKIN_STATE_DESTROY_VA, g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_drawn_state_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = destroy_and_delete(DRAWN_STATE_DESTROY_VA, g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

void classes_glue_class_2348f0_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = destroy_and_delete(CLASS_2348F0_DESTROY_VA, g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}
