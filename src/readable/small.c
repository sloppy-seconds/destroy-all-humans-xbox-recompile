/*
 * Very small routines: empty bodies, one-line accessors and predicates. Each
 * is called from dozens of places, so a name of our own for it makes those
 * callers readable.
 *
 * Most are virtual methods of classes not identified yet. Their structs are
 * partial views: only the fields the routine touches, named for what they
 * hold where that is known and field_0xNN where it is not. When a class is
 * identified, these views fold into its real struct (docs/readable-c-plan.md,
 * Part 7).
 */
#include "readable.h"
#include "types/heap.h"
#include "types/globals.h"
#include "types/objects.h"
#include <stdbool.h>
#include <string.h>

int small_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x00029B30: does nothing (`ret`). Called directly from 129 places --
 * most likely an empty method the compiler kept out of line. */
void small_glue_nothing(void)       { guest_return(0); }
void small_glue_nothing_3args(void) { guest_return(12); }     /* 0x0012AC10 */

/* Constant getters (virtual: a class's kind or count). */
void small_glue_const_0(void)  { g_eax = 0;    guest_return(0); }   /* 0x000C7CA0 */
void small_glue_const_4(void)  { g_eax = 4;    guest_return(0); }   /* 0x00013DB0 */
void small_glue_const_5(void)  { g_eax = 5;    guest_return(0); }   /* 0x000C2370 */
void small_glue_const_6(void)  { g_eax = 6;    guest_return(0); }   /* 0x000C0DA0 */
void small_glue_const_7(void)  { g_eax = 7;    guest_return(0); }   /* 0x000C2270 */
void small_glue_const_13(void) { g_eax = 0x13; guest_return(0); }   /* 0x00163E20 */
void small_glue_const_15(void) { g_eax = 0x15; guest_return(0); }   /* 0x00165040 */

/* 0x0004F510: returns this. */
void small_glue_self(void) { g_eax = g_ecx; guest_return(0); }

/* ---------------------------------------------------------------- globals */

/* 0x000DAAF0: field +0x24 of the object the global at 0x00250B6C points to.
 * What the object is: not yet known -- name it when it is. */
#define GLOBAL_250B6C_VA 0x00250B6Cu

typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t field_0x24;
} Global250B6C;
_Static_assert(offsetof(Global250B6C, field_0x24) == 0x24, "Global250B6C layout");

static uint32_t global_250b6c_field_24(void)
{
    return GUEST(const Global250B6C, GUEST_U32(GLOBAL_250B6C_VA))->field_0x24;
}

void small_glue_global_250b6c_field_24(void)
{
    g_eax = global_250b6c_field_24();
    guest_return(0);
}

/* 0x000FBCB0: the value of the global at 0x00285DA4. */
#define GLOBAL_285DA4_VA 0x00285DA4u

static uint32_t global_285da4(void) { return GUEST_U32(GLOBAL_285DA4_VA); }

void small_glue_global_285da4(void) { g_eax = global_285da4(); guest_return(0); }

/* Two global flag words; the routines below add class-specific bits. */
#define FLAGS_235C80_VA 0x00235C80u
#define FLAGS_235C84_VA 0x00235C84u

/* 0x0011CAC0: the flag word at 0x00235C84 with bits 0x11140 added. */
static uint32_t flags_235c84(void) { return GUEST_U32(FLAGS_235C84_VA) | 0x11140u; }

void small_glue_flags_235c84(void) { g_eax = flags_235c84(); guest_return(0); }

/* 0x00017540: one of the two flag words -- 0x00235C80 when +0xF4 is set,
 * else 0x00235C84 -- with bits 0x10F02 added. */
typedef struct {
    uint8_t  unknown_0x00[0xF4];
    uint32_t field_0xF4;
} FlagsSelector;
_Static_assert(offsetof(FlagsSelector, field_0xF4) == 0xF4, "FlagsSelector layout");

static uint32_t flags_by_f4(const FlagsSelector *o)
{
    return GUEST_U32(o->field_0xF4 ? FLAGS_235C80_VA : FLAGS_235C84_VA) | 0x10F02u;
}

void small_glue_flags_by_f4(void) { g_eax = flags_by_f4(GUEST(FlagsSelector, g_ecx)); guest_return(0); }

/* 0x00132070: a per-layer value from the layer settings: `flags` (ecx) bit
 * 0x400000 selects the shared value, otherwise flags & 31 picks the layer.
 * 0 when there are no settings. */
static uint32_t layer_value(uint32_t flags)
{
    const LayerOwner *owner = layer_owner();
    const LayerSettings *s;
    if (!owner->layer_settings)
        return 0;
    s = GUEST(const LayerSettings, owner->layer_settings);
    return s->per_layer[(flags & 0x400000u) ? LAYER_SHARED_SLOT : (flags & 31)];
}

void small_glue_layer_value(void) { g_eax = layer_value(g_ecx); guest_return(0); }

/* ---------------------------------------------------------------- setters */

/* 0x00041730: set the first dword of the object to 1; returns the object. */
static void set_first_to_one(uint32_t *first) { *first = 1; }

void small_glue_set_first_to_one(void)
{
    set_first_to_one(GUEST(uint32_t, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

/* 0x0003A390: store a value and mark it present. */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t value;              /* +0x0C */
    uint8_t  has_value;          /* +0x10 */
} ValueSlot;
_Static_assert(offsetof(ValueSlot, value) == 0x0C, "ValueSlot layout");
_Static_assert(offsetof(ValueSlot, has_value) == 0x10, "ValueSlot layout");

static void value_slot_set(ValueSlot *slot, uint32_t value)
{
    slot->has_value = 1;
    slot->value = value;
}

void small_glue_set_value(void)
{
    value_slot_set(GUEST(ValueSlot, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x00111440: construct a two-word object: its vtable and one field from
 * the argument. Returns the object. */
#define OBJECT_229C38_VTABLE 0x00229C38u

typedef struct {
    uint32_t vtable;
    uint32_t field_0x04;
} Object229C38;

static void object_229c38_init(Object229C38 *o, uint32_t value)
{
    o->vtable = OBJECT_229C38_VTABLE;
    o->field_0x04 = value;
}

void small_glue_construct_229c38(void)
{
    object_229c38_init(GUEST(Object229C38, g_ecx), guest_arg(0));
    g_eax = g_ecx;
    guest_return(4);
}

/* 0x00050940: an input message -- the 0x00229C38 object with the input crc as its
 * second word, then three payload words. The original builds the base object by
 * calling the constructor above, so this is that call, then the payload. */
#define MESSAGE_INPUT_CRC 0x1E8B523Cu   /* the crc the game's input messages carry */

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t crc;                /* +0x04 */
    uint32_t payload[3];         /* +0x08 */
} InputMessage;
_Static_assert(offsetof(InputMessage, payload) == 0x08, "InputMessage layout");
_Static_assert(sizeof(InputMessage) == 0x14, "InputMessage size");

static void input_message_init(uint32_t self, uint32_t a, uint32_t b, uint32_t c)
{
    InputMessage *m;
    object_229c38_init(GUEST(Object229C38, self), MESSAGE_INPUT_CRC);
    m = GUEST(InputMessage, self);
    m->payload[0] = a;
    m->payload[1] = b;
    m->payload[2] = c;
}

/* Thiscall, ret 12: ecx = the message; stack args: three payload words. eax on
 * return is the message. */
void small_glue_input_message_init(void)
{
    uint32_t self = g_ecx;
    input_message_init(self, guest_arg(0), guest_arg(1), guest_arg(2));
    g_eax = self;
    guest_return(12);
}

int small_writes_input_message(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(InputMessage));
}

/* 0x00107790: a message with the crc 0x96AE7AC4 and one payload word: the base
 * message, then the payload and its vtable set again (the same one). Returns the message. */
#define MESSAGE_96AE_CRC 0x96AE7AC4u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t crc;                /* +0x04 */
    uint32_t payload;            /* +0x08 */
} SingleWordMessage;
_Static_assert(offsetof(SingleWordMessage, payload) == 0x08, "SingleWordMessage layout");

static void single_word_message_init(uint32_t self, uint32_t payload)
{
    SingleWordMessage *m = GUEST(SingleWordMessage, self);
    object_229c38_init(GUEST(Object229C38, self), MESSAGE_96AE_CRC);
    m->payload = payload;
    m->vtable = OBJECT_229C38_VTABLE;
}

/* Thiscall, ret 4: ecx = the message; the stack argument is the payload. eax = the message. */
void small_glue_single_word_message_init(void)
{
    uint32_t self = g_ecx;
    single_word_message_init(self, guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int small_writes_single_word_message(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(SingleWordMessage));
}

/* 0x0011CCD0: set the byte at +0x40 of the object to 1 (what it means is not known yet).
 * The caller's eax passes through. */
typedef struct { uint8_t unknown_0x00[0x40]; uint8_t flag; } ByteFlag40;   /* +0x40 */
_Static_assert(offsetof(ByteFlag40, flag) == 0x40, "ByteFlag40 layout");

static void byte_flag_40_set(ByteFlag40 *o) { o->flag = 1; }

void small_glue_byte_flag_40_set(void) { byte_flag_40_set(GUEST(ByteFlag40, g_ecx)); guest_return(0); }

int small_writes_byte_flag_40(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ByteFlag40));
}

/* 0x001058E0: the category number (1 to 9) of a name crc, 0 for any crc not in the table.
 * The crcs are the ones the game's names hash to; which names they are is not known yet. */
static const struct { uint32_t crc; uint32_t category; } k_crc_categories[] = {
    { 0x1A8F3D2Du, 1 }, { 0x57BE223Au, 2 }, { 0xEDDB0655u, 3 }, { 0xFCDBD17Eu, 4 },
    { 0xF40D135Fu, 5 }, { 0xA312AB8Cu, 6 }, { 0xA14D28C7u, 7 }, { 0xE6ECF2D6u, 8 },
    { 0x2DD5259Fu, 9 },
};

static uint32_t crc_category(uint32_t crc)
{
    for (unsigned i = 0; i < sizeof k_crc_categories / sizeof k_crc_categories[0]; i++)
        if (k_crc_categories[i].crc == crc)
            return k_crc_categories[i].category;
    return 0;
}

/* the crc in ecx; no stack arguments; eax = the category */
void small_glue_crc_category(void)
{
    g_eax = crc_category(g_ecx);
    guest_return(0);
}

/* 0x0006E240: classify a name: the category (1 to 6, 0 for an unknown name) of the string's
 * name crc (0x000D54A0, edx 0), stored at +0x04 of the object and returned. */
#define STRING_CRC_VA 0x000D54A0u   /* fastcall: ecx = the string, edx = the seed */

static const struct { uint32_t crc; uint32_t category; } k_name_categories[] = {
    { 0x37307ED3u, 1 }, { 0x5408AB08u, 1 }, { 0x049D4D4Cu, 2 }, { 0xE80D873Bu, 2 },
    { 0x594B8DD1u, 3 }, { 0x45DB2100u, 4 }, { 0x50C9B6BFu, 5 }, { 0xE529BF0Fu, 6 },
};

typedef struct { uint32_t unknown_0x00; uint32_t category; } CategorisedName;   /* +0x04 */
_Static_assert(offsetof(CategorisedName, category) == 4, "CategorisedName layout");

static uint32_t name_classify(CategorisedName *o, uint32_t name_va)
{
    uint32_t crc = guest_call(STRING_CRC_VA, name_va, 0, 0, NULL);
    uint32_t category = 0;

    for (unsigned i = 0; i < sizeof k_name_categories / sizeof k_name_categories[0]; i++)
        if (k_name_categories[i].crc == crc)
            category = k_name_categories[i].category;
    o->category = category;
    return o->category;
}

/* thiscall, (name string); ret 4; eax = the category */
void small_glue_name_classify(void)
{
    uint32_t self = g_ecx;   /* the crc call clobbers ecx */
    g_eax = name_classify(GUEST(CategorisedName, self), guest_arg(0));
    guest_return(4);
}

int small_writes_name_classify(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(CategorisedName));
}

/* 0x00163F20: clear +0x44; returns this. */
typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t field_0x44;
} Clear44;
_Static_assert(offsetof(Clear44, field_0x44) == 0x44, "Clear44 layout");

static void clear_44(Clear44 *o) { o->field_0x44 = 0; }

void small_glue_clear_44(void) { clear_44(GUEST(Clear44, g_ecx)); g_eax = g_ecx; guest_return(0); }

int small_writes_ecx_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 4; return 1; }
int small_writes_ecx_8(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 8; return 1; }
int small_writes_value_slot(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0x0C; out[0].len = 5; return 1; }
int small_writes_ecx_44_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0x44; out[0].len = 4; return 1; }

/* ---------------------------------------------------------------- getters
 * Virtual getters and predicates on single fields. */

typedef struct { uint8_t unknown_0x00[0x1C]; float    field_0x1C; } Float1C;
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t field_0x50; } Dword50;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t field_0x20; } Dword20;
typedef struct { uint8_t unknown_0x00[0x40]; uint32_t field_0x40; } Dword40;
typedef struct { uint8_t unknown_0x00[0x28]; uint16_t field_0x28; } Word28;
typedef struct { uint8_t unknown_0x00[0x10C]; uint32_t field_0x10C; } Dword10C;
typedef struct { uint8_t unknown_0x00[0x6C]; float    field_0x6C; } Float6C;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t field_0x18; } Dword18;
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t field_0x0C; } Dword0C;
_Static_assert(offsetof(Float1C, field_0x1C) == 0x1C, "layout");
_Static_assert(offsetof(Dword50, field_0x50) == 0x50, "layout");
_Static_assert(offsetof(Dword20, field_0x20) == 0x20, "layout");
_Static_assert(offsetof(Dword40, field_0x40) == 0x40, "layout");
_Static_assert(offsetof(Word28, field_0x28) == 0x28, "layout");
_Static_assert(offsetof(Dword10C, field_0x10C) == 0x10C, "layout");
_Static_assert(offsetof(Float6C, field_0x6C) == 0x6C, "layout");
_Static_assert(offsetof(Dword18, field_0x18) == 0x18, "layout");
_Static_assert(offsetof(Dword0C, field_0x0C) == 0x0C, "layout");

