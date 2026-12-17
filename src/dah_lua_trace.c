/*
 * Debug only: a trace of every engine binding the game's scripts call.
 *
 * The recompiled side of verification 4 of docs/lua-engine-plan.md: the same
 * mission run in the game and in the headless engine (web/headless), and the two
 * binding-call sequences compared (tools/lua_trace_compare.py). Off unless
 * DAH_LUA_TRACE is set; with it unset the cost is one getenv, on the first call to
 * any of the three routines below.
 *
 *   DAH_LUA_TRACE=<file>     one line per event:
 *       C <frame> <func> <sel> <nargs>   a call into a C function from Lua
 *       G <frame>                       a group switch starts (0x0DC160)
 *       E <frame> <ret> <nargs> <what>   the engine calls a function (0x139210,
 *                                        its lua_call wrapper; 31 call sites)
 *     <ret> is the return address into the calling site, then the two above it
 *     (the caller's own stack words at +4 and +8 are not return addresses in
 *     general: read them with the disassembly). <what> is "L <source> <line>" for
 *     a Lua function (Proto: lineDefined +0x3C, source +0x40, a TString with its
 *     text at +0x14), "C 0x<f>" for a C function, else "T<ttype>".
 *       R <frame> <loop>                 after each G: the route's clock (title
 *                                        loops since the first pad poll,
 *                                        dah_route_loop(); -1 before it)
 *       A <frame> <i> s|n <value>      after a C line: its argument i (first three),
 *                                        when a string or a number
 *       P <frame> <x> <y> <z>            what player.GetPos returned
 *       U <frame> <ret> <object> <name> <active> <type> <port> <button> <handled>
 *                                        a GUI input object given an event
 *                                        (0x0FDFD0, thiscall, the event the first
 *                                        arg: +4 type, +8 handled, +0xC port,
 *                                        +0x10 button); name at object +0x0C,
 *                                        active +0x04. <handled> is after the call
 *       I <frame> <ret> <object> <oname> <name>  a GUI input object's function run
 *                                        by name (0x0FD8F0; oname at +0x0C)
 *       O <frame> <ret> <object> <name>  the engine runs a script object's function
 *                                        by name (0x6DD60 mission objects, 0xF8E50
 *                                        GUI objects; thiscall, name the first arg)
 *     <frame> counts the engine's per-frame routine (0x0DB450); <func> is the C
 *     function's address; <sel> its selector, the closure's last upvalue when that
 *     is userdata (a CRC for the dispatchers, docs/lua-api.md), else "-"; <nargs>
 *     the arguments the script passed.
 *
 * Every call into C from Lua goes through callCclosure (ldo.c, 0x192850): L in
 * esi, the closure in ebx, the call's base in eax. Before the original copies
 * the upvalues and calls f(L), this reads what it needs from the same registers.
 * Closure (Lua 4.0, as laid out here): f.c +0x00, nupvalues (short) +0x0E,
 * upvalue[] +0x10, 8-byte TObjects {ttype, value}. A userdata value is a TString
 * whose u.d.value is at +4. L->top is at +0.
 */
#include <stdio.h>
#include <stdlib.h>

#include "readable/readable.h"

void sub_00192850(void);   /* callCclosure */
void sub_000DB450(void);   /* per-frame script work */
void sub_000DC160(void);   /* group switch */
void sub_00139210(void);
void sub_0006DD60(void);
void sub_000F8E50(void);
void sub_000FDFD0(void);
void sub_000FD8F0(void);   /* the engine's lua_call(L, nargs) wrapper (thiscall) */

#define LUA_TUSERDATA 0

static int s_state;        /* 0 unknown, 1 on, 2 off */
static FILE *s_out;
static unsigned long s_frame;

int dah_lua_trace_armed(void)
{
    if (!s_state) {
        const char *p = getenv("DAH_LUA_TRACE");
        s_state = 2;
        if (p && *p) {
            s_out = fopen(p, "w");
            if (s_out) {
                setvbuf(s_out, NULL, _IOFBF, 1 << 20);
                s_state = 1;
            } else {
                perror(p);
            }
        }
    }
    return s_state == 1;
}

