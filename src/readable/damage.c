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

/* 0x000595B0, 0x00059510: a gauge that fills up again: construct it for an owner, whose configuration gives
 * the rates (over ones it starts with), and have it fill at its ordinary rate again, after the full wait. */
#define GAUGE_INIT_VA          0x0009D2B0u    /* both: thiscall (owner) */
#define GAUGE_CONFIGURE_VA     0x0009D2D0u    /* the size and the rate, when the owner is of the kind that has them */
#define GAUGE_VECTOR_ALLOC_VA  0x0006B6F0u    /* cdecl (bytes) */
enum { GAUGE_VECTOR_CAPACITY = 7 };
typedef struct {
    uint32_t owner;
    Gauge    gauge;              /* +0x04  its unknown_0x04 is how fast it fills */
    uint8_t  is_filling;         /* +0x18 */
    uint8_t  unknown_0x19[3];
    int32_t  count, capacity;    /* +0x1C  a vector of dwords */
    uint32_t block;
    uint32_t wait;               /* +0x28  from here on floats, copied as bits */
    uint32_t rate[3];            /* +0x2C  the first is the ordinary one */
    uint32_t wait_length;        /* +0x38 */
    uint32_t zero_0x3C, unknown_0x40, zero_0x44;
} FillingGauge;
typedef struct {
    uint8_t  unknown_0x00[0x198];
    uint32_t rate[3];            /* +0x198 */
    uint32_t unknown_0x1A4;
    uint32_t wait_length;        /* +0x1A8 */
} FillingGaugeConfig;
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t config; } FillingGaugeOwner;         /* +0x1C */
_Static_assert(offsetof(FillingGauge, is_filling) == 0x18, "FillingGauge layout");
_Static_assert(offsetof(FillingGauge, rate) == 0x2C, "FillingGauge layout");
_Static_assert(sizeof(FillingGauge) == 0x48, "FillingGauge size");
_Static_assert(offsetof(FillingGaugeConfig, wait_length) == 0x1A8, "FillingGaugeConfig layout");

static uint32_t float_as_word(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static void filling_gauge_construct(uint32_t self, uint32_t owner)
{
    FillingGauge *g = GUEST(FillingGauge, self);
    const uint32_t gauge = self + (uint32_t)offsetof(FillingGauge, gauge);
    const uint32_t bytes = GAUGE_VECTOR_CAPACITY * (uint32_t)sizeof(uint32_t);
    const float *one = GUEST(const float, GAME_FLOAT_1_VA);

    g->owner = owner;
    guest_thiscall(GAUGE_INIT_VA, gauge, 1, &owner);
    g->is_filling = 1;
    g->count = 0;
    g->capacity = GAUGE_VECTOR_CAPACITY;
    g->block = guest_thiscall(GAUGE_VECTOR_ALLOC_VA, gauge, 1, &bytes);
    g->wait = 0;
    g->rate[0] = float_as_word(0.001f);
    g->rate[1] = float_as_word(0.1f);
    g->rate[2] = float_as_word(0.006f);
    g->wait_length = float_as_word(2.0f);
    g->zero_0x3C = 0;
    g->zero_0x44 = 0;
    guest_thiscall(GAUGE_CONFIGURE_VA, gauge, 1, &owner);
    if (!g->gauge.flags)
        g->gauge.value = x87_float_copy(*one > g->gauge.max ? g->gauge.max : *one);
    const FillingGaugeConfig *config = GUEST(const FillingGaugeConfig, GUEST(const FillingGaugeOwner, owner)->config);
    memcpy(g->rate, config->rate, sizeof g->rate);
    g->wait_length = config->wait_length;
}

/* thiscall (owner), ret 4, four saved registers; the object is the result */
void damage_glue_filling_gauge_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx, owner = guest_arg(0);
    g_esp = entry - 16u;
    filling_gauge_construct(self, owner);
    g_esp = entry;
    g_eax = self;
    guest_return(4);
}

/* the object, and the vector's block, which is left as it comes */
int memory_alloc_16_object_writes(GuestRange *out, int max, int n, uint32_t size);      /* memory.c */
int damage_writes_filling_gauge_construct(GuestRange *out, int max)
{
    return memory_alloc_16_object_writes(out, max, add_write_range(out, max, 0, g_ecx, sizeof(FillingGauge)),
                                         GAUGE_VECTOR_CAPACITY * (uint32_t)sizeof(uint32_t));
}

