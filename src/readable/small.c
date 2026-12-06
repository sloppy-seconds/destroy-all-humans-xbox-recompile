/*
 * Very small routines: empty bodies and one-line accessors. Each is called
 * from dozens of places, so a name of our own for it makes those callers
 * readable.
 */
#include "readable.h"
#include <string.h>

/* 0x00029B30: does nothing (`ret`). Called directly from 129 places --
 * most likely an empty method the compiler kept out of line. */
void small_glue_nothing(void)
{
    guest_return(0);
}

/* 0x000DAAF0: field +0x24 of the object the global at 0x00250B6C points to.
 * No arguments. What the object is: not yet known -- name it when it is. */
#define GLOBAL_250B6C_VA 0x00250B6Cu

typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t field_0x24;
} Global250B6C;

static uint32_t global_250b6c_field_24(void)
{
    return GUEST(const Global250B6C, GUEST_U32(GLOBAL_250B6C_VA))->field_0x24;
}

void small_glue_global_250b6c_field_24(void)
{
    g_eax = global_250b6c_field_24();
    guest_return(0);
}

int small_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x000FBCB0: the value of the global at 0x00285DA4. */
void small_glue_global_285da4(void)
{
    g_eax = GUEST_U32(0x00285DA4u);
    guest_return(0);
}

/* 0x000D8110: field +0xFC of the object the global at 0x00250A9C points to. */
void small_glue_global_250a9c_field_fc(void)
{
    g_eax = GUEST_U32(GUEST_U32(0x00250A9Cu) + 0xFCu);
    guest_return(0);
}

/* 0x00041730: set the first dword of the object to 1; returns the object. */
void small_glue_set_first_to_one(void)
{
    GUEST_U32(g_ecx) = 1;
    g_eax = g_ecx;
    guest_return(0);
}

/* 0x0003A390: store a value at +0x0C and set the byte flag at +0x10. */
typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t value;              /* +0x0C */
    uint8_t  has_value;          /* +0x10 */
} ValueSlot;

void small_glue_set_value(void)
{
    ValueSlot *slot = GUEST(ValueSlot, g_ecx);
    slot->has_value = 1;
    slot->value = guest_arg(0);
    guest_return(4);
}

/* 0x00111440: construct a two-word object: its vtable (0x00229C38) and one
 * field from the argument. Returns the object. */
typedef struct {
    uint32_t vtable;
    uint32_t field_0x04;
} Object229C38;

void small_glue_construct_229c38(void)
{
    Object229C38 *o = GUEST(Object229C38, g_ecx);
    o->vtable = 0x00229C38u;
    o->field_0x04 = guest_arg(0);
    g_eax = g_ecx;
    guest_return(4);
}

int small_writes_ecx_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 4; return 1; }
int small_writes_ecx_8(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 8; return 1; }
int small_writes_value_slot(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0x0C; out[0].len = 5; return 1; }

/* ------------------------------------------------ batch 14: small methods
 * Getters and predicates, most of them virtual (called through vtables).
 * The names say what they read; what the fields mean is not known yet. */

void small_glue_float_1c(void)    { guest_return(0); guest_return_st0(*GUEST(float, g_ecx + 0x1C)); }  /* 0x00012070 */
void small_glue_dword_50(void)    { g_eax = GUEST_U32(g_ecx + 0x50); guest_return(0); }               /* 0x000120F0 */
void small_glue_nonzero_40(void)  { g_eax = GUEST_U32(g_ecx + 0x40) != 0; guest_return(0); }          /* 0x00066820 */
void small_glue_zero_word_28(void){ g_eax = *GUEST(uint16_t, g_ecx + 0x28) == 0; guest_return(0); }   /* 0x00066830 */
void small_glue_nonzero_10c(void) { g_eax = GUEST_U32(g_ecx + 0x10C) != 0; guest_return(0); }         /* 0x0008C1B0 */
void small_glue_addr_334(void)    { g_eax = g_ecx + 0x334; guest_return(0); }                         /* 0x00017510 */
void small_glue_const_7(void)     { g_eax = 7; guest_return(0); }                                     /* 0x000C2270 */
void small_glue_const_5(void)     { g_eax = 5; guest_return(0); }                                     /* 0x000C2370 */

/* 0x00011F20: the address of +0x2C inside the object that +0x10 points to. */
void small_glue_child_10_plus_2c(void) { g_eax = GUEST_U32(g_ecx + 0x10) + 0x2C; guest_return(0); }

