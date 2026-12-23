/*
 * Small routines of the take-damage chain (0x0007E8B0, a character's damage
 * component taking a DamageRecord). Found bottom-up from that routine; verified
 * on tools/routes/farm_jetpack.txt with the health eval (jetpack falls and
 * scripted health losses both arrive here).
 */
#include "readable.h"
#include "types/damage.h"

#include <stdbool.h>
#include <string.h>

/* 0x000472E0: copy a damage record field by field. The padding bytes
 * (+0x26, +0x27, +0x41..+0x43) are not copied. Returns the destination. */
static void damage_record_copy(DamageRecord *dst, const DamageRecord *src)
{
    dst->amount = src->amount;
    dst->source_va = src->source_va;
    dst->kind = src->kind;
    dst->vec_0x0C = src->vec_0x0C;
    dst->vec_0x18 = src->vec_0x18;
    dst->flag_0x24 = src->flag_0x24;
    dst->flag_0x25 = src->flag_0x25;
    dst->vec_0x28 = src->vec_0x28;
    dst->vec_0x34 = src->vec_0x34;
    dst->flag_0x40 = src->flag_0x40;
    dst->handle_0x44 = src->handle_0x44;
    dst->handle_0x48 = src->handle_0x48;
    dst->handle_va = src->handle_va;
}

void damage_glue_record_copy(void)
{
    uint32_t dst = g_ecx, src = guest_arg(0);
    damage_record_copy(GUEST(DamageRecord, dst), GUEST(const DamageRecord, src));
    g_eax = dst;
    guest_return(4);
}

int damage_writes_record(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(DamageRecord)); }

/* 0x00018FF0: the first word of the source's +0x18 object, or 0 when there
 * is no source or it has none. */
static uint32_t damage_record_source_word(const DamageRecord *r)
{
    if (!r->source_va)
        return 0;
    uint32_t obj = GUEST_U32(r->source_va + 0x18u);
    return obj ? GUEST_U32(obj) : 0;
}

void damage_glue_record_source_word(void)
{
    g_eax = damage_record_source_word(GUEST(const DamageRecord, g_ecx));
    guest_return(0);
}

int damage_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x000508D0: bit 1 of the flags word (+8) of the object at +0x4C; 0 without one. */
static uint32_t linked_flag_bit1(uint32_t self)
{
    uint32_t link = GUEST_U32(self + 0x4Cu);
    return link ? (GUEST_U32(link + 8u) >> 1) & 1u : 0;
}

void damage_glue_linked_flag_bit1(void)
{
    g_eax = linked_flag_bit1(g_ecx);
    guest_return(0);
}

/* 0x0004F7A0: store a value at +0xE8 unless the object's current state (the
 * id at the head of its +0xD8 object) is one of three. eax is left = the id. */
static const uint32_t STATES_KEEPING_0xE8[3] = { 0xC164E438u, 0xF1BE7E52u, 0x130F6F1Eu };

static uint32_t set_0xe8_unless_state(uint32_t self, uint32_t value)
{
    uint32_t state = GUEST_U32(GUEST_U32(self + 0xD8u));
    for (int i = 0; i < 3; i++)
        if (state == STATES_KEEPING_0xE8[i])
            return state;
    GUEST_U32(self + 0xE8u) = value;
    return state;
}

void damage_glue_set_0xe8_unless_state(void)
{
    g_eax = set_0xe8_unless_state(g_ecx, guest_arg(0));
    guest_return(4);
}

int damage_writes_0xe8(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0xE8u, 4); }

/* 0x00050E70: remember where a hit came from, a vector at +0x1D0, and start a
 * timer at +0x1DC from the constant 4.0 (0x247648). */
#define HIT_MEMORY_SECONDS_VA 0x00247648u

static void remember_hit_vector(uint32_t self, const DamageVec3 *v)
{
    uint32_t mem_at = self + 0x1D0u;
    uint32_t timer_at = self + 0x1DCu;
    *GUEST(DamageVec3, mem_at) = *v;
    GUEST_U32(timer_at) = GUEST_U32(HIT_MEMORY_SECONDS_VA);
}

