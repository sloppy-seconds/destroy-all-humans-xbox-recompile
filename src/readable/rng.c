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
    return x87_round(x87_mul(unit, span) + (double)range->low);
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

/* ------------------------------------------------- a random offset point */

#define RNG_HALF_VA 0x00225C3Cu      /* 0.5f */

/* The input: a base and a spread per axis (x, y, z). */
typedef struct {
    uint8_t  unknown_0x00[4];
    float    base[3];            /* +0x04, +0x08, +0x0C */
    float    spread[3];          /* +0x10, +0x14, +0x18 */
} OffsetSpec;
_Static_assert(offsetof(OffsetSpec, base) == 0x04 && offsetof(OffsetSpec, spread) == 0x10,
               "OffsetSpec layout");

/* The output: a point at +0x18 and a dword at +0x28 that the routine zeroes. */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    float    point[3];           /* +0x18 */
    uint8_t  unknown_0x24[4];
    uint32_t cleared;            /* +0x28 */
} OffsetPoint;
_Static_assert(offsetof(OffsetPoint, point) == 0x18 && offsetof(OffsetPoint, cleared) == 0x28,
               "OffsetPoint layout");

/* 0x000AB910: each axis is base + 2 * (unit - 0.5) * spread, with the unit drawn
 * from the generator in the order x, y, z. Every operation rounds as the x87
 * does. The stores into `out` and the reads of `spec` happen in the original's
 * order, so the two may overlap. Returns the state the last draw left, which
 * the glue turns into the register residue. */
static uint32_t random_offset_point(Rng *rng, OffsetPoint *out, const OffsetSpec *spec)
{
    const double half = *GUEST(const float, RNG_HALF_VA);
    uint32_t last = 0;
    for (int i = 0; i < 3; i++) {
        double unit = rng_unit(rng);
        last = rng->state;
        double v = x87_mul(x87_sub(unit, half), (double)spec->spread[i]);
        v = x87_add(v, v);
        v = x87_add(v, (double)spec->base[i]);
        out->point[i] = (float)v;
        if (i == 2)
            out->cleared = 0;
    }
    return last;
}

/* Thiscall, ret 4: ecx = the point, the stack arg = the spec. The generator at
 * 0x00278A58 is the shared one, and the residue is the original's: ecx is
 * kept, the next register holds the new state, the first holds the pre-rotation
 * state shifted up 16. */
void rng_glue_random_offset_point(void)
{
    Rng *rng = GUEST(Rng, 0x00278A58u);
    OffsetPoint *out = GUEST(OffsetPoint, g_ecx);
    const OffsetSpec *spec = GUEST(const OffsetSpec, guest_arg(0));
    const uint32_t s = random_offset_point(rng, out, spec);
    const uint32_t pre = (s >> 16) | (s << 16);
    g_eax = pre << 16;
    g_edx = s;
    guest_return(4);
}

int rng_writes_offset_point(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + 0x18u, 12);
    n = add_write_range(out, max, n, g_ecx + 0x28u, 4);
    return add_write_range(out, max, n, 0x00278A58u, sizeof(Rng));   /* the generator the draws advance */   /* the generator the draws advance */
}

/* ------------------------------------------- a list of random spread triples */

#define SPREAD_SHARED_RNG_VA 0x00278A58u     /* the shared generator */
#define SPREAD_UNIT_SCALE_VA 0x0022897Cu     /* a float: the scale of the first value */

/* The settings: two scales applied to a draw each, and two half-widths of the
 * ranges the draws are taken from. What they mean in game terms is not known. */
typedef struct {
    uint8_t  unknown_0x00[4];
    float    scale_b;            /* +0x04: scales the third value */
    float    half_width_b;       /* +0x08: the range of the third value */
    float    scale_a;            /* +0x0C: scales the second value */
    float    half_width_a;       /* +0x10: the range of the second value */
} SpreadSettings;
_Static_assert(offsetof(SpreadSettings, scale_b) == 0x04 && offsetof(SpreadSettings, half_width_a) == 0x10,
               "SpreadSettings layout");

typedef struct { float unit_scaled, second, third; } SpreadTriple;