void dah_lua_trace_ccall(void)
{
    uint32_t L = g_esi, cl = g_ebx, base = g_eax;
    uint32_t f = GUEST_U32(cl);
    int nup = *GUEST(volatile int16_t, cl + 0x0E);
    uint32_t top = GUEST_U32(L);
    long nargs = ((long)top - (long)base) / 8;
    uint32_t sel = 0;

    if (nup > 0) {
        uint32_t uv = cl + 0x10 + 8u * (uint32_t)(nup - 1);
        if (GUEST_U32(uv) == LUA_TUSERDATA) {
            sel = GUEST_U32(GUEST_U32(uv + 4) + 4);
            fprintf(s_out, "C %lu 0x%06X 0x%08X %ld\n", s_frame, f, sel, nargs);
        }
        else
            fprintf(s_out, "C %lu 0x%06X - %ld\n", s_frame, f, nargs);
    } else {
        fprintf(s_out, "C %lu 0x%06X - %ld\n", s_frame, f, nargs);
    }
    /* A: the call's first arguments as the script passed them, strings and numbers
     * (Lua 4.0 TObject {ttype, value}: LUA_TNUMBER 2 a float, LUA_TSTRING 3 a
     * TString with its text at +0x14); other types are left out. Which names a
     * script hands progress.Add* is only knowable here: many are concatenated. */
    for (long i = 0; i < nargs && i < 3; i++) {
        uint32_t o = base + 8u * (uint32_t)i, tt = GUEST_U32(o);
        if (tt == 3)
            fprintf(s_out, "A %lu %ld s %.120s\n", s_frame, i,
                    (const char *)GUEST(char, GUEST_U32(o + 4) + 0x14));
        else if (tt == 2)
            fprintf(s_out, "A %lu %ld n %.6g\n", s_frame, i, *GUEST(volatile float, o + 4));
    }
    sub_00192850();
    /* player.GetPos (0x083A50, selector 0x81F68F5F): its three results, still on
     * top of the stack as Lua 4.0 TObjects {ttype, float}; LUA_TNUMBER is 2 */
    if (f == 0x083A50u && sel == 0x81F68F5Fu) {
        uint32_t t = GUEST_U32(L) - 24;
        if (GUEST_U32(t) == 2 && GUEST_U32(t + 8) == 2 && GUEST_U32(t + 16) == 2)
            fprintf(s_out, "P %lu %.4f %.4f %.4f\n", s_frame, *GUEST(volatile float, t + 4),
                    *GUEST(volatile float, t + 12), *GUEST(volatile float, t + 20));
    }
}

void dah_lua_trace_call(void)
{
    uint32_t L = g_ecx, sp = g_esp;
    int32_t nargs = (int32_t)GUEST_U32(sp + 4);
    uint32_t fo = GUEST_U32(L) - 8u * (uint32_t)(nargs + 1);
    uint32_t tt = GUEST_U32(fo), cl = GUEST_U32(fo + 4);

    fprintf(s_out, "E %lu 0x%06X %d ", s_frame, GUEST_U32(sp), nargs);
    if (tt == 5 && cl) {                        /* LUA_TFUNCTION */
        if (*GUEST(volatile int16_t, cl + 0x0C)) {
            fprintf(s_out, "C 0x%06X\n", GUEST_U32(cl));
        } else {
            uint32_t pr = GUEST_U32(cl), src = pr ? GUEST_U32(pr + 0x40) : 0;
            const char *t = src ? (const char *)GUEST(char, src + 0x14) : "?";
            fprintf(s_out, "L %.200s %d\n", t, pr ? (int)GUEST_U32(pr + 0x3C) : -1);
        }
    } else {
        fprintf(s_out, "T%u\n", tt);
    }
    sub_00139210();
}

static void named_call(void (*orig)(void))
{
    uint32_t n = GUEST_U32(g_esp + 4);
    fprintf(s_out, "O %lu 0x%06X %08X %.80s\n", s_frame, GUEST_U32(g_esp), g_ecx,
            n ? (const char *)GUEST(char, n) : "?");
    orig();
}
void dah_lua_trace_guievent(void)
{
    uint32_t o = g_ecx, e = GUEST_U32(g_esp + 4), ret = GUEST_U32(g_esp);
    unsigned long fr = s_frame;
    char name[33];
    uint32_t i;
    for (i = 0; i < 32; i++) {
        name[i] = *GUEST(volatile char, o + 0x0C + i);
        if (!name[i]) break;
    }
    name[i < 32 ? i : 32] = 0;
    uint32_t act = *GUEST(volatile uint8_t, o + 4), ty = GUEST_U32(e + 4);
    uint32_t port = GUEST_U32(e + 0x0C), btn = GUEST_U32(e + 0x10);
    sub_000FDFD0();
    fprintf(s_out, "U %lu 0x%06X %08X %s %u %u %u %u %u\n", fr, ret, o, name[0] ? name : "-",
            act, ty, port, btn, (unsigned)*GUEST(volatile uint8_t, e + 8));
}

void dah_lua_trace_inputcall(void)
{
    uint32_t o = g_ecx, n = GUEST_U32(g_esp + 4);
    fprintf(s_out, "I %lu 0x%06X %08X %.32s %.80s\n", s_frame, GUEST_U32(g_esp), o,
            (const char *)GUEST(char, o + 0x0C), n ? (const char *)GUEST(char, n) : "?");
    sub_000FD8F0();
}

void dah_lua_trace_objcall(void) { named_call(sub_0006DD60); }
void dah_lua_trace_guicall(void) { named_call(sub_000F8E50); }

void dah_lua_trace_frame(void)
{
    s_frame++;
    sub_000DB450();
}

long dah_route_loop(void);   /* src/dah_route.c */

void dah_lua_trace_group(void)
{
    fprintf(s_out, "G %lu\nR %lu %ld\n", s_frame, s_frame, dah_route_loop());
    fflush(s_out);
    sub_000DC160();
}