/* 0x0012AA40: field +0x28 of the object that +0x04 points to. */
void small_glue_parent_4_field_28(void) { g_eax = GUEST_U32(GUEST_U32(g_ecx + 4) + 0x28); guest_return(0); }

/* 0x000DB270: field +0x4B4 of the object at +0x4A28, or 0 without one. */
void small_glue_owner_4a28_field_4b4(void)
{
    uint32_t p = GUEST_U32(g_ecx + 0x4A28);
    g_eax = p ? GUEST_U32(p + 0x4B4) : 0;
    guest_return(0);
}

/* A table of 8-byte {first, second} entries at +0x0C with its count at +0x10. */
typedef struct { uint32_t first, second; } EntryPair;

/* 0x00164CE0: entry i's first word. Pops two arguments; uses one. */
void small_glue_pair_first(void)
{
    g_eax = GUEST(EntryPair, GUEST_U32(g_ecx + 0x0C))[guest_arg(0)].first;
    guest_return(8);
}

/* 0x00164CF0: entry i's second word. */
void small_glue_pair_second(void)
{
    g_eax = GUEST(EntryPair, GUEST_U32(g_ecx + 0x0C))[guest_arg(0)].second;
    guest_return(4);
}

/* 0x00164CC0: the index after i, or -1 past the end (signed compare). */
void small_glue_pair_next_index(void)
{
    int32_t next = (int32_t)guest_arg(0) + 1;
    g_eax = next < (int32_t)GUEST_U32(g_ecx + 0x10) ? (uint32_t)next : 0xFFFFFFFFu;
    guest_return(4);
}

/* 0x000E17E0: index of the record whose +0x04 equals key, in an array of
 * 0xF0-byte records (count: 16-bit at +0x48, data at +0x4C); -1 if none. */
void small_glue_find_record_f0(void)
{
    uint32_t count = *GUEST(uint16_t, g_ecx + 0x48), key = guest_arg(0);
    uint32_t rec = GUEST_U32(g_ecx + 0x4C) + 4;
    uint32_t i;
    g_eax = 0xFFFFFFFFu;
    for (i = 0; (int32_t)i < (int32_t)count; i++, rec += 0xF0)
        if (GUEST_U32(rec) == key) { g_eax = i; break; }
    guest_return(4);
}

/* 0x000E8270: value += rate * dt (+0x1C += +0x24 * argument), in single
 * precision. */
void small_glue_integrate_1c(void)
{
    float *value = GUEST(float, g_ecx + 0x1C);
    float rate = *GUEST(float, g_ecx + 0x24);
    *value = rate * *GUEST(float, g_esp + 4) + *value;
    guest_return(4);
}

int small_writes_ecx_1c_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0x1C; out[0].len = 4; return 1; }

/* 0x0005EA80: copy four dwords from the argument; eax is left holding the
 * last one (the original's last load). */
void small_glue_copy_16(void)
{
    uint32_t *dst = GUEST(uint32_t, g_ecx), *src = GUEST(uint32_t, guest_arg(0));
    dst[0] = src[0];
    dst[1] = src[1];
    dst[2] = src[2];
    g_eax = src[3];
    dst[3] = g_eax;
    guest_return(4);
}

int small_writes_ecx_16(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx; out[0].len = 16; return 1; }

/* 0x000F34D0: a level-of-detail index. The distance d (argument) is divided
 * by a scaled size, capped: s = min(global.scale * size + global.bias, cap)
 * (global = *0x00250E60, scale/bias at +0x280/+0x284; size +0x3C, cap +0x48).
 * The index is floor(log2(d / s)) + 1, read from the float's exponent bits,
 * times a factor (+0x40), truncated, clamped to [0, levels - 1] (levels at
 * +0x38). The quotient is left in the argument's stack slot. */
#define LOD_GLOBALS 0x00250E60u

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

