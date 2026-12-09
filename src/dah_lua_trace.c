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

    if (nup > 0) {
        uint32_t uv = cl + 0x10 + 8u * (uint32_t)(nup - 1);
        if (GUEST_U32(uv) == LUA_TUSERDATA)
            fprintf(s_out, "C %lu 0x%06X 0x%08X %ld\n", s_frame, f,
                    GUEST_U32(GUEST_U32(uv + 4) + 4), nargs);
        else
            fprintf(s_out, "C %lu 0x%06X - %ld\n", s_frame, f, nargs);
    } else {
        fprintf(s_out, "C %lu 0x%06X - %ld\n", s_frame, f, nargs);
    }
    sub_00192850();
}

void dah_lua_trace_frame(void)
{
    s_frame++;
    sub_000DB450();
}

void dah_lua_trace_group(void)
{
    fprintf(s_out, "G %lu\n", s_frame);
    fflush(s_out);
    sub_000DC160();
}