static void filling_gauge_wait(FillingGauge *g)
{
    g->is_filling = 1;
    memcpy(&g->gauge.unknown_0x04, &g->rate[0], sizeof(uint32_t));
    g->wait = g->wait_length;
}

/* thiscall, plain ret; no caller reads a result */
void damage_glue_filling_gauge_wait(void)
{
    filling_gauge_wait(GUEST(FillingGauge, g_ecx));
    guest_return(0);
}
int damage_writes_filling_gauge_wait(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, sizeof(FillingGauge));
}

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

/* The same object as an ability keeper: beside the candidate on offer (+0x18) and the best one (+0x48) it
 * has the ability in use (+0x30) and one to fall back on (+0x60), each {ability, where it is described,
 * tagged value}. The keeper's vtable makes an ability from the name its description starts with. */
#define TAGGED_COPY_VA 0x0001E280u           /* thiscall (from) */
typedef struct { uint32_t ability, description; Tagged value; } KeptAbility;
typedef struct {
    uint32_t    vtable;
    uint8_t     unknown_0x04[0x2C];
    KeptAbility in_use;          /* +0x30 */
    KeptAbility best;            /* +0x48 */
    KeptAbility fallback;        /* +0x60 */
} AbilityKeeper;
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t find; } AbilityKeeperVtable;         /* +0x08: (name) -> ability, 0 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t accepts; } KeptAbilityVtable;        /* +0x30: (tagged value) -> bool */
_Static_assert(offsetof(AbilityKeeper, best) == offsetof(BestSlot, best_va), "AbilityKeeper layout");
_Static_assert(offsetof(AbilityKeeper, fallback) == 0x60, "AbilityKeeper layout");
_Static_assert(offsetof(AbilityKeeperVtable, find) == 0x08, "AbilityKeeperVtable layout");
_Static_assert(offsetof(KeptAbilityVtable, accepts) == 0x30, "KeptAbilityVtable layout");

static uint32_t ability_find(uint32_t keeper_va, uint32_t description)
{
    const uint32_t name = GUEST_U32(description);
    const AbilityKeeperVtable *vtable = GUEST(const AbilityKeeperVtable, GUEST(const AbilityKeeper, keeper_va)->vtable);
    return guest_thiscall(vtable->find, keeper_va, 1, &name);
}

static bool ability_accepts(uint32_t ability, uint32_t value)
{
    return (uint8_t)guest_thiscall(GUEST(const KeptAbilityVtable, GUEST_U32(ability))->accepts, ability, 1, &value) != 0;
}

/* 0x0001E4E0: put the ability a description names in use, with a value, if there is one and it accepts
 * the value; otherwise the fallback, whatever that holds. Returns whether it was the one asked for. */
static bool ability_use(uint32_t keeper_va, uint32_t description, uint32_t value)
{
    AbilityKeeper *keeper = GUEST(AbilityKeeper, keeper_va);
    guest_thiscall(TAGGED_RESET_VA, keeper_va + (uint32_t)offsetof(AbilityKeeper, in_use), 0, NULL);
    if (description) {
        const uint32_t ability = ability_find(keeper_va, description);
        keeper->in_use.ability = ability;
        if (ability && ability_accepts(ability, value)) {
            keeper->in_use.description = description;
            guest_thiscall(TAGGED_COPY_VA, keeper_va + (uint32_t)offsetof(AbilityKeeper, in_use.value), 1, &value);
            return true;
        }
    }
    keeper->in_use = keeper->fallback;
    return false;
}

/* thiscall (description, value), ret 8, four saved registers; al. Finding an ability may make one:
 * objects_writes_decline, for both. */
void damage_glue_ability_use(void)
{
    const uint32_t entry = g_esp, description = guest_arg(0), value = guest_arg(1);
    g_esp = entry - 16u;
    g_eax = ability_use(g_ecx, description, value) ? 1u : 0u;
    g_esp = entry;
    guest_return(8);
}

/* 0x0001E5D0: make the ability a description names the fallback, with a value, if there is one and it
 * accepts the value; otherwise the fallback stays. Returns whether it changed. */
