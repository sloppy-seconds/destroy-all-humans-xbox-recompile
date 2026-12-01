# The one unresolved icall target: an unclaimed thunk block at `0x0013F419`

Every run reports `1383 resolved, 1 unresolved targets`. This is the odd one out.

> **The first version of this document was wrong** and was rewritten. It claimed `sub_0013F414` was
> truncated through the middle of a `call` instruction. It is not — the function is correctly bounded.
> The error was arithmetic: converting VA to file offset, `0x13F420 - 0x10000 = 0x12F420`, and I wrote
> `0x2F420`, then disassembled unrelated bytes and built a story on them. What caught it was the control
> check in `tools/audit_function_bounds.py`, which asserted the known case would be flagged and correctly
> reported that it was not. Same failure mode this project keeps hitting: a plausible reading of a value
> that was never checked against the thing it supposedly came from.

## The facts

`analysis/icall_targets.dump` uses `va flags` with `2` = unresolved. Exactly one line carries it:

```
0013F420 2
```

What `functions.json` records around there:

| function | range | how detected |
|---|---|---|
| `sub_0013F414` | `0x13F414 .. 0x13F419` | `tail_jump_target` |
| — | **9 bytes unclaimed** | |
| `sub_0013F422` | `0x13F422 .. 0x13F427` | `tail_jump_target` |
| `sub_0013F429` | `0x13F429 .. 0x13F42E` | `call_target` |

`sub_0013F414` is `fxch st(1); fstp st(0); ret` — exactly 5 bytes, correctly bounded. The gap is
*between* functions, not a truncation of one.

Decoding the gap from the correct file offset (`0x12F419`, section `.text`):

```asm
0013f40d  ff23        jmp    dword ptr [ebx]      ; computed jump -- a switch/thunk dispatcher
0013f40f  e8c1000000  call   0x13f4d5
0013f414  d9c9 ddd8 c3  fxch st(1) / fstp st(0) / ret        <- sub_0013F414
0013f419  e8b7000000  call   0x13f4d5                        <- gap starts
0013f41e  ebf6        jmp    0x13f416                        <- gap
0013f420  ddd8        fstp   st(0)                           <- gap; THE UNRESOLVED TARGET
0013f422  ddd8 d9ee c3  fstp st(0) / fldz / ret              <- sub_0013F422
0013f429  ddd8 ddd8 d9e8 c3  fstp st(0) / fstp st(0) / fld1 / ret
```

This is a dense block of MSVC **FPU inlining thunks** — the `_CIpow`/`_CIcos`-style `_CI*` stubs the
compiler emits around a computed jump. `0x13F420` is a genuine instruction boundary sitting inside the
unclaimed nine bytes, so an indirect target pointing there has nothing lifted to resolve to.

## Why it is not urgent

One indirect target out of 1384. The game reaches the first mission and runs 1800 s with no fatal. The
unclaimed region is three instructions of FPU glue.

## Why it is still worth knowing

The block was reached by `tail_jump_target` detection, and the recursive disassembler seeded `0x13F414`
and `0x13F422` but not `0x13F419`/`0x13F41E`/`0x13F420`. In a thunk block dispatched by `jmp [ebx]`,
every entry is a valid call target, so any entry the disassembler misses is code that silently never gets
lifted. That is the general risk, independent of this one address.

`tools/audit_function_bounds.py` now reports gaps as well as mid-instruction ends, which is the property
that actually surfaces this class.