static float    float_1c(const Float1C *o)      { return o->field_0x1C; }        /* 0x00012070 */
static uint32_t dword_50(const Dword50 *o)      { return o->field_0x50; }        /* 0x000120F0 */
static uint32_t dword_20(const Dword20 *o)      { return o->field_0x20; }        /* 0x0012C4D0 */
static bool     nonzero_40(const Dword40 *o)    { return o->field_0x40 != 0; }   /* 0x00066820 */
static bool     zero_word_28(const Word28 *o)   { return o->field_0x28 == 0; }   /* 0x00066830 */
static bool     nonzero_10c(const Dword10C *o)  { return o->field_0x10C != 0; }  /* 0x0008C1B0 */
static float    float_6c(const Float6C *o)      { return o->field_0x6C; }        /* 0x00011FF0 */
static bool     zero_18(const Dword18 *o)       { return o->field_0x18 == 0; }   /* 0x00012030 */
static bool     field_c_is(const Dword0C *o, uint32_t v) { return o->field_0x0C == v; }  /* 0x0010D060 */

void small_glue_float_1c(void)     { double r = float_1c(GUEST(Float1C, g_ecx)); guest_return(0); guest_return_st0(r); }
void small_glue_dword_50(void)     { g_eax = dword_50(GUEST(Dword50, g_ecx)); guest_return(0); }
void small_glue_dword_20(void)     { g_eax = dword_20(GUEST(Dword20, g_ecx)); guest_return(0); }
void small_glue_nonzero_40(void)   { g_eax = nonzero_40(GUEST(Dword40, g_ecx)); guest_return(0); }
void small_glue_zero_word_28(void) { g_eax = zero_word_28(GUEST(Word28, g_ecx)); guest_return(0); }
void small_glue_nonzero_10c(void)  { g_eax = nonzero_10c(GUEST(Dword10C, g_ecx)); guest_return(0); }
void small_glue_float_6c(void)     { double r = float_6c(GUEST(Float6C, g_ecx)); guest_return(0); guest_return_st0(r); }
void small_glue_zero_18(void)      { g_eax = zero_18(GUEST(Dword18, g_ecx)); guest_return(0); }
void small_glue_field_c_is(void)   { g_eax = field_c_is(GUEST(Dword0C, g_ecx), guest_arg(0)); guest_return(4); }

/* Getters that return the address of a member. What the members are is not
 * known; the offsets name them for now. */
enum {
    MEMBER_0x10 = 0x10, MEMBER_0x60 = 0x60, MEMBER_0x274 = 0x274, MEMBER_0x28C = 0x28C,
    MEMBER_0x2FC = 0x2FC, MEMBER_0x334 = 0x334, MEMBER_0x348 = 0x348,
};

static uint32_t member_address(uint32_t self, uint32_t member) { return self + member; }

void small_glue_addr_10(void)  { g_eax = member_address(g_ecx, MEMBER_0x10);  guest_return(0); }  /* 0x000A9DE0 */
void small_glue_addr_60(void)  { g_eax = member_address(g_ecx, MEMBER_0x60);  guest_return(0); }  /* 0x00011FE0 */
void small_glue_addr_274(void) { g_eax = member_address(g_ecx, MEMBER_0x274); guest_return(0); }  /* 0x00017500 */
void small_glue_addr_28c(void) { g_eax = member_address(g_ecx, MEMBER_0x28C); guest_return(0); }  /* 0x00013D80 */
void small_glue_addr_2fc(void) { g_eax = member_address(g_ecx, MEMBER_0x2FC); guest_return(0); }  /* 0x00015440 */
void small_glue_addr_334(void) { g_eax = member_address(g_ecx, MEMBER_0x334); guest_return(0); }  /* 0x00017510 */
void small_glue_addr_348(void) { g_eax = member_address(g_ecx, MEMBER_0x348); guest_return(0); }  /* 0x00013D90 */

/* 0x00043600: the outer object from its base class embedded at +0x14 (a
 * this-adjusting thunk into small_glue_self). */
enum { EMBEDDED_BASE_0x14 = 0x14 };

static uint32_t outer_from_base(uint32_t base) { return base - EMBEDDED_BASE_0x14; }

void small_glue_outer_from_14(void) { g_eax = outer_from_base(g_ecx); guest_return(0); }

/* 0x00082550-style ratio: 0x000120E0, field +0xD8 over field +0xDC, in ST0. */
typedef struct {
    uint8_t unknown_0x00[0xD8];
    float   numerator;           /* +0xD8 */
    float   denominator;         /* +0xDC */
} RatioD8;
_Static_assert(offsetof(RatioD8, numerator) == 0xD8, "RatioD8 layout");

static double ratio_d8_dc(const RatioD8 *o)
{
    return x87_round((double)o->numerator / o->denominator);
}

void small_glue_ratio_d8_dc(void)
{
    double r = ratio_d8_dc(GUEST(RatioD8, g_ecx));
    guest_return(0);
    guest_return_st0(r);
}

/* 0x000DA870: field +0x10 when +0x04 is set, else 0. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t field_0x04;
    uint32_t unknown_0x08[2];
    uint32_t field_0x10;
} Field10If4;
_Static_assert(offsetof(Field10If4, field_0x10) == 0x10, "Field10If4 layout");

static uint32_t field_10_if_4(const Field10If4 *o) { return o->field_0x04 ? o->field_0x10 : 0; }

void small_glue_field_10_if_4(void) { g_eax = field_10_if_4(GUEST(Field10If4, g_ecx)); guest_return(0); }

/* 0x000CB240: true when every bit of mask is set in the flags at +0x7C. */
typedef struct {
    uint8_t  unknown_0x00[0x7C];
    uint32_t flags;              /* +0x7C */
} Flags7C;
_Static_assert(offsetof(Flags7C, flags) == 0x7C, "Flags7C layout");

static bool has_flags(const Flags7C *o, uint32_t mask) { return (o->flags & mask) == mask; }

void small_glue_has_flags_7c(void) { g_eax = has_flags(GUEST(Flags7C, g_ecx), guest_arg(0)); guest_return(4); }

/* ---------------------------------------------------- objects with a child */

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t child;              /* +0x10  DirtyValues * */
} HasChild10;
_Static_assert(offsetof(HasChild10, child) == 0x10, "HasChild10 layout");

/* 0x00011F20: the address of the child's 3-float value. */
static uint32_t child_value_2c_address(const HasChild10 *o)
{
    return o->child + (uint32_t)offsetof(DirtyValues, value_2c);
}

void small_glue_child_10_plus_2c(void) { g_eax = child_value_2c_address(GUEST(HasChild10, g_ecx)); guest_return(0); }

/* 0x00011B80: set the child's 4-word value and mark it dirty. Pops two
 * arguments; returns the child. */
static uint32_t child_set_value_38(const HasChild10 *o, const uint32_t *src)
{
    DirtyValues *c = GUEST(DirtyValues, o->child);
    for (int i = 0; i < 4; i++)
        c->value_38[i] = src[i];
    c->dirty |= DIRTY_VALUE_38;
    return o->child;
}

void small_glue_child_10_set_38(void)
{
    g_eax = child_set_value_38(GUEST(HasChild10, g_ecx), GUEST(uint32_t, guest_arg(0)));
    guest_return(8);
}

int small_writes_child_10_38(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = GUEST_U32(g_ecx + 0x10) + 0x38; out[0].len = 0x18;
    return 1;
}

/* 0x0012AA40: field +0x28 of the parent (+0x04). */
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t field_0x28; } Parent4Target;
typedef struct { uint32_t unknown_0x00; uint32_t parent; } HasParent4;   /* +0x04 */
_Static_assert(offsetof(Parent4Target, field_0x28) == 0x28, "layout");

static uint32_t parent_field_28(const HasParent4 *o)
{
    return GUEST(const Parent4Target, o->parent)->field_0x28;
}

void small_glue_parent_4_field_28(void) { g_eax = parent_field_28(GUEST(HasParent4, g_ecx)); guest_return(0); }

/* 0x0012ABF0: 1 unless the parent's (+0x04) mode (+0x24) is 1 and this
 * one's +0x08 is 8 -- written the other way round in the original: parent
 * mode != 1 gives 0. */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t mode; } ModeParent;          /* +0x24 */
typedef struct { uint32_t unknown_0x00; uint32_t parent; uint32_t field_0x08; } ModeChild;
_Static_assert(offsetof(ModeParent, mode) == 0x24, "layout");

static bool mode_check(const ModeChild *o)
{
    return GUEST(const ModeParent, o->parent)->mode == 1 && o->field_0x08 != 8;
}

void small_glue_mode_check(void) { g_eax = mode_check(GUEST(ModeChild, g_ecx)) ? 1 : 0; guest_return(0); }

/* ------------------------------------------------- objects with a body */

/* A world object: its physics body (+0x24, may be 0) and its own position
 * (+0x2C), used when it has no body. */
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t field_0x08;
    uint8_t  unknown_0x0C[0xA4];
    uint32_t position[3];        /* +0xB0  floats, copied as bits */
} Body;
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t body;               /* +0x24  Body * */
    uint32_t unknown_0x28;
    uint32_t position[3];        /* +0x2C */
} WorldObject;
_Static_assert(offsetof(Body, field_0x08) == 0x08, "Body layout");
_Static_assert(offsetof(Body, position) == 0xB0, "Body layout");
_Static_assert(offsetof(WorldObject, body) == 0x24, "WorldObject layout");
_Static_assert(offsetof(WorldObject, position) == 0x2C, "WorldObject layout");

/* 0x00128B20: is the body's +0x08 set? (Assumes a body.) */
static bool body_has_8(const WorldObject *o) { return GUEST(const Body, o->body)->field_0x08 != 0; }

void small_glue_child_24_has_8(void)
{
    uint32_t body = GUEST(WorldObject, g_ecx)->body;
    /* the answer is in al; the rest of eax keeps the body pointer's bits */
    g_eax = (body & ~0xFFu) | body_has_8(GUEST(WorldObject, g_ecx));
    guest_return(0);
}

/* 0x00128B80: the object's position, from its body when it has one.
 * *out = 3 floats (copied as bits); returns out. */
static void world_object_position(const WorldObject *o, uint32_t *out)
{
    const uint32_t *src = o->body ? GUEST(const Body, o->body)->position : o->position;
    uint32_t v[3] = { src[0], src[1], src[2] };
    for (int i = 0; i < 3; i++)
        out[i] = v[i];
}

void small_glue_position(void)
{
    uint32_t out = guest_arg(0);
    world_object_position(GUEST(WorldObject, g_ecx), GUEST(uint32_t, out));
    g_eax = out;
    guest_return(4);
}

int small_writes_arg0_12(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(0); out[0].len = 12; return 1; }

/* ---------------------------------------------------------------- tables */

/* A table of {first, second} entries at +0x0C with its count at +0x10. */
typedef struct { uint32_t first, second; } EntryPair;
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t entries;            /* +0x0C  EntryPair[count] */
    int32_t  count;              /* +0x10 */
} PairTable;
_Static_assert(offsetof(PairTable, entries) == 0x0C, "PairTable layout");

static uint32_t pair_first(const PairTable *t, uint32_t i)  { return GUEST(EntryPair, t->entries)[i].first; }
static uint32_t pair_second(const PairTable *t, uint32_t i) { return GUEST(EntryPair, t->entries)[i].second; }

/* The index after i, or -1 past the end (signed compare). */
static int32_t pair_next_index(const PairTable *t, int32_t i) { return i + 1 < t->count ? i + 1 : -1; }

/* 0x00164CE0 pops two arguments and uses one. */
void small_glue_pair_first(void)      { g_eax = pair_first(GUEST(PairTable, g_ecx), guest_arg(0)); guest_return(8); }
void small_glue_pair_second(void)     { g_eax = pair_second(GUEST(PairTable, g_ecx), guest_arg(0)); guest_return(4); }  /* 0x00164CF0 */
void small_glue_pair_next_index(void) { g_eax = (uint32_t)pair_next_index(GUEST(PairTable, g_ecx), (int32_t)guest_arg(0)); guest_return(4); }  /* 0x00164CC0 */

/* 0x000E17E0: index of the record whose key equals `key`, in an array of
 * 0xF0-byte records (16-bit count at +0x48, data at +0x4C); -1 if none. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t key;                /* +0x04 */
    uint8_t  unknown_0x08[0xE8];
} RecordF0;
_Static_assert(sizeof(RecordF0) == 0xF0, "RecordF0 size");
typedef struct {
    uint8_t  unknown_0x00[0x48];
    uint16_t count;              /* +0x48 */
    uint16_t unknown_0x4A;
    uint32_t records;            /* +0x4C  RecordF0[count] */
} RecordF0Table;
_Static_assert(offsetof(RecordF0Table, records) == 0x4C, "RecordF0Table layout");

int32_t find_record_f0(const RecordF0Table *t, uint32_t key)
{
    const RecordF0 *r = GUEST(const RecordF0, t->records);
    for (int32_t i = 0; i < (int32_t)t->count; i++)
        if (r[i].key == key)
            return i;
    return -1;
}

void small_glue_find_record_f0(void) { g_eax = (uint32_t)find_record_f0(GUEST(RecordF0Table, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x000E1810: index of the 8-byte entry whose first word is key (entries at
 * +0x64, signed 16-bit count at +0x60); -1 if none. */
typedef struct {
    uint8_t  unknown_0x00[0x60];
    int16_t  count;              /* +0x60 */
    uint16_t unknown_0x62;
    uint32_t entries;            /* +0x64  EntryPair[count] */
} Entry8Table;
_Static_assert(offsetof(Entry8Table, entries) == 0x64, "Entry8Table layout");

static int32_t find_entry8(const Entry8Table *t, uint32_t key)
{
    const EntryPair *e = GUEST(const EntryPair, t->entries);
    for (int32_t i = 0; i < t->count; i++)
        if (e[i].first == key)
            return i;
    return -1;
}

void small_glue_find_entry8(void) { g_eax = (uint32_t)find_entry8(GUEST(Entry8Table, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x000E1B10: index of the first non-null pointer whose target's id (+4) is
 * key, in the pointer array at +0x84 (count +0x88); -1 if none. */
typedef struct { uint32_t unknown_0x00; uint32_t id; } IdTarget;
typedef struct {
    uint8_t  unknown_0x00[0x84];
    uint32_t items;              /* +0x84  IdTarget *[count] */
    int32_t  count;              /* +0x88 */
} PtrArray84;
_Static_assert(offsetof(PtrArray84, items) == 0x84, "PtrArray84 layout");

static int32_t find_ptr_with_id(const PtrArray84 *a, uint32_t key)
{
    const uint32_t *item = GUEST(const uint32_t, a->items);
    for (int32_t i = 0; i < a->count; i++)
        if (item[i] && GUEST(const IdTarget, item[i])->id == key)
            return i;
    return -1;
}

void small_glue_find_ptr_with_4(void) { g_eax = (uint32_t)find_ptr_with_id(GUEST(PtrArray84, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x00136150: field +0x14 of record i in an array of 24-byte records at
 * +0x18. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t field_0x14; } Record24;
_Static_assert(sizeof(Record24) == 24, "Record24 size");
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t records; } Record24Table;  /* +0x18 */
_Static_assert(offsetof(Record24Table, records) == 0x18, "Record24Table layout");

static uint32_t record24_field_14(const Record24Table *t, uint32_t i)
{
    return GUEST(const Record24, t->records)[i].field_0x14;
}

void small_glue_record24_field_14(void) { g_eax = record24_field_14(GUEST(Record24Table, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x00111550: is `value` in the counted dword list at +0x20 (count first,
 * then the items)? */
typedef struct { uint32_t count; uint32_t item[]; } CountedList;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t list; } HasList20;   /* +0x20 */
_Static_assert(offsetof(HasList20, list) == 0x20, "HasList20 layout");

/* Returns the index where the search stopped: the match, or count. */
static uint32_t counted_list_find(const CountedList *l, uint32_t value)
{
    uint32_t i;
    for (i = 0; i < l->count; i++)
        if (l->item[i] == value)
            break;
    return i;
}

void small_glue_list_contains(void)
{
    uint32_t list = GUEST(HasList20, g_ecx)->list;
    const CountedList *l = GUEST(const CountedList, list);
    uint32_t i = counted_list_find(l, guest_arg(0));
    /* the answer is in al; the rest of eax keeps the bits of the address
     * where the search stopped */
    uint32_t stop = list + (uint32_t)offsetof(CountedList, item) + 4u * i;
    g_eax = (stop & ~0xFFu) | (i != l->count);
    guest_return(4);
}

/* ---------------------------------------------------------------- arithmetic */

/* 0x000E8270: value += rate * dt, in single precision. */
typedef struct {
    uint8_t unknown_0x00[0x1C];
    float   value;               /* +0x1C */
    float   unknown_0x20;
    float   rate;                /* +0x24 */
} Integrator;
_Static_assert(offsetof(Integrator, value) == 0x1C, "Integrator layout");
_Static_assert(offsetof(Integrator, rate) == 0x24, "Integrator layout");

static void integrate(Integrator *o, float dt) { o->value = o->rate * dt + o->value; }

void small_glue_integrate_1c(void) { integrate(GUEST(Integrator, g_ecx), *GUEST(float, g_esp + 4)); guest_return(4); }

int small_writes_ecx_1c_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0x1C; out[0].len = 4; return 1; }

/* 0x0005EA80: copy four dwords. Returns the last one (the original's last
 * load is left in eax). */
static uint32_t copy_16(uint32_t *dst, const uint32_t *src)
{
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
    dst[3] = src[3];
    return src[3];
}

void small_glue_copy_16(void) { g_eax = copy_16(GUEST(uint32_t, g_ecx), GUEST(uint32_t, guest_arg(0))); guest_return(4); }

int small_writes_ecx_16(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 16; return 1; }

/* 0x000DA190: the index of the highest set bit, found by halving; 0 for 0
 * (the same as for 1). The argument comes in eax.
 *
 * Not static: the heap's free (0x000DA760) picks its size class with this, and
 * duplicating verified bit-twiddling across two files is worse than one
 * declaration in readable.h. */
uint32_t highest_bit(uint32_t v)
{
    uint32_t mask = 0xFFFF0000u, shift = 16, r = 31;
    if (!v)
        return 0;
    do {
        if (v & mask) v >>= shift;
        else          r -= shift;
        shift >>= 1;
        mask >>= shift;
    } while (shift);
    return r;
}

void small_glue_highest_bit(void) { g_eax = highest_bit(g_eax); guest_return(0); }

/* 0x0009D490: set a 16-byte value at +0x40 from {word, float, float}: the
 * floats go through the x87 (load, store), the last word is cleared. */
typedef struct { uint32_t word; float a, b; } WordFloat2;
typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t word;               /* +0x40 */
    float    a, b;               /* +0x44, +0x48 */
    uint32_t zero;               /* +0x4C */
} Value40;
_Static_assert(offsetof(Value40, word) == 0x40, "Value40 layout");

static void set_value_40(Value40 *o, const WordFloat2 *src)
{
    float b = src->b, a = src->a;
    o->word = src->word;
    o->a = (float)(double)a;
    o->b = (float)(double)b;
    o->zero = 0;
}

void small_glue_set_40(void) { set_value_40(GUEST(Value40, g_ecx), GUEST(WordFloat2, guest_arg(0))); guest_return(4); }

int small_writes_ecx_40_16(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0x40; out[0].len = 16; return 1; }

/* ---------------------------------------------------------------- message ids */

/* "Is this message id one of these?" -- several classes have one. */
static bool id_is_one_of(uint32_t id, const uint32_t *ids, int n)
{
    for (int i = 0; i < n; i++)
        if (id == ids[i])
            return true;
    return false;
}

/* The answer is in al; the rest of eax keeps the id's upper bits. */
static void glue_is_one_of(const uint32_t *ids, int n)
{
    uint32_t id = guest_arg(0);
    g_eax = (id & ~0xFFu) | id_is_one_of(id, ids, n);
    guest_return(4);
}

static const uint32_t k_ids_17440[]  = { 0x54473A6Eu, 0xB405C7B6u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
static const uint32_t k_ids_12b7e0[] = { 0x6F07E025u, 0x3F36394Cu };
static const uint32_t k_ids_11a110[] = { 0x50E0B83Eu, 0xA75FFAEBu };
static const uint32_t k_ids_7f380[]  = { 0x00679937u, 0xF6A6AE70u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };
static const uint32_t k_ids_136380[] = { 0x68DADDB4u, 0x7E1FE4E4u, 0xFFEE9E41u };

void small_glue_is_message_17440(void)  { glue_is_one_of(k_ids_17440, 5); }    /* 0x00017440 */
void small_glue_is_message_12b7e0(void) { glue_is_one_of(k_ids_12b7e0, 2); }
void small_glue_is_message_11a110(void) { glue_is_one_of(k_ids_11a110, 2); }
void small_glue_is_message_7f380(void)  { glue_is_one_of(k_ids_7f380, 5); }
void small_glue_is_message_136380(void) { glue_is_one_of(k_ids_136380, 3); }

/* ---------------------------------------------------------------- collision filters */

/* 0x00135EA0: should two collision filters interact? Each filter word has
 * its own layer in bits 0-4, a group in bits 5-10 and a mask of layers it
 * touches from bit 11 up. Two filters interact if either's mask holds the
 * other's layer, unless they share a nonzero group. *out = the answer
 * (byte); returns out. */
static bool filters_interact(uint32_t a, uint32_t b)
{
    if (!((b >> 11) & (1u << (a & 31))) && !((a >> 11) & (1u << (b & 31))))
        return false;
    {
        uint32_t ga = (a >> 5) & 0x3F, gb = (b >> 5) & 0x3F;
        return ga != gb || ga == 0;
    }
}

void small_glue_filters_interact(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = (uint8_t)filters_interact(guest_arg(1), guest_arg(2));
    g_eax = out;
    guest_return(12);
}

/* 0x00135F00: filters_interact on the filter words (+0x1C) of two objects. */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t filter; } Filtered;   /* +0x1C */
_Static_assert(offsetof(Filtered, filter) == 0x1C, "Filtered layout");

static bool objects_interact(const Filtered *a, const Filtered *b) { return filters_interact(a->filter, b->filter); }

void small_glue_objects_interact(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = (uint8_t)objects_interact(GUEST(Filtered, guest_arg(1)), GUEST(Filtered, guest_arg(2)));
    g_eax = out;
    guest_return(12);
}

int small_writes_arg0_byte(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(0); out[0].len = 1; return 1; }

/* ---------------------------------------------------------------- inherited flags */

/* An object whose flags (+0xAC) come from its parent (+0xA0, whose flags for
 * its children are at +0x10C), except bits 0x40000007, which stay its own. */
enum { OWN_FLAG_BITS = 0x40000007u };

typedef struct {
    uint8_t  unknown_0x00[0xA0];
    uint32_t parent;             /* +0xA0  FlagParent * */
    uint8_t  unknown_0xA4[8];
    uint32_t flags;              /* +0xAC */
} FlagChild;
typedef struct { uint8_t unknown_0x00[0x10C]; uint32_t child_flags; } FlagParent;   /* +0x10C */
_Static_assert(offsetof(FlagChild, parent) == 0xA0, "FlagChild layout");
_Static_assert(offsetof(FlagChild, flags) == 0xAC, "FlagChild layout");
_Static_assert(offsetof(FlagParent, child_flags) == 0x10C, "FlagParent layout");

/* 0x0011BA90: refresh the flags from the parent, then return flags & mask.
 * Without a parent the flags are used as they are. */
static uint32_t inherited_flags(FlagChild *o, uint32_t mask)
{
    if (o->parent) {
        const FlagParent *p = GUEST(const FlagParent, o->parent);
        o->flags = ((p->child_flags ^ o->flags) & OWN_FLAG_BITS) ^ p->child_flags;
    }
    return o->flags & mask;
}

void small_glue_inherited_flags(void) { g_eax = inherited_flags(GUEST(FlagChild, g_ecx), guest_arg(0)); guest_return(4); }

int small_writes_ecx_ac_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0xAC; out[0].len = 4; return 1; }

/* 0x00104700: the same through a handle (it points at the object, which may
 * be null: 0). */
static uint32_t handle_inherited_flags(const uint32_t *handle, uint32_t mask)
{
    return *handle ? inherited_flags(GUEST(FlagChild, *handle), mask) : 0;
}

void small_glue_handle_inherited_flags(void) { g_eax = handle_inherited_flags(GUEST(uint32_t, g_ecx), guest_arg(0)); guest_return(4); }

int small_writes_handle_ac_4(GuestRange *out, int max)
{
    uint32_t obj = GUEST_U32(g_ecx);
    if (!obj) return 0;
    if (max < 1) return -1;
    out[0].va = obj + 0xAC; out[0].len = 4;
    return 1;
}

/* ---------------------------------------------------------------- hash buckets */

/* 0x000DA1C0: unlink a free block from its heap's size-class list `bucket`
 * and take `size` off the heap's free bytes. Returns size, or 0 when the
 * block is not on that list. */
uint32_t bucket_unlink(Heap *heap, uint32_t block, uint32_t size, uint32_t bucket)
{
    uint32_t *link = &heap->bucket_head[bucket];
    for (uint32_t n = *link; n; link = &GUEST(HeapBlock, n)->next_free, n = *link) {
        if (n == block) {
            *link = GUEST(HeapBlock, n)->next_free;
            heap->free_bytes -= size;
            return size;
        }
    }
    return 0;
}

void small_glue_bucket_unlink(void)
{
    g_eax = bucket_unlink(GUEST(Heap, g_ecx), guest_arg(0), guest_arg(1), guest_arg(2));
    guest_return(12);
}

int small_writes_bucket_unlink(GuestRange *out, int max)
{
    uint32_t node = guest_arg(0), prev = 0, n;
    uint32_t head_slot = g_ecx + (uint32_t)offsetof(Heap, bucket_head) + 4u * guest_arg(2);
    if (max < 2) return -1;
    out[0].va = g_ecx + (uint32_t)offsetof(Heap, free_bytes); out[0].len = 4;
    for (n = GUEST_U32(head_slot); n && n != node; n = GUEST(HeapBlock, n)->next_free)
        prev = n;
    if (!n) return 1;
    out[1].va = prev ? prev + (uint32_t)offsetof(HeapBlock, next_free) : head_slot; out[1].len = 4;
    return 2;
}

/* ---------------------------------------------------------------- 40-byte records */

/* A record set keeps a stack of owners (two deep: +0xB9C, index at +0xBA4);
 * an owner reaches, through +0x240 and +0x08, a table of 40-byte records:
 * a count, then the records. A record system holds two record sets: one it
 * points to (+0x4A28) and one embedded (+0x261C), used for some messages
 * while flag 0x20 (+0x4A30) is set. */
typedef struct { uint8_t bytes[40]; } Record40;
typedef struct { uint32_t count; Record40 record[]; } Record40Table;
typedef struct { uint8_t unknown_0x00[8]; uint32_t table; } Record40Sub;           /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x240]; uint32_t sub; } Record40Owner;       /* +0x240 */
typedef struct {
    uint8_t  unknown_0x00[0x4B4];
    uint32_t field_0x4B4;        /* +0x4B4 */
    uint8_t  unknown_0x4B8[0xB9C - 0x4B8];
    uint32_t owner[2];           /* +0xB9C */
    uint32_t top;                /* +0xBA4 */
    uint32_t slot[8];            /* +0xBA8  indexed by a message's first word & 7 */
} RecordSet;
enum { RECORD_LOCAL_SET = 0x261C };
typedef struct {
    uint8_t  unknown_0x00[0x4A28];
    uint32_t active_set;         /* +0x4A28  RecordSet *, may be 0 */
    uint32_t unknown_0x4A2C;
    uint8_t  flags;              /* +0x4A30 */
} RecordSystem;
_Static_assert(offsetof(Record40Table, record) == 4, "Record40Table layout");
_Static_assert(offsetof(Record40Owner, sub) == 0x240, "Record40Owner layout");
_Static_assert(offsetof(RecordSet, field_0x4B4) == 0x4B4, "RecordSet layout");
_Static_assert(offsetof(RecordSet, owner) == 0xB9C, "RecordSet layout");
_Static_assert(offsetof(RecordSet, top) == 0xBA4, "RecordSet layout");
_Static_assert(offsetof(RecordSet, slot) == 0xBA8, "RecordSet layout");
_Static_assert(offsetof(RecordSystem, active_set) == 0x4A28, "RecordSystem layout");
_Static_assert(offsetof(RecordSystem, flags) == 0x4A30, "RecordSystem layout");
enum { RECORD_SYSTEM_USE_LOCAL = 0x20 };

static uint32_t owner_record_table(uint32_t owner)
{
    return GUEST(const Record40Sub, GUEST(const Record40Owner, owner)->sub)->table;
}

static uint32_t record_address(uint32_t table, uint32_t i)
{
    return table + (uint32_t)offsetof(Record40Table, record) + i * (uint32_t)sizeof(Record40);
}

/* 0x000DC740: is p the address of a record of the set's first owner
 * (between the first record and the last, unsigned)? */
static bool in_record40_table(const RecordSet *set, uint32_t p)
{
    uint32_t table = owner_record_table(set->owner[0]);
    uint32_t count = GUEST(const Record40Table, table)->count;
    return p >= record_address(table, 0) && p <= record_address(table, count - 1);
}

void small_glue_in_record40_table(void) { g_eax = in_record40_table(GUEST(RecordSet, g_ecx), guest_arg(0)); guest_return(4); }

/* 0x000DB1F0: the record set that owns record p: the embedded one while the
 * flag is set and p is one of its records; otherwise the active one. */
static uint32_t record40_owner(uint32_t system, uint32_t p)
{
    const RecordSystem *s = GUEST(const RecordSystem, system);
    uint32_t local = system + RECORD_LOCAL_SET;
    if ((s->flags & RECORD_SYSTEM_USE_LOCAL) && in_record40_table(GUEST(const RecordSet, local), p))
        return local;
    return s->active_set;
}

void small_glue_record40_owner(void) { g_eax = record40_owner(g_ecx, guest_arg(0)); guest_return(4); }

/* 0x000DB8C0: the address of the record a message names (msg->+0x08), in
 * the record table of the current owner of the active set -- or, while the
 * flag is set, of the embedded set for three message ids. */
typedef struct { uint32_t id; uint32_t unknown_0x04; uint32_t record; } RecordMessage;
static const uint32_t k_local_ids[3] = { 0xDCC321D2u, 0x270248B1u, 0x1520E7AFu };

static uint32_t message_record40(uint32_t system, const RecordMessage *msg)
{
    const RecordSystem *s = GUEST(const RecordSystem, system);
    uint32_t set_va = s->active_set;
    const RecordSet *set;
    if ((s->flags & RECORD_SYSTEM_USE_LOCAL) && id_is_one_of(msg->id, k_local_ids, 3))
        set_va = system + RECORD_LOCAL_SET;
    set = GUEST(const RecordSet, set_va);
    return record_address(owner_record_table(set->owner[set->top]), msg->record);
}

void small_glue_message_record40(void) { g_eax = message_record40(g_ecx, GUEST(RecordMessage, guest_arg(0))); guest_return(4); }

/* 0x000DB270: field +0x4B4 of the active record set, or 0 without one. */
static uint32_t active_set_field_4b4(const RecordSystem *s)
{
    return s->active_set ? GUEST(const RecordSet, s->active_set)->field_0x4B4 : 0;
}

void small_glue_owner_4a28_field_4b4(void) { g_eax = active_set_field_4b4(GUEST(RecordSystem, g_ecx)); guest_return(0); }

/* ---------------------------------------------------------------- level of detail */

/* LodModel: types/objects.h. */

typedef struct {
    uint8_t  unknown_0x00[0x38];
    float    distance;           /* +0x38 */
    uint8_t  unknown_0x3C[0x5C];
    uint32_t level;              /* +0x98 */
} LodItem;
_Static_assert(offsetof(LodItem, distance) == 0x38, "LodItem layout");
_Static_assert(offsetof(LodItem, level) == 0x98, "LodItem layout");

/* DAH_LOD_BIAS (docs/graphics-improvement-plan.md, phase 5): multiplies the
 * size each distance is divided by, after the cap, in lod_index and lod_blend
 * alike. 2.0 moves every detail level one octave further out. 1.0 = the game's
 * own choice; registry.c sets it, and never in shadow mode. */
float dah_lod_bias = 1.0f;

static int32_t sse_cvttss2si(float f)
{
    if (!(f >= -2147483648.0f && f < 2147483648.0f))
        return INT32_MIN;                /* the "integer indefinite" value */
    return (int32_t)f;
}

/* The size an item's distance is measured against, before the bias. */
static float lod_raw_size(const LodModel *m)
{
    const LodGlobals *g = lod_globals();
    return g->size_scale * m->size + g->size_bias;
}

/* 0x000F34D0: the detail level for a distance. The quotient d / s is left
 * in the distance's stack slot (the caller's argument, reused). */
static uint32_t lod_index(const LodModel *m, float *distance_slot)
{
    float s = lod_raw_size(m), q;
    uint32_t bits;
    int32_t level, last = m->levels - 1;
    if (s > m->cap)
        s = m->cap;
    s *= dah_lod_bias;
    q = *distance_slot / s;
    *distance_slot = q;
    memcpy(&bits, &q, 4);
    /* floor(log2(q)) + 1, from the float's exponent */
    level = sse_cvttss2si((float)(int32_t)(((bits >> 23) & 0xFF) - 0x7E) * m->factor);
    if (level <= 0)
        level = 0;
    return (uint32_t)(level > last ? last : level);
}

void small_glue_lod_index(void)
{
    g_eax = lod_index(GUEST(LodModel, g_ecx), GUEST(float, g_esp + 4));
    guest_return(4);
}

/* 0x000F6ED0: the blend toward the next detail level for an item:
 * lod_index picks the level (stored in the item); for a blending model the
 * result is d / s - 2^(k - 1) with k = trunc(level / factor), else 0.0.
 * The level is returned through *level_out (the glue leaves it in eax). The
 * item argument's stack slot is scratch: it holds the distance, then
 * 2^(k - 1) (the fisub operand) on the blending path. */
static double lod_blend(const LodModel *m, LodItem *item, float *item_slot, uint32_t *level_out)
{
    float raw = lod_raw_size(m), d, s, k;
    uint32_t level;
    memcpy(item_slot, &item->distance, 4);
    d = *item_slot;
    s = ((raw > m->cap) ? m->cap : raw) * dah_lod_bias;
    {
        float q = d;                                  /* lod_index's own argument copy */
        level = lod_index(m, &q);
    }
    item->level = level;
    *level_out = level;
    if (!(m->flags & LOD_BLEND))
        return 0.0;
    k = (float)(int32_t)level / m->factor;
    {
        int32_t n = sse_cvttss2si(k) - 1;
        int32_t p = (int32_t)(1u << ((uint32_t)n & 31));
        double q = x87_round((double)d / s);
        memcpy(item_slot, &p, 4);                     /* fisub operand, in the same slot */
        return x87_round(q - (double)p);
    }
}

void small_glue_lod_blend(void)
{
    uint32_t level;
    double r = lod_blend(GUEST(LodModel, g_ecx), GUEST(LodItem, guest_arg(0)), GUEST(float, g_esp + 4), &level);
    g_eax = level;
    guest_return(4);
    guest_return_st0(r);
}

int small_writes_arg0_98(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(0) + 0x98; out[0].len = 4; return 1; }

/* 0x0006E2F0: a stored comparison. The object holds a value and an operator
 * (1 ==, 2 !=, 3 >, 4 >=, 5 <, 6 <=); the answer is whether the argument's
 * value, compared with the stored one, satisfies it (signed). Any other operator
 * answers false. */
typedef enum { CMP_EQ_OP = 1, CMP_NE_OP, CMP_GT_OP, CMP_GE_OP, CMP_LT_OP, CMP_LE_OP } CompareOp;
typedef struct { int32_t value; uint32_t op; } StoredCompare;
typedef enum { CMP_RESIDUE_NONE, CMP_RESIDUE_RHS, CMP_RESIDUE_OP } CompareResidue;

static bool stored_compare(const StoredCompare *c, const int32_t *arg, CompareResidue *residue)
{
    int32_t rhs = *arg, lhs = c->value;
    *residue = CMP_RESIDUE_NONE;
    switch (c->op) {
    case CMP_EQ_OP: return rhs == lhs;
    case CMP_NE_OP: *residue = CMP_RESIDUE_RHS; return rhs != lhs;
    case CMP_GT_OP: return rhs > lhs;
    case CMP_GE_OP: return rhs >= lhs;
    case CMP_LT_OP: return rhs < lhs;
    case CMP_LE_OP: return rhs <= lhs;
    default:        *residue = CMP_RESIDUE_OP; return false;
    }
}

void small_glue_stored_compare(void)
{
    const StoredCompare *c = GUEST(const StoredCompare, g_ecx);
    const int32_t *arg = GUEST(const int32_t, guest_arg(0));
    uint32_t rhs = (uint32_t)*arg, op = c->op;
    CompareResidue residue;
    uint32_t r = stored_compare(c, arg, &residue);
    /* only the low byte is set on two paths: the rest of eax is what was loaded */
    if (residue == CMP_RESIDUE_RHS)
        r |= rhs & ~0xFFu;           /* != : the argument's value */
    else if (residue == CMP_RESIDUE_OP)
        r |= (op - 1u) & ~0xFFu;     /* unknown operator: the operator - 1 */
    g_eax = r;
    guest_return(4);
}

/* ------------------------------------------- float getters through a body */

/* Objects that keep their body (the physical part) as a pointer at +0x130; the
 * four getters below read one float of it. What each float is: not yet known. */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    float    field_0x18;         /* +0x18 */
    float    field_0x1C;         /* +0x1C */
    uint8_t  unknown_0x20[0x78 - 0x20];
    float    field_0x78;         /* +0x78 */
} BodyFloats;
_Static_assert(offsetof(BodyFloats, field_0x18) == 0x18, "BodyFloats layout");
_Static_assert(offsetof(BodyFloats, field_0x1C) == 0x1C, "BodyFloats layout");
_Static_assert(offsetof(BodyFloats, field_0x78) == 0x78, "BodyFloats layout");

typedef struct {
    uint8_t  unknown_0x00[0x130];
    uint32_t body;               /* +0x130: guest address of a BodyFloats */
} HasBody130;
_Static_assert(offsetof(HasBody130, body) == 0x130, "HasBody130 layout");

/* 0x00081800, 0x00081820, 0x0007DDD0: the float is the result. */
static float body_field_18(const HasBody130 *o) { return GUEST(const BodyFloats, o->body)->field_0x18; }
static float body_field_1c(const HasBody130 *o) { return GUEST(const BodyFloats, o->body)->field_0x1C; }
static float body_field_78(const HasBody130 *o) { return GUEST(const BodyFloats, o->body)->field_0x78; }

void small_glue_body_field_18(void)
{ double r = body_field_18(GUEST(HasBody130, g_ecx)); guest_return(0); guest_return_st0(r); }
void small_glue_body_field_1c(void)
{ double r = body_field_1c(GUEST(HasBody130, g_ecx)); guest_return(0); guest_return_st0(r); }
void small_glue_body_field_78(void)
{ double r = body_field_78(GUEST(HasBody130, g_ecx)); guest_return(0); guest_return_st0(r); }

/* ------------------------------------------------------- other float getters */

/* 0x00132140: field +0x10 of the object the global at 0x00286884 points to.
 * What it is: not yet known. */
#define GLOBAL_286884_VA 0x00286884u

typedef struct {
    uint8_t unknown_0x00[0x10];
    float   field_0x10;          /* +0x10 */
} Global286884;
_Static_assert(offsetof(Global286884, field_0x10) == 0x10, "Global286884 layout");

static float global_286884_field_10(void)
{
    return GUEST(const Global286884, GUEST_U32(GLOBAL_286884_VA))->field_0x10;
}

void small_glue_global_286884_field_10(void)
{
    double r = global_286884_field_10();
    guest_return(0);
    guest_return_st0(r);
}

/* 0x0007E0D0: a constant float, the one stored at 0x0022C87C. */
#define CONST_22C87C_VA 0x0022C87Cu

static float const_22c87c(void) { return *GUEST(const float, CONST_22C87C_VA); }

void small_glue_const_22c87c(void)
{
    double r = const_22c87c();
    guest_return(0);
    guest_return_st0(r);
}

/* 0x00111AA0: field +0xBC of the object at +0x10 of this. */
typedef struct {
    uint8_t unknown_0x00[0xBC];
    float   field_0xBC;          /* +0xBC */
} Inner0xBC;
_Static_assert(offsetof(Inner0xBC, field_0xBC) == 0xBC, "Inner0xBC layout");

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t inner;              /* +0x10: guest address of an Inner0xBC */
} HasInner10;
_Static_assert(offsetof(HasInner10, inner) == 0x10, "HasInner10 layout");

static float inner_field_bc(const HasInner10 *o) { return GUEST(const Inner0xBC, o->inner)->field_0xBC; }

void small_glue_inner_field_bc(void)
{
    double r = inner_field_bc(GUEST(HasInner10, g_ecx));
    guest_return(0);
    guest_return_st0(r);
}

/* 0x0006F340: the same stored comparison over floats: the argument's float is
 * compared with the stored one with the operator of CompareOp. A NaN on either
 * side makes every answer false except "!=". Any other operator answers false. */
typedef struct { float value; uint32_t op; } StoredFloatCompare;
_Static_assert(offsetof(StoredFloatCompare, op) == 4, "StoredFloatCompare layout");

static bool stored_float_compare(const StoredFloatCompare *c, const float *arg)
{
    float rhs = *arg, lhs = c->value;
    switch (c->op) {
    case CMP_EQ_OP: return rhs == lhs;
    case CMP_NE_OP: return rhs != lhs;
    case CMP_GT_OP: return rhs > lhs;
    case CMP_GE_OP: return rhs >= lhs;
    case CMP_LT_OP: return rhs < lhs;
    case CMP_LE_OP: return rhs <= lhs;
    default:        return false;
    }
}

void small_glue_stored_float_compare(void)
{
    const StoredFloatCompare *c = GUEST(const StoredFloatCompare, g_ecx);
    uint32_t op = c->op;
    uint32_t r = stored_float_compare(c, GUEST(const float, guest_arg(0)));
    /* an unknown operator sets only al: the rest of eax is the operator - 1 */
    if (op - 1u > CMP_LE_OP - 1u)
        r |= (op - 1u) & ~0xFFu;
    g_eax = r;
    guest_return(4);
}

/* 0x000F8950, 0x000F8960: the argument float times a float global (0x00285D58
 * and 0x00285D5C), x87 rounded. What the two numbers are: not yet known. */
#define GLOBAL_285D58_VA 0x00285D58u
#define GLOBAL_285D5C_VA 0x00285D5Cu

static double scaled_by_global(uint32_t global_va, float v)
{
    return x87_mul(*GUEST(const float, global_va), v);
}

static float float_arg(unsigned i)
{
    uint32_t bits = guest_arg(i);
    float v;
    memcpy(&v, &bits, sizeof v);
    return v;
}

void small_glue_scaled_by_285d58(void)
{
    double r = scaled_by_global(GLOBAL_285D58_VA, float_arg(0));
    guest_return(4);
    guest_return_st0(r);
}

void small_glue_scaled_by_285d5c(void)
{
    double r = scaled_by_global(GLOBAL_285D5C_VA, float_arg(0));
    guest_return(4);
    guest_return_st0(r);
}

/* 0x00012080: the float at +0x20. */
typedef struct { uint8_t unknown_0x00[0x20]; float field_0x20; } Float20;
_Static_assert(offsetof(Float20, field_0x20) == 0x20, "Float20 layout");

static float float_20(const Float20 *o) { return o->field_0x20; }

void small_glue_float_20(void) { double r = float_20(GUEST(Float20, g_ecx)); guest_return(0); guest_return_st0(r); }

/* 0x00012000: the float at +0x6C scaled by 0.8 (the x87 product, rounded to
 * single precision). */
#define FLOAT_6C_SCALE_VA 0x00225DCCu   /* 0.8f */

static double float_6c_scaled(const Float6C *o)
{
    return x87_mul(o->field_0x6C, *GUEST(const float, FLOAT_6C_SCALE_VA));
}

void small_glue_float_6c_scaled(void) { double r = float_6c_scaled(GUEST(Float6C, g_ecx)); guest_return(0); guest_return_st0(r); }

/* 0x00043430: the constant 1.0 (the title's shared float), no arguments. */
static float game_one(void) { return *GUEST(const float, GAME_FLOAT_1_VA); }

void small_glue_game_one(void) { double r = game_one(); guest_return(0); guest_return_st0(r); }

/* 0x00011B10: set the position (a vec3) through the setter at 0x00011630, but only
 * when it lies inside the world's limits: x and y within +-5000, z within +-200
 * (bounds included; a NaN is not outside any of them). A position outside is
 * dropped. The second argument is passed on unused. */
#define WORLD_LIMIT_XY_VA 0x00225C84u   /* 5000.0f */
#define WORLD_LOWER_XY_VA 0x00225C88u   /* -5000.0f */
#define WORLD_LIMIT_Z_VA  0x00225C7Cu   /* 200.0f */
#define WORLD_LOWER_Z_VA  0x00225C80u   /* -200.0f */
#define POSITION_SETTER_VA 0x00011630u

typedef struct { float x, y, z; } Position3;

static bool position_inside_world(const Position3 *p)
{
    const float xy_max = *GUEST(const float, WORLD_LIMIT_XY_VA), xy_min = *GUEST(const float, WORLD_LOWER_XY_VA);
    const float z_max = *GUEST(const float, WORLD_LIMIT_Z_VA), z_min = *GUEST(const float, WORLD_LOWER_Z_VA);
    if (p->x < xy_min || p->x > xy_max)
        return false;
    if (p->y < xy_min || p->y > xy_max)
        return false;
    return !(p->z < z_min || p->z > z_max);
}

/* thiscall, two arguments (position, unused); a tail jump into the setter, so its
 * result (and its popping of both arguments) is ours when the position is accepted.
 * When it is not, eax is left as it was (callers ignore it: RET_VOID). */
void small_glue_set_position_in_world(void)
{
    uint32_t position = guest_arg(0);
    if (position_inside_world(GUEST(const Position3, position))) {
        uint32_t args[2] = { position, guest_arg(1) };
        guest_thiscall(POSITION_SETTER_VA, g_ecx, 2, args);
    }
    guest_return(8);
}

int leaves_writes_child_10_set_2c(GuestRange *, int);

/* what the setter writes, on every path (it is the same object when nothing is set) */
int small_writes_set_position_in_world(GuestRange *out, int max)
{
    return leaves_writes_child_10_set_2c(out, max);
}

/* 0x00181040: the base-class constructor step: put this class's vtable (0x00230C9C)
 * in the object's first word. Called from 81 constructors of derived classes. */
#define OBJECT_230C9C_VTABLE 0x00230C9Cu

typedef struct { uint32_t vtable; } VtableOnly;

static void object_230c9c_set_vtable(VtableOnly *o) { o->vtable = OBJECT_230C9C_VTABLE; }

/* thiscall, no arguments; the caller's eax passes through untouched */
void small_glue_set_vtable_230c9c(void)
{
    object_230c9c_set_vtable(GUEST(VtableOnly, g_ecx));
    guest_return(0);
}

int small_writes_set_vtable_230c9c(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(VtableOnly));
}

/* 0x000DAA10: the base-class constructor step of the 0x00233A08 class: its vtable in the
 * object's first word. Returns the object. */
#define OBJECT_233A08_VTABLE 0x00233A08u

static void object_233a08_set_vtable(VtableOnly *o) { o->vtable = OBJECT_233A08_VTABLE; }

/* thiscall, no arguments; eax = this */
void small_glue_set_vtable_233a08(void)
{
    uint32_t self = g_ecx;
    object_233a08_set_vtable(GUEST(VtableOnly, self));
    g_eax = self;
    guest_return(0);
}

/* 0x0001E3A0: store a pair of values into the object (two dwords) and return it. */
typedef struct { uint32_t first, second; } DwordPair;

static void dword_pair_set(DwordPair *p, uint32_t first, uint32_t second)
{
    p->first = first;
    p->second = second;
}

/* thiscall, (first, second); eax = this */
void small_glue_dword_pair_set(void)
{
    dword_pair_set(GUEST(DwordPair, g_ecx), guest_arg(0), guest_arg(1));
    g_eax = g_ecx;
    guest_return(8);
}

int small_writes_dword_pair(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(DwordPair));
}