static bool ability_set_fallback(uint32_t keeper_va, uint32_t description, uint32_t value)
{
    AbilityKeeper *keeper = GUEST(AbilityKeeper, keeper_va);
    const uint32_t ability = description ? ability_find(keeper_va, description) : 0;
    if (!ability || !ability_accepts(ability, value))
        return false;
    guest_thiscall(TAGGED_RESET_VA, keeper_va + (uint32_t)offsetof(AbilityKeeper, fallback), 0, NULL);
    keeper->fallback.ability = ability;
    keeper->fallback.description = description;
    guest_thiscall(TAGGED_COPY_VA, keeper_va + (uint32_t)offsetof(AbilityKeeper, fallback.value), 1, &value);
    return true;
}

/* thiscall (description, value), ret 8, four saved registers at the reset; al */
void damage_glue_ability_set_fallback(void)
{
    const uint32_t entry = g_esp, description = guest_arg(0), value = guest_arg(1);
    g_esp = entry - 16u;
    g_eax = ability_set_fallback(g_ecx, description, value) ? 1u : 0u;
    g_esp = entry;
    guest_return(8);
}

/* 0x0001E630: give an ability keeper its first fallback: the ability the configuration of its owner names,
 * if it names one there is a description of, and otherwise the default one. The value that goes with it is
 * empty but for its tag. Returns whether the one from the configuration was taken; after the default one it
 * is always no. */
#define RESOURCE_SYSTEM_VA         0x000DAAF0u   /* () -> the resource system */
#define TAG_SET_TO_ONE_VA          0x00041730u   /* thiscall () -> this: set_first_to_one */
#define TAG_LET_GO_VA              0x00029B30u   /* thiscall (): does nothing */
#define ABILITY_SET_FALLBACK_VA    0x0001E5D0u   /* thiscall (description, value) -> bool */
#define ABILITY_DESCRIPTION_TYPE   0xBC1CE62Du
#define ABILITY_DESCRIPTION_USUAL  0xC9EF9119u
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t find; } ResourceSystemVtable;        /* +0x10: (type, name) */
typedef struct { uint8_t unknown_0x00[0x42C]; uint32_t fallback; } AbilityOwnerConfig;     /* +0x42C: a name, or 0 */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t config; } AbilityOwner;              /* +0x1C */
typedef struct { uint32_t vtable, owner; } OwnedKeeper;                                    /* +0x04 */
_Static_assert(offsetof(ResourceSystemVtable, find) == 0x10, "ResourceSystemVtable layout");
_Static_assert(offsetof(AbilityOwnerConfig, fallback) == 0x42C, "AbilityOwnerConfig layout");
_Static_assert(offsetof(AbilityOwner, config) == 0x1C, "AbilityOwner layout");

static uint32_t ability_description_find(uint32_t name)
{
    const uint32_t wanted[2] = { ABILITY_DESCRIPTION_TYPE, name };
    const uint32_t system = guest_thiscall(RESOURCE_SYSTEM_VA, 0, 0, NULL);
    return guest_thiscall(GUEST(const ResourceSystemVtable, GUEST_U32(system))->find, system, 2, wanted);
}

static bool ability_fallback_offer(uint32_t keeper, uint32_t description, uint32_t value_va)
{
    const uint32_t arguments[2] = { description, guest_thiscall(TAG_SET_TO_ONE_VA, value_va, 0, NULL) };
    const bool taken = (uint8_t)guest_thiscall(ABILITY_SET_FALLBACK_VA, keeper, 2, arguments) != 0;
    guest_thiscall(TAG_LET_GO_VA, value_va, 0, NULL);
    return taken;
}

static bool ability_fallback_choose(uint32_t keeper, uint32_t value_va)
{
    const uint32_t owner = GUEST(const OwnedKeeper, keeper)->owner;
    const uint32_t name = GUEST(const AbilityOwnerConfig, GUEST(const AbilityOwner, owner)->config)->fallback;
    const uint32_t description = name ? ability_description_find(name) : 0;
    if (description)
        return ability_fallback_offer(keeper, description, value_va);
    ability_fallback_offer(keeper, ability_description_find(ABILITY_DESCRIPTION_USUAL), value_va);
    return false;
}

/* thiscall, plain ret; al; the tagged value and two saved registers. Looking abilities up may make them:
 * objects_writes_decline. */
void damage_glue_ability_fallback_choose(void)
{
    const uint32_t entry = g_esp, value = entry - (uint32_t)sizeof(Tagged);
    g_esp = value - 8u;
    g_eax = ability_fallback_choose(g_ecx, value) ? 1u : 0u;
    g_esp = entry;
    guest_return(0);
}

