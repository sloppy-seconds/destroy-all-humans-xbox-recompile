/*
 * Timers, countdowns, ramps and eased channels.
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


/* 0x0006DC80: a cooldown: when the world clock has moved on by at least the
 * interval since the last trigger, restart it and return true. x87: the
 * difference is rounded to the precision control, and a NaN difference
 * counts as "not yet". *status = the x87 status word of the compare, taken
 * with the clock still on the x87 stack (the glue puts it in eax). */
typedef struct {
    uint8_t unknown_0x00[0x54];
    float   interval;            /* +0x54 */
    float   last;                /* +0x58 */
} Cooldown;
_Static_assert(offsetof(Cooldown, interval) == 0x54, "Cooldown layout");
_Static_assert(offsetof(Cooldown, last) == 0x58, "Cooldown layout");

static bool cooldown_elapsed(Cooldown *c, uint16_t *status)
{
    double now = world()->now;
    double diff = x87_round(now - (double)c->last);
    uint16_t cc;
    guest_push_st0(now);
    cc = x87_compare(diff, c->interval);
    *status = x87_status_word();
    guest_pop_st0();
    if (cc & X87_C0)
        return false;
    c->last = (float)now;
    return true;
}

void timing_glue_cooldown_elapsed(void)
{
    uint16_t sw;
    bool elapsed = cooldown_elapsed(GUEST(Cooldown, g_ecx), &sw);
    /* eax: the world pointer's upper half, the status word's high byte, the
     * answer in al */
    g_eax = (world_va() & 0xFFFF0000u) | (sw & 0xFF00u) | elapsed;
    guest_return(0);
}

int timing_writes_ecx_58_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x58u, 4); }
/* 0x0005BC30: blend toward a target. k = clamp(rate * scale, lo, 1), lo the
 * constant at 0x00225C20 and 1 the one at 0x00225C28: a product at or below
 * lo, or NaN, gives lo. Then
 *     value = (1 - k) value + k target
 * x87, every step rounded to the precision control. The product is stored
 * over the rate's own argument slot (kept). Returns the x87 status word the
 * original leaves in ax: from the first compare when k is lo, else from the
 * second (taken with the product still pushed). */
typedef struct {
    float value;                 /* +0x00 */
    float k;                     /* +0x04 */
    float scale;                 /* +0x08 */
} Blend;

static uint16_t blend_toward(Blend *b, float target, float *rate_slot)
{
    float t = (float)x87_round((double)*rate_slot * b->scale);
    double k;
    uint16_t cc, sw;
    *rate_slot = t;
    cc = x87_compare(CONST_225C20_F, t);
    sw = x87_status_word();
    if ((cc & (X87_C0 | X87_C2)) != X87_C0) {            /* lo >= t, or NaN */
        k = CONST_225C20_F;
    } else {
        guest_push_st0(t);
        cc = x87_compare(t, CONST_225C28_F);
        sw = x87_status_word();
        guest_pop_st0();
        k = (cc & (X87_C0 | X87_C3)) ? (double)t : (double)CONST_225C28_F;
    }
    b->k = (float)k;
    {
        double keep = x87_round(x87_sub(1.0, k) * b->value);
        double take = x87_mul(k, target);
        b->value = (float)x87_add(keep, take);
    }
    return sw;
}

void timing_glue_blend_toward(void)
{
    uint16_t sw = blend_toward(GUEST(Blend, g_ecx), *GUEST(float, g_esp + 4u), GUEST(float, g_esp + 8u));
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(8);
}

int leaves_writes_ecx_8(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 8); }

/* 0x00017ED0: a timer that, once run out, drives a value. While the timer
 * is not below lo (0x00225C20) it counts down by dt. Once below (or NaN):
 *     value = clamp(dt * rate + value, lo, max)
 * at or below lo, or NaN, gives lo; above max gives max (a NaN against max
 * keeps the value). x87, rounded to the precision control. Returns the
 * status word the original leaves in ax (taken with the value still pushed
 * on the driving path); *drove says which path ran. */
typedef struct {
    float    value;              /* +0x00 */
    uint32_t max;                /* +0x04  float bits */
    float    timer;              /* +0x08 */
    float    rate;               /* +0x0C */
} TimerDrive;

static uint16_t timer_then_drive(TimerDrive *o, double dt, bool *drove)
{
    uint16_t cc = x87_compare(o->timer, CONST_225C20_F), sw;
    float max;
    double v;
    *drove = (cc & X87_C0) != 0;
    if (!*drove) {
        o->timer = (float)x87_round((double)o->timer - dt);
        return x87_status_word();
    }
    memcpy(&max, &o->max, 4);
    v = x87_round(x87_mul(dt, o->rate) + o->value);
    cc = x87_compare(CONST_225C20_F, v);
    if ((cc & (X87_C0 | X87_C2)) != X87_C0)              /* lo >= v, or NaN */
        v = CONST_225C20_F;
    guest_push_st0(v);
    cc = x87_compare(v, max);
    sw = x87_status_word();
    guest_pop_st0();
    if (!(cc & (X87_C0 | X87_C3)))                       /* v > max */
        v = max;
    o->value = (float)v;
    return sw;
}

void timing_glue_timer_then_drive(void)
{
    TimerDrive *o = GUEST(TimerDrive, g_ecx);
    uint32_t max_bits = o->max;
    bool drove;
    uint16_t sw = timer_then_drive(o, *GUEST(float, g_esp + 4u), &drove);
    /* the status word over the caller's upper half (countdown) or over
     * max's (driving) */
    g_eax = ((drove ? max_bits : g_eax) & 0xFFFF0000u) | sw;
    guest_return(4);
}

int leaves_writes_ecx_12(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, 12); }
/* 0x000F1800: flip a two-state phase and restart its timer. Returns the
 * new phase. */
typedef struct {
    uint8_t  unknown_0x00[0x30];
    uint32_t phase;              /* +0x30  0 or 1 */
    uint32_t timer;              /* +0x34 */
} Phase30;
_Static_assert(offsetof(Phase30, phase) == 0x30, "Phase30 layout");

static uint32_t phase_flip(Phase30 *o)
{
    o->phase = (o->phase - 1u) & 1u;
    o->timer = 0;
    return o->phase;
}

void timing_glue_phase_flip(void) { g_eax = phase_flip(GUEST(Phase30, g_ecx)); guest_return(0); }

int timing_writes_ecx_30_8(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x30u, 8); }
/* 0x000B0BF0: ramp a value by dt: up toward 1.0 (0x00225C28) while rising,
 * down toward 0.0 (0x00225C20) otherwise, clamped at that end. x87, rounded
 * to the precision control; NaN is stored as it is. Returns the status
 * word the original leaves in ax (taken with the value pushed). */
typedef struct {
    uint8_t unknown_0x00[0x28];
    float   value;               /* +0x28 */
    uint8_t rising;              /* +0x2C */
} Ramp;
_Static_assert(offsetof(Ramp, value) == 0x28, "Ramp layout");
_Static_assert(offsetof(Ramp, rising) == 0x2C, "Ramp layout");

static uint16_t ramp_28(Ramp *r, double dt)
{
    bool up = r->rising != 0;
    double v = up ? x87_add(dt, r->value) : x87_round((double)r->value - dt);
    uint16_t cc, sw;
    guest_push_st0(v);
    cc = x87_compare(v, up ? CONST_225C28_F : CONST_225C20_F);
    sw = x87_status_word();
    guest_pop_st0();
    if (up && !(cc & (X87_C0 | X87_C3)))                    /* v > 1 */
        v = CONST_225C28_F;
    else if (!up && (cc & (X87_C0 | X87_C2)) == X87_C0)     /* v < 0 */
        v = CONST_225C20_F;
    r->value = (float)v;
    return sw;
}

void timing_glue_ramp_28(void)
{
    uint16_t sw = ramp_28(GUEST(Ramp, g_ecx), *GUEST(float, g_esp + 4u));
    g_eax = (g_eax & 0xFFFF0000u) | sw;
    guest_return(4);
}

int timing_writes_ecx_28_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x28u, 4); }

/* 0x000F3EC0: accumulated += rate * dt, SSE single. */
static void accumulate_858(HeightCrossing *o, float dt) { o->accumulated = o->rate * dt + o->accumulated; }

void timing_glue_accumulate_858(void) { accumulate_858(GUEST(HeightCrossing, g_ecx), *GUEST(float, g_esp + 4u)); guest_return(4); }

int timing_writes_ecx_858_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x858u, 4); }

/* 0x000E9060: flip a byte phase ((b - 1) & 1). Returns the new phase. */
typedef struct { uint8_t unknown_0x00[0x450]; uint8_t phase; } Phase450;          /* +0x450 */
_Static_assert(offsetof(Phase450, phase) == 0x450, "Phase450 layout");

static uint8_t phase_flip_450(Phase450 *o)
{
    o->phase = (uint8_t)((o->phase - 1u) & 1u);
    return o->phase;
}

void timing_glue_phase_flip_450(void) { g_eax = (g_eax & ~0xFFu) | phase_flip_450(GUEST(Phase450, g_ecx)); guest_return(0); }

int timing_writes_ecx_450_1(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x450u, 1); }

/* Frame timing: the frame time, the step a frame advances by, and a
 * countdown that raises a flag when it runs out. */
#define FRAME_TIME_A_VA    0x002329CCu
#define FRAME_TIME_B_VA    0x00225E24u
#define DT_CAP_VA          0x002262F8u
#define TIMING_SINK_HOLDER 0x002745B4u

typedef struct {
    uint32_t unknown_0x00;
    float    frame_time;         /* +0x04 */
    uint32_t unknown_0x08[2];
    float    step;               /* +0x10 */
    uint8_t  unknown_0x14[0x303C - 0x14];
    uint8_t  expired;            /* +0x303C */
    uint8_t  use_dt;             /* +0x303D  step by the measured dt */
    uint8_t  unknown_0x303E[2];
    uint32_t countdown;          /* +0x3040 */
} FrameTiming;
_Static_assert(offsetof(FrameTiming, step) == 0x10, "FrameTiming layout");
_Static_assert(offsetof(FrameTiming, expired) == 0x303C, "FrameTiming layout");
_Static_assert(offsetof(FrameTiming, countdown) == 0x3040, "FrameTiming layout");

