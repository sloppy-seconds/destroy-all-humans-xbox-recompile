# Is the game's Lua VM stock Lua 4.0?

Phase 1 of `docs/lua-engine-plan.md`. The question: does the executable's Lua interpreter
behave like the official Lua 4.0 (2000-11-06) built with `LUA_NUM_TYPE=float`? If it
does, the official source compiled to wasm (Phase 2) can run the game's scripts.

## Verdict

**Yes: it is stock Lua 4.0.** The only behavioural difference found in the VM comes
from the compiler, not the source: unary minus is compiled as `0 - x`, so `-x` of a
`+0` gives `+0` where stock Lua gives `-0` (and the sign of a negated NaN differs).
Everything else that differs comes from the C runtime and the FPU mode of the console,
not from Lua:

- number formatting (`%.16g`, `%e`): three-digit exponents (`1e+020`), and one
  last-digit rounding difference;
- `tonumber("0x10")` is `nil` (the MSVC `strtod` reads no hex; glibc's does);
- the x87 runs at single precision (control word `0x003F`), so `cos`, `acos` and the
  other `math` functions can be 1 ulp off a double-precision C library.

Three checks support this verdict:

| check | result |
|---|---|
| 1a: content match | 342 of the 448 linked source functions matched to executable functions, 53 more accounted for as inlined, 7 never called in the source. 0 call edges contradict a match. `lgc.c`: 16 matched, 5 inlined, 0 unaccounted for |
| 1b: opcode audit | 49 of 49 handlers decode the operands, move the stack and call the functions that `lvm.c` does. `OP_MINUS` (and `OP_PUSHNEGNUM`) compute `0 - x` in place of `-x` |
| 1c: differential run | 8 test programs (49 of 49 opcodes in them) give 470 output lines on stock Lua 4.0 and on the recompiled VM. 456 lines are identical. Of the 14 that differ, 10 are number formatting only (the exact values are equal), 1 is hex `strtod`, 2 are single-precision `math` results and 1 is the `-0` |

## Reproduce

```bash
# 1a: builds gcc -O0 assembly of the 4.0 sources into build/lua_vm_match/asm (~2 s)
.venv/bin/python -I tools/lua_vm_match.py [--xbe game_files/default.xbe] \
    [--lua-src references/lua40-dl/lua] [--json build/lua_vm_match/match.json] [--detail]

# 1c: stock harness, then the game, then a diff (game run ~1 s)
tools/lua4_native_harness/build.sh
tools/lua4_native_harness/run.sh          # outputs + diff in build/lua_selftest/
```

The 4.0 source is `lua-4.0.tar.gz` from lua.org, SHA-256
`b476abc737bf82781cb215e59a259bf23adbdc82425907b51f37ba29c0e71337`.
`tools/lua4_native_harness/build.sh` fetches and checks it into `references/lua40-dl/`
(gitignored) if it is missing. `tools/lua_vm_match.py` prints counts only. Its `--json`
map holds engine function names and addresses only.

## 1a: content match (`tools/lua_vm_match.py`)

### Method

- **Source side.** Every core and library `.c` of 4.0 (except `ltests.c`) is compiled
  with `cc -O0 -S -fno-inline -fno-builtin -DLUA_NUM_TYPE=float`. Each function gives its
  calls in order, the functions whose address it takes, its string literals, and
  whether it is `static`.
- **Executable side.** Function starts come from the lifter's list (`src/recomp/gen`).
  Disassembly goes through `lua_api_scan.disassembler()`, with skipdata on. Calls
  include tail `jmp`s. Callers across the whole program come from the lifted C's
  `/* call */` and `/* tail jmp */` comments.
- **Fragments.** The lifter started 5 "functions" at jump targets. They are folded
  back into the code before them: `191808`, `1986E0`, `198797`, `198C82` and `199999`.
  A start is folded when the code before it falls through or jumps into it, no `int3`
  padding sits between them, and no call reaches it from outside.
- **Anchors.** String literals that are unique to one function on both sides (79). The
  `{"name", f}` `luaL_reg` tables (48). 7 pairs placed by reading the code (below).
  **The binding scan's API addresses are not used as anchors.** They serve as an
  independent check instead: 23 of the 24 come out at the same address. The 24th is
  wrong: **`0x191060` is `lua_rawget`, not `lua_gettable`.** Its body calls `luaH_get`
  and copies the result into `top-1`, without restoring `top`. `luaB_rawget` calls it,
  as in the source. The engine's path walker (`0x139790`), `0x139620` and `0x1392A0`
  therefore read tables raw, without `gettable` or `index` tag methods.
- **Spread,** repeated until nothing changes:
  - *calls:* inside a matched pair, the unmatched callees between two agreeing calls
    are paired in order when both sides have the same number.
  - *score:* the evidence for an unmatched pair counts its edges to matched functions
    (callers and callees, with up to 3 levels of inlining allowed). A direct edge
    counts 2 and an inlined one 1. A self-call on both sides adds 2. Making exactly
    the source's calls adds 1, and keeping source order within the file adds 1. Each
    matched callee that has vanished together with all of its own callees takes away
    2. A pair is taken when it scores at least 3, nothing rules it out, and it is the
    best for both sides.
  - *gap:* between two matched neighbours in link order, the functions in between are
    placed in order. With fewer executable functions than source functions (the rest
    inlined), the best-scoring assignment is taken, but only if it is the only best.
- **What rules a pair out.** The executable function has an edge to a matched function
  that the source function cannot have, even with 3 levels of inlining. Or engine code
  calls the executable function, but the source function is `static`. Or a function
  in another file calls it, the source function is `static`, and that file has
  inlined none of its callers.
- **Self-correction.** After a run, each spread pair that a later match contradicts, or
  that another unmatched function fits strictly better, is banned. Then the whole match
  starts again. No banned pair is left after the last pass.

### Results

```
file      matched inlined uncalled   other  total  order kept
lapi           45       2       2       3     52  44/44
lauxlib        18       1       0       1     20  16/17
ldebug         13       7       2       4     26  11/12
lstate          4       0       0       0      4  2/3
ldo            20       2       0       2     24  15/19
lmathlib       23       0       0       2     25  22/22
lstrlib        18       2       0       9     29  16/17
lbaselib       35       3       0       0     38  34/34
lobject         6       0       0       0      6  5/5
lvm            17       1       0       0     18  16/16
ltm             9       3       0       0     12  8/8
lstring         8       1       0       1     10  7/7
ltable         15       1       0       0     16  14/14
lmem            2       0       0       0      2  0/1
lgc            16       5       0       0     21  13/15
lfunc           6       1       0       0      7  5/5
lcode          15       3       0      15     33  10/14
llex           12       1       0       0     13  8/11
lparser        49      11       0       5     65  40/48
lundump         9       9       0       3     21  8/8
lzio            2       0       3       1      6  1/1
TOTAL         342      53       7      46    448
ldblib    not linked (0 of 5 registered names point into the block)
liolib    not linked (0 of 19 registered names point into the block)
link order: lapi lauxlib ldebug lstate ldo lmathlib lstrlib lbaselib lobject lvm
            ltm lstring ltable lmem lgc lfunc lcode llex lparser lundump lzio
matched by: calls 145, literal 79, score 61, luaL_reg 48, reviewed 7, gap 2
source calls of matched functions: 1003; found in the executable 772,
            to an inlined callee 115, other 116
edges of matched pairs the source cannot have: 0
executable functions in 190AC0-19E4D0 left unmatched: 26 of 368
```

The column headings mean the following:

- **inlined:** unmatched, and the body of every matched caller contains the function's
  own matched callees.
- **uncalled:** no caller in the source and its address is not taken. These are API
  the engine does not use, which the linker drops.
- **other:** none of the above. The table below accounts for them.

### The garbage collector (`lgc.c`)

`lgc.c` has no strings and no registration table, so nothing anchors it directly. It
is anchored through its callers:

- `luaC_checkGC` (`198840`) is called by `lua_setgcthreshold` and `lua_concat` in
  `lapi`, by `luaD_call` in `ldo`, and three times by `luaV_execute` (`OP_CREATETABLE`,
  `OP_CONCAT`, `OP_CLOSURE`).
- `luaC_collect` (`198620`) is called by `lua_close`.
- `luaC_collectgarbage` (`1987B0`) is called by `luaC_checkGC`, and by `ldo`'s
  `protectedparser`. That second caller is a cross-file inline: the linker's code
  generation inlined `luaC_checkGC` into `protectedparser`.

From there the spread places 11. Five marking functions have the same call shape, so
the spread cannot tell them apart. They were placed by reading the code (`REVIEWED` in
the tool, re-checked against every edge on each run):

| function | address | why |
|---|---|---|
| `protomark` | `198080` | the only function in the gap that calls itself |
| `markclosure` | `198110` | calls `protomark` only; called by `markall` (`marktagmethods` inlined) |
| `markobject` | `198180` | calls `protomark` twice (`markclosure` inlined twice); called by `marklock` and `markall` |
| `invalidaterefs` | `198220` | loops `refArray`, `st == HOLD (-2)` becomes `COLLECTED (-3)`; `hasmark`'s switch inlined |
| `marklock` | `198650` | loops `refArray`, calls `markobject` where `st == LOCK (-4)` |

Inlined: `markstack` and `marktagmethods` (into `markall`), `hasmark` (into
`invalidaterefs`), `checktab` (into `collectstrings`/`collectudata`), and
`checkMbuffer` (into `luaC_collectgarbage`). `luaC_collect` is both a function of its
own and inlined into `luaC_collectgarbage`. Result: 16 matched, 5 inlined, 0 left.
Its order in the executable follows the source, except `marklock`, which sits after
the `collect*` functions.

`lzio.c` sits last, with no matched neighbour after it. Two of its functions are
`REVIEWED` the same way:

- `luaZ_mopen` (`19E420`) stores the buffer, size, name and `filbuf` into the `ZIO`.
  Its `filbuf` is `0xB7360` (`or eax,-1; ret`): `zmfilbuf` has been folded with an
  identical engine function (identical-code folding).
- `luaZ_read` (`19E450`) refills through `[z+8]`, then copies with `rep movsd/movsb`.

The rest of `lzio` (`luaZ_Fopen`, `luaZ_sopen`, `zffilbuf`) is file and `dostring`
input, which the game does not use.

### What the 53 unaccounted functions are (46 "other" + 7 "uncalled")

| file | count | what |
|---|---|---|
| lcode | 15 | The code generator is inlined heavily: `luaK_code2` and the jump-list helpers have several inlined copies. The 15 sit in 13 unmatched executable functions of lcode's region (`198C50`-`19A0F0`), with matching call shapes, but they cannot be told apart by call shape alone |
| lstrlib | 9 | The pattern matcher (`match`, `max_expand`, `min_expand`, `start_capture`, ...) is recursive and inlined into itself. Six unmatched functions sit in its region (`1936E0`-`193B00`). The behavioural test (1c) runs it |
| lparser | 5 | `subexpr`, `getbinopr`, `getunopr`, `optional` and `exp1`: expression parsing, inlined into one another. Unmatched in the region: `19BBA0`, `19D100` |
| ldebug | 6 | `lua_getlocal`, `lua_setlocal`, `lua_setcallhook`, `lua_setlinehook`: debug API with no engine caller. `getluaproto` and `pushpc` are probably inlined (the tool cannot confirm it). One unmatched function: `191DC0` |
| lapi | 5 | `lua_gettable`, `lua_iscfunction`, `lua_tocfunction`, `lua_newuserdata`: API the engine does not call (dropped). `luaA_pushobject` is probably inlined (not confirmed) |
| lundump | 3 | `LoadString`, `LoadBlock`, `LoadSize`; unmatched `19DC30` and `19DD20` call `ezgetc` / `luaS_newlstr` / `luaM_realloc` in the shapes of `LoadString` and of `LoadCode`/`LoadBlock` |
| ldo | 2 | `lua_dofile` (`192B90`) and its parse step: **the game's modified file loader.** The step is matched to `parse_buffer` at `192AC0` (`luaZ_mopen` + `protectedparser`). `lua_dofile` itself calls the engine's open hook `0x13A3A9` and close hook through `0x138D20` around it, so the checker rightly refuses the stock `lua_dofile` and `parse_file` for these addresses. In stock `lua_dobuffer` (`192B10`), `parse_buffer` and `lua_call` are inlined |
| lmathlib | 2 | `math_random`, `math_randomseed`: **not linked.** Their names are not registered, and the game registers a `random` table of its own |
| lstring, lauxlib | 2 | `luaS_newfixed`, `luaL_findstring`: no engine caller |
| lzio | 4 | `luaZ_Fopen`, `luaZ_sopen`, `zffilbuf` (file and `dostring` input, unused), and `zmfilbuf`, folded with an identical engine function (above) |

**Unmatched executable functions:** 26 of 368. They are `191DC0`, `192B90`
(lua_dofile, above), six in lstrlib, thirteen in lcode, two in lparser, two in
lundump, and `19A2D0` in llex. `19A2D0` sits between `luaX_invalidchar` and
`readname`, where no llex source function is left over: it is unidentified (perhaps an
out-of-line copy of an inlined helper). None calls into the engine except `192B90`. That matches the
earlier finding that the only platform hooks are the allocator, `print`/`_ALERT`,
`errormessage` and `lua_dofile`.

## 1b: opcode by opcode

`luaV_execute` is `0x196760`. The dispatch is `op = i & 0x3F; if (op > 0x30) next;
jmp [op*4 + 0x197090]`, with 49 entries and 49 distinct targets. `pc` is at `[esp+0x10]`,
`top` in `ebp`, `L` in `edi`, `base` at `[esp+0x34]`, `tf` at `[esp+0x18]`, `kstr` at
`[esp+0x14]` and `cl` at `[esp+0x24]`. The operand fields are read as in `lopcodes.h`:

- `U`: `i >> 6`;
- `S`: `(i >> 6) - 0x1FFFFFF` (`MAXARG_S`);
- `A`: `i >> 15`;
- `B`: `(i >> 6) & 0x1FF`.

`dojump` is `pc += 4*S`, coded as `lea [pc + U*4 - 0x7FFFFFC]`.

Every handler was compared with its `case` in `lvm.c`. Callees are named by the 1a
match. The lifted C (`src/recomp/gen`, `sub_00196760`) reproduces each one
instruction for instruction (checked for `OP_ADD` and `OP_MINUS`).

| # | opcode | handler | verdict | notes |
|---|---|---|---|---|
| 0 | END | 19703C | same | `L->top = top; return top` |
| 1 | RETURN | 19704A | same | `return base + U` |
| 2 | CALL | 196815 | same | `nres = B`, `255 -> -1` (`MULT_RET`); `luaD_call(L, base+A, nres)`; `top = L->top` |
| 3 | TAILCALL | 197060 | same | `luaD_call(L, base+A, -1)`; `return base + B` |
| 4 | PUSHNIL | 19683F | same | do-while `U` times, `ttype = 1` (nil) |
| 5 | POP | 196853 | same | `top -= U` |
| 6 | PUSHINT | 19685E | same | `cvtsi2ss(S)`, type 2 |
| 7 | PUSHSTRING | 19687F | same | `kstr[U]`, type 3 |
| 8 | PUSHNUM | 19689B | same | `tf->knum[U]` |
| 9 | PUSHNEGNUM | 1968B9 | **differs (compiler)** | `0 - knum[U]` (`xorps; subss`) in place of `-knum[U]`. Not observable: the parser emits it only for non-integral constants, which are non-zero |
| 10 | PUSHUPVALUE | 1968DE | same | `cl->upvalue[U]` (`cl + 0x10 + 8U`) |
| 11 | GETLOCAL | 1968FB | same | `*(base + U)` |
| 12 | GETGLOBAL | 196917 | same | `L->top = top`; `luaV_getglobal(L, kstr[U])` |
| 13 | GETTABLE | 19693D | same | `top--`; `luaV_gettable(L, top-1)` into `top-1` |
| 14 | GETDOTTED | 19695D | same | pushes `kstr[U]`, `L->top = top+1`, shares GETTABLE's tail |
| 15 | GETINDEXED | 196978 | same | pushes `base[U]`, then the same tail |
| 16 | PUSHSELF | 196993 | same | saves the receiver, pushes `kstr[U]`, `luaV_gettable`, restores the receiver into `top-1` |
| 17 | CREATETABLE | 1969DB | same | `luaC_checkGC`; `luaH_new(L, U)`; type 4 |
| 18 | SETLOCAL | 196A02 | same | `base[U] = *--top` |
| 19 | SETGLOBAL | 196A1E | same | `luaV_setglobal(L, kstr[U])`; `top--` |
| 20 | SETTABLE | 196A39 | same | `t = top - A`; `luaV_settable(L, t, t+1)`; `top -= B` |
| 21 | SETLIST | 196A66 | same | `aux = A * 62` (`LFIELDS_PER_FLUSH = MAXSTACK/4`, as in `llimits.h`); `luaH_setint(L, arr, n+aux)` loop |
| 22 | SETMAP | 196AB8 | same | `finaltop = top - 2U`; `luaH_set` loop |
| 23 | ADD | 196B05 | same | `tonumber` on both (type 2 test, else `luaV_tonumber`); `call_arith(..., TM_ADD=5)`; `addss` |
| 24 | ADDI | 196B5A | same | `nvalue(top-1) += S`, or push `S` and `call_arith(top+1, 5)` |
| 25 | SUB | 196BB7 | same | `TM_SUB = 6`; `subss` with the operands in order |
| 26 | MULT | 196C0C | same | `TM_MUL = 7`; `mulss` |
| 27 | DIV | 196C61 | same | `TM_DIV = 8`; `divss` with the operands in order |
| 28 | POW | 196CB6 | same | `call_binTM(L, top, TM_POW=9)` or `lua_error("undefined operation")` |
| 29 | CONCAT | 196CD9 | same | `luaV_strconc(L, U, top)`; `top -= U-1`; `L->top = top`; `luaC_checkGC` |
| 30 | MINUS | 196D04 | **differs (compiler)** | `tonumber` or `call_arith(top+1, TM_UNM=10)` with a nil pushed, as stock. The number case is `0 - x` (`xorps; subss`), not `-x`: `-x` of `+0` is `+0` (stock: `-0`), and a NaN keeps its sign. Seen in 1c |
| 31 | NOT | 196D45 | same | `type = (type == nil) + 1`, `nvalue = 1.0` (`[0x225C28]`) |
| 32 | JMPNE | 196D66 | same | `top -= 2`; `!luaO_equalObj(top, top+1)` jumps |
| 33 | JMPEQ | 196D92 | same | falls into JMP's `dojump` |
| 34 | JMPLT | 196DBE | same | `luaV_lessthan(L, top, top+1, top+2)` |
| 35 | JMPLE | 196DDC | same | `!luaV_lessthan(L, top+1, top, top+2)` |
| 36 | JMPGT | 196DF0 | same | `luaV_lessthan(L, top+1, top, top+2)` |
| 37 | JMPGE | 196E0F | same | `!luaV_lessthan(L, top, top+1, top+2)` |
| 38 | JMPT | 196E42 | same | `--top`, jump if not nil |
| 39 | JMPF | 196E56 | same | `--top`, jump if nil |
| 40 | JMPONT | 196E6A | same | nil: `top--`; else jump |
| 41 | JMPONF | 196E78 | same | not nil: `top--`; else jump |
| 42 | JMP | 196DA7 | same | `dojump` |
| 43 | PUSHNILJMP | 196E8A | same | push nil, `pc++` |
| 44 | FORPREP | 196EA4 | same | the three `tonumber` checks with their messages, in order (step, limit, initial). The empty-loop test is `step > 0 ? init > limit : init < limit` with `comiss`; NaN takes the `else` branch and compares false, as in C |
| 45 | FORLOOP | 196F35 | same | "index must be a number" check; `idx += step`; the same comparison |
| 46 | LFORPREP | 196F85 | same | "table must be a table"; `luaH_next(L, t, &luaO_nilobject)` (`0x23F2F8`) |
| 47 | LFORLOOP | 196FD1 | same | `luaH_next(L, t, top-2)`; key into `top-2`, value into `top-1` |
| 48 | CLOSURE | 197006 | same | `luaV_Lclosure` inlined: `luaV_closure(L, B)`, `f.l = kproto[A]`, `isC = 0`; `top = L->top`; `luaC_checkGC` |

The prologue is also the same: `luaD_checkstack(L, maxstacksize + 8)`, `adjust_varargs`
inlined (`luaD_adjusttop` + `luaV_pack`), and `luaD_adjusttop` for fixed parameters.
The `linehook` test runs before each instruction (`traceexec`).

**Verdict counts:** 47 same, 2 differ (`MINUS`, `PUSHNEGNUM`) in the same way: a
compiler code-generation choice (MSVC with SSE: `-x` emitted as `0.0f - x`). Only
`MINUS` can be observed.

## 1c: differential run

### Test programs (`tools/lua4_native_harness/tests/`)

These were written for this test. They contain nothing from the game.

| file | covers |
|---|---|
| `00_prelude.lua` | `R` and `out(...)`; `try(f, ...)` records an error message through `call(f, arg, "x", handler)` |
| `01_opcodes.lua` | every instruction; `SETLIST` across several flushes, `SETMAP`, methods, varargs, tail calls, multiple results, `and`/`or` on runtime values |
| `02_float.lua` | `float` rounding (`0.1+0.2`, `2^24+1`), overflow to inf, `-0`, NaN comparisons in all forms, subnormals, the `math` library, `tonumber` with bases, `format` of numbers, float `for` steps |
| `03_strings.lua` | coercion both ways, the whole `string` library: patterns, captures, `%b`, anchors, `gsub` with a function, `format("%q")` |
| `04_tables.lua` | `next` order over string and number keys, `foreach`/`foreachi`, `tinsert`/`tremove`, `getn`, `sort` with and without a comparator, `rawget`/`rawset`, removal while iterating |
| `05_tagmethods.lua` | `newtag`/`settag`/`tag`, `index`, `gettable`, `settable`, the arithmetic events, `lt`, `concat`, `unm`, `pow`, `function`, `getglobal`, `copytagmethods`, the forbidden `gc` method from Lua, invalid events |
| `06_closures.lua` | counters with upvalues, recursion, `%` upvalues in loops, `call`, `dostring` with results and with a syntax error, deep recursion |
| `07_errors.lua` | 21 runtime errors through `call`, with the messages `ldebug` builds (variable names, types). Parse errors through `dostring`. `_ERRORMESSAGE` capture |
| `08_gc.lua` | `collectgarbage`, survival of referenced objects, strings after collection, `gcinfo` with a threshold, tables emptied and collected |
| `09_crt.lua` | the C runtime seen from Lua, with the text made inside Lua (`tostring`, `..`, `format`): inf/NaN/`-0`, three-digit exponents, `%e %f %g` with flags, width and precision, `tonumber` edge cases (hex, `inf`, `1d5`, overflow), float-to-int in `format("%x")`, `getn`, `strsub`, and the `next` order of large number keys |
| `10`-`18_math_*.lua` | the `math` library: every function on a sweep of inputs, sin/cos across angles, `exp` and `^` across their range, and the edges (asin outside [-1, 1], `0 ^ -1`, `mod(5, 0)`, ...). About 150 values per file: the game's Lua heap holds no more than a few hundred per test |
| `99_postlude.lua` | turns `R` into one string `OUT`. Each number is written exactly (`mantissa*2^exp` through `frexp`, with `nan`/`inf`/`-0` spelled out) and also as `tostring` |

Statically (`luac -l`), the 8 programs together contain all 49 opcodes.

### The two sides

- **Stock:** `tools/lua4_native_harness/build.sh` builds Lua 4.0 with `-DLUA_NUM_TYPE=float
  -ffp-contract=off` and the base, string and math libraries, then `harness.c`. One
  source change models the console's ILP32: on this x86-64 host `long` is 64 bits.
  `unsigned long` becomes `unsigned int` in the core sources, `ULONG_MAX` becomes
  `UINT_MAX` and `(long)` becomes `(int)`. Without it, two results differ for host
  reasons:
  - `-33554431` compiles to an instruction that overflows its field and wraps
    differently in 64 bits;
  - `collectgarbage(n)` clamps the threshold to `-1` (`lapi.c`, `GCscale(ULONG_MAX)`).

  Pointers stay 64 bits, so `next` order over table or function keys would differ. The
  tests use none.
- **Recompiled:** `src/dah_lua_selftest.c`, reached from `recomp_lookup_manual` (in
  `src/recomp_manual.c`) for VA `0x192480` (`lua_open`), only while the environment
  variable `DAH_LUA_SELFTEST=<tests dir>` is set. On the game's first `lua_open`:
  1. The game's own call runs first, unchanged, so the engine's allocator
     (`[0x28688C]`) is up.
  2. For each test, a new state is made with the lifted `lua_open` and given the lifted
     `lua_baselibopen`, `lua_strlibopen` and `lua_mathlibopen`.
  3. The prelude, the test and the postlude go through the lifted `lua_dobuffer`
     (`0x192B10`), from a 1 MiB guest buffer (`xbox_HeapAlloc`).
  4. `OUT` is read back with the lifted `lua_getglobal`, `lua_type`, `lua_tostring` and
     `lua_strlen`, then `lua_close`.

  The game's own state is not touched. The process `_exit(0)`s afterwards, unless
  `DAH_LUA_SELFTEST_CONTINUE=1` is set. The calling conventions are the executable's
  (LTCG): `L` in `ecx`, the second argument in `edx`, the rest on the stack. With the
  variable unset, the cost is one `getenv` on the first `lua_open` call.

With `DAH_INTRO=0` (as `run.sh` sets), the game reaches `lua_open` about 1 s after
start, with no input needed. **Observation window:** each run is the whole test (start to `_exit`, ~1 s).
Repeated runs (6, the last 2 on the final corpus) gave byte-identical output.

### Result (2026-12-09)

8 of 8 tests: `lua_dobuffer` status 0 on both sides. 470 output lines on each side;
456 are identical and 14 differ:

| lines | test | stock | recompiled | cause |
|---|---|---|---|---|
| 7 | 02 | `1.000000015047466e+30` and the like | `1.000000015047466e+030` | CRT `printf`: three-digit exponent. The exact value is the same |
| 1 | 02 | `9.999999680285692e+37` | `9.999999680285693e+037` | CRT `printf` rounding of the 16th digit (glibc is exact). The exact value is the same |
| 2 | 02 | `format("%e")`, `format("%g")`: `e+04`, `e+20` | `e+004`, `e+020` | CRT `printf` |
| 1 | 06 | `2.652528899617244e+32` | `...e+032` | CRT `printf` |
| 1 | 02 | `tonumber("0x10")` = 16 | nil | CRT `strtod`: MSVC reads no hex (glibc does) |
| 2 | 02 | `cos(60)` = 0.5, `acos(0.5)` = 60 | 0.49999997, 59.999996 | x87 at single precision (control word `0x003F`, set by the platform before Lua starts); `lmathlib`'s double arithmetic is rounded to 24 bits |
| 1 | 02 | `-z` with `z = 0`: `-0` | `0` | **VM:** `OP_MINUS` is `0 - x` (1b) |

Everything else is identical, exact bit patterns included: every arithmetic result,
string coercion, the string library's patterns, `next` order, tag methods, closures,
the 21 error messages and the parse errors, and the GC test.

## What remains unproven

- **Statically:** 46 source functions are not placed individually (table above). They
  sit in lcode, the lstrlib matcher and lparser expressions, where inlining merges
  them. 1c runs this code: parsing every test chunk runs lcode and lparser, and
  `03_strings.lua` runs the matcher. It does not prove them line by line.
- **Behaviourally:** 8 programs and 470 lines are a sample, not a proof. Not covered:
  `lua_dofile` with the engine's file hooks; precompiled chunks (`lundump`: the game's
  1661 chunks will exercise it in Phase 2); userdata and the `gc` tag method for
  userdata (they can only be made from C); call and line hooks; stack overflow; error
  paths out of memory.