/* 0x0001E9B0: a keeper's step: the ability on offer, if there is one, is taken up and is on offer no more; then the one
 * that goes on has its step. The byte at +0x78 is set while abilities may change. */
#define ABILITY_TAKE_UP_VA         0x0001E870u   /* thiscall (ability, description, value *) */
typedef struct { uint8_t unknown_0x00[0x78]; uint8_t is_changing; } ChangingKeeper;        /* +0x78 */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t doing; } DoingKeeper;                /* +0x18  an ability */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t step; } DoneAbilityVtable;           /* +0x18  (dt) */

static void ability_keeper_step(uint32_t keeper_va, uint32_t dt_bits)
{
    const KeptAbility *offered = &GUEST(const AbilityKeeper, keeper_va)->in_use;
    const uint32_t offered_va = keeper_va + (uint32_t)offsetof(AbilityKeeper, in_use);
    if (offered->ability) {
        const uint32_t take[3] = { offered->ability, offered->description,
                                   offered_va + (uint32_t)offsetof(KeptAbility, value) };
        guest_thiscall(ABILITY_TAKE_UP_VA, keeper_va, 3, take);
        guest_thiscall(TAGGED_RESET_VA, offered_va, 0, NULL);
    }
    const uint32_t doing = GUEST(const DoingKeeper, keeper_va)->doing;
    GUEST(ChangingKeeper, keeper_va)->is_changing = 1;
    guest_thiscall(GUEST(const DoneAbilityVtable, GUEST_U32(doing))->step, doing, 1, &dt_bits);
    GUEST(ChangingKeeper, keeper_va)->is_changing = 0;
}

/* thiscall (dt), ret 4, two saved registers; the one caller reads no result: objects_writes_decline */
void damage_glue_ability_keeper_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 8u;
    ability_keeper_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}


/* 0x00015820: make a damage record: how much, from whom, of what kind, with a handle (or 0) that must name
 * something: its second word 0 is a fatal error. The four vectors start as the zero vector, the flag at +0x24
 * and the one at +0x40 as 0. */
#define DAMAGE_ZERO_VECTOR_VA 0x00278BECu   /* set when the game starts */
#define DAMAGE_FATAL_ERROR_VA 0x000D75A0u   /* (code): does not come back */
enum { DAMAGE_HANDLE_IS_EMPTY = 0x6F };
typedef struct { uint32_t unknown_0x00[2], id, held; } DamageHandle;                       /* +0x08, +0x0C */
typedef struct { float amount; uint32_t source_va, handle_va; int32_t kind; uint8_t flag; } DamageInit;

static void damage_record_init(DamageRecord *record, const DamageInit *init)
{
    const DamageVec3 *zero = GUEST(const DamageVec3, DAMAGE_ZERO_VECTOR_VA);
    record->amount = init->amount;
    record->source_va = init->source_va;
    record->kind = init->kind;
    record->vec_0x0C = record->vec_0x18 = record->vec_0x28 = record->vec_0x34 = *zero;
    record->flag_0x24 = record->flag_0x40 = 0;
    record->flag_0x25 = init->flag;
    record->handle_0x44 = record->handle_0x48 = record->handle_va = 0;
    if (init->handle_va) {
        const DamageHandle *handle = GUEST(const DamageHandle, init->handle_va);
        const uint32_t error = DAMAGE_HANDLE_IS_EMPTY;
        if (!handle->held)
            guest_call(DAMAGE_FATAL_ERROR_VA, 0, 0, 1, &error);
        record->handle_0x44 = handle->id;
        record->handle_0x48 = handle->held;
        record->handle_va = init->handle_va;
    }
}

/* thiscall (amount, source, handle, kind, flag), ret 0x14; returns the record */
void damage_glue_damage_record_init(void)
{
    const uint32_t record = g_ecx;
    const DamageInit init = { *GUEST(const float, g_esp + 4u), guest_arg(1), guest_arg(2), (int32_t)guest_arg(3),
                              (uint8_t)guest_arg(4) };
    damage_record_init(GUEST(DamageRecord, record), &init);
    g_eax = record;
    guest_return(20);
}

/* The record alone. The fatal error is not run twice. */
int damage_writes_damage_record_init(GuestRange *out, int max)
{
    const uint32_t handle = guest_arg(2);
    if (handle && !GUEST(const DamageHandle, handle)->held)
        return -1;
    return add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(DamageRecord));
}


