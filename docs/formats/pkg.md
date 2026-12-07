# Packages: `blocks/<group>/*.pkg` and `<group>.dir`

The game's assets and scripts live in `blocks/` on the disc, one folder per *group*
(a level under `sites/`, the menus under `shell/`, `startup/`, `audio/`, `system/`).
A group has a directory file `<group>.dir` and up to three packages:

| file | when loaded | packed? |
|---|---|---|
| `resident.pkg` | when the group loads; stays in memory | yes |
| `discard.pkg` | when the group loads; freed once used. Holds the group's Lua scripts | yes in the levels, menus and `system/transitn`; no in `startup`, `audio`, `shell/intro` |
| `stream.pkg` | read in pieces while playing (only groups that stream) | in places: a packed block at the start of some, not all |

Reads come in pieces of at most 128 KiB, each landing straight after the last, so the
loader sees one contiguous buffer (gdb on `xbox_NtReadFile`, boot to the main menu,
2026-12-08: `shell/main/discard.pkg` arrived as 131,072 + 34,632 bytes, exactly its
packed size).

No game data is reproduced in this file: it describes layouts. The player's disc
supplies the content. Tools: `tools/pkg_unpack.py` (decoder and checker; prints sizes
and counts, writes nothing), `tools/lua4_scan.py` (the script chunks).

## Packed block

Found by a hardware read-watchpoint on the packed bytes: the first routine to read them
is `sub_0019ECB0` (called from `sub_0019EDC0`, from `sub_000DBC20`), the package
loader's decoder.

| offset | type | meaning |
|---|---|---|
| 0 | u32 LE | unpacked size |
| 4 | u32 LE | packed size: the stream's length in bytes |
| 8 | bytes | the stream |

The stream is a series of groups. A group is a **32-bit big-endian control word**
followed by the data for up to 30 tokens:

- the control word's low two bits are `n`, which sets how a back-reference splits;
- bits 31 down to 2, most significant first, are the tokens:
  - **0**: a literal, copy one byte from the stream;
  - **1**: a back-reference, a 16-bit **big-endian** value `v`:
    length `(v >> (14 - n)) + 3`, distance back `(v & (0x3FFF >> n)) + 1`.
    Copy byte by byte: the source may overlap what is being written.
- Decoding stops when the output reaches the unpacked size, which may be part-way
  through a group.

So `n = 0` gives 14-bit distances (up to 16 KiB) and lengths 3..6; `n = 3` gives
11-bit distances and lengths 3..66. The compressor chose `n` per group. A control word
of 0 means 30 literals, which is why a packed file can begin with readable bytes.

The loader also checks a flag on its own object between tokens (`+0x11`) and stops
early if it is set: a cancel for a load that is no longer wanted.

**Verified (2026-12-08)**: every package whose first block is packed decodes to exactly
its declared unpacked size and consumes exactly its declared packed size: 25 packages,
including every `resident.pkg` and every level `discard.pkg`.

## Package layout

| package | known |
|---|---|
| unpacked `discard.pkg` (startup, audio, intro) | the content directly: the intro's begins with a Lua chunk |
| packed `discard.pkg` | one packed block, then padding to a 2048-byte sector, then an 8-byte trailer |
| `resident.pkg` | a packed block at the start; more data follows it (up to ~10% of the file) whose layout is **not yet known** |
| `stream.pkg` | sometimes a small packed block at the start; most of the file is **not yet understood**, presumably blocks indexed by the `.dir` |

**The 8-byte trailer** at the end of a package equals the last 8 bytes of its group's
`.dir` (seen for `startup/e`): it ties a directory to its packages, a build stamp or
hash. Not yet checked across all groups.

## `<group>.dir`

| offset | type | meaning |
|---|---|---|
| 0 | u32 | `0x48BBC7FA` in every `.dir`: a magic number |
| 4 | u32 | `2` in every `.dir`: a version |
| 8 | u32 | number of packages in the group (2 or 3: 3 when there is a `stream.pkg`) |
| 12 | u32 | count A (3 to ~5,000; grows with the group) |
| 16 | u32 | count B (5 to ~14,000) |
| 20 | u32 | 0 |
| 24 | u32[1 + A + B] | offsets within the `.dir` (`startup/e`: 9 = 1 + 3 + 5, ascending) |