static uint32_t lod_index(uint32_t self, float *distance_slot)
{
    uint32_t g = GUEST_U32(LOD_GLOBALS);
    float cap = *GUEST(float, self + 0x48);
    float s = *GUEST(float, g + 0x280) * *GUEST(float, self + 0x3C) + *GUEST(float, g + 0x284);
    float q;
    uint32_t bits;
    int32_t level, last = (int32_t)GUEST_U32(self + 0x38) - 1;
    if (s > cap)
        s = cap;
    s *= dah_lod_bias;
    q = *distance_slot / s;
    *distance_slot = q;
    memcpy(&bits, &q, 4);
    level = sse_cvttss2si((float)(int32_t)(((bits >> 23) & 0xFF) - 0x7E) * *GUEST(float, self + 0x40));
    if (level <= 0)
        level = 0;
    return (uint32_t)(level > last ? last : level);
}

void small_glue_lod_index(void)
{
    g_eax = lod_index(g_ecx, GUEST(float, g_esp + 4));
    guest_return(4);
}

/* ------------------------------------------------ batch 15: small methods */

void small_glue_const_0(void)        { g_eax = 0; guest_return(0); }                                  /* 0x000C7CA0 */
void small_glue_flags_235c84(void)   { g_eax = GUEST_U32(0x00235C84u) | 0x11140u; guest_return(0); }  /* 0x0011CAC0 */

/* 0x000DA870: field +0x10 when +0x04 is set, else 0. */
void small_glue_field_10_if_4(void)  { g_eax = GUEST_U32(g_ecx + 4) ? GUEST_U32(g_ecx + 0x10) : 0; guest_return(0); }

/* 0x000CB240: 1 when every bit of mask is set in the flags at +0x7C. */
void small_glue_has_flags_7c(void)
{
    uint32_t mask = guest_arg(0);
    g_eax = (GUEST_U32(g_ecx + 0x7C) & mask) == mask;
    guest_return(4);
}

/* 0x00136150: the dword at +0x14 of record i in an array of 24-byte
 * records at +0x18. */
void small_glue_record24_field_14(void)
{
    g_eax = GUEST_U32(GUEST_U32(g_ecx + 0x18) + 24u * guest_arg(0) + 0x14);
    guest_return(4);
}

/* 0x00017440: is the message id one of five? Answered in al only; the rest
 * of eax keeps the id's upper bits. */
static const uint32_t k_ids_17440[5] = { 0x54473A6Eu, 0xB405C7B6u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };

void small_glue_is_message_17440(void)
{
    uint32_t id = guest_arg(0), yes = 0;
    for (int i = 0; i < 5; i++)
        if (id == k_ids_17440[i]) yes = 1;
    g_eax = (id & ~0xFFu) | yes;
    guest_return(4);
}

/* A table of 40-byte records: a count, then the records (first at +4). */
#define RECORD40 40u

static uint32_t record40_table(uint32_t owner)    /* owner->+0xB9C->+0x240->+0x08 */
{
    return GUEST_U32(GUEST_U32(GUEST_U32(owner + 0xB9C) + 0x240) + 8);
}

/* 0x000DC740: is p the address of a record (between the first and the
 * last, unsigned)? */
static int in_record40_table(uint32_t owner, uint32_t p)
{
    uint32_t table = record40_table(owner);
    return p >= table + 4 && p <= table + RECORD40 * GUEST_U32(table) - 0x24;
}

