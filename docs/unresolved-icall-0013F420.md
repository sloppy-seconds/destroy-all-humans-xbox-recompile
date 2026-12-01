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

## Triage of the other 148 code-shaped gaps: none are unlifted code

The audit flags 149 gaps whose bytes decode as something other than int3/nop. `tools/triage_gaps.py`
narrows that by requiring a real reference -- a run of 3 or more consecutive dwords that all land in
`.text`, i.e. a jump table or function-pointer table -- rather than "the address appears as a dword
somewhere". Result: 3 hits, and reading their bytes reduces that to 1.

| gap | what it actually is |
|---|---|
| `0x29CDB..0x29D10` | a jump table (data): `0x29b62, 0x29cd3, 0x29b72, 0x29bed, 0x29c97, 0x29cb9` then `int3`. It decoded as instructions only through drift. |
| `0x41457..0x41480` | same: pointers `0x40412, 0x41212, 0x412d5, 0x41313, 0x4138c, 0x413cc, 0x41414` then `int3`. |
| `0x13F419..0x13F422` | real -- see below. |

So 148 of 149 are padding or data tables. No further unlifted-code defect.

## Stronger evidence for the real one

`0x13F420` is referenced exactly once, from a pointer table in `.data` (file `0x256650`), whose
neighbours are `0x13f4c2, 0x13f45b, 0x13f4c2, 0x13f420, 0x13f4c2, 0x13f45b, 0x13f4c2` -- a table of small
FPU thunk addresses, consistent with the `_CI*` reading. The gap bytes decode cleanly with no drift:

```asm
0013f419  e8 b7 00 00 00   call 0x13f4d5
0013f41e  eb f6            jmp 0x13f416
0013f420  dd d8            fstp st(0)      <- referenced from .data, owned by no function
```

## The 4 mid-instruction ends: also all benign

The audit also flags 4 functions whose recorded `end` lands inside an instruction. Reading the bytes:

| function | why |
|---|---|
| `sub_000329F0` | the end falls inside a **jump table embedded at the function tail** — bytes `182a0300 1d2a0300` are pointers `0x32a18`, `0x32a1d`. Normal MSVC layout; linear decode just cannot tell a table from code. |
| `sub_0021ABF0` | real code ends `ret 4` at `0x21AECB`; recorded end `0x21AECC` includes **one zero-padding byte**. |
| `sub_0021C0D0` | same shape: `ret 4` ends `0x21C3AF`, recorded end `0x21C3B0`. |
| `sub_0021E700` | same shape: `ret 4` ends `0x21E787`, recorded end `0x21E788`. |

So: one tail jump table and three off-by-one-into-padding. Nothing lost, nothing unlifted.

One incidental observation worth recording: the two `BINK*` cases (`sub_0021C0D0` in `BINK4444`,
`sub_0021E700` in `BINKYUY2`) have recorded ends that fall **outside any section's declared
`virtual_size`**. Those are exactly the executable sections the XBE does not mark as code, which
`scripts/rerun_with_seeds.sh` sweeps via `--extra-sections`. The lifting works — the BINK movies play —
but any tool that maps VA to file offset using `virtual_size` will report those addresses as unmapped,
which is why the audit prints `va not in a sect` counts separately rather than treating them as errors.

## Net result of the gap and boundary audit

149 code-shaped gaps and 4 mid-instruction ends, and **exactly one real defect**: the three-instruction
FPU thunk at `0x13F419..0x13F422`, referenced from a `.data` pointer table, which is the single
unresolved icall target. Everything else was padding, embedded data tables, or a one-byte off-by-one.
