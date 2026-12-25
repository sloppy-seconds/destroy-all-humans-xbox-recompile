/*
 * The abilities that own the target lock (docs/targeting-plan.md, step 8): the
 * lock (LT; vtable 0x0022F478) and the mind scan (LT+A; vtable 0x0022F9E0), on a
 * shared ability base, and the state machine every such object runs.
 *
 * The state machine { states, count, previous, current, pending, held }: each state
 * a 16-byte record { crc, -, handler, this-adjust }. A request (0x0004F6B0) makes a
 * state pending; a tick (0x000991A0) leaves the current one (message 0x37EC8C25,
 * unless held), enters the pending one (0x9E7EDF34), and, if nothing became
 * pending meanwhile, updates the current one (0xBDF7C019 with dt).
 *
 * Checked: 0x0004F6B0 in the shadow harness; the rest act on other objects, so
 * the shadow skips them and DAH_READABLE=trace checks them call by call. With
 * DAH_READABLE=on, DAH_POWERS_LOG prints every state change in the probe's format,
 * to be compared line by line with the original's.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "readable.h"

/* ---- the types ---- */

typedef struct {
    uint32_t crc;                /* +0x00 the state's name */
    uint32_t unknown_0x04;
    uint32_t handler;            /* +0x08 called with (message, argument) */
    uint32_t this_adjust;        /* +0x0C added to the owner for the handler's `this` */
} State;
_Static_assert(sizeof(State) == 0x10, "State size");

typedef struct {
    uint32_t states;             /* +0x00 State[] */
    uint32_t count;              /* +0x04 */
    uint32_t previous;           /* +0x08 State * */
    uint32_t current;            /* +0x0C State *, 0 before the first */
    uint32_t pending;            /* +0x10 State *, 0 for none */
    uint8_t  hold_exit;          /* +0x14 the next change sends no exit message */
    uint8_t  unknown_0x15[3];
} StateMachine;
_Static_assert(sizeof(StateMachine) == 0x18, "StateMachine size");

/* the virtual functions called here */
typedef struct {
    uint8_t  unknown_0x00[0x50];
    uint32_t may_begin;          /* +0x50 */
    uint8_t  unknown_0x54[8];
    uint32_t try_begin;          /* +0x5C */
    uint32_t end;                /* +0x60 (force) */
    uint8_t  unknown_0x64[0x38];
    uint32_t scanned;            /* +0x9C (target, 0): the scan is over */
    uint32_t go_to;              /* +0xA0 (state crc, force) */
    uint32_t state;              /* +0xA4 the current state's crc */
    uint32_t pulse;              /* +0xA8 */
} AbilityVtable;
_Static_assert(offsetof(AbilityVtable, try_begin) == 0x5C, "AbilityVtable layout");
_Static_assert(offsetof(AbilityVtable, scanned) == 0x9C, "AbilityVtable layout");
_Static_assert(offsetof(AbilityVtable, pulse) == 0xA8, "AbilityVtable layout");

typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t is_kind; } ObjectVtable;         /* +0x1C (kind) */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t refuses_scan; } MindVtable;      /* +0x48 */
typedef struct { uint8_t unknown_0x00[0x130]; uint32_t targeting; } CharacterVtable;   /* +0x130 (on) */

/* an object that can be a target; its mind is a second base with its own vtable */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0xB8]; uint32_t mind_vtable; } TargetObject;
_Static_assert(offsetof(TargetObject, mind_vtable) == 0xBC, "TargetObject layout");

typedef struct { uint8_t unknown_0x00[0x20]; float height; } Body;                     /* +0x20 over the ground */
typedef struct { uint8_t unknown_0x00[0x80]; uint8_t close; } PlayerCamera;            /* +0x80 picks the config's flag */

typedef struct {
    uint8_t  unknown_0x00[0x58];
    uint32_t owner;              /* +0x058 the ability that owns the lock */
    uint8_t  unknown_0x5C[0x160];
    uint32_t mode;               /* +0x1BC the lock mode, 0 for none */
    uint8_t  requested;          /* +0x1C0 a lock request holds it */
} LockComponent;
_Static_assert(offsetof(LockComponent, mode) == 0x1BC, "LockComponent layout");

typedef struct {
    uint32_t vtable;             /* +0x000 */
    uint8_t  unknown_0x04[0x24];
    uint32_t sounds;             /* +0x028 */
    uint8_t  unknown_0x2C[0x104];
    uint32_t body;               /* +0x130 Body * */
    uint32_t camera;             /* +0x134 PlayerCamera * */
    uint32_t lock;               /* +0x138 LockComponent * */
} Character;
_Static_assert(offsetof(Character, body) == 0x130, "Character layout");

typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t refusal_sound;      /* +0x03C */
    uint8_t  unknown_0x40[0x79];
    uint8_t  lock_mode_1;        /* +0x0B9 begin asks for lock mode 1 */
    uint8_t  lock_mode_2;        /* +0x0BA else for mode 2 */
    uint8_t  unknown_0xBB[0xA];
    uint8_t  targets_close;      /* +0x0C5 may target with the camera's `close` set */
    uint8_t  unknown_0xC6[2];
    uint8_t  targets_normal;     /* +0x0C8 and without */
    uint8_t  unknown_0xC9[0x117];
    float    pulse_cost;         /* +0x1E0 what a pulse takes off the counter */
    uint32_t pulse_countdown;    /* +0x1E4 */
} AbilityConfig;
_Static_assert(offsetof(AbilityConfig, lock_mode_1) == 0xB9, "AbilityConfig layout");
_Static_assert(offsetof(AbilityConfig, targets_close) == 0xC5, "AbilityConfig layout");
_Static_assert(offsetof(AbilityConfig, pulse_cost) == 0x1E0, "AbilityConfig layout");

/* what every ability starts with */
typedef struct {
    uint32_t vtable;             /* +0x00 AbilityVtable * */
    uint8_t  unknown_0x04[0xC];
    uint32_t config;             /* +0x10 AbilityConfig * */
    uint8_t  unknown_0x14[8];
    uint32_t target_link;        /* +0x1C this ability's place in the target's list */
    uint32_t character;          /* +0x20 Character * */
    uint8_t  unknown_0x24[0x10];
    uint8_t  targeting;          /* +0x34 it began */
    uint8_t  may_begin;          /* +0x35 */
    uint8_t  asks_first;         /* +0x36 the virtual may_begin must agree too */
    uint8_t  unknown_0x37;       /* cleared on begin and end */
    uint32_t target;             /* +0x38 the target's handle, NO_HANDLE for none */
    uint8_t  unknown_0x3C[0x14];
} Ability;
_Static_assert(offsetof(Ability, target) == 0x38, "Ability layout");
_Static_assert(sizeof(Ability) == 0x50, "Ability size");

typedef struct { uint32_t ability; uint8_t enabled; uint8_t unknown_0x05[7]; } LockSlot;
#define LOCK_SLOTS 4

typedef struct {
    Ability      base;
    StateMachine machine;            /* +0x50 */
    LockSlot     slots[LOCK_SLOTS];  /* +0x68 the abilities used on the locked target */
    uint8_t      unknown_0x98[4];
    uint8_t      wanted;             /* +0x9C LT is held */
} LockAbility;
_Static_assert(offsetof(LockAbility, slots) == 0x68, "LockAbility layout");
_Static_assert(offsetof(LockAbility, wanted) == 0x9C, "LockAbility layout");

typedef struct {
    Ability      base;
    uint32_t     parent;             /* +0x50 LockAbility * */
    uint32_t     unknown_0x54;       /* cleared once the target has heard */
    uint8_t      unknown_0x58[0x60];
    uint32_t     pulse_countdown;    /* +0xB8 */
    uint32_t     unknown_0xBC;
    float        counter;            /* +0xC0 the pulses wear it down */
    uint32_t     unknown_0xC4;
    StateMachine machine;            /* +0xC8 */
} ScanAbility;
_Static_assert(offsetof(ScanAbility, pulse_countdown) == 0xB8, "ScanAbility layout");
_Static_assert(offsetof(ScanAbility, machine) == 0xC8, "ScanAbility layout");

/* ---- addresses and names ---- */

#define MSG_EXIT    0x37EC8C25u
#define MSG_ENTER   0x9E7EDF34u
#define MSG_UPDATE  0xBDF7C019u
#define ST_IDLE     0xD08C8E0Bu
#define ST_ACTIVE   0x12067E39u
#define ST_READ     0xF159A33Fu
#define KIND_CREATURE 0x54473A6Eu
#define KIND_SCANNED  0x883240FCu    /* a target that hears the end of a scan */
#define NO_HANDLE   0xFFFFFFFFu

/* routines of this file the original reaches with a call: so do these, which lets
 * DAH_READABLE=trace check each one on its own */
#define STATE_REQUEST_VA 0x0004F6B0u
#define STATE_TICK_VA   0x000991A0u
#define BEGIN_TARGET_VA 0x00097C90u
#define END_TARGET_VA   0x00098050u
#define SCAN_FINISH_VA  0x00098FA0u

#define SET_LOCK_MODE_VA  0x0009FFF0u
#define SET_LOCK_OWNER_VA 0x0009D440u
#define SCAN_OVER_VA      0x0007F040u    /* tells the character */
#define PLAY_SOUND_VA     0x00107C00u    /* (sound, volume) */
#define HANDLE_GET_VA     0x00109F70u    /* handle -> object, or 0 */
#define HANDLE_DROP_VA    0x00109FA0u
#define COUNTER_ZERO_VA   0x00225C20u    /* 0.0f */
#define COUNTER_DONE_VA   0x0022F31Cu    /* 1e-4f */
#define GROUNDED_VA       0x00225C40u    /* 0.3f */

/* ---- logging (DAH_POWERS_LOG) and the switches for checking ---- */

long dah_route_loop(void);
void sub_000991A0(void);

static bool power_env(const char *name, int *cached)
{
    if (*cached < 0) *cached = getenv(name) != NULL;
    return *cached > 0;
}
static bool power_logging(void)
{
    static int on = -1;
    return power_env("DAH_POWERS_LOG", &on);
}

/* calls per routine, printed under DAH_POWERS_LOG (on mode has no summary) */
enum { C_REQ, C_TICK, C_BEGIN, C_END, C_DROP, C_LBEGIN, C_LEND, C_GOTO, C_COUNTER, C_FINISH, C_SEND, C_SBEGIN, C_N };
static const char *const C_NAMES[C_N] = { "state_request", "state_tick", "begin_target", "end_target",
    "drop_lock", "lock_try_begin", "lock_end", "scan_goto", "scan_counter", "scan_finish", "scan_end",
    "scan_try_begin" };
static unsigned long s_calls[C_N];
static void counts_print(void)
{
    for (int i = 0; i < C_N; i++)
        fprintf(stderr, "[POWERS] %-15s calls=%lu\n", C_NAMES[i], s_calls[i]);
}
static void count_call(int k)
{
    static long last;
    s_calls[k]++;
    if (!power_logging())
        return;
    const long loop = dah_route_loop();
    if (loop / 100 != last / 100) {          /* the run ends by a kill */
        last = loop;
        counts_print();
    }
}

static uint32_t state_name(uint32_t state) { return state ? GUEST(const State, state)->crc : 0; }

/* one line per state change, in the probe's format */
static void state_log(uint32_t machine, uint32_t owner, uint32_t dt_bits, uint32_t caller)
{
    const StateMachine *m = GUEST(const StateMachine, machine);
    if (!power_logging() || !m->pending)
        return;
    float dt;
    memcpy(&dt, &dt_bits, sizeof dt);
    fprintf(stderr, "[ZP] L%ld state abil=%08X vt=%08X %08X -> %08X flag=%u dt=%.4f from=%08X\n",
            dah_route_loop(), owner, GUEST_U32(owner), state_name(m->current),
            state_name(m->pending), m->hold_exit, (double)dt, caller);
}

/* once: the abilities in the lock's four slots */
static void lock_slots_log(const LockAbility *lock)
{
    static bool shown;
    if (shown || !power_logging())
        return;
    shown = true;
    for (int i = 0; i < LOCK_SLOTS; i++) {
        const uint32_t ability = lock->slots[i].ability;
        fprintf(stderr, "[POWERS] lock slot %d: ability %08X vtable %08X enabled %u\n", i, ability,
                ability ? GUEST_U32(ability) : 0, lock->slots[i].enabled);
    }
}

/* ---- the state machine ---- */

/* 0x0004F6B0: make the state `crc` pending. The low byte of the result says whether
 * the machine has it; the rest is what the original leaves there, the upper bytes
 * of the state's address or of the count. */
static uint32_t state_request(uint32_t machine, uint32_t crc)
{
    StateMachine *m = GUEST(StateMachine, machine);
    const State *states = GUEST(const State, m->states);
    uint32_t i;
    count_call(C_REQ);
    for (i = 0; i < m->count; i++)
        if (states[i].crc == crc) {
            m->pending = m->states + i * (uint32_t)sizeof(State);
            return (m->pending & ~0xFFu) | 1u;
        }
    return i & ~0xFFu;
}

static void state_send(uint32_t state, uint32_t owner, uint32_t message, uint32_t argument)
{
    const State *s = GUEST(const State, state);
    const uint32_t args[2] = { message, argument };
    guest_thiscall(s->handler, s->this_adjust + owner, 2, args);
}

/* 0x000991A0: one step of the machine: change to the pending state if there is one,
 * then update the current one, unless entering it asked for yet another. */
static void state_tick(uint32_t machine, uint32_t owner, uint32_t dt_bits)
{
    StateMachine *m = GUEST(StateMachine, machine);
    count_call(C_TICK);
    if (m->pending) {
        if (m->current && !m->hold_exit)
            state_send(m->current, owner, MSG_EXIT, 0);
        m->previous = m->current;
        m->current = m->pending;             /* read now: leaving may have changed it */
        m->hold_exit = 0;
        m->pending = 0;
        state_send(m->current, owner, MSG_ENTER, 0);
        if (m->pending)
            return;
    }
    state_send(m->current, owner, MSG_UPDATE, dt_bits);
}

/* request `crc` and, when the machine has it, change to it now */
static void state_change(uint32_t machine, uint32_t owner, uint32_t crc)
{
    if (guest_thiscall(STATE_REQUEST_VA, machine, 1, &crc) & 0xFFu) {
        const uint32_t args[2] = { owner, 0 };
        guest_thiscall(STATE_TICK_VA, machine, 2, args);
    }
}

static bool state_is(uint32_t machine, uint32_t crc)
{
    const uint32_t current = GUEST(const StateMachine, machine)->current;
    return current && GUEST(const State, current)->crc == crc;
}

static void state_change_unless_in(uint32_t machine, uint32_t owner, uint32_t crc)
{
    if (!state_is(machine, crc))
        state_change(machine, owner, crc);
}

/* ---- what the abilities ask of others ---- */

static const AbilityVtable *ability_vtable(uint32_t ability)
{
    return GUEST(const AbilityVtable, GUEST(const Ability, ability)->vtable);
}

/* the ability's target, 0 when it has none or it is gone */
static uint32_t ability_target(uint32_t ability)
{
    if (GUEST(const Ability, ability)->target == NO_HANDLE)
        return 0;
    return guest_thiscall(HANDLE_GET_VA, ability + (uint32_t)offsetof(Ability, target), 0, NULL);
}

static bool target_is_kind(uint32_t target, uint32_t kind)
{
    const ObjectVtable *vt = GUEST(const ObjectVtable, GUEST(const TargetObject, target)->vtable);
    return (guest_thiscall(vt->is_kind, target, 1, &kind) & 0xFFu) != 0;
}

static bool target_refuses_scan(uint32_t target)
{
    const MindVtable *vt = GUEST(const MindVtable, GUEST(const TargetObject, target)->mind_vtable);
    return (guest_thiscall(vt->refuses_scan, target + (uint32_t)offsetof(TargetObject, mind_vtable),
                           0, NULL) & 0xFFu) != 0;
}

static void character_set_targeting(uint32_t character, uint32_t on)
{
    const CharacterVtable *vt = GUEST(const CharacterVtable, GUEST(const Character, character)->vtable);
    guest_thiscall(vt->targeting, character, 1, &on);
}

static void lock_set_mode(uint32_t lock, uint32_t mode)
{
    guest_thiscall(SET_LOCK_MODE_VA, lock, 1, &mode);
}

/* drop the lock, unless there is none or a request holds it */
static void lock_drop_unrequested(uint32_t lock)
{
    const LockComponent *c = GUEST(const LockComponent, lock);
    if (c->mode && !c->requested)
        lock_set_mode(lock, 0);
}

/* ---- targeting: begin and end ---- */

/* 0x00097C90: begin targeting, if the ability may. It counts as targeting when the
 * config allows it with the camera as it is; either way the lock gets the config's
 * mode and the character is told. Returns the targeting flag. */
static uint8_t begin_target(uint32_t ability)
{
    Ability *a = GUEST(Ability, ability);
    count_call(C_BEGIN);
    a->unknown_0x37 = 0;
    if (!a->may_begin)
        return 0;
    if (a->asks_first && !(guest_thiscall(ability_vtable(ability)->may_begin, ability, 0, NULL) & 0xFFu))
        return 0;

    const Character *character = GUEST(const Character, a->character);
    const AbilityConfig *config = GUEST(const AbilityConfig, a->config);
    const bool close = GUEST(const PlayerCamera, character->camera)->close != 0;
    if (close ? config->targets_close : config->targets_normal)
        a->targeting = 1;
    if (config->lock_mode_1)
        lock_set_mode(character->lock, 1);
    else if (config->lock_mode_2)
        lock_set_mode(character->lock, 2);
    character_set_targeting(a->character, 1);
    return a->targeting;
}

/* 0x00098050: end targeting, when it began or `force` (tested as a byte): if this
 * ability owns the lock, the lock is dropped and the character told; then the
 * target's handle is let go. */
static void end_target(uint32_t ability, uint32_t force)
{
    Ability *a = GUEST(Ability, ability);
    const bool began = a->targeting != 0;
    count_call(C_END);
    a->unknown_0x37 = 0;
    if (!began && !(uint8_t)force)
        return;
    a->targeting = 0;
    const uint32_t lock = GUEST(const Character, a->character)->lock;
    if (GUEST(const LockComponent, lock)->owner == ability) {
        lock_drop_unrequested(lock);
        character_set_targeting(a->character, 0);
    }
    const uint32_t target = ability_target(ability);
    if (target) {
        const uint32_t link = ability + (uint32_t)offsetof(Ability, target_link);
        guest_thiscall(HANDLE_DROP_VA, target, 1, &link);
    }
    a->target = NO_HANDLE;
}

/* 0x00097D70: a lock this ability owns is dropped, unless a request holds it */
static void drop_lock(uint32_t ability)
{
    const uint32_t lock = GUEST(const Character, GUEST(const Ability, ability)->character)->lock;
    count_call(C_DROP);
    if (GUEST(const LockComponent, lock)->owner == ability)
        lock_drop_unrequested(lock);
}

/* ---- the lock (LT) ---- */

/* 0x0009A6C0 (virtual try_begin): only with the body near the ground: begin
 * targeting, disable the four slots and go active. Otherwise go idle. */
static bool lock_try_begin(uint32_t ability)
{
    LockAbility *lock = GUEST(LockAbility, ability);
    const uint32_t machine = ability + (uint32_t)offsetof(LockAbility, machine);
    const Character *character = GUEST(const Character, lock->base.character);
    count_call(C_LBEGIN);
    if (GUEST(const Body, character->body)->height > *GUEST(const float, GROUNDED_VA)) {
        state_change_unless_in(machine, ability, ST_IDLE);
        return false;
    }
    guest_thiscall(BEGIN_TARGET_VA, ability, 0, NULL);
    lock_slots_log(lock);
    for (int i = 0; i < LOCK_SLOTS; i++)
        lock->slots[i].enabled = 0;
    state_change_unless_in(machine, ability, ST_ACTIVE);
    return true;
}

/* 0x0009A760 (virtual end): while targeting, or when forced, go idle; otherwise
 * end the slots' abilities. Either way targeting ends. */
static void lock_end(uint32_t ability, uint32_t force)
{
    const LockAbility *lock = GUEST(const LockAbility, ability);
    count_call(C_LEND);
    if (lock->base.targeting || (uint8_t)force) {
        state_change_unless_in(ability + (uint32_t)offsetof(LockAbility, machine), ability, ST_IDLE);
    } else {
        const uint32_t unforced = 0;
        for (int i = 0; i < LOCK_SLOTS; i++) {
            const uint32_t used = lock->slots[i].ability;
            if (used)
                guest_thiscall(ability_vtable(used)->end, used, 1, &unforced);
        }
    }
    guest_thiscall(END_TARGET_VA, ability, 1, &force);
}

/* ---- the scan (LT+A) ---- */

/* 0x000A19F0 (virtual go_to): go to the state `crc`, even when in it if `force` */
static void scan_goto(uint32_t ability, uint32_t crc, uint8_t force)
{
    const uint32_t machine = ability + (uint32_t)offsetof(ScanAbility, machine);
    count_call(C_GOTO);
    if (force)
        state_change(machine, ability, crc);
    else
        state_change_unless_in(machine, ability, crc);
}

/* DAH_POWERS_BREAK, the negative control: the counter never runs out */
static bool counter_stuck(void)
{
    static int stuck = -1;
    return power_env("DAH_POWERS_BREAK", &stuck);
}