/* 0x001046E0: is the top flag bit (0x80000000) set on the object a handle
 * points at? A null handle counts as set. (The title tests it through the
 * inherited flags, which refresh the object's flags from its parent first.) */
#define FLAG_TOP_BIT 0x80000000u

static bool handle_top_flag_set(const uint32_t *handle)
{
    return *handle == 0 || inherited_flags(GUEST(FlagChild, *handle), FLAG_TOP_BIT) == FLAG_TOP_BIT;
}

/* thiscall, no arguments; al = the answer. A null handle sets only al (the rest of eax
 * is the caller's); otherwise eax is 0 or 1. */
void small_glue_handle_top_flag_set(void)
{
    const uint32_t *handle = GUEST(uint32_t, g_ecx);
    bool null_handle = *handle == 0;
    bool set = handle_top_flag_set(handle);

    if (null_handle)
        g_eax = (g_eax & ~0xFFu) | 1u;
    else
        g_eax = set ? 1u : 0u;
    guest_return(0);
}

/* 0x00089A10: the value of the global at 0x00265A48 (set at run time; what it
 * holds is not known yet). */
#define GLOBAL_265A48_VA 0x00265A48u

static uint32_t global_265a48(void) { return GUEST_U32(GLOBAL_265A48_VA); }

void small_glue_global_265a48(void) { g_eax = global_265a48(); guest_return(0); }