/* The object *0x002745B4: a counter at +0x2C00 is reset every frame. */
typedef struct { uint8_t unknown_0x0000[0x2C00]; uint32_t counter; } TimingSink;
_Static_assert(offsetof(TimingSink, counter) == 0x2C00, "TimingSink layout");

/* 0x001049F0: set up frame timing. The frame time is one of two constants,
 * picked by the settings. The step is then min(dt, cap) when stepping by
 * dt (x87: cap unless cap > dt; NaN gives cap), otherwise 1 / frame time,
 * times the settings' multiplier when that is above 1 -- the multiplier is
 * stored over dt's stack slot first (kept). Finally the timing sink's
 * counter is reset. */
static void frame_timing_setup(FrameTiming *t, uint32_t *dt_slot)
{
    float f = *GUEST(float, lod_globals()->alternate_frame_time ? FRAME_TIME_A_VA : FRAME_TIME_B_VA);
    double step;
    t->frame_time = f;
    if (t->use_dt) {
        float cap = *GUEST(float, DT_CAP_VA), dt;
        memcpy(&dt, dt_slot, 4);
        step = (x87_compare(cap, dt) & (X87_C0 | X87_C3)) ? cap : dt;
    } else {
        int32_t n = lod_globals()->frame_multiplier;
        step = x87_round(CONST_225C28_F / (double)f);
        *dt_slot = (uint32_t)n;
        if (n > 1)
            step = x87_round(step * (double)n);
    }
    t->step = (float)step;
    GUEST(TimingSink, GUEST_U32(TIMING_SINK_HOLDER))->counter = 0;
}

void timing_glue_frame_timing_setup(void)
{
    FrameTiming *t = GUEST(FrameTiming, g_ecx);
    frame_timing_setup(t, GUEST(uint32_t, g_esp + 4u));
    g_eax = GUEST_U32(TIMING_SINK_HOLDER);
    guest_return(4);
}

int timing_writes_frame_timing_setup(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + 4u, 0x10);
    return add_write_range(out, max, n, GUEST_U32(TIMING_SINK_HOLDER) + 0x2C00u, 4);
}

/* 0x00104C00: count down when running; reaching 0 sets the expired flag.
 * The argument is unused. Returns the counter as left. */
static uint32_t countdown_3040(FrameTiming *t)
{
    if (t->countdown) {
        t->countdown--;
        if (!t->countdown)
            t->expired = 1;
    }
    return t->countdown;
}

void timing_glue_countdown_3040(void) { g_eax = countdown_3040(GUEST(FrameTiming, g_ecx)); guest_return(4); }

int timing_writes_ecx_303c_8(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x303Cu, 8); }

/* 0x00022230: count the three global timers at 0x00245660 down by dt (x87,
 * rounded). */
#define GLOBAL_TIMERS_VA 0x00245660u

static void global_timers_sub(double dt)
{
    float *timer = GUEST(float, GLOBAL_TIMERS_VA);
    for (int i = 0; i < 3; i++)
        timer[i] = (float)x87_round((double)timer[i] - dt);
}

void timing_glue_global_timers_sub(void) { global_timers_sub(*GUEST(float, g_esp + 4u)); guest_return(4); }

int timing_writes_global_timers(GuestRange *out, int max) { return add_write_range(out, max, 0, GLOBAL_TIMERS_VA, 12); }

/* 0x0009D320: grow a value toward its limit while it is below it and not
 * held: value := clamp(dt * rate + value, 0.0, limit) (0.0 is the constant
 * 0x00225C20; at or below it, or NaN, gives it; above the limit gives the
 * limit). The limit is stored over dt's stack slot first (kept). x87,
 * rounded. "Below" is an x87 compare, so NaN counts.
 *
 * The result says which way it went; *status is the status word the
 * original leaves in ax (the first compare's at the limit, the last one's,
 * taken with the value pushed, after growing). */
typedef struct {
    uint32_t unknown_0x00;
    float    rate;               /* +0x04 */
    float    value;              /* +0x08 */
    float    limit;              /* +0x0C */
    uint32_t hold;               /* +0x10 */
} Grower;

typedef enum { GROW_AT_LIMIT, GROW_HELD, GROW_GREW } GrowResult;

static GrowResult grow_to_limit(Grower *g, uint32_t *dt_slot, uint16_t *status)
{
    uint16_t cc = x87_compare(g->value, g->limit);
    float dt;
    double v;
    *status = x87_status_word();
    if (!(cc & X87_C0))
        return GROW_AT_LIMIT;
    if (g->hold)
        return GROW_HELD;
    memcpy(&dt, dt_slot, 4);
    v = x87_round(x87_round((double)dt * g->rate) + g->value);
    memcpy(dt_slot, &g->limit, 4);
    if ((x87_compare(CONST_225C20_F, v) & (X87_C0 | X87_C2)) != X87_C0)
        v = CONST_225C20_F;
    guest_push_st0(v);
    cc = x87_compare(v, g->limit);
    *status = x87_status_word();
    guest_pop_st0();
    if (!(cc & (X87_C0 | X87_C3)))
        v = g->limit;
    g->value = (float)v;
    return GROW_GREW;
}

void timing_glue_grow_to_limit(void)
{
    Grower *g = GUEST(Grower, g_ecx);
    uint16_t sw;
    uint32_t limit_bits;
    switch (grow_to_limit(g, GUEST(uint32_t, g_esp + 4u), &sw)) {
    case GROW_AT_LIMIT:
        g_eax = (g_eax & 0xFFFF0000u) | sw;
        break;
    case GROW_HELD:
        g_eax = g->hold;
        break;
    case GROW_GREW:
        memcpy(&limit_bits, &g->limit, 4);
        g_eax = (limit_bits & 0xFFFF0000u) | sw;
        break;
    }
    guest_return(4);
}

int timing_writes_ecx_8_4(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 8u, 4); }

/* 0x000CFE90: retarget a value to x over time t. Given time (t above the
 * epsilon at 0x00232A1C) it eases: rate := (x - start) / t, and the
 * "heading for zero" bit is set when the flag is set and x is below the
 * epsilon. Otherwise (a NaN t included) it jumps: start := x, rate := 0.
 * Either way the target is x. SSE single. Returns whether it eases. */
#define RETARGET_EPSILON_VA 0x00232A1Cu
enum { RETARGET_TO_ZERO = 0x20 };

typedef struct {
    uint8_t unknown_0x00[0x20];
    float   start;               /* +0x20 */
    float   target;              /* +0x24 */
    float   rate;                /* +0x28 */
    uint8_t unknown_0x2C[0x1A];
    uint8_t flags;               /* +0x46 */
} Retarget;
_Static_assert(offsetof(Retarget, rate) == 0x28, "Retarget layout");
_Static_assert(offsetof(Retarget, flags) == 0x46, "Retarget layout");

static bool retarget(Retarget *r, float x, float t, bool to_zero)
{
    float eps = *GUEST(float, RETARGET_EPSILON_VA);
    bool eases = t > eps;
    if (eases) {
        r->rate = (x - r->start) / t;
        if (to_zero && eps > x)
            r->flags |= RETARGET_TO_ZERO;
        else
            r->flags &= (uint8_t)~RETARGET_TO_ZERO;
    } else {
        r->start = x;
        memset(&r->rate, 0, 4);
    }
    r->target = x;
    return eases;
}

void timing_glue_retarget(void)
{
    uint8_t flag = *GUEST(uint8_t, g_esp + 12u);
    if (retarget(GUEST(Retarget, g_ecx), *GUEST(float, g_esp + 4u), *GUEST(float, g_esp + 8u), flag != 0))
        g_eax = (g_eax & ~0xFFu) | flag; /* residue: al = the flag */
    guest_return(12);
}

int timing_writes_retarget(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + 0x20u, 12);
    return add_write_range(out, max, n, g_ecx + 0x46u, 1);
}

/* 0x000CFF00: put a looping object at a time: time in the loop := fmod(time, the length
 * its definition gives), by the title's fmod (0x000D41B0). */
#define FLOAT_FMOD_VA 0x000D41B0u

typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t definition;         /* +0x40  LoopDefinition * */
    uint8_t  unknown_0x44[0x0C];
    float    loop_time;          /* +0x50 */
} LoopingObject;
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t length_bits; } LoopDefinition;   /* +0x0C, a float */
_Static_assert(offsetof(LoopingObject, definition) == 0x40, "LoopingObject layout");
_Static_assert(offsetof(LoopingObject, loop_time) == 0x50, "LoopingObject layout");
_Static_assert(offsetof(LoopDefinition, length_bits) == 0x0C, "LoopDefinition layout");

static void loop_time_set(LoopingObject *o, uint32_t time_bits)
{
    const uint32_t length_bits = GUEST(const LoopDefinition, o->definition)->length_bits;
    const uint32_t args[2] = { time_bits, length_bits };
    guest_call(FLOAT_FMOD_VA, length_bits, time_bits, 2, args);  /* both also in registers, as the original has them */
    o->loop_time = (float)guest_pop_st0();
}

/* thiscall, one argument (a float); ret 4; one saved register below the call. No result:
 * the only caller (0x000D3B00) overwrites eax at once. */
void timing_glue_loop_time_set(void)
{
    uint32_t entry = g_esp, time_bits = guest_arg(0);
    g_esp = entry - 4u;
    loop_time_set(GUEST(LoopingObject, g_ecx), time_bits);
    g_esp = entry;
    guest_return(4);
}

int timing_writes_loop_time_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(LoopingObject, loop_time), sizeof(float));
}

/* 0x00082340: how long a body has been in the condition it entered at `since`:
 * now - since (x87, rounded) by the world's clock, while that is the later of its two
 * time stamps; else, or with a NaN stamp, 0. Which condition: not yet known. */
typedef struct {
    uint8_t unknown_0x00[0x24];
    float   ended;               /* +0x24 */
    float   since;               /* +0x28 */
} StampPair;
_Static_assert(offsetof(StampPair, ended) == 0x24, "StampPair layout");
_Static_assert(offsetof(StampPair, since) == 0x28, "StampPair layout");

static double time_since_stamp(const StampPair *s)
{
    if (!(s->since > s->ended))
        return *GUEST(const float, GAME_FLOAT_0_VA);
    return x87_sub(world()->now, s->since);
}