/* 0x00099120: a pulse finished: it takes its cost off the counter, and once that
 * has run out the read begins. */
static void scan_counter(uint32_t ability)
{
    ScanAbility *scan = GUEST(ScanAbility, ability);
    count_call(C_COUNTER);
    if (!(scan->counter > *GUEST(const float, COUNTER_ZERO_VA)))
        return;
    const double left = x87_sub(scan->counter, GUEST(const AbilityConfig, scan->base.config)->pulse_cost);
    scan->counter = (float)left;
    if (left <= *GUEST(const float, COUNTER_DONE_VA) && !counter_stuck()) {
        const uint32_t args[2] = { ST_READ, 0 };
        guest_thiscall(ability_vtable(ability)->go_to, ability, 2, args);
    }
}

/* 0x00098FA0: the scan is over: a target of the right kind and the character hear
 * it and targeting ends. When the scan owned the lock, its parent, the lock ability,
 * owns it again and begins again if it is still wanted. */
static void scan_finish(uint32_t ability, uint32_t force)
{
    ScanAbility *scan = GUEST(ScanAbility, ability);
    count_call(C_FINISH);
    if (!scan->base.targeting && !(uint8_t)force)
        return;
    const uint32_t target = ability_target(ability);
    if (target && target_is_kind(target, KIND_SCANNED)) {
        const uint32_t args[2] = { target, 0 };
        guest_thiscall(ability_vtable(ability)->scanned, ability, 2, args);
        scan->unknown_0x54 = 0;
    }

    const uint32_t character_va = scan->base.character;
    const Character *character = GUEST(const Character, character_va);
    guest_thiscall(SCAN_OVER_VA, character_va, 0, NULL);
    const uint32_t lock_owner = GUEST(const LockComponent, character->lock)->owner;
    guest_thiscall(END_TARGET_VA, ability, 1, &force);
    if (lock_owner != ability)
        return;
    const uint32_t new_owner = scan->parent;
    guest_thiscall(SET_LOCK_OWNER_VA, character->lock, 1, &new_owner);
    const uint32_t parent = scan->parent;
    if (GUEST(const LockAbility, parent)->wanted)
        guest_thiscall(ability_vtable(parent)->try_begin, parent, 0, NULL);
}

/* 0x000A1A30 (virtual end): when forced, idle or winding up, and only while
 * targeting: go idle (even when idle already), then finish. */
static void scan_end(uint32_t ability, uint32_t force)
{
    count_call(C_SEND);
    const uint32_t state = guest_thiscall(ability_vtable(ability)->state, ability, 0, NULL);
    if (!(uint8_t)force && state != ST_IDLE && state != ST_ACTIVE)
        return;
    if (!GUEST(const Ability, ability)->targeting)
        return;
    state_change(ability + (uint32_t)offsetof(ScanAbility, machine), ability, ST_IDLE);
    guest_thiscall(SCAN_FINISH_VA, ability, 1, &force);
}

/* the scan cannot begin: end it and play the config's refusal sound */
static void scan_refuse(uint32_t ability)
{
    const Ability *a = GUEST(const Ability, ability);
    const uint32_t forced = 1;
    const float full_volume = 1.0f;
    uint32_t args[2];
    guest_thiscall(ability_vtable(ability)->end, ability, 1, &forced);
    args[0] = GUEST(const AbilityConfig, a->config)->refusal_sound;
    memcpy(&args[1], &full_volume, sizeof args[1]);
    guest_thiscall(PLAY_SOUND_VA, GUEST(const Character, a->character)->sounds, 2, args);
}

/* 0x000A3C90 (virtual try_begin): the target must be a creature whose mind does not
 * refuse, and targeting must begin. Then wind up: the first pulse, and the
 * countdown to the next. */
static bool scan_try_begin(uint32_t ability)
{
    ScanAbility *scan = GUEST(ScanAbility, ability);
    count_call(C_SBEGIN);
    const uint32_t target = ability_target(ability);
    if (!target || !target_is_kind(target, KIND_CREATURE) || target_refuses_scan(target)
        || !(guest_thiscall(BEGIN_TARGET_VA, ability, 0, NULL) & 0xFFu)) {
        scan_refuse(ability);
        return false;
    }
    state_change_unless_in(ability + (uint32_t)offsetof(ScanAbility, machine), ability, ST_ACTIVE);
    guest_thiscall(ability_vtable(ability)->pulse, ability, 0, NULL);
    scan->pulse_countdown = GUEST(const AbilityConfig, scan->base.config)->pulse_countdown;
    return true;
}

/* ---- glue ---- */

#define RET() GUEST_U32(g_esp)
#define LOCALS(n) uint32_t E = g_esp, self = g_ecx; g_esp = E - (n)

void powers_glue_state_request(void)
{
    g_eax = state_request(g_ecx, guest_arg(0));
    guest_return(4);
}

void powers_glue_state_tick(void)
{
    uint32_t ret = RET(), owner = guest_arg(0), dt = guest_arg(1);
    static int original = -1;
    state_log(g_ecx, owner, dt, ret);
    if (power_env("DAH_POWERS_ORIG", &original)) {   /* log only: the original changes state */
        sub_000991A0();
        return;
    }
    LOCALS(0x10);
    state_tick(self, owner, dt);
    g_esp = E;
    guest_return(8);
}

void powers_glue_begin_target(void)
{
    LOCALS(0x10);
    uint8_t r = begin_target(self);
    g_esp = E;
    g_eax = (g_eax & ~0xFFu) | r;
    guest_return(0);
}

void powers_glue_end_target(void)
{
    uint32_t force = guest_arg(0);
    LOCALS(0x10);
    end_target(self, force);
    g_esp = E;
    guest_return(4);
}

void powers_glue_drop_lock(void) { LOCALS(0x10); drop_lock(self); g_esp = E; guest_return(0); }

void powers_glue_lock_try_begin(void)
{
    LOCALS(0x10);
    bool r = lock_try_begin(self);
    g_esp = E;
    g_eax = (g_eax & ~0xFFu) | (r ? 1u : 0u);
    guest_return(0);
}

void powers_glue_lock_end(void)
{
    uint32_t force = guest_arg(0);
    LOCALS(0x10);
    lock_end(self, force);
    g_esp = E;
    guest_return(4);
}

void powers_glue_scan_goto(void)
{
    uint32_t crc = guest_arg(0);
    uint8_t force = (uint8_t)guest_arg(1);
    LOCALS(0x10);
    scan_goto(self, crc, force);
    g_esp = E;
    guest_return(8);
}

void powers_glue_scan_counter(void) { LOCALS(0x10); scan_counter(self); g_esp = E; guest_return(0); }

void powers_glue_scan_finish(void)
{
    uint32_t force = guest_arg(0);
    LOCALS(0x10);
    scan_finish(self, force);
    g_esp = E;
    guest_return(4);
}

void powers_glue_scan_end(void)
{
    uint32_t force = guest_arg(0);
    LOCALS(0x10);
    scan_end(self, force);
    g_esp = E;
    guest_return(4);
}

void powers_glue_scan_try_begin(void)
{
    LOCALS(0x10);
    bool r = scan_try_begin(self);
    g_esp = E;
    g_eax = (g_eax & ~0xFFu) | (r ? 1u : 0u);
    guest_return(0);
}

int powers_writes_state_request(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + 0x10u, 4);
}
int powers_writes_decline(GuestRange *out, int max) { (void)out; (void)max; return -1; }

/* ---- does an ability have something to act on? ---- */

/* 0x000A1320: the handle of the creature the mind scan could read, given what is under the
 * lock, or none. Slot +0x94 of the scan ability (vtable 0x0022F9E0). *found is only cleared.
 * The scan must be idle or active and the game's table must hold the entry 0xF6E16489; the
 * candidate's object must be a creature, not barred by its target interface, and readable both
 * by itself and by its type. */
#define SCAN_ALLOWED_KEY   0xF6E16489u   /* the scan's entry in that table; what the word is, is not known */
#define ALLOWED_TABLE_VA   0x00089840u   /* () -> the table */
#define TABLE_FIND_VA      0x0008AD10u   /* thiscall (key) -> the entry, or 0 */

typedef struct { uint8_t unknown_0x00[0xA4]; uint32_t state_name; } AbilityStateVtable;        /* +0xA4: () -> crc */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t object; } CandidateVtable;               /* +0x10: () -> object */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t is_kind; } CreatureVtable;               /* +0x1C: (id) -> bool */
typedef struct { uint8_t unknown_0x00[0x48]; uint32_t barred; } CreatureTargetVtable;          /* +0x48: () -> bool */
typedef struct { uint8_t unknown_0x00[0x518]; uint8_t readable; } CreatureType;                /* +0x518 */
typedef struct {
    uint32_t vtable;             /* +0x000 */
    uint8_t  unknown_0x004[0x18];
    uint32_t type;               /* +0x01C CreatureType * */
    uint32_t unknown_0x020;
    uint32_t handle;             /* +0x024 */
    uint8_t  unknown_0x028[0x94];
    uint32_t target_vtable;      /* +0x0BC the target interface starts here */
    uint8_t  unknown_0x0C0[0x310];
    uint8_t  readable;           /* +0x3D0 */
} ScannedCreature;
_Static_assert(offsetof(ScannedCreature, handle) == 0x24, "ScannedCreature layout");
_Static_assert(offsetof(ScannedCreature, target_vtable) == 0xBC, "ScannedCreature layout");
_Static_assert(offsetof(ScannedCreature, readable) == 0x3D0, "ScannedCreature layout");
_Static_assert(offsetof(AbilityStateVtable, state_name) == 0xA4, "AbilityStateVtable layout");
_Static_assert(offsetof(CreatureType, readable) == 0x518, "CreatureType layout");

static bool scan_is_allowed(uint32_t scan)
{
    const uint32_t key = SCAN_ALLOWED_KEY;
    const uint32_t state = guest_thiscall(GUEST(const AbilityStateVtable, GUEST_U32(scan))->state_name, scan, 0, NULL);
    if (state != ST_IDLE && state != ST_ACTIVE)
        return false;
    /* the key is already waiting for the search when the table is asked for */
    const uint32_t table = guest_call(ALLOWED_TABLE_VA, 0, 0, 1, &key);
    return guest_thiscall(TABLE_FIND_VA, table, 1, &key) != 0;
}

static uint32_t scan_creature_handle(uint32_t candidate)
{
    const uint32_t kind = KIND_CREATURE;
    const uint32_t creature = guest_thiscall(GUEST(const CandidateVtable, GUEST_U32(candidate))->object, candidate, 0, NULL);
    const ScannedCreature *c = GUEST(const ScannedCreature, creature);
    if (!creature || !(uint8_t)guest_thiscall(GUEST(const CreatureVtable, c->vtable)->is_kind, creature, 1, &kind))
        return NO_HANDLE;
    const uint32_t target = creature + (uint32_t)offsetof(ScannedCreature, target_vtable);
    if ((uint8_t)guest_thiscall(GUEST(const CreatureTargetVtable, c->target_vtable)->barred, target, 0, NULL))
        return NO_HANDLE;
    if (!c->readable || !GUEST(const CreatureType, c->type)->readable)
        return NO_HANDLE;
    return c->handle;
}

/* thiscall (candidate, out); ret 8; eax = the handle or -1. The original saves its one
 * register only after the first half. */
void powers_glue_scan_target_handle(void)
{
    const uint32_t entry = g_esp, scan = g_ecx, candidate = guest_arg(0);
    GUEST_U32(guest_arg(1)) = 0;
    uint32_t handle = NO_HANDLE;
    if (scan_is_allowed(scan)) {
        g_esp = entry - 4u;
        handle = scan_creature_handle(candidate);
        g_esp = entry;
    }
    g_eax = handle;
    guest_return(8);
}

/* only *found: everything it calls just reads (the table search uses its own argument slot,
 * below this routine's frame) */
int powers_writes_scan_target_handle(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(1), sizeof(uint32_t));
}

/* 0x0009A420: does any of the abilities the lock offers have something to act on in the
 * candidate? Slot +0x78 of the lock ability (vtable 0x0022F478). Empty slots are passed over;
 * the first ability with a target ends the search. `found_va` is where each ability's second
 * answer goes; it is not used. */
typedef struct { uint8_t unknown_0x00[0x94]; uint32_t target_handle; } SlotAbilityVtable;     /* +0x94: (candidate, out) */
_Static_assert(offsetof(SlotAbilityVtable, target_handle) == 0x94, "SlotAbilityVtable layout");

static bool lock_any_ability_has_target(const LockAbility *lock, uint32_t candidate, uint32_t found_va)
{
    const uint32_t args[2] = { candidate, found_va };
    for (int i = 0; i < LOCK_SLOTS; i++) {
        const uint32_t ability = lock->slots[i].ability;
        if (ability && guest_thiscall(GUEST(const SlotAbilityVtable, GUEST_U32(ability))->target_handle,
                                      ability, 2, args) != NO_HANDLE)
            return true;
    }
    return false;
}

/* thiscall (candidate); ret 4; the answer is in al; three saved registers. The argument's own
 * slot is the out variable handed to each ability. */
void powers_glue_lock_any_ability_has_target(void)
{
    const uint32_t entry = g_esp, candidate = guest_arg(0);
    g_esp = entry - 12u;
    const bool any = lock_any_ability_has_target(GUEST(const LockAbility, g_ecx), candidate, entry + 4u);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (any ? 1u : 0u);
    guest_return(4);
}

/* The argument slot. The four methods that can stand in the abilities' slot (0x00099190,
 * 0x0009C380, 0x000A1320, 0x000A3750) clear it and otherwise only read. */
int powers_writes_lock_any_ability_has_target(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_esp + 4u, sizeof(uint32_t));
}

/* Two more abilities with the same question in slot +0x94. The key the game's table must hold
 * for each, as SCAN_ALLOWED_KEY for the scan. */
#define CREATURE_ABILITY_KEY 0x6A1D032Du
#define PK_ABILITY_KEY       0xEA462482u
#define KIND_HOLDER          0x5126D0FCu   /* an object that stands for the one it holds */
#define KIND_PK_MOVES        0x883240FCu
#define OBJECT_MAY_BE_MOVED_VA 0x00105C20u   /* thiscall () -> bool: two flags, only read */

static bool table_has_entry(uint32_t key)
{
    /* the key is already waiting for the search when the table is asked for */
    const uint32_t table = guest_call(ALLOWED_TABLE_VA, 0, 0, 1, &key);
    return guest_thiscall(TABLE_FIND_VA, table, 1, &key) != 0;
}

static uint32_t candidate_object(uint32_t candidate)
{
    return guest_thiscall(GUEST(const CandidateVtable, GUEST_U32(candidate))->object, candidate, 0, NULL);
}

/* a creature as the first of the two looks at it (ScannedCreature above is the scan's view) */
typedef struct { uint8_t unknown_0x00[0xDC]; uint32_t is_held_back; } HeldBackVtable;    /* +0xDC: () -> bool */
typedef struct { uint8_t unknown_0x00[0x519]; uint8_t takes_ability; } CreatureType519;  /* +0x519 */
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t busy_with; } CreatureAnimator;     /* +0x14 */
typedef struct {
    uint8_t  unknown_0x000[0x10C];
    uint32_t animator;           /* +0x10C CreatureAnimator * */
    uint8_t  unknown_0x110[0x2C1];
    uint8_t  takes_ability;      /* +0x3D1 */
} AbilityCreature;
_Static_assert(offsetof(HeldBackVtable, is_held_back) == 0xDC, "HeldBackVtable layout");
_Static_assert(offsetof(CreatureType519, takes_ability) == 0x519, "CreatureType519 layout");
_Static_assert(offsetof(CreatureAnimator, busy_with) == 0x14, "CreatureAnimator layout");
_Static_assert(offsetof(AbilityCreature, animator) == 0x10C, "AbilityCreature layout");
_Static_assert(offsetof(AbilityCreature, takes_ability) == 0x3D1, "AbilityCreature layout");

static bool creature_takes_ability(uint32_t creature)
{
    const ScannedCreature *c = GUEST(const ScannedCreature, creature);
    const AbilityCreature *a = GUEST(const AbilityCreature, creature);
    const uint32_t target = creature + (uint32_t)offsetof(ScannedCreature, target_vtable);
    if ((uint8_t)guest_thiscall(GUEST(const CreatureTargetVtable, c->target_vtable)->barred, target, 0, NULL))
        return false;
    if (!a->takes_ability || !GUEST(const CreatureType519, c->type)->takes_ability)
        return false;
    return !(uint8_t)guest_thiscall(GUEST(const HeldBackVtable, c->vtable)->is_held_back, creature, 0, NULL)
        || !GUEST(const CreatureAnimator, a->animator)->busy_with;
}

/* 0x000A3750: the handle of the creature an ability (vtable 0x0022FE00) could act on, given what
 * is under the lock, or none. *found is only cleared. The ability must be idle or active and
 * allowed; the creature must be alive, open to it both by itself and by its type, and if it is
 * held back, not already busy. */
static bool creature_ability_is_allowed(uint32_t ability, uint32_t *found)
{
    *found = 0;
    const uint32_t state = guest_thiscall(GUEST(const AbilityStateVtable, GUEST_U32(ability))->state_name, ability, 0, NULL);
    return (state == ST_IDLE || state == ST_ACTIVE) && table_has_entry(CREATURE_ABILITY_KEY);
}

static uint32_t creature_ability_handle(uint32_t candidate)
{
    const uint32_t creature = candidate_object(candidate);
    if (!creature || !target_is_kind(creature, KIND_CREATURE) || !creature_takes_ability(creature))
        return NO_HANDLE;
    return GUEST(const ScannedCreature, creature)->handle;
}

/* thiscall (candidate, found), ret 8; one saved register once the ability is found allowed */
void powers_glue_creature_ability_target(void)
{
    const uint32_t entry = g_esp, candidate = guest_arg(0);
    uint32_t handle = NO_HANDLE;
    if (creature_ability_is_allowed(g_ecx, GUEST(uint32_t, guest_arg(1)))) {
        g_esp = entry - 4u;
        handle = creature_ability_handle(candidate);
    }
    g_esp = entry;
    g_eax = handle;
    guest_return(8);
}

/* *found; the methods asked are getters and the table is only searched */
int powers_writes_ability_target_found(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, guest_arg(1), sizeof(uint32_t));
}

/* 0x000A5800: the same question for psychokinesis (vtable 0x0022FF50): the handle of the
 * object under the lock that it could take. A holder stands for the object it holds, which needs
 * no further leave: then *through_holder is 1. It is not written when the ability is not allowed
 * at all (kept). */
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t held; } HolderObject;              /* +0x3C */
_Static_assert(offsetof(HolderObject, held) == 0x3C, "HolderObject layout");

static uint32_t pk_ability_handle(uint32_t candidate, uint32_t *through_holder)
{
    uint32_t object = candidate_object(candidate);
    const bool through = object && target_is_kind(object, KIND_HOLDER);
    if (through)
        object = GUEST(const HolderObject, object)->held;
    else if (object && !target_is_kind(object, KIND_PK_MOVES))
        object = 0;
    *through_holder = through ? 1u : 0u;
    if (!object || (!through && !(uint8_t)guest_thiscall(OBJECT_MAY_BE_MOVED_VA, object, 0, NULL)))
        return NO_HANDLE;
    return GUEST(const ScannedCreature, object)->handle;
}

/* thiscall (candidate, through_holder), ret 8; two saved registers once it is allowed */
void powers_glue_pk_ability_target(void)
{
    const uint32_t entry = g_esp, candidate = guest_arg(0), through_holder = guest_arg(1);
    uint32_t handle = NO_HANDLE;
    if (table_has_entry(PK_ABILITY_KEY)) {
        g_esp = entry - 8u;
        handle = pk_ability_handle(candidate, GUEST(uint32_t, through_holder));
    }
    g_esp = entry;
    g_eax = handle;
    guest_return(8);
}

/* 0x000A0480: has the player done something with an ability lately? True for a character whose
 * mover answers to the id F149B6B8 while
 *     now - activity_stamp < type.activity_time
 * where asking for the stamp (0x0009E0A0) first renews it if an ability is active. */
#define KIND_WALKING_MOVER   0xF149B6B8u
#define ACTIVITY_STAMP_VA    0x0009E0A0u   /* thiscall () -> float */
#define GAME_WORLD_VA        0x00286768u   /* World * */
typedef struct { uint32_t is_kind; } MoverKindVtable;                                    /* +0x00: (id) -> bool */
typedef struct {
    uint32_t vtable;             /* +0x00  MoverKindVtable * */
    uint8_t  unknown_0x04[0x68];
    uint32_t character;          /* +0x6C  ActiveCharacter * */
} ActiveMover;
_Static_assert(offsetof(ActiveMover, character) == 0x6C, "ActiveMover layout");
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t type; } ActiveCharacter;           /* +0x1C  ActiveType * */
typedef struct { uint8_t unknown_0x00[0x218]; float activity_time; } ActiveType;         /* +0x218 */
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t character;          /* +0x03C Character * */
    uint8_t  unknown_0x40[0x184];
    float    activity_stamp;     /* +0x1C4 */
} ActivityLock;
_Static_assert(offsetof(ActivityLock, character) == 0x3C, "ActivityLock layout");
_Static_assert(offsetof(ActivityLock, activity_stamp) == 0x1C4, "ActivityLock layout");
typedef struct { uint8_t unknown_0x00[0x0C]; float now; } ClockWorld;                    /* +0x0C */

