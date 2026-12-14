/*
 * 0x00051270 - the per-frame movement update.
 *
 * This is not the movement object's routine. It runs one level up, on the object
 * that OWNS the movement controller (at +0x88, vtable 0x00229C48) and holds the
 * character at +0x6C. Reading the four routines that touch that owner
 * (0x00051BE0, 0x00052950, 0x00050F30, 0x00057F90) is what named the fields
 * below: the owner carries a bank of five spring-damper smoothing channels at
 * stride 0x18 from +0x1E4, a measured height at +0x78 whose FLT_MAX means
 * "unset", and an edge-triggered state id at +0x7C.
 *
 * It is a thiscall on the owner with one stack argument, the frame time, and it
 * ends `ret 4` - the callee pops the dt.
 *
 * The frame layout is the original's own: it reserves 0x20 bytes and keeps two
 * vec3 scratch slots and a float in them, and hands their addresses to callees.
 * Those slots must be guest memory, so the readable version reserves the same
 * space on the guest stack rather than using host locals - a callee writes
 * through the address it is given.
 *
 * Two quirks of the first block are deliberate and preserved:
 *
 *   - it CLAMPS the speed down to the limit, and only from above. The compare is
 *     `fcom` with `test ah, 0x41` / `jne`, so the rescale runs only when the
 *     length is strictly greater than the limit; a slower object is left alone.
 *   - there is NO zero-length guard. A still object divides by zero, the rescale
 *     then produces infinities or NaNs, and the original allows that. Adding a
 *     guard here would be a behaviour change.
 *
 * Shadow verification is impossible for this routine: it integrates position
 * every frame, so running it twice per frame is not survivable. It is verified
 * by running the game on it and comparing a frame-by-frame position trace
 * against a control run. See issues/001 and issues/006.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "readable.h"

/* ---- constants the routine reads from the image ---- */
#define ENGINE_SINGLETON 0x00286768u  /* +0x303C: a byte that, when set, freezes this */
#define SPEED_SCALE      0x00226304u  /* 1.5f */
#define FLOAT_ONE        0x00225C28u  /* 1.0f */
#define FLOAT_ZERO       0x00225C20u  /* 0.0f */

/* ---- callees at a fixed address ---- */
#define FN_VEC3_LENGTH   0x000D4E40u  /* thiscall ecx = vec3; plain ret, float in ST0 */
#define FN_VEC3_SCALE    0x000D4A10u  /* ecx = dst, edx = src, float arg; ret 4 */
#define FN_SQRTF         0x000D4160u  /* float arg; ret 4, float in ST0 */
#define FN_PRE_TICK      0x00050B80u  /* thiscall on the owner; plain ret, no float */
#define FN_CHANNELS_TICK 0x00057F90u  /* thiscall on the owner, dt arg; ret 4 */
#define FN_CHAR_ENABLE   0x00058ED0u  /* thiscall on character+0x274; plain ret */
#define FN_CHAR_DISABLE  0x00058F50u  /* the counterpart */
#define FN_STATE_A       0x00052D00u  /* thiscall on the owner; plain ret, discards a float */
#define FN_STATE_CHECK   0x00052950u  /* thiscall on the owner; plain ret */

/* The owner object, as far as this routine reads and writes it. Guest addresses
 * are values, so every field is a uint32_t reached through GUEST(). The padding
 * is explicit: the offsets have to stay the game's. */
typedef struct {
    uint32_t vtable;            /* +0x00 */
    uint8_t  pad_0x04[0x0C];
    float    horiz_speed;       /* +0x10 sqrt(vx^2 + vy^2), rewritten every frame */
    uint8_t  pad_0x14[0x34];
    uint32_t mode;              /* +0x48 compared against 0x96 and 0xA0 below */
    uint32_t flags_obj;         /* +0x4C -> +0x08 holds the flag dword */
    uint8_t  pad_0x50[0x1C];
    uint32_t character;         /* +0x6C */
    uint8_t  pad_0x70[0x08];
    float    height;            /* +0x78 FLT_MAX means "not measured" */
    uint32_t state_id;          /* +0x7C one of four markers; see 0x00052950 */
    float    field_0x80;        /* +0x80 compared against 0.0 */
    uint32_t movement;          /* +0x88 the movement controller (vtable 0x00229A50) */
    uint8_t  pad_0x8C[0x130];
    uint32_t counter_0x1BC;     /* +0x1BC compared against 1 and 1000 */
    uint8_t  pad_0x1C0[0xCD];
    uint8_t  flag_0x28D;        /* +0x28D cleared at the end of the normal path */
    uint8_t  flag_0x28E;        /* +0x28E cleared before FN_PRE_TICK */
} Owner;

/* The character, as far as this routine reaches into it. */
typedef struct {
    uint32_t vtable;            /* +0x00 */
    uint8_t  pad_0x04[0x14];
    uint32_t notifier;          /* +0x18 embedded sub-object; vtable+0x00 yields a position */
    uint32_t type_record;       /* +0x1C the per-type parameters */
    uint8_t  pad_0x20[0x114];
    uint32_t accum;             /* +0x134 holds the +0x1B4 / +0x1B8 pair */
    uint8_t  pad_0x138[0x13C];
    uint32_t jetpack;           /* +0x274 the sub-object enabled and disabled here */
    uint8_t  pad_0x278[0x84];
    uint32_t field_0x2FC;       /* +0x2FC when non-zero, the enable is refused */
} Character;

/* The type record: the four floats this routine reads. */
typedef struct {
    uint32_t vtable;
    uint8_t  pad_0x04[0x1D0];
    float    speed_limit_a;     /* +0x1D4 */
    uint8_t  pad_0x1D8[0x74];
    float    field_0x24C;       /* +0x24C compared against the velocity's z */
    float    speed_limit_b;     /* +0x250 */
    uint8_t  pad_0x254[0x198];
    float    field_0x3EC;       /* +0x3EC added to accum+0x1B8 */
} TypeRecord;

/* The character's +0x134 sub-object. */
typedef struct {
    uint32_t vtable;
    uint8_t  pad_0x04[0x1B0];
    float    field_0x1B4;       /* +0x1B4 written unless the compare was unordered */
    float    field_0x1B8;       /* +0x1B8 */
} Accum;

static float gfloat(uint32_t va) { return *GUEST(const float, va); }
static uint32_t gu32(uint32_t va) { return *GUEST(const uint32_t, va); }

/* fcom condition codes. C3 is set for equal AND unordered, so "less" and
 * "greater" both have to exclude it explicitly; a bare C0 test would call NaN
 * "less", which is not what the flags say. */
static int x87_lt(double a, double b)
{
    return (x87_compare(a, b) & (X87_C0 | X87_C3)) == X87_C0;
}

static int x87_eq(double a, double b)
{
    return (x87_compare(a, b) & (X87_C0 | X87_C3)) == X87_C3;
}

static int x87_gt(double a, double b)
{
    return (x87_compare(a, b) & (X87_C0 | X87_C3)) == 0;
}

static uint32_t bits_of_float(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}

/* [[owner+0x4C] + 0x08], or 0 when there is no flags object. The original
 * repeats this four times inline, re-reading the pointer each time rather than
 * reusing the last value; that is preserved because callees sit between them. */
static uint32_t owner_flags(uint32_t flags_obj)
{
    return flags_obj ? gu32(flags_obj + 8u) : 0u;
}

