/*
 * The movement object's jump path (docs/mind-read-fidelity-plan.md, Phase A).
 *
 * The movement object sits at the character's +0x88 and runs a state machine at
 * +0xCC (the same { states, count, previous, current, pending, held } as
 * powers.c; +0xD8 is the current state's record, so the current state's crc is
 * *[[obj+0xD8]]). Its vtable is 0x00229A50: +0x08 is the message handler
 * (0x0004F800) and +0x9C is the jump request (0x0004F9E0).
 *
 * What the game does with the A button, end to end (all of it read from the XBE
 * and confirmed with temporary wrapper probes plus DAH_LUA_TRACE on farm runs):
 *
 *   the pad layer queues a press (0x000FF340, code 2) -> the event bus
 *   (0x000FDAC0) -> the GUI dispatcher (0x000FE340) -> the Lua GUI input tree,
 *   whose objects are asked in order (main.alien.abilityselector, main.alien,
 *   main, root) and the first to return true consumes it ->
 *   gui_site_input_main_alien.lua's Handler sees event == BUTTON_PRESS and
 *   id == cfgInput.jump -> siteMovement.Jump() -> player.SetMoveState(ref, 150)
 *   (MoveState.TAKEOFF) -> the C binding at 0x00083A50 -> the controller ->
 *   this object's vtable +0x9C, i.e. movement_jump_request() here.
 *
 * So A is not read by the movement code at all: a Lua script turns it into a
 * move-state request, and a script that consumes the press first (the alien
 * ability selector while LT is held) stops the jump by never making the request.
 *
 * The request asks for state 0x279E961B; that state's enter (0x0005000A) plays
 * the takeoff clip 0xD02E3793, and an event key partway through that clip posts
 * the message this object's handler takes as "jump held" (see movement_message).
 * The clip, not the pad, is what sets +0x10C.
 *
 * Fields of this object used here:
 *   +0x08 the vtable        +0xC0 the character      +0xCC the state machine
 *   +0xD8 the current state record (crc at *[+0xD8])
 *   +0xE4 the charge / hold timer, clamped to [0, 1] (it starts at 1.0)
 *   +0xE8 the hit-reaction countdown (the damage handler writes it)
 *   +0x10C jump held        +0x10D jump requested    +0x10E jump disabled
 *
 * Fields of the character (+0xC0) used here:
 *   +0x1C its type record; on that record +0x1E4, +0x270, +0x274, +0x278 are
 *   movement thresholds (floats). +0x12C -> +0x6C is the object the two sound /
 *   event messages (0x8C667FA8, 0x28A392C8) are sent to. +0x350 is a float.
 *
 * Both routines call into code that is not ported (the state machine's enter
 * functions, the type-record getters, the unhandled-message path 0x0010B4C0), so
 * both decline the shadow write comparison: they are verified by running the game
 * on them (DAH_READABLE=on), not by comparing writes.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "readable.h"

/* message types this object's handler takes */
#define MSG_JUMP      0x96AE7AC4u   /* from an event key on the takeoff clip */
#define MSG_RECHARGE  0xCFB61F0Bu   /* "Recharge": the thrust supply timer */
#define MSG_SIMULATE  0xD2EB1B81u   /* "Simulate": the frame update, dt at +0x08 */
#define SUB_JUMP_DOWN 0x9894BB9Bu   /* sub-id: the jump is held */
#define SUB_JUMP_UP   0xE1B15FBAu   /* sub-id: released */

/* state crcs of this object's state machine, named by the word whose crc each
 * one is (the reversals are in movement_states.c's header): this is the jetpack's
 * lifecycle with a damage reaction in it, not a ground/jump/flight machine. */
#define ST_CLOSED     0xF1BE7E52u
#define ST_OPENING    0x279E961Bu
#define ST_ACTIVE     0x65E86346u
#define ST_SPUTTER    0x0CFD2AF7u   /* thrust spent */
#define ST_HIT        0xC164E438u   /* the damage reaction */
#define ST_CLOSING    0x130F6F1Eu

/* the character's move states, as the scripts' MoveState table names them */
#define MOVE_SCRIPT_CONTROL 3000u

