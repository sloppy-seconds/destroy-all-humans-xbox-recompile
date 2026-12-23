# lua4: the game's Lua 4.0 VM as WebAssembly

**Lua 4.0** (the 2000-11-06 release, not 4.0.1), built with `float` numbers,
configured the way Destroy All Humans! links it (`docs/lua-api.md`, "The Lua VM in the
executable") and patched where the game measurably differs from stock
(`docs/lua-vm-validation.md`, "Matching the game"). A TypeScript wrapper implements the `VM` contract of
`docs/lua-engine-plan.md` (Phase 2).

## Build and test

```bash
brew install emscripten          # once; emcc on PATH (or EMCC=/path/to/emcc)
tools/build_lua4_wasm.sh         # -> build/lua4wasm/{lua4.mjs,lua4.wasm,lua4native}
cd web/lua4 && npm install
npm test                         # type-check, then node --test test/*.test.ts
npm run build                    # optional: dist/ (JS + .d.ts) for other packages
```

`createVM()` loads `build/lua4wasm/lua4.mjs` from the repository root by default;
`createVM({ modulePath })` or `$LUA4_WASM` point elsewhere.

Tests:
- `test/contract.test.ts`: the contract (values, tables, tag methods, host functions,
  errors, hooks, userdata, refs, gc).
- `test/chunks.test.ts`: undumps every chunk under `game_files/scripts` without
  running it; prints counts only; skipped when `game_files/` is absent.
- `test/corpus.test.ts`: runs `test/corpus/*.lua` (our own programs, no game content)
  on wasm and on a native build of the same source, and compares output byte for
  byte. Also runs `tools/lua4_native_harness`'s corpus when that exists.

## What matches the game, and how

| game | here |
|---|---|
| Lua 4.0, `LUA_NUM_TYPE=float` | the same source, `-DLUA_NUM_TYPE=float` (`NUMBER_FMT` stays `%.16g`, which the XBE also carries) |
| base, `string`, `math`; no `io`, no `debug` | `lua4_open` opens base, string, math, in that order (the game's order is not known) |
| `math` without `random`/`randomseed` | the build deletes those two entries from `lmathlib.c`'s table |
| unary minus compiled as `0 - x` | `tools/lua4_game_patch.sh` edits `OP_MINUS`, `OP_PUSHNEGNUM` |
| the MSVC CRT's number text (`1e+020`, 17 digits rounded half-up, `1.#INF`, unsigned zero), `strtod` (no hex/inf/nan, `1d5`), `_ftol` | `csrc/msvc_crt.c`, wired in by the same patch |
| `math` on the x87 at single precision (`cos(60)` is 0.49999997), the CRT's `fmod` cases | `csrc/x87_math.c`: each function op by op as the game's instructions run it |
| `print`, `_ALERT` go to a no-op | stock code, output to `hooks.print` (one call per `print`, no newline) / `hooks.alert` |
| `lstate.c` `errormessage` to a game function | to `hooks.error`; as in stock Lua, the base library replaces it with its own `_ERRORMESSAGE` (which formats and calls `_ALERT`), so it is reached only before that |
| `lua_dofile` reads a buffer from a file hook | `hooks.loadFile(name)` returns the bytes, parsed as `lua_dobuffer(..., "@" .. name)` |
| default allocator | default (`realloc`/`free`) |

Wrapper conventions: Lua 4.0 has no booleans (`true` goes in as 1, `false` as nil);
strings are byte strings mapped to Latin-1 code units (a JS string with a code unit
above 0xFF goes in as UTF-8); tables and functions read from Lua are locked refs,
shared per Lua object, released by `unref()` or when the JS object is collected.
API operations that can raise a Lua error (`get`, `set`, `next`, globals, `gc`)
run inside `lua_call`, so an error becomes a `LuaError` instead of Lua's `exit()`.
Extras beyond the contract on `LuaVM`: `load()` (parse/undump without running),
`gcInfo()`, `close()`, `hookErrors`.

## Licence of Lua

Lua 4.0 is Copyright (C) 1994-2000 TeCGraf, PUC-Rio, under a permissive licence
(free use, modification and distribution, keep the copyright notice; see `COPYRIGHT`
in the tarball). Its source is not in this repository: the build fetches
<https://www.lua.org/ftp/lua-4.0.tar.gz> (157,102 bytes) into `references/`
(gitignored) and checks SHA-256
`b476abc737bf82781cb215e59a259bf23adbdc82425907b51f37ba29c0e71337`.
Anything distributing the built `lua4.wasm` must carry that copyright notice.
