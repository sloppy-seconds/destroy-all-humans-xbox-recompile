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
#include "types/resources.h"
#include <stdbool.h>
#include <math.h>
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

/* 0x0018D910: slot +0x14 of the DisplayRbTransforms vtable. The result is
 * the constant 23; the retail class string supplies the name, not a gameplay guess. */
static uint32_t display_rb_transforms_constant(void) { return 0x17; }
void small_glue_display_rb_transforms_constant(void)
{
    g_eax = display_rb_transforms_constant();
    guest_return(0);
}

/* The two words delimit a span of eight-byte records. Keep the signed
 * difference and its arithmetic shift: negative spans are meaningful. */
typedef struct {
    uint32_t first;
    uint8_t unknown_0x04[0x0C];
    uint32_t second;
} SpanRecord;
_Static_assert(offsetof(SpanRecord, second) == 0x10, "SpanRecord layout");

static int32_t record_index_from_span(uint32_t self)
{
    const SpanRecord *record = GUEST(const SpanRecord, self);
    int32_t difference = (int32_t)(record->first - record->second);
    return difference >> 3;
}

void small_glue_record_index_from_span(void)
{
    g_eax = (uint32_t)record_index_from_span(g_ecx);
    guest_return(0);
}

/* A separate compact span layout: the second word is eight bytes after
 * the first, and the subtraction order is second - first. */
typedef struct {
    uint32_t first;
    uint8_t unknown_0x04[4];
    uint32_t second;
} ShortSpanRecord;
_Static_assert(offsetof(ShortSpanRecord, second) == 8, "ShortSpanRecord layout");
_Static_assert(sizeof(ShortSpanRecord) == 12, "ShortSpanRecord size");

static int32_t short_span_index(uint32_t self)
{
    const ShortSpanRecord *record = GUEST(const ShortSpanRecord, self);
    int32_t difference = (int32_t)(record->second - record->first);
    return difference >> 3;
}

void small_glue_short_span_index(void)
{
    g_eax = (uint32_t)short_span_index(g_ecx);
    guest_return(0);
}

typedef struct { uint32_t nonzero, next; } SpanLink;
typedef struct { uint8_t unknown_0x00[4]; uint32_t value; } SpanValue;
_Static_assert(offsetof(SpanValue, value) == 4, "SpanValue layout");

static uint32_t span_link_value_at(uint32_t candidate)
{
    if (candidate == 0) return 0;
    const SpanLink *link = GUEST(const SpanLink, candidate);
    if (link->nonzero != 0) return 0;
    return GUEST(const SpanValue, link->next)->value;
}

/* Select an entry in either span direction, then follow its link. The
 * forward path rejects addresses at or above the span's first word. */
static uint32_t lookup_span_link(uint32_t self, int32_t index)
{
    const SpanRecord *record = GUEST(const SpanRecord, self);
    uint32_t candidate;
    if (index < 0) {
        candidate = record->first + (uint32_t)index * 8u;
    } else {
        candidate = record->second + (uint32_t)index * 8u - 8u;
        if (candidate >= record->first) return 0;
    }
    return span_link_value_at(candidate);
}

void small_glue_lookup_span_link(void)
{
    g_eax = lookup_span_link(g_ecx, (int32_t)g_edx);
    guest_return(0);
}

typedef struct { uint32_t kind, value; } ComparisonRecord;

static uint32_t compare_record_kind(uint32_t self, uint32_t other)
{
    const ComparisonRecord *left = GUEST(const ComparisonRecord, self);
    const ComparisonRecord *right = GUEST(const ComparisonRecord, other);
    if (left->kind != right->kind) return 0;
    if (left->kind > 5) return 1;
    switch (left->kind) {
    case 1:
        return 1;
    case 2: {
        float a, b;
        memcpy(&a, &left->value, sizeof a);
        memcpy(&b, &right->value, sizeof b);
        return a == b;
    }
    default:
        return left->value == right->value;
    }
}

void small_glue_compare_record_kind(void)
{
    g_eax = compare_record_kind(g_ecx, g_edx);
    guest_return(0);
}

typedef struct { uint32_t kind; } SpanEntry;

static uint32_t span_entry_kind_match(uint32_t self, int32_t index)
{
    const SpanRecord *record = GUEST(const SpanRecord, self);
    uint32_t candidate;
    if (index < 0) {
        candidate = record->first + (uint32_t)index * 8u;
    } else {
        candidate = record->second + (uint32_t)index * 8u - 8u;
        if (candidate >= record->first) return 0;
    }
    if (candidate == 0) return 0;
    uint32_t kind = GUEST(const SpanEntry, candidate)->kind;
    return kind == 2 || kind == 3;
}

void small_glue_span_entry_kind_match(void)
{
    g_eax = span_entry_kind_match(g_ecx, (int32_t)g_edx);
    guest_return(0);
}

typedef struct { uint32_t words[2]; } SpanCopyEntry;
typedef struct {
    uint32_t source;
    uint32_t destination;
    uint32_t first;
} SpanCopyPlan;

static SpanCopyPlan span_copy_plan(uint32_t self, int32_t index)
{
    const SpanRecord *record = GUEST(const SpanRecord, self);
    const uint32_t entry_size = (uint32_t)sizeof(SpanCopyEntry);
    SpanCopyPlan plan;
    if (index < 0) {
        plan.destination = record->first + (uint32_t)index * entry_size;
    } else {
        plan.destination = record->second + (uint32_t)index * entry_size - entry_size;
    }
    plan.source = plan.destination + entry_size;
    plan.first = record->first;
    return plan;
}

static uint32_t remove_span_entry(uint32_t self, int32_t index)
{
    SpanCopyPlan plan = span_copy_plan(self, index);
    const uint32_t entry_size = (uint32_t)sizeof(SpanCopyEntry);
    uint32_t source = plan.source;
    uint32_t destination = plan.destination;
    uint32_t limit = plan.first;

    while (source < limit) {
        SpanCopyEntry *to = GUEST(SpanCopyEntry, destination);
        const SpanCopyEntry *from = GUEST(const SpanCopyEntry, source);
        to->words[0] = from->words[0];
        to->words[1] = from->words[1];
        limit = GUEST_U32(self);
        source += entry_size;
        destination += entry_size;
    }
    GUEST_U32(self + (uint32_t)offsetof(SpanRecord, first)) -= entry_size;
    return source;
}

void small_glue_remove_span_entry(void)
{
    g_eax = remove_span_entry(g_ecx, (int32_t)g_edx);
    guest_return(0);
}

int small_writes_remove_span_entry(GuestRange *out, int max)
{
    SpanCopyPlan plan = span_copy_plan(g_ecx, (int32_t)g_edx);
    const uint32_t entry_size = (uint32_t)sizeof(SpanCopyEntry);
    uint32_t count = 0;
    int n = 0;

    if (plan.source < plan.first) {
        const uint32_t distance = plan.first - plan.source;
        count = distance / entry_size + (distance % entry_size != 0);
    }
    if ((uint64_t)count * entry_size > READABLE_SNAP_BYTES - sizeof(uint32_t))
        return -1;
    if (count != 0) {
        n = add_write_range(out, max, n, plan.destination, count * entry_size);
        if (n < 0) return -1;
    }
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SpanRecord, first),
                           sizeof(uint32_t));
}

typedef struct {
    uint32_t unknown_0x00;
    uint32_t weight_04;
    uint32_t unknown_0x08;
    uint32_t weight_0c;
    uint32_t unknown_0x10;
    uint32_t weight_14;
    uint32_t unknown_0x18;
    uint32_t stored_argument;
    uint8_t unknown_0x20[0x10];
    uint32_t base_30;
    uint32_t scale_34;
} WeightedAccumulator;
typedef struct {
    uint8_t unknown_0x00[0x68];
    uint32_t result;
} AccumulatorOutput;
_Static_assert(offsetof(WeightedAccumulator, stored_argument) == 0x1C, "WeightedAccumulator layout");
_Static_assert(offsetof(WeightedAccumulator, base_30) == 0x30, "WeightedAccumulator layout");
_Static_assert(offsetof(WeightedAccumulator, scale_34) == 0x34, "WeightedAccumulator layout");
_Static_assert(offsetof(AccumulatorOutput, result) == 0x68, "AccumulatorOutput layout");

static uint32_t accumulate_weighted_value(uint32_t state, uint32_t output)
{
    WeightedAccumulator *record = GUEST(WeightedAccumulator, state);
    AccumulatorOutput *result = GUEST(AccumulatorOutput, output);
    uint32_t sum = record->scale_34;
    const uint32_t argument = guest_arg(0);
    sum = sum + sum * 2u;
    sum += record->base_30;
    sum += record->weight_14;
    sum += record->weight_0c;
    sum += record->weight_04;
    sum += argument;
    record->stored_argument = argument;
    const uint32_t result_value = result->result + sum * 4u + 0x44u;
    result->result = result_value;
    return result_value;
}

void small_glue_accumulate_weighted_value(void)
{
    g_eax = accumulate_weighted_value(g_edx, g_ecx);
    guest_return(4);
}

int small_writes_accumulate_weighted_value(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0,
                            g_edx + (uint32_t)offsetof(WeightedAccumulator, stored_argument),
                            sizeof(uint32_t));
    if (n < 0) return -1;
    return add_write_range(out, max, n,
                           g_ecx + (uint32_t)offsetof(AccumulatorOutput, result),
                           sizeof(uint32_t));
}

typedef struct {
    uint8_t unknown_0x00[0x50];
    uint32_t elements;
    uint32_t unknown_0x54;
    uint32_t index;
} AppendRecord;
typedef struct {
    uint32_t unknown_0x00[2];
    uint32_t value;
} AppendElement;
_Static_assert(offsetof(AppendRecord, elements) == 0x50, "AppendRecord layout");
_Static_assert(offsetof(AppendRecord, index) == 0x58, "AppendRecord layout");
_Static_assert(offsetof(AppendElement, value) == 8, "AppendElement layout");

static uint32_t append_indexed_value(uint32_t self, uint32_t index, uint32_t original_result)
{
    if ((int32_t)index < 0)
        return original_result;

    AppendRecord *record = GUEST(AppendRecord, self);
    const uint32_t element_size = (uint32_t)sizeof(AppendElement);
    AppendElement *element = GUEST(AppendElement, record->elements + index * element_size);
    element->value = record->index;
    record->index = index;
    return index + index * 2u;
}

void small_glue_append_indexed_value(void)
{
    g_eax = append_indexed_value(g_ecx, g_edx, g_eax);
    guest_return(0);
}

int small_writes_append_indexed_value(GuestRange *out, int max)
{
    if ((int32_t)g_edx < 0)
        return 0;

    const AppendRecord *record = GUEST(const AppendRecord, g_ecx);
    const uint32_t element_size = (uint32_t)sizeof(AppendElement);
    const uint32_t element = record->elements + g_edx * element_size;
    int n = add_write_range(out, max, 0, element + (uint32_t)offsetof(AppendElement, value),
                            sizeof(uint32_t));
    if (n < 0) return -1;
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(AppendRecord, index),
                           sizeof(uint32_t));
}

#define SPAN_TABLE_VA 0x23F300u
#define SPAN_TABLE_DEFAULT_VA 0x23E8B8u

/* The index is wrapped at 32 bits before the table load. */
static uint32_t span_table_value(uint32_t index)
{
    if (index == UINT32_MAX) return SPAN_TABLE_DEFAULT_VA;
    uint32_t address = SPAN_TABLE_VA + index * 4u;
    return GUEST_U32(address);
}

void small_glue_span_table_value(void)
{
    g_eax = span_table_value(g_edx);
    guest_return(0);
}

static double zero_float_result(void)
{
    return 0.0;
}

void small_glue_zero_float_result(void)
{
    (void)guest_pop_st0();
    (void)guest_pop_st0();
    guest_return_st0(zero_float_result());
    guest_return(0);
}

typedef struct {
    uint16_t saved_control;
    uint16_t scratch;
} StackControl;
_Static_assert(offsetof(StackControl, scratch) == 2, "StackControl layout");

static uint32_t set_stack_float_control(StackControl *arg)
{
    uint32_t bits = (uint32_t)arg->saved_control | ((uint32_t)arg->scratch << 16);
    uint32_t control = (bits & 0x300u) | 0x7Fu;
    arg->scratch = (uint16_t)control;
    return control;
}

void small_glue_set_stack_float_control(void)
{
    StackControl *arg = GUEST(StackControl, g_esp + 4u);
    uint32_t control = set_stack_float_control(arg);
    g_edx = control; /* the original leaves the new control value in edx */
    g_fp_control_word = (uint16_t)control;
    guest_return(0);
}

int small_writes_stack_float_control(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u + (uint32_t)offsetof(StackControl, scratch),
                           sizeof(uint16_t));
}

static uint32_t float_exponent_mask(uint32_t bits)
{
    uint32_t masked = bits & 0x7FF00000u;
    return masked == 0x7FF00000u ? bits : masked;
}

void small_glue_float_exponent_mask(void)
{
    g_eax = float_exponent_mask(guest_arg(1));
    guest_return(0);
}

/* 0x0004F510: returns this. */
void small_glue_self(void) { g_eax = g_ecx; guest_return(0); }

/* 0x0003BF80 (4 bytes): the low result byte is the byte at this->+4; the
 * upper bits are preserved from entry. Plain return, no stack args. Called
 * from the 0x1B500 family; writes nothing, so the predictor is
 * small_writes_none and the integer-result kind lets the negative control
 * flip the result register. */
static uint8_t small_field_byte(uint32_t self)
{
    uint32_t at = self + 4u;
    return *GUEST(uint8_t, at);
}

void small_glue_byte_getter(void)
{
    g_eax = (g_eax & 0xFFFFFF00u) | small_field_byte(g_ecx);
    guest_return(0);
}

/* 0x0014A2F0: copy a 32-byte source into the two vectors at this+0x10 and
 * this+0x20, and its fourth lane to this+4. The copy happens when the flag at
 * this+8 is zero, or when that lane is strictly below this+0x1c. The comparison
 * is the original x87 sequence; greater, equal and unordered values skip it. */
typedef struct { float v[8]; } SmallSourceVectors;
typedef struct {
    uint8_t unknown_0x00[4];
    uint32_t scalar_0x04;
    uint8_t flag_0x08;
    uint8_t unknown_0x09[7];
    float first_0x10[4];
    float second_0x20[4];
} SmallDestination;
_Static_assert(offsetof(SmallDestination, scalar_0x04) == 0x04, "SmallDestination layout");
_Static_assert(offsetof(SmallDestination, flag_0x08) == 0x08, "SmallDestination layout");
_Static_assert(offsetof(SmallDestination, first_0x10) == 0x10, "SmallDestination layout");
_Static_assert(offsetof(SmallDestination, second_0x20) == 0x20, "SmallDestination layout");

static uint32_t small_update_if_less(uint32_t self, uint32_t source, uint32_t entry_eax)
{
    SmallDestination *dst = GUEST(SmallDestination, self);
    const SmallSourceVectors *src = GUEST(const SmallSourceVectors, source);
    uint32_t result = entry_eax & 0xFFFF0000u;

    if (dst->flag_0x08 != 0) {
        const uint16_t cc = x87_compare(src->v[3], dst->first_0x10[3]);
        const uint16_t status = x87_status_word();
        const bool skip = ((cc & X87_C0) != 0) == ((cc & X87_C2) != 0);
        if (skip)
            return result | status;
    }

    dst->flag_0x08 = 1;
    memcpy(dst->first_0x10, src->v, sizeof dst->first_0x10);
    memcpy(dst->second_0x20, src->v + 4, sizeof dst->second_0x20);
    memcpy(&dst->scalar_0x04, &src->v[3], sizeof dst->scalar_0x04);
    memcpy(&result, &src->v[3], sizeof result);
    return result;
}

void small_glue_update_if_less(void)
{
    const uint32_t self = g_ecx;
    const uint32_t source = guest_arg(0);
    const uint32_t entry_eax = g_eax;
    g_edx = source;
    g_eax = small_update_if_less(self, source, entry_eax);
    guest_return(4);
}

int small_writes_update_if_less(GuestRange *out, int max)
{
    SmallDestination *dst = GUEST(SmallDestination, g_ecx);
    const SmallSourceVectors *src = GUEST(const SmallSourceVectors, guest_arg(0));
    if (dst->flag_0x08 == 0 || src->v[3] < dst->first_0x10[3]) {
        int n = add_write_range(out, max, 0,
                                g_ecx + (uint32_t)offsetof(SmallDestination, scalar_0x04),
                                sizeof dst->scalar_0x04);
        n = add_write_range(out, max, n,
                            g_ecx + (uint32_t)offsetof(SmallDestination, flag_0x08),
                            sizeof dst->flag_0x08);
        n = add_write_range(out, max, n,
                            g_ecx + (uint32_t)offsetof(SmallDestination, first_0x10),
                            sizeof dst->first_0x10);
        return add_write_range(out, max, n,
                               g_ecx + (uint32_t)offsetof(SmallDestination, second_0x20),
                               sizeof dst->second_0x20);
    }
    return 0;
}

/* 0x0014A1D0: if the source's second-vector second lane is strictly below
 * this+0x24, copy the two vector pieces, record the terminal node of the
 * pointer chain at argument 0, and store the source lane at this+4. Otherwise
 * leave the object alone and return the comparison status in the low word. */
typedef struct {
    uint8_t unknown_0x00[4];
    uint32_t scalar_0x04;
    uint8_t unknown_0x08[8];
    float first_0x10[4];
    uint32_t second_0x20;
    float compare_0x24;
    uint8_t unknown_0x28[8];
    uint32_t list_0x30;
} SmallDestinationPair;
typedef struct {
    uint8_t unknown_0x00[0x0C];
    uint32_t next_0x0C;
} SmallListNode;
_Static_assert(offsetof(SmallListNode, next_0x0C) == 0x0C, "SmallListNode layout");
_Static_assert(offsetof(SmallDestinationPair, scalar_0x04) == 0x04, "SmallDestinationPair layout");
_Static_assert(offsetof(SmallDestinationPair, first_0x10) == 0x10, "SmallDestinationPair layout");
_Static_assert(offsetof(SmallDestinationPair, second_0x20) == 0x20, "SmallDestinationPair layout");
_Static_assert(offsetof(SmallDestinationPair, compare_0x24) == 0x24, "SmallDestinationPair layout");
_Static_assert(offsetof(SmallDestinationPair, list_0x30) == 0x30, "SmallDestinationPair layout");

static uint32_t small_update_pair_if_less(uint32_t self, uint32_t source, uint32_t list,
                                          uint32_t entry_eax, bool *copied)
{
    SmallDestinationPair *dst = GUEST(SmallDestinationPair, self);
    const SmallSourceVectors *src = GUEST(const SmallSourceVectors, source);
    const uint16_t cc = x87_compare(src->v[5], dst->compare_0x24);
    const uint16_t status = x87_status_word();
    const bool skip = ((cc & X87_C0) != 0) == ((cc & X87_C2) != 0);
    uint32_t result = (entry_eax & 0xFFFF0000u) | status;
    float first[4];
    uint32_t second, compare, scalar;
    uint32_t node, last;

    if (skip) {
        *copied = false;
        return result;
    }
    *copied = true;

    memcpy(first, src->v, sizeof first);
    memcpy(dst->first_0x10, first, sizeof first);
    memcpy(&second, &src->v[4], sizeof second);
    memcpy(&dst->second_0x20, &second, sizeof second);
    memcpy(&compare, &src->v[5], sizeof compare);
    last = list;
    memcpy(&dst->compare_0x24, &compare, sizeof compare);
    node = GUEST(const SmallListNode, last)->next_0x0C;
    while (node != 0) {
        last = node;
        node = GUEST(const SmallListNode, last)->next_0x0C;
    }
    dst->list_0x30 = last;
    memcpy(&scalar, &src->v[5], sizeof scalar);
    memcpy(&dst->scalar_0x04, &scalar, sizeof scalar);
    result = scalar;
    return result;
}

void small_glue_update_pair_if_less(void)
{
    const uint32_t self = g_ecx;
    const uint32_t list = guest_arg(0);
    const uint32_t source = guest_arg(1);
    const uint32_t entry_eax = g_eax;
    bool copied;
    g_eax = small_update_pair_if_less(self, source, list, entry_eax, &copied);
    if (copied)
        g_edx = 0;
    guest_return(8);
}

int small_writes_update_pair_if_less(GuestRange *out, int max)
{
    SmallDestinationPair *dst = GUEST(SmallDestinationPair, g_ecx);
    const SmallSourceVectors *src = GUEST(const SmallSourceVectors, guest_arg(1));
    if (src->v[5] < dst->compare_0x24) {
        int n = add_write_range(out, max, 0,
                                g_ecx + (uint32_t)offsetof(SmallDestinationPair, first_0x10),
                                sizeof dst->first_0x10);
        n = add_write_range(out, max, n,
                            g_ecx + (uint32_t)offsetof(SmallDestinationPair, second_0x20),
                            sizeof dst->second_0x20);
        n = add_write_range(out, max, n,
                            g_ecx + (uint32_t)offsetof(SmallDestinationPair, compare_0x24),
                            sizeof dst->compare_0x24);
        n = add_write_range(out, max, n,
                            g_ecx + (uint32_t)offsetof(SmallDestinationPair, list_0x30),
                            sizeof dst->list_0x30);
        return add_write_range(out, max, n,
                               g_ecx + (uint32_t)offsetof(SmallDestinationPair, scalar_0x04),
                               sizeof dst->scalar_0x04);
    }
    return 0;
}

/* 0x00143034 (8 bytes): the double-indirect global getter -- the dword the
 * pointer at 0x225B60 points at. Plain return, no stack args; writes nothing. */
static uint32_t small_indirect_global(uint32_t va)
{
    return GUEST_U32(GUEST_U32(va));
}

void small_glue_indirect_get(void)
{
    g_eax = small_indirect_global(0x225B60u);
    guest_return(0);
}

#define SMALL_INDIRECT_POINTER_VA 0x225B68u
void small_glue_indirect_pointer_get(void)
{
    g_eax = small_indirect_global(SMALL_INDIRECT_POINTER_VA);
    guest_return(0);
}

typedef struct {
    uint32_t low, high;
} QueryPerformanceCount;
_Static_assert(sizeof(QueryPerformanceCount) == 8, "QueryPerformanceCount layout");
#define QUERY_PERFORMANCE_FREQUENCY_HZ 0x2BB5C755u

static uint32_t query_performance_frequency(uint32_t output)
{
    QueryPerformanceCount *count = GUEST(QueryPerformanceCount, output);
    count->high &= 0;
    count->low = QUERY_PERFORMANCE_FREQUENCY_HZ;
    return 1;
}

void small_glue_query_performance_frequency(void)
{
    const uint32_t output = guest_arg(0);
    g_eax = query_performance_frequency(output);
    guest_return(4);
}

int small_writes_query_performance_frequency(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), (uint32_t)sizeof(QueryPerformanceCount));
}

/* 0x001E0180 (9 bytes): cvttss2si of the float argument -- truncate toward
 * zero to int32; NaN, infinities and out-of-range give the integer indefinite
 * 0x80000000 (the same semantics as recomp_cvt_si32 with truncate=1). cdecl,
 * one stack argument, callee pops it; writes nothing. */
static uint32_t small_cvtt_f32(uint32_t bits)
{
    float f;
    memcpy(&f, &bits, 4);
    double d = (double)f;
    double t = isfinite(d) ? trunc(d) : d;
    if (!(t >= -2147483648.0 && t <= 2147483647.0))
        return 0x80000000u;
    return (uint32_t)(int32_t)t;
}

void small_glue_float_to_i32(void)
{
    g_eax = small_cvtt_f32(guest_arg(0));
    guest_return(4);
}

typedef struct {
    uint8_t unknown_0x00[0x12C];
    uint32_t link_slot;
} SpecialLookupOwner;
typedef struct {
    uint32_t value;
    uint8_t unknown_0x04[0x18];
    uint32_t next_link;
} SpecialLookupLink;
_Static_assert(offsetof(SpecialLookupOwner, link_slot) == 0x12C, "SpecialLookupOwner layout");
_Static_assert(offsetof(SpecialLookupLink, next_link) == 0x1C, "SpecialLookupLink layout");

#define SPECIAL_VALUE_FIRST 0xCCDE9C0Eu
#define SPECIAL_VALUE_SECOND 0x2C3E8801u

static uint32_t special_value_lookup(uint32_t self, uint32_t *link_out)
{
    const SpecialLookupOwner *owner = GUEST(const SpecialLookupOwner, self);
    const SpecialLookupLink *slot = GUEST(const SpecialLookupLink, owner->link_slot);
    const uint32_t link = slot->next_link;
    const SpecialLookupLink *record = GUEST(const SpecialLookupLink, link);
    *link_out = link;
    return record->value == SPECIAL_VALUE_FIRST || record->value == SPECIAL_VALUE_SECOND;
}

void small_glue_special_value_lookup(void)
{
    uint32_t link = 0;
    g_eax = special_value_lookup(g_ecx, &link);
    g_ecx = link;
    g_edx = g_eax;
    guest_return(0);
}

#define LIST_LINK_SLOT_OFFSET 0x180u

typedef struct {
    uint32_t next_link;
    uint32_t unknown_0x04;
    uint32_t record;
} ListLink;
typedef struct {
    uint8_t unknown_0x00[0x0C];
    uint32_t key;
    uint32_t left;
    uint32_t count;
    uint8_t unknown_0x18[8];
    uint32_t next;
} ListLinkRecord;
_Static_assert(offsetof(ListLink, record) == 8, "ListLink layout");
_Static_assert(offsetof(ListLinkRecord, key) == 0x0C, "ListLinkRecord layout");
_Static_assert(offsetof(ListLinkRecord, count) == 0x14, "ListLinkRecord layout");
_Static_assert(offsetof(ListLinkRecord, next) == 0x20, "ListLinkRecord layout");

static int find_record_write(uint32_t self, uint32_t argument,
                             uint32_t *node_out, uint32_t *next_out)
{
    uint32_t link = GUEST_U32(self + LIST_LINK_SLOT_OFFSET);
    const uint32_t sentinel = self + LIST_LINK_SLOT_OFFSET;
    if (link == sentinel)
        return 0;

    for (;;) {
        const ListLink *link_record = GUEST(const ListLink, link);
        const uint32_t node = link_record->record;
        const ListLinkRecord *record = GUEST(const ListLinkRecord, node);
        if ((int32_t)argument > (int32_t)record->key) {
            link = link_record->next_link;
            if (link != sentinel)
                continue;
            return 0;
        }
        if (record->left != record->count) {
            const uint32_t next = record->next;
            if (next != 0) {
                *node_out = node;
                *next_out = next;
                return 1;
            }
            return 0;
        }
        link = link_record->next_link;
        if (link != sentinel)
            continue;
        return 0;
    }
}

static uint32_t find_record_and_increment(uint32_t self, uint32_t argument)
{
    uint32_t node = 0, next = 0;
    if (!find_record_write(self, argument, &node, &next))
        return 0;

    ListLinkRecord *record = GUEST(ListLinkRecord, node);
    const uint32_t next_value = GUEST_U32(next);
    record->next = next_value;
    record->count = record->count + 1u;
    return next;
}

void small_glue_find_record_and_increment(void)
{
    g_eax = find_record_and_increment(g_ecx, guest_arg(0));
    guest_return(4);
}

int small_writes_find_record_and_increment(GuestRange *out, int max)
{
    uint32_t node = 0, next = 0;
    if (!find_record_write(g_ecx, guest_arg(0), &node, &next))
        return 0;

    int n = add_write_range(out, max, 0,
                            node + (uint32_t)offsetof(ListLinkRecord, next),
                            sizeof(uint32_t));
    if (n < 0) return -1;
    return add_write_range(out, max, n,
                           node + (uint32_t)offsetof(ListLinkRecord, count),
                           sizeof(uint32_t));
}

static double x87_exp2_in_place(double value)
{
    const double rounded = x87_frndint(value);
    double fraction = x87_round(rounded - value);
    fraction = -fraction;
    const double exponential = x87_expm1(fraction * 0.69314718055994530942);
    const double scaled = x87_round(exponential + 1.0);
    return x87_fscale(scaled, rounded);
}

void small_glue_x87_exp2_in_place(void)
{
    const int top = g_fp_top & 7;
    g_fp_stack[top] = x87_exp2_in_place(g_fp_stack[top]);
    guest_return(0);
}

typedef struct { double value; } FrndValue;
_Static_assert(sizeof(FrndValue) == 8, "FrndValue layout");
#define FRND_ARGUMENT_OFFSET 4u
#define FRND_SCRATCH_OFFSET  8u

static double frnd_round(uint32_t argument, uint32_t scratch)
{
    FrndValue input;
    memcpy(&input, GUEST(const FrndValue, argument), sizeof input);
    const double rounded = x87_frndint(input.value);
    const FrndValue output = { rounded };
    memcpy(GUEST(FrndValue, scratch), &output, sizeof output);
    return rounded;
}

void small_glue_frnd(void)
{
    const uint32_t entry = g_esp;
    const double rounded = frnd_round(entry + FRND_ARGUMENT_OFFSET,
                                      entry - FRND_SCRATCH_OFFSET);
    g_esp = entry;
    guest_return(0);
    guest_return_st0(rounded);
}

/* The scratch double is this routine's own frame, below entry esp; the
 * harness excludes those dead locals from its persistent-write declaration. */
int small_writes_frnd(GuestRange *out, int max)
{
    (void)out;
    (void)max;
    return 0;
}

typedef struct {
    uint8_t unknown_0x00[0x14];
    uint32_t count;
    uint32_t lower_18;
    uint32_t upper_1c;
    uint32_t next;
} ListRangeRecord;
typedef struct {
    uint32_t result;
    uint32_t node;
    int write;
} ListRangeSearch;
_Static_assert(offsetof(ListRangeRecord, count) == 0x14, "ListRangeRecord layout");
_Static_assert(offsetof(ListRangeRecord, lower_18) == 0x18, "ListRangeRecord layout");
_Static_assert(offsetof(ListRangeRecord, upper_1c) == 0x1C, "ListRangeRecord layout");
_Static_assert(offsetof(ListRangeRecord, next) == 0x20, "ListRangeRecord layout");

static ListRangeSearch find_range_record(uint32_t self, uint32_t argument,
                                         uint32_t original_result)
{
    ListRangeSearch search = { original_result, 0, 0 };
    uint32_t link = GUEST_U32(self + LIST_LINK_SLOT_OFFSET);
    const uint32_t sentinel = self + LIST_LINK_SLOT_OFFSET;
    if (link == sentinel)
        return search;

    for (;;) {
        const ListLink *link_record = GUEST(const ListLink, link);
        const uint32_t node = link_record->record;
        const ListRangeRecord *record = GUEST(const ListRangeRecord, node);
        search.node = node;
        search.result = node;
        if (argument < record->lower_18 || argument >= record->upper_1c) {
            link = link_record->next_link;
            if (link != sentinel)
                continue;
            return search;
        }
        if (argument == 0)
            return search;
        search.write = 1;
        return search;
    }
}

static uint32_t remove_range_record(uint32_t self, uint32_t argument,
                                    uint32_t original_result)
{
    ListRangeSearch search = find_range_record(self, argument, original_result);
    if (!search.write)
        return search.result;

    const uint32_t next = GUEST_U32(search.node + (uint32_t)offsetof(ListRangeRecord, next));
    GUEST_U32(argument) = next;
    const uint32_t count = GUEST_U32(search.node + (uint32_t)offsetof(ListRangeRecord, count)) - 1u;
    GUEST_U32(search.node + (uint32_t)offsetof(ListRangeRecord, next)) = argument;
    GUEST_U32(search.node + (uint32_t)offsetof(ListRangeRecord, count)) = count;
    return search.result;
}

void small_glue_remove_range_record(void)
{
    g_eax = remove_range_record(g_ecx, guest_arg(0), g_eax);
    guest_return(4);
}

int small_writes_remove_range_record(GuestRange *out, int max)
{
    ListRangeSearch search = find_range_record(g_ecx, guest_arg(0), g_eax);
    if (!search.write)
        return 0;

    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(uint32_t));
    if (n < 0) return -1;
    n = add_write_range(out, max, n,
                        search.node + (uint32_t)offsetof(ListRangeRecord, next),
                        sizeof(uint32_t));
    if (n < 0) return -1;
    return add_write_range(out, max, n,
                           search.node + (uint32_t)offsetof(ListRangeRecord, count),
                           sizeof(uint32_t));
}

static uint32_t signed_index_bias(uint32_t index)
{
    const uint32_t bias = (int32_t)index > 9 ? 0x37u : 0x30u;
    return index + bias;
}

void small_glue_signed_index_bias(void)
{
    g_eax = signed_index_bias(guest_arg(0));
    g_eflags = (g_eflags & ~0x40u) | (g_eax == 0 ? 0x40u : 0u);
    guest_return(4);
}

static double x87_fprem_reduce(double value, double divisor)
{
    for (;;) {
        value = x87_fprem(value, divisor, 0);
        if (!x87_fprem_pending())
            return value;
    }
}

void small_glue_x87_fprem_reduce(void)
{
    const int top = g_fp_top & 7;
    const double dividend = g_fp_stack[(top + 1) & 7];
    const double divisor = g_fp_stack[top];
    const double result = x87_fprem_reduce(dividend, divisor);

    const uint32_t status = (g_eax & 0xFFFF0000u) |
                            ((uint32_t)(g_fp_top & 7u) << 11) |
                            x87_fpu_condition_codes();
    g_eax = status;
    const uint32_t flags = (status >> 8) & 0xD5u;
    g_eflags = (g_eflags & ~0x8C5u) |
               ((flags & 1u) ? 0x1u : 0u) |
               ((flags & 4u) ? 0x4u : 0u) |
               ((flags & 0x40u) ? 0x40u : 0u) |
               (((flags >> 7) & 1u) ? 0x80u : 0u) |
               (((flags >> 11) & 1u) ? 0x800u : 0u);

    /* fstp st(1); pop: the remainder becomes the new ST0. */
    g_fp_top = (g_fp_top + 1u) & 7u;
    g_fp_stack[g_fp_top & 7] = result;
    guest_return(0);
}

typedef struct {
    uint8_t unknown_0x00[0x0C];
    uint32_t value;
    uint8_t unknown_0x10[8];
    uint32_t lower_18;
    uint32_t upper_1c;
} ListRangeValueRecord;
_Static_assert(offsetof(ListRangeValueRecord, value) == 0x0C, "ListRangeValueRecord layout");
_Static_assert(offsetof(ListRangeValueRecord, lower_18) == 0x18, "ListRangeValueRecord layout");
_Static_assert(offsetof(ListRangeValueRecord, upper_1c) == 0x1C, "ListRangeValueRecord layout");

static uint32_t range_value_lookup(uint32_t self, uint32_t argument)
{
    uint32_t link = GUEST_U32(self + LIST_LINK_SLOT_OFFSET);
    const uint32_t sentinel = self + LIST_LINK_SLOT_OFFSET;
    if (link == sentinel)
        return 0;

    for (;;) {
        const ListLink *link_record = GUEST(const ListLink, link);
        const ListRangeValueRecord *record = GUEST(const ListRangeValueRecord, link_record->record);
        if (argument < record->lower_18 || argument >= record->upper_1c) {
            link = link_record->next_link;
            if (link != sentinel)
                continue;
            return 0;
        }
        return record->value;
    }
}

void small_glue_range_value_lookup(void)
{
    g_eax = range_value_lookup(g_ecx, guest_arg(0));
    guest_return(4);
}

typedef struct {
    uint32_t base_value;
    uint8_t unknown_0x04[4];
    uint32_t entries;
} WeightedLookupTable;
typedef struct {
    uint8_t unknown_0x00[0x10];
    uint32_t value;
    uint8_t unknown_0x14[0x14];
} WeightedLookupEntry;
_Static_assert(offsetof(WeightedLookupTable, entries) == 8, "WeightedLookupTable layout");
_Static_assert(offsetof(WeightedLookupEntry, value) == 0x10, "WeightedLookupEntry layout");
_Static_assert(sizeof(WeightedLookupEntry) == 40, "WeightedLookupEntry stride");

static uint32_t weighted_table_value(uint32_t self, uint32_t index)
{
    const WeightedLookupTable *table = GUEST(const WeightedLookupTable, self);
    const uint32_t entry_address = table->entries +
        index * (uint32_t)sizeof(WeightedLookupEntry);
    const WeightedLookupEntry *entry = GUEST(const WeightedLookupEntry, entry_address);
    return entry->value + table->base_value;
}