/* guest routines and constants these two call into */
#define FN_MOVE_STATE_VA   0x000817C0u  /* ecx = character: its move state, int */
#define FN_MOVE_FLOAT_VA   0x00081840u  /* ecx = character: a float in ST0 */
#define FN_SEND_CRC_VA     0x000885C0u  /* ecx = target: send a crc'd message */
#define FN_STATE_REQ_VA    0x0004F6B0u  /* ecx = fsm: make a state pending */
#define FN_STATE_TICK_VA   0x000991A0u  /* ecx = fsm: leave / enter / update */
#define FN_UNHANDLED_VA    0x0010B4C0u  /* the message this handler did not take */
#define FN_CLAMP_VA        0x00017EA0u  /* (lo, v, hi): v clamped to [lo, hi] */
#define F_ONE_VA           0x00225C28u  /* 1.0f */
#define F_EPS6_VA          0x00229970u  /* 1e-6f */
#define F_EPS4_VA          0x00229974u  /* 1e-4f */

static float gf(uint32_t va) { return *GUEST(float, va); }

/* clamp(v, lo, hi) as the title's own helper does it (0x00017EA0), ST0 out. */
static float clamp01(float v)
{
    uint32_t args[3];
    memcpy(&args[1], &v, 4);
    args[0] = 0u;                                 /* lo = 0.0f */
    args[2] = 0x3f800000u;                        /* hi = 1.0f */
    guest_call(FN_CLAMP_VA, 0u, g_edx, 3, args);   /* cdecl: no `this` (ecx 0) */
    return (float)guest_pop_st0();
}

/* A float-returning thiscall: ecx = obj, no stack arguments, result in ST0. */
static float thiscall_f0(uint32_t va, uint32_t obj)
{
    guest_call(va, obj, g_edx, 0, NULL);
    return (float)guest_pop_st0();
}

/* Send a crc'd message to the character's sound / event object (+0x12C -> +0x6C). */
static void send_to_character_event(uint32_t chr, uint32_t crc)
{
    uint32_t arg = crc;
    guest_call(FN_SEND_CRC_VA, *GUEST(uint32_t, *GUEST(uint32_t, chr + 0x12Cu) + 0x6Cu),
               g_edx, 1, &arg);
}

/*
 * 0x0004F9E0, the movement object's vtable +0x9C: "the player asked for a jump".
 * ecx = the movement object; the stack argument is the controller that asked,
 * which the routine never reads.
 *
 * It first decides whether the request is a plain hop or a jetpack launch, and
 * may play a sound (0x7419667F) for a hop that was not charged; then it asks the
 * state machine for the jump state (0x279E961B) when on the ground, or, when not
 * on the ground, for a flight state (0x65E86346) if a hit reaction is not
 * running, else for the reaction state (0xC164E438). Requesting a state also
 * ticks the machine, so the enter runs here.
 */
