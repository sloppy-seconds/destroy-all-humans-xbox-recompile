/*
 * The abilities that own the target lock (docs/targeting-plan.md, step 8): the
 * lock (LT; vtable 0x0022F478) and the mind scan (LT+A; vtable 0x0022F9E0), on a
 * shared ability base, and the state machine every such object runs.
 *
 * An ability's fields used here:
 *   +0x10 its config (a type record)    +0x20 the character
 *   +0x34 targeting (it began)          +0x35 / +0x36 may begin / ask vtable +0x50
 *   +0x37 cleared on begin and end      +0x38 the target's handle (-1 none)
 *   +0x50 the state machine (the lock's; the scan's is at +0xC8)
 *   the scan: +0x50 its parent (the lock), +0xB8 the pulse countdown, +0xC0 the
 *   counter the pulses wear down
 *
 * The state machine { states, count, previous, current, pending, held }: each state
 * a 16-byte record { crc, -, handler, this-adjust }. A request (0x0004F6B0) makes a
 * state pending; a tick (0x000991A0) leaves the current one (message 0x37EC8C25,
 * unless held), enters the pending one (0x9E7EDF34), and, if nothing became
 * pending meanwhile, updates the current one (0xBDF7C019 with dt).
 *
 * Checked: 0x0004F6B0 in the shadow harness; the rest act on other objects, so
 * they run on (DAH_READABLE=on) and DAH_POWERS_LOG prints every state change in
 * the probe's format, to be compared line by line with the original's.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "readable.h"

#define MSG_EXIT    0x37EC8C25u
#define MSG_ENTER   0x9E7EDF34u
#define MSG_UPDATE  0xBDF7C019u
#define ST_IDLE     0xD08C8E0Bu
#define ST_ACTIVE   0x12067E39u
#define CLOCK_PTR_VA 0x00286768u
#define SET_MODE_VA  0x0009FFF0u
#define HANDLE_GET_VA 0x00109F70u    /* handle -> object, or 0 */
#define HANDLE_DROP_VA 0x00109FA0u
#define F_TINY_VA    0x0022F9A8u     /* 1e-4 */
#define F_TINY2_VA   0x0022F31Cu     /* 1e-4 */
#define F_ONE_VA     0x00225C28u
#define F_ZERO_VA    0x00225C20u
#define F_GROUNDED_VA 0x00225C40u    /* 0.3 */

static float gf(uint32_t va) { return *GUEST(float, va); }
static uint8_t gb(uint32_t va) { return *GUEST(uint8_t, va); }
static uint32_t vcall(uint32_t obj, uint32_t slot, unsigned n, const uint32_t *args)
{
    return guest_call(GUEST_U32(GUEST_U32(obj) + slot), obj, g_edx, n, args);
}
static uint32_t f2u(float f) { uint32_t u; memcpy(&u, &f, 4); return u; }
long dah_route_loop(void);

/* calls per routine, printed at exit under DAH_POWERS_LOG (on mode has no summary) */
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
static void count(int k)
{
    static int on = -1;
    static long last;
    long loop;
    if (on < 0) on = getenv("DAH_POWERS_LOG") != NULL;
    s_calls[k]++;
    if (on && (loop = dah_route_loop()) / 100 != last / 100) {   /* the run ends by a kill */
        last = loop;
        counts_print();
    }
}

/* ---- the state machine ---- */

/* 0x0004F6B0: make the state `crc` pending; false when the machine has none.
 * eax as the original leaves it: the record's address with al = 1, or the
 * count with al = 0. */
static uint32_t state_request(uint32_t fsm, uint32_t crc)
{
    count(C_REQ);
    uint32_t states = GUEST_U32(fsm), count = GUEST_U32(fsm + 4u), i;
    for (i = 0; i < count; i++)
        if (GUEST_U32(states + 16u * i) == crc) {
            uint32_t rec = states + 16u * i;
            GUEST_U32(fsm + 0x10u) = rec;
            return (rec & ~0xFFu) | 1u;
        }
    return i & ~0xFFu;
}

static uint32_t state_crc(uint32_t rec) { return rec ? GUEST_U32(rec) : 0; }

static void state_send(uint32_t rec, uint32_t owner, uint32_t msg, uint32_t arg)
{
    uint32_t args[2] = { msg, arg };
    guest_call(GUEST_U32(rec + 8u), GUEST_U32(rec + 0xCu) + owner, g_edx, 2, args);
}

static int s_log = -1, s_orig = -1;
void sub_000991A0(void);