void damage_glue_remember_hit_vector(void)
{
    uint32_t self = g_ecx, v = guest_arg(0);
    remember_hit_vector(self, GUEST(const DamageVec3, v));
    g_eax = GUEST_U32(v + 8u);           /* residue: the last word copied */
    g_edx = GUEST_U32(HIT_MEMORY_SECONDS_VA);
    guest_return(4);
}

int damage_writes_hit_vector(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x1D0u, 16); }

/* ---------------------------------------------------------------- the gauge */

/* A value with a ceiling and a lock: while any flag is set it cannot change.
 * The take-damage chain drains one, and locks it (flag bit 0) once it has
 * set it to 0 (0x0007E99B). */
typedef struct {
    float    drain_scale;        /* +0x00 per unit of damage */
    uint32_t unknown_0x04;
    float    value;              /* +0x08 */
    float    max;                /* +0x0C */
    uint32_t flags;              /* +0x10 */
} Gauge;
_Static_assert(offsetof(Gauge, flags) == 0x10, "Gauge.flags");

/* 0x00059560: value = clamp(v, 0, max) (NaN -> 0), unless locked. Returns what
 * the original leaves in eax. */
static uint32_t gauge_set(Gauge *g, float v)
{
    if (g->flags)
        return g->flags;
    uint32_t max_bits;
    memcpy(&max_bits, &g->max, 4);
    double s = ((x87_compare(0.0, v) & (X87_C0 | X87_C2)) != X87_C0) ? 0.0 : v;   /* not 0 < v */
    uint16_t sw;
    if (!(x87_compare_pushed(s, s, g->max, &sw) & (X87_C0 | X87_C3)))            /* s > max */
        s = g->max;
    g->value = (float)s;
    return (max_bits & 0xFFFF0000u) | sw;
}

void damage_glue_gauge_set(void)
{
    g_eax = gauge_set(GUEST(Gauge, g_ecx), *GUEST(float, g_esp + 4u));
    guest_return(4);
}

/* 0x0007E880: drain it by amount x drain_scale (through gauge_set), unless it is
 * locked or the global byte that stops all draining is set. */
#define GAUGES_FROZEN_VA 0x002867ACu

static uint32_t gauge_drain(Gauge *g, float amount)
{
    if (g->flags)
        return g->flags;
    const uint8_t frozen = *GUEST(const uint8_t, GAUGES_FROZEN_VA);
    if (frozen)
        return frozen;               /* flags are 0, so eax is just the byte */
    float v = (float)x87_sub(g->value, x87_mul(amount, g->drain_scale));
    return gauge_set(g, v);
}

void damage_glue_gauge_drain(void)
{
    g_eax = gauge_drain(GUEST(Gauge, g_ecx), *GUEST(float, g_esp + 4u));
    guest_return(4);
}

int damage_writes_gauge(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(Gauge)); }

/* ---------------------------------------------------------------- best candidate */

/* A slot that keeps the highest-priority candidate offered to it (found
 * under the alien weapon's damage tick, 0xA8E80). The values it copies are
 * tagged 16-byte values (copy_tagged16, 0x1E280: the tag, then three words). */
typedef struct { uint32_t tag; uint32_t value[3]; } Tagged;

typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t offered_va;         /* +0x18 the candidate being offered */
    uint32_t offered_word;       /* +0x1C */
    Tagged   offered_value;      /* +0x20 */
    uint8_t  unknown_0x30[0x18];
    uint32_t best_va;            /* +0x48 the candidate kept, 0 for none */
    uint32_t best_word;          /* +0x4C */
    Tagged   best_value;         /* +0x50 */
    uint8_t  unknown_0x60[0x19];
    uint8_t  enabled;            /* +0x79 */
} BestSlot;
_Static_assert(offsetof(BestSlot, best_va) == 0x48, "BestSlot.best_va");
_Static_assert(offsetof(BestSlot, best_value) == 0x50, "BestSlot.best_value");
_Static_assert(offsetof(BestSlot, enabled) == 0x79, "BestSlot.enabled");

/* A candidate: its +8 points at what holds its eligibility (+0x98) and
 * priority (+0x10); its own byte +0x10 marks it as offered. */
#define CAND_INFO(c)      GUEST_U32((c) + 8u)
#define INFO_ELIGIBLE(i)  (*GUEST(const uint8_t, (i) + 0x98u))
#define INFO_PRIORITY(i)  ((int32_t)GUEST_U32((i) + 0x10u))
#define CAND_OFFERED(c)   (*GUEST(uint8_t, (c) + 0x10u))

/* 0x0001E330: offer the slot's current candidate: when the slot is enabled
 * and the candidate eligible, it replaces the kept one unless that has a
 * higher priority (ties go to the newcomer). Either way the candidate is
 * marked as offered. */
static void best_slot_offer(BestSlot *s)
{
    if (s->enabled) {
        uint32_t info = CAND_INFO(s->offered_va);
        if (INFO_ELIGIBLE(info) &&
            (!s->best_va || INFO_PRIORITY(info) >= INFO_PRIORITY(CAND_INFO(s->best_va)))) {
            s->best_va = s->offered_va;
            s->best_word = s->offered_word;
            s->best_value.tag = s->offered_value.tag;
            memcpy(s->best_value.value, s->offered_value.value, sizeof s->best_value.value);
        }
    }
    CAND_OFFERED(s->offered_va) = 1;
}

void damage_glue_best_slot_offer(void)
{
    BestSlot *s = GUEST(BestSlot, g_ecx);
    best_slot_offer(s);
    g_eax = s->offered_va;
    guest_return(0);
}

int damage_writes_best_slot_offer(GuestRange *out, int max)
{
    const BestSlot *s = GUEST(const BestSlot, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + 0x48u, 0x18);
    return add_write_range(out, max, n, s->offered_va + 0x10u, 1);
}

/* 0x0001E3C0: reset: the first two words 0, and at +8 a tagged value with
 * tag 1 (set_first_to_one, 0x41730, on a local) whose three words are
 * copied from the rest of that local, which nothing sets: the bytes
 * already on the stack, read here from the same slots. */
static void tagged_reset(uint32_t self, uint32_t local)
{
    GUEST_U32(self + 0u) = 0;
    GUEST_U32(self + 4u) = 0;
    GUEST_U32(local) = 1;
    Tagged *t = GUEST(Tagged, self + 8u);
    t->tag = 1;
    memcpy(t->value, GUEST(const uint32_t, local + 4u), sizeof t->value);
}

void damage_glue_tagged_reset(void)
{
    uint32_t entry = g_esp;
    uint32_t local = entry - 0x10u;      /* sub esp, 0x10; esi pushed below it */
    tagged_reset(g_ecx, local);
    g_eax = local + 4u;
    guest_return(0);
}

int damage_writes_tagged_reset(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 0x18); }

/* 0x0001E6D0: when the candidate on offer is the one the slot has kept, forget the kept
 * one: no candidate, no word, an empty value (tagged_reset, 0x0001E3C0, jumped to with
 * the stack as it stands: the empty value's three words come from it). Returns whether
 * it was forgotten. */
#define TAGGED_RESET_VA 0x0001E3C0u

static bool best_slot_forget_offered(const BestSlot *s, uint32_t self)
{
    if (!s->offered_va || !s->best_va || s->offered_va != s->best_va)
        return false;
    guest_tail_jump(TAGGED_RESET_VA, self + (uint32_t)offsetof(BestSlot, best_va));
    return true;
}

/* thiscall, no arguments; the reset, when it runs, returns to the caller itself. eax is
 * residue that differs by path; the only caller (0x0001B300) overwrites it at once, so
 * it is left alone. */
void damage_glue_best_slot_forget_offered(void)
{
    if (!best_slot_forget_offered(GUEST(const BestSlot, g_ecx), g_ecx))
        guest_return(0);
}

/* the kept candidate, its word and its value, whether or not they are reset */
int damage_writes_best_slot_forget_offered(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(BestSlot, best_va),
                           2u * (uint32_t)sizeof(uint32_t) + (uint32_t)sizeof(Tagged));
}