- **The x87 math results** were compared with the toolkit's x87 model (single precision
  under control word `0x003F`), not with console hardware.
- **Pointer-keyed tables:** stock vs. game `next` order over table, function or
  userdata keys was not compared. Their hash is the address, which differs from run
  to run and between platforms anyway.

## Matching the game (2026-12-09)

The wasm VM is built to behave as the game's VM, not as stock 4.0. Everything the game
measurably does differently is reproduced by `tools/lua4_game_patch.sh` (source edits,
each checked to apply once), `web/lua4/csrc/msvc_crt.c` and `web/lua4/csrc/x87_math.c`. `GAME=1 tools/lua4_native_harness/build.sh` builds the
harness the same way, and `run.sh` diffs it against the game as a second result.

What the game does, all measured on its own VM through `DAH_LUA_SELFTEST` (and, for
the math library, read from its instructions):

| | game | stock 4.0 on glibc |
|---|---|---|
| unary minus | `0 - x`: `-(0)` is `0`, a NaN keeps its sign | `-x` |
| exponents | at least three digits: `1e+020`, `1.5e-007` | `1e+20` |
| digits | 17 significant digits, then rounded half-up to the precision asked: `%.16g` of `367.93292236328125` is `...813`. 157 of a 4,000-float sweep differ from a correctly rounded `printf`; `msvc_crt.c` gives the game's text for all 4,000 | correctly rounded, half-even |
| `%f` of a large number | 17 significant digits, then zeros: `100000002004087730000.000000` | exact |
| inf, NaN | `1.#INF`, `-1.#INF`, `-1.#IND` (the x87 indefinite, which `0/0` gives), `1.#QNAN`; run through the same rounding, so `%e` of inf is `1.#INF00e+000` and `%.3f` is `1.#IO` | `inf`, `-nan` |
| zero | printed without its sign: `tostring(0 * -1)` is `0` | `-0` |
| `tonumber` | decimal only: `"0x10"`, `"inf"`, `"nan"` are nil; `d`/`D` is an exponent letter, `"1d5"` is 100000 | hex, inf, nan accepted; `1d5` rejected |
| float to int | the CRT's `_ftol` (`0x139AF0`): truncate to 64 bits, keep the low 32 (`format("%x", 3e9)` is `b2d05e00`; NaN gives 0). Used by `luaL_check_int`/`long`, `format`'s `%d %x %o %u`, the hash of a number key. `lua_getn` alone uses SSE `cvttss2si` (`INT_MIN` out of range) | C cast: undefined out of range |

