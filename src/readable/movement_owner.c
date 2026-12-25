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

/* 0x00082270: the setter beside mover_velocity: give the character's physical body a velocity.
 * Slot +0x20 of two of those movers (vtables 0x0022D5E8, 0x0022EE38). */
typedef struct { uint8_t unknown_0x00[0x90]; uint32_t set_velocity; } PushedBodyVtable;        /* +0x90: (vec3) */
_Static_assert(offsetof(PushedBodyVtable, set_velocity) == 0x90, "PushedBodyVtable layout");

static void mover_set_velocity(const CharacterMover *mover, uint32_t velocity)
{
    const uint32_t owner = mover->character + (uint32_t)offsetof(MovedCharacter, body_owner);
    const uint32_t body = guest_thiscall(GUEST(const BodyOwnerVtable, GUEST_U32(owner))->body, owner, 0, NULL);
    guest_thiscall(GUEST(const PushedBodyVtable, GUEST_U32(body))->set_velocity, body, 1, &velocity);
}

/* thiscall, one argument, popped by the target of the original's tail jump: ret 4; no result */
void movement_glue_mover_set_velocity(void)
{
    mover_set_velocity(GUEST(const CharacterMover, g_ecx), guest_arg(0));
    guest_return(4);
}

/* 0x000822B0: slot +0x28 of the same movers: hand the character's body the vector it is pushed with. Only
 * some bodies take it (0x00135A40 does, 0x000C7E80 ignores it). */
typedef struct { uint8_t unknown_0x00[0x98]; uint32_t set_input; } DrivenBodyVtable;           /* +0x98: (vec3) */
_Static_assert(offsetof(DrivenBodyVtable, set_input) == 0x98, "DrivenBodyVtable layout");

static void mover_set_input(const CharacterMover *mover, uint32_t input)
{
    const uint32_t owner = mover->character + (uint32_t)offsetof(MovedCharacter, body_owner);
    const uint32_t body = guest_thiscall(GUEST(const BodyOwnerVtable, GUEST_U32(owner))->body, owner, 0, NULL);
    guest_thiscall(GUEST(const DrivenBodyVtable, GUEST_U32(body))->set_input, body, 1, &input);
}

/* thiscall, one argument, popped by the target of the original's tail jump: ret 4; no result */
void movement_glue_mover_set_input(void)
{
    mover_set_input(GUEST(const CharacterMover, g_ecx), guest_arg(0));
    guest_return(4);
}

/* What reading a body's velocity writes besides the vector itself, by the four methods listed
 * above mover_velocity's ranges: nothing, or the copy the character proxy keeps. */
static int body_velocity_ranges(GuestRange *out, int max, int n, uint32_t body)
{
    const uint32_t method = GUEST(const MovedBodyVtable, GUEST_U32(body))->velocity;
    if (method == VELOCITY_KEPT_VA)
        return add_write_range(out, max, n, body + (uint32_t)offsetof(BodyKeepingVelocity, velocity),
                               3u * (uint32_t)sizeof(float));
    return method == VELOCITY_A_VA || method == VELOCITY_B_VA || method == VELOCITY_C_VA ? n : -1;
}

/* 0x00012130: the velocity of the body behind a body-owner interface (its slot +0x18). */
static void body_owner_velocity(const BodyOwner *owner, uint32_t out)
{
    guest_thiscall(GUEST(const MovedBodyVtable, GUEST_U32(owner->body_0x50))->velocity, owner->body_0x50, 1, &out);
}

/* thiscall, one argument (where the velocity goes), popped by the target of the original's
 * tail jump: ret 4; no result */
void movement_glue_body_owner_velocity(void)
{
    body_owner_velocity(GUEST(const BodyOwner, g_ecx), guest_arg(0));
    guest_return(4);
}

int movement_writes_body_owner_velocity(GuestRange *out, int max)
{
    const int n = add_write_range(out, max, 0, guest_arg(0), 3u * (uint32_t)sizeof(float));
    return body_velocity_ranges(out, max, n, GUEST(const BodyOwner, g_ecx)->body_0x50);
}

/* 0x0008E320: measure how fast a mover's character goes over the ground:
 *     ground_speed = sqrt(v.y * v.y + v.x * v.x)
 * The frame time it is given is not used. */
typedef struct {
    uint32_t vtable;
    uint32_t unknown_0x04;
    uint32_t character;          /* +0x08 */
    uint32_t unknown_0x0C;
    float    ground_speed;       /* +0x10 */
} GroundSpeedMover;
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t velocity; uint32_t set_velocity; } GroundSpeedMoverVtable;
_Static_assert(offsetof(GroundSpeedMover, ground_speed) == 0x10, "GroundSpeedMover layout");
_Static_assert(offsetof(GroundSpeedMoverVtable, velocity) == 0x1C, "GroundSpeedMoverVtable layout");
typedef struct { float x, y, z; } MoverVector;
#define MOVER_VELOCITY_VA    0x00082250u

static void mover_measure_ground_speed(uint32_t mover_va, uint32_t velocity_va)
{
    GroundSpeedMover *mover = GUEST(GroundSpeedMover, mover_va);
    const MoverVector *v = GUEST(const MoverVector, velocity_va);
    guest_thiscall(GUEST(const GroundSpeedMoverVtable, mover->vtable)->velocity, mover_va, 1, &velocity_va);
    const uint32_t square = bits_of_float((float)x87_add(x87_mul(v->y, v->y), x87_mul(v->x, v->x)));
    guest_call(FN_SQRTF, 0, 0, 1, &square);
    mover->ground_speed = (float)guest_pop_st0();
}

/* thiscall, one argument, ret 4; no result. The frame is the velocity, with one saved
 * register below it. */
void movement_glue_mover_measure_ground_speed(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 16u;
    mover_measure_ground_speed(g_ecx, entry - 12u);
    g_esp = entry;
    guest_return(4);
}

/* The speed, and what asking the velocity keeps when the method is mover_velocity (the only
 * one in that slot of the classes that use this). */
int movement_writes_mover_measure_ground_speed(GuestRange *out, int max)
{
    const GroundSpeedMover *mover = GUEST(const GroundSpeedMover, g_ecx);
    const uint32_t owner = mover->character + (uint32_t)offsetof(MovedCharacter, body_owner);
    if (GUEST(const GroundSpeedMoverVtable, mover->vtable)->velocity != MOVER_VELOCITY_VA)   /* mover_velocity, 0x00082250 */
        return -1;
    const uint32_t body_method = GUEST(const BodyOwnerVtable, GUEST_U32(owner))->body;
    const int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(GroundSpeedMover, ground_speed), sizeof(float));
    if (body_method == BODY_AT_50_VA)
        return body_velocity_ranges(out, max, n, GUEST(const BodyOwner, owner)->body_0x50);
    if (body_method == BODY_AT_48_VA)
        return body_velocity_ranges(out, max, n, GUEST(const BodyOwner, owner)->body_0x48);
    return -1;
}

/* 0x000818B0: move a character: handed on, with its four arguments, to the mover the character
 * holds (movement_owner_move, 0x00054680, for the player's). */
typedef struct { uint8_t unknown_0x00[0x130]; uint32_t mover; } CharacterWithMover;            /* +0x130 */
typedef struct { uint8_t unknown_0x00[0x50]; uint32_t move; } CharacterMoverVtable;            /* +0x50: (4 arguments) */
_Static_assert(offsetof(CharacterWithMover, mover) == 0x130, "CharacterWithMover layout");
_Static_assert(offsetof(CharacterMoverVtable, move) == 0x50, "CharacterMoverVtable layout");

static void character_move(const CharacterWithMover *character, const uint32_t arguments[4])
{
    guest_thiscall(GUEST(const CharacterMoverVtable, GUEST_U32(character->mover))->move, character->mover, 4, arguments);
}

/* thiscall, four arguments, popped by the target of the original's tail jump: ret 0x10 */
void movement_glue_character_move(void)
{
    const uint32_t arguments[4] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    character_move(GUEST(const CharacterWithMover, g_ecx), arguments);
    guest_return(16);
}

/* 0x00050B80: hold a character in place, and let it go again, once a frame.
 *
 * The character has a flag for being held (+0x140, with a small state machine behind it). When
 * the mover asks for it (+0x2D; what sets that is not known) and the flag is off, it goes on,
 * and the stamp at +0x24 is put back so far that the wait below is already over. When the mover
 * no longer asks and the flag is on, the character is let go once
 *     speed < type.slow_speed  and  now - stamp > type.release_delay
 * and until then it loses its velocity over the ground (the vertical one stays) and its input. */
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x04[0x20 - 0x04];
    float    speed;             /* +0x20 */
    float    stamp;             /* +0x24 */
    uint8_t  unknown_0x28[5];
    uint8_t  wants_hold;        /* +0x2D */
    uint8_t  unknown_0x2E[0x6C - 0x2E];
    uint32_t character;         /* +0x6C  SlowCheckCharacter * */
} HoldingOwner;
_Static_assert(offsetof(HoldingOwner, stamp) == 0x24, "HoldingOwner layout");
_Static_assert(offsetof(HoldingOwner, wants_hold) == 0x2D, "HoldingOwner layout");
_Static_assert(offsetof(HoldingOwner, character) == 0x6C, "HoldingOwner layout");
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t velocity, set_velocity;     /* +0x1C (out vec3), +0x20 (vec3) */
    uint32_t unknown_0x24;
    uint32_t set_input;                  /* +0x28 (vec3) */
} HoldingOwnerVtable;
_Static_assert(offsetof(HoldingOwnerVtable, set_input) == 0x28, "HoldingOwnerVtable layout");
typedef struct {
    uint8_t  unknown_0x00[0xDC];
    uint32_t is_held;                    /* +0xDC: () -> bool */
    uint8_t  unknown_0xE0[0x108 - 0xE0];
    uint32_t hold, let_go;               /* +0x108, +0x10C */
} HeldCharacterVtable;
_Static_assert(offsetof(HeldCharacterVtable, is_held) == 0xDC, "HeldCharacterVtable layout");
_Static_assert(offsetof(HeldCharacterVtable, let_go) == 0x10C, "HeldCharacterVtable layout");
typedef struct {
    uint8_t unknown_0x00[0x1C4];
    float   release_delay;      /* +0x1C4 */
    uint8_t unknown_0x1C8[0x1E4 - 0x1C8];
    float   slow_speed;         /* +0x1E4 */
} HoldingType;
_Static_assert(offsetof(HoldingType, release_delay) == 0x1C4, "HoldingType layout");
_Static_assert(offsetof(HoldingType, slow_speed) == 0x1E4, "HoldingType layout");

static const HeldCharacterVtable *held_character_vtable(uint32_t character)
{
    return GUEST(const HeldCharacterVtable, GUEST_U32(character));
}

static void owner_hold_still(uint32_t owner_va, uint32_t velocity_va)
{
    const HoldingOwnerVtable *methods = GUEST(const HoldingOwnerVtable, GUEST(const HoldingOwner, owner_va)->vtable);
    const uint32_t nothing = ZERO_VEC3;
    guest_thiscall(methods->velocity, owner_va, 1, &velocity_va);
    methods = GUEST(const HoldingOwnerVtable, GUEST(const HoldingOwner, owner_va)->vtable);
    GUEST(MoverVector, velocity_va)->x = 0.0f;
    GUEST(MoverVector, velocity_va)->y = 0.0f;
    guest_thiscall(methods->set_velocity, owner_va, 1, &velocity_va);
    methods = GUEST(const HoldingOwnerVtable, GUEST(const HoldingOwner, owner_va)->vtable);
    guest_thiscall(methods->set_input, owner_va, 1, &nothing);
}

static void owner_hold_update(uint32_t owner_va, uint32_t velocity_va)
{
    HoldingOwner *owner = GUEST(HoldingOwner, owner_va);
    const float now = engine()->clock;
    const uint32_t character = owner->character;
    const HoldingType *type = GUEST(const HoldingType, GUEST(const SlowCheckCharacter, character)->type);
    const uint8_t wants_hold = owner->wants_hold;
    const bool held = (uint8_t)guest_thiscall(held_character_vtable(character)->is_held, character, 0, NULL) != 0;

    if (wants_hold) {
        if (held)
            return;
        owner->stamp = -type->release_delay;
        guest_thiscall(held_character_vtable(owner->character)->hold, owner->character, 0, NULL);
    } else if (held) {
        if (owner->speed < type->slow_speed && x87_sub(now, owner->stamp) > type->release_delay)
            guest_thiscall(held_character_vtable(owner->character)->let_go, owner->character, 0, NULL);
        else
            owner_hold_still(owner_va, velocity_va);
    }
}

/* thiscall, plain ret; no result. The frame is the time and the velocity (its last 12 bytes),
 * with two saved registers below it. */
void movement_glue_owner_hold_update(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 24u;
    owner_hold_update(g_ecx, entry - 12u);
    g_esp = entry;
    guest_return(0);
}

/* 0x0008E4E0: the engine sound of a character that hovers: start it if it should be heard, and
 * set its pitch, place and volume by how hard the engine works.
 *
 *     effort = clamp(amount, 0, type.full_effort) / type.full_effort
 *     pitch  = type.pitch_idle + (type.pitch_full - type.pitch_idle) * effort
 *     volume = clamp(effort + 0.4, 0, 1.5)
 *
 * It is only started while the player's object is of class 684CEB37 (which that is, is not
 * known) and the mover's state number is below 600. A type whose two pitches are
 * the wrong way round keeps the pitch and volume the sound started with. */
#define FN_IS_KIND_684CEB37  0x00081A30u   /* ecx = the object: bool */
#define FN_CUE_PLAY_FROM     0x00107C40u   /* thiscall on the sound set; (voice, cue, 0) */
#define FN_VOICE_SET_PLACE   0x000CFD00u   /* thiscall on the voice; (vec3) */
#define FN_VOICE_SET_VOLUME  0x000CFE90u   /* thiscall on what the voice plays; (volume, 0, 0) */
#define HOVER_VOLUME_BASE    0x002279D4u   /* 0.4f */
#define HOVER_VOLUME_MOST    1.5f
#define HOVER_STATE_LIMIT    600u
enum { VOICE_PITCH_CHANGED = 2 };

typedef struct { uint32_t unknown_0x00, playing; } HoverVoice;        /* +0x04: 0 when silent */
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    float    pitch;             /* +0x1C */
    uint8_t  unknown_0x20[0x46 - 0x20];
    uint8_t  changed;           /* +0x46 */
} HoverPlaying;
_Static_assert(offsetof(HoverPlaying, pitch) == 0x1C, "HoverPlaying layout");
_Static_assert(offsetof(HoverPlaying, changed) == 0x46, "HoverPlaying layout");
typedef struct {
    uint8_t    unknown_0x00[0x18];
    uint32_t   place;           /* +0x18: an interface; its first method gives the position */
    uint32_t   type;            /* +0x1C  HoverType * */
    uint8_t    unknown_0x20[8];
    uint32_t   sounds;          /* +0x28 */
    uint8_t    unknown_0x2C[0x143 - 0x2C];
    uint8_t    engine_muted;    /* +0x143 */
    uint8_t    unknown_0x144[0x250 - 0x144];
    HoverVoice engine_voice;    /* +0x250 */
} HoverCharacter;
_Static_assert(offsetof(HoverCharacter, place) == 0x18, "HoverCharacter layout");
_Static_assert(offsetof(HoverCharacter, sounds) == 0x28, "HoverCharacter layout");
_Static_assert(offsetof(HoverCharacter, engine_muted) == 0x143, "HoverCharacter layout");
_Static_assert(offsetof(HoverCharacter, engine_voice) == 0x250, "HoverCharacter layout");
typedef struct {
    uint8_t  unknown_0x00[0x194];
    float    full_effort;       /* +0x194 */
    uint8_t  unknown_0x198[0x1D4 - 0x198];
    uint32_t engine_cue;        /* +0x1D4 */
    float    pitch_idle, pitch_full;   /* +0x1D8, +0x1DC */
} HoverType;
_Static_assert(offsetof(HoverType, full_effort) == 0x194, "HoverType layout");
_Static_assert(offsetof(HoverType, engine_cue) == 0x1D4, "HoverType layout");
_Static_assert(offsetof(HoverType, pitch_full) == 0x1DC, "HoverType layout");
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t player; } HoverSession;                  /* +0x30 */

static void hover_engine_start(uint32_t owner_va, const HoverType *type)
{
    const Owner *owner = GUEST(const Owner, owner_va);
    const uint32_t state = owner->mode;
    const bool is_kind = (uint8_t)guest_thiscall(FN_IS_KIND_684CEB37,
                                                 GUEST(const HoverSession, owner->session)->player, 0, NULL) != 0;
    const HoverCharacter *c = GUEST(const HoverCharacter, owner->character);
    if (c->engine_voice.playing || c->engine_muted || !is_kind || state >= HOVER_STATE_LIMIT)
        return;
    const uint32_t arguments[3] = { owner->character + (uint32_t)offsetof(HoverCharacter, engine_voice), type->engine_cue, 0 };
    guest_thiscall(FN_CUE_PLAY_FROM, c->sounds, 3, arguments);
}

static float hover_effort(const HoverType *type, float amount)
{
    const float zero = *GUEST(const float, FLOAT_ZERO);
    float used = zero < amount ? amount : zero;
    if (used > type->full_effort)
        used = type->full_effort;
    return (float)x87_div(used, type->full_effort);
}

static float hover_volume(float effort)
{
    const float zero = *GUEST(const float, FLOAT_ZERO);
    const float volume = (float)x87_add(effort, *GUEST(const float, HOVER_VOLUME_BASE));
    if (!(zero < volume))
        return zero;
    return volume > *GUEST(const float, SPEED_SCALE) ? HOVER_VOLUME_MOST : volume;
}

static void hover_engine_follow(const Owner *owner, const HoverType *type, float *amount)
{
    HoverPlaying *playing = GUEST(HoverPlaying, GUEST(const HoverCharacter, owner->character)->engine_voice.playing);
    playing->changed |= VOICE_PITCH_CHANGED;
    playing->pitch = (float)x87_add(x87_mul(x87_sub(type->pitch_full, type->pitch_idle), *amount), type->pitch_idle);

    const uint32_t character = owner->character, place = character + (uint32_t)offsetof(HoverCharacter, place);
    const uint32_t position = guest_thiscall(GUEST_U32(GUEST_U32(place)), place, 0, NULL);
    guest_thiscall(FN_VOICE_SET_PLACE, character + (uint32_t)offsetof(HoverCharacter, engine_voice), 1, &position);
    *amount = hover_volume(*amount);
    const uint32_t arguments[3] = { bits_of_float(*amount), 0, 0 };
    guest_thiscall(FN_VOICE_SET_VOLUME, GUEST(const HoverCharacter, owner->character)->engine_voice.playing, 3, arguments);
}

/* `amount` is where the original keeps the argument; it reuses it for the effort and the volume (kept) */
static void hover_engine_sound(uint32_t owner_va, float *amount)
{
    const Owner *owner = GUEST(const Owner, owner_va);
    const HoverType *type = GUEST(const HoverType, GUEST(const HoverCharacter, owner->character)->type);
    if (!type->engine_cue)
        return;
    hover_engine_start(owner_va, type);
    *amount = hover_effort(type, *amount);
    if (type->pitch_full >= type->pitch_idle && GUEST(const HoverCharacter, owner->character)->engine_voice.playing)
        hover_engine_follow(owner, type, amount);
}

/* thiscall, one float, ret 4; no result. One local and two saved registers; the third that the
 * first two calls have below them is not kept apart here. */
