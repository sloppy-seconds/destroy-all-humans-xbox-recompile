/*
 * Two of the seven state handlers of the movement object's state machine.
 *
 * The movement object (the character's +0x88) runs a state machine at +0xCC: a
 * states array, a count, records of 0x10 bytes whose first dword is the state's
 * crc, and the current record at +0xD8 - all of that read from 0x0004F6B0, the
 * lookup, which walks the array and stores the match at +0x10.
 *
 * The handlers are installed as a static table at 0x002475A0, seven records of
 * 0x10 bytes { handler, 0 }, written by 0x001AE4B0:
 *
 *   +0x00 0x0004F7D0   +0x10 0x0004FFD0   +0x20 0x00050120   +0x30 0x00050300
 *   +0x40 0x000503D0   +0x50 0x000504E0   +0x60 0x000505E0
 *
 * Which handler belongs to which state is not recorded in the image, so both
 * bindings below were measured instead of guessed: a temporary log of the current
 * state's crc at each entry, on `farm_jetpack` for 150 s, showed 0x00050300
 * addressed only while the current state was 0x0CFD2AF7 and 0x000504E0 only while
 * it was 0xD08C8E0B. An earlier reading of this code guessed "Opening" for
 * 0x00050300 from what it transitions to; the run says Sputter, and Sputter fits
 * the behaviour better too.
 *
 * The state names are measurements as well. The disc stores them as crcs with no
 * reverse table, so the words below are the ones whose crc the game computes - a
 * search of the Lua scripts, the system dictionary and every identifier-shaped
 * string in the image. The crc is case-insensitive, so the casing is not known:
 *
 *   0xF1BE7E52 "Closed"    0x279E961B "Opening"   0x65E86346 "Active"
 *   0xD08C8E0B "Inactive"  0x0CFD2AF7 "Sputter"   0xC164E438 "Hit"
 *   0x130F6F1E "closing"
 *
 * and the messages they are addressed with are 0x9E7EDF34 "Enter",
 * 0xBDF7C019 "Process", 0x37EC8C25 "Exit", 0xD2EB1B81 "Simulate",
 * 0xCFB61F0B "Recharge" and 0xFAA22138 "Animate". The two sounds the jump path
 * names, crypto_fulljetpack and crypto_nojetpack, are the check that this is a
 * list of findings rather than a list of coincidences.
 *
 * So the machine is the jetpack's lifecycle - closed, opening, active, inactive,
 * sputter, closing - with a damage reaction state in it, not the
 * ground/jump/flight/hover/swim machine an earlier reading of this code guessed.
 *
 * Both routines are thiscalls on the movement object with two stack arguments,
 * the message crc first (the second is never read), and both end in `ret 8`.
 *
 * Neither writes the object directly: everything they change happens inside the
 * state request, the state tick and the per-message tail, none of which is
 * ported, so both decline the shadow write comparison and are checked by running
 * the game on them.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "readable.h"

/* The state machine embedded in the movement object at +0xCC, as far as the
 * lookup and these handlers use it. */
typedef struct {
    uint32_t states;        /* +0x00 array of state records, stride 0x10 */
    uint32_t count;         /* +0x04 */
    uint32_t other_state;   /* +0x08 a state record too: 0x2475B8 (Active) was read
                             * here while +0x0C held 0x2475C8 (Sputter). Which of the
                             * two is previous and which is pending is not established. */
    uint32_t current;       /* +0x0C the current state's record; its crc is *[+0x0C] */
    uint32_t pending;       /* +0x10 where the lookup leaves a match; the object's +0xE0
                             * byte is set to 1 by the constructor just after it. The fsm
                             * runs to +0xE3, so the next field in the object is at +0xE4. */
} StateMachine;

/* The movement object, as far as these two handlers see it. Guest addresses are
 * values, so these are reached through GUEST(); the padding is explicit so the
 * offsets stay the game's. */