void small_glue_weighted_table_value(void)
{
    g_eax = weighted_table_value(g_ecx, guest_arg(0));
    guest_return(4);
}

typedef struct {
    uint32_t head;
    uint32_t unknown_0x04;
    uint32_t initial_index;
} LinkedLookupTable;
typedef struct {
    uint32_t kind;
    float value;
    uint8_t unknown_0x08[8];
    uint32_t next;
} LinkedLookupEntry;
_Static_assert(offsetof(LinkedLookupEntry, value) == 4, "LinkedLookupEntry layout");
_Static_assert(offsetof(LinkedLookupEntry, next) == 0x10, "LinkedLookupEntry layout");
_Static_assert(sizeof(LinkedLookupEntry) == 20, "LinkedLookupEntry stride");

static uint32_t linked_float_lookup(uint32_t self, uint32_t argument_bits)
{
    const LinkedLookupTable *table = GUEST(const LinkedLookupTable, self);
    const uint32_t initial_index = table->initial_index;
    const uint32_t head = table->head;
    const uint32_t selector = small_cvtt_f32(argument_bits);
    uint32_t index = (initial_index - 1u) & selector;
    uint32_t node = head + (index + index * 4u) * 4u;
    float argument;
    memcpy(&argument, &argument_bits, sizeof argument);

    for (;;) {
        const LinkedLookupEntry *entry = GUEST(const LinkedLookupEntry, node);
        if (entry->kind == 2u && entry->value == argument)
            return node + 8u;
        node = entry->next;
        if (node == 0)
            return 0x23F2F8u;
    }
}

void small_glue_linked_float_lookup(void)
{
    g_eax = linked_float_lookup(g_ecx, guest_arg(0));
    guest_return(4);
}

/* 0x001DD430: map a resource's type and auxiliary flags to its status.
 * The type is the masked value at the start of the resource; the auxiliary
 * dword is used only for the two more specific type cases. Writes nothing. */
typedef struct {
    uint32_t type_flags;
    uint8_t padding[8];
    uint32_t auxiliary_flags;
} SmallResourceType;
_Static_assert(sizeof(SmallResourceType) == 0x10, "SmallResourceType size");
_Static_assert(offsetof(SmallResourceType, auxiliary_flags) == 0x0C,
               "SmallResourceType auxiliary layout");

static uint32_t small_resource_type_status(uint32_t resource)
{
    const SmallResourceType *r = GUEST(const SmallResourceType, resource);
    switch (r->type_flags & 0x70000u) {
    case 0x00000u: return 6u;
    case 0x10000u: return 7u;
    case 0x20000u: return 8u;
    case 0x30000u: return 9u;
    case 0x40000u:
        if (r->auxiliary_flags & 4u) return 5u;
        return (r->auxiliary_flags & 0xF0u) > 0x20u ? 4u : 3u;
    case 0x50000u:
        return (r->auxiliary_flags & 0xF0u) > 0x20u ? 2u : 1u;
    default: return 10u;
    }
}

void small_glue_resource_type_status(void)
{
    g_eax = small_resource_type_status(guest_arg(0));
    guest_return(4);
}

/* 0x00197470 (24 bytes): a tag dispatch on the dword at this. Tag 0 returns
 * the dword the pointer at this+4 points at; tag 4 returns the dword at
 * (that pointer)+4; any other tag is the value itself. Plain return, no
 * stack args; writes nothing. */
static uint32_t small_tag_dispatch(uint32_t self)
{
    uint32_t v = GUEST_U32(self);
    uint32_t ptr_at = self + 4u;
    if (v == 0u) {
        uint32_t ptr = GUEST_U32(ptr_at);
        return GUEST_U32(ptr);
    }
    if (v == 4u) {
        uint32_t ptr = GUEST_U32(ptr_at);
        uint32_t at = ptr + 4u;
        return GUEST_U32(at);
    }
    return v;
}

void small_glue_tag_dispatch(void)
{
    g_eax = small_tag_dispatch(g_ecx);
    guest_return(0);
}

/* 0x00190BD0 (33 bytes): an indexed dword read with a bounds check; the
 * index and the object arrive in registers, plain return. A negative index
 * reads at [self]+index*8; a non-negative one reads at [self+0x10]+index*8-8
 * and returns -1 when that address is >= [self] (unsigned). A zero address
 * also returns -1. Writes nothing. */
static uint32_t small_indexed_read(uint32_t self, int32_t index)
{
    uint32_t addr;
    uint32_t base_at = self + 0x10u;
    if (index < 0) {
        addr = GUEST_U32(self) + (uint32_t)index * 8u;
    } else {
        addr = GUEST_U32(base_at) + (uint32_t)index * 8u - 8u;
        if (addr >= GUEST_U32(self))
            return 0xFFFFFFFFu;
    }
    if (addr == 0u)
        return 0xFFFFFFFFu;
    return GUEST_U32(addr);
}

void small_glue_indexed_read(void)
{
    g_eax = small_indexed_read(g_ecx, (int32_t)g_edx);
    guest_return(0);
}

/* 0x00197A90 (45 bytes): a linked-list search. The start node is computed
 * from the object: ([self+8]-1) & *ptr, scaled by 20, added to [self]. Then
 * walk the nodes (next pointer at +0x10) looking for one whose first dword
 * is 3 and whose second dword is ptr itself; return that node+8, or the
 * constant 0x23F2F8 when the list ends. Registers in, plain return; writes
 * nothing. */
static uint32_t small_list_search(uint32_t self, uint32_t ptr)
{
    uint32_t a_at = self + 8u;
    uint32_t base = GUEST_U32(self);
    uint32_t a = (GUEST_U32(a_at) - 1u) & GUEST_U32(ptr);
    uint32_t node = base + a * 20u;
    while (node != 0u) {
        uint32_t f_at = node + 4u;
        uint32_t next_at = node + 0x10u;
        if (GUEST_U32(node) == 3u && GUEST_U32(f_at) == ptr)
            return node + 8u;
        node = GUEST_U32(next_at);
    }
    return 0x23F2F8u;
}

void small_glue_list_search(void)
{
    g_eax = small_list_search(g_ecx, g_edx);
    guest_return(0);
}

/* 0x0019FD10 (60 bytes): walk a list from [self+0x184] until the sentinel
 * [[self+0x180]+4], accumulating ([node+0x10]-[node+0x14])*[node+0xC] per
 * node (node = [cur+8], next = [cur+4]); return the sum. Registers in,
 * plain return; writes nothing. */
static uint32_t small_list_sum(uint32_t self)
{
    uint32_t cur_at = self + 0x184u;
    uint32_t obj2_at = self + 0x180u;
    uint32_t cur = GUEST_U32(cur_at);
    uint32_t obj2 = GUEST_U32(obj2_at);
    uint32_t end_at = obj2 + 4u;
    uint32_t end = GUEST_U32(end_at);
    uint32_t sum = 0u;
    while (cur != end) {
        uint32_t n8_at = cur + 8u;
        uint32_t node = GUEST_U32(n8_at);
        uint32_t n16_at = node + 0x10u;
        uint32_t n14_at = node + 0x14u;
        uint32_t n12_at = node + 0xCu;
        uint32_t next_at = cur + 4u;
        uint32_t diff = GUEST_U32(n16_at) - GUEST_U32(n14_at);
        uint32_t next = GUEST_U32(next_at);
        sum += diff * GUEST_U32(n12_at);
        cur = next;
    }
    return sum;
}

void small_glue_list_sum(void)
{
    g_eax = small_list_sum(g_ecx);
    guest_return(0);
}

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

/* The physics body of a game object, as far as these three routines call its methods. */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t position;           /* +0x1C  (out) */
    uint8_t  unknown_0x20[0x3C - 0x20];
    uint32_t attribute;          /* +0x3C  (index), 0x0012ADC0 in every class */
    uint8_t  unknown_0x40[0x80 - 0x40];
    uint32_t collision_filter;   /* +0x80  (), 0x0012AA40 in every class */
} PhysicsBodyVtable;
_Static_assert(offsetof(PhysicsBodyVtable, position) == 0x1C, "PhysicsBodyVtable layout");
_Static_assert(offsetof(PhysicsBodyVtable, attribute) == 0x3C, "PhysicsBodyVtable layout");
_Static_assert(offsetof(PhysicsBodyVtable, collision_filter) == 0x80, "PhysicsBodyVtable layout");
typedef struct { uint32_t vtable; } PhysicsBodyHead;

static const PhysicsBodyVtable *physics_body_vtable(uint32_t body_va)
{
    return GUEST(const PhysicsBodyVtable, GUEST(const PhysicsBodyHead, body_va)->vtable);
}

/* 0x0007D3E0 (slot +0x48 of the 15 physics-body vtables): the game object the body belongs
 * to, kept as the body's attribute 1. The contact events ask it of both bodies. */
enum { BODY_ATTRIBUTE_OWNER = 1 };

static uint32_t body_owner_object(uint32_t body_va)
{
    const uint32_t index = BODY_ATTRIBUTE_OWNER;
    return guest_thiscall(physics_body_vtable(body_va)->attribute, body_va, 1, &index);
}

void small_glue_body_owner_object(void) { g_eax = body_owner_object(g_ecx); guest_return(0); }

/* 0x0012AA50 (slot +0x78 of the same vtables): the name (crc) of the body's collision layer:
 * the low five bits of its filter word, looked up in the layer table. */
#define LAYER_TABLE_VA      0x00132050u          /* () the table's address */
#define LAYER_TABLE_NAME_VA 0x00136150u          /* thiscall (table), (layer) */
enum { FILTER_LAYER_MASK = 0x1F };

static uint32_t body_layer_name(uint32_t body_va)
{
    const uint32_t layer = guest_thiscall(physics_body_vtable(body_va)->collision_filter, body_va, 0, NULL)
                           & FILTER_LAYER_MASK;
    const uint32_t table = guest_thiscall(LAYER_TABLE_VA, body_va, 0, NULL);
    return guest_thiscall(LAYER_TABLE_NAME_VA, table, 1, &layer);
}

void small_glue_body_layer_name(void) { g_eax = body_layer_name(g_ecx); guest_return(0); }

/* 0x00135620: pass the call on to the object held at +0x18, its method +0x1C. In the
 * character proxies (slot +0x4C of the vtables 0x002376E8 and 0x00237FA8) that object is the
 * physics body and the method gives its position; 0x000117D0 uses the same code to run
 * the current state of an actor's state machine, whose method takes no argument. */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t held; } Holder18;               /* +0x18 */
_Static_assert(offsetof(Holder18, held) == 0x18, "Holder18 layout");

static void forward_to_held(const Holder18 *holder)
{
    guest_tail_jump(physics_body_vtable(holder->held)->position, holder->held);
}

/* thiscall; the arguments and the return are the method's own. eax holds the method's vtable
 * at the jump, which a method that does nothing leaves there. */
void small_glue_forward_to_held(void)
{
    const Holder18 *holder = GUEST(const Holder18, g_ecx);
    g_eax = GUEST(const PhysicsBodyHead, holder->held)->vtable;
    forward_to_held(holder);
}

/* A body's position is three floats at the first argument. Two of the classes turn an offset
 * by the body's orientation on the way, which refreshes the four floats the body keeps of it
 * (0x00133220, 0x0012CE10). Every state class of the actors has the method that does nothing. */
#define BODY_POSITION_PLAIN_VA    0x00128B80u
#define BODY_POSITION_COPIED_VA   0x001239C0u
#define BODY_POSITION_OFFSET_VA   0x001327F0u    /* orientation kept at +0x34 */
#define BODY_POSITION_OFFSET_2_VA 0x0012C3E0u    /* orientation kept at +0x38 */
#define STATE_METHOD_NOTHING_VA   0x00029B30u
typedef struct { uint8_t unknown_0x00[0x34]; float orientation[4]; } OrientedBody34;
typedef struct { uint8_t unknown_0x00[0x38]; float orientation[4]; } OrientedBody38;

int small_writes_forward_to_held(GuestRange *out, int max)
{
    const uint32_t held = GUEST(const Holder18, g_ecx)->held;
    const uint32_t method = physics_body_vtable(held)->position;
    int n;
    if (method == STATE_METHOD_NOTHING_VA)
        return 0;
    n = add_write_range(out, max, 0, guest_arg(0), sizeof(float) * 3);
    switch (method) {
    case BODY_POSITION_PLAIN_VA: case BODY_POSITION_COPIED_VA:
        return n;
    case BODY_POSITION_OFFSET_VA:
        return add_write_range(out, max, n, held + (uint32_t)offsetof(OrientedBody34, orientation), sizeof(float) * 4);
    case BODY_POSITION_OFFSET_2_VA:
        return add_write_range(out, max, n, held + (uint32_t)offsetof(OrientedBody38, orientation), sizeof(float) * 4);
    default:
        return -1;
    }
}

/* 0x000112D0: the word at +0x18 of the member an actor's method +0x114 gives the address of
 * (the method only adds an offset). The callers read a name (crc) through it. */
typedef struct { uint8_t unknown_0x000[0x114]; uint32_t member; } ActorVtable114;     /* +0x114 */
_Static_assert(offsetof(ActorVtable114, member) == 0x114, "ActorVtable114 layout");

static uint32_t actor_member_current(uint32_t actor_va)
{
    const uint32_t vtable = GUEST(const PhysicsBodyHead, actor_va)->vtable;
    const uint32_t member = guest_thiscall(GUEST(const ActorVtable114, vtable)->member, actor_va, 0, NULL);
    return GUEST(const Holder18, member)->held;
}

void small_glue_actor_member_current(void) { g_eax = actor_member_current(g_ecx); guest_return(0); }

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

/* Round up to a power of two, with a minimum of four. */
static uint32_t power_of_two_at_least(uint32_t value)
{
    uint32_t result = 4;
    if (value < 4) return result;
    do {
        result <<= 1;
    } while (result <= value);
    return result;
}

void small_glue_power_of_two_at_least(void)
{
    g_eax = power_of_two_at_least(g_ecx);
    guest_return(0);
}

/* Find the first set bit from the least significant end. */
static uint32_t lowest_bit_index(uint32_t value)
{
    for (uint32_t index = 0; index < 32; ++index)
        if (value & (1u << index)) return index;
    return 0;
}

void small_glue_lowest_bit_index(void)
{
    if (g_ecx != 0) g_eax = lowest_bit_index(g_ecx);
    g_eflags = (g_eflags & ~0x40u) | ((g_ecx == 0) ? 0x40u : 0u);
    guest_return(0);
}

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

/* 0x00136C90 (a virtual test): one more class's ids. */
static const uint32_t k_ids_136c90[] = { 0xD12703CDu, 0x7E1FE4E4u, 0xFFEE9E41u };
void small_glue_is_message_136c90(void) { glue_is_one_of(k_ids_136c90, 3); }

/* 0x00133B20 and 0x00135970 (first slot of the ragdoll class 0x00237C18 and of 0x00237FA8): theirs. */
static const uint32_t k_ids_133b20[] = { 0x17B5D8B5u, 0xD603748Bu, 0x1CCAFDCCu, 0x3F36394Cu };
static const uint32_t k_ids_135970[] = { 0xA3E0CBC0u, 0x3F36394Cu };
void small_glue_is_message_133b20(void) { glue_is_one_of(k_ids_133b20, 4); }
void small_glue_is_message_135970(void) { glue_is_one_of(k_ids_135970, 2); }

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

/* 0x00081840: another float of the body: its height above what is under it (the
 * abilities compare it with 0.3 to tell whether the character stands). */
typedef struct { uint8_t unknown_0x00[0x20]; float height; } BodyHeight;    /* +0x20 */
_Static_assert(offsetof(BodyHeight, height) == 0x20, "BodyHeight layout");

static float body_height(const HasBody130 *o) { return GUEST(const BodyHeight, o->body)->height; }

void small_glue_body_height(void)
{ double r = body_height(GUEST(HasBody130, g_ecx)); guest_return(0); guest_return_st0(r); }

/* 0x00109D30 (a virtual getter): the float at +0x0C of the first entry of the object's
 * entry list, or 1 when it has no list. What the float scales: not yet known. */
typedef struct { uint8_t unknown_0x00[0x98]; uint32_t entries; } HasEntries98;  /* +0x98: may be 0 */
typedef struct { uint8_t unknown_0x00[8]; uint32_t first; } EntryList98;        /* +0x08 */
typedef struct { uint8_t unknown_0x00[0x0C]; float value; } Entry98;            /* +0x0C */
_Static_assert(offsetof(HasEntries98, entries) == 0x98, "HasEntries98 layout");
_Static_assert(offsetof(EntryList98, first) == 0x08, "EntryList98 layout");
_Static_assert(offsetof(Entry98, value) == 0x0C, "Entry98 layout");

static float first_entry_float_or_one(const HasEntries98 *o)
{
    if (!o->entries)
        return *GUEST(const float, GAME_FLOAT_1_VA);
    return GUEST(const Entry98, GUEST(const EntryList98, o->entries)->first)->value;
}

void small_glue_first_entry_float_or_one(void)
{ double r = first_entry_float_or_one(GUEST(const HasEntries98, g_ecx)); guest_return(0); guest_return_st0(r); }

/* 0x00043410 (a virtual getter of a part that sits 0x94 bytes into its owner, past the
 * pointer it starts from): a float four links away. What it is: not yet known. */
typedef struct { uint32_t source; uint8_t unknown_0x04[0x90]; } BeforePart94;   /* the part follows */
typedef struct { uint32_t holder; } Link43410;                                  /* +0x00 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t record; } Holder43410;    /* +0x18 */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t data; } Record43410;      /* +0x14 */
typedef struct { uint8_t unknown_0x00[0x50]; float value; } Data43410;          /* +0x50 */
_Static_assert(sizeof(BeforePart94) == 0x94, "BeforePart94 layout");
_Static_assert(offsetof(Holder43410, record) == 0x18, "Holder43410 layout");
_Static_assert(offsetof(Record43410, data) == 0x14, "Record43410 layout");
_Static_assert(offsetof(Data43410, value) == 0x50, "Data43410 layout");

static float linked_float_43410(const BeforePart94 *before)
{
    const Link43410 *link = GUEST(const Link43410, before->source);
    const Holder43410 *holder = GUEST(const Holder43410, link->holder);
    const Record43410 *record = GUEST(const Record43410, holder->record);
    return GUEST(const Data43410, record->data)->value;
}

void small_glue_linked_float_43410(void)
{
    double r = linked_float_43410(GUEST(const BeforePart94, g_ecx - (uint32_t)sizeof(BeforePart94)));
    guest_return(0);
    guest_return_st0(r);
}

/* 0x00042630, 0x00042640: two more slots of that part's vtable (0x002292C0: +0x14 and +0x20): the address of
 * something at +0x34, and a float: the one at +0x54, or 16 for an owner of the class C1562CFC. */
#define PART_CLASS_C1562CFC   0xC1562CFCu
#define PART_FLOAT_C1562CFC_VA 0x0022918Cu    /* 16.0f */
typedef struct {
    uint8_t unknown_0x00[0x34];
    uint8_t at_34[0x20];         /* +0x34 */
    float   value;               /* +0x54 */
} Part2292C0;
typedef struct { uint32_t unknown_0x00; uint32_t class_id; } ClassRecord2292C0;               /* +0x04 */
_Static_assert(offsetof(Part2292C0, at_34) == 0x34, "Part2292C0 layout");
_Static_assert(offsetof(Part2292C0, value) == 0x54, "Part2292C0 layout");

static uint32_t part_address_34(uint32_t part) { return part + (uint32_t)offsetof(Part2292C0, at_34); }

static float part_float_54(const Part2292C0 *part, const BeforePart94 *before)
{
    const Link43410 *link = GUEST(const Link43410, before->source);
    if (GUEST(const ClassRecord2292C0, link->holder)->class_id == PART_CLASS_C1562CFC)
        return *GUEST(const float, PART_FLOAT_C1562CFC_VA);
    return part->value;
}

void small_glue_part_address_34(void) { g_eax = part_address_34(g_ecx); guest_return(0); }

/* thiscall, plain ret, ST0 */
void small_glue_part_float_54(void)
{
    double r = part_float_54(GUEST(const Part2292C0, g_ecx), GUEST(const BeforePart94, g_ecx - (uint32_t)sizeof(BeforePart94)));
    guest_return(0);
    guest_return_st0(r);
}

/* 0x00052050: the float at +0x2A0 of a mover (slot +0x38 of the vtable 0x00229C48), use unknown. */
typedef struct { uint8_t unknown_0x00[0x2A0]; float value; } MoverFloat2A0;
_Static_assert(offsetof(MoverFloat2A0, value) == 0x2A0, "MoverFloat2A0 layout");

static float mover_float_2a0(const MoverFloat2A0 *o) { return o->value; }

void small_glue_mover_float_2a0(void)
{ double r = mover_float_2a0(GUEST(const MoverFloat2A0, g_ecx)); guest_return(0); guest_return_st0(r); }

/* 0x0008C190: is bit 3 of the flags word (+0x198) of the object's type record (+0x1C)
 * clear? What the bit marks: not yet known. */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t type_record; } HasTypeRecord1C;    /* +0x1C */
typedef struct { uint8_t unknown_0x000[0x198]; uint32_t flags; } TypeFlags198;           /* +0x198 */
_Static_assert(offsetof(HasTypeRecord1C, type_record) == 0x1C, "HasTypeRecord1C layout");
_Static_assert(offsetof(TypeFlags198, flags) == 0x198, "TypeFlags198 layout");
enum { TYPE_FLAG_BIT_3 = 1u << 3 };

static bool type_flag_bit_clear(const HasTypeRecord1C *o)
{
    return !(GUEST(const TypeFlags198, o->type_record)->flags & TYPE_FLAG_BIT_3);
}

/* the whole of eax is the answer, 0 or 1 */
void small_glue_type_flag_bit_clear(void)
{
    g_eax = type_flag_bit_clear(GUEST(const HasTypeRecord1C, g_ecx));
    guest_return(0);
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

/* 0x000BA420: the motion a rigid body goes back to when it is released: a body
 * whose current motion is the keyframed kind (type 6) has the motion it replaced
 * linked from it (field_0xc0, set by the type switch 0x000BAB10). 0 for a body in
 * any other motion. */
#define MOTION_TYPE_KEYFRAMED 6u
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t motion; } BodyWithMotion;      /* +0x3C */
typedef struct { uint32_t vtable; } MotionObject;
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t type; } MotionVtable;          /* +0x18: () -> type */
_Static_assert(offsetof(BodyWithMotion, motion) == 0x3C, "BodyWithMotion layout");
_Static_assert(offsetof(MotionVtable, type) == 0x18, "MotionVtable layout");

static uint32_t body_saved_motion(const BodyWithMotion *body)
{
    uint32_t vtable = GUEST(const MotionObject, body->motion)->vtable;
    uint32_t type = guest_thiscall(GUEST(const MotionVtable, vtable)->type, body->motion, 0, NULL);
    if (type != MOTION_TYPE_KEYFRAMED)
        return 0;
    return field_0xc0(GUEST(const ObjectWithField0xC0, body->motion));
}

/* thiscall, plain ret, one saved register. Writes nothing: the type method of every
 * motion class the bodies are given (built in 0x000BA4F0, 0x000BA750, 0x000BAB10;
 * vtables 0x002314F0, 0x00231570, 0x00231BD0, 0x00231C88, 0x00231D10, 0x00231D90)
 * only returns a constant. */
void small_glue_body_saved_motion(void)
{
    uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = body_saved_motion(GUEST(const BodyWithMotion, g_ecx));
    g_esp = entry;
    guest_return(0);
}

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

/* 0x0010D490: a virtual method of one argument that says yes; it fills the slots of 33 vtables. */
static bool always_true_of_one(void) { return true; }

/* thiscall, one argument not read; ret 4. No direct callers, so all of eax counts: al is the answer,
 * the rest is the caller's. */
void small_glue_true_1arg_10d490(void)
{
    g_eax = (g_eax & ~0xFFu) | always_true_of_one();
    guest_return(4);
}

/* 0x00106270: when the animated instance of a prop (the prop's +0x28) has something at its own +0x28, set
 * bit 0x10 among its dirty bits. Returns the instance. */
#define INSTANCE_DIRTY_10 0x10u
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t instance; } InstanceOwner28;
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t unknown_0x28;       /* +0x28  a pointer or a number: only tested */
    uint8_t  unknown_0x2C[0x20];
    uint32_t dirty;              /* +0x4C */
} DirtyInstance28;
_Static_assert(offsetof(InstanceOwner28, instance) == 0x28, "InstanceOwner28 layout");
_Static_assert(offsetof(DirtyInstance28, unknown_0x28) == 0x28, "DirtyInstance28 layout");
_Static_assert(offsetof(DirtyInstance28, dirty) == 0x4C, "DirtyInstance28 layout");

static uint32_t instance_mark_dirty_10(const InstanceOwner28 *owner)
{
    DirtyInstance28 *instance = GUEST(DirtyInstance28, owner->instance);
    if (instance->unknown_0x28)
        instance->dirty |= INSTANCE_DIRTY_10;
    return owner->instance;
}

/* thiscall, no arguments; plain ret; eax is left holding the instance (the callers do not read it) */
void small_glue_instance_mark_dirty_10(void)
{
    g_eax = instance_mark_dirty_10(GUEST(const InstanceOwner28, g_ecx));
    guest_return(0);
}

int small_writes_instance_mark_dirty_10(GuestRange *out, int max)
{
    const uint32_t instance = GUEST(const InstanceOwner28, g_ecx)->instance;
    return add_write_range(out, max, 0, instance + (uint32_t)offsetof(DirtyInstance28, dirty), sizeof(uint32_t));
}

/* 0x000FC330: set an object's fraction at +0x154, clamped to 0 .. 1, and with `at_once` the one at +0x150
 * as well (what it is now and what it goes to, it seems). */
typedef struct {
    uint8_t unknown_0x000[0x150];
    float   now;                 /* +0x150 */
    float   wanted;              /* +0x154 */
} FractionOwner150;
_Static_assert(offsetof(FractionOwner150, now) == 0x150, "FractionOwner150 layout");

static void wanted_fraction_set(FractionOwner150 *o, float fraction, bool at_once)
{
    const float one = *GUEST(const float, GAME_FLOAT_1_VA);
    float clamped = 0.0f;                /* not a number gives 0 */
    if (fraction > 0.0f)
        clamped = fraction > one ? one : fraction;
    o->wanted = clamped;
    if (at_once)
        o->now = clamped;
}

/* thiscall (float, bool in the low byte); ret 8; the callers read no result */
void small_glue_wanted_fraction_set(void)
{
    wanted_fraction_set(GUEST(FractionOwner150, g_ecx), *GUEST(const float, g_esp + 4u), (guest_arg(1) & 0xFFu) != 0);
    guest_return(8);
}

int small_writes_wanted_fraction_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(FractionOwner150, now), 2 * sizeof(float));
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

enum { MIX_WORD_SHIFT = 5, MIX_BYTE_SHIFT = 2, MIX_WORD_BIAS = 0x20 };

static uint32_t mix_byte_stream(uint32_t value, uint32_t source_va)
{
    const uint8_t *source = GUEST(const uint8_t, source_va);
    const uint32_t step = (value | MIX_WORD_BIAS) >> MIX_WORD_SHIFT;
    uint32_t remaining = value;
    uint32_t result = value;

    if (value < step)
        return result;

    for (uint32_t index = 0;;) {
        uint32_t next = (result << MIX_WORD_SHIFT) + (result >> MIX_BYTE_SHIFT);
        next += source[index++];
        result ^= next;
        remaining -= step;
        if (remaining < step)
            break;
    }
    return result;
}

void small_glue_mix_byte_stream(void)
{
    g_eax = mix_byte_stream(g_edx, g_eax);
    guest_return(0);
}

/* 0x00076DA0: the address of the sub-object embedded at +0x64. */
typedef struct { uint8_t unknown_0x00[0x64]; uint8_t child[1]; } HasEmbeddedChild;
_Static_assert(offsetof(HasEmbeddedChild, child) == 0x64, "HasEmbeddedChild layout");

static uint32_t embedded_child_address(uint32_t self)
{
    return self + (uint32_t)offsetof(HasEmbeddedChild, child);
}

void small_glue_embedded_child_address(void)
{
    g_eax = embedded_child_address(g_ecx);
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

/* 0x0005A530, 0x0005A540: two methods of the class at 0x0005A4F0 (slots +0x0C and +0x10 of what follows that
 * routine in its vtable) that hand the question on to the sound manager's slots +0x20 and +0x24. In this
 * game's one class of sound manager (vtable 0x00232FD8) the first does nothing and the second says yes. */
#define SOUND_MANAGER_GLOBAL_VA 0x0024B87Cu
#define ALWAYS_YES_METHOD_VA    0x0011D550u
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t slot_0x20, slot_0x24; } ForwardedSoundVtable;
_Static_assert(offsetof(ForwardedSoundVtable, slot_0x24) == 0x24, "ForwardedSoundVtable layout");

static const ForwardedSoundVtable *sound_manager_vtable(void)
{
    return GUEST(const ForwardedSoundVtable, GUEST_U32(GUEST_U32(SOUND_MANAGER_GLOBAL_VA)));
}

static uint32_t forward_to_sounds_20(void)
{
    return guest_thiscall(sound_manager_vtable()->slot_0x20, GUEST_U32(SOUND_MANAGER_GLOBAL_VA), 0, NULL);
}

static uint32_t forward_to_sounds_24(void)
{
    return guest_thiscall(sound_manager_vtable()->slot_0x24, GUEST_U32(SOUND_MANAGER_GLOBAL_VA), 0, NULL);
}

/* No arguments, ecx not read; the call is a tail jump to a method with a plain ret. What reads the
 * result is not known (vtable methods), so all of it is kept: the manager's vtable is in the result
 * register at the jump. */
void small_glue_forward_to_sounds_20(void)
{
    g_eax = GUEST_U32(GUEST_U32(SOUND_MANAGER_GLOBAL_VA));
    g_eax = forward_to_sounds_20();
    guest_return(0);
}

void small_glue_forward_to_sounds_24(void)
{
    g_eax = GUEST_U32(GUEST_U32(SOUND_MANAGER_GLOBAL_VA));
    g_eax = forward_to_sounds_24();
    guest_return(0);
}

/* nothing, with the two methods named above; no other was found */
int small_writes_forward_to_sounds(GuestRange *out, int max)
{
    const ForwardedSoundVtable *methods = sound_manager_vtable();
    (void)out; (void)max;
    return methods->slot_0x20 == EMPTY_METHOD_VA && methods->slot_0x24 == ALWAYS_YES_METHOD_VA ? 0 : -1;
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

/* Small methods of a character and of the parts embedded in it. */

/* 0x00012050: slot +0x74 of a body-owner interface (vtable 0x00226648 and eight others): has it nothing at
 * +0x14? */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t held; } HeldAt14;
_Static_assert(offsetof(HeldAt14, held) == 0x14, "HeldAt14 layout");

static bool holds_nothing_at_14(const HeldAt14 *o) { return o->held == 0; }

void small_glue_holds_nothing_at_14(void) { g_eax = holds_nothing_at_14(GUEST(const HeldAt14, g_ecx)); guest_return(0); }

/* 0x000435D0: the body-owner interface of an object (at +0xC0), or 0 for no object. 0x000122D0: the same,
 * asked of the sub-object at +0xBC: step back to the object first. */
#define BODY_INTERFACE_OF_VA 0x000435D0u
typedef struct { uint8_t unknown_0x00[0xC0]; uint8_t body_interface[1]; } HasBodyInterface;
_Static_assert(offsetof(HasBodyInterface, body_interface) == 0xC0, "HasBodyInterface layout");

static uint32_t body_interface_of(uint32_t object)
{
    return object ? object + (uint32_t)offsetof(HasBodyInterface, body_interface) : 0;
}

static uint32_t body_interface_of_owner(uint32_t sub_object)
{
    return guest_thiscall(BODY_INTERFACE_OF_VA, sub_object - (uint32_t)offsetof(HasSubObjectBC, sub_object), 0, NULL);
}

void small_glue_body_interface_of(void)       { g_eax = body_interface_of(g_ecx); guest_return(0); }
/* a tail jump */
void small_glue_body_interface_of_owner(void) { g_eax = body_interface_of_owner(g_ecx); guest_return(0); }

/* 0x00016F00: the byte at +0xC5 of a pedestrian (slot of the vtable 0x00226CB0), use unknown. */
typedef struct { uint8_t unknown_0x00[0xC5]; uint8_t byte_c5; } HasByteC5;
_Static_assert(offsetof(HasByteC5, byte_c5) == 0xC5, "HasByteC5 layout");

static uint8_t pedestrian_byte_c5(const HasByteC5 *o) { return o->byte_c5; }

/* only the low byte is set; no static caller says how much of it is read, so the rest is the caller's */
void small_glue_pedestrian_byte_c5(void)
{
    g_eax = (g_eax & ~0xFFu) | pedestrian_byte_c5(GUEST(const HasByteC5, g_ecx));
    guest_return(0);
}

/* 0x00016F10: may a character's marked state (+0x3D4) be used: is it on, and the number that goes with it
 * (+0x3CC) set, that is not negative? What the two are for is not known. */
typedef struct {
    uint8_t unknown_0x000[0x3CC];
    int32_t number;              /* +0x3CC  negative: none */
    uint8_t unknown_0x3D0[4];
    uint8_t on;                  /* +0x3D4 */
} MarkedCharacter;
_Static_assert(offsetof(MarkedCharacter, number) == 0x3CC, "MarkedCharacter layout");
_Static_assert(offsetof(MarkedCharacter, on) == 0x3D4, "MarkedCharacter layout");

static bool character_mark_is_set(const MarkedCharacter *c) { return c->on && c->number >= 0; }

void small_glue_character_mark_is_set(void) { g_eax = character_mark_is_set(GUEST(const MarkedCharacter, g_ecx)); guest_return(0); }

/* 0x000174F0: what a pedestrian calls itself (its vtable 0x00226CB0, slot +0x44): the address of the
 * string "pedestrian". */
#define PEDESTRIAN_STRING_VA 0x00226D7Cu

static uint32_t pedestrian_class_string(void) { return PEDESTRIAN_STRING_VA; }

void small_glue_pedestrian_class_string(void) { g_eax = pedestrian_class_string(); guest_return(0); }

/* 0x00018A30: has a character a choice of clips for this kind of moment? Asked of the table at +0x230
 * (0x0001AD30, which picks one at random on the way: the generator moves on). */
#define CLIP_CHOICE_EXISTS_VA 0x0001AD30u   /* thiscall (kind) -> 0 or 1 */
#define CLIP_CHOICE_RNG_VA    0x00278A58u   /* the generator 0x0001AAD0 draws from */
typedef struct { uint8_t unknown_0x00[0x230]; uint8_t clip_choices[1]; } HasClipChoices;
_Static_assert(offsetof(HasClipChoices, clip_choices) == 0x230, "HasClipChoices layout");

static uint32_t character_has_clip_choice(uint32_t character, uint32_t kind)
{
    return guest_thiscall(CLIP_CHOICE_EXISTS_VA, character + (uint32_t)offsetof(HasClipChoices, clip_choices), 1, &kind);
}

/* thiscall, one argument, popped by the target of a tail jump: ret 4 */
void small_glue_character_has_clip_choice(void)
{
    g_eax = character_has_clip_choice(g_ecx, guest_arg(0));
    guest_return(4);
}

int small_writes_character_has_clip_choice(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, CLIP_CHOICE_RNG_VA, sizeof(uint32_t));
}

/* 0x00013630: is the object a reference names still the one behind its handle? If not, forget both. */
typedef struct {
    uint32_t expected;           /* +0x00  what the handle's first word was */
    uint32_t handle;             /* +0x04  0: none */
} CheckedReference;
_Static_assert(sizeof(CheckedReference) == 8, "CheckedReference layout");

static bool checked_reference_holds(CheckedReference *ref)
{
    if (!ref->handle)
        return false;
    if (*GUEST(const uint32_t, ref->handle) == ref->expected)
        return true;
    ref->expected = 0;
    ref->handle = 0;
    return false;
}

/* every caller reads the low byte only */
void small_glue_checked_reference_holds(void) { g_eax = checked_reference_holds(GUEST(CheckedReference, g_ecx)); guest_return(0); }

int small_writes_checked_reference_holds(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(CheckedReference)); }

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

/* ---------------------------------------------------------------- easy batch 12 */