void movement_jump_request(void)
{
    const uint32_t m   = g_ecx;
    const uint32_t chr = GUEST_U32(m + 0xC0u);
    const uint32_t rec = GUEST_U32(m + 0xD8u);
    const uint32_t cur = *GUEST(uint32_t, rec);
    const uint32_t typ = GUEST_U32(chr + 0x1Cu);
    const uint32_t fsm = m + 0xCCu;
    uint32_t a[2];

    if (guest_call(FN_MOVE_STATE_VA, chr, g_edx, 0, NULL) == MOVE_SCRIPT_CONTROL)
        goto request;

    /* Every test below is `test ah,5` + jp / jnp, so each is a strict `<` with
     * NaN on the jump side (2026-12-16, re-read after DAH_READABLE=trace found
     * the same AND/OR and <=/< slips in the state handlers; the earlier version
     * here requested the jump on an empty tank and announced at equality). */

    /* supply below the type's low mark: announce it (0x4FA06) */
    if (gf(m + 0xE4u) < gf(typ + 0x278u))
        send_to_character_event(chr, 0x8C667FA8u);

    /* An empty tank refuses (0x4FA43 jnp: taken only for less). Otherwise the
     * jump goes ahead unless the character is low (0x81840 below type+0x1E4)
     * AND the supply is under the low mark - then it is refused too. */
    if (gf(m + 0xE4u) < gf(F_EPS6_VA))
        goto refuse;
    if (!(thiscall_f0(FN_MOVE_FLOAT_VA, chr) < gf(typ + 0x1E4u)))
        goto request;
    if (!(gf(m + 0xE4u) < gf(typ + 0x278u)))
        goto request;
refuse:
    /* thiscall vtable +0x6C: (0x7419667F, 0, 0, 0, 1, 0) */
    guest_call(GUEST_U32(GUEST_U32(m) + 0x6Cu), m, g_edx, 6,
               (const uint32_t[]){ 0x7419667Fu, 0u, 0u, 0u, 1u, 0u });
    return;

request:
    *GUEST(uint8_t, m + 0x10Du) = 1;      /* jump requested */
    *GUEST(uint8_t, m + 0x10Cu) = 0;      /* and not held (yet) */

    if (cur == ST_CLOSED) {
        if (*GUEST(uint32_t, rec) != ST_OPENING) {
            a[0] = ST_OPENING;
            if (guest_call(FN_STATE_REQ_VA, fsm, g_edx, 1, a) & 0xFF) {
                const uint32_t t[2] = { m, 0u };
                guest_call(FN_STATE_TICK_VA, fsm, g_edx, 2, t);
            }
        }
        return;
    }

    /* A reaction running - either value strictly above its epsilon (0x4FAD4,
     * 0x4FAED: je on mask 0x41) - means Hit; otherwise Active. */
    if (!(gf(m + 0xE8u) > gf(F_EPS6_VA)) && !(gf(chr + 0x350u) > gf(F_EPS4_VA))) {
        if (*GUEST(uint32_t, rec) != ST_ACTIVE) {
            a[0] = ST_ACTIVE;
            if (guest_call(FN_STATE_REQ_VA, fsm, g_edx, 1, a) & 0xFF) {
                const uint32_t t[2] = { m, 0u };
                guest_call(FN_STATE_TICK_VA, fsm, g_edx, 2, t);
            }
        }
        return;
    }

    if (*GUEST(uint32_t, rec) != ST_HIT) {
        a[0] = ST_HIT;
        if (guest_call(FN_STATE_REQ_VA, fsm, g_edx, 1, a) & 0xFF) {
            const uint32_t t[2] = { m, 0u };
            guest_call(FN_STATE_TICK_VA, fsm, g_edx, 2, t);
        }
    }
}

/*
 * 0x0004F800, the movement object's message handler (vtable +0x08).
 * ecx = the movement object; the stack argument is the message, whose type is
 * the dword at +0x04 and whose sub-id is the dword at +0x08.
 *
 * Anything it does not take goes to the unhandled path (0x0010B4C0), which is
 * what evaluates the object's graph / animation events.
 */
void movement_message(void)
{
    const uint32_t m   = g_ecx;
    const uint32_t msg = guest_arg(0);
    const uint32_t fsm = m + 0xCCu;

    switch (GUEST_U32(msg + 4u)) {

    case MSG_JUMP: {
        const uint32_t sub = GUEST_U32(msg + 8u);
        /* Only the two jump sub-ids are swallowed while jumping is disabled; any
         * other sub-id goes on to the base handler regardless (0x4F915..0x4F955). */
        if (sub == SUB_JUMP_DOWN) {
            if (*GUEST(uint8_t, m + 0x10Eu))   /* jump disabled: swallow it */
                return;
            *GUEST(uint8_t, m + 0x10Cu) = 1;   /* jump held */
        } else if (sub == SUB_JUMP_UP) {
            if (*GUEST(uint8_t, m + 0x10Eu))
                return;
            *GUEST(uint8_t, m + 0x10Cu) = 0;
        }
        guest_call(FN_UNHANDLED_VA, m, g_edx, 1, &msg);
        return;
    }

    case MSG_RECHARGE: {
        const uint32_t rec = GUEST_U32(m + 0xD8u);
        const uint32_t st  = *GUEST(uint32_t, rec);
        const float dt     = gf(msg + 8u);

        if (st != ST_ACTIVE && st != ST_SPUTTER && st != ST_HIT) {
            /* strictly below full: `test ah,5` + `jp` skips greater, equal and
             * unordered. An earlier `<=` refilled a full tank every frame. */
            if (gf(m + 0xE4u) < gf(F_ONE_VA)) {
                const uint32_t chr = GUEST_U32(m + 0xC0u);
                const uint32_t typ = GUEST_U32(chr + 0x1Cu);
                /* which rate the timer runs at depends on the state */
                /* +0x274 in Closed and in closing, +0x270 otherwise (0x4F884) */
                const float rate = gf(st == ST_CLOSED || st == ST_CLOSING ? typ + 0x274u
                                                                          : typ + 0x270u);
                /* fld rate; fmul dt; fadd supply: one rounding, on the store */
                *GUEST(float, m + 0xE4u) = (float)x87_add(x87_mul(rate, dt), gf(m + 0xE4u));
                *GUEST(float, m + 0xE4u) = clamp01(gf(m + 0xE4u));
                if (gf(m + 0xE4u) == gf(F_ONE_VA))
                    send_to_character_event(chr, 0x28A392C8u);
            }
        }
        *GUEST(float, m + 0xE8u) = gf(m + 0xE8u) - dt;
        guest_call(FN_UNHANDLED_VA, m, g_edx, 1, &msg);
        return;
    }

    case MSG_SIMULATE: {
        const uint32_t t[2] = { m, GUEST_U32(msg + 8u) };
        guest_call(FN_STATE_TICK_VA, fsm, g_edx, 2, t);
        guest_call(FN_UNHANDLED_VA, m, g_edx, 1, &msg);
        return;
    }

    default:
        guest_call(FN_UNHANDLED_VA, m, g_edx, 1, &msg);
        return;
    }
}