/* 0x000B0DC0: clear the global dword at 0x0027090C. */
#define GLOBAL_27090C_VA 0x0027090Cu

static void global_27090c_clear(void) { GUEST_U32(GLOBAL_27090C_VA) = 0; }

/* no arguments; the caller's eax passes through */
void small_glue_global_27090c_clear(void) { global_27090c_clear(); guest_return(0); }

int small_writes_global_27090c(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GLOBAL_27090C_VA, sizeof(uint32_t));
}

/* 0x001248F0: the dword at +0x8C of the object at +0x18, plus one when the
 * dword at +0x1C is set. What the object is: not known yet. */
typedef struct { uint8_t unknown_0x00[0x8C]; uint32_t base_count; } CountedTarget;   /* +0x8C */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t target;             /* +0x18  CountedTarget * */
    uint32_t extra;              /* +0x1C */
} CountedOwner;
_Static_assert(offsetof(CountedTarget, base_count) == 0x8C, "CountedTarget layout");
_Static_assert(offsetof(CountedOwner, target) == 0x18, "CountedOwner layout");
_Static_assert(offsetof(CountedOwner, extra) == 0x1C, "CountedOwner layout");

static uint32_t counted_total(const CountedOwner *o)
{
    return GUEST(const CountedTarget, o->target)->base_count + (o->extra != 0 ? 1u : 0u);
}

void small_glue_counted_total(void)
{
    g_eax = counted_total(GUEST(const CountedOwner, g_ecx));
    guest_return(0);
}

/* 0x000CFE50: set an object's value (+0x3C), reset its float at +0x50 to 0.0, and
 * choose its mode: with `held` the flag 0x100 is set in the flag word at +0x46;
 * without it the flags become (flags & 0xFCFF) | 3. What the
 * object is: not known yet. */
#define MODE_FLAG_HELD 0x0100u
#define MODE_FLAGS_MASK 0xFCFFu

typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t value;              /* +0x3C */
    uint8_t  unknown_0x40[6];
    uint16_t flags;              /* +0x46 */
    uint8_t  unknown_0x48[8];
    float    scale;              /* +0x50 */
} ModeObject;
_Static_assert(offsetof(ModeObject, value) == 0x3C, "ModeObject layout");
_Static_assert(offsetof(ModeObject, flags) == 0x46, "ModeObject layout");
_Static_assert(offsetof(ModeObject, scale) == 0x50, "ModeObject layout");

static void mode_object_set(ModeObject *o, uint32_t value, bool held)
{
    o->value = value;
    o->scale = 0.0f;
    if (held)
        o->flags |= MODE_FLAG_HELD;
    else
        o->flags = (uint16_t)((o->flags & MODE_FLAGS_MASK) | 3u);
}

/* thiscall, (value, held byte); the result register ends as value with its low
 * byte replaced by the byte argument */
void small_glue_mode_object_set(void)
{
    uint32_t value = guest_arg(0);
    uint8_t held = (uint8_t)guest_arg(1);

    mode_object_set(GUEST(ModeObject, g_ecx), value, held != 0);
    g_eax = (value & ~0xFFu) | held;
    guest_return(8);
}

int small_writes_mode_object(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ModeObject, value), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ModeObject, flags), sizeof(uint16_t));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(ModeObject, scale), sizeof(float));
}

/* 0x000BB700: field +0xC0 of the object (the link of a pooled object, PooledObject). */
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t field_0xC0; } ObjectWithField0xC0;
_Static_assert(offsetof(ObjectWithField0xC0, field_0xC0) == 0xC0, "ObjectWithField0xC0 layout");

static uint32_t field_0xc0(const ObjectWithField0xC0 *o) { return o->field_0xC0; }

void small_glue_field_0xc0(void) { g_eax = field_0xc0(GUEST(const ObjectWithField0xC0, g_ecx)); guest_return(0); }

/* 0x000E19B0: a virtual method that takes one argument and says no (0). */
void small_glue_zero_1arg(void) { g_eax = 0; guest_return(4); }

/* 0x000E01D0: a virtual method of two arguments that says yes (true). */
static bool always_true(void) { return true; }

void small_glue_true_2args(void)
{
    /* the answer is in al; the rest of eax is the caller's */
    g_eax = (g_eax & ~0xFFu) | always_true();
    guest_return(8);
}

/* 0x000FF100: the object's first dword (a pointer or handle it holds; not yet understood). */
typedef struct { uint32_t first; } FirstDword;

static uint32_t first_dword(const FirstDword *o) { return o->first; }

void small_glue_first_dword(void) { g_eax = first_dword(GUEST(const FirstDword, g_ecx)); guest_return(0); }

/* 0x000FF270: looks an entry up in a table of dwords (at 0x002584F8) by index. */
#define DWORD_TABLE_2584F8_VA 0x002584F8u

static uint32_t dword_table_2584f8(uint32_t index)
{
    return GUEST(const uint32_t, DWORD_TABLE_2584F8_VA)[index];
}

void small_glue_dword_table_2584f8(void) { g_eax = dword_table_2584f8(g_ecx); guest_return(0); }

/* 0x00128B10: the object's dword at +0x24 (unknown meaning; the caller reads it back). */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t field_0x24; } ObjectField24;
_Static_assert(offsetof(ObjectField24, field_0x24) == 0x24, "ObjectField24 layout");

static uint32_t object_field_24(const ObjectField24 *o) { return o->field_0x24; }

void small_glue_object_field_24(void) { g_eax = object_field_24(GUEST(const ObjectField24, g_ecx)); guest_return(0); }

/* 0x00163D00: adds one to the dword at +0x24 (a count; unknown meaning). Returns nothing. */
static void object_field_24_increment(ObjectField24 *o) { o->field_0x24++; }

/* thiscall, no arguments; the caller's eax passes through untouched */
void small_glue_object_field_24_increment(void)
{
    object_field_24_increment(GUEST(ObjectField24, g_ecx));
    guest_return(0);
}

int small_writes_object_field_24_increment(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ObjectField24));
}

/* 0x00181320: the object's dword at +0x0C (unknown meaning). */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t field_0x0C; } ObjectField0C;
_Static_assert(offsetof(ObjectField0C, field_0x0C) == 0x0C, "ObjectField0C layout");

static uint32_t object_field_0c(const ObjectField0C *o) { return o->field_0x0C; }

void small_glue_object_field_0c(void) { g_eax = object_field_0c(GUEST(const ObjectField0C, g_ecx)); guest_return(0); }

/* 0x0003A400: the base-class constructor step of the class whose vtable is at 0x00228A60:
 * puts that vtable in the object's first word and returns the object. */
#define OBJECT_228A60_VTABLE 0x00228A60u

static void object_228a60_set_vtable(VtableOnly *o) { o->vtable = OBJECT_228A60_VTABLE; }

/* thiscall, no arguments; eax = this */
void small_glue_set_vtable_228a60(void)
{
    object_228a60_set_vtable(GUEST(VtableOnly, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int small_writes_set_vtable_228a60(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(VtableOnly));
}

/* 0x000C08F0: stores its argument in the object's dword at +0x2C (unknown meaning). */
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t field_0x2C; } ObjectField2C;
_Static_assert(offsetof(ObjectField2C, field_0x2C) == 0x2C, "ObjectField2C layout");

static void object_field_2c_set(ObjectField2C *o, uint32_t value) { o->field_0x2C = value; }

/* thiscall, (value); eax = value (left there by the original) */
void small_glue_object_field_2c_set(void)
{
    uint32_t value = guest_arg(0);
    object_field_2c_set(GUEST(ObjectField2C, g_ecx), value);
    g_eax = value;
    guest_return(4);
}

int small_writes_object_field_2c_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ObjectField2C));
}

/* 0x000D0430: stores its argument in the object's dword at +0x50 (unknown meaning). */
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t field_0x50; } ObjectField50;
_Static_assert(offsetof(ObjectField50, field_0x50) == 0x50, "ObjectField50 layout");

static void object_field_50_set(ObjectField50 *o, uint32_t value) { o->field_0x50 = value; }

/* thiscall, (value); eax = value (left there by the original) */
void small_glue_object_field_50_set(void)
{
    uint32_t value = guest_arg(0);
    object_field_50_set(GUEST(ObjectField50, g_ecx), value);
    g_eax = value;
    guest_return(4);
}

int small_writes_object_field_50_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ObjectField50));
}

/* 0x0004DAB0: stores its argument in the object's first dword and returns the object. */
static void first_dword_set(FirstDword *o, uint32_t value) { o->first = value; }

/* thiscall, (value); eax = this */
void small_glue_first_dword_set(void)
{
    first_dword_set(GUEST(FirstDword, g_ecx), guest_arg(0));
    g_eax = g_ecx;
    guest_return(4);
}

int small_writes_first_dword_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(FirstDword));
}

/* 0x000D2260: forgets a reference. The object holds two (at +0 and +8);
 * whichever one equals the argument is cleared. */
typedef struct { uint32_t first; uint32_t unknown_0x04; uint32_t second; } TwoReferences;
_Static_assert(offsetof(TwoReferences, second) == 8, "TwoReferences layout");

static void two_references_clear(TwoReferences *o, uint32_t ref)
{
    if (o->first == ref)
        o->first = 0;
    if (o->second == ref)
        o->second = 0;
}

/* thiscall, (reference); eax = reference (left there by the compare) */
void small_glue_two_references_clear(void)
{
    uint32_t ref = guest_arg(0);
    two_references_clear(GUEST(TwoReferences, g_ecx), ref);
    g_eax = ref;
    guest_return(4);
}

int small_writes_two_references_clear(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(TwoReferences));
}

/* 0x00182AA0: constructs a holder of a counted object (the class whose vtable is at
 * 0x0023D960): remembers the target and a flag byte, and counts one more holder on
 * the target (a 16-bit count at +6). Returns the holder. */
#define OBJECT_23D960_VTABLE 0x0023D960u

typedef struct { uint8_t unknown_0x00[6]; uint16_t holders; } HeldTarget;
_Static_assert(offsetof(HeldTarget, holders) == 6, "HeldTarget layout");

typedef struct {
    uint32_t vtable;
    uint32_t unknown_0x04;
    uint32_t target;            /* -> HeldTarget */
    uint8_t  flag;
} TargetHolder;
_Static_assert(offsetof(TargetHolder, flag) == 0x0C, "TargetHolder layout");

static void target_holder_construct(TargetHolder *h, uint32_t target, uint8_t flag)
{
    h->vtable = OBJECT_23D960_VTABLE;
    h->target = target;
    h->flag = flag;
    GUEST(HeldTarget, target)->holders++;
}

/* thiscall, (target, flag); eax = this */
void small_glue_target_holder_construct(void)
{
    target_holder_construct(GUEST(TargetHolder, g_ecx), guest_arg(0), (uint8_t)guest_arg(1));
    g_eax = g_ecx;
    guest_return(8);
}

int small_writes_target_holder_construct(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(TargetHolder));
    return add_write_range(out, max, n, guest_arg(0) + (uint32_t)offsetof(HeldTarget, holders),
                           sizeof(uint16_t));
}

/* 0x00094CB0: clears the seven dwords of the object (an empty record) and returns it. */
typedef struct { uint32_t words[7]; } SevenDwords;

static void seven_dwords_clear(SevenDwords *o) { memset(o, 0, sizeof *o); }

/* thiscall, no arguments; eax = this */
void small_glue_seven_dwords_clear(void)
{
    seven_dwords_clear(GUEST(SevenDwords, g_ecx));
    g_eax = g_ecx;
    guest_return(0);
}

int small_writes_seven_dwords_clear(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(SevenDwords));
}

/* 0x00163D30: take a value (stored at +0x20) and mark the object as having one (+0x24 = 1).
 * Unless the object is already marked converted (+0x10 is 0xFF), the four dwords at the start
 * are then byte-swapped (big-endian to little-endian, or back), and the object is marked
 * converted. Returns whether it swapped, and the last dword's swapped value. */
#define RECORD_CONVERTED 0xFFu
#define RECORD_SWAP_WORDS 4

typedef struct {
    uint32_t words[RECORD_SWAP_WORDS];   /* +0x00 */
    uint32_t converted;                  /* +0x10 */
    uint8_t  unknown_0x14[0x0C];
    uint32_t value;                      /* +0x20 */
    uint32_t has_value;                  /* +0x24 */
} ByteSwapRecord;
_Static_assert(offsetof(ByteSwapRecord, converted) == 0x10, "ByteSwapRecord layout");
_Static_assert(offsetof(ByteSwapRecord, value) == 0x20, "ByteSwapRecord layout");
_Static_assert(offsetof(ByteSwapRecord, has_value) == 0x24, "ByteSwapRecord layout");

static uint32_t swap_bytes_32(uint32_t v)
{
    return (v >> 24) | ((v >> 8) & 0xFF00u) | ((v << 8) & 0xFF0000u) | (v << 24);
}

static bool byte_swap_record_convert(ByteSwapRecord *r, uint32_t value, uint32_t *last_swapped)
{
    r->value = value;
    r->has_value = 1;
    if (r->converted == RECORD_CONVERTED)
        return false;
    for (int i = 0; i < RECORD_SWAP_WORDS; i++) {
        *last_swapped = swap_bytes_32(r->words[i]);
        r->words[i] = *last_swapped;
    }
    r->converted = RECORD_CONVERTED;
    return true;
}

/* thiscall, (value); ret 4. The original swaps through its own argument slot (kept): when it
 * swaps, that slot ends holding the last swapped dword, and so does the result register; when
 * it does not, the result register holds the converted marker. */
void small_glue_byte_swap_record_convert(void)
{
    uint32_t last = 0;
    bool swapped = byte_swap_record_convert(GUEST(ByteSwapRecord, g_ecx), guest_arg(0), &last);
    if (swapped)
        GUEST_U32(g_esp + 4u) = last;
    g_eax = swapped ? last : RECORD_CONVERTED;
    guest_return(4);
}

int small_writes_byte_swap_record_convert(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(ByteSwapRecord));
    return add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
}

/* 0x001009A0: the value after this one (this + 1); the "object" is a plain number. */
static uint32_t successor(uint32_t value) { return value + 1u; }

void small_glue_successor(void) { g_eax = successor(g_ecx); guest_return(0); }

/* 0x0011EFA0: the address of the block 0x44 bytes into the object this one points at. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t target; } HasEmbeddedBlock;
_Static_assert(offsetof(HasEmbeddedBlock, target) == 0x14, "HasEmbeddedBlock layout");
enum { EMBEDDED_BLOCK_OFFSET = 0x44 };

static uint32_t embedded_block_address(const HasEmbeddedBlock *o) { return o->target + EMBEDDED_BLOCK_OFFSET; }

void small_glue_embedded_block_address(void) { g_eax = embedded_block_address(GUEST(const HasEmbeddedBlock, g_ecx)); guest_return(0); }

/* 0x000B0DA0: remember a pair of values (this and the caller's second value) in the two
 * globals at 0x00270904 and 0x00270908. What they are for: not yet known. */
#define SAVED_PAIR_VA 0x00270904u

typedef struct { uint32_t first, second; } SavedPair;

static void saved_pair_set(SavedPair *p, uint32_t first, uint32_t second)
{
    p->first = first;
    p->second = second;
}

/* fastcall-style: the two values come in the first two scratch registers; no result
 * (the caller's eax passes through), no arguments. */
void small_glue_saved_pair_set(void)
{
    saved_pair_set(GUEST(SavedPair, SAVED_PAIR_VA), g_ecx, g_edx);
    guest_return(0);
}

int small_writes_saved_pair_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, SAVED_PAIR_VA, sizeof(SavedPair));
}

/* 0x000D0AA0: the value of the global at 0x002789AC. */
#define GLOBAL_2789AC_VA 0x002789ACu

static uint32_t global_2789ac(void) { return GUEST_U32(GLOBAL_2789AC_VA); }

void small_glue_global_2789ac(void) { g_eax = global_2789ac(); guest_return(0); }

/* 0x00114740: clear a pair of dwords (set both to zero). */
typedef struct { uint32_t first, second; } ClearedPair;

static void cleared_pair_clear(ClearedPair *p)
{
    p->first = 0;
    p->second = 0;
}

/* thiscall, no arguments; no result (the caller's eax passes through). */
void small_glue_cleared_pair_clear(void)
{
    cleared_pair_clear(GUEST(ClearedPair, g_ecx));
    guest_return(0);
}

int small_writes_cleared_pair(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ClearedPair));
}

/* 0x0007E6A0: the flag byte at +0x15C of the object. */
typedef struct { uint8_t unknown_0x00[0x15C]; uint8_t flag; } HasFlag15C;
_Static_assert(offsetof(HasFlag15C, flag) == 0x15C, "HasFlag15C layout");

static uint8_t flag_15c(const HasFlag15C *o) { return o->flag; }

/* thiscall, no arguments; al = the byte (the rest of eax is the caller's). */
void small_glue_flag_15c(void)
{
    g_eax = (g_eax & ~0xFFu) | flag_15c(GUEST(const HasFlag15C, g_ecx));
    guest_return(0);
}

/* 0x000A7450: set the dword at +0x84 of the object to zero. */
typedef struct { uint8_t unknown_0x00[0x84]; uint32_t field_0x84; } ClearsField84;
_Static_assert(offsetof(ClearsField84, field_0x84) == 0x84, "ClearsField84 layout");

static void field_84_clear(ClearsField84 *o) { o->field_0x84 = 0; }

/* thiscall, no arguments; no result (the caller's eax passes through). */
void small_glue_field_84_clear(void)
{
    field_84_clear(GUEST(ClearsField84, g_ecx));
    guest_return(0);
}

int small_writes_field_84_clear(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ClearsField84));
}

/* 0x0006BD10: the flag byte at +0x38 of the object the global at 0x0024883C points to. */
#define GLOBAL_24883C_VA 0x0024883Cu

typedef struct { uint8_t unknown_0x00[0x38]; uint8_t flag; } Global24883C;
_Static_assert(offsetof(Global24883C, flag) == 0x38, "Global24883C layout");

static uint8_t global_24883c_flag(void)
{
    return GUEST(const Global24883C, GUEST_U32(GLOBAL_24883C_VA))->flag;
}

/* no arguments; al = the byte, and the rest of eax keeps the object's address (the original
 * loads the byte into the low byte of the register that held the pointer). */
void small_glue_global_24883c_flag(void)
{
    g_eax = (GUEST_U32(GLOBAL_24883C_VA) & ~0xFFu) | global_24883c_flag();
    guest_return(0);
}

/* 0x000FBC80: the address 0x002350F8 (a constant the original loads into the result). */
enum { CONST_ADDRESS_2350F8 = 0x002350F8 };

static uint32_t const_address_2350f8(void) { return CONST_ADDRESS_2350F8; }

void small_glue_const_address_2350f8(void) { g_eax = const_address_2350f8(); guest_return(0); }