/* 0x000A12C0: the first dword of the object the owner (at +0xD4) points to. */
typedef struct { uint8_t unknown_0x00[0xD4]; uint32_t owner; } HasOwnerD4;
_Static_assert(offsetof(HasOwnerD4, owner) == 0xD4, "HasOwnerD4 layout");
static uint32_t owner_first_dword(const HasOwnerD4 *o) { return *GUEST(const uint32_t, o->owner); }
void small_glue_owner_first_dword(void) { g_eax = owner_first_dword(GUEST(HasOwnerD4, g_ecx)); guest_return(0); }

/* 0x000E9080: count one more use in the byte at +0x92 of the object the global
 * 0x00251D6C points to. Returns that object. */
typedef struct { uint8_t unknown_0x00[0x92]; uint8_t use_count; } UseCounted92;
_Static_assert(offsetof(UseCounted92, use_count) == 0x92, "UseCounted92 layout");
#define USE_COUNTED_HOLDER_VA 0x00251D6Cu
static uint32_t use_counted_bump(void)
{
    uint32_t holder = GUEST_U32(USE_COUNTED_HOLDER_VA);
    GUEST(UseCounted92, holder)->use_count++;
    return holder;
}
void small_glue_use_counted_bump(void) { g_eax = use_counted_bump(); guest_return(0); }
int small_writes_use_counted_bump(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(USE_COUNTED_HOLDER_VA) + (uint32_t)offsetof(UseCounted92, use_count), 1);
}

/* 0x0012B5F0: store the low byte of the argument in the byte at +0xB1. The result
 * keeps its upper bits and has that byte in al. */
typedef struct { uint8_t unknown_0x00[0xB1]; uint8_t flag_0xB1; } ByteB1;
_Static_assert(offsetof(ByteB1, flag_0xB1) == 0xB1, "ByteB1 layout");
static void set_byte_b1(ByteB1 *o, uint8_t v) { o->flag_0xB1 = v; }
void small_glue_set_byte_b1(void)
{
    uint8_t v = (uint8_t)guest_arg(0);
    set_byte_b1(GUEST(ByteB1, g_ecx), v);
    g_eax = (g_eax & ~0xFFu) | v;
    guest_return(4);
}
int small_writes_set_byte_b1(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ByteB1, flag_0xB1), 1);
}

/* 0x0001AF50 and 0x000214A0: does the flag word whose address is the argument have the
 * bit (1 or 0xF mask) set? The game's own flags_any (0x000417A0) answers. */
#define FLAGS_ANY_METHOD_VA 0x000417A0u
static uint32_t flags_any_with_mask(uint32_t flags_va, uint32_t mask)
{
    return guest_thiscall(FLAGS_ANY_METHOD_VA, flags_va, 1, &mask);
}
void small_glue_flags_any_1(void) { g_eax = flags_any_with_mask(guest_arg(0), 0x1u); guest_return(4); }
void small_glue_flags_any_f(void) { g_eax = flags_any_with_mask(guest_arg(0), 0xFu); guest_return(4); }

/* 0x001A18E0: clear the two words at +0x1C and +0x1E. Returns 0. */
typedef struct { uint8_t unknown_0x00[0x1C]; uint16_t word_0x1C; uint16_t word_0x1E; } Words1C;
_Static_assert(offsetof(Words1C, word_0x1E) == 0x1E, "Words1C layout");
static uint32_t clear_words_1c(Words1C *o) { o->word_0x1E = 0; o->word_0x1C = 0; return 0; }
void small_glue_clear_words_1c(void) { g_eax = clear_words_1c(GUEST(Words1C, g_ecx)); guest_return(0); }
int small_writes_clear_words_1c(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Words1C, word_0x1C), 4);
}

/* 0x001AA300: set a four-dword record (the argument) to 0, 0x110, 0x44, 7. Returns it. */
typedef struct { uint32_t zero; uint32_t size_0x110; uint32_t size_0x44; uint32_t count_7; } FourDwordInit;
_Static_assert(sizeof(FourDwordInit) == 16, "FourDwordInit layout");
static uint32_t four_dword_init(FourDwordInit *r, uint32_t va)
{
    r->zero = 0;
    r->size_0x44 = 0x44;
    r->size_0x110 = 0x110;
    r->count_7 = 7;
    return va;
}
void small_glue_four_dword_init(void) { uint32_t r = guest_arg(0); g_eax = four_dword_init(GUEST(FourDwordInit, r), r); guest_return(4); }
int small_writes_four_dword_init(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(FourDwordInit));
}

/* 0x0012AED0: does the object the child (at +0x20) points to have a nonzero dword at +8?
 * Returns the answer in al. */
typedef struct { uint8_t unknown_0x00[8]; uint32_t value_0x08; } HasValue08;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t child; } HasChild20;
_Static_assert(offsetof(HasValue08, value_0x08) == 8, "HasValue08 layout");
_Static_assert(offsetof(HasChild20, child) == 0x20, "HasChild20 layout");
static bool child_value_08_set(const HasChild20 *o) { return GUEST(const HasValue08, o->child)->value_0x08 != 0; }
void small_glue_child_value_08_set(void)
{
    uint32_t child = GUEST(HasChild20, g_ecx)->child;
    bool set = child_value_08_set(GUEST(HasChild20, g_ecx));
    g_eax = (child & ~0xFFu) | (set ? 1u : 0u);   /* al only: the child's address above */
    guest_return(0);
}

/* 0x001A5E80: copy three dwords (+0x00, +0x10, +0x20) of the object at +0x30 into the
 * first three words of a four-word record (the argument), the fourth set to 0. Returns it. */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t source; } HasSource30;
typedef struct { uint32_t first; uint8_t unknown_0x04[0x0C]; uint32_t second; uint8_t unknown_0x14[0x0C]; uint32_t third; } Source3Words;
typedef struct { uint32_t first; uint32_t second; uint32_t third; uint32_t zero; } FourWordRecord;
_Static_assert(offsetof(HasSource30, source) == 0x30, "HasSource30 layout");
_Static_assert(offsetof(Source3Words, second) == 0x10, "Source3Words layout");
_Static_assert(offsetof(Source3Words, third) == 0x20, "Source3Words layout");
_Static_assert(sizeof(FourWordRecord) == 16, "FourWordRecord layout");
static uint32_t source_words_copy(const HasSource30 *o, FourWordRecord *r, uint32_t r_va)
{
    const Source3Words *s = GUEST(const Source3Words, o->source);
    r->first = s->first;
    r->second = s->second;
    r->third = s->third;
    r->zero = 0;
    return r_va;
}
void small_glue_source_words_copy(void)
{
    uint32_t r = guest_arg(0);
    g_eax = source_words_copy(GUEST(HasSource30, g_ecx), GUEST(FourWordRecord, r), r);
    guest_return(4);
}
int small_writes_source_words_copy(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(FourWordRecord));
}

/* 0x00070670: an empty method (0x000C7E80) takes the message id; message 0x84EBAEED
 * then copies the world's clock dword (at +0x0C) into the dword at +0x5C. Returns
 * true when it did (the result register then holds the world's address). */
#define CLOCK_COPY_MESSAGE 0x84EBAEEDu
#define CLOCK_COPY_NOOP_VA 0x000C7E80u
typedef struct { uint8_t unknown_0x00[0x5C]; uint32_t clock_0x5C; } ClockCopy5C;
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t clock_bits; } WorldClockBits;
_Static_assert(offsetof(ClockCopy5C, clock_0x5C) == 0x5C, "ClockCopy5C layout");
_Static_assert(offsetof(WorldClockBits, clock_bits) == 0x0C, "WorldClockBits layout");
static bool clock_copy_on_message(uint32_t self, uint32_t message)
{
    guest_thiscall(CLOCK_COPY_NOOP_VA, self, 1, &message);
    if (message != CLOCK_COPY_MESSAGE) return false;
    GUEST(ClockCopy5C, self)->clock_0x5C = GUEST(const WorldClockBits, GUEST_U32(WORLD_VA))->clock_bits;
    return true;
}
void small_glue_clock_copy_on_message(void)
{
    uint32_t self = g_ecx;
    if (clock_copy_on_message(self, guest_arg(0))) g_eax = GUEST_U32(WORLD_VA);
    guest_return(4);
}
int small_writes_clock_copy_on_message(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ClockCopy5C, clock_0x5C), 4);
}

/* 0x001360B0: should two objects interact? The answer byte goes to the first argument
 * (filters_interact, as for 0x00135F00), for the filter word at +0x24 of the second
 * object and the one at +0x1C of the third. Returns the first argument. */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t filter; } Filter24;   /* +0x24 */
_Static_assert(offsetof(Filter24, filter) == 0x24, "Filter24 layout");
static uint32_t objects_interact_24_1c(uint32_t out, const Filter24 *a, const Filtered *b)
{
    *GUEST(uint8_t, out) = (uint8_t)filters_interact(a->filter, b->filter);
    return out;
}
void small_glue_objects_interact_24_1c(void)
{
    g_eax = objects_interact_24_1c(guest_arg(0), GUEST(Filter24, guest_arg(1)), GUEST(Filtered, guest_arg(2)));
    guest_return(12);
}

/* A shape made of parts knows the collision filter of each part by its key. */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t kind;               /* +0x14  () the shape's type number, a constant */
    uint8_t  unknown_0x18[0x38 - 0x18];
    uint32_t part_filter;        /* +0x38  (key) */
} ShapeVtable;
_Static_assert(offsetof(ShapeVtable, kind) == 0x14, "ShapeVtable layout");
_Static_assert(offsetof(ShapeVtable, part_filter) == 0x38, "ShapeVtable layout");

typedef struct {
    uint32_t vtable;             /* +0x00  ShapeVtable * */
    uint8_t  unknown_0x04[8];
    uint32_t inner;              /* +0x0C  CollisionShape *, in a shape that wraps another */
} CollisionShape;
_Static_assert(offsetof(CollisionShape, inner) == 0x0C, "CollisionShape layout");

static uint32_t shape_part_filter(uint32_t shape_va, uint32_t key)
{
    const uint32_t vtable = GUEST(const CollisionShape, shape_va)->vtable;
    return guest_thiscall(GUEST(const ShapeVtable, vtable)->part_filter, shape_va, 1, &key);
}

/* 0x00136080 (the first method of the filter's ray-cast interface, vtable 0x00238080 at
 * +0x10 of the filter): may a ray hit the part `key` of a shape? The answer of
 * filters_interact (0x00135EA0) for the ray's filter word (+0x20 of the cast) and the
 * part's goes to *out; returns out. */
#define FILTERS_INTERACT_VA 0x00135EA0u          /* (out, filter, filter) */
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t filter; } RayCastInput;        /* +0x20 */
_Static_assert(offsetof(RayCastInput, filter) == 0x20, "RayCastInput layout");
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t ray_interface; } CollisionFilter;   /* +0x10 */
_Static_assert(offsetof(CollisionFilter, ray_interface) == 0x10, "CollisionFilter layout");

static uint32_t ray_may_hit_part(uint32_t filter_va, uint32_t out, const RayCastInput *input,
                                 uint32_t shape_va, uint32_t key)
{
    const uint32_t part = shape_part_filter(shape_va, key);
    const uint32_t args[3] = { out, input->filter, part };
    guest_thiscall(FILTERS_INTERACT_VA, filter_va, 3, args);
    return out;
}

/* thiscall (the interface), (out, input, shape, key); ret 0x10; two saved registers */
void small_glue_ray_may_hit_part(void)
{
    const uint32_t entry = g_esp;
    const uint32_t filter = g_ecx - (uint32_t)offsetof(CollisionFilter, ray_interface);
    const uint32_t out = guest_arg(0), input = guest_arg(1), shape = guest_arg(2), key = guest_arg(3);
    g_esp = entry - 8u;
    g_eax = ray_may_hit_part(filter, out, GUEST(const RayCastInput, input), shape, key);
    g_esp = entry;
    guest_return(0x10);
}

/* One side of a collision test. A part of a compound shape has a parent; the outermost
 * one belongs to the body and has the body's filter word. */
#define NO_PART_KEY 0xFFFFFFFFu
typedef struct {
    uint32_t shape;              /* +0x00  CollisionShape * */
    uint32_t key;                /* +0x04  the part's key in its parent, or NO_PART_KEY */
    uint32_t unknown_0x08;
    uint32_t parent;             /* +0x0C  CollisionSide *, 0 for the outermost */
    uint8_t  unknown_0x10[0x0C];
    uint32_t filter;             /* +0x1C  meaningful in the outermost */
} CollisionSide;
_Static_assert(offsetof(CollisionSide, parent) == 0x0C, "CollisionSide layout");
_Static_assert(offsetof(CollisionSide, filter) == 0x1C, "CollisionSide layout");

static uint32_t outermost_filter(const CollisionSide *side)
{
    while (side->parent)
        side = GUEST(const CollisionSide, side->parent);
    return side->filter;
}

/* the traits of each shape type (what else the bits say: not yet known) */
enum {
    SHAPE_HAS_PART_FILTERS     = 1u << 2,
    SHAPE_WRAPS_PART_FILTERS   = 1u << 3,
    SHAPE_ENDS_PART_SEARCH     = 1u << 9
};
typedef struct { uint8_t unknown_0x000[0x10C]; uint32_t traits[1]; } ShapeDispatcher;   /* +0x10C, by type */
_Static_assert(offsetof(ShapeDispatcher, traits) == 0x10C, "ShapeDispatcher layout");
typedef struct { uint32_t dispatcher; } CollisionInput;

/* The filter word of a part: that of the nearest enclosing shape which keeps one for each
 * part, itself or in the shape it wraps. 0 when there is none; the caller then takes the body's. */
static uint32_t enclosing_part_filter(const CollisionInput *input, const CollisionSide *side)
{
    if (side->key == NO_PART_KEY)
        return outermost_filter(side);
    uint32_t at = side->parent;
    do {
        const CollisionSide *around = GUEST(const CollisionSide, at);
        const uint32_t vtable = GUEST(const CollisionShape, around->shape)->vtable;
        const uint32_t kind = guest_thiscall(GUEST(const ShapeVtable, vtable)->kind, around->shape, 0, NULL);
        const uint32_t traits = GUEST(const ShapeDispatcher, input->dispatcher)->traits[kind];
        if (traits & SHAPE_HAS_PART_FILTERS)
            return shape_part_filter(around->shape, side->key);
        if (traits & SHAPE_WRAPS_PART_FILTERS)
            return shape_part_filter(GUEST(const CollisionShape, around->shape)->inner, side->key);
        if (traits & SHAPE_ENDS_PART_SEARCH)
            return outermost_filter(side);
        at = around->parent;
    } while (at);
    return 0;
}

/* 0x00135F30 (the first method of the filter's compound-shape interface, vtable 0x00238088):
 * may side a touch the part `key` of the compound shape on side b? A filter word of 0 stands
 * for the word of the body. Same test as filters_interact (written out again in the original).
 * The answer goes to *out; returns out. */
static uint32_t side_may_touch_part(uint32_t out, const CollisionInput *input, const CollisionSide *a,
                                    const CollisionSide *b, uint32_t compound_va, uint32_t key)
{
    uint32_t filter_b = shape_part_filter(compound_va, key);
    uint32_t filter_a = enclosing_part_filter(input, a);
    if (filter_a == 0)
        filter_a = outermost_filter(a);
    if (filter_b == 0)
        filter_b = outermost_filter(b);
    *GUEST(uint8_t, out) = (uint8_t)filters_interact(filter_a, filter_b);
    return out;
}

/* thiscall (the interface, unused), (out, input, a, b, compound, key); ret 0x18; four saved
 * registers */
void small_glue_side_may_touch_part(void)
{
    const uint32_t entry = g_esp;
    const uint32_t out = guest_arg(0), input = guest_arg(1), a = guest_arg(2), b = guest_arg(3);
    const uint32_t compound = guest_arg(4), key = guest_arg(5);
    g_esp = entry - 0x10u;
    g_eax = side_may_touch_part(out, GUEST(const CollisionInput, input), GUEST(const CollisionSide, a),
                                GUEST(const CollisionSide, b), compound, key);
    g_esp = entry;
    guest_return(0x18);
}

/* 0x0009C120: remember the byte argument at +0x116. The group this one holds (+0x10), if
 * any, then gets the flag-0x20 call (0x00021E10) with 1 when both the argument and the
 * byte at +0x117 are nonzero, else 0; that value is also left in the argument's low byte.
 * Returns the group call's result, or this when there is no group. */
#define GROUP_FLAG_CALL_VA 0x00021E10u
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t group;              /* +0x10 */
    uint8_t  unknown_0x14[0x116 - 0x14];
    uint8_t  enabled;            /* +0x116 */
    uint8_t  armed;              /* +0x117 */
} Switchable;
_Static_assert(offsetof(Switchable, group) == 0x10, "Switchable layout");
_Static_assert(offsetof(Switchable, enabled) == 0x116, "Switchable layout");
_Static_assert(offsetof(Switchable, armed) == 0x117, "Switchable layout");
static uint32_t switchable_set_enabled(uint32_t self, Switchable *o, uint32_t *arg)
{
    o->enabled = (uint8_t)*arg;
    if (!o->group) return self;
    *arg = (*arg & ~0xFFu) | ((o->armed && (uint8_t)*arg) ? 1u : 0u);
    return guest_thiscall(GROUP_FLAG_CALL_VA, o->group, 1, arg);
}
void small_glue_switchable_set_enabled(void)
{
    uint32_t self = g_ecx;
    uint32_t arg = guest_arg(0);
    g_eax = switchable_set_enabled(self, GUEST(Switchable, self), &arg);
    GUEST_U32(g_esp + 4) = arg;
    guest_return(4);
}

/* What 0x00021E10 may write: the group's flags (+0x4C), its node's flags (+0x2C) and the
 * flags of each member node (walking the group's own member array, counted at +0x18). */
typedef struct {
    uint32_t node;               /* +0x00 */
    uint8_t  unknown_0x04[0x14];
    int32_t  member_count;       /* +0x18 */
    uint8_t  unknown_0x1C[0x04];
    uint32_t members;            /* +0x20  uint32_t[member_count] */
    uint8_t  unknown_0x24[0x28];
    uint32_t flags;              /* +0x4C */
} GroupWalk;
typedef struct { uint8_t unknown_0x00[0x2C]; uint32_t flags; } NodeFlags2C;
_Static_assert(offsetof(GroupWalk, member_count) == 0x18, "GroupWalk layout");
_Static_assert(offsetof(GroupWalk, members) == 0x20, "GroupWalk layout");
_Static_assert(offsetof(GroupWalk, flags) == 0x4C, "GroupWalk layout");
_Static_assert(offsetof(NodeFlags2C, flags) == 0x2C, "NodeFlags2C layout");
int small_writes_switchable_set_enabled(GuestRange *out, int max)
{
    const Switchable *o = GUEST(const Switchable, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(Switchable, enabled), 1);
    const GroupWalk *g;
    n = add_write_range(out, max, n, g_esp + 4, sizeof(uint32_t));
    if (!o->group) return n;
    g = GUEST(const GroupWalk, o->group);
    n = add_write_range(out, max, n, o->group + (uint32_t)offsetof(GroupWalk, flags), sizeof g->flags);
    n = add_write_range(out, max, n, g->node + (uint32_t)offsetof(NodeFlags2C, flags), sizeof(uint32_t));
    for (int32_t i = 0; i < g->member_count && n >= 0; i++)
        n = add_write_range(out, max, n, GUEST(const uint32_t, g->members)[i] + (uint32_t)offsetof(NodeFlags2C, flags),
                            sizeof(uint32_t));
    return n;
}

/* 0x000C3990: fold a four-int sample (the second argument; the first is unused) into a
 * running record: +0x08 becomes the largest of itself and the sample's first two ints
 * (signed), and the sample's second, third and fourth ints are added to +0x0C, +0x10 and
 * +0x18. Returns the new +0x18. */
typedef struct {
    uint8_t unknown_0x00[0x08];
    int32_t peak;                /* +0x08 */
    int32_t total_0x0C;          /* +0x0C */
    int32_t total_0x10;          /* +0x10 */
    uint8_t unknown_0x14[0x04];
    int32_t total_0x18;          /* +0x18 */
} SampleRecord;
typedef struct { int32_t first; int32_t second; int32_t third; int32_t fourth; } SampleInts;
_Static_assert(offsetof(SampleRecord, peak) == 0x08, "SampleRecord layout");
_Static_assert(offsetof(SampleRecord, total_0x10) == 0x10, "SampleRecord layout");
_Static_assert(offsetof(SampleRecord, total_0x18) == 0x18, "SampleRecord layout");
static int32_t sample_record_fold(SampleRecord *r, const SampleInts *s)
{
    int32_t peak = r->peak > s->first ? r->peak : s->first;
    r->peak = peak > s->second ? peak : s->second;
    r->total_0x0C += s->second;
    r->total_0x10 += s->third;
    r->total_0x18 += s->fourth;
    return r->total_0x18;
}
void small_glue_sample_record_fold(void)
{
    g_eax = (uint32_t)sample_record_fold(GUEST(SampleRecord, g_ecx), GUEST(const SampleInts, guest_arg(1)));
    guest_return(8);
}
int small_writes_sample_record_fold(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SampleRecord, peak),
                           (uint32_t)(offsetof(SampleRecord, total_0x18) + sizeof(int32_t) - offsetof(SampleRecord, peak)));
}

/* 0x000E4E50: set the vector at +0x28 to the third row of the 3x3 rotation part of the
 * matrix at +0x50 of the argument object (the transposed matrix applied to (0, 0, 1)),
 * then scale it by the float at +0x38 of that object. The matrix copy and the (0, 0, 1)
 * live in locals of the original; here they are `locals` (0x3C bytes of guest stack, the
 * matrix copy last: the result is its address, left by the transposed multiply). */
#define COPY_ROWS3X3_VA      0x000D7870u   /* ecx = destination, (source matrix) */
#define MAT3_TRANSPOSE_MUL_VA 0x000D7900u  /* ecx = out, edx = vector, (matrix) */
#define VEC3_SCALE_IN_PLACE_VA 0x000D4A90u /* ecx = vector, (float) */
typedef struct {
    uint8_t  unknown_0x00[0x38];
    uint32_t scale;              /* +0x38  float bits */
    uint8_t  unknown_0x3C[0x50 - 0x3C];
    uint8_t  matrix[0x30];       /* +0x50  3x4 floats, rows 16 bytes apart */
} ScaledAxisSource;
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t axis[3]; } ScaledAxisHolder;
typedef struct { uint32_t unit_z[3]; uint8_t matrix_copy[0x30]; } ScaledAxisLocals;
_Static_assert(offsetof(ScaledAxisSource, scale) == 0x38, "ScaledAxisSource layout");
_Static_assert(offsetof(ScaledAxisSource, matrix) == 0x50, "ScaledAxisSource layout");
_Static_assert(offsetof(ScaledAxisHolder, axis) == 0x28, "ScaledAxisHolder layout");
static uint32_t scaled_forward_axis(uint32_t self, uint32_t src_va, uint32_t locals_va, uint32_t edx)
{
    const ScaledAxisSource *src = GUEST(const ScaledAxisSource, src_va);
    ScaledAxisLocals *loc = GUEST(ScaledAxisLocals, locals_va);
    uint32_t matrix_copy_va = locals_va + (uint32_t)offsetof(ScaledAxisLocals, matrix_copy);
    uint32_t axis_va = self + (uint32_t)offsetof(ScaledAxisHolder, axis);
    uint32_t matrix_va = src_va + (uint32_t)offsetof(ScaledAxisSource, matrix);

    guest_call(COPY_ROWS3X3_VA, matrix_copy_va, edx, 1, &matrix_va);
    loc->unit_z[0] = 0;
    loc->unit_z[1] = 0;
    loc->unit_z[2] = GUEST_U32(GAME_FLOAT_1_VA);
    guest_call(MAT3_TRANSPOSE_MUL_VA, axis_va, locals_va + (uint32_t)offsetof(ScaledAxisLocals, unit_z), 1,
               &matrix_copy_va);
    return guest_thiscall(VEC3_SCALE_IN_PLACE_VA, axis_va, 1, &src->scale);
}
void small_glue_scaled_forward_axis(void)
{
    uint32_t entry = g_esp, self = g_ecx, edx = g_edx, src = guest_arg(0);
    g_esp = entry - sizeof(ScaledAxisLocals);     /* the original's locals sit below its pushes */
    g_eax = scaled_forward_axis(self, src, g_esp, edx);
    g_esp = entry;
    guest_return(4);
}
int small_writes_scaled_forward_axis(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ScaledAxisHolder, axis), sizeof(uint32_t[3]));
}

/* An object that follows a target (+0x80) and caches the target's anchor point (three
 * floats, handled as bits) at +0x84. */
typedef struct { uint32_t x, y, z; } PointBits3;
typedef struct {
    uint8_t    unknown_0x00[0x80];
    uint32_t   target;           /* +0x80  0 when there is none */
    PointBits3 anchor;           /* +0x84 */
} AnchorCache;
_Static_assert(offsetof(AnchorCache, target) == 0x80, "AnchorCache layout");
_Static_assert(offsetof(AnchorCache, anchor) == 0x84, "AnchorCache layout");

/* 0x0012B470: the cached anchor, refreshed first from the target's point (the address
 * the getter 0x000A9DE0 gives) when there is a target. Copies it to the output vector
 * (the argument) and returns that. */
#define TARGET_POINT_GETTER_VA 0x000A9DE0u
static uint32_t anchor_cache_get(AnchorCache *c, uint32_t out)
{
    if (c->target) {
        uint32_t point = guest_thiscall(TARGET_POINT_GETTER_VA, c->target, 0, NULL);
        c->anchor = *GUEST(const PointBits3, point);
    }
    *GUEST(PointBits3, out) = c->anchor;
    return out;
}
void small_glue_anchor_cache_get(void)
{
    uint32_t self = g_ecx, out = guest_arg(0);
    g_eax = anchor_cache_get(GUEST(AnchorCache, self), out);
    guest_return(4);
}
int small_writes_anchor_cache_get(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(AnchorCache, anchor), sizeof(PointBits3));
    return add_write_range(out, max, n, guest_arg(0), sizeof(PointBits3));
}

/* 0x0012BB30: set the cached anchor to the point (the argument); with a target, hand it
 * the point too, as a four-lane vector with 0 in the last lane, in the target's +0x10
 * (0x0018A4E0). Returns this when there is no target, else what that call leaves. */
#define VEC4_SET_AT_10_VA 0x0018A4E0u
static void anchor_cache_set(AnchorCache *c, const PointBits3 *p, uint32_t local_va)
{
    uint32_t vec_va = local_va;
    uint32_t *vec = GUEST(uint32_t, local_va);
    c->anchor = *p;
    if (!c->target) return;
    vec[0] = c->anchor.x;
    vec[1] = c->anchor.y;
    vec[2] = c->anchor.z;
    vec[3] = 0;
    guest_thiscall(VEC4_SET_AT_10_VA, c->target, 1, &vec_va);
}
void small_glue_anchor_cache_set(void)
{
    uint32_t entry = g_esp, self = g_ecx, point = guest_arg(0);
    g_eax = self;
    g_esp = ((entry - sizeof(uint32_t)) & ~0xFu) - sizeof(uint32_t[4]);   /* the original's 16-aligned local */
    anchor_cache_set(GUEST(AnchorCache, self), GUEST(const PointBits3, point), g_esp);
    g_esp = entry;
    guest_return(4);
}
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t vector[4]; } VectorHolder10;
_Static_assert(offsetof(VectorHolder10, vector) == 0x10, "VectorHolder10 layout");
int small_writes_anchor_cache_set(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(AnchorCache, anchor), sizeof(PointBits3));
    uint32_t target = GUEST(const AnchorCache, g_ecx)->target;
    if (target) n = add_write_range(out, max, n, target + (uint32_t)offsetof(VectorHolder10, vector), sizeof(uint32_t[4]));
    return n;
}

/* 0x00123B90: set the base point (+0x40, four lanes) from the argument's point (0x0009D490),
 * then the placed point (+0x50) = (the offset at +0xB0..+0xB8, 0) * the scale at +0xBC + the
 * base point, lane by lane (SSE single). Returns what the base-point call leaves. */
#define SET_BASE_POINT_VA 0x0009D490u
typedef struct {
    uint8_t unknown_0x00[0x40];
    float   base[4];             /* +0x40 */
    float   placed[4];           /* +0x50 */
    uint8_t unknown_0x60[0xB0 - 0x60];
    float   offset[3];           /* +0xB0 */
    float   scale;               /* +0xBC */
} OffsetPlacer;
_Static_assert(offsetof(OffsetPlacer, base) == 0x40, "OffsetPlacer layout");
_Static_assert(offsetof(OffsetPlacer, placed) == 0x50, "OffsetPlacer layout");
_Static_assert(offsetof(OffsetPlacer, offset) == 0xB0, "OffsetPlacer layout");
_Static_assert(offsetof(OffsetPlacer, scale) == 0xBC, "OffsetPlacer layout");
static uint32_t offset_placer_update(uint32_t self, OffsetPlacer *o, uint32_t point_va)
{
    uint32_t result = guest_thiscall(SET_BASE_POINT_VA, self, 1, &point_va);
    float scale = o->scale;
    for (int lane = 0; lane < 3; lane++)
        o->placed[lane] = o->offset[lane] * scale + o->base[lane];
    o->placed[3] = 0.0f * scale + o->base[3];     /* the fourth lane of the offset is 0 */
    return result;
}
void small_glue_offset_placer_update(void)
{
    uint32_t self = g_ecx, point = guest_arg(0);
    g_eax = point;                       /* the original loads it before the call */
    g_eax = offset_placer_update(self, GUEST(OffsetPlacer, self), point);
    guest_return(4);
}
int small_writes_offset_placer_update(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(OffsetPlacer, base),
                           (uint32_t)(offsetof(OffsetPlacer, placed) + sizeof(float[4]) - offsetof(OffsetPlacer, base)));
}

/* 0x0012FEC0: is any of the objects in the list (pointer array at +0x18, count at +0x1C)
 * flagged? Each is asked for its attached byte (0x000BAF50, into a local byte); the first
 * nonzero one answers yes. The count and the end are read again after each object.
 * Returns the answer in al; the upper bits of the result register are what the original
 * leaves (`residue`): the count when the list is empty, the address of the local byte when
 * one answered, else the end of the list. */
#define ATTACHED_BYTE_VA 0x000BAF50u
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t items;              /* +0x18  uint32_t[count], each an object */
    uint32_t count;              /* +0x1C */
} ObjectList18;
_Static_assert(offsetof(ObjectList18, items) == 0x18, "ObjectList18 layout");
_Static_assert(offsetof(ObjectList18, count) == 0x1C, "ObjectList18 layout");
static bool any_object_flagged(const ObjectList18 *l, uint32_t local_byte_va, uint32_t *residue)
{
    const uint32_t *item = GUEST(const uint32_t, l->items);
    *residue = l->count;
    while (item != GUEST(const uint32_t, l->items) + l->count) {
        uint32_t byte_va = guest_thiscall(ATTACHED_BYTE_VA, *item, 1, &local_byte_va);
        *residue = byte_va;
        if (*GUEST(const uint8_t, byte_va)) return true;
        item++;
        *residue = (uint32_t)(l->items + l->count * (uint32_t)sizeof(uint32_t));
    }
    return false;
}
void small_glue_any_object_flagged(void)
{
    uint32_t entry = g_esp, self = g_ecx, residue;
    bool found;
    g_esp = entry - 12u;     /* the original's saved registers, the local byte in the top of its first */
    found = any_object_flagged(GUEST(const ObjectList18, self), entry - 1u, &residue);
    g_esp = entry;
    g_eax = (residue & ~0xFFu) | (found ? 1u : 0u);
    guest_return(0);
}

/* 0x00124FA0: the point of the source that this one tracks, copied to the output (the
 * argument): the source (+0x20 of the tracker state at +0x18) is asked for its attached
 * byte (0x000BAF50); when set, its holder's point (holder +0x3C, point at +0x40), else the
 * default point at 0x00278BEC. A state whose +0x04 is 0 does nothing (returns 0). Returns
 * the output otherwise. */
#define DEFAULT_POINT_VA 0x00278BECu
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t state; } PointTracker;
typedef struct {
    uint8_t  unknown_0x00[4];
    uint32_t active;             /* +0x04 */
    uint8_t  unknown_0x08[0x18];
    uint32_t source;             /* +0x20 */
} TrackerState;
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t holder; } TrackedSource;
typedef struct { uint8_t unknown_0x00[0x40]; PointBits3 point; } TrackedHolder;
_Static_assert(offsetof(PointTracker, state) == 0x18, "PointTracker layout");
_Static_assert(offsetof(TrackerState, active) == 0x04, "TrackerState layout");
_Static_assert(offsetof(TrackerState, source) == 0x20, "TrackerState layout");
_Static_assert(offsetof(TrackedSource, holder) == 0x3C, "TrackedSource layout");
_Static_assert(offsetof(TrackedHolder, point) == 0x40, "TrackedHolder layout");
static uint32_t tracked_point(const PointTracker *t, uint32_t out, uint32_t local_byte_va)
{
    const TrackerState *s = GUEST(const TrackerState, t->state);
    uint32_t byte_va;
    if (!s->active) return 0;
    byte_va = guest_thiscall(ATTACHED_BYTE_VA, s->source, 1, &local_byte_va);
    if (*GUEST(const uint8_t, byte_va))
        *GUEST(PointBits3, out) = GUEST(const TrackedHolder, GUEST(const TrackedSource, s->source)->holder)->point;
    else
        *GUEST(PointBits3, out) = *GUEST(const PointBits3, DEFAULT_POINT_VA);
    return out;
}
void small_glue_tracked_point(void)
{
    uint32_t entry = g_esp, self = g_ecx, out = guest_arg(0);
    g_esp = entry - 8u;      /* the original's two saved registers */
    g_eax = tracked_point(GUEST(const PointTracker, self), out, entry - 1u);
    g_esp = entry;
    guest_return(4);
}
int small_writes_tracked_point(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), sizeof(PointBits3));
}

/* ---------------------------------------------------------------- slotted actor records
 * An actor has an owner object (+0x4A28, or the one embedded at +0x261C for three message
 * ids when its flag 0x20, at +0x4A30, is set). The owner's current entry (a pointer chosen
 * by the index at +0xBA4 from the two at +0xB9C) holds a lookup object (+0x240) with a
 * probe table of key -> record index (+0x18), the records (+0x0C, 24 bytes each after a
 * header dword) and the extras (+0x08, 40 bytes each after a header dword). The key is
 * the message id xor a salt. */
#define SLOT_MESSAGE_A 0xDCC321D2u
#define SLOT_MESSAGE_B 0x270248B1u
#define SLOT_MESSAGE_C 0x1520E7AFu
#define SLOT_ACTOR_FLAG_EMBEDDED 0x20u
typedef struct {
    uint8_t  unknown_0x00[0x261C];
    uint8_t  embedded_owner[0x4A28 - 0x261C];   /* +0x261C */
    uint32_t owner;              /* +0x4A28 */
    uint8_t  unknown_0x4A2C[4];
    uint8_t  flags;              /* +0x4A30 */
} SlottedActor;
typedef struct {
    uint8_t  unknown_0x00[0xB9C];
    uint32_t entries[2];         /* +0xB9C  (indexed by `current`, kept unchecked) */
    uint32_t current;            /* +0xBA4 */
    uint32_t kinds[8];           /* +0xBA8 */
} SlotOwner;
typedef struct { uint8_t unknown_0x00[0x240]; uint32_t lookup; } SlotEntry;
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t extras;             /* +0x08 */
    uint32_t records;            /* +0x0C */
    uint8_t  unknown_0x10[8];
    uint32_t table;              /* +0x18 */
} SlotLookup;
typedef struct { uint32_t unknown_0x00[2]; uint32_t extra_index; uint32_t add; uint32_t third; uint32_t unknown_0x14; } SlotRecord;
typedef struct { uint32_t kind; uint32_t base; uint32_t unknown_0x08[8]; } SlotExtra;
typedef struct { uint32_t header; SlotRecord items[]; } SlotRecords;
typedef struct { uint32_t header; SlotExtra items[]; } SlotExtras;
_Static_assert(offsetof(SlottedActor, embedded_owner) == 0x261C, "SlottedActor layout");
_Static_assert(offsetof(SlottedActor, owner) == 0x4A28, "SlottedActor layout");
_Static_assert(offsetof(SlottedActor, flags) == 0x4A30, "SlottedActor layout");
_Static_assert(offsetof(SlotOwner, entries) == 0xB9C, "SlotOwner layout");
_Static_assert(offsetof(SlotOwner, current) == 0xBA4, "SlotOwner layout");
_Static_assert(offsetof(SlotOwner, kinds) == 0xBA8, "SlotOwner layout");
_Static_assert(offsetof(SlotEntry, lookup) == 0x240, "SlotEntry layout");
_Static_assert(offsetof(SlotLookup, extras) == 0x08, "SlotLookup layout");
_Static_assert(offsetof(SlotLookup, records) == 0x0C, "SlotLookup layout");
_Static_assert(offsetof(SlotLookup, table) == 0x18, "SlotLookup layout");
_Static_assert(sizeof(SlotRecord) == 24 && offsetof(SlotRecord, third) == 0x10, "SlotRecord layout");
_Static_assert(sizeof(SlotExtra) == 40, "SlotExtra layout");

