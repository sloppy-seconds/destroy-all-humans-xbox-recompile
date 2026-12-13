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
#include <stdint.h>

#include "readable.h"

/* The state machine embedded in the movement object at +0xCC, as far as the
 * lookup and these handlers use it. */
typedef struct {
    uint32_t states;        /* +0x00 array of state records, stride 0x10 */
    uint32_t count;         /* +0x04 */
    uint32_t unknown_0x08;
    uint32_t current;       /* +0x0C the current state's record; its crc is *[+0x0C] */
    uint32_t pending;       /* +0x10 where the lookup leaves a match */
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
    StateMachine fsm;       /* +0xCC */
    uint32_t current_state; /* +0xD8 the current state's record */
    uint32_t unknown_0xDC;
    float recharge;         /* +0xE4 the thrust supply, clamped to [0, 1] */
    float reaction;         /* +0xE8 the hit-reaction countdown, written by the damage handler */
    uint8_t unknown_0xEC[0x20];
    uint8_t jump_held;      /* +0x10C */
    uint8_t jump_requested; /* +0x10D */
    uint8_t jump_disabled;  /* +0x10E */
} Movement;

/* The character, as far as the reaction test reaches into it. */
typedef struct {
    uint8_t unknown_0x00[0x1C];
    uint32_t type_record;   /* +0x1C */
    uint8_t unknown_0x20[0x330];
    float reaction_allowed; /* +0x350 */
} Character;

/* The movement object's vtable, as far as these handlers reach into it. */
typedef struct {
    uint8_t unknown_0x00[0x6C];
    uint32_t announce;    /* +0x6C */
} MovementVtable;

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
#define ST_HIT          0xC164E438u

/* guest routines these two call into */
#define FN_STATE_REQ_VA   0x0004F6B0u  /* ecx = fsm: find a state by crc, make it pending */
#define FN_STATE_TICK_VA  0x000991A0u  /* ecx = fsm: leave / enter / update */
#define FN_STATE_TAIL_VA  0x0004F5C0u  /* ecx = movement object: runs after a handled message */
#define FN_PLAY_CLIP_VA   0x00108EA0u  /* ecx = the object's +0x28: start a clip by name crc */
#define F_EPS4_VA         0x00229974u  /* 1e-4f */

static float gf(uint32_t va) { return *GUEST(float, va); }

/* The state's own tail, run on the movement object after a handled message. */
static void state_tail(uint32_t m)
{
    guest_thiscall(FN_STATE_TAIL_VA, m, 0, NULL);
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
static void play_clip(uint32_t m, uint32_t crc)
{
    guest_thiscall(FN_PLAY_CLIP_VA, MOVEMENT(m)->animated, 5,
               (const uint32_t[]){ crc, m, 0u, 0u, 0u });
}

/* The current state's crc, or 0 when there is no current state. */
static uint32_t current_state(uint32_t m)
{
    const uint32_t rec = MOVEMENT(m)->current_state;
    return rec ? *GUEST(uint32_t, rec) : 0u;
}

/*
 * A hit reaction is running while its countdown is above zero and the character
 * still allows one. Both thresholds are compared against 1e-4 with a strict
 * greater-than.
 */
static bool reaction_running(uint32_t m)
{
    return gf(m + offsetof(Movement, reaction)) > gf(F_EPS4_VA)
        && gf(CHARACTER(MOVEMENT(m)->character)->reaction_allowed) > gf(F_EPS4_VA);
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

    state_tail(m);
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
    state_tail(m);
}

/* ---- glue ---- */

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

/* Both act only through unported callees, so there is nothing to compare. */
int movement_state_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }
