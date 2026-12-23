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