void movement_glue_hover_engine_sound(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    hover_engine_sound(g_ecx, GUEST(float, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x00052950: what a character over a surface shows: four states by its measured height over it,
 * a cue when one is left and another when one is entered, and the effect of the state it is in
 * kept in its place. The states and cues are ids whose names are not known; the names here say
 * only what the code tells of them:
 *
 *     UNDER  9A3F1252   any other height (and FLT_MAX, "not measured")
 *     FAR    F5BBA0A3   height below minus the character's own float (0x0022C87C)
 *     FAST   49A6B176   height below -0.0001, and speed above the type's +0x238
 *     SLOW   15F65338   height below -0.0001, and not
 *
 * Coming from UNDER, a fall or a speed above the type's +0x234 also plays an impact cue. The
 * effects of FAST and SLOW are turned with the character (its heading plus a quarter turn); that
 * of FAR is only placed. A mover that never had a state enters FAR without its cue (kept). */
#define SURFACE_UNDER  0x9A3F1252u
#define SURFACE_FAR    0xF5BBA0A3u
#define SURFACE_FAST   0x49A6B176u
#define SURFACE_SLOW   0x15F65338u
#define CUE_IMPACT     0x43B9083Cu
#define CUE_FAR        0x28D0BCC1u
#define CUE_FAST       0xD0F8F892u
#define CUE_SLOW       0x1F8CFDFFu
#define CUE_LEAVE_FAR  0x9ED9E01Du
#define CUE_LEAVE_FAST 0x11708B04u
#define CUE_LEAVE_SLOW 0xED034B67u
#define FN_SURFACE_DEPTH     0x0007E0D0u   /* the float at 0x0022C87C */
#define FN_CHARACTER_HEADING 0x00081800u   /* thiscall on the character: float */
#define FN_QUAT_AXIS_ANGLE   0x000D55D0u   /* ecx = out quat, edx = axis, (angle) */
#define FN_MATRIX_PLACE      0x000D5FD0u   /* ecx = matrix; (position, quat, scale) */
#define SURFACE_NEAR_LIMIT   0x00228EE0u   /* -0.0001f */
#define QUARTER_TURN         0x00247A34u

typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t velocity; uint8_t unknown_0x20[0x18]; uint32_t speed; } SurfaceOwnerVtable;
_Static_assert(offsetof(SurfaceOwnerVtable, speed) == 0x38, "SurfaceOwnerVtable layout");   /* () -> float */
typedef struct { uint8_t unknown_0x00[0x234]; float impact_speed, fast_speed; } SurfaceType;
_Static_assert(offsetof(SurfaceType, fast_speed) == 0x238, "SurfaceType layout");
typedef struct {
    uint8_t  unknown_0x00[0x7C];
    uint32_t effect_of_cue;     /* +0x7C: (cue, 1) -> the effect's matrix, or 0 */
    uint8_t  unknown_0x80[0x140 - 0x80];
    uint32_t play_cue;          /* +0x140: (cue, 0, position, 0, stop) */
} SurfaceCharacterVtable;
_Static_assert(offsetof(SurfaceCharacterVtable, effect_of_cue) == 0x7C, "SurfaceCharacterVtable layout");
_Static_assert(offsetof(SurfaceCharacterVtable, play_cue) == 0x140, "SurfaceCharacterVtable layout");
typedef struct { uint8_t unknown_0x00[0x30]; float position[4]; } EffectMatrix;                /* +0x30 */

/* The original's frame: everything in it is given to a callee by address or outlives the calls. */
typedef struct {
    float       height;         /* later the angle the effect is turned to */
    MoverVector position;       /* on the surface */
    MoverVector vector;         /* the velocity, the axis, then the scale */
    union { float quat[4]; } turn;
} SurfaceFrame;
_Static_assert(sizeof(SurfaceFrame) == 0x2C, "SurfaceFrame layout");

static uint32_t surface_classify(uint32_t owner_va, const SurfaceFrame *frame)
{
    const Owner *owner = GUEST(const Owner, owner_va);
    guest_thiscall(FN_SURFACE_DEPTH, owner->character, 0, NULL);
    if (-guest_pop_st0() > frame->height)
        return SURFACE_FAR;
    if (!(frame->height < *GUEST(const float, SURFACE_NEAR_LIMIT)))
        return SURFACE_UNDER;
    const SurfaceType *type = GUEST(const SurfaceType, GUEST(const Character, owner->character)->type_record);
    guest_thiscall(GUEST(const SurfaceOwnerVtable, owner->vtable)->speed, owner_va, 0, NULL);
    return guest_pop_st0() > type->fast_speed ? SURFACE_FAST : SURFACE_SLOW;
}

static void surface_cue(const Owner *owner, uint32_t cue, uint32_t position_va, uint32_t stop)
{
    const uint32_t arguments[5] = { cue, 0, position_va, 0, stop };
    guest_thiscall(GUEST(const SurfaceCharacterVtable, GUEST_U32(owner->character))->play_cue, owner->character, 5, arguments);
}

static void surface_impact(uint32_t owner_va, uint32_t position_va, uint32_t velocity_va)
{
    const Owner *owner = GUEST(const Owner, owner_va);
    guest_thiscall(GUEST(const SurfaceOwnerVtable, owner->vtable)->velocity, owner_va, 1, &velocity_va);
    const SurfaceType *type = GUEST(const SurfaceType, GUEST(const Character, owner->character)->type_record);
    if (!(-(double)GUEST(const MoverVector, velocity_va)->z > type->impact_speed)) {
        guest_thiscall(GUEST(const SurfaceOwnerVtable, owner->vtable)->speed, owner_va, 0, NULL);
        if (!(guest_pop_st0() > type->impact_speed))
            return;
    }
    surface_cue(owner, CUE_IMPACT, position_va, 0);
}

static void surface_change(uint32_t owner_va, uint32_t was, uint32_t now, uint32_t position_va, uint32_t velocity_va)
{
    const Owner *owner = GUEST(const Owner, owner_va);
    if (was == SURFACE_UNDER) {
        surface_impact(owner_va, position_va, velocity_va);
    } else {
        surface_cue(owner, was == SURFACE_SLOW ? CUE_LEAVE_SLOW : was == SURFACE_FAST ? CUE_LEAVE_FAST : CUE_LEAVE_FAR, 0, 1);
    }
    if (now == SURFACE_SLOW)
        surface_cue(owner, CUE_SLOW, position_va, 0);
    else if (now == SURFACE_FAST)
        surface_cue(owner, CUE_FAST, position_va, 0);
    else if (now == SURFACE_FAR && (was == SURFACE_UNDER || was == SURFACE_SLOW || was == SURFACE_FAST))
        surface_cue(owner, CUE_FAR, position_va, 0);
}

static uint32_t surface_effect(const Owner *owner, uint32_t cue)
{
    const uint32_t arguments[2] = { cue, 1 };
    return guest_thiscall(GUEST(const SurfaceCharacterVtable, GUEST_U32(owner->character))->effect_of_cue, owner->character, 2, arguments);
}

/* matrix = place at the position on the surface, turned about the vertical by heading + pi/2 */
static void surface_effect_turned(const Owner *owner, uint32_t cue, uint32_t frame_va)
{
    SurfaceFrame *frame = GUEST(SurfaceFrame, frame_va);
    const uint32_t vector_va = frame_va + (uint32_t)offsetof(SurfaceFrame, vector);
    const uint32_t turn_va = frame_va + (uint32_t)offsetof(SurfaceFrame, turn);
    const uint32_t effect = surface_effect(owner, cue);
    if (!effect)
        return;
    frame->vector = (MoverVector){ 0.0f, 0.0f, 1.0f };
    guest_thiscall(FN_CHARACTER_HEADING, owner->character, 0, NULL);
    frame->height = (float)x87_add(guest_pop_st0(), *GUEST(const float, QUARTER_TURN));
    const uint32_t angle = bits_of_float(frame->height);
    guest_call(FN_QUAT_AXIS_ANGLE, turn_va, vector_va, 1, &angle);
    frame->vector = (MoverVector){ 1.0f, 1.0f, 1.0f };
    const uint32_t place[3] = { frame_va + (uint32_t)offsetof(SurfaceFrame, position), turn_va, vector_va };
    guest_thiscall(FN_MATRIX_PLACE, effect, 3, place);
}

/* position.z = depth + position.z + height: the character's own height again, plus the depth */
static void surface_effect_far(const Owner *owner, SurfaceFrame *frame)
{
    const uint32_t effect = surface_effect(owner, CUE_FAR);
    if (!effect)
        return;
    guest_thiscall(FN_SURFACE_DEPTH, owner->character, 0, NULL);
    frame->position.z = (float)x87_add(x87_add(guest_pop_st0(), frame->position.z), frame->height);
    EffectMatrix *matrix = GUEST(EffectMatrix, effect);
    matrix->position[0] = frame->position.x;
    matrix->position[1] = frame->position.y;
    matrix->position[2] = frame->position.z;
    matrix->position[3] = 1.0f;
}

static void surface_effects_update(uint32_t owner_va, uint32_t frame_va)
{
    Owner *owner = GUEST(Owner, owner_va);
    SurfaceFrame *frame = GUEST(SurfaceFrame, frame_va);
    frame->height = owner->height;
    const uint32_t now = surface_classify(owner_va, frame);
    const uint32_t place = owner->character + (uint32_t)offsetof(Character, notifier);
    const MoverVector *position = GUEST(const MoverVector, guest_thiscall(GUEST_U32(GUEST_U32(place)), place, 0, NULL));
    frame->position.x = position->x;
    frame->position.y = position->y;
    frame->position.z = (float)x87_sub(position->z, frame->height);

    if (now != owner->state_id) {
        surface_change(owner_va, owner->state_id, now, frame_va + (uint32_t)offsetof(SurfaceFrame, position),
                       frame_va + (uint32_t)offsetof(SurfaceFrame, vector));
        owner->state_id = now;
    }
    if (owner->state_id == SURFACE_SLOW)
        surface_effect_turned(owner, CUE_SLOW, frame_va);
    else if (owner->state_id == SURFACE_FAST)
        surface_effect_turned(owner, CUE_FAST, frame_va);
    else if (owner->state_id == SURFACE_FAR)
        surface_effect_far(owner, frame);
}

/* thiscall, plain ret; no result; two saved registers below the frame. (The original has a third
 * under the calls of surface_impact; those calls get the frame's addresses, not their own place.) */
void movement_glue_surface_effects_update(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(SurfaceFrame);
    g_esp = frame - 8u;
    surface_effects_update(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

/* 0x00057D50: turn up to three bones of an animated body about their own x axis, sharing a turn
 * between them.
 *
 *     middle = turn * 0.6,  first = turn - middle            (three bones)
 *     without a second bone the first share is halved and that half goes to the middle one:
 *         middle = turn * 0.6 + first / 2,  extra = first / 2 + extra
 * The first bone named gets `middle`, the second `first`, the third `extra` (the second argument).
 * What the bones had is kept in the owner, with a flag that it is there. Nothing is turned when
 * the owner does not turn bones (+0x292) or for a turn of 0.0001 or less. Either way a body with
 * a table of records has its pose marked as changed. */
#define FN_OBJECT_RECORD     0x001078C0u   /* thiscall on the body; (bone key): its record */
#define FN_QUAT_MULTIPLY     0x000D5A00u   /* ecx = out, edx = a; (b) */
#define TWIST_LEAST          0x00229EF4u   /* 0.0001f */
#define TWIST_MIDDLE_SHARE   0x00247E08u   /* 0.6f */
#define TWIST_HALF           0x00225C3Cu   /* 0.5f */
enum { TWISTED_POSE_CHANGED = 0x10 };

typedef struct { uint32_t x, y, z, w; } TwistQuat;                       /* four floats, moved as bits */
typedef struct {
    uint8_t   unknown_0x00[0x25C];
    TwistQuat before[3];        /* +0x25C, +0x26C, +0x27C */
    uint8_t   has_before;       /* +0x28C */
    uint8_t   unknown_0x28D[5];
    uint8_t   turns_bones;      /* +0x292 */
} TwistOwner;
_Static_assert(offsetof(TwistOwner, has_before) == 0x28C, "TwistOwner layout");
_Static_assert(offsetof(TwistOwner, turns_bones) == 0x292, "TwistOwner layout");
typedef struct {
    uint32_t root;              /* +0x00  TwistNode * */
    uint8_t  unknown_0x04[0x24];
    uint32_t records;           /* +0x28 */
    uint8_t  unknown_0x2C[0x20];
    uint32_t flags;             /* +0x4C */
} TwistBody;
_Static_assert(offsetof(TwistBody, records) == 0x28, "TwistBody layout");
_Static_assert(offsetof(TwistBody, flags) == 0x4C, "TwistBody layout");
typedef struct { uint8_t unknown_0x00[0x40]; TwistQuat rotation; } TwistRecord;               /* +0x40 */
typedef struct {
    float    turn, extra;       /* the first is reused for the first bone's share, */
    uint32_t bones[3];
    union { uint32_t body; float middle; } last;   /* and the last for the middle share (kept) */
} TwistArguments;
_Static_assert(sizeof(TwistArguments) == 0x18, "TwistArguments layout");
/* The original's frame, all of it given to callees by address but the first float. */
typedef struct { float extra; float axis[3]; TwistQuat result, turn; } TwistFrame;
_Static_assert(sizeof(TwistFrame) == 0x30, "TwistFrame layout");

static void twist_bone(TwistQuat *before, uint32_t before_va, uint32_t body, uint32_t bone, float angle, uint32_t frame_va)
{
    TwistFrame *frame = GUEST(TwistFrame, frame_va);
    const uint32_t turn_va = frame_va + (uint32_t)offsetof(TwistFrame, turn);
    TwistRecord *record = GUEST(TwistRecord, guest_thiscall(FN_OBJECT_RECORD, body, 1, &bone));
    const uint32_t angle_bits = bits_of_float(angle);
    *before = record->rotation;
    frame->axis[0] = 1.0f;
    frame->axis[1] = 0.0f;
    frame->axis[2] = 0.0f;
    guest_call(FN_QUAT_AXIS_ANGLE, turn_va, frame_va + (uint32_t)offsetof(TwistFrame, axis), 1, &angle_bits);
    guest_call(FN_QUAT_MULTIPLY, frame_va + (uint32_t)offsetof(TwistFrame, result), before_va, 1, &turn_va);
    record->rotation = frame->result;
}

/* `arguments` is where the original keeps them; it works in the first and the last (kept) */
static void twist_bones(TwistOwner *owner, uint32_t before_va, TwistArguments *arguments, uint32_t frame_va)
{
    const float turn = arguments->turn, half = *GUEST(const float, TWIST_HALF);
    TwistFrame *frame = GUEST(TwistFrame, frame_va);
    const uint32_t body = arguments->last.body, stride = (uint32_t)sizeof(TwistQuat);

    arguments->last.middle = (float)x87_mul(*GUEST(const float, TWIST_MIDDLE_SHARE), turn);
    arguments->turn = (float)x87_sub(turn, arguments->last.middle);
    frame->extra = arguments->extra;
    if (!arguments->bones[1]) {
        arguments->turn = (float)x87_mul(arguments->turn, half);
        arguments->last.middle = (float)x87_add(arguments->turn, arguments->last.middle);
        frame->extra = (float)x87_add(arguments->turn, arguments->extra);
    }
    if (arguments->bones[0])
        twist_bone(&owner->before[0], before_va, body, arguments->bones[0], arguments->last.middle, frame_va);
    if (arguments->bones[1])
        twist_bone(&owner->before[1], before_va + stride, body, arguments->bones[1], arguments->turn, frame_va);
    if (arguments->bones[2])
        twist_bone(&owner->before[2], before_va + 2u * stride, body, arguments->bones[2], frame->extra, frame_va);
    owner->has_before = 1;
}

static bool twist_wanted(const TwistOwner *owner, float turn)
{
    const uint32_t bits = bits_of_float(turn);
    if (!owner->turns_bones)
        return false;
    guest_call(FN_ABS_F, 0, 0, 1, &bits);
    return guest_pop_st0() > *GUEST(const float, TWIST_LEAST);
}

/* thiscall, six arguments (turn, extra, three bone keys, the body), ret 0x18; no result. Two
 * saved registers below the frame while it decides, four while it turns the bones. */
void movement_glue_twist_bones(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(TwistFrame), owner_va = g_ecx;
    TwistOwner *owner = GUEST(TwistOwner, owner_va);
    TwistArguments *arguments = GUEST(TwistArguments, entry + 4u);
    TwistBody *body = GUEST(TwistBody, arguments->last.body);
    g_esp = frame - 8u;
    if (twist_wanted(owner, arguments->turn)) {
        g_esp = frame - 16u;
        twist_bones(owner, owner_va + (uint32_t)offsetof(TwistOwner, before), arguments, frame);
    }
    if (body->records)
        body->flags |= TWISTED_POSE_CHANGED;
    g_esp = entry;
    guest_return(24);
}

/* The record a bone key names, found the way 0x001078C0 finds it: the root for its own key, a
 * record of the table, or a node of the tree below the root. */
typedef struct { uint32_t unknown_0x00, key, parent, child, sibling; } TwistNode;
typedef struct { uint8_t unknown_0x00[0x48]; uint16_t count; uint16_t unknown_0x4A; uint32_t records; } TwistRecordTable;
typedef struct { uint32_t unknown_0x00, key; uint8_t unknown_0x08[0xE8]; } TwistTableRecord;
_Static_assert(offsetof(TwistRecordTable, records) == 0x4C, "TwistRecordTable layout");
_Static_assert(sizeof(TwistTableRecord) == 0xF0, "TwistTableRecord layout");

static uint32_t twist_find_node(uint32_t node_va, uint32_t key)
{
    const TwistNode *node = GUEST(const TwistNode, node_va);
    uint32_t child, found;
    if (node->key == key)
        return node_va;
    for (child = node->child; child; child = GUEST(const TwistNode, child)->sibling)
        if ((found = twist_find_node(child, key)) != 0)
            return found;
    return 0;
}

static uint32_t twist_find_record(const TwistBody *body, uint32_t key)
{
    if (body->records && GUEST(const TwistNode, body->root)->key != key) {
        const TwistRecordTable *table = GUEST(const TwistRecordTable, body->records);
        for (uint32_t i = 0; i < table->count; i++)
            if (GUEST(const TwistTableRecord, table->records)[i].key == key)
                return table->records + i * (uint32_t)sizeof(TwistTableRecord);
    }
    return twist_find_node(body->root, key);
}

/* The two argument slots it works in, each bone's rotation and where the old one is kept, the
 * flag, and the body's flags. */
int movement_writes_twist_bones(GuestRange *out, int max)
{
    const TwistOwner *owner = GUEST(const TwistOwner, g_ecx);
    const TwistArguments *arguments = GUEST(const TwistArguments, g_esp + 4u);
    const TwistBody *body = GUEST(const TwistBody, arguments->last.body);
    int n = add_write_range(out, max, 0, arguments->last.body + (uint32_t)offsetof(TwistBody, flags), sizeof(uint32_t));
    if (!owner->turns_bones)
        return n;
    n = add_write_range(out, max, n, g_esp + 4u + (uint32_t)offsetof(TwistArguments, turn), sizeof(float));
    n = add_write_range(out, max, n, g_esp + 4u + (uint32_t)offsetof(TwistArguments, last), sizeof(float));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(TwistOwner, before),
                        (uint32_t)(sizeof owner->before + sizeof owner->has_before));
    for (int i = 0; i < 3; i++)
        if (arguments->bones[i])
            n = add_write_range(out, max, n, twist_find_record(body, arguments->bones[i])
                                + (uint32_t)offsetof(TwistRecord, rotation), sizeof(TwistQuat));
    return n;
}

/* ---- what stands behind the hold of owner_hold_update: a small object in the player (+0x308) with
 * two states, D6741D30 (let go) and 5EB76DCD (held), which 0x00058D20 switches ---- */
typedef struct {
    uint32_t player;             /* +0x00 */
    uint32_t body;               /* +0x04  the physical body used while held */
    uint32_t unknown_0x08;
    uint8_t  states[0x18];       /* +0x0C  the state machine */
    uint8_t  unknown_0x24[0x1C];
    uint32_t phase;              /* +0x40  1 and 2: the body is told of each step */
} HoldStates;
_Static_assert(offsetof(HoldStates, states) == 0x0C, "HoldStates layout");
_Static_assert(offsetof(HoldStates, phase) == 0x40, "HoldStates layout");
enum { HOLD_PHASE_1 = 1, HOLD_PHASE_2 = 2 };
typedef struct {
    uint8_t  unknown_0x00[0x5C];
    uint32_t before_step;        /* +0x5C  () */
    uint32_t step;               /* +0x60  (dt) */
    uint8_t  unknown_0x64[0x64];
    uint32_t is_supported;       /* +0xC8  () -> bool: bit 1 of the byte at +0xB3 of the proxy */
} HoldBodyVtable;
_Static_assert(offsetof(HoldBodyVtable, step) == 0x60, "HoldBodyVtable layout");
_Static_assert(offsetof(HoldBodyVtable, is_supported) == 0xC8, "HoldBodyVtable layout");
#define STATES_STEP_VA        0x0004C920u    /* thiscall on the state machine: (owner, dt) */
#define PROXY_BIT_VA          0x0012B840u    /* the character proxy's method in slot +0xC8 */

static bool hold_body_steps(const HoldStates *hold)
{
    return hold->phase == HOLD_PHASE_1 || hold->phase == HOLD_PHASE_2;
}

/* 0x00058750: does the player use that body now, and does the body say yes to its question in
 * slot +0xC8 (a bit whose meaning is not known; the name "supported" is a guess)? */
static uint32_t hold_body_is_supported(const HoldStates *hold)
{
    const uint32_t owner = hold->player + (uint32_t)offsetof(MovedCharacter, body_owner);
    const uint32_t body = guest_thiscall(GUEST(const BodyOwnerVtable, GUEST_U32(owner))->body, owner, 0, NULL);
    if (body != hold->body)
        return 0;
    return guest_thiscall(GUEST(const HoldBodyVtable, GUEST_U32(body))->is_supported, body, 0, NULL);
}

/* thiscall, plain ret, one saved register while it asks for the body; the caller reads al */
void movement_glue_hold_body_is_supported(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = hold_body_is_supported(GUEST(const HoldStates, g_ecx));
    g_esp = entry;
    guest_return(0);
}

/* nothing, for the proxy; another kind of body is not declared (the player's is one) */
int movement_writes_hold_body_is_supported(GuestRange *out, int max)
{
    const uint32_t body = GUEST(const HoldStates, g_ecx)->body;
    (void)out; (void)max;
    return GUEST(const HoldBodyVtable, GUEST_U32(body))->is_supported == PROXY_BIT_VA ? 0 : -1;
}

/* 0x00058730: get the held body ready for the physics step. */
static void hold_body_before_step(const HoldStates *hold)
{
    if (hold_body_steps(hold))
        guest_thiscall(GUEST(const HoldBodyVtable, GUEST_U32(hold->body))->before_step, hold->body, 0, NULL);
}

/* thiscall, plain ret (the call is a tail jump); the caller reads no result */
void movement_glue_hold_body_before_step(void)
{
    hold_body_before_step(GUEST(const HoldStates, g_ecx));
    guest_return(0);
}

/* 0x00058B80: step the states by dt and then the body. */
static void hold_states_step(uint32_t hold_va, uint32_t dt)
{
    const HoldStates *hold = GUEST(const HoldStates, hold_va);
    const uint32_t arguments[2] = { hold_va, dt };
    guest_thiscall(STATES_STEP_VA, hold_va + (uint32_t)offsetof(HoldStates, states), 2, arguments);
    if (hold_body_steps(hold))
        guest_thiscall(GUEST(const HoldBodyVtable, GUEST_U32(hold->body))->step, hold->body, 1, &dt);
}

/* thiscall, one argument, ret 4, two saved registers; no result */
void movement_glue_hold_states_step(void)
{
    const uint32_t entry = g_esp, dt = guest_arg(0);
    g_esp = entry - 8u;
    hold_states_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* 0x0004EE40: bring along what goes with a character (the link at the player's +0x2E8), when
 * there is something: put it at a position, turn it as the character is turned, and tell it. */
typedef struct {
    uint32_t position;           /* +0x00  () -> vec3 * */
    uint32_t rotation;           /* +0x04  (1) -> quaternion * */
    uint32_t set_position;       /* +0x08  (vec3, 1) */
    uint32_t set_rotation;       /* +0x0C  (quaternion, 1) */
} CompanionPlaceVtable;
_Static_assert(sizeof(CompanionPlaceVtable) == 0x10, "CompanionPlaceVtable layout");
typedef struct { uint8_t unknown_0x00[0x98]; uint32_t moved; } CompanionVtable;                /* +0x98  () */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x14]; uint32_t place; } CompanionObject;   /* +0x18 */
_Static_assert(offsetof(CompanionObject, place) == 0x18, "CompanionObject layout");
typedef struct {
    uint32_t leader, companion;  /* +0x00, +0x04  CompanionObject * */
    uint8_t  unknown_0x08[0x0C];
    uint32_t attached;           /* +0x14 */
} CompanionLink;
_Static_assert(offsetof(CompanionLink, attached) == 0x14, "CompanionLink layout");

static uint32_t companion_place(uint32_t object) { return object + (uint32_t)offsetof(CompanionObject, place); }
static const CompanionPlaceVtable *companion_place_vtable(uint32_t object)
{
    return GUEST(const CompanionPlaceVtable, GUEST(const CompanionObject, object)->place);
}

static void companion_follow(const CompanionLink *link, uint32_t position)
{
    const uint32_t yes = 1, where[2] = { position, yes };
    if (!link->attached)
        return;
    guest_thiscall(companion_place_vtable(link->companion)->set_position, companion_place(link->companion), 2, where);
    const CompanionPlaceVtable *methods = companion_place_vtable(link->companion);
    const uint32_t turn[2] = {
        guest_thiscall(companion_place_vtable(link->leader)->rotation, companion_place(link->leader), 1, &yes), yes };
    guest_thiscall(methods->set_rotation, companion_place(link->companion), 2, turn);
    guest_thiscall(GUEST(const CompanionVtable, GUEST(const CompanionObject, link->companion)->vtable)->moved,
                   link->companion, 0, NULL);
}

/* thiscall, one argument, ret 4, two saved registers; no result */
void movement_glue_companion_follow(void)
{
    const uint32_t entry = g_esp, position = guest_arg(0);
    g_esp = entry - 8u;
    companion_follow(GUEST(const CompanionLink, g_ecx), position);
    g_esp = entry;
    guest_return(4);
}

/* 0x00052070: give the character a velocity as mover_set_velocity does, and refresh the speed over
 * the ground kept in the owner. Slot +0x20 of the player's mover (vtable 0x00229C48). */
#define FN_MOVER_SET_VELOCITY 0x00082270u    /* thiscall on the mover: (vec3) */

/* speed over the ground = sqrt(v.x * v.x + v.y * v.y), v as the owner tells it afterwards */
static void owner_set_velocity(uint32_t owner_va, uint32_t velocity, uint32_t now_va)
{
    Owner *owner = GUEST(Owner, owner_va);
    const MoverVector *now = GUEST(const MoverVector, now_va);
    guest_thiscall(FN_MOVER_SET_VELOCITY, owner_va, 1, &velocity);
    guest_thiscall(GUEST(const SurfaceOwnerVtable, owner->vtable)->velocity, owner_va, 1, &now_va);
    const uint32_t squared = bits_of_float((float)x87_add(x87_mul(now->x, now->x), x87_mul(now->y, now->y)));
    guest_thiscall(FN_SQRTF, 0, 1, &squared);
    owner->horiz_speed = (float)guest_pop_st0();
}

/* thiscall, one argument, ret 4; no result. The frame is a vector, with one saved register below it. */
void movement_glue_owner_set_velocity(void)
{
    const uint32_t entry = g_esp, velocity = guest_arg(0);
    g_esp = entry - 0x10u;
    owner_set_velocity(g_ecx, velocity, entry - 0x0Cu);
    g_esp = entry;
    guest_return(4);
}

/* 0x00054B00: the physical body of the character a mover belongs to (the first half of
 * mover_velocity). */
static uint32_t mover_body(const CharacterMover *mover)
{
    const uint32_t owner = mover->character + (uint32_t)offsetof(MovedCharacter, body_owner);
    return guest_thiscall(GUEST(const BodyOwnerVtable, GUEST_U32(owner))->body, owner, 0, NULL);
}

/* thiscall, plain ret (the call is a tail jump); the callers use the whole result */
void movement_glue_mover_body(void)
{
    g_eax = mover_body(GUEST(const CharacterMover, g_ecx));
    guest_return(0);
}

/* nothing: the two methods that give the body only read a field; no other was found */
int movement_writes_mover_body(GuestRange *out, int max)
{
    const uint32_t owner = GUEST(const CharacterMover, g_ecx)->character + (uint32_t)offsetof(MovedCharacter, body_owner);
    const uint32_t method = GUEST(const BodyOwnerVtable, GUEST_U32(owner))->body;
    (void)out; (void)max;
    return method == BODY_AT_50_VA || method == BODY_AT_48_VA ? 0 : -1;
}

/* 0x00050A30: make another movement controller the owner's current one (0: its usual one, at +0x84):
 * tell the old one it is over and the new one that it begins. Nothing when it is current already. */
typedef struct {
    uint8_t  unknown_0x00[0x84];
    uint32_t usual;              /* +0x84 */
    uint8_t  unknown_0x88[0xC4 - 0x88];
    uint32_t current;            /* +0xC4  or 0 */
} MovementChoice;
_Static_assert(offsetof(MovementChoice, usual) == 0x84, "MovementChoice layout");
_Static_assert(offsetof(MovementChoice, current) == 0xC4, "MovementChoice layout");
typedef struct { uint8_t unknown_0x00[0xB0]; uint32_t begin, end; } MovementChoiceVtable;      /* +0xB0, +0xB4  () */
_Static_assert(offsetof(MovementChoiceVtable, end) == 0xB4, "MovementChoiceVtable layout");

static void movement_choose(MovementChoice *owner, uint32_t wanted)
{
    const uint32_t movement = wanted ? wanted : owner->usual;
    const uint32_t old = owner->current;
    if (old == movement)
        return;
    if (old)
        guest_thiscall(GUEST(const MovementChoiceVtable, GUEST_U32(old))->end, old, 0, NULL);
    owner->current = movement;
    if (movement)
        guest_thiscall(GUEST(const MovementChoiceVtable, GUEST_U32(movement))->begin, movement, 0, NULL);
}

/* thiscall, one argument, ret 4, two saved registers; no caller reads a result */
void movement_glue_movement_choose(void)
{
    const uint32_t entry = g_esp, wanted = guest_arg(0);
    g_esp = entry - 8u;
    movement_choose(GUEST(MovementChoice, g_ecx), wanted);
    g_esp = entry;
    guest_return(4);
}

/* ---- the jetpack's blast on what is below: a cue placed on the ground or the water, whichever is
 * nearer, named after the surface there ---- */
#define CUE_BLAST_BELOW   0xB104AD7Au       /* starting values the surface's name is hashed on to: */
#define CUE_BLAST_START   0x47498E11u       /*   together they give the cue */
#define SURFACE_NAMES_VA  0x00247950u       /* "Default", "Water", "Grass", ... "Wall" */
#define BLAST_REACH       0x00247A20u       /* 2.0f */
#define BLAST_START_SPEED 0x00247A24u       /* 3.0f */
#define BLAST_START_HEIGHT 0x00229E00u      /* 0.000001f */
#define NO_WATER_LEVEL    0x00229A48u       /* -1000.0f */
#define FN_GROUND_LEVEL   0x00081850u       /* thiscall on the character: float */
#define FN_BODY_HEIGHT    0x00081840u       /* the same: its height over what is under it */
#define FN_NAME_HASH      0x000D54A0u       /* registers: string, starting value */
enum { SURFACE_NAME_WATER = 1 };

typedef struct { uint8_t unknown_0x0000[0x3050]; uint32_t water; } WorldWithWater;             /* +0x3050 */
typedef struct { uint32_t scene; } WorldWater;
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t surface; } WaterScene;                   /* +0x30  or 0 */
typedef struct { uint8_t unknown_0x00[0x34]; float level; } WaterSurface;                      /* +0x34 */
_Static_assert(offsetof(WorldWithWater, water) == 0x3050, "WorldWithWater layout");
_Static_assert(offsetof(WaterSurface, level) == 0x34, "WaterSurface layout");
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t ground; } CharacterOnGround;             /* +0x28 */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t surface; } GroundUnder;                  /* +0x10  index of the name */
_Static_assert(offsetof(CharacterOnGround, ground) == 0x28, "CharacterOnGround layout");
_Static_assert(offsetof(GroundUnder, surface) == 0x10, "GroundUnder layout");