typedef struct {
    uint8_t  unknown_0x00[0x18];
    uint32_t settings;           /* +0x18: guest address of SpreadSettings, or 0 */
    uint8_t  unknown_0x1C[4];
    int32_t  count;              /* +0x20 */
    uint8_t  unknown_0x24[4];
    uint32_t triples;            /* +0x28: guest address of SpreadTriple[count] */
} SpreadList;
_Static_assert(offsetof(SpreadList, settings) == 0x18 && offsetof(SpreadList, count) == 0x20
               && offsetof(SpreadList, triples) == 0x28, "SpreadList layout");

/* 0x00092A40: fill every triple of the list with fresh random numbers from the
 * shared generator, each triple in this order:
 *   first  = unit * [0x0022897C]
 *   second = (draw(-hwa, hwa) + 1) * scale_a, negated when the draw of
 *            "below 1" is 0 (it always is, but it is drawn; kept)
 *   third  = (draw(-hwb, hwb) + 1) * scale_b
 * (the second's range is drawn first, then the unit, then the "below 1"). All x87,
 * rounded each step. Nothing happens without settings or with a count of 0. */
static void spread_list_fill(const SpreadList *list)
{
    if (list->settings == 0)
        return;
    Rng *rng = GUEST(Rng, SPREAD_SHARED_RNG_VA);
    const SpreadSettings *s = GUEST(const SpreadSettings, list->settings);
    RangeF range_a = { -s->half_width_a, s->half_width_a };
    RangeF range_b = { -s->half_width_b, s->half_width_b };
    for (int32_t i = 0; i < list->count; i++) {
        SpreadTriple *t = GUEST(SpreadTriple, list->triples) + i;
        float second = (float)x87_mul(x87_add(rng_in_range_float(rng, &range_a), 1.0), s->scale_a);
        t->unit_scaled = (float)x87_mul(rng_unit(rng), *GUEST(const float, SPREAD_UNIT_SCALE_VA));
        if (rng_below(rng, 1) == 0)
            second = -second;
        t->second = second;
        t->third = (float)x87_mul(x87_add(rng_in_range_float(rng, &range_b), 1.0), s->scale_b);
    }
}

void rng_glue_spread_list_fill(void)
{
    spread_list_fill(GUEST(const SpreadList, g_ecx));
    guest_return(0);
}

int rng_writes_spread_list_fill(GuestRange *out, int max)
{
    const SpreadList *list = GUEST(const SpreadList, g_ecx);
    int n = add_write_range(out, max, 0, SPREAD_SHARED_RNG_VA, sizeof(Rng));
    if (list->settings == 0 || list->count <= 0)
        return n;
    return add_write_range(out, max, n, list->triples, (uint32_t)list->count * (uint32_t)sizeof(SpreadTriple));
}

/* 0x0010EA10: three random values, each base + unit * scale (the unit draw first, each
 * operation rounded as the x87 rounds it), drawn from the game's own generator at
 * 0x00278A58: the first stored twice (+0x00 and +0x04), the second at +0x0C, the third at
 * +0x10; the word at +0x08 is cleared. Returns the object. */
#define GAME_RNG_VA 0x00278A58u

typedef struct { float base, scale; } ScaledRange;
typedef struct {
    float    first;              /* +0x00 */
    float    first_again;        /* +0x04 */
    uint32_t zero;               /* +0x08 */
    float    second;             /* +0x0C */
    float    third;              /* +0x10 */
} RandomTriple;
_Static_assert(offsetof(RandomTriple, second) == 0x0C && sizeof(RandomTriple) == 0x14, "RandomTriple layout");

static float random_in(Rng *rng, const ScaledRange *r)
{
    return (float)x87_add(x87_mul(rng_unit(rng), r->scale), r->base);
}

static void random_triple_set(RandomTriple *t, const ScaledRange r[3])
{
    Rng *rng = GUEST(Rng, GAME_RNG_VA);
    t->first = random_in(rng, &r[0]);
    t->zero = 0;
    t->first_again = t->first;
    t->second = random_in(rng, &r[1]);
    t->third = random_in(rng, &r[2]);
}

/* thiscall, (three {base, scale} pairs by pointer); ret 4; eax = the object */
void rng_glue_random_triple_set(void)
{
    uint32_t self = g_ecx;
    random_triple_set(GUEST(RandomTriple, self), GUEST(const ScaledRange, guest_arg(0)));
    g_eax = self;
    guest_return(4);
}