/* The owner object the message id selects, or 0. */
static uint32_t slot_owner_for(uint32_t self, const SlottedActor *a, uint32_t id)
{
    if ((a->flags & SLOT_ACTOR_FLAG_EMBEDDED) &&
        (id == SLOT_MESSAGE_A || id == SLOT_MESSAGE_B || id == SLOT_MESSAGE_C))
        return self + (uint32_t)offsetof(SlottedActor, embedded_owner);
    return a->owner;
}

/* Look up the record for (id ^ salt) in the owner's current entry. The key and the answer
 * (the table entry, or the not-found marker) are left in the caller's two argument slots,
 * as the original does. Returns the table entry's record, or 0 when there is no owner or
 * no entry; `owner_va` and `lookup_va` are set when the owner exists. */
typedef struct { uint32_t owner_va; uint32_t lookup_va; uint32_t record_index; uint32_t answer; } SlotFound;
static bool slot_record_find(uint32_t self, uint32_t id, uint32_t salt, uint32_t key_slot_va,
                             uint32_t answer_slot_va, SlotFound *f)
{
    const SlotOwner *owner;
    uint32_t entry_va;
    f->owner_va = slot_owner_for(self, GUEST(const SlottedActor, self), id);
    if (!f->owner_va) return false;
    owner = GUEST(const SlotOwner, f->owner_va);
    entry_va = GUEST(const uint32_t, f->owner_va + (uint32_t)offsetof(SlotOwner, entries))[owner->current];
    f->lookup_va = GUEST(const SlotEntry, entry_va)->lookup;
    GUEST_U32(key_slot_va) = id ^ salt;
    f->answer = probe_table_find(GUEST(const SlotLookup, f->lookup_va)->table, GUEST_U32(key_slot_va));
    GUEST_U32(answer_slot_va) = f->answer;
    if (f->answer == PROBE_NOT_FOUND) return false;
    f->record_index = GUEST(const KeyValuePair, f->answer)->value;
    return true;
}

/* 0x000DB750: the record of the actor for a message id and salt (above), or 0. */
static uint32_t slot_record_address(uint32_t self, uint32_t id, uint32_t salt, uint32_t key_slot_va,
                                    uint32_t answer_slot_va)
{
    SlotFound f;
    if (!slot_record_find(self, id, salt, key_slot_va, answer_slot_va, &f)) return 0;
    return GUEST(const SlotLookup, f.lookup_va)->records + (uint32_t)offsetof(SlotRecords, items)
           + f.record_index * (uint32_t)sizeof(SlotRecord);
}
void small_glue_slot_record_address(void)
{
    g_eax = slot_record_address(g_ecx, guest_arg(0), guest_arg(1), g_esp + 4u, g_esp + 8u);
    guest_return(8);
}
/* both argument slots are used as scratch (the key, then the answer) */
int small_writes_slot_record(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, 2 * sizeof(uint32_t));
}

/* 0x000DB7F0: the same lookup, then fill the output (third argument): the owner's kind
 * for the record's extra (kind & 7), the extra's base plus the record's add, and the
 * record's third value. Returns true in al when found. The upper bits of the result
 * register are what the original has left: the id when there is no owner, the marker
 * when nothing was found, else the record's third value. */
typedef struct { uint32_t kind; uint32_t value; uint32_t third; } SlotOutput;
static bool slot_record_fill(uint32_t self, uint32_t id, uint32_t salt, uint32_t key_slot_va,
                             uint32_t answer_slot_va, SlotOutput *out, uint32_t *residue)
{
    SlotFound f;
    const SlotLookup *lookup;
    const SlotRecord *r;
    const SlotExtra *x;
    *residue = id;
    if (!slot_record_find(self, id, salt, key_slot_va, answer_slot_va, &f)) {
        if (f.owner_va) *residue = f.answer;
        return false;
    }
    lookup = GUEST(const SlotLookup, f.lookup_va);
    r = &GUEST(const SlotRecords, lookup->records)->items[f.record_index];
    x = &GUEST(const SlotExtras, lookup->extras)->items[r->extra_index];
    out->kind = GUEST(const SlotOwner, f.owner_va)->kinds[x->kind & 7u];
    out->value = x->base + r->add;
    out->third = r->third;
    *residue = r->third;
    return true;
}
void small_glue_slot_record_fill(void)
{
    uint32_t residue, out = guest_arg(2);
    bool found = slot_record_fill(g_ecx, guest_arg(0), guest_arg(1), g_esp + 4u, g_esp + 8u,
                                  GUEST(SlotOutput, out), &residue);
    g_eax = (residue & ~0xFFu) | (found ? 1u : 0u);
    guest_return(12);
}
int small_writes_slot_record_fill(GuestRange *out, int max)
{
    int n = small_writes_slot_record(out, max);
    return add_write_range(out, max, n, guest_arg(2), sizeof(SlotOutput));
}

/* ---------------------------------------------------------------- stepped meter
 * 0x000D2DB0: advance a meter by an amount (the third argument; the others are unused). A
 * negative amount advances by the current step (+0x30); otherwise the amount is noted in
 * the sample ring (three pairs from +0x14, written at the cursor +0x0C, which then moves
 * on, wrapping at 3). The position (+0x28) goes up by the amount and what remains (+0x2C)
 * down by it. A meter with the loop flag (bit 0 of +0x40) that has run out reloads the
 * remaining, position and step from +0x4C, +0x48, +0x34. When less remains than a full
 * step (+0x34), the step shrinks to what remains. The flag 2 is cleared. Returns what the
 * result register holds apart from its low byte: the remaining after a negative amount,
 * the new cursor otherwise (before it wraps); the glue puts the flags in al. */
#define METER_FLAG_LOOP    0x01u
#define METER_FLAG_PENDING 0x02u
#define METER_RING_SIZE    3
typedef struct { int32_t amount; int32_t unknown_0x04; } MeterSample;
typedef struct {
    uint8_t     unknown_0x00[0x0C];
    int32_t     cursor;          /* +0x0C */
    uint8_t     unknown_0x10[4];
    MeterSample ring_head[2];    /* +0x14 (the ring goes on at the same stride, past this) */
    uint8_t     unknown_0x24[4];
    int32_t     position;        /* +0x28 */
    int32_t     remaining;       /* +0x2C */
    int32_t     step;            /* +0x30 */
    int32_t     full_step;       /* +0x34 */
    uint8_t     unknown_0x38[8];
    uint8_t     flags;           /* +0x40 */
    uint8_t     unknown_0x41[7];
    int32_t     reload_position; /* +0x48 */
    int32_t     reload_remaining;/* +0x4C */
} SteppedMeter;
_Static_assert(offsetof(SteppedMeter, cursor) == 0x0C, "SteppedMeter layout");
_Static_assert(offsetof(SteppedMeter, ring_head) == 0x14, "SteppedMeter layout");
_Static_assert(offsetof(SteppedMeter, position) == 0x28, "SteppedMeter layout");
_Static_assert(offsetof(SteppedMeter, full_step) == 0x34, "SteppedMeter layout");
_Static_assert(offsetof(SteppedMeter, flags) == 0x40, "SteppedMeter layout");
_Static_assert(offsetof(SteppedMeter, reload_remaining) == 0x4C, "SteppedMeter layout");

static uint32_t stepped_meter_advance(uint32_t self, int32_t amount)
{
    SteppedMeter *m = GUEST(SteppedMeter, self);
    int32_t cursor = m->cursor;
    uint32_t residue;
    int32_t used = amount;
    if (amount < 0) {
        used = m->step;
    } else {
        GUEST(MeterSample, self + (uint32_t)offsetof(SteppedMeter, ring_head))[cursor].amount = amount;
    }
    m->position += used;
    m->remaining -= used;
    if (m->remaining == 0 && (m->flags & METER_FLAG_LOOP)) {
        m->remaining = m->reload_remaining;
        m->position = m->reload_position;
        m->step = m->full_step;
    }
    if (m->remaining < m->full_step) m->step = m->remaining;
    if (amount < 0) {
        residue = (uint32_t)m->remaining;
    } else {
        residue = (uint32_t)(cursor + 1);
        m->cursor = (cursor + 1 == METER_RING_SIZE) ? 0 : cursor + 1;
    }
    m->flags &= (uint8_t)~METER_FLAG_PENDING;
    return residue;
}
void small_glue_stepped_meter_advance(void)
{
    uint32_t self = g_ecx;
    uint32_t residue = stepped_meter_advance(self, (int32_t)guest_arg(2));
    g_eax = (residue & ~0xFFu) | GUEST(const SteppedMeter, self)->flags;
    guest_return(16);
}
int small_writes_stepped_meter_advance(GuestRange *out, int max)
{
    const SteppedMeter *m = GUEST(const SteppedMeter, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(SteppedMeter, cursor), sizeof m->cursor);
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SteppedMeter, ring_head)
                        + (uint32_t)m->cursor * (uint32_t)sizeof(MeterSample), sizeof(int32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SteppedMeter, position),
                        3 * sizeof(int32_t));
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(SteppedMeter, flags), sizeof m->flags);
}

/* ---------------------------------------------------------------- sphere set bounds */

/* 0x00163A20: the box that holds a set of spheres after a transform. The set (count at +0x0C,
 * then four-lane points at +0x10: centre xyz, radius in w) has each centre carried through
 * the matrix (first argument, four rows of four floats):
 *     p = (row0 x + row1 y) + (row2 z + row3)     per lane, SSE single
 * and the box is the lane-wise min of (p - radius) and max of (p + radius) over the set
 * (a minimum over nothing is +FLT_MAX, a maximum -FLT_MAX), widened by the second argument
 * (a float) each way. The two four-lane corners (low, then high) go to the third argument,
 * which is returned. The original keeps the carried points in a stack array; here each
 * is used as it is made. */
#define SPHERE_SET_FLT_MAX_BITS 0x7F7FFFFFu
typedef struct { float lane[4]; } SphereLanes;
typedef struct { SphereLanes row[4]; } SphereMatrix;
typedef struct { uint8_t unknown_0x00[0x0C]; int32_t count; SphereLanes points[]; } SphereSet;
typedef struct { SphereLanes low; SphereLanes high; } SphereBox;
_Static_assert(offsetof(SphereSet, count) == 0x0C, "SphereSet layout");
_Static_assert(offsetof(SphereSet, points) == 0x10, "SphereSet layout");
_Static_assert(sizeof(SphereBox) == 32, "SphereBox layout");

static uint32_t sphere_set_bounds(const SphereSet *set, const SphereMatrix *m, float margin, SphereBox *box,
                                  uint32_t box_va)
{
    uint32_t big_bits = SPHERE_SET_FLT_MAX_BITS, neg_big_bits = SPHERE_SET_FLT_MAX_BITS | 0x80000000u;
    float big, neg_big;
    memcpy(&big, &big_bits, sizeof big);
    memcpy(&neg_big, &neg_big_bits, sizeof neg_big);
    for (int l = 0; l < 4; l++) {
        box->low.lane[l] = big;
        box->high.lane[l] = neg_big;
    }
    for (int32_t i = 0; i < set->count; i++) {
        const SphereLanes *s = &set->points[i];
        float radius = s->lane[3];
        for (int l = 0; l < 4; l++) {
            float p = ((m->row[0].lane[l] * s->lane[0]) + (m->row[1].lane[l] * s->lane[1]))
                    + ((m->row[2].lane[l] * s->lane[2]) + m->row[3].lane[l]);
            float below = p - radius, above = p + radius;
            box->low.lane[l] = (box->low.lane[l] < below) ? box->low.lane[l] : below;     /* minps */
            box->high.lane[l] = (box->high.lane[l] > above) ? box->high.lane[l] : above;  /* maxps */
        }
    }
    for (int l = 0; l < 4; l++) {
        box->low.lane[l] = box->low.lane[l] - margin;
        box->high.lane[l] = box->high.lane[l] + margin;
    }
    return box_va;
}
void small_glue_sphere_set_bounds(void)
{
    uint32_t box = guest_arg(2);
    float margin;
    uint32_t margin_bits = guest_arg(1);
    memcpy(&margin, &margin_bits, sizeof margin);
    g_eax = sphere_set_bounds(GUEST(const SphereSet, g_ecx), GUEST(const SphereMatrix, guest_arg(0)), margin,
                              GUEST(SphereBox, box), box);
    guest_return(12);
}
int small_writes_sphere_set_bounds(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(2), sizeof(SphereBox));
}

/* ------------------------------------------------- easy batch (issue: easy 13) */

/* 0x000C7330, 0x000C6EA0, 0x000B8410: return the address of a fixed global
 * object (a shared descriptor or singleton). What each object is: not known
 * yet, so the address names it. */
void small_glue_addr_270cd4(void) { g_eax = 0x00270CD4u; guest_return(0); }   /* 0x000C7330 */
void small_glue_addr_270be4(void) { g_eax = 0x00270BE4u; guest_return(0); }   /* 0x000C6EA0 */
void small_glue_addr_2709ec(void) { g_eax = 0x002709ECu; guest_return(0); }   /* 0x000B8410 */

/* 0x000AE9B0: mark an object ready and reset its scale to 1.0: the byte at
 * +0x2C to 1 and the float at +0x28 to 1.0. */
typedef struct {
    uint8_t unknown_0x00[0x28];
    float   scale;               /* +0x28 := 1.0f */
    uint8_t ready;               /* +0x2C := 1 */
} ReadyScale28;
_Static_assert(offsetof(ReadyScale28, scale) == 0x28, "ReadyScale28 layout");
_Static_assert(offsetof(ReadyScale28, ready) == 0x2C, "ReadyScale28 layout");

static void ready_scale_reset(ReadyScale28 *o)
{
    o->ready = 1;
    o->scale = 1.0f;
}

/* More of the same, all reached through vtables only: 0x000B8500, 0x000B85E0 (the runtime class records of the
 * two shapes built at 0x000B8000 and 0x000B8380), and a class' type number, 0x000C7820. */
void small_glue_addr_270a14(void) { g_eax = 0x00270A14u; guest_return(0); }   /* 0x000B8500 */
void small_glue_addr_270a3c(void) { g_eax = 0x00270A3Cu; guest_return(0); }   /* 0x000B85E0 */
void small_glue_const_11(void)    { g_eax = 0x0B; guest_return(0); }          /* 0x000C7820 */

/* 0x000C72E0: a constructor with nothing of its own: the base's (0x0004F510, which does nothing). */
#define EMPTY_BASE_CONSTRUCT_VA 0x0004F510u
static uint32_t empty_class_construct(uint32_t self)
{
    guest_thiscall(EMPTY_BASE_CONSTRUCT_VA, self, 0, NULL);
    return self;
}

/* thiscall; plain ret; one saved register; the object */
void small_glue_empty_class_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = empty_class_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void small_glue_ready_scale_reset(void) { ready_scale_reset(GUEST(ReadyScale28, g_ecx)); guest_return(0); }

int small_writes_ready_scale(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x28, 5);
}

/* 0x000DA390, 0x000DA180: point an object at vtable 0x23399C (a constructor
 * step). 0x000DA180 also returns the object. */
#define VTABLE_23399C 0x0023399Cu

typedef struct { uint32_t vtable; } VtableHead;

static void vtable_23399c_set(VtableHead *o) { o->vtable = VTABLE_23399C; }

void small_glue_vtable_23399c_set(void) { vtable_23399c_set(GUEST(VtableHead, g_ecx)); guest_return(0); }   /* 0x000DA390 */

void small_glue_vtable_23399c_set_self(void)
{
    uint32_t self = g_ecx;
    vtable_23399c_set(GUEST(VtableHead, self));
    g_eax = self;
    guest_return(4);
}

/* 0x0006DC70: point an object at vtable 0x22B894 (a constructor step). */
#define VTABLE_22B894 0x0022B894u

static void vtable_22b894_set(VtableHead *o) { o->vtable = VTABLE_22B894; }

void small_glue_vtable_22b894_set(void)
{
    vtable_22b894_set(GUEST(VtableHead, g_ecx));
    guest_return(0);
}

/* 0x0003A3F0: clear an object's vtable pointer and return the object. */
static void vtable_clear(VtableHead *o) { o->vtable = 0; }

void small_glue_vtable_clear(void)
{
    const uint32_t self = g_ecx;
    vtable_clear(GUEST(VtableHead, self));
    g_eax = self;
    guest_return(0);
}

/* 0x000D9BE0: the global at 0x250B0C. */
#define GLOBAL_250B0C_VA 0x00250B0Cu

static uint32_t global_250b0c_get(void) { return GUEST_U32(GLOBAL_250B0C_VA); }

void small_glue_global_250b0c_get(void)
{
    g_eax = global_250b0c_get();
    guest_return(0);
}

/* 0x00132030: the dword at +8 of the object the global at 0x286884 points at. */
#define GLOBAL_286884_VA 0x00286884u

typedef struct { uint8_t unknown_0x00[8]; uint32_t child; } Global286884Object;
_Static_assert(offsetof(Global286884Object, child) == 8, "Global286884Object layout");

static uint32_t global_286884_child(void)
{
    return GUEST(const Global286884Object, GUEST_U32(GLOBAL_286884_VA))->child;
}

void small_glue_global_286884_child(void)
{
    g_eax = global_286884_child();
    guest_return(0);
}

/* 0x00037230: zero the dword ecx points at. */
static void dword_clear_indirect(uint32_t target_va) { *GUEST(uint32_t, target_va) = 0; }

void small_glue_dword_clear_indirect(void)
{
    dword_clear_indirect(g_ecx);
    guest_return(0);
}

/* 0x0006ACF0 / 0x0006AD00: set and clear the byte flag at +0x40 of the object
 * the global at 0x2487A8 points at. */
#define GLOBAL_2487A8_VA 0x002487A8u

typedef struct { uint8_t unknown_0x00[0x40]; uint8_t flag_0x40; } Global2487A8;
_Static_assert(offsetof(Global2487A8, flag_0x40) == 0x40, "Global2487A8 layout");

static void global_2487a8_flag_set(void)   { GUEST(Global2487A8, GUEST_U32(GLOBAL_2487A8_VA))->flag_0x40 = 1; }
static void global_2487a8_flag_clear(void) { GUEST(Global2487A8, GUEST_U32(GLOBAL_2487A8_VA))->flag_0x40 = 0; }

void small_glue_global_2487a8_flag_set(void)   { global_2487a8_flag_set(); guest_return(0); }
void small_glue_global_2487a8_flag_clear(void) { global_2487a8_flag_clear(); guest_return(0); }

int small_writes_global_2487a8_flag(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(GLOBAL_2487A8_VA) + 0x40u, 1);
}

/* 0x001226E0 / 0x001226F0: set and clear bit 1 of the global byte at 0x2867F4. */
#define GLOBAL_2867F4_VA 0x002867F4u

static void global_2867f4_bit1_set(void)   { *GUEST(uint8_t, GLOBAL_2867F4_VA) |= 2u; }
static void global_2867f4_bit1_clear(void) { *GUEST(uint8_t, GLOBAL_2867F4_VA) &= 0xFDu; }

void small_glue_global_2867f4_bit1_set(void)   { global_2867f4_bit1_set(); guest_return(0); }
void small_glue_global_2867f4_bit1_clear(void) { global_2867f4_bit1_clear(); guest_return(0); }

int small_writes_global_2867f4(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GLOBAL_2867F4_VA, 1);
}

/* 0x001AA1C0: copy the dword the argument points at into the object's dword at +0x14. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t at_0x14; } DwordHolder14;
_Static_assert(offsetof(DwordHolder14, at_0x14) == 0x14, "DwordHolder14 layout");

static void dword_copy_to_14(uint32_t self_va, uint32_t src_va)
{
    GUEST(DwordHolder14, self_va)->at_0x14 = *GUEST(const uint32_t, src_va);
}

void small_glue_dword_copy_to_14(void)
{
    dword_copy_to_14(g_ecx, guest_arg(0));
    g_eax = guest_arg(0);
    guest_return(4);
}

/* 0x001A9880: how many entries at the front of the array in [self] are the
 * 0xFFFFFFFF sentinel, counting at most [self+8] + 1 of them; a negative
 * limit counts none. */
typedef struct { uint32_t array; uint8_t unknown_0x04[4]; int32_t limit; } SentinelArray;
_Static_assert(offsetof(SentinelArray, limit) == 8, "SentinelArray layout");

static uint32_t count_leading_sentinels(uint32_t self_va)
{
    const SentinelArray *a = GUEST(const SentinelArray, self_va);
    if (a->limit < 0)
        return 0;
    const uint32_t *p = GUEST(const uint32_t, a->array);
    uint32_t n = 0;
    while (n <= (uint32_t)a->limit && p[n] == 0xFFFFFFFFu)
        n++;
    return n;
}

void small_glue_count_leading_sentinels(void)
{
    g_eax = count_leading_sentinels(g_ecx);
    guest_return(0);
}

/* 0x00082330 / 0x00051000: push onto the FPU stack the float at +0x14 of the
 * object held in the field at +0x0C / +0x70. */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t ptr_0x0C; } Holder0C;
typedef struct { uint8_t unknown_0x00[0x70]; uint32_t ptr_0x70; } Holder70;
typedef struct { uint8_t unknown_0x00[0x14]; float value_0x14; } FloatHolder14;
_Static_assert(offsetof(Holder0C, ptr_0x0C) == 0x0C, "Holder0C layout");
_Static_assert(offsetof(Holder70, ptr_0x70) == 0x70, "Holder70 layout");
_Static_assert(offsetof(FloatHolder14, value_0x14) == 0x14, "FloatHolder14 layout");

static double float_14_via_0c(uint32_t self_va)
{
    const uint32_t p = GUEST(const Holder0C, self_va)->ptr_0x0C;
    return *GUEST(const float, p + (uint32_t)offsetof(FloatHolder14, value_0x14));
}

static double float_14_via_70(uint32_t self_va)
{
    const uint32_t p = GUEST(const Holder70, self_va)->ptr_0x70;
    return *GUEST(const float, p + (uint32_t)offsetof(FloatHolder14, value_0x14));
}

void small_glue_float_14_via_0c(void)
{
    const double r = float_14_via_0c(g_ecx);
    guest_return(0);
    guest_return_st0(r);
}

void small_glue_float_14_via_70(void)
{
    const double r = float_14_via_70(g_ecx);
    guest_return(0);
    guest_return_st0(r);
}

/* 0x000CE670: run the routine at 0x000CE570 on the global object at 0x270DB0
 * and keep its result at 0x2745B4. */
#define GLOBAL_270DB0_VA 0x00270DB0u
#define GLOBAL_2745B4_VA 0x002745B4u
#define REFRESH_CE570_VA 0x000CE570u

static uint32_t refresh_2745b4(void)
{
    const uint32_t v = guest_thiscall(REFRESH_CE570_VA, GLOBAL_270DB0_VA, 0, NULL);
    *GUEST(uint32_t, GLOBAL_2745B4_VA) = v;
    return v;
}

void small_glue_refresh_2745b4(void)
{
    g_eax = refresh_2745b4();
    guest_return(0);
}

int small_writes_2745b4(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, GLOBAL_270DB0_VA, 0x4000);   /* the callee's */
    return add_write_range(out, max, n, GLOBAL_2745B4_VA, 4);
}

/* 0x00089980: retire the current global block. Clear the 0x30-byte block at
 * [0x249AE0], notify the object at [0x249AE4] through 0x8B3A0 (its thiscall),
 * mark 0x2637C4 invalid, then tail-jump to 0x8A510 with whatever ecx the
 * notification left (0 when there was nothing to notify). */
#define GLOBAL_249AE0_VA 0x00249AE0u
#define GLOBAL_249AE4_VA 0x00249AE4u
#define GLOBAL_2637C4_VA 0x002637C4u
#define NOTIFY_8B3A0_VA  0x0008B3A0u
#define TAIL_8A510_VA    0x0008A510u

typedef struct { uint8_t unknown_0x00[0x30]; } Block30;   /* cleared wholesale */
_Static_assert(sizeof(Block30) == 0x30, "Block30 size");

static void block30_clear(uint32_t va)
{
    if (va)
        memset(GUEST(Block30, va), 0, sizeof(Block30));
}

void small_glue_retire_global_block(void)
{
    const uint32_t block = GUEST_U32(GLOBAL_249AE0_VA);
    const uint32_t notify = GUEST_U32(GLOBAL_249AE4_VA);
    block30_clear(block);
    g_ecx = notify;                       /* the lifted code loads ecx unconditionally */
    if (notify)
        guest_thiscall(NOTIFY_8B3A0_VA, notify, 0, NULL);
    GUEST_U32(GLOBAL_2637C4_VA) = 0xFFFFFFFFu;
    guest_tail_jump(TAIL_8A510_VA, g_ecx);
}

int small_writes_retire_global_block(GuestRange *out, int max)
{
    const uint32_t block = GUEST_U32(GLOBAL_249AE0_VA);
    int n = 0;
    if (block)
        n = add_write_range(out, max, n, block, sizeof(Block30));
    n = add_write_range(out, max, n, GLOBAL_2637C4_VA, 4u);
    n = add_write_range(out, max, n, GLOBAL_249AE4_VA, 4u);
    n = add_write_range(out, max, n, 0x00263700u, 0x100u);   /* callee block at 0x263784+ */
    n = add_write_range(out, max, n, 0x00265A00u, 0x100u);   /* callee block at 0x265A0C+ */
    n = add_write_range(out, max, n, 0x0020A000u, 0x1000u);   /* callee working page */
    return n;
}


/* 0x0011DFD0: zero the object body: mem_fill(self, 0, 0x30); eax = self. */
#define MEM_FILL_11DFD0_VA 0x000D51D0u

static uint32_t zero_fill_30(uint32_t self)
{
    const uint32_t size_args[1] = { 0x30u };
    return guest_call(MEM_FILL_11DFD0_VA, self, 0, 1, size_args);
}

void small_glue_zero_fill_30(void)
{
    g_eax = zero_fill_30(g_ecx);
    guest_return(0);
}

int small_writes_zero_fill_30(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x30u);
}

/* 0x000B83C0: clear self's vtable (vtable_clear) and return self in eax. */
#define VTABLE_CLEAR_B83C0_VA 0x0003A3F0u

static uint32_t clear_return_self(uint32_t self)
{
    guest_thiscall(VTABLE_CLEAR_B83C0_VA, self, 0, NULL);
    return self;
}

void small_glue_clear_return_self(void)
{
    g_eax = clear_return_self(g_ecx);
    guest_return(0);
}

int small_writes_clear_return_self(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 4u);
}

/* 0x00163C70: construct an object that is a cleared header word (clear_return_self) and
 * an empty growable array: no data, no elements, and a capacity of 0 with the top bit
 * set, which marks storage the array does not own. Returns the object. */
#define CLEAR_RETURN_SELF_VA 0x000B83C0u
#define ARRAY_NOT_OWNED 0x80000000u

typedef struct {
    uint32_t header;             /* +0x00 */
    uint32_t data;               /* +0x04 */
    uint32_t size;               /* +0x08 */
    uint32_t capacity;           /* +0x0C  and the not-owned bit */
} HeadedArray;
_Static_assert(sizeof(HeadedArray) == 0x10, "HeadedArray layout");

static uint32_t headed_array_construct(uint32_t self)
{
    HeadedArray *a = GUEST(HeadedArray, self);
    guest_thiscall(CLEAR_RETURN_SELF_VA, self, 0, NULL);
    a->data = 0;
    a->size = 0;
    a->capacity = ARRAY_NOT_OWNED;
    return self;
}

/* thiscall, no arguments; one saved register below the call; eax = the object */
void small_glue_headed_array_construct(void)
{
    uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = headed_array_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

int small_writes_headed_array_construct(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(HeadedArray));
}

/* 0x000CFCD0: hand self to its child object: mode_object_set([self+4], self,
 * not held); eax = self with the low byte set (the callee's value|held, then
 * the original's own SET_LO8); ret 8. */
#define MODE_OBJECT_SET_CFCD0_VA 0x000CFE50u

typedef struct { uint8_t unknown_0x00[4]; uint32_t child_0x04; } ObjectChild04;   /* +0x04 child object */
_Static_assert(offsetof(ObjectChild04, child_0x04) == 4, "ObjectChild04");

static uint32_t claim_object(uint32_t self)
{
    const uint32_t obj = GUEST(const ObjectChild04, self)->child_0x04;
    const uint32_t give[2] = { self, 0u };
    const uint32_t set = guest_thiscall(MODE_OBJECT_SET_CFCD0_VA, obj, 2, give);
    return (set & ~0xFFu) | 1u;
}

void small_glue_claim_object(void)
{
    g_eax = claim_object(g_ecx);
    guest_return(8);
}

int small_writes_claim_object(GuestRange *out, int max)
{
    const uint32_t obj = GUEST(const ObjectChild04, g_ecx)->child_0x04;
    int n = add_write_range(out, max, 0, obj + (uint32_t)offsetof(ModeObject, value), 4u);
    n = add_write_range(out, max, n, obj + (uint32_t)offsetof(ModeObject, flags), 2u);
    return add_write_range(out, max, n, obj + (uint32_t)offsetof(ModeObject, scale), 4u);
}

/* 0x0006F620: call the no-op (nothing_1arg) with the caller's first argument,
 * then, when the argument is the one id tested for, mark self's slot at +0x60 empty (-1).
 * thiscall, 1 stack arg; ret 4; eax passes through. */
#define NOTHING_1ARG_6F620_VA 0x000C7E80u
#define SLOT60_CLEAR_ID       0x84EBAEEDu

typedef struct { uint8_t unknown_0x00[0x60]; uint32_t slot_0x60; } Slot60Object;
_Static_assert(offsetof(Slot60Object, slot_0x60) == 0x60, "Slot60Object");

static uint32_t nothing_then_clear60(uint32_t self, uint32_t arg)
{
    const uint32_t args[1] = { arg };
    const uint32_t r = guest_call(NOTHING_1ARG_6F620_VA, self, 0, 1, args);
    if (arg == SLOT60_CLEAR_ID)
        GUEST(Slot60Object, self)->slot_0x60 = 0xFFFFFFFFu;
    return r;
}

void small_glue_noop_clear60(void)
{
    g_eax = nothing_then_clear60(g_ecx, guest_arg(0));
    guest_return(4);
}

int small_writes_noop_clear60(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x60u, 4u);
}

/* 0x00048F10: construct self: zero the 0x70 bytes at self + 0x10 (mem_fill),
 * then stamp a fixed block of tuning floats and counts through +0x7C.
 * thiscall; ret 0; eax = 2.0f bits (left in eax by the constant loads). */
#define MEM_FILL_48F10_VA 0x000D51D0u

typedef struct {
    uint8_t unknown_0x00[0x10];
    uint8_t zero_0x10;           /* +0x10: cleared again after the fill */
    uint8_t unknown_0x11[3];
    uint32_t count_0x14;         /* +0x14: 0x40 */
    uint32_t zero_0x18;
    uint32_t zero_0x1C;
    float    f_0x20;             /* -3.5 */
    float    f_0x24;             /* 0.4 */
    float    f_0x28;             /* 0.4 */
    float    f_0x2C;             /* 0.5 */
    float    f_0x30;             /* 0.2 */
    float    f_0x34;             /* 0.3 */
    float    f_0x38;             /* 0.05 */
    float    f_0x3C;             /* 0.2 */
    uint32_t count_0x40;         /* 20 */
    float    f_0x44;             /* 0.01 */
    float    f_0x48;             /* 150.0 */
    float    f_0x4C;             /* 20.0 */
    uint32_t count_0x50;         /* 5 */
    uint32_t count_0x54;         /* 10 */
    float    f_0x58;             /* 1.0 */
    float    f_0x5C;             /* 0.02 */
    float    f_0x60;             /* 0.08 */
    float    f_0x64;             /* 0.4 */
    float    f_0x68;             /* 2.0 */
    float    f_0x6C;             /* 2.0 */
    float    f_0x70;             /* 0.02 */
    float    f_0x74;             /* 10.0 */
    uint32_t zero_0x78;
    float    f_0x7C;             /* 0.75 */
} TunedBlock48F10;
_Static_assert(offsetof(TunedBlock48F10, f_0x7C) == 0x7C, "TunedBlock48F10");

static uint32_t construct_tuned_block(uint32_t self)
{
    TunedBlock48F10 *t = GUEST(TunedBlock48F10, self);
    const uint32_t fill_args[1] = { 0x70u };
    guest_call(MEM_FILL_48F10_VA, self + 0x10u, 0, 1, fill_args);
    t->zero_0x10 = 0u;
    t->count_0x14 = 0x40u;
    t->zero_0x18 = 0u;
    t->zero_0x1C = 0u;
    t->f_0x20 = -3.5f;
    t->f_0x24 = 0.4f;
    t->f_0x28 = 0.4f;
    t->f_0x2C = 0.5f;
    t->f_0x30 = 0.2f;
    t->f_0x34 = 0.3f;
    t->f_0x38 = 0.05f;
    t->f_0x3C = 0.2f;
    t->count_0x40 = 20u;
    t->f_0x44 = 0.01f;
    t->f_0x48 = 150.0f;
    t->f_0x4C = 20.0f;
    t->count_0x50 = 5u;
    t->count_0x54 = 10u;
    t->f_0x58 = 1.0f;
    t->f_0x5C = 0.02f;
    t->f_0x60 = 0.08f;
    t->f_0x64 = 0.4f;
    t->f_0x68 = 2.0f;
    t->f_0x6C = 2.0f;
    t->f_0x70 = 0.02f;
    t->f_0x74 = 10.0f;
    t->zero_0x78 = 0u;
    t->f_0x7C = 0.75f;
    return 0x40000000u;
}

void small_glue_construct_tuned(void)
{
    g_eax = construct_tuned_block(g_ecx);
    guest_return(0);
}

int small_writes_construct_tuned(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x80u);
}

/* 0x001AF060: boot-time stamp of a global block: hash the string at 0x234064
 * (string_crc, seed 0) into 0x2591CC, then lay down a fixed field of zero /
 * -1 words and three constant floats (0.0, [0x225C28], [0x225C3C]).
 * cdecl-style leaf; ret 0; eax = -1. */
#define STRING_CRC_1AF060_VA 0x000D54A0u

#define STAMP_TEXT_VA   0x00234064u
#define STAMP_HASH_VA   0x002591CCu
#define STAMP_C28_VA    0x00225C28u
#define STAMP_C3C_VA    0x00225C3Cu

typedef struct {
    uint32_t hash_0x00;          /* +0x00: string_crc(text, 0) */
    float    f_0x04;             /* +0x04: 0.0 */
    float    f_0x08;             /* +0x08: 0.0 */
    float    f_0x0C;             /* +0x0C: [0x225C28] */
    float    f_0x10;             /* +0x10: [0x225C28] */
    float    f_0x14;             /* +0x14: 0.0 */
    float    f_0x18;             /* +0x18: [0x225C28] */
    uint8_t unknown_0x1C[0x30];
    float    f_0x4C;             /* +0x4C: [0x225C28] */
    float    f_0x50;             /* +0x50: 0.0 */
    float    f_0x54;             /* +0x54: 0.0 */
    float    f_0x58;             /* +0x58: [0x225C3C] */
    float    f_0x5C;             /* +0x5C: 0.0 */
    float    f_0x60;             /* +0x60: 0.0 */
    float    f_0x64;             /* +0x64: [0x225C28] */
    uint32_t ones_0x68;          /* +0x68: -1 */
    uint32_t ones_0x6C;
    uint32_t ones_0x70;
    uint32_t ones_0x74;
    uint32_t zero_0x78;
    uint32_t zero_0x7C;
    uint32_t count_0x80;         /* +0x80: 11 */
    uint16_t ones_0x84;          /* +0x84: 0xFFFF */
} StampBlock;
_Static_assert(offsetof(StampBlock, ones_0x84) == 0x84, "StampBlock");

static uint32_t stamp_globals(void)
{
    StampBlock *s = GUEST(StampBlock, STAMP_HASH_VA);
    const float c28 = GUEST(const float, STAMP_C28_VA)[0];
    const float c3c = GUEST(const float, STAMP_C3C_VA)[0];
    s->hash_0x00 = guest_call(STRING_CRC_1AF060_VA, STAMP_TEXT_VA, 0, 0, NULL);
    s->f_0x04 = 0.0f;
    s->f_0x08 = 0.0f;
    s->f_0x0C = c28;
    s->f_0x10 = c28;
    s->f_0x14 = 0.0f;
    s->f_0x18 = c28;
    s->f_0x4C = c28;
    s->f_0x50 = 0.0f;
    s->f_0x54 = 0.0f;
    s->f_0x58 = c3c;
    s->f_0x5C = 0.0f;
    s->f_0x60 = 0.0f;
    s->f_0x64 = c28;
    s->ones_0x68 = 0xFFFFFFFFu;
    s->ones_0x6C = 0xFFFFFFFFu;
    s->ones_0x70 = 0xFFFFFFFFu;
    s->ones_0x74 = 0xFFFFFFFFu;
    s->zero_0x78 = 0u;
    s->zero_0x7C = 0u;
    s->count_0x80 = 0xBu;
    s->ones_0x84 = 0xFFFFu;
    return 0xFFFFFFFFu;
}

void small_glue_stamp_globals(void)
{
    g_eax = stamp_globals();
    guest_return(0);
}

int small_writes_stamp_globals(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, STAMP_HASH_VA, 0x20u);
    n = add_write_range(out, max, n, STAMP_HASH_VA + 0x4Cu, 0x1Cu);
    n = add_write_range(out, max, n, STAMP_HASH_VA + 0x68u, 0x1Cu);
    return add_write_range(out, max, n, STAMP_HASH_VA + 0x84u, 2u);
}

/* 0x00113EE0: reset a 0xA8-byte block: zero the 38 dwords through +0x97,
 * set the byte flag at +0x98, the -2 sentinel at +0x9C, and clear the two
 * dwords at +0xA0. thiscall; ret 0. */
typedef struct {
    uint32_t zero_0x00[38];          /* +0x00..+0x97 */
    uint8_t  flag_0x98;
    uint8_t  pad_0x99[3];
    uint32_t sentinel_0x9C;          /* -2 */
    uint32_t zero_0xA0[2];
} InitBlock113EE0;
_Static_assert(offsetof(InitBlock113EE0, sentinel_0x9C) == 0x9C, "InitBlock113EE0");
_Static_assert(sizeof(InitBlock113EE0) == 0xA8, "InitBlock113EE0");

static void reset_init_block(uint32_t self)
{
    InitBlock113EE0 *b = GUEST(InitBlock113EE0, self);
    for (uint32_t i = 0; i < 38u; i++)
        b->zero_0x00[i] = 0u;
    b->flag_0x98 = 1u;
    b->sentinel_0x9C = 0xFFFFFFFEu;
    b->zero_0xA0[0] = 0u;
    b->zero_0xA0[1] = 0u;
}

void small_glue_reset_init_block(void)
{
    reset_init_block(g_ecx);
    g_eax = g_ecx;
    guest_return(0);
}

int small_writes_reset_init_block(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0xA8u);
}

/* 0x000C6EB0: construct a parameter block: -9.8 at +0x04, the +-500 clamps
 * at +0x20/+0x30, and a fixed field of small tuning floats through +0x8C.
 * thiscall; ret 0. */
typedef struct {
    uint32_t zero_0x00;
    float    f_0x04;                 /* -9.8 */
    uint32_t zero_0x08;
    uint32_t zero_0x0C;
    uint8_t  flag_0x10;
    uint8_t  pad_0x11[3];
    uint32_t count_0x14;             /* 1024 */
    uint8_t  pad_0x18[8];
    float    lo_0x20;                /* -500.0 */
    float    lo_0x24;
    float    lo_0x28;
    uint32_t zero_0x2C;
    float    hi_0x30;                /* +500.0 */
    float    hi_0x34;
    float    hi_0x38;
    uint32_t zero_0x3C;
    uint32_t zero_0x40;
    float    f_0x44;                 /* 0.6 */
    float    f_0x48;                 /* 1.0 */
    uint32_t count_0x4C;             /* 4 */
    uint8_t  zero_0x50;
    uint8_t  zero_0x51;
    uint8_t  pad_0x52[2];
    float    f_0x54;                 /* -0.03 */
    float    f_0x58;                 /* 0.3 */
    float    f_0x5C;                 /* 0.001 */
    float    f_0x60;                 /* 0.1 */
    uint8_t  flag_0x64;
    uint8_t  pad_0x65[3];
    float    f_0x68;                 /* 0.05 */
    float    f_0x6C;                 /* 0.2 */
    float    f_0x70;                 /* 0.01 */
    float    f_0x74;                 /* 0.999 */
    uint8_t  flag_0x78;
    uint8_t  pad_0x79[3];
    float    f_0x7C;                 /* 0.01 */
    uint32_t count_0x80;             /* 20 */
    uint8_t  flag_0x84;
    uint8_t  pad_0x85[3];
    float    f_0x88;                 /* 0.2 */
    float    f_0x8C;                 /* 10.0 */
} ParamsC6EB0;
_Static_assert(offsetof(ParamsC6EB0, f_0x8C) == 0x8C, "ParamsC6EB0");

static void construct_params(uint32_t self)
{
    ParamsC6EB0 *p = GUEST(ParamsC6EB0, self);
    p->zero_0x00 = 0u;
    p->f_0x04 = -9.8f;
    p->zero_0x08 = 0u;
    p->zero_0x0C = 0u;
    p->flag_0x10 = 1u;
    p->count_0x14 = 0x400u;
    p->lo_0x20 = -500.0f;
    p->lo_0x24 = -500.0f;
    p->lo_0x28 = -500.0f;
    p->zero_0x2C = 0u;
    p->hi_0x30 = 500.0f;
    p->hi_0x34 = 500.0f;
    p->hi_0x38 = 500.0f;
    p->zero_0x3C = 0u;
    p->zero_0x40 = 0u;
    p->f_0x44 = 0.6f;
    p->f_0x48 = 1.0f;
    p->count_0x4C = 4u;
    p->zero_0x50 = 0u;
    p->zero_0x51 = 0u;
    p->f_0x54 = -0.03f;
    p->f_0x58 = 0.3f;
    p->f_0x5C = 0.001f;
    p->f_0x60 = 0.1f;
    p->flag_0x64 = 1u;
    p->f_0x68 = 0.05f;
    p->f_0x6C = 0.2f;
    p->f_0x70 = 0.01f;
    p->f_0x74 = 0.999f;
    p->flag_0x78 = 1u;
    p->f_0x7C = 0.01f;
    p->count_0x80 = 20u;
    p->flag_0x84 = 1u;
    p->f_0x88 = 0.2f;
    p->f_0x8C = 10.0f;
}

void small_glue_construct_params(void)
{
    construct_params(g_ecx);
    g_eax = g_ecx;
    guest_return(0);
}

int small_writes_construct_params(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x90u);
}

/* 0x001AE890 / 0x001AE8B0: seed a global float with a global float times
 * a global scale (boot-time unit scales). ret; no args, no result. */
static void init_scaled(float *dst, float src, float scale)
{
    *dst = (float)x87_mul((double)src, (double)scale);
}

void small_glue_init_scaled_a(void)
{
    init_scaled(GUEST(float, 0x00265CC0u), *GUEST(float, 0x0024AE5Cu), *GUEST(float, 0x00225C3Cu));
    guest_return(0);
}

void small_glue_init_scaled_b(void)
{
    init_scaled(GUEST(float, 0x00265CC4u), *GUEST(float, 0x0024AE68u), *GUEST(float, 0x00225C3Cu));
    guest_return(0);
}

int small_writes_init_scaled_a(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, 0x00265CC0u, 4u);
}

int small_writes_init_scaled_b(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, 0x00265CC4u, 4u);
}

/* 0x001AF470 / 0x001AF480: seed a global float with cos of a global double
 * (boot-time trig seeds). ret; no args, no result. */
static void init_cos(float *dst, double src)
{
    *dst = (float)x87_fcos(src);
}

void small_glue_init_cos_a(void)
{
    init_cos(GUEST(float, 0x00286FBCu), *GUEST(double, 0x0023A990u));
    guest_return(0);
}

void small_glue_init_cos_b(void)
{
    init_cos(GUEST(float, 0x00286FC0u), *GUEST(double, 0x0023A990u));
    guest_return(0);
}

int small_writes_init_cos_a(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, 0x00286FBCu, 4u);
}

int small_writes_init_cos_b(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, 0x00286FC0u, 4u);
}

/* 0x00121800 (slot +0x20 of the effect-part vtables 0x00236F18, 0x00236F48 and 0x00236F78): run the
 * part's own method at +0x14: nothing in the first class, placing its particles in the other two. */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t place_particles; } EffectPartVtable;       /* +0x14  () */
_Static_assert(offsetof(EffectPartVtable, place_particles) == 0x14, "EffectPartVtable layout");

static void effect_part_place(uint32_t part)
{
    guest_thiscall(GUEST(const EffectPartVtable, GUEST_U32(part))->place_particles, part, 0, NULL);
}

/* thiscall; a tail jump into the method, which takes no argument; no result */
void small_glue_effect_part_place(void)
{
    effect_part_place(g_ecx);
    guest_return(0);
}

/* 0x00135A50 / 0x00135A60: tail-forward to the setter at 0x12C550 /
 * 0x12C530 with ecx = the inner object behind self+0x18; the callee stores
 * the caller's float argument at [inner+0x20]+0x50 (resp. +0x4C) and pops
 * it (ret 4); eax = the target object. */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t inner_0x18; } Outer135A50;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t target_0x20; } Inner135A50;
_Static_assert(offsetof(Outer135A50, inner_0x18) == 0x18, "Outer135A50");
_Static_assert(offsetof(Inner135A50, target_0x20) == 0x20, "Inner135A50");

static void fwd_target_f50(uint32_t inner) { guest_tail_jump(0x0012C550u, inner); }
static void fwd_target_f4c(uint32_t inner) { guest_tail_jump(0x0012C530u, inner); }

void small_glue_set_target_f50(void)
{
    const uint32_t inner = GUEST(const Outer135A50, g_ecx)->inner_0x18;
    fwd_target_f50(inner);
    g_eax = GUEST(const Inner135A50, inner)->target_0x20;
}

void small_glue_set_target_f4c(void)
{
    const uint32_t inner = GUEST(const Outer135A50, g_ecx)->inner_0x18;
    fwd_target_f4c(inner);
    g_eax = GUEST(const Inner135A50, inner)->target_0x20;
}

int small_writes_target_f50(GuestRange *out, int max)
{
    const uint32_t inner = GUEST(const Outer135A50, g_ecx)->inner_0x18;
    return add_write_range(out, max, 0, GUEST(const Inner135A50, inner)->target_0x20 + 0x50u, 4u);
}

int small_writes_target_f4c(GuestRange *out, int max)
{
    const uint32_t inner = GUEST(const Outer135A50, g_ecx)->inner_0x18;
    return add_write_range(out, max, 0, GUEST(const Inner135A50, inner)->target_0x20 + 0x4Cu, 4u);
}

/* 0x001AE6E0: tail-forward to 0x8C090 with ecx = the boot block at
 * 0x2637C8: it zeroes the block's first four dwords and the dword at
 * +0x2240; eax = the block. ret. */
#define BOOT_BLOCK_1AE6E0 0x002637C8u
static void fwd_clear_boot_block(void) { guest_tail_jump(0x0008C090u, BOOT_BLOCK_1AE6E0); }

void small_glue_clear_boot_block(void)
{
    fwd_clear_boot_block();
    g_eax = BOOT_BLOCK_1AE6E0;
}

int small_writes_clear_boot_block(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, BOOT_BLOCK_1AE6E0, 0x10u);
    return add_write_range(out, max, n, BOOT_BLOCK_1AE6E0 + 0x2240u, 4u);
}

/* 0x001AE5B0: seed a global float with fast_cos(84.0f) (boot-time). */
static float call_fast_cos_84(uint32_t ecx, uint32_t edx)
{
    const uint32_t angle = 0x42AA0000u;   /* 84.0f */
    guest_call(0x000D4420u, ecx, edx, 1u, &angle);
    return (float)guest_pop_st0();
}

void small_glue_init_cos_84(void)
{
    *GUEST(float, 0x0025AC38u) = call_fast_cos_84(g_ecx, g_edx);
    guest_return(0);
}

int small_writes_init_cos_84(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, 0x0025AC38u, 4u);
}

/* 0x001AE630: boot-time stamp of a 16-float table at 0x25FC98: the
 * original builds four 4-float groups on the stack and hands them to
 * 0x7B900, which copies them to the block; the net effect is the constant
 * table. ret; eax = the block. */
static const float k_table_1ae630[16] = {
    8.0f, 5.0f, 3.0f, 2.0f,   3.0f, 2.0f, 1.5f, 2.0f,
    1.0f, 1.5f, 0.5f, 1.0f,   9.0f, 5.0f, 6.0f, 4.0f,
};
#define TABLE_VA_1AE630 0x0025FC98u
static void init_table_1ae630(void)
{
    float *dst = GUEST(float, TABLE_VA_1AE630);
    for (int i = 0; i < 16; i++)
        dst[i] = k_table_1ae630[i];
}

void small_glue_init_table(void)
{
    init_table_1ae630();
    g_eax = TABLE_VA_1AE630;
    guest_return(0);
}

int small_writes_init_table(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, TABLE_VA_1AE630, 0x40u);
}

/* The bitmap range used by the clearing operation. The array pointer is a
 * guest address; the other fields describe the range and its shift. */
enum { BITMAP_CLEAR_BIT_MASK = 31u, BITMAP_CLEAR_WORD_BITS = 5u };
typedef struct {
    uint8_t unknown_0x00[8];
    uint32_t range_base;
    uint32_t shift;
    uint32_t end_mask;
    uint32_t words_va;
} BitmapClearState;
_Static_assert(offsetof(BitmapClearState, range_base) == 8, "BitmapClearState");
_Static_assert(offsetof(BitmapClearState, shift) == 0xC, "BitmapClearState");
_Static_assert(offsetof(BitmapClearState, end_mask) == 0x10, "BitmapClearState");
_Static_assert(offsetof(BitmapClearState, words_va) == 0x14, "BitmapClearState");
_Static_assert(sizeof(BitmapClearState) == 0x18, "BitmapClearState size");

typedef struct { uint32_t bit; int32_t count; } BitmapClearRange;

static BitmapClearRange bitmap_clear_range(const BitmapClearState *state,
                                           uint32_t first, uint32_t second)
{
    const uint32_t shift = state->shift & BITMAP_CLEAR_BIT_MASK;
    BitmapClearRange range;
    range.bit = (uint32_t)((int32_t)(first - state->range_base) >> shift);
    range.count = (int32_t)((second + state->end_mask) & ~state->end_mask) >> shift;
    return range;
}

static uint32_t bitmap_clear_word(uint32_t words_va, uint32_t bit)
{
    const uint32_t bias = (int32_t)bit < 0 ? BITMAP_CLEAR_BIT_MASK : 0u;
    const int32_t word = (int32_t)(bit + bias) >> BITMAP_CLEAR_WORD_BITS;
    return words_va + (uint32_t)word * (uint32_t)sizeof(uint32_t);
}

/* Clear each selected bit in the bitmap word array. Negative bit indices use
 * the original's signed adjustment; the last touched word is the result. */
static uint32_t bitmap_clear_span(BitmapClearState *state, uint32_t first, uint32_t second)
{
    BitmapClearRange range = bitmap_clear_range(state, first, second);
    if (range.count <= 0)
        return (uint32_t)range.count;

    uint32_t last_word = 0;
    do {
        const uint32_t word = bitmap_clear_word(state->words_va, range.bit);
        uint32_t *cell = GUEST(uint32_t, word);
        *cell &= ~(1u << (range.bit & BITMAP_CLEAR_BIT_MASK));
        last_word = word;
        range.bit++;
    } while (--range.count != 0);
    return last_word;
}

void small_glue_bitmap_clear_span(void)
{
    const uint32_t state = g_ecx;
    const uint32_t first = guest_arg(0);
    const uint32_t second = guest_arg(1);
    g_eax = bitmap_clear_span(GUEST(BitmapClearState, state), first, second);
    guest_return(8); /* cdecl, two stack arguments; return the word or count */
}

int small_writes_bitmap_clear_span(GuestRange *out, int max)
{
    BitmapClearState *state = GUEST(BitmapClearState, g_ecx);
    const BitmapClearRange range = bitmap_clear_range(state, guest_arg(0), guest_arg(1));
    if (range.count <= 0)
        return 0;

    const uint32_t first_bit = range.bit;
    const uint32_t last_bit = first_bit + (uint32_t)(range.count - 1);
    const uint32_t first_word = bitmap_clear_word(state->words_va, first_bit);
    const uint32_t last_word = bitmap_clear_word(state->words_va, last_bit);
    const uint32_t bytes = last_word - first_word + (uint32_t)sizeof(uint32_t);
    if (last_bit < first_bit || last_word < first_word ||
        bytes < (uint32_t)sizeof(uint32_t) || bytes > READABLE_SNAP_BYTES)
        return -1;
    return add_write_range(out, max, 0, first_word, bytes);
}

/* 0x000DDCE0: forward to the bitmap-clearing routine 0x19F2B0 with the
 * slot pointer advanced by four and the object's two range fields as
 * arguments. cdecl, 1 stack arg (object); ret 4; eax = callee result. */
typedef struct { uint8_t unknown_0x00[8]; uint32_t lo_0x08; uint32_t hi_0x0C; } ObjDDCE0;
_Static_assert(offsetof(ObjDDCE0, lo_0x08) == 8, "ObjDDCE0");
_Static_assert(offsetof(ObjDDCE0, hi_0x0C) == 0xC, "ObjDDCE0");

static uint32_t fwd_bitmap_clear(uint32_t obj, uint32_t ecx)
{
    const ObjDDCE0 *o = GUEST(const ObjDDCE0, obj);
    const uint32_t args[2] = { o->lo_0x08, o->hi_0x0C };
    return guest_call_raw(0x0019F2B0u, ecx + 4u, o->hi_0x0C, 2u, args);
}

void small_glue_bitmap_clear_fwd(void)
{
    g_eax = fwd_bitmap_clear(guest_arg(0), g_ecx);
    guest_return(4);
}

int small_writes_bitmap_clear_fwd(GuestRange *out, int max)
{
    /* the callee's bitmap word array is the block behind [ecx+0x18] */
    return add_write_range(out, max, 0, GUEST_U32(g_ecx + 0x18u), 0x400u);
}

/* 0x000EC3E0: quantize a float pair: order them (the larger lands back in
 * the caller's arg slot), split each through the scale constant into two
 * byte-weighted floats, and derive a blend ratio; when the ratio exceeds
 * the threshold the pair is re-derived from the sum instead. thiscall
 * (ecx, edx = out pointers), 4 stack args (f0, f1, out2, out3); ret 16;
 * eax = out3. */
#define QP_K1_VA 0x00234D2Cu
#define QP_K2_VA 0x002342B4u
#define QP_K3_VA 0x00234D28u
#define QP_K4_VA 0x00225C28u
#define QP_K5_VA 0x00251E04u
#define QP_K6_VA 0x00225C3Cu

static uint32_t quantize_pair(uint32_t out_ecx, uint32_t out_edx, uint32_t out_a2,
                              uint32_t out_a3, uint32_t slot8, float f0, float f1)
{
    const float k1 = *GUEST(const float, QP_K1_VA);
    const float k2 = *GUEST(const float, QP_K2_VA);
    const float k3 = *GUEST(const float, QP_K3_VA);
    const float k4 = *GUEST(const float, QP_K4_VA);
    const float k5 = *GUEST(const float, QP_K5_VA);
    const float k6 = *GUEST(const float, QP_K6_VA);
    float lo = f0, hi = f1;
    float ratio, top;
    int32_t e0, e1;
    float xmm2, xmm3;
    if (f0 > f1) {
        lo = f1;
        hi = f0;
        *GUEST(float, slot8) = f0;
    }
    e0 = sse_cvttss2si(lo * k1);
    e1 = sse_cvttss2si(hi * k1);
    xmm2 = (float)(int32_t)(e0 >> 8);
    xmm3 = (float)(e0 & 0xFF);
    ratio = k4 / ((float)e1 * k3 - (float)e0 * k3);
    xmm2 = xmm2 * k2;
    xmm3 = xmm3 * k2;
    top = ratio;
    if (ratio > k5) {
        const float s = ((*GUEST(const float, slot8) + lo) * k6 - k6 / k5) * k1;
        const int32_t e = sse_cvttss2si(s);
        xmm2 = (float)(int32_t)(e >> 8) * k2;
        xmm3 = (float)(e & 0xFF) * k2;
        top = k5;
    }
    *GUEST(float, out_ecx) = xmm2;
    *GUEST(float, out_edx) = top / k5;
    *GUEST(float, out_a3) = top * k2;
    *GUEST(float, out_a2) = xmm3;
    return out_a3;
}

void small_glue_quantize_pair(void)
{
    g_eax = quantize_pair(g_ecx, g_edx, guest_arg(2), guest_arg(3),
                          g_esp + 8u, *GUEST(const float, g_esp + 4u),
                          *GUEST(const float, g_esp + 8u));
    guest_return(16);
}

int small_writes_quantize_pair(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, 4u);
    n = add_write_range(out, max, n, g_edx, 4u);
    n = add_write_range(out, max, n, guest_arg(2), 4u);
    n = add_write_range(out, max, n, guest_arg(3), 4u);
    return add_write_range(out, max, n, g_esp + 8u, 4u);
}

/* ---- one-instruction accessors (easy batch) ---- */

/* 0x000BB5E0: store the class word 0x231630 into [ecx]; eax = the word. */
static void set_class_231630(uint32_t self)
{
    *GUEST(uint32_t, self) = 0x00231630u;
}
void small_glue_set_class_231630(void)
{
    set_class_231630(g_ecx);
    guest_return(0);
}
int small_writes_class_word(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 4u);
}

/* 0x000BB690: return the dword at self+0x38. */
typedef struct {
    uint8_t  unknown_0x00[0x38];
    uint32_t field_0x38;
} Obj38BB690;
_Static_assert(offsetof(Obj38BB690, field_0x38) == 0x38, "Obj38BB690");

static uint32_t get_field_38(uint32_t self)
{
    return GUEST(const Obj38BB690, self)->field_0x38;
}
void small_glue_get_field_38(void)
{
    g_eax = get_field_38(g_ecx);
    guest_return(0);
}

/* 0x000D3230: return the address of the static block at 0x24BAE8. */
static uint32_t get_static_24bae8(void) { return 0x0024BAE8u; }
void small_glue_get_static_24bae8(void)
{
    g_eax = get_static_24bae8();
    guest_return(0);
}

/* 0x000D3240: return the constant size 0x48B0. */
static uint32_t get_size_48b0(void) { return 0x48B0u; }
void small_glue_get_size_48b0(void)
{
    g_eax = get_size_48b0();
    guest_return(0);
}

/* 0x000D9BF0: return the global dword at 0x250B10. */
static uint32_t get_global_250b10(void) { return GUEST_U32(0x00250B10u); }
void small_glue_get_global_250b10(void)
{
    g_eax = get_global_250b10();
    guest_return(0);
}

/* 0x000E4D40: identity: return self, popping one caller arg. */
static uint32_t identity_self(uint32_t self) { return self; }
void small_glue_identity_self(void)
{
    g_eax = identity_self(g_ecx);
    guest_return(4);
}

/* 0x000F81C0: stamp the magic word into the global at 0x285D18. */
static void stamp_285d18(void)
{
    *GUEST(uint32_t, 0x00285D18u) = 0xE493D172u;
}
void small_glue_stamp_285d18(void)
{
    stamp_285d18();
    guest_return(0);
}
int small_writes_global_285d18(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, 0x00285D18u, 4u);
}

/* 0x000FBC90: publish self into the global at 0x285DA4 (eax untouched). */
static void set_global_285da4(uint32_t self)
{
    *GUEST(uint32_t, 0x00285DA4u) = self;
}
void small_glue_set_global_285da4(void)
{
    set_global_285da4(g_ecx);
    guest_return(0);
}
int small_writes_global_285da4(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, 0x00285DA4u, 4u);
}

/* 0x000FBCA0: clear the global at 0x285DA4 (eax untouched). */
static void clear_global_285da4(void)
{
    *GUEST(uint32_t, 0x00285DA4u) = 0u;
}
void small_glue_clear_global_285da4(void)
{
    clear_global_285da4();
    guest_return(0);
}

/* 0x00181460: store the class word 0x23D78C into [ecx]; eax = the word. */
static void set_class_23d78c(uint32_t self)
{
    *GUEST(uint32_t, self) = 0x0023D78Cu;
}
void small_glue_set_class_23d78c(void)
{
    set_class_23d78c(g_ecx);
    guest_return(0);
}

/* 0x001A4250: store the class word 0x240120 into [ecx]; eax is left alone. */
static void set_class_240120(uint32_t self)
{
    *GUEST(uint32_t, self) = 0x00240120u;
}
void small_glue_set_class_240120(void)
{
    set_class_240120(g_ecx);
    guest_return(0);
}

/* ---- small setters (easy batch 34) ---- */

/* 0x00082570/80/90: store the argument into self+0x60/0x64/0x68. */
static void set_field_60_64_68(uint32_t self, uint32_t off, uint32_t v)
{
    *GUEST(uint32_t, self + off) = v;
}
static uint32_t set_field_60(uint32_t self, uint32_t v)
{
    set_field_60_64_68(self, 0x60u, v);
    return v;
}
static uint32_t set_field_64(uint32_t self, uint32_t v)
{
    set_field_60_64_68(self, 0x64u, v);
    return v;
}
static uint32_t set_field_68(uint32_t self, uint32_t v)
{
    set_field_60_64_68(self, 0x68u, v);
    return v;
}
void small_glue_set_field_60(void)
{
    g_eax = set_field_60(g_ecx, guest_arg(0));
    guest_return(4);
}
void small_glue_set_field_64(void)
{
    g_eax = set_field_64(g_ecx, guest_arg(0));
    guest_return(4);
}
void small_glue_set_field_68(void)
{
    g_eax = set_field_68(g_ecx, guest_arg(0));
    guest_return(4);
}
int small_writes_field_60(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x60u, 4u);
}
int small_writes_field_64(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x64u, 4u);
}
int small_writes_field_68(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x68u, 4u);
}

/* 0x000BBD10: stamp the class word 0x230C9C into self[0] and self[+8]. */
typedef struct {
    uint32_t class_0x00;
    uint8_t  unknown_0x04[4];
    uint32_t class_0x08;
} PairBBD10;
_Static_assert(offsetof(PairBBD10, class_0x08) == 8, "PairBBD10");

static void stamp_class_pair(uint32_t self)
{
    PairBBD10 *p = GUEST(PairBBD10, self);
    p->class_0x08 = 0x00230C9Cu;
    p->class_0x00 = 0x00230C9Cu;
}
void small_glue_stamp_class_pair(void)
{
    stamp_class_pair(g_ecx);
    guest_return(0);
}
int small_writes_self_0_8(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0xCu);
}

/* 0x000DB940: set the byte at +0x30 of the object referenced by self+0x4B4. */
typedef struct {
    uint8_t  unknown_0x00[0x4B4];
    uint32_t ref_0x4B4;
} Ref4B4DB940;
_Static_assert(offsetof(Ref4B4DB940, ref_0x4B4) == 0x4B4, "Ref4B4DB940");

typedef struct {
    uint8_t unknown_0x00[0x30];
    uint8_t flag_0x30;
} Flag30DB940;
_Static_assert(offsetof(Flag30DB940, flag_0x30) == 0x30, "Flag30DB940");

static uint32_t set_ref_flag_db940(uint32_t self)
{
    const uint32_t ref = GUEST(const Ref4B4DB940, self)->ref_0x4B4;
    GUEST(Flag30DB940, ref)->flag_0x30 = 1u;
    return ref;
}
void small_glue_set_ref_flag_db940(void)
{
    g_eax = set_ref_flag_db940(g_ecx);
    guest_return(0);
}
int small_writes_ref_flag_db940(GuestRange *out, int max)
{
    const uint32_t ref = GUEST(const Ref4B4DB940, g_ecx)->ref_0x4B4;
    return add_write_range(out, max, 0, ref + 0x30u, 1u);
}

/* 0x00122C50: publish the float argument into the global at 0x2591A8. */
static void set_global_f_2591a8(float v)
{
    *GUEST(float, 0x002591A8u) = v;
}
void small_glue_set_global_f_2591a8(void)
{
    set_global_f_2591a8(*GUEST(const float, g_esp + 4u));
    guest_return(4);
}
int small_writes_global_f_2591a8(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, 0x002591A8u, 4u);
}

/* 0x001AA1D0: construct self from the object at arg0: class words, a
 * live flag, and a copy of arg0's first dword. */
typedef struct {
    uint32_t vtable_0x00;
    uint8_t  unknown_0x04[2];
    uint16_t live_0x06;
    uint32_t class_0x08;      /* 0x230588 then overwritten with 0x2406D0 */
    uint8_t  unknown_0x0C[0x14 - 0x0C];
    uint32_t src_0x14;
} Construct1AA1D0;
_Static_assert(offsetof(Construct1AA1D0, live_0x06) == 6, "Construct1AA1D0");
_Static_assert(offsetof(Construct1AA1D0, class_0x08) == 8, "Construct1AA1D0");
_Static_assert(offsetof(Construct1AA1D0, src_0x14) == 0x14, "Construct1AA1D0");

static uint32_t construct_1aa1d0(uint32_t self, uint32_t arg)
{
    Construct1AA1D0 *p = GUEST(Construct1AA1D0, self);
    p->live_0x06 = 1u;
    p->vtable_0x00 = 0x002406E0u;
    p->class_0x08 = 0x002406D0u;
    p->src_0x14 = GUEST_U32(arg);
    return self;
}
void small_glue_construct_1aa1d0(void)
{
    g_eax = construct_1aa1d0(g_ecx, guest_arg(0));
    guest_return(4);
}
int small_writes_construct_1aa1d0(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x18u);
}

/* 0x001A4210: construct self: class word, arg0 link, and the four scale
 * floats (two constants from the global float block). */
typedef struct {
    uint32_t class_0x00;
    uint32_t link_0x04;
    float    scale_0x08;
    float    scale_0x0C;
    float    scale_0x10;
    float    one_0x14;
} Construct1A4210;
_Static_assert(offsetof(Construct1A4210, one_0x14) == 0x14, "Construct1A4210");

static uint32_t construct_1a4210(uint32_t self, uint32_t arg)
{
    Construct1A4210 *p = GUEST(Construct1A4210, self);
    const float k = *GUEST(const float, 0x00225C3Cu);
    p->class_0x00 = 0x00240120u;
    p->link_0x04 = arg;
    p->scale_0x08 = k;
    p->scale_0x0C = k;
    p->scale_0x10 = k;
    p->one_0x14 = *GUEST(const float, 0x00225C28u);
    return self;
}
void small_glue_construct_1a4210(void)
{
    g_eax = construct_1a4210(g_ecx, guest_arg(0));
    guest_return(4);
}
int small_writes_construct_1a4210(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, 0x18u);
}

/* 0x000D3290: fill self's 64 stride-0x50 slots from +0x2440: each slot's
 * head gets 0 and the dword before it the fill float; then -1 into the
 * two dwords at +0x3804/+0x3808. eax = -1. */
#define D3290_FILL_VA 0x002262E8u

typedef struct {
    float    fill_0x00;
    uint32_t zero_0x04;
    uint8_t  unknown_0x08[0x48];
} SlotD3290;
_Static_assert(sizeof(SlotD3290) == 0x50, "SlotD3290");

typedef struct {
    uint8_t   unknown_0x00[0x2440];
    SlotD3290 slots_0x2440[64];
} BodyD3290;
_Static_assert(offsetof(BodyD3290, slots_0x2440) == 0x2440, "BodyD3290");

typedef struct {
    uint8_t  unknown_0x00[0x3804];
    uint32_t mark_0x3804;
    uint32_t mark_0x3808;
} TailD3290;
_Static_assert(offsetof(TailD3290, mark_0x3804) == 0x3804, "TailD3290");

static uint32_t fill_stride_slots(uint32_t self)
{
    const float fill = *GUEST(const float, D3290_FILL_VA);
    BodyD3290 *b = GUEST(BodyD3290, self);
    TailD3290 *t = GUEST(TailD3290, self);
    int i;
    for (i = 0; i < 0x40; i++) {
        b->slots_0x2440[i].fill_0x00 = fill;
        b->slots_0x2440[i].zero_0x04 = 0u;
    }
    t->mark_0x3804 = 0xFFFFFFFFu;
    t->mark_0x3808 = 0xFFFFFFFFu;
    return 0xFFFFFFFFu;
}
void small_glue_fill_stride_slots(void)
{
    g_eax = fill_stride_slots(g_ecx);
    guest_return(0);
}
int small_writes_fill_stride_slots(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + 0x2440u, 0x1404u);
    return add_write_range(out, max, n, g_ecx + 0x3804u, 8u);
}

/* 0x0010DC80: total vertex size: when bit 2 of the top byte of [self] is
 * set, the callee's per-vertex size plus the dword at self+4; else 0. */
typedef struct {
    uint32_t flags_0x00;
    uint32_t extra_0x04;
} VertexHdr10DC80;

static uint32_t vertex_flag_10dc80(uint32_t self)
{
    return (GUEST(const VertexHdr10DC80, self)->flags_0x00 >> 8) & 2u;
}
static uint32_t vertex_total_10dc80(uint32_t self, uint32_t size)
{
    return size + GUEST(const VertexHdr10DC80, self)->extra_0x04;
}
void small_glue_vertex_total(void)
{
    if (!vertex_flag_10dc80(g_ecx)) {
        g_eax = 0u;
    } else {
        const uint32_t self = g_ecx;   /* the callee may clobber ecx */
        guest_call_raw(0x0010DA70u, self, 0u, 0u, 0);
        g_eax = vertex_total_10dc80(self, g_eax);
    }
    guest_return(0);
}

/* ---------------------------------------------------------------------
 * Batch 41: boot-time global initialisers reached from the title's init
 * chain. All are `ret` with no stack args; the return register holds the last value
 * the original loaded, reproduced exactly where the original loaded one.
 * ------------------------------------------------------------------- */

/* { handler, 0 } descriptor pairs at stride 0x10; the result is the
 * last handler address stored. */
static uint32_t init_class_words(uint32_t dst, const uint32_t *handlers, int count)
{
    int i;
    for (i = 0; i < count; i++) {
        const uint32_t pair = dst + (uint32_t)i * 0x10u;
        const uint32_t zero_slot = pair + 4u;
        *GUEST(uint32_t, pair) = handlers[i];
        *GUEST(uint32_t, zero_slot) = 0u;
    }
    return handlers[count - 1];
}

static const uint32_t k_class_a_1ae330[5] = { 0x0009F2F0u, 0x0004BA90u, 0x0004BC00u, 0x0004BD10u, 0x0004BDF0u };
static const uint32_t k_class_b_1ae4b0[7] = { 0x0004F7D0u, 0x0004FFD0u, 0x00050120u, 0x00050300u, 0x000503D0u, 0x000504E0u, 0x000505E0u };
static const uint32_t k_class_c_1ae6f0[2] = { 0x0009A510u, 0x0009A5A0u };
static const uint32_t k_class_d_1ae720[3] = { 0x0009A970u, 0x0009AB60u, 0x0009B280u };
static const uint32_t k_class_e_1ae760[3] = { 0x0009C310u, 0x0009C700u, 0x0009CE10u };
static const uint32_t k_class_f_1ae7a0[4] = { 0x000A1A90u, 0x000A16C0u, 0x000A1AF0u, 0x000A1850u };
static const uint32_t k_class_g_1ae7f0[5] = { 0x000A43E0u, 0x000A3900u, 0x000A44F0u, 0x000A3D60u, 0x000A3B00u };
static const uint32_t k_class_h_1ae850[3] = { 0x000A6700u, 0x000A6920u, 0x000A6730u };

