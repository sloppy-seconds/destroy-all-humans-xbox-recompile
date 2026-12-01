# The one unresolved icall target: a truncated function at `0x0013F414`

Every run reports `1383 resolved, 1 unresolved targets`. This is the odd one out, and it is not a
mystery: it is a **disassembly gap**, not an emulation bug.

## The facts

`analysis/icall_targets.dump` uses `va flags` with `2` = unresolved. Exactly one line carries it:

```
0013F420 2
```

What `functions.json` claims around there:

| function | range |
|---|---|
| `trandisp2` | `0x13F3E3 .. 0x13F40F` |
| `sub_0013F414` | `0x13F414 .. 0x13F419` |
| `sub_0013F422` | `0x13F422 .. 0x13F427` |

So `0x13F419 .. 0x13F421` is claimed by **no function**, and `0x13F420` is inside that hole. Nothing in
`src/recomp/gen/` mentions the address, which is exactly what you would expect — code no function owns
never gets lifted, so an indirect call landing there cannot be resolved.

Linear disassembly of the XBE (`.text` is `VA 0x11000 -> raw 0x1000`, so file offset `0x2F420`) shows
what those bytes actually are:

```asm
0013f417  e8 44 21 0f 00    call   0x231560        ; ends 0x13F41C
0013f41c  8b 8e ac 00 00 00 mov    0xac(%esi),%ecx ; ends 0x13F422
0013f422  8b 11             mov    (%ecx),%edx     ; sub_0013F422 starts here, correctly
```

`sub_0013F414` was truncated at `0x13F419`, which is **in the middle of the `call` instruction's
encoding**. The nine unclaimed bytes are the tail of that `call` plus the whole following `mov`.

## Why it is not urgent

One indirect target out of 1384, the game reaches the first mission and runs 1800s without a fatal, and
the affected code is a two-instruction fragment. It is a correctness wart in the disassembly, not a
blocker.

## Why it is still worth fixing

`scripts/rerun_with_seeds.sh` carries a long warning about exactly this class of failure — unswept
sections produce functions that "truncate at their own tail jmp", and the consequences appear far from
the cause. A function boundary that cuts through the middle of an instruction is the same family. If one
function is truncated this way, others may be, and a truncated function silently loses the instructions
past the cut — which is a much harder bug to spot than a missing symbol.

## How to check the scale of it

For every function in `functions.json`, decode from its start address and see whether the instruction
stream reaches its recorded `end` on an instruction boundary. A function whose `end` lands mid-instruction
is truncated the same way. That is a self-contained audit over `functions.json` plus the XBE bytes and
does not need a running emulator.