/* thiscall, no arguments; the result is on the x87 stack */
void timing_glue_time_since_stamp(void)
{
    double r = time_since_stamp(GUEST(const StampPair, g_ecx));
    guest_return(0);
    guest_return_st0(r);
}

/* ---- the targets an object holds: channels easing toward a value ---- */

/* An item of the object's target list: a key, a kind (low nibble 3 = a channel) and the
 * channel, which is the Retarget block above (zero when it has none). */
typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t key;                /* +0x40 */
    uint32_t kind;               /* +0x44  low nibble 3: the item has a channel */
    uint8_t  unknown_0x48[0x0C];
    uint32_t source;             /* +0x54  a reference to the emitting object (see targets_emit) */
    uint32_t unknown_0x58;
    uint32_t channel;            /* +0x5C  guest address of a Retarget block, or 0 */
} TargetItem;
_Static_assert(offsetof(TargetItem, key) == 0x40, "TargetItem layout");
_Static_assert(offsetof(TargetItem, source) == 0x54, "TargetItem layout");
_Static_assert(offsetof(TargetItem, channel) == 0x5C, "TargetItem layout");

/* The same channel seen with the bias float in front of its start (bias +0x1C). */
typedef struct {
    uint8_t unknown_0x00[0x1C];
    float   bias;                /* +0x1C */
    float   start;               /* +0x20 */
    uint8_t unknown_0x24[0x22];
    uint8_t flags;               /* +0x46 */
} BiasedChannel;
_Static_assert(offsetof(BiasedChannel, bias) == 0x1C, "BiasedChannel layout");
_Static_assert(offsetof(BiasedChannel, flags) == 0x46, "BiasedChannel layout");
enum { BIASED_CHANNEL_SET = 0x02, TARGET_KIND_MASK = 0xF, TARGET_KIND_CHANNEL = 3 };

/* The object: its target list's sentinel sits at +4 (items chained by IntrusiveLink). */
typedef struct {
    uint32_t unknown_0x00;
    IntrusiveLink targets;       /* +0x04  the sentinel */
} TargetHolder;
_Static_assert(offsetof(TargetHolder, targets) == 4, "TargetHolder layout");

/* The channel of item `link` when it is keyed `key` and has one, else 0. */
static uint32_t target_channel_for(uint32_t link, uint32_t key)
{
    const TargetItem *item = GUEST(const TargetItem, GUEST(const IntrusiveLink, link)->item);
    if (item->key != key || (item->kind & TARGET_KIND_MASK) != TARGET_KIND_CHANNEL)
        return 0;
    return item->channel;
}

static uint32_t target_first_link(uint32_t holder)
{
    return GUEST(const TargetHolder, holder)->targets.next;
}

static uint32_t target_sentinel(uint32_t holder)
{
    return holder + (uint32_t)offsetof(TargetHolder, targets);
}

/* What a pass over the targets left for the glue: whether any matched, and the value the
 * original leaves whole in its result register on some paths. */
typedef struct {
    bool     matched;
    bool     has_value;
    uint32_t value;
} TargetPass;

static uint32_t float_bits(float f) { uint32_t b; memcpy(&b, &f, 4); return b; }

/* 0x0010BEB0: retarget every channel of the items keyed `key` to x at once (no easing),
 * or, when add_start is set, to x plus the channel's own start. The value used is left in
 * the slot of the fourth argument and copied to *out when out is not 0. */
static void targets_retarget_now(uint32_t holder, uint32_t key, float x, bool add_start,
                                 uint32_t out, uint32_t *value_slot, TargetPass *pass)
{
    uint32_t end = target_sentinel(holder);
    uint32_t link;
    pass->matched = pass->has_value = false;
    for (link = target_first_link(holder); link != end; link = GUEST(const IntrusiveLink, link)->next) {
        uint32_t channel = target_channel_for(link, key);
        float target = x;
        if (!channel)
            continue;
        if (add_start) {
            target = (float)x87_add(GUEST(const BiasedChannel, channel)->start, x);
            *value_slot = float_bits(target);       /* (the original's scratch) */
        }
        retarget(GUEST(Retarget, channel), target, 0.0f, false);
        if (out)
            GUEST_U32(out) = add_start ? *value_slot : float_bits(x);
        if (add_start && out) {
            pass->has_value = true;
            pass->value = *value_slot;
        }
        pass->matched = true;
    }
}

/* thiscall, (key, x, add_start byte, out pointer or 0); ret 0x10; al = any matched */
void timing_glue_targets_retarget_now(void)
{
    TargetPass pass;
    float x;
    uint32_t bits = guest_arg(1);
    memcpy(&x, &bits, 4);
    targets_retarget_now(g_ecx, guest_arg(0), x, (guest_arg(2) & 0xFF) != 0, guest_arg(3),
                         GUEST(uint32_t, g_esp + 16u), &pass);
    if (pass.has_value)
        g_eax = pass.value;
    g_eax = (g_eax & ~0xFFu) | (pass.matched ? 1u : 0u);
    guest_return(16);
}

/* 0x0010BF40: for every channel of the items keyed `key`: when `ease` is set, retarget it
 * at once to x plus its bias; otherwise store x as its bias and set the BIASED_CHANNEL_SET
 * flag. */
static void targets_bias(uint32_t holder, uint32_t key, float x, bool ease, TargetPass *pass)
{
    uint32_t end = target_sentinel(holder);
    uint32_t link;
    pass->matched = pass->has_value = false;
    for (link = target_first_link(holder); link != end; link = GUEST(const IntrusiveLink, link)->next) {
        uint32_t channel = target_channel_for(link, key);
        BiasedChannel *c = GUEST(BiasedChannel, channel);
        if (!channel)
            continue;
        if (ease) {
            retarget(GUEST(Retarget, channel), (float)x87_add(x, c->bias), 0.0f, false);
        } else {
            c->flags |= BIASED_CHANNEL_SET;
            c->bias = x;
            pass->has_value = true;
            pass->value = float_bits(x);
        }
        pass->matched = true;
    }
}

/* thiscall, (key, x, byte flag); ret 0xC; al = any matched */
void timing_glue_targets_bias(void)
{
    TargetPass pass;
    float x;
    uint32_t bits = guest_arg(1);
    memcpy(&x, &bits, 4);
    targets_bias(g_ecx, guest_arg(0), x, (guest_arg(2) & 0xFF) != 0, &pass);
    if (pass.has_value)
        g_eax = pass.value;
    g_eax = (g_eax & ~0xFFu) | (pass.matched ? 1u : 0u);
    guest_return(12);
}

/* The ranges the channels of the items keyed `key` may change: from `from` for `len`
 * bytes, and the flags byte. Walks the guest's own list; -1 past 256 items. */
static int target_channel_ranges(GuestRange *out, int max, int n, uint32_t holder, uint32_t key,
                                 uint32_t from, uint32_t len)
{
    uint32_t end = target_sentinel(holder);
    uint32_t link;
    int items = 0;
    for (link = target_first_link(holder); link != end; link = GUEST(const IntrusiveLink, link)->next) {
        uint32_t channel = target_channel_for(link, key);
        if (++items > 256)
            return -1;
        if (!channel)
            continue;
        n = add_write_range(out, max, n, channel + from, len);
        n = add_write_range(out, max, n, channel + (uint32_t)offsetof(BiasedChannel, flags), 1);
    }
    return n;
}

int timing_writes_targets_retarget_now(GuestRange *out, int max)
{
    uint32_t out_ptr = guest_arg(3);
    int n = add_write_range(out, max, 0, g_esp + 16u, sizeof(uint32_t));
    if (out_ptr)
        n = add_write_range(out, max, n, out_ptr, sizeof(uint32_t));
    return target_channel_ranges(out, max, n, g_ecx, guest_arg(0), (uint32_t)offsetof(Retarget, start), 12);
}

/* 0x000594A0: the same for the targets an object holds at +0x2C, without the start and with no copy. */
#define TARGETS_RETARGET_NOW_VA 0x0010BEB0u  /* thiscall (key, value, add the start, out or 0) */
typedef struct { uint8_t unknown_0x00[0x2C]; uint8_t targets[1]; } TargetsHolder;         /* +0x2C */
_Static_assert(offsetof(TargetsHolder, targets) == 0x2C, "TargetsHolder layout");

static void held_targets_set(uint32_t holder, uint32_t key, uint32_t value)
{
    const uint32_t arguments[4] = { key, value, 0, 0 };
    guest_thiscall(TARGETS_RETARGET_NOW_VA, holder + (uint32_t)offsetof(TargetsHolder, targets), 4, arguments);
}

/* thiscall (key, value: a float), ret 8; the one caller reads no result */
void timing_glue_held_targets_set(void)
{
    held_targets_set(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}
int timing_writes_held_targets_set(GuestRange *out, int max)
{
    return target_channel_ranges(out, max, 0, g_ecx + (uint32_t)offsetof(TargetsHolder, targets), guest_arg(0),
                                 (uint32_t)offsetof(Retarget, start), 12);
}

int timing_writes_targets_bias(GuestRange *out, int max)
{
    return target_channel_ranges(out, max, 0, g_ecx, guest_arg(0), (uint32_t)offsetof(BiasedChannel, bias), 16);
}

/* 0x0010C140: hand a new emission to every item keyed `key` whose kind is 1 (low nibble)
 * and whose source resolves to an emitter with the entry `lookup` names (0 names the first):
 * the entry's push (0x0011CE20: it fills the next free slot of its chain with two vectors
 * and a quad) gets (vector_b, vector_a, quad). Returns whether any push was taken; *out,
 * when not 0, receives the entry's fill count after each. vector_a and quad default to
 * global blocks when 0. The fourth argument's slot is left holding the defaulted quad and
 * the fifth's the list's end (both kept). */
#define EMIT_DEFAULT_VECTOR_VA 0x00278BECu
#define EMIT_DEFAULT_QUAD_VA   0x002509CCu
#define SOURCE_EMITTER_VA      0x001046D0u   /* the object a source reference holds: its +0xA0 value */
#define EMITTER_FIND_ENTRY_VA  0x0011ADD0u
#define ENTRY_PUSH_VA          0x0011CE20u
enum { TARGET_KIND_EMITTER = 1 };

typedef struct {
    uint32_t key, lookup, vector_b, vector_a, quad, out;   /* the six arguments, as given */
} EmitArgs;

typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t fill_count; } EmitterEntry;   /* +0x3C */
_Static_assert(offsetof(EmitterEntry, fill_count) == 0x3C, "EmitterEntry layout");

static uint8_t targets_emit(uint32_t holder, const EmitArgs *a, uint32_t *vector_a_slot, uint32_t *end_slot)
{
    uint32_t vector_a = a->vector_a ? a->vector_a : EMIT_DEFAULT_VECTOR_VA;
    uint32_t quad = a->quad ? a->quad : EMIT_DEFAULT_QUAD_VA;
    uint32_t end = target_sentinel(holder);
    uint32_t link;
    uint8_t pushed = 0;

    *vector_a_slot = quad;
    *end_slot = end;
    for (link = target_first_link(holder); link != end; link = GUEST(const IntrusiveLink, link)->next) {
        uint32_t item_va = GUEST(const IntrusiveLink, link)->item;
        const TargetItem *item = GUEST(const TargetItem, item_va);
        uint32_t emitter, entry;
        uint32_t push_args[3];

        if (item->key != a->key || (item->kind & TARGET_KIND_MASK) != TARGET_KIND_EMITTER)
            continue;
        emitter = guest_thiscall(SOURCE_EMITTER_VA, item_va + (uint32_t)offsetof(TargetItem, source), 0, NULL);
        if (!emitter)
            continue;
        entry = guest_thiscall(EMITTER_FIND_ENTRY_VA, emitter, 1, &a->lookup);
        if (!entry)
            continue;
        push_args[0] = a->vector_b;
        push_args[1] = vector_a;
        push_args[2] = quad;
        pushed |= (uint8_t)guest_thiscall(ENTRY_PUSH_VA, entry, 3, push_args);
        if (a->out)
            GUEST_U32(a->out) = GUEST(const EmitterEntry, entry)->fill_count;
    }
    return pushed;
}

/* thiscall, (key, lookup, vector_b, vector_a, quad, out); ret 0x18; al = any push taken */
void timing_glue_targets_emit(void)
{
    EmitArgs a;
    uint32_t holder = g_ecx;
    a.key = guest_arg(0);
    a.lookup = guest_arg(1);
    a.vector_b = guest_arg(2);
    a.vector_a = guest_arg(3);
    a.quad = guest_arg(4);
    a.out = guest_arg(5);
    g_eax = (g_eax & ~0xFFu) | targets_emit(holder, &a, GUEST(uint32_t, g_esp + 16u), GUEST(uint32_t, g_esp + 20u));
    guest_return(24);
}

/* Entry `lookup` of the emitter a source reference holds, read as the lookup routines read
 * it (nothing is written), or 0. */
typedef struct { uint8_t unknown_0x00[0xA0]; uint32_t emitter; } SourceTarget;   /* +0xA0 */
typedef struct { uint8_t unknown_0x00[0xC8]; int32_t entry_count; uint32_t unknown_0xCC; uint32_t entries; } Emitter;
_Static_assert(offsetof(SourceTarget, emitter) == 0xA0, "SourceTarget layout");
_Static_assert(offsetof(Emitter, entry_count) == 0xC8 && offsetof(Emitter, entries) == 0xD0, "Emitter layout");
typedef struct { uint32_t unknown_0x00; uint32_t id; } EntryHandle;
typedef struct { uint8_t unknown_0x00[8]; uint32_t handle; } EntryRef;

static uint32_t emitter_of_source(uint32_t source_ref)
{
    uint32_t target = GUEST_U32(source_ref);
    return target ? GUEST(const SourceTarget, target)->emitter : 0;
}

static uint32_t emitter_entry(uint32_t emitter_va, uint32_t lookup)
{
    const Emitter *e = GUEST(const Emitter, emitter_va);
    const uint32_t *entries = GUEST(const uint32_t, e->entries);
    int32_t i;
    if (!lookup)
        return e->entry_count ? entries[0] : 0;
    for (i = 0; i < e->entry_count; i++) {
        const EntryRef *ref = GUEST(const EntryRef, entries[i]);
        if (GUEST(const EntryHandle, ref->handle)->id == lookup)
            return entries[i];
    }
    return 0;
}

/* The words and chain slots the pushes of one entry may fill: the chain (links at +0x28,
 * from the head at +0x2C) from the slot the fill count names, one per push. */
typedef struct {
    uint8_t  unknown_0x00[0x2C];
    uint32_t head;               /* +0x2C */
    uint32_t cursor;             /* +0x30 */
    uint8_t  unknown_0x34[4];
    int32_t  capacity;           /* +0x38 */
    int32_t  fill_count;         /* +0x3C */
} EmitChain;
_Static_assert(offsetof(EmitChain, cursor) == 0x30 && offsetof(EmitChain, fill_count) == 0x3C, "EmitChain layout");
typedef struct { uint8_t slot[0x28]; uint32_t next; } EmitSlot;
_Static_assert(offsetof(EmitSlot, next) == 0x28, "EmitSlot layout");

int timing_writes_targets_emit(GuestRange *out, int max)
{
    uint32_t end = target_sentinel(g_ecx), link;
    uint32_t seen[16], uses[16];
    int distinct = 0, n, k;

    n = add_write_range(out, max, 0, g_esp + 16u, 2 * sizeof(uint32_t));
    if (guest_arg(5))
        n = add_write_range(out, max, n, guest_arg(5), sizeof(uint32_t));
    for (link = target_first_link(g_ecx); link != end; link = GUEST(const IntrusiveLink, link)->next) {
        uint32_t item_va = GUEST(const IntrusiveLink, link)->item, emitter, entry;
        const TargetItem *item = GUEST(const TargetItem, item_va);
        if (item->key != guest_arg(0) || (item->kind & TARGET_KIND_MASK) != TARGET_KIND_EMITTER)
            continue;
        emitter = emitter_of_source(item_va + (uint32_t)offsetof(TargetItem, source));
        if (!emitter)
            continue;
        entry = emitter_entry(emitter, guest_arg(1));
        if (!entry)
            continue;
        for (k = 0; k < distinct && seen[k] != entry; k++)
            ;
        if (k == distinct) {
            if (distinct == 16)
                return -1;
            seen[distinct] = entry;
            uses[distinct++] = 0;
        }
        uses[k]++;
    }
    for (k = 0; k < distinct; k++) {
        const EmitChain *chain = GUEST(const EmitChain, seen[k]);
        uint32_t slot = chain->head;
        int32_t i;
        n = add_write_range(out, max, n, seen[k] + (uint32_t)offsetof(EmitChain, cursor), sizeof(uint32_t));
        n = add_write_range(out, max, n, seen[k] + (uint32_t)offsetof(EmitChain, fill_count), sizeof(uint32_t));
        if (chain->fill_count >= chain->capacity)
            continue;
        for (i = 0; slot && i < chain->fill_count; i++)
            slot = GUEST(const EmitSlot, slot)->next;
        for (i = 0; slot && i < (int32_t)uses[k]; i++) {
            n = add_write_range(out, max, n, slot, (uint32_t)offsetof(EmitSlot, next));
            slot = GUEST(const EmitSlot, slot)->next;
        }
    }
    return n;
}

/* 0x000D1D80: set value i to v for each bit i of the byte mask. The loop
 * runs over 16 bits but a byte reaches only the first 8. */
/* A set of sixteen channels: a value each, and a current value easing
 * toward a target at a rate (retarget_masked, batch 32). */
typedef struct {
    uint8_t  unknown_0x000[0x8DC];
    uint32_t value[16];          /* +0x8DC */
    float    current[16];        /* +0x91C */
    float    target[16];         /* +0x95C */
    float    rate[16];           /* +0x99C */
} MaskedValues;
_Static_assert(offsetof(MaskedValues, value) == 0x8DC, "MaskedValues layout");
_Static_assert(offsetof(MaskedValues, rate) == 0x99C, "MaskedValues layout");

static void set_masked_floats(MaskedValues *o, uint8_t mask, uint32_t v)
{
    for (int i = 0; i < 8; i++)
        if (mask & (1u << i))
            o->value[i] = v;
}

void timing_glue_set_masked_floats(void)
{
    set_masked_floats(GUEST(MaskedValues, g_ecx), *GUEST(uint8_t, g_esp + 4u), GUEST_U32(g_esp + 8u));
    g_edx = g_ecx + (uint32_t)offsetof(MaskedValues, value) + 64u;   /* residue: the loop's end state */
    g_eax = 16;
    guest_return(8);
}

int timing_writes_ecx_8dc_32(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x8DCu, 32); }
/* 0x0011C080: start (or restart) a timed state. A positive duration (above
 * the constant 0.0 at 0x00225C20, x87) arms it: the elapsed time is kept as
 * the previous one, the state is 1 and the restart flag clear. Then an idle
 * state (0) becomes 2 with the elapsed time reset; any other raises the
 * restart flag. Returns whether it was armed; *status = the test's status
 * word. */
enum { TIMED_IDLE = 0, TIMED_ARMED = 1, TIMED_RUNNING = 2 };

typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t state;              /* +0x10 */
    uint32_t unknown_0x14;
    uint32_t elapsed;            /* +0x18 */
    uint32_t previous;           /* +0x1C */
    uint32_t duration;           /* +0x20  float, as bits */
    uint8_t  restart;            /* +0x24 */
} TimedState;
_Static_assert(offsetof(TimedState, state) == 0x10, "TimedState layout");
_Static_assert(offsetof(TimedState, restart) == 0x24, "TimedState layout");

static bool timed_state_start(TimedState *s, uint32_t duration_bits, uint16_t *status)
{
    float duration;
    bool armed;
    memcpy(&duration, &duration_bits, 4);
    armed = !(x87_compare(duration, CONST_225C20_F) & (X87_C0 | X87_C3));
    *status = x87_status_word();
    if (armed) {
        s->previous = s->elapsed;
        s->state = TIMED_ARMED;
        s->duration = duration_bits;
        s->restart = 0;
    }
    if (s->state == TIMED_IDLE) {
        s->state = TIMED_RUNNING;
        s->elapsed = 0;
    } else {
        s->restart = 1;
    }
    return armed;
}

void timing_glue_timed_state_start(void)
{
    uint32_t t = GUEST_U32(g_esp + 4u);
    uint16_t sw;
    bool armed = timed_state_start(GUEST(TimedState, g_ecx), t, &sw);
    g_eax = armed ? t : (g_eax & 0xFFFF0000u) | sw;     /* residue */
    g_edx = 0;
    guest_return(4);
}

int timing_writes_ecx_10_15(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x10u, 0x15); }

/* 0x000D1DC0: retarget the channels of the mask (batch 27's MaskedValues):
 * with time (t above the epsilon at 0x0023332C) a channel eases,
 *     rate = (v - current) * (1 / t)       (SSE single)
 * otherwise it jumps (current = v); either way its target is v. */
#define CHANNEL_EPSILON_VA 0x0023332Cu

static void retarget_masked(MaskedValues *o, uint8_t mask, float v, float t)
{
    float inv = CONST_225C28_F / t, eps = *GUEST(float, CHANNEL_EPSILON_VA);
    for (int i = 0; i < 8; i++) {
        if (!(mask & (1u << i)))
            continue;
        if (t > eps)
            o->rate[i] = (v - o->current[i]) * inv;
        else
            o->current[i] = v;
        o->target[i] = v;
    }
}

void timing_glue_retarget_masked(void)
{
    retarget_masked(GUEST(MaskedValues, g_ecx), *GUEST(uint8_t, g_esp + 4u),
                    *GUEST(float, g_esp + 8u), *GUEST(float, g_esp + 12u));
    g_eax = 16;
    guest_return(12);
}

int timing_writes_ecx_91c_a0(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x91Cu, 0xA0); }

/* 0x0005AC50: progress as done / total on the x87, or 0.0 (0x00225C20)
 * when the two markers agree. */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t marker_a;           /* +0x04 */
    uint32_t unknown_0x08[2];
    uint32_t marker_b;           /* +0x10 */
    uint8_t  unknown_0x14[0x44];
    int32_t  total;              /* +0x58 */
    uint32_t unknown_0x5C;
    int32_t  done;               /* +0x60 */
} Progress;
_Static_assert(offsetof(Progress, marker_b) == 0x10, "Progress layout");
_Static_assert(offsetof(Progress, total) == 0x58, "Progress layout");
_Static_assert(offsetof(Progress, done) == 0x60, "Progress layout");

static double progress_60_58(const Progress *p)
{
    if (p->marker_a == p->marker_b)
        return CONST_225C20_F;
    return x87_round((double)p->done / (double)p->total);
}

void timing_glue_progress_60_58(void)
{
    const Progress *p = GUEST(Progress, g_ecx);
    double r = progress_60_58(p);
    g_eax = p->marker_a;                 /* residue */
    guest_return(0);
    guest_return_st0(r);
}

/* 0x00135E80: step the counter 1..63, wrapping from 63 to 1. Returns the
 * old value. */
typedef struct { uint8_t unknown_0x00[0x28]; uint8_t counter; } Counter28;        /* +0x28 */
_Static_assert(offsetof(Counter28, counter) == 0x28, "Counter28 layout");

static uint8_t counter_28_next(Counter28 *o)
{
    uint8_t old = o->counter, next = (uint8_t)(old + 1u);
    o->counter = next < 0x40u ? next : 1u;
    return old;
}

void timing_glue_counter_28_next(void)
{
    uint8_t old = counter_28_next(GUEST(Counter28, g_ecx));
    g_eax = old;
    guest_return(0);
}

int timing_writes_ecx_28_1(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx + 0x28u, 1); }

/* ------------------------------------------------------- an activity stamp */

#define FN_ANY_ACTIVE 0x0009D6B0u    /* leaves.c: is anything active, for this */

/* The object an activity stamp points at: its flag byte at +0x34. */
typedef struct {
    uint8_t  unknown_0x00[0x34];
    uint8_t  flag;               /* +0x34 */
} StampSource;
_Static_assert(offsetof(StampSource, flag) == 0x34, "StampSource layout");

typedef struct {
    uint8_t  unknown_0x00[0x58];
    uint32_t attached;           /* +0x58  StampSource *, may be 0 */
    uint8_t  unknown_0x5C[0x1C4 - 0x5C];
    float    stamp;              /* +0x1C4 the world's now at the last stamp */
} ActivityStamp;
_Static_assert(offsetof(ActivityStamp, attached) == 0x58, "ActivityStamp layout");
_Static_assert(offsetof(ActivityStamp, stamp) == 0x1C4, "ActivityStamp layout");

/* 0x0009E0A0: the time of the last activity. The stamp is taken from the world's
 * clock when anything is active (FN_ANY_ACTIVE) or the attached object's flag
 * is set; otherwise the old stamp stands. Returns the stamp. *stamped says whether
 * this call took it. */
static float activity_stamp_get(uint32_t self, bool *stamped)
{
    ActivityStamp *s = GUEST(ActivityStamp, self);
    bool take = (uint8_t)guest_thiscall(FN_ANY_ACTIVE, self, 0, NULL) != 0;
    if (!take && s->attached)
        take = GUEST(const StampSource, s->attached)->flag != 0;
    if (take)
        s->stamp = world()->now;
    *stamped = take;
    return s->stamp;
}

/* Thiscall, no arguments, ret 0. eax on return is the world pointer when the stamp
 * was taken, else the attached pointer (the original's residue, kept). */
void timing_glue_activity_stamp_get(void)
{
    uint32_t self = g_ecx;
    bool stamped;
    float t = activity_stamp_get(self, &stamped);
    g_eax = stamped ? world_va() : GUEST_U32(self + 0x58u);
    guest_return(0);
    guest_return_st0((double)t);
}

int timing_writes_activity_stamp(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x1C4u, 4);
}

/* 0x0005AF90: set the level of something that has up to six (a number of them at +0x24, each with a count
 * and a time): the level asked for, held within the lowest and the highest allowed now, starts from the
 * beginning, and a word gets the bits of what the level includes:
 *     below the last level   0x10 << (level - 1)      (0x1F0 for a level past 5)
 *     the last level         that bit and all those above it, up to 0x200
 * With no levels nothing happens. What the levels are of is not known. */
#define LEVEL_BIT_FIRST  0x10u
#define LEVEL_BITS_ALL   0x1F0u
enum { LEVEL_SLOTS = 6 };
typedef struct { uint32_t count, time; } LevelSetting;                 /* the time is a float, copied as bits */
typedef struct {
    uint32_t     unknown_0x00;
    int32_t      level;          /* +0x04  1 to levels */
    uint32_t     includes;       /* +0x08 */
    int32_t      lowest, highest;        /* +0x0C, +0x10 */
    uint32_t     start_0x14, now_0x18;
    uint32_t     start_0x1C, now_0x20;
    int32_t      levels;         /* +0x24 */
    LevelSetting setting[LEVEL_SLOTS];   /* +0x28 */
    LevelSetting current;        /* +0x58 */
    uint32_t     done;           /* +0x60 */
} LevelKeeper;
_Static_assert(offsetof(LevelKeeper, lowest) == 0x0C, "LevelKeeper layout");
_Static_assert(offsetof(LevelKeeper, levels) == 0x24, "LevelKeeper layout");
_Static_assert(offsetof(LevelKeeper, current) == 0x58, "LevelKeeper layout");
_Static_assert(sizeof(LevelKeeper) == 0x64, "LevelKeeper layout");

static uint32_t level_includes(int32_t level, int32_t levels)
{
    const uint32_t own = (uint32_t)level - 1u;
    if (level != levels)
        return own < LEVEL_SLOTS - 1 ? LEVEL_BIT_FIRST << own : LEVEL_BITS_ALL;
    uint32_t bits = LEVEL_BIT_FIRST << (own & 31u);
    for (uint32_t above = LEVEL_SLOTS - 1; above != own; above--)      /* a level past 6 counts all the way round (kept) */
        bits |= LEVEL_BIT_FIRST << (above & 31u);
    return bits;
}

static void level_set(LevelKeeper *keeper, int32_t wanted)
{
    const int32_t levels = keeper->levels;
    if (levels == 0)
        return;
    int32_t level = keeper->lowest < wanted ? wanted : keeper->lowest;
    if (level > keeper->highest)
        level = keeper->highest;
    keeper->current = keeper->setting[level - 1];
    keeper->level = level;
    keeper->includes = level_includes(level, levels);
    keeper->done = 0;
    keeper->now_0x18 = keeper->start_0x14;
    keeper->now_0x20 = keeper->start_0x1C;
}

/* thiscall, one argument, ret 4; no caller reads a result */
void timing_glue_level_set(void)
{
    level_set(GUEST(LevelKeeper, g_ecx), (int32_t)guest_arg(0));
    guest_return(4);
}

int timing_writes_level_set(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx, (uint32_t)sizeof(LevelKeeper));
}

/* 0x0005B490: say which levels are allowed now: from one to another, in either order, each held within 1 and
 * the number there are; a level outside them is set again, which brings it within. */
#define LEVEL_SET_VA 0x0005AF90u             /* thiscall (level) */

static int32_t level_held(int32_t level, int32_t levels)
{
    if (level <= 1)
        level = 1;
    return level > levels ? levels : level;
}

static void levels_allow(uint32_t keeper_va, int32_t from, int32_t to)
{
    LevelKeeper *keeper = GUEST(LevelKeeper, keeper_va);
    const int32_t a = level_held(from, keeper->levels), b = level_held(to, keeper->levels);
    keeper->lowest = a < b ? a : b;
    keeper->highest = a < b ? b : a;
    const uint32_t level = (uint32_t)keeper->level;
    if (keeper->level < keeper->lowest || keeper->level > keeper->highest)
        guest_thiscall(LEVEL_SET_VA, keeper_va, 1, &level);
}

/* thiscall (from, to), ret 8; the one caller reads no result; both write within the keeper */
void timing_glue_levels_allow(void)
{
    levels_allow(g_ecx, (int32_t)guest_arg(0), (int32_t)guest_arg(1));
    guest_return(8);
}

/* 0x0005B820: add a level (its count and its time) after the last one, if there is room; then go to the first
 * level and allow them all. */