static const MoverVector *character_position(uint32_t character)
{
    const uint32_t place = character + (uint32_t)offsetof(Character, notifier);
    return GUEST(const MoverVector, guest_thiscall(GUEST_U32(GUEST_U32(place)), place, 0, NULL));
}

/* how far the ground is below a character at this position */
static double height_over_ground(uint32_t character, const MoverVector *position)
{
    guest_thiscall(FN_GROUND_LEVEL, character, 0, NULL);
    return x87_sub(position->z, guest_pop_st0());
}

static double height_over_water(const MoverVector *position)
{
    const uint32_t water = GUEST(const WorldWithWater, gu32(ENGINE_SINGLETON))->water;
    const uint32_t surface = GUEST(const WaterScene, GUEST(const WorldWater, water)->scene)->surface;
    return x87_sub(position->z, surface ? GUEST(const WaterSurface, surface)->level : gfloat(NO_WATER_LEVEL));
}

static uint32_t surface_name_under(uint32_t character)
{
    const uint32_t ground = GUEST(const CharacterOnGround, character)->ground;
    return GUEST(const uint32_t, SURFACE_NAMES_VA)[GUEST(const GroundUnder, ground)->surface];
}

/* play the cue `down` below the position; place_va: room for that point in the frame */
static void blast_cue(const Owner *owner, const MoverVector *position, double down, uint32_t name,
                      uint32_t kind, uint32_t place_va)
{
    MoverVector *place = GUEST(MoverVector, place_va);
    place->x = position->x;
    place->y = position->y;
    place->z = (float)x87_sub(position->z, down);
    surface_cue(owner, guest_call(FN_NAME_HASH, name, kind, 0, NULL), place_va, 0);
}

/* 0x00052D00: once a frame while the jetpack thrusts: when the ground or the water is less than 2
 * below, play the cue of the blast there. The nearer one gives the place, and water that is strictly
 * nearer gives the name. */
static void blast_below(uint32_t owner_va, uint32_t place_va)
{
    const Owner *owner = GUEST(const Owner, owner_va);
    const MoverVector *position = character_position(owner->character);
    const double ground = height_over_ground(owner->character, position);
    const double water = height_over_water(position);
    const double nearest = ground > water ? water : ground;

    if (!(nearest < gfloat(BLAST_REACH)))
        return;
    const uint32_t name = water < ground ? GUEST(const uint32_t, SURFACE_NAMES_VA)[SURFACE_NAME_WATER]
                                         : surface_name_under(owner->character);
    blast_cue(owner, position, nearest, name, CUE_BLAST_BELOW, place_va);
}

/* thiscall, plain ret; no result. The frame is the point, with two saved registers below it. */
void movement_glue_blast_below(void)
{
    const uint32_t entry = g_esp, place = entry - (uint32_t)sizeof(MoverVector);
    g_esp = place - 8u;
    blast_below(g_ecx, place);
    g_esp = entry;
    guest_return(0);
}

/* 0x00052DD0: the jetpack is started or stopped: when it thrusts, or the character rises faster than
 * 3, and the character still stands (its height over what is under it is nothing), play the cue of
 * the first blast on the surface it stands on. */
typedef struct {
    float       nearest;         /* 0x1C below the return address */
    MoverVector place, velocity;
} BlastStartFrame;
_Static_assert(sizeof(BlastStartFrame) == 0x1C, "BlastStartFrame layout");
typedef struct { uint8_t unknown_0x00[0x98]; uint32_t is_thrusting; } ThrustingVtable;         /* +0x98  () -> bool */
_Static_assert(offsetof(ThrustingVtable, is_thrusting) == 0x98, "ThrustingVtable layout");

/* strictly faster than 3 upwards, or thrusting */
static bool blast_start_wanted(uint32_t owner_va, uint32_t velocity_va)
{
    const Owner *owner = GUEST(const Owner, owner_va);
    guest_thiscall(GUEST(const SurfaceOwnerVtable, owner->vtable)->velocity, owner_va, 1, &velocity_va);
    if (GUEST(const MoverVector, velocity_va)->z > gfloat(BLAST_START_SPEED))
        return true;
    const uint32_t movement = owner->movement;
    return (uint8_t)guest_thiscall(GUEST(const ThrustingVtable, GUEST_U32(movement))->is_thrusting, movement, 0, NULL) != 0;
}

static void blast_start(uint32_t owner_va, uint32_t frame_va)
{
    const Owner *owner = GUEST(const Owner, owner_va);
    BlastStartFrame *frame = GUEST(BlastStartFrame, frame_va);
    if (!blast_start_wanted(owner_va, frame_va + (uint32_t)offsetof(BlastStartFrame, velocity)))
        return;
    const MoverVector *position = character_position(owner->character);
    frame->nearest = (float)height_over_ground(owner->character, position);
    const double water = height_over_water(position);
    if (frame->nearest > water)
        frame->nearest = (float)water;
    guest_thiscall(FN_BODY_HEIGHT, owner->character, 0, NULL);
    if (!(guest_pop_st0() < gfloat(BLAST_START_HEIGHT)))
        return;
    blast_cue(owner, position, frame->nearest, surface_name_under(owner->character), CUE_BLAST_START,
              frame_va + (uint32_t)offsetof(BlastStartFrame, place));
}

/* thiscall, plain ret; no result; two saved registers below the frame (the original saves the second
 * one only after the first two calls, which are given nothing but the frame's address) */
void movement_glue_blast_start(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(BlastStartFrame);
    g_esp = frame - 8u;
    blast_start(g_ecx, frame);
    g_esp = entry;
    guest_return(0);
}

/* ---- the rest of the hold of HoldStates ---- */
#define HOLD_STATE_LET_GO  0xD6741D30u
#define HOLD_STATE_HELD    0x5EB76DCDu
#define STATES_FIND_VA     0x000836E0u       /* thiscall on the state machine: (state) -> found; asks for it */
#define FN_BODY_FEET       0x0012BA20u       /* thiscall on the body: (out vec3) */
#define FN_COMPANION       0x0004EE40u       /* thiscall on the companion link: (position) */
#define HOLD_LIFT_A        0x00247E80u       /* 0.25f */
#define HOLD_LIFT_B        0x00247E78u       /* 0.4f */
#define HOLD_FEET_DOWN     0x00247E74u       /* 0.06f */

/* HoldStates again, with the fields the routines below use */
typedef struct {
    uint32_t player, body;       /* +0x00, +0x04 */
    uint8_t  unknown_0x08[0x10];
    uint32_t state;              /* +0x18  -> the current state's id, or 0 */
    uint8_t  unknown_0x1C[0x0C];
    float    placed_z;           /* +0x28 */
    float    unknown_0x2C;       /* set to 1 with it */
    uint8_t  unknown_0x30[0x10];
    uint32_t phase;              /* +0x40 */
} HoldPlacing;
_Static_assert(offsetof(HoldPlacing, state) == 0x18, "HoldPlacing layout");
_Static_assert(offsetof(HoldPlacing, placed_z) == 0x28, "HoldPlacing layout");
_Static_assert(offsetof(HoldPlacing, phase) == offsetof(HoldStates, phase), "HoldPlacing layout");
typedef struct {
    uint8_t  unknown_0x00[0x48];
    uint32_t set_position;       /* +0x48  (vec3, bool) */
    uint8_t  unknown_0x4C[0x18];
    uint32_t after_step;         /* +0x64  () */
    uint8_t  unknown_0x68[0x28];
    uint32_t set_velocity;       /* +0x90  (vec3) */
    uint32_t unknown_0x94;
    uint32_t set_vector_0x98;    /* +0x98  (vec3) */
} HoldPlacingBodyVtable;
_Static_assert(offsetof(HoldPlacingBodyVtable, after_step) == 0x64, "HoldPlacingBodyVtable layout");
_Static_assert(offsetof(HoldPlacingBodyVtable, set_vector_0x98) == 0x98, "HoldPlacingBodyVtable layout");
typedef struct {
    uint8_t  unknown_0x00[0x28];
    uint32_t node;               /* +0x28  what is drawn */
    uint8_t  unknown_0x2C[0x2E8 - 0x2C];
    uint32_t companion;          /* +0x2E8  a CompanionLink */
} HeldPlayer;
_Static_assert(offsetof(HeldPlayer, companion) == 0x2E8, "HeldPlayer layout");
typedef struct {
    uint8_t     unknown_0x00[0x2C];
    MoverVector position;        /* +0x2C */
    uint8_t     unknown_0x38[0x14];
    uint32_t    flags;           /* +0x4C */
} HeldPlayerNode;
_Static_assert(offsetof(HeldPlayerNode, flags) == 0x4C, "HeldPlayerNode layout");
enum { PLAYER_NODE_MOVED = 1 };

static const HoldPlacingBodyVtable *hold_body_vtable(const HoldPlacing *hold)
{
    return GUEST(const HoldPlacingBodyVtable, GUEST_U32(hold->body));
}

/* 0x000586B0: the player was put somewhere: put the body there too, 0.25 + 0.4 above that point, and
 * when `stop` is set take its two speeds away. */
static void hold_place_body(HoldPlacing *hold, const MoverVector *position, uint32_t stop, uint32_t place_va)
{
    const uint32_t place[2] = { place_va, stop }, nothing = ZERO_VEC3;
    MoverVector *body_place = GUEST(MoverVector, place_va);
    body_place->x = position->x;
    body_place->y = position->y;
    body_place->z = (float)x87_add(x87_add(gfloat(HOLD_LIFT_A), position->z), gfloat(HOLD_LIFT_B));
    guest_thiscall(hold_body_vtable(hold)->set_position, hold->body, 2, place);
    if (stop & 0xFFu) {
        guest_thiscall(hold_body_vtable(hold)->set_velocity, hold->body, 1, &nothing);
        guest_thiscall(hold_body_vtable(hold)->set_vector_0x98, hold->body, 1, &nothing);
    }
    hold->placed_z = position->z;
    hold->unknown_0x2C = 1.0f;
}

/* thiscall, two arguments (the second handed on whole, its low byte tested), ret 8; no result. The
 * frame is the body's place, with three saved registers below it. */
void movement_glue_hold_place_body(void)
{
    const uint32_t entry = g_esp, position = guest_arg(0), stop = guest_arg(1);
    g_esp = entry - 24u;
    hold_place_body(GUEST(HoldPlacing, g_ecx), GUEST(const MoverVector, position), stop, entry - 12u);
    g_esp = entry;
    guest_return(8);
}

/* The place the player is drawn at after the step: where the player is, or, while the body is the
 * hold's own, the body's feet less 0.06. */
static void held_player_place(const HoldPlacing *hold, uint32_t place_va)
{
    MoverVector *place = GUEST(MoverVector, place_va);
    *place = *character_position(hold->player);
    const uint32_t body = hold->body;
    const uint32_t owner = hold->player + (uint32_t)offsetof(MovedCharacter, body_owner);
    if (guest_thiscall(GUEST(const BodyOwnerVtable, GUEST_U32(owner))->body, owner, 0, NULL) != body)
        return;
    guest_thiscall(FN_BODY_FEET, body, 1, &place_va);
    place->z = (float)x87_sub(place->z, gfloat(HOLD_FEET_DOWN));
}

/* 0x00058A80: after the physics step, unless the player is let go: finish the body's step, and bring
 * what is drawn of the player, and what goes with it, to where the player is now. */
static void hold_after_step(const HoldPlacing *hold, uint32_t place_va)
{
    if (GUEST_U32(hold->state) == HOLD_STATE_LET_GO)
        return;
    if (hold->phase == HOLD_PHASE_2 || hold->phase == HOLD_PHASE_1)
        guest_thiscall(hold_body_vtable(hold)->after_step, hold->body, 0, NULL);
    held_player_place(hold, place_va);
    HeldPlayerNode *node = GUEST(HeldPlayerNode, GUEST(const HeldPlayer, hold->player)->node);
    node->position = *GUEST(const MoverVector, place_va);
    node->flags |= PLAYER_NODE_MOVED;
    guest_thiscall(FN_COMPANION, hold->player + (uint32_t)offsetof(HeldPlayer, companion), 1, &place_va);
}

/* thiscall, plain ret; no result. The frame is the place, with two saved registers below it. */
void movement_glue_hold_after_step(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 20u;
    hold_after_step(GUEST(const HoldPlacing, g_ecx), entry - 12u);
    g_esp = entry;
    guest_return(0);
}

/* 0x00058D20: hold the player's body, or let it go: change the state machine over at once, unless it
 * is in that state. Holding starts only from the let go state, and that test does not ask first
 * whether there is a state at all (kept). */
static void hold_switch(uint32_t hold_va, bool held)
{
    const HoldPlacing *hold = GUEST(const HoldPlacing, hold_va);
    const uint32_t machine = hold_va + (uint32_t)offsetof(HoldStates, states);
    const uint32_t wanted = held ? HOLD_STATE_HELD : HOLD_STATE_LET_GO;
    const uint32_t step[2] = { hold_va, 0 };

    if (held && GUEST_U32(hold->state) != HOLD_STATE_LET_GO)
        return;
    if (hold->state && GUEST_U32(hold->state) == wanted)
        return;
    if (guest_thiscall(STATES_FIND_VA, machine, 1, &wanted) & 0xFFu)
        guest_thiscall(STATES_STEP_VA, machine, 2, step);
}

/* thiscall, one argument of which the low byte is tested, ret 4, two saved registers; no result */
void movement_glue_hold_switch(void)
{
    const uint32_t entry = g_esp;
    const bool held = (guest_arg(0) & 0xFFu) != 0;
    g_esp = entry - 8u;
    hold_switch(g_ecx, held);
    g_esp = entry;
    guest_return(4);
}

/* ---- six more methods of the owner, and one of the hold ----
 * +0x18 and +0x20 are named by what the scripts' GetHeading and GetDistAbove answer (0x00052630). */
typedef struct { float value, target, velocity, acceleration, stiffness, damping; } TurnSpring;
_Static_assert(sizeof(TurnSpring) == 0x18, "TurnSpring size");
typedef struct {
    uint32_t   vtable;           /* +0x000  WalkingOwnerVtable */
    uint8_t    unknown_0x004[0x0C];
    float      ground_speed;     /* +0x010 */
    uint32_t   unknown_0x014;
    float      heading;          /* +0x018  in radians */
    uint32_t   unknown_0x01C;
    float      height;           /* +0x020  above what is below */
    float      stamp;            /* +0x024 */
    float      held_since;       /* +0x028 */
    uint32_t   unknown_0x02C;
    uint8_t    states[0x18];     /* +0x030  the state machine */
    uint32_t   state;            /* +0x048 */
    uint32_t   flags_obj;        /* +0x04C */
    uint8_t    unknown_0x050[0x1C];
    uint32_t   character;        /* +0x06C  WalkingCharacter * */
    uint8_t    unknown_0x070[0x18];
    uint32_t   movement;         /* +0x088  the jetpack's: JetpackVtable */
    uint8_t    unknown_0x08C[0x154];
    float      heading_shown;    /* +0x1E0 */
    TurnSpring body, aim, twist, tilt, turning;                                            /* +0x1E4 */
    TwistQuat  before[3];        /* +0x25C  the bones' rotations before they were turned */
    uint8_t    has_before;       /* +0x28C */
    uint8_t    unknown_0x28D[5];
    uint8_t    turns_bones;      /* +0x292 */
} WalkingOwner;
_Static_assert(offsetof(WalkingOwner, state) == 0x48, "WalkingOwner layout");
_Static_assert(offsetof(WalkingOwner, character) == 0x6C, "WalkingOwner layout");
_Static_assert(offsetof(WalkingOwner, movement) == 0x88, "WalkingOwner layout");
_Static_assert(offsetof(WalkingOwner, body) == 0x1E4, "WalkingOwner layout");
_Static_assert(offsetof(WalkingOwner, before) == 0x25C, "WalkingOwner layout");
_Static_assert(offsetof(WalkingOwner, turns_bones) == 0x292, "WalkingOwner layout");
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t velocity;           /* +0x1C  (vec3 * out) */
    uint8_t  unknown_0x20[0x14];
    uint32_t set_heading;        /* +0x34  (radians) */
    uint8_t  unknown_0x38[0x14];
    uint32_t set_state;          /* +0x4C  (state, Lua reference) -> al */
    uint32_t unknown_0x50;
    uint32_t method_0x54;        /* +0x54  (Lua state, a number) */
} WalkingOwnerVtable;
_Static_assert(offsetof(WalkingOwnerVtable, set_state) == 0x4C, "WalkingOwnerVtable layout");
_Static_assert(offsetof(WalkingOwnerVtable, method_0x54) == 0x54, "WalkingOwnerVtable layout");
typedef struct {
    uint32_t vtable;             /* +0x000  HeldCharacterVtable */
    uint8_t  unknown_0x004[0x14];
    uint32_t place;              /* +0x018  an interface: WalkingPlaceVtable */
    uint32_t type;               /* +0x01C  WalkingType * */
    uint8_t  unknown_0x020[8];
    uint32_t model;              /* +0x028  TwistBody * */
    uint8_t  unknown_0x02C[0x108];
    uint32_t reset_0x134;        /* +0x134  told when the character is put somewhere */
    uint32_t aiming;             /* +0x138  AimingPart * */
    uint8_t  unknown_0x13C[0x1B0];
    uint32_t mirror;             /* +0x2EC  the character he is shown as */
    uint8_t  unknown_0x2F0[0x0C];
    uint32_t is_mirrored;        /* +0x2FC */
} WalkingCharacter;
_Static_assert(offsetof(WalkingCharacter, reset_0x134) == 0x134, "WalkingCharacter layout");
_Static_assert(offsetof(WalkingCharacter, mirror) == 0x2EC, "WalkingCharacter layout");
_Static_assert(offsetof(WalkingCharacter, is_mirrored) == 0x2FC, "WalkingCharacter layout");
typedef struct {
    uint8_t unknown_0x000[0x1C4];
    float   release_delay;       /* +0x1C4 */
    float   held_most;           /* +0x1C8 */
    uint8_t unknown_0x1CC[0x18];
    float   held_height;         /* +0x1E4 */
    uint8_t unknown_0x1E8[0x3C];
    float   fall_fast;           /* +0x224 */
    uint32_t unknown_0x228;
    float   fall_height;         /* +0x22C */
} WalkingType;
_Static_assert(offsetof(WalkingType, held_height) == 0x1E4, "WalkingType layout");
_Static_assert(offsetof(WalkingType, fall_height) == 0x22C, "WalkingType layout");

static uint32_t walking_field(uint32_t base, size_t offset) { return base + (uint32_t)offset; }

static void walking_velocity(uint32_t owner_va, uint32_t out)
{
    guest_thiscall(GUEST(const WalkingOwnerVtable, GUEST_U32(owner_va))->velocity, owner_va, 1, &out);
}

/* 0x00050A80: has the character left the ground, by more than the type's height (twice that while something is
 * active on his upper body), or by 0.5 with the jetpack out? Then he goes to one of three states of falling by
 * his vertical speed. Without the jetpack the stamp must have run out too. True when he does. */
#define FN_UPPER_BODY_ACTIVE 0x0009D6B0u     /* thiscall on the character's +0x138; al: any_active */
#define FN_JETPACK_IS_OUT    0x0007E570u     /* both: thiscall on the character; al */
#define FN_JETPACK_THRUSTS   0x0007E590u
#define FN_STATES_ASK        0x00074A00u     /* thiscall on the machine (owner, state, Lua reference) */
#define FALL_TWICE           0x0024797Cu     /* 2.0f */
#define FALL_STAMP_OVER      0x00229B08u     /* 1e-6f */
enum { FALL_THRUSTING = 0xA0, FALL_SLOW = 0xAA, FALL_FAST = 0xB4 };
#define SCRIPT_NO_FUNCTION   0xFFFFFFFEu
typedef struct { float limit; MoverVector velocity; } FallFrame;                              /* 0x10 below */

static bool fall_wanted(const WalkingOwner *owner, FallFrame *frame)
{
    const uint32_t character = owner->character;
    frame->limit = GUEST(const WalkingType, GUEST(const WalkingCharacter, character)->type)->fall_height;
    if (guest_thiscall(FN_UPPER_BODY_ACTIVE, GUEST(const WalkingCharacter, character)->aiming, 0, NULL) & 0xFFu)
        frame->limit = (float)x87_mul(gfloat(FALL_TWICE), frame->limit);
    if ((guest_thiscall(FN_JETPACK_IS_OUT, owner->character, 0, NULL) & 0xFFu) && owner->height > gfloat(GAME_FLOAT_HALF_VA))
        return true;
    return owner->stamp < gfloat(FALL_STAMP_OVER) && owner->height > frame->limit;
}

static uint32_t fall_state(const WalkingOwner *owner, float fast, float up)
{
    if (-fast > up)
        return FALL_FAST;
    if (!(up > fast) && !(guest_thiscall(FN_JETPACK_THRUSTS, owner->character, 0, NULL) & 0xFFu))
        return FALL_SLOW;
    return FALL_THRUSTING;
}

static bool walking_start_fall(uint32_t owner_va, uint32_t frame_va)
{
    const WalkingOwner *owner = GUEST(const WalkingOwner, owner_va);
    FallFrame *frame = GUEST(FallFrame, frame_va);
    const WalkingType *type = GUEST(const WalkingType, GUEST(const WalkingCharacter, owner->character)->type);
    walking_velocity(owner_va, walking_field(frame_va, offsetof(FallFrame, velocity)));
    if (!fall_wanted(owner, frame))
        return false;
    const uint32_t args[3] = { owner_va, fall_state(owner, type->fall_fast, frame->velocity.z), SCRIPT_NO_FUNCTION };
    guest_thiscall(FN_STATES_ASK, walking_field(owner_va, offsetof(WalkingOwner, states)), 3, args);
    return true;
}

/* thiscall, no arguments, plain ret, al; two saved registers below the frame: movement_owner_writes_decline */
void movement_owner_glue_walking_start_fall(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(FallFrame);
    g_esp = frame - 8u;
    const bool falls = walking_start_fall(g_ecx, frame);
    g_esp = entry;
    g_eax = falls ? 1u : 0u;
    guest_return(0);
}

/* 0x000510B0: before the step: measure the speed over the ground, see how long a held character is up in the air
 * (longer than the type allows: the stamp is put back so far that he is let go), and give the bones that were
 * turned (0x00057D50) what they had. The step's length is not used, and the velocity is asked for twice (kept). */
#define FN_MIRROR_BONES      0x00041480u     /* thiscall on the mirror (key * middle, key * first, key * extra) */
#define HELD_SINCE_UNSET     0x00226178u     /* 0.001f */
#define BONE_MIDDLE          0xDB3BDC66u
#define BONE_FIRST           0xBFB2B49Du
#define BONE_EXTRA           0x8AFDF5E4u
typedef struct { uint8_t unknown_0x00[0x0C]; float now; } WalkingWorld;                        /* +0x0C */
typedef struct {
    uint32_t    middle, first, extra;                 /* the bones' keys */
    MoverVector velocity, unused_velocity;
} BeforeStepFrame;
_Static_assert(sizeof(BeforeStepFrame) == 0x24, "BeforeStepFrame size");

static void walking_speed_measure(uint32_t owner_va, uint32_t frame_va)
{
    const MoverVector *velocity = &GUEST(const BeforeStepFrame, frame_va)->velocity;
    walking_velocity(owner_va, walking_field(frame_va, offsetof(BeforeStepFrame, unused_velocity)));
    walking_velocity(owner_va, walking_field(frame_va, offsetof(BeforeStepFrame, velocity)));
    const uint32_t square = bits_of_float((float)x87_add(x87_mul(velocity->y, velocity->y), x87_mul(velocity->x, velocity->x)));
    guest_call(FN_SQRTF, 0, 0, 1, &square);
    GUEST(WalkingOwner, owner_va)->ground_speed = (float)guest_pop_st0();
}