void small_glue_in_record40_table(void)
{
    g_eax = (uint32_t)in_record40_table(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x000DB1F0: the sub-object that owns record p: while flag 0x20 of +0x4A30
 * is set, the embedded one at +0x261C if p is one of its records; otherwise
 * the one at +0x4A28. */
void small_glue_record40_owner(void)
{
    uint32_t local = g_ecx + 0x261C;
    if ((*GUEST(uint8_t, g_ecx + 0x4A30) & 0x20) && in_record40_table(local, guest_arg(0)))
        g_eax = local;
    else
        g_eax = GUEST_U32(g_ecx + 0x4A28);
    guest_return(4);
}

/* 0x000DB8C0: the address of record msg->+0x08 in the record table of the
 * active sub-object: normally the one at +0x4A28, but while flag 0x20 of
 * +0x4A30 is set, three message ids use the embedded one at +0x261C. The
 * sub-object keeps a stack of owners (+0xB9C, index at +0xBA4). */
static const uint32_t k_local_ids[3] = { 0xDCC321D2u, 0x270248B1u, 0x1520E7AFu };

void small_glue_message_record40(void)
{
    uint32_t msg = guest_arg(0), id = GUEST_U32(msg), base = GUEST_U32(g_ecx + 0x4A28);
    if (*GUEST(uint8_t, g_ecx + 0x4A30) & 0x20)
        for (int i = 0; i < 3; i++)
            if (id == k_local_ids[i]) base = g_ecx + 0x261C;
    {
        uint32_t top = GUEST_U32(base + 0xBA4);
        uint32_t owner = GUEST_U32(base + 0xB9C + 4u * top);
        uint32_t table = GUEST_U32(GUEST_U32(owner + 0x240) + 8);
        g_eax = table + RECORD40 * GUEST_U32(msg + 8) + 4;
    }
    guest_return(4);
}

/* 0x00135EA0: should two collision filters interact? Each filter word has
 * its own layer in bits 0-4, a group in bits 5-10 and a mask of layers it
 * touches from bit 11 up. Two filters interact if either's mask holds the
 * other's layer, unless they share a nonzero group. *out = the answer
 * (byte); returns out. */
static int filters_interact(uint32_t a, uint32_t b)
{
    if (!((b >> 11) & (1u << (a & 31))) && !((a >> 11) & (1u << (b & 31))))
        return 0;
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

int small_writes_arg0_byte(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(0); out[0].len = 1; return 1; }

/* ------------------------------------------------ batch 16: small methods */

void small_glue_const_13(void)    { g_eax = 0x13; guest_return(0); }                       /* 0x00163E20 */
void small_glue_const_4(void)     { g_eax = 4; guest_return(0); }                          /* 0x00013DB0 */
void small_glue_const_6(void)     { g_eax = 6; guest_return(0); }                          /* 0x000C0DA0 */
void small_glue_self(void)        { g_eax = g_ecx; guest_return(0); }                      /* 0x0004F510 */
void small_glue_addr_10(void)     { g_eax = g_ecx + 0x10; guest_return(0); }               /* 0x000A9DE0 */
void small_glue_addr_60(void)     { g_eax = g_ecx + 0x60; guest_return(0); }               /* 0x00011FE0 */
void small_glue_addr_274(void)    { g_eax = g_ecx + 0x274; guest_return(0); }              /* 0x00017500 */
void small_glue_addr_28c(void)    { g_eax = g_ecx + 0x28C; guest_return(0); }              /* 0x00013D80 */
void small_glue_addr_348(void)    { g_eax = g_ecx + 0x348; guest_return(0); }              /* 0x00013D90 */
void small_glue_float_6c(void)    { guest_return(0); guest_return_st0(*GUEST(float, g_ecx + 0x6C)); }  /* 0x00011FF0 */
void small_glue_zero_18(void)     { g_eax = GUEST_U32(g_ecx + 0x18) == 0; guest_return(0); }          /* 0x00012030 */
void small_glue_nothing_3args(void) { guest_return(12); }                                  /* 0x0012AC10 */

/* 0x00043600: this adjusted from an embedded base at +0x14 back to the
 * outer object (a thunk into small_glue_self). */
void small_glue_outer_from_14(void) { g_eax = g_ecx - 0x14; guest_return(0); }

/* 0x00163F20: clear +0x44; returns this. */
void small_glue_clear_44(void)    { GUEST_U32(g_ecx + 0x44) = 0; g_eax = g_ecx; guest_return(0); }
int small_writes_ecx_44_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0x44; out[0].len = 4; return 1; }

/* 0x00128B20: is +0x08 of the object at +0x24 set? In al, over the upper
 * bits of that object's address. */
void small_glue_child_24_has_8(void)
{
    uint32_t child = GUEST_U32(g_ecx + 0x24);
    g_eax = (child & ~0xFFu) | (GUEST_U32(child + 8) != 0);
    guest_return(0);
}

/* 0x00011B80: copy a 16-byte value into +0x38 of the object at +0x10 and
 * set its flag 2 (+0x4C). Pops two arguments; returns that object. */
void small_glue_child_10_set_38(void)
{
    uint32_t child = GUEST_U32(g_ecx + 0x10);
    const uint32_t *src = GUEST(uint32_t, guest_arg(0));
    uint32_t *dst = GUEST(uint32_t, child + 0x38);
    for (int i = 0; i < 4; i++) dst[i] = src[i];
    GUEST_U32(child + 0x4C) |= 2;
    g_eax = child;
    guest_return(8);
}

int small_writes_child_10_38(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = GUEST_U32(g_ecx + 0x10) + 0x38; out[0].len = 0x18;
    return 1;
}

/* "Is this message id one of these?" -- several classes have one. The
 * answer is in al; the rest of eax keeps the id's upper bits. */
static void is_one_of(const uint32_t *ids, int n)
{
    uint32_t id = guest_arg(0), yes = 0;
    for (int i = 0; i < n; i++)
        if (id == ids[i]) yes = 1;
    g_eax = (id & ~0xFFu) | yes;
    guest_return(4);
}

static const uint32_t k_ids_12b7e0[] = { 0x6F07E025u, 0x3F36394Cu };
static const uint32_t k_ids_11a110[] = { 0x50E0B83Eu, 0xA75FFAEBu };
static const uint32_t k_ids_7f380[]  = { 0x00679937u, 0xF6A6AE70u, 0x883240FCu, 0x38082939u, 0xA75FFAEBu };

void small_glue_is_message_12b7e0(void) { is_one_of(k_ids_12b7e0, 2); }
void small_glue_is_message_11a110(void) { is_one_of(k_ids_11a110, 2); }
void small_glue_is_message_7f380(void)  { is_one_of(k_ids_7f380, 5); }

/* ------------------------------------------------ batch 17 */

/* 0x00132070: a per-layer value from the global settings object
 * (*0x00286884)->+0x18: bit 0x400000 of `flags` (ecx) selects the single
 * value at +0x78, otherwise flags & 31 indexes the table at +0x38. 0 when
 * there is no settings object. */
void small_glue_layer_value(void)
{
    uint32_t s = GUEST_U32(GUEST_U32(0x00286884u) + 0x18), flags = g_ecx;
    if (!s)                     g_eax = 0;
    else if (flags & 0x400000u) g_eax = GUEST_U32(s + 0x78);
    else                        g_eax = GUEST_U32(s + 0x38 + 4u * (flags & 31));
    guest_return(0);
}

/* 0x000E1B10: index of the first non-null pointer whose target has +4 ==
 * key, in the pointer array at +0x84 (count +0x88); -1 if none. */
void small_glue_find_ptr_with_4(void)
{
    int32_t count = (int32_t)GUEST_U32(g_ecx + 0x88);
    uint32_t arr = GUEST_U32(g_ecx + 0x84), key = guest_arg(0);
    g_eax = 0xFFFFFFFFu;
    for (int32_t i = 0; i < count; i++) {
        uint32_t p = GUEST_U32(arr + 4u * (uint32_t)i);
        if (p && GUEST_U32(p + 4) == key) { g_eax = (uint32_t)i; break; }
    }
    guest_return(0 + 4);
}

/* 0x000DA190: the index of the highest set bit of eax (its argument is in
 * eax), found by halving; 0 for 0 (same as for 1). */
void small_glue_highest_bit(void)
{
    uint32_t v = g_eax, mask = 0xFFFF0000u, shift = 16, r = 31;
    if (v) {
        do {
            if (v & mask) v >>= shift;
            else          r -= shift;
            shift >>= 1;
            mask >>= shift;
        } while (shift);
    } else {
        r = 0;
    }
    g_eax = r;
    guest_return(0);
}

/* 0x00128B80: an object's position: from its body (+0x24, position at
 * +0xB0) when it has one, else its own at +0x2C. *out = 3 floats (copied as
 * bits); returns out. */
void small_glue_position(void)
{
    uint32_t body = GUEST_U32(g_ecx + 0x24), out = guest_arg(0);
    uint32_t src = body ? body + 0xB0 : g_ecx + 0x2C;
    uint32_t v[3] = { GUEST_U32(src), GUEST_U32(src + 4), GUEST_U32(src + 8) };
    for (int i = 0; i < 3; i++) GUEST_U32(out + 4u * i) = v[i];
    g_eax = out;
    guest_return(4);
}

int small_writes_arg0_12(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(0); out[0].len = 12; return 1; }

/* 0x000DA1C0: unlink `node` from hash bucket `bucket` (singly linked
 * through +0x0C, heads at +0x14) and take `size` off the total at +0x10.
 * Returns size, or 0 when the node is not in that bucket. */
void small_glue_bucket_unlink(void)
{
    uint32_t node = guest_arg(0), size = guest_arg(1), bucket = guest_arg(2);
    uint32_t head_slot = g_ecx + 0x14 + 4u * bucket, prev = 0, n = GUEST_U32(head_slot);
    g_eax = 0;
    for (; n; prev = n, n = GUEST_U32(n + 0x0C)) {
        if (n == node) {
            uint32_t next = GUEST_U32(n + 0x0C);
            if (prev) GUEST_U32(prev + 0x0C) = next;
            else      GUEST_U32(head_slot) = next;
            GUEST_U32(g_ecx + 0x10) -= size;
            g_eax = size;
            break;
        }
    }
    guest_return(12);
}

int small_writes_bucket_unlink(GuestRange *out, int max)
{
    uint32_t node = guest_arg(0), head_slot = g_ecx + 0x14 + 4u * guest_arg(2), prev = 0, n;
    if (max < 2) return -1;
    out[0].va = g_ecx + 0x10; out[0].len = 4;
    for (n = GUEST_U32(head_slot); n && n != node; n = GUEST_U32(n + 0x0C))
        prev = n;
    if (!n) return 1;
    out[1].va = prev ? prev + 0x0C : head_slot; out[1].len = 4;
    return 2;
}

/* ------------------------------------------------ batch 19 */

void small_glue_const_15(void)    { g_eax = 0x15; guest_return(0); }                       /* 0x00165040 */
void small_glue_addr_2fc(void)    { g_eax = g_ecx + 0x2FC; guest_return(0); }              /* 0x00015440 */

/* 0x0010D060: +0x0C == the argument. */
void small_glue_field_c_is(void)  { g_eax = GUEST_U32(g_ecx + 0x0C) == guest_arg(0); guest_return(4); }

/* 0x000120E0: +0xD8 / +0xDC on the x87, in ST0. */
void small_glue_ratio_d8_dc(void)
{
    double r = x87_round((double)*GUEST(float, g_ecx + 0xD8) / *GUEST(float, g_ecx + 0xDC));
    guest_return(0);
    guest_return_st0(r);
}

/* 0x00017540: one of two global flag words (by whether +0xF4 is set),
 * with bits 0x10F02 added. */
void small_glue_flags_by_f4(void)
{
    g_eax = (GUEST_U32(g_ecx + 0xF4) ? GUEST_U32(0x00235C80u) : GUEST_U32(0x00235C84u)) | 0x10F02u;
    guest_return(0);
}

/* 0x0012ABF0: 1 unless the parent's (+0x04) mode (+0x24) is 1 and this
 * one's +0x08 is 8 -- written the other way round in the original:
 * parent mode != 1 gives 0. */
void small_glue_mode_check(void)
{
    uint32_t parent_mode = GUEST_U32(GUEST_U32(g_ecx + 4) + 0x24);
    g_eax = (parent_mode == 1 && GUEST_U32(g_ecx + 8) != 8) ? 1 : 0;
    guest_return(0);
}

/* 0x00111550: is `value` in the counted dword list at (+0x20) (count first,
 * then the items)? In al, over the upper bits of where the search stopped
 * (the match, or the end of the list). */
void small_glue_list_contains(void)
{
    uint32_t list = GUEST_U32(g_ecx + 0x20), value = guest_arg(0);
    uint32_t p = list + 4, end = list + 4 + 4u * GUEST_U32(list), found = 0;
    for (; p != end; p += 4)
        if (GUEST_U32(p) == value) { found = 1; break; }
    g_eax = (p & ~0xFFu) | found;
    guest_return(4);
}

/* 0x000E1810: index of the 8-byte entry whose first word is key (entries
 * at +0x64, signed 16-bit count at +0x60); -1 if none. */
void small_glue_find_entry8(void)
{
    int32_t count = *GUEST(int16_t, g_ecx + 0x60);
    uint32_t e = GUEST_U32(g_ecx + 0x64), key = guest_arg(0);
    g_eax = 0xFFFFFFFFu;
    for (int32_t i = 0; i < count; i++)
        if (GUEST_U32(e + 8u * (uint32_t)i) == key) { g_eax = (uint32_t)i; break; }
    guest_return(4);
}

/* 0x0011BA90: refresh this object's flags (+0xAC) from its parent's
 * (+0xA0, flags at +0x10C) -- bits 0x40000007 stay its own, the rest come
 * from the parent -- then return flags & mask. Without a parent the flags
 * are used as they are. */
static uint32_t inherited_flags(uint32_t self, uint32_t mask)
{
    uint32_t parent = GUEST_U32(self + 0xA0);
    if (parent) {
        uint32_t own = GUEST_U32(self + 0xAC), theirs = GUEST_U32(parent + 0x10C);
        GUEST_U32(self + 0xAC) = ((theirs ^ own) & 0x40000007u) ^ GUEST_U32(parent + 0x10C);
    }
    return GUEST_U32(self + 0xAC) & mask;
}

void small_glue_inherited_flags(void)
{
    g_eax = inherited_flags(g_ecx, guest_arg(0));
    guest_return(4);
}

int small_writes_ecx_ac_4(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0xAC; out[0].len = 4; return 1; }

/* 0x00104700: the same through a handle (this points at the object, which
 * may be null: 0). */
void small_glue_handle_inherited_flags(void)
{
    uint32_t obj = GUEST_U32(g_ecx);
    g_eax = obj ? inherited_flags(obj, guest_arg(0)) : 0;
    guest_return(4);
}

int small_writes_handle_ac_4(GuestRange *out, int max)
{
    uint32_t obj = GUEST_U32(g_ecx);
    if (!obj) return 0;
    if (max < 1) return -1;
    out[0].va = obj + 0xAC; out[0].len = 4;
    return 1;
}

/* 0x00135F00: filters_interact on the filter words (+0x1C) of two
 * objects. *out = the answer; returns out. */
void small_glue_objects_interact(void)
{
    uint32_t out = guest_arg(0);
    *GUEST(uint8_t, out) = (uint8_t)filters_interact(GUEST_U32(guest_arg(1) + 0x1C), GUEST_U32(guest_arg(2) + 0x1C));
    g_eax = out;
    guest_return(12);
}

/* 0x0009D490: set a 16-byte value at +0x40 from {word, float, float}: the
 * floats go through the x87 (load, store), the last word is cleared. */
void small_glue_set_40(void)
{
    uint32_t src = guest_arg(0);
    float f8 = *GUEST(float, src + 8), f4 = *GUEST(float, src + 4);
    GUEST_U32(g_ecx + 0x40) = GUEST_U32(src);
    *GUEST(float, g_ecx + 0x44) = (float)(double)f4;
    *GUEST(float, g_ecx + 0x48) = (float)(double)f8;
    GUEST_U32(g_ecx + 0x4C) = 0;
    guest_return(4);
}

int small_writes_ecx_40_16(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = g_ecx + 0x40; out[0].len = 16; return 1; }

static const uint32_t k_ids_136380[] = { 0x68DADDB4u, 0x7E1FE4E4u, 0xFFEE9E41u };
void small_glue_is_message_136380(void) { is_one_of(k_ids_136380, 3); }

/* 0x000F6ED0: the blend toward the next level of detail for an item at
 * distance item->+0x38: lod_index picks the level (stored in item->+0x98);
 * with flag 0x40 of +0x18 the result is d / s - 2^(k - 1), where s is the
 * same capped size lod_index divides by and k = trunc(level / factor)
 * (factor +0x40), else 0.0. x87 result in ST0; eax = the level. The item
 * argument's stack slot is scratch: it holds the distance, then 2^(k - 1)
 * (the fisub operand) on the flagged path. */
static double lod_blend(uint32_t self, uint32_t item, float *item_slot, uint32_t *level_out)
{
    uint32_t g = GUEST_U32(LOD_GLOBALS), level;
    float cap = *GUEST(float, self + 0x48), d, s, k;
    float raw = *GUEST(float, g + 0x280) * *GUEST(float, self + 0x3C) + *GUEST(float, g + 0x284);
    memcpy(item_slot, GUEST(float, item + 0x38), 4);
    d = *item_slot;
    s = ((raw > cap) ? cap : raw) * dah_lod_bias;
    {
        float q = d;                                  /* lod_index's own argument copy */
        level = lod_index(self, &q);
    }
    GUEST_U32(item + 0x98) = level;
    *level_out = level;                               /* left in eax */
    if (!(*GUEST(uint8_t, self + 0x18) & 0x40))
        return 0.0;
    k = (float)(int32_t)level / *GUEST(float, self + 0x40);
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
    double r = lod_blend(g_ecx, guest_arg(0), GUEST(float, g_esp + 4), &level);
    g_eax = level;
    guest_return(4);
    guest_return_st0(r);
}

int small_writes_arg0_98(GuestRange *out, int max) { if (max < 1) return 0; out[0].va = guest_arg(0) + 0x98; out[0].len = 4; return 1; }