typedef struct {
    uint32_t vtable;        /* +0x00 */
    uint8_t unknown_0x04[0x24];
    uint32_t animated;      /* +0x28 the object clips are started on */
    uint8_t unknown_0x2C[0x94];
    uint32_t character;     /* +0xC0 */
    uint8_t unknown_0xC4[0x08];
    StateMachine fsm;       /* +0xCC the state machine, embedded by value: 0x14 bytes,
                             * +0xCC..+0xDF. An earlier version said 16 and padded a
                             * dword at +0xDC on top, which put every field below 4
                             * bytes late - recharge read +0xE8, the band went to
                             * +0x114 - and a shadow that compared only the declared
                             * (wrong) offsets passed it. DAH_READABLE=trace caught it
                             * (2026-12-16); the asserts below keep it caught. */
    uint32_t unknown_0xE0;
    float recharge;         /* +0xE4 the thrust supply, clamped to [0, 1] */
    float reaction;         /* +0xE8 the hit-reaction countdown, written by the damage handler */
    uint8_t unknown_0xEC[0x20];
    uint8_t jump_held;      /* +0x10C */
    uint8_t jump_requested; /* +0x10D */
    uint8_t jump_disabled;  /* +0x10E */
    uint8_t unknown_0x10F;
    int32_t thrust_band;    /* +0x110 the last thrust band 0x0004F5C0 started a clip for
                             * (0..3); the constructor 0x00050690 zeroes it */
} Movement;
_Static_assert(sizeof(StateMachine) == 0x14, "the embedded fsm is five dwords");
_Static_assert(offsetof(Movement, fsm) == 0xCC, "movement +0xCC");
_Static_assert(offsetof(Movement, recharge) == 0xE4, "movement +0xE4");
_Static_assert(offsetof(Movement, reaction) == 0xE8, "movement +0xE8");
_Static_assert(offsetof(Movement, jump_held) == 0x10C, "movement +0x10C");
_Static_assert(offsetof(Movement, jump_requested) == 0x10D, "movement +0x10D");
_Static_assert(offsetof(Movement, jump_disabled) == 0x10E, "movement +0x10E");
_Static_assert(offsetof(Movement, thrust_band) == 0x110, "movement +0x110");
_Static_assert(offsetof(Movement, character) == 0xC0, "movement +0xC0");
_Static_assert(offsetof(Movement, animated) == 0x28, "movement +0x28");

/* The character, as far as the reaction test reaches into it. */
typedef struct {
    uint8_t unknown_0x00[0x1C];
    uint32_t type_record;   /* +0x1C */
    uint8_t unknown_0x20[0x330];
    float reaction_allowed; /* +0x350 */
    uint8_t unknown_0x354[0x0D];
    uint8_t unknown_0x361;  /* +0x361: read as a gate that picks a constant thrust
                             * rate over the type record's own. Why, is not known. */
} Character;

/* The character's type record, as far as the Active state reads it. */
typedef struct {
    uint8_t unknown_0x00[0x26C];
    float supply_rate;    /* +0x26C */
} TypeRecord;

/* The movement object's vtable, as far as these handlers reach into it. */
typedef struct {
    uint8_t unknown_0x00[0x6C];
    uint32_t announce;    /* +0x6C */
} MovementVtable;

/* The object at the movement object's +0x28 (its animated instance) and that
 * instance's animator, as far as the clip gate reads them (anim_channels.c has the
 * channel layout). An earlier version declared the animator pointer as the second
 * dword - at +0x04, not +0x08 - and so read the wrong word; DAH_READABLE=trace
 * caught it (2026-12-16). */
typedef struct {
    uint32_t unknown_0x00;
    uint32_t unknown_0x04;
    uint32_t animator;      /* +0x08 the channel array, or 0 */
} Animated;
_Static_assert(offsetof(Animated, animator) == 0x08, "instance +0x08 is the animator");

typedef struct {
    uint32_t channel0_clip; /* +0x00 channel 0's clip, 0 for none */
    uint8_t unknown_0x04[0x1CC];
    uint8_t unknown_0x1D0;  /* +0x1D0 a byte the gate requires set; meaning not known */
} AnimState;
_Static_assert(offsetof(AnimState, unknown_0x1D0) == 0x1D0, "animator +0x1D0");

_Static_assert(offsetof(Character, type_record) == 0x1C, "character +0x1C");
_Static_assert(offsetof(Character, reaction_allowed) == 0x350, "character +0x350");
_Static_assert(offsetof(Character, unknown_0x361) == 0x361, "character +0x361");
_Static_assert(offsetof(TypeRecord, supply_rate) == 0x26C, "type record +0x26C");
_Static_assert(offsetof(MovementVtable, announce) == 0x6C, "movement vtable +0x6C");

#define MOVEMENT(va)    GUEST(Movement, va)
#define CHARACTER(va)   GUEST(Character, va)
#define VTABLE(m)       GUEST(MovementVtable, MOVEMENT(m)->vtable)
#define FSM(m)          ((uint32_t)(m) + offsetof(Movement, fsm))

/* the messages a state is addressed with */
#define MSG_ENTER       0x9E7EDF34u
#define MSG_PROCESS     0xBDF7C019u
#define MSG_EXIT        0x37EC8C25u

/* the states named above */
#define ST_ACTIVE       0x65E86346u
#define ST_INACTIVE     0xD08C8E0Bu
#define ST_SPUTTER      0x0CFD2AF7u
#define ST_CLOSED       0xF1BE7E52u
#define ST_HIT          0xC164E438u
#define ST_CLOSING      0x130F6F1Eu

