/*
 * Debug only: run a Lua chunk in the game's own script state at a route loop.
 *
 *   DAH_LUA_EVAL=<loop>:<file>[;<loop>:<file>...]
 *
 * Mission scripts gate most of the gameplay (which weapon Crypto holds, which
 * abilities work, which stage a mission is at), so a verification route that
 * needs the zap gun or PK on a fresh save would otherwise have to play the
 * tutorials blind. With this set, each chunk runs once, at the first engine
 * frame whose route clock (dah_route_loop(), title loops since the first pad
 * poll) has reached <loop>: the same calls a mission script would make, in the
 * same state. Off unless DAH_LUA_EVAL is set; the cost is then one getenv.
 *
 * The state: every call from Lua into the engine goes through callCclosure
 * (0x192850) with L in esi. The engine keeps several states (five by the time
 * the farm is up: the front end's, the GUI's, the level's...); the chunk runs
 * in the newest one seen, which after a level load is the level's, where the
 * mission scripts run. The
 * moment: the engine's per-frame script routine (0x0DB450), before it runs,
 * which is outside any Lua call. The chunk goes through the recompiled
 * lua_dobuffer (0x192B10) and the stack is put back to where it was.
 *
 * A chunk can report back: a string or number it leaves in the global OUT is
 * printed to the log after it runs ("[LUA-EVAL] OUT ...").
 *
 * Not for verification runs of routines the chunk itself changes: it is input,
 * like DAH_ROUTE, and the log says what ran and with what status.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "readable/readable.h"

uint32_t xbox_HeapAlloc(uint32_t size, uint32_t alignment);
long dah_route_loop(void);
void sub_00192850(void);                /* callCclosure */
void sub_000DB450(void);                /* per-frame script work */
/* DAH_LUA_TRACE hooks the same two routines (src/recomp_manual.c gives them to this
 * file first): with both set, these hooks run the trace's, which run the originals. */
int dah_lua_trace_armed(void);
void dah_lua_trace_ccall(void);
void dah_lua_trace_frame(void);

#define LUA_DOBUFFER_VA 0x00192B10u     /* (L, buff: edx, [size, name]) -> status */
#define LUA_GETTOP_VA   0x00190AD0u     /* (L) -> n */
#define LUA_SETTOP_VA   0x00190AE0u     /* (L, idx: edx) */
#define LUA_GETGLOBAL_VA 0x00191020u    /* (L, name: edx) */
#define LUA_TYPE_VA     0x00190BD0u     /* (L, idx: edx) -> type */
#define LUA_TOSTRING_VA 0x00190DC0u     /* (L, idx: edx) -> const char* */
#define LUA_STRLEN_VA   0x00190E00u     /* (L, idx: edx) -> size_t */
#define SCRATCH_SIZE    (256u << 10)
#define MAX_EVALS       32

typedef struct { long loop; char path[512]; int done; } Eval;

static int s_armed = -1;
static Eval s_eval[MAX_EVALS];
static int s_count;
static uint32_t s_L, s_scratch;

int dah_lua_eval_armed(void)
{
    const char *spec;
    if (s_armed >= 0)
        return s_armed;
    spec = getenv("DAH_LUA_EVAL");
    s_armed = spec != NULL && *spec;
    while (s_armed && *spec && s_count < MAX_EVALS) {
        char *colon;
        const char *end = strchr(spec, ';');
        size_t n = end ? (size_t)(end - spec) : strlen(spec);
        Eval *e = &s_eval[s_count];
        e->loop = strtol(spec, &colon, 10);
        if (*colon == ':' && (size_t)(colon + 1 - spec) < n) {
            size_t pn = n - (size_t)(colon + 1 - spec);
            if (pn >= sizeof e->path) pn = sizeof e->path - 1;
            memcpy(e->path, colon + 1, pn);
            e->path[pn] = 0;
            s_count++;
        } else {
            fprintf(stderr, "[LUA-EVAL] bad entry in DAH_LUA_EVAL: %.*s\n", (int)n, spec);
        }
        spec += n + (end ? 1 : 0);
    }
    fprintf(stderr, "[LUA-EVAL] %d chunk(s) scheduled\n", s_count);
    return s_armed;
}

