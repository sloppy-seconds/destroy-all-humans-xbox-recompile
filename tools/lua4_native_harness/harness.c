/*
 * Stock Lua 4.0 (LUA_NUM_TYPE=float) side of the VM differential test.
 * See docs/lua-vm-validation.md, part 1c.
 *
 *   lua4_harness PRELUDE POSTLUDE TEST...
 *
 * For each TEST: a fresh state with the libraries the game links (base, string,
 * math without random/randomseed), then lua_dobuffer on PRELUDE, TEST and
 * POSTLUDE, then the global string OUT. Output per test:
 *
 *   == <test file name> status=<lua_dobuffer result of TEST>
 *   <OUT>
 *
 * src/dah_lua_selftest.c does exactly the same through the recompiled VM.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lua.h"
#include "lualib.h"

static char *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    char *b;
    long sz;
    if (!f) { perror(path); exit(2); }
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    b = malloc((size_t)sz + 1);
    if (fread(b, 1, (size_t)sz, f) != (size_t)sz) { perror(path); exit(2); }
    fclose(f);
    b[sz] = 0;
    *n = (size_t)sz;
    return b;
}

static const char *base(const char *p)
{
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

static int run(lua_State *L, const char *path)
{
    size_t n;
    char *b = slurp(path, &n);
    char name[256];
    int st;
    snprintf(name, sizeof name, "=%s", base(path));
    st = lua_dobuffer(L, b, n, name);
    free(b);
    return st;
}

int main(int argc, char **argv)
{
    int i;
    if (argc < 4) { fprintf(stderr, "usage: %s PRELUDE POSTLUDE TEST...\n", argv[0]); return 2; }
    for (i = 3; i < argc; i++) {
        lua_State *L = lua_open(0);
        int st, top;
        lua_baselibopen(L);
        lua_strlibopen(L);
        lua_mathlibopen(L);
        lua_pushnil(L); lua_setglobal(L, "random");       /* as the game: no random */
        lua_pushnil(L); lua_setglobal(L, "randomseed");
        run(L, argv[1]);
        st = run(L, argv[i]);
        run(L, argv[2]);
        top = lua_gettop(L);
        lua_getglobal(L, "OUT");
        printf("== %s status=%d\n", base(argv[i]), st);
        if (lua_isstring(L, -1))
            fwrite(lua_tostring(L, -1), 1, lua_strlen(L, -1), stdout);
        else
            printf("(no OUT)\n");
        lua_settop(L, top);
        lua_close(L);
    }
    return 0;
}