static bool lock_recently_active(uint32_t lock)
{
    const uint32_t mover_va = GUEST(const Character, GUEST(const ActivityLock, lock)->character)->body;
    const uint32_t kind = KIND_WALKING_MOVER;
    if (!mover_va)
        return false;
    const ActiveMover *mover = GUEST(const ActiveMover, mover_va);
    if (!(uint8_t)guest_thiscall(GUEST(const MoverKindVtable, mover->vtable)->is_kind, mover_va, 1, &kind))
        return false;
    const float now = GUEST(const ClockWorld, GUEST_U32(GAME_WORLD_VA))->now;
    const ActiveType *type = GUEST(const ActiveType, GUEST(const ActiveCharacter, mover->character)->type);
    guest_thiscall(ACTIVITY_STAMP_VA, lock, 0, NULL);
    return x87_sub(now, guest_pop_st0()) < type->activity_time;
}

/* thiscall, plain ret, one local and two saved registers; the callers read al only */
void powers_glue_lock_recently_active(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    g_eax = lock_recently_active(g_ecx) ? 1u : 0u;
    g_esp = entry;
    guest_return(0);
}

/* the stamp, on every path */
int powers_writes_lock_recently_active(GuestRange *out, int max)
{
    return add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(ActivityLock, activity_stamp), sizeof(float));
}

/* 0x00082310: the heading the player should face, as its lock component gives it (0x000A0550):
 * towards what is locked on, or its own. */
#define LOCK_HEADING_VA      0x000A0550u   /* thiscall () -> float; not readable yet */
typedef struct { uint32_t unknown_0x00, session; } HeadingMover;                         /* +0x04  HeadingSession * */
typedef struct { uint8_t unknown_0x00[0x30]; uint32_t player; } HeadingSession;          /* +0x30  Character * */

static uint32_t mover_player_lock(const HeadingMover *mover)
{
    return GUEST(const Character, GUEST(const HeadingSession, mover->session)->player)->lock;
}

static double mover_wanted_heading(const HeadingMover *mover)
{
    guest_thiscall(LOCK_HEADING_VA, mover_player_lock(mover), 0, NULL);
    return guest_pop_st0();
}

/* thiscall, a tail jump, plain ret; the result is the float the target leaves */
void powers_glue_mover_wanted_heading(void)
{
    guest_return_st0(mover_wanted_heading(GUEST(const HeadingMover, g_ecx)));
    guest_return(0);
}

/* The lock's activity stamp, which 0x000A0550 may renew through lock_recently_active; the rest
 * of what it does is on its own stack. */
int powers_writes_mover_wanted_heading(GuestRange *out, int max)
{
    const uint32_t lock = mover_player_lock(GUEST(const HeadingMover, g_ecx));
    return add_write_range(out, max, 0, lock + (uint32_t)offsetof(ActivityLock, activity_stamp), sizeof(float));
}

/* 0x00057D20: how far a heading the mover keeps (+0x1FC) is from the one the player should have. */
#define MOVER_WANTED_HEADING_VA 0x00082310u  /* thiscall () -> float */
#define ANGLE_GAP_VA            0x0010EDC0u  /* (a, b) -> float */
typedef struct { uint8_t unknown_0x00[0x1FC]; uint32_t heading; } TurningMover;           /* +0x1FC: a float */
_Static_assert(offsetof(TurningMover, heading) == 0x1FC, "TurningMover layout");

static double mover_heading_gap(uint32_t mover)
{
    guest_thiscall(MOVER_WANTED_HEADING_VA, mover, 0, NULL);
    const float wanted = (float)guest_pop_st0();
    uint32_t angles[2] = { GUEST(const TurningMover, mover)->heading, 0 };
    memcpy(&angles[1], &wanted, sizeof wanted);
    guest_thiscall(ANGLE_GAP_VA, mover, 2, angles);
    return guest_pop_st0();
}

/* thiscall, plain ret; two words of locals and a saved register; the float is the result. Writes what
 * asking for the heading does. */
void powers_glue_mover_heading_gap(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 12u;
    const double gap = mover_heading_gap(g_ecx);
    g_esp = entry;
    guest_return(0);
    guest_return_st0(gap);
}

/* 0x0009D230: what an ability that runs on a charge (vtable 0x0022F6D0) does with a message. The
 * frame's update runs it, and a recharge fills it while it is not in use:
 *     charge = clamp(config.recharge_rate * amount + charge, 0, 1)
 * Every message then goes on to what all abilities do with it (0x000980E0). */
#define MESSAGE_PRESIMULATE  0xBD7A6353u   /* "presimulate", with the frame time */
#define MESSAGE_RECHARGE     0xCFB61F0Bu   /* "Recharge", with the amount */
#define ABILITY_MESSAGE_VA   0x000980E0u   /* thiscall (message) */
#define CLAMP_FLOAT_VA       0x00017EA0u   /* (least, value, most) -> float */
typedef struct { uint32_t vtable, kind; uint32_t amount; } AbilityMessage;               /* +0x08: a float */
typedef struct { uint8_t unknown_0x00[0x80]; uint32_t update; } ChargedAbilityVtable;    /* +0x80: (dt) */
typedef struct {
    uint32_t vtable;             /* +0x00 */
    uint8_t  unknown_0x04[0x0C];
    uint32_t config;             /* +0x10  ChargeConfig * */
    uint32_t unknown_0x14;
    float    charge;             /* +0x18 */
    uint8_t  unknown_0x1C[0x18];
    uint8_t  in_use;             /* +0x34 */
} ChargedAbility;
_Static_assert(offsetof(ChargedAbility, charge) == 0x18, "ChargedAbility layout");
_Static_assert(offsetof(ChargedAbility, in_use) == 0x34, "ChargedAbility layout");
typedef struct { uint8_t unknown_0x00[0x44]; float recharge_rate; } ChargeConfig;        /* +0x44 */

static void charged_ability_recharge(ChargedAbility *ability, float amount)
{
    const union { float f; uint32_t bits; } least = { 0.0f }, most = { 1.0f };
    union { float f; uint32_t bits; } charge;
    charge.f = (float)x87_add(x87_mul(GUEST(const ChargeConfig, ability->config)->recharge_rate, amount), ability->charge);
    const uint32_t arguments[3] = { least.bits, charge.bits, most.bits };
    guest_call(CLAMP_FLOAT_VA, 0, 0, 3, arguments);
    ability->charge = (float)guest_pop_st0();
}

static void charged_ability_message(uint32_t ability_va, uint32_t message_va)
{
    ChargedAbility *ability = GUEST(ChargedAbility, ability_va);
    const AbilityMessage *message = GUEST(const AbilityMessage, message_va);
    if (message->kind == MESSAGE_PRESIMULATE)
        guest_thiscall(GUEST(const ChargedAbilityVtable, ability->vtable)->update, ability_va, 1, &message->amount);
    else if (message->kind == MESSAGE_RECHARGE && !ability->in_use && ability->charge < 1.0f)
        charged_ability_recharge(ability, *GUEST(const float, message_va + (uint32_t)offsetof(AbilityMessage, amount)));
    guest_thiscall(ABILITY_MESSAGE_VA, ability_va, 1, &message_va);
}

/* thiscall, one argument, ret 4, two saved registers; no result */
void powers_glue_charged_ability_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    charged_ability_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* 0x00043BD0: have an object's state machine (+0xC8) go into a state at once. Nothing to do when it is in
 * it. Otherwise the state is asked for and the machine stepped with no time; the moment is noted. Returns
 * whether the machine is in the state, or has it. */
typedef struct { uint8_t unknown_0x00[0x0C]; uint32_t now; } PowersWorld;                  /* +0x0C  a float */
#define POWERS_WORLD_VA 0x00286768u          /* PowersWorld ** */
typedef struct {
    uint8_t      unknown_0x00[0xC8];
    StateMachine machine;        /* +0xC8 */
    uint8_t      unknown_0xE0[0x3C];
    uint32_t     entered_at;     /* +0x11C  a float, copied as bits */
} StatefulObject;
_Static_assert(offsetof(StatefulObject, machine) == 0xC8, "StatefulObject layout");
_Static_assert(offsetof(StatefulObject, entered_at) == 0x11C, "StatefulObject layout");

static bool object_state_enter(uint32_t object_va, uint32_t crc)
{
    StatefulObject *object = GUEST(StatefulObject, object_va);
    const uint32_t machine_va = object_va + (uint32_t)offsetof(StatefulObject, machine);
    const uint32_t current = object->machine.current, tick[2] = { object_va, 0 };
    if (current && GUEST(const State, current)->crc == crc)
        return true;
    if (!(uint8_t)guest_thiscall(STATE_REQUEST_VA, machine_va, 1, &crc))
        return false;
    object->entered_at = GUEST(const PowersWorld, GUEST_U32(POWERS_WORLD_VA))->now;
    guest_thiscall(STATE_TICK_VA, machine_va, 2, tick);
    return true;
}

/* thiscall (state), ret 4, two saved registers; al. The states' handlers act on other objects:
 * powers_writes_decline. */
void powers_glue_object_state_enter(void)
{
    const uint32_t entry = g_esp, crc = guest_arg(0);
    g_esp = entry - 8u;
    g_eax = object_state_enter(g_ecx, crc) ? 1u : 0u;
    g_esp = entry;
    guest_return(4);
}


/* 0x0009A670: put the lock ability back to its first state: idle, off, nothing wanted, and its two rows of flags clear. */
#define ABILITY_FLAGS_CLEAR_VA 0x00097C00u   /* thiscall (): `targeting` and the byte at +0x37 */
enum { LOCK_FLAG_ROWS = 2, LOCK_FLAGS_IN_ROW = 4 };
typedef struct { uint8_t unknown_0x00[0x48]; uint8_t flags[LOCK_FLAG_ROWS][LOCK_FLAGS_IN_ROW]; } LockAbilityFlags;   /* in Ability */
_Static_assert(offsetof(LockAbilityFlags, flags) == 0x48 && sizeof(LockAbilityFlags) == sizeof(Ability), "LockAbilityFlags layout");

static void lock_ability_reset(uint32_t ability)
{
    state_change(ability + (uint32_t)offsetof(LockAbility, machine), ability, ST_IDLE);
    guest_thiscall(ABILITY_FLAGS_CLEAR_VA, ability, 0, NULL);
    memset(GUEST(LockAbilityFlags, ability)->flags, 0, sizeof GUEST(LockAbilityFlags, ability)->flags);
    GUEST(LockAbility, ability)->wanted = 0;
}

/* thiscall, no arguments; two saved registers; no result is read. The states' handlers run: powers_writes_decline. */
void powers_glue_lock_ability_reset(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 8u;
    lock_ability_reset(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0009AAE0: the message handler of a weapon with a state machine at +0x44 and a model whose looks it steps. The frame's
 * "simulate" steps the state, unless the weapon is in use and a value of its character's part is above a trace, which ends the
 * use; either way the model is told the charge. The other message steps the looks. Every one then goes on to what all abilities
 * do. */
#define WEAPON_MSG_SIMULATE  0xD2EB1B81u
#define WEAPON_MSG_LOOKS     0xFAA22138u
#define WEAPON_LOOKS_STEP_VA 0x0009B7E0u     /* thiscall (dt) */
#define WEAPON_TRACE_VA      0x0022F50Cu     /* 0.0001 */
typedef struct { uint8_t unknown_0x00[0x350]; float value; } WeaponHinderer;          /* +0x350 */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t hinderer; } WeaponCarrier;     /* +0x38  WeaponHinderer * */
typedef struct { uint8_t unknown_0x00[0xD8]; uint32_t charge; } WeaponModel;         /* +0xD8 */
typedef struct {
    uint32_t     vtable;         /* +0x00  AbilityVtable * */
    uint8_t      unknown_0x04[0x14];
    uint32_t     charge;         /* +0x18  a float, moved as it is */
    uint8_t      unknown_0x1C[8];
    uint32_t     carrier;        /* +0x24  WeaponCarrier * */
    uint8_t      unknown_0x28[4];
    uint32_t     model;          /* +0x2C  WeaponModel * */
    uint8_t      unknown_0x30[4];
    uint8_t      in_use;         /* +0x34 */
    uint8_t      unknown_0x35[0x0F];
    StateMachine machine;        /* +0x44 */
    uint8_t      looks[4];       /* +0x5C  where 0x0009B7E0's object starts */
} SteppedWeapon;
_Static_assert(offsetof(SteppedWeapon, carrier) == 0x24 && offsetof(SteppedWeapon, model) == 0x2C, "SteppedWeapon layout");
_Static_assert(offsetof(SteppedWeapon, machine) == 0x44 && offsetof(SteppedWeapon, looks) == 0x5C, "SteppedWeapon layout");

static bool weapon_is_hindered(const SteppedWeapon *w)
{
    return w->in_use && GUEST(const WeaponHinderer, GUEST(const WeaponCarrier, w->carrier)->hinderer)->value
                        > *GUEST(const float, WEAPON_TRACE_VA);
}

static void stepped_weapon_message(uint32_t weapon, uint32_t message_va)
{
    const SteppedWeapon *w = GUEST(const SteppedWeapon, weapon);
    const AbilityMessage *message = GUEST(const AbilityMessage, message_va);
    if (message->kind == WEAPON_MSG_SIMULATE) {
        const uint32_t forced = 1, step[2] = { weapon, message->amount };
        if (weapon_is_hindered(w))
            guest_thiscall(ability_vtable(weapon)->end, weapon, 1, &forced);
        else
            guest_thiscall(STATE_TICK_VA, weapon + (uint32_t)offsetof(SteppedWeapon, machine), 2, step);
        GUEST(WeaponModel, w->model)->charge = w->charge;
    }
    if (message->kind == WEAPON_MSG_LOOKS)
        guest_thiscall(WEAPON_LOOKS_STEP_VA, weapon + (uint32_t)offsetof(SteppedWeapon, looks), 1, &message->amount);
    guest_thiscall(ABILITY_MESSAGE_VA, weapon, 1, &message_va);
}

/* thiscall (message), ret 4; two saved registers; a message handler, no result. powers_writes_decline. */
void powers_glue_stepped_weapon_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    stepped_weapon_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* 0x0009C9E0 (virtual end): scan_end (0x000A1A30) of a class whose machine sits at +0xCC: when forced, or while targeting in any
 * state but the reading one, go idle and finish. */
typedef struct { uint8_t unknown_0x00[0xCC]; StateMachine machine; } LaterScanAbility;
_Static_assert(offsetof(LaterScanAbility, machine) == 0xCC, "LaterScanAbility layout");

static void later_scan_end(uint32_t ability, uint32_t force)
{
    const bool ends = GUEST(const Ability, ability)->targeting
                      && guest_thiscall(ability_vtable(ability)->state, ability, 0, NULL) != ST_READ;
    if (!ends && !(uint8_t)force)
        return;
    state_change(ability + (uint32_t)offsetof(LaterScanAbility, machine), ability, ST_IDLE);
    guest_thiscall(SCAN_FINISH_VA, ability, 1, &force);
}

/* thiscall (force), ret 4; three saved registers; no result. powers_writes_decline. */
void powers_glue_later_scan_end(void)
{
    const uint32_t entry = g_esp, force = guest_arg(0);
    g_esp = entry - 0x0Cu;
    later_scan_end(g_ecx, force);
    g_esp = entry;
    guest_return(4);
}

/* 0x000A36C0: an ability's method that only does something (0x000A33C0) while it is in use; 0x000A3710: a method (slot +0x44,
 * called when an ability is put into a slot) that five classes share, all of it in 0x00097C10. Neither target has a readable version
 * yet. */
#define ABILITY_IN_USE_STEP_VA 0x000A33C0u
#define ABILITY_PUT_IN_SLOT_VA 0x00097C10u

static void ability_step_if_in_use(uint32_t ability)
{
    if (GUEST(const Ability, ability)->targeting)
        guest_thiscall(ABILITY_IN_USE_STEP_VA, ability, 0, NULL);
}
static void ability_put_in_slot(uint32_t ability) { guest_thiscall(ABILITY_PUT_IN_SLOT_VA, ability, 0, NULL); }

/* both: thiscall, no arguments; tail jumps; no result. powers_writes_decline. */
void powers_glue_ability_step_if_in_use(void) { ability_step_if_in_use(g_ecx); guest_return(0); }
void powers_glue_ability_put_in_slot(void)    { ability_put_in_slot(g_ecx); guest_return(0); }

/* ---- a character's three abilities and the one it uses ---- */

/* 0x0009D2D0: take two rates of an ability slot from the character's type: how long a full charge lasts, for a rate of at least
 * one, and a second value as it is. Nothing without a character of the right kind. */
#define KIND_WITH_RATES 0x00679937u
#define RATE_ONE_VA     0x00225C28u
typedef struct { float duration; uint32_t second; } SlotRates;
typedef struct { uint8_t unknown_0x00[0x190]; float rate; uint32_t second; } RatedType;                      /* +0x190 */
typedef struct { uint32_t vtable; uint8_t unknown_0x04[0x18]; uint32_t type; } RatedCharacter;               /* +0x1C  RatedType * */
_Static_assert(offsetof(RatedType, second) == 0x194, "RatedType layout");
_Static_assert(offsetof(RatedCharacter, type) == 0x1C, "RatedCharacter layout");

static void slot_rates_take(SlotRates *rates, uint32_t character)
{
    if (!character || !target_is_kind(character, KIND_WITH_RATES))
        return;
    const RatedType *type = GUEST(const RatedType, GUEST(const RatedCharacter, character)->type);
    const float one = *GUEST(const float, RATE_ONE_VA);
    if (type->rate >= one)
        rates->duration = (float)x87_div(one, type->rate);
    rates->second = type->second;
}

/* thiscall (character), ret 4; two saved registers; the caller reads no result */
void powers_glue_slot_rates_take(void)
{
    const uint32_t entry = g_esp, character = guest_arg(0);
    g_esp = entry - 8u;
    slot_rates_take(GUEST(SlotRates, g_ecx), character);
    g_esp = entry;
    guest_return(4);
}
int powers_writes_slot_rates_take(GuestRange *out, int max) { return add_write_range(out, max, 0, g_ecx, sizeof(SlotRates)); }

#define KIND_LOCK_ABILITY   0x71C8DF8Fu
#define HOLDER_NOTE_VA      0x000C7E80u      /* thiscall (ability): does nothing */
#define HOLDER_REST_VA      0x00029B30u      /* thiscall (): does nothing */
#define HOLDER_RECORDS_ERASE_VA 0x0009E0D0u  /* thiscall (first, last): records of 0x14 bytes */
enum { HELD_ABILITIES = 3, HOLDER_RECORD_BYTES = 0x14 };
typedef struct {
    uint8_t  unknown_0x00[0x3C];
    uint32_t character;                      /* +0x3C */
    uint32_t view;                           /* +0x40  HolderView * */
    uint8_t  unknown_0x44[8];
    uint32_t abilities[HELD_ABILITIES];      /* +0x4C  Ability *, or 0 */
    uint32_t used;                           /* +0x58  the one in use of the first two */
    uint8_t  unknown_0x5C[0xFC];
    uint8_t  noted[0x55];                    /* +0x158  an object of its own */
    uint8_t  flag_0x1AD, flag_0x1AE, flag_0x1AF;
    uint8_t  unknown_0x1B0[0x20];
    uint8_t  flag_0x1D0, unknown_0x1D1[3];
    uint32_t record_count, unknown_0x1D8, records;               /* +0x1D4 */
} AbilityHolder;
_Static_assert(offsetof(AbilityHolder, abilities) == 0x4C && offsetof(AbilityHolder, noted) == 0x158, "AbilityHolder layout");
_Static_assert(offsetof(AbilityHolder, flag_0x1AD) == 0x1AD && offsetof(AbilityHolder, flag_0x1D0) == 0x1D0, "AbilityHolder layout");
_Static_assert(offsetof(AbilityHolder, record_count) == 0x1D4, "AbilityHolder layout");
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t shown; uint8_t unknown_0x14[0x14]; uint32_t look; } HolderView;  /* +0x10, +0x28 */
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t set; } HolderShownVtable;      /* +0x4C  (1, 1) */
typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t refresh;            /* +0x40  () */
    uint32_t put_in;             /* +0x44  () */
    uint32_t taken_out;          /* +0x48  () */
    uint8_t  unknown_0x4C[8];
    uint32_t may_change;         /* +0x54  () -> al */
    uint8_t  unknown_0x58[8];
    uint32_t end;                /* +0x60  (force) */
} HeldAbilityVtable;
typedef struct { uint8_t unknown_0x00[0x11C]; uint32_t may_change, changed; } HolderCharacterVtable;    /* () -> al; (old, new) */
typedef struct { uint8_t unknown_0x00[0x180]; uint32_t look; } HeldAbilityConfig;    /* +0x180 */
_Static_assert(offsetof(HolderView, look) == 0x28, "HolderView layout");
_Static_assert(offsetof(HeldAbilityVtable, may_change) == 0x54 && offsetof(HeldAbilityVtable, end) == 0x60, "HeldAbilityVtable layout");