/* Stands in for callCclosure: note the state, then the original. */
void dah_lua_eval_ccall(void)
{
    static uint32_t seen[8];
    static int nseen;
    int k;
    for (k = 0; k < nseen && seen[k] != g_esi; k++) {}
    if (k == nseen && nseen < 8) {
        seen[nseen++] = g_esi;
        fprintf(stderr, "[LUA-EVAL] state 0x%08X seen (loop %ld)\n", g_esi, dah_route_loop());
        s_L = g_esi;         /* the newest state: the level's, once one is loaded */
    }
    if (dah_lua_trace_armed()) dah_lua_trace_ccall(); else sub_00192850();
}

static int run_chunk(const Eval *e)
{
    FILE *f = fopen(e->path, "rb");
    long sz;
    uint32_t args[2], top;
    int st;
    char name[64];
    if (!f) { fprintf(stderr, "[LUA-EVAL] cannot open %s\n", e->path); return -1; }
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    if (sz <= 0 || (uint32_t)sz + 512 > SCRATCH_SIZE) { fclose(f); return -1; }
    if (fread(GUEST(char, s_scratch + 256), 1, (size_t)sz, f) != (size_t)sz) { fclose(f); return -1; }
    fclose(f);
    GUEST(char, s_scratch + 256)[sz] = 0;
    snprintf(name, sizeof name, "=dah_lua_eval");
    memcpy(GUEST(char, s_scratch), name, strlen(name) + 1);
    top = guest_call(LUA_GETTOP_VA, s_L, 0, 0, NULL);
    args[0] = (uint32_t)sz;
    args[1] = s_scratch;
    st = (int)guest_call(LUA_DOBUFFER_VA, s_L, s_scratch + 256, 2, args);
    guest_call(LUA_SETTOP_VA, s_L, top, 0, NULL);
    /* A chunk can report: a string or number left in the global OUT is printed. */
    memcpy(GUEST(char, s_scratch), "OUT", 4);
    guest_call(LUA_GETGLOBAL_VA, s_L, s_scratch, 0, NULL);
    {
        uint32_t t = guest_call(LUA_TYPE_VA, s_L, (uint32_t)-1, 0, NULL);
        if (t == 3 || t == 2) {          /* LUA_TSTRING, LUA_TNUMBER */
            uint32_t str = guest_call(LUA_TOSTRING_VA, s_L, (uint32_t)-1, 0, NULL);
            uint32_t len = guest_call(LUA_STRLEN_VA, s_L, (uint32_t)-1, 0, NULL);
            if (str && len < 4096)
                fprintf(stderr, "[LUA-EVAL] OUT %.*s\n", (int)len, GUEST(char, str));
        }
    }
    guest_call(LUA_SETTOP_VA, s_L, top, 0, NULL);
    return st;
}

/* Stands in for the per-frame script routine: due chunks first, then the
 * original with the registers it was entered with. */
void dah_lua_eval_frame(void)
{
    long now = dah_route_loop();
    if (s_L && now >= 0) {
        for (int i = 0; i < s_count; i++) {
            Eval *e = &s_eval[i];
            if (e->done || now < e->loop)
                continue;
            e->done = 1;
            if (!s_scratch)
                s_scratch = xbox_HeapAlloc(SCRATCH_SIZE, 16);
            if (!s_scratch) { fprintf(stderr, "[LUA-EVAL] no guest scratch\n"); continue; }
            {
                uint32_t eax = g_eax, ecx = g_ecx, edx = g_edx, ebx = g_ebx, esi = g_esi,
                         edi = g_edi, ebp = g_ebp, esp = g_esp, seh = g_seh_ebp;
                int st = run_chunk(e);
                g_eax = eax; g_ecx = ecx; g_edx = edx; g_ebx = ebx; g_esi = esi;
                g_edi = edi; g_ebp = ebp; g_esp = esp; g_seh_ebp = seh;
                fprintf(stderr, "[LUA-EVAL] loop %ld: %s status=%d\n", now, e->path, st);
            }
        }
    }
    if (dah_lua_trace_armed()) dah_lua_trace_frame(); else sub_000DB450();
}