#define LEVEL_GAP_OPEN_VA 0x0005AE00u        /* thiscall on the levels: (end of the gap, position) */

static void level_add(uint32_t keeper_va, const LevelSetting *setting)
{
    LevelKeeper *keeper = GUEST(LevelKeeper, keeper_va);
    const uint32_t first = 1, levels_va = keeper_va + (uint32_t)offsetof(LevelKeeper, levels);
    if (keeper->levels == LEVEL_SLOTS)
        return;
    const uint32_t last = (uint32_t)keeper->levels;
    const uint32_t position = keeper_va + (uint32_t)offsetof(LevelKeeper, setting) + last * (uint32_t)sizeof(LevelSetting);
    const uint32_t gap[2] = { position + (uint32_t)sizeof(LevelSetting), position };
    guest_thiscall(LEVEL_GAP_OPEN_VA, levels_va, 2, gap);
    *GUEST(LevelSetting, position) = *setting;
    guest_thiscall(LEVEL_SET_VA, keeper_va, 1, &first);
    levels_allow(keeper_va, 1, keeper->levels);
}

/* thiscall (count, time), ret 8; two words of locals and four saved registers; no result. The gap is after
 * the last level, so nothing moves. -1 for a number of levels that cannot be. */
void timing_glue_level_add(void)
{
    const uint32_t entry = g_esp;
    const LevelSetting setting = { guest_arg(0), guest_arg(1) };
    g_esp = entry - 24u;
    level_add(g_ecx, &setting);
    g_esp = entry;
    guest_return(8);
}
int timing_writes_level_add(GuestRange *out, int max)
{
    const int32_t levels = GUEST(const LevelKeeper, g_ecx)->levels;
    return levels < 0 || levels > LEVEL_SLOTS ? -1 : timing_writes_level_set(out, max);
}

/* 0x0005B900, 0x0005B9A0: the whole object (vtable 0x0022A488), which is in a list of the world's: construct
 * it with no levels, and its deleting destructor. Its two hash tables are not known by use. */
#define VTABLE_22A488            0x0022A488u
#define LEVELS_INIT_VA           0x0005AC90u /* thiscall (): init_six_pairs */
#define TABLE_OF_TWO_INIT_VA     0x000954F0u /* both: thiscall (capacity) */
#define TABLE_OF_FIVE_INIT_VA    0x0005ACF0u
#define TABLE_DESTROY_VA         0x000FC870u /* thiscall () */
#define LEVELS_ERASE_VA          0x0005AEA0u /* thiscall (first, last) */
#define WORLD_LIST_JOIN_VA       0x0009E310u /* both: thiscall (object) */
#define WORLD_LIST_LEAVE_VA      0x0002FB70u
enum { KEEPER_TABLE_CAPACITY = 32 };
typedef struct { int32_t last; uint32_t records, states, used; } KeeperTable;
typedef struct {
    LevelKeeper keeper;
    uint32_t    zero_0x64;
    KeeperTable twos, fives;     /* +0x68, +0x78  records of two words, and of five */
    uint32_t    zero_0x88;
    float       value_0x8C, value_0x90;
} LevelKeeperObject;
typedef struct { uint32_t next, prev, object; } KeeperLink;
typedef struct {
    uint8_t    unknown_0x00[0x10];
    KeeperLink ends;             /* +0x10 */
    uint32_t   count;
    uint8_t    unknown_0x20[0x10];
    uint32_t   spare, taken;     /* +0x30 */
} KeeperList;
typedef struct { uint8_t unknown_0x0000[0x30D8]; KeeperList keepers; } KeeperWorld;        /* +0x30D8 */
_Static_assert(offsetof(LevelKeeperObject, twos) == 0x68, "LevelKeeperObject layout");
_Static_assert(sizeof(LevelKeeperObject) == 0x94, "LevelKeeperObject size");
_Static_assert(offsetof(KeeperList, spare) == 0x30, "KeeperList layout");
_Static_assert(offsetof(KeeperWorld, keepers) == 0x30D8, "KeeperWorld layout");

static uint32_t keeper_list_va(void) { return world_va() + (uint32_t)offsetof(KeeperWorld, keepers); }

static void level_keeper_construct(uint32_t self)
{
    LevelKeeperObject *object = GUEST(LevelKeeperObject, self);
    LevelKeeper *keeper = &object->keeper;
    const uint32_t capacity = KEEPER_TABLE_CAPACITY;
    keeper->unknown_0x00 = VTABLE_22A488;
    keeper->level = 1;
    keeper->includes = 0;
    keeper->lowest = 1;
    keeper->highest = 1;
    keeper->start_0x14 = float_bits(120.0f);
    keeper->now_0x18 = 0;
    keeper->start_0x1C = float_bits(2.0f);
    keeper->now_0x20 = 0;
    guest_thiscall(LEVELS_INIT_VA, self + (uint32_t)offsetof(LevelKeeper, levels), 0, NULL);
    keeper->current = (LevelSetting){ 6, float_bits(5.0f) };
    keeper->done = 0;
    object->zero_0x64 = 0;
    guest_thiscall(TABLE_OF_TWO_INIT_VA, self + (uint32_t)offsetof(LevelKeeperObject, twos), 1, &capacity);
    guest_thiscall(TABLE_OF_FIVE_INIT_VA, self + (uint32_t)offsetof(LevelKeeperObject, fives), 1, &capacity);
    object->zero_0x88 = 0;
    object->value_0x8C = 1.9f;
    object->value_0x90 = 2.0f;
    guest_thiscall(WORLD_LIST_JOIN_VA, keeper_list_va(), 1, &self);
}

/* thiscall, plain ret, two saved registers; the object is the result */
void timing_glue_level_keeper_construct(void)
{
    const uint32_t entry = g_esp, self = g_ecx;
    g_esp = entry - 8u;
    level_keeper_construct(self);
    g_esp = entry;
    g_eax = self;
    guest_return(0);
}

/* the object, the tables' four blocks, the world's list and the link it takes */
int memory_alloc_run_writes(GuestRange *out, int max, int n, const uint32_t *bytes, int count, uint32_t *made);     /* memory.c */
int memory_free_many_writes(GuestRange *out, int max, int n, const uint32_t *blocks, int count);
int timing_writes_level_keeper_construct(GuestRange *out, int max)
{
    enum { WORD = sizeof(uint32_t) };
    const uint32_t bytes[4] = { KEEPER_TABLE_CAPACITY * 2 * WORD, KEEPER_TABLE_CAPACITY * WORD,
                                KEEPER_TABLE_CAPACITY * 5 * WORD, KEEPER_TABLE_CAPACITY * WORD };
    const KeeperList *list = GUEST(const KeeperList, keeper_list_va());
    uint32_t made[4];
    int n = add_write_range(out, max, 0, g_ecx, sizeof(LevelKeeperObject));
    n = memory_alloc_run_writes(out, max, n, bytes, 4, made);
    n = add_write_range(out, max, n, keeper_list_va(), sizeof(KeeperList));
    n = add_write_range(out, max, n, list->spare, sizeof(KeeperLink));
    return add_write_range(out, max, n, list->ends.prev, sizeof(uint32_t));
}

uint32_t memory_finish_delete(uint32_t self, uint32_t flags);              /* memory.c */
static uint32_t level_keeper_delete(uint32_t self, uint32_t flags)
{
    LevelKeeper *keeper = GUEST(LevelKeeper, self);
    const uint32_t settings = self + (uint32_t)offsetof(LevelKeeper, setting);
    keeper->unknown_0x00 = VTABLE_22A488;
    guest_thiscall(WORLD_LIST_LEAVE_VA, keeper_list_va(), 1, &self);
    guest_thiscall(TABLE_DESTROY_VA, self + (uint32_t)offsetof(LevelKeeperObject, fives), 0, NULL);
    guest_thiscall(TABLE_DESTROY_VA, self + (uint32_t)offsetof(LevelKeeperObject, twos), 0, NULL);
    const uint32_t all[2] = { settings, settings + (uint32_t)keeper->levels * (uint32_t)sizeof(LevelSetting) };
    guest_thiscall(LEVELS_ERASE_VA, self + (uint32_t)offsetof(LevelKeeper, levels), 2, all);
    return memory_finish_delete(self, flags);
}

/* thiscall (delete flags), ret 4, two saved registers; the object is the result */
void timing_glue_level_keeper_delete(void)
{
    const uint32_t entry = g_esp, flags = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = level_keeper_delete(g_ecx, flags);
    g_esp = entry;
    guest_return(4);
}

/* the object, its link and the two beside it, the world's list, the slot states (the slots in use are given
 * back first), and the frees together */
int timing_writes_level_keeper_delete(GuestRange *out, int max)
{
    const LevelKeeperObject *object = GUEST(const LevelKeeperObject, g_ecx);
    const KeeperTable *tables[2] = { &object->fives, &object->twos };
    const uint32_t ends = keeper_list_va() + (uint32_t)offsetof(KeeperList, ends);
    uint32_t blocks[5], at = GUEST(const KeeperLink, ends)->next;
    int count = 0, n = add_write_range(out, max, 0, g_ecx, sizeof *object);
    while (at != ends && GUEST(const KeeperLink, at)->object != g_ecx)
        at = GUEST(const KeeperLink, at)->next;
    n = add_write_range(out, max, n, keeper_list_va(), sizeof(KeeperList));
    if (at != ends) {
        n = add_write_range(out, max, n, at, sizeof(KeeperLink));
        n = add_write_range(out, max, n, GUEST(const KeeperLink, at)->prev, sizeof(KeeperLink));
        n = add_write_range(out, max, n, GUEST(const KeeperLink, at)->next, sizeof(KeeperLink));
    }
    for (int i = 0; i < 2; i++) {
        n = add_write_range(out, max, n, tables[i]->states, ((uint32_t)tables[i]->last + 1u) * (uint32_t)sizeof(uint32_t));
        blocks[count++] = tables[i]->records;
        blocks[count++] = tables[i]->states;
    }
    if (guest_arg(0) & 1u)
        blocks[count++] = g_ecx;
    return n < 0 ? -1 : memory_free_many_writes(out, max, n, blocks, count);
}


/* 0x0011ADD0: the emitter's entry with the id, or its first one for an id of 0; 0 when there is none
 * (emitter_entry, which the emitting above uses to name what it writes). */