static const HeldAbilityVtable *held_ability_vtable(uint32_t ability)
{
    return GUEST(const HeldAbilityVtable, GUEST(const Ability, ability)->vtable);
}

/* 0x0009D380: put everything the holder has back as it should be */
static void ability_holder_refresh(uint32_t holder_va)
{
    AbilityHolder *holder = GUEST(AbilityHolder, holder_va);
    const uint32_t shown = GUEST(const HolderView, holder->view)->shown, on[2] = { 1, 1 };
    guest_thiscall(GUEST(const HolderShownVtable, GUEST_U32(shown))->set, shown, 2, on);
    for (int i = 0; i < HELD_ABILITIES; i++) {
        const uint32_t ability = holder->abilities[i];
        if (!ability)
            continue;
        guest_thiscall(held_ability_vtable(ability)->refresh, ability, 0, NULL);
        guest_thiscall(held_ability_vtable(ability)->put_in, ability, 0, NULL);
    }
    guest_thiscall(HOLDER_REST_VA, holder_va + (uint32_t)offsetof(AbilityHolder, noted), 0, NULL);
    holder->flag_0x1D0 = 0;
}

/* 0x0009D3E0: may a slot's ability be changed for another? Always when it is empty; else the ability and then the character
 * must agree. */
static bool ability_slot_may_change(const AbilityHolder *holder, uint32_t slot)
{
    const uint32_t ability = holder->abilities[slot];
    if (!ability)
        return true;
    if (!(guest_thiscall(held_ability_vtable(ability)->may_change, ability, 0, NULL) & 0xFFu))
        return false;
    const uint32_t character = holder->character;
    return (guest_thiscall(GUEST(const HolderCharacterVtable, GUEST_U32(character))->may_change, character, 0, NULL) & 0xFFu) != 0;
}

/* The one taken out is told only when its +0x35 is set; the character hears of both. */
static void ability_slot_change(uint32_t holder_va, uint32_t slot, uint32_t ability)
{
    AbilityHolder *holder = GUEST(AbilityHolder, holder_va);
    const uint32_t old_and_new[2] = { holder->abilities[slot], ability }, old = old_and_new[0];
    if (old && GUEST(const Ability, old)->may_begin)
        guest_thiscall(held_ability_vtable(old)->taken_out, old, 0, NULL);
    holder->abilities[slot] = ability;
    if (ability)
        guest_thiscall(held_ability_vtable(ability)->put_in, ability, 0, NULL);
    guest_thiscall(HOLDER_NOTE_VA, holder_va + (uint32_t)offsetof(AbilityHolder, noted), 1, &ability);
    const uint32_t character = holder->character;
    guest_thiscall(GUEST(const HolderCharacterVtable, GUEST_U32(character))->changed, character, 2, old_and_new);
}

/* The one in use is then what is in the slot, or, for an emptied one of the first two, what the other of them has. */
static void ability_holder_use(AbilityHolder *holder, uint32_t slot, uint32_t ability)
{
    const uint32_t next = holder->abilities[ability ? slot : slot == 0 ? 1u : 0u];
    if (holder->used == next)
        return;
    holder->used = next;
    if (next)
        GUEST(HolderView, holder->view)->look = GUEST(const HeldAbilityConfig, GUEST(const Ability, next)->config)->look;
    holder->flag_0x1AD = 0;
}

/* 0x0009D530: put an ability, or none, in a slot. The one in use is ended first in any case. Without `force` nothing
 * else happens when the slot may not change; the answer is then no. */
static bool ability_holder_put(uint32_t holder_va, uint32_t ability, uint32_t slot, bool force)
{
    AbilityHolder *holder = GUEST(AbilityHolder, holder_va);
    const uint32_t forced = 1;
    if (holder->used)
        guest_thiscall(held_ability_vtable(holder->used)->end, holder->used, 1, &forced);
    if (force || holder->abilities[slot] != ability) {
        if (!force && !ability_slot_may_change(holder, slot))
            return false;
        ability_slot_change(holder_va, slot, ability);
    }
    if (slot == 0 || slot == 1)
        ability_holder_use(holder, slot, ability);
    return true;
}

/* 0x0009E510: stop everything: the first lock ability wants nothing more, every ability is ended unless it objects, two flags
 * are cleared and the records dropped. */
static void ability_holder_stop(uint32_t holder_va)
{
    AbilityHolder *holder = GUEST(AbilityHolder, holder_va);
    const uint32_t not_forced = 0;
    for (int i = 0; i < HELD_ABILITIES; i++) {
        const uint32_t ability = holder->abilities[i];
        if (ability && target_is_kind(ability, KIND_LOCK_ABILITY)) {
            GUEST(LockAbility, ability)->wanted = 0;
            break;
        }
    }
    for (int i = 0; i < HELD_ABILITIES; i++) {
        const uint32_t ability = holder->abilities[i];
        if (ability)
            guest_thiscall(held_ability_vtable(ability)->end, ability, 1, &not_forced);
    }
    holder->flag_0x1AF = 0;
    holder->flag_0x1AE = 0;
    const uint32_t all[2] = { holder->records, holder->records + holder->record_count * HOLDER_RECORD_BYTES };
    guest_thiscall(HOLDER_RECORDS_ERASE_VA, holder_va + (uint32_t)offsetof(AbilityHolder, record_count), 2, all);
}

/* thiscall, no arguments; four saved registers; no result. This one and the next three call the abilities' own methods, which
 * do as they like: powers_writes_decline. */
