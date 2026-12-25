/*
 * 0x00051270 - the per-frame movement update.
 * 0x00051680 - the same object's message handler, which is what calls it.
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
#include <stddef.h>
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
    uint32_t session;           /* +0x04 the session object: +0x30 the world, +0x38 the audio */
    uint8_t  pad_0x08[0x08];
    float    horiz_speed;       /* +0x10 sqrt(vx^2 + vy^2), rewritten every frame */
    uint8_t  pad_0x14[0x1C];
    uint32_t fsm;               /* +0x30 the state machine, embedded; 0x00074840 runs it */
    uint8_t  pad_0x34[0x14];
    uint32_t mode;              /* +0x48 compared against 0x96 and 0xA0 below */
    uint32_t flags_obj;         /* +0x4C -> +0x08 holds the flag dword */
    uint8_t  pad_0x50[0x1C];
    uint32_t character;         /* +0x6C */
    uint8_t  pad_0x70[0x08];
    float    height;            /* +0x78 FLT_MAX means "not measured" */
    uint32_t state_id;          /* +0x7C one of four markers; see 0x00052950 */
    float    field_0x80;        /* +0x80 compared against 0.0 */
    uint8_t  pad_0x84[0x04];
    uint32_t movement;          /* +0x88 the movement controller (vtable 0x00229A50) */
    uint32_t message_list;      /* +0x8C an embedded message list: the field holds its vtable */
    uint8_t  pad_0x90[0x12C];
    uint32_t counter_0x1BC;     /* +0x1BC compared against 1 and 1000 */
    uint8_t  pad_0x1C0[0x04];
    float    vertical_now;      /* +0x1C4 the pair the landing gate compares */
    float    vertical_prev;     /* +0x1C8 */
    uint8_t  pad_0x1CC[0x28D - 0x1CC];
    uint8_t  flag_0x28D;        /* +0x28D cleared at the end of the normal path */
    uint8_t  flag_0x28E;        /* +0x28E cleared before FN_PRE_TICK */
    uint8_t  pad_0x290[0x0C];
    float    last_landing;      /* +0x29C the clock reading of the last landing sound */
    uint32_t blend_0x2A0[3];    /* +0x2A0 a smoothing channel (see Blend in timing.c) */
} Owner;

_Static_assert(offsetof(Owner, session) == 0x04, "Owner.session");
_Static_assert(offsetof(Owner, horiz_speed) == 0x10, "Owner.horiz_speed");
_Static_assert(offsetof(Owner, fsm) == 0x30, "Owner.fsm");
_Static_assert(offsetof(Owner, mode) == 0x48, "Owner.mode");
_Static_assert(offsetof(Owner, character) == 0x6C, "Owner.character");
_Static_assert(offsetof(Owner, movement) == 0x88, "Owner.movement");
_Static_assert(offsetof(Owner, message_list) == 0x8C, "Owner.message_list");
_Static_assert(offsetof(Owner, counter_0x1BC) == 0x1BC, "Owner.counter_0x1BC");
_Static_assert(offsetof(Owner, vertical_now) == 0x1C4, "Owner.vertical_now");
_Static_assert(offsetof(Owner, vertical_prev) == 0x1C8, "Owner.vertical_prev");
_Static_assert(offsetof(Owner, flag_0x28D) == 0x28D, "Owner.flag_0x28D");
_Static_assert(offsetof(Owner, last_landing) == 0x29C, "Owner.last_landing");
_Static_assert(offsetof(Owner, blend_0x2A0) == 0x2A0, "Owner.blend_0x2A0");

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

/* ======================================================================
 * 0x00051680 - the owner's message handler
 *
 * The role, in one sentence: this is the routine the engine addresses with a
 * crc'd message on the movement owner object, and on the per-frame `simulate`
 * message it is what runs the movement update above.
 *
 * It has no direct callers: it is slot +0x58 of the owner's vtable 0x00229C48,
 * which the constructors at 0x00051F50 and 0x000520F0 store as the object's own
 * vtable pointer. That settles the conflict issues/003 recorded: 0x00229C48 is a
 * vtable, not string data. The "string data" reading came from a file-offset
 * delta of 0x398C where the .rdata section's is 0x3A20 - off by 0x94, which is
 * exactly how VA 0x00229A98 comes to read "Foliage" and 0x00229C48 "GetBodyTwist"
 * instead of the pointers that are really there.
 *
 * It is a thiscall on the owner with one stack argument, the message, and it ends
 * `ret 4`. The message's kind is at +0x04 and its payload at +0x08 onwards; the
 * four kinds it knows, decoded with the title's own hash (0x000D54A0, the
 * case-insensitive CRC-32/MPEG-2 in strcrc.c):
 *
 *   0xD2EB1B81 "simulate"     the per-frame update - the body of this issue
 *   0xBD7A6353 "presimulate"  0x000510B0, the pass that runs before the physics
 *   0xD4247DF0 "collide"      the collision response: knockdown damage and the
 *                              landing sound
 *   0xCEE59BD2 (not reversed) a property set: +0x10 names the property, +0x20
 *                              the value. "jetpack" + "on"/"true" asks the
 *                              movement controller for a jump; "jetpack" with
 *                              anything else asks for the closing state. Any
 *                              other property is handed to the state machine.
 *
 * Anything else returns without doing anything, as does the whole routine while
 * the byte at [[0x00286768] + 0x303C] is set - the same freeze gate 0x00051270
 * has, and the reason it is here too: the engine only drives the movement update
 * through this handler.
 *
 * The frame is the original's own: sub esp,0xB8 and two pushes, so its stable esp
 * sits 0xC0 below entry, and the collide branch pushes two more registers. Callees
 * are handed addresses inside it - the state machine's result slot, the message
 * object, the damage record, the direction vector - so those slots have to be
 * guest memory, not host locals.
 *
 * Shadow verification is declined for the same reason as 0x00051270, and for one
 * more: this routine posts messages, plays sounds and applies damage, so running
 * it twice per frame is not a comparison, it is a different game. It is verified
 * by running the game on it.
 */

/* ---- the four message kinds and the names they carry ---- */
#define MSG_SIMULATE       0xD2EB1B81u  /* "simulate" */
#define MSG_PRESIMULATE    0xBD7A6353u  /* "presimulate" */
#define MSG_COLLIDE        0xD4247DF0u  /* "collide" */
#define MSG_SET_PROPERTY   0xCEE59BD2u  /* not reversed: a property set */
#define MSG_RECHARGE       0xCFB61F0Bu  /* "Recharge", posted to the list at +0x8C */
#define PROP_JETPACK       0xB2EE55D9u  /* "jetpack": the property name at +0x10 */
#define VALUE_ON           0xB3019A5Du  /* "on": the value at +0x20 */
#define VALUE_TRUE         0x860C3928u  /* "true" */

/* ---- what a collision is with, and what it is called ---- */
#define KIND_KNOCKDOWN     0x4A9C5006u  /* "knockdown": the response at +0x2C */
#define CLASS_VEHICLE      0x1975BCEDu
#define CLASS_BUILDING     0xAB958B2Cu  /* "building" */
#define CLASS_CREATURE     0x6E347C52u
#define CLASS_CRYPTO       0x54473A6Eu  /* what 0x00015620 casts the victim to */
#define SND_LAND_ON_CAR    0x37BA0F90u  /* "land_on_car" */
#define SND_LAND_ON_BUILDING 0xBF7293A2u /* "land_on_building" */
#define SND_LAND_ON_CREATURE 0xADE052F0u /* not reversed: the creature case */
#define CRC_LAND_ON        0x0F4AC444u  /* string_crc("land_on_") used as a seed */
#define SURFACE_NAMES      0x00247950u  /* the table the surface name is read from */

/* ---- constants the routine reads from the image ---- */
#define SPEED_SQ_LIMIT     0x002289E4u  /* 9.0f: over this, steer by the vehicle's yaw */
#define DOT_FACING_LIMIT   0x002294A8u  /* 0.75f */
#define DOT_UP_LIMIT       0x00225DCCu  /* 0.8f */
#define LANDING_PERIOD     0x00228B00u  /* 0.2f: the shortest gap between landing sounds */
#define VOLUME_SCALE       0x00229C3Cu  /* -1/12 */
#define ZERO_VEC3          0x00278BECu   /* three zero dwords */
#define CLOCK_FIELD        0x0000000Cu   /* +0x0C in the engine singleton: the clock */

