/*
** lua4_shim.c -- the C side of the Lua 4.0 wasm build (web/lua4).
**
** Built by tools/build_lua4_wasm.sh together with stock Lua 4.0 (2000-11-06),
** LUA_NUM_TYPE=float.  It does three things:
**
**  1. Reproduces the game's configuration and platform hooks:
**     - libraries: base, string, math (math without random/randomseed: that is
**       done by the build script, which drops the two entries from lmathlib.c's
**       registration table, as the game's table lacks them);
**     - print, _ALERT: stock code, but the text goes to the host instead of
**       stdout/stderr (the game sends both to a no-op);
**     - lstate.c's errormessage (the first _ERRORMESSAGE, replaced by the base
**       library's when that opens): sends its text to the host;
**     - lua_dofile: asks the host for a buffer, then parses it as lua_dobuffer
**       does (ldo.c is compiled with -Dlua_dofile=lua4_stock_dofile so that the
**       definition below is the one the base library's dofile reaches).
**
**  2. Records the message of the last error raised through lua_error (ldo.c is
**     compiled with -Dlua_error=lua4_stock_error), and a short traceback, so the
**     host can throw an error with text.  Stock Lua 4.0 hands the message only to
**     _ERRORMESSAGE and returns a bare status code.
**
**  3. Exports what the TypeScript wrapper needs: protected versions of the
**     stack-API operations that can raise a Lua error (an error outside any
**     lua_call would reach luaD_breakrun with no handler and exit()), refs, and
**     a single C closure that trampolines into JS host functions by an integer
**     upvalue id.
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <emscripten.h>

#include "lua.h"
#include "luadebug.h"
#include "lualib.h"
#include "lauxlib.h"

/* internal headers, for lua4_load (parse without running) and tag checks */
#include "ldo.h"
#include "lfunc.h"
#include "lgc.h"
#include "lparser.h"
#include "lstate.h"
#include "ltm.h"
#include "lundump.h"
#include "lvm.h"
#include "lzio.h"

#define EXPORT EMSCRIPTEN_KEEPALIVE

/* ------------------------------------------------------------------ host side */

/* Module.lua4host is installed by the TypeScript wrapper before lua4_open. */
EM_JS(int, js_host_call, (lua_State *L, int id, int nargs), {
  return Module.lua4host.call(L, id, nargs);
});
EM_JS(void, js_print, (const char *s, int len), {
  Module.lua4host.print(s, len);
});
EM_JS(void, js_alert, (const char *s, int len), {
  Module.lua4host.alert(s, len);
});
EM_JS(void, js_errormessage, (const char *s, int len), {
  Module.lua4host.error(s, len);
});
/* returns 1 and fills *buf (malloc'd, freed here) and *size, or 0 */
EM_JS(int, js_loadfile, (const char *name, char **buf, int *size), {
  return Module.lua4host.loadFile(name, buf, size);
});

/* ------------------------------------------------------------- error capture */

static char *err_msg = NULL;     /* last message passed to lua_error */
static char *err_trace = NULL;   /* the call stack at that moment */
static int err_have = 0;

static char *dupstr (const char *s, size_t n) {
  char *p = (char *)malloc(n + 1);
  if (p) { memcpy(p, s, n); p[n] = '\0'; }
  return p;
}

static void record_error (lua_State *L, const char *s) {
  /* traceback: one line per level, built without allocating in the Lua state */
  char tb[2048];
  size_t used = 0;
  int level;
  lua_Debug ar;
  tb[0] = '\0';
  for (level = 0; level < 32 && lua_getstack(L, level, &ar); level++) {
    char line[200];
    int n;
    lua_getinfo(L, "Snl", &ar);
    if (ar.name)  /* e.g. "  global f <file `x.lua': line 3>" */
      n = snprintf(line, sizeof(line), "%s  %s `%s' <%s: line %d>", level ? "\n" : "",
                   ar.namewhat && *ar.namewhat ? ar.namewhat : "function",
                   ar.name, ar.short_src, ar.currentline);
    else          /* e.g. "  main <file `x.lua': line 3>", "  C <C: line -1>" */
      n = snprintf(line, sizeof(line), "%s  %s <%s: line %d>", level ? "\n" : "",
                   ar.what ? ar.what : "?", ar.short_src, ar.currentline);
    if (n < 0) break;
    if (used + (size_t)n >= sizeof(tb)) break;
    memcpy(tb + used, line, (size_t)n + 1);
    used += (size_t)n;
  }
  free(err_msg); free(err_trace);
  err_msg = dupstr(s, strlen(s));
  err_trace = dupstr(tb, used);
  err_have = 1;
}

