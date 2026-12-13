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
    guest_call(FN_CLAMP_VA, g_ecx, g_edx, 3, args);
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

    /* A charge timer still above the type's threshold means the hop is charged
     * enough to announce itself. */
    if (gf(m + 0xE4u) <= gf(typ + 0x278u))
        send_to_character_event(chr, 0x8C667FA8u);

    if (gf(m + 0xE4u) > gf(F_EPS6_VA)) {
        /* Nearly spent, or moving too fast: launch regardless of the sound. */
        if (thiscall_f0(FN_MOVE_FLOAT_VA, chr) > gf(typ + 0x1E4u))
            goto request;
        if (gf(m + 0xE4u) > gf(typ + 0x278u))
            goto request;
        /* thiscall vtable +0x6C: (0x7419667F, 0, 0, 0, 1, 0) */
        guest_call(GUEST_U32(GUEST_U32(m) + 0x6Cu), m, g_edx, 6,
                   (const uint32_t[]){ 0x7419667Fu, 0u, 0u, 0u, 1u, 0u });
        return;
    }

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

    if (gf(m + 0xE8u) > gf(F_EPS6_VA) && gf(chr + 0x350u) > gf(F_EPS4_VA)) {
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
        if (*GUEST(uint8_t, m + 0x10Eu))       /* jump disabled: swallow it */
            return;
        if (sub == SUB_JUMP_DOWN) {
            *GUEST(uint8_t, m + 0x10Cu) = 1;   /* jump held */
        } else {
            if (sub == SUB_JUMP_UP)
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
            if (gf(m + 0xE4u) <= gf(F_ONE_VA)) {
                const uint32_t chr = GUEST_U32(m + 0xC0u);
                const uint32_t typ = GUEST_U32(chr + 0x1Cu);
                /* which rate the timer runs at depends on the state */
                const float rate = gf(st == ST_CLOSING ? typ + 0x274u : typ + 0x270u);
                *GUEST(float, m + 0xE4u) = clamp01(gf(m + 0xE4u) + rate * dt);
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

/* ---- glue ---- */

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
