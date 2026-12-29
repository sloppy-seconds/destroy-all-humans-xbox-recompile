/*
 * Debug only: run Lua test chunks through the recompiled Lua 4.0 VM.
 *
 * The recompiled side of the VM differential test (docs/lua-vm-validation.md,
 * part 1c). Off unless DAH_LUA_SELFTEST is set; with it unset the only cost is
 * one getenv, on the first call to lua_open.
 *
 *   DAH_LUA_SELFTEST=<dir>        test chunks: <dir>/00_prelude.lua, <dir>/99_postlude.lua
 *                                 and every other <dir>/NN_*.lua, in name order
 *   DAH_LUA_SELFTEST_OUT=<file>   where the results go (default: stdout)
 *   DAH_LUA_SELFTEST_CONTINUE=1   keep the game running afterwards (default: _exit(0))
 *
 * The first time the game calls lua_open (0x192480) the game's own call runs
 * first, unchanged, so the engine's allocator is up. Then, for each test, a new
 * state is made with the recompiled lua_open and given the libraries the game
 * opens (lua_baselibopen, lua_strlibopen, lua_mathlibopen); the prelude, the test
 * and the postlude go through the recompiled lua_dobuffer (0x192B10); the global
 * string OUT is read back with the recompiled lua_getglobal / lua_tostring /
 * lua_strlen, and the state is closed. The game's state is not touched.
 *
 * The output format is tools/lua4_native_harness/harness.c's, which does the same
 * on stock Lua 4.0, so the two can be diffed.
 *
 * Calling conventions are the executable's (MSVC LTCG): L in ecx, the next
 * argument in edx, the rest on the stack.
 */
#ifdef _WIN32
/* Directory enumeration with scandir/alphasort is POSIX-only.  This is a
 * debug hook; leave it disarmed and preserve the original lua_open if called. */
#include <stdio.h>

void sub_00192480(void);
int dah_lua_selftest_armed(void) { return 0; }
void dah_lua_selftest_open(void) { sub_00192480(); }
#else
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "readable/readable.h"

uint32_t xbox_HeapAlloc(uint32_t size, uint32_t alignment);
void sub_00192480(void);                /* the lifted lua_open */

#define LUA_OPEN_VA        0x00192480u  /* (stacksize: ecx) -> L */
#define LUA_CLOSE_VA       0x001923E0u  /* (L) */
#define LUA_BASELIBOPEN_VA 0x00195B60u  /* (L) */
#define LUA_STRLIBOPEN_VA  0x00194770u  /* (L) */
#define LUA_MATHLIBOPEN_VA 0x001932A0u  /* (L) */
#define LUA_DOBUFFER_VA    0x00192B10u  /* (L, buff: edx, [size, name]) -> status */
#define LUA_GETTOP_VA      0x00190AD0u  /* (L) -> n */
#define LUA_SETTOP_VA      0x00190AE0u  /* (L, idx: edx) */
#define LUA_GETGLOBAL_VA   0x00191020u  /* (L, name: edx) */
#define LUA_TYPE_VA        0x00190BD0u  /* (L, idx: edx) -> type */
#define LUA_TOSTRING_VA    0x00190DC0u  /* (L, idx: edx) -> const char* */
#define LUA_STRLEN_VA      0x00190E00u  /* (L, idx: edx) -> size_t */

#define SCRATCH_SIZE (1u << 20)

static int s_armed = -1;
static uint32_t s_scratch;              /* guest buffer for chunks and names */

int dah_lua_selftest_armed(void)
{
    if (s_armed < 0)
        s_armed = getenv("DAH_LUA_SELFTEST") != NULL;
    return s_armed;
}

/* Copy bytes into the guest scratch buffer at offset `at`; returns the guest VA. */
static uint32_t put(uint32_t at, const void *p, uint32_t n)
{
    memcpy(GUEST(char, s_scratch + at), p, n);
    GUEST(char, s_scratch + at)[n] = 0;
    return s_scratch + at;
}

static char *slurp(const char *path, uint32_t *n)
{
    FILE *f = fopen(path, "rb");
    char *b;
    long sz;
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    b = malloc((size_t)sz + 1);
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) {
        fclose(f);
        free(b);
        return NULL;
    }
    fclose(f);
    *n = (uint32_t)sz;
    return b;
}