/* the stock lua_error, renamed by -Dlua_error=lua4_stock_error on ldo.c */
void lua4_stock_error (lua_State *L, const char *s);

LUA_API void lua_error (lua_State *L, const char *s) {
  if (s) record_error(L, s);
  lua4_stock_error(L, s);
}

EXPORT void lua4_clearerror (void) { err_have = 0; }
EXPORT const char *lua4_errmsg (void) { return err_have && err_msg ? err_msg : NULL; }
EXPORT const char *lua4_errtrace (void) { return err_have && err_trace ? err_trace : NULL; }

/* --------------------------------------------------------------- the hooks */

/* lstate.c's errormessage, with the host in place of fprintf(stderr, ...) */
static int host_errormessage (lua_State *L) {
  const char *s = lua_tostring(L, 1);
  if (s == NULL) s = "(no message)";
  js_errormessage(s, (int)strlen(s));
  return 0;
}

/* lbaselib.c's luaB__ALERT, with the host in place of fputs(s, stderr) */
static int host_alert (lua_State *L) {
  const char *s = luaL_check_string(L, 1);
  js_alert(s, (int)lua_strlen(L, 1));
  return 0;
}

/* lbaselib.c's luaB_print, with the host in place of fputs(..., stdout).
** The pieces are collected in a C buffer (not in the Lua state, so the
** stack and allocation behaviour stay those of stock print) and the host gets
** one call per print, without the final newline. */
static char *pbuf = NULL;
static size_t pcap = 0;
static void pappend (size_t *len, const char *s, size_t n) {
  if (*len + n + 1 > pcap) {
    size_t nc = pcap ? pcap : 256;
    char *nb;
    while (nc < *len + n + 1) nc *= 2;
    nb = (char *)realloc(pbuf, nc);
    if (nb == NULL) return;  /* drop output rather than fail the script */
    pbuf = nb; pcap = nc;
  }
  memcpy(pbuf + *len, s, n);
  *len += n;
}
static int host_print (lua_State *L) {
  int n = lua_gettop(L);  /* number of arguments */
  int i;
  size_t len = 0;
  lua_getglobal(L, "tostring");
  for (i=1; i<=n; i++) {
    const char *s;
    lua_pushvalue(L, -1);  /* function to be called */
    lua_pushvalue(L, i);   /* value to print */
    lua_rawcall(L, 1, 1);
    s = lua_tostring(L, -1);  /* get result */
    if (s == NULL)
      lua_error(L, "`tostring' must return a string to `print'");
    if (i>1) pappend(&len, "\t", 1);
    pappend(&len, s, lua_strlen(L, -1));
    lua_pop(L, 1);  /* pop result */
  }
  js_print(pbuf ? pbuf : "", (int)len);
  return 0;
}

/* lua_dofile: the game asks its file system for a buffer and parses that.
** The chunk name is "@" .. filename, as stock lua_dofile gives. */
LUA_API int lua_dofile (lua_State *L, const char *filename) {
  char *buf = NULL;
  int size = 0;
  char *name;
  size_t fl;
  int status;
  if (filename == NULL) return LUA_ERRFILE;  /* no stdin here */
  if (!js_loadfile(filename, &buf, &size) || buf == NULL) return LUA_ERRFILE;
  fl = strlen(filename);
  name = (char *)malloc(fl + 2);
  if (name == NULL) { free(buf); return LUA_ERRMEM; }
  name[0] = '@';
  memcpy(name + 1, filename, fl + 1);
  status = lua_dobuffer(L, buf, (size_t)size, name);
  free(name);
  free(buf);
  return status;
}

/* ------------------------------------------------------- state creation */

/* protected helpers, created once and kept by ref */
static int h_gettable (lua_State *L) { lua_gettable(L, 1); return 1; }
static int h_settable (lua_State *L) { lua_settable(L, 1); return 0; }
static int h_next (lua_State *L) { return lua_next(L, 1) ? 2 : 0; }
static int h_getglobal (lua_State *L) { lua_getglobal(L, lua_tostring(L, 1)); return 1; }
static int h_setglobal (lua_State *L) { lua_setglobal(L, lua_tostring(L, 1)); return 0; }
static int h_gc (lua_State *L) { lua_setgcthreshold(L, 0); return 0; }

enum { H_GETTABLE, H_SETTABLE, H_NEXT, H_GETGLOBAL, H_SETGLOBAL, H_GC, H_N };
static int helper_ref[H_N];