/* DAH_POWERS_LOG: one line per state change, in the probe's format */
static void state_log(uint32_t fsm, uint32_t owner, uint32_t dt_bits, uint32_t ret)
{
    float dt;
    if (s_log < 0) s_log = getenv("DAH_POWERS_LOG") != NULL;
    if (!s_log || !GUEST_U32(fsm + 0x10u)) return;
    memcpy(&dt, &dt_bits, 4);
    fprintf(stderr, "[ZP] L%ld state abil=%08X vt=%08X %08X -> %08X flag=%u dt=%.4f from=%08X\n",
            dah_route_loop(), owner, GUEST_U32(owner), state_crc(GUEST_U32(fsm + 0xCu)),
            state_crc(GUEST_U32(fsm + 0x10u)), gb(fsm + 0x14u), (double)dt, ret);
}

/* 0x000991A0 */
static void state_tick(uint32_t fsm, uint32_t owner, uint32_t dt_bits, uint32_t ret)
{
    count(C_TICK);
    if (GUEST_U32(fsm + 0x10u)) {
        uint32_t cur = GUEST_U32(fsm + 0xCu), next = GUEST_U32(fsm + 0x10u);
        state_log(fsm, owner, dt_bits, ret);
        if (cur && !gb(fsm + 0x14u))
            state_send(cur, owner, MSG_EXIT, 0);
        GUEST_U32(fsm + 8u) = GUEST_U32(fsm + 0xCu);
        GUEST_U32(fsm + 0xCu) = next;
        *GUEST(uint8_t, fsm + 0x14u) = 0;
        GUEST_U32(fsm + 0x10u) = 0;
        state_send(next, owner, MSG_ENTER, 0);
        if (GUEST_U32(fsm + 0x10u))
            return;                           /* entering asked for another state */
    }
    state_send(GUEST_U32(fsm + 0xCu), owner, MSG_UPDATE, dt_bits);
}

/* go to `crc` now, unless the machine is in it already (the pattern every caller uses) */
static void state_change(uint32_t fsm, uint32_t owner, uint32_t crc)
{
    if (guest_call(0x0004F6B0u, fsm, g_edx, 1, &crc) & 0xFFu) {
        uint32_t args[2] = { owner, 0 };
        guest_call(0x000991A0u, fsm, g_edx, 2, args);
    }
}

static void state_go(uint32_t fsm, uint32_t owner, uint32_t crc)
{
    uint32_t cur = GUEST_U32(fsm + 0xCu);
    if (cur && GUEST_U32(cur) == crc)
        return;
    state_change(fsm, owner, crc);
}

/* ---- targeting: begin and end ---- */

static uint32_t component_of(uint32_t abil) { return GUEST_U32(GUEST_U32(abil + 0x20u) + 0x138u); }

static void set_mode(uint32_t comp, uint32_t mode)
{
    guest_call(SET_MODE_VA, comp, g_edx, 1, &mode);
}

/* 0x00097C90: begin targeting. Needs +0x35 (and, with +0x36, vtable +0x50 to
 * agree). Sets +0x34 when the config allows it with the camera as it is (+0xC5
 * with the camera's +0x80 set, else +0xC8), asks the component for mode 1 (config
 * +0xB9) or 2 (+0xBA), and tells the character (vtable +0x130, 1). */
static bool begin_target(uint32_t abil)
{
    count(C_BEGIN);
    uint32_t chr, cfg;
    *GUEST(uint8_t, abil + 0x37u) = 0;
    if (!gb(abil + 0x35u))
        return false;
    if (gb(abil + 0x36u) && !(vcall(abil, 0x50, 0, NULL) & 0xFFu))
        return false;
    chr = GUEST_U32(abil + 0x20u);
    cfg = GUEST_U32(abil + 0x10u);
    if (gb(GUEST_U32(chr + 0x134u) + 0x80u) ? gb(cfg + 0xC5u) : gb(cfg + 0xC8u))
        *GUEST(uint8_t, abil + 0x34u) = 1;
    if (gb(cfg + 0xB9u)) set_mode(GUEST_U32(chr + 0x138u), 1);
    else if (gb(cfg + 0xBAu)) set_mode(GUEST_U32(chr + 0x138u), 2);
    {
        uint32_t one = 1;
        vcall(chr, 0x130, 1, &one);
    }
    return gb(abil + 0x34u) != 0;
}

/* 0x00098050: end targeting (when it began, or `force`): the component drops a
 * lock this ability owns (unless a request holds it), the character is told
 * (vtable +0x130, 0), and the target's handle is let go. */