/* thiscall (id), ret 4 */
void timing_glue_emitter_entry(void)
{
    g_eax = emitter_entry(g_ecx, guest_arg(0));
    guest_return(4);
}

/* Changes nothing. */
int timing_writes_emitter_entry(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x0011CE20: put a place, a velocity and a turn in the next empty slot of an entry's chain (EmitChain, above).
 * False when all are full or the chain is shorter than it says; the cursor is left on the slot, or 0. */
typedef struct { uint32_t x, y, z; } EmitVec3;            /* floats, copied as words */
typedef struct { uint32_t x, y, z, w; } EmitTurn;
typedef struct { EmitVec3 velocity, place; EmitTurn turn; } EmitSlotValues;
_Static_assert(sizeof(EmitSlotValues) == offsetof(EmitSlot, next), "EmitSlotValues layout");

static bool emit_chain_push(EmitChain *chain, const EmitVec3 *place, const EmitVec3 *velocity, const EmitTurn *turn)
{
    if (chain->fill_count >= chain->capacity)
        return false;
    chain->cursor = chain->head;
    for (int32_t i = 0; chain->cursor && i < chain->fill_count; i++)
        chain->cursor = GUEST(const EmitSlot, chain->cursor)->next;
    if (!chain->cursor)
        return false;
    EmitSlotValues *slot = GUEST(EmitSlotValues, chain->cursor);
    slot->velocity = *velocity;
    slot->place = *place;
    slot->turn = *turn;
    chain->fill_count++;
    return true;
}

/* thiscall (place, velocity, turn), ret 0xC; the callers read al */
void timing_glue_emit_chain_push(void)
{
    const bool pushed = emit_chain_push(GUEST(EmitChain, g_ecx), GUEST(const EmitVec3, guest_arg(0)),
                                        GUEST(const EmitVec3, guest_arg(1)), GUEST(const EmitTurn, guest_arg(2)));
    g_eax = (g_eax & ~0xFFu) | (pushed ? 1u : 0u);
    guest_return(12);
}

/* The cursor, the count and the slot the count names. */
int timing_writes_emit_chain_push(GuestRange *out, int max)
{
    const EmitChain *chain = GUEST(const EmitChain, g_ecx);
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(EmitChain, cursor), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(EmitChain, fill_count), sizeof(int32_t));
    if (chain->fill_count >= chain->capacity)
        return n;
    uint32_t slot = chain->head;
    for (int32_t i = 0; slot && i < chain->fill_count; i++)
        slot = GUEST(const EmitSlot, slot)->next;
    return slot ? add_write_range(out, max, n, slot, (uint32_t)sizeof(EmitSlotValues)) : n;
}


/* 0x0005B6F0: once a step, for the same object: forget the things that count towards the level and are not
 * there any more, then run its time down. When the time is over one of the counts left is used up in turn,
 * and with none left the level falls by one, or, at the lowest, what counts is forgotten. While there is
 * time, enough counts raise the level by one. The time runs faster by what the player's slot +0x4C says
 * (x87, rounded):  time = time - (faster + 1) * dt */
#define LEVEL_SET_VA            0x0005AF90u  /* thiscall (level) */
#define LEVEL_COUNTED_FORGET_VA 0x0005AD70u  /* thiscall on the table */
#define COUNTED_RELEASE_VA      0x000909C0u  /* thiscall on the table: (slot) */
#define COUNTED_FIND_VA         0x0010E290u  /* thiscall on the table: (out, key's address) */
#define LEVEL_OBJECT_BY_ID_VA   0x00109F70u  /* register: the id's address -> the object, or 0 */
#define LEVEL_SESSION_VA        0x0025FCECu
typedef struct { uint32_t id, unknown_0x04; } CountedThing;
typedef struct { int32_t mask; uint32_t things, slots; int32_t used; } CountedTable;   /* CountedThing[]; 0 = in use */
typedef struct {
    LevelKeeper  keeper;
    uint8_t      unknown_0x64[4];
    CountedTable counted;        /* +0x68 */
} LevelClock;
_Static_assert(offsetof(LevelClock, counted) == 0x68, "LevelClock layout");
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t players; } LevelSession;                  /* +0x38 */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t player; } LevelPlayers;                   /* +0x30 */
typedef struct { uint8_t unknown_0x00[0xBC]; uint32_t vtable; } LevelPlayer;                    /* +0xBC */
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t faster; } LevelPlayerVtable;              /* +0x4C  () -> ST0 */
_Static_assert(offsetof(LevelPlayer, vtable) == 0xBC, "LevelPlayer layout");
_Static_assert(offsetof(LevelPlayerVtable, faster) == 0x4C, "LevelPlayerVtable layout");
typedef struct { uint32_t id, found; } CountedFrame;

static void counted_drop_gone(uint32_t table_va, uint32_t frame)
{
    const CountedTable *table = GUEST(const CountedTable, table_va);
    const uint32_t id_va = frame + (uint32_t)offsetof(CountedFrame, id);
    const uint32_t find[2] = { frame + (uint32_t)offsetof(CountedFrame, found), id_va };
    for (int32_t i = 0; i < table->mask + 1; i++) {
        if (GUEST(const uint32_t, table->slots)[i] != 0)
            continue;
        GUEST(CountedFrame, frame)->id = GUEST(const CountedThing, table->things)[i].id;
        if (guest_call(LEVEL_OBJECT_BY_ID_VA, id_va, 0, 0, NULL))
            continue;
        guest_thiscall(COUNTED_FIND_VA, table_va, 2, find);
        const uint32_t slot = (uint32_t)((int32_t)(GUEST(const CountedFrame, frame)->found - table->things)
                                         >> 3);              /* by the size of a CountedThing */
        guest_thiscall(COUNTED_RELEASE_VA, table_va, 1, &slot);
    }
}

static double level_time_faster(void)
{
    const uint32_t players = GUEST(const LevelSession, GUEST_U32(LEVEL_SESSION_VA))->players;
    if (!players)
        return *GUEST(const float, GAME_FLOAT_0_VA);
    const uint32_t player = GUEST(const LevelPlayers, players)->player;
    guest_thiscall(GUEST(const LevelPlayerVtable, GUEST(const LevelPlayer, player)->vtable)->faster,
                   player + (uint32_t)offsetof(LevelPlayer, vtable), 0, NULL);
    return guest_pop_st0();
}

/* a time kept as bits, run down; is it over? (a NaN is not) */
static bool level_time_down(uint32_t *bits, double by)
{
    float time;
    memcpy(&time, bits, sizeof time);
    const double left = x87_sub(time, by);
    time = (float)left;
    memcpy(bits, &time, sizeof time);
    return left <= *GUEST(const float, GAME_FLOAT_0_VA);
}

static void level_step(uint32_t clock_va, float dt, uint32_t frame)
{
    LevelKeeper *keeper = &GUEST(LevelClock, clock_va)->keeper;
    const uint32_t table_va = clock_va + (uint32_t)offsetof(LevelClock, counted);
    uint32_t level;
    counted_drop_gone(table_va, frame);
    const double faster = x87_add(level_time_faster(), *GUEST(const float, GAME_FLOAT_1_VA));
    if (!level_time_down(&keeper->now_0x18, x87_mul(faster, dt))) {
        if ((int32_t)keeper->done >= (int32_t)keeper->current.count && keeper->level < keeper->highest) {
            level = (uint32_t)keeper->level + 1u;
            guest_thiscall(LEVEL_SET_VA, clock_va, 1, &level);
        }
    } else if ((int32_t)keeper->done > 0) {
        if (level_time_down(&keeper->now_0x20, dt)) {
            keeper->done--;
            keeper->now_0x20 = keeper->start_0x1C;
        }
    } else if (keeper->level > keeper->lowest) {
        level = (uint32_t)keeper->level - 1u;
        guest_thiscall(LEVEL_SET_VA, clock_va, 1, &level);
    } else if (GUEST(const CountedTable, table_va)->used != 0) {
        guest_thiscall(LEVEL_COUNTED_FORGET_VA, table_va, 0, NULL);
    }
}

/* thiscall (dt), ret 4; two locals and three saved registers; no result is read */
void timing_glue_level_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    level_step(g_ecx, *GUEST(const float, entry + 4u), entry - 8u);
    g_esp = entry;
    guest_return(4);
}

/* the player's own method (+0x4C) and the releases have no common bound */
int timing_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* 0x000598E0: step a store that something of the player's draws on (its owner is at +0x00): it fills up again
 * by itself some time after it was last used, and the HUD's dial follows it.
 *     part = value / whole
 * When the part has come half over where the dial stood, the dial goes to its whole number below, and when
 * it has gone half under, to the whole number above; each new number starts a clip of the owner's and puts
 * that clip's channels at the number less 20. x87, rounded. */