/* Open a state configured as the game's: lua_open, then base, string, math.
** stacksize as lua_open takes it (0 = Lua's default). */
EXPORT lua_State *lua4_open (int stacksize) {
  static const lua_CFunction helpers[H_N] =
    { h_gettable, h_settable, h_next, h_getglobal, h_setglobal, h_gc };
  int i;
  lua_State *L = lua_open(stacksize);
  if (L == NULL) return NULL;
  /* lstate.c registered its errormessage; re-register it as the host's. The
     global already exists, so the globals table's layout does not change. */
  lua_register(L, LUA_ERRORMESSAGE, host_errormessage);
  lua_baselibopen(L);
  lua_strlibopen(L);
  lua_mathlibopen(L);
  lua_register(L, LUA_ALERT, host_alert);
  lua_register(L, "print", host_print);
  for (i = 0; i < H_N; i++) {
    lua_pushcfunction(L, helpers[i]);
    helper_ref[i] = lua_ref(L, 1);
  }
  return L;
}

/* ------------------------------------------------------------ the calls */

/* lua_call with the error record cleared first. Returns the status. */
EXPORT int lua4_call (lua_State *L, int nargs, int nresults) {
  err_have = 0;
  return lua_call(L, nargs, nresults);
}

/* run helper h on the top nargs values; returns the status */
static int run_helper (lua_State *L, int h, int nargs, int nresults) {
  lua_getref(L, helper_ref[h]);
  lua_insert(L, -(nargs + 1));
  return lua4_call(L, nargs, nresults);
}

/* ... t k -> ... v */
EXPORT int lua4_gettable (lua_State *L) { return run_helper(L, H_GETTABLE, 2, 1); }
/* ... t k v -> ... */
EXPORT int lua4_settable (lua_State *L) { return run_helper(L, H_SETTABLE, 3, 0); }
/* ... t k -> ... k' v'  (k' nil at the end) */
EXPORT int lua4_next (lua_State *L) { return run_helper(L, H_NEXT, 2, 2); }
/* ... name -> ... v */
EXPORT int lua4_getglobal (lua_State *L) { return run_helper(L, H_GETGLOBAL, 1, 1); }
/* ... name v -> ... */
EXPORT int lua4_setglobal (lua_State *L) { return run_helper(L, H_SETGLOBAL, 2, 0); }
/* a full collection, as collectgarbage() does */
EXPORT int lua4_gc (lua_State *L) {
  lua_getref(L, helper_ref[H_GC]);
  return lua4_call(L, 0, 0);
}

/* lua_dobuffer, results discarded */
EXPORT int lua4_dobuffer (lua_State *L, const char *buff, int size, const char *name) {
  int top = lua_gettop(L);
  int status;
  err_have = 0;
  status = lua_dobuffer(L, buff, (size_t)size, name);
  lua_settop(L, top);
  return status;
}

/* Parse or undump without running: protectedparser from ldo.c (static there).
** On success the main function is pushed as a closure. */
struct ParserS { ZIO *z; int bin; };
static void f_parser (lua_State *L, void *ud) {
  struct ParserS *p = (struct ParserS *)ud;
  Proto *tf = p->bin ? luaU_undump(L, p->z) : luaY_parser(L, p->z);
  luaV_Lclosure(L, tf, 0);
}
EXPORT int lua4_load (lua_State *L, const char *buff, int size, const char *name) {
  ZIO z;
  struct ParserS p;
  unsigned long old_blocks;
  int status;
  err_have = 0;
  if (!name) name = "?";
  if (size <= 0) return LUA_ERRSYNTAX;
  luaZ_mopen(&z, buff, (size_t)size, name);
  p.z = &z; p.bin = (buff[0] == ID_CHUNK);
  luaC_checkGC(L);
  old_blocks = L->nblocks;
  status = luaD_runprotected(L, f_parser, &p);
  if (status == 0)
    L->GCthreshold += (L->nblocks - old_blocks);
  else if (status == LUA_ERRRUN)
    status = LUA_ERRSYNTAX;
  return status;
}

/* --------------------------------------------------------- host closures */

/* One C function for every host function. Lua 4.0 passes a C closure's
** upvalues after its arguments; the last one is the host id. */
static int host_tramp (lua_State *L) {
  int n = lua_gettop(L);
  int id = (int)lua_tonumber(L, n);
  int r;
  lua_settop(L, n - 1);
  r = js_host_call(L, id, n - 1);
  if (r < 0)  /* the host left its message on the top */
    lua_error(L, lua_tostring(L, -1));
  return r;
}

EXPORT void lua4_pushhost (lua_State *L, int id) {
  lua_pushnumber(L, (double)id);
  lua_pushcclosure(L, host_tramp, 1);
}

/* lua_pushusertag, refusing an invalid tag instead of raising an error */
EXPORT int lua4_pushusertag (lua_State *L, void *u, int tag) {
  if (!(tag == LUA_TUSERDATA || validtag(tag))) return 0;
  lua_pushusertag(L, u, tag);
  return 1;
}