void movement_owner_update(uint32_t o, uint32_t frame, uint32_t dt_bits)
{
    Owner *m = GUEST(Owner, o);
    const uint32_t vec1 = frame + 0x10u;      /* velocity scratch, first pass */
    const uint32_t vec2 = frame + 0x1Cu;      /* velocity scratch, second pass */

    /* Freeze gate. The original jumps straight to its epilogue from here, so
     * nothing below runs - not even the +0x28D clear. */
    if (*GUEST(const uint8_t, gu32(ENGINE_SINGLETON) + 0x303Cu))
        return;

    const uint32_t vt = m->vtable;
    const uint32_t character = m->character;
    const uint32_t type_rec = GUEST(const Character, character)->type_record;
    const TypeRecord *tr = GUEST(TypeRecord, type_rec);
    const uint32_t flags = owner_flags(m->flags_obj);

    /* ---- 1. snap the velocity's length to the type record's limit ----
     *
     * [vt+0x1C] (0x00082250) fills vec1 with the velocity. The limit is +0x250
     * when flag bit 2 or bit 0 is set, +0x1D4 otherwise, times 1.5.
     */
    uint32_t args1[1] = { vec1 };
    guest_thiscall(gu32(vt + 0x1Cu), o, 1, args1);

    guest_call(FN_VEC3_LENGTH, vec1, g_edx, 0, NULL);
    const double length = guest_pop_st0();

    const double limit = x87_mul(
        (((flags >> 2) & 1u) || (flags & 1u)) ? tr->speed_limit_b : tr->speed_limit_a,
        gfloat(SPEED_SCALE));

    /* Equal or unordered leaves the velocity alone; any other length is
     * normalised and then scaled to the limit exactly. */
    if (!(x87_compare(length, limit) & (X87_C0 | X87_C3))) {
        const double scale = x87_div(gfloat(FLOAT_ONE), length);
        uint32_t a[1] = { bits_of_float((float)scale) };
        guest_call(FN_VEC3_SCALE, vec1, vec1, 1, a);

        uint32_t b[1] = { bits_of_float((float)limit) };
        guest_call(FN_VEC3_SCALE, vec1, vec1, 1, b);

        /* [vt+0x20] (0x00052070) refetches the velocity and stores the
         * horizontal speed at owner+0x10 itself. */
        uint32_t c[1] = { vec1 };
        guest_thiscall(gu32(vt + 0x20u), o, 1, c);
    }

    /* ---- 2. horizontal speed, from a second fetch ---- */
    uint32_t args2[1] = { vec2 };
    guest_thiscall(gu32(vt + 0x1Cu), o, 1, args2);

    /* The original squares y first, then x, then adds. Same value; the order is
     * kept because it is what the FPU stack does. */
    const double vy = gfloat(vec2 + 4u);
    const double vx = gfloat(vec2);
    const double sum = x87_add(x87_mul(vy, vy), x87_mul(vx, vx));
    uint32_t sarg[1] = { bits_of_float((float)sum) };
    guest_call(FN_SQRTF, 0, 0, 1, sarg);
    m->horiz_speed = (float)guest_pop_st0();

    /* ---- 3. the pair that runs before the smoothing ---- */
    m->flag_0x28E = 0;
    guest_thiscall(FN_PRE_TICK, o, 0, NULL);
    guest_thiscall(FN_CHANNELS_TICK, o, 1, &dt_bits);

    /* ---- 4. enable or disable the jetpack sub-object ----
     *
     * The position comes from the character's +0x18 sub-object. Its
     * vtable+0x00 is a plain `ret`, which the stack balance forces: three pushes
     * precede 0x00051BE0's `ret 0xc`, so if this one popped anything the
     * epilogue would pop garbage and crash immediately.
     */
    const uint32_t sub = character + 0x18u;
    uint32_t zero = 0u;
    const uint32_t pos = guest_thiscall(gu32(gu32(sub)), sub, 1, &zero);

    /* Pushed in the original's order: 0, pos, dt - and the last push is the
     * first argument, so dt leads here. */
    uint32_t three[3] = { dt_bits, pos, 0u };
    guest_thiscall(gu32(vt + 0x40u), o, 3, three);

    /* `fcomp` + `test ah, 0x41` + `jp`. PF is the parity of the masked status
     * bits, and the harness's own encoding (recomp_types.h: RECOMP_FCMP_CC) is
     * greater = 0x0000, less = 0x0100, equal = 0x4000, unordered = 0x4500, so in
     * AH the bits are C0 = 0x01, C2 = 0x04, C3 = 0x40 and the mask 0x41 is C3|C0:
     *   greater   -> 0x00, even -> jump
     *   less      -> 0x01, odd  -> fall through
     *   equal     -> 0x40, odd  -> fall through      <-- one bit, not two
     *   unordered -> 0x41, even -> jump
     * So the path continues for less OR EQUAL - `+0x80 <= 0` - and NaN goes to
     * the disable. An earlier version of this comment read the equal case as even
     * and concluded the fall-through was strictly less, which the port then
     * implemented; the difference is the exact-zero case. */
    bool disable = !(x87_lt(m->field_0x80, gfloat(FLOAT_ZERO)) ||
                     x87_eq(m->field_0x80, gfloat(FLOAT_ZERO)));
    if (!disable) {
        if (!(flags & 0x200u)) {
            disable = true;                       /* flag bit 9 */
        } else if (GUEST(const Character, character)->field_0x2FC) {
            disable = true;
        } else {
            const uint32_t mv = m->movement;
            const uint32_t not_closed =
                guest_thiscall(gu32(gu32(mv) + 0x94u), mv, 0, NULL) & 0xFFu;
            if (not_closed) {
                disable = true;                   /* the jetpack must be Closed */
            } else if (m->mode == 0x96u) {
                disable = false;
            } else if (m->mode != 0xA0u) {
                disable = true;
            } else {
                /* `fcomp` + `test ah,0x41` + `jne`: skip when C0 or C3 is set,
                 * i.e. enable only when vec1.z is strictly ABOVE +0x24C. */
                disable = !x87_gt(gfloat(vec1 + 8u), tr->field_0x24C);
            }
        }
    }
    guest_thiscall(disable ? FN_CHAR_DISABLE : FN_CHAR_ENABLE,
                   character + 0x274u, 0, NULL);

    /* ---- 5. the accumulator ----
     *
     * counter == 1000 goes through the flag test; counter > 1 skips it; 0 or 1
     * goes through the flag test too. The `jg` is signed.
     */
    const uint32_t c1bc = m->counter_0x1BC;
    bool do_accum;
    if (c1bc == 1000u)
        do_accum = (flags & 4u) != 0;
    else if ((int32_t)c1bc > 1)
        do_accum = true;
    else
        do_accum = (flags & 4u) != 0;

    if (do_accum) {
        const uint32_t acc = GUEST(const Character, character)->accum;
        const Accum *a = GUEST(Accum, acc);
        const double v = x87_add(tr->field_0x3EC, a->field_0x1B8);
        /* `test ah, 5` masks C2 and C0 (in AH: C0 = 0x01, C2 = 0x04). With the
         * harness's encoding - greater 0x0000, less 0x0100, equal 0x4000,
         * unordered 0x4500 - the mask leaves: greater 0x00 even, less 0x01 odd,
         * equal 0x00 even, unordered 0x05 even. So `jp` is taken for everything
         * except less, and the fall-through - the store - is STRICTLY less. An
         * equal value does not re-store. Not a maximum, and not "<=": the
         * equality case is what makes this strict. */
        const uint16_t cc = x87_compare(v, a->field_0x1B4) & (X87_C0 | X87_C2);
        if (cc == X87_C0 || cc == X87_C2)
            *GUEST(float, acc + 0x1B4u) = (float)v;
    }

    /* ---- 6. the two state calls ---- */
    const uint32_t mv = m->movement;
    if (guest_thiscall(gu32(gu32(mv) + 0x98u), mv, 0, NULL) & 0xFFu)
        guest_thiscall(FN_STATE_A, o, 0, NULL);
    guest_thiscall(FN_STATE_CHECK, o, 0, NULL);
    m->flag_0x28D = 0;
}

/* ---- glue ---- */

void movement_glue_owner_update(void)
{
    const uint32_t o = g_ecx;
    const uint32_t dt = guest_arg(0);
    const uint32_t entry_esp = g_esp;

    /* The original's frame: sub esp, 0x20, then two pushes, so its stable esp
     * sits 0x28 below entry. Callees are handed addresses inside it, so it has
     * to be guest memory, not host locals. */
    g_esp = entry_esp - 0x28u;

    movement_owner_update(o, g_esp, dt);

    g_esp = entry_esp;
    /* `ret 4` at 0x00051497: the callee pops the dt. */
    guest_return(4);
}

/* Every write happens inside a callee whose ranges this routine cannot enumerate,
 * and the routine integrates position, so the shadow harness runs the original.
 * Verified by running on it instead. */
int movement_owner_writes_decline(GuestRange *out, int max)
{
    (void)out;
    (void)max;
    return -1;
}