The first offset points at the package-name table: a u32 count, then that many
`char[260]` names (260 is Windows' `MAX_PATH`), e.g. `resident`, `discard`. The A and
B records that follow vary in size and hold 32-bit values that recur across records
and look like name hashes. Next: test them against the game's own string hash
(`string_crc` in `src/readable/`) on candidate type names, and find the reader from
the `.dir` name builder (`sub_0019EA30`, which appends `.dir`).

## Lua scripts

**1,661 Lua 4.0 chunks**, all in the `discard.pkg` files (after unpacking), 13,491
functions. **Every chunk keeps its debug information**: local-variable names and
ranges (24,610 records) and line numbers (211,689 entries), and every function its
source name. A Lua 4.0 decompiler can therefore give back near-original source, with
real local names; only comments are lost.

Chunk header, the same in all of them: `ESC "Lua"`, version `0x40` (Lua 4.0),
little-endian, `int`/`size_t`/`Instruction` 4 bytes, 32-bit instructions with 6-bit
opcodes and 9-bit B fields, and **4-byte floats** as Lua's number type (Lua's default
is `double`). Anything that runs them, a Lua 4.0 VM in another engine included, needs
`LUA_NUMBER` = `float`, or it will compute differently from the game.

Count per group: levels 199 to 231 each, the main menu 111, `system/transitn` 21,
the intro 5, `startup` and `audio` 2 each.

### Decompiling them (local only)

`tools/lua_decompile.sh` extracts the chunks from the player's own disc, decompiles them
with `tools/lua4dec.py` and proves every one: `tools/lua4_roundtrip.py` recompiles the
output and compares it with the original chunk, function by function. It compares
parameters, constants, nested functions, every instruction, and every local variable's
name and scope. Only line numbers are left out. The output stays under `game_files/`
(gitignored): the scripts are the game's content and are not published.

**State on 2026-12-08: 1,661 of 1,661 chunks proven.** The whole pipeline takes about
10 s.

`lua4dec.py` is written against Lua 4.0's own code generator (`lcode.c`, `lparser.c`).
That compiler works in one pass with a small peephole optimiser, so every construct
leaves a fixed shape:

- A local's slot maps to its name through the debug info. Each statement ends with the
  stack back at the number of active locals.
- `and`/`or` in a condition compile to a chain of conditional jumps aimed at a true
  exit or a false exit. The decompiler rebuilds the expression by splitting that chain.
- A value computed with jumps keeps its operand in `JMPONT`/`JMPONF`. A comparison
  used as a value ends in `PUSHNILJMP; PUSHINT 1`.

Shapes that cost time, in case anyone extends it:

- **Jump threading.** A jump to a label that turns out to hold a `JMP` takes that
  `JMP`'s target instead (`luaK_jump` and `fs->jlt`). So the exit of an `if` at the end
  of a loop body points at the loop head, and an empty `else` points past its block.
- **Dead code that is still emitted.** `break` re-pushes the locals it popped
  (`PUSHNIL n` after the `JMP`). A comparison used as a value adds a `JMP; POP 1` pair.
- **Peephole merges across statement boundaries.** In `local a` followed by `x = nil`,
  the two `PUSHNIL`s merge into one. A block's closing `POP` folds into a preceding
  `SETTABLE`'s B operand.
- **`local x = v, f()`** compiles `f()` with zero results, right before `x` becomes
  active.

**The verifying compiler must match the game's.** Stock `luac` runs `luaU_optchunk`
before dumping, which merges duplicate constants. The game's chunks keep the duplicates
that `string_constant()` makes when a nested function reuses a string, so the game's
compiler skipped that pass. `tools/build_luac4.sh` builds Lua 4.0.1 (from lua.org,
checksum pinned) with `LUA_NUM_TYPE=float` and without that pass. With stock `luac`,
about a third of the scripts would look different when they are not.

An earlier attempt used [lua4dec](https://github.com/styinx/lua4dec) (MIT, work in
progress): 166 chunks were proven as-is, 338 after a fix to its `SETTABLE` handler.