static void end_target(uint32_t abil, uint8_t force)
{
    count(C_END);
    uint32_t comp, h;
    bool began = gb(abil + 0x34u) != 0;
    *GUEST(uint8_t, abil + 0x37u) = 0;
    if (!began && !force)
        return;
    *GUEST(uint8_t, abil + 0x34u) = 0;
    comp = component_of(abil);
    if (GUEST_U32(comp + 0x58u) == abil) {
        uint32_t zero = 0;
        if (GUEST_U32(comp + 0x1BCu) && !gb(comp + 0x1C0u))
            set_mode(comp, 0);
        vcall(GUEST_U32(abil + 0x20u), 0x130, 1, &zero);
    }
    h = GUEST_U32(abil + 0x38u);
    if (h != 0xFFFFFFFFu) {
        uint32_t o = guest_call(HANDLE_GET_VA, abil + 0x38u, g_edx, 0, NULL);
        if (o) {
            uint32_t a = abil + 0x1Cu;
            guest_call(HANDLE_DROP_VA, o, g_edx, 1, &a);
        }
    }
    GUEST_U32(abil + 0x38u) = 0xFFFFFFFFu;
}

/* 0x00097D70: a lock this ability owns is dropped, unless a request holds it */
static void drop_lock(uint32_t abil)
{
    count(C_DROP);
    uint32_t comp = component_of(abil);
    if (GUEST_U32(comp + 0x58u) == abil && GUEST_U32(comp + 0x1BCu) && !gb(comp + 0x1C0u))
        set_mode(comp, 0);
}

/* ---- the lock (LT) ---- */

/* 0x0009A6C0 (vtable +0x5C): try to begin. Only with the body near the ground
 * (its height over it, [char+0x130]+0x20, at most 0.3): then begin targeting,
 * clear the four slots' flags and go active; otherwise go idle. */
static bool lock_try_begin(uint32_t abil)
{
    count(C_LBEGIN);
    uint32_t body = GUEST_U32(GUEST_U32(abil + 0x20u) + 0x130u);
    if (gf(body + 0x20u) > gf(F_GROUNDED_VA)) {
        state_go(abil + 0x50u, abil, ST_IDLE);
        return false;
    }
    begin_target(abil);
    if (s_log < 0) s_log = getenv("DAH_POWERS_LOG") != NULL;
    if (s_log > 0) {                          /* once: the abilities in the lock's four slots */
        static int shown;
        if (!shown++)
            for (int i = 0; i < 4; i++) {
                uint32_t sl = GUEST_U32(abil + 0x68u + 12u * i);
                fprintf(stderr, "[POWERS] lock slot %d: ability %08X vtable %08X enabled %u\n", i, sl,
                        sl ? GUEST_U32(sl) : 0, gb(abil + 0x6Cu + 12u * i));
            }
    }
    for (int i = 0; i < 4; i++)
        *GUEST(uint8_t, abil + 0x6Cu + 12u * i) = 0;
    state_go(abil + 0x50u, abil, ST_ACTIVE);
    return true;
}

/* 0x0009A760 (vtable +0x60): end. Not targeting and not forced: the slots'
 * abilities end (their vtable +0x60, 0) and targeting ends; otherwise go idle
 * and end targeting. */
static void lock_end(uint32_t abil, uint8_t force)
{
    count(C_LEND);
    if (!gb(abil + 0x34u) && !force) {
        for (int i = 0; i < 4; i++) {
            uint32_t s = GUEST_U32(abil + 0x68u + 12u * i), zero = 0;
            if (s) vcall(s, 0x60, 1, &zero);
        }
        end_target(abil, force);
        return;
    }
    state_go(abil + 0x50u, abil, ST_IDLE);
    end_target(abil, force);
}

/* ---- the scan (LT+A) ---- */

#define SCAN_FSM 0xC8u

/* 0x000A19F0 (vtable +0xA0): go to state `crc` (again, when `force`) */
static void scan_goto(uint32_t abil, uint32_t crc, uint8_t force)
{
    count(C_GOTO);
    uint32_t fsm = abil + SCAN_FSM, cur = GUEST_U32(fsm + 0xCu);
    if (!force && cur && GUEST_U32(cur) == crc)
        return;
    state_change(fsm, abil, crc);
}

/* 0x00099120 (vtable +0xAC): a pulse finished: the counter goes down by config
 * +0x1E0; at (or below) 1e-4 the read begins */
static void scan_counter(uint32_t abil)
{
    count(C_COUNTER);
    float c = gf(abil + 0xC0u);
    if (c > gf(F_ZERO_VA)) {
        c = c - gf(GUEST_U32(abil + 0x10u) + 0x1E0u);
        *GUEST(float, abil + 0xC0u) = c;
        static int brk = -1;
        if (brk < 0) brk = getenv("DAH_POWERS_BREAK") != NULL;
        if (brk) c = 1.0f;     /* negative control: never reaches 0 */
        if (c <= gf(F_TINY2_VA)) {             /* test ah,0x41 / jp: at or below, not NaN */
            uint32_t args[2] = { 0xF159A33Fu, 0 };
            vcall(abil, 0xA0, 2, args);
        }
    }
}