/* 0x0001E870: change the ability a keeper runs: end the one that runs (the character is told "_deactivate" and it is
 * offered as the best one), then begin the new one with its value (the character is told "_activate"), and tell the
 * scripts of the change by both names. The byte at +0x78 is set while it does so. */
#define ABILITY_OFFER_VA          0x0001E330u   /* thiscall (): best_slot_offer */
#define EVENT_NAME_CRC_VA         0x000D54A0u   /* registers: string, starting value */
#define EVENT_DEACTIVATE_VA       0x0022736Cu   /* "_deactivate" */
#define EVENT_ACTIVATE_VA         0x00227360u   /* "_activate" */
#define NO_ABILITY_NAME_VA        0x00226E4Cu   /* "" */
#define SCRIPTS_TELL_CHANGE_VA    0x000304D0u   /* thiscall on the scripts: (character's id, old name, new name) */
#define SCRIPTS_TELLER_VA         0x0025AB58u   /* -> what tells them */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t begin, end; } RunAbilityVtable;      /* +0x10: (description), +0x14: () */
typedef struct { uint32_t vtable, character, info; } RunAbility;                           /* +0x04, +0x08 */
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t crc, name; } RunAbilityInfo;         /* +0x08 of the name, +0x0C the text */
typedef struct { uint8_t unknown_0x00[0x6C]; uint32_t event; } AbilityCharacterVtable;     /* +0x6C: (event, 0, 0, 0, 1, 0) */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t script_id; } AbilityCharacter;       /* +0x24 */
typedef struct {
    uint32_t    vtable, character;
    uint8_t     unknown_0x08[0x10];
    KeptAbility running;         /* +0x18  the one BestSlot has on offer */
    uint8_t     unknown_0x30[0x48];
    uint8_t     changing;        /* +0x78 */
} RunningKeeper;
_Static_assert(offsetof(RunAbilityVtable, end) == 0x14, "RunAbilityVtable layout");
_Static_assert(offsetof(RunAbilityInfo, name) == 0x0C, "RunAbilityInfo layout");
_Static_assert(offsetof(AbilityCharacterVtable, event) == 0x6C, "AbilityCharacterVtable layout");
_Static_assert(offsetof(AbilityCharacter, script_id) == 0x24, "AbilityCharacter layout");
_Static_assert(offsetof(RunningKeeper, running) == offsetof(BestSlot, offered_va), "RunningKeeper layout");
_Static_assert(offsetof(RunningKeeper, changing) == 0x78, "RunningKeeper layout");

/* The event's name is the ability's with `suffix` after it. */
static void ability_tell_character(uint32_t ability_va, uint32_t suffix)
{
    const RunAbility *ability = GUEST(const RunAbility, ability_va);
    const uint32_t character = ability->character, seed = GUEST(const RunAbilityInfo, ability->info)->crc;
    const uint32_t event = GUEST(const AbilityCharacterVtable, GUEST_U32(character))->event;
    const uint32_t arguments[6] = { guest_call(EVENT_NAME_CRC_VA, suffix, seed, 0, NULL), 0, 0, 0, 1, 0 };
    guest_thiscall(event, character, 6, arguments);
}

static uint32_t ability_name(uint32_t ability)
{
    return GUEST(const RunAbilityInfo, GUEST(const RunAbility, ability)->info)->name;
}

static const RunAbilityVtable *run_ability_vtable(uint32_t ability)
{
    return GUEST(const RunAbilityVtable, GUEST(const RunAbility, ability)->vtable);
}

static void ability_change(uint32_t keeper_va, uint32_t ability, uint32_t description, uint32_t value, uint32_t local_va)
{
    RunningKeeper *keeper = GUEST(RunningKeeper, keeper_va);
    KeptAbility *next = GUEST(KeptAbility, local_va);
    uint32_t old_name = NO_ABILITY_NAME_VA;

    keeper->changing = 1;
    if (keeper->running.ability) {
        old_name = ability_name(keeper->running.ability);
        guest_thiscall(run_ability_vtable(keeper->running.ability)->end, keeper->running.ability, 0, NULL);
        ability_tell_character(keeper->running.ability, EVENT_DEACTIVATE_VA);
        guest_thiscall(ABILITY_OFFER_VA, keeper_va, 0, NULL);
    }
    *next = (KeptAbility){ ability, description, *GUEST(const Tagged, value) };
    keeper->running = *next;
    guest_thiscall(TAGGED_RESET_VA, local_va, 0, NULL);
    guest_thiscall(TAG_LET_GO_VA, local_va + (uint32_t)offsetof(KeptAbility, value), 0, NULL);
    guest_thiscall(run_ability_vtable(keeper->running.ability)->begin, keeper->running.ability, 1, &keeper->running.description);
    ability_tell_character(keeper->running.ability, EVENT_ACTIVATE_VA);

    const uint32_t new_name = keeper->running.ability ? ability_name(keeper->running.ability) : NO_ABILITY_NAME_VA;
    const uint32_t told[3] = { GUEST(const AbilityCharacter, keeper->character)->script_id, old_name, new_name };
    guest_thiscall(SCRIPTS_TELL_CHANGE_VA, GUEST_U32(SCRIPTS_TELLER_VA), 3, told);
    keeper->changing = 0;
}

/* thiscall (ability, description, value), ret 12; no caller reads a result; seven words of locals, the last six the
 * new {ability, description, value}, and four saved registers. Abilities end and begin: objects_writes_decline. */
void damage_glue_ability_change(void)
{
    const uint32_t entry = g_esp, ability = guest_arg(0), description = guest_arg(1), value = guest_arg(2);
    g_esp = entry - 0x2Cu;
    ability_change(g_ecx, ability, description, value, entry - (uint32_t)sizeof(KeptAbility));
    g_esp = entry;
    guest_return(12);
}


/* ---------------------------------------------------------------- a blast */

/* 0x00079B50, 0x00079BF0: a blast reaches something: a damage record with the blast's centre and the thing's
 * place goes to its damage component, unless the thing is of the kind B405C7B6 and has a flag set. The first
 * takes health and does not push; the second pushes and turns it, away from the centre, and takes none. */
#define BLAST_LEAST_DISTANCE_VA 0x0022C55Cu  /* 1e-6 */
#define BLAST_VEC3_SUB_VA       0x000D4820u  /* registers: out, a; (b): a - b */
#define BLAST_VEC3_LENGTH_VA    0x000D4E40u  /* register: a vec3; -> ST0 */
#define BLAST_RECORD_INIT_VA    0x00015820u  /* thiscall on the record: (amount, source, handle, kind, flag) */
#define BLAST_KIND_WITH_FLAG    0xB405C7B6u
#define BLAST_FLAG_SPARED       0x100u
#define BLAST_KIND_NONE         0xFFFFFFFFu
typedef struct {
    uint32_t take_record;        /* +0x00  (record) */
    uint8_t  unknown_0x04[0x10];
    uint32_t object;             /* +0x14  () -> what it is the damage component of, or 0 */
} BlastTargetVtable;
_Static_assert(offsetof(BlastTargetVtable, object) == 0x14, "BlastTargetVtable layout");
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t is_kind; } BlastedObjectVtable;    /* +0x1C  (kind) -> al */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0xCC]; uint32_t flags; } BlastedObject;   /* +0xD0 */
_Static_assert(offsetof(BlastedObject, flags) == 0xD0, "BlastedObject layout");
typedef struct {
    uint8_t unknown_0x00[0x38];
    float   push_out, push_up;   /* +0x38 */
    float   turn_out, turn_up;   /* +0x40 */
} Blast;
_Static_assert(offsetof(Blast, push_out) == 0x38, "Blast layout");
_Static_assert(offsetof(Blast, turn_up) == 0x44, "Blast layout");
/* what both are given: the thing's place and damage component (registers), and the stack arguments */
typedef struct { uint32_t place, target, blast, amount, centre, handle; uint8_t flag_0x40; } BlastHit;

static void blast_record_begin(const BlastHit *hit, uint32_t record_va, uint32_t amount)
{
    const uint32_t arguments[5] = { amount, hit->blast, hit->handle, BLAST_KIND_NONE, 0 };
    DamageRecord *record = GUEST(DamageRecord, record_va);
    guest_thiscall(BLAST_RECORD_INIT_VA, record_va, 5, arguments);
    record->vec_0x0C = *GUEST(const DamageVec3, hit->centre);
    record->vec_0x18 = *GUEST(const DamageVec3, hit->place);
    record->flag_0x40 = hit->flag_0x40;
}