/*
 * 0x0004FC30, movement vtable +0xA4: the thrust step. thiscall, ecx = the
 * movement object, one stack argument (the thrust input, a float), `ret 4`.
 * Read from the disassembly instruction by instruction (2026-12-16); the port
 * brief in issue 002 had five errors that this follows the code on instead --
 * E is a min, not a max; -1000 is for a null pointer, not for x == ebx; put_away
 * fires for input < 1e-6, strictly; the ground timer runs when NOT thrusting;
 * the ramp scales the impulse by k, not by the strength.
 *
 * In order:
 *  1. E, the height above what is below (clamped, floored at 0):
 *       a = pos.z - f(char)       pos = [char+0x18] vt+0, f = 0x81850
 *       t = x ? x->+0x34 : -1000  x = [[[world]+0x3050]]+0x30
 *       b = pos.z - t
 *       E = min(min(a, b), c)     c = 0x81840 (char), ties and NaN take the
 *                                 later operand, exactly as fcomp + mask 0x41
 *       E < 0 -> 0
 *  2. Not deployed (vt+0x94, state != Closed): the ground timer +0xEC = 0.
 *     Deployed: if thrusting (vt+0x98: Opening or Active) and input < 1e-6, put
 *     the pack away (vt+0xA0). Then thrusting -> timer = 0; otherwise the timer
 *     notes the world time once E < type+0x1E4 and, 0.5 s later, requests
 *     closing (0x4FBF0).
 *  3. Thrusting and +0x10C clear: unless char+0x361, drain the supply by
 *     world dt x type+0x26C, clamped to [0, 1]. Then the impulse:
 *       impulse = input x type+0x25C, strength = type+0x260
 *       above type+0x264 - 1 they ramp down by k = 1 - (E - h0) / (h - h0),
 *       clamped to [0, 1] (input's own slot keeps k)
 *       dir = normalise(stick.x, stick.y, (1 - |stick|) / 2), x 10 x world dt
 *       vel += dir; vel.z = approach(vel.z, strength, (1 + max(-vel.z, 0))
 *                                    x impulse x world dt)
 *
 * The stack frame is the original's: E0 = esp at entry; locals at E0 - 0x28 ..
 * E0 - 0x04, because the vector helpers and the velocity getter write through
 * pointers into it. */
#define FN_STACK_POS_VA    0x00081850u  /* ecx = character: a height, ST0 */
#define FN_REQ_CLOSING_VA  0x0004FBF0u  /* ecx = movement: request closing */
#define FN_VEC2_LEN_VA     0x000D4E10u  /* ecx = vec: |(x, y)|, ST0 */
#define FN_VEC3_NORM_VA    0x000D5010u  /* ecx = vec: normalise in place */
#define FN_VEC3_SCALE_VA   0x000D4A90u  /* ecx = vec, arg = s: scale in place */
#define FN_VEC3_ADD_VA     0x000D4770u  /* ecx = out, edx = a, arg = &b */
#define FN_APPROACH_VA     0x0010EFB0u  /* stdcall (cur, target, step): ST0 */
#define WORLD_PTR_VA       0x00286768u
#define F_ZERO_VA          0x00225C20u  /* 0.0f */
#define F_HALF_SEC_VA      0x00229984u  /* 0.5f: the ground time before closing */
#define F_V_ONE_A_VA       0x00247570u  /* 1.0f */
#define F_V_ONE_B_VA       0x00247574u  /* 1.0f */
#define F_V_TEN_VA         0x00247578u  /* 10.0f */
#define F_V_HALF_VA        0x0024757Cu  /* 0.5f */
#define F_FAR_BELOW        0xC47A0000u  /* -1000.0f, as an immediate */