| `math` library | `lmathlib` on the x87 under control word `0x003F`: `fadd/fsub/fmul/fdiv/fsqrt` round to 24 bits, the transcendentals do not, and the CRT's `asin`/`acos`/`pow` keep those precision bits (`0x13F551`). The degree constants are a float (`0.017453292`, `57.29578`) for `sin cos tan rad deg` and the double `57.295777918682` (180 over pi rounded to float) for `asin acos atan atan2`; `exp` is inline (`fldl2e; frndint; f2xm1; fscale`), `pow` is `2^(y log2 x)` (`0x13B5D8`, `0x13F53C`). `cos(60)` is `0.49999997`, `acos(0.5)` is `59.999996` | libm in double, then rounded to float |
| `mod` (`fmod`) | the CRT's two-argument dispatcher (`0x13F85C`) classifies x and y with `fxam` and only normal/normal reaches `fprem`: a zero x gives `+0`, a zero or infinite y gives NaN (C99: x for an infinite y) | C99 |

`web/lua4/csrc/x87_math.c` computes each `lmathlib` function the way the game's
instructions do, under xboxrecomp's x87 model (registers as doubles, `RECOMP_FP_PC`
rounding, `fsin`/`fcos` with the hardware's 66-bit pi), which is also what the
reference below runs on. The console's 64-bit registers can differ from that model
when a result sits within a rounding of a float midpoint; not measured.

**Result:** the game-configured harness against the game, 18 programs (`10`-`18` are
the math library: each function on 30 inputs, sin/cos on 54 angles, `exp` and `^`
across their range, and the edges), 1,474 lines: **0 differ** (2 did before a bug in
the recompiled game was fixed, below). A further sweep of 3,000 pseudo-random math results (not
committed) is identical. The wasm build and its native twin are byte-identical on the
same programs (`web/lua4`, 20 of 20 files), and the headless engine on it runs each of
the 7 mission groups for 1,800 frames with 0 Lua errors (progress seeded from the
player's own save).

**A bug in the recompiled game, fixed 2026-12-09: `mod(0, y)` was `y`, `mod(x, 0)` was
`0`.** The `fmod` dispatcher ends in `jmp [table + 4 * index]`. Two of its targets,
`0x13F420` (`fldz`, for a zero x) and `0x13F4C2` (the NaN result, for a zero or infinite
y), were not in the recompiler's function table, so the jump resolved to nothing and
returned with y still in `st0` (`[ICALL] Failed to resolve VA 0x0013F420` /
`0x0013F4C2`; the farm route alone hit the first 218 times in 300 s, from the game's own
C code). They are now function seeds (`analysis/seeds_crt_dispatch.json`); the re-lift
adds three functions and changes no other function body. After it the harness against
the game is **0 of 1,474 lines different**. The other dispatcher tables (`sinh`, `cosh`,
`tanh`) have unresolved entries too, but nothing calls those functions.

**Not reproduced:**

- **The sign of a NaN in wasm.** The wasm spec leaves it to the host; on x86 hosts it
  is the game's (negative), on ARM it can be positive, which turns `-1.#IND` into
  `1.#QNAN`.

### Consequences for Phase 2 (wasm)

*Written before "Matching the game" above, which supersedes it.*

- **To be the game's VM bit for bit,** the wasm build needs only one change to the 4.0
  source: compile `OP_MINUS` as `0 - x` (`nvalue(top-1) = 0 - nvalue(top-1)`). The rest
  is the platform.
- **Results printed through `tostring` or `format`** will show the C runtime's number
  formatting. A host that wants the game's text exactly needs MSVC-style exponents
  (three digits).
- **The `math` library** under the game ran at single precision. A wasm build in
  double gives 1-ulp differences in `sin`/`cos`/`acos`/....
- **`tonumber` of a hex string** is nil in the game.