void powers_glue_ability_holder_refresh(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    ability_holder_refresh(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* thiscall (slot), ret 4; one saved register; the answer is in al, all that its callers read */
void powers_glue_ability_slot_may_change(void)
{
    const uint32_t entry = g_esp, slot = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = ability_slot_may_change(GUEST(const AbilityHolder, g_ecx), slot) ? 1u : 0u;
    g_esp = entry;
    guest_return(4);
}

/* thiscall (ability, slot, force: a byte), ret 0xC; four saved registers; the answer is in al */
void powers_glue_ability_holder_put(void)
{
    const uint32_t entry = g_esp, ability = guest_arg(0), slot = guest_arg(1);
    const bool force = (uint8_t)guest_arg(2) != 0;
    g_esp = entry - 0x10u;
    g_eax = ability_holder_put(g_ecx, ability, slot, force) ? 1u : 0u;
    g_esp = entry;
    guest_return(12);
}

/* thiscall, no arguments; four saved registers; no caller reads a result */
void powers_glue_ability_holder_stop(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    ability_holder_stop(g_ecx);
    g_esp = entry;
    guest_return(0);
}


/* 0x0009A7E0: construct the lock ability on top of the base every ability with rows of flags has
 * (0x00099040): its state machine, left idle, and an entry named 9D109ED3 with the flag 0 in the table the
 * level's conditions are looked up in. */
#define FLAGGED_ABILITY_CONSTRUCT_VA 0x00099040u /* thiscall, the same four arguments */
#define CONDITION_TABLE_GET_VA       0x00089840u /* () -> the table */
#define CONDITION_TABLE_ADD_VA       0x0008B230u /* thiscall (name and value) -> bool: there was room */
#define LOCK_ABILITY_RESET_VA        0x0009A670u /* thiscall (); not readable yet */
#define LOCK_ABILITY_VTABLE          0x0022F478u
#define LOCK_ABILITY_LINK_VTABLE     0x0022FDF8u
#define LOCK_ABILITY_STATES_VA       0x0024A268u /* State[2]: ST_IDLE first */
#define LOCK_CONDITION_NAME          0x9D109ED3u
/* only the low byte of the value is set: the rest is what the stack held */
typedef struct { uint32_t name; uint8_t value, unknown_0x05[3]; } NamedCondition;
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t vtable; } AbilityLink;             /* +0x1C */
_Static_assert(offsetof(AbilityLink, vtable) == offsetof(Ability, target_link), "AbilityLink layout");

static void lock_machine_construct(uint32_t machine_va)
{
    StateMachine *machine = GUEST(StateMachine, machine_va);
    const uint32_t idle = ST_IDLE;
    machine->states = LOCK_ABILITY_STATES_VA;
    machine->count = 2;
    machine->previous = 0;
    machine->current = 0;
    machine->pending = LOCK_ABILITY_STATES_VA;
    machine->hold_exit = 0;
    guest_thiscall(STATE_REQUEST_VA, machine_va, 1, &idle);
    machine->current = machine->pending;
    machine->hold_exit = 1;
}

/* `condition_va`: room for the entry, which the table copies */
static uint32_t lock_ability_construct(uint32_t lock_va, const uint32_t arguments[4], uint32_t condition_va)
{
    LockAbility *lock = GUEST(LockAbility, lock_va);
    NamedCondition *condition = GUEST(NamedCondition, condition_va);
    guest_thiscall(FLAGGED_ABILITY_CONSTRUCT_VA, lock_va, 4, arguments);
    lock->base.vtable = LOCK_ABILITY_VTABLE;
    GUEST(AbilityLink, lock_va)->vtable = LOCK_ABILITY_LINK_VTABLE;
    lock_machine_construct(lock_va + (uint32_t)offsetof(LockAbility, machine));
    condition->name = LOCK_CONDITION_NAME;
    condition->value = 0;
    const uint32_t table = guest_call(CONDITION_TABLE_GET_VA, 0, 0, 0, NULL);
    guest_thiscall(CONDITION_TABLE_ADD_VA, table, 1, &condition_va);
    guest_thiscall(LOCK_ABILITY_RESET_VA, lock_va, 0, NULL);
    return lock_va;
}

/* thiscall, four arguments; ret 0x10; two locals (the entry) and three saved registers; the object. It
 * reserves a handle and starts states: powers_writes_decline. */
void powers_glue_lock_ability_construct(void)
{
    const uint32_t entry = g_esp;
    const uint32_t arguments[4] = { guest_arg(0), guest_arg(1), guest_arg(2), guest_arg(3) };
    g_esp = entry - 0x14u;
    const uint32_t lock = lock_ability_construct(g_ecx, arguments, entry - 8u);
    g_esp = entry;
    g_eax = lock;
    guest_return(16);
}

/* ---- the abilities a character has ---- */

/* 0x0009A270, 0x0009A280: may the lock ability's slot `mode` be used, and its count. Slots +0x88 and +0x8C
 * of the lock ability (vtable 0x0022F478), where psychokinesis has pk_mode_allows and pk_mode_count. The
 * number is not checked (kept). */
typedef struct { uint32_t ability; uint8_t enabled, unknown_0x05[3]; uint32_t count; } LockSlotState;    /* +0x08 */
_Static_assert(sizeof(LockSlotState) == sizeof(LockSlot), "LockSlotState size");

static uint32_t lock_slot_offset(uint32_t mode) { return (uint32_t)offsetof(LockAbility, slots) + mode * (uint32_t)sizeof(LockSlotState); }
static const LockSlotState *lock_slot_state(uint32_t lock, uint32_t mode) { return GUEST(const LockSlotState, lock + lock_slot_offset(mode)); }

/* The answer is the low byte; above it stays the byte's place in the object, counted in words. */
static uint32_t lock_mode_allows(uint32_t lock, uint32_t mode)
{
    const uint32_t word = mode * (uint32_t)(sizeof(LockSlotState) / sizeof(uint32_t))
                        + (uint32_t)((offsetof(LockAbility, slots) + offsetof(LockSlotState, enabled)) / sizeof(uint32_t));
    return (word & ~0xFFu) | lock_slot_state(lock, mode)->enabled;
}

static uint32_t lock_mode_count(uint32_t lock, uint32_t mode) { return lock_slot_state(lock, mode)->count; }

/* both: thiscall (mode); ret 4; no static callers: the whole result word is reproduced */
void powers_glue_lock_mode_allows(void) { g_eax = lock_mode_allows(g_ecx, guest_arg(0)); guest_return(4); }
void powers_glue_lock_mode_count(void)  { g_eax = lock_mode_count(g_ecx, guest_arg(0)); guest_return(4); }

/* 0x000A5720: a name for what psychokinesis is doing: 29E4B782 with the flag at +0x4E, else F03B831F with
 * the one at +0x4D, else none. Slot +0x7C of its vtable (0x0022FF50), where most abilities answer 0. */
typedef struct { uint8_t unknown_0x00[0x4D]; uint8_t flag_0x4D, flag_0x4E; } PkActivityFlags;
_Static_assert(offsetof(PkActivityFlags, flag_0x4E) == 0x4E, "PkActivityFlags layout");
#define PK_ACTIVITY_4E 0x29E4B782u
#define PK_ACTIVITY_4D 0xF03B831Fu

static uint32_t pk_activity_name(const PkActivityFlags *pk)
{
    if (pk->flag_0x4E)
        return PK_ACTIVITY_4E;
    return pk->flag_0x4D ? PK_ACTIVITY_4D : 0;
}

void powers_glue_pk_activity_name(void) { g_eax = pk_activity_name(GUEST(const PkActivityFlags, g_ecx)); guest_return(0); }

/* 0x000A5740: psychokinesis' slot +0xA0, which asks its character (slot +0x68) and hands back the room for
 * the answer. The two callers known (0x000A5DDF, 0x000A6427) pass a vector on their stack. */
typedef struct { uint8_t unknown_0x00[0x68]; uint32_t method_68; } CharacterVtable68;                    /* (out) */
_Static_assert(offsetof(CharacterVtable68, method_68) == 0x68, "CharacterVtable68 layout");

static uint32_t pk_ask_character(const Ability *pk, uint32_t out_va)
{
    const uint32_t vtable = GUEST(const Character, pk->character)->vtable;
    guest_thiscall(GUEST(const CharacterVtable68, vtable)->method_68, pk->character, 1, &out_va);
    return out_va;
}

/* thiscall (out); ret 4; one saved register; the result is out */
void powers_glue_pk_ask_character(void)
{
    const uint32_t entry = g_esp, out = guest_arg(0);
    g_esp = entry - 4u;
    g_eax = pk_ask_character(GUEST(const Ability, g_ecx), out);
    g_esp = entry;
    guest_return(4);
}

/* 0x000A5790: the object at +0x10C of a held thing, if it is of the kind B1401582 (what holds the thing in
 * the air: psychokinesis steers it), else 0. No thing gives 0 too. */
#define KIND_PK_CARRIER 0xB1401582u
typedef struct { uint8_t unknown_0x00[0x10C]; uint32_t carrier; } CarriedThing;      /* +0x10C */
_Static_assert(offsetof(CarriedThing, carrier) == 0x10C, "CarriedThing layout");

static uint32_t thing_pk_carrier(uint32_t thing)
{
    const uint32_t kind = KIND_PK_CARRIER;
    if (!thing)
        return 0;
    const uint32_t carrier = GUEST(const CarriedThing, thing)->carrier;
    if (!carrier)
        return 0;
    return (uint8_t)guest_thiscall(GUEST(const MoverKindVtable, GUEST_U32(carrier))->is_kind, carrier, 1, &kind) ? carrier : 0;
}

/* thiscall; plain ret; one saved register when there is a thing */
void powers_glue_thing_pk_carrier(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    g_eax = thing_pk_carrier(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* a class check only answers */
int powers_writes_none(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x000A5F70: the row of the table in psychokinesis' config (+0x304) for a value: the first whose limit the
 * value does not pass, and the last one when it passes them all, or is no number. */
typedef struct { float limit, value[3]; } PkTableRow;
typedef struct { int32_t count; PkTableRow row[1]; } PkTable;                        /* +0x04 */
typedef struct { uint8_t unknown_0x00[0x304]; uint32_t table; } PkConfig;            /* +0x304  PkTable * */
_Static_assert(offsetof(PkConfig, table) == 0x304, "PkConfig layout");

static uint32_t pk_table_row(const Ability *pk, float value)
{
    const uint32_t table_va = GUEST(const PkConfig, pk->config)->table;
    const PkTable *table = GUEST(const PkTable, table_va);
    int32_t i = 0;
    while (i < table->count && !(value <= table->row[i].limit))
        i++;
    if (i >= table->count)
        i = table->count - 1;
    return table_va + (uint32_t)offsetof(PkTable, row) + (uint32_t)i * (uint32_t)sizeof(PkTableRow);
}

/* thiscall (value); ret 4; the row's address */
void powers_glue_pk_table_row(void)
{
    g_eax = pk_table_row(GUEST(const Ability, g_ecx), *GUEST(const float, g_esp + 4u));
    guest_return(4);
}

/* The lock component again (LockComponent above), as the holder of the character's abilities: all of them in
 * a list, three of them in slots. */
#define ABILITY_SLOTS 3
typedef struct {
    uint8_t  unknown_0x00[0x10];
    uint32_t first;              /* +0x010  AbilityNode *; the list's head, linked to itself when empty */
    uint32_t last;               /* +0x014 */
    uint8_t  unknown_0x18[0x24];
    uint32_t character;          /* +0x03C  Character * */
    uint32_t sight;              /* +0x040  LockSight * */
    uint8_t  unknown_0x44[8];
    uint32_t slot[ABILITY_SLOTS];    /* +0x04C  Ability * */
    uint32_t owner;              /* +0x058  the ability that owns the lock */
    uint8_t  unknown_0x5C[0xFC];
    uint32_t object_0x158;       /* +0x158  told of what a slot gets; its two methods do nothing */
    uint8_t  unknown_0x15C[0x51];
    uint8_t  flag_0x1AD;         /* +0x1AD */
} LockingHolder;
_Static_assert(offsetof(LockingHolder, character) == 0x3C, "LockingHolder layout");
_Static_assert(offsetof(LockingHolder, slot) == 0x4C, "LockingHolder layout");
_Static_assert(offsetof(LockingHolder, owner) == offsetof(LockComponent, owner), "LockingHolder layout");
_Static_assert(offsetof(LockingHolder, object_0x158) == 0x158, "LockingHolder layout");
_Static_assert(offsetof(LockingHolder, flag_0x1AD) == 0x1AD, "LockingHolder layout");
typedef struct { uint32_t next, prev, ability; } AbilityNode;
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t object; uint8_t unknown_0x14[0x14]; uint32_t value_0x28; } LockSight;
_Static_assert(offsetof(LockSight, value_0x28) == 0x28, "LockSight layout");
typedef struct { uint8_t unknown_0x00[0x180]; uint32_t sight_value; } SightConfig;   /* +0x180 */
_Static_assert(offsetof(SightConfig, sight_value) == 0x180, "SightConfig layout");

/* 0x0009D440: give the lock to an ability, or to none; the line of sight takes a value (+0x180) from the
 * new owner's config. Nothing happens when it owns the lock already. */
static void lock_owner_set(LockingHolder *holder, uint32_t ability)
{
    if (holder->owner == ability)
        return;
    holder->owner = ability;
    if (ability)
        GUEST(LockSight, holder->sight)->value_0x28 =
            GUEST(const SightConfig, GUEST(const Ability, ability)->config)->sight_value;
    holder->flag_0x1AD = 0;
}

/* thiscall (ability); ret 4; none of the four callers reads a result */
void powers_glue_lock_owner_set(void)
{
    lock_owner_set(GUEST(LockingHolder, g_ecx), guest_arg(0));
    guest_return(4);
}

int powers_writes_lock_owner_set(GuestRange *out, int max)
{
    int n = add_write_range(out, max, 0, g_ecx + (uint32_t)offsetof(LockingHolder, owner), sizeof(uint32_t));
    n = add_write_range(out, max, n, g_ecx + (uint32_t)offsetof(LockingHolder, flag_0x1AD), 1);
    if (!guest_arg(0) || guest_arg(0) == GUEST(const LockingHolder, g_ecx)->owner)
        return n;
    return add_write_range(out, max, n, GUEST(const LockingHolder, g_ecx)->sight + (uint32_t)offsetof(LockSight, value_0x28),
                           sizeof(uint32_t));
}

/* 0x0009DF70 (from the character's handler 0x00081CC0): switch on or off that nothing is used up (the byte
 * the gauges look at too, gauge_drain), and fill up every ability the character has. */
#define NOTHING_USED_UP_VA 0x002867ACu       /* uint8_t */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t config, amount; } SuppliedAbility;                 /* +0x14 */
typedef struct { uint8_t unknown_0x00[0x1C]; uint32_t full_amount; } SupplyConfig;                       /* +0x1C */
_Static_assert(offsetof(SuppliedAbility, amount) == 0x14, "SuppliedAbility layout");
_Static_assert(offsetof(SupplyConfig, full_amount) == 0x1C, "SupplyConfig layout");
enum { ABILITIES_WALK_CAP = 256 };       /* the writes function's own; a character has a handful */

static void abilities_fill_up(uint32_t holder_va, uint8_t nothing_used_up)
{
    const uint32_t head = holder_va + (uint32_t)offsetof(LockingHolder, first);
    *GUEST(uint8_t, NOTHING_USED_UP_VA) = nothing_used_up;
    for (uint32_t node = GUEST(const AbilityNode, head)->next; node != head; node = GUEST(const AbilityNode, node)->next) {
        SuppliedAbility *ability = GUEST(SuppliedAbility, GUEST(const AbilityNode, node)->ability);
        ability->amount = GUEST(const SupplyConfig, ability->config)->full_amount;
    }
}

/* thiscall (a byte); ret 4; the one caller reads no result */
void powers_glue_abilities_fill_up(void)
{
    abilities_fill_up(g_ecx, (uint8_t)guest_arg(0));
    guest_return(4);
}

int powers_writes_abilities_fill_up(GuestRange *out, int max)
{
    const uint32_t head = g_ecx + (uint32_t)offsetof(LockingHolder, first);
    int n = add_write_range(out, max, 0, NOTHING_USED_UP_VA, 1), walked = 0;
    for (uint32_t node = GUEST_U32(head); node != head; node = GUEST(const AbilityNode, node)->next) {
        if (++walked > ABILITIES_WALK_CAP)
            return -1;
        n = add_write_range(out, max, n, GUEST(const AbilityNode, node)->ability + (uint32_t)offsetof(SuppliedAbility, amount),
                            sizeof(uint32_t));
    }
    return n;
}

/* 0x0009DE20: put an ability, by its name, into a slot. A name the character has no ability of empties the
 * slot instead: the lock's owner ends what it does, and if the ability there can be put away and the
 * character agrees, it is told and the slot is cleared. Emptying one of the first two slots gives the lock
 * to what is in the other. Returns what 0x0009D530 says, or false when no such ability was found. */
#define ABILITY_SLOT_FILL_VA 0x0009D530u     /* thiscall (ability, slot, force) -> bool; not readable yet */
#define HOLDER_OBJECT_TELL_VA 0x000C7E80u    /* thiscall (ability): does nothing */
typedef struct {
    uint8_t  unknown_0x00[0x40];
    uint32_t method_40;          /* +0x40  () */
    uint32_t taken_out;          /* +0x44  () */
    uint32_t put_away;           /* +0x48  () */
    uint8_t  unknown_0x4C[8];
    uint32_t may_be_put_away;    /* +0x54  () -> bool */
    uint8_t  unknown_0x58[8];
    uint32_t end;                /* +0x60  (force) */
} SlotAbilityMethods;
_Static_assert(offsetof(SlotAbilityMethods, may_be_put_away) == 0x54, "SlotAbilityMethods layout");
_Static_assert(offsetof(SlotAbilityMethods, end) == offsetof(AbilityVtable, end), "SlotAbilityMethods layout");
typedef struct { uint8_t unknown_0x00[0x11C]; uint32_t may_change, changed; } CharacterSlotMethods;      /* +0x120  (old, new) */
_Static_assert(offsetof(CharacterSlotMethods, may_change) == 0x11C, "CharacterSlotMethods layout");
typedef struct { uint8_t unknown_0x00[0x3C]; uint32_t name; } NamedAbility;          /* +0x3C */
_Static_assert(offsetof(NamedAbility, name) == 0x3C, "NamedAbility layout");

static const SlotAbilityMethods *slot_ability_methods(uint32_t ability)
{
    return GUEST(const SlotAbilityMethods, GUEST(const Ability, ability)->vtable);
}

static const CharacterSlotMethods *character_slot_methods(uint32_t character)
{
    return GUEST(const CharacterSlotMethods, GUEST(const Character, character)->vtable);
}

static uint32_t ability_by_name(uint32_t holder_va, uint32_t name)
{
    const uint32_t head = holder_va + (uint32_t)offsetof(LockingHolder, first);
    for (uint32_t node = GUEST_U32(head); node != head; node = GUEST(const AbilityNode, node)->next)
        if (GUEST(const NamedAbility, GUEST(const AbilityNode, node)->ability)->name == name)
            return GUEST(const AbilityNode, node)->ability;
    return 0;
}

static void ability_put_away_if_ready(uint32_t ability)
{
    if (GUEST(const Ability, ability)->may_begin)
        guest_thiscall(slot_ability_methods(ability)->put_away, ability, 0, NULL);
}

/* false: the slot's ability or the character refused */
static bool ability_slot_clear(uint32_t holder_va, uint32_t slot)
{
    LockingHolder *holder = GUEST(LockingHolder, holder_va);
    const uint32_t current = holder->slot[(int32_t)slot], none = 0;
    if (!current)
        return true;
    if (!(uint8_t)guest_thiscall(slot_ability_methods(current)->may_be_put_away, current, 0, NULL))
        return false;
    if (!(uint8_t)guest_thiscall(character_slot_methods(holder->character)->may_change, holder->character, 0, NULL))
        return false;
    const uint32_t gone[2] = { holder->slot[(int32_t)slot], none };
    if (gone[0])
        ability_put_away_if_ready(gone[0]);
    holder->slot[(int32_t)slot] = 0;
    guest_thiscall(HOLDER_OBJECT_TELL_VA, holder_va + (uint32_t)offsetof(LockingHolder, object_0x158), 1, &none);
    guest_thiscall(character_slot_methods(holder->character)->changed, holder->character, 2, gone);
    return true;
}

static uint8_t ability_slot_set(uint32_t holder_va, uint32_t name, uint32_t slot, uint32_t force)
{
    LockingHolder *holder = GUEST(LockingHolder, holder_va);
    const uint32_t found = ability_by_name(holder_va, name), at_once = 1;
    if (found) {
        const uint32_t args[3] = { found, slot, force };
        return (uint8_t)guest_thiscall(ABILITY_SLOT_FILL_VA, holder_va, 3, args);
    }
    if (holder->owner)
        guest_thiscall(slot_ability_methods(holder->owner)->end, holder->owner, 1, &at_once);
    if (ability_slot_clear(holder_va, slot) && slot <= 1)
        lock_owner_set(holder, holder->slot[slot == 0 ? 1 : 0]);
    return 0;
}

/* thiscall (name, slot, force); ret 0xC; the answer in al, all its caller reads; three saved registers. The
 * calls reach many classes: powers_writes_decline. */
void powers_glue_ability_slot_set(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), slot = guest_arg(1), force = guest_arg(2);
    g_esp = entry - 0x0Cu;
    const uint8_t done = ability_slot_set(g_ecx, name, slot, force);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | done;
    guest_return(12);
}

/* 0x0009EB20 (from 0x00081730, which quiets a character's parts one by one): stop all the abilities: the
 * object the line of sight belongs to is told, the lock is let go, and each slot's ability is put away and
 * told so. */
#define ABILITIES_CALM_VA    0x0009E510u     /* thiscall (); not readable yet */
#define LOCK_CLEAR_VA        0x0009FED0u     /* thiscall () */
#define HOLDER_OBJECT_STOP_VA 0x00029B30u    /* thiscall (): does nothing */
typedef struct { uint8_t unknown_0x00[0x4C]; uint32_t method_4c; } SightObjectVtable;                    /* (0, 0) */
_Static_assert(offsetof(SightObjectVtable, method_4c) == 0x4C, "SightObjectVtable layout");

static void abilities_stop(uint32_t holder_va)
{
    const LockingHolder *holder = GUEST(const LockingHolder, holder_va);
    const uint32_t object = GUEST(const LockSight, holder->sight)->object, none[2] = { 0, 0 };
    guest_thiscall(GUEST(const SightObjectVtable, GUEST_U32(object))->method_4c, object, 2, none);
    guest_thiscall(ABILITIES_CALM_VA, holder_va, 0, NULL);
    lock_set_mode(holder_va, 0);
    guest_thiscall(LOCK_CLEAR_VA, holder_va, 0, NULL);
    for (int i = 0; i < ABILITY_SLOTS; i++) {
        const uint32_t ability = holder->slot[i];
        if (!ability)
            continue;
        ability_put_away_if_ready(ability);
        guest_thiscall(slot_ability_methods(ability)->method_40, ability, 0, NULL);
    }
    guest_thiscall(HOLDER_OBJECT_STOP_VA, holder_va + (uint32_t)offsetof(LockingHolder, object_0x158), 0, NULL);
}

/* thiscall; four saved registers, off the stack before the last call (a jump on to a routine that does
 * nothing); plain ret; no result. powers_writes_decline. */
void powers_glue_abilities_stop(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    abilities_stop(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00098110 (from nine places where an ability goes off): the emitters named in the ability's config
 * (+0x1D4) are asked for at its character, unless the record behind the ability's +0x24 bars it. The names go
 * to the emitters' routine as a vector of its own, by value; that routine frees it. */
#define COUNTED_WORDS_VECTOR_VA 0x00012360u  /* thiscall (counted words): vector_of_counted_words */
#define EMITTER_NAMES_POST_VA   0x000943E0u  /* thiscall (a vector by value); not readable yet */
typedef struct { uint8_t unknown_0x00[0x1D4]; uint32_t emitter_names; } EmitterConfig;                   /* +0x1D4 */
typedef struct { uint8_t unknown_0x00[0x24]; uint32_t source_link; } LinkedAbility;                      /* +0x24 */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t record; } AbilitySourceLink;                       /* +0x38 */
typedef struct { uint8_t unknown_0x00[0x2FC]; uint32_t bars_emitters; } AbilitySourceRecord;             /* +0x2FC */
typedef struct { uint32_t count, capacity, block; } NamesVector;
_Static_assert(offsetof(EmitterConfig, emitter_names) == 0x1D4, "EmitterConfig layout");
_Static_assert(offsetof(AbilitySourceRecord, bars_emitters) == 0x2FC, "AbilitySourceRecord layout");

static void ability_emitters_post(uint32_t ability_va, uint32_t names_va)
{
    const Ability *ability = GUEST(const Ability, ability_va);
    const uint32_t record = GUEST(const AbilitySourceLink, GUEST(const LinkedAbility, ability_va)->source_link)->record;
    if (GUEST(const AbilitySourceRecord, record)->bars_emitters)
        return;
    guest_thiscall(COUNTED_WORDS_VECTOR_VA, names_va, 1, &GUEST(const EmitterConfig, ability->config)->emitter_names);
    const NamesVector *names = GUEST(const NamesVector, names_va);
    const uint32_t by_value[3] = { names->count, names->capacity, names->block };
    guest_thiscall(EMITTER_NAMES_POST_VA, ability->character, 3, by_value);
}

/* thiscall; plain ret; one saved register, then the vector, which in the original is itself the second
 * call's three arguments (here they are pushed again below it: the same values). No caller reads a result.
 * An allocation and posts to the emitters: powers_writes_decline. */
void powers_glue_ability_emitters_post(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x10u;
    ability_emitters_post(g_ecx, entry - 0x10u);
    g_esp = entry;
    guest_return(0);
}

/* 0x000A2B00: change what an ability shows on its character (0x0009F550, on the part at +0xBC), and
 * remember it at +0x100. */
#define SHOWN_ACTION_CHANGE_VA 0x0009F550u   /* thiscall (action); not readable yet */
typedef struct {
    uint8_t  unknown_0x00[0xBC];
    uint32_t action_player;      /* +0x0BC  ActionPlayer starts here */
    uint8_t  unknown_0xC0[0x40];
    uint32_t action;             /* +0x100 */
} ActingAbility;
_Static_assert(offsetof(ActingAbility, action_player) == 0xBC, "ActingAbility layout");
_Static_assert(offsetof(ActingAbility, action) == 0x100, "ActingAbility layout");

static void ability_action_change(uint32_t ability_va, uint32_t action)
{
    GUEST(ActingAbility, ability_va)->action = action;
    guest_thiscall(SHOWN_ACTION_CHANGE_VA, ability_va + (uint32_t)offsetof(ActingAbility, action_player), 1, &action);
}

/* thiscall (action); a jump on, which pops the argument; no result. powers_writes_decline. */
void powers_glue_ability_action_change(void)
{
    ability_action_change(g_ecx, guest_arg(0));
    guest_return(4);
}

/* The part of an ability that plays its action on the character (also the ActionPlayer at +0xBC above): a
 * state machine whose states each show a clip on one channel of the character's animator. */
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t character;          /* +0x08  Character *, whose +0x28 is the animated instance */
    uint8_t  unknown_0x0C[0x0C];
    uint32_t channel;            /* +0x18 */
    uint8_t  unknown_0x1C[8];
    uint32_t states[3];          /* +0x24  the state machine */
    uint32_t current;            /* +0x30  its current state; the first word is the state's name */
    uint32_t unknown_0x34[2];
    uint8_t  is_over;            /* +0x3C  the clip could not be started, or has been shown */
} ActionPlayer;
_Static_assert(offsetof(ActionPlayer, channel) == 0x18, "ActionPlayer layout");
_Static_assert(offsetof(ActionPlayer, current) == 0x30, "ActionPlayer layout");
_Static_assert(offsetof(ActionPlayer, is_over) == 0x3C, "ActionPlayer layout");
#define ACTION_STATES_FIND_VA 0x000836E0u    /* thiscall on the machine (name) -> found; asks for it */
#define ACTION_STATES_STEP_VA 0x0004C920u    /* thiscall on the machine (owner, step) */
#define ACTION_CLIP_START_VA  0x00108EA0u    /* thiscall (clip, for whom, channel, x, fraction) -> bool */
#define ACTION_CLIP_SEEK_VA   0x001083B0u    /* thiscall (fraction of the length, channel) */

/* 0x0009F300: go into the state with this name now, unless it is the current one. Always true. */
static bool action_state_enter(uint32_t player_va, uint32_t name)
{
    const uint32_t current = GUEST(const ActionPlayer, player_va)->current;
    const uint32_t machine = player_va + (uint32_t)offsetof(ActionPlayer, states), step[2] = { player_va, 0 };
    if ((current ? GUEST_U32(current) : 0) != name) {
        guest_thiscall(ACTION_STATES_FIND_VA, machine, 1, &name);
        guest_thiscall(ACTION_STATES_STEP_VA, machine, 2, step);
    }
    return true;
}

/* thiscall (name, not used); ret 8; al = 1; two saved registers. powers_writes_decline. */
void powers_glue_action_state_enter(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0);
    g_esp = entry - 8u;
    const bool entered = action_state_enter(g_ecx, name);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (entered ? 1u : 0u);
    guest_return(8);
}

/* 0x0009F640: start a state's clip on the character. Without a clip, or when it does not start, the state is
 * over at once. */
static void action_clip_start(ActionPlayer *player, uint32_t clip)
{
    if (!clip) {
        player->is_over = 1;
        return;
    }
    const uint32_t start[5] = { clip, player->character, player->channel, 0, 0 };
    if (!(uint8_t)guest_thiscall(ACTION_CLIP_START_VA, GUEST(const Character, player->character)->sounds, 5, start))
        player->is_over = 1;
}

/* thiscall (clip, a name that is not used); ret 8; one saved register; none of the four callers reads a
 * result. Starting a clip: powers_writes_decline. */
void powers_glue_action_clip_start(void)
{
    const uint32_t entry = g_esp, clip = guest_arg(0);
    g_esp = entry - 4u;
    action_clip_start(GUEST(ActionPlayer, g_ecx), clip);
    g_esp = entry;
    guest_return(8);
}

/* 0x0009F680: if the channel still plays this clip, move it to its end. A clip of 0 stands for a channel that
 * plays nothing. */
typedef struct { uint32_t playing, clip; uint8_t unknown_0x08[0x68]; } ActionChannel;
_Static_assert(sizeof(ActionChannel) == 0x70, "ActionChannel size");
typedef struct { uint8_t unknown_0x00[8]; uint32_t channels; } ActionInstance;       /* +0x08  ActionChannel[], or 0 */

static void action_clip_finish(const ActionPlayer *player, uint32_t clip)
{
    const uint32_t instance = GUEST(const Character, player->character)->sounds, number = player->channel;
    const uint32_t channels = GUEST(const ActionInstance, instance)->channels;
    uint32_t shown = 0;
    if (channels) {
        const ActionChannel *channel = GUEST(const ActionChannel, channels + number * (uint32_t)sizeof(ActionChannel));
        shown = channel->playing ? channel->clip : 0;
    }
    if (shown != clip)
        return;
    const union { float value; uint32_t bits; } whole = { .value = 1.0f };
    const uint32_t seek[2] = { whole.bits, number };
    guest_thiscall(ACTION_CLIP_SEEK_VA, instance, 2, seek);
}

/* thiscall (clip); ret 4; none of the six callers reads a result. The clip's length moves its events on:
 * powers_writes_decline. */
void powers_glue_action_clip_finish(void)
{
    action_clip_finish(GUEST(const ActionPlayer, g_ecx), guest_arg(0));
    guest_return(4);
}


/* ---- what the abilities do with the messages every object hears ----
 * All of them end in what every ability does with a message (0x000980E0). The handlers are slot +0x08 of the classes' vtables. */
#define POWER_MSG_COMMAND       0x1E8B523Cu  /* a button's command, with its name */
#define POWER_MSG_AFTER_PHYSICS 0xBEEFED9Eu
#define COMMAND_DISGUISE_TAKE   0xBBB07510u
#define COMMAND_DISGUISE_DROP   0x6F6114B2u
#define DISGUISE_TOGGLE_VA      0x000A33C0u  /* thiscall () */
#define DISGUISE_DROP_VA        0x000A2FA0u  /* thiscall () */
#define DISGUISE_ABILITY_OF_VA  0x000A2C50u  /* thiscall () -> the character's ability to disguise itself, or 0 */
typedef struct { uint8_t unknown_0x00[8]; uint32_t message; } MessageVtable;                 /* +0x08  (message) */
typedef struct { uint8_t unknown_0x00[0x80]; uint32_t update, after_physics; } SteppedAbilityVtable;   /* +0x80 (dt), +0x84 () */
_Static_assert(offsetof(SteppedAbilityVtable, after_physics) == 0x84, "SteppedAbilityVtable layout");

static void ability_message_base(uint32_t ability, uint32_t message_va) { guest_thiscall(ABILITY_MESSAGE_VA, ability, 1, &message_va); }

static const SteppedAbilityVtable *stepped_ability_vtable(uint32_t ability) { return GUEST(const SteppedAbilityVtable, GUEST_U32(ability)); }

/* 0x000A2680, 0x000A54A0, 0x000A6F20: three weapons that step themselves before the physics, each with a routine of its own */
#define WEAPON_22FB38_UPDATE_VA 0x000A21F0u  /* all three: thiscall (dt) */
#define WEAPON_22FEC0_UPDATE_VA 0x000A52C0u
#define WEAPON_2300C8_UPDATE_VA 0x000A6B80u

static void presimulated_weapon_message(uint32_t weapon, uint32_t message_va, uint32_t update_va)
{
    const AbilityMessage *message = GUEST(const AbilityMessage, message_va);
    if (message->kind == MESSAGE_PRESIMULATE)
        guest_thiscall(update_va, weapon, 1, &message->amount);
    ability_message_base(weapon, message_va);
}
static void weapon_22fb38_message(uint32_t weapon, uint32_t message) { presimulated_weapon_message(weapon, message, WEAPON_22FB38_UPDATE_VA); }
static void weapon_22fec0_message(uint32_t weapon, uint32_t message) { presimulated_weapon_message(weapon, message, WEAPON_22FEC0_UPDATE_VA); }
static void weapon_2300c8_message(uint32_t weapon, uint32_t message) { presimulated_weapon_message(weapon, message, WEAPON_2300C8_UPDATE_VA); }

/* All three, and the four below: thiscall (message), ret 4, a message handler without a result. What an ability's step does is not bounded:
 * powers_writes_decline. */
void powers_glue_weapon_22fb38_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    weapon_22fb38_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

void powers_glue_weapon_22fec0_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    weapon_22fec0_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

void powers_glue_weapon_2300c8_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    weapon_2300c8_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* 0x000A2D70 (vtable 0x0022FCB8): the ability behind the button that disguises: the command goes to the character's ability to disguise itself,
 * and then no further. */
static void disguise_button_message(uint32_t ability, uint32_t message_va)
{
    const AbilityMessage *message = GUEST(const AbilityMessage, message_va);
    if (message->kind == POWER_MSG_COMMAND) {
        if (message->amount == COMMAND_DISGUISE_TAKE && guest_thiscall(DISGUISE_ABILITY_OF_VA, ability, 0, NULL)) {
            guest_thiscall(DISGUISE_TOGGLE_VA, guest_thiscall(DISGUISE_ABILITY_OF_VA, ability, 0, NULL), 0, NULL);
            return;
        }
    } else if (message->kind == MESSAGE_PRESIMULATE) {
        guest_thiscall(stepped_ability_vtable(ability)->update, ability, 1, &message->amount);
    }
    ability_message_base(ability, message_va);
}

void powers_glue_disguise_button_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    disguise_button_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* 0x000A3650 (vtable 0x0022FD50): the ability to disguise oneself (the "holobob"): a step before the physics, two commands, and its looks. */
typedef struct { uint8_t unknown_0x00[0x48]; uint8_t looks[4]; } DisguiseLooks;               /* +0x48  where 0x0009B7E0's object starts */
_Static_assert(offsetof(DisguiseLooks, looks) == 0x48, "DisguiseLooks layout");

static void disguise_message(uint32_t ability, uint32_t message_va)
{
    const AbilityMessage *message = GUEST(const AbilityMessage, message_va);
    if (message->kind == MESSAGE_PRESIMULATE)
        guest_thiscall(stepped_ability_vtable(ability)->update, ability, 1, &message->amount);
    else if (message->kind == POWER_MSG_COMMAND && message->amount == COMMAND_DISGUISE_DROP)
        guest_thiscall(DISGUISE_DROP_VA, ability, 0, NULL);
    else if (message->kind == POWER_MSG_COMMAND && message->amount == COMMAND_DISGUISE_TAKE)
        guest_thiscall(DISGUISE_TOGGLE_VA, ability, 0, NULL);
    if (message->kind == WEAPON_MSG_LOOKS)
        guest_thiscall(WEAPON_LOOKS_STEP_VA, ability + (uint32_t)offsetof(DisguiseLooks, looks), 1, &message->amount);
    ability_message_base(ability, message_va);
}

void powers_glue_disguise_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    disguise_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* 0x000A34F0 (slot +0x80 of the same class): the frame's step of the disguise. The player's own word at +0x2FC says how far it is.
 *   PUTTING_ON: once the player is disguised, both clocks start from 0; when he is no longer at it, it is off.
 *   ON:         a clock counts while the player's meter is not full; the meter is used up by dt * drain, but not for a while after a grace
 *               time was given, nor when it is locked or the game's "free" switch is on. When the clock passes 2 seconds the disguise is
 *               taken off.
 *   TAKING_OFF: off as soon as the player's word is not 2.
 * A character of another kind is taken for address 0 and read all the same (kept). */
#define KIND_DISGUISED       0x00679937u     /* the player's kind of character */
#define DISGUISE_GAUGE_SET_VA 0x00059560u    /* thiscall on the gauge (value): gauge_set */
#define DISGUISE_LONGEST_VA  0x00226194u     /* 2.0f */
#define METERS_FREE_VA       0x002867ACu     /* a byte */
enum { DISGUISE_OFF = 0, DISGUISE_PUTTING_ON = 2, DISGUISE_ON = 3, DISGUISE_TAKING_OFF = 4 };
enum { PLAYER_DISGUISE_STARTING = 1, PLAYER_DISGUISE_CHANGING = 2, PLAYER_DISGUISED = 3 };
typedef struct { float most; uint32_t unknown_0x04; float value; uint32_t unknown_0x0C; uint32_t locked; } DisguiseGauge;   /* +0x08, +0x10 */
typedef struct { uint8_t unknown_0x00[0x368]; DisguiseGauge meter; } DisguiseMeters;          /* +0x368 */
typedef struct { uint8_t unknown_0x00[0x38]; uint32_t meters; } DisguiseCarrier;              /* +0x38  DisguiseMeters * */
typedef struct { uint8_t unknown_0x00[0x40]; float drain; } DisguiseConfig;                   /* +0x40  a second */
typedef struct { uint8_t unknown_0x000[0x2FC]; uint32_t disguise; } DisguisedPlayer;          /* +0x2FC */
typedef struct {
    uint8_t  unknown_0x000[0x10];
    uint32_t config;             /* +0x010  DisguiseConfig * */
    uint8_t  unknown_0x014[0x0C];
    uint32_t player;             /* +0x020  DisguisedPlayer * */
    uint32_t carrier;            /* +0x024  DisguiseCarrier * */
    uint8_t  unknown_0x028[0x1C];
    uint32_t state;              /* +0x044 */
    uint8_t  unknown_0x048[0x144];
    float    clock;              /* +0x18C */
    float    grace;              /* +0x190 */
    uint8_t  has_grace;          /* +0x194 */
} DisguiseAbility;
_Static_assert(offsetof(DisguiseAbility, carrier) == 0x24 && offsetof(DisguiseAbility, state) == 0x44, "DisguiseAbility layout");
_Static_assert(offsetof(DisguiseAbility, clock) == 0x18C && offsetof(DisguiseAbility, has_grace) == 0x194, "DisguiseAbility layout");

static uint32_t player_disguise(const DisguiseAbility *ability)
{
    uint32_t player = ability->player;
    if (player && !target_is_kind(player, KIND_DISGUISED))
        player = 0;
    return GUEST(const DisguisedPlayer, player)->disguise;
}

static void disguise_meter_drain(const DisguiseAbility *ability, float dt)
{
    const uint32_t meter_va = GUEST(const DisguiseCarrier, ability->carrier)->meters + (uint32_t)offsetof(DisguiseMeters, meter);
    const DisguiseGauge *meter = GUEST(const DisguiseGauge, meter_va);
    if (meter->locked || *GUEST(const uint8_t, METERS_FREE_VA))
        return;
    union { float f; uint32_t bits; } left;
    left.f = (float)x87_sub(meter->value, x87_mul(dt, GUEST(const DisguiseConfig, ability->config)->drain));
    guest_thiscall(DISGUISE_GAUGE_SET_VA, meter_va, 1, &left.bits);
}

static void disguise_on_step(DisguiseAbility *ability, uint32_t ability_va, float dt)
{
    const DisguiseGauge *meter = &GUEST(const DisguiseMeters, GUEST(const DisguiseCarrier, ability->carrier)->meters)->meter;
    if (x87_div(meter->value, meter->most) < *GUEST(const float, GAME_FLOAT_1_VA))
        ability->clock = (float)x87_add(dt, ability->clock);
    if (ability->has_grace) {
        const double grace = x87_sub(ability->grace, dt);
        ability->grace = (float)grace;
        if (grace <= *GUEST(const float, GAME_FLOAT_0_VA)) {
            ability->grace = 0.0f;
            ability->has_grace = 0;
        }
    } else {
        disguise_meter_drain(ability, dt);
    }
    if (ability->clock > *GUEST(const float, DISGUISE_LONGEST_VA))
        guest_thiscall(DISGUISE_TOGGLE_VA, ability_va, 0, NULL);
}

static void disguise_step(uint32_t ability_va, float dt)
{
    DisguiseAbility *ability = GUEST(DisguiseAbility, ability_va);
    if (ability->state == DISGUISE_ON) {
        disguise_on_step(ability, ability_va, dt);
    } else if (ability->state == DISGUISE_TAKING_OFF) {
        if (player_disguise(ability) != PLAYER_DISGUISE_CHANGING)
            ability->state = DISGUISE_OFF;
    } else if (ability->state == DISGUISE_PUTTING_ON) {
        const uint32_t player = player_disguise(ability);
        if (player == PLAYER_DISGUISED)
            ability->state = DISGUISE_ON;
        else if (player != PLAYER_DISGUISE_STARTING)
            ability->state = DISGUISE_OFF;
        ability->clock = 0.0f;
        ability->grace = 0.0f;
    }
}

/* thiscall (dt), ret 4; three saved registers; no result. powers_writes_decline. */
void powers_glue_disguise_step(void)
{
    const uint32_t entry = g_esp;
    const float dt = *GUEST(const float, entry + 4u);
    g_esp = entry - 12u;
    disguise_step(g_ecx, dt);
    g_esp = entry;
    guest_return(4);
}

/* 0x0009A150 (vtable 0x0022F3B8): an ability with several objects of its own (28-byte entries, the object first): while it is in use, two of the
 * messages go on to each of them, and "simulate" steps them (0x00099B50). */
#define SCAN_PARTS_STEP_VA 0x00099B50u       /* thiscall (dt) */
typedef struct { uint32_t object; uint8_t unknown_0x04[0x18]; } AbilityPart;
_Static_assert(sizeof(AbilityPart) == 0x1C, "AbilityPart size");
typedef struct { uint8_t unknown_0x00[0xAC]; int32_t part_count; uint32_t unknown_0xB0, parts; } PartedAbility;   /* +0xAC, +0xB4  AbilityPart[] */
_Static_assert(offsetof(PartedAbility, parts) == 0xB4, "PartedAbility layout");

static void parted_ability_message(uint32_t ability, uint32_t message_va)
{
    const AbilityMessage *message = GUEST(const AbilityMessage, message_va);
    const PartedAbility *parted = GUEST(const PartedAbility, ability);
    if (GUEST(const Ability, ability)->targeting) {
        if (message->kind == WEAPON_MSG_SIMULATE) {
            guest_thiscall(SCAN_PARTS_STEP_VA, ability, 1, &message->amount);
        } else if (message->kind == POWER_MSG_AFTER_PHYSICS || message->kind == WEAPON_MSG_LOOKS) {
            for (int32_t i = 0; i < parted->part_count; i++) {
                const uint32_t part = GUEST(const AbilityPart, parted->parts)[i].object;
                guest_thiscall(GUEST(const MessageVtable, GUEST_U32(part))->message, part, 1, &message_va);
            }
        }
    }
    ability_message_base(ability, message_va);
}

/* thiscall (message), ret 4; four saved registers; its three callers, handlers themselves, read no result. powers_writes_decline. */
void powers_glue_parted_ability_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 0x10u;
    parted_ability_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* 0x00098CE0 (vtable 0x0022F270): a weapon that hands two messages to methods of its own. Some time after its last use the camera is put back to
 * the distance its type gives; with "animate" the clips of its model are stepped, and its drawn part marked as moved. */
#define CAMERA_DISTANCE_SET_VA 0x0008FE30u   /* thiscall on the player's camera (three values) */
#define WEAPON_ANIMATOR_TICK_VA 0x000CCD90u  /* thiscall (dt): animator_tick; al */
enum { WEAPON_PART_MOVED = 0x10 };
typedef struct {
    uint8_t  unknown_0x000[0x1E0];
    uint8_t  moves_camera;       /* +0x1E0 */
    uint8_t  unknown_0x1E1[3];
    uint32_t camera[3];          /* +0x1E4 */
    uint32_t unknown_0x1F0[2];
    float    camera_after;       /* +0x1F8  seconds */
} CameraWeaponConfig;
_Static_assert(offsetof(CameraWeaponConfig, camera) == 0x1E4 && offsetof(CameraWeaponConfig, camera_after) == 0x1F8, "CameraWeaponConfig layout");
typedef struct {
    uint8_t  unknown_0x00[8];
    uint32_t animator;           /* +0x08  may be 0 */
    uint8_t  unknown_0x0C[0x1C];
    uint32_t drawn;              /* +0x28  may be 0 */
    uint8_t  unknown_0x2C[0x20];
    uint32_t flags;              /* +0x4C */
} CameraWeaponModel;
_Static_assert(offsetof(CameraWeaponModel, drawn) == 0x28 && offsetof(CameraWeaponModel, flags) == 0x4C, "CameraWeaponModel layout");
typedef struct { uint8_t unknown_0x000[0x1D0]; uint8_t plays; } CameraWeaponAnimator;         /* +0x1D0 */
typedef struct { uint8_t unknown_0x00[0x50]; float used_at; uint32_t unknown_0x54; uint32_t model; } CameraWeapon;   /* +0x50, +0x58; an Ability in front */
_Static_assert(offsetof(CameraWeapon, model) == 0x58, "CameraWeapon layout");

static void camera_weapon_camera(uint32_t weapon)
{
    const Ability *ability = GUEST(const Ability, weapon);
    const CameraWeaponConfig *config = GUEST(const CameraWeaponConfig, ability->config);
    const float now = GUEST(const ClockWorld, GUEST_U32(GAME_WORLD_VA))->now;
    if (x87_sub(now, GUEST(const CameraWeapon, weapon)->used_at) > config->camera_after && config->moves_camera)
        guest_thiscall(CAMERA_DISTANCE_SET_VA, GUEST(const Character, ability->character)->camera, 3, config->camera);
}

static void camera_weapon_animate(uint32_t weapon, uint32_t dt)
{
    CameraWeaponModel *model = GUEST(CameraWeaponModel, GUEST(const CameraWeapon, weapon)->model);
    const uint32_t animator = model->animator;
    if (!animator || !GUEST(const CameraWeaponAnimator, animator)->plays)
        return;
    if ((guest_thiscall(WEAPON_ANIMATOR_TICK_VA, animator, 1, &dt) & 0xFFu) && model->drawn)
        model->flags |= WEAPON_PART_MOVED;
}

/* `argument`: where the message's address was passed; "animate" leaves the seconds there (kept) */
static void camera_weapon_message(uint32_t weapon, uint32_t message_va, uint32_t *argument)
{
    const AbilityMessage *message = GUEST(const AbilityMessage, message_va);
    const uint32_t amount = message->amount;
    switch (message->kind) {
    case POWER_MSG_AFTER_PHYSICS: guest_thiscall(stepped_ability_vtable(weapon)->after_physics, weapon, 0, NULL); break;
    case MESSAGE_PRESIMULATE:     camera_weapon_camera(weapon); break;
    case WEAPON_MSG_SIMULATE:     guest_thiscall(stepped_ability_vtable(weapon)->update, weapon, 1, &amount); break;
    case WEAPON_MSG_LOOKS:        *argument = amount; camera_weapon_animate(weapon, amount); break;
    default:                      break;
    }
    ability_message_base(weapon, message_va);
}

/* thiscall (message), ret 4; three locals, of which one is only written, and two saved registers; no result. powers_writes_decline. */
void powers_glue_camera_weapon_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 0x14u;
    camera_weapon_message(g_ecx, message, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    guest_return(4);
}

/* 0x000A1FD0 (vtable 0x0022FAA0): a weapon with a beam. "Simulate", while it is in use, looks at what the player is locked on, or else aims at:
 *   - a character that the beam stays on for more than 0.6 s, of a type that can, and that is not marked against it, is given over to
 *     0x00105FB0; then the time starts again, as it does while there is no such character;
 *   - a second clock runs down to 0: with something under the beam it is set to the least of the type's two times, with nothing a mark is made
 *     where the beam ends (0x000A1FA0) and a time between the two is drawn.
 * Before that its sound, if it plays one, is stepped and follows the character. "Animate" steps the looks. */
#define BEAM_TARGET_IS_LIVE_VA 0x000A6F50u   /* thiscall on a TargetRef () */
#define BEAM_TARGET_OF_VA      0x000A6F60u   /* thiscall on a TargetRef () -> the object, or 0 */
#define BEAM_TARGET_TAKE_VA    0x00105FB0u   /* thiscall on the character (1) */
#define BEAM_MARK_VA           0x000A1FA0u   /* thiscall (0) */
#define BEAM_SOUND_STEP_VA     0x000D02F0u   /* thiscall (): delayed_sound_step */
#define BEAM_SOUND_PLACE_VA    0x000D0190u   /* thiscall (position): positioned_handle_set */
#define BEAM_DRAW_BETWEEN_VA   0x000D4300u   /* thiscall on the generator (two floats) -> float */
#define BEAM_GENERATOR_VA      0x00278A58u
#define BEAM_HOLD_VA           0x00226300u   /* 0.6f */
#define KIND_BEAM_CHARACTER    0xB405C7B6u
enum { BEAM_TARGET_IMMUNE = 0x200 };
typedef struct { uint8_t unknown_0x000[0x108]; uint8_t locked[0x28], aimed[4]; } BeamAim;     /* +0x108, +0x130: a TargetRef each */
_Static_assert(offsetof(BeamAim, aimed) == 0x130, "BeamAim layout");
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t character; } BeamTargetVtable;          /* +0x14 () -> object or 0 */
typedef struct { uint8_t unknown_0x000[0x1C]; uint32_t type; uint8_t unknown_0x020[0xB0]; uint32_t flags; } BeamCharacter;   /* +0x1C, +0xD0 */
_Static_assert(offsetof(BeamCharacter, flags) == 0xD0, "BeamCharacter layout");
typedef struct { uint8_t unknown_0x000[0x18E]; uint8_t can_be_taken; } BeamCharacterType;     /* +0x18E */
typedef struct { uint8_t unknown_0x000[0x290]; uint32_t mark_times[2]; } BeamConfig;          /* +0x290  floats */
typedef struct { uint8_t unknown_0x00[0x18]; uint32_t place_vtable; } BeamHolder;             /* +0x18  its first method: () -> position */
typedef struct {
    uint8_t  unknown_0x000[0x4C];
    uint8_t  looks[0x144];       /* +0x04C  where 0x0009B7E0's object starts */
    uint8_t  sound[0x14];        /* +0x190  a sound object of its own */
    uint32_t sound_playing;      /* +0x1A4  NO_HANDLE: none */
    uint8_t  unknown_0x1A8[0x14];
    union { float seconds; uint32_t bits; } mark_in;   /* +0x1BC */
    float    held_for;           /* +0x1C0 */
} BeamWeapon;                    /* an Ability in front */
_Static_assert(offsetof(BeamWeapon, sound) == 0x190 && offsetof(BeamWeapon, sound_playing) == 0x1A4, "BeamWeapon layout");
_Static_assert(offsetof(BeamWeapon, mark_in) == 0x1BC && offsetof(BeamWeapon, held_for) == 0x1C0, "BeamWeapon layout");

static void beam_sound_step(uint32_t weapon)
{
    const uint32_t sound = weapon + (uint32_t)offsetof(BeamWeapon, sound);
    if (GUEST(const BeamWeapon, weapon)->sound_playing == NO_HANDLE)
        return;
    guest_thiscall(BEAM_SOUND_STEP_VA, sound, 0, NULL);
    const uint32_t place = GUEST(const Ability, weapon)->character + (uint32_t)offsetof(BeamHolder, place_vtable);
    const uint32_t position = guest_thiscall(GUEST_U32(GUEST_U32(place)), place, 0, NULL);
    guest_thiscall(BEAM_SOUND_PLACE_VA, sound, 1, &position);
}

static uint32_t beam_target(uint32_t ref) { return guest_thiscall(BEAM_TARGET_OF_VA, ref, 0, NULL); }

/* the character the reference names, 0 for none and for anything else */
static uint32_t beam_character(uint32_t ref)
{
    if (!beam_target(ref))
        return 0;
    const uint32_t target = beam_target(ref);
    const uint32_t character = guest_thiscall(GUEST(const BeamTargetVtable, GUEST_U32(target))->character, target, 0, NULL);
    return character && target_is_kind(character, KIND_BEAM_CHARACTER) ? character : 0;
}

static void beam_hold(BeamWeapon *beam, uint32_t ref)
{
    static const uint32_t k_take = 1;
    const uint32_t character = beam_character(ref);
    if (character) {
        if (!(beam->held_for > *GUEST(const float, BEAM_HOLD_VA)))
            return;
        const BeamCharacter *c = GUEST(const BeamCharacter, character);
        if (!(c->flags & BEAM_TARGET_IMMUNE) && GUEST(const BeamCharacterType, c->type)->can_be_taken)
            guest_thiscall(BEAM_TARGET_TAKE_VA, character, 1, &k_take);
    }
    beam->held_for = 0.0f;
}

static void beam_mark(uint32_t weapon, uint32_t ref)
{
    static const uint32_t k_none = 0;
    BeamWeapon *beam = GUEST(BeamWeapon, weapon);
    if (!(beam->mark_in.seconds < *GUEST(const float, GAME_FLOAT_0_VA)))
        return;
    if (beam_target(ref)) {
        beam->mark_in.bits = GUEST(const BeamConfig, GUEST(const Ability, weapon)->config)->mark_times[0];
        return;
    }
    guest_thiscall(BEAM_MARK_VA, weapon, 1, &k_none);
    const uint32_t times = GUEST(const Ability, weapon)->config + (uint32_t)offsetof(BeamConfig, mark_times);
    guest_thiscall(BEAM_DRAW_BETWEEN_VA, BEAM_GENERATOR_VA, 1, &times);
    beam->mark_in.seconds = (float)guest_pop_st0();
}

static void beam_step(uint32_t weapon, const float *dt)
{
    BeamWeapon *beam = GUEST(BeamWeapon, weapon);
    beam_sound_step(weapon);
    if (!GUEST(const Ability, weapon)->targeting)
        return;
    beam->held_for = (float)x87_add(beam->held_for, *dt);
    beam->mark_in.seconds = (float)x87_sub(beam->mark_in.seconds, *dt);
    const uint32_t aim = GUEST(const Character, GUEST(const Ability, weapon)->character)->lock;
    uint32_t ref = aim + (uint32_t)offsetof(BeamAim, locked);
    if (!(guest_thiscall(BEAM_TARGET_IS_LIVE_VA, ref, 0, NULL) & 0xFFu))
        ref = aim + (uint32_t)offsetof(BeamAim, aimed);
    beam_hold(beam, ref);
    beam_mark(weapon, ref);
}

#define CHARGED_ABILITY_MESSAGE_VA 0x0009D230u   /* thiscall (message): charged_ability_message, above */

static void beam_weapon_message(uint32_t weapon, uint32_t message_va)
{
    const AbilityMessage *message = GUEST(const AbilityMessage, message_va);
    const uint32_t amount_va = message_va + (uint32_t)offsetof(AbilityMessage, amount);
    if (message->kind == WEAPON_MSG_SIMULATE)
        beam_step(weapon, GUEST(const float, amount_va));
    if (message->kind == WEAPON_MSG_LOOKS)
        guest_thiscall(WEAPON_LOOKS_STEP_VA, weapon + (uint32_t)offsetof(BeamWeapon, looks), 1, &message->amount);
    guest_thiscall(CHARGED_ABILITY_MESSAGE_VA, weapon, 1, &message_va);
}

/* thiscall (message), ret 4; four saved registers; a message handler, no result. powers_writes_decline. */
void powers_glue_beam_weapon_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 0x10u;
    beam_weapon_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* ---- the target an ability holds ---- */

/* 0x00097E60: hold another target, or none: the ability's link is taken off the list of the one it held, if that is still there, and put on that of
 * the new one, which is not looked for (kept). */
#define HANDLE_WATCH_VA 0x0010A260u          /* thiscall on the object (link) */

static void ability_hold_target(uint32_t ability, uint32_t handle)
{
    Ability *a = GUEST(Ability, ability);
    const uint32_t link = ability + (uint32_t)offsetof(Ability, target_link);
    const uint32_t old = ability_target(ability);
    if (old)
        guest_thiscall(HANDLE_DROP_VA, old, 1, &link);
    a->target = handle;
    if (handle != NO_HANDLE)
        guest_thiscall(HANDLE_WATCH_VA, ability_target(ability), 1, &link);
}

/* thiscall (handle), ret 4; two saved registers; its ten callers read no result. Two objects' lists change, one may grow: powers_writes_decline. */
void powers_glue_ability_hold_target(void)
{
    const uint32_t entry = g_esp, handle = guest_arg(0);
    g_esp = entry - 8u;
    ability_hold_target(g_ecx, handle);
    g_esp = entry;
    guest_return(4);
}

/* 0x00097D20 (the one method of the disguise's target link, vtable 0x0022FDF8; the link is part of the ability): an object's handle is another now, or
 * the object is gone (none). Gone, the ability ends, with its refusal sound. */
static void ability_target_changed(uint32_t link, uint32_t was, uint32_t is)
{
    const uint32_t ability = link - (uint32_t)offsetof(Ability, target_link), not_forced = 0;
    const union { float f; uint32_t bits; } full = { 1.0f };
    Ability *a = GUEST(Ability, ability);
    if (a->target != was)
        return;
    if (is != NO_HANDLE) {
        a->target = is;
        return;
    }
    guest_thiscall(ability_vtable(ability)->end, ability, 1, &not_forced);
    const uint32_t play[2] = { GUEST(const AbilityConfig, a->config)->refusal_sound, full.bits };
    guest_thiscall(PLAY_SOUND_VA, GUEST(const Character, a->character)->sounds, 2, play);
}

/* thiscall on the link (not read, the handle that was, the handle that is), ret 0xC; one saved register; no result. powers_writes_decline. */
void powers_glue_ability_target_changed(void)
{
    const uint32_t entry = g_esp, was = guest_arg(1), is = guest_arg(2);
    g_esp = entry - 4u;
    ability_target_changed(g_ecx, was, is);
    g_esp = entry;
    guest_return(12);
}

/* 0x00097C10: an ability is put into a slot: what shows it is told its type (0x000A2B00 for the usual kind, else its part alone, 0x0009F550), unless
 * it is hidden; from then on it may begin. */
#define SHOWN_TYPE_SET_VA      0x000A2B00u   /* thiscall (type) */
#define SHOWN_TYPE_SET_PART_VA 0x0009F550u   /* thiscall (type) */
typedef struct { uint8_t unknown_0x00[0x28]; uint8_t hidden, unknown_0x29[3]; uint32_t shower, shower_part; } AbilityShown;   /* +0x28; in Ability */
_Static_assert(offsetof(AbilityShown, shower) == 0x2C && offsetof(AbilityShown, shower_part) == 0x30, "AbilityShown layout");

static void ability_show_in_slot(uint32_t ability)
{
    const AbilityShown *shown = GUEST(const AbilityShown, ability);
    Ability *a = GUEST(Ability, ability);
    if (!shown->hidden && shown->shower)
        guest_thiscall(SHOWN_TYPE_SET_VA, shown->shower, 1, &a->config);
    else if (!shown->hidden && shown->shower_part)
        guest_thiscall(SHOWN_TYPE_SET_PART_VA, shown->shower_part, 1, &a->config);
    a->may_begin = 1;
}