static uint32_t f2u_m(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
static uint32_t vcall_m(uint32_t obj, uint32_t off, unsigned n, const uint32_t *a)
{
    return guest_call(GUEST_U32(GUEST_U32(obj) + off), obj, g_edx, n, a);
}

static void movement_thrust_step(uint32_t m, uint32_t E0)
{
    const uint32_t L_E = E0 - 0x28u, L_TMP = E0 - 0x24u, L_DT = E0 - 0x20u,
                   L_STR = E0 - 0x1Cu, VEL = E0 - 0x18u, DIR = E0 - 0x0Cu,
                   A_IN = E0 + 4u;
    const uint32_t world = GUEST_U32(WORLD_PTR_VA);
    uint32_t chr = GUEST_U32(m + 0xC0u);
    const uint32_t typ = GUEST_U32(chr + 0x1Cu);
    GUEST_U32(L_DT) = GUEST_U32(world + 0x10u);

    /* 1. E */
    uint32_t pos = vcall_m(chr + 0x18u, 0x00u, 0, NULL);
    guest_thiscall(FN_STACK_POS_VA, GUEST_U32(m + 0xC0u), 0, NULL);
    double h = guest_pop_st0();
    *GUEST(float, L_TMP) = (float)x87_sub(gf(pos + 8u), h);              /* a */
    const uint32_t x = GUEST_U32(GUEST_U32(GUEST_U32(world + 0x3050u)) + 0x30u);
    GUEST_U32(L_STR) = x ? GUEST_U32(x + 0x34u) : F_FAR_BELOW;           /* t */
    chr = GUEST_U32(m + 0xC0u);
    pos = vcall_m(chr + 0x18u, 0x00u, 0, NULL);
    *GUEST(float, L_STR) = (float)x87_sub(gf(pos + 8u), gf(L_STR));      /* b */
    guest_thiscall(FN_MOVE_FLOAT_VA, GUEST_U32(m + 0xC0u), 0, NULL);
    *GUEST(float, L_E) = (float)guest_pop_st0();                          /* c */
    {
        const float a = gf(L_TMP), b = gf(L_STR), c = gf(L_E);
        const float lo = (a > b) ? b : a;
        *GUEST(float, L_E) = (c > lo) ? lo : c;
        if (gf(L_E) < gf(F_ZERO_VA))
            GUEST_U32(L_E) = 0u;
    }

    /* 2. deployment, put-away and the ground timer */
    if (!(vcall_m(m, 0x94u, 0, NULL) & 0xFFu)) {
        GUEST_U32(m + 0xECu) = 0u;
    } else {
        if ((vcall_m(m, 0x98u, 0, NULL) & 0xFFu) && gf(A_IN) < gf(F_EPS6_VA))
            vcall_m(m, 0xA0u, 0, NULL);
        if (vcall_m(m, 0x98u, 0, NULL) & 0xFFu) {
            GUEST_U32(m + 0xECu) = 0u;
        } else {
            const float now = gf(world + 0x0Cu);
            if (gf(m + 0xECu) < gf(F_EPS6_VA)) {
                if (gf(L_E) < gf(typ + 0x1E4u))
                    *GUEST(float, m + 0xECu) = now;
            } else if (x87_sub(now, gf(m + 0xECu)) > gf(F_HALF_SEC_VA)) {
                guest_thiscall(FN_REQ_CLOSING_VA, m, 0, NULL);
            }
        }
    }

    /* 3. drain and impulse: thrusting, and +0x10C clear */
    if (!(vcall_m(m, 0x98u, 0, NULL) & 0xFFu))
        return;
    if (*GUEST(uint8_t, m + 0x10Cu))
        return;
    if (!*GUEST(uint8_t, GUEST_U32(m + 0xC0u) + 0x361u)) {
        const float s = (float)x87_sub(gf(m + 0xE4u), x87_mul(gf(L_DT), gf(typ + 0x26Cu)));
        *GUEST(float, m + 0xE4u) = s;
        *GUEST(float, L_TMP) = s;
        if (!(gf(F_ZERO_VA) < s))
            *GUEST(float, m + 0xE4u) = gf(F_ZERO_VA);
        else
            *GUEST(float, m + 0xE4u) = (s > gf(F_ONE_VA)) ? gf(F_ONE_VA) : s;
    }
    *GUEST(float, L_TMP) = (float)x87_mul(gf(A_IN), gf(typ + 0x25Cu));  /* impulse */
    GUEST_U32(L_STR) = GUEST_U32(typ + 0x260u);                           /* strength */
    {
        const double h0 = x87_sub(gf(typ + 0x264u), gf(F_ONE_VA));
        if (gf(L_E) > h0) {
            const double q = x87_div(x87_sub(gf(L_E), h0), x87_sub(gf(typ + 0x264u), h0));
            *GUEST(float, A_IN) = (float)x87_sub(gf(F_ONE_VA), q);       /* k */
            double k;
            if (!(gf(F_ZERO_VA) < gf(A_IN)))
                k = gf(F_ZERO_VA);
            else
                k = (gf(A_IN) > gf(F_ONE_VA)) ? gf(F_ONE_VA) : gf(A_IN);
            *GUEST(float, L_STR) = (float)x87_mul(gf(L_STR), k);
            *GUEST(float, L_TMP) = (float)x87_mul(k, gf(L_TMP));
        }
    }

    /* the stick, lifted into 3-D and normalised; added to the velocity */
    const double len = (guest_thiscall(FN_VEC2_LEN_VA, m + 0xC4u, 0, NULL), guest_pop_st0());
    GUEST_U32(DIR + 0u) = GUEST_U32(m + 0xC4u);
    GUEST_U32(DIR + 4u) = GUEST_U32(m + 0xC8u);
    *GUEST(float, DIR + 8u) = (float)x87_mul(x87_sub(gf(F_ONE_VA), len), gf(F_V_HALF_VA));
    guest_thiscall(FN_VEC3_NORM_VA, DIR, 0, NULL);
    const uint32_t sc = f2u_m((float)x87_mul(gf(F_V_TEN_VA), gf(L_DT)));
    guest_thiscall(FN_VEC3_SCALE_VA, DIR, 1, &sc);
    chr = GUEST_U32(m + 0xC0u);
    const uint32_t vel_out = VEL;
    vcall_m(chr + 0xC0u, 0x18u, 1, &vel_out);
    const uint32_t dir_in = DIR;
    guest_call(FN_VEC3_ADD_VA, VEL, VEL, 1, &dir_in);

    /* the vertical approaches the strength, faster while falling */
    double fall = -x87_mul(gf(F_V_ONE_B_VA), gf(VEL + 8u));
    if (fall < gf(F_ZERO_VA))
        fall = gf(F_ZERO_VA);
    const float step = (float)x87_mul(x87_mul(x87_add(gf(F_V_ONE_A_VA), fall), gf(L_TMP)), gf(L_DT));
    const uint32_t ap[3] = { GUEST_U32(VEL + 8u), GUEST_U32(L_STR), f2u_m(step) };
    guest_call(FN_APPROACH_VA, 0u, g_edx, 3, ap);
    *GUEST(float, VEL + 8u) = (float)guest_pop_st0();
    chr = GUEST_U32(m + 0xC0u);
    vcall_m(chr + 0xC0u, 0x1Cu, 1, &vel_out);
}

/* ---- glue ---- */

void movement_glue_thrust_step(void)
{
    const uint32_t E0 = g_esp;
    g_esp = E0 - 0x34u;                  /* 0x28 of locals, ebx esi edi */
    movement_thrust_step(g_ecx, E0);
    g_esp = E0;
    guest_return(4);
}


void movement_glue_jump_request(void)
{
    movement_jump_request();
    /* The original ends in a plain `ret` (0x0004FB43): the caller pops the
     * argument, so the glue must not. Popping it here corrupts the caller's
     * stack and shows up later as wild vtable loads. */
    guest_return(0);
}

void movement_glue_message(void)
{
    movement_message();
    guest_return(4);
}

/* Both call into unported code whose writes cannot be listed, so the shadow
 * harness runs the original for these; they are checked by running on them. */
int movement_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }
