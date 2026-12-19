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