/* ---- callees ---- */
#define FN_MOVEMENT_UPDATE 0x00051270u  /* thiscall on the owner, dt; ret 4 */
#define FN_FSM_PUMP        0x00074840u  /* thiscall on owner+0x30; 3 args; ret 0xC */
#define FN_PRE_SIMULATE    0x000510B0u  /* thiscall on the owner, dt; ret 4 */
#define FN_BLEND_TOWARD    0x0005BC30u  /* thiscall on a Blend; (target, rate*); ret 8 */
#define FN_CLOSING_REQUEST 0x0004FBF0u  /* thiscall on the movement controller; plain ret */
#define FN_JUMP_REQUEST    0x0009Cu     /* the movement controller's vtable slot */
#define FN_MESSAGE_INIT    0x00111440u  /* ecx = the object, 1 arg; ret 4 */
#define FN_MESSAGE_VTABLE  0x00229C38u
#define FN_POST_MESSAGE    0x00008u     /* the list's vtable slot */
#define FN_AS_RIGIDBODY    0x00051010u  /* ecx = the object; plain ret; the object or 0 */
#define FN_RIGIDBODY_VEL   0x00051050u  /* thiscall, out vec3; ret 4 */
#define FN_AS_42760        0x00042760u  /* the other velocity source; plain ret */
#define FN_42760_VEL       0x0012CFE0u  /* thiscall, out vec3; ret 4 */
#define FN_CLASS_QUERY     0x0001Cu     /* "is this object of class crc?", vtable slot */
#define FN_KNOCKDOWN_QUERY 0x00078u     /* the collided-with object's response id, slot */
#define FN_DAMAGE_VTABLE   0x000BCu     /* the character's damage component, field */
#define FN_DAMAGE_TAKE     0x00000u     /* its vtable slot +0x00: take a record */
#define FN_DAMAGE_INIT     0x00015820u  /* ecx = the record, 5 args; ret 0x14 */
#define FN_AS_CRYPTO       0x00015620u  /* ecx = the object; plain ret; the creature or 0 */
#define FN_VEC3_LENGTH_SQ  0x000D4EA0u  /* ecx = vec3; plain ret; float in ST0 */
#define FN_VEC3_DOT        0x000D4DD0u  /* ecx = a, edx = b; plain ret; float in ST0 */
#define FN_FAST_SIN        0x000D44D0u
#define FN_FAST_COS        0x000D4420u
#define FN_CLAMP           0x00017EA0u  /* (x, lo, hi); ret 0xC; float in ST0 */
#define FN_EVENT_INIT      0x00050940u  /* ecx = the event, 3 args; ret 0xC */
#define FN_LANDING_REPLY   0x00050970u  /* thiscall on the owner, a vec3; ret 4 */
#define FN_PLAY_SOUND      0x00108960u  /* thiscall on the audio object; (crc, vol); ret 8 */
#define FN_STRING_CRC      0x000D54A0u  /* ecx = string, edx = seed; plain ret */

/* The message, as far as this routine reads it. +0x20 is two different things
 * depending on the kind, so it is left unnamed. */
typedef struct {
    uint32_t vtable;            /* +0x00 */
    uint32_t kind;              /* +0x04 one of the MSG_ ids */
    float    dt;                /* +0x08 the frame time */
    uint8_t  pad_0x0C[0x04];
    uint32_t property;          /* +0x10 a property set: the property name */
    uint8_t  pad_0x14[0x04];
    float    impulse[3];        /* +0x18 a collision: the impulse, x y z */
    uint8_t  pad_0x24[0x08];
    uint32_t other;             /* +0x2C a collision: what was hit */
} Message;
_Static_assert(offsetof(Message, kind) == 0x04, "Message.kind");
_Static_assert(offsetof(Message, impulse) == 0x18, "Message.impulse");
_Static_assert(offsetof(Message, other) == 0x2C, "Message.other");

/* The engine singleton, as far as this routine reaches into it. */
typedef struct {
    uint8_t  pad_0x00[0x0C];
    float    clock;             /* +0x0C seconds since the level started */
    uint8_t  pad_0x10[0x302C];
    uint8_t  frozen;            /* +0x303C the freeze gate */
} Engine;
_Static_assert(offsetof(Engine, clock) == 0x0C, "Engine.clock");
_Static_assert(offsetof(Engine, frozen) == 0x303C, "Engine.frozen");

static const Engine *engine(void) { return GUEST(const Engine, gu32(ENGINE_SINGLETON)); }

/* `fcomp` + `test ah,0x41` + `jne`: the branch is taken for less, equal and
 * NaN alike, so the fall-through is strictly greater and nothing else. */
static int gt_only(double a, double b)
{
    return (x87_compare(a, b) & (X87_C0 | X87_C3)) == 0;
}

/* `fucompp` + `test ah,0x44` + `jnp`: the mask is C3|C2, whose bit counts are
 * greater 0, less 0, equal 1, unordered 2, and `jnp` goes on an odd count - so
 * only EQUAL leaves, and a NaN falls through. */
static int x87_equal(double a, double b)
{
    return (x87_compare(a, b) & (X87_C3 | X87_C2)) == X87_C3;
}

/* Resolve the handle the message carries to the object behind it. The original
 * calls this three or four times on the same handle rather than keeping the
 * result; kept, because a callee sits between the calls. */
static uint32_t message_object(uint32_t msg)
{
    const uint32_t h = gu32(msg + 8u);
    return guest_thiscall(gu32(gu32(h) + 0x10u), h, 0, NULL);
}

/* "is this object of that class?" - the query every kind test here uses. */
static int object_is_a(uint32_t obj, uint32_t class_crc)
{
    const uint32_t a[1] = { class_crc };
    return (guest_thiscall(gu32(gu32(obj) + FN_CLASS_QUERY), obj, 1, a) & 0xFF) != 0;
}

/* The state machine at owner+0x30. The caller zeroes the six bytes of its result
 * slot first: the two bytes of the result itself and two dwords past it. */
static void fsm_pump(uint32_t o, uint32_t msg, uint32_t out)
{
    *GUEST(uint16_t, out) = 0;
    *GUEST(uint32_t, out + 4u) = 0;
    *GUEST(uint32_t, out + 8u) = 0;
    const uint32_t a[3] = { o, msg, out };
    guest_thiscall(FN_FSM_PUMP, o + 0x30u, 3, a);
}

/* ---- 0xCEE59BD2: the property set ---- */

static void message_property(uint32_t o, uint32_t msg, uint32_t f)
{
    if (gu32(msg + 0x10u) != PROP_JETPACK) {
        fsm_pump(o, msg, f + 0xCu);
        return;
    }

    const uint32_t value = gu32(msg + 0x20u);
    const uint32_t mv = gu32(o + 0x88u);
    if (value == VALUE_ON || value == VALUE_TRUE)
        guest_thiscall(gu32(gu32(mv) + FN_JUMP_REQUEST), mv, 0, NULL);
    else
        guest_thiscall(FN_CLOSING_REQUEST, mv, 0, NULL);
}

/* ---- 0xD2EB1B81: the per-frame update ---- */

static void message_simulate(uint32_t o, uint32_t msg, uint32_t f)
{
    Owner *m = GUEST(Owner, o);
    const uint32_t tr = GUEST(const Character, m->character)->type_record;
    const uint32_t dt_bits = gu32(msg + 8u);

    /* Smooth the channel at +0x2A0 toward the horizontal speed, with a rate of
     * type_record+0x1D8 per second. The rate lives in a scratch slot because
     * blend_toward writes the clamped value back through it; the original's slot
     * is one it had just pushed and never reads again, so any scratch will do. */
    const uint32_t rate_slot = f + 0x40u;
    *GUEST(float, rate_slot) =
        (float)x87_mul(gfloat(tr + 0x1D8u), *GUEST(const float, msg + 8u));
    const uint32_t ba[2] = { gu32(o + 0x10u), rate_slot };
    guest_thiscall(FN_BLEND_TOWARD, o + 0x2A0u, 2, ba);

    fsm_pump(o, msg, f + 0xCu);

    /* The movement update. This is the only caller of 0x00051270 the lifted code
     * has, direct or through a vtable. */
    guest_thiscall(FN_MOVEMENT_UPDATE, o, 1, &dt_bits);

    /* Post "Recharge" to the list at +0x8C. The object is three words: the
     * vtable, the message crc, and the frame time. */
    const uint32_t obj = f + 0x2Cu;
    const uint32_t ia[1] = { MSG_RECHARGE };
    guest_thiscall(FN_MESSAGE_INIT, obj, 1, ia);
    *GUEST(uint32_t, obj + 8u) = dt_bits;
    *GUEST(uint32_t, obj) = FN_MESSAGE_VTABLE;   /* the constructor already wrote this */

    const uint32_t list_head = o + 0x8Cu;   /* the list is embedded: this is its address */
    const uint32_t pa[1] = { obj };
    guest_thiscall(gu32(gu32(list_head) + FN_POST_MESSAGE), list_head, 1, pa);
}