/* 0x00121CB0: store the argument in the dword at +4 of the object. */
typedef struct { uint32_t unknown_0x00; uint32_t value; } HoldsValue04;
_Static_assert(offsetof(HoldsValue04, value) == 0x04, "HoldsValue04 layout");

static void value_04_set(HoldsValue04 *o, uint32_t value) { o->value = value; }

/* thiscall, (value); ret 4; the result register ends holding the value. */
void small_glue_value_04_set(void)
{
    uint32_t value = guest_arg(0);
    value_04_set(GUEST(HoldsValue04, g_ecx), value);
    g_eax = value;
    guest_return(4);
}

int small_writes_value_04_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(HoldsValue04));
}

/* 0x0012A9E0: field +0x0C of the object the dword at +4 of this points to. */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t field_0x0c; } Target0C;
typedef struct { uint32_t unknown_0x00; uint32_t target; } PointsToTarget0C;
_Static_assert(offsetof(Target0C, field_0x0c) == 0x0C, "Target0C layout");
_Static_assert(offsetof(PointsToTarget0C, target) == 0x04, "PointsToTarget0C layout");

static uint32_t target_field_0c(const PointsToTarget0C *o)
{
    return GUEST(const Target0C, o->target)->field_0x0c;
}

void small_glue_target_field_0c(void)
{
    g_eax = target_field_0c(GUEST(const PointsToTarget0C, g_ecx));
    guest_return(0);
}

/* 0x0011BA70: field +4 of the object the dword at +0x18 of this points to. */
typedef struct { uint32_t unknown_0x00; uint32_t field_0x04; } Target04;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t target; } PointsToTarget04;
_Static_assert(offsetof(Target04, field_0x04) == 0x04, "Target04 layout");
_Static_assert(offsetof(PointsToTarget04, target) == 0x18, "PointsToTarget04 layout");

static uint32_t target_field_04(const PointsToTarget04 *o)
{
    return GUEST(const Target04, o->target)->field_0x04;
}

void small_glue_target_field_04(void)
{
    g_eax = target_field_04(GUEST(const PointsToTarget04, g_ecx));
    guest_return(0);
}

/* 0x00132040: field +4 of the object the global at 0x00286884 points to. */
#define GLOBAL_286884_VA 0x00286884u

static uint32_t global_286884_field_04(void)
{
    return GUEST(const Target04, GUEST_U32(GLOBAL_286884_VA))->field_0x04;
}

void small_glue_global_286884_field_04(void) { g_eax = global_286884_field_04(); guest_return(0); }

/* 0x00112EA0: the dword at +0x14 of the object. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t field_0x14; } HoldsField14;
_Static_assert(offsetof(HoldsField14, field_0x14) == 0x14, "HoldsField14 layout");

static uint32_t field_14(const HoldsField14 *o) { return o->field_0x14; }

void small_glue_field_14(void) { g_eax = field_14(GUEST(const HoldsField14, g_ecx)); guest_return(0); }

/* 0x000BA030: the size in bytes of one element of a described kind (the 16-bit kind at +0x0A):
 * from the table of sizes at 0x002312B0 (the nested kind, 0x15, has none: its size is the
 * dword at +0x14 of the description its +0x04 points at). Returns the size. */
#define ELEMENT_SIZE_TABLE_VA 0x002312B0u
#define ELEMENT_KIND_NESTED   0x15u

typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t nested;             /* +0x04  the nested description */
    uint8_t  unknown_0x08[2];
    uint16_t kind;               /* +0x0A */
} ElementDescription;
_Static_assert(offsetof(ElementDescription, nested) == 0x04, "ElementDescription layout");
_Static_assert(offsetof(ElementDescription, kind) == 0x0A, "ElementDescription layout");

static uint32_t element_size(const ElementDescription *d)
{
    if (d->kind == ELEMENT_KIND_NESTED)
        return field_14(GUEST(const HoldsField14, d->nested));
    return GUEST(const uint32_t, ELEMENT_SIZE_TABLE_VA)[d->kind];
}

void small_glue_element_size(void) { g_eax = element_size(GUEST(const ElementDescription, g_ecx)); guest_return(0); }

/* 0x000BA010 / 0x000BA020: the 16-bit field at +0x0A of the object, zero-extended / sign-extended
 * to the full result register. */
typedef struct { uint8_t unknown_0x00[0x0A]; uint16_t field_0x0a; } HoldsWord0A;
_Static_assert(offsetof(HoldsWord0A, field_0x0a) == 0x0A, "HoldsWord0A layout");

static uint32_t word_0a_unsigned(const HoldsWord0A *o) { return o->field_0x0a; }
static int32_t word_0a_signed(const HoldsWord0A *o) { return (int16_t)o->field_0x0a; }

void small_glue_word_0a_unsigned(void)
{
    g_eax = word_0a_unsigned(GUEST(const HoldsWord0A, g_ecx));
    guest_return(0);
}

void small_glue_word_0a_signed(void)
{
    g_eax = (uint32_t)word_0a_signed(GUEST(const HoldsWord0A, g_ecx));
    guest_return(0);
}

/* 0x000D8210: ask the sub-object at +0x24 of the object the global at 0x00250A9C points to
 * (0x000D9A10: its field at +8 when the flag is set, else the one at +0x0C) -- the flag is the
 * caller's own register value, passed on as the argument. */
#define GLOBAL_250A9C_VA 0x00250A9Cu
#define SELECT_FIELD_VA  0x000D9A10u

typedef struct { uint8_t unknown_0x00[0x24]; uint8_t selector[1]; } Global250A9C;
_Static_assert(offsetof(Global250A9C, selector) == 0x24, "Global250A9C layout");

static uint32_t global_250a9c_selected(uint32_t flag)
{
    uint32_t object = GUEST_U32(GLOBAL_250A9C_VA);
    return guest_thiscall(SELECT_FIELD_VA, object + (uint32_t)offsetof(Global250A9C, selector), 1, &flag);
}

/* no own arguments: the caller's ecx is pushed as the argument; the result is the callee's. */
void small_glue_global_250a9c_selected(void)
{
    g_eax = global_250a9c_selected(g_ecx);
    guest_return(0);
}

/* 0x0007E490: the same question put to the sub-object at +0x308: a tail jump to 0x00058690,
 * which goes on (0x0012B5E0) to the float "the +0x5C of the part at +0x18, plus the +0x6C
 * of the owner at +4" (single precision, on the x87). */
#define SUB_OBJECT_VALUE_VA 0x00058690u

typedef struct { uint8_t unknown_0x00[0x308]; uint8_t sub_object[1]; } HasEmbedded;
_Static_assert(offsetof(HasEmbedded, sub_object) == 0x308, "HasEmbedded layout");

static double part_plus_owner_sum(uint32_t self)
{
    guest_thiscall(SUB_OBJECT_VALUE_VA, self + (uint32_t)offsetof(HasEmbedded, sub_object), 0, NULL);
    return guest_pop_st0();
}

/* thiscall, no arguments; the result is on the x87 stack. */
void small_glue_part_plus_owner_sum(void)
{
    guest_return_st0(part_plus_owner_sum(g_ecx));
    guest_return(0);
}

/* ---------------------------------------------------------------- batch: accessors and forwarders */

/* 0x00060260: the word at +0x128 of the object (what it is: not yet known). */
typedef struct { uint8_t unknown_0x00[0x128]; uint32_t field_0x128; } HasField128;
_Static_assert(offsetof(HasField128, field_0x128) == 0x128, "HasField128 layout");

static uint32_t field_0x128_of(const HasField128 *o) { return o->field_0x128; }

void small_glue_field_0x128(void)
{
    g_eax = field_0x128_of(GUEST(const HasField128, g_ecx));
    guest_return(0);
}

/* 0x00029A00: the word at +4 of the object. */
typedef struct { uint32_t unknown_0x00; uint32_t field_0x04; } HasField04Word;

static uint32_t field_0x04_word_of(const HasField04Word *o) { return o->field_0x04; }

void small_glue_field_0x04_word(void)
{
    g_eax = field_0x04_word_of(GUEST(const HasField04Word, g_ecx));
    guest_return(0);
}

/* 0x000508A0: the byte at +0xC4 of the object. */
typedef struct { uint8_t unknown_0x00[0xC4]; uint8_t field_0xC4; } HasByteC4;
_Static_assert(offsetof(HasByteC4, field_0xC4) == 0xC4, "HasByteC4 layout");

static uint8_t byte_c4_of(const HasByteC4 *o) { return o->field_0xC4; }

/* thiscall; the result is in al, the rest of eax is the caller's (a byte move) */
void small_glue_byte_c4(void)
{
    uint8_t value = byte_c4_of(GUEST(const HasByteC4, g_ecx));
    g_eax = (g_eax & ~0xFFu) | value;
    guest_return(0);
}

/* 0x0004F540: always false. */
static bool always_false(void) { return false; }

/* the result is in al (cleared), the rest of eax is the caller's */
void small_glue_always_false(void)
{
    g_eax = (g_eax & ~0xFFu) | (always_false() ? 1u : 0u);
    guest_return(0);
}

/* 0x00076DB0: the address of the sub-object embedded at +0x70. */
typedef struct { uint8_t unknown_0x00[0x70]; uint8_t sub_object[1]; } HasSubObject70;
_Static_assert(offsetof(HasSubObject70, sub_object) == 0x70, "HasSubObject70 layout");

static uint32_t sub_object_70_address(uint32_t self)
{
    return self + (uint32_t)offsetof(HasSubObject70, sub_object);
}

void small_glue_sub_object_70_address(void)
{
    g_eax = sub_object_70_address(g_ecx);
    guest_return(0);
}

/* 0x00012040: the first word of the object that has this sub-object embedded at +0x98
 * (ecx points at the sub-object). */
typedef struct { uint32_t first; uint8_t unknown_0x04[0x94]; uint8_t sub_object[1]; } HasSubObject98;
_Static_assert(offsetof(HasSubObject98, sub_object) == 0x98, "HasSubObject98 layout");

static uint32_t owner_of_sub_98_first_word(uint32_t sub_object)
{
    return GUEST(const HasSubObject98, sub_object - (uint32_t)offsetof(HasSubObject98, sub_object))->first;
}

void small_glue_owner_of_sub_98_first_word(void)
{
    g_eax = owner_of_sub_98_first_word(g_ecx);
    guest_return(0);
}

/* 0x0003C650: a tail jump to the empty method 0x00029B30 (it returns nothing; the result
 * register is the caller's, left alone). */
#define EMPTY_METHOD_VA 0x00029B30u

static void forward_to_empty_method(uint32_t self)
{
    guest_thiscall(EMPTY_METHOD_VA, self, 0, NULL);
}

void small_glue_forward_to_empty_method(void)
{
    forward_to_empty_method(g_ecx);
    guest_return(0);
}

/* 0x0007D430: a tail jump to 0x00128B20 (child_24_has_8: does the object at +0x24 have a
 * word at +8), whose result it returns. */
#define CHILD_24_HAS_8_VA 0x00128B20u

static uint32_t forward_to_child_24_has_8(uint32_t self)
{
    return guest_thiscall(CHILD_24_HAS_8_VA, self, 0, NULL);
}

void small_glue_forward_to_child_24_has_8(void)
{
    g_eax = forward_to_child_24_has_8(g_ecx);
    guest_return(0);
}

/* 0x000122C0: the object that has this sub-object embedded at +0xBC: step back to it and
 * ask 0x0004F510 (returns its own this). */
#define SELF_METHOD_VA 0x0004F510u

typedef struct { uint8_t unknown_0x00[0xBC]; uint8_t sub_object[1]; } HasSubObjectBC;
_Static_assert(offsetof(HasSubObjectBC, sub_object) == 0xBC, "HasSubObjectBC layout");

static uint32_t owner_of_sub_bc(uint32_t sub_object)
{
    return guest_thiscall(SELF_METHOD_VA, sub_object - (uint32_t)offsetof(HasSubObjectBC, sub_object), 0, NULL);
}

void small_glue_owner_of_sub_bc(void)
{
    g_eax = owner_of_sub_bc(g_ecx);
    guest_return(0);
}

/* 0x0003FE00: the word at +8 of the object. */
typedef struct { uint32_t unknown_0x00[2]; uint32_t field_0x08; } HasField08Word;

static uint32_t field_0x08_word_of(const HasField08Word *o) { return o->field_0x08; }

void small_glue_field_0x08_word(void)
{
    g_eax = field_0x08_word_of(GUEST(const HasField08Word, g_ecx));
    guest_return(0);
}


/* ================================================== easy batch 9 (issue 057) */

/* 0x0007F370: a byte flag at +0x140 of a virtual method's object. Returned in
 * the low byte of eax; the glue leaves the rest as the caller had it. */
typedef struct { uint8_t unknown_0x00[0x140]; uint8_t flag; } FlagByte140;
_Static_assert(offsetof(FlagByte140, flag) == 0x140, "FlagByte140 layout");

static uint8_t flag_byte_140(const FlagByte140 *o) { return o->flag; }

void small_glue_flag_byte_140(void)
{
    g_eax = (g_eax & ~0xFFu) | flag_byte_140(GUEST(FlagByte140, g_ecx));
    guest_return(0);
}

/* 0x00117310: set flag bit 0x10 in the word at +0xA8 of the object. */
typedef struct { uint8_t unknown_0x00[0xA8]; uint32_t flags; } FlagsA8;
_Static_assert(offsetof(FlagsA8, flags) == 0xA8, "FlagsA8 layout");
enum { FLAGS_A8_BIT_10 = 0x10 };

static void flags_a8_set_10(FlagsA8 *o) { o->flags |= FLAGS_A8_BIT_10; }

void small_glue_flags_a8_set_10(void) { flags_a8_set_10(GUEST(FlagsA8, g_ecx)); guest_return(0); }

int small_writes_flags_a8(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(FlagsA8, flags), sizeof(uint32_t));
}