void small_glue_init_class_a(void) { g_eax = init_class_words(0x002470E8u, k_class_a_1ae330, 5); guest_return(0); }
void small_glue_init_class_b(void) { g_eax = init_class_words(0x002475A0u, k_class_b_1ae4b0, 7); guest_return(0); }
void small_glue_init_class_c(void) { g_eax = init_class_words(0x0024A270u, k_class_c_1ae6f0, 2); guest_return(0); }
void small_glue_init_class_d(void) { g_eax = init_class_words(0x0024A338u, k_class_d_1ae720, 3); guest_return(0); }
void small_glue_init_class_e(void) { g_eax = init_class_words(0x0024A548u, k_class_e_1ae760, 3); guest_return(0); }
void small_glue_init_class_f(void) { g_eax = init_class_words(0x0024A888u, k_class_f_1ae7a0, 4); guest_return(0); }
void small_glue_init_class_g(void) { g_eax = init_class_words(0x0024AB98u, k_class_g_1ae7f0, 5); guest_return(0); }
void small_glue_init_class_h(void) { g_eax = init_class_words(0x0024ACD0u, k_class_h_1ae850, 3); guest_return(0); }

int small_writes_init_class_a(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x002470E8u, 0x50u); }
int small_writes_init_class_b(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x002475A0u, 0x70u); }
int small_writes_init_class_c(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0024A270u, 0x20u); }
int small_writes_init_class_d(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0024A338u, 0x30u); }
int small_writes_init_class_e(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0024A548u, 0x30u); }
int small_writes_init_class_f(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0024A888u, 0x40u); }
int small_writes_init_class_g(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0024AB98u, 0x50u); }
int small_writes_init_class_h(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0024ACD0u, 0x30u); }

/* A table of 12 float constants staged on the stack and copied with
 * rep movsd; the staging is invisible, the destination is the effect. */
static void copy_dwords(uint32_t dst, const uint32_t *vals, int n)
{
    uint32_t slot = dst;
    int i;
    for (i = 0; i < n; i++) {
        *GUEST(uint32_t, slot) = vals[i];
        slot += 4u;
    }
}

static const uint32_t k_floats_a_1ae430[12] = {
    0x43FA0000u, 0x41A00000u, 0x42C80000u, 0x41200000u, 0x42C80000u, 0x41200000u,
    0x42C80000u, 0x41200000u, 0x42A00000u, 0x41200000u, 0x42C80000u, 0x41200000u
};
static const uint32_t k_floats_b_1ae530[12] = {
    0x42C80000u, 0x41200000u, 0x42C80000u, 0x41200000u, 0x42C80000u, 0x41200000u,
    0x42C80000u, 0x41200000u, 0x42C80000u, 0x41200000u, 0x42C80000u, 0x41200000u
};

void small_glue_init_floats_a(void) { copy_dwords(0x0025ABD0u, k_floats_a_1ae430, 12); guest_return(0); }
void small_glue_init_floats_b(void) { copy_dwords(0x0025AC08u, k_floats_b_1ae530, 12); guest_return(0); }

int small_writes_init_floats_a(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0025ABD0u, 0x30u); }
int small_writes_init_floats_b(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0025AC08u, 0x30u); }

/* Pointer table: entry i = base + i * stride, then the count word.
 * the result is base + count * stride (the running pointer's last value). */
static uint32_t init_ptr_table(uint32_t table, uint32_t base, uint32_t stride,
                               uint32_t count, uint32_t count_va)
{
    uint32_t cur = base;
    uint32_t slot = table;
    uint32_t i;
    for (i = 0; i < count; i++) {
        *GUEST(uint32_t, slot) = cur;
        slot += 4u;
        cur += stride;
    }
    *GUEST(uint32_t, count_va) = count;
    return cur;
}

void small_glue_init_ptrs_a(void) { g_eax = init_ptr_table(0x00266220u, 0x00265CD0u, 0x44u, 0x14u, 0x00266270u); guest_return(0); }
void small_glue_init_ptrs_b(void) { g_eax = init_ptr_table(0x00267CC0u, 0x00266280u, 0x38u, 0x78u, 0x00267EA0u); guest_return(0); }
void small_glue_init_ptrs_c(void) { g_eax = init_ptr_table(0x0026A2A0u, 0x00267EB0u, 0x5Cu, 0x64u, 0x0026A430u); guest_return(0); }
void small_glue_init_ptrs_d(void) { g_eax = init_ptr_table(0x0026C0E8u, 0x0026A4C8u, 0x48u, 0x64u, 0x0026C278u); guest_return(0); }
void small_glue_init_ptrs_e(void) { g_eax = init_ptr_table(0x0026DB88u, 0x0026C288u, 0x50u, 0x50u, 0x0026DCC8u); guest_return(0); }

int small_writes_init_ptrs_a(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x00266220u, 0x54u); }
int small_writes_init_ptrs_b(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x00267CC0u, 0x1E4u); }
int small_writes_init_ptrs_c(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0026A2A0u, 0x194u); }
int small_writes_init_ptrs_d(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0026C0E8u, 0x194u); }
int small_writes_init_ptrs_e(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0026DB88u, 0x144u); }

/* Free-list head 0x00270AB0: push a static node onto it. The result is
 * the previous head. */
#define FREE_LIST_HEAD_1AEB80 0x00270AB0u
static uint32_t link_free_list(uint32_t node, uint32_t link_va)
{
    const uint32_t old = *GUEST(const uint32_t, FREE_LIST_HEAD_1AEB80);
    *GUEST(uint32_t, link_va) = old;
    *GUEST(uint32_t, FREE_LIST_HEAD_1AEB80) = node;
    return old;
}

void small_glue_link_free_a(void) { g_eax = link_free_list(0x0024B62Cu, 0x0024B630u); guest_return(0); }
void small_glue_link_free_b(void) { g_eax = link_free_list(0x0025A818u, 0x0025A81Cu); guest_return(0); }
void small_glue_link_free_c(void) { g_eax = link_free_list(0x0025A82Cu, 0x0025A830u); guest_return(0); }
void small_glue_link_free_d(void) { g_eax = link_free_list(0x0025A838u, 0x0025A83Cu); guest_return(0); }
void small_glue_link_free_e(void) { g_eax = link_free_list(0x0025A864u, 0x0025A868u); guest_return(0); }
void small_glue_link_free_f(void) { g_eax = link_free_list(0x0025A870u, 0x0025A874u); guest_return(0); }

int small_writes_link_free_a(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, 0x0024B630u, 4u);
    return add_write_range(out, max, n, FREE_LIST_HEAD_1AEB80, 4u);
}
int small_writes_link_free_b(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, 0x0025A81Cu, 4u);
    return add_write_range(out, max, n, FREE_LIST_HEAD_1AEB80, 4u);
}
int small_writes_link_free_c(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, 0x0025A830u, 4u);
    return add_write_range(out, max, n, FREE_LIST_HEAD_1AEB80, 4u);
}
int small_writes_link_free_d(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, 0x0025A83Cu, 4u);
    return add_write_range(out, max, n, FREE_LIST_HEAD_1AEB80, 4u);
}
int small_writes_link_free_e(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, 0x0025A868u, 4u);
    return add_write_range(out, max, n, FREE_LIST_HEAD_1AEB80, 4u);
}
int small_writes_link_free_f(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, 0x0025A874u, 4u);
    return add_write_range(out, max, n, FREE_LIST_HEAD_1AEB80, 4u);
}

/* Single global word stores (boot flags / RNG seeds). */
static void set_global_word(uint32_t va, uint32_t v) { *GUEST(uint32_t, va) = v; }

void small_glue_set_boot_a(void) { set_global_word(0x0025ABA0u, 0x3EB2B8C3u); guest_return(0); }
void small_glue_set_boot_b(void) { set_global_word(0x0025AB94u, 0xBF860A92u); guest_return(0); }
void small_glue_set_boot_c(void) { set_global_word(0x0025AB98u, 0xBEB2B8C3u); guest_return(0); }
void small_glue_set_boot_d(void) { set_global_word(0x0025AB9Cu, 0x3DB2B8C3u); guest_return(0); }
void small_glue_set_boot_e(void) { set_global_word(0x002789ACu, 0x00275198u); guest_return(0); }
void small_glue_set_boot_f(void) { set_global_word(0x002789A8u, 0x00275188u); guest_return(0); }

int small_writes_set_boot_a(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0025ABA0u, 4u); }
int small_writes_set_boot_b(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0025AB94u, 4u); }
int small_writes_set_boot_c(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0025AB98u, 4u); }
int small_writes_set_boot_d(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0025AB9Cu, 4u); }
int small_writes_set_boot_e(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x002789ACu, 4u); }
int small_writes_set_boot_f(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x002789A8u, 4u); }

/* Accessors returning the address of a static data block. */
void small_glue_get_static_a(void) { g_eax = 0x00286EF4u; guest_return(0); }
void small_glue_get_static_b(void) { g_eax = 0x00286F94u; guest_return(0); }
void small_glue_get_static_c(void) { g_eax = 0x0028732Cu; guest_return(0); }
void small_glue_get_static_d(void) { g_eax = 0x00287450u; guest_return(0); }
void small_glue_get_static_e(void) { g_eax = 0x0028774Cu; guest_return(0); }
void small_glue_get_static_f(void) { g_eax = 0x002877C4u; guest_return(0); }
void small_glue_get_static_g(void) { g_eax = 0x002877ECu; guest_return(0); }

/* Cubic-curve setup forwarders: fixed control points into a static
 * segment object (callee cubic_segment_setup writes 0x18 at ecx). */
#define CUBIC_SETUP_1AE390_VA 0x000D7F40u
static const uint32_t k_cubic_a_1ae390[5] = { 0u, 0x3E800000u, 0x3F400000u, 0x3F800000u, 0x3F800000u };
static const uint32_t k_cubic_b_1ae3c0[5] = { 0u, 0x3F800000u, 0x3F800000u, 0x3F800000u, 0x3F800000u };

static void init_cubic(uint32_t segment, const uint32_t *points)
{
    guest_call(CUBIC_SETUP_1AE390_VA, segment, 0u, 5u, points);
}

void small_glue_init_cubic_a(void) { init_cubic(0x0025AB7Cu, k_cubic_a_1ae390); guest_return(0); }
void small_glue_init_cubic_b(void) { init_cubic(0x0025ABA4u, k_cubic_b_1ae3c0); guest_return(0); }
void small_glue_init_cubic_c(void) { init_cubic(0x0025B144u, k_cubic_a_1ae390); guest_return(0); }

int small_writes_init_cubic_a(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0025AB7Cu, 0x18u); }
int small_writes_init_cubic_b(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0025ABA4u, 0x18u); }
int small_writes_init_cubic_c(GuestRange *out, int max) { return add_write_range(out, max, 0, 0x0025B144u, 0x18u); }

/* 0x001AEFC0: seed the free-record pool: 0x400 records of 0x14 bytes,
 * each { next_free_marker, 0, 0, 0, 0 }. The result is the end pointer. */
#define FREE_RECORDS_1AEFC0 0x0027E738u
#define FREE_RECORDS_END_1AEFC0 0x00283740u
static uint32_t init_free_records(void)
{
    uint32_t rec = FREE_RECORDS_1AEFC0;
    uint32_t i;
    for (i = 0; i < 0x400u; i++) {
        const uint32_t s1 = rec + 4u, s2 = rec + 8u, s3 = rec + 0xCu, s4 = rec + 0x10u;
        *GUEST(uint32_t, rec) = 0x002347D4u;
        *GUEST(uint32_t, s1) = 0u;
        *GUEST(uint32_t, s2) = 0u;
        *GUEST(uint32_t, s3) = 0u;
        *GUEST(uint32_t, s4) = 0u;
        rec += 0x14u;
    }
    return FREE_RECORDS_END_1AEFC0; /* the original's running pointer */
}
void small_glue_init_free_records(void) { g_eax = init_free_records(); guest_return(0); }
int small_writes_init_free_records(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, FREE_RECORDS_1AEFC0, 0x400u * 0x14u);
}

/* 0x00089C70: mark the object ready: [self+8] = 3. Immediate store, so
 * the return register keeps the caller's value. */
static void set_state_three(uint32_t self)
{
    const uint32_t slot = self + 8u;
    *GUEST(uint32_t, slot) = 3u;
}
void small_glue_set_state_three(void) { set_state_three(g_ecx); guest_return(0); }
int small_writes_set_state_three(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 8u, 4u);
}

/* 0x000E0A30: clear the far flag at self+0x488. */
static void clear_far_flag(uint32_t self)
{
    const uint32_t slot = self + 0x488u;
    *GUEST(uint8_t, slot) = 0u;
}
void small_glue_clear_far_flag(void) { clear_far_flag(g_ecx); guest_return(0); }
int small_writes_clear_far_flag(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x488u, 1u);
}

/* 0x00042620: store the caller's word at self+0x48 and hand it back. */
static uint32_t set_target_word(uint32_t self, uint32_t value)
{
    const uint32_t slot = self + 0x48u;
    *GUEST(uint32_t, slot) = value;
    return value;
}
void small_glue_set_target_word(void) { g_eax = set_target_word(g_ecx, guest_arg(0)); guest_return(4); }
int small_writes_set_target_word(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x48u, 4u);
}

/* 0x0012B600: the status byte at self+0xB1 (the low byte; the upper
 * bytes of the return register are the caller's, so only the low byte
 * is the result). */
static uint32_t get_status_byte(uint32_t self)
{
    const uint32_t slot = self + 0xB1u;
    return *GUEST(const uint8_t, slot);
}
void small_glue_get_status_byte(void) { g_eax = get_status_byte(g_ecx); guest_return(0); }

/* 0x001AA930: fill a 16-byte descriptor block the caller allocated:
 * { 0, 0xD0, 0x2C, 5 }; the block pointer is the result. */
static uint32_t init_descriptor_block(uint32_t block)
{
    const uint32_t s1 = block + 4u, s2 = block + 8u, s3 = block + 0xCu;
    *GUEST(uint32_t, block) = 0u;
    *GUEST(uint32_t, s1) = 0xD0u;
    *GUEST(uint32_t, s2) = 0x2Cu;
    *GUEST(uint32_t, s3) = 5u;
    return block;
}
void small_glue_init_descriptor_block(void) { g_eax = init_descriptor_block(guest_arg(0)); guest_return(4); }
int small_writes_init_descriptor_block(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(0), 0x10u);
}

/* 0x0002DDE0: is bit set in the flags word of the object passed as the
 * stack argument? Forwarder to flags_any with mask 9. */
#define FLAGS_ANY_2DDE0_VA 0x000417A0u
static const uint32_t k_mask_nine_2ddee[1] = { 9u };
static uint32_t flags_any_nine(uint32_t obj)
{
    return guest_call(FLAGS_ANY_2DDE0_VA, obj, 0u, 1u, k_mask_nine_2ddee);
}
void small_glue_flags_any_nine(void) { g_eax = flags_any_nine(guest_arg(0)); guest_return(4); }

/* 0x00081940: does nothing hold the object back? Its byte at +0x86 is clear, so is the byte at
 * +0x5C of the object it refers to at +0x70, and its word at +0x14 is 0. A method of three
 * classes; what the three mean is not known yet. */
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t word_14;            /* +0x14 */
    uint8_t  unknown_0x18[0x58];
    uint32_t other;              /* +0x70  HoldOther *, never 0 */
    uint8_t  unknown_0x74[0x12];
    uint8_t  byte_86;            /* +0x86 */
} HeldBackObject;
typedef struct { uint8_t unknown_0x00[0x5C]; uint8_t byte_5c; } HoldOther;
_Static_assert(offsetof(HeldBackObject, word_14) == 0x14, "HeldBackObject layout");
_Static_assert(offsetof(HeldBackObject, other) == 0x70, "HeldBackObject layout");
_Static_assert(offsetof(HeldBackObject, byte_86) == 0x86, "HeldBackObject layout");
_Static_assert(offsetof(HoldOther, byte_5c) == 0x5C, "HoldOther layout");

static bool nothing_holds_back(const HeldBackObject *o)
{
    return !o->byte_86 && !GUEST(const HoldOther, o->other)->byte_5c && !o->word_14;
}

/* thiscall, no arguments; eax = 0 or 1 */
void small_glue_nothing_holds_back(void)
{
    g_eax = nothing_holds_back(GUEST(const HeldBackObject, g_ecx));
    guest_return(0);
}

/* 0x000508F0: is bit 9 of the linked object's flags set (the word at +0x08 of the object at
 * +0x4C, as in linked_flag_bit1; no object counts as no flags), asked only once the float at
 * +0x80 is down to 0 or below? A NaN there, like a positive value, answers no. */
#define LINKED_FLAG_BIT9 0x200u

typedef struct {
    uint8_t  unknown_0x00[0x4C];
    uint32_t linked;             /* +0x4C  LinkedFlagWord *, may be 0 */
    uint8_t  unknown_0x50[0x30];
    float    remaining;          /* +0x80 */
} FlagAfterCountdown;
typedef struct { uint32_t unknown_0x00[2]; uint32_t flags; } LinkedFlagWord;       /* +0x08 */
_Static_assert(offsetof(FlagAfterCountdown, linked) == 0x4C, "FlagAfterCountdown layout");
_Static_assert(offsetof(FlagAfterCountdown, remaining) == 0x80, "FlagAfterCountdown layout");

static bool linked_flag_bit9_when_run_out(const FlagAfterCountdown *o)
{
    uint16_t compare = x87_compare(o->remaining, *GUEST(const float, GAME_FLOAT_0_VA));
    if ((compare & X87_C2) || !(compare & (X87_C0 | X87_C3)))
        return false;                    /* unordered, or above 0 */
    return o->linked && (GUEST(const LinkedFlagWord, o->linked)->flags & LINKED_FLAG_BIT9);
}

/* thiscall, no arguments; eax = 0 or 1 */
void small_glue_linked_flag_bit9_when_run_out(void)
{
    g_eax = linked_flag_bit9_when_run_out(GUEST(const FlagAfterCountdown, g_ecx));
    guest_return(0);
}

/* 0x000816A0: hand the linked successor to the empty routine: a tail
 * jump whose only visible effect is reading the link. */
#define NEXT_NOOP_816A0_VA 0x00029B30u
static void tail_next_noop(uint32_t self)
{
    const uint32_t slot = self + 0x138u;
    guest_tail_jump(NEXT_NOOP_816A0_VA, *GUEST(const uint32_t, slot));
}
void small_glue_tail_next_noop(void) { tail_next_noop(g_ecx); }
/* The routine writes nothing; the link slot it reads is declared so the
 * negative control has a byte to flip. */
int small_writes_tail_next_noop(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x138u, 4u);
}

/* 0x0012C5F0 / 0x0012C610: is a wrapped rigid body keyframed, is it fixed? Two neighbouring
 * virtual methods (+0x0C, +0x10) of the seven classes that wrap a body (vtables 0x002375F8,
 * 0x002377C8, 0x00237A10, 0x00237B20, 0x00237E38, 0x002380C0, 0x00238180). */
#define MOTION_TYPE_FIXED 7u
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t body; } BodyWrapper;   /* +0x20  BodyWithMotion * */
_Static_assert(offsetof(BodyWrapper, body) == 0x20, "BodyWrapper layout");

static bool wrapped_body_motion_is(const BodyWrapper *wrapper, uint32_t motion_type)
{
    const uint32_t motion = GUEST(const BodyWithMotion, wrapper->body)->motion;
    const uint32_t vtable = GUEST(const MotionObject, motion)->vtable;
    return guest_thiscall(GUEST(const MotionVtable, vtable)->type, motion, 0, NULL) == motion_type;
}

static bool wrapped_body_is_keyframed(const BodyWrapper *w) { return wrapped_body_motion_is(w, MOTION_TYPE_KEYFRAMED); }
static bool wrapped_body_is_fixed(const BodyWrapper *w) { return wrapped_body_motion_is(w, MOTION_TYPE_FIXED); }

/* thiscall, plain ret, no frame; the whole of eax is 1 or 0. They write nothing, as
 * body_saved_motion: the type method only returns a constant. */
void small_glue_wrapped_body_is_keyframed(void)
{
    g_eax = wrapped_body_is_keyframed(GUEST(const BodyWrapper, g_ecx)) ? 1u : 0u;
    guest_return(0);
}
void small_glue_wrapped_body_is_fixed(void)
{
    g_eax = wrapped_body_is_fixed(GUEST(const BodyWrapper, g_ecx)) ? 1u : 0u;
    guest_return(0);
}

/* 0x0007D3D0 (slot +0x44 of the 15 physics-body vtables): the body's attribute 2; what is kept
 * under it is not known. */
enum { BODY_ATTRIBUTE_2 = 2 };

static uint32_t body_attribute_2(uint32_t body_va)
{
    const uint32_t index = BODY_ATTRIBUTE_2;
    return guest_thiscall(physics_body_vtable(body_va)->attribute, body_va, 1, &index);
}

void small_glue_body_attribute_2(void) { g_eax = body_attribute_2(g_ecx); guest_return(0); }

/* 0x0007D3C0 (slot +0x40 of the same 15 vtables): set that attribute, with the body's own method
 * (0x0012AD60 in every class): checked with DAH_READABLE=trace. */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t attribute_set; } BodyAttributeVtable;   /* +0x38: (value, index) */
_Static_assert(offsetof(BodyAttributeVtable, attribute_set) == 0x38, "BodyAttributeVtable layout");

static void body_attribute_2_set(uint32_t body_va, uint32_t value)
{
    const uint32_t arguments[2] = { value, BODY_ATTRIBUTE_2 };
    const uint32_t vtable = GUEST(const PhysicsBodyHead, body_va)->vtable;
    guest_thiscall(GUEST(const BodyAttributeVtable, vtable)->attribute_set, body_va, 2, arguments);
}

void small_glue_body_attribute_2_set(void) { body_attribute_2_set(g_ecx, guest_arg(0)); guest_return(4); }

/* 0x0007D420 (slot +0x4C of one body class's vtable, 0x0022C7A0): put the body into the physics world or take it out
 * (0x00128F50, not readable yet: its first argument says which, it does not read the second). */
#define BODY_SET_ACTIVE_VA 0x00128F50u

static void body_set_active(uint32_t body_va, uint32_t active, uint32_t unread)
{
    const uint32_t arguments[2] = { active, unread };
    guest_thiscall(BODY_SET_ACTIVE_VA, body_va, 2, arguments);
}

/* a tail jump whose target pops the two arguments: ret 8; no result */
void small_glue_body_set_active(void)
{
    body_set_active(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

/* 0x0012C3E0: a body's position (slot +0x1C of the vtable 0x002377C8): that of its physics
 * object, less a fixed offset turned with the body when it has one. */
#define VEC3_TURN_VA 0x000D5D30u   /* registers: out, vector; (quaternion) */
#define VEC3_MINUS_VA 0x000D4820u  /* registers: out, a; (b): a - b */
typedef struct { float x, y, z; } SmallVec3;
typedef struct {
    uint32_t  vtable;            /* +0x00  OffsetBodyVtable * */
    uint8_t   unknown_0x04[0x0C];
    uint8_t   has_offset;        /* +0x10 */
    uint8_t   unknown_0x11[3];
    SmallVec3 offset;            /* +0x14 */
    uint32_t  physics;           /* +0x20  PhysicsObject * */
    uint8_t   unknown_0x24[0x14];
    float     orientation[4];    /* +0x38  what asking for the orientation fills in */
} OffsetBody;
typedef struct { uint8_t unknown_0x00[0x34]; uint32_t orientation; } OffsetBodyVtable;   /* +0x34: () -> quaternion */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t motion; } PhysicsObject;           /* +0x3C */
typedef struct { uint8_t unknown_0x00[0xB0]; SmallVec3 position; } PhysicsMotion;        /* +0xB0 */
_Static_assert(offsetof(OffsetBody, has_offset) == 0x10, "OffsetBody layout");
_Static_assert(offsetof(OffsetBody, offset) == 0x14, "OffsetBody layout");
_Static_assert(offsetof(OffsetBody, physics) == 0x20, "OffsetBody layout");
_Static_assert(offsetof(OffsetBody, orientation) == 0x38, "OffsetBody layout");
_Static_assert(offsetof(OffsetBodyVtable, orientation) == 0x34, "OffsetBodyVtable layout");
_Static_assert(offsetof(PhysicsObject, motion) == 0x3C, "PhysicsObject layout");
_Static_assert(offsetof(PhysicsMotion, position) == 0xB0, "PhysicsMotion layout");

static void offset_body_position(uint32_t body_va, uint32_t out_va, uint32_t turned_va)
{
    const OffsetBody *body = GUEST(const OffsetBody, body_va);
    const uint32_t motion = GUEST(const PhysicsObject, body->physics)->motion;
    *GUEST(SmallVec3, out_va) = GUEST(const PhysicsMotion, motion)->position;
    if (!body->has_offset)
        return;
    const uint32_t orientation =
        guest_thiscall(GUEST(const OffsetBodyVtable, body->vtable)->orientation, body_va, 0, NULL);
    guest_call(VEC3_TURN_VA, turned_va, body_va + (uint32_t)offsetof(OffsetBody, offset), 1, &orientation);
    guest_call(VEC3_MINUS_VA, out_va, out_va, 1, &turned_va);
}

/* thiscall (out), ret 4. The original's frame is 16-byte aligned: 0x18 bytes, two saved registers
 * below, the turned offset 0x14 above the last. The callers use the out argument; what the
 * original leaves in the result register is residue. */
void small_glue_offset_body_position(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    const uint32_t frame = ((entry - 4u) & ~15u) - 0x18u - 8u;
    g_esp = frame;
    offset_body_position(g_ecx, out, frame + 0x14u);
    g_esp = entry;
    guest_return(4);
}

/* the position, and with an offset the orientation that asking for it (0x0012CE10) stores */
int small_writes_offset_body_position(GuestRange *out, int max)
{
    const OffsetBody *body = GUEST(const OffsetBody, g_ecx);
    const int n = add_write_range(out, max, 0, guest_arg(0), sizeof(SmallVec3));
    return body->has_offset ? add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(OffsetBody, orientation),
                                              sizeof body->orientation) : n;
}

/* ------------------------------------------------ physics bodies and what wraps them
 *
 * A wrapper holds the body it moves (+0x18) and may hold a second one that stands in for it
 * (+0x1C). Its getters ask the body first and the second one, when there is one, after it: the
 * second answer replaces the first. */
#define BODY_ORIENTATION_PLAIN_VA   0x00132900u
#define BODY_ORIENTATION_MATRIX_VA  0x00128CE0u
#define BODY_ORIENTATION_AIMED_VA   0x001239F0u
#define BODY_ORIENTATION_COPIED_VA  0x0012C480u

typedef struct {
    uint8_t  unknown_0x00[0x0C];
    uint32_t is_keyframed;       /* +0x0C  () -> al */
    uint8_t  unknown_0x10[0x0C];
    uint32_t position;           /* +0x1C  (out: three floats) */
    uint8_t  unknown_0x20[0x10];
    uint32_t orientation;        /* +0x30  (out: a quaternion) */
    uint32_t orientation_kept;   /* +0x34  () -> the quaternion the body keeps, brought up to date */
    uint8_t  unknown_0x38[0x24];
    uint32_t set_filter;         /* +0x5C  (filter word) */
    uint8_t  unknown_0x60[0x20];
    uint32_t filter;             /* +0x80  () -> filter word */
} WrappedBodyVtable;
_Static_assert(offsetof(WrappedBodyVtable, is_keyframed) == 0x0C, "WrappedBodyVtable layout");
_Static_assert(offsetof(WrappedBodyVtable, position) == 0x1C, "WrappedBodyVtable layout");
_Static_assert(offsetof(WrappedBodyVtable, orientation) == 0x30, "WrappedBodyVtable layout");
_Static_assert(offsetof(WrappedBodyVtable, set_filter) == 0x5C, "WrappedBodyVtable layout");
_Static_assert(offsetof(WrappedBodyVtable, filter) == 0x80, "WrappedBodyVtable layout");

typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t body;               /* +0x18 */
    uint32_t second;             /* +0x1C  0 when there is none */
} BodyPair;
_Static_assert(offsetof(BodyPair, second) == 0x1C, "BodyPair layout");

static const WrappedBodyVtable *wrapped_body_vtable(uint32_t body_va)
{
    return GUEST(const WrappedBodyVtable, GUEST(const PhysicsBodyHead, body_va)->vtable);
}

/* 0x00124980 (slot +0x4C of the vtables 0x00235CA8 and 0x002371E0): where the body is. */
static void body_pair_position(const BodyPair *pair, uint32_t out)
{
    guest_thiscall(wrapped_body_vtable(pair->body)->position, pair->body, 1, &out);
    if (pair->second)
        guest_thiscall(wrapped_body_vtable(pair->second)->position, pair->second, 1, &out);
}

/* 0x001249E0 (slot +0x54 of the same): which way it is turned. */
static void body_pair_orientation(const BodyPair *pair, uint32_t out)
{
    guest_thiscall(wrapped_body_vtable(pair->body)->orientation, pair->body, 1, &out);
    if (pair->second)
        guest_thiscall(wrapped_body_vtable(pair->second)->orientation, pair->second, 1, &out);
}

/* Both: thiscall (out); ret 4; two saved registers; no caller of the slot reads a result. */
void small_glue_body_pair_position(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    g_esp = entry - 8u;
    body_pair_position(GUEST(const BodyPair, g_ecx), out);
    g_esp = entry;
    guest_return(4);
}

void small_glue_body_pair_orientation(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    g_esp = entry - 8u;
    body_pair_orientation(GUEST(const BodyPair, g_ecx), out);
    g_esp = entry;
    guest_return(4);
}

/* what a body's position method writes besides the output: the orientation it keeps, in the two
 * classes that turn an offset by it (see small_writes_forward_to_held) */
static int body_position_kept_ranges(GuestRange *out, int max, int n, uint32_t body)
{
    switch (wrapped_body_vtable(body)->position) {
    case BODY_POSITION_PLAIN_VA: case BODY_POSITION_COPIED_VA:
        return n;
    case BODY_POSITION_OFFSET_VA:
        return add_write_range(out, max, n, body + (uint32_t)offsetof(OrientedBody34, orientation), sizeof(float) * 4);
    case BODY_POSITION_OFFSET_2_VA:
        return add_write_range(out, max, n, body + (uint32_t)offsetof(OrientedBody38, orientation), sizeof(float) * 4);
    default:
        return -1;
    }
}

int small_writes_body_pair_position(GuestRange *out, int max)
{
    const BodyPair *pair = GUEST(const BodyPair, g_ecx);
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(float) * 3);
    n = body_position_kept_ranges(out, max, n, pair->body);
    return pair->second ? body_position_kept_ranges(out, max, n, pair->second) : n;
}

/* the four orientation methods there are write the quaternion and nothing else */
static bool body_orientation_is_known(uint32_t body)
{
    const uint32_t method = wrapped_body_vtable(body)->orientation;
    return method == BODY_ORIENTATION_PLAIN_VA || method == BODY_ORIENTATION_MATRIX_VA
           || method == BODY_ORIENTATION_AIMED_VA || method == BODY_ORIENTATION_COPIED_VA;
}

int small_writes_body_pair_orientation(GuestRange *out, int max)
{
    const BodyPair *pair = GUEST(const BodyPair, g_ecx);
    if (!body_orientation_is_known(pair->body) || (pair->second && !body_orientation_is_known(pair->second)))
        return -1;
    return add_write_range(out, max, 0, guest_arg(0), sizeof(float) * 4);
}

/* 0x00135650 (slot +0x54 of 0x00237FA8, a thing of one body): the same of its body. */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t body; } OneBodyThing;           /* +0x18 */
_Static_assert(offsetof(OneBodyThing, body) == 0x18, "OneBodyThing layout");

static void one_body_orientation(const OneBodyThing *thing, uint32_t out)
{
    guest_thiscall(wrapped_body_vtable(thing->body)->orientation, thing->body, 1, &out);
}

/* a tail jump: (out), ret 4; no caller of the slot reads a result */
void small_glue_one_body_orientation(void)
{
    one_body_orientation(GUEST(const OneBodyThing, g_ecx), guest_arg(0));
    guest_return(4);
}

int small_writes_one_body_orientation(GuestRange *out, int max)
{
    if (!body_orientation_is_known(GUEST(const OneBodyThing, g_ecx)->body))
        return -1;
    return add_write_range(out, max, 0, guest_arg(0), sizeof(float) * 4);
}

/* 0x0012B810 (slot +0x94 of the character proxy 0x002376E8): a vector that this class always gives as zero. */
#define PROXY_ZERO_VECTOR_VA 0x00278BECu         /* three floats */

static void proxy_zero_vector(uint32_t *out)
{
    memcpy(out, GUEST(const uint32_t, PROXY_ZERO_VECTOR_VA), 3 * sizeof(uint32_t));
}

/* thiscall (out); ret 4; eax = out */
void small_glue_proxy_zero_vector(void)
{
    const uint32_t out = guest_arg(0);
    proxy_zero_vector(GUEST(uint32_t, out));
    g_eax = out;
    guest_return(4);
}

/* 0x001327F0 (slot +0x1C of six of the body classes): the body's position: its motion's when it
 * has a rigid body, else the one it keeps. A body set off from its shape takes the offset, turned
 * by its orientation, away again: position - rotate(offset, orientation). */
#define VEC3_ROTATE_BY_QUAT_1327F0_VA 0x000D5D30u    /* registers: out, v; (quaternion) */
#define VEC3_SUB_1327F0_VA            0x000D4820u    /* registers: out, a; (b): out = a - b */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x0C];
    uint8_t  has_offset;         /* +0x10 */
    uint8_t  unknown_0x11[3];
    float    offset[3];          /* +0x14 */
    uint32_t rigid;              /* +0x20  BodyWithMotion *, 0 when it is not in the world */
    uint32_t unknown_0x24;
    float    position[3];        /* +0x28 */
} KeptOffsetBody;
_Static_assert(offsetof(KeptOffsetBody, offset) == 0x14, "KeptOffsetBody layout");
_Static_assert(offsetof(KeptOffsetBody, rigid) == 0x20, "KeptOffsetBody layout");
_Static_assert(offsetof(KeptOffsetBody, position) == 0x28, "KeptOffsetBody layout");
typedef struct { uint8_t unknown_0x00[0xB0]; float position[4]; } MotionPlace;       /* +0xB0 */
_Static_assert(offsetof(MotionPlace, position) == 0xB0, "MotionPlace layout");

/* `turned_va`: room for the turned offset */
static void kept_body_position(uint32_t body_va, uint32_t out, uint32_t turned_va)
{
    const KeptOffsetBody *body = GUEST(const KeptOffsetBody, body_va);
    if (body->rigid) {
        const uint32_t motion = GUEST(const BodyWithMotion, body->rigid)->motion;
        memcpy(GUEST(float, out), GUEST(const MotionPlace, motion)->position, sizeof(float) * 3);
    } else {
        memcpy(GUEST(float, out), body->position, sizeof(float) * 3);
    }
    if (!body->has_offset)
        return;
    const uint32_t offset_va = body_va + (uint32_t)offsetof(KeptOffsetBody, offset);
    const uint32_t turn = guest_thiscall(wrapped_body_vtable(body_va)->orientation_kept, body_va, 0, NULL);
    guest_call(VEC3_ROTATE_BY_QUAT_1327F0_VA, turned_va, offset_va, 1, &turn);
    guest_call(VEC3_SUB_1327F0_VA, out, out, 1, &turned_va);
}

/* thiscall (out); ret 4; no caller of the slot reads a result. The 16-byte aligned frame is 0x18
 * bytes and two saved registers; the turned offset is 0x10 bytes into it. */
void small_glue_kept_body_position(void)
{
    const uint32_t entry = g_esp, frame = ((entry - 4u) & ~15u) - 0x20u;
    const uint32_t body = g_ecx, out = guest_arg(0);
    g_esp = frame;
    kept_body_position(body, out, frame + 0x10u);
    g_esp = entry;
    guest_return(4);
}

/* the position, and the orientation the classes with this method keep at +0x34 (0x00133220) */
int small_writes_kept_body_position(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, guest_arg(0), sizeof(float) * 3);
    return add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(OrientedBody34, orientation), sizeof(float) * 4);
}

/* 0x0012AB50 (slot +0x60 of the 15 physics-body vtables): put the body in a collision group: the
 * group's number goes above the low 11 bits of its filter word, which stay. */