int rng_writes_random_triple_set(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(RandomTriple));
    return add_write_range(out, max, n, GAME_RNG_VA, sizeof(uint32_t));
}

/* 0x000AB800: start one of a cloud's pieces: somewhere on a flat square around the cloud's middle, with three numbers from 0.55 to
 * 1 and a direction that is any way round and all but level. The generator is drawn from in this order. */
#define PIECE_ADD_VA        0x000D4770u      /* ecx = out, edx = a; (b): vectors */
#define PIECE_NORMALIZE_VA  0x000D5010u      /* ecx = vector */
#define PIECE_NUMBER_SCALE_VA 0x002294CCu    /* 0.45 */
#define PIECE_NUMBER_LEAST_VA 0x002303F8u    /* 0.55 */
#define PIECE_DIRECTION_Z   0.01f
typedef struct { float x, y, z; } PieceVec3;
typedef struct { uint32_t word[3]; } PieceVec3Bits;
typedef struct { uint32_t unknown_0x00; PieceVec3Bits middle; uint8_t unknown_0x10[0x0C]; float width; } PieceCloud;   /* +0x04, +0x1C */
typedef struct {
    PieceVec3Bits position;      /* +0x00 */
    PieceVec3     direction;     /* +0x0C */
    uint8_t       unknown_0x18[0x0C];
    uint32_t      zero_0x24, zero_0x28;
    float         numbers[3];    /* +0x2C */
    uint32_t      zero_0x38, unknown_0x3C, zero_0x40;
} CloudPiece;
_Static_assert(offsetof(PieceCloud, width) == 0x1C, "PieceCloud layout");
_Static_assert(offsetof(CloudPiece, numbers) == 0x2C && offsetof(CloudPiece, zero_0x40) == 0x40, "CloudPiece layout");

/* from -0.5 to 0.5 */
static double piece_random_centred(Rng *rng)
{
    const double unit = rng_unit(rng);
    return x87_sub(unit, *GUEST(const float, RNG_HALF_VA));
}

/* `offset_va`: room for a vector; `parked`: where the original keeps the first number drawn */
static void cloud_piece_start(uint32_t piece_va, const PieceCloud *cloud, uint32_t offset_va, float *parked)
{
    Rng *rng = GUEST(Rng, GAME_RNG_VA);
    CloudPiece *p = GUEST(CloudPiece, piece_va);
    PieceVec3 *offset = GUEST(PieceVec3, offset_va);

    p->position = cloud->middle;
    const float width = cloud->width, along_y = (float)x87_mul(piece_random_centred(rng), width);
    offset->x = (float)x87_mul(piece_random_centred(rng), width);
    offset->y = along_y;
    offset->z = 0.0f;
    *parked = along_y;                   /* the cloud's own argument slot: not read after this */
    guest_call(PIECE_ADD_VA, piece_va, piece_va, 1, &offset_va);

    for (int i = 0; i < 3; i++) {
        const double unit = rng_unit(rng);
        p->numbers[i] = (float)x87_add(x87_mul(unit, *GUEST(const float, PIECE_NUMBER_SCALE_VA)),
                                       *GUEST(const float, PIECE_NUMBER_LEAST_VA));
    }
    p->direction.x = (float)piece_random_centred(rng);
    p->direction.y = (float)piece_random_centred(rng);
    p->direction.z = PIECE_DIRECTION_Z;
    guest_call(PIECE_NORMALIZE_VA, piece_va + (uint32_t)offsetof(CloudPiece, direction), 0, 0, NULL);
    p->zero_0x24 = p->zero_0x28 = p->zero_0x38 = p->zero_0x40 = 0;
}

/* thiscall (cloud), ret 4; the offset, then three saved registers; the caller reads no result */
void rng_glue_cloud_piece_start(void)
{
    const uint32_t entry = g_esp, cloud = guest_arg(0);
    g_esp = entry - 0x18u;
    cloud_piece_start(g_ecx, GUEST(const PieceCloud, cloud), entry - (uint32_t)sizeof(PieceVec3), GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

int rng_writes_cloud_piece_start(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx, sizeof(CloudPiece));
    n = add_write_range(out, max, n, g_esp + 4u, sizeof(uint32_t));
    return add_write_range(out, max, n, GAME_RNG_VA, sizeof(Rng));
}
