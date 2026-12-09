/*
** native_runner.c -- stock Lua 4.0, LUA_NUM_TYPE=float, built natively with the
** same library set as the wasm build (base, string, math without random), for
** the byte-for-byte comparison in web/lua4/test/corpus.test.ts.
**
**   lua4native FILE...
**
** Each file is read and run with lua_dobuffer(L, buf, size, "@" FILE) in one
** shared state. print goes to stdout and _ALERT to stderr (stock), and after
** each file the runner prints "[status N]" to stdout.
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lua.h"
#include "lualib.h"

int main (int argc, char **argv) {
  int i;
  lua_State *L = lua_open(0);
  if (L == NULL) return 2;
  lua_baselibopen(L);
  lua_strlibopen(L);
  lua_mathlibopen(L);
  for (i = 1; i < argc; i++) {
    FILE *f = fopen(argv[i], "rb");
    char *buf, *name;
    long n;
    int status;
    if (f == NULL) { perror(argv[i]); return 2; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = (char *)malloc((size_t)n + 1);
    if (buf == NULL || fread(buf, 1, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);
    name = (char *)malloc(strlen(argv[i]) + 2);
    if (name == NULL) return 2;
    name[0] = '@'; strcpy(name + 1, argv[i]);
    status = lua_dobuffer(L, buf, (size_t)n, name);
    fflush(stderr);
    printf("[status %d]\n", status);
    fflush(stdout);
    free(name); free(buf);
  }
  lua_close(L);
  return 0;
}