enum { FILTER_GROUP_SHIFT = 11, FILTER_BELOW_GROUP = (1 << FILTER_GROUP_SHIFT) - 1 };

static void body_set_collision_group(uint32_t body, uint32_t group)
{
    const uint32_t old = guest_thiscall(wrapped_body_vtable(body)->filter, body, 0, NULL);
    const uint32_t filter = (old & FILTER_BELOW_GROUP) | (group << FILTER_GROUP_SHIFT);
    guest_thiscall(wrapped_body_vtable(body)->set_filter, body, 1, &filter);
}

/* thiscall (group); ret 4; one saved register; no caller of the slot reads a result */
void small_glue_body_set_collision_group(void)
{
    const uint32_t entry = g_esp, group = guest_arg(0);
    g_esp = entry - 4u;
    body_set_collision_group(g_ecx, group);
    g_esp = entry;
    guest_return(4);
}

/* The routines below, and the one above, change a body in the simulation: that wakes other bodies
 * and calls listeners, which nothing here bounds. Always declined, checked with
 * DAH_READABLE=trace instead. */
int small_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x00135600, 0x00135630 (slots +0x48 and +0x50 of the character proxy vtable 0x00237FA8): place
 * or turn the body the proxy holds, unless something at +0x34 is in charge of it. The second
 * argument's low byte is passed on: it chooses between a jump and a move over time. */
#define HELD_BODY_PLACE_VA 0x0012C9E0u
#define HELD_BODY_TURN_VA  0x0012CC50u
typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t body;               /* +0x18 */
    uint8_t  unknown_0x1C[0x18];
    uint32_t in_charge;          /* +0x34  not 0: what moves the body instead */
} LedProxy;
_Static_assert(offsetof(LedProxy, body) == 0x18, "LedProxy layout");
_Static_assert(offsetof(LedProxy, in_charge) == 0x34, "LedProxy layout");

static void led_proxy_pass_on(const LedProxy *proxy, uint32_t method, uint32_t value, uint32_t at_once)
{
    const uint32_t args[2] = { value, at_once };
    if (!proxy->in_charge)
        guest_thiscall(method, proxy->body, 2, args);
}

static void led_proxy_place(const LedProxy *p, uint32_t position, uint32_t at_once)
{
    led_proxy_pass_on(p, HELD_BODY_PLACE_VA, position, at_once);
}

static void led_proxy_turn(const LedProxy *p, uint32_t orientation, uint32_t at_once)
{
    led_proxy_pass_on(p, HELD_BODY_TURN_VA, orientation, at_once);
}

/* thiscall, two arguments; tail jumps whose targets pop them and store into neither: ret 8; no
 * caller of the slots reads a result */
void small_glue_led_proxy_place(void)
{
    led_proxy_place(GUEST(const LedProxy, g_ecx), guest_arg(0), guest_arg(1));
    guest_return(8);
}

void small_glue_led_proxy_turn(void)
{
    led_proxy_turn(GUEST(const LedProxy, g_ecx), guest_arg(0), guest_arg(1));
    guest_return(8);
}

/* 0x001250C0 (slot +0x98 of 0x00235CA8 and 0x002371E0): push the body with an impulse. A body that
 * is not in the simulation (its word at +0x04 is 0) is left alone. */
#define BODY_PUSH_VA 0x0012D0D0u                     /* thiscall (impulse: three floats) */
typedef struct { uint32_t vtable, simulated; } SimulatedBody;                        /* +0x04 */

static void body_pair_push(const BodyPair *pair, uint32_t impulse)
{
    if (GUEST(const SimulatedBody, pair->body)->simulated)
        guest_thiscall(BODY_PUSH_VA, pair->body, 1, &impulse);
}

/* thiscall (impulse); a tail jump whose target pops the argument: ret 4; no result */
void small_glue_body_pair_push(void)
{
    body_pair_push(GUEST(const BodyPair, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x001355F0 (slot +0x6C of 0x00237FA8) and 0x00124930 (the same slot of 0x00235CA8 and
 * 0x002371E0): is the body moved by the simulation, rather than keyframed? The second says no for
 * a body that is not in the simulation. */
static bool held_body_is_free(uint32_t body)
{
    return (guest_thiscall(wrapped_body_vtable(body)->is_keyframed, body, 0, NULL) & 0xFFu) == 0;
}

static bool led_proxy_body_is_free(const LedProxy *proxy) { return held_body_is_free(proxy->body); }

static bool body_pair_is_free(const BodyPair *pair)
{
    return GUEST(const SimulatedBody, pair->body)->simulated && held_body_is_free(pair->body);
}

/* Both: thiscall; plain ret. The whole of eax is 1 or 0 after the question; without it only al is
 * cleared and the rest is still the body's address. They write nothing. */
void small_glue_led_proxy_body_is_free(void)
{
    g_eax = led_proxy_body_is_free(GUEST(const LedProxy, g_ecx)) ? 1u : 0u;
    guest_return(0);
}

void small_glue_body_pair_is_free(void)
{
    const uint32_t body = GUEST(const BodyPair, g_ecx)->body;
    const uint32_t residue = GUEST(const SimulatedBody, body)->simulated ? 0u : body & ~0xFFu;
    g_eax = residue | (body_pair_is_free(GUEST(const BodyPair, g_ecx)) ? 1u : 0u);
    guest_return(0);
}

/* 0x0012BA20, 0x0012BA80: where a character stands: the point under its body, not the middle of
 * it. The body's place is asked for and set through the body's own methods; its middle is `lift`
 * + `half_height` above the feet, z being up. */
#define NO_FLOOR_VA             0x00227D24u          /* -FLT_MAX */
#define FRAME_SECONDS_VA        0x00132140u          /* () -> seconds of this frame, on the x87 */
#define VEC3_SUBTRACT_VA        0x000D4820u          /* registers: out, a; (b): out = a - b */
#define VEC3_TIMES_VA           0x000D4A10u          /* registers: out, v; (float) */
typedef struct { float x, y, z; } StandPoint;
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x14];
    uint32_t body;               /* +0x18  StandingBody * */
    uint8_t  unknown_0x1C[0x50];
    float    lift;               /* +0x6C */
    uint8_t  unknown_0x70[0x44];
    float    floor_height;       /* +0xB4  of the floor last seen, or -FLT_MAX */
} CharacterProxy;
_Static_assert(offsetof(CharacterProxy, body) == 0x18, "CharacterProxy layout");
_Static_assert(offsetof(CharacterProxy, lift) == 0x6C, "CharacterProxy layout");
_Static_assert(offsetof(CharacterProxy, floor_height) == 0xB4, "CharacterProxy layout");
typedef struct { uint8_t unknown_0x00[0x5C]; float half_height; } StandingBody;            /* +0x5C */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t set_position, position; } StandingBodyVtable;  /* +0x18, +0x1C */
typedef struct { uint8_t unknown_0x00[0x90]; uint32_t set_velocity; } CharacterProxyVtable;          /* +0x90 */
_Static_assert(offsetof(StandingBody, half_height) == 0x5C, "StandingBody layout");
_Static_assert(offsetof(StandingBodyVtable, position) == 0x1C, "StandingBodyVtable layout");
_Static_assert(offsetof(CharacterProxyVtable, set_velocity) == 0x90, "CharacterProxyVtable layout");

static float character_middle_above_feet(const CharacterProxy *proxy)
{
    return proxy->lift + GUEST(const StandingBody, proxy->body)->half_height;
}

/* The body's place with the height of the floor, when one was seen, else let down to the feet:
 *     z = z - (lift + half_height) */
static void character_feet(const CharacterProxy *proxy, uint32_t out)
{
    StandPoint *point = GUEST(StandPoint, out);
    guest_thiscall(wrapped_body_vtable(proxy->body)->position, proxy->body, 1, &out);
    if (proxy->floor_height == *GUEST(const float, NO_FLOOR_VA))
        point->z = point->z - character_middle_above_feet(proxy);
    else
        memcpy(&point->z, &proxy->floor_height, sizeof point->z);
}

/* thiscall (out); ret 4; two saved registers; neither caller reads a result */
void small_glue_character_feet(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    g_esp = entry - 8u;
    character_feet(GUEST(const CharacterProxy, g_ecx), out);
    g_esp = entry;
    guest_return(4);
}

int small_writes_character_feet(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(0), sizeof(StandPoint));
    return body_position_kept_ranges(out, max, n, GUEST(const CharacterProxy, g_ecx)->body);
}

/* Put the feet at a point: at once, or by the velocity that takes the body there in one frame,
 *     velocity = (point + up * (lift + half_height) - body's place) * (1 / frame seconds)
 * `feet_va` is the caller's copy of the point, whose height is raised in place; `velocity_va` and
 * `place_va` are room for two vectors and `rate_va` for a float. */
static void character_put_feet(uint32_t proxy_va, uint32_t feet_va, bool at_once, uint32_t velocity_va,
                               uint32_t place_va, uint32_t rate_va)
{
    const CharacterProxy *proxy = GUEST(const CharacterProxy, proxy_va);
    StandPoint *feet = GUEST(StandPoint, feet_va);
    const StandingBodyVtable *methods = GUEST(const StandingBodyVtable, GUEST_U32(proxy->body));
    feet->z = character_middle_above_feet(proxy) + feet->z;
    if (at_once) {
        guest_thiscall(methods->set_position, proxy->body, 1, &feet_va);
        return;
    }
    *GUEST(StandPoint, velocity_va) = *feet;
    guest_thiscall(methods->position, proxy->body, 1, &place_va);
    guest_call(VEC3_SUBTRACT_VA, velocity_va, velocity_va, 1, &place_va);
    *GUEST(float, rate_va) = (float)x87_div(1.0, guest_call_float(FRAME_SECONDS_VA));
    guest_call(VEC3_TIMES_VA, velocity_va, velocity_va, 1, GUEST(const uint32_t, rate_va));
    guest_thiscall(GUEST(const CharacterProxyVtable, proxy->vtable)->set_velocity, proxy_va, 1, &velocity_va);
}

/* thiscall (x, y, z, a dword whose low byte says at once); ret 16; the frame is two vectors and one
 * saved register, and the rate goes into the last argument's slot; no caller reads a result.
 * Moving the body reaches the whole simulation: declined, checked with trace. */
void small_glue_character_put_feet(void)
{
    const uint32_t entry = g_esp, vector = (uint32_t)sizeof(StandPoint);
    const bool at_once = (guest_arg(3) & 0xFFu) != 0;
    g_esp = entry - 2u * vector - 4u;
    character_put_feet(g_ecx, entry + 4u, at_once, entry - 2u * vector, entry - vector, entry + 16u);
    g_esp = entry;
    guest_return(16);
}

/* 0x001198C0: a class's message handler that adds nothing of its own: the base class's
 * (0x0010B4C0, not readable yet) takes the message. */
#define BASE_TAKE_MESSAGE_VA 0x0010B4C0u     /* thiscall (message) */

static void base_take_message(uint32_t self, uint32_t message)
{
    guest_thiscall(BASE_TAKE_MESSAGE_VA, self, 1, &message);
}

/* thiscall (message); ret 4, by the target of the tail jump. No caller found reads a result. What a
 * message does is not bounded: declined, checked with trace. */
void small_glue_base_take_message(void)
{
    base_take_message(g_ecx, guest_arg(0));
    guest_return(4);
}

/* The routines below are methods of the pair of bodies (BodyPair, above) and of the physics bodies
 * themselves. The first body of a pair is left alone while it is not in the simulation. */
#define BODY_SET_KEYFRAMED_VA 0x00132710u        /* thiscall (yes): a byte */
typedef struct {
    uint8_t  unknown_0x00[0x38];
    uint32_t note_value;         /* +0x38  (value, key) */
    uint8_t  unknown_0x3C[0x10];
    uint32_t set_in_world;       /* +0x4C  (yes, x) */
    uint8_t  unknown_0x50[0x18];
    uint32_t set_layer;          /* +0x68  (id) */
    uint8_t  unknown_0x6C[0x20];
    uint32_t create;             /* +0x8C  (shape, five more) */
    uint8_t  unknown_0x90[0x10];
    uint32_t shape;              /* +0xA0  () -> its shape */
} BodySetupVtable;
_Static_assert(offsetof(BodySetupVtable, note_value) == 0x38, "BodySetupVtable layout");
_Static_assert(offsetof(BodySetupVtable, set_in_world) == 0x4C, "BodySetupVtable layout");
_Static_assert(offsetof(BodySetupVtable, set_layer) == 0x68, "BodySetupVtable layout");
_Static_assert(offsetof(BodySetupVtable, create) == 0x8C, "BodySetupVtable layout");
_Static_assert(offsetof(BodySetupVtable, shape) == 0xA0, "BodySetupVtable layout");

static const BodySetupVtable *body_setup_vtable(uint32_t body_va)
{
    return GUEST(const BodySetupVtable, GUEST(const PhysicsBodyHead, body_va)->vtable);
}

static bool pair_first_simulated(const BodyPair *pair) { return GUEST(const SimulatedBody, pair->body)->simulated != 0; }

/* 0x00124F40 (slot +0x40 of 0x00235CA8 and 0x002371E0): put both bodies into the world, or take them out.
 * Returns what the second body's method leaves, 0 without a second one. */
static uint32_t body_set_in_world(uint32_t body_va, uint32_t yes)
{
    const uint32_t args[2] = { yes, 0 };
    return guest_thiscall(body_setup_vtable(body_va)->set_in_world, body_va, 2, args);
}

static uint32_t body_pair_set_in_world(const BodyPair *pair, uint32_t yes)
{
    if (pair_first_simulated(pair))
        body_set_in_world(pair->body, yes);
    return pair->second ? body_set_in_world(pair->second, yes) : 0;
}

/* thiscall (yes, a second one that is not read); ret 8; two saved registers */
void small_glue_body_pair_set_in_world(void)
{
    const uint32_t entry = g_esp, yes = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = body_pair_set_in_world(GUEST(const BodyPair, g_ecx), yes);
    g_esp = entry;
    guest_return(8);
}

/* 0x00124AE0 (slot +0x18 of the same): note whose bodies they are (the value under key 1) and put both in
 * the collision layer an id stands for. */
#define BODY_VALUE_OWNER 1u

static uint32_t body_set_owner_and_layer(const uint32_t *body_slot, uint32_t owner, uint32_t layer_id)
{
    const uint32_t note[2] = { owner, BODY_VALUE_OWNER };
    guest_thiscall(body_setup_vtable(*body_slot)->note_value, *body_slot, 2, note);
    return guest_thiscall(body_setup_vtable(*body_slot)->set_layer, *body_slot, 1, &layer_id);
}

static uint32_t body_pair_set_owner_and_layer(const BodyPair *pair, uint32_t owner, uint32_t layer_id)
{
    if (pair_first_simulated(pair))
        body_set_owner_and_layer(&pair->body, owner, layer_id);
    return pair->second ? body_set_owner_and_layer(&pair->second, owner, layer_id) : 0;
}

/* thiscall (owner, layer id); ret 8; three saved registers; eax as above */
void small_glue_body_pair_set_owner_and_layer(void)
{
    const uint32_t entry = g_esp, owner = guest_arg(0), layer_id = guest_arg(1);
    g_esp = entry - 0x0Cu;
    g_eax = body_pair_set_owner_and_layer(GUEST(const BodyPair, g_ecx), owner, layer_id);
    g_esp = entry;
    guest_return(8);
}

/* 0x00124910 (slot +0x68 of the same): have the first body moved by the simulation, or keyframed.
 * `argument` (its low byte: free or not) is given the word handed on, whose upper bytes are left from the
 * body's word at +0x04. */
static uint32_t body_pair_set_free(const BodyPair *pair, uint32_t *argument)
{
    const uint32_t simulated = GUEST(const SimulatedBody, pair->body)->simulated;
    if (!simulated)
        return 0;
    *argument = (simulated & ~0xFFu) | ((*argument & 0xFFu) == 0 ? 1u : 0u);
    return guest_thiscall(BODY_SET_KEYFRAMED_VA, pair->body, 1, argument);
}

/* thiscall (a dword whose low byte counts); a tail jump whose target pops the argument: ret 4 */
void small_glue_body_pair_set_free(void)
{
    g_eax = body_pair_set_free(GUEST(const BodyPair, g_ecx), GUEST(uint32_t, g_esp + 4u));
    guest_return(4);
}

/* 0x0012AB10 (slot +0x68 of the 15 physics-body vtables): put the body in the collision layer an id stands
 * for: the layer's number is the low five bits of its filter word, and the rest stays. */
#define PHYSICS_LAYERS_VA  0x00132050u           /* () -> the table of layers */
#define LAYER_NUMBER_VA    0x001361F0u           /* thiscall (id) -> number */
enum { FILTER_LAYER_BITS = 0x1F };

static uint32_t body_set_layer(uint32_t body, uint32_t id)
{
    const uint32_t old = guest_thiscall(wrapped_body_vtable(body)->filter, body, 0, NULL);
    const uint32_t layers = guest_thiscall(PHYSICS_LAYERS_VA, id, 0, NULL);
    const uint32_t layer = guest_thiscall(LAYER_NUMBER_VA, layers, 1, &id);
    const uint32_t filter = (old & ~(uint32_t)FILTER_LAYER_BITS) | (layer & FILTER_LAYER_BITS);
    return guest_thiscall(wrapped_body_vtable(body)->set_filter, body, 1, &filter);
}

/* thiscall (id); ret 4; two saved registers; eax is what the last method leaves. The id is on the stack
 * already when the table is asked for. */
void small_glue_body_set_layer(void)
{
    const uint32_t entry = g_esp, id = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = body_set_layer(g_ecx, id);
    g_esp = entry;
    guest_return(4);
}

/* 0x00132530 (slot +0x98 of the physics-body vtables that build their own shape): create the body with
 * that shape. The five values are handed on as they are: what 0x00108260 gives here are 2, a layer's id, a
 * word of the resource, 1.0 and 0. */
typedef struct { uint32_t value[5]; } BodyCreateValues;

static uint32_t body_create_with_own_shape(uint32_t body, const BodyCreateValues *v)
{
    const uint32_t shape = guest_thiscall(body_setup_vtable(body)->shape, body, 0, NULL);
    const uint32_t args[6] = { shape, v->value[0], v->value[1], v->value[2], v->value[3], v->value[4] };
    return guest_thiscall(body_setup_vtable(body)->create, body, 6, args);
}

/* thiscall, five arguments, ret 0x14; one saved register; eax is what the last method leaves */
void small_glue_body_create_with_own_shape(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = body_create_with_own_shape(g_ecx, GUEST(const BodyCreateValues, entry + 4u));
    g_esp = entry;
    guest_return((uint32_t)sizeof(BodyCreateValues));
}

/* 0x000B9250, 0x000B9210 (slots +0x24 and +0x20 of the vtable 0x0023109C): a class description: how many
 * members a class has with those it inherits, and the i-th of them, the inherited ones first. */
typedef struct { uint32_t word[4]; } ClassMember;
typedef struct {
    uint32_t vtable;             /* +0x00  ClassDescriptionVtable * */
    uint8_t  unknown_0x04[8];
    uint32_t parent;             /* +0x0C  ClassDescription *, or 0 */
    uint8_t  unknown_0x10[0x10];
    uint32_t members;            /* +0x20  ClassMember[] */
    int32_t  member_count;       /* +0x24  its own */
} ClassDescription;
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t member_at, count_members; } ClassDescriptionVtable; /* (i); () */
_Static_assert(sizeof(ClassMember) == 16, "ClassMember size");
_Static_assert(offsetof(ClassDescription, parent) == 0x0C, "ClassDescription layout");
_Static_assert(offsetof(ClassDescription, members) == 0x20, "ClassDescription layout");
_Static_assert(offsetof(ClassDescriptionVtable, count_members) == 0x24, "ClassDescriptionVtable layout");

static const ClassDescriptionVtable *class_description_vtable(uint32_t class_va)
{
    return GUEST(const ClassDescriptionVtable, GUEST(const ClassDescription, class_va)->vtable);
}

static int32_t class_inherited_members(const ClassDescription *c)
{
    return c->parent ? (int32_t)guest_thiscall(class_description_vtable(c->parent)->count_members, c->parent, 0, NULL) : 0;
}

static int32_t class_count_members(const ClassDescription *c) { return class_inherited_members(c) + c->member_count; }

static uint32_t class_member_at(const ClassDescription *c, int32_t index)
{
    const int32_t inherited = class_inherited_members(c);
    const uint32_t wanted = (uint32_t)index;
    if (index < inherited)
        return guest_thiscall(class_description_vtable(c->parent)->member_at, c->parent, 1, &wanted);
    return c->members + (uint32_t)(index - inherited) * (uint32_t)sizeof(ClassMember);
}