#define STORE_OWNER_BUSY_VA    0x000596A0u   /* thiscall on the store: (dt) */
#define STORE_GROW_VA          0x0009D320u   /* thiscall on its Grower: (dt) */
#define STORE_FLOOR_VA         0x000D41E0u   /* stdcall (float) -> ST0 */
#define STORE_CEIL_VA          0x000D41C0u
#define STORE_RETARGET_NOW_VA  0x0010BEB0u   /* thiscall on the owner's targets: (clip, value, 0, 0) */
#define STORE_BIAS_VA          0x0010BF40u   /* thiscall on the owner's targets: (clip, value, 0) */
#define STORE_OWNER_RETARGET_VA 0x000594A0u  /* thiscall on the owner: (clip, value) */
#define STORE_NUMBER_BIAS_VA   0x00234318u   /* 20.0f */
#define CLIP_DIAL_UP           0xF280DA79u
#define CLIP_DIAL_DOWN         0x89EDBF7Du
enum { STORE_WAITS = 2 };                    /* flag: it does not grow until `wait` is over */
typedef struct {
    uint32_t owner;              /* +0x00  StoreOwner */
    float    whole;              /* +0x04  with the next four, a Grower */
    float    rate;               /* +0x08 */
    float    value;              /* +0x0C */
    float    limit;              /* +0x10 */
    uint32_t flags;              /* +0x14  held while it is not 0 */
    uint8_t  is_on;              /* +0x18 */
    uint8_t  unknown_0x19[0x0F];
    float    before_growing;     /* +0x28  time left */
    uint32_t unknown_0x2C;
    float    rate_most;          /* +0x30 */
    float    rate_rise;          /* +0x34  per second */
    float    pause;              /* +0x38 */
    float    dial_number;        /* +0x3C */
    float    dial_part;          /* +0x40 */
    float    wait;               /* +0x44 */
} PowerStore;
_Static_assert(offsetof(PowerStore, whole) + offsetof(Grower, hold) == offsetof(PowerStore, flags), "PowerStore layout");
_Static_assert(offsetof(PowerStore, before_growing) == 0x28, "PowerStore layout");
_Static_assert(offsetof(PowerStore, wait) == 0x44, "PowerStore layout");
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x004[0x18];
    uint32_t config;             /* +0x01C  StoreConfig */
    uint8_t  unknown_0x020[0x0C];
    uint32_t targets;            /* +0x02C  the eased targets of its clips */
    uint8_t  unknown_0x030[0x2CC];
    uint32_t busy;               /* +0x2FC */
} StoreOwner;
_Static_assert(offsetof(StoreOwner, targets) == 0x2C, "StoreOwner layout");
_Static_assert(offsetof(StoreOwner, busy) == 0x2FC, "StoreOwner layout");
typedef struct {
    uint8_t  unknown_0x000[0x1A4];
    float    busy_rate;          /* +0x1A4 */
    uint8_t  unknown_0x1A8[8];
    uint32_t up_value;           /* +0x1B0  a float, passed on as bits */
    float    down_empty;         /* +0x1B4 */
    float    down_part;          /* +0x1B8 */
    float    down_full;          /* +0x1BC */
} StoreConfig;
_Static_assert(offsetof(StoreConfig, busy_rate) == 0x1A4, "StoreConfig layout");
_Static_assert(offsetof(StoreConfig, up_value) == 0x1B0, "StoreConfig layout");
typedef struct { uint8_t unknown_0x000[0x140]; uint32_t start_clip; } StoreOwnerVtable;  /* +0x140 (clip, 0, 0, 0, 1) -> al */
_Static_assert(offsetof(StoreOwnerVtable, start_clip) == 0x140, "StoreOwnerVtable layout");

static uint32_t store_float_bits(float f) { uint32_t u; memcpy(&u, &f, sizeof u); return u; }
static double store_whole_number(uint32_t rounding, float part)
{
    const uint32_t bits = store_float_bits(part);
    guest_thiscall(rounding, 0, 1, &bits);
    return guest_pop_st0();
}
static const StoreConfig *store_config(uint32_t owner) { return GUEST(const StoreConfig, GUEST(const StoreOwner, owner)->config); }

/* may it grow now? The rate it grows at is set. */
static bool store_may_grow(PowerStore *store, float dt)
{
    const float zero = *GUEST(const float, GAME_FLOAT_0_VA);
    if (GUEST(const StoreOwner, store->owner)->busy) {
        store->rate = store_config(store->owner)->busy_rate;
        return true;
    }
    double left = x87_sub(store->before_growing, dt);
    if (!(zero < left))
        left = zero;
    store->before_growing = (float)left;
    if (!(left <= zero))
        return false;
    if (store->rate < store->rate_most)
        store->rate = (float)x87_add(x87_mul(dt, store->rate_rise), store->rate);
    return true;
}

/* the dial's clip for a new number; was it started? */
static bool store_start_clip(uint32_t owner, uint32_t clip)
{
    const uint32_t arguments[5] = { clip, 0, 0, 0, 1 };
    return (uint8_t)guest_thiscall(GUEST(const StoreOwnerVtable, GUEST(const StoreOwner, owner)->vtable)->start_clip,
                                   owner, 5, arguments) != 0;
}
static void store_bias_clip(const PowerStore *store, uint32_t clip, float number)
{
    const float value = (float)x87_sub(number, *GUEST(const float, STORE_NUMBER_BIAS_VA));
    const uint32_t arguments[3] = { clip, store_float_bits(value), 0 };
    guest_thiscall(STORE_BIAS_VA, store->owner + (uint32_t)offsetof(StoreOwner, targets), 3, arguments);
}

static void store_dial_up(PowerStore *store, float number)
{
    store->dial_number = number;
    if (!store_start_clip(store->owner, CLIP_DIAL_UP))
        return;
    const uint32_t owner = store->owner;
    const uint32_t arguments[4] = { CLIP_DIAL_UP, store_config(owner)->up_value, 0, 0 };
    guest_thiscall(STORE_RETARGET_NOW_VA, owner + (uint32_t)offsetof(StoreOwner, targets), 4, arguments);
    store_bias_clip(store, CLIP_DIAL_UP, number);
}

/* down, the clip's value falls with the part:  empty + part / down_part * (full - empty), empty above it (kept) */
static void store_dial_down(PowerStore *store, float number, float part)
{
    store->dial_number = number;
    if (!store_start_clip(store->owner, CLIP_DIAL_DOWN))
        return;
    const uint32_t owner = store->owner;
    const StoreConfig *config = store_config(owner);
    float value = config->down_empty;
    if (!(part > config->down_part))
        value = (float)x87_add(x87_mul(x87_div(part, config->down_part), x87_sub(config->down_full, config->down_empty)),
                               config->down_empty);
    const uint32_t arguments[2] = { CLIP_DIAL_DOWN, store_float_bits(value) };
    guest_thiscall(STORE_OWNER_RETARGET_VA, owner, 2, arguments);
    store_bias_clip(store, CLIP_DIAL_DOWN, number);
}

/* `dt_slot` is the argument's place: the part, and then the number below it, are kept there */
static void power_store_step(uint32_t store_va, float *dt_slot)
{
    PowerStore *store = GUEST(PowerStore, store_va);
    const float half = *GUEST(const float, GAME_FLOAT_HALF_VA), dt = *dt_slot;
    const uint32_t dt_bits = store_float_bits(dt);
    if (GUEST(const StoreOwner, store->owner)->busy && !store->flags) {
        store->before_growing = store->pause;
        guest_thiscall(STORE_OWNER_BUSY_VA, store_va, 1, &dt_bits);
    }
    if (store->is_on) {
        if (store->flags & STORE_WAITS) {
            const double left = x87_sub(store->wait, dt);
            store->wait = (float)left;
            if (left <= *GUEST(const float, GAME_FLOAT_0_VA)) {
                store->wait = 0.0f;
                store->flags &= ~(uint32_t)STORE_WAITS;
            }
        }
        if (store_may_grow(store, dt))
            guest_thiscall(STORE_GROW_VA, store_va + (uint32_t)offsetof(PowerStore, whole), 1, &dt_bits);
    }
    const double part = x87_div(store->value, store->whole);
    const float part_kept = (float)part;
    *dt_slot = part_kept;
    if (part > x87_add(store->dial_part, half)) {
        store->dial_part = (float)part;
        const double number = store_whole_number(STORE_FLOOR_VA, part_kept);
        *dt_slot = (float)number;
        if (store->dial_number != number)
            store_dial_up(store, (float)number);
    } else if (part < x87_sub(store->dial_part, half)) {
        store->dial_part = (float)part;
        const double number = store_whole_number(STORE_CEIL_VA, part_kept);
        if (store->dial_number != number)
            store_dial_down(store, (float)number, part_kept);
    }
}

/* thiscall (dt), ret 4; two locals and two saved registers; 0x0007FC30 reads no result */
void timing_glue_power_store_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    power_store_step(g_ecx, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x000D8300: read the game's clock: how many milliseconds have passed since it was read last. */
#define CLOCK_NOW_VA 0x000D83E0u                 /* (): milliseconds, from the processor's counter */
typedef struct {
    uint8_t  unknown_0x00[0x24];
    uint32_t last_read;          /* +0x24 */
    uint32_t passed;             /* +0x28  what clock_milliseconds (objects.c) gives out */
} ReadClock;
_Static_assert(offsetof(ReadClock, last_read) == 0x24, "ReadClock layout");
_Static_assert(offsetof(ReadClock, passed) == offsetof(GameClock, milliseconds), "ReadClock layout");

static void game_clock_read(void)
{
    const uint32_t now = guest_call(CLOCK_NOW_VA, 0, 0, 0, NULL);
    ReadClock *clock = GUEST(ReadClock, GUEST_U32(GAME_CLOCK_VA));
    clock->passed = now - clock->last_read;
    clock->last_read = now;
}

/* no arguments; plain ret; one saved register; 0x000DAC40 reads no result. The clock goes on between two
 * runs: timing_writes_decline. */
void timing_glue_game_clock_read(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    game_clock_read();
    g_esp = entry;
    guest_return(0);
}

/* 0x000FBC00: have a part of the front end wait so many milliseconds; 0x000FBC30: whether that time is over, which
 * is said once. */
typedef struct { uint8_t unknown_0x00[0x58]; uint32_t ends; } WaitingPart;            /* +0x58  0: not waiting */
_Static_assert(offsetof(WaitingPart, ends) == 0x58, "WaitingPart layout");

static void part_wait(uint32_t self, uint32_t milliseconds)
{
    GUEST(WaitingPart, self)->ends = guest_call(CLOCK_NOW_VA, 0, 0, 0, NULL) + milliseconds;
}

static bool part_wait_over(uint32_t self)
{
    WaitingPart *part = GUEST(WaitingPart, self);
    if (!part->ends || part->ends >= guest_call(CLOCK_NOW_VA, 0, 0, 0, NULL))
        return false;
    part->ends = 0;
    return true;
}

/* thiscall (milliseconds); ret 4; one saved register; no caller reads a result. The clock goes on between two
 * runs: timing_writes_decline. */
void timing_glue_part_wait(void)
{
    const uint32_t entry = g_esp, milliseconds = guest_arg(0);
    g_esp = entry - 4u;
    part_wait(g_ecx, milliseconds);
    g_esp = entry;
    guest_return(4);
}

/* thiscall; plain ret; al; one saved register. Two runs can only differ in the millisecond in which it ends. */
void timing_glue_part_wait_over(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = part_wait_over(g_ecx);
    g_esp = entry;
    guest_return(0);
}

int timing_writes_part_wait_over(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(WaitingPart, ends), (uint32_t)sizeof(uint32_t));
}