/* lua_dobuffer(L, chunk, size, "=name") through the recompiled VM. */
static int dobuffer(uint32_t L, const char *dir, const char *file)
{
    char path[1024], name[256];
    uint32_t n, args[2];
    char *b;
    snprintf(path, sizeof path, "%s/%s", dir, file);
    b = slurp(path, &n);
    if (!b || n + 512 > SCRATCH_SIZE) {
        fprintf(stderr, "[lua-selftest] cannot read %s\n", path);
        free(b);
        return -1;
    }
    snprintf(name, sizeof name, "=%s", file);
    args[1] = put(0, name, (uint32_t)strlen(name));
    args[0] = n;
    put(256, b, n);
    free(b);
    return (int)guest_call(LUA_DOBUFFER_VA, L, s_scratch + 256, 2, args);
}

static int is_test(const struct dirent *e)
{
    const char *s = e->d_name;
    size_t n = strlen(s);
    return n > 7 && s[0] >= '0' && s[0] <= '9' && s[1] >= '0' && s[1] <= '9' && s[2] == '_'
        && strcmp(s + n - 4, ".lua") == 0
        && strcmp(s, "00_prelude.lua") != 0 && strcmp(s, "99_postlude.lua") != 0;
}

static void run_all(const char *dir, FILE *out)
{
    struct dirent **list;
    int k, n = scandir(dir, &list, is_test, alphasort);
    if (n < 0) {
        fprintf(stderr, "[lua-selftest] cannot list %s\n", dir);
        return;
    }
    for (k = 0; k < n; k++) {
        uint32_t L = guest_call(LUA_OPEN_VA, 0, 0, 0, NULL);
        uint32_t top, s, len;
        int st, pst;
        if (!L) {
            fprintf(stderr, "[lua-selftest] lua_open failed\n");
            break;
        }
        guest_call(LUA_BASELIBOPEN_VA, L, 0, 0, NULL);
        guest_call(LUA_STRLIBOPEN_VA, L, 0, 0, NULL);
        guest_call(LUA_MATHLIBOPEN_VA, L, 0, 0, NULL);
        dobuffer(L, dir, "00_prelude.lua");
        st = dobuffer(L, dir, list[k]->d_name);
        pst = dobuffer(L, dir, "99_postlude.lua");
        if (pst != 0)   /* e.g. 4, out of memory: OUT is then missing or stale */
            fprintf(stderr, "[lua-selftest] %s: postlude status=%d\n", list[k]->d_name, pst);
        top = guest_call(LUA_GETTOP_VA, L, 0, 0, NULL);
        guest_call(LUA_GETGLOBAL_VA, L, put(0, "OUT", 3), 0, NULL);
        fprintf(out, "== %s status=%d\n", list[k]->d_name, st);
        if (guest_call(LUA_TYPE_VA, L, (uint32_t)-1, 0, NULL) == 3) {   /* LUA_TSTRING */
            s = guest_call(LUA_TOSTRING_VA, L, (uint32_t)-1, 0, NULL);
            len = guest_call(LUA_STRLEN_VA, L, (uint32_t)-1, 0, NULL);
            fwrite(GUEST(char, s), 1, len, out);
        } else {
            fprintf(out, "(no OUT)\n");
        }
        guest_call(LUA_SETTOP_VA, L, top, 0, NULL);
        guest_call(LUA_CLOSE_VA, L, 0, 0, NULL);
        free(list[k]);
    }
    free(list);
}

/* Stands in for lua_open (0x192480) on its first call while armed. */
void dah_lua_selftest_open(void)
{
    const char *dir = getenv("DAH_LUA_SELFTEST");
    const char *outp = getenv("DAH_LUA_SELFTEST_OUT");
    uint32_t game_L, ebx = g_ebx, esi = g_esi, edi = g_edi, ebp = g_ebp, seh = g_seh_ebp;
    FILE *out = stdout;

    s_armed = 0;                         /* once; and lua_open below is the lifted one */
    sub_00192480();                      /* the game's own call, unchanged */
    game_L = g_eax;

    if (!s_scratch)
        s_scratch = xbox_HeapAlloc(SCRATCH_SIZE, 16);
    if (outp && !(out = fopen(outp, "w"))) {
        perror(outp);
        out = stdout;
    }
    fprintf(stderr, "[lua-selftest] game lua_open returned 0x%08X; x87 control word 0x%04X; "
            "running %s\n", game_L, (unsigned)g_fp_control_word, dir);
    if (s_scratch)
        run_all(dir, out);
    else
        fprintf(stderr, "[lua-selftest] no guest scratch memory\n");
    fflush(out);
    if (out != stdout)
        fclose(out);
    fprintf(stderr, "[lua-selftest] done\n");
    if (!getenv("DAH_LUA_SELFTEST_CONTINUE"))
        _exit(0);

    g_ebx = ebx; g_esi = esi; g_edi = edi; g_ebp = ebp; g_seh_ebp = seh;
    g_eax = game_L;
}
#endif