/* Both: thiscall; one saved register; they write nothing, nor do the parent's. */
void small_glue_class_count_members(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = (uint32_t)class_count_members(GUEST(const ClassDescription, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* (index); ret 4. The parent is asked by a tail jump, with the index put back into the argument's slot as
 * it was. */
void small_glue_class_member_at(void)
{
    const uint32_t entry = g_esp, index = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = class_member_at(GUEST(const ClassDescription, g_ecx), (int32_t)index);
    g_esp = entry;
    guest_return(4);
}

/* 0x000B9280, 0x000B92A0: the two functions a class description may have for its objects, found through its table at
 * +0x10: the first answers something about an object (0 without the function), the other does something to it. */
typedef struct { uint32_t answer, unknown_0x04, act; } ClassObjectFunctions;         /* cdecl (object), or 0 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t functions; } ClassWithFunctions;       /* or 0 */
_Static_assert(offsetof(ClassWithFunctions, functions) == 0x10, "ClassWithFunctions layout");
_Static_assert(offsetof(ClassObjectFunctions, act) == 8, "ClassObjectFunctions layout");

static uint32_t class_object_answer(const ClassWithFunctions *c, uint32_t object)
{
    const uint32_t function = c->functions ? GUEST(const ClassObjectFunctions, c->functions)->answer : 0;
    return function ? guest_thiscall(function, object, 1, &object) : 0;
}

static void class_object_act(const ClassWithFunctions *c, uint32_t object)
{
    const uint32_t function = c->functions ? GUEST(const ClassObjectFunctions, c->functions)->act : 0;
    if (function)
        guest_thiscall(function, object, 1, &object);
}

/* Both: thiscall (object), ret 4. The function is whatever the class has: small_writes_decline. */
void small_glue_class_object_answer(void)
{
    g_eax = class_object_answer(GUEST(const ClassWithFunctions, g_ecx), guest_arg(0));
    guest_return(4);
}

/* no caller reads a result */
void small_glue_class_object_act(void)
{
    class_object_act(GUEST(const ClassWithFunctions, g_ecx), guest_arg(0));
    guest_return(4);
}


/* ---- the title object's and the blocks' small methods ---- */

/* 0x000D9B10: construct the object in the storage at [0x00250B00] (globals.c reads its flags and byte
 * setting), if there is any. */
#define STORAGE_250B00_VA    0x00250B00u
#define CONSTRUCT_233910_VA  0x000D9A90u     /* thiscall (); not readable yet */

static void object_250b00_create(void)
{
    const uint32_t storage = GUEST_U32(STORAGE_250B00_VA);
    if (storage)
        guest_thiscall(CONSTRUCT_233910_VA, storage, 0, NULL);
}

/* no arguments; plain ret (a tail jump); its one caller (0x000D8430) uses no result. It joins a list and
 * signals an event of the system's: small_writes_decline. */
void small_glue_object_250b00_create(void)
{
    object_250b00_create();
    guest_return(0);
}

/* 0x000D9C20: the console's language, a number from 1 (English when the setting makes no sense). */
#define CONSOLE_LANGUAGE_VA  0x00142E8Cu     /* the Xbox library's XGetLanguage */

static uint32_t console_language(void) { return guest_call(CONSOLE_LANGUAGE_VA, 0, 0, 0, NULL); }

void small_glue_console_language(void)       /* no arguments; plain ret (a tail jump) */
{
    g_eax = console_language();
    guest_return(0);
}

/* The title's own object, which the holder at [0x00250B6C] has at +0x24 (vtable 0x0022B510, on top of
 * 0x00233B18 and 0x00233A40); resources.h knows it as the ResourceManager. */
#define TITLE_OBJECT_GET_VA  0x000DAAF0u     /* () */
#define TITLE_ANSWERS_NO_VA  0x000E19B0u     /* the method +0x24 of all three classes: 0 */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t ask;                /* +0x24  (what) */
    uint8_t  unknown_0x28[0x08];
    uint32_t stage_begin;        /* +0x30  (stage: a CRC, 0) */
    uint8_t  unknown_0x34[0x0C];
    uint32_t run;                /* +0x40  (); 0x000DB610 */
} TitleMethods;
_Static_assert(offsetof(TitleMethods, stage_begin) == 0x30, "TitleMethods layout");
_Static_assert(offsetof(TitleMethods, run) == 0x40, "TitleMethods layout");

static const TitleMethods *title_methods(uint32_t title_va) { return GUEST(const TitleMethods, GUEST_U32(title_va)); }

/* 0x000DAAE0: run the title. Its method starts everything up and then loops for ever: this does not
 * return in the game. */
static void title_run(void)
{
    const uint32_t title = GUEST(const Global250B6C, GUEST_U32(GLOBAL_250B6C_VA))->field_0x24;
    guest_thiscall(title_methods(title)->run, title, 0, NULL);
}

/* no arguments; plain ret (a tail jump; its caller 0x0006B790 pushes none); no result.
 * small_writes_decline. */
void small_glue_title_run(void)
{
    title_run();
    guest_return(0);
}

/* 0x000E5850: ask the title object about what an object keeps at +0x04. The game's answers 0 to
 * everything. */
typedef struct { uint32_t unknown_0x00, subject; } AskedAbout;                             /* +0x04 */

static uint32_t title_ask_about(const AskedAbout *object)
{
    const uint32_t title = guest_call(TITLE_OBJECT_GET_VA, 0, 0, 0, NULL);
    return guest_thiscall(title_methods(title)->ask, title, 1, &object->subject);
}

/* thiscall; plain ret; one saved register; the result is the method's (0x0010A3E0 uses it) */
void small_glue_title_ask_about(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = title_ask_about(GUEST(const AskedAbout, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* The game's method stores nothing; another would be declined. */
int small_writes_title_ask_about(GuestRange *out, int max)
{
    const uint32_t title = GUEST(const Global250B6C, GUEST_U32(GLOBAL_250B6C_VA))->field_0x24;
    (void)out; (void)max;
    return title_methods(title)->ask == TITLE_ANSWERS_NO_VA ? 0 : -1;
}

/* 0x000DAB80 (slot +0x2C of the title object's vtables): destroy and free the object kept at +0x18. */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t owned; } OwnerAt18;                  /* +0x18 */
typedef struct { uint32_t destroy; } OwnedAt18Class;                                      /* +0x00  (flags) */

static void owned_at_18_delete(OwnerAt18 *owner)
{
    const uint32_t owned = owner->owned, destroy_and_free = 1;
    if (owned)
        guest_thiscall(GUEST(const OwnedAt18Class, GUEST_U32(owned))->destroy, owned, 1, &destroy_and_free);
    owner->owned = 0;
}

/* thiscall; plain ret; one saved register; no result. A destructor of another class:
 * small_writes_decline. */
void small_glue_owned_at_18_delete(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    owned_at_18_delete(GUEST(OwnerAt18, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* 0x000DB150: the first resources are loaded: the title begins the stage with this name (a CRC; the word
 * is not known). 0x000DB5E0 stores this routine's address in the title object at +0x20. */
#define STAGE_AFTER_FIRST_LOAD 0x6AE1B56Au

static uint32_t title_first_loaded(uint32_t title_va)
{
    static const uint32_t arguments[2] = { STAGE_AFTER_FIRST_LOAD, 0 };
    return guest_thiscall(title_methods(title_va)->stage_begin, title_va, 2, arguments);
}

/* thiscall; plain ret; it is called through that pointer, so the method's result is handed on. small_writes_decline. */
void small_glue_title_first_loaded(void)
{
    g_eax = title_first_loaded(g_ecx);
    guest_return(0);
}

/* 0x000DDC70: take back a block that was asked for: if it is in the second of its states, its user is told
 * to let go; the request forgets the user, and it is counted. */
#define REQUEST_RECORD_VA 0x000DB8C0u        /* thiscall (request) */
enum { REQUEST_STATE_BITS = 0x3E, REQUEST_STATE_IN_USE = 0x02 };
typedef struct { uint8_t unknown_0x00[0x12]; uint8_t state; } RequestRecord;               /* +0x12 */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t user; } BlockRequest;                /* +0x14 */
typedef struct { uint32_t unknown_0x00, let_go; } BlockUserClass;                          /* +0x04  () */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t system;             /* +0x1C  RecordSystem * */
    uint8_t  unknown_0x20[0x0C];
    uint32_t taken_back;         /* +0x2C */
} BlockRequests;
_Static_assert(offsetof(BlockRequests, taken_back) == 0x2C, "BlockRequests layout");

static void block_request_take_back(BlockRequests *requests, uint32_t request_va)
{
    BlockRequest *request = GUEST(BlockRequest, request_va);
    const uint32_t record = guest_thiscall(REQUEST_RECORD_VA, requests->system, 1, &request_va);

    if ((GUEST(const RequestRecord, record)->state & REQUEST_STATE_BITS) == REQUEST_STATE_IN_USE && request->user)
        guest_thiscall(GUEST(const BlockUserClass, GUEST_U32(request->user))->let_go, request->user, 0, NULL);
    request->user = 0;
    requests->taken_back++;
}

/* thiscall (request); ret 4; two saved registers; its one caller (0x0019FDF0) uses no result. The user is
 * told through its own method: small_writes_decline. */
void small_glue_block_request_take_back(void)
{
    const uint32_t entry = g_esp, request = guest_arg(0);
    g_esp = entry - 8u;
    block_request_take_back(GUEST(BlockRequests, g_ecx), request);
    g_esp = entry;
    guest_return(4);
}

/* 0x000DCD40: a file the block loader asked for is open (a method of the loader's second base, at +0x04).
 * A number without the high bit is a file of a list: its handle is kept there. The others go by the
 * loader's stage: 2, 6 and 11 each have a routine for the whole loader; at 15 the handle is kept too and
 * the stage becomes 14. At any other stage nothing is done. */
#define LOADER_OPENED_2_VA   0x000DBFC0u     /* all: thiscall on the loader, the same four arguments */
#define LOADER_OPENED_6_VA   0x000DC910u
#define LOADER_OPENED_11_VA  0x000DCA40u     /* none readable yet */
enum { LOADER_FILE_SPECIAL = 0x8000000, LOADER_FILE_NUMBER = 0x7FFFFFF };
enum { LOADER_STAGE_2 = 2, LOADER_STAGE_6 = 6, LOADER_STAGE_11 = 11, LOADER_STAGE_14 = 14, LOADER_STAGE_15 = 15 };
typedef struct {
    uint32_t vtable, second_vtable;
    uint8_t  unknown_0x08[8];
    uint32_t stage;              /* +0x10 */
    uint8_t  unknown_0x14[0xB94];
    uint32_t file[1];            /* +0xBA8  the handles; how many is not known */
} BlockLoader;
_Static_assert(offsetof(BlockLoader, second_vtable) == 0x04, "BlockLoader layout");
_Static_assert(offsetof(BlockLoader, file) == 0xBA8, "BlockLoader layout");
typedef struct { uint32_t unknown_0x00, handle, unknown_0x08, number; } OpenedFile;       /* the arguments */

static uint32_t loader_from_second_base(uint32_t base_va) { return base_va - (uint32_t)offsetof(BlockLoader, second_vtable); }

static void loader_file_opened(uint32_t loader_va, const OpenedFile *opened)
{
    BlockLoader *loader = GUEST(BlockLoader, loader_va);
    const uint32_t arguments[4] = { opened->unknown_0x00, opened->handle, opened->unknown_0x08, opened->number };

    if (!(opened->number & LOADER_FILE_SPECIAL)) {
        loader->file[opened->number] = opened->handle;
        return;
    }
    switch (loader->stage) {
    case LOADER_STAGE_2:  guest_thiscall(LOADER_OPENED_2_VA, loader_va, 4, arguments); break;
    case LOADER_STAGE_6:  guest_thiscall(LOADER_OPENED_6_VA, loader_va, 4, arguments); break;
    case LOADER_STAGE_11: guest_thiscall(LOADER_OPENED_11_VA, loader_va, 4, arguments); break;
    case LOADER_STAGE_15:
        loader->file[opened->number & LOADER_FILE_NUMBER] = opened->handle;
        loader->stage = LOADER_STAGE_14;
        break;
    default: break;
    }
}

/* thiscall on the second base (?, handle, ?, number); ret 16, a tail jump for three stages; the original
 * stores the number back in its slot unchanged. A callback of the file system: no result. */
void small_glue_loader_file_opened(void)
{
    loader_file_opened(loader_from_second_base(g_ecx), GUEST(const OpenedFile, g_esp + 4u));
    guest_return(16);
}

/* The stage on every path, and the handle's place; the three other routines start reads: declined. */
int small_writes_loader_file_opened(GuestRange *out, int max)
{
    const uint32_t loader_va = loader_from_second_base(g_ecx), number = guest_arg(3);
    const uint32_t stage = GUEST(const BlockLoader, loader_va)->stage;
    const bool special = (number & LOADER_FILE_SPECIAL) != 0;

    if (special && (stage == LOADER_STAGE_2 || stage == LOADER_STAGE_6 || stage == LOADER_STAGE_11))
        return -1;
    const int n = add_write_range(out, max, 0, loader_va + (uint32_t)offsetof(BlockLoader, stage), sizeof(uint32_t));
    if (special && stage != LOADER_STAGE_15)
        return n;
    return add_write_range(out, max, n, loader_va + (uint32_t)offsetof(BlockLoader, file)
                           + (special ? number & LOADER_FILE_NUMBER : number) * (uint32_t)sizeof(uint32_t), sizeof(uint32_t));
}

/* ---- the scripts' "graphics" library: functions that answer nothing ---- */

#define GRAPHICS_GLOBAL_VA      0x00250E60u  /* -> the graphics object */
#define SCRIPT_VALUE_IS_NIL_VA  0x00139490u  /* thiscall on the script's state (index); al */
typedef struct {
    uint8_t  unknown_0x00[0x50];
    uint32_t release_front_buffer;           /* +0x50  () */
    uint32_t unknown_0x54;
    uint32_t disable_back_buffer;            /* +0x58  () */
} GraphicsMethods;
_Static_assert(offsetof(GraphicsMethods, disable_back_buffer) == 0x58, "GraphicsMethods layout");
typedef struct { uint8_t unknown_0x00[0xD8]; uint8_t clears_colour; } GraphicsObject;      /* +0xD8 */

/* 0x000E4470: graphics.ReleaseFrontBuffer() */
static uint32_t script_release_front_buffer(void)
{
    const uint32_t graphics = GUEST_U32(GRAPHICS_GLOBAL_VA);
    guest_thiscall(GUEST(const GraphicsMethods, GUEST_U32(graphics))->release_front_buffer, graphics, 0, NULL);
    return 0;
}

/* 0x000E4490: graphics.DisableBackBuffer() */
static uint32_t script_disable_back_buffer(void)
{
    const uint32_t graphics = GUEST_U32(GRAPHICS_GLOBAL_VA);
    guest_thiscall(GUEST(const GraphicsMethods, GUEST_U32(graphics))->disable_back_buffer, graphics, 0, NULL);
    return 0;
}

/* 0x000E44A0: graphics.ClearColorBuffer(on): a switch of the graphics object, off for nil */
static uint32_t script_clear_color_buffer(uint32_t script)
{
    const uint32_t first = 1;
    const bool nil = (guest_thiscall(SCRIPT_VALUE_IS_NIL_VA, script, 1, &first) & 0xFFu) != 0;
    GUEST(GraphicsObject, GUEST_U32(GRAPHICS_GLOBAL_VA))->clears_colour = !nil;
    return 0;
}

/* all three: the script's state in ecx; plain ret; the result is how many values go back to the script.
 * The first two reach the graphics library: small_writes_decline. */
void small_glue_script_release_front_buffer(void) { g_eax = script_release_front_buffer(); guest_return(0); }
void small_glue_script_disable_back_buffer(void) { g_eax = script_disable_back_buffer(); guest_return(0); }
void small_glue_script_clear_color_buffer(void) { g_eax = script_clear_color_buffer(g_ecx); guest_return(0); }

int small_writes_script_clear_color_buffer(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, GUEST_U32(GRAPHICS_GLOBAL_VA) + (uint32_t)offsetof(GraphicsObject, clears_colour), 1);
}


/* 0x000B94D0 (from 0x00187380): the places of all pointers to other objects inside an object, by the
 * description of its class: the members of that kind (some hold several in a row) and the arrays of them. */
extern __thread uint32_t g_fs_base;
#define CLASS_POINTER_MEMBERS_VA    0x000B93D0u   /* thiscall (what sorts them, list *): numbers of the members */
#define CLASS_MEMBER_COUNT_VA       0x000BA020u   /* thiscall (): MemberPlace.count */
#define POINTER_LIST_RESERVE_VA     0x000B9F30u   /* cdecl (list, capacity, element size) */
#define POINTER_LIST_DOUBLE_VA      0x000B9FA0u   /* cdecl (list, element size) */
#define POINTER_LIST_MANAGER_VA     0x00270A80u   /* -> the memory manager */
#define POINTER_LIST_TAG            0x12u
#define POINTER_LIST_NOT_OWN        0x80000000u
#define CLASS_POINTERS_HANDLER_VA   0x001AB028u
enum { MEMBER_IS_POINTER = 0x12, MEMBER_IS_ARRAY = 0x13 };
typedef struct { uint32_t block; int32_t count; uint32_t capacity; } PointerList;
typedef struct { uint32_t block; int32_t count; } MemberArray;
typedef struct {
    uint32_t unknown_0x00[2];
    uint16_t kind;               /* +0x08 */
    int16_t  count;              /* +0x0A */
    uint16_t unknown_0x0C;
    uint16_t offset;             /* +0x0E  in the object */
} MemberPlace;                   /* a ClassMember */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t release; } PointerListManagerVtable;  /* +0x14  (block, bytes, tag) */
_Static_assert(sizeof(MemberPlace) == sizeof(ClassMember), "MemberPlace size");
_Static_assert(offsetof(MemberPlace, offset) == 0x0E, "MemberPlace layout");
_Static_assert(offsetof(PointerListManagerVtable, release) == 0x14, "PointerListManagerVtable layout");

static void pointer_places_append_row(uint32_t list_va, uint32_t first, int32_t count)
{
    PointerList *list = GUEST(PointerList, list_va);
    const int32_t needed = (int32_t)((uint32_t)list->count + (uint32_t)count);
    const int32_t capacity = (int32_t)(list->capacity & ~POINTER_LIST_NOT_OWN), twice = (int32_t)((uint32_t)capacity * 2u);
    if (capacity < needed) {
        const uint32_t args[3] = { list_va, (uint32_t)(needed < twice ? twice : needed), (uint32_t)sizeof(uint32_t) };
        guest_call(POINTER_LIST_RESERVE_VA, 0, 0, 3, args);
    }
    for (int32_t i = 0; i < count; i++)
        GUEST(uint32_t, list->block)[list->count++] = first + (uint32_t)i * (uint32_t)sizeof(uint32_t);
}

static void pointer_places_append_array(uint32_t list_va, const MemberArray *array)
{
    PointerList *list = GUEST(PointerList, list_va);
    for (int32_t i = 0; i < array->count; i++) {
        const uint32_t place = array->block + (uint32_t)i * (uint32_t)sizeof(uint32_t);
        if (list->count == (int32_t)(list->capacity & ~POINTER_LIST_NOT_OWN)) {
            const uint32_t args[2] = { list_va, (uint32_t)sizeof(uint32_t) };
            guest_call(POINTER_LIST_DOUBLE_VA, 0, 0, 2, args);
        }
        GUEST(uint32_t, list->block)[list->count] = place;
        list->count++;
    }
}

static void member_append_pointers(uint32_t member_va, uint32_t object, uint32_t list_va)
{
    const MemberPlace *member = GUEST(const MemberPlace, member_va);
    if (member->kind == MEMBER_IS_POINTER) {
        const bool counted = guest_thiscall(CLASS_MEMBER_COUNT_VA, member_va, 0, NULL) != 0;
        const uint32_t count = counted ? guest_thiscall(CLASS_MEMBER_COUNT_VA, member_va, 0, NULL) : 1;
        pointer_places_append_row(list_va, object + member->offset, (int32_t)count);
    } else if (member->kind == MEMBER_IS_ARRAY) {
        pointer_places_append_array(list_va, GUEST(const MemberArray, object + member->offset));
    }
}

/* `numbers_va`: room for the list of the members' numbers, `sorter_va` for a byte that is not looked at. */
static void class_find_pointers(uint32_t class_va, uint32_t object, uint32_t list_va, uint32_t numbers_va, uint32_t sorter_va)
{
    PointerList *numbers = GUEST(PointerList, numbers_va);
    const uint32_t wanted[2] = { sorter_va, numbers_va };
    *numbers = (PointerList){ 0, 0, POINTER_LIST_NOT_OWN };
    guest_thiscall(CLASS_POINTER_MEMBERS_VA, class_va, 2, wanted);
    for (int32_t i = 0; i < numbers->count; i++) {
        const uint32_t number = GUEST(const uint32_t, numbers->block)[i];
        member_append_pointers(guest_thiscall(class_description_vtable(class_va)->member_at, class_va, 1, &number), object, list_va);
    }
    if (numbers->capacity & POINTER_LIST_NOT_OWN)
        return;
    const uint32_t args[3] = { numbers->block, numbers->capacity * (uint32_t)sizeof(uint32_t), POINTER_LIST_TAG };
    const uint32_t manager = GUEST_U32(POINTER_LIST_MANAGER_VA);
    guest_thiscall(GUEST(const PointerListManagerVtable, GUEST_U32(manager))->release, manager, 3, args);
}

/* thiscall (object, list *); ret 8; the caller reads no result. The frame: an exception record, the list of
 * numbers, three more words, up to four saved registers. The lists grow and are freed through the memory
 * manager: small_writes_decline. */
void small_glue_class_find_pointers(void)
{
    const uint32_t entry = g_esp, object = guest_arg(0), list = guest_arg(1), chain = GUEST_U32(g_fs_base);
    GUEST_U32(entry - 0x04u) = 0;
    GUEST_U32(entry - 0x08u) = CLASS_POINTERS_HANDLER_VA;
    GUEST_U32(entry - 0x0Cu) = chain;
    GUEST_U32(g_fs_base) = entry - 0x0Cu;
    g_esp = entry - 0x34u;
    class_find_pointers(g_ecx, object, list, entry - 0x18u, entry - 0x21u);
    GUEST_U32(g_fs_base) = chain;
    g_esp = entry;
    guest_return(8);
}


/* 0x0011C760 (slot +0x0C of the class with the vtable 0x00236AB8): what the class under it has there, 0x0010D870,
 * unchanged: note the world's time at +0x10 and tell the object it is about. */
#define BASE_START_NOTED_VA 0x0010D870u      /* thiscall () */

/* thiscall, no arguments; the original is a jump. What 0x0010D870 returns is handed on, whoever may read it: the
 * slot's callers are not known. It calls other objects: small_writes_decline. */
void small_glue_start_noted_as_base(void)
{
    g_eax = guest_thiscall(BASE_START_NOTED_VA, g_ecx, 0, NULL);
    guest_return(0);
}


/* ---- the console's region, as the game uses it ---- */
#define CONSOLE_REGION_VA    0x00142E32u     /* the Xbox library's XGetGameRegion, () */
enum { REGION_AMERICA = 1, REGION_JAPAN = 2, REGION_ELSEWHERE = 4 };
#define DATE_YEAR_FIRST_VA   0x002337ACu     /* "%Y/%m/%d" */
#define DATE_DAY_FIRST_VA    0x002337B8u     /* "%d/%m/%Y" */
#define DATE_MONTH_FIRST_VA  0x002337C4u     /* "%m/%d/%Y" */

/* 0x000D8400: how a date is written in the console's region: a format for the runtime's strftime. */
static uint32_t region_date_format(void)
{
    switch (guest_call(CONSOLE_REGION_VA, 0, 0, 0, NULL)) {
    case REGION_JAPAN:     return DATE_YEAR_FIRST_VA;
    case REGION_ELSEWHERE: return DATE_DAY_FIRST_VA;
    default:               return DATE_MONTH_FIRST_VA;
    }
}

/* 0x000D9C30: the region as the scripts are told it: 0 Japan, 1 America, 2 any other. */
static uint32_t region_for_scripts(void)
{
    switch (guest_call(CONSOLE_REGION_VA, 0, 0, 0, NULL)) {
    case REGION_AMERICA: return 1;
    case REGION_JAPAN:   return 0;
    default:             return 2;
    }
}

/* both: no arguments; plain ret; the setting is read into the library's own frame: small_writes_none */
void small_glue_region_date_format(void) { g_eax = region_date_format(); guest_return(0); }
void small_glue_region_for_scripts(void) { g_eax = region_for_scripts(); guest_return(0); }

/* 0x000D80B0: how many bytes of memory can still be had in one piece: feel for it by taking and giving back
 * pieces, each twice the last, until one is refused; then go on from the largest that was given. */
#define MEMORY_TAKE_VA       0x000B4383u     /* stdcall (bytes, highest address, alignment, protection) -> address or 0 */
#define MEMORY_GIVE_BACK_VA  0x000B43F3u     /* stdcall (address) */
enum { PAGE_BYTES_4K = 0x1000, MEMORY_READ_WRITE = 4 };

static bool memory_piece_can_be_had(uint32_t bytes)
{
    const uint32_t arguments[4] = { bytes, 0xFFFFFFFFu, PAGE_BYTES_4K, MEMORY_READ_WRITE };
    const uint32_t piece = guest_thiscall(MEMORY_TAKE_VA, 0, 4, arguments);
    if (piece)
        guest_thiscall(MEMORY_GIVE_BACK_VA, 0, 1, &piece);
    return piece != 0;
}

static uint32_t memory_largest_piece(void)
{
    uint32_t known = 0, more;
    for (;;) {
        for (more = 2; memory_piece_can_be_had(known + more); more *= 2)
            ;
        more /= 2;
        if (more <= 1)
            return known + more;
        known += more;
    }
}

/* no arguments; plain ret; two saved registers. The system's page tables: small_writes_decline. */
void small_glue_memory_largest_piece(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = memory_largest_piece();
    g_esp = entry;
    guest_return(0);
}

/* ---- a file on the disc or the hard disk (class 0x00233980) ----
 *
 * All five are thiscall on the file and end in the Xbox library's file routines, which reach the system:
 * small_writes_decline. */
#define FILE_READ_VA         0x000B1205u     /* stdcall (handle, to, bytes, bytes read out, 0) -> succeeded? */
#define FILE_SEEK_VA         0x000B144Cu     /* stdcall (handle, distance, 0, from where) -> position or -1 */
#define FILE_SIZE_VA         0x000B1673u     /* stdcall (handle, 0) */
#define FILE_CREATE_VA       0x000B200Cu     /* stdcall (path, access, sharing, 0, disposition, attributes, 0) */
#define FILE_CLOSE_HANDLE_VA 0x000B1FEEu     /* stdcall (handle) */
#define FILE_PATH_VA         0x000DA9A0u     /* registers: name, path out */
#define FILE_READ_FAILED_VA  0x000C7E80u     /* thiscall (bytes asked for); does nothing in the shipped game */
#define FILE_FAILED          0xFFFFFFFFu
enum {
    FILE_READS = 0x01, FILE_WRITES = 0x02, FILE_KEEPS_OLD = 0x04, FILE_STARTS_EMPTY = 0x08,
    FILE_MAY_FAIL = 0x40, FILE_WHOLE_SECTORS = 0x80
};
#define ACCESS_READ          0x80000000u
#define ACCESS_WRITE         0x40000000u
#define UNBUFFERED           0x20000000u
enum { CREATE_EMPTY = 2, OPEN_THERE = 3, OPEN_OR_CREATE = 4, SHARE_READING = 1, FILE_BLOCK_BYTES = 0x1000 };
enum { FILE_PATH_BYTES = 0x104 };

typedef struct {
    uint32_t vtable;
    uint32_t handle;             /* +0x04  0: not open */
    uint32_t flags;              /* +0x08  FILE_... */
} DiscFile;
_Static_assert(offsetof(DiscFile, flags) == 0x08, "DiscFile layout");

/* 0x000D9FA0: read from the file's place on: as many bytes as asked for, or whole blocks for a file opened
 * without the system's buffer. A read that failed is reported, unless the file's flags allow for it.
 * Returns how many bytes came. */
static uint32_t disc_file_read(uint32_t self, uint32_t to, uint32_t bytes, uint32_t count_va)
{
    const DiscFile *file = GUEST(const DiscFile, self);
    const uint32_t wanted = file->flags & FILE_WHOLE_SECTORS
        ? (bytes + FILE_BLOCK_BYTES - 1u) & ~(FILE_BLOCK_BYTES - 1u) : bytes;
    const uint32_t arguments[5] = { file->handle, to, wanted, count_va, 0 };
    if (guest_thiscall(FILE_READ_VA, 0, 5, arguments) == 0 && !(file->flags & FILE_MAY_FAIL)
        && GUEST_U32(count_va) != bytes && GUEST_U32(count_va) != wanted)
        guest_thiscall(FILE_READ_FAILED_VA, self, 1, &bytes);
    return GUEST_U32(count_va);
}

/* (to, bytes); ret 8; three saved registers; the count is written over the second argument */
void small_glue_disc_file_read(void)
{
    const uint32_t entry = g_esp, to = guest_arg(0), bytes = guest_arg(1);
    g_esp = entry - 0x0Cu;
    g_eax = disc_file_read(g_ecx, to, bytes, entry + 8u);
    g_esp = entry;
    guest_return(8);
}

/* 0x000DA000: go to a place in the file (from: 0 its start, 1 where it is, 2 its end). Did it work? */
static bool disc_file_seek(const DiscFile *file, uint32_t distance, uint32_t from)
{
    const uint32_t arguments[4] = { file->handle, distance, 0, from };
    return guest_thiscall(FILE_SEEK_VA, 0, 4, arguments) != FILE_FAILED;
}

/* (distance, from); ret 8; al */
void small_glue_disc_file_seek(void)
{
    const bool worked = disc_file_seek(GUEST(const DiscFile, g_ecx), guest_arg(0), guest_arg(1));
    g_eax = (g_eax & ~0xFFu) | worked;
    guest_return(8);
}

/* 0x000DA020: the file's size in bytes; -1 when that fails. */
static uint32_t disc_file_size(const DiscFile *file)
{
    const uint32_t arguments[2] = { file->handle, 0 };
    return guest_thiscall(FILE_SIZE_VA, 0, 2, arguments);
}

/* plain ret */
void small_glue_disc_file_size(void)
{
    g_eax = disc_file_size(GUEST(const DiscFile, g_ecx));
    guest_return(0);
}

static uint32_t disc_file_access(uint32_t flags)
{
    if (flags & FILE_KEEPS_OLD)
        return ACCESS_READ | ACCESS_WRITE;
    return (flags & FILE_READS ? ACCESS_READ : 0) | (flags & FILE_WRITES ? ACCESS_WRITE : 0);
}

static uint32_t disc_file_disposition(uint32_t flags)
{
    if (flags & FILE_STARTS_EMPTY)
        return CREATE_EMPTY;
    return flags & FILE_KEEPS_OLD ? OPEN_OR_CREATE : OPEN_THERE;
}

/* 0x000DA030: open a file by name, for what the flags say. Did it work? */
static bool disc_file_open(DiscFile *file, uint32_t name, uint32_t flags, uint32_t path_va)
{
    file->flags = flags;
    *GUEST(char, path_va) = 0;
    guest_call(FILE_PATH_VA, name, path_va, 0, NULL);
    const uint32_t arguments[7] = { path_va, disc_file_access(flags), SHARE_READING, 0, disc_file_disposition(flags),
                                    flags & FILE_WHOLE_SECTORS ? UNBUFFERED : 0, 0 };
    const uint32_t handle = guest_thiscall(FILE_CREATE_VA, 0, 7, arguments);
    file->handle = handle == FILE_FAILED ? 0 : handle;
    return handle != FILE_FAILED;
}

/* (name, flags); ret 8; al; the path is a local above four saved registers */
void small_glue_disc_file_open(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), flags = guest_arg(1), path = entry - FILE_PATH_BYTES;
    g_esp = path - 0x10u;
    const bool opened = disc_file_open(GUEST(DiscFile, g_ecx), name, flags, path);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | opened;
    guest_return(8);
}

/* 0x000DA0F0: close the file, if it is open. Always true. */
static bool disc_file_close(DiscFile *file)
{
    const uint32_t handle = file->handle;
    if (handle)
        guest_thiscall(FILE_CLOSE_HANDLE_VA, 0, 1, &handle);
    file->handle = 0;
    return true;
}

/* plain ret; al; one saved register */
void small_glue_disc_file_close(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    const bool closed = disc_file_close(GUEST(DiscFile, g_ecx));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | closed;
    guest_return(0);
}

/* ---- an event other threads wait for: one word, the system's handle ---- */
#define EVENT_CREATE_VA      0x000B40E2u     /* stdcall (0, stays set?, set?, name) -> handle or 0 */
#define EVENT_WAIT_VA        0x000B42F1u     /* stdcall (handle, milliseconds) */
#define WAIT_FOR_EVER        0xFFFFFFFFu
#define WAIT_RAN_OUT         0x102u

/* 0x000DA8D0: make the event: not set, and one waiter's passing clears it. Did it work? */
static bool thread_event_create(uint32_t self)
{
    static const uint32_t arguments[4] = { 0, 0, 0, 0 };
    const uint32_t handle = guest_thiscall(EVENT_CREATE_VA, 0, 4, arguments);
    GUEST_U32(self) = handle;
    return handle != 0;
}

/* thiscall; plain ret; al; one saved register. The system makes it: small_writes_decline. */
void small_glue_thread_event_create(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    const bool made = thread_event_create(g_ecx);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | made;
    guest_return(0);
}

/* 0x000DA920: wait for the event, so many milliseconds at most, or for ever when negative. False when the
 * time ran out. */
static bool thread_event_wait(uint32_t self, int32_t milliseconds)
{
    const uint32_t arguments[2] = { GUEST_U32(self), milliseconds < 0 ? WAIT_FOR_EVER : (uint32_t)milliseconds };
    return guest_thiscall(EVENT_WAIT_VA, 0, 2, arguments) != WAIT_RAN_OUT;
}

/* thiscall (milliseconds); ret 4; al. Other threads run meanwhile: small_writes_decline. */
void small_glue_thread_event_wait(void)
{
    const bool set = thread_event_wait(g_ecx, (int32_t)guest_arg(0));
    g_eax = (g_eax & ~0xFFu) | set;
    guest_return(4);
}


/* ---- what the graphics libraries of the scripts answer, and how all of them are set up ----
 *
 * Lua 4.0, through the title's own small layer: each routine below is a thiscall on the script's state. */
#define SCRIPT_PUSH_STRING_VA    0x00139130u  /* (text) */
#define SCRIPT_TABLE_NEW_VA      0x001391D0u  /* () */
#define SCRIPT_POP_ONE_VA        0x001392C0u  /* () */
#define SCRIPT_POP_VA            0x001392D0u  /* (count) */
#define SCRIPT_REGISTER_VA       0x001392F0u  /* (library, name, function, a value it is given or 0) */
#define SCRIPT_REGISTER_ALL_VA   0x001393B0u  /* (library, ScriptFunction[], how many) */
#define SCRIPT_INTEGER_VA        0x001394F0u  /* (index) */
#define SCRIPT_FLOAT_VA          0x00139510u  /* (index), the result on the x87 */
#define SCRIPT_VALUE_ID_VA       0x00139580u  /* (index): the name checksum a registered value is */
#define SCRIPT_TABLE_SET_VA      0x001395F0u  /* (name, function): in the table on top */
#define SCRIPT_STATE_NEW_VA      0x00139690u  /* registers: how deep its stack may be */
#define SCRIPT_TABLE_NAME_VA     0x00139880u  /* (library's name): the table on top is known by it */

typedef struct { uint32_t name, function; } ScriptEntry;     /* name: its text's address */

/* The two settings of the picture the scripts ask for. */
typedef struct {
    uint8_t  unknown_0x000[0x1F4];
    uint32_t screen_ratio;       /* +0x1F4 */
    uint8_t  unknown_0x1F8[0x40];
    uint32_t video_standard;     /* +0x238  0, 1: PAL; anything else: NTSC */
} ScreenSettings;
_Static_assert(offsetof(ScreenSettings, screen_ratio) == 0x1F4, "ScreenSettings layout");
_Static_assert(offsetof(ScreenSettings, video_standard) == 0x238, "ScreenSettings layout");
enum { SCREEN_RATIOS = 3 };

/* 0x000E3980: graphics.GetScreenRatio(). An unknown ratio answers whatever is on top of the script's stack
 * (kept). */
static uint32_t script_get_screen_ratio(uint32_t script)
{
    static const uint32_t names[SCREEN_RATIOS] = { 0x00234350u, 0x0023435Cu, 0x00234368u };   /* "STANDARD", "WIDESCREEN", "ANAMORPHIC" */
    const uint32_t ratio = GUEST(const ScreenSettings, GUEST_U32(GRAPHICS_GLOBAL_VA))->screen_ratio;
    if (ratio < SCREEN_RATIOS)
        guest_thiscall(SCRIPT_PUSH_STRING_VA, script, 1, &names[ratio]);
    return 1;
}

/* 0x000E3AF0: graphics.GetVideoMode() */
static uint32_t script_get_video_mode(uint32_t script)
{
    static const uint32_t pal = 0x00234390u, ntsc = 0x00234394u;                              /* "PAL", "NTSC" */
    const uint32_t standard = GUEST(const ScreenSettings, GUEST_U32(GRAPHICS_GLOBAL_VA))->video_standard;
    guest_thiscall(SCRIPT_PUSH_STRING_VA, script, 1, standard <= 1 ? &pal : &ntsc);
    return 1;
}

typedef struct {
    uint8_t  unknown_0x00[0x20];
    uint32_t set_frame;          /* +0x20  (int): 0x000E0510 */
    uint8_t  unknown_0x24[0x3C];
    uint32_t set_gamma_ramp;     /* +0x60  (float, float, float) */
} PictureMethods;
_Static_assert(offsetof(PictureMethods, set_frame) == 0x20, "PictureMethods layout");
_Static_assert(offsetof(PictureMethods, set_gamma_ramp) == 0x60, "PictureMethods layout");

/* 0x000E3BE0: graphics.SetFrame(refreshes a picture is shown for) */
static uint32_t script_set_frame(uint32_t script)
{
    static const uint32_t first = 1;
    const PictureMethods *methods = GUEST(const PictureMethods, GUEST_U32(GUEST_U32(GRAPHICS_GLOBAL_VA)));
    const uint32_t refreshes = guest_thiscall(SCRIPT_INTEGER_VA, script, 1, &first);
    guest_thiscall(methods->set_frame, GUEST_U32(GRAPHICS_GLOBAL_VA), 1, &refreshes);
    return 0;
}

/* 0x000E3C00: graphics.SetGammaRamp(three numbers), taken from the last to the first */
static uint32_t script_set_gamma_ramp(uint32_t script)
{
    const PictureMethods *methods = GUEST(const PictureMethods, GUEST_U32(GUEST_U32(GRAPHICS_GLOBAL_VA)));
    uint32_t ramp[3];
    for (uint32_t index = 3; index > 0; index--) {
        guest_thiscall(SCRIPT_FLOAT_VA, script, 1, &index);
        const float value = (float)guest_pop_st0();
        memcpy(&ramp[index - 1], &value, sizeof value);
    }
    guest_thiscall(methods->set_gamma_ramp, GUEST_U32(GRAPHICS_GLOBAL_VA), 3, ramp);
    return 0;
}

/* These four: the script's state in ecx; plain ret; the result is how many values go back to the script. The
 * first two put a string in the script's world, the last two change the picture: small_writes_decline. */
void small_glue_script_get_screen_ratio(void) { g_eax = script_get_screen_ratio(g_ecx); guest_return(0); }
void small_glue_script_get_video_mode(void) { g_eax = script_get_video_mode(g_ecx); guest_return(0); }

/* one saved register */
void small_glue_script_set_frame(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = script_set_frame(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* two saved registers */
void small_glue_script_set_gamma_ramp(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = script_set_gamma_ramp(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000DDC10: every function of the "driver" library: the checksum of its name was registered with it, and
 * the resource manager's method +0x54 (0x000DAEC0, 0x000DABD0) does what the name says. */
#define SCRIPT_MANAGER_VA 0x000DAAF0u        /* () -> the resource manager */
typedef struct { uint8_t unknown_0x00[0x54]; uint32_t script_call; } DriverMethods;        /* +0x54  (name, script) */
_Static_assert(offsetof(DriverMethods, script_call) == 0x54, "DriverMethods layout");

static uint32_t script_driver_call(uint32_t script)
{
    static const uint32_t last = 0xFFFFFFFFu, one = 1;
    const uint32_t name = guest_thiscall(SCRIPT_VALUE_ID_VA, script, 1, &last);
    guest_thiscall(SCRIPT_POP_VA, script, 1, &one);
    const uint32_t manager = guest_thiscall(SCRIPT_MANAGER_VA, 0, 0, NULL), args[2] = { name, script };
    return guest_thiscall(GUEST(const DriverMethods, GUEST_U32(manager))->script_call, manager, 2, args);
}

/* as those above, with two saved registers; small_writes_decline */
void small_glue_script_driver_call(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    g_eax = script_driver_call(g_ecx);
    g_esp = entry;
    guest_return(0);
}

#define DRIVER_LIBRARY_NAME_VA 0x00233A28u   /* "driver" */
typedef struct { uint32_t name, function, value; } ScriptFunction;

/* `functions_va`: a ScriptFunction[] of the image. */
static void script_register_all(uint32_t script, uint32_t library, uint32_t functions_va, uint32_t count)
{
    const uint32_t args[3] = { library, functions_va, count };
    guest_thiscall(SCRIPT_REGISTER_ALL_VA, script, 3, args);
}

/* 0x000DCF00: the "driver" functions of the resource manager. */
#define DRIVER_FUNCTIONS_VA    0x00233BF8u
static void script_register_driver(uint32_t script)
{
    script_register_all(script, DRIVER_LIBRARY_NAME_VA, DRIVER_FUNCTIONS_VA, 28);
}

/* 0x000DDA00: nine more, and one other function (0x000DF0C0). */
#define DRIVER_MORE_VA         0x00233F00u
#define SCRIPT_REGISTER_ONE_VA 0x000DF0C0u
static void script_register_driver_more(uint32_t script)
{
    script_register_all(script, DRIVER_LIBRARY_NAME_VA, DRIVER_MORE_VA, 9);
    guest_thiscall(SCRIPT_REGISTER_ONE_VA, script, 0, NULL);
}

/* A library made as a new table: its name, and its functions one by one. */
static void script_library_make(uint32_t script, uint32_t library, const ScriptEntry *entry, unsigned count)
{
    guest_thiscall(SCRIPT_TABLE_NEW_VA, script, 0, NULL);
    guest_thiscall(SCRIPT_TABLE_NAME_VA, script, 1, &library);
    for (unsigned i = 0; i < count; i++) {
        const uint32_t args[2] = { entry[i].name, entry[i].function };
        guest_thiscall(SCRIPT_TABLE_SET_VA, script, 2, args);
    }
    guest_thiscall(SCRIPT_POP_ONE_VA, script, 0, NULL);
}

/* One function put in a library that may be there already. */
static void script_register_plain(uint32_t script, uint32_t library, ScriptEntry entry)
{
    const uint32_t args[4] = { library, entry.name, entry.function, 0 };
    guest_thiscall(SCRIPT_REGISTER_VA, script, 4, args);
}

/* 0x000E3E20: the library "graphics.fog". */
static void script_register_fog(uint32_t script)
{
    static const ScriptEntry entry[] = {
        { 0x0022AD80u, 0x000E3C90u },        /* Save */
        { 0x002343C0u, 0x000E3CB0u },        /* SetColor */
        { 0x002343B4u, 0x000E3D00u },        /* SetRange */
        { 0x002343A8u, 0x000E3D70u },        /* SetRotation */
        { 0x002343A0u, 0x000E3E00u },        /* Restore */
    };
    script_library_make(script, 0x002343CCu, entry, sizeof entry / sizeof entry[0]);
}

/* 0x000E4320: the library "graphics.light". */
static void script_register_light(uint32_t script)
{
    static const ScriptEntry entry[] = {
        { 0x00234478u, 0x000E3EA0u },        /* SaveDynamic */
        { 0x00234468u, 0x000E3EE0u },        /* SetColorDynamic */
        { 0x00234454u, 0x000E3FA0u },        /* SetAmbientDynamic */
        { 0x00234440u, 0x000E4060u },        /* SetDirectionDynamic */
        { 0x00234430u, 0x000E4200u },        /* RestoreDynamic */
        { 0x00234424u, 0x000E3EC0u },        /* SaveStatic */
        { 0x00234414u, 0x000E3F40u },        /* SetColorStatic */
        { 0x00234400u, 0x000E4000u },        /* SetAmbientStatic */
        { 0x002343ECu, 0x000E4130u },        /* SetDirectionStatic */
        { 0x002343DCu, 0x000E4290u },        /* RestoreStatic */
    };
    script_library_make(script, 0x00234484u, entry, sizeof entry / sizeof entry[0]);
}

/* 0x000E44C0: five functions of "graphics" to do with its buffers. */
static void script_register_buffers(uint32_t script)
{
    static const ScriptEntry entry[] = {
        { 0x00234514u, 0x000E4450u },        /* KeepFrontBuffer */
        { 0x002344F4u, 0x000E4470u },        /* ReleaseFrontBuffer */
        { 0x002344E0u, 0x000E4480u },        /* EnableBackBuffer */
        { 0x002344CCu, 0x000E4490u },        /* DisableBackBuffer */
        { 0x002344B8u, 0x000E44A0u },        /* ClearColorBuffer */
    };
    for (unsigned i = 0; i < sizeof entry / sizeof entry[0]; i++)
        script_register_plain(script, 0x00234508u, entry[i]);
}

/* 0x000E4B30: the library "debug", in the script given or, for 0, in a new one of its own; the state is kept
 * at 0x0027DEF4 and read back from there each time. */
#define DEBUG_SWITCHES_VA   0x0027DEF8u
#define DEBUG_SCRIPT_VA     0x0027DEF4u
#define DEBUG_SWITCH_SCRIPT 0x200u
#define SCRIPT_MESSAGES_VA  0x00138D40u      /* registers: the two routines that show a script's messages */
#define DEBUG_MESSAGE_1_VA  0x000E4970u
#define DEBUG_MESSAGE_2_VA  0x000E49E0u
enum { DEBUG_SCRIPT_STACK = 0x400 };

static void script_register_debug(uint32_t script)
{
    static const ScriptEntry entry[] = {
        { 0x002346D0u, 0x000E4A00u },        /* DrawBox */
        { 0x002346BCu, 0x000E49F0u },        /* DrawSphere */
        { 0x002346B0u, 0x000E4A10u },        /* ScreenShot */
        { 0x002346A0u, 0x000E4A30u },        /* ScreenShotHiRes */
        { 0x00234694u, 0x000E4A50u },        /* DrawLight */
        { 0x00234688u, 0x000E4A60u },        /* DrawCamera */
        { 0x0023467Cu, 0x000E4A70u },        /* RenderInfo */
        { 0x00234674u, 0x000E4AC0u },        /* Skel */
        { 0x0023466Cu, 0x000E4AD0u },        /* Sead */
        { 0x00234660u, 0x000E4A80u },        /* Interface */
        { 0x00234654u, 0x000E4A90u },        /* WaitRetrace */
        { 0x00234648u, 0x000E4AE0u },        /* DebugString */
        { 0x00234644u, 0x000E4AF0u },        /* Lod */
        { 0x0023463Cu, 0x000E4B00u },        /* Strip */
        { 0x00234638u, 0x000E4B10u },        /* Dma */
        { 0x00234628u, 0x000E4B20u },        /* AsyncTexture */
        { 0x00234618u, 0x000E4B20u },        /* DebugVertexLit: the same routine */
    };
    GUEST_U32(DEBUG_SWITCHES_VA) |= DEBUG_SWITCH_SCRIPT;
    if (!script) {
        guest_call(SCRIPT_MESSAGES_VA, DEBUG_MESSAGE_1_VA, DEBUG_MESSAGE_2_VA, 0, NULL);
        script = guest_thiscall(SCRIPT_STATE_NEW_VA, DEBUG_SCRIPT_STACK, 0, NULL);
    }
    GUEST_U32(DEBUG_SCRIPT_VA) = script;
    for (unsigned i = 0; i < sizeof entry / sizeof entry[0]; i++)
        script_register_plain(GUEST_U32(DEBUG_SCRIPT_VA), 0x002346C8u, entry[i]);
}

/* All six: the script's state in ecx; plain ret (two of them by a tail jump); one saved register at most; the
 * callers read no result. They fill tables of the script's world: small_writes_decline. */
void small_glue_script_register_driver(void) { script_register_driver(g_ecx); guest_return(0); }
void small_glue_script_register_debug(void) { script_register_debug(g_ecx); guest_return(0); }

void small_glue_script_register_driver_more(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    script_register_driver_more(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void small_glue_script_register_fog(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    script_register_fog(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void small_glue_script_register_light(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    script_register_light(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void small_glue_script_register_buffers(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    script_register_buffers(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* 0x000D8340: write the date of a time (seconds) the way the console's region does. Returns how many
 * characters there are, 0 when they do not fit. */
#define DATE_FORMAT_VA       0x000D8400u     /* () -> the region's format */
#define RUNTIME_LOCALTIME_VA 0x0013C308u     /* cdecl (address of the time, 64 bits) -> its parts */
#define RUNTIME_STRFTIME_VA  0x0013C2EDu     /* cdecl (to, size, format, parts) */

static uint32_t date_write(uint32_t to, uint32_t size, uint32_t seconds, uint32_t time_va)
{
    const uint32_t format = guest_call(DATE_FORMAT_VA, 0, 0, 0, NULL);
    GUEST(uint32_t, time_va)[0] = seconds;
    GUEST(uint32_t, time_va)[1] = 0;
    const uint32_t parts = guest_call(RUNTIME_LOCALTIME_VA, 0, 0, 1, &time_va);
    const uint32_t arguments[4] = { to, size, format, parts };
    return guest_call(RUNTIME_STRFTIME_VA, 0, 0, 4, arguments);
}

/* the seconds in ecx, where to in edx, (size); ret 4; the time is a local above three saved registers. The
 * runtime keeps the parts and the time zone in its own memory: small_writes_decline. */
void small_glue_date_write(void)
{
    const uint32_t entry = g_esp, size = guest_arg(0);
    g_esp = entry - 0x14u;
    g_eax = date_write(g_edx, size, g_ecx, entry - 8u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000DA950: construct such an event. Whether the system gave one is not looked at. Returns the event. */
#define THREAD_EVENT_MAKE_VA 0x000DA8D0u     /* thiscall () */
static uint32_t thread_event_construct(uint32_t self)
{
    guest_thiscall(THREAD_EVENT_MAKE_VA, self, 0, NULL);
    return self;
}

/* thiscall; plain ret; one saved register; the system makes it: small_writes_decline */
void small_glue_thread_event_construct(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = thread_event_construct(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x000DABB0 (slot +0x30 of the vtable 0x00233A40, stage_begin above; the classes on top of it call it
 * too): as a stage begins, the first of them has its time noted. */
#define STAGE_START_UP     0x2854550Bu           /* a CRC; the word is not known */
#define STAGE_CLOCK_VA     0x000D83E0u           /* () -> milliseconds */
typedef struct { uint8_t unknown_0x00[8]; uint32_t started_at; } TitleStartTime;           /* +0x08 */

static void title_note_start(uint32_t title_va, uint32_t stage)
{
    if (stage == STAGE_START_UP)
        GUEST(TitleStartTime, title_va)->started_at = guest_call(STAGE_CLOCK_VA, 0, 0, 0, NULL);
}

/* thiscall (stage, a second word that is not read); ret 8; one saved register; 0x000DAE30 reads no result
 * (it is left as it was on the other path). The clock goes on between two runs: small_writes_decline. */
void small_glue_title_note_start(void)
{
    const uint32_t entry = g_esp, stage = guest_arg(0);
    g_esp = entry - 4u;
    title_note_start(g_ecx, stage);
    g_esp = entry;
    guest_return(8);
}