/* ---- 0xD4247DF0: the collision response ---- */

/* The knockdown case: the creature that was hit takes a damage record built
 * from its own two fields and the message's impulse. */
static void knockdown_damage(uint32_t o, uint32_t msg, uint32_t rec)
{
    const uint32_t victim = guest_thiscall(FN_AS_CRYPTO, message_object(msg), 0, NULL);
    if (!victim)
        return;

    const uint32_t sub = gu32(victim + 0x59Cu);
    const uint32_t a[6] = { sub, 0u, 0u, 0u, 1u, 0u };
    guest_thiscall(gu32(gu32(victim) + 0x6Cu), victim, 6, a);

    const uint32_t owner_of_victim = gu32(victim + 0x1Cu);
    const uint32_t d[5] = { gu32(owner_of_victim + 0x5D8u), owner_of_victim + 0x5C4u,
                            0u, 0xFFFFFFFFu, 0u };
    guest_thiscall(FN_DAMAGE_INIT, rec, 5, d);

    /* The impulse goes in at record+0x28, the field the init leaves zero. */
    *GUEST(uint32_t, rec + 0x28u) = gu32(msg + 0x18u);
    *GUEST(uint32_t, rec + 0x2Cu) = gu32(msg + 0x1Cu);
    *GUEST(uint32_t, rec + 0x30u) = gu32(msg + 0x20u);

    const uint32_t dmg = gu32(o + 0x6Cu) + FN_DAMAGE_VTABLE;
    const uint32_t t[1] = { rec };
    guest_thiscall(gu32(gu32(dmg) + FN_DAMAGE_TAKE), dmg, 1, t);
}

/* The velocity of whatever was hit, into `out`: a rigidbody's, the other
 * source's, or the zero vector the caller left there. */
static void collision_velocity(uint32_t other, uint32_t scratch, uint32_t out)
{
    const uint32_t rb = guest_thiscall(FN_AS_RIGIDBODY, other, 0, NULL);
    if (rb) {
        /* The original pushes the out pointer, calls the class query a second
         * time with it sitting on the stack (it never reads it), and lets the
         * velocity call pop it with its `ret 4`. Same three calls, same
         * arguments each one sees. */
        const uint32_t a[1] = { scratch };
        guest_thiscall(FN_AS_RIGIDBODY, other, 1, a);
        const uint32_t v = guest_thiscall(FN_RIGIDBODY_VEL, rb, 1, a);
        for (unsigned i = 0; i < 3; i++)
            *GUEST(uint32_t, out + 4u * i) = gu32(v + 4u * i);
        return;
    }

    const uint32_t alt = guest_thiscall(FN_AS_42760, other, 0, NULL);
    if (!alt)
        return;
    const uint32_t a[1] = { scratch };
    guest_thiscall(FN_AS_42760, other, 1, a);
    const uint32_t v = guest_thiscall(FN_42760_VEL, alt, 1, a);
    for (unsigned i = 0; i < 3; i++)
        *GUEST(uint32_t, out + 4u * i) = gu32(v + 4u * i);
}

/* The tail both collision paths reach: four gates, then the landing sound.
 * `s` is the collide branch's esp, two register pushes below the frame. */
static void landing_sound(uint32_t o, uint32_t msg, uint32_t s,
                          uint32_t vehicle, uint32_t building, uint32_t creature)
{
    Owner *m = GUEST(Owner, o);

    /* The impulse's dot with the up axis: a landing is mostly vertical. */
    const uint32_t up = s + 0x40u;
    *GUEST(uint32_t, up) = 0u;
    *GUEST(uint32_t, up + 4u) = 0u;
    *GUEST(uint32_t, up + 8u) = 0x3F800000u;
    guest_call(FN_VEC3_DOT, msg + 0x18u, up, 0, NULL);
    if (!gt_only(guest_pop_st0(), gfloat(DOT_UP_LIMIT)))
        return;

    /* At least 0.2 s since the last one. */
    if (!gt_only(x87_sub(engine()->clock, m->last_landing), gfloat(LANDING_PERIOD)))
        return;

    /* And the vertical value has to have changed since the last time. */
    if (x87_equal(m->vertical_prev, m->vertical_now))
        return;

    /* The volume: clamp(0, vertical_now * -1/12, 1) - so a value below zero
     * gives nothing and one above -12 gives the maximum. The original hands
     * 0.0 as the value and the product as the low bound, which is what makes it
     * a clamp of the product rather than of zero. */
    const uint32_t product = bits_of_float(
        (float)x87_mul(m->vertical_now, gfloat(VOLUME_SCALE)));
    const uint32_t ca[3] = { 0u, product, 0x3F800000u };
    guest_call(FN_CLAMP, 0, 0, 3, ca);
    const uint32_t vol = bits_of_float((float)guest_pop_st0());

    m->vertical_prev = m->vertical_now;

    uint32_t crc;
    if (vehicle) {
        crc = SND_LAND_ON_CAR;
    } else if (building) {
        crc = SND_LAND_ON_BUILDING;
    } else if (creature) {
        crc = SND_LAND_ON_CREATURE;
    } else {
        /* No object of note: hash "land_on_" with the surface name. The seed is
         * the running crc of the prefix, which is how the engine spells a
         * compound name. */
        const uint32_t idx = gu32(gu32(gu32(gu32(o + 4u) + 0x38u) + 0x28u) + 0x10u);
        const uint32_t name = gu32(SURFACE_NAMES + 4u * idx);
        crc = guest_call(FN_STRING_CRC, name, CRC_LAND_ON, 0, NULL);
    }

    const uint32_t audio = gu32(gu32(gu32(o + 4u) + 0x38u) + 0x28u);
    const uint32_t pa[2] = { crc, vol };
    guest_thiscall(FN_PLAY_SOUND, audio, 2, pa);

    m->last_landing = engine()->clock;
}

static void message_collide(uint32_t o, uint32_t msg, uint32_t f)
{
    const uint32_t s = f - 8u;          /* after the two register pushes */
    const uint32_t other = gu32(msg + 0x2Cu);
    const uint32_t dir = s + 0x28u;     /* the direction the hit is measured against */
    const uint32_t vel = s + 0x14u;     /* the thing that was hit's velocity */

    uint32_t vehicle = 0;
    const uint32_t v = message_object(msg);
    if (v && object_is_a(v, CLASS_VEHICLE))
        vehicle = v;

    const uint32_t b = message_object(msg);
    const uint32_t building = (b && object_is_a(b, CLASS_BUILDING)) ? b : 0u;

    const uint32_t c = message_object(msg);
    const uint32_t creature = (c && object_is_a(c, CLASS_CREATURE)) ? c : 0u;

    if (guest_thiscall(gu32(gu32(other) + FN_KNOCKDOWN_QUERY), other, 0, NULL) == KIND_KNOCKDOWN) {
        knockdown_damage(o, msg, s + 0x78u);
    } else {
        if (!vehicle)
            goto tail;
        const uint32_t vd = vehicle + FN_DAMAGE_VTABLE;
        if (guest_thiscall(gu32(gu32(vd) + 0x48u), vd, 0, NULL) & 0xFF)
            goto tail;
    }

    for (unsigned i = 0; i < 3; i++)
        *GUEST(uint32_t, vel + 4u * i) = gu32(ZERO_VEC3 + 4u * i);
    collision_velocity(other, s + 0x6Cu, vel);

    guest_thiscall(FN_VEC3_LENGTH_SQ, vel, 0, NULL);
    if (gt_only(guest_pop_st0(), gfloat(SPEED_SQ_LIMIT))) {
        /* Fast enough to steer by the vehicle's own yaw: the direction is
         * (cos, sin, 0) of the angle at [[vehicle vt+0xF8]() + 0x44]. */
        const uint32_t yaw_src = guest_thiscall(gu32(gu32(vehicle) + 0xF8u), vehicle, 0, NULL);
        const uint32_t angle = gu32(yaw_src + 0x44u);
        *GUEST(uint32_t, vel) = angle;
        guest_call(FN_FAST_SIN, 0, 0, 1, &angle);
        const uint32_t sn = bits_of_float((float)guest_pop_st0());
        guest_call(FN_FAST_COS, 0, 0, 1, &angle);
        *GUEST(uint32_t, dir) = bits_of_float((float)guest_pop_st0());
        *GUEST(uint32_t, dir + 4u) = sn;
        *GUEST(uint32_t, dir + 8u) = 0u;
    } else {
        if (!(guest_thiscall(gu32(gu32(vehicle) + 0xDCu), vehicle, 0, NULL) & 0xFF))
            goto tail;
        const uint32_t sub = vehicle + 0xC0u;   /* embedded: this is its address */
        const uint32_t a[1] = { dir };
        guest_thiscall(gu32(gu32(sub) + 0x18u), sub, 1, a);
    }

    /* The impulse has to be mostly along that direction. */
    guest_call(FN_VEC3_DOT, dir, msg + 0x18u, 0, NULL);
    if (!gt_only(guest_pop_st0(), gfloat(DOT_FACING_LIMIT)))
        goto tail;

    /* An optional event to the world's +0x138 object, then the landing reply. */
    const uint32_t world = gu32(gu32(o + 4u) + 0x30u);
    if (*GUEST(const uint8_t, gu32(world + 0x134u) + 0x80u)) {
        const uint32_t evt = s + 0x4Cu;
        const uint32_t ea[3] = { 0x7A79A6EAu, 0u, 0u };
        guest_thiscall(FN_EVENT_INIT, evt, 3, ea);
        const uint32_t tgt = gu32(world + 0x138u);
        const uint32_t pa[1] = { evt };
        guest_thiscall(gu32(gu32(tgt) + 8u), tgt, 1, pa);
    }
    const uint32_t ra[1] = { dir };
    guest_thiscall(FN_LANDING_REPLY, o, 1, ra);

tail:
    landing_sound(o, msg, s, vehicle, building, creature);
}

void movement_owner_message(uint32_t o, uint32_t f)
{
    if (engine()->frozen)
        return;

    const uint32_t msg = gu32(f + 0xC4u);
    const uint32_t kind = gu32(msg + 4u);

    /* The original's own dispatch order, an unsigned split on the id. Two later
     * places re-read the id and bail if it is not "collide"; they can never
     * fire, since every path that reaches them came through the test below. */
    if (kind == MSG_SIMULATE) {
        message_simulate(o, msg, f);
    } else if (kind > MSG_SIMULATE) {
        if (kind == MSG_COLLIDE)
            message_collide(o, msg, f);
    } else if (kind == MSG_PRESIMULATE) {
        const uint32_t dt = gu32(msg + 8u);
        guest_thiscall(FN_PRE_SIMULATE, o, 1, &dt);
    } else if (kind == MSG_SET_PROPERTY) {
        message_property(o, msg, f);
    }
}

/* ---- glue ---- */

void movement_glue_owner_message(void)
{
    const uint32_t o = g_ecx;
    const uint32_t entry_esp = g_esp;

    /* sub esp,0xB8 and two pushes: the frame sits 0xC0 below entry, and the
     * message is the caller's argument at entry + 4, i.e. frame + 0xC4. */
    const uint32_t frame = entry_esp - 0xC0u;
    g_esp = frame;

    movement_owner_message(o, frame);

    g_esp = entry_esp;
    guest_return(4);
}

/* It posts messages, plays sounds and applies damage through callees whose
 * ranges it cannot enumerate, so the shadow harness runs the original. */
int movement_message_writes_decline(GuestRange *out, int max)
{
    (void)out;
    (void)max;
    return -1;
}

/*
 * 0x00054680 - the owner's Move (vtable 0x00229C48 +0x50): what the scripts'
 * `player.Move(a0, a1, a2, a3)` reaches, through the binding at 0x00083EC0 and
 * the thunk 0x000818B0 (`jmp [vt+0x50]` on the body at player+0x30 -> +0x130).
 * For the character the scripts pass (left X, 0, left Y, jump) every frame
 * (site_movement.lua), so a3 is the jump button: the jetpack's thrust input.
 * thiscall, four stack arguments, `ret 0x10`. Read instruction by instruction
 * (2026-12-17):
 *
 *  1. Input lockout: unless +0x80 <= 0 AND the flag dword has 0x200, a0, a2, a3
 *     are zeroed and +0x80 counts down by the world dt. (The `test ah,0x41` +
 *     `jp` takes the lockout for greater and for NaN.)
 *  2. +0x291 = 0. The world's freeze byte (+0x303C) or a move state in
 *     {0x6E, 0xC8, 0x104, 0x10E, 0x118, 0x140, 0x14A, 0xBB8} ends it here (the
 *     byte table at 0x548F4 picks the first four; compares the rest).
 *  3. V = vt+0x1C (a vec3 out); 0x50FC0. If the character's vt+0xDC: V.z +=
 *     dt x type+0x1CC. In mode 0x136, 0x0A or 0x82: vt+0x20(V) and stop.
 *  4. |a0|, |a2| or |a3| over 0.001 (0xD41A0, in that order, stopping at the
 *     first) sets +0x28D. +0x1E0 = +0x18. a3's slot is zeroed and handed by
 *     pointer to 0x54060(dt, a0, a2, &S, &a3, &V), then 0x54200(dt, &S, a3, &V).
 *  5. [[character+0x138]+0x58] cast to 0xF762918F (0x53FB0): its +0x1B0 = a0.
 *  6. V = *0x54590(&out, V by value). The object at +0xC4, cast to 0x38082939
 *     (0x53FD0), gets the stick S at +0xC4/+0xC8. vt+0x20(V). Then that
 *     object's vt+0xA4 with the a3 read before step 4 (0 under the lockout).
 *
 * The frame is the original's (E0 = esp at entry): dt at E0-0x28, V at E0-0x24,
 * S at E0-0x18, the 0x54590 result at E0-0x0C; callees write through those. */
#define FN_OWNER_TICK_50FC0 0x00050FC0u  /* thiscall on the owner, plain ret */
#define FN_ABS_F            0x000D41A0u  /* stdcall (float): |x| in ST0 */
#define FN_MOVE_STEER       0x00054060u  /* thiscall, 6 args, ret 0x18 */
#define FN_MOVE_APPLY       0x00054200u  /* thiscall, 4 args, ret 0x10 */
#define FN_MOVE_FRAME       0x00054590u  /* thiscall (&out, vec3 by value): eax = &out */
#define FN_CAST_F762918F    0x00053FB0u  /* thiscall: ecx if it is that class, else 0 */
#define FN_CAST_38082939    0x00053FD0u
#define F_MOVE_DEADZONE     0x00226178u  /* 0.001f */

static uint32_t owner_vcall(uint32_t obj, uint32_t off, unsigned n, const uint32_t *a)
{
    return guest_call(gu32(gu32(obj) + off), obj, g_edx, n, a);
}

static bool move_state_ends_move(uint32_t s)
{
    switch (s) {
    case 0x6Eu: case 0xC8u: case 0x104u: case 0x10Eu:
    case 0x118u: case 0x140u: case 0x14Au: case 0xBB8u:
        return true;
    default:
        return false;
    }
}

static bool over_deadzone(uint32_t bits)
{
    guest_call(FN_ABS_F, 0u, g_edx, 1, &bits);
    return guest_pop_st0() > gfloat(F_MOVE_DEADZONE);
}

void movement_owner_move(uint32_t o, uint32_t E0)
{
    const uint32_t L_DT = E0 - 0x28u, V = E0 - 0x24u, S = E0 - 0x18u, OUT = E0 - 0x0Cu;
    const uint32_t A0 = E0 + 4u, A2 = E0 + 0xCu, A3 = E0 + 0x10u;
    uint32_t world = gu32(ENGINE_SINGLETON);
    Owner *ow = GUEST(Owner, o);

    *GUEST(uint32_t, L_DT) = gu32(world + 0x10u);

    /* 1. the input lockout */
    {
        const float t = ow->field_0x80;
        bool lock = !(t < gfloat(FLOAT_ZERO) || t == gfloat(FLOAT_ZERO));
        if (!lock)
            lock = !(owner_flags(ow->flags_obj) & 0x200u);
        if (lock) {
            *GUEST(uint32_t, A0) = 0u;
            *GUEST(uint32_t, A2) = 0u;
            *GUEST(uint32_t, A3) = 0u;
            ow->field_0x80 = (float)x87_sub(ow->field_0x80, gfloat(L_DT));
        }
    }

    /* 2. frozen, or a move state that takes no steering */
    const uint32_t state = gu32(ow->flags_obj);
    const uint32_t mode = ow->mode;
    *GUEST(uint8_t, o + 0x291u) = 0;
    world = gu32(ENGINE_SINGLETON);
    if (*GUEST(uint8_t, world + 0x303Cu) || move_state_ends_move(state))
        return;

    /* 3. the body's vector, and the character's vertical push */
    const uint32_t v_addr = V;
    owner_vcall(o, 0x1Cu, 1, &v_addr);
    guest_thiscall(FN_OWNER_TICK_50FC0, o, 0, NULL);
    if (owner_vcall(ow->character, 0xDCu, 0, NULL) & 0xFFu) {
        const uint32_t typ = gu32(ow->character + 0x1Cu);
        *GUEST(float, V + 8u) = (float)x87_add(x87_mul(gfloat(L_DT), gfloat(typ + 0x1CCu)),
                                               gfloat(V + 8u));
    }
    if (mode == 0x136u || mode == 0x0Au || mode == 0x82u) {
        owner_vcall(o, 0x20u, 1, &v_addr);
        return;
    }

    /* 4. any input at all, then steering */
    if (over_deadzone(gu32(A0)) || over_deadzone(gu32(A2)) || over_deadzone(gu32(A3)))
        *GUEST(uint8_t, o + 0x28Du) = 1;
    const uint32_t thrust = gu32(A3);           /* ebp: read before 0x54060 */
    *GUEST(uint32_t, o + 0x1E0u) = gu32(o + 0x18u);
    *GUEST(uint32_t, A3) = 0u;
    {
        const uint32_t a[6] = { gu32(L_DT), gu32(A0), gu32(A2), S, A3, V };
        guest_thiscall(FN_MOVE_STEER, o, 6, a);
    }
    {
        const uint32_t a[4] = { gu32(L_DT), S, gu32(A3), V };
        guest_thiscall(FN_MOVE_APPLY, o, 4, a);
    }

    /* 5. the character's +0x138 -> +0x58, when it is that class: a0 */
    {
        const uint32_t sub = gu32(gu32(ow->character + 0x138u) + 0x58u);
        const uint32_t x = guest_thiscall(FN_CAST_F762918F, sub, 0, NULL);
        if (x)
            *GUEST(uint32_t, x + 0x1B0u) = gu32(A0);
    }

    /* 6. the vector through 0x54590, the stick into the movement object, and
     *    the thrust step */
    {
        const uint32_t a[4] = { OUT, gu32(V), gu32(V + 4u), gu32(V + 8u) };
        const uint32_t r = guest_thiscall(FN_MOVE_FRAME, o, 4, a);
        const uint32_t vx = gu32(r), vy = gu32(r + 4u), vz = gu32(r + 8u);
        *GUEST(uint32_t, V) = vx; *GUEST(uint32_t, V + 4u) = vy; *GUEST(uint32_t, V + 8u) = vz;
    }
    {
        const uint32_t mv = gu32(o + 0xC4u);
        const uint32_t c = guest_thiscall(FN_CAST_38082939, mv, 0, NULL);
        if (c) {
            *GUEST(uint32_t, c + 0xC4u) = gu32(S);
            *GUEST(uint32_t, c + 0xC8u) = gu32(S + 4u);
        }
    }
    owner_vcall(o, 0x20u, 1, &v_addr);
    owner_vcall(gu32(o + 0xC4u), 0xA4u, 1, &thrust);
}

void movement_glue_owner_move(void)
{
    const uint32_t E0 = g_esp;
    g_esp = E0 - 0x38u;                  /* 0x28 of locals, ebx ebp esi edi */
    movement_owner_move(g_ecx, E0);
    g_esp = E0;
    guest_return(0x10);
}

/* ======================================================================
 * 0x00050FC0 - the owner's horizontal speed
 *
 * Fetches the body's velocity through the owner's vtable +0x1C into a local and
 * stores sqrt(vx*vx + vy*vy) at owner+0x10. The same refresh 0x00051270 does
 * inline, but here x is squared first: the FPU order is kept.
 * ====================================================================== */

void movement_owner_horiz_speed(uint32_t o, uint32_t E0)
{
    const uint32_t VEC = E0 - 0x0Cu;            /* sub esp,0xC; the vector */
    owner_vcall(o, 0x1Cu, 1, &VEC);
    const double x = gfloat(VEC), y = gfloat(VEC + 4u);
    uint32_t sum = bits_of_float((float)x87_add(x87_mul(x, x), x87_mul(y, y)));
    guest_call(FN_SQRTF, 0u, g_edx, 1, &sum);
    GUEST(Owner, o)->horiz_speed = (float)guest_pop_st0();
}

void movement_glue_owner_horiz_speed(void)
{
    const uint32_t E0 = g_esp;
    g_esp = E0 - 0x10u;                         /* the vector, then esi */
    movement_owner_horiz_speed(g_ecx, E0);
    g_esp = E0;
    guest_return(0);
}

/* ======================================================================
 * 0x00054060 - the stick, turned into a direction and a target speed
 *
 * thiscall on the owner; (dt, stick x, stick y, &dir, &speed, &velocity); ret 0x18.
 *
 * Below the stick's dead zone (either axis, |v| > [0x228DC4]) the direction is the
 * vector at 0x00278BEC and the speed is left as the caller set it. Otherwise:
 *
 *   limit  the type record's +0x1D4; +0x250 while the jetpack thrusts (movement
 *          vtable +0x98); while it is out but not thrusting (+0x94), [0x247B04] when
 *          owner+0x20 is above [0x247644]; else, when the character's 0x0007E650
 *          says so, [0x247B08] on the same test. Capped by owner+0x1AC when that is
 *          at least [0x229E24].
 *   speed  min(x*x + y*y, 1) * limit
 *   dir    the stick turned by (the camera's heading - [0x229E30]): the heading is
 *          what 0x001118C0 answers for ecx = [[[owner+4]+0x30]+0x134], z = 0
 *
 * The original keeps the limit in the slot its `push ecx` made (E0-4), and reuses
 * the speed pointer's argument slot (E0+0x14) for the angle and then its cosine:
 * the argument area is compared, so both are written where it wrote them.
 * ====================================================================== */

#define F_STICK_DEADZONE   0x00228DC4u
#define DIR_IDLE           0x00278BECu  /* three dwords */
#define F_OUT_SPEED_GATE   0x00247644u
#define F_OUT_LIMIT        0x00247B04u
#define F_OUT_LIMIT_2      0x00247B08u
#define F_CAP_MIN          0x00229E24u
#define F_HEADING_OFFSET   0x00229E30u
#define FN_HEADING         0x001118C0u  /* thiscall; plain ret; float in ST0 */
#define FN_CHAR_7E650      0x0007E650u  /* thiscall on the character; al */

static bool stick_over(uint32_t bits)
{
    guest_call(FN_ABS_F, 0u, g_edx, 1, &bits);
    return x87_gt(guest_pop_st0(), gfloat(F_STICK_DEADZONE));
}

void movement_owner_steer(uint32_t o, uint32_t E0)
{
    const uint32_t L_LIMIT = E0 - 4u;
    const uint32_t A_X = E0 + 8u, A_Y = E0 + 0xCu, A_DIR = E0 + 0x10u, A_SPEED = E0 + 0x14u;
    const Owner *ow = GUEST(const Owner, o);
    const uint32_t typ = gu32(ow->character + 0x1Cu);
    const uint32_t dir = gu32(A_DIR);

    if (!stick_over(gu32(A_X)) && !stick_over(gu32(A_Y))) {
        /* fld/fstp of the first dword (a signalling NaN would be quieted), then
         * the other two as integers */
        *GUEST(float, dir) = (float)(double)gfloat(DIR_IDLE);
        *GUEST(uint32_t, dir + 4u) = gu32(DIR_IDLE + 4u);
        *GUEST(uint32_t, dir + 8u) = gu32(DIR_IDLE + 8u);
        return;
    }

    /* the limit */
    *GUEST(uint32_t, L_LIMIT) = gu32(typ + 0x1D4u);
    const uint32_t mv = ow->movement;
    if (owner_vcall(mv, 0x98u, 0, NULL) & 0xFFu) {
        *GUEST(uint32_t, L_LIMIT) = gu32(typ + 0x250u);
    } else {
        bool other = true;
        if (owner_vcall(mv, 0x94u, 0, NULL) & 0xFFu) {
            if (x87_gt(gfloat(o + 0x20u), gfloat(F_OUT_SPEED_GATE))) {
                *GUEST(uint32_t, L_LIMIT) = gu32(F_OUT_LIMIT);
                other = false;
            }
        }
        if (other && (guest_thiscall(FN_CHAR_7E650, ow->character, 0, NULL) & 0xFFu) &&
            x87_gt(gfloat(o + 0x20u), gfloat(F_OUT_SPEED_GATE)))
            *GUEST(uint32_t, L_LIMIT) = gu32(F_OUT_LIMIT_2);
    }
    /* `test ah,1` + jne: skipped when owner+0x1AC is below the floor or unordered;
     * then `test ah,0x41` + jne: capped only when the limit is strictly above */
    if (!(x87_compare(gfloat(o + 0x1ACu), gfloat(F_CAP_MIN)) & X87_C0) &&
        x87_gt(gfloat(L_LIMIT), gfloat(o + 0x1ACu)))
        *GUEST(uint32_t, L_LIMIT) = gu32(o + 0x1ACu);

    /* the heading stays on the FPU through the rest */
    guest_thiscall(FN_HEADING, gu32(gu32(ow->session + 0x30u) + 0x134u), 0, NULL);
    const double heading = guest_pop_st0();

    const double x = gfloat(A_X), y = gfloat(A_Y);
    double m = x87_add(x87_mul(x, x), x87_mul(y, y));
    if (x87_gt(m, gfloat(FLOAT_ONE)))
        m = gfloat(FLOAT_ONE);
    *GUEST(float, gu32(A_SPEED)) = (float)x87_mul(m, gfloat(L_LIMIT));

    *GUEST(float, A_SPEED) = (float)x87_sub(heading, gfloat(F_HEADING_OFFSET));
    uint32_t angle = gu32(A_SPEED);
    guest_call(FN_FAST_COS, 0u, g_edx, 1, &angle);
    *GUEST(float, A_SPEED) = (float)guest_pop_st0();
    guest_call(FN_FAST_SIN, 0u, g_edx, 1, &angle);
    const double s = guest_pop_st0();
    const double c = gfloat(A_SPEED);

    *GUEST(uint32_t, dir + 8u) = 0u;
    *GUEST(float, dir) = (float)x87_sub(x87_mul(c, x), x87_mul(s, y));
    *GUEST(float, dir + 4u) = (float)x87_add(x87_mul(s, x), x87_mul(c, y));
}

void movement_glue_owner_steer(void)
{
    const uint32_t E0 = g_esp;
    g_esp = E0 - 0x0Cu;                         /* push ecx, esi, edi */
    movement_owner_steer(g_ecx, E0);
    g_esp = E0;
    guest_return(0x18);
}

/* ======================================================================
 * 0x00054590 - the jetpack's lift as it comes out
 *
 * thiscall on the owner; (&out, vx, vy, vz) with the vector by value; ret 0x10;
 * eax = &out.
 *
 * owner+0x2CC is a clock: it gains the frame's dt every call. While the jetpack
 * thrusts (the jetpack movement's +0x98) and the current movement (+0xC4) is out
 * (+0x94), it is reset to 0. While the jetpack is not thrusting, the current
 * movement is out and owner+0x20 is above [0x247644], the vector gains a push up:
 * z += (1 - c^3) * [0x228B00], c = 0x00017EA0(0, t * [0x225C3C], 1) with t the
 * clock. The vector, by value in the argument area, is then copied to out.
 *
 * Both flags are compared as whole bytes (`cmp bl,1`, `cmp al,bl`), as the original
 * does: a vtable answer other than 0 or 1 takes the paths it takes there.
 * ====================================================================== */

#define F_LIFT_RATE  0x00225C3Cu
#define F_LIFT       0x00228B00u
#define FN_VEC3_ADD  0x000D4770u    /* ecx = dst, edx = a, arg = &b; ret 4 */

uint32_t movement_owner_lift(uint32_t o, uint32_t E0)
{
    const uint32_t L_T = E0 - 0x10u, L_B = E0 - 0x0Cu;
    const uint32_t A_OUT = E0 + 4u, A_V = E0 + 8u;
    const uint32_t world = gu32(ENGINE_SINGLETON);

    const uint8_t thrusting = (uint8_t)owner_vcall(GUEST(const Owner, o)->movement, 0x98u, 0, NULL);
    const uint8_t out = (uint8_t)owner_vcall(gu32(o + 0xC4u), 0x94u, 0, NULL);

    *GUEST(float, L_T) = (float)x87_add(gfloat(world + 0x10u), gfloat(o + 0x2CCu));
    *GUEST(uint32_t, o + 0x2CCu) = gu32(L_T);

    if (thrusting == 1) {
        if (out == thrusting)
            *GUEST(uint32_t, o + 0x2CCu) = 0u;
    } else if (thrusting == 0 && out == 1 &&
               x87_gt(gfloat(o + 0x20u), gfloat(F_OUT_SPEED_GATE))) {
        uint32_t a[3] = { 0u, bits_of_float((float)x87_mul(gfloat(L_T), gfloat(F_LIFT_RATE))),
                          0x3F800000u };
        guest_call(FN_CLAMP, 0u, g_edx, 3, a);
        const double c = guest_pop_st0();
        *GUEST(uint32_t, L_B) = 0u;
        *GUEST(uint32_t, L_B + 4u) = 0u;
        *GUEST(float, L_B + 8u) = (float)x87_mul(
            x87_sub(gfloat(FLOAT_ONE), x87_mul(x87_mul(c, c), c)), gfloat(F_LIFT));
        uint32_t b = L_B;
        guest_call(FN_VEC3_ADD, A_V, A_V, 1, &b);
    }

    const uint32_t dst = gu32(A_OUT);
    *GUEST(float, dst) = (float)(double)gfloat(A_V);
    *GUEST(uint32_t, dst + 4u) = gu32(A_V + 4u);
    *GUEST(uint32_t, dst + 8u) = gu32(A_V + 8u);
    return dst;
}

void movement_glue_owner_lift(void)
{
    const uint32_t E0 = g_esp;
    g_esp = E0 - 0x18u;                         /* 0x10 of locals, ebx, esi */
    g_eax = movement_owner_lift(g_ecx, E0);
    g_esp = E0;
    guest_return(0x10);
}

/* ======================================================================
 * 0x00054200 - the body turned toward the stick and its velocity eased to it
 *
 * thiscall on the owner; (dt, &dir, speed, &velocity); ret 0x10.
 *
 *   rate     [0x247AF4]; [0x247B00] while the jetpack thrusts; [0x247AFC] when the
 *            character's 0x0007E620 says so and owner+0x20 is above [0x247644];
 *            else [0x247AF8] on 0x0007E650 and the same test.
 *   +0x1DC   while above [0x229E24], it is taken off the speed (not below 0) and
 *            decays by [0x24764C] * dt (not below 0); the velocity then gains
 *            +0x1D0 * it through 0x000D4B10 either way.
 *   moving   (speed above [0x229E20]): the stick's heading (0x000D4680), smoothed
 *            through the channel at +0x2AC; when the character's +0x138 object is
 *            in a mode other than 0 or 5 and the heading is more than 81 degrees
 *            (99 if +0x2C was clear) away from where it faces (0x000A0550,
 *            0x0010EE10), it flips by [0x229E28] and +0x2C records that. The facing
 *            +0x18 turns toward it by at most type+0x208 * dt (0x0010ECE0), +0x14
 *            is the turn rate, and the velocity's x and y ease toward speed *
 *            (cos, sin) of the smoothed heading at the rate (0x00053FF0).
 *   still    x and y ease toward 0; below [0x226178] of horizontal speed +0x28D is
 *            cleared; +0x14 is 0 and the channel is fed the facing.
 *
 * The original reuses three argument slots: +0x8 holds the heading and then
 * type+0x208, +0xC the speed less +0x1DC, +0x10 the horizontal speed and then
 * a threshold, the smoothed heading and the turn's result. The argument area is
 * compared, so they are written where it wrote them, in its order.
 * ====================================================================== */

#define F_RATE          0x00247AF4u
#define F_RATE_THRUST   0x00247B00u
#define F_RATE_OUT      0x00247AFCu
#define F_RATE_OUT_2    0x00247AF8u
#define F_BOOST_DECAY   0x0024764Cu
#define F_MOVING        0x00229E20u
#define F_FLIP          0x00229E28u
#define F_TWO_PI        0x0022897Cu
#define TWO_PI_BITS     0x40C90FDBu
#define FN_CHAR_7E620   0x0007E620u  /* thiscall on the character; al */
#define FN_ATAN2        0x000D4680u  /* (x, y); ret 8; float in ST0 */
#define FN_FACING_OF    0x000A0550u  /* thiscall, one argument left on the stack; ST0 */
#define FN_ANGLE_DIFF   0x0010EE10u  /* (a, b); ret 8; ST0 */
#define FN_TURN_TOWARD  0x0010ECE0u  /* (from, to, max step); ret 0xC; ST0 */
#define FN_FMOD         0x000D41B0u  /* (x, m); ret 8; ST0 */
#define FN_EASE         0x00053FF0u  /* (v, target, rate, dt); ret 0x10; ST0 */
#define FN_VEC3_MADD    0x000D4B10u  /* ecx = v, edx = &a, arg = s: v += a * s; ret 4 */
#define FN_CHANNEL_FEED 0x0005BF00u  /* thiscall on the channel; (dt, 1, 1); ret 0xC */
#define TURN_LIMIT_SET  0x3FB4F4ABu  /* 1.4137 rad, 81 degrees */
#define TURN_LIMIT_CLR  0x3FDD2B0Bu  /* 1.7279 rad, 99 degrees */

static double call_st0(uint32_t va, uint32_t ecx, unsigned n, const uint32_t *a)
{
    guest_call(va, ecx, g_edx, n, a);
    return guest_pop_st0();
}

static uint32_t ease(uint32_t v, uint32_t target, uint32_t rate, uint32_t dt)
{
    const uint32_t a[4] = { v, target, rate, dt };
    return bits_of_float((float)call_st0(FN_EASE, 0u, 4, a));
}

void movement_owner_apply(uint32_t o, uint32_t E0)
{
    const uint32_t L_RATE = E0 - 0x10u, L_FACING = E0 - 0x0Cu, L_DIFF = E0 - 8u, L_TYPE = E0 - 4u;
    const uint32_t A_DT = E0 + 4u, A_DIR = E0 + 8u, A_SPEED = E0 + 0xCu, A_V = E0 + 0x10u;
    const Owner *ow = GUEST(const Owner, o);
    const uint32_t chr = ow->character;
    const uint32_t v = gu32(A_V);

    *GUEST(uint32_t, L_TYPE) = gu32(chr + 0x1Cu);
    *GUEST(uint32_t, L_FACING) = gu32(o + 0x18u);
    *GUEST(uint32_t, L_RATE) = gu32(F_RATE);

    /* the rate */
    if (owner_vcall(ow->movement, 0x98u, 0, NULL) & 0xFFu) {
        *GUEST(uint32_t, L_RATE) = gu32(F_RATE_THRUST);
    } else {
        bool done = false;
        if (!(owner_vcall(ow->movement, 0x98u, 0, NULL) & 0xFFu) &&
            (guest_thiscall(FN_CHAR_7E620, chr, 0, NULL) & 0xFFu) &&
            x87_gt(gfloat(o + 0x20u), gfloat(F_OUT_SPEED_GATE))) {
            *GUEST(uint32_t, L_RATE) = gu32(F_RATE_OUT);
            done = true;
        }
        if (!done && (guest_thiscall(FN_CHAR_7E650, chr, 0, NULL) & 0xFFu) &&
            x87_gt(gfloat(o + 0x20u), gfloat(F_OUT_SPEED_GATE)))
            *GUEST(uint32_t, L_RATE) = gu32(F_RATE_OUT_2);
    }

    /* +0x1DC off the speed, and its decay */
    if (x87_gt(gfloat(o + 0x1DCu), gfloat(F_CAP_MIN))) {
        const double d = x87_sub(gfloat(A_SPEED), gfloat(o + 0x1DCu));
        if (x87_lt(gfloat(FLOAT_ZERO), d))
            *GUEST(float, A_SPEED) = (float)d;
        else
            *GUEST(uint32_t, A_SPEED) = 0u;
        const double e = x87_sub(gfloat(o + 0x1DCu), x87_mul(gfloat(F_BOOST_DECAY), gfloat(A_DT)));
        *GUEST(float, o + 0x1DCu) = x87_lt(gfloat(FLOAT_ZERO), e) ? (float)e : gfloat(FLOAT_ZERO);
    }

    /* the horizontal speed, into the velocity's slot */
    {
        const double x = gfloat(v), y = gfloat(v + 4u);
        uint32_t s = bits_of_float((float)x87_add(x87_mul(x, x), x87_mul(y, y)));
        *GUEST(float, A_V) = (float)call_st0(FN_SQRTF, 0u, 1, &s);
    }

    if (!x87_gt(gfloat(A_SPEED), gfloat(F_MOVING))) {
        /* still: ease x and y to 0 */
        *GUEST(uint32_t, v) = ease(gu32(v), 0u, gu32(L_RATE), gu32(A_DT));
        *GUEST(uint32_t, v + 4u) = ease(gu32(v + 4u), 0u, gu32(L_RATE), gu32(A_DT));
        const uint32_t s = gu32(o + 0x1DCu);
        guest_call(FN_VEC3_MADD, v, o + 0x1D0u, 1, &s);
        guest_thiscall(FN_OWNER_TICK_50FC0, o, 0, NULL);
        if (x87_lt(gfloat(A_V), gfloat(F_MOVE_DEADZONE)))
            *GUEST(uint8_t, o + 0x28Du) = 0;
        const uint32_t ch[3] = { gu32(A_DT), 1u, 1u };
        *GUEST(uint32_t, o + 0x14u) = 0u;
        *GUEST(uint32_t, o + 0x2B0u) = gu32(L_FACING);
        guest_thiscall(FN_CHANNEL_FEED, o + 0x2ACu, 3, ch);
        return;
    }

    /* moving: the stick's heading */
    {
        const uint32_t dir = gu32(A_DIR);
        const uint32_t a[2] = { gu32(dir), gu32(dir + 4u) };
        *GUEST(float, A_DIR) = (float)call_st0(FN_ATAN2, 0u, 2, a);
    }
    uint8_t flip = 0;
    {
        const uint32_t obj = gu32(chr + 0x138u);
        const uint32_t mode = gu32(obj + 0x1BCu);
        if (mode != 0u && mode != 5u) {
            const uint32_t h = gu32(A_DIR);
            const double facing = call_st0(FN_FACING_OF, obj, 1, &h);
            const uint32_t a[2] = { bits_of_float((float)facing), h };
            *GUEST(float, L_DIFF) = (float)call_st0(FN_ANGLE_DIFF, 0u, 2, a);
            *GUEST(uint32_t, A_V) = *GUEST(uint8_t, o + 0x2Cu) ? TURN_LIMIT_SET : TURN_LIMIT_CLR;
            uint32_t d = gu32(L_DIFF);
            if (x87_gt(call_st0(FN_ABS_F, 0u, 1, &d), gfloat(A_V)))
                flip = 1;
        }
    }
    {
        const uint32_t ch[3] = { gu32(A_DT), 1u, 1u };
        *GUEST(uint32_t, o + 0x2B0u) = gu32(A_DIR);
        guest_thiscall(FN_CHANNEL_FEED, o + 0x2ACu, 3, ch);
    }
    *GUEST(uint32_t, A_V) = gu32(o + 0x2ACu);
    if (flip)
        *GUEST(float, A_V) = (float)x87_add(gfloat(A_V), gfloat(F_FLIP));

    /* the facing turns toward it */
    *GUEST(uint32_t, A_DIR) = gu32(gu32(L_TYPE) + 0x208u);
    if (!(owner_vcall(ow->movement, 0x98u, 0, NULL) & 0xFFu) &&
        !(guest_thiscall(FN_CHAR_7E650, chr, 0, NULL) & 0xFFu))
        guest_thiscall(FN_CHAR_7E620, chr, 0, NULL);
    {
        const uint32_t a[3] = { gu32(L_FACING), gu32(A_V),
                                bits_of_float((float)x87_mul(gfloat(A_DIR), gfloat(A_DT))) };
        const double r = call_st0(FN_TURN_TOWARD, 0u, 3, a);
        *GUEST(float, A_V) = (float)r;
        *GUEST(float, o + 0x14u) = (float)x87_div(x87_sub(r, gfloat(L_FACING)), gfloat(A_DT));
        const uint32_t m[2] = { gu32(A_V), TWO_PI_BITS };
        const double q = call_st0(FN_FMOD, 0u, 2, m);
        *GUEST(float, o + 0x18u) = (float)q;
        if (x87_lt(q, gfloat(FLOAT_ZERO)))
            *GUEST(float, o + 0x18u) = (float)x87_add(q, gfloat(F_TWO_PI));
    }

    /* the velocity eases toward speed * (cos, sin) of the smoothed heading */
    {
        uint32_t h = gu32(o + 0x2ACu);
        *GUEST(uint32_t, o + 0x1E0u) = h;
        *GUEST(uint32_t, A_V) = h;
        const double c = call_st0(FN_FAST_COS, 0u, 1, &h);
        *GUEST(uint32_t, v) = ease(gu32(v), bits_of_float((float)x87_mul(c, gfloat(A_SPEED))),
                                   gu32(L_RATE), gu32(A_DT));
    }
    {
        uint32_t h = gu32(o + 0x2ACu);
        *GUEST(uint32_t, A_V) = h;
        const double s = call_st0(FN_FAST_SIN, 0u, 1, &h);
        *GUEST(uint32_t, v + 4u) = ease(gu32(v + 4u), bits_of_float((float)x87_mul(s, gfloat(A_SPEED))),
                                        gu32(L_RATE), gu32(A_DT));
    }
    {
        const uint32_t s = gu32(o + 0x1DCu);
        guest_call(FN_VEC3_MADD, v, o + 0x1D0u, 1, &s);
    }
    guest_thiscall(FN_OWNER_TICK_50FC0, o, 0, NULL);
    const uint8_t changed = *GUEST(uint8_t, o + 0x2Cu) != flip;
    *GUEST(uint8_t, o + 0x2Cu) = flip;
    *GUEST(uint8_t, o + 0x291u) = changed;
}

void movement_glue_owner_apply(void)
{
    const uint32_t E0 = g_esp;
    g_esp = E0 - 0x20u;                         /* 0x10 of locals, ebx ebp esi edi */
    movement_owner_apply(g_ecx, E0);
    g_esp = E0;
    guest_return(0x10);
}

/* 0x00050C50: is the owner still slow, or only just out of the condition its two stamps time?
 * True when its speed is below the type's limit, or when the time since the stamp
 * (0x00082340) is below the type's; false for a NaN in both. Reached through the owner's
 * vtable (0x00226264); what asks is not known. */
#define FN_TIME_SINCE_STAMP 0x00082340u      /* thiscall on the owner; ST0 */

typedef struct {
    uint8_t  unknown_0x00[0x20];
    float    speed;             /* +0x20 */
    uint8_t  unknown_0x24[0x6C - 0x24];
    uint32_t character;         /* +0x6C  SlowCheckCharacter * */
} SlowCheckOwner;
_Static_assert(offsetof(SlowCheckOwner, speed) == 0x20, "SlowCheckOwner layout");
_Static_assert(offsetof(SlowCheckOwner, character) == 0x6C, "SlowCheckOwner layout");
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t type; } SlowCheckCharacter;   /* +0x1C */
typedef struct {
    uint8_t unknown_0x00[0x1C8];
    float   recent_time;        /* +0x1C8 */
    uint8_t unknown_0x1CC[0x1E4 - 0x1CC];
    float   slow_speed;         /* +0x1E4 */
} SlowCheckType;
_Static_assert(offsetof(SlowCheckType, recent_time) == 0x1C8, "SlowCheckType layout");
_Static_assert(offsetof(SlowCheckType, slow_speed) == 0x1E4, "SlowCheckType layout");

static bool movement_owner_slow_or_recent(uint32_t owner_va)
{
    const SlowCheckOwner *owner = GUEST(const SlowCheckOwner, owner_va);
    const SlowCheckType *type = GUEST(const SlowCheckType,
                                      GUEST(const SlowCheckCharacter, owner->character)->type);
    if (owner->speed < type->slow_speed)
        return true;
    guest_thiscall(FN_TIME_SINCE_STAMP, owner_va, 0, NULL);
    return guest_pop_st0() < (double)type->recent_time;
}

/* thiscall, no arguments; ret; eax = 1 or 0. The original has one register saved when it
 * calls out. */
void movement_glue_owner_slow_or_recent(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = movement_owner_slow_or_recent(g_ecx) ? 1u : 0u;
    g_esp = entry;
    guest_return(0);
}

/* 0x00082250: how fast the character a mover belongs to is moving: its physical body's
 * velocity. Slot +0x1C of three mover classes (vtables 0x00229C48, 0x0022D5E8, 0x0022EE38).
 * The body comes from the character's body-owner interface at +0xC0. */
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t character; } CharacterMover;             /* +0x08 */
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t body_owner; } MovedCharacter;            /* +0xC0: an interface */
typedef struct { uint8_t unknown_0x00[0x08]; uint32_t body; } BodyOwnerVtable;                 /* +0x08: () -> body */
typedef struct { uint8_t unknown_0x00[0x8C]; uint32_t velocity; } MovedBodyVtable;             /* +0x8C: (out vec3) */
_Static_assert(offsetof(MovedCharacter, body_owner) == 0xC0, "MovedCharacter layout");
_Static_assert(offsetof(MovedBodyVtable, velocity) == 0x8C, "MovedBodyVtable layout");

static void mover_velocity(const CharacterMover *mover, uint32_t out)
{
    const uint32_t owner = mover->character + (uint32_t)offsetof(MovedCharacter, body_owner);
    const uint32_t body = guest_thiscall(GUEST(const BodyOwnerVtable, GUEST_U32(owner))->body, owner, 0, NULL);
    guest_thiscall(GUEST(const MovedBodyVtable, GUEST_U32(body))->velocity, body, 1, &out);
}

/* thiscall, one argument (where the velocity goes), popped by the target of the original's
 * tail jump: ret 4; the caller reads only the vector */
void movement_glue_mover_velocity(void)
{
    mover_velocity(GUEST(const CharacterMover, g_ecx), guest_arg(0));
    guest_return(4);
}

/* The two methods that give the body, each one field of the interface's object. */
#define BODY_AT_50_VA       0x000120F0u
#define BODY_AT_48_VA       0x00043460u
/* The four velocity methods: the first three write only the vector, the last (the character
 * proxy's, vtable 0x002376E8) also keeps it in the body, as small_writes_anchor_cache_get says. */
#define VELOCITY_A_VA       0x00124FA0u
#define VELOCITY_B_VA       0x0012F770u
#define VELOCITY_C_VA       0x00135A10u
#define VELOCITY_KEPT_VA    0x0012B470u
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t body_0x48; uint32_t unknown_0x4C; uint32_t body_0x50; } BodyOwner;
typedef struct { uint8_t unknown_0x00[0x84]; float velocity[3]; } BodyKeepingVelocity;
_Static_assert(offsetof(BodyOwner, body_0x50) == 0x50, "BodyOwner layout");
_Static_assert(offsetof(BodyKeepingVelocity, velocity) == 0x84, "BodyKeepingVelocity layout");

/* The vector, and the kept copy. A class outside these lists is not declared (-1); none was
 * found among the vtables of the image. */
int movement_writes_mover_velocity(GuestRange *out, int max)
{
    const uint32_t owner = GUEST(const CharacterMover, g_ecx)->character + (uint32_t)offsetof(MovedCharacter, body_owner);
    const uint32_t body_method = GUEST(const BodyOwnerVtable, GUEST_U32(owner))->body;
    uint32_t body, velocity;
    int n = add_write_range(out, max, 0, guest_arg(0), 3u * (uint32_t)sizeof(float));
    if (body_method == BODY_AT_50_VA)
        body = GUEST(const BodyOwner, owner)->body_0x50;
    else if (body_method == BODY_AT_48_VA)
        body = GUEST(const BodyOwner, owner)->body_0x48;
    else
        return -1;
    velocity = GUEST(const MovedBodyVtable, GUEST_U32(body))->velocity;
    if (velocity == VELOCITY_KEPT_VA)
        return add_write_range(out, max, n, body + (uint32_t)offsetof(BodyKeepingVelocity, velocity),
                               3u * (uint32_t)sizeof(float));
    return velocity == VELOCITY_A_VA || velocity == VELOCITY_B_VA || velocity == VELOCITY_C_VA ? n : -1;
}