/* 0x00098FA0: the scan is over: the target hears it (vtable +0x9C), the
 * character is told (0x0007F040), targeting ends, and when the scan owned the
 * component the lock owns it again and, if it still wants to (+0x9C), begins */
static void scan_finish(uint32_t abil, uint8_t force)
{
    count(C_FINISH);
    uint32_t chr, comp, owner;
    if (!gb(abil + 0x34u) && !force)
        return;
    if (GUEST_U32(abil + 0x38u) != 0xFFFFFFFFu) {
        uint32_t o = guest_call(HANDLE_GET_VA, abil + 0x38u, g_edx, 0, NULL);
        uint32_t kind = 0x883240FCu;
        if (o && (vcall(o, 0x1C, 1, &kind) & 0xFFu)) {
            uint32_t args[2] = { o, 0 };
            vcall(abil, 0x9C, 2, args);
            GUEST_U32(abil + 0x54u) = 0;
        }
    }
    chr = GUEST_U32(abil + 0x20u);
    guest_call(0x0007F040u, chr, g_edx, 0, NULL);
    comp = GUEST_U32(chr + 0x138u);
    owner = GUEST_U32(comp + 0x58u);
    end_target(abil, force);
    if (owner == abil) {
        uint32_t parent = GUEST_U32(abil + 0x50u);
        guest_call(0x0009D440u, GUEST_U32(chr + 0x138u), g_edx, 1, &parent);
        if (gb(parent + 0x9Cu))
            vcall(parent, 0x5C, 0, NULL);
    }
}

/* 0x000A1A30 (vtable +0x60): end. Forced, or while idle or winding up, and only
 * while targeting: go idle, then finish. */
static void scan_end(uint32_t abil, uint8_t force)
{
    count(C_SEND);
    uint32_t st = vcall(abil, 0xA4, 0, NULL);       /* the current state's crc */
    if (!force && st != ST_IDLE && st != ST_ACTIVE)
        return;
    if (!gb(abil + 0x34u))
        return;
    state_change(abil + SCAN_FSM, abil, ST_IDLE);     /* even when idle already */
    scan_finish(abil, force);
}

/* 0x000A3C90 (vtable +0x5C): try to begin on the target (+0x38): it must be a
 * creature (kind 0x54473A6E) whose machine at +0xBC does not refuse (vtable
 * +0x48), and targeting must begin. Then wind up: the first pulse (vtable
 * +0xA8) and the pulse countdown (config +0x1E4). Otherwise end, and play the
 * config's refusal sound (+0x3C). */
static bool scan_try_begin(uint32_t abil)
{
    count(C_SBEGIN);
    uint32_t t = 0, kind = 0x54473A6Eu;
    if (GUEST_U32(abil + 0x38u) != 0xFFFFFFFFu) {
        t = guest_call(HANDLE_GET_VA, abil + 0x38u, g_edx, 0, NULL);
        if (t && !(vcall(t, 0x1C, 1, &kind) & 0xFFu)) t = 0;
    }
    if (t && !(vcall(t + 0xBCu, 0x48, 0, NULL) & 0xFFu) && begin_target(abil)) {
        state_go(abil + SCAN_FSM, abil, ST_ACTIVE);
        vcall(abil, 0xA8, 0, NULL);
        GUEST_U32(abil + 0xB8u) = GUEST_U32(GUEST_U32(abil + 0x10u) + 0x1E4u);
        return true;
    }
    {
        uint32_t one = 1, args[2];
        vcall(abil, 0x60, 1, &one);
        args[0] = GUEST_U32(GUEST_U32(abil + 0x10u) + 0x3Cu);
        args[1] = f2u(1.0f);
        guest_call(0x00107C00u, GUEST_U32(GUEST_U32(abil + 0x20u) + 0x28u), g_edx, 2, args);
    }
    return false;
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
    if (s_orig < 0) s_orig = getenv("DAH_POWERS_ORIG") != NULL;
    if (s_orig) {                     /* log only, and let the original change state */
        state_log(g_ecx, owner, dt, ret);
        sub_000991A0();
        return;
    }
    LOCALS(0x10);
    state_tick(self, owner, dt, ret);
    g_esp = E;
    guest_return(8);
}

void powers_glue_begin_target(void)
{
    LOCALS(0x10);
    bool r = begin_target(self);
    g_esp = E;
    g_eax = (g_eax & ~0xFFu) | (r ? 1u : 0u);
    guest_return(0);
}

void powers_glue_end_target(void)
{
    uint8_t force = (uint8_t)guest_arg(0);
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
    uint8_t force = (uint8_t)guest_arg(0);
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
    uint8_t force = (uint8_t)guest_arg(0);
    LOCALS(0x10);
    scan_finish(self, force);
    g_esp = E;
    guest_return(4);
}

void powers_glue_scan_end(void)
{
    uint8_t force = (uint8_t)guest_arg(0);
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