/* thiscall, no arguments; one saved register; no caller reads a result. A state is changed: powers_writes_decline. */
void powers_glue_ability_show_in_slot(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    ability_show_in_slot(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x00097EB0: whether a place lies ahead of the weapon's muzzle: with p the muzzle and d the way it points (0x0009F270),
 *     normalize(d) . normalize((place - p) with z = 0) > 0.9 */
#define MUZZLE_GET_VA          0x0009F270u   /* thiscall (position out, direction out); al */
#define AHEAD_LEAST_VA         0x0022F250u   /* 0.9f */
#define AHEAD_SUBTRACT_VA      0x000D4820u   /* the results in registers, as vecmath.c: out = a - b */
#define AHEAD_NORMALIZE_VA     0x000D5010u
#define AHEAD_DOT_VA           0x000D4DD0u   /* -> float */
typedef struct { float x, y, z; } AheadVector;
typedef struct { AheadVector to_place, direction, muzzle; } AheadFrame;                       /* +0x00, +0x0C, +0x18 */

static bool place_is_ahead(const AbilityShown *shown, AheadVector place, uint32_t frame_va)
{
    AheadFrame *frame = GUEST(AheadFrame, frame_va);
    const uint32_t direction = frame_va + (uint32_t)offsetof(AheadFrame, direction), muzzle = frame_va + (uint32_t)offsetof(AheadFrame, muzzle);
    const uint32_t outs[2] = { muzzle, direction };
    if (!shown->shower_part || !(guest_thiscall(MUZZLE_GET_VA, shown->shower_part, 2, outs) & 0xFFu))
        return false;
    frame->to_place = place;
    guest_call(AHEAD_SUBTRACT_VA, frame_va, frame_va, 1, &muzzle);
    frame->to_place.z = 0.0f;
    guest_call(AHEAD_NORMALIZE_VA, direction, 0, 0, NULL);
    guest_call(AHEAD_NORMALIZE_VA, frame_va, 0, 0, NULL);
    guest_call(AHEAD_DOT_VA, direction, frame_va, 0, NULL);
    return guest_pop_st0() > *GUEST(const float, AHEAD_LEAST_VA);
}

/* thiscall (a place by value), ret 0xC; three vectors in the frame; its caller reads al. Nothing is written but the frame. */
void powers_glue_place_is_ahead(void)
{
    const uint32_t entry = g_esp, frame = entry - (uint32_t)sizeof(AheadFrame);
    const AheadVector place = *GUEST(const AheadVector, entry + 4u);
    g_esp = frame;
    const bool ahead = place_is_ahead(GUEST(const AbilityShown, g_ecx), place, frame);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (ahead ? 1u : 0u);
    guest_return(12);
}
int powers_writes_nothing(GuestRange *out, int max) { (void)out; (void)max; return 0; }

/* 0x0009C380 (slot +0x94 of the ability with the vtable 0x0022F600): asked about something the search for a target came across, answer with the handle
 * of the creature it belongs to: only while the ability is idle or active and the condition 0x0D63AB4C holds, and only for a creature that is marked,
 * has a flag set, and is of a type that allows it. The second argument is a word the answer always clears. */
#define SEARCH_CONDITION       0x0D63AB4Cu
#define SEARCH_CONDITIONS_VA   0x00089840u   /* () -> the table of conditions */
#define SEARCH_CONDITION_FIND_VA 0x0008AD10u /* thiscall (id) -> its entry, or 0 */
#define CREATURE_IS_MARKED_VA  0x00016F10u   /* thiscall (); al: character_mark_is_set */
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t owner; } FoundThingVtable;              /* +0x10 () -> object or 0 */
typedef struct {
    uint8_t  unknown_0x000[0x1C];
    uint32_t type;               /* +0x01C */
    uint32_t unknown_0x020;
    uint32_t handle;             /* +0x024 */
    uint8_t  unknown_0x028[0x3AA];
    uint8_t  flag_0x3D2;         /* +0x3D2 */
} SearchedCreature;
_Static_assert(offsetof(SearchedCreature, handle) == 0x24 && offsetof(SearchedCreature, flag_0x3D2) == 0x3D2, "SearchedCreature layout");
typedef struct { uint8_t unknown_0x000[0x51A]; uint8_t can_be_searched; } SearchedCreatureType;   /* +0x51A */

static uint32_t search_found_creature(uint32_t ability, uint32_t found, uint32_t *cleared)
{
    const uint32_t condition = SEARCH_CONDITION;
    *cleared = 0;
    const uint32_t state = guest_thiscall(ability_vtable(ability)->state, ability, 0, NULL);
    if (state != ST_IDLE && state != ST_ACTIVE)
        return NO_HANDLE;
    /* the id is already waiting for the search when the table is asked for */
    const uint32_t conditions = guest_call(SEARCH_CONDITIONS_VA, 0, 0, 1, &condition);
    if (!guest_thiscall(SEARCH_CONDITION_FIND_VA, conditions, 1, &condition))
        return NO_HANDLE;
    const uint32_t owner = guest_thiscall(GUEST(const FoundThingVtable, GUEST_U32(found))->owner, found, 0, NULL);
    if (!owner || !target_is_kind(owner, KIND_CREATURE) || !(guest_thiscall(CREATURE_IS_MARKED_VA, owner, 0, NULL) & 0xFFu))
        return NO_HANDLE;
    const SearchedCreature *creature = GUEST(const SearchedCreature, owner);
    if (!creature->flag_0x3D2 || !GUEST(const SearchedCreatureType, creature->type)->can_be_searched)
        return NO_HANDLE;
    return creature->handle;
}

/* thiscall (found, word to clear), ret 8; one saved register, from the owner on; eax. The getters are methods of any class: powers_writes_decline. */
void powers_glue_search_found_creature(void)
{
    const uint32_t entry = g_esp, found = guest_arg(0), cleared = guest_arg(1);
    g_eax = search_found_creature(g_ecx, found, GUEST(uint32_t, cleared));
    g_esp = entry;
    guest_return(8);
}

/* 0x0009DF10: put the ability a script names into one of a character's slots. 0x0009DE20 finds it by the CRC of the name among those the character
 * has; with none of the name the slot is emptied. */
#define HOLDER_NAME_CRC_VA    0x000D54A0u    /* the string, the starting value, in registers */
#define HOLDER_PUT_BY_NAME_VA 0x0009DE20u    /* thiscall (name CRC, slot, force); al */

static bool ability_holder_put_named(uint32_t holder, uint32_t name, uint32_t slot, uint32_t force)
{
    const uint32_t args[3] = { guest_call(HOLDER_NAME_CRC_VA, name, 0, 0, NULL), slot, force };
    return (guest_thiscall(HOLDER_PUT_BY_NAME_VA, holder, 3, args) & 0xFFu) != 0;
}

/* thiscall (name, slot, force), ret 0xC; one saved register; the answer in al, which neither caller reads. powers_writes_decline. */
void powers_glue_ability_holder_put_named(void)
{
    const uint32_t entry = g_esp, name = guest_arg(0), slot = guest_arg(1), force = guest_arg(2);
    g_esp = entry - 4u;
    g_eax = ability_holder_put_named(g_ecx, name, slot, force) ? 1u : 0u;
    g_esp = entry;
    guest_return(12);
}


/* ---- the lock's four abilities, and what the ones used on a target do with messages ---- */

/* more of the abilities' virtual functions */
typedef struct {
    uint8_t  unknown_0x00[0x44];
    uint32_t put_in_slot;        /* +0x44  () */
    uint8_t  unknown_0x48[0x48];
    uint32_t use_on;             /* +0x90  (target's handle, candidate) */
    uint32_t target_handle;      /* +0x94  (candidate, out) */
    uint32_t used_on;            /* +0x98  (target, or 0 for one of another kind) */
} LockedAbilityVtable;
_Static_assert(offsetof(LockedAbilityVtable, put_in_slot) == 0x44, "LockedAbilityVtable layout");
_Static_assert(offsetof(LockedAbilityVtable, use_on) == 0x90, "LockedAbilityVtable layout");
_Static_assert(offsetof(LockedAbilityVtable, target_handle) == offsetof(SlotAbilityVtable, target_handle), "LockedAbilityVtable layout");
_Static_assert(offsetof(LockedAbilityVtable, used_on) == 0x98, "LockedAbilityVtable layout");
typedef struct { uint8_t unknown_0x00[0x6C]; uint32_t start_effect; } LockTargetVtable;            /* +0x6C  (effect, 0, 0, 0, 1, 0) */
typedef struct { uint8_t unknown_0x000[0x140]; uint32_t show_effect; } LockCharacterVtable;        /* +0x140 (effect, 0, 0, 0, 1) */
_Static_assert(offsetof(LockTargetVtable, start_effect) == 0x6C, "LockTargetVtable layout");
_Static_assert(offsetof(LockCharacterVtable, show_effect) == 0x140, "LockCharacterVtable layout");
typedef struct { uint32_t ability; uint8_t enabled, unknown_0x05[3]; uint32_t found; } LockSlotFound;   /* a LockSlot */
_Static_assert(sizeof(LockSlotFound) == sizeof(LockSlot) && offsetof(LockSlotFound, found) == 8, "LockSlotFound layout");
typedef struct {                 /* the same object as LockAbility */
    uint8_t       unknown_0x00[offsetof(LockAbility, slots)];
    LockSlotFound slots[LOCK_SLOTS];     /* +0x68 */
    uint32_t      candidate;     /* +0x98  what the slots' abilities were last asked about, 0 for none */
} LockChoice;
_Static_assert(offsetof(LockChoice, slots) == 0x68, "LockChoice layout");
_Static_assert(offsetof(LockChoice, candidate) == offsetof(LockAbility, unknown_0x98), "LockChoice layout");
typedef struct { uint8_t unknown_0x000[0x1E0]; uint32_t ability_key[LOCK_SLOTS]; } LockConfig;           /* +0x1E0 */
_Static_assert(offsetof(LockConfig, ability_key) == 0x1E0, "LockConfig layout");
typedef struct {                 /* the start of ScanAbility, as the lock fills it in */
    uint8_t  unknown_0x00[0x44];
    uint32_t number_in_lock;     /* +0x44 */
    uint8_t  unknown_0x48[8];
    uint32_t parent;             /* +0x50 */
    uint32_t candidate;          /* +0x54 */
} LockedAbility;
_Static_assert(offsetof(LockedAbility, number_in_lock) == 0x44, "LockedAbility layout");
_Static_assert(offsetof(LockedAbility, parent) == offsetof(ScanAbility, parent), "LockedAbility layout");
_Static_assert(offsetof(LockedAbility, candidate) == offsetof(ScanAbility, unknown_0x54), "LockedAbility layout");
#define ABILITY_TARGET_SET_VA  0x00097E60u   /* thiscall (handle, or NO_HANDLE); not readable yet */
#define ABILITY_BY_KEY_VA      0x0009DDF0u   /* thiscall on the character's holder (key): list_10_find_3c */
#define CHARACTER_STATE_ASK_VA 0x000817E0u   /* thiscall on the character (state) */
#define EFFECT_OF_THE_LOCK     0x4C7F489Cu   /* on the target */
#define EFFECT_LOCK_OVER       0x75E36B90u   /* on the character */
enum { CHARACTER_STATE_USES_ABILITY = 0xFA };

static const LockedAbilityVtable *locked_ability_vtable(uint32_t ability)
{
    return GUEST(const LockedAbilityVtable, GUEST_U32(ability));
}
static void ability_target_set(uint32_t ability, uint32_t handle) { guest_thiscall(ABILITY_TARGET_SET_VA, ability, 1, &handle); }
static void ability_end_forced(uint32_t ability)
{
    static const uint32_t forced = 1;
    guest_thiscall(ability_vtable(ability)->end, ability, 1, &forced);
}
static void ability_refusal_sound(uint32_t ability_va)
{
    const Ability *ability = GUEST(const Ability, ability_va);
    const union { float f; uint32_t bits; } full_volume = { 1.0f };
    const uint32_t play[2] = { GUEST(const AbilityConfig, ability->config)->refusal_sound, full_volume.bits };
    guest_thiscall(PLAY_SOUND_VA, GUEST(const Character, ability->character)->sounds, 2, play);
}

/* what the target and the character show when the lock is on or over */
static void target_shows_lock(uint32_t target)
{
    static const uint32_t start[6] = { EFFECT_OF_THE_LOCK, 0, 0, 0, 1, 0 };
    guest_thiscall(GUEST(const LockTargetVtable, GUEST_U32(target))->start_effect, target, 6, start);
}
static void character_shows_lock_over(uint32_t character)
{
    static const uint32_t show[5] = { EFFECT_LOCK_OVER, 0, 0, 0, 1 };
    guest_thiscall(SCAN_OVER_VA, character, 0, NULL);
    guest_thiscall(GUEST(const LockCharacterVtable, GUEST_U32(character))->show_effect, character, 5, show);
}

/* 0x00098EE0: slot +0x9C of the ability with the vtable 0x0022FF50, and the end of another's (0x000998F0): the use on a
 * target is over. */
static void locked_ability_target_done(uint32_t ability, uint32_t target)
{
    if (!target)
        return;
    target_shows_lock(target);
    character_shows_lock_over(GUEST(const Ability, ability)->character);
}

/* thiscall (target, not used); ret 8; one saved register; no caller of the slot reads a result: powers_writes_decline */
void powers_glue_locked_ability_target_done(void)
{
    const uint32_t entry = g_esp, target = guest_arg(0);
    g_esp = entry - 4u;
    locked_ability_target_done(g_ecx, target);
    g_esp = entry;
    guest_return(8);
}

/* 0x00098F30: slot +0x90 of five abilities used through the lock: take the target and begin, or let it go again. */
static bool locked_ability_use_on(uint32_t ability_va, uint32_t handle, uint32_t candidate)
{
    LockedAbility *ability = GUEST(LockedAbility, ability_va);
    ability_target_set(ability_va, handle);
    ability->candidate = candidate;
    if (!(uint8_t)guest_thiscall(ability_vtable(ability_va)->try_begin, ability_va, 0, NULL)) {
        ability_target_set(ability_va, NO_HANDLE);
        ability->candidate = 0;
        return false;
    }
    const uint32_t target = ability_target(ability_va);
    const uint32_t scanned = target && target_is_kind(target, KIND_SCANNED) ? target : 0;
    guest_thiscall(locked_ability_vtable(ability_va)->used_on, ability_va, 1, &scanned);
    return true;
}

/* thiscall (handle, candidate); ret 8; two saved registers; al, which the slot's one caller (0x0009A380) does not even
 * read: powers_writes_decline */
void powers_glue_locked_ability_use_on(void)
{
    const uint32_t entry = g_esp, handle = guest_arg(0), candidate = guest_arg(1);
    g_esp = entry - 8u;
    const bool begun = locked_ability_use_on(g_ecx, handle, candidate);
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (begun ? 1u : 0u);
    guest_return(8);
}

/* 0x0009A290: slot +0x44 of the lock ability: find the four abilities its configuration names among the character's, and
 * tell each it is one of the lock's. One that is not there is not expected (kept). */
static void lock_slots_fill(uint32_t lock_va)
{
    LockChoice *lock = GUEST(LockChoice, lock_va);
    const Ability *base = GUEST(const Ability, lock_va);
    guest_thiscall(ABILITY_PUT_IN_SLOT_VA, lock_va, 0, NULL);
    const Character *character = GUEST(const Character, base->character);
    for (uint32_t i = 0; i < LOCK_SLOTS; i++) {
        const uint32_t key = GUEST(const LockConfig, base->config)->ability_key[i];
        const uint32_t ability = guest_thiscall(ABILITY_BY_KEY_VA, character->lock, 1, &key);
        lock->slots[i].ability = ability;
        GUEST(LockedAbility, ability)->parent = lock_va;
        GUEST(LockedAbility, ability)->number_in_lock = i;
        guest_thiscall(locked_ability_vtable(ability)->put_in_slot, ability, 0, NULL);
    }
}

/* thiscall; plain ret; a local and four saved registers; no caller of the slot reads a result: powers_writes_decline */
void powers_glue_lock_slots_fill(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x14u;
    lock_slots_fill(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0009A2F0: ask each of the four whether it has something to act on in the candidate: the answers are what the lock
 * offers. The last one that has gives the lock its target. `counter` is the argument's slot, where the original counts. */
static bool lock_candidate_take(uint32_t lock_va, uint32_t candidate, uint32_t *counter)
{
    LockChoice *lock = GUEST(LockChoice, lock_va);
    uint32_t target = NO_HANDLE;
    if (!candidate) {
        for (int i = 0; i < LOCK_SLOTS; i++)
            lock->slots[i].enabled = 0;
        return false;
    }
    *counter = LOCK_SLOTS;
    for (uint32_t i = 0; i < LOCK_SLOTS; i++) {
        LockSlotFound *slot = &lock->slots[i];
        if (slot->ability) {
            const uint32_t ask[2] = { candidate, lock_va + (uint32_t)(offsetof(LockChoice, slots) + i * sizeof *slot
                                                                      + offsetof(LockSlotFound, found)) };
            const uint32_t handle = guest_thiscall(locked_ability_vtable(slot->ability)->target_handle, slot->ability, 2, ask);
            slot->enabled = handle != NO_HANDLE;
            if (handle != NO_HANDLE)
                target = handle;
        }
        *counter = LOCK_SLOTS - 1 - i;
    }
    if (target == NO_HANDLE)
        return false;
    ability_target_set(lock_va, target);
    lock->candidate = candidate;
    return true;
}

/* thiscall (candidate); ret 4; four saved registers; al (its one caller, 0x0009A5A0, reads no more):
 * powers_writes_decline */
void powers_glue_lock_candidate_take(void)
{
    const uint32_t entry = g_esp, candidate = guest_arg(0);
    g_esp = entry - 0x10u;
    const bool taken = lock_candidate_take(g_ecx, candidate, GUEST(uint32_t, entry + 4u));
    g_esp = entry;
    g_eax = (g_eax & ~0xFFu) | (taken ? 1u : 0u);
    guest_return(4);
}

/* 0x0009A380: use one of the four on the lock's target: it gets the lock and the target, and the lock ends. One with
 * nothing to act on, or without a target, only makes the refusal's sound. `copy_va`: the argument's slot, where the
 * original puts a copy of the target's handle. */
static void lock_ability_use(uint32_t lock_va, uint32_t number, uint32_t copy_va)
{
    const Ability *base = GUEST(const Ability, lock_va);
    const LockChoice *lock = GUEST(const LockChoice, lock_va);
    const LockSlotFound *slot = &lock->slots[number];
    GUEST_U32(copy_va) = base->target;
    const bool has_target = guest_thiscall(HANDLE_GET_VA, copy_va, 0, NULL) != 0;
    if (!slot->ability || !slot->enabled || !has_target) {
        ability_refusal_sound(lock_va);
        return;
    }
    const uint32_t character = base->character, ability = slot->ability, state = CHARACTER_STATE_USES_ABILITY;
    guest_thiscall(SET_LOCK_OWNER_VA, GUEST(const Character, character)->lock, 1, &ability);
    const uint32_t use[2] = { base->target, lock->candidate };
    guest_thiscall(locked_ability_vtable(slot->ability)->use_on, slot->ability, 2, use);
    ability_target_set(lock_va, NO_HANDLE);
    ability_end_forced(lock_va);
    guest_thiscall(CHARACTER_STATE_ASK_VA, character, 1, &state);
}

/* thiscall (number, 0 to 3); ret 4; three saved registers; its one caller reads no result: powers_writes_decline */
void powers_glue_lock_ability_use(void)
{
    const uint32_t entry = g_esp, number = guest_arg(0);
    g_esp = entry - 0x0Cu;
    lock_ability_use(g_ecx, number, entry + 4u);
    g_esp = entry;
    guest_return(4);
}

/* 0x0009A510: a state's handler, the lock's idle one: on entering, nothing is offered and the target and the character
 * show that the lock is over. */
static void lock_state_idle(uint32_t lock_va, uint32_t message)
{
    LockChoice *lock = GUEST(LockChoice, lock_va);
    if (message != MSG_ENTER)
        return;
    for (int i = 0; i < LOCK_SLOTS; i++)
        lock->slots[i].enabled = 0;
    lock->candidate = 0;
    const uint32_t target = ability_target(lock_va);
    if (target && target_is_kind(target, KIND_SCANNED))
        target_shows_lock(target);
    character_shows_lock_over(GUEST(const Ability, lock_va)->character);
}

/* thiscall (message, argument); ret 8; two saved registers; the machine reads no result: powers_writes_decline */
void powers_glue_lock_state_idle(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    lock_state_idle(g_ecx, message);
    g_esp = entry;
    guest_return(8);
}

/* 0x000A5680 and 0x000A7B60: slot +0x44 of two abilities with models: put in a slot, each hangs its model on
 * the parts (+0x68) of what holds it; the second has four more. */
#define WEAPON_MODEL_SHOW_VA   0x0009B7C0u   /* thiscall on the model (): weapon_model_show */
#define WEAPON_MODEL_HANG_VA   0x0009B6E0u   /* thiscall on the model (place); not readable yet */
enum { MODELS_AT_ONCE = 4 };
typedef struct { uint8_t unknown_0x00[0x6C]; uint8_t model[4]; } AbilityWithModel;           /* +0x6C  where it starts */
_Static_assert(offsetof(AbilityWithModel, model) == 0x6C, "AbilityWithModel layout");
typedef struct {
    uint8_t  unknown_0x000[0x2C];
    uint32_t holder;             /* +0x02C */
    uint8_t  unknown_0x030[0x14];
    uint8_t  model[4];           /* +0x044  where it starts */
    uint8_t  unknown_0x048[0x6D0];
    uint32_t more[MODELS_AT_ONCE];       /* +0x718 */
} AbilityWithModels;
_Static_assert(offsetof(AbilityWithModels, model) == 0x44, "AbilityWithModels layout");
_Static_assert(offsetof(AbilityWithModels, more) == 0x718, "AbilityWithModels layout");
typedef struct { uint8_t unknown_0x00[0x68]; uint8_t parts[4]; } ModelHolder;                /* +0x68 */
_Static_assert(offsetof(ModelHolder, parts) == 0x68, "ModelHolder layout");

static void model_ability_put_in_slot(uint32_t ability)
{
    guest_thiscall(ABILITY_PUT_IN_SLOT_VA, ability, 0, NULL);
    guest_thiscall(WEAPON_MODEL_SHOW_VA, ability + (uint32_t)offsetof(AbilityWithModel, model), 0, NULL);
}

static void model_hang(uint32_t model, const AbilityWithModels *ability)
{
    const uint32_t parts = ability->holder + (uint32_t)offsetof(ModelHolder, parts);
    guest_thiscall(WEAPON_MODEL_HANG_VA, model, 1, &parts);
}

static void models_ability_put_in_slot(uint32_t ability_va)
{
    const AbilityWithModels *ability = GUEST(const AbilityWithModels, ability_va);
    guest_thiscall(ABILITY_PUT_IN_SLOT_VA, ability_va, 0, NULL);
    model_hang(ability_va + (uint32_t)offsetof(AbilityWithModels, model), ability);
    for (int i = 0; i < MODELS_AT_ONCE; i++)
        model_hang(ability->more[i], ability);
}

/* thiscall; the first ends in a tail jump, one saved register before it; no caller of the slot reads a result. Both:
 * powers_writes_decline */
void powers_glue_model_ability_put_in_slot(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 4u;
    model_ability_put_in_slot(g_ecx);
    g_esp = entry;
    guest_return(0);
}

void powers_glue_models_ability_put_in_slot(void)
{
    const uint32_t entry = g_esp;
    g_esp = entry - 0x0Cu;
    models_ability_put_in_slot(g_ecx);
    g_esp = entry;
    guest_return(0);
}

/* 0x0009C570, 0x000A1510 and 0x000A4B10: slot +0x08 of the three abilities that work on a target for a while: their
 * messages. The frame's "simulate" steps the states as long as there is something to work on, else the use is refused;
 * "firePressAbility" makes a pulse; the third takes the player's choice of a thought. Every message then goes on to what
 * the lock's abilities all do (0x0009A150). */
#define LOCKED_MESSAGE_VA      0x0009A150u   /* thiscall (message); not readable yet */
#define SCANNED_TARGET_VA      0x0009C410u   /* thiscall () -> the target if it is of the kind B405C7B6, or 0; not readable yet */
#define CREATURE_TARGET_VA     0x00099860u   /* thiscall () -> the target if it is a creature, or 0; not readable yet */
#define LOOKED_AT_PLACE_VA     0x000221A0u   /* thiscall on the character's holder () -> TargetRef *: live_target_ref */
#define LOOKED_AT_VA           0x000A6F60u   /* thiscall on it () -> candidate, or 0: target_ref_resolve */
#define THOUGHTS_STEP_VA       0x000A4190u   /* thiscall (dt); not readable yet */
#define MESSAGE_INPUT          0x1E8B523Cu
#define MESSAGE_SIMULATE       0xD2EB1B81u
#define MESSAGE_UPDATE         0xBEEFED9Eu
#define MESSAGE_ANIMATE        0xFAA22138u
#define INPUT_FIRE_PRESS       0x998414B8u   /* "firePressAbility" */
#define INPUT_FIRE_RELEASE     0x37D3BB78u   /* "fireReleaseAbility" */
#define INPUT_SET_THOUGHT      0x7A34DD75u   /* "SetThoughtSelection" */
#define INPUT_CANCEL_THOUGHT   0xED9FE23Au   /* "CancelThoughtSelection" */
#define ST_THOUGHT             0xB2333EBFu   /* the state after the choice; its name is not known */
#define NO_PULSE_TO_COME       0xBF800000u   /* -1.0f */
enum { TARGET_TAKES_NO_PULSE = 0x100, THOUGHT_FIRST = 1, THOUGHT_SECOND = 2 };
typedef struct { uint32_t vtable, kind, name, number; } InputMessage;                            /* +0x08, +0x0C */
typedef struct { uint8_t unknown_0x00[0xD0]; uint32_t flags; } PulsedTarget;                 /* +0xD0 */
_Static_assert(offsetof(PulsedTarget, flags) == 0xD0, "PulsedTarget layout");
typedef struct { uint8_t unknown_0x00[0x14]; uint32_t scanned; } LookedAtVtable;              /* +0x14  () -> the object it stands for */
_Static_assert(offsetof(LookedAtVtable, scanned) == 0x14, "LookedAtVtable layout");
typedef struct { uint8_t unknown_0x00[8]; uint32_t message; } HearingVtable;                 /* +0x08  (message) */
typedef struct { uint8_t unknown_0x00[0xE0]; uint32_t beam; } BeamAbility;                   /* +0xE0  an object that hears messages */
_Static_assert(offsetof(BeamAbility, beam) == 0xE0, "BeamAbility layout");
typedef struct { uint32_t object; uint8_t unknown_0x04[0x18]; } ThoughtRow;                  /* what one of them is shown by */
_Static_assert(sizeof(ThoughtRow) == 0x1C, "ThoughtRow size");
typedef struct {
    uint8_t  unknown_0x000[0x138];
    int32_t  row_count;          /* +0x138 */
    uint32_t unknown_0x13C;
    uint32_t rows;               /* +0x140  ThoughtRow[] */
    uint32_t chosen_object;      /* +0x144  or 0 */
    uint8_t  unknown_0x148[0x2C];
    uint8_t  chose_second;       /* +0x174 */
    uint8_t  unknown_0x175[0x0B];
    uint32_t choice;             /* +0x180  0, THOUGHT_FIRST or THOUGHT_SECOND */
} ThoughtAbility;
_Static_assert(offsetof(ThoughtAbility, rows) == 0x140, "ThoughtAbility layout");
_Static_assert(offsetof(ThoughtAbility, chose_second) == 0x174, "ThoughtAbility layout");
_Static_assert(offsetof(ThoughtAbility, choice) == 0x180, "ThoughtAbility layout");

static uint32_t ability_state(uint32_t ability) { return guest_thiscall(ability_vtable(ability)->state, ability, 0, NULL); }
static uint32_t scanned_target(uint32_t ability) { return guest_thiscall(SCANNED_TARGET_VA, ability, 0, NULL); }
static uint32_t creature_target(uint32_t ability) { return guest_thiscall(CREATURE_TARGET_VA, ability, 0, NULL); }
static void message_hear(uint32_t object, uint32_t message_va)
{
    guest_thiscall(GUEST(const HearingVtable, GUEST_U32(object))->message, object, 1, &message_va);
}

static void ability_step(uint32_t ability, uint32_t machine_offset, uint32_t dt)
{
    const uint32_t step[2] = { ability, dt };
    guest_thiscall(STATE_TICK_VA, ability + machine_offset, 2, step);
}

static void ability_refuse(uint32_t ability)
{
    ability_end_forced(ability);
    ability_refusal_sound(ability);
}

/* a pulse, unless the target takes none, and the countdown to the next */
static void ability_fire(uint32_t ability)
{
    if (!(GUEST(const PulsedTarget, scanned_target(ability))->flags & TARGET_TAKES_NO_PULSE))
        guest_thiscall(ability_vtable(ability)->pulse, ability, 0, NULL);
    ScanAbility *scan = GUEST(ScanAbility, ability);
    scan->pulse_countdown = GUEST(const AbilityConfig, scan->base.config)->pulse_countdown;
}

/* the object the character looks at, or 0 */
static uint32_t looked_at_candidate(uint32_t ability)
{
    const uint32_t holder = GUEST(const Character, GUEST(const Ability, ability)->character)->lock;
    return guest_thiscall(LOOKED_AT_VA, guest_thiscall(LOOKED_AT_PLACE_VA, holder, 0, NULL), 0, NULL);
}

/* the target may still be worked on: in the state `sure` anyway, else only while it is looked at; and its mind allows it */
static bool ability_keeps_target(uint32_t ability, uint32_t target, uint32_t sure)
{
    const uint32_t looked_at = looked_at_candidate(ability);
    if (ability_state(ability) != sure
        && (!looked_at || guest_thiscall(GUEST(const LookedAtVtable, GUEST_U32(looked_at))->scanned, looked_at, 0, NULL) != target))
        return false;
    return target && !target_refuses_scan(target);
}

static void later_scan_hear(uint32_t ability, uint32_t message_va)
{
    const InputMessage *message = GUEST(const InputMessage, message_va);
    if (message->kind == MESSAGE_SIMULATE) {
        if (ability_state(ability) == ST_IDLE)
            return;
        if (scanned_target(ability))
            ability_step(ability, (uint32_t)offsetof(LaterScanAbility, machine), message->name);
        else
            ability_refuse(ability);
    } else if (message->kind == MESSAGE_INPUT) {
        if (ability_state(ability) == ST_ACTIVE && message->name == INPUT_FIRE_PRESS)
            ability_fire(ability);
    }
}

static void beam_ability_hear(uint32_t ability, uint32_t message_va)
{
    const InputMessage *message = GUEST(const InputMessage, message_va);
    switch (message->kind) {
    case MESSAGE_SIMULATE:
        if (ability_state(ability) == ST_IDLE)
            return;
        if (ability_keeps_target(ability, scanned_target(ability), ST_READ))
            ability_step(ability, (uint32_t)offsetof(ScanAbility, machine), message->name);
        else
            ability_refuse(ability);
        return;
    case MESSAGE_INPUT:
        if (ability_state(ability) != ST_ACTIVE)
            return;
        if (message->name == INPUT_FIRE_PRESS)
            ability_fire(ability);
        else if (message->name == INPUT_FIRE_RELEASE)
            GUEST(ScanAbility, ability)->pulse_countdown = NO_PULSE_TO_COME;
        return;
    case MESSAGE_UPDATE:
    case MESSAGE_ANIMATE:
        if (ability_state(ability) != ST_IDLE)
            message_hear(GUEST(const BeamAbility, ability)->beam, message_va);
        return;
    default:
        return;
    }
}

static void thought_choose(uint32_t ability, uint32_t choice)
{
    ThoughtAbility *thought = GUEST(ThoughtAbility, ability);
    thought->choice = choice == THOUGHT_FIRST || choice == THOUGHT_SECOND ? choice : 0;
    if (choice == THOUGHT_SECOND)
        thought->chose_second = 1;
    state_change_unless_in(ability + (uint32_t)offsetof(ScanAbility, machine), ability, ST_THOUGHT);
}

static void thought_input(uint32_t ability, const InputMessage *message)
{
    if (ability_state(ability) == ST_ACTIVE) {
        if (message->name == INPUT_FIRE_PRESS)
            ability_fire(ability);
        return;
    }
    if (ability_state(ability) != ST_READ)
        return;
    const uint32_t target = creature_target(ability);
    if (!target || target_refuses_scan(target))
        ability_end_forced(ability);
    else if (message->name == INPUT_SET_THOUGHT)
        thought_choose(ability, message->number);
    else if (message->name == INPUT_CANCEL_THOUGHT)
        ability_end_forced(ability);
}

/* the rows hear it while the thoughts are shown, and the chosen one's object after the choice */
static void thought_objects_hear(uint32_t ability, uint32_t message_va)
{
    const ThoughtAbility *thought = GUEST(const ThoughtAbility, ability);
    const uint32_t state = ability_state(ability);
    if (state == ST_READ) {
        for (int32_t i = 0; i < thought->row_count; i++)
            message_hear(GUEST(const ThoughtRow, thought->rows)[i].object, message_va);
    } else if (state == ST_THOUGHT && thought->chosen_object) {
        message_hear(thought->chosen_object, message_va);
    }
}

static void thought_ability_hear(uint32_t ability, uint32_t message_va)
{
    const InputMessage *message = GUEST(const InputMessage, message_va);
    switch (message->kind) {
    case MESSAGE_SIMULATE:
        if (ability_state(ability) == ST_IDLE)
            return;
        if (ability_keeps_target(ability, creature_target(ability), ST_THOUGHT))
            ability_step(ability, (uint32_t)offsetof(ScanAbility, machine), message->name);
        else
            ability_refuse(ability);
        guest_thiscall(THOUGHTS_STEP_VA, ability, 1, &message->name);
        return;
    case MESSAGE_INPUT:
        thought_input(ability, message);
        return;
    case MESSAGE_UPDATE:
    case MESSAGE_ANIMATE:
        thought_objects_hear(ability, message_va);
        return;
    default:
        return;
    }
}

static bool ability_is_in_use(uint32_t ability) { return GUEST(const Ability, ability)->targeting != 0; }
static void locked_message_pass_on(uint32_t ability, uint32_t message_va)
{
    guest_thiscall(LOCKED_MESSAGE_VA, ability, 1, &message_va);
}

static void later_scan_message(uint32_t ability, uint32_t message_va)
{
    if (ability_is_in_use(ability))
        later_scan_hear(ability, message_va);
    locked_message_pass_on(ability, message_va);
}

static void beam_ability_message(uint32_t ability, uint32_t message_va)
{
    if (ability_is_in_use(ability))
        beam_ability_hear(ability, message_va);
    locked_message_pass_on(ability, message_va);
}

static void thought_ability_message(uint32_t ability, uint32_t message_va)
{
    if (ability_is_in_use(ability))
        thought_ability_hear(ability, message_va);
    locked_message_pass_on(ability, message_va);
}

/* all three: thiscall (message), ret 4; two saved registers, or four; message handlers, no result. What the states do is
 * not bounded: powers_writes_decline. */
void powers_glue_later_scan_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 8u;
    later_scan_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

void powers_glue_beam_ability_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 0x10u;
    beam_ability_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

void powers_glue_thought_ability_message(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 0x10u;
    thought_ability_message(g_ecx, message);
    g_esp = entry;
    guest_return(4);
}

/* 0x0009F850: the idle state of such a part (the table at 0x0024A730 names it 0x10): entering it shows the configuration's
 * clip and starts the effect "<name>_idle_activate" on the character, each step gives that effect a value, and leaving it
 * starts "<name>_idle_deactivate". Without a configured name there are no effects; without a configuration the entering
 * reads address 0x19C (kept). */
#define ACTION_NAME_CRC_VA      0x000D54A0u  /* registers (text, the hash so far) -> the hash */
#define ACTION_EFFECT_VALUE_VA  0x0010BDB0u  /* thiscall on the character's effects (effect, value); not readable yet */
#define TEXT_IDLE_ACTIVATE_VA   0x0022F874u
#define TEXT_IDLE_DEACTIVATE_VA 0x0022F860u
typedef struct { uint8_t unknown_0x000[0x19C]; uint32_t idle_clip; uint8_t unknown_0x1A0[0x30]; uint32_t name; } ActionConfig;  /* +0x1D0 a hash */
_Static_assert(offsetof(ActionConfig, idle_clip) == 0x19C && offsetof(ActionConfig, name) == 0x1D0, "ActionConfig layout");
typedef struct { uint8_t unknown_0x00[0x10]; uint32_t config; uint8_t unknown_0x14[8]; uint32_t effect_value; } ActionIdle;     /* an ActionPlayer */
_Static_assert(offsetof(ActionIdle, config) == 0x10 && offsetof(ActionIdle, effect_value) == 0x1C, "ActionIdle layout");
typedef struct { uint8_t unknown_0x00[0x2C]; uint8_t effects[4]; } ActionCharacter;          /* +0x2C  where they start */
_Static_assert(offsetof(ActionCharacter, effects) == 0x2C, "ActionCharacter layout");

/* false without a name */
static bool action_effect_name(const ActionIdle *part, uint32_t ending_va, uint32_t *effect)
{
    if (!part->config || !GUEST(const ActionConfig, part->config)->name)
        return false;
    *effect = guest_call(ACTION_NAME_CRC_VA, ending_va, GUEST(const ActionConfig, part->config)->name, 0, NULL);
    return true;
}

static void action_effect_start(uint32_t part_va, uint32_t ending_va)
{
    uint32_t effect;
    if (!action_effect_name(GUEST(const ActionIdle, part_va), ending_va, &effect))
        return;
    const uint32_t character = GUEST(const ActionPlayer, part_va)->character, start[6] = { effect, 0, 0, 0, 1, 0 };
    guest_thiscall(GUEST(const LockTargetVtable, GUEST_U32(character))->start_effect, character, 6, start);
}

static void action_state_idle(uint32_t part_va, uint32_t message)
{
    ActionPlayer *player = GUEST(ActionPlayer, part_va);
    const ActionIdle *part = GUEST(const ActionIdle, part_va);
    uint32_t effect;
    if (message == MSG_EXIT) {
        action_effect_start(part_va, TEXT_IDLE_DEACTIVATE_VA);
    } else if (message == MSG_ENTER) {
        action_clip_start(player, GUEST(const ActionConfig, part->config)->idle_clip);
        action_effect_start(part_va, TEXT_IDLE_ACTIVATE_VA);
    } else if (message == MSG_UPDATE && action_effect_name(part, TEXT_IDLE_ACTIVATE_VA, &effect)) {
        const uint32_t give[2] = { effect, part->effect_value };
        guest_thiscall(ACTION_EFFECT_VALUE_VA, player->character + (uint32_t)offsetof(ActionCharacter, effects), 2, give);
    }
}

/* thiscall (message, argument); ret 8; one saved register; the machine reads no result: powers_writes_decline */
void powers_glue_action_state_idle(void)
{
    const uint32_t entry = g_esp, message = guest_arg(0);
    g_esp = entry - 4u;
    action_state_idle(g_ecx, message);
    g_esp = entry;
    guest_return(8);
}