/*
 * The whole state table, which is worth writing down because it took three ways
 * of finding it to agree on. The records are 16 bytes at 0x00247598, stride 0x10,
 * as { name crc at +0x00, zero, handler at +0x08, zero }. The handler pointers
 * are not in the image: a block at 0x001AE4B0 stores them there at startup, which
 * is what makes the pairing static rather than inferred.
 *
 * The words in the left column are ours, not the game's. None of them hashes to the
 * crc beside it under the engine's own hash (CRC-32/MPEG-2, seed 0, lowercased - see
 * web/assets/src/crc.ts), in either case, and neither do the older ground/jump/flight
 * guesses. The handler pairing stands on its three measurements; the labels do not.
 *
 *   Closed    F1BE7E52  0x0004F7D0      Hit        C164E438  0x000503D0
 *   Opening   279E961B  0x0004FFD0      Inactive   D08C8E0B  0x000504E0
 *   Active    65E86346  0x00050120      closing    130F6F1E  0x000505E0
 *   Sputter   0CFD2AF7  0x00050300
 *
 * The state pointer the movement object holds addresses the crc dword itself,
 * so the handler is at [state + 8], not [state - 8]. Three independent checks
 * agree with this: the farm_jetpack route addresses 0x00050300 only under
 * Sputter, 0x000504E0 only under Inactive and 0x000505E0 only under closing,
 * and each handler's own branches make sense for the state named here - the Hit
 * handler, for instance, spends the reaction and then leaves, and never asks for
 * Hit. Only Hit is unobserved: no route in tools/routes/ damages the player.
 */

/* guest routines these two call into */
#define FN_STATE_REQ_VA   0x0004F6B0u  /* ecx = fsm: find a state by crc, make it pending */
#define FN_STATE_TICK_VA  0x000991A0u  /* ecx = fsm: leave / enter / update */
#define FN_THRUST_BAND_VA 0x0004F5C0u  /* ecx = movement object: the thrust band updater */
#define FN_PLAY_CLIP_VA   0x00108EA0u  /* ecx = the object's +0x28: start a clip by name crc */
#define FN_ANIM_PROGRESS_VA 0x00028220u  /* ecx = movement object, 1 zero arg: a float in ST0 */
#define FN_SUB_UPDATE_VA  0x00094A90u  /* ecx = movement object + 0xF0, one float */
#define FN_SUB_STOP_VA    0x00094AE0u  /* ecx = movement object + 0xF0 */
#define FN_CHAR_ENTER_VA  0x0007E410u  /* ecx = character */
#define FN_CHAR_EXIT_VA   0x0007E430u  /* ecx = character */
#define FN_CLIP_DURATION_VA 0x0004F470u /* channel_clip_duration (anim_channels.c): (index) -> ST0, ret 4 */
#define FN_SET_RATE_VA    0x0004F4C0u  /* channel_set_rate (anim_channels.c): (rate, index), ret 8 */
#define FN_CHAR_MOVE_VA   0x0007E5D0u  /* ecx = character, one arg: 0, or the movement object */
#define FN_SHUTDOWN_TAIL_VA 0x000585E0u /* ecx = movement object, no args: where shutdown continues */
#define F_EPS4_VA         0x00229974u  /* 1e-4f */
#define F_EPS6_VA         0x00229970u  /* 1e-6f */
#define F_ONE_VA          0x00225C28u  /* 1.0f */

static float gf(uint32_t va) { return *GUEST(float, va); }

/* The state's own tail, run on the movement object after a handled message. */
/* The float bit pattern, to pass a float where guest_call takes a uint32_t. */
static uint32_t f2u(float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

/* the thrust band thresholds, and the clip each band starts on animation channel 3 */
#define F_QUARTER_VA      0x00229980u  /* 0.25f */
#define F_HALF_VA         0x00229984u  /* 0.5f */
#define F_THREE_QUARTER_VA 0x00229988u /* 0.75f */
#define THRUST_CHANNEL    3u
static const uint32_t k_thrust_band_clip[4] = {
    0x1797E7E6u, 0x86CDA2DAu, 0x57341AE9u, 0x023642AAu,
};

/*
 * Which band the thrust supply falls in: 0 below 0.25, 1 up to and including 0.5,
 * 2 up to and including 0.75, 3 above. Every one of the game's four tests is false
 * for a NaN, which therefore falls through to band 0 - exactly
 * what the same comparisons do in C.
 */
static int thrust_band_of(float supply)
{
    if (supply < gf(F_QUARTER_VA))
        return 0;
    if (supply <= gf(F_HALF_VA))
        return 1;
    if (supply <= gf(F_THREE_QUARTER_VA))
        return 2;
    if (supply > gf(F_THREE_QUARTER_VA))
        return 3;
    return 0;
}

/*
 * 0x0004F5C0 - the thrust band updater, which every state handler ends by tailing
 * into. It sorts the thrust supply at +0xE4 into a band (thrust_band_of) and, when
 * the band differs from the one remembered at +0x110, remembers it and starts that
 * band's clip on channel 3 of the jetpack's own animated object (+0x28) - the
 * jetpack model's thrust animation, from the Lod's clip table (issues/041):
 *
 *   0 0x1797E7E6   1 0x86CDA2DA   2 0x57341AE9   3 0x023642AA
 *
 * Band 3 is the exception: it starts its clip on every call, changed or not, so at
 * full thrust the clip is restarted each frame and holds its first pose. The start
 * passes (clip, the movement object, channel 3, 0, 0), as every clip start in this
 * file does.
 */
void movement_thrust_band_update(uint32_t m)
{
    Movement *mv = MOVEMENT(m);
    const int band = thrust_band_of(mv->recharge);

    if (band == mv->thrust_band && band != 3)
        return;
    mv->thrust_band = band;
    guest_thiscall(FN_PLAY_CLIP_VA, mv->animated, 5,
                   (const uint32_t[]){ k_thrust_band_clip[band], m, THRUST_CHANNEL, 0u, 0u });
}

/* Called as the original calls it - through 0x0004F5C0 - so the call the game
 * makes is the call the port makes (DAH_READABLE=trace compares exactly that). */
static void thrust_band_update(uint32_t m)
{
    guest_thiscall(FN_THRUST_BAND_VA, m, 0, NULL);
}

/*
 * Ask the state machine for `crc`, and tick it if the state exists. The lookup
 * answers in its low byte; the tick takes the movement object and a zero.
 */
static void state_request(uint32_t fsm, uint32_t m, uint32_t crc)
{
    if (guest_thiscall(FN_STATE_REQ_VA, fsm, 1, &crc) & 0xFF) {
        const uint32_t t[2] = { m, 0u };
        guest_thiscall(FN_STATE_TICK_VA, fsm, 2, t);
    }
}

/*
 * thiscall vtable +0x6C on the movement object: (crc, 0, 0, 0, 1, 0). The jump
 * request uses the same slot with a sound crc (0x7419667F); these three crcs are
 * not reproduced by any script or image string, so what is announced is not
 * known, only the shape of the call is.
 */
static void announce(uint32_t m, uint32_t crc)
{
    const uint32_t fn = VTABLE(m)->announce;
    guest_thiscall(fn, m, 6, (const uint32_t[]){ crc, 0u, 0u, 0u, 1u, 0u });
}

/* Start a clip on the object at the movement object's +0x28, by name crc. */
/* The fifth argument is a float: a start offset into the clip, in the clip's own
 * units. Active's Enter passes 1.0 minus the thrust supply, so the animation
 * begins part-way through according to how much thrust is left. */
static void play_clip_at(uint32_t m, uint32_t crc, uint32_t start)
{
    guest_thiscall(FN_PLAY_CLIP_VA, MOVEMENT(m)->animated, 5,
               (const uint32_t[]){ crc, m, 0u, 0u, start });
}

static void play_clip(uint32_t m, uint32_t crc)
{
    play_clip_at(m, crc, 0u);
}

/* The current state's name crc, or 0 when there is no current state.
 *
 * The current state's record is fsm+0x0C, i.e. the movement object's +0xD8, and
 * the record's first dword is the crc. Read it through the fsm: the constructor at
 * 0x00050690 initialises fsm+0x00 through fsm+0x14, so the object's +0xD8 and +0xDC
 * are the fsm's own current and pending, and a field placed after the fsm starts at
 * +0xE4. Reading +0xD8 as a loose field instead of as fsm.current is what silently
 * returned 0 here before - the struct, not the game, was what was wrong. */
static uint32_t current_state(uint32_t m)
{
    const uint32_t rec = MOVEMENT(m)->fsm.current;
    return rec ? *GUEST(uint32_t, rec) : 0u;
}

/*
 * A hit reaction is running while its countdown OR the character's +0x350 is above
 * 1e-4, each with a strict greater-than (a NaN counts as not above).
 */
static bool reaction_running(uint32_t m)
{
    /* EITHER value: each `fcomp` + `test ah,0x41` + `je` jumps to the reaction
     * path on its own, the first without looking at the second. An earlier version
     * of this had && - DAH_READABLE=trace caught it (2026-12-16). */
    return gf(m + offsetof(Movement, reaction)) > gf(F_EPS4_VA)
        || gf(CHARACTER(MOVEMENT(m)->character)->reaction_allowed) > gf(F_EPS4_VA);
}

/*
 * The same two values, compared the other way by 0x000503D0: there both must be
 * strictly *below* 1e-4 for the body to run. That is not the negation of
 * reaction_running - they differ at exactly 1e-4, and on a NaN - so it is kept
 * separate rather than folded in.
 */
static bool reaction_clear(uint32_t m)
{
    return gf(m + offsetof(Movement, reaction)) < gf(F_EPS4_VA)
        && gf(CHARACTER(MOVEMENT(m)->character)->reaction_allowed) < gf(F_EPS4_VA);
}

/*
 * 0x00050300 - the "Sputter" state's handler (measured: it is only ever addressed
 * while the current state is 0x0CFD2AF7), the state the jetpack reaches when its
 * thrust is spent.
 *
 * Enter does nothing. Process, when no hit reaction is running, goes back to
 * Active if a jump is still requested - the player pressed jump again and there
 * is thrust - and settles into Inactive otherwise; a jump that is held means
 * "stay". With a reaction running it goes to Hit.
 */
void movement_state_sputter(uint32_t m, uint32_t msg)
{
    const Movement *const mv = MOVEMENT(m);

    if (msg != MSG_PROCESS)
        return;

    if (!reaction_running(m)) {
        if (!mv->jump_held) {
            if (mv->jump_requested) {
                if (current_state(m) != ST_ACTIVE)
                    state_request(FSM(m), m, ST_ACTIVE);
            } else if (current_state(m) != ST_INACTIVE) {
                state_request(FSM(m), m, ST_INACTIVE);
            }
        }
    } else if (current_state(m) != ST_HIT) {
        state_request(FSM(m), m, ST_HIT);
    }

    thrust_band_update(m);
}

/*
 * 0x000504E0 - the "Inactive" state's handler (measured the same way: only ever
 * addressed while the current state is 0xD08C8E0B), and its Enter plays the clip
 * of the same name.
 *
 * Enter starts that clip and announces 0xD93CD9D7; Exit announces 0xD537C1C3.
 * Process, with no reaction running, announces 0xB1BB226A unless a jump is
 * requested, in which case it leaves the message alone; with a reaction running
 * it goes to Hit.
 */
void movement_state_inactive(uint32_t m, uint32_t msg)
{
    if (msg == MSG_ENTER) {
        play_clip(m, ST_INACTIVE);
        announce(m, 0xD93CD9D7u);
        return;
    }
    if (msg == MSG_EXIT) {
        announce(m, 0xD537C1C3u);
        return;
    }
    if (msg != MSG_PROCESS)
        return;

    if (!reaction_running(m)) {
        if (MOVEMENT(m)->jump_requested)      /* a jump wants Active: not ours */
            return;
        announce(m, 0xB1BB226Au);
        return;
    }
    if (current_state(m) != ST_HIT)
        state_request(FSM(m), m, ST_HIT);
    thrust_band_update(m);
}

/* The sub-object embedded at the movement object's +0x14, called through its own
 * vtable's first slot with a 0 or 1. What it switches is not established. */
static void sub14_set(uint32_t m, uint32_t v)
{
    const uint32_t o = m + 0x14u;
    /* [o] is the vtable; the call is through its first slot, so dereference it
     * once more. Passing the vtable itself calls a table of pointers as code. */
    const uint32_t fn = *GUEST(uint32_t, *GUEST(uint32_t, o));
    guest_thiscall(fn, o, 1, &v);
}

/*
 * Is a clip still playing on the movement object's animation channel 0?
 *
 * The gate is three tests on the animation state ([[m+0x28]+8]): that it exists,
 * that its +0x1D0 byte is set, and that its +0x00 dword is non-zero. When all
 * three hold, 0x00028220 gives the clip's progress as [channel+8] / [[channel]+0x30]
 * - elapsed over duration, and 1.0 when there is no clip at all - and the answer
 * is "still going" while that is below 1.0. As elsewhere the original branches on
 * the FPU's C0 flag, which is set for unordered too, so a NaN counts as still
 * going; `!(x >= 1.0)` keeps that and `x < 1.0` would not.
 */
static bool clip_in_flight(uint32_t m)
{
    const uint32_t st = GUEST(Animated, MOVEMENT(m)->animated)->animator;
    if (!st)
        return false;
    const AnimState *const as = GUEST(AnimState, st);
    if (!as->unknown_0x1D0 || !as->channel0_clip)
        return false;
    const uint32_t zero = 0u;
    guest_thiscall(FN_ANIM_PROGRESS_VA, m, 1, &zero);
    return !((float)guest_pop_st0() >= gf(F_ONE_VA));
}

/*
 * 0x0004F7D0 - the Closed state's handler.
 *
 * Enter only; Process and Exit are not handled at all. It clears the +0x14
 * sub-object's switch and calls 0x0007E5D0 on the character with 0, which is the
 * same call Opening makes with the movement object - so the reading is
 * detach-on-Closed, attach-on-Opening, but that is inference from the two
 * arguments and is marked as such.
 */
void movement_state_closed(uint32_t m, uint32_t msg)
{
    if (msg != MSG_ENTER)
        return;
    /* This order, not the other way round: the original sets the +0x14 switch
     * first and only then calls 0x0007E5D0. */
    sub14_set(m, 0u);
    guest_thiscall(FN_CHAR_MOVE_VA, MOVEMENT(m)->character, 1, &(const uint32_t){ 0u });
}

/*
 * 0x0004FFD0 - the Opening state's handler: the takeoff.
 *
 * Enter attaches the movement object to the character through 0x0007E5D0, sets
 * the +0x14 sub-object's switch, announces 0x8B2259A0 and starts clip 0x0D02E3793
 * - the takeoff clip, the one the jump path in this file was already traced to.
 * Exit is not handled.
 *
 * Process advances the +0xF0 timer by dt and then waits for the takeoff clip to
 * finish; while it is in flight nothing is requested. Once it is done: a running
 * hit reaction goes to Hit, otherwise the jump held flag decides between Sputter
 * and Active. So the takeoff animation gates the whole transition out of Opening,
 * which is why the clip matters more than any timer here.
 */
void movement_state_opening(uint32_t m, uint32_t msg, uint32_t dt_bits)
{
    if (msg == MSG_ENTER) {
        guest_thiscall(FN_CHAR_MOVE_VA, MOVEMENT(m)->character, 1, &m);
        sub14_set(m, 1u);
        announce(m, 0x8B2259A0u);
        play_clip(m, 0xD02E3793u);
        return;
    }
    if (msg != MSG_PROCESS)
        return;

    guest_thiscall(FN_SUB_UPDATE_VA, m + 0xF0u, 1, &dt_bits);

    if (clip_in_flight(m)) {
        thrust_band_update(m);
        return;
    }
    if (reaction_running(m)) {
        if (current_state(m) != ST_HIT)
            state_request(FSM(m), m, ST_HIT);
    } else if (MOVEMENT(m)->jump_held) {
        if (current_state(m) != ST_SPUTTER)
            state_request(FSM(m), m, ST_SPUTTER);
    } else if (current_state(m) != ST_ACTIVE) {
        state_request(FSM(m), m, ST_ACTIVE);
    }
    thrust_band_update(m);
}

/*
 * 0x0004FB50 - movement vtable slot +0xA0: "put the jetpack away".
 *
 * Clears the jump requested flag, and then only if the current state is Active:
 * asks for Inactive and ticks. So it is the request that takes the jetpack out of
 * service from its running state, and it does nothing at all from any other state.
 * Plain thiscall on the movement object with no stack args and no result.
 */
void movement_put_away(uint32_t m)
{
    MOVEMENT(m)->jump_requested = 0u;
    if (current_state(m) != ST_ACTIVE)
        return;
    state_request(FSM(m), m, ST_INACTIVE);
}

/*
 * 0x0004FBA0 - movement vtable slot +0xA4: "shut the jetpack down".
 *
 * Same shape as put_away but unconditional on the state and asking for Closed, and
 * it ends in a tail call to 0x000585E0 rather than the state tick the others use -
 * a different continuation, not the same one written differently.
 */
void movement_shutdown(uint32_t m)
{
    MOVEMENT(m)->jump_requested = 0u;
    if (current_state(m) != ST_CLOSED)
        state_request(FSM(m), m, ST_CLOSED);
    guest_thiscall(FN_SHUTDOWN_TAIL_VA, m, 0, NULL);
}

/*
 * 0x0004FBF0 - "close the jetpack": ask for Closing unless that is already the
 * current state (no current state asks too), and tick. Plain thiscall on the
 * movement object, no stack args, no result. Its callers: the thrust step once the
 * pack has been deployed and idle near the ground for 0.5 s (0x4FC30), and the
 * owner's "jetpack" property set with any value but on/true (0x54680 cluster,
 * movement_owner.c). It is the only way into Closing, whose Enter starts the fold
 * clip 0x267D4D75, so a recording that treats it as a leaf hides that clip start.
 */
void movement_request_closing(uint32_t m)
{
    if (current_state(m) != ST_CLOSING)
        state_request(FSM(m), m, ST_CLOSING);
}

/* ---- glue ---- */

/*
 * 0x00050120 - the Active state's handler: the jetpack while it is thrusting.
 *
 * Enter disables the jump (+0x10E), announces 0x1674E2F1, starts the clip named
 * "Active" from 1.0 minus the thrust supply - so the animation opens part-way
 * through, according to how much thrust is left - and calls 0x0007E410 on the
 * character. Exit mirrors it: 0x0007E430, announce 0x4DFB9C2E, stop the timer at
 * +0xF0.
 *
 * Process is the only one of the five that changes the movement object every
 * frame, and it is where the supply is spent:
 *
 *   - a frame whose dt is not above 1e-6 returns without even running the tail;
 *   - the jump is re-enabled and the +0xF0 timer advanced by dt;
 *   - a running hit reaction goes to Hit, exactly as in Sputter;
 *   - otherwise, if the jump is held, it goes to Sputter;
 *   - otherwise it feeds the supply: a rate of 0.02 when the character's +0x361
 *     is set, else the type record's +0x26C, multiplied by whatever 0x0004F470
 *     returns and handed to 0x0004F4C0. If the supply has then fallen below 1e-4
 *     it asks for Inactive.
 *
 * What 0x0004F470 and 0x0004F4C0 read and write is not established - neither is
 * ported. +0xE4 is the value Enter compares against and the value the Recharge
 * message in movement.c clamps, and this ordering is only consistent with
 * something that spends it, but that part is inference and is marked as such.
 */
static void active_enter(uint32_t m)
{
    MOVEMENT(m)->jump_disabled = 1;
    announce(m, 0x1674E2F1u);
    play_clip_at(m, ST_ACTIVE,
                 f2u(gf(F_ONE_VA) - gf(m + offsetof(Movement, recharge))));
    guest_thiscall(FN_CHAR_ENTER_VA, MOVEMENT(m)->character, 0, NULL);
}

static void active_exit(uint32_t m)
{
    guest_thiscall(FN_CHAR_EXIT_VA, MOVEMENT(m)->character, 0, NULL);
    announce(m, 0x4DFB9C2Eu);
    guest_thiscall(FN_SUB_STOP_VA, m + 0xF0u, 0, NULL);
}

/* Times the jetpack's Active clip to the tank: channel 0 plays at
 * duration * supply_rate, so the clip runs once in 1 / supply_rate seconds - the
 * time +0xE4 takes to drain (0x4FC30). It does not touch the supply; an earlier
 * reading took 0x4F470 / 0x4F4C0 for a supply get / add (issues/002). Then retires
 * to Inactive once the recharge is spent. */
static void active_thrust(uint32_t m, uint32_t dt_slot)
{
    const uint32_t chr = MOVEMENT(m)->character;
    /* The original keeps the rate in its own dt argument slot (0x50257 /
     * 0x5026A: mov [esp+0x10], ...), and the caller sees that slot afterwards;
     * the trace compares the argument area, so it is written here too. The
     * immediate is 0x3C23D70A, 0.01f (an earlier version said 0.02f). */
    GUEST_U32(dt_slot) = CHARACTER(chr)->unknown_0x361
        ? 0x3C23D70Au
        : f2u(GUEST(TypeRecord, CHARACTER(chr)->type_record)->supply_rate);
    guest_thiscall(FN_CLIP_DURATION_VA, m, 2, (const uint32_t[]){ 0u, 0u });
    /* fmul [slot]: one rounding to the precision control, then the store */
    const uint32_t add = f2u((float)x87_mul(guest_pop_st0(), gf(dt_slot)));
    /* The index is 0, and in the original it arrives by a trick worth knowing:
     * 0x4F470 is called after two pushes but pops only one (ret 4), so a zero is
     * deliberately left on the stack, and that leftover is the second argument of
     * the 0x4F4C0 call. Passing one argument here instead reads the index from
     * whatever the caller's stack happened to hold - a wild write at
     * animator + garbage * 0x70 + 0x10. guest_call restores esp itself, so nothing
     * about the mismatch is visible in a log. */
    guest_thiscall(FN_SET_RATE_VA, m, 2, (const uint32_t[]){ add, 0u });
    /* Strictly below, again: the original branches on the FPU's parity flag here,
     * so an unordered compare skips the request too. */
    if (gf(m + offsetof(Movement, recharge)) < gf(F_EPS4_VA)
        && current_state(m) != ST_INACTIVE)
        state_request(FSM(m), m, ST_INACTIVE);
}

/* dt_slot: the guest address of the dt argument; the original reuses it */
void movement_state_active(uint32_t m, uint32_t msg, uint32_t dt_slot)
{
    const float dt = gf(dt_slot);
    if (msg == MSG_ENTER) {
        active_enter(m);
        return;
    }
    if (msg == MSG_EXIT) {
        active_exit(m);
        return;
    }
    if (msg != MSG_PROCESS || !(dt > gf(F_EPS6_VA)))
        return;

    MOVEMENT(m)->jump_disabled = 0;
    const uint32_t dtb = f2u(dt);
    guest_thiscall(FN_SUB_UPDATE_VA, m + 0xF0u, 1, &dtb);

    if (reaction_running(m)) {
        if (current_state(m) != ST_HIT)
            state_request(FSM(m), m, ST_HIT);
    } else if (MOVEMENT(m)->jump_held) {
        if (current_state(m) != ST_SPUTTER)
            state_request(FSM(m), m, ST_SPUTTER);
    } else {
        active_thrust(m, dt_slot);
    }
    thrust_band_update(m);
}

/*
 * 0x000503D0 - the Hit state's handler.
 *
 * Enter announces 0xA5FE6D7D and starts the clip named "Inactive"; Exit
 * announces 0x38BF67D7. Process does nothing while a hit reaction is running -
 * that is what being hit *is* - and only once both reaction values have dropped
 * strictly below 1e-4 does it leave: to Sputter if the jump is held, to Active
 * if it is merely requested, to Inactive otherwise. It never asks for Hit, which
 * is what the state table below predicts for the Hit state's own handler.
 */
void movement_state_hit(uint32_t m, uint32_t msg)
{
    if (msg == MSG_ENTER) {
        announce(m, 0xA5FE6D7Du);
        play_clip(m, ST_INACTIVE);
        return;
    }
    if (msg == MSG_EXIT) {
        announce(m, 0x38BF67D7u);
        return;
    }
    if (msg != MSG_PROCESS)
        return;

    if (reaction_clear(m)) {
        const Movement *const mv = MOVEMENT(m);
        if (mv->jump_held) {
            if (current_state(m) != ST_SPUTTER)
                state_request(FSM(m), m, ST_SPUTTER);
        } else if (mv->jump_requested) {
            if (current_state(m) != ST_ACTIVE)
                state_request(FSM(m), m, ST_ACTIVE);
        } else if (current_state(m) != ST_INACTIVE) {
            state_request(FSM(m), m, ST_INACTIVE);
        }
    }
    thrust_band_update(m);
}

/*
 * 0x000505E0 - the closing state's handler.
 *
 * Enter announces 0x79CF1E13 and starts the clip 0x267D4D75; Exit is not handled
 * at all. Process waits: if the animation object has something loaded and its
 * +0x1D0 gate is set, it asks 0x00028220 for a progress value and stays put
 * while that is below 1.0. Once it reaches 1.0 - or when there is nothing to
 * wait for - it asks for Closed. This is the only one of the four that does not
 * run the tail call.
 */
void movement_state_closing(uint32_t m, uint32_t msg)
{
    if (msg == MSG_ENTER) {
        announce(m, 0x79CF1E13u);
        play_clip(m, 0x267D4D75u);
        return;
    }
    if (msg != MSG_PROCESS)
        return;

    if (clip_in_flight(m))
        return;
    if (current_state(m) != ST_CLOSED)
        state_request(FSM(m), m, ST_CLOSED);
}

void movement_glue_put_away(void)
{
    movement_put_away(g_ecx);
    guest_return(0);
}

void movement_glue_shutdown(void)
{
    movement_shutdown(g_ecx);
    guest_return(0);
}

void movement_glue_request_closing(void)
{
    movement_request_closing(g_ecx);
    guest_return(0);
}

void movement_glue_state_closed(void)
{
    movement_state_closed(g_ecx, guest_arg(0));
    guest_return(8);
}

void movement_glue_state_opening(void)
{
    movement_state_opening(g_ecx, guest_arg(0), guest_arg(1));
    guest_return(8);
}

void movement_glue_state_active(void)
{
    movement_state_active(g_ecx, guest_arg(0), g_esp + 8u);
    guest_return(8);
}

void movement_glue_state_sputter(void)
{
    movement_state_sputter(g_ecx, guest_arg(0));
    guest_return(8);
}

void movement_glue_state_inactive(void)
{
    movement_state_inactive(g_ecx, guest_arg(0));
    guest_return(8);
}

void movement_glue_state_hit(void)
{
    movement_state_hit(g_ecx, guest_arg(0));
    guest_return(8);
}

void movement_glue_state_closing(void)
{
    movement_state_closing(g_ecx, guest_arg(0));
    guest_return(8);
}

/* Both act only through unported callees, so there is nothing to compare. */
int movement_state_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

void movement_glue_thrust_band_update(void)
{
    movement_thrust_band_update(g_ecx);
    guest_return(0);
}

/* 0x0004F5B0: the movement object's thrust supply, 0 to 1 (a virtual getter). */
static float movement_supply(const Movement *mv) { return mv->recharge; }

/* thiscall, no arguments; the result is on the x87 stack */
void movement_glue_supply(void)
{
    float supply = movement_supply(MOVEMENT(g_ecx));
    guest_return(0);
    guest_return_st0(supply);
}

/*
 * What 0x0004F5C0 writes: nothing when the band is unchanged and not 3 (+0x110 is
 * declared then all the same, which is what lets the comparison see the band);
 * otherwise +0x110 and whatever the clip start writes, which is not declared - those
 * calls run as the original only (-1).
 */
int movement_writes_thrust_band_update(GuestRange *out, int max)
{
    const Movement *mv = MOVEMENT(g_ecx);
    const int band = thrust_band_of(mv->recharge);
    if (band != mv->thrust_band || band == 3)
        return -1;
    /* unchanged: declared anyway, so the comparison covers the remembered band */
    return add_write_range(out, max, 0, g_ecx + offsetof(Movement, thrust_band), 4u);
}