static void walking_held_in_air(WalkingOwner *owner, const WalkingType *type, float now)
{
    const uint32_t character = owner->character;
    if (!(guest_thiscall(GUEST(const HeldCharacterVtable, GUEST_U32(character))->is_held, character, 0, NULL) & 0xFFu))
        return;
    if (!(owner->height > type->held_height))
        return;
    if (owner->held_since < gfloat(HELD_SINCE_UNSET))
        owner->held_since = now;
    else if (x87_sub(now, owner->held_since) > type->held_most)
        owner->stamp = -type->release_delay;
}

static void walking_bone_restore(uint32_t model, uint32_t key, const TwistQuat *before)
{
    const uint32_t record = key ? guest_thiscall(FN_OBJECT_RECORD, model, 1, &key) : 0;
    if (record)
        GUEST(TwistRecord, record)->rotation = *before;
}

static void walking_bones_restore(WalkingOwner *owner, uint32_t frame_va)
{
    const WalkingCharacter *character = GUEST(const WalkingCharacter, owner->character);
    BeforeStepFrame *frame = GUEST(BeforeStepFrame, frame_va);
    const uint32_t keys[3] = { walking_field(frame_va, offsetof(BeforeStepFrame, middle)),
                               walking_field(frame_va, offsetof(BeforeStepFrame, first)),
                               walking_field(frame_va, offsetof(BeforeStepFrame, extra)) };
    const uint32_t model = character->model;
    frame->middle = BONE_MIDDLE;
    frame->first = BONE_FIRST;
    frame->extra = BONE_EXTRA;
    if (character->is_mirrored)
        guest_thiscall(FN_MIRROR_BONES, character->mirror, 3, keys);
    walking_bone_restore(model, frame->middle, &owner->before[0]);
    walking_bone_restore(model, frame->first, &owner->before[1]);
    walking_bone_restore(model, frame->extra, &owner->before[2]);
    owner->has_before = 0;
    if (GUEST(const TwistBody, model)->records)
        GUEST(TwistBody, model)->flags |= TWISTED_POSE_CHANGED;
}

static void walking_before_step(uint32_t owner_va, uint32_t frame_va)
{
    WalkingOwner *owner = GUEST(WalkingOwner, owner_va);
    const WalkingType *type = GUEST(const WalkingType, GUEST(const WalkingCharacter, owner->character)->type);
    walking_speed_measure(owner_va, frame_va);
    walking_held_in_air(owner, type, GUEST(const WalkingWorld, gu32(ENGINE_SINGLETON))->now);
    if (owner->has_before)
        walking_bones_restore(owner, frame_va);
}

/* thiscall (dt), ret 4; two saved registers below the frame; no result: movement_owner_writes_decline */
void movement_owner_glue_walking_before_step(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(BeforeStepFrame);
    g_esp = frame - 8u;
    walking_before_step(g_ecx, frame);
    g_esp = entry;
    guest_return(4);
}

/* 0x00052630 (vtable 0x00229CA4): a script calls one of the character's functions that his mover answers: the
 * twelve of the list at 0x00229D70, by the CRC of the name, and one more that is not in it. The arguments
 * follow the object, or start at once when the first is no object. Returns how many results it pushed; a name it
 * does not know leaves *handled 0. */
#define SCRIPT_IS_OBJECT_VA      0x00139470u /* all: thiscall on the Lua state (index) */
#define SCRIPT_IS_NIL_VA         0x00139490u
#define SCRIPT_IS_NONE_VA        0x001394B0u
#define SCRIPT_TO_INTEGER_VA     0x001394F0u
#define SCRIPT_TO_NUMBER_VA      0x00139510u /* ST0 */
#define SCRIPT_KEEP_VALUE_VA     0x00139530u /* -> a Lua reference */
#define SCRIPT_TO_HASH_VA        0x001395A0u /* -> a string's hash */
#define SCRIPT_COUNT_VA          0x001390A0u /* () -> how many there are */
#define SCRIPT_PUSH_BOOLEAN_VA   0x001390D0u /* (a byte) */
#define SCRIPT_PUSH_INTEGER_VA   0x00139100u
#define SCRIPT_PUSH_NUMBER_VA    0x00139120u /* (float) */
#define FN_JETPACK_CLOSE         0x0004FBF0u /* thiscall on the movement (): movement_request_closing */
#define FN_LENGTH_VEC3           0x000D4E40u /* ecx = a vec3; ST0 */
#define DEGREES_IN_RADIAN        0x00229CC8u
#define RADIANS_IN_DEGREE        0x00225C1Cu
enum {
    SCRIPT_UNLISTED = 0x058CEE7B, SCRIPT_GET_VELOCITY = 0x1334EC10, SCRIPT_GET_SPEED = 0x2AF7F81E,
    SCRIPT_SET_MOVE_STATE = 0x379016DA, SCRIPT_GET_MOVE_STATE = 0x5725AAA2, SCRIPT_GET_HEADING = 0x57B448D8,
    SCRIPT_SET_POS = 0x5B177088, SCRIPT_SET_HEADING = 0x737619E2
};
#define SCRIPT_GET_BODY_TWIST    0x9FD533CDu
#define SCRIPT_GET_DIST_ABOVE    0xA1175F1Bu
#define SCRIPT_SET_JETPACK       0xAAAE1E1Fu
#define SCRIPT_GET_3D_SPEED      0xFAC8C49Cu
#define SCRIPT_SET_BODY_TWIST    0xFF608FB5u
typedef struct { uint32_t name, lua, handled; } ScriptCallArguments;    /* the last is used as a scratch byte (kept) */
typedef struct { uint8_t unknown_0x00[0x9C]; uint32_t open; } JetpackVtable;                   /* +0x9C  () */
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t placed; } PlacedPartVtable;              /* +0x4C  () */
typedef struct { uint32_t get, unknown_0x04, set, set_rotation; } WalkingPlaceVtable;          /* +0x08 (vec3 *, bool), +0x0C (quaternion *, bool) */

static uint32_t script_ask(uint32_t lua, uint32_t routine_va, uint32_t value)
{
    return guest_thiscall(routine_va, lua, 1, &value);
}

static double script_number(uint32_t lua, uint32_t index)
{
    script_ask(lua, SCRIPT_TO_NUMBER_VA, index);
    return guest_pop_st0();
}

static uint32_t script_push_number(uint32_t lua, float value)
{
    script_ask(lua, SCRIPT_PUSH_NUMBER_VA, bits_of_float(value));
    return 1;
}

static uint32_t script_get_velocity(uint32_t owner_va, uint32_t lua, uint32_t vector_va)
{
    const MoverVector *velocity = GUEST(const MoverVector, vector_va);
    walking_velocity(owner_va, vector_va);
    script_push_number(lua, velocity->x);
    script_push_number(lua, velocity->y);
    script_push_number(lua, velocity->z);
    return 3;
}

/* SetMoveState(state, [function]): the function is kept for when the state is over */
static uint32_t script_set_move_state(uint32_t owner_va, uint32_t lua, uint32_t first, uint32_t scratch_va)
{
    const int32_t count = (int32_t)guest_thiscall(SCRIPT_COUNT_VA, lua, 0, NULL);
    const uint32_t function = count >= (int32_t)(first + 1u) ? script_ask(lua, SCRIPT_KEEP_VALUE_VA, first + 1u) : SCRIPT_NO_FUNCTION;
    const uint32_t vtable = GUEST_U32(owner_va);
    *GUEST(uint32_t, scratch_va) = vtable;
    const uint32_t args[2] = { script_ask(lua, SCRIPT_TO_INTEGER_VA, first), function };
    *GUEST(uint8_t, scratch_va) = (uint8_t)guest_thiscall(GUEST(const WalkingOwnerVtable, vtable)->set_state, owner_va, 2, args);
    script_ask(lua, SCRIPT_PUSH_BOOLEAN_VA, GUEST_U32(scratch_va));
    return 1;
}

/* SetPos(x, y, z, [stop]): stop, unless a fourth is given and nil */
static uint32_t script_set_pos(const WalkingOwner *owner, uint32_t lua, uint32_t first, uint32_t vector_va, uint32_t scratch_va)
{
    MoverVector *position = GUEST(MoverVector, vector_va);
    uint8_t *stop = GUEST(uint8_t, scratch_va);
    position->x = (float)script_number(lua, first);
    position->y = (float)script_number(lua, first + 1u);
    position->z = (float)script_number(lua, first + 2u);
    *stop = 1;
    if (!(script_ask(lua, SCRIPT_IS_NONE_VA, first + 3u) & 0xFFu))
        *stop = (script_ask(lua, SCRIPT_IS_NIL_VA, first + 3u) & 0xFFu) == 0;
    const uint32_t place = walking_field(owner->character, offsetof(WalkingCharacter, place));
    const uint32_t args[2] = { vector_va, GUEST_U32(scratch_va) };
    guest_thiscall(GUEST(const WalkingPlaceVtable, GUEST_U32(place))->set, place, 2, args);
    const uint32_t part = GUEST(const WalkingCharacter, owner->character)->reset_0x134;
    guest_thiscall(GUEST(const PlacedPartVtable, GUEST_U32(part))->placed, part, 0, NULL);
    return 0;
}

static uint32_t script_set_heading(uint32_t owner_va, uint32_t lua, uint32_t first, uint32_t scratch_va)
{
    const double degrees = script_number(lua, first);
    const uint32_t vtable = GUEST_U32(owner_va);
    *GUEST(float, scratch_va) = (float)x87_mul(degrees, gfloat(RADIANS_IN_DEGREE));
    const uint32_t heading = GUEST_U32(scratch_va);
    guest_thiscall(GUEST(const WalkingOwnerVtable, vtable)->set_heading, owner_va, 1, &heading);
    return 0;
}

/* SetJetPack(nil) puts the jetpack away, anything else takes it out */
static uint32_t script_set_jetpack(const WalkingOwner *owner, uint32_t lua, uint32_t first)
{
    const bool away = (script_ask(lua, SCRIPT_IS_NIL_VA, first) & 0xFFu) != 0;
    const uint32_t jetpack = owner->movement;
    guest_thiscall(away ? FN_JETPACK_CLOSE : GUEST(const JetpackVtable, GUEST_U32(jetpack))->open, jetpack, 0, NULL);
    return 0;
}

static uint32_t script_get_3d_speed(uint32_t owner_va, uint32_t lua, uint32_t vector_va)
{
    walking_velocity(owner_va, vector_va);
    guest_thiscall(FN_LENGTH_VEC3, vector_va, 0, NULL);
    return script_push_number(lua, (float)guest_pop_st0());
}

static uint32_t script_unlisted(uint32_t owner_va, uint32_t lua, uint32_t first)
{
    const uint32_t hash = script_ask(lua, SCRIPT_TO_HASH_VA, first), args[2] = { lua, hash };
    guest_thiscall(GUEST(const WalkingOwnerVtable, GUEST_U32(owner_va))->method_0x54, owner_va, 2, args);
    return 0;
}

static uint32_t walking_script_set(uint32_t owner_va, uint32_t name, uint32_t lua, uint32_t first, uint32_t handled_va,
                                   uint32_t vector_va, uint32_t scratch_va)
{
    WalkingOwner *owner = GUEST(WalkingOwner, owner_va);
    switch (name) {
    case SCRIPT_UNLISTED:       return script_unlisted(owner_va, lua, first);
    case SCRIPT_SET_MOVE_STATE: return script_set_move_state(owner_va, lua, first, scratch_va);
    case SCRIPT_SET_POS:        return script_set_pos(owner, lua, first, vector_va, scratch_va);
    case SCRIPT_SET_HEADING:    return script_set_heading(owner_va, lua, first, scratch_va);
    case SCRIPT_SET_JETPACK:    return script_set_jetpack(owner, lua, first);
    case SCRIPT_SET_BODY_TWIST:
        owner->turns_bones = (script_ask(lua, SCRIPT_IS_NIL_VA, first) & 0xFFu) == 0;
        return 0;
    default:
        *GUEST(uint8_t, handled_va) = 0;
        return 0;
    }
}

static uint32_t walking_script_call(uint32_t owner_va, const ScriptCallArguments *call, uint32_t vector_va, uint32_t scratch_va)
{
    const WalkingOwner *owner = GUEST(const WalkingOwner, owner_va);
    const uint32_t name = call->name, lua = call->lua, handled = call->handled;
    *GUEST(uint8_t, handled) = 1;
    const uint32_t first = (script_ask(lua, SCRIPT_IS_OBJECT_VA, 1) & 0xFFu) ? 2 : 1;
    switch (name) {
    case SCRIPT_GET_VELOCITY:   return script_get_velocity(owner_va, lua, vector_va);
    case SCRIPT_GET_SPEED:      return script_push_number(lua, owner->ground_speed);
    case SCRIPT_GET_DIST_ABOVE: return script_push_number(lua, owner->height);
    case SCRIPT_GET_3D_SPEED:   return script_get_3d_speed(owner_va, lua, vector_va);
    case SCRIPT_GET_HEADING:
        return script_push_number(lua, (float)x87_mul(owner->heading, gfloat(DEGREES_IN_RADIAN)));
    case SCRIPT_GET_MOVE_STATE:
        script_ask(lua, SCRIPT_PUSH_INTEGER_VA, owner->state);
        return 1;
    case SCRIPT_GET_BODY_TWIST:
        script_ask(lua, SCRIPT_PUSH_BOOLEAN_VA, owner->turns_bones);
        return 1;
    default:
        return walking_script_set(owner_va, name, lua, first, handled, vector_va, scratch_va);
    }
}

/* thiscall (name's CRC, Lua state, bool * handled), ret 0xC, eax; a vec3 and four saved registers below the entry;
 * it runs in a script and changes Lua's stack: movement_owner_writes_decline */
void movement_owner_glue_walking_script_call(void)
{
    const uint32_t entry = g_esp, vector = entry - (uint32_t)sizeof(MoverVector);
    const uint32_t scratch = entry + 4u + (uint32_t)offsetof(ScriptCallArguments, handled);
    g_esp = vector - 16u;
    const uint32_t results = walking_script_call(g_ecx, GUEST(const ScriptCallArguments, entry + 4u), vector, scratch);
    g_esp = entry;
    g_eax = results;
    guest_return(sizeof(ScriptCallArguments));
}

/* 0x00057C10: start two clips of the character, one on each of the first two layers, and set how fast they run.
 * When they are apart by more than a quarter of their length, the second is brought to where the first is. False
 * when a clip did not start, unless that is all right (`anyway`); its speed is then left alone. */
#define FN_CLIP_START        0x0007DDE0u     /* thiscall on the character (LayerClipStart); al: character_clip_start */
#define FN_CLIP_SPEED        0x0007DED0u     /* thiscall on the character (float, layer): set_rec70_10 */
#define FN_CLIP_SHARE        0x0007DF20u     /* thiscall on the character (share, layer) */
#define CLIPS_APART          0x00228ED8u     /* 0.25f */
typedef struct { uint8_t unknown_0x00[0x30]; float length; } PlayedClip;                       /* +0x30 */
typedef struct { uint32_t clip, unknown_0x04; float time; uint8_t unknown_0x0C[0x64]; } PlayedLayer;
_Static_assert(sizeof(PlayedLayer) == 0x70, "PlayedLayer size");
typedef struct { uint32_t unknown_0x00[2], layers; } PlayedModel;                              /* +0x08  PlayedLayer[], or 0 */
typedef struct {
    uint32_t second_clip, mirror_clip[2], blend[2], speed;       /* the first clip is in edx */
    union { uint8_t anyway; float share; } last;                 /* then the first clip's share (kept) */
} TwoClipArguments;
_Static_assert(sizeof(TwoClipArguments) == 0x1C, "TwoClipArguments size");

static bool two_clips_start_one(uint32_t character, uint32_t clip, const TwoClipArguments *arguments, uint32_t layer)
{
    const uint32_t start[7] = { clip, arguments->mirror_clip[layer], layer, arguments->blend[layer], 0, 0, 0 };
    const uint32_t speed[2] = { arguments->speed, layer };
    if (!(guest_thiscall(FN_CLIP_START, character, 7, start) & 0xFFu) && !arguments->last.anyway)
        return false;
    guest_thiscall(FN_CLIP_SPEED, character, 2, speed);
    return true;
}

static double played_share(const PlayedModel *model, uint32_t layer)
{
    if (!model->layers)
        return 0.0;
    const PlayedLayer *played = &GUEST(const PlayedLayer, model->layers)[layer];
    if (!played->clip)
        return gfloat(GAME_FLOAT_1_VA);
    return x87_div(played->time, GUEST(const PlayedClip, played->clip)->length);
}

static bool two_clips_start(const WalkingOwner *owner, uint32_t first_clip, TwoClipArguments *arguments)
{
    const bool first = two_clips_start_one(owner->character, first_clip, arguments, 0);
    const bool second = two_clips_start_one(owner->character, arguments->second_clip, arguments, 1);
    const PlayedModel *model = GUEST(const PlayedModel, GUEST(const WalkingCharacter, owner->character)->model);
    arguments->last.share = (float)played_share(model, 0);
    const uint32_t apart = bits_of_float((float)x87_sub(played_share(model, 1), arguments->last.share));
    guest_call(FN_ABS_F, 0, 0, 1, &apart);
    if (guest_pop_st0() > gfloat(CLIPS_APART)) {
        const uint32_t args[2] = { bits_of_float(arguments->last.share), 1 };
        guest_thiscall(FN_CLIP_SHARE, owner->character, 2, args);
    }
    return first && second;
}

/* thiscall with the first clip in edx, seven arguments, ret 0x1C, al; three saved registers. The clip starts are
 * calls that must not be made twice: movement_owner_writes_decline. */
void movement_owner_glue_two_clips_start(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    const bool started = two_clips_start(GUEST(const WalkingOwner, g_ecx), g_edx, GUEST(TwoClipArguments, entry + 4u));
    g_esp = entry;
    g_eax = started ? 1u : 0u;
    guest_return(sizeof(TwoClipArguments));
}

/* ---- nine states of the walking character's state machine ----
 * The machine's table is at 0x002476F0: first number, last number, a word of flags, the handler. A handler gets the
 * owner in ecx, the message in edx and where its answer goes as the one argument; no caller reads a result (0x00074130
 * and 0x00074A00 look at the answer only). What the states are is read from what they do; the numbers are the game's:
 *     0x14  standing      0x15, 0x17  standing with the upper body in use      0x1E  moving
 *     0xAA  falling, slowly    0xBE  landing    0xE6  the jetpack's start    0xFA, 0xFE  moving, then something else
 * Four messages have the scripts' names Enter, Exit, End (a clip's) and are known by them; the others are named by what
 * is done with them here. */
#define MOVER_ENTER          0x9E7EDF34u     /* "Enter" */
#define MOVER_EXIT           0x37EC8C25u     /* "Exit" */
#define MOVER_STEP           0xC48CFFA4u     /* the one in which a state looks whether it is time to go */
#define MOVER_CLIP_EVENT     0xCEE59BD2u     /* something in a clip was reached: MoverMessage from +0x0C on */
#define MOVER_ASK_LEAVE      0x2C4F6A80u     /* before a change: is it all right? */
#define MOVER_ASK_REPLACE    0x768FCBA6u     /* the same, of the state that comes after */
#define MOVER_UPPER_ENDED    0x976228F7u     /* what the upper body did is over (+0x08: a byte) */
#define MOVER_UPPER_CHANGED  0xD3AF99D1u     /* it began or ended (+0x08: a byte) */
#define CLIP_EVENT_END       0xB2C53B91u     /* "End" */
#define CLIP_EVENT_82A742DC  0x82A742DCu
#define FN_MOVER_SHARED      0x00055CF0u     /* what every state does with the rest: owner, message; (answer) */
#define FN_STATES_GO         0x00074290u     /* thiscall on the machine (owner): change to the state asked for, or go back */
#define FN_STARTS_TO_FALL    0x00050A80u     /* thiscall on the owner; al: walking_start_fall */
#define FN_TWO_CLIPS         0x00057C10u     /* two_clips_start */
#define FN_IDLE_START        0x000536B0u     /* owner, dl = only when it is time; (at once, clip for the second layer or 0) */
#define FN_TURN_IN_PLACE     0x00053540u     /* owner, where a byte goes; al: a clip of turning was started */
#define FN_LOCOMOTION_DRIVE  0x00056DC0u     /* owner, dl = start again; (clip for the second layer, drive that one): locomotion_drive */
#define FN_ARMS_FULL         0x00080740u     /* all thiscall on the character. (); al: linked_flag_2c */
#define FN_CLIP_OF_NAME      0x000809D0u     /* (name, 1): record_table_value */
#define FN_CLIP_FOR_STATE    0x00080E50u     /* () -> IdleClips *: clip_for_state */
#define FN_LAYER_CLIP        0x00052ED0u     /* (layer): record_70_field_4 */
#define FN_PART_CLIPS_A      0x00080A40u     /* (where the lower clip goes, where the upper one goes); al: any */
#define FN_PART_CLIPS_B      0x00080BF0u
#define FN_PART_CLIPS_C      0x00080C90u
#define FN_HOLDER_STOP       0x0009E510u     /* thiscall on the character's +0x138: ability_holder_stop */
#define FN_HOLDER_STAMP      0x0009E0A0u     /* the same; ST0: activity_stamp_get */
#define FN_TARGET_IS_LIVE    0x000A6F50u     /* thiscall on a target; al: target_ref_is_live */
#define FN_HEADING_GAP       0x00057D20u     /* thiscall on the owner; ST0: mover_heading_gap */
#define FN_JETPACK_RUN_OUT   0x000508F0u     /* thiscall on the owner; al: linked_flag_bit9_when_run_out */
#define FN_GOING_ON_END      0x0004ED40u     /* thiscall on the character's +0x2E8 */
#define FN_BLAST_START       0x00052DD0u     /* thiscall on the owner */
#define FN_SINE              0x000D44D0u     /* (angle); ST0 */
#define NO_VELOCITY_VA       0x00278BECu     /* a vector, 0 */
#define JETPACK_KEEPS_HOLDER 0x00249788u     /* a byte: the jetpack does not stop what the hands do */
#define RNG_VA               0x00278A58u
#define FN_RNG_IN_RANGE      0x000D4300u     /* thiscall on the generator (float[2] *); ST0 */
#define BLEND_LOWER          0x00247620u     /* 0.16f */
#define BLEND_UPPER          0x00247624u     /* 0.23f */
#define BLEND_JETPACK        0x0024763Cu     /* 0.09f */
#define TURN_LEAST_STANDING  0x00229E14u     /* 0.0001f */
#define TURN_LEAST_AIMING    0x00229E90u     /* 0.0001f */
#define GAP_STANDING         0x00247AF0u     /* 8 degrees */
#define GAP_MOVING           0x00247C00u     /* 6 degrees */
#define JETPACK_SUPPLY_LEAST 0x00229E34u     /* 1e-6f */
#define GAP_ON_ENTRY         0x3E32B8C3u     /* 10 degrees, whose sine is taken (kept: it is compared with an angle) */
#define CLIP_LANDED          0x30CA43B9u
#define MOVER_BAND_NONE      1000
enum { MOVER_STAND = 0x14, MOVER_STAND_BUSY = 0x15, MOVER_STAND_16 = 0x16, MOVER_STAND_17 = 0x17, MOVER_STAND_18 = 0x18,
       MOVER_MOVE = 0x1E, MOVER_START_MOVE = 0x20, MOVER_START_MOVE_BUSY = 0x21, MOVER_TARGET_NEXT = 0xFB };
enum { HOLDER_KIND_3 = 3 };

typedef struct {
    uint32_t vtable, kind;       /* +0x00, +0x04 */
    union { uint8_t flag; uint32_t state; } about;                                         /* +0x08  Enter: the state before */
    uint32_t layer;              /* +0x0C  from here on: a clip's event */
    uint32_t event;              /* +0x10 */
    uint8_t  unknown_0x14[8];
    uint32_t unknown_0x1C;       /* +0x1C  not 0: never looked at */
    uint8_t  unknown_0x20[0x0C];
    uint32_t model;              /* +0x2C  whose clip it is */
} MoverMessage;
_Static_assert(offsetof(MoverMessage, event) == 0x10, "MoverMessage layout");
_Static_assert(offsetof(MoverMessage, unknown_0x1C) == 0x1C, "MoverMessage layout");
_Static_assert(offsetof(MoverMessage, model) == 0x2C, "MoverMessage layout");
typedef struct { uint8_t leave, replace; } MoverAnswer;

/* WalkingOwner again, with what the states use past its named fields */
typedef struct {
    uint32_t vtable;             /* +0x000  StatedMoverVtable */
    uint8_t  unknown_0x004[0x10];
    float    turn_rate;          /* +0x014 */
    uint8_t  unknown_0x018[8];
    float    height;             /* +0x020 */
    uint8_t  unknown_0x024[0x0C];
    uint8_t  states[0x1C];       /* +0x030 */
    uint32_t flags_obj;          /* +0x04C  MoverFlags *, or 0 */
    uint8_t  unknown_0x050[0x1C];
    uint32_t character;          /* +0x06C  StatedCharacter * */
    uint8_t  unknown_0x070[0x18];
    uint32_t jetpack;            /* +0x088  StatedJetpackVtable * at its start */
    uint8_t  unknown_0x08C[0x11C];
    uint32_t unknown_0x1A8;      /* +0x1A8  0 after the jetpack's start */
    uint8_t  unknown_0x1AC[0x0C];
    float    idle_until;         /* +0x1B8  on the world's clock */
    int32_t  band;               /* +0x1BC  locomotion_drive's, 1000 = none */
    uint8_t  unknown_0x1C0[0xCE];
    uint8_t  is_held;            /* +0x28E  by two clips of its own */
    uint8_t  unknown_0x28F;
    uint8_t  band_set;           /* +0x290 */
    uint8_t  unknown_0x291[0x0F];
    float    speed;              /* +0x2A0  smoothed */
} StatedMover;
_Static_assert(offsetof(StatedMover, turn_rate) == 0x14, "StatedMover layout");
_Static_assert(offsetof(StatedMover, states) == 0x30, "StatedMover layout");
_Static_assert(offsetof(StatedMover, flags_obj) == 0x4C, "StatedMover layout");
_Static_assert(offsetof(StatedMover, character) == 0x6C, "StatedMover layout");
_Static_assert(offsetof(StatedMover, jetpack) == 0x88, "StatedMover layout");
_Static_assert(offsetof(StatedMover, unknown_0x1A8) == 0x1A8, "StatedMover layout");
_Static_assert(offsetof(StatedMover, band) == 0x1BC, "StatedMover layout");
_Static_assert(offsetof(StatedMover, is_held) == 0x28E, "StatedMover layout");
_Static_assert(offsetof(StatedMover, band_set) == 0x290, "StatedMover layout");
_Static_assert(offsetof(StatedMover, speed) == 0x2A0, "StatedMover layout");
typedef struct { uint8_t unknown_0x00[0x20]; uint32_t set_velocity; } StatedMoverVtable;      /* +0x20  (vec3) */
typedef struct { uint8_t unknown_0x00[8]; uint32_t flags; } MoverFlags;                        /* +0x08 */
typedef struct {
    uint8_t  unknown_0x00[0x94];
    uint32_t is_out;             /* +0x94  (); al */
    uint32_t is_starting;        /* +0x98  (); al */
    uint32_t open;               /* +0x9C  () */
    uint8_t  unknown_0xA0[8];
    uint32_t supply;             /* +0xA8  (); ST0 */
} StatedJetpackVtable;
_Static_assert(offsetof(StatedJetpackVtable, supply) == 0xA8, "StatedJetpackVtable layout");
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t is_away; } StatedBodyVtable;            /* +0x48  (); al */
typedef struct {
    uint8_t  unknown_0x000[0x1C];
    uint32_t type;               /* +0x01C  StatedMoverType * */
    uint8_t  unknown_0x020[8];
    uint32_t model;              /* +0x028  StatedModel * */
    uint8_t  unknown_0x02C[0x90];
    uint32_t body;               /* +0x0BC  an interface: StatedBodyVtable */
    uint8_t  unknown_0x0C0[0x78];
    uint32_t holder;             /* +0x138  StatedHolder * */
    uint8_t  unknown_0x13C[0x1AC];
    uint32_t going_on;           /* +0x2E8 */
    uint32_t mirror;             /* +0x2EC  StatedCharacter * */
    uint8_t  unknown_0x2F0[0x0C];
    uint32_t is_mirrored;        /* +0x2FC */
    uint8_t  unknown_0x300[0x5C];
    uint32_t unknown_0x35C;      /* +0x35C */
} StatedCharacter;
_Static_assert(offsetof(StatedCharacter, body) == 0xBC, "StatedCharacter layout");
_Static_assert(offsetof(StatedCharacter, holder) == 0x138, "StatedCharacter layout");
_Static_assert(offsetof(StatedCharacter, mirror) == 0x2EC, "StatedCharacter layout");
_Static_assert(offsetof(StatedCharacter, unknown_0x35C) == 0x35C, "StatedCharacter layout");
typedef struct {
    uint8_t  unknown_0x000[0x58];
    uint32_t held;               /* +0x058 */
    uint8_t  unknown_0x05C[0xAC];
    uint8_t  target[0x28];       /* +0x108 */
    uint8_t  other_target[0x8C]; /* +0x130 */
    uint32_t kind;               /* +0x1BC */
} StatedHolder;
_Static_assert(offsetof(StatedHolder, target) == 0x108, "StatedHolder layout");
_Static_assert(offsetof(StatedHolder, other_target) == 0x130, "StatedHolder layout");
_Static_assert(offsetof(StatedHolder, kind) == 0x1BC, "StatedHolder layout");
typedef struct {
    uint8_t  unknown_0x000[0x1E4];
    float    landed_height;      /* +0x1E4 */
    uint8_t  unknown_0x1E8[0x30];
    float    busy_time;          /* +0x218  how long after its last use the upper body counts as busy */
    uint8_t  unknown_0x21C[0x0C];
    float    landed_height_too;  /* +0x228 */
    uint8_t  unknown_0x22C[0xB4];
    float    idle_wait[2];       /* +0x2E0  between two idle clips, least and most */
    uint8_t  unknown_0x2E8[0x14];
    float    walk_speed;         /* +0x2FC  the slowest band's */
    uint8_t  unknown_0x300[0x48];
    float    walk_margin;        /* +0x348 */
} StatedMoverType;
_Static_assert(offsetof(StatedMoverType, busy_time) == 0x218, "StatedMoverType layout");
_Static_assert(offsetof(StatedMoverType, landed_height_too) == 0x228, "StatedMoverType layout");
_Static_assert(offsetof(StatedMoverType, idle_wait) == 0x2E0, "StatedMoverType layout");
_Static_assert(offsetof(StatedMoverType, walk_speed) == 0x2FC, "StatedMoverType layout");
_Static_assert(offsetof(StatedMoverType, walk_margin) == 0x348, "StatedMoverType layout");
typedef struct { uint32_t clip, name; uint8_t unknown_0x08[0x68]; } StatedLayer;
_Static_assert(sizeof(StatedLayer) == 0x70, "StatedLayer size");
typedef struct { uint32_t unknown_0x00[2], layers; } StatedModel;                              /* +0x08  StatedLayer[], or 0 */
typedef struct { uint32_t count, lower, upper; } IdleClips;                                    /* the first of its pairs */
typedef struct { uint32_t lower, upper; } PartClips;

static const StatedCharacter *mover_character(const StatedMover *m) { return GUEST(const StatedCharacter, m->character); }
static const StatedMoverType *mover_type(const StatedMover *m) { return GUEST(const StatedMoverType, mover_character(m)->type); }
static bool mover_ask(uint32_t routine, uint32_t self) { return (guest_thiscall(routine, self, 0, NULL) & 0xFFu) != 0; }

static void mover_answer(uint32_t answer_va)
{
    MoverAnswer *answer = GUEST(MoverAnswer, answer_va);
    answer->leave = 1;
    answer->replace = 1;
}

static void mover_shared(uint32_t owner_va, uint32_t message_va, uint32_t answer)
{
    guest_call(FN_MOVER_SHARED, owner_va, message_va, 1, &answer);
}

static void mover_state_ask(uint32_t owner_va, uint32_t state)
{
    const uint32_t args[3] = { owner_va, state, SCRIPT_NO_FUNCTION };
    guest_thiscall(FN_STATES_ASK, walking_field(owner_va, offsetof(StatedMover, states)), 3, args);
}

static void mover_states_go(uint32_t owner_va)
{
    guest_thiscall(FN_STATES_GO, walking_field(owner_va, offsetof(StatedMover, states)), 1, &owner_va);
}

/* of the register that says `when_due` / `again` the original sets the low byte only, and only that is read */
static void mover_idle_start(uint32_t owner_va, bool when_due, uint32_t at_once, uint32_t upper_clip)
{
    const uint32_t args[2] = { at_once, upper_clip };
    guest_call(FN_IDLE_START, owner_va, when_due, 2, args);
}

static void mover_locomotion(uint32_t owner_va, bool again, uint32_t upper_clip)
{
    const uint32_t args[2] = { upper_clip, 1 };
    guest_call(FN_LOCOMOTION_DRIVE, owner_va, again, 2, args);
}

/* two_clips_start with each layer's clip mirrored by the other's, at normal speed */
static void mover_clips(uint32_t owner_va, PartClips clips, float blend_lower, float blend_upper)
{
    const uint32_t args[7] = { clips.upper, clips.lower, clips.upper, bits_of_float(blend_lower), bits_of_float(blend_upper),
                               bits_of_float(1.0f), 0 };
    guest_call(FN_TWO_CLIPS, owner_va, clips.lower, 7, args);
}

static bool mover_part_clips(uint32_t routine, const StatedMover *m, uint32_t lower_va, uint32_t upper_va)
{
    const uint32_t args[2] = { lower_va, upper_va };
    return (guest_thiscall(routine, m->character, 2, args) & 0xFFu) != 0;
}

static double mover_abs(float value)
{
    const uint32_t bits = bits_of_float(value);
    guest_call(FN_ABS_F, 0, 0, 1, &bits);
    return guest_pop_st0();
}

static double mover_heading_gap_of(uint32_t owner_va)
{
    guest_thiscall(FN_HEADING_GAP, owner_va, 0, NULL);
    return guest_pop_st0();
}

/* the end of a clip on that layer of the model he is shown by? */
static bool mover_clip_event(const StatedMover *m, const MoverMessage *message, uint32_t layer)
{
    const StatedCharacter *c = mover_character(m);
    if (c->is_mirrored)
        c = GUEST(const StatedCharacter, c->mirror);
    return message->model == c->model && message->layer == layer && !message->unknown_0x1C;
}

static bool mover_clip_ended(const StatedMover *m, const MoverMessage *message, uint32_t layer)
{
    return mover_clip_event(m, message, layer) && message->event == CLIP_EVENT_END;
}

/* moving faster than a standing character may (standing), or turning */
static bool mover_starts_to_move(const StatedMover *m, const StatedMoverType *type)
{
    return x87_add(type->walk_margin, type->walk_speed) < m->speed || mover_abs(m->turn_rate) > gfloat(TURN_LEAST_STANDING);
}

/* 0x000537E0: state 0x14, standing. Entered, it starts the idle clips of what he holds (or the two of being held),
 * sets when the next may come, and stops him. While it lasts: falling, moving or turning ends it; turned by
 * enough from where he should face, a clip of turning is started; an idle clip that ended or is gone is followed
 * by the next. */
typedef struct { uint32_t blend_upper, blend_lower; float wait[2]; } StandFrame;               /* 0x10 below */

static PartClips stand_idle_clips(StatedMover *m, const StatedMoverType *type, uint32_t frame_va, float *slot)
{
    StandFrame *f = GUEST(StandFrame, frame_va);
    const uint32_t range = walking_field(frame_va, offsetof(StandFrame, wait));
    const IdleClips *idle = GUEST(const IdleClips, guest_thiscall(FN_CLIP_FOR_STATE, m->character, 0, NULL));
    PartClips clips;
    *slot = engine()->clock;
    f->wait[0] = type->idle_wait[0];
    f->wait[1] = type->idle_wait[1];
    guest_thiscall(FN_RNG_IN_RANGE, RNG_VA, 1, &range);
    m->idle_until = (float)x87_add(guest_pop_st0(), *slot);
    const uint32_t upper = idle->upper;
    clips.lower = guest_thiscall(FN_CLIP_OF_NAME, m->character, 2, (const uint32_t[2]){ idle->lower, 1 });
    clips.upper = guest_thiscall(FN_CLIP_OF_NAME, m->character, 2, (const uint32_t[2]){ upper, 1 });
    return clips;
}

static void stand_enter(uint32_t owner_va, uint32_t frame_va, float *slot)
{
    StatedMover *m = GUEST(StatedMover, owner_va);
    StandFrame *f = GUEST(StandFrame, frame_va);
    const uint32_t stop = NO_VELOCITY_VA;
    PartClips clips = { 0x8506ACDDu, 0x7AE6BAABu };
    f->blend_lower = gu32(BLEND_LOWER);
    f->blend_upper = gu32(BLEND_UPPER);
    if (!m->is_held)
        clips = stand_idle_clips(m, mover_type(m), frame_va, slot);
    mover_clips(owner_va, clips, gfloat(walking_field(frame_va, offsetof(StandFrame, blend_lower))),
                gfloat(walking_field(frame_va, offsetof(StandFrame, blend_upper))));
    guest_thiscall(GUEST(const StatedMoverVtable, m->vtable)->set_velocity, owner_va, 1, &stop);
}

static void stand_step(uint32_t owner_va, const StatedMoverType *type, uint32_t slot_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    const uint32_t layer = 0;
    if (mover_ask(FN_STARTS_TO_FALL, owner_va))
        return;
    if (mover_starts_to_move(m, type)) {
        mover_states_go(owner_va);
        return;
    }
    *GUEST(uint8_t, slot_va) = 0;
    if (guest_call(FN_TURN_IN_PLACE, owner_va, slot_va, 0, NULL) & 0xFFu)
        return;
    if (*GUEST(const uint8_t, slot_va) || !guest_thiscall(FN_LAYER_CLIP, m->character, 1, &layer))
        mover_idle_start(owner_va, false, 0, 0);
}

static void mover_state_14_message(uint32_t owner_va, uint32_t message_va, uint32_t slot_va, uint32_t frame_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    const MoverMessage *message = GUEST(const MoverMessage, message_va);
    const StatedMoverType *type = mover_type(m);

    switch (message->kind) {
    case MOVER_UPPER_ENDED:
        mover_idle_start(owner_va, false, 1, 0);
        break;
    case MOVER_ASK_REPLACE:
        mover_answer(gu32(slot_va));
        break;
    case MOVER_ENTER:
        stand_enter(owner_va, frame_va, GUEST(float, slot_va));
        break;
    case MOVER_CLIP_EVENT:
        if (mover_clip_ended(m, message, 0))
            mover_idle_start(owner_va, false, 0, 0);
        else if (mover_clip_event(m, message, 0) && message->event == CLIP_EVENT_82A742DC)
            mover_idle_start(owner_va, true, 0, 0);
        break;
    case MOVER_STEP:
        stand_step(owner_va, type, slot_va);
        break;
    default:
        mover_shared(owner_va, message_va, gu32(slot_va));
        break;
    }
}

/* All nine: the owner in ecx, the message in edx, one argument, ret 4, no result. They start clips and change states:
 * movement_owner_writes_decline. This one: 0x10 bytes of locals and two saved registers. */
void movement_owner_glue_mover_state_14_message(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(StandFrame);
    g_esp = frame - 8u;
    mover_state_14_message(g_ecx, g_edx, entry + 4u, frame);
    g_esp = entry;
    guest_return(4);
}

/* 0x00053A00: state 0x15, standing while the upper body is in use, with the clips for that. When there are none,
 * and when they or the use end, state 0x17 follows. */
static void stand_busy_enter(uint32_t owner_va, const MoverMessage *message, uint32_t slot_va, uint32_t lower_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    GUEST(StatedCharacter, m->character)->unknown_0x35C = 0;
    if (message->about.state == MOVER_START_MOVE_BUSY)
        return;
    if (!mover_part_clips(FN_PART_CLIPS_A, m, lower_va, slot_va)) {
        mover_state_ask(owner_va, MOVER_STAND_17);
        return;
    }
    mover_clips(owner_va, (PartClips){ gu32(lower_va), gu32(slot_va) }, gfloat(BLEND_LOWER), gfloat(BLEND_UPPER));
}

static void stand_busy_step(uint32_t owner_va, const StatedMoverType *type)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    const uint32_t holder = mover_character(m)->holder, layer = 1;
    if (mover_ask(FN_STARTS_TO_FALL, owner_va)) {
        guest_thiscall(FN_HOLDER_STOP, holder, 0, NULL);
        return;
    }
    if (mover_starts_to_move(m, type))
        mover_state_ask(owner_va, MOVER_START_MOVE_BUSY);
    else if (mover_heading_gap_of(owner_va) < gfloat(GAP_STANDING) && !guest_thiscall(FN_LAYER_CLIP, m->character, 1, &layer))
        mover_state_ask(owner_va, MOVER_STAND_17);
}

static void mover_state_15_message(uint32_t owner_va, uint32_t message_va, uint32_t slot_va, uint32_t lower_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    const MoverMessage *message = GUEST(const MoverMessage, message_va);
    const StatedMoverType *type = mover_type(m);

    switch (message->kind) {
    case MOVER_UPPER_ENDED:
        mover_idle_start(owner_va, false, 1, 0);
        mover_state_ask(owner_va, MOVER_STAND_17);
        break;
    case MOVER_ASK_LEAVE:
        if (GUEST(const StatedHolder, mover_character(m)->holder)->held)
            mover_answer(gu32(slot_va));
        break;
    case MOVER_ASK_REPLACE:
        mover_answer(gu32(slot_va));
        break;
    case MOVER_ENTER:
        stand_busy_enter(owner_va, message, slot_va, lower_va);
        break;
    case MOVER_CLIP_EVENT:
        if (mover_clip_ended(m, message, 1))
            mover_state_ask(owner_va, MOVER_STAND_17);
        break;
    case MOVER_STEP:
        stand_busy_step(owner_va, type);
        break;
    default:
        mover_shared(owner_va, message_va, gu32(slot_va));
        break;
    }
}

/* one word of locals, two saved registers */
void movement_owner_glue_mover_state_15_message(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    mover_state_15_message(g_ecx, g_edx, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x00053BF0: state 0x17, standing after the upper body was in use. In use again: state 0x16. Not used for the type's
 * time: state 0x18 where there are clips for it, else back to 0x14. */
typedef struct { uint32_t first, second; } AfterUseFrame;                                      /* 8 below */

/* which of the two words is the lower clip's differs between the two places that ask (kept) */
static void after_use_ended(uint32_t owner_va, uint32_t slot_va, uint32_t frame_va)
{
    const uint32_t lower_va = walking_field(frame_va, offsetof(AfterUseFrame, first));
    if (mover_part_clips(FN_PART_CLIPS_B, GUEST(const StatedMover, owner_va), lower_va, slot_va))
        mover_clips(owner_va, (PartClips){ gu32(lower_va), gu32(slot_va) }, 0.0f, 0.0f);
    else
        mover_idle_start(owner_va, false, 1, 0);
}

static void after_use_stay(uint32_t owner_va, uint32_t slot_va, uint32_t frame_va)
{
    const uint32_t lower_va = walking_field(frame_va, offsetof(AfterUseFrame, second));
    const uint32_t upper_va = walking_field(frame_va, offsetof(AfterUseFrame, first));
    if (mover_part_clips(FN_PART_CLIPS_B, GUEST(const StatedMover, owner_va), lower_va, upper_va))
        mover_clips(owner_va, (PartClips){ gu32(lower_va), gu32(upper_va) }, gfloat(BLEND_LOWER), gfloat(BLEND_UPPER));
    else if (!(guest_call(FN_TURN_IN_PLACE, owner_va, slot_va, 0, NULL) & 0xFFu))
        mover_idle_start(owner_va, false, 0, gu32(upper_va));
}

static void after_use_step(uint32_t owner_va, const StatedMoverType *type, uint32_t slot_va, uint32_t frame_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    uint32_t holder = mover_character(m)->holder;
    if (mover_ask(FN_STARTS_TO_FALL, owner_va)) {
        guest_thiscall(FN_HOLDER_STOP, holder, 0, NULL);
        return;
    }
    holder = mover_character(m)->holder;
    if (mover_ask(FN_UPPER_BODY_ACTIVE, holder)) {
        mover_state_ask(owner_va, MOVER_STAND_16);
        return;
    }
    *GUEST(float, slot_va) = engine()->clock;
    guest_thiscall(FN_HOLDER_STAMP, holder, 0, NULL);
    if (x87_sub(gfloat(slot_va), guest_pop_st0()) > type->busy_time) {
        const uint32_t lower_va = walking_field(frame_va, offsetof(AfterUseFrame, second));
        mover_state_ask(owner_va, mover_part_clips(FN_PART_CLIPS_B, m, lower_va, slot_va) ? MOVER_STAND_18 : MOVER_STAND);
    } else if (mover_starts_to_move(m, type)) {
        mover_state_ask(owner_va, MOVER_START_MOVE);
    } else {
        after_use_stay(owner_va, slot_va, frame_va);
    }
}

static void mover_state_17_message(uint32_t owner_va, uint32_t message_va, uint32_t slot_va, uint32_t frame_va)
{
    const MoverMessage *message = GUEST(const MoverMessage, message_va);
    const StatedMoverType *type = mover_type(GUEST(const StatedMover, owner_va));

    switch (message->kind) {
    case MOVER_ENTER:
        break;
    case MOVER_ASK_REPLACE:
        mover_answer(gu32(slot_va));
        break;
    case MOVER_UPPER_ENDED:
        if (message->about.flag)
            mover_idle_start(owner_va, false, 1, 0);
        else
            after_use_ended(owner_va, slot_va, frame_va);
        break;
    case MOVER_UPPER_CHANGED:
        if (message->about.flag)
            mover_state_ask(owner_va, MOVER_STAND_16);
        break;
    case MOVER_STEP:
        after_use_step(owner_va, type, slot_va, frame_va);
        break;
    default:
        mover_shared(owner_va, message_va, gu32(slot_va));
        break;
    }
}

/* two words of locals, two saved registers; the step saves one more */
void movement_owner_glue_mover_state_17_message(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(AfterUseFrame);
    g_esp = frame - 8u;
    mover_state_17_message(g_ecx, g_edx, entry + 4u, frame);
    g_esp = entry;
    guest_return(4);
}

/* 0x00057220: state 0x1E, moving: locomotion_drive every step, until he is as slow as one who stands. */
static void mover_state_1e_message(uint32_t owner_va, uint32_t message_va, uint32_t answer)
{
    StatedMover *m = GUEST(StatedMover, owner_va);
    const StatedMoverType *type = mover_type(m);

    switch (GUEST(const MoverMessage, message_va)->kind) {
    case MOVER_UPPER_ENDED:
        mover_locomotion(owner_va, true, 0);
        break;
    case MOVER_ASK_REPLACE:
        mover_answer(answer);
        break;
    case MOVER_ENTER:
        m->band = MOVER_BAND_NONE;
        m->band_set = 0;
        break;
    case MOVER_UPPER_CHANGED:
        mover_locomotion(owner_va, false, 0);
        break;
    case MOVER_STEP:
        mover_locomotion(owner_va, false, 0);
        if (!mover_ask(FN_STARTS_TO_FALL, owner_va) && m->speed < type->walk_speed)
            mover_states_go(owner_va);
        break;
    default:
        mover_shared(owner_va, message_va, answer);
        break;
    }
}

/* two saved registers */
void movement_owner_glue_mover_state_1e_message(void)
{
    const uint32_t entry = g_esp, answer = guest_arg(0);
    g_esp = entry - 8u;
    mover_state_1e_message(g_ecx, g_edx, answer);
    g_esp = entry;
    guest_return(4);
}

/* 0x000549A0: state 0xE6, the jetpack is taken out. Entered, it is told to open and the clips for it start; what the
 * hands do is stopped unless the game's switch keeps it. The state may not be left while the jetpack cannot run. */
static bool jetpack_may_leave(const StatedMover *m)
{
    const uint32_t flags = m->flags_obj ? GUEST(const MoverFlags, m->flags_obj)->flags : 0;
    if (flags & 2u)
        return false;
    const uint32_t body = walking_field(m->character, offsetof(StatedCharacter, body));
    if (mover_ask(GUEST(const StatedBodyVtable, gu32(body))->is_away, body))
        return false;
    guest_thiscall(GUEST(const StatedJetpackVtable, gu32(m->jetpack))->supply, m->jetpack, 0, NULL);
    return guest_pop_st0() > gfloat(JETPACK_SUPPLY_LEAST);
}

static void jetpack_start_enter(uint32_t owner_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    guest_thiscall(GUEST(const StatedJetpackVtable, gu32(m->jetpack))->open, m->jetpack, 0, NULL);
    const PartClips clips = mover_ask(FN_ARMS_FULL, m->character) ? (PartClips){ 0x5A571652u, 0xC6167482u }
                                                                  : (PartClips){ 0xA653FE1Bu, 0x3A129CCBu };
    const uint32_t args[7] = { clips.upper, 0x69B2FF85u, 0, bits_of_float(0.2f), gu32(BLEND_JETPACK), bits_of_float(1.0f), 0 };
    guest_call(FN_TWO_CLIPS, owner_va, clips.lower, 7, args);
    guest_thiscall(FN_GOING_ON_END, walking_field(m->character, offsetof(StatedCharacter, going_on)), 0, NULL);
    if (!*GUEST(const uint8_t, JETPACK_KEEPS_HOLDER))
        guest_thiscall(FN_HOLDER_STOP, mover_character(m)->holder, 0, NULL);
}

static void mover_state_e6_message(uint32_t owner_va, uint32_t message_va, uint32_t answer)
{
    StatedMover *m = GUEST(StatedMover, owner_va);

    switch (GUEST(const MoverMessage, message_va)->kind) {
    case MOVER_ASK_LEAVE:
        if (!mover_ask(FN_JETPACK_RUN_OUT, owner_va))
            GUEST(MoverAnswer, answer)->leave = 0;
        else if (jetpack_may_leave(m))
            GUEST(MoverAnswer, answer)->leave = 1;
        break;
    case MOVER_EXIT:
        m->unknown_0x1A8 = 0;
        break;
    case MOVER_ENTER:
        jetpack_start_enter(owner_va);
        break;
    case MOVER_STEP:
        if (!mover_ask(GUEST(const StatedJetpackVtable, gu32(m->jetpack))->is_starting, m->jetpack))
            mover_states_go(owner_va);
        break;
    default:
        mover_shared(owner_va, message_va, answer);
        break;
    }
}

/* one saved register */
void movement_owner_glue_mover_state_e6_message(void)
{
    const uint32_t entry = g_esp, answer = guest_arg(0);
    g_esp = entry - 4u;
    mover_state_e6_message(g_ecx, g_edx, answer);
    g_esp = entry;
    guest_return(4);
}

/* 0x00055050: state 0xAA, falling slowly, with other clips when the jetpack is out. Near the ground it is over; when
 * the clip ends first, state 0xB4 follows. */
static PartClips falling_clips(const StatedMover *m)
{
    const bool jetpack = mover_ask(GUEST(const StatedJetpackVtable, gu32(m->jetpack))->is_out, m->jetpack);
    const bool arms_full = mover_ask(FN_ARMS_FULL, m->character);
    if (jetpack)
        return arms_full ? (PartClips){ 0x5A571652u, 0xC6167482u } : (PartClips){ 0xA653FE1Bu, 0x3A129CCBu };
    return arms_full ? (PartClips){ 0xA1ACAE11u, 0x3DEDCCC1u } : (PartClips){ 0xB778CD13u, 0x2B39AFC3u };
}

static void mover_state_aa_message(uint32_t owner_va, uint32_t message_va, uint32_t answer)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    const MoverMessage *message = GUEST(const MoverMessage, message_va);
    const StatedMoverType *type = mover_type(m);
    const PartClips clips = falling_clips(m);

    switch (message->kind) {
    case MOVER_ENTER:
        mover_clips(owner_va, clips, 0.04f, 0.08f);
        if (!*GUEST(const uint8_t, JETPACK_KEEPS_HOLDER))
            guest_thiscall(FN_HOLDER_STOP, mover_character(m)->holder, 0, NULL);
        break;
    case MOVER_STEP:
        mover_clips(owner_va, clips, 0.04f, 0.08f);
        if (m->height < type->landed_height || m->height < type->landed_height_too)
            mover_states_go(owner_va);
        break;
    case MOVER_CLIP_EVENT:
        if (mover_clip_ended(m, message, 0))
            mover_state_ask(owner_va, FALL_FAST);
        break;
    default:
        mover_shared(owner_va, message_va, answer);
        break;
    }
}

/* three saved registers */
void movement_owner_glue_mover_state_aa_message(void)
{
    const uint32_t entry = g_esp, answer = guest_arg(0);
    g_esp = entry - 12u;
    mover_state_aa_message(g_ecx, g_edx, answer);
    g_esp = entry;
    guest_return(4);
}

/* 0x000551D0: state 0xBE, landing: clips by whether he moves, and the blast under the jetpack if it is wanted. It is
 * over when the clip ends, or in one of the clips as soon as he moves. */
static void landing_enter(uint32_t owner_va, const StatedMover *m, const StatedMoverType *type)
{
    PartClips clips;
    if (m->speed < type->walk_speed)
        clips = mover_ask(FN_ARMS_FULL, m->character) ? (PartClips){ 0xF79BF5B9u, 0x6BDA9769u }
                                                      : (PartClips){ 0x9264B87Fu, 0x0E25DAAFu };
    else
        clips = mover_ask(FN_ARMS_FULL, m->character) ? (PartClips){ 0xF56E62D2u, 0x692F0002u }
                                                      : (PartClips){ 0x3B80B012u, 0xA7C1D2C2u };
    mover_clips(owner_va, clips, 0.04f, 0.2f);
    guest_thiscall(FN_BLAST_START, owner_va, 0, NULL);
}

static bool landing_may_move(const StatedMover *m, const StatedMoverType *type)
{
    const uint32_t layers = GUEST(const StatedModel, mover_character(m)->model)->layers;
    if (!layers || !GUEST(const StatedLayer, layers)->clip || GUEST(const StatedLayer, layers)->name != CLIP_LANDED)
        return false;
    return m->speed > type->walk_speed;
}

static void mover_state_be_message(uint32_t owner_va, uint32_t message_va, uint32_t answer)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    const MoverMessage *message = GUEST(const MoverMessage, message_va);
    const StatedMoverType *type = mover_type(m);

    switch (message->kind) {
    case MOVER_ENTER:
        landing_enter(owner_va, m, type);
        break;
    case MOVER_STEP:
        if (landing_may_move(m, type))
            mover_states_go(owner_va);
        break;
    case MOVER_CLIP_EVENT:
        if (mover_clip_ended(m, message, 0))
            mover_states_go(owner_va);
        break;
    default:
        mover_shared(owner_va, message_va, answer);
        break;
    }
}

/* two saved registers */
void movement_owner_glue_mover_state_be_message(void)
{
    const uint32_t entry = g_esp, answer = guest_arg(0);
    g_esp = entry - 8u;
    mover_state_be_message(g_ecx, g_edx, answer);
    g_esp = entry;
    guest_return(4);
}

/* 0x000553F0: state 0xFA: the legs move while the upper body plays the clip of what he does to a target. Without a
 * live target it is over (state 0x20); once he faces it and that clip is not playing, state 0xFB follows when the
 * holder's kind is 3, else 0x20. */
typedef struct { float sine; uint32_t upper, lower; } TargetFrame;                             /* 0xC below */

static bool target_clips(const StatedMover *m, uint32_t frame_va)
{
    return mover_part_clips(FN_PART_CLIPS_A, m, walking_field(frame_va, offsetof(TargetFrame, lower)),
                            walking_field(frame_va, offsetof(TargetFrame, upper)));
}

static void target_enter(uint32_t owner_va, float *slot, uint32_t frame_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    TargetFrame *f = GUEST(TargetFrame, frame_va);
    const uint32_t angle = GAP_ON_ENTRY;
    GUEST(StatedCharacter, m->character)->unknown_0x35C = 0;
    if (!target_clips(m, frame_va))
        return;
    *slot = (float)mover_heading_gap_of(owner_va);
    guest_call(FN_SINE, 0, 0, 1, &angle);
    f->sine = (float)guest_pop_st0();
    if (!(mover_abs(*slot) > f->sine))
        mover_locomotion(owner_va, false, f->upper);
}

static uint32_t target_upper_playing(const StatedMover *m)
{
    const uint32_t layers = GUEST(const StatedModel, mover_character(m)->model)->layers;
    return layers && GUEST(const StatedLayer, layers)[1].clip ? GUEST(const StatedLayer, layers)[1].name : 0;
}

static bool target_is_live(uint32_t holder)
{
    const uint32_t first = walking_field(holder, offsetof(StatedHolder, target));
    return mover_ask(FN_TARGET_IS_LIVE,
                     mover_ask(FN_TARGET_IS_LIVE, first) ? first : walking_field(holder, offsetof(StatedHolder, other_target)));
}

static void target_step(uint32_t owner_va, float *slot, uint32_t frame_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    const TargetFrame *f = GUEST(const TargetFrame, frame_va);
    const uint32_t holder = mover_character(m)->holder;
    uint32_t next = MOVER_START_MOVE;
    if (target_is_live(holder)) {
        target_clips(m, frame_va);
        *slot = (float)mover_heading_gap_of(owner_va);
        const uint32_t playing = target_upper_playing(m);
        const bool faces = mover_abs(*slot) < gfloat(GAP_MOVING);
        if (!faces || (playing && playing == f->upper)) {
            mover_locomotion(owner_va, false, f->upper);
            return;
        }
        if (GUEST(const StatedHolder, holder)->kind == HOLDER_KIND_3)
            next = MOVER_TARGET_NEXT;
    }
    mover_state_ask(owner_va, next);
    mover_states_go(owner_va);
}

static void mover_state_fa_message(uint32_t owner_va, uint32_t message_va, uint32_t slot_va, uint32_t frame_va)
{
    switch (GUEST(const MoverMessage, message_va)->kind) {
    case MOVER_EXIT:
        break;
    case MOVER_ASK_REPLACE:
        mover_answer(gu32(slot_va));
        break;
    case MOVER_ENTER:
        target_enter(owner_va, GUEST(float, slot_va), frame_va);
        break;
    case MOVER_STEP:
        target_step(owner_va, GUEST(float, slot_va), frame_va);
        break;
    default:
        mover_shared(owner_va, message_va, gu32(slot_va));
        break;
    }
}

/* three words of locals, one saved register; the step saves two more */
void movement_owner_glue_mover_state_fa_message(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(TargetFrame);
    g_esp = frame - 4u;
    mover_state_fa_message(g_ecx, g_edx, entry + 4u, frame);
    g_esp = entry;
    guest_return(4);
}

/* 0x00055B50: state 0xFE: moves on while the upper body's clip of the third kind plays, or stands with it when he is
 * slow and does not turn. When that clip is over or was never there, state 0x1E follows. */
static void upper_clip_step(uint32_t owner_va, uint32_t slot_va, uint32_t lower_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    if (mover_ask(FN_STARTS_TO_FALL, owner_va))
        return;
    mover_part_clips(FN_PART_CLIPS_C, m, lower_va, slot_va);
    if (!target_upper_playing(m)) {
        mover_state_ask(owner_va, MOVER_MOVE);
        return;
    }
    if (m->speed < mover_type(m)->walk_speed && mover_abs(m->turn_rate) < gfloat(TURN_LEAST_AIMING))
        mover_clips(owner_va, (PartClips){ gu32(lower_va), gu32(slot_va) }, gfloat(BLEND_LOWER), gfloat(BLEND_UPPER));
    else
        mover_locomotion(owner_va, false, gu32(slot_va));
}

static void mover_state_fe_message(uint32_t owner_va, uint32_t message_va, uint32_t slot_va, uint32_t lower_va)
{
    const StatedMover *m = GUEST(const StatedMover, owner_va);
    const MoverMessage *message = GUEST(const MoverMessage, message_va);

    switch (message->kind) {
    case MOVER_EXIT:
        break;
    case MOVER_ASK_REPLACE:
        mover_answer(gu32(slot_va));
        break;
    case MOVER_ENTER:
        if (mover_part_clips(FN_PART_CLIPS_C, m, lower_va, slot_va)) {
            mover_locomotion(owner_va, false, gu32(slot_va));
        } else {
            mover_state_ask(owner_va, MOVER_MOVE);
            mover_states_go(owner_va);
        }
        break;
    case MOVER_CLIP_EVENT:
        if (mover_clip_ended(m, message, 1))
            mover_state_ask(owner_va, MOVER_MOVE);
        break;
    case MOVER_STEP:
        upper_clip_step(owner_va, slot_va, lower_va);
        break;
    default:
        mover_shared(owner_va, message_va, gu32(slot_va));
        break;
    }
}

/* one word of locals, one saved register */
void movement_owner_glue_mover_state_fe_message(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    mover_state_fe_message(g_ecx, g_edx, entry + 4u, entry - 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x00057F90: turn the character's body, and his upper body on it, once a frame. Five springs: where the body
 * points, where he aims, how far the bones are twisted for that, how far the head goes on, and how fast he turns.
 * By the owner's flags:
 *     neither       body and aim go to the heading; nothing is twisted
 *     0x80 | 0x100  the aim goes to the wanted heading; the body follows it, by no more than the limit from it
 *                   with 0x10, and more than 8 degrees off, the heading itself is turned after it
 *     0x80          the aim goes to the wanted heading but stays within the limit of the body
 * The limit is a quarter turn, or a value of what he holds. The springs of the two angles are told which way round
 * to go: not the shorter one when that would lead through his back. */
#define FN_WANTED_HEADING    0x00082310u     /* thiscall on the owner; ST0: mover_wanted_heading */
#define FN_ANGLE_SPRING      0x0005BF00u     /* thiscall (dt, shorter, pulls): angle_spring_step */
#define FN_VALUE_SPRING      0x0005BEB0u     /* thiscall (dt, pulls): spring_step */
#define FN_ANGLE_TURN        0x0010EE10u     /* (from, to); ST0: angle_turn_between */
#define FN_ANGLE_GAP         0x0010EDC0u     /* (one, other); ST0: angle_gap */
#define FN_ANGLE_APPROACH    0x0010ECE0u     /* (from, to, at most); ST0 */
#define FN_HEADING_STORE     0x00050800u     /* thiscall on the owner (angle): heading_store */
#define FN_TWIST_BONES       0x00057D50u     /* thiscall on the owner, six arguments: twist_bones */
#define ANGLE_QUARTER        0x00247E2Cu     /* pi / 2 */
#define ANGLE_TILT_MOST      0x00247E28u     /* 80 degrees */
#define ANGLE_GAP_LEAST      0x00247E24u     /* 8 degrees */
#define ANGLE_TURN_RATE      0x00247E00u     /* 12.0f, radians a second */
#define ANGLE_HALF           0x00229EF8u     /* pi */
#define ANGLE_FULL           6.2831855f      /* 2 pi, an immediate */
enum { TURN_AIMS = 0x80, TURN_FOLLOWS = 0x100, TURN_HEADING_TOO = 0x10 };
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t type; } HeldThing;                       /* +0x10 */
typedef struct { uint8_t unknown_0x00[0x18C]; float turn_limit; } HeldThingType;               /* +0x18C */
typedef struct { uint8_t unknown_0x00[0x58]; uint32_t held; } AimingPart;                      /* +0x58  HeldThing *, or 0 */
typedef struct {
    uint8_t   unused_0x00[0x1C];
    uint32_t  extra, first, middle;                   /* +0x1C  the bones' keys */
    uint32_t  unused_0x28;
    float     axis[3];           /* +0x2C */
    TwistQuat rotation, given;   /* +0x38, +0x48 */
} TurnFrame;
_Static_assert(sizeof(TurnFrame) == 0x58, "TurnFrame size");
/* what the three ways share */
typedef struct { uint32_t owner, flags; float dt, heading, wanted, limit; } TurnStep;

static double turn_ask(uint32_t routine_va, float one, float other)
{
    const uint32_t args[2] = { bits_of_float(one), bits_of_float(other) };
    guest_call(routine_va, 0, 0, 2, args);
    return guest_pop_st0();
}

static double turn_abs(float value)
{
    const uint32_t bits = bits_of_float(value);
    guest_call(FN_ABS_F, 0, 0, 1, &bits);
    return guest_pop_st0();
}

static double turn_clamp(double value, float limit)
{
    if (!(-limit < value))
        value = -limit;
    return value > limit ? limit : value;
}

static void turn_angle_spring(const TurnStep *step, size_t spring, uint32_t shorter)
{
    const uint32_t args[3] = { bits_of_float(step->dt), shorter, 1 };
    guest_thiscall(FN_ANGLE_SPRING, walking_field(step->owner, spring), 3, args);
}

static void turn_value_spring(const TurnStep *step, size_t spring)
{
    const uint32_t args[2] = { bits_of_float(step->dt), 1 };
    guest_thiscall(FN_VALUE_SPRING, walking_field(step->owner, spring), 2, args);
}

/* The original makes the flag in the low byte of a slot that still holds an angle, and passes all of it (kept). */
static uint32_t turn_flag_in(float slot, bool shorter)
{
    return (bits_of_float(slot) & ~0xFFu) | (shorter ? 1u : 0u);
}

static void turn_plain(const TurnStep *step)
{
    WalkingOwner *owner = GUEST(WalkingOwner, step->owner);
    owner->body.target = step->heading;
    turn_angle_spring(step, offsetof(WalkingOwner, body), 1);
    owner->aim.target = owner->body.value;
    turn_angle_spring(step, offsetof(WalkingOwner, aim), 1);
    owner->twist.target = 0.0f;
    turn_value_spring(step, offsetof(WalkingOwner, twist));
    owner->tilt.target = 0.0f;
    turn_value_spring(step, offsetof(WalkingOwner, tilt));
    owner->turning.target = 0.0f;
    turn_angle_spring(step, offsetof(WalkingOwner, turning), 1);
}

/* is the way the body is behind the aim the other way round than the way it is to go, and are both together more
 * than half a turn? Then the shorter way is not the right one. */
static bool turn_through_front(float to_body, float ahead)
{
    const float zero = gfloat(GAME_FLOAT_0_VA), size = (float)turn_abs(to_body);
    double around = turn_ask(FN_FMOD, (float)x87_add(turn_abs(ahead), size), ANGLE_FULL);
    if (around < zero)
        around = x87_add(around, gfloat(F_TWO_PI));
    if ((to_body < zero) == (ahead < zero))
        return true;
    return !(around > gfloat(ANGLE_HALF));
}

/* the heading itself goes to the wanted one, and how fast it turns is kept */
static void turn_heading_too(const TurnStep *step)
{
    WalkingOwner *owner = GUEST(WalkingOwner, step->owner);
    const float dt = step->dt, before = owner->heading;
    const uint32_t most = bits_of_float((float)x87_mul(gfloat(ANGLE_TURN_RATE), dt));
    const uint32_t args[3] = { bits_of_float(step->heading), bits_of_float(step->wanted), most };
    guest_call(FN_ANGLE_APPROACH, 0, 0, 3, args);
    const float now = (float)guest_pop_st0();
    const uint32_t bits = bits_of_float(now);
    owner->heading_shown = now;
    guest_thiscall(FN_HEADING_STORE, step->owner, 1, &bits);
    owner->turning.target = (float)x87_div(turn_ask(FN_ANGLE_TURN, before, owner->heading_shown), dt);
    turn_angle_spring(step, offsetof(WalkingOwner, turning), 1);
}

static void turn_body_follows(const TurnStep *step)
{
    WalkingOwner *owner = GUEST(WalkingOwner, step->owner);
    const float zero = gfloat(GAME_FLOAT_0_VA);
    owner->aim.target = step->wanted;
    turn_angle_spring(step, offsetof(WalkingOwner, aim), 1);
    const float ahead = (float)turn_clamp(turn_ask(FN_ANGLE_TURN, owner->aim.value, step->heading), step->limit);
    const double wrapped = turn_ask(FN_FMOD, (float)x87_add(owner->aim.value, ahead), ANGLE_FULL);
    float goal = (float)wrapped;
    if (wrapped < zero)
        goal = (float)x87_add(goal, gfloat(F_TWO_PI));
    const float body = owner->body.value;
    const bool shorter = turn_through_front((float)turn_ask(FN_ANGLE_TURN, owner->aim.value, body), ahead);
    owner->body.target = goal;
    turn_angle_spring(step, offsetof(WalkingOwner, body), turn_flag_in(body, shorter));
    owner->twist.target = owner->twist.value = (float)turn_ask(FN_ANGLE_TURN, owner->body.value, owner->aim.value);
    owner->twist.velocity = 0.0f;
    owner->tilt.target = 0.0f;
    turn_value_spring(step, offsetof(WalkingOwner, tilt));
    const double gap = turn_ask(FN_ANGLE_GAP, step->heading, step->wanted);
    if ((step->flags & TURN_HEADING_TOO) && gap > gfloat(ANGLE_GAP_LEAST)) {
        turn_heading_too(step);
        return;
    }
    owner->turning.target = 0.0f;
    turn_angle_spring(step, offsetof(WalkingOwner, turning), 1);
}

static void turn_aim_on_body(const TurnStep *step)
{
    WalkingOwner *owner = GUEST(WalkingOwner, step->owner);
    if (!(step->flags & TURN_HEADING_TOO)) {
        owner->body.target = step->heading;
        turn_angle_spring(step, offsetof(WalkingOwner, body), 1);
        owner->turning.target = 0.0f;
        turn_angle_spring(step, offsetof(WalkingOwner, turning), 1);
    }
    const float whole = (float)turn_ask(FN_ANGLE_TURN, owner->body.value, step->wanted);
    const float turn = (float)turn_clamp(whole, step->limit), goal = (float)x87_add(turn, owner->body.value);
    const float now = (float)turn_ask(FN_ANGLE_TURN, owner->body.value, owner->aim.value);
    const float both = (float)x87_add(turn_ask(FN_ANGLE_TURN, owner->aim.value, goal), now);
    const bool shorter = turn_abs(both) < gfloat(ANGLE_HALF);
    owner->aim.target = goal;
    turn_angle_spring(step, offsetof(WalkingOwner, aim), turn_flag_in(now, shorter));
    owner->twist.target = (float)turn_clamp(turn_ask(FN_ANGLE_TURN, owner->body.value, owner->aim.value), gfloat(ANGLE_QUARTER));
    turn_value_spring(step, offsetof(WalkingOwner, twist));
    owner->tilt.target = (float)turn_clamp(x87_sub(whole, turn), gfloat(ANGLE_TILT_MOST));
    turn_value_spring(step, offsetof(WalkingOwner, tilt));
}

/* the bones' twist, and where the body as a whole points: a quarter turn on from its angle, about z */
static void turn_show(const WalkingOwner *owner, uint32_t owner_va, uint32_t frame_va, uint32_t dt_va)
{
    TurnFrame *frame = GUEST(TurnFrame, frame_va);
    const WalkingCharacter *character = GUEST(const WalkingCharacter, owner->character);
    const uint32_t keys[3] = { walking_field(frame_va, offsetof(TurnFrame, middle)), walking_field(frame_va, offsetof(TurnFrame, first)),
                               walking_field(frame_va, offsetof(TurnFrame, extra)) };
    const uint32_t model = character->model;
    frame->middle = BONE_MIDDLE;
    frame->first = BONE_FIRST;
    frame->extra = BONE_EXTRA;
    if (character->is_mirrored) {
        *GUEST(uint32_t, dt_va) = model;        /* (kept) */
        guest_thiscall(FN_MIRROR_BONES, character->mirror, 3, keys);
    }
    const uint32_t twist[6] = { bits_of_float(owner->twist.value), bits_of_float(owner->tilt.value),
                                frame->middle, frame->first, frame->extra, model };
    guest_thiscall(FN_TWIST_BONES, owner_va, 6, twist);

    const uint32_t angle = bits_of_float((float)x87_add(owner->body.value, gfloat(F_HEADING_OFFSET)));
    frame->axis[0] = frame->axis[1] = 0.0f;
    frame->axis[2] = 1.0f;
    guest_call(FN_QUAT_AXIS_ANGLE, walking_field(frame_va, offsetof(TurnFrame, rotation)),
               walking_field(frame_va, offsetof(TurnFrame, axis)), 1, &angle);
    frame->given = frame->rotation;
    const uint32_t place = walking_field(owner->character, offsetof(WalkingCharacter, place));
    const uint32_t args[2] = { walking_field(frame_va, offsetof(TurnFrame, given)), 1 };
    guest_thiscall(GUEST(const WalkingPlaceVtable, GUEST_U32(place))->set_rotation, place, 2, args);
}

static void walking_turn_step(uint32_t owner_va, uint32_t frame_va, uint32_t dt_va)
{
    const WalkingOwner *owner = GUEST(const WalkingOwner, owner_va);
    TurnStep step = { .owner = owner_va, .dt = *GUEST(const float, dt_va), .heading = owner->heading, .limit = gfloat(ANGLE_QUARTER) };
    guest_thiscall(FN_WANTED_HEADING, owner_va, 0, NULL);
    step.wanted = (float)guest_pop_st0();
    const uint32_t held = GUEST(const AimingPart, GUEST(const WalkingCharacter, owner->character)->aiming)->held;
    if (held)
        step.limit = GUEST(const HeldThingType, GUEST(const HeldThing, held)->type)->turn_limit;
    step.flags = owner_flags(owner->flags_obj);
    if (!(step.flags & TURN_AIMS))
        turn_plain(&step);
    else if (step.flags & TURN_FOLLOWS)
        turn_body_follows(&step);
    else
        turn_aim_on_body(&step);
    turn_show(owner, owner_va, frame_va, dt_va);
}

/* thiscall (dt), ret 4; four saved registers below the frame; no result. It turns the character by his own
 * methods: movement_owner_writes_decline. */
void movement_owner_glue_walking_turn_step(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(TurnFrame);
    g_esp = frame - 16u;
    walking_turn_step(g_ecx, frame, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x000585A0 (a vtable method): fasten the object's part at +0x14 to a bone of the character it belongs to, when
 * his model has that bone. Returns what the fastening said, or 0. */
#define FN_ATTACH            0x0010E1B0u     /* thiscall on the attachments (what, bone key) -> al */
#define BONE_FASTENED_TO     0x3B3D89AFu
typedef struct {
    uint8_t  unknown_0x00[0x14];
    uint32_t part;               /* +0x14  an interface: what is fastened */
    uint8_t  unknown_0x18[0xA8];
    uint32_t character;          /* +0xC0 */
} BoneFastened;
_Static_assert(offsetof(BoneFastened, character) == 0xC0, "BoneFastened layout");
typedef struct { uint8_t unknown_0x00[0x28]; uint32_t model; uint8_t unknown_0x2C[0x3C]; uint8_t attachments[4]; } BoneCharacter;
_Static_assert(offsetof(BoneCharacter, attachments) == 0x68, "BoneCharacter layout");

static uint32_t bone_fasten(uint32_t object_va)
{
    const BoneFastened *object = GUEST(const BoneFastened, object_va);
    const uint32_t args[2] = { walking_field(object_va, offsetof(BoneFastened, part)), BONE_FASTENED_TO };
    if (!guest_thiscall(FN_OBJECT_RECORD, GUEST(const BoneCharacter, object->character)->model, 1, &args[1]))
        return 0;
    return guest_thiscall(FN_ATTACH, walking_field(object->character, offsetof(BoneCharacter, attachments)), 2, args);
}

/* thiscall, no arguments, plain ret; one saved register; a node is made: movement_owner_writes_decline */
void movement_owner_glue_bone_fasten(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    const uint32_t result = bone_fasten(g_ecx);
    g_esp = entry;
    g_eax = result;
    guest_return(0);
}

/* 0x000588C0: the hold hears a message: one of them starts phase 1. The second argument is not used. */
#define FN_HOLD_PHASE        0x00058780u     /* thiscall on the hold (phase) */
#define HOLD_MESSAGE_START   0x9E7EDF34u

static void hold_hear(uint32_t hold_va, uint32_t message)
{
    const uint32_t phase = HOLD_PHASE_1;
    if (message == HOLD_MESSAGE_START)
        guest_thiscall(FN_HOLD_PHASE, hold_va, 1, &phase);
}

/* thiscall, two arguments, ret 8; no result: movement_owner_writes_decline */
void movement_owner_glue_hold_hear(void)
{
    hold_hear(g_ecx, guest_arg(0));
    guest_return(8);
}

/* 0x00051BE0 (slot +0x40 of the owner's vtable): feel for the ground after a move. Three probes go along: one at the
 * character's height, one the owner keeps for itself, and one 100 above, for the floor. What is under him, or the water
 * when it is higher, gives his height over the floor (+0x78); the ground under his feet gives +0x20. When he comes down
 * on something, the last four speeds tell how hard: too hard hurts. Then he is told what he stands on, or that he
 * stands on nothing. */
#define FN_PROBE_MOVE          0x00111A80u   /* thiscall on a probe (vec3 *): probe_move */
#define FN_PROBE_LOOK          0x001119F0u   /* thiscall on a probe () */
#define FN_PROBE_RECORD        0x00111AF0u   /* thiscall on a probe (record out); al: optional_record_copy */
#define FN_BODY_IS_SUPPORTED   0x00058750u   /* thiscall on the character's +0x308 (); al: hold_body_is_supported */
#define FN_FELL_THROUGH        0x0007E4B0u   /* thiscall on the character () */
#define GROUND_RNG_VA          0x00278A58u
#define FN_GROUND_RNG_UNIT     0x000D42C0u   /* thiscall () -> 0 to 1 on the x87 */
#define FLOOR_PROBE_ABOVE_VA   0x00229C44u   /* 100 */
#define NO_WATER_LEVEL_VA      0x00229A48u   /* -1000 */
#define THROUGH_FLOOR_VA       0x00229C40u   /* -0.65 */
#define TOUCHED_LATELY_VA      0x00226178u   /* 0.001 */
#define CUE_HARD_LANDING       0x12562984u
#define FLOOR_UNKNOWN_BITS     0xFF7FFFFFu   /* -FLT_MAX: no floor was found */
#define HEIGHT_UNSET_BITS      0x7F7FFFFFu   /* FLT_MAX */
enum { SPEEDS_KEPT = 4, GROUND_OF_KIND_5 = 5 };
typedef struct {
    uint32_t    vtable;
    uint8_t     unknown_0x004[8];
    uint32_t    own_probe;       /* +0x00C */
    uint8_t     unknown_0x010[0x10];
    float       over_ground;     /* +0x020 */
    float       touched_at;      /* +0x024  when; at most 0.001 while he has not come down yet */
    float       unknown_0x28;    /* +0x028 */
    uint8_t     unknown_0x02C[0x40];
    uint32_t    character;       /* +0x06C */
    uint32_t    ground_probe;    /* +0x070 */
    uint32_t    floor_probe;     /* +0x074 */
    float       over_floor;      /* +0x078 */
    uint8_t     unknown_0x07C[0x138];
    float       felt_at;         /* +0x1B4 */
    uint8_t     unknown_0x1B8[0x118];
    uint32_t    next_speed;      /* +0x2D0 */
    MoverVector speed[SPEEDS_KEPT];                                                        /* +0x2D4 */
} GroundFeeler;
_Static_assert(offsetof(GroundFeeler, over_ground) == 0x20, "GroundFeeler layout");
_Static_assert(offsetof(GroundFeeler, character) == 0x6C, "GroundFeeler layout");
_Static_assert(offsetof(GroundFeeler, over_floor) == 0x78, "GroundFeeler layout");
_Static_assert(offsetof(GroundFeeler, felt_at) == 0x1B4, "GroundFeeler layout");
_Static_assert(offsetof(GroundFeeler, next_speed) == 0x2D0, "GroundFeeler layout");
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t velocity; } GroundFeelerVtable;      /* +0x1C  (vec3 out) */
typedef struct { uint8_t unknown_0x00[0x14]; float height; uint8_t has_hit; } GroundProbe; /* +0x14, +0x18 */
_Static_assert(offsetof(GroundProbe, has_hit) == 0x18, "GroundProbe layout");
typedef struct {
    uint32_t vtable;
    uint8_t  unknown_0x004[0x14];
    uint32_t place;              /* +0x018 */
    uint32_t type;               /* +0x01C  GroundCharacterType * */
    uint8_t  unknown_0x020[0x9C];
    uint32_t health;             /* +0x0BC  its vtable's first: (damage record) */
    uint8_t  unknown_0x0C0[0x248];
    uint8_t  held[4];            /* +0x308 */
} GroundCharacter;
_Static_assert(offsetof(GroundCharacter, health) == 0xBC, "GroundCharacter layout");
_Static_assert(offsetof(GroundCharacter, held) == 0x308, "GroundCharacter layout");
typedef struct {
    uint8_t  unknown_0x00[0x84];
    uint32_t stands_on;          /* +0x84  (record, record) */
    uint32_t stands_on_nothing;  /* +0x88  () */
    uint8_t  unknown_0x8C[0x74];
    uint32_t probe_height;       /* +0x100  () -> the x87 */
    uint8_t  unknown_0x104[0x3C];
    uint32_t play_cue;           /* +0x140  (cue, 0, 0, 0, 1) */
} GroundCharacterVtable;
_Static_assert(offsetof(GroundCharacterVtable, probe_height) == 0x100, "GroundCharacterVtable layout");
_Static_assert(offsetof(GroundCharacterVtable, play_cue) == 0x140, "GroundCharacterVtable layout");
typedef struct {
    uint8_t unknown_0x000[0x1C4];
    float   fall_time, unknown_0x1C8;                                                      /* +0x1C4 */
    uint8_t unknown_0x1CC[0x18];
    float   touch_height;        /* +0x1E4 */
    uint8_t unknown_0x1E8[0xB8];
    float   hard_speed;          /* +0x2A0 */
    uint8_t unknown_0x2A4[4];
    float   hurt_least, hurt_more;                                                         /* +0x2A8, and up to so much more */
} GroundCharacterType;
_Static_assert(offsetof(GroundCharacterType, touch_height) == 0x1E4, "GroundCharacterType layout");
_Static_assert(offsetof(GroundCharacterType, hard_speed) == 0x2A0, "GroundCharacterType layout");
_Static_assert(offsetof(GroundCharacterType, hurt_least) == 0x2A8, "GroundCharacterType layout");
typedef struct { uint8_t unknown_0x00[8]; int32_t kind; } TouchedGround;                   /* +0x08 */
typedef struct {
    uint8_t  unknown_0x00[0x18];
    float    unknown_0x18;
    uint32_t unknown_0x1C, ground;                                                         /* +0x20  TouchedGround * */
    uint16_t unknown_0x24, unknown_0x26;
    uint32_t unknown_0x28, unknown_0x2C;
    float    unknown_0x30, unknown_0x34;
} GroundRecord;
_Static_assert(offsetof(GroundRecord, ground) == 0x20, "GroundRecord layout");
_Static_assert(sizeof(GroundRecord) == 0x38, "GroundRecord size");
typedef struct { uint32_t amount[3]; MoverVector place; uint8_t unknown_0x18[0x38]; } LandingHurt;            /* a damage record */
_Static_assert(offsetof(LandingHurt, place) == 0x0C, "LandingHurt layout");
_Static_assert(sizeof(LandingHurt) == 0x50, "LandingHurt size");
typedef struct {                 /* from 0xAC below the return address */
    float        floor, ground;                                                            /* +0x00 */
    MoverVector  point;          /* +0x08 */
    float        now;            /* +0x14 */
    GroundRecord record;         /* +0x18 */
    uint32_t     unknown_0x50[3];
    LandingHurt  hurt;           /* +0x5C */
} GroundFrame;
_Static_assert(sizeof(GroundFrame) == 0xAC, "GroundFrame size");
#define GROUND_FRAME(frame_va, member) ((frame_va) + (uint32_t)offsetof(GroundFrame, member))

static void ground_probe_move(uint32_t probe, uint32_t point_va) { guest_thiscall(FN_PROBE_MOVE, probe, 1, &point_va); }

static void ground_probes_follow(const GroundFeeler *feeler, const MoverVector *position, uint32_t frame_va)
{
    GroundFrame *frame = GUEST(GroundFrame, frame_va);
    const uint32_t point_va = GROUND_FRAME(frame_va, point), character = feeler->character;
    frame->point = *position;
    guest_thiscall(GUEST(const GroundCharacterVtable, GUEST_U32(character))->probe_height, character, 0, NULL);
    frame->point.z = (float)x87_add(guest_pop_st0(), frame->point.z);
    ground_probe_move(feeler->ground_probe, point_va);
    ground_probe_move(feeler->own_probe, point_va);
    frame->point.z = (float)x87_add(position->z, gfloat(FLOOR_PROBE_ABOVE_VA));
    ground_probe_move(feeler->floor_probe, point_va);
    guest_thiscall(FN_PROBE_LOOK, feeler->ground_probe, 0, NULL);
    guest_thiscall(FN_PROBE_LOOK, feeler->own_probe, 0, NULL);
    guest_thiscall(FN_PROBE_LOOK, feeler->floor_probe, 0, NULL);
}

/* the floor, or the water's level when that is higher */
static float ground_floor_height(uint32_t floor_probe)
{
    const uint32_t water = GUEST(const WorldWithWater, gu32(ENGINE_SINGLETON))->water;
    const uint32_t surface = GUEST(const WaterScene, GUEST(const WorldWater, water)->scene)->surface;
    const float level = surface ? GUEST(const WaterSurface, surface)->level : gfloat(NO_WATER_LEVEL_VA);
    const GroundProbe *probe = GUEST(const GroundProbe, floor_probe);
    const uint32_t unknown = FLOOR_UNKNOWN_BITS;
    float height;
    memcpy(&height, &unknown, sizeof height);
    if (probe->has_hit)
        height = probe->height;
    return height < level ? level : height;
}

static double ground_slowest_speed(const GroundFeeler *feeler)
{
    float least = gfloat(FLOAT_ZERO);
    for (int i = 0; i < SPEEDS_KEPT; i++) {
        const float speed = feeler->speed[i].z;
        if (i == 0 ? speed < least : least > speed)
            least = speed;
    }
    return least;
}

/* he came down too hard: hurt him, somewhere between the least and the most his type says, and let it be heard */
static void ground_hard_landing(const GroundFeeler *feeler, const GroundCharacterType *type, uint32_t hurt_va)
{
    static const uint32_t cue[5] = { CUE_HARD_LANDING, 0, 0, 0, 1 };
    guest_thiscall(FN_GROUND_RNG_UNIT, GROUND_RNG_VA, 0, NULL);
    const float amount = (float)x87_add(x87_mul(guest_pop_st0(), type->hurt_more), type->hurt_least);
    const uint32_t init[5] = { bits_of_float(amount), 0, 0, 0xFFFFFFFFu, 0 };
    guest_thiscall(FN_DAMAGE_INIT, hurt_va, 5, init);
    const uint32_t place = feeler->character + (uint32_t)offsetof(GroundCharacter, place);
    const uint32_t position = guest_thiscall(gu32(gu32(place)), place, 0, NULL);
    GUEST(LandingHurt, hurt_va)->place = *GUEST(const MoverVector, position);
    const uint32_t health = feeler->character + (uint32_t)offsetof(GroundCharacter, health);
    guest_thiscall(gu32(gu32(health)), health, 1, &hurt_va);
    const uint32_t character = feeler->character;
    guest_thiscall(GUEST(const GroundCharacterVtable, gu32(character))->play_cue, character, 5, cue);
}

static void ground_note_touch(uint32_t feeler_va, const MoverVector *position, uint32_t frame_va)
{
    GroundFeeler *feeler = GUEST(GroundFeeler, feeler_va);
    const uint32_t vtable = feeler->vtable;
    feeler->over_ground = (float)x87_sub(position->z, GUEST(const GroundFrame, frame_va)->ground);
    const float now = GUEST(const WalkingWorld, gu32(ENGINE_SINGLETON))->now;
    const GroundCharacterType *type = GUEST(const GroundCharacterType, GUEST(const GroundCharacter, feeler->character)->type);
    const uint32_t speed = feeler_va + (uint32_t)offsetof(GroundFeeler, speed) + feeler->next_speed * (uint32_t)sizeof(MoverVector);
    feeler->felt_at = now;
    guest_thiscall(GUEST(const GroundFeelerVtable, vtable)->velocity, feeler_va, 1, &speed);
    feeler->next_speed = (feeler->next_speed + 1u) & (SPEEDS_KEPT - 1u);
    if (!(feeler->over_ground < type->touch_height))
        return;
    if (feeler->touched_at < gfloat(TOUCHED_LATELY_VA)) {
        if (ground_slowest_speed(feeler) <= -type->hard_speed)
            ground_hard_landing(feeler, type, GROUND_FRAME(frame_va, hurt));
        feeler->touched_at = now;
    } else if (x87_sub(now, feeler->touched_at) > type->fall_time) {
        feeler->unknown_0x28 = -type->unknown_0x1C8;
    }
}

static void ground_tell_character(const GroundFeeler *feeler, uint32_t frame_va)
{
    GroundRecord *record = &GUEST(GroundFrame, frame_va)->record;
    const uint32_t record_va = GROUND_FRAME(frame_va, record), both[2] = { record_va, record_va };
    record->unknown_0x18 = 0.0f;
    record->unknown_0x1C = 0;
    record->ground = 0;
    record->unknown_0x24 = 0;
    record->unknown_0x28 = 0;
    record->unknown_0x2C = 0;
    record->unknown_0x30 = 0.0f;
    record->unknown_0x34 = 0.0f;
    const bool touches = (guest_thiscall(FN_PROBE_RECORD, feeler->ground_probe, 1, &record_va) & 0xFFu) != 0;
    const uint32_t character = feeler->character;
    const GroundCharacterVtable *vtable = GUEST(const GroundCharacterVtable, gu32(character));
    if (touches && GUEST(const TouchedGround, record->ground)->kind == GROUND_OF_KIND_5)
        guest_thiscall(vtable->stands_on, character, 2, both);
    else
        guest_thiscall(vtable->stands_on_nothing, character, 0, NULL);
}

static void movement_owner_feel_ground(uint32_t feeler_va, const MoverVector *position, uint32_t frame_va)
{
    GroundFeeler *feeler = GUEST(GroundFeeler, feeler_va);
    GroundFrame *frame = GUEST(GroundFrame, frame_va);
    const uint32_t unset = HEIGHT_UNSET_BITS;

    ground_probes_follow(feeler, position, frame_va);
    frame->floor = ground_floor_height(feeler->floor_probe);
    const double over_floor = x87_sub(position->z, frame->floor);
    feeler->over_floor = (float)over_floor;
    if (over_floor < gfloat(THROUGH_FLOOR_VA))
        guest_thiscall(FN_FELL_THROUGH, feeler->character, 0, NULL);

    const GroundProbe *probe = GUEST(const GroundProbe, feeler->ground_probe);
    const bool has_ground = probe->has_hit != 0;
    if (has_ground)
        frame->ground = probe->height;
    if (guest_thiscall(FN_BODY_IS_SUPPORTED, feeler->character + (uint32_t)offsetof(GroundCharacter, held), 0, NULL) & 0xFFu) {
        frame->ground = position->z;
    } else if (!has_ground) {
        const uint32_t character = feeler->character;
        guest_thiscall(GUEST(const GroundCharacterVtable, gu32(character))->stands_on_nothing, character, 0, NULL);
        feeler->over_ground = (float)x87_sub(position->z, frame->floor);
        return;
    }
    ground_note_touch(feeler_va, position, frame_va);
    ground_tell_character(feeler, frame_va);
    if (frame->ground > frame->floor)
        memcpy(&feeler->over_floor, &unset, sizeof unset);
}

/* thiscall (not read, position, not read), ret 0xC; the frame above and four saved registers; a vtable method that
 * leaves whatever its last call did in eax: no result. It hurts, plays and probes: movement_owner_writes_decline. */
void movement_owner_glue_feel_ground(void)
{
    const uint32_t entry = g_esp, position = guest_arg(1), frame = entry - (uint32_t)sizeof(GroundFrame);
    g_esp = frame - 16u;
    movement_owner_feel_ground(g_ecx, GUEST(const MoverVector, position), frame);
    g_esp = entry;
    guest_return(12);
}


/* ---- how a character that hovers is steered, and how it leans ----
 * The mover of the class 0x0022EE50, whose engine sound is hover_engine_sound (0x0008E4E0). The stick's values go into `stick`; `eased` follows them,
 * no faster than the type allows a frame. */
#define FN_CLAMP_VEC3      0x000D5170u  /* ecx = v, (low, high) */
#define FN_VEC3_LESS       0x000D4820u  /* ecx = out, edx = a, (b): a - b */
#define FN_TURN_XY         0x0008DC30u  /* thiscall on two floats (angle): vector2_rotate */
#define FN_HOVER_SOUND     0x0008E4E0u  /* thiscall (speed): hover_engine_sound */
#define FN_HOVER_BODY      0x00054B00u  /* thiscall () -> the body: mover_body */
#define FN_HOVER_IS_RAISED 0x000861C0u  /* thiscall on the character (); al */
#define FN_FLOAT_MOST      0x000144C0u  /* (a, b), on the x87 */
#define FN_FLOAT_LEAST     0x000144A0u  /* (a, b), on the x87 */
#define FN_LEAN_SET        0x0005BDE0u  /* thiscall on a lean (value, start again if it changed) */
#define FN_LEAN_STEP       0x0005BE40u  /* thiscall on a lean (step) */
#define FN_VEC3_SLOWED     0x0010EED0u  /* ecx = out, edx = v, (by): v against itself, no more than to a stop */
#define F_TURN_LEAST       0x0022EE20u  /* 1e-6f */
#define F_STICK_LEAST      0x0022EE24u  /* 1e-4f */
#define F_MINUS_ONE        0x002262E8u  /* -1.0f */
#define F_FULL_TURN        0x0022897Cu  /* 6.2831855f */
#define LEAN_STATICS_SET   0x00265C9Cu  /* bit 0, 1: the two below have their value */
#define F_LEAN_PITCH       0x00265C98u  /* set to 5 degrees the first time */
#define F_LEAN_ROLL        0x00265C94u  /* the same */
#define F_LEAN_BY_TURN     0x00249C9Cu  /* 0.5f; these four are in writable data */
#define F_LEAN_RATE        0x00249C98u  /* 2.0f */
#define F_LEAN_RATE_MOVING 0x00249C94u  /* 4.0f */
#define F_LEAN_RATE_OUT    0x00249C90u  /* 2.0f */
#define LEAN_FIVE_DEGREES  0.08726647f
enum { HOVER_STATE_LOCKED = 0xBB8, HOVER_STATE_STEER_1 = 0x14, HOVER_STATE_STEER_2 = 0x1E };

typedef struct { float x, y, z; } HoverVector;
typedef struct { float side, ahead, turn; } HoverStick;
typedef struct { uint8_t unknown_0x00[0x18]; } HoverLean;
typedef struct {
    uint32_t vtable;            /* +0x00  HoverMoverVtable * */
    uint32_t session;           /* +0x04  HoverSession * */
    uint32_t parts;             /* +0x08  HoverParts * */
    uint32_t surface;           /* +0x0C  HoverSurface * */
    float    speed;             /* +0x10 */
    float    turning;           /* +0x14 */
    float    heading;           /* +0x18 */
    uint8_t  unknown_0x1C[0x11];
    uint8_t  wants_active;       /* +0x2D */
    uint8_t  unknown_0x2E[0x1E];
    uint32_t state;             /* +0x4C  its first word: the state's number */
    uint8_t  unknown_0x50[0x1C];
    uint32_t character;         /* +0x6C */
    uint32_t is_low;            /* +0x70 */
    HoverStick stick;           /* +0x74 */
    HoverStick eased;           /* +0x80 */
    uint8_t  unknown_0x8C[0x0C];
    HoverLean pitch, roll;      /* +0x98, +0xB0 */
    HoverVector velocity;       /* +0xC8  the last frame's */
    float    side_push;         /* +0xD4 */
    float    side_push_gain;    /* +0xD8  a second */
    float    brake;             /* +0xDC */
    uint8_t  unknown_0xE0[4];
    uint8_t  is_steered;        /* +0xE4 */
    uint8_t  has_height;        /* +0xE5 */
} HoverMover;
_Static_assert(offsetof(HoverMover, wants_active) == 0x2D && offsetof(HoverMover, state) == 0x4C, "HoverMover layout");
_Static_assert(offsetof(HoverMover, stick) == 0x74 && offsetof(HoverMover, eased) == 0x80, "HoverMover layout");
_Static_assert(offsetof(HoverMover, roll) == 0xB0 && offsetof(HoverMover, velocity) == 0xC8, "HoverMover layout");
_Static_assert(offsetof(HoverMover, brake) == 0xDC && offsetof(HoverMover, has_height) == 0xE5, "HoverMover layout");
typedef struct {
    uint8_t  unknown_0x00[0x1C];
    uint32_t velocity_get, velocity_set;     /* +0x1C (out), +0x20 (v) */
    uint32_t unknown_0x24;
    uint32_t spin_set, push;                 /* +0x28 (v), +0x2C (v) */
    uint32_t unknown_0x30;
    uint32_t heading_set;                    /* +0x34  (angle) */
    uint8_t  unknown_0x38[8];
    uint32_t moved;                          /* +0x40  (dt, position, 0) */
} HoverMoverVtable;
_Static_assert(offsetof(HoverMoverVtable, heading_set) == 0x34 && offsetof(HoverMoverVtable, moved) == 0x40, "HoverMoverVtable layout");
typedef struct {
    uint8_t  unknown_0x00[0xDC];
    uint32_t is_active;                      /* +0xDC  (); al */
    uint8_t  unknown_0xE0[0x28];
    uint32_t activate, deactivate;           /* +0x108, +0x10C */
} HoverCharacterVtable;
_Static_assert(offsetof(HoverCharacterVtable, deactivate) == 0x10C, "HoverCharacterVtable layout");
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t turn_set; } HoverPlaceVtable;           /* +0x0C  (quaternion, 1) */
typedef struct { uint8_t unknown_0x00[0xC0]; uint32_t body_holder; uint8_t unknown_0xC4[0x68]; uint32_t view; } HoverParts;   /* +0xC0, +0x12C */
_Static_assert(offsetof(HoverParts, view) == 0x12C, "HoverParts layout");
typedef struct { uint8_t unknown_0x00[0x51]; uint8_t turn_reversed; } HoverView;              /* +0x51 */
typedef struct { uint8_t unknown_0x00[8]; uint32_t body; } HoverBodyHolderVtable;             /* +0x08  () -> body */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t position_set, position_get; } HoverBodyVtable;   /* +0x48 (v, 0), +0x4C (out) */
typedef struct { uint8_t unknown_0x00[0x14]; float height; uint8_t is_known; } HoverSurface;  /* +0x14, +0x18 */
typedef struct { uint8_t unknown_0x0000[4]; float frames_a_second; uint8_t unknown_0x0008[0x3034]; uint8_t is_held; } HoverWorld;   /* +0x303C */
_Static_assert(offsetof(HoverWorld, is_held) == 0x303C, "HoverWorld layout");
typedef struct { uint8_t unknown_0x000[0x141]; uint8_t is_braked; } HoverBraked;              /* +0x141  the character */
typedef struct { uint8_t unknown_0x000[0x134]; uint32_t camera; } HoverPlayer;                /* +0x134 */
typedef struct {                             /* the same object as HoverType */
    uint8_t unknown_0x000[0x190];
    float   lowest;                          /* +0x190  a height */
    float   fastest;                         /* +0x194 */
    uint8_t unknown_0x198[4];
    float   climb_change;                    /* +0x19C  a frame */
    float   side_push_most;                  /* +0x1A0 */
    float   ahead_push, lift_push, slowing;  /* +0x1A4, +0x1A8, +0x1AC  a second */
    float   turn_rate;                       /* +0x1B0 */
    float   ease;                            /* +0x1B4  a frame */
    uint8_t unknown_0x1B8[0x0C];
    float   height, height_low;              /* +0x1C4, +0x1C8  over the surface */
} HoverSteerType;
_Static_assert(offsetof(HoverSteerType, fastest) == offsetof(HoverType, full_effort), "HoverSteerType layout");
_Static_assert(offsetof(HoverSteerType, climb_change) == 0x19C && offsetof(HoverSteerType, ease) == 0x1B4, "HoverSteerType layout");
_Static_assert(offsetof(HoverSteerType, height_low) == 0x1C8, "HoverSteerType layout");

static uint32_t hover_call(uint32_t object, uint32_t method, unsigned n, const uint32_t *args) { return guest_thiscall(method, object, n, args); }
static const HoverMoverVtable *hover_vtable(const HoverMover *m) { return GUEST(const HoverMoverVtable, m->vtable); }
static const HoverSteerType *hover_type(const HoverMover *m)
{
    return GUEST(const HoverSteerType, GUEST(const HoverCharacter, m->character)->type);
}
static const HoverCharacterVtable *hover_character_vtable(const HoverMover *m) { return GUEST(const HoverCharacterVtable, GUEST_U32(m->character)); }
static bool hover_is_active(const HoverMover *m)
{
    return (hover_call(m->character, hover_character_vtable(m)->is_active, 0, NULL) & 0xFFu) != 0;
}
static bool hover_is_raised(const HoverMover *m) { return (guest_thiscall(FN_HOVER_IS_RAISED, m->character, 0, NULL) & 0xFFu) != 0; }

static double hover_x87(uint32_t function, float x)
{
    const uint32_t bits = bits_of_float(x);
    guest_call(function, 0, 0, 1, &bits);
    return guest_pop_st0();
}

static void hover_turn_xy(uint32_t v_va, float angle)
{
    const uint32_t bits = bits_of_float(angle);
    guest_thiscall(FN_TURN_XY, v_va, 1, &bits);
}

static double hover_flat_sq(const HoverVector *v) { return x87_add(x87_mul(v->y, v->y), x87_mul(v->x, v->x)); }

static void hover_position_get(const HoverMover *m, uint32_t out_va)
{
    const uint32_t holder = m->parts + (uint32_t)offsetof(HoverParts, body_holder);
    const uint32_t body = hover_call(holder, GUEST(const HoverBodyHolderVtable, GUEST_U32(holder))->body, 0, NULL);
    hover_call(body, GUEST(const HoverBodyVtable, GUEST_U32(body))->position_get, 1, &out_va);
}

/* 0x0008DF20 (slot +0x38 of the class): steer. The arguments are the turn, the stick's two directions and the lift; only two states take the
 * stick, and only they lift and turn. In order: the velocity is slowed by friction, the heading turned (not below 0), a push to the side added along the
 * character, one ahead and up as the camera looks, the whole held to the type's speed, and the climb changed towards the height it is to
 * have over the surface. The original keeps the numbers it works out in the argument slots (kept). */
typedef struct { float turn, side, ahead, lift; } HoverSteerSlots;                            /* the arguments, as they are passed */
typedef struct { HoverVector velocity, position; } HoverSteerFrame;                           /* two of the original's locals, at its end */

static void hover_friction(HoverVector *v, float least)
{
    const float sum = (float)hover_flat_sq(v);
    if (!(hover_flat_sq(v) > *GUEST(const float, FLOAT_ZERO)))
        return;
    const double speed = hover_x87(FN_SQRTF, sum);
    if (speed > least) {
        const double part = x87_div(least, speed);
        v->x = (float)x87_sub(v->x, x87_mul(v->x, part));
        v->y = (float)x87_sub(v->y, x87_mul(v->y, part));
    } else {
        v->x = 0.0f;
        v->y = 0.0f;
    }
}

/* the heading after the turn */
static float hover_heading_turn(uint32_t mover_va, float turn, float dt)
{
    HoverMover *m = GUEST(HoverMover, mover_va);
    const HoverSteerType *type = hover_type(m);
    float heading = m->heading;
    const double much = hover_x87(FN_ABS_F, turn);
    if (!(much > *GUEST(const float, F_TURN_LEAST))) {
        m->turning = 0.0f;
        return heading;
    }
    const bool reversed = GUEST(const HoverView, GUEST(const HoverParts, m->parts)->view)->turn_reversed != 0;
    const float way = *GUEST(const float, reversed ? F_MINUS_ONE : FLOAT_ONE);
    m->turning = (float)x87_mul(much, type->turn_rate);
    const double turned = x87_sub(heading, x87_mul(x87_mul(x87_mul(way, dt), turn), type->turn_rate));
    heading = (float)turned;
    if (turned < *GUEST(const float, FLOAT_ZERO))
        heading = (float)x87_add(heading, *GUEST(const float, F_FULL_TURN));
    const uint32_t bits = bits_of_float(heading);
    hover_call(mover_va, hover_vtable(m)->heading_set, 1, &bits);
    return heading;
}

static void hover_push(const HoverMover *m, HoverSteerSlots *slots, uint32_t velocity_va, float heading, float dt)
{
    HoverVector *v = GUEST(HoverVector, velocity_va);
    const HoverSteerType *type = hover_type(m);
    hover_turn_xy(velocity_va, -heading);
    v->y = (float)x87_sub(v->y, x87_mul(x87_mul(dt, m->side_push), slots->side));
    v->z = (float)x87_add(x87_mul(x87_mul(dt, type->lift_push), slots->lift), v->z);
    hover_turn_xy(velocity_va, heading);

    guest_thiscall(FN_HEADING, GUEST(const HoverPlayer, GUEST(const HoverSession, m->session)->player)->camera, 0, NULL);
    slots->side = (float)x87_sub(guest_pop_st0(), *GUEST(const float, F_HEADING_OFFSET));
    hover_turn_xy(velocity_va, -slots->side);
    v->y = (float)x87_add(x87_mul(x87_mul(dt, type->ahead_push), slots->ahead), v->y);
    const float fastest = type->fastest;
    const double speed_sq = hover_flat_sq(v);
    slots->turn = fastest;
    slots->ahead = (float)speed_sq;
    if (speed_sq > x87_mul(fastest, fastest)) {
        const double part = x87_div(fastest, hover_x87(FN_SQRTF, slots->ahead));
        v->x = (float)x87_mul(v->x, part);
        v->y = (float)x87_mul(v->y, part);
    }
    hover_turn_xy(velocity_va, slots->side);
}

/* the height it is to be at: over the surface, or over the type's lowest where the surface lies below that */
static double hover_height_wanted(const HoverMover *m, HoverSteerSlots *slots)
{
    const HoverSteerType *type = hover_type(m);
    const float over = hover_is_raised(m) || !m->is_low ? type->height : type->height_low;
    const float surface = GUEST(const HoverSurface, m->surface)->height;
    slots->turn = type->lowest < surface ? surface : type->lowest;
    slots->side = (float)x87_add(slots->turn, over);
    return hover_is_raised(m) ? x87_add(slots->turn, type->height) : slots->side;
}

static void hover_climb(uint32_t mover_va, HoverSteerSlots *slots, uint32_t frame_va)
{
    HoverMover *m = GUEST(HoverMover, mover_va);
    HoverSteerFrame *f = GUEST(HoverSteerFrame, frame_va);
    const HoverSteerType *type = hover_type(m);
    const double wanted = hover_height_wanted(m, slots);
    if (!m->has_height) {
        /* the first time a surface is known it is put there at once */
        if (GUEST(const HoverSurface, m->surface)->is_known) {
            const uint32_t place[2] = { frame_va + (uint32_t)offsetof(HoverSteerFrame, position), 0 };
            f->position.z = (float)wanted;
            m->has_height = 1;
            const uint32_t body = guest_thiscall(FN_HOVER_BODY, mover_va, 0, NULL);
            hover_call(body, GUEST(const HoverBodyVtable, GUEST_U32(body))->position_set, 2, place);
        }
        f->velocity.z = 0.0f;
        return;
    }
    slots->turn = (float)x87_sub(wanted, f->position.z);
    const bool falls = f->velocity.z > slots->turn;
    const double climb = falls ? x87_sub(f->velocity.z, type->climb_change) : x87_add(f->velocity.z, type->climb_change);
    const uint32_t args[2] = { bits_of_float((float)climb), bits_of_float(slots->turn) };
    guest_call(falls ? FN_FLOAT_MOST : FN_FLOAT_LEAST, 0, 0, 2, args);
    f->velocity.z = (float)guest_pop_st0();
}

static void hover_steer(uint32_t mover_va, HoverSteerSlots *slots, uint32_t frame_va)
{
    HoverMover *m = GUEST(HoverMover, mover_va);
    HoverSteerFrame *f = GUEST(HoverSteerFrame, frame_va);
    const uint32_t limits[2] = { bits_of_float(-1.0f), bits_of_float(1.0f) }, state = GUEST_U32(m->state);
    const HoverWorld *world = GUEST(const HoverWorld, GUEST_U32(ENGINE_SINGLETON));
    const float dt = (float)x87_div(*GUEST(const float, FLOAT_ONE), world->frames_a_second);
    if (world->is_held || state == HOVER_STATE_LOCKED || !hover_is_active(m))
        return;
    const float slowing = (float)x87_mul(dt, hover_type(m)->slowing);
    const bool steered = state == HOVER_STATE_STEER_1 || state == HOVER_STATE_STEER_2;
    if (!steered) {
        slots->lift = 0.0f;
        slots->turn = 0.0f;
    }
    m->stick.side = steered ? x87_float_copy(slots->side) : *GUEST(const float, FLOAT_ZERO);
    m->stick.ahead = steered ? x87_float_copy(slots->ahead) : *GUEST(const float, FLOAT_ZERO);
    m->stick.turn = slots->turn;
    guest_call(FN_CLAMP_VEC3, mover_va + (uint32_t)offsetof(HoverMover, stick), 0, 2, limits);
    slots->side = m->eased.side;
    slots->ahead = m->eased.ahead;

    hover_position_get(m, frame_va + (uint32_t)offsetof(HoverSteerFrame, position));
    hover_call(mover_va, hover_vtable(m)->velocity_get, 1, &frame_va);
    hover_friction(&f->velocity, slowing);
    const float heading = hover_heading_turn(mover_va, slots->turn, dt);
    hover_push(m, slots, frame_va, heading, dt);
    hover_climb(mover_va, slots, frame_va);
    hover_call(mover_va, hover_vtable(m)->velocity_set, 1, &frame_va);
    m->is_steered = 1;
}

/* thiscall (four floats), ret 0x10; 0x28 bytes of locals and three saved registers; a slot without a result. It moves the character:
 * movement_owner_writes_decline. */
void movement_glue_hover_steer(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x34u;
    hover_steer(g_ecx, GUEST(HoverSteerSlots, entry + 4u), entry - (uint32_t)sizeof(HoverSteerFrame));
    g_esp = entry;
    guest_return(0x10);
}

/* 0x0008E650: the frame of the same mover: its speed and the sound for it, the push to the side growing to the type's most, the character made active
 * or not when it is not what the mover wants, then how it leans. Hovering: `eased` follows the stick, and the leans go to 5 degrees
 * times the stick (the roll by its side and half its turn, held to 1), faster while it is moved. Not: the character is turned upright and the
 * leans go back to 0. Last the class's own step, with the place it is at. The change of velocity it works out, and the velocity as the character sees
 * it, are used by nothing (kept: the calls). */
typedef struct {                             /* the original's locals */
    HoverVector velocity;                    /* +0x00 */
    union { HoverVector to_go; float turn[4]; } a;            /* +0x0C */
    HoverVector own_velocity;                /* +0x1C  and the axis */
    HoverVector change;                      /* +0x28 */
    HoverVector position;                    /* +0x34 */
    float       upright[4];                  /* +0x40 */
} HoverFrame;
#define HOVER_LOCAL(frame_va, member) ((frame_va) + (uint32_t)offsetof(HoverFrame, member))

/* whether it grew */
static bool hover_side_push_grow(HoverMover *m, float dt)
{
    const float most = hover_type(m)->side_push_most;
    if (!(m->side_push < most))
        return false;
    const double grown = x87_add(x87_mul(dt, m->side_push_gain), m->side_push);
    m->side_push = grown > most ? most : (float)grown;
    return true;
}

static void hover_velocity_change(uint32_t mover_va, uint32_t frame_va, float dt)
{
    HoverMover *m = GUEST(HoverMover, mover_va);
    const uint32_t change = HOVER_LOCAL(frame_va, change);
    const uint32_t rate = bits_of_float((float)x87_div(*GUEST(const float, FLOAT_ONE), dt));
    guest_call(FN_VEC3_LESS, change, mover_va + (uint32_t)offsetof(HoverMover, velocity), 1, &frame_va);
    m->velocity = GUEST(const HoverFrame, frame_va)->velocity;
    guest_call(FN_VEC3_SCALE, change, change, 1, &rate);
}

static void hover_active_tell(const HoverMover *m)
{
    const uint8_t wanted = m->wants_active;
    const HoverCharacterVtable *methods = hover_character_vtable(m);
    const uint8_t now = (uint8_t)hover_call(m->character, methods->is_active, 0, NULL);
    if (wanted != now)
        hover_call(m->character, wanted ? hover_character_vtable(m)->activate : hover_character_vtable(m)->deactivate, 0, NULL);
}

static void hover_stick_ease(uint32_t mover_va, uint32_t frame_va)
{
    HoverMover *m = GUEST(HoverMover, mover_va);
    const uint32_t to_go = HOVER_LOCAL(frame_va, a), eased = mover_va + (uint32_t)offsetof(HoverMover, eased);
    const float most = hover_type(m)->ease;
    const uint32_t limits[2] = { bits_of_float(-most), bits_of_float(most) };
    memcpy(&GUEST(HoverFrame, frame_va)->a, &m->stick, sizeof m->stick);
    guest_call(FN_VEC3_LESS, to_go, to_go, 1, &eased);
    guest_call(FN_CLAMP_VEC3, to_go, 0, 2, limits);
    guest_call(FN_VEC3_ADD, eased, eased, 1, &to_go);
}

static void hover_lean_set(uint32_t lean_va, float value)
{
    const uint32_t args[2] = { bits_of_float(value), 1 };
    guest_thiscall(FN_LEAN_SET, lean_va, 2, args);
}

static void hover_lean_step(uint32_t lean_va, float rate, float dt)
{
    const uint32_t step = bits_of_float((float)x87_mul(rate, dt));
    guest_thiscall(FN_LEAN_STEP, lean_va, 1, &step);
}

static void hover_lean_statics_set(void)
{
    uint32_t *set = GUEST(uint32_t, LEAN_STATICS_SET);
    if (!(*set & 1u)) {
        *set |= 1u;
        *GUEST(float, F_LEAN_PITCH) = LEAN_FIVE_DEGREES;
    }
    if (!(*set & 2u)) {
        *set |= 2u;
        *GUEST(float, F_LEAN_ROLL) = LEAN_FIVE_DEGREES;
    }
}

static bool hover_stick_moved(float value) { return hover_x87(FN_ABS_F, value) > *GUEST(const float, F_STICK_LEAST); }

static void hover_lean(uint32_t mover_va, float dt)
{
    const HoverMover *m = GUEST(const HoverMover, mover_va);
    const uint32_t pitch_va = mover_va + (uint32_t)offsetof(HoverMover, pitch), roll_va = mover_va + (uint32_t)offsetof(HoverMover, roll);
    const float one = *GUEST(const float, FLOAT_ONE), minus_one = *GUEST(const float, F_MINUS_ONE);
    const float pitch = (float)x87_mul(*GUEST(const float, F_LEAN_PITCH), m->stick.ahead);
    float over = (float)x87_add(x87_mul(*GUEST(const float, F_LEAN_BY_TURN), m->stick.turn), m->stick.side);
    if (!(minus_one < over))
        over = minus_one;
    else if (over > one)
        over = one;
    const float roll = (float)-x87_mul(over, *GUEST(const float, F_LEAN_ROLL));
    hover_lean_set(pitch_va, pitch);
    hover_lean_set(roll_va, roll);

    float rate = *GUEST(const float, F_LEAN_RATE);
    if (hover_stick_moved(m->stick.side) || hover_stick_moved(m->stick.turn))
        rate = *GUEST(const float, F_LEAN_RATE_MOVING);
    hover_lean_step(roll_va, rate, dt);
    rate = *GUEST(const float, F_LEAN_RATE);
    if (hover_stick_moved(m->stick.ahead))
        rate = *GUEST(const float, F_LEAN_RATE_MOVING);
    hover_lean_step(pitch_va, rate, dt);
}

/* a locked character that is braked: once, against the way it moves, and it stops spinning */
static void hover_brake(uint32_t mover_va, uint32_t state, uint32_t frame_va)
{
    static const uint32_t k_still = DIR_IDLE;
    HoverMover *m = GUEST(HoverMover, mover_va);
    if (!GUEST(const HoverBraked, m->character)->is_braked || state != HOVER_STATE_LOCKED || !(m->brake > *GUEST(const float, FLOAT_ZERO)))
        return;
    const uint32_t by = bits_of_float(m->brake);
    guest_call(FN_VEC3_SLOWED, frame_va, frame_va, 1, &by);
    hover_call(mover_va, hover_vtable(m)->push, 1, &frame_va);
    hover_call(mover_va, hover_vtable(m)->spin_set, 1, &k_still);
    m->brake = 0.0f;
}

static void hover_upright(uint32_t mover_va, uint32_t frame_va, float dt)
{
    const HoverMover *m = GUEST(const HoverMover, mover_va);
    HoverFrame *f = GUEST(HoverFrame, frame_va);
    const uint32_t pitch_va = mover_va + (uint32_t)offsetof(HoverMover, pitch), roll_va = mover_va + (uint32_t)offsetof(HoverMover, roll);
    const uint32_t angle = bits_of_float((float)x87_add(m->heading, *GUEST(const float, F_HEADING_OFFSET)));
    const uint32_t place = m->character + (uint32_t)offsetof(HoverCharacter, place), turn[2] = { HOVER_LOCAL(frame_va, upright), 1 };
    f->own_velocity = (HoverVector){ 0.0f, 0.0f, 1.0f };
    guest_call(FN_QUAT_AXIS_ANGLE, HOVER_LOCAL(frame_va, a), HOVER_LOCAL(frame_va, own_velocity), 1, &angle);
    memcpy(f->upright, f->a.turn, sizeof f->upright);
    hover_call(place, GUEST(const HoverPlaceVtable, GUEST_U32(place))->turn_set, 2, turn);
    hover_lean_set(pitch_va, 0.0f);
    hover_lean_set(roll_va, 0.0f);
    hover_lean_step(pitch_va, *GUEST(const float, F_LEAN_RATE_OUT), dt);
    hover_lean_step(roll_va, *GUEST(const float, F_LEAN_RATE_OUT), dt);
}

static void hover_update(uint32_t mover_va, float dt, uint32_t frame_va)
{
    HoverMover *m = GUEST(HoverMover, mover_va);
    HoverFrame *f = GUEST(HoverFrame, frame_va);
    const uint32_t moved[3] = { bits_of_float(dt), HOVER_LOCAL(frame_va, position), 0 };
    if (GUEST(const HoverWorld, GUEST_U32(ENGINE_SINGLETON))->is_held)
        return;
    hover_call(mover_va, hover_vtable(m)->velocity_get, 1, &frame_va);
    const float speed = (float)hover_x87(FN_SQRTF, (float)hover_flat_sq(&f->velocity));
    const uint32_t speed_bits = bits_of_float(speed);
    m->speed = speed;
    const bool pushed = hover_side_push_grow(m, dt);
    guest_thiscall(FN_HOVER_SOUND, mover_va, 1, &speed_bits);
    hover_velocity_change(mover_va, frame_va, dt);
    const uint32_t state = GUEST_U32(m->state);
    hover_active_tell(m);
    if (hover_is_active(m)) {
        hover_lean_statics_set();
        const float heading = m->heading;
        hover_stick_ease(mover_va, frame_va);
        if (pushed) {
            f->own_velocity = f->velocity;
            hover_turn_xy(HOVER_LOCAL(frame_va, own_velocity), -heading);
        }
        hover_lean(mover_va, dt);
        hover_brake(mover_va, state, frame_va);
        m->is_steered = 0;
    } else {
        hover_upright(mover_va, frame_va, dt);
    }
    hover_position_get(m, HOVER_LOCAL(frame_va, position));
    hover_call(mover_va, hover_vtable(m)->moved, 3, moved);
}

/* thiscall (dt), ret 4; 0x60 bytes of locals and four saved registers; its one caller reads no result. It turns and places the character:
 * movement_owner_writes_decline. */
void movement_glue_hover_update(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 0x70u;
    hover_update(g_ecx, dt, entry - (uint32_t)sizeof(HoverFrame));
    g_esp = entry;
    guest_return(4);
}


/* 0x00058C30: give the hold its body: a character proxy of its own (0x0012B6C0), with seven numbers from the image,
 * the size the player's type names, the player as its owner, and one of the flags at +0xB3 set. The player's body
 * owner is told of it, and the hold starts let go. */
#define HOLD_ALLOCATE_VA        0x0006B6F0u      /* cdecl (bytes) */
#define PROXY_CONSTRUCT_VA      0x0012B6C0u      /* thiscall () -> this */
#define PROXY_TARGETS_VA        0x0012B280u      /* thiscall, seven floats: pivot_controller_set */
#define HOLD_TARGETS_VA         0x00247E78u      /* the first six: 0.4, 0.6, 0.25, ... */
#define HOLD_TARGET_LAST_VA     0x0025AC54u
enum { PROXY_BYTES = 0xC0, HOLD_TARGETS = 6, PROXY_FLAG_3 = 8 };
typedef struct {
    uint32_t unknown_0x00[4];
    uint32_t set_size;           /* +0x10  (three floats) */
    uint32_t unknown_0x14;
    uint32_t set_owner;          /* +0x18  (owner, float) */
    uint8_t  unknown_0x1C[0x24];
    uint32_t unknown_0x40;       /* +0x40  (0, 0) */
    uint8_t  unknown_0x44[0x24];
    uint32_t unknown_0x68;       /* +0x68  (0) */
} ProxyVtable;
_Static_assert(offsetof(ProxyVtable, set_owner) == 0x18, "ProxyVtable layout");
_Static_assert(offsetof(ProxyVtable, unknown_0x40) == 0x40, "ProxyVtable layout");
_Static_assert(offsetof(ProxyVtable, unknown_0x68) == 0x68, "ProxyVtable layout");
typedef struct { uint8_t unknown_0x00[0xB3]; uint8_t flags; } ProxyFlags;                     /* +0xB3 */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t type; } HoldingPlayer;                  /* +0x1C */
typedef struct {
    uint8_t  unknown_0x00[0x54];
    uint32_t size[2];            /* +0x54, +0x58  floats */
    uint8_t  unknown_0x5C[0x3C];
    uint32_t size_0x98;          /* +0x98 */
} HoldingPlayerType;
_Static_assert(offsetof(HoldingPlayerType, size_0x98) == 0x98, "HoldingPlayerType layout");
typedef struct { uint32_t set_body; } BodyOwnerSetVtable;                                      /* +0x00: (body) */

static const ProxyVtable *hold_proxy_vtable(const HoldStates *hold)
{
    return GUEST(const ProxyVtable, GUEST_U32(hold->body));
}

static const HoldingPlayerType *hold_player_type(const HoldStates *hold)
{
    return GUEST(const HoldingPlayerType, GUEST(const HoldingPlayer, hold->player)->type);
}

static uint32_t hold_proxy_make(void)
{
    const uint32_t bytes = PROXY_BYTES;
    const uint32_t made = guest_thiscall(HOLD_ALLOCATE_VA, 0, 1, &bytes);
    return made ? guest_thiscall(PROXY_CONSTRUCT_VA, made, 0, NULL) : 0;
}

static void hold_proxy_set_up(HoldStates *hold)
{
    static const uint32_t zeros[2] = { 0, 0 };
    uint32_t targets[HOLD_TARGETS + 1];
    memcpy(targets, GUEST(const uint32_t, HOLD_TARGETS_VA), HOLD_TARGETS * sizeof(uint32_t));
    targets[HOLD_TARGETS] = GUEST_U32(HOLD_TARGET_LAST_VA);
    guest_thiscall(PROXY_TARGETS_VA, hold->body, HOLD_TARGETS + 1, targets);

    const HoldingPlayerType *type = hold_player_type(hold);
    const uint32_t size[3] = { type->size[0], type->size[1], type->size_0x98 };
    guest_thiscall(hold_proxy_vtable(hold)->set_size, hold->body, 3, size);
    const uint32_t owner[2] = { hold->player, hold_player_type(hold)->size[0] };
    guest_thiscall(hold_proxy_vtable(hold)->set_owner, hold->body, 2, owner);
    guest_thiscall(hold_proxy_vtable(hold)->unknown_0x68, hold->body, 1, zeros);
    guest_thiscall(hold_proxy_vtable(hold)->unknown_0x40, hold->body, 2, zeros);
    GUEST(ProxyFlags, hold->body)->flags |= PROXY_FLAG_3;
}

static void hold_make_body(uint32_t hold_va)
{
    HoldStates *hold = GUEST(HoldStates, hold_va);
    hold->body = hold_proxy_make();
    hold_proxy_set_up(hold);
    const uint32_t owner = hold->player + (uint32_t)offsetof(MovedCharacter, body_owner);
    guest_thiscall(GUEST(const BodyOwnerSetVtable, GUEST_U32(owner))->set_body, owner, 1, &hold->body);
    hold_switch(hold_va, false);
}

/* thiscall, plain ret, two saved registers; the caller reads no result. The proxy is allocated and joins the
 * physics: movement_owner_writes_decline. */
void movement_glue_hold_make_body(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    hold_make_body(g_ecx);
    g_esp = entry;
    guest_return(0);
}
