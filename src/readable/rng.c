/*
 * The title's random number generator: one 32-bit state word per generator.
 *
 * All five routines are C++ member functions (thiscall: the generator in ecx,
 * stack arguments popped by the callee) that share one step function, inlined
 * into each of them by the compiler:
 *
 *     state = rotate_left(state * 0x00922BED + 0x25, 16)
 *
 * a linear congruential step whose two 16-bit halves are swapped afterwards, so
 * the low bits -- which an LCG makes poor -- are not the ones a modulo uses.
 *
 * Evidence: src/recomp/gen/recomp_0020.c, sub_000D4260 .. sub_000D4350.
 */
#include "readable.h"

typedef struct {
    uint32_t state;
} Rng;

/* A float range, as the two "in range" routines take it: { low, high }. */
typedef struct { float low, high; } RangeF;
/* An integer range, inclusive at both ends: { low, high }. */
typedef struct { int32_t low, high; } RangeI;

static uint32_t rng_step(Rng *rng)
{
    uint32_t s = rng->state * 0x00922BEDu + 0x25u;
    s = (s >> 16) | (s << 16);
    rng->state = s;
    return s;
}

/* 0x000D4260 -- set the seed. */
static void rng_set_seed(Rng *rng, uint32_t seed)
{
    rng->state = seed;
}

/* 0x000D4290 -- an integer in [0, count). A count of 0 gives 0. */
static uint32_t rng_below(Rng *rng, uint32_t count)
{
    uint32_t v = rng_step(rng);
    return count ? v % count : 0u;
}

/* 0x000D4350 -- an integer in [low, high], both ends included. The span is
 * computed in 32 bits, so the full range (span wraps to 0) yields `low`. */
static int32_t rng_in_range_int(Rng *rng, const RangeI *range)
{
    uint32_t span = (uint32_t)range->high - (uint32_t)range->low + 1u;
    uint32_t v = rng_step(rng);
    return (int32_t)((uint32_t)range->low + (span ? v % span : 0u));
}

/* 0x000D42C0 -- a float in [0, 1]: the state, read as unsigned, times 2^-32.
 * (Rounded to single precision, the largest states give exactly 1.0.) The
 * original loads the state as a signed integer and adds 2^32 when it is
 * negative -- the x87 has no unsigned load -- which is the same number. */
static double rng_unit(Rng *rng)
{
    uint32_t v = rng_step(rng);
    return x87_round((double)v * (1.0 / 4294967296.0));
}

/* 0x000D4300 -- a float between range->low and range->high:
 * low + unit * (high - low), each operation rounded as the x87 rounds it. */
static double rng_in_range_float(Rng *rng, const RangeF *range)
{
    double unit = rng_unit(rng);
    double span = x87_round((double)range->high - (double)range->low);
    return x87_round(x87_round(unit * span) + (double)range->low);
}

/* ---- glue: guest calling convention <-> the functions above ---- */

void rng_glue_set_seed(void)
{
    rng_set_seed(GUEST(Rng, g_ecx), guest_arg(0));
    guest_return(4);
}

void rng_glue_below(void)
{
    g_eax = rng_below(GUEST(Rng, g_ecx), guest_arg(0));
    guest_return(4);
}

void rng_glue_in_range_int(void)
{
    g_eax = (uint32_t)rng_in_range_int(GUEST(Rng, g_ecx), GUEST(const RangeI, guest_arg(0)));
    guest_return(4);
}

void rng_glue_unit(void)
{
    guest_return_st0(rng_unit(GUEST(Rng, g_ecx)));
    guest_return(0);
}

void rng_glue_in_range_float(void)
{
    guest_return_st0(rng_in_range_float(GUEST(Rng, g_ecx), GUEST(const RangeF, guest_arg(0))));
    guest_return(4);
}

/* Every one of them writes the generator's state word, and nothing else. */
int rng_writes(GuestRange *out, int max)
{
    if (max < 1) return 0;
    out[0].va = g_ecx; out[0].len = 4;
    return 1;
}

/* 0x000D4270: advance the generator and return the new state itself (the
 * other draws are built on this step; this one hands out the raw 32 bits).
 * The original stores the un-rotated product first and then the rotated
 * value; only the second store survives. */
void rng_glue_next(void)
{
    g_eax = rng_step(GUEST(Rng, g_ecx));
    guest_return(0);
}