static void blast_record_give(uint32_t target, uint32_t record_va)
{
    static const uint32_t k_kind = BLAST_KIND_WITH_FLAG;
    const uint32_t object = guest_thiscall(GUEST(const BlastTargetVtable, GUEST_U32(target))->object, target, 0, NULL);
    if (object && (uint8_t)guest_thiscall(GUEST(const BlastedObjectVtable, GUEST_U32(object))->is_kind, object, 1, &k_kind)
        && (GUEST(const BlastedObject, object)->flags & BLAST_FLAG_SPARED))
        return;
    guest_thiscall(GUEST(const BlastTargetVtable, GUEST_U32(target))->take_record, target, 1, &record_va);
}

static void blast_hurt(const BlastHit *hit, uint32_t record_va)
{
    blast_record_begin(hit, record_va, hit->amount);
    blast_record_give(hit->target, record_va);
}

/* With d = place - centre and r = 1 / |d|: push = (d.x r out, d.y r out, up), turn = (-d.y r out, d.x r out, up),
 * each with its own out and up. Nothing for a thing that stands at the centre. The two products r out are made
 * at `scratch`, the original's last argument, one after the other. */
static void blast_push(const BlastHit *hit, uint32_t record_va, uint32_t away_va, float *scratch)
{
    const uint32_t centre = record_va + (uint32_t)offsetof(DamageRecord, vec_0x0C);
    const Blast *blast = GUEST(const Blast, hit->blast);
    const DamageVec3 *away = GUEST(const DamageVec3, away_va);
    DamageRecord *record = GUEST(DamageRecord, record_va);
    blast_record_begin(hit, record_va, 0);
    guest_call(BLAST_VEC3_SUB_VA, away_va, record_va + (uint32_t)offsetof(DamageRecord, vec_0x18), 1, &centre);
    guest_thiscall(BLAST_VEC3_LENGTH_VA, away_va, 0, NULL);
    const double distance = guest_pop_st0();
    if (!(distance > *GUEST(const float, BLAST_LEAST_DISTANCE_VA)))
        return;
    const double per_distance = x87_div(*GUEST(const float, GAME_FLOAT_1_VA), distance);
    record->flag_0x24 = 1;
    *scratch = (float)x87_mul(per_distance, blast->push_out);
    record->vec_0x28.x = (float)x87_mul(away->x, *scratch);
    record->vec_0x28.y = (float)x87_mul(away->y, *scratch);
    record->vec_0x28.z = blast->push_up;
    *scratch = (float)x87_mul(per_distance, blast->turn_out);
    record->vec_0x34.x = (float)-x87_mul(away->y, *scratch);
    record->vec_0x34.y = (float)x87_mul(away->x, *scratch);
    record->vec_0x34.z = blast->turn_up;
    blast_record_give(hit->target, record_va);
}

static BlastHit blast_hit_arguments(uint32_t place, uint32_t target, const uint32_t arguments[5])
{
    return (BlastHit){ place, target, arguments[0], arguments[1], arguments[2], arguments[3], (uint8_t)arguments[4] };
}

/* Both: registers (place, damage component), five stack arguments (blast, amount, centre, handle, a flag's byte),
 * ret 0x14; the record is the highest local, and the callers read no result. What takes the record may be of any
 * class: damage_writes_blast declines. */
void damage_glue_blast_hurt(void)
{
    const uint32_t entry = g_esp;
    const uint32_t arguments[5] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3), guest_arg(4) };
    const BlastHit hit = blast_hit_arguments(g_ecx, g_edx, arguments);
    g_esp = entry - 0x58u;
    blast_hurt(&hit, entry - (uint32_t)sizeof(DamageRecord));
    g_esp = entry;
    guest_return(20);
}
void damage_glue_blast_push(void)
{
    const uint32_t entry = g_esp;
    const uint32_t arguments[5] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3), guest_arg(4) };
    const BlastHit hit = blast_hit_arguments(g_ecx, g_edx, arguments);
    g_esp = entry - 0x74u;
    blast_push(&hit, entry - (uint32_t)sizeof(DamageRecord), entry - 0x68u, GUEST(float, entry + 0x14u));
    g_esp = entry;
    guest_return(20);
}
int damage_writes_blast(GuestRange *out, int max) { (void)out; (void)max; return -1; }