/* Constant getters (virtual methods). */
static uint32_t const_minus_1(void) { return 0xFFFFFFFFu; }   /* 0x000B7360 */
static uint32_t const_2(void)       { return 2; }              /* 0x000C1730 */
static uint32_t const_0x80(void)    { return 0x80; }           /* 0x000C2850 */
void small_glue_const_minus_1(void) { g_eax = const_minus_1(); guest_return(0); }
void small_glue_const_2(void)       { g_eax = const_2(); guest_return(0); }
void small_glue_const_0x80(void)    { g_eax = const_0x80(); guest_return(0); }

/* 0x000990D0: a byte field at +0x34, returned in the low byte of eax. */
typedef struct { uint8_t unknown_0x00[0x34]; uint8_t value; } ByteField34;
_Static_assert(offsetof(ByteField34, value) == 0x34, "ByteField34 layout");

static uint8_t byte_field_34(const ByteField34 *o) { return o->value; }

void small_glue_byte_field_34(void)
{
    g_eax = (g_eax & ~0xFFu) | byte_field_34(GUEST(ByteField34, g_ecx));
    guest_return(0);
}

/* 0x0012B880: the dword at +0x18 of the object. */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t value; } DwordField18;
_Static_assert(offsetof(DwordField18, value) == 0x18, "DwordField18 layout");

static uint32_t dword_field_18(const DwordField18 *o) { return o->value; }

void small_glue_dword_field_18(void) { g_eax = dword_field_18(GUEST(DwordField18, g_ecx)); guest_return(4); }

/* 0x000CFD30: clear the dword at +4 of the object. */
typedef struct { uint32_t unknown_0x00; uint32_t value; } ClearField4;

static void clear_field_4(ClearField4 *o) { o->value = 0; }

void small_glue_clear_field_4(void) { clear_field_4(GUEST(ClearField4, g_ecx)); guest_return(4); }

int small_writes_clear_field_4(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ClearField4, value), sizeof(uint32_t));
}

/* 0x000CFD90: construct the 0x00232A6C object over a pair of signed 16-bit
 * values (the argument points at them): the vtable, zeroed state, two unit
 * scales, the source pointer, and the pair as floats. Returns the object. */
#define OBJECT_232A6C_VTABLE 0x00232A6Cu

typedef struct { int16_t first; int16_t second; } ShortPair;
typedef struct {
    uint32_t vtable;             /* +0x00 */
    float    zero_0x04[7];       /* +0x04 .. +0x1C */
    float    scale_0x20;         /* +0x20  1.0 */
    float    scale_0x24;         /* +0x24  1.0 */
    float    zero_0x28;          /* +0x28 */
    uint8_t  unknown_0x2C[0x0C];
    float    scale_0x38;         /* +0x38  1.0 */
    uint32_t field_0x3C;         /* +0x3C  0 */
    uint32_t source;             /* +0x40  the ShortPair the object was built over */
    uint16_t field_0x44;         /* +0x44  0 */
    uint16_t field_0x46;         /* +0x46  0 */
    float    first;              /* +0x48 */
    float    second;             /* +0x4C */
} Object232A6C;
_Static_assert(offsetof(Object232A6C, scale_0x20) == 0x20, "Object232A6C layout");
_Static_assert(offsetof(Object232A6C, zero_0x28) == 0x28, "Object232A6C layout");
_Static_assert(offsetof(Object232A6C, scale_0x38) == 0x38, "Object232A6C layout");
_Static_assert(offsetof(Object232A6C, source) == 0x40, "Object232A6C layout");
_Static_assert(offsetof(Object232A6C, first) == 0x48, "Object232A6C layout");
_Static_assert(sizeof(Object232A6C) == 0x50, "Object232A6C size");

static void object_232a6c_init(Object232A6C *o, uint32_t source)
{
    const ShortPair *pair = GUEST(const ShortPair, source);
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    int i;
    o->vtable = OBJECT_232A6C_VTABLE;
    for (i = 0; i < 7; i++)
        o->zero_0x04[i] = 0.0f;
    o->zero_0x28 = 0.0f;
    o->scale_0x20 = one;
    o->scale_0x24 = one;
    o->scale_0x38 = one;
    o->field_0x3C = 0;
    o->source = source;
    o->field_0x44 = 0;
    o->field_0x46 = 0;
    o->first = (float)pair->first;
    o->second = (float)pair->second;
}

void small_glue_construct_232a6c(void)
{
    uint32_t self = g_ecx;
    object_232a6c_init(GUEST(Object232A6C, self), guest_arg(0));
    g_eax = self;
    guest_return(4);
}

int small_writes_construct_232a6c(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(Object232A6C));
}

/* 0x000DB290: the slot a message selects in the record set that owns the
 * message's record: the set's slot[message word & 7]. */
static uint32_t record_set_message_slot(uint32_t system, uint32_t message)
{
    const RecordSet *set = GUEST(const RecordSet, record40_owner(system, message));
    return set->slot[GUEST_U32(message) & 7];
}

void small_glue_record_set_message_slot(void)
{
    g_eax = record_set_message_slot(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x00035040: clear the byte at +0x7C of the object (what it means is not known yet).
 * The caller's eax passes through. */
typedef struct { uint8_t unknown_0x00[0x7C]; uint8_t flag; } ByteFlag7C;   /* +0x7C */
_Static_assert(offsetof(ByteFlag7C, flag) == 0x7C, "ByteFlag7C layout");

static void byte_flag_7c_clear(ByteFlag7C *o) { o->flag = 0; }

void small_glue_byte_flag_7c_clear(void) { byte_flag_7c_clear(GUEST(ByteFlag7C, g_ecx)); guest_return(0); }

int small_writes_byte_flag_7c(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(ByteFlag7C));
}

/* 0x0011D550: a virtual method of no arguments that says yes (true). */
static bool always_yes(void) { return true; }

void small_glue_true_0args(void)
{
    /* the answer is in al; the rest of eax is the caller's (no static caller reads it) */
    g_eax = (g_eax & ~0xFFu) | always_yes();
    guest_return(0);
}

/* 0x0011C750: a virtual method of no arguments that answers 1 (the whole result, not only
 * its low byte). */
static uint32_t always_one(void) { return 1; }

void small_glue_always_one(void) { g_eax = always_one(); guest_return(0); }

/* 0x00081850: the value of the object the owner holds at +0x130, as the routine at
 * 0x00082330 reads it (a float at +0x14 of the object that one holds at +0x0C): the
 * result, on the x87 stack, is that routine's. */
typedef struct { uint8_t unknown_0x00[0x130]; uint32_t inner; } InnerHolder;   /* +0x130 */
_Static_assert(offsetof(InnerHolder, inner) == 0x130, "InnerHolder layout");
#define INNER_VALUE_VA 0x00082330u

static double inner_value_of(const InnerHolder *h)
{
    guest_thiscall(INNER_VALUE_VA, h->inner, 0, NULL);
    return guest_pop_st0();
}

void small_glue_inner_value(void)
{
    guest_return_st0(inner_value_of(GUEST(const InnerHolder, g_ecx)));
    guest_return(0);
}

/* ------------------------------------------- batch: easy vtable getters (057) */

/* Constant getters (virtual: a class's kind). Each is its own routine. */
static uint32_t const_8(void)    { return 8; }       /* 0x001A5E50 */
static uint32_t const_9(void)    { return 9; }       /* 0x00184940 */
static uint32_t const_10(void)   { return 10; }      /* 0x00185910 */
static uint32_t const_12(void)   { return 12; }      /* 0x00184460 */
static uint32_t const_17(void)   { return 0x11; }    /* 0x00163630 */
void small_glue_const_8(void)  { g_eax = const_8();  guest_return(0); }
void small_glue_const_9(void)  { g_eax = const_9();  guest_return(0); }
void small_glue_const_10(void) { g_eax = const_10(); guest_return(0); }
void small_glue_const_12(void) { g_eax = const_12(); guest_return(0); }
void small_glue_const_17(void) { g_eax = const_17(); guest_return(0); }

/* 0x000C00C0: the address 0x00270B14 (a constant the original loads into the result). */
enum { CONST_ADDRESS_270B14 = 0x00270B14 };
static uint32_t const_address_270b14(void) { return CONST_ADDRESS_270B14; }
void small_glue_const_address_270b14(void) { g_eax = const_address_270b14(); guest_return(0); }

/* 0x0017BC20: the value of the global at 0x002871F8. */
#define GLOBAL_2871F8_VA 0x002871F8u
static uint32_t global_2871f8(void) { return GUEST_U32(GLOBAL_2871F8_VA); }
void small_glue_global_2871f8(void) { g_eax = global_2871f8(); guest_return(0); }

/* 0x00164CB0: the dword at +0x10 of the object. */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t field_0x10; } Dword10;
_Static_assert(offsetof(Dword10, field_0x10) == 0x10, "Dword10 layout");
static uint32_t dword_10(const Dword10 *o) { return o->field_0x10; }
void small_glue_dword_10(void) { g_eax = dword_10(GUEST(Dword10, g_ecx)); guest_return(0); }

/* 0x001AA330: the address of the member at +0x90. */
typedef struct { uint8_t unknown_0x00[0x90]; uint8_t member_0x90[1]; } HasMember90;
_Static_assert(offsetof(HasMember90, member_0x90) == 0x90, "HasMember90 layout");
static uint32_t member_90_address(uint32_t self) { return self + (uint32_t)offsetof(HasMember90, member_0x90); }
void small_glue_addr_90(void) { g_eax = member_90_address(g_ecx); guest_return(0); }

/* 0x00011F30: the address of the member at +0x38 of the child at +0x10. */
typedef struct { uint8_t unknown_0x00[0x38]; uint8_t member_0x38[1]; } HasMember38;
_Static_assert(offsetof(HasMember38, member_0x38) == 0x38, "HasMember38 layout");
static uint32_t child_member_38_address(const HasChild10 *o)
{
    return o->child + (uint32_t)offsetof(HasMember38, member_0x38);
}
void small_glue_child_10_plus_38(void) { g_eax = child_member_38_address(GUEST(HasChild10, g_ecx)); guest_return(0); }

/* Class flag words: one of the two globals with the class's own bits added. */
/* 0x00043440: the flag word at 0x00235C84 with bits 0x10101 added. */
static uint32_t flags_235c84_10101(void) { return GUEST_U32(FLAGS_235C84_VA) | 0x10101u; }
void small_glue_flags_235c84_10101(void) { g_eax = flags_235c84_10101(); guest_return(0); }

/* 0x0007F3D0: the flag word at 0x00235C80 with bits 0x10040B00 added. */
static uint32_t flags_235c80_10040b00(void) { return GUEST_U32(FLAGS_235C80_VA) | 0x10040B00u; }
void small_glue_flags_235c80_10040b00(void) { g_eax = flags_235c80_10040b00(); guest_return(0); }

/* 0x00087F70: the flag word at 0x00235C80 with bits 0x20040100 added. */
static uint32_t flags_235c80_20040100(void) { return GUEST_U32(FLAGS_235C80_VA) | 0x20040100u; }
void small_glue_flags_235c80_20040100(void) { g_eax = flags_235c80_20040100(); guest_return(0); }

/* 0x0006B810: field +0xBF8 of the object the owner (at +0x4A28) points to. */
typedef struct { uint8_t unknown_0x00[0xBF8]; uint32_t field_0xBF8; } Owner4A28Target;
typedef struct { uint8_t unknown_0x00[0x4A28]; uint32_t owner; } HasOwner4A28;
_Static_assert(offsetof(Owner4A28Target, field_0xBF8) == 0xBF8, "Owner4A28Target layout");
_Static_assert(offsetof(HasOwner4A28, owner) == 0x4A28, "HasOwner4A28 layout");
static uint32_t owner_field_bf8(const HasOwner4A28 *o)
{
    return GUEST(const Owner4A28Target, o->owner)->field_0xBF8;
}
void small_glue_owner_field_bf8(void) { g_eax = owner_field_bf8(GUEST(HasOwner4A28, g_ecx)); guest_return(0); }

/* 0x0007E2A0: store the argument in the dword at +0x338; the stored value stays in the result. */
typedef struct { uint8_t unknown_0x00[0x338]; uint32_t field_0x338; } Dword338;
_Static_assert(offsetof(Dword338, field_0x338) == 0x338, "Dword338 layout");
static uint32_t set_field_338(Dword338 *o, uint32_t v) { o->field_0x338 = v; return v; }
void small_glue_set_field_338(void) { g_eax = set_field_338(GUEST(Dword338, g_ecx), guest_arg(0)); guest_return(4); }
int small_writes_set_field_338(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Dword338, field_0x338), sizeof(uint32_t));
}

/* 0x000740B0: a message with the crc 0x768FCBA6 and four payload words, stored at +0x08,
 * +0x10, +0x0C and +0x14 for the arguments in the order 0, 1, 2, 3: the base message, then
 * the payload and its vtable set again (the same one). Returns the message. */
#define MESSAGE_768F_CRC 0x768FCBA6u

typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint32_t crc;                /* +0x04 */
    uint32_t first;              /* +0x08 */
    uint32_t third;              /* +0x0C */
    uint32_t second;             /* +0x10 */
    uint32_t fourth;             /* +0x14 */
} FourWordMessage;
_Static_assert(offsetof(FourWordMessage, fourth) == 0x14, "FourWordMessage layout");

static void four_word_message_init(uint32_t self, const uint32_t payload[4])
{
    FourWordMessage *m = GUEST(FourWordMessage, self);
    object_229c38_init(GUEST(Object229C38, self), MESSAGE_768F_CRC);
    m->first = payload[0];
    m->fourth = payload[3];
    m->vtable = OBJECT_229C38_VTABLE;
    m->third = payload[2];
    m->second = payload[1];
}

/* Thiscall, ret 16: ecx = the message; four stack arguments. eax = the message. */
void small_glue_four_word_message_init(void)
{
    uint32_t self = g_ecx;
    const uint32_t payload[4] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    four_word_message_init(self, payload);
    g_eax = self;
    guest_return(16);
}

int small_writes_four_word_message(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(FourWordMessage));
}
